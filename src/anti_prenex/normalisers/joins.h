// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file joins.h
 * @brief §3 "The result joins": `SIMPLIFIED_AND_JOIN` and
 * `SIMPLIFIED_OR_JOIN`, the one way the algorithm assembles
 * already-simplified formulas into a conjunction or a disjunction.
 *
 * INCREMENTAL (invariant 7): a deciding operand stops the later ones from
 * being built at all, so the builder takes one operand at a time and answers
 * `decided()` in between; the n-ary functions are loops over it.
 *
 * SHALLOW (§3): every operand is already simplified (invariant 6), so only
 * the members' TOP-LEVEL interaction is new — exactly what the insert rules,
 * the absorption pass and the ∨-join's entailment, merge and shrink cover. A
 * member is never descended into — save by the entailment test and the
 * shrink, which read a member's literal conjuncts or one conjunct of it,
 * and evaluate a member of at most `guard_size_max` nodes, all without
 * rewriting them — and no equality propagation happens between members;
 * that belongs to `SIMPLIFY`.
 *
 * CANONICAL ASSEMBLY: insertion order drives the short-circuits, but the
 * assembled node is a function of the member set and its grouping —
 * flattening gives associativity, the content-order emission of
 * `canonical_and`/`canonical_or` (dag.h) gives commutativity. Without the
 * ∨-join's step 2 that is AC-canonical, so `SIMPLIFIED_AND_JOIN` always is;
 * the entailment, merge and shrink are not confluent, so two nestings of one
 * disjunction can build two equivalent nodes — memo hits lost, never
 * soundness. Of two spellings of one equation compared by its `TERM_OF` the
 * content-first one stays.
 *
 * The construction hooks fold `T`/`F`, `X ∧ X` and `X ∧ ¬X`; the insert rules
 * are those same facts one step earlier, where they can still stop an operand
 * from being built. The absorption pass has no counterpart in the codebase:
 * the hooks are binary and local and the path sweep
 * (`heuristics/syntactic_path_simplification`) works down a path, so neither
 * sees `d ∧ (d ∨ e)` as one top-level member interaction.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_H__

#include <optional>
#include <utility>

#include "../foundations/fwd.h"
#include "../foundations/options.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "evaluate.h"

namespace idni::tau_lang::anti_prenexing {

/// §1 a COMPOUND GUARD: an ∧- or ∨-node of at most `guard_size_max`.
template <NodeType node>
bool is_guard(tref m);

// Documented and defined by nnf.h, which includes this header: declared here
// so that the joins can ask them without a cycle.
template <NodeType node>
tref canonically_factored_neg(tref psi);
template <NodeType node>
std::optional<trefs> guards(tref p, const subtree_unordered_set<node>& Q);
namespace detail {
template <NodeType node>
tref split_complement(tref p);
}

/**
 * @brief §3 the result joins as one incremental builder: `conj = true` is
 * `SIMPLIFIED_AND_JOIN`, `conj = false` is `SIMPLIFIED_OR_JOIN`, the dual
 * with `T` and `F` swapped.
 *
 * The members are kept in insertion order, which is the order the insert
 * rules see; the emission order is the content order of §1. A member that
 * leaves keeps its position, marked dead, so no position is ever reused.
 *
 * Every operand is a `wff` node. A member taken out of a chain carries its
 * right sibling, so the member set is keyed by CONTENT
 * (`subtree_unordered_set` ignores the right sibling in both its hash and its
 * equality) and `canonical_and`/`canonical_or` trims what it emits.
 */
template <NodeType node, bool conj>
struct join_builder {
	/**
	 * @brief The insert rules of §3, in the ∧ form (the ∨ form is the
	 * dual): `T` is skipped; `F` decides; a same-connective operand
	 * contributes its members, flattened; an operand that is already a
	 * member is skipped; a LITERAL whose complement is a member decides;
	 * anything else is added, and decides when it is a compound guard that
	 * meets its cached `neg`. In the ∨-join the members of an operand with
	 * the `closed_join` facet (dag.h) enter as one GROUP, any other member
	 * as a group of its own. A backed equation of an atomless type, and
	 * any equation of a single-atom type, is compared by its `TERM_OF` as
	 * well, so its other spellings count as the member and its complement;
	 * of two spellings of one member the content-first one stays. Over a
	 * single atom a literal whose `TERM_OF` is the complement of a member's,
	 * with the same sign, decides too.
	 *
	 * @return `true` when the join is DECIDED (`F` for ∧, `T` for ∨).
	 * Later inserts are no-ops; invariant 7 asks the caller not to build
	 * the operand at all.
	 */
	bool insert(tref r);

