// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Layer 3 unit tests for src/anti_prenex/eliminate/conditions.h: §7's shared
// helpers — FREEZE_OPAQUE_COMPONENTS, SQUEEZE, POSITIVE_CONDITION,
// NEGATIVE_CONDITION and TREE_CONDITION. Spec: anti_prenex.md §7 (the method
// contract and the shared helpers), §6 (PARTS), §1 (the term representation,
// the negative tree, the zero form, the discharge identities).
//
// Everything runs on PREPARED terms: a block, the component's ctx and its
// order, `prepare_terms` over the clause and its member view — the state the
// method hands its helpers. Untyped variables throughout but in S7, whose
// two widths are its subject: nothing on this path consults a type table. A
// BDD-backed term is never compared by to_str(): term equality is
// `same_function` (equal ROBDDs under one order), and a condition is compared
// FINISHED, up to ∧/∨ order (`matches_wff_mod_and_or`), with the formula
// worked out by hand from the spec.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/eliminate/conditions.h"
#include "anti_prenex/eliminate/eliminate_block.h"

#include <algorithm>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb = tau_term_bdd<node_t>;
using th = term_handle<node_t>;

tref bf(const char* s) {
	tref t = tau::get(s, parse_bf()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
tref wff(const char* s) {
	tref t = tau::get(s, parse_wff()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
/// The trimmed `variable` node of a one-variable term — the shape
/// blocks and free-variable sets hold.
tref vr(const char* s) { return tau::trim(bf(s)); }

tref eq0(tref t)          { return build_bf_eq_0<node_t>(t); }
tref eq(tref l, tref r)   { return tau::build_bf_eq(l, r); }
tref neg(tref n)          { return tau::build_wff_neg(n); }
tref conj(tref l, tref r) { return tau::build_wff_and(l, r); }
tref disj(tref l, tref r) { return tau::build_wff_or(l, r); }
tref land(tref l, tref r) { return build_bf_and<node_t>(l, r); }
tref lor(tref l, tref r)  { return build_bf_or<node_t>(l, r); }
tref lneg(tref t)         { return build_bf_neg<node_t>(t); }
tref lxor(tref l, tref r) { return build_bf_xor<node_t>(l, r); }

tref ex(const char* v, tref body) {
	return tau::build_wff_ex(vr(v), body, false);
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// A real order atom `l <= r`. On a non-bitvector type the construction hooks
/// rewrite `<=` into the equation `l·r′ = 0`, so one does not survive
/// construction here; the parser builds with the hooks disabled, and this
/// helper reproduces that shape the same way.
tref order_atom(const char* l, const char* r) {
	use_hooks_guard<node_t> g(false);
	return tau::build_bf_lteq(bf(l), bf(r));
}

/// The `l = r` sides of an atom, through no negation.
std::pair<tref, tref> sides(tref atom) {
	const tau& t = tau::get(atom);
	REQUIRE(t.is(tau::wff));
	REQUIRE(t[0].has_child());
	return { tau::trim_right_sibling(t[0].first()),
		tau::trim_right_sibling(t[0].second()) };
}

/// Semantic equality of two terms: equal ROBDDs (leaves opaque), both
/// finished first.
bool same_function(tref a, tref b) {
	return tb::build_bdd(th::convert_to_tau_terms(a))
		== tb::build_bdd(th::convert_to_tau_terms(b));
}

/// The formula with every stored BDD spelled out (§3 `FINISH_TERMS`), which
/// is what a result is compared in.
tref finished(tref n) { return th::convert_to_tau_terms(n); }

/// Is there a node of this kind anywhere in `n`?
bool holds(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref m) {
		return tree<node_t>::get(m).is(nt); }) != nullptr;
}

/// A member of `n` content-equal to `m`?
bool has_member(tref n, tref m) {
	for (tref c : ap::members<node_t>(n)) if (same(c, m)) return true;
	return false;
}

/// §5's setup for one component, §1's term representation over it, and the
/// member view of the clause — taken ONCE, the way `ELIMINATE_BLOCK` takes it
/// and the way every helper of §7 wants its clause.
struct prepared_clause {
	ap::block P;
	ap::ctx<node_t> c;
	tref psi;
	trefs conjuncts;
	prepared_clause(const ap::block& block, tref body)
		: P(block), c(ap::ctx<node_t>::for_component(block, false)),
		psi(ap::prepare_terms<node_t>(body)),
		conjuncts(ap::members<node_t>(psi)) {}
};

#ifdef TAU_PACK_HAS_BA_BV
/// A parsed, inferred `∃P.ψ` over typed variables: the block off its binder
/// chain, outermost first, and `ψ`.
std::pair<ap::block, tref> typed_block(const char* src) {
	auto rr = get_nso_rr(src);
	REQUIRE(rr.has_value());
	tref n = rr.value().main->get();
	ap::block P;
	while (is_child_quantifier<node_t>(n)) {
		P.push_back(tau::trim_right_sibling(ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	return { P, n };
}
#endif // TAU_PACK_HAS_BA_BV

/// The atomless method's `opaque?` in the shape gate 4 will carry it: not a
/// (¬)equation, or a (¬)equation whose term hides a block variable in a leaf
/// (§1 leaf hazard — quantification is cofactoring, so `DISCHARGE` would emit
/// that variable free). A negative tree is read literal-wise there; no test
/// here needs that reading.
struct opaque_test {
	ap::block X;
	bool operator()(tref c) const {
		if (!is_child<node_t>(c, tau::bf_eq)
			&& !ap::is_negated_equation<node_t>(c)) return true;
		const trefs leaves =
			ap::leaf_fv<node_t>(ap::term_of<node_t>(c));
		for (tref x : X)
			if (std::binary_search(leaves.begin(), leaves.end(), x,
				tau::subtree_less)) return true;
		return false;
	}
};

} // namespace

TEST_SUITE("anti_prenex/conditions") {

// --- FREEZE_OPAQUE_COMPONENTS -----------------------------------------------------

TEST_CASE("F1: every shape this engine cannot use freezes its component") {
	tref x = vr("x"), y = vr("y");
	// Each opaque conjunct below holds `x`; the transparent `y ∪ b = 0`
	// holds `y` alone and is a component of its own, which nothing
	// freezes.
	const tref transparent = eq0(lor(bf("y"), bf("b")));
	// A reference, an order atom, a binder unit and a temporal operator:
	// none is an equation, and this engine answers no queries, so it can
	// swallow none of them. The hidden leaf is the fifth shape: an
	// equation whose term carries `x` inside a reference argument, where
	// no cofactor reaches it.
	const trefs opaque_shapes{
		wff("f(x)"),
		order_atom("x", "a"),
		ex("z", eq0(lor(bf("z"), bf("x")))),
		tau::build_wff_always(eq0(land(bf("x"), bf("a")))),
		eq0(lor(bf("r(x)"), land(bf("x"), bf("a")))) };
	for (tref o : opaque_shapes) {
		prepared_clause k({ x, y }, conj(o, transparent));
		REQUIRE(k.conjuncts.size() == 2);
		const opaque_test opaque{ k.P };
		// The conversion leaves the clause in content order, so the
		// opaque conjunct is found rather than indexed.
		const size_t at = opaque(k.conjuncts[0]) ? 0 : 1;
		REQUIRE(opaque(k.conjuncts[at]));
		REQUIRE(!opaque(k.conjuncts[1 - at]));

		auto r = ap::freeze_opaque_components<node_t>(k.conjuncts,
			k.P, opaque);
		// the opaque component is re-wrapped over its own variable,
		// and the other one is untouched
		REQUIRE(is_child<node_t>(r.frozen, tau::wff_ex));
		CHECK(same(ap::binder_var<node_t>(r.frozen), x));
		CHECK(same(ap::binder_body<node_t>(r.frozen),
			k.conjuncts[at]));
		REQUIRE(r.conjuncts.size() == 1);
		CHECK(same(r.conjuncts[0], k.conjuncts[1 - at]));
		REQUIRE(r.X.size() == 1);
		CHECK(same(r.X[0], y));
	}
}

TEST_CASE("F2: a component is frozen whole, and a disjoint one is not") {
	tref x = vr("x"), y = vr("y");
	// `∃` does not distribute over `∧` across shared variables: the
	// transparent `x ∪ a = 0` shares `x` with the binder unit, so it
	// cannot keep an `∃x` of its own and is frozen with it. `y ∪ b = 0`
	// shares nothing and stays.
	const tref unit = ex("z", eq0(lor(bf("z"), bf("x"))));
	const tref shared = eq0(lor(bf("x"), bf("a")));
	const tref apart = eq0(lor(bf("y"), bf("b")));
	prepared_clause k({ x, y }, conj(unit, conj(shared, apart)));
	REQUIRE(k.conjuncts.size() == 3);
	const opaque_test opaque{ k.P };
	// The conversion leaves the clause in content order, so each conjunct
	// is found by its shape rather than indexed.
	tref pu = nullptr, ps = nullptr, pa = nullptr;
	for (tref m : k.conjuncts)
		(is_child<node_t>(m, tau::wff_ex) ? pu
			: ap::fv_meets<node_t>(m, { x }) ? ps : pa) = m;
	REQUIRE((pu && ps && pa));
	REQUIRE(!opaque(ps));

	auto r = ap::freeze_opaque_components<node_t>(k.conjuncts, k.P, opaque);
	REQUIRE(is_child<node_t>(r.frozen, tau::wff_ex));
	CHECK(same(ap::binder_var<node_t>(r.frozen), x));
	const tref body = ap::binder_body<node_t>(r.frozen);
	CHECK(has_member(body, pu));
	CHECK(has_member(body, ps));
	// What comes back is the rest of the clause and the rest of the block,
	// each in its own input order.
	REQUIRE(r.conjuncts.size() == 1);
	CHECK(same(r.conjuncts[0], pa));
	REQUIRE(r.X.size() == 1);
	CHECK(same(r.X[0], y));
}

TEST_CASE("F3: no opaque conjunct freezes nothing") {
	tref x = vr("x"), y = vr("y");
	prepared_clause k({ x, y }, conj(eq0(lor(bf("x"), bf("a"))),
		eq0(lor(bf("y"), bf("b")))));
	REQUIRE(k.conjuncts.size() == 2);
	auto r = ap::freeze_opaque_components<node_t>(k.conjuncts, k.P,
		opaque_test{ k.P });
	// `T`, so that a caller can conjoin the frozen part unconditionally.
	CHECK(tau::get(r.frozen).equals_T());
	REQUIRE(r.conjuncts.size() == 2);
	CHECK(same(r.conjuncts[0], k.conjuncts[0]));
	CHECK(same(r.conjuncts[1], k.conjuncts[1]));
	REQUIRE(r.X.size() == 2);
	CHECK(same(r.X[0], x));
	CHECK(same(r.X[1], y));
}

TEST_CASE("F4: the visible variables of a frozen component leave first") {
	tref x = vr("x"), y = vr("y");
	// The unit hides `y`; `x` meets `y` in `x·y = 0` and is hidden nowhere.
	const tref unit = ex("z", eq0(lor(bf("z"), bf("y"))));
	prepared_clause k({ x, y }, conj(unit, conj(eq0(land(bf("x"), bf("y"))),
		neg(eq0(land(bf("x"), bf("a")))))));
	REQUIRE(k.conjuncts.size() == 3);
	auto method = [&k](const trefs& A, const ap::block& Xp) {
		return ap::eliminate_atomless_clause<node_t>(A, Xp, k.c); };
	auto r = ap::freeze_opaque_components<node_t>(method, k.conjuncts, k.P,
		opaque_test{ k.P });
	CHECK(r.conjuncts.empty());
	CHECK(r.X.empty());
	// `∃y(unit ∧ y′·a ≠ 0)`: `x` is gone from the re-wrap.
	REQUIRE(is_child<node_t>(r.frozen, tau::wff_ex));
	CHECK(same(ap::binder_var<node_t>(r.frozen), y));
	CHECK(!ap::fv_meets<node_t>(r.frozen, { x }));
	const trefs body = ap::members<node_t>(
		ap::binder_body<node_t>(r.frozen));
	REQUIRE(body.size() == 2);
	const tref c = body[ap::is_negated_equation<node_t>(body[0]) ? 0 : 1];
	REQUIRE(ap::is_negated_equation<node_t>(c));
	CHECK(same_function(ap::term_of<node_t>(c, ap::regime::backed),
		land(lneg(bf("y")), bf("a"))));

	// A binder the method hands back freezes the component whole.
	auto open = [](const trefs& A, const ap::block& Xp) {
		return ap::rewrap<node_t>(ap::simplified_and_join<node_t>(A),
			Xp); };
	auto whole = ap::freeze_opaque_components<node_t>(open, k.conjuncts, k.P,
		opaque_test{ k.P });
	CHECK(same(whole.frozen, ap::freeze_opaque_components<node_t>(
		k.conjuncts, k.P, opaque_test{ k.P }).frozen));
}

// --- SQUEEZE ------------------------------------------------------------------------

TEST_CASE("S1: the zero form, the component and the negatives") {
	tref x = vr("x");
	prepared_clause k({ x }, conj(eq(bf("x"), bf("a")),
		neg(eq(bf("x"), bf("b")))));
	REQUIRE(k.conjuncts.size() == 2);

	auto r = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!r.decided_false);
	REQUIRE(r.conjuncts.size() == 2);
	// `l = r` became `l + r = 0`, at both polarities.
	REQUIRE(is_child<node_t>(r.conjuncts[0], tau::bf_eq));
	CHECK(tau::get(sides(r.conjuncts[0]).second).equals_0());
	CHECK(same_function(sides(r.conjuncts[0]).first,
		lxor(bf("x"), bf("a"))));
	REQUIRE(ap::is_negated_equation<node_t>(r.conjuncts[1]));
	CHECK(tau::get(sides(ap::atom_of<node_t>(r.conjuncts[1])).second)
		.equals_0());
	// one component over the one positive, and `f` is its term
	REQUIRE(r.comps.size() == 1);
	REQUIRE(r.comps[0].vars.size() == 1);
	CHECK(same(r.comps[0].vars[0], x));
	CHECK(same_function(r.comps[0].F, lxor(bf("x"), bf("a"))));
	REQUIRE(r.f.size() == 1);
	CHECK(same(r.f[0], r.comps[0].F));
	// the negative conjuncts, in the clause's order
	REQUIRE(r.negatives.size() == 1);
	CHECK(same(r.negatives[0], r.conjuncts[1]));
	CHECK(same_function(ap::term_of<node_t>(r.negatives[0]),
		lxor(bf("x"), bf("b"))));
}

TEST_CASE("S2: an atom that folds while it is rewritten") {
	tref x = vr("x");
	const ap::block P{ x };
	// The two sides denote the same function and are spelled differently —
	// one prepared, one not — so the atom does not fold when it is built.
	// The RING SUM is what sees the equality, which is why the rewritten
	// atom has to be simplified again (invariant 6).
	const tref prepared = sides(ap::prepare_terms<node_t>(
		eq0(lor(bf("x"), bf("a"))))).first;
	const tref folding = eq(prepared, lor(bf("a"), bf("x")));
	REQUIRE(is_child<node_t>(folding, tau::bf_eq));
	const tref rides = eq0(land(bf("x"), bf("b")));

	// `T` says nothing about the clause and is dropped.
	auto dropped = ap::squeeze<node_t>(trefs{ folding, rides }, P);
	REQUIRE(!dropped.decided_false);
	REQUIRE(dropped.conjuncts.size() == 1);
	CHECK(is_child<node_t>(dropped.conjuncts[0], tau::bf_eq));
	CHECK(dropped.comps.size() == 1);

	// `F` decides the clause, and nothing after it is computed. Here the
	// two sides are complementary, so the ring sum is `1` and the zero
	// form is `1 = 0`.
	const tref unsatisfiable = eq(sides(ap::prepare_terms<node_t>(
		eq0(bf("x")))).first, lneg(bf("x")));
	REQUIRE(is_child<node_t>(unsatisfiable, tau::bf_eq));
	auto decided = ap::squeeze<node_t>(trefs{ unsatisfiable, rides }, P);
	CHECK(decided.decided_false);
}

TEST_CASE("S3: the components are the parts of the POSITIVES alone") {
	tref x = vr("x"), y = vr("y");
	// The negative holds both block variables, so the push's own incidence
	// pass sees one component; this grouping ignores it and sees two.
	prepared_clause k({ x, y }, conj(eq0(lor(bf("x"), bf("a"))),
		conj(eq0(lor(bf("y"), bf("b"))),
			neg(eq0(land(bf("x"), bf("y")))))));
	REQUIRE(k.conjuncts.size() == 3);

	auto r = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!r.decided_false);
	REQUIRE(r.comps.size() == 2);
	REQUIRE(r.comps[0].vars.size() == 1);
	REQUIRE(r.comps[1].vars.size() == 1);
	// The components follow the clause, which the conversion leaves in
	// content order: `x`'s is found rather than indexed.
	const size_t at = same(r.comps[0].vars[0], x) ? 0 : 1;
	CHECK(same(r.comps[at].vars[0], x));
	CHECK(same_function(r.comps[at].F, lor(bf("x"), bf("a"))));
	CHECK(same(r.comps[1 - at].vars[0], y));
	CHECK(same_function(r.comps[1 - at].F, lor(bf("y"), bf("b"))));
	// `f` is the whole positive part, `⋃_k F_k` over disjoint `X_k`.
	REQUIRE(r.f.size() == 1);
	CHECK(same_function(r.f[0], lor(lor(bf("x"), bf("a")),
		lor(bf("y"), bf("b")))));
	REQUIRE(r.negatives.size() == 1);
	CHECK(ap::is_negated_equation<node_t>(r.negatives[0]));
}

TEST_CASE("S3b: a variable the positives alone hold leaves before the union") {
	// Steps `o_{t-1}·i_t ≤ o_t ≤ i_t ∪ o_{t-1}` between free `i_t`, from
	// `o_0 = 0` to `o_n = 1`: solvable iff some `i_t` meets every element,
	// `⋂ i_t′ = 0`. The union of all steps has 5·2^(n+4) nodes or so.
	auto name = [](const char* v, size_t t) { return v + std::to_string(t); };
	auto chain = [&](size_t n, bool negative, ap::block& P) {
		tref body = conj(eq0(bf("o0")),
			eq0(lneg(bf(name("o", n).c_str()))));
		for (size_t t = 1; t <= n; ++t) {
			const tref o = bf(name("o", t).c_str()),
				p = bf(name("o", t - 1).c_str()),
				i = bf(name("i", t).c_str());
			body = conj(body, eq0(lor(
				land(o, land(lneg(i), lneg(p))),
				land(p, land(i, lneg(o))))));
		}
		if (negative) body = conj(body, neg(eq0(land(bf("o2"),
			bf("a")))));
		P.clear();
		for (size_t t = 0; t <= n; ++t)
			P.push_back(vr(name("o", t).c_str()));
		return body;
	};
	ap::block P;
	{
		prepared_clause k(P, chain(14, false, P));
		auto c = ap::ctx<node_t>::for_component(P, false);
		const auto r = ap::squeeze<node_t>(k.conjuncts, P, c);
		REQUIRE(r.comps.size() == 1);
		CHECK(r.comps[0].vars.empty());
		tref none = lneg(bf("i1"));
		for (size_t t = 2; t <= 14; ++t)
			none = land(none, lneg(bf(name("i", t).c_str())));
		CHECK(same_function(r.comps[0].F, none));
		CHECK(r.conjuncts.size() == k.conjuncts.size());
	}
	{
		// `o_2`, which the negative holds, stays, and the conditions
		// are those of the whole union.
		prepared_clause k(P, chain(6, true, P));
		auto c = ap::ctx<node_t>::for_component(P, false);
		const auto r = ap::squeeze<node_t>(k.conjuncts, P, c);
		const auto whole = ap::squeeze<node_t>(k.conjuncts, P);
		REQUIRE(r.comps.size() == 1);
		REQUIRE(r.comps[0].vars.size() == 1);
		CHECK(same(r.comps[0].vars[0], vr("o2")));
		REQUIRE(whole.comps[0].vars.size() == 7);
		CHECK(same(ap::positive_condition<node_t>(r.comps, c),
			ap::positive_condition<node_t>(whole.comps, c)));
		REQUIRE(r.negatives.size() == 1);
		const tref g = ap::term_of<node_t>(r.negatives[0],
			ap::regime::backed);
		CHECK(same(ap::negative_condition<node_t>(g, r.comps, P, c),
			ap::negative_condition<node_t>(g, whole.comps, P, c)));
	}
	{
		// A kept chain needs its body whole.
		prepared_clause k(P, chain(6, false, P));
		auto c = ap::ctx<node_t>::for_component(P, true);
		CHECK(ap::squeeze<node_t>(k.conjuncts, P, c).comps[0].vars.size()
			== 7);
	}
	{
		// Seven terms, one below the bound: united whole.
		prepared_clause k(P, chain(5, false, P));
		auto c = ap::ctx<node_t>::for_component(P, false);
		CHECK(ap::squeeze<node_t>(k.conjuncts, P, c).comps[0].vars.size()
			== 6);
	}
}

TEST_CASE("independent equations stay apart until a condition needs their union") {
	// x = a and y = b have a solution for every a and b. A single
	// negative on x then says exactly the same thing about a.
	const tref rows = conj(eq(bf("x"), bf("a")), eq(bf("y"), bf("b")));
	for (tref body : { rows, conj(rows, neg(eq0(bf("x")))) }) {
		prepared_clause k({ vr("x"), vr("y") }, body);
		auto s = ap::squeeze<node_t>(k.conjuncts, k.P, k.c);
		REQUIRE(s.comps.size() == 2);
		CHECK(s.f.empty());
		CHECK(tau::get(ap::positive_condition<node_t>(s.comps, k.c)).equals_T());
		if (body == rows) continue;
		REQUIRE(s.negatives.size() == 1);
		const tref cond = ap::negative_condition<node_t>(
			ap::term_of<node_t>(s.negatives[0]), s.comps, k.P, k.c);
		REQUIRE(ap::is_negated_equation<node_t>(cond));
		CHECK(same_function(sides(ap::atom_of<node_t>(cond)).first, bf("a")));
	}
#ifdef TAU_PACK_HAS_BA_BV
	// A single disjunction still compares two literals modulo x = y.
	const auto [P, body] = typed_block(
		"ex x:bv[2], y:bv[2] (x = y && (!(x = 0) || !(y = 0))).");
	prepared_clause k(P, body);
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P, k.c);
	REQUIRE(s.f.size() == 1);
	REQUIRE(s.comps.size() == 1);
	CHECK(same_function(s.f[0], s.comps[0].F));
#endif
}

TEST_CASE("S4: a negative tree is rewritten at its literals, and kept") {
	tref x = vr("x");
	prepared_clause k({ x }, conj(eq0(lor(bf("x"), bf("a"))),
		disj(neg(eq(bf("x"), bf("b"))), neg(eq(bf("x"), bf("c"))))));
	REQUIRE(k.conjuncts.size() == 2);

	auto r = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!r.decided_false);
	// The tree is a negative conjunct like a literal, and its own ∨/∧
	// structure is left as it stands.
	REQUIRE(r.negatives.size() == 1);
	const tref tree = r.negatives[0];
	REQUIRE(ap::is_negative_tree<node_t>(tree));
	const trefs leaves = ap::members<node_t>(tree);
	REQUIRE(leaves.size() == 2);
	for (tref l : leaves) {
		REQUIRE(ap::is_negated_equation<node_t>(l));
		CHECK(tau::get(sides(ap::atom_of<node_t>(l)).second).equals_0());
	}
	// the literals' terms are the ring sums of the sides they had
	CHECK(same_function(ap::term_of<node_t>(leaves[0]),
		lxor(bf("x"), bf("c"))));
	CHECK(same_function(ap::term_of<node_t>(leaves[1]),
		lxor(bf("x"), bf("b"))));
	// the positive is the only component; the tree gives none
	REQUIRE(r.comps.size() == 1);
}

TEST_CASE("S5: a positive whose zero form loses its last block variable") {
	tref x = vr("x");
	const ap::block P{ x };
	// `x + b = x + c`: both sides are prepared over `{x}`, so they are
	// spelled differently and the atom does not fold when it is built, and
	// the side-wise atom simplifier — which never puts two sides together —
	// leaves it as it stands. The RING SUM of the zero form cancels `x` and
	// leaves `b + c = 0`, an atom over no block variable at all.
	const tref left = sides(ap::prepare_terms<node_t>(
		eq0(lxor(bf("x"), bf("b"))))).first;
	const tref right = sides(ap::prepare_terms<node_t>(
		eq0(lxor(bf("x"), bf("c"))))).first;
	const tref stripped = eq(left, right);
	REQUIRE(is_child<node_t>(stripped, tau::bf_eq));
	prepared_clause k({ x }, conj(stripped, eq0(lor(bf("x"), bf("a")))));
	REQUIRE(k.conjuncts.size() == 2);

	auto r = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!r.decided_false);
	// It is a part of its own over NO variable, beside the component of
	// the ordinary positive.
	REQUIRE(r.comps.size() == 2);
	const size_t free_k = r.comps[0].vars.empty() ? 0 : 1;
	REQUIRE(r.comps[free_k].vars.empty());
	CHECK(same_function(r.comps[free_k].F, lxor(bf("b"), bf("c"))));
	REQUIRE(r.comps[1 - free_k].vars.size() == 1);
	CHECK(same(r.comps[1 - free_k].vars[0], x));

	// `DISCHARGE` over the empty block quantifies nothing, so the atom goes
	// out as the zero form left it, beside `∀_x (x ∪ a) = 0`, which is
	// `a = 0`.
	const tref pos = ap::positive_condition<node_t>(r.comps, k.c);
	REQUIRE(is_child<node_t>(pos, tau::wff_and));
	REQUIRE(ap::members<node_t>(pos).size() == 2);
	CHECK(has_member(pos, ap::simplify_atom<node_t>(
		eq0(r.comps[free_k].F), ap::regime::backed)));
	CHECK(has_member(pos, ap::prepare_terms<node_t>(eq0(bf("a")))));
	// `b` is above `c` in the global order, and `b + c`, written `b ^ c`,
	// is its ring-sum spelling (§3 `FINISH_TERMS`)
	CHECK(matches_wff_mod_and_or(finished(pos), "b ^ c = 0 && a = 0"));
}

TEST_CASE("S6: a tree that collapses while it is rewritten keeps its members") {
	tref b = vr("b");
	// `(s(a)′ ∪ s(p)·s(q))·s(a)·s(p)′` is 0, which only the sweep of the zero
	// form sees in its one leaf, so its literal folds to `F` there and the
	// tree collapses to the conjunction `¬(a = 0) ∧ ¬(b = 0)`, whose members
	// are negatives.
	prepared_clause k({ b }, conj(neg(eq0(bf("b"))),
		disj(conj(neg(eq0(bf("a"))), neg(eq0(bf("b")))),
			neg(eq0(bf("(s(a)'|(s(p)&s(q)))&s(a)&s(p)'"))))));
	REQUIRE(k.conjuncts.size() == 2);
	REQUIRE(std::any_of(k.conjuncts.begin(), k.conjuncts.end(),
		ap::is_negative_tree<node_t>));

	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!s.decided_false);
	CHECK(s.comps.empty());
	CHECK(s.negatives.size() == s.conjuncts.size());
	trefs conds{ ap::positive_condition<node_t>(s.comps, k.c) };
	for (tref n : s.negatives)
		conds.push_back(ap::is_negative_tree<node_t>(n)
			? ap::tree_condition<node_t>(n, s.comps, k.P, k.c)
			: ap::negative_condition<node_t>(
				ap::term_of<node_t>(n), s.comps, k.P,
				k.c));
	// `pos` is `T`, `∃_b b ≠ 0` is `T`, and `¬(a = 0)` is free of `b`
	CHECK(matches_wff_mod_and_or(
		finished(ap::simplified_and_join<node_t>(conds)), "!(a = 0)"));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S8: a tree literal is put in zero form but not converted") {
	// `¬(x·4 = 4)` as NEG writes it, never through SIMPLIFY_ATOM: its zero
	// form `¬(x′·4 = 0)` joins to the atom `4`, which would convert it to
	// an equation and leave the ∨-node no negative tree.
	const auto [P, body] = typed_block("ex x ("
		"!(x:bv[8] & { 4 }:bv[8] = { 4 }:bv[8]) "
		"|| !(x:bv[8] & y:bv[8] = { 0 }:bv[8])).");
	const tref tree = ap::prepare_terms<node_t>(body);
	REQUIRE(ap::is_negative_tree<node_t>(tree));
	auto r = ap::squeeze<node_t>(trefs{ tree }, P);
	REQUIRE(!r.decided_false);
	REQUIRE(r.negatives.size() == 1);
	CHECK(ap::is_negative_tree<node_t>(r.negatives[0]));
	for (tref l : ap::members<node_t>(r.negatives[0])) {
		REQUIRE(ap::is_negated_equation<node_t>(l));
		CHECK(tau::get(sides(ap::atom_of<node_t>(l)).second).equals_0());
	}
	CHECK(r.comps.empty());
}

