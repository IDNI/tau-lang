// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/normalisers/simplify.h.
// Spec: anti_prenex.md §3 SIMPLIFY and "Equality propagation", §4 "What may
// touch a unit", §10, and TRY_WITNESS's pin match (§3).
//
// Everything here runs in the PLAIN regime — what phases 1, 2 and 5 pass —
// so no term is BDD-backed and the `X` guard is vacuous unless a case builds
// a block of its own.
//
// Two facts the cases are built around. An equation is SYMMETRIC: `y = a`
// pins `y` with witness `a` AND `a` with witness `y`, both strictly and with
// witnesses of the same size, so which one the match returns is the content
// order's business; a case that needs a direction uses an asymmetric equation
// (`y = a·b` pins only `y`). And a conjunction is handled in TWO STAGES — its
// X-free equations MATCHED in content order, then every equation REWRITTEN
// under the environment those matches leave behind, a pinning one from the form
// it was matched in and without its own pin — so the content order decides which
// pins exist, never which members they reach, and a pinning conjunct comes back
// rewritten by every pin but its own.

#include <cstdint>
#include <functional>
#include <vector>

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/normalisers/simplify.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref bvar(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
}
tref fvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}

tref eq(tref l, tref r)   { return tau::build_bf_eq(l, r); }
tref eq0(tref t)          { return tau::build_bf_eq_0(t); }
tref neg(tref n)          { return tau::build_wff_neg(n); }
tref conj(tref l, tref r) { return tau::build_wff_and(l, r); }
tref disj(tref l, tref r) { return tau::build_wff_or(l, r); }

tref land(tref l, tref r) { return tau::build_bf_and(l, r); }
tref lor(tref l, tref r)  { return tau::build_bf_or(l, r); }
tref lneg(tref t)         { return tau::build_bf_neg(t); }
tref lxor(tref l, tref r) { return tau::build_bf_xor(l, r); }

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

trefs members(tref n) { return ap::members<node_t>(n); }

tref simp(tref n) { return ap::simplify<node_t>(n); }

/// Does `y` still occur free anywhere in `n`?
bool holds_var(tref n, const char* name) {
	return ap::fv_meets<node_t>(n, ap::block{ fvar(name) });
}

/// The same for a PARSED formula, whose variables are not the ones `fvar`
/// builds: the variable is parsed the way the formula was.
bool holds_parsed_var(tref n, const char* name) {
	const tref v = tau::trim(tau::get(name, parse_bf()).value_or(nullptr));
	return ap::fv_meets<node_t>(n, ap::block{ v });
}

/// Invariant 4 over a whole formula: no fused negated atom anywhere.
bool no_fused_atoms(tref n) {
	bool clean = true;
	auto check = [&clean](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::bf_neq) || t.is(tau::bf_nlt) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_gt) || t.is(tau::bf_gteq)
			|| t.is(tau::bf_ngt) || t.is(tau::bf_ngteq))
				return clean = false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return clean;
}

/// The member of `n` that is not content-equal to `skip`, or null.
tref other_member(tref n, tref skip) {
	for (tref m : members(n)) if (!same(m, skip)) return m;
	return nullptr;
}

/// Do @p a and @p b hold for the same values `0` and `1` of @p names, which
/// are all their free variables? One term that is `0` where another is
/// decides equations between Boolean terms in every algebra.
bool same_on_bits(tref a, tref b, const std::vector<const char*>& names) {
	for (size_t bits = 0; bits < size_t{ 1 } << names.size(); ++bits) {
		subtree_map<node_t, tref> values;
		for (size_t i = 0; i < names.size(); ++i)
			values.emplace(bvar(names[i]), bits >> i & 1
				? tau::_1(tau_type_id<node_t>())
				: tau::_0(tau_type_id<node_t>()));
		const tref va = simp(tau::get(a).substitute(values)),
			vb = simp(tau::get(b).substitute(values));
		REQUIRE((tau::get(va).equals_T() || tau::get(va).equals_F()));
		REQUIRE((tau::get(vb).equals_T() || tau::get(vb).equals_F()));
		if (!same(va, vb)) return false;
	}
	return true;
}

/// `propagate_growth` for the scope of one case, restored on the way out.
struct growth_guard {
	const size_t saved = ap::propagate_growth;
	explicit growth_guard(size_t v) { ap::propagate_growth = v; }
	~growth_guard() { ap::propagate_growth = saved; }
};

/// `pin_width_max` for the scope of one case, restored on the way out.
struct width_max_guard {
	const size_t saved = ap::pin_width_max;
	explicit width_max_guard(size_t v) { ap::pin_width_max = v; }
	~width_max_guard() { ap::pin_width_max = saved; }
};

} // namespace

TEST_SUITE("anti_prenex/normalisers/simplify") {

// --- find_strict_pin --------------------------------------------------------------

TEST_CASE("S1: the spelled pin is strict, with the other side as witness") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b");
	// `y = a·b` pins ONLY `y`: cofactoring by `a` leaves `y ∪ b`, whose
	// union with `y·b′ ∪ y′·b` is not 1.
	auto p = ap::find_strict_pin<node_t>(eq(y, land(a, b)), ap::block{});
	REQUIRE(p.has_value());
	CHECK(same(p->var, fvar("y")));
	CHECK(p->strict);
	CHECK(same(p->witness, land(a, b)));
	// The zero-normalised spelling of the same equation pins alike: the
	// match reads `TERM_OF`, which is `l + r` either way.
	auto q = ap::find_strict_pin<node_t>(eq0(lxor(y, land(a, b))),
		ap::block{});
	REQUIRE(q.has_value());
	CHECK(same(q->var, fvar("y")));
	CHECK(q->strict);
	CHECK(same(q->witness, land(a, b)));
	// `y = a` pins BOTH variables, each strictly and each with a witness
	// of size one, so the match takes whichever comes first in content
	// order — the spec's tie-break does not separate them.
	auto sym = ap::find_strict_pin<node_t>(eq(y, a), ap::block{});
	REQUIRE(sym.has_value());
	CHECK(sym->strict);
	CHECK((same(sym->var, fvar("y")) || same(sym->var, fvar("a"))));
	CHECK(same(sym->witness, same(sym->var, fvar("y")) ? a : y));
}

TEST_CASE("S2: a weak pin keeps its residual, and propagation takes none") {
	tref y = bvar("y"), t = bvar("t"), c = bvar("c"), d = bvar("d");
	const tref G = land(c, d);
	// `(y + t) ∪ G = 0`, the shape the squeeze produces (§3): the
	// cofactors of `y` are `t ∪ G` and `t′ ∪ G`, complementary only where
	// `G = 0`, so the pin is WEAK with witness `t·G′` and residual `G`.
	// `G` is a product here so that no variable of it pins on its own.
	const tref atom = eq0(lor(lxor(y, t), G));
	auto p = ap::find_pin_for<node_t>(atom, fvar("y"));
	REQUIRE(p.has_value());
	CHECK(!p->strict);
	CHECK(same(p->witness, ap::simplify_term<node_t>(land(t, lneg(G)))));
	// Propagation's match admits strict pins only, and the atom has none.
	CHECK(!ap::find_strict_pin<node_t>(atom, ap::block{}).has_value());
	// A variable of the residue pins too when it is alone in it: `G = g`
	// gives `g` the witness `0`, weakly all the same.
	tref g = bvar("g");
	const tref atom2 = eq0(lor(lxor(y, t), g));
	auto q = ap::find_pin_for<node_t>(atom2, fvar("g"));
	REQUIRE(q.has_value());
	CHECK(!q->strict);
	CHECK(tau::get(q->witness).equals_0());
	CHECK(!ap::find_strict_pin<node_t>(atom2, ap::block{}).has_value());
}

