// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_TMPL_H__

#include "float_lowering.h" // Only for IDE resolution, not really needed.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "boolean_algebras/bv/float/float_words.h"
#include "rounding_mode.h"

namespace idni::tau_lang {

namespace float_lowering_detail {

using float_core::operation;

/// The bits of the constant @p v as a word of the float core.
inline float_core::numbers::word word_of(const bv& v) {
	std::string bits = v.getBitVectorValue(2);
	const size_t n = v.getSort().getBitVectorSize();
	if (bits.size() < n) bits.insert(0, n - bits.size(), '0');
	return float_core::numbers::of_digits(bits);
}

/// The word @p w as a constant.
inline bv value_of(const float_core::numbers::word& w) {
	const std::string bits = float_core::numbers::digits(w);
	return make_bitvector_value(bits.size(), bits, 2);
}

/// The builders of the lowering, over terms (`bf` nodes) and formulas.
template <NodeType node>
struct builder {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using word = float_core::numbers::word;

	const float_core::format f;
	/// The bits as an unsigned number.
	const size_t carrier;
	const float_core::core<float_core::numbers> k;

	explicit builder(const float_core::format& f_)
		: f(f_), carrier(bv_type_id<node>(f_.width())), k(f_) {}

	/// The term of type `bv[n]` with the bits of @p t.
	tref bits(tref t) const { return bv_carrier_term<node>(t); }
	tref constant(const word& w) const {
		return ts::constant(value_of(w), carrier); }

	static tref compare(size_t nt, tref a, tref b) {
		return tau::get(tau::wff,
			tau::get(static_cast<typename node::type>(nt), a, b));
	}
	static tref less(tref a, tref b) { return compare(tau::bf_lt, a, b); }
	static tref same(tref a, tref b) { return compare(tau::bf_eq, a, b); }
	static tref both(tref a, tref b) { return tau::build_wff_and(a, b); }
	static tref either(tref a, tref b) { return tau::build_wff_or(a, b); }
	static tref no(tref a) { return tau::build_wff_neg(a); }

	/// a >= c.
	tref from(tref a, const word& c) const {
		return no(less(a, constant(c))); }
	tref below(tref a, const word& c) const { return less(a, constant(c)); }
	tref above(tref a, const word& c) const { return less(constant(c), a); }

	word minus(const word& w) const { return k.neg(w); }
	/// The least positive normal number.
	word least_normal() const {
		return float_core::numbers::power(f.width(), f.fraction()); }

	/// Whether the bits @p a are after the bits @p b in the total order.
	///
	/// This and `before` name a first, so that a comparison names its
	/// operands in the order in which they are written: that order is the one
	/// of the coordinates of `solve --min` and `--max`, which are read from the
	/// typed tree, also from that of a history entry.
	tref after(tref a, tref b) const {
		const word m = k.sign_mask();
		return either(both(below(a, m), either(from(b, m), less(b, a))),
			both(from(a, m), less(a, b)));
	}
	/// Whether the bits @p a are before the bits @p b in the total order. Beside
	/// a constant there is no order to keep, and `after` has the shorter form.
	tref before(tref a, tref b) const {
		if (ts::value(a) || ts::value(b)) return after(b, a);
		const word m = k.sign_mask();
		return either(both(from(a, m), either(below(b, m), less(b, a))),
			both(less(a, b), below(b, m)));
	}

	tref is_nan(tref a) const {
		return either(both(above(a, k.infinity()), below(a, k.sign_mask())),
			above(a, minus(k.infinity())));
	}
	tref is_zero(tref a) const {
		return either(same(a, constant(k.zero())),
			same(a, constant(k.sign_mask())));
	}
	/// Whether a, without its sign, is from @p low to below @p high.
	tref magnitude_in(tref a, const word& low, const word& high) const {
		return either(both(from(a, low), below(a, high)),
			both(from(a, minus(low)), below(a, minus(high))));
	}
	/// C's comparison: none is a NaN, and a is before b, or the same number
	/// when @p or_equal.
	tref less_number(tref a, tref b, bool or_equal) const {
		tref zeros = both(is_zero(a), is_zero(b));
		return both(both(no(is_nan(a)), no(is_nan(b))), or_equal
			? either(zeros, no(after(a, b))) : both(no(zeros), before(a, b)));
	}
	/// The same with a after b.
	tref greater_number(tref a, tref b, bool or_equal) const {
		tref zeros = both(is_zero(a), is_zero(b));
		return both(both(no(is_nan(a)), no(is_nan(b))), or_equal
			? either(zeros, no(before(a, b))) : both(no(zeros), after(a, b)));
	}

