// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__API_TMPL_H__
#define __IDNI__TAU__API_TMPL_H__

#include <algorithm>
#include <cctype>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <type_traits>
#include <utility>

#include "api.h"
#include "typed_line_note.h"
#include "backends/bdds/bdd_handle.h"
#include "engine_streams.h"
#include "ltl_self_check.h"
#include "scoped_value.h"
#include "aiger_export.h"

#include "tau_tree_builders.h"
#include "heuristics/preprocess_placement.h"
#include "tau_options.h"
#include "anti_prenex/anti_prenex.h"
#include "anti_prenex/eliminate/competing.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "api"

namespace idni::tau_lang {

template <NodeType node>
result<void> tau_init() {
	result<void> r;
	bdd_init<Bool>();
	// nat/untyped/bool are core-reserved, not a BA -- literals, and
	// building a tree here would need this function to already exist.
	static bool registered = false;
	if (registered) return r;
	std::vector<std::string> names{ "nat", "untyped", "bool" };
	for (auto n : node::ba::type_names()) names.emplace_back(n);
	auto& g = tau_parser::instance().get_grammar();
	TAU_TRY_VOID(g.add_dynamic("type_name", names));
	registered = true;
	// Plain text until a caller asks for colors: the interactive REPL,
	// --color or set_colors.
	idni::TC.set(false);
	// lets a declared type name parse as type_name for the rest of the spec
	auto type_name_l = g.nt("type_name");
	tau_parser::instance().set_dynamic_grow(
		[type_name_l](tau_parser::input& in, size_t, size_t from,
			size_t to)
		{
			tau_parser::instance().get_grammar()
				.add_dynamic_production_from(type_name_l,
					in.get_terminals(from, to));
		},
		{ { tau_parser::type_def, tau_parser::new_type_name } });
	auto& repo = idni::options();
	TAU_TRY_VOID(repo.declare(tau_core_option_set));
	TAU_TRY_VOID(bind_core_options<node>(repo));
	TAU_TRY_VOID(pack_bind_options<node>(repo));
	return r;
}

// Helper functions
// ------------------------------------------------------------

// A count stays at or below LONG_MAX, so a reader that takes it as a long
// never sees a negative value.
inline size_t api_count_param(size_t n) {
	return std::min(n, static_cast<size_t>(std::numeric_limits<long>::max()));
}

// ------------------------------------------------------------
// common API settings
// ------------------------------------------------------------

namespace api_detail {

// Every runtime option that can change what a normalization or a decision
// computes: the verdict fingerprint and the knobs outside it.
template <NodeType node>
uint64_t semantic_options_fingerprint() {
	uint64_t seed = verdict_budget_fingerprint<node>();
	auto mix = [&seed](uint64_t v) {
		seed ^= v + grcprime + (seed << 6) + (seed >> 2);
	};
	mix(block_boole_max_splits);
	mix(block_max_rounds);
	mix(cqe_max_clauses);
	mix(lgrs_max_vars);
	mix(max_blast_reentry_depth);
	mix(block_squeeze_cap);
	mix(anti_prenexing::time_limit_sec);
	mix(bf_dependence_max_nodes);
	mix((size_t) preprocess_placement);
	mix((size_t) preprocess_method);
	mix((size_t) solver_placement);
	mix((size_t) cvc5_options);
	mix(interpreter<node>::definitional_propagation);
	mix(pack_ba_component_factoring_enabled<node>());
	// A set of programs asked again by another way has to be decided by that
	// way. Outside the verdict fingerprint, which memos compare at each
	// lookup: a decision that asks both ways would empty them each time.
	mix(std::hash<std::string>{}(program_set_route_param));
	mix(program_set_max_disjuncts_param);
	return seed;
}

} // namespace api_detail

template <NodeType node>
option_change_guard<node>::option_change_guard()
	: before(api_detail::semantic_options_fingerprint<node>()) {}

template <NodeType node>
option_change_guard<node>::~option_change_guard() {
	const uint64_t after = api_detail::semantic_options_fingerprint<node>();
	if (after != before) tree<node>::clear_caches();
	semantic_options_seen<node> = after;
}

template <NodeType node>
void api<node>::set_charvar(bool charvar) {
	read_names_as<node>(charvar);
}

template <NodeType node>
void api<node>::set_preprocess_placement(int site) {
	option_change_guard<node> guard;
	preprocess_placement = (site >= static_cast<int>(preprocess_site::per_leaf)
		&& site <= static_cast<int>(preprocess_site::per_formula))
			? static_cast<preprocess_site>(site) : preprocess_site::per_leaf;
}

template <NodeType node>
void api<node>::set_preprocess_method(int mode) {
	option_change_guard<node> guard;
	preprocess_method = (mode >= static_cast<int>(preprocess_mode::anti_prenex_result)
		&& mode <= static_cast<int>(preprocess_mode::defer))
			? static_cast<preprocess_mode>(mode)
			: preprocess_mode::anti_prenex_result;
}

template <NodeType node>
void api<node>::set_solver_placement(int site) {
	option_change_guard<node> guard;
	solver_placement = (site >= static_cast<int>(solver_site::eager)
		&& site <= static_cast<int>(solver_site::per_formula))
			? static_cast<solver_site>(site) : solver_site::eager;
}

template <NodeType node>
void api<node>::set_cvc5_options(int set) {
	option_change_guard<node> guard;
	cvc5_options = (set >= static_cast<int>(cvc5_option_set::baseline)
		&& set <= static_cast<int>(cvc5_option_set::nested_qe))
			? static_cast<cvc5_option_set>(set)
			: cvc5_option_set::ext_rewrite_no_models;
	// The anti-prenexing tables that may embed a solver verdict hold for
	// the option set just replaced (anti_prenex.md §1, cache scope).
	anti_prenexing::flush_solver_dependent<node>();
}

namespace api_detail {

// Decrementing budgets use SIZE_MAX internally for an unlimited count.
inline size_t cap_or_zero(size_t n) {
	return n == std::numeric_limits<size_t>::max() ? 0 : n;
}

} // namespace api_detail

// Binding order. Each row gives the public name, the storage and, where
// different, the effective value. Only semantic options invalidate caches.
#define TAU_COUNT_LIMITS(X) \
	X(CAP, block_max_splits, block_boole_max_splits) \
	X(CAP, block_max_rounds, block_max_rounds) \
	X(CAP, cqe_max_clauses, cqe_max_clauses) \
	X(CAP, lgrs_max_vars, lgrs_max_vars) \
	X(SEMANTIC, max_blast_reentry_depth, max_blast_reentry_depth) \
	X(SEMANTIC, block_squeeze_cap, block_squeeze_cap) \
	X(SEMANTIC, max_def_passes, max_def_passes) \
	X(SEMANTIC, max_enum_steps, max_enum_steps) \
	X(SEMANTIC, max_probe_steps, max_probe_steps) \
	X(SEMANTIC, max_rewrite_rounds, max_rewrite_rounds) \
	X(LOCAL, gc_min_size, interpreter<node>::gc_min_size) \
	X(BOUNDED, time_limit, time_limit_param, time_limit_max) \
	X(BOUNDED, update_time_limit, update_time_limit_param, time_limit_max) \
	X(BOUNDED, memory_limit, memory_limit_param, memory_limit_max) \
	X(LOCAL, spec_size_warn, interpreter<node>::spec_size_warn_threshold) \
	X(LOCAL, revision_history_steps, interpreter<node>::revision_history_steps) \
	X(COUNT, max_consistency_subsets, max_consistency_subsets_param) \
	X(LOCAL, cache_bound, cache_bound) \
	X(COUNT, max_cover_products, max_cover_products_param) \
	X(COUNT, ltl_max_refinement_rounds, ltl_max_refinement_rounds_param) \
	X(EFFECTIVE, ltl_self_check_steps, ltl_self_check_steps()) \
	X(EFFECTIVE, ltl_strategy_max_states, ltl_strategy_max_states()) \
	X(EFFECTIVE, ltl_fixed_step_split_max_bits, ltl_fixed_step_split_max_bits()) \
	X(EFFECTIVE, ltl_max_game_aps, static_cast<size_t>(ltl_max_game_aps())) \
	X(COUNT, ltl_window_max_paths, ltl_window_max_paths_param) \
	X(COUNT, program_set_max_disjuncts, program_set_max_disjuncts_param) \
	X(COUNT, ltl_max_observations, ltl_max_observations_param) \
	X(COUNT, ltl_mealy_max_states, data_game_mealy_max_states) \
	X(COUNT, ltl_mealy_max_edges, data_game_mealy_max_edges) \
	X(LOCAL, compile_max_table_edges, compile_max_table_edges) \
	X(LOCAL, compile_build_timeout, compile_build_timeout) \
	X(SEMANTIC, normalize_timeout, anti_prenexing::time_limit_sec) \
	X(SEMANTIC, bf_dependence_max_nodes, bf_dependence_max_nodes) \
	X(LOCAL, log_max_nodes, log_max_nodes) \
	X(LIMIT, ba_decision_pins, pack_set_ba_decision_pins<node>(n), pack_ba_decision_pins<node>())

#define TAU_LIMIT(name, write, read) \
	template <NodeType node> void api<node>::set_##name(size_t n) { write; } \
	template <NodeType node> size_t api<node>::get_##name() { return read; }
#define TAU_GUARDED(name, field, value, read) \
	TAU_LIMIT(name, option_change_guard<node> guard; field = value, read)
#define TAU_CAP(name, field) \
	TAU_GUARDED(name, field, n ? n : std::numeric_limits<size_t>::max(), api_detail::cap_or_zero(field))
#define TAU_SEMANTIC(name, field) TAU_GUARDED(name, field, n, field)
#define TAU_COUNT(name, field) TAU_GUARDED(name, field, api_count_param(n), field)
#define TAU_EFFECTIVE(name, read) TAU_GUARDED(name, name##_param, api_count_param(n), read)
#define TAU_LOCAL(name, field) TAU_LIMIT(name, field = n, field)
#define TAU_BOUNDED(name, field, bound) TAU_LIMIT(name, field = std::min(n, bound), field)
#define TAU_DEFINE_LIMIT(policy, ...) TAU_##policy(__VA_ARGS__)
TAU_COUNT_LIMITS(TAU_DEFINE_LIMIT)
#undef TAU_DEFINE_LIMIT
#undef TAU_EFFECTIVE
#undef TAU_BOUNDED
#undef TAU_LOCAL
#undef TAU_COUNT
#undef TAU_SEMANTIC
#undef TAU_CAP
#undef TAU_GUARDED
#undef TAU_LIMIT

#define TAU_LIMIT_ENTRY(policy, name, ...) { #name, &a::set_##name, &a::get_##name },
template <NodeType node>
std::span<const typename api<node>::count_limit> api<node>::count_limits() {
	using a = api<node>;
	static const count_limit limits[] = {
		TAU_COUNT_LIMITS(TAU_LIMIT_ENTRY)
	};
	return limits;
}
#undef TAU_LIMIT_ENTRY
#undef TAU_COUNT_LIMITS

template <NodeType node>
size_t api<node>::tref_count() {
	return tau_lang::tref_count<node>();
}

template <NodeType node>
void api<node>::set_gc_growth_factor(double f) {
	interpreter<node>::gc_growth_factor = f;
}

template <NodeType node>
double api<node>::get_gc_growth_factor() {
	return interpreter<node>::gc_growth_factor;
}

template <NodeType node>
void api<node>::set_ltl_algorithm(const std::string& alg) {
	option_change_guard<node> guard;
	ltl_algorithm_param = alg;
	warn_ltl_alg_retired();
}

template <NodeType node>
std::string api<node>::get_ltl_algorithm() {
	const std::string a = ltl_algorithm_choice();
	return a.empty() ? "auto" : a;
}

template <NodeType node>
result<void> api<node>::set_ltl_propositions(const std::string& mode) {
	result<void> r;
	if (mode != "atoms" && mode != "subformulas" && mode != "hybrid")
		return r.with_error(code::invalid_argument,
			"ltl-propositions takes atoms, subformulas or hybrid",
			{{label::value, mode}});
	option_change_guard<node> guard;
	ltl_propositions_param = mode;
	return r;
}

template <NodeType node>
std::string api<node>::get_ltl_propositions() {
	return ltl_propositions_param;
}

template <NodeType node>
void api<node>::set_pwr_semantic_fallback(bool on) {
	option_change_guard<node> guard;
	pwr_semantic_fallback = on;
	if (on) warn_pwr_semantic_deprecated();
}

template <NodeType node>
void api<node>::set_ba_component_factoring(bool state) {
	option_change_guard<node> guard;
	pack_set_ba_component_factoring<node>(state);
}

#define TAU_API_FLAG(name, field, ...) \
	template <NodeType node> void api<node>::set_##name(bool on) { \
		__VA_ARGS__ field = on; \
	} \
	template <NodeType node> bool api<node>::get_##name() { return field; }
#define TAU_SEMANTIC_FLAG(name, field) TAU_API_FLAG(name, field, option_change_guard<node> guard;)
TAU_SEMANTIC_FLAG(preprocessing, preprocessing)
TAU_SEMANTIC_FLAG(ltl_compositional, ltl_compositional_param)
TAU_SEMANTIC_FLAG(ltl_minimize_strategy, ltl_minimize_strategy_param)
TAU_SEMANTIC_FLAG(ltl_verify_strategy, ltl_verify_strategy_param)
TAU_SEMANTIC_FLAG(step_definitional_propagation, interpreter<node>::definitional_propagation)
TAU_API_FLAG(revision_by_rule, interpreter<node>::revision_by_rule)
TAU_API_FLAG(indenting, pretty_printer_indenting)
TAU_API_FLAG(highlighting, pretty_printer_highlighting)
TAU_API_FLAG(print_types, pretty_printer_all_types)
#undef TAU_SEMANTIC_FLAG
#undef TAU_API_FLAG

// Terminal colour for diagnostics is independent of tree highlighting.
template <NodeType node>
void api<node>::set_colors(bool colors) {
	idni::TC.set(colors);
}

namespace api_detail {

/// Whether the engine may use the standard streams (api::set_console).
inline bool& console_on() {
	static bool on = true;
	return on;
}

/// The handler of the messages while it may not.
inline logging::message_handler& off_console_handler() {
	static auto* handler = new logging::message_handler;
	return *handler;
}

} // namespace api_detail

template <NodeType node>
void api<node>::set_console(bool on) {
	auto& ctx = *definitions<node>::instance().get_io_context();
	api_detail::console_on() = on;
	if (on) {
		ctx.console_input_factory = {};
		ctx.console_output_factory = {};
		logging::set_handler({});
		return;
	}
	// a step that needs a value of such an input stops as one that awaits
	// it, as in the REPL
	ctx.console_input_factory = [](const std::string&) {
		return std::make_shared<repl_pending_input_stream>(); };
	ctx.console_output_factory = [](const std::string&) {
		return std::make_shared<silent_output_stream>(); };
	set_message_handler(api_detail::off_console_handler());
}

template <NodeType node>
bool api<node>::get_console() { return api_detail::console_on(); }

template <NodeType node>
void api<node>::set_message_handler(logging::message_handler handler) {
	api_detail::off_console_handler() = handler;
	if (api_detail::console_on()) return;
	if (handler) logging::set_handler(std::move(handler));
	else logging::set_handler([](severity_level, const std::string&) {});
}

template <NodeType node>
void api<node>::set_severity(boost::log::trivial::severity_level level) {
	logging::set_filter(level);
}

template <NodeType node>
bool api<node>::get_charvar() {
	return pretty_printer_charvar;
}

template <NodeType node>
int api<node>::get_preprocess_placement() {
	return static_cast<int>(preprocess_placement);
}

template <NodeType node>
int api<node>::get_preprocess_method() {
	return static_cast<int>(preprocess_method);
}

template <NodeType node>
int api<node>::get_solver_placement() {
	return static_cast<int>(solver_placement);
}

template <NodeType node>
int api<node>::get_cvc5_options() {
	return static_cast<int>(cvc5_options);
}

template <NodeType node>
bool api<node>::get_pwr_semantic_fallback() {
	return pwr_semantic_fallback;
}

template <NodeType node>
bool api<node>::get_ba_component_factoring() {
	return pack_ba_component_factoring<node>();
}

template <NodeType node>
bool api<node>::get_colors() {
	return idni::TC.enabled;
}

template <NodeType node>
typename api<node>::severity_level api<node>::get_severity() {
	return logging::level();
}

template <NodeType node>
result<void> api<node>::set_option(const std::string& name,
	const std::string& value)
{
	option_change_guard<node> guard;
	return idni::options().set_text(name, value);
}

template <NodeType node>
result<std::string> api<node>::get_option(const std::string& name) {
	return idni::options().get_text(name);
}

template <NodeType node>
std::vector<std::string> api<node>::option_names() {
	return idni::options().names();
}

// ------------------------------------------------------------
// tref API
// ------------------------------------------------------------

// Parsing
// ------------------------------------------------------------

/// The definition heads the api's parses type their calls against in place
/// of the registered ones, while a definition_heads_scope lives; null
/// otherwise.
template <NodeType node>
const std::vector<htref>*& api_parse_definition_heads() {
	static thread_local const std::vector<htref>* heads = nullptr;
	return heads;
}

/// Makes the api's parses type their calls against @p heads alone while it
/// lives (apply_defs reads the definitions it is given, and its expression,
/// without the registered ones).
template <NodeType node>
struct definition_heads_scope : scoped_value<const std::vector<htref>*> {
	explicit definition_heads_scope(const std::vector<htref>* heads)
		: scoped_value(api_parse_definition_heads<node>(), heads) {}
};

/// Build a get_options struct for tree<node>::get() based on the parse
/// start symbol and the simplified flag.  When simplified=false, BA type
/// inference and rewriting hooks are both disabled.
template <NodeType node>
inline typename tree<node>::get_options get_options(typename node::type start, bool simplified) {
	typename tree<node>::get_options options;
	options.parse.start = static_cast<size_t>(start);
	options.use_default_types = false;
	options.warn_implicit_always = start == node::type::wff
		|| start == node::type::fm_or_term;
	if (!simplified) {
		options.infer_ba_types = false;
		options.reget_with_hooks = false;
	}
	// the types of the registered definitions, as the REPL's parse has
	// them: a call that disagrees with one is a type error, not a call
	// that never matches (a recursive pair of two types made the fixed
	// point enumerate without end); while a definition_heads_scope lives,
	// the heads it gives instead
	const std::vector<htref>* heads = api_parse_definition_heads<node>();
	options.definition_heads = heads ? heads
		: definitions<node>::instance().get_definition_heads();
	return options;
}

template <NodeType node>
result<tref> api<node>::get_term(const std::string& input, bool simplified) {
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref e, tau::get(input, get_options<node>(tau::bf, simplified)));
		// streams classified as in get_formula: a stream's direction is
		// part of its node, so an unstamped o1[t] matches no stamped one
		if (!e) r.error(code::parse_error, "Failed to parse term");
		else    r = resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), e);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

// Only a standalone question keeps free time and starts its statements
// at step zero. An update (one formula or several statements) and the
// history it follows are read at their own steps.
enum class formula_use { expression, solve, revision, statements };

template <NodeType node>
result<tref> read_formula_input(const std::string& input, formula_use use,
	bool simplified = true, bool check_time = false,
	subtree_map<node, size_t>* types = nullptr)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		const bool as_specification = use == formula_use::statements;
		auto opts = get_options<node>(as_specification
			? tau::spec : tau::wff, simplified);
		opts.global_scope = types;
		opts.keep_free_time = opts.start_at_zero =
			use == formula_use::expression || use == formula_use::solve;
		if (check_time) opts.check_spec_time = check_spec_time<node>;
		opts.asks_functions = use == formula_use::solve;
		if (opts.asks_functions)
			opts.operator_facts = tau::facts_place::conjunct;
		TAU_TRY(tref fm, tau::get(input, opts));
		// the main formula, with the definitions of the text applied
		if (as_specification && fm) {
			TAU_TRY(auto read, tau_lang::get_nso_rr<node>(
				*definitions<node>::instance().get_io_context(), fm));
			TAU_TRY(fm, nso_rr_apply<node>(read));
			if (fm && !tau::get(fm).is(tau::wff))
				return r.with_assert_check_error(code::parse_error,
					"the text is a term, not a formula",
					{{label::value, truncate_for_message(input)}});
		}
		if (!fm) {
			return r.with_assert_check_error(code::parse_error, "Failed to parse formula");
		}
		// A bare formula needs the stream directions a spec already has.
		return r.with_assert_check_value(resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), fm));
	});
}

template <NodeType node>
result<tref> api<node>::get_formula(const std::string& input, bool simplified) {
	return read_formula_input<node>(input, formula_use::expression, simplified);
}

// Parses @p text as a definition whose body is a @p body_type or a ref, and
// registers it. Validated before registering, so a rejected definition
// never reaches the global store. @p kind names the definition in errors.
template <NodeType node>
result<tref> register_definition(const std::string& text,
	typename node::type body_type, std::string_view kind)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref def, tau::get(text,
		get_options<node>(tau::rec_relation, true)));
	if (!def) return r.with_assert_check_error(code::parse_error,
		"Failed to parse " + std::string(kind) + " definition");
	// The second child of a rec_relation is the body; a ref body may
	// resolve to a body of the kind later.
	auto nt = tau::get(def)[1].get_type();
	if (nt != body_type && nt != tau::ref)
		return r.with_assert_check_error(code::invalid_argument,
			"Not a " + std::string(kind) + " definition");
	r.merge(api<node>::add_definition(tau::get(def).first(),
		tau::get(def).second()));
	if (r.has_error()) {
		DBG(assert(r.is_well_formed());)
		return r;
	}
	return r.with_assert_check_value(def);
}

template <NodeType node>
result<tref> api<node>::get_function_def(const std::string& function_def, [[maybe_unused]] bool simplified) {
	return with_budget<node>([&] {
		return register_definition<node>(function_def, tau::bf,
			"function");
	});
}

template <NodeType node>
result<tref> api<node>::get_predicate_def(const std::string& predicate_def, [[maybe_unused]] bool simplified) {
	return with_budget<node>([&] {
		// TODO we could pre resolve all refs to wff
		return register_definition<node>(predicate_def, tau::wff,
			"predicate");
	});
}