TEST_CASE("S3: what does not pin") {
	tref y = bvar("y"), a = bvar("a");
	// `y·a = 0` leaves the cofactors `0` and `a`, whose union is not 1.
	CHECK(!ap::find_strict_pin<node_t>(eq0(land(y, a)),
		ap::block{}).has_value());
	// An equation under `¬` pins nothing.
	CHECK(!ap::find_strict_pin<node_t>(neg(eq(y, a)),
		ap::block{}).has_value());
	// Neither does anything that is not a positive equation.
	CHECK(!ap::find_strict_pin<node_t>(conj(eq(y, a), eq0(a)),
		ap::block{}).has_value());
	// An atom meeting `X` is `TRY_WITNESS`'s business, not propagation's:
	// the whole atom is refused, whichever side the block variable is on.
	CHECK(!ap::find_strict_pin<node_t>(eq(y, a),
		ap::block{ fvar("y") }).has_value());
	CHECK(!ap::find_strict_pin<node_t>(eq(y, a),
		ap::block{ fvar("a") }).has_value());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S3b: a variable inside a cast pins nothing") {
	// The cast's operand is of another type, a leaf no cofactor enters
	// (§1 leaf hazard): `(bv[2]) c = d` says nothing of `c`'s third bit.
	auto typed = [](const char* src) {
		auto rr = get_nso_rr(src);
		REQUIRE(rr.has_value());
		return rr.value().main->get();
	};
	// The two variables differ in type: `c` is the bv[3] one.
	auto var = [](tref atom, size_t width) {
		for (tref v : get_free_vars<node_t>(atom))
			if (tau::get(v).get_ba_type() == bv_type_id<node_t>(width))
				return v;
		FAIL("no such variable");
		return tref{};
	};
	const tref atom = typed("(bv[2]) c:bv[3] = d:bv[2].");
	CHECK(!ap::find_pin_for<node_t>(atom, var(atom, 3)).has_value());
	// The other side's variable is at a Boolean position and pins.
	const auto p = ap::find_pin_for<node_t>(atom, var(atom, 2));
	REQUIRE(p.has_value());
	CHECK(p->strict);
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("S4: the match takes a strict pin and refuses a weak one") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b"), g = bvar("g");
	// `(y + a·b) ∪ g = 0` pins `y` weakly (residual `g`), and nothing
	// strictly, so the match returns no pin.
	const tref weak = eq0(lor(lxor(y, land(a, b)), g));
	auto wp = ap::find_pin_for<node_t>(weak, fvar("y"));
	REQUIRE(wp.has_value());
	CHECK(!wp->strict);
	CHECK(!ap::find_strict_pin<node_t>(weak, ap::block{}).has_value());
	// With the residual gone the same shape is strict.
	auto strict = ap::find_strict_pin<node_t>(eq0(lxor(y, land(a, b))),
		ap::block{});
	REQUIRE(strict.has_value());
	CHECK(strict->strict);
	CHECK(same(strict->var, fvar("y")));
}

// --- propagation --------------------------------------------------------------------

TEST_CASE("S5: the spec's example — the pin folds `x·y ∪ x′·t` to `t`") {
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = land(a, b);            // the witness, `a·b`
	tref pinning = eq(y, t);
	tref target = eq0(lor(land(x, y), land(lneg(x), t)));
	// As a NON-equation member — here the disjunct of a two-member
	// disjunction — the target is rewritten under the whole environment.
	tref phi = conj(pinning, disj(target, eq0(bvar("c"))));
	tref got = simp(phi);
	INFO("simplified: ", tau::get(got).to_str());
	// The target becomes `x·ab ∪ x′·ab = 0`, whose cofactor check on `x`
	// leaves `ab = 0`.
	CHECK(matches_tree_mod_and_or(got,
		conj(pinning, disj(eq0(t), eq0(bvar("c"))))));
	CHECK(no_fused_atoms(got));
	// `y` is gone from everything but the pinning conjunct, and the
	// rewritten atom's term folded to the witness.
	tref rest = other_member(got, pinning);
	REQUIRE(rest != nullptr);
	CHECK(!holds_var(rest, "y"));
	bool folded = false;
	for (tref m : members(rest))
		if (ap::is_literal<node_t>(m)
			&& is_child<node_t>(m, tau::bf_eq)
			&& same(ap::term_of<node_t>(m), t)) folded = true;
	CHECK(folded);
}

TEST_CASE("S5b: an EQUATION sibling is rewritten too, whatever the content "
	"order") {
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = land(a, b);
	tref pinning = eq(y, t);
	tref target = eq0(lor(land(x, y), land(lneg(x), t)));
	tref phi = conj(pinning, target);
	tref got = simp(phi);
	INFO("two equations: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(pinning, eq0(t))));
	// The frame matches its pins first and rewrites every equation member
	// afterwards, so which of the two atoms sorts first decides nothing
	// here: the target folds either way.
	tref rest = other_member(got, pinning);
	REQUIRE(rest != nullptr);
	CHECK(!holds_var(rest, "y"));
	CHECK(same(ap::term_of<node_t>(rest), t));
	// The pinning conjunct is still there, as written.
	bool kept = false;
	for (tref m : members(got)) if (same(m, pinning)) kept = true;
	CHECK(kept);
}

TEST_CASE("S6: propagation reaches a disjunctive sibling and a binder body") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b"), c = bvar("c");
	const tref t = land(a, b);
	tref pinning = eq(y, t);
	// Into every member of a disjunction.
	tref phi = conj(pinning, disj(eq0(y), eq0(lor(y, c))));
	tref got = simp(phi);
	CHECK(matches_tree_mod_and_or(got,
		conj(pinning, disj(eq0(t), eq0(lor(t, c))))));
	tref rest = other_member(got, pinning);
	REQUIRE(rest != nullptr);
	CHECK(!holds_var(rest, "y"));
	// Into a binder body (§4: SIMPLIFY descends into a unit).
	tref under = conj(pinning,
		tau::build_wff_ex(fvar("z"), eq0(lor(y, bvar("z"))), false));
	tref got2 = simp(under);
	tref body = other_member(got2, pinning);
	REQUIRE(body != nullptr);
	CHECK(is_child<node_t>(body, tau::wff_ex));
	CHECK(!holds_var(body, "y"));
	CHECK(matches_tree_mod_and_or(got2, conj(pinning, tau::build_wff_ex(
		fvar("z"), eq0(lor(t, bvar("z"))), false))));
}

TEST_CASE("S7: a pin is suspended under a binder that captures it") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = land(a, b);
	tref pinning = eq(y, t);
	// A binder over the pin's own variable: the body's `y` is that
	// binder's, not the pin's, so nothing is rewritten there.
	tref inner = tau::build_wff_ex(fvar("y"), eq0(lor(y, bvar("c"))), false);
	tref got = simp(conj(pinning, inner));
	tref body = other_member(got, pinning);
	REQUIRE(body != nullptr);
	CHECK(same(body, inner));
	CHECK(matches_tree_mod_and_or(got, conj(pinning, inner)));
	// A binder over a variable of the WITNESS: substituting would capture
	// it, so the pin is suspended there too.
	tref inner2 = tau::build_wff_ex(fvar("a"), eq0(lor(y, bvar("c"))), false);
	tref got2 = simp(conj(pinning, inner2));
	tref body2 = other_member(got2, pinning);
	REQUIRE(body2 != nullptr);
	CHECK(same(body2, inner2));
	// and it is back in force after the binder closes: the sibling beside
	// the binder — a non-equation member, so the whole environment reaches
	// it — is rewritten.
	tref sibling = disj(eq0(lor(y, bvar("d"))), eq0(bvar("e")));
	tref mixed = conj(pinning, conj(inner2, sibling));
	tref got3 = simp(mixed);
	INFO("mixed: ", tau::get(got3).to_str());
	bool outside_rewritten = true;
	for (tref m : members(got3))
		if (!same(m, pinning) && !same(m, inner2) && holds_var(m, "y"))
			outside_rewritten = false;
	CHECK(outside_rewritten);
	CHECK(matches_tree_mod_and_or(got3, conj(pinning, conj(inner2,
		disj(eq0(lor(t, bvar("d"))), eq0(bvar("e")))))));
}

TEST_CASE("S8: pins chain within one pass") {
	tref y = bvar("y"), z = bvar("z"), a = bvar("a"), b = bvar("b"),
		c = bvar("c");
	const tref t = land(a, b);
	// `y = a·b ∧ z = y·c ∧ ψ(z)`: `z`'s witness is rewritten by `y`'s pin
	// — on insert if `y` came first, in stage 2 otherwise — so the second
	// equation comes back as `z = a·b·c` and ψ mentions neither variable.
	// Whichever equation sorts first, the outcome is the same.
	tref p1 = eq(y, t), p2 = eq(z, land(y, c));
	tref psi = disj(eq0(lor(z, bvar("d"))), eq0(bvar("e")));
	tref phi = conj(p1, conj(p2, psi));
	tref got = simp(phi);
	INFO("chained: ", tau::get(got).to_str());
	const tref abc = land(t, c);
	CHECK(matches_tree_mod_and_or(got, conj(p1, conj(eq(z, abc),
		disj(eq0(lor(abc, bvar("d"))), eq0(bvar("e")))))));
	CHECK(no_fused_atoms(got));
	for (tref m : members(got))
		if (!is_child<node_t>(m, tau::bf_eq)) {
			CHECK(!holds_var(m, "z"));
			CHECK(!holds_var(m, "y"));
		}
	// The chained equation itself: `z = (a·b)·c`, the form the normalised
	// environment holds for `z`.
	const tref expected = ap::simplify_atom<node_t>(
		eq(z, land(t, c)), ap::regime::plain);
	bool chained = false;
	for (tref m : members(got)) if (same(m, expected)) chained = true;
	CHECK(chained);
}

