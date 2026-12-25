// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file test_operators.cpp
 * @brief Elimination of quantifiers over operators (hemi, hom, xhemi;
 * src/second_order/so_operators.h, so_types.h) against enumeration: over
 * finite algebras of all operators, and over atomless ones of all sets of
 * types.
 */

#ifdef TAU_SECOND_ORDER_STANDALONE
#ifndef TAU_SECOND_ORDER_NO_MAIN
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#endif
#include "doctest.h"
#include <cstdlib>
#include <iostream>
#else
#include "test_init.h"
#endif

#include "operators_oracle.h"

namespace idni::tau_lang::second_order::test {

namespace {

/// How many times the cases of each suite are run, with new formulas each time.
int rounds() {
	const char* n = std::getenv("TAU_SECOND_ORDER_ROUNDS");
	return n ? std::atoi(n) : 1;
}

struct counts {
	size_t same = 0, skipped = 0, refused = 0, truths = 0;
	operator_stats st{};
};

/// A random formula: the variables bound so far, by algebra.
struct maker {
	maker(ir& g, sorted_masks& A, uint32_t seed) : g(g), A(A), rng(seed) {}
	ir& g;
	sorted_masks& A;
	std::mt19937 rng;
	std::vector<vid> xs{}, hs{};
	int names = 0;