template <NodeType node>
result<tref> api<node>::get_stream_def(const std::string& stream_def) {
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref def, tau::get(stream_def, get_options<node>(tau::stream_def, true)));
		if (!def) r.error(code::parse_error, "Failed to parse stream definition");
		else      r = tau::trim(def);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::get_spec(const std::string& src) {
	return get_spec(src, false);
}

template <NodeType node>
result<tref> api<node>::get_spec_as_written(const std::string& src) {
	return get_spec(src, true, true);
}

template <NodeType node>
result<bool> check_spec_time(tref spec);

// Adds what classify_parse_error can say of @p text, which did not parse, to
// the errors of @p r: that `and` is written `&&`, say.
// @p stop is where the parser gave up in @p text (tau_spec::failed_at), npos
// when that is not known; most hints are about that place, and are left out
// without it.
template <NodeType node, typename T>
void add_parse_hint(result<T>& r, const std::string& text,
	size_t stop = std::string::npos)
{
	const typed_text_scope typed(text, &is_declared_stream<node>);
	std::string hint = command_in_specification_note(text, stop);
	if (hint.empty())
		hint = classify_parse_error<node>(text, {}, { .offset = stop });
	if (!hint.empty()) r.error(code::parse_error, "Hint: " + hint);
}

// Adds to the errors of @p r, whose specification @p text was refused because
// one of its statements is a term, that this is a command of the REPL:
// `set charvar off.` reads as a product of variables.
template <typename T>
void add_command_statement_hint(result<T>& r, const std::string& text) {
	const report& rep = r.report();
	if (std::ranges::none_of(rep.nodes(), [&rep](const auto& n) {
		return rep.str(n.key).starts_with(several_statements_with_a_term); }))
			return;
	const std::string note = command_in_specification_note(text,
		std::string::npos);
	if (!note.empty()) r.error(code::parse_error, "Hint: " + note);
}

// Both a verdict and an interpreter report where the specification
// stopped parsing. A speculative read with a term fallback stays quiet.
template <NodeType node, typename T>
bool parse_specification(tau_spec<node>& spec, const std::string& src,
	result<T>& r)
{
	if (spec.parse(src)) return true;
	for (const auto& error : spec.errors()) r.error(code::parse_error, error);
	if (!r.has_error()) r.error(code::parse_error, messages::failed_to_parse_spec);
	add_parse_hint<node>(r, src, spec.failed_at());
	DBG(assert(r.is_well_formed());)
	return false;
}

template <NodeType node>
result<tref> api<node>::get_spec(const std::string& src, bool as_written,
	bool check_time, typename tree<node>::facts_place facts)
{
	return with_budget<node>([&] {
		result<tref> r;
		tau_spec<node> spec;
		if (as_written) spec.keep_as_written();
		if (check_time) spec.check_spec_time(check_spec_time<node>);
		spec.take_operator_facts(facts);
		if (!parse_specification(spec, src, r)) return r;
		const auto s = r.merge_take(spec.get());
		if (!s) {
			add_command_statement_hint(r, src);
			return r;
		}
		if (!*s) r.error(code::parse_error, messages::failed_to_parse_spec);
		else r = *s;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<size_t> api<node>::add_definition(tref head, tref body) {
	return with_budget<node>([&] {
		result<size_t> r;
		LOG_TRACE << "add_definition/head: " << LOG_VAL(head);
		LOG_TRACE << "add_definition/body: " << LOG_VAL(body);
		if (!head || !body) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		auto& defs = definitions<node>::instance();
		// Checked before it is stored, as the REPL checks one: typed
		// against the registered heads -- a definition read raw
		// (simplified = false) or built by hand is typed for the check
		// only, and stored as given -- then against the registered
		// rules (validate_new_definition). A refused definition leaves
		// the store as it was.
		auto inferred = infer_ba_types<node>(
			tau::get(tau::rec_relation, head, body), nullptr,
			defs.get_definition_heads(),
			{ .use_defaults = false, .diagnostics = &r.report() });
		if (!inferred.first)
			return r.with_assert_check_error(code::type_error,
				"type inference produced no tree");
		const auto& typed = tau::get(inferred.first);
		TAU_TRY(bool valid, validate_new_definition<node>(
			defs.get_sym_defs(), typed.first(), typed.second()));
		(void)valid;
		// AP1-6: 1-based, so the first definition is not 0.
		return r.with_assert_check_value(defs.state(
			tau::geth(head), tau::geth(body)) + 1);
	});
}

template <NodeType node>
void api<node>::reset_definitions() {
	definitions<node>::instance().clear();
}

template <NodeType node>
bool api<node>::released(const interpreter<node>& i) {
	return i.resets_at_build != interpreter<node>::resets;
}

template <NodeType node>
size_t api<node>::reset() {
	++interpreter<node>::resets;
	reset_definitions();
	run_reset_hooks();
	const size_t before = tref_count();
	std::unordered_set<tref> keep;
	// The Tau-BDD store holds raw Tau trefs and handles reach it from Tau
	// nodes (BDD_IDs), so the two are swept together.
	tau_term_bdd<node>::collect_with_tau(keep);
	const size_t after = tref_count();
	// keep holds every survivor only when the sweep ran (see
	// interpreter::maybe_gc); the constants no survivor names go then
	if (keep.size() == after) ba_constants<node>::collect(keep);
	return before > after ? before - after : 0;
}

template <NodeType node>
result<tref> api<node>::get_definition(const std::string& definition, bool simplified) {
	return with_budget<node>([&] {
		result<tref> r;
		LOG_TRACE << "get_definition/definition: " << LOG_VAL(definition);
		TAU_TRY(tref def, tau::get(definition, get_options<node>(tau::rec_relation, simplified)));
		if (!def) {
			return r.with_assert_check_error(code::parse_error, "Failed to parse definition");
		}
		LOG_DEBUG << "Parsed definition: " << LOG_FM(def);
		auto added = add_definition(tau::get(def).first(), tau::get(def).second());
		r.merge(std::move(added));
		if (r.has_error()) {
			DBG(assert(r.is_well_formed());)
			return r;
		}
		return r.with_assert_check_value(def);
	});
}

template <NodeType node>
result<tref> api<node>::get_spec_or_term(const std::string& expression, bool simplified) {
	return with_budget<node>([&] {
		result<tref> r;
		// Try parsing as a full spec first (which handles multiline and
		// formula inputs); fall back to a bare bf term if that fails.
		// A spec that parses keeps its report, its warnings included. A
		// failed spec attempt is quiet: its parse errors reach the report
		// only when the term fallback also fails, so a bare term carries
		// no spurious errors.
		tau_spec<node> spec;
		result<tref> spec_r;
		tref expr = nullptr;
		if (spec.parse(expression)) {
			spec_r = spec.get();
			if (spec_r.has_value()) expr = spec_r.value();
		} else {
			// parse() returns a plain bool, so its report channel is
			// spec_r.
			for (const auto& error : spec.errors())
				spec_r.error(code::parse_error, error);
		}
		if (expr) {
			r.merge(std::move(spec_r));
			return r.with_assert_check_value(expr);
		}
		auto term_val = r.merge_take(get_term(expression, simplified));
		if (!term_val) {
			r.merge(std::move(spec_r));
			DBG(assert(r.is_well_formed());)
			return r;
		}
		return r.with_assert_check_value(std::move(*term_val));
	});
}

// A substitution leaves a term as written until the pattern and the
// replacement can be stamped against the same streams as the input.
template <NodeType node>
result<tref> parse_expression(const std::string& text,
	typename tree<node>::get_options& opts, bool stamp_terms)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref e, tau::get(text, opts));
	if (!e) return r.with_assert_check_error(code::parse_error,
		messages::failed_to_parse_formula_or_term);
	e = tau::trim(e);
	if (stamp_terms || tau::get(e).is(tau::wff))
		e = resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), e);
	if (!e) return r.with_assert_check_error(code::internal_error,
		messages::failed_to_parse_formula_or_term);
	return r.with_assert_check_value(e);
}

template <NodeType node>
result<tref> read_formula_or_term(const std::string& expr, bool simplified,
	bool check_time, bool keep_free_time = false,
	typename tree<node>::facts_place facts
		= tree<node>::facts_place::refused)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		auto opts = get_options<node>(tau::fm_or_term, simplified);
		opts.keep_free_time = keep_free_time;
		opts.operator_facts = facts;
		if (check_time) opts.check_spec_time = check_spec_time<node>;
		return parse_expression<node>(expr, opts, true);
	});
}

template <NodeType node>
result<tref> api<node>::get_formula_or_term(const std::string& expr, bool simplified) {
	return read_formula_or_term<node>(expr, simplified, false, true);
}

// Querying
// ------------------------------------------------------------

template <NodeType node>
bool api<node>::contains(tref expression, typename node::type nt) {
	if (!expression) return false;
	bool found = false;
	const auto searcher = [&nt, &found](tref n) -> bool {
		if (tau::get(n).get_type() == nt) return found = true, false;
		return true;
	};
	// searcher's answer depends only on a node's own type, so it gives the
	// same result for every occurrence of a shared subtree -- search_unique
	// is sound here and avoids revisiting shared subtrees.
	pre_order<node>(expression).search_unique(searcher);
	return found;
}

template <NodeType node>
bool api<node>::is_term(tref term) {
	return term && tau::get(term).is_term();
}

template <NodeType node>
bool api<node>::is_formula(tref fm) {
	return fm && tau::get(fm).is(tau::wff);
}

// Using definitions
// ------------------------------------------------------------

// Read the rules with their calls, which give them the types they leave open:
// all of them and the main expression are one specification. get_nso_rr checks
// the resulting heads against the calls in the main expression and in every
// body it will use.
template <NodeType node>
result<tref> api<node>::apply_definitions(tref expr, const rewriter::rules& rules) {
	result<tref> r;
	if (!expr) return r.with_error(code::invalid_argument,
		messages::invalid_arguments);
	if (tau::get(expr).is(tau::start) && tau::get(expr).child_is(tau::spec))
		expr = tau::get(expr).first();
	if (!rules.empty()) {
		use_hooks_guard<node> hooks_off(false);
		const tref joined = join_registered_definitions<node>(expr, rules);
		if (joined != expr) {
			const text_around_scope scope(joined);
			const tref typed = infer_ba_types<node>(joined, nullptr, nullptr,
				{ .use_defaults = false, .diagnostics = &r.report(),
					.comparisons_wait = true }).first;
			if (!typed) {
				if (!r.has_error()) r.error(code::type_error,
					"type inference produced no tree");
				return r;
			}
			expr = canonize_quantifier_ids<node>(typed);
		}
	}
	TAU_TRY(auto read, get_nso_rr(expr));
	TAU_TRY(tref applied, nso_rr_apply<node>(read));
	TAU_TRY(tref resolved, second_order::resolve_values<node>(applied));
	return r.with_value(resolved);
}

template <NodeType node>
result<tref> api<node>::apply_def(tref def, tref expr) {
	return with_budget<node>([&] {
		return apply_defs(subtree_set<node>{ def }, expr);
	});
}

template <NodeType node>
result<tref> api<node>::apply_defs(subtree_set<node> defs, tref expr) {
	return with_budget<node>([&] {
		rewriter::rules rules;
		for (tref def : defs) if (def) {
			const auto& t = tau::get(def);
			if (t.is(tau::rec_relation))
				rules.emplace_back(tau::geth(t.first()), tau::geth(t.second()));
		}
		return apply_definitions(expr, rules);
	});
}

template <NodeType node>
result<tref> api<node>::apply_all_defs(tref expr) {
	return with_budget<node>([&] {
		auto& defs = definitions<node>::instance();
		if (!expr || !defs.size() || !tau::get(expr).find_top(is<node, tau::ref>))
			return apply_definitions(expr, {});
		return apply_definitions(expr, defs.get_sym_defs());
	});
}

// Printing
// ------------------------------------------------------------

template <NodeType node>
std::ostream& api<node>::print(std::ostream& os, tref expression) {
	if (!expression) return os;
	return tau::get(expression).print(os);
}

template <NodeType node>
std::string api<node>::to_str(tref expression) {
	if (!expression) return "";
	return tau::get(expression).to_str();
}

// Substitution
// ------------------------------------------------------------

// The one place every substitution passes: the two overloads below end here,
// and the REPL's `s` and `i` and the handle and string overloads end in one
// of them. @p r holds the result as built with hooks off, so nothing in it
// is folded yet. It is typed as a whole by the inference every parsed input
// passes (without default types, as this API parses), and that inference
// refuses a Boolean operator on points (qlt) wherever the type of the
// operands comes from: an annotation, a definition, a history entry, the
// other side of an equation. Only the typed result is rebuilt with the hooks.
// A result that cannot be typed is an error and no tree: the hooks would
// fold `{2}:qlt & {2}:qlt` to `{2}:qlt` and `k() & k() = k()` to T.
template <NodeType node>
void type_then_fold(result<tref>& r) {
	using tau = tree<node>;
	if (!r.has_value() || !r.value()) return;
	tref built = r.value();
	auto& defs = definitions<node>::instance();
	tref typed = infer_ba_types<node>(built, defs.get_global_scope(),
		defs.get_definition_heads(), { .use_defaults = false,
			.diagnostics = &r.report() }).first;
	if (!typed) {
		// an error drops the value r holds
		r.error(code::type_error,
			"Substitution rejected: the result is not well-typed",
			{{label::value, truncate_for_message(
				tau::get(built).to_str())}});
		return;
	}
	if (has_division<node>(typed)) { r = typed; return; }
	// A result its text does not type in full is returned as built, not
	// folded, as the REPL keeps it: the hooks would fold an untyped `x & x`
	// as a Boolean meet, and a later substitution that makes x a qlt point
	// would meet no meet to refuse (`x & x = z` with z / w gave `x = w`,
	// and then w / {2}:qlt gave `x = { 2 }:qlt`).
	if (tau::get(typed).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::variable) && (t.get_ba_type() == 0
			|| t.get_ba_type() == untyped_type_id<node>());
	})) { r = typed; return; }
	// The hooks keep the constants of a Boolean combination apart. One of
	// constants alone (`{1}:bv[2] & {2}:bv[2]'`) becomes its value, so that
	// the comparison it stands in folds; the rest stays as substituted.
	auto value_of_constants = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()
			|| is_tau_type<node>(t.get_ba_type())
			|| (!t.child_is(tau::bf_and) && !t.child_is(tau::bf_or)
				&& !t.child_is(tau::bf_xor) && !t.child_is(tau::bf_neg))
			|| t.find_top([](tref m) {
				const auto& c = tau::get(m);
				return !c.is(tau::bf) && !c.is(tau::ba_constant)
					&& !c.is(tau::bf_and) && !c.is(tau::bf_or)
					&& !c.is(tau::bf_xor) && !c.is(tau::bf_neg)
					&& !c.is(tau::bf_t) && !c.is(tau::bf_f);
			})) return n;
		return fuse_constants<node>(n);
	};
	const tref folded = reget_read_now<node>(typed);
	const tref valued = pre_order<node>(folded)
		.apply_unique(value_of_constants);
	r = valued == folded ? folded : reget_read_now<node>(valued);
}

// Only the single-pattern call warns about an absent match. Keep the
// tree's direct one-pair path, which needs no intermediate map.
template <NodeType node, typename Patterns>
result<tref> substitute_in(tref expr, const Patterns& that_with) {
	using tau = tree<node>;
	constexpr bool single = std::is_same_v<Patterns, std::pair<tref, tref>>;
	result<tref> r;
	auto invalid = [&] {
		return r.with_assert_check_error(code::invalid_argument,
			messages::invalid_arguments);
	};
	if (!expr) return invalid();
	if constexpr (single)
		if (!that_with.first || !that_with.second) return invalid();
	{
		use_hooks_guard<node> hooks_off(false);
		const bool term = api<node>::is_term(expr);
		auto compatible = [term](tref that, tref with) {
			const bool t = api<node>::is_term(that);
			return t == api<node>::is_term(with) && (!term || t);
		};
		const auto& ctx = *definitions<node>::instance().get_io_context();
		bool renumber = false, warn = false;
		tref s;
		if constexpr (single) {
			auto [that, with] = that_with;
			LOG_TRACE << "substitute/expr: " << LOG_FM(expr);
			LOG_TRACE << "substitute/that: " << LOG_FM(that);
			LOG_TRACE << "substitute/with: " << LOG_FM(with);
			if (!compatible(that, with)) return invalid();
			expr = resolve_io_vars<node>(ctx, expr);
			that = resolve_io_vars<node>(ctx, that);
			with = resolve_io_vars<node>(ctx, with);
			s = tau::get(expr).substitute(that, with);
			renumber = s && tau::get(with).find_top(
				is_logical_or_functional_quant<node>);
			warn = that != with;
		} else {
			// All matches are against the original expression. Two
			// structurally equal patterns would be ambiguous.
			expr = resolve_io_vars<node>(ctx, expr);
			subtree_map<node, tref> changes;
			for (auto [raw_that, raw_with] : that_with) {
				if (!raw_that || !raw_with) return invalid();
				tref that = resolve_io_vars<node>(ctx, raw_that);
				tref with = resolve_io_vars<node>(ctx, raw_with);
				if (!compatible(that, with) || !changes.emplace(that, with).second)
					return invalid();
				if (tau::get(with).find_top(is_logical_or_functional_quant<node>))
					renumber = true;
			}
			s = tau::get(expr).substitute(changes);
		}
		if (s && renumber) s = canonize_quantifier_ids<node>(s);
		if (!s) return r.with_assert_check_error(code::internal_error,
			"Substitution failed");
		if (ltl_finite_routing()) {
			TAU_TRY_VOID(refuse_orders_over_bits<node>(s));
		}
		if constexpr (single) {
			LOG_TRACE << "substitute/s: " << LOG_FM(s);
		}
		r = s;
		if (warn && s == expr)
			r.warning("the pattern does not occur in the expression");
	}
	type_then_fold<node>(r);
	DBG(assert(r.is_well_formed());)
	return r;
}

template <NodeType node>
result<tref> api<node>::substitute(tref expr, tref that, tref with) {
	return with_budget<node>([&] {
		return substitute_in<node>(expr, std::pair{that, with});
	});
}

template <NodeType node>
result<tref> api<node>::substitute(tref expr, std::map<tref, tref> that_with) {
	return with_budget<node>([&] { return substitute_in<node>(expr, that_with); });
}

template <NodeType node>
rewriter::rules registered_definitions_called(tref fm,
	const rewriter::rules& registered);

template <NodeType node>
bool keep_division(tref& fm, result<tref>& r);

// A normal form of @p expr: simplified with the registered definitions it
// calls (join_registered_definitions), its definitions applied, then
// @p on_wff for a formula and @p on_bf for a term; @p name names the form
// in the error a null result gives. A form that @p keeps_comparisons loses no
// quotient whose divisor can be 0.
template <NodeType node, typename W, typename B>
result<tref> normal_form(tref expr, W&& on_wff, B&& on_bf,
	std::string_view name, bool keeps_comparisons = false)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref simplified, api<node>::simplify(
		join_registered_definitions<node>(expr)));
	TAU_TRY(tref a, api<node>::apply_all_defs(simplified));
	if (!keeps_comparisons && keep_division<node>(a, r)) return r.with_value(a);
	tref n = nullptr;
	switch (tau::get(a).get_type()) {
	case tau::wff: { TAU_TRY(n, on_wff(a)); break; }
	case tau::bf:  { TAU_TRY(n, on_bf(a)); break; }
	default: return r.with_assert_check_error(code::invalid_argument,
			messages::invalid_arguments);
	}
	if (!n) return r.with_assert_check_error(code::internal_error,
		std::string(name) + " conversion failed");
	return r.with_assert_check_value(n);
}

// Normal forms
// ------------------------------------------------------------

// @p form of @p a without fex and fall, also over the calls of a function without a
// definition (with_types_from_calls).
template <NodeType node, typename F>
result<tref> without_functional_quantifiers(tref a, F&& form) {
	return with_types_from_calls<node>(a, definitions<node>::instance().get_sym_defs(),
		[&form](tref fm) -> result<tref> {
			return form(eliminate_functional_quantifiers<node>(fm)); },
		is_functional_quantifier<node>);
}

