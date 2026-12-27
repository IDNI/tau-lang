// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

TEST_SUITE("Normalizer") {
	TEST_CASE("1") {
		const char* sample = "all a,b,c,d a'c|b'd = 0 <-> a & b' & d | a' & c | b' & c' & d = 0.";
		CHECK( normalize_and_check(sample, tau::wff_t) );
	}
	TEST_CASE("2") {
		const char* sample = "all x all y ex z (x != y) -> (x < z && z < y).";
		CHECK( normalize_and_check(sample, tau::wff_f) );
	}
	TEST_CASE("3") {
		const char* sample = "all x all y ex z (x < y) -> (x < z && z < y).";
		CHECK( normalize_and_check(sample, tau::wff_t) );
	}
	TEST_CASE("4") {
		const char* sample = "all a all b all c all d all e all f (ax ^ bx' != cy ^ d'y' || ax ^ bx' = ey ^ fy') <-> (ax ^ bx' = ey ^ fy' || ax ^ bx' != cy ^ d'y').";
		CHECK( normalize_and_check(sample, tau::wff_t) );
	}
	TEST_CASE("5") {
		const char* sample = "all a all b all c all d all e all f (ax ^ bx' != cy ^ d'y' || ax ^ bx' = ey ^ fy') <-> (ax ^ bx' = ey ^ fy' || ax ^ bx' = cy ^ d'y').";
		CHECK( normalize_and_check(sample, tau::wff_f) );
	}
	TEST_CASE("6") {
		const char* sample = "all x ex y all z ex w all u ex v ((x<y && y<z) || (z<w && w<u)|| (u<v && v<x)).";
		CHECK( normalize_and_check(sample, tau::wff_f) );
	}
	TEST_CASE("7") {
		const char* sample = "ex t [t > 3].";
		CHECK( normalize_and_check(sample, tau::wff_always) );
	}
	TEST_CASE("8") {
		const char* sample = "{ always (!i5[t] = <:x> || o5[t] = <:y>) } : tau = u[0].";
		tref res = normalizer<node_t>(get_nso_rr(sample).value()).value();
		// The OR is inside a tau-typed embedded constant, opaque to
		// matches_wff_mod_and_or's structural walk, so both hash-order
		// spellings of its two disjuncts are listed explicitly.
		CHECK(matches_wff_mod_and_or_any_of(res, {
			"always { always (i5[t]:tau != <:x> || o5[t]:tau = <:y>) }:tau = u[0]:tau",
			"always { always (o5[t]:tau = <:y> || i5[t]:tau != <:x>) }:tau = u[0]:tau",
		}));
	}
	// Blocks of binders, through normalize
	TEST_CASE("ex_block_both_zero") {
		// ∃x ∃y. (x = 0 && y = 0) → T (pick x = 0, y = 0)
		CHECK( normalize_and_check("ex x ex y x = 0 && y = 0.", tau::wff_t) );
	}
	TEST_CASE("ex_block_contradiction") {
		// ∃x. (x = 0 && x != 0) → F (unsatisfiable)
		CHECK( normalize_and_check("ex x x = 0 && x != 0.", tau::wff_f) );
	}
	TEST_CASE("all_complement_tautology") {
		// ∀x. x'x = 0 → T (complement law, tautology)
		CHECK( normalize_and_check("all x x'x = 0.", tau::wff_t) );
	}
	TEST_CASE("all_nonzero_false") {
		// ∀x. x != 0 → F (x = 0 is a counterexample)
		CHECK( normalize_and_check("all x x != 0.", tau::wff_f) );
	}
	TEST_CASE("ex_quantifier_eliminated") {
		// ∃x. x|y = 0 → y = 0 (x is eliminated; result has no ex-quantifier)
		tref fm = get_nso_rr("ex x x|y = 0.").value().main->get();
		tref res = normalize_non_temp<node_t>(fm).value();
		CHECK(!tau::get(res).find_top(is<node_t, tau::wff_ex>));
	}
}

TEST_SUITE("squeeze_absorb") {
	TEST_CASE("3") {
		const char* sample = "(((xy) = 0 || f(x)) && (xy)' = 0) || w = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "w = 0 || (xy)' = 0 && f(x)");
	}
	TEST_CASE("4") {
		const char* sample = "(((xyz = 0 && xw = 0 && f(x)) || w = 0 || xyz != 0) && xy = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "xy = 0 && (xyz&(xy)' != 0 || w = 0 || xyz&(xyz&(xy)')'|xw|xy = 0 && f(x))");
	}
	TEST_CASE("5") {
		const char* sample = "xy = 0 && vw = 0 && (yw = 0 && xv = 0 || k = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "xy = 0 && vw = 0 && (k = 0 || yw = 0 && xv = 0)");
	}
	TEST_CASE("6") {
		const char* sample = "fx != 0 || (g = 0 && fxy = 0 && fxw != 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "fx != 0 || g = 0 && fxy&(fx)' = 0 && (fxw|fx)&(fxy&(fx)')' != 0");
	}
	TEST_CASE("7") {
		const char* sample = "fx = 0 && (g != 0 || fxy != 0 || fxw = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "fx = 0 && (g != 0 || fxy&(fx)' != 0 || (fxw|fx)&(fxy&(fx)')' = 0)");
	}
	TEST_CASE("8") {
		const char* sample = "o1[4] = o1[3] && o2[0] != 0 && (o1[3] != o1[1] || o2[2] != 0 || o2[1] = 0) && (o2[1] != 0 || o2[2] = 0) && (o2[2] = 0 || o2[3] = 0 && o1[4] != o1[2]).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(tau::get(res).to_str() == "o2[0]:tau != 0 && o1[4]:tau = o1[3]:tau && (o2[2]:tau != 0 || o2[1]:tau = 0 || o1[3]:tau != o1[1]:tau) && (o2[1]:tau != 0 || o2[2]:tau = 0) && (o2[2]:tau = 0 || o2[3]:tau = 0 && o1[4]:tau != o1[2]:tau)");
	}
	// The `y = 0` below the negation is no fact of the conjunction that
	// holds it: assumed in the disjunction, it would leave `u = 0` there.
	TEST_CASE("a conjunction below a negation adds no assumption outside it") {
		const char* sample = "!(y = 0 && w != 0) && (y != 0 || u = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		REQUIRE(tau::get(fm).find_top(is<node_t, tau::wff_neg>) != nullptr);
		tref res = squeeze_absorb<node_t>(fm);
		CHECK(are_nso_equivalent<node_t>(fm, res).value());
	}
}

TEST_SUITE("boole_normal_form") {
	TEST_CASE("1") {
		const char* sample = "ab|ax|bx' != 0 || a = 0 && b = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		tref res = res_r.value();
		INFO("boole_normal_form: " << tau::get(res));
		// Which variable boole_normal_form factors on is a hash-order
		// choice, and each choice prints another tree: factored on b,
		// "ba'x|b'ax' = 0 || b&(a|x')|b'ax != 0"; on a,
		// "xa'b|x'ab' = 0 || a&(x|b)|x'a'b != 0"; and others. The case
		// checks what every choice shares: the normal form is one
		// equation and one disequation joined by an or, with no
		// conjunction, and it means the sample.
		const auto& r = tau::get(res);
		CHECK( r.select_all(is<node_t, tau::bf_eq>).size() == 1 );
		CHECK( r.select_all(is<node_t, tau::bf_neq>).size() == 1 );
		CHECK( r.select_all(is<node_t, tau::wff_or>).size() == 1 );
		CHECK( r.find_top(is<node_t, tau::wff_and>) == nullptr );
		CHECK( r.find_top(is<node_t, tau::wff_neg>) == nullptr );
		CHECK( are_nso_equivalent<node_t>(fm, res).value() );
		// both known factorings mean the sample, too
		for (const char* known : {
			"ba'x|b'ax' = 0 || b&(a|x')|b'ax != 0.",
			"xa'b|x'ab' = 0 || a&(x|b)|x'a'b != 0." })
		{
			INFO("known factoring: " << known);
			CHECK( are_nso_equivalent<node_t>(fm,
				get_nso_rr(known).value().main->get()).value() );
		}
	}
	TEST_CASE("2") {
		const char* sample = "f(0, 0)f(0, 1) = 0 && f(1, 1)f(1, 0) = 0 && f(1, 0)f(1, 1)|f(0, 1)f(0, 0) != 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		CHECK(tau::get(res_r.value()).equals_F());
	}
	// Inequality reasoning is not supported yet
	// TEST_CASE("3") {
	// 	const char* sample = "(x<y && y<z && x>z).";
	// 	tref fm = get_nso_rr(sample).value().main->get();
	// 	tref res = boole_normal_form<node_t>(fm);
	// 	std::cout << "res: " << tau::get(res) << "\n";
	// 	CHECK(true);
	// }
	TEST_CASE("4") {
		const char* sample = "xy = 0 && (abx' | by'a) != 0 && ab = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		CHECK(tau::get(res_r.value()).equals_F());
	}
	TEST_CASE("5") {
		const char* sample = "!(xy = 0 && (abx' | by'a) != 0 && ab = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		CHECK(tau::get(res_r.value()).equals_T());
	}
	// The decomposition replaces an atom by T and by F at the step the
	// formula is read at. Below a temporal operator `o1[t]` names other
	// steps, so there the atom stays: splitting on it everywhere made
	// `G(o1[t] = 0 || F(o1[t] = 0))` the bare atom `o1[t] = 0`.
	TEST_CASE("an atom over a relative step is not split below a temporal operator") {
		const char* sample = "G(o1[t]:sbf = 0 || F(o1[t]:sbf = 0)).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		const auto& res = tau::get(res_r.value());
		CHECK( res.find_top(is<node_t, tau::wff_always>) != nullptr );
		CHECK( res.find_top(is<node_t, tau::wff_sometimes>) != nullptr );
	}
	// An atom over a fixed step has one value at every step, so it is still
	// split below the operators: `G(o1[0] = 0 || F(o1[0] = 0))` is
	// `o1[0] = 0`.
	TEST_CASE("an atom over a fixed step is split below a temporal operator") {
		const char* sample = "G(o1[0]:sbf = 0 || F(o1[0]:sbf = 0)).";
		tref fm = get_nso_rr(sample).value().main->get();
		auto res_r = boole_normal_form<node_t>(fm);
		REQUIRE( res_r.has_value() );
		const auto& res = tau::get(res_r.value());
		CHECK( res.find_top(is<node_t, tau::wff_always>) == nullptr );
		CHECK( res.find_top(is<node_t, tau::wff_sometimes>) == nullptr );
		CHECK( res.find_top(is<node_t, tau::bf_eq>) != nullptr );
	}
}

