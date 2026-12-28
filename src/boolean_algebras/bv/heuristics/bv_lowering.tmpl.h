// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "bv_lowering.h"               // Only for IDE resolution, not really needed.
#include "float_lowering.h"
#include "overflow_mode.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace idni::tau_lang {

namespace bv_lowering_detail {

/// Whether the values of the type @p type, over n bits, are not read as the
/// unsigned numbers of `bv[n]`.
template <NodeType node>
bool is_read_apart(size_t type) {
	return is_int_type_family<node>(type) || is_float_type_family<node>(type);
}

/// A binary order is < or >, possibly negated. Keep the written operands
/// in place, since their first occurrences order the coordinates of solve.
struct order { bool greater, negated; };

/// The builders of the lowering and of its inverse, over terms (`bf` nodes).
template <NodeType node>
struct terms {
	using tau = tree<node>;

	static std::optional<order> order_of(size_t nt) {
		switch (nt) {
		case tau::bf_lt: case tau::bf_ngteq: return order{ false, false };
		case tau::bf_nlt: case tau::bf_gteq: return order{ false, true };
		case tau::bf_gt: case tau::bf_nlteq: return order{ true, false };
		case tau::bf_ngt: case tau::bf_lteq: return order{ true, true };
		default: return std::nullopt;
		}
	}

	/// The type of the term @p t.
	static size_t type_of(tref t) {
		const auto& b = tau::get(t);
		if (const size_t ty = b.get_ba_type(); ty) return ty;
		return b.has_child() ? b.first_tree().get_ba_type() : 0;
	}

	static size_t operand_type(const tau& o) {
		return o.has_child() && o.first_tree().is(tau::bf) ? type_of(o.first()) : 0;
	}

	/// The width of the type @p type, 0 when it has none.
	static size_t width(size_t type) {
		if (!type || !is_bv_type_family<node>(type)) return 0;
		tref tt = ba_types<node>::type_tree_or_null(type);
		if (!tt) return 0;
		const auto w = ba_descriptor<bv, node>::type_param(tt);
		return w ? *w : 0;
	}

	/// The operator node of the term @p t.
	static const tau& op_of(tref t) { return tau::get(t).first_tree(); }

	/// Whether the operator of @p t is @p nt.
	static bool is_op(tref t, size_t nt) {
		const auto& b = tau::get(t);
		return b.is(tau::bf) && b.children_size() == 1
			&& b.first_tree().value.nt == nt;
	}

	/// The value of the constant term @p t; nullopt when it is none.
	static std::optional<bv> value(tref t) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || b.children_size() != 1) return std::nullopt;
		const auto& c = b.first_tree();
		const size_t n = width(type_of(t));
		if (!n) return std::nullopt;
		if (c.is(tau::bf_f)) return make_bitvector_bottom_elem(n);
		if (c.is(tau::bf_t)) return make_bitvector_top_elem(n);
		if (!c.is(tau::ba_constant) || c.data() == 0) return std::nullopt;
		const auto k = c.get_ba_constant();
		const bv* v = std::get_if<bv>(&k);
		if (!v) return std::nullopt;
		const bv r = v->isBitVectorValue() ? *v : normalize_bv(*v);
		if (!r.isBitVectorValue()) return std::nullopt;
		return r;
	}

	/// The constant @p v at the type @p type, spelled as the hooks spell it.
	static tref constant(const bv& v, size_t type) {
		use_hooks_guard<node> hooks_on(true);
		typename node::constant c = { v };
		return tau::build_bf_ba_constant(c, type);
	}

	/// The number 2^k at the width @p n; 0 when k >= n.
	static bv power(size_t n, size_t k) {
		std::string bits(n, '0');
		if (k < n) bits[n - 1 - k] = '1';
		return make_bitvector_value(n, bits, 2);
	}

	/// -2^k modulo 2^n: the bits k and above.
	static bv minus_power(size_t n, size_t k) {
		return make_bitvector_value(n,
			std::string(n - k, '1') + std::string(k, '0'), 2);
	}

	/// Whether @p v is 0.
	static bool is_zero(const bv& v) {
		return v.getBitVectorValue(2).find('1') == std::string::npos;
	}

	static bv sum(const bv& a, const bv& b) {
		return normalize_bv(make_bitvector_add(a, b));
	}
	static bv negative(const bv& a) {
		return normalize_bv(make_bitvector_sub(
			make_bitvector_bottom_elem(a.getSort().getBitVectorSize()), a));
	}

	/// The operator @p nt over @p ch at the type @p type, marked exact when
	/// @p exact (the `ext` bit).
	static tref op(size_t nt, const trefs& ch, size_t type, bool exact,
		std::uint64_t data = 0, size_t outer = tau::bf)
	{
		tref o = tau::get(node(nt, data, true, type, exact), ch);
		return outer == tau::wff ? tau::get(tau::wff, o)
			: tau::get_typed(tau::bf, o, type);
	}

	/// The cast of @p t to @p type, marked as one the width rule of
	/// `overflow off` inserted when @p exact.
	static tref cast(tref t, size_t type, bool exact = false) {
		return op(tau::bf_cast, { t }, type, exact);
	}

	/// @p t + @p c. The constant stands second; one already there is added
	/// to it, and a sum with 0 is the other operand.
	static tref plus(tref t, const bv& c) {
		const size_t type = type_of(t);
		if (is_zero(c)) return t;
		if (const auto v = value(t)) return constant(sum(*v, c), type);
		if (is_op(t, tau::bf_add) && op_of(t).value.ext)
			if (const auto k = value(op_of(t).second()))
				return plus(tau::trim_right_sibling(op_of(t).first()),
					sum(*k, c));
		return op(tau::bf_add, { t, constant(c, type) }, type, true);
	}

	/// The two steps of conditional negation. Only subtraction carries
	/// the exact mark, and only xor can drop a zero on the left.
	static tref sign_op(size_t nt, tref a, tref b) {
		const size_t type = type_of(a);
		const auto x = value(a), y = value(b);
		const bool sub = nt == tau::bf_sub;
		if (x && y) return constant(normalize_bv(sub
			? make_bitvector_sub(*x, *y) : make_bitvector_xor(*x, *y)), type);
		if (y && is_zero(*y)) return a;
		if (!sub && x && is_zero(*x)) return b;
		return op(nt, { a, b }, type, sub);
	}

	/// All ones where the unsigned term @p a reads as a negative number,
	/// 0 elsewhere.
	static tref sign(tref a) {
		const size_t type = type_of(a), n = width(type);
		if (const auto v = value(a)) {
			const auto bits = v->getBitVectorValue(2);
			const bool neg = bits.size() == n && bits.front() == '1';
			return constant(neg ? make_bitvector_top_elem(n)
				: make_bitvector_bottom_elem(n), type);
		}
		tref top = n == 1 ? a : op(tau::bf_shr, { a,
			constant(make_bitvector_value(n, n - 1), type) }, type, true);
		return sign_op(tau::bf_sub,
			constant(make_bitvector_bottom_elem(n), type), top);
	}

	/// @p a negated where @p s is all ones, as it is where @p s is 0.
	static tref with_sign(tref a, tref s) {
		return sign_op(tau::bf_sub, sign_op(tau::bf_xor, a, s), s);
	}

	/// The unsigned term whose order is the signed order of the term @p t
	/// of type `int[n]`: its bits plus 2^(n - 1).
	static tref order_code(tref t) {
		const size_t n = width(type_of(t));
		return plus(bv_carrier_term<node>(t), power(n, n - 1));
	}
};

