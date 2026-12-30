// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file test_second_order_horn.cpp
 * @brief The elimination step for at most one inequation, exact in every
 * Boolean algebra (src/second_order/so_horn.h), against enumeration over
 * algebras of one, two and three atoms, and its use in the elimination of
 * functions over finite algebras.
 *
 * Two inequations on one variable are the control: over a finite algebra the
 * step must not be taken there.
 */

#ifdef TAU_SECOND_ORDER_STANDALONE
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include <cstdlib>
#include <iostream>
#else
#include "test_init.h"
#endif

#include "second_order/so_eliminate.h"
#include "second_order_oracle.h"

namespace idni::tau_lang::second_order::test {

namespace {

size_t rounds() {
	const char* s = std::getenv("TAU_SECOND_ORDER_ROUNDS");
	const long n = s ? std::strtol(s, nullptr, 10) : 1;
	return n < 1 ? 1 : static_cast<size_t>(n);
}

/// Does r agree with phi at every value of phi's free variables, and have no
/// other? nullopt when enumeration is too long. @p truths counts the values
/// at which phi holds.
std::optional<bool> agree(ir& g, unsigned w, fid phi, fid r, size_t& truths) {
	oracle a(g, w, 1000000), b(g, w, 1000000);
	const std::vector<vid> free(g.fv(phi).begin(), g.fv(phi).end());
	for (vid v : g.fv(r)) if (!g.fv(phi).contains(v)) return false;
	a.env.resize(g.vars.size());
	bool same = true;
	std::function<void(size_t)> walk = [&](size_t i) {
		if (!same || a.gave_up || b.gave_up) return;
		if (i < free.size()) {
			a.any_value(free[i], [&] { walk(i + 1); return !same; });
			return;
		}
		b.env = a.env;
		const bool x = a.eval(phi), y = b.eval(r);
		if (a.gave_up || b.gave_up) return;
		same = x == y;
		truths += x;
	};
	walk(0);
	if (!same) return false;
	if (a.gave_up || b.gave_up) return std::nullopt;
	return true;
}

bool quantified(ir& g, fid x) {
	const fnode& n = g.f(x);
	return n.k == fk::ex || n.k == fk::all
		|| std::ranges::any_of(n.ch, [&](fid c) { return quantified(g, c); });
}

/// ex V (equations && n inequations), or its negation.
fid clause(ir& g, generator& r, int n, vid c) {
	std::vector<vid> V, in{ c };
	for (int i = r.roll(1, 2); i > 0; --i) V.push_back(r.element());
	in.insert(in.end(), V.begin(), V.end());
	std::vector<fid> m;
	for (int i = r.roll(0, 2); i > 0; --i) m.push_back(g.eq0(r.term(in, {}, 2)));
	for (int i = 0; i < n; ++i) m.push_back(g.ne0(r.term(in, {}, 2)));
	const fid f = g.ex(V, g.conj(m));
	return r.chance(50) ? g.neg(f) : f;
}

/// Sample without replacement. An optional parameter is independent of
/// the choice of head. Complementing every bound literal gives the dual.
tid random_clause(ir& g, generator& r, std::vector<tid> atoms, bool dual, tid parameter) {
	tid c = r.chance(40) ? g.lit(parameter, r.chance(50)) : g.zero();
	bool head = r.chance(80);
	for (int n = r.roll(1, static_cast<int>(atoms.size())); n > 0; --n) {
		const tid a = r.pick(atoms);
		std::erase(atoms, a);
		c = g.disj(c, g.lit(a, head != dual));
		head = false;
	}
	return c;
}

} // namespace

TEST_SUITE("second order: Horn clauses at the corner and its neighbours") {
	TEST_CASE("fixed tuples and parameters against enumeration, with and without the row") {
		size_t truths = 0, total = 0;
		for (size_t i = 0; i < 300 * rounds(); ++i) {
			const unsigned w = i % 8 ? 1 : 2;
			mask_constants k(w);
			ir g(k);
			generator r(g, k.full, 43 + static_cast<uint32_t>(i) * 7919u);
			const bool dual = r.chance(50);
			const vid x = r.element(), y = r.element(), p = r.element();
			const tid a = g.var(x), b = g.var(y);
			const vid f = r.function(1);
			const bool binary = w == 1 && r.chance(50);
			const vid h = r.function(binary ? 2u : 1u);
			const tid u = g.app(f, { r.chance(50) ? a : b });
			std::vector<tid> args{ b };
			if (binary) args.push_back(r.chance(80) ? a : b);
			const tid v = g.app(h, args);
			// Keep the two choices in one component, even with one random clause.
			tid H = g.conj(g.disj(g.lit(a, dual), g.lit(u, !dual)),
				g.disj(g.lit(u, dual), g.lit(v, !dual)));
			for (int j = r.roll(1, 5); j > 0; --j)
				H = g.conj(H, random_clause(g, r, { a, b, u, v }, dual, g.var(p)));
			const fid phi = g.ex({ f, h }, g.all({ x, y }, g.eq(H, g.one())));
			INFO("case ", i, " W=", w, ": ", g.str(phi));
			for (bool on : { true, false }) {
				elimination_options o;
				o.horn_clauses = on;
				eliminator e(g, o);
				const fid out = e.eliminate_all(phi);
				REQUIRE(e.st.failed == 0);
				REQUIRE((e.st.horn_clauses != 0) == on);
				if (on) {
					CHECK(e.st.opened == 0);
					CHECK(e.st.coefficients == 0);
					CHECK_FALSE(quantified(g, out));
				}
				// The oracle ranges over the original coefficient vectors
				// and all values of x, y and the free parameter.
				REQUIRE(agree(g, w, phi, out, truths) == true);
				total += g.mentions(phi, p) ? k.full + 1 : 1;
			}
		}
		CHECK(truths > 0);
		CHECK(truths < total);
	}

	TEST_CASE("a bit can depend only on universals to its left") {
		size_t truths = 0;
		for (size_t i = 0; i < 250 * rounds(); ++i) {
			mask_constants k(1);
			ir g(k);
			generator r(g, k.full, 44 + static_cast<uint32_t>(i) * 7919u);
			const bool dual = r.chance(50);
			vids xs;
			std::vector<tid> atoms;
			for (int j = 0; j < 6; ++j) {
				xs.push_back(r.element());
				atoms.push_back(g.var(xs.back()));
			}
			tid H = g.one();
			for (int j = 0; j < 8; ++j)
				H = g.conj(H, random_clause(g, r, atoms, dual, g.zero()));
			fid phi = g.eq(H, g.one());
			for (vid x : xs) phi = r.chance(50) ? g.ex({ x }, phi) : g.all({ x }, phi);
			INFO("case ", i, ": ", g.str(phi));
			eliminator e(g);
			const fid out = e.eliminate_all(phi);
			if (g.f(phi).binds()) CHECK(e.st.horn_clauses == 1);
			REQUIRE(agree(g, 1, phi, out, truths) == true);
		}
	}

	TEST_CASE("a function sees its tuple and an element sees only earlier universals") {
		for (unsigned w : { 1u, 2u }) {
			mask_constants k(w);
			ir g(k);
			const vid f = g.new_fn("f", 1), x = g.new_var("x");
			const vid y = g.new_var("y"), z = g.new_var("z");
			const tid a = g.var(x), b = g.var(y), c = g.var(z);
			const tid u = g.app(f, { c }), p = g.var(g.new_var("p"));
			// z <= f(z), x & f(z) <= y, y <= z | p.
			const fid H = g.eq0(g.disj({ g.conj(c, g.neg(u)),
				g.conj({ a, u, g.neg(b) }), g.conj({ b, g.neg(c), g.neg(p) }) }));
			for (bool early : { true, false }) {
				// With x = 1, playing z = 1 and z = 0 forces 1 <= y <= p
				// for an early y. A late y can be x & z. Take f(z) = z.
				const fid body = early ? g.ex({ y }, g.all({ z }, H))
					: g.all({ z }, g.ex({ y }, H));
				const fid phi = g.ex({ f }, g.all({ x }, body));
				eliminator e(g);
				const fid out = e.eliminate_all(phi);
				CHECK(e.st.horn_clauses == 1);
				size_t truths = 0;
				REQUIRE(agree(g, w, phi, out, truths) == true);
				CHECK(truths == (early ? 1u : k.full + 1));
			}
		}
	}

	TEST_CASE("a wide all-ex prefix leaves no diagram to build") {
		mask_constants k(1);
		ir g(k);
		vids xs, ys;
		tid H = g.one();
		for (size_t i = 0; i < 30; ++i) {
			xs.push_back(g.fresh("x"));
			ys.push_back(g.fresh("y"));
			const tid x = g.var(xs.back()), y = g.var(ys.back());
			H = g.conj(H, g.disj(g.neg(x), y));
			H = g.conj(H, g.disj(g.neg(y), x));
		}
		// Each y can copy its x, but y0 cannot also imply x29.
		for (bool clash : { false, true }) {
			const tid extra = g.disj(g.neg(g.var(ys.front())), g.var(xs.back()));
			const fid phi = g.all(xs, g.ex(ys, g.eq(clash ? g.conj(H, extra) : H, g.one())));
			eliminator e(g);
			CHECK(e.eliminate_all(phi) == (clash ? g.F() : g.T()));
			CHECK(e.st.horn_clauses == 1);
		}
	}

	TEST_CASE("independent functions sharing an equation and its universal variables") {
		mask_constants k(2);
		ir g(k);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
		const vid x = g.new_var("x"), y = g.new_var("y"), p = g.new_var("p");
		const tid a = g.var(x), b = g.var(y), u = g.app(f, { a });
		// p & x <= f(x) <= y forces p = 0. The other part just asks for h(x) = x.
		const tid bad = g.disj({ g.conj({ g.var(p), a, g.neg(u) }),
			g.conj(u, g.neg(b)), g.xr(g.app(h, { a }), a) });
		const fid phi = g.ex({ f, h }, g.all({ x, y }, g.eq0(bad)));
		eliminator e(g);
		const fid out = e.eliminate_all(phi);
		CHECK(e.st.horn_clauses > 0);
		size_t truths = 0;
		REQUIRE(agree(g, 2, phi, out, truths) == true);
		CHECK(truths == 1);
	}

	TEST_CASE("a guarded cycle gives samples in argument order") {
		mask_constants k(2);
		ir g(k);
		const vid f = g.new_fn("f", 2), h = g.new_fn("h", 1);
		const vid x = g.new_var("x"), y = g.new_var("y");
		const tid a = g.var(x), b = g.var(y), p = g.var(g.new_var("p"));
		const tid q = g.var(g.new_var("q"));
		const tid u = g.app(f, { b, a }), v = g.app(h, { b });
		// p & x <= f(y,x) <= h(y), q & h(y) <= f(y,x).
		// The least h is p, the least f is p & (x | q).
		const tid bad = g.disj({ g.conj({ p, a, g.neg(u) }),
			g.conj(u, g.neg(v)), g.conj({ q, v, g.neg(u) }) });
		horn_matrix matrix(g);
		REQUIRE(matrix.run({ f, h }, g.all({ x, y }, g.eq0(bad))) == g.T());
		const auto fs = matrix.samples(f), hs = matrix.samples(h);
		REQUIRE(fs.size() == 3);
		REQUIRE(hs.size() == 2);
		size_t truths = 0;
		for (tid t : { fs[0], fs[1], hs[0], hs[1] })
			CHECK(agree(g, 2, g.eq(t, p), g.T(), truths) == true);
		CHECK(agree(g, 2, g.eq(fs[2], g.conj(p, q)), g.T(), truths) == true);
	}

	TEST_CASE("one function at several tuples against enumeration") {
		size_t truths = 0, total = 0, met = 0;
		for (size_t i = 0; i < 300 * rounds(); ++i) {
			const unsigned w = i % 8 ? 1 : 2;
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 45 + static_cast<uint32_t>(i) * 7919u);
			const bool dual = r.chance(50), inner = w == 1 && r.chance(40);
			const vid p = r.element(), z = r.element();
			vids xs;
			std::vector<tid> names;
			for (unsigned j = 0; j < (w == 1 ? 3u : 2u); ++j) {
				xs.push_back(r.element());
				names.push_back(g.var(xs.back()));
			}
			// No call repeats a variable, or each has its first one again.
			const bool wide = w == 1 && r.chance(60), again = wide && r.chance(50);
			const vid f = r.function(wide ? 3u : 2u);
			auto call = [&] {
				std::vector<tid> left = names, args;
				while (args.size() < (wide && !again ? 3u : 2u)) {
					args.push_back(r.pick(left));
					std::erase(left, args.back());
				}
				if (again) args.push_back(args.front());
				return g.app(f, args);
			};
			const tid u = call();
			tid v = call();
			while (v == u) v = call();
			std::vector<tid> atoms = names;
			atoms.push_back(u);
			atoms.push_back(v);
			if (inner) atoms.push_back(g.var(z));
			tid H = g.conj(g.disj(g.lit(names[0], dual), g.lit(u, !dual)),
				g.disj(g.lit(u, dual), g.lit(v, !dual)));
			for (int j = r.roll(1, 5); j > 0; --j)
				H = g.conj(H, random_clause(g, r, atoms, dual, g.var(p)));
			// z may depend on the first two variables only.
			fid body = g.eq(H, g.one());
			if (w == 1) body = g.all({ xs[2] }, body);
			if (inner) body = g.ex({ z }, body);
			body = g.all({ xs[0], xs[1] }, body);
			const fid phi = g.ex({ f }, body);
			INFO("case ", i, " W=", w, ": ", g.str(phi));
			eliminator e(g);
			const fid out = e.eliminate_all(phi);
			REQUIRE(e.st.failed == 0);
			CHECK(e.st.horn_clauses != 0);
			CHECK(e.st.coefficients == 0);
			REQUIRE(agree(g, w, phi, out, truths) == true);
			total += g.mentions(phi, p) ? k.full + 1 : 1;

			// The function made of the samples does what some function can do.
			horn_matrix matrix(g);
			const auto is = matrix.run({ f }, body);
			REQUIRE(is.has_value());
			if (*is == g.F()) continue;
			const auto s = matrix.samples(f);
			REQUIRE(s.size() == (wide ? 4u : 3u));
			substitution by;
			for (tid a : { u, v }) {
				tid t = s[0];
				for (size_t j = 1; j < s.size(); ++j) {
					const tid x = g.t(a).ch[j - 1];
					t = matrix.dual(f) ? g.disj(t, g.conj(x, s[j]))
						: g.conj(t, g.disj(x, s[j]));
				}
				by.apps[a] = t;
			}
			REQUIRE(agree(g, w, op.replaced(body, by), *is, met) == true);
		}
		CHECK(truths > 0);
		CHECK(truths < total);
		CHECK(met > 0);
	}