	/// The formula of the test @p op of @p x.
	tref test(const float_core::call& c, const trefs& x) const {
		tref a = x[0], b = x.size() > 1 ? x[1] : nullptr;
		const word one = float_core::numbers::number(f.width(), 1);
		switch (c.op) {
		case operation::feq: return both(both(no(is_nan(a)), no(is_nan(b))),
			either(same(a, b), both(is_zero(a), is_zero(b))));
		case operation::flt: return less_number(a, b, false);
		case operation::fle: return less_number(a, b, true);
		case operation::fgt: return greater_number(a, b, false);
		case operation::fge: return greater_number(a, b, true);
		case operation::isnan: return is_nan(a);
		case operation::isinf: return either(same(a, constant(k.infinity())),
			same(a, constant(minus(k.infinity()))));
		case operation::isfinite:
			return magnitude_in(a, k.zero(), k.infinity());
		case operation::iszero: return is_zero(a);
		case operation::isnormal:
			return magnitude_in(a, least_normal(), k.infinity());
		case operation::issubnormal:
			return magnitude_in(a, one, least_normal());
		case operation::signbit: return from(a, k.sign_mask());
		case operation::fits_unsigned: case operation::fits_signed:
			return fits(a, c.width, c.op == operation::fits_signed);
		default: DBG(assert(false);) return tau::_F();
		}
	}

	/// Whether the value without its fraction is a number of `int[w]` or
	/// `bv[w]`: it is a number after the least one less 1 and before the
	/// greatest one plus 1, both rounded away from the numbers that fit.
	tref fits(tref a, size_t w, bool is_signed) const {
		using o = float_core::numbers;
		using float_core::rounding;
		// the exponents of an integer wider than the format's
		const size_t wide = std::max(w, f.width()) + 2;
		const word high = k.from_integer(rounding::up,
			o::power(wide, is_signed ? w - 1 : w), false);
		const word low = k.from_integer(rounding::down, is_signed
			? o::sub(o::sub(o::number(wide, 0), o::power(wide, w - 1)),
				o::number(wide, 1))
			: o::sub(o::number(wide, 0), o::number(wide, 1)), true);
		return both(before(constant(low), a), before(a, constant(high)));
	}

