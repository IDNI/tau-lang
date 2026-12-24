// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "bv_widening.h"               // Only for IDE resolution, not really needed.

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "natural_bits.h"

namespace idni::tau_lang {

// Declared here as well: this header is read ahead of the normal-form
// headers that define it.
template <NodeType node> tref fuse_constants(tref fm);

template <NodeType node>
result<std::optional<size_t>> bv_exact_value_bound(tref bf_node, size_t W);

/**
 * @internal
 * @brief Read a literal shift amount.
 *
 * A literal is a typed bv constant, a typed top element, or the bottom
 * element. The all-ones value of a bv type is canonicalized to the top
 * element `bf_t` at construction time (tests/unit/test_bv_ba_hooks.cpp, "an
 * all-ones literal is the top element"), and zero to `bf_f`, so both are
 * read as the values they stand for: `2^w - 1` for the top's own declared
 * width `w`, and 0. An untyped top carries no width and is no literal.
 *
 * @tparam node Tree node type.
 * @param amount The amount's value node (the child of its `bf` wrapper).
 * @return The amount; `SIZE_MAX` for an amount `size_t` cannot hold, which
 * no width can take; nullopt when the amount is no literal. Returns no
 * value when a typed bv amount's bitwidth cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<std::optional<size_t>> bv_literal_shift_amount(const tree<node>& amount) {
	using tau = tree<node>;
	result<std::optional<size_t>> r;

	if (amount.is(tau::bf_f)) return r.with_value(0);
	const size_t type = amount.get_ba_type();
	if (type == 0 || !is_bv_type_family<node>(type))
		return r.with_value(std::nullopt);
	if (amount.is(tau::bf_t)) {
		TAU_TRY(size_t w, get_bv_width<node>(type));
		if (w >= sizeof(size_t) * 8) return r.with_value(SIZE_MAX);
		return r.with_value((static_cast<size_t>(1) << w) - 1);
	}
	if (!amount.is_ba_constant()) return r.with_value(std::nullopt);
	const auto c = amount.get_ba_constant();
	const bv* value = std::get_if<bv>(&c);
	if (!value || !value->isBitVectorValue()) return r.with_value(std::nullopt);
	const std::string digits = value->getBitVectorValue(10);
	size_t shift = 0;
	const auto [_, ec] = std::from_chars(digits.data(),
		digits.data() + digits.size(), shift);
	return r.with_value(ec == std::errc{} ? shift : SIZE_MAX);
}

/**
 * @internal
 * @brief The value of a closed shift amount.
 *
 * Under widening a constant sum, product or shift left is not folded
 * before the pass (bv_widening_holds_folds), so an amount written
 * `{1} + {1}` stays a sum. When it holds no variable and no operation whose
 * value depends on the width it runs at (`bv_exact_value_bound` bounds
 * it), its value is that of a constant: it is folded at a width that holds
 * it and read as a literal.
 *
 * @tparam node Tree node type.
 * @param amount The amount's `bf` node.
 * @return The value; `SIZE_MAX` for one `size_t` cannot hold, or one whose
 * bound passes the width cap; nullopt when the amount is none of the
 * above. Returns no value when a width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<std::optional<size_t>> bv_closed_shift_amount(tref amount) {
	using tau = tree<node>;
	result<std::optional<size_t>> r;

	const tau& a = tau::get(amount);
	if (a.find_top(is<node, tau::variable>))
		return r.with_value(std::nullopt);
	TAU_TRY(std::optional<size_t> bound,
		bv_exact_value_bound<node>(amount, 0));
	const size_t type = a.get_ba_type();
	if (!bound || type == 0 || !is_bv_type_family<node>(type))
		return r.with_value(std::nullopt);
	// a value of more bits than the cap is past every width
	if (*bound > bv_width_cap()) return r.with_value(SIZE_MAX);
	TAU_TRY(size_t w, get_bv_width<node>(type));
	bv_widening_pass_scope pass;
	tref folded = tau::reget(*bound > w
		? widen_term<node>(amount, w, *bound) : amount);
	return bv_literal_shift_amount<node>(tau::get(folded)[0]);
}

/**
 * @internal
 * @brief Read the shift amount of a `bf_shl` operator node, or `0` when
 * it has no known value.
 *
 * A literal is read as its value (bv_literal_shift_amount), and so is a
 * closed amount (bv_closed_shift_amount). Any other amount, a variable one
 * among them, executes at the width the atom runs at and may wrap there
 * (see the `bf_shl` rule in bv_widening.h), so it reads as `0` growth. An
 * amount `size_t` cannot hold reads as `SIZE_MAX`, which takes every width
 * past the cap: its exact value is past any width the pass can compute at.
 *
 * `op` is the operator node directly under a `bf` wrapper (i.e. `n[0]`
 * for the `bf` node whose operator is `bf_shl`). Its second child (`op[1]`)
 * is itself a `bf` wrapper around the shift-amount operand, and `op[1][0]`
 * drills one level further to the actual leaf/operator -- the same
 * two-level access idiom `term_shl` uses to read its operands
 * (`tau::get(symbol)[0][1][0]`).
 *
 * @tparam node Tree node type.
 * @param op The `bf_shl` operator node (the child of its `bf` wrapper).
 * @return The amount, `SIZE_MAX` for one past `size_t`, or `0` for an
 * amount without a known value. Returns no value when a typed bv amount's
 * bitwidth cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<size_t> bf_shl_shift_amount(const tree<node>& op) {
	result<size_t> r;

	TAU_TRY(std::optional<size_t> literal,
		bv_literal_shift_amount<node>(op[1][0]));
	if (literal) return r.with_value(*literal);
	TAU_TRY(std::optional<size_t> closed,
		bv_closed_shift_amount<node>(op.child(1)));
	return r.with_value(closed.value_or(0));
}

/**
 * @internal
 * @brief Tell whether the amount of a shift left has a known value.
 *
 * Such an amount is a literal or a closed amount, the amounts
 * bf_shl_shift_amount reads, including those it reads as 0 or as
 * `SIZE_MAX`. A shift by it does not depend on the width it runs at:
 * needed_width counts its growth, and a growth past the cap is moved down
 * (bv_move_shift_levels) or stops the pass with the width-cap error. Any
 * other amount (a variable, a term over one, an untyped constant) has no
 * known value.
 *
 * @tparam node Tree node type.
 * @param op The `bf_shl` operator node (the child of its `bf` wrapper).
 * @return `true` iff the amount has a known value. Returns no value when a
 * width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<bool> bf_shl_amount_is_literal(const tree<node>& op) {
	result<bool> r;
	TAU_TRY(std::optional<size_t> literal,
		bv_literal_shift_amount<node>(op[1][0]));
	if (literal) return r.with_value(true);
	TAU_TRY(std::optional<size_t> closed,
		bv_closed_shift_amount<node>(op.child(1)));
	return r.with_value(closed.has_value());
}

/// The type of the operator @p op, or that of its first operand when @p op was
/// built without one.
template <NodeType node>
size_t bv_operator_type(const tree<node>& op) {
	const size_t type = op.get_ba_type();
	return type || !op.has_child() ? type : op.first_tree().get_ba_type();
}

/** @internal @copydoc bv_keeps_own_width @endinternal */
template <NodeType node>
bool bv_keeps_own_width(const tree<node>& op) {
	using tau = tree<node>;
	switch (op.value.nt) {
	case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
	case tau::bf_div: case tau::bf_mod: case tau::bf_shl:
	case tau::bf_shr: case tau::bf_min: case tau::bf_max:
	case tau::bf_and: case tau::bf_or: case tau::bf_xor:
	case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor:
	case tau::bf_neg: break;
	default: return false;
	}
	const size_t type = bv_operator_type<node>(op);
	return type && (op.value.ext != 0 || is_int_type_family<node>(type)
		|| is_float_type_family<node>(type));
}

template <NodeType node>
result<size_t> needed_width(tref bf_node, size_t base_w, size_t& maxW) {
	using tau = tree<node>;
	result<size_t> r;

	const tau& n = tau::get(bf_node);
	DBG(assert(n.is(tau::bf));)
	// bf -> op (bf_add/bf_mul/.../variable/ba_constant/...); each operand of
	// a binary/unary op is itself a `bf` wrapper, so recursion is over
	// `op.child(i)` (see term_add's `tau::get(symbol)[0][0]`,
	// bv_ba_hooks.tmpl.h:29-30, for the same one-level-under-`bf` access).
	const tau& op = n[0];

	auto rec = [&](size_t i) -> result<size_t> {
		return needed_width<node>(op.child(i), base_w, maxW);
	};
	// a width past size_t (a shift by an amount past it) stays past it
	auto plus = [](size_t a, size_t b) {
		return a > SIZE_MAX - b ? SIZE_MAX : a + b;
	};

	size_t w = 0;
	if (bv_keeps_own_width<node>(op)) {
		TAU_TRY(w, get_bv_width<node>(bv_operator_type<node>(op)));
		maxW = std::max(maxW, w);
		return r.with_value(w);
	}
	switch (op.value.nt) {
	// Leaves: contribute the caller-supplied base width. Deliberately does
	// not consult get_ba_type() here -- callers of needed_width may parse
	// without type inference and pass base_w explicitly (see bv_widening.h).
	case tau::variable:
	case tau::ba_constant:
	case tau::bf_t:
	case tau::bf_f:
		w = base_w;
		break;
	// Transparent wrapper: "(" bf ")" contributes its inner width unchanged.
	case tau::bf_parenthesis: {
		TAU_TRY(size_t inner, rec(0));
		if (inner == 0) return r.with_value(0);
		w = inner;
		break;
	}
	// Boundary: the cast's own target width, regardless of its operand.
	// The target type id is attached directly to the bf_cast node at
	// parse-to-tree time (tau_tree_from_parser.tmpl.h, case bf_cast), so no
	// type inference is required to read it here. A cast to a non-bv-family
	// (or untyped) target has no width to contribute, so it is treated as
	// opaque -- the same explicit guard is_side_saturated_at's operator
	// branch applies before its own get_bv_width call.
	case tau::bf_cast: {
		const size_t cast_type = op.get_ba_type();
		if (cast_type == 0 || !is_bv_type_family<node>(cast_type)) return r.with_value(0);
		TAU_TRY(w, get_bv_width<node>(cast_type));
		break;
	}
	case tau::bf_add: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = plus(std::max(l, rhs), 1);
		break;
	}
	case tau::bf_sub: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = std::max(l, rhs);
		break;
	}
	case tau::bf_mul: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = plus(l, rhs);
		break;
	}
	case tau::bf_div:
	case tau::bf_mod: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = l; // keep the dividend's width; result magnitude is bounded by it
		break;
	}
	case tau::bf_min:
	case tau::bf_max:
	case tau::bf_and:
	case tau::bf_or:
	case tau::bf_xor:
	case tau::bf_nand:
	case tau::bf_nor:
	case tau::bf_xnor: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = std::max(l, rhs);
		break;
	}
	case tau::bf_neg: {
		TAU_TRY(size_t l, rec(0));
		if (l == 0) return r.with_value(0);
		w = l; // complement runs at the operand's own width
		break;
	}
	case tau::bf_shr: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		w = l; // a right shift never grows the needed width
		break;
	}
	case tau::bf_shl: {
		TAU_TRY(size_t l, rec(0));
		TAU_TRY(size_t rhs, rec(1));
		if (l == 0 || rhs == 0) return r.with_value(0);
		// 0 when the amount has no known value
		TAU_TRY(size_t shift, bf_shl_shift_amount<node>(op));
		w = plus(l, shift);
		break;
	}
	default:
		return r.with_value(0); // opaque subterm (bf_ref, capture, ...): caller skips the atom
	}
	maxW = std::max(maxW, w);
	return r.with_value(w);
}

