// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_TMPL_H__
#include "turning_points.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../boolean_algebras/ba_pack_traits.h"
#include "../../global_limits.h"
#include "../../heuristics/modular_word.h"
#include "../../second_order/so_link.h"
#include "blast.h"

namespace idni::tau_lang::anti_prenexing {

namespace turning_detail {

/// The term @p u as `a·x + c` over the words of its type, { a, c }: x stands in
/// sums, differences and complements, and in at most one factor of a product.
template <NodeType node>
std::optional<std::array<tref, 2>> linear_in(tref u, tref x) {
	using tau = tree<node>;
	using line = std::array<tref, 2>;
	u = tau::trim_right_sibling(u);
	const size_t type = find_ba_type<node>(u);
	const tref zero = tau::_0(type);
	if (!free_in<node>(u, x)) return line{ zero, u };
	const tau& op = tau::get(u)[0];
	if (op.is(tau::variable) && tau::subtree_equals(op.get(), x))
		return line{ pack_value_constant<node>(type, 1), zero };
	if (op.is(tau::bf_shl) && !free_in<node>(op.second(), x)
		&& find_ba_type<node>(op.second()) == type) {
		auto l = linear_in<node>(op.first(), x);
		if (l) for (tref& t : *l) t = build_bf_shl<node>(t, op.second());
		return l;
	}
	const bool product = op.is(tau::bf_mul);
	if (!product && !op.is(tau::bf_add) && !op.is(tau::bf_sub)
		&& !op.is(tau::bf_neg)) return {};
	const auto l = linear_in<node>(op.first(), x);
	if (!l) return {};
	// u' = -u - 1
	if (op.is(tau::bf_neg)) return line{ build_bf_sub<node>(zero, (*l)[0]),
		build_bf_neg<node>((*l)[1]) };
	const auto r = linear_in<node>(op.second(), x);
	if (!r) return {};
	line out;
	if (product) {
		const bool left = free_in<node>(op.first(), x);
		if (left && free_in<node>(op.second(), x)) return {};
		const line& with = left ? *l : *r;
		const tref by = left ? (*r)[1] : (*l)[1];
		for (size_t i : { 0u, 1u }) out[i] = build_bf_mul<node>(with[i], by);
	} else for (size_t i : { 0u, 1u }) out[i] = op.is(tau::bf_add)
		? build_bf_add<node>((*l)[i], (*r)[i]) : build_bf_sub<node>((*l)[i], (*r)[i]);
	return out;
}

/// The square of x itself, in the order of its carrier.
template <NodeType node>
bool square_of(tref u, tref x) {
	using tau = tree<node>;
	const tau& op = tau::get(u)[0];
	return op.is(tau::bf_mul) && tau::subtree_equals(op.first(), op.second())
		&& tau::subtree_equals(tau::get(op.first())[0].get(), x);
}

/// Expose the comparisons that can change. In particular min(a,b) = t
/// says neither min(a,b) < t nor t < min(a,b). Comparing the operands
/// separately lets a constant witness settle its own comparison at once.
template <NodeType node>
tref compare_extrema(tref body, tref x) {
	using tau = tree<node>;
	auto extreme = [x](tref t) {
		return (is_child<node>(t, tau::bf_min) || is_child<node>(t, tau::bf_max))
			&& free_in<node>(t, x);
	};
	auto less = [&](auto& self, tref l, tref r) -> tref {
		poll_limits();
		const bool left = extreme(l);
		if (!left && !extreme(r)) return build_bf_lt<node>(
			tau::trim_right_sibling(l), tau::trim_right_sibling(r));
		const tau& op = tau::get(left ? l : r)[0];
		auto part = [&](tref m) { return left ? self(self, m, r) : self(self, l, m); };
		const tref a = part(op.first()), b = part(op.second());
		return left == op.is(tau::bf_min) ? tau::build_wff_or(a, b)
			: tau::build_wff_and(a, b);
	};
	auto split = [&](tref m) -> tref {
		if (!is_child<node>(m, tau::bf_lt) && !is_child<node>(m, tau::bf_eq))
			return m;
		const tau& op = tau::get(m)[0];
		const tref a = op.first(), b = op.second();
		const size_t type = find_ba_type<node>(m);
		if ((!extreme(a) && !extreme(b)) || !order_is_total<node>(a, b)
			|| !pack_type_has_arith_ops<node>(type)
			|| !pack_ends_order<node>(type)) return m;
		const tref lt = less(less, a, b);
		if (op.is(tau::bf_lt)) return lt;
		return tau::build_wff_neg(tau::build_wff_or(lt, less(less, b, a)));
	};
	return pre_order<node>(body).apply_unique_until_change(split, while_is_formula<node>);
}

template <NodeType node>
struct starts {
	using tau = tree<node>;
	using pair = std::array<tref, 2>;
	const tref x;
	// Starts walking up and starts walking down. Each list must cover
	// every literal, so choose a direction only after reading them all.
	const pair ends{ tau::_0(find_ba_type<node>(x)), tau::_1(find_ba_type<node>(x)) };
	std::array<subtree_set<node>, 2> points{};
	std::array<bool, 2> sufficient{ true, true };
	// Only the pass after the count, sweep and single comparison uses these.
	bool extended = false, smaller_square = false;
	tref period = nullptr, origin = nullptr;
	bool reversed = false;
	subtree_set<node> offsets{};

