// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The regions of revision_rule_bits.h for rules whose values all have few bits or
// are of an atomless algebra, and the formulas that say them again.

#ifndef __IDNI__TAU__REVISION_RULE_CODES_H__
#define __IDNI__TAU__REVISION_RULE_CODES_H__

#include <algorithm>
#include <bit>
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

/// Numbers the values of the streams @p of, whose type is infinite, that the
/// comparisons @p read only compare for equality: 0, 1, the constants, and more for the
/// values beside them, one that is none of these among them (step_regions::other).
/// False when it is not decided that no two constants are equal.
template <NodeType node>
bool number_values(code_window& w, const std::vector<size_t>& of, const trefs& read,
	report& rep)
{
	using tau = tree<node>;
	const size_t tid = w.streams[of[0]].tid;
	trefs values{ build_bf_f_type<node>(tid), build_bf_t_type<node>(tid) };
	for (tref cmp : read) for (tref c : tau::get(cmp).select_top(is_set_constant<node>)) {
		if (std::ranges::any_of(values, [&](tref x) {
			return tau::subtree_equals(x, c); })) continue;
		for (tref x : values) {
			auto same = normalize_non_temp<node>(tau::build_bf_eq(x, c));
			const bool other = same.has_value() && same.value()
				&& tau::get(same.value()).equals_F();
			rep.append(std::move(same).report());
			if (!other) return false;
		}
		values.push_back(c);
	}
	auto& named = w.named[tid];
	for (tref x : values) named.push_back(tau::geth(x));
	for (size_t s : of) w.streams[s].width = static_cast<size_t>(std::bit_width(
		values.size() + of.size() * (w.depth + 1)));
	return true;
}

/// The window of the bits of what @p rules read, with room for the copies of a step
/// where no value is read as a set; nullopt when the values of a stream are neither
/// of an atomless algebra nor numbers of at most 64 bits, or comparisons relate too
/// many sets. With @p numbers the values of an atomless algebra that are only compared
/// for equality are numbered.
template <NodeType node>
std::optional<code_window> window_of_rules(const trefs& rules, size_t& depth,
	report& rep, bool numbers)
{
	using tau = tree<node>;
	if (pack_widening_active<node>()) return std::nullopt;
	data_quantifier<node> dq;
	code_window w;
	std::set<size_t> of_sets;
	// the comparisons of sets, by a stream they read
	std::vector<std::pair<size_t, tref>> relate;
	for (tref f : rules) {
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			auto [it, fresh] = w.index.emplace(get_var_name<node>(v),
				w.streams.size());
			const auto back = static_cast<size_t>(get_io_var_shift<node>(v));
			w.depth = std::max(w.depth, back);
			if (fresh) {
				code_window::stream s;
				s.name = it->first, s.input = is_input_stream<node>(v);
				s.tid = find_ba_type<node>(v), s.two = dq.is_two_element(v);
				s.group = w.streams.size();
				if (!s.two && pack_type_is_atomless<node>(s.tid))
					of_sets.insert(s.group);
				else if (!s.two) {
					s.modular = s.width = pack_modular_width<node>(s.tid);
					if (!s.width || s.width > 64
						|| !pack_type_has_arith_ops<node>(s.tid))
							return std::nullopt;
				}
				w.streams.push_back(std::move(s));
			}
			auto& reach = w.streams[it->second].reach;
			reach = std::max(reach, back);
		}
		for (tref c : tau::get(f).select_top(is_aba_comparison<node>)) {
			std::vector<size_t> read;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
				read.push_back(w.index.at(get_var_name<node>(v)));
			w.tie(read);
			if (!read.empty() && of_sets.contains(read[0]))
				relate.emplace_back(read[0], c);
		}
	}
	// per type, the streams whose values are numbered, and their comparisons
	std::map<size_t, std::pair<std::vector<size_t>, trefs>> numbered;
	for (size_t of : of_sets) {
		if (w.streams[of].group != of) continue;
		code_window::set_group g;
		trefs read;
		for (const auto& [s, c] : relate)
			if (w.streams[s].group == of) read.push_back(c);
		if (numbers && std::ranges::all_of(read, [](tref c) {
			bool equal = false, flip = false;
			return code_equality<node>(c, equal, flip, true) && !flip; }))
		{
			auto& [streams, all] = numbered[w.streams[of].tid];
			for (size_t s : of_sets)
				if (w.streams[s].group == of) streams.push_back(s);
			all.insert(all.end(), read.begin(), read.end());
			continue;
		}
		for (size_t s : of_sets) if (w.streams[s].group == of) {
			w.streams[s].set = w.sets.size();
			for (size_t k = 0; k <= w.streams[s].reach; ++k)
				g.slots.emplace_back(s, k);
		}
		// an equation is written for the last one it reads: the outputs of the step
		std::ranges::sort(g.slots, {}, [&](const auto& x) {
			return std::tuple{ w.depth - x.second, !w.streams[x.first].input, x.first }; });
		// and a value beside them (step_regions::set_values)
		if (!set_constants<node>(g, read, w.streams[of].tid, max_set_values - 1,
			rep)) return std::nullopt;
		g.cells.values = { g.constants, g.constants,
			g.constants + g.slots.size() + 1 };
		w.sets.push_back(std::move(g));
	}
	depth = w.depth;
	if (w.sets.empty()) w.depth = bit_regions::copies * (depth + 1) - 1;
	for (const auto& [_, x] : numbered)
		if (!number_values<node>(w, x.first, x.second, rep)) return std::nullopt;
	w.layout();
	return w;
}