struct bv_width_dependence;
template <NodeType node>
result<bv_width_dependence> bv_width_dependence_of(tref bf_node);

template <NodeType node>
bool bv_widening_exceeds_type(tref bf) {
	using tau = tree<node>;
	if (!bv_widening_holds_folds()) return false;
	const size_t type = tau::get(bf).get_ba_type();
	if (type == 0 || !is_bv_type_family<node>(type)) return false;
	auto width = get_bv_width<node>(type);
	// a width that cannot be read is reported where the term is solved
	if (!width.has_value()) return false;
	size_t widest = 0;
	auto needed = needed_width<node>(bf, width.value(), widest);
	if (!needed.has_value()) return false;
	if (needed.value() == 0 || widest > width.value()) return true;
	// A complement and a subtraction below 0 use every bit of the width the
	// atom is computed at, whatever they count for in it.
	auto found = bv_width_dependence_of<node>(bf);
	return found.has_value() && (found.value().fill || found.value().shift);
}

/**
 * @internal
 * @brief Rebuild one operator node with (already widened) children, typed
 * at the wide width, under a fresh `bf` wrapper.
 *
 * Handles a `bf_parenthesis`/`bf_neg`-style single-child wrapper when
 * `r == nullptr`. The result has exactly the shape `build_bf_min` (etc.)
 * produce, except typed at `wide_tid` via `tree<node>::get_typed`. Wrapping in `bf`
 * triggers the ordinary construction-time hooks (constant folding etc.)
 * exactly as any other `bf` node construction would.
 *
 * @tparam node Tree node type.
 * @param nt The operator's nonterminal (`bf_add`, `bf_neg`, ...).
 * @param l The widened first operand (a `bf` node).
 * @param r The widened second operand, or `nullptr` for a single-child operator.
 * @param wide_tid The `bv[W]` type id to attach to the rebuilt operator.
 * @return The new `bf` node.
 * @endinternal
 */
template <NodeType node>
tref rebuild_bf_op(typename node::type nt, tref l, tref r, size_t wide_tid) {
	using tau = tree<node>;

	if (r == nullptr)
		return tau::get(tau::bf, tau::get_typed(nt, l, wide_tid));
	return tau::get(tau::bf, tau::get_typed(nt, l, r, wide_tid));
}

/**
 * @internal
 * @brief Whether the value of a term, computed at the atom's width, can pass
 * the largest value of the width `needed_width` gives it.
 *
 * A complement and a subtraction below 0 fill the atom's width, and a shift by
 * a variable amount grows up to it. A quotient, a remainder and a right shift
 * are no larger than their first operand, a minimum and a conjunction no
 * larger than either operand. A cast is a boundary, and so is an operator that
 * keeps its own width (`bv_keeps_own_width`).
 *
 * @tparam node Tree node type.
 * @param bf_node A term `needed_width` gives a width other than 0.
 * @return `true` also where the amount of a shift cannot be read.
 * @endinternal
 */
template <NodeType node>
bool bv_value_can_pass_width(tref bf_node) {
	using tau = tree<node>;
	const tau& op = tau::get(bf_node)[0];
	auto operand = [&op](size_t i) {
		return bv_value_can_pass_width<node>(op.child(i));
	};
	if (bv_keeps_own_width<node>(op)) return false;
	switch (op.value.nt) {
	case tau::variable:
	case tau::ba_constant:
	case tau::bf_t:
	case tau::bf_f:
	case tau::bf_cast:
		return false;
	case tau::bf_sub:
	case tau::bf_neg:
	case tau::bf_nand:
	case tau::bf_nor:
	case tau::bf_xnor:
		return true;
	case tau::bf_shl: {
		auto known = bf_shl_amount_is_literal<node>(op);
		return !known.has_value() || !known.value() || operand(0);
	}
	case tau::bf_parenthesis:
	case tau::bf_div:
	case tau::bf_mod:
	case tau::bf_shr:
		return operand(0);
	case tau::bf_min:
	case tau::bf_and:
		return operand(0) && operand(1);
	default:
		return operand(0) || operand(1);
	}
}