	/// Pull the two lists back through the dependent side. A step through
	/// a translation is a unit step on the circle, a reflection reverses
	/// it. At a widening or a clamp the child's wrap can instead jump:
	/// include its two ends as well. A projected cut outside a narrower
	/// domain can only add a redundant, legal sample.
	bool pull(tref literal, tref u, std::vector<pair> cuts) {
		while (true) {
			poll_limits();
			const tau& op = tau::get(u)[0];
			if (op.is(tau::variable)) {
				if (!tau::subtree_equals(op.get(), x)) return false;
				for (const auto& cut : cuts)
					for (size_t i : { 0u, 1u }) {
						points[i].insert(tau::trim_right_sibling(cut[i]));
						// A literal that can start elsewhere may still
						// always hold at this end (e.g. an interior hole).
						if (!extended && sufficient[i] && !tau::subtree_equals(cut[i], ends[i]))
							sufficient[i] = tau::get(simplify<node>(
								subst_var<node>(literal, x, ends[i]))).equals_T();
					}
				return true;
			}
			const size_t type = find_ba_type<node>(u);
			if (!pack_ends_order<node>(type)) return false;
			if (op.is(tau::bf_cast)) {
				u = op.first();
				const size_t from = find_ba_type<node>(u);
				if (!pack_ends_order<node>(from) || !pack_modular_width<node>(from)
					|| pack_modular_width<node>(from) > pack_modular_width<node>(type))
					return false;
				if (from == type) continue;
				for (auto& cut : cuts) for (tref& t : cut)
					t = build_bf_cast<node>(t, from);
				cuts.push_back({ tau::_0(from), tau::_1(from) });
				continue;
			}
			if (op.is(tau::bf_neg)) {
				for (auto& cut : cuts) {
					std::swap(cut[0], cut[1]);
					for (tref& t : cut) t = build_bf_neg<node>(t);
				}
				u = op.first();
				continue;
			}
			if (op.is(tau::bf_min) || op.is(tau::bf_max)) {
				cuts.push_back({ tau::_0(type), tau::_1(type) });
				for (tref a : op.children())
					if (free_in<node>(a, x) && !pull(literal, a, cuts)) return false;
				return true;
			}
			if (extended && (op.is(tau::bf_div) || op.is(tau::bf_shr)
				|| op.is(tau::bf_mod) || op.is(tau::bf_shl))) {
				const bool left = free_in<node>(op.first(), x);
				if (left == free_in<node>(op.second(), x)
					|| find_ba_type<node>(op.second()) != type) return false;
				const tref c = tau::trim_right_sibling(left ? op.second() : op.first());
				u = left ? op.first() : op.second();
				const tref one = pack_value_constant<node>(type, 1);
				const tref zero = tau::_0(type), top = tau::_1(type);
				if (!left && (op.is(tau::bf_shl) || op.is(tau::bf_shr))) {
					// All amounts from the width on give zero.
					cuts.clear();
					const size_t n = pack_modular_width<node>(type);
					for (size_t i = 0; i <= n; ++i) {
						poll_limits();
						const tref k = pack_value_constant<node>(type, i);
						cuts.push_back({ k, i == n ? top : k });
					}
				} else if (op.is(tau::bf_div) || op.is(tau::bf_shr)) {
					for (auto& [lo, hi] : cuts) {
						const tref next = build_bf_add<node>(hi, one);
						if (!left) {
							// c/u decreases from top at u = 0.
							// Zero thresholds are covered by the ends below.
							hi = build_bf_div<node>(c, build_bf_max<node>(lo, one));
							lo = build_bf_add<node>(build_bf_div<node>(c,
								build_bf_max<node>(next, one)), one);
						} else {
							auto first = [&](tref t) { return op.is(tau::bf_div)
								? build_bf_mul<node>(t, c) : build_bf_shl<node>(t, c); };
							lo = first(lo);
							hi = build_bf_sub<node>(first(next), one);
						}
					}
					// The range can stop short of either end of the circle.
					cuts.push_back({ zero, top });
				} else {
					// One period, possibly with many comparisons on it.
					if (!left) return false;
					const auto line = linear_in<node>(u, x);
					if (!line) return false;
					const auto [a, b] = *line;
					const bool reverse = tau::get(a).equals_1();
					if (!reverse && !tau::subtree_equals(a, one)) return false;
					const bool shift = op.is(tau::bf_shl);
					const tref d = shift ? build_bf_add<node>(build_bf_shr<node>(top, c), one) : c;
					if (period && (!tau::subtree_equals(period, d)
						|| reversed != reverse || !tau::subtree_equals(origin, b))) return false;
					period = d;
					origin = b;
					reversed = reverse;
					offsets.insert(zero);
					for (const auto& cut : cuts) {
						// ceil(t / 2^c) where the cut is reachable.
						const tref t = cut[0];
						offsets.insert(shift ? build_bf_add<node>(build_bf_shr<node>(
							build_bf_sub<node>(t, one), c), one) : t);
					}
					return true;
				}
				continue;
			}
			if (!op.is(tau::bf_add) && !op.is(tau::bf_sub)) return false;
			const bool left = free_in<node>(op.first(), x);
			if (left == free_in<node>(op.second(), x)) return false;
			const tref c = tau::trim_right_sibling(left ? op.second() : op.first());
			for (auto& cut : cuts) {
				if (!left && op.is(tau::bf_sub)) std::swap(cut[0], cut[1]);
				for (tref& t : cut) t = op.is(tau::bf_add) ? build_bf_sub<node>(t, c)
					: left ? build_bf_add<node>(t, c) : build_bf_sub<node>(c, t);
			}
			u = left ? op.first() : op.second();
		}
	}