	TEST_CASE("a rotated call of forty places") {
		mask_constants k(1);
		ir g(k);
		const vid f = g.new_fn("f", 40), p = g.new_var("p");
		vids xs;
		std::vector<tid> args;
		for (size_t i = 0; i < 40; ++i) {
			xs.push_back(g.fresh("x"));
			args.push_back(g.var(xs.back()));
		}
		const tid x1 = args.front(), u = g.app(f, args);
		std::rotate(args.begin(), args.begin() + 1, args.end());
		const tid v = g.app(f, args);
		// x1 <= f(x) <= f(x rotated): with a single 0 at x2, f is 1 where its
		// second argument is 0, hence also where its first one is. There
		// p & f(x) <= x1 asks for p = 0.
		const fid phi = g.ex({ f }, g.all(xs, g.eq0(g.disj({ g.conj(x1, g.neg(u)),
			g.conj(u, g.neg(v)), g.conj({ g.var(p), u, g.neg(x1) }) }))));
		eliminator e(g);
		CHECK(e.eliminate_all(phi) == g.eq0(g.var(p)));
		CHECK(e.st.horn_clauses == 1);
	}

	TEST_CASE("the neighbours are insufficient outside the hypotheses") {
		mask_constants k(1);
		ir g(k);
		const vid f = g.new_fn("f", 2), x = g.new_var("x"), y = g.new_var("y");
		const tid a = g.var(x), b = g.var(y), u = g.app(f, { a, b });
		auto all = [&](tid H) { return g.all({ x, y }, g.eq(H, g.one())); };
		const fid almost = all(g.conj({ g.disj({ a, b, u }), g.disj(g.neg(u), a),
			g.disj({ g.neg(a), g.neg(b), u }) }));
		CHECK_FALSE(horn_matrix(g).run({ f }, almost));
		CHECK(eliminator(g).eliminate_all(g.ex({ f }, almost)) == g.F());
		CHECK(horn_matrix(g).run({ f }, all(g.disj(g.neg(u), g.app(f, { b, a })))) == g.T());
		CHECK_FALSE(horn_matrix(g).run({ f }, all(g.disj(g.neg(u), g.app(f, { a, a })))));
		CHECK_FALSE(horn_matrix(g).run({ f }, all(g.app(f, { a, g.neg(b) }))));
		CHECK_FALSE(horn_matrix(g).run({ f }, all(g.disj(u, g.leaf(g.new_leaf({ x }))))));
		CHECK_FALSE(horn_matrix(g).run({}, all(u)));
		CHECK_FALSE(horn_matrix(g).run({}, g.all({ f }, all(u))));
		g.vars[f].bool_coeffs = true;
		CHECK_FALSE(horn_matrix(g).run({ f }, all(u)));
	}
}

