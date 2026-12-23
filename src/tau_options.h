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
/// @ref ltl_algorithm_name accepts. A, B and D, which are deprecated and
/// have no effect, are stored in upper case.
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
extern const option_set tau_core_option_set;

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
	TAU_TRY_VOID(repo.bind("update-time-limit", update_time_limit_param,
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
	TAU_TRY_VOID(repo.bind("max-def-passes", max_def_passes, hook));
	TAU_TRY_VOID(repo.bind("max-probe-steps", max_probe_steps, hook));
	TAU_TRY_VOID(repo.bind("max-enum-steps", max_enum_steps, hook));
	TAU_TRY_VOID(repo.bind("max-rewrite-rounds", max_rewrite_rounds, hook));
	TAU_TRY_VOID(repo.bind("normalize-timeout",
		anti_prenexing::time_limit_sec, hook));
	TAU_TRY_VOID(repo.bind("lean-decide-crosscheck",
		lean_decide_crosscheck_param, hook));
	TAU_TRY_VOID(repo.bind("max-consistency-subsets",
		max_consistency_subsets_param, hook));
	TAU_TRY_VOID(repo.bind("max-cover-products", max_cover_products_param,
		hook));
	// ltl-alg A, B and D are deprecated and have no effect: the same cache
	// hook, plus the one-time warning when the write named one of them.
	const option_hook ltl_alg_hook = [] {
		clear_caches_on_semantic_change<node>();
		warn_ltl_alg_retired();
	};
	TAU_TRY_VOID(repo.bind("ltl-alg", ltl_algorithm_param,
		ltl_algorithm_codec{}, ltl_alg_hook));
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
	TAU_TRY_VOID(repo.bind("program-set-max-disjuncts",
		program_set_max_disjuncts_param, hook));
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
	// No effect; 0 reads 30 (ltl_max_game_aps), and a value above 30 is
	// still refused, as before.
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
	TAU_TRY_VOID(repo.bind("ltl-safety-route", ltl_safety_route_param,
		word_set_codec{ "ltl-safety-route", { "fixpoints", "game" },
			"fixpoints" },
		hook));
	TAU_TRY_VOID(repo.bind("ltl-falling-quantity",
		ltl_falling_quantity_param, hook));
	TAU_TRY_VOID(repo.bind("ltl-fixpoint-route", ltl_fixpoint_route_param,
		hook));
	TAU_TRY_VOID(repo.bind("program-set-route", program_set_route_param,
		word_set_codec{ "program-set-route", { "streams", "runs", "both" },
			"streams" },
		hook));
	TAU_TRY_VOID(repo.bind("gc-min-size", interp::gc_min_size, hook));
	TAU_TRY_VOID(repo.bind("gc-growth-factor", interp::gc_growth_factor,
		real_codec{ "gc-growth-factor" }, hook));
	TAU_TRY_VOID(repo.bind("preprocessing", preprocessing, hook));
	// pwr-semantic is deprecated and has no effect: the same cache hook,
	// plus the one-time warning when the write turned it on.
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
	TAU_TRY_VOID(repo.bind("revision-by-rule", interp::revision_by_rule,
		hook));
	TAU_TRY_VOID(repo.bind("revision-history-steps",
		interp::revision_history_steps, hook));
	TAU_TRY_VOID(repo.bind("revision-by-rules",
		interp::revision_by_rules, hook));
	TAU_TRY_VOID(repo.bind("cache-bound", cache_bound, hook));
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