	int pick(int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); }
	sid any_sort() { return static_cast<sid>(pick(static_cast<int>(A.w.size()))); }
	tid leaf(sid s) {
		std::vector<vid> of;
		for (vid v : xs) if (g.vars[v].sort == s) of.push_back(v);
		if (!of.empty() && pick(5)) return g.var(of[rng() % of.size()]);
		const int c = pick(4);
		if (c == 0) return g.zero();
		if (c == 1) return g.one();
		return g.cst(A.make(s, rng() & A.full(s)));
	}
	tid term(sid s, int depth) {
		std::vector<vid> into;
		for (vid h : hs) if (g.vars[h].sort == s) into.push_back(h);
		if (!into.empty() && pick(5) < 2 && depth > 0) {
			const vid h = into[rng() % into.size()];
			return g.app(h, { term(g.vars[h].domain, depth - 1) });
		}
		if (depth <= 0 || !pick(3)) return leaf(s);
		switch (pick(4)) {
		case 0: return g.neg(term(s, depth - 1));
		case 1: return g.conj(term(s, depth - 1), term(s, depth - 1));
		case 2: return g.disj(term(s, depth - 1), term(s, depth - 1));
		default: return g.xr(term(s, depth - 1), term(s, depth - 1));
		}
	}
	fid atom(int depth) {
		const tid t = term(any_sort(), depth);
		return pick(5) < 3 ? g.eq0(t) : g.ne0(t);
	}
	fid matrix(int size, int depth) {
		if (size <= 1) return atom(depth);
		const int l = 1 + pick(size - 1);
		const fid a = matrix(l, depth), b = matrix(size - l, depth);
		return pick(3) ? g.conj(a, b) : g.disj(a, b);
	}
	vid element(sid s) {
		const vid v = g.new_var("x" + std::to_string(++names));
		g.vars[v].sort = s;
		xs.push_back(v);
		return v;
	}
	vid operator_(opkind k) {
		hs.push_back(g.new_op("h" + std::to_string(++names), k, any_sort(),
			any_sort()));
		return hs.back();
	}
	/// An atom that holds v + 1 for a value v = h(t), written with a name for v,
	/// as `ex v (v = h(t) && ..)` or `all v (v != h(t) || ..)`; @p more names
	/// are values at v + 1 again.
	fid named_atom(int depth, int more) {
		const vid h = hs[rng() % hs.size()];
		return named_atom(h, term(g.vars[h].domain, depth), depth, more);
	}
	fid named_atom(vid h, tid t, int depth, int more) {
		const sid s = g.vars[h].sort;
		const vid v = g.new_var("v" + std::to_string(++names));
		g.vars[v].sort = s;
		const tid up = g.leaf(g.new_leaf({ v }));
		A.leaf_sorts.push_back(s);
		std::vector<vid> next;
		for (vid k : hs) if (g.vars[k].domain == s) next.push_back(k);
		const tid other = pick(2) ? g.conj(up, term(s, depth)) : g.xr(up, term(s, depth));
		const fid body = more && !next.empty()
			? named_atom(next[rng() % next.size()], other, depth, more - 1)
			: pick(2) ? g.eq0(other) : g.ne0(other);
		const fid def = g.eq(g.var(v), g.app(h, { t }));
		return pick(2) ? g.ex({ v }, g.conj(def, body))
			: g.all({ v }, g.disj(g.neg(def), body));
	}
	/// Quantifiers of elements in front of parts of a matrix.
	fid formula(int size, int depth, int quantifiers) {
		if (!quantifiers) return matrix(size, depth);
		if (!pick(3)) {
			const fid a = matrix(1, depth);
			const fid b = formula(size, depth, quantifiers);
			return pick(3) ? g.conj(a, b) : g.disj(a, b);
		}
		const vid x = element(any_sort());
		const fid b = formula(size, depth, quantifiers - 1);
		std::erase(xs, x);
		return pick(2) ? g.ex({ x }, b) : g.all({ x }, b);
	}
};

/// Is phi without its operators equivalent to phi, whatever its free
/// variables are?
void compare(ir& g, sorted_masks& A, fid phi, const operator_options& o, counts& n,
	size_t limit = 3000000)
{
	operator_eliminator e(g, A, o);
	const auto r = e.run(phi);
	n.st.direction += e.st.direction;
	n.st.values += e.st.values;
	n.st.types += e.st.types;
	n.st.columns += e.st.columns;
	n.st.selectors += e.st.selectors;
	if (!r) { ++n.refused; REQUIRE(e.refused); return; }
	for (vid v : g.fv(*r)) REQUIRE_MESSAGE(g.fv(phi).contains(v), g.str(phi));
	operator_oracle a(g, A, limit), b(g, A, limit);
	a.env.resize(g.vars.size());
	const std::vector<vid> free(g.fv(phi).begin(), g.fv(phi).end());
	std::function<bool(size_t)> walk = [&](size_t i) {
		if (a.gave_up || b.gave_up) return true;
		if (i < free.size()) return a.any_value(free[i], [&] { return walk(i + 1); });
		b.env = a.env;
		const bool x = a.eval(phi), y = b.eval(*r);
		if (a.gave_up || b.gave_up) return true;
		n.truths += x;
		CHECK_MESSAGE(x == y, g.str(phi), " is ", x, ", but not ", g.str(*r));
		return x != y;
	};
	walk(0);
	if (a.gave_up || b.gave_up) ++n.skipped; else ++n.same;
}

const std::vector<std::vector<unsigned>> shapes{ { 1 }, { 2 }, { 2, 1 }, { 1, 2 }, { 2, 2 } };
const opkind kinds[]{ opkind::hemi, opkind::hom, opkind::xhemi };

/// Random formulas around atoms with terms that are not read.
counts named_formulas(uint32_t seed, int cases, const operator_options& o) {
	counts n;
	for (int i = 0; i < cases * rounds(); ++i) {
		sorted_masks A(shapes[static_cast<size_t>(i) % shapes.size()]);
		ir g(A);
		maker m(g, A, seed * 1000003u + static_cast<uint32_t>(i));
		m.element(m.any_sort());
		const vid h = m.operator_(kinds[m.pick(3)]);
		fid phi = m.named_atom(1, m.pick(3));
		if (m.pick(2)) phi = m.pick(2) ? g.conj(phi, m.atom(2)) : g.disj(phi, m.atom(2));
		if (m.pick(2)) {
			const vid x = m.xs.back();
			phi = m.pick(2) ? g.ex({ x }, phi) : g.all({ x }, phi);
			std::erase(m.xs, x);
			m.element(g.vars[x].sort);
		}
		if (m.pick(2)) phi = g.conj(phi, m.named_atom(1, 0));
		compare(g, A, m.pick(3) ? g.ex({ h }, phi) : g.all({ h }, phi), o, n);
	}
	return n;
}

/// Random formulas with one or two operators, under quantifiers and with free
/// variables.
counts random_formulas(uint32_t seed, int cases, const operator_options& o, int quantifiers,
	int operators = 1)
{
	counts n;
	for (int i = 0; i < cases * rounds(); ++i) {
		sorted_masks A(shapes[static_cast<size_t>(i) % shapes.size()]);
		ir g(A);
		maker m(g, A, seed * 1000003u + static_cast<uint32_t>(i));
		m.element(m.any_sort());
		std::vector<vid> hs;
		for (int k = 0; k < operators; ++k) hs.push_back(m.operator_(kinds[m.pick(3)]));
		fid phi = m.formula(2 + m.pick(2), 3, m.pick(quantifiers + 1));
		for (vid h : hs) phi = m.pick(3) ? g.ex({ h }, phi) : g.all({ h }, phi);
		compare(g, A, phi, o, n);
	}
	return n;
}

/// One formula B(z) with quantifiers of its own below two quantifiers over z,
/// `ex z (A1(z) && B(z)) && ex z (A2(z) && B(z))`: equal formulas are one node,
/// so the quantifiers in B stand in two scopes. With @p apart the second copy
/// has other variables throughout.
fid repeated(maker& m, vid z, uint32_t seed, bool apart, bool leaves, bool only_ex) {
	ir& g = m.g;
	m.rng.seed(seed);
	const std::vector<vid> xs = m.xs;
	const int names = m.names;
	auto quantified = [&](vid v, fid f, bool conj, fid side) {
		return only_ex || conj ? g.ex({ v }, g.conj(side, f))
			: g.all({ v }, g.disj(side, f)); };
	// x below y below z below a constant: what one scope asks of x differs
	// from what the other does
	const bool chain = m.pick(3);
	auto below = [&](vid v, tid u) { return g.eq0(g.conj(g.var(v), g.neg(u))); };
	std::vector<vid> made;
	auto inner = [&](vid at, uint32_t from, bool again) {
		m.rng.seed(from);
		m.xs = xs;
		m.xs.push_back(at);
		size_t used = 0;
		auto next = [&] {
			const sid s = chain ? g.vars[z].sort : m.any_sort();
			if (again) { m.xs.push_back(made[used]); return made[used++]; }
			made.push_back(m.element(s));
			return made.back();
		};
		const vid y = next();
		const bool first = m.pick(2) || chain;
		const fid a = chain ? below(y, g.var(at)) : m.matrix(1, 1);
		const vid x = next();
		const bool second = m.pick(2) || chain;
		const fid b = chain ? below(x, g.var(y)) : m.matrix(1, 1);
		fid c = m.matrix(1, 2);
		if (leaves && m.pick(2)) c = g.conj(c, m.named_atom(1, 0));
		return quantified(y, quantified(x, c, second, b), first, a);
	};
	auto outer = [&](vid at, fid b) {
		m.xs = xs;
		m.xs.push_back(at);
		const bool conj = m.pick(3) || chain;
		const sid s = g.vars[z].sort;
		return quantified(at, b, conj, chain
			? below(at, g.cst(m.A.make(s, m.rng() & m.A.full(s))))
			: m.matrix(1 + m.pick(2), 1));
	};
	vid z2 = z;
	if (apart) z2 = m.element(g.vars[z].sort);
	const fid b1 = inner(z, seed + 1, false);
	if (apart) made.clear();
	const fid b2 = inner(z2, seed + 1, !apart);
	m.rng.seed(seed + 2);
	const fid one = outer(z, b1), two = outer(z2, b2);
	const bool conj = m.pick(4);
	m.xs = xs;
	m.names = names + 8;
	return conj ? g.conj(one, two) : g.disj(one, two);
}

counts repeated_formulas(uint32_t seed, int cases, const operator_options& o,
	bool leaves)
{
	counts n;
	for (int i = 0; i < cases * rounds(); ++i) {
		sorted_masks A(shapes[1 + static_cast<size_t>(i) % 3]);
		ir g(A);
		const uint32_t from = seed * 1000003u + 16u * static_cast<uint32_t>(i);
		maker m(g, A, from);
		const vid h = m.operator_(kinds[m.pick(3)]);
		const vid z = m.element(m.any_sort());
		m.xs.clear();
		if (m.pick(2)) m.element(m.any_sort());
		const bool ex = m.pick(3), only_ex = m.pick(2);
		const fid phi = repeated(m, z, from + 1, false, leaves, only_ex);
		compare(g, A, ex ? g.ex({ h }, phi) : g.all({ h }, phi), o, n);
	}
	return n;
}

// --- atomless algebras -------------------------------------------------------------

/// Truth over atomless algebras of `ex h.. ex x.. phi`, phi without
/// quantifiers, h.. applied to terms without operators: some finite powerset
/// has such elements and operators, and the types of a model are enough points.
/// Every set of types is tried as the set of points.
struct powerset_search {
	powerset_search(ir& g, sorted_masks& A, fid phi) : g(g), A(A), phi(phi), op(g) {
		for (vid v : g.fv(phi)) if (!g.is_op(v)) xs.push_back(v);
		apps = op.apps(phi);
	}
	ir& g;
	sorted_masks& A;
	fid phi;
	ops op;
	std::vector<vid> xs{};
	std::vector<tid> apps{};

