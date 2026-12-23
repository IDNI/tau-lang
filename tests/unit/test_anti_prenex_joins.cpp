// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/normalisers/joins.h.
// Spec: anti_prenex.md §3 "The result joins", invariant 7, §1 CONTENT ORDER
// and the `absorb_occ_max` knob.
//
// Two conventions the cases lean on. A member of a chain that is not the last
// child of its operator node carries a right sibling, so a comparison against
// a separately built node is by CONTENT — except where the claim IS that the
// join returns the one hash-consed node, as in every AC-canonicity case, and
// those compare trefs. And the construction hooks are ON: they fold T/F,
// `X ∧ X` and `X ∧ ¬X` one construction after the insert rules do, so a case
// that means to observe a rule observes it on the BUILDER.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/foundations/terms.h"
#include "anti_prenex/normalisers/evaluate.h"
#include "anti_prenex/normalisers/joins.h"
#include "anti_prenex/normalisers/nnf.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

/// The atom `<name> = 0`.
tref atom(const char* name) {
	return tau::build_bf_eq_0(tau::build_bf_variable(name, 0));
}

/// A `tau`-typed variable: only an equation over an atomless type is
/// compared by its `TERM_OF` as well.
tref tbf(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
}

tref neg(tref n)          { return tau::build_wff_neg(n); }
tref conj(tref l, tref r) { return tau::build_wff_and(l, r); }
tref disj(tref l, tref r) { return tau::build_wff_or(l, r); }

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }
bool is_T(tref n) { return tau::get(n).equals_T(); }
bool is_F(tref n) { return tau::get(n).equals_F(); }

size_t member_count(tref n) { return ap::members<node_t>(n).size(); }

/// `absorb_occ_max` for the scope of one case, restored on the way out — a
/// failing CHECK must not leak a low limit into the next case.
struct occ_limit_guard {
	const size_t saved = ap::absorb_occ_max;
	explicit occ_limit_guard(size_t limit) { ap::absorb_occ_max = limit; }
	~occ_limit_guard() { ap::absorb_occ_max = saved; }
};

} // namespace

TEST_SUITE("anti_prenex/normalisers/joins") {

// --- the insert rules ----------------------------------------------------------

TEST_CASE("J1: rules 1 and 2 — the neutral constant is skipped, the deciding "
	"one decides") {
	tref a = atom("a"), b = atom("b");
	// ∧: T is neutral, F decides.
	CHECK(ap::simplified_and_join<node_t>(trefs{ a, tau::_T() }) == a);
	CHECK(ap::simplified_and_join<node_t>(trefs{ tau::_T(), a }) == a);
	CHECK(is_T(ap::simplified_and_join<node_t>(
		trefs{ tau::_T(), tau::_T() })));
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ a, tau::_F(), b })));
	// ∨: the dual.
	CHECK(ap::simplified_or_join<node_t>(trefs{ a, tau::_F() }) == a);
	CHECK(ap::simplified_or_join<node_t>(trefs{ tau::_F(), a }) == a);
	CHECK(is_F(ap::simplified_or_join<node_t>(
		trefs{ tau::_F(), tau::_F() })));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ a, tau::_T(), b })));
}

TEST_CASE("J2: rule 3 — a same-connective operand is flattened one level") {
	tref a = atom("a"), b = atom("b"), c = atom("c"), d = atom("d");
	// Left-deep, right-deep and mixed spines all contribute four members,
	// and the join is the one canonical chain over them.
	tref want = ap::canonical_and<node_t>(trefs{ a, b, c, d });
	CHECK(ap::simplified_and_join<node_t>(
		trefs{ conj(conj(a, b), c), d }) == want);
	CHECK(ap::simplified_and_join<node_t>(
		trefs{ a, conj(b, conj(c, d)) }) == want);
	CHECK(ap::simplified_and_join<node_t>(
		trefs{ conj(a, b), conj(c, d) }) == want);
	CHECK(member_count(want) == 4);
	// The flattening stops at the other connective: `b ∨ c` stays one
	// member of the conjunction.
	tref mixed = ap::simplified_and_join<node_t>(trefs{ conj(a, disj(b, c)) });
	CHECK(member_count(mixed) == 2);
	// ∨: the dual.
	tref want_or = ap::canonical_or<node_t>(trefs{ a, b, c, d });
	CHECK(ap::simplified_or_join<node_t>(
		trefs{ disj(disj(a, b), c), d }) == want_or);
	CHECK(ap::simplified_or_join<node_t>(
		trefs{ a, disj(b, disj(c, d)) }) == want_or);
	CHECK(member_count(want_or) == 4);
}

TEST_CASE("J3: rule 4 — an operand that is already a member is skipped") {
	tref a = atom("a"), b = atom("b");
	CHECK(ap::simplified_and_join<node_t>(trefs{ a, a }) == a);
	CHECK(ap::simplified_or_join<node_t>(trefs{ a, a }) == a);
	// A duplicate that arrives through the flattening is skipped too, and
	// the member carrying a right sibling matches the same formula
	// standing alone (the set compares by content).
	tref ab = ap::canonical_and<node_t>(trefs{ a, b });
	CHECK(ap::simplified_and_join<node_t>(trefs{ conj(a, b), b }) == ab);
	CHECK(member_count(ap::simplified_and_join<node_t>(
		trefs{ conj(a, b), b, a })) == 2);
	tref ab_or = ap::canonical_or<node_t>(trefs{ a, b });
	CHECK(ap::simplified_or_join<node_t>(trefs{ disj(a, b), b }) == ab_or);
}

TEST_CASE("J4: rule 5 — a literal against a complementary member decides") {
	tref a = atom("a"), b = atom("b");
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ a, neg(a) })));
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ neg(a), a })));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ a, neg(a) })));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ neg(a), a })));
	// The pair need not be adjacent, and it decides through the flattening
	// as well.
	CHECK(is_F(ap::simplified_and_join<node_t>(
		trefs{ a, b, conj(b, neg(a)) })));
	// ONLY a literal decides by this rule: `¬(a ∨ b)` is no literal, so
	// the builder does not decide on it — the hooks fold the pair one
	// construction later, when the chain is assembled.
	ap::join_builder<node_t, true> builder;
	CHECK(!builder.insert(disj(a, b)));
	CHECK(!builder.insert(neg(disj(a, b))));
	CHECK(!builder.decided());
	CHECK(is_F(builder.result()));
}

TEST_CASE("J5: invariant 7 — a deciding operand stops the later ones") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	// The counting loop is what a real caller is: it BUILDS the next
	// operand only when the builder has not decided. Feeding `¬a` after
	// `a` decides, so `c` is never built and never fed.
	const trefs operands{ a, neg(a), c };
	ap::join_builder<node_t, true> builder;
	size_t fed = 0;
	for (tref r : operands) {
		++fed;
		if (builder.insert(r)) break;
	}
	CHECK(fed == 2);
	CHECK(builder.decided());
	CHECK(is_F(builder.result()));
	// A later insert is a no-op, and the result does not move.
	CHECK(builder.insert(b));
	CHECK(is_F(builder.result()));
	// ∨: the dual, decided by T this time.
	ap::join_builder<node_t, false> dual;
	CHECK(!dual.insert(a));
	CHECK(dual.insert(tau::_T()));
	CHECK(dual.decided());
	CHECK(dual.insert(b));
	CHECK(is_T(dual.result()));
}

// --- the degenerate joins -------------------------------------------------------

TEST_CASE("J6: the empty join is the neutral constant, one member is itself") {
	tref a = atom("a"), b = atom("b");
	CHECK(is_T(ap::simplified_and_join<node_t>(trefs{})));
	CHECK(is_F(ap::simplified_or_join<node_t>(trefs{})));
	CHECK(ap::simplified_and_join<node_t>(trefs{ a }) == a);
	CHECK(ap::simplified_or_join<node_t>(trefs{ a }) == a);
	// A single member that arrives carrying a right sibling comes back
	// trimmed, i.e. as the node it is by content.
	trefs ms = ap::members<node_t>(conj(a, b));
	REQUIRE(ms.size() == 2);
	CHECK(ap::simplified_and_join<node_t>(trefs{ ms[0] }) == a);
	// The builder may be asked for its result twice.
	ap::join_builder<node_t, true> builder;
	CHECK(!builder.insert(a));
	CHECK(builder.result() == a);
	CHECK(builder.result() == a);
}

// --- AC-canonicity --------------------------------------------------------------

TEST_CASE("J7: the assembled node is a function of the member SET") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	// Commutativity: two insertion orders, one node.
	tref abc = ap::simplified_and_join<node_t>(trefs{ a, b, c });
	CHECK(abc == ap::simplified_and_join<node_t>(trefs{ c, a, b }));
	CHECK(abc == ap::simplified_and_join<node_t>(trefs{ b, c, a }));
	CHECK(abc == ap::canonical_and<node_t>(trefs{ a, b, c }));
	// Associativity: through the flattening, any spelling of the operands
	// reaches that same node.
	CHECK(abc == ap::simplified_and_join<node_t>(trefs{ conj(b, a), c }));
	CHECK(abc == ap::simplified_and_join<node_t>(trefs{ c, conj(a, b) }));
	CHECK(abc == ap::simplified_and_join<node_t>(
		trefs{ conj(c, b), conj(b, a) }));
	// The dual, and the two are different nodes.
	tref abc_or = ap::simplified_or_join<node_t>(trefs{ a, b, c });
	CHECK(abc_or == ap::simplified_or_join<node_t>(trefs{ disj(c, b), a }));
	CHECK(abc_or != abc);
}

// --- the absorption pass ---------------------------------------------------------

