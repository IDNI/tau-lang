// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The code of every generated program (program_main.h), over the pack of this
// library. A program that calls run_table or run_spec links this unit; the tau
// executable does not refer to it.

// tau.h first, and what a layered build instantiates elsewhere declared extern
#include "pack_pch.h"
#include "cpp_codegen.h"
#include "cli_options.h"
#include "own_stack.h"
#include "program_main.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#ifndef TAU_PACK_LAYERED
// instantiated in instantiate_pack.cpp
namespace idni::tau_lang {
#define TAU_PACK_FN(ret, name, args) \
	extern template ret name<tau_pack::node_t> args;
#define TAU_PACK_CLASS(name) \
	extern template struct name<tau_pack::node_t>;
#define TAU_PACK_TAU_BA() \
	extern template struct tau_ba<TAU_PACK_BASE_BAS>;
#include "pack_core.def"
#undef TAU_PACK_FN
#undef TAU_PACK_CLASS
#undef TAU_PACK_TAU_BA
extern template struct interpreter<tau_pack::node_t>;
extern template struct api<tau_pack::node_t>;
} // namespace idni::tau_lang
#endif

namespace idni::tau_lang::program {

using node_t = tau_pack::node_t;

namespace {

// Where a report goes of which the user is shown the warnings only.
idni::diagnostics::sinks warnings_only() {
	return { .error = {}, .warning = &std::cerr, .info = {} };
}

// Flushes and leaves without running static destructors: the static state of
// the pack (caches, pools, the leaked cvc5 term manager) has no safe order of
// destruction across units, and a program that buffers its output must not lose
// it, or its exit code, to a crash there.
[[noreturn]] void leave(int code) {
	std::cout.flush();
	std::fflush(nullptr);
	std::_Exit(code);
}

// The part of a program around its run: its options before, its report after.
class driver {
public:
	// Reads the options. Returns the exit code when the program ends here:
	// an option that only prints something, or a bad one.
	std::optional<int> start(int argc, char** argv, const settings& s) {
		auto& repo = idni::options();
		auto init = tau_init<node_t>();
		init.print_pending();
		if (!init.has_value()) return 1;
		auto declared = declare_program_options(repo,
			tau_artifact_option_set, tau_artifact_surfaces);
		declared.print_pending();
		if (!declared.has_value()) return 1;
		// the repository keeps a reference to it; the hook runs on each
		// write, so parse_args() sets the filter
		static auto severity = boost::log::trivial::info;
		auto bound = repo.bind("severity", severity, severity_codec{},
			[] { logging::set_filter(severity); });
		// before the environment and the arguments, which stay free to
		// change them
		for (const auto& o : s.options)
			bound.merge(repo.set_text(o.name, o.value));
		if (!s.charvar) api<node_t>::set_charvar(false);
		bound.print_pending();
		if (bound.has_error()) return 1;
		auto env = repo.load_env("TAU_");
		env.print_pending();
		if (!env.has_value()) return 1;
		auto parsed = repo.parse_args(argc, argv, artifact_args_config);
		parsed.print_pending();
		if (!parsed.has_value()) return 1;
		if (!parsed.value().inputs.empty()) {
			std::cerr << "program takes no input file: "
				<< parsed.value().inputs.front() << "\n";
			return 1;
		}
		if (repo.get<bool>("print-spec")) return std::puts(s.spec), 0;
		if (repo.get<bool>("help")) {
			(void) repo.reset_option("help");
			return repo.help(std::cout), 0;
		}
		if (repo.get<bool>("version"))
			return std::cout << full_version << "\n", 0;
		if (repo.get<bool>("license")) return std::cout << license, 0;
		quit_on_idle_ = repo.get<bool>("quit");
		benchmarks_ = repo.get<bool>("benchmarks");
		rule_counting = benchmarks_;
		return std::nullopt;
	}

