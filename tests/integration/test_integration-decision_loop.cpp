// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The one loop that takes quantifiers out of a formula without time
// (src/decision_loop.h). The right answers come from the meaning and not from
// the engine: a Boolean equation holds when it holds at every point, so a
// variable is, at each point, in or out. An element of bv[n] has n points. An
// element of an atomless algebra has regions, and a region can also be cut in
// two, one part in and one part out. A function of k places is the 2ᵏ elements
// that it has at 0 and 1: at a point its arguments are in or out, and that says
// which of them is asked.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "test_anti_prenex_helpers.h"
#include "decision_loop.h"
#include "unit/second_order_oracle.h"
#include "unit/any_assignment.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ap = idni::tau_lang::anti_prenexing;
namespace dl = idni::tau_lang::decision_loop;
namespace so = idni::tau_lang::second_order;
/// The generator and the enumeration of the rules for functions.
namespace tables = idni::tau_lang::second_order::test;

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

/// A function of k places has the variables v to v + 2ᵏ - 1, its values at the
/// corners in the usual order, the first argument changing fastest. A meet of
/// nothing is 1 and a join of nothing is 0.
struct term {
	enum { var, neg, meet, join, call } kind;
	unsigned v = 0;
	std::vector<term> parts{};
};

struct formula {
	enum { zero, nonzero, conj, disj, ex, all } kind;
	term of{ term::join };
	std::vector<formula> parts{};
	unsigned v = 0, places = 0;
};