template <NodeType node>
result<tref> api<node>::boole_normal_form(tref expr) {
	return with_budget<node>([&] {
		// Simplify, apply all registered definitions, then compute BNF
		result<tref> r;
		TAU_TRY(auto simplified, simplify(
			join_registered_definitions<node>(expr)));
		TAU_TRY(auto applied, apply_all_defs(simplified));
		if (keep_division<node>(applied, r)) return r.with_value(applied);
		TAU_TRY(tref b, without_functional_quantifiers<node>(applied,
			tau_lang::boole_normal_form<node>));
		if (!b) r.error(code::internal_error, "Boole normal form conversion failed");
		else    r = b;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node, bool cnf, bool wff>
result<tref> reduced_normal_form(tref a) {
	result<tref> r;
	TAU_TRY(auto form, (cnf ? to_cnf<node, wff>(a) : to_dnf<node, wff>(a)));
	TAU_TRY(tref reduced, (reduce<node, cnf>(form)));
	return r.with_assert_check_value(reduced);
}

template <NodeType node>
result<tref> api<node>::dnf(tref expr) {
	return with_budget<node>([&] {
		return normal_form<node>(expr, reduced_normal_form<node, false, true>,
			reduced_normal_form<node, false, false>, "DNF");
	});
}

template <NodeType node>
result<tref> api<node>::cnf(tref expr) {
	return with_budget<node>([&] {
		return normal_form<node>(expr, reduced_normal_form<node, true, true>,
			reduced_normal_form<node, true, false>, "CNF");
	});
}

template <NodeType node>
result<tref> api<node>::nnf(tref expr) {
	return with_budget<node>([&] {
		// wff: full NNF via De Morgan; bf: push negation into sub-terms
		return normal_form<node>(expr,
			[](tref a) { return result<tref>(to_nnf<node>(a)); },
			[](tref a) {
				return result<tref>(push_negation_in<node, false>(a));
			}, "NNF", true);
	});
}

template <NodeType node>
result<tref> api<node>::onf(tref expr, tref var) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!var) return r.with_assert_check_error(
			code::invalid_argument, messages::invalid_arguments);
		// No simplify() here -- see the declaration's comment.
		TAU_TRY(tref a, apply_all_defs(expr));
		if (!tau::get(a).is(tau::wff)) {
			r.error(code::invalid_argument, no_formula_message<node>(a));
			DBG(assert(r.is_well_formed());)
			return r;
		}
		if (keep_division<node>(a, r)) return r.with_value(a);
		TAU_TRY(tref o, tau_lang::onf<node>(a, var));
		if (!o) r.error(code::internal_error, "ONF conversion failed");
		else    r = fuse_constants<node>(o);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::pnf(tref expr) {
	return with_budget<node>([&] {
		if (!expr) {
			result<tref> r;
			return r.with_assert_check_error(code::invalid_argument,
				messages::invalid_arguments);
		}
		// Prenexing moves the binders of a formula; a term has none to
		// move (fall and fex are terms and stay in it).
		return normal_form<node>(expr,
			[](tref a) -> result<tref> {
				return tau_lang::pnf<node>(a);
			},
			[](tref) -> result<tref> {
				result<tref> r;
				return r.with_assert_check_error(
					code::invalid_argument,
					"Prenex normal form is given for a "
					"formula, not for a term");
			}, "PNF");
	});
}

template <NodeType node>
result<tref> api<node>::mnf(tref expr) {
	return with_budget<node>([&] {
		return normal_form<node>(expr,
			[](tref a) {
				return without_functional_quantifiers<node>(a,
					[](tref fm) -> result<tref> {
						result<tref> r;
						TAU_TRY(tref canonical,
							bf_reduce_canonical<node>()(fm));
						TAU_TRY(auto dn, to_dnf<node>(canonical));
						TAU_TRY(auto red, reduce<node>(dn));
						return r.with_assert_check_value(
							unequal_to_not_equal<node>(red));
					});
			},
			[](tref a) {
				return without_functional_quantifiers<node>(a,
					[](tref term) { return bf_reduced_dnf<node>(term); });
			}, "MNF");
	});
}

// Procedures
// ------------------------------------------------------------

template <NodeType node>
result<tref> api<node>::syntactic_term_simplification(tref term) {
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(auto simplified, simplify(term));
		tref s = syntactic_path_simplification<node>(simplified);
		if (!s) r.error(code::internal_error, "Syntactic term simplification failed");
		else    r = s;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::syntactic_formula_simplification(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(auto simplified, simplify(fm));
		TAU_TRY(tref s,
			tau_lang::syntactic_formula_simplification<node>(simplified));
		if (!s) r.error(code::internal_error, "Syntactic formula simplification failed");
		else    r = s;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::normalize_formula(tref fm) {
	return with_budget<node>([&] {
		return formula_normal_form(fm, false);
	});
}

/** @internal @copydoc api::formula_normal_form @endinternal */
template <NodeType node>
result<tref> api<node>::formula_normal_form(tref fm, bool refuse_unresolved) {
	result<tref> r;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "normalize_formula/fm: " << LOG_FM(fm);
	LOG_DEBUG << "Definitions in use: "
		<< LOG_VAL(definitions<node>::instance().get_sym_defs());

	TAU_TRY(fm, simplify(join_registered_definitions<node>(fm)));
	if (keep_division<node>(fm, r)) return r.with_value(fm);
	TAU_TRY(auto nso_rr, get_nso_rr(fm));
	if (!nso_rr.main || tau::get(nso_rr.main).is(tau::bf)) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// normalizer(nso_rr) in two parts, with the calls that no definition takes
	// looked at between them: the definitions applied, then the formula they
	// give normalized
	TAU_TRY_OR(tref applied, nso_rr_apply<node>(nso_rr),
		code::internal_error, "Failed to apply recurrence relations");
	if (refuse_unresolved) {
		TAU_TRY(applied, refuse_unresolved_calls<node>(applied,
			nso_rr.rec_relations));
	}
	TAU_TRY_OR(r, with_types_from_calls<node>(applied, nso_rr.rec_relations,
		[](tref asked) { return normalizer<node>(asked); }),
		code::internal_error, "Normalization failed");
	DBG(assert(r.is_well_formed());)
	return r;
}

template <NodeType node>
result<tref> api<node>::normalize_term(tref term) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!term) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		LOG_TRACE << "normalize_term/term: " << LOG_FM(term);
		TAU_TRY(term, simplify(join_registered_definitions<node>(term)));
		LOG_DEBUG << "Term after type inference and simplification: "
			<< LOG_FM(term);
		TAU_TRY(auto nso_rr, get_nso_rr(term));
		tref main = nso_rr.main->get();
		if (!main || !tau::get(main).is(tau::bf)) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		if (contains(main, tau::ref)) { TAU_TRY(main, nso_rr_apply<node>(nso_rr)); }
		TAU_TRY(tref n, with_types_from_calls<node>(main, nso_rr.rec_relations,
			bf_normalizer_without_rec_relation<node>));
		LOG_TRACE << "normalize_term/n: " << LOG_FM(n);
		r = n;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

namespace api_detail {

// The quantifiers of the formula @p fm, its definitions applied, pushed inward and, with
// @p eliminate, eliminated.
template <NodeType node>
result<tref> with_quantifiers_reduced(tref fm, bool eliminate) {
	using tau = tree<node>;
	result<tref> r;
	if (keep_division<node>(fm, r)) return r.with_value(fm);
	// Inversion uses the written arithmetic, so widen first. Widening
	// needs each constant in one piece.
	TAU_TRY(fm, pack_widen_arithmetic<node>(fuse_constants<node>(fm)));
	tref e = nullptr, question = nullptr;
	{
		// the widened atoms are computed at the width of their types
		[[maybe_unused]] pack_own_width_scopes<node> own_widths;
		TAU_TRY(question, api<node>::simplify(fm));
		TAU_TRY(e, pack_ask_over_carriers<node>(question,
			[](tref asked) {
				return anti_prenexing::anti_prenex<node>(asked); }));
		e = off_marked_as<node>(question,
			decide_closed_functional_parts<node>(e));
	}
	TAU_TRY(e, pack_pin_atom_widths<node>(e));
	if (!eliminate) return r.with_assert_check_value(e);
	// Count competing inequations only on the final result, after
	// pinning widths, so its subtraction is never widened.
	e = off_marked_as<node>(question,
		anti_prenexing::count_competing<node>(e));
	// The answer is equivalent even if a quantifier had to stay.
	for (tref q : tau::get(e).select_top(is_child_quantifier<node>)) {
		const auto& b = tau::get(q)[0];
		std::string why;
		if (tau::get(b.second()).find_top(is_temporal_quantifier<node>))
			why = "its scope holds a temporal operator";
		else if (pack_type_has_arith_ops<node>(
				tau::get(b.first()).get_ba_type()))
			why = "its arithmetic scope was neither decided by the "
				"solver nor blasted";
		else why = "no elimination step applies to its scope";
		r.warning("quantifier elimination kept a quantifier, as "
			+ why + ": " + truncate_for_message(TAU_TO_STR(q)));
	}
	if (tau::get(e).find_top(is_functional_quantifier<node>))
		r.warning("not every quantifier could be eliminated");
	return r.with_assert_check_value(e);
}

template <NodeType node>
result<tref> reduce_quantifiers(tref fm, bool eliminate) {
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		if (!fm) return r.with_assert_check_error(code::invalid_argument,
			messages::invalid_arguments);
		if (!eliminate) return with_quantifiers_reduced<node>(fm, false);
		// A term would come back unchanged. A result type alone cannot
		// tell us whether a function is determined by its values at 0 and 1.
		if (!tau::get(fm).is(tau::wff))
			return r.with_assert_check_error(code::invalid_argument,
				no_formula_message<node>(fm));
		TAU_TRY(fm, api<node>::apply_all_defs(fm));
		TAU_TRY(fm, refuse_calls_beside_definitions<node>(fm));
		TAU_TRY(tref e, with_types_from_calls<node>(fm, {}, [](tref asked) {
			return with_quantifiers_reduced<node>(asked, true); }));
		return r.with_assert_check_value(e);
	});
}

} // namespace api_detail

template <NodeType node>
result<tref> api<node>::anti_prenex(tref fm) {
	return api_detail::reduce_quantifiers<node>(fm, false);
}

template <NodeType node>
result<tref> api<node>::eliminate_quantifiers(tref fm) {
	return api_detail::reduce_quantifiers<node>(fm, true);
}

// Only open queries need the whole-query shortcut. All closed questions
// reach the same partition after expansion, widening and carrier conversion.
template <NodeType node>
bool is_whole_query_ba_solvable(tref fm) {
	return fm && !tree<node>::get(fm).find_top(is_temporal_quantifier<node>)
		&& pack_can_solve<node>(fm) && !get_free_vars<node>(fm).empty();
}

/// Fast path for sat/unsat; nullopt when it does not apply or is undecided.
template <NodeType node>
std::optional<bool> ba_fast_path_sat(tref fm) {
	if constexpr (!pack_has_arithmetic_theory_v<node>) return std::nullopt;
	else {
	if (!is_whole_query_ba_solvable<node>(fm)) return std::nullopt;
	// nullopt already covers both translation failure and an unknown answer.
	auto status = pack_sat_status<node>(fm);
	// A statement that reads a stream at a relative step holds at every
	// step its temporal operator reads it at, while the one-step query
	// reads each stream atom (o1[t], o1[t-1], i1[t]) as an independent
	// existential: steps lose their link and the solver picks the inputs.
	// That relaxation keeps unsat sound but not sat.
	if (status.has_value() && *status && has_temp_var<node>(fm))
		return std::nullopt;
	if (status) TAU_LOG_METHOD << "The algebra decided the whole formula";
	return status;
	}
}

/// A formula, or a spec whose main part is a formula: the roots the
/// decision procedures accept (normalize_formula unwraps a spec).
template <NodeType node>
bool is_formula_or_spec_root(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	if (!fm) return false;
	const auto& t = tau::get(fm);
	// a spec whose main is a term of type tau is decided as that term,
	// the set of programs it denotes
	return t.is(tau::wff)
		|| (t.is(tau::spec) && ((tt(fm) | tau::main | tau::wff | tt::ref)
			|| (tt(fm) | tau::main | tau::bf | tt::ref)));
}

/// A bare set of programs or the one in the main part of a specification.
template <NodeType node>
tref tau_term_of(tref fm) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (fm && tau::get(fm).is(tau::start) && tau::get(fm).child_is(tau::spec))
		fm = tau::get(fm).first();
	if (fm && tau::get(fm).is(tau::spec))
		fm = tt(fm) | tau::main | tau::bf | tt::ref;
	return fm && tau::get(fm).is(tau::bf)
		&& is_tau_type<node>(tau::get(fm).get_ba_type()) ? fm : nullptr;
}

/// Whether the formula @p written, or the command around it, holds a semantic
/// operator of its own: not one in a constant's braces or in a definition.
template <NodeType node>
bool has_semantic_operator(tref written) {
	using tau = tree<node>;
	return written && tau::get(written).find_top_until(
		is_semantic_operator<node>, is<node>({tau::bf, tau::rec_relation}));
}

// Check the argument of a command after typing and resolving calls. The
// semantic operators also compile to terms, so keep the formula as written
// beside the value. Never descend into a comparison or a constant's body.
template <NodeType node>
result<void> command_formula(tref value, tref written) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<void> r;
	auto main = [](tref f) {
		if (f && tau::get(f).is(tau::start)) f = tau::get(f).first();
		return f && tau::get(f).is(tau::spec)
			? (tt(f) | tau::main | tt::first | tt::ref) : f;
	};
	tref arg = main(value);
	if (arg && tau::get(arg).is(tau::wff))
		arg = tt(arg) | tau::wff_ref | tau::bf | tt::ref;
	const tref term = tau_term_of<node>(arg);
	// A free name already has its own diagnostic.
	if (!term || tau::get(term).find_top(is<node, tau::variable>))
		return r.with_value();
	size_t kind = tau::run_cmd; // a specification file is played or generated
	if (written && tau::get(written).is(tau::cli_command)) {
		const auto& cmd = tau::get(written)[0];
		kind = cmd.get_type();
		written = cmd.find_top(is<node>({tau::spec, tau::wff, tau::bf}));
	}
	written = main(written);
	if (written && tau::get(written).is(tau::wff)
		&& has_semantic_operator<node>(written)) return r.with_value();
	const std::string why = "A value of type tau is a set of programs. "
		"This command needs a formula. ";
	if (kind == tau::run_cmd)
		return r.with_error(code::invalid_argument, why
			+ "Write the specification without the braces. Combine "
			  "specifications with &&&, ||| and -.");
	const std::string name = tau::get(written ? written : term).to_str();
	const std::string example = name.size() <= 160 ? name : "the value";
	return r.with_error(code::invalid_argument, why + "Write " + example
		+ (kind == tau::valid_cmd ? " = 1 to ask whether every program belongs."
			: " != 0 to ask about the existence of a program."));
}

/// The operands of the intersections at the top of the term of type tau
/// @p term, in the order written: `a & (b & c')` gives a, b and c'. A
/// constant that holds an expression (tau_ba::term) is split as the
/// expression it holds. Each operand is a set; their intersection is
/// @p term.
template <NodeType node>
void tau_intersection_operands(tref term, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(term);
	if (t.is(tau::bf) && t.child_is(tau::bf_and)) {
		tau_intersection_operands<node>(t[0].first(), out);
		tau_intersection_operands<node>(t[0].second(), out);
		return;
	}
	if constexpr (pack_has_tau_ba_v<node>) {
		tref c = t.is(tau::bf) ? tau::trim(term) : nullptr;
		if (c && tau::get(c).is_ba_constant()) {
			tref held = nullptr;
			std::visit([&](const auto& x) {
				using BA = std::decay_t<decltype(x)>;
				if constexpr (is_tau_ba_v<BA>)
					if (x.term && x.term->get()
						&& tau::get(x.term->get()).child_is(tau::bf_and))
						held = x.term->get();
			}, tau::get(c).get_ba_constant());
			if (held) return tau_intersection_operands<node>(held, out);
		}
	}
	out.push_back(term);
}

/// Fast path for validity: fm is valid iff !fm is unsat.
template <NodeType node>
std::optional<bool> ba_fast_path_valid(tref fm) {
	using tau = tree<node>;
	if constexpr (!pack_has_arithmetic_theory_v<node>) return std::nullopt;
	else {
	// Only a formula can be negated; anything else is left to the caller's
	// own shape check (issue #132).
	if (!fm || !tau::get(fm).is(tau::wff)) return std::nullopt;
	if (!is_whole_query_ba_solvable<node>(fm)) return std::nullopt;
	// valid iff the negation is unsat, so the answer inverts.
	if (auto sat = pack_sat_status<node>(tau::build_wff_neg(fm)))
		return !*sat;
	return std::nullopt;
	}
}

template <NodeType node>
result<tref> api<node>::prepare_realizability(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(auto simplified, prepare_decision(fm));
		// G(A) ∧ G(B) ≡ G(A ∧ B): merge top-level G-conjuncts before
		// normalization so the downstream pipeline sees a single wff_always.
		fm = flatten_always_conjuncts<node>(simplified);
		// get_spec_or_term yields a spec for any formula, and normalize_formula
		// unwraps it, so a spec root is as decidable as the formula it wraps.
		if (!is_formula_or_spec_root<node>(fm)) {
			return r.with_assert_check_error(code::invalid_argument, no_formula_message<node>(fm));
		}
		return r.with_assert_check_value(fm);
	});
}

template <NodeType node>
result<tref> api<node>::realizability_target_of(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		// normalize_formula() fails on failures that are reachable from user
		// input: a non-well-founded recurrence, a definition set whose
		// expansion never settles, a fallback type mismatch, or a get_nso_rr
		// failure. is_tau_formula_sat() dereferences its argument immediately,
		// so the failure has to be caught here. A call that none of the
		// definitions of a spec root applies to has none: it is refused
		// before normalization.
		TAU_TRY_OR(tref nf, formula_normal_form(fm, true),
			code::internal_error,
			"the normalizer gave neither a formula nor an error, so "
			"the satisfiability of the formula is not checked");
		// A data quantifier under a full-LTL operator survives normalization;
		// feeding that residue to is_tau_formula_sat breaks its no-quantifier
		// invariant, so route the RAW formula to the LTL-ABA solver instead.
		return r.with_assert_check_value(
			(realizability_has_game_operators<node>(fm)
				&& tau::get(nf).find_top(is_quantifier<node>))
			? fm : nf);
	});
}

template <NodeType node>
result<tref> api<node>::realizability_target(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		if (tref set = tau_term_of<node>(fm)) {
			TAU_TRY(auto compiled, program_set_compile(set));
			fm = compiled.formula;
		}
		const tref written = fm;
		TAU_TRY(fm, prepare_realizability(fm));
		TAU_TRY([[maybe_unused]] bool closed,
			open_specification_refusal<node>(written));
		TAU_TRY(tref target, realizability_target_of(fm));
		return r.with_assert_check_value(target);
	});
}

enum class tree_question { sat, realizable, valid };

template <NodeType node, typename F>
result<bool> verdict_of_tree(tref fm, bool started, tree_question question, F&& decide);
template <NodeType node>
result<tref> decision_input(tref spec, bool started);

template <NodeType node>
result<bool> api<node>::realizable(tref fm, bool started) {
	return with_budget<node>([&] {
		return verdict_of_tree<node>(fm, started, tree_question::realizable,
			[](tref e) { return decide_realizable(e); });
	});
}

// Both sat and realizable ask whether a set holds a program. Only a
// formula needs a choice of procedure. Export strategies only after the
// self-check and the limits have left the answer T.
template <NodeType node, typename F>
result<bool> decide_nonempty(tref fm, F&& formula) {
	strategy_export_scope exports;
	auto verdict = with_budget<node>([&] {
		if (tref set = tau_term_of<node>(fm)) {
			result<bool> r;
			TAU_TRY(bool v, api<node>::program_set_realizable(set));
			return r.with_assert_check_value(v);
		}
		return formula();
	});
	if (verdict.has_value() && verdict.value()) exports.commit(verdict.report());
	return verdict;
}

/** @internal @copydoc api::decide_realizable @endinternal */
template <NodeType node>
result<bool> api<node>::decide_realizable(tref fm) {
	return decide_nonempty<node>(fm, [&] {
		result<bool> r;
		// The verdict joins the report the prefix left in r.
		auto adopt = [&r](result<bool>&& verdict) -> result<bool> {
			auto v = r.merge_take(std::move(verdict));
			if (!v) return std::move(r);
			return r.with_assert_check_value(*v);
		};
		// Every realizable verdict, whichever route below gives it, is
		// checked on a run of the program `run` makes of the specification
		// as written (checked_realizable_verdict), whose clauses are read
		// as prepared. The run reads infinite traces, so a verdict over
		// finite ones is not checked.
		auto checked = [&, written = fm](result<bool>&& verdict) {
			return adopt(checked_realizable_verdict<node>(written, fm,
				std::move(verdict)));
		};
		// A verdict that satisfiability gives: an F means no trace
		// satisfies the formula, so any inputs win for the environment,
		// the counter-strategy `explain` prints.
		auto by_satisfiability = [](bool v) {
			result<bool> s(v);
			if (!v) report_counter_strategy_of_no_model(s.report());
			return s;
		};
		const tref written = fm;
		TAU_TRY(fm, prepare_realizability(fm));
		// A specification is closed: a free variable is refused, not read
		// as a value the system may change at every step. It is looked
		// for as written, before folding or expansion drops one, once the
		// input is known to be a formula.
		TAU_TRY([[maybe_unused]] bool closed,
			open_specification_refusal<node>(written));
		// Whole-query BA fast path; falls through when undecided. It decides
		// SATISFIABILITY (every stream chosen existentially), which equals
		// realizability only when no input stream is involved: over inputs it
		// would answer `(o1:bv[1] = 1) && (i1:bv[1] = 0)` REALIZABLE, although
		// the environment owns i1.
		if (!atom_has_any_input<node>(fm))
			if (auto fast = ba_fast_path_sat<node>(fm); fast.has_value()) {
				return checked(by_satisfiability(fast.value()));
			}
		// The direct fixpoint route reads the formula as written, before
		// normalization changes its shape: the main formula of a spec
		// root, its definitions applied.
		{
			tref main = fm;
			if (tau::get(fm).is(tau::spec)) {
				TAU_TRY(main, apply_all_defs(fm));
			}
			auto fv = r.merge_take(fixpoint_route_realizable<node>(
				inputs_before_start_as_outputs<node>(
					flatten_always_conjuncts<node>(main)), 0));
			if (!fv) return r;
			if (*fv != fixpoint_verdict::not_taken)
				return checked(result<bool>(
					*fv == fixpoint_verdict::realizable));
		}
		// LT-7: the synthesis backend reports "no verdict" as a result<T>
		// error, not an UNREALIZABLE answer; is_ltl_aba_realizable propagates
		// it through r below, same as any other error.
		TAU_TRY(tref target, realizability_target_of(fm));
		// With no input stream the system chooses the whole trace, so a
		// formula is realizable exactly when it is satisfiable. A verdict
		// the LTL(ABA) pipeline does not give, as for a fixed step under
		// F, is then taken from sat.
		// A refused shape is an error that names its cause, passed on
		// when sat gives no verdict either.
		const bool sat_decides = is_formula(fm)
					&& !atom_has_any_input<node>(fm);
		// The normal form can have lost a part that the direct route does
		// not read: `(A && B) || B` is B. So the route is asked again where
		// it is another formula, as is_tau_formula_sat asks it for sat.
		auto pipeline = [&] {
			TAU_LOG_METHOD << "Checking realizability by the LTL(ABA) pipeline";
			return tau::subtree_equals(target, fm)
				? is_ltl_aba_realizable<node>(target, 0,
					ltl_decision_output_on)
				: decide_realizability<node>(
					inputs_before_start_as_outputs<node>(target), 0,
					ltl_decision_output_on);
		};
		// With no input an F of the pipeline is unsatisfiability too, and
		// its counter-strategy is the one of no model, whichever route
		// decided it: reported last, it is the one `explain` prints.
		auto no_input_loss = [&](result<bool> verdict) {
			if (sat_decides && verdict.has_value() && !verdict.value())
				report_counter_strategy_of_no_model(verdict.report());
			return verdict;
		};
		// The satisfiability of fm, decided once: the shortcut on an
		// unsatisfiable formula and by_sat both read it.
		std::optional<result<bool>> sat_r;
		auto sat_once = [&]() -> result<bool>& {
			if (!sat_r) sat_r.emplace(sat_prepared(fm));
			return *sat_r;
		};
		auto by_sat = [&](result<bool>& verdict) -> std::optional<bool> {
			if (verdict.has_value() || !sat_decides) return std::nullopt;
			result<bool>& s = sat_once();
			if (!s.has_value()) return std::nullopt;
			// the answer is the one of sat: a tool the pipeline lacked
			// would read as its word
			report pipeline = std::move(verdict).report();
			hide_replaced_route_configuration(pipeline);
			append_rejected_candidate(r, "the LTL(ABA) pipeline gave no "
				"verdict; the formula reads no input, so it is decided "
				"by its satisfiability", TAU_TO_STR(target),
				std::move(pipeline));
			return r.merge_take(std::move(s));
		};
		// The satisfiability asked on the way when the verdict is not its
		// own: a rejected candidate. Beside a failure of the pipeline that
		// it would have decided, its errors explain that failure too;
		// otherwise no print shows what it says.
		auto keep_sat = [&](const result<bool>& verdict) {
			if (!sat_r) return;
			const bool explains = !verdict.has_value() && sat_decides;
			report asked;
			append_rejected_candidate(asked, explains
				? "the formula reads no input, and its satisfiability, "
					"which would decide it, gave no verdict either"
				: "the satisfiability of the formula does not give its "
					"realizability",
				TAU_TO_STR(fm), std::move(*sat_r).report(), !explains);
			if (!explains) hide_rejected_candidates(asked,
				[](const std::string& m) {
					LOG_DEBUG << "Satisfiability asked before the "
						"realizability verdict: " << m;
				});
			r.append(std::move(asked));
			sat_r.reset();
		};
		// With game operators only the pipeline decides realizability.
		if (!realizability_has_game_operators<node>(fm) && is_formula(fm)
			&& sat_once().has_value() && !sat_once().value()) {
			// unsat(fm) => unrealizable(fm): reject without running
			// synthesis. An undecided sat (error) is not a decided
			// false, so it falls through to the real check below.
			// Without inputs no trace satisfies fm, so any inputs win
			// for the environment. With inputs Tau sat reads them
			// universally: its F says that some inputs defeat every
			// output, not which, and gives no strategy of the
			// environment.
			if (sat_decides)
				report_counter_strategy_of_no_model(sat_r->report());
			else report_env_counter_strategy(sat_r->report(), false,
				"the verdict rests on the Tau fixpoints of the safety "
				"formula, which compute where the system can stay, not "
				"a strategy of the environment");
			return adopt(std::move(*sat_r));
		}
		// realizable() needs the real verdict, and only
		// is_ltl_aba_realizable can report a fragment it has no game
		// construction for.
		auto verdict = pipeline();
		if (auto v = by_sat(verdict))
			return checked(by_satisfiability(*v));
		keep_sat(verdict);
		return checked(no_input_loss(std::move(verdict)));
	});
}

