// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_options.h
 * @brief The core option set of the tau library: one spec per engine limit
 * and flag that an api setter owns, the codecs of the fields whose type is
 * no option kind, the hook that runs after a write by name, and the
 * binding of each option to its field.
 *
 * api.tmpl.h includes this file after every limit is declared, and
 * `tau_init()` declares the set and binds it. A program then loads the
 * environment with `options().load_env("TAU_")`.
 */

#ifndef __IDNI__TAU__TAU_OPTIONS_H__
#define __IDNI__TAU__TAU_OPTIONS_H__

#include <array>
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "utility/options.h"
#include "tau_diagnostics.h"
#include "option_codecs.h"
#include "output_preferences.h"

namespace idni::tau_lang {

/// A `double` field as a text option.
struct real_codec {
	std::string_view name;
	option_value to_value(double d) const {
		char buf[64];
		auto [end, ec] = std::to_chars(buf, buf + sizeof buf, d);
		return std::string(buf, ec == std::errc{} ? end : buf);
	}
	result<double> from_value(const option_value& v) const {
		result<double> r;
		const std::string* text =
			idni::detail::option_text_of(v, r.report());
		if (!text) return r;
		// libc++ has no std::from_chars for a floating type
		const char* first = text->c_str();
		char* end = nullptr;
		errno = 0;
		const double d = std::strtod(first, &end);
		if (text->empty() || errno == ERANGE
			|| end != first + text->size() || !std::isfinite(d))
			return option_bad_value(r, name, *text);
		return r.with_value(d);
	}
};

/// The algorithm word of `ltl-alg`, checked against the words
/// @ref ltl_algorithm_name accepts. A, B and D are stored in upper case,
/// so `get` shows the word the router reads.
struct ltl_algorithm_codec {
	option_value to_value(const std::string& alg) const { return alg; }
	result<std::string> from_value(const option_value& v) const {
		result<std::string> r;
		const std::string* text =
			idni::detail::option_text_of(v, r.report());
		if (!text) return r;
		auto alg = ltl_algorithm_name(*text);
		if (!alg) return option_bad_value(r, "ltl-alg", *text);
		return r.with_value(alg->empty() ? std::string("auto") : *alg);
	}
};

/// `output-prefer`: `stream=value` entries separated by commas, stored
/// with the blanks around names and values removed.
struct output_prefer_codec {
	option_value to_value(const std::string& text) const { return text; }
	result<std::string> from_value(const option_value& v) const {
		result<std::string> r;
		const std::string* text =
			idni::detail::option_text_of(v, r.report());
		if (!text) return r;
		std::string bad;
		auto prefs = parse_output_preferences(*text, &bad);
		if (!prefs) return option_bad_value(r, "output-prefer", bad);
		std::string joined;
		for (const auto& p : *prefs)
			joined += (joined.empty() ? "" : ",") + p.stream + "="
				+ p.value;
		return r.with_value(joined);
	}
};

/// The engine limits and flags of the library. The defaults of the
/// interpreter fields are written out: those fields exist per node type.
inline const option_set tau_core_option_set{ {
	// solver
	{ "block-max-splits", "solver",
		zero_is_unlimited_codec{}.to_value(block_boole_max_splits),
		"cap per-block Boole-decomposition splits in anti-prenexing "
		"(0 = unlimited)" },
	{ "block-max-rounds", "solver",
		zero_is_unlimited_codec{}.to_value(block_max_rounds),
		"cap anti-prenexing quantifier-block driver rounds "
		"(0 = unlimited)" },
	{ "cqe-max-clauses", "solver",
		zero_is_unlimited_codec{}.to_value(cqe_max_clauses),
		"cap the DNF clauses complete quantifier elimination may "
		"distribute one scope into (0 = unlimited)" },
	{ "lgrs-max-vars", "solver",
		zero_is_unlimited_codec{}.to_value(lgrs_max_vars),
		"hand a pure-equality bitvector system with more distinct "
		"variables than this to the solver instead of solving it "
		"algebraically per width (0 = unlimited)" },
	{ "max-fixpoint-steps", "solver", std::size_t{ max_fixpoint_steps },
		"cap temporal-normalization fixpoint steps (0 = unlimited)" },
	{ "max-flag-search-steps", "solver",
		std::size_t{ max_flag_search_steps },
		"cap the eventual-flag search past the flag boundary; a "
		"give-up reports an error, not a verdict (0 = unlimited)" },
	{ "block-squeeze-cap", "solver", std::size_t{ block_squeeze_cap },
		"skip block squeezing above this operand-set size "
		"(0 = unlimited)" },
	{ "max-simplify-rounds", "solver", std::size_t{ max_simplify_rounds },
		"cap bitvector simplification rewrite rounds (0 = unlimited)" },
	{ "max-def-passes", "solver", std::size_t{ max_def_passes },
		"cap definition-expansion passes (0 = unlimited)" },
	{ "max-probe-steps", "solver", std::size_t{ max_probe_steps },
		"cap the untyped saturation probe over a residual recurrence "
		"reference (0 = unlimited)" },
	{ "max-enum-steps", "solver", std::size_t{ max_enum_steps },
		"cap recurrence-relation enumeration steps (0 = unlimited)" },
	{ "max-rewrite-rounds", "solver", std::size_t{ max_rewrite_rounds },
		"cap rewrite-to-fixpoint rounds (0 = unlimited)" },
	{ "max-constant-size", "solver", std::size_t{ max_constant_size },
		"largest region of fresh values, in tree nodes, a run keeps "
		"across steps (0 = unlimited)" },
	{ "lean-decide-crosscheck", "solver", false,
		"re-decide the lean constant tests through the full "
		"normalization and report a disagreement" },
	// ltl
	{ "max-consistency-subsets", "ltl",
		std::size_t{ max_consistency_subsets_param },
		"cap k-ary consistency subset checks per atom group "
		"(0 = unlimited)" },
	{ "max-cover-products", "ltl", std::size_t{ max_cover_products_param },
		"cap the ABA oracle's mixed-type coverage expansion "
		"(0 = unlimited)" },
	{ "ltl-timeout", "ltl", std::size_t{ ltl_timeout_sec_param },
		"wall-clock cap in seconds on each ltlsynt call and each data "
		"game (0 = no watchdog)" },
	{ "ltl-alg", "ltl", std::string("auto"),
		"omcat synthesis algorithm: A, B, D or auto" },
	{ "ltl-qe-max-vars", "ltl", std::size_t{ ltl_qe_max_vars_param },
		"free-variable cap of the omcat QE fast path; above 2 is not "
		"sound (0 = off)" },
	{ "ltl-hoa-max-states", "ltl", std::size_t{ ltl_hoa_max_states_param },
		"largest state count accepted from an ltlsynt HOA strategy "
		"(0 = unlimited)" },
	{ "ltl-ctl-star-tableau-max-states", "ltl",
		std::size_t{ ltl_ctl_star_tableau_max_states_param },
		"cap the states of the tableau that decides a CTL* E asked at "
		"several steps; past it an unrealizable answer is unknown "
		"(0 = unlimited)" },
	{ "ltl-guard-max-cubes", "ltl",
		std::size_t{ ltl_guard_max_cubes_param },
		"cap the DNF cubes a HOA guard may expand into in the "
		"Algorithm D game (0 = unlimited)" },
	{ "ltl-refinement-rounds", "ltl",
		std::size_t{ ltl_max_refinement_rounds_param },
		"cap the ABA-oracle refinement rounds of a realizability check; "
		"the cap answers UNKNOWN (0 = unlimited)" },
	{ "ltl-self-check-steps", "ltl",
		std::size_t{ ltl_self_check_steps_param },
		"steps of the run that checks a realizable verdict of the LTL "
		"pipeline; a violated clause answers UNKNOWN (0 = no check)" },
	{ "ltl-self-check-max-game-states", "ltl",
		std::size_t{ ltl_self_check_max_game_states_param },
		"states of the game above which the self-check of a realizable "
		"verdict is skipped (0 = unlimited)" },
	{ "ltl-compositional", "ltl", bool{ ltl_compositional_param },
		"decide and run the parts of a conjunction that share no output "
		"each for itself (off by default)" },
	{ "overflow-warnings", "ltl", bool{ overflow_warnings_param },
		"warn after a realizability check where a run reaches an "
		"operation without an exact value: a division by 0, and with "
		"bv-widening a subtraction below 0 or a shift that loses bits "
		"(on by default)" },
	{ "ltl-data-fixpoint-rounds", "ltl",
		std::size_t{ ltl_data_fixpoint_rounds_param },
		"cap the rounds of one data fixpoint (a strategy checked "
		"against the data, a data game over formulas); the cap answers "
		"UNKNOWN (at most 4096, 0 = 4096)" },
	{ "ltl-window-max-paths", "ltl",
		std::size_t{ ltl_window_max_paths_param },
		"cap the strategy paths the multi-step window oracle examines "
		"per check (0 = unlimited)" },
	{ "ltl-closed-regions-timeout", "ltl",
		std::size_t{ ltl_closed_regions_timeout_param },
		"cap in seconds the data game's attempt on regions that keep "
		"their quantifiers, all its questions together, each at most a "
		"quarter of it (0 = no such attempt)" },
	{ "ltl-data-game-max-nodes", "ltl",
		std::size_t{ ltl_data_game_max_nodes_param },
		"cap the live nodes of the BDD of a data game over codes; a full "
		"table leaves the game undecided (0 = unlimited)" },
	{ "ltl-data-game-max-memo", "ltl",
		std::size_t{ ltl_data_game_max_memo_param },
		"cap the operation memo entries of the BDD of a data game over "
		"codes; a full memo is emptied (0 = unlimited)" },
	{ "ltl-data-game-max-combinations", "ltl",
		std::size_t{ ltl_data_game_max_combinations_param },
		"cap the value combinations the data game tabulates for one "
		"comparison its circuits do not encode (0 = unlimited)" },
	{ "ltl-max-observations", "ltl",
		std::size_t{ ltl_max_observations_param },
		"cap the observation props whose impossible joint values the "
		"synthesis skeleton assumes away (at most 30, 0 = 30)" },
	{ "ltl-mealy-max-states", "ltl",
		std::size_t{ data_game_mealy_max_states },
		"most states of the Mealy view a data-game strategy is played "
		"through (0 = no view)" },
	{ "ltl-mealy-max-edges", "ltl", std::size_t{ data_game_mealy_max_edges },
		"most edges of the Mealy view a data-game strategy is played "
		"through (0 = no view)" },
	{ "ltl-witness", "ltl", false,
		"on UNREALIZABLE, print the environment's winning strategy "
		"(HOA) to stderr" },
	{ "ltl-export-strategy", "ltl", std::string(),
		"print the winning strategy to stderr: hoa or dot "
		"(empty = off)" },
	{ "ltl-export-strategy-file", "ltl", std::string(),
		"also write the winning strategy (HOA) to this file "
		"(empty = off)" },
	{ "phi-delta-crosscheck", "ltl", false,
		"compare the closed form of Phi_Delta against the solver on "
		"matching shapes and log a disagreement" },
	{ "spot-bin", "ltl", std::string(),
		"directory searched for ltlsynt, autfilt, ltlfilt and ltl2tgba before "
		"PATH (empty = off)" },
	{ "ltl-simplification", "ltl", std::string(),
		"ltlsynt --simplify: no, bisim, bwoa, sat, bisim-sat or "
		"bwoa-sat; none means no (empty = the ltlsynt default)" },
	{ "ltl-synth-algo", "ltl", std::string(),
		"ltlsynt --algo of a verdict: sd, ds, ps, lar, lar.old or acd; "
		"the data game tries it first (empty = the ltlsynt default)" },
	{ "ltl-decompose", "ltl", std::string(),
		"ltlsynt --decompose of a verdict: yes or no "
		"(empty = the ltlsynt default)" },
	{ "ltl-minimize-strategy", "ltl", false,
		"merge the bisimilar states of each strategy ltlsynt returns" },
	{ "ltl-verify-strategy", "ltl", false,
		"check each strategy ltlsynt returns against its formula, and "
		"ask its other constructions when it does not satisfy it" },
	{ "ltl-strategy-max-states", "ltl",
		std::size_t{ ltl_strategy_max_states_param },
		"most states of a strategy; above it ltlsynt is asked again with "
		"--simplify=bwoa-sat, and a strategy still above it answers "
		"UNKNOWN (0 = no bound)" },
	{ "ltl-fixed-step-split-max-bits", "ltl",
		std::size_t{ ltl_fixed_step_split_max_bits_param },
		"widest bitvector whose later fixed step, compared with step t "
		"under since or trigger, is split into its values; a wider one "
		"answers UNKNOWN (0 = never split, at most 16)" },
	{ "ltl-max-game-aps", "ltl",
		std::size_t{ ltl_max_game_aps_param },
		"most atomic propositions of the product game of Algorithm D "
		"(ltl-alg D and the qlt semantic revision); a larger game answers "
		"UNKNOWN (at most 30, 0 = 30)" },
	{ "ltl-semantics", "ltl", std::string("infinite"),
		"read a temporal formula over infinite traces or over the "
		"finite traces of LTLf, whose end the system chooses: "
		"infinite or finite" },
	{ "ltl-parameters", "ltl", std::string("existential"),
		"read the uninterpreted constants of a program-set expression "
		"as values the program chooses once (existential) or as values "
		"the expression must admit every one of, which the program may "
		"read (universal)" },
	{ "ltl-propositions", "ltl", std::string("hybrid"),
		"what one proposition of an LTL skeleton stands for: a "
		"comparison over a stream, a data subformula, or a data "
		"subformula split into its comparisons when another proposition "
		"holds one of them: atoms, subformulas or hybrid" },
	{ "gr1-route", "ltl", std::string("auto"),
		"decide GR(1)-shaped specifications with tau's own fixpoints: "
		"auto (fall back to ltlsynt), native (never ltlsynt), off" },
	{ "gr1-implication", "ltl", std::string("plain"),
		"meaning of A -> G for GR(1): plain implication, or the strict "
		"one of GR(1) tools (keep G's safety until A's breaks)" },
	{ "gr1-timeout", "ltl", std::size_t{ gr1_timeout_param },
		"seconds the GR(1) fixpoints may take for one game; past them "
		"gr1-route auto falls back to ltlsynt (0 = unlimited)" },
	// gc
	{ "gc-min-size", "gc", std::size_t{ 256 },
		"tree-node count floor before gc may trigger" },
	{ "gc-growth-factor", "gc", std::string("1.5"),
		"gc triggers when node count grows by this factor since last "
		"sweep (<= 0 disables the growth-triggered sweeps)" },
	// run
	{ "preprocessing", "run", bool{ preprocessing },
		"BA preprocessing, e.g. bv predicate blasting" },
	{ "pwr-semantic", "run", bool{ pwr_semantic_fallback },
		"enable the semantic (winning-region) fallback of the temporal "
		"pointwise revision" },
	{ "step-definitional-propagation", "run", true,
		"propagate the constants a step formula determines before its "
		"paths are enumerated" },
	{ "spec-size-warn", "run", std::size_t{ 0 },
		"warn when an updated specification exceeds this many "
		"characters (0 = off)" },
	{ "output-prefer", "run", std::string(),
		"soft output preferences of each step, stream=value or "
		"stream=prev, comma separated, first strongest (empty = none)" },
	{ "max-revision-alts", "run", std::size_t{ 0 },
		"cap the revision alternatives kept per specification part, "
		"dropping middle preference tiers (0 = unlimited)" },
	{ "cache-bound", "run", std::size_t{ cache_bound },
		"bound the string-keyed synthesis caches, FIFO eviction "
		"(0 = unbounded)" },
	{ "tref-budget", "run", std::size_t{ tref_budget_param },
		"cap the live interned tree nodes; an api call that starts "
		"with the store at or above the cap fails instead of running "
		"(0 = unlimited)" },
	{ "tref-budget-soft", "run",
		std::size_t{ tref_budget_soft_param },
		"percentage of --tref-budget at which a sweep is forced "
		"regardless of the gc growth trigger" },
	{ "compile-max-table-edges", "run",
		std::size_t{ compile_max_table_edges },
		"most edges of a Mealy view gen/compile carries as a table "
		"instead of solving as the program runs (0 = none)" },
	{ "compile-build-timeout", "run", std::size_t{ compile_build_timeout },
		"seconds the cmake build of compile may take before it is "
		"stopped (0 = no timeout)" },
	{ "bf-dependence-max-nodes", "run",
		std::size_t{ bf_dependence_max_nodes },
		"cap the BDD nodes built to tell whether a Boolean function "
		"depends on a variable (0 = unlimited)" },
	{ "log-max-nodes", "run", std::size_t{ log_max_nodes },
		"most nodes of a formula a debug or trace line prints; a larger "
		"one prints as its size (0 = unlimited)" },
} };

namespace api_detail {
template <NodeType node> uint64_t semantic_options_fingerprint();
}

/// The semantic fingerprint after the last option write. A hook runs after
/// its write only, so this is what it compares against.
template <NodeType node>
inline uint64_t semantic_options_seen = 0;

/// The hook of every core option: what `option_change_guard` does around
/// an api setter, for a write by name.
template <NodeType node>
void clear_caches_on_semantic_change() {
	const uint64_t now = api_detail::semantic_options_fingerprint<node>();
	if (now != semantic_options_seen<node>) tree<node>::clear_caches();
	semantic_options_seen<node> = now;
}

/// Binds every option of @ref tau_core_option_set to its field.
template <NodeType node>
result<void> bind_core_options(options_repository& repo) {
	result<void> r;
	using interp = interpreter<node>;
	const option_hook hook = clear_caches_on_semantic_change<node>;
	semantic_options_seen<node> =
		api_detail::semantic_options_fingerprint<node>();
	TAU_TRY_VOID(repo.bind("block-max-splits", block_boole_max_splits,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("block-max-rounds", block_max_rounds,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("cqe-max-clauses", cqe_max_clauses,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("lgrs-max-vars", lgrs_max_vars,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("max-fixpoint-steps", max_fixpoint_steps, hook));
	TAU_TRY_VOID(repo.bind("max-flag-search-steps", max_flag_search_steps,
		hook));
	TAU_TRY_VOID(repo.bind("block-squeeze-cap", block_squeeze_cap, hook));
	TAU_TRY_VOID(repo.bind("max-simplify-rounds", max_simplify_rounds,
		hook));
	TAU_TRY_VOID(repo.bind("max-def-passes", max_def_passes, hook));
	TAU_TRY_VOID(repo.bind("max-probe-steps", max_probe_steps, hook));
	TAU_TRY_VOID(repo.bind("max-enum-steps", max_enum_steps, hook));
	TAU_TRY_VOID(repo.bind("max-rewrite-rounds", max_rewrite_rounds, hook));
	TAU_TRY_VOID(repo.bind("max-constant-size", max_constant_size, hook));
	TAU_TRY_VOID(repo.bind("lean-decide-crosscheck",
		lean_decide_crosscheck_param, hook));
	TAU_TRY_VOID(repo.bind("max-consistency-subsets",
		max_consistency_subsets_param, hook));
	TAU_TRY_VOID(repo.bind("max-cover-products", max_cover_products_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-timeout", ltl_timeout_sec_param,
		capped_count_codec{ ltl_timeout_sec_max }, hook));
	TAU_TRY_VOID(repo.bind("ltl-alg", ltl_algorithm_param,
		ltl_algorithm_codec{}, hook));
	TAU_TRY_VOID(repo.bind("ltl-qe-max-vars", ltl_qe_max_vars_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-hoa-max-states", ltl_hoa_max_states_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-ctl-star-tableau-max-states",
		ltl_ctl_star_tableau_max_states_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-guard-max-cubes", ltl_guard_max_cubes_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-refinement-rounds",
		ltl_max_refinement_rounds_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-self-check-steps",
		ltl_self_check_steps_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-self-check-max-game-states",
		ltl_self_check_max_game_states_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-compositional", ltl_compositional_param,
		hook));
	TAU_TRY_VOID(repo.bind("overflow-warnings", overflow_warnings_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-data-fixpoint-rounds",
		ltl_data_fixpoint_rounds_param,
		capped_count_codec{ ltl_data_fixpoint_rounds_hard, true },
		hook));
	TAU_TRY_VOID(repo.bind("ltl-window-max-paths",
		ltl_window_max_paths_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-closed-regions-timeout",
		ltl_closed_regions_timeout_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-data-game-max-nodes",
		ltl_data_game_max_nodes_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-data-game-max-memo",
		ltl_data_game_max_memo_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-data-game-max-combinations",
		ltl_data_game_max_combinations_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-max-observations",
		ltl_max_observations_param,
		capped_count_codec{ ltl_max_observations_hard, true }, hook));
	TAU_TRY_VOID(repo.bind("ltl-mealy-max-states",
		data_game_mealy_max_states, hook));
	TAU_TRY_VOID(repo.bind("ltl-mealy-max-edges", data_game_mealy_max_edges,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-witness", ltl_witness_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-export-strategy", ltl_export_strategy_param,
		word_set_codec{ "ltl-export-strategy", { "hoa", "dot" } }, hook));
	TAU_TRY_VOID(repo.bind("ltl-export-strategy-file",
		ltl_export_strategy_file_param, hook));
	TAU_TRY_VOID(repo.bind("phi-delta-crosscheck",
		phi_delta_crosscheck_param, hook));
	TAU_TRY_VOID(repo.bind("spot-bin", spot_bin_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-simplification", ltl_simplification_param,
		word_set_codec{ "ltl-simplification", { "no", "bisim", "bwoa",
			"sat", "bisim-sat", "bwoa-sat" } }, hook));
	TAU_TRY_VOID(repo.bind("ltl-synth-algo", ltl_synth_algo_param,
		word_set_codec{ "ltl-synth-algo", { "sd", "ds", "ps", "lar",
			"lar.old", "acd" } }, hook));
	TAU_TRY_VOID(repo.bind("ltl-decompose", ltl_decompose_param,
		word_set_codec{ "ltl-decompose", { "yes", "no" } }, hook));
	TAU_TRY_VOID(repo.bind("ltl-minimize-strategy",
		ltl_minimize_strategy_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-verify-strategy",
		ltl_verify_strategy_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-strategy-max-states",
		ltl_strategy_max_states_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-fixed-step-split-max-bits",
		ltl_fixed_step_split_max_bits_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-max-game-aps", ltl_max_game_aps_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-semantics", ltl_semantics_param,
		word_set_codec{ "ltl-semantics", { "infinite", "finite" } },
		hook));
	TAU_TRY_VOID(repo.bind("ltl-parameters", ltl_parameters_param,
		word_set_codec{ "ltl-parameters", { "existential", "universal" } },
		hook));
	TAU_TRY_VOID(repo.bind("ltl-propositions", ltl_propositions_param,
		word_set_codec{ "ltl-propositions",
			{ "atoms", "subformulas", "hybrid" } },
		hook));
	TAU_TRY_VOID(repo.bind("gr1-route", gr1_route_param,
		word_set_codec{ "gr1-route", { "auto", "native", "off" } },
		hook));
	TAU_TRY_VOID(repo.bind("gr1-implication", gr1_implication_param,
		word_set_codec{ "gr1-implication", { "plain", "strict" } },
		hook));
	TAU_TRY_VOID(repo.bind("gr1-timeout", gr1_timeout_param, hook));
	TAU_TRY_VOID(repo.bind("gc-min-size", interp::gc_min_size, hook));
	TAU_TRY_VOID(repo.bind("gc-growth-factor", interp::gc_growth_factor,
		real_codec{ "gc-growth-factor" }, hook));
	TAU_TRY_VOID(repo.bind("preprocessing", preprocessing, hook));
	TAU_TRY_VOID(repo.bind("pwr-semantic", pwr_semantic_fallback, hook));
	TAU_TRY_VOID(repo.bind("step-definitional-propagation",
		interp::definitional_propagation, hook));
	TAU_TRY_VOID(repo.bind("spec-size-warn", interp::spec_size_warn_threshold,
		hook));
	TAU_TRY_VOID(repo.bind("output-prefer", output_prefer_param,
		output_prefer_codec{}, hook));
	TAU_TRY_VOID(repo.bind("max-revision-alts", interp::max_revision_alts,
		hook));
	TAU_TRY_VOID(repo.bind("cache-bound", cache_bound, hook));
	TAU_TRY_VOID(repo.bind("tref-budget", tref_budget_param, hook));
	TAU_TRY_VOID(repo.bind("tref-budget-soft", tref_budget_soft_param, hook));
	TAU_TRY_VOID(repo.bind("compile-max-table-edges", compile_max_table_edges,
		hook));
	TAU_TRY_VOID(repo.bind("compile-build-timeout", compile_build_timeout,
		hook));
	TAU_TRY_VOID(repo.bind("bf-dependence-max-nodes",
		bf_dependence_max_nodes, hook));
	TAU_TRY_VOID(repo.bind("log-max-nodes", log_max_nodes, hook));
	return r;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_OPTIONS_H__
