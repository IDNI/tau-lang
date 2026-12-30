// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link.h
 * @brief How a Tau tree holds Boolean functions: variables of type bf or
 * sbf[n], and their application to arguments.
 *
 * AN APPLICATION f(x, y) of a function variable f is a node `application`
 * below a `bf_ref`, with the parts of a call `apply(f, x, y)`. It is a term
 * like a call is, which most passes keep as it stands, but no `ref`: a pass
 * that looks for calls of definitions does not find it. Its first argument is
 * the variable f itself, so free variables, the renaming of bound variables
 * and substitution treat f as they treat any variable. The name tells the
 * kind of function: `@bf`, whose minterm coefficients range over the base
 * algebra, `@sbf`, whose coefficients are 0 or 1, and `@letters`, a variable
 * of type sbf without a number of arguments. `@at` has a call of a definition
 * as its first argument: the element that the call gives, read as a function
 * like the constants are, once the definition is expanded (resolve_values).
 *
 * Type inference types an application as it types a call, so infer_ba_types
 * turns them into calls of the reserved names and back (as_calls).
 *
 * THE TYPE of f in the tree is its base algebra B, which is also the type of
 * the arguments and of the value, so inference finds it like the type of
 * any other variable of the atom. The arity is that of the application.
 *
 * link_functions brings a parsed formula into this form after the declared types
 * are resolved (adt_flatten) and before its types are inferred:
 *
 *   fex f, fall f     f is a function when it is bound with a type of
 *                     functions, else an element
 *   ex f, all f       f is a function when it is annotated `bf`, `bf[n->1]`,
 *                     `bf<B>`, `bf<B>[n->1]` or `sbf[n]`, when it is applied
 *                     in the scope of the quantifier, or when an atom
 *                     compares it with a function. The arity is read from
 *                     the applications when it is not written.
 *   a(t, ...)         for a declared element, the element itself at every
 *                     corner. For an sbf variable the arguments substitute
 *                     for as many letters as the call supplies.
 *   f = g, f <= g     an atom between functions becomes the atom between
 *                     their values at a fresh tuple z: `all z f(z) = g(z)`;
 *                     `f != g` becomes `ex z f(z) != g(z)`, and `f < g` is
 *                     `all z f(z) < g(z)`, not `f <= g && f != g`. A constant of
 *                     the base algebra is a constant function; in a constant
 *                     of type sbf the letters x1, x2, ... are the arguments.
 *   bf<bf<B>[m->1]>[k->1]
 *                     a function whose arguments and values are functions
 *                     of m arguments is one of k + m arguments over B:
 *                     F(g)(z) = F(g(z), z). With coefficients 0 and 1 it is
 *                     one over the finite algebra sbf[m], bf<sbf[m]>[k->1].
 *
 *   (f)(0), (f | g)(0), f(0)(0)
 *                     a term that is a function, applied to the parenthesis
 *                     right after it. A typed sbf name also applies its
 *                     letters, as in (a:sbf)(x) and (<:c>:sbf)(x). Ordinary
 *                     factors and two functions of one type form a product.
 *                     With a space, `f (0)` is refused for a function f.
 *
 * A constant of this type has the same applications. After inference its
 * coefficients are constants, shared by every use of its name. A call
 * passing one to a definition can expose an application after inference.
 *
 * A free name written with a type of functions, `f:bf<sbf>[1->1](0)`, or compared
 * with a function has the type and arity that `ex f` in front would give it.
 * A call alone can still get a definition. When solve asks for a value, a
 * called name without a definition is a free function too. Only solve marks
 * the functions to give values for (asked_prefix).
 *
 *   f:sbf             free, a parameter, or bound in a term or formula:
 *                     applied to k arguments, the letters x1 .. xk of f are
 *                     replaced by them; any other letter stays in the value
 *                     (so_letters.h). Everywhere else f is the element it is,
 *                     which is its value at its own letters,
 *                     f({x1}:sbf, .., {xk}:sbf).
 *
 *   d(f:bf<sbf>[1->1]) := ...
 *                     a parameter with a type of functions is a function in
 *                     the body. A call gives a function by its name, and the
 *                     node `ref_arg` around it, in the head and in the call,
 *                     holds in its data which functions these are
 *                     (function_kind), 0 around an element. So a call with
 *                     another kind of argument matches no definition.
 *
 * After inference a function chosen across time becomes its coefficients at
 * the same quantifier, unless a call still takes it. A constant has one
 * constant per corner. A stream has one element stream per corner,
 * named only for the corners reached by its applications.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_H__

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../tau_tree.h"

namespace idni::tau_lang {
struct indexed_sig;
template <NodeType node> indexed_sig get_indexed_sig(tref ref);
}