TEST_CASE("J8: absorption, d ∨ (d ∧ e) = d, for a literal absorber") {
	tref d = atom("d"), e = atom("e"), f = atom("f");
	CHECK(ap::simplified_or_join<node_t>(trefs{ d, conj(d, e) }) == d);
	// Independent of the insertion order.
	CHECK(ap::simplified_or_join<node_t>(trefs{ conj(d, e), d }) == d);
	// The absorbed member may have any number of further parts.
	CHECK(ap::simplified_or_join<node_t>(
		trefs{ d, conj(conj(d, e), f) }) == d);
	// Only a member whose parts are a SUPERSET is absorbed: a disjoint
	// conjunction stays, and two members with the same part count never
	// absorb each other.
	CHECK(member_count(ap::simplified_or_join<node_t>(
		trefs{ d, conj(e, f) })) == 2);
	CHECK(member_count(ap::simplified_or_join<node_t>(
		trefs{ conj(d, e), conj(d, f) })) == 2);
}

TEST_CASE("J9: absorption for a conjunction absorber, and the dual") {
	tref a = atom("a"), b = atom("b"), e = atom("e");
	// `d` is itself a conjunction: its PARTS are its members, and it
	// absorbs every member holding all of them.
	tref d = ap::canonical_and<node_t>(trefs{ a, b });
	tref bigger = ap::canonical_and<node_t>(trefs{ a, b, e });
	CHECK(ap::simplified_or_join<node_t>(trefs{ d, bigger }) == d);
	CHECK(ap::simplified_or_join<node_t>(trefs{ bigger, d }) == d);
	// The dual join: `d ∧ (d ∨ e) = d`, with `d` a literal and with `d` a
	// disjunction.
	tref lit = atom("d");
	CHECK(ap::simplified_and_join<node_t>(trefs{ lit, disj(lit, e) }) == lit);
	tref d_or = ap::canonical_or<node_t>(trefs{ a, b });
	tref bigger_or = ap::canonical_or<node_t>(trefs{ a, b, e });
	CHECK(ap::simplified_and_join<node_t>(trefs{ d_or, bigger_or }) == d_or);
	CHECK(ap::simplified_and_join<node_t>(trefs{ bigger_or, d_or }) == d_or);
}

TEST_CASE("J10: past absorption's occurrence limit, ENTAILMENT absorbs") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	const trefs operands{ a, conj(a, b), conj(a, c) };
	// With the default limit, `a` absorbs both conjunctions.
	CHECK(ap::simplified_or_join<node_t>(operands) == a);
	{
		// `a` occurs in all three members, so with a limit of 1 it is no
		// candidate key and step 1 absorbs nothing. Step 2's ENTAILMENT
		// examines one candidate per test: `a`, filed under the handle
		// `a`, is T under each conjunction's literals, and both leave.
		occ_limit_guard limit(1);
		CHECK(same(ap::simplified_or_join<node_t>(operands), a));
	}
	// The knob is restored, and with it the absorption.
	CHECK(ap::absorb_occ_max == 32);
	CHECK(ap::simplified_or_join<node_t>(operands) == a);
}

// --- idempotence ------------------------------------------------------------------

TEST_CASE("J11: joining a canonical chain's members gives the chain back") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	tref chain = ap::canonical_and<node_t>(trefs{ a, b, c });
	CHECK(ap::simplified_and_join<node_t>(ap::members<node_t>(chain))
		== chain);
	tref chain_or = ap::canonical_or<node_t>(trefs{ a, b, c });
	CHECK(ap::simplified_or_join<node_t>(ap::members<node_t>(chain_or))
		== chain_or);
	// A chain with a disjunctive member: nothing absorbs, nothing
	// flattens, and the chain comes back as it stands.
	tref mixed = ap::canonical_and<node_t>(trefs{ a, disj(b, c) });
	REQUIRE(member_count(mixed) == 2);
	CHECK(ap::simplified_and_join<node_t>(ap::members<node_t>(mixed))
		== mixed);
	// And once more over the join's own output, which is the property
	// every later memo key depends on.
	tref once = ap::simplified_and_join<node_t>(trefs{ conj(b, a), c, a });
	CHECK(ap::simplified_and_join<node_t>(ap::members<node_t>(once)) == once);
	CHECK(same(once, chain));
}

TEST_CASE("J12: a compound guard and its cached neg decide, neg spread over "
	"members; the join never demands that neg") {
	tref x = atom("gx"), y = atom("gy"), u = atom("gu"), w = atom("gw");
	// Canonical members, as every join operand is (invariant 6).
	tref xy = ap::simplified_and_join<node_t>(trefs{ x, y });
	tref uw = ap::simplified_and_join<node_t>(trefs{ u, w });
	tref g = ap::simplified_or_join<node_t>(trefs{ xy, uw });
	// `(¬x ∨ ¬y) ∧ (¬u ∨ ¬w)`, whose own slot is empty. The shrink proves
	// `xy ∨ uw ∨ ng` true from the members alone, and leaves that slot empty.
	tref ng = ap::canonically_factored_neg<node_t>(g);
	REQUIRE(ap::neg_of<node_t>(ng) == nullptr);
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ xy, uw, ng })));
	CHECK(ap::neg_of<node_t>(ng) == nullptr);
	// Once `neg(ng)` is demanded, `xy ∨ uw ∨ ng` is `g ∨ neg(g)`, `g` the
	// group of two members, in either insertion order.
	CHECK(same(ap::canonically_factored_neg<node_t>(ng), g));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ xy, uw, ng })));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ ng, uw, xy })));
	// The dual, from `g`'s slot: `ng` with `g` as a member is `F`.
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ ng, g })));
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ g, ng })));
}

// --- the spellings of one backed equation ---------------------------------------

/// `a·b = 0` and `a′ ∪ b′ = 1`: one equation whose prepared sides stand as
/// written, so two nodes with one `TERM_OF`.
std::pair<tref, tref> two_spellings() {
	tref a = tbf("ja"), b = tbf("jb");
	tref ab = ap::prepare_terms<node_t>(build_bf_eq_0<node_t>(
		build_bf_and<node_t>(a, b)));
	tref nab = ap::prepare_terms<node_t>(build_bf_eq<node_t>(
		build_bf_or<node_t>(build_bf_neg<node_t>(a), build_bf_neg<node_t>(b)),
		tau::_1(tau_type_id<node_t>())));
	REQUIRE(ab != nab);
	return { ab, nab };
}

TEST_CASE("J13: rules 4 and 5 compare a backed atomless equation by its "
	"TERM_OF") {
	const auto [ab, nab] = two_spellings();
	// Rule 5: a literal against its complement spelled the other way.
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ neg(ab), nab })));
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ nab, neg(ab) })));
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ ab, neg(nab) })));
	// Rule 4: the other spelling is a duplicate.
	CHECK(ap::is_literal<node_t>(
		ap::simplified_and_join<node_t>(trefs{ ab, nab })));
	CHECK(ap::is_literal<node_t>(
		ap::simplified_or_join<node_t>(trefs{ neg(nab), neg(ab) })));
}

TEST_CASE("J14: of two spellings of one backed equation the content-first one "
	"stays, whichever is inserted first") {
	const auto [ab, nab] = two_spellings();
	const tref first = tau::subtree_less(ab, nab) ? ab : nab;
	const tref nfirst = tau::subtree_less(neg(ab), neg(nab))
		? neg(ab) : neg(nab);
	for (const trefs& in : { trefs{ ab, nab }, trefs{ nab, ab } }) {
		CHECK(ap::simplified_and_join<node_t>(in) == first);
		CHECK(ap::simplified_or_join<node_t>(in) == first);
	}
	for (const trefs& in : { trefs{ neg(ab), neg(nab) },
		trefs{ neg(nab), neg(ab) } })
			CHECK(ap::simplified_or_join<node_t>(in) == nfirst);
	// Among other members the join is the same node in either order.
	tref c = atom("jc");
	const tref one = ap::simplified_and_join<node_t>(trefs{ ab, c, nab });
	CHECK(one == ap::simplified_and_join<node_t>(trefs{ nab, c, ab }));
	CHECK(ap::is_member<node_t>(one, first));
}


#ifdef TAU_PACK_HAS_BA_BV
// --- the equations of a single-atom type ------------------------------------------

/// A bv[@p width] variable.
tref bv(const char* name, size_t width = 1) {
	return tau::build_bf_variable(name, bv_type_id<node_t>(width));
}

/// `l = 1` in the type of @p l.
tref eq1(tref l) {
	return build_bf_eq<node_t>(l, tau::_1(find_ba_type<node_t>(l)));
}

TEST_CASE("J15: over a single atom, complementary sums with agreeing signs "
	"decide") {
	tref x = bv("x"), y = bv("y");
	for (tref t : { x, build_bf_and<node_t>(x, y) }) {
		const tref e0 = build_bf_eq_0<node_t>(t), e1 = eq1(t);
		CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ e0, e1 })));
		CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ e1, e0 })));
		CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ e0, e1 })));
		CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ e1, e0 })));
		// Among other members, and in the backed regime.
		const tref c = atom("jc");
		CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ e0, c, e1 })));
		const tref b0 = ap::prepare_terms<node_t>(e0);
		const tref b1 = ap::prepare_terms<node_t>(e1);
		CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ b0, b1 })));
		CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ b1, b0 })));
	}
}

TEST_CASE("J16: the disequation conversion's spelling meets its source") {
	tref x = bv("x");
	const tref e0 = build_bf_eq_0<node_t>(x);
	for (ap::regime rg : { ap::regime::plain, ap::regime::backed }) {
		const tref a = rg == ap::regime::backed
			? ap::prepare_terms<node_t>(e0) : e0;
		// `¬(x = 0)` converts to `x = 1`, no syntactic complement of
		// `x = 0`.
		const tref n = ap::simplify_atom<node_t>(neg(a), rg);
		REQUIRE(!ap::is_negated_atom<node_t>(n));
		REQUIRE(n != a);
		CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ a, n })));
		CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ n, a })));
	}
}