	// Runs the interpreter that @p make builds and prints what `run` prints
	// around it (run_tau_spec in main.cpp): the warnings of the setup before
	// the first step, and with --benchmarks the report of all of it at the
	// end. Returns the exit code, that of `run`.
	int play(const std::function<result<interpreter<node_t>>()>& make) {
		report rep;
		auto root = rep.open_if(benchmarks_, "run");
		const auto finish = [&](int code) {
			// print() rejects a report with open scopes
			root.close();
			if (!benchmarks_) return code;
			// plain text: the global colors would corrupt a piped stream
			const bool was_enabled = idni::TC.enabled;
			idni::TC.disable();
			rep.print(std::cerr);
			idni::TC.set(was_enabled);
			return code;
		};
		auto made = make();
		if (!made.has_value()) {
			prepare_for_print(made.report());
			made.print_pending(std::cerr);
			rep.append(std::move(made).report());
			return finish(1);
		}
		auto& interp = made.value();
		made.report().print(warnings_only());
		rep.append(std::move(made).report());
		// The warnings of a step print at the step; the benchmarks keep
		// the timings of every step for the report printed at the end.
		std::function<void(report&&)> step_report;
		if (benchmarks_) step_report = [&rep](report&& step) {
			step.print_pending(warnings_only());
			rep.append(std::move(step));
		};
		auto ran = api<node_t>::run(interp, quit_on_idle_, step_report);
		prepare_for_print(ran.report());
		if (!ran.has_value()) ran.print_pending(std::cerr);
		const bool ok = ran.has_value() && ran.value();
		rep.append(std::move(ran).report());
		if (ok && quit_on_idle_) TAU_LOG_INFO
			<< "No more inputs provided. Terminating.";
		return finish(ok ? 0 : 1);
	}

private:
	bool quit_on_idle_ = false;
	bool benchmarks_ = false;
};

// Registers the types of the generating process in the order of their ids, so
// that every id in the program names the same type here. A type the static
// initialization registered already keeps its id, which is checked.
bool replay_types(const list<ba_type>& types) {
	for (const auto& t : types) {
		tref tree = nullptr;
		const std::string_view name = t.name;
		switch (t.kind) {
		case ba_type::reserved:
			tree = name == "untyped" ? untyped_type<node_t>()
				: name == "tau" ? tau_type<node_t>()
				: name == "nat" ? nat_type<node_t>() : nullptr;
			break;
		case ba_type::family:
			tree = t.param < 0 ? pack_type_tree<node_t>(t.name)
				: pack_type_tree<node_t>(t.name,
					static_cast<unsigned short>(t.param));
			break;
		case ba_type::syntactic:
			tree = ba_types_detail::make_syntactic_type_tree<node_t>(
				t.name);
			break;
		}
		if (tree && ba_types<node_t>::id(tree) == t.id) continue;
		std::cerr << "the types of this program are not those of the tau "
			"library it is linked with: " << t.name;
		if (t.param >= 0) std::cerr << "[" << t.param << "]";
		std::cerr << " (expected id " << t.id << ")\n";
		return false;
	}
	return true;
}

// The streams of @p t. A hidden stream is solved like any other but never
// printed nor asked for: the warm-up of a clause (pin_written_warm_ups) and
// the streams of a set of programs (program_set.h), whose inputs the program
// feeds itself, as `run` does (universe_input_stream).
io_context<node_t> streams_of(const table& t) {
	io_context<node_t> ctx;
	for (const auto& s : t.input_streams) {
		if (is_program_set_stream(s.name)) ctx.add_input(s.name, s.type,
			std::make_shared<universe_input_stream>());
		else if (s.file) ctx.add_input_file(s.name, s.type, s.file);
		else ctx.add_input_console(s.name, s.type);
	}
	for (const auto& s : t.output_streams) {
		if (std::string_view(s.name) == "o__warmup"
			|| is_program_set_stream(s.name))
				ctx.add_output(s.name, s.type,
					std::make_shared<vector_output_stream>());
		else if (s.file) ctx.add_output_file(s.name, s.type, s.file);
		else ctx.add_output_console(s.name, s.type);
	}
	// The layout names every member and groups the members registered above.
	// A member no atom reads and `run` writes no stream for stays
	// unregistered, so its tuple is not written either, as in `run`.
	for (const auto& s : t.tuple_streams) {
		adt_stream_layout<node_t> l;
		l.root_name_sid = dict(s.root);
		l.type_sid = dict(s.type);
		l.is_input = s.is_input;
		l.stream_id = s.file ? dict(s.file) : 0;
		for (const auto& m : s.members) {
			std::vector<size_t> path;
			for (const char* p : m.path) path.push_back(dict(p));
			l.components.push_back({ std::move(path),
				tree<node_t>::geth(build_canonized_io_var<node_t>(m.name)),
				get_ba_type_tree<node_t>(m.type) });
		}
		ctx.adt_streams[l.root_name_sid] = std::move(l);
	}
	return ctx;
}

struct term_content {
	std::vector<std::pair<std::string, tref>> atoms, values;
	trefs history;
	std::vector<std::pair<tref, tref>> constants;
};

} // namespace

// The one way into a term_table's content, whose type the header leaves out.
struct term_table_access {
	static term_table over(term_content& c) { return term_table(&c); }
	static term_content& of(term_table& t) {
		return *static_cast<term_content*>(t.content_);
	}
};

void term_table::atom(const char* prop, tref formula) {
	term_table_access::of(*this).atoms.emplace_back(prop, formula);
}

void term_table::value(const char* name, tref constant) {
	term_table_access::of(*this).values.emplace_back(name, constant);
}

void term_table::history(tref formula) {
	term_table_access::of(*this).history.push_back(formula);
}

void term_table::constant(const char* name, std::size_t type, tref value) {
	using tau = tree<node_t>;
	term_table_access::of(*this).constants.emplace_back(tau::get(tau::bf,
		tau::get_typed(tau::variable,
			tau::get(tau::uconst_name, std::string(name)), type)), value);
}

namespace {

// Plays the embedded specification as `run` does.
int play_spec(driver& d, const settings& s) {
	return d.play([&] {
		return api<node_t>::get_interpreter(std::string(s.spec)); });
}

int play_table(int argc, char** argv, const settings& s, const table& t) {
	using tau = tree<node_t>;
	driver d;
	if (auto code = d.start(argc, argv, s)) return *code;
	// a wish chooses among all moves, and a table has one for each case
	if (!output_prefer_param.empty()) return play_spec(d, s);
	if (!replay_types(t.types)) return 2;
	const auto ctx = streams_of(t);
	// The text of a value of type tau can name any stream of the
	// specification: `run` reads it by the streams of the session that read
	// the specification, which gives each its direction, type and members.
	std::optional<io_context<node_t>> named;
	if (std::ranges::any_of(t.input_streams, [](const stream& in) {
		return is_tau_type<node_t>(in.type); }))
	{
		auto read = api<node_t>::get_spec_as_written(s.spec);
		if (!read.has_value()) return read.print_pending(std::cerr), 2;
		named = *definitions<node_t>::instance().get_io_context();
	}
	// the carrier the strategy was read with, for the provider and the
	// interpreter built below
	bool_carrier_scope<node_t> carrier(t.bool_carrier);

	term_content terms;
	term_table filled = term_table_access::over(terms);
	t.terms(filled);

	codegen::strategy strat;
	strat.num_states = t.states;
	strat.initial_state = t.initial_state;
	strat.num_inputs = t.inputs.size + t.step_guards.size;
	strat.edges.resize(t.states);
	std::vector<std::vector<trefs>> templates(t.states);
	std::vector<std::vector<std::vector<bool>>> is_counter(t.states);
	std::vector<std::vector<std::vector<std::pair<std::string, tref>>>>
		witnesses(t.states);
	const size_t guard_size = strat.num_inputs + t.flag_outputs.size;
	for (const std::int32_t* at = t.edges.begin(); at != t.edges.end(); ) {
		const size_t from = static_cast<size_t>(*at++);
		codegen::edge e;
		e.dst = static_cast<size_t>(*at++);
		for (size_t k = 0; k < guard_size; ++k)
			e.guard.push_back(static_cast<std::int8_t>(*at++));
		strat.edges[from].push_back(std::move(e));
		auto& w = witnesses[from].emplace_back();
		for (std::int32_t n = *at++; n > 0; --n)
			w.push_back(terms.values[static_cast<size_t>(*at++)]);
		auto& solved = templates[from].emplace_back();
		auto& counter = is_counter[from].emplace_back();
		for (std::int32_t n = *at++; n > 0; --n, ++at) {
			tref atom = terms.atoms[static_cast<size_t>(*at / 4)].second;
			solved.push_back(*at & 1 ? tau::build_wff_neg(atom) : atom);
			counter.push_back((*at & 2) != 0);
		}
	}

	std::vector<std::pair<std::string, tref>> input_atoms;
	for (const char* prop : t.inputs) {
		const auto a = std::ranges::find_if(terms.atoms,
			[&](const auto& atom) { return atom.first == prop; });
		// a guard finds its input by its place among the atoms
		if (a == terms.atoms.end()) {
			std::cerr << "this program has no atom for its input "
				<< prop << "\n";
			return 2;
		}
		input_atoms.push_back(*a);
	}

	std::optional<table_step_provider<node_t>::from_start> start;
	if (t.from_start) start = table_step_provider<node_t>::from_start{
		std::move(terms.history), t.lookback };
	auto provider = std::make_shared<table_step_provider<node_t>>(
		std::move(strat), std::move(input_atoms),
		std::vector<std::string>(t.flag_outputs.begin(),
			t.flag_outputs.end()),
		std::move(witnesses), std::move(templates), std::move(is_counter),
		std::vector<int_t>(t.step_guards.begin(), t.step_guards.end()),
		std::move(start));
	// the inputs a step reads are told by the atoms the strategy may consult
	const trefs live = provider->live_probe_atoms();
	return d.play([&]() -> result<interpreter<node_t>> {
		result<interpreter<node_t>> r;
		for (const char* w : t.warnings) r.warning(w);
		TAU_TRY(auto made, interpreter<node_t>::make_table_interpreter(ctx,
			std::move(provider), t.lookback, t.highest_initial_pos,
			live, terms.constants));
		// A step reads its values by the streams of the run alone
		// (run_session_scope), so the run knows all of them. It has opened
		// its own by now: the others are neither asked for nor printed.
		if (named) {
			auto add = [](auto& to, const auto& from) {
				to.insert(from.begin(), from.end()); };
			add(made.ctx.types, named->types);
			add(made.ctx.inputs, named->inputs);
			add(made.ctx.outputs, named->outputs);
			add(made.ctx.declared, named->declared);
			add(made.ctx.adt_streams, named->adt_streams);
			add(made.ctx.adt_formals, named->adt_formals);
		}
		return r.with_value(std::move(made));
	});
}

int solve_spec(int argc, char** argv, const settings& s) {
	driver d;
	if (auto code = d.start(argc, argv, s)) return *code;
	return play_spec(d, s);
}

} // namespace

int run_table(int argc, char** argv, const settings& s, const table& t) {
	leave(on_own_stack([&] { return play_table(argc, argv, s, t); }));
}

int run_spec(int argc, char** argv, const settings& s) {
	leave(on_own_stack([&] { return solve_spec(argc, argv, s); }));
}

tref constant(const char* family, int param, const char* text) {
	if (tref c = codegen_detail::read_codegen_constant<node_t>(
		family, param, text)) return c;
	// The generator read the text back itself (build_constant_expr): the
	// library is of another version, and no term can be built.
	std::cerr << "this program and the tau library it is linked with do not "
		"write constants alike: " << text << " of type " << family << "\n";
	leave(2);
}

tref build_true() { return tree<node_t>::_T(); }
tref build_false() { return tree<node_t>::_F(); }

#define TAU_PROGRAM_UNARY(name) \
	tref name(tref x) { return tau_lang::name<node_t>(x); }
#define TAU_PROGRAM_BINARY(name) \
	tref name(tref l, tref r) { return tau_lang::name<node_t>(l, r); }

TAU_PROGRAM_UNARY(build_wff_neg)
TAU_PROGRAM_BINARY(build_wff_and)
TAU_PROGRAM_BINARY(build_wff_or)
TAU_PROGRAM_BINARY(build_bf_eq)
TAU_PROGRAM_BINARY(build_bf_neq)
TAU_PROGRAM_BINARY(build_bf_lt)
TAU_PROGRAM_BINARY(build_bf_nlt)
TAU_PROGRAM_BINARY(build_bf_lteq)
TAU_PROGRAM_BINARY(build_bf_nlteq)
TAU_PROGRAM_BINARY(build_bf_gt)
TAU_PROGRAM_BINARY(build_bf_ngt)
TAU_PROGRAM_BINARY(build_bf_gteq)
TAU_PROGRAM_BINARY(build_bf_ngteq)
TAU_PROGRAM_UNARY(build_bf_neg)
TAU_PROGRAM_BINARY(build_bf_and)
TAU_PROGRAM_BINARY(build_bf_or)
TAU_PROGRAM_BINARY(build_bf_xor)
TAU_PROGRAM_BINARY(build_bf_nand)
TAU_PROGRAM_BINARY(build_bf_nor)
TAU_PROGRAM_BINARY(build_bf_xnor)
TAU_PROGRAM_BINARY(build_bf_shl)
TAU_PROGRAM_BINARY(build_bf_shr)
TAU_PROGRAM_BINARY(build_bf_add)
TAU_PROGRAM_BINARY(build_bf_sub)
TAU_PROGRAM_BINARY(build_bf_mul)
TAU_PROGRAM_BINARY(build_bf_div)
TAU_PROGRAM_BINARY(build_bf_mod)
TAU_PROGRAM_BINARY(build_bf_min)
TAU_PROGRAM_BINARY(build_bf_max)

#undef TAU_PROGRAM_UNARY
#undef TAU_PROGRAM_BINARY

tref build_bf_t_type(std::size_t type) {
	return tau_lang::build_bf_t_type<node_t>(type);
}
tref build_bf_f_type(std::size_t type) {
	return tau_lang::build_bf_f_type<node_t>(type);
}
tref build_bf_cast(tref x, std::size_t type) {
	return tau_lang::build_bf_cast<node_t>(x, type);
}
tref build_bf_float_op(std::uint64_t data, std::initializer_list<tref> xs,
	std::size_t type)
{
	return tau_lang::build_bf_float_op<node_t>(data, trefs(xs), type);
}

tref build_in_var_at_n(const char* name, int step, std::size_t type) {
	return tau_lang::build_in_var_at_n<node_t>(std::string(name), step, type);
}
tref build_in_var_at_t(const char* name, std::size_t type) {
	return tau_lang::build_in_var_at_t<node_t>(
		build_var_name<node_t>(std::string(name)), type, "t");
}
tref build_in_var_at_t_minus(const char* name, std::size_t shift,
	std::size_t type)
{
	return tau_lang::build_in_var_at_t_minus<node_t>(std::string(name), shift,
		type, "t");
}
tref build_out_var_at_n(const char* name, int step, std::size_t type) {
	return tau_lang::build_out_var_at_n<node_t>(std::string(name), step,
		type);
}
tref build_out_var_at_t(const char* name, std::size_t type) {
	return tau_lang::build_out_var_at_t<node_t>(
		build_var_name<node_t>(std::string(name)), type, "t");
}
tref build_out_var_at_t_minus(const char* name, std::size_t shift,
	std::size_t type)
{
	return tau_lang::build_out_var_at_t_minus<node_t>(std::string(name),
		shift, type, "t");
}

} // namespace idni::tau_lang::program