template <NodeType node>
tref widen_term(tref bf_node, size_t base_w, size_t W) {
	using tau = tree<node>;

	if (W == base_w) return bf_node;
	const tau& op = tau::get(bf_node)[0];
	const size_t wide_tid = bv_type_id<node>(W);
	// a value of its own width, as a cast is
	if (bv_keeps_own_width<node>(op))
		return build_bf_cast<node>(bf_node, wide_tid);
	switch (op.value.nt) {
	// Leaves and user-cast boundaries: wrap the *whole* incoming bf_node
	// (cast included, for bf_cast -- its own operand is left untouched and
	// keeps computing exactly as in the default mode, at its own widths)
	// in one more, outer cast.
	case tau::variable:
	case tau::ba_constant:
	case tau::bf_t:
	case tau::bf_f:
	case tau::bf_cast:
		return build_bf_cast<node>(bf_node, wide_tid);
	// Every other operator (bf_add/sub/mul/div/mod/min/max/and/or/xor/
	// nand/nor/xnor/neg/shl/shr, and the purely transparent
	// bf_parenthesis wrapper, which needs no special case since it has
	// one child just like bf_neg) is rebuilt with widened children and
	// retyped bv[W]. No interior truncations anywhere:
	// bitwise ops and both shift operands run at W like everything else.
	default: {
		tref l = widen_term<node>(op.child(0), base_w, W);
		tref r = (op.children_size() > 1)
			? widen_term<node>(op.child(1), base_w, W) : nullptr;
		// op.value.nt is the raw size_t bitfield (tau_tree.h: `const T nt :
		// nt_bits`); get_type() is the proper accessor that static_casts it
		// to node::type (tau_tree.tmpl.h) -- required here since
		// rebuild_bf_op's first parameter is strongly typed, and an
		// unscoped enum only converts implicitly *to* an integral type,
		// never the other way around.
		tref rebuilt = rebuild_bf_op<node>(op.get_type(), l, r, wide_tid);
		if (!op.is(tau::bf_div)) return rebuilt;
		// A quotient by 0 is the largest value of the dividend's width
		// (needed_width gives `a / b` that width): at W it would be all
		// ones of W. Every other quotient is exact.
		size_t widest = 0;
		auto dividend = needed_width<node>(op.child(0), base_w, widest);
		if (!dividend.has_value() || dividend.value() == 0
				|| dividend.value() >= W)
			return rebuilt;
		const size_t width = dividend.value();
		typename node::constant top = { normalize_bv(
			make_bitvector_zero_extend(make_bitvector_top_elem(width),
				W - width)) };
		tref largest = tau::build_bf_ba_constant(top, wide_tid);
		if (!bv_value_can_pass_width<node>(op.child(0)))
			return rebuild_bf_op<node>(tau::bf_min, rebuilt, largest,
				wide_tid);
		// Here a quotient by another divisor can be larger, as `x' / {1}`
		// is. `b / b` is 1, and all ones for b = 0, so the mask
		// `largest | (b / b)'` is all ones, and `largest` for b = 0.
		tref by_itself = rebuild_bf_op<node>(tau::bf_div, r, r, wide_tid);
		return rebuild_bf_op<node>(tau::bf_and, rebuilt,
			rebuild_bf_op<node>(tau::bf_or, largest,
				rebuild_bf_op<node>(tau::bf_neg, by_itself, nullptr,
					wide_tid), wide_tid), wide_tid);
	}
	}
}

/**
 * @internal
 * @brief Tell whether an atom side is bare storage (a `variable`, possibly
 * parenthesised).
 *
 * A `variable` covers io_vars and uninterpreted constants alike (see
 * the `variable` rule of parser/tau.tgf, `variable => (uconst | io_var | var_name) [
 * member_path ] [ typed ]` -- so no separate uconst check is needed),
 * possibly under one or more transparent `bf_parenthesis` wrappers. A
 * user-cast side (`bf_cast`) is deliberately NOT bare storage: a cast is
 * an independent sub-computation boundary, not the
 * declared storage target itself.
 *
 * @tparam node Tree node type.
 * @param side A `bf` side of a `bf_eq`/`bf_neq` atom.
 * @return `true` iff the side is a `variable` under zero or more `bf_parenthesis` wrappers.
 * @endinternal
 */
template <NodeType node>
bool is_bare_storage_side(tref side) {
	using tau = tree<node>;

	tref cur = side;
	for (;;) {
		const tau& op = tau::get(cur)[0];
		if (op.value.nt != tau::bf_parenthesis)
			return op.value.nt == tau::variable;
		cur = op.child(0);
	}
}

/**
 * @internal
 * @brief Width of a `bf_cast` node's operand, or `0` when it cannot be
 * determined.
 *
 * The width is unknown for an untyped operand (e.g. a tree parsed with
 * inference off) or a non-bv-family one. Reads the operand's own `bf` wrapper first
 * and falls back to the node underneath it, the same source-width lookup
 * `term_cast` (bv_ba_hooks.tmpl.h) itself performs.
 *
 * @tparam node Tree node type.
 * @param cast_op The `bf_cast` operator node.
 * @return The operand's bv width, or `0` for an untyped or non-bv operand.
 * Returns no value when a bv-family operand's bitwidth cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<size_t> bf_cast_operand_width(const tree<node>& cast_op) {
	using tau = tree<node>;

	tref operand = cast_op.child(0);
	size_t t = tau::get(operand).get_ba_type();
	if (t == 0) t = tau::get(operand)[0].get_ba_type();
	if (t == 0 || !is_bv_type_family<node>(t)) { result<size_t> r; return r.with_value(0); }
	return get_bv_width<node>(t);
}

/**
 * @internal
 * @brief Tell whether an atom side is already uniformly expressed at width
 * `W` (the idempotency guard's per-side check).
 *
 * "Uniformly expressed at `W`" means: every
 * operator node on the way down is typed `bv[W]`, and every leaf either is
 * wrapped in a `(bv[W])` cast or is itself a constant already typed
 * `bv[W]` -- i.e. exactly the shape `widen_term(..., W)` produces for the
 * "extend-all-sides" atom rules (comparisons, `bf_interval`, both-compound
 * equality). `saw_widening_cast` is an in/out accumulator set to `true` as
 * soon as a `(bv[W])` cast over a *strictly narrower* operand is seen
 * anywhere; the caller requires it (see widen_atom) before accepting
 * saturation.
 *
 * This is the idempotency guard for the extend-all-sides atom shapes (see
 * widen_atom's doc comment): it is checked BEFORE needed_width ever runs
 * again, specifically because needed_width's bf_cast-boundary rule
 * cannot distinguish "a genuinely wide value" from "a
 * zero-extended narrower one" -- re-running it on an already-widened,
 * non-truncated comparison would blindly re-sum already-wide cast-boundary
 * widths (e.g. a bf_mul of two already-(bv[W])-cast operands recomputes to
 * W+W, not W) and inflate without bound under repeated application. The
 * truncating-assignment shape never satisfies this check (its untouched
 * bare side is a `variable`, which is never saturated), which is correct:
 * that shape's idempotency is already handled correctly by needed_width's
 * own recomputation (the outer truncating cast is itself a boundary
 * matching base_w, so W == base_w naturally on a second call) -- see the
 * "idempotent (assignment shape)" test in
 * boolean_algebras/bv/tests/test_bv_widening.cpp.
 *
 * Per node kind:
 *
 *  - `variable` -> never saturated. widen_term always wraps a variable
 *    leaf in a `(bv[W])` cast, and (unlike a constant, below) that cast
 *    survives construction, so a bare variable under an operator can only
 *    mean this side was never elaborated.
 *  - `ba_constant` / `bf_t` / `bf_f` -> saturated iff the leaf's OWN type
 *    is bv-family of width exactly `W`. A constant leaf's `(bv[W])` cast
 *    does NOT survive: `term_cast` (bv_ba_hooks.tmpl.h) folds
 *    any cast of a constant / top / bottom element into a bare, retyped
 *    constant at construction time. Returning `false` here unconditionally
 *    would make every widened atom with a folded constant leaf --
 *    `i1*i2 <= {200}`, `x << {3}`, ... -- fail the guard on re-entry and
 *    re-widen without bound, up to the widest-type cap (`bv_width_cap`). Re-entry is
 *    routine (normalize_non_temp runs inside is_tau_formula_sat, solve()
 *    and the fixpoint loops).
 *  - `bf_cast` -> saturated iff its own declared target is exactly `W`.
 *    Its operand is not inspected for saturation, mirroring widen_term's
 *    own treatment of casts as opaque boundaries; its *width* is read only
 *    to decide whether this is a widening cast (see below).
 *  - an operator that keeps its own width (`bv_keeps_own_width`) ->
 *    saturated iff that width is `W`. It shows no widening.
 *  - any other operator -> saturated iff it is itself typed `bv[W]` and
 *    every child is (recursively) saturated at `W`.
 *
 * Why the extra `saw_widening_cast` requirement -- the false-positive
 * direction. Constant leaves alone are far too weak a signal: a fresh,
 * never-widened `{16}:bv[8] * {16}:bv[8] <= {10}:bv[8]` is uniformly typed
 * bv[8] with three constant leaves, so leaf-saturation alone would skip it
 * and lose the mode entirely. Requiring at least one `(bv[W])` cast over a
 * strictly narrower operand pins the pass's own signature, and it is
 * *always* present whenever skipping would actually matter:
 *
 *  (1) Re-widening only ever escalates when the tree still contains a
 *      GROWING operator (`bf_add`, `bf_mul`, a constant-amount `bf_shl`);
 *      every other operator's rule returns at most its widest child, so
 *      needed_width recomputes exactly `W` and widen_atom's own
 *      `W == base_w` check already returns the atom unchanged.
 *  (2) A growing operator whose operands are all constants folds away
 *      when the pass rebuilds it (`term_add`/`term_mul`/`term_shl` fold
 *      constant pairs inside the pass, and at `W` the exact result fits by
 *      construction, so the overflow fit-gate never keeps it symbolic). Its
 *      operands may stay non-constant without a variable: a subtraction
 *      below 0, which no fold takes, in `({1} - {2}) + {1}`. Such a side
 *      is left under a cast to its width (keep_bv_side_widths), which this
 *      guard does not read past. So a surviving growing operator outside a
 *      cast has a non-constant leaf under it.
 *  (3) That leaf is a `(bv[W])` cast over a variable of the atom's own
 *      pre-widening base width, or over a user cast of declared width
 *      `wu`. In both cases the operand's width is strictly below `W`:
 *      widen_term ran with `W > base_w`, and for any growing operator
 *      `needed(op) > needed(child)` (add: `max+1`; mul: `l+r` with both
 *      >= 1; shl: `l+k` with `k >= 1`), while `W` is the maximum over all
 *      nodes -- so every leaf under a growing operator contributed
 *      strictly less than `W`.
 *
 * A user can write that shape too: every operator typed `bv[W]`, every
 * leaf a `bv[W]` constant or a cast from something narrower to `bv[W]`.
 * Nothing in the tree records who built a cast, so the shape alone is no
 * evidence that the pass chose `W`, and `W` may be too narrow for the
 * atom's exact reading: in
 * `((bv[3]) y:bv[1] + (bv[3]) y:bv[1]) = ((bv[3]) x:bv[2] << (bv[3]) x:bv[2])`
 * the sum of two three-bit values needs four bits, at which the shift by
 * a variable amount then runs (for x = 2, y = 0: 0 = 8, where three bits
 * give 0 = 0). widen_atom therefore also asks `bv_exact_value_bound` that
 * `W` holds every value of every side exactly -- which the pass's own
 * output always does, and then computing the atom at `W` is its exact
 * reading. A user atom of the shape that fails that is widened as
 * written; one that passes it, e.g.
 * `(bv[16]) x:bv[8] * (bv[16]) y:bv[8] <= {200}:bv[16]`, is left alone,
 * which changes no value. Same-width user casts
 * (`(bv[8]) x:bv[8] * (bv[8]) y:bv[8] <= {200}:bv[8]`) have no cast over a
 * narrower operand, are never accepted here, and widen to W = 16 as the
 * mode requires. Nor does any of this affect the common width-pinning
 * idiom `(bv[8]) (x:bv[8] * {255}:bv[8])' <= {200}:bv[8]`: there
 * `W == base_w`, so the guard firing or not makes no difference --
 * needed_width's own `W == base_w` path returns the atom unchanged either
 * way.
 *
 * @tparam node Tree node type.
 * @param side A `bf` side of the atom under test.
 * @param W The atom's own current width.
 * @param saw_widening_cast [in,out] Set to `true` once a `(bv[W])` cast over a
 * strictly narrower operand is seen; the caller requires it before accepting
 * saturation.
 * @return `true` iff every operator on the side is typed `bv[W]` and every
 * leaf is either a `(bv[W])` cast or a constant already typed `bv[W]`.
 * @endinternal
 */
