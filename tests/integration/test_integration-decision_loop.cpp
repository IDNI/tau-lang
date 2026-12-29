// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The one loop that takes quantifiers out of a formula without time
// (src/decision_loop.h). The right answers come from the meaning and not from
// the engine: a Boolean equation holds when it holds at every point, so a
// variable is, at each point, in or out. An element of bv[n] has n points. An
// element of an atomless algebra has regions, and a region can also be cut in
// two, one part in and one part out.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "test_anti_prenex_helpers.h"
#include "decision_loop.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace ap = idni::tau_lang::anti_prenexing;
namespace dl = idni::tau_lang::decision_loop;

namespace {

// --- the meaning --------------------------------------------------------------

/// Points or regions, each with the variables that hold there, a bit for each.
struct world {
	std::vector<unsigned> at;
	bool cuts = false;     ///< can a region be cut in two?
};

struct algebra {
	std::string type;
	size_t points;         ///< 0 for an atomless algebra
	world start() const {
		return { std::vector<unsigned>(points ? points : 1), !points };
	}
};

const std::vector<algebra>& algebras() {
	static const std::vector<algebra> all{
#ifdef TAU_PACK_HAS_BA_BV
		{ "bv[1]", 1 }, { "bv[2]", 2 }, { "bv[3]", 3 },
#endif
#ifdef TAU_PACK_HAS_BA_SBF
		{ "sbf", 0 },
#endif
	};
	return all;
}

/// A term is a sum of products, and 2v + 1 stands for the complement of the
/// variable v.
using products = std::vector<std::vector<unsigned>>;

struct formula {
	enum { zero, nonzero, conj, disj, ex, all } kind;
	products sum{};
	std::vector<formula> parts{};
	unsigned v = 0;
};

bool in(const products& sum, unsigned point) {
	return std::ranges::any_of(sum, [point](const auto& p) {
		return std::ranges::all_of(p, [point](unsigned l) {
			return (point >> l / 2 & 1u) != (l & 1u); }); });
}

/// Is there an element v that makes @p good true? The points from @p i on are
/// still to be chosen, the others are in @p next.
bool some(const world& w, unsigned v, const auto& good, world next = {},
	size_t i = 0)
{
	if (i == 0) next.cuts = w.cuts;
	if (i == w.at.size()) return good(next);
	for (int way = 0; way < (w.cuts ? 3 : 2); ++way) {
		world n = next;
		if (way != 1) n.at.push_back(w.at[i]);
		if (way != 0) n.at.push_back(w.at[i] | 1u << v);
		if (some(w, v, good, std::move(n), i + 1)) return true;
	}
	return false;
}

bool holds(const formula& f, const world& w) {
	auto part = [&w](const formula& p) { return holds(p, w); };
	auto met = [&f](unsigned p) { return in(f.sum, p); };
	switch (f.kind) {
	case formula::zero: return std::ranges::none_of(w.at, met);
	case formula::nonzero: return std::ranges::any_of(w.at, met);
	case formula::conj: return std::ranges::all_of(f.parts, part);
	case formula::disj: return std::ranges::any_of(f.parts, part);
	case formula::ex: return some(w, f.v, [&f](const world& n) {
		return holds(f.parts[0], n); });
	default: return !some(w, f.v, [&f](const world& n) {
		return !holds(f.parts[0], n); });
	}
}

// --- the same formula as Tau reads it -------------------------------------------

std::string variable(unsigned v, const std::string& type) {
	return "v" + std::to_string(v) + ":" + type;
}

std::string text(const formula& f, const std::string& type) {
	auto joined = [](const auto& xs, const std::string& op, auto each) {
		std::string s;
		for (const auto& x : xs) s += (s.empty() ? "" : op) + each(x);
		return "(" + s + ")";
	};
	auto literal = [&type](unsigned l) {
		return variable(l / 2, type) + (l & 1u ? "'" : ""); };
	auto product = [&](const auto& p) { return joined(p, " & ", literal); };
	auto part = [&type](const formula& p) { return text(p, type); };
	switch (f.kind) {
	case formula::zero: return "(" + joined(f.sum, " | ", product) + " = 0)";
	case formula::nonzero: return "(" + joined(f.sum, " | ", product) + " != 0)";
	case formula::conj: return joined(f.parts, " && ", part);
	case formula::disj: return joined(f.parts, " || ", part);
	default: return (f.kind == formula::ex ? "(ex " : "(all ")
		+ variable(f.v, type) + " " + part(f.parts[0]) + ")";
	}
}

/// Formulas of a fixed seed. The generator's own numbers are used and none of
/// the library's distributions, which differ from one library to another.
struct source {
	std::mt19937 rng;
	unsigned below(unsigned n) { return static_cast<unsigned>(rng() % n); }

