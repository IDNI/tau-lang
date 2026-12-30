// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file nso_rr.h
 * @brief Applying recurrence relations to NSO formulas.
 *
 * Declares the `nso_rr_apply` overloads: apply one rewriting rule or an
 * ordered sequence of rules to a tree, and unfold a full `rr<node>` —
 * calculating the fixed points its main formula calls and applying the
 * recurrence relation definitions until no rule fires (implementations
 * in nso_rr.tmpl.h).
 */

// TODO (LOW) rename file to msnso_rr.h
// TODO (MEDIUM) fix proper types (alias) at this level of abstraction
//
// We should talk about statement, nso_rr (nso_with_rr?), library, rule, builder,
// bindings, etc... instead of sp_tau_node,...

#ifndef __IDNI__TAU__NSO_RR_H__
#define __IDNI__TAU__NSO_RR_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/**
 * @brief Apply the rules @p rs to @p n in one round.
 *
 * Each call of @p n is held against the rules once, the calls in the arguments
 * of another first, and replaced by the body of the rule that takes it: the
 * most specific one whose head has the shape of the call and equates only
 * arguments that are equal (`expansion_rules::rule_of`). The order of @p rs
 * counts only between two heads that are equally specific. A call that an
 * argument still to be written out leaves in doubt stays for a later round, and
 * so does a call of a fixed point. The bound-variable ids of a body are first
 * moved above those of @p n, so the expansion cannot capture an argument. With
 * `TAU_CACHE` the result is memoized per (rules, tree,
 * `pack_widening_active`, `use_hooks`).
 * @tparam node Tree node type.
 * @param rs The rules; variables of a head as captures
 *        (@ref transform_ref_args_to_captures).
 * @param n Tree node to rewrite.
 * @return Rewritten node, or @p n itself if no rule takes a call of it.
 * @idea This could be implemented as `operator|`.
 */
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n);

/** @brief @ref nso_rr_apply(const rewriter::rules&, tref) with one rule. */
template <NodeType node>
tref nso_rr_apply(const rewriter::rule& r, const tref& n);

/** @brief How often a call was held against each rule in a round
 * (@ref nso_rr_apply(const rewriter::rules&, tref)) while @ref rule_counting is
 * set, keyed by the rule's printable form, or by its head alone where the
 * rule was written anew for its missing samples: one count per round. One
 * map instance per @p node. */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_apply_counts();
/** @brief How many of those rounds the rule took a call in. One map instance
 * per @p node. */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_hit_counts();

/** @brief Emit one report::count() node per rule per metric for whatever
 * @ref rule_apply_counts / @ref rule_hit_counts have accumulated, then
 * clear both maps so the next normalization pass starts empty.
 * @param rep Report receiving the "<rule> applications" and
 *        "<rule> hits" counts. */
template <NodeType node>
void flush_rule_counts(report& rep);

/**
 * @brief nso_rr_apply() for the whole question of a decision or a run.
 *
 * Each rule keeps its own step where another one reads ahead (delay_and_start),
 * also a rule that an expanded call brought in.
 * @tparam node Tree node type.
 * @param nso_rr The definitions and the main formula of the run.
 * @param start_at_zero Start the statements at step 0 here unless the
 *        caller handles their starts separately.
 * @return As nso_rr_apply().
 */
template <NodeType node>
result<tref> nso_rr_apply_to_run(const rr<node>& nso_rr, bool start_at_zero = true);

/**
 * @brief The main formula of @p nso_rr with its calls expanded, the fixed points
 * among them calculated: nso_rr_apply() without what it does about time. For
 * rules Tau writes itself, which read no stream.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation to unfold.
 * @param finite Whether the comparisons of the rules are read over finite traces.
 * @param place Where the operator laws belong, if this is a whole question.
 * @param for_rule Keep the selected text, including operator bindings, for
 * substitution in an enclosing finite rule before guarding its comparisons.
 * @return As nso_rr_apply().
 */
template <NodeType node>
result<tref> expand_calls(const rr<node>& nso_rr, bool finite = false,
	typename tree<node>::facts_place place = tree<node>::facts_place::refused,
	bool for_rule = false);

/**
 * @brief Unfold a recurrence relation into a plain formula.
 *
 * Transforms reference arguments to captures, calculates all fixed points,
 * then applies all recurrence relation rules via `step` until no rule fires,
 * and finally renumbers the quantifier ids canonically when the main formula
 * changed. The time of both phases is recorded in the result's report.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation to unfold.
 * @return The main formula with all recurrence relation definitions applied;
 *         an error when `calculate_all_fixed_points` fails or the rewriting
 *         does not reach a fixed point.
 */
