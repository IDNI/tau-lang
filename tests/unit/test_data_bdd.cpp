// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"

#include <chrono>
#include "backends/bdds/data_bdd.h"

#include <bit>
#include <random>

using namespace idni::tau_lang;

namespace {

using id = data_bdd::id;

constexpr uint32_t nv = 10;

// The value of `n` under the assignment whose bit v is variable v.
bool eval(const data_bdd& bdd, id n, uint32_t assignment) {
	while (n > data_bdd::T) {
		const auto& x = bdd.nodes[n];
		n = assignment >> x.var & 1 ? x.hi : x.lo;
	}
	return n == data_bdd::T;
}

std::vector<bool> truth_table(const data_bdd& bdd, id n) {
	std::vector<bool> t;
	for (uint32_t a = 0; a < (1u << nv); ++a) t.push_back(eval(bdd, n, a));
	return t;
}

// Applies a random operation to a pool of functions, replacing one of
// them; `quantified` holds the variables a quantification removes.
struct random_ops {
	std::mt19937 rng;
	explicit random_ops(unsigned seed) : rng(seed) {}
	size_t pick(size_t n) { return rng() % n; }

	struct op { size_t kind, a, b, c, to; uint32_t v; };
	op next(size_t pool) {
		return { pick(7), pick(pool), pick(pool), pick(pool), pick(pool),
			(uint32_t)pick(nv) };
	}
};

id run(data_bdd& bdd, const random_ops::op& o, const std::vector<id>& p) {
	switch (o.kind) {
	case 0: return bdd.conj(p[o.a], p[o.b]);
	case 1: return bdd.disj(p[o.a], p[o.b]);
	case 2: return bdd.exor(p[o.a], p[o.b]);
	case 3: return bdd.ite(p[o.a], p[o.b], p[o.c]);
	case 4: return bdd.neg(p[o.a]);
	case 5: {
		std::vector<bool> qs(nv, false);
		qs[o.v] = true;
		return bdd.quantify(p[o.a], qs, o.b % 2 == 0);
	}
	default: return bdd.exor(p[o.a], bdd.var(o.v, o.b % 2 == 0));
	}
}

} // namespace

