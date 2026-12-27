// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Second order, the hard rest: cegar_decide (second_order/so_cegar.h)
// against brute force.
//
// Random closed sentences `ex F phi` over B = 2^W: one or two function
// variables of arity 1 or 2 (sometimes with 0/1 minterm coefficients), in the
// outer block or one of them bound inside, up to three inner element
// quantifiers of either kind at any place of the negation normal form,
// terms with constants and nested applications. The oracle evaluates the IR
// by enumerating every value of every bound variable (a function by its
// minterm coefficients, f(t) = U_a f(a) t^a). Also: answers under small
// budgets are never wrong, what the method does not read gives nullopt,
// sentences whose truth is known, and sentences decided at points
// (second_order/so_pointwise.h), where the solver judges one bit.
//
// Standalone, without the Tau build:
//   g++ -std=c++23 -O2 -DSO_CEGAR_STANDALONE -I<dir of doctest.h> -Isrc
//     tests/unit/test_so_cegar.cpp -L<cvc5 lib> -l:libcvc5.so.1
//     -Wl,-rpath,<cvc5 lib> -o test_so_cegar
// SO_CEGAR_ROUNDS (default 3000) and SO_CEGAR_SEED (default 1) set the
// random run.

#ifdef SO_CEGAR_STANDALONE
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#else
#include "test_init.h"
#endif

#include <algorithm>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "second_order/so_cegar.h"
#include "second_order/so_pointwise.h"
#include "second_order_oracle.h"

namespace so = idni::tau_lang::second_order;

namespace {

/// B = 2^W; a constant is its own bit vector.
struct bits_constants : so::constants {
	explicit bits_constants(unsigned w) : W(w), mask((so::cid(1) << w) - 1) {}
	unsigned W;
	so::cid mask;
	so::cid zero() override { return 0; }
	so::cid one() override { return mask; }
	so::cid meet(so::cid a, so::cid b) override { return a & b; }
	so::cid join(so::cid a, so::cid b) override { return a | b; }
	so::cid complement(so::cid a) override { return ~a & mask; }
	std::optional<bool> is_zero(so::cid a) override { return a == 0; }
	unsigned bits() override { return W; }
	bool bit(so::cid a, unsigned i) override { return (a >> i) & 1; }
};

/// The same algebra without a bit reading.
struct unread_constants : bits_constants {
	using bits_constants::bits_constants;
	unsigned bits() override { return 0; }
};

/// Direct evaluation over B = 2^W by enumeration.
struct oracle {
	oracle(so::ir& i, unsigned w)
		: I(i), mask((uint64_t(1) << w) - 1), ev(i.vars.size()), fv(i.vars.size()) {}
	so::ir& I;
	uint64_t mask;
	std::vector<uint64_t> ev;               // element values
	std::vector<std::vector<uint64_t>> fv;  // minterm coefficients