	formula atom(unsigned vars) {
		formula f{ below(2) ? formula::zero : formula::nonzero };
		for (unsigned i = 1 + below(2); i--; ) {
			std::vector<unsigned> p;
			for (unsigned v = 0; v < vars; ++v)
				if (const unsigned way = below(3)) p.push_back(2 * v + way - 1);
			// one number at a time: operands have no fixed order
			if (p.empty()) p.push_back(2 * below(vars));
			f.sum.push_back(std::move(p));
		}
		return f;
	}

	/// A formula over the variables below @p vars that binds up to @p more.
	formula any(unsigned vars, unsigned more, unsigned size) {
		if (more && (!vars || !below(3))) {
			formula f{ below(2) ? formula::ex : formula::all };
			f.v = vars;
			f.parts.push_back(any(vars + 1, more - 1, size));
			return f;
		}
		if (!size || !below(4)) return atom(vars);
		formula f{ below(2) ? formula::conj : formula::disj };
		for (unsigned i = 2 + below(2); i--; )
			f.parts.push_back(any(vars, more, size - 1));
		return f;
	}

	/// A conjunction of literals.
	formula clause(unsigned vars) {
		formula f{ formula::conj };
		for (unsigned i = 2 + below(3); i--; ) f.parts.push_back(atom(vars));
		return f;
	}
};

// --- the answers of the loop -----------------------------------------------------

tref parse(const std::string& s) {
	INFO(s);
	auto r = get_nso_rr((s + ".").c_str());
	REQUIRE(r.has_value());
	return r.value().main->get();
}

tref loop(tref fm) {
	auto r = dl::normalize<node_t>(fm);
	REQUIRE(r.has_value());
	return r.value();
}

void check_truth(tref got, bool right) {
	INFO(tau::get(got).to_str());
	CHECK((right ? tau::get(got).equals_T() : tau::get(got).equals_F()));
}

void check(const std::string& question, bool right) {
	INFO(question);
	check_truth(loop(parse(question)), right);
}

bool binds(tref n) {
	return tau::get(n).find_top(is_child_quantifier<node_t>) != nullptr;
}

/// A clause as the projection takes it.
struct question {
	ap::block X;
	trefs clause;
};

std::optional<question> taken_apart(const std::string& s) {
	const tref n = tau::trim_right_sibling(parse(s));
	if (!is_child_quantifier<node_t>(n)) return {};
	const auto q = ap::collect_run<node_t>(n);
	const tref b = ap::prepare_terms<node_t>(normalised(q.matrix));
	const ap::block X = ap::fv_intersect<node_t>(b, q.vars);
	if (X.empty()) return {};
	return question{ X, is_child<node_t>(b, tau::wff_or) ? trefs{ b }
		: ap::members<node_t>(b) };
}

TEST_SUITE("decision loop: elements") {

TEST_CASE("Random sentences have the truth that the points give them") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) {
		source s{ std::mt19937(1) };
		size_t yes = 0;
		constexpr size_t n = 150;
		for (size_t i = 0; i < n; ++i) {
			const formula f = s.any(0, 3, 3);
			const bool right = holds(f, a.start());
			yes += right;
			check(text(f, a.type), right);
		}
		// Neither answer can be right for all of them.
		CHECK(yes > n / 10);
		CHECK(yes < n - n / 10);
	}
}

