// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_HOOKS_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_HOOKS_TMPL_H__

#include <optional>

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "boolean_algebras/bv/parser/bitvector_parser.generated.h"
#include "boolean_algebras/bv/heuristics/bv_lowering.h"
#include "boolean_algebras/bv/heuristics/bv_widening.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba_hooks"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

bool is_bv_syntactic_zero(const cvc5::Term& fm);

// Forward declaration: defined below (near the comparison hooks), but the
// fit-gated folding in term_add/term_sub/term_mul/term_shl -- all defined
// earlier in this file -- needs it. Their calls to compare_bv_consts are
// non-dependent (bv is not a template parameter), so ordinary two-phase
// lookup requires a declaration visible at this point. It answers nullopt
// when either side is not a bitvector value; the widening guards below
// then leave the node symbolic, since a fold they cannot prove
// overflow-free would silently wrap.
inline std::optional<int> compare_bv_consts(const bv& c1, const bv& c2);

namespace bv_hooks_detail {

// The left and the right operand of the binary symbol @p symbol
// (bf > op > (bf > value) (bf > value)), as their values.
template<NodeType node>
const tree<node>& lhs_value(tref symbol) { return tree<node>::get(symbol)[0][0][0]; }
template<NodeType node>
const tree<node>& rhs_value(tref symbol) { return tree<node>::get(symbol)[0][1][0]; }

// The left and the right operand `bf` of @p symbol, without their siblings.
template<NodeType node>
tref lhs(tref symbol) {
	return tree<node>::trim_right_sibling(tree<node>::get(symbol)[0].first());
}
template<NodeType node>
tref rhs(tref symbol) {
	return tree<node>::trim_right_sibling(tree<node>::get(symbol)[0].second());
}

// The bf constant holding the bitvector @p value, typed @p type_id.
template<NodeType node>
tref build_bv_constant(const bv& value, size_t type_id) {
	typename node::constant v = { value };
	return tree<node>::build_bf_ba_constant(v, type_id);
}

// Folds `c1 op c2` when both operands are bitvector values of one type: `1`
// (all ones), `0` or a typed constant, and two constants of the same type.
// The type is the constant's, else the right operand's. @p op_consts gets
// the two values and the type and returns the folded node, or @p symbol to
// decline. Returns @p symbol when the operands are not such values or the
// width of their type cannot be read.
template<NodeType node, typename F>
tref fold_bv_operands(tref symbol, F&& op_consts) {
	using tau = tree<node>;
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	const bool k1 = c1.is_ba_constant() && c1.get_ba_type() > 0;
	const bool k2 = c2.is_ba_constant() && c2.get_ba_type() > 0;
	if (!k1 && !c1.is(tau::bf_t) && !c1.is(tau::bf_f)) return symbol;
	if (!k2 && !c2.is(tau::bf_t) && !c2.is(tau::bf_f)) return symbol;
	if (k1 && k2 && c1.get_ba_type() != c2.get_ba_type()) return symbol;
	const size_t type_id = k1 ? c1.get_ba_type() : c2.get_ba_type();
	// A constant of another type family gets no fold.
	if ((k1 || k2) && !is_bv_type_family<node>(type_id)) return symbol;
	DBG(assert(is_bv_type_family<node>(type_id));)
	if (k1 && k2) return op_consts(std::get<bv>(c1.get_ba_constant()),
		std::get<bv>(c2.get_ba_constant()), type_id);
	auto width_r = get_bv_width<node>(get_ba_type_tree<node>(type_id));
	// a hook declines a term whose width it cannot read; the report waits
	// for the next boundary
	if (!width_r.has_value())
		return note_pending_failure(std::move(width_r)), symbol;
	const size_t width = width_r.value();
	auto value = [&](const tau& c, bool k) {
		return k ? std::get<bv>(c.get_ba_constant())
			: c.is(tau::bf_t) ? make_bitvector_top_elem(width)
			: make_bitvector_bottom_elem(width);
	};
	return op_consts(value(c1, k1), value(c2, k2), type_id);
}

// The fold of a bv operation that cannot overflow: @p make applied to the two
// values, normalized.
template<NodeType node, typename Make>
auto exact_fold(Make make) {
	return [make](const bv& c1, const bv& c2, size_t type_id) {
		return build_bv_constant<node>(normalize_bv(make(c1, c2)), type_id);
	};
}

// Whether widening may compute the operator of the term @p symbol at more bits
// than its type has: a fold that wraps is not made then. An operator that keeps
// its own width (bv_keeps_own_width) wraps there in every mode.
template<NodeType node>
bool grows_with_widening(tref symbol) {
	return bv_widening
		&& !bv_keeps_own_width<node>(tree<node>::get(symbol)[0]);
}

// Whether a fold of the operator of the term @p symbol waits for the widening
// pass (bv_widening_holds_folds).
template<NodeType node>
bool fold_waits(tref symbol) {
	return bv_widening_holds_folds() && grows_with_widening<node>(symbol);
}

} // namespace bv_hooks_detail

