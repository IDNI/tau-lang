// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link.h
 * @brief How a Tau tree holds Boolean functions: variables of type bf or
 * sbf[n], and their application to arguments.
 *
 * AN APPLICATION f(x, y) of a function variable f is the call
 * `apply(f, x, y)` of a reserved name the grammar cannot spell. Its first
 * argument is the variable f itself, so free variables, the renaming of
 * bound variables, substitution and type inference treat f as they treat
 * any variable, and no pass needs to know about applications. The name
 * tells the kind of function: `@bf`, whose minterm coefficients range over
 * the base algebra, `@sbf`, whose coefficients are 0 or 1, and `@letters`,
 * a variable of type sbf without a number of arguments.
 *
 * THE TYPE of f in the tree is its base algebra B, which is also the type of
 * the arguments and of the value, so inference finds it like the type of
 * any other variable of the atom. The arity is that of the application.
 *
 * link_functions brings a parsed formula into this form before its types are
 * inferred:
 *
 *   ex f, all f       f is a function when it is annotated `bf`, `bf[n]`,
 *                     `bf<B>`, `bf[n]<B>` or `sbf[n]`, when it is applied
 *                     in the scope of the quantifier, or when an atom
 *                     compares it with a function. The arity is read from
 *                     the applications when it is not written.
 *   f = g, f <= g     an atom between functions becomes the atom between
 *                     their values at a fresh tuple z: `all z f(z) = g(z)`;
 *                     `f != g` becomes `ex z f(z) != g(z)`, and `f < g` is
 *                     `all z f(z) < g(z)`, not `f <= g && f != g`. A constant of
 *                     the base algebra is a constant function; in a constant
 *                     of type sbf the letters x1, x2, ... are the arguments.
 *   bf[k]<bf[m]<B>>   a function whose arguments and values are functions
 *                     of m arguments is one of k + m arguments over B:
 *                     F(g)(z) = F(g(z), z).
 *
 *   (f)(0), (f | g)(0), f(0)(0)
 *                     a term that is a function, applied to the parenthesis
 *                     right after it. For elements this is the product, and so
 *                     it is for functions of one type, (f)(g). With a space,
 *                     `f (0)` is refused.
 *
 * In `solve ex f phi` the functions bound at the front are what is asked for:
 * they stay free, and solve prints one value for each.
 *
 *   f:sbf             applied to k arguments, the letters x1 .. xk of f are
 *                     replaced by them; any other letter stays in the value
 *                     (so_letters.h). Everywhere else f is the element it is,
 *                     which is its value at its own letters,
 *                     f({x1}:sbf, .., {xk}:sbf).
 *
 * A quantifier over functions around a temporal operator, function streams
 * and functions passed to definitions are refused.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_H__

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "../tau_tree.h"

namespace idni::tau_lang::second_order {

/// The most arguments a function may have, those of its values included when
/// they are functions. It is checked where the function is bound, so that
/// whether a formula is accepted never depends on how hard it is.
inline constexpr size_t max_arguments = 16;

/// The reserved names an application is kept under.
inline constexpr const char* apply_bf = "@bf";
inline constexpr const char* apply_sbf = "@sbf";
inline constexpr const char* apply_letters = "@letters";

inline bool is_application_name(const std::string& s) {
	return s == apply_bf || s == apply_sbf || s == apply_letters;
}

/// Is @p n a `ref` that stands for the application of a function?
template <NodeType node>
bool is_application(tref n);

/// The arguments of the `ref` @p n, each a `bf`; for an application the first
/// is the function.
template <NodeType node>
trefs call_arguments(tref n);

/// The variable an application @p n applies, or nullptr when it applies a
/// constant.
template <NodeType node>
tref applied_variable(tref n);

/// The variables applied as functions in @p n and not bound in it, one for
/// each application. Bindings are read by name, types are not looked at, so
/// this can be asked before the types are known.
template <NodeType node>
trefs free_functions(tref n);

/// The error for a function @p v whose algebra neither the formula nor an
/// annotation says.
template <NodeType node>
std::string unknown_algebra(tref v);

/// The error for an application in @p n of a function over a type that is no
/// Boolean algebra, or "" when there is none.
template <NodeType node>
std::string no_boolean_algebra(tref n);

/// Does @p n hold an application?
template <NodeType node>
bool has_application(tref n);

/// The term `name(args)`, a `bf` of type @p type.
template <NodeType node>
tref build_application(const std::string& name, const trefs& args, size_t type);

/// The data of a product (bf_and) that is written without `&` before a
/// parenthesis, until link_functions has read it: (f)(0), and `f (0)`.
inline constexpr size_t adjacent_product = 1;
inline constexpr size_t spaced_product = 2;
/// Added for each complement after the parenthesis: (f)(0)' has its second
/// factor 0' in the tree, and as an application it is the complement of (f)(0).
inline constexpr size_t outer_complement = 4;

/// @p n with every product as an ordinary one.
template <NodeType node>
tref plain_products(tref n);

/// The pass described above; @p n comes back as it is when it uses no
/// function. An error names the function and what is wrong with its use. With
/// @p asked, @p n is an argument of solve.
template <NodeType node>
result<tref> link_functions(tref n, bool asked = false);

} // namespace idni::tau_lang::second_order

#include "so_link.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_H__