template <NodeType node>
result<bool> is_side_saturated_at(tref side, size_t W, bool& saw_widening_cast) {
	using tau = tree<node>;
	result<bool> r;

	const tau& op = tau::get(side)[0];
	if (bv_keeps_own_width<node>(op)) {
		TAU_TRY(size_t own, get_bv_width<node>(bv_operator_type<node>(op)));
		return r.with_value(own == W);
	}
	switch (op.value.nt) {
	case tau::bf_parenthesis:
		return is_side_saturated_at<node>(op.child(0), W,
			saw_widening_cast);
	case tau::bf_cast: {
		const size_t cast_type = op.get_ba_type();
		if (cast_type == 0 || !is_bv_type_family<node>(cast_type))
			return r.with_value(false);
		TAU_TRY(size_t cast_width, get_bv_width<node>(cast_type));
		if (cast_width != W) return r.with_value(false);
		// An operand of unknown width (0, from a tree never run through
		// type inference) counts as narrower: erring towards "already
		// widened" keeps the pass terminating, which is the stronger
		// safety property here -- escalation ends only at the
		// widest-type cap.
		TAU_TRY(size_t operand_width, bf_cast_operand_width<node>(op));
		if (operand_width < W) saw_widening_cast = true;
		return r.with_value(true);
	}
	case tau::variable:
		return r.with_value(false); // a bare, uncast variable is never "already widened"
	case tau::ba_constant:
	case tau::bf_t:
	case tau::bf_f: {
		// A constant leaf keeps no cast (term_cast folds it away), so
		// its own declared width is the only evidence available.
		const size_t leaf_type = op.get_ba_type();
		if (leaf_type == 0 || !is_bv_type_family<node>(leaf_type))
			return r.with_value(false);
		TAU_TRY(size_t w, get_bv_width<node>(leaf_type));
		return r.with_value(w == W);
	}
	default: {
		// An opaque subterm (bf_ref, capture, ...) has ba_type 0 (or, in
		// principle, some non-bv type); guard explicitly rather than relying
		// on op.get_ba_type() happening to equal W (it can't, since W is
		// always a bv-family width here).
		const size_t op_type = op.get_ba_type();
		if (op_type == 0 || !is_bv_type_family<node>(op_type)) return r.with_value(false);
		TAU_TRY(size_t w, get_bv_width<node>(op_type));
		if (w != W) return r.with_value(false);
		TAU_TRY(bool left_saturated, is_side_saturated_at<node>(op.child(0), W, saw_widening_cast));
		if (!left_saturated) return r.with_value(false);
		if (op.children_size() > 1) {
			TAU_TRY(bool right_saturated, is_side_saturated_at<node>(op.child(1), W,
				saw_widening_cast));
			if (!right_saturated) return r.with_value(false);
		}
		return r.with_value(true);
	}
	}
}

