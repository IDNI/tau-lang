// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/pure_finite.h: §7 "Finite (pure
// Boolean)" — the method's `opaque?`, SUBSUME_NEGATIVES, the closing of
// FINITE_QUERY, FINITE_TIER2 and ELIMINATE_PURE_FINITE_CLAUSE through its
// tiers.
// Spec: anti_prenex.md §7, §1 (`subsume_max`, the negative tree, the term
// representation).
//
// Every case calls the method DIRECTLY on a parsed `∃P.ψ` over a bitvector
// type, split the way ELIMINATE_BLOCK hands a clause over: the block read
// off the binder chain, the component's ctx over it, and the body prepared
// (`prepare_terms`) and taken as its conjunct list. Every variable is typed
// where it occurs. The ring sum is `^`: Tau parses `+` as arithmetic, LINEAR
// (§1) and read by the sweep, which F13 uses on purpose; F1 freezes a
// product of two variables, which the guard declines. A negative literal is
// spelled `!(l = r)`, the one negative shape invariant 4 leaves.
//
// THE ORACLE is the solver: `bv_equivalent(a, b)` holds when the
// exclusive-or of the two FINISHED formulas is unsatisfiable, its free
// variables read existentially. A reference and a chain are beyond it:
// those claims are structural, and the keep-mode answer is checked through
// its plain re-run, the chains resolved by RESOLVE_FUNCTIONAL_PLAIN.
//
// The observables are the answers, `binder_count`, the delta of
// `taint_count` — global and never reset — and `same` on the shapes.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/eliminate/pure_finite.h"
#include "anti_prenex/driver/driver.h"
#include "anti_prenex/anti_prenex.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using th = term_handle<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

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

/// A parsed `∃P.ψ` split the way ELIMINATE_BLOCK hands it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and `ψ` prepared and taken
/// as its conjunct list — an ∨-node is one conjunct.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed, the oracle's reference
	ap::block P;
	ap::ctx<node_t> c;
	trefs conjuncts;
};

fixture make(const char* src, bool keep = false) {
	fixture f;
	f.quantified = parse(src);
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

/// What every eliminated clause the oracle can read claims: equivalent to
/// `∃P.ψ`, no free variable escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// The binder member and the other member of a two-member conjunction or
/// disjunction.
std::pair<tref, tref> unit_and_rest(tref n) {
	const trefs ms = ap::members<node_t>(n);
	REQUIRE(ms.size() == 2);
	const bool first = is_child_quantifier<node_t>(ms[0]);
	return first ? std::pair{ ms[0], ms[1] } : std::pair{ ms[1], ms[0] };
}

/// `subsume_max` for the scope of one case, restored on the way out. A ctx
/// copies the knob at setup, so the guard precedes `make`.
struct subsume_max_guard {
	const size_t saved = ap::subsume_max;
	explicit subsume_max_guard(size_t v) { ap::subsume_max = v; }
	~subsume_max_guard() { ap::subsume_max = saved; }
};

/// A knob of options.h for the scope of one case, restored on the way out.
/// A ctx copies the sweep budgets at setup, so the guard precedes `make`.
struct knob_guard {
	size_t& knob;
	const size_t saved;
	knob_guard(size_t& knob, size_t v) : knob(knob), saved(knob) {
		knob = v;
	}
	~knob_guard() { knob = saved; }
};

using engine = ap::blast_detail::engine;

/// The sweep universe reset and refilled to at least @p n entries, its size
/// returned. With `qbf_node_max` at that size, a sweep starts without a
/// reset, and once it allocated a node every later sweep resets the universe
/// first, which shrinks it (blast.h): a universe still past `qbf_node_max`
/// saw one sweep.
size_t universe_at(size_t n) {
	using handle = ap::blast_detail::handle;
	{
		knob_guard g(ap::qbf_node_max, 0);
		ap::ctx<node_t> c;
		ap::blast_detail::sweep<node_t>(ap::canonicalise_binder_ids<node_t>(
			parse("ex x (x:bv[1] = { 1 }:bv[1]).")), c);
	}
	bdd_init<Bool, ap::sweep_options>();
	auto var = [](uint_t v) {
		return handle::get(engine::add(v, engine::T, engine::F));
	};
	// `x_i ↔ y_i` with every x above every y, on ids far above any sweep's
	// own: shifted copies of one variable share a node, these pairs do not.
	const uint_t base = uint_t(1) << 20, gap = 64;
	ap::blast_detail::sweep_bdd f = handle::one();
	for (uint_t i = 0; engine::V.size() < n && i < gap; ++i)
		f = f & ~(var(base + i) ^ var(base + gap + i));
	REQUIRE(engine::V.size() >= n);
	return engine::V.size();
}

/// One open closing as `query_or_rewrap` asked it.
struct closing_call {
	tref all, ex;
	ap::closing r;
};

/// `query_or_rewrap` on the sweep's path, each open closing recorded.
tref recorded_closing(const trefs& conjuncts, const ap::block& X,
	ap::ctx<node_t>& c, std::vector<closing_call>& calls)
{
	return ap::query_or_rewrap<node_t>(
		ap::simplified_and_join<node_t>(conjuncts), X,
		[&c](tref k) { return ap::decide_finite<node_t>(k, c); },
		[&c, &calls](tref all, tref ex) {
			const ap::closing r =
				ap::decide_finite_open<node_t>(all, ex, c).verdict;
			calls.push_back({ all, ex, r });
			return r;
		});
}

/// What one open closing over a universe at @p budget claims: asked once,
/// answered @p r, by one sweep, untainted.
void check_one_projection(const std::vector<closing_call>& calls,
	ap::closing r, size_t budget, size_t taint_before)
{
	REQUIRE(calls.size() == 1);
	CHECK(calls[0].r == r);
	CHECK(engine::V.size() > budget);
	CHECK(ap::taint_count<node_t>() == taint_before);
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(calls[0].all)
		== (r == ap::closing::valid));
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(calls[0].ex)
		== (r != ap::closing::unsat));
