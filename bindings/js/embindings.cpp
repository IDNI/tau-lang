// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Embind surface for the WebAssembly build (D5 v1): string in, string out,
// plus an opaque handle for a steppable interpreter. No tref/htref crosses
// the JS boundary.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <boost/log/core.hpp>

#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>

#include "tau.h"
#include "cli_options.h"

using namespace idni;
using namespace idni::tau_lang;
using emscripten::val;
using emscripten::optional_override;

using node_t = tau_pack::node_t;
using tau_api = api<node_t>;

namespace {

std::unordered_map<int, std::unique_ptr<interpreter<node_t>>> g_interpreters;
int g_next_handle = 1;

// Set from a failed api result's report so a null/false return still
// tells a JS caller why, without the library printing anything itself.
std::string g_last_error;

// Runs once at module init: JS callers read errors from return values,
// not stderr.
void disable_logging() {
	boost::log::core::get()->set_logging_enabled(false);
}

template <typename Result>
void set_last_error(const Result& r) {
	std::ostringstream oss;
	oss << r.report();
	g_last_error = oss.str();
}

// The report text of a failed tau_init() or environment load, returned by
// every engine call so the module still loads and tells a JS caller why it
// cannot work.
std::string g_init_error;

// Clears the last error. False, with the init error as the last error, when
// the init failed.
bool begin_engine_call() {
	g_last_error.clear();
	if (g_init_error.empty()) return true;
	g_last_error = g_init_error;
	return false;
}

std::string js_get_last_error() {
	return g_last_error;
}

// The solver mode a word names: "general", "maximum" or "minimum". Nothing for
// any other word, so a typo is reported and not read as a general solution,
// which can differ from a maximum or minimum one.
std::optional<solver_mode> parse_solver_mode(const std::string& mode) {
	if (mode == "general") return solver_mode::general;
	if (mode == "maximum") return solver_mode::maximum;
	if (mode == "minimum") return solver_mode::minimum;
	return std::nullopt;
}

// Sets the severity from one of the words of the CLI's -S. False, with the
// reason as the last error, for any other word.
bool js_set_severity(const std::string& word) {
	g_last_error.clear();
	auto level = severity_codec{}.from_value(word);
	if (!level.has_value()) {
		set_last_error(level);
		return false;
	}
	tau_api::set_severity(level.value());
	return true;
}

// The word of the current severity, as js_set_severity takes it.
std::string js_get_severity() {
	return std::get<std::string>(
		severity_codec{}.to_value(tau_api::get_severity()));
}

// The value of the api call @p call made, as @p to_val renders it, or null
// with the reason in the last error when it gives none. The caller has
// begun the engine call.
template <typename Call, typename ToVal>
val engine_call(Call&& call, ToVal&& to_val) {
	try {
		auto r = call();
		if (r.has_value()) return to_val(r.value());
		set_last_error(r);
	} catch (const std::exception& e) {
		g_last_error = std::string("internal: ") + e.what();
	}
	return val::null();
}

// A string or bool value as a JS value.
const auto as_val = [](const auto& v) { return val(v); };

// The interpreter @p handle names, or null with "invalid handle" as the
// last error.
interpreter<node_t>* find_interpreter(int handle) {
	auto it = g_interpreters.find(handle);
	if (it != g_interpreters.end()) return it->second.get();
	g_last_error = "invalid handle";
	return nullptr;
}

// Parses spec/formula/term and prints it back through the current
// pretty-printer settings.
val js_to_str(const std::string& expression) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return tau_api::get_spec_or_term(expression); },
		[](tref e) { return val(tau_api::to_str(e)); });
}

// Parses a full specification and prints it back, validating the input.
val js_get_spec(const std::string& spec) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return tau_api::get_spec(spec); },
		[](tref s) { return val(tau_api::to_str(s)); });
}

val js_normalize_formula(const std::string& formula) {
	if (!begin_engine_call()) return val::null();
	return engine_call(
		[&] { return tau_api::normalize_formula(formula); }, as_val);
}

