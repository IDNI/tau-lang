// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/finite.h: §7 "Finite — the
// router" — its `opaque?`, SPLIT_ARITHMETIC as `partition_parts` under
// impurity (shared/parts.h), the LINEAR conjuncts it hands the finite side,
// and ELIMINATE_FINITE_CLAUSE with SOLVE_ARITHMETIC; and a
// block of several finite types, joined by a cast, through ELIMINATE_BLOCK's
// dispatch. Spec: anti_prenex.md §7, §1 (LINEAR), invariant 2.
//
// The element systems exercise the standalone methods on bv[4], sbf, tau and qint, each when the pack has it. The finite cases call the router on a bitvector `∃P.ψ`,
// split the way ELIMINATE_BLOCK hands a clause over: the block read off the
// binder chain, the component's ctx over it, and the body prepared
// (`prepare_terms`) and taken as its conjunct list. Every variable is typed
// where it occurs. The ring sum is `^`; `+` is arithmetic. The solver's
// cases multiply two variables on purpose, which the LINEAR guard declines.
// A negative literal is spelled `!(l = r)`. The
// fixtures holding a chain are built with the library's chain constructor,
// the rest are parsed.
//
// The tests that check with `check_projection` enumerate every pair of unsigned words, or the four cells of a cut; elsewhere the oracle is the solver: `bv_equivalent(a, b)` holds when the
// exclusive-or of the two FINISHED formulas is unsatisfiable, its free
// variables read existentially. A reference and a chain are beyond it: those
// claims are structural.
//
// The observables are the answers, `binder_count`, `same` on the shapes, the
// delta of `taint_count`, and in Release `solver_memo` and `qbf_memo`
// through `lookup` and their sizes.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "test_anti_prenex_helpers.h"
#include "anti_prenex/anti_prenex.h"
#include "anti_prenex/eliminate/finite.h"
#include "anti_prenex/eliminate/eliminate_block.h"
#include "anti_prenex/eliminate/competing.h"
#include "anti_prenex/eliminate/two_literals.h"
#include "anti_prenex/driver/driver.h"
#include "anti_prenex/push/fast_paths.h"
#include "solver.h"

#include <algorithm>
#include <bit>
#include <chrono>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb = tau_term_bdd<node_t>;
using th = term_handle<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Two lists hold the same nodes in the same order.
bool same_list(const trefs& a, const trefs& b) {
	return std::ranges::equal(a, b, same);
}

/// Is there a node of this kind anywhere in `n`?
bool holds(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref m) {
		return tree<node_t>::get(m).is(nt); }) != nullptr;
}

/// Every formula binder of `n`, nested ones included.
size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// The formula with every stored BDD spelled out, which is what the oracle
/// reads.
tref finished(tref n) { return th::convert_to_tau_terms(n); }

/// NO FREE VARIABLE ESCAPED: `FV(out) ⊆ FV(in)`.
bool no_escape(tref out, tref in) {
	const trefs& before = get_free_vars<node_t>(in);
	for (tref v : get_free_vars<node_t>(out))
		if (!std::binary_search(before.begin(), before.end(), v,
			tau::subtree_less)) return false;
	return true;
}

/// INVARIANT 4 over a whole formula: no `bf_neq` and no negated or mirrored
/// order operator anywhere, and every `¬` sits directly over an ATOM.
bool invariant_4(tref n) {
	bool clean = true;
	auto check = [&clean](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::bf_neq) || t.is(tau::bf_nlt) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_gt) || t.is(tau::bf_gteq)
			|| t.is(tau::bf_ngt) || t.is(tau::bf_ngteq))
				return clean = false;
		if (t.child_is(tau::wff_neg)
			&& !is_atomic_fm<node_t>(
				tau::trim_right_sibling(t[0].first())))
				return clean = false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return clean;
}

/// THE ORACLE: `a` and `b` agree on every assignment of their free
/// variables, asked as the unsatisfiability of their exclusive-or.
bool bv_equivalent(tref a, tref b) {
	const tref A = finished(a), B = finished(b);
	const tref differ = tau::build_wff_or(
		tau::build_wff_and(A, tau::build_wff_neg(B)),
		tau::build_wff_and(tau::build_wff_neg(A), B));
	return bv_formula_sat_status<node_t>(differ).value_or(std::nullopt)
		== bv_sat_status::unsat;
}

/// A `∃P.ψ` split the way ELIMINATE_BLOCK hands it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and `ψ` prepared and taken
/// as its conjunct list — an ∨-node is one conjunct.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as given, the oracle's reference
	ap::block P;
	ap::ctx<node_t> c;
	trefs conjuncts;
};

fixture make(tref quantified, bool keep = false) {
	fixture f;
	f.quantified = quantified;
	tref n = f.quantified;
	while (is_child_quantifier<node_t>(n)) {
		f.P.push_back(tau::trim_right_sibling(
			ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!f.P.empty());
	f.c = ap::ctx<node_t>::for_component(f.P, keep);
	f.conjuncts = get_cnf_wff_clauses<node_t>(
		ap::prepare_terms<node_t>(n));
	return f;
}

fixture make(const char* src, bool keep = false) {
	return make(parse(src), keep);
}

/// The block's algebra, its position in the pack.
std::optional<size_t> owner(const fixture& f) {
	return pack_owner_index<node_t>(find_ba_type<node_t>(f.P[0]));
}

/// The whole clause re-wrapped under the whole block: the answer when
/// nothing is decided.
tref rewrapped(const fixture& f) {
	return ap::rewrap<node_t>(ap::simplified_and_join<node_t>(f.conjuncts),
		f.P);
}

/// §7 SPLIT_ARITHMETIC on a fixture: the parts holding a conjunct neither
/// LINEAR nor PURE RELATIVE TO the block, the solver's side, as `hit`; the
/// finite side as `rest`.
ap::parts_partition<node_t> arithmetic_split(const fixture& f) {
	return ap::partition_parts<node_t>(f.conjuncts, f.P, [&f](tref m) {
		return !ap::is_linear_arithmetic<node_t>(m)
			&& !ap::is_pure_formula<node_t>(m, nullptr, &f.P); });
}

/// The entries of the table `T`; `0` where it does not exist.
template <ap::table T>
size_t entries() {
	const auto* m = ap::table_ptr<node_t, T>();
	return m ? m->size() : 0;
}

/// What every answer the oracle can read claims: equivalent to `∃P.ψ`, no
/// free variable escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// The claims left when the answer is out of the oracle's reach.
void check_structure(tref got, const fixture& f) {
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// `∀_y body` over bv[2], built with the library's chain constructor.
tref fall(const char* y, tref body) {
	const tref chain = tb::build_functional_quantifiers(
		{ { tau::build_variable(y, bv_type_id<node_t>(2)), tb::all } },
		body);
	REQUIRE(tau::get(chain).child_is(tau::bf_fall));
	return chain;
}

/// The term reference `r(@p arg)` over bv[2]. A chain over a piece that holds
/// it stays open. For a block without `arg` the reference is a coefficient.
tref ref_of(const char* arg) {
	const size_t bv2 = bv_type_id<node_t>(2);
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
		tau::build_ref("r", trefs{ tau::build_bf_variable(arg, bv2) }),
		bv2), bv2);
}

/// V7's clause: the solver side `x × x ⊞ a = 1` needs `a ∈ {0, 1}`, the
/// squares mod 4 being 0 and 1; the finite side `y ≤ a ∧ y·1 ≠ 0 ∧ y·2 ≠ 0`
/// needs `y = 3`, hence `a = 3`.
const char* const joint =
	"ex x ex y (x:bv[2] * x:bv[2] + a:bv[2] = { 1 }:bv[2] "
	"&& y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
	"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
	"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).";

} // namespace