TEST_CASE("J17: over a single atom, two spellings of one equation keep the "
	"content-first, whatever the regime") {
	tref x = bv("x"), y = bv("y");
	const tref a = build_bf_eq<node_t>(x, y);
	const tref b = build_bf_eq_0<node_t>(build_bf_xor<node_t>(x, y));
	REQUIRE(a != b);
	const tref first = tau::subtree_less(a, b) ? a : b;
	for (const trefs& in : { trefs{ a, b }, trefs{ b, a } }) {
		CHECK(ap::simplified_and_join<node_t>(in) == first);
		CHECK(ap::simplified_or_join<node_t>(in) == first);
	}
	// The signs differ: the member and its complement.
	CHECK(is_T(ap::simplified_or_join<node_t>(trefs{ a, neg(b) })));
	CHECK(is_F(ap::simplified_and_join<node_t>(trefs{ neg(a), b })));
}

TEST_CASE("J18: complementary sums decide nothing beyond a single atom") {
	// bv[2]: `x = 0` and `x = 3`, whose sums are `x` and `x′`, leave
	// `x = 1` and `x = 2` open.
	tref x = bv("x", 2);
	const tref e0 = build_bf_eq_0<node_t>(x), e1 = eq1(x);
	CHECK(member_count(ap::simplified_or_join<node_t>(
		trefs{ e0, e1 })) == 2);
	CHECK(member_count(ap::simplified_and_join<node_t>(
		trefs{ e0, e1 })) == 2);
	// An atomless type, backed.
	tref a = tbf("ja");
	const tref b0 = ap::prepare_terms<node_t>(build_bf_eq_0<node_t>(a));
	const tref b1 = ap::prepare_terms<node_t>(eq1(a));
	CHECK(member_count(ap::simplified_or_join<node_t>(
		trefs{ b0, b1 })) == 2);
	CHECK(member_count(ap::simplified_and_join<node_t>(
		trefs{ b1, b0 })) == 2);
}
#endif // TAU_PACK_HAS_BA_BV

}

// --- the shrink's evaluation: ENV(c) and EVALUATES -------------------------------

TEST_SUITE("anti_prenex/normalisers/evaluate") {

/// Whether @p d is `T` wherever @p c is false.
bool evaluates(tref c, tref d) {
	return ap::evaluates_true<node_t>(d, ap::env_of<node_t>(c));
}

/// A formula-level variable, for a binder.
tref fvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}

TEST_CASE("J19: the shape of a member shrunk by an earlier guard") {
	// `p`, `q`, `r`, `s` stand for `p = 1`, `q = 4`, `r = 3`, `q = 2`.
	tref p = atom("ep"), q = atom("eq"), r = atom("er"), s = atom("es");
	tref d = conj(neg(p), disj(q, conj(r, s)));
	CHECK(evaluates(disj(p, neg(q)), d));
	CHECK(evaluates(disj(disj(p, neg(r)), neg(s)), d));
	// One literal of `c` alone leaves `d` open.
	CHECK(!evaluates(p, d));
	CHECK(!evaluates(disj(p, neg(r)), d));
#ifdef TAU_PACK_HAS_BA_BV
	auto parse = [](const char* src) {
		tref fm = tau::get(src, parse_wff()).value_or(nullptr);
		REQUIRE(fm != nullptr);
		return fm;
	};
	tref bd = parse("!(p:bv[8] = { 1 }:bv[8]) && (q:bv[8] = { 4 }:bv[8] "
		"|| (r:bv[8] = { 3 }:bv[8] && q:bv[8] = { 2 }:bv[8]))");
	CHECK(evaluates(parse("p:bv[8] = { 1 }:bv[8] "
		"|| !(q:bv[8] = { 4 }:bv[8])"), bd));
	CHECK(evaluates(parse("p:bv[8] = { 1 }:bv[8] "
		"|| !(r:bv[8] = { 3 }:bv[8]) || !(q:bv[8] = { 2 }:bv[8])"), bd));
	CHECK(!evaluates(parse("p:bv[8] = { 1 }:bv[8]"), bd));
#endif
}

TEST_CASE("J20: a literal outside ENV stays open, and the connectives fold") {
	tref p = atom("ep"), q = atom("eq");
	CHECK(!ap::env_of<node_t>(p).both_ways);
	CHECK(evaluates(p, neg(p)));
	CHECK(!evaluates(p, p));
	CHECK(!evaluates(p, q));
	CHECK(!evaluates(p, neg(q)));
	// ∨: one `T` member is enough, the others open.
	CHECK(evaluates(p, disj(q, neg(p))));
	CHECK(evaluates(p, disj(neg(p), q)));
	// ∧: one open or `F` member is not `T`.
	CHECK(!evaluates(p, conj(neg(p), q)));
	CHECK(!evaluates(p, conj(q, neg(p))));
	CHECK(!evaluates(p, conj(neg(p), p)));
}

TEST_CASE("J21: a binder, a temporal operator and a reference stay open") {
	tref p = atom("ep"), q = atom("eq");
	// Each would fold to `T` if it were entered.
	tref body = disj(neg(p), q);
	tref ex = tau::build_wff_ex(fvar("ez"), body, false);
	REQUIRE(is_child<node_t>(ex, tau::wff_ex));
	tref always = tau::build_wff_always(body);
	REQUIRE(is_child<node_t>(always, tau::wff_always));
	tref ref = tau::get("f(x)", parse_wff()).value_or(nullptr);
	REQUIRE(ref != nullptr);
	REQUIRE(is_child<node_t>(ref, tau::wff_ref));
	for (tref opaque : { ex, always, ref }) {
		CHECK(!evaluates(p, opaque));
		CHECK(!evaluates(p, conj(neg(p), opaque)));
		CHECK(evaluates(p, disj(opaque, neg(p))));
	}
}

TEST_CASE("J22: T and F are themselves") {
	tref p = atom("ep"), q = atom("eq");
	CHECK(evaluates(p, tau::_T()));
	CHECK(!evaluates(p, tau::_F()));
	// Inside a connective, where only a raw build keeps them.
	use_hooks_guard<node_t> raw(false);
	CHECK(evaluates(p, conj(tau::_T(), neg(p))));
	CHECK(!evaluates(p, conj(tau::_F(), neg(p))));
	CHECK(evaluates(p, disj(q, tau::_T())));
	CHECK(!evaluates(p, disj(q, tau::_F())));
}