	bool read(tref m) {
		if (!free_in<node>(m, x)) return true;
		if (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or)) {
			for (tref part : members<node>(m)) if (!read(part)) return false;
			return true;
		}
		const tref a = atom_of<node>(m);
		const bool eq = is_child<node>(a, tau::bf_eq);
		if (!eq && !is_child<node>(a, tau::bf_lt)) return false;
		const tau& op = tau::get(a)[0];
		const bool left = free_in<node>(op.first(), x);
		if (left == free_in<node>(op.second(), x)) return false;
		const tref t = tau::trim_right_sibling(left ? op.second() : op.first());
		const tref u = left ? op.first() : op.second();
		const size_t type = find_ba_type<node>(u);
		if (type != find_ba_type<node>(t) || !pack_ends_order<node>(type)
			|| !pack_type_has_arith_ops<node>(type)) return false;
		const bool neg = is_negated_atom<node>(m);
		if (extended && !eq && left != neg && square_of<node>(u, x)) {
			smaller_square = true;
			return true;
		}
		const tref one = pack_value_constant<node>(type, 1);
		pair cut;
		if (eq) cut = neg ? pair{ build_bf_add<node>(t, one), build_bf_sub<node>(t, one) }
			: pair{ t, t };
		else if (left == neg) // u >= t or t < u
			cut = { neg ? t : build_bf_add<node>(t, one), tau::_1(type) };
		else // u < t or t >= u
			cut = { tau::_0(type), neg ? t : build_bf_sub<node>(t, one) };
		return pull(m, u, { cut });
	}