	/// The call @p c of @p x as the value of the type @p type.
	static tref call_term(const float_core::call& c, const trefs& x,
		size_t type)
	{
		const size_t bits_type = bv_type_id<node>(c.result_width());
		tref op = tau::get(node(tau::bf_float_op, c.pack(), 1, bits_type), x);
		return ts::cast(tau::get_typed(tau::bf, op, bits_type), type);
	}
};

/// The type of the operands of @p o, 0 when it has none.
template <NodeType node>
size_t operand_type(const tree<node>& o) {
	return o.has_child() && o.first_tree().is(tree<node>::bf)
		? bv_lowering_detail::terms<node>::type_of(o.first()) : 0;
}

template <NodeType node>
bool is_order(const tree<node>& o) {
	using tau = tree<node>;
	switch (o.value.nt) {
	case tau::bf_lt: case tau::bf_nlt: case tau::bf_lteq:
	case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
	case tau::bf_gteq: case tau::bf_ngteq: case tau::bf_interval:
		return true;
	default: return false;
	}
}

/// The operation the operator node @p o over a floating-point type is.
template <NodeType node>
operation operation_of(const tree<node>& o) {
	using tau = tree<node>;
	switch (o.value.nt) {
	case tau::bf_add: return operation::add;
	// neg(x) is read as `0 - x` and abs(x) as `max(x, 0 - x)`, marked
	case tau::bf_sub:
		return o.value.data ? operation::neg : operation::sub;
	case tau::bf_max:
		return o.value.data ? operation::abs : operation::max;
	case tau::bf_mul: return operation::mul;
	case tau::bf_div: return operation::div;
	case tau::bf_min: return operation::min;
	case tau::bf_float_op: case tau::bf_float_test: {
		const auto c = float_core::call::unpack(o.value.data);
		return c.is_typed() ? operation::none : c.op;
	}
	default: return operation::none;
	}
}

} // namespace float_lowering_detail

/** @internal @copydoc is_float_call @endinternal */
template <NodeType node>
bool is_float_call(tref t) {
	using tau = tree<node>;
	const auto& b = tau::get(t);
	return b.is(tau::bf) && b.children_size() == 1
		&& b.child_is(tau::bf_float_op)
		&& float_core::call::unpack(b[0].value.data).is_typed();
}

/** @internal @copydoc reads_float @endinternal */
template <NodeType node>
bool reads_float(const tree<node>& o) {
	using tau = tree<node>;
	using namespace float_lowering_detail;
	const size_t type = operand_type<node>(o);
	if (!type) return false;
	if (o.is(tau::bf_cast)) return o.value.data != cast_lowered
		&& o.get_ba_type() && (is_float_type_family<node>(type)
			|| is_float_type_family<node>(o.get_ba_type()));
	if (is_order<node>(o) || o.is(tau::bf_float_test)
		|| operation_of<node>(o) != operation::none)
			return float_format<node>(type).has_value();
	return false;
}

/** @internal @copydoc compares_float_bits @endinternal */
template <NodeType node>
bool compares_float_bits(tref x) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	if (!is_atomic_fm<node>(x)) return false;
	const auto& o = tau::get(x)[0];
	if (!float_lowering_detail::is_order<node>(o)) return false;
	if (const size_t type = float_lowering_detail::operand_type<node>(o);
		!type || is_float_type_family<node>(type)) return false;
	return o.find_top([](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf_cast) || !t.has_child()) return false;
		const size_t from = ts::type_of(t.first());
		return from && is_float_type_family<node>(from);
	}) != nullptr;
}

/** @internal @copydoc lower_float_atom @endinternal */
template <NodeType node>
tref lower_float_atom(const tree<node>& o) {
	using tau = tree<node>;
	using namespace float_lowering_detail;
	using ts = bv_lowering_detail::terms<node>;
	const bool as_called = tau::use_hooks;
	use_hooks_guard<node> hooks_on(true);
	const builder<node> b(*float_format<node>(operand_type<node>(o)));
	trefs x;
	for (tref c : o.children())
		x.push_back(b.bits(tau::trim_right_sibling(c)));
	// A formula read as written keeps a comparison that is always true, and the
	// streams and variables in it (lower_int_comparison). Numbers are compared.
	use_hooks_guard<node> hooks_as_called(as_called
		|| std::ranges::all_of(x, [](tref t) {
			return ts::value(t).has_value(); }));
	switch (o.value.nt) {
	case tau::bf_lt: case tau::bf_ngteq: return b.before(x[0], x[1]);
	case tau::bf_nlt: case tau::bf_gteq: return b.no(b.before(x[0], x[1]));
	case tau::bf_gt: case tau::bf_nlteq: return b.after(x[0], x[1]);
	case tau::bf_ngt: case tau::bf_lteq: return b.no(b.after(x[0], x[1]));
	case tau::bf_interval: return b.both(b.no(b.after(x[0], x[1])),
		b.no(b.after(x[1], x[2])));
	default: return b.test(float_core::call::unpack(o.value.data), x);
	}
}