bool in(const term& t, unsigned point) {
	auto part = [point](const term& p) { return in(p, point); };
	switch (t.kind) {
	case term::var: return point >> t.v & 1u;
	case term::neg: return !part(t.parts[0]);
	case term::meet: return std::ranges::all_of(t.parts, part);
	case term::join: return std::ranges::any_of(t.parts, part);
	default: {
		unsigned corner = 0;
		for (size_t i = 0; i < t.parts.size(); ++i)
			corner |= (part(t.parts[i]) ? 1u : 0u) << i;
		return point >> (t.v + corner) & 1u;
	}
	}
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

/// The same for the @p n variables from v on.
bool some_of(const world& w, unsigned v, unsigned n, const auto& good) {
	return n ? some(w, v, [&](const world& next) {
		return some_of(next, v + 1, n - 1, good); }) : good(w);
}

bool holds(const formula& f, const world& w) {
	auto part = [&w](const formula& p) { return holds(p, w); };
	auto met = [&f](unsigned p) { return in(f.of, p); };
	switch (f.kind) {
	case formula::zero: return std::ranges::none_of(w.at, met);
	case formula::nonzero: return std::ranges::any_of(w.at, met);
	case formula::conj: return std::ranges::all_of(f.parts, part);
	case formula::disj: return std::ranges::any_of(f.parts, part);
	case formula::ex: return some_of(w, f.v, 1u << f.places,
		[&f](const world& n) { return holds(f.parts[0], n); });
	default: return !some_of(w, f.v, 1u << f.places,
		[&f](const world& n) { return !holds(f.parts[0], n); });
	}
}

// --- the same formula as Tau reads it -------------------------------------------

std::string variable(unsigned v, const std::string& type) {
	return "v" + std::to_string(v) + ":" + type;
}

std::string text(const term& t, const std::string& type);
std::string text(const formula& f, const std::string& type);

std::string joined(const auto& xs, const std::string& op, const std::string& type) {
	std::string s;
	for (const auto& x : xs) s += (s.empty() ? "" : op) + text(x, type);
	return "(" + s + ")";
}

std::string text(const term& t, const std::string& type) {
	switch (t.kind) {
	case term::var: return variable(t.v, type);
	case term::neg: return text(t.parts[0], type) + "'";
	case term::meet: return t.parts.empty() ? "1" : joined(t.parts, " & ", type);
	case term::join: return t.parts.empty() ? "0" : joined(t.parts, " | ", type);
	default: return "f" + std::to_string(t.v) + joined(t.parts, ", ", type);
	}
}

std::string text(const formula& f, const std::string& type) {
	switch (f.kind) {
	case formula::zero: return "(" + text(f.of, type) + " = 0)";
	case formula::nonzero: return "(" + text(f.of, type) + " != 0)";
	case formula::conj: return joined(f.parts, " && ", type);
	case formula::disj: return joined(f.parts, " || ", type);
	default: return (f.kind == formula::ex ? "(ex " : "(all ")
		+ (f.places ? "f" + std::to_string(f.v) + ":bf<" + type + ">["
			+ std::to_string(f.places) + "->1]" : variable(f.v, type))
		+ " " + text(f.parts[0], type) + ")";
	}
}

/// The variables around a place, and the number of the next one.
struct scope {
	std::vector<unsigned> elements{};
	std::vector<std::pair<unsigned, unsigned>> functions{}; ///< with the places
	unsigned next = 0;
	bool empty() const { return elements.empty() && functions.empty(); }
};

/// The first @p n variables, all of them elements.
scope elements(unsigned n) {
	scope s;
	while (s.next < n) s.elements.push_back(s.next++);
	return s;
}

/// Formulas of a fixed seed. The generator's own numbers are used and none of
/// the library's distributions, which differ from one library to another. Each
/// statement takes one number at a time: operands have no fixed order.
struct source {
	std::mt19937 rng;
	bool functions = false;
	unsigned below(size_t n) { return static_cast<unsigned>(rng() % n); }

	term argument(const scope& s, bool nested) {
		const unsigned way = below(nested ? 5 : 4);
		if (way == 4) return call(s, false);
		if (way == 0 || s.elements.empty())
			return { below(2) ? term::meet : term::join };
		const term x{ term::var, s.elements[below(s.elements.size())] };
		return way == 1 ? term{ term::neg, 0, { x } } : x;
	}
	term call(const scope& s, bool nested = true) {
		const auto [v, places] = s.functions[below(s.functions.size())];
		term t{ term::call, v };
		for (unsigned i = 0; i < places; ++i)
			t.parts.push_back(argument(s, nested));
		return t;
	}
	formula atom(const scope& s) {
		formula f{ below(2) ? formula::zero : formula::nonzero };
		for (unsigned i = 1 + below(2); i--; ) {
			term p{ term::meet };
			auto put = [&p](unsigned way, term t) {
				p.parts.push_back(way == 1 ? std::move(t)
					: term{ term::neg, 0, { std::move(t) } }); };
			for (unsigned v : s.elements)
				if (const unsigned way = below(3)) put(way, { term::var, v });
			for (size_t c = 0; c < s.functions.size(); ++c)
				if (const unsigned way = below(3)) put(way, call(s));
			if (p.parts.empty()) p.parts.push_back(s.elements.empty() ? call(s)
				: term{ term::var, s.elements[below(s.elements.size())] });
			f.of.parts.push_back(std::move(p));
		}
		return f;
	}

	/// A formula that binds up to @p more variables one inside another.
	formula any(scope s, unsigned more, unsigned size) {
		if (more && (s.empty() || !below(3))) {
			formula f{ below(2) ? formula::ex : formula::all };
			f.v = s.next;
			if (functions) f.places = below(3);
			if (1u << f.places > more) f.places = 0;
			if (f.places) s.functions.emplace_back(f.v, f.places);
			else s.elements.push_back(f.v);
			s.next += 1u << f.places;
			more -= 1u << f.places;
			f.parts.push_back(any(std::move(s), more, size));
			return f;
		}
		if (!size || !below(4)) return atom(s);
		formula f{ below(2) ? formula::conj : formula::disj };
		for (unsigned i = 2 + below(2); i--; )
			f.parts.push_back(any(s, more, size - 1));
		return f;
	}

	/// A conjunction of literals.
	formula clause(unsigned vars) {
		formula f{ formula::conj };
		for (unsigned i = 2 + below(3); i--; )
			f.parts.push_back(atom(elements(vars)));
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

/// @p s with the name of a type for each `$`.
std::string over(std::string s, const std::string& type) {
	for (size_t i = 0; (i = s.find('$', i)) != std::string::npos; i += type.size())
		s.replace(i, 1, type);
	return s;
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

/// The truth of @p n sentences that bind up to @p more variables, by @p answer.
void check_random(const algebra& a, source s, unsigned more, size_t n, auto answer) {
	size_t yes = 0;
	for (size_t i = 0; i < n; ++i) {
		const formula f = s.any({}, more, 3);
		const std::string written = text(f, a.type);
		INFO(written);
		const bool right = holds(f, a.start());
		yes += right;
		check_truth(answer(parse(written)), right);
	}
	// Neither answer can be right for all of them.
	CHECK(yes > n / 10);
	CHECK(yes < n - n / 10);
}

TEST_SUITE("decision loop: elements") {

TEST_CASE("Random sentences have the truth that the points give them") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras())
		check_random(a, { std::mt19937(1) }, 3, 150, loop);
}

/// Is the certificate one for finite types, where inequations compete for atoms?
bool about_atoms(std::string_view name) {
	return name == "one by one" || name == "finite clause" || name == "count";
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
		// Many of the answers to one question are the same formula.
		subtree_unordered_set<node_t> checked;
		auto check_table = [&](tref got, const formula& right) {
			if (!checked.insert(got).second) return;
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
			checked.clear();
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
				CHECK((a.points || !about_atoms(c.name)));
				++fits[c.name];
				check_table(finished(*by), f);
			}
		}
	}
	for (const auto& c : dl::certificates<node_t>()) {
#ifndef TAU_PACK_HAS_BA_BV
		if (about_atoms(c.name)) continue;
#endif
		CAPTURE(c.name);
		CHECK(fits[c.name] > 0);
	}
}

#ifdef TAU_PACK_HAS_BA_SBF
TEST_CASE("Sentences over an algebra without atoms") {
	bdd_init<Bool>();
	// x meets c, and y holds x: y meets a too, or x keeps out of b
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
/// The answer @p got to a question about the parameters a0 to aₘ₋₁ of type bv[4],
/// for twelve choices of their values: it is T where @p right holds of them.
void check_at_values(tref got, size_t m, source& s, const auto& right) {
	REQUIRE_FALSE(binds(got));
	const size_t type = bv_type_id<node_t>(4);
	for (size_t k = 0; k < 12; ++k) {
		CAPTURE(k);
		std::vector<unsigned> a(m);
		subtree_map<node_t, tref> by;
		for (size_t i = 0; i < m; ++i) {
			a[i] = s.below(16);
			by.emplace(tau::build_variable("a" + std::to_string(i), type),
				pack_value_constant<node_t>(type, a[i]));
		}
		check_truth(loop(ap::subst_var<node_t>(got, by)), right(a));
	}
}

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

// For each of these families the quantifier is removed at each of the sizes tried (4, 8 and 12).
TEST_CASE("Families with parameters lose their quantifier at every size") {
	auto name = [](size_t i) { return "a" + std::to_string(i) + ":bv[4]"; };
	source s{ std::mt19937(3) };
	for (size_t m : { 4u, 8u, 12u }) for (bool order : { true, false }) {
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
		check_at_values(loop(parse("ex x:bv[4] (" + body + ")")), m, s,
			[&](const std::vector<unsigned>& a) {
				for (unsigned x = 0; x < 16; ++x) {
					bool all = true;
					for (size_t i = 0; i < m; ++i) all = all && (order
						? x < a[i] || x > a[(i + 1) % m]
						: ((i % 2 ? ~x : x) & a[i] & 15u) != 0);
					if (all) return true;
				}
				return false;
			});
	}
}

// The first two disjunctions stand in the third one as well. A rule that makes the first two disjunctions smaller when they stand alone does not change them inside the third one.
TEST_CASE("A disjunction that stands inside another one too") {
	auto part = [](size_t i) { return "(x & a" + std::to_string(i) + ":bv[4]) "; };
	const std::string first = "(" + part(0) + "!= 0 || " + part(1) + "= 0 || "
			+ part(2) + "= 0)",
		second = "(" + part(0) + "!= 0 || " + part(3) + "= 0 || " + part(4)
			+ "= 0)";
	source s{ std::mt19937(9) };
	check_at_values(loop(parse("ex x:bv[4] (" + first + " && " + second + " && ("
		+ part(5) + "= 0 || (" + part(6) + "= 0 && " + first + " && " + second
		+ ")) && (" + part(0) + "= 0 || " + part(7) + "= 0) && " + part(8)
		+ "!= 0 && (x' & a1:bv[4]) != 0)")), 9, s,
		[](const std::vector<unsigned>& a) {
			for (unsigned x = 0; x < 16; ++x) {
				auto no = [&](size_t i) { return (x & a[i]) == 0; };
				const bool one = !no(0) || no(1) || no(2),
					two = !no(0) || no(3) || no(4);
				if (one && two && (no(5) || no(6)) && (no(0) || no(7))
					&& !no(8) && (~x & a[1]) != 0) return true;
			}
			return false;
		});
}

tref for_a_reader(tref fm) {
	return term_handle<node_t>::convert_to_tau_terms(
		dl::project_elements<node_t>(normalised(fm),
			ap::keep_no_functional<node_t>));
}

// A formula that is read may keep a quantifier, and it means the same.
TEST_CASE("What is written for a reader has the truth of the question") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras())
		check_random(a, { std::mt19937(12) }, 3, 150,
			[](tref n) { return loop(for_a_reader(n)); });
}