template <NodeType node>
result<program_set_compiled<node>> api<node>::program_set_compile(tref term) {
	return with_budget<node>([&] {
		result<program_set_compiled<node>> r;
		TAU_TRY(auto expr, program_set_of_term<node>(term));
		auto c = r.merge_take(compile_program_set<node>(expr));
		if (!c) return r;
		return r.with_value(std::move(*c));
	});
}

template <NodeType node>
result<program_set_compiled<node>> api<node>::program_set_compile(
	const program_set_expr<node>& expr)
{
	return with_budget<node>([&] {
		return compile_program_set<node>(expr);
	});
}

template <NodeType node>
result<bool> api<node>::program_set_realizable(tref term) {
	return with_budget<node>([&] {
		result<bool> r;
		TAU_TRY(auto expr, program_set_of_term<node>(term));
		program_set_detail::floating_literals_scope floating;
		TAU_TRY(bool v, program_set_realizable(expr));
		return r.with_assert_check_value(v);
	});
}

/** @internal @copydoc api::prepared_parts @endinternal */
template <NodeType node>
result<std::vector<program_set_part>> api<node>::prepared_parts(
	const program_set_expr<node>& expr)
{
	result<std::vector<program_set_part>> r;
	// a union of very many intersections is one specification
	// (program-set-max-disjuncts)
	TAU_TRY(auto parts, program_set_parts<node>(expr,
		std::max(program_set_max_disjuncts_param, size_t{ 1 })));
	auto prepare = [](tref fm) -> result<tref> {
		result<tref> r;
		TAU_TRY(fm, prepare_realizability(fm));
		if (tau::get(fm).is(tau::spec)) {
			TAU_TRY(fm, apply_all_defs(fm));
		}
		return r.with_value(inputs_before_start_as_outputs<node>(
			flatten_always_conjuncts<node>(fm)));
	};
	// whether a stream of a formula bears a name Tau keeps for its own
	auto has_own_stream = [](tref fm) {
		return tau::get(fm).find_top([](tref v) {
			if (!is_child<node, tau::io_var>(v)) return false;
			const std::string& name = get_var_name<node>(v);
			return is_reserved_stream_name(name)
				|| is_engine_hidden_stream_name(name);
		}) != nullptr;
	};
	// A stream Tau adds to a formula is right for the formula as it stands: a
	// complement would be broken by the values of that stream. A literal with
	// one is left to the compiled specification.
	for (auto& part : parts)
		for (trefs* of : { &part.realized, &part.broken })
			for (tref& f : *of) {
				if (has_own_stream(f)) return r.with_value({});
				TAU_TRY(f, prepare(f));
				if (has_own_stream(f)) return r.with_value({});
			}
	return r.with_value(std::move(parts));
}

/** @internal @copydoc api::program_set_by_runs @endinternal */
template <NodeType node>
result<std::optional<bool>> api<node>::program_set_by_runs(
	const program_set_expr<node>& expr)
{
	return with_budget<node>([&] {
		result<std::optional<bool>> r;
		TAU_TRY(auto parts, prepared_parts(expr));
		if (parts.empty()) return r.with_value(std::nullopt);
		TAU_TRY(auto v, fixpoint_route_nonempty<node>(parts));
		if (v == fixpoint_verdict::not_taken)
			return r.with_value(std::nullopt);
		return r.with_value(v == fixpoint_verdict::realizable);
	});
}

namespace api_detail {

/// Decides whether the set @p expr holds a program by the way
/// `program-set-route` names, by its compiled specification @p compiled or by
/// the runs of its literals. By `streams` too the runs come first where the
/// specification would go to ltlsynt (program_set_left_to_ltlsynt).
template <NodeType node>
result<bool> decide_program_set(const program_set_expr<node>& expr,
	tref compiled)
{
	const bool both = program_set_route_param == "both";
	if (!both && program_set_route_param != "runs"
		&& !program_set_left_to_ltlsynt<node>(compiled))
		return api<node>::decide_realizable(compiled);

	// Under both, each route decides even the sets inside its literals.
	result<bool> r;
	auto game = [&] {
		const scoped_value way{ program_set_route_param,
			both ? "runs" : program_set_route_param };
		return api<node>::program_set_by_runs(expr);
	}();
	const auto runs = game.has_value() ? game.value() : std::nullopt;
	if (runs && !both) {
		r.merge(std::move(game));
		return r.with_assert_check_value(*runs);
	}
	auto streams = [&] {
		const scoped_value way{ program_set_route_param,
			both ? "streams" : program_set_route_param };
		return api<node>::decide_realizable(compiled);
	}();
	if (!game.has_value()) {
		append_rejected_candidate(r, "the game on the runs of this set of "
			"programs gave no verdict", "", std::move(game).report());
	} else if (runs && !streams.has_value()) {
		append_rejected_candidate(r, "the compiled specification of this set "
			"of programs was not decided", "", std::move(streams).report());
		return r.with_assert_check_value(*runs);
	} else if (runs && *runs != streams.value()) {
		std::string text;
		auto literals = [&](const auto& self, const auto& x) -> void {
			if (x.args.empty()) text += (text.empty() ? "" : ", ")
				+ tree<node>::get(x.spec).to_str();
			for (const auto& a : x.args) self(self, a);
		};
		literals(literals, expr);
		return r.with_error(code::internal_error, std::string(
			"program-set-route both: by its runs this set of programs is ")
			+ (*runs ? "nonempty" : "empty") + ", and by its "
			"compiled specification it is "
			+ (streams.value() ? "nonempty" : "empty"),
			{{label::value, truncate_for_message(text)}});
	}
	TAU_TRY(bool v, std::move(streams));
	return r.with_assert_check_value(v);
}

// Ask the parts in order. Only an unsettled split with a missing
// verdict needs a second question about the whole. Keep the strategies
// of the parts that together give a program.
template <NodeType node, typename F>
result<bool> decide_parts(const program_set_expr<node>& e, const F& whole) {
	const auto split = split_program_set<node>(e);
	if (!split) return whole(e);
	TAU_LOG_METHOD << "Set of programs split into " << split->sets.size()
		<< (split->all ? ", all to be nonempty"
			: ", one to be nonempty");
	strategy_export_scope exports;
	result<bool> r;
	std::vector<result<bool>> asked;
	bool settled = false, open = false;
	for (const auto& part : split->sets) {
		asked.push_back(decide_parts<node>(part, whole));
		const auto& v = asked.back();
		if (!v.has_value()) open = true;
		else if (v.value() != split->all) { settled = true; break; }
	}
	if (!settled && !open) {
		for (auto& v : asked) r.append(std::move(v).report());
		if (split->all) exports.commit(r.report());
		// No one strategy of the environment beats them all, so
		// `explain` reads that, last.
		else report_env_counter_strategy(r.report(), false,
			"the set is a union, each of whose "
			"intersections was decided empty on its own");
		return r.with_assert_check_value(split->all);
	}
	// the last one, or the whole, gives the verdict
	auto v = settled ? std::move(asked.back()) : whole(e);
	if (settled) asked.pop_back();
	report others;
	for (size_t i = 0; i < asked.size(); ++i)
		append_rejected_candidate(others, !asked[i].has_value()
			? "this set, of those it falls into, was not decided"
			: split->all ? "this set, of those it falls into, has "
				"a program" : "this set, of those it falls into, "
				"is empty",
			"set " + std::to_string(i + 1) + " of "
				+ std::to_string(split->sets.size()),
			std::move(asked[i]).report());
	// their reasons are the user's only where there is no verdict
	if (v.has_value()) hide_rejected_candidates(others,
		[](const std::string& m) {
			LOG_DEBUG << "Set that gave no verdict on the whole: "
				<< m;
		});
	r.append(std::move(others));
	const auto nonempty = r.merge_take(std::move(v));
	if (!nonempty) return r;
	if (*nonempty) exports.commit(r.report());
	return r.with_assert_check_value(*nonempty);
}

} // namespace api_detail

template <NodeType node>
result<bool> api<node>::program_set_realizable(
	const program_set_expr<node>& expr)
{
	program_set_decision_scope compiled_formulas;
	return with_budget<node>([&] {
		result<bool> r;
		TAU_TRY(auto compiled, compile_program_set_to_decide<node>(expr));
		// Compile before cancelling repeated literals so that even a
		// literal that cancels can refuse the question.
		if (auto fewer = program_set_detail::with_fewer_literals<node>(expr)) {
			TAU_TRY(bool v, program_set_realizable(*fewer));
			return r.with_assert_check_value(v);
		}
		// Each part predicts the visible inputs of the whole. It needs
		// its own universe inputs to distinguish its complement paths.
		auto& inputs = compiled.inputs;
		std::erase_if(inputs, [&](const auto& in) {
			return std::ranges::find(compiled.universe_inputs, in.first)
				!= compiled.universe_inputs.end(); });
		auto whole = [&](const program_set_expr<node>& part) -> result<bool> {
			if (&part == &expr)
				return api_detail::decide_program_set<node>(expr, compiled.formula);
			result<bool> r;
			auto c = r.merge_take(compile_program_set<node>(part, inputs));
			if (!c) return r;
			// The compiled formula names every hidden stream and predicted
			// input. A cached verdict alone carries no strategy, warning,
			// trace length or record of having passed the self-check.
			const auto* memo = ltl_finite_routing()
				|| ltlsynt_outputs_asked()
				|| self_check_scope::running()
				|| tau::get(c->formula).find_top([](tref n) {
					return pack_type_output_always_satisfiable<node>(
						tau::get(n).get_ba_type()); })
				? nullptr : program_set_detail::set_verdicts;
			if (memo) if (auto known = memo->find(c->formula))
				return r.with_assert_check_value(*known);
			++program_set_detail::set_parts_decided;
			TAU_TRY(bool v, api_detail::decide_program_set<node>(part, c->formula));
			if (memo) memo->store(c->formula, v);
			return r.with_assert_check_value(v);
		};
		TAU_TRY(bool v, api_detail::decide_parts<node>(expr, whole));
		return r.with_assert_check_value(v);
	});
}

template <NodeType node>
result<bool> api<node>::program_set_realizable(tref term,
	const subtree_map<node, tref>& values)
{
	return with_budget<node>([&] {
		result<bool> r;
		TAU_TRY(auto expr, program_set_of_term<node>(term));
		TAU_TRY(bool v, program_set_realizable(expr, values));
		return r.with_assert_check_value(v);
	});
}

template <NodeType node>
result<bool> api<node>::program_set_realizable(
	const program_set_expr<node>& expr,
	const subtree_map<node, tref>& values)
{
	return with_budget<node>([&] {
		// A parameter can sit in the body of a definition a literal
		// calls: the values go in once the calls are expanded.
		result<bool> r;
		TAU_TRY(auto expanded, program_set_detail::map_literals<node>(
			expr, program_set_detail::expand_literal<node>));
		TAU_TRY(bool v, program_set_realizable(
			program_set_with_values<node>(expanded, values)));
		return r.with_assert_check_value(v);
	});
}

template <NodeType node>
result<bool> api<node>::unrealizable(tref fm, bool started) {
	return with_budget<node>([&] {
		result<bool> r;
		// AP1-11: null input is invalid, not "unrealizable".
		if (!fm) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		TAU_TRY(auto real, realizable(fm, started));
		return r.with_assert_check_value(!real);
	});
}

template <NodeType node>
result<bool> api<node>::sat(tref fm, bool started) {
	return with_budget<node>([&] {
		if (tau_term_of<node>(fm)) return realizable(fm, started);
		return verdict_of_tree<node>(fm, started, tree_question::sat,
			[](tref e) { return decide_sat(e); });
	});
}

/** @internal @copydoc api::decide_sat(tref, tref) @endinternal */
template <NodeType node>
result<bool> api<node>::decide_sat(tref fm, tref program) {
	return decide_nonempty<node>(fm, [&] {
		result<bool> r;
		// the specification as written: the check runs the program `run`
		// makes of it
		const tref written = program ? program : fm;
		TAU_TRY(auto simplified, prepare_decision(fm));
		// A spec root (what get_spec yields; realizable and valid take it
		// too) is unwrapped, its definitions applied, to its main formula.
		if (simplified && tau::get(simplified).is(tau::spec)) {
			const tref spec_root = simplified;
			TAU_TRY(simplified, apply_all_defs(simplified));
			// a call that none of its definitions applies to has none
			if (tau::get(simplified).find_top(is<node, tau::ref>)) {
				TAU_TRY(auto own, get_nso_rr(spec_root));
				rewriter::rules rules = own.rec_relations;
				add_given_definitions<node>(rules,
					definitions<node>::instance().get_sym_defs());
				TAU_TRY(simplified, refuse_unresolved_calls<node>(
					simplified, rules));
			}
		}
		// G(A) ∧ G(B) ≡ G(A ∧ B); merge top-level conjunctions of G so the
		// downstream safety pipeline sees one wff_always.  Non-mergeable
		// Boolean combinations (disjunction, negation, F-on-non-singletons,
		// etc.) survive flatten unchanged and are routed to the full-LTL
		// pipeline by is_tau_formula_sat itself; this layer does not
		// reject them.
		fm = flatten_always_conjuncts<node>(simplified);
		if (!fm || !is_formula(fm)) {
			return r.with_assert_check_error(code::invalid_argument, no_formula_message<node>(fm));
		}
		// A satisfiable specification is one that can be executed whatever
		// the inputs (README "Satisfiability"): its realizability. A T is
		// checked as realizable checks it, on the program `run` makes.
		TAU_TRY(bool v, checked_realizable_verdict<node>(written, fm,
			sat_prepared(fm)));
		return r.with_assert_check_value(v);
	});
}