/// Whether the meaning of the operator node @p o over `int[n]` operands
/// depends on the reading. An operand that inference has not typed yet has
/// no width: the operator is read once it has one.
template <NodeType node>
bool reads_sign(const tree<node>& o) {
	using tau = tree<node>;
	using ts = terms<node>;
	switch (o.value.nt) {
	case tau::bf_interval: case tau::bf_cast: case tau::bf_shr:
	case tau::bf_min: case tau::bf_max: case tau::bf_div: case tau::bf_mod:
		break;
	default: if (!ts::order_of(o.value.nt)) return false;
	}
	const size_t type = ts::operand_type(o);
	if (!type || !is_int_type_family<node>(type)) return false;
	for (tref c : o.children())
		if (tau::get(c).is(tau::bf) && !ts::width(ts::type_of(c))) return false;
	return !o.is(tau::bf_cast) || ts::width(o.get_ba_type()) > ts::width(type);
}

/// Whether @p o is `0 - x` as `-x` is read, or `max(x, 0 - x)` as `abs(x)` is:
/// marked by the data of the node, until the tree is typed. One without a type
/// keeps its mark for the inference that gives it one.
template <NodeType node>
bool is_written_call(const tree<node>& o) {
	using tau = tree<node>;
	return (o.is(tau::bf_sub) || o.is(tau::bf_max)) && o.value.data != 0
		&& o.get_ba_type() != 0;
}

/// A step sees the original node and can rebuild it from the changed
/// children, optionally with a new value. Without a change it returns
/// nullptr. Rebuilding must not run the construction hooks.
template <NodeType node, typename Step>
tref rewrite(tref fm, Step step) {
	using tau = tree<node>;
	subtree_map<node, tref> changes;
	auto visit = [&](tref x) {
		auto rebuild = [&](const node* value = nullptr) -> tref {
			const auto& t = tau::get(x);
			trefs ch;
			bool changed = value != nullptr;
			for (tref c : t.children()) {
				auto it = changes.find(c);
				changed |= it != changes.end();
				ch.push_back(it == changes.end() ? c : it->second);
			}
			return changed ? tau::get_raw(value ? *value : t.value,
				ch.data(), ch.size()) : nullptr;
		};
		if (tref n = step(x, rebuild)) changes.insert_or_assign(x, n);
		return true;
	};
	post_order<node>(fm).search(visit);
	auto it = changes.find(fm);
	return it == changes.end() ? fm : it->second;
}

} // namespace bv_lowering_detail

/** @internal @copydoc bv_carrier_term @endinternal */
template <NodeType node>
tref bv_carrier_term(tref t) {
	using ts = bv_lowering_detail::terms<node>;
	const size_t type = ts::type_of(t), n = ts::width(type);
	if (!n || !bv_lowering_detail::is_read_apart<node>(type)) return t;
	const size_t target = bv_type_id<node>(n);
	if (const auto v = ts::value(t)) return ts::constant(*v, target);
	use_hooks_guard<node> hooks_on(true);
	return ts::cast(t, target);
}

/** @internal @copydoc lower_int_comparison @endinternal */
template <NodeType node>
tref lower_int_comparison(size_t nt, tref l, tref r) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	const bool as_called = tau::use_hooks;
	use_hooks_guard<node> hooks_on(true);
	tref a = ts::order_code(l), b = ts::order_code(r);
	// two numbers: their codes, of one width, compare as their digits do
	if (const auto x = ts::value(a), y = ts::value(b); x && y) {
		const std::string s = x->getBitVectorValue(2),
			t = y->getBitVectorValue(2);
		const auto cmp = ts::order_of(nt);
		DBG(assert(cmp);)
		if (cmp && s.size() == t.size())
			return ((cmp->greater ? s > t : s < t) != cmp->negated)
				? tau::_T() : tau::_F();
	}
	// A formula read as written keeps a comparison that is always true, and
	// the streams and variables in it.
	use_hooks_guard<node> hooks_as_called(as_called);
	return tau::get(tau::wff, tau::get(static_cast<typename node::type>(nt),
		a, b));
}

/** @internal @copydoc lower_int_extension @endinternal */
template <NodeType node>
tref lower_int_extension(tref t, size_t target, bool exact) {
	using ts = bv_lowering_detail::terms<node>;
	use_hooks_guard<node> hooks_on(true);
	const size_t n = ts::width(ts::type_of(t)), w = ts::width(target);
	const size_t wide = bv_type_id<node>(w);
	tref code = ts::order_code(t);
	const auto v = ts::value(code);
	tref u = v ? ts::constant(normalize_bv(make_bitvector_zero_extend(
			*v, w - n)), wide)
		: ts::cast(code, wide, exact);
	u = ts::plus(u, ts::minus_power(w, n - 1));
	return target == wide ? u : ts::cast(u, target);
}

