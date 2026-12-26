// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__API_TMPL_H__
#define __IDNI__TAU__API_TMPL_H__

#include <algorithm>
#include <cctype>
#include <functional>
#include <limits>
#include <set>

#include "api.h"
#include "typed_line_note.h"
#include "backends/bdds/bdd_handle.h"
#include "engine_streams.h"
#include "ltl_self_check.h"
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

// Extracts the spec update carried by the step's outputs: the
// specification of the tau value assigned to the `u` output stream at the
// just-finished time point (interpreter::update_specification: a union or
// a complement compiled into one, with hidden streams). nullptr when the
// context types `u` as anything but tau or the assignment is absent or 0
// (is_update_value_zero: no update requested); the error of a value that
// does not compile.
template <NodeType node>
result<tref> get_update(interpreter<node>& i, const assignment<node>& output) {
	result<tref> r;
	auto update_stream = build_out_var_at_n<node>(
		"u", i.time_point - 1, get_ba_type_id<node>(tau_type<node>()));
	// Update only if u is of type tau
	if (size_t t = i.ctx.type_of(update_stream);
		t != 0 && t == get_ba_type_id<node>(tau_type<node>()))
	{
		auto it = output.find(update_stream);
		if (it != output.end() && it->second
			&& !tree<node>::get(it->second).equals_0()
			&& !tree<node>::get(it->second).equals_F())
			return work_on_update(i, limits_state::clock::now(),
				[&]() -> result<tref> {
				if (is_update_value_zero<node>(it->second))
					return result<tref>{}.with_value(nullptr);
				return i.update_specification(it->second);
			});
	}
	return r.with_value(nullptr);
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
	// The general grammar and its guards are configured: parse_tau_text
	// turns them off for a text that cannot need them (parser/tau.tgf)
	std::set<std::string> guards{ charvar ? "charvar" : "var",
		"has_call", "has_index", "nosep", "loosedot", "general" };
	tau_guards::configure(guards);
	pack_set_charvar<node>(charvar);
	pretty_printer_charvar = charvar;
}