/// The regions R of revision_rule_bits.h, and the formulas for them.
template <NodeType node, typename R>
struct rule_codes : R {
	using tau = tree<node>;
	using base = R;
	using region = typename R::region;
	using typename R::stream, typename R::set_values;
	using R::bdd, R::streams, R::depth, R::var, R::sets, R::failed;
	using R::top, R::bottom, R::neg, R::outputs;

	rule_codes(const data_arena<node>& no_game, const code_window& w,
		size_t depth, data_game_bdd_size size = data_game_bdd_caps(true))
		: rule_codes(std::make_unique<code_regions<node>>(no_game, w, size.nodes,
			size.memo, true), by_name(w), depth) {}

	region said(tref f) {
		const auto x = read(f);
		if (!x) failed = true;
		if (x) made.insert_or_assign(*x, origin{ .text = f }), given.push_back(*x);
		// what it compares, at every step that can be read
		for (tref c : tau::get(f).select_all(is_aba_comparison<node>)) {
			if (reads_bound_value<node>(c)) continue;
			int_t first = static_cast<int_t>(depth), last = 0;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
				const int_t k = get_io_var_shift<node>(v);
				first = std::min(first, k), last = std::max(last, k);
			}
			for (int_t k = last - static_cast<int_t>(depth);
				k <= first && last <= static_cast<int_t>(depth); ++k)
			{
				const tref at = shift_io_vars<node>(c, k);
				if (const auto y = read(at); y && !says_nothing(*y))
					compared.emplace(*y, at);
			}
		}
		return x.value_or(bottom());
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
		if (auto y = read(out); !y || *y != x) failed = true;
		return out;
	}
	const std::string& name_of_output(size_t i) const {
		return codes->w.streams[at[base::outs[i]]].name; }
	/// @p f without what says nothing where @p among holds, which other streams than
	/// those here can stand in. With @p of_inputs only what the inputs tell is left
	/// out: that is quick for a long rule too, also where nearly all inputs are among.
	tref simplified(tref f, region among, bool of_inputs = false) {
		return where_it_counts(f, among, of_inputs).second; }
	report& rep() { return codes->rep; }