namespace bv_lowering_detail {

/// A symbol that reads_sign accepted, folded as it is built when @p fold.
template <NodeType node>
tref int_symbol(tref symbol, bool fold) {
	using tau = tree<node>;
	using ts = terms<node>;
	const auto& o = ts::op_of(symbol);
	use_hooks_guard<node> hooks(fold);
	// the operands without their siblings
	tref a = tau::trim_right_sibling(o.first());
	const size_t type = ts::type_of(a), n = ts::width(type);
	const size_t carrier = bv_type_id<node>(n);
	const bool exact = o.value.ext != 0;
	const size_t nt = o.value.nt;
	if (nt == tau::bf_cast)
		return lower_int_extension<node>(a, o.get_ba_type(), exact);
	tref b = tau::trim_right_sibling(o.second());
	switch (nt) {
	case tau::bf_min: case tau::bf_max:
		return ts::cast(ts::plus(ts::op(nt, { ts::order_code(a),
			ts::order_code(b) }, carrier, exact), ts::power(n, n - 1)), type);
	case tau::bf_shr: {
		tref count = bv_carrier_term<node>(b);
		if (const auto k = ts::value(count)) {
			// the top bit fills whatever is shifted in, so an amount
			// past the width is as good as n - 1
			const std::string digits = k->getBitVectorValue(2);
			size_t by = 0;
			for (char d : digits)
				by = std::min(2 * by + (d == '1'), n);
			by = std::min(by, n - 1);
			if (!by) return a;
			tref u = ts::op(tau::bf_shr, { ts::order_code(a),
				ts::constant(make_bitvector_value(n, by), carrier) },
				carrier, exact);
			return ts::cast(ts::plus(u,
				ts::minus_power(n, n - 1 - by)), type);
		}
		// the complement of a negative number shifts in zeros
		tref x = bv_carrier_term<node>(a), s = ts::sign(x);
		tref u = ts::op(nt, { ts::sign_op(tau::bf_xor, x, s), count },
			carrier, exact);
		return ts::cast(ts::sign_op(tau::bf_xor, u, s), type);
	}
	case tau::bf_div: case tau::bf_mod: {
		tref x = bv_carrier_term<node>(a), y = bv_carrier_term<node>(b);
		tref sx = ts::sign(x), sy = ts::sign(y);
		tref q = ts::op(nt, { ts::with_sign(x, sx), ts::with_sign(y, sy) },
			carrier, exact);
		return ts::cast(ts::with_sign(q, nt == tau::bf_mod ? sx
			: ts::sign_op(tau::bf_xor, sx, sy)), type);
	}
	default: return symbol;
	}
}

} // namespace bv_lowering_detail

/** @internal @copydoc lower_int_symbol @endinternal */
template <NodeType node>
tref lower_int_symbol(tref symbol) {
	const auto& o = bv_lowering_detail::terms<node>::op_of(symbol);
	return bv_lowering_detail::reads_sign<node>(o)
		? bv_lowering_detail::int_symbol<node>(symbol, true) : symbol;
}

/** @internal @copydoc lowers_bv_reading @endinternal */
template <NodeType node>
bool lowers_bv_reading(tref x) {
	using tau = tree<node>;
	const auto& o = tau::get(x);
	return bv_lowering_detail::is_written_call<node>(o)
		|| bv_lowering_detail::reads_sign<node>(o)
		|| (o.is(tau::bf_cast) && o.value.data != cast_lowered)
		|| reads_float<node>(o);
}

/** @internal @copydoc lower_bv_readings @endinternal */
template <NodeType node>
result<tref> lower_bv_readings(tref fm, bool all) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using namespace bv_lowering_detail;
	result<tref> r;
	auto concerns = [&](tref x) {
		const auto& o = tau::get(x);
		return lowers_bv_reading<node>(x)
			|| !float_refusal<node>(o).empty();
	};
	if (!fm || !tau::get(fm).find_top(concerns)) return r.with_value(fm);
	bool partial = false;
	for (tref x : tau::get(fm).select_all(concerns)) {
		const auto& o = tau::get(x);
		partial |= is_partial_cast<node>(x);
		if (std::string why = float_refusal<node>(o); !why.empty())
			return r.with_error(code::type_error, why);
		if (o.is(tau::bf_max) && is_written_call<node>(o)) {
			const size_t type = ts::type_of(o.first());
			if (type && is_bv_type_family<node>(type)
				&& !is_read_apart<node>(type))
				return r.with_error(code::type_error, "abs is the "
					"magnitude of a signed value, and `"
					+ truncate_for_message(TAU_TO_STR(o.first()))
					+ "` is unsigned");
		}
	}
	if (partial) {
		TAU_TRY(fm, guard_partial_casts<node>(fm));
	}
	// A comparison that holds for every value, `x <= {127}` over int[8] or
	// `!feq(x, {nan})`, or for none, folds as it is built, and so can a part of
	// it. Its variables would be gone before anyone reads the formula: `solve
	// --max` would give x no value, a run no output, and `sat` would not refuse x as
	// free. An atom over bv folds later, in the normal form, and so does this one:
	// where a variable or a call of @p written is lost, it is built once more
	// without folding. (Two numbers are compared all the same.) The first time
	// it folds as the caller does, and in any case with @p folds: the formula of
	// a float comparison is long.
	auto with_its_names = [](const trefs& written, bool folds,
		const auto& build) -> tref
	{
		auto is_name = [](tref n) {
			return tau::get(n).is(tau::variable) || tau::get(n).is(tau::ref); };
		tref c = nullptr;
		{
			use_hooks_guard<node> hooks(folds || tau::use_hooks);
			c = build();
		}
		const trefs kept = tau::get(c).select_all(is_name);
		for (tref t : written) for (tref n : tau::get(t).select_all(is_name))
			if (std::ranges::none_of(kept, [n](tref k) {
				return tau::subtree_equals(k, n); }))
			{
				use_hooks_guard<node> hooks_off(false);
				return build();
			}
		return c;
	};
	auto compared = [&with_its_names](size_t nt, tref l, tref r) {
		return with_its_names({ l, r }, false, [&] {
			return lower_int_comparison<node>(nt, l, r); });
	};
	// The same for a term that is one number whatever its variables are, as
	// `{0} % w` is, or `min(w, {-128})` over int[8]: with `{0} % w = 0` read
	// as T, `solve --min` would give w no value.
	auto evaluated = [](tref x) -> tref {
		tref c = int_symbol<node>(x, true);
		if (!ts::value(c)) return c;
		for (tref k : ts::op_of(x).children())
			if (tau::get(k).is(tau::bf) && !ts::value(k))
				return int_symbol<node>(x, false);
		return c;
	};
	auto lower = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) && !(all && t.is(tau::wff))) return n;
		if (t.children_size() != 1) return n;
		const auto& o = t.first_tree();
		if (t.is(tau::bf)) {
			// A partial cast in a definition waits for an atom at the call.
			if (o.is(tau::bf_cast) && o.value.data == cast_partial)
				return n;
			if (reads_float<node>(o)) return lower_float_symbol<node>(n);
			if (reads_sign<node>(o)) return all ? evaluated(n) : n;
			if (is_written_call<node>(o)
				|| (o.is(tau::bf_cast) && o.value.data != cast_lowered)) {
				trefs ch = o.get_children();
				tref plain = tau::get_raw(o.value.replace_data(0),
					ch.data(), ch.size());
				return tau::get_raw(t.value, &plain, 1);
			}
		} else {
			auto side = [&](size_t i) {
				return tau::trim_right_sibling(o.child(i)); };
			if (reads_float<node>(o))
				return with_its_names(o.get_children(), true, [&] {
					return lower_float_atom<node>(o); });
			if (reads_sign<node>(o))
				return o.is(tau::bf_interval) ? tau::build_wff_and(
					compared(tau::bf_lteq, side(0), side(1)),
					compared(tau::bf_lteq, side(1), side(2)))
					: compared(o.value.nt, side(0), side(1));
		}
		return n;
	};
	return r.with_value(rewrite<node>(fm, [&](tref x, const auto& rebuild) {
		tref n = rebuild();
		tref y = lower(n ? n : x);
		return y == x ? nullptr : y;
	}));
}

