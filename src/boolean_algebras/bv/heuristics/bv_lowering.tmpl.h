// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "bv_lowering.h"               // Only for IDE resolution, not really needed.
#include "float_lowering.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace idni::tau_lang {

namespace bv_lowering_detail {

/// Whether the values of the type @p type, over n bits, are not read as the
/// unsigned numbers of `bv[n]`.
template <NodeType node>
bool is_read_apart(size_t type) {
	return is_int_type_family<node>(type) || is_float_type_family<node>(type);
}

/// The builders of the lowering and of its inverse, over terms (`bf` nodes).
template <NodeType node>
struct terms {
	using tau = tree<node>;

	/// The type of the term @p t.
	static size_t type_of(tref t) {
		const auto& b = tau::get(t);
		if (const size_t ty = b.get_ba_type(); ty) return ty;
		return b.has_child() ? b.first_tree().get_ba_type() : 0;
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
	static tref op(size_t nt, const trefs& ch, size_t type, bool exact) {
		const node v = node::ba_typed(
			static_cast<typename node::type>(nt), type);
		return tau::get_typed(tau::bf, tau::get(
			node(v.nt, v.data, v.term, v.ba_type, exact ? 1 : 0), ch),
			type);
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

	/// @p a - @p b.
	static tref minus(tref a, tref b) {
		const size_t type = type_of(a);
		const auto x = value(a), y = value(b);
		if (x && y) return constant(normalize_bv(
			make_bitvector_sub(*x, *y)), type);
		if (y && is_zero(*y)) return a;
		return op(tau::bf_sub, { a, b }, type, true);
	}

	/// The bits of @p a and @p b that differ.
	static tref differ(tref a, tref b) {
		const size_t type = type_of(a);
		const auto x = value(a), y = value(b);
		if (x && y) return constant(normalize_bv(
			make_bitvector_xor(*x, *y)), type);
		if (y && is_zero(*y)) return a;
		if (x && is_zero(*x)) return b;
		return op(tau::bf_xor, { a, b }, type, false);
	}

	/// All ones where the unsigned term @p a reads as a negative number,
	/// 0 elsewhere.
	static tref sign(tref a) {
		const size_t type = type_of(a), n = width(type);
		if (const auto v = value(a)) {
			const bool neg = v->getBitVectorValue(2).size() == n
				&& v->getBitVectorValue(2).front() == '1';
			return constant(neg ? make_bitvector_top_elem(n)
				: make_bitvector_bottom_elem(n), type);
		}
		tref top = n == 1 ? a : op(tau::bf_shr, { a,
			constant(make_bitvector_value(n, n - 1), type) }, type, true);
		return minus(constant(make_bitvector_bottom_elem(n), type), top);
	}

	/// @p a negated where @p s is all ones, as it is where @p s is 0.
	static tref with_sign(tref a, tref s) { return minus(differ(a, s), s); }

	/// The unsigned term whose order is the signed order of the term @p t
	/// of type `int[n]`: its bits plus 2^(n - 1).
	static tref order_code(tref t) {
		const size_t n = width(type_of(t));
		return plus(bv_carrier_term<node>(t), power(n, n - 1));
	}
};

/// Whether the operands of the operator node @p o, the child of a `bf` or of
/// a `wff`, are of a type `int[n]`. An operand that inference has not typed
/// yet has no width: the operator is read once it has one.
template <NodeType node>
bool over_int(const tree<node>& o) {
	using ts = terms<node>;
	if (!o.has_child() || !o.first_tree().is(tree<node>::bf)) return false;
	const size_t type = ts::type_of(o.first());
	if (!type || !is_int_type_family<node>(type)) return false;
	for (tref c : o.children())
		if (tree<node>::get(c).is(tree<node>::bf)
			&& !ts::width(ts::type_of(c))) return false;
	return true;
}

/// Whether the meaning of the operator node @p o over `int[n]` operands
/// depends on the reading.
template <NodeType node>
bool reads_sign(const tree<node>& o) {
	using tau = tree<node>;
	switch (o.value.nt) {
	case tau::bf_lt: case tau::bf_nlt: case tau::bf_lteq:
	case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
	case tau::bf_gteq: case tau::bf_ngteq: case tau::bf_interval:
	case tau::bf_min: case tau::bf_max: case tau::bf_div:
	case tau::bf_mod: case tau::bf_shr:
		return over_int<node>(o);
	case tau::bf_cast:
		return over_int<node>(o) && terms<node>::width(o.get_ba_type())
			> terms<node>::width(terms<node>::type_of(o.first()));
	default: return false;
	}
}

/// Whether @p o is `0 - x` as `neg(x)` is read, or `max(x, 0 - x)` as
/// `abs(x)` is: marked by the data of the node, until the tree is typed.
template <NodeType node>
bool is_written_call(const tree<node>& o) {
	using tau = tree<node>;
	return (o.is(tau::bf_sub) || o.is(tau::bf_max)) && o.value.data != 0;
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
	use_hooks_guard<node> hooks_on(true);
	tref a = ts::order_code(l), b = ts::order_code(r);
	// two numbers: their codes, of one width, compare as their digits do
	if (const auto x = ts::value(a), y = ts::value(b); x && y) {
		const std::string s = x->getBitVectorValue(2),
			t = y->getBitVectorValue(2);
		bool holds = false;
		switch (nt) {
		case tau::bf_lt: case tau::bf_ngteq: holds = s < t; break;
		case tau::bf_nlt: case tau::bf_gteq: holds = s >= t; break;
		case tau::bf_gt: case tau::bf_nlteq: holds = s > t; break;
		default: DBG(assert(nt == tau::bf_lteq || nt == tau::bf_ngt);)
			holds = s <= t;
		}
		if (s.size() == t.size()) return holds ? tau::_T() : tau::_F();
	}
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

/// lower_int_symbol, folded as it is built when @p fold, or left as it is.
template <NodeType node>
tref int_symbol(tref symbol, bool fold) {
	using tau = tree<node>;
	using ts = terms<node>;
	const auto& o = ts::op_of(symbol);
	if (!reads_sign<node>(o)) return symbol;
	use_hooks_guard<node> hooks(fold);
	// the operands without their siblings
	tref a = tau::trim_right_sibling(o.first());
	const size_t type = ts::type_of(a), n = ts::width(type);
	const size_t carrier = bv_type_id<node>(n);
	const bool exact = o.value.ext != 0;
	const bv m = ts::power(n, n - 1);
	const size_t nt = o.value.nt;
	if (nt == tau::bf_cast)
		return lower_int_extension<node>(a, o.get_ba_type(), exact);
	tref b = tau::trim_right_sibling(o.second());
	switch (nt) {
	case tau::bf_min: case tau::bf_max:
		return ts::cast(ts::plus(ts::op(nt, { ts::order_code(a),
			ts::order_code(b) }, carrier, exact), m), type);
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
		return ts::cast(ts::differ(ts::op(tau::bf_shr,
			{ ts::differ(x, s), count }, carrier, exact), s), type);
	}
	case tau::bf_div: case tau::bf_mod: {
		tref x = bv_carrier_term<node>(a), y = bv_carrier_term<node>(b);
		tref sx = ts::sign(x), sy = ts::sign(y);
		tref q = ts::op(nt, { ts::with_sign(x, sx), ts::with_sign(y, sy) },
			carrier, exact);
		return ts::cast(ts::with_sign(q, nt == tau::bf_mod ? sx
			: ts::differ(sx, sy)), type);
	}
	default: return symbol;
	}
}

} // namespace bv_lowering_detail

/** @internal @copydoc lower_int_symbol @endinternal */
template <NodeType node>
tref lower_int_symbol(tref symbol) {
	return bv_lowering_detail::int_symbol<node>(symbol, true);
}

/** @internal @copydoc lower_bv_readings @endinternal */
template <NodeType node>
result<tref> lower_bv_readings(tref fm) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	using namespace bv_lowering_detail;
	result<tref> r;
	auto is_shift = [](const tau& o) {
		return o.is(tau::bf_shl) || o.is(tau::bf_shr); };
	auto is_marked = [](const tau& o) {
		return o.is(tau::bf_cast) && o.value.data != cast_lowered; };
	auto concerns = [&](tref x) {
		const auto& o = tau::get(x);
		return is_written_call<node>(o) || reads_sign<node>(o)
			|| is_marked(o) || reads_float<node>(o)
			|| !float_refusal<node>(o).empty()
			|| (is_shift(o) && o.children_size() == 2
				&& is_int_type_family<node>(ts::type_of(o.second())));
	};
	if (!fm || !tau::get(fm).find_top(concerns)) return r.with_value(fm);
	for (tref x : tau::get(fm).select_all(concerns)) {
		const auto& o = tau::get(x);
		if (std::string why = float_refusal<node>(o); !why.empty())
			return r.with_error(code::type_error, why);
		// A negative amount has no meaning, so an amount is a written
		// number or an unsigned value; beside an `int[n]` it is cast to that
		// type, which keeps its bits.
		if (is_shift(o)) {
			tref k = o.second();
			if (!is_int_type_family<node>(ts::type_of(k)) || ts::value(k)
				|| (ts::is_op(k, tau::bf_cast) && !is_int_type_family<node>(
					ts::type_of(ts::op_of(k).first())))) continue;
			return r.with_error(code::type_error, "a shift count is a "
				"written number or an unsigned value, and `"
				+ truncate_for_message(TAU_TO_STR(k)) + "` is signed: "
				"cast it, as in `x >> (bv[n]) k`");
		}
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
	subtree_map<node, tref> changes;
	auto rebuild = [&changes](tref x) {
		trefs ch;
		bool changed = false;
		for (tref c : tau::get(x).children()) {
			auto it = changes.find(c);
			changed = changed || it != changes.end();
			ch.push_back(it != changes.end() ? it->second : c);
		}
		return changed ? tau::get_raw(tau::get(x).value, ch.data(),
			ch.size()) : x;
	};
	// A comparison that holds for every value, `x <= {127}` over int[8], or
	// for none, folds to T or F as it is built. Its variables would be gone
	// before anyone reads the formula: `solve --max` would give x no value
	// and `sat` would not refuse it as free. An atom over bv folds later, in the
	// normal form, and so does this one: it is built once more as it is.
	auto compared = [](size_t nt, tref l, tref r) -> tref {
		tref c = lower_int_comparison<node>(nt, l, r);
		if (!tau::get(c).equals_T() && !tau::get(c).equals_F()) return c;
		const trefs codes = [&] {
			use_hooks_guard<node> hooks_on(true);
			return trefs{ ts::order_code(l), ts::order_code(r) }; }();
		if (ts::value(codes[0]) && ts::value(codes[1])) return c;
		use_hooks_guard<node> hooks_off(false);
		return tau::get(tau::wff, tau::get(
			static_cast<typename node::type>(nt), codes[0], codes[1]));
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
	auto f = [&](tref x) {
		tref n = rebuild(x);
		const auto& t = tau::get(n);
		if (t.is(tau::bf) && t.children_size() == 1) {
			const auto& o = t.first_tree();
			if (reads_float<node>(o)) n = lower_float_symbol<node>(n);
			else if (reads_sign<node>(o)) n = evaluated(n);
			else if (is_written_call<node>(o) || is_marked(o)) {
				trefs ch = o.get_children();
				tref plain = tau::get_raw(o.value.replace_data(0),
					ch.data(), ch.size());
				n = tau::get_raw(t.value, &plain, 1);
			}
		} else if (t.is(tau::wff) && t.children_size() == 1
			&& reads_float<node>(t.first_tree()))
				n = lower_float_atom<node>(t.first_tree());
		else if (t.is(tau::wff) && t.children_size() == 1
			&& reads_sign<node>(t.first_tree()))
		{
			const auto& o = t.first_tree();
			auto side = [&](size_t i) {
				return tau::trim_right_sibling(o.child(i)); };
			if (o.is(tau::bf_interval)) {
				use_hooks_guard<node> hooks_on(true);
				n = tau::build_wff_and(
					compared(tau::bf_lteq, side(0), side(1)),
					compared(tau::bf_lteq, side(1), side(2)));
			} else n = compared(o.value.nt, side(0), side(1));
		}
		if (n != x) changes.insert_or_assign(x, n);
		return true;
	};
	post_order<node>(fm).search(f);
	auto it = changes.find(fm);
	return r.with_value(it == changes.end() ? fm : it->second);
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
	subtree_map<node, tref> changes;
	auto f = [&](tref x) {
		const auto& t = tau::get(x);
		if (auto it = views.find(x); it != views.end())
			return changes.insert_or_assign(x, it->second), true;
		trefs ch;
		bool changed = signed_node(x);
		for (tref c : t.children()) {
			auto it = changes.find(c);
			changed = changed || it != changes.end();
			ch.push_back(it != changes.end() ? it->second : c);
		}
		if (!changed) return true;
		const auto value = signed_node(x) ? t.value.ba_retype(
			unsigned_type(t.get_ba_type())) : t.value;
		tref n = tau::get_raw(value, ch.data(), ch.size());
		// a cast that kept the bits is one to the operand's own type now;
		// that over a call stays, as no engine reads the call
		if (t.is(tau::bf) && ts::is_op(n, tau::bf_cast)) {
			tref o = tau::trim_right_sibling(ts::op_of(n).first());
			if (!is_float_call<node>(o) && ts::type_of(o) == ts::type_of(n)
				&& (signed_node(x) || (t[0].has_child()
					&& signed_node(t[0].first())))) n = o;
		}
		changes.insert_or_assign(x, n);
		return true;
	};
	post_order<node>(lowered.value()).search(f);
	auto it = changes.find(lowered.value());
	return it == changes.end() ? lowered.value() : it->second;
}

/** @internal @copydoc bv_written_view @endinternal */
template <NodeType node>
tref bv_written_view(tref fm, const subtree_map<node, tref>& written) {
	using tau = tree<node>;
	using ts = bv_lowering_detail::terms<node>;
	if (!fm || written.empty()) return fm;
	// the elimination answers with its terms as trees, no longer as BDDs
	DBG(assert(!tau::get(fm).find_top(is<node, tau::BDD_ID>));)
	// The type of a variable of @p written in the term @p t outside its
	// casts, 0 when there is none.
	auto written_type = [&](tref t) -> size_t {
		std::vector<tref> todo{ t };
		while (!todo.empty()) {
			const auto& x = tau::get(todo.back());
			todo.pop_back();
			if (x.is(tau::bf_cast)) continue;
			if (x.is(tau::variable)) {
				if (auto it = written.find(x.get()); it != written.end())
					return tau::get(it->second).get_ba_type();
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
	auto binds_written = [&](const tau& o) -> size_t {
		if (!is_functional_quantifier<node>(o.get())) return 0;
		auto it = written.find(tau::trim_right_sibling(o.first()));
		return it == written.end() ? 0
			: tau::get(it->second).get_ba_type(); };
	std::function<std::pair<tref, bool>(tref, size_t)> as_read =
		[&](tref t, size_t type) -> std::pair<tref, bool>
	{
		t = tau::trim_right_sibling(t);
		if (const auto v = ts::value(t))
			return { ts::constant(*v, type), false };
		const auto& o = ts::op_of(t);
		if (o.is(tau::variable))
			if (auto it = written.find(o.get()); it != written.end()
				&& tau::get(it->second).get_ba_type() == type)
				return { tau::get_typed(tau::bf, it->second, type), true };
		if (binds_written(o) == type) {
			const trefs ch{ written.find(tau::trim_right_sibling(
				o.first()))->second, as_read(o.second(), type).first };
			return { tau::get_typed(tau::bf, tau::get(
				o.value.ba_retype(type), ch), type), true };
		}
		switch (o.value.nt) {
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_neg: case tau::bf_add: case tau::bf_sub:
		case tau::bf_mul: {
			if (o.value.ext) break;
			if (!is_int_type_family<node>(type) && (o.is(tau::bf_add)
				|| o.is(tau::bf_sub) || o.is(tau::bf_mul))) break;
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
	subtree_map<node, tref> changes;
	auto f = [&](tref x) {
		const auto& t = tau::get(x);
		// a binder names the variable itself
		if (t.is(tau::variable)) {
			if (auto it = written.find(x); it != written.end())
				changes.insert_or_assign(x, it->second);
			return true;
		}
		if (t.is(tau::bf) && t.child_is(tau::variable)) {
			if (auto it = written.find(t.first()); it != written.end())
				changes.insert_or_assign(x, ts::cast(tau::get_typed(
					tau::bf, it->second, ts::type_of(
						tau::get(tau::bf, it->second))),
					ts::type_of(x)));
			return true;
		}
		if (t.is(tau::bf) && t.children_size() == 1)
			if (const size_t type = binds_written(t[0]); type) {
				changes.insert_or_assign(x, ts::cast(
					bv_written_view<node>(as_read(x, type).first,
						written), ts::type_of(x)));
				return true;
			}
		if (t.is(tau::wff) && (t.child_is(tau::bf_eq)
			|| t.child_is(tau::bf_neq))
			&& is_bv_type_family<node>(ts::type_of(t[0].first()))
			&& ts::width(ts::type_of(t[0].first())))
		{
			size_t type = written_type(t[0].first());
			if (!type) type = written_type(t[0].second());
			auto [l, ml] = type ? as_read(t[0].first(), type)
				: std::pair<tref, bool>{};
			auto [r, mr] = type ? as_read(t[0].second(), type)
				: std::pair<tref, bool>{};
			// (the terms under a cast are rebuilt already)
			if (ml || mr) {
				auto inner = [&](tref s) {
					return bv_written_view<node>(s, written); };
				changes.insert_or_assign(x, tau::get(tau::wff,
					tau::get(static_cast<typename node::type>(
						t[0].value.nt), inner(l), inner(r))));
				return true;
			}
		}
		trefs ch;
		bool changed = false;
		for (tref c : t.children()) {
			auto it = changes.find(c);
			changed = changed || it != changes.end();
			ch.push_back(it != changes.end() ? it->second : c);
		}
		if (changed) {
			tref n = tau::get_raw(t.value, ch.data(), ch.size());
			// the operands of a call are of the types it takes again
			if (is_float_call<node>(n)) n = float_call_operands<node>(n);
			changes.insert_or_assign(x, n);
		}
		return true;
	};
	post_order<node>(fm).search(f);
	auto it = changes.find(fm);
	return it == changes.end() ? fm : it->second;
}

namespace bv_lowering_detail {

/**
 * @brief Reads the terms the lowering builds back as the terms over `int[n]`
 * they came from.
 *
 * Each shape gives a candidate, which is taken only when lowering it gives
 * the term that was read: what is printed says what the tree says. The
 * candidates are built with the hooks off, so they stay as written.
 */
template <NodeType node>
struct raiser {
	using tau = tree<node>;
	using ts = terms<node>;

	static tref raw(size_t nt, const trefs& ch, size_t type, bool exact) {
		use_hooks_guard<node> hooks_off(false);
		return ts::op(nt, ch, type, exact);
	}
	/// @p t with no node marked exact. An engine can give the arithmetic of
	/// the lowering back without its marks, and it computes the same at its
	/// own width: terms are compared without them.
	static tref plain(tref t) {
		auto it = plains.find(t);
		if (it != plains.end()) return it->second;
		auto f = [](tref x) {
			const auto& n = tau::get(x);
			trefs ch;
			bool changed = n.value.ext != 0;
			for (tref c : n.children()) {
				auto c_it = plains.find(c);
				ch.push_back(c_it == plains.end() ? c : c_it->second);
				changed = changed || ch.back() != c;
			}
			const node v(n.value.nt, n.value.data, n.value.term,
				n.value.ba_type, 0);
			plains.insert_or_assign(x, changed
				? tau::get_raw(v, ch.data(), ch.size()) : x);
			return true;
		};
		post_order<node>(t).search(f);
		return tau::trim_right_sibling(plains.at(t));
	}
	/// What plain gave, for one use of raise_bv_readings.
	static inline subtree_map<node, tref> plains;

	/// The candidate @p c lowered, with the operands raised for it: one of
	/// them may be a cast to a wider type, or another operator.
	static tref lowered(tref c) {
		auto l = lower_bv_readings<node>(c);
		return l.has_value() && l.value() ? l.value() : c;
	}

	/// Whether the order code of the term @p a is @p u.
	static bool codes(tref a, tref u) {
		return plain(ts::order_code(a)) == plain(u); }

	/// @p t + @p c, where a constant @p t already adds is taken in.
	static tref plus(tref t, const bv& c) {
		if (binary(t, tau::bf_add))
			if (const auto k = ts::value(arg(t, 1)))
				return ts::plus(arg(t, 0), ts::sum(*k, c));
		return ts::plus(t, c);
	}

	/// The operand @p i of the operator of the term @p t.
	static tref arg(tref t, size_t i) {
		return tau::trim_right_sibling(ts::op_of(t).child(i));
	}
	static bool binary(tref t, size_t nt) {
		return ts::is_op(t, nt) && ts::op_of(t).children_size() == 2;
	}

	/// The term of type `int[n]` with the bits of the unsigned term @p u,
	/// or nullptr when no shape of the lowering is met.
	static tref bits(tref u) {
		const size_t type = ts::type_of(u), n = ts::width(type);
		if (!n || is_int_type_family<node>(type)) return nullptr;
		if (const auto v = ts::value(u))
			return ts::constant(*v, int_type_id<node>(n));
		if (ts::is_op(u, tau::bf_cast)
			&& is_int_type_family<node>(ts::type_of(arg(u, 0)))
			&& ts::width(ts::type_of(arg(u, 0))) == n)
				return arg(u, 0);
		return coded(plus(u, ts::power(n, n - 1)), u);
	}

	/// The term of type `int[n]` whose order_code is @p u; @p why the term
	/// it is asked for, not asked again.
	static tref coded(tref u, tref why = nullptr) {
		const size_t type = ts::type_of(u), n = ts::width(type);
		if (!n || is_int_type_family<node>(type)) return nullptr;
		const size_t t = int_type_id<node>(n);
		const bv m = ts::power(n, n - 1);
		auto taken = [&](tref lowered_from, tref a) {
			return a && codes(lowered_from, u) ? a : nullptr;
		};
		if (const auto v = ts::value(u))
			return ts::constant(ts::sum(*v, m), t);
		// min and max of two codes
		for (size_t nt : { size_t{ tau::bf_min }, size_t{ tau::bf_max } })
			if (binary(u, nt)) {
				tref a = coded(arg(u, 0)), b = coded(arg(u, 1));
				if (!a || !b) return nullptr;
				const bool exact = ts::op_of(u).value.ext != 0;
				tref c = raw(nt, { a, b }, t, exact);
				return taken(lowered(c), c);
			}
		tref base = u;
		std::optional<bv> k;
		if (binary(u, tau::bf_add)) {
			k = ts::value(arg(u, 1));
			if (k) base = arg(u, 0);
		}
		// a cast to a wider type
		if (ts::is_op(base, tau::bf_cast) && k) {
			tref s = arg(base, 0);
			if (ts::width(ts::type_of(s)) < n)
				if (tref a = coded(s)) {
					const bool exact = ts::op_of(base).value.ext != 0;
					tref c = raw(tau::bf_cast, { a }, t, exact);
					return taken(lowered(c), c);
				}
		}
		// a shift by a written amount
		if (binary(base, tau::bf_shr) && k)
			if (tref a = coded(arg(base, 0)); a && ts::value(arg(base, 1))) {
				tref c = raw(tau::bf_shr, { a, ts::constant(
					*ts::value(arg(base, 1)), t) }, t,
					ts::op_of(base).value.ext != 0);
				if (tref x = taken(lowered(c), c)) return x;
			}
		// a quotient or a remainder, and a shift by an unsigned amount
		if (k)
			if (tref a = signed_op(base, t, u)) return a;
		if (base != u && base != why)
			if (tref a = bits(base); a && codes(a, u)) return a;
		return nullptr;
	}

	/// The absolute value written by with_sign(x, sign(x)): x.
	static tref magnitude_of(tref u) {
		if (const auto v = ts::value(u)) return u;
		if (!binary(u, tau::bf_sub) || !binary(arg(u, 0), tau::bf_xor))
			return nullptr;
		return arg(arg(u, 0), 0);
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

	/// `a / b`, `a % b` and `a >> k` from the bits @p u of their lowering,
	/// at the type @p t, whose order code is @p code.
	static tref signed_op(tref u, size_t t, tref code) {
		tref x = nullptr;
		if (binary(u, tau::bf_sub) && binary(arg(u, 0), tau::bf_xor))
			x = arg(arg(u, 0), 0);
		else if (binary(u, tau::bf_xor)) x = arg(u, 0);
		if (!x) return nullptr;
		const size_t nt = ts::op_of(x).value.nt;
		if (!binary(x, nt) || (nt != tau::bf_div && nt != tau::bf_mod
			&& nt != tau::bf_shr)) return nullptr;
		const bool exact = ts::op_of(x).value.ext != 0;
		auto as_int = [&](tref v) -> tref {
			if (!v) return nullptr;
			if (const auto c = ts::value(v)) return ts::constant(*c, t);
			return bits(v);
		};
		auto check = [&](tref a, tref b) -> tref {
			if (!a || !b) return nullptr;
			tref c = raw(nt, { a, b }, t, exact);
			if (!codes(lowered(c), code)) return nullptr;
			tref d = nt == tau::bf_div && exact ? dividend(a, t) : a;
			return d == a ? c : raw(nt, { d, b }, t, exact);
		};
		if (nt == tau::bf_shr) {
			if (!binary(arg(x, 0), tau::bf_xor)) return nullptr;
			// the amount is printed as the unsigned value it is
			tref k = arg(x, 1), a = as_int(arg(arg(x, 0), 0));
			return check(a, raw(tau::bf_cast, { k }, t, false))
				? raw(nt, { a, k }, t, exact) : nullptr;
		}
		tref a = as_int(magnitude_of(arg(x, 0)));
		tref b = as_int(magnitude_of(arg(x, 1)));
		if (tref c = check(a, b)) return c;
		// a constant operand is read by its magnitude: try its negative
		auto negated = [&](tref c) -> tref {
			const auto v = c ? ts::value(c) : std::nullopt;
			return v ? ts::constant(ts::negative(*v), t) : nullptr;
		};
		if (tref c = check(a, negated(b))) return c;
		return check(negated(a), b);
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
	// a cast between bv[n] and int[n] is in every tree the lowering changed
	auto is_reading_cast = [&](tref x) {
		const auto& o = tau::get(x);
		if (is_opposite(o)) return true;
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
	raiser::plains.clear();
	// From the root down: a shape is read whole, and the operands it gives
	// are read in turn.
	auto f = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		if (any_float) if (tref y = raise_float_reading<node>(x)) return y;
		if (t.is(tau::wff) && t.children_size() == 1) {
			const auto& o = t.first_tree();
			switch (o.value.nt) {
			case tau::bf_lt: case tau::bf_nlt: case tau::bf_lteq:
			case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
			case tau::bf_gteq: case tau::bf_ngteq: {
				tref l = tau::trim_right_sibling(o.first());
				tref r = tau::trim_right_sibling(o.second());
				if (is_int_type_family<node>(ts::type_of(l))
					|| (ts::value(l) && ts::value(r))) return x;
				const trefs sides{ raiser::coded(l), raiser::coded(r) };
				if (!sides[0] || !sides[1]) return x;
				tref atom = tau::get_raw(o.value, sides.data(), 2);
				return tau::get_raw(t.value, &atom, 1);
			}
			default: return x;
			}
		}
		if (!t.is(tau::bf) || t.children_size() != 1) return x;
		const auto& o = t.first_tree();
		const size_t type = ts::type_of(x);
		if (is_opposite(o)) {
			tref a = o.second();
			size_t own = type;
			// under the width rule neg gives one bit more than its operand
			if (o.value.ext) {
				// (the cast of the operand to that type may have lost its
				// mark on the way: it keeps the value either way)
				if (ts::is_op(a, tau::bf_cast)
					&& is_int_type_family<node>(
						ts::type_of(ts::op_of(a).first()))
					&& ts::width(ts::type_of(ts::op_of(a).first())) + 1
						== ts::width(type)) a = ts::op_of(a).first();
				else own = int_type_id<node>(std::min<size_t>(
					ts::width(type) + 1, 0xffff));
			}
			tref call = tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
				tau::get(tau::ref, trefs{ tau::get(tau::sym, "neg"),
					tau::get(tau::ref_args, tau::get(tau::ref_arg, a)) }),
				own), own);
			return own == type ? call : ts::cast(call, type);
		}
		// the bits of an unsigned term read as a signed one
		if (o.is(tau::bf_cast) && is_int_type_family<node>(type)) {
			tref u = tau::trim_right_sibling(o.first());
			if (ts::type_of(u) != bv_type_id<node>(ts::width(type)))
				return x;
			tref a = raiser::bits(u);
			return a ? a : x;
		}
		// a signed value extended to a wider unsigned type
		if (o.is(tau::bf_add) && ts::width(type)
			&& !is_int_type_family<node>(type))
			if (tref a = raiser::bits(tau::trim_right_sibling(x));
				a && ts::is_op(a, tau::bf_cast)) {
				const auto& c = ts::op_of(a);
				const size_t src = ts::type_of(c.first());
				if (is_int_type_family<node>(src)
					&& ts::width(src) < ts::width(type))
					return ts::cast(tau::trim_right_sibling(c.first()),
						type, c.value.ext != 0);
			}
		return x;
	};
	tref raised = pre_order<node>(fm).apply_unique(f);
	raiser::plains.clear();
	return raised;
}

} // namespace idni::tau_lang

#include "boolean_algebras/bv/heuristics/float_lowering.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_TMPL_H__