TEST_SUITE("anti_prenex/eliminate/finite") {

// Every pair of words, or the subalgebra 0, cut, cut', 1. The oracle
// enumerates the original unknowns on the same cells.
static void check_projection(tref got, size_t width, auto expected, tref cut = nullptr) {
	REQUIRE(binder_count(got) == 0);
	const size_t type = cut ? find_ba_type<node_t>(cut) : bv_type_id<node_t>(width);
	const tref a = tau::build_bf_variable("a", type);
	const tref b = tau::build_bf_variable("b", type);
	const size_t end = cut ? 4 : size_t{1} << width;
	auto value = [=](size_t i) {
		if (!cut) return pack_value_constant<node_t>(type, i);
		if (i == 1) return cut;
		if (i == 2) return tau::build_bf_neg(cut);
		return i ? tau::_1(type) : tau::_0(type);
	};
	for (size_t i = 0; i < end; ++i) for (size_t j = 0; j < end; ++j) {
		CAPTURE(width);
		CAPTURE(i);
		CAPTURE(j);
		tref at = tau::get(got).substitute(a, value(i));
		at = tau::get(at).substitute(b, value(j));
		const auto& answer = tau::get(fuse_constants<node_t>(at));
		CHECK((expected(i, j) ? answer.equals_T() : answer.equals_F()));
	}
}

// Put the coordinates in the original body, before term preparation.
static tref with_witness(const fixture& f, const ap::element_solution& s) {
	REQUIRE(s.witness.size() == f.P.size());
	subtree_map<node_t, tref> values;
	tref body = f.quantified;
	for (size_t i = 0; i < f.P.size(); ++i) {
		const tref t = finished(s.witness[i]);
		CHECK(find_ba_type<node_t>(t) == find_ba_type<node_t>(f.P[i]));
		CHECK(no_escape(t, f.quantified));
		values.emplace(f.P[i], t);
		body = ap::binder_body<node_t>(body);
	}
	return ap::subst_var<node_t>(body, values);
}

// On the common domain both methods owe the same answers even when
// their choices differ.
static void check_projection(const fixture& f, size_t width, auto expected) {
	for (const auto& s : { ap::solve_horn<node_t>(f.conjuncts, f.P),
		ap::solve_two_literals<node_t>(f.conjuncts, f.P) }) {
		REQUIRE(s.has_value());
		check_projection(finished(s->condition), width, expected);
		check_projection(with_witness(f, *s), width, expected);
	}
}

TEST_CASE("Element systems give the condition and a witness for every coefficient pair") {
#ifdef TAU_PACK_HAS_BA_SBF
	bdd_init<Bool>();
#endif
	// Each cut and its complement are inhabited. On tau, constant
	// outputs zero and one give programs on opposite sides.
	for (const auto& [type, region] : std::vector<std::pair<std::string, const char*>>{
		{ ":bv[4]", nullptr },
#ifdef TAU_PACK_HAS_BA_SBF
		{ ":sbf", "{p & q & r}:sbf" },
#endif
#ifdef TAU_PACK_HAS_BA_TAU
		{ ":tau", "{ always o1[t]:bv[1] = 0 }:tau" },
#endif
#ifdef TAU_PACK_HAS_BA_QINT
		{ ":qint", "{[0,1)}:qint" },
#endif
	}) for (bool horn : { false, true }) {
		CAPTURE(type);
		CAPTURE(horn);
		const std::string prefix = "ex x" + type + " ex y" + type + " ex z" + type;
		// A head with two premises, or two forbidden pairs in
		// one diagram. Neither system's coefficients are known yet.
		const std::string src = prefix + (horn
			? " ((x' & a" + type + ") = 0 && (y' & b" + type
				+ ") = 0 && (x & y & z') = 0 && z = 0)."
			: " (((x' & y') | (y & z)) = 0 && (x & a" + type
				+ ") = 0 && (z' & b" + type + ") = 0).");
		fixture f = make(src.c_str());
		const auto s = horn ? ap::solve_horn<node_t>(f.conjuncts, f.P)
			: ap::solve_two_literals<node_t>(f.conjuncts, f.P);
		REQUIRE(s.has_value());
		const tref cut = region ? parse_bf_or_fail(region) : nullptr;
		const size_t mask = cut ? 3 : 15;
		auto possible = [=](size_t a, size_t b) {
			for (size_t x = 0; x <= mask; ++x)
			for (size_t y = 0; y <= mask; ++y)
			for (size_t z = 0; z <= mask; ++z) {
				const size_t failed = horn
					? ((~x & a) | (~y & b) | (x & y & ~z) | z)
					: ((~x & ~y) | (y & z) | (x & a) | (~z & b));
				if (!(failed & mask)) return true;
			}
			return false;
		};
		const tref general = ap::eliminate_block<node_t>(
			tau::build_wff_and(f.conjuncts), f.P, f.c);
		for (tref got : { finished(s->condition), with_witness(f, *s), finished(general) }) {
			CHECK(no_escape(got, f.quantified));
			check_projection(got, 4, possible, cut);
		}
	}
}

TEST_CASE("Every three-variable diagram is read exactly on its Horn and pair domains") {
	const size_t type = bv_type_id<node_t>(4);
	ap::block X;
	for (const auto* name : { "x", "y", "z" }) X.push_back(tau::build_variable(name, type));
	// A set of bit triples is Horn iff closed under meet, dual Horn
	// iff closed under join, and bijunctive iff closed under majority.
	for (unsigned table = 0; table < 256; ++table) {
		CAPTURE(table);
		auto in = [=](unsigned i) { return ((table >> i) & 1u) != 0; };
		unsigned least = 7, greatest = 0, first = 8;
		bool horn = true, dual = true, pairs = true;
		tb::ref bad = tb::F;
		for (unsigned i = 0; i < 8; ++i) {
			if (!in(i)) {
				tb::ref cube = tb::T;
				for (size_t j = 0; j < 3; ++j) {
					const auto x = tb::from_bit(X[j]);
					cube = tb::bdd_and(cube, i & (4u >> j) ? x : tb::bdd_not(x));
				}
				bad = tb::bdd_or(bad, cube);
				continue;
			}
			first = std::min(first, i);
			least &= i;
			greatest |= i;
			for (unsigned j = 0; j < 8; ++j) if (in(j)) {
				horn = horn && in(i & j);
				dual = dual && in(i | j);
				for (unsigned k = 0; k < 8; ++k) if (in(k))
					pairs = pairs && in((i & j) | (j & k) | (i & k));
			}
		}
		const trefs clause{ build_bf_eq_0<node_t>(
			th::convert_to_tau_node_or_term(th(bad), type)) };
		auto check = [&](auto s, bool fits, unsigned want) {
			REQUIRE(s.has_value() == fits);
			if (!fits) return;
			const auto& c = tau::get(fuse_constants<node_t>(finished(s->condition)));
			CHECK((table ? c.equals_T() : c.equals_F()));
			if (!table) return;
			REQUIRE(s->witness.size() == 3);
			for (size_t j = 0; j < 3; ++j)
				CHECK((tb::build_bdd(s->witness[j]) == (want & (4u >> j) ? tb::T : tb::F)));
		};
		check(ap::solve_two_literals<node_t>(clause, X), pairs, first);
		check(ap::solve_horn<node_t>(clause, X), horn, least);
		check(ap::solve_horn<node_t>(clause, X, true), dual, greatest);
	}
}

TEST_CASE("An equation can have a smaller support than any of its summands") {
	const size_t type = bv_type_id<node_t>(4);
	const ap::block X{ tau::build_variable("x", type), tau::build_variable("y", type),
		tau::build_variable("z", type) };
	// The first two products together force x wherever a and y hold.
	// The two equations left force y everywhere and exclude x on b.
	const trefs clause = get_cnf_wff_clauses<node_t>(parse(
		"((x:bv[4]' & y:bv[4] & z:bv[4] & a:bv[4]) | (x' & y & z' & a)) = 0 "
		"&& y = 1 && (x & b:bv[4]) = 0."));
	for (const auto& s : { ap::solve_horn<node_t>(clause, X),
		ap::solve_two_literals<node_t>(clause, X) }) {
		REQUIRE(s.has_value());
		check_projection(finished(s->condition), 4, [](size_t a, size_t b) {
			for (size_t x = 0; x < 16; ++x)
				if (!(~x & a) && !(x & b)) return true;
			return false;
		});
	}
}

TEST_CASE("A forbidden pair propagates from either end on its own bits") {
	// a and b can force both ends. Only the two middle bits forbid it.
	const fixture f = make("ex x:bv[4] ex y:bv[4] ((a:bv[4] & x') = 0 "
		"&& (b:bv[4] & y') = 0 && (x & y & {6}:bv[4]) = 0).");
	check_projection(f, 4, [](size_t a, size_t b) {
		for (size_t x = 0; x < 16; ++x) for (size_t y = 0; y < 16; ++y)
			if (!(~x & a) && !(~y & b) && !(x & y & 6)) return true;
		return false;
	});
}

TEST_CASE("One inequation needs a zero of the system on its whole possible region") {
	const fixture f = make("ex x:bv[4] ex y:bv[4] ((x' & a:bv[4]) = 0 "
		"&& (x & y) = 0 && !((y & b:bv[4]) = 0)).");
	check_projection(f, 4, [](size_t a, size_t b) {
		for (size_t x = 0; x < 16; ++x) for (size_t y = 0; y < 16; ++y)
			if (!(~x & a) && !(x & y) && (y & b)) return true;
		return false;
	});
}

TEST_CASE("One inequation can ask for parity outside both equation classes") {
	const fixture f = make("ex x:bv[2] ex y:bv[2] ex z:bv[2] (x = a:bv[2] "
		"&& y = b:bv[2] && !(((x ^ y ^ z) & a) = 0)).");
	check_projection(f, 2, [](size_t a, size_t b) {
		for (size_t z = 0; z < 4; ++z) if ((a ^ b ^ z) & a) return true;
		return false;
	});
}

TEST_CASE("All demands on one atom must use one tuple") {
	const fixture f = make("ex x:bv[1] (!((x | a:bv[1]) = 0) && !((x' | b:bv[1]) = 0)).");
	check_projection(f, 1, [](size_t a, size_t b) {
		for (size_t x = 0; x < 2; ++x) if ((x | a) && ((1 - x) | b)) return true;
		return false;
	});
}

TEST_CASE("Even without an equation at most one of four demands can need a choice") {
	// Any two faces have a complementary pair of parameters between
	// them. Only a face with both parameters zero can constrain x.
	const fixture f = make("ex x:bv[4] (!((x | a:bv[4] | b:bv[4]) = 0) "
		"&& !((x' | a' | b) = 0) && !((x | a | b') = 0) && !((x' | a' | b') = 0)).");
	for (const auto& s : { ap::solve_horn<node_t>(f.conjuncts, f.P),
		ap::solve_two_literals<node_t>(f.conjuncts, f.P) }) {
		REQUIRE(s.has_value());
		check_projection(finished(s->condition), 4, [](size_t a, size_t b) {
			for (size_t x = 0; x < 16; ++x)
				if ((x | a | b) && ((~x | ~a | b) & 15)
					&& ((x | a | ~b) & 15) && ((~x | ~a | ~b) & 15)) return true;
			return false;
		});
	}
}

TEST_CASE("Two inequations can share an atom only at a common zero") {
	const fixture f = make("ex x:bv[4] ex y:bv[4] ((x & y) = 0 "
		"&& !((x & a:bv[4]) = 0) && !((y & b:bv[4]) = 0)).");
	for (const auto& s : { ap::solve_horn<node_t>(f.conjuncts, f.P),
		ap::solve_two_literals<node_t>(f.conjuncts, f.P) }) {
		REQUIRE(s.has_value());
		CHECK(s->witness.empty());
		check_projection(finished(s->condition), 4, [](size_t a, size_t b) {
			for (size_t x = 0; x < 16; ++x) for (size_t y = 0; y < 16; ++y)
				if (!(x & y) && (x & a) && (y & b)) return true;
			return false;
		});
	}
#ifdef TAU_PACK_HAS_BA_QINT
	// A nonempty interval has two disjoint nonempty subintervals.
	const fixture g = make("ex x:qint ex y:qint ((x & y) = 0 "
		"&& !((x & {[0,1)}:qint) = 0) && !((y & {[0,1)}:qint) = 0)).");
	for (const auto& s : { ap::solve_horn<node_t>(g.conjuncts, g.P),
		ap::solve_two_literals<node_t>(g.conjuncts, g.P) }) {
		REQUIRE(s.has_value());
		CHECK(tau::get(fuse_constants<node_t>(finished(s->condition))).equals_T());
		CHECK(s->witness.empty());
	}
#endif
}

TEST_CASE("Element systems decline points, mixed blocks, arithmetic and disjunctions") {
	auto decline = [](const fixture& f) {
		CHECK_FALSE(ap::solve_horn<node_t>(f.conjuncts, f.P).has_value());
		CHECK_FALSE(ap::solve_two_literals<node_t>(f.conjuncts, f.P).has_value());
	};
#ifdef TAU_PACK_HAS_BA_QLT
	decline(make("ex x:qlt (x = {0}:qlt)."));
#endif
	decline(make("ex x:bv[2] ex y:bv[3] (x = 0 && y = 0)."));
	decline(make("ex x:bv[4] (x + a:bv[4] = 0)."));
	decline(make("ex x:bv[4] (x = 0 || x = 1)."));
}

TEST_CASE("Counting must not free a variable hidden in a functional quantifier") {
	// With the caller's names a precedes x, so the open chain is a
	// leaf. It denotes x. For every b the choice x = b works.
	const size_t type = bv_type_id<node_t>(2);
	const tref ax = fall("a", tau::build_bf_or(tau::build_bf_variable("a", type),
		tau::build_bf_variable("x", type)));
	const tref body = tau::build_bf_eq(ax, tau::build_bf_variable("b", type));
	const tref in = tau::build_wff_ex(tau::build_variable("x", type), body, false);
	const fixture f = make(in, true);
	REQUIRE(ap::atomless_opaque<node_t>(f.conjuncts.front(), f.P));
	const ap::competing_detail::counter<node_t> count{ f.P, type, 2 };
	CHECK_FALSE(count({ body }).has_value());
	CHECK(no_escape(ap::count_competing<node_t>(in), in));
	CHECK_FALSE(ap::solve_horn<node_t>(f.conjuncts, f.P).has_value());
	CHECK_FALSE(ap::solve_two_literals<node_t>(f.conjuncts, f.P).has_value());
}

TEST_CASE("Implication chains, rings and full graphs propagate the first lower bound") {
	const size_t type = bv_type_id<node_t>(4);
	const tref a = tau::build_bf_variable("a", type);
	const tref b = tau::build_bf_variable("b", type);
	for (size_t n : { 4u, 16u, 32u }) for (int graph : { 0, 1, 2 }) {
		CAPTURE(n);
		CAPTURE(graph);
		ap::block X;
		trefs terms, clause;
		for (size_t i = 0; i < n; ++i) {
			const std::string name = "x" + std::to_string(i);
			X.push_back(tau::build_variable(name, type));
			terms.push_back(tau::build_bf_variable(name, type));
		}
		auto forbid = [&](tref x, tref y) {
			clause.push_back(build_bf_eq_0<node_t>(tau::build_bf_and(x, y)));
		};
		forbid(a, tau::build_bf_neg(terms.front()));
		for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < n; ++j)
			if (j == i + 1 || (graph == 1 && i + 1 == n && !j) || (graph == 2 && i != j))
				forbid(terms[i], tau::build_bf_neg(terms[j]));
		forbid(terms.back(), b);
		for (bool horn : { false, true }) {
			const auto start = std::chrono::steady_clock::now();
			const auto s = horn ? ap::solve_horn<node_t>(clause, X)
				: ap::solve_two_literals<node_t>(clause, X);
			const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
			MESSAGE((horn ? "Horn " : "2-CNF ") << (graph == 0 ? "chain" : graph == 1
				? "ring" : "full") << " n=" << n << " seconds=" << elapsed.count());
			REQUIRE(s.has_value());
			REQUIRE(s->witness.size() == n);
			for (tref t : s->witness) CHECK((tb::build_bdd(t) == tb::build_bdd(a)));
			check_projection(finished(s->condition), 4,
				[](size_t i, size_t j) { return !(i & j); });
		}
	}
}