	/// `true` once a deciding operand has been inserted.
	bool decided() const;

	/**
	 * @brief The guard check once more, then the result pass of §3, then
	 * the raw canonical constructor (`canonical_and`/`canonical_or`,
	 * dag.h): the surviving members in content order, deduplicated, folded
	 * through the hooked binary builder.
	 *
	 * The result pass is the absorption pass, and in the ∨-join steps 2 and
	 * 3 as well: ENTAILMENT, MERGE and SHRINK — LOCAL and RESOLUTION — to a
	 * fixpoint, a shrink's drops applied one at a time, then absorption
	 * once more when they changed a member. The pass runs only when the
	 * live members span at least two groups. Absorption, ENTAILMENT, MERGE
	 * and SHRINK test a pair only across groups; GUARD SHAPE reads every
	 * member. An ∨-node result gets the `closed_join` facet.
	 *
	 * A decided join is the deciding constant (`F` for ∧, `T` for ∨); an
	 * empty join is the neutral one (`T` for ∧, `F` for ∨); one member is
	 * that member. Computed once: a second call returns the same node.
	 */
	tref result();

private:
	/// The indices of the result pass, alive while `result()` runs.
	struct result_pass;

	/// One operand that is not the join's own connective: rules 1, 2, 4, 5
	/// and 6, the member entering group @p group. Returns `decided()`.
	bool insert_member(tref m, size_t group);

	/// A compound guard `m` whose CACHED `neg` is a member, or is a chain of
	/// the join's own connective all of whose members are members.
	bool meets_complement(tref m) const;

	/// Appends the live member @p m; @p sum is its key in `sums` or nullptr.
	void add(tref m, size_t group, tref sum);
	/// Marks the member at @p i dead: it leaves `present`, `sums` and the
	/// live counts; every other index skips it where it is read.
	void kill(size_t i);

	trefs ms;                    ///< every member ever added, insertion order
	std::vector<size_t> groups;  ///< the group of each position
	std::vector<bool> live;      ///< whether each position is a member still
	trefs sum_of;                ///< each position's key in `sums`, or nullptr
	size_t next_group = 0;
	subtree_unordered_set<node> present;  ///< the live members, by content
	/// `TERM_OF` of each member compared by it: its index in `ms`, and
	/// whether it is negated
	subtree_unordered_map<node, std::pair<size_t, bool>> sums;
	result_pass* pass = nullptr;
	tref computed = nullptr;     ///< what `result()` returned, once it has
	bool is_decided = false;
};

/**
 * @brief §3 `SIMPLIFIED_AND_JOIN(r₁, …, rₙ)`: the n-ary form, a loop over
 * `join_builder<node, true>` that stops at the first deciding operand. An
 * empty join is `T`.
 *
 * Its operands are already built, so invariant 7's "never built" is beyond
 * it: a caller whose operands are recursions drives the builder itself.
 */
template <NodeType node>
tref simplified_and_join(const trefs& rs);

/// §3 `SIMPLIFIED_OR_JOIN(r₁, …, rₙ)`: the dual. An empty join is `F`.
template <NodeType node>
tref simplified_or_join(const trefs& rs);

} // namespace idni::tau_lang::anti_prenexing

#include "joins.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__JOINS_H__
