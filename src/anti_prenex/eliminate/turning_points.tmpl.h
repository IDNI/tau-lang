// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_TMPL_H__
#include "turning_points.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "../../boolean_algebras/ba_pack_traits.h"
#include "../../global_limits.h"
#include "../../heuristics/modular_word.h"
#include "../../second_order/so_link.h"
#include "blast.h"

namespace idni::tau_lang::anti_prenexing {

namespace turning_detail {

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
						if (sufficient[i] && !tau::subtree_equals(cut[i], ends[i]))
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
	bool costly = false;
	const long root = projected->number_nodes([&](uint_t var, long high, long low) {
		poll_limits();
		if (costly) return;
		const auto [v, i] = bits[var];
		const uint64_t cost = size[high + 2] + size[low + 2] + 1;
		if (!v || cost > price) { costly = true; return; }
		const tref mask = pack_modular_constant<node>(type,
			modular_word(width, 1).shl(i).to_bits());
		const tref zero = build_bf_eq_0<node>(tau::build_bf_and(
			tau::get_typed(tau::bf, v, type), mask));
		written.push_back(tau::build_wff_or(
			tau::build_wff_and(tau::build_wff_neg(zero), written[high + 2]),
			tau::build_wff_and(zero, written[low + 2])));
		size.push_back(cost);
	});
	return costly ? nullptr : written[root + 2];
}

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
	if (op.is(tau::variable))
		return line{ pack_value_constant<node>(type, 1), zero };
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

/// `ex x` of @p body where x stands in one equation alone, `a·x = e` over words
/// of n bits. The multiples of a are those of its lowest bit, `a & -a`: it has a
/// solution iff no bit of e lies below that one, and for a = 0 iff e = 0. Every
/// x solves it iff a = 0 and e = 0 (take x = 0 and x = 1).
template <NodeType node>
tref linear_equation(tref body, tref x) {
	using tau = tree<node>;
	tref equation = nullptr;
	auto alone = [&](auto& self, tref m) -> bool {
		if (!free_in<node>(m, x)) return true;
		if (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or))
			return std::ranges::all_of(members<node>(m),
				[&](tref part) { return self(self, part); });
		const tref a = atom_of<node>(m);
		if (!is_child<node>(a, tau::bf_eq)) return false;
		if (!equation) equation = tau::trim_right_sibling(a);
		return tau::subtree_equals(equation, a);
	};
	if (!alone(alone, body) || !equation) return nullptr;
	const size_t type = find_ba_type<node>(equation);
	if (!pack_ends_order<node>(type) || !pack_type_has_arith_ops<node>(type))
		return nullptr;
	const tau& op = tau::get(equation)[0];
	const auto l = linear_in<node>(op.first(), x);
	const auto r = linear_in<node>(op.second(), x);
	if (!l || !r) return nullptr;
	const tref a = build_bf_sub<node>((*l)[0], (*r)[0]);
	const tref e = build_bf_sub<node>((*r)[1], (*l)[1]);
	const tref below = build_bf_sub<node>(build_bf_and<node>(a,
		build_bf_sub<node>(tau::_0(type), a)), pack_value_constant<node>(type, 1));
	const tref some = build_bf_eq_0<node>(build_bf_and<node>(e, below));
	const tref every = tau::build_wff_and(build_bf_eq_0<node>(a), build_bf_eq_0<node>(e));
	return tau::build_wff_or(
		tau::build_wff_and(rewriter::replace<node>(body, equation, tau::_T()), some),
		tau::build_wff_and(rewriter::replace<node>(body, equation, tau::_F()),
			tau::build_wff_neg(every)));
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
	} else if (tref one = turning_detail::linear_equation<node>(body, x)) {
		return dual ? canonically_factored_neg<node>(one) : one;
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