#endif
}

/// `x·a = 0 ∧ x·b ≠ 0 ∧ x·a′·b ≠ 0`: modulo `f = x·a` the two negatives are
/// EQUIVALENT, since `f′·x·b = (x′ ∪ a′)·x·b = x·a′·b`.
const char* const singles =
	"ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
	"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
	"&& !(x:bv[2] & a:bv[2]' & b:bv[2] = { 0 }:bv[2])).";

/// `x·a = 0 ∧ x·b ≠ 0`.
const char* const tier1 =
	"ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
	"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).";

/// `x·a ≠ 0 ∧ ∀y (y·x = 0 ∨ y = 0)`: the unit forces `x = 0` (take
/// `y = 1`), so the clause is unsatisfiable.
const char* const swallowed =
	"ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
	"&& all y (y:bv[2] & x:bv[2] = { 0 }:bv[2] "
	"|| y:bv[2] = { 0 }:bv[2])).";

} // namespace

TEST_SUITE("anti_prenex/eliminate/pure_finite") {

// --- opaque? ----------------------------------------------------------------------

TEST_CASE("F1: what the sweep cannot read freezes its component") {
	SUBCASE("an order atom, beside a component decided F") {
		// `y × y ≤ b` freezes the `y` component; the `x` one is R13's
		// clause over bv[1], whose query is `F` — whatever is frozen.
		fixture f = make("ex x ex y (!(x:bv[1] = { 0 }:bv[1]) "
			"&& !(x:bv[1] = { 1 }:bv[1]) "
			"&& !(b:bv[1] < y:bv[1] * y:bv[1])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("an arithmetic atom, beside a component decided at tier 0") {
		// `x × a = 1` freezes; `∀_y (y ∪ b) = b` leaves `b = 0` beside
		// it.
		fixture f = make("ex x ex y (x:bv[2] * a:bv[2] = { 1 }:bv[2] "
			"&& y:bv[2] | b:bv[2] = { 0 }:bv[2]).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
		REQUIRE(binder_count(got) == 1);
		const auto [unit, rest] = unit_and_rest(got);
		CHECK(same(ap::binder_var<node_t>(unit), f.P[0]));
		CHECK(!ap::fv_meets<node_t>(rest, f.P));
	}
	SUBCASE("a reference, structurally") {
		fixture f = make("ex x ex y (q(x:bv[2]) "
			"&& x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& y:bv[2] | b:bv[2] = { 0 }:bv[2]).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(invariant_4(got));
		CHECK(no_escape(finished(got), f.quantified));
		// ONE binder, over `x`, around the frozen component.
		REQUIRE(binder_count(got) == 1);
		const auto [unit, rest] = unit_and_rest(got);
		REQUIRE(is_child<node_t>(unit, tau::wff_ex));
		CHECK(same(ap::binder_var<node_t>(unit), f.P[0]));
		CHECK(ap::members<node_t>(ap::binder_body<node_t>(unit)).size()
			== 2);
		CHECK(!ap::fv_meets<node_t>(rest, f.P));
	}
	SUBCASE("a unit over a pure body is swallowed, not frozen") {
		// F10 runs this clause end to end.
		fixture f = make(swallowed);
		const auto unit = std::ranges::find_if(f.conjuncts,
			is_child_quantifier<node_t>);
		REQUIRE(unit != f.conjuncts.end());
		CHECK(!ap::pure_finite_opaque<node_t>(*unit, f.P,
			pack_owner_index<node_t>(find_ba_type<node_t>(f.P[0]))));
	}
}

// --- tiers 0 and 1 ----------------------------------------------------------------

TEST_CASE("F2: positives alone are tier 0: pos is the answer") {
	// `∀_x (x ∪ a) = a`, so `pos` is the one atom `a = 0`.
	fixture f = make("ex x (x:bv[2] | a:bv[2] = { 0 }:bv[2]).");
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	check_against_source(got, f);
	CHECK(binder_count(got) == 0);
	CHECK(is_child<node_t>(got, tau::bf_eq));
	CHECK(bv_equivalent(got, parse("a:bv[2] = { 0 }:bv[2].")));
	// The oracle tells a different atom apart.
	CHECK(!bv_equivalent(got, parse("a:bv[2] = { 1 }:bv[2].")));
}

TEST_CASE("F3: one negative literal is tier 1, answered by its condition") {
	// `pos = ∀_x x·a = 0` is `T`; the condition `∃_x (x·a)′·x·b ≠ 0` is
	// `a′·b ≠ 0`.
	fixture f = make(tier1);
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	check_against_source(got, f);
	CHECK(binder_count(got) == 0);
	CHECK(ap::is_negated_equation<node_t>(got));
	CHECK(bv_equivalent(got,
		parse("!(a:bv[2]' & b:bv[2] = { 0 }:bv[2]).")));
}

TEST_CASE("F4: one flat tree is tier 1, one condition per literal") {
	// `∃X` distributes over the tree's `∨`: one condition per literal.
	fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
		"&& (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"|| !(x:bv[2] & c:bv[2] = { 0 }:bv[2]))).");
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	check_against_source(got, f);
	CHECK(binder_count(got) == 0);
	CHECK(ap::is_negative_tree<node_t>(got));
	CHECK(bv_equivalent(got, parse("!(a:bv[2]' & b:bv[2] = { 0 }:bv[2]) "
		"|| !(a:bv[2]' & c:bv[2] = { 0 }:bv[2]).")));
}

// --- SUBSUME_NEGATIVES ------------------------------------------------------------

TEST_CASE("F5: subsumption, rule by rule") {
	SUBCASE("singles: the larger goes, of an equivalent pair the first") {
		// Modulo `f = x·a` the two terms are equivalent (see
		// `singles`): `x·a′·b ⊑ x·b` drops `x·b` when `x·a′·b` comes
		// first, and the reverse test drops `x·a′·b` when `x·b` does.
		fixture f = make(singles);
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(s.conjuncts.size() == 3);
		REQUIRE(s.negatives.size() == 2);
		const tref pos = *std::ranges::find_if(s.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::bf_eq); });
		// `x·a′·b` is the negative over three variables.
		const bool first_small =
			get_free_vars<node_t>(s.negatives[0]).size() == 3;
		const tref small = s.negatives[first_small ? 0 : 1];
		const tref large = s.negatives[first_small ? 1 : 0];
		for (const auto& [clause, survivor] : {
			std::pair{ trefs{ pos, small, large }, small },
			std::pair{ trefs{ pos, large, small }, large } })
		{
			const auto sb = ap::subsume_negatives<node_t>(s.f,
				clause, f.P, f.c);
			REQUIRE(sb.negatives.size() == 1);
			CHECK(same(sb.negatives[0], survivor));
			CHECK(sb.conjuncts.size() == 2);
		}
	}
	SUBCASE("a flat tree keeps its first member, which is a single then") {
		// The same two terms as members: equivalent modulo `f`, so
		// the second one goes, and the tree reduced to one literal
		// takes its place in the clause.
		fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"|| !(x:bv[2] & a:bv[2]' & b:bv[2] = { 0 }:bv[2]))).");
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(s.negatives.size() == 1);
		const tref t = s.negatives[0];
		REQUIRE(ap::is_flat_tree<node_t>(t));
		const trefs ms = ap::members<node_t>(t);
		REQUIRE(ms.size() == 2);
		const size_t at = static_cast<size_t>(
			std::ranges::find(s.conjuncts, t) - s.conjuncts.begin());
		const auto sb = ap::subsume_negatives<node_t>(s.f, s.conjuncts,
			f.P, f.c);
		REQUIRE(sb.negatives.size() == 1);
		CHECK(ap::is_negated_equation<node_t>(sb.negatives[0]));
		CHECK(same(sb.negatives[0], ms[0]));
		REQUIRE(sb.conjuncts.size() == 2);
		CHECK(same(sb.conjuncts[at], ms[0]));
	}
	SUBCASE("a single below a tree member drops the tree; X narrows") {
		// `x·b·c ≤ x·b`: the single implies the tree. `y` sat in the
		// dropped tree alone, so it leaves the block.
		fixture f = make("ex x ex y (!(x:bv[2] & b:bv[2] & c:bv[2] "
			"= { 0 }:bv[2]) && (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"|| !(y:bv[2] & d:bv[2] = { 0 }:bv[2]))).");
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(s.negatives.size() == 2);
		const tref single = *std::ranges::find_if(s.negatives,
			ap::is_negated_equation<node_t>);
		const auto sb = ap::subsume_negatives<node_t>(s.f, s.conjuncts,
			f.P, f.c);
		REQUIRE(sb.negatives.size() == 1);
		CHECK(same(sb.negatives[0], single));
		CHECK(sb.conjuncts.size() == 1);
		REQUIRE(sb.X.size() == 1);
		CHECK(same(sb.X[0], f.P[0]));
	}
	SUBCASE("a single above every tree member goes") {
		// `x·b·c ≤ x·b` and `x·b·d ≤ x·b`: the tree implies the single.
		fixture f = make("ex x (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"&& (!(x:bv[2] & b:bv[2] & c:bv[2] = { 0 }:bv[2]) "
			"|| !(x:bv[2] & b:bv[2] & d:bv[2] = { 0 }:bv[2]))).");
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(s.negatives.size() == 2);
		const tref t = *std::ranges::find_if(s.negatives,
			ap::is_negative_tree<node_t>);
		const auto sb = ap::subsume_negatives<node_t>(s.f, s.conjuncts,
			f.P, f.c);
		REQUIRE(sb.negatives.size() == 1);
		CHECK(same(sb.negatives[0], t));
		CHECK(sb.conjuncts.size() == 1);
	}
	SUBCASE("a tree below another tree drops the other") {
		// Every member of `G₁ = (x·b·c ∨ x·d·e)` is below a member of
		// `G₂ = (x·b ∨ x·d)`: `G₁` implies `G₂`, which goes. `G₁` comes
		// first, the survivor the rule tests against.
		fixture f = make("ex x ((!(x:bv[2] & b:bv[2] & c:bv[2] "
			"= { 0 }:bv[2]) || !(x:bv[2] & d:bv[2] & e:bv[2] "
			"= { 0 }:bv[2])) "
			"&& (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"|| !(x:bv[2] & d:bv[2] = { 0 }:bv[2]))).");
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(s.negatives.size() == 2);
		const bool first_g1 =
			get_free_vars<node_t>(s.negatives[0]).size() == 5;
		const tref g1 = s.negatives[first_g1 ? 0 : 1];
		const tref g2 = s.negatives[first_g1 ? 1 : 0];
		const auto sb = ap::subsume_negatives<node_t>(s.f,
			trefs{ g1, g2 }, f.P, f.c);
		REQUIRE(sb.negatives.size() == 1);
		CHECK(same(sb.negatives[0], g1));
	}
	SUBCASE("above the gate nothing is scanned") {
		subsume_max_guard g(0);
		fixture f = make(singles);
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		const auto sb = ap::subsume_negatives<node_t>(s.f, s.conjuncts,
			f.P, f.c);
		CHECK(sb.negatives.size() == 2);
		REQUIRE(sb.conjuncts.size() == s.conjuncts.size());
		for (size_t i = 0; i < s.conjuncts.size(); ++i)
			CHECK(same(sb.conjuncts[i], s.conjuncts[i]));
	}
}

