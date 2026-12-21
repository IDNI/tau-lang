// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__NSO_BA_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__NSO_BA_TMPL_H__

#include "nso_ba.h"
#include "normal_forms.h"

#include "tau_diagnostics.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "nso_ba"

namespace idni::tau_lang {

// The report of a bf met by a wff that is no (in)equation: the operators
// have no channel for an error, so it waits in the pending report.
inline report nso_ba_unfoldable_report(std::string_view op) {
	report rep;
	rep.error(code::internal_error, std::string("nso_ba ") + std::string(op)
		+ ": a bf and a wff that is no (in)equation have no fold; "
		"the left operand is returned");
	return rep;
}

// type of a folded 0/1: the left operand's, else the right one's, so the
// result does not depend on which side is the untyped constant
template <typename... BAs>
requires BAsPack<BAs...>
static size_t nso_ba_fold_type(const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	size_t type = find_ba_type<node<BAs...>>(lt.get());
	return type != 0 ? type : find_ba_type<node<BAs...>>(rt.get());
}

template <typename... BAs>
requires BAsPack<BAs...>
const tree<node<BAs...>>& operator&(const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	using tau = tree<node<BAs...>>;

	// trivial cases
	if (lt.equals_0() || rt.equals_0()) return tau::get_0(
		nso_ba_fold_type(lt, rt));
	if (lt.equals_1()) return rt;
	if (rt.equals_1()) return lt;
	// more elaborate cases
	if (lt[0].is_ba_constant() && rt[0].is_ba_constant()
		&& !pack_type_is_non_aba_omcat<node<BAs...>>(
			lt[0].get_ba_type()))
	{
		DBG(assert(lt[0].get_ba_type() == rt[0].get_ba_type()
			&& lt[0].get_ba_type() > 0);)
		return tau::get(tau::build_bf_ba_constant(
			lt[0].get_ba_constant() & rt[0].get_ba_constant(),
			lt[0].get_ba_type()));
	}
	if (lt.is(tau::bf) && rt.is(tau::bf))
		return tau::get(tau::build_bf_and(lt.get(), rt.get()));
	if (lt.is(tau::bf) && rt[0].is(tau::bf_eq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_eq_0((lt & n_rt[0][0]).get()));
	}
	if (lt.is(tau::bf) && rt[0].is(tau::bf_neq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_neq_0((lt & n_rt[0][0]).get()));
	}
	// an (in)equation against a bf: & is commutative, so mirror the
	// bf-against-(in)equation cases above
	if (lt.is(tau::wff) && rt.is(tau::bf)
		&& (lt[0].is(tau::bf_eq) || lt[0].is(tau::bf_neq)))
		return rt & lt;
	if (lt.is(tau::wff) && rt.is(tau::wff))
		return tau::get(tau::build_wff_and(lt.get(), rt.get()));
	// a bf against a wff that is no (in)equation has no fold: report it
	// (at the next boundary) rather than drop one operand silently
	if ((lt.is(tau::bf) && rt.is(tau::wff))
		|| (lt.is(tau::wff) && rt.is(tau::bf))) {
		note_pending_report(nso_ba_unfoldable_report("and"));
		return lt;
	}
	DBG(assert(false && "nso_ba and: wrong types");)
	return lt;
}

template <typename... BAs>
requires BAsPack<BAs...>
const tree<node<BAs...>>& operator|(const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	using tau = tree<node<BAs...>>;


	// trivial cases
	if (lt.equals_1() || rt.equals_1()) return tau::get_1(nso_ba_fold_type(lt, rt));
	if (lt.equals_0()) return rt;
	if (rt.equals_0()) return lt;
	// more elaborate cases
	if (lt[0].is_ba_constant() && rt[0].is_ba_constant()
		&& !pack_type_is_non_aba_omcat<node<BAs...>>(
			lt[0].get_ba_type()))
	{
		DBG(assert(lt[0].get_ba_type() == rt[0].get_ba_type()
			&& lt[0].get_ba_type() > 0);)
		return tau::get(tau::build_bf_ba_constant(
			lt[0].get_ba_constant() | rt[0].get_ba_constant(),
			lt[0].get_ba_type()));
	}
	if (lt.is(tau::bf) && rt.is(tau::bf))
		return tau::get(tau::build_bf_or(lt.get(), rt.get()));
	if (lt.is(tau::bf) && rt[0].is(tau::bf_eq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_eq_0((lt | n_rt[0][0]).get()));
	}
	if (lt.is(tau::bf) && rt[0].is(tau::bf_neq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_neq_0((lt | n_rt[0][0]).get()));
	}
	// an (in)equation against a bf: | is commutative, so mirror the
	// bf-against-(in)equation cases above
	if (lt.is(tau::wff) && rt.is(tau::bf)
		&& (lt[0].is(tau::bf_eq) || lt[0].is(tau::bf_neq)))
		return rt | lt;
	if (lt.is(tau::wff) && rt.is(tau::wff))
		return tau::get(tau::build_wff_or(lt.get(), rt.get()));
	// a bf against a wff that is no (in)equation has no fold: report it
	// (at the next boundary) rather than drop one operand silently
	if ((lt.is(tau::bf) && rt.is(tau::wff))
		|| (lt.is(tau::wff) && rt.is(tau::bf))) {
		note_pending_report(nso_ba_unfoldable_report("or"));
		return lt;
	}
	DBG(assert(false && "nso_ba or: wrong types");)
	return lt;
}

template <typename... BAs>
requires BAsPack<BAs...>
const tree<node<BAs...>>& operator~(const tree<node<BAs...>>& lt) {
	using tau = tree<node<BAs...>>;


	// trivial cases
	if (lt.equals_0()) return tau::get_1(find_ba_type<node<BAs...>>(lt.get()));
	if (lt.equals_1()) return tau::get_0(find_ba_type<node<BAs...>>(lt.get()));

	// more elaborate cases
	if (lt[0].is_ba_constant()
		&& !pack_type_is_non_aba_omcat<node<BAs...>>(
			lt[0].get_ba_type()))
	{
		DBG(assert(lt[0].get_ba_type() > 0);)
		return tau::get(tau::build_bf_ba_constant(
			~lt[0].get_ba_constant(), lt[0].get_ba_type()));
	}
	if (lt.is(tau::bf))
		return tau::get(tau::build_bf_neg(lt.get()));
	if (lt[0].is(tau::bf_eq)) {
		tau n_lt = tau::get(norm_equation<node<BAs...>>(lt.get()));
		return tau::get(tau::build_bf_eq_0((~n_lt[0][0]).get()));
	}
	if (lt[0].is(tau::bf_neq)) {
		tau n_lt = tau::get(norm_equation<node<BAs...>>(lt.get()));
		return tau::get(tau::build_bf_neq_0((~n_lt[0][0]).get()));
	}
	if (lt.is(tau::wff))
		return tau::get(tau::build_wff_neg(lt.get()));
	DBG(assert(false && "nso_ba neg: wrong types");)
	return lt;
}

template <typename... BAs>
requires BAsPack<BAs...>
const tree<node<BAs...>>& operator^(const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	using tau = tree<node<BAs...>>;


	// trivial cases
	if (lt.equals_0()) return rt;
	if (rt.equals_0()) return lt;

	// more elaborate cases
	if (lt[0].is_ba_constant() && rt[0].is_ba_constant()
		&& !pack_type_is_non_aba_omcat<node<BAs...>>(
			lt[0].get_ba_type()))
	{
		DBG(assert(lt[0].get_ba_type() == rt[0].get_ba_type()
			&& lt[0].get_ba_type() > 0);)
		return tau::get(tau::build_bf_ba_constant(
			lt[0].get_ba_constant() ^ rt[0].get_ba_constant(),
			lt[0].get_ba_type()));
	}
	if (lt.is(tau::bf) && rt.is(tau::bf))
		return tau::get(tau::build_bf_xor(lt.get(), rt.get()));
	if (lt.is(tau::bf) && rt[0].is(tau::bf_eq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_eq_0((lt ^ n_rt[0][0]).get()));
	}
	if (lt.is(tau::bf) && rt[0].is(tau::bf_neq)) {
		tau n_rt = tau::get(norm_equation<node<BAs...>>(rt.get()));
		return tau::get(tau::build_bf_neq_0((lt ^ n_rt[0][0]).get()));
	}
	// an (in)equation against a bf: ^ is commutative, so mirror the
	// bf-against-(in)equation cases above
	if (lt.is(tau::wff) && rt.is(tau::bf)
		&& (lt[0].is(tau::bf_eq) || lt[0].is(tau::bf_neq)))
		return rt ^ lt;
	if (lt.is(tau::wff) && rt.is(tau::wff))
		return tau::get(tau::build_wff_xor(lt.get(), rt.get()));
	// a bf against a wff that is no (in)equation has no fold: report it
	// (at the next boundary) rather than drop one operand silently
	if ((lt.is(tau::bf) && rt.is(tau::wff))
		|| (lt.is(tau::wff) && rt.is(tau::bf))) {
		note_pending_report(nso_ba_unfoldable_report("xor"));
		return lt;
	}
	DBG(assert(false && "nso_ba xor: wrong types");)
	return lt;
}

template <typename... BAs>
requires BAsPack<BAs...>
const tree<node<BAs...>>& operator+(const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	return lt ^ rt;
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> decide_zero(const tree<node<BAs...>>& lt) {
	using node = node<BAs...>;
	using tau = tree<node>;
	result<bool> r;

	// trivial cases
	if (lt.equals_0()) return r.with_value(true);
	if (lt.equals_1()) return r.with_value(false);

	// more elaborate cases
	if (lt[0].is_ba_constant())
		return node::ba::is_zero(lt[0].get_ba_constant());
	if (lt.is(tau::bf))  return r.with_value(lt.equals_0());
	if (lt.is(tau::wff)) return r.with_value(lt.equals_F());
	DBG(assert(false && "nso_ba decide_zero: wrong types");)
	return r.with_value(false);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> decide_one(const tree<node<BAs...>>& lt) {
	using node = node<BAs...>;
	using tau = tree<node>;
	result<bool> r;

	// trivial cases
	if (lt.equals_0()) return r.with_value(false);
	if (lt.equals_1()) return r.with_value(true);

	// more elaborate cases
	if (lt[0].is_ba_constant())
		return node::ba::is_one(lt[0].get_ba_constant());
	if (lt.is(tau::bf))  return r.with_value(lt.equals_1());
	if (lt.is(tau::wff)) return r.with_value(lt.equals_T());
	DBG(assert(false && "nso_ba decide_one: wrong types");)
	return r.with_value(false);
}

// The bool predicates have no channel for a report: an undecided constant
// reads as neither zero nor one.
template <typename... BAs>
requires BAsPack<BAs...>
bool is_zero(const tree<node<BAs...>>& lt) {
	return decide_zero(lt).value_or(false);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool is_one(const tree<node<BAs...>>& lt) {
	return decide_one(lt).value_or(false);
}

// We overload the == operator for tau in order to account for typed constants
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return tree<node<BAs...>>::subtree_equals(lt.get(), rt.get());
}

// Also define != again in terms of ==
template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return !(lt == rt);
}

// We overload spaceship operator in order to have deterministic operators across
// program runs
// In this comparison typed and non-typed Tau constants are considered different
template <typename... BAs>
requires BAsPack<BAs...>
std::weak_ordering operator<=>(
	const tree<node<BAs...>>& lt,
	const tree<node<BAs...>>& rt)
{
	if (tree<node<BAs...>>::subtree_equals(lt.get(), rt.get()))
		return std::weak_ordering::equivalent;
	return tree<node<BAs...>>::subtree_less(lt.get(), rt.get())
		? std::weak_ordering::less
		: std::weak_ordering::greater;
}

// We list all ordering operators explicitly
template <typename... BAs>
requires BAsPack<BAs...>
bool operator<(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return (lt <=> rt) < 0;
}
template <typename... BAs>
requires BAsPack<BAs...>
bool operator<=(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return (lt <=> rt) <= 0;
}
template <typename... BAs>
requires BAsPack<BAs...>
bool operator>(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return (lt <=> rt) > 0;
}
template <typename... BAs>
requires BAsPack<BAs...>
bool operator>=(const tree<node<BAs...>>& lt, const tree<node<BAs...>>& rt) {
	return (lt <=> rt) >= 0;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tree<node<BAs...>>& lt, const bool& rt) {
	return rt ? is_one(lt) : is_zero(lt);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const bool lt, const tree<node<BAs...>>& rt) {
	return rt == lt;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__NSO_BA_TMPL_H__