/** @internal @copydoc bv_carrier_view @endinternal */
template <NodeType node>
tref bv_carrier_view(tref fm, subtree_map<node, tref>& written) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	auto signed_node = [](tref x) {
		const size_t type = tau::get(x).get_ba_type();
		return type && bv_lowering_detail::is_read_apart<node>(type)
			&& ts::width(type); };
	if (!fm || !tau::get(fm).find_top(signed_node)) return fm;
	// a term kept as a BDD is not walked here
	if (tau::get(fm).find_top(is<node, tau::BDD_ID>)) return fm;
	// a call that is not expanded keeps its arguments and its type: the
	// definition that may still come has them
	if (tau::get(fm).find_top(is<node, tau::ref>)) return fm;
	auto lowered = lower_bv_readings<node>(fm);
	if (!lowered.has_value()) return fm; // the caller's own reading reports
	auto unsigned_type = [](size_t type) {
		return bv_type_id<node>(ts::width(type)); };
	subtree_map<node, tref> views;
	std::set<tref> taken;
	const trefs vars = tau::get(lowered.value()).select_all(
		is<node, tau::variable>);
	for (tref v : vars)
		if (!signed_node(v)) taken.insert(tau::trim_right_sibling(v));
	for (tref v : vars) if (signed_node(v)) {
		const auto& t = tau::get(v);
		const trefs ch = t.get_children();
		tref u = tau::get_raw(t.value.ba_retype(
			unsigned_type(t.get_ba_type())), ch.data(), ch.size());
		if (taken.contains(u)) return fm;
		views.emplace(v, u);
		written.insert_or_assign(u, tau::trim_right_sibling(v));
	}
	use_hooks_guard<node> hooks_off(false);
	return bv_lowering_detail::rewrite<node>(lowered.value(),
		[&](tref x, const auto& rebuild) -> tref {
		if (auto it = views.find(x); it != views.end()) return it->second;
		const auto& t = tau::get(x);
		const bool retype = signed_node(x);
		const node value = retype ? t.value.ba_retype(
			unsigned_type(t.get_ba_type())) : t.value;
		tref n = rebuild(retype ? &value : nullptr);
		if (!n) return nullptr;
		// a cast that kept the bits is one to the operand's own type now;
		// that over a call stays, as no engine reads the call
		if (t.is(tau::bf) && ts::is_op(n, tau::bf_cast)) {
			tref o = tau::trim_right_sibling(ts::op_of(n).first());
			if (!is_float_call<node>(o) && ts::type_of(o) == ts::type_of(n)
				&& (retype || (t[0].has_child()
					&& signed_node(t[0].first())))) n = o;
		}
		return n;
	});
}

/** @internal @copydoc bv_written_view @endinternal */
template <NodeType node>
tref bv_written_view(tref fm, const subtree_map<node, tref>& written) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	if (!fm || written.empty()) return fm;
	// the elimination answers with its terms as trees, no longer as BDDs
	DBG(assert(!tau::get(fm).find_top(is<node, tau::BDD_ID>));)
	auto original = [&](tref v) {
		auto it = written.find(v);
		return it == written.end() ? nullptr : it->second;
	};
	// The type of a variable of @p written in the term @p t outside its
	// casts, 0 when there is none.
	auto written_type = [&](tref t) -> size_t {
		std::vector<tref> todo{ t };
		while (!todo.empty()) {
			const auto& x = tau::get(todo.back());
			todo.pop_back();
			if (x.is(tau::bf_cast)) continue;
			if (x.is(tau::variable)) {
				if (tref v = original(x.get())) return tau::get(v).get_ba_type();
				continue;
			}
			for (tref c : x.children()) todo.push_back(c);
		}
		return 0;
	};
	// The term of the type @p type, int[n] or float[e,p], with the bits of
	// @p t: the Boolean operators give the same bits there, the ring operators
	// those of int[n], and any other term is one under a cast. False when no
	// variable of the type is met on the way.
	// fex and fall join and meet the bits of the values of their body, and
	// have the type of the variable they bind: so the body is read in that
	// type together with its binder. With the binder alone changed,
	// `fex b1:int[8] (bv[8]) b1+(bv[8]) y` would be of two types, which no
	// reading of the result accepts, not even as `%1`.
	auto binder = [&](const tau& o) {
		return is_functional_quantifier<node>(o.get())
			? original(tau::trim_right_sibling(o.first())) : nullptr;
	};
	std::function<std::pair<tref, bool>(tref, size_t)> as_read =
		[&](tref t, size_t type) -> std::pair<tref, bool>
	{
		t = tau::trim_right_sibling(t);
		if (const auto v = ts::value(t))
			return { ts::constant(*v, type), false };
		const auto& o = ts::op_of(t);
		if (o.is(tau::variable))
			if (tref v = original(o.get()); v && tau::get(v).get_ba_type() == type)
				return { tau::get_typed(tau::bf, v, type), true };
		if (tref v = binder(o); v && tau::get(v).get_ba_type() == type) {
			const trefs ch{ v, as_read(o.second(), type).first };
			return { tau::get_typed(tau::bf, tau::get(
				o.value.ba_retype(type), ch), type), true };
		}
		switch (o.value.nt) {
		case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
			if (!is_int_type_family<node>(type)) break;
			[[fallthrough]];
		case tau::bf_and: case tau::bf_or: case tau::bf_xor: case tau::bf_neg: {
			if (o.value.ext) break;
			trefs ch;
			bool met = false;
			for (tref c : o.children()) {
				auto [i, m] = as_read(c, type);
				ch.push_back(i), met = met || m;
			}
			if (met) return { tau::get_typed(tau::bf, tau::get(
				o.value.ba_retype(type), ch), type), true };
			break;
		}
		default: break;
		}
		return { ts::cast(t, type), false };
	};
	return bv_lowering_detail::rewrite<node>(fm,
		[&](tref x, const auto& rebuild) -> tref {
		const auto& t = tau::get(x);
		// A binder names the variable itself, a term needs its bits.
		if (t.is(tau::variable)) return original(x);
		if (t.is(tau::bf) && t.child_is(tau::variable)) {
			tref v = original(t.first());
			return v ? ts::cast(tau::get_typed(tau::bf, v,
				tau::get(v).get_ba_type()), ts::type_of(x)) : nullptr;
		}
		if (t.is(tau::bf) && t.children_size() == 1)
			if (tref v = binder(t[0]))
				return ts::cast(bv_written_view<node>(as_read(x,
					tau::get(v).get_ba_type()).first, written), ts::type_of(x));
		if (t.is(tau::wff) && (t.child_is(tau::bf_eq)
			|| t.child_is(tau::bf_neq))
			&& is_bv_type_family<node>(ts::type_of(t[0].first()))
			&& ts::width(ts::type_of(t[0].first())))
		{
			size_t type = written_type(t[0].first());
			if (!type) type = written_type(t[0].second());
			if (type) {
				auto [l, ml] = as_read(t[0].first(), type);
				auto [r, mr] = as_read(t[0].second(), type);
				// (the terms under a cast are rebuilt already)
				if (ml || mr) return tau::get(tau::wff, tau::get(
					static_cast<typename node::type>(t[0].value.nt),
					bv_written_view<node>(l, written),
					bv_written_view<node>(r, written)));
			}
		}
		tref n = rebuild();
		// the operands of a call are of the types it takes again
		return n && is_float_call<node>(n) ? float_call_operands<node>(n) : n;
	});
}