TEST_CASE("S8b: a pinning conjunct is never rewritten by its OWN pin") {
	tref y = bvar("y"), t = bvar("t"), a = bvar("a"), b = bvar("b"),
		c = bvar("c"), d = bvar("d");
	tref psi = disj(eq0(lor(y, c)), eq0(d));
	// STRICT: its own pin would rewrite `y = a·b` into its residual
	// `p = 0`, which folds to `T` — the constraint on `y` would simply be
	// gone. It stays as written.
	tref strict = eq(y, land(a, b));
	tref got = simp(conj(strict, psi));
	INFO("strict: ", tau::get(got).to_str());
	bool kept = false;
	for (tref m : members(got)) if (same(m, strict)) kept = true;
	CHECK(kept);
	CHECK(matches_tree_mod_and_or(got,
		conj(strict, disj(eq0(lor(land(a, b), c)), eq0(d)))));
	// WEAK: no pin for propagation, so the conjunct stays as written with
	// its residual `c·d = 0`, and `ψ` keeps `y`.
	tref weak = eq0(lor(lxor(y, t), land(c, d)));
	tref got2 = simp(conj(weak, psi));
	INFO("weak: ", tau::get(got2).to_str());
	bool kept2 = false;
	for (tref m : members(got2)) if (same(m, weak)) kept2 = true;
	CHECK(kept2);
	CHECK(holds_var(other_member(got2, weak), "y"));
	CHECK(matches_tree_mod_and_or(got2, conj(weak, psi)));
}

TEST_CASE("S8c: a pinning conjunct IS rewritten by every other pin") {
	tref y = bvar("y"), z = bvar("z"), a = bvar("a"), b = bvar("b"),
		c = bvar("c");
	tref p1 = eq(y, land(a, b)), p2 = eq(z, land(y, c));
	tref phi = conj(p1, p2);
	tref got = simp(phi);
	INFO("pair: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(p1, eq(z, land(land(a, b), c)))));
	// `y`'s conjunct is untouched by its own pin; `z`'s carries `y`'s
	// witness, which is the same form the environment holds for `z`.
	const tref expected = ap::simplify_atom<node_t>(
		eq(z, land(land(a, b), c)), ap::regime::plain);
	bool kept_y = false, rewritten_z = false;
	for (tref m : members(got)) {
		if (same(m, p1)) kept_y = true;
		if (same(m, expected)) rewritten_z = true;
	}
	CHECK(kept_y);
	CHECK(rewritten_z);
	CHECK(!holds_var(other_member(got, p1), "y"));
}

TEST_CASE("S8d: an admission that re-normalises a range reaches its conjunct") {
	tref w = bvar("w"), z = bvar("z"), a = bvar("a"), b = bvar("b"),
		g = bvar("g");
	// The first match admits `z ↦ w·g`, a range that mentions `w`; the
	// second admits `w ↦ a·b` and so REWRITES that range to `(a·b)·g`.
	// Nothing joins after the second leaf, whose stage-1 form is final; the
	// first is rewritten by the pin that joined after its own. The names put
	// the chained equation
	// first in the content order, which is a function of content alone
	// (§1), so the REQUIRE below is a fact about these two atoms.
	tref first_eq = eq(z, land(w, g));
	tref second_eq = eq(w, land(a, b));
	REQUIRE(tau::subtree_less(first_eq, second_eq));
	tref phi = conj(second_eq, first_eq);
	tref got = simp(phi);
	INFO("corner: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got,
		conj(second_eq, eq(z, land(land(a, b), g)))));
	// Both equations come out fully folded: `z`'s by every pin but its
	// own, `y`'s untouched by its own.
	const tref folded_z = ap::simplify_atom<node_t>(
		eq(z, land(land(a, b), g)), ap::regime::plain);
	bool kept_w = false, folded = false;
	for (tref m : members(got)) {
		if (same(m, second_eq)) kept_w = true;
		if (same(m, folded_z)) folded = true;
	}
	CHECK(kept_w);
	CHECK(folded);
	CHECK(!holds_var(folded_z, "w"));
}

TEST_CASE("S8h: a conjunct whose pin nothing else reads takes a later pin") {
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), d = bvar("d"),
		e = bvar("e"), g = bvar("g"), y = bvar("y"), v = bvar("v");
	// `y = a·b` pins `y`, which no range and no other equation reads. The
	// ring sum pins `a`, its one variable that stands alone; it defines
	// nothing, so the content order alone puts it second.
	const tref def = eq(y, land(a, b)),
		sum = eq(lxor(a, land(c, d)), land(e, g));
	REQUIRE(tau::subtree_less(def, sum));
	const tref w = lxor(land(c, d), land(e, g));
	const tref got = simp(conj(conj(def, sum),
		disj(eq0(lor(y, v)), eq0(lor(a, v)))));
	INFO("got: ", tau::get(got).to_str());
	auto atom = [](tref n) {
		return ap::simplify_atom<node_t>(n, ap::regime::plain); };
	CHECK(matches_tree_mod_and_or(got, conj(conj(atom(eq(y, land(w, b))), sum),
		disj(atom(eq0(lor(land(w, b), v))), atom(eq0(lor(w, v)))))));
}

TEST_CASE("S8i: a pin refused for the range of another reaches no conjunct") {
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), d = bvar("d"),
		e = bvar("e"), g = bvar("g"), y = bvar("y"), v = bvar("v"),
		z = bvar("z");
	const tref def = eq(y, land(a, b)),
		sum = eq(lxor(a, land(c, d)), land(e, g)),
		last = eq(z, land(c, g));
	REQUIRE(tau::subtree_less(def, sum));
	REQUIRE(tau::subtree_less(def, last));
	const tref w = lxor(land(c, d), land(e, g));
	auto size = [](tref n) { return ap::mem_size<node_t>(n); };
	// The witness of `a` stays within its own equation, the range `a·b` it
	// would rewrite grows past `y`'s.
	const growth_guard cap(1);
	REQUIRE(size(w) <= size(ap::term_of<node_t>(sum)));
	REQUIRE(size(land(w, b)) > size(ap::term_of<node_t>(def)));
	const tref alone = simp(conj(sum, disj(eq0(lor(a, v)), eq0(b))));
	INFO("alone: ", tau::get(alone).to_str());
	REQUIRE(!holds_var(other_member(alone, sum), "a"));
	// Refused, `a` stands in the siblings and in the conjunct `y = a·b`.
	const tref got = simp(conj(conj(def, conj(sum, last)),
		disj(eq0(lor(y, v)), eq0(lor(a, v)))));
	INFO("got: ", tau::get(got).to_str());
	auto atom = [](tref n) {
		return ap::simplify_atom<node_t>(n, ap::regime::plain); };
	CHECK(matches_tree_mod_and_or(got,
		conj(conj(def, conj(sum, last)),
			disj(atom(eq0(lor(land(a, b), v))), eq0(lor(a, v))))));
}

TEST_CASE("S8j: a conjunct whose pin rewrote an outer range is read under the "
	"range as it was") {
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), d = bvar("d"),
		g = bvar("g"), t = bvar("t"), v = bvar("v"), y = bvar("y"),
		z = bvar("z");
	// The outer `z = y·c` makes the inner equation `y = a·d`, whose pin turns
	// the range of `z` into `a·d·c`. Read under that one the equation holds
	// for either value of `y` where `a·d·c` is 1.
	const tref outer = eq(z, land(y, c)),
		inner = eq(lxor(y, land(z, lneg(y))), land(a, d)),
		last = eq(t, land(g, b));
	const tref got = simp(conj(outer, disj(eq0(v), conj(inner, last))));
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(outer,
		disj(eq0(v), conj(eq(y, land(a, d)), last)))));
}

