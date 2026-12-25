// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file normal_forms.h
 * @brief Normal-form conversion interfaces and supporting Tau formula helpers.
 *
 * This file declares the core normal-form conversion APIs, traversal cache
 * enums, and helper types used by Tau's normal-form algorithms. Shared
 * transformation utilities are declared in normal_forms_transformations.h,
 * while template implementations remain in normal_forms.tmpl.h.
 */

#ifndef __IDNI__TAU__NORMAL_FORMS_H__
#define __IDNI__TAU__NORMAL_FORMS_H__

#include <list>
#include <numeric>

#include "normal_forms_transformations.h"
// Anti-prenexing declarations must precede normal_forms.tmpl.h, since the
// latter's definitions use them.
#include "antiprenexing/antiprenexing.h"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------

/// @cond FORWARD_DECL
template <NodeType node>
struct bf_reduce_canonical;

template <NodeType node>
result<tref> syntactic_formula_simplification(tref formula);

template <NodeType node, bool is_wff = true, bool fuse_atoms = true>
tref push_negation_one_in(tref fm);

template <NodeType node>
tref shift_io_vars_in_fm(tref fm, const auto& io_vars, const int_t shift);

template <NodeType node>
tref shift_const_io_vars_in_fm(tref fm, const auto& io_vars, const int_t shift);

template <NodeType node>
tref always_conjunction(tref fm1_aw, tref fm2_aw);

template <NodeType node>
tref merge_clause_always_statements(tref fm);

template <NodeType node>
result<tref> temporal_layer_to_dnf(tref fm, bool merge);

template <NodeType node>
tref squeeze_positives(tref n, size_t type_id);

template <NodeType node>
tref replace_free_vars_by(tref fm, tref val);

template <NodeType node>
result<tref> reduce_beside_always_parts(tref fm);

namespace anti_prenexing {
template <NodeType node>
bool is_read_at_corners(size_t type);
} // namespace anti_prenexing
/// @endcond

/**
 * @brief Lexicographic ordering over variables, used to fix a canonical
 * variable order when reducing Boolean functions to DNF (see `bf_reduced_dnf`).
 *
 * Compares the printed forms of the two trees; memoized in a tree cache when
 * `TAU_CACHE` is defined.
 * @tparam node Tree node type.
 */
template <NodeType node>
auto lex_var_comp = [](tref x, tref y) {
#ifdef TAU_CACHE
	using cache_t = std::map<std::pair<tref, tref>, bool,
				subtree_pair_less<node, tref>>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find({x,y}); it != cache.end())
		return it->second;
#endif // TAU_CACHE
	// TODO (QUESTION) strings have unique id, use .data() instead?
	auto xx = tree<node>::get(x).to_str();
	auto yy = tree<node>::get(y).to_str();
#ifdef TAU_CACHE
	return cache.emplace(std::make_pair(x, y), xx < yy).first->second;
#endif // TAU_CACHE
	return xx < yy;
};

/**
 * @brief Predicate that classifies a wff node as a BDD variable.
 *
 * In BDD-based DNF/CNF reductions of well-formed formulas a `wff` node is
 * treated as an atomic BDD variable when its child is `bf_eq`, the ordering
 * comparisons `bf_lt` and `bf_lteq`, `wff_ref`, `wff_ex`, `wff_all`,
 * `constraint`, or one of the temporal scopes (`wff_sometimes`,
 * `wff_always`, `wff_until`, `wff_release`, `wff_weak_until`, `wff_since`,
 * `wff_trigger`).
 *
 * The classification has to cover *every* atom kind that can reach `reduce`,
 * not just the ones it can reason about. An atom missing from this set matches
 * no branch of `clause_to_vector`, which then simply descends past it: the atom
 * never enters the clause's path vector and `build_reduced_formula` rebuilds
 * the clause without it. When such an atom is the only one in the formula the
 * variable set comes out empty and `reduce` answers `F` for a satisfiable
 * formula. `dnf_cnf_to_reduced` runs
 * `unequal_to_not_equal` and `order_atoms_to_literals` before reaching this
 * predicate, so every order atom arrives as `bf_lt` or `bf_lteq`, possibly
 * under `wff_neg`; they are listed here and treated as opaque, as
 * `constraint` is. Debug builds assert that no `bf_neq` or other order
 * comparison reaches it.
 * @tparam node Tree node type.
 * @todo Extend for the full grammar.
 */