TEST_SUITE("second order: variables defined around a cycle") {
	TEST_CASE("definitions through one variable against enumeration") {
		size_t truths = 0, total = 0;
		for (size_t i = 0; i < 400 * rounds(); ++i) {
			const unsigned w = 1 + static_cast<unsigned>(i % 2);
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 46 + static_cast<uint32_t>(i) * 7919u);
			const vid f = r.function(1), h = r.function(w == 1 ? 2u : 1u);
			const tid p = w == 1 ? g.var(r.element())
				: g.cst(static_cast<cid>(r.roll(1, 2)));
			// x is on every cycle, wherever it stands among the others.
			vids V;
			for (int j = r.roll(2, w == 1 ? 5 : 3); j > 0; --j) V.push_back(r.element());
			std::vector<tid> free;
			for (vid v : V) free.push_back(g.var(v));
			auto take = [&] {
				const tid v = r.pick(free);
				std::erase(free, v);
				return v;
			};
			const tid x = take();
			std::vector<tid> at{ x }, called;
			auto call = [&] {
				if (r.chance(50)) return g.app(f, { r.pick(at) });
				std::vector<tid> args{ r.pick(at) };
				if (w == 1) args.push_back(r.chance(20) ? p : r.pick(at));
				return g.app(h, args);
			};
			std::vector<fid> m;
			while (!free.empty()) {
				const tid v = take();
				const bool link = !called.empty() && r.chance(30);
				m.push_back(g.eq(v, link ? g.lit(r.pick(called), r.chance(50)) : call()));
				at.push_back(v);
				if (!link) called.push_back(v);
			}
			m.push_back(g.eq(x, r.chance(50) ? g.lit(called.back(), r.chance(70)) : call()));
			// Another equation, and at most one inequation.
			if (r.chance(30)) m.push_back(g.eq0(g.conj(r.pick(at), g.lit(p, r.chance(50)))));
			if (r.chance(30)) m.push_back(g.ne0(g.conj(r.pick(at), g.lit(p, r.chance(50)))));
			fid phi = g.ex(V, g.conj(m));
			if (r.chance(50)) phi = g.neg(phi);
			horn_eliminator e(g, op);
			const fid out = e.run(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			REQUIRE_FALSE(quantified(g, out));
			// What folds while it is built has no variable left to eliminate.
			CHECK(e.eliminated == (quantified(g, phi) ? V.size() : 0));
			REQUIRE(agree(g, w, phi, out, truths) == true);
			size_t values = 1;
			for (vid v : g.fv(phi)) for (size_t c = size_t(1) << g.vars[v].arity; c > 0; --c)
				values *= k.full + 1;
			total += values;
		}
		CHECK(truths > 0);
		CHECK(truths < total);
	}

	TEST_CASE("once around and twice around sixteen functions") {
		// x_j = f_j(x_1, .., x_{j-1}) and x_1 = x_n, or the same once more from x_n on
		for (bool twice : { false, true }) for (bool atoms : { false, true }) {
			mask_constants k(2, false, !atoms);
			ir g(k);
			vids fs, xs;
			for (unsigned j = 1; j < 16; ++j) fs.push_back(g.new_fn("f" + std::to_string(j), j));
			std::vector<fid> m;
			const vid first = g.fresh("x");
			xs.push_back(first);
			tid last = g.var(first);
			for (int i = 0; i < (twice ? 2 : 1); ++i) {
				std::vector<tid> at{ last };
				for (vid f : fs) {
					xs.push_back(g.fresh("x"));
					m.push_back(g.eq(g.var(xs.back()), g.app(f, at)));
					at.push_back(g.var(xs.back()));
				}
				last = at.back();
			}
			m.push_back(g.eq(g.var(first), last));
			const fid phi = g.all(fs, g.ex(xs, g.conj(m)));
			// A function t of one bit has t(t(0)) <= t(t(1)); one time around,
			// the last function can be the complement of its first argument.
			eliminator e(g);
			const fid out = e.eliminate_all(phi);
			INFO("twice ", twice, ", atoms ", atoms, ": ", g.str(out));
			CHECK(out == (twice ? g.T() : g.F()));
			CHECK(e.st.horn >= xs.size());
		}
	}

	TEST_CASE("a long way through functions of one argument") {
		mask_constants k(2);
		ir g(k);
		vids fs, xs;
		std::vector<fid> m;
		for (int j = 0; j < 40; ++j) {
			fs.push_back(g.new_fn("f" + std::to_string(j), 1));
			xs.push_back(g.fresh("x"));
		}
		for (size_t j = 0; j < 40; ++j)
			m.push_back(g.eq(g.var(xs[(j + 1) % 40]), g.app(fs[j], { g.var(xs[j]) })));
		ops op(g);
		horn_eliminator h(g, op);
		const fid out = h.run(g.ex(xs, g.conj(m)));
		CHECK_FALSE(quantified(g, out));
		CHECK(h.eliminated == 40);
		CHECK(op.apps(out).size() == 80);
		// All of them the identity, or one the complement.
		for (bool turned : { false, true }) {
			substitution by;
			for (size_t j = 0; j < 40; ++j) for (bool b : { false, true })
				by.apps[g.app(fs[j], { b ? g.one() : g.zero() })]
					= b != (turned && j == 17) ? g.one() : g.zero();
			CHECK(op.replaced(out, by) == (turned ? g.F() : g.T()));
		}
	}

	TEST_CASE("a variable bound further out does not enter a call of a function looked for") {
		mask_constants k(2);
		ir g(k);
		ops op(g);
		const vid f = g.new_fn("f", 2);
		const vid x = g.new_var("x"), y = g.new_var("y");
		const vids z{ g.new_var("z1"), g.new_var("z2"), g.new_var("z3") };
		const tid a = g.var(x), b = g.var(y);
		const tid low = g.conj(a, g.var(z[0])), high = g.conj(g.var(z[1]), g.var(z[2]));
		// x = f(x, y) and y = x z1 | z2 z3: without y the call holds each z
		const fid loop = g.ex({ x, y }, g.conj(
			g.eq(a, g.app(f, { a, b })), g.eq(b, g.disj(low, high))));
		const fid bound = g.all(z, loop);
		CHECK(op.argument_vars(bound, { f }) == vidset{ x, y });
		CHECK(horn_eliminator(g, op).run(bound, op.argument_vars(bound, { f })) == bound);
		// The same for a function bound there.
		const vid h = g.new_fn("h", 1);
		const tid at_0 = g.app(h, { g.zero() }), at_1 = g.app(h, { g.one() });
		const fid held = g.all({ h }, g.ex({ x, y }, g.conj(g.eq(a, g.app(f, { a, b })),
			g.eq(b, g.disj(g.conj(a, at_0), g.conj(g.neg(a), at_1))))));
		CHECK(horn_eliminator(g, op).run(held, { x, y }) == held);
		// A block inside keeps the arguments of its own functions. f is of one
		// further out, and so is each z.
		CHECK(horn_eliminator(g, op).run(loop, { z[0] }) == loop);
		// Nor is it taken when those functions have just left: h becomes 1.
		CHECK(horn_eliminator(g, op).run(loop, {}) == loop);
		const fid both = g.ex({ x, y }, g.conj({ g.eq(a, g.app(f, { a, b })),
			g.eq(b, g.disj(low, high)), g.eq0(g.conj(low, g.app(h, { g.var(z[0]) }))) }));
		const auto left = eliminator(g).all_block({ h }, both);
		REQUIRE(left.has_value());
		CHECK_FALSE(g.mentions(*left, h));
		CHECK(op.argument_vars(*left, { f }) == vidset{ x, y });
		// They are free, or f is given.
		CHECK_FALSE(quantified(g, horn_eliminator(g, op).run(loop, { x, y })));
		CHECK(horn_eliminator(g, op).run(bound) != bound);
		CHECK(eliminator(g).eliminate_all(g.ex({ f }, bound)) == g.T());
	}

	TEST_CASE("what no single variable cuts stays") {
		mask_constants k(2);
		ir g(k);
		ops op(g);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 2);
		const vid x = g.new_var("x"), y = g.new_var("y"), z = g.new_var("z");
		const tid a = g.var(x), b = g.var(y), c = g.var(z);
		const fid loop = g.eq(a, g.app(f, { a }));
		const std::vector<std::pair<const char*, fid>> all{
			{ "each on a cycle of its own", g.ex({ x, y }, g.conj(
				g.eq(a, g.app(h, { a, b })), g.eq(b, g.app(h, { b, a })))) },
			{ "no cycle", g.ex({ x, y }, g.conj({
				g.eq(a, g.app(f, { b })), g.eq(b, c), g.ne0(g.app(h, { a, b })) })) },
			{ "one that nothing defines", g.ex({ x, y }, g.conj(
				loop, g.eq0(g.conj(a, g.app(h, { b, a }))))) },
			{ "two inequations over four elements", g.ex({ x }, g.conj({
				loop, g.ne0(a), g.ne0(g.neg(a)) })) },
			{ "a term that is not read", g.ex({ x }, g.conj(
				loop, g.eq0(g.disj(a, g.leaf(g.new_leaf({ x })))))) } };
		for (const auto& [what, phi] : all) {
			INFO(what);
			CHECK(horn_eliminator(g, op).run(phi) == phi);
		}
	}
}

