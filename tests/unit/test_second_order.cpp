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
verdict check(ir& g, unsigned w, fid phi, const elimination_options& o, elimination_stats& total,
	std::string* why = nullptr, size_t* truths = nullptr)
{
	eliminator e(g, o);
	const fid r = e.eliminate_all(phi);
	total.constant += e.st.constant;
	total.dropped += e.st.dropped;
	total.colouring += e.st.colouring;
	total.naming += e.st.naming;
	total.tuple += e.st.tuple;
	total.pairs += e.st.pairs;
	total.pinned += e.st.pinned;
	total.inequations += e.st.inequations;
	total.prefix += e.st.prefix;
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
			if (truths && x && !a.gave_up) ++*truths;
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
	size_t truths = 0; // values of the free variables that make a case true
	elimination_stats st;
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
tally run(size_t n, uint32_t seed, elimination_options o, Make&& make,
	bool coy = false, unsigned width = 0)
{
	tally t;
	n *= rounds();
	for (size_t i = 0; i < n; ++i) {
		const unsigned w = width ? width : i % 3 == 0 ? 2 : 1;
		mask_constants c(w, coy);
		ir g(c);
		generator r(g, c.full, seed + static_cast<uint32_t>(i) * 7919u);
		if (o.any_plan) o.any_plan = seed + static_cast<uint32_t>(i);
		const fid phi = make(g, r, w);
		std::string why;
		const verdict v = check(g, w, phi, o, t.st, &why, &t.truths);
		if (v == verdict::differs) {
			INFO("case ", i, " W=", w, ": ", why);
			CHECK(v != verdict::differs);
			return t;
		}
		(v == verdict::same ? t.same : v == verdict::kept ? t.kept : t.skipped)++;
	}
	return t;
}

void print_tally(const char* name, const tally& t) {
	std::cout << name << ": same " << t.same << ", skipped " << t.skipped
		<< ", kept " << t.kept << ", true " << t.truths << " | constant " << t.st.constant
		<< " dropped " << t.st.dropped
		<< " colouring " << t.st.colouring << " naming " << t.st.naming
		<< " tuple " << t.st.tuple << " pairs " << t.st.pairs
		<< " pinned " << t.st.pinned << " inequations " << t.st.inequations
		<< " prefix " << t.st.prefix << " fold " << t.st.fold << " opened " << t.st.opened
		<< " flattened " << t.st.flattened << " coefficients "
		<< t.st.coefficients << "\n";
}

elimination_options only(bool constant, bool naming, bool tuple, bool pairs, bool fold, bool open) {
	elimination_options o;
	o.constant = constant;
	o.colouring = o.dropped = false;
	o.naming = naming;
	o.tuple = tuple;
	o.pairs = pairs;
	o.pinned = o.inequations = o.prefix = false;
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

/// One atom under a prefix of up to four variables, one or two functions
/// applied to them in any order, as one conjunct or as several with
/// variables of their own.
fid one_atom(ir& g, generator& r, unsigned w) {
	const vid c = r.element();
	const unsigned k = w == 2 ? 1 : static_cast<unsigned>(r.roll(1, 2));
	std::vector<vid> fs{ r.function(k) };
	if (w == 1 && r.chance(40)) fs.push_back(r.function(1));
	const bool eq = r.chance(65);
	std::vector<fid> parts;
	for (int m = r.chance(35) ? 2 : 1; m > 0; --m) {
		std::vector<vid> in{ c };
		std::vector<std::pair<bool, vid>> prefix;
		for (int i = r.roll(1, w == 2 ? 2 : m == 1 ? 4 : 2); i > 0; --i) {
			prefix.push_back({ r.chance(65), r.element() });
			in.push_back(prefix.back().second);
		}
		const tid t = r.term(in, fs, 2);
		fid f = eq ? g.eq0(t) : g.ne0(t);
		for (size_t i = prefix.size(); i-- > 0; )
			f = prefix[i].first ? g.all({ prefix[i].second }, f)
				: g.ex({ prefix[i].second }, f);
		parts.push_back(f);
	}
	return g.ex(fs, eq ? g.conj(parts) : g.disj(parts));
}

/// One atom whose matrix is a random truth table over up to four bound
/// variables and up to three applications to bound variables, 0 and 1. Over
/// one atom of the algebra this is every such block.
fid table_atom(ir& g, generator& r, unsigned) {
	const unsigned k = r.chance(75) ? 2 : 1;
	std::vector<vid> fs{ r.function(k) };
	if (r.chance(35)) fs.push_back(r.function(static_cast<unsigned>(r.roll(1, 2))));
	const int m = r.roll(2, 4);
	std::vector<vid> xs;
	for (int i = 0; i < m; ++i) xs.push_back(r.element());
	std::vector<tid> points;
	for (vid x : xs) points.push_back(g.var(x));
	for (int i = r.roll(1, m == 4 ? 2 : 3); i > 0; --i) {
		const vid f = r.pick(fs);
		std::vector<tid> args;
		for (unsigned j = 0; j < g.vars[f].arity; ++j)
			args.push_back(r.chance(78) ? g.var(r.pick(xs))
				: r.chance(50) ? g.one() : g.zero());
		points.push_back(g.app(f, args));
	}
	const bool eq = r.chance(70);
	const int ones = r.roll(8, 40);
	tid t = g.zero();
	for (uint64_t a = 0; a < (uint64_t(1) << points.size()); ++a)
		if (r.chance(ones)) t = g.disj(t, g.minterm(points, a));
	fid f = eq ? g.eq0(t) : g.ne0(t);
	for (size_t i = xs.size(); i-- > 0; )
		f = r.chance(eq ? 70 : 45) ? g.all({ xs[i] }, f) : g.ex({ xs[i] }, f);
	return g.ex(fs, f);
}

/// Equations at the bound tuple and @p n inequations at bound tuples of their
/// own; @p closed leaves out free variables and constants other than 0, 1.
fid with_inequations(ir& g, generator& r, unsigned w, int n, bool closed) {
	const vid c = r.element();
	const unsigned k = w > 1 ? 1 : static_cast<unsigned>(r.roll(1, 2));
	std::vector<vid> fs{ r.function(k) };
	if (r.chance(30)) fs.push_back(r.function(k));
	auto at_tuple = [&](bool eq) {
		std::vector<vid> V;
		for (unsigned j = 0; j < k; ++j) V.push_back(r.element());
		std::vector<vid> in = V;
		if (!closed) in.push_back(c);
		auto coefficient = [&] {
			if (closed && r.chance(20)) return r.chance(50) ? g.one() : g.zero();
			tid t = g.var(r.pick(in));
			if (r.chance(40)) t = g.conj(t, g.lit(g.var(r.pick(in)), r.chance(50)));
			return r.chance(30) ? g.neg(t) : t;
		};
		tid E = g.zero();
		for (vid f : fs) {
			std::vector<vid> W = V;
			if (f != fs[0]) std::ranges::reverse(W);
			std::vector<tid> args;
			for (vid v : W) args.push_back(g.var(v));
			const tid a = g.app(f, args);
			E = r.chance(50) ? g.disj(E, g.disj(g.conj(coefficient(), g.neg(a)),
				g.conj(coefficient(), a))) : g.xr(E, g.conj(coefficient(), a));
		}
		fid x = eq ? g.eq0(E) : g.ne0(E);
		for (size_t i = V.size(); i-- > 0; )
			x = eq || r.chance(40) ? g.all({ V[i] }, x) : g.ex({ V[i] }, x);
		return x;
	};
	std::vector<fid> m;
	if (n == 1 || r.chance(75)) m.push_back(at_tuple(true));
	for (int i = 0; i < n; ++i) m.push_back(at_tuple(false));
	return g.ex(fs, g.conj(m));
}

} // namespace

TEST_SUITE("second order") {

	TEST_CASE("all rules, random formulas") {
		const tally t = run(1200, 1, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); });
		print_tally("all rules", t);
		CHECK(t.same > 600);
		CHECK(t.kept == 0);
	}
	TEST_CASE("naming with one equation instead of a substitution") {
		elimination_options o;
		o.substitute_max = 0;
		const tally t = run(500, 2, o, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); });
		print_tally("pairwise", t);
		CHECK(t.st.naming > 30);
	}
	TEST_CASE("coefficients alone") {
		const tally t = run(500, 3, only(false, false, false, false, false, false),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		print_tally("coefficients", t);
		CHECK(t.st.coefficients > 200);
	}
	TEST_CASE("the constant rule") {
		const tally t = run(500, 4, only(true, false, false, false, false, false),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		print_tally("constant", t);
		CHECK(t.st.constant > 50);
	}
	TEST_CASE("naming and opening") {
		const tally t = run(500, 5, only(false, true, false, false, false, true),
			[](ir& g, generator& r, unsigned w) { return any_formula(g, r, w); });
		print_tally("naming, opening", t);
		CHECK(t.st.naming > 50);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("fold") {
		const tally t = run(500, 6, only(false, true, false, false, true, false),
			[](ir& g, generator& r, unsigned w) { return equations(g, r, w, true); });
		print_tally("fold", t);
		CHECK(t.st.fold > 50);
	}
	TEST_CASE("functions of the bound tuple") {
		for (bool pairwise : { false, true }) {
			elimination_options o = only(false, true, true, false, false, false);
			o.substitute_max = pairwise ? 0 : 100;
			const tally t = run(500, 7, o, [](ir& g, generator& r, unsigned w) {
				return equations(g, r, w, true); });
			print_tally("tuple", t);
			CHECK(t.st.tuple > 100);
		}
	}
	TEST_CASE("one application per equation") {
		for (bool pairwise : { false, true }) {
			elimination_options o = only(false, true, false, true, false, false);
			o.substitute_max = pairwise ? 0 : 100;
			const tally t = run(500, 8, o, [](ir& g, generator& r, unsigned w) {
				return equations(g, r, w, false); });
			print_tally("pairs", t);
			CHECK(t.st.pairs > 100);
		}
	}
	TEST_CASE("one atom under a prefix") {
		elimination_options o = only(false, false, false, false, false, false);
		o.prefix = true;
		const tally t = run(1000, 13, o, one_atom);
		print_tally("prefix", t);
		CHECK(t.st.prefix > 500);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("one atom under a prefix, any plan of openings") {
		elimination_options o = only(false, false, false, false, false, false);
		o.prefix = true;
		o.any_plan = 0;
		const tally t = run(1000, 17, o, one_atom);
		print_tally("any plan", t);
		CHECK(t.st.prefix > 500);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("random tables under a prefix, any plan of openings") {
		for (bool any : { false, true }) {
			elimination_options o = only(false, false, false, false, false, false);
			o.prefix = true;
			if (any) o.any_plan = 0;
			const tally t = run(1500, 18, o, table_atom, false, 1);
			print_tally("tables", t);
			CHECK(t.st.prefix > 1000);
			CHECK(t.st.opened > 500);
			// neither answer is rare
			CHECK(t.truths * 10 > t.same);
			CHECK(t.truths * 10 < t.same * 9);
		}
	}
	TEST_CASE("a variable that only fills one place of f") {
		elimination_options o = only(false, false, false, false, false, false);
		o.dropped = true;
		const tally t = run(1000, 19, o, [](ir& g, generator& r, unsigned) {
			// the first argument of every application is v, or once in a
			// while v stands somewhere else too and has to stay
			const vid c = r.element(), v = r.element(), h = r.function(1);
			const vid f = r.function(2);
			const bool clean = r.chance(75);
			std::vector<vid> in{ c };
			std::function<fid(fid)> close = [](fid x) { return x; };
			if (r.chance(60)) {
				const vid w = r.element();
				in.push_back(w);
				const bool all = r.chance(50);
				close = [&g, w, all](fid x) { return all ? g.all({ w }, x)
					: g.ex({ w }, x); };
			}
			auto atom = [&] {
				const tid a = g.app(f, { g.var(v), r.term(in, {}, 1) });
				const tid b = r.chance(50) ? g.app(h, { r.leaf(in) })
					: g.app(f, { clean ? g.var(v) : r.leaf(in), r.leaf(in) });
				const tid t = r.chance(50) ? g.xr(a, b) : g.conj(a, g.disj(b,
					clean || r.chance(50) ? r.leaf(in) : g.var(v)));
				return r.chance(60) ? g.eq0(t) : g.ne0(t);
			};
			const fid body = r.chance(50) ? g.conj(atom(), atom())
				: g.disj(atom(), g.conj(atom(), atom()));
			return g.ex({ f, h }, g.all({ v }, close(body)));
		}, false, 1);
		print_tally("dropped", t);
		CHECK(t.st.dropped > 300);
		CHECK(t.st.dropped < t.same); // the control cases keep v
	}
	TEST_CASE("sentences with known answers") {
		// each one is a mistake some rule could make
		struct known { const char* what; bool one, two; std::function<fid(ir&)> make; };
		auto xs = [](ir& g, int n) {
			std::vector<vid> v;
			for (int i = 0; i < n; ++i) v.push_back(g.new_var("x" + std::to_string(i)));
			return v; };
		const std::vector<known> all{
		{ "ex f f(0) = 0 && f(1) != 0: the least function is not enough", true, true,
			[](ir& g) { const vid f = g.new_fn("f", 1); return g.ex({ f }, g.conj(
				g.eq0(g.app(f, { g.zero() })), g.ne0(g.app(f, { g.one() })))); } },
		{ "ex f f(0) = 1 && f(f(0)) = 1 && f(f(f(0))) = 0", false, false,
			[](ir& g) { const vid f = g.new_fn("f", 1);
				const tid a = g.app(f, { g.zero() }), b = g.app(f, { a }), c = g.app(f, { b });
				return g.ex({ f }, g.conj({ g.eq0(g.neg(a)), g.eq0(g.neg(b)), g.eq0(c) })); } },
		{ "all x all y ex f f(x) | f(y)' = 0: two values are not independent", false, false,
			[&](ir& g) { const vid f = g.new_fn("f", 1); const auto v = xs(g, 2);
				return g.all(v, g.ex({ f }, g.eq0(g.disj(g.app(f, { g.var(v[0]) }),
					g.neg(g.app(f, { g.var(v[1]) })))))); } },
		{ "all x all y ex f f(f(x)) = y", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 1); const auto v = xs(g, 2);
				return g.all(v, g.ex({ f }, g.eq(g.app(f, { g.app(f, { g.var(v[0]) }) }),
					g.var(v[1])))); } },
		{ "ex f all w ex x x = w && f(x) = w: x is chosen after w", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 1); const auto v = xs(g, 2);
				return g.ex({ f }, g.all({ v[0] }, g.ex({ v[1] }, g.conj(
					g.eq(g.var(v[1]), g.var(v[0])),
					g.eq(g.app(f, { g.var(v[1]) }), g.var(v[0])))))); } },
		{ "ex f all w ex x x = 0 && f(x) = w", false, false,
			[&](ir& g) { const vid f = g.new_fn("f", 1); const auto v = xs(g, 2);
				return g.ex({ f }, g.all({ v[0] }, g.ex({ v[1] }, g.conj(
					g.eq0(g.var(v[1])),
					g.eq(g.app(f, { g.var(v[1]) }), g.var(v[0])))))); } },
		{ "ex f all x f(x,0) = x", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 2); const auto v = xs(g, 1);
				return g.ex({ f }, g.all(v, g.eq(g.app(f, { g.var(v[0]), g.zero() }),
					g.var(v[0])))); } },
		{ "ex f all x all z f(x,0) = z", false, false,
			[&](ir& g) { const vid f = g.new_fn("f", 2); const auto v = xs(g, 2);
				return g.ex({ f }, g.all(v, g.eq(g.app(f, { g.var(v[0]), g.zero() }),
					g.var(v[1])))); } },
		{ "ex f all x all y f(x) = y", false, false,
			[&](ir& g) { const vid f = g.new_fn("f", 1); const auto v = xs(g, 2);
				return g.ex({ f }, g.all(v, g.eq(g.app(f, { g.var(v[0]) }), g.var(v[1])))); } },
		{ "ex f, h all x all y f(x) ^ h(y) = x & y: Skolem values of both are too much",
			false, false, [&](ir& g) { const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
				const auto v = xs(g, 2);
				return g.ex({ f, h }, g.all(v, g.eq(g.xr(g.app(f, { g.var(v[0]) }),
					g.app(h, { g.var(v[1]) })), g.conj(g.var(v[0]), g.var(v[1]))))); } },
		{ "ex f all x, y (f(x,y) = x -> x = y) && (f(x,y) = y -> x = y)", false, true,
			[&](ir& g) { const vid f = g.new_fn("f", 2); const auto v = xs(g, 2);
				const tid x = g.var(v[0]), y = g.var(v[1]), t = g.app(f, { x, y });
				return g.ex({ f }, g.all(v, g.conj(
					g.disj(g.ne0(g.xr(t, x)), g.eq(x, y)),
					g.disj(g.ne0(g.xr(t, y)), g.eq(x, y))))); } },
		{ "three data, two functions: each atom alone could be shared out", true, false,
			[](ir& g) { const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
				std::vector<fid> m;
				for (cid y : { 0u, 1u, 2u }) {
					const tid b = g.cst(y & g.C.one());
					m.push_back(g.disj(g.eq(g.app(f, { g.zero() }), b),
						g.eq(g.app(h, { g.zero() }), b)));
				}
				return g.ex({ f, h }, g.conj(m)); } } };
		for (const known& k : all) for (unsigned w : { 1u, 2u }) {
			INFO(k.what, ", W=", w);
			mask_constants c(w);
			ir g(c);
			const fid phi = k.make(g);
			eliminator e(g);
			const fid r = e.eliminate_all(phi);
			oracle x(g, w);
			x.env.resize(g.vars.size());
			CHECK(x.eval(phi) == (w == 1 ? k.one : k.two));
			CHECK(x.eval(r) == (w == 1 ? k.one : k.two));
			CHECK_FALSE(x.gave_up);
		}
	}
	TEST_CASE("values are named after all openings") {
		// ex f all v all a. v' a f(a,v) | v a' f(v,a)' = 0 asks f(1,0) to be 0
		// and to be 1. A plan can keep f(v,a) and open f(a,v); naming f(v,a)
		// before that loses that its value at v = 1, a = 0 is f(1,0).
		for (unsigned w : { 1u, 2u }) for (uint32_t plan = 0; plan < 64; ++plan) {
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", 2);
			const vid v = g.new_var("v"), a = g.new_var("a");
			const tid tv = g.var(v), ta = g.var(a);
			const fid phi = g.ex({ f }, g.all({ v }, g.all({ a }, g.eq0(g.disj(
				g.conj(g.conj(g.neg(tv), ta), g.app(f, { ta, tv })),
				g.conj(g.conj(tv, g.neg(ta)), g.neg(g.app(f, { tv, ta }))))))));
			elimination_options o = only(false, false, false, false, false, false);
			o.prefix = true;
			if (plan) o.any_plan = plan;
			eliminator e(g, o);
			const fid r = e.eliminate_all(phi);
			CHECK(e.st.prefix == 1);
			CHECK(e.st.opened > 0);
			oracle x(g, w);
			x.env.resize(g.vars.size());
			CHECK_FALSE(x.eval(phi));
			CHECK_FALSE(x.eval(r));
		}
	}
	TEST_CASE("a pinned function is written out") {
		elimination_options o = only(false, false, false, false, false, false);
		o.pinned = true;
		const tally t = run(500, 14, o, [](ir& g, generator& r, unsigned w) {
			const unsigned k = w == 2 ? 1 : static_cast<unsigned>(r.roll(1, 2));
			const vid c = r.element(), f = r.function(k), h = r.function(1);
			std::vector<vid> V;
			std::vector<tid> args;
			for (unsigned j = 0; j < k; ++j) {
				V.push_back(r.element());
				args.push_back(g.var(V.back()));
			}
			std::vector<vid> in = V;
			in.push_back(c);
			const fid pin = g.all(V, g.eq0(g.disj(
				g.xr(g.app(f, args), r.term(in, { h }, 1)),
				r.chance(40) ? r.term(in, {}, 1) : g.zero())));
			return g.ex({ f, h }, g.conj(pin,
				r.formula({ c }, { f, h }, 1, w == 2 ? 1 : 2)));
		});
		print_tally("pinned", t);
		CHECK(t.st.pinned > 200);
	}
	TEST_CASE("equations beside one inequation") {
		elimination_options o = only(false, false, false, false, false, false);
		o.inequations = true;
		const tally t = run(1000, 15, o, [](ir& g, generator& r, unsigned w) {
			return with_inequations(g, r, w, 1, false); });
		print_tally("one inequation", t);
		CHECK(t.st.inequations > 300);
	}
	TEST_CASE("several inequations over an atomless algebra") {
		// a closed sentence whose constants are 0 and 1 asks an atomless
		// algebra what it asks one with an atom for each inequation
		elimination_options o = only(false, false, false, false, false, false);
		o.inequations = o.prefix = true;
		elimination_stats st;
		size_t same = 0;
		for (size_t i = 0; i < 400 * rounds(); ++i) {
			mask_constants c(2, false, true);
			ir g(c);
			generator r(g, c.full, 16 + static_cast<uint32_t>(i) * 7919u);
			const fid phi = with_inequations(g, r, 2, 2, true);
			std::string why;
			const verdict v = check(g, 2, phi, o, st, &why);
			INFO("case ", i, ": ", why);
			REQUIRE(v != verdict::differs);
			same += v == verdict::same;
		}
		std::cout << "atomless: same " << same << " inequations "
			<< st.inequations << " prefix " << st.prefix << "\n";
		CHECK(st.inequations > 200);
	}
	TEST_CASE("two inequations over a finite algebra are not split") {
		mask_constants c(1);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		const tid f1 = g.app(f, { g.one() });
		eliminator e(g);
		const fid r = e.eliminate_all(g.ex({ f },
			g.conj(g.ne0(f1), g.ne0(g.neg(f1)))));
		oracle o(g, 1);
		o.env.resize(g.vars.size());
		CHECK_FALSE(o.eval(r));
	}
	TEST_CASE("choice of one datum per disjunction") {
		elimination_options o;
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
		print_tally("colouring", t);
		CHECK(t.st.colouring > 100);
	}
	TEST_CASE("functions with coefficients 0 and 1") {
		const tally t = run(500, 10, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w, true); });
		print_tally("bits", t);
		CHECK(t.kept == 0);
	}
	TEST_CASE("constants that are not judged") {
		const tally t = run(500, 11, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w); }, true);
		print_tally("unjudged", t);
		CHECK(t.kept == 0);
	}
	TEST_CASE("a function inside an argument of itself") {
		elimination_options o = only(false, true, true, true, true, true);
		const tally t = run(400, 12, o, [](ir& g, generator& r, unsigned) {
			const vid c = r.element(), x = r.element(), f = r.function(1);
			const tid in = r.chance(50) ? g.var(c) : g.var(x);
			const tid ff = g.app(f, { g.app(f, { in }) });
			const tid t = g.xr(ff, r.term({ c, x }, { f }, 1));
			const fid a = r.chance(60) ? g.eq0(t) : g.ne0(t);
			return g.ex({ f }, r.chance(50) ? g.all({ x }, a) : g.ex({ x }, a));
		});
		print_tally("nested", t);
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
