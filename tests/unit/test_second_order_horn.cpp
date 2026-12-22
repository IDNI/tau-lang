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

} // namespace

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
			o.decide = [&](ir&, const vids&, fid) -> std::optional<bool> {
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
