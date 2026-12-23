// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the qlt Boolean algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_DESCRIPTOR_TMPL_H__

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "boolean_algebras/qlt/parser/qlt_parser.generated.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "ba_types.h"
// Reaches nothing beyond the standard library itself, unlike normalizer.h,
// so it is safe here; needed for `result<...>`.
#include "tau_diagnostics.h"
#include "solver_types.h"
#include "boolean_algebras/qlt/qlt_options.h"

namespace idni::tau_lang {

// Defined in the qlt_qe / qlt_solver templates this file includes at its end;
// declared here so the descriptor's own definition context can name them.
template <NodeType node>
std::optional<bool> qlt_omcat_qe(tref var, tref body);

template <NodeType node>
static tref qlt_dlo_fm_residual(tref var, tref body);

template <NodeType node>
tref qlt_cells_residual(tref var, tref body);

template <NodeType node>
tref qlt_test_point_residual(tref var, tref body);

template <NodeType node>
tref qlt_point_meets(tref body);

template <NodeType node>
static std::optional<bool> qlt_ground_truth(tref fm);

template <NodeType node>
static std::optional<std::vector<tref>> qlt_dense_order_candidates(
	size_t type_id, tref fm);

template <NodeType node>
static result<std::optional<solution<node>>>
	qlt_omcat_solve_inequality_system(const inequality_system<node>& sys,
		const solver_options& options);

template <NodeType node>
result<std::optional<solution<node>>> qlt_solve_extreme(tref form,
	bool maximum, size_t type_id);

template <NodeType node>
static std::optional<tref> qlt_codegen_witness(tref var, tref conj);

inline std::optional<std::string> qlt_codegen_constant_text(const qlt& x);
inline std::optional<qlt> qlt_codegen_constant(const std::string& text);

template <NodeType node>
static std::optional<int> qlt_singleton_cmp(
	const tree<node>& c1, const tree<node>& c2);

/**
 * @brief The qlt descriptor: the dense linear order of the rationals, whose
 * constants are finite unions of intervals and whose variables denote points.
 *
 * Core reaches its quantifier elimination, ground decision and inequality
 * solver through the optional members below.
 * @tparam PackBAs The BAs of the configured pack.
 */
template <typename... PackBAs>
struct ba_descriptor<qlt, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<qlt, node<PackBAs...>>,
		qlt, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;
	/// The members derived from type_name (ba_descriptor_named).
	using named = ba_descriptor_named<ba_descriptor, qlt, node_t>;
	using named::bf_constant;

	static constexpr const char* type_name = "qlt";
	/// The value order for atomless witness selection, independent of pool ids.
	static std::weak_ordering witness_order(const qlt& x, const qlt& y) {
		return x <=> y;
	}

	static constexpr int default_type_priority = 50;

	/** @brief The 64-bit content hash: std::hash<qlt> keeps 32 bits on wasm32. */
	static std::uint64_t hash_constant(const qlt& x) { return qlt_hash(x); }

	/** @brief qlt is ω-categorical but not a Boolean algebra. */
	static constexpr bool atomless = false;
	static constexpr bool non_aba_omcat = true;

	/// qlt's options, each named `qlt-<name>`.
	static const option_set& declared_options() { return qlt_option_set; }
	/// Binds qlt's options, declared by the pack, to qlt's fields.
	static result<void> bind_options(options_repository& repo) {
		return qlt_bind_options<node_t>(repo);
	}

	/// @brief `true` when @p x is one known set: not inexact, and its pieces
	/// in a known order.
	static bool exact_constant(const qlt& x) {
		return !x.inexact && !qlt_pieces_unordered(x);
	}

	/// @brief `true` when @p x is held as the single piece covering Q; a
	/// value covering Q in several pieces of unknown order is not recognised,
	/// and an inexact `top` stands for an unknown set.
	static bool is_syntactic_one(const qlt& x) {
		return is_qlt_one(x) && !x.inexact;
	}

	/// @brief `true` when @p x has no piece.
	static bool is_syntactic_zero(const qlt& x) { return is_qlt_zero(x); }

	/// @brief Whether @p x covers Q when it is exact; an UNKNOWN error
	/// otherwise, its covering Q depending on named endpoints.
	static result<bool> is_one(const qlt& x) {
		if (exact_constant(x)) return result<bool>{is_qlt_one(x)};
		result<bool> r;
		return r.with_error(code::solver_error, "UNKNOWN: whether a qlt "
			"constant covers Q depends on its named endpoints");
	}

	/// @brief Whether @p x is empty when it is exact; an UNKNOWN error
	/// otherwise, its emptiness depending on named endpoints.
	static result<bool> is_zero(const qlt& x) {
		if (exact_constant(x)) return result<bool>{is_qlt_zero(x)};
		result<bool> r;
		return r.with_error(code::solver_error, "UNKNOWN: the emptiness of "
			"a qlt constant depends on its named endpoints");
	}