TEST_CASE("Only the last inequation needs a choice, even without subsumption") {
	const solver_turns_guard off;
	fixture f = make("ex x:bv[4] ((x' & {3}:bv[4]) = 0 "
		"&& !((x & {5}:bv[4]) = 0) && !((x & {10}:bv[4]) = 0) "
		"&& !((x' & a:bv[4]) = 0)).");
	f.c.subsume_max = 0;
	f.c.qbf_open_node_max = 1;
	const auto before = ap::taint_count<node_t>();
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts, f.P, f.c);
	CHECK(ap::taint_count<node_t>() == before);
	check_structure(got, f);
	check_projection(finished(got), 4, [](size_t a, size_t) {
		for (size_t x = 0; x < 16; ++x)
			if (!(~x & 3) && (x & 5) && (x & 10) && (~x & a)) return true;
		return false;
	});
}

TEST_CASE("When every request is met the equation must still have a zero") {
	fixture f = make("ex x:bv[4] (((x' & {3}:bv[4]) | (x & a:bv[4])) = 0 "
		"&& (!((x & {5}:bv[4]) = 0) || !((x' & b:bv[4]) = 0)) "
		"&& !((x & {10}:bv[4]) = 0)).");
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts, f.P, f.c);
	check_projection(finished(got), 4, [](size_t a, size_t b) {
		for (size_t x = 0; x < 16; ++x)
			if (!((~x & 3) | (x & a)) && ((x & 5) || (~x & b)) && (x & 10))
				return true;
		return false;
	});
}

TEST_CASE("Which inequation still needs a choice depends on a") {
	// Each pair covers one fixed bit between them, respectively 1, 2
	// and 4. No row has a fixed witness of its own for all a.
	fixture f = make("ex x:bv[4] ((x' & {7}:bv[4]) = 0 "
		"&& !((x & ((a:bv[4] & {3}:bv[4]) | {8}:bv[4])) = 0) "
		"&& !(((x & a' & {1}:bv[4]) | (x & a & {4}:bv[4]) | (x' & {8}:bv[4])) = 0) "
		"&& !(((x & a' & {6}:bv[4]) | (x & b:bv[4] & {8}:bv[4])) = 0)).");
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts, f.P, f.c);
	auto expected = [](size_t a, size_t b) {
		for (size_t x = 0; x < 16; ++x)
			if (!(~x & 7) && (x & ((a & 3) | 8))
				&& ((x & ~a & 1) | (x & a & 4) | (~x & 8))
				&& ((x & ~a & 6) | (x & b & 8))) return true;
		return false;
	};
	check_projection(finished(got), 4, expected);
	const tref counted = ap::count_competing<node_t>(f.quantified);
	CHECK_FALSE(holds(counted, tau::bf_sub));
	check_projection(counted, 4, expected);
}

TEST_CASE("A symbolic forced part may vanish, including under all") {
	for (size_t width = 1; width <= 4; ++width) {
		const std::string type = ":bv[" + std::to_string(width) + "]";
		for (bool dual : { false, true }) {
			const std::string src = (dual ? "all x" : "ex x") + type
				+ (dual ? " !(" : " (") + "(x' & a" + type
				+ ") = 0 && (x & b" + type + ") != 0 && (x' & b) != 0).";
			const auto r = ap::anti_prenex<node_t>(parse(src.c_str()));
			REQUIRE(r.has_value());
			const tref got = ap::count_competing<node_t>(r.value());
			check_projection(got, width, [=](size_t a, size_t b) {
				for (size_t x = 0; x < (size_t{1} << width); ++x)
					if (!(~x & a) && (x & b) && (~x & b)) return !dual;
				return dual;
			});
		}
	}
}

TEST_CASE("Only two of four inequations compete and the tuple must stay disjoint") {
	const tref in = parse("ex x:bv[4] ex y:bv[4] (((x' & {3}:bv[4]) | (x & y)) = 0 "
		"&& (x & {5}:bv[4]) != 0 && (x & {10}:bv[4]) != 0 "
		"&& (x & a:bv[4] & {12}:bv[4]) != 0 && (y & b:bv[4]) != 0).");
	check_projection(ap::count_competing<node_t>(in), 4, [](size_t a, size_t b) {
		for (size_t x = 0; x < 16; ++x) for (size_t y = 0; y < 16; ++y)
			if (!((~x & 3) | (x & y)) && (x & 5) && (x & 10)
				&& (x & a & 12) && (y & b)) return true;
		return false;
	});
}

TEST_CASE("solve returns a value that extends to a zero of the original equation") {
	const tref in = parse("ex x:bv[4] ((x' & {3}:bv[4]) = 0 "
		"&& (x & {5}:bv[4]) != 0 && (x & {10}:bv[4]) != 0 && (x' & a:bv[4]) != 0).");
	for (auto mode : { solver_mode::general, solver_mode::minimum, solver_mode::maximum }) {
		auto s = solve<node_t>(in, { .mode = mode });
		REQUIRE(s.has_value());
		REQUIRE(s.value().size() == 1);
		const tref at = rewriter::replace<node_t>(in, s.value());
		CHECK(get_free_vars<node_t>(at).empty());
		// Put the answer back, then try all sixteen extensions.
		REQUIRE(is_child_quantifier<node_t>(at));
		const size_t type = bv_type_id<node_t>(4);
		const tref x = tau::get_typed(tau::bf,
			tau::trim_right_sibling(ap::binder_var<node_t>(at)), type);
		const tref body = ap::binder_body<node_t>(at);
		bool found = false;
		for (size_t v = 0; v < 16; ++v) {
			const tref t = tau::get(body).substitute(x,
				pack_value_constant<node_t>(type, v));
			found |= tau::get(fuse_constants<node_t>(t)).equals_T();
		}
		CHECK(found);
	}
}

TEST_CASE("solve puts both choices on the two free bits") {
	const tref in = parse("(x:bv[4]' & {3}:bv[4]) = 0 && (x & {5}:bv[4]) != 0 "
		"&& (x & {10}:bv[4]) != 0 && (x & {12}:bv[4]) != 0 && (x' & {12}:bv[4]) != 0.");
	auto s = solve<node_t>(in, solver_options{});
	REQUIRE(s.has_value());
	REQUIRE(s.value().size() == 1);
	// Exactly 7 and 11 satisfy all five tests.
	const auto bits = pack_modular_bits<node_t>(bv_type_id<node_t>(4),
		s.value().begin()->second);
	REQUIRE(bits.has_value());
	CHECK((*bits == "0111" || *bits == "1011"));
	const tref at = rewriter::replace<node_t>(in, s.value());
	CHECK(tau::get(fuse_constants<node_t>(at)).equals_T());
}

// --- opaque? ----------------------------------------------------------------------

TEST_CASE("V1: what neither engine reads freezes its component") {
	SUBCASE("a reference") {
		// `x·a = 0` shares `x` with `q(x)`: one component, the whole
		// clause, re-wrapped exactly.
		fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& q(x:bv[2])).");
		const auto ref = std::ranges::find_if(f.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::wff_ref); });
		REQUIRE(ref != f.conjuncts.end());
		CHECK(ap::finite_opaque<node_t>(*ref, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		check_structure(got, f);
	}
	SUBCASE("a unit with a chain in its body") {
		// `∃x (x·a = 0 ∧ ∀y (∀_z (x·y·z·r(w)) = 0))`: the solver cannot
		// translate the unit, and `x` binds the other conjunct to it. The
		// chain's piece holds `w` free in a reference, so it stays a chain.
		const size_t bv2 = bv_type_id<node_t>(2);
		const tref x = tau::build_bf_variable("x", bv2);
		const tref xyz = tau::build_bf_and(tau::build_bf_and(
			tau::build_bf_and(x, tau::build_bf_variable("y", bv2)),
			tau::build_bf_variable("z", bv2)), ref_of("w"));
		const tref unit = tau::build_wff_all(
			tau::build_variable("y", bv2),
			build_bf_eq_0<node_t>(fall("z", xyz)), false);
		const tref xa = build_bf_eq_0<node_t>(tau::build_bf_and(x,
			tau::build_bf_variable("a", bv2)));
		fixture f = make(tau::build_wff_ex(tau::build_variable("x", bv2),
			tau::build_wff_and(xa, unit), false));
		const auto u = std::ranges::find_if(f.conjuncts,
			is_child_quantifier<node_t>);
		REQUIRE(u != f.conjuncts.end());
		CHECK(ap::finite_opaque<node_t>(*u, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 2);
		check_structure(got, f);
	}
	SUBCASE("an impure conjunct carrying a chain") {
		// `∃x (x ⊞ ∀_y (y·a) = 0)`: the chain keeps it from being LINEAR,
		// hence from the finite side, and from the solver.
		const size_t bv2 = bv_type_id<node_t>(2);
		const tref chain = fall("y", tau::build_bf_and(
			tau::build_bf_variable("y", bv2),
			tau::build_bf_variable("a", bv2)));
		fixture f = make(tau::build_wff_ex(tau::build_variable("x", bv2),
			build_bf_eq_0<node_t>(tau::build_bf_add(
				tau::build_bf_variable("x", bv2), chain)), false));
		REQUIRE(f.conjuncts.size() == 1);
		CHECK(ap::finite_opaque<node_t>(f.conjuncts[0], owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_structure(got, f);
	}
	SUBCASE("an order atom is not frozen") {
		// `<` compares arithmetically, which both engines read.
		fixture f = make("ex x (!(a:bv[2] < x:bv[2])).");
		REQUIRE(f.conjuncts.size() == 1);
		CHECK(!ap::finite_opaque<node_t>(f.conjuncts[0], owner(f)));
	}
}

// --- SPLIT_ARITHMETIC -------------------------------------------------------------

TEST_CASE("V2: the split") {
	SUBCASE("a pure conjunct rides with the impure one it shares x with") {
		// `x × b = 0` is impure and shares `x` with `x·a = 0`; the `y`
		// conjunct shares nothing and is pure.
		fixture f = make("ex x ex y (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& x:bv[2] * b:bv[2] = { 0 }:bv[2] "
			"&& !(y:bv[2] & c:bv[2] = { 0 }:bv[2])).");
		REQUIRE(f.conjuncts.size() == 3);
		const ap::block Xx{ f.P[0] }, Xy{ f.P[1] };
		trefs A, B;
		for (tref m : f.conjuncts)
			(ap::fv_meets<node_t>(m, Xx) ? A : B).push_back(m);
		REQUIRE(A.size() == 2);
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, A));
		CHECK(same_list(sp.hit_vars, Xx));
		CHECK(same_list(sp.rest, B));
		CHECK(same_list(sp.rest_vars, Xy));
	}
	SUBCASE("an all-pure clause leaves A empty") {
		// Two pure literals: nothing for the solver.
		fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
		const auto sp = arithmetic_split(f);
		CHECK(sp.hit.empty());
		CHECK(sp.hit_vars.empty());
		CHECK(same_list(sp.rest, f.conjuncts));
		CHECK(same_list(sp.rest_vars, f.P));
	}
	SUBCASE("an all-impure clause leaves B empty") {
		// An arithmetic atom and an order atom the guard declines:
		// nothing for the finite side.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 0 }:bv[2] "
			"&& !(c:bv[2] < x:bv[2] * b:bv[2])).");
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, f.conjuncts));
		CHECK(same_list(sp.hit_vars, f.P));
		CHECK(sp.rest.empty());
		CHECK(sp.rest_vars.empty());
	}
	SUBCASE("LINEAR conjuncts and the pure ones they share x with go to B") {
		// A sum, an order atom and a pure literal over `x`, beside the
		// declined product over `y`.
		fixture f = make("ex x ex y (x:bv[2] + b:bv[2] = { 1 }:bv[2] "
			"&& !(c:bv[2] < x:bv[2]) && !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& y:bv[2] * d:bv[2] = { 1 }:bv[2]).");
		REQUIRE(f.conjuncts.size() == 4);
		const ap::block Xx{ f.P[0] }, Xy{ f.P[1] };
		trefs A, B;
		for (tref m : f.conjuncts)
			(ap::fv_meets<node_t>(m, Xy) ? A : B).push_back(m);
		REQUIRE(B.size() == 3);
		CHECK(std::ranges::count_if(B, ap::is_linear_arithmetic<node_t>)
			== 2);
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, A));
		CHECK(same_list(sp.hit_vars, Xy));
		CHECK(same_list(sp.rest, B));
		CHECK(same_list(sp.rest_vars, Xx));
	}
}