TEST_SUITE("data_bdd collection") {

	// A table of 600 nodes against one that is never filled: collected
	// once half full and when full, or only when full.
	void agree_with_large_table(bool at_half) {
		constexpr size_t pool = 8;
		data_bdd small(600), large(size_t{1} << 20);
		std::vector<id> ps, pl;
		for (uint32_t v = 0; v < pool; ++v) {
			ps.push_back(small.var(v));
			pl.push_back(large.var(v));
		}
		auto roots = [&](auto&& mark) { for (id x : ps) mark(x); };
		random_ops gen(20260928);
		size_t redone = 0;
		for (size_t step = 0; step < 4000; ++step) {
			const auto o = gen.next(pool);
			if (at_half && small.wants_collect()) small.collect(roots);
			id rs = run(small, o, ps);
			if (small.full) {
				small.collect(roots);
				++redone;
				rs = run(small, o, ps);
			}
			REQUIRE( !small.full );
			ps[o.to] = rs;
			pl[o.to] = run(large, o, pl);
			if (step % 50 == 0)
				for (size_t i = 0; i < pool; ++i)
					REQUIRE( truth_table(small, ps[i])
						== truth_table(large, pl[i]) );
		}
		for (size_t i = 0; i < pool; ++i)
			CHECK( truth_table(small, ps[i]) == truth_table(large, pl[i]) );
		CHECK( small.collections > 10 );
		if (!at_half) CHECK( redone == small.collections );
		CHECK( small.nodes.size() <= 600 );
		CHECK( large.collections == 0 );
	}

	TEST_CASE("results agree with a table that never collects") {
		agree_with_large_table(true);
	}

	TEST_CASE("results agree when collected only after a full table") {
		agree_with_large_table(false);
	}

	TEST_CASE("a collection keeps the roots and the hash-consing") {
		data_bdd bdd(size_t{1} << 16);
		const id f = bdd.conj(bdd.var(0), bdd.disj(bdd.var(3), bdd.var(5)));
		const id g = bdd.exor(bdd.var(1), bdd.var(2));
		const auto tf = truth_table(bdd, f), tg = truth_table(bdd, g);
		id garbage = data_bdd::F;
		for (uint32_t v = 0; v + 1 < nv; ++v)
			garbage = bdd.exor(garbage, bdd.conj(bdd.var(v), bdd.var(v + 1)));
		const size_t before = bdd.size();
		const size_t freed = bdd.collect([&](auto&& mark) {
			mark(f);
			mark(g);
		});
		CHECK( freed > 0 );
		CHECK( bdd.size() == before - freed );
		CHECK( bdd.unique_size() == bdd.size() - 2 );
		CHECK( truth_table(bdd, f) == tf );
		CHECK( truth_table(bdd, g) == tg );
		// no remembered operation names a freed node
		size_t remembered = 0;
		for (const auto& e : bdd.memo_slots) {
			if (e.op == data_bdd::leaf) continue;
			++remembered;
			CHECK( bdd.nodes[e.a].var != data_bdd::freed );
			CHECK( bdd.nodes[e.b].var != data_bdd::freed );
			CHECK( bdd.nodes[e.r].var != data_bdd::freed );
		}
		CHECK( remembered == bdd.memo_size() );
		// the same functions built again are the same nodes
		CHECK( bdd.conj(bdd.var(0), bdd.disj(bdd.var(3), bdd.var(5))) == f );
		CHECK( bdd.exor(bdd.var(2), bdd.var(1)) == g );
		// freed ids are taken again before the table grows
		const size_t slots = bdd.nodes.size();
		id again = data_bdd::F;
		for (uint32_t v = 0; v + 1 < nv; ++v)
			again = bdd.exor(again, bdd.conj(bdd.var(v), bdd.var(v + 1)));
		CHECK( bdd.nodes.size() == slots );
		CHECK( again != data_bdd::F );
	}

	TEST_CASE("after a full table the work is redone") {
		// the parity of ten variables, from the last one up
		auto parity = [](data_bdd& bdd) {
			id p = data_bdd::F;
			for (uint32_t v = nv; v-- > 0; )
				p = bdd.exor(bdd.var(v), p);
			return p;
		};
		data_bdd bdd(120);
		id junk = data_bdd::T;
		for (uint32_t v = 0; v < nv && !bdd.full; ++v)
			junk = bdd.conj(junk, bdd.disj(bdd.var(v), bdd.var((v + 3) % nv)));
		parity(bdd);
		REQUIRE( bdd.full );
		bdd.collect([](auto&&) {});
		CHECK( !bdd.full );
		CHECK( bdd.memo_size() == 0 );
		CHECK( bdd.size() == 2 );
		const id p = parity(bdd);
		REQUIRE( !bdd.full );
		for (uint32_t a = 0; a < (1u << nv); ++a)
			CHECK( eval(bdd, p, a) == (std::popcount(a) % 2 == 1) );
	}

	TEST_CASE("a bound on the growth fills the table early") {
		data_bdd bdd(size_t{1} << 16);
		bdd.grow_at_most(5);
		id p = data_bdd::F;
		for (uint32_t v = nv; v-- > 0 && !bdd.full; )
			p = bdd.exor(bdd.var(v), p);
		CHECK( bdd.full );
		CHECK( bdd.size() == 2 + 5 );
		bdd.collect([](auto&&) {});
		bdd.grow_freely();
		p = data_bdd::F;
		for (uint32_t v = nv; v-- > 0; ) p = bdd.exor(bdd.var(v), p);
		CHECK( !bdd.full );
		CHECK( eval(bdd, p, 1) );
	}

	TEST_CASE("a passed deadline fills the table for good") {
		data_bdd bdd(size_t{1} << 16);
		bdd.stop_at(data_bdd::clock::now() - std::chrono::seconds(1));
		// the clock is read once per 2^14 new nodes or memo entries, the
		// first one included
		id p = data_bdd::F;
		for (uint32_t v = nv; v-- > 0 && !bdd.full; )
			p = bdd.exor(bdd.var(v), p);
		CHECK( bdd.full );
		CHECK( bdd.late );
		CHECK( !bdd.worth_redoing(0) );
		bdd.collect([](auto&&) {});
		CHECK( bdd.full );
	}

	TEST_CASE("a deadline not passed changes nothing") {
		data_bdd bdd(size_t{1} << 16);
		bdd.stop_at(data_bdd::clock::now() + std::chrono::hours(1));
		id p = data_bdd::F;
		for (uint32_t v = nv; v-- > 0; ) p = bdd.exor(bdd.var(v), p);
		CHECK( !bdd.full );
		CHECK( !bdd.late );
		for (uint32_t a = 0; a < (1u << nv); ++a)
			CHECK( eval(bdd, p, a) == (std::popcount(a) % 2 == 1) );
	}
}

