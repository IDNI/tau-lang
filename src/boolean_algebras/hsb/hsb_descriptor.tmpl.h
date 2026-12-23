// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file hsb_descriptor.tmpl.h
 * @brief Descriptor through which core reaches the hsb Boolean algebra.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/hsb/parser/hsb_parser.generated.h"
#include "boolean_algebras/ba_descriptor_named.h"
#include "boolean_algebras/ba_literal_parse.h"
#include "ba_types.h"
#include "boolean_algebras/hsb/hsb_options.h"

namespace idni::tau_lang {

/**
 * @brief The hsb descriptor: half-open polyhedra in R^d. Each member answers
 * the contract `ba_descriptor_complete` (ba_descriptor.h) names for it.
 */
template <typename... PackBAs>
struct ba_descriptor<hsb, node<PackBAs...>>
	: ba_descriptor_named<ba_descriptor<hsb, node<PackBAs...>>,
		hsb, node<PackBAs...>>
{
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;
	/// The members derived from type_name (ba_descriptor_named).
	using named = ba_descriptor_named<ba_descriptor, hsb, node_t>;
	using named::bf_constant;

	/// Type name the pack registers for hsb.
	static constexpr const char* type_name = "hsb";
	/// The value order for atomless witness selection, independent of pool ids.
	static std::weak_ordering witness_order(const hsb& x, const hsb& y) {
		return x <=> y;
	}

	/// Default-type priority (lower wins); 50 like every non-core BA.
	static constexpr int default_type_priority = 50;

	/// The platform-independent 64-bit content hash of @p x.
	static std::uint64_t hash_constant(const hsb& x) { return x.content_hash(); }

	/** @brief hsb is atomless: it generalizes qint's intervals to polyhedra
	 * in R^d, so every nonzero element splits. */
	static constexpr bool atomless = true;
	/// hsb is an ABA, not a non-ABA omega-categorical type.
	static constexpr bool non_aba_omcat = false;

	/// The options of hsb, in hsb_options.h.
	static const option_set& declared_options() { return hsb_option_set; }

	/// Binds each option of hsb to its field.
	static result<void> bind_options(options_repository& repo) {
		return hsb_bind_options<node_t>(repo);
	}

	/// `true` when @p x is the top element as written; a normalized value
	/// that is the whole space is.
	static bool is_syntactic_one(const hsb& x) {
		return x.root_kind() == hsb::kind::top;
	}

	/// `true` when @p x is the bottom element as written; a normalized
	/// value that is empty is.
	static bool is_syntactic_zero(const hsb& x) {
		return x.root_kind() == hsb::kind::bot;
	}

	/// Whether @p x is the whole space, by LRA feasibility; an internal
	/// error when the solver does not decide.
	static result<bool> is_one(const hsb& x) {
		return decided(try_is_hsb_zero(~x));
	}

	/// Whether @p x is empty, by LRA feasibility; an internal error when
	/// the solver does not decide.
	static result<bool> is_zero(const hsb& x) {
		return decided(try_is_hsb_zero(x));
	}

	/// The answer @p v, or an internal error when there is none: cvc5
	/// decides QF_LRA, and the hsb solvers set no limit of their own (the
	/// command's limits stop the work before cvc5 is asked), so an
	/// undecided answer is a broken contract, not an UNKNOWN.
	static result<bool> decided(std::optional<bool> v) {
		result<bool> r;
		if (!v) return r.with_error(code::internal_error,
			lra_contract_broken);
		return r.with_value(*v);
	}

	/// The error of a QF_LRA question cvc5 left undecided or answered
	/// with a model value that does not parse (detail::lra_contract_breaks).
	static constexpr const char* lra_contract_broken = "the LRA solver "
		"left an hsb feasibility question undecided or gave a model "
		"value that does not parse, though it decides every such "
		"question";

	/// @p v, or an internal error when an LRA question asked since
	/// detail::lra_contract_breaks was @p before was read conservatively.
	template <typename T>
	static result<T> unless_contract_broken(size_t before, T v) {
		result<T> r;
		if (detail::lra_contract_breaks != before)
			return r.with_error(code::internal_error,
				lra_contract_broken);
		return r.with_value(std::move(v));
	}

	/// Source spelling of the top element.
	static std::string literal_one(tref) { return "top"; }

	/// Source spelling of the bottom element.
	static std::string literal_zero(tref) { return "bot"; }

	/// The normal form of @p x.
	static result<hsb> normalize(const hsb& x) {
		const size_t before = detail::lra_contract_breaks;
		hsb n = normalize_hsb(x);
		return unless_contract_broken(before, std::move(n));
	}

	/// A part of @p x below it (hsb_splitter); @p st is ignored. An internal
	/// error when the LRA solver answers no question that would give one.
	static result<hsb> splitter(const hsb& x, splitter_type st) {
		result<hsb> r;
		const size_t before = detail::lra_contract_breaks;
		hsb s = hsb_splitter(x, st);
		// hsb_splitter gives x back only when no DNF clause of x has a
		// point, which is a split of an empty x. A nonempty x there means
		// the solver answered nothing, and x is no proper part of itself.
		const bool same = s.root_ref() == x.root_ref();
		const std::optional<bool> zero = same ? try_is_hsb_zero(x)
			: std::optional<bool>(false);
		// an undecided LRA question on the way is a broken contract,
		// whatever the split it left
		if (!zero || detail::lra_contract_breaks != before)
			return r.with_error(code::internal_error,
				lra_contract_broken);
		if (same && !*zero) return r.with_error(code::internal_error,
			"internal error: the LRA solver found no point of a "
			"nonempty hsb constant to split");
		return r.with_value(std::move(s));
	}

	/// The fixed seed `{x[0] < 0}`, a proper part of top, as an hsb bf constant.
	static tref splitter_one(tref) {
		return bf_constant(hsb_splitter_one());
	}

	/// Returns @p sym unchanged: hsb has no symbol simplification.
	static tref simplify_symbol(tref sym) { return simplify_hsb_symbol(sym); }

	/// Returns @p term unchanged: hsb has no term simplification.
	static result<tref> simplify_term(tref term) { return result<tref>{simplify_hsb_term(term)}; }

	/// Parses an hsb literal @p src into a constant with its type; the type
	/// argument is ignored. An error carries the parse failure.
	static result<typename node_t::constant_with_type>
	parse(const std::string& src, tref)
	{
		return parse_hsb<PackBAs...>(src);
	}
	/**
	 * @brief `true` when @p src is a truncated hsb literal, not a bad one.
	 *
	 * Distinct from `parse` failing, which cannot tell the two apart; the REPL
	 * keeps reading on truncation and stops on a genuine syntax error.
	 */
	static bool literal_incomplete(const std::string& src) {
		return literal_incomplete_with<hsb_parser>(src);
	}

	/** @brief What a constant of the type is, for a refused one. */
	static std::string constant_form(tref) {
		return "a linear condition such as x[0] < 1";
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__