TEST_CASE("F5b: subsumption end to end") {
	SUBCASE("one negative is left: tier 1") {
		// Either survivor gives the same condition, `a′·b ≠ 0`.
		fixture f = make(singles);
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
		CHECK(binder_count(got) == 0);
		CHECK(ap::is_negated_equation<node_t>(got));
	}
	SUBCASE("under the gate both stay: tier 2, open and undecided") {
		// Not valid (`a = 1` forces `x = 0`), satisfiable (`a = 0`,
		// `b = x = 1`): the query re-wraps.
		subsume_max_guard g(0);
		fixture f = make(singles);
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
		CHECK(binder_count(got) == 1);
	}
}

TEST_CASE("F5c: subsumption relates negatives of one value type alone") {
	// `singles` over bv[2] beside two negatives over bv[4]. Each type has its
	// own `f`: bv[2]'s is `x·a`, modulo which `x·b ⊑ x·a′·b`; bv[4] has no
	// positive, so its `f` is its `0` and `y·c·d ⊑ y·c` plainly. A bv[2]
	// term is never tested against a bv[4] one.
	fixture f = make("ex x ex y (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & a:bv[2]' & b:bv[2] = { 0 }:bv[2]) "
		"&& !(y:bv[4] & c:bv[4] = { 0 }:bv[4]) "
		"&& !(y:bv[4] & c:bv[4] & d:bv[4] = { 0 }:bv[4])).");
	const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
	REQUIRE(s.f.size() == 1);
	CHECK(find_ba_type<node_t>(s.f[0]) == bv_type_id<node_t>(2));
	REQUIRE(s.negatives.size() == 4);
	// The negative of bv[`width`] over `vars` free variables.
	auto negative = [&s](size_t width, size_t vars) {
		const auto it = std::ranges::find_if(s.negatives, [&](tref n) {
			return find_ba_type<node_t>(n) == bv_type_id<node_t>(width)
				&& get_free_vars<node_t>(n).size() == vars; });
		REQUIRE(it != s.negatives.end());
		return *it;
	};
	const tref xb = negative(2, 2), xab = negative(2, 3);
	const tref yc = negative(4, 2), ycd = negative(4, 3);
	const tref pos = *std::ranges::find_if(s.conjuncts, [](tref m) {
		return is_child<node_t>(m, tau::bf_eq); });
	const auto sb = ap::subsume_negatives<node_t>(s.f,
		trefs{ pos, xb, ycd, xab, yc }, f.P, f.c);
	REQUIRE(sb.negatives.size() == 2);
	CHECK(same(sb.negatives[0], xb));
	CHECK(same(sb.negatives[1], ycd));
	// End to end, the two widths read by one tier-2 query.
	check_against_source(ap::eliminate_pure_finite_clause<node_t>(
		f.conjuncts, f.P, f.c), f);
}