/** @internal @copydoc term_add @endinternal */
template<NodeType node>
tref term_add(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	auto add_consts = [&](const bv& c1, const bv& c2, size_t type_id) -> tref {
		// A sum takes one bit more than its operands under widening, which
		// the folded constant would not take (bv_widening_holds_folds).
		if (fold_waits<node>(symbol)) return symbol;
		bv res = normalize_bv(make_bitvector_add(c1, c2));
		// Unsigned add overflow iff the wrapped result is less than either
		// operand (here c1). Under bv_widening, leave the node symbolic so
		// the later elaboration pass can widen it instead of wrapping now.
		if (grows_with_widening<node>(symbol)) {
			auto cmp = compare_bv_consts(res, c1);
			if (!cmp || *cmp < 0) return symbol;
		}
		return build_bv_constant<node>(res, type_id);
	};
	// 0 + X and X + 0, which take one bit more than X under widening
	if (!fold_waits<node>(symbol)) {
		if (lhs_value<node>(symbol).is(tau::bf_f)) return rhs<node>(symbol);
		if (rhs_value<node>(symbol).is(tau::bf_f)) return lhs<node>(symbol);
	}
	return fold_bv_operands<node>(symbol, add_consts);
}

/** @internal @copydoc term_sub @endinternal */
template<NodeType node>
tref term_sub(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	auto sub_consts = [&](const bv& c1, const bv& c2, size_t type_id) -> tref {
		// Unsigned sub underflow iff c1 < c2. Under bv_widening, leave the
		// node symbolic so the later elaboration pass can widen it instead
		// of wrapping now.
		if (grows_with_widening<node>(symbol)) {
			auto cmp = compare_bv_consts(c1, c2);
			if (!cmp || *cmp < 0) return symbol;
		}
		return build_bv_constant<node>(
			normalize_bv(make_bitvector_sub(c1, c2)), type_id);
	};
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	// 1 - 1
	if (c1.is(tau::bf_t) && c2.is(tau::bf_t)) {
		DBG(assert(is_bv_type_family<node>(c2.get_ba_type()));)
		return tau::_0(c2.get_ba_type());
	}
	// {const}' - X  (bitwise complement of constant minus something); under
	// widening the complement is of a width not known yet
	if (c1.is(tau::bf_neg) && !fold_waits<node>(symbol)) {
		// c1 is bf_neg, so left operand is bf(bf_neg(bf(const)))
		// c1[0] is bf(const), c1[0][0] is the inner constant
		const tau& inner = c1[0][0];
		if (inner.is_ba_constant() && inner.get_ba_type() > 0
				&& is_bv_type_family<node>(inner.get_ba_type())) {
			bv neg_c1 = normalize_bv(make_bitvector_not(
				std::get<bv>(inner.get_ba_constant())));
			size_t type_id = inner.get_ba_type();
			if (c2.is_ba_constant() && c2.get_ba_type() == type_id)
				return sub_consts(neg_c1, std::get<bv>(c2.get_ba_constant()), type_id);
			if (c2.is(tau::bf_t)) {
				auto width_r = get_bv_width<node>(get_ba_type_tree<node>(type_id));
				if (!width_r.has_value())
					return note_pending_failure(std::move(width_r)), symbol;
				return sub_consts(neg_c1,
					make_bitvector_top_elem(width_r.value()), type_id);
			}
			if (c2.is(tau::bf_f))
				return build_bv_constant<node>(neg_c1, type_id);
		}
	}
	// X - X, unless X needs more bits than its type under widening
	if (c1 == c2 && !bv_widening_exceeds_type<node>(lhs<node>(symbol)))
		return tau::_0(c2.get_ba_type());
	// X - 0
	if (c2.is(tau::bf_f)) return lhs<node>(symbol);
	return fold_bv_operands<node>(symbol, sub_consts);
}