	/// Intersect the ordinary intervals with a periodic condition or a
	/// preference for smaller squares. Every sample is checked in the body.
	bool finish() {
		points[0].insert(ends[0]);
		if (smaller_square) {
			if (period) return false;
			if (points[0].size() == 1) return true;
			// No downward start below top, so all other literals persist
			// upwards. Top squares to one. Only zero can improve on it.
			points[1].insert(ends[1]);
			if (points[1].size() != 1) return false;
			const size_t type = find_ba_type<node>(x), n = pack_modular_width<node>(type);
			points[0].clear();
			points[0].insert(ends[1]);
			points[0].insert(pack_modular_constant<node>(type,
				(-modular_word(n, 1).shl((n + 1) / 2)).to_bits()));
		} else if (period) {
			// Walk in increasing dividend order. Include its wrap, then
			// the current and next cycles of each ordinary start.
			auto back = [&](tref u) { return reversed ? build_bf_sub<node>(origin, u)
				: build_bf_sub<node>(u, origin); };
			if (reversed) points[0].swap(points[1]);
			points[0].insert(ends[reversed]);
			points[0].insert(back(ends[0]));
			const auto ordinary = points[0];
			const tref d = build_bf_max<node>(period, pack_value_constant<node>(
				find_ba_type<node>(x), 1));
			for (tref x0 : ordinary) {
				const tref p = reversed ? back(x0) : build_bf_add<node>(x0, origin);
				const tref base = build_bf_sub<node>(p, build_bf_mod<node>(p, d));
				for (tref r : offsets) {
					poll_limits();
					const tref v = build_bf_add<node>(base, r);
					points[0].insert(back(v));
					if (!tau::get(p).equals_0()) points[0].insert(back(build_bf_add<node>(v, period)));
				}
			}
		}
		return true;
	}
};

/// One open sweep, keeping its projection instead of testing it for 0
/// and 1. This can save a whole enumeration when the same x occurs in
/// an order and a bitwise operation. The sweep knows the LINEAR fragment
/// only. Its budget chooses a spelling, never whether to eliminate x.
template <NodeType node>
tref bit_projection(tref body, tref x) {
	using tau = tree<node>;
	using namespace blast_detail;
	if (!qbf_open_node_max || bdd_node_table_exhausted) return nullptr;
	const block vars = get_free_vars<node>(body);
	const size_t type = find_ba_type<node>(x);
	const size_t width = pack_modular_width<node>(type);
	if (!pack_ends_order<node>(type) || !free_in<node>(body, x)
		|| std::ranges::any_of(vars, [type](tref v) {
			return !tau::get(v).is(tau::variable) || find_ba_type<node>(v) != type;
		})) return nullptr;
	// No chains, foreign readings, captures or symbolic constants. The
	// binder unit guard checks the operators and their constant arguments.
	if (!is_pure_formula<node>(rewrap<node>(body, { x }))
		|| tau::get(body).find_top([type](tref n) {
			const tau& t = tau::get(n);
			return is_logical_or_functional_quant<node>(n)
				|| (t.is(tau::bf) && find_ba_type<node>(n) != type)
				|| (t.is(tau::ba_constant) && !pack_modular_bits<node>(type, n))
				|| t.is(tau::capture);
		})) return nullptr;
	const auto e = enumerate<node>(rewrap<node>(body, vars), vars.size());
	if (e.bits >= size_t{1} << sweep_options.shiftW) return nullptr;
	relational_products.clear();
	member_supports.clear();
	bdd_reset<Bool, sweep_options>();
	sweeper<node> s(e);
	const cap_and_clock_scope<node> cap(engine::V.size()
		+ std::min(qbf_open_node_max, SIZE_MAX - engine::V.size()), nullptr);
	const auto projected = s.quantified(body, s.bits_of({ x }), false);
	if (s.stopped()) return nullptr;

	// A shared subgraph is printed once per incoming edge. Charge both
	// children of every Shannon expansion, stopping at the cost of the
	// full list of instances. IDs -2 and -1 denote T and F.
	const uint64_t copies = uint64_t{1} << std::min<size_t>(width, 62);
	const uint64_t price = copies * std::min<uint64_t>(formula_size<node>(body),
		(UINT64_MAX / 2) / copies);
	std::vector<std::pair<tref, size_t>> bits(e.bits + 1);
	for (tref v : vars) if (!tau::subtree_equals(v, x))
		for (size_t i = 0; i < width; ++i) bits[s.id(v, i)] = { v, i };
	trefs written{ tau::_T(), tau::_F() };
	std::vector<uint64_t> size{ 0, 0 };
	auto at = [](long id) { return static_cast<size_t>(id + 2); };
	bool costly = false;
	const long root = projected->number_nodes([&](uint_t var, long high, long low) {
		poll_limits();
		if (costly) return;
		const auto [v, i] = bits[var];
		const uint64_t cost = size[at(high)] + size[at(low)] + 1;
		if (!v || cost > price) { costly = true; return; }
		const tref mask = pack_modular_constant<node>(type,
			modular_word(width, 1).shl(i).to_bits());
		const tref zero = build_bf_eq_0<node>(tau::build_bf_and(
			tau::get_typed(tau::bf, v, type), mask));
		written.push_back(tau::build_wff_or(
			tau::build_wff_and(tau::build_wff_neg(zero), written[at(high)]),
			tau::build_wff_and(zero, written[at(low)])));
		size.push_back(cost);
	});
	return costly ? nullptr : written[at(root)];
}

/// The power of two generating the same multiples as a, or zero for zero.
template <NodeType node>
tref lowest_bit(tref a) {
	return build_bf_and<node>(a, build_bf_sub<node>(tree<node>::_0(find_ba_type<node>(a)), a));
}

/// The bits a multiple of a must leave clear, all bits for a = 0.
template <NodeType node>
tref below_lowest(tref a) {
	return build_bf_sub<node>(lowest_bit<node>(a), pack_value_constant<node>(find_ba_type<node>(a), 1));
}

/// The two sides of the equation after collecting the terms in x.
template <NodeType node>
std::optional<std::array<tref, 2>> linear_equation(tref atom, tref x) {
	const auto& op = tree<node>::get(atom)[0];
	const auto l = linear_in<node>(op.first(), x), r = linear_in<node>(op.second(), x);
	if (!l || !r) return {};
	return std::array{ build_bf_sub<node>((*l)[0], (*r)[0]),
		build_bf_sub<node>((*r)[1], (*l)[1]) };
}

/// `ex x` of @p body where x stands in one comparison alone. For `a·x = e` over words
/// of n bits the multiples of a are those of its lowest bit, `a & -a`: it has a
/// solution iff no bit of e lies below that one, and for a = 0 iff e = 0. Every
/// x solves it iff a = 0 and e = 0 (take x = 0 and x = 1).
template <NodeType node>
tref one_comparison(tref body, tref x) {
	using tau = tree<node>;
	tref atom = nullptr;
	auto alone = [&](auto& self, tref m) -> bool {
		if (!free_in<node>(m, x)) return true;
		if (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or))
			return std::ranges::all_of(members<node>(m),
				[&](tref part) { return self(self, part); });
		const tref a = atom_of<node>(m);
		if (!is_child<node>(a, tau::bf_eq) && !is_child<node>(a, tau::bf_lt)) return false;
		if (!atom) atom = tau::trim_right_sibling(a);
		return tau::subtree_equals(atom, a);
	};
	if (!alone(alone, body) || !atom) return nullptr;
	const size_t type = find_ba_type<node>(atom);
	if (type != find_ba_type<node>(x) || !pack_ends_order<node>(type)
		|| !pack_type_has_arith_ops<node>(type)) return nullptr;
	const tau& op = tau::get(atom)[0];
	const bool eq = op.is(tau::bf_eq), left = free_in<node>(op.first(), x);
	const tref u = tau::trim_right_sibling(left ? op.first() : op.second());
	const tref t = tau::trim_right_sibling(left ? op.second() : op.first());
	const tref zero = tau::_0(type), one = pack_value_constant<node>(type, 1);
	const tau& f = tau::get(u)[0];
	tref some = nullptr, every = nullptr, lo = zero, hi = nullptr;
	if (const auto equation = eq ? linear_equation<node>(atom, x) : std::nullopt) {
		const auto [a, e] = *equation;
		some = build_bf_eq_0<node>(build_bf_and<node>(e, below_lowest<node>(a)));
		every = tau::build_wff_and(build_bf_eq_0<node>(a), build_bf_eq_0<node>(e));
	} else if (free_in<node>(t, x)) return nullptr;
	else if (square_of<node>(u, x)) {
		const size_t n = pack_modular_width<node>(type);
		if (eq) {
			// The first set bit is in an even position and the next
			// two bits, where present, are clear. Zero passes too.
			std::string odd(n, '0');
			for (size_t i = 1; i < n; i += 2) odd[n - 1 - i] = '1';
			const tref low = lowest_bit<node>(t);
			const tref six = pack_modular_constant<node>(type, modular_word(n, 6).to_bits());
			some = tau::build_wff_and(build_bf_eq_0<node>(build_bf_and<node>(
				low, pack_modular_constant<node>(type, odd))),
				build_bf_eq_0<node>(build_bf_and<node>(t, build_bf_mul<node>(low, six))));
			every = tau::_F();
		} else {
			// Above three bits the greatest square is -7 (mod 8 it is 1).
			hi = pack_modular_constant<node>(type,
				(n < 3 ? modular_word(n, 1) : -modular_word(n, n == 3 ? 4 : 7)).to_bits());
		}
	} else if (f.is(tau::bf_mod) && !free_in<node>(f.first(), x)
		&& tau::subtree_equals(tau::get(f.second())[0].get(), x)) {
		// Divisor zero gives the dividend. For any smaller remainder
		// the difference must exceed it and is itself a witness.
		hi = tau::trim_right_sibling(f.first());
		if (eq) {
			some = tau::build_wff_or(build_bf_eq<node>(hi, t),
				tau::build_wff_and(build_bf_lt<node>(t, hi),
					build_bf_lt<node>(t, build_bf_sub<node>(hi, t))));
			every = tau::build_wff_and(build_bf_eq_0<node>(hi), build_bf_eq_0<node>(t));
		}
	} else if ((f.is(tau::bf_div) || f.is(tau::bf_shr) || f.is(tau::bf_mod))
		&& tau::subtree_equals(tau::get(f.first())[0].get(), x)
		&& !free_in<node>(f.second(), x) && find_ba_type<node>(f.second()) == type) {
		// All values between the two ends occur, even for divisor zero.
		if (f.is(tau::bf_mod)) hi = build_bf_sub<node>(f.second(), one);
		else {
			lo = subst_var<node>(u, x, zero);
			hi = subst_var<node>(u, x, tau::_1(type));
		}
		if (eq) {
			some = tau::build_wff_neg(tau::build_wff_or(
				build_bf_lt<node>(t, lo), build_bf_lt<node>(hi, t)));
			every = tau::build_wff_and(build_bf_eq<node>(lo, t), build_bf_eq<node>(hi, t));
		}
	} else {
		const auto line = linear_in<node>(u, x);
		if (!line) return nullptr;
		const auto [a, b] = *line;
		const tref below = below_lowest<node>(a);
		lo = build_bf_and<node>(b, below);
		hi = build_bf_or<node>(b, build_bf_neg<node>(below));
	}
	if (!eq) {
		some = left ? build_bf_lt<node>(lo, t) : build_bf_lt<node>(t, hi);
		every = left ? build_bf_lt<node>(hi, t) : build_bf_lt<node>(t, lo);
	}
	return tau::build_wff_or(
		tau::build_wff_and(rewriter::replace<node>(body, atom, tau::_T()), some),
		tau::build_wff_and(rewriter::replace<node>(body, atom, tau::_F()),
			tau::build_wff_neg(every)));
}