// The pass counts no atoms and lists no values, and it reads nothing inside a
// temporal operator.
TEST_CASE("A clause is written for a reader as the pass writes it") {
	const std::string count = "ex x:bv[8] ((x & a:bv[8]) != 0 && (x' & b:bv[8]) != 0)";
	for (const std::string& s : { count, "all y:bv[8] (y != b:bv[8] || " + count + ")",
		std::string("ex x:bv[8] x * y:bv[8] = { 6 }:bv[8]"),
		std::string("all x:bv[8] ((x & a:bv[8]) = 0 || (x' & b:bv[8]) = 0)"),
		std::string("ex x:bv[8] ((x & a:bv[8]) != 0 "
			"&& (sometimes o1[t]:bv[8] = x))") })
	{
		INFO(s);
		const tref fm = normalised(parse(s)), own = for_a_reader(fm),
			pass = term_handle<node_t>::convert_to_tau_terms(
				ap::process_all_blocks<node_t>(fm,
					ap::keep_no_functional<node_t>));
		INFO(tau::get(own).to_str());
		CHECK(tau::subtree_equals(own, pass));
	}
	CHECK(binds(for_a_reader(parse(count))));
	CHECK_FALSE(binds(loop(parse(count))));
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

TEST_CASE("A time limit that ends the loop is in the report") {
	const tref fm = parse("ex x:bv[2] ex y:bv[2] ((x & y) != 0 "
		"&& (x & y') != 0 && (x' | a:bv[2]) != 0)");
	const ap::call_scope none(std::chrono::steady_clock::duration::zero());
	auto r = dl::normalize<node_t>(fm);
	REQUIRE(r.has_value());
	CHECK(binds(r.value()));
	const auto& rep = r.report();
	CHECK(std::ranges::any_of(rep.nodes(), [&rep](const auto& n) {
		return n.tag == code::warning
			&& node_attr_value(rep, n, tau_lang::label::limit); }));
}
#endif

/// For i from 1 to 24 the rule that x = i makes y the half of i, rounded down. Its
/// 24 disjunctions have 2²⁴ cases. @p value writes a number as a constant.
std::string rules_about_x(const auto& value) {
	std::string s;
	for (size_t i = 1; i <= 24; ++i) s += (i > 1 ? " && " : "")
		+ ("(x = " + value(i) + " -> y = " + value(i / 2) + ")");
	return "(" + s + ")";
}

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("A point of an order leaves all disjunctions at once") {
	auto value = [](size_t i) { return "{" + std::to_string(i) + "}:qlt"; };
	const std::string rules = rules_about_x(value);
	check("all y:qlt ex x:qlt " + rules, true);
	check("all y:qlt ((ex x:qlt (x >= " + value(4) + " && x <= " + value(4)
		+ " && " + rules + ")) <-> y = " + value(2) + ")", true);
	std::string named;
	for (size_t i = 1; i <= 24; ++i)
		named += (i > 1 ? " || x = " : "x = ") + value(i);
	check("ex y:qlt ex x:qlt ((" + named + ") && y > " + value(24) + " && "
		+ rules + ")", false);
}
#endif

#ifdef TAU_PACK_HAS_BA_STR
TEST_CASE("A string leaves all disjunctions at once") {
	auto value = [](size_t i) { return "{\"" + std::to_string(i) + "\"}:str"; };
	const std::string rules = rules_about_x(value);
	check("all y:str ex x:str " + rules, true);
	check("all y:str ((ex x:str ((x = " + value(6) + " || x = " + value(7)
		+ ") && " + rules + ")) <-> y = " + value(3) + ")", true);
}
#endif

} // TEST_SUITE

