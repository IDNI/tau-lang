// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link_operators.h
 * @brief How a Tau tree holds operators, the maps between Boolean algebras of
 * type hemi, hom and xhemi, and their application to an argument.
 *
 * link_operators brings a parsed formula into this form before its functions are
 * linked (so_link.h) and its types inferred:
 *
 *   ex h:hemi<A,C>, all h:hemi<A,C>
 *                     two variables in place of the one: `h@d` of type A, the
 *                     domain, and `h@r` of type C, the range, so that both
 *                     algebras are inferred when they are not written.
 *   h(t)              a name @vN for the value, which an atom defines:
 *                     `@hemi(@in(h@d, t), @out(h@r, @vN))` says that @vN is the
 *                     value of h at t. The name is bound right around the
 *                     formula that uses it, by
 *                     ex @vN (@hemi(@in(h@d, t), @out(h@r, @vN)) && ...).
 *
 * The arguments of a predicate are typed each on its own, so t and @vN may be
 * of different algebras, and no pass that rewrites terms meets an operator.
 *
 *   hemi(p -> a, q -> b)(t)   the union of the a and b whose block p or q
 *                     meets t. It is written out: a name for the value, with
 *                     the formula that defines it, bound as far out as the
 *                     variables of t allow. In the body of a function it is
 *                     the call @step(p, a, q, b, t) (so_written.h).
 *   <:r>:hemi(t)      an operator that is a constant. Over bv[N] it is written by
 *                     its values at the N atoms, constants <:r(#b0..1)>.
 *                     Otherwise t has constants only, and the value is a
 *                     constant <:r(t)>. That some operator has these values,
 *                     ex r:hemi (r(t) = <:r(t)> && ...), is one fact for all
 *                     applications of <:r>: a conjunct of the formula of `sat` or
 *                     `run`, a premise of that of `valid`. It needs the whole
 *                     specification. A definition carries its application until
 *                     substitution. Its image keeps the kind and full argument
 *                     until the question gathers all pairs at this depth.
 *                     In a program set the condition on them stands outside
 *                     every complement. A revision takes earlier pairs too.
 *
 *   s:gh<bf<B>[k->1],bf<B>[m->1]>
 *                     k functions g of m arguments, and s(f) is f(g1, .., gk).
 *                     Written, it is (g1, .., gk):gh.
 *   h:lh<bf<B>[k->1],bf<B>[m->1]>
 *                     a function K of k + m arguments, and h(f) at z is the union
 *                     of K(a, z) & f(a) over the points a of 0 and 1. Written,
 *                     {K}:lh<sbf[k],sbf[m]> in the letters x1, x2, ...
 *   h:hemi<bf<A>[k->1],bf<C>[m->1]>
 *                     operators between functions are made of operators
 *                     between their bases, one for each pair of points
 *                     (operator_linker, "operators on functions").
 *   all x (g(x) & h(x)' = 0), all x (x & h(x)' = 0)
 *                     for hemis g, h of one block of quantifiers: rewritten
 *                     (detail::axioms). The block stays beside the result as it
 *                     was written, `(block || T) && ..`, until its types are
 *                     inferred (without_typing).
 *
 * The name of a value stands for a term of the comparison that uses it. The
 * conjunction that binds it carries a mark (condition_of_comparison), by which
 * what is read to get the value is known as a read of that comparison.
 *
 * <:c>(t) applies the constant. An element supplies the same value at
 * every corner. A product can be written with an explicit ampersand.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_H__

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "so_link.h"

namespace idni::tau_lang {
template <NodeType node> struct definitions;
template <NodeType node> class definitions_scope;
template <NodeType node> struct api;
template <NodeType node> struct open_ends;
struct definition_by_sig;
template <NodeType node>
call_definitions<node> definitions_read_by_calls(tref fm,
	const call_definitions<node>& stated = {});
template <NodeType node>
std::vector<definition_by_sig> definitions_by_sig(const call_definitions<node>& given);
template <NodeType node>
tref call_of_the_time(tref root, const std::vector<definition_by_sig>& defs);
template <NodeType node>
tref call_with_a_value_for_the_time(tref root, const std::vector<definition_by_sig>& defs);
template <NodeType node> tref resolve_io_vars(const io_context<node>& ctx, tref fm);
template <NodeType node> bool is_semantic_operator(tref n);
constexpr int operand_way(size_t nt, size_t i);
template <typename A, typename F>
auto connective_value(size_t nt, A&& a, F&& of);
template <NodeType node> bool is_io_shift(tref io_var);
template <NodeType node> bool is_io_ahead(tref io_var);
template <NodeType node> int_t get_io_time_point(tref io_var);
template <NodeType node> std::vector<int_t> constraint_changes(tref c);
template <NodeType node> tref constraints_at(tref f, int_t t);
}

namespace idni::tau_lang::second_order {

/// The reserved names of the application of an operator: of its atom, by kind,
/// and of the two terms in it.
inline constexpr const char* apply_hemi = "@hemi";
inline constexpr const char* apply_hom = "@hom";
inline constexpr const char* apply_xhemi = "@xhemi";
inline constexpr const char* apply_in = "@in";
inline constexpr const char* apply_out = "@out";
/// That of an operator written by its values on blocks, in a term of a
/// definition (so_written.h).
inline constexpr const char* apply_step = "@step";

inline bool is_operator_name(std::string_view s) {
	return s == apply_hemi || s == apply_hom || s == apply_xhemi;
}

// In a definition keep the symbol with its kind, e.g. @hemi<:h>.
inline bool is_constant_operator(std::string_view s) {
	const auto at = s.find('<');
	return at != s.npos && s.ends_with('>') && is_operator_name(s.substr(0, at));
}
template <NodeType node>
bool is_constant_operator(tref n);

// Inference can still supply the element algebra. In a stored rule the
// caller can also supply the kind. The prime complements the result.
inline constexpr const char* adjacent = "@adjacent";
inline constexpr const char* adjacent_negated = "@adjacent'";
inline bool is_adjacent_call(std::string_view s) {
	return s == adjacent || s == adjacent_negated;
}

// The prompt asks for the original arguments alongside the names of
// their images.
struct hemi_graph {
	bool atoms = false;
	std::map<std::string, htref> arguments;
};
using hemi_graphs = std::map<std::string, hemi_graph>;
inline thread_local hemi_graphs* asked_hemis = nullptr;

/// A whole map chosen by a run. Either a single block or the greatest
/// extension of a prescribed graph describes even the unseen images.
struct chosen_hemi {
	htref type, step, prescribed;
};
using chosen_hemis = std::map<std::string, chosen_hemi>;

/// Expansion gives the player the instances and the quotation the calls.
struct run_operators {
	htref written;
	chosen_hemis maps;
};
template <NodeType node>
inline thread_local run_operators* choosing_operators = nullptr;

/// What the name of a value and the two variables of an operator begin and end
/// with.
inline constexpr const char* value_prefix = "@v";
inline constexpr const char* domain_suffix = "@d";
inline constexpr const char* range_suffix = "@r";

/// Is the variable @p v the name of an operator's value?
template <NodeType node>
bool names_value(tref v);

/// @p n with each quantifier over the name of an operator's value binding a name
/// of its own. The names count from 1 in each text, and @p n can hold several: an
/// entry of the history, the bodies of constants beside the command that has
/// them, the definitions it calls. The type inference opens no scope for such a
/// name, so two values of one name would take one type.
template <NodeType node>
tref value_names_apart(tref n);

/// Is the variable @p v the domain or the range of an operator?
template <NodeType node>
bool is_operator_variable(tref v);

/// Is @p n the atom of an operator's application, a `wff`?
template <NodeType node>
bool is_operator_atom(tref n);

/// Does @p n hold one?
template <NodeType node>
bool has_operator(tref n);

/// Does @p n hold an image of @p name, or of any constant if omitted?
template <NodeType node>
bool holds_operator_value(tref n, const std::string& name = {});

/// Name images without asserting anything about them. Only a complete
/// decision can also choose an extremum for a moving argument.
template <NodeType node>
result<tref> name_operator_images(tref n,
	typename tree<node>::facts_place place = tree<node>::facts_place::refused,
	const chosen_hemis& maps = {});

/// Expansion supplies the polarity of a decision, or refused for an
/// expression. A later elimination inside a formula has no new question.
template <NodeType node>
result<tref> eliminate_operators(tref phi,
	std::optional<typename tree<node>::facts_place> question);

/// The condition on the choices of a program, at the depth being decided.
/// A revision includes the choices already made by the run.
template <NodeType node>
result<tref> operator_domain(tref n, bool premise, const trefs& chosen = {},
	const chosen_hemis& maps = {});

/// Is @p n a call of one of the reserved names above?
template <NodeType node>
bool is_operator_call(tref n);

/// Is @p n a call of apply_step? Calls of that name have nothing in common: each
/// is an operator of its own, and its arguments and its value have one type.
template <NodeType node>
bool is_step_call(tref n);

/// The variables of the domains and the ranges of the operators applied in @p n
/// that are not bound in it. Bindings are read by name.
template <NodeType node>
trefs free_operators(tref n);

/// The error for such a variable whose algebra is not known.
template <NodeType node>
std::string unknown_operator_algebra(tref v);

/// What the variable or the term @p v stands for when it is made by this pass,
/// `the argument of the operator h`, or "".
template <NodeType node>
std::string operator_part(tref v);

/// The variables bound in the text read last, in its order: the name each has in
/// the tree, a number, and the one that was written. Empty when the text applies
/// no operator. They serve what is said about an operator, nothing else.
inline thread_local std::vector<std::pair<std::string, std::string>>
	written_binders;

/// Keeps the names of the text @p written, whose bound variables are numbered in
/// @p numbered. A specification without a formula leaves those of the text before.
template <NodeType node>
void keep_written_names(tref written, tref numbered);

/// The names written for the variables bound in @p n, by the numbers they have
/// there: those that are the same wherever the binders of @p n stand in the text
/// read last, and none when they stand nowhere in it.
template <NodeType node>
std::map<std::string, std::string> names_as_written(tref n);

/// Does @p n use an operator at all?
template <NodeType node>
bool uses_operators(tref n);

/// @p n without the operators that are constants, as described above. @p facts
/// is for a formula or a specification that is no command.
template <NodeType node>
result<tref> constant_operators(tref n,
	typename tree<node>::facts_place facts);

/// @p n, whose types are known, without the formulas that link_operators left in
/// it for their types alone.
template <NodeType node>
tref without_typing(tref n);

/// The rest of the pass: operators that are bound or written.
template <NodeType node>
result<tref> link_operators(tref n);

} // namespace idni::tau_lang::second_order

#include "so_link_operators.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_H__
