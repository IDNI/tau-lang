// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <functional>
#include <random>

#include "test_init.h"
#include "test_tau_helpers.h"

TEST_SUITE("eliminability") {

	TEST_CASE("join is idempotent") {
		CHECK(join(elim_verdict::eliminable, elim_verdict::eliminable)
			== elim_verdict::eliminable);
		CHECK(join(elim_verdict::frozen, elim_verdict::frozen)
			== elim_verdict::frozen);
	}

	TEST_CASE("eliminable is the identity") {
		CHECK(join(elim_verdict::eliminable, elim_verdict::blasteable)
			== elim_verdict::blasteable);
		CHECK(join(elim_verdict::arithmetic, elim_verdict::eliminable)
			== elim_verdict::arithmetic);
	}

	TEST_CASE("frozen is the top element") {
		// A reference makes content untouchable by *any* destination,
		// including the solver -- so nothing demotes frozen.
		CHECK(join(elim_verdict::frozen, elim_verdict::eliminable)
			== elim_verdict::frozen);
		CHECK(join(elim_verdict::frozen, elim_verdict::blasteable)
			== elim_verdict::frozen);
		CHECK(join(elim_verdict::frozen, elim_verdict::arithmetic)
			== elim_verdict::frozen);
	}

	TEST_CASE("arithmetic outranks blasteable") {
		// Arithmetic cvc5 cannot express must not be routed to it: the
		// narrower verdict wins where both apply.
		CHECK(join(elim_verdict::blasteable, elim_verdict::arithmetic)
			== elim_verdict::arithmetic);
		CHECK(join(elim_verdict::arithmetic, elim_verdict::blasteable)
			== elim_verdict::arithmetic);
	}

	TEST_CASE("join is commutative across every pair") {
		const elim_verdict all[] = { elim_verdict::eliminable,
			elim_verdict::blasteable, elim_verdict::arithmetic,
			elim_verdict::frozen };
		for (elim_verdict a : all) for (elim_verdict b : all)
			CHECK(join(a, b) == join(b, a));
	}

	// Helper: the free variables of a parsed conjunct, so tests never have to
	// guess whether a hand-built tau::build_variable matches a parsed one
	// (they can differ by inferred BA type).
	static trefs conj_vars(tref c) { return get_free_vars<node_t>(c); }

	TEST_CASE("a variable sharing no atom with a reference is eliminable") {
		// x reaches f; y does not.
		tref c1 = get_nso_rr("f(x).").value().main->get();
		tref c2 = get_nso_rr("y w = 0.").value().main->get();
		trefs vars = conj_vars(c1);
		vars.push_back(conj_vars(c2)[0]);
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		CHECK(a.has_reference());
		CHECK(a.verdict_of(conj_vars(c1)[0]) == elim_verdict::frozen);
		CHECK(a.verdict_of(conj_vars(c2)[0]) == elim_verdict::eliminable);
	}

	TEST_CASE("frozen propagates across a shared atom, not just into arguments") {
		// z is not an argument of f, but shares the atom `x z = 0` with x,
		// which is. This is the case the conjunct-level guards missed --
		// entanglement *across* conjuncts through a shared atom.
		tref c1 = get_nso_rr("f(x).").value().main->get();
		tref c2 = get_nso_rr("x z = 0.").value().main->get();
		trefs vars = conj_vars(c2); // {x, z} in some order
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		for (tref v : vars) CHECK(a.verdict_of(v) == elim_verdict::frozen);
	}

	TEST_CASE("conjuncts_of returns exactly the component's conjuncts") {
		// c2 is deliberately NOT an atom (get_cnf_wff_clauses' leaves often
		// aren't -- a negated equation is wff(wff_neg(wff(bf_eq ...)))).
		// Without the conjunct itself joining its variables' component, the
		// leaf node never enters the union-find and conjuncts_of() silently
		// drops it.
		tref c1 = get_nso_rr("f(x).").value().main->get();
		tref c2 = get_nso_rr("!(y w = 0).").value().main->get();
		trefs vars = conj_vars(c1);
		tref y = conj_vars(c2)[0];
		vars.push_back(y);
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		CHECK(a.conjuncts_of(y).size() == 1);
		CHECK(tau::get(a.conjuncts_of(y)[0]) == tau::get(c2));
	}

	TEST_CASE("a kept binder freezes its component") {
		// Equations under a surviving inner quantifier are not top-level
		// conjuncts of this clause; squeezing them would drop the binder
		// and leak its variable free. Same soundness the deleted
		// `blocks_elimination` guard provided, now at component
		// granularity instead of whole-clause.
		tref c1 = get_nso_rr("ex q (q x = 0).").value().main->get();
		tref c2 = get_nso_rr("y w = 0.").value().main->get();
		trefs vars = conj_vars(c1);
		tref y = conj_vars(c2)[0];
		vars.push_back(y);
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		CHECK(a.verdict_of(conj_vars(c1)[0]) == elim_verdict::frozen);
		CHECK(a.verdict_of(y) == elim_verdict::eliminable);
	}

	TEST_CASE("a reference-free block costs no reference pass") {
		tref c = get_nso_rr("x y = 0.").value().main->get();
		auto a = analyse_block<node_t>(conj_vars(c), { c },
			analysis_context<node_t>{});
		CHECK(!a.has_reference());
		for (tref v : conj_vars(c))
			CHECK(a.verdict_of(v) == elim_verdict::eliminable);
	}

	TEST_CASE("verdict_of on an unanalysed variable defaults to eliminable") {
		// block_vars is non-empty (holds `other`) so this exercises the
		// per-variable map-miss default in verdict_of/conjuncts_of, not the
		// block_vars.empty() early return.
		tref c = get_nso_rr("x y = 0.").value().main->get();
		trefs vars = conj_vars(c); // {x, y} in some order
		tref other = vars[0];
		tref unanalysed = vars[1];
		auto a = analyse_block<node_t>({ other }, { c },
			analysis_context<node_t>{});
		CHECK(a.verdict_of(unanalysed) == elim_verdict::eliminable);
		CHECK(a.conjuncts_of(unanalysed).empty());
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a pure-BA bv atom is eliminable even where the solver owns bv") {
		// User directive 2026-08-14: "bv variables that appear only in atoms
		// that are purely BA are also eliminable." `&` is not arithmetic, so
		// this atom is decided by Boole's expansion -- valid in any Boolean
		// algebra -- and shipping it to cvc5 is work Tau can do itself. The
		// verdict is recorded EXPLICITLY, which is what lets it beat the
		// bv floor downstream.
		tref c = get_nso_rr("x:bv[4] & y:bv[4] = 0:bv[4].")
			.value().main->get();
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = true;
		auto a = analyse_block<node_t>(conj_vars(c), { c }, ctx);
		for (tref v : conj_vars(c)) {
			REQUIRE(a.verdicts.contains(v));
			CHECK(a.verdict_of(v) == elim_verdict::eliminable);
		}
	}

	TEST_CASE("bv arithmetic is blasteable when the solver owns bv") {
		// The other side of the directive: an atom carrying an arithmetic
		// operator blasting supports still belongs to the solver / blasting,
		// whatever its variables would be worth on their own.
		tref c = get_nso_rr("x:bv[4] + y:bv[4] = { 0 }:bv[4].")
			.value().main->get();
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = true;
		auto a = analyse_block<node_t>(conj_vars(c), { c }, ctx);
		for (tref v : conj_vars(c))
			CHECK(a.verdict_of(v) == elim_verdict::blasteable);
	}

	TEST_CASE("min/max atoms are blasteable for any operands") {
		// min/max blast via a fresh result variable and the comparison
		// predicate ((a < b) -> r = a) && (!(a < b) -> r = b), with no
		// constant-argument precondition -- unlike div/mod and shifts,
		// which demote to elim_verdict::arithmetic on a variable second
		// argument.
		for (const char* s : {
			"min(x:bv[4], y:bv[4]) = { 0 }:bv[4].",
			"max(x:bv[4], y:bv[4]) = { 0 }:bv[4]." }) {
			tref c = get_nso_rr(s).value().main->get();
			analysis_context<node_t> ctx;
			ctx.arith_is_solver_owned = true;
			auto a = analyse_block<node_t>(conj_vars(c), { c }, ctx);
			for (tref v : conj_vars(c))
				CHECK(a.verdict_of(v)
					== elim_verdict::blasteable);
		}
	}

	TEST_CASE("bv atoms are eliminable when the solver cannot own them") {
		// A formula carrying a constant of another Boolean algebra is one
		// cvc5 cannot translate at all, so its bv scopes will never be
		// decided. Boole decomposition is the only route left -- let it
		// have them, or the quantifier is stranded for good.
		tref c = get_nso_rr("x:bv[4] & y:bv[4] = 0:bv[4].")
			.value().main->get();
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = false;
		auto a = analyse_block<node_t>(conj_vars(c), { c }, ctx);
		for (tref v : conj_vars(c))
			CHECK(a.verdict_of(v) == elim_verdict::eliminable);
	}

	TEST_CASE("arithmetic outranks blasteable on the same atom") {
		// Multiplication by a non-constant is arithmetic blasting cannot
		// express, so it must not be routed to the solver even though the
		// atom is bv-typed.
		tref c = get_nso_rr("x:bv[4] * y:bv[4] = 0:bv[4].")
			.value().main->get();
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = true;
		auto a = analyse_block<node_t>(conj_vars(c), { c }, ctx);
		for (tref v : conj_vars(c))
			CHECK(a.verdict_of(v) == elim_verdict::arithmetic);
	}

	TEST_CASE("a reference outranks every bv verdict") {
		tref c1 = get_nso_rr("f(x:bv[4]).").value().main->get();
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = true;
		auto a = analyse_block<node_t>(conj_vars(c1), { c1 }, ctx);
		for (tref v : conj_vars(c1))
			CHECK(a.verdict_of(v) == elim_verdict::frozen);
	}

	TEST_CASE("a block with no bv-typed bound variable still seeds bv content in its body") {
		// F1 regression: the arith_tainted precompute's cheap-path gate
		// must be read from the CONJUNCTS' free variables, never from
		// block_vars' types -- and must never gate the seed itself. `b`
		// is the block's only bound variable and is not bv-typed, but
		// the conjunct's body still carries bv content (x, y) that must
		// be seeded blasteable. Gating on block_vars let this fall
		// through to eliminable and reach generic Boole decomposition --
		// the exact blow-up this task exists to prevent -- because the
		// deliberately coarse per-conjunct union still ties b's verdict
		// to the same component as the bv atom.
		//
		// The bv content is arithmetic (`+`), not `&`: since the 2026-08-14
		// directive a purely Boolean bv atom seeds `eliminable` on purpose,
		// so only an arithmetic one still exercises the gate this pins.
		tref c = get_nso_rr(
			"(b = 0) -> (x:bv[4] + y:bv[4] = { 0 }:bv[4]).").value().main->get();
		trefs fvs = conj_vars(c);
		tref b = *std::find_if(fvs.begin(), fvs.end(),
			[](tref v) { return !is_tref_bv_type_family<node_t>(v); });
		analysis_context<node_t> ctx; ctx.arith_is_solver_owned = true;
		auto a = analyse_block<node_t>({ b }, { c }, ctx);
		CHECK(a.verdict_of(b) == elim_verdict::blasteable);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("members maps every category to its vars and atoms") {
		// x is entangled with a reference; the atom `x z = 0` and both its
		// variables land in members[frozen]; nothing else is keyed.
		tref c1 = get_nso_rr("f(x).").value().main->get();
		tref c2 = get_nso_rr("x z = 0.").value().main->get();
		trefs vars = get_free_vars<node_t>(c2);
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		const auto& fz = a.members.at(elim_verdict::frozen);
		for (tref v : vars) CHECK(fz.contains(v));
		CHECK(fz.contains(c2));           // the atom itself
		CHECK(a.verdict_of(c2) == elim_verdict::frozen);
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("arith_floor makes bv-typed nodes blasteable without analysis") {
		auto e = eliminability<node_t>::arith_only();
		tref bv = get_nso_rr("x:bv[4] = { 1 }:bv[4].").value().main->get();
		tref v = get_free_vars<node_t>(bv)[0];
		CHECK(e.verdict_of(v) == elim_verdict::blasteable);
		CHECK(e.skip(v));
		CHECK_FALSE(eliminability<node_t>::none().skip(v));
	}

	TEST_CASE("an explicit verdict beats the bv floor in both directions") {
		eliminability<node_t> e; e.arith_floor = true;
		tref bv = get_nso_rr("x:bv[4] = { 1 }:bv[4].").value().main->get();
		tref v = get_free_vars<node_t>(bv)[0];
		e.verdicts.emplace(v, elim_verdict::arithmetic);
		CHECK(e.verdict_of(v) == elim_verdict::arithmetic);
		// Explicit eliminable wins over the floor too -- Task 11 (pure-BA bv
		// variables are eliminable) depends on this direction.
		e.verdicts.insert_or_assign(v, elim_verdict::eliminable);
		CHECK(e.verdict_of(v) == elim_verdict::eliminable);
	}

	TEST_CASE("has_skip_content stops at an atom whose bv variables are eliminable") {
		// What `find_top(skip)` cannot express, and why the probe is a
		// method: the atom is a `wff` whose own BA type id is 0, while its
		// terms and constants are bv-typed and floor to blasteable. A plain
		// find_top therefore reports skip content INSIDE an atom the
		// analysis explicitly cleared, and every pure-BA bv clause would
		// still divert to blasting.
		tref fm = get_nso_rr("x:bv[4] & y:bv[4] = 0:bv[4].")
			.value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		CHECK_FALSE(el.has_skip_content(fm));
		// The floor is untouched where the analysis vouched for nothing:
		// arith_only() has no explicit verdicts, so no atom is ever covered --
		// which is what keeps blasting's re-entry behaving as before.
		CHECK(eliminability<node_t>::arith_only().has_skip_content(fm));
		CHECK_FALSE(eliminability<node_t>::none().has_skip_content(fm));
	}

	TEST_CASE("has_skip_content still reports bv arithmetic") {
		tref fm = get_nso_rr("x:bv[4] + y:bv[4] = { 0 }:bv[4].")
			.value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		CHECK(el.has_skip_content(fm));
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("has_frozen finds a reference-frozen node, and nothing else") {
		tref fm = get_nso_rr("ex y ex z (q(y) && z = 0).").value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		// Non-vacuity: an explicit frozen entry actually exists on this
		// formula (pinned independently by "analyse_formula: a reference
		// freezes what reaches it, only that" below) before trusting
		// has_frozen's true.
		REQUIRE(el.members.contains(elim_verdict::frozen));
		REQUIRE_FALSE(el.members.at(elim_verdict::frozen).empty());
		CHECK(el.has_frozen(fm));

		// A fragment with no reference at all records no frozen entry, and
		// has_frozen must agree.
		tref eq_only = get_nso_rr("z = 0.").value().main->get();
		auto el2 = analyse_formula<node_t>(eq_only, analysis_context<node_t>{});
		REQUIRE_FALSE(el2.members.contains(elim_verdict::frozen));
		CHECK_FALSE(el2.has_frozen(eq_only));
	}

	TEST_CASE("has_frozen is false under arith_only() and none()") {
		// Neither instance ever records an explicit verdict: arith_only()'s
		// floor only ever produces blasteable, and none() skips nothing at
		// all -- so has_frozen must never fire on either, whatever the
		// formula's own shape (this one does hold a reference).
		tref fm = get_nso_rr("ex y (q(y) && y != 0).").value().main->get();
		CHECK_FALSE(eliminability<node_t>::arith_only().has_frozen(fm));
		CHECK_FALSE(eliminability<node_t>::none().has_frozen(fm));
	}

	// The two cases below were written as parity oracles against the
	// reference-usage and arithmetic-taint collectors this analysis replaced.
	// Those modules are gone (2026-08-14); the expectations they established
	// are spelled out directly here.
	//
	// Every node checked is taken from the analysed formula itself, never from
	// a second parse of a fragment: `analyse_formula` keys on the very trefs
	// it walked, and a bound occurrence does not hash-cons to a standalone
	// parse's free one -- `verdict_of` would then silently answer with its
	// `eliminable` default, which is exactly what a check for `eliminable`
	// cannot distinguish. The `verdicts.contains` REQUIREs below make that
	// impossible: they establish the node was analysed at all.
	TEST_CASE("analyse_formula: a reference freezes what reaches it, only that") {
		tref fm = get_nso_rr("ex y ex z (q(y) && z = 0).").value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		// The wff wrapping the reference, as analyse_formula's own
		// `is_ref_fm` recognises it, and the equation next to it.
		auto is_ref_fm = [](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t.child_is(tau::wff_ref);
		};
		auto is_eq_fm = [](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t.child_is(tau::bf_eq);
		};
		tref ref_fm = tau::get(fm).find_top(is_ref_fm);
		tref eq_fm = tau::get(fm).find_top(is_eq_fm);
		REQUIRE(ref_fm != nullptr);
		REQUIRE(eq_fm != nullptr);
		// y is an argument of the unresolved reference; z shares nothing
		// with it.
		const trefs& yvars = get_free_vars<node_t>(ref_fm);
		const trefs& zvars = get_free_vars<node_t>(eq_fm);
		REQUIRE(yvars.size() == 1);
		REQUIRE(zvars.size() == 1);
		const tref y = yvars[0], z = zvars[0];
		REQUIRE(el.verdicts.contains(y));
		REQUIRE(el.verdicts.contains(z));
		CHECK(el.verdict_of(y) == elim_verdict::frozen);
		CHECK(el.verdict_of(z) == elim_verdict::eliminable);
		CHECK(el.skip(y));
		CHECK_FALSE(el.skip(z));
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("analyse_formula: bv arithmetic taints its component, only it") {
		tref fm = get_nso_rr(
			"ex x (x:bv[4] + y:bv[4] = { 0 }:bv[4] && w = 0).")
			.value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		// Both atoms of `fm`, split by whether they carry bv content. The
		// variables have to be read off the atom WFF, never off the bare
		// `bf_add` term: `get_free_vars` returns nothing for the latter,
		// and that is also how the analysis itself calls it.
		auto is_eq_fm = [](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t.child_is(tau::bf_eq);
		};
		tref bv_atm = nullptr, ba_atm = nullptr;
		for (tref a : tau::get(fm).select_all(is_eq_fm)) {
			bool has_bv = false;
			for (tref v : get_free_vars<node_t>(a))
				if (is_tref_bv_type_family<node_t>(v)) {
					has_bv = true; break;
				}
			(has_bv ? bv_atm : ba_atm) = a;
		}
		REQUIRE(bv_atm != nullptr);
		REQUIRE(ba_atm != nullptr);
		// Both variables of the arithmetic atom are non-eliminable. `+` is
		// an operator blasting supports, so the verdict is blasteable
		// rather than arithmetic.
		const trefs& bvvars = get_free_vars<node_t>(bv_atm);
		REQUIRE(bvvars.size() == 2);
		for (tref v : bvvars) {
			REQUIRE(el.verdicts.contains(v));
			CHECK(el.skip(v));
			CHECK(el.verdict_of(v) == elim_verdict::blasteable);
		}
		// The atomless conjunct's variable stays eliminable.
		const trefs& bavars = get_free_vars<node_t>(ba_atm);
		REQUIRE(bavars.size() == 1);
		const tref w = bavars[0];
		REQUIRE(el.verdicts.contains(w));
		CHECK(el.verdict_of(w) == elim_verdict::eliminable);
		CHECK_FALSE(el.skip(w));
	}

	TEST_CASE("analyse_formula: supported arithmetic is blasteable, "
		"unsupported is arithmetic") {
		// x + 1 is blasteable; u * v (no constant factor) is not.
		tref f1 = get_nso_rr("x:bv[4] + { 1 }:bv[4] = { 0 }:bv[4].")
			.value().main->get();
		tref f2 = get_nso_rr("u:bv[4] * v:bv[4] = { 0 }:bv[4].")
			.value().main->get();
		auto e1 = analyse_formula<node_t>(f1, analysis_context<node_t>{});
		auto e2 = analyse_formula<node_t>(f2, analysis_context<node_t>{});
		CHECK(e1.verdict_of(get_free_vars<node_t>(f1)[0])
			== elim_verdict::blasteable);
		CHECK(e2.verdict_of(get_free_vars<node_t>(f2)[0])
			== elim_verdict::arithmetic);
	}

	TEST_CASE("analyse_formula: bv floor follows arith_is_solver_owned") {
		tref fm = get_nso_rr("x:bv[4] = { 1 }:bv[4].").value().main->get();
		analysis_context<node_t> owned{}, foreign{}; foreign.arith_is_solver_owned = false;
		CHECK(analyse_formula<node_t>(fm, owned).arith_floor);
		CHECK_FALSE(analyse_formula<node_t>(fm, foreign).arith_floor);
		// Without the floor a plain bv equality is eliminable (Boole
		// decomposition is its only route -- the issue #70 shape).
		tref v = get_free_vars<node_t>(fm)[0];
		CHECK(analyse_formula<node_t>(fm, foreign).verdict_of(v)
			== elim_verdict::eliminable);
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("analyse_formula: quantifier scoping does not cross-contaminate") {
		// Two unrelated binders of the same name: the union-find must not
		// merge across their scopes (w, entangled only with the second
		// binder's body, stays eliminable) -- but the two "y" occurrences
		// are the SAME tref (structurally-identical variables hash-cons to
		// one node regardless of which quantifier scope pushed them), so
		// the flat per-node result conservatively conflates them, exactly
		// as the old collectors' flat sets do: y is frozen because ONE of
		// its two binders reaches a reference, even though the other does
		// not.
		tref fm = get_nso_rr("(ex y q(y)) && (ex y (y w = 0)).")
			.value().main->get();
		auto el = analyse_formula<node_t>(fm, analysis_context<node_t>{});
		tref w = get_free_vars<node_t>(fm)[0]; // w is the only free var
		CHECK(el.verdict_of(w) == elim_verdict::eliminable);
		auto vars = tau::get(fm).select_all(
			(bool(*)(tref)) is_var_or_capture<node_t>);
		tref y = *std::find_if(vars.begin(), vars.end(),
			[w](tref v) { return v != w; });
		CHECK(el.verdict_of(y) == elim_verdict::frozen);
	}

	TEST_CASE("analyse_block descends every transparent connective") {
		// The transparency list this covers (eliminability.tmpl.h:
		// 261-271) is consulted only inside analyse_block's conjunct
		// classifier -- analyse_formula's own visit lambda has no such
		// gate at all and descends through every connective
		// unconditionally, so a case built on analyse_formula could
		// never fail here regardless of what the list admits (that was
		// the bug in an earlier version of this case).
		//
		// One formula per connective the list names, each parsed as a
		// SINGLE conjunct (raw_wff, no trailing '.') and run through
		// analyse_block: the classifier must descend transparently
		// through the connective down to the plain equality atoms
		// underneath, so every free variable comes out eliminable. If
		// the list ever stopped admitting one of these connectives, the
		// conjunct would instead fall into the fail-closed arm
		// (:352-363) and freeze -- eliminable here is the passing
		// signal, frozen would be the regression.
		const char* samples[] = {
			"x = 0 ^^ y = 0",            // wff_xor (single ^ is bf-level)
			"x = 0 -> y = 0",            // wff_imply
			"x = 0 <- y = 0",            // wff_rimply
			"x = 0 <-> y = 0",           // wff_equiv
			"x = 0 ? y = 0 : z = 0",     // wff_conditional
			"(x = 0)",                   // wff_parenthesis
		};
		for (const char* s : samples) {
			tref c = parse_wff_or_fail(s, false);
			REQUIRE(c != nullptr);
			trefs vars = conj_vars(c);
			auto a = analyse_block<node_t>(vars, { c },
				analysis_context<node_t>{});
			for (tref v : vars)
				CHECK( a.verdict_of(v) == elim_verdict::eliminable );
		}
	}

	TEST_CASE("analyse_block fail-closes on an unrecognized conjunct shape") {
		// The fail-closed freeze for a wff-level shape none of the
		// classifier's other rules recognise lives in analyse_block's
		// conjunct classifier (eliminability.tmpl.h:352-363), NOT in
		// analyse_formula: analyse_formula's own visit lambda
		// (eliminability.tmpl.h:502-544) only branches on quantifiers,
		// wff_ref, and is_atomic_fm -- everything else just descends,
		// so it has no fail-closed arm at all (the earlier version of
		// this case targeted analyse_formula and could never have
		// exercised :352-363, whatever shape it was given).
		//
		// bf_interval is the shape that reaches analyse_block's
		// fail-closed branch: deliberately excluded from is_atomic_fm
		// (tau_tree_queries.tmpl.h), so it falls through analyse_block's
		// "none of the above" arm and must freeze, not silently stay
		// eliminable.
		//
		// A bare T conjunct cannot be used for this case: "$X && T ::=
		// $X" is a CONSTRUCTION-TIME hook (hooks.tmpl.h's wff_and,
		// applied while the parse tree itself is built, before any
		// reget step runs) -- so no parse, hooks on or off, ever keeps
		// a bare T conjunct in the tree; disabling reget_with_hooks
		// does not help.
		//
		// Two separate raw_wff parses (no trailing '.': spec-level
		// punctuation is not part of a bare wff), passed to
		// analyse_block as two conjuncts -- following this file's other
		// analyse_block cases above (e.g. "a variable sharing no atom
		// with a reference is eliminable"). bf_interval spelling
		// verified against test_integration-ba_types_inference.cpp's
		// "tau bf_interval symbol" case.
		tref c1 = parse_wff_or_fail("w = 0", false);
		tref c2 = parse_wff_or_fail("x:tau <= y <= z", false);
		REQUIRE(c1 != nullptr);
		REQUIRE(c2 != nullptr);
		trefs vars = conj_vars(c1);
		for (tref v : conj_vars(c2)) vars.push_back(v);
		auto a = analyse_block<node_t>(vars, { c1, c2 },
			analysis_context<node_t>{});
		// w, the OTHER conjunct's only variable, shares no component
		// with the interval: still eliminable.
		CHECK( a.verdict_of(conj_vars(c1)[0]) == elim_verdict::eliminable );
		// x, y, z -- the interval's own variables -- fail-close frozen.
		for (tref v : conj_vars(c2))
			CHECK( a.verdict_of(v) == elim_verdict::frozen );
	}

	TEST_CASE("re-registration joins verdicts upward (resolver-level)") {
		// x reaches BOTH the atom `x y = 0` and the reference `f(x)`
		// within the SAME (global) scope, so this upgrade happens
		// inside ref_res's own union-find join (assign/merge, already
		// covered directly by scoped_verdict_resolver's "insert then
		// assign joins upward" case below) -- not in snapshot_scope's
		// cross-scope bookkeeping. See "re-registration across scopes
		// joins verdicts upward" for the snapshot_scope join proper.
		tref fm = get_nso_rr("x y = 0 && f(x).").value().main->get();
		auto el = analyse_formula<node_t>(fm,
			analysis_context<node_t>{});
		for (tref v : get_free_vars<node_t>(fm))
			CHECK( el.verdict_of(v) == elim_verdict::frozen );
		// No stale entry left behind in a lower bucket.
		for (tref v : get_free_vars<node_t>(fm))
			CHECK( !el.members[elim_verdict::eliminable].contains(v) );
	}

	TEST_CASE("re-registration across scopes joins verdicts upward") {
		// snapshot_scope's join-upgrade branch (eliminability.tmpl.h)
		// fires only when the SAME tref is snapshotted twice
		// with two different verdicts -- once when its quantifier
		// scope closes, and again at the final global snapshot.
		// scoped_union_find::insert cannot find an element pushed into
		// an already-closed scope (scoped_union_find::close pops that
		// scope's id from the `scopes` deque), so a variable
		// touched again after its binder's scope closes gets a
		// brand-new, UNCONNECTED root at global scope: the two
		// registrations of x below never share a union-find root, and
		// it is only res.verdicts' own join(existing, new) inside
		// snapshot_scope that reconciles them into one verdict.
		//
		// x is merged with the atom `q x = 0` inside `ex q`'s scope
		// (snapshotted eliminable when that scope closes), then
		// reached again -- at the global scope, after the binder has
		// already closed -- by the unresolved reference `f(x)`
		// (frozen). The second registration must join upward over the
		// first, not overwrite or ignore it.
		tref fm = get_nso_rr("(ex q (q x = 0)) && f(x).")
			.value().main->get();
		auto el = analyse_formula<node_t>(fm,
			analysis_context<node_t>{});
		tref x = get_free_vars<node_t>(fm)[0]; // x is the only free var
		REQUIRE(el.verdicts.contains(x));
		CHECK( el.verdict_of(x) == elim_verdict::frozen );
		// No stale entry left behind in a lower bucket.
		CHECK( !el.members[elim_verdict::eliminable].contains(x) );
	}
}

// A formula can hold one subformula in exponentially many places, as the
// unrolled formulas of the fixpoint search do. analyse_formula gives the
// verdicts of a walk over every one of them, and does not make that walk.
TEST_SUITE("analyse_formula: repeated subformulas") {

	using verdict_map = subtree_unordered_map<node_t, elim_verdict>;

	static tref bound_by(tref quantifier) {
		return tau::get(quantifier).find_top(
			(bool(*)(tref)) is_var_or_capture<node_t>);
	}

	// The verdicts as they are defined: by a walk over every occurrence.
	static verdict_map walk_every_occurrence(tref fm) {
		scoped_verdict_resolver<node_t> ref, arith;
		verdict_map res;
		auto record = [&] {
			subtree_unordered_set<node_t> seen;
			for (tref n : ref.scoped.innermost_members()) seen.insert(n);
			for (tref n : arith.scoped.innermost_members()) seen.insert(n);
			for (tref n : seen) {
				const auto v = join(ref.kind_of(n), arith.kind_of(n));
				auto [it, first] = res.emplace(n, v);
				if (!first) it->second = join(it->second, v);
			}
		};
		std::function<void(tref)> walk = [&](tref n) {
			const auto& t = tau::get(n);
			if (is_quantifier<node_t>(n)) {
				ref.open(), arith.open();
				ref.insert(bound_by(n), elim_verdict::eliminable);
				arith.insert(bound_by(n), elim_verdict::eliminable);
				for (tref c : t.get_children()) walk(c);
				record();
				ref.close(), arith.close();
			} else if (t.is(tau::wff) && t.child_is(tau::wff_ref)) {
				ref.assign(n, elim_verdict::frozen);
				for (tref v : get_free_vars<node_t>(n)) ref.merge(n, v);
			} else if (is_atomic_fm<node_t>(n)) {
				ref.assign(n, elim_verdict::eliminable);
				arith.assign(n,
					idni::tau_lang::detail::atom_arith_verdict<node_t>(
						n, true));
				for (tref v : get_free_vars<node_t>(n)) {
					ref.merge(n, v);
					if (pack_type_has_arith_ops<node_t>(
						tau::get(v).get_ba_type())) arith.merge(n, v);
				}
			} else for (tref c : t.get_children()) walk(c);
		};
		walk(fm);
		record();
		return res;
	}

	static bool same_verdicts(const verdict_map& a, const verdict_map& b) {
		if (a.size() != b.size()) return false;
		for (const auto& [n, v] : a) {
			auto it = b.find(n);
			if (it == b.end() || it->second != v) return false;
		}
		return true;
	}

	// The atoms and references the formulas below are made of. Two
	// variables bound in one place are joined in some of them only, and a
	// reference or an arithmetic atom raises what shares a variable with it.
	static trefs parts() {
		trefs ps;
		for (const char* src : {
#ifdef TAU_PACK_HAS_BA_BV
			"x:bv[4] = 0.", "x:bv[4] y:bv[4] = 0.", "z:bv[4] = 0.",
			"y:bv[4] + z:bv[4] = 0.", "z:bv[4] * w:bv[4] = 0.",
			"y:bv[4] w:bv[4] = 0.", "f(w:bv[4])."
#else
			"x = 0.", "x y = 0.", "z = 0.", "y z = 0.", "y w = 0.", "f(w)."
#endif
		}) ps.push_back(get_nso_rr(src).value().main->get());
		return ps;
	}

	TEST_CASE("the verdicts are those of a walk over every occurrence") {
		const trefs atoms = parts();
		trefs vars;
		for (tref a : atoms) for (tref v : get_free_vars<node_t>(a))
			if (std::ranges::none_of(vars, [&](tref w) {
				return tau::get(w) == tau::get(v); })) vars.push_back(v);
		REQUIRE( vars.size() == 4 );
		std::mt19937 rnd(528);
		auto below = [&](size_t n) { return size_t{ rnd() } % n; };
		size_t raised = 0;
		for (size_t round = 0; round < 1500; ++round) {
			// Each part is made of the last ones before it, so that they
			// repeat, under other binders too.
			trefs fms = atoms;
			const size_t steps = 4 + below(9);
			for (size_t i = 0; i < steps; ++i) {
				auto pick = [&] { return fms[below(3) == 0
					? below(fms.size())
					: fms.size() - 1 - below(std::min(fms.size(),
								size_t{ 3 }))]; };
				tref l = pick(), r = pick(), v = vars[below(vars.size())];
				switch (below(5)) {
					case 0: l = tau::build_wff_and(l, r); break;
					case 1: l = tau::build_wff_or(l, r); break;
					case 2: l = tau::build_wff_or(
						tau::build_wff_ex(v, l, false),
						tau::build_wff_and(r, l)); break;
					case 3: l = tau::build_wff_ex(v, l, false); break;
					default: l = tau::build_wff_all(v,
						tau::build_wff_or(l, r), false);
				}
				fms.push_back(l);
			}
			const verdict_map every = walk_every_occurrence(fms.back());
			const auto el = analyse_formula<node_t>(fms.back(),
				analysis_context<node_t>{});
			INFO("round " << round << ": " << tau::get(fms.back()).to_str());
			REQUIRE( same_verdicts(el.verdicts, every) );
			size_t grouped = 0;
			for (const auto& [v, ns] : el.members) {
				grouped += ns.size();
				for (tref n : ns) REQUIRE( el.verdict_of(n) == v );
			}
			REQUIRE( grouped == el.verdicts.size() );
			for (const auto& [_, v] : every)
				raised += v != elim_verdict::eliminable;
		}
		CHECK( raised > 1000 );
	}

	// Each level holds the one before under two binders of its variable:
	// the innermost atom occurs 2^200 times.
	TEST_CASE("a part under 200 pairs of binders is not walked each time") {
		const size_t type = tau::get(get_free_vars<node_t>(parts()[0])[0])
								.get_ba_type();
		auto var = [&](size_t i) {
			return tau::build_variable("x" + std::to_string(i), type); };
		auto atom = [&](size_t i, size_t j) { return tau::build_bf_eq_0(
			tau::build_bf_and(tau::get(tau::bf, var(i)),
						tau::get(tau::bf, var(j)))); };
		tref fm = atom(0, 1);
		for (size_t i = 1; i <= 200; ++i) fm = tau::build_wff_or(
			tau::build_wff_ex(var(i),
				tau::build_wff_and(fm, atom(i, i + 1)), false),
			tau::build_wff_all(var(i),
				tau::build_wff_or(fm, atom(i + 1, i)), false));
		// A reference to the one free variable raises every atom: each
		// shares a variable with the next.
		const tref ref = parts().back();
		subtree_map<node_t, tref> to{
			{ get_free_vars<node_t>(ref)[0], var(201) } };
		const auto el = analyse_formula<node_t>(
			tau::build_wff_and(fm, rewriter::replace<node_t>(ref, to)),
			analysis_context<node_t>{});
		for (size_t i = 0; i <= 200; ++i)
			CHECK( el.verdict_of(atom(i, i + 1)) == elim_verdict::frozen );
		// and nothing is raised without it
		const auto free = analyse_formula<node_t>(fm,
			analysis_context<node_t>{});
		for (size_t i = 0; i <= 200; ++i)
			CHECK( free.verdict_of(atom(i, i + 1))
				== elim_verdict::eliminable );
		for (size_t i = 1; i <= 200; ++i) CHECK( free.verdicts.contains(var(i)) );
	}

	TEST_CASE("the walk ends at the time limit") {
		const size_t type = tau::get(get_free_vars<node_t>(parts()[0])[0])
								.get_ba_type();
		tref fm = tau::_T();
		for (size_t i = 0; i < limits_poll_period; ++i)
			fm = tau::build_wff_and(tau::build_bf_eq_0(tau::get(tau::bf,
				tau::build_variable("x" + std::to_string(i), type))), fm);
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			limits_countdown = limits_poll_period;
			try { analyse_formula<node_t>(fm, analysis_context<node_t>{}); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::time );
	}
}

TEST_SUITE("scoped_verdict_resolver") {

	static tref var(const char* s) {
		tref fm = get_nso_rr(s).value().main->get();
		return get_free_vars<node_t>(fm)[0];
	}

	TEST_CASE("unseen defaults to eliminable") {
		scoped_verdict_resolver<node_t> r;
		CHECK( r.kind_of(var("x = 0."))
			== elim_verdict::eliminable );
	}

	TEST_CASE("insert then assign joins upward, never downward") {
		scoped_verdict_resolver<node_t> r;
		tref x = var("x = 0.");
		r.insert(x, elim_verdict::blasteable);
		CHECK( r.kind_of(x) == elim_verdict::blasteable );
		r.assign(x, elim_verdict::eliminable); // join: no demotion
		CHECK( r.kind_of(x) == elim_verdict::blasteable );
		r.assign(x, elim_verdict::frozen);
		CHECK( r.kind_of(x) == elim_verdict::frozen );
	}

	TEST_CASE("merge unions kinds") {
		scoped_verdict_resolver<node_t> r;
		tref x = var("x = 0."), y = var("y = 0.");
		r.insert(x, elim_verdict::eliminable);
		r.insert(y, elim_verdict::arithmetic);
		r.merge(x, y);
		CHECK( r.kind_of(x) == elim_verdict::arithmetic );
		CHECK( r.kind_of(y) == elim_verdict::arithmetic );
	}

	TEST_CASE("a change is counted where a verdict read before may differ") {
		scoped_verdict_resolver<node_t> r;
		tref x = var("x = 0."), y = var("y = 0."), z = var("z = 0."),
			w = var("w = 0.");
		// one eliminable element joins another, then their set
		CHECK( r.merges_unnoticed(x, y) );
		r.merge(x, y);
		CHECK( r.merges_unnoticed(y, z) );
		r.merge(y, z);
		r.assign(x, elim_verdict::eliminable);
		CHECK( r.changes == 0 );
		// a kind raised
		r.assign(y, elim_verdict::blasteable);
		CHECK( r.changes == 1 );
		r.assign(z, elim_verdict::eliminable);
		CHECK( r.changes == 1 );
		// an element of another kind joins a set
		r.insert(w, elim_verdict::frozen);
		CHECK( !r.merges_unnoticed(x, w) );
		CHECK( r.changes == 1 );
		r.merge(x, w);
		CHECK( r.changes == 2 );
		CHECK( r.kind_of(z) == elim_verdict::frozen );
		// within one set
		CHECK( r.merges_unnoticed(w, z) );
		r.merge(w, z);
		CHECK( r.changes == 2 );
	}

	TEST_CASE("joining two sets is a change") {
		scoped_verdict_resolver<node_t> r;
		tref x = var("x = 0."), y = var("y = 0."), z = var("z = 0."),
			w = var("w = 0.");
		r.merge(x, y);
		r.merge(z, w);
		CHECK( r.changes == 0 );
		CHECK( !r.merges_unnoticed(y, w) );
		r.merge(y, w);
		CHECK( r.changes == 1 );
	}

	TEST_CASE("a closed scope's binder does not leak outward") {
		scoped_verdict_resolver<node_t> r;
		tref x = var("x = 0.");
		r.insert(x, elim_verdict::eliminable);
		r.open();
		r.insert(x, elim_verdict::frozen); // inner shadow
		CHECK( r.kind_of(x) == elim_verdict::frozen );
		CHECK( !r.close().has_value() ); // no scope error
		CHECK( r.kind_of(x) == elim_verdict::eliminable );
	}
}