TEST_CASE("S8e: the same equation at two positions of one chain") {
	tref y = bvar("y"), t = bvar("t"), z = bvar("z"), a = bvar("a"),
		b = bvar("b"), c = bvar("c"), d = bvar("d");
	const tref sibling = eq0(lor(y, z));
	// The input is not deduplicated, so the same equation may stand at two
	// positions of one chain. Each position is a member of its own — it
	// carries its own right sibling — and the frame matches and rewrites
	// it as such: one of them admits the pin and keeps its form, the other
	// is rewritten by it.
	const tref strict = eq(y, land(a, b));
	const tref phi = conj(conj(strict, sibling), strict);
	REQUIRE(members(phi).size() == 3);
	const tref got = simp(phi);
	INFO("strict twice: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(strict, eq0(lor(land(a, b), z)))));
	CHECK(no_fused_atoms(got));
	// A strict pin rewrites the second copy to `T`, which drops out, so
	// the equation is left once and `y` is gone from the sibling.
	bool kept = false;
	for (tref m : members(got)) if (same(m, strict)) kept = true;
	CHECK(kept);
	CHECK(members(got).size() == 2);
	CHECK(!holds_var(other_member(got, strict), "y"));
	// A WEAK pin is no pin for propagation, so neither position rewrites
	// the other, and the sweep folds the second copy against the first.
	// The third member is no candidate — an equation under `¬` pins
	// nothing — and stays as written.
	const tref weak = eq0(lor(lxor(y, t), land(c, d)));
	const tref opaque = neg(eq0(bvar("g")));
	const tref phi2 = conj(conj(weak, opaque), weak);
	const tref got2 = simp(phi2);
	INFO("weak twice: ", tau::get(got2).to_str());
	CHECK(matches_tree_mod_and_or(got2, conj(weak, opaque)));
	CHECK(no_fused_atoms(got2));
	CHECK(members(got2).size() == 2);
	bool kept2 = false, kept_opaque = false;
	for (tref m : members(got2)) {
		if (same(m, weak)) kept2 = true;
		if (same(m, opaque)) kept_opaque = true;
	}
	CHECK(kept2);
	CHECK(kept_opaque);
}

TEST_CASE("S8f: a weak pin never takes the variable of a strict one") {
	tref a = bvar("a"), k = bvar("k"), u = bvar("u");
	// `u ↦ 0` turns the first conjunct into `1 = 0`, so the conjunction is
	// `F`. The first conjunct pins `u` too, but only weakly, with witness
	// `(a·k)′`; matched first, it would rewrite `u = 0` into an atom that
	// pins `u` no more, and the conjunction would stay two atoms.
	const tref weak = eq0(lor(land(a, lor(k, lneg(u))),
		land(lneg(a), lneg(u))));
	const tref strict = eq0(u);
	// The names put the weak conjunct first in the content order.
	REQUIRE(tau::subtree_less(weak, strict));
	const tref phi = conj(weak, strict);
	const tref got = simp(phi);
	INFO("got: ", tau::get(got).to_str());
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("S8g: admitting weak pins folds what only a weak pin decides") {
	tref y0 = bvar("y0"), y1 = bvar("y1");
	// `y0 ∪ y1′ = 0` pins both variables, each weakly: `y0` with witness
	// `0`, `y1` with `y0′`. Admitted, `y0 ↦ 0` turns `y0·y1 ≠ 0` into
	// `0 ≠ 0`, so the conjunction is `F`; strict pins alone leave it open.
	const tref phi = conj(conj(eq0(lor(y0, lneg(y1))), neg(eq0(y1))),
		neg(eq0(land(y0, y1))));
	REQUIRE(!ap::find_strict_pin<node_t>(eq0(lor(y0, lneg(y1))),
		ap::block{}).has_value());
	const std::optional<ap::pin<node_t>> weak = ap::find_weak_pin<node_t>(
		eq0(lor(y0, lneg(y1))), ap::block{});
	REQUIRE(weak.has_value());
	CHECK(same(weak->var, fvar("y0")));
	CHECK(!tau::get(simp(phi)).equals_F());
	const tref got = ap::simplify<node_t>(phi, ap::regime::plain, {}, false,
		ap::pin_admission::weak_too);
	INFO("got: ", tau::get(got).to_str());
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("S9: the cap refuses a pin") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b"), c = bvar("c");
	tref pinning = eq(y, lor(lor(a, b), c));
	tref phi = conj(pinning, disj(eq0(lor(y, bvar("d"))), eq0(bvar("e"))));
	{
		// With no room at all no pin is admitted and the sibling is
		// left as written — precision, never soundness.
		growth_guard cap(0);
		tref got = ap::simplify<node_t>(phi);
		tref rest = other_member(got, pinning);
		REQUIRE(rest != nullptr);
		CHECK(holds_var(rest, "y"));
		CHECK(matches_tree_mod_and_or(got, phi));
	}
	// Restored, the same formula propagates.
	CHECK(ap::propagate_growth == 4);
	tref got = simp(phi);
	tref rest = other_member(got, pinning);
	REQUIRE(rest != nullptr);
	CHECK(!holds_var(rest, "y"));
}

TEST_CASE("S9d: the cap measures each range against its own equation") {
	tref y = bvar("y"), z = bvar("z"), c = bvar("c"), d = bvar("d"),
		e = bvar("e");
	tref big = bvar("a1");
	for (const char* v : { "a2", "a3", "a4", "a5", "a6", "a7", "a8", "a9",
		"a10", "a11" }) big = land(big, bvar(v));
	// The outer `z ↦ y·c` is in force where the inner `y = big` would join
	// and rewrite its range to `big·c`: past four times `z`'s own equation,
	// though within four times the two equations together.
	const tref outer = eq(z, land(y, c)), inner = eq(y, big);
	const size_t own_z = ap::mem_size<node_t>(ap::term_of<node_t>(outer));
	const size_t own_y = ap::mem_size<node_t>(ap::term_of<node_t>(inner));
	const size_t chained = ap::mem_size<node_t>(
		ap::simplify_term<node_t>(land(big, c)));
	REQUIRE(chained > 4 * own_z);
	REQUIRE(ap::mem_size<node_t>(big) + chained <= 4 * (own_z + own_y));
	const tref phi = conj(outer, disj(conj(inner, eq0(lor(z, d))), eq0(e)));
	auto inner_rest = [&](tref w) {
		return ap::simplify_atom<node_t>(eq0(lor(w, d)));
	};
	{
		// Refused, `y` stays unpinned and the sibling reads `z` as `y·c`.
		const tref got = simp(phi);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, conj(outer, disj(conj(inner,
			inner_rest(land(y, c))), eq0(e)))));
	}
	// With room for `big·c` the pin joins and the sibling loses `y`.
	growth_guard cap(6);
	const tref got = simp(phi);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(outer, disj(conj(inner,
		inner_rest(land(big, c))), eq0(e)))));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S9a: an atom the width guard refuses is kept as it stands") {
	const tref phi = parse_wff_or_fail("y:bv[8] = a:bv[8] + b:bv[8] "
		"&& q:bv[8] = y:bv[8] + c:bv[8] + d:bv[8]");
	// Some member still mentions both variables?
	auto keeps_y_in_q = [](tref n) {
		for (tref m : members(n))
			if (holds_parsed_var(m, "y:bv[8]")
				&& holds_parsed_var(m, "q:bv[8]")) return true;
		return false;
	};
	{
		// `y ← a + b` would widen `q = y + c + d` from 4 to 5, past the
		// budget: the atom stays, and it pins nothing.
		width_max_guard budget(4);
		const tref got = simp(phi);
		CHECK(keeps_y_in_q(got));
		CHECK(matches_tree_mod_and_or(got, phi));
	}
	width_max_guard budget(5);
	const tref got = simp(phi);
	CHECK(!keeps_y_in_q(got));
	CHECK(matches_tree_mod_and_or(got, conj(
		parse_wff_or_fail("y:bv[8] = a:bv[8] + b:bv[8]"),
		eq(parse_bf_or_fail("q:bv[8]"), sum_in_content_order({
			"a:bv[8]", "b:bv[8]", "c:bv[8]", "d:bv[8]" })))));
}

TEST_CASE("S9b: a pin whose rewrite is refused is not admitted") {
	const tref phi = parse_wff_or_fail("y:bv[8] = a:bv[8] + z:bv[8] "
		"&& z:bv[8] = c:bv[8] + d:bv[8] + e:bv[8]");
	auto keeps_z_in_y = [](tref n) {
		for (tref m : members(n))
			if (holds_parsed_var(m, "y:bv[8]")
				&& holds_parsed_var(m, "z:bv[8]")) return true;
		return false;
	};
	{
		// Whichever conjunct is matched first, `z ← c + d + e` may not
		// widen `y`'s from 3 to 5: neither as the candidate's
		// rewrite nor as the rewrite of the range `a + z` in force.
		width_max_guard budget(4);
		const tref got = simp(phi);
		CHECK(keeps_z_in_y(got));
		CHECK(matches_tree_mod_and_or(got, phi));
	}
	width_max_guard budget(5);
	const tref got = simp(phi);
	CHECK(!keeps_z_in_y(got));
	CHECK(matches_tree_mod_and_or(got, conj(
		eq(parse_bf_or_fail("y:bv[8]"), sum_in_content_order({
			"a:bv[8]", "c:bv[8]", "d:bv[8]", "e:bv[8]" })),
		parse_wff_or_fail("z:bv[8] = c:bv[8] + d:bv[8] + e:bv[8]"))));
}

TEST_CASE("S9c: a non-affine pin leaves every other atom as it stands") {
	width_max_guard budget(8);
	const tref phi = parse_wff_or_fail("y:bv[8] = min(a:bv[8], b:bv[8]) "
		"&& q:bv[8] = y:bv[8] + c:bv[8]");
	const tref got = simp(phi);
	auto is = [](size_t nt) {
		return [nt](tref m) { return tau::get(m).is(nt); }; };
	bool keeps_y_in_q = false;
	for (tref m : members(got)) {
		CHECK(!(tau::get(m).find_top(is(tau::bf_min))
			&& tau::get(m).find_top(is(tau::bf_add))));
		keeps_y_in_q = keeps_y_in_q || (holds_parsed_var(m, "y:bv[8]")
			&& holds_parsed_var(m, "q:bv[8]"));
	}
	CHECK(keeps_y_in_q);
	CHECK(matches_tree_mod_and_or(got, phi));
}
#endif // TAU_PACK_HAS_BA_BV

// --- the sweep half -------------------------------------------------------------------

TEST_CASE("S10: the sweep folds, and keeps every negation spelled") {
	tref x = bvar("x"), y = bvar("y");
	// A contradiction and a tautology, both through the sweep.
	CHECK(tau::get(simp(conj(eq0(x), neg(eq0(x))))).equals_F());
	CHECK(tau::get(simp(disj(eq0(x), neg(eq0(x))))).equals_T());
	// `¬(x = 0)` stays spelled: no `!=` is introduced anywhere.
	tref spelled = neg(eq0(x));
	CHECK(same(simp(spelled), spelled));
	CHECK(no_fused_atoms(simp(conj(neg(eq0(x)), eq0(y)))));
	CHECK(no_fused_atoms(simp(disj(neg(eq0(x)), neg(eq0(y))))));
	// A unit assumption reaches into a binder body (units are not opaque
	// to this sweep).
	tref phi = conj(eq0(x), tau::build_wff_ex(fvar("z"),
		conj(neg(eq0(x)), eq0(bvar("z"))), false));
	CHECK(tau::get(simp(phi)).equals_F());
}