using rule_options = so::elimination_options;

/// The switches of the rules for functions.
const std::vector<bool rule_options::*> switches{
	&rule_options::own, &rule_options::constant, &rule_options::dropped,
	&rule_options::colouring, &rule_options::naming, &rule_options::tuple,
	&rule_options::pairs, &rule_options::pinned, &rule_options::closure,
	&rule_options::inequations, &rule_options::prefix, &rule_options::horn,
	&rule_options::horn_clauses, &rule_options::fold, &rule_options::open,
};

/// The switch @p k alone, none of them for the first number past the last.
rule_options only(size_t k) {
	rule_options o;
	for (const auto on : switches) o.*on = false;
	if (k == switches.size()) return o;
	o.*switches[k] = true;
	// tuple and pairs act inside the row of the bounds, which has no switch of its own and starts only when pinned, naming or inequations is on; so inequations is switched on with them.
	if (switches[k] == &rule_options::tuple || switches[k] == &rule_options::pairs)
		o.inequations = true;
	return o;
}

/// How many variables a sentence with functions binds one inside another. The
/// number of worlds that the oracle walks over grows with it.
unsigned room(const algebra& a) {
	return a.points ? 7 - static_cast<unsigned>(a.points) : 4;
}

TEST_SUITE("decision loop: functions") {

TEST_CASE("The rows that the loop treats by their name are there") {
	const auto rows = dl::function_loop::rules();
	for (std::string_view name : { "parts", "ex in front", "lifting", "flatten" }) {
		CAPTURE(name);
		CHECK(std::ranges::count_if(rows, [name](const auto& r) {
			return name == r.name; }) == 1);
	}
	CHECK(std::string_view(rows.back().name) == "coefficients");
}

TEST_CASE("Random sentences over functions have the truth of the points") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras())
		check_random(a, { std::mt19937(4), true }, room(a), 100, loop);
}

TEST_CASE("Each rule for functions gives the answer of the last one") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) {
		source s{ std::mt19937(5), true };
		for (size_t i = 0; i < 20; ++i) {
			const formula f = s.any({}, room(a), 3);
			const std::string written = text(f, a.type);
			INFO(written);
			const bool right = holds(f, a.start());
			const tref asked = parse(written);
			for (size_t k = 0; k <= switches.size(); ++k) {
				CAPTURE(k);
				auto r = dl::project_functions<node_t>(asked, only(k));
				REQUIRE(r.has_value());
				check_truth(loop(r.value()), right);
			}
		}
	}
}

// A build with assertions compares the measure of the formula before and after each of these rows.
TEST_CASE("A row that takes a formula apart does not make it larger") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) {
		// Where a is not 0, f = b' at 1 and 1 at 0 is right at every x. The
		// member without x leaves the scope of `all x`, its `ex y` with it.
		const std::string cut = "ex y:$ ((y & c) != 0 && (y' & c) != 0)";
		check(over("all a:$ all b:$ all c:$ ((ex f:bf<$>[1->1] all x:$ "
			"((f(x) & a) != (x & b) || " + cut + ")) <-> (a != 0 || " + cut
			+ "))", a.type), true);
		// At a point in a both values of g are 0, at one in d both are 1. The
		// part with b is solved alone, and the others hold the same calls.
		check(over("all a:$ all b:$ all c:$ all d:$ ((ex g:bf<$>[1->1] all x:$ "
			"all y:$ ((x & b) | (g(x) & g(y) & a) | (g(x) & g(y)' & c) "
			"| (g(x)' & g(y)' & d)) = 0) <-> (b = 0 && (a & d) = 0))",
			a.type), true);
	}
}

// The table on its own: what it refuses would be written over its values by the
// pass around it. Its answer is held to the question for every free value.
TEST_CASE("The table leaves no function, whatever rules are on") {
	size_t skipped = 0;
	for (uint32_t i = 0; i < 200; ++i) {
		const unsigned atoms = i % 3 ? 1 : 2;
		tables::mask_constants constants(atoms);
		so::ir g(constants);
		tables::generator r(g, constants.full, 100 + i);
		const so::vid x = r.element();
		std::vector<so::vid> fs{ r.function(atoms == 1 ? 1 + i % 2 : 1, i % 5 == 0) };
		if (i % 4 == 0) fs.push_back(r.function(1));
		const so::fid b = r.formula({ x }, fs, 2, atoms == 1 ? 3 : 2);
		const so::fid phi = i % 2 ? g.ex(fs, b) : g.all(fs, b);
		for (size_t k = 0; k <= switches.size() + 1; ++k) {
			CAPTURE(i);
			CAPTURE(k);
			dl::function_loop table(g,
				k > switches.size() ? rule_options{} : only(k));
			const so::fid got = table(phi);
			bool left = false;
			g.visit(got, [&](so::fid n) {
				for (so::vid v : g.f(n).vars) left = left || g.is_fn(v);
				return true;
			});
			CHECK_FALSE(left);
			for (so::vid v : g.fv(got)) REQUIRE(g.fv(phi).contains(v));
			tables::oracle asked(g, atoms, 1000000), given(g, atoms, 1000000);
			CHECK_FALSE(tables::any_assignment(asked, phi, [&] {
				given.env = asked.env;
				const bool right = asked.eval(phi), is = given.eval(got);
				return !asked.gave_up && !given.gave_up && right != is;
			}));
			skipped += asked.gave_up || given.gave_up;
		}
	}
	// Fewer than 100 of the cases may be skipped because the enumeration of values was too long.
	CHECK(skipped < 100);
}