/** @internal @copydoc term_mul @endinternal */
template<NodeType node>
tref term_mul(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	auto mul_consts = [&](const bv& c1, const bv& c2, size_t type_id) -> tref {
		// A product takes the bits of both operands under widening, which
		// the folded constant would not take (bv_widening_holds_folds).
		if (fold_waits<node>(symbol)) return symbol;
		bv res = normalize_bv(make_bitvector_mul(c1, c2));
		// Wrapped iff the product does not round-trip through division by
		// c2 (c2 == 0 never overflows: the product is trivially 0). Under
		// bv_widening, leave the node symbolic for the later elaboration
		// pass instead of wrapping now.
		if (grows_with_widening<node>(symbol)) {
			auto width_r = get_bv_width<node>(get_ba_type_tree<node>(type_id));
			if (!width_r.has_value())
				return note_pending_failure(std::move(width_r)), symbol;
			const size_t width = width_r.value();
			auto nz = compare_bv_consts(c2, make_bitvector_bottom_elem(width));
			if (!nz) return symbol;
			if (*nz != 0) {
				bv back = normalize_bv(make_bitvector_div(res, c2));
				auto cmp = compare_bv_consts(back, c1);
				if (!cmp || *cmp != 0) return symbol;
			}
		}
		return build_bv_constant<node>(res, type_id);
	};
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	// The folds below drop the bits the product takes under widening.
	if (fold_waits<node>(symbol)) return symbol;
	// 0 * X and X * 0
	if (c1.is(tau::bf_f)) return tau::_0(c2.get_ba_type());
	if (c2.is(tau::bf_f)) return tau::_0(c1.get_ba_type());
	// 1 * X and X * 1 fold only over constants
	if (c1.is(tau::bf_t) || c2.is(tau::bf_t))
		return fold_bv_operands<node>(symbol, mul_consts);
	// {1} * X and X * {1}
	auto is_one = [](const tau& c) {
		if (!c.is_ba_constant() || c.get_ba_type() == 0
			|| !is_bv_type_family<node>(c.get_ba_type())) return false;
		const bv cc = std::get<bv>(c.get_ba_constant());
		return cc.isBitVectorValue() && cc.getBitVectorValue(10) == "1";
	};
	if (is_one(c1)) return rhs<node>(symbol);
	if (is_one(c2)) return lhs<node>(symbol);
	return fold_bv_operands<node>(symbol, mul_consts);
}

/** @internal @copydoc term_div @endinternal */
template<NodeType node>
tref term_div(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	// 1 / 0 is top
	if (c1.is(tau::bf_t) && c2.is(tau::bf_f)) return tau::_1(c2.get_ba_type());
	// X / 0 is top, 0 / 0 too (cvc5: bvudiv(0,0) = all_ones); under widening
	// the largest value of the width of X, the top only when X fits its type
	if (c2.is(tau::bf_f) && !bv_widening_exceeds_type<node>(lhs<node>(symbol)))
		return tau::_1(c1.get_ba_type());
	// 0 / 1 is 0 (the divisor is all ones, never zero)
	if (c1.is(tau::bf_f) && c2.is(tau::bf_t)) return tau::_0(c2.get_ba_type());
	// 0 / X for a symbolic X is 0 only when X != 0 and all ones when X = 0
	// (bvudiv(0, 0) = all_ones), so it is not folded; neither is X / X, 1
	// only when X != 0. Two constants are folded through cvc5, which
	// applies the same rule.
	return fold_bv_operands<node>(symbol,
		exact_fold<node>([](const bv& a, const bv& b) {
			return make_bitvector_div(a, b); }));
}