// --- the solver side --------------------------------------------------------------

TEST_CASE("V3: the solver side, closed") {
	SUBCASE("satisfiable: T") {
		// `x = 1`.
		fixture f = make("ex x (x:bv[2] * x:bv[2] = { 1 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("unsatisfiable: F") {
		// The squares modulo 4 are 0 and 1.
		fixture f = make("ex x (x:bv[2] * x:bv[2] = { 2 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V4: the solver side, open") {
	SUBCASE("valid: T") {
		// `x = 1` for every `a`.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = a:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("neither: the exact re-wrap") {
		// An odd `a` has an inverse modulo 4, an even one none: not
		// valid, not unsatisfiable.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 1 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

TEST_CASE("V5: an order atom over a declined term reaches the solver") {
	SUBCASE("valid: T") {
		// `x = 0` squares to 0, below every `a`.
		fixture f = make("ex x (!(a:bv[2] < x:bv[2] * x:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("neither: the exact re-wrap") {
		// Unsigned order over the squares 0 and 1: `a ≤ 1` alone is
		// satisfiable.
		fixture f = make("ex x (!(x:bv[2] * x:bv[2] < a:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

// --- both sides -------------------------------------------------------------------

TEST_CASE("V6: both sides decided") {
	SUBCASE("the solver's T beside the finite T") {
		// `x = 1`; the elements 1 and 2 are left for `y`.
		fixture f = make("ex x ex y (x:bv[2] * a:bv[2] = a:bv[2] "
			"&& !(y:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] = { 3 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("the finite side's F decides over bv[1]") {
		// R13's clause for `y`: bv[1] has no third element.
		fixture f = make("ex x ex y (x:bv[1] * a:bv[1] = a:bv[1] "
			"&& !(y:bv[1] = { 0 }:bv[1]) "
			"&& !(y:bv[1] = { 1 }:bv[1])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V7: open sides sharing a free variable") {
	SUBCASE("each side open alone") {
		// See `joint`: the two sides as clauses of their own.
		fixture fx = make("ex x (x:bv[2] * x:bv[2] + a:bv[2] "
			"= { 1 }:bv[2]).");
		CHECK(binder_count(ap::eliminate_finite_clause<node_t>(
			fx.conjuncts, fx.P, fx.c)) == 1);
		fixture fy = make("ex y (y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		// The disequations convert to `y·1 = 1` and `y·2 = 2`, which pin
		// `y`.
		const tref gy = ap::eliminate_finite_clause<node_t>(
			fy.conjuncts, fy.P, fy.c);
		CHECK(binder_count(gy) == 0);
		check_against_source(gy, fy);
	}
	SUBCASE("sharing a, together unsatisfiable: the block closing a "
		"decides F") {
		// The solver side re-wraps beside the finite side's verdict on
		// `a`; the enclosing block over `a` closes them and decides `F`.
		fixture f = make(joint);
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(!tau::get(got).equals_F());
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
		const ap::block A = get_free_vars<node_t>(got);
		REQUIRE(A.size() == 1);
		auto c = ap::ctx<node_t>::for_component(A, false);
		CHECK(tau::get(ap::eliminate_block<node_t>(got, A, c)).equals_F());
	}
	SUBCASE("V7b: no shared variable, two units") {
		// `b` for `a` on the finite side: the sides are independent; `y`
		// is pinned as in `fy`.
		fixture f = make("ex x ex y (x:bv[2] * x:bv[2] + a:bv[2] "
			"= { 1 }:bv[2] && y:bv[2] & b:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

// --- keep mode --------------------------------------------------------------------

TEST_CASE("V8: keep mode folds the pure side's chain") {
	// The callback is asked on the pure side's `pos`, `∀_y (y·a′) = 0`, and
	// keeps it SLID to y's levels, where every piece is closed and folds
	// (§1). No chain is left, and each side alone is open (V7), so the
	// solver side's unit stays for an enclosing block to close.
	fixture f = make(joint, true);
	size_t chains = 0;
	const ap::keep_functional_fn<node_t> keep_all = [&chains](tref n) {
		if (!ap::strip_chain<node_t>(n).first.empty()) ++chains;
		return true;
	};
	f.c.kf = keep_all;
	const tref got = ap::eliminate_finite_clause<node_t>(
		f.conjuncts, f.P, f.c);
	CHECK(chains > 0);
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	CHECK(binder_count(got) == 1);
	check_against_source(got, f);
}

TEST_CASE("V9: a chain's conjunct freezes the arithmetic atom sharing its "
	"variable") {
	// `∃x (x + a = 0 ∧ ∀_y (y ∪ x×b) = 0)`: the finite side does not read `x`
	// under `×` and the solver has no binder in a term, so the chain's
	// conjunct freezes, taking the arithmetic atom that shares `x`: both
	// re-wrap as one unit over `x`.
	const size_t bv2 = bv_type_id<node_t>(2);
	const tref x = tau::build_bf_variable("x", bv2);
	const tref vx = tau::build_variable("x", bv2);
	const tref xa = build_bf_eq_0<node_t>(tau::build_bf_add(x,
		tau::build_bf_variable("a", bv2)));
	const tref xy = build_bf_eq_0<node_t>(fall("y", tau::build_bf_or(
		tau::build_bf_variable("y", bv2), tau::build_bf_mul(x,
			tau::build_bf_variable("b", bv2)))));
	fixture f = make(tau::build_wff_ex(vx, tau::build_wff_and(xa, xy),
		false), true);
	const auto sp = arithmetic_split(f);
	REQUIRE(sp.hit.size() == 2);
	REQUIRE(sp.rest.empty());
	const size_t before = ap::taint_count<node_t>();
	const tref got = ap::eliminate_finite_clause<node_t>(
		f.conjuncts, f.P, f.c);
	CHECK(ap::taint_count<node_t>() == before);
	CHECK(same(got, rewrapped(f)));
	REQUIRE(binder_count(got) == 1);
	CHECK(same(tau::trim_right_sibling(ap::binder_var<node_t>(got)),
		f.P[0]));
	const tref body = finished(ap::binder_body<node_t>(got));
	CHECK((holds(body, tau::bf_fall) || holds(body, tau::bf_fex)));
	CHECK(holds(body, tau::bf_add));
	check_structure(got, f);
#ifdef TAU_CACHE
	// Neither the side's query nor its two closings reached the solver.
	const tref q = th::convert_to_tau_terms(ap::rewrap<node_t>(
		ap::simplified_and_join<node_t>(sp.hit), sp.hit_vars));
	const trefs Z = get_free_vars<node_t>(q);
	for (tref k : { q, ap::rewrap<node_t>(q, Z, tb::all),
		ap::rewrap<node_t>(q, Z, tb::ex) }) {
		const tref key = ap::canonicalise_binder_ids<node_t>(k);
		for (auto d : { closed_decision::plain, closed_decision::linear })
			CHECK(!ap::lookup<node_t, ap::table::solver_memo>({ key, d }));
	}
#endif
}

// --- several types ----------------------------------------------------------------

TEST_CASE("V10: a component joined by a cast takes the finite method, its cast "
	"atom the sweep") {
	const solver_turns_guard off;
	// `(bv[16]) x ≤ y` joins `x:bv[8]` and `y:bv[16]` into one component of
	// two finite types of one algebra, beside pure atoms of each type. No
	// atom pins a variable, so the dispatch reads both types; the cast atom
	// is LINEAR and keeps the component on the finite side, whose sweep
	// decides it without the solver.
	auto check_routed = [](const fixture& f) {
		REQUIRE(ap::types_of<node_t>(f.P).size() == 2);
		CHECK(ap::method<node_t>(ap::types_of<node_t>(f.P))
			== ap::method_kind::finite);
		const auto sp = arithmetic_split(f);
		CHECK(sp.hit.empty());
		CHECK(std::ranges::any_of(sp.rest, [](tref m) {
			return ap::is_order_atom<node_t>(
				ap::atom_of<node_t>(m)); }));
	};
	SUBCASE("satisfiable: T") {
		// `x = y = 16`.
		fixture f = make("ex x ex y (!(y:bv[16] < (bv[16]) x:bv[8]) "
			"&& x:bv[8] & { 15 }:bv[8] = { 0 }:bv[8] "
			"&& !(x:bv[8] = { 0 }:bv[8]) "
			"&& y:bv[16] & { 65280 }:bv[16] = { 0 }:bv[16]).");
		check_routed(f);
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_block<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("unsatisfiable: F") {
		// `y ≤ 15` while the widened `x` is at least 16.
		fixture f = make("ex x ex y (!(y:bv[16] < (bv[16]) x:bv[8]) "
			"&& x:bv[8] & { 15 }:bv[8] = { 0 }:bv[8] "
			"&& !(x:bv[8] = { 0 }:bv[8]) "
			"&& y:bv[16] & { 65520 }:bv[16] = { 0 }:bv[16]).");
		check_routed(f);
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_block<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V11: a unit whose body mixes two widths is swallowed into the "
	"sweep") {
	// `∀y:bv[4]` around atoms of bv[4] and bv[2]: pure, and of finite types
	// of the block's algebra, so neither engine's `opaque?` freezes it; the
	// pure side's tier-2 query takes it whole and the sweep decides it.
	auto unit_of = [](const fixture& f) {
		const auto u = std::ranges::find_if(f.conjuncts,
			is_child_quantifier<node_t>);
		REQUIRE(u != f.conjuncts.end());
		return *u;
	};
	SUBCASE("T") {
		// `x = 3` answers every `y`.
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& all y (!(y:bv[4] = { 15 }:bv[4]) "
			"|| x:bv[2] = { 3 }:bv[2])).");
		const tref u = unit_of(f);
		CHECK(ap::is_pure_formula<node_t>(u));
		CHECK(!ap::finite_opaque<node_t>(u, owner(f)));
		CHECK(!ap::pure_finite_opaque<node_t>(u, f.P, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("F") {
		// `y = 15` asks `x = 3`, which the other conjunct refuses.
		fixture f = make("ex x (!(x:bv[2] = { 3 }:bv[2]) "
			"&& all y (!(y:bv[4] = { 15 }:bv[4]) "
			"|| x:bv[2] = { 3 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("a type that is not finite freezes the unit") {
		// `y` is `tau`-typed: no engine of bv reads it.
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& all y (y = 0 || x:bv[2] = { 3 }:bv[2])).");
		const tref u = unit_of(f);
		CHECK(ap::finite_opaque<node_t>(u, owner(f)));
		CHECK(ap::pure_finite_opaque<node_t>(u, f.P, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
	}
}

// --- LINEAR conjuncts -------------------------------------------------------------

TEST_CASE("V12: each LINEAR operator lands on the finite side, decided without "
	"the solver") {
	const solver_turns_guard off;
	// Every block is closed, so each answer is `T` or `F`; ASK, cvc5 behind
	// it, is asked the source afterwards and agrees.
	struct row { const char* src; bool truth; };
	const row rows[] = {
		// a sum: `x = 6`
		{ "ex x (x:bv[3] + { 3 }:bv[3] = { 1 }:bv[3]).", true },
		// a difference: `x ⊟ 1 = 7` asks `x = 0`, which is even
		{ "ex x (x:bv[3] - { 1 }:bv[3] = { 7 }:bv[3] "
			"&& x:bv[3] & { 1 }:bv[3] = { 1 }:bv[3]).", false },
		// a constant multiple: `2x` is even
		{ "ex x (x:bv[3] * { 2 }:bv[3] = { 3 }:bv[3]).", false },
		// a shift: `x = 6`
		{ "ex x (x:bv[3] >> { 1 }:bv[3] = { 3 }:bv[3]).", true },
		// a division: `7 / 3 = 2` is the largest quotient
		{ "ex x (x:bv[3] / { 3 }:bv[3] = { 3 }:bv[3]).", false },
		// a remainder: `x = 4`
		{ "ex x (x:bv[3] % { 5 }:bv[3] = { 4 }:bv[3]).", true },
		// `min` stays at most 2, `max` reaches 3
		{ "ex x (min(x:bv[3], { 2 }:bv[3]) = { 3 }:bv[3]).", false },
		{ "ex x (max(x:bv[3], { 2 }:bv[3]) = { 3 }:bv[3]).", true },
		// a cast across two widths: zero-extended below 4, truncated to
		// `y = 5`
		{ "ex x ((bv[4]) x:bv[2] = { 4 }:bv[4]).", false },
		{ "ex y ((bv[2]) y:bv[4] = { 1 }:bv[2] "
			"&& !(y:bv[4] = { 1 }:bv[4])).", true },
		// order atoms: no cycle, and `x = 2`
		{ "ex x ex y (x:bv[3] < y:bv[3] && y:bv[3] < x:bv[3]).", false },
		{ "ex x (!({ 2 }:bv[3] < x:bv[3]) "
			"&& { 1 }:bv[3] < x:bv[3]).", true } };
	for (const row& r : rows) {
		CAPTURE(r.src);
		fixture f = make(r.src);
		CHECK(std::ranges::any_of(f.conjuncts,
			ap::is_linear_arithmetic<node_t>));
		CHECK(arithmetic_split(f).hit.empty());
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_T() == r.truth);
		CHECK(tau::get(got).equals_F() == !r.truth);
		check_against_source(got, f);
		CHECK(ap::ask<node_t>(ap::canonicalise_binder_ids<node_t>(
			f.quantified)) == (r.truth ? ap::answer::sat
				: ap::answer::unsat));
	}
}

TEST_CASE("V13: a conjunct the guard declines reaches the solver, never the "
	"sweep") {
	// A product and a quotient of two variables: every odd square is 1
	// modulo 8, and `7 / 1 = 7`.
	for (const char* src : { "ex x (x:bv[3] * x:bv[3] = { 1 }:bv[3]).",
		"ex x ex y (x:bv[3] / y:bv[3] = { 7 }:bv[3])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		REQUIRE(f.conjuncts.size() == 1);
		REQUIRE((holds(f.conjuncts[0], tau::bf_mul)
			|| holds(f.conjuncts[0], tau::bf_div)));
		CHECK(!ap::is_linear_arithmetic<node_t>(f.conjuncts[0]));
		CHECK(arithmetic_split(f).rest.empty());
		[[maybe_unused]] const size_t asked =
			entries<ap::table::solver_memo>();
		const size_t swept = entries<ap::table::qbf_memo>();
		const ap::call_scope call(
			std::chrono::steady_clock::duration::max());
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(!ap::call_failed());
		CHECK(entries<ap::table::qbf_memo>() == swept);
#ifdef TAU_CACHE
		CHECK(entries<ap::table::solver_memo>() > asked);
#endif
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
}

// --- PURE RELATIVE TO X -----------------------------------------------------------

TEST_CASE("V15: X-free LINEAR arithmetic is a leaf of PURE RELATIVE TO X") {
	// Each clause is one positive over `x` beside `x ≠ 0`, over bv[8] and
	// open in `y` and `z`.
	auto positive = [](const fixture& f) {
		const auto it = std::ranges::find_if(f.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::bf_eq); });
		REQUIRE(it != f.conjuncts.end());
		return *it;
	};
	SUBCASE("an X-free sum is a leaf: tiers 0–1, no sweep, no solver") {
		fixture f = make("ex x (x:bv[8] & (y:bv[8] + z:bv[8]) "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq));
		CHECK(ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(ap::is_pure_equation<node_t>(eq, &f.P));
		CHECK(ap::is_linear_arithmetic<node_t>(eq));
		CHECK(!ap::is_accepted_linear<node_t>(eq, f.P));
		CHECK(!ap::pure_finite_opaque<node_t>(eq, f.P, owner(f)));
		CHECK(arithmetic_split(f).hit.empty());
		const size_t asked = entries<ap::table::solver_memo>();
		const size_t swept = entries<ap::table::qbf_memo>();
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(entries<ap::table::qbf_memo>() == swept);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(binder_count(got) == 0);
		CHECK(!tau::get(got).equals_T());
		CHECK(!tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("a product of two variables is no leaf") {
		fixture f = make("ex x (x:bv[8] & (y:bv[8] * z:bv[8]) "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(!ap::is_linear_arithmetic<node_t>(eq));
		CHECK(same_list(arithmetic_split(f).hit, f.conjuncts));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
	}
	SUBCASE("a sum holding the block variable is no leaf") {
		fixture f = make("ex x ((x:bv[8] + y:bv[8]) & z:bv[8] "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(ap::is_linear_arithmetic<node_t>(eq));
		CHECK(!ap::pure_finite_opaque<node_t>(eq, f.P, owner(f)));
		CHECK(same_list(arithmetic_split(f).rest, f.conjuncts));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
	}
}

// --- a closed unit ----------------------------------------------------------------

TEST_CASE("V14: a closed unit is one query of the engine that reads it") {
	// Each source is the unit itself, its `ctx` the one over its own block.
	auto decided = [](const char* src) {
		fixture f = make(src);
		return ap::decide_closed_finite_unit<node_t>(
			ap::prepare_terms<node_t>(f.quantified), f.c);
	};
	SUBCASE("LINEAR: the sweep decides it, no solver asked") {
		const solver_turns_guard off;
		[[maybe_unused]] const size_t asked =
			entries<ap::table::solver_memo>();
		CHECK(tau::get(decided("ex z (!({ 1 }:bv[3] < z:bv[3]) "
			"&& !(z:bv[3] < { 1 }:bv[3])).")).equals_T());
		CHECK(tau::get(decided("ex z (!({ 1 }:bv[3] < z:bv[3]) "
			"&& !(z:bv[3] < { 2 }:bv[3])).")).equals_F());
		CHECK(entries<ap::table::solver_memo>() == asked);
	}
	SUBCASE("impure: the solver decides it") {
		// V3's squares modulo 4.
		CHECK(tau::get(decided("ex x (x:bv[2] * x:bv[2] "
			"= { 1 }:bv[2]).")).equals_T());
		CHECK(tau::get(decided("ex x (x:bv[2] * x:bv[2] "
			"= { 2 }:bv[2]).")).equals_F());
	}
	SUBCASE("opaque: the unit stays") {
		fixture f = make("ex x (x:bv[2] = { 0 }:bv[2] && q(x:bv[2])).");
		const tref u = ap::prepare_terms<node_t>(f.quantified);
		CHECK(same(ap::decide_closed_finite_unit<node_t>(u, f.c), u));
	}
}

// Run these two cases in separate processes for cold tables. For at most
// six variables the first word of patterns holds every corner equally often.
// The low half of each pair of runs is the cofactor with variable i off.
static void influence_trial(bool score) {
	for (size_t n = 3; n <= 6; ++n) {
		std::string prefix, terms, rows;
		for (size_t i = 1; i < n; ++i) {
			const std::string x = "x" + std::to_string(i);
			prefix += "ex " + x + ":bv[2] ";
			if (i > 1) terms += " | ";
			terms += x;
			rows += " && !((" + x + " & " + (i == 1 ? "a" : "b") + ":bv[2]) = 0)";
		}
		const auto src = prefix + "ex z:bv[2] ((z & (" + terms + ")) = 0" + rows + ").";
		fixture f = make(src.c_str());
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P, f.c);
		REQUIRE(s.comps.size() == 1);
		auto order = f.P;
		if (score) {
			ap::fast_paths_detail::patterns<node_t> p{ &f.P, {}, {} };
			const auto t = p.of(tb::build_bdd(s.comps.front().F));
			REQUIRE(t.low == t.up);
			const uint64_t word = t.low.front();
			size_t best = 0;
			int high = -1;
			for (size_t i = 0; i < n; ++i) {
				const size_t step = size_t{1} << i;
				const uint64_t low = ~uint64_t{0} / ((uint64_t{1} << step) + 1);
				const int count = std::popcount((word ^ (word >> step)) & low);
				if (count > high) best = i, high = count;
			}
			// z changes the equation in every context except all zeros.
			REQUIRE(best == n - 1);
			const auto at = order.begin() + static_cast<std::ptrdiff_t>(best);
			std::rotate(order.begin(), at, at + 1);
		}
		const auto got = ap::eliminate_uncontested<node_t>(s.conjuncts, order, f.c);
		REQUIRE(got.has_value());
		// Choose z = 0 and every other word full.
		check_projection(finished(*got), 2, [](size_t a, size_t b) {
			return a != 0 && b != 0;
		});
	}
}

TEST_CASE("Common choice in binder order") { influence_trial(false); }
TEST_CASE("Common choice with highest influence first") { influence_trial(true); }

} // TEST_SUITE

// --- the arithmetic isolation's reading -------------------------------------------

namespace {

// Computed at its first call, as bv8_type_id is: a type id needs the parser
// tables and the dictionary, which a variable initialized before main may
// not find built yet.
size_t bv8() { return bv8_type_id<node_t>(); }

tref v8(const char* name) { return tau::build_bf_variable(name, bv8()); }
tref k8(uint64_t v) {
	return pack_modular_constant<node_t>(bv8(), modular_word(8, v).to_bits());
}
tref var8(const char* name) { return tau::trim(v8(name)); }

/// The atoms as written, no hook between them, and prepared: what the
/// router reads in the backed regime.
tref eq(tref l, tref r) {
	return ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::bf_eq, l, r)));
}
tref lt(tref l, tref r) {
	return ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::bf_lt, l, r)));
}
tref negated(tref a) { return tau::get(tau::wff, tau::get(tau::wff_neg, a)); }

/// The side @p i of the literal @p c.
tref side(tref c, size_t i) {
	const auto& t = tau::get(ap::atom_of<node_t>(c))[0];
	return i ? t.second() : t.first();
}

/// The only occurrence of @p x in @p r.
const ap::occurrence& only(const ap::arith_reading<node_t>& r, tref x) {
	const auto o = r.of(x);
	REQUIRE(o.size() == 1);
	return o[0];
}

bool word_is(const modular_word& w, uint64_t v) {
	return w == modular_word(8, v);
}

/// @p rest holds the monomial {@p a} with @p c alone, and @p constant.
bool rest_is(const ap::form_rest& rest, tref a, uint64_t c,
	uint64_t constant)
{
	return rest.size() == 1 && rest[0].m.size() == 1
		&& same(rest[0].m[0], a) && word_is(rest[0].c, c)
		&& word_is(rest.constant(), constant);
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: the reading") {

using kind = ap::occurrence_kind;

TEST_CASE("R1: an arithmetic leaf side reads as its form") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	// `3 × x ⊞ y = z`: the left side one leaf, the right a decision variable.
	const tref c = eq(build_bf_add<node_t>(build_bf_mul<node_t>(k8(3), x), y),
		z);
	REQUIRE(!term_handle<node_t>::is_bdd_backed(side(c, 0)));
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 1)));
	const ap::arith_reading<node_t> r(c, { var8("x"), var8("y") });
	CHECK(r.is_equation());
	CHECK(!r.negated());
	const ap::occurrence& ox = only(r, var8("x"));
	CHECK(ox.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(ox), 3));
	// p = 3·x + y − z: the rest of x is y − z.
	const ap::form_rest rest = r.rest(ox);
	REQUIRE(rest.size() == 2);
	CHECK(word_is(rest.constant(), 0));
	const ap::occurrence& oy = only(r, var8("y"));
	CHECK(oy.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(oy), 1));
	CHECK(r.rest(oy).size() == 2);
	CHECK(r.form(0).terms.size() == 3);
	// `z` is no block variable: no occurrence.
	CHECK(r.of(var8("z")).empty());
	CHECK(r.occurrences().size() == 2);
}

TEST_CASE("R2: a lone decision variable reads as its monomial") {
	const tref x = v8("x"), y = v8("y");
	const tref c = negated(eq(x, build_bf_add<node_t>(y, k8(1))));
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	CHECK(r.negated());
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(o), 1));
	// p = x − y − 1
	CHECK(rest_is(r.rest(o), y, 255, 255));
}

TEST_CASE("R3: the complement of either reads as -AF - 1") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	SUBCASE("of a decision variable") {
		const tref c = eq(build_bf_neg<node_t>(x), build_bf_add<node_t>(y,
			k8(1)));
		REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		CHECK(word_is(r.coefficient(o), 255));
		// p = −x − 1 − y − 1
		CHECK(rest_is(r.rest(o), y, 255, 254));
	}
	SUBCASE("of an arithmetic leaf") {
		const tref c = eq(build_bf_neg<node_t>(build_bf_add<node_t>(x, y)),
			z);
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		CHECK(word_is(r.coefficient(o), 255));
		CHECK(word_is(r.rest(o).constant(), 255));
	}
}

TEST_CASE("R4: constants and the terminals") {
	const tref xy = build_bf_add<node_t>(v8("x"), v8("y"));
	auto constant_of_rest = [](tref c) {
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		return r.rest(o).constant();
	};
	CHECK(word_is(constant_of_rest(eq(xy, tau::_0(bv8()))), 0));
	// The terminal 1 is every bit set, 2ⁿ − 1.
	CHECK(word_is(constant_of_rest(eq(xy, tau::_1(bv8()))), 1));
	CHECK(word_is(constant_of_rest(eq(xy, k8(5))), 251));
}

TEST_CASE("R5: any other BDD is one Boolean atom, a Boolean side") {
	const tref x = v8("x"), y = v8("y"), w = v8("w"), z = v8("z");
	const tref xy = build_bf_and<node_t>(x, y);
	const tref backed = eq(xy, w);
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(backed, 0)));
	const ap::arith_reading<node_t> r(backed, { var8("x"), var8("y") });
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::boolean_side);
	CHECK(same(o.key, side(backed, 0)));
	CHECK(word_is(r.coefficient(o), 1));
	CHECK(only(r, var8("y")).kind == kind::boolean_side);
	SUBCASE("the same atom inside a leaf has the same key") {
		// `x·y ⊞ z = 3`: the leaf's plain Boolean atom is keyed by its BDD.
		const tref c = eq(build_bf_add<node_t>(xy, z), k8(3));
		REQUIRE(!term_handle<node_t>::is_bdd_backed(side(c, 0)));
		const ap::arith_reading<node_t> s(c, { var8("x") });
		const ap::occurrence& p = only(s, var8("x"));
		CHECK(p.kind == kind::slot);
		CHECK(same(p.key, o.key));
	}
	SUBCASE("and inside an order atom") {
		const ap::arith_reading<node_t> s(lt(xy, z), { var8("x") });
		const ap::occurrence& p = only(s, var8("x"));
		CHECK(p.kind == kind::slot);
		CHECK(p.side == 0);
		CHECK(same(p.key, o.key));
	}
}

TEST_CASE("R6: a leaf holding x hides it") {
	const tref x = v8("x"), y = v8("y");
	// `x ∪ (x ⊞ 1) = y`: x a decision variable and inside a leaf.
	const tref c = eq(build_bf_or<node_t>(x, build_bf_add<node_t>(x, k8(1))),
		y);
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::unreadable);
	CHECK(o.hidden);
}

TEST_CASE("R7: unreadable occurrences") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	auto occurrence_of_x = [](tref c) { return only(ap::arith_reading<node_t>(c,
		{ var8("x") }), var8("x")); };
	SUBCASE("in a product") {
		const ap::occurrence o = occurrence_of_x(eq(build_bf_mul<node_t>(x, y), z));
		CHECK(o.kind == kind::unreadable);
		CHECK(!o.hidden);
	}
	SUBCASE("under an opaque operator") {
		CHECK(occurrence_of_x(eq(build_bf_div<node_t>(x, k8(3)), z)).kind
			== kind::unreadable);
	}
	SUBCASE("in two monomials") {
		// `x·y ⊞ x = z`: the slot and the variable both hold x.
		CHECK(occurrence_of_x(eq(build_bf_add<node_t>(build_bf_and<node_t>(x, y),
			x), z)).kind == kind::unreadable);
	}
	SUBCASE("with an even coefficient in an order atom") {
		CHECK(occurrence_of_x(lt(build_bf_mul<node_t>(k8(2), x), z)).kind
			== kind::unreadable);
	}
}

TEST_CASE("R8: an order atom reads side by side") {
	const tref x = v8("x"), y = v8("y");
	// `3 × x ⊞ y < x`: one affine form per side.
	const tref c = negated(lt(build_bf_add<node_t>(build_bf_mul<node_t>(k8(3),
		x), y), x));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	CHECK(r.is_order_atom());
	CHECK(r.negated());
	const auto o = r.of(var8("x"));
	REQUIRE(o.size() == 2);
	CHECK(o[0].kind == kind::affine);
	CHECK(o[0].side == 0);
	CHECK(word_is(r.coefficient(o[0]), 3));
	CHECK(rest_is(r.rest(o[0]), y, 1, 0));
	CHECK(o[1].kind == kind::affine);
	CHECK(o[1].side == 1);
	CHECK(word_is(r.coefficient(o[1]), 1));
	CHECK(r.rest(o[1]).size() == 0);
}

TEST_CASE("R9: a negative tree and a binder unit are unread") {
	const tref x = v8("x"), y = v8("y"), z = v8("z"), w = v8("w");
	const tref tree = ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::wff_or, negated(tau::get(tau::wff, tau::get(
			tau::bf_eq, build_bf_add<node_t>(x, y), z))), negated(
			tau::get(tau::wff, tau::get(tau::bf_eq, x, w))))));
	REQUIRE(ap::is_negative_tree<node_t>(tree));
	const ap::arith_reading<node_t> r(tree, { var8("x"), var8("w") });
	CHECK(only(r, var8("x")).kind == kind::unread);
	CHECK(only(r, var8("w")).kind == kind::unread);
	const tref unit = tau::build_wff_all(tau::build_variable("w", bv8()),
		eq(build_bf_add<node_t>(x, w), z), false);
	const ap::arith_reading<node_t> u(unit, { var8("x") });
	CHECK(only(u, var8("x")).kind == kind::unread);
	// A conjunct free of the block has no occurrence.
	CHECK(ap::arith_reading<node_t>(eq(y, z), { var8("x") })
		.occurrences().empty());
}

} // TEST_SUITE

// --- the arithmetic isolation's moves ---------------------------------------------

namespace {

/// `∃X′(indep ∧ clause)`, what an isolation claims equivalent to its input.
tref isolated(const ap::isolation<node_t>& iso) {
	return ap::rewrap<node_t>(ap::simplified_and_join<node_t>(ap::concat(
		trefs{ iso.indep }, iso.conjuncts)), iso.X);
}

/// The isolation of a fixture, required to have rewritten it.
ap::isolation<node_t> isolate(const fixture& f) {
	auto iso = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
	REQUIRE(iso.has_value());
	return *iso;
}

/// The isolation eliminated the whole block: nothing but `indep` is left.
void check_eliminated(const ap::isolation<node_t>& iso, const fixture& f) {
	CHECK(iso.X.empty());
	CHECK(iso.conjuncts.empty());
	check_against_source(isolated(iso), f);
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: COUNT and FM") {

TEST_CASE("I1: COUNT drops the disequations of a variable they cannot pin") {
	SUBCASE("odd coefficients, k = 2") {
		fixture f = make("ex x (!(x:bv[8] + y:bv[8] = z:bv[8]) "
			"&& !(x:bv[8] * { 3 }:bv[8] + w:bv[8] = { 0 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("odd coefficients, k = 3 of 2² values") {
		fixture f = make("ex x (!(x:bv[2] + a:bv[2] = b:bv[2]) "
			"&& !(x:bv[2] + c:bv[2] = d:bv[2]) "
			"&& !(x:bv[2] * { 3 }:bv[2] + e:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("an even coefficient: 2 + 1 < 2²") {
		fixture f = make("ex x (!(x:bv[2] * { 2 }:bv[2] + a:bv[2] "
			"= { 0 }:bv[2]) && !(x:bv[2] + b:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("2 + 2 is not below 2²: CONVERT, no COUNT") {
		// `a = 0, b = 2` excludes all four values. Both disequations are
		// CONVERTED into pure ones, `x` at Boolean positions alone.
		fixture f = make("ex x (!(x:bv[2] * { 2 }:bv[2] + a:bv[2] "
			"= { 0 }:bv[2]) && !(x:bv[2] * { 2 }:bv[2] + b:bv[2] "
			"= { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		for (tref m : iso.conjuncts) {
			CHECK(ap::is_literal<node_t>(m));
			CHECK(ap::is_pure_formula<node_t>(m, nullptr, &iso.X));
		}
		check_against_source(isolated(iso), f);
		check_against_source(ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c), f);
	}
	SUBCASE("a rest holding another block variable") {
		// `y` stays in its slot, read by the pure tiers.
		fixture f = make("ex x ex y (!(x:bv[8] + y:bv[8] = a:bv[8]) "
			"&& !(x:bv[8] + y:bv[8] * { 3 }:bv[8] = b:bv[8]) "
			"&& y:bv[8] & a:bv[8] = { 0 }:bv[8]).");
		const auto iso = isolate(f);
		REQUIRE(iso.conjuncts.size() == 1);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(ap::is_pure_formula<node_t>(iso.conjuncts[0]));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("I2: FM, every PAIR row") {
	struct row { const char* src; size_t atoms; };
	const row rows[] = {
		// ℓ < x, x < υ ↦ ℓ < υ ∧ ℓ ⊞ 1 < υ
		{ "ex x (a:bv[8] < x:bv[8] && x:bv[8] < b:bv[8]).", 2 },
		// ¬(x < ℓ), x < υ ↦ ℓ < υ
		{ "ex x (!(x:bv[8] < a:bv[8]) && x:bv[8] < b:bv[8]).", 1 },
		// ℓ < x, ¬(υ < x) ↦ ℓ < υ
		{ "ex x (a:bv[8] < x:bv[8] && !(b:bv[8] < x:bv[8])).", 1 },
		// ¬(x < ℓ), ¬(υ < x) ↦ ¬(υ < ℓ)
		{ "ex x (!(x:bv[8] < a:bv[8]) && !(b:bv[8] < x:bv[8])).", 1 } };
	for (const row& r : rows) {
		CAPTURE(r.src);
		fixture f = make(r.src);
		const auto iso = isolate(f);
		CHECK(get_cnf_wff_clauses<node_t>(iso.indep).size() == r.atoms);
		check_eliminated(iso, f);
	}
}

TEST_CASE("I3: FM, the LONE rows") {
	SUBCASE("a strict lower alone: ℓ < 2ⁿ − 1") {
		fixture f = make("ex x (a:bv[8] < x:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("a strict upper alone: 0 < υ") {
		fixture f = make("ex x (x:bv[8] < b:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("non-strict alone: T") {
		for (const char* src : { "ex x (!(x:bv[8] < a:bv[8])).",
			"ex x (!(b:bv[8] < x:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(tau::get(iso.indep).equals_T());
			check_eliminated(iso, f);
		}
	}
}

TEST_CASE("I4: FM reads the boundary disequations and CONSTANT RIGHT as "
	"bounds") {
	SUBCASE("¬(x = 0), the strict lower 0") {
		fixture f = make("ex x (!(x:bv[8] = { 0 }:bv[8]) "
			"&& x:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("¬(x = 2ⁿ − 1), the strict upper 2ⁿ − 1") {
		fixture f = make("ex x (!(x:bv[8] = { 255 }:bv[8]) "
			"&& a:bv[8] < x:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("CONSTANT RIGHT's ¬(x < c ⊞ 1), the non-strict lower c ⊞ 1") {
		fixture f = make("ex x ({ 3 }:bv[8] < x:bv[8] "
			"&& x:bv[8] < b:bv[8]).");
		for (tref& m : f.conjuncts)
			if (ap::is_order_atom<node_t>(m)
				&& pack_modular_bits<node_t>(bv8(), side(m, 0)))
					m = ap::simplify_atom<node_t>(m,
						ap::regime::backed);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return ap::is_negated_atom<node_t>(m)
				&& same(side(m, 1), k8(4)); }));
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I5: FM over several bounds, holding outer and block variables") {
	SUBCASE("two lowers and two uppers: four pairs") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] "
			"&& !(x:bv[8] < b:bv[8]) && x:bv[8] < c:bv[8] "
			"&& !(d:bv[8] < x:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a bound holding another block variable") {
		fixture f = make("ex x ex y (y:bv[8] < x:bv[8] "
			"&& x:bv[8] < a:bv[8] + y:bv[8] "
			"&& !(y:bv[8] < b:bv[8])).");
		const auto iso = isolate(f);
		CHECK(std::ranges::none_of(iso.X, [&f](tref v) {
			return same(v, f.P[0]); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a chain of bounds eliminates the block") {
		fixture f = make("ex x ex y (a:bv[8] < y:bv[8] "
			"&& y:bv[8] < x:bv[8] && x:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I6: an unreadable candidate is skipped, FM goes on with the next") {
	// `x` in a product fails RE_CHECK; `y` is bounded alone.
	fixture f = make("ex x ex y (x:bv[8] * x:bv[8] = a:bv[8] "
		"&& x:bv[8] < y:bv[8] && y:bv[8] < b:bv[8]).");
	const auto iso = isolate(f);
	CHECK(same_list(iso.X, { f.P[0] }));
	CHECK(std::ranges::none_of(iso.conjuncts, [&f](tref m) {
		return ap::free_in<node_t>(m, f.P[1]); }));
	check_against_source(isolated(iso), f);
}

TEST_CASE("I7: a literal whose form cancels x loses x before x leaves") {
	auto cancels = [](const fixture& f) {
		return std::ranges::any_of(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			return r.is_equation() && r.of(f.P[0]).empty()
				&& !r.vars().empty();
		});
	};
	SUBCASE("FM") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = x:bv[8] "
			"&& a:bv[8] < x:bv[8]).");
		REQUIRE(cancels(f));
		check_eliminated(isolate(f), f);
	}
	SUBCASE("COUNT") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = x:bv[8] "
			"&& !(x:bv[8] + a:bv[8] = b:bv[8])).");
		REQUIRE(cancels(f));
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I8: step 1′ hands the pure tiers what is left: no sweep, no "
	"solver") {
	fixture f = make("ex x ex u (a:bv[8] < x:bv[8] && x:bv[8] < b:bv[8] "
		"&& u:bv[8] & c:bv[8] = { 0 }:bv[8] "
		"&& !(u:bv[8] = { 0 }:bv[8])).");
	const size_t asked = entries<ap::table::solver_memo>();
	const size_t swept = entries<ap::table::qbf_memo>();
	const tref got = ap::eliminate_finite_clause<node_t>(f.conjuncts, f.P,
		f.c);
	CHECK(entries<ap::table::qbf_memo>() == swept);
	CHECK(entries<ap::table::solver_memo>() == asked);
	CHECK(binder_count(got) == 0);
	CHECK(!tau::get(got).equals_T());
	CHECK(!tau::get(got).equals_F());
	check_against_source(got, f);
}

TEST_CASE("I9: an occurrence in a negative tree or a unit blocks both moves") {
	for (const char* src : {
		"ex x (a:bv[8] < x:bv[8] && (!(x:bv[8] + b:bv[8] = c:bv[8]) "
			"|| !(x:bv[8] = d:bv[8]))).",
		"ex x (!(x:bv[8] + a:bv[8] = b:bv[8]) "
			"&& all y (!(y:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + y:bv[8] = c:bv[8])).",
		"ex x (a:bv[8] < x:bv[8] && all y (!(y:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] < y:bv[8]))." })
	{
		CAPTURE(src);
		fixture f = make(src);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return !ap::is_literal<node_t>(m); }));
		CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
	}
}

} // TEST_SUITE

// --- SOLVE, CONVERT, RENAME and the transaction -----------------------------------

namespace {

/// Every conjunct left is PURE RELATIVE TO what is left of the block: the
/// part was kept FULLY PURE.
bool all_pure(const ap::isolation<node_t>& iso) {
	return std::ranges::all_of(iso.conjuncts, [&iso](tref m) {
		return ap::is_pure_formula<node_t>(m, nullptr, &iso.X); });
}

/// The isolation of @p src: no part kept a move.
void check_declined(const char* src) {
	CAPTURE(src);
	fixture f = make(src);
	CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: SOLVE, CONVERT, RENAME and the "
	"transaction") {

TEST_CASE("S1: SOLVE with v = 0") {
	SUBCASE("an odd a, unsafe, kept: the part ends fully pure") {
		fixture f = make("ex x (x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a = 1 and a = 2ⁿ − 1, safe") {
		for (const char* src : {
			"ex x (x:bv[8] + y:bv[8] = z:bv[8] "
				"&& !(x:bv[8] & c:bv[8] = d:bv[8])).",
			"ex x (x:bv[8] * { 255 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& x:bv[8] & c:bv[8] = { 0 }:bv[8]).",
			"ex x (x:bv[3] * { 7 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& x:bv[3] & c:bv[3] = { 0 }:bv[3])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
	}
}

TEST_CASE("S2: SOLVE enters negative trees and binder units") {
	SUBCASE("into a negative tree") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) "
			"|| !(x:bv[8] = c:bv[8]))).");
		REQUIRE(std::ranges::any_of(f.conjuncts,
			ap::is_negative_tree<node_t>));
		check_eliminated(isolate(f), f);
	}
	SUBCASE("into a binder unit") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = c:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a candidate through a tree alone") {
		// `x` is under no arithmetic in its equation, only in the tree.
		fixture f = make("ex x (x:bv[8] = y:bv[8] + { 1 }:bv[8] "
			"&& (!(x:bv[8] + a:bv[8] = b:bv[8]) "
			"|| !(x:bv[8] = c:bv[8]))).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S3: PIVOT ORDER pivots y in 3 × x ⊞ y = z ∧ x < w") {
	// `y` is ring-linear alone, so it goes first and leaves `x` one bound,
	// which FM takes: no multiplier is ever brought in.
	fixture f = make("ex x ex y (x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8] "
		"&& x:bv[8] < w:bv[8]).");
	const auto iso = isolate(f);
	CHECK(!holds(iso.indep, tau::bf_mul));
	check_eliminated(iso, f);
}

TEST_CASE("S4: SOLVE with v > 0, the mask") {
	SUBCASE("t·M_v = 0 is conjoined and x stays at Boolean positions") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a disequation of lower valuation is CONVERTED first") {
		fixture f = make("ex x (x:bv[8] * { 4 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& !(x:bv[8] * { 2 }:bv[8] + a:bv[8] = b:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a disequation of valuation at least v loses x") {
		// `4·x` reads the mask as `R`: nothing holds `x` afterwards.
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& !(x:bv[8] * { 4 }:bv[8] + a:bv[8] = b:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("skipped when x is in an order atom") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] < w:bv[8]).");
	}
	SUBCASE("bv[2] and bv[3], the valuation n − 1") {
		for (const char* src : {
			"ex x (x:bv[2] * { 2 }:bv[2] + y:bv[2] = z:bv[2] "
				"&& x:bv[2] & c:bv[2] = d:bv[2]).",
			"ex x (x:bv[3] * { 4 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& x:bv[3] & c:bv[3] = d:bv[3]).",
			"ex x (x:bv[3] * { 2 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& !(x:bv[3] + a:bv[3] = b:bv[3]) "
				"&& x:bv[3] & c:bv[3] = d:bv[3])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(same_list(iso.X, f.P));
			CHECK(all_pure(iso));
			check_against_source(isolated(iso), f);
		}
	}
}

TEST_CASE("S5: CONVERT") {
	for (const char* src : {
		// v = 0: `¬(x = R)`
		"ex x (!(x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).",
		// v > 0: `¬(t·M_v ∪ (x + R)·M_{n−v} = 0)`
		"ex x (!(x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("beside an unread occurrence at Boolean positions") {
		// CONVERT rewrites its literal alone; the tree holds `x` at Boolean
		// positions, so the part is kept fully pure.
		fixture f = make("ex x (!(x:bv[8] * { 2 }:bv[8] + a:bv[8] "
			"= { 0 }:bv[8]) && (!(x:bv[8] & b:bv[8] = { 0 }:bv[8]) "
			"|| !(x:bv[8] & c:bv[8] = d:bv[8]))).");
		REQUIRE(std::ranges::any_of(f.conjuncts,
			ap::is_negative_tree<node_t>));
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(std::ranges::any_of(iso.conjuncts,
			ap::is_negative_tree<node_t>));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("bv[2]: ∃x(x = 0 ∧ ¬(2x ⊞ 1 = 0)) is T") {
		fixture f = make("ex x (x:bv[2] = { 0 }:bv[2] "
			"&& !(x:bv[2] * { 2 }:bv[2] + { 1 }:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
}

TEST_CASE("S6: RENAME, an affine form") {
	SUBCASE("c odd, c ≠ 1, then FM") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] * { 3 }:bv[8] "
			"&& x:bv[8] * { 3 }:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("r ≠ 0, then FM") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] + c:bv[8] "
			"&& x:bv[8] + c:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("two affine forms fail RE_CHECK") {
		check_declined("ex x (a:bv[8] < x:bv[8] * { 3 }:bv[8] "
			"&& x:bv[8] < b:bv[8]).");
	}
	SUBCASE("then SOLVE: the renamed equation stays ring-linear") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] + c:bv[8] "
			"&& x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8]).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S6b: RENAME below every operator") {
	SUBCASE("the clause is left without a free variable") {
		for (const char* src : {
			"ex x ((x:bv[8] + y:bv[8]) / { 7 }:bv[8] = { 3 }:bv[8]).",
			"ex x ((x:bv[8] * { 3 }:bv[8] + y:bv[8]) / { 7 }:bv[8] "
				"= { 3 }:bv[8] && !((x:bv[8] * { 3 }:bv[8] + y:bv[8]) "
				"% { 5 }:bv[8] = { 1 }:bv[8])).",
			"ex x ((y:bv[8] * z:bv[8] - x:bv[8]) / { 7 }:bv[8] "
				"= { 40 }:bv[8]).",
			"ex x (((x:bv[8] + y:bv[8]) / { 7 }:bv[8]) "
				"% { 5 }:bv[8] = { 3 }:bv[8] "
				"&& x:bv[8] + y:bv[8] < { 24 }:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			for (tref m : iso.conjuncts)
				CHECK(!ap::free_in<node_t>(m, var8("y")));
			check_against_source(isolated(iso), f);
			check_against_source(ap::eliminate_finite_clause<node_t>(
				f.conjuncts, f.P, f.c), f);
		}
	}
	SUBCASE("x in two forms, or a free variable outside the form") {
		check_declined("ex x ((x:bv[8] + y:bv[8]) / { 7 }:bv[8] = { 3 }:bv[8] "
			"&& (x:bv[8] - y:bv[8]) / { 7 }:bv[8] = { 3 }:bv[8]).");
		check_declined("ex x ((x:bv[8] + y:bv[8]) / { 7 }:bv[8] = y:bv[8]).");
	}
}

TEST_CASE("S7: RENAME, a slot") {
	SUBCASE("(x & a) ⊞ y = z: x ⊞ y = z and the cube x·a′ = 0, then SOLVE") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("a Boolean side factoring through the slot is rewritten") {
		for (const char* src : {
			"ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
				"&& (x:bv[8] & a:bv[8]) | b:bv[8] = c:bv[8]).",
			// the Boolean side holds an X-free arithmetic leaf
			"ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
				"&& (x:bv[8] & a:bv[8]) | (b:bv[8] + c:bv[8]) "
				"= d:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
	}
	SUBCASE("a Boolean side that does not factor: RENAME does nothing") {
		check_declined("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& x:bv[8] | b:bv[8] = c:bv[8]).");
	}
	SUBCASE("both sides of one equation Boolean sides of x") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) | b:bv[8] "
			"= (x:bv[8] & a:bv[8]) | c:bv[8]).");
		const auto both = std::ranges::find_if(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			const auto o = r.of(f.P[0]);
			return o.size() == 1 && o[0].kind == ap::occurrence_kind
				::boolean_side && o[0].second_key != nullptr;
		});
		REQUIRE(both != f.conjuncts.end());
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a literal whose form cancels x is cancelled first") {
		// `(x & b) ⊞ y = (x & b) ⊞ w` holds an atom of another key, which
		// cancels: it becomes `y = w`.
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & b:bv[8]) + y:bv[8] "
			"= (x:bv[8] & b:bv[8]) + w:bv[8]).");
		const auto iso = isolate(f);
		CHECK(get_cnf_wff_clauses<node_t>(iso.indep).size() == 2);
		check_eliminated(iso, f);
	}
	SUBCASE("an atom of another key cancelling in p is left as it is") {
		// The one slot is `x & a`; `x & b`, and the opaque `x ≫ 1`, cancel
		// between the sides and stay on both. The renamed `x` is
		// ring-linear, and SOLVE eliminates it.
		for (const char* src : {
			"ex x ((x:bv[8] & a:bv[8]) + (x:bv[8] & b:bv[8]) + y:bv[8] "
				"= (x:bv[8] & b:bv[8]) + z:bv[8]).",
			"ex x ((x:bv[8] & a:bv[8]) + (x:bv[8] >> { 1 }:bv[8]) "
				"+ y:bv[8] = (x:bv[8] >> { 1 }:bv[8]) + z:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			REQUIRE(f.conjuncts.size() == 1);
			const ap::arith_reading<node_t> r(f.conjuncts[0], f.P);
			const auto o = r.of(f.P[0]);
			REQUIRE(o.size() == 1);
			REQUIRE(o[0].kind == ap::occurrence_kind::slot);
			const auto iso = isolate(f);
			CHECK(!tau::get(iso.indep).equals_T());
			check_eliminated(iso, f);
		}
	}
	SUBCASE("a bare x blocks it: SOLVE eliminates x directly") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) < w:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("an order atom with d ≠ 1 skips it") {
		check_declined("ex x ((x:bv[8] & a:bv[8]) < y:bv[8] "
			"&& z:bv[8] < (x:bv[8] & a:bv[8])).");
		check_declined("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) < w:bv[8]).");
	}
	SUBCASE("d = 1: renamed, the cube folds to T, and FM follows") {
		fixture f = make("ex x ((x:bv[8] ^ b:bv[8]) < y:bv[8] "
			"&& z:bv[8] < (x:bv[8] ^ b:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a slot met in a leaf and in an order atom at once, d = 1") {
		fixture f = make("ex x ((x:bv[8] ^ b:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] ^ b:bv[8]) < w:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("then the mask: x stays, the part pure") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) * { 2 }:bv[8] "
			"+ y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) | b:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S8: several block variables") {
	SUBCASE("SOLVE turns another variable's product ring-linear") {
		// `x ← y·y ⊞ a` cancels `y·y`: `y = a ⊞ b`, which SOLVE takes.
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] * y:bv[8] + a:bv[8] "
			"&& y:bv[8] * y:bv[8] + y:bv[8] = x:bv[8] + b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("SOLVE leaves the next variable a boundary bound for FM") {
		// `x ← y ⊞ 1` makes `¬(x = 1)` the strict lower `¬(y = 0)`.
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] + { 1 }:bv[8] "
			"&& !(x:bv[8] = { 1 }:bv[8]) && y:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("SOLVE, then RENAME, then FM") {
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] + c:bv[8] "
			"&& a:bv[8] < x:bv[8] - c:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("one candidate skipped by RE_CHECK, the other eliminated") {
		fixture f = make("ex x ex y (x:bv[8] * x:bv[8] + x:bv[8] = a:bv[8] "
			"&& y:bv[8] + x:bv[8] = b:bv[8] "
			"&& y:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0] }));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S9: the transaction") {
	SUBCASE("an impure ALL pass rolls back to the SAFE pass") {
		// ALL solves `x` by 3⁻¹, which puts `u·u` under the Boolean side;
		// SAFE solves `v` alone and leaves `x` as it entered.
		fixture f = make("ex x ex u ex v (x:bv[8] * { 3 }:bv[8] "
			"+ u:bv[8] * u:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8] "
			"&& v:bv[8] + u:bv[8] = e:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_mul); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a SOLVE the SAFE guard refuses rolls back: declined") {
		// `u·u` makes the witness non-affine, and `x & c = d` mentions `x`.
		check_declined("ex x ex u (x:bv[8] + u:bv[8] * u:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
	}
	SUBCASE("a unit at Boolean positions refuses a non-ground mask") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] & x:bv[8] = { 0 }:bv[8]) "
			"|| w:bv[8] = c:bv[8] + d:bv[8])).");
	}
	SUBCASE("a unit holding x under arithmetic refuses a non-ground mask") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
	}
	SUBCASE("a unit the split takes to the finite side keeps a ground mask") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] = { 4 }:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] & x:bv[8] = { 0 }:bv[8]) "
			"|| w:bv[8] = c:bv[8] + d:bv[8])).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(std::ranges::any_of(iso.conjuncts,
			is_child_quantifier<node_t>));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a unit holding x under arithmetic rolls a ground mask back") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] = { 4 }:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
	}
}