	uint64_t term(so::tid x) {
		const so::tnode& n = I.t(x);
		switch (n.k) {
		case so::tk::zero: return 0;
		case so::tk::one: return mask;
		case so::tk::var: return ev[n.a];
		case so::tk::cst: return n.a & mask;
		case so::tk::neg: return ~term(n.ch[0]) & mask;
		case so::tk::conj: return term(n.ch[0]) & term(n.ch[1]);
		case so::tk::disj: return term(n.ch[0]) | term(n.ch[1]);
		case so::tk::xr: return term(n.ch[0]) ^ term(n.ch[1]);
		case so::tk::app: {
			std::vector<uint64_t> t;
			for (so::tid c : n.ch) t.push_back(term(c));
			const std::vector<uint64_t>& co = fv[n.a];
			uint64_t r = 0;
			for (uint64_t a = 0; a < co.size(); ++a) {
				uint64_t e = mask; // t^a
				for (size_t j = 0; j < t.size(); ++j)
					e &= (a >> j) & 1 ? t[j] : ~t[j] & mask;
				r |= co[a] & e;
			}
			return r;
		}
		default: FAIL("the oracle met an unexpected term"); return 0;
		}
	}
	bool holds(so::fid x) {
		const so::fnode& n = I.f(x);
		switch (n.k) {
		case so::fk::t: return true;
		case so::fk::f: return false;
		case so::fk::eq0: return term(n.a) == 0;
		case so::fk::ne0: return term(n.a) != 0;
		case so::fk::conj:
			for (so::fid c : n.ch) if (!holds(c)) return false;
			return true;
		case so::fk::disj:
			for (so::fid c : n.ch) if (holds(c)) return true;
			return false;
		case so::fk::ex: case so::fk::all:
			return quant(n.k == so::fk::ex, n.vars, 0, n.ch[0]);
		default: FAIL("the oracle met an unexpected formula"); return false;
		}
	}
	bool quant(bool exists, const std::vector<so::vid>& vs, size_t i, so::fid body) {
		if (i == vs.size()) return holds(body);
		const so::vid v = vs[i];
		const so::var_info& vi = I.vars[v];
		if (!vi.fn) {
			for (uint64_t val = 0; val <= mask; ++val) {
				ev[v] = val;
				if (quant(exists, vs, i + 1, body) == exists) return exists;
			}
			return !exists;
		}
		const size_t k = size_t(1) << vi.arity;
		const uint64_t top = vi.bool_coeffs ? 1 : mask;
		std::vector<uint64_t> idx(k, 0);
		for (;;) {
			fv[v].resize(k);
			for (size_t j = 0; j < k; ++j)
				fv[v][j] = vi.bool_coeffs ? (idx[j] ? mask : 0) : idx[j];
			if (quant(exists, vs, i + 1, body) == exists) return exists;
			size_t j = 0;
			while (j < k && idx[j] == top) idx[j++] = 0;
			if (j == k) break;
			++idx[j];
		}
		return !exists;
	}
	/// ex F phi
	bool sentence(const std::vector<so::vid>& F, so::fid phi) {
		return quant(true, F, 0, phi);
	}
};

/// Random sentences.
struct generator {
	generator(so::ir& i, unsigned w, std::mt19937_64& r)
		: I(i), mask((uint64_t(1) << w) - 1), rng(r) {}
	so::ir& I;
	uint64_t mask;
	std::mt19937_64& rng;
	std::vector<so::vid> elems, fns; // in scope

	struct binder { so::vid v; bool exists; };

	unsigned pick(size_t n) {
		return std::uniform_int_distribution<unsigned>(0, unsigned(n) - 1)(rng);
	}
	bool chance(double p) { return std::uniform_real_distribution<double>(0, 1)(rng) < p; }