template <NodeType node>
inline auto is_wff_bdd_var = [](tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	// `n` is a wff wrapper, so the invariant to check is on its child. The
	// caller (dnf_cnf_to_reduced) establishes it with unequal_to_not_equal
	// and order_atoms_to_literals. Asserting `t.is(bf_neq)` instead would
	// be vacuously true and check nothing.
	DBG(assert(!t.child_is(tau::bf_neq));)
	DBG(assert(!t.child_is(tau::bf_nlt) && !t.child_is(tau::bf_nlteq)
		&& !t.child_is(tau::bf_gt) && !t.child_is(tau::bf_gteq)
		&& !t.child_is(tau::bf_ngt) && !t.child_is(tau::bf_ngteq));)
	return t.child_is(tau::bf_eq)
		|| t.child_is(tau::bf_lt)
		|| t.child_is(tau::bf_lteq)
		|| t.child_is(tau::wff_ref)
		|| t.child_is(tau::wff_ex)
		|| t.child_is(tau::wff_sometimes)
		|| t.child_is(tau::wff_always)
		|| t.child_is(tau::wff_all)
		|| t.child_is(tau::constraint)
		// the other temporal scopes are opaque literals too
		// (kept in sync with is_temporal_quantifier)
		|| t.child_is(tau::wff_until)
		|| t.child_is(tau::wff_release)
		|| t.child_is(tau::wff_weak_until)
		|| t.child_is(tau::wff_since)
		|| t.child_is(tau::wff_trigger);
};

/**
 * @internal
 * @brief The atomic formula kinds `boole_normal_form` treats as BDD variables:
 * `bf_eq`, `bf_lt` and `bf_lteq`.
 *
 * Kept as one predicate so the filter that selects them and the consumers
 * that assert on them cannot drift apart: a bitvector comparison, which the
 * construction hooks do not expand, must pass both.
 * @tparam node Tree node type.
 * @param n Tree node to classify.
 * @return Whether @p n is a `wff` whose child is one of those comparisons.
 * @endinternal
 */
template <NodeType node>
bool is_atomic_bdd_var(tref n) {
	using tau = tree<node>;
	if (!tau::get(n).is(tau::wff)) return false;
	switch (tau::get(n)[0].value.nt) {
		case tau::bf_eq:
		case tau::bf_lt:
		case tau::bf_lteq: return true;
		default: return false;
	}
}

/**
 * @brief Predicate that classifies a bf node as a BDD variable.
 *
 * In BDD-based reductions of Boolean functions the following node types are
 * treated as atomic BDD variables: `variable`, `capture`, `bf_ref`,
 * `ba_constant`, `bf_fall`, and `bf_fex`.
 * @tparam node Tree node type.
 */
template <NodeType node>
inline auto is_bf_bdd_var = [](tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.child_is(tau::variable)
		|| t.child_is(tau::capture)
		|| t.child_is(tau::bf_ref)
		|| t.child_is(tau::ba_constant)
		|| t.child_is(tau::bf_fall)
		|| t.child_is(tau::bf_fex);
};

