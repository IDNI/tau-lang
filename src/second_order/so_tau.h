// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau.h
 * @brief Elimination of the quantifiers over Boolean functions of a Tau
 * formula: the translation between Tau trees and the representation of
 * so_ir.h, and the pass anti-prenexing runs.
 *
 * eliminate_functions takes every outermost subformula that binds a function
 * (so_link.h), translates it, eliminates its functions innermost first
 * (so_eliminate.h) and translates the first-order result back. It runs
 * inside anti-prenexing after the operators are normalized and before any
 * first-order quantifier is pushed: a function block is a type of its own in
 * the elimination, one whose method reads the whole matrix with its inner
 * quantifiers, and pushing first would multiply the applications.
 *
 * Functions use the same translation as operators (so_tau_operators.h),
 * with one base algebra at a time. A subterm the translation does not read
 * (arithmetic, a cast, a call) is an opaque leaf, an atom it does not read
 * an opaque atom. Where a function sits inside one, the function is written
 * over its 2^k minterm coefficients in the tree itself, which is exact in
 * any context: f(t) = U_a c_a t^a.
 *
 * The bound variables of the translated part get names that occur nowhere
 * else, so nothing is captured on the way back; anti-prenexing numbers all
 * binders again afterwards.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_H__

#include "so_eliminate.h"
#include "so_letters.h"
#include "so_link.h"

namespace idni::tau_lang::second_order {

/// @p n with what an application of a constant, or of a value that a definition
/// gave, stands for. A value whose definition is not expanded yet stays.
/// This includes the join or meet over a function or an applied sbf element.
template <NodeType node>
result<tref> resolve_values(tref n);

/// @p phi without its quantifiers over functions; @p phi itself when it has
/// none. An error when a function ranges over a type that is no Boolean
/// algebra.
template <NodeType node>
result<tref> eliminate_functions(tref phi);

/// Decide closed Horn prefixes over bits in @p phi before their binders
/// are pushed apart. Leave any other prefix intact.
template <NodeType node>
tref horn_bits(tref phi);

/// The free functions of a formula to solve. For a Horn matrix `formula`
/// constrains the values at one corner and its neighbours. Otherwise it
/// has the minterm coefficients as free variables.
///
/// Where an applied variable of type sbf is among them, the unknowns of type
/// sbf are split by the letters x1 .. xk first (so_letters.h), and `formula` is
/// about their parts. An sbf with k arguments is a function of them whose
/// coefficients have none of these letters.
template <NodeType node>
struct asked_functions {
	/// The unknown v is U_a parts[a] X^a over the letters X, by coefficients
	/// for a function; with `letters`, v is a variable of type sbf that is
	/// applied and its parts are functions of the first `arity` letters.
	struct split { tref v; bool letters, function; unsigned arity; trefs parts; };
	/// A function that is asked for; arity 0 for an applied variable of type sbf,
	/// whose value is an element.
	struct mark { tref f; size_t arity; };
	tref written; ///< the formula with its functions
	tref formula;
	std::vector<detail::function_table> functions;
	std::vector<split> splits;
	std::vector<mark> unused; ///< asked for, but any function will do
	bool empty() const {
		return functions.empty() && splits.empty() && unused.empty(); }
};

/// Takes the free functions out of @p phi.
template <NodeType node>
result<asked_functions<node>> open_functions(tref phi);

/// Puts into @p solution, for each function of @p asked, its value in place
/// of its coefficients: the meet or join of its Horn values, a minterm
/// expansion over x1, x2, ... or a constant for a variable of type sbf. A
/// coefficient the solution leaves out may have any value and is 0.
///
/// The solver names the letters it needs x1, x2, ... as well. A solution stays
/// one when letters that the formula does not name are renamed everywhere, so
/// those that would read as arguments get other names.
template <NodeType node>
void close_functions(const asked_functions<node>& asked,
	subtree_map<node, tref>& solution);

/// The formula of @p asked with the values that @p solution gives its
/// functions written at their arguments, to check the solution as it is
/// printed. Its bound variables get names of their own, so that the values of
/// other variables can be put in as well.
template <NodeType node>
tref put_functions(const asked_functions<node>& asked,
	const subtree_map<node, tref>& solution);

/// Writes the functions of @p asked in @p solution with their arguments, as the
/// head of a definition: `f(x1) := x1'`. The variables x1, x2, ... of a value
/// are these; the letters x1, x2, ... in a constant of it are not. An applied
/// variable of type sbf is an element: `f := { x1' }:sbf`.
template <NodeType node>
void name_arguments(const asked_functions<node>& asked,
	subtree_map<node, tref>& solution);

} // namespace idni::tau_lang::second_order

#include "so_tau.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_H__
