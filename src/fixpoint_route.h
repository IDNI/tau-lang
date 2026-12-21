// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route: the specifications whose realizability is a
// μ-calculus formula over the window of their lookback, decided and run
// without the LTL synthesis tool. Two shapes, read as written:
//   - a conjunction of `always B`, `sometimes B`, `always sometimes B` and
//     conjuncts over fixed positions, each B without temporal operator;
//   - the same with one implication `(assumptions) -> (guarantees)` among
//     the conjuncts, each side such a conjunction (GR(1)), the conjuncts
//     beside it `always` statements and fixed conjuncts only.
// Every other formula goes whole to the LTL(ABA) pipeline.

#ifndef __IDNI__TAU__FIXPOINT_ROUTE_H__
#define __IDNI__TAU__FIXPOINT_ROUTE_H__

#include <optional>

#include "tau_tree.h"

namespace idni::tau_lang {

/**
 * @brief The parts of a specification of the direct fixpoint route, in the
 * order they are written. Each entry is the body of its statement (the B of
 * `always B`, of `sometimes B`, of `always sometimes B`) or a fixed conjunct
 * whole.
 *
 * Without an implication every part is a guarantee. With one, the parts of
 * its antecedent are assumptions, those of its consequent guarantees, and
 * the conjuncts beside it hard: the system keeps them whatever the
 * environment does.
 */
template <NodeType node>
struct fixpoint_shape {
	bool implication = false;
	trefs hard_always, hard_fixed;
	trefs assume_always, assume_fixed, assume_sometimes, assume_recurring;
	trefs guarantee_always, guarantee_fixed, guarantee_sometimes,
		guarantee_recurring;
};

/**
 * @brief The parts of @p fm when it has a shape of the direct fixpoint
 * route, as written: up to parentheses, the spellings of the operators and
 * the grouping of `&&`. Nothing is normalized to reach a shape: a negated
 * statement, a disjunction of statements, `!a || b` for `a -> b`, a past or
 * binary temporal operator, `sometimes always` and every other nesting give
 * nullopt, as do program-set streams and finite traces.
 * @tparam node Tree node type.
 * @param fm The formula, after definitions are expanded and before it is
 * normalized.
 * @return The shape, or nullopt when @p fm is not of the route.
 */
template <NodeType node>
std::optional<fixpoint_shape<node>> fixpoint_route_shape(tref fm);

} // namespace idni::tau_lang

#include "fixpoint_route.tmpl.h"

#endif // __IDNI__TAU__FIXPOINT_ROUTE_H__