/**
 * @internal
 * @brief Bound the bits the value of an atom side uses, when computing the
 * side at any width at least that bound gives its exact value.
 *
 * widen_atom's idempotency guard takes an atom of the widened shape
 * (`is_side_saturated_at`) as widened only when every side has a bound no
 * larger than the atom's width `W`: then computing the atom at `W` is its
 * exact reading. The pass's own output always has such a bound, since it
 * was elaborated at the width needed_width gives the operands the casts
 * wrap, and a side the pass leaves width-dependent is under a cast
 * (`keep_bv_side_widths`). A user atom of the same shape need not have
 * one: the shape is no evidence that the pass chose `W`.
 *
 * A cast is a boundary: its value is below 2^min(operand width, cast
 * width); an operand of unknown width (a tree never run through type
 * inference) counts at the cast's width. An operator that keeps its own
 * width counts at it (`bv_keeps_own_width`). A constant counts the bits of
 * its value, a bare variable `W`. Above them, `bf_add`, `bf_mul` and a
 * shift by a literal amount grow as in needed_width (a product with a power
 * of two as the shift it stands for), and `bf_shr`,
 * `bf_mod`, `bf_min`, `bf_max`, `bf_and`, `bf_or` and `bf_xor` never
 * exceed their widest operand. The operations whose value depends on the
 * width they run at (`bv_width_dependence`: a shift by a variable amount,
 * `bf_sub`, `bf_div`, a complement) have no bound outside a cast, nor has
 * a subterm the pass does not see through.
 *
 * @tparam node Tree node type.
 * @param bf_node A `bf` side of an atom, or a subterm of one.
 * @param W The atom's width.
 * @return The bound, or `std::nullopt` for none. Returns no value when a
 * width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<std::optional<size_t>> bv_exact_value_bound(tref bf_node, size_t W) {
	using tau = tree<node>;
	using bound = std::optional<size_t>;
	result<bound> r;

	const tau& op = tau::get(bf_node)[0];
	auto add = [](size_t a, size_t b) {
		return a > SIZE_MAX - b ? SIZE_MAX : a + b;
	};
	if (bv_keeps_own_width<node>(op)) {
		TAU_TRY(size_t own, get_bv_width<node>(bv_operator_type<node>(op)));
		return r.with_value(own);
	}
	switch (op.value.nt) {
	case tau::bf_parenthesis:
		return bv_exact_value_bound<node>(op.child(0), W);
	case tau::variable:
		return r.with_value(W);
	case tau::bf_f:
		return r.with_value(0);
	case tau::bf_t:
	case tau::ba_constant: {
		const size_t type = op.get_ba_type();
		if (type == 0 || !is_bv_type_family<node>(type))
			return r.with_value(std::nullopt);
		TAU_TRY(size_t w, get_bv_width<node>(type));
		if (op.is(tau::bf_t)) return r.with_value(w);
		const auto c = op.get_ba_constant();
		const bv* value = std::get_if<bv>(&c);
		if (!value || !value->isBitVectorValue()) return r.with_value(w);
		const std::string bits = value->getBitVectorValue(2);
		const size_t first = bits.find('1');
		return r.with_value(first == std::string::npos
			? 0 : bits.size() - first);
	}
	case tau::bf_cast: {
		const size_t type = op.get_ba_type();
		if (type == 0 || !is_bv_type_family<node>(type))
			return r.with_value(std::nullopt);
		TAU_TRY(size_t cast_width, get_bv_width<node>(type));
		TAU_TRY(size_t operand_width, bf_cast_operand_width<node>(op));
		return r.with_value(operand_width == 0 ? cast_width
			: std::min(operand_width, cast_width));
	}
	case tau::bf_add:
	case tau::bf_mul:
	case tau::bf_shl:
	case tau::bf_shr:
	case tau::bf_mod:
	case tau::bf_min:
	case tau::bf_max:
	case tau::bf_and:
	case tau::bf_or:
	case tau::bf_xor: {
		TAU_TRY(bound l, bv_exact_value_bound<node>(op.child(0), W));
		TAU_TRY(bound rhs, bv_exact_value_bound<node>(op.child(1), W));
		if (!l || !rhs) return r.with_value(std::nullopt);
		switch (op.value.nt) {
		case tau::bf_add:
			return r.with_value(add(std::max(*l, *rhs), 1));
		case tau::bf_mul: {
			// 2^k times a value of b bits has b + k bits
			auto power = [](const tau& t) {
				if (!t.is(tau::ba_constant)) return false;
				const auto c = t.get_ba_constant();
				const bv* v = std::get_if<bv>(&c);
				return v && v->isBitVectorValue()
					&& std::ranges::count(v->getBitVectorValue(2),
						'1') == 1;
			};
			return r.with_value(add(*l, *rhs)
				- (power(op[0][0]) || power(op[1][0]) ? 1 : 0));
		}
		case tau::bf_shl: {
			// a variable amount: the shift runs at the width it is given
			TAU_TRY(bool known, bf_shl_amount_is_literal<node>(op));
			if (!known) return r.with_value(std::nullopt);
			TAU_TRY(size_t shift, bf_shl_shift_amount<node>(op));
			return r.with_value(add(*l, shift));
		}
		case tau::bf_shr:
		case tau::bf_mod:
			return r.with_value(*l);
		default:
			return r.with_value(std::max(*l, *rhs));
		}
	}
	default:
		// bf_sub, bf_div, a complement, or an opaque subterm
		return r.with_value(std::nullopt);
	}
}

/**
 * @internal
 * @brief Whether the equation @p l = @p rhs, computed at the width @p W, is
 * the one of the numbers.
 *
 * A normal form moves summands to the other side: `x + y = z + 255` becomes
 * `z = x + y - 255`, whose right side has no bound of its own
 * (bv_exact_value_bound), as it can go below 0. With the subtracted
 * summands of each side counted on the other, both sides are sums; where each
 * is below 2^W, the two are equal modulo 2^W, and modulo any greater power,
 * exactly when they are equal.
 *
 * @tparam node Tree node type.
 * @param l One side of a `bf_eq` or `bf_neq` atom.
 * @param rhs The other side.
 * @param W The atom's width.
 * @return `true` when both sums have a bound no larger than @p W. Returns no
 * value when a width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<bool> bv_equation_is_exact(tref l, tref rhs, size_t W) {
	using tau = tree<node>;
	result<bool> r;
	std::optional<size_t> total[2];
	std::vector<std::pair<tref, bool>> todo{ { l, true }, { rhs, false } };
	while (!todo.empty()) {
		const auto [t, left] = todo.back();
		todo.pop_back();
		const tau& op = tau::get(t)[0];
		if (op.is(tau::bf_parenthesis) || (!bv_keeps_own_width<node>(op)
			&& (op.is(tau::bf_add) || op.is(tau::bf_sub))))
		{
			for (size_t i = 0; i < op.children_size(); ++i)
				todo.push_back({ op.child(i),
					i && op.is(tau::bf_sub) ? !left : left });
			continue;
		}
		TAU_TRY(std::optional<size_t> bound,
			bv_exact_value_bound<node>(t, W));
		if (!bound || *bound > W) return r.with_value(false);
		auto& sum = total[left];
		sum = sum ? std::max(*sum, *bound) + 1 : *bound;
		if (*sum > W) return r.with_value(false);
	}
	return r.with_value(true);
}

/**
 * @internal
 * @brief Read a literal shift amount as the number it is, of any size.
 *
 * The literals are those bv_literal_shift_amount reads, which stops at
 * `size_t`.
 *
 * @tparam node Tree node type.
 * @param amount The amount's value node (the child of its `bf` wrapper).
 * @return The amount; nullopt when it is no literal. Returns no value when
 * a typed bv amount's bitwidth cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<std::optional<natural_bits::natural>> bv_literal_shift_level(
	const tree<node>& amount)
{
	using tau = tree<node>;
	result<std::optional<natural_bits::natural>> r;

	if (amount.is(tau::bf_f)) return r.with_value(natural_bits::natural{});
	const size_t type = amount.get_ba_type();
	if (type == 0 || !is_bv_type_family<node>(type))
		return r.with_value(std::nullopt);
	if (amount.is(tau::bf_t)) {
		TAU_TRY(size_t w, get_bv_width<node>(type));
		return r.with_value(natural_bits::all_ones(w));
	}
	if (!amount.is_ba_constant()) return r.with_value(std::nullopt);
	const auto c = amount.get_ba_constant();
	const bv* value = std::get_if<bv>(&c);
	if (!value || !value->isBitVectorValue()) return r.with_value(std::nullopt);
	return r.with_value(natural_bits::trimmed(value->getBitVectorValue(2)));
}

/// The new level of each shift amount the digit argument moves.
using bv_moved_levels = std::map<natural_bits::natural, size_t,
	natural_bits::order>;

/**
 * @internal
 * @brief Rebuild the sums, products and parentheses of an atom side, with
 * the amount of each shift among them that @p moved moves replaced by its
 * new level, of the same type.
 *
 * @tparam node Tree node type.
 * @param t A `bf` side of an atom, or a subterm of one.
 * @param moved The moved levels (bv_move_shift_levels).
 * @return The side. Returns no value when a width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<tref> bv_moved_side(tref t, const bv_moved_levels& moved) {
	using tau = tree<node>;
	result<tref> r;

	const tau& b = tau::get(t);
	const tau& op = b[0];
	if (bv_keeps_own_width<node>(op)) return r.with_value(t);
	if (op.is(tau::bf_add) || op.is(tau::bf_mul)
		|| op.is(tau::bf_parenthesis))
	{
		trefs ch;
		for (size_t i = 0; i < op.children_size(); ++i) {
			TAU_TRY(tref c, bv_moved_side<node>(op.child(i), moved));
			ch.push_back(c);
		}
		return r.with_value(tau::get(b.value, tau::get(op.value, ch)));
	}
	if (!op.is(tau::bf_shl)) return r.with_value(t);
	TAU_TRY(std::optional<natural_bits::natural> k,
		bv_literal_shift_level<node>(op[1][0]));
	if (!k) return r.with_value(t);
	const auto m = moved.find(*k);
	if (m == moved.end()) return r.with_value(t);
	// the new level is below the old one, so the amount's type holds it
	const size_t type = op[1][0].get_ba_type();
	TAU_TRY(size_t w, get_bv_width<node>(type));
	typename node::constant amount = { normalize_bv(make_bitvector_value(w,
		static_cast<uint64_t>(m->second))) };
	return r.with_value(tau::get(b.value, tau::get(op.value, op.child(0),
		tau::build_bf_ba_constant(amount, type))));
}

/**
 * @internal
 * @brief The atom with the amounts of its shifts by literal amounts moved
 * down, when that keeps what it says: the digit argument, for an atom
 * whose exact width is past the cap.
 *
 * An exact shift by a literal amount `k` is `k` bits wider than its
 * operand, and `k` can be past every width. When every side has a
 * bv_exact_value_bound, no side depends on the width it runs at: each is
 * the natural number it denotes, which the widened atom compares exactly,
 * or, for an equality with one bare side (widen_atom, step 4), modulo
 * `2^base_w`.
 *
 * Each side is read as a sum of summands, through `+` and parentheses; a
 * `0` is no summand, and an operator that keeps its own width
 * (`bv_keeps_own_width`) is one summand or factor. A product, through `*` and
 * parentheses, of factors
 * one of which is a shift `u << k` by a literal amount is at level `k`,
 * with the coefficient `u` times the other factors; any other summand is
 * at level 0. With `w` the bits of the widest coefficient, summand at
 * level 0 and value of `bv[base_w]`, and `n` the most summands on a side,
 * levels `G = w + n + 2` or more apart split each side into the digits of
 * a mixed radix, compared from the top, so moving every such gap down to
 * `G` keeps every comparison of the sides (natural_bits::moved_levels). A
 * level that moves is `G` or more before and after the move, past
 * `base_w`, so its summands are 0 modulo `2^base_w` both times.
 *
 * A shift by a moved level is never inside a coefficient or a summand at
 * level 0: its bound would be past `G`. Only the shifts of the summands
 * are rebuilt, with the hooks off, so that no fold runs at `base_w`: the
 * pass rebuilds the moved atom at the width it then needs, where every
 * fold is exact.
 *
 * @tparam node Tree node type.
 * @param atom The atom (see widen_atom).
 * @param nsides Its number of sides.
 * @param base_w Its width.
 * @return The moved atom; nullopt when no amount moves. Returns no value
 * when a width cannot be looked up.
 * @endinternal
 */