TEST_CASE("S7: positives of two value types never unite") {
	// `x` over bv[2] in two positives, `y` over bv[4] in one: one union per
	// type in `f`, and each component holds its own type alone.
	const auto [P, body] = typed_block("ex x ex y "
		"(x:bv[2] | a:bv[2] = { 0 }:bv[2] "
		"&& y:bv[4] | c:bv[4] = { 0 }:bv[4] "
		"&& x:bv[2] | b:bv[2] = { 0 }:bv[2]).");
	prepared_clause k(P, body);
	REQUIRE(k.conjuncts.size() == 3);

	auto r = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(!r.decided_false);
	REQUIRE(r.f.size() == 2);
	const size_t two = find_ba_type<node_t>(r.f[0]) == bv_type_id<node_t>(2)
		? 0 : 1;
	CHECK(find_ba_type<node_t>(r.f[two]) == bv_type_id<node_t>(2));
	CHECK(find_ba_type<node_t>(r.f[1 - two]) == bv_type_id<node_t>(4));
	// bv[2]'s union holds `x`, `a` and `b`; bv[4]'s `y` and `c`.
	CHECK(get_free_vars<node_t>(r.f[two]).size() == 3);
	CHECK(get_free_vars<node_t>(r.f[1 - two]).size() == 2);
	REQUIRE(r.comps.size() == 2);
	for (const ap::component<node_t>& comp : r.comps) {
		REQUIRE(comp.vars.size() == 1);
		CHECK(find_ba_type<node_t>(comp.F)
			== find_ba_type<node_t>(comp.vars[0]));
	}
}
#endif // TAU_PACK_HAS_BA_BV

