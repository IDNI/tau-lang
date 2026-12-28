// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__

#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "bv_widening.h"               // Only for IDE resolution, not really needed.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "arithmetic_width.h"
#include "natural_bits.h"

namespace idni::tau_lang {

// Declared here as well: this header is read ahead of the normal-form
// headers that define it.
template <NodeType node> tref fuse_constants(tref fm);

template <NodeType node>
result<std::optional<size_t>> bv_exact_value_bound(tref bf_node, size_t W);

template <NodeType node>
std::optional<std::string> bv_constant_digits(const tree<node>& t,
	uint32_t base = 2)
{
	if (!t.is_ba_constant()) return std::nullopt;
	const auto c = t.get_ba_constant_shared();
	const bv* v = std::get_if<bv>(c.get());
	if (!v || !v->isBitVectorValue()) return std::nullopt;
	return v->getBitVectorValue(base);
}

// The digit argument needs the full number. For growth, avoid building
// a string as wide as the type for a top or a small constant.
template <typename Amount, NodeType node>
result<std::optional<Amount>> bv_shift_literal(const tree<node>& amount) {
	using tau = tree<node>;
	result<std::optional<Amount>> r;
	constexpr bool bounded = std::is_same_v<Amount, size_t>;

	if (amount.is(tau::bf_f)) return r.with_value(Amount{});
	const size_t type = amount.get_ba_type();
	if (!type || !is_bv_type_family<node>(type))
		return r.with_value(std::nullopt);
	if (amount.is(tau::bf_t)) {
		TAU_TRY(size_t w, get_bv_width<node>(type));
		return r.with_value(natural_bits::all_ones<Amount>(w));
	}
	const auto digits = bv_constant_digits<node>(amount, bounded ? 10 : 2);
	if (!digits) return r.with_value(std::nullopt);
	if constexpr (bounded)
		return r.with_value(natural_bits::bounded_digits(*digits, 10).value_or(SIZE_MAX));
	else return r.with_value(natural_bits::trimmed(*digits));
}

template <NodeType node>
result<std::optional<size_t>> bv_literal_shift_amount(const tree<node>& amount) {
	return bv_shift_literal<size_t>(amount);
}

template <NodeType node>
result<std::optional<natural_bits::natural>> bv_literal_shift_level(
	const tree<node>& amount)
{
	return bv_shift_literal<natural_bits::natural>(amount);
}

// Held folds leave a count such as {1} + {1} as a sum. Fold a closed
// count only at a width that holds its value independently of the atom.
template <NodeType node>
result<std::optional<size_t>> bv_closed_shift_amount(tref amount) {
	using tau = tree<node>;
	result<std::optional<size_t>> r;

	const tau& a = tau::get(amount);
	TAU_TRY(auto literal, bv_literal_shift_amount<node>(a[0]));
	if (literal) return r.with_value(*literal);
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
	TAU_TRY(auto value, bv_literal_shift_amount<node>(tau::get(folded)[0]));
	return r.with_value(value);
}

// A variable shift adds no bits to the width, but unlike a shift by
// zero it may wrap at that width.
template <NodeType node>
result<size_t> bf_shl_shift_amount(const tree<node>& op) {
	result<size_t> r;
	TAU_TRY(auto amount, bv_closed_shift_amount<node>(op.child(1)));
	return r.with_value(amount.value_or(0));
}

template <NodeType node>
result<bool> bf_shl_amount_is_literal(const tree<node>& op) {
	result<bool> r;
	TAU_TRY(auto amount, bv_closed_shift_amount<node>(op.child(1)));
	return r.with_value(amount.has_value());
}

struct bv_width_rule {
	enum growth : unsigned char {
		opaque, leaf, cast, own, unary, left, widest, carry, product, shift
	} width;
	enum excess : unsigned char { never, first, both, either, always } pass;
	bool fill, low_bits;

	constexpr bool boundary() const {
		return width == leaf || width == cast || width == own;
	}