// Every certificate and the general step are held to the same table: the truth
// of `ex v0 ex v1 clause` for the values of the parameters v2 and v3. So they
// have the same answer where they answer.
TEST_CASE("Each certificate gives the answer of the general step") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	std::map<std::string, size_t> fits;
	for (const auto& a : algebras()) {
		// The two parts of a cut stand for the points of the parameters.
		const size_t points = a.points ? a.points : 2;
		const size_t type = find_ba_type<node_t>(
			parse(variable(0, a.type) + " = 0"));
		tref cut = nullptr;
#ifdef TAU_PACK_HAS_BA_SBF
		if (!a.points) cut = parse_bf_or_fail("{p}:sbf");
#endif
		auto value = [&](size_t i) {
			if (!cut) return pack_value_constant<node_t>(type, i);
			return i == 0 ? tau::_0(type) : i == 1 ? cut
				: i == 2 ? tau::build_bf_neg(cut) : tau::_1(type);
		};
		auto check_table = [&](tref got, const formula& right) {
			CHECK_FALSE(binds(got));
			for (size_t c = 0; c < size_t{1} << points; ++c)
			for (size_t d = 0; d < size_t{1} << points; ++d) {
				CAPTURE(c);
				CAPTURE(d);
				world w{ std::vector<unsigned>(points), !a.points };
				for (size_t p = 0; p < points; ++p)
					w.at[p] = static_cast<unsigned>(
						(c >> p & 1) << 2 | (d >> p & 1) << 3);
				subtree_map<node_t, tref> by;
				by.emplace(tau::build_variable("v2", type), value(c));
				by.emplace(tau::build_variable("v3", type), value(d));
				check_truth(loop(ap::subst_var<node_t>(got, by)),
					holds(right, w));
			}
		};
		source s{ std::mt19937(2) };
		for (size_t i = 0; i < 40; ++i) {
			const formula matrix = s.clause(4);
			const formula f{ formula::ex, {}, { formula{ formula::ex, {},
				{ matrix }, 1 } }, 0 };
			const std::string written = text(f, a.type);
			INFO(written);
			const auto q = taken_apart(written);
			if (!q) continue;
			auto finished = [](tref n) {
				return term_handle<node_t>::convert_to_tau_terms(n); };
			dl::projector<node_t> general;
			general.asked = {};
			const auto r = general.project(q->X,
				ap::simplified_and_join<node_t>(q->clause));
			REQUIRE(r.has_value());
			check_table(finished(*r), f);
			for (const auto& c : dl::certificates<node_t>()) {
				CAPTURE(c.name);
				auto x = ap::ctx<node_t>::for_component(q->X, false);
				const auto by = c.ask(q->clause, q->X, x);
				if (!by) continue;
				++fits[c.name];
				check_table(finished(*by), f);
			}
		}
	}
	for (const auto& c : dl::certificates<node_t>()) {
		CAPTURE(c.name);
		CHECK(fits[c.name] > 0);
	}
}