/** @internal @copydoc term_mod @endinternal */
template<NodeType node>
tref term_mod(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	// 0 % X is zero
	if (c1.is(tau::bf_f)) return tau::_0(c2.get_ba_type());
	// 1 % 1 is zero
	if (c1.is(tau::bf_t) && c2.is(tau::bf_t)) return tau::_0(c2.get_ba_type());
	// 1 % 0 is top: SMT-LIB bvurem(x, 0) = x. The bf term `1` is the BA top
	// (all-ones), not the number 1, and tau::_1(type) is that same top
	// element.
	if (c1.is(tau::bf_t) && c2.is(tau::bf_f)) return tau::_1(c2.get_ba_type());
	// X % 0 is X
	if (c2.is(tau::bf_f)) return lhs<node>(symbol);
	return fold_bv_operands<node>(symbol,
		exact_fold<node>([](const bv& a, const bv& b) {
			return make_bitvector_mod(a, b); }));
}

/** @internal @copydoc term_shr @endinternal */
template<NodeType node>
tref term_shr(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	// X >> 0
	if (rhs_value<node>(symbol).is(tau::bf_f)) return lhs<node>(symbol);
	// 0 >> X is 0
	if (lhs_value<node>(symbol).is(tau::bf_f))
		return tau::_0(rhs_value<node>(symbol).get_ba_type());
	return fold_bv_operands<node>(symbol,
		exact_fold<node>([](const bv& a, const bv& b) {
			return make_bitvector_shr(a, b); }));
}

/** @internal @copydoc term_shl @endinternal */
template<NodeType node>
tref term_shl(tref symbol) {
	using tau = tree<node>;
	using namespace bv_hooks_detail;
	auto shl_consts = [&](const bv& c1, const bv& c2, size_t type_id) -> tref {
		// A shift takes the bits of its amount under widening, which the
		// folded constant would not take (bv_widening_holds_folds).
		if (fold_waits<node>(symbol)) return symbol;
		bv res = normalize_bv(make_bitvector_shl(c1, c2));
		// Wrapped iff the shift does not round-trip through the same shift
		// right. Under bv_widening, leave the node symbolic for the later
		// elaboration pass instead of wrapping now.
		if (grows_with_widening<node>(symbol)) {
			bv back = normalize_bv(make_bitvector_shr(res, c2));
			auto cmp = compare_bv_consts(back, c1);
			if (!cmp || *cmp != 0) return symbol;
		}
		return build_bv_constant<node>(res, type_id);
	};
	// X << 0
	if (rhs_value<node>(symbol).is(tau::bf_f)) return lhs<node>(symbol);
	// 0 << X is 0, and cannot overflow; under widening it keeps the bits a
	// literal amount gives it
	if (lhs_value<node>(symbol).is(tau::bf_f)
		&& !bv_widening_exceeds_type<node>(symbol))
		return tau::_0(rhs_value<node>(symbol).get_ba_type());
	return fold_bv_operands<node>(symbol, shl_consts);
}

// Three-way UNSIGNED comparison of two concrete bitvector values:
// -1 if c1 < c2, 0 if equal, 1 if c1 > c2. Compares the width-padded
// base-2 strings lexicographically, so both terms must have the same
// width (the callers below only pass constants of the same BA type). A
// bv BA constant may hold a constant EXPRESSION, not a value: the
// generic BA fold combines constants with raw cvc5 Term operators.
inline std::optional<int> compare_bv_consts(const bv& c1, const bv& c2) {
	const bv v1 = c1.isBitVectorValue() ? c1 : normalize_bv(c1);
	const bv v2 = c2.isBitVectorValue() ? c2 : normalize_bv(c2);
	if (!v1.isBitVectorValue() || !v2.isBitVectorValue()) return {};
	const std::string s1 = v1.getBitVectorValue(2);
	const std::string s2 = v2.getBitVectorValue(2);
	return s1 < s2 ? -1 : s1 > s2 ? 1 : 0;
}