namespace bv_lowering_detail {

/**
 * @brief Reads the terms the lowering builds back as the terms over `int[n]`
 * they came from.
 *
 * A normal form moves the parts of what the lowering builds: it merges the
 * numbers of a sum, takes a term to the other side of an equation, and orders
 * the operands of `^`. So a term over `bv[n]` is read as a sum modulo 2^n:
 * terms, each with a sign, and one number. Each term gives candidates, signed
 * operators whose lowering holds it. The lowering of a candidate is such a sum
 * too, and the candidate is taken only when that sum is a part of the one
 * read, which then goes on without it. What is printed says what the tree
 * says. The candidates are built with the hooks off, so they stay as written.
 */
template <NodeType node>
struct raiser {
	using tau = tree<node>;
	using ts = terms<node>;

	static tref raw(size_t nt, const trefs& ch, size_t type, bool exact) {
		use_hooks_guard<node> hooks_off(false);
		return ts::op(nt, ch, type, exact);
	}

	/// The operand @p i of the operator of the term @p t.
	static tref arg(tref t, size_t i) {
		return tau::trim_right_sibling(ts::op_of(t).child(i));
	}
	static bool binary(tref t, size_t nt) {
		return ts::is_op(t, nt) && ts::op_of(t).children_size() == 2;
	}
	/// Whether the values of the type @p type are read as the digits they are.
	static bool is_unsigned(size_t type) {
		return ts::width(type) && !is_read_apart<node>(type);
	}
	// An expression used as a count is typed as the operand of a cast.
	// Print that boundary at the unsigned working width: the variables
	// inside keep their types and a wide count is capped just once.
	static tref shift_count(tref k, size_t type) {
		if (ts::is_op(k, tau::variable) || ts::is_op(k, tau::bf_cast)
			|| ts::value(k)) return k;
		return raw(tau::bf_cast, { k }, bv_type_id<node>(ts::width(type)),
			false);
	}
	static bool is_ring(tref t) {
		return binary(t, tau::bf_add) || binary(t, tau::bf_sub); }
	/// Whether @p t is a sum or a difference over `bv[n]`.
	static bool is_sum(tref t) {
		return is_ring(t) && is_unsigned(ts::type_of(t)); }
	/// The operand of the unsigned term @p t that is a cast of the bits of a
	/// term of type `int[n]`, or nullptr.
	static tref signed_bits(tref t) {
		if (!ts::is_op(t, tau::bf_cast) || !is_unsigned(ts::type_of(t)))
			return nullptr;
		tref a = arg(t, 0);
		const size_t from = ts::type_of(a);
		return is_int_type_family<node>(from)
			&& ts::width(from) == ts::width(ts::type_of(t)) ? a : nullptr;
	}
	/// The bits of the term @p a of type `int[n]`.
	static tref bits_of(tref a) {
		const size_t n = ts::width(ts::type_of(a));
		if (const auto v = ts::value(a))
			return ts::constant(*v, bv_type_id<node>(n));
		if (ts::is_op(a, tau::bf_cast)
			&& ts::type_of(arg(a, 0)) == bv_type_id<node>(n))
				return arg(a, 0);
		return raw(tau::bf_cast, { a }, bv_type_id<node>(n), false);
	}
	/// Look through the cast of a signed sum only for comparison.
	static tref sum_root(tref t, bool deep = true) {
		if (is_sum(t)) return t;
		tref a = deep ? signed_bits(t) : nullptr;
		return a && is_ring(a) ? a : nullptr;
	}
	static bool is_xor(tref t) {
		return binary(t, tau::bf_xor) && is_unsigned(ts::type_of(t));
	}
	/// Whether an operator is computed under the width rule: the marks of a
	/// tree say so, and the text is read in the mode in force.
	static bool is_exact(tref t) {
		return arith_overflow_off || ts::op_of(t).value.ext != 0;
	}

	static trefs xor_terms(tref t) {
		trefs out, todo{ t };
		while (!todo.empty()) {
			tref x = todo.back();
			todo.pop_back();
			if (is_xor(x)) todo.push_back(arg(x, 1)), todo.push_back(arg(x, 0));
			else out.push_back(x);
		}
		return out;
	}

	/// A sum modulo 2^n: the terms, by their plain form, with how often each
	/// is added, or taken away when that is negative, and a number.
	struct sum {
		struct part { tref key, as; long count; };
		std::vector<part> parts;
		subtree_map<node, size_t> index;
		bv number;

		explicit sum(size_t n) : number(make_bitvector_bottom_elem(n)) {}
		void add(tref key, tref as, long count) {
			auto [it, fresh] = index.emplace(key, parts.size());
			if (fresh) parts.push_back({ key, as, count });
			else parts[it->second].count += count;
		}
		long count(tref key) const {
			auto it = index.find(key);
			return it == index.end() ? 0 : parts[it->second].count;
		}
		void add_number(const bv& v, bool away) {
			number = ts::sum(number, away ? ts::negative(v) : v); }
		bool is_number() const {
			return std::ranges::all_of(parts, [](const part& p) {
				return p.count == 0; });
		}
	};

	/// Gives @p emit each term of the sum @p t with whether it is taken away.
	/// A sum over `int[n]` in it is a term of its own, but for a comparison
	/// (@p deep).
	template <typename Emit>
	static void each_term(tref t, bool away, bool deep, Emit emit) {
		std::vector<std::pair<tref, bool>> todo{ { t, away } };
		while (!todo.empty()) {
			const auto [x, minus] = todo.back();
			todo.pop_back();
			tref a = sum_root(x, deep);
			if (!a) { emit(x, minus); continue; }
			tref l = arg(a, 0), r = arg(a, 1);
			if (a != x) l = bits_of(l), r = bits_of(r);
			todo.emplace_back(r, minus != ts::is_op(a, tau::bf_sub));
			todo.emplace_back(l, minus);
		}
	}
	static void add_to(sum& s, tref t, bool away, bool deep = false) {
		each_term(t, away, deep, [&](tref x, bool minus) {
			if (const auto v = ts::value(x)) s.add_number(*v, minus);
			else s.add(plain(x), x, minus ? -1 : 1);
		});
	}
	static sum sum_of(tref t, bool deep = false) {
		sum s(ts::width(ts::type_of(t)));
		add_to(s, t, false, deep);
		return s;
	}