TEST_CASE("S11: a temporal operator is left alone") {
	tref y = bvar("y"), a = bvar("a"), b = bvar("b");
	tref inner = tau::build_wff_always(eq0(lor(y, bvar("c"))));
	tref phi = conj(eq(y, land(a, b)), inner);
	tref got = simp(phi);
	tref rest = other_member(got, eq(y, land(a, b)));
	REQUIRE(rest != nullptr);
	// Opaque to both passes: the body is not entered, so `y` survives.
	CHECK(same(rest, inner));
}

TEST_CASE("S12: reference arguments only under `ref_args`") {
	tref ref = tau::get("f(x & (x | y))", parse_wff()).value_or(nullptr);
	REQUIRE(ref != nullptr);
	REQUIRE(is_child<node_t>(ref, tau::wff_ref));
	// Opaque by default.
	CHECK(ap::simplify<node_t>(ref) == ref);
	// In phase 1's entry state the argument goes through SIMPLIFY_TERM.
	tref got = ap::simplify<node_t>(ref, ap::regime::plain, {}, true);
	INFO("ref_args: ", tau::get(got).to_str());
	CHECK(is_child<node_t>(got, tau::wff_ref));
	CHECK(got != ref);
	CHECK(same(got, tau::get("f(x)", parse_wff()).value_or(nullptr)));
}

TEST_CASE("S12a: a reference INSIDE an atom's terms has its arguments "
	"simplified under `ref_args` too") {
	// A `bf_ref` is a leaf to the atom simplifier, so the propagation pass
	// is what reaches its arguments (§3: the descent into reference
	// arguments is recursive). `x & (x | y)` folds to `x`, and `y` — which
	// `FV` counts inside an argument (§1) — disappears with it.
	tref atom = tau::get("f(x & (x | y)) = 0", parse_wff()).value_or(nullptr);
	REQUIRE(atom != nullptr);
	REQUIRE(is_child<node_t>(atom, tau::bf_eq));
	REQUIRE(holds_parsed_var(atom, "y"));
	// Opaque by default: the same node.
	CHECK(ap::simplify<node_t>(atom) == atom);
	tref got = ap::simplify<node_t>(atom, ap::regime::plain, {}, true);
	INFO("ref_args: ", tau::get(got).to_str());
	CHECK(got != atom);
	CHECK(is_child<node_t>(got, tau::bf_eq));
	CHECK(holds_parsed_var(got, "x"));
	CHECK(!holds_parsed_var(got, "y"));
	// The same under a `¬`, and for a reference nested in another's
	// argument.
	tref negated = tau::get("!(f(x & (x | y)) = 0)", parse_wff()).value_or(nullptr);
	REQUIRE(negated != nullptr);
	tref ngot = ap::simplify<node_t>(negated, ap::regime::plain, {}, true);
	INFO("negated: ", tau::get(ngot).to_str());
	CHECK(is_child<node_t>(ngot, tau::wff_neg));
	CHECK(!holds_parsed_var(ngot, "y"));
	tref nested = tau::get("g(f(x & (x | y))) = 0", parse_wff()).value_or(nullptr);
	REQUIRE(nested != nullptr);
	tref nested_got = ap::simplify<node_t>(nested, ap::regime::plain, {}, true);
	INFO("nested: ", tau::get(nested_got).to_str());
	CHECK(!holds_parsed_var(nested_got, "y"));
}

TEST_CASE("S12d: a pin that reaches a reference argument re-simplifies it") {
	// The substitution enters a reference argument (§1: it reaches every
	// occurrence), and invariant 6 asks the argument it changed to be
	// re-simplified. `y ↦ a·b` turns `y & (y' | c)` into `ab & ((ab)' | c)`,
	// which the construction hooks leave alone and SIMPLIFY_TERM's per-path
	// contradiction folds to `abc`. Without `ref_args`: only the pin
	// touches the argument.
	tref phi = tau::get("y = a & b && f(y & (y' | c)) = 0", parse_wff()).value_or(nullptr);
	REQUIRE(phi != nullptr);
	tref got = ap::simplify<node_t>(phi);
	INFO("got: ", tau::get(got).to_str());
	CHECK(holds_parsed_var(got, "y"));      // the pinning conjunct stays
	CHECK(holds_parsed_var(got, "c"));
	auto is_or = [](tref m) { return tau::get(m).is(tau::bf_or); };
	CHECK(tau::get(got).find_top(is_or) == nullptr);
}

// --- the exclusion of a leaf's own pin ---------------------------------------------------

TEST_CASE("S12b: two mutually pinning equations both survive") {
	tref p = bvar("p"), q = bvar("q"), r = bvar("r");
	// `r = q` is matched first and admits `q ← r`; `q = p` becomes `r = p`
	// and admits `r ← p`, which rewrites the range to `q ← p`. Read as it is
	// written, `q = p` would meet that range and fold to `T`; it stays in the
	// form it was matched in, `r = p`, and `r = q` takes `r ← p`.
	const tref in = conj(eq(q, p), eq(r, q));
	REQUIRE(tau::subtree_less(fvar("q"), fvar("r")));
	REQUIRE(tau::subtree_less(fvar("r"), fvar("p")));
	REQUIRE(tau::subtree_less(eq(r, q), eq(q, p)));
	tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(eq(q, p), eq(r, p))));
	const trefs ms = members(got);
	CHECK(ms.size() == 2);
	for (tref m : ms) {
		CHECK(!tau::get(m).equals_T());
		CHECK(!tau::get(m).equals_F());
	}
	// `r` is still constrained.
	CHECK(holds_var(got, "r"));
	// Every pin is in every other conjunct, so a second pass has nothing left
	// to substitute.
	CHECK(simp(got) == got);
}

TEST_CASE("S12c: a chain of three pins keeps all three conjuncts") {
	tref x = bvar("x"), y = bvar("y"), z = bvar("z"), a = bvar("a");
	// `x = y ∧ y = z ∧ z = a`: each admission rewrites the ranges in
	// force, and each conjunct takes the pins that joined after its own.
	const tref in = conj(eq(x, y), conj(eq(y, z), eq(z, a)));
	// The pins are `y ← z`, `x ← y` and `a ← z`, each its conjunct's first
	// variable in content order: only `x = y` meets another pin's variable.
	REQUIRE(tau::subtree_less(fvar("x"), fvar("y")));
	REQUIRE(tau::subtree_less(fvar("y"), fvar("z")));
	REQUIRE(tau::subtree_less(fvar("a"), fvar("z")));
	tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got,
		conj(eq(y, z), conj(eq(x, z), eq(z, a)))));
	CHECK(members(got).size() == 3);
	for (tref m : members(got)) CHECK(!tau::get(m).equals_T());
	// every variable of the chain is still tied to the others
	for (const char* v : { "x", "y", "z", "a" }) CHECK(holds_var(got, v));
	CHECK(simp(got) == got);
}

TEST_CASE("S12e: two equations never answer for each other") {
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), d = bvar("d");
	const std::vector<const char*> names{ "a", "b", "c", "d" };
	// Both hold `b`, which the first defines, and the second pins `d` or `a`
	// besides. The first may not take that pin read off the second as it is
	// written while the second takes `c|d` for `b`: as
	// `b = c|(a^b) ∧ (c|d)^d = a` they hold where `b` alone is `1`.
	const tref def = eq(b, lor(c, d)), sum = eq(lxor(b, d), a);
	const tref got = simp(conj(def, sum));
	INFO("got: ", tau::get(got).to_str());
	CHECK(same_on_bits(got, conj(def, sum), names));
	CHECK(simp(got) == got);
	// a complement on one side, and three equations in a ring
	for (const tref in : { conj(eq(lxor(a, c), lneg(b)), eq(lor(d, c), b)),
		conj(eq(b, lneg(d)), conj(eq(a, land(c, d)), eq(lneg(b), a))) })
	{
		const tref out = simp(in);
		INFO("in: ", tau::get(in).to_str());
		INFO("out: ", tau::get(out).to_str());
		CHECK(same_on_bits(out, in, names));
	}
}

TEST_CASE("S12f: equations over shared variables keep their meaning together") {
	const std::vector<const char*> names{ "a", "b", "c", "d" };
	// A fixed sequence, so every run asks the same formulas.
	std::uint32_t state = 1;
	auto below = [&state](size_t n) {
		state = state * 1664525u + 1013904223u;
		return size_t{ state >> 16 } % n;
	};
	std::function<tref(size_t)> term = [&](size_t depth) -> tref {
		if (depth == 0 || below(3) == 0)
			return bvar(names[below(names.size())]);
		const size_t op = below(4);
		const tref l = term(depth - 1);
		if (op == 0) return lneg(l);
		const tref r = term(depth - 1);
		return op == 1 ? land(l, r) : op == 2 ? lor(l, r) : lxor(l, r);
	};
	for (size_t k = 0; k < 300; ++k) {
		tref in = eq(term(1), term(2));
		for (size_t more = 1 + below(3); more > 0; --more)
			in = conj(in, eq(term(1), term(2)));
		const tref out = simp(in);
		INFO("in: ", tau::get(in).to_str());
		INFO("out: ", tau::get(out).to_str());
		CHECK(same_on_bits(out, in, names));
	}
}

