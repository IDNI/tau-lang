// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What the comparisons of a step tell about the values of an atomless Boolean
// algebra, in bits.
//
// An equation between terms over the values x1, ..., xn says which cells of
// their Venn diagram are empty, a cell being x1 or its complement, and x2 or
// its complement, and so on. So a step reads its values only through the bits
// "this cell is not empty". When a value is chosen next to them, each cell
// splits into the part inside the value and the part outside, and in an
// atomless algebra every choice of nonempty parts, at least one for each
// nonempty cell, is made by some value: the bits determine which moves there
// are, exactly.
//
// The values are read in stages: the constants and the values kept from the
// steps before, then the inputs of the step, then its outputs. Each stage has
// the cells of the values up to it, and a cell of a stage is the union of its
// parts in the next one.

#ifndef __IDNI__TAU__SET_CELLS_H__
#define __IDNI__TAU__SET_CELLS_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

struct set_cells {
	using id = data_bdd::id;
	enum stage : size_t { kept, inputs, outputs };

	// how many values are known at each stage; they are numbered in the order
	// they become known, the constants first
	std::array<size_t, 3> values{};
	// per cell of the constants, whether it is empty; one cell without any
	std::vector<bool> empty{ false };

	// Cell c of a stage lies inside value i when bit i of c is set.
	size_t cells(stage s) const { return size_t{ 1 } << values[s]; }
	uint32_t var(stage s, size_t c) const { return at[s][c]; }
	bool adds_values(stage s) const { return s == kept || values[s] != values[s - 1]; }
	// Quantifying every value of a stage takes out its cell bits together.
	void mark_new(stage s, std::vector<bool>& mask) const {
		if (!adds_values(s)) return;
		for (uint32_t v : at[s]) mask[v] = true;
	}
	// The number of variables.
	uint64_t size() const {
		uint64_t n = cells(kept);
		if (adds_values(inputs)) n += cells(inputs);
		if (adds_values(outputs)) n += cells(outputs);
		return n;
	}

	// Numbers the variables from `base` on, a cell before its parts. A
	// stage that adds no value has the variables of the one before it.
	void layout(uint32_t base) {
		for (auto& x : at) x.clear();
		for (stage s : { kept, inputs, outputs }) at[s].resize(cells(s));
		auto place = [&](auto& self, size_t s, size_t c) -> void {
			const bool same = !adds_values(static_cast<stage>(s));
			at[s][c] = same ? at[s - 1][c] : base++;
			if (s == outputs) return;
			for (size_t p = c; p < at[s + 1].size(); p += at[s].size())
				self(self, s + 1, p);
		};
		for (size_t c = 0; c < cells(kept); ++c) place(place, kept, c);
	}

	// Some cell c of stage `s` with in(c) is not empty.
	id some(data_bdd& bdd, stage s, auto&& in) const {
		id r = data_bdd::F;
		for (size_t c = cells(s); c-- > 0; )
			if (in(c)) r = bdd.disj(bdd.var(at[s][c]), r);
		return r;
	}

	// The cells of stage `s`, not the first one, are parts of those of the
	// stage before it. T when the stage adds no value.
	id parts(data_bdd& bdd, stage s) const {
		id r = data_bdd::T;
		const stage from = static_cast<stage>(s - 1);
		if (!adds_values(s)) return r;
		for (size_t c = cells(from); c-- > 0; )
			r = bdd.conj(bdd.iff(bdd.var(at[from][c]),
				some_part(bdd, s, c, cells(from))), r);
		return r;
	}

	// The cells of the first stage are those of some values: together they
	// are not empty, and a cell of the constants is empty when it is.
	id possible(data_bdd& bdd) const {
		id r = data_bdd::T;
		for (size_t c = empty.size(); c-- > 0; ) {
			const id part = some_part(bdd, kept, c, empty.size());
			r = bdd.conj(empty[c] ? bdd.neg(part) : part, r);
		}
		return r;
	}

	// The two branches of a cell, empty and nonempty, from the bits of
	// its two parts. The first bit may have been skipped on this path.
	static std::pair<id, id> joined(data_bdd& bdd, id x,
		uint32_t first, uint32_t second)
	{
		const auto [v, lo, hi] = bdd.nodes[x];
		const auto [neither, last] = given(bdd, v == first ? lo : x, second);
		const auto [other, both] = given(bdd, v == first ? hi : x, second);
		return { neither, bdd.disj(last, bdd.disj(other, both)) };
	}

	// `f`, which holds only where the cells of the outputs are `parts`, for
	// some value of output `i`: the two parts it cuts a cell into are one cell
	// again, read at the part outside of it.
	id for_some(data_bdd& bdd, id f, size_t i) const {
		if (f <= data_bdd::T || bdd.full) return f;
		const uint32_t base = at[outputs].front(), last = at[outputs].back();
		std::vector<uint32_t> mate(last - base + 1, data_bdd::leaf);
		for (size_t c = 0; c < cells(outputs); ++c) {
			if (c >> i & 1) continue;
			const uint32_t out = at[outputs][c],
				in = at[outputs][c | size_t{ 1 } << i];
			mate[out - base] = in;
			mate[in - base] = out;
		}
		std::unordered_map<id, id> seen;
		auto go = [&](auto&& self, id n) -> id {
			if (bdd.full || bdd.nodes[n].var > last) return n;
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			auto [v, lo, hi] = bdd.nodes[n];
			if (v >= base && mate[v - base] != data_bdd::leaf) {
				const uint32_t other = mate[v - base];
				const uint32_t first = std::min(v, other);
				std::tie(lo, hi) = joined(bdd, n, first, std::max(v, other));
				v = first;
			}
			// Pairs can interleave. A child may now read an earlier bit.
			const id low = self(self, lo), high = self(self, hi);
			if (bdd.full) return data_bdd::F;
			return seen[n] = bdd.choice(v, low, high);
		};
		return go(go, f);
	}

private:
	std::array<std::vector<uint32_t>, 3> at;

	// The parts of cell c of an earlier stage have c as their low bits.
	id some_part(data_bdd& bdd, stage s, size_t c, size_t stride) const {
		id r = data_bdd::F;
		for (size_t p = cells(s); p; p -= stride)
			r = bdd.disj(bdd.var(at[s][p - stride + c]), r);
		return r;
	}

	// Both cofactors at v. Adjacent parts need no intervening nodes.
	static std::pair<id, id> given(data_bdd& bdd, id x, uint32_t v) {
		std::unordered_map<id, std::pair<id, id>> seen;
		auto go = [&](auto&& self, id n) -> std::pair<id, id> {
			const auto [bit, lo, hi] = bdd.nodes[n];
			if (bdd.full || bit > v) return { n, n };
			if (bit == v) return { lo, hi };
			if (auto it = seen.find(n); it != seen.end()) return it->second;
			const auto [a, b] = self(self, lo);
			const auto [c, d] = self(self, hi);
			return seen[n] = { bdd.mk(bit, a, c), bdd.mk(bit, b, d) };
		};
		return go(go, x);
	}

	// One more than the last variable.
	size_t bdd_vars() const {
		return *std::max_element(at[outputs].begin(), at[outputs].end()) + 1;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SET_CELLS_H__