	/// @p t in a form that two terms have which differ in the marks of the
	/// width rule, in the order and the grouping of a sum, of `^`, min and
	/// max, and in where the numbers of a sum stand. It is compared, never
	/// printed. With a stack of its own: a term is as deep as the input.
	static tref plain(tref t) {
		trefs todo{ t };
		while (!todo.empty()) {
			tref x = todo.back();
			if (plains.contains(x)) { todo.pop_back(); continue; }
			const size_t before = todo.size();
			auto need = [&](tref c) {
				if (!plains.contains(c)) todo.push_back(c); };
			if (sum_root(x)) each_term(x, false, true, [&](tref c, bool) {
				if (!ts::value(c)) need(c);
			});
			else if (is_xor(x)) for (tref c : xor_terms(x)) need(c);
			else for (tref c : tau::get(x).children()) need(c);
			if (todo.size() != before) continue;
			todo.pop_back();
			plains.insert_or_assign(x, ordered(x));
		}
		return tau::trim_right_sibling(plains.at(t));
	}
	/// What plain gave, for one use of raise_bv_readings.
	static inline subtree_map<node, tref> plains;

	/// The plain form of @p x, whose parts have theirs.
	static tref ordered(tref x) {
		const auto& t = tau::get(x);
		if (sum_root(x)) {
			const size_t type = ts::type_of(x);
			const sum s = sum_of(x, true);
			tref out = nullptr;
			if (s.is_number() || !ts::is_zero(s.number))
				out = ts::constant(s.number, type);
			for (const auto& [key, i] : s.index) {
				const long n = s.parts[i].count;
				for (long k = 0; k < std::abs(n); ++k) {
					if (!out && n > 0) { out = key; continue; }
					if (!out) out = ts::constant(
						make_bitvector_bottom_elem(ts::width(type)), type);
					out = raw(n > 0 ? tau::bf_add : tau::bf_sub,
						{ out, key }, type, false);
				}
			}
			return out;
		}
		const bool is_x = is_xor(x);
		trefs ch = is_x ? xor_terms(x) : t.get_children();
		for (tref& c : ch) c = tau::trim_right_sibling(plains.at(c));
		if (is_x || t.is(tau::bf_min) || t.is(tau::bf_max))
			std::ranges::stable_sort(ch, [](tref a, tref b) {
				return tau::subtree_less(a, b); });
		if (is_x) {
			tref out = ch[0];
			for (size_t i = 1; i < ch.size(); ++i)
				out = raw(tau::bf_xor, { out, ch[i] }, ts::type_of(x), false);
			return out;
		}
		if (ch.empty() && t.value.ext == 0) return tau::trim_right_sibling(x);
		const node v(t.value.nt, t.value.data, t.value.term, t.value.ba_type,
			0);
		return tau::get_raw(v, ch.data(), ch.size());
	}

	/// The signed terms a sum is read as.
	struct reading {
		trefs sides[2]; // added, subtracted
		bool computed = false; // an operator beyond a cast
	};

	/// Takes the bits of the signed term @p c, added or taken away as the
	/// term @p key is in @p rest, out of @p rest, when all of them are in it.
	static tref take(sum& rest, tref key, tref c) {
		// Its operands can themselves be raised operators or extensions.
		auto l = lower_bv_readings<node>(c);
		tref lowered = l.has_value() && l.value() ? l.value() : c;
		// The sum needs the bits, without the bias used for comparisons.
		const sum of = sum_of(bv_carrier_term<node>(lowered));
		const long sign = rest.count(key) > 0 ? 1 : -1;
		if (of.count(key) != 1) return nullptr;
		for (const auto& p : of.parts) {
			const long have = rest.count(p.key) * sign;
			if (p.count > 0 ? have < p.count : have > p.count) return nullptr;
		}
		for (const auto& p : of.parts)
			if (p.count) rest.parts[rest.index.at(p.key)].count -= sign * p.count;
		rest.add_number(of.number, sign > 0);
		return c;
	}

	/// The dividend @p a of a quotient of the type @p t under the width rule,
	/// which gives a quotient one bit more than its dividend: a constant that
	/// fits is written at one bit less, or the text would read back wider.
	static tref dividend(tref a, size_t t) {
		const auto v = ts::value(a);
		const size_t n = ts::width(t);
		if (!v || n < 3) return a;
		const std::string bits = v->getBitVectorValue(2);
		if (bits.size() != n || bits[0] != bits[1]) return a;
		return raw(tau::bf_cast, { ts::constant(make_bitvector_value(n - 1,
			bits.substr(1), 2), int_type_id<node>(n - 1)) }, t, true);
	}

	/// Whether @p t is all ones or 0 by the top bit of a term.
	static bool is_sign(tref t) {
		const sum s = sum_of(t);
		return s.parts.size() == 1 && s.parts[0].count == -1
			&& ts::is_zero(s.number)
			&& binary(s.parts[0].as, tau::bf_shr)
			&& ts::value(arg(s.parts[0].as, 1));
	}
	/// The first operand that is no sign, or the first if all are signs.
	static tref unsigned_first(tref t) {
		const trefs ch = xor_terms(t);
		for (tref x : ch) if (ts::value(x) || !is_sign(x)) return x;
		return ch.front();
	}
	/// The signed terms whose absolute value @p u can be.
	static trefs of_magnitude(tref u, size_t t) {
		trefs out;
		if (const auto v = ts::value(u)) {
			out.push_back(ts::constant(*v, t));
			out.push_back(ts::constant(ts::negative(*v), t));
			return out;
		}
		const sum s = sum_of(u);
		for (const auto& p : s.parts) if (is_xor(p.as))
			if (tref a = bits(unsigned_first(p.as), true))
				out.push_back(a);
		return out;
	}