// sat() after its simplify/flatten prefix. realizable() has already paid
// that prefix (simplify is a full type-inference traversal with no memo)
// when it asks for the unsat shortcut, so it enters here directly.
template <NodeType node>
result<bool> api<node>::sat_prepared(tref fm) {
	return with_budget<node>([&] {
		result<bool> r;
		// whole-query BA fast path; falls through when undecided.
		if (auto fast = ba_fast_path_sat<node>(fm); fast.has_value()) {
			return r.with_assert_check_value(fast.value());
		}
		// The direct fixpoint route reads the formula as written, before
		// normalization changes its shape (as is_tau_formula_sat reads it).
		{
			auto fv = r.merge_take(fixpoint_route_realizable<node>(
				inputs_before_start_as_outputs<node>(
					flatten_always_conjuncts<node>(fm)), 0));
			if (!fv) return r;
			if (*fv != fixpoint_verdict::not_taken)
				return r.with_assert_check_value(
					*fv == fixpoint_verdict::realizable);
		}
		// A normalization failure is an error without a verdict, as in
		// realizability_target_of().
		TAU_TRY_OR(tref nf, normalize_formula(fm),
			code::internal_error,
			"the normalizer gave neither a formula nor an error, so "
			"the satisfiability of the formula is not checked");
		// Same synthesis-backend gate as realizable() -- see the note there:
		// is_tau_formula_sat's own result<T> error propagates through r.
		// A data quantifier under a full-LTL operator survives normalization;
		// feeding that residue to is_tau_formula_sat breaks its no-quantifier
		// invariant, so route the RAW formula to the LTL-ABA solver instead.
		tref target = (sat_has_ltl_operators<node>(fm)
			&& tau::get(nf).find_top(is_quantifier<node>))
			? fm : nf;
		TAU_TRY_OR(r, is_tau_formula_sat<node>(target, 0,
				ltl_decision_output_on),
			code::internal_error,
			"is_tau_formula_sat returned neither a value nor an "
			"error while checking satisfiability");
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<bool> api<node>::unsat(tref fm, bool started) {
	return with_budget<node>([&] {
		result<bool> r;
		// AP1-11: null input is invalid, not "unsatisfiable" (see
		// unrealizable above).
		if (!fm) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		TAU_TRY(auto s, sat(fm, started));
		return r.with_assert_check_value(!s);
	});
}

/// The operands of fm's top-level `&&`, each `always (A && B)` split into
/// `always A` and `always B` and each `c -> A && B` into `c -> A` and `c -> B`,
/// so that a read stays with the time constraint before it; parentheses peeled.
template <NodeType node>
void collect_core_conjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.has_child()) { out.push_back(fm); return; }
	const auto nt = t[0].value.nt;
	if (nt == tau::wff_parenthesis) {
		collect_core_conjuncts<node>(t[0].first(), out);
	} else if (nt == tau::wff_and) {
		collect_core_conjuncts<node>(t[0].first(), out);
		collect_core_conjuncts<node>(t[0].second(), out);
	} else if (nt == tau::wff_always) {
		trefs body;
		collect_core_conjuncts<node>(t[0].first(), body);
		for (tref b : body) {
			// `always` of an `always` conjunct is the conjunct itself
			const auto& bt = tau::get(b);
			out.push_back(bt.has_child()
				&& bt[0].value.nt == tau::wff_always
				? b : tau::build_wff_always(b));
		}
	} else if (nt == tau::wff_imply) {
		trefs then;
		collect_core_conjuncts<node>(t[0].second(), then);
		use_hooks_guard<node> as_written(false);
		if (then.size() == 1) out.push_back(fm);
		else for (tref b : then)
			out.push_back(tau::build_wff_imply(t[0].first(), b));
	} else out.push_back(fm);
}

// The intersection of a nonempty core of sets, in the order written.
// Folding it here could hide the literals that explain needs to decide again.
template <NodeType node>
tref core_intersection(const trefs& sets) {
	use_hooks_guard<node> hooks_off(false);
	tref meet = sets.front();
	for (size_t i = 1; i < sets.size(); ++i)
		meet = tree<node>::build_bf_and(meet, sets[i]);
	return meet;
}

template <NodeType node>
result<trefs> api<node>::unsat_core(tref fm, bool realizability, bool started) {
	return with_budget<node>([&] {
		result<trefs> r;
		if (!fm) return r.with_assert_check_error(
			code::invalid_argument, messages::invalid_arguments);
		// The user's input, checked here once: what realizable and sat
		// refuse is refused before any subset. The subsets are Tau's, and
		// decided unchecked, each prepared once.
		TAU_TRY([[maybe_unused]] bool accepted,
			run_accepts(fm, realizability));
		// A core names what was written. A set's compiled specification
		// would give conjuncts about hidden streams instead of its operands.
		const tref set = tau_term_of<node>(fm);
		trefs parts;
		if (set) tau_intersection_operands<node>(set, parts);
		else {
			const tref as_given = fm;
			// A read before step 0 that is left open is refused here: the parts
			// are asked one by one, and it can matter to one and not to another.
			if (!started) { TAU_TRY(fm, decision_input<node>(fm, false)); }
			// The parts are those of the formula as written. Definitions are
			// matched on the folded spec, so a main formula that calls one
			// is read folded.
			TAU_TRY(tref written, simplify_as_written(fm));
			using tt = typename tau::traverser;
			if (!written || !tau::get(written).is(tau::spec)) fm = written;
			else if (tref main = tt(written) | tau::main | tau::wff | tt::ref;
				main && !contains(main, tau::ref)) fm = main;
			else {
				TAU_TRY(fm, simplify(fm));
				TAU_TRY(fm, apply_all_defs(fm));
			}
			if (!fm || !is_formula(fm)) return r.with_assert_check_error(
				code::invalid_argument, no_formula_message<node>(fm));
			// it has no free variable (realizable, sat)
			TAU_TRY([[maybe_unused]] bool closed,
				open_specification_refusal<node>(as_given, !realizability));
			collect_core_conjuncts<node>(fm, parts);
		}
		auto decide = [&](tref f) {
			return realizability ? decide_realizable(f) : decide_sat(f);
		};
		auto whole = set ? program_set_realizable(set) : decide_divisions<node>(fm, decide);
		const std::optional<bool> decided = whole.has_value()
			? std::optional<bool>(whole.value()) : std::nullopt;
		r.merge(std::move(whole));
		if (!decided) return pass_on_no_verdict(r);
		if (*decided) return r.with_assert_check_value(trefs{});

		// Dropping an operand can only enlarge the set of solutions.
		// Keep it if the remaining question has a solution or no verdict.
		size_t checks = 1;
		for (size_t i = 0; i < parts.size() && parts.size() > 1; ) {
			trefs rest;
			rest.reserve(parts.size() - 1);
			for (size_t j = 0; j < parts.size(); ++j)
				if (j != i) rest.push_back(parts[j]);
			auto sg = r.open("unsat_core check", code::info_count, rest.size());
			++checks;
			tref part;
			auto v = [&] {
				if (set) {
					part = core_intersection<node>(rest);
					return program_set_realizable(part);
				}
				{
					use_hooks_guard<node> hooks_off(false);
					part = tau::build_wff_and(rest);
				}
				// The whole formula already gave its warnings and trace.
				quiet_implicit_always quiet;
				const inner_question_scope no_output;
				return decide_divisions<node>(part, decide);
			}();
			if (!v.has_value()) {
				const std::string kind = set ? "sets" : "conjuncts";
				r.warning("no verdict for a subset of " + std::to_string(rest.size())
					+ " " + kind + "; the core may not be minimal");
				append_rejected_candidate(r, "the subset of " + kind
					+ " has no verdict", tau::get(part).to_str(),
					std::move(v).report());
			} else if (!*r.merge_take(std::move(v))) {
				parts = std::move(rest);
				continue;
			}
			++i;
		}
		r.report().count("unsat_core checks", checks);
		return r.with_assert_check_value(std::move(parts));
	});
}

template <NodeType node>
result<bool> api<node>::valid(tref fm, bool started) {
	return with_budget<node>([&] {
		// Every program belongs exactly when the complement is empty.
		if (tau_term_of<node>(fm)) {
			result<bool> r;
			TAU_TRY([[maybe_unused]] bool accepted, run_accepts(fm, true));
			TAU_TRY(bool every, decide_divisions<node>(fm,
				[](tref f) { return decide_valid(f); }));
			return r.with_assert_check_value(every);
		}
		return verdict_of_tree<node>(fm, started, tree_question::valid, [](tref e) {
			result<bool> r;
			TAU_TRY(auto simplified, simplify_as_written(e));
			{
				use_hooks_guard<node> hooks_off(false);
				e = flatten_always_conjuncts<node>(simplified);
			}
			if (!e) return r.with_assert_check_error(
				code::invalid_argument, no_formula_message<node>(e));
			TAU_TRY(auto vs, decide_valid(e));
			return r.with_assert_check_value(vs);
		});
	});
}

template <NodeType node>
result<bool> api<node>::valid_spec(tref fm, bool started) {
	return with_budget<node>([&] {
		return verdict_of_tree<node>(fm, started, tree_question::valid,
			[](tref e) { return decide_valid(e); });
	});
}

/** @internal @copydoc api::decide_valid @endinternal */
template <NodeType node>
result<bool> api<node>::decide_valid(tref fm) {
	return with_budget<node>([&] {
		result<bool> r;
		// A term of type tau is a set of programs: it is valid when every
		// program is in it,
		// that is when its complement, the semantic one, is empty.
		if (tref set = tau_term_of<node>(fm)) {
			TAU_TRY(auto expr, program_set_of_term<node>(set));
			TAU_TRY(bool nonempty, program_set_realizable(
				program_set_expr<node>::complement(std::move(expr))));
			return r.with_assert_check_value(!nonempty);
		}
		// the formula as written: a T of its negation is checked on the
		// program `run` makes of that negation as written
		const tref written = fm;
		{
			// the calls applied here read ahead under the negation
			const validity_asked_scope asked;
			TAU_TRY(fm, prepare_decision(fm));
		}
		// valid() and valid_spec() are both public: the shape check sits
		// here so neither can hand a term to formula negation or to a
		// backend that expects a Boolean (issue #132: `valid x:bv[1]`
		// aborted on a cvc5 exception).
		if (!is_formula_or_spec_root<node>(fm)) {
			return r.with_assert_check_error(code::invalid_argument, no_formula_message<node>(fm));
		}
		// Deciding a counterexample can register the temporary outputs
		// used for its inputs. A later command is free to declare those
		// names with any type. Restore the session on every return.
		struct counterexample_scope {
			definitions<node>& defs = definitions<node>::instance();
			typename definitions<node>::snapshot saved = defs.save();
			~counterexample_scope() { defs.restore(std::move(saved)); }
		};
		// valid(φ) holds when no trace violates φ. sat of full LTL is
		// realizability, a game against the inputs, so it is asked about ¬φ
		// with every input read as an output: with no input left, realizable
		// is "some trace satisfies". This keeps valid φ implying sat φ, which
		// unsat(¬φ) alone would not (¬φ unrealizable does not make φ
		// realizable).
		// So is every formula with a temporal operator. The road below, by the
		// normal form of φ, is for those without one: it writes φ out as a
		// disjunction of clauses, negates that and writes it out again, which
		// for an equivalence of a few statements takes thousands of clauses and
		// does not end, where ¬φ is one question for the direct route. It can
		// also lose the start of a statement that reads ahead: `always (a ||
		// b)` and `always (a || !b)`, with a about the next step and b about
		// this one, are joined to `always a`, and the read of b, which said
		// that a is asked from step 1 on, is gone.
		// So is one with the values of an operator that is a constant. That
		// some operator has them is a premise of φ, a conjunction of up to
		// 2^n - 1 implications for n arguments: ¬φ has them as conjuncts,
		// where the normal form of φ writes their negation out.
		if (sat_has_ltl_operators<node>(fm)
			|| tau::get(fm).find_top(is_temporal_quantifier<node>)
			|| second_order::holds_operator_value<node>(fm)) {
			counterexample_scope scope;
			// The formula sat decides of f: a spec root is unwrapped, with
			// its definitions applied, before it is negated (sat takes a
			// formula, and negating the spec node itself wraps it instead
			// of its main formula); a past formula is read at step 0, as
			// written (no implicit always); every input is read as an
			// output.
			auto negation_of = [](tref f) -> result<tref> {
				result<tref> r;
				tref main = f;
				if (tau::get(f).is(tau::spec)) {
					const validity_asked_scope asked;
					TAU_TRY(main, apply_all_defs(f));
					if (!main || !tau::get(main).is(tau::wff))
						return r.with_assert_check_error(
							code::invalid_argument, no_formula_message<node>(f));
				}
				return r.with_assert_check_value(inputs_as_outputs<node>(
					negation_decided<node>(main),
					definitions<node>::instance().get_io_context()));
			};
			TAU_TRY(tref negation, negation_of(fm));
			// The negation is Tau's, so it is decided unchecked. A T of
			// it is checked on the program `run` makes of the negation as
			// written.
			tref program = negation;
			if (written && (tau::get(written).is(tau::wff)
				|| tau::get(written).is(tau::spec)))
			{
				use_hooks_guard<node> hooks_off(false);
				if (auto p = negation_of(written); p.has_value())
					program = p.value();
			}
			// the report of sat is the reason for the verdict, or the
			// error that says why it gave none
			auto s = r.merge_take(decide_sat(negation, program));
			if (!s) return pass_on_no_verdict(r);
			return r.with_assert_check_value(!*s);
		}
		// whole-query BA fast path; falls through when undecided.
		if (auto fast = ba_fast_path_valid<node>(fm); fast.has_value()) {
			return r.with_assert_check_value(fast.value());
		}
		// is_tau_impl() normalizes both arguments straight away and cannot
		// be handed a null formula, so a normalization failure is an error
		// without a verdict. A call that none of the definitions of a spec
		// root applies to has none: it is refused before normalization.
		TAU_TRY_OR(tref nfm, formula_normal_form(fm, true),
			code::internal_error,
			"the normalizer gave neither a formula nor an error, so "
			"the validity of the formula is not checked");
		// Valid iff T (tautology) implies the normalized formula, i.e. iff
		// no trace violates it. is_tau_impl checks unsat of the negation
		// with the inputs quantified universally, which only says the
		// system cannot force the negation; every input is read as an
		// output, as in the branch above.
		counterexample_scope scope;
		nfm = inputs_as_outputs<node>(nfm,
			definitions<node>::instance().get_io_context());
		// Same synthesis-failure gate as realizable() -- see the note there:
		// is_tau_impl's own result<T> error propagates through r.
		TAU_TRY_OR(r, is_tau_impl<node>(tau::_T(), nfm),
			code::internal_error,
			"is_tau_impl returned neither a value nor an error "
			"while checking validity");
		DBG(assert(r.is_well_formed());)
		return r;
	});
}


// Solving
// ------------------------------------------------------------

// @p fm, an argument of solve, with its free functions read as such: a name
// that is applied and has no definition (second_order::link_functions). A text
// that solve reads has them already. Here are those that show only now: in the
// body of a definition that the argument calls, and in a formula that was read
// for no solve, such as a history entry, where the name is a call. @p fm itself
// when there are none.
//
// The definitions are applied without the default type of elements, so that a
// function whose algebra nothing says is refused as in a text and gets no
// default. With @p default_type, which an option of solve names, what is
// untyped has this type, a function too.
template <NodeType node>
result<tref> read_free_functions(tref fm,
	std::optional<size_t> default_type = std::nullopt)
{
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !tau::get(fm).is(tau::wff)
		|| !tau::get(fm).find_top(is<node, tau::ref>)) return r.with_value(fm);
	const reads_as_written_scope values;
	auto& defs = definitions<node>::instance();
	const rewriter::rules registered = defs.get_sym_defs();
	std::set<std::string> defined;
	for (const auto& rule : registered)
		if (tref head = unwrap_to_ref<node>(rule.first->get());
			head && tau::get(head).child_is(tau::sym))
				defined.insert(tau::get(head)[0].get_string());
	auto applies_other = [&defined](tref n) {
		return tau::get(n).find_top([&defined](tref x) {
			const auto& t = tau::get(x);
			if (!t.is(tau::bf_ref)) return false;
			auto name = second_order::function_call_name<node>(t.first());
			return name && !defined.contains(*name);
		}) != nullptr;
	};
	const rewriter::rules called =
		registered_definitions_called<node>(fm, registered);
	if (!applies_other(fm) && std::ranges::none_of(called,
		[&](const rewriter::rule& rule) {
			return applies_other(rule.second->get()); }))
				return r.with_value(fm);
	tref a = fm;
	if (default_type) {
		TAU_TRY(a, api<node>::infer(a, true, default_type));
	}
	if (!called.empty()) {
		TAU_TRY(a, api<node>::simplify(
			join_registered_definitions<node>(a), false));
		TAU_TRY(a, api<node>::apply_all_defs(a));
	}
	use_hooks_guard<node> hooks_off(false);
	TAU_TRY(tref linked, second_order::link_functions<node>(a, true,
		defs.get_definition_heads()));
	if (linked == a) return r.with_value(fm);
	tref typed = infer_ba_types<node>(linked, defs.get_global_scope(),
		defs.get_definition_heads(), {
			.use_defaults = default_type.has_value(),
			.default_type = default_type,
			.diagnostics = &r.report() }).first;
	if (!typed) {
		if (!r.has_error()) r.error(code::type_error, "Type inference failed");
		return r;
	}
	if (const std::string wrong = second_order::function_error<node>(typed);
		!wrong.empty()) return r.with_error(code::type_error, wrong);
	return r.with_value(canonize_quantifier_ids<node>(typed));
}

// @p fm, an answer of before, with its free functions that have a definition now as calls
// of it. normalize and qelim take a function without a definition for a Boolean one
// (with_types_from_calls), so that is what the definition has to be, over the same type;
// for any other one the answer does not say what its question does.
template <NodeType node>
result<tref> functions_as_defined(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !second_order::has_application<node>(fm)) return r.with_value(fm);
	std::set<std::string> read;
	for (tref f : second_order::free_functions<node>(fm))
		read.insert(get_var_name<node>(f));
	const rewriter::rules rules = definitions<node>::instance().get_sym_defs();
	for (const auto& [head, body] : rules) {
		const tref defined = unwrap_to_ref<node>(head->get());
		if (!defined) continue;
		const std::string name = tau::get(defined)[0].get_string();
		// the first rule of a recurrence is asked for all of them
		if (!read.erase(name)) continue;
		auto applies = [&name](tref n) {
			const auto& t = tau::get(n);
			if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)
				|| !second_order::is_application<node>(t[0].first())) return false;
			const tref f = second_order::applied_variable<node>(t[0].first());
			return f && get_var_name<node>(f) == name;
		};
		auto call = [&name](tref n, trefs args) {
			const size_t type = tau::get(n).get_ba_type();
			return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
				tau::get(tau::ref, tau::build_sym(name),
					tau::build_ref_args(args)), type), type);
		};
		// the arguments behind the function itself
		auto arguments = [](tref n) {
			trefs args = second_order::call_arguments<node>(tau::get(n)[0].first());
			args.erase(args.begin());
			return args;
		};
		const tref use = tau::get(fm).find_top(applies);
		if (!use) continue;
		trefs elements = arguments(use);
		auto fresh = unused_names<node>("x", { fm, body->get() });
		for (tref& x : elements)
			x = tau::build_bf_variable(fresh(), tau::get(use).get_ba_type());
		// the value of an operator is defined by a formula, so it is no term
		auto term = api<node>::normalize_term(call(use, elements));
		const bool is_term = term.has_value()
			|| last_error_code(term.report()) != code::unsupported_operation;
		tref value = nullptr;
		if (is_term) { TAU_TRY(value, std::move(term)); }
		auto is_boolean = [value](tref x) {
			const tref v = tau::get(x).first();
			// the term around an operation is asked, since get_free_vars reads terms
			return is_boolean_in<node>(value, v) && !tau::get(value).find_top(
				[v](tref n) { return tau::get(n).is(tau::bf)
					&& is_non_boolean_term<node>(tau::get(n).first())
					&& subtree_vec_contains<node>(get_free_vars<node>(n), v); });
		};
		if (!is_term || tau::get(tau::get(use)[0].first())[0].get_string()
				!= second_order::apply_bf
			|| !std::ranges::all_of(elements, is_boolean))
			return r.with_error(code::type_error, "the entry takes " + name
				+ " for a Boolean function, " + truncate_for_message(TAU_TO_STR(use))
				+ ", and its definition is none of this type: "
				+ truncate_for_message(TAU_TO_STR(head->get()) + " := "
					+ TAU_TO_STR(body->get()))
				+ ". Please type the question of the entry again");
		auto as_call = [&](tref n) { return applies(n) ? call(n, arguments(n)) : n; };
		// a quantifier can bind a function of the same name
		auto is_free = [&name](tref n) {
			return !is_logical_or_functional_quant<node>(n)
				|| get_var_name<node>(tau::get(n).first()) != name; };
		fm = post_order<node>(fm).apply_unique(as_call, is_free);
	}
	return r.with_value(fm);
}

// The argument of solve and lgrs: a formula, simplified with the
// registered definitions it calls (join_registered_definitions), with its
// definitions applied, no symbol left without a definition, and no temporal
// quantifier.
template <NodeType node>
result<tref> formula_to_solve(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	// each read of a stream is a variable, with a value to find
	const reads_as_written_scope values;
	// The solver takes a formula; a term has nothing to solve.
	if (!fm || !tau::get(fm).is(tau::wff))
		return r.with_assert_check_error(code::invalid_argument,
			no_formula_message<node>(fm));
	TAU_TRY(tref simplified, api<node>::simplify(
		join_registered_definitions<node>(fm)));
	TAU_TRY(tref a, api<node>::apply_all_defs(simplified));
	// A function or predicate symbol still present has no definition that
	// applies to it. It has no meaning, so there is neither a model nor a
	// refutation: the error is the one satisfiability gives, in every type.
	TAU_TRY(a, refuse_unresolved_calls<node>(a));
	if (tau::get(a).find_top(is_temporal_quantifier<node>))
		return r.with_assert_check_error(code::invalid_argument,
			"Found temporal quantifier in formula");
	return r.with_assert_check_value(a);
}

// Derive coordinates before simplification, using the same types as the
// command. In particular a free b in b=b still has a type when b=b folds.
template <NodeType node>
result<subtree_map<node, tref>> solve_as_written(tref fm,
	solver_mode mode, tref written, std::optional<size_t> default_type = {})
{
	return with_budget<node>([&] {
		result<subtree_map<node, tref>> r;
		// In the simplified argument the default type of a bare 0 or 1
		// is already indistinguishable from an explicit type. Keep the
		// types inferred from the written comparisons. Leave the captures
		// as captures until definitions have been applied, so none is
		// counted as a coordinate of a minimum or maximum.
		using tau = tree<node>;
		const reads_as_written_scope values;
		// The functions are read before the captures: a capture is typed
		// with the default type, and a function has none.
		const bool one = written == fm;
		TAU_TRY(fm, read_free_functions<node>(fm, default_type));
		if (one) written = fm;
		else if (written) {
			TAU_TRY(written,
				read_free_functions<node>(written, default_type));
		}
		if (written && tau::get(written).is(tau::wff)
			&& tau::get(written).find_top(is<node, tau::capture>)) {
			trefs captures;
			TAU_TRY(tref typed, type_solve_captures<node>(
				written, captures, default_type));
			if (!captures.empty()) {
				use_hooks_guard<node> hooks_off(false);
				subtree_map<node, tref> restore;
				for (tref v : captures)
					restore.emplace(v, tau::get(tau::capture,
						tau::get(v)[0].get_string()));
				fm = written = rewriter::replace<node>(typed, restore);
			}
		}
		trefs vars;
		if (mode != solver_mode::general && written) {
			auto& defs = definitions<node>::instance();
			auto read = [&](tref text) {
				return infer_ba_types<node>(text, defs.get_global_scope(),
					defs.get_definition_heads(), { .use_defaults = true,
						.default_type = default_type,
						.diagnostics = &r.report(),
						.keep_value_syntax = true }).first;
			};
			const tref typed = read(written);
			tref text = typed;
			// a call is asked as the text of its definition, where it stands
			if (typed && defs.size() && tau::get(typed).find_top(is<node, tau::ref>)
				&& !registered_definitions_called<node>(typed,
					defs.get_sym_defs()).empty())
			{
				use_hooks_guard<node> hooks_off(false);
				if (auto applied = api<node>::apply_all_defs(typed);
					applied.has_value()) text = read(applied.value());
			}
			if (!text) return r.with_error(code::type_error,
				"type inference produced no tree");
			// an argument that no definition reads comes after that text
			std::set<std::string> listed;
			for (tref part : { text, typed }) {
				if constexpr (pack_has_tau_ba_v<node>)
					if (holds_tau_value<node>(part)) {
						use_hooks_guard<node> hooks_off(false);
						TAU_TRY(part, with_enclosing_definitions<node>(
							part, {}, constant_reading::as_written));
					}
				for (tref v : solve_variables<node>(part))
					if (tau::get(v).is(tau::variable)
						&& listed.insert(variable_key<node>(v)).second)
							vars.push_back(v);
				if (text == typed) break;
			}
		}
		TAU_TRY(auto p, division_readings<node>(fm, written));
		auto solution = api<node>::solve(p.low, mode, vars);
		// A solution for every quotient answers the question. A least or a greatest one
		// does where the weaker reading has the same one, since the solutions for each
		// quotient lie between those of the two.
		const bool none = !solution.has_value()
			&& last_error_code(solution.report()) == code::unsat;
		if (p.low != p.high && (none || (solution.has_value() && mode != solver_mode::general))) {
			auto possible = api<node>::solve(p.high, mode, vars);
			if (!possible.has_value()) solution = std::move(possible);
			else if (none || !std::ranges::equal(solution.value(), possible.value(),
				[](const auto& a, const auto& b) {
					return tau::subtree_equals(a.first, b.first)
						&& tau::subtree_equals(a.second, b.second); }))
				return r.with_error(code::type_error, p.why);
		}
		TAU_TRY(auto s, std::move(solution));
		return r.with_value(std::move(s));
	});
}

template <NodeType node>
result<subtree_map<node, tref>> api<node>::solve(tref fm, solver_mode mode) {
	// a tree read already, with its constraints; a text is read as written
	if (fm && ltl_finite_routing() && !reads_as_written)
		fm = where_all_reads_exist<node>(fm);
	return solve_as_written<node>(fm, mode, fm);
}