/**
 * @brief Functor that converts a formula to Ordered Normal Form (ONF) w.r.t. a variable.
 *
 * Assumes the body under the quantifier prefix is already in DNF. For each
 * conjunct it rewrites every equality `f = 0` that mentions the
 * variable into the interval `f[var:=0] <= var <= f'[var:=1]`, and every
 * `f != 0` that mentions it into `!(f[var:=0] <= var) || !(var <= f'[var:=1])`,
 * both bounds canonically reduced. Here `a <= b` is inclusion in the Boolean
 * algebra and is built as the equation `a & b' = 0`, never as a `<=` atom: a
 * type with an order of its own (bv) reads that atom as its order. A
 * conjunct containing a non-Boolean term is left unchanged, and so is an atom
 * that is no Boolean function of `var` (is_boolean_in). The quantifier prefix
 * is kept.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct onf_wff {
	/// @brief Construct with the variable to order with respect to; a node
	/// that is not a `bf` is wrapped in one.
	explicit onf_wff(tref _var);
	/// @brief Apply ONF conversion to formula `n`; the report of a failed
	/// `bf_reduce_canonical` when a bound cannot be reduced.
	result<tref> operator()(tref n) const;
private:
	/// @brief Interval-rewrite step for a single DNF conjunct: applies the
	/// `f = 0` / `f != 0` rewrite described above w.r.t. `var`, leaving a
	/// conjunct that contains a non-Boolean term unchanged.
	result<tref> onf_subformula(tref n) const;
	tref var = nullptr;
};

/// @brief Type alias for `onf_wff<node>`.
template <NodeType node>
using onf_wff_t = onf_wff<node>;

/**
 * @brief Convert formula `n` to Ordered Normal Form with respect to `var`.
 *
 * Converts to DNF, applies `onf_wff` once, then converts the result to DNF
 * again. Quantifiers are not taken into account beyond keeping the prefix.
 * @tparam node Tree node type.
 * @param n Formula to convert.
 * @param var The variable that defines the ordering dimension.
 * @return Formula in ONF with respect to `var`, or the error of a DNF
 * conversion or of the reduction of a bound.
 *
 * @par Example
 * @code{.cpp}
 * // "x = y" and "y = x" describe the same equation; ONF w.r.t. x rewrites
 * // both to the same canonical interval form (see the test suite
 * // "normal forms: onf" in tests/unit/test_normal_forms.cpp).
 * tref x = build_variable<node_t>("x", tau_type_id<node_t>());
 * tref fm_lhs = get_nso_rr("x = y.").value().main->get();
 * tref fm_rhs = get_nso_rr("y = x.").value().main->get();
 * tref result_lhs = onf<node_t>(fm_lhs, x).value();
 * tref result_rhs = onf<node_t>(fm_rhs, x).value();
 * // tau::get(result_lhs).to_str() == tau::get(result_rhs).to_str()
 * @endcode
 */
template <NodeType node>
result<tref> onf(tref n, tref var);

/**
 * @brief Reduce a DNF or CNF formula by removing redundant clauses.
 *
 * Works on a wff or a term. Converts the formula to a path representation
 * over its BDD variables (`is_wff_bdd_var` / `is_bf_bdd_var`) via
 * `dnf_cnf_to_reduced`, which merges and drops dominated paths, then rebuilds
 * the formula with negations pushed in. A term containing a non-Boolean
 * operation only gets `syntactic_path_simplification`. Results are memoized
 * when `TAU_CACHE` is defined.
 * @tparam node Tree node type.
 * @tparam is_cnf When `true`, treat `fm` as CNF instead of DNF.
 * @param fm Formula in DNF (or CNF when `is_cnf` is `true`).
 * @return Reduced formula (`T`/`F` or `1`/`0` when it collapses), or the
 * error of the path collection.
 *
 * @par Example
 * @code{.cpp}
 * // A contradiction reduces to F, a tautology to T
 * // (see the test suite "ReduceWff" in tests/unit/test_normal_forms.cpp).
 * tref contradiction = get_nso_rr("x = 0 && x != 0.").value().main->get();
 * tref tautology     = get_nso_rr("x = 0 || x != 0.").value().main->get();
 * CHECK( tau::get(reduce<node_t>(contradiction).value()).equals_F() );
 * CHECK( tau::get(reduce<node_t>(tautology).value()).equals_T() );
 * @endcode
 */