	so::tid term(int depth) {
		if (depth == 0 || chance(0.3)) {
			if (!elems.empty() && chance(0.6)) return I.var(elems[pick(elems.size())]);
			if (chance(0.7)) return I.cst(static_cast<so::cid>(rng() & mask));
			return chance(0.5) ? I.zero() : I.one();
		}
		switch (pick(fns.empty() ? 4 : 7)) {
		case 0: return I.neg(term(depth - 1));
		case 1: return I.conj(term(depth - 1), term(depth - 1));
		case 2: return I.disj(term(depth - 1), term(depth - 1));
		case 3: return I.xr(term(depth - 1), term(depth - 1));
		default: {
			const so::vid f = fns[pick(fns.size())];
			std::vector<so::tid> args;
			for (unsigned j = 0; j < I.vars[f].arity; ++j) args.push_back(term(depth - 1));
			return I.app(f, std::move(args));
		}
		}
	}
	so::fid formula(std::vector<binder> pend, int depth) {
		const bool junction = depth > 0 && chance(pend.empty() ? 0.6 : 0.5);
		if (!pend.empty() && !junction) {
			const binder b = pend.front();
			pend.erase(pend.begin());
			auto& scope = I.is_fn(b.v) ? fns : elems;
			scope.push_back(b.v);
			const so::fid body = formula(std::move(pend), depth);
			scope.pop_back();
			return b.exists ? I.ex({ b.v }, body) : I.all({ b.v }, body);
		}
		if (junction) {
			const size_t n = chance(0.8) ? 2 : 3;
			std::vector<std::vector<binder>> parts(n);
			for (const binder& b : pend) parts[pick(n)].push_back(b);
			std::vector<so::fid> ch;
			for (auto& p : parts) ch.push_back(formula(std::move(p), depth - 1));
			return chance(0.5) ? I.conj(std::move(ch)) : I.disj(std::move(ch));
		}
		const so::tid t = term(chance(0.3) ? 3 : 2);
		return chance(0.5) ? I.eq0(t) : I.ne0(t);
	}
};

/// The number of Boolean values a variable has over B = 2^W.
unsigned bits_of(const so::ir& I, so::vid v, unsigned W) {
	const so::var_info& vi = I.vars[v];
	if (!vi.fn) return W;
	return (1u << vi.arity) * (vi.bool_coeffs ? 1 : W);
}

struct sentence {
	std::vector<so::vid> F;
	so::fid phi;
};

/// A random sentence whose enumeration has at most 2^max_bits leaves.
sentence random_sentence(so::ir& I, unsigned W, std::mt19937_64& rng, unsigned max_bits) {
	for (;;) {
		generator g(I, W, rng);
		sentence s;
		std::vector<generator::binder> inner;
		const unsigned nf = 1 + g.pick(2);
		std::vector<so::vid> fs;
		for (unsigned i = 0; i < nf; ++i)
			fs.push_back(I.new_fn("f" + std::to_string(I.vars.size()),
				1 + g.pick(2), g.chance(0.15)));
		s.F.push_back(fs[0]);
		if (nf == 2) {
			if (g.chance(0.6)) s.F.push_back(fs[1]);
			else inner.push_back({ fs[1], g.chance(0.5) });
		}
		if (g.chance(0.1)) s.F.push_back(I.new_var("e" + std::to_string(I.vars.size())));
		const unsigned ne = g.pick(4);
		for (unsigned i = 0; i < ne; ++i)
			inner.push_back({ I.new_var("x" + std::to_string(I.vars.size())), g.chance(0.5) });
		std::shuffle(inner.begin(), inner.end(), rng);
		unsigned bits = 0;
		for (so::vid v : s.F) bits += bits_of(I, v, W);
		for (auto& b : inner) bits += bits_of(I, b.v, W);
		if (bits > max_bits) continue;
		for (so::vid v : s.F) (I.is_fn(v) ? g.fns : g.elems).push_back(v);
		s.phi = g.formula(inner, g.chance(0.5) ? 2 : 3);
		bool used = true;
		for (so::vid v : s.F) used = used && I.mentions(s.phi, v);
		if (used) return s;
	}
}

uint64_t env_or(const char* name, uint64_t dflt) {
	const char* s = std::getenv(name);
	return s && *s ? std::strtoull(s, nullptr, 10) : dflt;
}

constexpr uint64_t ample = uint64_t(1) << 40;

struct tally {
	uint64_t sentences = 0, truths = 0, disagreements = 0, undecided = 0;
	std::map<unsigned, uint64_t> blocks; // sentences by number of quantifier blocks
};

/// The number of quantifier blocks of a prenex form with the fewest
/// alternations (level 0 existential, as in so_cegar.h).
unsigned blocks_of(so::ir& I, so::fid x, unsigned level, bool used) {
	const so::fnode& n = I.f(x);
	switch (n.k) {
	case so::fk::conj: case so::fk::disj: {
		unsigned r = used ? level + 1 : 0;
		for (so::fid c : n.ch) r = std::max(r, blocks_of(I, c, level, used));
		return r;
	}
	case so::fk::ex: case so::fk::all: {
		const bool ex = n.k == so::fk::ex;
		const unsigned lv = !used ? (ex ? 0 : 1) : ex == (level % 2 == 0) ? level : level + 1;
		return std::max(lv + 1, blocks_of(I, n.ch[0], lv, true));
	}
	default: return used ? level + 1 : 0;
	}
}

tally random_run(uint64_t rounds, uint64_t seed, const std::vector<unsigned>& widths,
	unsigned max_bits)
{
	tally t;
	std::mt19937_64 rng(seed);
	for (uint64_t r = 0; r < rounds; ++r) {
		const unsigned W = widths[rng() % widths.size()];
		bits_constants C(W);
		so::ir I(C);
		sentence s = random_sentence(I, W, rng, max_bits);
		oracle O(I, W);
		bool truth = O.sentence(s.F, s.phi);
		// half of the time the negation, all F phi', so that the outer
		// block is universal as often as existential
		if (rng() % 2) {
			s.phi = I.all(s.F, I.neg(s.phi));
			s.F.clear();
			truth = !truth;
		}
		const auto got = so::cegar_decide(I, s.F, s.phi, ample);
		++t.sentences;
		t.truths += truth;
		++t.blocks[s.F.empty() ? blocks_of(I, s.phi, 0, false)
			: blocks_of(I, s.phi, 0, true)];
		if (!got) {
			++t.undecided;
			MESSAGE("undecided, W = " << W << ": " << I.str(I.ex(s.F, s.phi)));
		} else if (*got != truth) {
			++t.disagreements;
			MESSAGE("disagreement, W = " << W << ", truth " << truth << ": "
				<< I.str(I.ex(s.F, s.phi)));
		}
	}
	return t;
}

} // namespace