	using point = uint32_t;
	std::map<sid, std::vector<point>> S;
	std::map<sid, std::map<tid, unsigned>> bit; // variables and applications
	std::map<sid, unsigned> width;

	bool in(tid t, sid s, point p, unsigned cell) {
		const tnode& n = g.terms[t];
		switch (n.k) {
		case tk::zero: return false;
		case tk::one: return true;
		case tk::cst: return (A.mask(n.a, s) >> cell) & 1;
		case tk::var: case tk::app: return (p >> bit.at(s).at(t)) & 1;
		case tk::neg: return !in(n.ch[0], s, p, cell);
		case tk::conj: return in(n.ch[0], s, p, cell) && in(n.ch[1], s, p, cell);
		case tk::disj: return in(n.ch[0], s, p, cell) || in(n.ch[1], s, p, cell);
		default: return in(n.ch[0], s, p, cell) != in(n.ch[1], s, p, cell);
		}
	}
	/// A point is a type and the atom of 2^w its constants are read at.
	bool in(tid t, sid s, point p) { return in(t, s, p, p >> width.at(s)); }

	bool holds(fid f) {
		const fnode n = g.f(f);
		operator_oracle o(g, A);
		switch (n.k) {
		case fk::t: return true;
		case fk::f: return false;
		case fk::eq0: case fk::ne0: {
			const sid s = *o.sort(n.a);
			bool some = false;
			for (point p : S[s]) if (in(n.a, s, p)) some = true;
			return some == (n.k == fk::ne0);
		}
		case fk::conj:
			for (fid c : n.ch) if (!holds(c)) return false;
			return true;
		default:
			for (fid c : n.ch) if (holds(c)) return true;
			return false;
		}
	}
	/// Has h the asked values on the powersets of S? Point by point of the
	/// range: which points of the domain are mapped onto it.
	bool operator_exists(vid h) {
		const sid a = g.vars[h].domain, c = g.vars[h].sort;
		std::vector<tid> mine;
		for (tid t : apps) if (g.t(t).a == h) mine.push_back(t);
		const auto& D = S[a];
		for (point q : S[c]) {
			auto fits = [&](uint32_t from) {
				for (tid t : mine) {
					int hits = 0;
					for (size_t i = 0; i < D.size(); ++i) if ((from >> i) & 1)
						hits += in(g.t(t).ch[0], a, D[i]);
					const bool v = g.vars[h].op == opkind::xhemi ? hits & 1 : hits != 0;
					if (v != in(t, c, q)) return false;
				}
				return true;
			};
			bool some = false;
			if (g.vars[h].op == opkind::hom) {
				for (size_t i = 0; i < D.size(); ++i) some = some || fits(1u << i);
			} else for (uint32_t f = 0; f < (1u << D.size()) && !some; ++f) some = fits(f);
			if (!some) return false;
		}
		return true;
	}
	bool found(const std::vector<sid>& sorts, size_t i) {
		if (i == sorts.size()) {
			if (!holds(phi)) return false;
			for (vid h : g.fv(phi)) if (g.is_op(h) && !operator_exists(h)) return false;
			return true;
		}
		const sid s = sorts[i];
		// the constants have a point at each atom of 2^w; more than one point
		// of the same type changes nothing
		const uint32_t n = A.w[s] << width[s];
		for (uint32_t set = 1; set < (1u << n); ++set) {
			std::vector<point> ps;
			uint32_t cells = 0;
			for (uint32_t p = 0; p < n; ++p) if ((set >> p) & 1) {
				ps.push_back(p);
				cells |= 1u << (p >> width[s]);
			}
			if (cells != A.full(s)) continue;
			S[s] = std::move(ps);
			if (found(sorts, i + 1)) return true;
		}
		return false;
	}
	/// nullopt: too many sets of types.
	std::optional<bool> run() {
		std::vector<sid> sorts;
		for (sid s = 0; s < A.w.size(); ++s) { width[s] = 0; bit[s]; sorts.push_back(s); }
		for (vid v : xs) { const sid s = g.vars[v].sort; bit[s][g.var(v)] = width[s]++; }
		for (tid t : apps) { const sid s = g.vars[g.t(t).a].sort; bit[s][t] = width[s]++; }
		unsigned all = 0;
		for (sid s : sorts) all += A.w[s] << width[s];
		if (all > (rounds() > 1 ? 16u : 12u)) return std::nullopt;
		return found(sorts, 0);
	}
};

/// @p f without its quantifiers `ex`; each variable has a scope of its own.
fid opened(ir& g, fid f) {
	const fnode n = g.f(f);
	if (n.k == fk::ex) return opened(g, n.ch[0]);
	if (n.k != fk::conj && n.k != fk::disj) return f;
	std::vector<fid> m;
	for (fid c : n.ch) m.push_back(opened(g, c));
	return n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
}
/// Truth over atomless algebras of what is left of a sentence without its
/// operators: closed parts `ex x.. phi` under && and ||.
std::optional<bool> value(ir& g, sorted_masks& A, fid f) {
	const fnode n = g.f(f);
	if (n.k == fk::conj || n.k == fk::disj) {
		const bool stop = n.k == fk::disj;
		for (fid c : n.ch) {
			const auto v = value(g, A, c);
			if (!v || *v == stop) return v;
		}
		return !stop;
	}
	return powerset_search(g, A, opened(g, f)).run();
}

/// Closed sentences with one or two operators against the sets of types.
void by_types(const std::vector<std::vector<unsigned>>& over, uint32_t seed) {
	size_t same = 0, truths = 0, large = 0, types = 0;
	for (int i = 0; i < 4000 * rounds(); ++i) {
		sorted_masks A(over[static_cast<size_t>(i) % over.size()], true);
		ir g(A);
		maker m(g, A, seed * 1000003u + static_cast<uint32_t>(i));
		const vid x = m.element(m.any_sort());
		std::vector<vid> all{ x };
		if (m.pick(2)) all.push_back(m.element(m.any_sort()));
		all.push_back(m.operator_(kinds[m.pick(3)]));
		if (!m.pick(3)) all.push_back(m.operator_(kinds[m.pick(3)]));
		const fid phi = m.matrix(2 + m.pick(3), 2 + m.pick(2));
		powerset_search s(g, A, phi);
		const auto want = s.run();
		if (!want) { ++large; continue; }
		operator_options o;
		o.direction = m.pick(2);
		operator_eliminator e(g, A, o);
		const auto r = e.run(g.ex(all, phi));
		REQUIRE(r);
		const auto got = value(g, A, *r);
		REQUIRE(got);
		CHECK_MESSAGE(*got == *want, g.str(phi), " is ", *want, ", not ", g.str(*r));
		types += e.st.types;
		++same;
		truths += *want;
	}
	MESSAGE(same, " compared, ", truths, " true, ", large,
		" too large, ", types, " by types");
	CHECK(same > 1500);
	CHECK(types > 500);
	CHECK(truths > 300);
	CHECK(same - truths > 300);
}

} // namespace