template <NodeType node>
void api<node>::set_preprocessing(bool enabled) {
	option_change_guard<node> guard;
	preprocessing = enabled;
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

// The two block budgets keep SIZE_MAX as their internal "unlimited" sentinel
// (their loops decrement them); the option surface says 0 = unlimited, so the
// setters translate.
template <NodeType node>
void api<node>::set_block_max_splits(size_t n) {
	option_change_guard<node> guard;
	block_boole_max_splits = n ? n : std::numeric_limits<size_t>::max();
}

template <NodeType node>
void api<node>::set_block_max_rounds(size_t n) {
	option_change_guard<node> guard;
	block_max_rounds = n ? n : std::numeric_limits<size_t>::max();
}

template <NodeType node>
void api<node>::set_cqe_max_clauses(size_t n) {
	option_change_guard<node> guard;
	cqe_max_clauses = n ? n : std::numeric_limits<size_t>::max();
}

template <NodeType node>
void api<node>::set_lgrs_max_vars(size_t n) {
	option_change_guard<node> guard;
	lgrs_max_vars = n ? n : std::numeric_limits<size_t>::max();
}

template <NodeType node>
void api<node>::set_max_blast_reentry_depth(size_t n) {
	option_change_guard<node> guard;
	max_blast_reentry_depth = n;
}

template <NodeType node>
void api<node>::set_block_squeeze_cap(size_t n) {
	option_change_guard<node> guard;
	block_squeeze_cap = n;
}

template <NodeType node>
void api<node>::set_max_def_passes(size_t n) {
	option_change_guard<node> guard;
	max_def_passes = n;
}

template <NodeType node>
void api<node>::set_max_enum_steps(size_t n) {
	option_change_guard<node> guard;
	max_enum_steps = n;
}

template <NodeType node>
void api<node>::set_max_probe_steps(size_t n) {
	option_change_guard<node> guard;
	max_probe_steps = n;
}

template <NodeType node>
void api<node>::set_max_rewrite_rounds(size_t n) {
	option_change_guard<node> guard;
	max_rewrite_rounds = n;
}

template <NodeType node>
void api<node>::set_gc_min_size(size_t n) {
	interpreter<node>::gc_min_size = n;
}

template <NodeType node>
void api<node>::set_gc_growth_factor(double f) {
	interpreter<node>::gc_growth_factor = f;
}

template <NodeType node>
void api<node>::set_time_limit(size_t seconds) {
	time_limit_param = std::min(seconds, time_limit_max);
}

template <NodeType node>
void api<node>::set_update_time_limit(size_t seconds) {
	update_time_limit_param = std::min(seconds, time_limit_max);
}

template <NodeType node>
void api<node>::set_memory_limit(size_t megabytes) {
	memory_limit_param = std::min(megabytes, memory_limit_max);
}

template <NodeType node>
size_t api<node>::tref_count() {
	return tau_lang::tref_count<node>();
}

template <NodeType node>
void api<node>::set_spec_size_warn(size_t n) {
	interpreter<node>::spec_size_warn_threshold = n;
}

template <NodeType node>
void api<node>::set_revision_history_steps(size_t n) {
	// what a run keeps; no normalization or decision reads it
	interpreter<node>::revision_history_steps = n;
}

template <NodeType node>
void api<node>::set_max_consistency_subsets(size_t n) {
	option_change_guard<node> guard;
	max_consistency_subsets_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_cache_bound(size_t n) {
	cache_bound = n;
}

template <NodeType node>
void api<node>::set_max_cover_products(size_t n) {
	option_change_guard<node> guard;
	max_cover_products_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_algorithm(const std::string& alg) {
	option_change_guard<node> guard;
	ltl_algorithm_param = alg;
	warn_ltl_alg_retired();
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
void api<node>::set_ltl_max_refinement_rounds(size_t n) {
	option_change_guard<node> guard;
	ltl_max_refinement_rounds_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_self_check_steps(size_t n) {
	option_change_guard<node> guard;
	ltl_self_check_steps_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_strategy_max_states(size_t n) {
	option_change_guard<node> guard;
	ltl_strategy_max_states_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_fixed_step_split_max_bits(size_t n) {
	option_change_guard<node> guard;
	ltl_fixed_step_split_max_bits_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_max_game_aps(size_t n) {
	option_change_guard<node> guard;
	ltl_max_game_aps_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_window_max_paths(size_t n) {
	option_change_guard<node> guard;
	ltl_window_max_paths_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_max_observations(size_t n) {
	option_change_guard<node> guard;
	ltl_max_observations_param = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_mealy_max_states(size_t n) {
	option_change_guard<node> guard;
	data_game_mealy_max_states = api_count_param(n);
}

template <NodeType node>
void api<node>::set_ltl_mealy_max_edges(size_t n) {
	option_change_guard<node> guard;
	data_game_mealy_max_edges = api_count_param(n);
}

template <NodeType node>
void api<node>::set_compile_max_table_edges(size_t n) {
	compile_max_table_edges = n;
}

template <NodeType node>
void api<node>::set_compile_build_timeout(size_t seconds) {
	compile_build_timeout = seconds;
}

template <NodeType node>
void api<node>::set_normalize_timeout(size_t seconds) {
	option_change_guard<node> guard;
	anti_prenexing::time_limit_sec = seconds;
}

template <NodeType node>
void api<node>::set_bf_dependence_max_nodes(size_t n) {
	option_change_guard<node> guard;
	bf_dependence_max_nodes = n;
}

template <NodeType node>
void api<node>::set_log_max_nodes(size_t n) {
	log_max_nodes = n;
}

template <NodeType node>
void api<node>::set_pwr_semantic_fallback(bool on) {
	option_change_guard<node> guard;
	pwr_semantic_fallback = on;
	if (on) warn_pwr_semantic_deprecated();
}

template <NodeType node>
void api<node>::set_ltl_compositional(bool on) {
	option_change_guard<node> guard;
	ltl_compositional_param = on;
}

template <NodeType node>
void api<node>::set_ltl_minimize_strategy(bool on) {
	option_change_guard<node> guard;
	ltl_minimize_strategy_param = on;
}

template <NodeType node>
void api<node>::set_ltl_verify_strategy(bool on) {
	option_change_guard<node> guard;
	ltl_verify_strategy_param = on;
}

template <NodeType node>
void api<node>::set_step_definitional_propagation(bool on) {
	option_change_guard<node> guard;
	interpreter<node>::definitional_propagation = on;
}

template <NodeType node>
void api<node>::set_revision_by_rule(bool on) {
	// what a revision makes; no normalization or decision reads it
	interpreter<node>::revision_by_rule = on;
}

template <NodeType node>
void api<node>::set_indenting(bool indenting) {
	pretty_printer_indenting = indenting;
}

template <NodeType node>
void api<node>::set_ba_component_factoring(bool state) {
	option_change_guard<node> guard;
	pack_set_ba_component_factoring<node>(state);
}

template <NodeType node>
void api<node>::set_ba_decision_pins(size_t n) {
	pack_set_ba_decision_pins<node>(n);
}

namespace api_detail {

// The budgets whose loops decrement them keep SIZE_MAX as "unlimited"; the
// option surface reads it as 0.
inline size_t cap_or_zero(size_t n) {
	return n == std::numeric_limits<size_t>::max() ? 0 : n;
}

} // namespace api_detail

template <NodeType node>
size_t api<node>::get_block_max_splits() {
	return api_detail::cap_or_zero(block_boole_max_splits);
}

template <NodeType node>
size_t api<node>::get_block_max_rounds() {
	return api_detail::cap_or_zero(block_max_rounds);
}

template <NodeType node>
size_t api<node>::get_cqe_max_clauses() {
	return api_detail::cap_or_zero(cqe_max_clauses);
}

template <NodeType node>
size_t api<node>::get_lgrs_max_vars() {
	return api_detail::cap_or_zero(lgrs_max_vars);
}

template <NodeType node>
size_t api<node>::get_max_blast_reentry_depth() {
	return max_blast_reentry_depth;
}

template <NodeType node>
size_t api<node>::get_block_squeeze_cap() { return block_squeeze_cap; }

template <NodeType node>
size_t api<node>::get_max_def_passes() { return max_def_passes; }

template <NodeType node>
size_t api<node>::get_max_enum_steps() { return max_enum_steps; }

template <NodeType node>
size_t api<node>::get_max_probe_steps() { return max_probe_steps; }

template <NodeType node>
size_t api<node>::get_max_rewrite_rounds() { return max_rewrite_rounds; }

template <NodeType node>
size_t api<node>::get_gc_min_size() {
	return interpreter<node>::gc_min_size;
}

template <NodeType node>
double api<node>::get_gc_growth_factor() {
	return interpreter<node>::gc_growth_factor;
}

template <NodeType node>
size_t api<node>::get_time_limit() { return time_limit_param; }

template <NodeType node>
size_t api<node>::get_update_time_limit() { return update_time_limit_param; }

template <NodeType node>
size_t api<node>::get_memory_limit() { return memory_limit_param; }

template <NodeType node>
size_t api<node>::get_spec_size_warn() {
	return interpreter<node>::spec_size_warn_threshold;
}

template <NodeType node>
size_t api<node>::get_revision_history_steps() {
	return interpreter<node>::revision_history_steps;
}

template <NodeType node>
size_t api<node>::get_max_consistency_subsets() {
	return max_consistency_subsets_param;
}

template <NodeType node>
size_t api<node>::get_cache_bound() { return cache_bound; }

template <NodeType node>
size_t api<node>::get_max_cover_products() { return max_cover_products_param; }

template <NodeType node>
std::string api<node>::get_ltl_algorithm() {
	const std::string a = ltl_algorithm_choice();
	return a.empty() ? "auto" : a;
}

template <NodeType node>
std::string api<node>::get_ltl_propositions() {
	return ltl_propositions_param;
}

template <NodeType node>
size_t api<node>::get_ltl_max_refinement_rounds() {
	return ltl_max_refinement_rounds_param;
}

template <NodeType node>
size_t api<node>::get_ltl_self_check_steps() {
	return ltl_self_check_steps();
}

template <NodeType node>
size_t api<node>::get_ltl_strategy_max_states() {
	return ltl_strategy_max_states();
}

template <NodeType node>
size_t api<node>::get_ltl_fixed_step_split_max_bits() {
	return ltl_fixed_step_split_max_bits();
}

template <NodeType node>
size_t api<node>::get_ltl_max_game_aps() {
	return (size_t) ltl_max_game_aps();
}

template <NodeType node>
void api<node>::set_program_set_max_disjuncts(size_t n) {
	option_change_guard<node> guard;
	program_set_max_disjuncts_param = api_count_param(n);
}

template <NodeType node>
size_t api<node>::get_program_set_max_disjuncts() {
	return program_set_max_disjuncts_param;
}

template <NodeType node>
size_t api<node>::get_ltl_window_max_paths() {
	return ltl_window_max_paths_param;
}

template <NodeType node>
size_t api<node>::get_ltl_max_observations() {
	return ltl_max_observations_param;
}

template <NodeType node>
size_t api<node>::get_ltl_mealy_max_states() {
	return data_game_mealy_max_states;
}

template <NodeType node>
size_t api<node>::get_ltl_mealy_max_edges() {
	return data_game_mealy_max_edges;
}

template <NodeType node>
size_t api<node>::get_compile_max_table_edges() {
	return compile_max_table_edges;
}

template <NodeType node>
size_t api<node>::get_compile_build_timeout() {
	return compile_build_timeout;
}

template <NodeType node>
size_t api<node>::get_normalize_timeout() {
	return anti_prenexing::time_limit_sec;
}

template <NodeType node>
size_t api<node>::get_bf_dependence_max_nodes() {
	return bf_dependence_max_nodes;
}

template <NodeType node>
size_t api<node>::get_log_max_nodes() {
	return log_max_nodes;
}

template <NodeType node>
size_t api<node>::get_ba_decision_pins() {
	return pack_ba_decision_pins<node>();
}

template <NodeType node>
std::span<const typename api<node>::count_limit> api<node>::count_limits() {
	using a = api<node>;
	static const count_limit limits[] = {
		{ "block_max_splits", &a::set_block_max_splits,
			&a::get_block_max_splits },
		{ "block_max_rounds", &a::set_block_max_rounds,
			&a::get_block_max_rounds },
		{ "cqe_max_clauses", &a::set_cqe_max_clauses,
			&a::get_cqe_max_clauses },
		{ "lgrs_max_vars", &a::set_lgrs_max_vars, &a::get_lgrs_max_vars },
		{ "max_blast_reentry_depth", &a::set_max_blast_reentry_depth,
			&a::get_max_blast_reentry_depth },
		{ "block_squeeze_cap", &a::set_block_squeeze_cap,
			&a::get_block_squeeze_cap },
		{ "max_def_passes", &a::set_max_def_passes, &a::get_max_def_passes },
		{ "max_enum_steps", &a::set_max_enum_steps, &a::get_max_enum_steps },
		{ "max_probe_steps", &a::set_max_probe_steps,
			&a::get_max_probe_steps },
		{ "max_rewrite_rounds", &a::set_max_rewrite_rounds,
			&a::get_max_rewrite_rounds },
		{ "gc_min_size", &a::set_gc_min_size, &a::get_gc_min_size },
		{ "time_limit", &a::set_time_limit, &a::get_time_limit },
		{ "update_time_limit", &a::set_update_time_limit,
			&a::get_update_time_limit },
		{ "memory_limit", &a::set_memory_limit, &a::get_memory_limit },
		{ "spec_size_warn", &a::set_spec_size_warn, &a::get_spec_size_warn },
		{ "revision_history_steps", &a::set_revision_history_steps,
			&a::get_revision_history_steps },
		{ "max_consistency_subsets", &a::set_max_consistency_subsets,
			&a::get_max_consistency_subsets },
		{ "cache_bound", &a::set_cache_bound, &a::get_cache_bound },
		{ "max_cover_products", &a::set_max_cover_products,
			&a::get_max_cover_products },
		{ "ltl_max_refinement_rounds", &a::set_ltl_max_refinement_rounds,
			&a::get_ltl_max_refinement_rounds },
		{ "ltl_self_check_steps", &a::set_ltl_self_check_steps,
			&a::get_ltl_self_check_steps },
		{ "ltl_strategy_max_states", &a::set_ltl_strategy_max_states,
			&a::get_ltl_strategy_max_states },
		{ "ltl_fixed_step_split_max_bits",
			&a::set_ltl_fixed_step_split_max_bits,
			&a::get_ltl_fixed_step_split_max_bits },
		{ "ltl_max_game_aps", &a::set_ltl_max_game_aps,
			&a::get_ltl_max_game_aps },
		{ "ltl_window_max_paths", &a::set_ltl_window_max_paths,
			&a::get_ltl_window_max_paths },
		{ "program_set_max_disjuncts", &a::set_program_set_max_disjuncts,
			&a::get_program_set_max_disjuncts },
		{ "ltl_max_observations", &a::set_ltl_max_observations,
			&a::get_ltl_max_observations },
		{ "ltl_mealy_max_states", &a::set_ltl_mealy_max_states,
			&a::get_ltl_mealy_max_states },
		{ "ltl_mealy_max_edges", &a::set_ltl_mealy_max_edges,
			&a::get_ltl_mealy_max_edges },
		{ "compile_max_table_edges", &a::set_compile_max_table_edges,
			&a::get_compile_max_table_edges },
		{ "compile_build_timeout", &a::set_compile_build_timeout,
			&a::get_compile_build_timeout },
		{ "normalize_timeout", &a::set_normalize_timeout,
			&a::get_normalize_timeout },
		{ "bf_dependence_max_nodes", &a::set_bf_dependence_max_nodes,
			&a::get_bf_dependence_max_nodes },
		{ "log_max_nodes", &a::set_log_max_nodes, &a::get_log_max_nodes },
		{ "ba_decision_pins", &a::set_ba_decision_pins,
			&a::get_ba_decision_pins },
	};
	return limits;
}

template <NodeType node>
void api<node>::set_highlighting(bool highlighting) {
	pretty_printer_highlighting = highlighting;
}

// pretty_printer_highlighting above is the tree printer; this is the terminal
// colour used by diagnostics rendering (idni::TC, term_colors.h).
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
void api<node>::set_print_types(bool state) {
	pretty_printer_all_types = state;
}

template <NodeType node>
bool api<node>::get_charvar() {
	return pretty_printer_charvar;
}

template <NodeType node>
bool api<node>::get_preprocessing() {
	return preprocessing;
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
bool api<node>::get_ltl_compositional() {
	return ltl_compositional_param;
}

template <NodeType node>
bool api<node>::get_ltl_minimize_strategy() {
	return ltl_minimize_strategy_param;
}

template <NodeType node>
bool api<node>::get_ltl_verify_strategy() {
	return ltl_verify_strategy_param;
}

template <NodeType node>
bool api<node>::get_step_definitional_propagation() {
	return interpreter<node>::definitional_propagation;
}

template <NodeType node>
bool api<node>::get_revision_by_rule() {
	return interpreter<node>::revision_by_rule;
}

template <NodeType node>
bool api<node>::get_indenting() {
	return pretty_printer_indenting;
}

template <NodeType node>
bool api<node>::get_ba_component_factoring() {
	return pack_ba_component_factoring<node>();
}

template <NodeType node>
bool api<node>::get_highlighting() {
	return pretty_printer_highlighting;
}

template <NodeType node>
bool api<node>::get_print_types() {
	return pretty_printer_all_types;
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
struct definition_heads_scope {
	explicit definition_heads_scope(const std::vector<htref>* heads)
		: saved(api_parse_definition_heads<node>())
	{
		api_parse_definition_heads<node>() = heads;
	}
	~definition_heads_scope() { api_parse_definition_heads<node>() = saved; }
	definition_heads_scope(const definition_heads_scope&) = delete;
	definition_heads_scope& operator=(const definition_heads_scope&) = delete;
private:
	const std::vector<htref>* saved;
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

// @p input parsed as a formula. With @p check_time, a time t read outside
// every temporal operator is refused as too open (check_spec_time) as the
// formula is written, before the parse writes `always` around a bare
// conjunct beside a future temporal operator. Without @p start_at_zero, as
// for a revision an update applies, the checked formula does not start
// every statement at step 0 (get_options::start_at_zero). With
// @p asks_functions, @p input is an argument of solve. With
// @p as_specification the text may have several statements, read as their
// conjunction, and definitions of its own. The streams have the types that
// @p types gives them, where it has one, and the types found are added to it.
template <NodeType node>
result<tref> read_formula_input(const std::string& input, bool simplified,
	bool keep_free_time, bool check_time = false, bool start_at_zero = true,
	bool asks_functions = false, bool as_specification = false,
	subtree_map<node, size_t>* types = nullptr)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		auto opts = get_options<node>(as_specification
			? tau::spec : tau::wff, simplified);
		opts.global_scope = types;
		opts.keep_free_time = keep_free_time;
		if (check_time) opts.check_spec_time = check_spec_time<node>;
		opts.start_at_zero = start_at_zero;
		opts.asks_functions = asks_functions;
		if (asks_functions)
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
		// An io_var's input/output bit is set while parsing a *spec*, so parsing
		// a bare wff leaves every io_var classified as neither -- and consumers
		// that need the distinction (transform_io_var,
		// existentially_quantify_output_streams, the LTL/PWR pipelines) then
		// reject it or, worse, silently treat inputs as outputs. Resolve here so
		// the same text yields the same classification whether it arrives as a
		// formula or inside a spec; this mirrors what get_nso_rr already does for
		// a bare wff/bf.
		return r.with_assert_check_value(resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), fm));
	});
}

template <NodeType node>
result<tref> api<node>::get_formula(const std::string& input, bool simplified) {
	return read_formula_input<node>(input, simplified, true);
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
		if (!spec.parse(src)) {
			for (const auto& error : spec.errors())
				r.error(code::parse_error, error);
			if (!r.has_error()) r.error(code::parse_error, messages::failed_to_parse_spec);
			add_parse_hint<node>(r, src, spec.failed_at());
			DBG(assert(r.is_well_formed());)
			return r;
		}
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
			defs.get_sym_defs(), typed.first(), typed.second(), true));
		(void)valid;
		// AP1-6: 1-based, so the first definition is not 0.
		return r.with_assert_check_value(defs.add(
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

template <NodeType node>
result<tref> read_formula_or_term(const std::string& expr, bool simplified,
	bool check_time, bool keep_free_time = false,
	typename tree<node>::facts_place facts
		= tree<node>::facts_place::refused)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		auto opts = get_options<node>(tau::fm_or_term, simplified);
		opts.keep_free_time = keep_free_time;
		opts.operator_facts = facts;
		if (check_time) opts.check_spec_time = check_spec_time<node>;
		TAU_TRY(tref e, tau::get(expr, opts));
		if (!e) {
			return r.with_assert_check_error(code::parse_error, "Failed to parse formula or term");
		}
		e = tau::trim(e);
		// Classify io_vars like get_formula and get_term do, so the same
		// text yields the same tree through every entry.
		e = resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), e);
		if (!e) r.error(code::internal_error, "Failed to parse formula or term");
		else    r = e;
		DBG(assert(r.is_well_formed());)
		return r;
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

// The call or head @p ref (a ref node) named @p name.
template <NodeType node>
tref ref_named(tref ref, const std::string& name) {
	using tau = tree<node>;
	const auto& t = tau::get(ref);
	if (!t.is(tau::ref) || !t.has_child() || !t[0].is(tau::sym)) return ref;
	trefs children = t.get_children();
	children[0] = tau::get(tau::sym, name);
	return tau::get(t.value, children);
}

// Supply the types of the arguments at the parameter positions still
// open in a library definition. Inference gives each occurrence in the
// body its type in scope, including under a binder of the same name.
template <NodeType node>
result<tref> head_at_call(tref head, const std::vector<size_t>& types,
	const std::string& name)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	if (name.empty() && std::ranges::all_of(types, [](size_t t) { return !t; }))
		return r.with_value(head);
	const tref ref = unwrap_to_ref<node>(head);
	const tref args = tt(ref) | tau::ref_args | tt::ref;
	trefs params = tau::get(args).get_children();
	for (size_t i = 0; i < types.size(); ++i) {
		size_t type = types[i];
		if (!type) continue;
		const auto& a = tau::get(params[i]);
		if (!a.has_child() || !a[0].child_is(tau::variable)) continue;
		const tref var = a[0].first();
		const size_t declared = get_effective_ba_type<node>(var);
		if (declared && !is_untyped<node>(declared)) {
			if (!type_needs_param<node>(declared)) continue;
			auto unified = r.merge_take(unify<node>(declared, type));
			if (r.has_error()) return r;
			if (!unified) continue;
			type = *unified;
		}
		params[i] = tau::get(tau::ref_arg, tau::get(tau::bf,
			update_tref<node>(var, type)));
	}
	tref at = rewriter::replace<node>(ref, args, tau::get(tau::ref_args, params));
	if (!name.empty()) at = ref_named<node>(at, name);
	return r.with_value(rewriter::replace<node>(head, ref, at));
}

// A registered or supplied rule can still have open parameters. Give its
// head the argument types at each use. All the resulting rules and the
// main expression are one specification, so a free y in p(x) := x = y
// has one type across calls, also through another definition.
template <NodeType node>
result<tref> definitions_specialized(tref joined, tref expr,
	std::map<std::string, std::string>& copied_from)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	auto infer = [&](tref text) {
		const text_around_scope scope(text);
		const tref typed = infer_ba_types<node>(text, nullptr, nullptr,
			{ .use_defaults = false, .diagnostics = &r.report(),
				.comparisons_wait = true }).first;
		if (!typed && !r.has_error()) r.error(code::type_error,
			"type inference produced no tree");
		return typed;
	};
	trefs parts = tt(joined) | tau::definitions || tt::children || tt::refs;
	const auto local = own_definition_heads<node>(expr);
	const std::set<rr_sig> own(local.begin(), local.end());
	using variants = std::map<std::vector<size_t>, std::string>;
	struct family {
		std::vector<size_t> rules;
		std::vector<bool> open;
		variants names;
	};
	std::map<rr_sig, family> families;
	bool any_open = false;
	for (size_t i = 0; i < parts.size(); ++i) {
		const auto& d = tau::get(parts[i]);
		if (!d.is(tau::rec_relation)) continue;
		const tref ref = unwrap_to_ref<node>(d.first());
		if (!ref) continue;
		const auto sig = get_rr_sig<node>(ref);
		auto& f = families[sig];
		if (own.contains(sig)) continue;
		f.rules.push_back(i);
		const auto types = off_head_params<node>(ref);
		for (size_t j = 0; j < types.size(); ++j) if (!types[j]) {
			if (f.open.empty()) f.open.resize(types.size());
			f.open[j] = true;
			any_open = true;
		}
	}
	if (!any_open) {
		const tref typed = infer(joined);
		if (!typed) return r;
		return r.with_value(canonize_quantifier_ids<node>(typed));
	}

	// A recurrence and every call it makes must have their names before
	// expansion starts. Queue each typing once, including recursive uses.
	// The first keeps the written name. Both maps keep their entries in
	// place as the bodies bring in more calls.
	std::vector<std::pair<const family*, const variants::value_type*>> pending;
	auto name_call = [&](tref n) -> tref {
		if (!tau::get(n).is(tau::ref) || second_order::is_application<node>(n))
			return n;
		const auto it = find_called(families, get_rr_sig<node>(n));
		if (it == families.end() || it->second.open.empty()) return n;
		auto types = collect_immediate_ref_arg_types<node>(n);
		for (size_t j = 0; j < types.size(); ++j)
			if (!it->second.open[j]) types[j] = 0;
		const auto& sig = it->first;
		auto& f = families.at(sig);
		auto [at, fresh] = f.names.try_emplace(std::move(types));
		if (fresh) {
			if (f.names.size() > 1) {
				const std::string from = dict(sig.name);
				at->second = from + "#" + std::to_string(sig.offset_arity);
				for (size_t type : at->first)
					at->second += "_" + std::to_string(type);
				copied_from.emplace(at->second, from);
			}
			pending.emplace_back(&f, &*at);
		}
		return at->second.empty() ? n : ref_named<node>(n, at->second);
	};
	auto name_calls = [&](tref n) {
		return post_order<node>(n).apply_unique(name_call);
	};
	const tref main = name_calls(tt(joined) | tau::main | tt::first | tt::ref);
	for (tref& part : parts) {
		const auto& d = tau::get(part);
		if (!d.is(tau::rec_relation)) continue;
		const auto it = families.find(get_rr_sig<node>(d.first()));
		if (it != families.end() && !it->second.open.empty()) continue;
		if (d[1].find_top(is<node, tau::ref>))
			part = tau::get(tau::rec_relation, d.first(), name_calls(d.second()));
	}
	const trefs original = parts;
	for (size_t k = 0; k < pending.size(); ++k) {
		poll_limits();
		const auto [f, use] = pending[k];
		const auto& [types, name] = *use;
		for (size_t i : f->rules) {
			const auto& d = tau::get(original[i]);
			TAU_TRY(tref head, head_at_call<node>(d.first(), types, name));
			tref rule = tau::get(tau::rec_relation, head, d.second());
			// A parameter handed on to another call gets its type
			// here, before that call chooses its head.
			if (d[1].find_top(is<node, tau::ref>)) {
				if (head != d.first()) {
					rule = infer(rule);
					if (!rule) return r;
				}
				const auto& t = tau::get(rule);
				rule = tau::get(tau::rec_relation, t.first(), name_calls(t.second()));
			}
			if (name.empty()) parts[i] = rule;
			else parts.push_back(rule);
		}
	}
	const tref text = tau::get(tau::spec, tau::get(tau::definitions, parts),
		tau::get(tau::main, main));
	const tref typed = infer(text);
	if (!typed) return r;
	return r.with_value(canonize_quantifier_ids<node>(typed));
}

// @p fm with each call of a copy definitions_specialized made (a call an
// application left, as one whose definition does not expand it) named as
// the definition it was copied from, as it was called.
template <NodeType node>
tref copies_renamed_back(tref fm,
	const std::map<std::string, std::string>& copied_from)
{
	using tau = tree<node>;
	if (!fm || copied_from.empty()
		|| !tau::get(fm).find_top(is<node, tau::ref>)) return fm;
	use_hooks_guard<node> hooks_off(false);
	auto rename = [&](tref n) {
		if (!tau::get(n).is(tau::ref)) return n;
		auto it = copied_from.find(
			dict(get_rr_sig<node>(n).name));
		return it == copied_from.end()
			? n : ref_named<node>(n, it->second);
	};
	return post_order<node>(fm).apply_unique(rename);
}

// @p text with each name of a copy definitions_specialized made, @p
// copied_from, written as the name it was copied from: a name stands
// alone, never inside a longer one (`rd_g#5` in `rd_g#57`).
inline std::string copy_names_renamed_back(std::string_view text,
	const std::map<std::string, std::string>& copied_from)
{
	auto is_name_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
	};
	std::string out;
	size_t i = 0;
	while (i < text.size()) {
		bool renamed = false;
		if (i == 0 || !is_name_char(text[i - 1]))
			for (const auto& [copy, from] : copied_from) {
				if (text.substr(i, copy.size()) != copy) continue;
				const size_t end = i + copy.size();
				if (end < text.size() && is_name_char(text[end]))
					continue;
				out += from;
				i = end;
				renamed = true;
				break;
			}
		if (!renamed) out += text[i++];
	}
	return out;
}

// @p rep with each name of a copy definitions_specialized made, @p
// copied_from, in its messages and text attrs written as the name it was
// copied from (copy_names_renamed_back), so that an error never shows a
// name the input did not spell. The report is rebuilt node by node, as
// demote_errors_with_code rebuilds it; call it on a report with no open
// scope.
inline void copy_names_renamed_back(report& rep,
	const std::map<std::string, std::string>& copied_from)
{
	if (copied_from.empty()) return;
	auto renamed = [&](idni::int_t k) -> std::optional<std::string> {
		const std::string_view s = rep.str(k);
		if (s.find('#') == std::string_view::npos) return std::nullopt;
		std::string t = copy_names_renamed_back(s, copied_from);
		if (t == s) return std::nullopt;
		return t;
	};
	const auto& nodes = rep.nodes();
	const auto& attrs = rep.attrs();
	bool any = false;
	for (const auto& n : nodes) any = any || renamed(n.key).has_value();
	for (const attr& at : attrs)
		any = any || (idni::parser_strings::is_text_label(at.key)
			&& renamed(static_cast<idni::int_t>(at.value)).has_value());
	if (!any) return;
	report out;
	// a key of rep in out: a static one is shared, a dynamic one is
	// interned again, renamed when it names a copy
	auto key_of = [&](idni::int_t k) {
		if (auto t = renamed(k)) return out.intern_dynamic(*t);
		return k < 0 ? out.intern_dynamic(rep.str(k)) : k;
	};
	// the nodes of rep that are open in out: a node's parent comes before
	// it, and its subtree right after it
	std::vector<int32_t> open;
	// the texts of the attrs of a node, alive until it is pushed
	std::vector<std::string> texts;
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto& n = nodes[i];
		while (!open.empty() && open.back() != n.parent)
			out.pop_node(), open.pop_back();
		texts.clear();
		texts.reserve(n.attr_cnt);
		std::vector<diag::attr_in> extra;
		for (size_t a = n.attr_off; a < n.attr_off + n.attr_cnt; ++a) {
			const attr& at = attrs[a];
			if (idni::parser_strings::is_text_label(at.key)) {
				const idni::int_t k =
					static_cast<idni::int_t>(at.value);
				auto t = renamed(k);
				texts.push_back(t ? *t : std::string(rep.str(k)));
				extra.emplace_back(at.key,
					std::string_view(texts.back()));
			} else {
				diag::attr_in in(at);
				in.key = key_of(at.key);
				extra.push_back(in);
			}
		}
		out.push_node(n.tag, key_of(n.key), n.value, extra);
		out.nodes().back().printed = n.printed;
		open.push_back(static_cast<int32_t>(i));
	}
	while (!open.empty()) out.pop_node(), open.pop_back();
	rep = std::move(out);
}

// Read the rules with their calls. get_nso_rr checks the resulting heads
// against the calls in the main expression and in every body it will use.
template <NodeType node>
result<tref> api<node>::apply_definitions(tref expr, const rewriter::rules& rules) {
	std::map<std::string, std::string> copied_from;
	auto outcome = [&] {
		result<tref> r;
		if (!expr) return r.with_error(code::invalid_argument,
			messages::invalid_arguments);
		if (tau::get(expr).is(tau::start) && tau::get(expr).child_is(tau::spec))
			expr = tau::get(expr).first();
		if (!rules.empty()) {
			use_hooks_guard<node> hooks_off(false);
			tref joined = join_registered_definitions<node>(expr, rules);
			if (joined != expr) {
				TAU_TRY(expr, definitions_specialized<node>(joined, expr,
					copied_from));
			}
		}
		TAU_TRY(auto read, get_nso_rr(expr));
		TAU_TRY(tref applied, nso_rr_apply<node>(read));
		TAU_TRY(tref resolved, second_order::resolve_values<node>(
			copies_renamed_back<node>(applied, copied_from)));
		return r.with_value(resolved);
	}();
	copy_names_renamed_back(outcome.report(), copied_from);
	return outcome;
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

template <NodeType node>
result<tref> api<node>::substitute(tref expr, tref that, tref with) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!expr || !that || !with)
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		// built with hooks off, then typed as a whole and folded
		// (type_then_fold)
		std::optional<use_hooks_guard<node>> hooks_off(std::in_place, false);
		LOG_TRACE << "substitute/expr: " << LOG_FM(expr);
		LOG_TRACE << "substitute/that: " << LOG_FM(that);
		LOG_TRACE << "substitute/with: " << LOG_FM(with);
		// Enforce that all three are consistently terms or formulas.
		// Mismatches would produce an ill-typed tree.
		bool e = is_term(expr), t = is_term(that), w = is_term(with);
		if ((e && e != t) || (e && e != w) || (!e && t != w))
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		// the three against one context, so a stream matches itself
		// whichever entry parsed it
		const auto& ctx = *definitions<node>::instance().get_io_context();
		expr = resolve_io_vars<node>(ctx, expr);
		that = resolve_io_vars<node>(ctx, that);
		with = resolve_io_vars<node>(ctx, with);
		// Substitute, then renumber the binder ids by depth when the
		// replacement brings binders of its own, so the API publishes
		// canonical ids.
		tref s = tau::get(expr).substitute(that, with);
		if (s && tau::get(with).find_top(
				is_logical_or_functional_quant<node>))
			s = canonize_quantifier_ids<node>(s);
		if (s && ltl_finite_routing()) {
			TAU_TRY_VOID(refuse_orders_over_bits<node>(s));
		}
		if (!s) r.error(code::internal_error, "Substitution failed");
		else {
			LOG_TRACE << "substitute/s: " << LOG_FM(s);
			r = s;
			if (s == expr && that != with)
				r.warning("the pattern does not occur in the expression");
		}
		hooks_off.reset();
		type_then_fold<node>(r);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::substitute(tref expr, std::map<tref, tref> that_with) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!expr)
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		// built with hooks off, then typed as a whole and folded
		// (type_then_fold)
		std::optional<use_hooks_guard<node>> hooks_off(std::in_place, false);
		// Validate every pair the way the single-pair overload does and
		// collect the pairs into a structurally keyed map (matching compares
		// subtrees, not pointers), then apply them all in one simultaneous
		// pass: every match is found against the original expression and no
		// pair's replacement is re-matched by another pair, so {x/y, y/x}
		// swaps instead of collapsing both variables into one.
		bool e = is_term(expr);
		const auto& ctx = *definitions<node>::instance().get_io_context();
		expr = resolve_io_vars<node>(ctx, expr);
		bool canonize = false;
		subtree_map<node, tref> changes;
		for (auto [raw_that, raw_with] : that_with) {
			if (!raw_that || !raw_with)
				return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
			tref that = resolve_io_vars<node>(ctx, raw_that);
			tref with = resolve_io_vars<node>(ctx, raw_with);
			bool t = is_term(that), w = is_term(with);
			if ((e && e != t) || (e && e != w) || (!e && t != w))
				return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
			// two structurally equal match patterns are ambiguous
			if (!changes.emplace(that, with).second)
				return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
			if (tau::get(with).find_top(
					is_logical_or_functional_quant<node>))
				canonize = true;
		}
		tref s = tau::get(expr).substitute(changes);
		if (s && canonize) s = canonize_quantifier_ids<node>(s);
		if (s && ltl_finite_routing()) {
			TAU_TRY_VOID(refuse_orders_over_bits<node>(s));
		}
		if (!s) r.error(code::internal_error, "Substitution failed");
		else    r = s;
		hooks_off.reset();
		type_then_fold<node>(r);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
rewriter::rules registered_definitions_called(tref fm,
	const rewriter::rules& registered);

// A normal form of @p expr: simplified with the registered definitions it
// calls (join_registered_definitions), its definitions applied, then
// @p on_wff for a formula and @p on_bf for a term; @p name names the form
// in the error a null result gives.
template <NodeType node, typename W, typename B>
result<tref> normal_form(tref expr, W&& on_wff, B&& on_bf,
	std::string_view name)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref simplified, api<node>::simplify(
		join_registered_definitions<node>(expr)));
	TAU_TRY(tref a, api<node>::apply_all_defs(simplified));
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

template <NodeType node>
result<tref> api<node>::boole_normal_form(tref expr) {
	return with_budget<node>([&] {
		// Simplify, apply all registered definitions, then compute BNF
		result<tref> r;
		TAU_TRY(auto simplified, simplify(
			join_registered_definitions<node>(expr)));
		TAU_TRY(auto applied, apply_all_defs(simplified));
		TAU_TRY(tref b, tau_lang::boole_normal_form<node>(
			eliminate_functional_quantifiers<node>(applied)));
		if (!b) r.error(code::internal_error, "Boole normal form conversion failed");
		else    r = b;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::dnf(tref expr) {
	return with_budget<node>([&] {
		return normal_form<node>(expr,
			[](tref a) -> result<tref> {
				result<tref> r;
				TAU_TRY(auto dn, to_dnf<node>(a));
				TAU_TRY(tref d, reduce<node>(dn));
				return r.with_assert_check_value(d);
			},
			[](tref a) -> result<tref> {
				result<tref> r;
				TAU_TRY(auto dn, (to_dnf<node, false>(a)));
				TAU_TRY(tref d, reduce<node>(dn));
				return r.with_assert_check_value(d);
			}, "DNF");
	});
}

template <NodeType node>
result<tref> api<node>::cnf(tref expr) {
	return with_budget<node>([&] {
		return normal_form<node>(expr,
			[](tref a) -> result<tref> {
				result<tref> r;
				TAU_TRY(auto cn, to_cnf<node>(a));
				TAU_TRY(tref c, (reduce<node, true>(cn)));
				return r.with_assert_check_value(c);
			},
			[](tref a) -> result<tref> {
				result<tref> r;
				TAU_TRY(auto cn, (to_cnf<node, false>(a)));
				TAU_TRY(tref c, (reduce<node, true>(cn)));
				return r.with_assert_check_value(c);
			}, "CNF");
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
			}, "NNF");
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
			[](tref a) -> result<tref> {
				result<tref> r;
				TAU_TRY(tref canonical, bf_reduce_canonical<node>()(
					eliminate_functional_quantifiers<node>(a)));
				TAU_TRY(auto dn, to_dnf<node>(canonical));
				TAU_TRY(auto red, reduce<node>(dn));
				return r.with_assert_check_value(
					unequal_to_not_equal<node>(red));
			},
			[](tref a) {
				return bf_reduced_dnf<node>(
					eliminate_functional_quantifiers<node>(a));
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
	TAU_TRY(auto nso_rr, get_nso_rr(fm));
	if (!nso_rr.main || tau::get(nso_rr.main).is(tau::bf)) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	if (!refuse_unresolved) {
		TAU_TRY_OR(tref normal, normalizer<node>(nso_rr),
			code::internal_error, "Normalization failed");
		return r.with_value(normal);
	}
	// normalizer(nso_rr) in two parts, with the check between them: the
	// definitions applied, then the formula they give normalized
	TAU_TRY_OR(tref applied, nso_rr_apply<node>(nso_rr),
		code::internal_error, "Failed to apply recurrence relations");
	TAU_TRY(applied, refuse_unresolved_calls<node>(applied,
		nso_rr.rec_relations));
	TAU_TRY_OR(r, normalizer<node>(applied),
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
		TAU_TRY(tref n, contains(main, tau::ref)
			? bf_normalizer_with_rec_relation<node>(nso_rr)
			: bf_normalizer_without_rec_relation<node>(main));
		LOG_TRACE << "normalize_term/n: " << LOG_FM(n);
		r = n;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::anti_prenex(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!fm) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		// Anti-prenexing substitutes and inverts arithmetic as it is
		// written, so an atom must be widened first when widening is on;
		// widening reads a constant as one, so the constants are merged
		// first.
		TAU_TRY(auto widened, pack_widen_arithmetic<node>(
			fuse_constants<node>(fm)));
		tref a = nullptr;
		{
			// the widened atoms are computed at the width of their types
			[[maybe_unused]] pack_own_width_scopes<node> own_widths;
			TAU_TRY(auto simplified, simplify(widened));
			TAU_TRY(a, pack_ask_over_carriers<node>(simplified,
				[](tref asked) {
					return anti_prenexing::anti_prenex<node>(
						in_independent_parts<node>(asked)); }));
			a = off_marked_as<node>(simplified,
				decide_closed_functional_parts<node>(a));
		}
		TAU_TRY(a, pack_pin_atom_widths<node>(a));
		r = a;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
result<tref> api<node>::eliminate_quantifiers(tref fm) {
	return with_budget<node>([&] {
		result<tref> r;
		if (!fm) {
			return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
		}
		// Quantifier elimination works on a formula; a term given here
		// would come back unchanged as if it had been eliminated.
		if (!tau::get(fm).is(tau::wff)) {
			return r.with_assert_check_error(code::invalid_argument, no_formula_message<node>(fm));
		}
		TAU_TRY(auto expanded, apply_all_defs(fm));
		// The elimination substitutes and inverts arithmetic as it is
		// written, so the atoms are widened first when widening is on, as
		// the normalizer widens what it decides; widening reads a constant
		// as one, so the constants are merged first.
		TAU_TRY(expanded, pack_widen_arithmetic<node>(
			fuse_constants<node>(expanded)));
		tref e = nullptr, question = nullptr;
		{
			// the widened atoms are computed at the width of their types
			[[maybe_unused]] pack_own_width_scopes<node> own_widths;
			TAU_TRY(auto applied, simplify(expanded));
			question = applied;
			TAU_TRY(e, pack_ask_over_carriers<node>(applied,
				[](tref asked) {
					return anti_prenexing::anti_prenex<node>(
						in_independent_parts<node>(asked)); }));
			e = off_marked_as<node>(applied,
				decide_closed_functional_parts<node>(e));
		}
		TAU_TRY(e, pack_pin_atom_widths<node>(e));
		// This is the answer, no step reads it further: a quantifier kept
		// only for competing inequations over a bitvector type leaves by
		// a count of bits. After the widths are pinned, so that its
		// subtraction, which never wraps where it matters, is not widened.
		e = off_marked_as<node>(question,
			anti_prenexing::count_competing<node>(e));
		// A quantifier the elimination could not remove stays in the
		// result, which is still equivalent to the input; without a word
		// the result reads as quantifier-free when it is not. Each kept
		// quantifier is named with the reason it is kept.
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
		r = e;
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

// Whole-query fast path: hand a non-temporal query the owning BA can decide to
// its own solver instead of quantifier elimination + preprocessing, which
// explodes on free variables under a quantifier. Sound only on the ENTIRE
// top-level query (sat(fm) is exactly exists-free-vars. fm), and only a
// definite answer is trusted -- an undecided one falls through unchanged.

/// True iff `fm` is non-temporal and the owning BA can solve it whole.
template <NodeType node>
bool is_whole_query_ba_solvable(tref fm) {
	using tau = tree<node>;
	if constexpr (!pack_has_arithmetic_theory_v<node>) return false;
	else return fm
		&& !tau::get(fm).find_top(is_temporal_quantifier<node>)
		&& pack_can_solve<node>(fm);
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

/// A spec (or the start node over one) whose main part is a term of type
/// tau is that term, which every decision below reads as a bare term: a
/// value of type tau is the set of programs that realize it, decided as
/// its compiled expression (program_set_compile). Anything else is
/// returned as given.
template <NodeType node>
tref spec_tau_term_main(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	tref s = fm;
	if (s && tau::get(s).is(tau::start) && tau::get(s).child_is(tau::spec))
		s = tau::get(s).first();
	if (!s || !tau::get(s).is(tau::spec)) return fm;
	tref term = tt(s) | tau::main | tau::bf | tt::ref;
	return term && is_spec_type<node>(tau::get(term).get_ba_type())
		? term : fm;
}

/// The term of type tau @p fm is, or a spec's main part is
/// (spec_tau_term_main); nullptr for anything else.
template <NodeType node>
tref tau_term_of(tref fm) {
	using tau = tree<node>;
	tref set = spec_tau_term_main<node>(fm);
	return set && tau::get(set).is(tau::bf)
		&& is_tau_type<node>(tau::get(set).get_ba_type()) ? set : nullptr;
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
		// normalization so the downstream pipeline sees a single wff_always,
		// whose warm-up is the deepest lookback of the merged statements.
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
		// a spec whose main is such a term is the same expression
		fm = spec_tau_term_main<node>(fm);
		// a term of type tau is the set of programs it denotes, decided
		// as its compiled expression
		if (fm && tau::get(fm).is(tau::bf)
			&& is_tau_type<node>(tau::get(fm).get_ba_type())) {
			TAU_TRY(auto compiled, program_set_compile(fm));
			fm = compiled.formula;
		}
		const tref written = fm;
		TAU_TRY(fm, prepare_realizability(fm));
		if (auto names = spec_free_variables<node>(written); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names));
		TAU_TRY(tref target, realizability_target_of(fm));
		return r.with_assert_check_value(target);
	});
}

// The verdict of @p decide on @p fm, a formula, a specification or a term of type tau.
// Unless it is @p started, its statements are started at step 0 first and its reads before
// it are bounded, as those of a text are at the prompt (verdict_from_zero).
template <NodeType node, typename F>
result<bool> verdict_of_tree(tref fm, bool started, bool validity, F&& decide);
template <NodeType node>
result<tref> decision_input(tref spec, bool started);

template <NodeType node>
result<bool> api<node>::realizable(tref fm, bool started) {
	return with_budget<node>([&] {
		result<bool> r;
		// The user's input, checked here once: a specification `run`
		// refuses as the user's error (a reserved stream name, a free
		// variable) gets that error before any verdict. realizability is
		// the question whether `run` can execute it, and no program of it
		// exists to check a T on. What is decided is Tau's from here on.
		TAU_TRY([[maybe_unused]] bool accepted, run_accepts(fm, true));
		auto v = r.merge_take(verdict_of_tree<node>(fm, started, false,
			[](tref e) { return decide_realizable(e); }));
		if (!v) return r;
		return r.with_assert_check_value(*v);
	});
}

/** @internal @copydoc api::decide_realizable @endinternal */
template <NodeType node>
result<bool> api<node>::decide_realizable(tref fm) {
	// ltl-export-strategy exports the strategies a T rests on, and the
	// self-check below can still withdraw a T the decision gave: the
	// decisions inside leave their strategies to this scope, which exports
	// them with the verdict returned here, a T only.
	strategy_export_scope exports;
	auto final_verdict = with_budget<node>([&] {
		result<bool> r;
		// a spec whose main is a term of type tau is that term
		fm = spec_tau_term_main<node>(fm);
		// a term of type tau is the set of programs it denotes, a
		// program-set expression; any other term is no formula to decide
		// (the shape check below says so)
		if (fm && tau::get(fm).is(tau::bf)
			&& is_tau_type<node>(tau::get(fm).get_ba_type())) {
			auto v = r.merge_take(program_set_realizable(fm));
			if (!v) return r;
			return r.with_assert_check_value(*v);
		}
		// The verdict joins the report the prefix left in r.
		auto adopt = [&r](result<bool>&& verdict) -> result<bool> {
			auto v = r.merge_take(std::move(verdict));
			if (!v) return std::move(r);
			return r.with_assert_check_value(*v);
		};
		// Every realizable verdict, whichever route below gives it, is
		// checked on a run of the program `run` makes of the specification
		// as written (checked_realizable_verdict), whose clauses are read
		// as prepared: a violated clause, a run that stops before the
		// horizon, or a program that cannot be built makes it an internal
		// error, Tau contradicting itself. The run reads infinite traces,
		// so a verdict over finite ones is not checked.
		// by_satisfiability: the verdict is the satisfiability of an
		// input-free formula the LTL pipeline gave no verdict for (by_sat)
		auto checked = [&, written = fm](result<bool>&& verdict,
			bool by_satisfiability = false) -> result<bool>
		{
			return adopt(checked_realizable_verdict<node>(written, fm,
				std::move(verdict), by_satisfiability
					? std::function<result<bool>()>(
						[] { return result<bool>(true); })
					: std::function<result<bool>()>()));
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
		if (auto names = spec_free_variables<node>(written); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names));
		// Whole-query BA fast path; falls through when undecided. It decides
		// SATISFIABILITY (every stream chosen existentially), which equals
		// realizability only when no input stream is involved: over inputs it
		// would answer `(o1:bv[1] = 1) && (i1:bv[1] = 0)` REALIZABLE, although
		// the environment owns i1.
		if (!atom_has_any_input<node>(fm))
			if (auto fast = ba_fast_path_sat<node>(fm); fast.has_value()) {
				return checked(by_satisfiability(fast.value()));
			}
		// the self-check plays the strategy of the verdict's data game,
		// which that game builds after its verdict
		std::optional<data_game_reuse_scope<node>> reuse;
		if (ltl_self_check_steps() && !ltl_finite_semantics())
			reuse.emplace();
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
			return tau::subtree_equals(target, fm)
				? is_ltl_aba_realizable<node>(target, 0, true)
				: decide_realizability<node>(
					inputs_before_start_as_outputs<node>(target), 0, true);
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
		if (realizability_has_game_operators<node>(fm)) {
			// is_tau_formula_sat answers satisfiability, and
			// realizable() needs realizability, so it asks the
			// realizability procedure directly.
			auto verdict = pipeline();
			if (auto v = by_sat(verdict))
				return checked(by_satisfiability(*v), true);
			keep_sat(verdict);
			return checked(no_input_loss(std::move(verdict)));
		} else if (is_formula(fm) && sat_once().has_value()
			&& !sat_once().value()) {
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
			return checked(by_satisfiability(*v), true);
		keep_sat(verdict);
		return checked(no_input_loss(std::move(verdict)));
	});
	if (final_verdict.has_value() && final_verdict.value())
		exports.commit(final_verdict.report());
	return final_verdict;
}

namespace api_detail {

// The statements of one group of output streams of an intersection
// (program_set_output_groups): the conjuncts of the always statements of
// its positive literals, and of its complemented literal, that write the
// outputs of the group, or, in the one group of no output, that write none.
// Each list holds a conjunct once, in the order first met.
template <NodeType node>
struct program_set_output_group {
	trefs positive;
	trefs negative;
};

// Appends the conjuncts of @p fm to @p out, read through parentheses and
// nested `&&`.
template <NodeType node>
void program_set_conjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis)) {
		program_set_conjuncts<node>(t[0].first(), out);
		return;
	}
	if (t.child_is(tau::wff_and)) {
		for (tref c : t[0].get_children())
			program_set_conjuncts<node>(c, out);
		return;
	}
	out.push_back(fm);
}

// The groups of output streams of the intersection @p e, when it has two
// or more; nullopt otherwise, and the intersection is decided whole.
//
// @p e, in negation normal form, is an intersection of literals, at most
// one of them complemented, and each literal, prepared as the compilation
// prepares it (prepare_literal), is a conjunction of always statements
// with no temporal operator in their bodies, every stream of which is read
// at step t: no lookback, no fixed step, no forward reference, no time
// constraint. Every statement then starts at step 0, `always (A && B)` is
// `always A && always B`, and a part with no future operator, which a
// specification reads at step 0 only, is not there to split. The conjuncts
// of the bodies are grouped by the output streams they share (union-find):
// an input joins no group, and the conjuncts that write no output make one
// group. The programs of a literal are the product of those of its groups.
//
// Kept whole: an expression over finite traces, whose end the system
// chooses once for all the groups; a literal that reads a hidden stream of
// Tau's own or `this`, a stream of no known direction, or holds a value of
// type tau (whose streams no walk below sees), a call or a capture; and a
// variable or an uninterpreted constant met in two groups, whose one value
// would couple them.
template <NodeType node>
std::optional<std::vector<program_set_output_group<node>>>
	program_set_output_groups(const program_set_expr<node>& e)
{
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	if (ltl_finite_routing()) return std::nullopt;
	// the literals, each with its polarity: true when positive
	std::vector<std::pair<tref, bool>> literals;
	size_t complemented = 0;
	bool flat = true;
	std::function<void(const expr&)> walk = [&](const expr& x) {
		if (!flat) return;
		if (x.op == kind::literal) literals.emplace_back(x.spec, true);
		else if (x.op == kind::complement
			&& x.args[0].op == kind::literal)
		{
			literals.emplace_back(x.args[0].spec, false);
			++complemented;
		} else if (x.op == kind::intersection)
			for (const auto& a : x.args) walk(a);
		else flat = false;
	};
	walk(nnf_program_set<node>(e));
	if (!flat || complemented > 1) return std::nullopt;
	struct conjunct {
		tref fm = nullptr;
		bool positive = true;
		std::vector<std::string> outputs;
		std::vector<std::string> symbols;
	};
	std::vector<conjunct> cs;
	// a temporal operator in a body (always_part_body lets `once` and
	// `historically` through) reads other steps than t
	auto kept_whole = [](tref n) {
		const auto& x = tau::get(n);
		return x.is(tau::constraint) || x.is(tau::ref)
			|| x.is(tau::capture) || is_temporal_quantifier<node>(n)
			|| x.is(tau::wff_once) || x.is(tau::wff_historically)
			|| (x.is_ba_constant()
				&& is_spec_type<node>(x.get_ba_type()));
	};
	// the output streams and the symbols of @p c; false when one of its
	// reads keeps the intersection whole
	auto read = [&](conjunct& c) {
		const auto& t = tau::get(c.fm);
		if (t.find_top(kept_whole)) return false;
		for (tref v : t.select_top(is<node, tau::variable>)) {
			const auto& var = tau::get(v);
			if (!var.child_is(tau::io_var)) {
				const std::string& name = get_var_name<node>(v);
				if (name.empty()) return false;
				c.symbols.push_back(std::string(
					var.child_is(tau::uconst_name) ? "<>" : "")
					+ name);
				continue;
			}
			tref iov = tau::trim(v);
			const auto& io = tau::get(iov);
			if (io.children_size() < 2) return false;
			const auto& off = tau::get(io.child(1));
			// the offset is the time variable itself
			if (!off.has_child() || !off[0].is(tau::variable))
				return false;
			const std::string& name = get_var_name<node>(iov);
			if (name.empty() || name == "this"
				|| is_engine_hidden_stream_name(name)
				|| is_reserved_stream_name(name)) return false;
			const size_t dir = io_var_direction<node>(iov);
			if (dir == 2) c.outputs.push_back(name);
			else if (dir != 1) return false;
		}
		return true;
	};
	for (const auto& [spec, positive] : literals) {
		auto prepared = program_set_detail::prepare_literal<node>(spec);
		if (!prepared.has_value()) return std::nullopt;
		trefs clauses;
		program_set_conjuncts<node>(prepared.value(), clauses);
		for (tref clause : clauses) {
			tref body = program_set_detail::always_part_body<node>(
				clause);
			if (!body) return std::nullopt;
			trefs parts;
			program_set_conjuncts<node>(body, parts);
			for (tref p : parts) {
				conjunct c;
				c.fm = p;
				c.positive = positive;
				if (!read(c)) return std::nullopt;
				cs.push_back(std::move(c));
			}
		}
	}
	// union-find over the conjuncts, by the outputs they write
	std::vector<size_t> up(cs.size());
	for (size_t i = 0; i < up.size(); ++i) up[i] = i;
	auto root = [&up](size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	};
	std::unordered_map<std::string, size_t> writer;
	for (size_t i = 0; i < cs.size(); ++i)
		for (const auto& o : cs[i].outputs) {
			auto [it, fresh] = writer.emplace(o, i);
			if (fresh) continue;
			const size_t a = root(i), b = root(it->second);
			if (a != b) up[std::max(a, b)] = std::min(a, b);
		}
	// the groups, in the order first met
	std::vector<program_set_output_group<node>> groups;
	std::unordered_map<size_t, size_t> group_of_root;
	std::optional<size_t> no_output;
	std::unordered_map<std::string, size_t> group_of_symbol;
	auto add = [](trefs& list, tref fm) {
		if (std::ranges::find(list, fm) == list.end())
			list.push_back(fm);
	};
	for (size_t i = 0; i < cs.size(); ++i) {
		size_t g;
		if (cs[i].outputs.empty()) {
			if (!no_output) {
				no_output = groups.size();
				groups.emplace_back();
			}
			g = *no_output;
		} else {
			auto [it, fresh] = group_of_root.emplace(root(i),
				groups.size());
			if (fresh) groups.emplace_back();
			g = it->second;
		}
		for (const auto& s : cs[i].symbols) {
			auto [it, fresh] = group_of_symbol.emplace(s, g);
			if (!fresh && it->second != g) return std::nullopt;
		}
		add(cs[i].positive ? groups[g].positive : groups[g].negative,
			cs[i].fm);
	}
	if (groups.size() < 2) return std::nullopt;
	return groups;
}

// The literals and the complemented literals the intersection @p e consists
// of, in the order written; empty when it holds anything else.
template <NodeType node>
std::vector<program_set_expr<node>> program_set_intersected_literals(
	const program_set_expr<node>& e)
{
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	std::vector<expr> literals;
	bool flat = true;
	std::function<void(const expr&)> walk = [&](const expr& x) {
		if (!flat) return;
		if (x.op == kind::intersection) for (const auto& a : x.args) walk(a);
		else if (x.op == kind::literal || (x.op == kind::complement
			&& x.args[0].op == kind::literal)) literals.push_back(x);
		else flat = false;
	};
	walk(nnf_program_set<node>(e));
	if (!flat) literals.clear();
	return literals;
}

// The intersections X & Y_j' of an intersection X & Y_1' & .. & Y_k' of a set
// X, the meet of its plain literals, with k >= 2 complemented ones: @p e is
// nonempty exactly when each of them is. Empty when @p e is no such
// intersection, or is kept whole.
//
// This rests on the fixed universe of programs (compile_program_set, the
// universe inputs).
//
// Together the k complements are one game, with a prediction of every input
// for each of them, whose size is the product of theirs. Alone, each is one
// that also other values ask about (set_verdict_memo): the values that
// `solve x < y && y < z && ..` tries hold the same few literals again and
// again.
//
// Kept whole: what a program holds before it reads an input. That is the value
// of a stream before step 0, which it chooses once ({o1[-1] = 0}:tau' &
// {o1[-1] != 0}:tau' is empty, and neither complement is). A read back is such
// a read, too: `o1[t-1]` at step 0 is `o1[-1]`, so the literals are looked at
// as they start at step 0 (constant_at_step_zero). The intersection is split
// unless two of the complements read the same value of the past, or X reads
// one. Kept whole are also a free constant, which
// type inference writes as `<:c>` also where it was written `{c}:qlt`, the end
// of finite traces, and a literal in which a walk does not see them: one that
// calls a definition, or holds a capture, a value of type tau or `this`, or
// has no form started at step 0.
template <NodeType node>
std::vector<program_set_expr<node>> program_set_single_complements(
	const program_set_expr<node>& e)
{
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	if (ltl_finite_routing()) return {};
	std::vector<expr> literals = program_set_intersected_literals<node>(e);
	if (std::ranges::count_if(literals, [](const expr& x) {
		return x.op == expr::kind::complement; }) < 2) return {};
	std::optional<expr> plain;
	std::vector<expr> complements;
	// the values of the past the complements read, by stream and step
	std::set<std::pair<std::string, int_t>> past;
	for (expr& x : literals) {
		const bool positive = x.op == expr::kind::literal;
		const tref spec = positive ? x.spec : x.args[0].spec;
		if (tau::get(spec).find_top([](tref n) {
			const auto& t = tau::get(n);
			if (t.is(tau::ref) || t.is(tau::capture)
				|| t.is(tau::uconst_name) || (t.is_ba_constant()
					&& is_spec_type<node>(t.get_ba_type())))
						return true;
			return t.is(tau::variable) && t.child_is(tau::io_var)
				&& get_var_name<node>(n) == "this";
		})) return {};
		const auto started = constant_at_step_zero<node>(spec);
		if (!started.has_value() || !started.value()) return {};
		std::set<std::pair<std::string, int_t>> read;
		for (tref v : tau::get(started.value()).select_top(
			is_child<node, tau::io_var>))
				if (is_io_initial<node>(v)
					&& get_io_time_point<node>(v) < 0)
						read.emplace(get_var_name<node>(v),
							get_io_time_point<node>(v));
		if (positive && !read.empty()) return {};
		for (const auto& value : read)
			if (!past.insert(value).second) return {};
		if (!positive) complements.push_back(std::move(x));
		else plain = plain ? expr::intersection(std::move(*plain),
			std::move(x)) : std::move(x);
	}
	if (plain) for (expr& c : complements)
		c = expr::intersection(*plain, std::move(c));
	return complements;
}

// The parts of the intersection @p e of literals and complemented literals
// that share no output stream, as intersections of their own, in the order
// first met; empty when there are fewer than two, or @p e is kept whole.
//
// @p e is nonempty exactly when every part is. Unlike
// program_set_output_groups, which looks into the statements of a literal,
// it takes any number of complements and any temporal operators: the split
// streams of a value computed in many steps are a part each.
//
// What a program holds once for all the literals joins them as an output
// does: a stream, an input too, read at a fixed step before step 0, whose
// value the program chooses, and a variable or an uninterpreted constant. The
// literals are looked at as they start at step 0 (constant_at_step_zero), where
// `i1[t-1]` reads `i1[-1]`; one with no such form keeps the expression whole.
// Kept whole: an expression over finite traces, whose end is chosen once; and
// a literal that calls a definition or reads `this`, a stream of no known
// direction, a hidden stream, a capture or a value of type tau.
template <NodeType node>
std::vector<program_set_expr<node>> program_set_independent_parts(
	const program_set_expr<node>& e)
{
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	if (ltl_finite_routing()) return {};
	std::vector<expr> literals = program_set_intersected_literals<node>(e);
	if (literals.size() < 2) return {};
	std::vector<size_t> up(literals.size());
	for (size_t i = 0; i < up.size(); ++i) up[i] = i;
	auto root = [&up](size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	};
	std::unordered_map<std::string, size_t> first;
	auto joins = [&](size_t i, const std::string& what) {
		auto [it, fresh] = first.emplace(what, i);
		if (fresh) return;
		const size_t a = root(i), b = root(it->second);
		if (a != b) up[std::max(a, b)] = std::min(a, b);
	};
	for (size_t i = 0; i < literals.size(); ++i) {
		const expr& x = literals[i];
		const tref spec = x.op == kind::literal ? x.spec : x.args[0].spec;
		if (tau::get(spec).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::ref) || t.is(tau::capture)
				|| (t.is_ba_constant()
					&& is_spec_type<node>(t.get_ba_type())); })) return {};
		const auto started = constant_at_step_zero<node>(spec);
		if (!started.has_value() || !started.value()) return {};
		for (tref v : tau::get(started.value()).select_top(
			is<node, tau::variable>))
		{
			const std::string& name = get_var_name<node>(v);
			if (name.empty()) return {};
			if (!tau::get(v).child_is(tau::io_var)) {
				joins(i, "<>" + name);
				continue;
			}
			const size_t direction = io_var_direction<node>(tau::trim(v));
			if (!direction || name == "this"
				|| is_engine_hidden_stream_name(name)
				|| is_reserved_stream_name(name)) return {};
			if (direction == 2 || (is_io_initial<node>(v)
				&& get_io_time_point<node>(v) < 0)) joins(i, name);
		}
	}
	std::vector<expr> parts;
	std::unordered_map<size_t, size_t> part_of;
	for (size_t i = 0; i < literals.size(); ++i) {
		auto [it, fresh] = part_of.emplace(root(i), parts.size());
		if (fresh) parts.push_back(std::move(literals[i]));
		else parts[it->second] = expr::intersection(
			std::move(parts[it->second]), std::move(literals[i]));
	}
	if (parts.size() < 2) return {};
	return parts;
}

} // namespace api_detail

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
		auto v = r.merge_take(program_set_realizable(expr));
		if (!v) return r;
		return r.with_assert_check_value(*v);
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

/** @internal @copydoc api::program_set_values_by_runs @endinternal */
template <NodeType node>
result<std::optional<tref>> api<node>::program_set_values_by_runs(
	const program_set_expr<node>& expr)
{
	return with_budget<node>([&] {
		result<std::optional<tref>> r;
		TAU_TRY(auto parts, prepared_parts(expr));
		if (parts.empty()) return r.with_value(std::nullopt);
		TAU_TRY(auto w, fixpoint_route_nonempty_for<node>(parts));
		if (!w) return r.with_value(w);
		// the past is no constant of the expression: some past will do
		trefs past;
		for (const auto& part : parts)
			for (const trefs* of : { &part.realized, &part.broken })
				for (tref f : *of)
					for (tref c : tau::get(f).select_top(
						is_child<node, tau::uconst_name>))
						if (is_hidden_prediction_constant_name(
							tau::get(tau::trim(c)).get_string())
							&& std::ranges::none_of(past, [&](tref p) {
								return tau::subtree_equals(p, c); }))
							past.push_back(c);
		TAU_TRY(tref values, some_values_before_start<node>(*w, past));
		return r.with_value(std::optional<tref>(values));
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
	const bool both = program_set_route_param == "both",
		runs = !both && (program_set_route_param == "runs"
			|| program_set_left_to_ltlsynt<node>(compiled));
	auto by_streams = [&] {
		return api<node>::decide_realizable(compiled); };
	if (!runs && !both) return by_streams();
	result<bool> r;
	// the literals may hold sets of programs of their own, which each of both
	// ways decides by itself
	struct route_scope {
		std::string saved = program_set_route_param;
		explicit route_scope(bool set, const char* way) {
			if (set) program_set_route_param = way; }
		~route_scope() { program_set_route_param = std::move(saved); }
	};
	auto by_runs = [&] {
		const route_scope way(both, "runs");
		return api<node>::program_set_by_runs(expr);
	}();
	if (by_runs.has_value() && by_runs.value() && runs) {
		const bool nonempty = *by_runs.value();
		r.merge(std::move(by_runs));
		return r.with_assert_check_value(nonempty);
	}
	auto streams = [&] {
		const route_scope way(both, "streams");
		return by_streams();
	}();
	if (!by_runs.has_value()) {
		append_rejected_candidate(r, "the game on the runs of this set of "
			"programs gave no verdict", "", std::move(by_runs).report());
	} else if (by_runs.value() && streams.has_value()
		&& *by_runs.value() != streams.value())
	{
		std::string text;
		auto literals = [&](const auto& self, const auto& x) -> void {
			if (x.args.empty()) text += (text.empty() ? "" : ", ")
				+ tree<node>::get(x.spec).to_str();
			for (const auto& a : x.args) self(self, a);
		};
		literals(literals, expr);
		return r.with_error(code::internal_error, std::string(
			"program-set-route both: by its runs this set of programs is ")
			+ (*by_runs.value() ? "nonempty" : "empty") + ", and by its "
			"compiled specification it is "
			+ (streams.value() ? "nonempty" : "empty"),
			{{label::value, truncate_for_message(text)}});
	} else if (by_runs.value() && !streams.has_value()) {
		const bool nonempty = *by_runs.value();
		append_rejected_candidate(r, "the compiled specification of this set "
			"of programs was not decided", "", std::move(streams).report());
		return r.with_assert_check_value(nonempty);
	}
	auto v = r.merge_take(std::move(streams));
	if (!v) return r;
	return r.with_assert_check_value(*v);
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
		// A literal written more than once can cancel, and each time it is
		// written it adds clauses and hidden streams to the game: the set
		// is decided written with fewer, once every literal as given has
		// compiled, so that a refused one is refused also when it cancels.
		if (auto fewer = program_set_detail::with_fewer_literals<node>(expr))
		{
			auto v = r.merge_take(program_set_realizable(*fewer));
			if (!v) return r;
			return r.with_assert_check_value(*v);
		}
		// A union over inputs compiles to one selector, whose clauses
		// `(always b = 0) -> c` put the literals of every operand into
		// one game: the strategy carries the atoms of all of them, and
		// the window oracle walks every path of 1 + the deepest lookback
		// edges of it. A set is nonempty exactly when one intersection of
		// its normal form is, and each of those is decided alone, with no
		// selector. The whole expression is compiled first, so that a
		// literal it refuses is refused whichever part would decide.
		// A part is compiled over the inputs of the whole: its programs
		// read them all, and a complement predicts each of them. The
		// universe inputs (compile_program_set) are not among them: they
		// tell the input paths of the k complements of an intersection
		// apart, and a part has its own k. The verdict of a part does
		// not depend on them. A
		// symmetric difference over inputs, compiled to membership bits
		// that put both polarities of every literal into one game, is
		// split the same way, as `(a & b') | (a' & b)`, while its parts
		// are few (program-set-max-disjuncts). A parameter is one value
		// the system chooses for the whole set: a value that gives the
		// union a program gives one of its intersections one.
		auto inputs = compiled.inputs;
		std::erase_if(inputs, [&](const auto& in) {
			return std::ranges::find(compiled.universe_inputs, in.first)
				!= compiled.universe_inputs.end(); });
		auto decide_compiled = [&](const program_set_expr<node>& part)
			-> result<bool>
		{
			result<bool> pr;
			auto c = pr.merge_take(compile_program_set<node>(part, inputs));
			if (!c) return pr;
			// The compiled formula names every hidden stream of the
			// question, counted from 0 in each compilation, and every
			// input a complement predicts, so two parts with one
			// formula are one question; an input it does not name (a
			// part of plain literals predicts none) changes no
			// verdict. A verdict found so brings no strategy: none is
			// looked up where one is asked for. The end of the traces
			// is a matter of the decision around, not of the formula.
			// Decided each time is also what says more than its
			// verdict: inside a self-check, where no verdict is
			// checked, and over a type whose outputs are taken as
			// satisfiable, which each decision warns about.
			const auto* memo = ltl_finite_routing()
				|| ltlsynt_outputs_asked()
				|| self_check_scope::running()
				|| tau::get(c->formula).find_top([](tref n) {
					return pack_type_output_always_satisfiable<node>(
						tau::get(n).get_ba_type()); })
				? nullptr : program_set_detail::set_verdicts;
			if (memo) if (auto known = memo->find(c->formula))
				return pr.with_assert_check_value(*known);
			++program_set_detail::set_parts_decided;
			auto v = pr.merge_take(api_detail::decide_program_set<node>(
				part, c->formula));
			if (!v) return pr;
			if (memo) memo->store(c->formula, *v);
			return pr.with_assert_check_value(*v);
		};
		// An intersection whose statements fall into two or more groups
		// of output streams (program_set_output_groups) is the product of
		// its groups: X & Y' is nonempty exactly when on one group K the
		// statements of X have a program outside those of Y, and on every
		// other group J those of X have a program. Each is decided alone,
		// over the inputs of the whole expression: about two decisions
		// per group, with no joint elimination over the outputs of all
		// of them, and none on a group where the statements of Y are
		// among those of X (two spellings of one value). An expression
		// with a parameter is not decided so. nullopt when
		// the intersection does not split; a result with no value when
		// a group gave none, and the intersection is then decided whole.
		auto by_output_groups = [&](const program_set_expr<node>& part)
			-> std::optional<result<bool>>
		{
			using expr_t = program_set_expr<node>;
			auto groups = api_detail::program_set_output_groups<node>(
				part);
			if (!groups) return std::nullopt;
			const size_t n = groups->size();
			LOG_DEBUG << "Program-set intersection split into output "
				"groups: " << n;
			auto name = [n](size_t i) {
				return "output group " + std::to_string(i + 1)
					+ " of " + std::to_string(n);
			};
			// the statements of a group, as one literal: each is read
			// at step t, so one always holds them all
			auto literal = [](const trefs& statements) {
				use_hooks_guard<node> hooks_off(false);
				return expr_t::literal(tau::build_wff_always(
					tau::build_wff_and(statements)));
			};
			// The strategies of the group decisions are those of the
			// verdict when it is T: the program of the intersection is
			// their product.
			strategy_export_scope exports;
			result<bool> gr;
			// the decided groups: empty or nonempty
			std::vector<std::pair<size_t, result<bool>>> empty, nonempty;
			std::optional<size_t> broken;
			if (std::ranges::any_of(*groups, [](const auto& g) {
				return !g.negative.empty(); }))
			{
				for (size_t i = 0; i < n && !broken; ++i) {
					const auto& g = (*groups)[i];
					// X_K inside Y_K: no program of X_K is outside
					// it, nor any at all where Y has no statement
					if (std::ranges::all_of(g.negative, [&](tref c) {
						return std::ranges::find(g.positive, c)
							!= g.positive.end(); })) continue;
					expr_t x = expr_t::complement(literal(g.negative));
					if (!g.positive.empty())
						x = expr_t::intersection(literal(g.positive),
							std::move(x));
					auto v = decide_compiled(x);
					if (!v.has_value()) return std::move(v);
					if (v.value()) {
						broken = i;
						nonempty.emplace_back(i, std::move(v));
					} else empty.emplace_back(i, std::move(v));
				}
				if (!broken) {
					// On no group is a program outside the
					// complemented value: the reports are the
					// verdict's, and no one strategy of the
					// environment beats every group.
					for (auto& e : empty)
						gr.append(std::move(e.second).report());
					report_env_counter_strategy(gr.report(), false,
						"the intersection was decided on each group "
						"of its output streams alone, and on none is "
						"a program outside the complemented value");
					return gr.with_assert_check_value(false);
				}
			}
			// The decisions that did not give the verdict: candidates,
			// kept out of every print (hide).
			auto losers = [&]() {
				report others;
				for (auto& e : empty) append_rejected_candidate(
					others, "on this output group no program is "
					"outside the complemented value", name(e.first),
					std::move(e.second).report());
				return others;
			};
			auto hide = [](report& others) {
				hide_rejected_candidates(others,
					[](const std::string& m) {
						LOG_DEBUG << "Output group that did not "
							"give the verdict: " << m;
					});
			};
			for (size_t i = 0; i < n; ++i) {
				if (broken && i == *broken) continue;
				const auto& g = (*groups)[i];
				if (g.positive.empty()) continue;
				auto v = decide_compiled(literal(g.positive));
				if (!v.has_value()) return std::move(v);
				if (v.value()) {
					nonempty.emplace_back(i, std::move(v));
					continue;
				}
				// No program writes the outputs of this group as X
				// asks, so none is in the intersection: its report,
				// last, is the verdict's.
				report others = losers();
				for (auto& e : nonempty) append_rejected_candidate(
					others, "this output group has a program",
					name(e.first), std::move(e.second).report());
				hide(others);
				gr.append(std::move(others));
				gr.append(std::move(v).report());
				return gr.with_assert_check_value(false);
			}
			report others = losers();
			hide(others);
			gr.append(std::move(others));
			for (auto& e : nonempty)
				gr.append(std::move(e.second).report());
			exports.commit(gr.report());
			return gr.with_assert_check_value(true);
		};
		auto decide_dependent = [&](const program_set_expr<node>& part)
			-> result<bool>
		{
			result<bool> pr;
			if (!program_set_parameters<node>(part).empty()) {}
			else if (auto g = by_output_groups(part)) {
				if (g->has_value()) return std::move(*g);
				append_rejected_candidate(pr, "an output group of this "
					"intersection was not decided", "",
					std::move(*g).report());
			}
			auto v = pr.merge_take(decide_compiled(part));
			if (!v) return pr;
			return pr.with_assert_check_value(*v);
		};
		// An intersection whose literals fall into parts that share no
		// output stream (program_set_independent_parts) is nonempty when
		// each part is. The strategies of the parts are those of the
		// verdict when it is T.
		using set_expr = program_set_expr<node>;
		auto by_outputs = [&](const set_expr& part, const auto& decide)
			-> result<bool>
		{
			auto independent =
				api_detail::program_set_independent_parts<node>(part);
			if (independent.empty()) return decide(part);
			LOG_DEBUG << "Program-set intersection split into parts that "
				"share no output: " << independent.size();
			strategy_export_scope exports;
			result<bool> pr;
			for (const auto& p : independent) {
				auto v = decide(p);
				if (!v.has_value() || !v.value()) return v;
				pr.append(std::move(v).report());
			}
			exports.commit(pr.report());
			return pr.with_assert_check_value(true);
		};
		// One with several complements is nonempty when it is with each of
		// them alone (program_set_single_complements), and then its other
		// literals may share no output with that one. No program of the
		// whole is built here: where a strategy is asked for, the
		// intersection is decided whole.
		auto single_complements = [](const set_expr& part) {
			return ltlsynt_outputs_asked() ? std::vector<set_expr>{}
				: api_detail::program_set_single_complements<node>(part);
		};
		auto by_complements = [&](const set_expr& part) -> result<bool> {
			const auto single = single_complements(part);
			if (single.empty()) return decide_dependent(part);
			LOG_DEBUG << "Program-set intersection split into one for each "
				"complement: " << single.size();
			result<bool> pr;
			// one that is not decided leaves the others: an empty one
			// among them still decides
			report undecided;
			bool all_decided = true;
			for (const auto& p : single) {
				auto v = by_outputs(p, decide_dependent);
				if (v.has_value() && !v.value()) return v;
				if (v.has_value()) pr.append(std::move(v).report());
				else {
					all_decided = false;
					append_rejected_candidate(undecided,
						"the intersection with one of the "
						"complements was not decided", "",
						std::move(v).report());
				}
			}
			if (all_decided) return pr.with_assert_check_value(true);
			auto whole = decide_dependent(part);
			// the reasons are the user's only where the whole gives no
			// verdict either
			if (whole.has_value()) hide_rejected_candidates(undecided,
				[](const std::string& m) {
					LOG_DEBUG << "Intersection with one complement "
						"that gave no verdict: " << m;
				});
			pr.append(std::move(undecided));
			auto v = pr.merge_take(std::move(whole));
			if (!v) return pr;
			return pr.with_assert_check_value(*v);
		};
		auto decide_part = [&](const set_expr& part) {
			return by_outputs(part, by_complements);
		};
		// A union is nonempty when one of its intersections is. One that
		// reads no input has no selector: compiled, it is a disjunction of
		// formulas, whose game grows with every subset of them.
		if (program_set_max_disjuncts_param > 1) {
			auto parts = program_set_intersections<node>(expr,
				program_set_max_disjuncts_param);
			// A long chain of ^ can exceed the split budget even
			// when only two literals occur an odd number of times.
			// The original compilation above checks every literal and
			// supplies the full input signature to decide_part.
			if (parts.empty() && !compiled.memberships.empty()) {
				auto reduced = program_set_detail::cancel_repeated_literals<node>(expr);
				if (reduced) {
					parts = program_set_intersections<node>(*reduced,
						program_set_max_disjuncts_param);
					if (parts.size() <= 1) {
						auto v = decide_part(*reduced);
						if (v.has_value()) {
							bool nonempty = v.value();
							r.merge(std::move(v));
							return r.with_assert_check_value(nonempty);
						}
						append_rejected_candidate(r, "the reduced symmetric "
							"difference was not decided", "",
							std::move(v).report());
					}
				}
			}
			LOG_DEBUG << "Program-set union split into intersections: "
				<< parts.size();
			if (parts.size() > 1) {
				std::vector<result<bool>> decided;
				bool nonempty = false, undecided = false;
				for (const auto& part : parts) {
					decided.push_back(decide_part(part));
					const auto& v = decided.back();
					if (!v.has_value()) undecided = true;
					else if (v.value()) { nonempty = true; break; }
				}
				auto name = [&](size_t i) {
					return "intersection " + std::to_string(i + 1)
						+ " of " + std::to_string(parts.size());
				};
				if (!nonempty && !undecided) {
					// Every part is empty: their reports are the
					// verdict's. No one strategy of the environment
					// beats them all, so `explain` reads that, last.
					for (auto& v : decided) r.append(std::move(v).report());
					report_env_counter_strategy(r.report(), false,
						"the set is a union, each of whose "
						"intersections was decided empty on its own");
					return r.with_assert_check_value(false);
				}
				// The parts before the nonempty one, or all of them when
				// one gave no verdict and the whole expression decides:
				// candidates that did not give the verdict.
				const size_t losers = decided.size() - (nonempty ? 1 : 0);
				report others;
				for (size_t i = 0; i < losers; ++i) {
					const bool empty = decided[i].has_value();
					append_rejected_candidate(others, empty
						? "this intersection of the union is empty"
						: "this intersection of the union was not decided",
						name(i), std::move(decided[i]).report());
				}
				hide_rejected_candidates(others, [](const std::string& m) {
					LOG_DEBUG << "Intersection that gave no verdict on "
						"the union: " << m;
				});
				r.append(std::move(others));
				if (nonempty) {
					r.append(std::move(decided.back()).report());
					return r.with_assert_check_value(true);
				}
			}
		}
		// An expression that is one intersection is decided over its
		// independent parts, its single complements or its output groups,
		// as a part of a union is.
		if (!api_detail::program_set_independent_parts<node>(expr).empty()
			|| !single_complements(expr).empty())
		{
			auto v = r.merge_take(decide_part(expr));
			if (!v) return r;
			return r.with_assert_check_value(*v);
		}
		if (program_set_parameters<node>(expr).empty()) {
			if (auto g = by_output_groups(expr)) {
				if (g->has_value()) {
					auto v = r.merge_take(std::move(*g));
					if (!v) return r;
					return r.with_assert_check_value(*v);
				}
				append_rejected_candidate(r, "an output group of this "
					"intersection was not decided", "",
					std::move(*g).report());
			}
		}
		// The compiled specification is a formula over the visible and
		// the hidden streams; its realizability is the nonemptiness. It
		// is Tau's, not the user's: its hidden streams bear the reserved
		// prefix w_ps, which `run` refuses from the user.
		auto v = r.merge_take(api_detail::decide_program_set<node>(expr,
			compiled.formula));
		if (!v) return r;
		return r.with_assert_check_value(*v);
	});
}

template <NodeType node>
result<bool> api<node>::program_set_realizable(tref term,
	const subtree_map<node, tref>& values)
{
	return with_budget<node>([&] {
		result<bool> r;
		TAU_TRY(auto expr, program_set_of_term<node>(term));
		auto v = r.merge_take(program_set_realizable(expr, values));
		if (!v) return r;
		return r.with_assert_check_value(*v);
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
		result<bool> r;
		// A term of type tau, as -, &&& and ||| over specifications give
		// it, is a set of programs (sat means realizable there): sat asks
		// whether the set is nonempty, which is the realizability of its
		// compiled specification, as realizable decides it.
		if (tref set = spec_tau_term_main<node>(fm); set
			&& tau::get(set).is(tau::bf)
			&& is_tau_type<node>(tau::get(set).get_ba_type()))
			return realizable(fm, started);
		// The user's input, checked here once: a stream name `run` refuses
		// as the user's error is refused with the same error, and so is a
		// free variable (README "Variables and uninterpreted constants").
		TAU_TRY([[maybe_unused]] bool accepted, run_accepts(fm, false));
		auto v = r.merge_take(verdict_of_tree<node>(fm, started, false,
			[](tref e) { return decide_sat(e); }));
		if (!v) return r;
		return r.with_assert_check_value(*v);
	});
}

/** @internal @copydoc api::decide_sat(tref, tref) @endinternal */
template <NodeType node>
result<bool> api<node>::decide_sat(tref fm, tref program) {
	// As in decide_realizable: the strategies wait for the verdict the
	// self-check below leaves.
	strategy_export_scope exports;
	auto final_verdict = with_budget<node>([&] {
		result<bool> r;
		// A term of type tau is a set of programs, and sat of it asks
		// whether the set is nonempty (sat means realizable), decided as its
		// compiled expression, as realizable
		// decides it.
		if (tref set = tau_term_of<node>(fm)) {
			auto v = r.merge_take(program_set_realizable(set));
			if (!v) return r;
			return r.with_assert_check_value(*v);
		}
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
		// checked as realizable checks it, on the program `run` makes,
		// which plays the strategy of the verdict's data game.
		std::optional<data_game_reuse_scope<node>> reuse;
		if (ltl_self_check_steps() && !ltl_finite_semantics())
			reuse.emplace();
		auto verdict = sat_prepared(fm);
		// With no input stream the satisfiability is the realizability,
		// and realizable takes it from sat when the LTL pipeline gives no
		// verdict. Such a T, which `run` has no program for, stands with
		// a warning, as it does there. Whether the pipeline gives one is
		// asked only when the program of a T cannot be built: a T the
		// pipeline gives is checked as realizable checks it.
		auto pipeline_gives_no_verdict = [fm]() -> result<bool> {
			if (atom_has_any_input<node>(fm) || !is_formula(fm))
					return result<bool>(false);
			auto target = realizability_target_of(fm);
			if (!target.has_value() || !target.value())
				return result<bool>(false);
			auto pipeline = is_ltl_aba_realizable<node>(
				target.value(), 0, false);
			// A limit of the user's met while asking is that limit:
			// the command's limit when it is reached, else (a bounded
			// call's timeout) the pipeline's own error, as the
			// self-check answers a limit met in it.
			if (!pipeline.has_value()
				&& self_check_detail::user_limit_met<node>(
					pipeline.report())) {
				check_limits();
				result<bool> limit;
				limit.merge(std::move(pipeline));
				return pass_on_no_verdict(limit);
			}
			return result<bool>(!pipeline.has_value());
		};
		TAU_TRY(bool v, checked_realizable_verdict<node>(written, fm,
			std::move(verdict), pipeline_gives_no_verdict));
		return r.with_assert_check_value(v);
	});
	if (final_verdict.has_value() && final_verdict.value())
		exports.commit(final_verdict.report());
	return final_verdict;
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
		TAU_TRY_OR(r, is_tau_formula_sat<node>(target, 0, true),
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
/// `always A` and `always B`, parentheses peeled.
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
	} else out.push_back(fm);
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
		// A term of type tau is a set of programs: sat and realizable
		// both ask whether it is nonempty (sat means realizable there).
		// Its core is a subset-minimal part of the operands of its top
		// intersections (tau_intersection_operands) whose intersection is
		// still empty, each operand as written: the conjuncts of its
		// compiled specification name the hidden streams of the
		// compilation, which no user wrote and none is shown.
		if (tref set = tau_term_of<node>(fm)) {
			trefs ops;
			tau_intersection_operands<node>(set, ops);
			size_t checks = 0;
			auto meet = [](const trefs& part) {
				use_hooks_guard<node> hooks_off(false);
				tref m = part[0];
				for (size_t j = 1; j < part.size(); ++j)
					m = tau::build_bf_and(m, part[j]);
				return m;
			};
			auto whole = program_set_realizable(set);
			++checks;
			const std::optional<bool> decided = whole.has_value()
				? std::optional<bool>(whole.value()) : std::nullopt;
			r.merge(std::move(whole));
			if (!decided) return pass_on_no_verdict(r);
			if (*decided) return r.with_assert_check_value(trefs{});
			// Deletion, as below: monotone, as a smaller intersection is
			// a larger set.
			for (size_t i = 0; i < ops.size() && ops.size() > 1; ) {
				trefs rest;
				for (size_t j = 0; j < ops.size(); ++j)
					if (j != i) rest.push_back(ops[j]);
				auto sg = r.open("unsat_core check", code::info_count,
					rest.size());
				++checks;
				tref part = meet(rest);
				auto v = program_set_realizable(part);
				if (!v.has_value()) {
					r.warning("no verdict for a subset of "
						+ std::to_string(rest.size())
						+ " sets; the core may not be minimal");
					append_rejected_candidate(r, "the subset of sets "
						"has no verdict", tau::get(part).to_str(),
						std::move(v).report());
					++i;
					continue;
				}
				if (!*r.merge_take(std::move(v))) {
					ops = std::move(rest);
					continue;
				}
				++i;
			}
			r.report().count("unsat_core checks", checks);
			return r.with_assert_check_value(std::move(ops));
		}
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
		if (auto names = spec_free_variables<node>(as_given); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names, !realizability,
					is_over_time<node>(as_given)));
		trefs cs;
		collect_core_conjuncts<node>(fm, cs);
		// An undecided sub-check is a losing candidate, not a failure of
		// the core: its error is demoted to a warning in its own scope and
		// its conjunct stays.
		size_t checks = 0;
		auto conflicts = [&](const trefs& part) -> std::optional<bool> {
			auto sg = r.open("unsat_core check", code::info_count,
				part.size());
			++checks;
			tref conj;
			{
				use_hooks_guard<node> hooks_off(false);
				conj = tau::build_wff_and(part);
			}
			// the whole specification, decided below, gave its warnings
			// and its trace
			auto v = [&] {
				quiet_implicit_always quiet;
				fixpoint_trace_scope no_trace(false);
				return realizability ? decide_realizable(conj)
					: decide_sat(conj);
			}();
			if (!v.has_value()) {
				r.warning("no verdict for a subset of "
					+ std::to_string(part.size())
					+ " conjuncts; the core may not be minimal");
				append_rejected_candidate(r, "the subset of conjuncts "
					"has no verdict", tau::get(conj).to_str(),
					std::move(v).report());
				return std::nullopt;
			}
			return !*r.merge_take(std::move(v));
		};
		auto whole = realizability ? decide_realizable(fm) : decide_sat(fm);
		const std::optional<bool> decided = whole.has_value()
			? std::optional<bool>(whole.value()) : std::nullopt;
		r.merge(std::move(whole));
		++checks;
		// the error of the decision says why the spec has no core
		if (!decided) return pass_on_no_verdict(r);
		if (*decided) return r.with_assert_check_value(trefs{});
		// Deletion: drop cs[i] when the rest still conflicts. Monotone,
		// so what stays is subset-minimal (bar undecided sub-checks).
		for (size_t i = 0; i < cs.size() && cs.size() > 1; ) {
			trefs rest;
			for (size_t j = 0; j < cs.size(); ++j)
				if (j != i) rest.push_back(cs[j]);
			if (auto c = conflicts(rest); c && *c) {
				cs = std::move(rest);
				continue;
			}
			++i;
		}
		r.report().count("unsat_core checks", checks);
		return r.with_assert_check_value(std::move(cs));
	});
}

template <NodeType node>
result<bool> api<node>::valid(tref fm, bool started) {
	return with_budget<node>([&] {
		result<bool> r;
		// A term of type tau, a set of programs (sat above): valid asks
		// whether every program is in it, that is whether its complement
		// is empty.
		if (tau_term_of<node>(fm)) {
			TAU_TRY([[maybe_unused]] bool accepted,
				run_accepts(fm, true));
			TAU_TRY(bool every, decide_valid(fm));
			return r.with_assert_check_value(every);
		}
		// The user's input, checked here once, as written: a stream name
		// `run` refuses as the user's error is refused, and a free
		// variable, as sat refuses them.
		TAU_TRY([[maybe_unused]] bool accepted, run_accepts(fm, false));
		auto decide = [](tref e) {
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
		};
		TAU_TRY(bool v, verdict_of_tree<node>(fm, started, true, decide));
		return r.with_assert_check_value(v);
	});
}

template <NodeType node>
result<bool> api<node>::valid_spec(tref fm, bool started) {
	return with_budget<node>([&] {
		result<bool> r;
		// the user's input, checked as valid() checks it
		TAU_TRY([[maybe_unused]] bool accepted, run_accepts(fm, false));
		TAU_TRY(auto vs, verdict_of_tree<node>(fm, started, true,
			[](tref e) { return decide_valid(e); }));
		return r.with_assert_check_value(vs);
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
		TAU_TRY(auto s, api<node>::solve(fm, mode, vars));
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
			tref fixed = bind_parameters<node>(
				canonize_quantifier_ids<node>(a), r.value());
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
			put = bind_parameters<node>(
				close_free_captures<node>(put), values);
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

// The two errors of the user that `run` refuses a specification for before
// it builds a program. api::run_accepts asks the same two, so every command
// that gives a verdict on a specification refuses it with the same error.

// A stream of @p written, a specification, formula or definition as written,
// that bears a name Tau keeps for its own streams (is_reserved_stream_name):
// the interpreter would solve such an output and never write it. As
// written: simplification could fold a name away. Any stream: only the
// prefixes i and o tell an input from an output.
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

// A comparison that still needs a sample before step zero has one mark
// per occurrence and step. Keep its two bounds until the whole formula
// has been read. No mark may reach a strategy or its stream declarations.
template <NodeType node>
struct open_read_bounds {
	using tau = tree<node>;
	tref fm, written, weak, strong;
	struct choice {
		tref variable, low, high;
		std::string read;
	};
	std::vector<choice> choices;
	std::vector<zero_open_mark> reads;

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
				&& get_var_name<node>(t.first()).starts_with(zero_open_mark_prefix);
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
			low[b] = m.positive ? tau::_0(type) : tau::_1(type);
			high[b] = m.positive ? tau::_1(type) : tau::_0(type);
			choices.push_back({ b, low[b], high[b], m.read });
		}
		use_hooks_guard<node> hooks_off(false);
		weak = rewriter::replace<node>(fm, high);
		strong = rewriter::replace<node>(fm, low);
		return r.with_value();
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
		const fixpoint_trace_scope no_trace(false);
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
		TAU_TRY(bool agree, same(strong, weak));
		if (agree) return r.with_value();

		// Vary one read with all other comparisons shared by both
		// formulas. Each shared comparison keeps one free truth value
		// on the trace, even if it occurs under a temporal operator.
		std::map<std::string, bool> matters;
		for (const auto& m : reads) matters[m.read] = true;
		if (matters.size() > 1) {
			std::set<std::string> used;
			for (tref v : tau::get(fm).select_top(is_io_var<node>))
				used.insert(get_var_name<node>(v));
			subtree_map<node, tref> shared;
			size_t next = 0;
			for (const auto& c : choices) {
				std::string name;
				do name = "o_choice_" + std::to_string(next++);
				while (used.contains(name) || is_declared_stream<node>(name));
				shared[c.variable] = build_out_var_at_n<node>(name, 0,
					tau::get(c.variable).get_ba_type());
			}
			for (auto& [read, matters_here] : matters) {
				tref lo, hi;
				{
					use_hooks_guard<node> hooks_off(false);
					auto low = shared, high = shared;
					for (const auto& c : choices) if (c.read == read) {
						low[c.variable] = c.low;
						high[c.variable] = c.high;
					}
					lo = rewriter::replace<node>(fm, low);
					hi = rewriter::replace<node>(fm, high);
				}
				TAU_TRY(bool unchanged, same(lo, hi));
				matters_here = !unchanged;
			}
		}
		std::vector<std::string> names;
		long long deepest = 0;
		for (const auto& m : reads) if (matters.at(m.read)) {
			names.push_back(m.read + " at step " + std::to_string(m.step));
			deepest = std::max(deepest, m.lookback);
		}
		std::string text;
		for (size_t i = 0; i < names.size(); ++i)
			text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
		return r.with_error(code::unsupported_operation, (names.size() == 1
			? "the read " + text + " is a read before step 0"
			: "the reads " + text + " are reads before step 0")
			+ ", and the formula can depend on "
			+ (names.size() == 1 ? "it" : "them") + " there: every "
			"statement starts at step 0, and a stream has no value "
			"before it. " + cover_read_advice<node>(written, deepest));
	}
};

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
		const marking_scope marked(by);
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
	TAU_TRY_VOID(bounds.check());
	return r.with_value(bounds.weak);
}

// What @p decide says of the specification @p read gives, started at step 0
// (read_with_bounds): with @p validity whether it holds on every trace, else whether it
// can be met. What holds in the strongest reading holds in each, and what cannot be met
// in the weakest one can be met in none. Any other verdict stands when no read before
// step 0 matters.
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
	if (v != validity) { TAU_TRY_VOID(bounds.check()); }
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

template <NodeType node, typename F>
result<bool> verdict_of_tree(tref fm, bool started, bool validity, F&& decide) {
	if (started) return decide(fm);
	return verdict_from_zero<node>(validity,
		[&] { return decision_input<node>(fm, false); },
		[&] { return fm; }, decide);
}

template <NodeType node>
result<tref> read_run_spec(tau_spec<node>& spec) {
	spec.keep_as_written();
	spec.check_spec_time(check_spec_time<node>);
	return read_run_spec<node>([&] { return spec.get(); },
		[&] { return spec.as_written(); });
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
	const tref read = tau::get(fm).find_top_until(reads_time, [](tref n) {
		return is_temporal_quantifier<node>(n)
			|| tau::get(n).is(tau::ba_constant)
			|| tau::get(n).is(tau::ref);
	});
	if (read) {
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
		// The specification as the caller gave it, before the hooks
		// rebuild it: the values of its uninterpreted constants
		// are chosen from this text, and a `{ }` block that reads one is
		// still in it (constant_choice_texts).
		constant_choice_text_scope<node> choice_text(spec);
		// Before the hooks rewrite the time constraints the user wrote.
		warn_dead_time_constraints<node>(spec, r);
		warn_next_operator_names<node>(spec, r);
		TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(spec));
		// the parse warned about a formula with a future operator
		// (warn_implicit_always_of_input)
		if (!tau::get(spec).find_top(is_future_temporal_quantifier<node>))
			warn_implicit_always<node>(spec, r);
		if (auto names = spec_free_variables<node>(spec); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names));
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
		tref written = spec.main();
		if (!written) {
			TAU_TRY(written, read_run_spec<node>(spec));
		}
		tref whole = written;
		if (spec.main()) {
			if (!spec.added_definitions().empty())
				whole = tau::get(tau::spec, tau::get(tau::definitions,
					spec.added_definitions()), tau::get(tau::main, written));
			TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(whole));
		}
		warn_dead_time_constraints<node>(written, r);
		warn_next_operator_names<node>(written, r);
		warn_implicit_always<node>(written, r);
		if (auto names = spec_free_variables<node>(whole); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names));
		// The values of the uninterpreted constants are chosen from the
		// specification as written, and a `{ }` block that reads one is
		// still in it: a specification file and the string entry reach
		// here with nothing folded yet (constant_choice_texts). A caller
		// that has the text itself (the REPL's run) gave it already.
		constant_choice_text_scope<node> choice_text(written);
		// The input in full: a parsed spec is its whole tree, definitions
		// included; an assembled one (the REPL's, the self-check's) is its
		// main formula and the definitions added to it.
		TAU_TRY([[maybe_unused]] bool named,
			reserved_stream_refusal<node>(written));
		for (tref def : spec.added_definitions()) {
			TAU_TRY([[maybe_unused]] bool def_named,
				reserved_stream_refusal<node>(def));
		}
		tref built = written;
		if (spec.main()) {
			spec.keep_as_written();
			TAU_TRY(built, spec.get());
		}
		// A parsed main starts in the parser. A main supplied by add()
		// starts here unless its command has already started it.
		TAU_TRY(built, run_tree<node>(built, started || !spec.main()));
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
		// A spec whose main came from add() has no tree as written.
		if (r.has_value() && early_time_warnings_on())
			if (tref aw = spec.as_written(); aw)
				if (auto w = early_time_warning<node>(aw); !w.empty())
					r.warning(w);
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
	if (!normal_form) {
		if (auto names = spec_free_variables<node>(spec); !names.empty())
			return r.with_error(code::invalid_argument,
				spec_free_variables_message(names, true,
					is_over_time<node>(spec)));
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
