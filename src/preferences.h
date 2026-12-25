// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Operator-preference strengthening for spec synthesis.
//
// Given a spec Φ and an ordered list of preferences over output variables,
// produce a strengthened spec Φ_pref = Φ ∧ tie_breakers(≼).
//
// Realisability gate: each preference is conjuncted in declaration order;
// preferences that would render the spec unrealisable are dropped, and the
// report says which and why. This realises a "lex-priority" semantics —
// earlier preferences win over later ones when in conflict.
//
// USAGE:
//   preference_order po;
//   po.entries.push_back({"o1", "0"});  // prefer o1 = 0 always
//   po.entries.push_back({"o2", "1"});  // prefer o2 = 1 always
//   result<tref> strengthened = apply_preferences<node_t>(spec, po);
//   auto interp = api<node_t>::get_interpreter(strengthened.value());

#ifndef __IDNI__TAU__PREFERENCES_H__
#define __IDNI__TAU__PREFERENCES_H__

#include "api.h"
#include "ltl_aba.h"

#include <optional>
#include <string>
#include <vector>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "preferences"

namespace idni::tau_lang {

/// @brief One preference: an output stream and the value it should take at
/// every step.
struct preference_entry {
	std::string var_name;        // output stream variable name (e.g. "o1")
	std::string preferred_value; // value literal in tau syntax (e.g. "0", "1", "<:5>")
};

/// @brief Ordered list of preferences; earlier entries win over later ones.
struct preference_order {
	/// highest priority first
	std::vector<preference_entry> entries;
};

/**
 * @brief Strengthen `spec` with tie-breaker clauses derived from `po`.
 *
 * Each entry becomes the clause `G(var[t] = value)`, built from the stream
 * and the value, each read as one term on its own. Preferences are
 * conjuncted in declaration order; each is gated on realisability of the
 * spec-so-far ∧ this-preference, decided as `realizable` decides it. A
 * preference is dropped when its stream or its value is no single term,
 * when its type conflicts with the spec, when it makes the spec
 * unrealizable, or when its realizability comes back undecided; when the
 * spec is unrealizable already, the report says so instead of either. A
 * spec that is a set of programs (`-S`, `S1 &&& S2`, `S1 ||| S2`) is a term
 * and takes no clause: every preference is dropped. The
 * report keeps each dropped preference as a rejected candidate that names
 * it and says why. Runs one realizability check per entry, and one of the
 * spec alone when a candidate is unrealizable or undecided.
 * @tparam node Tree node type.
 * @param spec Formula of the specification to strengthen (a `wff`), its
 * definitions applied.
 * @param po Preferences in priority order.
 * @return The strengthened specification, with types inferred over the
 * whole conjunction; @p spec unchanged when no preference is kept.
 */
template <NodeType node>
result<tref> apply_preferences(tref spec, const preference_order& po) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	TAU_LOG_TRACE << "apply_preferences/spec: " << LOG_FM(spec);
	tref strengthened = spec;
	// only a formula has a conjunction with the clause of a preference
	const bool takes_clauses = tau::get(spec).is(tau::wff);
	// Whether the spec alone is realizable, decided once and only when a
	// candidate comes back unrealizable or undecided: no preference can be
	// blamed for that when the spec is unrealizable without any. A spec
	// whose normal form is F is unrealizable at once; another is decided
	// by the entry the candidates are decided with (decide_realizable).
	std::optional<std::optional<bool>> spec_alone;
	auto spec_is_unrealizable = [&]() {
		if (!spec_alone) {
			auto v = [&] {
				idni::diagnostics::result<bool> r;
				TAU_TRY(tref nf, normalizer<node>(spec));
				if (tau::get(nf).equals_F()) return r.with_value(false);
				TAU_TRY(bool real, api<node>::decide_realizable(spec));
				return r.with_value(real);
			}();
			spec_alone = v.has_value()
				? std::optional<bool>(v.value()) : std::nullopt;
		}
		return *spec_alone && !**spec_alone;
	};
	for (const auto& entry : po.entries) {
		// the report of the preference, and its name in the report
		report cand;
		const std::string named = entry.var_name + " = "
			+ entry.preferred_value;
		auto drop = [&](std::string_view why) {
			TAU_LOG_DEBUG << "Preference " << named << " dropped: " << why;
			append_rejected_candidate(r, why, named, std::move(cand));
		};
		if (!takes_clauses) {
			drop("the preference is dropped: the spec is a term (a set "
				"of programs, say), and only a formula takes a "
				"preference");
			continue;
		}
		// The clause G(var[t] = value), built from the stream and the
		// value, each read as one term: a value cannot close the clause
		// and add one of its own.
		auto var_r = api<node>::get_term(entry.var_name + "[t]");
		const tref var = var_r.has_value() ? var_r.value() : nullptr;
		cand.append(std::move(var_r).report());
		if (!var || !(tt(var) | tau::variable | tau::io_var)) {
			drop("the preference is dropped: its stream is no stream "
				"name");
			continue;
		}
		auto value_r = api<node>::get_term(entry.preferred_value);
		const tref value = value_r.has_value() ? value_r.value() : nullptr;
		cand.append(std::move(value_r).report());
		if (!value) {
			drop("the preference is dropped: its value is no single term");
			continue;
		}
		const tref pref_clause = tau::build_wff_always(
			tau::build_bf_eq(var, value));
		// Typed whole, as a parsed spec is: the clause's stream takes the
		// type the spec gives it, or the default.
		tref candidate = infer_ba_types<node>(
			tau::build_wff_and(strengthened, pref_clause), nullptr,
			nullptr, { .diagnostics = &cand }).first;
		if (candidate == nullptr || cand.has_error()) {
			drop("the preference is dropped: its type conflicts with the "
				"spec");
			continue;
		}
		// IN-2 / IN-R4: the realizability check can be undecided (backend
		// failure, or a semantic-negation spec that has no sound
		// encoding); a preference is optional, so drop it rather than
		// treat an undecided verdict as a decided one. The candidate is
		// decided by the entry `realizable` decides with, so that it gets
		// the verdict `realizable` gives it: the same route (the raw
		// formula under a game operator where a data quantifier survives
		// normalization, a CTL* formula reduced to LTL) and the same
		// fallbacks (the satisfiability of a formula that reads no
		// input), not the bare LTL(ABA) pipeline on its normal form.
		auto verdict = api<node>::decide_realizable(candidate);
		const std::optional<bool> decided = verdict.has_value()
			? std::optional<bool>(verdict.value()) : std::nullopt;
		cand.append(std::move(verdict).report());
		if (!decided) {
			// an unrealizable spec is why, not the candidate's decision
			if (spec_is_unrealizable())
				drop("the preference is dropped: the spec is "
					"unrealizable without it");
			else drop("the preference is dropped: its realizability "
				"could not be decided");
			continue;
		}
		if (!*decided) {
			// An unrealizable spec makes every candidate unrealizable:
			// say so, instead of blaming the preference for it.
			if (spec_is_unrealizable())
				drop("the preference is dropped: the spec is "
					"unrealizable without it");
			else drop("the preference is dropped: it makes the spec "
				"unrealizable");
			continue;
		}
		strengthened = candidate;
		r.append(std::move(cand));
		TAU_LOG_DEBUG << "Preference kept, the spec stays realizable: "
			<< LOG_FM(pref_clause);
	}
	TAU_LOG_TRACE << "apply_preferences/strengthened: "
		<< LOG_FM(strengthened);
	return r.with_assert_check_value(strengthened);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PREFERENCES_H__