val js_sat(const std::string& formula) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return tau_api::sat(formula); }, as_val);
}

val js_unsat(const std::string& formula) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return tau_api::unsat(formula); }, as_val);
}

val js_valid(const std::string& formula) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return tau_api::valid(formula); }, as_val);
}

val js_solve(const std::string& formula, const std::string& mode) {
	if (!begin_engine_call()) return val::null();
	auto solver = parse_solver_mode(mode);
	if (!solver.has_value()) {
		g_last_error = "invalid solver mode '" + mode
			+ "': expected general, maximum or minimum";
		return val::null();
	}
	return engine_call(
		[&] { return tau_api::solve(formula, *solver); },
		[](const std::map<std::string, std::string>& solution) {
			val out = val::object();
			for (auto& [var, value] : solution) out.set(var, value);
			return out;
		});
}

int js_interpreter_create(const std::string& spec) {
	if (!begin_engine_call()) return 0;
	try {
		auto interp = tau_api::get_interpreter(spec);
		if (!interp.has_value()) { set_last_error(interp); return 0; }
		int handle = g_next_handle++;
		g_interpreters[handle] = std::make_unique<interpreter<node_t>>(
			std::move(*interp));
		return handle;
	} catch (const std::exception& e) {
		g_last_error = std::string("internal: ") + e.what();
	}
	return 0;
}

// inputs: a plain JS object mapping input stream name to its value string
// at the interpreter's current time point.
val js_interpreter_step(int handle, val inputs) {
	if (!begin_engine_call()) return val::null();
	auto* interp = find_interpreter(handle);
	if (!interp) return val::null();
	return engine_call([&] {
		std::map<stream_at, std::string> step_inputs;
		val keys = val::global("Object").call<val>("keys", inputs);
		unsigned n = keys["length"].as<unsigned>();
		for (unsigned k = 0; k < n; ++k) {
			std::string name = keys[k].as<std::string>();
			step_inputs[{name, stream_pos(interp->time_point)}] =
				inputs[name].as<std::string>();
		}
		return tau_api::step(*interp, std::move(step_inputs),
			/*interactive=*/false);
	}, [&](const std::map<stream_at, std::string>& outputs) {
		val values = val::object();
		for (auto& [sa, value] : outputs) values.set(sa.name, value);
		val out = val::object();
		out.set("outputs", values);
		out.set("state", static_cast<double>(interp->time_point));
		return out;
	});
}

val js_interpreter_input_vars(int handle) {
	if (!begin_engine_call()) return val::null();
	auto* interp = find_interpreter(handle);
	if (!interp) return val::null();
	return engine_call([&] { return tau_api::get_inputs_for_step(*interp); },
		[](const std::vector<stream_at>& inputs) {
			val out = val::array();
			size_t i = 0;
			for (auto& sa : inputs) out.set(i++, sa.name);
			return out;
		});
}

void js_interpreter_free(int handle) {
	g_interpreters.erase(handle);
}

// The text of option @p name, or null with the reason in get_last_error()
// when the repository declares no such option.
val js_get_option(const std::string& name) {
	if (!begin_engine_call()) return val::null();
	return engine_call([&] { return idni::options().get_text(name); },
		as_val);
}

// Writes option @p name from @p text and gives the text it reads after the
// write, or null with the reason in get_last_error().
val js_set_option(const std::string& name, const std::string& text) {
	if (!begin_engine_call()) return val::null();
	auto r = idni::options().set_text(name, text);
	if (!r.has_value()) { set_last_error(r); return val::null(); }
	return js_get_option(name);
}

val js_option_names() {
	val out = val::array();
	size_t i = 0;
	for (const std::string& name : idni::options().names())
		out.set(i++, name);
	return out;
}