TEST_SUITE("second order: cegar_decide") {

TEST_CASE("agrees with brute force over B = 2^W, W <= 2") {
	const uint64_t rounds = env_or("SO_CEGAR_ROUNDS", 3000);
	const uint64_t seed = env_or("SO_CEGAR_SEED", 1);
	const tally t = random_run(rounds, seed, { 1, 2 }, 18);
	std::string bl;
	for (auto [b, c] : t.blocks) bl += " " + std::to_string(b) + ":" + std::to_string(c);
	MESSAGE("W <= 2: " << t.sentences << " sentences (" << t.truths << " true), "
		<< t.disagreements << " disagreements, " << t.undecided << " undecided;"
		<< " by number of quantifier blocks:" << bl);
	CHECK(t.disagreements == 0);
	CHECK(t.undecided == 0);
}

TEST_CASE("agrees with brute force over B = 2^3") {
	const uint64_t rounds = env_or("SO_CEGAR_ROUNDS", 3000) / 10;
	const uint64_t seed = env_or("SO_CEGAR_SEED", 1) + 7919;
	const tally t = random_run(rounds, seed, { 3 }, 15);
	MESSAGE("W = 3: " << t.sentences << " sentences (" << t.truths << " true), "
		<< t.disagreements << " disagreements, " << t.undecided << " undecided");
	CHECK(t.disagreements == 0);
	CHECK(t.undecided == 0);
}

TEST_CASE("sentences at points, over two atoms and over an algebra without any") {
	const std::vector<std::pair<unsigned, bool>> algebras{ { 2, false }, { 1, true }, { 2, true } };
	for (const auto& [W, no_atoms] : algebras) {
		const std::string over = "W = " + std::to_string(W) + (no_atoms ? ", no atoms: " : ": ");
		size_t compared = 0, truths = 0;
		for (uint32_t i = 0; i < 400; ++i) {
			so::test::mask_constants C(W, false, no_atoms);
			so::ir I(C);
			so::test::generator r(I, C.full, 1249 + i * 7919u);
			const so::vid f = r.function(1), h = r.function(1), x = r.element();
			so::fid phi = r.formula({ x }, { f, h }, 2, 2);
			for (so::vid v : { x, f, h })
				phi = r.chance(50) ? I.ex({ v }, phi) : I.all({ v }, phi);
			uint64_t left = ample;
			const auto got = so::pointwise(I, [&](so::fid p) {
				return so::cegar_decide(I, {}, p, left, { .width = 1 }); }).eliminate(phi);
			so::test::oracle O(I, W, 500000, no_atoms);
			const bool truth = O.eval(phi);
			if (!got || O.gave_up) continue;
			++compared;
			truths += truth;
			CHECK_MESSAGE(*got == (truth ? I.T() : I.F()), over, I.str(phi));
		}
		MESSAGE("at points, " << over << compared << " sentences (" << truths << " true)");
		CHECK(compared > 200);
		CHECK(truths * 10 > compared);
		CHECK(truths * 10 < compared * 9);
	}
}

TEST_CASE("a small budget gives nullopt, never a wrong answer") {
	std::mt19937_64 rng(env_or("SO_CEGAR_SEED", 1) + 104729);
	uint64_t decided = 0, undecided = 0, wrong = 0;
	for (int r = 0; r < 400; ++r) {
		const unsigned W = 1 + rng() % 2;
		bits_constants C(W);
		so::ir I(C);
		const sentence s = random_sentence(I, W, rng, 14);
		oracle O(I, W);
		const bool truth = O.sentence(s.F, s.phi);
		const auto got = so::cegar_decide(I, s.F, s.phi, rng() % (uint64_t(1) << (rng() % 12)));
		if (!got) ++undecided;
		else { ++decided; wrong += *got != truth; }
	}
	MESSAGE("small budgets: " << decided << " decided, " << undecided << " undecided");
	CHECK(wrong == 0);
	CHECK(undecided > 0);
	bits_constants C(1);
	so::ir I(C);
	CHECK(so::cegar_decide(I, {}, I.T(), 0) == std::nullopt);
	CHECK(so::cegar_decide(I, {}, I.T(), 1) == true);
}

TEST_CASE("what the method does not read gives nullopt") {
	bits_constants C(2);
	so::ir I(C);
	const so::vid f = I.new_fn("f", 1), x = I.new_var("x");
	// an opaque leaf in an argument
	const so::tid L = I.leaf(I.new_leaf({ x }));
	const so::fid leafy = I.all({ x }, I.ne0(I.app(f, { L })));
	CHECK(so::cegar_decide(I, { f }, leafy, ample) == std::nullopt);
	// an opaque atom
	const so::fid opq = I.all({ x }, I.disj(I.eq0(I.app(f, { I.var(x) })),
		I.opaque(I.new_opaque({ x }), true)));
	CHECK(so::cegar_decide(I, { f }, opq, ample) == std::nullopt);
	// a function used as an element
	const so::fid elem = I.ne0(I.var(f));
	CHECK(so::cegar_decide(I, { f }, elem, ample) == std::nullopt);
	// a free variable
	const so::fid open = I.ne0(I.app(f, { I.var(x) }));
	CHECK(so::cegar_decide(I, { f }, open, ample) == std::nullopt);
	// an algebra without a bit reading
	unread_constants U(2);
	so::ir J(U);
	const so::vid g = J.new_fn("g", 1);
	CHECK(so::cegar_decide(J, { g }, J.ne0(J.app(g, { J.one() })), ample) == std::nullopt);
}

TEST_CASE("the bits of the constants and the work left are given") {
	// ex x (x = c && x & d = 0), c = 1 and d = b over one bit
	bits_constants C(3);
	so::ir I(C);
	const so::vid x = I.new_var("x");
	const so::fid phi = I.conj(I.eq(I.var(x), I.cst(5)),
		I.eq0(I.conj(I.var(x), I.cst(2))));
	for (const bool b : { false, true }) {
		const auto bit = [&](so::cid c, unsigned) { return c == 5 || b; };
		uint64_t left = ample;
		CHECK(so::cegar_decide(I, { x }, phi, left, { 1, bit }) == !b);
		CHECK(left < ample);
		left = 1;
		CHECK(so::cegar_decide(I, { x }, phi, left, { 1, bit }) == std::nullopt);
		CHECK(left == 0);
	}
}

TEST_CASE("sentences whose truth is known") {
	// ex f. f(1) != 0 && f(1)' != 0: false over 2, true over 2^m, m >= 2
	for (unsigned M = 1; M <= 4; ++M) {
		bits_constants C(M);
		so::ir I(C);
		const so::vid f = I.new_fn("f", 1);
		const so::tid f1 = I.app(f, { I.one() });
		CHECK(so::cegar_decide(I, { f }, I.conj(I.ne0(f1), I.ne0(I.neg(f1))), ample)
			== (M >= 2));
	}
	// ex f all x. f(1) != 0 && (x f(1) = 0 || x' f(1) = 0): true in every finite B
	for (unsigned M = 1; M <= 4; ++M) {
		bits_constants C(M);
		so::ir I(C);
		const so::vid f = I.new_fn("f", 1), x = I.new_var("x");
		const so::tid f1 = I.app(f, { I.one() });
		const so::fid phi = I.all({ x }, I.conj(I.ne0(f1),
			I.disj(I.eq0(I.conj(I.var(x), f1)), I.eq0(I.conj(I.neg(I.var(x)), f1)))));
		CHECK(so::cegar_decide(I, { f }, phi, ample) == true);
	}
	// ex f all x y z. f(x, y, z) = x + y + z over 2^16 (the minterm
	// coefficients of parity, read bit-parallel)
	{
		bits_constants C(16);
		so::ir I(C);
		const so::vid f = I.new_fn("f", 3);
		const so::vid x = I.new_var("x"), y = I.new_var("y"), z = I.new_var("z");
		const so::tid X = I.var(x), Y = I.var(y), Z = I.var(z);
		const so::fid phi = I.all({ x, y, z },
			I.eq(I.app(f, { X, Y, Z }), I.xr(X, I.xr(Y, Z))));
		CHECK(so::cegar_decide(I, { f }, phi, ample) == true);
	}
	// ex f all x. f(x) x != 0: false (x = 0)
	{
		bits_constants C(8);
		so::ir I(C);
		const so::vid f = I.new_fn("f", 1), x = I.new_var("x");
		const so::fid phi = I.all({ x }, I.ne0(I.conj(I.app(f, { I.var(x) }), I.var(x))));
		CHECK(so::cegar_decide(I, { f }, phi, ample) == false);
	}
	// all g ex f all x. f(g(x)) = x: false (g constant); with the outer block empty
	// all g ex f all x. f(x) = g(x)': true
	{
		bits_constants C(3);
		so::ir I(C);
		const so::vid g = I.new_fn("g", 1), f = I.new_fn("f", 1), x = I.new_var("x");
		const so::tid X = I.var(x);
		const so::fid inv = I.all({ g }, I.ex({ f }, I.all({ x },
			I.eq(I.app(f, { I.app(g, { X }) }), X))));
		CHECK(so::cegar_decide(I, {}, inv, ample) == false);
		const so::fid cmp = I.all({ g }, I.ex({ f }, I.all({ x },
			I.eq(I.app(f, { X }), I.neg(I.app(g, { X }))))));
		CHECK(so::cegar_decide(I, {}, cmp, ample) == true);
	}
	// all x ex f all y. (f(y) + y) x = 0 over 2^8: true (f the identity),
	// also for an sbf[1] function h (0/1 minterm coefficients); h(1) = c
	// has a solution only for c = 0 or 1
	{
		bits_constants C(8);
		so::ir I(C);
		const so::vid x = I.new_var("x"), y = I.new_var("y");
		const so::vid f = I.new_fn("f", 1), h = I.new_fn("h", 1, true);
		const so::tid X = I.var(x), Y = I.var(y);
		const so::fid bf = I.all({ x }, I.ex({ f }, I.all({ y },
			I.eq0(I.conj(I.xr(I.app(f, { Y }), Y), X)))));
		CHECK(so::cegar_decide(I, {}, bf, ample) == true);
		const so::fid sbf = I.all({ x }, I.ex({ h }, I.all({ y },
			I.eq0(I.conj(I.xr(I.app(h, { Y }), Y), X)))));
		CHECK(so::cegar_decide(I, {}, sbf, ample) == true);
		const so::fid sbf2 = I.all({ y }, I.eq0(I.xr(I.app(h, { Y }), Y)));
		CHECK(so::cegar_decide(I, { h }, sbf2, ample) == true);
		const so::fid sbf3 = I.all({ y }, I.eq0(I.xr(I.app(h, { Y }), I.cst(0x5a))));
		CHECK(so::cegar_decide(I, { h }, sbf3, ample) == false);
		CHECK(so::cegar_decide(I, { h }, I.eq(I.app(h, { I.one() }), I.cst(0x5a)),
			ample) == false);
		CHECK(so::cegar_decide(I, { f }, I.eq(I.app(f, { I.one() }), I.cst(0x5a)),
			ample) == true);
	}
}

} // TEST_SUITE
