// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The regions of revision_rule_bits.h for rules whose values all have few bits,
// and the formulas that say them again.

#ifndef __IDNI__TAU__REVISION_RULE_CODES_H__
#define __IDNI__TAU__REVISION_RULE_CODES_H__

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ltl_aba.h"
#include "revision_rule_bits.h"

namespace idni::tau_lang {

/// The window of the bits of what @p rules read, with room for the copies of a step;
/// nullopt when the values of a stream are not numbers of at most 64 bits.
template <NodeType node>
std::optional<code_window> window_of_rules(const trefs& rules, size_t& depth) {
	using tau = tree<node>;
	if (pack_widening_active<node>()) return std::nullopt;
	data_quantifier<node> dq;
	code_window w;
	for (tref f : rules) {
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			auto [it, fresh] = w.index.emplace(get_var_name<node>(v),
				w.streams.size());
			w.depth = std::max(w.depth,
				static_cast<size_t>(get_io_var_shift<node>(v)));
			if (!fresh) continue;
			code_window::stream s;
			s.name = it->first, s.input = is_input_stream<node>(v);
			s.tid = find_ba_type<node>(v), s.two = dq.is_two_element(v);
			s.group = w.streams.size();
			if (!s.two) {
				s.modular = s.width = pack_modular_width<node>(s.tid);
				if (!s.width || s.width > 64
					|| !pack_type_has_arith_ops<node>(s.tid))
						return std::nullopt;
			}
			w.streams.push_back(std::move(s));
		}
		for (tref c : tau::get(f).select_top(is_aba_comparison<node>)) {
			std::vector<size_t> read;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
				read.push_back(w.index.at(get_var_name<node>(v)));
			w.tie(read);
		}
	}
	depth = w.depth;
	w.depth = bit_regions::copies * (depth + 1) - 1;
	w.layout();
	return w;
}

template <NodeType node>
struct rule_codes : bit_regions {
	using tau = tree<node>;
	using base = bit_regions;

	rule_codes(const data_arena<node>& no_game, const code_window& w,
		size_t depth, data_game_bdd_size size = data_game_bdd_caps(true))
		: rule_codes(std::make_unique<code_regions<node>>(no_game, w, size.nodes,
			size.memo, true), by_name(w), depth) {}

	region said(tref f) {
		const auto x = codes->eval(f);
		if (!x) failed = true;
		if (x) made.insert_or_assign(*x, origin{ .text = f }), given.push_back(*x);
		// what it compares, at every step that can be read
		for (tref c : tau::get(f).select_all(is_aba_comparison<node>)) {
			if (reads_bound_value<node>(c)) continue;
			int_t first = std::numeric_limits<int_t>::max(), last = 0;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
				const int_t k = get_io_var_shift<node>(v);
				first = std::min(first, k), last = std::max(last, k);
			}
			for (int_t k = last - static_cast<int_t>(depth);
				k <= first && last <= static_cast<int_t>(depth); ++k)
			{
				const tref at = shift_io_vars<node>(c, k);
				if (const auto y = codes->eval(at); y && *y > data_bdd::T)
					compared.emplace(*y, at);
			}
		}
		return x.value_or(data_bdd::F);
	}
	region conj(region x, region y) {
		return from(tau::wff_and, x, y, base::conj(x, y)); }
	region disj(region x, region y) {
		return from(tau::wff_or, x, y, base::disj(x, y)); }
	region minus(region x, region y) {
		return from(tau::wff_neg, x, y, base::minus(x, y)); }
	void tick() const { check_limits(); }

	/// The formula that says @p x: as it was put together where that is short.
	tref shown(region x) {
		tref out = text(x).fm;
		if (auto y = codes->eval(out); !y || *y != x) failed = true;
		return out;
	}
	report& rep() { return codes->rep; }

