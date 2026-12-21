// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file test_second_order.cpp
 * @brief Elimination of quantifiers over Boolean functions
 * (src/second_order/so_eliminate.h) against enumeration over B = 2^W.
 *
 * Every case builds a formula, eliminates its function quantifiers and
 * compares the two at every value of the free variables, functions included.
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

using namespace second_order_test;

namespace {

enum class verdict { same, differs, skipped, kept };

/// Is phi without its function quantifiers equivalent to phi?
verdict check(ir& g, unsigned w, fid phi, const options& o, stats& total,
	std::string* why = nullptr)
{
	eliminator e(g, o);
	const fid r = e.eliminate_all(phi);
	total.constant += e.st.constant;
	total.colouring += e.st.colouring;
	total.naming += e.st.naming;
	total.tuple += e.st.tuple;
	total.pairs += e.st.pairs;
	total.fold += e.st.fold;
	total.opened += e.st.opened;
	total.flattened += e.st.flattened;
	total.coefficients += e.st.coefficients;
	total.decided += e.st.decided;
	total.failed += e.st.failed;
	if (e.st.failed) return verdict::kept;
	oracle a(g, w, 1000000), b(g, w, 1000000);
	const std::vector<vid> free(g.fv(phi).begin(), g.fv(phi).end());
	a.env.resize(g.vars.size());
	b.env.resize(g.vars.size());
	for (vid v : g.fv(r)) if (!g.fv(phi).contains(v)) {
		if (why) *why = "a new free variable " + g.vars[v].name + " in "
			+ g.str(r) + ", from " + g.str(phi);
		return verdict::differs;
	}
	bool differs = false;
	std::function<void(size_t)> walk = [&](size_t i) {
		if (differs || a.gave_up || b.gave_up) return;
		if (i == free.size()) {
			b.env = a.env;
			const bool x = a.eval(phi), y = b.eval(r);
			if (!a.gave_up && !b.gave_up && x != y) {
				differs = true;
				if (why) *why = g.str(phi) + " is " + (x ? "T" : "F")
					+ ", without its functions it is not: " + g.str(r);
			}
			return;
		}
		a.any_value(free[i], [&] { walk(i + 1); return differs; });
	};
	walk(0);
	if (differs) return verdict::differs;
	return a.gave_up || b.gave_up ? verdict::skipped : verdict::same;
}

struct tally {
	size_t same = 0, skipped = 0, kept = 0;
	stats st;
};

/// How many times the cases of each suite are run, with new formulas each
/// time: TAU_SECOND_ORDER_ROUNDS, 1 when it is not set.
size_t rounds() {
	const char* s = std::getenv("TAU_SECOND_ORDER_ROUNDS");
	const long n = s ? std::strtol(s, nullptr, 10) : 1;
	return n < 1 ? 1 : static_cast<size_t>(n);
}

/// n formulas made by @p make, each in a store of its own.
template <typename Make>
tally run(size_t n, uint32_t seed, const options& o, Make&& make, bool coy = false) {
	tally t;
	n *= rounds();
	for (size_t i = 0; i < n; ++i) {
		const unsigned w = i % 3 == 0 ? 2 : 1;
		mask_constants c(w, coy);
		ir g(c);
		generator r(g, c.full, seed + static_cast<uint32_t>(i) * 7919u);
		const fid phi = make(g, r, w);
		std::string why;
		const verdict v = check(g, w, phi, o, t.st, &why);
		if (v == verdict::differs) {
			INFO("case ", i, " W=", w, ": ", why);
			CHECK(v != verdict::differs);
			return t;
		}
		(v == verdict::same ? t.same : v == verdict::kept ? t.kept : t.skipped)++;
	}
	return t;
}

void report(const char* name, const tally& t) {
	std::cout << name << ": same " << t.same << ", skipped " << t.skipped
		<< ", kept " << t.kept << " | constant " << t.st.constant
		<< " colouring " << t.st.colouring << " naming " << t.st.naming
		<< " tuple " << t.st.tuple << " pairs " << t.st.pairs
		<< " fold " << t.st.fold << " opened " << t.st.opened
		<< " flattened " << t.st.flattened << " coefficients "
		<< t.st.coefficients << "\n";
}

options only(bool constant, bool naming, bool tuple, bool pairs, bool fold, bool open) {
	options o;
	o.constant = constant;
	o.colouring = false;
	o.naming = naming;
	o.tuple = tuple;
	o.pairs = pairs;
	o.fold = fold;
	o.open = open;
	return o;
}

/// A prefix of one or two functions over a random matrix, with a free
/// element and sometimes a free function.
fid any_formula(ir& g, generator& r, unsigned w, bool bits = false) {
	std::vector<vid> xs{ r.element() }, fs;
	const bool two = r.chance(40);
	const unsigned k = two || w == 2 ? 1 : static_cast<unsigned>(r.roll(1, 2));
	const vid f = r.function(k, bits);
	fs.push_back(f);
	if (two) fs.push_back(r.function(1, bits && r.chance(50)));
	const bool free_fn = !two && r.chance(25);
	if (free_fn) fs.push_back(r.function(1));
	fid b = r.formula(xs, fs, 2, w == 2 ? 2 : 3);
	if (two) {
		// ex f all g, or one block
		if (r.chance(50)) b = r.chance(50) ? g.all({ fs[1] }, b) : g.ex({ fs[1] }, b);
		else return r.chance(70) ? g.ex({ f, fs[1] }, b) : g.all({ f, fs[1] }, b);
	}
	return r.chance(70) ? g.ex({ f }, b) : g.all({ f }, b);
}

/// ex f (&& all V E = 0 && data): the shapes of the tuple and pairs rules.
fid equations(ir& g, generator& r, unsigned w, bool whole) {
	const vid c = r.element();
	const unsigned k = w == 2 ? 1 : static_cast<unsigned>(r.roll(1, 2));
	std::vector<vid> fs{ r.function(k) };
	if (whole && r.chance(35)) fs.push_back(r.function(k));
	std::vector<fid> m;
	for (int i = r.roll(1, 2); i > 0; --i) {
		std::vector<vid> V;
		for (unsigned j = 0; j < k; ++j) V.push_back(r.element());
		if (!whole && r.chance(30)) V.push_back(r.element());
		std::vector<vid> in = V;
		in.push_back(c);
		tid E = g.zero();
		for (vid f : fs) {
			std::vector<tid> args;
			for (unsigned j = 0; j < k; ++j)
				args.push_back(whole ? g.var(V[j]) : r.term(in, {}, 1));
			const tid a = g.app(f, args);
			// l f' | u f
			E = g.disj(E, g.disj(g.conj(r.term(in, {}, 1), g.neg(a)),
				g.conj(r.term(in, {}, 1), a)));
		}
		m.push_back(g.all(V, g.eq0(E)));
	}
	for (int i = r.roll(0, 2); i > 0; --i)
		m.push_back(r.formula({ c }, fs, 1, 0));
	return g.ex(fs, g.conj(m));
}

} // namespace