// ── replace_at_current_step ─────────────────────────────────────────────────

TEST_SUITE("replace_at_current_step") {

	static tref parse(const char* sample) {
		return get_nso_rr(sample).value().main->get();
	}

	// The one atom of a sample.
	static tref atom_of(const char* sample) {
		return tau::get(parse(sample)).find_top(is_atomic_fm<node_t>);
	}

	TEST_CASE("how far a value carries") {
		CHECK( !reads_current_step<node_t>(atom_of("G(x:sbf = 0).")) );
		CHECK( !reads_current_step<node_t>(atom_of("G(o1[0]:sbf = 0).")) );
		CHECK( reads_current_step<node_t>(atom_of("G(o1[t]:sbf = 0).")) );
		CHECK( reads_current_step<node_t>(atom_of("G(o1[t-1]:sbf = 0).")) );
		// A reference has no body here, and its definition may be given
		// later as a read at the current step: `k() := o1[t]`.
		CHECK( reads_current_step<node_t>(atom_of("G(k():sbf = 0).")) );
		CHECK( reads_current_step<node_t>(atom_of("G(k(y:sbf):sbf = 0).")) );
		CHECK( reads_current_step<node_t>(parse("G(p() || x:sbf = 0).")) );
		// A time constraint holds at some steps and not at others.
		CHECK( reads_current_step<node_t>(
			parse("G([t > 3] || x:sbf = 0).")) );
		// A stream term built without an offset names no step.
		for (tref v : { build_out_var<node_t>(build_var_name<node_t>("o1"),
				tau_type_id<node_t>()),
			build_in_var<node_t>(build_var_name<node_t>("i1"),
				tau_type_id<node_t>()) })
			CHECK( reads_current_step<node_t>(v) );
	}

	// One formula with the operator that reads elsewhere: F at other
	// steps of the path.
	static const char* everywhere() {
		return "G(o3[t]:sbf = 0"
			" || F(o1[t]:sbf = 0 || o1[0]:sbf = 0 || x:sbf = 0)).";
	}

	static void check_everywhere(tref res, tref relative, tref fixed,
		tref rigid)
	{
		const tref f = tau::get(res).find_top(is<node_t, tau::wff_sometimes>);
		REQUIRE( f != nullptr );
		// below F: what holds at every step of the path
		CHECK( contains<node_t>(f, relative) );
		CHECK( !contains<node_t>(f, fixed) );
		CHECK( !contains<node_t>(f, rigid) );
	}

	TEST_CASE("each key is replaced as far as its value carries") {
		const tref relative = atom_of("G(o1[t]:sbf = 0).");
		const tref fixed = atom_of("G(o1[0]:sbf = 0).");
		const tref rigid = atom_of("G(x:sbf = 0).");
		tref fm = parse(everywhere());
		for (tref key : { relative, fixed, rigid })
			fm = replace_at_current_step<node_t>(fm, key, tau::_F());
		check_everywhere(fm, relative, fixed, rigid);
	}

	TEST_CASE("no operator that reads elsewhere: every key everywhere") {
		const tref relative = atom_of("G(o1[t]:sbf = 0).");
		const tref fixed = atom_of("G(o1[0]:sbf = 0).");
		const tref fm = tau::build_wff_and(
			tau::build_wff_or(relative, fixed), atom_of("G(y:sbf = 0)."));
		tref res = fm;
		for (tref key : { relative, fixed })
			res = replace_at_current_step<node_t>(res, key, tau::_F());
		CHECK( !contains<node_t>(res, relative) );
		CHECK( !contains<node_t>(res, fixed) );
		CHECK( !contains<node_t>(
			replace_at_current_step<node_t>(fm, relative, tau::_F()),
			relative) );
	}

}

// Helper: returns true if `n` is a wff(wff_always(wff_f)) node — i.e. always(F).
static bool is_always_F(tref n) {
	if (!is_child<node_t>(n, tau::wff_always)) return false;
	return tau::get(tau::trim2(n)).equals_F();
}

TEST_SUITE("NormalizeTemporalQuantifiers") {
	// Bug (fixed): when all DNF clauses are temporal, non_temp_clauses stayed
	// _F() but was unconditionally wrapped in always(_F()) and OR'd into the
	// result, producing a spurious always(F) disjunct.

	// Note: the `wff_always` construction hook automatically simplifies
	// `always(F) = F`, and the `wff_or` hook simplifies `X || F = X`.  These
	// tests therefore catch the bug both at the structural level (no spurious
	// `always(F)` node exists in the result tree) and at the output level
	// (the result string equals the expected canonical form).

	TEST_CASE("purely_temporal_always_no_spurious_always_F") {
		// All clauses of `always o1[t] = 1.` are temporal.
		// Before the fix the code unconditionally appended always(non_temp_clauses)
		// when non_temp_clauses was still _F().  The hooks simplify that to _F()
		// and X||F to X, but the explicit guard added by the fix removes the
		// redundant call entirely, making the intent clear.
		auto nso = get_nso_rr("always o1[t] = 1.");
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		auto result_r = normalize_temporal_quantifiers<node_t>(fm);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		REQUIRE(result != nullptr);
		// No spurious always(F) node anywhere in the result tree.
		CHECK(!tau::get(result).find_top(is_always_F));
		// Result must be a single always(...) formula — not a disjunction.
		CHECK(is_child<node_t>(result, tau::wff_always));
	}

	TEST_CASE("purely_temporal_sometimes_no_spurious_always_F") {
		// Same check for a purely-temporal `sometimes` formula.
		// sometimes(P) is canonicalized to !always(!P), so the result has
		// wff_neg at the top (not wff_always directly).
		auto nso = get_nso_rr("sometimes o1[t] = 1.");
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		auto result_r = normalize_temporal_quantifiers<node_t>(fm);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		REQUIRE(result != nullptr);
		CHECK(!tau::get(result).find_top(is_always_F));
		// Result must not be false (formula is not trivially unsatisfiable).
		CHECK(!tau::get(result).equals_F());
	}

	TEST_CASE("purely_temporal_always_and_sometimes_no_spurious_always_F") {
		// Conjunction of always and sometimes — all clauses still temporal.
		// Parens required: without them the parser nests sometimes inside always.
		auto nso = get_nso_rr("(always o1[t] = 1) && (sometimes o2[t] = 0).");
		REQUIRE(nso.has_value());
		tref fm = nso.value().main->get();
		auto result_r = normalize_temporal_quantifiers<node_t>(fm);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		REQUIRE(result != nullptr);
		CHECK(!tau::get(result).find_top(is_always_F));
		// Result contains at least one always(...) subformula.
		CHECK(tau::get(result).find_top(is_child<node_t, tau::wff_always>));
	}

	// Ten conjoined `!(G a && G b)` over twenty streams that read step t.
	// Each is one goal, `F (!a || !b)`, and the conjunction one clause of
	// ten goals. Pushing the negation over the conjunction as it stands
	// gave `F !a || F !b` for each and a DNF of 2^10 clauses, none of
	// which absorbs another.
	TEST_CASE("negated_conjunctions_of_always_statements_stay_one_goal_each") {
		auto pairs = [](size_t n) {
			std::string s;
			for (size_t i = 1; i <= n; ++i)
				s += std::string(s.empty() ? "" : " && ")
					+ "!((G (o" + std::to_string(i)
					+ "[t]:bv[1] = 0)) && (G (o" + std::to_string(i + n)
					+ "[t]:bv[1] = 0)))";
			return s + ".";
		};
		auto nso = get_nso_rr(pairs(10).c_str());
		REQUIRE(nso.has_value());
		auto result_r = normalize_temporal_quantifiers<node_t>(
			nso.value().main->get());
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		REQUIRE(result != nullptr);
		CHECK(get_dnf_wff_clauses<node_t>(result).size() == 1);
		const trefs goals = get_cnf_wff_clauses<node_t>(result);
		CHECK(goals.size() == 10);
		for (tref g : goals)
			CHECK(is_child<node_t>(g, tau::wff_sometimes));
		// A statement that also occurs outside its negated conjunction is
		// not merged, so that reduce can cancel it: with `G (o1 = 0)`
		// beside it the first pair leaves `F (o3 != 0)` alone.
		auto shared = get_nso_rr("!((G (o1[t]:bv[1] = 0)) && "
			"(G (o3[t]:bv[1] = 0))) && !((G (o2[t]:bv[1] = 0)) && "
			"(G (o4[t]:bv[1] = 0))) && (G (o1[t]:bv[1] = 0)).");
		REQUIRE(shared.has_value());
		auto shared_r = normalize_temporal_quantifiers<node_t>(
			shared.value().main->get());
		REQUIRE(shared_r.has_value());
		CHECK(get_dnf_wff_clauses<node_t>(shared_r.value()).size() == 1);
		CHECK(get_cnf_wff_clauses<node_t>(shared_r.value()).size() == 3);
	}

	// NF-22: a genuinely MIXED top-level disjunction — one disjunct is
	// already temporal (wrapped in `always`), the other has no temporal
	// variable at all. Unlike the purely-temporal cases above (where
	// non_temp_clauses in normalize_temporal_quantifiers stays _F() the
	// whole time), this actually populates non_temp_clauses alongside a
	// real temporal clause, which no other test exercises. Regression
	// target: the non-temporal disjunct must survive (wrapped in its own
	// `always(...)`, per normalizer.tmpl.h's non_temp_clauses handling)
	// instead of being silently dropped, and the temporal disjunct must
	// survive alongside it.
	//
	// A bare non-temporal top-level part (e.g. "x = 0") is rejected by the
	// parser's own "must be scoped by a temporal quantifier" check, so the
	// formula is built directly with the tau:: builders instead of parsing
	// it as a whole spec.
	TEST_CASE("mixed_temporal_and_non_temporal_disjunct_preserves_both_branches") {
		auto nso = get_nso_rr("always o1[t] = 1.");
		REQUIRE(nso.has_value());
		tref temporal_clause = nso.value().main->get();

		tref x = build_bf_variable<node_t>("x", tau_type_id<node_t>());
		tref non_temporal_clause = tau::build_bf_eq(x, tau::_0(tau_type_id<node_t>()));
		REQUIRE(!has_temp_var<node_t>(non_temporal_clause));

		tref fm = tau::build_wff_or(temporal_clause, non_temporal_clause);
		REQUIRE(has_temp_var<node_t>(fm));

		auto result_r = normalize_temporal_quantifiers<node_t>(fm);
		REQUIRE(result_r.has_value());
		tref result = result_r.value();
		REQUIRE(result != nullptr);

		// No spurious always(F) node.
		CHECK(!tau::get(result).find_top(is_always_F));

		// Both branches must survive as separate disjuncts: an always(...)
		// with the temporal (o1) content, and the non-temporal (x) one,
		// which gets no always of its own (it says the same at every step).
		trefs disjuncts = get_dnf_wff_clauses<node_t>(result);
		bool has_temporal_disjunct = false, has_non_temporal_disjunct = false;
		for (tref d : disjuncts) {
			const std::string text = tau::get(d).to_str();
			if (text.find("o1") != std::string::npos) {
				CHECK(is_child<node_t>(d, tau::wff_always));
				has_temporal_disjunct = true;
			} else if (text.find("x") != std::string::npos)
				has_non_temporal_disjunct = true;
		}
		CHECK(disjuncts.size() == 2);
		CHECK(has_temporal_disjunct);
		CHECK(has_non_temporal_disjunct);
	}
}