TEST_SUITE("data_bdd memo cap") {

	TEST_CASE("a memo cap that clears keeps the results and the table") {
		constexpr size_t pool = 8, cap = 64;
		data_bdd capped(size_t{1} << 20, cap,
			data_bdd::memo_policy::clear);
		data_bdd unbounded(size_t{1} << 20);
		std::vector<id> pc, pf;
		for (uint32_t v = 0; v < pool; ++v) {
			pc.push_back(capped.var(v));
			pf.push_back(unbounded.var(v));
		}
		random_ops gen(20260929);
		for (size_t step = 0; step < 2000; ++step) {
			const auto o = gen.next(pool);
			pc[o.to] = run(capped, o, pc);
			pf[o.to] = run(unbounded, o, pf);
			REQUIRE( !capped.full );
			REQUIRE( capped.memo_size() < cap );
		}
		for (size_t i = 0; i < pool; ++i)
			CHECK( truth_table(capped, pc[i])
				== truth_table(unbounded, pf[i]) );
		CHECK( capped.memo_clears > 0 );
		CHECK( unbounded.memo_clears == 0 );
	}

	TEST_CASE("a memo cap that gives up fills the table") {
		data_bdd bdd(size_t{1} << 16, 4);
		id p = data_bdd::F;
		for (uint32_t v = 0; v < nv && !bdd.full; ++v)
			p = bdd.exor(p, bdd.conj(bdd.var(v), bdd.var((v + 3) % nv)));
		CHECK( bdd.full );
		CHECK( bdd.memo_clears == 0 );
	}

	TEST_CASE("the division circuit is unsigned division, by 0 too") {
		// x is bits 0 .. 4 of an assignment and y bits 5 .. 9; as in the
		// bitvector algebra, by 0 every bit of the quotient is set and the
		// remainder is x
		constexpr uint32_t n = nv / 2;
		data_bdd bdd(size_t{1} << 16);
		bit_circuits::bits x, y, q, r;
		for (uint32_t i = 0; i < n; ++i) {
			x.push_back(bdd.var(i));
			y.push_back(bdd.var(n + i));
		}
		REQUIRE( bit_circuits::divide(bdd, x, y, SIZE_MAX, q, r) );
		REQUIRE( q.size() == n );
		REQUIRE( r.size() == n );
		auto value = [&](const bit_circuits::bits& b, uint32_t a) {
			uint32_t v = 0;
			for (uint32_t i = 0; i < n; ++i)
				v |= (uint32_t)eval(bdd, b[i], a) << i;
			return v;
		};
		const uint32_t ones = (1u << n) - 1;
		for (uint32_t a = 0; a < (1u << nv); ++a) {
			const uint32_t xv = a & ones, yv = a >> n;
			CHECK( value(q, a) == (yv ? xv / yv : ones) );
			CHECK( value(r, a) == (yv ? xv % yv : xv) );
		}
	}

	TEST_CASE("a shift by an amount of 2^32 or more empties a 64-bit vector") {
		// x is 64 bits all set; the amount has the single bit j set, so x
		// moves by 2^j places, and by 64 or more nothing is left. The
		// amount's bits 32 to 62 once shifted a size_t by j, which a 32-bit
		// size_t cannot hold.
		constexpr size_t n = 64;
		data_bdd bdd(size_t{1} << 16);
		const bit_circuits::bits x(n, data_bdd::T);
		for (size_t j = 0; j < n; ++j) {
			CAPTURE(j);
			bit_circuits::bits y(n, data_bdd::F);
			y[j] = data_bdd::T;
			for (bool left : { true, false }) {
				CAPTURE(left);
				const auto r = bit_circuits::shifted(bdd, x, y, left);
				REQUIRE( r.size() == n );
				const uint64_t d = j < 7 ? uint64_t{1} << j : n;
				for (size_t i = 0; i < n; ++i) {
					const bool set = left ? i >= d : i + d < n;
					CHECK( r[i] == (set ? data_bdd::T : data_bdd::F) );
				}
			}
		}
	}

	TEST_CASE("the distance of a shift is computed only while it fits the word") {
		// A 32-bit word is the size_t of a 32-bit target: there a bit j of
		// 32 or more in the amount of a shift of a 64-bit vector once moved
		// it by 2^(j mod 32) places, and the vector must be emptied.
		for (size_t j = 0; j < 64; ++j) {
			CAPTURE(j);
			const uint32_t d32 = j < 6 ? uint32_t{1} << j : 0;
			CHECK( bit_circuits::shift_distance<uint32_t>(j, 64) == d32 );
			const uint64_t d64 = j < 6 ? uint64_t{1} << j : 0;
			CHECK( bit_circuits::shift_distance<uint64_t>(j, 64) == d64 );
		}
		// the largest distance a word holds, below a width it holds
		CHECK( bit_circuits::shift_distance<uint32_t>(31, ~uint32_t{0})
			== uint32_t{1} << 31 );
		CHECK( bit_circuits::shift_distance<uint32_t>(31, uint32_t{1} << 31)
			== 0 );
	}

	TEST_CASE("a division that outgrows its cap gives up") {
		constexpr uint32_t n = nv / 2;
		data_bdd bdd(size_t{1} << 16);
		bit_circuits::bits x, y, q, r;
		for (uint32_t i = 0; i < n; ++i) {
			x.push_back(bdd.var(i));
			y.push_back(bdd.var(n + i));
		}
		CHECK( !bit_circuits::divide(bdd, x, y, bdd.size(), q, r) );
	}

	// Two values of n bits, the same bit of both side by side, as the data
	// game has them.
	TEST_CASE("two wide values get little room for a product or a quotient") {
		constexpr size_t room = size_t{1} << 21, little = size_t{1} << 16;
		auto two = [](data_bdd& bdd, uint32_t n) {
			std::pair<bit_circuits::bits, bit_circuits::bits> v;
			for (uint32_t i = 0; i < n; ++i) {
				v.first.push_back(bdd.var(3 * i));
				v.second.push_back(bdd.var(3 * i + 1));
			}
			return v;
		};
		for (bool product : { true, false }) {
			data_bdd bdd(data_bdd::max_ids);
			const auto [x8, y8] = two(bdd, 8);
			const auto [x9, y9] = two(bdd, 9);
			const bit_circuits::bits three{ data_bdd::T, data_bdd::T,
				data_bdd::F, data_bdd::F, data_bdd::F, data_bdd::F,
				data_bdd::F, data_bdd::F, data_bdd::F };
			auto nodes = [&](const auto& x, const auto& y, size_t r) {
				return bit_circuits::worthwhile_nodes(x, y, product, r); };
			CHECK( nodes(x8, y8, room) == room );
			CHECK( nodes(x9, y9, room) == little );
			CHECK( nodes(x9, y9, 1000) == 1000 );
			CHECK( nodes(x9, three, room) == room );
			CHECK( nodes(three, y9, room) == room );
			CHECK( nodes(x9, x9, room) == (product ? room : little) );
		}
		// at 8 bits both fit; at 16 neither does, and the table stays small
		for (uint32_t n : { 8u, 16u }) for (bool product : { true, false }) {
			data_bdd bdd(data_bdd::max_ids);
			const auto [x, y] = two(bdd, n);
			bit_circuits::bits q, r;
			const size_t cap = bdd.size()
				+ bit_circuits::worthwhile_nodes(x, y, product, room);
			CHECK( (product ? bit_circuits::mul(bdd, x, y, cap, q)
				: bit_circuits::divide(bdd, x, y, cap, q, r)) == (n == 8) );
			CHECK( bdd.size() < 4 * little );
		}
	}
}