TEST_SUITE("operators") {

TEST_CASE("any formula over finite algebras, every rule") {
	const counts n = random_formulas(1, 1500, {}, 2);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused; direction ",
		n.st.direction, ", values ", n.st.values, ", columns ", n.st.columns,
		"; true at ", n.truths);
	CHECK(n.refused == 0);
	CHECK(n.same > 1000);
	CHECK(n.truths > 300);
}

TEST_CASE("two operators, applied to each other") {
	const counts n = random_formulas(2, 1000, {}, 1, 2);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused");
	CHECK(n.refused == 0);
	CHECK(n.same > 600);
}

TEST_CASE("only the columns") {
	operator_options o;
	o.direction = o.values = o.types = false;
	const counts n = random_formulas(3, 1000, o, 2);
	MESSAGE(n.same, " same, ", n.skipped, " skipped");
	CHECK(n.refused == 0);
	CHECK(n.st.columns > 500);
	CHECK(n.same > 600);
}

TEST_CASE("quantifiers of one name in two scopes") {
	operator_options o;
	auto n = repeated_formulas(21, 1200, o, false);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused,
		" refused; true at ", n.truths);
	CHECK(n.refused == 0);
	CHECK(n.same > 1000);
	n = repeated_formulas(22, 800, o, true);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused");
	CHECK(n.same > 600);
	o.before_columns = 1000;
	n = repeated_formulas(23, 800, o, false);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused");
	CHECK(n.same > 300);
}