TEST_CASE("S10: a part holding a cast is declined") {
	check_declined("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
		"&& (bv[16]) x:bv[8] < w:bv[16]).");
}

TEST_CASE("S11: the guard on SOLVE") {
	SUBCASE("SAFE keeps x under a min witness, no other unsafe move") {
		// ALL solves `x` and leaves `u` under `min`; SAFE solves `v` alone.
		fixture f = make("ex x ex u ex v (x:bv[8] + min(u:bv[8], c:bv[8]) "
			"= z:bv[8] && x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] + u:bv[8] = e:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_min); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE keeps x under a min witness, beside an unsafe move") {
		// ALL solves `v` by 3⁻¹ as well; SAFE solves `y` alone.
		fixture f = make("ex x ex u ex v ex y (x:bv[8] "
			"+ min(u:bv[8], c:bv[8]) = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] * { 3 }:bv[8] + u:bv[8] = e:bv[8] "
			"&& y:bv[8] + u:bv[8] = g:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1], f.P[2] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_min); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE solves an affine witness within B") {
		// ALL solves `v` by 3⁻¹ and leaves `u` under `u·u`.
		fixture f = make("ex x ex u ex v (x:bv[8] + u:bv[8] = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] * { 3 }:bv[8] + u:bv[8] = g:bv[8] "
			"&& u:bv[8] * u:bv[8] = h:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1], f.P[2] }));
		CHECK(!all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE refuses an affine witness widening an atom past B") {
		// `x & u = d` would hold 13 variables.
		check_declined("ex x ex u (x:bv[8] + a1:bv[8] + a2:bv[8] "
			"+ a3:bv[8] + a4:bv[8] + a5:bv[8] + a6:bv[8] + a7:bv[8] "
			"+ a8:bv[8] + a9:bv[8] + a10:bv[8] = z:bv[8] "
			"&& x:bv[8] & u:bv[8] = d:bv[8] "
			"&& u:bv[8] * u:bv[8] = g:bv[8]).");
		fixture f = make("ex x ex u (x:bv[8] + a1:bv[8] + a2:bv[8] "
			"= z:bv[8] && x:bv[8] & u:bv[8] = d:bv[8] "
			"&& u:bv[8] * u:bv[8] = g:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("ALL keeps a min witness out of a unit") {
		check_declined("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
		fixture f = make("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a ground witness enters a unit, which ends closed in indep") {
		fixture f = make("ex x (x:bv[8] = { 5 }:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = { 3 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(holds(iso.indep, tau::wff_all));
		check_eliminated(iso, f);
	}
}

TEST_CASE("S12: a conjunct installed has the BA constants of each leaf fused") {
	// SOLVE on `x ⊞ 5 = 0` substitutes `x ← 251`, and `251·3′` is 248.
	const tref y = var8("y");
	// The members of the leaf `ℓ` of the installed `y·ℓ = 0`, as reached.
	auto members = [&y](const ap::isolation<node_t>& iso) {
		REQUIRE(is_child<node_t>(iso.indep, tau::bf_eq));
		const auto& e = tau::get(iso.indep)[0];
		const tref l = tau::trim_right_sibling(e.first());
		const tref r = tau::trim_right_sibling(e.second());
		REQUIRE(tau::get(l).equals_0() != tau::get(r).equals_0());
		const tref s = tau::get(l).equals_0() ? r : l;
		REQUIRE(th::is_bdd_backed(s));
		const tb::ref b = th::convert_to_handle(s).get();
		REQUIRE(!tb::leaf(b));
		CHECK(same(tb::get_var(b), y));
		CHECK(tb::child(b, false) == tb::F);
		REQUIRE(tb::leaf(tb::child(b, true)));
		return get_leaves<node_t>(tb::get_var_term(tb::child(b, true)),
			tau::bf_and);
	};
	auto is_248 = [](tref m) {
		return pack_modular_bits<node_t>(bv8(), fuse_constants<node_t>(m))
			== std::optional<std::string>("11111000");
	};
	SUBCASE("a leaf of constants becomes its constant") {
		fixture f = make("ex x (x:bv[8] + { 5 }:bv[8] = { 0 }:bv[8] "
			"&& x:bv[8] & { 3 }:bv[8]' & y:bv[8] = { 0 }:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		const trefs ms = members(iso);
		REQUIRE(ms.size() == 1);
		CHECK(is_248(ms[0]));
	}
	SUBCASE("a mixed leaf keeps its other member") {
		fixture f = make("ex x (x:bv[8] + { 5 }:bv[8] = { 0 }:bv[8] "
			"&& x:bv[8] & { 3 }:bv[8]' & (z:bv[8] + { 1 }:bv[8]) "
			"& y:bv[8] = { 0 }:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		const trefs ms = members(iso);
		REQUIRE(ms.size() == 2);
		CHECK(std::ranges::count_if(ms, is_248) == 1);
		const tref other = is_248(ms[0]) ? ms[1] : ms[0];
		CHECK(same_list(get_free_vars<node_t>(other), { var8("z") }));
	}
}

} // TEST_SUITE