// --- exact shape, and a second run on these inputs --------------------------------------

TEST_CASE("S13: the result worked out by hand, which a second run leaves as it is") {
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = land(a, b);
	// `y = ab` is matched before `y = 0`, so it is the pin of their
	// conjunction and `y = 0` becomes `ab = 0`.
	REQUIRE(tau::subtree_less(eq(y, t), eq0(y)));
	const std::vector<std::pair<tref, tref>> cases{
		{ conj(eq(y, t), disj(eq0(lor(land(x, y), land(lneg(x), t))),
			eq0(bvar("c")))),
			conj(eq(y, t), disj(eq0(t), eq0(bvar("c")))) },
		{ conj(eq(y, t), disj(eq0(y), eq0(b))),
			conj(eq(y, t), disj(eq0(t), eq0(b))) },
		{ conj(eq0(x), neg(eq0(y))), conj(eq0(x), neg(eq0(y))) },
		{ disj(conj(eq(y, t), eq0(y)), eq0(b)),
			disj(conj(eq(y, t), eq0(t)), eq0(b)) },
		{ tau::build_wff_ex(fvar("z"),
			conj(eq(y, t), eq0(lor(y, bvar("z")))), false),
			tau::build_wff_ex(fvar("z"),
				conj(eq(y, t), eq0(lor(t, bvar("z")))), false) },
		{ conj(neg(eq0(x)), disj(eq0(y), neg(eq0(b)))),
			conj(neg(eq0(x)), disj(eq0(y), neg(eq0(b)))) },
	};
	for (const auto& [in, want] : cases) {
		tref once = simp(in);
		CHECK(matches_tree_mod_and_or(once, want));
		CHECK(no_fused_atoms(once));
		CHECK(simp(once) == once);
	}
}

TEST_CASE("S14: a formula with nothing to do comes back as the same node") {
	tref x = bvar("x"), y = bvar("y");
	// No pin, no fold: every node is returned as it stands.
	tref atom = eq0(x);
	CHECK(simp(atom) == atom);
	CHECK(simp(neg(atom)) == neg(atom));
	CHECK(simp(tau::_T()) == tau::_T());
	tref opaque = tau::build_wff_always(conj(eq0(x), eq0(y)));
	CHECK(simp(opaque) == opaque);
	tref binder = tau::build_wff_ex(fvar("z"), eq0(bvar("z")), false);
	CHECK(simp(binder) == binder);
}

TEST_CASE("S13: a compound guard member is a sweep key with its neg") {
	// `a = 0 ∨ b = 0` holds in its conjunction, so its neg, the ∧-member
	// `¬(a = 0) ∧ ¬(b = 0)` of the sibling, is false there and the sibling
	// is left with `d = 0`.
	tref a = eq0(bvar("a")), b = eq0(bvar("b")), d = eq0(bvar("d"));
	tref g = ap::simplified_or_join<node_t>(trefs{ a, b });
	tref ng = ap::simplified_and_join<node_t>(trefs{ neg(a), neg(b) });
	tref got = simp(ap::simplified_and_join<node_t>(
		trefs{ g, ap::simplified_or_join<node_t>(trefs{ ng, d }) }));
	// The sweep puts a conjunction's literals ahead of its compound members.
	CHECK(same(got, tau::build_wff_and(d, g)));
}

// --- two constants for one term ---------------------------------------------------

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S15: two value equations on one term with constants that differ are F") {
	// `{2}x = 0` and `{2}x = {2}` hold two constants for one term, and in
	// bv[4] `0 = {2}` is false; read in content order, so either spelling
	// order gives the same.
	for (const char* src : {
		"{2}:bv[4] x:bv[4] = 0 && {2}:bv[4] x:bv[4] = {2}:bv[4]",
		"{2}:bv[4] x:bv[4] = {2}:bv[4] && {2}:bv[4] x:bv[4] = 0" })
	{
		const tref got = simp(parse_wff_or_fail(src));
		INFO("in: ", src, "  got: ", tau::get(got).to_str());
		CHECK(tau::get(got).equals_F());
	}
}

TEST_CASE("S15a: a pin that rewrites an equation into two different constants") {
	// `y = {2}` pins `y`, which turns `y = {3}` into `{2} = {3}`: false.
	for (const char* src : {
		"y:bv[4] = {2}:bv[4] && y:bv[4] = {3}:bv[4]",
		"y:bv[4] = {3}:bv[4] && y:bv[4] = {2}:bv[4]" })
	{
		const tref got = simp(parse_wff_or_fail(src));
		INFO("in: ", src, "  got: ", tau::get(got).to_str());
		CHECK(tau::get(got).equals_F());
	}
}
#endif // TAU_PACK_HAS_BA_BV

namespace {

/// Two tau constants, different nodes, that the comparison decides equal:
/// both specifications say that `o1` and `o2` are `0`. `first` is the
/// content-first of the two, the one that stays.
struct equal_tau_constants {
	tref first, second;
	equal_tau_constants() {
		const tref a = parse_bf_or_fail("{ o1[t] = 0 && o2[t] = 0 }:tau");
		const tref b = parse_bf_or_fail("{ (o1[t] | o2[t]) = 0 }:tau");
		REQUIRE(!same(a, b));
		REQUIRE(tau::get(ap::simplify_atom<node_t>(eq(a, b))).equals_T());
		const bool a_first = tau::subtree_less(a, b);
		first = a_first ? a : b;
		second = a_first ? b : a;
	}
};

} // namespace

TEST_CASE("S15b: two constants decided equal leave one equation and the "
	"content-first constant throughout the conjunction")
{
	const equal_tau_constants k;
	tref x = bvar("x"), y = bvar("y"), z = bvar("z"), w = bvar("w");
	// As `SIMPLIFY_ATOM` spells it, which is how the rewritten equation
	// comes back: the two equations are then one member.
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// `x·y = c` pins nothing: its cofactors by `x` are `c` and `y + c`.
	REQUIRE(!ap::find_strict_pin<node_t>(eq(t, k.first), ap::block{}));
	const tref want = conj(eq(t, k.first), disj(eq(z, k.first), eq0(w)));
	// Either equation written first.
	for (const tref in : {
		conj(conj(eq(t, k.first), eq(t, k.second)),
			disj(eq(z, k.second), eq0(w))),
		conj(conj(eq(t, k.second), eq(t, k.first)),
			disj(eq(z, k.second), eq0(w))) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S15c: the same through a variable pin") {
	const equal_tau_constants k;
	tref y = bvar("y"), z = bvar("z");
	// `y = c₁` pins `y`, which turns `y = c₂` into `c₁ = c₂`: true, so
	// `c₂` gives way to `c₁` in the sibling too.
	const tref want = conj(eq(y, k.first), eq(z, k.first));
	for (const tref in : {
		conj(conj(eq(y, k.first), eq(y, k.second)), eq(z, k.second)),
		conj(conj(eq(y, k.second), eq(y, k.first)), eq(z, k.second)) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S15d: a conjunct outside the conjunction keeps the second constant") {
	const equal_tau_constants k;
	tref x = bvar("x"), y = bvar("y"), u = bvar("u"), v = bvar("v");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// The comparison sits in the inner conjunction; `u = c₂` is a
	// conjunct one level up, which it does not reach.
	const tref in = conj(eq(u, k.second),
		disj(conj(eq(t, k.first), eq(t, k.second)), eq0(v)));
	const tref want = conj(eq(u, k.second), disj(eq(t, k.first), eq0(v)));
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, want));
}

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("S15e: a comparison left standing changes nothing") {
	// Two differently named points: whether `{a} = {b}` holds depends on
	// what the names denote, so the comparison stays an atom.
	const tref a = parse_bf_or_fail("{a}:qlt"), b = parse_bf_or_fail("{b}:qlt");
	REQUIRE(!same(a, b));
	const tref cmp = ap::simplify_atom<node_t>(eq(a, b));
	REQUIRE(!tau::get(cmp).equals_T());
	REQUIRE(!tau::get(cmp).equals_F());
	// a meet of two points, which no text writes
	const tref xy = tau::build_bf_and(parse_bf_or_fail("x:qlt"),
		parse_bf_or_fail("y:qlt"));
	const tref phi = tau::build_wff_and(eq(xy, a), eq(xy, b));
	const tref got = simp(phi);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, phi));
}
#endif // TAU_PACK_HAS_BA_QLT

namespace {

/// A tau constant, as parsed, that is a constant node.
tref tau_constant(const char* src) {
	const tref c = parse_bf_or_fail(src);
	REQUIRE(tau::get(c).child_is(tau::ba_constant));
	return c;
}

/// Two tau constants the comparison decides different.
struct different_tau_constants {
	tref k = tau_constant("{ o1[t] = 0 }:tau");
	tref k2 = tau_constant("{ o2[t] = 0 }:tau");
	different_tau_constants() {
		REQUIRE(tau::get(ap::simplify_atom<node_t>(eq(k, k2))).equals_F());
	}
};

} // namespace