/// The variables x0 to xₙ₋₁, the one with number @p from first.
std::string xs(size_t n, size_t from = 0) {
	std::string s;
	for (size_t i = 0; i < n; ++i) s += (i ? ", x" : "x")
		+ std::to_string((i + from) % n);
	return s;
}

std::string all_xs(size_t n) {
	std::string s;
	for (size_t i = 0; i < n; ++i) s += "all x" + std::to_string(i) + ":$ ";
	return s;
}

/// The sum of three rotations of f is x0. At n = 9 it would make the sum of x0, x3
/// and x6 the one of x1, x4 and x7. Where 3 does not divide @p n, one f is right,
/// a sum of its arguments.
std::string three_rotations(size_t n) {
	return "(" + all_xs(n) + "(f(" + xs(n) + ") ^ f(" + xs(n, 1) + ") ^ f("
		+ xs(n, 2) + ")) = x0)";
}

// At 1, …, 1 the three calls are the same one, and it has to be 1. The 2²⁰ values
// of f are too many to be written out.
TEST_CASE("Turned calls of one function beside another equation") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) for (size_t n : { 4u, 20u }) {
		CAPTURE(n);
		std::string ones = "1";
		for (size_t i = 1; i < n; ++i) ones += ", 1";
		for (bool one : { false, true })
			check(over("ex f:bf<$>[" + std::to_string(n) + "->1] ("
				+ three_rotations(n) + " && f(" + ones + ") = "
				+ (one ? "1" : "0") + ")", a.type), one);
	}
}

#ifdef TAU_PACK_HAS_BA_SBF
TEST_CASE("Sentences over functions of an algebra without atoms") {
	bdd_init<Bool>();
	const std::string f = "ex f:bf<sbf>[1->1] ", g = "ex f:sbf[1] ";
	check(over("ex f:bf<$>[20->1] " + all_xs(20) + "f(" + xs(20) + ") = x0",
		"sbf"), true);
	for (size_t n : { 5u, 7u, 9u, 11u, 21u }) {
		CAPTURE(n);
		check(over("ex f:bf<$>[" + std::to_string(n) + "->1] "
			+ three_rotations(n), "sbf"), n % 3 != 0);
	}
	// with coefficients 0 and 1 a constant function is 0 or 1
	check("all a:sbf ((" + g + "all x:sbf f(x) = a) <-> (a = 0 || a = 1))", true);
	check("all a:sbf ((" + g + "f(0) = a) <-> (a = 0 || a = 1))", true);
	check("all a:sbf " + g + "f(a) = a", true);
	check(f + "((f(0) & f(1)) = 0 && f(0) != 0 && f(1) != 0)", true);
	check("ex f:bf<sbf>[2->1] (f(0, 0) = 0 && f(0, 1) = 0 "
		"&& ex x:sbf ex y:sbf f(x, y) != 0)", true);
	check("all a:sbf ((" + f + "ex x:sbf (x = f(a) && (x = 0 || a = 0) "
		"&& (x = 1 || a = 1))) <-> (a = 0 || a = 1))", true);
	// f(a) can differ from b where a and b agree, with f the complement there,
	// and nowhere else
	check("all a:sbf all b:sbf ((" + f + "(f(f(a)) = b && f(a) != b)) "
		"<-> (a ^ b) != 1)", true);
	check("all f:bf<sbf>[1->1] ex g:bf<sbf>[1->1] all x:sbf g(f(x)) = x", false);
}

TEST_CASE("Operators leave before the functions") {
	bdd_init<Bool>();
	check("all h:hom<sbf,sbf> h(1) = 1", true);
	check("all h:hemi<sbf,sbf> h(1) = 1", false);
	check("all h:hom<sbf,sbf> all x:sbf h(x) = x", false);
	// True (the identity is a hom), but refused: the argument of `h` is bound by `all` within the scope of `ex h`, which README does not support for an operator from an infinite algebra (What is not supported).
	CHECK(dl::normalize<node_t>(parse(
		"ex h:hom<sbf,sbf> all x:sbf h(x) = x")).has_error());
}
#endif

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("Sentences over functions of words") {
	// over one atom there are four functions of one place
	check("ex f:bf<bv[1]>[1->1] all x:bv[1] "
		"(f(0) = 0 && f(1) = 1 && f(f(x)) = 0)", false);
	check("ex f:bf<bv[1]>[1->1] ((f(0) & f(1)) = 0 && f(0) != 0 && f(1) != 0)",
		false);
	check("ex f:bf<bv[2]>[1->1] ((f(0) & f(1)) = 0 && f(0) != 0 && f(1) != 0)",
		true);
	check("ex f:bf<bv[2]>[1->1] all x:bv[2] f(x + {1}) = x + {1}", true);
	check("ex f:bf<bv[2]>[1->1] all x:bv[2] f(x) = x + {1}", false);
}
#endif

} // TEST_SUITE