/// The bits fixed by a positive equation. A conflict or a failed divisibility
/// test needs no guard here, as the original equation checks each sample.
template <NodeType node>
std::optional<std::array<tref, 2>> fixed_bits(tref m, tref x, bool& low_bits) {
	using tau = tree<node>;
	const size_t type = find_ba_type<node>(x), n = pack_modular_width<node>(type);
	if (!is_child<node>(m, tau::bf_eq) || find_ba_type<node>(m) != type
		|| !free_in<node>(m, x)) return {};
	const block X{ x };
	if (is_pure_equation<node>(m, &X)) {
		low_bits = false;
		const tref f = term_of<node>(m, regime::backed);
		auto at = [&](bool bit) { return term_handle<node>::convert_to_tau_terms(
			cofactor<node>(f, x, bit)); };
		const tref must = at(false), clear = at(true);
		if (free_in<node>(must, x) || free_in<node>(clear, x)) return {};
		return std::array{ build_bf_or<node>(must, clear), must };
	}
	const auto& op = tau::get(m)[0];
	const bool left = free_in<node>(op.first(), x);
	const auto& u = tau::get(left ? op.first() : op.second())[0];
	const tref t = tau::trim_right_sibling(left ? op.second() : op.first());
	if (u.is(tau::bf_shl) && tau::subtree_equals(tau::get(u.first())[0].get(), x)
		&& !free_in<node>(t, x) && !free_in<node>(u.second(), x)
		&& find_ba_type<node>(u.second()) == type)
		return std::array{ build_bf_shr<node>(tau::_1(type), u.second()),
			build_bf_shr<node>(t, u.second()) };
	const auto line = linear_equation<node>(m, x);
	if (!line) return {};
	const auto [a, e] = *line;
	const tref one = pack_value_constant<node>(type, 1);
	const tref h = lowest_bit<node>(a), d = build_bf_max<node>(h, one);
	const tref mask = build_bf_div<node>(build_bf_sub<node>(tau::_0(type), h), d);
	const tref odd = build_bf_div<node>(a, d);
	// As in modular_word::inverse, the error squares at each step.
	tref inv = odd;
	const tref two = build_bf_add<node>(one, one);
	for (size_t k = 3; k < n; k *= 2) {
		poll_limits();
		inv = build_bf_mul<node>(inv, build_bf_sub<node>(two, build_bf_mul<node>(odd, inv)));
	}
	return std::array{ mask, build_bf_and<node>(mask,
		build_bf_mul<node>(inv, build_bf_div<node>(e, d))) };
}

