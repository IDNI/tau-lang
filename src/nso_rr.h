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
 * @brief Apply a single rewriting rule to @p n.
 *
 * Tries to match the rule `r` at every position of `n` and returns the
 * rewritten tree (unchanged if the rule does not match). The bound-variable
 * ids of the rule body are first shifted above those of @p n, so the
 * expansion cannot capture an argument. Counts the application (and the hit,
 * when the tree changes) while `rule_counting` is set; with `TAU_CACHE` the
 * result is memoized per (rule, tree, `pack_widening_active`, `use_hooks`).
 * @tparam node Tree node type.
 * @param r Rewriting rule to apply.
 * @param n Tree node to rewrite.
 * @return Rewritten node, or @p n if the rule does not apply.
 * @idea This could be implemented as `operator|`.
 */
template <NodeType node>
tref nso_rr_apply(const rewriter::rule& r, const tref& n);

/** @brief Application counts accumulated by @ref nso_rr_apply(const
 * rewriter::rule&, const tref&) while @ref rule_counting is set, keyed by
 * the rule's printable form. One map instance per @p node. */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_apply_counts();
/** @brief Hit counts (applications that changed the tree) accumulated by
 * @ref nso_rr_apply(const rewriter::rule&, const tref&) while
 * @ref rule_counting is set, keyed by the rule's printable form. One map
 * instance per @p node. */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_hit_counts();

/** @brief Emit one report::count() node per rule per metric for whatever
 * @ref rule_apply_counts / @ref rule_hit_counts have accumulated, then
 * clear both maps so the next normalization pass starts empty.
 * @param rep Report receiving the "<rule> applications" and
 *        "<rule> hits" counts. */
template <NodeType node>
void flush_rule_counts(report& rep);

/** @brief The work of the check that a definition rule leaves alone a call
 * that an earlier rule of its head signature rewrites (see @ref
 * nso_rr_apply(const rewriter::rules&, tref)), accumulated while @ref
 * rule_counting is set. */
struct earlier_rule_check_counts {
	/// nodes at which a rule's rewrite was compared with the node as it
	/// was, to find the calls the rule matched
	size_t nodes = 0;
	/// matches of an earlier rule's head tried on a call
	size_t heads = 0;
};

/** @brief The @ref earlier_rule_check_counts accumulated so far; one
 * instance per @p node. */
template <NodeType node>
earlier_rule_check_counts& earlier_rule_checks();

/**
 * @brief Apply a sequence of rewriting rules to @p n, one after another.
 *
 * Applies each rule in @p rs once to the result of the previous application;
 * a rule whose head is a reference whose signature occurs neither in @p n
 * nor in an applied rule body is skipped. With `TAU_CACHE` the result is
 * memoized per (rules, tree, `pack_widening_active`, `use_hooks`).
 * @tparam node Tree node type.
 * @param rs Ordered set of rules to apply.
 * @param n Starting tree node.
 * @return The node after one pass over @p rs; not necessarily a fixed point
 *         (callers iterate, e.g. through `step`).
 * @idea This could be implemented as `operator|`.
 */
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n);

/**
 * @brief Apply the rule `rs[i]` to @p n as its turn in a round of
 * @ref nso_rr_apply(const rewriter::rules&, tref) applies it: a call that
 * one of the rules `rs[j]`, j in @p earlier, rewrites is theirs and is
 * left as it is.
 * @tparam node Tree node type.
 * @param rs The rules of the round, in their order.
 * @param i The index of the rule to apply.
 * @param earlier The indexes of the rules before it with its head
 *        signature.
 * @param n Tree node to rewrite.
 * @return Rewritten node, or @p n if the rule rewrites no call of its own.
 */
template <NodeType node>
tref nso_rr_apply_unless_earlier(const rewriter::rules& rs, size_t i,
	const std::vector<size_t>& earlier, tref n);

/**
 * @brief nso_rr_apply() for the main formula of a run, whose statements start
 * at step 0.
 *
 * A run takes updates, so each rule keeps its own step where another one reads
 * ahead (keep_rule_steps_for_updates), also a rule that an expanded call brought
 * in. Any other caller keeps the shared delay, which says the same.
 * @tparam node Tree node type.
 * @param nso_rr The definitions and the main formula of the run.
 * @return As nso_rr_apply().
 */
template <NodeType node>
result<tref> nso_rr_apply_to_run(const rr<node>& nso_rr);

/**
 * @brief The main formula of @p nso_rr with its calls expanded, the fixed points
 * among them calculated: nso_rr_apply() without what it does about time. For
 * rules Tau writes itself, which read no stream.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation to unfold.
 * @param finite Whether the comparisons of the rules are read over finite traces.
 * @return As nso_rr_apply().
 */
template <NodeType node>
result<tref> expand_calls(const rr<node>& nso_rr, bool finite = false);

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
 * normalization then refuses it as a definition whose expansion oscillates.
 * A call none of @p rules rewrites is refused.
 * @tparam node Tree node type.
 * @param fm The formula, @p rules applied; may be null.
 * @param rules The definitions applied to @p fm, as given to `nso_rr_apply`.
 * @return @p fm, or a `not_found` error naming the first such call.
 */
template <NodeType node>
result<tref> refuse_unresolved_calls(tref fm, const rewriter::rules& rules);


/**
 * @brief Replace every fixpoint call in @p nso_rr's main formula by its
 * calculated fixpoint (or fallback) value.
 *
 * A fixpoint call is an offset-free reference to a recurrence defined with
 * offsets, e.g. `g(y)` for `g[n](x) := ...`; the rest of the formula is
 * unchanged.
 * @tparam node Tree node type.
 * @param nso_rr Recurrence relation whose main formula is rewritten; its
 *        definitions should already be in capture form
 *        (`transform_ref_args_to_captures`).
 * @return The rewritten main formula; a `type_error` when @p nso_rr is not
 *         valid, an `internal_error` when a fixpoint calculation fails
 *         (multi-index call, non-well-founded definitions, exhausted
 *         enumeration budget, or rules that never apply to the call).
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

/// Whether @p n is a term that has no type.
template <NodeType node>
bool is_untyped_term(tref n);

} // namespace idni::tau_lang

#include "nso_rr.tmpl.h"

#endif // __IDNI__TAU__NSO_RR_H__