tref asked_beside(tref fm) {
	auto r = dl::verdict<node_t>(fm);
	REQUIRE(r.has_value());
	return r.value();
}

/// Where normalize_non_temp has a verdict about @p fm, it is @p got.
void check_other_way(tref fm, tref got) {
	auto r = normalize_non_temp<node_t>(fm);
	REQUIRE(r.has_value());
	if (const auto& t = tau::get(r.value()); t.equals_T() || t.equals_F())
		CHECK(tau::subtree_equals(r.value(), got));
}

void check_both_ways(const std::string& question, bool right) {
	INFO(question);
	const tref fm = parse(question);
	const tref got = loop(fm);
	check_truth(got, right);
	check_other_way(fm, got);
}

/// A way that takes @p work checks of the limits and then gives @p answer.
auto way(size_t work, int answer, size_t& spent) {
	return [=, &spent] {
		for (size_t i = 0; i < work; ++i) {
			++spent;
			check_limits();
		}
		return answer;
	};
}

TEST_SUITE("decision loop: beside the other way") {

TEST_CASE("A verdict is right, and the other way's where it has one") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	auto answer = [](tref fm) {
		const tref got = asked_beside(fm);
		check_other_way(fm, got);
		return got;
	};
	for (const auto& a : algebras()) {
		check_random(a, { std::mt19937(6) }, 3, 50, answer);
		check_random(a, { std::mt19937(7), true }, room(a), 50, answer);
	}
}

// Each sentence is near to one where a step is exact only under a condition: how
// many atoms there are, which quantifier is outside, what stands in an argument.
TEST_CASE("Where a step has a condition both ways are right") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	struct sentence {
		std::string asked;
		bool one, more, none;  ///< the answer over one atom, more of them, none
	};
	const std::string constant_or_onto = "((f(0) ^ f(1)) = 0 || f(x) = 1)",
		both_sides = "ex x:$ ((x & a) != 0 && (x' & a) != 0)";
	const std::vector<sentence> asked{
		// over one atom f is constant, or it is 1 at 0 or at 1
		{ "all f:bf<$>[1->1] ex x:$ " + constant_or_onto, true, false, false },
		{ "ex x:$ all f:bf<$>[1->1] " + constant_or_onto, false, false, false },
		// an atom is not on both sides of x
		{ "all a:$ ((" + both_sides + ") <-> a != 0)", false, false, true },
		// of three equations, one of them true, one or three hold
		{ "all a:$ ((ex x:$ (((x & a) = 0) ^^ ((x' & a) = 0) ^^ ((x & x') = 0)))"
			" <-> (a = 0 || " + both_sides + "))", true, true, true },
		// x in a and not in b, or in b and not in a
		{ "all a:$ all b:$ ((ex x:$ ((x & a) = 0 <-> (x & b) != 0)) <-> a != b)",
			true, true, true },
		{ "all a:$ all b:$ ((all x:$ ((x & a) = 0 <-> (x & b) = 0)) <-> a = b)",
			true, true, true },
		// the equations of f and g alone have one solution, and g stands in f
		{ "ex f:bf<$>[1->1] ex g:bf<$>[1->1] (f(1) = 1 && g(0) = 1 && f(g(0)) = 0)",
			false, false, false },
		// the constant function x
		{ "ex f:bf<$>[1->1] ex x:$ all y:$ f(y) = x", true, true, true },
		{ "all x:$ ex f:bf<$>[1->1] all y:$ f(y) = x", true, true, true },
		{ "ex x:$ all f:bf<$>[1->1] ex y:$ f(y) = x", false, false, false },
		// f(x) = x; with g(1) = 1 and g(0) another element than f(1) none is right
		{ "ex f:bf<$>[1->1] all g:bf<$>[1->1] all y:$ (g(y) = 0 || f(g(1)) = g(1))",
			true, true, true },
		{ "ex f:bf<$>[1->1] all g:bf<$>[1->1] all y:$ (g(y) = 0 || f(g(1)) = g(0))",
			false, false, false },
		{ "all a:$ ((fex x:$ (x & a)) = 0 <-> a = 0)", true, true, true },
	};
	for (const auto& a : algebras()) for (const auto& q : asked)
		check_both_ways(over(q.asked, a.type),
			a.points == 1 ? q.one : a.points ? q.more : q.none);
}