// --- POSITIVE_CONDITION -------------------------------------------------------------

TEST_CASE("PC1: one atom per component, each over its own variables") {
	tref x = vr("x"), y = vr("y");
	prepared_clause k({ x, y }, conj(eq0(lor(bf("x"), bf("a"))),
		eq0(lor(bf("y"), bf("b")))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 2);

	// `∀_X f = ⋃_k ∀_{X_k} F_k`, so `∀_X f = 0` is one discharged atom per
	// component: `∀_x (x ∪ a) = a` and `∀_y (y ∪ b) = b`.
	const tref pos = ap::positive_condition<node_t>(s.comps, k.c);
	REQUIRE(is_child<node_t>(pos, tau::wff_and));
	CHECK(ap::members<node_t>(pos).size() == 2);
	CHECK(has_member(pos, ap::prepare_terms<node_t>(eq0(bf("a")))));
	CHECK(has_member(pos, ap::prepare_terms<node_t>(eq0(bf("b")))));
	CHECK(matches_wff_mod_and_or(finished(pos), "a = 0 && b = 0"));

	// No component at all: `f = 0` holds vacuously.
	CHECK(tau::get(ap::positive_condition<node_t>({}, k.c)).equals_T());
}

TEST_CASE("PC2: a component with no common zero decides F") {
	tref x = vr("x");
	// `x = 0 ∧ x′ = 0` is one component whose term is `x ∪ x′ = 1`, and
	// `∀_x 1 = 0` is `F`: no value of `x` satisfies both.
	prepared_clause k({ x }, conj(eq0(bf("x")), eq0(lneg(bf("x")))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	CHECK(tau::get(s.comps[0].F).equals_1());
	CHECK(tau::get(ap::positive_condition<node_t>(s.comps, k.c)).equals_F());
}

// --- NEGATIVE_CONDITION -------------------------------------------------------------

TEST_CASE("NC1: O1 — a negative whose term is 1 says nothing beyond pos") {
	tref x = vr("x");
	prepared_clause k({ x }, eq0(lor(bf("x"), bf("a"))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	// The term of `¬(x = x′)`: the ring sum of the two sides is `1`.
	const tref g = lxor(bf("x"), lneg(bf("x")));
	REQUIRE(tau::get(g).equals_1());
	CHECK(tau::get(ap::negative_condition<node_t>(g, s.comps, k.P, k.c))
		.equals_T());
	// O1 is the node test "one": `Q′` with `Q = (r′ ∪ s·t)·r·s′` is one
	// leaf the leaf product cannot decide, and the open test sweeps it to 1
	const tref q = ap::quantify_over<node_t>(tb::all, sides(
		ap::prepare_terms<node_t>(eq0(bf("x & (r(a)' | (s(a) & t(a))) "
			"| x' & r(a) & s(a)'")))).first, k.P);
	REQUIRE(!th::is_bdd_backed(q));
	const tref qn = th::convert_to_tau_node_or_term(
		th(tb::bdd_not(tb::build_bdd(q))), find_ba_type<node_t>(q));
	REQUIRE(!tau::get(qn).equals_1());
	CHECK(tau::get(ap::negative_condition<node_t>(qn, s.comps, k.P, k.c))
		.equals_T());
	// A test that does not decide hands its rebuild to O2 and O3: in
	// `x·ℓ₁ ∪ x′·ℓ₂`, `ℓ₁ = r(y)·(r(y)′ ∪ r(z))` sweeps to `ℓ₂ = r(y)·r(z)`,
	// so the rebuilt `g` has lost `x`, no component touches it, and it is
	// discharged on its own over no variable
	const tref h = sides(ap::prepare_terms<node_t>(eq0(bf(
		"x & (r(y) & (r(y)' | r(z))) | x' & (r(y) & r(z))")))).first;
	REQUIRE(th::is_bdd_backed(h));
	REQUIRE(ap::fv_meets<node_t>(h, k.P));
	const tref cond = ap::negative_condition<node_t>(h, s.comps, k.P, k.c);
	REQUIRE(ap::is_negated_equation<node_t>(cond));
	const tref side = sides(ap::atom_of<node_t>(cond)).first;
	CHECK(!th::is_bdd_backed(side));
	CHECK(same_function(side, bf("r(y) & r(z)")));
}

TEST_CASE("NC2: O2 — no component touches the negative") {
	tref x = vr("x"), y = vr("y");
	// `x ∪ a = 0 ∧ ¬(y = 0)`: the only component holds `x`, so nothing
	// absorbs against `y`, and `∃_y y ≠ 0` is `T`.
	prepared_clause k({ x, y }, conj(eq0(lor(bf("x"), bf("a"))),
		neg(eq0(bf("y")))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);
	const tref g = ap::term_of<node_t>(s.negatives[0]);
	CHECK(tau::get(ap::negative_condition<node_t>(g, s.comps, k.P, k.c))
		.equals_T());

	// An `X`-FREE `g` lands in the same case with an empty `X_g` and emits
	// `¬(g = 0)` itself, `g` backed — under a formula negation, never a
	// fused `≠` (invariant 4).
	const tref free = ap::negative_condition<node_t>(
		sides(ap::prepare_terms<node_t>(eq0(bf("a")))).first, s.comps,
		k.P, k.c);
	REQUIRE(ap::is_negated_equation<node_t>(free));
	CHECK(!holds(free, tau::bf_neq));
	const auto [l, r] = sides(ap::atom_of<node_t>(free));
	CHECK(same_function(l, bf("a")));
	CHECK(tau::get(r).equals_0());
	CHECK(!ap::fv_meets<node_t>(free, k.P));
}

TEST_CASE("NC3: the absorption against the components the negative touches") {
	tref x = vr("x");
	// `x = a ∧ ¬(x·b = 0)`: the condition is `∃_x (x + a)′·x·b ≠ 0`,
	// i.e. `a·b ≠ 0`, and with `pos` it is the whole answer.
	prepared_clause k({ x }, conj(eq(bf("x"), bf("a")),
		neg(eq0(land(bf("x"), bf("b"))))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);

	const tref pos = ap::positive_condition<node_t>(s.comps, k.c);
	const tref cond = ap::negative_condition<node_t>(
		ap::term_of<node_t>(s.negatives[0]), s.comps, k.P,
		k.c);
	REQUIRE(ap::is_negated_equation<node_t>(cond));
	CHECK(!ap::fv_meets<node_t>(cond, k.P));
	CHECK(same_function(sides(ap::atom_of<node_t>(cond)).first,
		land(bf("a"), bf("b"))));
	// `pos` is `∀_x (x + a) = a′·a = 0`, i.e. `T`
	CHECK(matches_wff_mod_and_or(
		finished(ap::simplified_and_join<node_t>(trefs{ pos, cond })),
		"!(a b = 0)"));
}

// --- TREE_CONDITION -----------------------------------------------------------------

TEST_CASE("TC1: a flat tree beside a positive") {
	tref x = vr("x");
	// `x·a = 0 ∧ (¬(x·c = 0) ∨ ¬(x·d = 0))`: each literal's condition is
	// taken against the one component, and the tree's `∨` is re-assembled
	// by the ∨-join.
	prepared_clause k({ x }, conj(eq0(land(bf("x"), bf("a"))),
		disj(neg(eq0(land(bf("x"), bf("c")))),
			neg(eq0(land(bf("x"), bf("d")))))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);

	const tref pos = ap::positive_condition<node_t>(s.comps, k.c);
	const tref r = ap::tree_condition<node_t>(s.negatives[0], s.comps,
		k.P, k.c);
	// conditions are negated equations, so what comes back is a negative
	// tree again — plain, over the free variables alone
	CHECK(ap::is_negative_tree<node_t>(r));
	CHECK(!ap::fv_meets<node_t>(r, k.P));
	CHECK(ap::members<node_t>(r).size() == 2);
	// each literal absorbs `(x·a)′` to `a′`, and `pos` is `T`
	CHECK(matches_wff_mod_and_or(finished(r),
		"!(a' c = 0) || !(a' d = 0)"));
	CHECK(matches_wff_mod_and_or(
		finished(ap::simplified_and_join<node_t>(trefs{ pos, r })),
		"!(a' c = 0) || !(a' d = 0)"));
}

TEST_CASE("TC2: a nested tree keeps its own ∧") {
	tref x = vr("x");
	// `x·a = 0 ∧ (¬(x·c = 0) ∨ (¬(x·d = 0) ∧ ¬(x·e = 0)))`: the ∧ node
	// inside is re-assembled by the ∧-join, the ∨ node around it by the
	// ∨-join, and the tree is never flattened.
	prepared_clause k({ x }, conj(eq0(land(bf("x"), bf("a"))),
		disj(neg(eq0(land(bf("x"), bf("c")))),
			conj(neg(eq0(land(bf("x"), bf("d")))),
				neg(eq0(land(bf("x"), bf("e"))))))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);
	REQUIRE(!ap::is_flat_tree<node_t>(s.negatives[0]));

	const tref pos = ap::positive_condition<node_t>(s.comps, k.c);
	const tref r = ap::tree_condition<node_t>(s.negatives[0], s.comps,
		k.P, k.c);
	CHECK(ap::is_negative_tree<node_t>(r));
	CHECK(!ap::is_flat_tree<node_t>(r));
	// TC1's absorption per literal, under the tree's own ∨ and ∧
	CHECK(matches_wff_mod_and_or(
		finished(ap::simplified_and_join<node_t>(trefs{ pos, r })),
		"!(a' c = 0) || (!(a' d = 0) && !(a' e = 0))"));
}

TEST_CASE("TC3: a repeated literal is paid for once") {
	tref x = vr("x");
	// The same literal in two branches is the same node, so the walk's
	// memo answers the second occurrence with the first one's condition.
	prepared_clause k({ x }, conj(eq0(land(bf("x"), bf("a"))),
		disj(conj(neg(eq0(land(bf("x"), bf("c")))),
				neg(eq0(land(bf("x"), bf("d"))))),
			conj(neg(eq0(land(bf("x"), bf("c")))),
				neg(eq0(land(bf("x"), bf("e"))))))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);

	const tref r = ap::tree_condition<node_t>(s.negatives[0], s.comps,
		k.P, k.c);
	const trefs branches = ap::members<node_t>(r);
	REQUIRE(branches.size() == 2);
	// the shared literal's condition, computed here the way the walk
	// computes it, is a member of both branches — one node, twice
	const tref shared = ap::negative_condition<node_t>(
		sides(ap::prepare_terms<node_t>(eq0(land(bf("x"), bf("c"))))).first,
		s.comps, k.P, k.c);
	CHECK(has_member(branches[0], shared));
	CHECK(has_member(branches[1], shared));
}

TEST_CASE("TC4: a subtree that folds to T folds the tree") {
	tref x = vr("x"), y = vr("y");
	// `¬(y = 0)` touches no component, and `∃_y y ≠ 0` is `T`, so the
	// ∨-join decides before the other literal is looked at.
	prepared_clause k({ x, y }, conj(eq0(land(bf("x"), bf("a"))),
		disj(neg(eq0(bf("y"))), neg(eq0(land(bf("x"), bf("c")))))));
	auto s = ap::squeeze<node_t>(k.conjuncts, k.P);
	REQUIRE(s.comps.size() == 1);
	REQUIRE(s.negatives.size() == 1);
	CHECK(tau::get(ap::tree_condition<node_t>(s.negatives[0], s.comps,
		k.P, k.c)).equals_T());
}

} // TEST_SUITE
