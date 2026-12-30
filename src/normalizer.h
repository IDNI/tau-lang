// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file normalizer.h
 * @brief Top-level Tau formula normalizer and related utilities.
 *
 * This file declares the main entry points for normalizing Tau language
 * formulas: `normalize` (temporal + non-temporal), `normalize_non_temp`
 * (non-temporal only), and the `normalizer` family that additionally unfolds
 * recurrence relations. It also provides auxiliary predicates for satisfiability,
 * equivalence, well-foundedness, and fixed-point computation over recurrence
 * relations.
 *
 * Template implementations reside in normalizer.tmpl.h, which is included at
 * the bottom of this file.
 */

#ifndef __IDNI__TAU__NORMALIZER_H__
#define __IDNI__TAU__NORMALIZER_H__

#include "asked_for.h"
#include "tau_diagnostics.h"

#include "nso_rr.h"

#include <functional>

// TODO (MEDIUM) fix proper types (alias) at this level of abstraction
//
// We should talk about statement, nso_rr (nso_with_rr?), library, rule, builder,
// bindings, etc... instead of sp_tau_node,...

namespace idni::tau_lang {

/// `lean-decide-crosscheck`: re-decide the lean constant tests through the
/// full normalization and report a disagreement. It never changes a verdict.
inline bool lean_decide_crosscheck_param = false;

// Keep the unary functions usable as callbacks and as pack entry points.
template <NodeType node>
result<tref> normalize_for(tref fm, asked_for what);
template <NodeType node>
result<tref> normalize_non_temp_for(tref fm, asked_for what);

namespace decision_loop { // decision_loop.h
template <NodeType node>
result<tref> decide_rest(tref left);
}

// A verdict reader checks the expanded layer once, then takes final paths
// until read returns false. A null value means the paths went to the reader.
// Any tree returned is the complete form and supersedes the reader's work.
struct temporal_reader {
	std::function<bool(tref)> accepts, read;