	/// Takes the signed operator of type @p t whose lowering holds the term
	/// @p x of @p rest, with the plain form @p key; nullptr when there is
	/// none. A candidate counts only if all of its lowering is in @p rest.
	static tref operator_of(sum& rest, tref key, tref x, size_t t) {
		const bool masked = is_xor(x);
		for (tref q : masked ? xor_terms(x) : trefs{ x }) {
			if (ts::value(q)) continue;
			const size_t nt = ts::op_of(q).value.nt;
			if (!binary(q, nt)) continue;
			const bool exact = is_exact(q);
			auto candidate = [&](tref a, tref b) {
				return take(rest, key, raw(nt, { a, b }, t, exact)); };
			if (nt == tau::bf_div || nt == tau::bf_mod) {
				const trefs bs = of_magnitude(arg(q, 1), t);
				for (tref a : of_magnitude(arg(q, 0), t)) for (tref b : bs)
					if (tref c = candidate(a, b))
						return nt == tau::bf_div && exact
							? raw(nt, { dividend(a, t), b }, t, exact) : c;
			} else if (nt == tau::bf_shr) {
				tref k = arg(q, 1);
				if (!masked) {
					if (const auto v = ts::value(k))
						if (tref a = coded(arg(q, 0)))
							return candidate(a, ts::constant(*v, t));
				} else if (is_xor(arg(q, 0))) {
					// by an unsigned amount, printed as the value it is
					tref a = bits(unsigned_first(arg(q, 0)), true);
					if (a && candidate(a, raw(tau::bf_cast, { k }, t, false)))
						return raw(nt, { a, shift_count(k, t) }, t, exact);
				}
			} else if (!masked && (nt == tau::bf_min || nt == tau::bf_max)) {
				if (tref a = coded(arg(q, 0)))
					if (tref b = coded(arg(q, 1))) return candidate(a, b);
			}
		}
		return nullptr;
	}

	/// The terms of @p rest read as terms of type @p t, and taken out of it.
	static reading take_all(sum& rest, size_t t) {
		reading out;
		// Consume operators before their parts. A successful take only
		// subtracts existing parts, so the vector cannot grow.
		for (int round = 0; round < 3; ++round) for (auto& p : rest.parts) {
			if (!p.count) continue;
			tref x = p.as;
			const bool cast = ts::is_op(x, tau::bf_cast);
			if (round != (cast ? 2 : is_xor(x) ? 0 : 1)) continue;
			while (p.count) {
				const bool away = p.count < 0;
				tref c = nullptr;
				if (!cast) c = operator_of(rest, p.key, x, t);
				else {
					tref s = arg(x, 0);
					const size_t from = ts::type_of(s);
					if (from == t) {
						c = s;
						p.count += away ? 1 : -1;
					} else if (is_unsigned(from) && ts::width(from) < ts::width(t))
						if (tref a = coded(s))
							c = take(rest, p.key, raw(tau::bf_cast, { a }, t,
								is_exact(x)));
				}
				if (!c) break;
				out.sides[away].push_back(c);
				out.computed |= !cast;
			}
		}
		return out;
	}

	/// `neg(a)` of type @p type. Under the width rule neg gives one bit more
	/// than its operand: the cast that the rule gives the operand is left to
	/// it, and past that the result is cut.
	static tref opposite(tref a, size_t type, bool exact) {
		size_t own = type;
		// a cast of the bits of a signed term is that term
		if (ts::is_op(a, tau::bf_cast) && is_unsigned(ts::type_of(arg(a, 0)))
			&& ts::width(ts::type_of(arg(a, 0))) == ts::width(type))
				if (tref b = bits(arg(a, 0))) a = b;
		if (exact) {
			// (the cast may have lost its mark on the way: it keeps the
			// value either way)
			if (ts::is_op(a, tau::bf_cast) && is_int_type_family<node>(
					ts::type_of(ts::op_of(a).first()))
				&& ts::width(ts::type_of(ts::op_of(a).first())) + 1
					== ts::width(type)) a = arg(a, 0);
			else own = int_type_id<node>(std::min<size_t>(
				ts::width(type) + 1, 0xffff));
		}
		tref call = build_bf_ref<node>(build_ref<node>("neg", { a }), own);
		return own == type ? call : ts::cast(call, type);
	}

	/// The size of @p v read as a signed number, comparable at one width.
	static std::string magnitude(const bv& v) {
		std::string s = v.getBitVectorValue(2);
		return s.front() == '1' ? ts::negative(v).getBitVectorValue(2) : s;
	}

	/// The sum of the positive terms less the negative ones, plus k.
	static tref add_up(const trefs& positive, const bv& k, size_t t,
		const trefs& negative = {})
	{
		const bool exact = arith_overflow_off;
		tref out = nullptr;
		for (tref x : positive)
			out = out ? raw(tau::bf_add, { out, x }, t, exact) : x;
		for (tref x : negative) {
			// (an operator, not the call: a candidate is lowered)
			if (!out) out = tau::get_typed(tau::bf,
				tau::get_typed(tau::bf_f, t), t);
			out = raw(tau::bf_sub, { out, x }, t, exact);
		}
		if (!out) return ts::constant(k, t);
		if (ts::is_zero(k)) return out;
		// -2^(n-1) is its own opposite
		const bv opposite_k = ts::negative(k);
		const bool minus = k.getBitVectorValue(2).front() == '1'
			&& opposite_k != k;
		return raw(minus ? tau::bf_sub : tau::bf_add,
			{ out, ts::constant(minus ? opposite_k : k, t) }, t, exact);
	}

	/// The term of type `int[n]` with the bits of the unsigned term @p u, or
	/// of @p u plus 2^(n-1) when @p code. An operand (@p inner) is always
	/// read, what is no signed term under a cast. Any other term is read
	/// when it holds a signed operator, or when its number is one the
	/// lowering adds: nullptr when it is as well as it is written.
	static tref read(tref u, bool code, bool inner) {
		const size_t type = ts::type_of(u), n = ts::width(type);
		if (!is_unsigned(type)) return nullptr;
		if (tref a = code ? nullptr : signed_bits(u)) return a;
		auto& known = readings[code ? 2 : inner ? 1 : 0];
		if (auto it = known.find(u); it != known.end()) return it->second;
		const size_t t = int_type_id<node>(n);
		sum rest = sum_of(u);
		const std::string given = inner ? std::string{} : magnitude(rest.number);
		if (code) rest.add_number(ts::power(n, n - 1), false);
		tref out = nullptr;
		if (rest.is_number()) out = ts::constant(rest.number, t);
		else {
			reading r = take_all(rest, t);
			const bool all = rest.is_number();
			if (inner && !all && r.sides[0].empty() && r.sides[1].empty())
				out = raw(tau::bf_cast, { u }, t, false);
			else if (inner || (all && (r.computed
				|| magnitude(rest.number) < given))) {
				if (!all) for (const auto& p : rest.parts)
					for (long k = 0; k < std::abs(p.count); ++k)
						r.sides[p.count < 0].push_back(
							raw(tau::bf_cast, { p.as }, t, false));
				out = add_up(r.sides[0], rest.number, t, r.sides[1]);
			}
		}
		known.insert_or_assign(u, out);
		return out;
	}
	/// What read gave, for one use of raise_bv_readings: the bits, those of
	/// an operand, the codes.
	static inline subtree_map<node, tref> readings[3];