/// Starting at p, keep the prefix above the highest disagreeing fixed
/// bit, or increment it through the free bits. One is the least allowed
/// word at or above p whenever one exists.
template <NodeType node>
bool word_points(starts<node>& s, tref body, tref mask = nullptr, tref bits = nullptr) {
	using tau = tree<node>;
	const size_t type = find_ba_type<node>(s.x), n = pack_modular_width<node>(type);
	if (!pack_ends_order<node>(type)) return false;
	s.extended = true;
	if (!mask) mask = bits = s.ends[0];
	bool low_bits = true;
	const trefs parts = is_child<node>(body, tau::wff_and) ? members<node>(body) : trefs{ body };
	for (tref m : parts) {
		const auto fixed = fixed_bits<node>(m, s.x, low_bits);
		if (!fixed) {
			if (!s.read(m)) return false;
			continue;
		}
		mask = build_bf_or<node>(mask, (*fixed)[0]);
		bits = build_bf_or<node>(bits, (*fixed)[1]);
	}
	if (!s.finish()) return false;
	if (tau::get(mask).equals_0()) return true;
	if (s.period || s.smaller_square) return false;
	const tref one = pack_value_constant<node>(type, 1);
	const tref free = build_bf_neg<node>(mask);
	const auto ordinary = std::move(s.points[0]);
	s.points[0].clear();
	s.points[0].insert(bits);
	for (tref p : ordinary) {
		if (tau::get(p).equals_0()) continue;
		if (low_bits) {
			const tref v = build_bf_or<node>(build_bf_and<node>(p, free), bits);
			s.points[0].insert(v);
			s.points[0].insert(build_bf_add<node>(v, build_bf_add<node>(mask, one)));
			continue;
		}
		tref low = build_bf_xor<node>(build_bf_and<node>(p, mask), bits);
		for (size_t k = 1; k < n; k *= 2) {
			poll_limits();
			low = build_bf_or<node>(low, build_bf_shr<node>(low, pack_value_constant<node>(type, k)));
		}
		const tref first = build_bf_and<node>(p, build_bf_neg<node>(low));
		const tref next = build_bf_add<node>(build_bf_or<node>(build_bf_or<node>(p, low), mask), one);
		for (tref v : { first, next })
			s.points[0].insert(build_bf_or<node>(build_bf_and<node>(v, free), bits));
	}
	return true;
}