	// A simplified final row is a conjunction of temporal units or one
	// such unit. Once the join is an OR it cannot equal or negate a row,
	// and no time bound is exposed. Only the first join can drop a repeat.
	template <NodeType node>
	bool append(tref& joined, tref row) const {
		using tau = tree<node>;
		if (tau::get(row).equals_F()) return true;
		if (!tau::get(joined).child_is(tau::wff_or) || tau::get(row).equals_T()) {
			const tref before = joined;
			joined = tau::build_wff_or(before, row);
			if (tau::subtree_equals(joined, before)) return true;
			if (tau::get(joined).equals_T()) return false;
		}
		return read(row);
	}
};
template <NodeType node>
result<tref> normalize_with_temp_simp(tref fm, asked_for what,
	const temporal_reader& reader = {});
template <NodeType node, bool normalize_scopes = true>
result<tref> normalize_temporal_quantifiers(tref fm, asked_for what);

/**
 * @brief Normalize a Tau formula, handling both temporal and non-temporal cases.
 *
 * Every formula goes through `normalize_temporal_quantifiers`. A formula
 * without temporal operators is one part, normalized by
 * `normalize_non_temp`, which pushes and eliminates its quantifiers,
 * functional ones included, with `anti_prenexing::anti_prenex`
 * (anti_prenex/anti_prenex.h).
 *
 * In a formula with temporal operators the temporal layer is scoped first
 * (`scope_temporal_layer`; no implicit `always`: a part without a future
 * operator is read at step 0); then each temporal-free part goes once to
 * `normalize_non_temp` (`normalize_parts`) and the temporal layer is
 * normalized. Cached per input under `TAU_CACHE`.
 *
 * A data quantifier whose scope holds a temporal operator is first moved
 * inward by the exchanges that hold on every trace
 * (`commute_quantifiers_over_time`), so `all x G φ` is eliminated below the
 * `G`; one that the exchanges leave, and whose variable has finitely many
 * values (bool, bv), is then replaced by its expansion over the values
 * (`eliminate_quantifiers_over_time`), and the result is normalized.
 *
 * The BA constants are fused (`fuse_constants`), then a BA offering
 * arithmetic widening (see `pack_widen_arithmetic`, ba_pack_traits.h)
 * elaborates the formula's atoms, as `normalize_non_temp` and
 * `normalize_with_temp_simp` do. Under `TAU_CACHE`, this entry and
 * `normalize_non_temp` first look up the incoming formula and the settings
 * the walks read. A walk that can read a run or leave a message or a
 * complement behind must run again. Both entries look up the widened
 * formula too, before normalizing it. With `rule_counting`, the outer call
 * reports how many calls were not answered by the incoming table (walks) and
 * how many were (hits).
 *
 * @tparam node Tree node type.
 * @param form The formula to normalize; must not be null.
 * @return Normalized formula; an `invalid_argument` error for a null
 * @p form, `internal_error` when no formula results, the error of the
 * widening (an atom exceeds the width cap), or the error of a failing
 * step.
 *
 * @par Example
 * @code{.cpp}
 * // Non-temporal tautology reduces to T
 * tref fm1 = get_nso_rr("x = 0 || x != 0.").value().main->get();
 * CHECK( tau::get(normalize<node_t>(fm1).value()).equals_T() );
 *
 * // Temporal case: "ex t [t > 3]" normalizes into a formula wrapped in
 * // "always" (the "Normalizer" test case "7" in
 * // tests/integration/test_integration-wff_normalization.cpp checks this via
 * // the fuller normalizer<node_t> pipeline).
 * tref fm2 = get_nso_rr("ex t [t > 3].").value().main->get();
 * tref res2 = normalize<node_t>(fm2).value();
 * CHECK( tau::get(res2).child_is(tau::wff_always) );
 * @endcode
 */
template <NodeType node>
result<tref> normalize(tref form) { return normalize_for<node>(form, {}); }

/**
 * @brief Normalize the temporal-free parts of a formula with @p part and keep
 * the temporal operators as they are.
 *
 * A part is a maximal formula without a temporal operator
 * (`is_temporal_quantifier`):
 *  - in a `&&` or `||` chain, all temporal-free members together form ONE
 *    part, and the chain is rebuilt from the normalized part followed by
 *    its temporal members (`A || (B || always C)`: the part is `A || B`);
 *  - below any other operator, each temporal-free operand is a part;
 *  - a temporal-free formula is one part.
 * A data quantifier whose variable is free in no temporal member of its
 * scope is scoped onto its temporal-free members first,
 * `Q x (A && T)` to `(Q x A) && T` and `Q x (A || T)` to `(Q x A) || T`, so
 * `Q x A` joins a part. One whose variable is free in a temporal member
 * stays as written, its prefix and scope (a data quantifier over time of
 * finitely many values is expanded before, eliminate_quantifiers_over_time;
 * the pipeline that decides the formula reports one of infinitely many).
 * Every node is rebuilt through the construction hooks, so constant
 * operands fold (`φ U F = F`, ...).
 *
 * @tparam node Tree node type.
 * @param fm The formula; must not be null.
 * @param part Callable taking a temporal-free formula and returning its
 * `result<tref>`.
 * @return The formula with every part replaced by its normalized form; the
 * report of every part. After the first part that fails, no other part
 * is normalized and the result is that error.
 */
template <NodeType node, typename part_fn_t>
result<tref> normalize_parts(tref fm, part_fn_t&& part);

/**
 * @brief Scope the temporal layer of @p fm, with no implicit `always`.
 *
 * A specification starts at step 0, and a formula, or a part of one, with no
 * temporal operator around it is a statement about step 0 only: no `always`
 * is written around it (the commands warn about such a part,
 * warn_implicit_always, and suggest `always`). So `(a S b) <-> always (a S
 * b)` reads its left side at step 0 only.
 *
 * A formula without a temporal variable and without an LTL operator loses
 * its `always`/`sometimes` wrappers, which change nothing there. A formula
 * without any temporal operator that reads the step is the body of a clause
 * (every command refuses such a formula from the user, check_spec_time) and
 * goes under one `always`. A formula whose only temporal operators are past
 * ones (`S`, `T`) is returned as written. In one with a future operator,
 * data quantifiers are scoped first as `normalize_parts` scopes them; then
 * the `always` members of each `&&` chain with a future member
 * (`is_future_temporal_quantifier`) and no temporal operator above it are
 * merged as `flatten_always_conjuncts` merges them, and every other member
 * stays as written.
 *
 * @tparam node Tree node type.
 * @param fm The formula; must not be null.
 * @return @p fm scoped, @p fm itself when there is nothing to scope or
 * merge. A data quantifier whose variable is free in a temporal member of
 * its scope keeps its prefix as written.
 */
template <NodeType node>
result<tref> scope_temporal_layer(tref fm);

/**
 * @brief Normalizes @p fm for a decision procedure that goes on with @p fm
 * itself when normalization fails.
 * @tparam node Tree node type.
 * @param r The report, or result, of the caller; it takes the report of the
 * normalization, as a rejected candidate saying @p why when it fails.
 * @param fm The formula to normalize.
 * @param why Why the candidate is rejected when normalization fails.
 * @return The normalized formula; @p fm when normalization fails or
 * gives no formula.
 */
template <NodeType node>
tref normalize_or_keep(auto& r, tref fm, std::string_view why);

/**
 * @brief Fold trivial quantifiers and what the construction hooks fold in a WFF.
 *
 * Builds the formula again with the hooks on, and takes `ex x` and `all x` off
 * `T` and `F`, bottom-up. Such residues are left by substitution-based
 * eliminations, which rebuild nodes without running the hooks.
 * @tparam node Tree node type.
 * @param fm Formula to simplify.
 * @return Simplified formula.
 *
 * @par Example
 * @code{.cpp}
 * // ex x T -> T ; a non-trivial quantifier body is left untouched
 * // (see the FoldTrivialQuantifiers suite in tests/unit/test_normal_forms.cpp).
 * tref x = build_variable<node_t>("x", tau_type_id<node_t>());
 * tref fm1 = tau::build_wff_ex(x, tau::_T(), false);
 * CHECK( tau::get(fold_trivial_quantifiers<node_t>(fm1)).equals_T() );
 *
 * tref fm2 = get_nso_rr("ex x x = 0.").value().main->get();
 * tref res2 = fold_trivial_quantifiers<node_t>(fm2);
 * CHECK( tau::get(res2).find_top(is_quantifier<node_t>) != nullptr );
 * @endcode
 */
template <NodeType node>
tref fold_trivial_quantifiers(tref fm);

/**
 * @brief Normalize a non-temporal formula.
 *
 * Assumes the formula contains no `always`/`sometimes` quantifiers. Applies
 * `anti_prenexing::anti_prenex` under its default time limit, the
 * `normalize-timeout` option. Cached under `TAU_CACHE` as for `normalize`,
 * in separate tables.
 *
 * When the entry passed that time limit, or the algebra cut off a question
 * of the entry, and the result still holds a quantifier, the budget is
 * reported as exhausted (`note_time_budget_exhausted`, bounded_call.h) with
 * the normalizer's or the algebra's message.
 *
 * `tau::reget` is deliberately not applied to the result: it would strip the
 * explicit bitwidth subtypes of bitvector-typed nodes.
 *
 * The BA constants are fused (`fuse_constants`), then a BA offering
 * arithmetic widening (see `pack_widen_arithmetic`, ba_pack_traits.h)
 * elaborates the formula's atoms.
 *
 * @tparam node Tree node type.
 * @param fm Non-temporal formula to normalize; must not be null.
 * @return Normalized formula; an `invalid_argument` error for a null @p fm,
 * an `internal_error` when the widening answers no formula (an atom exceeds
 * the width cap), or the error of a failing step.
 *
 * @par Example
 * @code{.cpp}
 * // See the "Normalizer" test case "8" in
 * // tests/integration/test_integration-wff_normalization.cpp.
 * tref fm = get_nso_rr(
 *     "{ !i5[t] = <:x> || o5[t] = <:y> } : tau = u[0].").value().main->get();
 * tref res = normalize_non_temp<node_t>(fm).value();
 * // tau::get(res).to_str() ==
 * //   "u[0]:tau = { always i5[t]:tau != <:x> || o5[t]:tau = <:y> }:tau"
 * @endcode
 */
template <NodeType node>
result<tref> normalize_non_temp(tref fm) { return normalize_non_temp_for<node>(fm, {}); }

/**
 * @brief Evaluates `fex x f` to `f[x:=0] | f[x:=1]` and `fall x f` to
 * `f[x:=0] & f[x:=1]` wherever the body is Boolean, and gives every binder it
 * must keep a name that occurs nowhere else in @p fm.
 *
 * A caller that Boole-decomposes a term runs it first: the decomposition
 * substitutes a variable without regard to a functional binder of the same
 * name. Where the body applies a term with the bound variable, as in x(0),
 * the value is the one of second_order::resolve_values. A body with
 * arithmetic, casts, min/max, a call over the bound variable, an application
 * that cannot be read or a nested functional quantifier keeps its quantifier;
 * such a binder is renamed (`fq<N>`) only when its name also occurs free in @p fm.
 * @tparam node Tree node type.
 * @param fm Formula to rewrite.
 * @return The rewritten formula, or @p fm itself when it has no functional
 * quantifier.
 */
template <NodeType node>
tref eliminate_functional_quantifiers(tref fm);

/**
 * @brief @p fm with each closed part of it that holds a functional quantifier
 * (`fex x t`, `fall x t`) replaced by its truth value, where the algebra that
 * owns its types decides it.
 *
 * The elimination of quantifiers reads a functional quantifier only over a
 * Boolean body, and leaves a scope that holds one over arithmetic
 * (`ex b (fex x (x + b)) = 0` over bitvectors) as it is, closed or not. The
 * algebra decides a closed one whole (pack_decide_closed). A part that it
 * leaves undecided stays.
 * @tparam node Tree node type.
 * @param fm Formula the elimination gave.
 * @return The formula with the decided parts replaced.
 */
template <NodeType node>
tref decide_closed_functional_parts(tref fm);

/**
 * @brief @p fm without a data quantifier over time whose variable has
 * finitely many values (is_finite_quantifier_over_time: bool, bv[n]).
 *
 * This is the expansion used for printed normal forms and for a carried
 * past. A decision or a program uses temporal_binders::prepare, which can
 * find an equivalent formula without listing the values.
 *
 * A data quantifier binds one value for its whole scope, at every step the
 * temporal operators there read. After the exchanges of
 * commute_quantifiers_over_time, which hold for every type, each such
 * quantifier left is replaced by its expansion: the conjunction (`all`) or
 * disjunction (`ex`) of its scope with each value of the type, in the
 * order its algebra lists them (pack_first_value, pack_next_value), put in
 * place of the free occurrences of the variable. A value is a constant, so
 * it reads the same at every step: a stream read beside the quantifier
 * (`ex y (y = i1[t] && F(o1[t] = y))`) keeps its step, and no read moves
 * under a temporal operator. Inner quantifiers are expanded first, and the
 * operands of a conjunction or disjunction without the variable are left
 * out of its scope by the exchanges, so each instance holds only the part
 * that reads the variable.
 *
 * The expansion holds a copy per value: 2^n for bv[n]. It is built one
 * value at a time, and the tree store checks the user's time and memory
 * limits for each node it builds, so a wide type stops at a limit the user
 * set with that limit's answer. Quantifiers of other types stay.
 * @tparam node Tree node type.
 * @param fm Formula to rewrite.
 * @return The rewritten formula, @p fm itself when it has no such
 * quantifier; an internal error when the algebra of a type breaks its
 * listing of the values.
 */
template <NodeType node>
result<tref> eliminate_quantifiers_over_time(tref fm);

/**
 * @brief Build a fresh uninterpreted constant of the given BA type not present in `fm`.
 *
 * Scans the `uconst_name` nodes in `fm` spelled `:<name><digits>` and
 * combines the largest such index (0 when none) with a process-wide,
 * mutex-guarded per-family counter, returning `name<i>` one past whichever is
 * larger. A suffix too long for `int` is ignored.
 * @tparam node Tree node type.
 * @param fm Formula to inspect for existing uninterpreted constants.
 * @param name Base name prefix for the new constant.
 * @param type BA type identifier for the new constant node.
 * @return A fresh uninterpreted constant node.
 *
 * @par Example
 * @code{.cpp}
 * // Existing ":split1" and ":split3" -> next fresh name is ":split4"
 * // (see the GetNewUninterpretedConstant suite in
 * // tests/unit/test_normal_forms.cpp).
 * tref c1 = build_bf_uconst<node_t>("", "split1", tau_type_id<node_t>());
 * tref c3 = build_bf_uconst<node_t>("", "split3", tau_type_id<node_t>());
 * tref fm = tau::build_bf_or(c1, c3);
 * tref result = get_new_uninterpreted_constant<node_t>(fm, "split", tau_type_id<node_t>());
 * trefs names = tau::get(result).select_top(is<node_t, tau::uconst_name>);
 * // names.size() == 1 && tau::get(names[0]).get_string() == ":split4"
 * @endcode
 */
template <NodeType node>
tref get_new_uninterpreted_constant(tref fm, const std::string& name, size_t type);

/**
 * @brief Check that a formula does not use Boolean combinations of models.
 *
 * What is actually checked: nested `wff_always` only — any formula
 * containing `wff_sometimes` or another full-LTL operator
 * (U/R/W/S/T) anywhere is exempted by the outer scan and
 * returns `true` unconditionally (those manage their own temporal scope),
 * so e.g. `(sometimes a) && (sometimes b)` passes the predicate. Otherwise a
 * formula passes when it is a single top-level `always` with no temporal
 * quantifier below it, or has no temporal quantifier at all. Besides DBG
 * asserts, the LTL(ABA) fast path reads it.
 * @tparam node Tree node type.
 * @param n Formula to inspect; must not be null.
 * @return `true` if no Boolean combination of models is present; an
 * `invalid_argument` error for a null @p n.
 *
 * @par Example
 * @code{.cpp}
 * // A single top-level "always" satisfies the predicate; conjoining two
 * // "always"-wrapped models violates it
 * // (see the HasNoBooleanCombsOfModels suite in tests/unit/test_normal_forms.cpp).
 * tref fm1 = get_nso_rr("always x = 0.").value().main->get();
 * CHECK( has_no_boolean_combs_of_models<node_t>(fm1).value() );
 *
 * tref fm2 = get_nso_rr(
 *     "(always x = 0) && (always y = 0).").value().main->get();
 * CHECK( !has_no_boolean_combs_of_models<node_t>(fm2).value() );
 * @endcode
 */
template <NodeType node>
result<bool> has_no_boolean_combs_of_models(tref n);

/**
 * @brief Determine whether a non-temporal NSO formula is satisfiable.
 *
 * Wraps all free variables and captures of `n` with existential quantifiers,
 * a capture through a fresh variable of its type, normalizes via
 * `normalize_non_temp`, and returns `true` if the result is `T`. A
 * conjunction of `capture = 0` / `capture != 0` atoms, one free capture each,
 * of a type that is a Boolean algebra (no non-ABA omega-categorical one), is
 * decided directly without normalization; the option
 * `lean-decide-crosscheck` runs the normalization as well and
 * reports an `internal_error` if the two disagree.
 * @tparam node Tree node type.
 * @param n Non-temporal formula to test (must not contain `always`/`sometimes`).
 * @return `true` if satisfiable, `false` if not; an error (UNKNOWN,
 * `code::solver_error`) when normalization leaves the closed formula
 * undecided, the user's `not_found` error of `refuse_unresolved_calls`
 * when what it leaves holds a call no definition applies to,
 * `internal_error` when normalization fails, `invalid_argument` for a
 * null @p n.
 *
 * @par Example
 * @code{.cpp}
 * tref fm1 = get_nso_rr("x = 0.").value().main->get();
 * CHECK( is_non_temp_nso_satisfiable<node_t>(fm1).value() );
 *
 * tref fm2 = get_nso_rr("x = 0 && x != 0.").value().main->get();
 * CHECK( !is_non_temp_nso_satisfiable<node_t>(fm2).value() );
 * @endcode
 */
template <NodeType node>
result<bool> is_non_temp_nso_satisfiable(tref n);

/**
 * @brief `is_non_temp_nso_satisfiable` where nothing else answers any more.
 *
 * What normalization leaves with a quantifier goes on to the decision loop
 * (docs/design/decision_loop.md), which can take long where normalization gives up at
 * once. So a caller asks all it has besides first (`path_answers`).
 */
template <NodeType node>
result<bool> is_non_temp_satisfiable_to_the_end(tref n);

/**
 * @brief Checks whether a non-temporal NSO formula is unsatisfiable.
 *
 * Wraps the free variables and captures of `n` with existential quantifiers,
 * as `is_non_temp_nso_satisfiable` does, normalizes via `normalize_non_temp`,
 * and returns `true` if the result is `F`.
 * @tparam node Tree node type.
 * @param n The non-temporal formula to test (must not contain
 * `always`/`sometimes`).
 * @return `true` if the formula is unsatisfiable, `false` if it is
 * satisfiable; an error (UNKNOWN, `code::solver_error`) when normalization
 * leaves it undecided, the user's `not_found` error of
 * `refuse_unresolved_calls` when what it leaves holds a call no definition
 * applies to, `internal_error` when normalization fails,
 * `invalid_argument` for a null @p n.
 *
 * @par Example
 * @code{.cpp}
 * tref fm = get_nso_rr("x = 0 && x != 0.").value().main->get();
 * CHECK( is_non_temp_nso_unsat<node_t>(fm).value() );
 * @endcode
 */
template <NodeType node>
result<bool> is_non_temp_nso_unsat(tref n);

/**
 * @brief Find a relative offset in a definition that its head cannot bind.
 *
 * A head declaring no offsets binds no offset variable, so a reference in the
 * body carrying a relative offset is free — `f(x) := o1[n] = r[n](x)` has
 * nothing to give `n` a value. Expanding such a definition can only put a
 * relative offset into the main formula, which `is_valid` rejects; but the
 * expansion is driven by that very offset (`r[n]` → `r[n-1]` → `r[n-1-1]` →
 * …) and never terminates, so the main never gets far enough to be checked.
 * Callers reject the definition up front instead.
 *
 * Offsets on stream variables (`o1[n]`) are unaffected: those are resolved per
 * time step by the interpreter, not by unfolding a definition.
 * @tparam node Tree node type.
 * @param head The definition's head (its `ref`, or a node wrapping one).
 * @param body The definition's body.
 * @return The offending `ref` node, or `nullptr` when the definition is fine.
 *
 * @par Example
 * @code{.cpp}
 * // `f` declares no offset, so the `n` in `r[n](x)` is unbound
 * auto spec = get_nso_rr("r[0](x) := 1. r[n](x) := r[n-1](x)'."
 *     "f(x) := o1[n] = r[n](x). f(1).").value();
 * const auto& f = spec.rec_relations[2];
 * CHECK( get_unbindable_relative_offset<node_t>(
 *     f.first->get(), f.second->get()) != nullptr );
 * // `r` declares `[n]`, which binds the `n-1` in its own body
 * const auto& r = spec.rec_relations[1];
 * CHECK( get_unbindable_relative_offset<node_t>(
 *     r.first->get(), r.second->get()) == nullptr );
 * @endcode
 */
template <NodeType node>
tref get_unbindable_relative_offset(tref head, tref body);

/**
 * @brief Check whether two non-temporal NSO formulas are logically equivalent.
 *
 * A top-level `always` is stripped from each side first. Then:
 *   1. Structural equality answers `true`.
 *   2. When either reaches a `ref` through single-child nodes (a call,
 *      or a call under `!`, `F`, `G`, ...), the answer is `false`: such
 *      a formula is compared as a tree only, by step 1. The call it
 *      reaches is not the formula, so `!p(x)` is not equivalent to
 *      `p(x)`.
 *   3. Otherwise `all vars (n1 -> n2)` and `all vars (n2 -> n1)` are
 *      normalized with `normalize_non_temp`.
 *
 * DBG-asserts that neither formula uses Boolean combinations of models.
 * @tparam node Tree node type.
 * @param n1 First formula.
 * @param n2 Second formula.
 * @return `true` if `n1` and `n2` are equivalent, `false` if they are not;
 * an error when normalization fails or leaves a direction undecided, which
 * is no answer: a caller that read it as "not equivalent" would act on a
 * guess.
 *
 * @par Example
 * @code{.cpp}
 * // x=0 and !(x!=0) are equivalent, but structurally different
 * // (see the AreNsoEquivalentAndIsNsoImpl suite in
 * // tests/unit/test_normal_forms.cpp).
 * tref n1 = get_nso_rr("x = 0.").value().main->get();
 * tref n2 = get_nso_rr("!(x != 0).").value().main->get();
 * CHECK( are_nso_equivalent<node_t>(n1, n2).value() );
 *
 * tref n3 = get_nso_rr("y = 0.").value().main->get();
 * CHECK( !are_nso_equivalent<node_t>(n1, n3).value() );
 * @endcode
 */
template <NodeType node>
result<bool> are_nso_equivalent(tref n1, tref n2);

/**
 * @brief Check whether `n1` implies `n2` as non-temporal NSO formulas.
 *
 * Decides the validity of `all x. (n1 => n2)` (with `x` ranging over all
 * free variables). A top-level `always` is stripped from each side, equal
 * sides answer `true`, and consequent conjuncts that are literally
 * antecedent conjuncts are dropped. The conjuncts of both sides are then
 * grouped into variable-disjoint components and each component's
 * implication is normalized on its own, an unsatisfiable other component's
 * antecedent being checked only on demand; with at most two conjuncts in
 * all, the whole implication is normalized in one piece.
 * @tparam node Tree node type.
 * @param n1 Antecedent formula; must not be null.
 * @param n2 Consequent formula; must not be null.
 * @return `true` if `n1 => n2` is valid, `false` if not; an error
 * (UNKNOWN, `code::solver_error`) when normalization leaves an implication
 * undecided, the user's `not_found` error of `refuse_unresolved_calls`
 * when what it leaves holds a call no definition applies to,
 * `internal_error` when it fails, `invalid_argument` for a null argument.
 *
 * @par Example
 * @code{.cpp}
 * // x=0 && y=0 implies x=0, but not vice versa (y is unconstrained)
 * // (see the AreNsoEquivalentAndIsNsoImpl suite in
 * // tests/unit/test_normal_forms.cpp).
 * tref n1 = get_nso_rr("x = 0 && y = 0.").value().main->get();
 * tref n2 = get_nso_rr("x = 0.").value().main->get();
 * CHECK( is_nso_impl<node_t>(n1, n2).value() );
 * CHECK( !is_nso_impl<node_t>(n2, n1).value() );
 * @endcode
 */
template <NodeType node>
result<bool> is_nso_impl(tref n1, tref n2);

/**
 * @brief Normalize a formula with temporal simplifications.
 *
 * Full normalization pipeline including:
 *   1. `normalize` (with temporal quantifiers); its `always` placement
 *      merges `(G A) && (G B)` into `G(A && B)`, load-bearing (without it
 *      the second G is dropped downstream, which can flip a satisfiable
 *      spec).
 *   2. `fold_trivial_quantifiers` (remove vacuous quantifiers after substitution).
 *   3. Application of registered function/predicate definitions until none
 *      applies (one that comes back to an earlier form is an error; one that keeps
 *      growing runs until a limit of the command is reached).
 *   4. Each term passes `normalize_ba`; a term whose normalization fails
 *      stays as it is, with a warning.
 *   5. A formula left without temporal quantifiers, or whose temporal layer
 *      is left as written (`temporal_layer_left_as_written`: a full-LTL
 *      operator, or nested temporal operators reading step t only), is
 *      returned as is; otherwise the temporal layer is put in reduced
 *      DNF (`temporal_layer_to_dnf`, `merge_clause_always_statements`,
 *      `reduce`), and each of its clauses
 *      (`expression_paths`) gets its `always` members merged into one (its
 *      terms passing `normalize_ba` again) and its implied
 *      `always`/`sometimes` parts removed, and the result is the
 *      disjunction of the paths.
 *
 * The BA constants are fused (`fuse_constants`), then a BA offering
 * arithmetic widening (see `pack_widen_arithmetic`, ba_pack_traits.h)
 * elaborates the atoms, all before step 0.
 *
 * @tparam node Tree node type.
 * @param fm Formula to normalize; must not be null.
 * @return Fully normalized formula; an `invalid_argument` error for a null
 * @p fm, an `internal_error` when the widening answers no formula (an atom
 * exceeds the width cap) or normalization fails, or the error of a failing
 * step.
 *
 * @par Example
 * @code{.cpp}
 * // Same pipeline that backs normalizer(tref) (a thin wrapper around this
 * // function): a tautology reduces to T.
 * tref fm = get_nso_rr("x = 0 || x != 0.").value().main->get();
 * CHECK( tau::get(normalize_with_temp_simp<node_t>(fm).value()).equals_T() );
 * @endcode
 */
template <NodeType node>
result<tref> normalize_with_temp_simp(tref fm) {
	return normalize_with_temp_simp<node>(fm, {});
}

/**
 * @brief Normalize a Boolean function that has no recurrence relation.
 *
 * Applies `syntactic_path_simplification` followed by `bf_reduced_dnf`.
 * Also resolves any present function/predicate definitions iteratively, as
 * `normalize_with_temp_simp` does.
 * @tparam node Tree node type.
 * @param bf Boolean function (without recurrence relations).
 * @return Normalized Boolean function in reduced DNF, or the error of the
 * reduction or of a definition expansion that never settles.
 *
 * @par Example
 * @code{.cpp}
 * // "1 & 0" -> bf_f ; "X | X'" -> bf_t
 * // (see the "True and False" and "X or X'" cases in
 * // tests/integration/test_integration-bf_normalization.cpp).
 * auto pbf = parse_bf();
 * tref fm1 = tau::get("1 & 0", pbf);
 * auto nso_rr1 = get_nso_rr<node_t>(fm1).value();
 * tref res1 = bf_normalizer_without_rec_relation<node_t>(nso_rr1.main->get()).value();
 * CHECK( tau::get(res1).child_is(tau::bf_f) );
 *
 * tref fm2 = tau::get("X | X'", pbf);
 * auto nso_rr2 = get_nso_rr<node_t>(fm2).value();
 * tref res2 = bf_normalizer_without_rec_relation<node_t>(nso_rr2.main->get()).value();
 * CHECK( tau::get(res2).child_is(tau::bf_t) );
 * @endcode
 */
template <NodeType node>
result<tref> bf_normalizer_without_rec_relation(tref bf);

/**
 * @brief Normalize a Boolean function that includes recurrence relations.
 *
 * Unfolds the recurrence with `nso_rr_apply` (which transforms reference
 * arguments to captures, calculates all fixed points via
 * `calculate_all_fixed_points` and applies the rules with `step`), and
 * delegates to `bf_normalizer_without_rec_relation` for the final normalization.
 * @tparam node Tree node type.
 * @param bf Recurrence relation structure containing the Boolean function.
 * @return Normalized Boolean function, or the error of either stage.
 *
 * @par Example
 * @code{.cpp}
 * // h(X):tau := 1., query h(Y): unfolds the recurrence to just "1"
 * // (see "Simple case (y1)" in tests/integration/test_integration-bf_normalization.cpp).
 * auto nso_rr = get_bf_nso_rr("h(X):tau := 1.", "h(Y)").value();
 * tref res = bf_normalizer_with_rec_relation<node_t>(nso_rr).value();
 * CHECK( tau::get(res).child_is(tau::bf_t) );
 * @endcode
 */
template <NodeType node>
result<tref> bf_normalizer_with_rec_relation(const rr<node> &bf);

/**
 * @brief Full normalizer for a recurrence relation.
 *
 * Combines `nso_rr_apply` (to unfold the recurrence) with
 * `normalize_with_temp_simp` (to normalize the resulting formula including
 * temporal simplifications). When `rule_counting` is set, the per-rule hit
 * counts are flushed into the returned report.
 * @tparam node Tree node type.
 * @param nso_rr The complete recurrence relation structure.
 * @return Fully normalized formula, or an `internal_error` report when the
 * recurrence cannot be applied or normalization fails.
 *
 * @par Example
 * @code{.cpp}
 * // See the "Normalizer" test case "1" in
 * // tests/integration/test_integration-wff_normalization.cpp.
 * const char* sample =
 *     "all a,b,c,d a'c|b'd = 0 <-> a & b' & d | a' & c | b' & c' & d = 0.";
 * auto nso_rr = get_nso_rr(sample).value();
 * tref res = normalizer<node_t>(nso_rr).value();
 * CHECK( tau::get(res).child_is(tau::wff_t) );
 * @endcode
 */
template <NodeType node>
result<tref> normalizer(const rr<node>& nso_rr);

/**
 * @brief Full normalizer for a plain formula (no recurrence relation).
 *
 * Convenience overload that wraps `normalize_with_temp_simp`, flushing the
 * per-rule hit counts into the report when `rule_counting` is set.
 * @tparam node Tree node type.
 * @param fm Formula to normalize; must not be null.
 * @return Fully normalized formula; an `invalid_argument` error for a null
 * @p fm, an `internal_error` when normalization fails.
 *
 * @par Example
 * @code{.cpp}
 * tref fm = get_nso_rr("x = 0 || x != 0.").value().main->get();
 * CHECK( tau::get(normalizer<node_t>(fm).value()).equals_T() );
 * @endcode
 */
template <NodeType node>
result<tref> normalizer(tref fm);

/**
 * @brief Refuses a call in the formula @p fm, its definitions applied, whose name has a
 * definition that does not take it, and a value that stands for a formula. A call of a
 * name without a definition stays.
 * @tparam node Tree node type.
 * @param fm The formula.
 * @return @p fm, or the error of `refuse_unresolved_calls` or `refuse_value_as_formula`.
 */
template <NodeType node>
result<tref> refuse_calls_beside_definitions(tref fm);

/**
 * @brief @p ask of @p fm with no quantifier over an argument of a call without a
 * definition.
 *
 * Such a call is one letter, as a definition given later can say anything of it, and a
 * quantifier over its argument cannot be eliminated. Where one stays, the name takes its
 * type from its calls and is the free Boolean function that `f:bf<sbf>[2->1]` writes, so
 * that its values at 0 and 1 give it, and @p fm is asked anew. The other calls stay as
 * they are. A definition given later has to be such a function where the answer is read
 * (functions_as_defined).
 * @tparam node Tree node type.
 * @param fm A formula or a term, its definitions applied.
 * @param rules The definitions applied to it, as given to `nso_rr_apply`. A call that one
 *        of them can still take (an index without a value) is left alone.
 * @param ask From a formula or term to a `result<tref>`, a normal form.
 * @param eliminated The quantifiers that @p ask eliminates. One with a temporal operator
 *        in its scope can stay, over a function with its type.
 * @param require_progress Refuse a temporal quantifier still binding an argument
 *        of a function inferred on a retry. qelim reports partial elimination itself.
 * @return What @p ask gives last. A `type_error` where the calls of the name have two
 * types or one that is no Boolean algebra; the `not_found` error of
 * `refuse_unresolved_calls` for a call that is none of a function: a predicate, one with
 * an index or a `fallback`, or one that a definition of its name does not take.
 */
template <NodeType node, typename F>
result<tref> with_types_from_calls(tref fm, const rewriter::rules& rules, F&& ask,
	bool (*eliminated)(tref) = is_logical_or_functional_quant<node>,
	bool require_progress = false);

/**
 * @brief The clauses of a conjunction in groups that share no output stream
 * and no uninterpreted constant, the parts of a specification.
 *
 * The groups come in the order of their first clauses, and so do the clauses
 * of a group. A clause that names neither an output nor a constant stays with
 * the first group.
 * @tparam node Tree node type.
 * @param clauses Conjuncts to group.
 */
template <NodeType node>
std::vector<trefs> parts_by_outputs(const trefs& clauses);

/**
 * @brief The body of an `always` statement as clauses that share no output,
 * where a guard stands around several of them.
 *
 * The start at step 0 writes the guard of a read back around the whole body,
 * so `always (A && B)` arrives as `[t <= 0] || (A && B)`: one clause, although
 * A and B were written as two. Each part of the conjunction takes the guard
 * for itself, which says the same at every step. A guard within the guard, as
 * where A and B were written behind one `[t > 1] ->`, is taken off the same way.
 * An operand that reads a stream is a condition of the specification and no
 * guard: the clause under it stays as it was written.
 * @tparam node Tree node type.
 * @param body Body of an `always` statement, or one conjunct of it.
 * @return The clauses, or @p body alone where there is nothing to split.
 */
template <NodeType node>
trefs clauses_behind_guard(tref body);

/**
 * @brief The clauses of a specification as a run makes its parts of them.
 *
 * They are the statements of the conjunction @p fm, and of each `always` the clauses
 * of its body, taken out of a guard that stands around several
 * (clauses_behind_guard).
 * @tparam node Tree node type.
 * @param fm Specification.
 */
template <NodeType node>
trefs clauses_of_specification(tref fm);

/**
 * @brief The normal form of a specification that a run plays or an update
 * brings, with the parts that its text has.
 *
 * Which clause speaks of which output is decided by the text. The normal form
 * names equal terms by one of them, so `o8 = i && o1 = i` can become
 * `o1 = o8 && o8 = i`: the clause of o8 then belongs to the part of o1, and an
 * update of o1 would revise it. So can `o8 = i && (i = 0 || o1 = 1)`, as
 * `o8 = i && (o8 = 0 || o1 = 1)`. Where a clause of the normal form names
 * outputs of two parts of @p fm, each part is normalized on its own.
 * @tparam node Tree node type.
 * @param fm Formula to normalize; must not be null.
 * @return As `normalizer(tref)`.
 */
template <NodeType node>
result<tref> normalizer_keeping_parts(tref fm);

/**
 * @brief Normalize temporal quantifiers (`always`/`sometimes`) in a formula.
 *
 * The temporal layer is scoped first (`scope_temporal_layer`). A
 * formula holding a full-LTL operator then has its temporal-free
 * parts normalized and is returned with its temporal layer as it is, unless
 * that removed its last such operator. A formula without temporal variables
 * is one temporal-free part, without `always`/`sometimes` wrappers.
 *
 * Otherwise one walk goes up the temporal layer, the `&&`/`||` structure
 * above the temporal quantifiers, with negations pushed onto the
 * quantifiers (`!always φ` is `sometimes !φ`). A `sometimes` over a
 * time-free body becomes `always`. At each `&&`/`||` chain, with `k` the
 * deepest lookback of a member (`get_deepest_lookback`):
 *  - equal members, by the key `sometimes β` ≡ `!always !β`
 *    (`sometimes_as_negated_always`), are one; in a `&&` chain a member
 *    beside its dual decides the chain; a member of the other connective
 *    holding a member of the chain is absorbed;
 *  - in a `&&` chain the `always` members merge into one
 *    (`flatten_always_conjuncts`), unless one `always` body holds `always` or
 *    `sometimes`;
 *  - in a `&&` chain the body of each `sometimes` member is simplified with
 *    the conjuncts of an `always` body of no greater `k` in force
 *    (`syntactic_path_simplification_under`), kept only when its `k` stays;
 *    `sometimes a && sometimes b` drops `sometimes b` when `a ⊨ b` and
 *    `k_b ≤ k_a`; in a `||` chain `always a || always b` drops `always a`
 *    when `a ⊨ b` and `k_b ≥ k_a` (`literal_conjuncts_entail`).
 *
 * A result left without temporal variables loses every `always` and
 * `sometimes`. The wrappers at its root are peeled off without another
 * normalization, since the walk normalized the body below them; when a
 * wrapper below them is dropped too, the result is one temporal-free part.
 *
 * When `normalize_scopes` is `true`, the temporal-free parts of a formula
 * with an LTL operator, each body below a temporal quantifier,
 * merged ones included, the members of a chain without a temporal operator
 * (as one part), the scope of a data quantifier that stays around time, a
 * formula without temporal variables and the
 * temporal-free part of the drop go through `normalize_parts` with
 * `normalize_non_temp`; when `false` they stay as they are, and the
 * wrappers are dropped all the same.
 *
 * @tparam node Tree node type.
 * @tparam normalize_scopes When `true` (default) also normalize inner formulas.
 * @param fm Formula to normalize.
 * @return Formula with normalized temporal quantifiers, or the error of the
 * placement, a key or a part.
 *
 * @par Example
 * @code{.cpp}
 * // "(always o1[t] = 0) && (sometimes o1[t] != 0)": the sometimes member is
 * // the dual of the always member, so the conjunction is F.
 * tref fm = get_nso_rr(
 *     "(always o1[t] = 0) && (sometimes o1[t] != 0).").value().main->get();
 * tref res = normalize_temporal_quantifiers<node_t>(fm).value();
 * CHECK( tau::get(res).equals_F() );
 * @endcode
 */
template <NodeType node, bool normalize_scopes = true>
result<tref> normalize_temporal_quantifiers(tref fm) {
	return normalize_temporal_quantifiers<node, normalize_scopes>(fm, {});
}

/**
 * @brief Whether the temporal layer of @p fm is left as written, for the
 * LTL pipeline to read: @p fm has a U, R, W, S or T,
 * or an always or sometimes over another temporal
 * operator while every stream is read at step t (no lookback, no fixed
 * step) and every time constraint sits in a top-level always or sometimes
 * statement that shares no stream, variable or uninterpreted constant,
 * directly or through other statements, with a statement that has a nested
 * temporal operator.
 *
 * `normalize_with_temp_simp` returns such a formula after
 * `normalize_temporal_quantifiers` and does not read its temporal layer as a
 * DNF.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 */
template <NodeType node>
bool temporal_layer_left_as_written(tref fm);

} // namespace idni::tau_lang

#include "normalizer.tmpl.h"
#include "decision_loop.h"

#endif // __IDNI__TAU__NORMALIZER_H__
