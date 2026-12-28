// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__

#include "boolean_algebras/ba_literal_parse.h"
#include "boolean_algebras/hsb/hsb_options.h"

namespace idni::tau_lang {

/// Half-open polyhedra in R^d.
template <typename... BAs>
struct ba_descriptor<hsb, node<BAs...>>
	: ba_literal_descriptor<hsb, node<BAs...>,
		literal_incomplete_with<hsb_parser>>, ba_atomless,
	  ba_splitter_of_one<hsb, node<BAs...>, hsb_splitter_one>
{
	TAU_BA_PARSE(hsb, BAs)
	TAU_BA_LITERALS("hsb", "top", "bot", "a linear condition such as x[0] < 1")
	TAU_BA_OPTIONS(hsb_option_set, hsb_bind_options<node<BAs...>>)

	static std::uint64_t hash_constant(const hsb& x) { return x.content_hash(); }

	// The root alone decides the syntactic tests. The semantic ones need
	// linear feasibility even for a constant with no free symbols.
	static bool is_syntactic_one(const hsb& x) {
		return x.root_kind() == hsb::kind::top;
	}

	static bool is_syntactic_zero(const hsb& x) {
		return x.root_kind() == hsb::kind::bot;
	}

	static result<bool> is_one(const hsb& x) {
		return decided(try_is_hsb_zero(~x));
	}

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

	static result<hsb> normalize(const hsb& x) {
		const size_t before = detail::lra_contract_breaks;
		hsb n = normalize_hsb(x);
		return unless_contract_broken(before, std::move(n));
	}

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
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_DESCRIPTOR_TMPL_H__