// Constant folding for the bv comparison wffs, called through
// ba_wff_hooks<bv> (bv_ba_hooks_ext.tmpl.h) from get_hook::wff_order in
// src/hooks_tau.tmpl.h when the arguments' BA type is in the bv
// family. Shared signature contract:
//   ch — children array of the `wff` node being interned; ch[0] is the
//        comparison operator node whose two `bf` children hold the
//        operands as tau::get(ch[0])[0][0] / tau::get(ch[0])[1][0].
//   r  — right-sibling tref threaded through interning; the folded node
//        must keep it, hence tau::get(result, r).
// Returns the folded T/F wff when both operands are constants of one bv
// type (`compare_bv_operands`), else nullptr = no fold, and the caller falls
// back to tau::get_raw on the unfolded comparison.

namespace bv_hooks_detail {

// The three-way unsigned comparison of the operands in ch[0] when both are
// constants of one bv type: two BA constants of the same nonzero type, or a
// BA constant and `0` or `1`, the least and the greatest value of its width.
template<NodeType node>
std::optional<int> compare_bv_operands(const tref* ch) {
	using tau = tree<node>;
	const tau& c1 = tau::get(ch[0])[0][0];
	const tau& c2 = tau::get(ch[0])[1][0];
	if (c1.is_ba_constant() && c2.is_ba_constant()) {
		if (c1.get_ba_type() == 0 || c2.get_ba_type() != c1.get_ba_type()
				|| !is_bv_type_family<node>(c1.get_ba_type()))
			return {};
		return compare_bv_consts(std::get<bv>(c1.get_ba_constant()),
			std::get<bv>(c2.get_ba_constant()));
	}
	const bool left = c1.is_ba_constant();
	const tau& k = left ? c1 : c2;
	const tau& e = left ? c2 : c1;
	if (!k.is_ba_constant() || !(e.is(tau::bf_f) || e.is(tau::bf_t)))
		return {};
	if (!is_bv_type_family<node>(k.get_ba_type())) return {};
	const bv v = std::get<bv>(k.get_ba_constant());
	const size_t width = v.getSort().getBitVectorSize();
	const bv end = e.is(tau::bf_f) ? make_bitvector_bottom_elem(width)
		: make_bitvector_top_elem(width);
	return left ? compare_bv_consts(v, end) : compare_bv_consts(end, v);
}

// Folds `c1 op c2` to T or F by @p holds over the three-way comparison of
// the two operands. A comparison of integers is built as the one of bv[n]
// that says the same (heuristics/bv_lowering.h), which folds in turn.
template<NodeType node, typename Holds>
tref wff_bv_cmp(const tref* ch, tref r, Holds holds) {
	using tau = tree<node>;
	const auto& o = tau::get(ch[0]);
	if (reads_float<node>(o)) return tau::get(lower_float_atom<node>(o), r);
	if (bv_lowering_detail::reads_sign<node>(o))
		return tau::get(lower_int_comparison<node>(o.value.nt,
			tau::trim_right_sibling(o.first()),
			tau::trim_right_sibling(o.second())), r);
	const auto cmp = compare_bv_operands<node>(ch);
	if (!cmp) return nullptr;
	return tau::get(holds(*cmp) ? tau::_T() : tau::_F(), r);
}

} // namespace bv_hooks_detail

/** @internal @copydoc wff_bv_lt @endinternal */
template<NodeType node>
tref wff_bv_lt(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c < 0; });
}

// c1 !< c2 is c1 >= c2.
/** @internal @copydoc wff_bv_nlt @endinternal */
template<NodeType node>
tref wff_bv_nlt(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c >= 0; });
}

/** @internal @copydoc wff_bv_lteq @endinternal */
template<NodeType node>
tref wff_bv_lteq(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c <= 0; });
}

// c1 !<= c2 is c1 > c2.
/** @internal @copydoc wff_bv_nlteq @endinternal */
template<NodeType node>
tref wff_bv_nlteq(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c > 0; });
}

/** @internal @copydoc wff_bv_gt @endinternal */
template<NodeType node>
tref wff_bv_gt(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c > 0; });
}

// c1 !> c2 is c1 <= c2.
/** @internal @copydoc wff_bv_ngt @endinternal */
template<NodeType node>
tref wff_bv_ngt(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c <= 0; });
}

/** @internal @copydoc wff_bv_gteq @endinternal */
template<NodeType node>
tref wff_bv_gteq(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c >= 0; });
}