// Solve: apply defs, reject temporal quantifiers, then run the solver.
template <NodeType node>
result<subtree_map<node, tref>> api<node>::solve(
	tref fm, solver_mode mode, const trefs& variables)
{
	return with_budget<node>([&] {
		result<subtree_map<node, tref>> r;
		LOG_TRACE << "solve/fm: " << LOG_FM(fm);
		TAU_TRY(fm, read_free_functions<node>(fm));
		TAU_TRY(tref a, formula_to_solve<node>(fm));
		LOG_DEBUG << "Formula to solve, definitions applied: " << LOG_FM(a);
		// The functions asked for are solved for as their coefficients.
		TAU_TRY(auto asked, second_order::open_functions<node>(a));
		if (!asked.empty() && mode != solver_mode::general)
			return r.with_error(code::unsupported_operation, "solve takes "
				"--min and --max only without functions");
		a = asked.formula;
		// A capture is one existential witness shared by its occurrences.
		TAU_TRY(a, bind_solve_captures<node>(a));
		// setting solver options
		solver_options options = {
			.splitter_one = node::ba::
				splitter_one(tau_type<node>()),
			.mode = mode
		};
		options.asked_points = variables;
		// Use the fully-expanded formula (a) so function/predicate refs are
		// resolved before reaching type-specific solvers.
		TAU_TRY_OR(r, tau_lang::solve<node>(a, options), code::internal_error,
			"tau_lang::solve returned neither a value nor an error");
		DBG(assert(r.is_well_formed());)
		// the check below reads a free capture as the solver does
		a = close_free_captures<node>(a);
		// A value of type tau is built from conjunctions of specifications
		// whose clause starts are implicit, so it may not mean what the
		// solver took it to mean: over finite traces the test of step 0
		// that splits a clause with a lookback is lost in a conjunction,
		// and the solver gave values that `sat` rejects. A solution with a
		// value of type tau is checked against the formula, and one that
		// fails the check is not given: that is a defect of the solver
		// (`code::internal_error`). A check that stops on an error of its
		// own, such as a limit the user set, gives that error.
		// The solution is put in for every occurrence of its variables, and
		// a bound variable may share a solved one's name (`fall b (a | b)`
		// beside `b = 1`): the bound variables take their canonical names
		// first, numbers, which no variable written can have.
		if (r.has_value() && std::ranges::any_of(r.value(),
			[](const auto& kv) {
				return is_tau_type<node>(find_ba_type<node>(kv.second));
			}))
		{
			tref fixed = canonize_quantifier_ids<node>(a);
			auto held = normalize_non_temp<node>(
				rewriter::replace<node>(fixed, r.value()));
			result<subtree_map<node, tref>> out;
			if (!held.has_value()) {
				out.merge(std::move(held));
				if (out.has_error()) return out;
				return out.with_error(code::internal_error,
					messages::solution_failed_its_check);
			}
			// A quantifier that the normalization leaves (over numbers) is
			// one it does not decide: the solution is then not refuted.
			const bool open = held.value()
				&& tree<node>::get(held.value()).find_top(
					is_logical_or_functional_quant<node>);
			if (!held.value() || (!open
				&& !tree<node>::get(held.value()).equals_T()))
				return out.with_error(code::internal_error,
					messages::solution_failed_its_check);
		}
		if (r.has_value() && !asked.empty()) {
			auto values = r.value();
			second_order::close_functions<node>(asked, values);
			// The values of the functions are put together here and not by
			// the solver, so they are checked as they are given: at their
			// arguments in the formula as written. A variable that the
			// solver left without a value may have any.
			tref put = second_order::put_functions<node>(asked, values);
			TAU_TRY(put, bind_solve_captures<node>(put));
			put = close_free_captures<node>(put);
			put = rewriter::replace<node>(put, values);
			for (tref v : trefs(get_free_vars<node>(put)))
				if (tree<node>::get(v).is(tree<node>::variable))
					put = tree<node>::build_wff_ex(v, put);
			auto held = normalize_non_temp<node>(put);
			result<subtree_map<node, tref>> out;
			if (!held.has_value()) {
				out.merge(std::move(held));
				if (out.has_error()) return out;
			}
			else if (tree<node>::get(held.value()).equals_F())
				return out.with_error(code::internal_error,
					messages::solution_failed_its_check);
			else if (!tree<node>::get(held.value()).equals_T())
				LOG_WARNING << "The values of the functions could not "
					"be checked against the formula";
			second_order::name_arguments<node>(asked, values);
			return r.with_value(std::move(values));
		}
		return r;
	});
}

// LGRS: normalize the equation, extract the bf_eq equality, then solve.
template <NodeType node>
result<subtree_map<node, tref>> api<node>::lgrs(tref equation) {
	return with_budget<node>([&] {
		result<subtree_map<node, tref>> r;
		using tt = tau::traverser;
		LOG_TRACE << "lgrs/equation: " << LOG_FM(equation);
		if (second_order::has_application<node>(equation))
			if (auto functions = second_order::free_functions<node>(equation);
				!functions.empty())
				return r.with_error(code::invalid_argument,
					"lgrs gives values to elements. Use solve for the free function "
					+ get_var_name<node>(functions.front()));
		if (equation && ltl_finite_routing() && !reads_as_written)
			equation = where_all_reads_exist<node>(equation);
		TAU_TRY(tref a, formula_to_solve<node>(equation));
		// A reproductive solution is a construction of Boolean algebras:
		// a variable whose values are the points of an order (qlt) has
		// none, and the BA one would bind it to a set (`x|y`).
		trefs typed_parts = get_free_vars<node>(a);
		for (tref k : tau::get(a).select_all(
			is<node, tau::ba_constant>)) typed_parts.push_back(k);
		for (tref v : typed_parts)
			if (size_t ty = tau::get(v).get_ba_type();
				pack_type_is_non_aba_omcat<node>(ty))
			{
				auto nm = ba_types<node>::name(ty);
				return r.with_error(code::invalid_argument,
					"lgrs solves equations of a Boolean algebra, "
					"and the type " + (nm.has_value() ? nm.value()
						: std::string("INVALID"))
					+ " is not one. Use solve to find points "
					"that satisfy an equation of points",
					{{ label::value, TAU_TO_STR(v) }});
			}
		// The solver takes every node whose first child is a variable for a
		// variable to solve for, and `fex x f` and `fall x f` hold their bound
		// variable there. Expand them by Boole's expansion first, as the
		// normalizer does (exact for a Boolean body; one with arithmetic, a
		// cast, min/max or a call over the variable keeps its quantifier and
		// is refused below).
		a = eliminate_functional_quantifiers<node>(a);
		tref eq = apply_all_xor_def<node>(norm_all_equations<node>(a));
		// A formula that folds to T or F has no equation left to solve.
		// Every assignment solves T: its LGRS is the identity on the free
		// variables of the argument (none when the caller folded it
		// already). No assignment solves F.
		if (eq && tau::get(eq).equals_F())
			return r.with_assert_check_error(code::unsat,
				messages::no_solution_found);
		if (eq && tau::get(eq).equals_T()) {
			subtree_map<node, tref> identity;
			for (tref v : get_free_vars<node>(equation)) {
				tref x = tau::get(tau::bf, v);
				identity[x] = x;
			}
			LOG_DEBUG << "Equation is T, LGRS is the identity";
			return r.with_assert_check_value(std::move(identity));
		}
		tref equality = tt(eq) | tau::bf_eq | tt::ref;
		if (!eq || !equality)
			return r.with_assert_check_error(code::invalid_argument,
				"lgrs takes one equation between Boolean terms");
		// Exclude non-Boolean operations from equation. The two sides live under
		// the bf_eq, not under `eq`: `eq` is the wff wrapping it and has a
		// single child.
		if (tau::get(equality)[0].find_top(is_non_boolean_term<node>) ||
			tau::get(equality)[1].find_top(is_non_boolean_term<node>))
			return r.with_assert_check_error(code::invalid_argument,
				"Found non-Boolean operation in equation");
		// a functional quantifier the expansion kept (its body is not Boolean)
		// would be solved for as if it were a variable
		if (tau::get(equality)[0].find_top(is_functional_quantifier<node>) ||
			tau::get(equality)[1].find_top(is_functional_quantifier<node>))
			return r.with_assert_check_error(code::invalid_argument,
				"Found a functional quantifier over a non-Boolean body in "
				"equation");

		LOG_DEBUG << "Equation to solve by LGRS, normalized with xor "
			"expanded: " << LOG_FM(eq);

		TAU_TRY_OR(r, tau_lang::lgrs<node>(eq), code::internal_error,
			"tau_lang::lgrs returned neither a value nor an error");
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

// Execution
// ------------------------------------------------------------

// The errors of the user that `run` refuses a specification for before it
// builds a program. api::run_accepts asks for the same ones, so every command
// that gives a verdict on a specification refuses it with the same error.

// Check every stream in @p written for reserved names, whatever its
// declared or inferred direction, before simplification can hide a name.
template <NodeType node>
result<bool> reserved_stream_refusal(tref written) {
	using tau = tree<node>;
	result<bool> r;
	if (tref reserved = written ? tau::get(written).find_top([](tref n) {
		return is_io_var<node>(n)
			&& is_reserved_stream_name(get_var_name<node>(n));
	}) : nullptr) return r.with_error(code::invalid_argument,
		"Stream name uses a reserved internal prefix",
		{{label::name, get_var_name<node>(reserved)}});
	return r.with_value(true);
}

// A stream position before step 0 in the main formula of @p spec, a formula or
// a specification (stream_before_start_message). Its definitions are not asked:
// one that only an update calls reads o1[-1] as the step before that update.
template <NodeType node>
result<bool> before_start_refusal(tref spec) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<bool> r;
	if (spec && tau::get(spec).is(tau::spec)) spec = tt(spec) | tau::main | tt::ref;
	if (const std::string why = stream_before_start_message<node>(spec);
		!why.empty()) return r.with_error(code::invalid_argument, why);
	return r.with_value(true);
}

// A variable left free in @p normalized, the normal form `run` builds its
// program from: the error names them as the check of the specification as
// written does (spec_free_variables_message). A free variable that only
// the normal form shows, as the body of a registered definition the main
// formula calls (`rfv_q(x:tau) := x = y`, then `always rfv_q(o[t]:tau)`),
// is named so too. Otherwise a warning names each one (has_free_vars),
// then the error.
template <NodeType node>
result<bool> free_variable_refusal(tref normalized) {
	result<bool> r;
	if (auto names = free_variable_names<node>(normalized); !names.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message(names));
	TAU_TRY(bool has_free, has_free_vars<node>(normalized));
	if (has_free) return r.with_error(code::invalid_argument,
		"the specification contains free variables");
	return r.with_value(true);
}

// Only validity ranges over the same inputs, outputs and trace length
// for both orders. The question has no strategy or declarations of its own.
template <NodeType node>
result<bool> read_orders_agree(tref a, tref b) {
	using tau = tree<node>;
	result<bool> r;
	const text_of_its_own_scope text;
	const inner_question_scope quiet;
	definitions_scope<node> session;
	tref same = tau::build_wff_equiv(a, b);
	if (tau::get(same).find_top(pack_lowers<node>)) {
		TAU_TRY(same, pack_lower_readings<node>(same));
	}
	use_hooks_guard<node> hooks_on(true);
	TAU_TRY(bool holds, api<node>::valid(same));
	return r.with_value(holds);
}

// A comparison that still needs a sample before step zero has one mark
// per occurrence and step. Keep the two readings until the whole formula
// has been read. Check that no choice changes it before giving either to any
// caller. No mark may reach a strategy or its stream declarations.
template <NodeType node>
struct open_read_bounds {
	using tau = tree<node>;
	tref fm, written, weak, strong;
	struct choice {
		tref variable;
		int way; // zero_open_mark::way
		std::string read;
	};
	std::vector<choice> choices;
	std::vector<zero_open_mark> reads;

	// The least and the greatest value of a formula on a trace over the choices of its
	// marks.
	struct ends {
		zero_value least, greatest;
		static ends neg(const ends& x) {
			return { zero_not<node>(x.greatest), zero_not<node>(x.least) }; }
		static ends join(const ends& x, const ends& y, bool any) {
			return { zero_join<node>(x.least, y.least, any),
				zero_join<node>(x.greatest, y.greatest, any) }; }
		static ends conj(const ends& x, const ends& y) { return join(x, y, false); }
		static ends disj(const ends& x, const ends& y) { return join(x, y, true); }
	};

	// The ends of @p f over the choices of the marks @p open. Each part is visited once.
	static ends ends_of(tref f, const subtree_set<node>& open,
		std::map<tref, ends>& done)
	{
		if (auto it = done.find(f); it != done.end()) return it->second;
		auto as_it_is = [](tref n) {
			const zero_value x{ zero_value::formula_v, n };
			return ends{ x, x }; };
		tref o = op_of<node>(f);
		const auto& t = tau::get(o ? o : f);
		ends x = as_it_is(f);
		std::vector<ends> ch;
		bool marked = false, same = true;
		for (tref c : t.children()) {
			const bool term = tau::get(c).is(tau::bf);
			marked = marked || (term && tau::get(c).find_top([&open](tref n) {
				return open.contains(n); }));
			ch.push_back(term ? as_it_is(c) : ends_of(c, open, done));
			same = same && ch.back().least.fm == c && ch.back().greatest.fm == c;
		}
		// every operator that is no connective grows with its operands
		auto with = [&](zero_value ends::*end) {
			trefs parts;
			for (const ends& c : ch)
				parts.push_back((c.*end).template as_formula<node>());
			tref n = tau::get(t.value, parts);
			return zero_value{ zero_value::formula_v, o ? tau::get(tau::wff, n) : n };
		};
		if (marked) x = { { zero_value::f_v }, { zero_value::t_v } };
		else if (!same) x = is_connective(t.value.nt)
			? connective_value(t.value.nt, x, [&ch](size_t i) { return ch[i]; })
			: ends{ with(&ends::least), with(&ends::greatest) };
		return done.emplace(f, x).first->second;
	}

	// @p started holds the marks from @p first on, @p as_written none of them.
	result<void> bind(tref started, tref as_written, size_t first = 0) {
		result<void> r;
		fm = weak = strong = started;
		written = as_written;
		if (first == zero_open_marks.size()) return r.with_value();
		auto marks = tau::get(fm).select_all([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::bf) && t.child_is(tau::variable)
				&& t[0].child_is(tau::io_var)
				&& is_numbered_stream_name(get_var_name<node>(t.first()),
					zero_open_mark_prefix);
		});
		if (marks.empty()) return r.with_value();
		TAU_TRY([[maybe_unused]] bool named, reserved_stream_refusal<node>(written));
		std::unordered_map<std::string, size_t> by_name;
		for (size_t i = first; i < zero_open_marks.size(); ++i)
			by_name.emplace(zero_open_marks[i].name, i);
		std::set<std::pair<std::string, long long>> listed;
		subtree_map<node, tref> low, high;
		for (tref b : marks) {
			const auto at = by_name.find(get_var_name<node>(tau::get(b).first()));
			if (!written || at == by_name.end())
				return r.with_error(code::unsupported_operation,
					"a read before step 0 is not supported yet in this formula");
			const auto& m = zero_open_marks[at->second];
			if (listed.emplace(m.read, m.step).second) reads.push_back(m);
			const size_t type = tau::get(b).get_ba_type();
			low[b] = m.way > 0 ? tau::_0(type) : tau::_1(type);
			high[b] = m.way < 0 ? tau::_0(type) : tau::_1(type);
			choices.push_back({ b, m.way, m.read });
		}
		{
			use_hooks_guard<node> hooks_off(false);
			weak = rewriter::replace<node>(fm, high);
			strong = rewriter::replace<node>(fm, low);
		}
		// A losing game can still have traces on which a choice matters.
		return check();
	}

	// Both readings refer to the same trace. Validity, unlike a game
	// against the inputs, ranges over every such trace.
	result<void> check() const {
		result<void> r;
		if (reads.empty()) return r.with_value();
		using tt = typename tau::traverser;
		auto main = [](tref f) -> tref {
			return tau::get(f).is(tau::spec)
				? (tt(f) | tau::main | tau::wff | tt::ref) : f;
		};
		const inner_question_scope quiet;
		definitions_scope<node> session;
		auto same = [&](tref lo, tref hi) -> result<bool> {
			result<bool> r;
			tref either;
			{
				use_hooks_guard<node> hooks_off(false);
				either = tau::build_wff_or(main(lo), tau::build_wff_neg(main(hi)));
				if (fm != main(fm))
					either = rewriter::replace<node>(fm, main(fm), either);
				// lo and hi start at step 0, but one clause asks both: it
				// would ask a statement of either that looks back nowhere
				// from the deepest read of the other on
				const validity_asked_scope asked;
				const start_reads_at_zero_scope zero;
				TAU_TRY(either, shift_forward_references<node>(either));
			}
			return api<node>::valid(either, true);
		};
		std::set<std::string> used;
		for (tref v : tau::get(fm).select_top(is_io_var<node>))
			used.insert(get_var_name<node>(v));
		size_t next = 0;
		auto free = [&](size_t type) {
			std::string name;
			do name = "o_choice_" + std::to_string(next++);
			while (used.contains(name) || is_declared_stream<node>(name));
			return build_out_var_at_n<node>(name, 0, type);
		};
		// Whether the choices of @p read, or of every read, change nothing. All
		// other comparisons have one free truth value on the trace in both
		// formulas. One with which the formula neither grows nor falls has no
		// least and no greatest choice, but a free value in each of the two.
		auto unchanged = [&](const std::string* read) {
			tref lo, hi;
			{
				use_hooks_guard<node> hooks_off(false);
				subtree_map<node, tref> low, high;
				subtree_set<node> open;
				for (const auto& c : choices) {
					const bool varies = !read || c.read == *read;
					if (varies && c.way) { open.insert(c.variable); continue; }
					const size_t type = tau::get(c.variable).get_ba_type();
					low[c.variable] = free(type);
					high[c.variable] = varies ? free(type) : low[c.variable];
				}
				auto with = [&](const auto& values, zero_value ends::*end) {
					std::map<tref, ends> done;
					return (ends_of(values.empty() ? fm
						: rewriter::replace<node>(fm, values), open,
						done).*end).template as_formula<node>();
				};
				lo = with(low, &ends::least);
				hi = with(high, &ends::greatest);
			}
			return same(lo, hi);
		};
		TAU_TRY(bool agree, unchanged(nullptr));
		if (agree) return r.with_value();

		// Vary one read at a time to name those that matter.
		std::map<std::string, bool> matters;
		for (const auto& m : reads) matters[m.read] = true;
		if (matters.size() > 1) for (auto& [read, matters_here] : matters) {
			TAU_TRY(bool same_without, unchanged(&read));
			matters_here = !same_without;
		}
		// A read far back is before step 0 at thousands of steps. Three
		// and more in a row are named by the first and the last.
		std::map<std::string, std::set<long long>> steps;
		long long deepest = 0;
		for (const auto& m : reads) if (matters.at(m.read)) {
			steps[m.read].insert(m.step);
			deepest = std::max(deepest, m.lookback);
		}
		const bool one = steps.size() == 1 && steps.begin()->second.size() == 1;
		std::vector<std::string> names;
		for (const auto& m : reads) {
			auto& at = steps[m.read];
			while (!at.empty()) {
				const long long first = *at.begin();
				long long next = first;
				while (at.erase(next)) ++next;
				if (next - first > 2) names.push_back(m.read + " at steps "
					+ std::to_string(first) + " to " + std::to_string(next - 1));
				else for (long long s = first; s < next; ++s)
					names.push_back(m.read + " at step " + std::to_string(s));
			}
		}
		std::string text;
		for (size_t i = 0; i < names.size(); ++i)
			text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
		return r.with_error(code::unsupported_operation, (one
			? "the read " + text + " is a read before step 0"
			: "the reads " + text + " are reads before step 0")
			+ ", and the formula can depend on "
			+ (one ? "it" : "them") + " there: every "
			"statement starts at step 0, and a stream has no value "
			"before it. " + cover_read_advice<node>(written, deepest));
	}
};

template <NodeType node>
tref unmark_division(tref f) {
	auto bare = [](tref b) { return without_mark<node>(b); };
	return post_order<node>(f).apply_unique(bare);
}

// What a division whose divisor can be 0 leaves open in @p fm: the formula for all its
// quotients there, and for some. They are the same formula where the text covers each such
// divisor, as the definitions put in can do. In one step the unknown is a word, so the two
// occurrences in x / y = z || x / y != z must agree. Name each division just inside
// the last binder it reads. An unrelated existential can then match it.
template <NodeType node>
result<division_bounds> division_readings(tref fm, tref written) {
	using tau = tree<node>;
	using logic = formula_algebra<node>;
	using ends = typename open_read_bounds<node>::ends;
	result<division_bounds> r;
	auto divides = [](tref f) {
		return has_division<node>(f) || has_division_in_constant<node>(f); };
	if (!fm || (!divides(fm) && std::ranges::none_of(definitions_read_by_calls<node>(fm),
		[&divides](const auto& rule) { return divides(rule.second); })))
		return r.with_value(division_bounds{ fm, fm, {} });
	const tref as_read = fm;
	use_hooks_guard<node> hooks_off(false);
	const auto& t = tau::get(fm);
	if (t.is(tau::spec) || t.is(tau::start) || t.find_top(is<node, tau::ref>)) {
		TAU_TRY(fm, api<node>::apply_all_defs(fm));
	}
	// A constant of type tau is one set of programs also where nothing asks whether it is
	// 0 or 1, as in `u[t] = {...}`.
	if constexpr (pack_has_tau_ba_v<node>)
		for (tref c : tau::get(fm).select_top(is<node, tau::ba_constant>))
			if (has_division_in_constant<node>(c)) {
				TAU_TRY(tref body, program_set_detail::spec_of_constant<node>(
					tau::get(c).get_ba_constant()));
				TAU_TRY(body, settled_divisions<node>(body));
			}
	fm = without_covered_divisions<node>(fm);
	if (!tau::get(fm).is(tau::wff) || !has_division<node>(fm))
		return r.with_value(division_bounds{ fm, fm, {} });

	auto steps = [](tref b) {
		std::set<std::pair<bool, int_t>> at;
		for (tref v : tau::get(b).select_top(is_child<node, tau::io_var>)) {
			const bool fixed = is_io_initial<node>(v);
			at.emplace(fixed, fixed ? get_io_time_point<node>(v) : steps_ahead<node>(v));
		}
		if (at.empty()) at.emplace(false, 0);
		return at;
	};
	// Where two terms read the same steps: at each step (T), where the clock brings a read
	// at a fixed step and one that moves together, `o1[t]` and `o1[3]` at 3, or nowhere.
	auto same_steps = [&steps](tref a, tref b) -> tref {
		const auto of_a = steps(a), of_b = steps(b);
		if (of_a == of_b) return tau::_T();
		const tref time = time_variable_of<node>({ a, b });
		if (!time) return nullptr;
		auto at = [](const auto& reads, int_t step) {
			std::set<int_t> read;
			for (auto [fixed, k] : reads) read.insert(fixed ? k : step + k);
			return read;
		};
		auto all = of_a;
		all.insert(of_b.begin(), of_b.end());
		std::set<int_t> meet;
		for (auto [fixed, k] : all) for (auto [stays, d] : all)
			if (fixed && !stays && k >= d) meet.insert(k - d);
		tref same = nullptr;
		for (int_t step : meet) {
			const auto read = at(of_a, step);
			if (*read.begin() < 0 || read != at(of_b, step)) continue;
			tref c = step_clock<node>(tau::ctn_eq, get_var_name<node>(time), step);
			same = same ? logic::disj(same, c) : c;
		}
		return same;
	};
	auto pair = [](tref l, tref h) {
		return ends{ { zero_value::formula_v, l }, { zero_value::formula_v, h } };
	};
	struct word { tref term, x, d, q, allowed, value; };
	// Whether @p n is made of clock tests, as `[t = 1] || [t = 3]`: the step alone tells its
	// truth, and it can stand outside of the quantifier of a word. A part that holds a term
	// cannot, though the step may tell its truth too: the term may hold the word.
	auto told_by_step = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.find_top(is<node, tau::constraint>)
			|| t.find_top(is<node, tau::bf>)) return false;
		const auto [yes, no] = early_time_detail::truth_steps<node>(n);
		return early_time_detail::intersect(yes, no).iv.empty();
	};
	// @p f for each number that the quotient @p u can be (@p all), or for one. Only the part
	// that holds the word is bound. What the step alone tells does not hang on the word and
	// stays outside of the data quantifier for the temporal solver: one case for each of the
	// truths that such parts have together at some step.
	auto bind = [&told_by_step](auto&& self, bool all, const word& u, tref f) -> tref {
		const tref v = tau::get(u.q).first();
		auto holds = [v](tref n) {
			return subtree_vec_contains<node>(get_free_vars<node>(n), v); };
		if (!holds(f)) return f;
		const auto& op = tau::get(f)[0];
		if (op.is(tau::wff_and) || op.is(tau::wff_or) || op.is(tau::wff_neg)) {
			trefs ch = op.get_children();
			if (std::ranges::count_if(ch, holds) == 1) {
				tref& part = *std::ranges::find_if(ch, holds);
				part = self(self, all != op.is(tau::wff_neg), u, part);
				return tau::get(tau::wff, tau::get(op.value, ch));
			}
		}
		trefs parts = tau::get(f).select_top(told_by_step);
		if (u.allowed) for (tref p : tau::get(u.allowed).select_top(told_by_step))
			parts.push_back(p);
		if (!parts.empty()) {
			std::vector<early_time_detail::step_set> yes;
			std::set<size_t> changes{ 0 };
			for (tref p : parts) {
				yes.push_back(early_time_detail::truth_steps<node>(p).first);
				for (const auto& [first, last] : yes.back().iv) {
					changes.insert(first);
					if (last != early_time_never) changes.insert(last + 1);
				}
			}
			std::set<std::vector<bool>> told;
			tref cases = nullptr;
			for (size_t step : changes) {
				std::vector<bool> truth;
				for (const auto& x : yes)
					truth.push_back(early_time_detail::has_step(x, step));
				if (!told.insert(truth).second) continue;
				subtree_map<node, tref> values;
				tref here = nullptr;
				for (size_t i = 0; i < parts.size(); ++i) {
					if (!values.emplace(parts[i], truth[i] ? tau::_T()
						: tau::_F()).second) continue;
					tref p = truth[i] ? parts[i] : logic::neg(parts[i]);
					here = here ? logic::conj(here, p) : p;
				}
				word v = u;
				if (v.allowed) v.allowed = rewriter::replace<node>(v.allowed, values);
				here = logic::conj(here, self(self, all, v,
					rewriter::replace<node>(f, values)));
				cases = cases ? logic::disj(cases, here) : here;
			}
			return cases;
		}
		if (u.allowed) f = all ? logic::disj(logic::neg(u.allowed), f)
			: logic::conj(u.allowed, f);
		return all ? tau::build_wff_all(v, f, false) : tau::build_wff_ex(v, f, false);
	};
	auto type = [](tref x) {
		const auto& t = tau::get(x);
		return t.child_is(tau::bf_cast) && t[0].value.ext
			? t[0][0].get_ba_type() : t.get_ba_type();
	};
	// A shifted sample must stay inside the comparison that decides
	// what to do before step zero. Vary only the bits at a zero divisor.
	auto shifted = [](tref b, tref q) {
		const auto& op = tau::get(b)[0];
		const size_t t = op.get_ba_type(), width = pack_modular_width<node>(t);
		const size_t bits = pack_type_of_reading<node>(t, false,
			static_cast<unsigned short>(width)).value_or(t);
		auto cast = [&](tref x, size_t to) {
			return bits == t ? x : tau::get_typed(tau::bf,
				tau::get_typed(tau::bf_cast, x, to), to);
		};
		auto term = [](size_t nt, const trefs& ch, size_t ty) {
			return tau::get_typed(tau::bf, tau::get(node(nt, 0, true, ty, 1), ch), ty);
		};
		tref one = pack_modular_constant<node>(bits, std::string(width - 1, '0') + "1");
		tref nz = term(tau::bf_min, { cast(op.second(), bits), one }, bits);
		tref mask = term(tau::bf_neg, { term(tau::bf_sub, { tau::_0(bits), nz }, bits) }, bits);
		tref delta = term(tau::bf_and, { q, cast(mask, t) }, t);
		return term(tau::bf_xor, { b, delta }, t);
	};
	std::vector<word> words;
	size_t next = 0;
	bool tied = true, ties = false;
	const trefs open = tau::get(fm).select_all(is_open_division<node>);
	std::function<ends(tref, bool)> visit = [&](tref w, bool enter) -> ends {
		if (!has_division<node>(w)) return pair(w, w);
		const bool timed = enter && has_temporal_operator<node>(w);
		const size_t first = words.size();
		if (enter && !timed) {
			const auto outside = get_free_vars<node>(w);
			auto replace = [&](tref b) -> tref {
				const auto& bf = tau::get(b);
				if (!bf.is(tau::bf) || !bf.has_child()
					|| !is_open_division<node>(bf.first())) return b;
				const auto& op = bf[0];
				const tref d = marked_operand<node>(op.second()),
					x = marked_operand<node>(op.first());
				for (tref v : get_free_vars<node>(b))
					if (tau::get(v).is(tau::variable)
						&& !get_var_name<node>(v).starts_with("@quotient")
						&& !subtree_vec_contains<node>(outside, v)) return b;
				// Signed lowering divides magnitudes. Compare the operands
				// before the sign was taken, including their types.
				tref q = tau::build_bf_variable("@quotient" + std::to_string(next++),
					op.get_ba_type());
				tref value = q, allowed = nullptr;
				if (bf.find_top([](tref n) {
					const auto& v = tau::get(n);
					return v.is(tau::io_var) && v.children_size() > 1
						&& (is_io_initial<node>(n) || is_io_shift<node>(n) || is_io_ahead<node>(n));
				})) value = shifted(unmark_division<node>(b), q);
				else if (!tau::get(d).equals_0()) allowed = logic::disj(
					tau::build_bf_eq_0(d), tau::build_bf_eq(q, b));
				for (const auto& u : words) {
					if (tau::subtree_equals(b, u.term)) return u.value;
					const tref same = op.value == tau::get(u.term)[0].value
						&& type(x) == type(u.x) && type(d) == type(u.d)
						? same_steps(b, u.term) : nullptr;
					if (!same) continue;
					ties = true;
					if (!tied) continue;
					tref equal = logic::conj(tau::build_bf_eq(x, u.x),
						tau::build_bf_eq(d, u.d));
					// a fixed read has its word within the value (shifted)
					tref tie = tau::get(same).equals_T()
						? logic::disj(logic::neg(equal), tau::build_bf_eq(q, u.q))
						: logic::disj(logic::neg(logic::conj(same, equal)),
							tau::build_bf_eq(value, u.value));
					allowed = allowed ? logic::conj(allowed, tie) : tie;
				}
				words.push_back({ b, x, d, q, allowed, value });
				return value;
			};
			w = post_order<node>(w).apply_unique(replace);
		}
		const auto& op = tau::get(w)[0];
		const bool scope = timed || op.is(tau::wff_all) || op.is(tau::wff_ex);
		auto p = pair(w, w);
		if (has_division<node>(w) && (scope || is_connective(op.value.nt))) {
			trefs lo = op.get_children(), hi = lo;
			for (size_t i = 0; i < lo.size(); ++i) if (tau::get(lo[i]).is(tau::wff)) {
				auto part = visit(lo[i], scope);
				lo[i] = part.least.fm;
				hi[i] = part.greatest.fm;
			}
			if (is_connective(op.value.nt) && lo != hi)
				p = connective_value(op.value.nt, p, [&](size_t i) { return pair(lo[i], hi[i]); });
			else p = pair(tau::get(tau::wff, tau::get(op.value, lo)),
				tau::get(tau::wff, tau::get(op.value, hi)));
		} else if (tau::get(w).find_top(is_functional_quantifier<node>)) {
			// A formula cannot bind a word inside a meet or join. Where
			// a local divisor can vanish, leave its comparison open.
			for (tref g : term_domains<node>(w, [](tref n) -> tref {
				return is_open_division<node>(n) ? logic::neg(tau::build_bf_eq_0(
					marked_operand<node>(tau::get(n).second()))) : nullptr;
			})) p = pair(logic::conj(g, p.least.fm), logic::disj(logic::neg(g), p.greatest.fm));
		}
		while (words.size() > first) {
			const word u = words.back();
			words.pop_back();
			p = pair(bind(bind, true, u, p.least.fm), bind(bind, false, u, p.greatest.fm));
		}
		return p;
	};
	// The body of an `always` or a `sometimes` that leaves a division open at each step.
	auto statement = [](tref w) -> tref {
		const auto& op = tau::get(w)[0];
		return (op.is(tau::wff_always) || op.is(tau::wff_sometimes))
			&& has_division<node>(w) && !has_temporal_operator<node>(op.first())
			? op.first() : nullptr;
	};
	auto divide_alike = [](tref a, tref b) {
		const trefs of_b = tau::get(b).select_all(is_open_division<node>);
		return tau::get(a).find_top([&](tref x) {
			return is_open_division<node>(x) && std::ranges::any_of(of_b, [x](tref y) {
				return tau::get(x).value == tau::get(y).value; }); }) != nullptr;
	};
	auto joins = [](const tau& op, bool holds) {
		return op.is(tau::wff_neg) || (holds ? op.is(tau::wff_and) : op.is(tau::wff_or)
			|| op.is(tau::wff_imply) || op.is(tau::wff_rimply)); };
	// @p w with the divisions of one step in one scope, where statements hold together. What
	// holds at every step holds where another statement does: `F a && G b` is
	// `F (a && b) && G b`, and two of `always` are one. An `or` and `a -> b` ask the same of
	// what has to fail. Two goals that the clocks leave the same single step are one:
	// `(F ([t = 3] && a)) && F ([t = 3] && b)` is `F ([t = 3] && a && b)`. A comparison that
	// reads back is not written twice, since each has a truth of its own before its first
	// sample.
	std::function<tref(tref)> in_one_scope = [&](tref w) -> tref {
		if (!has_division<node>(w) || !has_temporal_operator<node>(w)) return w;
		const auto& whole = tau::get(w)[0];
		const bool holds = joins(whole, true);
		if (!holds && !joins(whole, false)) {
			trefs ch = whole.get_children();
			for (tref& c : ch) if (tau::get(c).is(tau::wff)) c = in_one_scope(c);
			return tau::get(tau::wff, tau::get(whole.value, ch));
		}
		// @p x with f(y, holds) for each part y that has to hold, or to fail
		auto parts = [&joins](auto& self, tref x, bool holds, auto& f) -> tref {
			const auto& op = tau::get(x)[0];
			if (!joins(op, holds)) return f(x, holds);
			trefs ch = op.get_children();
			for (size_t i = 0; i < ch.size(); ++i)
				ch[i] = self(self, ch[i], holds == (operand_way(op.value.nt, i) > 0), f);
			return tau::get(tau::wff, tau::get(op.value, ch));
		};
		trefs every;
		std::map<size_t, trefs> goals; // by the only step that can meet them
		auto at_every_step = [](tref x, bool holds) {
			return tau::get(x)[0].is(tau::wff_always) == holds; };
		auto only_step = [](tref b, bool holds) -> std::optional<size_t> {
			const auto [yes, no] = early_time_detail::truth_steps<node>(b);
			const auto& met = holds ? yes : no;
			if (met.iv.size() != 1 || met.iv[0].first != met.iv[0].second)
				return std::nullopt;
			return met.iv[0].first;
		};
		auto collect = [&](tref x, bool holds) {
			tref b = statement(x);
			if (!b) return x;
			const auto step = only_step(b, holds);
			if (!holds) b = logic::neg(b);
			if (at_every_step(x, holds)) every.push_back(b);
			else if (step) goals[*step].push_back(b);
			return x;
		};
		parts(parts, w, holds, collect);
		const tref joined = every.empty() ? nullptr : tau::build_wff_and(every);
		bool placed = false;
		auto place = [&](tref x, bool holds) -> tref {
			tref b = statement(x);
			if (!b) return in_one_scope(x);
			if (at_every_step(x, holds)) {
				if (every.size() == 1) return x;
				if (std::exchange(placed, true)) return holds ? tau::_T() : tau::_F();
				b = holds ? joined : logic::neg(joined);
			} else {
				if (const auto step = only_step(b, holds);
					step && goals.at(*step).size() != 1)
				{
					const trefs met = std::exchange(goals.at(*step), {});
					if (met.empty()) return holds ? tau::_T() : tau::_F();
					b = tau::build_wff_and(met);
					if (!holds) b = logic::neg(b);
				}
				if (joined && get_deepest_lookback<node>(joined) == 0
					&& divide_alike(b, joined))
						b = holds ? logic::conj(b, joined)
							: logic::disj(b, logic::neg(joined));
			}
			return tau::get(tau::wff, tau::get(tau::get(x)[0].value, trefs{ b }));
		};
		return parts(parts, w, holds, place);
	};
	auto readings = [&]() -> result<std::pair<tref, tref>> {
		result<std::pair<tref, tref>> r;
		auto finish = [](tref f) {
			return canonize_quantifier_ids<node>(unmark_division<node>(f));
		};
		const auto p = visit(in_one_scope(fm), true);
		tref low = finish(p.least.fm), high = finish(p.greatest.fm);
		// New comparisons on signed operands need the same lowering as
		// the original comparison. Finite traces lower them with their reads.
		if (!ltl_finite_routing() || reads_as_written) {
			const bool shared = low == high;
			TAU_TRY(low, pack_lower_readings<node>(low));
			if (shared) high = low;
			else { TAU_TRY(high, pack_lower_readings<node>(high)); }
		}
		return r.with_value({ low, high });
	};
	division_bounds out;
	TAU_TRY(std::tie(out.low, out.high), readings());
	if (out.low == out.high) return r.with_value(std::move(out));
	if (ties) {
		tied = false;
		TAU_TRY(std::tie(out.free_low, out.free_high), readings());
	}
	// What is left is named as the user wrote it: a tree as it is read has the names of its
	// bound variables and the types that the typing gave.
	auto divisions = [](tref f) {
		return f ? tau::get(f).select_all(is<node>({ tau::bf_div, tau::bf_mod })) : trefs{}; };
	auto kind = [](tref n) { return tau::get(n).get_type(); };
	const trefs ours = divisions(as_read), theirs = divisions(written);
	const bool paired = std::ranges::equal(ours, theirs, {}, kind, kind);
	auto source_of = [&](tref op) -> tref {
		if (theirs.size() == 1 && kind(theirs[0]) == kind(op)) return theirs[0];
		if (paired) for (size_t i = 0; i < ours.size(); ++i)
			if (tau::subtree_equals(ours[i], op)) return theirs[i];
		return nullptr;
	};
	auto show = [](tref b) {
		return off_str<node>(with_written_sign_calls<node>(tau::trim_right_sibling(b))); };
	// The user can type a comparison so that it holds no division by 0: where one of its
	// divisors is 0 the side without a division gets a value of its own. This is the
	// comparison that holds the division @p source, if it has such a side.
	auto comparison_of = [&](tref source) -> tref {
		tref comparison = tau::get(written).find_top([&](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t[0].children_size() == 2
				&& t[0][0].is(tau::bf) && t[0][1].is(tau::bf)
				&& t.find_top([&](tref x) { return x == source; }) != nullptr; });
		if (!comparison || tau::get(comparison).find_top(is_functional_quantifier<node>))
			return nullptr;
		return std::ranges::any_of(tau::get(comparison)[0].get_children(),
			[&](tref side) { return divisions(side).empty(); }) ? comparison : nullptr;
	};
	std::string context, left, typed;
	tref covered = nullptr; // the first such comparison, with all its divisors
	std::vector<std::string> divisors;
	std::set<std::string> named;
	bool written_0 = true;
	for (tref op : open) {
		const auto& o = tau::get(op);
		tref x = marked_operand<node>(o.first()), d = marked_operand<node>(o.second());
		const bool is_0 = zero_word<node>(d);
		written_0 = written_0 && is_0;
		if (tref source = source_of(op)) {
			x = tau::get(source).first();
			d = tau::get(source).second();
			if (tref c = is_0 ? nullptr : comparison_of(source);
				c && (!covered || c == covered))
			{
				covered = c;
				if (!std::ranges::contains(divisors, show(d)))
					divisors.push_back(show(d));
			}
		} else if (tref call = written ? tau::get(written).find_top(is<node, tau::ref>)
			: nullptr) context = "In `" + tau::get(call).to_str() + "`, ";
		const std::string text = "`" + show(x) + (o.is(tau::bf_div) ? " / " : " % ")
			+ show(d) + "`";
		if (named.insert(text).second) left += (left.empty() ? "" : " or in ") + text;
	}
	if (covered) {
		for (const auto& d : divisors)
			typed += (typed.empty() ? "" : " || ") + d + " = 0";
		if (divisors.size() > 1) typed = "(" + typed + ")";
		const trefs sides = tau::get(covered)[0].get_children();
		typed = ": write `(" + typed + " ? "
			+ show(*std::ranges::find_if(sides, [&](tref side) {
				return divisions(side).empty(); }))
			+ " = 0 : " + show(covered) + ")` in place of the comparison";
	}
	out.why = context + "under overflow off the divisor can be 0 in " + left
		+ ". The answer depends on its value, chosen anew at each step. " + (written_0
		? "A division by 0 has no value of its own."
		: "Say what holds there" + typed + ", as in "
			"`realizable always (i2[t] = 0 ? o1[t] = 0 : o1[t] = i1[t] / i2[t])`.");
	return r.with_value(std::move(out));
}

