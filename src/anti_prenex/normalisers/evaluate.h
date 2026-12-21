// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file evaluate.h
 * @brief §3 `SIMPLIFIED_OR_JOIN`, step 2: `ENV(c)`, `ENV⁺(e)` and
 * `EVALUATES` — whether a member `d` is `T` wherever a conjunct `c` is
 * false (SHRINK), or wherever a member `e`'s literal conjuncts hold
 * (ENTAILMENT).
 *
 * `d` stays within `guard_size_max`, and the evaluation builds no formula
 * node. An ENV keeps flat lists in the order it binds, indexed by content
 * once it is wide.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__

#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include "../foundations/fwd.h"
#include "../foundations/options.h"
#include "../foundations/dag.h"
// The KEYs and RANGEs come from the path sweep, which this header assembles.
#include "normal_forms.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §3 an ENV: KEYs (§1, `formula_literal_key`) bound to a value, and
 * the RANGEs (§1) they set. A literal filed under the key `k` with flip `f`
 * is true iff `k`'s value differs from `f`.
 *
 * The lists keep the order bound, which drives the candidate order. Up to
 * `scan_max` keys they are scanned by content, cheaper than a hash map's
 * allocation and hashing; past it they are indexed, so every lookup is
 * O(1) at any width.
 */
template <NodeType node>
struct key_env {
	/// The keys in the order bound.
	std::vector<std::pair<tref, bool>> binds;
	/// The distinct HANDLEs (§1) of the bound keys, in the order bound.
	trefs handles;
	/// The RANGE of each term a bound key sets one in, a side never set
	/// being nullopt.
	std::vector<std::pair<tref, term_range<std::optional<order_bound>>>>
		ranges;
	/// Some key is bound both ways, or a RANGE crosses: the ENV is
	/// contradictory.
	bool both_ways = false;

	/// The value bound to @p key, compared by content; nullopt when unbound.
	std::optional<bool> value(tref key) const;
	/// The value the RANGE of its term gives @p key (§1 LOOKUP); nullopt
	/// when open.
	std::optional<bool> range_value(tref key) const;
	/// Whether the ENV ANSWERS @p handle (§1): a bound key, derived ones
	/// included, has it as its HANDLE — a RANGE is set only by such a key.
	bool answers(tref handle) const;
	/// Binds @p key to @p v and, when @p ranged, tightens the RANGE it
	/// sets; `true` when @p key was unbound. A key bound the other way, or
	/// a RANGE that crosses, sets `both_ways`.
	bool bind(tref key, bool v, bool ranged);

private:
	static constexpr size_t scan_max = 16;
	/// Each list's entries by content, to their positions; built once
	/// `binds` passes `scan_max`, then kept in step with the lists.
	struct lookup {
		subtree_unordered_map<node, size_t> bind_pos, range_pos;
		subtree_unordered_set<node> handle_set;
		size_t binds_seen = 0, handles_seen = 0, ranges_seen = 0;
	};
	std::optional<lookup> wide;

	const std::pair<tref, bool>* find_bind(tref key) const;
	std::optional<size_t> range_at(tref term) const;
	/// Indexes what the lists gained since the last call, once wide.
	void sync();
};

/**
 * @brief §3 `ENV(c)` for a conjunct @p c that is a literal or an ∨ of
 * literals: the KEY of each literal with the other sign (`c` false), the
 * keys `for_each_derived_key` derives from them, and the RANGEs they set.
 *
 * Stops at the first key bound both ways or RANGE that crosses, with
 * `both_ways` set.
 */
template <NodeType node>
key_env<node> env_of(tref c);

/**
 * @brief §3 `ENV⁺(e)` over @p keys, the KEYs (`canon_t`) of a member's
 * literal conjuncts in the content order: each with its own sign (`e`
 * true), the keys `for_each_derived_key` derives from them, and the RANGEs
 * they set; a literal member is its own one conjunct.
 *
 * Stops at the first key bound both ways or RANGE that crosses, with
 * `both_ways` set: `e` is `F`.
 */
template <NodeType node, std::ranges::input_range Keys>
key_env<node> env_plus_of(Keys&& keys);

/**
 * @brief §3 `EVALUATES`: whether @p d folds to `T` under @p env.
 *
 * Bottom-up and three-valued: a literal takes its KEY's value under @p env,
 * else the value the RANGE of its term gives that KEY, or stays open; `T` and `F` are themselves; ∧ and ∨ fold; anything else —
 * a binder, a temporal operator, a reference — stays open and is not
 * entered. Builds no formula node. The caller keeps @p d within
 * `guard_size_max`.
 */
template <NodeType node>
bool evaluates_true(tref d, const key_env<node>& env);

/**
 * @brief Whether @p e ⊨ @p d by §3 ENTAILMENT's test: @p d folds to `T`
 * under `ENV⁺(e)`, the KEYs of @p e's literal conjuncts, or `ENV⁺(e)` is
 * contradictory. A verdict lives in `entail_memo`.
 *
 * Asked with the construction hooks on. `false` when @p d exceeds
 * `guard_size_max`.
 */
template <NodeType node>
bool literal_conjuncts_entail(tref e, tref d);

} // namespace idni::tau_lang::anti_prenexing

#include "evaluate.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__