// Runtime budgets and engine switches, each under the name of its api setter.
// Each forwards to the api setter the CLI option
// and the REPL `set` option of the same meaning write, and each count has
// a getter of the same name with `get` for `set`, which reads back the value
// in force.
//
// The api setters of the ltlsynt route are not bound: this build has no
// process model, so ltlsynt never runs, and the caps on what it returns (HOA
// states, HOA guard cubes, strategy paths of the window oracle), the
// observation props assumed into the skeleton it is given, and the bounds of
// the game played on it (the Mealy view and the table `tau compile` carries
// of it) have nothing to act on. The LTL(ABA) budget that acts before or
// without ltlsynt (set_ltl_max_refinement_rounds) is bound.
struct count_setter {
	const char* name;
	void (*set)(size_t);
	size_t (*get)();
};
constexpr count_setter count_setters[] = {
	{ "set_time_limit", &tau_api::set_time_limit, &tau_api::get_time_limit },
	{ "set_memory_limit", &tau_api::set_memory_limit,
		&tau_api::get_memory_limit },
	{ "set_block_max_splits", &tau_api::set_block_max_splits,
		&tau_api::get_block_max_splits },
	{ "set_block_max_rounds", &tau_api::set_block_max_rounds,
		&tau_api::get_block_max_rounds },
	{ "set_cqe_max_clauses", &tau_api::set_cqe_max_clauses,
		&tau_api::get_cqe_max_clauses },
	{ "set_lgrs_max_vars", &tau_api::set_lgrs_max_vars,
		&tau_api::get_lgrs_max_vars },
	{ "set_block_squeeze_cap", &tau_api::set_block_squeeze_cap,
		&tau_api::get_block_squeeze_cap },
	{ "set_max_def_passes", &tau_api::set_max_def_passes,
		&tau_api::get_max_def_passes },
	{ "set_max_enum_steps", &tau_api::set_max_enum_steps,
		&tau_api::get_max_enum_steps },
	{ "set_max_probe_steps", &tau_api::set_max_probe_steps,
		&tau_api::get_max_probe_steps },
	{ "set_max_rewrite_rounds", &tau_api::set_max_rewrite_rounds,
		&tau_api::get_max_rewrite_rounds },
	{ "set_max_simplify_rounds", &tau_api::set_max_simplify_rounds,
		&tau_api::get_max_simplify_rounds },
	{ "set_gc_min_size", &tau_api::set_gc_min_size, &tau_api::get_gc_min_size },
	{ "set_tref_budget", &tau_api::set_tref_budget, &tau_api::get_tref_budget },
	{ "set_tref_budget_soft_percent", &tau_api::set_tref_budget_soft_percent,
		&tau_api::get_tref_budget_soft_percent },
	{ "set_spec_size_warn", &tau_api::set_spec_size_warn,
		&tau_api::get_spec_size_warn },
	{ "set_max_revision_alts", &tau_api::set_max_revision_alts,
		&tau_api::get_max_revision_alts },
	{ "set_revision_history_steps", &tau_api::set_revision_history_steps,
		&tau_api::get_revision_history_steps },
	{ "set_max_consistency_subsets", &tau_api::set_max_consistency_subsets,
		&tau_api::get_max_consistency_subsets },
	{ "set_cache_bound", &tau_api::set_cache_bound, &tau_api::get_cache_bound },
	{ "set_max_cover_products", &tau_api::set_max_cover_products,
		&tau_api::get_max_cover_products },
	{ "set_max_constant_size", &tau_api::set_max_constant_size,
		&tau_api::get_max_constant_size },
	{ "set_ltl_max_refinement_rounds", &tau_api::set_ltl_max_refinement_rounds,
		&tau_api::get_ltl_max_refinement_rounds },
	{ "set_bf_dependence_max_nodes", &tau_api::set_bf_dependence_max_nodes,
		&tau_api::get_bf_dependence_max_nodes },
	{ "set_log_max_nodes", &tau_api::set_log_max_nodes,
		&tau_api::get_log_max_nodes },
	{ "set_ba_decision_pins", &tau_api::set_ba_decision_pins,
		&tau_api::get_ba_decision_pins },
};