// Over atomless algebras the names of the quantifiers do not matter either.
TEST_CASE("quantifiers of one name in two scopes, by types") {
	size_t same = 0, truths = 0, types = 0;
	for (int i = 0; i < 1500 * rounds(); ++i) {
		sorted_masks A(shapes[static_cast<size_t>(i) % 3], true);
		ir g(A);
		const uint32_t from = 24u * 1000003u + 16u * static_cast<uint32_t>(i);
		maker m(g, A, from);
		const vid h = m.operator_(kinds[m.pick(3)]);
		const vid z = m.element(m.any_sort());
		m.xs.clear();
		std::optional<fid> got[2];
		for (bool apart : { false, true }) {
			m.names = 100;
			const fid phi = repeated(m, z, from + 1, apart, false, true);
			operator_eliminator e(g, A);
			got[apart] = e.run(g.ex({ h }, phi));
			types += e.st.types;
			REQUIRE(got[apart]);
			if (*got[apart] != g.T() && *got[apart] != g.F()) got[apart].reset();
		}
		if (!got[0] || !got[1]) continue;
		CHECK(*got[0] == *got[1]);
		++same;
		truths += *got[1] == g.T();
	}
	MESSAGE(same, " the same, ", truths, " true, ", types, " by types");
	CHECK(same > 1000);
	CHECK(truths > 200);
	CHECK(same - truths > 200);
}