TEST_SUITE("second order") {

	TEST_CASE("all rules, random formulas") {
		const tally t = run(1200, 1, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); });
		report("all rules", t);
		CHECK(t.same > 600);
		CHECK(t.kept == 0);
	}
	TEST_CASE("naming with one equation instead of a substitution") {
		options o;
		o.pairwise = true;
		const tally t = run(500, 2, o, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); });
		report("pairwise", t);
		CHECK(t.st.naming > 30);
	}
	TEST_CASE("coefficients alone") {
		const tally t = run(500, 3, only(false, false, false, false, false, false),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		report("coefficients", t);
		CHECK(t.st.coefficients > 200);
	}
	TEST_CASE("the constant rule") {
		const tally t = run(500, 4, only(true, false, false, false, false, false),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		report("constant", t);
		CHECK(t.st.constant > 50);
	}
	TEST_CASE("naming and opening") {
		const tally t = run(500, 5, only(false, true, false, false, false, true),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		report("naming, opening", t);
		CHECK(t.st.naming > 50);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("fold") {
		const tally t = run(500, 6, only(false, true, false, false, true, false),
			[](ir& g, generator& r, unsigned w) { return equations(g, r, w, true); });
		report("fold", t);
		CHECK(t.st.fold > 50);
	}
	TEST_CASE("functions of the bound tuple") {
		for (bool pairwise : { false, true }) {
			options o = only(false, true, true, false, false, false);
			o.pairwise = pairwise;
			const tally t = run(500, 7, o, [](ir& g, generator& r, unsigned w) {
				return equations(g, r, w, true); });
			report("tuple", t);
			CHECK(t.st.tuple > 100);
		}
	}
	TEST_CASE("one application per equation") {
		for (bool pairwise : { false, true }) {
			options o = only(false, true, false, true, false, false);
			o.pairwise = pairwise;
			const tally t = run(500, 8, o, [](ir& g, generator& r, unsigned w) {
				return equations(g, r, w, false); });
			report("pairs", t);
			CHECK(t.st.pairs > 100);
		}
	}
	TEST_CASE("choice of one datum per disjunction") {
		options o;
		const tally t = run(500, 9, o, [](ir& g, generator& r, unsigned w) {
			std::vector<vid> fs{ r.function(1), r.function(1) };
			if (w == 1 && r.chance(30)) fs.push_back(r.function(1));
			std::vector<fid> cls;
			for (int i = r.roll(3, 6); i > 0; --i) {
				std::vector<fid> ds;
				for (vid f : fs) if (r.chance(85))
					ds.push_back(g.eq0(g.xr(g.app(f, { r.constant() }), r.constant())));
				if (!ds.empty()) cls.push_back(g.disj(ds));
			}
			return g.ex(fs, g.conj(cls));
		});
		report("colouring", t);
		CHECK(t.st.colouring > 100);
	}
	TEST_CASE("functions with coefficients 0 and 1") {
		const tally t = run(500, 10, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w, true); });
		report("bits", t);
		CHECK(t.kept == 0);
	}
	TEST_CASE("constants that are not judged") {
		const tally t = run(500, 11, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); }, true);
		report("unjudged", t);
		CHECK(t.kept == 0);
	}
	TEST_CASE("a function inside an argument of itself") {
		options o = only(false, true, true, true, true, true);
		const tally t = run(400, 12, o, [](ir& g, generator& r, unsigned) {
			const vid c = r.element(), x = r.element(), f = r.function(1);
			const tid in = r.chance(50) ? g.var(c) : g.var(x);
			const tid ff = g.app(f, { g.app(f, { in }) });
			const tid t = g.xr(ff, r.term({ c, x }, { f }, 1));
			const fid a = r.chance(60) ? g.eq0(t) : g.ne0(t);
			return g.ex({ f }, r.chance(50) ? g.all({ x }, a) : g.ex({ x }, a));
		});
		report("nested", t);
		CHECK(t.st.flattened > 20);
	}
	TEST_CASE("the order of functions: all f ex g all x, y f(x,y) <= g(x,y)") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 2), h = g.new_fn("g", 2);
		const vid x = g.new_var("x"), y = g.new_var("y");
		const tid fx = g.app(f, { g.var(x), g.var(y) });
		const tid hx = g.app(h, { g.var(x), g.var(y) });
		const fid le = g.eq0(g.conj(fx, g.neg(hx)));
		eliminator e(g);
		CHECK(e.eliminate_all(g.all({ f }, g.ex({ h }, g.all({ x, y }, le)))) == g.T());
	}
	TEST_CASE("a function hidden in a leaf keeps its quantifier") {
		mask_constants c(1);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		const uint32_t l = g.new_leaf({ f });
		const fid phi = g.ex({ f }, g.eq0(g.leaf(l)));
		eliminator e(g);
		CHECK(e.eliminate_all(phi) == phi);
		CHECK(e.st.failed == 1);
	}
}