template <NodeType node>
result<std::optional<tref>> bv_move_shift_levels(tref atom, size_t nsides,
	size_t base_w)
{
	using tau = tree<node>;
	using natural = natural_bits::natural;
	result<std::optional<tref>> r;

	const tau& n = tau::get(atom);
	auto add = [](size_t a, size_t b) {
		return a > SIZE_MAX - b ? SIZE_MAX : a + b;
	};
	size_t widest = base_w, most_on_a_side = 1;
	std::set<natural, natural_bits::order> levels;
	for (size_t i = 0; i < nsides; ++i) {
		size_t count = 0;
		std::vector<tref> todo{ n.child(i) };
		while (!todo.empty()) {
			tref t = todo.back();
			todo.pop_back();
			const tau& op = tau::get(t)[0];
			if (op.is(tau::bf_parenthesis) || (op.is(tau::bf_add)
				&& !bv_keeps_own_width<node>(op)))
			{
				for (size_t j = 0; j < op.children_size(); ++j)
					todo.push_back(op.child(j));
				continue;
			}
			if (op.is(tau::bf_f)) continue;
			++count;
			// the factors of the summand, and those that are shifts by a
			// literal amount
			std::vector<tref> factors, shifts, fs{ t };
			while (!fs.empty()) {
				tref f = fs.back();
				fs.pop_back();
				const tau& fo = tau::get(f)[0];
				if (bv_keeps_own_width<node>(fo)) {
					factors.push_back(f);
					continue;
				}
				if (fo.is(tau::bf_mul) || fo.is(tau::bf_parenthesis)) {
					for (size_t j = 0; j < fo.children_size(); ++j)
						fs.push_back(fo.child(j));
					continue;
				}
				if (fo.is(tau::bf_shl)) {
					TAU_TRY(std::optional<natural> k,
						bv_literal_shift_level<node>(fo[1][0]));
					if (k) {
						shifts.push_back(f);
						continue;
					}
				}
				factors.push_back(f);
			}
			if (shifts.size() == 1) {
				const tau& sh = tau::get(shifts[0])[0];
				TAU_TRY(std::optional<natural> k,
					bv_literal_shift_level<node>(sh[1][0]));
				levels.insert(*k);
				factors.push_back(sh.child(0));
			} else factors = { t };
			size_t bound = 0;
			for (tref f : factors) {
				TAU_TRY(std::optional<size_t> fb,
					bv_exact_value_bound<node>(f, base_w));
				if (!fb) return r.with_value(std::nullopt);
				bound = add(bound, *fb);
			}
			widest = std::max(widest, bound);
		}
		most_on_a_side = std::max(most_on_a_side, count);
	}
	const bv_moved_levels moved = natural_bits::moved_levels(levels,
		add(add(widest, most_on_a_side), 2));
	if (moved.empty()) return r.with_value(std::nullopt);
	use_hooks_guard<node> hooks_off(false);
	trefs sides;
	for (size_t i = 0; i < nsides; ++i) {
		TAU_TRY(tref side, bv_moved_side<node>(n.child(i), moved));
		sides.push_back(side);
	}
	return r.with_value(tau::get(n.value, sides));
}

/**
 * @internal
 * @brief Whether the atom @p atom of width @p base_w is one the pass has
 * elaborated already, which it leaves as it is.
 *
 * That is so if every side is uniformly expressed at the width of the atom,
 * at least one leaf is pinned there by a genuine widening cast (a `(bv[W])`
 * cast over a strictly narrower operand: the signature of the pass, which
 * tells an elaborated atom from a fresh one of one type such as `{16}*{16} <=
 * {10}`, see is_side_saturated_at), and the width holds every value of the
 * sides (bv_exact_value_bound), as the output of the pass always does, or the
 * atom is an equation whose summands so fit (bv_equation_is_exact). A user can
 * write the shape too; without the last condition the casts are not a width
 * the pass chose, and the atom is widened as written.
 * @endinternal
 */
template <NodeType node>
result<bool> bv_atom_is_elaborated(tref atom, size_t base_w) {
	using tau = tree<node>;
	result<bool> r;
	const tau& n = tau::get(atom);
	const size_t nsides = n.value.nt == tau::bf_interval ? 3 : 2;
	bool saw_widening_cast = false;
	for (size_t i = 0; i < nsides; ++i) {
		TAU_TRY(bool saturated, is_side_saturated_at<node>(n.child(i), base_w,
			saw_widening_cast));
		if (!saturated) return r.with_value(false);
	}
	if (!saw_widening_cast) return r.with_value(false);
	bool exact = true;
	for (size_t i = 0; i < nsides && exact; ++i) {
		TAU_TRY(std::optional<size_t> bound,
			bv_exact_value_bound<node>(n.child(i), base_w));
		exact = bound.has_value() && *bound <= base_w;
	}
	if (!exact && (n.is(tau::bf_eq) || n.is(tau::bf_neq))) {
		TAU_TRY(exact, bv_equation_is_exact<node>(n.child(0), n.child(1),
			base_w));
	}
	return r.with_value(exact);
}

