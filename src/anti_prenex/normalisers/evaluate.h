// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file evaluate.h
 * @brief §3 `SIMPLIFIED_OR_JOIN`, step 2 SHRINK: `ENV(c)` and `EVALUATES`,
 * whether a member `d` is `T` wherever a conjunct `c` is false.
 *
 * Both read small formulas only — `c` and `d` within `guard_size_max` — so
 * the environment is a flat list compared by content, and the evaluation
 * builds no formula node.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__

#include <optional>
#include <utility>
#include <vector>

#include "../foundations/fwd.h"
#include "../foundations/dag.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §3 `ENV(c)`: KEYs (§1, `formula_literal_key`) bound to a value. A
 * literal filed under the key `k` with flip `f` is true iff `k`'s value
 * differs from `f`.
 */
template <NodeType node>
struct key_env {
	/// A flat list scanned by content: it holds at most four keys per
	/// literal of a `c` within `guard_size_max`, so a scan is cheaper than
	/// a hash map's allocation and hashing.
	std::vector<std::pair<tref, bool>> binds;
	/// Some key is bound both ways: the `c` it was built from is `T`.
	bool both_ways = false;

	/// The value bound to @p key, compared by content; nullopt when unbound.
	std::optional<bool> value(tref key) const;
	/// Binds @p key to @p v; `true` when @p key was unbound. A key bound
	/// the other way sets `both_ways`.
	bool bind(tref key, bool v);
};

/**
 * @brief §3 `ENV(c)` for a conjunct @p c that is a literal or an ∨ of
 * literals: the KEY of each literal with the other sign (`c` false), and the
 * keys `for_each_derived_key` derives from them.
 *
 * Stops at the first key bound both ways, with `both_ways` set.
 */
template <NodeType node>
key_env<node> env_of(tref c);

/**
 * @brief §3 `EVALUATES`: whether @p d folds to `T` under @p env.
 *
 * Bottom-up and three-valued: a literal takes its KEY's value under @p env
 * or stays open; `T` and `F` are themselves; ∧ and ∨ fold; anything else —
 * a binder, a temporal operator, a reference — stays open and is not
 * entered. Builds no formula node. The caller keeps @p d within
 * `guard_size_max`.
 */
template <NodeType node>
bool evaluates_true(tref d, const key_env<node>& env);

} // namespace idni::tau_lang::anti_prenexing

#include "evaluate.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_H__