TEST_CASE("J23: ENV binding one key both ways is reported") {
	tref p = atom("ep"), q = atom("eq");
	CHECK(!ap::env_of<node_t>(disj(p, q)).both_ways);
	CHECK(!ap::env_of<node_t>(disj(neg(p), neg(q))).both_ways);
	// The hooks fold `p ∨ ¬p`; only a raw build holds it.
	tref taut = [&] {
		use_hooks_guard<node_t> raw(false);
		return disj(p, neg(p));
	}();
	CHECK(ap::env_of<node_t>(taut).both_ways);
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("J24: ENV holds the keys an order atom derives") {
	tref a = tau::build_bf_variable("ea", bv_type_id<node_t>(8));
	tref b = tau::build_bf_variable("eb", bv_type_id<node_t>(8));
	tref ab = tau::build_bf_lt(a, b), ba = tau::build_bf_lt(b, a);
	REQUIRE(ap::is_order_atom<node_t>(ab));
	REQUIRE(ap::is_order_atom<node_t>(ba));
	tref c = neg(ab);
	REQUIRE(ap::is_negated_atom<node_t>(c));
	// `c` false: `a < b` holds, so `b < a`, `a = b` and `b = a` fail.
	CHECK(evaluates(c, neg(ba)));
	CHECK(!evaluates(c, ba));
	CHECK(evaluates(c, neg(tau::build_bf_eq(a, b))));
	CHECK(evaluates(c, neg(tau::build_bf_eq(b, a))));
	CHECK(evaluates(c, conj(ab, neg(ba))));
	// `¬(a < b) ∨ ¬(b < a)` is T by asymmetry, which the hooks do not see.
	tref both = disj(c, neg(ba));
	REQUIRE(!tau::get(both).equals_T());
	CHECK(ap::env_of<node_t>(both).both_ways);
}

TEST_CASE("J25: every spelling of an order or an equation reads one key") {
	auto parse = [](const char* src, size_t nt) {
		tref fm = tau::get(src, parse_wff()).value_or(nullptr);
		REQUIRE(fm != nullptr);
		CAPTURE(src);
		REQUIRE(is_child<node_t>(fm, nt));
		return fm;
	};
	// `c` false: `b < a`; the derived keys make `a < b` and `a = b` fail.
	tref c = parse("ea:bv[8] <= eb:bv[8]", tau::bf_lteq);
	CHECK(evaluates(c, parse("ea:bv[8] > eb:bv[8]", tau::bf_gt)));
	CHECK(evaluates(c, parse("ea:bv[8] >= eb:bv[8]", tau::bf_gteq)));
	CHECK(evaluates(c, parse("ea:bv[8] != eb:bv[8]", tau::bf_neq)));
	CHECK(evaluates(c, parse("eb:bv[8] <= ea:bv[8]", tau::bf_lteq)));
	CHECK(evaluates(c, parse("ea:bv[8] !< eb:bv[8]", tau::bf_nlt)));
	CHECK(evaluates(c, parse("ea:bv[8] !<= eb:bv[8]", tau::bf_nlteq)));
	CHECK(evaluates(c, parse("eb:bv[8] !> ea:bv[8]", tau::bf_ngt)));
	CHECK(evaluates(c, parse("eb:bv[8] !>= ea:bv[8]", tau::bf_ngteq)));
	CHECK(!evaluates(c, parse("ea:bv[8] < eb:bv[8]", tau::bf_lt)));
	CHECK(!evaluates(c, parse("ea:bv[8] <= eb:bv[8]", tau::bf_lteq)));
	CHECK(!evaluates(c, parse("eb:bv[8] > ea:bv[8]", tau::bf_gt)));
	// `c` false: `a = b`.
	tref ne = parse("ea:bv[8] != eb:bv[8]", tau::bf_neq);
	CHECK(evaluates(ne, parse("ea:bv[8] = eb:bv[8]", tau::bf_eq)));
	CHECK(!evaluates(ne, ne));
}

TEST_CASE("J26: a derived key over a single atom is filed like a literal") {
	tref x = tau::build_bf_variable("ex", bv_type_id<node_t>(1));
	tref y = tau::build_bf_variable("ey", bv_type_id<node_t>(1));
	tref nx = tau::build_bf_neg(x), ny = tau::build_bf_neg(y);
	// `c` false: `x' < y`, which derives `x' = y` false, filed as
	// `x = y` with the flip; `x = y'` is that key flipped as well.
	tref lt = tau::build_bf_lt(nx, y);
	REQUIRE(ap::is_order_atom<node_t>(lt));
	tref eq = tau::build_bf_eq(x, ny);
	REQUIRE(is_child<node_t>(eq, tau::bf_eq));
	REQUIRE(literal_key<node_t>(eq).key != eq);
	CHECK(evaluates(neg(lt), neg(eq)));
	CHECK(!evaluates(neg(lt), eq));
}
#endif // TAU_PACK_HAS_BA_BV

/// The formula @p src.
tref parsed(const char* src) {
	tref fm = tau::get(src, parse_wff()).value_or(nullptr);
	CAPTURE(src);
	REQUIRE(fm != nullptr);
	return fm;
}

/// The value EVALUATES gives the literal @p l under ENV(@p c); nullopt when
/// open.
std::optional<bool> value_under(tref c, tref l) {
	if (evaluates(c, l)) return true;
	if (evaluates(c, neg(l))) return false;
	return std::nullopt;
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("J51: ENV reads an upper bound off a strict order key") {
	// `c` false: `c < 2` holds.
	tref c = parsed("c:bv[8] < { 2 }:bv[8]");
	REQUIRE(is_child<node_t>(c, tau::bf_lt));
	const auto env = ap::env_of<node_t>(neg(c));
	CHECK(env.value(c) == std::optional<bool>(true));
	CHECK(!env.both_ways);
	CHECK(value_under(neg(c), parsed("c:bv[8] < { 5 }:bv[8]"))
		== std::optional<bool>(true));
	CHECK(value_under(neg(c), parsed("!(c:bv[8] < { 5 }:bv[8])"))
		== std::optional<bool>(false));
	CHECK(value_under(neg(c), parsed("{ 3 }:bv[8] < c:bv[8]"))
		== std::optional<bool>(false));
	CHECK(value_under(neg(c), parsed("c:bv[8] < { 1 }:bv[8]"))
		== std::nullopt);
	CHECK(value_under(neg(c), parsed("{ 0 }:bv[8] < c:bv[8]"))
		== std::nullopt);
}

TEST_CASE("J52: ENV reads a lower bound off a failing order key") {
	// `c` false: `c < 5` fails, so 5 ≤ c.
	tref c = parsed("c:bv[8] < { 5 }:bv[8]");
	CHECK(value_under(c, parsed("c:bv[8] < { 2 }:bv[8]"))
		== std::optional<bool>(false));
	CHECK(value_under(c, parsed("{ 4 }:bv[8] < c:bv[8]"))
		== std::optional<bool>(true));
	CHECK(value_under(c, parsed("{ 5 }:bv[8] < c:bv[8]")) == std::nullopt);
	CHECK(value_under(c, parsed("c:bv[8] < { 9 }:bv[8]")) == std::nullopt);
}

TEST_CASE("J53: a boundary equation is looked up and bound as its order form") {
	// `c` false: 6 ≤ c, so `c = 0`, read as `c < 1`, fails.
	tref c = parsed("c:bv[8] < { 6 }:bv[8]");
	tref zero = parsed("c:bv[8] = 0");
	REQUIRE(is_child<node_t>(zero, tau::bf_eq));
	CHECK(value_under(c, zero) == std::optional<bool>(false));
	CHECK(value_under(c, parsed("!(c:bv[8] < { 2 }:bv[8])"))
		== std::optional<bool>(true));
	CHECK(value_under(c, parsed("c:bv[8] = { 255 }:bv[8]")) == std::nullopt);
	// `c = 0` false sets the lower (1, non-strict).
	CHECK(value_under(zero, parsed("c:bv[8] < { 1 }:bv[8]"))
		== std::optional<bool>(false));
	CHECK(value_under(zero, parsed("{ 0 }:bv[8] < c:bv[8]"))
		== std::optional<bool>(true));
	// `c = 255` holding sets the lower (255, non-strict).
	CHECK(value_under(parsed("!(c:bv[8] = { 255 }:bv[8])"),
		parsed("c:bv[8] < { 200 }:bv[8]")) == std::optional<bool>(false));
}

TEST_CASE("J54: an ENV whose RANGE crosses is reported") {
	// `c` false: 5 ≤ c and c < 2.
	tref crossing = disj(parsed("c:bv[8] < { 5 }:bv[8]"),
		parsed("!(c:bv[8] < { 2 }:bv[8])"));
	REQUIRE(is_child<node_t>(crossing, tau::wff_or));
	CHECK(ap::env_of<node_t>(crossing).both_ways);
	// `c` false: 2 ≤ c and c < 5.
	tref inside = disj(parsed("c:bv[8] < { 2 }:bv[8]"),
		parsed("!(c:bv[8] < { 5 }:bv[8])"));
	REQUIRE(is_child<node_t>(inside, tau::wff_or));
	const auto env = ap::env_of<node_t>(inside);
	CHECK(!env.both_ways);
	CHECK(value_under(inside, parsed("c:bv[8] < { 6 }:bv[8]"))
		== std::optional<bool>(true));
	CHECK(value_under(inside, parsed("c:bv[8] = 0"))
		== std::optional<bool>(false));
}

TEST_CASE("J55: ENV answers a term for a RANGE and a key for an equation") {
	auto handle = [](const char* src) {
		return formula_literal_handle<node_t>(parsed(src));
	};
	const auto lt = ap::env_of<node_t>(neg(parsed("c:bv[8] < { 2 }:bv[8]")));
	tref term_c = handle("{ 7 }:bv[8] < c:bv[8]");
	REQUIRE(tau::get(term_c).is(tau::bf));
	CHECK(lt.answers(term_c));
	CHECK(!lt.answers(handle("{ 7 }:bv[8] < d:bv[8]")));
	CHECK(!lt.answers(handle("c:bv[8] = { 3 }:bv[8]")));
	const auto eq = ap::env_of<node_t>(parsed("c:bv[8] = { 3 }:bv[8]"));
	tref key = handle("!(c:bv[8] = { 3 }:bv[8])");
	REQUIRE(tau::get(key).is(tau::wff));
	CHECK(eq.answers(key));
	CHECK(!eq.answers(handle("c:bv[8] = { 4 }:bv[8]")));
	CHECK(!eq.answers(term_c));
	CHECK(eq.ranges.empty());
}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("J56: a dense RANGE keeps its constants as nodes") {
	// `c` false: x < 1 holds.
	tref c = neg(parsed("x:qlt < {1}:qlt"));
	CHECK(value_under(c, parsed("x:qlt < {2}:qlt"))
		== std::optional<bool>(true));
	CHECK(value_under(c, parsed("{1}:qlt < x:qlt"))
		== std::optional<bool>(false));
	CHECK(value_under(c, parsed("{0}:qlt < x:qlt")) == std::nullopt);
	// `c` false: 1 ≤ x; dense, so `1 < x` stays open.
	tref d = parsed("x:qlt < {1}:qlt");
	CHECK(value_under(d, parsed("{0}:qlt < x:qlt"))
		== std::optional<bool>(true));
	CHECK(value_under(d, parsed("{1}:qlt < x:qlt")) == std::nullopt);
	CHECK(value_under(d, parsed("x:qlt < {2}:qlt")) == std::nullopt);
	// A named point sets no RANGE, its value being open; its term is still a
	// handle.
	tref named = parsed("x:qlt < <:a>:qlt");
	const auto env = ap::env_of<node_t>(named);
	CHECK(env.ranges.empty());
	CHECK(env.answers(formula_literal_handle<node_t>(named)));
	CHECK(value_under(named, parsed("x:qlt < {1}:qlt")) == std::nullopt);
}
#endif // TAU_PACK_HAS_BA_QLT

}

// --- the ∨-join's step 2: MERGE, SHRINK and GUARD SHAPE ---------------------------

TEST_SUITE("anti_prenex/normalisers/joins/step2") {

tref land(const trefs& ms) { return ap::simplified_and_join<node_t>(ms); }
tref lor(const trefs& ms)  { return ap::simplified_or_join<node_t>(ms); }
/// The ∨-chain the join emits over exactly these members.
tref chain(const trefs& ms) { return ap::canonical_or<node_t>(ms); }

/// Every insertion order of @p ms joins to @p want.
void joins_to(trefs ms, tref want) {
	std::ranges::sort(ms);
	do {
		const tref got = lor(ms);
		CAPTURE(tau::get(got).to_str());
		CAPTURE(tau::get(want).to_str());
		CHECK(same(got, want));
	} while (std::ranges::next_permutation(ms).found);
}

/// `n` atoms named `<prefix><i>`.
trefs atoms(const char* prefix, size_t n) {
	trefs out;
	for (size_t i = 0; i < n; ++i)
		out.push_back(atom((prefix + std::to_string(i)).c_str()));
	return out;
}

#ifdef TAU_PACK_HAS_BA_BV
tref bvar(const char* name, size_t width) {
	return tau::build_bf_variable(name, bv_type_id<node_t>(width));
}

tref parse_wff_or_fail(const char* src) {
	tref fm = tau::get(src, parse_wff()).value_or(nullptr);
	REQUIRE(fm != nullptr);
	return fm;
}
#endif

TEST_CASE("J27: MERGE, (P ∧ l) ∨ (P ∧ ¬l) = P") {
	tref p = atom("mp"), q = atom("mq"), l = atom("ml");
	joins_to({ land({ p, l }), land({ p, neg(l) }) }, p);
	joins_to({ land({ p, q, l }), land({ p, q, neg(l) }) }, land({ p, q }));
	// A third member stays beside the merged one.
	tref r = atom("mr");
	joins_to({ land({ p, l }), land({ p, neg(l) }), r }, chain({ p, r }));
	// Parts that differ beyond the literal are no partner.
	joins_to({ land({ p, l }), land({ q, neg(l) }) },
		chain({ land({ p, l }), land({ q, neg(l) }) }));
}

TEST_CASE("J28: chained MERGE, (P∧l∧m) ∨ (P∧¬l∧m) ∨ (P∧¬m) = P") {
	tref l = atom("cl"), m = atom("cm");
	// A small P, and one of 17 conjuncts: MERGE reads no size limit.
	for (const trefs& P : { atoms("cp", 2), atoms("cp", 17) }) {
		trefs a = P, b = P, c = P;
		a.insert(a.end(), { l, m });
		b.insert(b.end(), { neg(l), m });
		c.push_back(neg(m));
		const tref want = land(P);
		if (P.size() > 2) REQUIRE(ap::formula_size<node_t>(land(a))
			> ap::guard_size_max);
		joins_to({ land(a), land(b), land(c) }, want);
	}
}

TEST_CASE("J29: SHRINK, (¬l ∧ A) ∨ l = A ∨ l") {
	tref l = atom("sl"), a = atom("sa");
	joins_to({ land({ neg(l), a }), l }, chain({ a, l }));
	joins_to({ land({ l, a }), neg(l) }, chain({ a, neg(l) }));
}

TEST_CASE("J30: SHRINK of a compound conjunct, (A ∧ ¬G) ∨ G = A ∨ G") {
	tref a = atom("ga"), g1 = atom("g1"), g2 = atom("g2");
	tref G = land({ g1, g2 });
	tref nG = ap::canonically_factored_neg<node_t>(G);
	REQUIRE(is_child<node_t>(nG, tau::wff_or));
	joins_to({ land({ a, nG }), G }, chain({ a, G }));
}

TEST_CASE("J31: RESOLUTION drops what the local test cannot see") {
	tref p = atom("dp"), q = atom("dq"), l = atom("dl");
	// (P∧l∧Q) ∨ (P∧¬l) = (P∧Q) ∨ (P∧¬l): no member is T under ¬l alone,
	// but P∧¬l shares P with e and its one other part ¬l is T.
	joins_to({ land({ p, l, q }), land({ p, neg(l) }) },
		chain({ land({ p, q }), land({ p, neg(l) }) }));
	// (g∧X) ∨ (¬g∧X∧Y) = (g∧X) ∨ (X∧Y), by g∧X on the conjunct ¬g.
	tref g = atom("dg"), x = atom("dx"), y = atom("dy");
	joins_to({ land({ g, x }), land({ neg(g), x, y }) },
		chain({ land({ g, x }), land({ x, y }) }));
}

TEST_CASE("J32: GUARD SHAPE keeps a conditional the shrink would break") {
	tref x = atom("hx"), y = atom("hy"), a = atom("ha"), w = atom("hw");
	tref nxy = lor({ neg(x), neg(y) });
	tref e1 = land({ x, y, a });
	tref e2 = land({ nxy, lor({ neg(x), w }) });
	// e2 is T under ENV(x), yet x guards the pair: unchanged.
	const tref r = lor({ e1, e2 });
	joins_to({ e1, e2 }, chain({ e1, e2 }));
	// NEG still splits on the guard: (x ∧ y ∧ ¬A) ∨ (¬x∨¬y) ∧ x ∧ ¬w.
	const tref n = ap::canonically_factored_neg<node_t>(r);
	CHECK(same(n, lor({ land({ x, y, neg(a) }),
		land({ nxy, x, neg(w) }) })));
	// The same pair beside a third member.
	tref z = atom("hz");
	joins_to({ e1, e2, z }, chain({ e1, e2, z }));
}

TEST_CASE("J33: ENTAILMENT removes a guarded half, in a closed operand too") {
	tref g = atom("kg"), a = atom("ka"), b = atom("kb");
	tref u = atom("ku"), v = atom("kv");
	tref ga = land({ g, a }), ngb = land({ neg(g), b });
	const tref cl = lor({ ga, ngb });
	REQUIRE(member_count(cl) == 2);
	CHECK(ap::is_closed_join<node_t>(cl));
	// T under ENV(¬g): proves g.
	tref prover = land({ lor({ g, u }), lor({ g, v }) });
	// Alone with the prover, ¬g ∧ B shrinks to B.
	joins_to({ ngb, prover }, chain({ b, prover }));
	// Beside g ∧ A, which entails the prover and leaves, the drop it
	// refused is released: the same, as a closed operand and member by
	// member.
	const tref want = chain({ b, prover });
	CHECK(same(lor({ cl, prover }), want));
	CHECK(same(lor({ prover, cl }), want));
	joins_to({ ga, ngb, prover }, want);
}

TEST_CASE("J34: GUARD SHAPE reads a small part of a member over the limit") {
	tref x = atom("px"), y = atom("py"), a = atom("pa");
	tref e = land({ x, y, a });
	// Without the partner, x leaves e.
	joins_to({ e, neg(x) }, chain({ land({ y, a }), neg(x) }));
	tref big = lor(atoms("pq", 17));
	tref partner = land({ lor({ neg(x), neg(y) }), big });
	REQUIRE(ap::formula_size<node_t>(partner) > ap::guard_size_max);
	joins_to({ e, partner, neg(x) }, chain({ e, partner, neg(x) }));
}

TEST_CASE("J35: the queue revisits a member whose candidate changed") {
	// (c ∧ X) ∨ (¬c ∧ y) ∨ ¬y = X ∨ ¬c ∨ ¬y, whichever of the first two is
	// visited first.
	bool cx_first = false, ncy_first = false;
	for (const char* name : { "qc", "qd", "qe", "qf", "qg", "qh", "qi",
		"qj" })
	{
		tref c = atom(name), x = atom("qx"), y = atom("qy");
		tref cx = land({ c, x }), ncy = land({ neg(c), y });
		(tau::subtree_less(cx, ncy) ? cx_first : ncy_first) = true;
		joins_to({ cx, ncy, neg(y) }, chain({ x, neg(c), neg(y) }));
	}
	CHECK(cx_first);
	CHECK(ncy_first);
}

TEST_CASE("J36: a changed member re-enters through the insert rules") {
	tref l = atom("rl"), x = atom("rx"), y = atom("ry");
	tref xy = lor({ x, y });
	// It flattens.
	joins_to({ neg(l), land({ l, xy }) }, chain({ neg(l), x, y }));
	// It decides T.
	CHECK(is_T(lor({ l, land({ lor({ neg(l), x }), lor({ neg(l), y }) })
		})));
	// Part of it is a member already.
	joins_to({ neg(l), land({ l, xy }), x }, chain({ neg(l), x, y }));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("J37: MERGE across two spellings of one key over a single atom") {
	tref h = bvar("mh", 1), p = atom("mp"), q = atom("mq");
	tref h0 = build_bf_eq_0<node_t>(h);
	tref h1 = build_bf_eq<node_t>(h, tau::_1(find_ba_type<node_t>(h)));
	REQUIRE(h0 != h1);
	joins_to({ land({ p, h0 }), land({ p, h1 }) }, p);
	joins_to({ land({ p, q, h1 }), land({ p, q, h0 }) }, land({ p, q }));
}

TEST_CASE("J38: SHRINK on the shape of a member shrunk by an earlier guard") {
	tref a0 = parse_wff_or_fail("ea:bv[8] = { 0 }:bv[8]");
	tref c1 = parse_wff_or_fail("p:bv[8] = { 1 }:bv[8] "
		"|| !(q:bv[8] = { 4 }:bv[8])");
	tref c2 = parse_wff_or_fail("p:bv[8] = { 1 }:bv[8] "
		"|| !(r:bv[8] = { 3 }:bv[8]) || !(q:bv[8] = { 2 }:bv[8])");
	tref G = parse_wff_or_fail("!(p:bv[8] = { 1 }:bv[8]) && "
		"(q:bv[8] = { 4 }:bv[8] "
		"|| (r:bv[8] = { 3 }:bv[8] && q:bv[8] = { 2 }:bv[8]))");
	joins_to({ land({ a0, c1, c2 }), G }, chain({ a0, G }));
}

TEST_CASE("J39: SHRINK decides an order atom through asymmetry") {
	tref a = bvar("oa", 8), b = bvar("ob", 8), A = atom("oA");
	tref nab = neg(tau::build_bf_lt(a, b)), nba = neg(tau::build_bf_lt(b, a));
	// ¬(a < b) is false where a < b, so b < a is false and ¬(b < a) T.
	joins_to({ land({ nab, A }), nba }, chain({ A, nba }));
}

TEST_CASE("J40: at most absorb_occ_max candidates are examined, filter "
	"failures counted") {
	tref a = bvar("xa", 8), b = bvar("xb", 8), A = atom("xA");
	tref ab = tau::build_bf_lt(a, b);
	tref e = land({ neg(ab), A });
	tref prover = neg(tau::build_bf_lt(b, a));
	// Three members holding ENV's own key ahead of the prover's derived
	// one, each failing the filter on `r`.
	trefs fails;
	for (const char* s : { "x1", "x2", "x3" })
		fails.push_back(land({ lor({ ab, atom(s) }),
			atom((std::string("r") + s).c_str()) }));
	trefs ms = fails;
	ms.insert(ms.end(), { e, prover });
	trefs shrunk = fails;
	shrunk.insert(shrunk.end(), { A, prover });
	{
		occ_limit_guard limit(3);
		CHECK(same(lor(ms), chain(ms)));
	}
	{
		occ_limit_guard limit(4);
		CHECK(same(lor(ms), chain(shrunk)));
	}
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("J41: the limits — d and c within guard_size_max, opaque nodes") {
	tref l = atom("ll"), a = atom("la"), x = atom("lx");
	tref e = land({ l, a });
	// d within the limit proves l false; the same d over it is not read.
	trefs small{ lor({ neg(l), atom("lq0") }), lor({ neg(l), atom("lq1") }) };
	joins_to({ e, land(small) }, chain({ a, land(small) }));
	trefs wide;
	for (tref q : atoms("lq", 9)) wide.push_back(lor({ neg(l), q }));
	tref d = land(wide);
	REQUIRE(ap::formula_size<node_t>(d) > ap::guard_size_max);
	joins_to({ e, d }, chain({ e, d }));
	// c within the limit leaves; the same c over it stays.
	tref cs = lor({ neg(x), atom("lr0") });
	joins_to({ land({ a, cs }), x }, chain({ a, x }));
	trefs lits{ neg(x) };
	for (tref q : atoms("lr", 16)) lits.push_back(q);
	tref cw = lor(lits);
	REQUIRE(ap::formula_size<node_t>(cw) > ap::guard_size_max);
	joins_to({ land({ a, cw }), x }, chain({ land({ a, cw }), x }));
	// A binder, a temporal operator and a reference in d stay open, even
	// where entering them would give T.
	tref body = lor({ neg(l), atom("lb") });
	tref ex = tau::build_wff_ex(
		tau::build_variable("lz", tau_type_id<node_t>()), body, false);
	tref always = tau::build_wff_always(body);
	tref ref = tau::get("f(x)", parse_wff()).value_or(nullptr);
	REQUIRE(ref != nullptr);
	for (tref opaque : { ex, always, ref }) {
		tref od = land({ small[0], opaque });
		joins_to({ e, od }, chain({ e, od }));
	}
}

TEST_CASE("J42: the result is closed: joined again, flat or nested, it stays") {
	tref c = atom("nc"), x = atom("nx"), y = atom("ny");
	tref cx = land({ c, x }), ncy = land({ neg(c), y });
	const tref r = lor({ cx, ncy, neg(y) });
	REQUIRE(is_child<node_t>(r, tau::wff_or));
	CHECK(ap::is_closed_join<node_t>(r));
	CHECK(lor(ap::members<node_t>(r)) == r);
	CHECK(lor({ r }) == r);
	// Nested and flat joins of one member set agree where no limit or
	// refusal is met.
	CHECK(lor({ lor({ cx, ncy }), neg(y) }) == r);
	CHECK(lor({ neg(y), lor({ ncy, cx }) }) == r);
	tref p = atom("np"), l = atom("nl"), m = atom("nm");
	const tref merged = lor({ land({ p, l }), land({ p, neg(l) }), m });
	CHECK(lor({ lor({ land({ p, l }), m }), land({ p, neg(l) }) })
		== merged);
	// A builder answers twice alike.
	ap::join_builder<node_t, false> builder;
	CHECK(!builder.insert(cx));
	CHECK(!builder.insert(ncy));
	CHECK(!builder.insert(neg(y)));
	const tref once = builder.result();
	CHECK(builder.result() == once);
	CHECK(once == r);
}

TEST_CASE("J43: the ∧-join has no merge, no shrink and no closed facet") {
	tref l = atom("al"), a = atom("aa"), p = atom("ap");
	// The duals of J29 and J27 stay as they are.
	const tref s = land({ lor({ neg(l), a }), l });
	CHECK(member_count(s) == 2);
	const tref m = land({ lor({ p, l }), lor({ p, neg(l) }) });
	CHECK(member_count(m) == 2);
	CHECK(!ap::is_closed_join<node_t>(m));
}

TEST_CASE("J44: a MERGE whose shared parts join to F leaves the empty join") {
	tref a = atom("fa"), b = atom("fb"), l = atom("fl");
	tref ab = lor({ a, b });
	// Built while `neg(a ∨ b)` is not cached, so the ∧-join keeps them.
	REQUIRE(ap::neg_of<node_t>(ab) == nullptr);
	tref m1 = land({ ab, neg(a), neg(b), l });
	tref m2 = land({ ab, neg(a), neg(b), neg(l) });
	REQUIRE(member_count(m1) == 4);
	ap::canonically_factored_neg<node_t>(ab);
	CHECK(is_F(lor({ m1, m2 })));
	CHECK(is_F(lor({ m2, m1 })));
}

TEST_CASE("J45: ENTAILMENT removes the member an ∨ conjunct guards, and "
	"GUARD SHAPE walks at most absorb_occ_max of its occurrence list") {
	tref x = atom("ux"), y = atom("uy"), u = atom("uu"), v = atom("uv");
	tref A = atom("uA"), B = atom("uB");
	tref e = land({ lor({ neg(x), neg(y) }), B });
	tref prover = land({ lor({ x, u }), lor({ y, v }) });
	// `¬x ∨ ¬y` guards `x ∧ y ∧ A`, which entails the prover and leaves;
	// then the conjunct leaves e.
	tref guarded = land({ x, y, A });
	joins_to({ e, guarded, prover }, chain({ B, prover }));
	joins_to({ e, prover }, chain({ B, prover }));
	// Three members over the limit hold `x`, three hold `y`, none both.
	trefs holders;
	for (size_t i = 0; i < 6; ++i) {
		const std::string pre = "uz" + std::to_string(i) + "_";
		holders.push_back(land({ i < 3 ? x : y,
			lor(atoms(pre.c_str(), 17)) }));
	}
	trefs ms = holders, shrunk = holders;
	ms.insert(ms.end(), { e, prover });
	shrunk.insert(shrunk.end(), { B, prover });
	{
		occ_limit_guard limit(3);
		CHECK(same(lor(ms), chain(shrunk)));
	}
	{
		occ_limit_guard limit(2);
		CHECK(same(lor(ms), chain(ms)));
	}
}

TEST_CASE("J46: the ENV index re-queues a member a MERGE now proves") {
	// (p ∧ l) ∨ (p ∧ ¬l) ∨ (¬p ∧ a) = p ∨ a. When `¬p ∧ a` is visited before
	// the merge, only the ENV index brings it back: a built member has no
	// examiners.
	bool before = false, after = false;
	for (const char* name : { "vp", "vq", "vr", "vs", "vt", "vu", "vv",
		"vw" })
	{
		tref p = atom(name), l = atom("vl"), a = atom("va");
		tref pl = land({ p, l }), pnl = land({ p, neg(l) });
		tref npa = land({ neg(p), a });
		const tref first = tau::subtree_less(pl, pnl) ? pl : pnl;
		(tau::subtree_less(npa, first) ? before : after) = true;
		joins_to({ pl, pnl, npa }, chain({ p, a }));
	}
	CHECK(before);
	CHECK(after);
}

TEST_CASE("J47: the ENV index re-queues at most absorb_occ_max members") {
	// `¬p ∧ aᵢ ∧ bigᵢ` is over the limit, so no candidate; each waits for
	// the `p` the merge builds. Those visited before the merge come back
	// through the ENV index alone, the content-first of them under a limit
	// of one.
	bool tested = false;
	for (const char* name : { "wp", "wq", "wr", "ws", "wt", "wu", "wv",
		"ww", "wx", "wy" })
	{
		tref p = atom(name), l = atom("wl");
		tref pl = land({ p, l }), pnl = land({ p, neg(l) });
		const tref first = tau::subtree_less(pl, pnl) ? pl : pnl;
		trefs waiting, shrunk;
		for (size_t i = 0; i < 5; ++i) {
			const std::string ai = "wa" + std::to_string(i);
			const std::string pre = "wz" + std::to_string(i) + "_";
			tref rest = land({ atom(ai.c_str()),
				lor(atoms(pre.c_str(), 17)) });
			waiting.push_back(land({ neg(p), rest }));
			shrunk.push_back(rest);
		}
		std::vector<size_t> ahead;
		for (size_t i = 0; i < waiting.size(); ++i)
			if (tau::subtree_less(waiting[i], first)) ahead.push_back(i);
		if (ahead.size() < 2) continue;
		tested = true;
		std::ranges::sort(ahead, [&](size_t i, size_t j) {
			return tau::subtree_less(waiting[i], waiting[j]); });
		trefs ms = waiting, all{ p }, capped{ p };
		ms.insert(ms.end(), { pl, pnl });
		all.insert(all.end(), shrunk.begin(), shrunk.end());
		for (size_t i = 0; i < waiting.size(); ++i)
			capped.push_back(std::ranges::find(ahead, i) == ahead.end()
				|| i == ahead.front() ? shrunk[i] : waiting[i]);
		CHECK(same(lor(ms), chain(all)));
		occ_limit_guard limit(1);
		CHECK(same(lor(ms), chain(capped)));
	}
	CHECK(tested);
}

TEST_CASE("J48: GUARD SHAPE asks at most absorb_occ_max non-literal parts") {
	tref l = atom("il"), a = atom("ia");
	tref e = land({ l, a });
	tref d = land({ lor({ neg(l), atom("iq0") }),
		lor({ neg(l), atom("iq1") }) });
	{
		occ_limit_guard limit(2);
		CHECK(same(lor({ e, d }), chain({ a, d })));
	}
	{
		occ_limit_guard limit(1);
		CHECK(same(lor({ e, d }), chain({ e, d })));
	}
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("J49: a conjunct whose ENV binds a key both ways is T") {
	tref a = bvar("ya", 8), b = bvar("yb", 8), A = atom("yA"), z = atom("yz");
	// ¬(a < b) ∨ ¬(b < a) holds by asymmetry, which the hooks do not see.
	tref c = lor({ neg(tau::build_bf_lt(a, b)), neg(tau::build_bf_lt(b, a)) });
	REQUIRE(is_child<node_t>(c, tau::wff_or));
	tref e = land({ c, A });
	joins_to({ e, z }, chain({ A, z }));
	// A join of one group runs no result pass.
	CHECK(same(lor({ e }), e));
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("J50: an insert after result() joins the members as they stand") {
	tref c = atom("tc"), x = atom("tx"), y = atom("ty");
	tref cx = land({ c, x }), ncy = land({ neg(c), y });
	ap::join_builder<node_t, false> builder;
	CHECK(!builder.insert(cx));
	CHECK(!builder.insert(ncy));
	CHECK(same(builder.result(), chain({ cx, ncy })));
	CHECK(!builder.insert(neg(y)));
	CHECK(same(builder.result(), chain({ x, neg(c), neg(y) })));
}


// --- the ∨-join's step 2: ENTAILMENT, RESOLUTION and the sequential drops -----

/// The formula @p src.
tref wff(const std::string& src) {
	CAPTURE(src);
	tref fm = tau::get(src.c_str(), parse_wff()).value_or(nullptr);
	REQUIRE(fm != nullptr);
	return fm;
}

/// An ∨ of 17 atoms named after @p prefix: over `guard_size_max`.
tref big_or(const char* prefix) { return lor(atoms(prefix, 17)); }

TEST_CASE("J57: a shrink's drops apply one at a time") {
	// Dropping p and q from p∧q∧r together leaves r, true where p = q = F;
	// once p is gone, q has no RESOLUTION prover left.
	tref p = atom("z57p"), q = atom("z57q"), r = atom("z57r");
	tref qnp = land({ q, neg(p) }), pnq = land({ p, neg(q) });
	tref kept = tau::subtree_less(p, q) ? q : p;
	joins_to({ qnp, pnq, land({ p, q, r }) },
		chain({ qnp, pnq, land({ kept, r }) }));
}

TEST_CASE("J58: RESOLUTION over a literal other than c̄") {
	// (P ∧ ¬A) ∨ (P ∧ A ∧ ¬B) ∨ (P ∧ B): each drop leans on a part the
	// other member shares.
	tref P = atom("z58P"), A = atom("z58A"), B = atom("z58B");
	joins_to({ land({ P, neg(A) }), land({ P, A, neg(B) }), land({ P, B }) },
		P);
}

TEST_CASE("J59: RESOLUTION's limits — a non-excepted member refuses, a "
	"closed pair is not tested") {
	tref c = atom("z59c"), s = atom("z59s"), r = atom("z59r");
	tref w = atom("z59w"), z = atom("z59z");
	tref e = land({ c, s, r }), d = land({ s, neg(c) });
	// d is the guard's other half, so excepted: c leaves.
	joins_to({ e, d }, chain({ land({ s, r }), d }));
	// ¬c ∧ w holds c̄ and w outside e: refused.
	tref y = land({ neg(c), w });
	joins_to({ e, d, y }, chain({ e, d, y }));
	// The pair inside one closed operand is not tested.
	tref cl = chain({ e, d });
	ap::set_closed_join<node_t>(cl);
	CHECK(same(lor({ cl, z }), chain({ e, d, z })));
	CHECK(same(lor({ z, cl }), chain({ e, d, z })));
}

TEST_CASE("J60: ENTAILMENT absorbs a member of any size, read by a small "
	"member only") {
	tref a = atom("z60a"), b = atom("z60b"), x = atom("z60x");
	tref y = atom("z60y");
	tref e = land({ a, b, big_or("z60q") });
	REQUIRE(ap::formula_size<node_t>(e) > ap::guard_size_max);
	tref d = land({ lor({ a, x }), lor({ b, y }) });
	joins_to({ e, d }, d);
	// The same entailment through a member over the limit is not read.
	trefs wide = atoms("z60r", 17);
	wide.push_back(a);
	tref dw = land({ lor({ a, x }), lor(wide) });
	REQUIRE(ap::formula_size<node_t>(dw) > ap::guard_size_max);
	joins_to({ e, dw }, chain({ e, dw }));
	// Twenty literal conjuncts: ENV⁺ answers through its index.
	const trefs lits = atoms("z60l", 20);
	tref dl = land({ lor({ lits[19], x }), lor({ lits[0], y }) });
	joins_to({ land(lits), dl }, dl);
}

TEST_CASE("J61: ENTAILMENT examines at most absorb_occ_max candidates, "
	"filter failures counted") {
	tref a = atom("z61a"), b = atom("z61b");
	// ENV⁺(e) binds the content-first of a, b first: three members filed
	// under it fail the filter on `rᵢ` ahead of the prover, filed under
	// the other alone.
	tref first = tau::subtree_less(a, b) ? a : b;
	tref second = first == a ? b : a;
	tref e = land({ a, b });
	tref prover = land({ lor({ second, atom("z61y1") }),
		lor({ second, atom("z61y2") }) });
	trefs ms;
	for (const char* i : { "0", "1", "2" })
		ms.push_back(land({ lor({ first, atom((std::string("z61x") + i)
			.c_str()) }), atom((std::string("z61r") + i).c_str()) }));
	trefs absorbed = ms;
	absorbed.push_back(prover);
	ms.insert(ms.end(), { e, prover });
	{
		occ_limit_guard limit(3);
		CHECK(same(lor(ms), chain(ms)));
	}
	{
		occ_limit_guard limit(4);
		CHECK(same(lor(ms), chain(absorbed)));
	}
}

TEST_CASE("J62: ENTAILMENT leaves a pair of one group alone") {
	tref a = atom("z62a"), b = atom("z62b"), z = atom("z62z");
	tref e = land({ a, b });
	tref d = land({ lor({ a, atom("z62x") }), lor({ b, atom("z62y") }) });
	joins_to({ e, d, z }, chain({ d, z }));
	tref cl = chain({ e, d });
	ap::set_closed_join<node_t>(cl);
	CHECK(same(lor({ cl, z }), chain({ e, d, z })));
	CHECK(same(lor({ z, cl }), chain({ e, d, z })));
}

TEST_CASE("J62b: a closed chain inside an operand's spine is one group") {
	// J62's pair as a link of the operand: TO_NNF re-emits each link of a
	// left-nested chain, which reaches the join as `closed prefix ∨ m`.
	tref a = atom("z62ba"), b = atom("z62bb");
	tref z = atom("z62bz"), w = atom("z62bw");
	tref e = land({ a, b });
	tref d = land({ lor({ a, atom("z62bx") }), lor({ b, atom("z62by") }) });
	joins_to({ e, d, z }, chain({ d, z }));
	tref cl = chain({ e, d });
	ap::set_closed_join<node_t>(cl);
	const tref link = disj(cl, z);
	REQUIRE_FALSE(ap::is_closed_join<node_t>(link));
	CHECK(same(lor({ link }), chain({ e, d, z })));
	CHECK(same(lor({ disj(z, cl) }), chain({ e, d, z })));
	CHECK(same(lor({ disj(disj(cl, z), w) }), chain({ e, d, z, w })));
	CHECK(same(lor({ disj(w, disj(z, cl)) }), chain({ e, d, z, w })));
}

TEST_CASE("J63: ENTAILMENT and LOCAL ask one pair under two memos") {
	// ¬l ⊨ d, l ⊭ d: LOCAL on the conjunct l says T, ENTAILMENT of the
	// member l says no; l ∨ d is T by the LOCAL drop alone.
	for (const bool local_first : { true, false }) {
		const std::string pre = local_first ? "z63a" : "z63b";
		tref l = atom((pre + "l").c_str()), A = atom((pre + "A").c_str());
		tref d = land({ lor({ neg(l), atom((pre + "B").c_str()) }),
			lor({ neg(l), atom((pre + "C").c_str()) }) });
		tref le = land({ l, A });
		if (local_first) {
			CHECK(same(lor({ le, d }), chain({ A, d })));
			CHECK(is_T(lor({ l, d })));
		} else {
			CHECK(is_T(lor({ l, d })));
			CHECK(same(lor({ le, d }), chain({ A, d })));
		}
	}
}

TEST_CASE("J64: the exception modulo current parts keeps the pair's NEG") {
	tref c = atom("z64c"), s = atom("z64s"), r = atom("z64r");
	tref e = land({ c, s, r }), x = land({ s, neg(c) });
	const tref raw = chain({ e, x });
	const tref joined = lor({ e, x });
	CHECK(same(joined, chain({ land({ s, r }), x })));
	CHECK(same(ap::canonically_factored_neg<node_t>(raw),
		ap::canonically_factored_neg<node_t>(joined)));
}

TEST_CASE("J65: GUARD SHAPE walks at most absorb_occ_max excepted members") {
	// Every xᵢ = ¬c ∧ three of s₀..s₆ is excepted and a RESOLUTION prover
	// for c; the 33rd is past the walk.
	tref c = atom("z65c");
	const trefs S = atoms("z65s", 7);
	trefs xs;
	for (size_t i = 0; i < 7 && xs.size() < 33; ++i)
		for (size_t j = i + 1; j < 7 && xs.size() < 33; ++j)
			for (size_t k = j + 1; k < 7 && xs.size() < 33; ++k)
				xs.push_back(land({ neg(c), S[i], S[j], S[k] }));
	REQUIRE(xs.size() == 33);
	trefs ec = S;
	ec.push_back(c);
	tref e = land(ec);
	trefs ms = xs;
	ms.push_back(e);
	CHECK(same(lor(ms), chain(ms)));
	xs.pop_back();
	ms = xs;
	ms.push_back(e);
	trefs shrunk = xs;
	shrunk.push_back(land(S));
	CHECK(same(lor(ms), chain(shrunk)));
}

TEST_CASE("J66: the exception for a clause conjunct") {
	// ¬a ∧ ¬b ∧ s is the other half of the guard (a ∨ b) beside s: excepted.
	// It entails the prover, so both sit in one closed operand.
	tref a = atom("z66a"), b = atom("z66b"), s = atom("z66s");
	tref r = atom("z66r"), w = atom("z66w");
	tref e = land({ lor({ a, b }), s, r });
	tref d = land({ lor({ neg(a), atom("z66u") }),
		lor({ neg(b), atom("z66v") }) });
	tref x = land({ neg(a), neg(b), s });
	tref cl = chain({ x, d });
	ap::set_closed_join<node_t>(cl);
	CHECK(same(lor({ e, cl }), chain({ land({ s, r }), x, d })));
	// With w outside e it is not.
	tref y = land({ neg(a), neg(b), w });
	tref cy = chain({ y, d });
	ap::set_closed_join<node_t>(cy);
	CHECK(same(lor({ e, cy }), chain({ e, y, d })));
}

TEST_CASE("J67: two drops of one visit and the exception") {
	// e = c ∧ c₂ ∧ s ∧ r beside x = c̄ ∧ c₂ ∧ s and the prover ¬c₂, which
	// sits with x in one closed operand. c₂ dropped first leaves c without
	// its RESOLUTION prover x; c tried first finds x excepted while c₂
	// stands, and both go.
	bool c_first = false, c2_first = false;
	for (size_t i = 0; i < 16; ++i) {
		const std::string n = std::to_string(i);
		tref c = atom(("z67c" + n).c_str()), c2 = atom(("z67k" + n).c_str());
		tref s = atom("z67s"), r = atom("z67r");
		tref e = land({ c, c2, s, r }), x = land({ neg(c), c2, s });
		tref cl = chain({ x, neg(c2) });
		ap::set_closed_join<node_t>(cl);
		const bool cf = tau::subtree_less(c, c2);
		(cf ? c_first : c2_first) = true;
		tref want = chain({ cf ? land({ s, r }) : land({ c, s, r }), x,
			neg(c2) });
		CHECK(same(lor({ e, cl }), want));
	}
	CHECK(c_first);
	CHECK(c2_first);
}

TEST_CASE("J68: a member whose drop a MERGE released") {
	// x and x′ refuse the drop of c from e; their MERGE builds c̄ ∧ Q, which
	// the exception covers, over guard_size_max, so only the release
	// re-queues e.
	bool e_first = false;
	for (const char* name : { "z68a", "z68b", "z68c", "z68d", "z68e",
		"z68f", "z68g", "z68h" })
	{
		tref c = atom(name), s = atom("z68s"), m = atom("z68m");
		tref Q = big_or("z68q");
		tref e = land({ c, s, Q }), d = land({ s, neg(c) });
		tref x = land({ neg(c), Q, m }), x2 = land({ neg(c), Q, neg(m) });
		e_first = e_first || (tau::subtree_less(e, x)
			&& tau::subtree_less(e, x2));
		joins_to({ e, d, x, x2 },
			chain({ land({ s, Q }), land({ neg(c), Q }), d }));
	}
	CHECK(e_first);
}

TEST_CASE("J69: a member whose drop a SHRINK released") {
	// x refuses the drop of c from e until ¬m drops m from x.
	bool e_first = false;
	for (const char* name : { "z69a", "z69b", "z69c", "z69d", "z69e",
		"z69f", "z69g", "z69h" })
	{
		tref c = atom(name), s = atom("z69s"), m = atom("z69m");
		tref Q = big_or("z69q");
		tref e = land({ c, s, Q }), d = land({ s, neg(c) });
		tref x = land({ neg(c), Q, m });
		e_first = e_first || tau::subtree_less(e, x);
		joins_to({ e, d, x, neg(m) },
			chain({ land({ s, Q }), land({ neg(c), Q }), d, neg(m) }));
	}
	CHECK(e_first);
}

TEST_CASE("J70: dead candidates are erased, not counted") {
	// Each wᵢ = h ∧ qᵢ leaves by ENTAILMENT through dᵢ, filed under qᵢ
	// alone; then e = h ∧ g finds the prover behind the dead wᵢ under a
	// limit of one.
	occ_limit_guard limit(1);
	bool tested = false;
	for (const char* hn : { "z70h0", "z70h1", "z70h2", "z70h3", "z70h4",
		"z70h5", "z70h6", "z70h7" })
	{
		tref h = atom(hn), g = atom("z70g");
		tref e = land({ h, g });
		tref p = land({ lor({ h, atom("z70y1") }),
			lor({ h, atom("z70y2") }) });
		// Three qᵢ that put wᵢ's own list first and wᵢ ahead of p and e.
		trefs ws, ds;
		for (size_t i = 0; i < 64 && ws.size() < 3; ++i) {
			const std::string qn = std::string(hn) + "q" + std::to_string(i);
			tref q = atom(qn.c_str()), w = land({ h, q });
			if (!tau::subtree_less(q, h) || !tau::subtree_less(w, p)
				|| !tau::subtree_less(w, e)) continue;
			ws.push_back(w);
			ds.push_back(land({ lor({ q, atom((qn + "u").c_str()) }),
				lor({ q, atom((qn + "v").c_str()) }) }));
		}
		if (ws.size() < 3) continue;
		tested = true;
		trefs ms = ws, want = ds;
		ms.insert(ms.end(), ds.begin(), ds.end());
		ms.insert(ms.end(), { e, p });
		want.push_back(p);
		CHECK(same(lor(ms), chain(want)));
		break;
	}
	CHECK(tested);
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("J71: RESOLUTION and ENTAILMENT close a cell split by a bound") {
	// (c<2 ∧ a) ∨ (¬(c<2) ∧ c<5 ∧ a) = c<5 ∧ a, whichever is visited first:
	// RESOLUTION drops ¬(c<2), then ENTAILMENT removes c<2 ∧ a.
	tref lt2 = wff("c71:bv[8] < { 2 }:bv[8]");
	tref lt5 = wff("c71:bv[8] < { 5 }:bv[8]");
	bool d_first = false, e_first = false;
	for (const char* name : { "z71a", "z71b", "z71d", "z71e", "z71f",
		"z71g", "z71h", "z71i" })
	{
		tref a = atom(name);
		tref d = land({ lt2, a }), e = land({ neg(lt2), lt5, a });
		(tau::subtree_less(d, e) ? d_first : e_first) = true;
		joins_to({ d, e }, land({ lt5, a }));
	}
	CHECK(d_first);
	CHECK(e_first);
}

TEST_CASE("J72: ENTAILMENT through a bound, either member visited first") {
	tref lt2 = wff("c72:bv[8] < { 2 }:bv[8]");
	tref lt5 = wff("c72:bv[8] < { 5 }:bv[8]");
	bool d_first = false, e_first = false;
	for (const char* name : { "z72a", "z72b", "z72d", "z72e", "z72f",
		"z72g", "z72h", "z72i" })
	{
		tref a = atom(name);
		tref d = land({ lt2, a }), e = land({ lt5, a });
		(tau::subtree_less(d, e) ? d_first : e_first) = true;
		joins_to({ d, e }, e);
	}
	CHECK(d_first);
	CHECK(e_first);
}

TEST_CASE("J73: of two members entailing each other one stays") {
	tref eq0 = wff("c73:bv[8] = 0");
	tref lt1 = wff("c73:bv[8] < { 1 }:bv[8]");
	REQUIRE(is_child<node_t>(eq0, tau::bf_eq));
	REQUIRE(is_child<node_t>(lt1, tau::bf_lt));
	tref A = atom("z73A");
	tref e1 = land({ eq0, A }), e2 = land({ lt1, A });
	// The content-first is visited first and leaves.
	joins_to({ e1, e2 }, tau::subtree_less(e1, e2) ? e2 : e1);
}

TEST_CASE("J74: a member whose ENV⁺ crosses is F and leaves") {
	tref e = land({ wff("c74:bv[8] < { 2 }:bv[8]"),
		neg(wff("c74:bv[8] < { 5 }:bv[8]")), atom("z74A") });
	REQUIRE(member_count(e) == 3);
	tref z = land({ atom("z74x"), atom("z74y") });
	joins_to({ e, z }, z);
}

TEST_CASE("J75: RESOLUTION's prover within guard_size_max") {
	// (P ∧ t<5) ∨ (P ∧ ¬(t<3)) = P: ¬(t<5) ⊨ ¬(t<3).
	tref lt5 = wff("t75:bv[8] < { 5 }:bv[8]");
	tref lt3 = wff("t75:bv[8] < { 3 }:bv[8]");
	tref P = atom("z75P");
	joins_to({ land({ P, lt5 }), land({ P, neg(lt3) }) }, P);
	// Over the limit neither member is a candidate.
	tref Q = big_or("z75q");
	trefs wide{ land({ Q, lt5 }), land({ Q, neg(lt3) }) };
	REQUIRE(ap::formula_size<node_t>(wide[0]) > ap::guard_size_max);
	joins_to(wide, chain(wide));
}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("J76: an order atom whose constant sets no RANGE shrinks by its "
	"exact key") {
	// The hooks spell `<` over sbf and tau as lattice equations, so the
	// case takes a named point. Its value is open, so it is no constant the
	// atom could file its term under: the atom's handle is its exact key.
	tref lt = wff("x76:qlt < <:a76>:qlt");
	REQUIRE(is_child<node_t>(lt, tau::bf_lt));
	REQUIRE(tau::subtree_equals(formula_literal_handle<node_t>(lt),
		formula_literal_key<node_t>(lt).key));
	CHECK(ap::env_of<node_t>(lt).ranges.empty());
	tref A = atom("z76A");
	joins_to({ land({ neg(lt), A }), lt }, chain({ A, lt }));
}
#endif // TAU_PACK_HAS_BA_QLT

}