/** @internal @copydoc lower_float_symbol @endinternal */
template <NodeType node>
tref lower_float_symbol(tref symbol) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using namespace float_lowering_detail;
	const auto& o = ts::op_of(symbol);
	if (!reads_float<node>(o) || !float_refusal<node>(o).empty())
		return symbol;
	use_hooks_guard<node> hooks_on(true);
	trefs x;
	for (tref c : o.children()) x.push_back(tau::trim_right_sibling(c));
	const size_t from = operand_type<node>(o);
	const auto f = float_format<node>(from);
	float_core::call c;
	c.mode = rounding_mode;
	if (o.is(tau::bf_cast)) {
		const size_t type = o.get_ba_type();
		const auto to = float_format<node>(type);
		if (o.value.data == cast_bits) return ts::cast(x[0], type);
		if (f && to) {
			c.op = operation::convert, c.of = *f, c.to = *to;
			// a NaN gives the one NaN of the type, also of its own
		} else if (f) {
			c.op = is_int_type_family<node>(type) ? operation::to_signed
				: operation::to_unsigned;
			c.of = *f, c.width = ts::width(type);
			c.mode = float_core::rounding::zero;
		} else {
			c.op = is_int_type_family<node>(from) ? operation::from_signed
				: operation::from_unsigned;
			c.of = *to;
		}
		return builder<node>::call_term(c, x, type);
	}
	const builder<node> b(*f);
	c.op = operation_of<node>(o), c.of = *f;
	auto constant = [&](const float_core::numbers::word& w) {
		return ts::constant(value_of(w), from); };
	const auto sign = b.k.sign_mask();
	const auto rest = float_core::numbers::bnot(sign);
	auto op = [&](size_t nt, tref l, tref r) {
		return ts::op(nt, { l, r }, from, false); };
	switch (c.op) {
	// (the operand of a marked `0 - x` is its second one)
	case operation::neg: return op(tau::bf_xor, x[1], constant(sign));
	case operation::abs: return op(tau::bf_and, x[0], constant(rest));
	case operation::copysign: return op(tau::bf_or,
		op(tau::bf_and, x[0], constant(rest)),
		op(tau::bf_and, x[1], constant(sign)));
	default: break;
	}
	// one node for one meaning: a mode the value does not depend on is not
	// told apart
	if (!float_core::rounds(c.op)) c.mode = float_core::rounding::even;
	return builder<node>::call_term(c, x, from);
}

/** @internal @copydoc float_cast_guard @endinternal */
template <NodeType node>
tref float_cast_guard(tref t, size_t target) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	const auto f = float_format<node>(ts::type_of(t));
	const size_t w = ts::width(target);
	if (!f || !w || is_float_type_family<node>(target)) return nullptr;
	float_core::call c;
	c.op = is_int_type_family<node>(target)
		? float_core::operation::fits_signed
		: float_core::operation::fits_unsigned;
	c.of = *f, c.width = w;
	// lowered with the rest of the tree
	return tau::get(tau::wff, tau::get(node(tau::bf_float_test, c.pack(), 0,
		0), tau::trim_right_sibling(t)));
}

/** @internal @copydoc float_call_operands @endinternal */
template <NodeType node>
tref float_call_operands(tref symbol) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using float_core::operation;
	const auto& o = ts::op_of(symbol);
	const auto c = float_core::call::unpack(o.value.data);
	trefs x;
	bool changed = false;
	for (tref a : o.children()) {
		a = tau::trim_right_sibling(a);
		const size_t from = ts::type_of(a), n = ts::width(from);
		const size_t type = c.op == operation::from_unsigned
			? bv_type_id<node>(n) : c.op == operation::from_signed
			? int_type_id<node>(n) : float_type_id<node>(c.of);
		if (from != type) {
			use_hooks_guard<node> hooks_on(true);
			a = ts::cast(a, type), changed = true;
		}
		x.push_back(a);
	}
	if (!changed) return symbol;
	const auto& t = tau::get(symbol);
	tref op = tau::get_raw(o.value, x.data(), x.size());
	return tau::get_raw(t.value, &op, 1);
}

/** @internal @copydoc fold_float_call @endinternal */
template <NodeType node>
tref fold_float_call(tref symbol) {
	using ts = bv_lowering_detail::terms<node>;
	using namespace float_lowering_detail;
	const auto& o = ts::op_of(symbol);
	std::vector<float_core::numbers::word> x;
	for (tref a : o.children()) {
		const auto v = ts::value(a);
		if (!v) return symbol;
		x.push_back(word_of(*v));
	}
	return ts::constant(value_of(float_core::evaluate<float_core::numbers>(
		float_core::call::unpack(o.value.data), x)), ts::type_of(symbol));
}

namespace float_lowering_detail {

/// Reads the shapes of the lowering back (raise_float_reading).
template <NodeType node>
struct float_raiser {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;