// c1 !>= c2 is c1 < c2.
/** @internal @copydoc wff_bv_ngteq @endinternal */
template<NodeType node>
tref wff_bv_ngteq(const tref* ch, tref r) {
	return bv_hooks_detail::wff_bv_cmp<node>(ch, r, [](int c) { return c < 0; });
}

/** @internal @copydoc term_nor @endinternal */
template<NodeType node>
tref term_nor(tref symbol) {
	using tau = tree<node>;
	tref c1 = bv_hooks_detail::lhs<node>(symbol);
	tref c2 = bv_hooks_detail::rhs<node>(symbol);
	return tau::build_bf_neg(tau::build_bf_or(c1, c2));
}

/** @internal @copydoc term_xnor @endinternal */
template<NodeType node>
tref term_xnor(tref symbol) {
	using tau = tree<node>;
	tref c1 = bv_hooks_detail::lhs<node>(symbol);
	tref c2 = bv_hooks_detail::rhs<node>(symbol);
	return tau::build_bf_neg(tau::build_bf_xor(c1, c2));
}

/** @internal @copydoc term_nand @endinternal */
template<NodeType node>
tref term_nand(tref symbol) {
	using tau = tree<node>;
	tref c1 = bv_hooks_detail::lhs<node>(symbol);
	tref c2 = bv_hooks_detail::rhs<node>(symbol);
	return tau::build_bf_neg(tau::build_bf_and(c1, c2));
}