/** @internal @copydoc settled_divisions @endinternal */
template <NodeType node>
result<tref> settled_divisions(tref fm) {
	result<tref> r;
	TAU_TRY(auto p, division_readings<node>(fm));
	if (p.low == p.high) return r.with_value(p.low);
	TAU_TRY(bool same, read_orders_agree<node>(p.low, p.high));
	if (!same) return r.with_error(code::type_error, p.why, {{ label::value,
		truncate_for_message(TAU_TO_STR(unmark_division<node>(fm))) }});
	return r.with_value(unmark_division<node>(fm));
}

// A program must work for every possible word. If even the weaker
// formula loses, its loss is the one to explain.
template <NodeType node>
result<tref> robust_program(tref fm, tref written = nullptr) {
	result<tref> r;
	TAU_TRY(auto p, division_readings<node>(fm, written));
	if (p.low == p.high) return r.with_value(p.low);
	const inner_question_scope quiet;
	TAU_TRY(bool works, api<node>::realizable(p.low, true));
	if (works) return r.with_value(p.low);
	TAU_TRY(bool possible, api<node>::realizable(p.high, true));
	if (possible) return r.with_error(code::type_error, p.why);
	return r.with_value(p.high);
}

// A normal form can later be used with any assignment.
template <NodeType node>
bool keep_division(tref& fm, result<tref>& r) {
	if (!has_division<node>(fm)) return false;
	const inner_question_scope quiet;
	using logic = formula_algebra<node>;
	auto readings = division_readings<node>(fm);
	if (readings.has_value()) {
		const auto& p = readings.value();
		auto agree = [&](tref low, tref high) {
			if (low == high) return true;
			auto same = has_temporal_operator<node>(fm)
				? read_orders_agree<node>(low, high)
				: is_non_temp_nso_unsat<node>(
					reget_canonized<node>(logic::conj(high, logic::neg(low))));
			return same.has_value() && same.value();
		};
		if ((p.free_low && agree(p.free_low, p.free_high)) || agree(p.low, p.high)) {
			fm = unmark_division<node>(fm);
			return false;
		}
	}
	r.warning("the formula is kept as typed because a divisor can be 0 "
		"and its context can still cover that case");
	return true;
}

// The specification @p read gives, started at step 0, with its bounds. @p written gives
// it unstarted. An API call can run within a command. Its marks live only until the
// specification has been read and must leave the command's marks intact.
template <NodeType node>
result<open_read_bounds<node>> read_with_bounds(marking by, auto&& read,
	auto&& written)
{
	result<open_read_bounds<node>> r;
	struct local_marks {
		size_t first = zero_open_marks.size();
		~local_marks() { zero_open_marks.resize(first); }
	} marks;
	auto started = [&] {
		const scoped_value marked{ marked_for, by };
		return read();
	}();
	TAU_TRY(tref fm, std::move(started));
	open_read_bounds<node> bounds;
	TAU_TRY_VOID(bounds.bind(fm, zero_open_marks.size() == marks.first
		? fm : written(), marks.first));
	return r.with_value(std::move(bounds));
}

template <NodeType node>
result<tref> read_run_spec(auto&& read, auto&& written) {
	result<tref> r;
	TAU_TRY(auto bounds, read_with_bounds<node>(marking::run, read, written));
	return r.with_value(bounds.weak);
}

// What @p decide says of the specification @p read gives, started at step 0
// (read_with_bounds): with @p validity whether it holds on every trace, else whether it
// can be met. The two bounds already agree on every trace.
template <NodeType node>
result<bool> verdict_from_zero(bool validity, auto&& read, auto&& written,
	auto&& decide)
{
	result<bool> r;
	auto started = [&] {
		std::optional<validity_asked_scope> asked;
		if (validity) asked.emplace();
		return read_with_bounds<node>(marking::verdict, read, written);
	}();
	TAU_TRY(auto bounds, std::move(started));
	TAU_TRY(const bool v, decide(validity ? bounds.strong : bounds.weak));
	return r.with_value(v);
}

// @p spec with every statement started at step 0 (README "Lookback initialization").
// Over finite traces each comparison says itself whether the step it reads exists.
template <NodeType node>
result<tref> statements_from_zero(tref spec) {
	if (ltl_finite_routing()) return result<tref>{}.with_value(spec);
	const start_reads_at_zero_scope zero;
	use_hooks_guard<node> hooks_off(false);
	return shift_forward_references<node>(spec);
}

template <NodeType node>
result<tref> run_program<node>::start(tref spec) {
	return read_run_spec<node>([&] {
		return statements_from_zero<node>(spec); }, [&] { return spec; });
}

// @p spec, a formula, a specification or a term, as a decision takes it: typed with the
// registered definitions its calls reach, and started at step 0 with them. A text comes
// @p started, and only such definitions make it start again. A formula comes back as one.
template <NodeType node>
result<tref> decision_input(tref spec, bool started) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	// a term of type tau is a set of programs, each started as it is compiled
	const tref input = tau_term_of<node>(spec) ? nullptr
		: run_input_of<node>(spec);
	if (!input) return r.with_value(spec);
	const tref joined = join_registered_definitions<node>(input);
	if (started && joined == input) return r.with_value(input);
	TAU_TRY(tref typed, api<node>::simplify_as_written(joined));
	TAU_TRY(typed, statements_from_zero<node>(typed));
	return r.with_value(tau::get(input).is(tau::wff)
		&& tau::get(typed).is(tau::spec)
			? (tt(typed) | tau::main | tau::wff | tt::ref) : typed);
}