	/// A node without the hooks, which would lower it again.
	static tref raw(size_t nt, size_t data, const trefs& ch, size_t type,
		size_t outer)
	{
		use_hooks_guard<node> hooks_off(false);
		const node v = node::ba_typed(static_cast<typename node::type>(nt),
			type);
		tref op = tau::get(node(v.nt, data, v.term, v.ba_type, 0), ch);
		return outer == tau::wff ? tau::get(tau::wff, op)
			: tau::get_typed(tau::bf, op, type);
	}

	/// The test @p op of @p x, as it is written.
	static tref test(operation op, const trefs& x) {
		float_core::call c;
		c.op = op;
		return raw(tau::bf_float_test, c.pack(), x, 0, tau::wff);
	}

	/// The call `name(x)` of a name every number has: neg and abs.
	static tref call(std::string_view name, tref x, size_t type) {
		use_hooks_guard<node> hooks_off(false);
		return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			tau::get(tau::ref, trefs{ tau::get(tau::sym, std::string(name)),
				tau::get(tau::ref_args, tau::get(tau::ref_arg, x)) }), type),
			type);
	}

	/// The value of the call @p t (is_float_call) at the type @p type as it
	/// is written.
	static tref written(tref t, size_t type) {
		t = float_call_operands<node>(t);
		const auto& o = ts::op_of(t);
		const auto c = float_core::call::unpack(o.value.data);
		trefs x;
		for (tref a : o.children()) x.push_back(tau::trim_right_sibling(a));
		auto infix = [&](size_t nt, size_t value_type) {
			return raw(nt, 0, x, value_type, tau::bf); };
		switch (c.op) {
		case operation::from_unsigned: case operation::from_signed:
			return as_type(raw(tau::bf_cast, cast_written, x,
				float_type_id<node>(c.of), tau::bf), type);
		case operation::convert:
			return as_type(raw(tau::bf_cast, cast_written, x,
				float_type_id<node>(c.to), tau::bf), type);
		case operation::to_unsigned: return as_type(raw(tau::bf_cast,
			cast_written, x, bv_type_id<node>(c.width), tau::bf), type);
		case operation::to_signed: return as_type(raw(tau::bf_cast,
			cast_written, x, int_type_id<node>(c.width), tau::bf), type);
		default: break;
		}
		const size_t own = float_type_id<node>(c.of);
		tref value = nullptr;
		switch (c.op) {
		case operation::add: value = infix(tau::bf_add, own); break;
		case operation::sub: value = infix(tau::bf_sub, own); break;
		case operation::mul: value = infix(tau::bf_mul, own); break;
		case operation::div: value = infix(tau::bf_div, own); break;
		case operation::min: value = infix(tau::bf_min, own); break;
		case operation::max: value = infix(tau::bf_max, own); break;
		default: {
			// one written as a call: the operation alone, as it is parsed
			float_core::call as_written;
			as_written.op = c.op;
			value = raw(tau::bf_float_op, as_written.pack(), x, own, tau::bf);
		}
		}
		return as_type(value, type);
	}

	/// The bits of the term @p t at the type @p type, as they are written:
	/// @p t itself at its own type.
	static tref as_type(tref t, size_t type) {
		const size_t from = ts::type_of(t);
		if (from == type) return t;
		const size_t n = ts::width(type);
		if (is_float_type_family<node>(from)) {
			t = raw(tau::bf_cast, cast_bits, { t }, bv_type_id<node>(n),
				tau::bf);
			return is_int_type_family<node>(type)
				? raw(tau::bf_cast, 0, { t }, type, tau::bf)
				: is_float_type_family<node>(type)
					? raw(tau::bf_cast, cast_bits, { t }, type, tau::bf) : t;
		}
		if (!is_float_type_family<node>(type))
			return raw(tau::bf_cast, 0, { t }, type, tau::bf);
		if (is_int_type_family<node>(from))
			t = raw(tau::bf_cast, 0, { t }, bv_type_id<node>(n), tau::bf);
		return raw(tau::bf_cast, cast_bits, { t }, type, tau::bf);
	}

	/// The value of @p format type whose bits the unsigned term @p u are.
	static tref value_of_bits(tref u, size_t type) {
		if (const auto v = ts::value(u)) return ts::constant(*v, type);
		if (!ts::is_op(u, tau::bf_cast)) return nullptr;
		tref a = tau::trim_right_sibling(ts::op_of(u).first());
		return is_float_call<node>(a) ? ts::cast(a, type)
			: ts::type_of(a) == type ? a : nullptr;
	}

	/// The terms over which the comparisons under @p x are, and the one
	/// floating-point type they have; false when there are too many.
	static bool read_atoms(tref x, trefs& terms, size_t& type) {
		size_t atoms = 0;
		std::vector<tref> todo{ x };
		while (!todo.empty()) {
			const auto& t = tau::get(todo.back());
			todo.pop_back();
			if (t.is(tau::wff_and) || t.is(tau::wff_or)
				|| t.is(tau::wff_neg) || t.is(tau::wff))
			{
				// the first part first, so that operands come as written
				const trefs ch = t.get_children();
				todo.insert(todo.end(), ch.rbegin(), ch.rend());
				continue;
			}
			if (!is_order<node>(t) && !t.is(tau::bf_eq)
				&& !t.is(tau::bf_neq)) return false;
			if (++atoms > 24 || t.children_size() != 2) return false;
			for (tref c : t.children()) {
				c = tau::trim_right_sibling(c);
				if (std::find(terms.begin(), terms.end(), c) == terms.end())
					terms.push_back(c);
				if (!ts::is_op(c, tau::bf_cast)) continue;
				tref a = ts::op_of(c).first();
				size_t own = ts::type_of(a);
				if (is_float_call<node>(tau::trim_right_sibling(a))) {
					const auto k = float_core::call::unpack(
						ts::op_of(a).value.data);
					own = k.op == operation::convert
						? float_type_id<node>(k.to)
						: float_type_id<node>(k.of);
				}
				if (float_format<node>(own)) {
					if (type && type != own) return false;
					type = own;
				}
			}
		}
		if (!type || terms.size() > 12) return false;
		// they are the bits of its values
		const size_t carrier = bv_type_id<node>(ts::width(type));
		return std::ranges::all_of(terms, [&](tref u) {
			return ts::type_of(u) == carrier; });
	}

	/// @p x (negated when @p negated) in one form for all orders of its
	/// conjuncts and disjuncts and all spellings of a comparison.
	static std::string canonical(tref x, bool negated = false) {
		const auto& t = tau::get(x);
		if (t.is(tau::wff) && t.children_size() == 1)
			return canonical(t.first(), negated);
		if (t.is(tau::wff_neg)) return canonical(t.first(), !negated);
		if (t.is(tau::wff_and) || t.is(tau::wff_or)) {
			const bool conj = t.is(tau::wff_and) != negated;
			std::vector<std::string> parts;
			std::vector<tref> todo{ t.first(), t.second() };
			while (!todo.empty()) {
				tref p = todo.back();
				todo.pop_back();
				const auto& inner = tau::get(p).is(tau::wff)
					? tau::get(p)[0] : tau::get(p);
				if (inner.value.nt == t.value.nt)
					todo.push_back(inner.first()),
						todo.push_back(inner.second());
				else parts.push_back(canonical(p, negated));
			}
			std::sort(parts.begin(), parts.end());
			parts.erase(std::unique(parts.begin(), parts.end()),
				parts.end());
			std::string s = conj ? "(&" : "(|";
			for (const auto& p : parts) s += " " + p;
			return s + ")";
		}
		if (t.children_size() != 2) return "?" + std::to_string(
			reinterpret_cast<std::uintptr_t>(x));
		// a constant by its digits, any other term by its node
		auto id = [](tref a) -> std::string {
			if (const auto v = ts::value(a)) return "#" + float_core::numbers
				::digits(word_of(*v));
			return std::to_string(reinterpret_cast<std::uintptr_t>(
				tau::trim_right_sibling(a)));
		};
		std::string a = id(t.first()), b = id(t.second());
		auto less = [&](std::string l, std::string r, bool no) {
			// c < x is !(x < c + 1), but for the greatest c
			if (l.front() == '#' && r.front() != '#'
				&& l.find('0') != std::string::npos)
			{
				const size_t i = l.rfind('0');
				l[i] = '1';
				for (size_t j = i + 1; j < l.size(); ++j) l[j] = '0';
				std::swap(l, r), no = !no;
			}
			return (no != negated ? "!<" : "<") + l + "," + r;
		};
		switch (t.value.nt) {
		case tau::bf_lt: return less(a, b, false);
		case tau::bf_nlt: case tau::bf_gteq: return less(a, b, true);
		case tau::bf_gt: return less(b, a, false);
		case tau::bf_ngt: case tau::bf_lteq: return less(b, a, true);
		case tau::bf_ngteq: return less(a, b, false);
		case tau::bf_nlteq: return less(b, a, false);
		case tau::bf_eq: case tau::bf_neq:
			if (b < a) std::swap(a, b);
			return (t.is(tau::bf_neq) != negated ? "!=" : "=") + a + "," + b;
		default: return "?" + std::to_string(
			reinterpret_cast<std::uintptr_t>(x));
		}
	}

	/// The comparison or the test the formula @p x is the lowering of.
	static tref atom(tref x) {
		x = tau::trim_right_sibling(x);
		trefs terms, values;
		size_t type = 0;
		if (!read_atoms(x, terms, type)) return nullptr;
		size_t open = 0;
		for (tref u : terms) if (tref v = value_of_bits(u, type))
			values.push_back(v), open += !ts::value(v);
		// a comparison is of one or two values that are no constants
		if (!open || open > 2) return nullptr;
		const std::string shape = canonical(x);
		use_hooks_guard<node> hooks_on(true); // x is folded
		auto is_x = [&](const tau& o) {
			return canonical(lower_float_atom<node>(o)) == shape; };
		// the tests of one value
		for (tref a : values) {
			if (ts::value(a)) continue;
			for (const auto& op : float_core::named_operations) {
				if (!op.is_test || op.operands != 1) continue;
				tref o = test(op.op, { a });
				if (is_x(tau::get(o)[0])) return o;
			}
		}
		for (tref a : values) for (tref b : values) {
			if (a == b || (ts::value(a) && ts::value(b))) continue;
			if (open == 2 && (ts::value(a) || ts::value(b))) continue;
			// `a < b` and `b > a` are one comparison of two forms, as each
			// names its operands as written
			using nodes = std::pair<size_t, size_t>;
			for (auto [nt, turned] : { nodes{ tau::bf_lt, tau::bf_gt },
				nodes{ tau::bf_lteq, tau::bf_gteq } })
			{
				tref o = raw(nt, 0, { a, b }, 0, tau::wff);
				if (is_x(tau::get(o)[0]) || is_x(tau::get(
					raw(turned, 0, { b, a }, 0, tau::wff))[0])) return o;
			}
			using tests = std::pair<operation, operation>;
			for (auto [op, turned] : {
				tests{ operation::flt, operation::fgt },
				tests{ operation::fle, operation::fge },
				tests{ operation::feq, operation::feq } })
			{
				tref o = test(op, { a, b });
				if (is_x(tau::get(o)[0]) || is_x(tau::get(
					test(turned, { b, a }))[0])) return o;
			}
		}
		return nullptr;
	}

	/// The term @p x, over float[e,p] or between it and another type.
	static tref term(tref x) {
		const auto& o = ts::op_of(x);
		const size_t type = ts::type_of(x);
		if (o.is(tau::bf_cast)) {
			tref a = tau::trim_right_sibling(o.first());
			if (is_float_call<node>(a)) return written(a, type);
			// a cast of the number, raised already
			if (o.value.data == cast_written || o.value.data == cast_partial)
				return nullptr;
			const size_t from = ts::type_of(a);
			return from != type && ts::width(from) == ts::width(type)
				&& (is_float_type_family<node>(from)
					|| is_float_type_family<node>(type))
				? as_type(a, type) : nullptr;
		}
		const auto f = float_format<node>(type);
		if (!f || (!o.is(tau::bf_xor) && !o.is(tau::bf_and))
			|| o.children_size() != 2) return nullptr;
		// neg(x) and abs(x)
		const float_core::core<float_core::numbers> k(*f);
		const auto mask = o.is(tau::bf_xor) ? k.sign_mask()
			: float_core::numbers::bnot(k.sign_mask());
		for (size_t i : { size_t{ 0 }, size_t{ 1 } }) {
			const auto v = ts::value(tau::trim_right_sibling(o.child(i)));
			if (v && word_of(*v) == mask)
				return call(o.is(tau::bf_xor) ? "neg" : "abs",
					tau::trim_right_sibling(o.child(1 - i)), type);
		}
		return nullptr;
	}
};

} // namespace float_lowering_detail