TEST_CASE("S16: `0` survives a constant decided equal to it, whatever the "
	"content order")
{
	const tref zero = tau::_0(tau_type_id<node_t>());
	tref x = bvar("x"), y = bvar("y"), z = bvar("z");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// Both specifications are contradictions, so both constants are the
	// zero element; the first sorts before `0`, the second after it.
	for (const char* src : { "{ o1[t] = 1 && o1[t] = 0 }:tau",
		"{ o1[t] = 0 && o1[t] != 0 }:tau" })
	{
		const tref c = tau_constant(src);
		REQUIRE(tau::get(ap::simplify_atom<node_t>(eq(c, zero))).equals_T());
		const tref want = conj(eq0(t), eq0(z));
		for (const tref in : { conj(conj(eq0(t), eq(t, c)), eq(z, c)),
			conj(conj(eq(t, c), eq0(t)), eq(z, c)) })
		{
			const tref got = simp(in);
			INFO("c: ", src, "  content-first: ",
				tau::subtree_less(c, zero), "  got: ",
				tau::get(got).to_str());
			CHECK(matches_tree_mod_and_or(got, want));
		}
	}
}

TEST_CASE("S16a: `1` survives a constant decided equal to it") {
	const tref one = tau::_1(tau_type_id<node_t>());
	tref x = bvar("x"), y = bvar("y"), z = bvar("z");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// A tautology, so the one element; it sorts before `1`.
	const tref c = tau_constant("{ o1[t] = 0 || o1[t] != 0 }:tau");
	REQUIRE(tau::get(ap::simplify_atom<node_t>(eq(c, one))).equals_T());
	REQUIRE(tau::subtree_less(c, one));
	const tref want = conj(eq(t, one), eq(z, one));
	for (const tref in : { conj(conj(eq(t, one), eq(t, c)), eq(z, c)),
		conj(conj(eq(t, c), eq(t, one)), eq(z, c)) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S17: a value reaches a nested conjunction, which a different "
	"constant makes F")
{
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	const tref in = conj(eq(t, d.k),
		disj(conj(eq(t, d.k2), eq0(a)), eq0(b)));
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, conj(eq(t, d.k), eq0(b))));
}

TEST_CASE("S17a: a nested conjunction takes the surviving constant, the "
	"enclosing one keeps its own")
{
	const equal_tau_constants k;
	tref x = bvar("x"), y = bvar("y"), w = bvar("w"), b = bvar("b");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// The outer equation holds either constant; the inner one and its
	// sibling end with the content-first, the outer equation as written.
	// Where the outer one is `t = c₁` too, the sweep then drops the inner
	// copy, which holds on its path.
	for (const auto& [outer, inner] : { std::pair{ k.first, k.second },
		std::pair{ k.second, k.first } })
	{
		const tref in = conj(eq(t, outer),
			disj(conj(eq(t, inner), eq(w, k.second)), eq0(b)));
		const tref inner_want = same(outer, k.first) ? eq(w, k.first)
			: conj(eq(t, k.first), eq(w, k.first));
		const tref want = conj(eq(t, outer), disj(inner_want, eq0(b)));
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S17b: a value is suspended under a binder over a variable of "
	"its term")
{
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y"), a = bvar("a");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// Below `∃x` the term speaks of another `x`: no comparison.
	const tref in = conj(eq(t, d.k), tau::build_wff_ex(fvar("x"),
		conj(eq(t, d.k2), eq0(a)), false));
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, in));
}

TEST_CASE("S17c: a value does not leave its conjunction upwards or sideways") {
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y");
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), e = bvar("e");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// Two sibling conjunctions: neither value reaches the other.
	const tref siblings = conj(disj(conj(eq(t, d.k), eq0(a)), eq0(b)),
		disj(conj(eq(t, d.k2), eq0(c)), eq0(e)));
	const tref got = simp(siblings);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, siblings));
	// A member of the enclosing conjunction is read before the traversal
	// descends, whatever its position, so its value reaches the nested
	// conjunction and the comparison is made there.
	const tref nested = disj(conj(eq(t, d.k), eq0(a)), eq0(b));
	const tref want = conj(eq0(b), eq(t, d.k2));
	for (const tref in : { conj(nested, eq(t, d.k2)),
		conj(eq(t, d.k2), nested) })
	{
		const tref r = simp(in);
		INFO("got: ", tau::get(r).to_str());
		CHECK(matches_tree_mod_and_or(r, want));
	}
}


// --- the match in dependency order -------------------------------------------------

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S18a: an equation between two lone variables is a link of the chain") {
	// `b = a` defines and reads both, so it comes after `a = 3` and before
	// `c = b + 1`, which reads `b`.
	const char* links[] = { "a:bv[8] = {3}:bv[8]", "b:bv[8] = a:bv[8]",
		"c:bv[8] = b:bv[8] + {1}:bv[8]" };
	const tref want = parse_wff_or_fail("a:bv[8] = {3}:bv[8] "
		"&& b:bv[8] = {3}:bv[8] && c:bv[8] = {4}:bv[8]");
	for (const std::string& src : {
		std::string(links[0]) + " && " + links[1] + " && " + links[2],
		std::string(links[2]) + " && " + links[1] + " && " + links[0] })
	{
		const tref got = simp(parse_wff_or_fail(src));
		INFO("in: ", src, "  got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S18b: a cycle of definitions is met in content order") {
	// `x = y + 1` and `y = x + 1` define each other's reads. Whichever
	// pins first turns the other into `v = v + 2`, which is false.
	const tref got = simp(parse_wff_or_fail("x:bv[8] = y:bv[8] + {1}:bv[8] "
		"&& y:bv[8] = x:bv[8] + {1}:bv[8]"));
	INFO("got: ", tau::get(got).to_str());
	CHECK(tau::get(got).equals_F());
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("S18c: with no definition among the equations the match keeps the "
	"content order")
{
	tref y = bvar("y"), a = bvar("a"), b = bvar("b");
	tref c = bvar("c"), d = bvar("d");
	// Both pin `y` alone and neither has a lone variable side: the
	// content-first one pins, and the other is rewritten by it.
	const tref e1 = eq0(lxor(y, land(a, b))), e2 = eq0(lxor(y, land(c, d)));
	const bool e1_first = tau::subtree_less(e1, e2);
	const tref first = e1_first ? e1 : e2, second = e1_first ? e2 : e1;
	const tref w = e1_first ? land(a, b) : land(c, d);
	const tref want = conj(first, ap::simplify_atom<node_t>(
		ap::subst_var<node_t>(second, fvar("y"), w)));
	for (const tref in : { conj(e1, e2), conj(e2, e1) }) {
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str(), "  want: ",
			tau::get(want).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}


// --- the obvious pin ----------------------------------------------------------------

TEST_CASE("S19: a variable alone in the ring sum is pinned as it stands") {
	// `x` is pinned with the other operands as its witness, `y ^ {a} ^ z`;
	// the sibling no longer holds `x`.
	const tref sum = parse_wff_or_fail("y:sbf ^ x:sbf ^ {a}:sbf ^ z:sbf = 0");
	const tref in = conj(sum, parse_wff_or_fail("w:sbf = x:sbf & v:sbf"));
	auto bf = [](const char* s) { return parse_bf_or_fail(s); };
	const tref t = lxor(lxor(bf("y:sbf"), bf("{a}:sbf")), bf("z:sbf"));
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got,
		conj(sum, eq(bf("w:sbf"), land(bf("v:sbf"), t)))));
}

TEST_CASE("S19a: a complemented variable alone takes the complement of the "
	"rest, pushed inward")
{
	// The witness of `x` is `(y ^ {a})′`, the complement on `y`.
	const tref in = parse_wff_or_fail("x:sbf' ^ y:sbf ^ {a}:sbf = 0 "
		"&& w:sbf = x:sbf & v:sbf");
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, parse_wff_or_fail("x:sbf' ^ y:sbf ^ "
		"{a}:sbf = 0 && w:sbf = (y:sbf' ^ {a}:sbf) & v:sbf")));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S19b: an obvious pin with a non-affine witness") {
	// `x` is pinned to `y ^ (z << 3) ^ (u % 6)`, which is not affine: the
	// width guard refuses the rewrite of `w = x | 1`, and nothing changes.
	const tref in = parse_wff_or_fail("x:bv[8] ^ y:bv[8] ^ (z:bv[8] << "
		"{3}:bv[8]) ^ (u:bv[8] % {6}:bv[8]) = 0 && w:bv[8] = x:bv[8] | "
		"{1}:bv[8]");
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, in));
}