// No implicit always: a part without a future operator is read at step 0
// and stays as written. The parts reach normalize through the
// specification's own definitions, as a call brings them.
TEST_SUITE("Normalizer reads no implicit always") {
	tref applied(const char* sample) {
		auto nso = get_nso_rr(sample);
		REQUIRE( nso.has_value() );
		auto fm = nso_rr_apply<node_t>(nso.value());
		REQUIRE( fm.has_value() );
		return fm.value();
	}

	TEST_CASE("a past member beside a future one gets no always") {
		auto r = normalize<node_t>(applied(
			"p() := (o2[t] = 0) S (o3[t] = 0). "
			"q() := sometimes o1[t] = 0. p() || q()."));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"((o2[t] = 0) S (o3[t] = 0)) || (sometimes o1[t] = 0)") );
	}

	TEST_CASE("a formula with only past operators stays as written") {
		auto r = normalize<node_t>(applied("(o1[t] = 0) S (o2[t] = 0)."));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(o1[t] = 0) S (o2[t] = 0)") );
	}

	TEST_CASE("the always members beside an LTL operator are merged") {
		auto r = normalize<node_t>(applied("(always o1[t] = 0) && "
			"(always o2[t] = 0) && ((o3[t] = 0) U (o4[t] = 0))."));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(),
			"(always (o1[t] = 0 && o2[t] = 0))"
			" && ((o3[t] = 0) U (o4[t] = 0))") );
	}

	// The formula names the value of its variable, so it needs no quantifier:
	// y is 0 at every step the always reads.
	TEST_CASE("a binder over a temporal member goes where its value is named") {
		auto r = normalize<node_t>(applied("p(y) := always o1[t] = y. "
			"ex y (y = 0 && p(y))."));
		REQUIRE( r.has_value() );
		CHECK( matches_wff_mod_and_or(r.value(), "always o1[t] = 0") );
	}

	// Nothing names the value here, and one value for all steps is not a
	// value for each step: the quantifier stays around the always.
	TEST_CASE("a binder free in a temporal member stays around it") {
		auto r = normalize<node_t>(applied("p(y) := always (o1[t] = y | i1[t]). "
			"ex y (y != 0 && p(y))."));
		REQUIRE( r.has_value() );
		CHECK( tau::get(r.value()).child_is(tau::wff_ex) );
	}
}

// Each term passes normalize_ba, so an atom left with constants alone is
// decided by the algebra that owns them.
TEST_SUITE("Normalizer complemented constants") {
	tref normalized(const char* sample) {
		auto nso = get_nso_rr(sample);
		REQUIRE( nso.has_value() );
		auto r = normalizer<node_t>(nso.value());
		REQUIRE( r.has_value() );
		return r.value();
	}

	TEST_CASE("an atom over a complemented sbf constant is decided") {
		CHECK( normalize_and_check("{a}:sbf' = 0.", tau::wff_f) );
		CHECK( normalize_and_check("{a | a'}:sbf' = 0.", tau::wff_t) );
		CHECK( normalize_and_check("{a & b}:sbf & {a}:sbf' = 0.",
			tau::wff_t) );
		CHECK( normalize_and_check("{a}:sbf & {a & b}:sbf' = 0.",
			tau::wff_f) );
	}

	TEST_CASE("an atom over a complemented bv constant is decided") {
		CHECK( normalize_and_check("{5}:bv[8]' = { 0 }:bv[8].",
			tau::wff_f) );
		CHECK( normalize_and_check("{255}:bv[8]' = { 0 }:bv[8].",
			tau::wff_t) );
		CHECK( normalize_and_check("{4}:bv[8] & {6}:bv[8]' = { 0 }:bv[8].",
			tau::wff_t) );
		CHECK( normalize_and_check("{6}:bv[8] & {4}:bv[8]' = { 0 }:bv[8].",
			tau::wff_f) );
	}

	TEST_CASE("an atom over a complemented tau constant is decided") {
		CHECK( normalize_and_check("{ T. }:tau' = 0.", tau::wff_t) );
		CHECK( normalize_and_check("{ F. }:tau' = 0.", tau::wff_f) );
	}

	TEST_CASE("the constants of a chain come out merged and normalized") {
		CHECK( matches_tree_mod_and_or(normalized("x:bv[8] = {5}:bv[8]'."),
			normalized("x:bv[8] = {250}:bv[8].")) );
		CHECK( matches_tree_mod_and_or(
			normalized("x:bv[8] = {5}:bv[8]' & {7}:bv[8]."),
			normalized("x:bv[8] = {2}:bv[8].")) );
		CHECK( matches_tree_mod_and_or(
			normalized("x & {a}:sbf' & {b}:sbf' = 0."),
			normalized("x & {a' & b'}:sbf = 0.")) );
	}
}

