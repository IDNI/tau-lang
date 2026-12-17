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
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// Above this many distinct variables, a partition of pure equalities over
/// an arithmetic type (bitvectors) is handed to the pack solver instead of
/// being squeezed per width and given a ground solution by `find_solution` /
/// `find_minimal_solution`, whose Boole expansion is exponential in the
/// variables (GitHub #121). `var = constant` conjuncts
/// are read off before the count. Default 8; SIZE_MAX = unlimited (0
/// through the setter and the option); set via `api::set_lgrs_max_vars` or
/// the option `lgrs-max-vars` (`--lgrs-max-vars`, `set lgrs-max-vars`,
/// `TAU_LGRS_MAX_VARS`).
inline size_t lgrs_max_vars = 8;

/// How many times a solver call gave up on a value because building it
/// passed `max_constant_size`; `solve` reads it to tell that apart from a
/// system without solutions.
inline size_t constant_size_hits = 0;

/// How many times the atomless solver built a value that failed its own
/// check against the inequalities it was built for. None of them was
/// identically 0, so a solution exists: `solve` reads the count to answer
/// unknown, never unsat.
inline size_t unbuilt_value_hits = 0;

/**
 * @brief The free variables of @p fm whose type is a point type: a type whose
 * values are the points of an order that is no Boolean algebra (qlt), in the
 * order of their first appearance in @p fm.
 *
 * Read from a formula as it was written, they are the variables that the
 * minimum and maximum modes of the solver answer for
 * (solver_options::asked_points): simplification removes a variable that
 * nothing constrains (`x <= x`), and such a variable has no extreme value.
 * Their order is the order of the tuples: the extreme of several is
 * lexicographic, the first variable first.
 * @param fm The formula; null gives no variable.
 * @param untyped_as The type a variable without a type counts with (0: none).
 */
template <NodeType node>
trefs point_variables(tref fm, size_t untyped_as = 0);

/// For tests: the overlap tests of `atomless_choose_value` that built and
/// reduced the intersection of their operands to ask whether it is 0, and
/// those decided on its BDD of the operands' atoms instead (only inside a
/// run's step or update, where the constants an element reads are free).
inline size_t overlap_intersections_built = 0;
inline size_t overlap_bdd_decisions = 0;
/// For tests: decide each overlap test both ways and count the answers
/// that differ in `overlap_bdd_disagreements`; the built one is used.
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
result<std::optional<solution<node>>> find_solution(equality eq);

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
 * @brief Solves the given minterm system (TABA Corollary 3.2).
 *
 * Makes the coefficients of minterms whose exponents contradict each other
 * disjoint, squeezes the result into one equality and solves it with
 * find_solution. If a choice of splits fails, retry on a partition of
 * one using the original coefficients. A complete search requires a
 * proper split of every non-atom and a degenerate split on atoms: a
 * two-element algebra needs none, and any other gives it by its declared
 * splitter (ba_descriptor_complete).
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
result<std::optional<solution<node>>> solve_minterm_system(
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
result<std::optional<solution<node>>> solve_inequality_system(
	const inequality_system<node>& system, const solver_options& options);

/**
 * @brief Solves an inequality system over an atomless BA without enumeration.
 *
 * Implements TABA cor. Multivariate-BFs-over: satisfiability is `m`
 * independent zero checks, and the witness is built by per-variable
 * elimination instead of searching the product of per-inequality choices.
 * Called by `solve_inequality_system` when `pack_type_is_atomless` holds.
 * With `options.ledger` set, a single-variable exclusion system is first
 * answered from the ledger's fresh region. Building a value past
 * `max_constant_size` gives up on it and counts it in `constant_size_hits`.
 *
 * @tparam node Tree node type.
 * @param system The inequality system to solve; an atom may be `l != r`, T
 * or F.
 * @param options The solver options.
 * @return A solution (empty for an empty system); nullopt when some
 * inequality is identically zero, when no witness could be built, or when a
 * value was given up for its size; an error when a row is not a
 * disequality, or from a BA splitter.
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_inequality_system_atomless(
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
result<std::optional<solution<node>>> solve_system(
	const equation_system<node>& system, const solver_options& options);

/**
 * @brief Solves the given set of equations.
 *
 * For a non-ABA omega-categorical type, whose variables are points, the
 * owning BA's point solver (`omcat_solve_inequality_system`) answers the
 * whole system, and its model is checked against every atom before it is
 * returned. Otherwise an atom is solved as written: for a type without
 * arithmetic, `l = r` and `l != r` are brought to `l + r = 0` and
 * `l + r != 0` first. Equalities are squeezed into one. Ordering atoms of a
 * type with an arithmetic theory (arithmetic terms and a solve of its own)
 * are decided with the rest of the system by the theory solver of the
 * type. Those of any other type (a type whose algebra
 * defines its own order) are left out of the system and checked against
 * its solution afterwards; when that solution fails one, the system is
 * solved again once for each variable of the ordering atoms the solution
 * assigns, kept off the value it gave, and the first solution that meets
 * every ordering atom is taken.
 * @tparam node Tree node type.
 * @param eqs The set of equations to solve, all of type `options.type_id`.
 * @param options The solver options.
 * @return A solution; nullopt when there is none; a `code::solver_error`
 * error when no solution tried meets the ordering atoms, which leaves the
 * system undecided; a `code::internal_error` error when the point solver's
 * model fails an atom (every BA whose variables are points has a point
 * solver, which the solver checks as it compiles).
 */
template <NodeType node>
result<std::optional<solution<node>>> solve(const equations<node>& eqs,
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
 * Normalizes @p form and solves its DNF clauses one by one, after reading
 * off the single-variable assignments of each and partitioning its atoms
 * by type. A mixed-type extreme satisfies the formula and bounds every
 * solution in every coordinate. In general mode the first clause with a
 * solution answers. In single-type minimum and maximum modes every
 * clause is solved and the answer is one no
 * other clause's extreme lies strictly below (above), then the answer is
 * checked against the whole formula: while it has a solution strictly
 * beyond the answer, in the order of each variable's type, the answer
 * moves to the extreme of those. In general mode a pure-equality bitvector
 * clause gets a ground zero of each equation, so every value is a constant
 * a caller can commit as a model (min and max of a bitvector go to its
 * theory solver); `lgrs` returns the reproductive solution instead. Reads
 * `lgrs_max_vars` and `max_constant_size`, and `constant_size_hits` to tell
 * a value given up for its size from unsatisfiability, `unbuilt_value_hits`
 * a value that failed its own check.
 * @tparam node Tree node type.
 * @param form The tau form to solve; `always`/`sometimes` wrappers of an
 * atom are accepted, the full-LTL operators are not.
 * @param options The solver options; `type_id` is set per partition.
 * @return The solution. Errors: `code::unsat` alone when no clause has a
 * solution; `code::solver_error` when a value was given up for its size
 * (beside the `code::unsat` of the search it stopped, also the check for a
 * solution beyond a minimum or maximum) or a point solver cannot decide;
 * `code::internal_error` when a value built failed its own check (no
 * `code::unsat` then) or a point solver's model fails an atom;
 * `code::unsupported_operation` for a
 * full-LTL operator or a clause the solver cannot handle;
 * `code::invalid_argument` for a null @p form; `code::internal_error` when
 * normalization fails.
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