	static tref bits(tref u, bool inner = false) {
		return read(u, false, inner); }
	/// The term of type `int[n]` whose order_code is @p u.
	static tref coded(tref u) { return read(u, true, false); }

	/// Orders keep their two sides. An equation can move a summand from
	/// one side to the other when that recovers a signed operator.
	static std::pair<tref, tref> comparison(tref l, tref r, bool equality) {
		if (!equality) {
			if (is_int_type_family<node>(ts::type_of(l))
				|| (ts::value(l) && ts::value(r))) return {};
			return { coded(l), coded(r) };
		}
		const size_t type = ts::type_of(l);
		if (!is_unsigned(type) || ts::type_of(r) != type)
			return {};
		const size_t t = int_type_id<node>(ts::width(type));
		sum rest = sum_of(l);
		add_to(rest, r, true);
		if (rest.is_number()) return {};
		const reading found = take_all(rest, t);
		if (!found.computed || !rest.is_number()) return {};
		const bool swap = found.sides[0].empty();
		return { add_up(found.sides[swap],
				make_bitvector_bottom_elem(ts::width(type)), t),
			add_up(found.sides[!swap], swap ? rest.number
				: ts::negative(rest.number), t) };
	}

	/// @p fm with no arithmetic marked as that of the width rule: a text of
	/// `overflow on`.
	static tref unmarked(tref fm) {
		return rewrite<node>(fm, [](tref x, const auto& rebuild) {
			const auto& v = tau::get(x).value;
			if (v.ext) switch (v.nt) {
			case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
			case tau::bf_min: case tau::bf_max: case tau::bf_div:
			case tau::bf_mod: case tau::bf_shl: case tau::bf_shr:
			case tau::bf_cast: {
				const node plain(v.nt, v.data, v.term, v.ba_type);
				return rebuild(&plain);
			}
			default: break;
			}
			return rebuild();
		});
	}

	static void forget() {
		plains.clear();
		for (auto& r : readings) r.clear();
	}
};

} // namespace bv_lowering_detail

/** @internal @copydoc raise_bv_readings @endinternal */
template <NodeType node>
tref raise_bv_readings(tref fm) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using raiser = bv_lowering_detail::raiser<node>;
	// `0 - x` over int[n], which neg(x) is read as
	auto is_opposite = [](const tau& o) {
		return o.is(tau::bf_sub) && o.children_size() == 2
			&& ts::is_op(o.first(), tau::bf_f)
			&& is_int_type_family<node>(ts::type_of(o.second()));
	};
	// The count of a shift is unsigned. One of the type `int[n]` that is no
	// number stands for its bits: the cast that was written over it, as in
	// `x << (bv[n]) y`, folded with the one to the type of the shift.
	auto has_signed_count = [](const tau& o) {
		return (o.is(tau::bf_shl) || o.is(tau::bf_shr))
			&& o.children_size() == 2
			&& is_int_type_family<node>(ts::type_of(o.second()))
			&& !ts::value(o.second());
	};
	// a cast between bv[n] and int[n] is in every tree the lowering changed
	auto is_reading_cast = [&](tref x) {
		const auto& o = tau::get(x);
		if (is_opposite(o) || has_signed_count(o)) return true;
		if (!o.is(tau::bf_cast) || !o.has_child()) return false;
		const size_t to = o.get_ba_type(), from = ts::type_of(o.first());
		return ts::width(to) && ts::width(from)
			&& (is_int_type_family<node>(to) != is_int_type_family<node>(from)
				|| is_float_type_family<node>(to)
				|| is_float_type_family<node>(from));
	};
	// the operators on the sign of a floating-point value have no cast
	auto is_float = [](tref x) {
		const size_t type = tau::get(x).get_ba_type();
		return type && is_float_type_family<node>(type); };
	const bool any_float = fm && tau::get(fm).find_top(is_float);
	if (!fm || (!any_float && !tau::get(fm).find_top(is_reading_cast)))
		return fm;
	use_hooks_guard<node> hooks_off(false);
	raiser::forget();
	// From the root down: a shape is read whole, and the operands it gives
	// are read in turn.
	auto f = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (any_float) if (tref y = raise_float_reading<node>(x)) return y;
		if ((!t.is(tau::bf) && !t.is(tau::wff)) || t.children_size() != 1)
			return x;
		const auto& o = t.first_tree();
		auto binary = [&](tref l, tref r) {
			if (!l || !r) return x;
			const tref sides[]{ l, r };
			tref op = tau::get_raw(o.value, sides, 2);
			return tau::get_raw(t.value, &op, 1);
		};
		if (t.is(tau::wff)) {
			const bool eq = o.is(tau::bf_eq) || o.is(tau::bf_neq);
			if (!eq && !ts::order_of(o.value.nt)) return x;
			const auto [l, r] = raiser::comparison(
				raiser::arg(x, 0), raiser::arg(x, 1), eq);
			return binary(l, r);
		}
		const size_t type = ts::type_of(x);
		// Term typing gives an unsigned count the working type of the
		// shift. In the text the count must keep its own reading.
		if (has_signed_count(o) && ts::type_of(o.second()) == type) {
			tref k = raiser::arg(x, 1);
			tref of = ts::is_op(k, tau::bf_cast) ? raiser::arg(k, 0) : nullptr;
			return binary(raiser::arg(x, 0),
				of && raiser::is_unsigned(ts::type_of(of))
					? raiser::shift_count(of, type)
					: ts::cast(k, bv_type_id<node>(ts::width(type))));
		}
		// the bits of an unsigned term read as a signed one
		if (o.is(tau::bf_cast) && is_int_type_family<node>(type)) {
			tref u = raiser::arg(x, 0);
			if (ts::type_of(u) != bv_type_id<node>(ts::width(type))) return x;
			if (tref a = raiser::bits(u)) x = a;
		}
		const auto& read = ts::op_of(x);
		if (is_opposite(read))
			return raiser::opposite(raiser::arg(x, 1), type, read.value.ext);
		// A signed value extended to a wider unsigned type.
		if (raiser::is_sum(x))
			if (tref a = raiser::bits(tau::trim_right_sibling(x));
				a && ts::is_op(a, tau::bf_cast)) {
				const auto& c = ts::op_of(a);
				const size_t src = ts::type_of(c.first());
				if (is_int_type_family<node>(src)
					&& ts::width(src) < ts::width(type))
					return ts::cast(raiser::arg(a, 0), type, c.value.ext);
			}
		return x;
	};
	tref raised = pre_order<node>(fm).apply_unique(f);
	raiser::forget();
	// The lowering marks its own arithmetic as computed at its own width,
	// which a text of `overflow on` says without any mark.
	return arith_overflow_off ? raised : raiser::unmarked(raised);
}

} // namespace idni::tau_lang

#include "boolean_algebras/bv/heuristics/float_lowering.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__