	/// @brief The literal `1`: the typed 1 of qlt is the rational 1.
	static std::string literal_one(tref) { return "1"; }

	/// @brief The literal `0`: the typed 0 of qlt is the rational 0.
	static std::string literal_zero(tref) { return "0"; }

	/// @brief Return @p x: a qlt is normalised at construction.
	static result<qlt> normalize(const qlt& x) {
		return result<qlt>{normalize_qlt(x)};
	}

	/// @brief A part of the first piece of @p x (the piece itself when its
	/// midpoint is degenerate); @p st is ignored.
	static result<qlt> splitter(const qlt& x, splitter_type st) {
		return result<qlt>{qlt_splitter(x, st)};
	}

	/// @brief The point `{1/2}` (qlt_splitter_one) as a `bf` constant: a
	/// qlt value is one rational, so no set is interned even here (qlt is
	/// no Boolean algebra, and the point solver does not split).
	static tref splitter_one(tref) {
		const size_t ba_type = ba_types<node_t>::id(qlt_type<node_t>());
		return tau::get(tau::bf, tau::get_ba_constant(
			typename node_t::constant(qlt_splitter_one()), ba_type));
	}

	/// @brief Return @p sym unchanged: qlt has no symbol simplification.
	static tref simplify_symbol(tref sym) { return simplify_qlt_symbol(sym); }

	/// @brief Return @p term unchanged: qlt has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{simplify_qlt_term(term)}; }