// --- the middle tier --------------------------------------------------------------

TEST_CASE("F6: the middle tier") {
	SUBCASE("the root literal decided exactly, the rest one unit") {
		// `pos = ∀_x x·d = 0` is `T`, the root literal's condition is
		// `a·d′ ≠ 0`, and `∃x(x·d = 0 ∧ x·b ≠ 0 ∧ x·c ≠ 0)` is neither
		// valid (`b = 0`) nor unsatisfiable (`d = 0`, `b = c = x = 1`).
		fixture f = make("ex x (x:bv[2] & d:bv[2] = { 0 }:bv[2] "
			"&& (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"|| (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & c:bv[2] = { 0 }:bv[2])))).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
		REQUIRE(binder_count(got) == 1);
		REQUIRE(is_child<node_t>(got, tau::wff_or));
		const auto [unit, literal] = unit_and_rest(got);
		CHECK(is_child<node_t>(unit, tau::wff_ex));
		CHECK(bv_equivalent(literal,
			parse("!(a:bv[2] & d:bv[2]' = { 0 }:bv[2]).")));
	}
	SUBCASE("a root literal whose condition is T leaves no unit") {
		// `∃_x (x·d)′·x′ = ∃_x x′ = 1`: `x = 0` satisfies the clause.
		fixture f = make("ex x (x:bv[2] & d:bv[2] = { 0 }:bv[2] "
			"&& (!(x:bv[2]' = { 0 }:bv[2]) "
			"|| (!(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & c:bv[2] = { 0 }:bv[2])))).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
}

// --- tier 2 -----------------------------------------------------------------------

TEST_CASE("F7: tier 2, closed queries") {
	const size_t before = ap::taint_count<node_t>();
	SUBCASE("R13's clause over bv[1] is F") {
		fixture f = make("ex x (!(x:bv[1] = { 0 }:bv[1]) "
			"&& !(x:bv[1] = { 1 }:bv[1])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("over bv[2] the elements 1 and 2 are left: T") {
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] = { 3 }:bv[2])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	// The sweep decides both: no budget bound.
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("F8: tier 2, open queries closed both ways") {
	const size_t before = ap::taint_count<node_t>();
	SUBCASE("valid: T") {
		// Four elements, at most two excluded.
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] = a:bv[2])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("unsatisfiable: F") {
		// Over bv[1], `a` or `a′` is `0`.
		fixture f = make("ex x (!(x:bv[1] & a:bv[1] = { 0 }:bv[1]) "
			"&& !(x:bv[1] & a:bv[1]' = { 0 }:bv[1])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("neither: the exact re-wrap of the prepared clause") {
		// Not valid (`a = 0`), satisfiable (`a = b = x = 1`).
		fixture f = make("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, ap::rewrap<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P)));
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("F9: one query per part") {
	SUBCASE("parts sharing no free variable stay two units") {
		// Each part needs its free variable mixed, neither `0` nor `1`.
		fixture f = make("ex x ex y ("
			"!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & a:bv[2]' = { 0 }:bv[2]) "
			"&& !(y:bv[2] & b:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & b:bv[2]' = { 0 }:bv[2])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(binder_count(got) == 2);
		check_against_source(got, f);
	}
	SUBCASE("a part of converted disequations leaves its pin to pos") {
		// The `x` part needs `a` mixed. The `y` part's disequations join
		// to the atoms `1` and `2`, so they become `y·1 = 1` and
		// `y·2 = 2`: the part holds positives alone and `pos`, `a′ = 0`,
		// stands for it. One part stays open, and the pin `a = 1` that
		// makes the whole `F` is left to an enclosing SIMPLIFY.
		const size_t before = ap::taint_count<node_t>();
		fixture fx = make("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & a:bv[2]' = { 0 }:bv[2])).");
		CHECK(binder_count(ap::eliminate_pure_finite_clause<node_t>(
			fx.conjuncts, fx.P, fx.c)) == 1);
		fixture fy = make("ex y (y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		check_against_source(ap::eliminate_pure_finite_clause<node_t>(
			fy.conjuncts, fy.P, fy.c), fy);
		fixture f = make("ex x ex y ("
			"!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & a:bv[2]' = { 0 }:bv[2]) "
			"&& y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		check_against_source(ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c), f);
		CHECK(ap::taint_count<node_t>() == before);
	}
	SUBCASE("parts sharing a free variable re-wrap, and the block closing "
		"them decides F") {
		// The `x` part needs `a·3 ≠ 3`; the `y` part, under `y ≤ 3`,
		// needs both low bits of `y ≤ a`, so `a·3 = 3`. Its disequations
		// join to two atoms each and stay, so both parts are open on
		// their own and re-wrap. Together they are unsatisfiable: the
		// enclosing block over `a` swallows both units into one closed
		// query, which decides `F`.
		const size_t before = ap::taint_count<node_t>();
		fixture f = make("ex x ex y ("
			"x:bv[4] & a:bv[4] = { 0 }:bv[4] "
			"&& !(x:bv[4] & { 3 }:bv[4] = { 0 }:bv[4]) "
			"&& y:bv[4] & a:bv[4]' = { 0 }:bv[4] "
			"&& y:bv[4] & { 12 }:bv[4] = { 0 }:bv[4] "
			"&& !(y:bv[4] & { 5 }:bv[4] = { 0 }:bv[4]) "
			"&& !(y:bv[4] & { 10 }:bv[4] = { 0 }:bv[4])).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(!tau::get(got).equals_F());
		CHECK(binder_count(got) == 2);
		check_against_source(got, f);
		const ap::block A = get_free_vars<node_t>(got);
		REQUIRE(A.size() == 1);
		auto c = ap::ctx<node_t>::for_component(A, false);
		CHECK(tau::get(ap::eliminate_pure_finite_clause<node_t>(
			ap::members<node_t>(got), A, c)).equals_F());
		CHECK(ap::taint_count<node_t>() == before);
	}
}

TEST_CASE("F10: a swallowed unit enters the query whole") {
	// See `swallowed`: the open query is unsatisfiable.
	const size_t before = ap::taint_count<node_t>();
	fixture f = make(swallowed);
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	CHECK(tau::get(got).equals_F());
	check_against_source(got, f);
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("F12: a negative the squeeze frees of the block is a part of its own") {
	// `x^b = x^c` squeezes to `b^c = 0`: a tier-2 part over no variable,
	// its query the conjunct itself, open and undecided, so it stays. The
	// `x` part needs `a` mixed and re-wraps; the two share no variable.
	fixture f = make("ex x (!(x:bv[2] ^ b:bv[2] = x:bv[2] ^ c:bv[2]) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & a:bv[2]' = { 0 }:bv[2])).");
	for (tref m : f.conjuncts) REQUIRE(ap::fv_meets<node_t>(m, f.P));
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	check_against_source(got, f);
	REQUIRE(binder_count(got) == 1);
	const auto [unit, rest] = unit_and_rest(got);
	CHECK(same(ap::binder_var<node_t>(unit), f.P[0]));
	CHECK(ap::is_negated_equation<node_t>(rest));
	CHECK(!ap::fv_meets<node_t>(rest, f.P));
	CHECK(bv_equivalent(rest,
		parse("!(b:bv[2] ^ c:bv[2] = { 0 }:bv[2]).")));
}

// --- LINEAR conjuncts -------------------------------------------------------------

TEST_CASE("F13: a LINEAR conjunct rides through SQUEEZE untouched and forces "
	"tier 2") {
	const auto owner = [](const fixture& f) {
		return pack_owner_index<node_t>(find_ba_type<node_t>(f.P[0])); };
	SUBCASE("neither a positive nor a negative") {
		fixture f = make("ex x (x:bv[3] + { 1 }:bv[3] = y:bv[3] "
			"&& x:bv[3] & a:bv[3] = { 0 }:bv[3] "
			"&& !(x:bv[3] & b:bv[3] = { 0 }:bv[3])).");
		const auto lin = std::ranges::find_if(f.conjuncts,
			ap::is_linear_arithmetic<node_t>);
		REQUIRE(lin != f.conjuncts.end());
		CHECK(!ap::pure_finite_opaque<node_t>(*lin, f.P, owner(f)));
		const auto s = ap::squeeze<node_t>(f.conjuncts, f.P);
		REQUIRE(!s.decided_false);
		// The very node, in the clause; outside every component and
		// every negative.
		CHECK(std::ranges::find(s.conjuncts, *lin) != s.conjuncts.end());
		CHECK(s.negatives.size() == 1);
		CHECK(std::ranges::none_of(s.negatives, [&lin](tref m) {
			return same(m, *lin); }));
		REQUIRE(s.comps.size() == 1);
		CHECK(s.f.size() == 1);
	}
	SUBCASE("a positive LINEAR atom alone: tier 0 would answer T") {
		// `x ⊞ 1 = x` holds for no `x`.
		fixture f = make("ex x (x:bv[2] + { 1 }:bv[2] = x:bv[2]).");
		REQUIRE(f.conjuncts.size() == 1);
		REQUIRE(ap::is_linear_arithmetic<node_t>(f.conjuncts[0]));
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("beside one negative: tier 1 would answer T") {
		// `x ⊞ 1 = 0` asks `x = 3`, which the negative refuses.
		fixture f = make("ex x (!(x:bv[2] = { 3 }:bv[2]) "
			"&& x:bv[2] + { 1 }:bv[2] = { 0 }:bv[2]).");
		const tref got = ap::eliminate_pure_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("a declined product freezes") {
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 1 }:bv[2]).");
		REQUIRE(f.conjuncts.size() == 1);
		CHECK(!ap::is_linear_arithmetic<node_t>(f.conjuncts[0]));
		CHECK(ap::pure_finite_opaque<node_t>(f.conjuncts[0], f.P,
			owner(f)));
	}
}

// --- the open closings ------------------------------------------------------------

TEST_CASE("F14: one projection answers both closings of an open query") {
	struct row { const char* q; ap::closing r; };
	const row rows[] = {
		// Eight elements, at most two excluded.
		{ "ex x (!(x:bv[3] = { 0 }:bv[3]) "
			"&& !(x:bv[3] = a:bv[3])).", ap::closing::valid },
		// `x ≤ 2` is a single atom, so `x·a` and `x·a′` are not both
		// nonzero.
		{ "ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2] & a:bv[2]' = { 0 }:bv[2]) "
			"&& x:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]).",
			ap::closing::unsat },
		// Not valid (`a = 0`), satisfiable (`a = b = x = 1`).
		{ "ex x (!(x:bv[3] & a:bv[3] = { 0 }:bv[3]) "
			"&& !(x:bv[3] & b:bv[3] = { 0 }:bv[3])).",
			ap::closing::neither } };
	for (const row& r : rows) {
		INFO(std::string(r.q));
		const size_t budget = universe_at(size_t(1) << 12);
		knob_guard g(ap::qbf_node_max, budget),
			o(ap::qbf_open_node_max, budget);
		fixture f = make(r.q);
		std::vector<closing_call> calls;
		const size_t before = ap::taint_count<node_t>();
		const tref got = recorded_closing(f.conjuncts, f.P, f.c, calls);
		check_one_projection(calls, r.r, budget, before);
		check_against_source(got, f);
		if (r.r == ap::closing::neither) CHECK(same(got, ap::rewrap<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P)));
	}
}

TEST_CASE("F15: over a junction the projection is built whole") {
	// No block: the query is the conjunction itself, open in `a` and `b`.
	struct row { const char* q; ap::closing r; };
	const row rows[] = {
		{ "(a:bv[2] ^ b:bv[2]) ^ b:bv[2] = a:bv[2] "
			"&& (a:bv[2] ^ b:bv[2]) ^ a:bv[2] = b:bv[2].",
			ap::closing::valid },
		{ "a:bv[2] & b:bv[2] = { 1 }:bv[2] "
			"&& a:bv[2] & { 1 }:bv[2] = { 0 }:bv[2].",
			ap::closing::unsat },
		{ "a:bv[2] = { 1 }:bv[2] && b:bv[2] = { 2 }:bv[2].",
			ap::closing::neither } };
	for (const row& r : rows) {
		INFO(std::string(r.q));
		const trefs conjuncts = get_cnf_wff_clauses<node_t>(parse(r.q));
		REQUIRE(conjuncts.size() == 2);
		const size_t budget = universe_at(size_t(1) << 12);
		knob_guard g(ap::qbf_node_max, budget),
			o(ap::qbf_open_node_max, budget);
		ap::ctx<node_t> c;
		std::vector<closing_call> calls;
		const size_t before = ap::taint_count<node_t>();
		const tref got = recorded_closing(conjuncts, {}, c, calls);
		check_one_projection(calls, r.r, budget, before);
		CHECK(tau::get(got).equals_T() == (r.r == ap::closing::valid));
		CHECK(tau::get(got).equals_F() == (r.r == ap::closing::unsat));
	}
}

TEST_CASE("F16: past the open budget a pure query re-wraps, asks nothing and "
	"taints once") {
	// `x ≤ b` and `a·b = 0` give `x·a = 0`: unsatisfiable. The open sweep
	// stops at `qbf_open_node_max`, far under `qbf_node_max`, having filled
	// the universe to its cap, and no solver question is posed. The block
	// that closes the re-wrap decides it under `qbf_node_max`.
	constexpr size_t budget = 16;
	const size_t start = universe_at(2);
	REQUIRE(start <= budget);
	REQUIRE(start + budget < ap::qbf_node_max);
	knob_guard g(ap::qbf_open_node_max, budget);
	fixture f = make("ex x (!(x:bv[4] & a:bv[4] = { 0 }:bv[4]) "
		"&& !(x:bv[4] & a:bv[4]' = { 0 }:bv[4]) "
		"&& x:bv[4] & b:bv[4] = x:bv[4] "
		"&& b:bv[4] & a:bv[4] = { 0 }:bv[4]).");
	std::vector<closing_call> calls;
	const size_t before = ap::taint_count<node_t>();
	const tref got = recorded_closing(f.conjuncts, f.P, f.c, calls);
	CHECK(same(got, ap::rewrap<node_t>(
		ap::simplified_and_join<node_t>(f.conjuncts), f.P)));
	REQUIRE(calls.size() == 1);
	CHECK(calls[0].r == ap::closing::unknown);
	CHECK(engine::V.size() == start + budget);
	CHECK(ap::taint_count<node_t>() == before + 1);
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(calls[0].all));
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(calls[0].ex));
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(calls[0].all));
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(calls[0].ex));
#endif
	const tref closed = ap::canonicalise_binder_ids<node_t>(finished(
		ap::rewrap<node_t>(got, get_free_vars<node_t>(got))));
	CHECK(ap::decide_finite<node_t>(closed, f.c) == false);
	CHECK(ap::taint_count<node_t>() == before + 1);
}

TEST_CASE("F17: past the open budget a LINEAR query re-wraps, asks nothing "
	"and taints once") {
	constexpr size_t budget = 16;
	const size_t start = universe_at(2);
	REQUIRE(start <= budget);
	knob_guard g(ap::qbf_open_node_max, budget);
	fixture f = make("ex x (x:bv[4] + y:bv[4] = z:bv[4] "
		"&& !(x:bv[4] & y:bv[4] = { 0 }:bv[4])).");
	std::vector<closing_call> calls;
	const size_t before = ap::taint_count<node_t>();
	const tref got = recorded_closing(f.conjuncts, f.P, f.c, calls);
	CHECK(same(got, ap::rewrap<node_t>(
		ap::simplified_and_join<node_t>(f.conjuncts), f.P)));
	REQUIRE(calls.size() == 1);
	CHECK(calls[0].r == ap::closing::unknown);
	CHECK(engine::V.size() == start + budget);
	CHECK(ap::taint_count<node_t>() == before + 1);
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(calls[0].all));
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(calls[0].ex));
#endif
}

TEST_CASE("F18: the same open query again is answered by the tables") {
	const size_t budget = universe_at(size_t(1) << 12);
	knob_guard g(ap::qbf_node_max, budget), o(ap::qbf_open_node_max, budget);
	const char* const src = "ex x (!(x:bv[3] & a:bv[3] = { 1 }:bv[3]) "
		"&& !(x:bv[3] & b:bv[3] = { 2 }:bv[3])).";
	fixture f = make(src);
	std::vector<closing_call> calls;
	const tref first = recorded_closing(f.conjuncts, f.P, f.c, calls);
	REQUIRE(calls.size() == 1);
	const size_t swept = engine::V.size();
	REQUIRE(swept > budget);
	fixture again = make(src);
	const tref second = recorded_closing(again.conjuncts, again.P, again.c,
		calls);
	REQUIRE(calls.size() == 2);
	CHECK(calls[1].r == calls[0].r);
	CHECK(same(second, first));
#ifdef TAU_CACHE
	CHECK(engine::V.size() == swept);
#endif
}

// --- the give-up record -----------------------------------------------------------

/// `gave_up` empty for the scope of one case: it is global, and a skip
/// changes what a later case sweeps.
struct gave_up_scope {
	gave_up_scope() { ap::gave_up<node_t>().clear(); }
	~gave_up_scope() { ap::gave_up<node_t>().clear(); }
};

/// The cap `gave_up` holds for @p u, or nothing.
std::optional<size_t> gave_up_at(tref u) {
	const auto& record = ap::gave_up<node_t>();
	const auto it = record.find(u);
	if (it == record.end()) return std::nullopt;
	return it->second;
}

/// Open in `a` and `b`, with no `b·a = 0` to make it unsatisfiable: no
/// table answers it, and its sweep outgrows a budget of 16.
const char* const stuck = "ex x (!(x:bv[4] & a:bv[4] = { 0 }:bv[4]) "
	"&& !(x:bv[4] & a:bv[4]' = { 0 }:bv[4]) "
	"&& x:bv[4] & b:bv[4] = x:bv[4]).";

/// The universe filled for a budget of 16 to stop a sweep exactly.
size_t stuck_universe() {
	const size_t start = universe_at(2);
	REQUIRE(start <= 16);
	REQUIRE(start + 16 < ap::qbf_node_max);
	return start;
}

TEST_CASE("F19: the same open query asked again after it gave up is "
	"skipped") {
	const gave_up_scope clean;
	const size_t start = stuck_universe();
	knob_guard g(ap::qbf_open_node_max, 16);
	fixture f = make(stuck);
	const size_t before = ap::taint_count<node_t>();
	const tref first = ap::finite_tier2<node_t>(f.conjuncts, f.P, f.c);
	REQUIRE(is_child_quantifier<node_t>(first));
	CHECK(engine::V.size() == start + 16);
	CHECK(ap::taint_count<node_t>() == before + 1);
	// The re-wrap and its negation, which an enclosing run holds.
	CHECK(gave_up_at(first) == 16);
	CHECK(gave_up_at(ap::canonically_factored_neg<node_t>(first)) == 16);
	fixture again = make(stuck);
	const tref second = ap::finite_tier2<node_t>(again.conjuncts, again.P,
		again.c);
	CHECK(same(second, first));
	CHECK(engine::V.size() == start + 16);
	CHECK(ap::taint_count<node_t>() == before + 2);
}

/// `∀x.¬stuck` through the pass, which the enclosing block of an alternation
/// holds: its query stops at a budget of 16 and records the negation of its
/// re-wrap. The fold's re-push of this unit asks that same query again.
tref stuck_unit(size_t start) {
	const tref u = ap::process_all_blocks<node_t>(parse(
		"all x (x:bv[4] & a:bv[4] = { 0 }:bv[4] "
		"|| x:bv[4] & a:bv[4]' = { 0 }:bv[4] "
		"|| !(x:bv[4] & b:bv[4] = x:bv[4]))."),
		ap::keep_no_functional<node_t>);
	REQUIRE(is_child_quantifier<node_t>(u));
	REQUIRE(engine::V.size() == start + 16);
	REQUIRE(gave_up_at(u) == 16);
	return u;
}

TEST_CASE("F20: a query holding a unit that gave up is skipped under its cap "
	"and swept under a larger one") {
	const gave_up_scope clean;
	const size_t start = stuck_universe();
	knob_guard g(ap::qbf_open_node_max, 16);
	const tref held = stuck_unit(start);
	// Over one of the free variables; the other stays free.
	const trefs fv = get_free_vars<node_t>(held);
	REQUIRE(fv.size() == 2);
	const ap::block outer{ fv[0] };
	SUBCASE("under the same cap: skipped, and its own re-wrap recorded") {
		auto c = ap::ctx<node_t>::for_component(outer, false);
		const size_t before = ap::taint_count<node_t>();
		const tref got = ap::finite_tier2<node_t>({ held }, outer, c);
		CHECK(engine::V.size() == start + 16);
		CHECK(ap::taint_count<node_t>() > before);
		REQUIRE(is_child_quantifier<node_t>(got));
		CHECK(gave_up_at(got) == 16);
		CHECK(gave_up_at(ap::canonically_factored_neg<node_t>(got)) == 16);
	}
	SUBCASE("under a larger cap: swept and decided") {
		knob_guard larger(ap::qbf_open_node_max, size_t(1) << 12);
		auto c = ap::ctx<node_t>::for_component(outer, false);
		const tref got = ap::finite_tier2<node_t>({ held }, outer, c);
		CHECK(engine::V.size() > start + 16);
		// `a = 1111` or `b = 0` leaves no `x`.
		CHECK(tau::get(got).equals_T());
	}
}

TEST_CASE("F21: a closed query holding a unit that gave up is swept and "
	"decided") {
	const gave_up_scope clean;
	const size_t start = stuck_universe();
	knob_guard g(ap::qbf_open_node_max, 16);
	const tref held = stuck_unit(start);
	const trefs fv = get_free_vars<node_t>(held);
	auto c = ap::ctx<node_t>::for_component(fv, false);
	const tref got = ap::finite_tier2<node_t>({ held }, fv, c);
	CHECK(engine::V.size() > start + 16);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("F22: a sweep stopped by anything but its node cap records "
	"nothing") {
	const gave_up_scope clean;
	const auto& record = ap::gave_up<node_t>();
	SUBCASE("a FAIL") {
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 1 }:bv[2] "
			"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
		{
			const ap::call_scope call(
				std::chrono::steady_clock::duration::max());
			ap::finite_tier2<node_t>(f.conjuncts, f.P, f.c);
			CHECK(ap::call_failed());
		}
		CHECK(record.empty());
	}
	SUBCASE("a check point") {
		stuck_universe();
		knob_guard g(ap::qbf_open_node_max, 16);
		fixture f = make(stuck);
		{
			const ap::call_scope call(
				std::chrono::steady_clock::duration::zero());
			ap::finite_tier2<node_t>(f.conjuncts, f.P, f.c);
			CHECK(ap::time_limit_expired());
		}
		CHECK(record.empty());
	}
	SUBCASE("the id width") {
		// 65 ranked variables of the widest type need more ids than the
		// universe's 2^22.
		std::string q = "ex x (!(x:bv[65535] = a0:bv[65535]";
		for (size_t i = 1; i < 64; ++i)
			q += " ^ a" + std::to_string(i) + ":bv[65535]";
		q += ")).";
		knob_guard g(ap::qbf_open_node_max, 16);
		fixture f = make(q.c_str());
		const size_t before = engine::V.size();
		const tref got = ap::finite_tier2<node_t>(f.conjuncts, f.P, f.c);
		CHECK(is_child_quantifier<node_t>(got));
		CHECK(engine::V.size() == before);
		CHECK(record.empty());
	}
	SUBCASE("a sweep that ends neither") {
		const size_t budget = universe_at(size_t(1) << 12);
		knob_guard g(ap::qbf_open_node_max, budget);
		fixture f = make("ex x (!(x:bv[3] & a:bv[3] = { 0 }:bv[3]) "
			"&& !(x:bv[3] & b:bv[3] = { 0 }:bv[3])).");
		const tref got = ap::finite_tier2<node_t>(f.conjuncts, f.P, f.c);
		CHECK(is_child_quantifier<node_t>(got));
		CHECK(record.empty());
	}
}

TEST_CASE("F23: through an all / ex / all nest one open sweep stops and the "
	"two enclosing queries are skipped") {
	// The innermost run's query is `stuck` with `¬(x·y = 0)` beside it, so
	// that `y` stays free and every enclosing query is open.
	const gave_up_scope clean;
	const size_t start = stuck_universe();
	knob_guard g(ap::qbf_open_node_max, 16);
	const tref phi = parse("all a ex b all x (x:bv[4] & a:bv[4] = { 0 }:bv[4] "
		"|| x:bv[4] & a:bv[4]' = { 0 }:bv[4] "
		"|| !(x:bv[4] & b:bv[4] = x:bv[4]) "
		"|| x:bv[4] & y:bv[4] = { 0 }:bv[4]).");
	const size_t before = ap::taint_count<node_t>();
	const tref got = ap::anti_prenex<node_t>(phi).value();
	// One sweep allocated, the innermost one, up to its cap.
	CHECK(engine::V.size() == start + 16);
	CHECK(ap::taint_count<node_t>() >= before + 3);
	CHECK(binder_count(got) == 3);
	// One unit per level and its negation.
	CHECK(ap::gave_up<node_t>().size() >= 6);
	CHECK(bv_equivalent(got, phi));
}

// --- keep mode --------------------------------------------------------------------

TEST_CASE("F11: keep mode decides F3's conditions at their emission") {
	// `DISCHARGE` asks the callback once on `∀_x` of the positive and on
	// `∃_x` of the condition, as built. Each yes keeps its chain SLID to
	// x's levels, where every piece is closed and folds (§1): no chain and
	// no formula binder stand in the answer.
	fixture f = make(tier1, true);
	size_t chains = 0;
	const ap::keep_functional_fn<node_t> keep_all = [&chains](tref n) {
		if (!ap::strip_chain<node_t>(n).first.empty()) ++chains;
		return true;
	};
	f.c.kf = keep_all;
	const tref got = ap::eliminate_pure_finite_clause<node_t>(f.conjuncts,
		f.P, f.c);
	CHECK(chains > 0);
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	CHECK(binder_count(got) == 0);
	check_against_source(got, f);
}

} // TEST_SUITE