namespace idni::tau_lang::second_order {

inline std::string function_arity(size_t n) {
	return "[" + std::to_string(n) + "->1]";
}

/// The reserved names an application is kept under.
inline constexpr const char* apply_bf = "@bf";
inline constexpr const char* apply_sbf = "@sbf";
inline constexpr const char* apply_letters = "@letters";
inline constexpr const char* apply_value = "@at";
/// Not an application: `@asked..(f, 0, .., 0) = 0` beside a formula to solve says
/// that f is asked for, also when the formula simplifies to one without f. The
/// name goes on with the one of its applications (open_functions).
inline constexpr const char* asked_prefix = "@asked";

/// One coefficient of a stored function, read by callers and by solve.
struct constant_corner {
	std::string name;
	std::string kind;
	std::string bits;
	static std::optional<constant_corner> read(const std::string& s) {
		const size_t at = s.rfind('(');
		if (at == s.npos || !s.ends_with(')')) return {};
		std::string_view bits(s.data() + at + 1, s.size() - at - 2);
		const std::string_view kind = bits.starts_with(apply_bf) ? apply_bf : apply_sbf;
		if (!bits.starts_with(kind)) return {};
		bits.remove_prefix(kind.size());
		if (bits.empty() || bits.find_first_not_of("01") != bits.npos) return {};
		return constant_corner{ s.substr(0, at), std::string(kind), std::string(bits) };
	}
};

/// The data of the `ref_arg` around a function of @p k arguments, whose
/// coefficients are 0 and 1 when @p bits. A function whose arguments are functions
/// counts all the arguments of its applications.
inline constexpr size_t function_kind(size_t k, bool bits) { return 2 * k + bits; }

inline bool is_application_name(const std::string& s) {
	return s == apply_bf || s == apply_sbf || s == apply_letters
		|| s == apply_value || s.starts_with(asked_prefix);
}

/// Is @p n the application of a function, as a node `application` or, during
/// type inference, as a call of a reserved name?
template <NodeType node>
bool is_application(tref n);

/// @p n with its applications as calls of the reserved names, and back.
template <NodeType node>
tref as_calls(tref n);
template <NodeType node>
tref as_applications(tref n);

/// @p n with each quantifier over a function that stands around a temporal
/// operator written over the values of the function. They are elements of the
/// algebra, held across steps. The binders it adds have no canonical number yet.
template <NodeType node>
tref functions_over_time_as_elements(tref n);

/// Read each function constant at the corners its arguments can reach.
template <NodeType node>
tref constant_functions_as_elements(tref n);

/// The arguments of the call or application @p n, each a `bf`; for an
/// application the first is the function.
template <NodeType node>
trefs call_arguments(tref n);

/// The argument list of a call without offsets or fallback, or nullptr.
template <NodeType node>
tref plain_call_args(tref n);

/// A call in term position that can name a free function, before looking
/// for a definition of that name. Predicates and recurrences need definitions.
template <NodeType node>
const std::string* function_call_name(tref n);

/// The variable an application @p n applies, or nullptr when it applies a
/// constant or a call.
template <NodeType node>
tref applied_variable(tref n);

/// The variables applied as functions in @p n and not bound in it, one for
/// each application. Bindings are read by name, types are not looked at, so
/// this can be asked before the types are known.
template <NodeType node>
trefs free_functions(tref n);

/// The error for a function @p v whose algebra neither the formula nor an
/// annotation says; @p n holds its applications, which say how many arguments
/// the example in the message has.
template <NodeType node>
std::string unknown_algebra(tref v, tref n);

/// The error for an application in @p n of a function over a type that is no
/// Boolean algebra, or "" when there is none.
template <NodeType node>
std::string no_boolean_algebra(tref n);

/// The error for a function in @p n, whose types are inferred: one that nothing
/// binds and whose algebra is still open (unknown_algebra), or one over a type
/// that is no Boolean algebra. "" when there is none.
template <NodeType node>
std::string function_error(tref n);

/// An application of the variable @p v in @p n, or nullptr.
template <NodeType node>
tref application_of(tref n, tref v);

/// Is @p n the `ref_arg` around a function that a definition takes?
template <NodeType node>
bool is_given_function(tref n);

/// The first `ref_arg` in @p n around a function, around @p v when that is given,
/// or nullptr. The call awaits its definition, and only then is the function known
/// by its applications: no pass may choose it before.
template <NodeType node>
tref given_function(tref n, tref v = nullptr);

/// Is the variable @p v a function in @p n, applied there or given to a call?
template <NodeType node>
bool is_function_in(tref n, tref v);

/// The type of the function that a quantifier binds as @p v over @p body, as it
/// is written: `bf<sbf>[2->1]`, `sbf[1]`. "" when v is no function in body. The tree
/// keeps the type of the algebra only, and the applications and calls the rest.
template <NodeType node>
std::string function_type(tref v, tref body);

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
/// @p asked, @p n is an argument of solve; @p heads are the heads of the
/// definitions that are known, whose names are no free functions.
template <NodeType node>
result<tref> link_functions(tref n, bool asked = false,
	const std::vector<htref>* heads = nullptr);

} // namespace idni::tau_lang::second_order

#include "so_link.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_H__