// Source names precede binder numbering and signed lowering.
inline thread_local tref division_source = nullptr;

template <NodeType node, typename F>
result<bool> verdict_of_tree(tref fm, bool started, tree_question question, F&& decide) {
	result<bool> r;
	// Check the user's names before simplification can hide one. Only
	// realizability also asks about free variables in the program of run.
	TAU_TRY([[maybe_unused]] bool accepted,
		api<node>::run_accepts(fm, question == tree_question::realizable));
	auto ask = [&](tref f) {
		// A strategy of the weaker reading alone must not be exported.
		bool first = true;
		return decide_divisions<node>(f, [&](tref reading) {
			if (std::exchange(first, false)) return decide(reading);
			strategy_export_scope discard;
			return decide(reading);
		}, division_source);
	};
	TAU_TRY(bool v, started ? ask(fm) : verdict_from_zero<node>(
		question == tree_question::valid,
		[&] { return decision_input<node>(fm, false); },
		[&] { return fm; }, ask));
	return r.with_assert_check_value(v);
}

template <NodeType node>
result<tref> read_run_spec(tau_spec<node>& spec) {
	result<tref> r;
	spec.keep_as_written();
	spec.check_spec_time(check_spec_time<node>);
	TAU_TRY(tref value, read_run_spec<node>([&] { return spec.get(); },
		[&] { return spec.as_written(); }));
	TAU_TRY_VOID(command_formula<node>(value, spec.as_written()));
	return r.with_value(value);
}

template <NodeType node>
result<tref> run_tree(tref spec, bool started) {
	using tau = tree<node>;
	result<tref> r;
	if (tau::get(spec).is(tau::start) && tau::get(spec).child_is(tau::spec))
		spec = tau::get(spec).first();
	// Type the calls with the registered definitions they reach.
	if (tref joined = join_registered_definitions<node>(spec); joined != spec) {
		TAU_TRY(spec, api<node>::simplify_as_written(joined));
	}
	if (!started) {
		TAU_TRY(spec, run_program<node>::start(spec));
	}
	TAU_TRY(spec, robust_program<node>(spec));
	tref built = reget_canonized<node>(spec);
	if (!built) return r.with_error(code::internal_error,
		"simplification failed (reget)");
	return r.with_value(built);
}

// With every definition in hand a call that none applies to is an error.
// The free-variable check of a decision can have fewer definitions.
template <NodeType node>
result<run_program<node>> run_program<node>::prepare(const rr<node>& nso_rr,
	bool every_definition)
{
	using tau = tree<node>;
	result<run_program> r;
	TAU_TRY_OR(tref applied, nso_rr_apply_to_run<node>(nso_rr),
		code::internal_error, "Failed to apply definitions");
	// The callers check the specification as written; this is the check
	// of what is run.
	if (auto names = free_variable_names<node>(applied); !names.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message(names));
	TAU_TRY([[maybe_unused]] bool starts, before_start_refusal<node>(applied));
	if (every_definition) {
		TAU_TRY(applied, refuse_unresolved_calls<node>(applied,
			nso_rr.rec_relations));
	}
	TAU_TRY_OR(tref normalized, normalize(applied, true),
		code::internal_error, "Normalization failed");
	TAU_TRY([[maybe_unused]] bool closed, free_variable_refusal<node>(normalized));
	return r.with_value(run_program{ tau::geth(applied), tau::geth(normalized) });
}

template <NodeType node>
result<tref> run_normal_form(const rr<node>& nso_rr, bool every_definition = false) {
	result<tref> r;
	TAU_TRY(auto program, run_program<node>::prepare(nso_rr, every_definition));
	return r.with_value(program.formula->get());
}

// The caller supplies a formula without the parse of a specification.
// Give its streams their directions before normalizing its parts.
template <NodeType node>
result<run_program<node>> run_program<node>::from_formula(tref spec,
	const io_context<node>& ctx)
{
	using tau = tree<node>;
	result<run_program> r;
	if (!spec) return r.with_error(code::invalid_argument, messages::invalid_arguments);
	// The low-level constructor also takes an unscoped invariant body.
	// It has no statement to start. run() rejects free time at its boundary.
	const bool fragment = tau::get(spec).is(tau::wff) && open_time_fragment<node>(spec);
	TAU_TRY(spec, run_tree<node>(spec, fragment));
	rr<node> rules;
	if (tau::get(spec).is(tau::spec)) {
		io_context<node> local = ctx;
		TAU_TRY(rules, get_nso_rr<node>(local, spec));
	} else rules.main = tau::geth(resolve_io_vars<node>(ctx, spec));
	TAU_TRY(auto program, prepare(rules));
	return r.with_value(std::move(program));
}

// What `run` reads of @p input: a spec or a formula, a parsed spec, which
// comes as `start`, unwrapped to the spec it holds. Null for anything else,
// as a term of type tau or a set of programs, which `run` reads itself.
template <NodeType node>
tref run_input_of(tref input) {
	using tau = tree<node>;
	if (input && tau::get(input).is(tau::start)
		&& tau::get(input).child_is(tau::spec))
			input = tau::get(input).first();
	if (!input || !(tau::get(input).is(tau::spec)
		|| tau::get(input).is(tau::wff))) return nullptr;
	return input;
}

// Check occurrences, not whole conjuncts. A temporal operator binds both
// operands, but never a sibling of the operator. A call can bind its
// argument or omit it entirely, so inspect the expansion with hooks off.
template <NodeType node>
result<bool> check_spec_time(tref input) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<bool> r;
	const tref spec = run_input_of<node>(input);
	if (!spec) return r.with_value(true);
	tref fm = tau::get(spec).is(tau::spec)
		? (tt(spec) | tau::main | tau::wff | tt::ref) : spec;
	if (!fm) return r.with_value(true);
	use_hooks_guard<node> hooks_off(false);
	auto reads_time = [](tref n) {
		return tau::get(n).is(tau::constraint)
			|| (is_io_var<node>(n) && !is_io_initial<node>(n));
	};
	if (tau::get(fm).find_top_until(is<node, tau::ref>,
		is_temporal_quantifier<node>))
	{
		const tref joined = join_registered_definitions<node>(spec);
		if (tau::get(joined).is(tau::spec)) {
			// If every read in the definitions and the call arguments
			// is already bound, expansion cannot expose a free time.
			// In particular, checking the scope of a past operator
			// in a recurrence need not decide its fixed point.
			if (!tau::get(joined).find_top_until(reads_time, [](tref n) {
				return is_temporal_quantifier<node>(n)
					|| tau::get(n).is(tau::ba_constant);
			})) return r.with_value(true);
			TAU_TRY(auto defs, tau_lang::get_nso_rr<node>(joined));
			// first the fixed points, as in the evaluation: a call
			// beside one can have no say then
			if (!ltl_finite_routing()) {
				TAU_TRY(fm, calculate_all_fixed_points<node>(
					transform_ref_args_to_captures<node>(defs)));
				defs.main = tau::geth(fm);
			}
			TAU_TRY(fm, calls_written_out<node>(defs));
			// a fixed point that a body asks for
			if (tau::get(fm).find_top(is_definition_call<node>)) {
				defs.main = tau::geth(fm);
				TAU_TRY(fm, nso_rr_apply<node>(defs));
				if (!fm) return r.with_value(true);
			}
		}
	}
	auto closes = [](tref n) {
		return is_temporal_quantifier<node>(n)
			|| tau::get(n).is(tau::ba_constant)
			|| tau::get(n).is(tau::ref);
	};
	if (tref read = tau::get(fm).find_top_until(reads_time, closes)) {
		// A refused formula never reaches the warnings of prepare_decision.
		warn_next_operator_names<node>(spec, r);
		// The value of a recurrence over finite traces also reads which steps
		// exist: the message names a read of the text.
		if (tref written = tau::get(fm).find_top_until([&](tref n) {
			return reads_time(n) && !(is_io_var<node>(n)
				&& is_engine_hidden_stream_name(get_var_name<node>(n))); }, closes))
					read = written;
		return r.with_error(code::invalid_argument,
			"Specification is too open. Time t occurs outside a temporal "
			"operator. Write G (...) around the formula or use an absolute "
			"step" + loose_temporal_operator_note(),
			{{label::value, truncate_for_message(TAU_TO_STR(read))}});
	}
	return r.with_value(true);
}

// The normal form `run` builds its program from, of @p spec (run_input_of),
// read as `run` reads it (get_interpreter(tau_spec&)): a tau_spec of it,
// its definitions applied, normalized; a failure is the error `run` gives.
// Null when its main formula, as written, calls no definition and names no
// variable that can be free (a stream or an uninterpreted constant cannot):
// normalization leaves none free then either, so most specifications are not
// normalized for the free-variable check.
template <NodeType node>
result<tref> run_normal_form_if_open(tref spec) {
	using tau = tree<node>;
	result<tref> r;
	tau_spec<node> run_spec;
	if (!run_spec.add(spec)) return r.with_error(code::internal_error,
		"the specification could not be read as `run` reads it");
	const tref main = run_spec.main();
	if (main && !tau::get(main).find_top(is<node, tau::ref>)
		&& std::ranges::none_of(get_free_vars<node>(main), [](tref v) {
			return !is_child<node>(v, tau::io_var)
				&& !is_child<node>(v, tau::uconst_name);
		})) return r.with_value(nullptr);
	TAU_TRY(auto nso_rr, run_spec.get_nso_rr());
	TAU_TRY(tref normalized, run_normal_form<node>(nso_rr));
	return r.with_value(normalized);
}

// The interpreter of the definitions and main formula @p nso_rr, its
// streams remapped by @p options into @p ctx once every check passed.
// @p written, when given, is the specification as written: an output it
// names keeps a stream though normalization dropped its constraint.
template <NodeType node>
result<interpreter<node>> interpreter_of(const rr<node>& nso_rr,
	io_context<node>& ctx, const interpreter_options& options,
	tref written = nullptr)
{
	result<interpreter<node>> r;
	TAU_TRY(auto program, run_program<node>::prepare(nso_rr));
	// Commit the remaps only after the interpreter opens its streams.
	io_context<node> candidate = ctx;
	candidate.input_remaps = options.input_remaps;
	candidate.output_remaps = options.output_remaps;
	TAU_TRY_OR(r, program.open(candidate, written), code::solver_error,
		"the specification could not be compiled");
	r.value().registered_definitions =
		definitions<node>::instance().get_sym_defs();
	ctx.input_remaps = std::move(candidate.input_remaps);
	ctx.output_remaps = std::move(candidate.output_remaps);
	DBG(assert(r.is_well_formed());)
	return r;
}

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(tref spec) {
	return with_budget<node>([&] {
		interpreter_options options;
		return get_interpreter(spec, options);
	});
}

template <NodeType node>
result<interpreter<node>> interpreter_from_formula(tref spec,
	const interpreter_options& options, bool started)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<interpreter<node>> r;
		// Assign the remaps into the global io_context only after every
		// validation step succeeds, so a failed call leaves it unchanged.
		auto& ctx = *definitions<node>::instance().get_io_context();
		// Print the chosen constants in their order before folding.
		constant_choice_text_scope<node> choice_text(spec);
		// Before the hooks rewrite the time constraints the user wrote.
		warn_dead_time_constraints<node>(spec, r);
		TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(spec));
		warn_next_operator_names<node>(spec, r);
		// the parse warned about a formula with a future operator
		// (warn_implicit_always_of_input)
		if (!tau::get(spec).find_top(is_future_temporal_quantifier<node>))
			warn_implicit_always<node>(spec, r);
		TAU_TRY([[maybe_unused]] bool closed,
			open_specification_refusal<node>(spec));
		const tref written = spec;
		TAU_TRY(spec, run_tree<node>(spec, started));
		TAU_TRY(auto nso_rr, api<node>::get_nso_rr(spec));
		TAU_TRY_OR(r, interpreter_of<node>(nso_rr, ctx, options, written),
			code::solver_error,
			"the specification could not be compiled");
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(tref spec,
	interpreter_options& options)
{
	return interpreter_from_formula<node>(spec, options, false);
}

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(
	tau_spec<node>& spec)
{
	return with_budget<node>([&] {
		interpreter_options options;
		return get_interpreter(spec, options);
	});
}

template <NodeType node>
result<interpreter<node>> interpreter_from_spec(tau_spec<node>& caller_spec,
	const interpreter_options& options, bool started)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<interpreter<node>> r;
		// The caller keeps its own build mode.
		tau_spec<node> spec = caller_spec;
		// the warning is given here, about the specification as written
		spec.no_implicit_always_warning();
		// See the tref overload above: remaps are assigned into the global
		// io_context only once every validation step has succeeded.
		auto& ctx = *definitions<node>::instance().get_io_context();
		tref written;
		if (spec.main()) {
			spec.keep_as_written();
			TAU_TRY(written, spec.get());
			TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(written));
		} else {
			TAU_TRY(written, read_run_spec<node>(spec));
		}
		warn_dead_time_constraints<node>(written, r);
		warn_next_operator_names<node>(written, r);
		warn_implicit_always<node>(written, r);
		TAU_TRY([[maybe_unused]] bool closed,
			open_specification_refusal<node>(written));
		// Keep the written order unless the REPL already supplied it.
		constant_choice_text_scope<node> choice_text(written);
		TAU_TRY([[maybe_unused]] bool named,
			reserved_stream_refusal<node>(written));
		// A parsed main starts in the parser. A main supplied by add()
		// starts here unless its command has already started it.
		TAU_TRY(tref built, run_tree<node>(written, started || !spec.main()));
		TAU_TRY(auto nso_rr, get_nso_rr<node>(ctx, built));
		// The outputs as written: the hooks fold a constraint true for
		// every value, and its stream with it. Those of the main formula
		// alone: a definition need not be called.
		using tt = typename tau::traverser;
		tref written_main = written;
		if (written && tau::get(written).is(tau::spec))
			written_main = tt(written) | tau::main | tt::ref;
		TAU_TRY_OR(r, interpreter_of<node>(nso_rr, ctx, options,
			written_main),
			code::solver_error,
			"the specification could not be compiled");
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(
	tau_spec<node>& spec, interpreter_options& options)
{
	return interpreter_from_spec<node>(spec, options, false);
}

// private helper methods
// ------------------------------------------------------------

/** @internal @copydoc api::run_accepts @endinternal */
template <NodeType node>
result<bool> api<node>::run_accepts(tref input, bool normal_form) {
	result<bool> r;
	// a term of type tau or a set of programs, which `run` reads itself,
	// is taken
	const tref spec = run_input_of<node>(input);
	if (!spec) return r.with_value(true);
	// The input in full, as `run` reads a spec file: its main formula and
	// every definition given with it, called or not. Every stream is the
	// user's: what Tau compiles or prepares (a program set's hidden
	// streams) is decided unchecked, and never comes here.
	TAU_TRY([[maybe_unused]] bool named,
		reserved_stream_refusal<node>(spec));
	TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(spec));
	TAU_TRY([[maybe_unused]] bool starts, before_start_refusal<node>(spec));
	if (!normal_form) {
		TAU_TRY([[maybe_unused]] bool closed,
			open_specification_refusal<node>(spec, true));
		return r.with_value(true);
	}
	// The normal form `run` builds its program from. A failure on the way
	// is `run`'s refusal too, with its error.
	TAU_TRY([[maybe_unused]] tref normalized, run_normal_form_if_open<node>(spec));
	return r.with_value(true);
}

/** @internal @copydoc api::get_nso_rr @endinternal */
template <NodeType node>
result<rr<node>> api<node>::get_nso_rr(tref expr) {
	return with_budget<node>([&] {
		result<rr<node>> r;
		if (!expr) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		rr<node> nso_rr;
		// By reference: every use only reads the io_context.
		auto& ctx = *definitions<node>::instance().get_io_context();
		// A spec root is always unwrapped, whether or not it holds a ref: a
		// spec handed whole to the normalizer as its main formula is negated
		// as if it were a wff by the syntactic simplifier. A parsed spec
		// comes as `start`, which holds the spec.
		if (tau::get(expr).is(tau::start)
			&& tau::get(expr).child_is(tau::spec))
				expr = tau::get(expr).first();
		if (tau::get(expr).is(tau::spec)) {
			TAU_TRY(nso_rr, tau_lang::get_nso_rr<node>(ctx, expr));
		} else {
			nso_rr.main = tau::geth(resolve_io_vars<node>(ctx, expr));
			if (!nso_rr.main) {
				return r.with_assert_check_error(code::internal_error,
					"Failed to resolve I/O variables");
			}
		}
		return r.with_assert_check_value(std::move(nso_rr));
	});
}

// Type inference pipeline: infer BA types → canonize quantifier IDs
// → unnest G-in-G ambiguity → check semantics → update global scope (only
// for an accepted expression).
template <NodeType node>
result<tref> api<node>::infer(tref expr, bool use_defaults,
	std::optional<size_t> default_type)
{
	return with_budget<node>([&] {
		result<tref> r;
		if (!expr) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		LOG_TRACE << "infer/expr: " << LOG_FM(expr);

		auto& defs = definitions<node>::instance();
		auto infer_result = [&] {
			const text_around_scope text(expr);
			return infer_ba_types<node>(expr,
				defs.get_global_scope(),
				defs.get_definition_heads(),
				{ .use_defaults = use_defaults,
					.default_type = default_type,
					.diagnostics = &r.report(),
					.comparisons_wait = true });
		}();
		tref inferred = canonize_quantifier_ids<node>(infer_result.first);
		if (!inferred) {
			LOG_DEBUG << "Type inference produced no formula for: "
				<< LOG_FM(expr);
			// A user type error (conflicting or unusable types), as
			// add_definition and the parser report it, not a broken
			// engine invariant.
			return r.with_assert_check_error(code::type_error, "Type inference failed");
		}

		// Rewrite G(A && G(B)) → G(A) && G(B) before the semantic error check.
		// This arises because the CFG parser is ambiguous: G(X) && G(Y) can
		// be parsed as either G(X) && G(Y) (correct) or G(X && G(Y)) (nested).
		// G(A && G(B)) = G(A) && G(B) semantically, so this rewrite is safe.
		// Only applies when full-LTL operators (F/U/R/W) are absent; with LTL
		// operators the nesting check is already bypassed.
		const tref fragment = tau::get(inferred).is(tau::wff)
			&& open_time_fragment<node>(inferred) ? inferred : nullptr;
		inferred = unnest_nested_always<node>(inferred);
		// no implicit always; a fragment is checked as the parse checks
		// it, and given back as written (below)
		if (fragment) inferred = scope_bare_clauses<node>(inferred);
		TAU_TRY(inferred, shift_forward_references<node>(inferred));

		if constexpr (pack_has_tau_ba_v<node>) {
			TAU_TRY(inferred, expand_enclosing_definitions<node>(
				inferred, defs.get_io_context()));
		}
		//Check for semantic errors in expression
		TAU_TRY(auto sem_error, has_semantic_error<node>(inferred));
		if (sem_error) {
			LOG_DEBUG << "Semantic error found in the inferred formula: "
				<< LOG_FM(inferred);
			return r.with_assert_check_error(code::invalid_argument, "Expression has semantic error");
		}
		// The stream types reach the process-wide context and scope only
		// now: they feed the inference of every later spec, so an
		// expression refused above must leave them as they were.
		TAU_TRY_VOID(defs.get_io_context()->update_types(infer_result.second));
		defs.set_global_scope(std::move(infer_result.second));
		if (fragment) inferred = fragment;
		LOG_TRACE << "infer/inferred: " << LOG_FM(inferred);
		return r.with_assert_check_value(inferred);
	});
}

template <NodeType node>
result<tref> api<node>::simplify(tref expr, bool use_defaults) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!expr) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		LOG_TRACE << "simplify/expr: " << LOG_FM(expr);
		TAU_TRY(auto inferred, infer(expr, use_defaults));
		tref e = reget_canonized<node>(inferred);
		if (!e) r.error(code::internal_error, "Simplification failed");
		else {
			LOG_TRACE << "simplify/e: " << LOG_FM(e);
			r = e;
		}
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::simplify_as_written(tref expr) {
	return with_budget<node>([&] {
		// Inference only: no construction hook folds a literal.
		use_hooks_guard<node> hooks_off(false);
		return infer(expr);
	});
}

template <NodeType node>
result<tref> api<node>::prepare_decision(tref expr) {
	return with_budget<node>([&] {
		result<tref> r;
		const tref joined = join_registered_definitions<node>(expr);
		TAU_TRY(tref inferred, simplify_as_written(joined));
		warn_dead_time_constraints<node>(inferred, r);
		warn_next_operator_names<node>(inferred, r);
		// the parse warned about a formula with a future operator
		// (warn_implicit_always_of_input)
		if (!tau::get(inferred).find_top(is_future_temporal_quantifier<node>))
			warn_implicit_always<node>(inferred, r);
		tref e = reget_canonized<node>(inferred);
		if (!e) r.error(code::internal_error, "Simplification failed");
		else {
			tref checked = e;
			// a formula or a term comes back as such, its calls applied;
			// the operators between algebras leave with them
			// (expand_calls), and their applications are no calls that
			// a definition is missing for
			if (!tau::get(expr).is(tau::spec) && (joined != expr
				|| (tau::get(checked).is(tau::wff)
					&& second_order::has_operator<node>(checked))))
			{
				TAU_TRY(checked, apply_defs(subtree_set<node>{}, checked));
			}
			// Every definition a formula or a term calls is applied now,
			// so a call that none of them applies to has none: each
			// caller decides it, and refuses it first. A spec root still
			// holds its own definitions, which the caller applies.
			if (const auto& c = tau::get(checked); !c.is(tau::spec)
				&& !(c.is(tau::start) && c.child_is(tau::spec))
				&& c.find_top(is<node, tau::ref>))
			{
				// the registered definitions it calls, as joined
				rewriter::rules rules;
				if (joined != expr && !tau::get(expr).is(tau::spec)) {
					TAU_TRY(auto with_defs, get_nso_rr(e));
					rules = with_defs.rec_relations;
				}
				TAU_TRY(checked, refuse_unresolved_calls<node>(checked,
					rules));
			}
			r = checked;
		}
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__API_TMPL_H__