TEST_CASE("S19c: a raw chain of definitions folds to constants") {
	// s = 215 ^ 24 ^ 53 ^ 55 = 205, l = 205, l ^ (l << 3) = 205 ^ 104 =
	// 165, n = 165 ^ (165 >> 5) = 165 ^ 5 = 160, d = 160 % 6 + 1 = 5, and
	// the guard reads w = 5 + 53 = 58. The equation of `s` pins `s` and is
	// rewritten by no other pin, so it stays as written.
	const std::string links[] = {
		"s:bv[8] = {215}:bv[8] ^ {24}:bv[8] ^ {53}:bv[8] ^ {55}:bv[8]",
		"l:bv[8] = {0}:bv[8] + s:bv[8]",
		"n:bv[8] = (l:bv[8] ^ (l:bv[8] << {3}:bv[8])) ^ ((l:bv[8] ^ "
			"(l:bv[8] << {3}:bv[8])) >> {5}:bv[8])",
		"d:bv[8] = (n:bv[8] % {6}:bv[8]) + {1}:bv[8]" };
	const std::string guard = "(w:bv[8] = d:bv[8] + {53}:bv[8] "
		"|| q:bv[8] = {0}:bv[8])";
	const tref want = parse_wff_or_fail(links[0]
		+ " && l:bv[8] = {205}:bv[8] && n:bv[8] = {160}:bv[8] "
		"&& d:bv[8] = {5}:bv[8] "
		"&& (w:bv[8] = {58}:bv[8] || q:bv[8] = {0}:bv[8])");
	for (const std::string& src : {
		links[0] + " && " + links[1] + " && " + links[2] + " && "
			+ links[3] + " && " + guard,
		guard + " && " + links[3] + " && " + links[2] + " && "
			+ links[1] + " && " + links[0] })
	{
		const tref got = simp(parse_wff_or_fail(src));
		INFO("in: ", src, "  got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}
#endif // TAU_PACK_HAS_BA_BV


// --- one formula at several places -----------------------------------------------

TEST_CASE("S20: a shared formula under a value and without it") {
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	tref c = bvar("c");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// `s` holds `t = k₂`: under `t = k` its conjunction is `F`, beside
	// `c = 0` `s` stays. Met in either order, each place gets its own
	// result.
	const tref s = disj(conj(eq(t, d.k2), eq0(a)), eq0(b));
	const tref under = conj(eq(t, d.k), s), beside = conj(eq0(c), s);
	const tref want_under = conj(eq(t, d.k), eq0(b));
	for (const auto& [in, want] : {
		std::pair{ disj(under, beside), disj(want_under, beside) },
		std::pair{ disj(beside, under), disj(beside, want_under) } })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S20a: a shared formula below a binder over its value's term and "
	"beside it")
{
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y"), a = bvar("a"), b = bvar("b");
	const tref t = ap::simplify_term<node_t>(land(x, y));
	// Below `∃x` the value of `t` is out of force and `s` keeps its
	// conjunction; beside the binder it is in force and `s` is `b = 0`,
	// which the sweep then takes as false below the binder.
	const tref s = disj(conj(eq(t, d.k2), eq0(a)), eq0(b));
	const tref bound = tau::build_wff_ex(fvar("x"), s, false);
	const tref want = conj(eq(t, d.k), disj(eq0(b), tau::build_wff_ex(
		fvar("x"), conj(eq(t, d.k2), eq0(a)), false)));
	for (const tref in : { conj(eq(t, d.k), disj(bound, s)),
		conj(eq(t, d.k), disj(s, bound)) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S20b: a pin inside the shared formula leads to a value from above") {
	const different_tau_constants d;
	tref x = bvar("x"), y = bvar("y"), z = bvar("z"), b = bvar("b");
	tref c = bvar("c");
	// `z = x` pins one of its variables, `p`, to the other, `q`, which
	// turns `p·y = k₂` into an equation on `t = q·y`, a term `s` does not
	// spell: under `t = k` the comparison is `F`.
	const std::optional<ap::pin<node_t>> zx =
		ap::find_strict_pin<node_t>(eq(z, x), ap::block{});
	REQUIRE(zx.has_value());
	const bool z_pinned = same(zx->var, fvar("z"));
	const tref p = z_pinned ? z : x, q = z_pinned ? x : z;
	const tref t = ap::simplify_term<node_t>(land(q, y));
	const tref s = disj(conj(eq(z, x), eq(land(p, y), d.k2)), eq0(b));
	const tref s_beside = disj(conj(eq(z, x), ap::simplify_atom<node_t>(
		eq(t, d.k2))), eq0(b));
	const tref under = conj(eq(t, d.k), s), beside = conj(eq0(c), s);
	const tref want_under = conj(eq(t, d.k), eq0(b));
	const tref want_beside = conj(eq0(c), s_beside);
	for (const auto& [in, want] : {
		std::pair{ disj(under, beside), disj(want_under, want_beside) },
		std::pair{ disj(beside, under), disj(want_beside, want_under) } })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S20c: a pin the shared formula does not mention leaves it alone") {
	tref a = bvar("a"), b = bvar("b"), c = bvar("c"), d = bvar("d");
	tref e = bvar("e"), f = bvar("f"), u = bvar("u"), y = bvar("y");
	tref z = bvar("z");
	// `s` mentions `z` only: beside `y ↦ a·b` and beside `u ↦ c·d` it comes
	// back as it is, beside `z ↦ a·b` rewritten.
	const tref s = disj(eq0(lor(z, e)), eq0(f));
	const tref s_z = disj(ap::simplify_atom<node_t>(
		eq0(lor(land(a, b), e))), eq0(f));
	const tref in = disj(disj(conj(eq(y, land(a, b)), s),
		conj(eq(u, land(c, d)), s)), conj(eq(z, land(a, b)), s));
	const tref got = simp(in);
	INFO("got: ", tau::get(got).to_str());
	CHECK(matches_tree_mod_and_or(got, disj(disj(conj(eq(y, land(a, b)), s),
		conj(eq(u, land(c, d)), s)), conj(eq(z, land(a, b)), s_z))));
}

// --- a sweep result per node and the facts that matter to it (§10) -------------

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S21: a key the shared formula does not hold leaves it one result") {
	const tref a = parse_wff_or_fail("c:bv[8] < {4}:bv[8]");
	const tref na = neg(a);
	const tref s = parse_wff_or_fail("d:bv[8] < {2}:bv[8] "
		"|| (d:bv[8] < {2}:bv[8] && e:bv[8] < {3}:bv[8])");
	const tref d2 = parse_wff_or_fail("d:bv[8] < {2}:bv[8]");
	for (const auto& [l, r] : { std::pair{ a, na }, std::pair{ na, a } }) {
		const tref got = simp(disj(conj(l, s), conj(r, s)));
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, disj(conj(l, d2), conj(r, d2))));
	}
}

TEST_CASE("S21a: a bound on a term of the shared formula gives it another "
	"result")
{
	const tref under = parse_wff_or_fail("c:bv[8] < {3}:bv[8]");
	const tref beside = parse_wff_or_fail("e:bv[8] < {4}:bv[8]");
	const tref s = parse_wff_or_fail("c:bv[8] < {5}:bv[8] "
		"|| d:bv[8] < {2}:bv[8]");
	const tref want = disj(under, conj(beside, s));
	for (const tref in : { disj(conj(under, s), conj(beside, s)),
		disj(conj(beside, s), conj(under, s)) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}

TEST_CASE("S21b: a key captured by a binder is no fact of its body") {
	const tref key = parse_wff_or_fail("c:bv[8] < {5}:bv[8]");
	const tref s = parse_wff_or_fail("c:bv[8] < {5}:bv[8] "
		"|| d:bv[8] < {2}:bv[8]");
	const tref c = tau::get(key).find_top(is<node_t, tau::variable>);
	REQUIRE(c != nullptr);
	const tref bound = tau::build_wff_ex(c, s, false);
	for (const tref in : { conj(key, conj(bound, s)),
		conj(key, conj(s, bound)) })
	{
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, conj(key, bound)));
	}
}

TEST_CASE("S21c: a compound guard equal to a rebuilt chain is a fact of the "
	"chain")
{
	trefs gs{ parse_wff_or_fail("c:bv[8] < {3}:bv[8]"),
		parse_wff_or_fail("d:bv[8] < {2}:bv[8]") };
	// As the sweep rebuilds a junction: its literals sorted, then joined.
	std::ranges::sort(gs, syntactic_path_simplification_wff_comp<node_t>);
	const tref g = tau::build_wff_or(gs);
	const tref ne = neg(parse_wff_or_fail("e:bv[8] < {4}:bv[8]"));
	const tref f = parse_wff_or_fail("f:bv[8] < {6}:bv[8]");
	// The chain loses `e < 4` and is rebuilt as `g`, which holds.
	const tref s = parse_wff_or_fail("c:bv[8] < {3}:bv[8] "
		"|| d:bv[8] < {2}:bv[8] || e:bv[8] < {4}:bv[8]");
	const tref under = conj(g, conj(ne, s)), beside = conj(f, conj(ne, s));
	const tref want = disj(conj(g, ne), conj(f, conj(ne, g)));
	for (const tref in : { disj(under, beside), disj(beside, under) }) {
		const tref got = simp(in);
		INFO("got: ", tau::get(got).to_str());
		CHECK(matches_tree_mod_and_or(got, want));
	}
}
#endif // TAU_PACK_HAS_BA_BV

}
