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
	// The number of variables.
	uint64_t size() const {
		uint64_t n = cells(kept);
		if (values[inputs] != values[kept]) n += cells(inputs);
		if (values[outputs] != values[inputs]) n += cells(outputs);
		return n;
	}

	// Numbers the variables from `base` on, a cell before its parts. A
	// stage that adds no value has the variables of the one before it.
	void layout(uint32_t base) {
		for (auto& x : at) x.clear();
		for (stage s : { kept, inputs, outputs }) at[s].resize(cells(s));
		auto place = [&](auto& self, size_t s, size_t c) -> void {
			const bool same = s && values[s] == values[s - 1];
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
		if (values[s] == values[from]) return r;
		for (size_t c = cells(from); c-- > 0; )
			r = bdd.conj(bdd.iff(bdd.var(at[from][c]), some(bdd, s,
				[&](size_t p) { return p % cells(from) == c; })), r);
		return r;
	}

	// The cells of the first stage are those of some values: together they
	// are not empty, and a cell of the constants is empty when it is.
	id possible(data_bdd& bdd) const {
		id r = data_bdd::T;
		for (size_t c = empty.size(); c-- > 0; ) {
			const id some_part = some(bdd, kept, [&](size_t p) {
				return p % empty.size() == c; });
			r = bdd.conj(empty[c] ? bdd.neg(some_part) : some_part, r);
		}
		return r;
	}

	// `f`, which holds only where the cells of the outputs are `parts`, for
	// some value of output `i`: the two parts it cuts a cell into are one cell
	// again, read at the part outside of it.
	id for_some(data_bdd& bdd, id f, size_t i) const {
		std::vector<bool> one(bdd_vars(), false);
		auto given = [&](id h, uint32_t x, bool full) {
			one[x] = true;
			const id r = bdd.quantify(bdd.conj(h, bdd.var(x, full)), one, true);
			one[x] = false;
			return r;
		};
		for (size_t c = 0; c < cells(outputs); ++c) {
			if (c >> i & 1) continue;
			const uint32_t out = at[outputs][c],
				in = at[outputs][c | size_t{ 1 } << i];
			const id full = given(f, out, true), empty = given(f, out, false);
			f = bdd.ite(bdd.var(out), bdd.disj(given(empty, in, true),
				bdd.disj(given(full, in, true), given(full, in, false))),
				given(empty, in, false));
		}
		return f;
	}

private:
	std::array<std::vector<uint32_t>, 3> at;

	// One more than the last variable.
	size_t bdd_vars() const {
		return *std::max_element(at[outputs].begin(), at[outputs].end()) + 1;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SET_CELLS_H__