// Bitvector content sharing a formula with a foreign-typed (sbf) conjunct.
//
// A foreign-typed sibling conjunct inside a bv quantifier's scope makes the
// whole scope fail is_bv_solvable_formula, which used to divert it away from
// the solver and into blasting plus generic Boole decomposition -- hundreds of
// bv-typed atoms whose BDD leaves are backed by solver terms. Every case below
// ran for minutes (or never finished) before such conjuncts were lifted out;
// they now complete in milliseconds. They are
// therefore hang regressions first and value checks second: a regression shows
// up as the suite timing out, not as a wrong answer.
TEST_SUITE("Normalizer bv mixed-type") {

	// Every arithmetic operator, since each blasts to its own per-bit
	// recurrence and only the solver-first path avoids blasting them at all.
	TEST_CASE("bv_arith_with_sbf_conjunct") {
		for (const char* op : { "+", "-", "*", "/", "%", "<<", ">>",
					"!&", "!|", "!^" }) {
			const std::string sample = std::string(
				"ex x ex y (x:bv[8] ") + op
				+ " y:bv[8] = { 0 }:bv[8]) && s = 0.";
			CAPTURE(op);
			CHECK( normalize_and_check(sample.c_str(), "s = 0") );
		}
	}

	// Blasting cost grows with the bitwidth, so the widths are what turned a
	// slow case into an unbounded one; the solver is insensitive to them.
	TEST_CASE("bv_arith_with_sbf_conjunct_widths") {
		for (const char* w : { "8", "16", "32", "64" }) {
			const std::string ty = std::string(":bv[") + w + "]";
			const std::string sample = "ex x ex y (x" + ty + " + y"
				+ ty + " = { 0 }" + ty + ") && s = 0.";
			CAPTURE(w);
			CHECK( normalize_and_check(sample.c_str(), "s = 0") );
		}
	}

	// The lift must not change what the formula means: an unsatisfiable
	// bitvector part still forces F, and a conjunct that genuinely depends on
	// the bound variable must stay inside the scope.
	TEST_CASE("bv_arith_with_sbf_conjunct_unsat") {
		CHECK( normalize_and_check("ex x (x:bv[4] = { 3 }:bv[4] && x:bv[4]"
			" + { 5 }:bv[4] = { 9 }:bv[4]) && s = 0.", tau::wff_f) );
	}

	TEST_CASE("bv_arith_dependent_conjunct_kept_sat") {
		CHECK( normalize_and_check("ex x (x:bv[4] + { 1 }:bv[4] ="
			" { 2 }:bv[4] && x:bv[4] = { 1 }:bv[4]).", tau::wff_t) );
	}

	TEST_CASE("bv_arith_dependent_conjunct_kept_unsat") {
		CHECK( normalize_and_check("ex x (x:bv[4] + { 1 }:bv[4] ="
			" { 2 }:bv[4] && x:bv[4] = { 5 }:bv[4]).", tau::wff_f) );
	}

	// Universal blocks dualize to existential ones, so they take the same
	// path and need the same coverage.
	TEST_CASE("bv_arith_under_all_with_sbf_conjunct") {
		CHECK( normalize_and_check("all x (x:bv[8] + { 0 }:bv[8] ="
			" x:bv[8] && s = 0).", "s = 0") );
		CHECK( normalize_and_check("all x (x:bv[8] + { 1 }:bv[8] ="
			" x:bv[8] && s = 0).", tau::wff_f) );
	}

	// Several independent conjuncts must all be lifted, not just the first.
	TEST_CASE("bv_arith_with_two_sbf_conjuncts") {
		// verified: valid ((r = 0 && s = 0) <-> (s = 0 && r = 0)) => T
		CHECK( normalize_and_check("ex x ex y (x:bv[8] + y:bv[8] ="
			" { 0 }:bv[8]) && s = 0 && r = 0.",
			// Conjunct order flips under parser regeneration.
			strings{ "s = 0 && r = 0", "r = 0 && s = 0" }) );
	}

	// A scope left open by a free bitvector variable cannot be closed by
	// lifting, so it used to be blasted -- one auxiliary bit variable per
	// bit, eliminated pairwise, i.e. exponential in the bitwidth (bv[8] took
	// ~24s, bv[16] and up never finished). `ex x (x + y = 0)` is valid, so the
	// whole scope collapses and only `s = 0` is left.
	TEST_CASE("bv_arith_open_scope_with_sbf_conjunct") {
		for (const char* w : { "8", "16", "32", "64" }) {
			const std::string ty = std::string(":bv[") + w + "]";
			const std::string sample = "ex x (x" + ty + " + y" + ty
				+ " = { 0 }" + ty + ") && s = 0.";
			CAPTURE(w);
			CHECK( normalize_and_check(sample.c_str(), "s = 0") );
		}
	}

	// Free bitvector variables with no quantifier at all must stay put: there
	// is nothing to decide, so the arithmetic atom survives verbatim.
	TEST_CASE("bv_arith_all_free_with_sbf_conjunct") {
		// the expected wff is parsed now, so it carries the types
		// the printed form elides
		CHECK( normalize_and_check_mod_and_or(
			"x:bv[8] + y:bv[8] = { 0 }:bv[8] && s = 0.",
			"s = 0 && y:bv[8] + x:bv[8] = { 0 }:bv[8]") );
	}

	// Interleaved all/ex over bv comparison chains mixed with an sbf
	// conjunct: explosive before the lift even though no arithmetic is
	// involved. Depths 2/4/6 to catch a reintroduced dependence on
	// alternation depth.
	TEST_CASE("bv_alternating_quantifier_chain_with_sbf_conjunct") {
		CHECK( normalize_and_check("all x ex y (x:bv[8] < y:bv[8])"
			" && s = 0.", tau::wff_f) );
		CHECK( normalize_and_check("all a ex b all c ex d (a:bv[8] <"
			" b:bv[8] && b:bv[8] < c:bv[8] && c:bv[8] < d:bv[8])"
			" && s = 0.", tau::wff_f) );
		CHECK( normalize_and_check("all a ex b all c ex d all e ex f"
			" (a:bv[8] < b:bv[8] && b:bv[8] < c:bv[8] && c:bv[8] <"
			" d:bv[8] && d:bv[8] < e:bv[8] && e:bv[8] < f:bv[8])"
			" && s = 0.", tau::wff_f) );
	}
}

// Purely bitvector formulas whose quantification alternates, with no type
// mixing and no arithmetic. These reach cvc5 directly, and cvc5's default
// counterexample-guided instantiation only instantiates the innermost
// quantified subformula, which collapses on exactly this shape: the 4-level
// disjunctive chain over bv[8] took ~13s and the wider and deeper variants
// never finished. bv_formula_sat_status now turns `cegqi-innermost` off when
// the quantification alternates, which decides all of them in well under a
// second. Hang regressions first, value checks second.
TEST_SUITE("Normalizer bv alternating quantifiers") {

	// The Bernays-Schoenfinkel shape from tests/benchmark (a disjunction of
	// conjoined comparison steps closing a cycle), across bitwidths, since
	// the previous behaviour degraded sharply with width.
	TEST_CASE("bv_alternating_disjunctive_chain_widths") {
		for (const char* w : { "8", "16", "32", "64" }) {
			const std::string t = std::string(":bv[") + w + "]";
			const std::string sample =
				"all x ex y all z ex w ((x" + t + " < y" + t
				+ " && y" + t + " < z" + t + ") || (z" + t
				+ " < w" + t + " && w" + t + " < x" + t + ")).";
			CAPTURE(w);
			CHECK( normalize_and_check(sample.c_str(), tau::wff_f) );
		}
	}

	// Six alternating quantifiers: the variant tests/benchmark records as OOM
	// and TEST_CASE("6") above still skips for the atomless case.
	TEST_CASE("bv_alternating_disjunctive_chain_six_levels") {
		CHECK( normalize_and_check(
			"all x ex y all z ex w all u ex v ((x:bv[8] < y:bv[8] &&"
			" y:bv[8] < z:bv[8]) || (z:bv[8] < w:bv[8] && w:bv[8] <"
			" u:bv[8]) || (u:bv[8] < v:bv[8] && v:bv[8] < x:bv[8])).",
			tau::wff_f) );
	}

	// Both polarities, and both quantifier orders, so a strategy change that
	// only ever answered F would not pass.
	TEST_CASE("bv_alternating_quantifier_polarities") {
		CHECK( normalize_and_check("all x ex y (x:bv[8] <= y:bv[8]).",
			tau::wff_t) );
		CHECK( normalize_and_check("ex x all y (x:bv[8] <= y:bv[8]).",
			tau::wff_t) );
		CHECK( normalize_and_check("all x ex y (x:bv[8] != y:bv[8]).",
			tau::wff_t) );
		CHECK( normalize_and_check("all x ex y (x:bv[8] < y:bv[8]).",
			tau::wff_f) );
		CHECK( normalize_and_check("all x ex y (x:bv[8] < y:bv[8] ||"
			" x:bv[8] = { 255 }:bv[8]).", tau::wff_t) );
	}

	// Quantified arithmetic keeps the default strategy's strengths: turning
	// cegqi-innermost off costs it at most ~2x, and these are the cases that
	// would suffer most if a future change reached for a strategy (such as
	// cegqi-nested-qe) that cannot handle them at all.
	TEST_CASE("bv_alternating_quantifier_arithmetic_unaffected") {
		CHECK( normalize_and_check("all x ex y (x:bv[32] * y:bv[32] ="
			" { 1 }:bv[32]).", tau::wff_f) );
		CHECK( normalize_and_check("all x ex y (x:bv[32] / y:bv[32] ="
			" { 2 }:bv[32]).", tau::wff_f) );
		CHECK( normalize_and_check("all x ex y (x:bv[64] + y:bv[64] ="
			" { 0 }:bv[64]).", tau::wff_t) );
		CHECK( normalize_and_check("all x (x:bv[32] % { 4 }:bv[32] <"
			" { 4 }:bv[32]).", tau::wff_t) );
	}
}