#ifdef TAU_PACK_HAS_BA_SBF
TEST_CASE("Sentences over an algebra without atoms") {
	bdd_init<Bool>();
	// x holds all of a and is out of b, and c is cut in two by it
	check("all a:sbf all b:sbf all c:sbf ((ex x:sbf ex y:sbf ((x & y') = 0 "
		"&& ((y & a) != 0 || (x & b) = 0) && (x & c) != 0)) "
		"<-> ((a != 0 && c != 0) || (c & b') != 0))", true);
	// two inequations share a region, however small it is
	check("all a:sbf all b:sbf ((ex x:sbf ((x & a) != 0 && (x' & b) != 0)) "
		"<-> (a != 0 && b != 0))", true);
	check("all x:sbf all y:sbf (((x & y | x & y') = 0) <-> x = 0)", true);
	check("all x:sbf all y:sbf ((((x | y) = 0) && x = 0 && y = 0) "
		"<-> (x = 0 && y = 0))", true);
	check("ex x:sbf all y:sbf ((x & y) = 0 || (x & y') = 0)", true);
	check("ex x:sbf (x != 0 && all y:sbf ((x & y) = 0 || (x & y') = 0))", false);
}
#endif

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("Sentences over words") {
	check("ex x:bv[2] x + {3} = 0", true);
	check("ex x:bv[2] (x + x = {2} && x & {1} = 0)", false);
	// 0 and 1 are the squares of two bits, and 3 is none
	check("ex x:bv[2] x * x + {1} = 0", false);
	check("ex x:bv[2] ({1} < x && x < {2})", false);
	// one atom cannot be on both sides of x
	check("ex a:bv[1] ex x:bv[1] ((x & a) != 0 && (x' & a) != 0)", false);
	check("ex a:bv[1] ex y:bv[1] ex x:bv[1] ((x & a) != 0 "
		"&& ((x ^ y) & a) != 0)", true);
	check("all a:bv[2] all b:bv[2] ((ex x:bv[2] ((x & a) != 0 "
		"&& (x' & b) != 0)) <-> (a != 0 && b != 0 "
		"&& !((a | b) = {1}) && !((a | b) = {2})))", true);
}

// Each of these keeps a quantifier when a rule ends at a number of
// inequations or of cases.
TEST_CASE("Families with parameters lose their quantifier at every size") {
	auto name = [](size_t i) { return "a" + std::to_string(i) + ":bv[4]"; };
	const size_t type = bv_type_id<node_t>(4);
	source s{ std::mt19937(3) };
	for (size_t m : { 4, 8, 12 }) for (bool order : { true, false }) {
		CAPTURE(m);
		CAPTURE(order);
		std::string body;
		for (size_t i = 0; i < m; ++i) {
			if (i) body += " && ";
			// x outside of [aᵢ, aᵢ₊₁], or a part of aᵢ in x or in x′
			body += order ? "(x:bv[4] < " + name(i) + " || x:bv[4] > "
					+ name((i + 1) % m) + ")"
				: "(x:bv[4]" + std::string(i % 2 ? "'" : "") + " & "
					+ name(i) + ") != 0";
		}
		const tref got = loop(parse("ex x:bv[4] (" + body + ")"));
		REQUIRE_FALSE(binds(got));
		for (size_t k = 0; k < 12; ++k) {
			std::vector<unsigned> a(m);
			subtree_map<node_t, tref> by;
			for (size_t i = 0; i < m; ++i) {
				a[i] = s.below(16);
				by.emplace(tau::build_variable("a" + std::to_string(i), type),
					pack_value_constant<node_t>(type, a[i]));
			}
			bool right = false;
			for (unsigned x = 0; x < 16; ++x) {
				bool all = true;
				for (size_t i = 0; i < m; ++i) all = all && (order
					? x < a[i] || x > a[(i + 1) % m]
					: ((i % 2 ? ~x : x) & a[i] & 15u) != 0);
				right = right || all;
			}
			CAPTURE(k);
			check_truth(loop(ap::subst_var<node_t>(got, by)), right);
		}
	}
}

TEST_CASE("What a time limit cut short is asked again") {
	const auto q = taken_apart("ex x:bv[2] ex y:bv[2] ((x & y) != 0 "
		"&& (x & y') != 0 && (x' | a:bv[2]) != 0)");
	REQUIRE(q.has_value());
	const tref b = ap::simplified_and_join<node_t>(q->clause);
	dl::projector<node_t> p;
	{
		const ap::call_scope none(std::chrono::steady_clock::duration::zero());
		const auto r = p.project(q->X, b);
		REQUIRE(r.has_value());
		CHECK(binds(*r));
	}
	const auto r = p.project(q->X, b);
	REQUIRE(r.has_value());
	CHECK_FALSE(binds(*r));
}
#endif

} // TEST_SUITE

} // namespace