/// When the only observation of x is one product, take the product
/// itself as the variable. Its possible values are given by fixed low
/// bits, one class per possible valuation for a square.
template <NodeType node>
tref product_image(tref body, tref x) {
	using tau = tree<node>;
	const size_t type = find_ba_type<node>(x), n = pack_modular_width<node>(type);
	if (!pack_ends_order<node>(type)) return nullptr;
	const tref u = tau::get(body).find_top([&](tref t) {
		return is_child<node>(t, tau::bf_mul) && free_in<node>(t, x);
	});
	if (!u || find_ba_type<node>(u) != type || tau::get(body).find_top_until(
		[&](tref t) { return tau::subtree_equals(t, x) || is_logical_or_functional_quant<node>(t)
			|| is_temporal_quantifier<node>(t); },
		[&](tref t) { return tau::subtree_equals(t, u); })) return nullptr;
	const tref v = tau::get_typed(tau::bf, x, type);
	const tref test = rewriter::replace<node>(body, tau::trim_right_sibling(u), v);
	join_builder<node, false> some;
	auto take = [&](tref mask, tref bits) {
		starts<node> s{ x };
		if (!word_points(s, test, mask, bits)) return false;
		for (tref p : s.points[0]) {
			check_limits();
			// Even a redundant sample must belong to the image.
			const tref value = build_bf_or<node>(bits, build_bf_and<node>(p, build_bf_neg<node>(mask)));
			if (some.insert(simplify<node>(subst_var<node>(test, x, value)))) break;
		}
		return true;
	};
	if (square_of<node>(u, x)) {
		if (!take(tau::_1(type), tau::_0(type))) return nullptr;
		const modular_word one(n, 1);
		for (size_t i = 0; i < n && !some.decided(); i += 2)
			if (!take(pack_modular_constant<node>(type, (one.shl(i + 3) - one).to_bits()),
				pack_modular_constant<node>(type, one.shl(i).to_bits()))) return nullptr;
	} else {
		const auto line = linear_in<node>(u, x);
		if (!line) return nullptr;
		const tref mask = below_lowest<node>((*line)[0]);
		if (!take(mask, build_bf_and<node>(mask, (*line)[1]))) return nullptr;
	}
	return some.result();
}