// Coverage for the normalization behaviours the 2026-07-30 review found
// unpinned (report items TC-3, NZ-6 and the open bitvector scopes listed in
// section 5.8).
TEST_SUITE("Normalizer bv undecidable and scoping") {

	// TC-3. The 21 bv test cases above all pin *decidable* formulas. This one
	// pins what happens when the closed bv scope cannot be decided at all: the
	// unresolved wff_ref is outside the cvc5 translator's reach, so the solver
	// shortcut does not apply and the quantifier must survive untouched rather
	// than collapsing to F. Normalization must also not abort.
	//
	// The route to that outcome changed with SO-2: `is_bv_solvable_formula` now
	// rejects the formula up front (it used to inspect only variable nodes, so
	// the ref's bv-typed arguments made the whole formula look solvable and the
	// failure surfaced as a "Failed to translate" log from inside the solver,
	// four times per normalization). The observable behaviour pinned here is
	// deliberately the same either way.
	TEST_CASE("undecidable closed bv scope keeps its quantifier") {
		tref fm = get_nso_rr("ex y ex x (x:bv[8] * y:bv[8] ="
			" { 1 }:bv[8] && q(x)).").value().main->get();
		REQUIRE( fm != nullptr );
		auto normalized = normalize_non_temp<node_t>(fm);
		REQUIRE( normalized.has_value() );
		tref res = normalized.value();
		REQUIRE( res != nullptr );
		CHECK( !tau::get(res).equals_F() );
		CHECK( !tau::get(res).equals_T() );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) != nullptr );
	}

	// NZ-6: the normal form drops a binder whose scope never mentions it.
	TEST_CASE("a vacuous binder is dropped") {
		tref fm = get_nso_rr("ex x (y = 0).").value().main->get();
		tref res = normalizer<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) == nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm).value() );
	}

	// AP-7. A pass must not descend into terms: tau_ba sub-trees carry their
	// own wff_ex/wff_all over I/O variables, which have to stay intact.
	// A pass that took those internal binders for its own would drop them or
	// rebuild the enclosing term, which additionally loses inference-assigned
	// bitwidths on bv-containing scopes.
	TEST_CASE("a tau_ba constant's internal binders are left intact") {
		const char* sample = "{ always (!i5[t] = <:x> || o5[t] = <:y>) } : tau = u[0].";
		// Give the constant its internal `always` binder, the shape the
		// normalizer actually produces for it (see TEST_CASE("8")).
		tref with_binder =
			normalizer<node_t>(get_nso_rr(sample).value()).value();
		REQUIRE( with_binder != nullptr );
		const std::string before = tau::get(with_binder).to_str();
		REQUIRE( before.find("{ always") != std::string::npos );
		tref res = normalizer<node_t>(with_binder).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).to_str() == before );
	}

	TEST_CASE("a vacuous universal binder is dropped too") {
		tref fm = get_nso_rr("all x (y = 0).").value().main->get();
		tref res = normalizer<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) == nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm).value() );
	}

	// p and q have no definition, so the quantifier over their argument stays.
	TEST_CASE("an independent conjunct is lifted, a dependent one is not") {
		tref fm = get_nso_rr("ex x (p(x) && z = 0).").value().main->get();
		tref res = normalizer<node_t>(fm).value();
		REQUIRE( res != nullptr );
		// z = 0 is out of the scope, so exactly one binder survives and the
		// lifted conjunct is a top-level conjunct.
		CHECK( tau::get(res).select_all(is_quantifier<node_t>).size() == 1 );
		CHECK( get_cnf_wff_clauses<node_t>(res).size() == 2 );
		// here the dependent one holds for x = 0, so only z = 0 is left
		fm = get_nso_rr("ex x (x y = 0 && z = 0).").value().main->get();
		res = normalizer<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).find_top(is_quantifier<node_t>) == nullptr );
		CHECK( are_nso_equivalent<node_t>(res, fm).value() );
	}

	TEST_CASE("nothing is lifted when every conjunct depends on the binder") {
		tref fm = get_nso_rr("ex x (p(x) && q(x)).").value().main->get();
		tref res = normalizer<node_t>(fm).value();
		REQUIRE( res != nullptr );
		CHECK( tau::get(res).select_all(is_quantifier<node_t>).size() == 1 );
		CHECK( get_cnf_wff_clauses<node_t>(res).size() == 1 );
	}

	// `ex x (x + y = 0)` is valid for every y, so closing the free variable
	// universally lets the solver settle it (the T direction). The F direction
	// -- `ex Y n` unsat -- had no test.
	TEST_CASE("open bv scope: the valid direction collapses to T") {
		CHECK( normalize_and_check("ex x (x:bv[8] + y:bv[8] ="
			" { 0 }:bv[8]).", tau::wff_t) );
	}

	TEST_CASE("open bv scope: the unsatisfiable direction collapses to F") {
		// x < x is false for every x and every y, so `ex Y n` is unsat.
		CHECK( normalize_and_check("ex x (x:bv[8] < x:bv[8] && y:bv[8] <"
			" y:bv[8]).", tau::wff_f) );
	}
}

// A bv arithmetic atom in a SIBLING DNF clause that shares free variables with
// atoms inside a quantified block must not keep the block's binder: the block
// alone (or with a disjoint-variable or non-arithmetic sibling) is eliminated.
// The pointwise-revision fallback ¬∃outs.(S∧U) ∨ (S∧U) produces exactly this
// configuration whenever S∧U carries bv arithmetic.
TEST_SUITE("Normalizer bv sibling-taint") {
	static bool normalizes_quantifier_free(const char* sample) {
		tref spec = tau::get(sample).value_or(nullptr);
		REQUIRE( spec != nullptr );
		// Use the api entry (inference + io_var resolution +
		// normalizer), the path the interpreter-built formulas take
		// and the one the R6 residues were observed through.
		auto res = api<node_t>::normalize_formula(spec);
		REQUIRE( res.has_value() );
		return tau::get(res.value()).find_top(
			is_quantifier<node_t>) == nullptr;
	}

	TEST_CASE("arithmetic block alone eliminates without blasting") {
		// One-point eliminable (∀b1 (A≠b1 ∨ b1≠C) ≡ A≠C) but the var
		// carries the `arithmetic` verdict, which the block core skips
		// with blasting off; reaches ex_subs through the dual retry.
		CHECK( normalizes_quantifier_free(
			"always (all b1 (i99[t]:bv[1] + i95[t]:bv[1] +"
			" { 1 }:bv[1] != b1:bv[1]"
			" || b1:bv[1] != i913[t]:bv[1])).") );
	}

	TEST_CASE("R6: sibling arithmetic sharing variables must not freeze"
		" the block")
	{
		// ∀b1 (i95+1 != b1 || i99+i93+i94 != b1) ≡ i95+1 != i99+i93+i94; the
		// sibling clause shares i99,i93,i94 with the block's atoms.
		CHECK( normalizes_quantifier_free(
			"always (i95[t]:bv[1] + { 1 }:bv[1] = o91[t]:bv[1]"
			" && (all b1 (i95[t]:bv[1] + { 1 }:bv[1] != b1:bv[1]"
			"  || i99[t]:bv[1] + i93[t]:bv[1] + i94[t]:bv[1] !="
			" b1:bv[1]))"
			" || i95[t]:bv[1] + { 1 }:bv[1] = o91[t]:bv[1]"
			" && i99[t]:bv[1] + i93[t]:bv[1] + i94[t]:bv[1] ="
			" o91[t]:bv[1]).") );
	}

	TEST_CASE("R6 nested: the ¬∃-fallback shape with a sharing sibling") {
		// The nested two-binder residue the pointwise-revision fallback
		// leaves behind (aux binders introduced by + decomposition).
		CHECK( normalizes_quantifier_free(
			"always (o91[t]:bv[1] = i91[t]:bv[1]"
			" && (all b3 (b3 != i91[t]:bv[1]"
			"  || (all b2, b1 (b1 != { 0 }:bv[1]"
			"   || (i92[t]:bv[1] & i91[t]:bv[1]'"
			"    | i92[t]:bv[1]' & i91[t]:bv[1]) != b2"
			"   || b3 != b2))))"
			" || o91[t]:bv[1] = i91[t]:bv[1]"
			" && i92[t]:bv[1] + i91[t]:bv[1] = i91[t]:bv[1]).") );
	}

	TEST_CASE("R5 guard: single clause with in-block arithmetic stays"
		" eliminated")
	{
		CHECK( normalizes_quantifier_free(
			"always (o91[t]:bv[1] = i91[t]:bv[1]"
			" && (all b1 (i99[t]:bv[1] + i95[t]:bv[1] + { 1 }:bv[1]"
			"  != b1:bv[1] || b1:bv[1] != i913[t]:bv[1]))).") );
	}

	TEST_CASE("R5 guard: sibling arithmetic on disjoint variables stays"
		" eliminated")
	{
		CHECK( normalizes_quantifier_free(
			"always (o91[t]:bv[1] = i91[t]:bv[1]"
			" && (all b3 (b3 != i91[t]:bv[1]"
			"  || (all b2, b1 (b1 != { 0 }:bv[1]"
			"   || (i92[t]:bv[1] & i91[t]:bv[1]'"
			"    | i92[t]:bv[1]' & i91[t]:bv[1]) != b2"
			"   || b3 != b2))))"
			" || o91[t]:bv[1] = i91[t]:bv[1]"
			" && i97[t]:bv[1] + i98[t]:bv[1] = i97[t]:bv[1]).") );
	}
}

