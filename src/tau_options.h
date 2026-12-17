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
#include "global_limits.h"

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
		// the refusal names the words the option takes
		if (!alg) return r.with_error(code::invalid_argument,
			parser_strings::messages::option_bad_value,
			{ { label::name, "ltl-alg" }, { label::value, *text },
				{ label::expected, "A|B|D|auto" } });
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
	// limits
	{ "time-limit", "limits", std::size_t{ time_limit_param },
		"seconds a command may take; past them it answers that its time "
		"limit is reached (0 = none)" },
	{ "memory-limit", "limits", std::size_t{ memory_limit_param },
		"megabytes a command may add to what tau holds, the processes "
		"it runs counted whole; past them it answers that its memory "
		"limit is reached (0 = none)" },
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
	{ "block-squeeze-cap", "solver", std::size_t{ block_squeeze_cap },
		"skip block squeezing above this operand-set size "
		"(0 = unlimited)" },
	{ "max-simplify-rounds", "solver", std::size_t{ max_simplify_rounds },
		"cap bitvector simplification rewrite rounds (0 = unlimited)" },
	{ "max-def-passes", "solver", std::size_t{ max_def_passes },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-probe-steps", "solver", std::size_t{ max_probe_steps },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-enum-steps", "solver", std::size_t{ max_enum_steps },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-rewrite-rounds", "solver", std::size_t{ max_rewrite_rounds },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-constant-size", "solver", std::size_t{ max_constant_size },
		"largest region of fresh values, in tree nodes, a run keeps "
		"across steps (0 = unlimited)" },
	{ "lean-decide-crosscheck", "solver", false,
		"re-decide the lean constant tests through the full "
		"normalization and report a disagreement" },
	// ltl
	{ "max-consistency-subsets", "ltl",
		std::size_t{ max_consistency_subsets_param },
		"no effect: the k-ary consistency subset checks per atom group "
		"are not capped; only the time or memory limit stops them" },
	{ "max-cover-products", "ltl", std::size_t{ max_cover_products_param },
		"no effect: the ABA oracle's mixed-type coverage expansion is "
		"not capped; only the time or memory limit stops it" },
	{ "ltl-alg", "ltl", std::string("auto"),
		"DEPRECATED, to be removed: auto is the default routing; A and B "
		"have no effect, and D asks the data game first, then the default "
		"routing" },
	{ "ltl-hoa-max-states", "ltl", std::size_t{ ltl_hoa_max_states_param },
		"no effect: a garbled state count of an ltlsynt HOA is one above "
		"the length of its text" },
	{ "ltl-ctl-star-tableau-max-states", "ltl",
		std::size_t{ ltl_ctl_star_tableau_max_states_param },
		"cap the states of the tableau that decides a CTL* E asked at "
		"several steps; past it an unrealizable answer is unknown "
		"(0 = unlimited)" },
	{ "ltl-refinement-rounds", "ltl",
		std::size_t{ ltl_max_refinement_rounds_param },
		"no effect: the ABA-oracle refinement of a realizability check "
		"is not capped; only the time or memory limit stops it" },
	{ "ltl-self-check-steps", "ltl",
		std::size_t{ ltl_self_check_steps_param },
		"steps of the run of the program that checks a realizable or "
		"satisfiable verdict; a violated clause, a run that stops before "
		"them, or a program that cannot be built is an internal error, "
		"but for a verdict decided on the parts that share no output, "
		"whose whole program run refuses: then the program of "
		"each part is run, and the verdict stands with a warning; "
		"a formula that looks back as many steps or more is not checked, "
		"with a warning (0 = no check)" },
	{ "ltl-compositional", "ltl", bool{ ltl_compositional_param },
		"decide and run the parts of a conjunction that share no output "
		"each for itself (off by default)" },
	{ "overflow-warnings", "ltl", bool{ overflow_warnings_param },
		"warn after a realizability check where a run reaches an "
		"operation without an exact value: a division by 0, and with "
		"bv-widening a subtraction below 0 or a shift that loses bits "
		"(on by default)" },
	{ "ltl-window-max-paths", "ltl",
		std::size_t{ ltl_window_max_paths_param },
		"no effect: the strategy paths the multi-step window oracle "
		"examines per check are not capped" },
	{ "ltl-max-observations", "ltl",
		std::size_t{ ltl_max_observations_param },
		"no effect: the observation props whose impossible joint values "
		"the synthesis skeleton assumes away are not capped; only the "
		"time or memory limit stops it" },
	{ "ltl-mealy-max-states", "ltl",
		std::size_t{ data_game_mealy_max_states },
		"no effect: the Mealy view of a program's strategy is not "
		"bounded; only the memory or time limit stops it" },
	{ "ltl-mealy-max-edges", "ltl", std::size_t{ data_game_mealy_max_edges },
		"no effect: the Mealy view of a program's strategy is not "
		"bounded; only the memory or time limit stops it" },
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
		"no effect: the closed form of Phi_Delta it compared against the "
		"solver is removed" },
	{ "spot-bin", "ltl", std::string(),
		"directory searched for ltlsynt, autfilt, ltlfilt and ltl2tgba before "
		"PATH (empty = off)" },
	{ "ltl-simplification", "ltl", std::string(),
		"ltlsynt --simplify: no, bisim, bwoa, sat, bisim-sat or "
		"bwoa-sat; none means no (empty = the ltlsynt default)" },
	{ "ltl-synth-algo", "ltl", std::string(),
		"ltlsynt --algo of a verdict: ds, ps, lar, lar.old or acd (sd is "
		"asked as acd); the data game tries it first (empty = the ltlsynt "
		"default)" },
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
		"--simplify=bwoa-sat, and a strategy still above it is used, with "
		"a warning (0 = no bound)" },
	{ "ltl-fixed-step-split-max-bits", "ltl",
		std::size_t{ ltl_fixed_step_split_max_bits_param },
		"over finite traces only: widest bitvector whose later fixed "
		"step, compared with step t inside since or trigger, is split "
		"into its values; a wider one, and any other type, reads a held "
		"copy there, as every fixed step does over infinite traces (0 = "
		"never split, at most "
		+ std::to_string(ltl_fixed_step_split_bits_cap) + ")" },
	{ "ltl-max-game-aps", "ltl",
		std::size_t{ ltl_max_game_aps_param },
		"most atomic propositions of the product game of the deprecated "
		"qlt semantic revision of pwr-semantic; a larger game answers "
		"UNKNOWN (at most 30, 0 = 30)" },
	{ "ltl-semantics", "ltl", std::string("infinite"),
		"read a temporal formula over infinite traces or over the "
		"finite traces of LTLf, whose end the system chooses: "
		"infinite or finite" },
	{ "ltl-propositions", "ltl", std::string("hybrid"),
		"what one proposition of an LTL skeleton stands for: a "
		"comparison over a stream, a data subformula, or a data "
		"subformula split into its comparisons when another proposition "
		"holds one of them: atoms, subformulas or hybrid" },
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
		"DEPRECATED, to be removed (the default fast-mode revision is "
		"the supported one): enable the semantic (winning-region) "
		"fallback of the temporal pointwise revision" },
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
	{ "revision-history-steps", "run", std::size_t{ 32 },
		"played steps a run keeps for its revisions; an update that "
		"reads an older step performs no update (0 = every step)" },
	{ "cache-bound", "run", std::size_t{ cache_bound },
		"bound the synthesis caches and the verdict memos keyed on a "
		"start time, FIFO eviction (0 = unbounded)" },
	{ "tref-budget", "run", std::size_t{ tref_budget_param },
		"cap the live interned tree nodes; an api call that starts "
		"with the store at or above the cap fails instead of running "
		"(0 = unlimited)" },
	{ "tref-budget-soft", "run",
		std::size_t{ tref_budget_soft_param },
		"percentage of --tref-budget at which a sweep is forced "
		"regardless of the gc growth trigger (1 to 100)" },
	{ "compile-max-table-edges", "run",
		std::size_t{ compile_max_table_edges },
		"most edges of a Mealy view gen/compile carries as a table "
		"instead of solving as the program runs (0 = none)" },
	{ "compile-build-timeout", "run", std::size_t{ compile_build_timeout },
		"no effect: the cmake build of compile is not bounded by a "
		"timeout of its own; only the time or memory limit stops it" },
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
	TAU_TRY_VOID(repo.bind("time-limit", time_limit_param,
		capped_count_codec{ time_limit_max }, hook));
	TAU_TRY_VOID(repo.bind("memory-limit", memory_limit_param,
		capped_count_codec{ memory_limit_max }, hook));
	TAU_TRY_VOID(repo.bind("block-max-splits", block_boole_max_splits,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("block-max-rounds", block_max_rounds,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("cqe-max-clauses", cqe_max_clauses,
		zero_is_unlimited_codec{}, hook));
	TAU_TRY_VOID(repo.bind("lgrs-max-vars", lgrs_max_vars,
		zero_is_unlimited_codec{}, hook));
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
	// ltl-alg A, B and D are deprecated: the same cache hook, plus the
	// one-time warning when the write named one of them.
	const option_hook ltl_alg_hook = [] {
		clear_caches_on_semantic_change<node>();
		warn_ltl_alg_retired();
	};
	TAU_TRY_VOID(repo.bind("ltl-alg", ltl_algorithm_param,
		ltl_algorithm_codec{}, ltl_alg_hook));
	TAU_TRY_VOID(repo.bind("ltl-hoa-max-states", ltl_hoa_max_states_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-ctl-star-tableau-max-states",
		ltl_ctl_star_tableau_max_states_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-refinement-rounds",
		ltl_max_refinement_rounds_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-self-check-steps",
		ltl_self_check_steps_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-compositional", ltl_compositional_param,
		hook));
	TAU_TRY_VOID(repo.bind("overflow-warnings", overflow_warnings_param,
		hook));
	TAU_TRY_VOID(repo.bind("ltl-window-max-paths",
		ltl_window_max_paths_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-max-observations",
		ltl_max_observations_param, hook));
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
		ltl_fixed_step_split_max_bits_param,
		ranged_count_codec{ 0, ltl_fixed_step_split_bits_cap }, hook));
	// 0 reads 30 (ltl_max_game_aps); a value above 30 is refused rather
	// than run as 30, so the value `get` shows is the one in force.
	TAU_TRY_VOID(repo.bind("ltl-max-game-aps", ltl_max_game_aps_param,
		ranged_count_codec{ 0, 30 }, hook));
	TAU_TRY_VOID(repo.bind("ltl-semantics", ltl_semantics_param,
		word_set_codec{ "ltl-semantics", { "infinite", "finite" },
			"infinite" },
		hook));
	TAU_TRY_VOID(repo.bind("ltl-propositions", ltl_propositions_param,
		word_set_codec{ "ltl-propositions",
			{ "atoms", "subformulas", "hybrid" }, "hybrid" },
		hook));
	TAU_TRY_VOID(repo.bind("gc-min-size", interp::gc_min_size, hook));
	TAU_TRY_VOID(repo.bind("gc-growth-factor", interp::gc_growth_factor,
		real_codec{ "gc-growth-factor" }, hook));
	TAU_TRY_VOID(repo.bind("preprocessing", preprocessing, hook));
	// pwr-semantic is deprecated: the same cache hook, plus the one-time
	// warning when the write turned it on.
	const option_hook pwr_semantic_hook = [] {
		clear_caches_on_semantic_change<node>();
		if (pwr_semantic_fallback) warn_pwr_semantic_deprecated();
	};
	TAU_TRY_VOID(repo.bind("pwr-semantic", pwr_semantic_fallback,
		pwr_semantic_hook));
	TAU_TRY_VOID(repo.bind("step-definitional-propagation",
		interp::definitional_propagation, hook));
	TAU_TRY_VOID(repo.bind("spec-size-warn", interp::spec_size_warn_threshold,
		hook));
	TAU_TRY_VOID(repo.bind("output-prefer", output_prefer_param,
		output_prefer_codec{}, hook));
	TAU_TRY_VOID(repo.bind("max-revision-alts", interp::max_revision_alts,
		hook));
	TAU_TRY_VOID(repo.bind("revision-history-steps",
		interp::revision_history_steps, hook));
	TAU_TRY_VOID(repo.bind("cache-bound", cache_bound, hook));
	TAU_TRY_VOID(repo.bind("tref-budget", tref_budget_param, hook));
	TAU_TRY_VOID(repo.bind("tref-budget-soft", tref_budget_soft_param,
		ranged_count_codec{ 1, 100 }, hook));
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