// Cast a bitvector constant to a different width (zero-extend or truncate)
/** @internal @copydoc term_cast @endinternal */
template<NodeType node>
tref term_cast(tref symbol, size_t target_type_id) {
	using tau = tree<node>;

	// bf > bf_cast > bf > [operand value]
	// symbol[0] is bf_cast, symbol[0][0] is the operand bf, symbol[0][0][0] is the value
	const tau& operand_value = tau::get(symbol)[0][0][0];

	// Get source type from the operand's bf wrapper
	size_t src_type_id = tau::get(symbol)[0][0].get_ba_type();
	if (src_type_id == 0) src_type_id = operand_value.get_ba_type();
	if (src_type_id == 0 || target_type_id == 0) {
		return symbol;
	}

	// Only handle bitvector types
	if (!is_bv_type_family<node>(src_type_id) ||
		!is_bv_type_family<node>(target_type_id)) {
		return symbol;
	}

	// a cast of a program from or to a floating-point type, or the bits of one
	if (tau::get(symbol)[0].value.data == cast_partial) return symbol;
	if (reads_float<node>(tau::get(symbol)[0]))
		return lower_float_symbol<node>(symbol);
	const bool is_float = is_float_type_family<node>(src_type_id)
		|| is_float_type_family<node>(target_type_id);
	// (T) x:T := x for a variable or another cast. Over arithmetic the cast
	// stays: it pins the width for the exact arithmetic mode. In that mode
	// it stays over a variable too, where it tells a compared value from a
	// stored one (`(bv[8]) x:bv[8] = y + z` and `x = y + z`).
	if (src_type_id == target_type_id && !bv_widening
		&& (operand_value.is(tau::variable) || operand_value.is(tau::bf_cast)))
			return tau::trim_right_sibling(tau::get(symbol)[0].first());
	// An integer keeps its number in a wider type: its top bit is copied.
	const bool from_int = is_int_type_family<node>(src_type_id);
	auto src_width_r = get_bv_width<node>(get_ba_type_tree<node>(src_type_id));
	auto target_width_r = get_bv_width<node>(get_ba_type_tree<node>(target_type_id));
	// the hook declines a cast whose widths it cannot read; the reports
	// wait for the next boundary
	if (!src_width_r.has_value() || !target_width_r.has_value()) {
		note_pending_failure(std::move(src_width_r));
		note_pending_failure(std::move(target_width_r));
		return nullptr;
	}
	const size_t src_width = src_width_r.value();
	const size_t target_width = target_width_r.value();
	if (from_int && target_width > src_width)
		return lower_int_extension<node>(tau::trim_right_sibling(
			tau::get(symbol)[0].first()), target_type_id,
			tau::get(symbol)[0].value.ext != 0);
	// A cast to the same width between two of bv[n], int[n] and float[e,p]
	// keeps the bits, so one over another cast that keeps every bit it passes
	// on reads through it. A call keeps the one cast over it.
	if (target_width == src_width && operand_value.is(tau::bf_cast)
		&& operand_value.value.data == cast_lowered
		&& (from_int || is_int_type_family<node>(target_type_id) || is_float))
	{
		tref inner = tau::trim_right_sibling(operand_value.first());
		const size_t inner_type = tau::get(inner).get_ba_type();
		if (inner_type == target_type_id && !is_float_call<node>(inner))
			return inner;
		auto inner_width = is_bv_type_family<node>(inner_type)
			? get_bv_width<node>(get_ba_type_tree<node>(inner_type))
			: result<size_t>{};
		if (inner_width.has_value()
			&& (inner_width.value() >= src_width
				|| !is_int_type_family<node>(inner_type)))
			return build_bf_cast<node>(inner, target_type_id);
	}

	bv src_value;

	// Handle bf_t (syntactic one = all bits set) and bf_f (syntactic zero)
	if (operand_value.is(tau::bf_t)) {
		// bf_t means all bits set: 2^src_width - 1
		src_value = make_bitvector_top_elem(src_width);
	} else if (operand_value.is(tau::bf_f)) {
		// bf_f means zero - zero extended is still zero
		return tau::_0(target_type_id);
	} else if (operand_value.is_ba_constant()) {
		// Regular constant
		if (!is_bv_type_family<node>(operand_value.get_ba_type())) return symbol;
		src_value = std::get<bv>(operand_value.get_ba_constant());
	} else if (operand_value.is(tau::bf_neg)) {
		// Negated constant: descend through bf_neg > bf_neg_oprnd > inner value
		// operand_value[0] is bf_neg_oprnd, operand_value[0][0] is the inner value
		const tau& neg_inner = operand_value[0][0];
		if (neg_inner.is(tau::bf_t)) {
			// ~all-ones = zero
			return tau::_0(target_type_id);
		} else if (neg_inner.is(tau::bf_f)) {
			// ~zero = all-ones in src_width bits
			src_value = make_bitvector_top_elem(src_width);
		} else if (neg_inner.is_ba_constant()
			&& neg_inner.get_ba_type() > 0
			&& is_bv_type_family<node>(neg_inner.get_ba_type())) {
			// ~{const}: compute bitwise NOT of the inner constant
			src_value = make_bitvector_not(std::get<bv>(neg_inner.get_ba_constant()));
			src_value = normalize_bv(src_value);
		} else {
			return symbol;
		}
	} else {
		// Not a constant - variables require predicate blasting
		return symbol;
	}

	// Perform the cast using CVC5
	bv result_value;
	if (target_width > src_width) {
		// Zero-extend
		result_value = make_bitvector_zero_extend(src_value, target_width - src_width);
	} else if (target_width < src_width) {
		// Truncate (extract lower bits)
		result_value = make_bitvector_extract(src_value, target_width - 1, 0);
	} else {
		// Same width - value stays the same
		result_value = src_value;
	}

	result_value = normalize_bv(result_value);
	typename node::constant v = {result_value};
	auto new_symbol = tree<node>::build_bf_ba_constant(v, target_type_id);
	return new_symbol;
}

// min(a, b), unsigned. Every fold returns one of the two operands: 0 (the
// bottom element) is absorbing and 1 (the all-ones top element) neutral,
// and of two constants the smaller is kept, so no new constant is built.
/** @internal @copydoc term_min @endinternal */
template<NodeType node>
tref term_min(tref symbol) {
	using tau = tree<node>;

	using namespace bv_hooks_detail;
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	auto first = [&symbol]() { return lhs<node>(symbol); };
	auto second = [&symbol]() { return rhs<node>(symbol); };
	// min(0, X) and min(X, 0) are 0; min(1, X) and min(X, 1) are X. Under
	// widening the typed 1 bounds X, and X can be dropped, only when X fits
	// its type.
	if (c1.is(tau::bf_f) || c1.is(tau::bf_t)) {
		if (bv_widening_exceeds_type<node>(second())) return symbol;
		return c1.is(tau::bf_f) ? first() : second();
	}
	if (c2.is(tau::bf_f) || c2.is(tau::bf_t)) {
		if (bv_widening_exceeds_type<node>(first())) return symbol;
		return c2.is(tau::bf_f) ? second() : first();
	}
	// min(X, X) is X
	if (c1 == c2) return first();
	// min({ ... }, { ... })
	if (c1.is_ba_constant() && c2.is_ba_constant()
		&& c1.get_ba_type() > 0 && c2.get_ba_type() == c1.get_ba_type()
		&& is_bv_type_family<node>(c1.get_ba_type())) {
		auto cmp = compare_bv_consts(
			std::get<bv>(c1.get_ba_constant()),
			std::get<bv>(c2.get_ba_constant()));
		if (!cmp) return symbol;
		return *cmp <= 0 ? first() : second();
	}
	return symbol;
}