// A bitvector cast is arithmetic to the normalizer, exactly like `+` or
// `<<`: its operand and result live at different widths, so an equation
// containing one must be left to the bitvector solver and never
// Boole-decomposed. Decomposing `(bv[16]) x:bv[8] = c` used to produce a
// mixed-width `x & { 255 }:bv[16] & 1 & 1 = c` that no back-end could read.
TEST_SUITE("Normalizer bv cast") {

	TEST_CASE("widening cast equation is kept as an atom") {
		CHECK( normalize_and_check("(bv[16]) x:bv[8] = { 5 }:bv[16].",
			"(bv[16]) x:bv[8] = { 5 }:bv[16]") );
	}

	TEST_CASE("narrowing cast equation is kept as an atom") {
		CHECK( normalize_and_check("(bv[8]) x:bv[16] = { 7 }:bv[8].",
			"(bv[8]) x:bv[16] = { 7 }:bv[8]") );
	}

	TEST_CASE("cast under an operator is kept as an atom") {
		CHECK( normalize_and_check(
			"((bv[16]) x:bv[8]) * { 5 }:bv[16] = { 10 }:bv[16].",
			"{ 5 }:bv[16]*(bv[16]) x:bv[8] = { 10 }:bv[16]") );
	}

	// Closed cast equations are decided, not merely preserved.
	TEST_CASE("closed widening cast equations are decided") {
		CHECK( normalize_and_check("ex x ((bv[16]) x:bv[8] = { 5 }:bv[16]).", tau::wff_t) );
		CHECK( normalize_and_check("ex x ((bv[16]) x:bv[8] = { 256 }:bv[16]).", tau::wff_f) );
		CHECK( normalize_and_check("all x ((bv[16]) x:bv[8] <= { 255 }:bv[16]).", tau::wff_t) );
		// the operand's width may come from the binder instead
		CHECK( normalize_and_check("ex x:bv[8] ((bv[16]) x = { 5 }:bv[16]).", tau::wff_t) );
		CHECK( normalize_and_check("ex x:bv[8] ((bv[16]) x = { 256 }:bv[16]).", tau::wff_f) );
	}
}

// Same-precedence bitvector operators chain left to right, as in C and
// SMT-LIB. The grammar used to exclude only the operator itself from its
// right operand, so a chain of *different* operators at one level was
// ambiguous and resolved by the order the alternatives are listed in --
// `a*b/c` parsed as `a*(b/c)` (0 for the #86 percentage), `a%b*c` as
// `a%(b*c)`, `a>>b<<c` as `a>>(b<<c)`, while `a/b*c` happened to be left.
TEST_SUITE("Normalizer bv arithmetic associativity") {

	TEST_CASE("multiplicative level is left-associative") {
		CHECK( normalize_and_check("x:bv[48] = { 3355444 }:bv[48] * { 5 }:bv[48] / { 100 }:bv[48].",
			"x = { 167772 }:bv[48]") );
		CHECK( normalize_and_check("x:bv[16] = { 7 }:bv[16] % { 4 }:bv[16] * { 2 }:bv[16].",
			"x = { 6 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 100 }:bv[16] / { 5 }:bv[16] * { 2 }:bv[16].",
			"x = { 40 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 3 }:bv[16] * { 4 }:bv[16] % { 5 }:bv[16].",
			"x = { 2 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 100 }:bv[16] / { 5 }:bv[16] / { 2 }:bv[16].",
			"x = { 10 }:bv[16]") );
	}

	TEST_CASE("additive level is left-associative") {
		CHECK( normalize_and_check("x:bv[16] = { 100 }:bv[16] - { 30 }:bv[16] + { 5 }:bv[16].",
			"x = { 75 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 100 }:bv[16] - { 30 }:bv[16] - { 5 }:bv[16].",
			"x = { 65 }:bv[16]") );
	}

	TEST_CASE("shift level is left-associative") {
		CHECK( normalize_and_check("x:bv[16] = { 8 }:bv[16] >> { 1 }:bv[16] << { 2 }:bv[16].",
			"x = { 16 }:bv[16]") );
	}

	TEST_CASE("precedence between levels is unchanged") {
		CHECK( normalize_and_check("x:bv[16] = { 2 }:bv[16] * { 3 }:bv[16] + { 4 }:bv[16].",
			"x = { 10 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 10 }:bv[16] - { 2 }:bv[16] * { 3 }:bv[16].",
			"x = { 4 }:bv[16]") );
		CHECK( normalize_and_check("x:bv[16] = { 20 }:bv[16] / { 2 }:bv[16] + { 3 }:bv[16].",
			"x = { 13 }:bv[16]") );
		// shifts bind looser than + (as in C)
		CHECK( normalize_and_check("x:bv[16] = { 1 }:bv[16] << { 2 }:bv[16] + { 1 }:bv[16].",
			"x = { 8 }:bv[16]") );
	}

	// `(bv[N]) y & ...` used to parse `(bv[N])` as the parenthesised
	// io-variable `bv[N]` juxtaposed with y (juxtaposition is bf_and).
	TEST_CASE("a bare cast is not an io variable named bv") {
		CHECK( normalize_and_check("x:bv[48] = (bv[48]) { 16777215 }:bv[24] & { 5 }:bv[48].",
			"x = { 5 }:bv[48]") );
		CHECK( normalize_and_check("x:bv[48] = (bv[48]) { 16777215 }:bv[24] | { 16 }:bv[48].",
			"x = { 16777215 }:bv[48]") );
	}
}

// Equations pinning one variable of a one-bit type to both of its values are
// a tautology, exclusions of both a contradiction; a wider type is left as
// written.
TEST_SUITE("Normalizer modular value cover") {
	static tref normalized(const char* sample) {
		auto nso_rr = get_nso_rr(sample);
		REQUIRE( nso_rr.has_value() );
		auto res = normalizer<node_t>(nso_rr.value());
		REQUIRE( res.has_value() );
		return res.value();
	}
	static bool is_T(const char* sample) {
		return tau::get(normalized(sample)).equals_T();
	}
	static bool is_F(const char* sample) {
		return tau::get(normalized(sample)).equals_F();
	}
	// Neither folded nor otherwise decided: both comparisons survive.
	static bool kept(const char* sample) {
		tref r = normalized(sample);
		return !tau::get(r).equals_T() && !tau::get(r).equals_F()
			&& tau::get(r).select_all(is<node_t, tau::bf_eq>).size()
				+ tau::get(r).select_all(is<node_t, tau::bf_neq>)
					.size() == 2;
	}

	TEST_CASE("bv[1]: both values of a free variable") {
		CHECK( is_T("x:bv[1] = 1 || x:bv[1] = 0.") );
		CHECK( is_T("x:bv[1] = 0 || x:bv[1] = 1.") );
		CHECK( is_T("x:bv[1] = { 1 }:bv[1] || x:bv[1] = { 0 }:bv[1].") );
	}
	TEST_CASE("bv[1]: both values of a stream") {
		CHECK( is_T("o1[t]:bv[1] = 1 || o1[t]:bv[1] = 0.") );
	}
	TEST_CASE("bv[1]: inside a larger disjunction and conjunction") {
		CHECK( is_T("x:bv[1] = 1 || y:bv[1] = 0 || x:bv[1] = 0.") );
		tref r = normalized("(x:bv[1] = 1 || x:bv[1] = 0) && y:bv[1] = 0.");
		CHECK( tau::get(r).select_all(is<node_t, tau::bf_eq>).size() == 1 );
	}
	TEST_CASE("bv[1]: the duals") {
		CHECK( is_F("x:bv[1] = 1 && x:bv[1] = 0.") );
		CHECK( is_F("x:bv[1] != 1 && x:bv[1] != 0.") );
		CHECK( is_T("x:bv[1] != 1 || x:bv[1] != 0.") );
	}
	TEST_CASE("not every value is covered") {
		CHECK( kept("x:bv[8] = 1 || x:bv[8] = 0.") );
		CHECK( kept("x:bv[2] = { 1 }:bv[2] || x:bv[2] = { 2 }:bv[2].") );
	}
	TEST_CASE("two variables") {
		CHECK( kept("x:bv[1] = 1 || y:bv[1] = 0.") );
	}
	TEST_CASE("mixed types") {
		CHECK( kept("x:bv[1] = 1 || y:bv[8] = 0.") );
	}
	TEST_CASE("a type without modular semantics") {
		CHECK( kept("x:sbf = 1 || x:sbf = 0.") );
	}
}