private:
	// Where a region comes from: a formula, or two regions that are older.
	struct origin {
		tref text = nullptr;
		typename node::type op = tau::nul;
		region x = data_bdd::F, y = data_bdd::F;
	};
	using R::over, R::reads, R::some_cell;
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
				return w.var(names[s], k, b); }, sets_of(c->w, names)),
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
		for (size_t s : names) {
			const auto& x = w.streams[s];
			const auto width = static_cast<unsigned short>(x.width);
			const bool bits = x.set == SIZE_MAX, below_0 = bits && x.modular
				&& pack_type_of_reading<node>(x.tid, true, width) == x.tid
				&& pack_type_of_reading<node>(x.tid, false, width) != x.tid;
			out.push_back({ x.input, bits ? x.width : 0, below_0,
				bits && !x.two && !x.modular });
		}
		return out;
	}
	static std::vector<set_values> sets_of(const code_window& w,
		const std::vector<size_t>& names)
	{
		std::vector<set_values> out;
		for (const auto& g : w.sets) {
			out.push_back({ g.cells, g.constants, {} });
			for (const auto& [s, k] : g.slots) out.back().slots.emplace_back(
				std::ranges::find(names, s) - names.begin(), k);
		}
		return out;
	}

	std::optional<region> read(tref f) {
		auto x = codes->eval(f);
		if (x) x = base::conj(*x, top());
		return x;
	}
	bool says_nothing(region x) const { return x == bottom() || x == top(); }

	region from(typename node::type op, region x, region y, region out) {
		made.try_emplace(x), made.try_emplace(y);
		made.try_emplace(out, origin{ nullptr, op, x, y });
		return out;
	}

	// Whether a formula names no value but those that `x` hangs on.
	auto names_only(region x) {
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
		if (says_nothing(x)) return { x == top() ? tau::_T() : tau::_F(), 0 };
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
				shorter(by_comparisons(x, top(), most_compared));
		}
		if (!best && of.op != tau::nul) {
			const piece a = text(of.x), b = text(of.y);
			piece y{ of.op == tau::wff_or
				? tau::build_wff_or(a.fm, b.fm) : tau::build_wff_and(a.fm,
					of.op == tau::wff_and ? b.fm : tau::build_wff_neg(b.fm)),
				a.size + b.size };
			if (fits(y.fm)) best = y;
		}
		if (!best) derive(), best = by_comparisons(x, top(), most_compared);
		const piece out = best ? *best : in_full(x);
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
		return x.modular && !x.two ? pack_value_constant<node>(x.tid, n)
			: codes->w.template named_value<node>(x.tid, n);
	}

	// What `x`, which reads no set, says of the bits.
	region bits_alone(region x) const {
		std::vector<bool> cells;
		for (const set_values& g : sets) for (size_t c = 0; c < g.size(); ++c) {
			if (g.var(c) >= cells.size()) cells.resize(g.var(c) + 1);
			cells[g.var(c)] = true;
		}
		return bdd.quantify(x, cells, true);
	}
	// However many comparisons it takes.
	piece in_full(region x) {
		if (std::ranges::none_of(slots_of(x), [&](const slot& s) {
			return of_sets(s) || is_numbered(s); }))
				return bit_by_bit(bits_alone(x));
		return by_comparisons(x, top(), std::numeric_limits<double>::infinity())
			.value_or(piece{ tau::_F(), 0 });
	}
	bool of_sets(const slot& s) const { return !streams[s.stream].bits; }
	bool is_numbered(const slot& s) const { return streams[s.stream].numbered; }
	// How many numbers of `s`, the first ones, stand for one value each.
	size_t named(const slot& s) const {
		return codes->w.named_count(codes->w.streams[at[s.stream]].tid); }

	// The equation that holds in all of `x` and says the most of the sets of the group
	// `g`; nullopt when none does.
	std::optional<std::pair<region, tref>> equation(region x, size_t g) {
		const set_values& of = sets[g];
		// per cell, whether it is empty in all of `x`: 1, or 0, or 2 for one that
		// always is
		std::string empty(of.size(), '2');
		uint32_t vars = 0;
		for (size_t c = 0; c < of.size(); ++c) vars = std::max(vars, of.var(c) + 1);
		const auto none = bdd.false_in(x, vars);
		for (size_t c = 0; c < of.size(); ++c) if (!of.is_empty(c))
			empty[c] = none[of.var(c)] ? '1' : '0';
		if (empty.find('1') == empty.npos) return std::nullopt;
		return says(empty, g);
	}
	// The equation that says that the cells marked with 1 are empty, where no value
	// can have those marked with 2.
	std::pair<region, tref> says(std::string cells, size_t g) {
		const region out = neg(some_cell(sets[g], [&](size_t c) {
			return cells[c] == '1'; }));
		auto [value, none, one] = halves(cells, g);
		while (!value) cells = none, std::tie(value, none, one) = halves(cells, g);
		const auto apart = opposite(none, one);
		const tref fm = apart ? tau::build_bf_eq(value, term(*apart, g))
			: tau::build_bf_eq_0(term(cells, g));
		// it can name a constant put together from those of the rules
		codes->parts_read.try_emplace(fm, out);
		codes->parts_read.try_emplace(tau::build_wff_neg(fm), neg(out));
		return { out, fm };
	}
	// The set of those cells as a term.
	tref term(const std::string& cells, size_t g) {
		const auto& set = codes->w.sets[g];
		const size_t type = codes->w.streams[set.slots[0].first].tid;
		if (cells.find('1') == cells.npos) return build_bf_f_type<node>(type);
		if (cells.find('0') == cells.npos) return build_bf_t_type<node>(type);
		// what lies outside of one side of `value`, or with `whole` that side and
		// more; nullptr when it is neither
		auto beside = [&](tref value, auto&& inside, bool whole) -> tref {
			for (bool side : { false, true }) {
				std::string rest = cells;
				bool all = true, tells = false;
				for (size_t c = 0; c < cells.size(); ++c) if (inside(c) == side) {
					all = all && cells[c] != (whole ? '0' : '1');
					tells = tells || cells[c] == (whole ? '1' : '0');
					rest[c] = '2';
				}
				if (!all || !tells) continue;
				const tref is = side == whole ? value : tau::build_bf_neg(value);
				return whole ? tau::build_bf_or(is, term(rest, g))
					: tau::build_bf_and(is, term(rest, g));
			}
			return nullptr;
		};
		for (size_t i = set.constants; cells.size() >> i > 1; ++i)
			if (tref x = beside(value_at(i, g), [&](size_t c) -> bool {
				return c >> i & 1; }, false)) return x;
		// cells of the constants alone are one constant
		const bool alone = cells.size() == set.atoms.size();
		for (bool whole : { false, true }) if (alone || !whole)
			for (const auto& [name, atoms] : set.named)
				if (tref x = beside(name->get(), [&](size_t c) -> bool {
					return atoms[c % atoms.size()]; }, whole))
						return alone ? fuse_constants<node>(x) : x;
		if (alone) for (const auto& [name, atoms] : set.named) {
			std::string none = cells, one = cells;
			for (size_t c = 0; c < cells.size(); ++c) (atoms[c] ? none : one)[c] = '2';
			if (none.find_first_not_of('2') == none.npos
				|| one.find_first_not_of('2') == one.npos) continue;
			const tref x = name->get();
			return fuse_constants<node>(tau::build_bf_or(
				tau::build_bf_and(x, term(one, g)),
				tau::build_bf_and(tau::build_bf_neg(x), term(none, g))));
		}
		const auto [value, none, one] = halves(cells, g);
		if (!value) return term(none, g);
		if (const auto apart = opposite(none, one))
			return tau::build_bf_xor(value, term(*apart, g));
		if (one.find('0') == one.npos) return tau::build_bf_or(value, term(none, g));
		if (none.find('0') == none.npos)
			return tau::build_bf_or(tau::build_bf_neg(value), term(one, g));
		return tau::build_bf_or(tau::build_bf_and(value, term(one, g)),
			tau::build_bf_and(tau::build_bf_neg(value), term(none, g)));
	}
	// The last slot of the group where it tells the cells apart, with those outside of
	// it and those inside; no value where it does not, with the cells of either side.
	std::tuple<tref, std::string, std::string> halves(const std::string& cells, size_t g) {
		std::string none = cells.substr(0, cells.size() / 2),
			one = cells.substr(cells.size() / 2), either = none;
		bool alike = true;
		for (size_t c = 0; c < none.size(); ++c) {
			if (none[c] == '2') either[c] = one[c];
			alike = alike && (none[c] == '2' || one[c] == '2' || none[c] == one[c]);
		}
		const auto i = static_cast<size_t>(std::bit_width(one.size()) - 1);
		if (alike) return { nullptr, either, either };
		return { value_at(i, g), none, one };
	}
	tref value_at(size_t i, size_t g) const {
		const auto& [s, k] = sets[g].slots[i - sets[g].constants];
		return value({ s, k });
	}
	// The cells of `none` where those of `one` are the others.
	static std::optional<std::string> opposite(std::string none, const std::string& one) {
		for (size_t c = 0; c < none.size(); ++c)
			if (none[c] == '2' && one[c] != '2') none[c] = one[c] == '1' ? '0' : '1';
			else if (none[c] == one[c] && one[c] != '2') return std::nullopt;
		return none;
	}

	// `x` as one comparison of two values, as a range of numbers, or as bits of
	// values that have to be so.
	std::optional<piece> whole(region x) {
		for (size_t g = 0; g < sets.size(); ++g) for (bool out : { false, true })
			if (const auto e = equation(out ? neg(x) : x, g);
				e && e->first == (out ? neg(x) : x))
					return piece{ out ? tau::build_wff_neg(e->second)
						: e->second, 1 };
		const auto read = slots_of(x);
		if (std::ranges::any_of(read, [&](const slot& s) { return of_sets(s); }))
			return std::nullopt;
		x = bits_alone(x);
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
		if (std::ranges::any_of(read, [&](const slot& s) { return is_numbered(s); })) {
			for (uint64_t n = 0; read.size() == 1 && n < named(a); ++n)
				for (bool out : { false, true })
					if ((out ? bdd.neg(x) : x) == is(a, n)) return piece{ out
						? tau::build_bf_neq(value(a), number(a, n))
						: tau::build_bf_eq(value(a), number(a, n)), 1 };
			return std::nullopt;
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
				if (!is_child<node, tau::io_var>(tau::trim(v)) || reads(is))
					continue;
				for (const auto& [_, c] : rules) {
					if (c == equal || !reads(c)) continue;
					const tref at = rewriter::replace<node>(c,
						subtree_map<node, tref>{ { v, is } });
					if (const auto y = read(at); y && !says_nothing(*y))
						compared.emplace(*y, at);
				}
			}
		}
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
		if (in == bottom()) return piece{ tau::_F(), 0 };
		if (in == among) return piece{ tau::_T(), 0 };
		if (most < 1) return std::nullopt;
		std::map<region, tref> can;
		const auto fits = names_only(x);
		for (const auto& c : compared) if (fits(c.second)) can.insert(c);
		for (size_t g = 0; g < sets.size(); ++g)
			for (const region y : { in, bdd.conj(among, neg(in)) })
				if (const auto e = equation(y, g); e && fits(e->second))
					can.insert(*e);
		const auto slots = slots_of(in);
		for (const slot& s : slots) {
			if (of_sets(s)) continue;
			if (is_numbered(s)) {
				for (uint64_t n = 0; n < named(s); ++n)
					can.emplace(base::conj(is(s, n), top()),
						tau::build_bf_eq(value(s), number(s, n)));
				for (const slot& z : slots) if (z < s && is_numbered(z)
					&& codes->w.streams[at[z.stream]].group
						== codes->w.streams[at[s.stream]].group)
							can.emplace(base::conj(bit_circuits::same(bdd, bits_of(z),
								bits_of(s)), top()), tau::build_bf_eq(value(z), value(s)));
				continue;
			}
			const uint64_t n = end_of(s, in, false);
			can.emplace(base::conj(is(s, n), top()),
				tau::build_bf_eq(value(s), number(s, n)));
		}
		// those that leave the least open, with the regions they leave open
		struct choice { region is; tref fm; std::vector<region> open; };
		std::vector<choice> best;
		double least = 2;
		auto weigh = [&](region c, tref fm) {
			const region yes = bdd.conj(among, c),
				no = bdd.conj(among, bdd.neg(c));
			if (yes == data_bdd::F || no == data_bdd::F) return;
			double share = 0;
			std::vector<region> open;
			for (const region side : { yes, no })
				if (const region of = bdd.conj(in, side);
					of != data_bdd::F && of != side)
						share += share_of(side), open.push_back(of);
			if (share > least) return;
			if (share < least) least = share, best.clear();
			best.push_back({ c, fm, std::move(open) });
		};
		for (const auto& [c, fm] : can) weigh(c, fm);
		// one cell of the values read tells apart what no equation does
		if (best.empty()) for (size_t g = 0; g < sets.size(); ++g) {
			size_t read = (size_t{ 1 } << sets[g].constants) - 1;
			for (const auto& [s, k] : sets[g].slots) if (reads(in, sets[g],
				sets[g].value(s, k))) read |= size_t{ 1 } << sets[g].value(s, k);
			// where none is read the one cell is all there is
			for (size_t c = 0; read && c <= read; ++c)
				if ((c & read) == c && !sets[g].is_empty(c))
			{
				std::string one(sets[g].size(), '0');
				for (size_t p = 0; p < one.size(); ++p)
					if (sets[g].is_empty(p)) one[p] = '2';
					else if ((p & read) == c) one[p] = '1';
				const auto e = says(one, g);
				weigh(e.first, e.second);
			}
		}
		if (best.empty() || bdd.full) return std::nullopt;
		// of these the one with the smallest diagrams, and then the fewest values read
		const auto& by = best.size() == 1 ? best[0] : *std::ranges::min_element(best,
			{}, [&](const choice& x) {
				size_t nodes = 0;
				for (const region of : x.open) nodes += bdd.each_node(of, [](const auto&) {});
				return std::pair{ nodes, tau::get(x.fm).select_all(
					is_child<node, tau::io_var>).size() };
			});
		const tref no = tau::build_wff_neg(by.fm);
		const auto a = by_comparisons(in, bdd.conj(among, by.is), most - 1);
		if (!a) return a;
		const auto b = by_comparisons(in, bdd.conj(among, bdd.neg(by.is)),
			most - 1 - a->size);
		if (!b) return b;
		// what holds beside the comparison can say it by itself
		for (const auto& [side, other] : { std::pair(&a, &b), std::pair(&b, &a) })
			if (tau::get((*other)->fm).equals_F())
				if (const auto y = read((*side)->fm);
					y && bdd.conj(*y, among) == in) return *side;
		// one side that says nothing more needs no comparison of its own
		const bool either = tau::get(a->fm).equals_T(),
			other = tau::get(b->fm).equals_T();
		return piece{ tau::build_wff_or(
			other ? a->fm : tau::build_wff_and(by.fm, a->fm),
			either ? b->fm : tau::build_wff_and(no, b->fm)),
			a->size + b->size + (either || other ? 1 : 2) };
	}
	// What a formula given says, but for the values before and the inputs at which
	// `x` says something else: of the one with the fewest of these.
	std::optional<piece> by_change(region x) {
		const auto fits = names_only(x);
		region from = x, at = top();
		for (region y : given) if (fits(made.at(y).text))
			if (const region other = outputs(bdd.exor(x, y), true);
				share_of(other) < share_of(at)) from = y, at = other;
		// a value that hardly ever makes both say the same is not asked for: where
		// i1 = 1 sets o1 to 3 in place of i2, they do so at i1 = 1 && i2 = 3 too
		for (const slot& s : slots_of(at))
			if (const region wide = over(at, true, [&](size_t stream, size_t k) {
				return slot{ stream, k } == s; });
				share_of(wide) < 2 * share_of(at)) at = wide;
		if (at == top()) return std::nullopt;
		const auto where = by_comparisons(at, top(), most_compared);
		if (!where) return std::nullopt;
		const auto now = by_comparisons(x, at, most_compared);
		if (!now) return std::nullopt;
		const tref was = where_it_counts(made.at(from).text,
			bdd.conj(top(), bdd.neg(at))).second;
		// what is left of it can be asked there besides where that is as much
		const auto left = read(was);
		const bool apart = !left
			|| bdd.conj(bdd.conj(*left, at), bdd.neg(x)) != data_bdd::F;
		return piece{ tau::build_wff_or(!apart ? was : tau::build_wff_and(was,
			tau::build_wff_neg(where->fm)), tau::build_wff_and(where->fm, now->fm)),
			compared_in(was) + now->size + where->size * (apart ? 2 : 1) };
	}
	// `f` without what says nothing where `among` holds, and what `f` says there.
	std::pair<std::optional<region>, tref> where_it_counts(tref f, region among,
		bool of_inputs = false)
	{
		std::optional<region> x;
		const auto& op = tau::get(f)[0];
		if (op.value.nt == tau::wff_and || op.value.nt == tau::wff_or) {
			const bool both = op.value.nt == tau::wff_and;
			// one side can tell all, or nothing: an older rule has one such place
			// for each update, and what lies beside it can be long
			const region all = both ? bottom() : among, none = both ? among : bottom();
			const auto [a, left] = where_it_counts(op.child(0), among, of_inputs);
			if (a == all) x = all;
			else {
				const auto [b, right] = where_it_counts(op.child(1), among,
					of_inputs);
				if (b == all || a == none) x = b;
				else if (b == none) x = a;
				else if (a && b) x = both ? bdd.conj(*a, *b) : bdd.disj(*a, *b);
				f = both ? tau::build_wff_and(left, right)
					: tau::build_wff_or(left, right);
			}
		} else if (std::ranges::all_of(tau::get(f).select_top(
			is_child<node, tau::io_var>), [&](tref v) {
				return codes->w.index.contains(get_var_name<node>(v))
					&& (!of_inputs || is_input_stream<node>(v)); }))
		{
			x = read(f);
			if (x) x = bdd.conj(among, *x);
		}
		if (x && (*x == bottom() || *x == among))
			f = *x == among ? tau::_T() : tau::_F();
		return { x, f };
	}
	static double compared_in(tref f) {
		return static_cast<double>(tau::get(f).select_all(
			is_aba_comparison<node>).size()); }
	std::set<slot> slots_of(region x) {
		std::set<slot> read;
		for (const set_values& g : sets) for (const auto& [s, k] : g.slots)
			if (reads(x, g, g.value(s, k)))
				read.insert({ s, k });
		const auto vars = bdd.support(x);
		for (size_t s = 0; s < streams.size(); ++s)
			for (size_t k = 0; k <= depth; ++k)
				for (size_t b = 0; b < streams[s].bits; ++b)
					if (vars.contains(var(s, k, b))) read.insert({ s, k });
		return read;
	}
	// The least value of `s` in `x`, or the greatest.
	uint64_t end_of(const slot& s, region x, bool greatest) {
		x = over(x, true, [&](size_t stream, size_t k) {
			return slot{ stream, k } != s; });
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