template <NodeType node, bool is_cnf = false>
result<tref> reduce(tref fm);

/**
 * @brief Read a `sometimes` statement by the duality `sometimes φ` ≡
 * `!always !φ`, the key under which reduce and the temporal walk compare it
 * with `always` statements.
 * @tparam node Tree node type.
 * @param n A formula.
 * @return `!always ψ`, ψ the `syntactic_formula_simplification` of `!φ`,
 * when @p n is `sometimes φ`; @p n itself otherwise; or the error of the
 * simplification.
 */
template <NodeType node>
result<tref> sometimes_as_negated_always(tref n);

/**
 * @brief Compute the reduced DNF of a Boolean function.
 *
 * Expands XOR, then enumerates the assignments of the variables
 * (`variable`, `bf_fall` and `bf_fex` children) via `assign_and_reduce` in
 * the lexicographic order `lex_var_comp`, and rebuilds the DNF from the
 * resulting coefficient-path map. Results are memoized when `TAU_CACHE` is
 * defined.
 * @tparam node Tree node type.
 * @param fm Boolean function (`bf` node) to reduce.
 * @param make_paths_disjoint When `true`, skip the `join_paths` merging step
 *        so that every surviving path is explicitly disjoint.
 * @return Reduced DNF of `fm`; `fm` itself when it contains a non-Boolean
 * operation; `0` when no path survives; an error if the reduction yields an
 * inconsistent coefficient map or `assign_and_reduce` fails.
 *
 * @par Example
 * @code{.cpp}
 * // ab|ab' = a(b|b') = a; ab|a'b = (a|a')b = b
 * // (see the test suite "BfReducedDNF" in tests/unit/test_normal_forms.cpp).
 * tref fm1 = get_nso_rr("ab|ab' = 0.").value().main->get();
 * tref bf1 = tau::get(fm1)[0].first();
 * CHECK( tau::get(bf_reduced_dnf<node_t>(bf1).value()).to_str() == "a" );
 *
 * tref fm2 = get_nso_rr("ab|a'b = 0.").value().main->get();
 * tref bf2 = tau::get(fm2)[0].first();
 * CHECK( tau::get(bf_reduced_dnf<node_t>(bf2).value()).to_str() == "b" );
 * @endcode
 */
template <NodeType node>
result<tref> bf_reduced_dnf(tref fm, bool make_paths_disjoint = false);

/**
 * @brief Functor that applies `bf_reduced_dnf` to every top-level `bf` of a tree.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct bf_reduce_canonical {
	/// @brief Apply canonical DNF reduction to every top-level `bf` of `fm`.
	///
	/// @return The reduced tree, or the report of the first failed
	/// `bf_reduced_dnf` (normalization of a BA constant, a corrupt
	/// coefficient map).
	///
	/// @par Example
	/// @code{.cpp}
	/// // A tautology over uninterpreted constants <:a>, <:b>, <:c> reduces to T
	/// // (see the test suite "normal forms: bf_reduce_canonical" in
	/// // tests/unit/test_normal_forms.cpp).
	/// tref fm = bf_reduce_canonical<node_t>()(
	///     tt(tau::get(uninterp_constants_sample))
	///     | tau::spec | tau::main | tau::wff | tt::ref).value();
	/// CHECK( tau::get(fm) == tau::get_T() );
	/// @endcode
	result<tref> operator()(tref fm) const;
};

/**
 * @brief Convert a formula to Disjunctive Normal Form (DNF).
 *
 * Pushes negations in (and, for bf, expands XOR), then distributes
 * conjunctions over disjunctions while interleaving `reduce`. For wff it
 * does not descend into the scopes `visit_wff` skips.
 * @tparam node Tree node type.
 * @tparam is_wff `true` for wff, `false` for bf (default: `true`).
 * @param fm Formula to convert.
 * @return Equivalent formula in DNF, or the error of a `reduce`.
 *
 * @par Example
 * @code{.cpp}
 * // x=0 && (y=0 || z=0) distributes to (x=0 && y=0) || (x=0 && z=0)
 * // (see the test suite "ToDNF" in tests/unit/test_normal_forms.cpp).
 * tref fm = get_nso_rr("x = 0 && (y = 0 || z = 0).").value().main->get();
 * tref res = to_dnf<node_t, true>(fm).value();
 * // res is a disjunction of the two conjunctions
 * @endcode
 */