private:
	// Where a region comes from: a formula, or two regions that are older.
	struct origin {
		tref text = nullptr;
		typename node::type op = tau::nul;
		region x = data_bdd::F, y = data_bdd::F;
	};
	// A formula and about how many comparisons it has.
	struct piece { tref fm; double size; };
	struct slot {
		size_t stream, back;
		auto operator<=>(const slot&) const = default;
	};
	std::unique_ptr<code_regions<node>> codes;
	// the streams of the window in the order of their names
	std::vector<size_t> at;
	std::unordered_map<region, origin> made;
	// the regions that came as formulas
	std::vector<region> given;
	// comparisons that a text can use: those of the rules at each step, and once
	// `derived`, those with what a value is equal to put in its place
	std::map<region, tref> compared;
	bool derived = false;
	std::unordered_map<region, piece> texts, texts_of_bits;
	std::unordered_map<region, double> shares;
	// the most comparisons of a text that goes by those of the rules
	static constexpr double most_compared = 12;

	rule_codes(std::unique_ptr<code_regions<node>> c, std::vector<size_t> names,
		size_t depth)
		: base(c->bdd, streams_of(c->w, names), depth,
			[&w = c->w, names](size_t s, size_t k, size_t b) {
				return w.var(names[s], k, b); }),
			codes(std::move(c)), at(std::move(names))
	{
		if (auto end = limits_deadline()) bdd.stop_at(*end);
	}

	static std::vector<size_t> by_name(const code_window& w) {
		std::vector<size_t> out;
		for (const auto& [_, s] : w.index) out.push_back(s);
		return out;
	}
	static std::vector<stream> streams_of(const code_window& w,
		const std::vector<size_t>& names)
	{
		std::vector<stream> out;
		for (size_t s : names) out.push_back({ w.streams[s].input,
			w.streams[s].width });
		return out;
	}

	region from(typename node::type op, region x, region y, region out) {
		made.try_emplace(x), made.try_emplace(y);
		made.try_emplace(out, origin{ nullptr, op, x, y });
		return out;
	}

	// Whether a formula names no value but those that `x` hangs on.
	auto names_only(region x) const {
		std::set<std::pair<std::string, int_t>> read;
		for (const slot& s : slots_of(x)) read.emplace(
			codes->w.streams[at[s.stream]].name, static_cast<int_t>(s.back));
		return [read = std::move(read)](tref f) {
			return std::ranges::all_of(tau::get(f).select_top(
				is_child<node, tau::io_var>), [&](tref v) {
					return read.contains({ get_var_name<node>(v),
						get_io_var_shift<node>(v) }); });
		};
	}

	// Who plays the text plays every stream it names, so it names those of `x` alone.
	piece text(region x) {
		if (x <= data_bdd::T) return { x ? tau::_T() : tau::_F(), 0 };
		if (auto it = texts.find(x); it != texts.end()) return it->second;
		const origin of = made[x];
		const auto fits = names_only(x);
		std::optional<piece> best;
		if (of.text && fits(of.text)) best = piece{ of.text, compared_in(of.text) };
		else best = whole(x);
		if (!best) {
			auto shorter = [&](std::optional<piece> y) {
				if (y && (!best || y->size < best->size)) best = y; };
			shorter(by_change(x));
			// a small change of a long text leaves it long
			if (!best || best->size <= 2 * most_compared)
				shorter(by_comparisons(x, data_bdd::T, most_compared));
		}
		if (!best && of.op != tau::nul) {
			const piece a = text(of.x), b = text(of.y);
			piece y{ of.op == tau::wff_or
				? tau::build_wff_or(a.fm, b.fm) : tau::build_wff_and(a.fm,
					of.op == tau::wff_and ? b.fm : tau::build_wff_neg(b.fm)),
				a.size + b.size };
			if (fits(y.fm)) best = y;
		}
		if (!best) derive(), best = by_comparisons(x, data_bdd::T, most_compared);
		const piece out = best ? *best : bit_by_bit(x);
		texts.emplace(x, out);
		return out;
	}

	tref value(const slot& s) const {
		const auto& x = codes->w.streams[at[s.stream]];
		const tref name = build_var_name<node>(x.name);
		return x.input
			? s.back ? tau::build_in_var_at_t_minus(name, s.back, x.tid)
				: tau::build_in_var_at_t(name, x.tid)
			: s.back ? tau::build_out_var_at_t_minus(name, s.back, x.tid)
				: tau::build_out_var_at_t(name, x.tid);
	}
	tref number(const slot& s, uint64_t n) const {
		const auto& x = codes->w.streams[at[s.stream]];
		return x.two ? codes->w.template named_value<node>(x.tid, n)
			: pack_value_constant<node>(x.tid, n);
	}

	// `x` as one comparison of two values, as a range of numbers, or as bits of
	// values that have to be so.
	std::optional<piece> whole(region x) {
		const auto read = slots_of(x);
		const slot a = *read.begin(), z = *read.rbegin();
		auto type = [&](const slot& s) {
			return codes->w.streams[at[s.stream]].tid; };
		if (read.size() == 2 && type(a) == type(z)) {
			const region alike = bit_circuits::same(bdd, bits_of(a), bits_of(z));
			if (x == alike)
				return piece{ tau::build_bf_eq(value(a), value(z)), 1 };
			if (x == bdd.neg(alike))
				return piece{ tau::build_bf_neq(value(a), value(z)), 1 };
		}
		if (read.size() == 1 && codes->w.streams[at[a.stream]].modular)
			for (bool out : { false, true })
				if (auto r = range(a, out ? bdd.neg(x) : x)) {
					if (out) r->fm = tau::build_wff_neg(r->fm);
					return r;
				}
		for (bool out : { false, true })
			if (auto r = fixed_bits(out ? bdd.neg(x) : x)) {
				if (out) r->fm = tau::build_wff_neg(r->fm);
				return r;
			}
		return std::nullopt;
	}
	std::optional<piece> fixed_bits(region of) {
		region x = of;
		while (x > data_bdd::T) {
			const auto n = bdd.nodes[x];
			if (n.lo != data_bdd::F && n.hi != data_bdd::F) return std::nullopt;
			x = n.lo == data_bdd::F ? n.hi : n.lo;
		}
		return bit_by_bit(of);
	}
	void derive() {
		if (std::exchange(derived, true)) return;
		const auto rules = compared;
		for (const auto& [_, equal] : rules) {
			const auto& op = tau::get(equal)[0];
			if (op.value.nt != tau::bf_eq) continue;
			for (size_t i = 0; i < 2; ++i) {
				tref v = op.child(i), is = op.child(1 - i);
				auto reads = [&](tref f) {
					return tau::get(f).find_top([&](tref n) {
						return tau::subtree_equals(n, v); }) != nullptr; };
				if (!is_child<node, tau::io_var>(v) || reads(is)) continue;
				for (const auto& [_, c] : rules) {
					if (c == equal || !reads(c)) continue;
					const tref at = rewriter::replace<node>(c,
						subtree_map<node, tref>{ { v, is } });
					if (const auto y = codes->eval(at); y && *y > data_bdd::T)
						compared.emplace(*y, at);
				}
			}
		}
	}
	size_t nodes_of(region x) const {
		std::set<region> seen;
		std::function<void(region)> go = [&](region n) {
			if (n > data_bdd::T && seen.insert(n).second)
				go(bdd.nodes[n].lo), go(bdd.nodes[n].hi);
		};
		go(x);
		return seen.size();
	}
	// The part of all values of the bits that `x` holds.
	double share_of(region x) {
		if (x <= data_bdd::T) return x;
		if (auto it = shares.find(x); it != shares.end()) return it->second;
		const double all = share_of(bdd.nodes[x].lo) + share_of(bdd.nodes[x].hi);
		return shares[x] = all / 2;
	}
	// What `x` says where `among` holds, by comparisons of the rules and with the
	// least value there is, no more than `most` of them.
	std::optional<piece> by_comparisons(region x, region among, double most) {
		const region in = bdd.conj(x, among);
		if (in == data_bdd::F) return piece{ tau::_F(), 0 };
		if (in == among) return piece{ tau::_T(), 0 };
		if (most < 1) return std::nullopt;
		std::map<region, tref> can;
		const auto fits = names_only(x);
		for (const auto& c : compared) if (fits(c.second)) can.insert(c);
		for (const slot& s : slots_of(in)) {
			const uint64_t n = end_of(s, in, false);
			can.emplace(is(s, n), tau::build_bf_eq(value(s), number(s, n)));
		}
		// how much is left open, the size of its diagrams, and the values read
		using weight = std::tuple<double, size_t, size_t>;
		weight least{ 2, 0, 0 };
		std::pair<region, tref> by{ data_bdd::F, nullptr };
		for (const auto& [c, fm] : can) {
			const region yes = bdd.conj(among, c),
				no = bdd.conj(among, bdd.neg(c));
			if (yes == data_bdd::F || no == data_bdd::F) continue;
			double share = 0;
			std::vector<region> open;
			for (const region side : { yes, no })
				if (const region of = bdd.conj(in, side);
					of != data_bdd::F && of != side)
						share += share_of(side), open.push_back(of);
			if (share > std::get<0>(least)) continue;
			weight n{ share, 0, tau::get(fm).select_all(
				is_child<node, tau::io_var>).size() };
			for (const region of : open) std::get<1>(n) += nodes_of(of);
			if (n < least) least = n, by = { c, fm };
		}
		if (!by.second || bdd.full) return std::nullopt;
		const tref no = tau::build_wff_neg(by.second);
		const auto a = by_comparisons(in, bdd.conj(among, by.first), most - 1);
		if (!a) return a;
		const auto b = by_comparisons(in, bdd.conj(among, bdd.neg(by.first)),
			most - 1 - a->size);
		if (!b) return b;
		// what holds beside the comparison can say it by itself
		for (const auto& [side, other] : { std::pair(&a, &b), std::pair(&b, &a) })
			if (tau::get((*other)->fm).equals_F())
				if (const auto y = codes->eval((*side)->fm);
					y && bdd.conj(*y, among) == in) return *side;
		// one side that says nothing more needs no comparison of its own
		const bool either = tau::get(a->fm).equals_T(),
			other = tau::get(b->fm).equals_T();
		return piece{ tau::build_wff_or(
			other ? a->fm : tau::build_wff_and(by.second, a->fm),
			either ? b->fm : tau::build_wff_and(no, b->fm)),
			a->size + b->size + (either || other ? 1 : 2) };
	}
	// What a formula given says, but for the values before and the inputs at which
	// `x` says something else, and what it says there.
	std::optional<piece> by_change(region x) {
		std::optional<piece> best;
		const auto fits = names_only(x);
		for (region from : given) {
			const tref was = made.at(from).text;
			if (!fits(was)) continue;
			const region at = outputs(bdd.neg(bdd.iff(x, from)), true);
			if (at == data_bdd::T) continue;
			const auto where = by_comparisons(at, data_bdd::T, most_compared);
			if (!where) continue;
			const auto now = by_comparisons(x, at, most_compared);
			if (!now) continue;
			// what was asked there can be asked besides where that is as much
			const bool apart = bdd.conj(bdd.conj(from, at), bdd.neg(x))
				!= data_bdd::F;
			piece out{ tau::build_wff_or(!apart ? was : tau::build_wff_and(was,
				tau::build_wff_neg(where->fm)),
				tau::build_wff_and(where->fm, now->fm)),
				compared_in(was) + now->size + where->size * (apart ? 2 : 1) };
			if (!best || out.size < best->size) best = std::move(out);
		}
		return best;
	}
	static double compared_in(tref f) {
		return static_cast<double>(tau::get(f).select_all(
			is_aba_comparison<node>).size()); }
	std::set<slot> slots_of(region x) const {
		std::set<slot> read;
		const auto vars = bdd.support(x);
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 0; k <= depth; ++k)
				for (size_t b = 0; b < streams[s].bits; ++b)
					if (vars.contains(var(s, k, b))) read.insert({ s, k });
		return read;
	}
	// The least value of `s` in `x`, or the greatest.
	uint64_t end_of(const slot& s, region x, bool greatest) {
		std::vector<bool> others = bits([&](size_t stream, size_t k) {
			return slot{ stream, k } != s; });
		x = bdd.quantify(x, others, true);
		uint64_t n = 0;
		for (size_t b = streams[s.stream].bits; b--; ) {
			const region one = bdd.var(var(s.stream, s.back, b));
			const region sided = bdd.conj(x, greatest ? one : bdd.neg(one));
			if (greatest == (sided != data_bdd::F)) n |= uint64_t{ 1 } << b;
			if (sided != data_bdd::F) x = sided;
		}
		return n;
	}
	region is(const slot& s, uint64_t n) {
		return bit_circuits::same(bdd, bits_of(s), constant(s, n)); }
	bit_circuits::bits constant(const slot& s, uint64_t n) const {
		bit_circuits::bits out;
		for (size_t b = 0; b < streams[s.stream].bits; ++b)
			out.push_back(n >> b & 1 ? data_bdd::T : data_bdd::F);
		return out;
	}
	bit_circuits::bits bits_of(const slot& s) const {
		bit_circuits::bits out;
		for (size_t b = 0; b < streams[s.stream].bits; ++b)
			out.push_back(bdd.var(var(s.stream, s.back, b)));
		return out;
	}
	std::optional<piece> range(const slot& s, region x) {
		const size_t wide = streams[s.stream].bits;
		const auto v = bits_of(s);
		const uint64_t least = end_of(s, x, false), most = end_of(s, x, true);
		if (x != bdd.conj(
			bdd.neg(bit_circuits::less(bdd, v, constant(s, least))),
			bdd.neg(bit_circuits::less(bdd, constant(s, most), v))))
				return std::nullopt;
		if (least == most)
			return piece{ tau::build_bf_eq(value(s), number(s, least)), 1 };
		const bool low = least > 0,
			high = most < (~uint64_t{ 0 } >> (64 - wide));
		const tref from = tau::build_bf_gteq(value(s), number(s, least)),
			to = tau::build_bf_lteq(value(s), number(s, most));
		const tref out = low && high ? tau::build_wff_and(from, to)
			: low ? from : to;
		// the order of a type need not be that of its bits
		if (const auto y = codes->eval(out); !y || *y != x) return std::nullopt;
		return piece{ out, 1. + (low && high) };
	}

	// The bits of `mask` of a value are those of `of`.
	tref some_bits(const slot& s, uint64_t mask, uint64_t of) const {
		const size_t wide = streams[s.stream].bits;
		if (mask == ~uint64_t{ 0 } >> (64 - wide))
			return tau::build_bf_eq(value(s), number(s, of));
		return tau::build_bf_eq(tau::build_bf_and(value(s), number(s, mask)),
			number(s, of));
	}
	piece bit_by_bit(region n) {
		if (n <= data_bdd::T) return { n ? tau::_T() : tau::_F(), 0 };
		if (auto it = texts_of_bits.find(n); it != texts_of_bits.end())
			return it->second;
		auto end = [&](region m, region stop) {
			return bdd.nodes[m].lo == stop || bdd.nodes[m].hi == stop; };
		piece out;
		const region stop = end(n, data_bdd::F) ? data_bdd::F : data_bdd::T;
		if (end(n, stop)) {
			// one after the other, bits that have to be so, or to be not so
			std::map<slot, std::pair<uint64_t, uint64_t>> bits;
			region m = n;
			while (m > data_bdd::T && end(m, stop)) {
				const auto x = bdd.nodes[m];
				const bool one = x.lo == stop;
				const auto [s, b] = bit_at(x.var);
				auto& [mask, of] = bits[s];
				mask |= uint64_t{ 1 } << b, of |= uint64_t{ one } << b;
				m = one ? x.hi : x.lo;
			}
			const piece rest = bit_by_bit(m);
			tref all = tau::_T();
			for (const auto& [s, x] : bits) all = tau::build_wff_and(all,
				some_bits(s, x.first, x.second));
			out = { stop == data_bdd::F ? tau::build_wff_and(all, rest.fm)
				: tau::build_wff_or(tau::build_wff_neg(all), rest.fm),
				static_cast<double>(bits.size()) + rest.size };
		} else {
			const auto x = bdd.nodes[n];
			const auto [s, b] = bit_at(x.var);
			const uint64_t mask = uint64_t{ 1 } << b;
			const piece one = bit_by_bit(x.hi), none = bit_by_bit(x.lo);
			out = { tau::build_wff_or(
				tau::build_wff_and(some_bits(s, mask, mask), one.fm),
				tau::build_wff_and(some_bits(s, mask, 0), none.fm)),
				2 + one.size + none.size };
		}
		texts_of_bits.emplace(n, out);
		return out;
	}
	std::pair<slot, size_t> bit_at(uint32_t v) const {
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 0; k <= depth; ++k)
				for (size_t b = 0; b < streams[s].bits; ++b)
					if (var(s, k, b) == v) return { { s, k }, b };
		return {};
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_CODES_H__