TEST_SUITE("second order: at most one inequation") {

	TEST_CASE("clauses with no or one inequation, in every algebra") {
		size_t same = 0, truths = 0, total = 0;
		for (size_t i = 0; i < 900 * rounds(); ++i) {
			const unsigned w = 1 + static_cast<unsigned>(i % 3);
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 31 + static_cast<uint32_t>(i) * 7919u);
			const fid phi = clause(g, r, r.roll(0, 1), r.element());
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			// always exact here, so nothing may stay
			REQUIRE_FALSE(quantified(g, out));
			const auto a = agree(g, w, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			total += k.full + 1;
		}
		std::cout << "one inequation: same " << same << ", true " << truths
			<< " of " << total << "\n";
		CHECK(same > 800 * rounds());
		CHECK(truths * 10 > total);
		CHECK(truths * 10 < total * 9);
	}
	TEST_CASE("several inequations: only where it is exact") {
		size_t same = 0, kept = 0, gone = 0, truths = 0;
		for (size_t i = 0; i < 900 * rounds(); ++i) {
			const unsigned w = 1 + static_cast<unsigned>(i % 3);
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 32 + static_cast<uint32_t>(i) * 7919u);
			const fid phi = clause(g, r, r.roll(2, 3), r.element());
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			const auto a = agree(g, w, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			if (w > 1) ++(quantified(g, out) ? kept : gone);
			else CHECK_FALSE(quantified(g, out)); // one bit: all is one equation
		}
		std::cout << "several inequations: same " << same << ", kept " << kept
			<< ", gone " << gone << "\n";
		CHECK(kept > 100 * rounds());
		CHECK(gone > 50 * rounds());
	}
	TEST_CASE("random formulas, any quantifiers") {
		size_t same = 0, truths = 0, free_of = 0;
		for (size_t i = 0; i < 900 * rounds(); ++i) {
			const unsigned w = 1 + static_cast<unsigned>(i % 3);
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 33 + static_cast<uint32_t>(i) * 7919u);
			const fid phi = r.formula({ r.element() }, {}, 3, 4);
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			const auto a = agree(g, w, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			free_of += !quantified(g, out);
			if (w == 1) CHECK_FALSE(quantified(g, out));
		}
		std::cout << "random: same " << same << ", without quantifiers " << free_of
			<< "\n";
		CHECK(same > 800 * rounds());
		CHECK(free_of > 500 * rounds());
	}
	TEST_CASE("a variable inside an argument stays") {
		// f is free, so its applications are read as they stand: x in f(x) is
		// no variable of the term's own
		size_t same = 0, truths = 0, left = 0;
		for (size_t i = 0; i < 600 * rounds(); ++i) {
			const unsigned w = 1 + static_cast<unsigned>(i % 2);
			mask_constants k(w);
			ir g(k);
			ops op(g);
			generator r(g, k.full, 36 + static_cast<uint32_t>(i) * 7919u);
			const vid f = r.function(1);
			const fid phi = r.formula({ r.element() }, { f }, 2, 3);
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			const auto a = agree(g, w, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			left += quantified(g, out);
		}
		std::cout << "in arguments: same " << same << ", with quantifiers "
			<< left << ", true " << truths << "\n";
		CHECK(same > 500 * rounds());
		CHECK(left > 100 * rounds());
	}
	TEST_CASE("two inequations count atoms: not a step of this kind") {
		// x != 0 && x' != 0 needs two atoms, x c != 0 && x' c != 0 two below c
		for (unsigned w : { 1u, 2u, 3u }) for (bool with_c : { false, true }) {
			mask_constants k(w);
			ir g(k);
			ops op(g);
			const vid x = g.new_var("x"), c = g.new_var("c");
			const tid tx = g.var(x), tc = with_c ? g.var(c) : g.one();
			const fid phi = g.ex({ x }, g.conj(g.ne0(g.conj(tx, tc)),
				g.ne0(g.conj(g.neg(tx), tc))));
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			size_t truths = 0;
			INFO("W=", w, " ", g.str(out));
			CHECK(agree(g, w, phi, out, truths) == true);
			CHECK(quantified(g, out) == (w > 1));
			CHECK((h.refused > 0) == (w > 1));
			if (!with_c) CHECK(truths == (w > 1 ? 1 : 0));
		}
		// with no atoms each half can be met on a part of its own
		mask_constants k(2, false, true);
		ir g(k);
		ops op(g);
		const vid x = g.new_var("x");
		CHECK(horn_eliminator(g, op).run(g.ex({ x }, g.conj(g.ne0(g.var(x)),
			g.ne0(g.neg(g.var(x)))))) == g.T());
	}
	TEST_CASE("conjunctions that only look like several inequations") {
		mask_constants k(3);
		ir g(k);
		ops op(g);
		const vid x = g.new_var("x"), y = g.new_var("y"), c = g.new_var("c"),
			d = g.new_var("d");
		const tid tx = g.var(x), ty = g.var(y), tc = g.var(c), td = g.var(d);
		const std::vector<std::pair<const char*, fid>> all{
			{ "the larger one follows", g.ex({ x }, g.conj(
				g.ne0(tx), g.ne0(g.disj(tx, tc)))) },
			{ "it follows from the equation", g.ex({ x }, g.conj({
				g.eq0(g.conj(tx, g.neg(tc))), g.ne0(tx), g.ne0(g.conj(tx, tc)) })) },
			{ "one of two under ||", g.ex({ x }, g.conj(
				g.disj(g.ne0(tx), g.ne0(g.conj(tx, tc))), g.eq0(g.conj(tx, td)))) },
			{ "an equation that implies the other", g.ex({ x }, g.conj(
				g.disj(g.eq0(tx), g.eq0(g.conj(tx, tc))), g.ne0(g.conj(tx, td)))) },
			{ "each variable meets one", g.ex({ x, y }, g.conj(
				g.ne0(g.conj(tx, tc)), g.ne0(g.conj(ty, td)))) },
			{ "a universal over an implication", g.all({ x }, g.disj(
				g.ne0(g.conj(tx, tc)), g.eq0(g.conj(tx, td)))) } };
		for (const auto& [what, phi] : all) {
			horn_eliminator h(g, op);
			const fid out = h.run(phi);
			size_t truths = 0;
			INFO(what, ": ", g.str(out));
			CHECK_FALSE(quantified(g, out));
			CHECK(agree(g, 3, phi, out, truths) == true);
		}
	}
	TEST_CASE("functions over a finite algebra: Horn blocks need no solver") {
		// one equation and one inequation under quantifiers of their own; the
		// control has two inequations. The solver is only counted here
		size_t horn = 0, asked_horn = 0, asked_two = 0, same = 0, truths = 0;
		for (size_t i = 0; i < 400 * rounds(); ++i) {
			const bool two = i % 4 == 3;
			mask_constants k(2);
			ir g(k);
			generator r(g, k.full, 34 + static_cast<uint32_t>(i) * 7919u);
			const vid f = r.function(1);
			auto atom = [&](bool eq) {
				std::vector<vid> V{ r.element(), r.element() };
				const tid t = r.term(V, { f }, 2);
				fid a = eq ? g.eq0(t) : g.ne0(t);
				for (vid v : V) a = r.chance(60) ? g.all({ v }, a) : g.ex({ v }, a);
				return a;
			};
			std::vector<fid> m{ atom(true), atom(false) };
			if (two) m.push_back(atom(false));
			const fid phi = g.ex({ f }, g.conj(m));
			elimination_options o;
			size_t asked = 0;
			o.decide = [&](ir&, const vids&, fid) -> std::optional<fid> {
				++asked;
				return std::nullopt;
			};
			eliminator e(g, o);
			const fid out = e.eliminate_all(phi);
			INFO("case ", i, ": ", g.str(phi), " into ", g.str(out));
			const auto a = agree(g, 2, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			(two ? asked_two : asked_horn) += asked;
			if (!two) {
				CHECK((out == g.T() || out == g.F()));
				++horn;
			}
		}
		std::cout << "blocks: same " << same << ", Horn " << horn
			<< ", asked for them " << asked_horn << ", for the others "
			<< asked_two << ", true " << truths << "\n";
		CHECK(asked_horn == 0);
	}
	TEST_CASE("over one bit every function block is decided on its terms") {
		size_t same = 0, truths = 0;
		for (size_t i = 0; i < 600 * rounds(); ++i) {
			mask_constants k(1);
			ir g(k);
			generator r(g, k.full, 35 + static_cast<uint32_t>(i) * 7919u);
			std::vector<vid> fs{ r.function(static_cast<unsigned>(r.roll(1, 2))) };
			if (r.chance(40)) fs.push_back(r.function(1));
			const vid c = r.element();
			const fid phi = g.ex(fs, r.formula({ c }, fs, 2, 3));
			elimination_options o;
			// the prefix rule alone reads the disjunctions, or the Horn step
			o.horn = r.chance(50);
			if (!o.horn) o.naming = o.fold = o.open = false;
			eliminator e(g, o);
			const fid out = e.eliminate_all(phi);
			INFO("case ", i, ": ", g.str(phi), " into ", g.str(out));
			const auto a = agree(g, 1, phi, out, truths);
			REQUIRE((!a || *a));
			same += a.has_value();
			if (o.horn) CHECK_FALSE(quantified(g, out));
		}
		std::cout << "one bit: same " << same << ", true " << truths << "\n";
		CHECK(same > 500 * rounds());
	}
}

} // namespace idni::tau_lang::second_order::test