/// A top bit is constant on each of two intervals. This also exposes
/// the ordinary operations inside the carrier spelling of signed ones.
template <NodeType node>
bool by_top_bit(tref body, tref x, subtree_set<node>& samples) {
	using tau = tree<node>;
	const size_t type = find_ba_type<node>(x), n = pack_modular_width<node>(type);
	if (n < 2 || !pack_ends_order<node>(type) || tau::get(body).find_top([](tref m) {
		return is_logical_or_functional_quant<node>(m) || is_temporal_quantifier<node>(m);
	})) return false;
	const tref count = pack_value_constant<node>(type, n - 1);
	trefs pending{ body };
	while (!pending.empty()) {
		poll_limits();
		const tref m = pending.back();
		pending.pop_back();
		const tref bit = tau::get(m).find_top([&](tref t) {
			if (!is_child<node>(t, tau::bf_shr) || find_ba_type<node>(t) != type) return false;
			const auto& op = tau::get(t)[0];
			return is_child<node>(op.first(), tau::variable)
				&& tau::subtree_equals(op.second(), count);
		});
		if (!bit) return false;
		const auto& op = tau::get(bit)[0];
		const tref low = build_bf_lt<node>(tau::trim_right_sibling(op.first()),
			pack_modular_constant<node>(type, modular_word(n, 1).shl(n - 1).to_bits()));
		for (bool high : { false, true }) {
			tref part = rewriter::replace<node>(m, tau::trim_right_sibling(bit),
				high ? pack_value_constant<node>(type, 1) : tau::_0(type));
			if (free_in<node>(bit, x)) part = tau::build_wff_and(part,
				high ? tau::build_wff_neg(low) : low);
			part = simplify<node>(to_canonically_factored_nnf<node>(fuse_constants<node>(part)));
			starts<node> s{ x };
			if (word_points(s, part))
				samples.insert(s.points[0].begin(), s.points[0].end());
			else pending.push_back(part);
		}
	}
	return true;
}

} // namespace turning_detail

template <NodeType node, typename Count>
tref turning_points(tref q, Count count) {
	using tau = tree<node>;
	const tref x = tau::trim_right_sibling(binder_var<node>(q));
	const size_t type = find_ba_type<node>(x);
	tref body = binder_body<node>(q);
	if (second_order::is_function_in<node>(body, x)) return q;
	const bool dual = binder_kind<node>(q) == tau_term_bdd<node>::all;
	body = normalize_operators<node>(body);
	const tref split = turning_detail::compare_extrema<node>(body, x);
	if (split != body) body = normalize_operators<node>(split);
	body = dual ? canonically_factored_neg<node>(body)
		: to_canonically_factored_nnf<node>(body);
	turning_detail::starts<node> s{ x };
	join_builder<node, false> some;
	auto ask = [&](tref v) {
		check_limits();
		return some.insert(simplify<node>(subst_var<node>(body, x, v)));
	};
	const subtree_set<node>* choices = nullptr;
	if (s.read(body)) {
		// If every satisfiable literal holds at one end, monotonicity of
		// the NNF makes that end alone a witness whenever there is one.
		for (size_t i : { 0u, 1u }) {
			if (s.sufficient[i]) s.points[i].clear();
			s.points[i].insert(s.ends[i]);
		}
		auto cost = [](const auto& ps) {
			return std::pair{ ps.size(), std::ranges::count_if(ps, [](tref p) {
				return !get_free_vars<node>(p).empty(); }) };
		};
		const auto& ps = s.points[cost(s.points[1]) < cost(s.points[0])];
		// If there are as many expressions as values, constants are cheaper.
		if (size_t(std::bit_width(ps.size())) <= pack_modular_width<node>(type)) choices = &ps;
	} else if (tref c = count(q); c != q) {
		return c;
	} else if (tref bits = turning_detail::bit_projection<node>(body, x)) {
		return dual ? canonically_factored_neg<node>(bits)
			: to_canonically_factored_nnf<node>(bits);
	} else if (tref one = turning_detail::one_comparison<node>(body, x)) {
		return dual ? canonically_factored_neg<node>(one) : one;
	} else if (tau::get(body).find_top([x](tref t) {
		const auto& b = tau::get(t);
		return b.is(tau::bf) && (b.child_is(tau::bf_mul) || b.child_is(tau::bf_div)
			|| b.child_is(tau::bf_mod) || b.child_is(tau::bf_shl) || b.child_is(tau::bf_shr))
			&& free_in<node>(t, x);
	})) {
		for (auto& ps : s.points) ps.clear();
		if (turning_detail::word_points(s, body)) choices = &s.points[0];
		else if (tref p = turning_detail::product_image<node>(body, x))
			return dual ? canonically_factored_neg<node>(p) : p;
		else {
			s.points[0].clear();
			if (turning_detail::by_top_bit<node>(body, x, s.points[0])) choices = &s.points[0];
		}
	}
	if (choices) {
		for (tref v : *choices) if (ask(v)) break;
	} else {
		// Finite expansion also covers mixed bitwise and order constraints.
		// Only constants move under any still opaque unit (e.g. always).
		for (tref v = pack_first_value<node>(type); v; ) {
			if (ask(v)) break;
			v = pack_next_value<node>(type, v).value();
		}
	}
	const tref out = some.result();
	return dual ? canonically_factored_neg<node>(out) : out;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_TMPL_H__