template <NodeType node, bool is_wff = true>
result<tref> to_dnf(tref fm);

/**
 * @brief Convert a formula to Conjunctive Normal Form (CNF).
 *
 * Pushes negations in (and, for bf, expands XOR into its conjunctive shape),
 * then distributes disjunctions over conjunctions while interleaving
 * reductions via `reduce<node, true>`.
 * @tparam node Tree node type.
 * @tparam is_wff `true` for wff, `false` for bf (default: `true`).
 * @param fm Formula to convert.
 * @return Equivalent formula in CNF, or the error of a `reduce`.
 *
 * @par Example
 * @code{.cpp}
 * // (x=0||y=0) && (z=0||w=0) is already in CNF
 * // (see the test suite "ToCNF" in tests/unit/test_normal_forms.cpp).
 * tref fm = get_nso_rr("(x = 0 || y = 0) && (z = 0 || w = 0).").value().main->get();
 * tref res = to_cnf<node_t, true>(fm).value();
 * // res is a conjunction of the two disjunctions
 * @endcode
 */
template <NodeType node, bool is_wff = true>
result<tref> to_cnf(tref fm);

/**
 * @brief Convert a formula to Negation Normal Form (NNF).
 *
 * Convenience wrapper around `push_negation_in<node, true>`, memoized when
 * `TAU_CACHE` is defined.
 * @tparam node Tree node type.
 * @param fm Formula to convert.
 * @return Equivalent formula in NNF.
 *
 * @par Example
 * @code{.cpp}
 * // Double negation collapses; De Morgan's law distributes negation over &&
 * // (see the test suite "ToNNF" in tests/unit/test_normal_forms.cpp).
 * tref fm1 = get_nso_rr("!!(a = 0).").value().main->get();
 * tref res1 = to_nnf<node_t>(fm1);
 * // tau::get(res1).to_str() == "a = 0"
 *
 * tref fm2 = get_nso_rr("!(a = 0 && b = 0).").value().main->get();
 * tref res2 = to_nnf<node_t>(fm2);
 * // tau::get(res2).to_str() == "a != 0 || b != 0"
 * @endcode
 */
template <NodeType node>
tref to_nnf(tref fm);

/**
 * @brief Convert a formula to Boole Normal Form (full procedure).
 *
 * The full procedure:
 *   1. Syntactic simplification, then squeeze-absorb.
 *   2. Term Boole decomposition of both sides of every `=` and `!=`.
 *   3. Syntactic simplification again, then `fold_modular_value_cover`.
 *   4. Formula-level Boole decomposition (`rec_boole_decomposition`) over the
 *      atoms `is_atomic_bdd_var` selects outside quantifiers, sorted by
 *      `atm_formula_order_for_simplification`; skipped when there are none.
 * Finally applies `to_nnf` and `simplify_using_equality`. Results and their
 * reports are memoized when `TAU_CACHE` is defined.
 * @tparam node Tree node type.
 * @param formula Formula to normalize.
 * @return Formula in Boole normal form, or the error of a simplification
 * step.
 *
 * @par Example
 * @code{.cpp}
 * // f(0,0)f(0,1)=0 && f(1,1)f(1,0)=0 && (f(1,0)f(1,1)|f(0,1)f(0,0) != 0) is
 * // unsatisfiable: the first two conjuncts force every f(i,j) product to be
 * // 0, contradicting the third (see the test suite "boole_normal_form" in
 * // tests/integration/test_integration-wff_normalization.cpp).
 * tref fm = get_nso_rr(
 *     "f(0, 0)f(0, 1) = 0 && f(1, 1)f(1, 0) = 0 && "
 *     "f(1, 0)f(1, 1)|f(0, 1)f(0, 0) != 0.").value().main->get();
 * tref res = boole_normal_form<node_t>(fm).value();
 * CHECK( tau::get(res).equals_F() );
 * @endcode
 */