/** @internal @copydoc raise_float_reading @endinternal */
template <NodeType node>
tref raise_float_reading(tref x) {
	using tau = tree<node>;
	using raiser = float_lowering_detail::float_raiser<node>;
	const auto& t = tau::get(x);
	if (t.children_size() != 1) return nullptr;
	if (t.is(tau::bf)) return raiser::term(x);
	return t.is(tau::wff) ? raiser::atom(x) : nullptr;
}

/** @internal @copydoc float_refusal @endinternal */
template <NodeType node>
std::string float_refusal(const tree<node>& o) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using namespace float_lowering_detail;
	auto named = [](size_t type) {
		std::string s = ba_types<node>::name_or_invalid(type);
		if (!s.empty() && s.front() == ':') s.erase(0, 1);
		return s;
	};
	const size_t type = operand_type<node>(o);
	if (!type) return {};
	const bool is_float = is_float_type_family<node>(type);
	auto operand = [&]() -> std::string {
		const std::string s = truncate_for_message(TAU_TO_STR(o.first()));
		// a bound variable has the name `b1` here, not the one typed
		return s.size() > 1 && s[0] == 'b' && s.find_first_not_of(
			"0123456789", 1) == s.npos ? "its operand" : "`" + s + "`"; };
	// what makes the operand of the operation @p f a floating-point value
	auto as_float = [&](std::string_view f, size_t operands) {
		const bool number = is_int_type_family<node>(type)
			|| is_bv_type_family<node>(type);
		return (number ? ": convert it, as in `" : ": write its type, as in `")
			+ std::string(f) + (number ? "((f32) x" : "(x:f32")
			+ (operands > 1 ? ", y" : "") + (operands > 2 ? ", z)`" : ")`");
	};
	switch (o.value.nt) {
	case tau::bf_mod: if (is_float) return "a floating-point type has no "
		"`%`: rem(x, y) is the remainder of IEEE 754";
		return {};
	case tau::bf_shl: case tau::bf_shr:
		if (is_float) return "a floating-point value is not shifted: "
			"multiply or divide it by a power of 2";
		if (o.children_size() == 2 && is_float_type_family<node>(
			ts::type_of(o.second()))) return "a shift count is a written "
				"number or an unsigned value";
		return {};
	case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor: return {};
	case tau::bf_float_op: case tau::bf_float_test: {
		const auto c = float_core::call::unpack(o.value.data);
		if (c.is_typed()) return {};
		const auto* name = float_core::find_operation(c.op);
		if (is_float || !name) return {};
		return std::string(name->name) + " takes floating-point values, and "
			+ operand() + " is of type " + named(type)
			+ as_float(name->name, name->operands);
	}
	case tau::bf_cast: {
		const size_t to = o.get_ba_type();
		const bool to_float = is_float_type_family<node>(to);
		if (o.value.data == cast_bits) {
			if (is_float == to_float) return is_float
				? "frombits takes bits, and " + operand() + " is of type "
					+ named(type)
				: "bits takes a floating-point value, and " + operand()
					+ " is of type " + named(type) + as_float("bits", 1);
			if (to_float && !float_format<node>(to)) return "frombits needs "
				"the format of its value: write it, as in `frombits(x):f32`";
			if (ts::width(to) != ts::width(type)) return to_float
				? named(to) + " has " + std::to_string(ts::width(to))
					+ " bits, and " + operand() + " is of type " + named(type)
				: operand() + " has " + std::to_string(ts::width(type))
					+ " bits, not those of " + named(to);
			return {};
		}
		if (to_float && !float_format<node>(to)) return "the format to "
			"convert " + operand() + " to is not known: write it, as in "
			"`(f32) x`";
		return {};
	}
	default: return {};
	}
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_TMPL_H__
