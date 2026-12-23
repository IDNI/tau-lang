// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The moves over the cells of sets (set_cells.h) against sets of points. A
// point stands for a set of its own, so before each choice every point is
// taken twice: the choices of one more set over them are then all the ways it
// can part the cells, as in an atomless algebra.

#include <functional>
#include <random>
#include <vector>

#include "test_init.h"
#include "set_cells.h"

using namespace idni::tau_lang;
using id = data_bdd::id;

namespace {

// `some cell of the last stage in `in` is not empty`, or its negation
struct literal { std::vector<bool> in; bool some; };
// a disjunction of conjunctions
using statement = std::vector<std::vector<literal>>;

// Whether `f` holds of the sets `x`, bit sets over `n` points; cell c lies
// inside x[i] when bit i of c is set.
bool holds(const statement& f, const std::vector<uint32_t>& x, size_t n) {
	std::vector<bool> full(size_t{ 1 } << x.size(), false);
	for (size_t p = 0; p < n; ++p) {
		size_t c = 0;
		for (size_t i = 0; i < x.size(); ++i) c |= (x[i] >> p & 1) << i;
		full[c] = true;
	}
	for (const auto& all : f) {
		bool ok = true;
		for (const auto& l : all) {
			bool some = false;
			for (size_t c = 0; c < full.size(); ++c)
				some = some || (full[c] && l.in[c]);
			ok = ok && some == l.some;
		}
		if (ok) return true;
	}
	return false;
}

uint32_t twice(uint32_t x, size_t n) { return x | x << n; }

id region(data_bdd& bdd, const set_cells& s, const statement& f) {
	id r = data_bdd::F;
	for (const auto& all : f) {
		id c = data_bdd::T;
		for (const auto& l : all) {
			const id some = s.some(bdd, set_cells::outputs,
				[&](size_t i) { return l.in[i]; });
			c = bdd.conj(c, l.some ? some : bdd.neg(some));
		}
		r = bdd.disj(r, c);
	}
	return r;
}

std::vector<bool> mask(const set_cells& s, set_cells::stage st) {
	std::vector<bool> qs(s.size(), false);
	for (size_t c = 0; c < s.cells(st); ++c) qs[s.var(st, c)] = true;
	return qs;
}

} // namespace

TEST_CASE("for all inputs some outputs, over sets of points") {
	std::mt19937 rng(7);
	size_t won = 0, lost = 0;
	for (int round = 0; round < 300; ++round) {
		set_cells s;
		s.values = { 1, 2, 3 };
		s.layout(0);
		data_bdd bdd(1 << 20);
		statement f(1 + rng() % 3);
		for (auto& all : f) for (size_t k = 1 + rng() % 3; k--; ) {
			literal l{ std::vector<bool>(8), rng() % 2 == 0 };
			for (size_t c = 0; c < 8; ++c) l.in[c] = rng() % 3 == 0;
			all.push_back(l);
		}
		id r = bdd.conj(region(bdd, s, f), s.parts(bdd, set_cells::outputs));
		r = bdd.quantify(r, mask(s, set_cells::outputs), true);
		r = bdd.disj(bdd.neg(s.parts(bdd, set_cells::inputs)), r);
		r = bdd.quantify(r, mask(s, set_cells::inputs), false);
		// the kept set is empty, everything, or neither
		for (uint32_t a : { 0u, 3u, 1u }) {
			bool all = true;
			for (uint32_t i = 0; i < 16 && all; ++i) {
				bool some = false;
				for (uint32_t o = 0; o < 256 && !some; ++o)
					some = holds(f, { twice(twice(a, 2), 4),
						twice(i, 4), o }, 8);
				all = some;
			}
			id at = r;
			while (at > data_bdd::T) {
				const auto n = bdd.nodes[at];
				const bool inside = n.var == s.var(set_cells::kept, 1);
				REQUIRE((inside || n.var == s.var(set_cells::kept, 0)));
				at = (inside ? a != 0 : a != 3) ? n.hi : n.lo;
			}
			CHECK((at == data_bdd::T) == all);
			++(all ? won : lost);
		}
	}
	CHECK(won > 100);
	CHECK(lost > 100);
}

TEST_CASE("a stage that chooses nothing has the cells of the one before") {
	set_cells s;
	s.values = { 1, 1, 2 };
	s.layout(5);
	CHECK(s.size() == 6);
	CHECK(s.var(set_cells::kept, 1) == s.var(set_cells::inputs, 1));
	data_bdd bdd(1 << 12);
	CHECK(s.parts(bdd, set_cells::inputs) == data_bdd::T);
	CHECK(s.parts(bdd, set_cells::outputs) != data_bdd::T);
}

TEST_CASE("the cells the constants leave empty") {
	set_cells s;
	// two constants without a common part, and a set
	s.values = { 3, 3, 3 };
	s.empty = { false, false, false, true };
	s.layout(0);
	data_bdd bdd(1 << 12);
	const id p = s.possible(bdd);
	const auto cell = [&](size_t c) {
		return bdd.var(s.var(set_cells::kept, c)); };
	CHECK(bdd.conj(p, bdd.disj(cell(3), cell(7))) == data_bdd::F);
	CHECK(bdd.conj(p, bdd.neg(bdd.disj(cell(1), cell(5)))) == data_bdd::F);
	CHECK(bdd.conj(p, bdd.conj(cell(1), bdd.neg(cell(5)))) != data_bdd::F);
}