template <NodeType node>
result<tref> widen_atom(tref atom) {
	using tau = tree<node>;

	result<tref> r;
	const tau& n = tau::get(atom);
	const size_t atom_type = n.get_ba_type();
	if (!is_bv_type_family<node>(atom_type)) return r.with_value(atom); // not bv: no-op
	// Arithmetic typed under `overflow off`, and the operators that read signed
	// bits, carry the exact mark and keep their width (bv_keeps_own_width): an
	// atom in which nothing else grows is left as it is.
	const bool marked = n.find_top([](tref x) {
		return tau::get(x).value.ext != 0; }) != nullptr;

	TAU_TRY(size_t base_w, get_bv_width<node>(atom_type));
	const bool is_interval = n.value.nt == tau::bf_interval;
	const size_t nsides = is_interval ? 3 : 2;
	// The folds held while the atom was built (bv_widening_holds_folds)
	// fire when it is built again at the width it keeps or the pass gives
	// it, and inside its casts and opaque subterms, which compute as in the
	// default mode: every node is computed at its own width there, so the
	// folds are exact, a complement of a constant among them. The result is
	// a fixed point of the pass.
	bv_widening_pass_scope pass;
	auto settled = [](tref a) {
		return fuse_constants<node>(tau::reget(a)); };
	auto unchanged = [&](tref a) { return marked ? a : settled(a); };

	// Step 1: an atom that has the width its values need stays
	// (bv_atom_is_elaborated).
	TAU_TRY(bool elaborated, bv_atom_is_elaborated<node>(atom, base_w));
	if (elaborated) return r.with_value(unchanged(atom));

	// Step 2: needed_width on every side; any opaque side (returns 0,
	// e.g. bf_ref/capture) -- skip the atom entirely, unchanged.
	tref sides[3];
	size_t maxW = 0;
	for (size_t i = 0; i < nsides; ++i) {
		sides[i] = n.child(i);
		TAU_TRY(size_t w, needed_width<node>(sides[i], base_w, maxW));
		if (w == 0) return r.with_value(unchanged(atom));
	}

	// Step 3: W == base_w -> nothing to elaborate; W past the cap
	// (bv_width_cap) -> the atom with the amounts of its shifts moved down
	// (bv_move_shift_levels), widened, else the cap error.
	const size_t W = maxW;
	if (W == base_w) return r.with_value(unchanged(atom));
	const size_t cap = bv_width_cap();
	if (W > cap) {
		TAU_TRY(std::optional<tref> moved,
			bv_move_shift_levels<node>(atom, nsides, base_w));
		// the moved atom has no gap left to move: one level of recursion
		if (moved) {
			TAU_TRY(tref widened, widen_atom<node>(*moved));
			return r.with_value(widened);
		}
	}
	const char* exceeds =
		"bv-widening: required width exceeds the widest bitvector type";
	// SIZE_MAX: a shift by an amount past size_t, whose width has no value
	if (W == SIZE_MAX)
		return r.with_error(code::out_of_range, exceeds,
			{{ label::limit, cap }});
	if (W > cap)
		return r.with_error(code::out_of_range, exceeds,
			{{ label::limit, cap }, { label::width, W }});

	// Step 4: bf_eq/bf_neq with exactly one bare-storage side --
	// truncating "assignment" semantics: the bare side is untouched, the
	// other side is elaborated at W and truncated back to base_w.
	if (!is_interval
			&& (n.value.nt == tau::bf_eq || n.value.nt == tau::bf_neq)) {
		const bool bare0 = is_bare_storage_side<node>(sides[0]);
		const bool bare1 = is_bare_storage_side<node>(sides[1]);
		if (bare0 != bare1) {
			const size_t other_i = bare0 ? 1 : 0;
			tref wide_other = widen_term<node>(sides[other_i], base_w, W);
			tref truncated = build_bf_cast<node>(wide_other,
				bv_type_id<node>(base_w));
			tref l = bare0 ? sides[0] : truncated;
			tref rhs = bare0 ? truncated : sides[1];
			return r.with_value(settled(tau::get_typed(n.get_type(), l, rhs,
				atom_type)));
		}
	}

	// Step 5: comparisons, bf_interval, and both-compound equality --
	// extend every side exactly, no truncation.
	// The atom is given its type: with the hooks off none is taken from its
	// sides, and keep_bv_side_widths would leave an atom without one alone.
	trefs new_sides;
	new_sides.reserve(nsides);
	for (size_t i = 0; i < nsides; ++i)
		new_sides.push_back(widen_term<node>(sides[i], base_w, W));
	return r.with_value(settled(tau::get_typed(n.get_type(),
		new_sides.data(), new_sides.size(), bv_type_id<node>(W))));
}

/**
 * @internal
 * @brief The operations of an atom side, outside its casts, whose result
 * depends on the width the atom is computed at.
 *
 * `needed_width` counts each of them with the width of an operand, but at
 * the atom's width `W` their result can use every bit of `W`.
 * @endinternal
 */
struct bv_width_dependence {
	/// `a << v` for an amount not written as a literal (a variable): it
	/// executes at `W` and wraps there. Once `v` is replaced by a value it
	/// is a shift by a literal, which grows by that value
	/// (`bf_shl_amount_is_literal`).
	bool shift = false;
	/// `a - b`, which wraps at `W` for `a < b`; `a / b`, all ones at `W`
	/// for `b = 0`; a complement (`'`, `!&`, `!|`, `!^`) taken at `W`.
	bool fill = false;
	/// a subterm the pass does not see through (`bf_ref`, `capture`, ...)
	bool opaque = false;
};

/**
 * @internal
 * @brief Find the operations of an atom side whose result depends on the
 * width the atom is computed at (`bv_width_dependence`).
 *
 * A cast is a boundary and is not looked into: what it wraps keeps its own
 * widths already. So does an operator of its own width (`bv_keeps_own_width`).
 *
 * @tparam node Tree node type.
 * @param bf_node A `bf` side of an atom, or a subterm of one.
 * @return What was found.
 * @endinternal
 */
template <NodeType node>
result<bv_width_dependence> bv_width_dependence_of(tref bf_node) {
	using tau = tree<node>;
	result<bv_width_dependence> r;
	bv_width_dependence found;

	const tau& op = tau::get(bf_node)[0];
	if (bv_keeps_own_width<node>(op)) return r.with_value(found);
	switch (op.value.nt) {
	case tau::variable:
	case tau::ba_constant:
	case tau::bf_t:
	case tau::bf_f:
	case tau::bf_cast:
		return r.with_value(found);
	case tau::bf_shl: {
		TAU_TRY(bool known, bf_shl_amount_is_literal<node>(op));
		found.shift = !known;
		break;
	}
	case tau::bf_sub:
	case tau::bf_div:
	case tau::bf_neg:
	case tau::bf_nand:
	case tau::bf_nor:
	case tau::bf_xnor:
		found.fill = true;
		break;
	case tau::bf_parenthesis:
	case tau::bf_add:
	case tau::bf_mul:
	case tau::bf_mod:
	case tau::bf_shr:
	case tau::bf_min:
	case tau::bf_max:
	case tau::bf_and:
	case tau::bf_or:
	case tau::bf_xor:
		break;
	default:
		found.opaque = true;
		return r.with_value(found);
	}
	// an operator over one or two `bf` operands
	const size_t operands = std::min<size_t>(op.children_size(), 2);
	for (size_t i = 0; i < operands; ++i) {
		TAU_TRY(bv_width_dependence below,
			bv_width_dependence_of<node>(op.child(i)));
		found.shift = found.shift || below.shift;
		found.fill = found.fill || below.fill;
		found.opaque = found.opaque || below.opaque;
	}
	return r.with_value(found);
}

/**
 * @internal
 * @brief Keep the width of the sides of an atom whose value depends on it:
 * put each under one cast to the width it has.
 *
 * Four operations do not compute, at the atom's width `W`, a result of the
 * width `needed_width` counts for them (`bv_width_dependence`): a shift by
 * a variable amount executes at `W` and wraps there, a subtraction below 0
 * wraps at `W`, a division by 0 and a complement taken at `W` fill it. All
 * four are the documented meaning of the mode. But what such a side
 * computes then depends on `W`, and nothing kept `W`: the interpreter and
 * the data game replace the variables of the elaborated formula by values
 * and normalize it again, and the pass chose the width anew. `i1 << i1` at
 * one bit is 0 for `i1 = 1`; with `i1` replaced, `1 << 1` is a shift by a
 * literal, which the pass computes exactly, as 2 at two bits. A ground
 * `(0 - 3) + 1`, which no hook folds, has no cast left for
 * `is_side_saturated_at` to know the atom by, and took one more bit on
 * every pass.
 *
 * A cast is a boundary: what it wraps is not widened again and keeps its
 * width through substitution. The cast added here is to the width the side
 * already has, so it changes no value. A side that shifts by a variable
 * amount gets it also in an atom that needed no widening, where the amount
 * turning into a literal is the one thing that can grow. The other three
 * matter only in an atom the pass has just elaborated at a width above its
 * own (@p elaborated): otherwise no operator in the atom grows, and none
 * can after a substitution. The complement of a constant is folded by then,
 * so an elaborated side also gets the cast when its exact value may need more
 * than `W` bits (`bv_exact_value_bound`). A side that is a cast already, the
 * truncated side of an assignment among them, has its boundary.
 *
 * @tparam node Tree node type.
 * @param atom A comparison, equation or interval node, as `widen_atom`
 * returned it.
 * @param elaborated Whether `widen_atom` has just rebuilt the atom at a
 * width above its own.
 * @return The atom with those sides under a cast, or @p atom itself (same
 * tref) when it is not bv-family, no side needs one, or some side holds a
 * subterm the pass does not see through.
 * @endinternal
 */