TEST_CASE("only the values, with the condition written out") {
	operator_options o;
	o.direction = o.columns = o.types = false;
	const counts n = random_formulas(4, 1500, o, 1);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused");
	CHECK(n.st.values > 500);
	CHECK(n.same > 600);
}

TEST_CASE("only the values, with the condition over selectors") {
	operator_options o;
	o.direction = o.columns = o.types = false;
	o.written = 0;
	const counts n = random_formulas(5, 1000, o, 0);
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused");
	CHECK(n.st.selectors > 300);
	CHECK(n.same > 400);
}

TEST_CASE("only the rule of one direction") {
	operator_options o;
	o.values = o.types = o.columns = false;
	const counts n = random_formulas(6, 3000, o, 2);
	MESSAGE(n.st.direction, " taken");
	CHECK(n.st.direction > 200);
}

TEST_CASE("an operator in a term that is not read stays") {
	sorted_masks A({ 1 });
	ir g(A);
	const vid h = g.new_op("h", opkind::hemi), k = g.new_op("k", opkind::hemi),
		x = g.new_var("x");
	const fid unread = g.ne0(g.leaf(g.new_leaf({ h }))),
		other = g.ne0(g.app(k, { g.var(x) }));
	for (const fid phi : { unread, g.conj(unread, other), g.disj(unread, other) }) {
		operator_eliminator e(g, A);
		CHECK_FALSE(e.run(g.ex({ h, k }, phi)));
		REQUIRE(e.refused);
		CHECK(e.refused->why == operator_refusal::reason::unread);
		CHECK(e.refused->op == "h");
	}
	// the other operator leaves
	operator_eliminator e(g, A);
	const auto r = e.run(g.ex({ k }, g.conj(unread, other)));
	REQUIRE(r);
	CHECK_FALSE(g.mentions(*r, k));
	CHECK(g.mentions(*r, h));
}
TEST_CASE("a refusal has the names of the text") {
	// h and x are free as well, so the bound ones have other names inside
	sorted_masks A({ 1 }, true);
	ir g(A);
	const vid h = g.new_op("h", opkind::hemi), k = g.new_op("k", opkind::hemi),
		x = g.new_var("x");
	const tid hx = g.app(h, { g.var(x) });
	operator_options o;
	o.columns = false;
	for (const bool nested : { false, true }) {
		const tid t = nested ? g.app(k, { hx }) : hx;
		const fid phi = g.conj(g.ne0(hx),
			g.ex({ h, k }, g.all({ x }, g.eq0(g.xr(t, g.var(x))))));
		operator_eliminator e(g, A, o);
		CHECK_FALSE(e.run(phi));
		REQUIRE(e.refused);
		CHECK((e.refused->op == "h" || e.refused->op == "k"));
		CHECK(e.refused->var == "the variable x");
	}
}