	// A quotient can fill the width, but widen_term caps a quotient by
	// zero at the dividend's width. Only the dividend can take it past.
	static constexpr bv_width_rule of(size_t nt) {
		using tau = tau_parser;
		switch (nt) {                         // width   pass    fill   low bits
		case tau::variable: case tau::ba_constant:
		case tau::bf_t: case tau::bf_f: return { leaf,    never,  false, true  };
		case tau::bf_cast:              return { cast,    never,  false, true  };
		case tau::bf_parenthesis:       return { unary,   first,  false, true  };
		case tau::bf_neg:               return { unary,   always, true,  true  };
		case tau::bf_add:               return { carry,   either, false, true  };
		case tau::bf_sub:               return { widest,  always, true,  true  };
		case tau::bf_mul:               return { product, either, false, true  };
		case tau::bf_div:               return { left,    first,  true,  false };
		case tau::bf_mod:
		case tau::bf_shr:               return { left,    first,  false, false };
		case tau::bf_shl:               return { shift,   first,  false, false };
		case tau::bf_min:               return { widest,  both,   false, false };
		case tau::bf_max:               return { widest,  either, false, false };
		case tau::bf_and:               return { widest,  both,   false, true  };
		case tau::bf_or:
		case tau::bf_xor:               return { widest,  either, false, true  };
		case tau::bf_nand: case tau::bf_nor:
		case tau::bf_xnor:              return { widest,  always, true,  false };
		default:                        return { opaque,  either, false, false };
		}
	}
};

template <NodeType node>
bv_width_rule bv_rule_for(const tree<node>& op) {
	using rule = bv_width_rule;
	const auto row = rule::of(op.value.nt);
	if (row.boundary() || row.width == rule::opaque
		|| op.is(tree<node>::bf_parenthesis)) return row;
	const size_t type = bv_operator_type<node>(op);
	if (type && (op.value.ext || bv_lowering_detail::is_read_apart<node>(type)))
		return { rule::own, rule::never, false, true };
	return row;
}

template <NodeType node>
bool bv_keeps_own_width(const tree<node>& op) {
	return bv_rule_for<node>(op).width == bv_width_rule::own;
}

// Zero is free to mean no bv type. A malformed bv type keeps its report.
template <NodeType node>
result<size_t> bv_width_of(size_t type) {
	if (type && is_bv_type_family<node>(type)) return get_bv_width<node>(type);
	return result<size_t>{ size_t{0} };
}

struct bv_width_dependence;
template <NodeType node>
result<bv_width_dependence> bv_width_dependence_of(tref bf_node);

template <NodeType node>
bool bv_widening_exceeds_type(tref bf) {
	using tau = tree<node>;
	if (!bv_widening_holds_folds()) return false;
	auto width = bv_width_of<node>(tau::get(bf).get_ba_type());
	// a width that cannot be read is reported where the term is solved
	if (!width.has_value() || !width.value()) return false;
	size_t widest = 0;
	auto needed = needed_width<node>(bf, width.value(), widest);
	if (!needed.has_value()) return false;
	if (needed.value() == 0 || widest > width.value()) return true;
	// A complement and a subtraction below 0 use every bit of the width the
	// atom is computed at, whatever they count for in it.
	auto found = bv_width_dependence_of<node>(bf);
	return found.has_value() && (found.value().fill || found.value().shift);
}

// The bf wrapper runs the ordinary construction hooks at the new width.
template <NodeType node>
tref rebuild_bf_op(typename node::type nt, tref l, tref r, size_t wide_tid) {
	using tau = tree<node>;

	if (r == nullptr)
		return tau::get(tau::bf, tau::get_typed(nt, l, wide_tid));
	return tau::get(tau::bf, tau::get_typed(nt, l, r, wide_tid));
}

// The atom may be wider than this term. Can the value use the extra bits?
template <NodeType node>
bool bv_value_can_pass_width(tref bf_node) {
	using rule = bv_width_rule;
	const auto& op = tree<node>::get(bf_node)[0];
	const auto row = bv_rule_for<node>(op);
	if (row.width == rule::shift) {
		auto known = bf_shl_amount_is_literal<node>(op);
		if (!known.has_value() || !known.value()) return true;
	}
	auto operand = [&op](size_t i) {
		return bv_value_can_pass_width<node>(op.child(i));
	};
	switch (row.pass) {
	case rule::never:  return false;
	case rule::always: return true;
	case rule::first:  return operand(0);
	case rule::both:   return operand(0) && operand(1);
	default:           return operand(0) || operand(1);
	}
}

template <NodeType node>
tref widen_term(tref bf_node, size_t base_w, size_t W) {
	using tau = tree<node>;

	if (W == base_w) return bf_node;
	const tau& op = tau::get(bf_node)[0];
	const size_t wide_tid = bv_type_id<node>(W);
	if (bv_rule_for<node>(op).boundary())
		return build_bf_cast<node>(bf_node, wide_tid);
	tref l = widen_term<node>(op.child(0), base_w, W);
	tref r = (op.children_size() > 1)
		? widen_term<node>(op.child(1), base_w, W) : nullptr;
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

// Parentheses preserve storage. A cast, even to the same width, computes a value.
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

// As in term_cast, an operand whose wrapper is untyped can carry its
// source width on the node inside.
template <NodeType node>
result<size_t> bf_cast_operand_width(const tree<node>& cast_op) {
	return bv_width_of<node>(bv_operator_type<node>(cast_op[0]));
}

// A second pass over a widened product would count each cast at W and
// give the product 2W. Recognize the shape widen_term builds first.
// A widened variable keeps its cast. A constant can lose the cast when
// folded, leaving just its type at W.
//
// Constants alone would also match a fresh {16} * {16} <= {10} at eight
// bits. The atom must show a cast from a narrower operand somewhere, and
// bv_atom_sides::elaborated checks that the values fit, since a user can
// write those same casts around a product that still needs more bits.
template <NodeType node>
result<bool> is_side_saturated_at(tref side, size_t W, bool& saw_widening_cast) {
	using tau = tree<node>;
	result<bool> r;

	const tau& op = tau::get(side)[0];
	if (op.is(tau::bf_parenthesis))
		return is_side_saturated_at<node>(op.child(0), W, saw_widening_cast);
	if (op.is(tau::variable)) return r.with_value(false);
	const auto rule = bv_rule_for<node>(op);
	if (rule.width == bv_width_rule::own) {
		TAU_TRY(size_t own, get_bv_width<node>(bv_operator_type<node>(op)));
		return r.with_value(own == W);
	}
	TAU_TRY(size_t w, bv_width_of<node>(op.get_ba_type()));
	if (!w || w != W) return r.with_value(false);
	if (rule.width == bv_width_rule::cast) {
		// An unknown source width counts as narrower to stop re-widening.
		TAU_TRY(size_t source, bf_cast_operand_width<node>(op));
		if (source < W) saw_widening_cast = true;
	}
	if (rule.boundary()) return r.with_value(true);
	TAU_TRY(bool left, is_side_saturated_at<node>(op.child(0), W,
		saw_widening_cast));
	if (!left || op.children_size() <= 1) return r.with_value(left);
	TAU_TRY(bool right, is_side_saturated_at<node>(op.child(1), W,
		saw_widening_cast));
	return r.with_value(right);
}

template <NodeType node>
bool bv_power_of_two(const tree<node>& t) {
	const auto bits = bv_constant_digits<node>(t);
	return bits && std::ranges::count(*bits, '1') == 1;
}

// With maxW, count the widths needed to evaluate the term. Without it,
// bound the bits of the value independently of the evaluation width.
// Zero bits can bound zero, so only nullopt means no bound.
template <NodeType node>
result<std::optional<size_t>> bv_term_width(tref bf_node, size_t base_w,
	size_t* maxW)
{
	using tau = tree<node>;
	using rule = bv_width_rule;
	using off_detail::sat_add;
	result<std::optional<size_t>> r;
	const bool exact = !maxW;
	const tau& n = tau::get(bf_node);
	DBG(assert(exact || n.is(tau::bf));)
	const tau& op = n[0];
	const auto row = bv_rule_for<node>(op);
	if (row.width == rule::opaque || (exact && row.fill))
		return r.with_value(std::nullopt);
	if (row.width == rule::unary)
		return bv_term_width<node>(op.child(0), base_w, maxW);

	if (exact && row.width == rule::leaf) {
		if (op.is(tau::variable)) return r.with_value(base_w);
		if (op.is(tau::bf_f)) return r.with_value(0);
		TAU_TRY(size_t w, bv_width_of<node>(op.get_ba_type()));
		if (!w) return r.with_value(std::nullopt);
		const auto bits = bv_constant_digits<node>(op);
		if (!bits) return r.with_value(w);
		const size_t first = bits->find('1');
		return r.with_value(first == std::string::npos ? 0 : bits->size() - first);
	}

	size_t w = base_w;
	if (row.width == rule::own) {
		TAU_TRY(w, get_bv_width<node>(bv_operator_type<node>(op)));
	} else if (row.width == rule::cast) {
		TAU_TRY(w, bv_width_of<node>(op.get_ba_type()));
		if (!w) return r.with_value(std::nullopt);
		if (exact) {
			TAU_TRY(size_t source, bf_cast_operand_width<node>(op));
			if (source) w = std::min(w, source);
		}
	} else if (row.width != rule::leaf) {
		// Even a discarded operand contributes to maxW and can report an error.
		TAU_TRY(auto l, bv_term_width<node>(op.child(0), base_w, maxW));
		TAU_TRY(auto rhs, bv_term_width<node>(op.child(1), base_w, maxW));
		if (!l || !rhs) return r.with_value(std::nullopt);
		switch (row.width) {
		case rule::carry: w = sat_add(std::max(*l, *rhs), 1); break;
		case rule::product:
			w = sat_add(*l, *rhs);
			// A factor 2^k takes k + 1 bits but adds only k.
			if (exact && (bv_power_of_two<node>(op[0][0])
				|| bv_power_of_two<node>(op[1][0]))) --w;
			break;
		case rule::shift: {
			if (maxW) {
				TAU_TRY(size_t k, bf_shl_shift_amount<node>(op));
				w = sat_add(*l, k);
				break;
			}
			TAU_TRY(auto k, bv_closed_shift_amount<node>(op.child(1)));
			if (!k) return r.with_value(std::nullopt);
			return r.with_value(sat_add(*l, *k));
		}
		case rule::left: w = *l; break;
		default: w = std::max(*l, *rhs); break;
		}
	}
	if (maxW) {
		if (!w) return r.with_value(std::nullopt);
		*maxW = std::max(*maxW, w);
	}
	return r.with_value(w);
}

template <NodeType node>
result<size_t> needed_width(tref bf_node, size_t base_w, size_t& maxW) {
	result<size_t> r;
	TAU_TRY(auto width, bv_term_width<node>(bf_node, base_w, &maxW));
	return r.with_value(width.value_or(0));
}

// A cast from a narrower type and a constant may use fewer bits than
// their declared width. This is the bound for recognizing a widened atom
// and for folding a closed shift amount. A value that depends on the
// evaluation width has no such bound outside a cast.
template <NodeType node>
result<std::optional<size_t>> bv_exact_value_bound(tref bf_node, size_t W) {
	return bv_term_width<node>(bf_node, W, nullptr);
}

// A normal form can turn x + y = z + 255 into z = x + y - 255.
// Move subtracted terms across the equation to bound the two sums.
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

// Follow just the sums and products in which a shift could move.
template <NodeType node>
result<tref> bv_moved_side(tref t, const natural_bits::level_map& moved) {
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

template <NodeType node>
struct bv_digit_reader {
	using tau = tree<node>;
	result<std::optional<tref>>& r;
	size_t base_w;
	static constexpr bool source_order = false;

	bool accept(const tau&, size_t) const { return true; }
	bool fixed(const tau& op) const { return bv_keeps_own_width<node>(op); }
	bool zero(const tau& op) const { return op.is(tau::bf_f); }
	bool level(const tau& op, std::optional<natural_bits::natural>& k) {
		auto v = r.merge_take(bv_literal_shift_level<node>(op[1][0]));
		if (!v) return false;
		k = std::move(*v);
		return true;
	}
	std::optional<size_t> width(tref f) {
		auto w = r.merge_take(bv_exact_value_bound<node>(f, base_w));
		return w ? *w : std::nullopt;
	}
};

// Include the storage width in the gap so that every moved summand
// still contributes zero to the low bits of an assignment.
template <NodeType node>
result<std::optional<tref>> bv_move_shift_levels(tref atom, size_t nsides,
	size_t base_w)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	const tau& n = tau::get(atom);
	bv_digit_reader<node> read{ r, base_w };
	const auto moved = natural_bits::shift_levels(n, nsides, base_w, read);
	if (r.has_error()) return r;
	if (moved.empty()) return r.with_value(std::nullopt);
	// Folding must wait for the width of the moved atom.
	use_hooks_guard<node> hooks_off(false);
	trefs sides;
	for (size_t i = 0; i < nsides; ++i) {
		TAU_TRY(tref side, bv_moved_side<node>(n.child(i), moved));
		sides.push_back(side);
	}
	return r.with_value(tau::get(n.value, sides));
}

// Both widening a question and pinning a result must agree on which
// atoms would grow and which side of an equation would be truncated.
template <NodeType node>
struct bv_atom_sides {
	using tau = tree<node>;
	const tau& atom;
	const size_t count;
	tref side[3];

	explicit bv_atom_sides(const tau& n)
		: atom(n), count(n.is(tau::bf_interval) ? 3 : 2) {
		for (size_t i = 0; i < count; ++i) side[i] = n.child(i);
	}

	bool equation() const { return bv_lowering_detail::terms<node>::equality(atom); }

	// The computed side, only for an equation with one storage side.
	std::optional<size_t> assigned_value() const {
		if (!equation()) return std::nullopt;
		const bool left = is_bare_storage_side<node>(side[0]);
		if (left == is_bare_storage_side<node>(side[1])) return std::nullopt;
		return left ? 1 : 0;
	}

	// A user can write the same casts as the pass. The values must fit too.
	result<bool> elaborated(size_t w) const {
		result<bool> r;
		bool cast = false;
		for (size_t i = 0; i < count; ++i) {
			TAU_TRY(bool saturated, is_side_saturated_at<node>(side[i], w, cast));
			if (!saturated) return r.with_value(false);
		}
		if (!cast) return r.with_value(false);
		for (size_t i = 0; i < count; ++i) {
			TAU_TRY(auto bound, bv_exact_value_bound<node>(side[i], w));
			if (bound && *bound <= w) continue;
			if (!equation()) return r.with_value(false);
			TAU_TRY(bool exact, bv_equation_is_exact<node>(side[0], side[1], w));
			return r.with_value(exact);
		}
		return r.with_value(true);
	}

	result<size_t> needed(size_t base_w) const {
		result<size_t> r;
		TAU_TRY(bool done, elaborated(base_w));
		if (done) return r.with_value(base_w);
		size_t widest = 0;
		for (size_t i = 0; i < count; ++i) {
			TAU_TRY(size_t w, needed_width<node>(side[i], base_w, widest));
			if (!w) return r.with_value(base_w); // an opaque side
		}
		return r.with_value(widest);
	}
};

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
	// Held folds run at the width chosen for this atom. A marked atom
	// already at its own width keeps its tree.
	bv_widening_pass_scope pass;
	auto settled = [](tref a) { return fuse_constants<node>(tau::reget(a)); };
	bv_atom_sides<node> a(n);
	TAU_TRY(size_t W, a.needed(base_w));
	if (W == base_w) return r.with_value(marked ? atom : settled(atom));

	const size_t cap = bv_width_cap();
	if (W > cap) {
		TAU_TRY(auto moved, bv_move_shift_levels<node>(atom, a.count, base_w));
		if (moved) {
			TAU_TRY(tref widened, widen_atom<node>(*moved));
			return r.with_value(widened);
		}
		const char* exceeds =
			"bv-widening: required width exceeds the widest bitvector type";
		// A shift past size_t has no representable width to report.
		if (W == SIZE_MAX)
			return r.with_error(code::out_of_range, exceeds, {{ label::limit, cap }});
		return r.with_error(code::out_of_range, exceeds,
			{{ label::limit, cap }, { label::width, W }});
	}

	size_t type = atom_type;
	if (auto i = a.assigned_value()) {
		tref value = widen_term<node>(a.side[*i], base_w, W);
		a.side[*i] = build_bf_cast<node>(value, bv_type_id<node>(base_w));
	} else {
		for (size_t i = 0; i < a.count; ++i)
			a.side[i] = widen_term<node>(a.side[i], base_w, W);
		type = bv_type_id<node>(W);
	}
	// The atom needs its type even when construction hooks are off.
	return r.with_value(settled(tau::get_typed(n.get_type(), a.side, a.count, type)));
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

template <NodeType node>
result<bv_width_dependence> bv_width_dependence_of(tref bf_node) {
	using tau = tree<node>;
	result<bv_width_dependence> r;
	bv_width_dependence found;

	const tau& op = tau::get(bf_node)[0];
	const auto row = bv_rule_for<node>(op);
	if (row.boundary()) return r.with_value(found);
	if (row.width == bv_width_rule::opaque) {
		found.opaque = true;
		return r.with_value(found);
	}
	found.fill = row.fill;
	if (row.width == bv_width_rule::shift) {
		TAU_TRY(bool known, bf_shl_amount_is_literal<node>(op));
		found.shift = !known;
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

// A variable shift needs its boundary even without widening. Replacing
// i by 1 would otherwise turn the one-bit i << i (zero) into a literal
// shift, computed exactly at two bits. A complement or subtraction can
// change on a second pass only where an operation grew in the first.
template <NodeType node>
result<tref> keep_bv_side_widths(tref atom, bool elaborated) {
	using tau = tree<node>;
	result<tref> r;

	const tau& n = tau::get(atom);
	if (!is_bv_type_family<node>(n.get_ba_type())) return r.with_value(atom);
	bv_atom_sides<node> a(n);
	bool kept = false;
	for (size_t i = 0; i < a.count; ++i) {
		tref& side = a.side[i];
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
			const size_t type = bv_operator_type<node>(tau::get(side));
			if (type == 0 || !is_bv_type_family<node>(type))
				return r.with_value(atom);
			side = build_bf_cast<node>(side, type);
			kept = true;
		}
	}
	if (!kept) return r.with_value(atom);
	return r.with_value(tau::get_typed(n.get_type(), a.side, a.count, n.get_ba_type()));
}

// Both passes work with folds enabled. A null result leaves the atom alone.
template <NodeType node, class Rewrite>
result<tref> rewrite_bv_atoms(tref fm, Rewrite rewrite) {
	using tau = tree<node>;
	result<tref> r;
	bv_widening_pass_scope pass;
	subtree_map<node, tref> changes;
	auto comparison = [](tref x) {
		return bv_lowering_detail::terms<node>::comparison(tau::get(x)); };
	for (tref atom : tau::get(fm).select_top(comparison)) {
		TAU_TRY(tref next, rewrite(atom));
		if (next) changes[atom] = next;
	}
	return r.with_value(changes.empty() ? fm : rewriter::replace<node>(fm, changes));
}

template <NodeType node>
result<tref> widen_bv_arithmetic(tref fm) {
	if (!bv_widening_holds_folds()) return result<tref>{ fm };
	return rewrite_bv_atoms<node>(fm, [](tref atom) -> result<tref> {
		result<tref> r;
		TAU_TRY(auto wide, widen_atom<node>(atom));
		// A variable shift needs its boundary even if nothing grew.
		TAU_TRY(tref kept, keep_bv_side_widths<node>(wide, wide != atom));
		return r.with_value(kept == atom ? nullptr : kept);
	});
}

// Can we cut to the storage width before computing the value?
template <NodeType node>
bool bv_keeps_low_bits(tref t) {
	using tau = tree<node>;
	std::vector<tref> todo{ t };
	while (!todo.empty()) {
		const tau& b = tau::get(todo.back());
		todo.pop_back();
		if (!b.is(tau::bf) || !b.has_child()) return false;
		const tau& op = b[0];
		const auto row = bv_rule_for<node>(op);
		if (row.boundary()) continue;
		if (!row.low_bits) return false;
		for (tref c : op.children()) todo.push_back(c);
	}
	return true;
}

template <NodeType node>
result<tref> pin_bv_atom_widths(tref fm) {
	using tau = tree<node>;
	if (!bv_widening || !fm) return result<tref>{ fm };
	return rewrite_bv_atoms<node>(fm, [](tref atom) -> result<tref> {
		result<tref> r;
		const tau& n = tau::get(atom);
		TAU_TRY(size_t base_w, bv_width_of<node>(n.get_ba_type()));
		if (!base_w) return r.with_value(nullptr);
		bv_atom_sides<node> a(n);
		TAU_TRY(size_t w, a.needed(base_w));
		if (w == base_w) return r.with_value(nullptr);
		// The assignment already cuts the value to the storage width.
		if (auto i = a.assigned_value(); i && bv_keeps_low_bits<node>(a.side[*i]))
			return r.with_value(nullptr);
		for (size_t i = 0; i < a.count; ++i) {
			tref& side = a.side[i];
			if (!bv_width_rule::of(tau::get(side)[0].value.nt).boundary())
				side = build_bf_cast<node>(side, bv_type_id<node>(base_w));
		}
		return r.with_value(tau::get(n.get_type(), a.side, a.count));
	});
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_WIDENING_TMPL_H__