template <NodeType node>
result<tref> keep_bv_side_widths(tref atom, bool elaborated) {
	using tau = tree<node>;
	result<tref> r;

	const tau& n = tau::get(atom);
	if (!is_bv_type_family<node>(n.get_ba_type())) return r.with_value(atom);
	const bool is_interval = n.value.nt == tau::bf_interval;
	const size_t nsides = is_interval ? 3 : 2;
	trefs sides;
	sides.reserve(nsides);
	bool kept = false;
	for (size_t i = 0; i < nsides; ++i) {
		tref side = n.child(i);
		TAU_TRY(bv_width_dependence found,
			bv_width_dependence_of<node>(side));
		if (found.opaque) return r.with_value(atom);
		bool wraps = found.shift || (found.fill && elaborated);
		// The complement of a constant, taken at W, is a constant of W
		// bits, and a sum or product with it can pass W: `x + {1}'` over
		// two bits is x + 6 modulo 8.
		if (!wraps && elaborated) {
			TAU_TRY(size_t w, get_bv_width<node>(n.get_ba_type()));
			TAU_TRY(std::optional<size_t> bound,
				bv_exact_value_bound<node>(side, w));
			wraps = !bound || *bound > w;
		}
		if (wraps) {
			size_t type = tau::get(side).get_ba_type();
			if (type == 0) type = tau::get(side)[0].get_ba_type();
			if (type == 0 || !is_bv_type_family<node>(type))
				return r.with_value(atom);
			side = build_bf_cast<node>(side, type);
			kept = true;
		}
		sides.push_back(side);
	}
	if (!kept) return r.with_value(atom);
	return r.with_value(tau::get_typed(n.get_type(), sides.data(),
		sides.size(), n.get_ba_type()));
}

template <NodeType node>
result<tref> widen_bv_arithmetic(tref fm) {
	using tau = tree<node>;

	result<tref> r;
	// Inert when the flag is off, and for a formula whose atoms are computed
	// at the width of their type (bv_widening_pass_scope): the elimination and
	// the solvers it asks work on atoms the pass has widened, and one they
	// have written anew, `x - {3}` over two bits as `x + {1}`, needs no more
	// bits than before.
	if (!bv_widening_holds_folds()) return r.with_value(fm);
	// the folds held before the pass fire on the atoms it rebuilds
	bv_widening_pass_scope pass;

	// The full bv-family atom nt set widen_atom knows how to elaborate --
	// the comparison alternatives of `wff` in parser/tau.tgf.
	// `is<node>({...})` (tau_tree_queries.tmpl.h) is
	// the factory overload that returns a std::function<bool(tref)>,
	// suitable directly as select_top's predicate.
	//
	// select_top descends through the whole tree (quantifiers included --
	// a quantifier node's own nt never matches the atom predicate, so
	// recursion continues underneath it), collecting every bv-widening-
	// eligible atom node, wherever it is nested.
	trefs atoms = tau::get(fm).select_top(is<node>({
		tau::bf_eq, tau::bf_neq, tau::bf_lt, tau::bf_nlt,
		tau::bf_lteq, tau::bf_nlteq, tau::bf_gt, tau::bf_ngt,
		tau::bf_gteq, tau::bf_ngteq, tau::bf_interval
	}));
	if (atoms.empty()) return r.with_value(fm); // no bv atom at all: nothing to do

	// Build the replacement map for the CHANGED atoms only: widen_atom is
	// itself a no-op (returns the same tref) for a non-bv-family atom or
	// an already-saturated bv atom, so those are simply left out of
	// `changes` rather than mapped to themselves. The map type MUST be the
	// project's subtree_map (a std::map ordered by subtree_less, tree.h)
	// -- NOT std::map<tref, tref> keyed on raw pointer identity -- since
	// that is the type rewriter::replace's subtree_map overload expects
	// (the idiom used throughout, e.g.
	// normal_forms_transformations.tmpl.h's shift_io_vars_in_fm).
	subtree_map<node, tref> changes;
	for (tref atom : atoms) {
		// Width cap: TAU_TRY propagates widen_atom's own report on failure.
		TAU_TRY(auto widened, widen_atom<node>(atom));
		// The sides whose value depends on the width they were given keep
		// it, also in an atom widen_atom had nothing to do on.
		TAU_TRY(tref kept, keep_bv_side_widths<node>(widened,
			widened != atom));
		if (kept != atom) changes[atom] = kept;
	}
	if (changes.empty()) return r.with_value(fm); // every atom was already a no-op

	return r.with_value(rewriter::replace<node>(fm, changes));
}

/**
 * @internal
 * @brief Whether the term @p t, computed at a width above that of its type and
 * then cut to it, has the value it has computed at that width: its low bits
 * depend on the low bits of its variables only.
 * @endinternal
 */
template <NodeType node>
bool bv_keeps_low_bits(tref t) {
	using tau = tree<node>;
	std::vector<tref> todo{ t };
	while (!todo.empty()) {
		const tau& b = tau::get(todo.back());
		todo.pop_back();
		if (!b.is(tau::bf) || !b.has_child()) return false;
		const tau& op = b[0];
		if (bv_keeps_own_width<node>(op)) continue;
		switch (op.value.nt) {
		case tau::variable: case tau::ba_constant: case tau::bf_t:
		case tau::bf_f: case tau::bf_cast: continue;
		case tau::bf_parenthesis: case tau::bf_neg: case tau::bf_add:
		case tau::bf_sub: case tau::bf_mul: case tau::bf_and:
		case tau::bf_or: case tau::bf_xor:
			for (tref c : op.children()) todo.push_back(c);
			continue;
		default: return false;
		}
	}
	return true;
}

template <NodeType node>
result<tref> pin_bv_atom_widths(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!bv_widening || !fm) return r.with_value(fm);
	bv_widening_pass_scope pass;
	auto is_boundary = [](tref side) {
		const tau& s = tau::get(side);
		return s.child_is(tau::variable) || s.child_is(tau::ba_constant)
			|| s.child_is(tau::bf_t) || s.child_is(tau::bf_f)
			|| s.child_is(tau::bf_cast);
	};
	subtree_map<node, tref> changes;
	for (tref atom : tau::get(fm).select_top(is<node>({
		tau::bf_eq, tau::bf_neq, tau::bf_lt, tau::bf_nlt,
		tau::bf_lteq, tau::bf_nlteq, tau::bf_gt, tau::bf_ngt,
		tau::bf_gteq, tau::bf_ngteq, tau::bf_interval })))
	{
		const tau& n = tau::get(atom);
		const size_t type = n.get_ba_type();
		if (!is_bv_type_family<node>(type)) continue;
		TAU_TRY(size_t base_w, get_bv_width<node>(type));
		TAU_TRY(bool elaborated, bv_atom_is_elaborated<node>(atom, base_w));
		if (elaborated) continue;
		const bool is_interval = n.value.nt == tau::bf_interval;
		const size_t nsides = is_interval ? 3 : 2;
		size_t widest = 0;
		bool opaque = false;
		trefs sides;
		for (size_t i = 0; i < nsides && !opaque; ++i) {
			sides.push_back(n.child(i));
			TAU_TRY(size_t w, needed_width<node>(sides[i], base_w, widest));
			opaque = w == 0;
		}
		if (opaque || widest == base_w) continue;
		// The other side of a stored value is cut to its width by the pass
		// itself (widen_atom, step 4).
		if (n.is(tau::bf_eq) || n.is(tau::bf_neq)) {
			const bool bare = is_bare_storage_side<node>(sides[0]);
			if (bare != is_bare_storage_side<node>(sides[1])
				&& bv_keeps_low_bits<node>(sides[bare ? 1 : 0])) continue;
		}
		for (tref& side : sides) if (!is_boundary(side))
			side = build_bf_cast<node>(side, bv_type_id<node>(base_w));
		changes[atom] = is_interval ? tau::get(n.get_type(), sides)
			: tau::get(n.get_type(), sides[0], sides[1]);
	}
	if (changes.empty()) return r.with_value(fm);
	return r.with_value(rewriter::replace<node>(fm, changes));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__
