// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file solver.h
 * @brief Header file for the solver component of the tau-lang project.
 *
 * This file contains the declarations for various solver-related templates
 * and functions. The algorithms and notations used are based on the TABA book
 * (cf. Section 3.2). For more details, refer to the documentation
 * at https://github.com/IDNI/tau-lang/blob/main/docs/taba.pdf.
 */

#ifndef __IDNI__TAU__SOLVER_H__
#define __IDNI__TAU__SOLVER_H__

#include "tau_diagnostics.h"
#include "tau_tree.h"
#include "solver_types.h"

namespace idni::tau_lang {

/// A solution, an exhausted path (nullopt), or a failure to decide it.
template <NodeType node>
using path_result = result<std::optional<solution<node>>>;

/// Above this many distinct variables, a partition of pure equalities over
/// an arithmetic type (bitvectors) is handed to the pack solver instead of
/// being squeezed per width and given a ground solution by
/// `find_extreme_solution`, whose Boole expansion is exponential in the
/// variables (GitHub #121). `var = constant` conjuncts
/// are read off before the count. Default 8; SIZE_MAX = unlimited (0
/// through the setter and the option); set via `api::set_lgrs_max_vars` or
/// the option `lgrs-max-vars` (`--lgrs-max-vars`, `set lgrs-max-vars`,
/// `TAU_LGRS_MAX_VARS`).
inline size_t lgrs_max_vars = 8;

/// For tests: the overlap tests of `atomless_choose_value` that built and
/// reduced the intersection of their operands to ask whether it is 0, and
/// those decided on its BDD of the operands' atoms instead (only inside a
/// run's step or update, where the constants an element reads are free).
inline size_t overlap_intersections_built = 0;
inline size_t overlap_bdd_decisions = 0;
/// For tests: decide each overlap test both ways and count the answers
/// that differ in `overlap_bdd_disagreements`. Keep the BDD decision.
inline bool check_overlap_bdd = false;
inline size_t overlap_bdd_disagreements = 0;

/**
 * @brief Finds a ground solution for the given equality.
 *
 * Seeds every variable with 1 and eliminates the variables one by one
 * (TABA Theorem 3.1), giving the maximal zero of the equality.
 * @tparam node Tree node type.
 * @param eq The equality `f = 0` to solve.
 * @return A constant for every variable of @p eq; an empty solution for a
 * variable-free equality that holds; nullopt when @p eq has no zero; the
 * report of a failed reduction otherwise.
 */
template <NodeType node>
path_result<node> find_solution(equality eq);

/**
 * @brief Löwenheim's general reproductive solution of the given equality.
 *
 * Each variable x_i maps to `z_i f(X) + x_i f'(X)`, where Z is the zero
 * find_solution gives; the values still mention the variables they solve.
 * @tparam node Tree node type.
 * @param equality The equality `f = 0` to solve; `T` gives an empty solution.
 * @return The solution; a `code::unsat` error when the equality has no zero,
 * a `code::invalid_argument` error when @p equality is null.
 */
template <NodeType node>
result<solution<node>> lgrs(equality equality);

/**
 * @brief Solves a minterm system by searching a partition of one.
 *
 * Choose a part meeting each coefficient. Two rows can share a part
 * when their literals agree on every common variable. Each variable is
 * the union of the parts chosen for its positive occurrences.
 * A complete search requires a proper split of every non-atom and a
 * degenerate split on atoms. A two-element algebra needs no splitter.
 * @tparam node Tree node type.
 * @param system The minterm system `{m_i != 0}` to solve.
 * @param options The solver options; `type_id` names the algebra, and
 * `splitter_one` is needed to split a coefficient equal to 1.
 * @return A solution; nullopt when the system has none. Returns a
 * `code::unsupported_operation` error when the search needed a split of an
 * element that is not known to be an atom and no splitter parts it, and an
 * error if a coefficient cannot be evaluated or a BA splitter fails.
 */
template <NodeType node>
path_result<node> solve_minterm_system(
	const minterm_system<node>& system, const solver_options& options);

/**
 * @brief Solves the given inequality system.
 *
 * Over an atomless type it delegates to solve_inequality_system_atomless;
 * otherwise it tries every choice of one non-zero minterm per inequality
 * with solve_minterm_system, which is exponential in the variables. Both
 * read a row alike: `l != r` as `l + r != 0`, T as no constraint, F as one
 * no value meets.
 * @tparam node Tree node type.
 * @param system The inequality system to solve; an atom may be `l != r`, T
 * or F.
 * @param options The solver options; `type_id` selects the algebra.
 * @return A solution (empty for an empty system); nullopt when some
 * inequality is identically zero or no choice of minterms is solved; an
 * error when a row is not a disequality, or from a BA splitter.
 */
template <NodeType node>
path_result<node> solve_inequality_system(
	const inequality_system<node>& system, const solver_options& options);

/**
 * @brief Solves an inequality system over an atomless BA without enumeration.
 *
 * Implements TABA cor. Multivariate-BFs-over: satisfiability is `m`
 * independent zero checks, and the witness is built by per-variable
 * elimination instead of searching the product of per-inequality choices.
 * Called by `solve_inequality_system` when `pack_type_is_atomless` holds.
 * With `options.ledger` set, a single-variable exclusion system is first
 * answered from the ledger's fresh region.
 *
 * @tparam node Tree node type.
 * @param system The inequality system to solve; an atom may be `l != r`, T
 * or F.
 * @param options The solver options.
 * @return A solution (empty for an empty system); nullopt when some
 * inequality is identically zero. A malformed row, a failed split or a
 * value that fails its check gives an error.
 */
template <NodeType node>
path_result<node> solve_inequality_system_atomless(
	const inequality_system<node>& system, const solver_options& options);

/**
 * @brief Solves the given equation system.
 *
 * Tries the maximal solution of the equality (unless `options.mode` is
 * minimum), then the minimal one, keeping a candidate when every inequality
 * holds under it. Maximum and minimum mode stop there. General mode then
 * solves the inequalities alone, or composes them with the LGRS of the
 * equality.
 * @tparam node Tree node type.
 * @param system The equation system to solve.
 * @param options The solver options.
 * @return A solution; nullopt when none is found; an error from a BA
 * splitter.
 */
template <NodeType node>
path_result<node> solve_system(
	const equation_system<node>& system, const solver_options& options);

/**
 * @brief Solves the given set of equations.
 *
 * For a non-ABA omega-categorical type, whose variables are points, the
 * owning BA's point solver (`omcat_solve_inequality_system`) answers the
 * whole system, and its model is checked against every atom before it is
 * returned. A type with an arithmetic theory uses the same solver as
 * an arithmetic partition of a formula, including for equalities alone.
 * The Boolean solver brings `l = r` and `l != r` to `l + r = 0` and
 * `l + r != 0` first and squeezes the equalities into one. Comparisons in
 * the Boolean order have already been expanded by the comparison hooks.
 * @tparam node Tree node type.
 * @param eqs The set of equations to solve, all of type `options.type_id`.
 * @param options The solver options.
 * @return A solution or nullopt when there is none. Returns
 * `code::unsupported_operation` for an order comparison whose algebra
 * provides no solver and `code::internal_error` if a point solver's
 * model fails an atom.
 */
template <NodeType node>
path_result<node> solve(const equations<node>& eqs,
					const solver_options& options);

/**
 * @brief Records the assignment @p var := @p term unless it would introduce
 * a loop among the assignments recorded so far.
 *
 * Returns `false`, leaving @p var_assignments unchanged, when @p var is
 * already assigned, when @p term contains @p var, or when some chain of
 * assignments would lead from @p term back to @p var.
 * @tparam node Tree node type.
 * @param var_assignments In-out map sending each assigned variable to the
 * transitively closed set of variables its term reaches
 * (`subtree_map<node, subtree_set<node>>`); updated on success.
 * @param var Variable node (a bf) to assign.
 * @param term Term to assign to @p var.
 * @return `true` if the assignment was recorded.
 */
template <NodeType node>
bool check_var_assignment(auto& var_assignments, tref var, tref term);

/**
 * @brief Record the assignment @p var → @p term, keeping assigned variables
 * out of every assigned term.
 *
 * Substitutes the existing assignments into @p term, then @p term for
 * @p var in the existing terms, and inserts the pair. No normal form is
 * computed. The caller checks the assignment with check_var_assignment
 * first.
 * @tparam node Tree node type.
 * @param var_assignments In-out map from variable to term.
 * @param var Variable node (a bf), not yet in @p var_assignments.
 * @param term Term to assign.
 */
template <NodeType node>
void normalize_and_add_assignment(subtree_map<node, tref>& var_assignments,
	tref var, tref term);

// ------------------------------------------------------------
// result-based API
// ------------------------------------------------------------

/**
 * @brief Solves the given tau form.
 *
 * General mode solves independent conjuncts separately and takes the
 * first successful path of each. Each path supplies assignments and
 * systems of equations grouped by type. Pure bitvector equalities within
 * `lgrs_max_vars` get ground solutions by algebraic elimination.
 *
 * Minimum and maximum answer for the free variables, including requested
 * coordinates lost to simplification. A single point or arithmetic type
 * uses the written tuple order when supplied. For Boolean algebras we
 * seek a solution with no strict improvement in the coordinate order.
 * A candidate from one path must pass the check against the whole formula.
 * With several types the candidate must bound every solution in every
 * coordinate. An incomparable solution rules it out.
 * @tparam node Tree node type.
 * @param form The formula to solve. Atoms may have `always` or `sometimes` wrappers.
 * @param options The solver options. Each partition sets its own `type_id`.
 * @return A solution, `code::unsat` for a refutation, or the diagnostic
 * that prevented an answer. Missing an extreme on a satisfiable formula
 * gives `code::solver_error`. A null formula gives `code::invalid_argument`,
 * a full-LTL operator or unsupported clause gives `code::unsupported_operation`,
 * and a failed model check or normalization gives `code::internal_error`.
 */
template <NodeType node>
result<solution<node>> solve(tref form, solver_options options);

/**
 * @brief Conjuncts @p forms and delegates to @ref solve(tref, solver_options).
 * @return As that overload; a `code::invalid_argument` error when @p forms
 * is empty.
 */
template <NodeType node>
result<solution<node>> solve(const trefs& forms, solver_options options);

} // namespace idni::tau_lang

#include "solver.tmpl.h"
#endif // __IDNI__TAU__SOLVER_H__