template <NodeType node>
result<tref> boole_normal_form(tref formula);

/**
 * @brief Convert a formula to term-level Boole Normal Form.
 *
 * A lighter variant of `boole_normal_form`: steps 1 to 3 without the
 * squeeze-absorb, skipping the formula-level BDD step. Memoized when
 * `TAU_CACHE` is defined.
 * @tparam node Tree node type.
 * @param formula Formula to normalize.
 * @return Formula with all terms in Boole normal form, or the error of a
 * simplification step.
 *
 * @par Example
 * @code{.cpp}
 * // xy|xy' = x(y|y') = x
 * tref fm = get_nso_rr("xy|xy' = 0.").value().main->get();
 * tref res = term_boole_normal_form<node_t>(fm).value();
 * // tau::get(res).to_str() == "x = 0"
 * @endcode
 */
template <NodeType node>
result<tref> term_boole_normal_form(tref formula);

/**
 * @brief Convert a formula to Prenex Normal Form (PNF).
 *
 * Gives a formula `Q1 x1 ... Qn xn matrix`, equivalent to @p n, whose matrix
 * has no `all` or `ex`. The formula is put in negation normal form, every
 * binder is given a name of its own (so none captures another's variable),
 * and the binders are moved out of `&&` and `||`, which is sound because
 * the domain of every type is not empty. The names are then made canonical:
 * the innermost binder is 1. Functional quantifiers (`fall`, `fex`) are
 * terms and stay where they are.
 * @tparam node Tree node type.
 * @param n Formula to convert.
 * @return The prenex form; `code::unsupported_operation` when the formula
 * has both a quantifier and `always`, `sometimes` or another temporal
 * operator (Tau reads it by its temporal layer, so no binder can be moved
 * over or out of such an operator), or a quantifier under another operator
 * it cannot leave; `code::invalid_argument` for a null @p n or one that is
 * not a formula.
 */
template <NodeType node>
result<tref> pnf(tref n);

} // namespace idni::tau_lang

// This is the proper way to include heuristics as the header must be independent
// of the heuristics themselves and also they could need definitions from the
// header (as is the case for a BA's own simplification heuristic). Also, they
// need to be included before the definitions as they can be used in there.
#include "antiprenexing/eliminability.h"
#include "antiprenexing/leaf_clause.h"
#include "antiprenexing/block_atom_profile.h"
#include "antiprenexing/block_squeeze.h"
#include "antiprenexing/boole_atom_analysis.h"
#include "heuristics/replace_at_current_step.h"
#include "heuristics/ex_subs_based_elimination.h"
#include "heuristics/modular_word.h"
#include "heuristics/syntactic_path_simplification.h"
#include "heuristics/trivial_skolem.h"
#include "normal_forms.tmpl.h"
// Must stay after normal_forms.tmpl.h, deliberately breaking the usual
// .h-includes-its-own-.tmpl.h idiom: the anti-prenexing definitions call
// back into helpers that normal_forms.tmpl.h defines without a declaration
// in this header, normalize_atomic_formula_operators and
// atm_formula_order_for_quant_elim among them. Moving this line earlier
// breaks the build.
#include "antiprenexing/eliminability.tmpl.h"
#include "antiprenexing/leaf_clause.tmpl.h"
#include "antiprenexing/antiprenexing.tmpl.h"

#endif // __IDNI__TAU__NORMAL_FORMS_H__