TEST_SUITE("Normalizer entry points") {

	static tref main_of(const char* sample) {
		return get_nso_rr(sample).value().main->get();
	}

	template <typename R>
	static bool invalid(const R& res) {
		return !res.has_value()
			&& report_has_code(res.report(), code::invalid_argument);
	}

	TEST_CASE("a null formula is an invalid argument") {
		CHECK( invalid(normalize<node_t>(nullptr)) );
		CHECK( invalid(normalize_non_temp<node_t>(nullptr)) );
		CHECK( invalid(normalize_with_temp_simp<node_t>(nullptr)) );
		CHECK( invalid(normalizer<node_t>(static_cast<tref>(nullptr))) );
		CHECK( invalid(has_no_boolean_combs_of_models<node_t>(nullptr)) );
		CHECK( invalid(is_non_temp_nso_satisfiable<node_t>(nullptr)) );
		CHECK( invalid(is_non_temp_nso_unsat<node_t>(nullptr)) );
		CHECK( invalid(is_nso_impl<node_t>(nullptr, tau::_T())) );
		CHECK( invalid(is_nso_impl<node_t>(tau::_T(), nullptr)) );
	}

	TEST_CASE("are_nso_equivalent compares references by their call") {
		tref px = main_of("p(x).");
		tref qx = main_of("q(x).");
		tref eq = main_of("x = 0.");
		CHECK( are_nso_equivalent<node_t>(px, main_of("p(x).")).value() );
		CHECK( !are_nso_equivalent<node_t>(px, qx).value() );
		CHECK( !are_nso_equivalent<node_t>(px, eq).value() );
		CHECK( !are_nso_equivalent<node_t>(eq, px).value() );
	}

	TEST_CASE("are_nso_equivalent tells calls with different arguments apart") {
		CHECK( !are_nso_equivalent<node_t>(main_of("p(x)."),
			main_of("p(y).")).value() );
		CHECK( are_nso_equivalent<node_t>(main_of("p(x)."),
			main_of("p(x).")).value() );
	}

	// A call under a single-child operator is not the call: comparing
	// only the calls the two formulas reach made !p(x) equivalent to p(x).
	TEST_CASE("are_nso_equivalent tells a negated call from the call") {
		tref px = main_of("p(x).");
		tref npx = main_of("!p(x).");
		CHECK( !are_nso_equivalent<node_t>(npx, px).value() );
		CHECK( !are_nso_equivalent<node_t>(px, npx).value() );
		CHECK( are_nso_equivalent<node_t>(npx, main_of("!p(x).")).value() );
		CHECK( !are_nso_equivalent<node_t>(npx, main_of("!q(x).")).value() );
	}

	// A call no rule resolves is a value of its own: the two formulas are
	// equivalent for every value of p(x). Compared as a tree, a formula
	// that is a call was "not equivalent" to every other tree.
	TEST_CASE("are_nso_equivalent reads a call as any value") {
		tref px = main_of("p(x).");
		tref split = main_of("(p(x) && x = 0) || (p(x) && x != 0).");
		REQUIRE( tau::get(px) != tau::get(split) );
		auto eq = are_nso_equivalent<node_t>(split, px);
		REQUIRE( eq.has_value() );
		CHECK( eq.value() );
		auto qe = are_nso_equivalent<node_t>(split, main_of("q(x)."));
		REQUIRE( qe.has_value() );
		CHECK( !qe.value() );
	}

	// g(y) = g(0)y' | g(1)y holds for a Boolean function g. A definition of g can apply
	// an operator to y, and then it does not. So the two are neither the same
	// nor different.
	TEST_CASE("are_bf_equal leaves a call and its Boole expansion open") {
		tref fm = main_of("g(y:sbf) = 0:sbf.");
		tref call = tau::get(fm).find_top(is_child<node_t, tau::bf_ref>);
		REQUIRE( call != nullptr );
		tref y = tau::get(call).find_top(is_child<node_t, tau::variable>);
		REQUIRE( y != nullptr );
		const size_t type = tau::get(call).get_ba_type();
		tref at0 = rewriter::replace<node_t>(call, y, tau::_0(type));
		tref at1 = rewriter::replace<node_t>(call, y, tau::_1(type));
		tref expansion = tau::build_bf_or(
			tau::build_bf_and(at0, tau::build_bf_neg(y)),
			tau::build_bf_and(at1, y));
		CHECK( are_bf_equal<node_t>(call, expansion).has_error() );
		// g(y) and g(0) differ where g is the identity
		auto ne = are_bf_equal<node_t>(call, at0);
		REQUIRE( ne.has_value() );
		CHECK( !ne.value() );
	}

	// g(0) & g(1)' is not 0: it is 1 where g is the complement. No meaning
	// tried before (each call a value of its own, the constants, the
	// projections) told the two apart, and the equality was an error. Its
	// values at 0 and 1 tell them apart.
	TEST_CASE("are_bf_equal reads calls by their corners") {
		tref fm = main_of("g(y:sbf) = 0:sbf.");
		tref call = tau::get(fm).find_top(is_child<node_t, tau::bf_ref>);
		REQUIRE( call != nullptr );
		tref y = tau::get(call).find_top(is_child<node_t, tau::variable>);
		REQUIRE( y != nullptr );
		const size_t type = tau::get(call).get_ba_type();
		tref at0 = rewriter::replace<node_t>(call, y, tau::_0(type));
		tref at1 = rewriter::replace<node_t>(call, y, tau::_1(type));
		tref diff = tau::build_bf_and(at0, tau::build_bf_neg(at1));
		auto ne = are_bf_equal<node_t>(diff, tau::_0(type));
		REQUIRE( ne.has_value() );
		CHECK( !ne.value() );
		// the same value, written as a complement
		auto eq = are_bf_equal<node_t>(diff,
			tau::build_bf_neg(tau::build_bf_or(tau::build_bf_neg(at0),
				at1)));
		REQUIRE( eq.has_value() );
		CHECK( eq.value() );
	}

	// x > 13 is x !< 14 on bv[8]; the arithmetic atom stays as it is.
	TEST_CASE("a quantifier-free bv formula is simplified in place") {
		CHECK( normalize_and_check_mod_and_or(
			"x:bv[8] + y:bv[8] = { 77 }:bv[8] && x:bv[8] > { 13 }:bv[8].",
			"y:bv[8] + x:bv[8] = { 77 }:bv[8] && x:bv[8] !< { 14 }:bv[8]") );
	}

	// A functional quantifier over arithmetic stays a binder; its bound
	// variable is not the free variable of the same name next to it.
	TEST_CASE("a functional quantifier over arithmetic keeps its body") {
		auto r = normalize_non_temp<node_t>(main_of("y:bv[8] = 0 && "
			"x:bv[8] = fall z:bv[8] (z * { 2 }:bv[8])."));
		REQUIRE( r.has_value() );
		CHECK( tau::get(r.value()).find_top(is<node_t, tau::bf_mul>) );
	}

	TEST_CASE("a functional quantifier does not capture a free variable of "
		"its name")
	{
		auto fall_r = normalize_non_temp<node_t>(main_of("y:bv[8] = 0 && "
			"x:bv[8] = fall y:bv[8] (y * { 2 }:bv[8])."));
		REQUIRE( fall_r.has_value() );
		CHECK( tau::get(fall_r.value()).find_top(is<node_t, tau::bf_mul>) );
		auto fex_r = normalize_non_temp<node_t>(main_of("y:bv[8] = 0 && "
			"x:bv[8] = fex y:bv[8] (y + { 1 }:bv[8])."));
		REQUIRE( fex_r.has_value() );
		CHECK( tau::get(fex_r.value()).find_top(is<node_t, tau::bf_add>) );
	}

	// A closed formula over a functional quantifier with arithmetic is
	// decided, at every width: the solver takes fex as the join and fall as
	// the meet of the body over the values of the variable, bit by bit.
	TEST_CASE("a closed formula over a functional quantifier is decided") {
		struct sample { const char* fm; bool value; };
		for (const auto& [fm, value] : {
			// x + b takes every value as x does
			sample{ "ex b:bv[4] (fex x (x + b:bv[4])) = 0.", false },
			sample{ "all b:bv[4] (fex x (x + b:bv[4])) != 0.", true },
			sample{ "all b:bv[2] (fall x (x + b:bv[2])) = 0.", true },
			// x * b is 0 for every x exactly when b is 0
			sample{ "ex b:bv[8] (fex x (x * b:bv[8])) = 0.", true },
			sample{ "all b:bv[8] (fex x (x * b:bv[8])) = 0.", false },
			// the even values: every bit but the lowest
			sample{ "(fex x (x * { 2 }:bv[16])) = { 65534 }:bv[16].",
				true },
			sample{ "(fex x (x * { 2 }:bv[32]))"
				" = { 4294967294 }:bv[32].", true },
			sample{ "(fall x (x + { 1 }:bv[32])) = 0.", true },
			// nested, and under min
			sample{ "(fall y (fex x (x * y:bv[4]))) = 0.", true },
			sample{ "(fex x min(x:bv[4], { 5 }:bv[4])) = { 7 }:bv[4].",
				true } })
		{
			CAPTURE(fm);
			auto r = normalize_non_temp<node_t>(main_of(fm));
			REQUIRE( r.has_value() );
			CHECK( tau::get(r.value()).equals_T() == value );
			CHECK( tau::get(r.value()).equals_F() == !value );
		}
	}

	// The number of nodes of a report whose message holds @p text.
	static size_t count_messages(const report& rep, std::string_view text) {
		size_t n = 0;
		for (const auto& node : rep.nodes())
			if (rep.str(node.key).find(text) != std::string_view::npos)
				++n;
		return n;
	}

	TEST_CASE("both normal forms look before walking and walk again after a clear") {
		scoped_value counting(rule_counting, true);
		for (auto ask : { &normalize<node_t>, &normalize_non_temp<node_t> }) {
			tau::clear_caches();
			const tref fm = main_of("ex x:sbf (x = 0).");
			for (int i = 0; i < 3; ++i) {
				if (i == 2) tau::clear_caches();
				auto r = ask(fm);
				REQUIRE( r.has_value() );
				CHECK( tau::get(r.value()).equals_T() ); // witness 0
#ifdef TAU_CACHE
				if (i == 1) {
					CHECK( count_messages(r.report(), "normalization walks") == 0 );
					REQUIRE( count_messages(r.report(), "normalization hits") == 1 );
					CHECK( r.report().nodes().back().value == 1 );
					continue;
				}
#endif
				CHECK( count_messages(r.report(), "normalization walks") == 1 );
			}
		}
	}

	TEST_CASE("a widened hit fills only the incoming reading that asked") {
		scoped_value counting(rule_counting, true);
		scoped_value widen(bv_widening, false);
		rounding_mode_scope even(float_core::rounding::even);
		use_hooks_guard<node_t> hooks(true);
		bv_widening_pass_scope inside; // holds_folds stays false as widening changes
		tau::clear_caches();
		// All these readings give T. Each new one must walk once, even
		// when the widened formula already has an answer.
		for (int i = 0; i < 4; ++i) {
			if (i == 1) tau::use_hooks = false;
			if (i == 2) rounding_mode = float_core::rounding::up;
			if (i == 3) bv_widening = true;
			auto first = normalize_non_temp<node_t>(tau::_T());
			auto again = normalize_non_temp<node_t>(tau::_T());
			REQUIRE( first.has_value() );
			REQUIRE( again.has_value() );
			CHECK( first.value() == tau::_T() );
			CHECK( again.value() == tau::_T() );
			CHECK( count_messages(first.report(), "normalization walks") == 1 );
#ifdef TAU_CACHE
			if (i) CHECK( count_messages(first.report(), "anti_prenex") == 0 );
			CHECK( count_messages(again.report(), "normalization walks") == 0 );
			CHECK( count_messages(again.report(), "normalization hits") == 1 );
#endif
		}
	}

	TEST_CASE("a warm product still needs 16 bits outside a widening pass") {
		scoped_value widen(bv_widening, true);
		scoped_value cap(bv_max_width, size_t{16});
		const tref fm = parse_wff_or_fail("o:bv[8] = x * y");
		for (auto ask : { &normalize<node_t>, &normalize_non_temp<node_t> }) {
			tau::clear_caches();
			REQUIRE( ask(fm).has_value() ); // 255 * 255 = 65025
			scoped_value lower(bv_max_width, size_t{12});
			{
				bv_widening_pass_scope inside;
				REQUIRE( ask(fm).has_value() );
			}
			for (int i = 0; i < 2; ++i) {
				auto r = ask(fm);
				CHECK_FALSE( r.has_value() );
				CHECK( report_has_code(r.report(), code::out_of_range) );
				CHECK( report_attr_value(r.report(), tau_lang::label::width) == 16 );
			}
		}
	}

#ifdef TAU_PACK_HAS_BA_TAU
	TEST_CASE("a tau fold still runs inside a played step and after it") {
		scoped_value counting(rule_counting, true);
		for (auto text : { "x:tau = { G (o1[t]:bv[1] = 0) }:tau'",
			"x:tau = { G (o1[t]:bv[1] = 0) }:tau & { G (o2[t]:bv[1] = 1) }:tau" }) {
			const tref fm = parse_wff_or_fail(text, false);
			tau::clear_caches();
			for (int i = 0; i < 3; ++i) {
				scoped_value step(run_values_depth, unsigned(i == 1));
				scoped_value update(run_update_depth, unsigned(i == 1));
				auto r = normalize_non_temp<node_t>(fm);
				REQUIRE( r.has_value() );
				CHECK( count_messages(r.report(), "normalization walks") == 1 );
			}
		}
	}
#endif

	TEST_CASE("a cast failure left for the caller warns on every normalization") {
		scoped_value waiting(pending_report(), report{});
		scoped_value widen(bv_widening, false);
		scoped_value counting(rule_counting, true);
		tau::clear_caches();
		// Complementing 5 rebuilds the cast. Its target has no width.
		// The other disjunct decides the formula regardless of the cast.
		tref fm;
		{
			use_hooks_guard<node_t> off(false);
			const size_t bare = get_ba_type_id<node_t>(
				tau::get(tau::typed, tau::get(tau::type, "bv")));
			const tref c = parse_bf_or_fail("{5}:bv[8]", false);
			const tref cast = build_bf_cast<node_t>(tau::build_bf_neg(c), bare);
			// build_wff_or would discard the second operand even with hooks off.
			fm = tau::get(tau::wff, tau::get(tau::wff_or, tau::_T(),
				tau::build_bf_eq(cast, cast)));
		}
		for (int i = 0; i < 2; ++i) {
			auto r = normalize_non_temp<node_t>(fm);
			REQUIRE( r.has_value() );
			CHECK( tau::get(r.value()).equals_T() );
			append_pending_report(r);
			CHECK( report_has_code(r.report(), code::warning) );
			CHECK( count_messages(r.report(), "no explicit bitwidth") > 0 );
			CHECK( count_messages(r.report(), "normalization walks") == 1 );
		}
	}

#ifdef TAU_CACHE
	TEST_CASE("a saved warning replays without the work of a nested normalization") {
		scoped_value counting(rule_counting, true);
		tau::clear_caches();
		// Supply a warning on a successful answer, even when every solver
		// is available. The outer computation includes one inner walk.
		constexpr auto work = [](tref fm, result<tref> r) -> result<tref> {
			TAU_TRY(tref v, normalize_non_temp<node_t>(fm));
			r.warning("test warning");
			return r.with_value(v);
		};
		for (int i = 0; i < 3; ++i) {
			rounding_mode_scope mode(i ? float_core::rounding::up : float_core::rounding::even);
			auto r = normalize_entry<node_t, false, work>(tau::_T());
			REQUIRE( r.has_value() );
			CHECK( count_messages(r.report(), "test warning") == 1 );
			CHECK( count_messages(r.report(), "normalization walks") == size_t(i != 2) );
			CHECK( count_messages(r.report(), "normalization hits") == size_t(i == 2) );
			REQUIRE_FALSE( r.report().nodes().empty() );
			CHECK( r.report().nodes().back().value == (i ? 1 : 2) );
		}
	}

	TEST_CASE("a decision after a timeout cannot replay the timeout") {
		scoped_value counting(rule_counting, true);
		tau::clear_caches();
		constexpr auto work = [](tref fm, result<tref> r) -> result<tref> {
			if (anti_prenexing::time_limit_sec)
				r.warning("cut off", {{ tau_lang::label::timeout, size_t{0} }});
			return r.with_value(fm);
		};
		for (int i = 0; i < 3; ++i) {
			scoped_value limit(anti_prenexing::time_limit_sec, i == 0 ? 1 : 0);
			auto r = normalize_entry<node_t, false, work>(tau::_T());
			REQUIRE( r.has_value() );
			CHECK( count_messages(r.report(), "cut off") == size_t(i == 0) );
			CHECK( count_messages(r.report(), "normalization walks") == size_t(i < 2) );
		}
	}

	TEST_CASE("incoming values and reports obey limits, collection and clear") {
		using memo = normalization_cache<node_t, true>;
		const memo cache;
		report messages;
		messages.warning("test warning");
		{
			const auto held = tau::geth(parse_wff_or_fail("x:bv[17] = {391}:bv[17]", false));
			const memo::key key{ held->get(), {true, rounding_mode, {}} };
			const tref value = tau::_T();
			{
				time_budget_handled budget;
				note_time_budget_exhausted("cut off");
				cache.keep(key, value, messages);
			}
			{
				scoped_value full(bdd_node_table_exhausted, true);
				cache.keep(key, value, messages);
			}
			{
				scoped_value stopped(limits().reached, limit_kind::memory);
				cache.keep(key, value, messages);
			}
			CHECK( cache.values.empty() );
			CHECK( cache.reports.empty() );
			cache.keep(key, value, messages);
			tau::clear_caches();
			CHECK( cache.values.empty() );
			CHECK( cache.reports.empty() );
			cache.keep(key, value, messages);
			do_gc();
			CHECK( cache.values.size() == 1 );
			CHECK( cache.reports.size() == 1 );
		}
		do_gc();
		CHECK( cache.values.empty() );
		CHECK( cache.reports.empty() );
	}
#endif

	// block-max-rounds bounds the older elimination alone and has no effect
	// here (README, the table of options): the formula is decided, by both
	// calls, and neither tells of a limit.
	TEST_CASE("block-max-rounds neither keeps a quantifier nor warns") {
		const char* sample = "ex x:sbf (x a:sbf = 0 && "
			"all y:sbf (x y = 0 || y != 0)).";
		const size_t saved = block_max_rounds;
		tau::clear_caches();
		block_max_rounds = 1;
		auto first = normalize_non_temp<node_t>(main_of(sample));
		auto again = normalize_non_temp<node_t>(main_of(sample));
		block_max_rounds = saved;
		tau::clear_caches();
		REQUIRE( first.has_value() );
		REQUIRE( again.has_value() );
		CHECK( tau::get(first.value()).equals_T() );
		CHECK( first.value() == again.value() );
		CHECK( count_messages(first.report(), "limit of") == 0 );
		CHECK( count_messages(again.report(), "limit of") == 0 );
	}

	// Control: without a limit reached nothing is told on either call, and
	// the answer of the repeated call is the answer of the first.
	TEST_CASE("a cache hit adds no warning when the first call had none") {
		const char* sample = "ex x:sbf (x a:sbf = 0 && "
			"all y:sbf (x y = 0 || y != 0)).";
		tau::clear_caches();
		auto first = normalize_non_temp<node_t>(main_of(sample));
		auto again = normalize_non_temp<node_t>(main_of(sample));
		tau::clear_caches();
		REQUIRE( first.has_value() );
		REQUIRE( again.has_value() );
		CHECK( first.value() == again.value() );
		CHECK( count_messages(first.report(), "limit of") == 0 );
		CHECK( count_messages(again.report(), "limit of") == 0 );
		// The timings and the counts of the first computation are work the
		// hit does not do again: a caller that asks the same question many
		// times, as the data game does for each value of a comparison, and
		// keeps each report would hold a copy of them for every hit.
		CHECK( !first.report().nodes().empty() );
#ifdef TAU_CACHE
		CHECK( again.report().nodes().empty() );
#endif
	}
}