#ifdef TAU_PACK_HAS_BA_TAU
// A set can be cut in two by an output that it says nothing about, and there is
// always one.
TEST_CASE("A set of programs has no atoms") {
	bdd_init<Bool>();
	check_both_ways("all a:tau all b:tau ((ex x:tau ((x & a) != 0 "
		"&& (x' & b) != 0)) <-> (a != 0 && b != 0))", true);
}
#endif

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("Where a step has a condition about bits both ways are right") {
	const std::vector<std::pair<std::string, bool>> asked{
		// x + 1 is not Boolean in x: x = 1
		{ "ex x:bv[2] (({2} & x) = 0 && ({2} & (x + {1})) != 0 && x != 0)", true },
		{ "ex x:bv[2] (({2} & x) = 0 && ({2} & (x + {1})) != 0 && x != {1})",
			false },
		// an even factor leaves the highest bit free
		{ "ex x:bv[2] ({2} * x = 0 && x != 0 && x != {2})", false },
		{ "ex x:bv[3] ({2} * x = 0 && x != 0)", true },
		// x on both sides, and two orders: x + 2 changes the highest bit
		{ "ex x:bv[2] ({1} < x && x < {3} && {2} <= x + {2})", false },
		{ "ex x:bv[2] (x < x + {1} && x = {3})", false },
		{ "ex x:bv[2] x < x + {1}", true },
		// bit 1 of x + 1 depends on bit 0 of x, which f does not see there
		{ "ex f:bf<bv[2]>[2->1] all x:bv[2] all y:bv[2] (f(x, y) ^ f(y, x)) "
			"= ({2} & ((x + {1}) ^ (y + {1})))", false },
		{ "ex f:bf<bv[2]>[2->1] all x:bv[2] all y:bv[2] (f(x, y) ^ f(y, x)) "
			"= ({2} & (x ^ y))", true },
		{ "ex f:bf<bv[2]>[1->1] ex x:bv[2] (x = f(x + {1}) && f(0) = {1} "
			"&& f({3}) = {3})", false },
		// the values of g say that y is x, those of f that x is 0
		{ "ex f:bf<bv[1]>[1->1] ex g:bf<bv[1]>[1->1] ex x:bv[1] ex y:bv[1] "
			"(x = f(y) && y = g(x) && y != 0 && f(0) = 0 && f(1) = 0 "
			"&& g(0) = 0 && g(1) = 1)", false },
		// with coefficients 0 and 1 the bits of a value at 0 or 1 are equal
		{ "ex f:bf<bv[2]>[1->1] ((f(0) = 0 || f(0) = 1) "
			"&& (f(1) = 0 || f(1) = 1) && all x:bv[2] f(x) = {1})", false },
		{ "ex f:bf<bv[2]>[1->1] all x:bv[2] f(x) = {1}", true },
		{ "ex f:bf<bv[2]>[2->1] ((f(1, 1) = 0 || f(1, 1) = 1) "
			"&& all x:bv[2] all y:bv[2] ((x & y & {1} & f(x, y)') = 0 "
			"&& ({2} & f(x, y)) = 0))", false },
		{ "ex f:bf<bv[2]>[2->1] all x:bv[2] all y:bv[2] ((x & y & {1} & f(x, y)') "
			"= 0 && ({2} & f(x, y)) = 0)", true },
		// each bit alone has a function, and at x = 1, y = 2 both bits fail
		{ "ex f:bf<bv[2]>[2->1] all x:bv[2] all y:bv[2] ((x & {1} & f(x, y)') = 0 "
			"&& (y & {2} & f(x, y)') = 0 && (((x' | y | f(x, y)') & {1}) "
			"| ((y' | x | f(x, y)') & {2})) != 0)", false },
		// hemi keeps joins and 0, xhemi keeps sums, and 3 is the sum of 1 and 2
		{ "all a:bv[1] ((ex h:hemi<bv[1],bv[1]> h(a) != 0) <-> a != 0)", true },
		{ "ex h:hemi<bv[2],bv[1]> (h({1}:bv[2]) != 0 && h({2}:bv[2]) != 0 "
			"&& h({3}:bv[2]) != 0)", true },
		{ "ex h:xhemi<bv[2],bv[1]> (h({1}:bv[2]) != 0 && h({2}:bv[2]) != 0 "
			"&& h({3}:bv[2]) != 0)", false },
		{ "ex h:hom<bv[2],bv[1]> (h({1}:bv[2]) != 0 && h({2}:bv[2]) != 0 "
			"&& h({3}:bv[2]) != 0)", false },
		// the join and the meet over all x of x + y, bit by bit
		{ "all y:bv[2] (fex x:bv[2] (x + y)) = {3}", true },
		{ "all y:bv[2] (fall x:bv[2] (x + y)) = 0", true },
	};
	for (const auto& [question, right] : asked) check_both_ways(question, right);
}
#endif

#if defined(TAU_PACK_HAS_BA_BV) && defined(TAU_PACK_HAS_BA_SBF)
// g has h(x) in an argument and f has g(1): h leaves first, then g, then f.
TEST_CASE("Functions below an operator between two algebras") {
	bdd_init<Bool>();
	const std::string all = "all a:sbf all h:hom<bv[2],sbf> ex f:bf<sbf>[1->1] "
		"all g:bf<sbf>[1->1] all x:bv[2] (g(h(x)) = a || f(g(1)) = ";
	// f(x) = x
	check_both_ways(all + "g(1))", true);
	// with a = 0, x = 0 and g(1) = 1, g(0) is neither 0 nor f(1)
	check_both_ways(all + "g(0))", false);
}
#endif

TEST_CASE("A formula that is no verdict is the one of the other way") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) {
		source s{ std::mt19937(8) };
		for (size_t i = 0; i < 30; ++i) {
			const formula f{ formula::ex, { term::join }, { s.clause(4) }, 0 };
			const std::string written = text(f, a.type);
			INFO(written);
			const tref fm = parse(written);
			auto r = normalize_non_temp<node_t>(fm);
			REQUIRE(r.has_value());
			const tref got = asked_beside(fm);
			const auto& t = tau::get(got);
			if (!t.equals_T() && !t.equals_F())
				CHECK(tau::subtree_equals(r.value(), got));
		}
	}
}

// A question that no pass has seen yet stands for one that a pass leaves open.
TEST_CASE("What is left with a quantifier goes to the loop") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	for (const auto& a : algebras()) {
		subtree_unordered_set<node_t> asked;
		check_random(a, { std::mt19937(6) }, 3, 50, [&asked](tref fm) {
			auto r = dl::decide_rest<node_t>(fm);
			REQUIRE(r.has_value());
			const auto& rep = r.report();
			const bool told = std::ranges::any_of(rep.nodes(),
				[&rep](const auto& n) {
					return rep.str(n.key) == "decision_loop"; });
			// The answer to a question asked before is remembered.
			if (asked.insert(fm).second) CHECK(told == binds(fm));
			return r.value();
		});
	}
}