	/**
	 * @brief Parse the qlt literal @p src.
	 * @param src The literal text; the type annotation is ignored.
	 * @return The constant typed `qlt`, or an error naming why @p src is not
	 * one.
	 */
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		return parse_qlt<PackBAs...>(src);
	}

	/**
	 * @brief `true` when @p src is a truncated qlt literal, not a bad one.
	 *
	 * Distinct from `parse` failing, which cannot tell the two apart; the REPL
	 * keeps reading on truncation and stops on a genuine syntax error.
	 */
	static bool literal_incomplete(const std::string& src) {
		return literal_incomplete_with<qlt_parser>(src);
	}

	/** @brief What a constant of the type is, for a refused one. */
	static std::string constant_form(tref) {
		return "a rational such as 3/2, or a name";
	}

	/**
	 * @brief The singleton `{0}` typed @p ba_type, wrapped as a bf constant.
	 *
	 * A dense linear order has no bottom element, so qlt's default is the
	 * finite rational 0 rather than bf_f.
	 */
	static tref zero_constant(size_t ba_type) {
		qlt z;
		qlt_piece p;
		p.lo = qlt_endpoint{qlt_rational(0, 1), qlt_bound::CLOSED};
		p.hi = qlt_endpoint{qlt_rational(0, 1), qlt_bound::CLOSED};
		z.pieces.push_back(p);
		return tau::get(tau::bf, { tau::get_ba_constant(
			typename node_t::constant(z), ba_type) });
	}

	/**
	 * @brief What a bare `0` (@p one false) or `1` written in a qlt term
	 * stands for: the rational 0 or 1, the same value as `{0}:qlt` and
	 * `{1}:qlt` (as Ohad suggested: "0 is just
	 * another rational"). The type check replaces it before any hook sees
	 * it, so no later step reads it as an end of the order.
	 *
	 * The one place of that decision: returning nullptr makes the type
	 * check refuse a bare 0 or 1 in a qlt term instead.
	 */
	static tref bare_end_point(size_t ba_type, bool one) {
		return point_constant(ba_type, qlt_rational(one ? 1 : 0, 1));
	}

	/**
	 * @brief The point a numeral written without braces stands for in a
	 * qlt position (`x:qlt < 1/2`), as a ba_constant node typed @p ba_type:
	 * an integer, a fraction, a decimal or an exponent form, exact at any
	 * size (qlt_rational_from_numeral). nullptr for any other text, a name
	 * or an infinity included.
	 */
	static tref point_from_numeral(size_t ba_type, const std::string& text) {
		auto v = qlt_rational_from_numeral(text);
		return v ? point_constant(ba_type, *v) : nullptr;
	}

	/// @brief The ba_constant node of the point @p v, typed @p ba_type.
	static tref point_constant(size_t ba_type, const qlt_rational& v) {
		qlt z;
		z.pieces.push_back(qlt_piece{ qlt_endpoint{ v, qlt_bound::CLOSED },
			qlt_endpoint{ v, qlt_bound::CLOSED } });
		return tau::get_ba_constant(typename node_t::constant(z), ba_type);
	}

	/**
	 * @brief The named endpoints of the qlt constant @p c (`{c}`,
	 * `{[a, +inf)}`), the values a specification leaves open; `+inf` and
	 * `-inf` are no names.
	 * @return The names, sorted and without repeats; nullopt when @p c is
	 * not a qlt constant.
	 */
	static std::optional<std::vector<std::string>> constant_names(tref c) {
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (!x.is_ba_constant()) return std::nullopt;
		auto v = x.get_ba_constant();
		if (!std::holds_alternative<qlt>(v)) return std::nullopt;
		std::vector<std::string> names;
		for (const auto& piece : std::get<qlt>(v).pieces)
			for (const auto& e : { piece.lo.val, piece.hi.val })
				if (e.is_sym()) names.push_back(e.sym);
		std::sort(names.begin(), names.end());
		names.erase(std::unique(names.begin(), names.end()), names.end());
		return names;
	}

	/**
	 * @brief The name of the constant symbol the qlt constant @p c is: a
	 * named point `{c}` is a rational whose value is not known, a constant
	 * symbol whose value belongs to the model, the same constant as the
	 * uninterpreted constant `<:c>` of the type (one constant per name).
	 * @return The name; nullopt for a rational, or a node that is no qlt
	 * constant.
	 */
	static std::optional<std::string> constant_symbol(tref c) {
		const auto& t = tau::get(c);
		const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
		if (!x.is_ba_constant()) return std::nullopt;
		auto v = x.get_ba_constant();
		if (!std::holds_alternative<qlt>(v)) return std::nullopt;
		const qlt& q = std::get<qlt>(v);
		if (!tau_constant_is_value(q) || !q.pieces[0].lo.val.is_sym())
			return std::nullopt;
		return q.pieces[0].lo.val.sym;
	}

	/**
	 * @brief The order of two qlt singleton constants. `0` and `1` are the
	 * order's sentinels below and above every point, not points, so they
	 * compare as nothing here.
	 * @return Negative, zero or positive as @p a is below, at or above @p b;
	 * nullopt when either is not a qlt constant or the order is not
	 * determined.
	 */
	static std::optional<int> dense_order_compare(size_t, tref a, tref b) {
		auto operand = [](tref c) -> const tau& {
			const auto& t = tau::get(c);
			return t.is(tau::bf) && t.has_child() ? t[0] : t;
		};
		const auto& x = operand(a);
		const auto& y = operand(b);
		if (!x.is_ba_constant() || !y.is_ba_constant()) return std::nullopt;
		return qlt_singleton_cmp<node_t>(x, y);
	}

	/**
	 * @brief Whether @p t denotes one point whatever its variables: a
	 * variable, or an exact constant of one point. The typed 0 and 1 are
	 * the order's ends, which dense_order_compare refuses; a set constant
	 * and a compound term are no point.
	 */
	static bool term_is_domain_element(size_t ba_type, tref t) {
		const auto& x = tau::get(t);
		const auto& v = x.is(tau::bf) && x.has_child() ? x[0] : x;
		if (v.is(tau::variable)) return true;
		return dense_order_compare(ba_type, t, t) == 0
			&& exact_constant(std::get<qlt>(v.get_ba_constant()));
	}

	/**
	 * @brief Whether `<` is total between @p a and @p b: it is on the
	 * points, not on a set of them.
	 */
	static bool order_is_total(size_t ba_type, tref a, tref b) {
		return term_is_domain_element(ba_type, a)
			&& term_is_domain_element(ba_type, b);
	}

	/**
	 * @brief The point qlt_pick_point gives strictly between @p lo and
	 * @p hi (either may be missing): the same pick as the order solver's.
	 * @param ba_type Type id the returned constant carries.
	 * @param lo Lower singleton constant, or nullptr.
	 * @param hi Upper singleton constant, or nullptr.
	 * @return The singleton as a bf constant; nullptr when a given bound is
	 * not a finite closed singleton or no point lies between them.
	 */
	static tref dense_order_between(size_t ba_type, tref lo, tref hi) {
		auto point = [](tref c) -> std::optional<qlt_rational> {
			const auto& t = tau::get(c);
			const auto& x = t.is(tau::bf) && t.has_child() ? t[0] : t;
			if (!x.is_ba_constant()) return std::nullopt;
			auto v = x.get_ba_constant();
			if (!std::holds_alternative<qlt>(v)) return std::nullopt;
			return qlt_point_of(std::get<qlt>(v));
		};
		std::optional<qlt_rational> a, b;
		if (lo && !(a = point(lo))) return nullptr;
		if (hi && !(b = point(hi))) return nullptr;
		// the solvers' own pick, so a run and solve agree. Equal ends
		// are the one point itself: the data game asks for it when an
		// output equals a known point (`o = i`). Ends out of order
		// leave no point: nullptr, never a point outside the gap (the
		// data game then places no value, its constraint is F).
		auto picked = a && b && *a == *b ? a : qlt_pick_point(a, b);
		if (!picked) return nullptr;
		const qlt_rational v = *picked;
		qlt z;
		qlt_piece p;
		p.lo = qlt_endpoint{ v, qlt_bound::CLOSED };
		p.hi = qlt_endpoint{ v, qlt_bound::CLOSED };
		z.pieces.push_back(p);
		return tau::get(tau::bf, { tau::get_ba_constant(
			typename node_t::constant(z), ba_type) });
	}

	/**
	 * @brief The points that stand for every point of Q in @p fm, simplest
	 * first (qlt_dense_order_candidates).
	 * @return nullopt when a constant of @p fm has a named or inexact
	 * endpoint.
	 */
	static std::optional<std::vector<tref>> dense_order_candidates(
		size_t ba_type, tref fm)
	{
		return qlt_dense_order_candidates<node_t>(ba_type, fm);
	}

	/**
	 * @brief Decide a quantifier over a qlt variable, a point, by DLO
	 * elimination or by the cells the constants' endpoints cut Q into
	 * (see qlt_omcat_qe).
	 *
	 * Answers satisfiability rather than the satisfying interval, which stays
	 * qlt's own: nullopt says the truth depends on the other variables, and
	 * core asks @ref omcat_qe_residual or keeps the binder.
	 */
	static std::optional<bool> omcat_qe(tref var, tref body) {
		return qlt_omcat_qe<node_t>(var, body);
	}

	/**
	 * @brief Decide a formula over qlt constants alone whose comparisons the
	 * hooks leave standing, which happens when a constant has a named
	 * endpoint: the formula holds when it holds wherever the names lie.
	 */
	static std::optional<bool> decide_ground(tref form) {
		return qlt_ground_truth<node_t>(form);
	}

	/**
	 * @brief Eliminate an existential qlt variable bounded on both sides
	 * by other terms (Fourier-Motzkin for a dense order), or whose body has
	 * one other free variable y, as the set of points y may take
	 * (qlt_cells_residual); any other Boolean combination of comparisons
	 * of the variable with points by test points (qlt_test_point_residual),
	 * so that no such binder is left standing. A meet of two variables
	 * compared with 0 is read as the (dis)equality of the points first
	 * (qlt_point_meets).
	 */
	static tref omcat_qe_residual(tref var, tref body) {
		body = qlt_point_meets<node_t>(body);
		if (tref r = qlt_dlo_fm_residual<node_t>(var, body)) return r;
		if (tref r = qlt_cells_residual<node_t>(var, body)) return r;
		return qlt_test_point_residual<node_t>(var, body);
	}

	/** @brief A point satisfying @p conj as the value of @p var; nullopt
	 * when the elimination determines no interval or no piece of it holds a
	 * rational point. */
	static std::optional<tref> codegen_witness(tref var, tref conj) {
		return qlt_codegen_witness<node_t>(var, conj);
	}

	/** @brief @p x as the text a generated program holds; nullopt when it
	 * is not a finite point. */
	static result<std::optional<std::string>> codegen_constant_text(
		const qlt& x)
	{
		return result<std::optional<std::string>>(
			qlt_codegen_constant_text(x));
	}

	/** @brief The point codegen_constant_text wrote. */
	static std::optional<qlt> codegen_constant(tref,
		const std::string& text)
	{
		return qlt_codegen_constant(text);
	}

	/**
	 * @brief A model of @p sys in points; nullopt when no points satisfy
	 * it, an UNKNOWN error when it cannot be decided.
	 */
	static result<std::optional<solution<node_t>>>
		omcat_solve_inequality_system(
		const inequality_system<node_t>& sys,
		const solver_options& options)
	{
		return qlt_omcat_solve_inequality_system<node_t>(sys, options);
	}

	/**
	 * @brief The least or greatest model of @p form over one qlt
	 * variable (qlt_solve_extreme); an error when there is none although
	 * solutions exist, or when it cannot be decided.
	 */
	static result<std::optional<solution<node_t>>> solve_extreme(
		tref form, bool maximum)
	{
		return qlt_solve_extreme<node_t>(form, maximum,
			ba_types<node_t>::id(qlt_type<node_t>()));
	}
};

} // namespace idni::tau_lang

#include "boolean_algebras/qlt/qlt_ba_hooks_ext.tmpl.h"
#include "boolean_algebras/qlt/qlt_qe.tmpl.h"
#include "boolean_algebras/qlt/qlt_solver.tmpl.h"
#include "boolean_algebras/qlt/qlt_codegen.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_DESCRIPTOR_TMPL_H__