struct flag_setter {
	const char* name;
	void (*set)(bool);
	bool (*get)();
};
constexpr flag_setter flag_setters[] = {
	{ "set_preprocessing", &tau_api::set_preprocessing,
		&tau_api::get_preprocessing },
	{ "set_ba_component_factoring", &tau_api::set_ba_component_factoring,
		&tau_api::get_ba_component_factoring },
	{ "set_pwr_semantic_fallback", &tau_api::set_pwr_semantic_fallback,
		&tau_api::get_pwr_semantic_fallback },
	{ "set_step_definitional_propagation",
		&tau_api::set_step_definitional_propagation,
		&tau_api::get_step_definitional_propagation },
};

} // namespace

EMSCRIPTEN_BINDINGS(tau) {
	disable_logging();
	// get_last_error() is data for a JS caller, so it holds no ANSI codes.
	tau_api::set_colors(false);
	// get_last_error() after the load shows the warnings of a successful init
	auto init = tau_init<node_t>();
	if (init.has_value()) init.merge(idni::options().load_env("TAU_"));
	set_last_error(init);
	if (!init.has_value()) g_init_error = g_last_error;

	emscripten::function("get_spec", &js_get_spec);
	emscripten::function("normalize_formula", &js_normalize_formula);
	emscripten::function("sat", &js_sat);
	emscripten::function("unsat", &js_unsat);
	emscripten::function("valid", &js_valid);
	emscripten::function("solve", &js_solve);
	emscripten::function("to_str", &js_to_str);
	emscripten::function("get_last_error", &js_get_last_error);

	emscripten::function("set_charvar", &tau_api::set_charvar);
	emscripten::function("reset_definitions", &tau_api::reset_definitions);
	// The machines go first: an interpreter holds raw trefs the sweep in
	// api::reset cannot see.
	emscripten::function("reset", optional_override([]() {
		g_interpreters.clear();
		return static_cast<double>(tau_api::reset());
	}));
	emscripten::function("set_indenting", &tau_api::set_indenting);
	emscripten::function("set_highlighting", &tau_api::set_highlighting);
	emscripten::function("set_colors", &tau_api::set_colors);
	emscripten::function("set_severity", &js_set_severity);
	emscripten::function("set_print_types", &tau_api::set_print_types);
	emscripten::function("get_charvar", &tau_api::get_charvar);
	emscripten::function("get_indenting", &tau_api::get_indenting);
	emscripten::function("get_highlighting", &tau_api::get_highlighting);
	emscripten::function("get_print_types", &tau_api::get_print_types);
	emscripten::function("get_colors", &tau_api::get_colors);
	emscripten::function("get_severity", &js_get_severity);

	for (const count_setter& s : count_setters) {
		emscripten::function(s.name, s.set);
		const std::string get = std::string("get") + (s.name + 3);
		emscripten::function(get.c_str(), s.get);
	}
	for (const flag_setter& s : flag_setters) {
		emscripten::function(s.name, s.set);
		const std::string get = std::string("get") + (s.name + 3);
		emscripten::function(get.c_str(), s.get);
	}
	emscripten::function("set_gc_growth_factor",
		&tau_api::set_gc_growth_factor);
	emscripten::function("get_gc_growth_factor",
		&tau_api::get_gc_growth_factor);
	emscripten::function("tref_count", optional_override(
		[]() { return static_cast<double>(tau_api::tref_count()); }));
	emscripten::function("option_names", &js_option_names);
	emscripten::function("set_option", &js_set_option);
	emscripten::function("get_option", &js_get_option);

	emscripten::function("interpreter_create", &js_interpreter_create);
	emscripten::function("interpreter_step", &js_interpreter_step);
	emscripten::function("interpreter_input_vars", &js_interpreter_input_vars);
	emscripten::function("interpreter_free", &js_interpreter_free);
};