#ifdef TAU_PACK_HAS_BA_SBF
// The sentence is refused (see above), so the loop returns it unchanged and prints no line.
TEST_CASE("A question that stays open comes back without a printed line") {
	bdd_init<Bool>();
	const tref fm = parse("ex h:hom<sbf,sbf> all x:sbf h(x) = x");
	auto r = dl::decide_rest<node_t>(fm);
	REQUIRE(r.has_value());
	CHECK_FALSE(r.has_error());
	CHECK(tau::subtree_equals(r.value(), fm));
	CHECK(std::ranges::all_of(r.report().nodes(), [](const auto& n) {
		return n.printed || (!diag::is_error(n.tag) && !diag::is_warning(n.tag));
	}));
}

TEST_CASE("Past a time that the user set the loop is not asked") {
	bdd_init<Bool>();
	const tref fm = parse("ex x:sbf ex y:sbf ((x & y) != 0 && (x & y') != 0)");
	{
		const time_budget_handled own;
		note_time_budget_exhausted("the time is over");
		auto r = dl::decide_rest<node_t>(fm);
		REQUIRE(r.has_value());
		CHECK(tau::subtree_equals(r.value(), fm));
	}
	auto r = dl::decide_rest<node_t>(fm);
	REQUIRE(r.has_value());
	check_truth(r.value(), true);
}

// No other test asks this question: the answer to one asked before is remembered.
TEST_CASE("A limit that ends the loop is the error of its question") {
	bdd_init<Bool>();
	const tref fm = parse(
		"ex x:sbf ex y:sbf ((x & y) != 0 && (x & y') != 0 && (x' & y) != 0)");
	{
		const ap::call_scope over(std::chrono::steady_clock::duration::zero());
		auto r = dl::decide_rest<node_t>(fm);
		CHECK_FALSE(r.has_value());
		CHECK(std::ranges::any_of(r.report().nodes(), [&r](const auto& n) {
			return diag::is_error(n.tag)
				&& r.report().str(n.key).find("normalize-timeout") != std::string::npos; }));
		CHECK(time_budget_exhausted().empty());
	}
	auto r = dl::decide_rest<node_t>(fm);
	REQUIRE(r.has_value());
	check_truth(r.value(), true);
}

TEST_CASE("The refusal of a constant of type tau stays") {
	bdd_init<Bool>();
	const tref fm = parse(
		"ex x:tau (x & { always o1[t]:sbf = 0 }:tau) != 0");
	report before = take_pending_report();
	pending_report().error(code::solver_error,
		tau_lang::messages::program_set_literal_before_start_refused);
	auto r = dl::decide_rest<node_t>(fm);
	pending_report() = std::move(before);
	REQUIRE(r.has_value());
	CHECK(tau::subtree_equals(r.value(), fm));
}
#endif

TEST_CASE("What work leaves for the end of the command is set aside") {
	auto tells = [](const report& rep, std::string_view what) {
		return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
			return rep.str(n.key) == what; });
	};
	report before = take_pending_report();
	const std::string outer = time_budget_exhausted();
	pending_report().warning("this waits already");
	report told;
	std::string late;
	const int answer = dl::detail::set_aside([] {
		pending_report().warning("only this work met it");
		note_time_budget_exhausted("one question took too long");
		return 1;
	}, told, late);
	CHECK(answer == 1);
	CHECK(late == "one question took too long");
	CHECK(time_budget_exhausted() == outer);
	CHECK(tells(told, "only this work met it"));
	CHECK_FALSE(tells(told, "this waits already"));
	CHECK(tells(pending_report(), "this waits already"));
	CHECK_FALSE(tells(pending_report(), "only this work met it"));
	pending_report() = std::move(before);
}

TEST_CASE("Of two ways in turns the shorter one bounds the work") {
	for (const auto& work : std::vector<std::pair<size_t, size_t>>{
		{ 1000, 10 }, { 10, 1000 }, { 300, 300 }, { 1, 100000 }, { 100000, 1 } })
	{
		const size_t a = work.first, b = work.second;
		CAPTURE(a);
		CAPTURE(b);
		size_t spent = 0;
		const int first = dl::in_turns(way(a, 1, spent), way(b, 2, spent), 1);
		if (a < b) CHECK(first == 1);
		if (b < a) CHECK(first == 2);
		CHECK(spent <= 5 * std::min(a, b));
	}
}

TEST_CASE("A way shorter than the first turn costs that turn at most") {
	size_t spent = 0;
	CHECK(dl::in_turns(way(100000, 1, spent), way(1, 2, spent), 1024) == 2);
	CHECK(spent == 1025);
}

TEST_CASE("What a way gives after its turn is no answer") {
	size_t spent = 0;
	auto quiet = [] {
		for (size_t i = 0; i < 100; ++i) if (limits_due()) return 0;
		return 1;
	};
	CHECK(dl::in_turns(quiet, way(1000, 2, spent), 1) == 1);
}

TEST_CASE("An answer to the question around the turns ends them") {
	size_t spent = 0;
	const std::function<bool()> answered = [] { return true; };
	const question_answered_scope around(answered);
	CHECK_THROWS_AS(dl::in_turns(way(10, 1, spent), way(10, 2, spent)),
		question_answered);
	CHECK(spent == 1);
}

} // TEST_SUITE

} // namespace