TEST_CASE("a long block of quantifiers is written once") {
	// ex x_0 .. x_n over members that hold two neighbours and one far away: each
	// variable has a scope of its own, and no formula is written again for the next
	for (const int n : { 50, 400 }) {
		sorted_masks A({ 1 }, true);
		ir g(A);
		const vid h = g.new_op("h", opkind::hemi), a = g.new_var("a"), z = g.new_var("z");
		std::vector<vid> xs{ h };
		std::vector<tid> x;
		for (int i = 0; i <= n; ++i) {
			xs.push_back(g.new_var("x" + std::to_string(i)));
			x.push_back(g.var(xs.back()));
		}
		std::vector<fid> m{ g.all({ z }, g.eq0(g.conj(g.app(h, { g.var(z) }),
			g.neg(g.var(a))))) };
		for (size_t i = 0; i + 1 < x.size(); ++i) m.push_back(g.disj(
			g.eq0(g.xr(x[i], x[i + 1])), g.ne0(x[i * 7 % (x.size() - 1)])));
		const fid phi = g.ex(xs, g.conj(m));
		const size_t before = g.formulas.size();
		operator_eliminator e(g, A);
		REQUIRE(e.run(phi));
		CHECK(g.formulas.size() - before < 3 * static_cast<size_t>(n));
	}
}

TEST_CASE("values in terms that are not read") {
	const counts n = named_formulas(7, 2000, {});
	MESSAGE(n.same, " same, ", n.skipped, " skipped, ", n.refused, " refused; true at ",
		n.truths);
	CHECK(n.refused == 0);
	CHECK(n.same > 1500);
	operator_options o;
	o.columns = false;
	const counts v = named_formulas(8, 2000, o);
	MESSAGE(v.same, " same, ", v.skipped, " skipped, ", v.refused, " refused");
	CHECK(v.st.values > 800);
	CHECK(v.same > 1200);
}

TEST_CASE("the values that an operator can have, every choice of them") {
	// h(t_1) = y_1 && .. for all t, y of small algebras: the condition
	// against the operators
	for (const auto& w : shapes) for (opkind k : kinds) for (int n = 1; n <= 3; ++n) {
		sorted_masks A(w);
		ir g(A);
		const sid c = static_cast<sid>(w.size() - 1);
		if (n == 3 && A.w[0] * A.w[c] > 2) continue;
		for (size_t written : { size_t(512), size_t(0) }) {
			const vid h = g.new_op("h", k, 0, c);
			op_table t{ h, {}, {} };
			std::vector<fid> eqs;
			for (int i = 0; i < n; ++i) {
				const vid x = g.fresh("t", 0), y = g.fresh("y", c);
				t.at.push_back(g.var(x));
				t.value.push_back(g.var(y));
				eqs.push_back(g.eq(g.app(h, { g.var(x) }), g.var(y)));
			}
			operator_options o;
			o.written = written;
			operator_eliminator e(g, A, o);
			const fid some = g.ex({ h }, g.conj(eqs)), cond = e.condition(t);
			operator_oracle a(g, A, 1u << 30);
			a.env.resize(g.vars.size());
			const std::vector<vid> free(g.fv(some).begin(), g.fv(some).end());
			bool differs = false;
			std::function<bool(size_t)> walk = [&](size_t i) {
				if (i < free.size()) return a.any_value(free[i],
					[&] { return walk(i + 1); });
				return differs = a.eval(some) != a.eval(cond);
			};
			walk(0);
			CHECK_FALSE(a.gave_up);
			CHECK_MESSAGE(!differs, "kind ", int(k), ", ", n, " values");
		}
	}
}

TEST_CASE("closed sentences over one atomless algebra, by types") {
	by_types({ { 1 }, { 2 } }, 77);
}

TEST_CASE("closed sentences over two atomless algebras, by types") {
	by_types({ { 1, 1 }, { 2, 1 }, { 1, 2 } }, 78);
}

} // TEST_SUITE

} // namespace idni::tau_lang::second_order::test
