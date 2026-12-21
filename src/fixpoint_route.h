// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route: the specifications whose realizability is a
// μ-calculus formula over the window of their lookback, decided and run
// without the LTL synthesis tool. Two shapes, read as written:
//   - a conjunction of `always B`, `sometimes B`, `always sometimes B` and
//     conjuncts over fixed positions, each B without temporal operator;
//   - the same with one implication `(assumptions) -> (guarantees)` among
//     the conjuncts, each side such a conjunction (GR(1)), the conjuncts
//     beside it `always` statements and fixed conjuncts only.
// The game of such a specification is built from its shape: a parity
// arena with three priorities whose vertices hold the step of the first
// steps, a mode (no guarantee broken, a guarantee broken, an assumption
// broken), the recurring goal pursued, the recurring assumption awaited and
// the sometimes goals met. The data game plays it on the data, as it plays
// the games ltlsynt gives. Every other formula goes whole to the LTL(ABA)
// pipeline.

#ifndef __IDNI__TAU__FIXPOINT_ROUTE_H__
#define __IDNI__TAU__FIXPOINT_ROUTE_H__

#include <optional>
#include <string>
#include <utility>
#include <vector>

// first: the route builds games for the data game, which it defines
#include "ltl_aba.h"

namespace idni::tau_lang {

/// The kind of a part of a specification of the route.
enum class fixpoint_part_kind { always, sometimes, recurring, fixed };
/// Whose a part is: kept whatever happens, assumed, or guaranteed.
enum class fixpoint_part_role { hard, assumption, guarantee };

/**
 * @brief One part of a specification of the route: the body of its
 * statement (the B of `always B`, of `sometimes B`, of `always sometimes B`)
 * or a fixed conjunct whole, and the top-level clause it belongs to, whose
 * deepest lookback is its start (as the LTL pipeline reads it).
 */
template <NodeType node>
struct fixpoint_part {
	fixpoint_part_kind kind;
	fixpoint_part_role role;
	tref body;
	tref clause;
};

/**
 * @brief The parts of a specification of the route, in the order they are
 * written. Without an implication every part is a guarantee. With one, the
 * parts of its antecedent are assumptions, those of its consequent
 * guarantees, and the conjuncts beside it hard.
 */
template <NodeType node>
struct fixpoint_shape {
	bool implication = false;
	std::vector<fixpoint_part<node>> parts;
	size_t count(fixpoint_part_kind k, fixpoint_part_role r) const {
		size_t n = 0;
		for (const auto& p : parts) if (p.kind == k && p.role == r) ++n;
		return n;
	}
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
