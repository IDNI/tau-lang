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

#include <bitset>
#include <initializer_list>
#include <ranges>
#include <utility>

#include "second_order/so_eliminate.h"
#include "second_order/so_letters.h"
#include "second_order/so_pointwise.h"
#include "second_order_oracle.h"
#include "any_assignment.h"

namespace idni::tau_lang::second_order::test {

namespace {

using stats = elimination_stats;
struct counter { const char* name; size_t stats::*field; };
constexpr counter counters[] = {
	{ "own", &stats::own }, { "constant", &stats::constant },
	{ "dropped", &stats::dropped }, { "colouring", &stats::colouring },
	{ "naming", &stats::naming }, { "tuple", &stats::tuple },
	{ "pairs", &stats::pairs }, { "pinned", &stats::pinned },
	{ "closure", &stats::closure }, { "turned", &stats::turned },
	{ "offsets", &stats::offsets }, { "orbits", &stats::orbits },
	{ "inequations", &stats::inequations },
	{ "prefix", &stats::prefix }, { "horn", &stats::horn },
	{ "horn_clauses", &stats::horn_clauses }, { "inner", &stats::inner },
	{ "fold", &stats::fold }, { "opened", &stats::opened },
	{ "flattened", &stats::flattened }, { "coefficients", &stats::coefficients },
	{ "decided", &stats::decided }, { "failed", &stats::failed }
};

// Before evaluating a formula directly, allow for every variable in its store.
oracle with_env(oracle o) {
	o.env.resize(o.g.vars.size());
	return o;
}

enum class verdict { same, differs, skipped, kept };

/// Is phi without its function quantifiers equivalent to phi?
verdict check(ir& g, unsigned w, fid phi, const elimination_options& o, elimination_stats& total,
	size_t* truths = nullptr, size_t* falses = nullptr)
{
	eliminator e(g, o);
	const fid r = e.eliminate_all(phi);
	for (const auto& c : counters) total.*c.field += e.st.*c.field;
	if (e.st.failed) return verdict::kept;
	oracle a(g, w, 1000000), b(g, w, 1000000);
	for (uint32_t l = 0; l < g.leaf_fv.size(); ++l) a.leaf_values.push_back(l);
	b.leaf_values = a.leaf_values;
	for (vid v : g.fv(r)) if (!g.fv(phi).contains(v)) {
		FAIL_CHECK("a new free variable ", g.vars[v].name, " in ", g.str(r), ", from ", g.str(phi));
		return verdict::differs;
	}
	const bool stopped = any_assignment(a, phi, [&] {
		b.env = a.env;
		const bool x = a.eval(phi), y = b.eval(r);
		if (size_t* n = x ? truths : falses; n && !a.gave_up) ++*n;
		if (a.gave_up || b.gave_up) return true;
		if (x != y) CHECK_MESSAGE(y == x, g.str(phi), " became ", g.str(r));
		return x != y;
	});
	if (a.gave_up || b.gave_up) return verdict::skipped;
	return stopped ? verdict::differs : verdict::same;
}

struct tally {
	size_t same = 0, skipped = 0, kept = 0;
	size_t truths = 0; // values of the free variables that make a case true
	size_t falses = 0;
	elimination_stats st;
};

/// How many times the cases of each suite are run, with new formulas each
/// time: TAU_SECOND_ORDER_ROUNDS, 1 when it is not set.
size_t rounds() {
	const char* s = std::getenv("TAU_SECOND_ORDER_ROUNDS");
	const long n = s ? std::strtol(s, nullptr, 10) : 1;
	return n < 1 ? 1 : static_cast<size_t>(n);
}

uint32_t case_seed(uint32_t seed, size_t i) {
	return seed + static_cast<uint32_t>(i) * 7919u;
}

/// n formulas made by @p make, each in a store of its own.
template <typename Make>
tally run(const char* name, size_t n, uint32_t seed, elimination_options o, Make&& make,
	bool coy = false, unsigned width = 0)
{
	tally t;
	n *= rounds();
	for (size_t i = 0; i < n; ++i) {
		const unsigned w = width ? width : i % 3 == 0 ? 2 : 1;
		mask_constants c(w, coy);
		ir g(c);
		generator r(g, c.full, case_seed(seed, i));
		if (o.any_plan) o.any_plan = seed + static_cast<uint32_t>(i);
		const fid phi = make(g, r, w);
		INFO(name, ", seed ", case_seed(seed, i), ", W=", w, ", Horn=", o.horn);
		const verdict v = check(g, w, phi, o, t.st, &t.truths, &t.falses);
		if (v == verdict::differs) break;
		(v == verdict::same ? t.same : v == verdict::kept ? t.kept : t.skipped)++;
	}
	std::cout << name << ": same " << t.same << ", skipped " << t.skipped
		<< ", kept " << t.kept << ", true " << t.truths << ", false " << t.falses;
	for (auto [label, field] : counters) std::cout << ' ' << label << ' ' << t.st.*field;
	std::cout << "\n";
	return t;
}

using opt = elimination_options;

// Coefficients remain available when all optional rules are off.
opt only(std::initializer_list<bool opt::*> enabled = {}) {
	opt o;
	o.own = o.constant = o.dropped = o.colouring = o.naming = o.tuple = o.pairs = false;
	o.pinned = o.closure = o.inequations = o.prefix = o.horn = o.horn_clauses = false;
	o.fold = o.open = o.inner = false;
	for (auto rule : enabled) o.*rule = true;
	return o;
}

/// A prefix of one or two functions over a random matrix, with a free
/// element and sometimes a free function.
const auto any_formula = [](ir& g, generator& r, unsigned w, bool bits = false, size_t elements = 1) {
	std::vector<vid> xs, fs;
	while (xs.size() < elements) xs.push_back(r.element());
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
};

/// ex f (&& all V E = 0 && data): the shapes of the tuple and pairs rules.
template <bool whole>
fid equations(ir& g, generator& r, unsigned w) {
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

/// Rules that note their name and say what follows.
struct noted_rules {
	struct options { bool third = true; };
	explicit noted_rules(ir& g) : g(g), op(g) {}
	ir& g;
	ops op;
	options o;
	std::string tried{};
	after last = after::done;

	after first(quantified& b) {
		tried += '1';
		return b.phi == g.F() ? after::refused : by_parts(*this, b);
	}
	after second(quantified& b) {
		tried += '2';
		return b.opens++ < 1 ? after::again : after::next;
	}
	after third(quantified&) { tried += '3'; return after::next; }
	after fourth(quantified& b) { tried += '4'; b.phi = g.T(); return last; }
	static std::span<const rule<noted_rules>> rules() {
		using E = noted_rules;
		static constexpr rule<E> all[] = {
			{ "first", &E::first },
			{ "second", &E::second },
			{ "third", &E::third, &options::third },
			{ "third", &E::third, {},
				[](E& e, const quantified&) { return !e.o.third; } },
			{ "fourth", &E::fourth }
		};
		return all;
	}
};

TEST_SUITE("second order") {

	TEST_CASE("the loop over a table of rules") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
		const fid one = g.ne0(g.app(f, { g.zero() })), other = g.ne0(g.app(h, { g.zero() }));
		auto run = [&](fid phi, std::string_view tried, std::optional<fid> r,
			bool third = true, after last = after::done)
		{
			INFO(g.str(phi), ", third rule ", third, ", expected order ", tried);
			noted_rules e(g);
			e.o.third = third;
			e.last = last;
			CHECK(by_rules(e, { { f, h }, phi }) == r);
			CHECK(e.tried == tried);
		};
		run(one, "121234", g.T());
		// switched off, and the row whose condition holds then
		run(one, "121234", g.T(), false);
		run(one, "121234", std::nullopt, true, after::refused);
		// no rule is left
		run(one, "121234", std::nullopt, true, after::next);
		run(g.F(), "1", std::nullopt);
		// each part by itself, and none after one that is refused
		run(g.disj(one, other), "1121234121234", g.T());
		run(g.conj(one, other), "1121234121234", g.T());
		run(g.conj(one, other), "1121234", std::nullopt, true, after::refused);
	}

	TEST_CASE("all rules, random formulas") {
		const auto t = run("all rules", 1200, 1, {}, any_formula);
		CHECK(t.same > 600);
		CHECK(t.kept == 0);
	}
	TEST_CASE("all rules but the Horn step, random formulas") {
		// over one atom that step alone settles everything
		elimination_options o;
		o.horn = false;
		const auto t = run("without horn", 1200, 1, o, any_formula);
		CHECK(t.same > 600);
		CHECK(t.kept == 0);
	}
	TEST_CASE("naming with one equation instead of a substitution") {
		elimination_options o;
		o.horn = false;
		o.substitute_max = 0;
		const auto t = run("pairwise", 500, 2, o, any_formula);
		CHECK(t.st.naming > 30);
	}
	TEST_CASE("coefficients alone") {
		const auto t = run("coefficients", 500, 3, only(), any_formula);
		CHECK(t.st.coefficients > 200);
	}
	TEST_CASE("the constant rule") {
		const auto t = run("constant", 500, 4, only({ &opt::constant }), any_formula);
		CHECK(t.st.constant > 50);
	}
	TEST_CASE("naming and opening") {
		const auto t = run("naming, opening", 500, 5, only({ &opt::naming, &opt::open }), any_formula);
		CHECK(t.st.naming > 50);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("fold") {
		const auto t = run("fold", 500, 6, only({ &opt::naming, &opt::fold }), equations<true>);
		CHECK(t.st.fold > 50);
	}
	TEST_CASE("functions of the bound tuple") {
		for (bool pairwise : { false, true }) {
			CAPTURE(pairwise);
			auto o = only({ &opt::naming, &opt::tuple });
			o.substitute_max = pairwise ? 0 : 100;
			const auto t = run("tuple", 500, 7, o, equations<true>);
			CHECK(t.st.tuple > 100);
		}
	}
	TEST_CASE("one application per equation") {
		for (bool pairwise : { false, true }) {
			CAPTURE(pairwise);
			auto o = only({ &opt::naming, &opt::pairs });
			o.substitute_max = pairwise ? 0 : 100;
			const auto t = run("pairs", 500, 8, o, equations<false>);
			CHECK(t.st.pairs > 100);
		}
	}
	TEST_CASE("one atom under a prefix") {
		auto o = only({ &opt::prefix });
		const auto t = run("prefix", 1000, 13, o, one_atom);
		CHECK(t.st.prefix > 500);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("one atom under a prefix, any plan of openings") {
		auto o = only({ &opt::prefix });
		o.any_plan = 0;
		const auto t = run("any plan", 1000, 17, o, one_atom);
		CHECK(t.st.prefix > 500);
		CHECK(t.st.opened > 50);
	}
	TEST_CASE("random tables under a prefix, any plan of openings") {
		for (bool any : { false, true }) {
			CAPTURE(any);
			auto o = only({ &opt::prefix });
			if (any) o.any_plan = 0;
			const auto t = run("tables", 1500, 18, o, table_atom, false, 1);
			CHECK(t.st.prefix > 1000);
			CHECK(t.st.opened > 500);
			// neither answer is rare
			CHECK(t.truths * 10 > t.same);
			CHECK(t.truths * 10 < t.same * 9);
		}
	}
	TEST_CASE("a variable that only fills one place of f") {
		auto o = only({ &opt::dropped });
		const auto t = run("dropped", 1000, 19, o, [](ir& g, generator& r, unsigned) {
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
		CHECK(t.st.dropped > 300);
		CHECK(t.st.dropped < t.same); // the control cases keep v
	}
	TEST_CASE("functions applied to variables of their own") {
		auto o = only({ &opt::own });
		const auto t = run("own variables", 600, 29, o, [](ir& g, generator& r, unsigned w) {
			const unsigned k = w == 2 ? 2 : 3;
			std::vector<vid> fs{ r.function(k) };
			if (w == 1 && r.chance(20)) fs.push_back(r.function(k));
			std::vector<tid> leaves{ g.var(r.element()) };
			std::vector<std::vector<vid>> tuples(r.chance(70) ? 2 : 1);
			for (auto& X : tuples) {
				std::vector<tid> at;
				for (unsigned j = 0; j < k; ++j) {
					X.push_back(r.element());
					at.push_back(g.var(X.back()));
				}
				for (vid f : fs) leaves.push_back(g.app(f, at));
			}
			if (r.chance(40)) {
				std::vector<tid> at;
				for (unsigned j = 0; j < k; ++j)
					at.push_back(r.chance(50) ? g.one() : g.zero());
				leaves.push_back(g.app(fs[0], at));
			}
			// the control: this variable stands in no application as well
			if (r.chance(10)) leaves.push_back(g.var(tuples[0][0]));
			auto leaf = [&] {
				const tid t = r.pick(leaves);
				return r.chance(40) ? g.neg(t) : t;
			};
			auto atom = [&] {
				tid t = leaf();
				for (int n = 0; n < 3; ++n) {
					const tid u = leaf();
					t = r.chance(30) ? g.xr(t, u) : r.chance(50) ? g.conj(t, u)
						: g.disj(t, u);
				}
				return r.chance(60) ? g.eq0(t) : g.ne0(t);
			};
			fid phi = atom();
			for (int n = 0; n < 2; ++n) phi = r.chance(50) ? g.conj(phi, atom())
				: g.disj(phi, atom());
			for (auto& X : tuples) phi = r.chance(50) ? g.all(X, phi) : g.ex(X, phi);
			return g.ex(fs, phi);
		});
		CHECK(t.st.own > 150);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
	}
	TEST_CASE("functions with more arguments beside variables of their own") {
		struct known { const char* what; bool truth, less; std::function<fid(ir&)> make; };
		// f applied to n variables of their own, and to what stands behind them
		auto tuple = [](ir& g, size_t n) {
			std::vector<vid> X;
			for (size_t i = 0; i < n; ++i) X.push_back(g.new_var("x"));
			return X; };
		auto at = [](ir& g, vid f, const std::vector<vid>& X, tid s, bool front = false) {
			std::vector<tid> to = each(X, [&](vid v) { return g.var(v); });
			to.insert(front ? to.begin() : to.end(), s);
			return g.app(f, to); };
		const std::vector<known> all{
		{ "all z, X ex Y f(X,z) ^ f(Y,z) = 1: f = x1", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5), z = g.new_var("z");
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f }, g.all({ z }, g.all(X, g.ex(Y, g.eq0(g.neg(
					g.xr(at(g, f, X, g.var(z)), at(g, f, Y, g.var(z))))))))); } },
		{ "all z, X ex Y f(X,z) & f(Y,z)' != 0: the meet is a value for each z", false, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5), z = g.new_var("z");
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f }, g.all({ z }, g.all(X, g.ex(Y, g.ne0(
					g.conj(at(g, f, X, g.var(z)), g.neg(at(g, f, Y, g.var(z))))))))); } },
		{ "all X ex Y f(X,f(Y,0)) ^ f(Y,f(X,0)) = 1: f = x1 & s'", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5);
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f }, g.all(X, g.ex(Y, g.eq0(g.neg(g.xr(
					at(g, f, X, at(g, f, Y, g.zero())),
					at(g, f, Y, at(g, f, X, g.zero())))))))); } },
		{ "all X, Y f(X,f(Y,0)) ^ f(Y,f(X,0)) = 1: X can be Y", false, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5);
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f }, g.all(X, g.all(Y, g.eq0(g.neg(g.xr(
					at(g, f, X, at(g, f, Y, g.zero())),
					at(g, f, Y, at(g, f, X, g.zero())))))))); } },
		{ "all z, X, Y f(X,z) ^ f(Y,z) = 1: X can be Y", false, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5), z = g.new_var("z");
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				std::vector<vid> one{ z };
				one.insert(one.end(), X.begin(), X.end());
				one.insert(one.end(), Y.begin(), Y.end());
				return g.ex({ f }, g.all(one, g.eq0(g.neg(g.xr(
					at(g, f, X, g.var(z)), at(g, f, Y, g.var(z))))))); } },
		{ "f(X,1) and h(1,X) at other places reach their complements together", true, true,
			[&](ir& g) { const vid f = g.new_fn("f", 5), h = g.new_fn("h", 5);
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f, h }, g.all(X, g.ex(Y, g.eq0(g.neg(g.conj(
					g.xr(at(g, f, X, g.one()), at(g, f, Y, g.one())),
					g.xr(at(g, h, X, g.one(), true), at(g, h, Y, g.one(), true)))))))); } },
		{ "all X ex Y f(X,x1) ^ f(Y,x1) = 1: x1 stands beside X too", true, false,
			[&](ir& g) { const vid f = g.new_fn("f", 4);
				const auto X = tuple(g, 3), Y = tuple(g, 3);
				return g.ex({ f }, g.all(X, g.ex(Y, g.eq0(g.neg(g.xr(
					at(g, f, X, g.var(X[0])), at(g, f, Y, g.var(X[0])))))))); } },
		{ "all X ex Y f(X,x1 & z) ^ f(Y,z) = 1: x1 stands inside a term beside X", true, false,
			[&](ir& g) { const vid f = g.new_fn("f", 5), z = g.new_var("z");
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.all({ z }, g.ex({ f }, g.all(X, g.ex(Y, g.eq0(g.neg(g.xr(
					at(g, f, X, g.conj(g.var(X[0]), g.var(z))),
					at(g, f, Y, g.var(z))))))))); } },
		{ "all X ex Y f(X,h(x1)) ^ f(Y,0) = 1: x1 stands in another function", true, false,
			[&](ir& g) { const vid f = g.new_fn("f", 5), h = g.new_fn("h", 1);
				const auto X = tuple(g, 4), Y = tuple(g, 4);
				return g.ex({ f, h }, g.all(X, g.ex(Y, g.eq0(g.neg(g.xr(
					at(g, f, X, g.app(h, { g.var(X[0]) })),
					at(g, f, Y, g.zero()))))))); } } };
		for (const known& k : all) for (unsigned w : { 1u, 2u }) {
			INFO(k.what, ", W=", w);
			mask_constants c(w);
			ir g(c);
			const fid phi = k.make(g);
			auto o = only({ &opt::own });
			eliminator alone(g, o);
			alone.eliminate_all(phi);
			CHECK((alone.st.own > 0) == k.less);
			if (!k.less) continue; // many arguments for the other rules
			const fid r = eliminator(g).eliminate_all(phi);
			auto x = with_env({ g, w });
			CHECK(x.eval(r) == k.truth);
			CHECK_FALSE(x.gave_up);
		}
	}
	TEST_CASE("the number of private places can reach a word and named rows still fit") {
		// 2^r bits for the joint values, one further bit for two named rows.
		// With r = 32 even the joint values alone need more than 33 places.
		struct example { unsigned r, k, keep; bool named; };
		const example cases[] = { { 5, 33, 32, false }, { 5, 34, 33, true },
			{ 6, 65, 64, false }, { 6, 66, 65, true }, { 32, 33, 33, false } };
		for (const auto& [r, k, keep, named] : cases) {
			INFO("side places ", r, ", private places ", k);
			mask_constants c(1);
			ir g(c);
			ops op(g);
			const vid f = g.new_fn("f", k + r);
			const tid z = g.var(g.new_var("z"));
			vids X;
			for (unsigned i = 0; i < k; ++i) X.push_back(g.new_var("x"));
			auto at = [&](std::vector<tid> args) {
				args.insert(args.end(), r, z);
				return g.app(f, std::move(args)); };
			const auto tuple = each(X, [&](vid v) { return g.var(v); });
			fid phi = g.all(X, g.eq0(at(tuple)));
			if (named) for (tid b : { g.zero(), g.one() })
				phi = g.conj(phi, g.eq0(at(std::vector<tid>(k, b))));
			const auto reduced = own_variables(g, op).run({ f }, phi);
			REQUIRE(reduced.has_value() == (keep < k));
			if (!reduced) continue;
			std::vector<tid> args(k, g.zero());
			std::set<tid> expected;
			if (named) for (tid b : { g.zero(), g.one() }) {
				args[0] = b; // codes 0 and 1, including zero high bits
				expected.insert(at(args));
			}
			for (unsigned j = 0; j < keep; ++j) args[j] = g.var(X[j]);
			expected.insert(at(args));
			const auto calls = op.apps_of(*reduced, { f });
			CHECK(std::set<tid>(calls.begin(), calls.end()) == expected);
		}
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
			auto x = with_env({ g, w });
			CHECK(x.eval(phi) == (w == 1 ? k.one : k.two));
			CHECK(x.eval(r) == (w == 1 ? k.one : k.two));
			CHECK_FALSE(x.gave_up);
		}
	}
	TEST_CASE("an sbf applied by its letters") {
		// B = A (x) 2^(2^L): the sentence over B, functions without letters
		// x1 .. xk by enumeration, against the one over A it is split into,
		// before and after its functions are eliminated
		size_t same = 0, truths = 0, skipped = 0;
		for (size_t i = 0; i < 900 * rounds(); ++i) {
			const unsigned L = i % 5 > 2 ? 2 : 1;
			const unsigned a = i % 5 == 2 ? 2 : 1; // atoms of A
			mask_constants c(a << L);
			c.letters = L;
			ir g(c);
			generator r(g, c.full, case_seed(20, i));
			for (unsigned l = 1; l <= L; ++l) r.often.push_back(c.letter(l));
			// with two letters mostly two functions, one of which keeps x2
			std::vector<vid> fs{ g.new_fn("f", L == 2 && r.chance(75) ? 2 : 1) };
			g.vars[fs[0]].letters = true;
			if (r.chance(L == 2 ? 85 : 35)) {
				fs.push_back(g.new_fn("h", 1, r.chance(L == 2 ? 20 : 50)));
				g.vars[fs[1]].letters = !g.vars[fs[1]].bool_coeffs && r.chance(60);
			}
			const vid x = r.element();
			fid phi = r.formula({ x }, fs, 1, c.w == 2 ? 2 : 1);
			// a value that is a constant, which may hold a letter
			if (r.chance(50)) {
				const vid f = r.pick(fs);
				std::vector<tid> at;
				for (unsigned j = 0; j < g.vars[f].arity; ++j)
					at.push_back(r.chance(50) ? g.zero() : g.one());
				phi = g.conj(phi, g.eq(g.app(f, at), r.constant()));
			}
			// the order of x and of the functions matters here
			std::vector<vid> order = fs;
			order.insert(order.begin() + r.roll(0, static_cast<int>(fs.size())), x);
			for (size_t j = order.size(); j-- > 0; )
				phi = r.chance(50) ? g.all({ order[j] }, phi) : g.ex({ order[j] }, phi);
			letter_spread s(g);
			s.may_keep = false;
			auto split = s.run(phi);
			REQUIRE(split);
			if (!s.split) continue; // no such function was left in it
			const unsigned w = c.w >> s.split;
			auto whole = with_env({ g, c.w, 3000000 }), part = with_env({ g, w, 3000000 });
			whole.with_letters = &c;
			const bool t = whole.eval(phi), p = part.eval(*split);
			eliminator e(g);
			const fid done = e.eliminate_all(*split);
			auto end = with_env({ g, w, 3000000 });
			const bool q = end.eval(done);
			if (whole.gave_up || (part.gave_up && end.gave_up)) { ++skipped; continue; }
			INFO("case ", i, " L=", L, " a=", a, ": ", g.str(phi), " into ", g.str(*split));
			if (!part.gave_up) REQUIRE(p == t);
			if (!end.gave_up) REQUIRE(q == t);
			++same;
			truths += t;
		}
		std::cout << "letters: same " << same << ", skipped " << skipped
			<< ", true " << truths << "\n";
		CHECK(same * 10 > 900 * rounds() * 5);
		CHECK(truths * 10 > same);
		CHECK(truths * 10 < same * 9);
	}
	TEST_CASE("an sbf applied by its letters, where it may range over all sbfs") {
		// one atom has one answer in every algebra, so the case that is
		// proved for atomless ones shows here: no constant holds a letter,
		// and the functions of type sbf are bound first
		size_t kept = 0, split = 0, truths = 0;
		for (size_t i = 0; i < 600 * rounds(); ++i) {
			mask_constants c(2, false, true);
			c.letters = 1;
			ir g(c);
			generator r(g, 0, case_seed(21, i));
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			g.vars[f].letters = true;
			g.vars[h].letters = r.chance(50);
			std::vector<vid> xs{ r.element(), r.element() };
			const tid t = r.term(xs, { f, h }, 2);
			std::vector<vid> order{ f, h, xs[0], xs[1] };
			// h bound below an element: then its letters matter
			if (r.chance(60)) std::swap(order[1], order[2]);
			const bool eq = r.chance(60);
			fid phi = eq ? g.eq0(t) : g.ne0(t);
			for (size_t j = order.size(); j-- > 0; )
				phi = r.chance(55) == eq ? g.all({ order[j] }, phi)
					: g.ex({ order[j] }, phi);
			auto before = with_env({ g, 2, 3000000 });
			before.with_letters = &c;
			const bool t0 = before.eval(phi);
			letter_spread s(g);
			auto out = s.run(phi);
			REQUIRE(out);
			const unsigned w = c.w >> s.split;
			auto after = with_env({ g, w, 3000000 });
			const bool t1 = after.eval(*out);
			if (before.gave_up || after.gave_up) continue;
			INFO("case ", i, ", split by ", s.split, ": ", g.str(phi));
			REQUIRE(t0 == t1);
			++(s.split ? split : kept);
			truths += t0;
		}
		std::cout << "letters: kept " << kept << ", split " << split
			<< ", true " << truths << "\n";
		CHECK(kept * 10 > 600 * rounds() * 3);
		CHECK(split * 20 > 600 * rounds());
		CHECK(truths * 10 > kept + split);
	}
	TEST_CASE("an sbf below an element to solve for keeps its letters") {
		// all h h(0) != a with h of type sbf: h(0) never has the letter x1, so
		// a = x1 is a solution, and there is none for an h with any values
		for (bool may_keep : { false, true }) {
			mask_constants c(2, false, true);
			c.letters = 1;
			ir g(c);
			const vid h = g.new_fn("h", 1), a = g.new_var("a");
			g.vars[h].letters = true;
			const fid phi = g.all({ h },
				g.ne0(g.xr(g.app(h, { g.zero() }), g.var(a))));
			letter_spread s(g);
			s.may_keep = may_keep;
			const auto out = s.run(phi, { a });
			REQUIRE(out);
			CHECK(s.split == 1);
			CHECK(s.parts_for(a).size() == 2);
			auto o = with_env({ g, c.w >> s.split });
			CHECK(o.eval(g.ex(s.parts_for(a), *out)));
		}
	}
	TEST_CASE("an sbf to solve for, split by its letters") {
		// f of type sbf, an element and at times a second function are free:
		// the formula has a solution exactly when the one about their parts
		// has, in the subalgebra without the letters
		size_t kept = 0, split = 0, truths = 0;
		for (size_t i = 0; i < 600 * rounds(); ++i) {
			mask_constants c(2, false, true);
			c.letters = 1;
			ir g(c);
			generator r(g, 0, case_seed(77, i));
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			g.vars[f].letters = true;
			g.vars[h].letters = r.chance(30);
			std::vector<vid> xs{ r.element(), r.element() };
			std::vector<vid> asked{ f };
			if (r.chance(50)) asked.push_back(xs[0]);
			std::vector<vid> bound{ xs[1] };
			if (asked.size() == 1) bound.push_back(xs[0]);
			(r.chance(50) ? asked : bound).push_back(h);
			std::vector<fid> atoms;
			for (int k = r.roll(1, 2); k > 0; --k) {
				const tid t = r.term(xs, { f, h }, 2);
				atoms.push_back(r.chance(65) ? g.eq0(t) : g.ne0(t));
			}
			fid phi = r.chance(75) ? g.conj(atoms) : g.disj(atoms);
			for (vid v : bound)
				phi = r.chance(60) ? g.all({ v }, phi) : g.ex({ v }, phi);
			const fid closed = g.ex(asked, phi);
			auto before = with_env({ g, 2, 3000000 });
			before.with_letters = &c;
			const bool t0 = before.eval(closed);
			letter_spread s(g);
			s.may_keep = r.chance(50);
			auto out = s.run(phi, asked);
			REQUIRE(out);
			std::vector<vid> parts;
			for (vid v : asked) for (vid p : s.parts_for(v)) parts.push_back(p);
			CHECK((s.split || parts == asked));
			const fid about = g.ex(parts, *out);
			// nothing but the parts is left free
			CHECK(g.fv(about).empty());
			const unsigned w = c.w >> s.split;
			auto after = with_env({ g, w, 3000000 });
			const bool t1 = after.eval(about);
			if (before.gave_up || after.gave_up) continue;
			// a kept formula is read in all of B, which only an atomless
			// algebra allows for more than one atom
			if (!s.split && atoms.size() > 1) continue;
			INFO("case ", i, ", split by ", s.split, ": ", g.str(closed));
			REQUIRE(t0 == t1);
			++(s.split ? split : kept);
			truths += t0;
		}
		std::cout << "letters to solve for: kept " << kept << ", split " << split
			<< ", true " << truths << "\n";
		CHECK(kept * 20 > 600 * rounds());
		CHECK(split * 5 > 600 * rounds());
		CHECK(truths * 10 > kept + split);
		CHECK(truths * 10 < (kept + split) * 9);
	}
	TEST_CASE("zero and one coincide in the one-element algebra") {
		mask_constants c(0);
		ir g(c);
		CHECK(g.eq0(g.one()) == g.T());
		CHECK(g.ne0(g.one()) == g.F());
		const vid f = g.new_fn("f", 1), x = g.new_var("x");
		const tid fx = g.app(f, { g.var(x) });
		auto o = only({ &opt::inequations });
		eliminator e(g, o);
		const fid body = g.all({ x }, g.ne0(g.xr(fx, g.var(x))));
		CHECK(e.eliminate_all(g.ex({ f }, body)) == g.F());
		CHECK(e.st.inequations == 1);
	}
	TEST_CASE("a parameter of a prescribed value is bound again in a leaf") {
		mask_constants c(1);
		ir g(c);
		const vid f = g.new_fn("f", 1), x = g.new_var("x"), a = g.new_var("a");
		const tid fx = g.app(f, { g.var(x) }), fa = g.app(f, { g.var(a) });
		const tid l = g.leaf(g.new_leaf({ a }));
		const fid phi = g.ex({ f }, g.conj({
			g.all({ x }, g.eq0(g.conj(g.var(x), fx))),
			g.eq(g.app(f, { g.zero() }), g.var(a)),
			g.all({ a }, g.eq(fa, l)) }));
		eliminator e(g);
		const fid out = e.eliminate_all(phi);
		CHECK(e.st.failed == 0);
		for (uint32_t v : { 0u, 1u }) {
			auto o = with_env({ g, 1 });
			o.env[a] = { v };
			o.leaf_values = { 0 };
			CHECK(o.eval(phi) == (v == 1));
			CHECK(o.eval(out) == (v == 1));
			CHECK_FALSE(o.gave_up);
		}
	}
	TEST_CASE("closed terms that are not read may be 0 or not") {
		// a leaf without variables is no constant: that it is not identically
		// 0 does not say that it is not 0
		size_t same = 0, truths = 0, coloured = 0;
		auto compare = [&](ir& g, unsigned w, fid phi, fid r) {
			const size_t n = g.leaf_fv.size();
			const uint32_t full = (1u << w) - 1;
			for (uint32_t v = 0; v < (1u << (w * n)); ++v) {
				oracle a(g, w, 1000000), b(g, w, 1000000);
				for (size_t l = 0; l < n; ++l)
					a.leaf_values.push_back((v >> (l * w)) & full);
				b.leaf_values = a.leaf_values;
				if (any_assignment(a, phi, [&] {
					b.env = a.env;
					const bool x = a.eval(phi), y = b.eval(r);
					truths += x;
					if (a.gave_up || b.gave_up) return false;
					++same;
					if (x != y) CHECK_MESSAGE(y == x, g.str(phi), " became ", g.str(r), ", leaves ", v);
					return x != y;
				})) return false;
			}
			return true;
		};
		{
			// (f(c) = 0 || h(c) = 0) && f(0) = 1 && h(0) = 1 needs c = 1
			mask_constants c(1);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			const tid l = g.leaf(g.new_leaf({}));
			const fid phi = g.ex({ f, h }, g.conj({
				g.disj(g.eq0(g.app(f, { l })), g.eq0(g.app(h, { l }))),
				g.eq0(g.neg(g.app(f, { g.zero() }))),
				g.eq0(g.neg(g.app(h, { g.zero() }))) }));
			elimination_options o;
			o.horn = o.prefix = o.constant = false;
			eliminator e(g, o);
			const fid r = e.eliminate_all(phi);
			CHECK(compare(g, 1, phi, r));
			CHECK(truths == 1);
		}
		for (size_t i = 0; i < 900 * rounds(); ++i) {
			const unsigned w = i % 4 == 0 ? 2 : 1;
			mask_constants c(w);
			ir g(c);
			generator r(g, c.full, case_seed(22, i));
			for (int l = r.roll(1, w == 1 ? 2 : 1); l > 0; --l)
				r.unread.push_back(g.leaf(g.new_leaf({})));
			fid phi;
			if (i % 3) phi = any_formula(g, r, w);
			else {
				std::vector<vid> fs{ r.function(1), r.function(1) };
				std::vector<fid> cls;
				for (int k = r.roll(2, 5); k > 0; --k) {
					std::vector<fid> ds;
					for (vid f : fs) if (r.chance(85)) ds.push_back(g.eq0(g.xr(
						g.app(f, { r.leaf({}) }), r.leaf({}))));
					if (!ds.empty()) cls.push_back(g.disj(ds));
				}
				phi = g.ex(fs, g.conj(cls));
			}
			elimination_options o;
			o.horn = r.chance(50);
			// the data go to the rule that chooses among them, not to others
			if (i % 3 == 0) o.horn = o.constant = o.prefix = false;
			eliminator e(g, o);
			const fid out = e.eliminate_all(phi);
			coloured += e.st.colouring;
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			REQUIRE(compare(g, w, phi, out));
		}
		std::cout << "unread: same " << same << ", true " << truths
			<< ", coloured " << coloured << "\n";
		CHECK(same > 1500 * rounds());
		CHECK(coloured > 20 * rounds());
	}
	TEST_CASE("a quantifier goes to the front with a variable of an unread term") {
		// ex x (.. L(x) .. && .. f(x) ..), beside others and at times once more below
		// an all: its value has a name, and the coefficients are seldom needed
		auto make = [](ir& g, generator& r, unsigned) {
			const vid f = r.function(1), a = r.element(), x = r.element(), z = r.element();
			auto atom = [&](tid s, const std::vector<vid>& xs) {
				const tid t = r.chance(50) ? g.xr(s, r.leaf(xs)) : g.conj(s, r.leaf(xs));
				return r.chance(50) ? g.eq0(t) : g.ne0(t);
			};
			const fid q = g.ex({ x }, g.conj(atom(g.leaf(g.new_leaf({ x })), { a, x }),
				atom(g.app(f, { r.chance(60) ? g.var(x)
					: g.conj(g.var(x), r.leaf({ a })) }), { a, x })));
			const fid rest = r.formula({ a }, { f }, 1, r.roll(0, 1));
			if (r.chance(40)) return g.ex({ f }, g.conj(q, rest));
			const fid below = g.all({ z }, g.disj(r.formula({ z, a }, { f }, 0, 0),
				g.conj(r.formula({ z, a }, { f }, 0, 0), q)));
			return g.ex({ f }, g.conj(r.chance(70) ? q : rest, below));
		};
		for (const bool horn : { true, false }) {
			elimination_options o;
			o.horn = horn;
			const auto t = run("unread variable", 300, 9, o, make, false, 1);
			CHECK(t.same == 300 * rounds());
			CHECK(t.st.coefficients * 3 < 300 * rounds());
		}
	}
	TEST_CASE("the answer never holds the function that was eliminated") {
		// all f ex h (f(0) = 0 || f(0) & h(1)' != 0): !(f(0) = 0 || f(0) != 0)
		// folds to F, and !F is T, not the formula it came from
		for (unsigned w : { 1u, 2u }) for (bool horn : { false, true }) {
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			const tid f0 = g.app(f, { g.zero() });
			const fid phi = g.all({ f }, g.ex({ h }, g.disj(g.eq0(f0),
				g.ne0(g.conj(f0, g.neg(g.app(h, { g.one() })))))));
			elimination_options o;
			o.horn = horn;
			eliminator e(g, o);
			CHECK(e.eliminate_all(phi) == g.T());
		}
	}
	TEST_CASE("a function still quantified in the matrix is no element") {
		// what is left when an inner block could not be eliminated
		struct known { const char* what; bool truth; std::function<fid(ir&, vid, vid)> make; };
		const std::vector<known> all{
		{ "ex f all h f(h(0)) = h(1)", false, [](ir& g, vid f, vid h) {
			return g.all({ h }, g.eq(g.app(f, { g.app(h, { g.zero() }) }),
				g.app(h, { g.one() }))); } },
		{ "ex f all h, x f(x) = h(x)", false, [](ir& g, vid f, vid h) {
			const vid x = g.new_var("x");
			return g.all({ h, x }, g.eq(g.app(f, { g.var(x) }),
				g.app(h, { g.var(x) }))); } },
		{ "ex f all h, x f(x) <= h(x) | h(x)'", true, [](ir& g, vid f, vid h) {
			const vid x = g.new_var("x");
			const tid hx = g.app(h, { g.var(x) });
			return g.all({ h, x }, g.eq0(g.conj(g.app(f, { g.var(x) }),
				g.neg(g.disj(hx, g.neg(hx)))))); } },
		{ "ex f all h, x f(x) = x && h(x) <= f(x)", false, [](ir& g, vid f, vid h) {
			const vid x = g.new_var("x");
			const tid hx = g.app(h, { g.var(x) }), fx = g.app(f, { g.var(x) });
			return g.all({ h, x }, g.eq0(g.disj(g.xr(fx, g.var(x)),
				g.conj(hx, g.neg(fx))))); } } };
		for (const known& k : all) for (unsigned w : { 1u, 2u }) for (bool horn : { false, true }) {
			INFO(k.what, ", W=", w);
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			const fid body = k.make(g, f, h);
			elimination_options o;
			o.horn = horn;
			eliminator e(g, o);
			const auto r = e.ex_block({ f }, body);
			auto x = with_env({ g, w });
			const bool t = x.eval(g.ex({ f }, body));
			CHECK(t == k.truth);
			if (r) CHECK(x.eval(*r) == t);
		}
	}
	TEST_CASE("a formula shared by two quantifiers has a witness below each") {
		// The formula n(y) = ex x f(x) = y is one node below both ex y. Pulled
		// to the front, its x depends on y: f(x1) = 0 and f(x2) = 1 need two
		// different x. The link gives every binder a name of its own, so only
		// a formula built by hand has this shape.
		struct known { const char* what; bool truth; std::function<fid(ir&, vid)> make; };
		auto two = [](ir& g, vid f, bool conj, bool reads_y) {
			const vid x = g.new_var("x"), y = g.new_var("y");
			const tid fx = g.app(f, { g.var(x) }), fy = g.app(f, { g.var(y) });
			const fid n = g.ex({ x }, reads_y ? g.eq(fx, g.var(y)) : g.eq(fx, g.one()));
			const fid p = g.ex({ y }, g.conj(g.eq0(fy), n));
			const fid q = g.ex({ y }, g.conj(g.eq(fy, g.one()), n));
			return conj ? g.conj(p, q) : g.disj(p, q);
		};
		const std::vector<known> all{
		{ "ex f (ex y (y = 0 && ex x f(x) = y) && ex y (y = 1 && ex x f(x) = y))", true, [](ir& g, vid f) {
			const vid x = g.new_var("x"), y = g.new_var("y");
			const fid n = g.ex({ x }, g.eq(g.app(f, { g.var(x) }), g.var(y)));
			return g.conj(g.ex({ y }, g.conj(g.eq0(g.var(y)), n)),
				g.ex({ y }, g.conj(g.eq(g.var(y), g.one()), n))); } },
		{ "ex f (ex y (f(y) = 0 && ex x f(x) = y) && ex y (f(y) = 1 && ex x f(x) = y))", true,
			[&](ir& g, vid f) { return two(g, f, true, true); } },
		{ "ex f (ex y (f(y) = 0 && ex x f(x) = y) || ex y (f(y) = 1 && ex x f(x) = y))", true,
			[&](ir& g, vid f) { return two(g, f, false, true); } },
		{ "ex f (ex y (f(y) = 0 && ex x f(x) = 1) && ex y (f(y) = 1 && ex x f(x) = 1))", true,
			[&](ir& g, vid f) { return two(g, f, true, false); } },
		{ "ex f (all z f(z) = z && ex y (f(y)' = y' && y = 0 && ex x (f(x) = y && x = z0)) && ..)", false, [](ir& g, vid f) {
			// both x are asked to be one value, which f sends to 0 and to 1
			const vid x = g.new_var("x"), y = g.new_var("y"), z = g.new_var("z");
			const fid n = g.ex({ x }, g.conj(g.eq(g.app(f, { g.var(x) }), g.var(y)), g.eq(g.var(x), g.var(z))));
			return g.ex({ z }, g.conj(g.ex({ y }, g.conj(g.eq0(g.var(y)), n)),
				g.ex({ y }, g.conj(g.eq(g.var(y), g.one()), n)))); } } };
		for (const known& k : all) for (unsigned w : { 1u, 2u }) for (unsigned m = 0; m < 8; ++m) {
			INFO(k.what, ", W=", w, ", options ", m);
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", 1);
			const fid phi = g.ex({ f }, k.make(g, f));
			elimination_options o;
			o.horn = m & 1;
			o.constant = o.dropped = m & 2;
			o.colouring = o.pinned = m & 4;
			auto x = with_env({ g, w });
			CHECK(x.eval(phi) == k.truth);
			eliminator e(g, o);
			const fid r = e.eliminate_all(phi);
			auto z = with_env({ g, w });
			CHECK(z.eval(r) == k.truth);
		}
	}
	TEST_CASE("functions without arguments") {
		size_t same = 0, truths = 0;
		for (size_t i = 0; i < 600 * rounds(); ++i) {
			const unsigned w = i % 2 ? 2 : 1;
			mask_constants c(w);
			ir g(c);
			generator r(g, c.full, case_seed(23, i));
			std::vector<vid> fs{ r.function(0, r.chance(50)), r.function(1) };
			const vid x = r.element();
			fid phi = r.formula({ x }, fs, 2, 1);
			phi = r.chance(50) ? g.ex(fs, phi) : g.all({ fs[1] }, g.ex({ fs[0] }, phi));
			elimination_options o;
			o.horn = r.chance(50);
			eliminator e(g, o);
			const fid out = e.eliminate_all(phi);
			INFO("case ", i, " W=", w, ": ", g.str(phi), " into ", g.str(out));
			for (vid v : g.fv(out)) REQUIRE(g.fv(phi).contains(v));
			auto a = with_env({ g, w, 1000000 });
			oracle b(g, w, 1000000);
			a.any_value(x, [&] {
				b.env = a.env;
				const bool s = a.eval(phi), t = b.eval(out);
				if (!a.gave_up && !b.gave_up) { REQUIRE(s == t); ++same; truths += s; }
				return false;
			});
		}
		std::cout << "no arguments: same " << same << ", true " << truths << "\n";
		CHECK(same > 1000 * rounds());
	}
	TEST_CASE("no formula is refused for its size") {
		// f(x1, .., x12) reaches all 4096 coefficients of f, f(y, .., y) only the first
		// and the last. A function of the letters x1 .. x6 is large as well, and accepted
		// like the small ones
		mask_constants c(1);
		c.letters = 0;
		ir g(c);
		const vid f = g.new_fn("f", 12), y = g.new_var("y");
		std::map<vid, vids> cs, equal;
		eliminator e(g);
		std::vector<tid> at;
		for (int i = 1; i <= 12; ++i) at.push_back(g.var(g.new_var("x" + std::to_string(i))));
		CHECK(e.expand({ f }, g.eq0(g.app(f, at)), cs));
		CHECK(cs[f].size() == 4096);
		CHECK(e.expand({ f }, g.eq0(g.app(f, std::vector<tid>(12, g.var(y)))), equal));
		CHECK(equal[f].size() == 2);
		const vid h = g.new_fn("h", 6);
		g.vars[h].letters = true;
		letter_spread s(g);
		s.may_keep = false;
		CHECK(s.run(g.ex({ h }, g.eq0(g.app(h, std::vector<tid>(6, g.zero()))))));
		CHECK(s.split == 6);
	}
	TEST_CASE("a quantifier that stands below an all as well stays in its place") {
		// q = ex x (L(x) = a && f(x) = b) binds the one x that L can be read with. h has
		// no part in q and leaves by its own rules, however many arguments it has
		for (unsigned k : { 1u, 2u, 8u, 17u }) {
			mask_constants c(1);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", k), a = g.new_var("a"),
				b = g.new_var("b"), x = g.new_var("x"), z = g.new_var("z");
			const fid q = g.ex({ x }, g.conj(
				g.eq({ g.leaf(g.new_leaf({ x })), g.var(a) }),
				g.eq({ g.app(f, { g.var(x) }), g.var(b) })));
			std::vector<tid> at(k, g.var(a));
			at[0] = g.var(z);
			const fid phi = g.ex({ f, h }, g.conj({ q, g.ne0(g.conj(g.app(f, { g.var(a) }),
					g.app(h, std::vector<tid>(k, g.var(b))))),
				g.all({ z }, g.disj(g.eq({ g.app(h, at), g.var(z) }),
					g.conj(q, g.ne0(g.var(z))))) }));
			CAPTURE(k);
			eliminator e(g, {});
			CHECK_FALSE(g.mentions(e.eliminate_all(phi), h));
			CHECK(e.st.failed == 0);
			// h over its coefficients would make 2^k variables
			CHECK(g.vars.size() < 40);
			elimination_stats total;
			if (k < 3) CHECK(check(g, 1, phi, {}, total) == verdict::same);
		}
	}
	TEST_CASE("an sbf with arguments inside what is not read") {
		// ex h O(h): that h(0) has no letter x1 is lost if O is kept
		mask_constants c(1);
		c.letters = 0;
		ir g(c);
		const vid h = g.new_fn("h", 1), x = g.new_var("x"), y = g.new_var("y");
		g.vars[h].letters = true;
		const fid of_h = g.opaque(g.new_opaque({ h }), true),
			of_y = g.opaque(g.new_opaque({ y }), true),
			h0 = g.eq0(g.app(h, { g.zero() }));
		CHECK(!letter_spread(g).run(g.ex({ h }, of_h)));
		CHECK(!letter_spread(g).run(g.ex({ h }, g.conj(h0, of_h))));
		// nor may it speak of an element that the letters split
		CHECK(!letter_spread(g).run(g.ex({ h }, g.ex({ x }, g.conj(
			g.eq(g.app(h, { g.zero() }), g.var(x)),
			g.opaque(g.new_opaque({ x }), true))))));
		// y is of another type: no term of this algebra holds it
		CHECK(letter_spread(g).run(g.ex({ h }, g.ex({ y }, g.conj(h0, of_y)))));
	}
	TEST_CASE("one bit: `all` does not go over a disjunction") {
		// (all x f(x) = x) || (all x f(x) = x') names two functions; with one x
		// for both, all x (f(x) = x || f(x) = x') holds of every f
		mask_constants c(1);
		ir g(c);
		const vid f = g.new_fn("f", 1), x = g.new_var("x"), y = g.new_var("y");
		const fid either = g.disj(
			g.all({ x }, g.eq(g.app(f, { g.var(x) }), g.var(x))),
			g.all({ y }, g.eq(g.app(f, { g.var(y) }), g.neg(g.var(y)))));
		const fid flat = g.eq(g.app(f, { g.zero() }), g.app(f, { g.one() }));
		for (bool horn : { false, true }) for (bool prefix : { false, true }) {
			elimination_options o;
			o.horn = horn;
			o.prefix = prefix;
			// the answer can be a formula over the coefficients of f
			auto holds = [&](fid phi) {
				eliminator e(g, o);
				const fid r = e.eliminate_all(phi);
				CHECK(!e.st.failed);
				auto O = with_env({ g, 1 });
				return O.eval(r);
			};
			INFO("horn ", horn, " prefix ", prefix);
			CHECK(!holds(g.ex({ f }, g.conj(either, flat))));
			CHECK(holds(g.ex({ f }, either)));
		}
		auto o = only({ &opt::prefix });
		const auto t = run("one bit", 1500, 24, o, [](ir& g, generator& r, unsigned) {
			const vid f = r.function(static_cast<unsigned>(r.roll(1, 2)));
			auto block = [&]() {
				std::vector<vid> xs;
				std::vector<tid> at;
				for (unsigned i = 0; i < g.vars[f].arity; ++i) {
					xs.push_back(r.element());
					at.push_back(r.chance(80) ? g.var(xs.back()) : r.leaf(xs));
				}
				const tid t = r.chance(50) ? g.xr(g.app(f, at), r.leaf(xs))
					: g.conj(g.app(f, at), r.leaf(xs));
				const fid l = r.chance(70) ? g.eq0(t) : g.ne0(t);
				return r.chance(70) ? g.all(xs, l) : g.ex(xs, l);
			};
			std::vector<fid> cls{ g.disj(block(), block()) };
			for (int k = r.roll(1, 2); k > 0; --k)
				cls.push_back(r.chance(50) ? block() : g.disj(block(), block()));
			const fid phi = g.conj(cls);
			return r.chance(70) ? g.ex({ f }, phi) : g.all({ f }, g.neg(phi));
		}, false, 1);
		CHECK(t.st.prefix > 500);
		CHECK(t.truths * 10 > t.same);
		CHECK(t.truths * 10 < t.same * 9);
	}
	TEST_CASE("the order of numbers, read bit by bit") {
		for (unsigned w = 1; w <= 5; ++w) {
			mask_constants c(w);
			ir g(c);
			ops op(g);
			const vid x = g.new_var("x"), y = g.new_var("y");
			const auto f = op.numeric_below(g.var(x), g.var(y));
			REQUIRE(f);
			auto o = with_env({ g, w });
			size_t wrong = 0, pairs = 0;
			o.any_value(x, [&] { return o.any_value(y, [&] {
				++pairs;
				wrong += o.eval(*f) != (o.term(g.var(x)) <= o.term(g.var(y)));
				return false; }); });
			INFO("bits ", w);
			CHECK(pairs == size_t(1) << (2 * w));
			CHECK(wrong == 0);
		}
	}
	TEST_CASE("functions compared as numbers") {
		// f <= g at every argument, against tables counted here by hand
		size_t below = 0, at_ends = 0, algebra = 0, n = 0;
		mask_constants c(2);
		ir g(c);
		ops op(g);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1), x = g.new_var("x");
		const fid all = g.all({ x }, *op.numeric_below(
			g.app(f, { g.var(x) }), g.app(h, { g.var(x) })));
		std::vector<uint32_t> a(4);
		for (a[0] = 0; a[0] < 4; ++a[0]) for (a[1] = 0; a[1] < 4; ++a[1])
		for (a[2] = 0; a[2] < 4; ++a[2]) for (a[3] = 0; a[3] < 4; ++a[3]) {
			auto at = [](uint32_t v0, uint32_t v1, uint32_t p) {
				return (v0 & ~p & 3) | (v1 & p); };
			bool num = true, ba = true;
			for (uint32_t p = 0; p < 4; ++p) {
				const uint32_t u = at(a[0], a[1], p), v = at(a[2], a[3], p);
				num = num && u <= v;
				ba = ba && !(u & ~v);
			}
			const bool ends = a[0] <= a[2] && a[1] <= a[3];
			below += num; at_ends += ends; algebra += ba; ++n;
			// the function that takes these values, by its two coefficients
			const fid is = g.conj({
				g.eq(g.app(f, { g.zero() }), g.cst(static_cast<cid>(a[0]))),
				g.eq(g.app(f, { g.one() }), g.cst(static_cast<cid>(a[1]))),
				g.eq(g.app(h, { g.zero() }), g.cst(static_cast<cid>(a[2]))),
				g.eq(g.app(h, { g.one() }), g.cst(static_cast<cid>(a[3]))), all });
			const fid phi = g.ex({ f, h }, is);
			auto o = with_env({ g, 2 });
			CHECK(o.eval(phi) == num);
			eliminator e(g);
			const fid r = e.eliminate_all(phi);
			auto q = with_env({ g, 2 });
			CHECK(q.eval(r) == num);
		}
		std::cout << "numbers: of " << n << " pairs of functions " << below
			<< " are ordered, " << at_ends << " at 0 and 1, " << algebra
			<< " in the algebra\n";
		// three different relations
		CHECK(algebra < below);
		CHECK(below < at_ends);
	}
	TEST_CASE("the plan of openings: applications created and named") {
		// the families of the design report, with the sizes its planner gets;
		// opening whole variables takes up to 2^k or 2^r on them
		struct skeleton {
			mask_constants c{ 1 };
			ir g{ c };
			std::vector<prefix_block> blocks;
			std::set<tid> apps;
			std::vector<vid> vars(bool all, size_t n) {
				std::vector<vid> v;
				for (size_t i = 0; i < n; ++i)
					v.push_back(g.new_var("v" + std::to_string(g.vars.size())));
				if (!blocks.empty() && blocks.back().all == all)
					blocks.back().vars.insert(blocks.back().vars.end(), v.begin(), v.end());
				else blocks.push_back({ all, v });
				return v;
			}
			void apply(vid f, const std::vector<vid>& xs) {
				std::vector<tid> as;
				for (vid x : xs) as.push_back(g.var(x));
				apps.insert(g.app(f, as));
			}
			std::pair<size_t, size_t> cost() {
				prefix_planner p(g, blocks);
				const auto b = p.best(apps);
				REQUIRE(b);
				CHECK(p.conflicts(b->end.leaves).empty());
				return b->cost();
			}
		};
		using size = std::pair<size_t, size_t>;
		auto join = [](std::vector<vid> a, const std::vector<vid>& b) {
			a.insert(a.end(), b.begin(), b.end()); return a; };
		// f(x.., y, z), f(x.., z, y), the block written in both orders
		for (size_t k : { size_t(5), size_t(7) }) for (bool head : { true, false }) {
			skeleton s;
			const vid f = s.g.new_fn("f", static_cast<unsigned>(k));
			std::vector<vid> x, t;
			if (head) x = s.vars(true, k - 2);
			t = s.vars(true, 2);
			if (!head) x = s.vars(true, k - 2);
			s.apply(f, join(x, t));
			s.apply(f, join(x, { t[1], t[0] }));
			INFO("swapped tail, k = ", k);
			CHECK(s.cost() == size{ 6, 5 });
		}
		// f(x..), h(z..): neither holds the variables of the other
		for (auto [a, b, best] : { std::tuple(1u, 5u, size{ 2, 3 }),
			std::tuple(2u, 7u, size{ 6, 5 }) }) {
			skeleton s;
			const vid f = s.g.new_fn("f", a), h = s.g.new_fn("h", b);
			const auto z = s.vars(true, b), x = s.vars(true, a);
			s.apply(f, x);
			s.apply(h, z);
			CHECK(s.cost() == best);
		}
		// h(u1, .., ur), e_i(u_i)
		for (size_t r : { size_t(4), size_t(6), size_t(8) }) {
			skeleton s;
			const auto u = s.vars(true, r);
			s.apply(s.g.new_fn("h", static_cast<unsigned>(r)), u);
			for (vid v : u) s.apply(s.g.new_fn("e", 1), { v });
			INFO("star, r = ", r);
			CHECK(s.cost() == size{ 2 * (r - 1), 2 * r });
		}
		// all x.. ex w all z: f(x..), h(x.., w), e(w, z)
		for (size_t k : { size_t(3), size_t(6) }) {
			skeleton s;
			const auto x = s.vars(true, k), w = s.vars(false, 1), z = s.vars(true, 1);
			s.apply(s.g.new_fn("f", static_cast<unsigned>(k)), x);
			s.apply(s.g.new_fn("h", static_cast<unsigned>(k + 1)), join(x, w));
			s.apply(s.g.new_fn("e", 2), join(w, z));
			CHECK(s.cost() == size{ 6, 6 });
		}
		// all v0 v1 ex v2 all v3: f(v3,v1), f(v3,v2). Only opening a variable
		// that no conflict names gives 6; the others end at 8
		{
			skeleton s;
			const vid f = s.g.new_fn("f", 2);
			const auto v01 = s.vars(true, 2), v2 = s.vars(false, 1), v3 = s.vars(true, 1);
			s.apply(f, { v3[0], v01[1] });
			s.apply(f, { v3[0], v2[0] });
			CHECK(s.cost().first == 6);
		}
	}
	TEST_CASE("a block with a large plan is decided, not written out") {
		// all x_1 .. x_6 f(x_1, .., x_6) = f(x_6, .., x_1) needs many values;
		// the solver is asked before any application is opened, and only for
		// a block with few free elements
		const std::vector<std::pair<int, int>> free_and_most{ { 0, 0 }, { 1, 1 }, { 1, 0 } };
		for (const auto& [free, most] : free_and_most) {
			const bool few = free <= most;
			mask_constants c(1);
			ir g(c);
			const vid f = g.new_fn("f", 6), y = g.new_var("y");
			std::vector<vid> xs;
			std::vector<tid> at, back;
			for (int i = 0; i < 6; ++i) {
				xs.push_back(g.new_var("x" + std::to_string(i)));
				at.push_back(g.var(xs.back()));
			}
			back.assign(at.rbegin(), at.rend());
			const tid a = g.app(f, at), b = g.app(f, back);
			const tid t = g.disj(g.xr(a, b), !free ? g.zero()
				: g.conj(g.var(y), g.neg(a)));
			auto o = only({ &opt::prefix });
			size_t asked = 0;
			o.decide = [&](ir&, const vids&, fid) -> std::optional<fid> {
				++asked;
				return g.T();
			};
			o.named_before_decide = 4;
			o.decide_free = static_cast<size_t>(most);
			eliminator e(g, o);
			const fid r = e.eliminate_all(g.ex({ f }, g.all(xs, g.eq0(t))));
			CHECK(asked == (few ? 1 : 0));
			CHECK((e.st.opened == 0) == few);
			if (few) CHECK(r == g.T());
			else CHECK(e.st.prefix == 1);
		}
	}
	TEST_CASE("the planner stops: many arguments in two orders") {
		// f(x1, .., xk) beside f(xk, .., x1): every plan is large, and trying
		// them must not take longer for that
		for (unsigned k : { 6u, 8u, 10u }) {
			mask_constants c(1);
			ir g(c);
			const vid f = g.new_fn("f", k);
			std::vector<vid> xs;
			std::vector<tid> at;
			for (unsigned i = 0; i < k; ++i) {
				xs.push_back(g.new_var("x" + std::to_string(i)));
				at.push_back(g.var(xs.back()));
			}
			const std::vector<prefix_block> blocks{ { true, xs } };
			prefix_planner p(g, blocks);
			const auto b = p.best({ g.app(f, at),
				g.app(f, std::vector<tid>(at.rbegin(), at.rend())) });
			std::cout << "reversed " << k << ": " << (b ? std::to_string(b->created)
				+ " created, " + std::to_string(b->end.leaves.size()) + " named"
				: std::string("too large")) << "\n";
			if (b) CHECK(p.conflicts(b->end.leaves).empty());
			if (k == 6) CHECK(b);
		}
	}
	TEST_CASE("applications that can never meet") {
		mask_constants c(1);
		ir g(c);
		const vid v = g.new_var("v"), w = g.new_var("w"), p = g.new_var("p");
		const std::vector<prefix_block> blocks{ { true, { v, w } } };
		prefix_planner pl(g, blocks);
		const vid f = g.new_fn("f", 2);
		const tid tv = g.var(v), tw = g.var(w), tp = g.var(p);
		auto a = [&](tid x, tid y) { return g.app(f, { x, y }); };
		CHECK(pl.clash(a(g.zero(), tv), a(g.one(), tv)));
		CHECK(pl.clash(a(tv, tv), a(g.zero(), g.one())));
		CHECK(pl.clash(a(tv, tv), a(tp, g.neg(tp))));      // p is free
		CHECK_FALSE(pl.clash(a(tv, tv), a(tw, g.one())));
		CHECK_FALSE(pl.clash(a(tv, g.one()), a(g.zero(), tv))); // v twice, apart
		CHECK_FALSE(pl.clash(a(tv, tv), a(tp, g.one())));
	}
	TEST_CASE("equations with variables of their own share one application") {
		// && all x_r E_r(x_r, f(x_r)) = 0 opens nothing and names one value
		for (int r = 2; r <= 4; ++r) for (unsigned k : { 2u, 3u }) {
			mask_constants c(1);
			ir g(c);
			ops op(g);
			const vid f = g.new_fn("f", k);
			const std::set<vid> F{ f };
			std::vector<fid> m;
			for (int i = 0; i < r; ++i) {
				std::vector<vid> xs;
				std::vector<tid> at;
				for (unsigned j = 0; j < k; ++j) {
					xs.push_back(g.new_var("x" + std::to_string(i) + std::to_string(j)));
					at.push_back(g.var(xs.back()));
				}
				m.push_back(g.all(xs, g.eq0(g.conj(g.app(f, at),
					i % 2 ? at[0] : g.neg(at[k - 1])))));
			}
			const fid phi = g.conj(m);
			const auto p = prefix_reader(g, op, F).read(phi);
			REQUIRE(p);
			CHECK(op.apps(p->term).size() == 1);
			size_t opened = 0;
			CHECK(name_in_prefix(g, op, F, phi, 64, opened));
			CHECK(opened == 0);
		}
	}
	TEST_CASE("a shared disjunction supplies its images only once") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1), x = g.new_var("x");
		const tid a = g.app(f, { g.neg(g.var(x)) });
		const tid p = g.conj(g.var(x), a), q = g.conj(g.neg(g.var(x)), g.neg(a));
		const fid phi = g.ex({ f }, g.all({ x }, g.eq0(g.disj(p, g.disj(p, q)))));
		const size_t before = g.vars.size();
		elimination_stats st;
		size_t truths = 0;
		REQUIRE(check(g, 2, phi, only({ &opt::naming, &opt::pairs }),
			st, &truths) == verdict::same);
		CHECK(truths == 1);
		CHECK(st.pairs == 1);
		CHECK(g.vars.size() <= before + 3);
	}
	TEST_CASE("a partner at the tuple has another equation and a point") {
		for (bool bit : { false, true }) {
			mask_constants c(2);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
			const vid x = g.new_var("x"), y = g.new_var("y");
			const tid fx = g.app(f, { g.var(x) }), hx = g.app(h, { g.var(x) });
			const fid phi = g.ex({ f, h }, g.conj({
				g.all({ x }, g.eq(g.xr(fx, hx), g.var(x))),
				g.all({ y }, g.eq(g.app(h, { g.var(y) }), g.neg(g.var(y)))),
				g.eq(g.app(f, { g.zero() }), bit ? g.one() : g.zero()) }));
			elimination_stats st;
			size_t truths = 0;
			REQUIRE(check(g, 2, phi, only({ &opt::naming, &opt::tuple }),
				st, &truths) == verdict::same);
			CHECK(truths == (bit ? 1u : 0u));
			CHECK(st.tuple == 1);
			CHECK(st.coefficients == 0);
		}
	}
	TEST_CASE("an inequation at the tuple names no point") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1), x = g.new_var("x");
		auto o = only({ &opt::inequations });
		eliminator e(g, o);
		const tid fx = g.app(f, { g.var(x) });
		const fid phi = g.ex({ f }, g.all({ x }, g.ne0(g.xr(fx, g.var(x)))));
		CHECK(e.eliminate_all(phi) == g.T());
		CHECK(e.st.inequations == 1);
		CHECK(e.st.naming == 0);
	}
	TEST_CASE("several functions at closed points share one substitution") {
		mask_constants c(1);
		ir g(c);
		const vid h = g.new_fn("h", 1);
		const vids fs{ g.new_fn("f", 1), g.new_fn("j", 1), g.new_fn("k", 1) };
		tid t = g.zero();
		for (vid f : fs) t = g.xr(t, g.app(f, { g.zero() }));
		const fid phi = g.ex(fs, g.eq0(g.app(h, { t })));
		const size_t before = g.terms.size();
		elimination_stats st;
		REQUIRE(check(g, 1, phi, only({ &opt::naming }),
			st) == verdict::same);
		CHECK(st.naming == 1);
		CHECK(g.terms.size() <= before + 2 * fs.size());
	}
	TEST_CASE("one disjunction at a common tuple leaves in one group") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1), x = g.new_var("x");
		const tid fx = g.app(f, { g.var(x) }), hx = g.app(h, { g.var(x) });
		const fid phi = g.ex({ f, h }, g.all({ x }, g.eq(g.disj(fx, hx), g.var(x))));
		elimination_stats st;
		size_t truths = 0;
		REQUIRE(check(g, 2, phi, only({ &opt::naming, &opt::tuple }),
			st, &truths) == verdict::same);
		CHECK(truths == 1);
		CHECK(st.tuple == 1);
		CHECK(st.coefficients == 0);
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
			auto o = only({ &opt::prefix });
			if (plan) o.any_plan = plan;
			eliminator e(g, o);
			const fid r = e.eliminate_all(phi);
			CHECK(e.st.prefix == 1);
			CHECK(e.st.opened > 0);
			auto x = with_env({ g, w });
			CHECK_FALSE(x.eval(phi));
			CHECK_FALSE(x.eval(r));
		}
	}
	TEST_CASE("a pinned function is written out") {
		auto o = only({ &opt::pinned });
		const auto t = run("pinned", 500, 14, o, [](ir& g, generator& r, unsigned w) {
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
		CHECK(t.st.pinned > 200);
	}
	TEST_CASE("a function takes the bound that the other conjuncts prefer") {
		auto o = only({ &opt::pinned });
		const auto t = run("preferred bound", 500, 15, o, [](ir& g, generator& r, unsigned w) {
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
			const tid at = g.app(f, args);
			const fid bounds = g.all(V, g.eq0(g.disj(
				g.conj(r.term(in, { h }, 1), g.neg(at)),
				g.conj(r.term(in, { h }, 1), at))));
			// every atom prefers small values of f, or every one large ones
			const bool small = r.chance(50);
			const vid y = r.element();
			auto atom = [&] {
				std::vector<tid> to;
				for (unsigned j = 0; j < k; ++j) to.push_back(r.term({ c, y }, {}, 1));
				const bool eq = r.chance(50);
				const tid p = g.app(f, to);
				const tid t = g.disj(g.conj(eq == small ? p : g.neg(p),
					r.leaf({ c, y })), g.conj(r.leaf({ c, y }), r.leaf({ c, y })));
				return eq ? g.eq0(t) : g.ne0(t);
			};
			const fid a = atom(), b = atom();
			const fid rest = r.chance(50) ? g.conj(a, b) : g.disj(a, b);
			return g.ex({ f, h }, g.conj(bounds,
				r.chance(50) ? g.all({ y }, rest) : g.ex({ y }, rest)));
		});
		CHECK(t.st.pinned > 200);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
	}
	TEST_CASE("many functions with lower bounds leave without an opening") {
		// all x_i: f_i <= g_i and g_i & x_i <= f_i, for g_i and f_i at (x_i, x_i+1), and
		// the meet of all g_i & x_i is below f_1: true with g_i = f_i.
		for (const size_t n : { 3u, 12u }) {
			mask_constants c(2, false, true);
			ir g(c);
			std::vector<vid> xs, gs;
			for (size_t i = 0; i <= n; ++i) xs.push_back(g.new_var("x" + std::to_string(i)));
			tid E = g.zero(), all = g.one(), head = g.zero();
			for (size_t i = 0; i < n; ++i) {
				const std::vector<tid> at{ g.var(xs[i]), g.var(xs[i + 1]) };
				gs.push_back(g.new_fn("g" + std::to_string(i), 2));
				const tid big = g.app(gs.back(), at),
					f = g.app(g.new_fn("f" + std::to_string(i), 2), at);
				if (!i) head = f;
				const tid both = g.conj(big, at[0]);
				E = g.disj(E, g.disj(g.conj(f, g.neg(big)), g.conj(both, g.neg(f))));
				all = g.conj(all, both);
			}
			E = g.disj(E, g.conj(all, g.neg(head)));
			eliminator e(g);
			const fid r = e.eliminate_all(g.ex(gs, g.all(xs, g.eq0(E))));
			g.visit(r, [&](fid x) {
				const fnode& a = g.f(x);
				if (a.is_atom()) CHECK(e.op.surely_zero(a.a));
				return true;
			});
			// nothing is left to write the last one into
			CHECK(e.st.pinned + e.st.tuple == n);
			CHECK(e.st.opened == 0);
			CHECK(e.st.coefficients == 0);
		}
	}
	TEST_CASE("bounds that double the places are not all written out") {
		// f_i(x,y) >= f_i+1(s) & f_i+1(t), f_m(x,y) >= x & p, f_0(x,y) & y & q = 0.
		// Written out, f_i stands at 2^i places. With s, t = (y, x & y), (x | y, x')
		// the least f_m-1 is y & p and all below it are 0. With (y, x), (x | y, y)
		// the least f_m-1 is y & p and all below it are x & y & p: p & q = 0.
		for (const bool vanish : { true, false }) {
			const size_t m = 12;
			mask_constants c(2, false, true);
			ir g(c);
			const vid x = g.new_var("x"), y = g.new_var("y");
			const vid p = g.new_var("p"), q = g.new_var("q");
			const tid X = g.var(x), Y = g.var(y);
			std::vector<vid> fs;
			for (size_t i = 0; i <= m; ++i)
				fs.push_back(g.new_fn("f" + std::to_string(i), 2));
			tid E = g.disj(g.conj(g.conj(X, g.var(p)), g.neg(g.app(fs[m], { X, Y }))),
				g.conj(g.app(fs[0], { X, Y }), g.conj(Y, g.var(q))));
			for (size_t i = 0; i < m; ++i) E = g.disj(E, g.conj(g.conj(
				g.app(fs[i + 1], { Y, vanish ? g.conj(X, Y) : X }),
				g.app(fs[i + 1], { g.disj(X, Y), vanish ? g.neg(X) : Y })),
				g.neg(g.app(fs[i], { X, Y }))));
			eliminator e(g);
			const fid r = e.eliminate_all(g.ex(fs, g.all({ x, y }, g.eq0(E))));
			CHECK(e.st.pinned < m);
			CHECK(e.st.opened == 0);
			CHECK(e.st.coefficients == 0);
			auto o = with_env({ g, 2 });
			for (uint32_t v = 0; v < 16; ++v) {
				o.env[p].assign(1, v & 3), o.env[q].assign(1, v >> 2);
				CHECK(o.eval(r) == (vanish || !(v & 3 & (v >> 2))));
			}
			CHECK_FALSE(o.gave_up);
		}
	}
	TEST_CASE("one definition survives another equation at the same tuple") {
		mask_constants c(2, false, true);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		const vid x = g.new_var("x"), y = g.new_var("y"), z = g.new_var("z");
		auto at = [&](vid v) { return g.app(f, { g.var(v) }); };
		const fid phi = g.ex({ f }, g.conj({
			g.all({ x }, g.eq(at(x), g.var(x))),
			g.all({ y }, g.eq(at(y), g.app(f, { g.zero() }))),
			g.all({ z }, g.ne0(at(z))) }));
		elimination_stats st;
		size_t truths = 0;
		REQUIRE(check(g, 2, phi, {}, st, &truths) == verdict::same);
		CHECK(truths == 0);
		CHECK(st.pinned == 1);
		CHECK(st.opened == 0);
		CHECK(st.coefficients == 0);
	}
	TEST_CASE("a definition with another function at an independent argument") {
		mask_constants c(2, false, true);
		ir g(c);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
		const vid x = g.new_var("x"), y = g.new_var("y"), z = g.new_var("z");
		const fid phi = g.ex({ f, h }, g.conj({
			g.all({ x, y }, g.eq(g.app(f, { g.var(x) }), g.app(h, { g.var(y) }))),
			g.all({ z }, g.ne0(g.app(f, { g.var(z) }))) }));
		elimination_stats st;
		size_t truths = 0;
		REQUIRE(check(g, 2, phi, {}, st, &truths) == verdict::same);
		CHECK(truths == 1);
		CHECK(st.pinned > 0);
		CHECK(st.opened == 0);
		CHECK(st.coefficients == 0);
	}
	TEST_CASE("eliminating the first function leaves a definition of the second") {
		mask_constants c(2, false, true);
		ir g(c);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1);
		const vid x = g.new_var("x"), y = g.new_var("y");
		const vid z = g.new_var("z"), w = g.new_var("w");
		auto at = [&](vid a, vid v) { return g.app(a, { g.var(v) }); };
		auto below = [&](tid a, tid b) { return g.eq0(g.conj(a, g.neg(b))); };
		const fid phi = g.ex({ f, h }, g.conj({
			g.all({ x }, below(at(h, x), at(f, x))),
			g.all({ y }, below(at(f, y), g.app(h, { g.zero() }))),
			g.all({ z }, g.eq(at(h, z), g.var(z))),
			g.all({ w }, g.ne0(g.xr(at(h, w), g.neg(g.var(w))))) }));
		elimination_stats st;
		size_t truths = 0;
		REQUIRE(check(g, 2, phi, {}, st, &truths) == verdict::same);
		CHECK(truths == 0);
		CHECK(st.opened == 0);
		CHECK(st.coefficients == 0);
	}
	TEST_CASE("equations beside one inequation") {
		auto o = only({ &opt::inequations });
		// over two atoms: over one an inequation is an equation
		const auto t = run("one inequation", 1000, 15, o, [](ir& g, generator& r, unsigned w) {
			return with_inequations(g, r, w, 1, false); }, false, 2);
		CHECK(t.st.inequations > 300);
	}
	TEST_CASE("several inequations over an atomless algebra") {
		// a closed sentence whose constants are 0 and 1 asks an atomless
		// algebra what it asks one with an atom for each inequation
		auto o = only({ &opt::inequations, &opt::prefix });
		elimination_stats st;
		size_t same = 0;
		for (size_t i = 0; i < 400 * rounds(); ++i) {
			mask_constants c(2, false, true);
			ir g(c);
			generator r(g, c.full, case_seed(16, i));
			const fid phi = with_inequations(g, r, 2, 2, true);
			CAPTURE(i);
			const verdict v = check(g, 2, phi, o, st);
			REQUIRE(v != verdict::differs);
			same += v == verdict::same;
		}
		std::cout << "atomless: same " << same << " inequations "
			<< st.inequations << " prefix " << st.prefix << "\n";
		// once for all inequations of a formula
		CHECK(st.inequations > 80);
	}
	TEST_CASE("a value that one conjunct bounds and another says is not 0") {
		// ex f all x (c f(0) != 0 && x | f(x) | (x ^ f(a)) = 0 && f(a) != 0)
		for (const cid c0 : { 1u, 3u }) {
			mask_constants c(2);
			ir g(c);
			const vid f = g.new_fn("f", 1), a = g.new_var("a"), x = g.new_var("x");
			const tid fa = g.app(f, { g.var(a) }), fx = g.app(f, { g.var(x) });
			const fid phi = g.ex({ f }, g.all({ x }, g.conj({
				g.ne0(g.conj(g.cst(c0), g.app(f, { g.zero() }))),
				g.eq0(g.disj(g.disj(g.var(x), fx), g.xr(g.var(x), fa))),
				g.ne0(fa) })));
			elimination_stats st;
			CHECK(check(g, 2, phi, {}, st) == verdict::same);
		}
	}
	TEST_CASE("an atomless inequation at a point beside one at a tuple") {
		for (size_t limit : { 1u, 256u }) {
			mask_constants c(2, false, true);
			ir g(c);
			const vid f = g.new_fn("f", 1), x = g.new_var("x");
			const fid phi = g.ex({ f }, g.conj({
				g.ne0(g.app(f, { g.zero() })),
				g.all({ x }, g.ne0(g.neg(g.app(f, { g.var(x) })))) }));
			elimination_options o;
			o.max_apps = limit;
			elimination_stats st;
			size_t truths = 0;
			REQUIRE(check(g, 2, phi, o, st, &truths) == verdict::same);
			CHECK(truths == 1);
			CHECK(st.opened == 0);
			CHECK(st.coefficients == 0);
		}
	}
	TEST_CASE("two inequations over a finite algebra are not split") {
		mask_constants c(1);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		const tid f1 = g.app(f, { g.one() });
		eliminator e(g);
		const fid r = e.eliminate_all(g.ex({ f },
			g.conj(g.ne0(f1), g.ne0(g.neg(f1)))));
		auto o = with_env({ g, 1 });
		CHECK_FALSE(o.eval(r));
	}
	TEST_CASE("choice of one datum per disjunction") {
		elimination_options o;
		const auto t = run("colouring", 500, 9, o, [](ir& g, generator& r, unsigned w) {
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
		CHECK(t.st.colouring > 100);
	}
	TEST_CASE("functions with coefficients 0 and 1") {
		const auto t = run("bits", 500, 10, {}, [](ir& g, generator& r, unsigned w) {
			return any_formula(g, r, w, true); });
		CHECK(t.kept == 0);
	}
	TEST_CASE("constants that are not judged") {
		const auto t = run("unjudged", 500, 11, {}, any_formula, true);
		CHECK(t.kept == 0);
	}
	TEST_CASE("a function inside an argument of itself") {
		auto o = only({ &opt::naming, &opt::tuple, &opt::pairs, &opt::fold, &opt::open });
		const auto t = run("nested", 400, 12, o, [](ir& g, generator& r, unsigned) {
			const vid c = r.element(), x = r.element(), f = r.function(1);
			const tid in = r.chance(50) ? g.var(c) : g.var(x);
			const tid ff = g.app(f, { g.app(f, { in }) });
			const tid t = g.xr(ff, r.term({ c, x }, { f }, 1));
			const fid a = r.chance(60) ? g.eq0(t) : g.ne0(t);
			return g.ex({ f }, r.chance(50) ? g.all({ x }, a) : g.ex({ x }, a));
		});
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
	TEST_CASE("one subformula below two quantifiers has a witness for each") {
		// ex f (f(0) = 0 && ex z (z <= a && d(z)) && ex z (z <= a' && d(z))),
		// d(z) = ex y (y <= z && ex x (x <= y && f(x) != 0)): f(x) = x
		for (bool no_atoms : { false, true }) {
			mask_constants c(2, false, no_atoms);
			ir g(c);
			const vid f = g.new_fn("f", 1);
			const vid x = g.new_var("x"), y = g.new_var("y");
			auto below = [&](vid v, tid u, fid b) {
				return g.ex({ v }, g.conj(g.eq0(g.conj(g.var(v), g.neg(u))), b)); };
			auto part = [&](const char* z, cid a) {
				const vid v = g.new_var(z);
				return below(v, g.cst(a), below(y, g.var(v), below(x, g.var(y),
					g.ne0(g.app(f, { g.var(x) })))));
			};
			const fid phi = g.ex({ f }, g.conj(g.eq0(g.app(f, { g.zero() })),
				g.conj(part("z", 1), part("w", 2))));
			size_t truths = 0;
			elimination_stats total;
			CHECK(check(g, 2, phi, {}, total, &truths) == verdict::same);
			CHECK(truths == 1);
		}
	}
	TEST_CASE("one subformula below two quantifiers, random formulas") {
		const auto t = run("shared subformulas", 1200, 41, {}, [](ir& g, generator& r, unsigned) {
			const vid f = r.function(1);
			const vid x = r.element(), y = r.element();
			auto below = [&](vid v, tid u, fid b) {
				return g.ex({ v }, g.conj(g.eq0(g.conj(g.var(v), g.neg(u))), b)); };
			const fid a = r.formula({ x }, { f }, 1, 0);
			auto part = [&] {
				const vid v = r.element();
				return below(v, r.constant(), below(y, g.var(v), below(x, g.var(y), a)));
			};
			const fid p = part(), q = part();
			return g.ex({ f }, g.conj(r.formula({}, { f }, 1, 0),
				r.chance(80) ? g.conj(p, q) : g.disj(p, q)));
		});
		CHECK(t.same > 600);
		CHECK(t.kept == 0);
	}
	TEST_CASE("values that follow from each other") {
		// Clauses over values at arguments that differ, with a free element: Horn, the
		// same with some functions read as their complements, two values at a time, any
		// terms of three values, Horn clauses beside one inequation, and sums of values.
		for (int kind = 0; kind < 6; ++kind) {
			auto o = only({ &opt::closure });
			const auto t = run("closure", 500, 25 + static_cast<uint32_t>(kind), o,
				[kind](ir& g, generator& r, unsigned w) {
			const vid c = r.element();
			std::vector<vid> fs{ r.function(w == 2 ? 1
				: static_cast<unsigned>(r.roll(1, 2))) };
			if (w == 1 && r.chance(35)) fs.push_back(r.function(1));
			std::vector<bool> turned;
			for (size_t i = 0; i < fs.size(); ++i)
				turned.push_back(kind == 1 && r.chance(60));
			auto value = [&](size_t f, const std::vector<vid>& in, int depth) {
				std::vector<tid> at;
				for (unsigned l = 0; l < g.vars[fs[f]].arity; ++l)
					at.push_back(r.term(in, {}, depth));
				return g.app(fs[f], at);
			};
			std::vector<fid> m;
			for (int i = r.roll(1, 3); i > 0; --i) {
				std::vector<vid> V, in{ c };
				for (int j = r.roll(0, 2); j > 0; --j) {
					V.push_back(r.element());
					in.push_back(V.back());
				}
				// what is forbidden: all premises and not the head
				const int n = r.roll(1, kind == 2 ? 2 : 3), head = r.roll(0, n);
				tid no = r.chance(60) ? r.term(in, {}, 1) : g.one();
				for (int j = 0; j < n; ++j) {
					const size_t f = r.chance(50) ? 0 : fs.size() - 1;
					const tid y = value(f, in, 1);
					no = kind == 5 ? g.xr(no, r.chance(30) ? g.conj(r.leaf(in), y) : y)
						: kind != 3 ? g.conj(no, g.lit(y, kind == 2 ? r.chance(50)
							: (j != head) != turned[f]))
						: r.chance(50) ? g.xr(no, y) : g.conj(no, g.lit(y, r.chance(50)));
				}
				m.push_back(g.all(V, g.eq0(no)));
			}
			// values that are given, some of them against the clauses
			for (int i = r.roll(0, 3); i > 0; --i) m.push_back(g.eq0(g.lit(
				value(r.chance(50) ? 0 : fs.size() - 1, { c }, 0), r.chance(50))));
			if (kind == 4) {
				const vid x = r.element();
				m.push_back(g.ex({ x }, g.ne0(g.conj(r.leaf({ c, x }),
					g.lit(value(0, { c, x }, 1), r.chance(50))))));
			}
			return g.ex(fs, g.conj(m));
			}, false, kind == 4 ? 2 : 0);
			CHECK(t.st.closure > 150);
			CHECK(t.truths * 20 > t.falses);
			CHECK(t.falses * 20 > t.truths);
		}
	}
	TEST_CASE("values that follow through a choice and every answer to it") {
		// all V ex z .. E = 0, E growing with every value but the one at arguments of V;
		// now and then the argument of that one is bound inside, which the rule leaves
		auto o = only({ &opt::closure });
		const auto t = run("closure inside", 600, 41, o, [](ir& g, generator& r, unsigned w) {
			const vid c = r.element();
			std::vector<vid> fs{ r.function(w == 2 ? 1
				: static_cast<unsigned>(r.roll(1, 2))) };
			if (w == 1 && r.chance(35)) fs.push_back(r.function(1));
			std::vector<bool> turned;
			for (size_t i = 0; i < fs.size(); ++i) turned.push_back(r.chance(30));
			const bool loose = r.chance(15);
			// a value, growing with its function as it is read, or falling
			auto value = [&](const std::vector<vid>& in, bool grows) {
				const size_t f = r.chance(50) ? 0 : fs.size() - 1;
				std::vector<tid> at;
				for (unsigned l = 0; l < g.vars[fs[f]].arity; ++l)
					at.push_back(r.term(in, {}, r.chance(70) ? 0 : 1));
				return g.lit(g.app(fs[f], at), grows != turned[f]);
			};
			std::function<tid(const std::vector<vid>&, int)> grow =
				[&](const std::vector<vid>& in, int depth) -> tid {
					if (!depth) return r.chance(60) ? value(in, true) : r.leaf(in);
					const tid a = grow(in, depth - 1), b = grow(in, depth - 1);
					return r.chance(50) ? g.conj(a, b) : g.disj(a, b);
				};
			std::vector<fid> m;
			for (int i = r.roll(1, 2); i > 0; --i) {
				std::vector<vid> V, in{ c };
				for (int j = r.roll(1, w == 2 ? 1 : 2); j > 0; --j) {
					V.push_back(r.element());
					in.push_back(V.back());
				}
				const std::vector<vid> outside = in;
				std::vector<std::pair<bool, vid>> inside;
				for (int j = r.roll(1, 2); j > 0; --j) {
					inside.emplace_back(!inside.empty() && r.chance(30), r.element());
					in.push_back(inside.back().second);
				}
				fid body = g.eq0(g.conj(grow(in, 2), value(loose ? in : outside, false)));
				for (const auto& [all, v] : inside | std::views::reverse)
					body = all ? g.all({ v }, body) : g.ex({ v }, body);
				m.push_back(g.all(V, body));
			}
			for (int i = r.roll(0, 2); i > 0; --i)
				m.push_back(g.eq0(value({ c }, r.chance(50))));
			return g.ex(fs, g.conj(m));
		});
		CHECK(t.st.closure > 200);
		CHECK(t.truths * 20 > t.falses);
		CHECK(t.falses * 20 > t.truths);
	}
	struct closure_case { const char* what; fid phi; bool truth; };
	void check_closure(ir& g, vid f, unsigned w, std::initializer_list<closure_case> questions,
		bool by_turns = false)
	{
		for (const auto& q : questions) {
			INFO(q.what, ", ", g.vars[f].arity, " arguments, W=", w, ": ", g.str(q.phi));
			eliminator e(g, only({ &opt::closure }));
			CHECK(e.eliminate_all(g.ex({ f }, q.phi)) == (q.truth ? g.T() : g.F()));
			CHECK(e.st.closure == 1);
			if (by_turns) CHECK(e.st.turned == 1);
		}
	}
	TEST_CASE("values that follow from each other, of many arguments") {
		// A step of x is x + 1 or x with its digits turned round. From 1, 0, .., 0 turning
		// reaches 0, .., 0, 1, and 0, .., 0 and 1, .., 1 stay; adding one goes round
		// through all 2^k tuples.
		for (unsigned k : { 3u, 8u, 12u }) for (unsigned w : { 1u, 2u }) {
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", k);
			std::vector<vid> xs;
			std::vector<tid> x, plus, round, other;
			tid carry = g.one();
			for (unsigned i = 0; i < k; ++i) {
				xs.push_back(g.new_var("x" + std::to_string(i)));
				x.push_back(g.var(xs.back()));
				plus.push_back(g.xr(x[i], carry));
				carry = g.conj(carry, x[i]);
				other.push_back(g.neg(x[i]));
			}
			for (unsigned i = 0; i < k; ++i) round.push_back(x[(i + k - 1) % k]);
			const std::vector<tid> none(k, g.zero()), all(k, g.one());
			std::vector<tid> first = none, last = none;
			first.front() = last.back() = g.one();
			auto at = [&](const std::vector<tid>& t) { return g.app(f, t); };
			auto is = [&](const std::vector<tid>& t, bool b) {
				return g.eq0(g.lit(at(t), !b)); };
			auto below = [&](const std::vector<tid>& to) {
				return g.all(xs, g.eq0(g.conj(at(x), g.neg(at(to))))); };
			auto equal = [&](const std::vector<tid>& to, bool same) {
				return g.all(xs, g.eq0(g.xr(at(x), g.lit(at(to), same)))); };
			const fid apart = g.all(xs, g.eq0(g.conj(at(x), at(other))));
			const fid cover = g.all(xs, g.eq0(g.conj(g.neg(at(x)), g.neg(at(other)))));
			check_closure(g, f, w, {
				{ "closed under turning, from 1 0 .. 0 and without 0 .. 0 1",
					g.conj({ is(first, true), is(last, false), below(round) }), false },
				{ "closed under turning, from 0 and without 1 .. 1",
					g.conj({ is(none, true), is(all, false), below(round) }), true },
				{ "closed under adding one, from 0 and without 1 .. 1",
					g.conj({ is(none, true), is(all, false), below(plus) }), false },
				{ "the same along the turning, but not at 1 0 .. 0 and 0 .. 0 1",
					g.conj({ is(first, true), is(last, false), equal(round, true) }), false },
				{ "two colours along adding one", equal(plus, false), true },
				{ "two colours along the turning, which keeps 0", equal(round, false), false },
				{ "never at x and x'", g.conj(is(none, true), apart), true },
				{ "at just one of x and x'",
					g.conj({ is(none, true), is(all, true), apart, cover }), false }
			});
		}
	}
	TEST_CASE("test closure again after one or two openings") {
		for (unsigned n : { 1u, 2u }) for (bool clash : { false, true }) {
			mask_constants c(2);
			ir g(c);
			const vid f = g.new_fn("f", n + 1), z = g.new_var("z");
			vids xs{ z };
			std::vector<tid> args, pinned(n, g.zero());
			tid mask = g.one();
			for (unsigned i = 0; i < n; ++i) {
				xs.push_back(g.new_var("x"));
				args.push_back(g.var(xs.back()));
				mask = g.conj(mask, g.neg(args.back()));
			}
			args.push_back(g.var(z));
			pinned.push_back(g.var(z));
			const tid a = g.app(f, args), b = g.app(f, pinned);
			args.back() = g.neg(g.var(z));
			const tid opposite = g.app(f, args);
			// On the pinned slice a & b becomes a. Else the two
			// opposite values must differ by the same amount both ways.
			const tid lhs = g.xr(g.xr(a, opposite), g.conj(mask, g.conj(a, b)));
			const fid phi = g.all(xs, g.eq(lhs, clash ? g.var(z) : g.one()));
			eliminator e(g, only({ &opt::closure, &opt::open }));
			CHECK(e.ex_block({ f }, phi) == (clash ? g.F() : g.T()));
			CHECK(e.st.opened == n);
			CHECK(e.st.closure == 1);
			CHECK(e.st.coefficients == 0);
		}
	}

	TEST_CASE("a tied opening removes a mask before splitting the other address") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 2), z = g.new_var("z"), x = g.new_var("x");
		const tid a = g.app(f, { g.var(x), g.var(z) });
		const tid b = g.app(f, { g.var(x), g.zero() });
		const tid d = g.app(f, { g.zero(), g.var(z) });
		const tid product = g.conj(g.neg(g.var(x)), g.conj(a, d));
		const fid phi = g.all({ z, x }, g.eq(g.xr(a, b), product));
		eliminator e(g, only({ &opt::closure, &opt::open }));
		CHECK(e.ex_block({ f }, phi) == g.T()); // f = 0
		CHECK(e.st.opened == 1);
		CHECK(e.st.closure == 1);
	}

	TEST_CASE("a failed closure trial belongs to the node and the heads") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 2), h = g.new_fn("h", 1), x = g.new_var("x");
		const tid t = g.app(f, { g.var(x), g.app(h, { g.zero() }) });
		const fid phi = g.all({ x }, g.eq0(t));
		eliminator e(g, only({ &opt::closure }));
		// Nested for f and h together. With h free, f = 0 works.
		const auto trial = std::ranges::find_if(eliminator::rules(),
			[](const auto& r) { return std::string_view(r.name) == "closure"; });
		REQUIRE(trial != eliminator::rules().end());
		quantified q{ { f, h }, phi };
		CHECK((e.*trial->apply)(q) == after::next);
		const size_t names = g.vars.size();
		CHECK((e.*trial->apply)(q) == after::next);
		CHECK(g.vars.size() == names);
		q.F.erase(h);
		CHECK((e.*trial->apply)(q) == after::done);
		CHECK(q.phi == g.T());
	}

	TEST_CASE("turns decide rotations before opening and keep a free condition") {
		for (unsigned n : { 5u, 13u, 21u }) {
			mask_constants c(2);
			ir g(c);
			const vid f = g.new_fn("f", n);
			vids X;
			for (unsigned j = 0; j < n; ++j) X.push_back(g.new_var("x"));
			auto args = each(X, [&](vid v) { return g.var(v); });
			const tid x = args[0];
			tid sum = g.zero();
			for (unsigned j = 0; j < 3; ++j) {
				sum = g.xr(sum, g.app(f, args));
				std::rotate(args.begin(), args.begin() + 1, args.end());
			}
			// Solve the n equations at the singleton inputs (turned.py).
			// A solution there extends by linearity.
			check_closure(g, f, 2, { { "three consecutive turns",
				g.all(X, g.eq(sum, x)), n % 3 != 0 } }, true);
			if (n != 21) continue;
			const tid p = g.var(g.new_var("p"));
			eliminator e(g, only({ &opt::closure }));
			CHECK(e.ex_block({ f }, g.all(X, g.eq(sum, g.conj(p, x)))) == g.eq0(p));
			CHECK(e.st.turned == 1);
			CHECK(e.st.coefficients == 0);
		}
	}

	TEST_CASE("turns need every power of two in the order") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 4);
		const vids X{ g.new_var("x"), g.new_var("y"), g.new_var("z"), g.new_var("w") };
		const auto a = each(X, [&](vid v) { return g.var(v); });
		const tid diff = g.xr(g.app(f, a), g.app(f, { a[1], a[2], a[3], a[0] }));
		check_closure(g, f, 2, {
			{ "fixed corner", g.all(X, g.eq(diff, g.one())), false },
			{ "two visits cancel only on the long walk",
				g.all(X, g.eq(diff, g.minterm(a, 5))), false },
			{ "first projection", g.all(X, g.eq(diff, g.xr(a[0], a[1]))), true }
		}, true);
	}

	TEST_CASE("a printable projection keeps its rule and turns respect the closure switch") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 3), p = g.new_var("p");
		const vids X{ g.new_var("x"), g.new_var("y"), g.new_var("z") };
		const tid a = g.var(X[0]), b = g.var(X[1]), z = g.var(X[2]);
		const tid sum = g.xr(g.app(f, { a, b, z }), g.xr(
			g.app(f, { b, z, a }), g.app(f, { z, a, b })));
		// The sum is invariant under rotation. Off p the zero function works.
		const fid open = g.all(X, g.eq(sum, g.conj(a, g.var(p))));
		eliminator e(g, only({ &opt::closure }));
		CHECK(e.ex_block({ f }, open) == g.eq0(g.var(p)));
		CHECK(e.st.closure == 1);
		CHECK(e.st.turned == 0);
		const fid closed = g.all(X, g.eq(sum, a));
		CHECK(e.ex_block({ f }, closed) == g.F());
		CHECK(e.st.turned == 1);
		eliminator off(g, only());
		REQUIRE(off.ex_block({ f }, closed));
		CHECK(off.st.turned == 0);
		CHECK(off.st.coefficients == 1);
	}

	TEST_CASE("signed turns agree with enumeration of every function table") {
		const auto t = run("signed turns", 160, 1229, only({ &opt::closure }),
			[](ir& g, generator& r, unsigned w) {
				const unsigned n = w == 1 ? 3 : 2;
				const vid f = r.function(n);
				vids X;
				for (unsigned i = 0; i < n; ++i) X.push_back(r.element());
				const auto start = each(X, [&](vid v) { return g.lit(g.var(v), r.chance(50)); });
				auto at = start;
				const bool flip = r.chance(50);
				tid sum = g.zero();
				unsigned step = 0;
				do {
					if (step < 2 || r.chance(50)) sum = g.xr(sum, g.app(f, at));
					std::rotate(at.begin(), at.begin() + 1, at.end());
					if (flip) at.back() = g.neg(at.back());
					++step;
				} while (at != start);
				return g.ex({ f }, g.all(X, g.eq(sum, r.term(X, {}, 2))));
			});
		CHECK(t.same == 160 * rounds());
		CHECK(t.st.turned == t.same);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
	}

	TEST_CASE("turns can generate one group without a generating pair of calls") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 10);
		vids X;
		for (unsigned j = 0; j < 10; ++j) X.push_back(g.new_var("x"));
		const auto a = each(X, [&](vid v) { return g.var(v); });
		tid sum = g.app(f, a);
		// Independent cycles of lengths 2,3,5 generate C30.
		// Any two addresses differ on at most two of the cycles.
		unsigned first = 0;
		for (unsigned length : { 2u, 3u, 5u }) {
			auto b = a;
			std::rotate(b.begin() + first, b.begin() + first + 1, b.begin() + first + length);
			sum = g.xr(sum, g.app(f, b));
			first += length;
		}
		check_closure(g, f, 2, {
			{ "first projection", g.all(X, g.eq(sum, g.xr(a[0], a[1]))), true },
			{ "at zero all four cancel", g.all(X, g.eq(sum, g.one())), false }
		}, true);
	}

	TEST_CASE("only an invertible sum fixes a function in other conjuncts") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 2), x = g.new_var("x"), y = g.new_var("y");
		const tid a = g.var(x), b = g.var(y), id = g.app(f, { a, b });
		const tid s = g.app(f, { b, g.neg(a) }), t = g.app(f, { g.neg(a), g.neg(b) });
		// The second projection gives y ^ x' ^ y' = x.
		const fid unit = g.all({ x, y }, g.eq(g.xr(id, g.xr(s, t)), a));
		const tid at = g.app(f, { g.zero(), g.one() });
		for (bool zero : { true, false }) {
			eliminator e(g, only({ &opt::closure, &opt::pinned }));
			const fid phi = g.conj(unit, g.eq(at, zero ? g.zero() : g.one()));
			CHECK(e.ex_block({ f }, phi) == (zero ? g.F() : g.T()));
			CHECK(e.st.turned == 1);
		}
		const fid swap = g.all({ x, y }, g.eq(g.xr(id, g.app(f, { b, a })), g.xr(a, b)));
		eliminator e(g, only({ &opt::closure, &opt::pinned }));
		CHECK(e.ex_block({ f }, g.conj(swap, g.eq0(at))) == g.T()); // first projection
		CHECK(e.st.turned == 0);
		const auto solution = e.solve_for(f, swap, {});
		REQUIRE(solution);
		substitution sub;
		sub.vars[solution->args[0]] = b;
		sub.vars[solution->args[1]] = a;
		const tid ba = e.op.replaced(solution->term, sub);
		sub.vars[solution->args[0]] = a;
		sub.vars[solution->args[1]] = b;
		const tid ab = e.op.replaced(solution->term, sub);
		CHECK(e.op.surely_zero(g.xr(g.xr(ab, ba), g.xr(a, b))));
	}

	/// A function of n places, its bound tuple, and the calls that the cases below make.
	struct wide {
		wide(ir& g, unsigned n) : g(g), f(g.new_fn("f", n)), none(n, g.zero()), all(n, g.one()) {
			for (unsigned j = 0; j < n; ++j) X.push_back(g.new_var("x" + std::to_string(j)));
			x = each(X, [&](vid v) { return g.var(v); });
		}
		ir& g;
		vid f;
		vids X{};
		std::vector<tid> x{}, none, all;

		vids names(const std::string& name) {
			return each(X, [&](vid v) { return g.new_var(name + g.vars[v].name); }); }
		std::vector<tid> values(const vids& V) {
			return each(V, [&](vid v) { return g.var(v); }); }
		tid at(const std::vector<tid>& to) { return g.app(f, to); }
		/// f at x with the place `from` complemented, and each `step` further.
		tid flipped(size_t from, size_t step) {
			auto to = x;
			for (size_t j = from; j < to.size(); j += step) to[j] = g.neg(to[j]);
			return at(to);
		}
		tid turned(bool flip = false) {
			auto to = x;
			std::rotate(to.begin(), to.begin() + 1, to.end());
			if (flip) to.back() = g.neg(to.back());
			return at(to);
		}
		fid same(tid a, tid b) { return g.all(X, g.eq(a, b)); }
		fid is(const std::vector<tid>& to, bool b) { return g.eq0(g.lit(at(to), !b)); }
		/// f(x) <= f(x | y), or with y at the first place only
		fid grows(bool first = false) {
			vids V = X;
			auto more = x;
			for (size_t j = 0; j < (first ? size_t{ 1 } : x.size()); ++j)
				more[j] = g.disj(x[j], g.var(V.emplace_back(g.new_var("y"))));
			return g.all(V, g.eq0(g.conj(at(x), g.neg(at(more)))));
		}
		/// 1 at the place j and 0 elsewhere.
		std::vector<tid> unit(size_t j) {
			auto to = none;
			to[j] = g.one();
			return to;
		}
	};
	/// `ex f phi` by all rules, which must take no coefficients.
	fid asked(ir& g, vid f, fid phi, size_t stats::* taken) {
		eliminator e(g);
		const fid r = e.eliminate_all(g.ex({ f }, phi));
		CHECK(e.st.*taken == 1);
		CHECK(e.st.coefficients == 0);
		CHECK(e.st.failed == 0);
		return r;
	}
	/// Do the equations of phi hold for the function that `solve_for` gives?
	bool solves(ir& g, vid f, fid phi) {
		eliminator e(g);
		const auto d = e.solve_for(f, phi, {});
		if (!d || d->rest != g.T()) return false;
		auto written = once<tid>([&](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			if (n.k != tk::app) return g.over(t, self);
			substitution to;
			for (size_t l = 0; l < n.ch.size(); ++l) to.vars[d->args[l]] = self(n.ch[l]);
			return e.op.replaced(d->term, to);
		});
		bool holds = true;
		g.visit(phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (n.is_atom()) holds = holds && n.k == fk::eq0 && e.op.surely_zero(written(n.a));
			return holds;
		});
		return holds;
	}
	/// Is phi, which has the shape in part only, left to the other rules?
	void left_alone(ir& g, unsigned w, fid phi, bool opt::* on, size_t stats::* taken) {
		elimination_stats st;
		INFO(g.str(phi));
		CHECK(check(g, w, phi, only({ on }), st) == verdict::same);
		CHECK(st.*taken == 0);
	}

	TEST_CASE("an odd number of calls moved by offsets defines the function") {
		const auto t = run("odd sums", 300, 151, only({ &opt::pinned }),
			[](ir& g, generator& r, unsigned w) {
				const unsigned k = w == 2 ? 1 : static_cast<unsigned>(r.roll(1, 2));
				const vid p = r.element(), f = r.function(k);
				vids X;
				for (unsigned j = 0; j < k; ++j) X.push_back(r.element());
				tid sum = g.zero();
				for (int i = 2 * r.roll(0, 2) + 1; i > 0; --i)
					sum = g.xr(sum, g.app(f, each(X, [&](vid v) {
						return g.xr(g.var(v), r.term({ p }, {}, 1)); })));
				vids in = X;
				in.push_back(p);
				const fid equation = g.all(X, g.eq(sum, r.term(in, {}, 2)));
				return g.ex({ f }, g.conj(equation, r.formula({ p }, { f }, 1, w == 2 ? 1 : 2)));
			});
		CHECK(t.st.pinned > 100);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
		for (unsigned n : { 4u, 14u, 22u }) {
			INFO(n, " places");
			mask_constants c(2);
			ir g(c);
			wide h(g, n);
			// One of the three calls complements x0, so f = x0' and no other.
			const fid sum = h.same(g.xr(h.at(h.x), g.xr(h.flipped(0, 2), h.flipped(1, 2))), h.x[0]);
			for (bool b : { false, true }) CHECK(asked(g, h.f, g.conj(sum, h.is(h.none, b)),
				&stats::pinned) == (b ? g.T() : g.F()));
			CHECK(solves(g, h.f, sum));
			// offsets without a known value
			auto by = [&](std::vector<tid> to) {
				for (size_t j = 0; j < n; ++j) to[j] = g.xr(to[j], h.x[j]);
				return h.at(to);
			};
			const tid a = by(h.values(h.names("a"))), b = by(h.values(h.names("b")));
			// (a small table is printed from its diagrams)
			CHECK(asked(g, h.f, h.same(g.xr(h.at(h.x), g.xr(a, b)), h.x[0]),
				n > 8 ? &stats::pinned : &stats::closure) == g.T());
			// Only two places move, and no other one is in the equation.
			CHECK(asked(g, h.f, h.same(g.xr(h.at(h.x), g.xr(h.flipped(0, n), h.flipped(1, n))),
				h.x[0]), &stats::pinned) == g.T());
		}
		mask_constants c(1);
		ir g(c);
		wide h(g, 2);
		// one call has the places exchanged, one the same variable twice
		for (tid other : { h.turned(), h.at({ h.x[0], h.x[0] }) }) left_alone(g, 1, g.ex({ h.f },
			h.same(g.xr(h.at(h.x), g.xr(other, h.flipped(0, 2))), h.x[0])),
			&opt::pinned, &stats::pinned);
	}

	TEST_CASE("sums of an even number of calls moved by complements") {
		const auto t = run("offsets", 400, 1181, only({ &opt::closure }),
			[](ir& g, generator& r, unsigned w) {
				const unsigned n = w == 1 ? 3 : 2;
				const vid p = r.element();
				wide h(g, n);
				ops op(g);
				vids in = h.X;
				in.push_back(p);
				// the sums and values of one function u, and now and then others
				const tid u = r.term(in, {}, 2);
				const bool fit = r.chance(65);
				auto value = [&](const std::vector<tid>& to) {
					substitution s;
					for (unsigned j = 0; j < n; ++j) s.vars[h.X[j]] = to[j];
					return op.replaced(u, s);
				};
				std::vector<fid> m;
				for (int i = r.roll(1, 3); i > 0; --i) {
					const int most = (1 << n) - 1, first = r.roll(0, most), c = r.roll(1, most);
					std::vector<int> calls{ first, first ^ c };
					if (r.chance(30)) for (int d = r.roll(1, most), j = 0; j < 2; ++j)
						calls.push_back(calls[static_cast<size_t>(j)] ^ d);
					tid sum = g.zero(), is = g.zero();
					for (int s : calls) {
						auto to = h.x;
						for (unsigned j = 0; j < n; ++j) if ((s >> j) & 1) to[j] = g.neg(to[j]);
						sum = g.xr(sum, h.at(to));
						is = g.xr(is, value(to));
					}
					m.push_back(h.same(sum, fit ? is : r.term(in, {}, 1)));
				}
				for (int i = r.roll(0, 2); i > 0; --i) {
					const auto to = each(h.X, [&](vid) { return r.leaf({ p }); });
					m.push_back(g.eq(h.at(to), fit && r.chance(70) ? value(to) : r.leaf({ p })));
				}
				return g.all({ p }, g.ex({ h.f }, g.conj(m)));
			});
		CHECK(t.st.offsets > 80);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
		for (unsigned n : { 4u, 10u, 18u, 22u }) {
			INFO(n, " places");
			mask_constants c(2);
			ir g(c);
			wide h(g, n);
			const tid sum = g.xr(g.xr(h.at(h.x), h.flipped(0, 2)),
				g.xr(h.flipped(1, 2), h.flipped(0, 1)));
			// Both moves complement x0 and x2 together or neither.
			CHECK(asked(g, h.f, h.same(sum, h.x[0]), &stats::offsets) == g.F());
			CHECK(asked(g, h.f, h.same(sum, g.xr(h.x[0], h.x[2])), &stats::offsets) == g.T());
			CHECK(solves(g, h.f, h.same(sum, g.xr(h.x[0], h.x[2]))));
			// Only two places move, and no other one is in the equation.
			auto both = h.x;
			for (size_t j : { 0u, 1u }) both[j] = g.neg(both[j]);
			const tid less = g.xr(g.xr(h.at(h.x), h.flipped(0, n)),
				g.xr(h.flipped(1, n), h.at(both)));
			CHECK(asked(g, h.f, h.same(less, h.x[0]), &stats::offsets) == g.F());
			CHECK(asked(g, h.f, h.same(less, g.one()), &stats::offsets) == g.T());
		}
		mask_constants c(1);
		ir g(c);
		wide h(g, 1);
		// The right side holds another function, whose value at 1 is 0. The sum gives it
		// the value f(0) ^ f(1) at 0 and 0 at 1, and it has to be the same at both.
		const vid k = g.new_fn("k", 1), a = g.new_var("a");
		const fid sum = h.same(g.xr(h.at(h.x), h.flipped(0, 1)),
			g.conj(g.app(k, h.x), g.app(k, { g.conj(h.x[0], g.var(a)) })));
		for (bool b : { true, false }) {
			elimination_stats st;
			size_t truths = 0;
			CHECK(check(g, 1, g.all({ a }, g.ex({ h.f, k }, g.conj({ sum, h.is(h.all, true),
				h.is(h.none, b), g.eq0(g.app(k, h.all)) }))), only({ &opt::closure }), st, &truths)
				== verdict::same);
			CHECK(st.offsets == 1);
			CHECK(truths == (b ? 1u : 0u));
		}
	}

	TEST_CASE("a function from its differences, of many places") {
		for (unsigned n : { 4u, 8u, 16u, 20u }) for (bool no_atoms : { false, true }) {
			INFO(n, " places, atomless: ", no_atoms);
			mask_constants c(2, false, no_atoms);
			ir g(c);
			wide h(g, n);
			const unsigned k = n / 2;
			// f(x) changes by x_(j+k) with x_j: f is the sum of the products x_j & x_(j+k).
			auto differences = [&](unsigned but, tid is) {
				std::vector<fid> m;
				for (unsigned j = 0; j < n; ++j) m.push_back(h.same(
					g.xr(h.flipped(j, n), h.at(h.x)), j == but ? is : h.x[(j + k) % n]));
				return g.conj(m);
			};
			auto ask = [&](fid phi) { return asked(g, h.f, phi, &stats::offsets); };
			const fid all = differences(n, g.zero());
			CHECK(ask(all) == g.T());
			CHECK(solves(g, h.f, all));
			// the mixed differences do not agree, and one changes with its own place
			CHECK(ask(differences(k, h.x[1])) == g.F());
			CHECK(ask(differences(0, h.x[0])) == g.F());
			// from 0 to 1 the k products appear
			for (bool b : { false, true }) CHECK(ask(g.conj({ all, h.is(h.none, false),
				h.is(h.all, b) })) == (b == (k % 2 == 1) ? g.T() : g.F()));
			const vid p = g.new_var("p");
			const fid r = asked(g, h.f, differences(0, g.conj(g.var(p), h.x[k])),
				n > 8 ? &stats::offsets : &stats::closure);
			auto o = with_env({ g, 2 });
			for (uint32_t v = 0; v < 4; ++v) {
				o.env[p].assign(1, v);
				CHECK(o.eval(r) == (v == 3));
			}
		}
		mask_constants c(1);
		ir g(c);
		wide h(g, 3);
		// beside a difference, f is the same when all places turn
		left_alone(g, 1, g.ex({ h.f }, g.conj(h.same(g.xr(h.flipped(0, 3), h.at(h.x)), h.x[1]),
			h.same(h.at(h.x), h.turned()))), &opt::closure, &stats::offsets);
	}

	TEST_CASE("values at points under clauses that one permutation carries along") {
		const auto t = run("orbits", 500, 5183, only({ &opt::closure }),
			[](ir& g, generator& r, unsigned w) {
				const unsigned n = w == 2 ? 1 : 3;
				const vid f = r.function(n), p = r.element(), q = r.element();
				std::vector<size_t> to{ 0, 1, 2 };
				to.resize(n);
				if (r.chance(50)) std::rotate(to.begin(), to.begin() + 1, to.end());
				if (r.chance(40)) std::swap(to.front(), to.back());
				std::vector<bool> flip;
				for (unsigned j = 0; j < n; ++j) flip.push_back(r.chance(25));
				std::vector<fid> m;
				for (int i = r.roll(1, 3); i > 0; --i) {
					vids V;
					for (unsigned j = 0; j < n; ++j) V.push_back(r.element());
					const auto x = each(V, [&](vid v) { return g.var(v); });
					auto y = x;
					for (int k = r.roll(0, 3); k > 0; --k) {
						const auto from = y;
						for (unsigned j = 0; j < n; ++j) y[j] = g.lit(from[to[j]], !flip[j]);
					}
					const int more = r.pick(std::vector<int>{ 0, 40, 100 }), less = r.roll(0, 15);
					auto fresh = [&] { return g.var(V.emplace_back(r.element())); };
					for (tid& a : y) {
						if (r.chance(more)) a = g.disj(a, fresh());
						else if (r.chance(less)) a = r.chance(50) ? g.conj(a, fresh()) : fresh();
					}
					const tid a = g.app(f, x), b = g.app(f, y);
					m.push_back(g.all(V, g.eq0(r.chance(40) ? g.xr(a, b) : g.conj(a, g.neg(b)))));
				}
				for (int i = r.roll(1, 3); i > 0; --i) {
					std::vector<tid> at;
					for (unsigned j = 0; j < n; ++j) at.push_back(r.leaf({ p, q }));
					m.push_back(g.eq(g.app(f, at), r.leaf({ p, q })));
				}
				return g.all({ p, q }, g.ex({ f }, g.conj(m)));
			});
		CHECK(t.st.orbits > 200);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
		mask_constants c(1);
		ir g(c);
		wide h(g, 3);
		// Turning three places and exchanging two of them gives all orders of the three.
		const fid swap = h.same(h.at(h.x), h.at({ h.x[1], h.x[0], h.x[2] }));
		left_alone(g, 1, g.ex({ h.f }, g.conj({ h.same(h.at(h.x), h.turned()), swap,
			h.is(h.unit(0), true), h.is(h.unit(1), false) })), &opt::closure, &stats::orbits);
		// The first two places of x | y, y share y.
		const vid y = g.new_var("y");
		vids V = h.X;
		V.push_back(y);
		left_alone(g, 1, g.ex({ h.f }, g.conj({ g.all(V, g.eq0(g.conj(h.at(h.x), g.neg(h.at(
			{ g.disj(h.x[0], g.var(y)), g.disj(h.x[1], g.var(y)), h.x[2] }))))),
			h.is(h.unit(0), true), h.is(h.all, false) })), &opt::closure, &stats::orbits);
	}

	TEST_CASE("values at points under a turning, of many places") {
		for (unsigned n : { 4u, 5u, 12u, 13u, 20u, 21u }) for (bool no_atoms : { false, true }) {
			INFO(n, " places, atomless: ", no_atoms);
			mask_constants c(2, false, no_atoms);
			ir g(c);
			wide h(g, n);
			const fid round = h.same(h.at(h.x), h.turned()), signs = h.same(h.at(h.x), h.turned(true));
			auto ask = [&](fid phi) { return asked(g, h.f, phi, &stats::orbits); };
			// A turn of a gives a' only if every second place is a complement.
			const vids A = h.names("a");
			const auto a = h.values(A);
			const auto other = each(a, [&](tid t) { return g.neg(t); });
			eliminator e(g);
			CHECK(e.eliminate_all(g.all(A, g.ex({ h.f },
				g.conj({ round, h.is(a, true), h.is(other, false) })))) == (n % 2 ? g.T() : g.F()));
			CHECK(e.st.orbits == 1);
			CHECK(e.st.coefficients == 0);
			CHECK(ask(g.conj({ round, h.is(h.unit(0), true), h.is(h.unit(n - 1), false) })) == g.F());
			CHECK(ask(g.conj({ round, h.is(h.none, true), h.is(h.all, false) })) == g.T());
			// with one complement on the way, 0 turns to 1 and back
			CHECK(ask(g.conj({ signs, h.is(h.none, true), h.is(h.all, false) })) == g.F());
			CHECK(solves(g, h.f, g.conj({ round, h.is(h.unit(0), true), h.is(h.none, false) })));
			// growing at one place is growing at all, if all turn
			const fid ends = g.conj(h.is(h.unit(0), true), h.is(h.all, false));
			CHECK(ask(g.conj(h.grows(true), ends)) == g.T());
			CHECK(ask(g.conj({ h.grows(true), round, ends })) == g.F());
			if (n < 9) continue;
			// values that differ, whatever they are
			auto differ = [&](const std::vector<tid>& s, const std::vector<tid>& t) {
				return ask(g.conj(round, g.ne0(g.xr(h.at(s), h.at(t))))); };
			CHECK(differ(h.none, h.all) == g.T());
			CHECK(differ(h.unit(0), h.unit(n - 1)) == g.F());
		}
	}

	TEST_CASE("a monotone function through given values, of many places") {
		for (unsigned n : { 2u, 4u, 8u, 12u }) for (bool no_atoms : { false, true }) {
			INFO(n, " places and points, atomless: ", no_atoms);
			mask_constants c(2, false, no_atoms);
			ir g(c);
			wide h(g, n);
			// The first projection has the values of the first places. Their complements
			// fall where two points grow.
			for (bool opposite : { false, true }) {
				vids all;
				std::vector<fid> m{ h.grows() };
				for (unsigned i = 0; i < n; ++i) {
					const vids A = h.names("a");
					all.insert(all.end(), A.begin(), A.end());
					const auto a = h.values(A);
					m.push_back(g.eq(h.at(a), g.lit(a[0], !opposite)));
				}
				eliminator e(g);
				CHECK(e.eliminate_all(g.all(all, g.ex({ h.f }, g.conj(m))))
					== (opposite ? g.F() : g.T()));
				CHECK(e.st.orbits == 1);
				CHECK(e.st.coefficients == 0);
			}
			CHECK(solves(g, h.f, g.conj({ h.grows(), h.is(h.unit(0), true), h.is(h.unit(1), false) })));
			CHECK(asked(g, h.f, g.conj({ h.grows(), h.is(h.unit(0), true), h.is(h.unit(0), false) }),
				&stats::orbits) == g.F());
			// 1 at a and 0 at b: in every part of the algebra some place has to fall
			const vids A = h.names("a"), B = h.names("b");
			const fid r = asked(g, h.f, g.conj({ h.grows(), h.is(h.values(A), true),
				h.is(h.values(B), false) }), n > 8 ? &stats::orbits : &stats::closure);
			auto o = with_env({ g, 2 });
			generator draw(g, 3, n);
			for (int i = 0; i < 200; ++i) {
				uint32_t falls = 0;
				for (unsigned j = 0; j < n; ++j) {
					const auto a = static_cast<uint32_t>(draw.roll(0, 3) & draw.roll(0, 3)),
						b = static_cast<uint32_t>(draw.roll(0, 3) | draw.roll(0, 3));
					o.env[A[j]].assign(1, a);
					o.env[B[j]].assign(1, b);
					falls |= a & ~b;
				}
				CHECK(o.eval(r) == (falls == 3));
			}
			REQUIRE(!o.gave_up);
		}
	}

	TEST_CASE("independent flips and a repeated place stay with general closure") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 2), x = g.new_var("x"), y = g.new_var("y");
		const tid a = g.var(x), b = g.var(y), id = g.app(f, { a, b });
		const tid s = g.app(f, { g.neg(a), b }), t = g.app(f, { a, g.neg(b) });
		eliminator e(g, only({ &opt::closure }));
		// f=x' and f=x' & y respectively.
		CHECK(e.ex_block({ f }, g.all({ x, y }, g.eq(g.xr(id, g.xr(s, t)), a))) == g.T());
		CHECK(e.ex_block({ f }, g.all({ x, y }, g.eq(g.xr(id, g.app(f, { b, b })),
			g.conj(g.neg(a), b)))) == g.T());
		CHECK(e.st.turned == 0);
		CHECK(e.st.closure == 2);
	}

	TEST_CASE("sums on independent slices leave just the condition on the parameter") {
		// x1 = 0 and all other x = 1 force p = 0. Then the zero function works.
		// Ask closure itself beyond the corner limit, with twelve free arguments.
		for (unsigned w : { 1u, 2u }) {
			mask_constants c(w);
			ir g(c);
			ops op(g);
			constexpr unsigned k = 21, r = 12;
			const vid f = g.new_fn("f", k + r + 2);
			vids X;
			for (unsigned i = 0; i < k; ++i) X.push_back(g.new_var("x"));
			std::vector<tid> args = each(X, [&](vid v) { return g.var(v); });
			for (unsigned i = 0; i < r; ++i) args.push_back(g.var(g.new_var("p")));
			auto at = [&](tid a, tid b) {
				auto to = args;
				to.insert(to.end(), { a, b });
				return g.app(f, std::move(to)); };
			const tid u = at(g.zero(), g.zero()), v = at(g.zero(), g.one()),
				t = at(g.one(), g.zero()), p = args[k];
			const tid lhs = g.conj(args[0], g.xr(u, g.xr(v, t)));
			tid rhs = g.conj(p, g.neg(args[0]));
			for (unsigned j = 1; j < k; ++j) rhs = g.conj(rhs, args[j]);
			const fid phi = g.all(X, g.eq(lhs, rhs));
			const auto answer = closure_solver(g, op, { f }, 100000).run(phi);
			REQUIRE(answer.has_value());
			CHECK(*answer == g.eq0(p));
		}
	}
	TEST_CASE("sums with common places and with calls that meet") {
		auto o = only({ &opt::closure });
		// Each bit of x has its own three entries unless a call shares its
		// row with another corner or a prescribed value. Enumerate the tables.
		const auto t = run("sums", 80, 83, o, [](ir& g, generator& r, unsigned) {
			const vid x = r.element(), p = r.element(), f = r.function(2), h = r.function(1);
			const tid a = g.var(x), b = g.var(p);
			const tid u = g.app(f, { a, g.zero() }), v = g.app(f, { a, g.one() }),
				z = g.app(h, { r.chance(75) ? a : b });
			const tid sum = g.xr(u, g.xr(v, z));
			const tid mask = r.chance(50) ? g.lit(a, r.chance(50)) : b;
			fid phi = g.all({ x }, g.eq(g.conj(mask, sum), g.lit(b, r.chance(50))));
			if (r.chance(40)) phi = g.conj(phi, g.eq0(g.app(f, { b, b })));
			return g.ex({ f, h }, phi);
		});
		CHECK(t.same == 80 * rounds());
		CHECK(t.st.closure > 0);
		CHECK(t.truths > 0);
		CHECK(t.falses > 0);
	}
	TEST_CASE("sums of values") {
		// f(x ^ y) = f(x) ^ f(y): f is x1, or any sum of arguments, and no other function
		for (unsigned k : { 3u, 6u }) for (unsigned w : { 1u, 2u }) {
			mask_constants c(w);
			ir g(c);
			const vid f = g.new_fn("f", k);
			std::vector<vid> V;
			std::vector<tid> x, y, both;
			for (unsigned i = 0; i < k; ++i) for (auto* t : { &x, &y }) {
				V.push_back(g.new_var("x"));
				t->push_back(g.var(V.back()));
			}
			for (unsigned i = 0; i < k; ++i) both.push_back(g.xr(x[i], y[i]));
			const std::vector<tid> none(k, g.zero()), all(k, g.one());
			std::vector<tid> first = none, others = all;
			first.front() = g.one();
			others.front() = g.zero();
			auto at = [&](const std::vector<tid>& t) { return g.app(f, t); };
			auto is = [&](const std::vector<tid>& t, bool b) {
				return g.eq0(g.lit(at(t), !b)); };
			const tid sum = g.xr(at(both), g.xr(at(x), at(y)));
			const fid additive = g.all(V, g.eq0(sum)), odd = g.all(V, g.eq0(g.neg(sum)));
			check_closure(g, f, w, {
				{ "f = x1", g.conj(additive, is(first, true)), true },
				{ "f(0) = f(0) ^ f(0)", g.conj(additive, is(none, true)), false },
				{ "1 ^ 1 is not 1", g.conj({ additive, is(first, true), is(others, true),
					is(all, true) }), false },
				{ "f = x1'", g.conj(odd, is(first, false)), true },
				{ "f(0) = 1 where each sum is 1", g.conj(odd, is(none, false)), false }
			});
		}
	}
	TEST_CASE("values that follow from each other: past the limit there is no answer") {
		// ex f (f(2) = 0 && ex x (1 & f(y | x)) != 0) over two bits: true for every y
		size_t used = 0;
		for (size_t limit = 1; limit <= 120; ++limit) {
			mask_constants c(2);
			ir g(c);
			const vid f = g.new_fn("f", 1), y = g.new_var("y"), x = g.new_var("x");
			const tid at = g.app(f, { g.disj(g.var(y), g.var(x)) });
			const fid phi = g.ex({ f }, g.conj(g.eq0(g.app(f, { g.cst(2) })),
				g.ex({ x }, g.ne0(g.conj(g.cst(1), at)))));
			auto o = only({ &opt::closure });
			o.closure_nodes = limit;
			elimination_stats st;
			size_t truths = 0;
			INFO("limit ", limit);
			CHECK(check(g, 2, phi, o, st, &truths) == verdict::same);
			CHECK(truths == 4);
			used += st.closure;
		}
		CHECK(used > 0);
		CHECK(used < 120);
	}
	TEST_CASE("a table changed at one place, of many arguments") {
		// u is f, but w at the place a, and f(x) & p = 0 everywhere. So u(x) & p != 0 at
		// some x for some f and u iff w & p != 0. All rules, on ex f u.
		for (unsigned k : { 3u, 8u, 16u }) for (bool no_atoms : { false, true })
			for (bool bounded : { false, true })
		{
			mask_constants c(2, false, no_atoms);
			ir g(c);
			const vid f = g.new_fn("f", k), u = g.new_fn("u", k);
			const vid w = g.new_var("w"), p = g.new_var("p");
			std::vector<vid> as, xs[3];
			std::vector<tid> x[3];
			tid here = g.one();
			for (unsigned i = 0; i < k; ++i) {
				as.push_back(g.new_var("a" + std::to_string(i)));
				for (unsigned j = 0; j < 3; ++j) {
					xs[j].push_back(g.fresh("x"));
					x[j].push_back(g.var(xs[j].back()));
				}
				here = g.conj(here, g.neg(g.xr(x[0][i], g.var(as[i]))));
			}
			std::vector<fid> m{
				g.all(xs[0], g.eq0(g.xr(g.app(u, x[0]), g.disj(g.conj(here, g.var(w)),
					g.conj(g.neg(here), g.app(f, x[0])))))),
				g.all(xs[1], g.eq0(g.conj(g.app(f, x[1]), g.var(p)))),
				g.ex(xs[2], g.ne0(g.conj(g.app(u, x[2]), g.var(p)))) };
			if (bounded) m.push_back(g.eq0(g.conj(g.var(w), g.var(p))));
			eliminator e(g);
			fid r = e.eliminate_all(g.ex({ f, u }, g.conj(m)));
			REQUIRE(e.st.failed == 0);
			CHECK(e.st.coefficients == 0);
			// the elements stay over an atomless algebra: too many for the oracle
			if (no_atoms) r = horn_eliminator(g, e.op).run(r);
			auto o = with_env({ g, 2 });
			for (uint32_t v = 0; v < 64; ++v) {
				o.env[w].assign(1, v & 3);
				o.env[p].assign(1, (v >> 2) & 3);
				for (unsigned i = 0; i < k; ++i)
					o.env[as[i]].assign(1, ((v >> 4) * (i + 1)) & 3);
				INFO(k, " arguments, value ", v, ", w & p = 0 is said: ", bounded);
				CHECK(o.eval(r) == (!bounded && (v & (v >> 2) & 3)));
			}
			REQUIRE(!o.gave_up);
		}
	}
	TEST_CASE("the places from which a game is won") {
		// A heap of n < 2^k stones; a move takes one to three, and who takes the last
		// one wins. f holds the heaps from which the one to move can force that: some
		// take b leaves only heaps in f, whatever the other takes. Is there such an f
		// without the heap s? The lost heaps are the multiples of four.
		for (unsigned k : { 3u, 8u }) {
			mask_constants c(1);
			ir g(c);
			const vid f = g.new_fn("f", k);
			std::vector<vid> free, V, W;
			std::vector<tid> heap, start, mine, yours;
			for (unsigned i = 0; i < k; ++i) {
				free.push_back(g.new_var("s" + std::to_string(i)));
				start.push_back(g.var(free.back()));
				V.push_back(g.new_var("n" + std::to_string(i)));
				heap.push_back(g.var(V.back()));
			}
			for (unsigned i = 0; i < 2; ++i) {
				V.push_back(g.new_var("b" + std::to_string(i)));
				mine.push_back(g.var(V.back()));
				W.push_back(g.new_var("c" + std::to_string(i)));
				yours.push_back(g.var(W.back()));
			}
			// what stays of a heap, and whether it holds too few stones
			auto take = [&](const std::vector<tid>& a, const std::vector<tid>& b) {
				std::vector<tid> left;
				tid borrow = g.zero();
				for (unsigned i = 0; i < k; ++i) {
					const tid t = i < b.size() ? b[i] : g.zero(), no = g.neg(a[i]);
					left.push_back(g.xr(g.xr(a[i], t), borrow));
					borrow = g.disj(g.conj(no, g.disj(t, borrow)), g.conj(t, borrow));
				}
				return std::pair(left, borrow);
			};
			const auto [after, too_many] = take(heap, mine);
			const auto [then, no_answer] = take(after, yours);
			const tid move = g.conj(g.neg(too_many), g.disj(mine[0], mine[1]));
			const tid none = g.disj(no_answer, g.neg(g.disj(yours[0], yours[1])));
			const fid closed = g.all(V, g.ex(W, g.eq0(g.conj(g.conj(move,
				g.disj(none, g.app(f, then))), g.neg(g.app(f, heap))))));
			const fid phi = g.ex({ f }, g.conj(closed, g.eq0(g.app(f, start))));
			auto o = only({ &opt::closure });
			eliminator e(g, o);
			const fid r = e.eliminate_all(phi);
			INFO("heaps ", 1u << k);
			CHECK(e.st.closure == 1);
			REQUIRE(e.st.failed == 0);
			auto x = with_env({ g, 1 });
			for (uint32_t s = 0; s < (1u << k); ++s) {
				for (unsigned i = 0; i < k; ++i) x.env[free[i]].assign(1, (s >> i) & 1);
				INFO("heap ", s);
				CHECK(x.eval(r) == (s % 4 == 0));
			}
			REQUIRE(!x.gave_up);
		}
	}
	/// Does a closed formula hold over {0, 1}? By enumeration, with these
	/// values of the terms that are not read. It has no constant but 0 and 1.
	pointwise::over_01 enumerated(ir& g, std::vector<uint32_t> leaves = {}) {
		return [&g, leaves = std::move(leaves)](fid p) -> std::optional<bool> {
			g.visit(p, [&](fid x) {
				if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
					CHECK(g.t(t).k != tk::cst);
					return true;
				});
				return true;
			});
			auto o = with_env({ g, 1 });
			o.leaf_values = leaves;
			const bool r = o.eval(p);
			if (o.gave_up) return std::nullopt;
			return r;
		};
	}
	/// The answer at points, where it is T or F.
	std::optional<bool> decided_at_points(ir& g, fid phi) {
		const auto r = pointwise(g, enumerated(g)).eliminate(phi);
		if (!r || (*r != g.T() && *r != g.F())) return std::nullopt;
		return *r == g.T();
	}
	/// all z (a <-> b), z the free elements of both.
	fid same_everywhere(ir& g, fid a, fid b) {
		const fid both = g.conj(g.disj(g.neg(a), b), g.disj(a, g.neg(b)));
		const varset& z = g.fv(both);
		return g.all(vids(z.begin(), z.end()), both);
	}
	/// An any_formula with a free element or more and no free function.
	fid with_free_elements(ir& g, generator& r, unsigned w, size_t elements = 2) {
		fid phi;
		do phi = any_formula(g, r, w, false, elements);
		while (std::ranges::all_of(g.fv(phi), [&](vid v) { return g.is_fn(v); }));
		const varset free = g.fv(phi);
		for (vid v : free) if (g.is_fn(v))
			phi = g.quant(r.chance(50) ? fk::ex : fk::all, { v }, phi);
		return phi;
	}
	/// @p phi with a quantifier for each of its free variables.
	fid closed(ir& g, generator& r, fid phi) {
		const varset free = g.fv(phi);
		for (vid v : free) phi = g.quant(r.chance(50) ? fk::ex : fk::all, { v }, phi);
		return phi;
	}
	/// phi, over an atomless algebra, without the elements that leave there:
	/// all z t(z) = 0 is t(0) | t(1) = 0, also below a free function.
	fid without_elements(ir& g, fid phi) {
		ops op(g);
		horn_eliminator h(g, op);
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			const fnode& b = g.f(n.ch[0]);
			if (b.k != (n.k == fk::all ? fk::eq0 : fk::ne0)) return x;
			tid t = b.a;
			for (vid z : n.vars) t = g.disj(op.subst_var(t, z, g.zero()),
				op.subst_var(t, z, g.one()));
			return g.atom(b.k, t);
		})(h.run(op.narrowed(phi, ops::scopes::own)));
	}
	/// A formula over functions of k arguments and functions of these. With
	/// @p beside a free function, a free element, a constant and z stand in the terms.
	fid functions_of_functions(ir& g, generator& r, unsigned k, bool beside) {
		vids inner, outer;
		std::vector<std::pair<fk, vid>> prefix;
		for (int i = r.roll(2, 3); i > 0; --i) {
			const bool out = outer.empty() && r.chance(55);
			(out ? outer : inner).push_back(r.function(out ? k + 1 : k));
			prefix.push_back({ r.chance(50) ? fk::ex : fk::all,
				out ? outer.back() : inner.back() });
		}
		const vid h = r.function(k), y = r.element();
		const auto atom = [&] {
			vids zs; // of this atom alone
			while (zs.size() < k) zs.push_back(r.element());
			const auto at = each(zs, [&](vid z) { return g.var(z); });
			std::vector<tid> leaves = each(inner, [&](vid f) { return g.app(f, at); });
			if (beside) for (tid t : { g.app(h, at), at[0], g.var(y), r.constant() })
				leaves.push_back(t);
			if (leaves.empty()) leaves.push_back(g.one());
			const auto term = [&](auto& self, int depth) -> tid {
				if (depth <= 0 || r.chance(20)) return r.pick(leaves);
				const tid a = self(self, depth - 1);
				if (!outer.empty() && r.chance(45)) {
					std::vector<tid> args{ a };
					args.insert(args.end(), at.begin(), at.end());
					return g.app(outer[0], args);
				}
				if (r.chance(25)) return g.neg(a);
				const tid b = self(self, depth - 1);
				return r.chance(50) ? g.conj(a, b) : g.xr(a, b);
			};
			const tid t = term(term, 3);
			if (r.chance(50)) std::ranges::reverse(zs); // the order of a binder says nothing
			return r.chance(60) ? g.all(zs, g.eq0(t)) : g.ex(zs, g.ne0(t));
		};
		const auto matrix = [&](auto& self, int depth) -> fid {
			if (depth <= 0 || r.chance(35)) return atom();
			const fid a = self(self, depth - 1), b = self(self, depth - 1);
			return r.chance(50) ? g.conj(a, b) : g.disj(a, b);
		};
		fid phi = matrix(matrix, 2);
		for (const auto& [q, f] : prefix) phi = g.quant(q, { f }, phi);
		return phi;
	}
	TEST_CASE("functions of functions over an atomless algebra") {
		// The same formula with the rule and without it. An answer without
		// quantifiers that is right in an atomless algebra is right in every one,
		// so the two are compared over 2^2.
		for (const bool beside : { false, true }) {
			size_t used = 0, compared = 0, values = 0, truths = 0;
			for (size_t i = 0; i < 40 * rounds(); ++i) {
				mask_constants c(2, false, true);
				ir g(c);
				generator r(g, c.full, case_seed(1105, i));
				const fid phi = functions_of_functions(g, r, i % 4 ? 1 : 2, beside);
				INFO("case ", i, ": ", g.str(phi));
				elimination_options without;
				without.inner = false;
				eliminator a(g), b(g, without);
				const fid x = without_elements(g, a.eliminate_all(phi)),
					y = without_elements(g, b.eliminate_all(phi));
				CHECK(a.st.failed == 0);
				used += a.st.inner > 0;
				if (!ops(g).bound_in(x).empty() || !ops(g).bound_in(y).empty())
					continue;
				++compared;
				for (vid v : g.fv(x)) CHECK(g.mentions(phi, v));
				oracle o(g, 2);
				const bool same = !any_assignment(o, phi, [&] {
					const bool v = o.eval(x);
					++values;
					truths += v;
					return v != o.eval(y);
				});
				CHECK_FALSE(o.gave_up);
				CHECK_MESSAGE(same, "into ", g.str(x), " and ", g.str(y));
			}
			std::cout << "functions of functions" << (beside ? ", terms beside" : "")
				<< ": used " << used << ", compared " << compared
				<< ", true " << truths << " of " << values << "\n";
			CHECK(used > 10 * rounds());
			CHECK(compared > 10 * rounds());
			CHECK(truths * 10 > values);
			CHECK(truths * 10 < values * 9);
		}
	}
	TEST_CASE("functions of functions: where they are not read as elements") {
		for (const bool no_atoms : { false, true }) {
			mask_constants c(1, false, no_atoms);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 2),
				x = g.new_var("x"), z = g.new_var("z");
			const tid tz = g.var(z), at = g.app(f, { tz });
			const auto is = [&](fid phi, bool right) {
				INFO(g.str(phi), no_atoms ? ", atomless" : "");
				eliminator e(g);
				const fid r = without_elements(g, e.eliminate_all(phi));
				CHECK(e.st.inner == 0);
				CHECK(r == (right ? g.T() : g.F()));
			};
			// every function is constant
			is(g.all({ f }, g.ex({ x }, g.all({ z }, g.eq(at, g.var(x))))), false);
			// h(f) = f, or f(0) != 0: applied to something else than z
			is(g.ex({ h }, g.all({ f }, g.disj(g.ne0(g.app(f, { g.zero() })),
				g.all({ z }, g.eq(g.app(h, { at, tz }), at))))), true);
			// some function is neither 0 nor 1
			if (!no_atoms) is(g.ex({ f }, g.conj(g.ex({ z }, g.ne0(at)),
				g.ex({ z }, g.ne0(g.neg(at))))), true);
		}
	}
	TEST_CASE("functions of functions: a name that is free and bound is two") {
		// ex h (all z h(f(z), z) = f(z)' && ex g ex z g(z) != 0), and g is f or not
		mask_constants c(2, false, true);
		ir g(c);
		ops op(g);
		const vid f = g.new_fn("f", 1), h = g.new_fn("h", 2), z = g.new_var("z");
		const tid tz = g.var(z), at = g.app(f, { tz });
		for (const vid b : { f, g.new_fn("g", 1) })
			CHECK(inner_functions(g, op).read(g.ex({ h }, g.conj(
				g.all({ z }, g.eq(g.app(h, { at, tz }), g.neg(at))),
				g.ex({ b }, g.ex({ z }, g.ne0(g.app(b, { tz })))))))
					.has_value() == (b != f));
	}
	TEST_CASE("functions of functions: the new functions have one order") {
		// ex p, q, x q(p(x), x) != 0: q stands before p in the term
		mask_constants c(2, false, true);
		ir g(c);
		ops op(g);
		const vid p = g.new_fn("p", 1), q = g.new_fn("q", 2), x = g.new_var("x");
		const tid tx = g.var(x);
		const auto r = inner_functions(g, op).read(g.ex({ p, q, x },
			g.ne0(g.app(q, { g.app(p, { tx }), tx }))));
		REQUIRE(r);
		const tnode& outer = g.t(g.f(g.f(*r).ch[0]).a);
		CHECK(outer.a < g.t(outer.ch[0]).a);
	}
	template <typename Make>
	std::pair<size_t, size_t> check_points(unsigned w, size_t n, uint32_t seed, Make make) {
		size_t decided = 0, compared = 0, truths = 0;
		for (size_t i = 0; i < n * rounds(); ++i) {
			mask_constants c(w);
			ir g(c);
			generator r(g, c.full, case_seed(seed, i));
			const fid phi = closed(g, r, make(g, r));
			const auto got = decided_at_points(g, phi);
			if (!got) continue;
			++decided;
			auto o = with_env({ g, w, 2000000 });
			const bool right = o.eval(phi);
			if (o.gave_up) continue;
			++compared;
			truths += right;
			CHECK_MESSAGE(*got == right, "case ", i, ", W=", w, ": ", g.str(phi));
		}
		std::cout << "at points, seed=" << seed << ", W=" << w << ": decided " << decided
			<< ", compared " << compared << ", true " << truths << "\n";
		return { compared, truths };
	}
	TEST_CASE("closed sentences at points, against enumeration") {
		for (const unsigned w : { 1u, 2u, 3u }) {
			const auto [compared, truths] = check_points(w, 500, 1240, [w](ir& g, generator& r) {
				return any_formula(g, r, std::min(w, 2u));
			});
			CHECK(compared > 100 * rounds());
			CHECK(truths * 10 > compared);
			CHECK(truths * 10 < compared * 9);
		}
	}
	TEST_CASE("closed sentences at points: known answers") {
		for (const bool no_atoms : { false, true }) {
			mask_constants c(2, false, no_atoms);
			ir g(c);
			const vid f = g.new_fn("f", 1), x = g.new_var("x"), y = g.new_var("y");
			const tid tx = g.var(x), ty = g.var(y), k = g.cst(1),
				fx = g.app(f, { tx });
			const auto is = [&](fid phi, std::optional<bool> right) {
				INFO(g.str(phi), no_atoms ? ", atomless" : "");
				CHECK(decided_at_points(g, phi) == right);
			};
			// something not 0 has no two parts that are not 0: an atom
			is(g.ex({ x }, g.conj(g.ne0(tx), g.all({ y }, g.disj(
				g.eq0(g.conj(tx, ty)), g.eq0(g.conj(tx, g.neg(ty))))))),
				no_atoms ? std::optional(false) : std::nullopt);
			// k is neither 0 nor 1
			is(g.ex({ x }, g.conj(g.ne0(g.conj(tx, k)),
				g.eq0(g.conj(tx, g.neg(k))))), true);
			is(g.all({ x }, g.disj(g.ne0(g.conj(tx, k)),
				g.eq0(g.conj(tx, g.neg(k))))), false);
			is(g.ex({ f }, g.all({ x }, g.conj(g.eq(fx, g.conj(tx, k)),
				g.eq(g.app(f, { k }), g.one())))), false);
			is(g.ex({ f }, g.all({ x }, g.conj(g.eq(fx, g.conj(tx, k)),
				g.eq(g.app(f, { g.one() }), k)))), true);
			// some function maps every element to its complement, none does so
			// to all but keeps 1
			is(g.ex({ f }, g.all({ x }, g.eq(fx, g.neg(tx)))), true);
			is(g.ex({ f }, g.conj(g.all({ x }, g.eq(fx, g.neg(tx))),
				g.ne0(g.app(f, { g.one() })))), false);
			// what is not decided over {0, 1} is not decided
			CHECK(pointwise(g, [](fid) { return std::optional<bool>(); })
				.eliminate(g.ex({ x }, g.ne0(tx))) == std::nullopt);
		}
		// coefficients of 0 and 1 are the same at all points
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1, true);
		CHECK(decided_at_points(g, g.ex({ f },
			g.eq(g.app(f, { g.one() }), g.cst(1)))) == std::nullopt);
	}
	TEST_CASE("closed sentences at points: an atom for each inequation") {
		// ex x, y (x & y != 0 && x & y' != 0 && x' != 0) needs three atoms
		for (const unsigned w : { 1u, 2u, 3u, 4u }) {
			mask_constants c(w);
			ir g(c);
			const vid x = g.new_var("x"), y = g.new_var("y"), f = g.new_fn("f", 1);
			const tid tx = g.var(x), ty = g.var(y);
			const auto decided = [&](fid phi) { return decided_at_points(g, phi); };
			CHECK(decided(g.ex({ x, y }, g.conj({ g.ne0(g.conj(tx, ty)),
				g.ne0(g.conj(tx, g.neg(ty))), g.ne0(g.neg(tx)) })))
				== (w < 3 ? std::nullopt : std::optional(true)));
			// f(x) f(x') = 0 leaves f(0) or f(1), each at its own atom
			const fid one = g.all({ x }, g.eq0(g.conj(g.app(f, { tx }), g.app(f, { g.neg(tx) })))),
				both = g.conj(g.ne0(g.app(f, { g.zero() })), g.ne0(g.app(f, { g.one() })));
			CHECK(decided(g.ex({ f }, g.conj(one, both)))
				== (w < 2 ? std::nullopt : std::optional(true)));
			// what y has two of are atoms: not the same at each
			CHECK(decided(g.all({ y }, g.disj(g.eq0(ty), g.ex({ x }, g.conj(
				g.ne0(g.conj(tx, ty)), g.ne0(g.conj(g.neg(tx), ty)))))))
				== std::nullopt);
			// nor is a term that is not read, though no value of it matters
			// to what is asked at a point
			const tid leaf = g.leaf(g.new_leaf({}));
			const auto either = [&](fid p) -> std::optional<bool> {
				const auto r = enumerated(g, { 0 })(p);
				return r == enumerated(g, { 1 })(p) ? r : std::nullopt;
			};
			CHECK(pointwise(g, either).eliminate(g.all({ y }, g.disj(g.eq0(g.conj(ty, leaf)),
				g.ex({ x }, g.conj(g.ne0(g.conj(tx, leaf)), g.ne0(g.conj(g.neg(tx), leaf)))))))
				== std::nullopt);
			// 1 of w atoms has no two parts, 1 at one of them and x' anywhere
			if (w < 2) continue;
			CHECK(decided(g.ex({ x }, g.conj(g.ne0(g.conj(tx, g.cst(1))),
				g.ne0(g.conj(g.neg(tx), g.cst(1)))))) == std::nullopt);
			CHECK(decided(g.ex({ x }, g.conj(g.ne0(g.conj(tx, g.cst(1))),
				g.ne0(g.neg(tx))))) == std::optional(true));
		}
	}
	TEST_CASE("two inequations that share a term at points, against enumeration") {
		// ex x (p && x & t != 0 && x' & t != 0): t has two atoms
		for (const unsigned w : { 2u, 3u }) {
			const auto counts = check_points(w, 1000, 1245, [](ir& g, generator& r) {
				const vid x = r.element(), y = r.element(), f = r.function(1);
				const tid tx = g.var(x), t = r.term({ y }, { f }, 1);
				fid phi = g.ex({ x }, g.conj({ g.eq0(r.term({ x, y }, { f }, 2)),
					g.ne0(g.conj(tx, t)), g.ne0(g.conj(g.neg(tx), t)) }));
				if (r.chance(50)) phi = g.disj(phi, g.eq0(r.term({ y }, { f }, 1)));
				return phi;
			});
			CHECK(counts.first > 50 * rounds());
		}
	}
	// Count an equivalence only when the oracle completes the enumeration.
	bool judged(ir& g, unsigned w, fid phi, fid out, size_t& compared, bool cuts = false) {
		oracle o(g, w, cuts ? 100000 : 2000000, cuts);
		if (!cuts) o.env.resize(g.vars.size());
		const bool same = o.eval(same_everywhere(g, phi, out));
		if (o.gave_up) return false;
		++compared;
		CHECK_MESSAGE(same, g.str(phi), " into ", g.str(out));
		return true;
	}
	TEST_CASE("formulas with free elements at points, against enumeration") {
		for (const unsigned w : { 1u, 2u, 3u }) {
			size_t compared = 0, open = 0;
			for (size_t i = 0; i < 500 * rounds(); ++i) {
				mask_constants c(w);
				ir g(c);
				generator r(g, c.full, case_seed(1242, i));
				const fid phi = with_free_elements(g, r, std::min(w, 2u), w < 3 ? 2 : 1);
				const auto got = pointwise(g, enumerated(g)).eliminate(phi);
				if (!got) continue;
				INFO("case ", i, ", W=", w, ": ", g.str(phi), " into ", g.str(*got));
				CHECK(ops(g).bound_in(*got).empty());
				for (vid v : g.fv(*got)) CHECK(g.fv(phi).contains(v));
				if (judged(g, w, phi, *got, compared))
					open += *got != g.T() && *got != g.F();
			}
			std::cout << "free elements at points, W=" << w << ": compared "
				<< compared << ", neither T nor F " << open << "\n";
			CHECK(compared > 100 * rounds());
			CHECK(open * 10 > compared);
		}
	}
	TEST_CASE("the judge of an algebra without atoms") {
		for (const bool cuts : { false, true }) {
			mask_constants c(2, false, cuts);
			ir g(c);
			const vid f = g.new_fn("f", 1), h = g.new_fn("h", 1, true);
			const vid x = g.new_var("x"), y = g.new_var("y");
			const tid tx = g.var(x), ty = g.var(y), k = g.cst(1);
			const auto in_two = [&](tid a, tid b) { return g.conj(
				g.ne0(g.conj(a, b)), g.ne0(g.conj(a, g.neg(b)))); };
			const auto is = [&](fid phi, bool right) {
				INFO(g.str(phi), cuts ? ", atomless" : "");
				oracle o(g, 2, 1000000, cuts);
				CHECK(o.eval(phi) == right);
				CHECK_FALSE(o.gave_up);
			};
			// k is an atom, or cut in two as every element but 0
			is(g.ex({ x }, in_two(k, tx)), cuts);
			is(g.all({ x }, g.disj(g.eq0(tx), g.ex({ y }, in_two(tx, ty)))), cuts);
			is(g.ex({ f }, in_two(k, g.app(f, { k }))), cuts);
			// a coefficient 0 or 1 cuts nothing
			is(g.ex({ h }, in_two(k, g.app(h, { k }))), false);
			// a constant stays the same one when its parts are cut
			is(g.all({ x }, g.disj(g.ne0(g.xr(tx, k)), g.eq0(g.conj(tx, g.neg(k))))), true);
			is(g.ex({ x }, g.conj(in_two(g.one(), tx), g.eq(tx, k))), true);
		}
	}
	TEST_CASE("formulas over an algebra without atoms: at points, and by all rules") {
		for (const bool open : { false, true }) {
			size_t by_points = 0, by_rules = 0, truths = 0, neither = 0;
			for (size_t i = 0; i < 500 * rounds(); ++i) {
				mask_constants c(2, false, true);
				ir g(c);
				generator r(g, c.full, case_seed(open ? 1243 : 1241, i));
				const fid phi = open ? with_free_elements(g, r, 2)
					: closed(g, r, any_formula(g, r, 2));
				CAPTURE(i);
				judged(g, 2, phi, eliminator(g).eliminate_all(phi), by_rules, true);
				const auto out = pointwise(g, enumerated(g)).eliminate(phi);
				if (!out || !judged(g, 2, phi, *out, by_points, true)) continue;
				truths += *out == g.T();
				neither += *out != g.T() && *out != g.F();
			}
			std::cout << (open ? "free elements" : "closed") << ", atomless: compared by points "
				<< by_points << ", by all rules " << by_rules << ", true " << truths
				<< ", neither T nor F " << neither << "\n";
			CHECK(by_points > 100 * rounds());
			CHECK(by_rules > 100 * rounds());
			CHECK((open ? neither * 20 : truths * 10) > by_points);
			CHECK(truths * 10 < by_points * 9);
		}
	}
	TEST_CASE("formulas with free elements at points: known answers") {
		for (const bool no_atoms : { false, true }) {
			mask_constants c(2, false, no_atoms);
			ir g(c);
			const vid f = g.new_fn("f", 1), x = g.new_var("x"), a = g.new_var("a"),
				b = g.new_var("b");
			const tid tx = g.var(x), ta = g.var(a), tb = g.var(b), k = g.cst(1);
			const auto is = [&](fid phi, std::optional<fid> right) {
				INFO(g.str(phi), no_atoms ? ", atomless" : "");
				CHECK(pointwise(g, enumerated(g)).eliminate(phi) == right);
			};
			// a <= x <= b'
			is(g.ex({ x }, g.conj(g.eq0(g.conj(ta, g.neg(tx))), g.eq0(g.conj(tx, tb)))),
				g.eq0(g.conj(ta, tb)));
			// two parts of a that are not 0: a is no atom
			is(g.ex({ x }, g.conj(g.ne0(g.conj(tx, ta)), g.ne0(g.conj(g.neg(tx), ta)))),
				no_atoms ? std::optional(g.ne0(ta)) : std::nullopt);
			// f(x) = x' and f(a) = 0 say a = 1, and f(a) & {1} = 0 that {1} <= a
			const fid turns = g.all({ x }, g.eq(g.app(f, { tx }), g.neg(tx)));
			is(g.ex({ f }, g.conj(turns, g.eq0(g.app(f, { ta })))), g.eq0(g.neg(ta)));
			is(g.ex({ f }, g.conj(turns, g.eq0(g.conj(g.app(f, { ta }), k)))),
				g.eq0(g.conj(g.neg(ta), k)));
			// x & a = {01} says {01} <= a, and a part of a ^ {01} that is not 0
			// that a is not {01}: at a point {01} is 0 or 1, in B neither
			is(g.ex({ x }, g.eq(g.conj(tx, ta), k)), g.eq0(g.conj(g.neg(ta), k)));
			is(g.ex({ x }, g.ne0(g.conj(tx, g.xr(ta, k)))),
				g.ne0(g.table_at({ ta }, [&](const auto& bits) {
					return bits[0] ? g.neg(k) : k; })));
			// a does not matter
			is(g.ex({ f }, g.all({ x }, g.eq0(g.conj(ta, g.xr(g.app(f, { tx }), tx))))), g.T());
			// a free function has no value at a point
			is(g.ex({ x }, g.ne0(g.app(f, { tx }))), std::nullopt);
		}
	}
	TEST_CASE("the solver is asked about blocks with free elements") {
		size_t decided = 0, compared = 0;
		for (size_t i = 0; i < 500 * rounds(); ++i) {
			mask_constants c(2);
			ir g(c);
			generator r(g, c.full, case_seed(1244, i));
			const fid phi = with_free_elements(g, r, 2);
			auto o = only({ &opt::open, &opt::prefix });
			o.named_before_decide = 0;
			o.decide = [](ir& g, const vids& F, fid x) {
				return pointwise(g, enumerated(g)).eliminate(g.ex(F, x)); };
			eliminator e(g, o);
			const fid out = e.eliminate_all(phi);
			decided += e.st.decided;
			CAPTURE(i);
			judged(g, 2, phi, out, compared);
		}
		std::cout << "blocks with free elements: compared " << compared
			<< ", decided " << decided << "\n";
		CHECK(compared > 200 * rounds());
		CHECK(decided > 100 * rounds());
	}
	/// B = 2^256; a constant is the number of its set of atoms.
	struct sets_of_atoms : constants {
		using atoms = std::bitset<256>;
		std::vector<atoms> sets{ atoms{}, ~atoms{} };
		cid number(const atoms& s) {
			const auto it = std::ranges::find(sets, s);
			const cid n = static_cast<cid>(it - sets.begin());
			if (n == sets.size()) sets.push_back(s);
			return n;
		}
		cid zero() override { return 0; }
		cid one() override { return 1; }
		cid meet(cid a, cid b) override { return number(sets[a] & sets[b]); }
		cid join(cid a, cid b) override { return number(sets[a] | sets[b]); }
		cid complement(cid a) override { return number(~sets[a]); }
		std::optional<bool> is_zero(cid a) override { return a == 0; }
	};
	TEST_CASE("closed sentences at points: 256 parts are not too many") {
		// eight constants cut 1 into its 256 atoms; a ninth one differs from
		// the rest at the last atom alone, so it cuts nothing more
		for (const bool last : { false, true }) {
			sets_of_atoms c;
			ir g(c);
			const vid f = g.new_fn("f", 9);
			std::vector<tid> at;
			for (size_t i = 0; i < 8; ++i) {
				sets_of_atoms::atoms half;
				for (size_t a = 0; a < 256; ++a) half.set(a, (a >> i) & 1);
				at.push_back(g.cst(c.number(half)));
			}
			sets_of_atoms::atoms only;
			only[255] = true;
			at.push_back(g.cst(c.number(last ? only : ~only)));
			size_t asked = 0;
			CHECK(pointwise(g, [&](fid) { ++asked; return std::optional(true); })
				.eliminate(g.ex({ f }, g.eq0(g.app(f, at)))) == g.T());
			CHECK(asked == 256);
		}
	}
	TEST_CASE("closed sentences at points: 300 equations or inequations are one question") {
		mask_constants c(8);
		ir g(c);
		const vid f = g.new_fn("f", 12);
		std::vector<fid> none, some;
		for (unsigned i = 0; i < 300; ++i) {
			std::vector<tid> row;
			for (unsigned b = 0; b < 12; ++b) row.push_back((i >> b) & 1 ? g.one() : g.zero());
			none.push_back(g.eq0(g.app(f, row)));
			some.push_back(g.ne0(g.app(f, row)));
		}
		const auto questions = [&](fid phi) {
			size_t asked = 0;
			CHECK(pointwise(g, [&](fid) { ++asked; return std::optional(true); })
				.eliminate(g.ex({ f }, phi)) == g.T());
			return asked;
		};
		CHECK(questions(g.conj(none)) == 1);
		CHECK(questions(g.disj(some)) == 2); // T at every point, and the rest
	}
	TEST_CASE("closed sentences at points: how many parts are too many") {
		mask_constants c(8);
		ir g(c);
		vids v;
		std::vector<tid> x;
		for (unsigned i = 0; i < 18; ++i) {
			v.push_back(g.new_var("x" + std::to_string(i)));
			x.push_back(g.var(v.back()));
		}
		const auto answered = [&](fid phi) {
			return pointwise(g, [](fid) { return std::optional(true); })
				.eliminate(g.ex(v, phi)).has_value(); };
		// b && (a || a && b) nine times is one part, and not 2^9
		std::vector<fid> all;
		for (unsigned i = 0; i < 9; ++i) {
			const fid a = g.eq0(x[i]), b = g.eq0(x[9 + i]);
			all.push_back(b);
			all.push_back(g.disj(a, g.conj(a, b)));
		}
		CHECK(answered(g.conj(all)));
		// 256 parts are read and 257 are not
		const std::vector<tid> first(x.begin(), x.begin() + 8);
		for (const unsigned n : { 255u, 256u }) {
			std::vector<fid> any{ g.ne0(x[0]) };
			for (unsigned i = 0; i < n; ++i) any.push_back(g.eq0(g.minterm(first, i)));
			CHECK(answered(g.disj(any)) == (n == 255));
		}
	}
	TEST_CASE("closed sentences at points: an algebra without a point") {
		// 0 = 1 there, so no element differs from 0
		mask_constants c(0);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		const fid not0 = g.ex({ f }, g.ne0(g.app(f, { g.zero() })));
		CHECK(decided_at_points(g, not0) == std::nullopt);
		CHECK(decided_at_points(g, g.neg(not0)) == std::nullopt);
	}
	TEST_CASE("closed sentences at points: coefficients without some letters") {
		mask_constants c(2);
		ir g(c);
		const vid f = g.new_fn("f", 1);
		g.vars[f].letters = true;
		CHECK(decided_at_points(g, g.ex({ f }, g.eq(g.app(f, { g.zero() }), g.cst(1))))
			== std::nullopt);
	}
	TEST_CASE("closed sentences at points: what is refused") {
		const auto decided = [](ir& g, fid phi) {
			return decided_at_points(g, phi).has_value(); };
		// ex x (x & k != 0), where it is not known whether k is 0
		for (const bool coy : { false, true }) {
			mask_constants c(2, coy);
			ir g(c);
			const vid x = g.new_var("x");
			CHECK(decided(g, g.ex({ x }, g.ne0(g.conj(g.var(x), g.cst(1))))) != coy);
		}
		// n pairs (x = 0 || y != 0) say 2^n things, n pairs (x = 0 && y != 0) say n
		const auto pairs = [&decided](unsigned n, bool all) {
			mask_constants c(1, false, true);
			ir g(c);
			vids v;
			std::vector<fid> ps;
			for (unsigned i = 0; i < n; ++i) {
				v.push_back(g.new_var("x"));
				v.push_back(g.new_var("y"));
				const std::vector<fid> p{ g.eq0(g.var(v[2 * i])), g.ne0(g.var(v[2 * i + 1])) };
				ps.push_back(all ? g.disj(p) : g.conj(p));
			}
			return decided(g, g.ex(v, all ? g.conj(ps) : g.disj(ps)));
		};
		CHECK(pairs(3, true));
		CHECK_FALSE(pairs(9, true));
		CHECK(pairs(9, false));
		CHECK_FALSE(pairs(257, false));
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

#ifndef TAU_SECOND_ORDER_STANDALONE
// The suite runs on src/second_order alone: nothing it includes registers the
// start of the engine, which main would then run before the first case.
TEST_CASE("second order: nothing starts the engine") {
	const bool engine_started = ::test_tau_init_hook != nullptr;
	CHECK_FALSE(engine_started);
}
#endif

} // namespace idni::tau_lang::second_order::test