// max(a, b), unsigned: the dual of term_min above (1 absorbing, 0 neutral).
/** @internal @copydoc term_max @endinternal */
template<NodeType node>
tref term_max(tref symbol) {
	using tau = tree<node>;

	using namespace bv_hooks_detail;
	const tau& c1 = lhs_value<node>(symbol);
	const tau& c2 = rhs_value<node>(symbol);
	auto first = [&symbol]() { return lhs<node>(symbol); };
	auto second = [&symbol]() { return rhs<node>(symbol); };
	// max(1, X) and max(X, 1) are 1, unless X needs more bits than its type
	// under widening
	if (c1.is(tau::bf_t))
		return bv_widening_exceeds_type<node>(second()) ? symbol : first();
	if (c2.is(tau::bf_t))
		return bv_widening_exceeds_type<node>(first()) ? symbol : second();
	// max(0, X) is X and max(X, 0) is X
	if (c1.is(tau::bf_f)) return second();
	if (c2.is(tau::bf_f)) return first();
	// max(X, X) is X
	if (c1 == c2) return first();
	// max({ ... }, { ... })
	if (c1.is_ba_constant() && c2.is_ba_constant()
		&& c1.get_ba_type() > 0 && c2.get_ba_type() == c1.get_ba_type()
		&& is_bv_type_family<node>(c1.get_ba_type())) {
		auto cmp = compare_bv_consts(
			std::get<bv>(c1.get_ba_constant()),
			std::get<bv>(c2.get_ba_constant()));
		if (!cmp) return symbol;
		return *cmp >= 0 ? first() : second();
	}
	return symbol;
}

/** @internal @copydoc simplify_bv_symbol @endinternal */
template <NodeType node_t>
tref simplify_bv_symbol(tref symbol) {
	using tau = tree<node_t>;

	// over float[e,p] every operator is one of the bits or a call
	// (heuristics/float_lowering.h); one the type does not have stays, for
	// the typing to refuse
	if (is_float_call<node_t>(symbol)) return fold_float_call<node_t>(symbol);
	if (is_float_type_family<node_t>(tau::get(symbol).get_ba_type()))
		return lower_float_symbol<node_t>(symbol);
	// over int[n] the operators that read a sign are built with those of
	// bv[n] (heuristics/bv_lowering.h)
	if (tref lowered = lower_int_symbol<node_t>(symbol); lowered != symbol)
		return lowered;
	switch (tau::get(symbol)[0].get_type()) {
		case tau::bf_add: return term_add<node_t>(symbol);
		case tau::bf_sub: return term_sub<node_t>(symbol);
		case tau::bf_mul: return term_mul<node_t>(symbol);
		case tau::bf_div: return term_div<node_t>(symbol);
		case tau::bf_mod: return term_mod<node_t>(symbol);
		case tau::bf_shr: return term_shr<node_t>(symbol);
		case tau::bf_shl: return term_shl<node_t>(symbol);
		case tau::bf_nor: return term_nor<node_t>(symbol);
		case tau::bf_xnor: return term_xnor<node_t>(symbol);
		case tau::bf_nand: return term_nand<node_t>(symbol);
		case tau::bf_min: return term_min<node_t>(symbol);
		case tau::bf_max: return term_max<node_t>(symbol);
		default: return symbol;
	}
}


} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_BA_HOOKS_TMPL_H__