template <NodeType node>
result<tref> nso_rr_apply(const rr<node>& nso_rr);

/**
 * @brief Refuse a value that stands where a formula is expected.
 *
 * The parser reads a call as a formula wherever one can stand, so a call of a
 * function (`f(x) := x'`) can stand there too, and its value is left there
 * when its definition is applied. A value is neither true nor false.
 * @tparam node Tree node type.
 * @param fm The formula, its definitions applied; may be null.
 * @param whole Whether @p fm itself must be a formula; else a value or a
 *        single call is let through as a whole, as `normalize` takes both.
 * @return @p fm, or an `invalid_argument` error naming the value.
 */
template <NodeType node>
result<tref> refuse_value_as_formula(tref fm, bool whole);

/**
 * @brief Refuse a call that no definition applies to.
 *
 * A function or predicate call left in a formula whose definitions are all
 * applied (by `nso_rr_apply`) has no definition that applies to it, so it
 * has no meaning, and no decision about the formula can be given: neither a
 * verdict nor a model nor a program. Every decision gives this same error of
 * the user, before it decides anything. The transformations (`normalize`,
 * `qelim`, the normal forms) keep such a call instead, since a definition
 * given later may still apply to it. A value below a connective of @p fm is
 * refused too (`refuse_value_as_formula`).
 * @tparam node Tree node type.
 * @param fm The formula, its definitions applied; may be null.
 * @return @p fm, or a `not_found` error naming the first such call.
 */
template <NodeType node>
result<tref> refuse_unresolved_calls(tref fm);

/**
 * @brief refuse_unresolved_calls(tref) for @p fm, to which `nso_rr_apply`
 * applied the definitions @p rules.
 *
 * `nso_rr_apply` also stops when its rounds come back to a formula they had,
 * and a definition that does not terminate (`f(x) := f(x)'`) leaves its call
 * that way. Such a call is left alone, since one of @p rules applies to it:
 * normalization then refuses it as a call that comes back to itself.
 * A call none of @p rules rewrites is refused.
 * @tparam node Tree node type.
 * @param fm The formula, @p rules applied; may be null.
 * @param rules The definitions applied to @p fm, as given to `nso_rr_apply`.
 * @return @p fm, or a `not_found` error naming the first such call.
 */
template <NodeType node>
result<tref> refuse_unresolved_calls(tref fm, const rewriter::rules& rules);

/// Reject an empty place in the index of a rule's head, and temporal operators in the
/// indexed rules or definitions they call.
template <NodeType node>
result<void> validate_recurrence_bodies(const rewriter::rules& rules);

/**
 * @brief Replace every fixpoint call in @p nso_rr's main formula by its
 * calculated fixpoint (or fallback) value.
 *
 * A fixpoint call leaves an index of a recurrence out: `g(y)` for
 * `g[n](x) := ...`, and `y[n,](x)` or `y[,5](x)`, with an empty place, for a
 * recurrence of two indexes. The rest of the formula is unchanged.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation whose main formula is rewritten; its
 *        definitions should already be in capture form
 *        (`transform_ref_args_to_captures`).
 * @return The rewritten main formula or the error of validation or evaluation.
 */
template <NodeType node>
result<tref> calculate_all_fixed_points(const rr<node>& nso_rr);

/**
 * @brief Turn @p nso_rr's definitions into applicable rewrite rules.
 *
 * Variables in offset positions and in reference arguments become captures,
 * so a rule head matches any call. In each rule's head every variable
 * argument is converted; in its body only the variables that appeared in the
 * head are (a body variable of its own is a value, not a pattern hole). The
 * main formula only gets its offset variables converted. IO stream variables
 * are never touched. Types carried by the converted arguments are preserved.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation to transform; not modified.
 * @return The transformed copy.
 */
template <NodeType node>
rr<node> transform_ref_args_to_captures(const rr<node>& nso_rr);

/// The rules of @p nso_rr that its main formula reaches through calls.
template <NodeType node>
rr<node> rules_reached_from_main(const rr<node>& nso_rr);

/// The rules of @p defs that a call of the signature @p call_sig reaches.
template <NodeType node>
rr<node> rules_reached_by_call(const rr<node>& defs, const rr_sig& call_sig);

} // namespace idni::tau_lang

#include "nso_rr.tmpl.h"

#endif // __IDNI__TAU__NSO_RR_H__