TEST_SUITE("data_bdd quantifications and renamings kept in the memo") {

	// The kept variants against the plain ones on one table, collected
	// whenever it wants to: same functions, step after step.
	TEST_CASE("kept and plain results agree across collections") {
		constexpr size_t pool = 8;
		data_bdd bdd(300);
		std::vector<id> p;
		for (uint32_t v = 0; v < pool; ++v) p.push_back(bdd.var(v));
		// a renaming one step down the order, as the data game's shift
		std::vector<uint32_t> down(nv, data_bdd::leaf);
		for (uint32_t v = 0; v + 1 < nv; ++v) down[v] = v + 1;
		random_ops gen(20261202);
		for (size_t step = 0; step < 3000; ++step) {
			const auto o = gen.next(pool);
			if (bdd.wants_collect())
				bdd.collect([&](auto&& mark) { for (id x : p) mark(x); });
			id r = run(bdd, o, p);
			if (o.kind == 5 || o.kind == 6) {
				std::vector<bool> qs(nv, false);
				qs[o.v] = qs[(o.v + 3) % nv] = true;
				const bool ex = o.c % 2 == 0;
				const id kept = bdd.quantify_kept(p[o.a], qs, ex);
				const id plain = bdd.quantify(p[o.a], qs, ex);
				bool ok1 = true, ok2 = true;
				const id rk = bdd.rename_kept(p[o.b], down, ok1);
				const id rp = bdd.rename(p[o.b], down, ok2);
				if (!bdd.full) {
					REQUIRE( kept == plain );
					REQUIRE( ok1 == ok2 );
					if (ok1) REQUIRE( rk == rp );
				}
				r = bdd.disj(r, kept);
			}
			if (bdd.full) {
				bdd.collect([&](auto&& mark) { for (id x : p) mark(x); });
				continue;
			}
			p[o.to] = r;
		}
		CHECK( bdd.collections > 5 );
	}

	// The steps of a window that atoms read 24 apart stand in 24 chains, and a step
	// later the first chain is the last.
	TEST_CASE("a renaming may change the order of the variables") {
		data_bdd bdd(size_t{1} << 16);
		const std::vector<uint32_t> to{ 2, 0, 1 };
		const id f = bdd.disj(bdd.conj(bdd.var(0), bdd.neg(bdd.var(1))),
			bdd.var(2));
		const id wanted = bdd.disj(bdd.conj(bdd.var(2), bdd.neg(bdd.var(0))),
			bdd.var(1));
		bool ok = true;
		CHECK( bdd.rename(f, to, ok) == wanted );
		CHECK( bdd.rename_kept(f, to, ok) == wanted );
		CHECK( ok );
	}

	// Functions in place of variables: under an assignment the result has the value that
	// `f` has where each variable has the value of its function there.
	TEST_CASE("functions in place of the variables") {
		constexpr size_t pool = 8;
		data_bdd bdd(size_t{1} << 20);
		std::vector<id> p;
		for (uint32_t v = 0; v < pool; ++v) p.push_back(bdd.var(v));
		random_ops gen(20261225);
		size_t moved = 0;
		for (size_t step = 0; step < 800; ++step) {
			const auto o = gen.next(pool);
			const id f = p[o.to] = run(bdd, o, p);
			if (step % 8) continue;
			std::vector<id> at;
			for (uint32_t v = 0; v < nv; ++v) switch (gen.pick(5)) {
				case 0: at.push_back(gen.pick(2) ? data_bdd::T : data_bdd::F);
					break;
				case 1: at.push_back(bdd.var(v)); break;
				case 2: at.push_back(bdd.var((uint32_t)gen.pick(nv))); break;
				default: at.push_back(p[gen.pick(pool)]);
			}
			auto in_place = [&](uint32_t v) { return at[v]; };
			std::vector<bool> wanted;
			for (uint32_t a = 0; a < (1u << nv); ++a) {
				uint32_t there = 0;
				for (uint32_t v = 0; v < nv; ++v)
					there |= (uint32_t)eval(bdd, at[v], a) << v;
				wanted.push_back(eval(bdd, f, there));
			}
			const id r = bdd.composed(f, in_place);
			REQUIRE( truth_table(bdd, r) == wanted );
			moved += r != f;
			// and the same from the memo, where it is walked once
			const uint32_t op = bdd.caller_op();
			CHECK( bdd.composed(f, in_place, op) == r );
			const size_t before = data_bdd::walks;
			CHECK( bdd.composed(f, in_place, op) == r );
			CHECK( data_bdd::walks == before );
			// one that is met has no function
			for (uint32_t v : bdd.support(f))
				CHECK( bdd.composed(f, [&](uint32_t w) {
					return w == v ? data_bdd::leaf : bdd.var(w); })
						== data_bdd::leaf );
		}
		CHECK( moved > 50 );
		CHECK( !bdd.full );
	}

	// A repeated quantification and renaming walk no node again, also
	// after a collection that keeps the function; one that frees it drops
	// the entries with it.
	TEST_CASE("a repeated operation walks no node again") {
		data_bdd bdd(size_t{1} << 16);
		id f = data_bdd::F;
		for (uint32_t v = 0; v + 2 < nv; ++v)
			f = bdd.exor(f, bdd.conj(bdd.var(v), bdd.var(v + 2)));
		std::vector<bool> qs(nv, false);
		qs[4] = true;
		std::vector<uint32_t> up(nv, data_bdd::leaf);
		for (uint32_t v = 0; v < nv; ++v) up[v] = v + 10;
		bool ok = true;
		data_bdd::walks = 0;
		const id q = bdd.quantify_kept(f, qs, true);
		const id r = bdd.rename_kept(f, up, ok);
		REQUIRE( ok );
		const size_t first = data_bdd::walks;
		CHECK( first > 0 );
		data_bdd::walks = 0;
		CHECK( bdd.quantify_kept(f, qs, true) == q );
		CHECK( bdd.rename_kept(f, up, ok) == r );
		CHECK( data_bdd::walks == 0 );
		// the plain operations walk every node every time
		CHECK( bdd.quantify(f, qs, true) == q );
		CHECK( bdd.rename(f, up, ok) == r );
		CHECK( data_bdd::walks == first );
		bdd.collect([&](auto&& mark) { mark(f); mark(q); mark(r); });
		data_bdd::walks = 0;
		CHECK( bdd.quantify_kept(f, qs, true) == q );
		CHECK( bdd.rename_kept(f, up, ok) == r );
		CHECK( data_bdd::walks == 0 );
		// the other quantifier is another key
		bdd.quantify_kept(f, qs, false);
		CHECK( data_bdd::walks > 0 );
		const auto tf = truth_table(bdd, f);
		bdd.collect([&](auto&& mark) { mark(f); });
		CHECK( truth_table(bdd, f) == tf );
		data_bdd::walks = 0;
		bdd.quantify_kept(f, qs, true);
		CHECK( data_bdd::walks > 0 );
	}

	// A caller's op code is no other operation's, whichever comes first, and
	// what it remembers goes with the nodes it names.
	TEST_CASE("the op codes of a caller") {
		data_bdd bdd(size_t{1} << 16);
		const uint32_t before = bdd.quantify_op(std::vector<bool>(nv), true);
		const uint32_t mine = bdd.caller_op(), other = bdd.caller_op();
		const uint32_t after = bdd.rename_op(std::vector<uint32_t>(nv, 0));
		CHECK( std::set<uint32_t>{ before, mine, other, after }.size() == 4 );
		CHECK( mine > 3 );
		CHECK( bdd.quantify_op(std::vector<bool>(nv), true) == before );
		const id kept = bdd.var(1);
		const id gone = bdd.conj(bdd.var(2), bdd.var(3));
		bdd.remember(mine, kept, data_bdd::F, data_bdd::T);
		bdd.remember(mine, gone, data_bdd::F, data_bdd::T);
		CHECK( !bdd.recall(other, kept, data_bdd::F) );
		bdd.collect([&](auto&& mark) { mark(kept); });
		REQUIRE( bdd.recall(mine, kept, data_bdd::F) );
		CHECK( *bdd.recall(mine, kept, data_bdd::F) == data_bdd::T );
		CHECK( !bdd.recall(mine, gone, data_bdd::F) );
	}

	// The parity of 40 variables has two nodes for each and 2^40 paths. A
	// renaming that fills the table remembers nothing more, and it ends there.
	TEST_CASE("a renaming ends with a full table") {
		constexpr uint32_t many = 40;
		data_bdd bdd(size_t{1} << 16);
		id p = data_bdd::F;
		for (uint32_t v = many; v-- > 0; ) p = bdd.exor(bdd.var(v), p);
		std::vector<uint32_t> up(many);
		for (uint32_t v = 0; v < many; ++v) up[v] = v + 1;
		for (const bool kept : { true, false }) {
			bdd.grow_at_most(10);
			bool ok = true;
			const size_t before = data_bdd::walks;
			(void)(kept ? bdd.rename_kept(p, up, ok)
				: bdd.rename(p, up, ok));
			CHECK( bdd.full );
			CHECK( data_bdd::walks - before <= 4 * many );
			bdd.grow_freely();
			bdd.collect([&](auto&& keep) { keep(p); });
			CHECK( !bdd.full );
		}
	}

	// A renaming that meets a variable it does not rename fails, also when
	// asked again, and remembers no result for the nodes above it.
	TEST_CASE("a failed renaming is not remembered") {
		data_bdd bdd(size_t{1} << 16);
		const id f = bdd.conj(bdd.var(1), bdd.var(3));
		std::vector<uint32_t> part(nv, data_bdd::leaf);
		part[1] = 2;
		for (int i = 0; i < 2; ++i) {
			bool ok = true;
			bdd.rename_kept(f, part, ok);
			CHECK( !ok );
		}
		bool ok = true;
		CHECK( bdd.rename_kept(bdd.var(1), part, ok) == bdd.var(2) );
		CHECK( ok );
	}

	TEST_CASE("quantify with known variables walks what they leave") {
		data_bdd bdd(size_t{1} << 20);
		const id f = bdd.ite(bdd.var(0), bdd.var(1), bdd.var(2));
		const std::vector<bool> second{ false, true, false };
		const std::vector<int> one{ 1, -1, -1 }, zero{ 0, -1, -1 };
		CHECK( bdd.quantify(f, second, true, &one) == data_bdd::T );
		CHECK( bdd.quantify(f, second, false, &one) == data_bdd::F );
		CHECK( bdd.quantify(f, second, false, &zero) == bdd.var(2) );
		const size_t before = bdd.walks;
		CHECK( bdd.quantify(f, second, true, &zero) == bdd.var(2) );
		CHECK( bdd.walks - before == 2 );
	}

	// `z <-> o_1 || ... || o_n` beside `o_k <-> a_k && b_k` for each k. In the order in
	// which they are read here the table remembers all the o before it meets an a. The
	// order that keeps the parts together has a few nodes for each k.
	TEST_CASE("the variables that are false wherever a function holds") {
		data_bdd bdd(size_t{1} << 20);
		std::vector<id> pool{ data_bdd::F, data_bdd::T };
		for (uint32_t v = 0; v < nv; ++v) pool.push_back(bdd.var(v));
		random_ops gen(20261225);
		size_t some = 0;
		for (size_t i = 0; i < 2000; ++i) {
			const auto o = gen.next(pool.size());
			const id f = pool[o.to] = run(bdd, o, pool);
			// a few variables made false, as a random function has none
			const id g = bdd.conj(f, bdd.conj(bdd.var(o.v, false),
				bdd.var((o.v + 3) % nv, false)));
			for (const id x : { f, g }) {
				const auto none = bdd.false_in(x, nv);
				REQUIRE(none.size() == nv);
				for (uint32_t v = 0; v < nv; ++v) {
					CHECK(none[v] == (bdd.conj(x, bdd.var(v)) == data_bdd::F));
					some += none[v];
				}
				CHECK(bdd.false_in(x, 4) == std::vector<bool>(
					none.begin(), none.begin() + 4));
			}
		}
		CHECK(some > 0);
	}

	TEST_CASE("an order that keeps the parts together keeps the table small") {
		constexpr uint32_t many = 12;
		std::vector<std::vector<uint32_t>> parts(1);
		for (uint32_t v = 0; v <= many; ++v) parts[0].push_back(v);
		for (uint32_t k = 0; k < many; ++k) parts.push_back(
			{ 1 + k, 1 + many + 2 * k, 2 + many + 2 * k });
		const uint32_t n = 1 + 3 * many;
		auto nodes = [&](const std::vector<uint32_t>& order) {
			std::vector<uint32_t> at(n);
			for (uint32_t i = 0; i < n; ++i) at[order[i]] = i;
			data_bdd bdd(size_t{1} << 20);
			id some = data_bdd::F, all = data_bdd::T;
			for (uint32_t k = 0; k < many; ++k) {
				const auto& p = parts[1 + k];
				const id o = bdd.var(at[p[0]]);
				some = bdd.disj(some, o);
				all = bdd.conj(all, bdd.iff(o,
					bdd.conj(bdd.var(at[p[1]]), bdd.var(at[p[2]]))));
			}
			all = bdd.conj(all, bdd.iff(bdd.var(at[0]), some));
			bdd.collect([&](auto&& keep) { keep(all); });
			return bdd.size();
		};
		std::vector<uint32_t> as_read(n);
		for (uint32_t v = 0; v < n; ++v) as_read[v] = v;
		const auto close = close_order(n, parts);
		CHECK( std::ranges::is_permutation(close, as_read) );
		CHECK( nodes(as_read) > (size_t{1} << many) );
		CHECK( nodes(close) < 16 * many );
		CHECK( close_order(3, {}) == std::vector<uint32_t>{ 0, 1, 2 } );
	}

	TEST_CASE("the numbers that one atom reads have their bits side by side") {
		index_groups joined(4);
		joined.join(3, 0);
		// 1 stands beside the group of 0 and 3, and 2 beside 1
		const std::vector<std::vector<size_t>> read{ { 0, 1 }, { 1, 2 } };
		bit_places at;
		at.lay_out({ 4, 4, 2, 3 }, joined, read, 1);
		CHECK( at.bits == 2 * 4 + 4 + 2 );
		CHECK( at.step == std::vector<size_t>{ 2, 1, 1, 2 } );
		CHECK( at.first == std::vector<size_t>{ 1, 9, 13, 2 } );
		bit_places one;
		for (size_t v = 1; v < 3; ++v) joined.join(v, 0);
		one.lay_out({ 4, 4, 2, 3 }, joined, read);
		CHECK( one.bits == 4 * 4 );
		CHECK( one.step == std::vector<size_t>(4, 4) );
		CHECK( one.first == std::vector<size_t>{ 0, 1, 2, 3 } );
	}

	// Numbers 0 and 2 are read by one atom; 2, 3 and 4 each have an atom that picks out bits.
	TEST_CASE("the numbers of one junction that are read in parts are side by side") {
		const std::vector<size_t> widths{ 4, 4, 4, 4, 4 };
		const std::vector<bool> in_parts{ false, false, true, true, true };
		auto places = [&](const std::vector<std::vector<size_t>>& read) {
			index_groups joined(widths.size());
			joined.join(2, 0);
			bit_places at;
			at.lay_out(widths, joined, read, 0, in_parts);
			return at;
		};
		const bit_places at = places({ { 0, 1, 3 }, { 1, 4 } });
		CHECK( at.bits == 5 * 4 );
		CHECK( at.step == std::vector<size_t>{ 3, 1, 3, 3, 1 } );
		// No junction reads 3 beside 0 or 2, but both are read beside 4.
		CHECK( places({ { 0, 1 }, { 1, 3 }, { 2, 4 }, { 3, 4 } }).step
			== std::vector<size_t>{ 4, 1, 4, 4, 4 } );
	}

	// Bit i of the one number is bit i of the other.
	TEST_CASE("numbers tied bit by bit keep a small table") {
		constexpr size_t width = 12;
		auto nodes = [&](const std::vector<bool>& in_parts) {
			index_groups joined(2);
			bit_places at;
			at.lay_out({ width, width }, joined,
				std::vector<std::vector<size_t>>{ { 0, 1 } }, 0, in_parts);
			data_bdd bdd(size_t{1} << 20);
			auto bit = [&](size_t v, size_t b) {
				return bdd.var(static_cast<uint32_t>(at.first[v] + b * at.step[v])); };
			id all = data_bdd::T;
			for (size_t b = 0; b < width; ++b)
				all = bdd.conj(all, bdd.disj(bdd.conj(bit(0, b), bit(1, b)),
					bdd.conj(bdd.neg(bit(0, b)), bdd.neg(bit(1, b)))));
			bdd.collect([&](auto&& keep) { keep(all); });
			return bdd.size();
		};
		CHECK( nodes({ true, true }) < 4 * width );
		CHECK( nodes({}) > size_t{1} << width );
	}

	// `x_1 = 0 -> x_2 = 1`, and so on for each number and the next one. Side by side, the
	// table carries from one bit to the next which of the numbers can still be 0 or 1.
	TEST_CASE("numbers compared with constants alone have their bits one after the other") {
		constexpr size_t many = 7, width = 8;
		auto nodes = [&](bool side_by_side) {
			index_groups joined(many);
			std::vector<std::vector<size_t>> read;
			for (size_t v = 0; v + 1 < many; ++v) read.push_back({ v, v + 1 });
			if (side_by_side) for (size_t v = 1; v < many; ++v) joined.join(v, 0);
			bit_places at;
			at.lay_out(std::vector<size_t>(many, width), joined, read);
			data_bdd bdd(size_t{1} << 20);
			auto is = [&](size_t v, size_t value) {
				id all = data_bdd::T;
				for (size_t b = 0; b < width; ++b)
					all = bdd.conj(all, bdd.var(static_cast<uint32_t>(
						at.first[v] + b * at.step[v]), value >> b & 1));
				return all;
			};
			id all = data_bdd::T;
			for (size_t v = 0; v + 1 < many; ++v)
				all = bdd.conj(all, bdd.disj(bdd.neg(is(v, 0)), is(v + 1, 1)));
			bdd.collect([&](auto&& keep) { keep(all); });
			return bdd.size();
		};
		CHECK( nodes(false) < 4 * many * width );
		CHECK( nodes(true) > (size_t{1} << many) * width );
	}
}
