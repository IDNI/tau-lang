// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "heuristics/syntactic_path_simplification.h"

// ── The eager sweeps as they were before stage 1, kept for the differential test ──

namespace legacy {

using namespace idni::tau_lang;

/**
 * @internal
 * @brief Per-conjunction-path contradiction detection for wff: within each
 * top-level `wff_and`, collects each conjunct as a `true`/`false`
 * assignment (treating a bare atom as `true`, a negated atom as `false`),
 * substitutes them into the rest of the conjunction, and collapses to `F`
 * if any conjunct contradicts another. Does not descend into `wff_or` or
 * push negations.
 * @tparam node Tree node type.
 * @param root Formula to scan.
 * @return @p root with contradictory conjunctions collapsed to `F`.
 *
 * @par Example
 * @code{.cpp}
 * // "x = 0 && !(x = 0)" collapses to F (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp:62-66).
 * tref fm = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
 * tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
 * CHECK( tau::get(res).equals_F() );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_wff(tref root) {
	using tau = tree<node>;
	tref skip = nullptr;
	// A conjunction whose conjuncts yield no assignment cannot yield one
	// at any nested wff_and of its own flattening either: their conjuncts
	// are a subset. Mark those nested nodes done once, or the conjuncts
	// of a k-chain get re-collected at each of its k spine nodes.
	//
	// Invariant this relies on: mark_spine visits exactly the wff nodes
	// that get_cnf_wff_clauses (get_leaves along the wff_and spine)
	// descends through, so a marked node's conjuncts are a subset of
	// the marking node's. Both walk the same spine: a wff whose child
	// is wff_and, then that wff_and's children. If one of them changes,
	// the other must follow; the debug check below catches a drift.
	std::unordered_set<tref> done;
	auto mark_spine = [&done](auto&& self, tref m) -> void {
		if (!tau::get(m).is(tau::wff)) return;
		if (!tau::get(m)[0].is(tau::wff_and)) return;
		if (!done.insert(m).second) return;
		for (tref c : tau::get(m)[0].children()) self(self, c);
	};
	auto down = [&skip, &done, &mark_spine](tref n) {
		// Skip intermediate nodes
		if (!tau::get(n).is(tau::wff)) return n;
		if (done.count(n)) {
			// A marked node must yield no assumption: every conjunct
			// of its flattening is a disjunction (the only conjuncts
			// the loop below skips).
			DBG(for (tref l : get_cnf_wff_clauses<node>(n))
				assert(tau::get(l).child_is(tau::wff_or));)
			return n;
		}
		const tau& t_n = tau::get(n)[0];
		// Skip or
		if (t_n.is(tau::wff_or))
			return n;
		// If no conjunction is found, no simplification is possible
		if (!t_n.is(tau::wff_and)) return n;
		subtree_map<node, tref> assignments;
		// Get all conjuncted assumptions
		for (tref l : get_cnf_wff_clauses<node>(n)) {
			if (tau::get(l).child_is(tau::wff_or))
				continue;
			// Treat subtree l as variable
			if (tau::get(l).child_is(tau::wff_neg))
				assignments.emplace(tau::trim2(l), _F<node>());
			else assignments.emplace( l, _T<node>());
		}
		if (assignments.empty()) mark_spine(mark_spine, n);
		tref simp = rewriter::replace(n, assignments);
		// If simp is false, current branch is not sat
		if (tau::get(simp).equals_F()) {
			// Remove branch
			return _F<node>();
		}
		// Rebuild assumptions
		trefs sorted_assms;
		sorted_assms.reserve(assignments.size());
		for (auto [v, k] : assignments)
			if (k == tau::_F())
				sorted_assms.push_back(tau::build_wff_neg(v));
			else sorted_assms.push_back(v);
		// Canonical sorting
		std::ranges::stable_sort(sorted_assms,
			syntactic_path_simplification_wff_comp<node>);
		tref assms = tau::build_wff_and(sorted_assms);
		// Make sure to not revisit built assumptions
		if (tau::get(simp) == get_T<node>())
			skip = tau::get(assms).first();
		else skip = assms;
		// Conjunct assumptions with simplified tree
		return tau::build_wff_and(assms, simp);
	};
	auto visit = [&skip](tref n) {
		if (skip != nullptr && tau::get(n) == tau::get(skip))
			return skip = nullptr, false;
		return is_formula<node>(n);
	};
	return pre_order<node>(root).apply_unique(down, visit);
}

/**
 * @internal
 * @brief The bf-term analog of `syntactic_path_simplification_simplify_wff`:
 * within each top-level `bf_and`, collects factor/negated-factor
 * assignments and collapses to `0` if a contradiction (a factor and its
 * negation both present) is found. Does not descend into `bf_or`.
 * @tparam node Tree node type.
 * @param root Boolean term to scan.
 * @return @p root with contradictory conjunctions collapsed to `0`.
 *
 * @par Example
 * @code{.cpp}
 * // "x & x'" collapses to 0 (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp:111-115).
 * tref fm = get_bf_nso_rr("", "x & x'").value().main->get();
 * tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
 * CHECK( tau::get(res).equals_0() );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_bf(tref root) {
	using tau = tree<node>;
	tref skip = nullptr;
	auto down = [&skip](tref n) {
		// Skip intermediate nodes
		if (!tau::get(n).is(tau::bf)) return n;
		const tau& t_n = tau::get(n)[0];
		// Skip or and xor
		if (t_n.is(tau::bf_or) || t_n.is(tau::bf_xor))
			return n;
		// If no conjunction is found, no simplification is possible
		if (!t_n.is(tau::bf_and)) return n;
		subtree_map<node, tref> assignments;
		// Get all conjuncted assumptions
		for (tref l : get_cnf_bf_clauses<node>(n)) {
			if (tau::get(l).child_is(tau::bf_or))
				continue;
			if (tau::get(l).child_is(tau::bf_xor))
				continue;
			// Treat subtree l as variable
			if (tau::get(l).child_is(tau::bf_neg))
				assignments.emplace(tau::trim2(l),
					_0<node>(find_ba_type<node>(l)));
			else assignments.emplace( l,
				_1<node>(find_ba_type<node>(l)));
		}
		tref simp = rewriter::replace_if(n, assignments,
			while_is_boolean_operation<node>);
		// If simp is false, current branch is not sat
		if (tau::get(simp).equals_0()) {
			// Remove branch
			return simp;
		}
		// Rebuild assumptions
		trefs sorted_assms (assignments.size());
		// Canonical sorting
		std::ranges::partial_sort_copy(std::views::keys(assignments),
			sorted_assms, tau::subtree_less);
		tref assms = _1<node>(find_ba_type<node>(n));
		for (tref a : sorted_assms) {
			assms = tau::get(assignments[a]).equals_1()
					? tau::build_bf_and(assms, a)
					: tau::build_bf_and(assms,
						tau::build_bf_neg(a));
		}
		// Make sure to not revisit built assumptions
		if (tau::get(simp).equals_1())
			skip = tau::get(assms).first();
		else skip = assms;
		// Conjunct assumptions with simplified tree
		return tau::build_bf_and(assms, simp);
	};
	auto visit = [&](tref n) {
		if (skip != nullptr && tau::get(n) == tau::get(skip))
			return skip = nullptr, false;
		return is_boolean_operation<node>(n) || is<node, tau::bf>(n);
	};
	return pre_order<node>(root).apply_unique(down, visit);
}


// The main entry before stage 2, over the legacy sweeps above.
template <NodeType node>
tref syntactic_path_simplification(tref fm) {
	using tau = tree<node>;
	auto memo = [](tref r) { return r; };
	tref res = nullptr;
	if (tau::get(fm).is_term()) {
		if (tau::get(fm).equals_0() || tau::get(fm).equals_1())
			return memo(fm);
		// Resolve contradictions
		fm = push_negation_in<node, false>(fm);
		fm = syntactic_path_simplification_simplify_bf<node>(fm);
		// Resolve tautologies
		fm = push_negation_in<node, false>(tau::build_bf_neg(fm));
		fm = syntactic_path_simplification_simplify_bf<node>(fm);
		res = push_negation_in<node, false>(tau::build_bf_neg(fm));
	} else {
		if (tau::get(fm).equals_F() || tau::get(fm).equals_T())
			return memo(fm);
		// Resolve contradictions
		fm = normalize_atomic_formula_operators<node>(to_nnf<node>(fm));
		fm = syntactic_path_simplification_simplify_wff<node>(fm);
		// Resolve tautologies
		fm = normalize_atomic_formula_operators<node>(to_nnf<node>(tau::build_wff_neg(fm)));
		fm = syntactic_path_simplification_simplify_wff<node>(fm);
		res = to_nnf<node>(tau::build_wff_neg(fm));
	}
	return memo(res);
}

} // namespace legacy

// ── stage 1: the environment sweep against the eager substitution ────────────

namespace {

using idni::tau_lang::normalize_atomic_formula_operators;
using idni::tau_lang::to_nnf;

// The formula-level pipeline of the main entry up to the first sweep.
tref nnf_normalised(tref fm) {
	return normalize_atomic_formula_operators<node_t>(to_nnf<node_t>(fm));
}

// Equality up to the associativity and commutativity of the joins: every
// and/or spine flattened and its members sorted. The eager sweep nests a
// newly exposed literal in its own block while the environment sweep sorts
// it into the enclosing one; both are the same formula.
tref canonical(tref n) {
	// Same spelling on both sides: the entry keeps `!(l = r)` where a parsed
	// expectation reads `l != r`.
	if (tau::get(n).is(tau::wff))
		n = normalize_atomic_formula_operators<node_t>(n);
	auto f = [](tref m) -> tref {
		const auto& t = tau::get(m);
		if (!t.has_child()) return m;
		const auto nt = static_cast<typename node_t::type>(t[0].value.nt);
		const bool wff_join = t.is(tau::wff)
			&& (nt == tau::wff_and || nt == tau::wff_or);
		const bool bf_join = t.is(tau::bf)
			&& (nt == tau::bf_and || nt == tau::bf_or);
		if (!wff_join && !bf_join) return m;
		trefs leaves = get_leaves<node_t>(m, nt);
		std::sort(leaves.begin(), leaves.end(), tau::subtree_less);
		if (wff_join) return nt == tau::wff_and
			? tau::build_wff_and(leaves) : tau::build_wff_or(leaves);
		const size_t ty = find_ba_type<node_t>(m);
		return nt == tau::bf_and
			? tau::build_bf_and(leaves, ty) : tau::build_bf_or(leaves, ty);
	};
	return post_order<node_t>(n).apply_unique(f);
}

const char* const wff_samples[] = {
	"x = 0.",
	"x = 0 || y = 0.",
	"x = 0 && !(x = 0).",
	"x = 0 && y = 0 && x = 0.",
	"x = 0 && y = 0.",
	"x = 0 && (y = 0 || !(x = 0)).",
	"x = 0 && (y = 0 || (z = 0 && !(x = 0))).",
	"(x = 0 || y = 0) && (z = 0 || x = 0) && !(x = 0).",
	"x = 0 && (z != 0 || (y = 0 && (k = 0 || x != 0))) && x = 0 || x = 0 && y = 0 || z = 0 && (z != 0 || k = 0) && z = 0.",
	"x = 0 && (z != 0 || (y = 0 && (k = 0 || x != 0))) && x = 0 || x = 0 && y = 0 || z = 0 && (z != 0 || k = 0) && z = 0 || (j = 0 && l = 0) || k = 0 || !(j = 0 && l = 0).",
	"x = 0 && !(x = 0 || y = 0).",
	"(x = 0 && y = 0) || (x = 0 && !(y = 0)) || (!(x = 0) && z = 0).",
};

const char* const bf_samples[] = {
	"x",
	"x | y",
	"x & x'",
	"x & z & x'",
	"x & (x' | y)",
	"x & (z' | (y & (k | x'))) & x | x & y | z & (z' | k) & z",
	"x & (z' | (y & (k | x'))) & x | x & y | z & (z' | k) & z | (j & l) | k | (j & l)'",
	"(x | y) & (x' | z) & (y' | z')",
};

} // namespace

// ── syntactic_path_simplification_wff_comp ───────────────────────────────────

TEST_SUITE("syntactic_path_simplification_wff_comp") {

	TEST_CASE("equality < non-equality") {
		tref eq_atm  = get_nso_rr("x = 0.").value().main->get();
		tref neq_atm = get_nso_rr("y != 0.").value().main->get();
		CHECK(syntactic_path_simplification_wff_comp<node_t>(eq_atm, neq_atm)  == true);
		CHECK(syntactic_path_simplification_wff_comp<node_t>(neq_atm, eq_atm) == false);
	}

	TEST_CASE("equality is irreflexive") {
		tref atm = get_nso_rr("x = 0.").value().main->get();
		CHECK(syntactic_path_simplification_wff_comp<node_t>(atm, atm) == false);
	}

	TEST_CASE("non-equality is irreflexive") {
		tref atm = get_nso_rr("x != 0.").value().main->get();
		CHECK(syntactic_path_simplification_wff_comp<node_t>(atm, atm) == false);
	}

	TEST_CASE("two distinct equalities are strictly ordered") {
		tref atm_x = get_nso_rr("x = 0.").value().main->get();
		tref atm_y = get_nso_rr("y = 0.").value().main->get();
		bool xy = syntactic_path_simplification_wff_comp<node_t>(atm_x, atm_y);
		bool yx = syntactic_path_simplification_wff_comp<node_t>(atm_y, atm_x);
		CHECK(xy != yx);
	}

	TEST_CASE("two distinct non-equalities are strictly ordered") {
		tref atm_x = get_nso_rr("x != 0.").value().main->get();
		tref atm_y = get_nso_rr("y != 0.").value().main->get();
		bool xy = syntactic_path_simplification_wff_comp<node_t>(atm_x, atm_y);
		bool yx = syntactic_path_simplification_wff_comp<node_t>(atm_y, atm_x);
		CHECK(xy != yx);
	}
}

// ── syntactic_path_simplification_simplify_wff ───────────────────────────────

TEST_SUITE("syntactic_path_simplification_simplify_wff") {
	TEST_CASE("simplifying a conjunction restores disabled hooks") {
		tref fm = get_nso_rr("x = 0 && y = 0.").value().main->get();
		use_hooks_guard<node_t> hooks_off(false);
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		CHECK_FALSE(tau::use_hooks);
		CHECK(tau::get(res).select_all(is<node_t, tau::wff_and>).size() == 1);
	}


	TEST_CASE("pure atom returned unchanged") {
		tref fm  = get_nso_rr("x = 0.").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		CHECK(tau::get(res) == tau::get(fm));
	}

	TEST_CASE("OR formula returned unchanged at top level") {
		tref fm  = get_nso_rr("x = 0 || y = 0.").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		CHECK(tau::get(res) == tau::get(fm));
	}

	TEST_CASE("x = 0 && !(x = 0) collapses to F") {
		tref fm  = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("negated bf contradiction under wff context collapses to F") {
		tref fm  = get_nso_rr("y = 0 && !(x & x' = 0).").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("duplicate conjunct is simplified") {
		tref fm  = get_nso_rr("x = 0 && y = 0 && x = 0.").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		// The duplicate x = 0 is removed; result should differ from input
		CHECK(tau::get(res) != tau::get(fm));
	}

	TEST_CASE("no negation: simple conjunction unchanged structure") {
		tref fm  = get_nso_rr("x = 0 && y = 0.").value().main->get();
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		// No contradiction; formula may be restructured but is not F
		CHECK(!tau::get(res).equals_F());
	}
}

// ── syntactic_path_simplification_simplify_bf ────────────────────────────────

TEST_SUITE("syntactic_path_simplification_simplify_bf") {
	TEST_CASE("simplifying a conjunction restores disabled hooks") {
		tref fm = get_bf_nso_rr("", "x & y").value().main->get();
		use_hooks_guard<node_t> hooks_off(false);
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK_FALSE(tau::use_hooks);
		CHECK(tau::get(res).select_all(is<node_t, tau::bf_and>).size() == 1);
	}


	TEST_CASE("0 returned unchanged") {
		tref fm  = get_bf_nso_rr("", "0").value().main->get();
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK(tau::get(res) == tau::get(fm));
	}

	TEST_CASE("1 returned unchanged") {
		tref fm  = get_bf_nso_rr("", "1").value().main->get();
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK(tau::get(res) == tau::get(fm));
	}

	TEST_CASE("OR term returned unchanged at top level") {
		tref fm  = get_bf_nso_rr("", "x | y").value().main->get();
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK(tau::get(res) == tau::get(fm));
	}

	TEST_CASE("x & x' collapses to 0") {
		tref fm  = get_bf_nso_rr("", "x & x'").value().main->get();
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK(tau::get(res).equals_0());
	}

	TEST_CASE("x & z & x' collapses to 0") {
		tref fm  = get_bf_nso_rr("", "x & z & x'").value().main->get();
		tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
		CHECK(tau::get(res).equals_0());
	}
}

// ── syntactic_path_simplification_unsat_on_unchanged_negations ───────────────

TEST_SUITE("syntactic_path_simplification_unsat_on_unchanged_negations") {

	TEST_CASE("wff: x = 0 && !(x = 0) collapses to F") {
		tref fm  = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("wff: NNF contradiction x = 0 && x != 0 collapses to F") {
		// `x != 0` is filed under the key of `x = 0` with the opposite
		// polarity (stage 3), so the contradiction is seen without any
		// negation being rewritten.
		tref fm  = get_nso_rr("x = 0 && x != 0.").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("bf: x & x' collapses to 0") {
		tref fm  = get_bf_nso_rr("", "x & x'").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(tau::get(res).equals_0());
	}

	TEST_CASE("bf: non-tautological OR is not turned into 1") {
		// unsat_on_unchanged_negations has no tautology pass.
		// A non-tautological OR (x | y) must not become 1.
		tref fm  = get_bf_nso_rr("", "x | y").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(!tau::get(res).equals_1());
	}
}

// ── syntactic_path_simplification (main entry point) ─────────────────────────

TEST_SUITE("syntactic_path_simplification") {
	TEST_CASE("1") {
		const char* sample = "x & (z' | (y & (k | x'))) & x | x & y | z & (z' | k) & z | (j & l) | k | (j & l)'";
		tref fm = get_bf_nso_rr("", sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK((tau::get(res).to_str() == "1"));
	}
	TEST_CASE("2") {
		const char* sample = "x = 0 && (z != 0 || (y = 0 && (k = 0 || x != 0))) && x = 0 || x = 0 && y = 0 || z = 0 && (z != 0 || k = 0) && z = 0.";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// Operand order permutes at two nesting levels (the outer "||" and
		// the "&&" inside its first disjunct), a content-hash tie-break at
		// each level -- compare the tree modulo AND/OR commutativity
		// instead of enumerating every permutation.
		CHECK( matches_wff_mod_and_or(res,
			"x = 0 && (z != 0 || k = 0 && y = 0) || x = 0 && y = 0 || z = 0 && k = 0") );
	}
	TEST_CASE("3") {
		const char* sample = "x & (z' | (y & (k | x'))) & x | x & y | z & (z' | k) & z";
		tref fm = get_bf_nso_rr("", sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// Undelimited bf_and juxtaposition ("ky" vs "yk", "yx" vs "xy")
		// nested inside bf_or -- compare the tree modulo AND/OR
		// commutativity, since there is no separator to sort on.
		CHECK( matches_bf_mod_and_or(res, "x&(z'|ky)|yx|zk") );
	}
	TEST_CASE("4") {
		const char* sample = "x = 0 && (z != 0 || (y = 0 && (k = 0 || x != 0))) && x = 0 || x = 0 && y = 0 || z = 0 && (z != 0 || k = 0) && z = 0 || (j = 0 && l = 0) || k = 0 || !(j = 0 && l = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK((tau::get(res).to_str() == "T"));
	}
	TEST_CASE("4_5") {
		const char* sample = "(ex x x = 0) && (ex x x != 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// The two "ex"-quantified conjuncts commute (wff_and).
		CHECK( matches_wff_mod_and_or(res,
			"(ex b1 b1 != 0) && (ex b1 b1 = 0)") );
	}
	// syntactic_path_simplification_simplify_wff (the internal helper used
	// above) assumes NNF-normalized input: it detects contradictions only
	// between exact-duplicate top-level conjuncts, so "x = 0" and the
	// non-NNF "!(x = 0 || y = 0)" are not recognized as contradictory
	// (the negated disjunction is a different subtree, not "x = 0"
	// itself). The public entry point normalizes to NNF first, so it
	// must still collapse this to F.
	TEST_CASE("non-NNF input with negated disjunction collapses to F") {
		const char* sample = "x = 0 && !(x = 0 || y = 0).";
		tref fm = get_nso_rr(sample).value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}
}

TEST_SUITE("syntactic_path_simplification_stage1") {

	// The sweep alone, on the input shape the main entry hands it: exact
	// equality with the eager substitution on quantifier-free input.
	TEST_CASE("wff sweep matches the legacy sweep on quantifier-free input") {
		for (const char* sample : wff_samples) {
			tref fm = nnf_normalised(get_nso_rr(sample).value().main->get());
			tref legacy_res = legacy::syntactic_path_simplification_simplify_wff<node_t>(fm);
			tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
			CAPTURE(sample);
			CHECK(tau::get(canonical(res)) == tau::get(canonical(legacy_res)));
		}
	}

	TEST_CASE("bf sweep matches the legacy sweep on quantifier-free input") {
		for (const char* sample : bf_samples) {
			tref fm = push_negation_in<node_t, false>(
				get_bf_nso_rr("", sample).value().main->get());
			tref legacy_res = legacy::syntactic_path_simplification_simplify_bf<node_t>(fm);
			tref res = syntactic_path_simplification_simplify_bf<node_t>(fm);
			CAPTURE(sample);
			CHECK(tau::get(canonical(res)) == tau::get(canonical(legacy_res)));
		}
	}

	// The sweep reaches a fixpoint in one call: a second call over its
	// output changes nothing. (The two-pass main entry is not idempotent
	// on its own: its last sweep runs over the negation and sorts the
	// negated literals; the single pass of stage 2 makes it so.)
	TEST_CASE("sweep is idempotent") {
		for (const char* sample : wff_samples) {
			tref fm = nnf_normalised(get_nso_rr(sample).value().main->get());
			tref once = syntactic_path_simplification_simplify_wff<node_t>(fm);
			tref twice = syntactic_path_simplification_simplify_wff<node_t>(once);
			CAPTURE(sample);
			CHECK(tau::get(once) == tau::get(twice));
		}
		for (const char* sample : bf_samples) {
			tref fm = push_negation_in<node_t, false>(
				get_bf_nso_rr("", sample).value().main->get());
			tref once = syntactic_path_simplification_simplify_bf<node_t>(fm);
			tref twice = syntactic_path_simplification_simplify_bf<node_t>(once);
			CAPTURE(sample);
			CHECK(tau::get(once) == tau::get(twice));
		}
	}

	// Ruling 1: a quantified conjunct's body is entered, so a contradiction
	// inside it is found from the conjunction position as well.
	TEST_CASE("contradiction inside a quantified conjunct collapses to F") {
		tref fm = get_nso_rr("x = 0 && (ex y (y = 0 && z = 0 && !(y = 0))).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	// Ruling 1: sibling keys are in force inside a quantified conjunct.
	TEST_CASE("sibling key reaches into a quantified conjunct") {
		tref fm = get_nso_rr("x = 0 && (ex y (x = 0 || y = 0)).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// The quantified body folds to T under x = 0, the binder over T
		// folds to T, and the conjunct vanishes.
		tref expected = get_nso_rr("x = 0.").value().main->get();
		CHECK(tau::get(res) == tau::get(expected));
	}

	// The capture guard: a binder over a variable that a key in force
	// mentions suspends that key inside the binder. The binder is built
	// with the clashing name on purpose (parse-time canonicalisation would
	// rename it).
	TEST_CASE("capture guard: wff binder shadows an outer key") {
		tref a = get_nso_rr("x = 0.").value().main->get();
		tref b = get_nso_rr("x != 0.").value().main->get();
		tref x = tau::get(a).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		tref fm = tau::build_wff_and(a, tau::build_wff_ex(x, b, false));
		tref res = syntactic_path_simplification<node_t>(fm);
		// x = 0 && ex x (x != 0) is satisfiable: the inner x is bound.
		CHECK(!tau::get(res).equals_F());
	}

	TEST_CASE("capture guard: bf functional binder shadows an outer key") {
		tref x  = get_bf_nso_rr("", "x").value().main->get();
		tref body = get_bf_nso_rr("", "x' & y").value().main->get();
		tref z  = get_bf_nso_rr("", "z").value().main->get();
		tref xv = tau::get(x).find_top(is<node_t, tau::variable>);
		REQUIRE(xv != nullptr);
		// x & (fex x (x' & y) | z): the inner x is bound, so the term is
		// x & (y | z), never x & z.
		tref fm = tau::build_bf_and(x, tau::build_bf_or(
			tau::build_bf_fex(xv, body, false), z));
		tref res = syntactic_path_simplification<node_t>(fm);
		tref wrong = tau::build_bf_and(x, z);
		CHECK(tau::get(res) != tau::get(wrong));
	}

	// Ruling 2: a temporal conjunct is a key as a whole but never entered.
	TEST_CASE("temporal conjunct body is not entered") {
		// Built by hand: the parser rejects a temporal operator next to an
		// unscoped atom at the top level.
		tref a = get_nso_rr("x = 0.").value().main->get();
		tref t = get_nso_rr("always (x = 0 || y = 0).").value().main->get();
		REQUIRE(tau::get(t).child_is(tau::wff_always));
		tref fm = tau::build_wff_and(a, t);
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(tau::get(canonical(res)) == tau::get(canonical(fm)));
	}

	TEST_CASE("units_opaque leaves a quantified conjunct untouched") {
		tref fm = get_nso_rr("x = 0 && (ex y (x = 0 || y = 0)).")
			.value().main->get();
		path_sweep_options opts; opts.units_opaque = true;
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm, opts);
		CHECK(tau::get(res) == tau::get(fm));
	}
}

// ── stage 2: one unified pass ────────────────────────────────────────────────

TEST_SUITE("syntactic_path_simplification_stage2") {

	// The unified pass is equivalent to the former two-pass entry on every
	// sample, and at least as simplified (it may fold more, so this is an
	// equivalence, not a syntactic comparison).
	TEST_CASE("main entry is equivalent to the legacy entry on formulas") {
		for (const char* sample : wff_samples) {
			tref fm = get_nso_rr(sample).value().main->get();
			tref legacy_res = legacy::syntactic_path_simplification<node_t>(fm);
			tref res = syntactic_path_simplification<node_t>(fm);
			CAPTURE(sample);
			CHECK(are_nso_equivalent<node_t>(res, legacy_res).value());
		}
	}

	TEST_CASE("main entry is equivalent to the legacy entry on terms") {
		for (const char* sample : bf_samples) {
			tref fm = get_bf_nso_rr("", sample).value().main->get();
			tref legacy_res = legacy::syntactic_path_simplification<node_t>(fm);
			tref res = syntactic_path_simplification<node_t>(fm);
			CAPTURE(sample);
			// Two terms are one function exactly when `t1 = t2` is valid.
			CHECK(are_nso_equivalent<node_t>(
				tau::build_bf_eq(res, legacy_res), _T<node_t>()).value());
		}
	}

	// With one pass there is no negated second sweep to reorder literals:
	// the entry itself is a fixpoint.
	TEST_CASE("main entry is idempotent") {
		for (const char* sample : wff_samples) {
			tref fm = get_nso_rr(sample).value().main->get();
			tref once = syntactic_path_simplification<node_t>(fm);
			tref twice = syntactic_path_simplification<node_t>(once);
			CAPTURE(sample);
			CHECK(tau::get(once) == tau::get(twice));
		}
		for (const char* sample : bf_samples) {
			tref fm = get_bf_nso_rr("", sample).value().main->get();
			tref once = syntactic_path_simplification<node_t>(fm);
			tref twice = syntactic_path_simplification<node_t>(once);
			CAPTURE(sample);
			CHECK(tau::get(once) == tau::get(twice));
		}
	}

	TEST_CASE("a disjunct is assumed false in its siblings") {
		tref fm = get_nso_rr("x = 0 || (y = 0 && x != 0).").value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		tref expected = get_nso_rr("x = 0 || y = 0.").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	TEST_CASE("both kinds of assumption are in force along a path") {
		// Under x = 0 (conjunct) and y != 0 assumed false (disjunct), the
		// inner conjunction folds to z = 0.
		tref fm = get_nso_rr("x = 0 && (y != 0 || (z = 0 && x = 0 && y = 0)).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		tref expected = get_nso_rr("x = 0 && (y != 0 || z = 0).").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	TEST_CASE("unchanged-negations entry still has no tautology pass") {
		tref fm = get_bf_nso_rr("", "x | x'").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		// Folded by the construction hooks at parse time, or left alone:
		// never turned into 1 by this entry.
		CHECK((tau::get(res) == tau::get(fm)));
	}
}

// ── stage 3: complement-aware keys ───────────────────────────────────────────

TEST_SUITE("syntactic_path_simplification_stage3") {

	// A negated equality is the complement of its equality whatever its
	// spelling, so the entry that never rewrites negations sees it too.
	TEST_CASE("unchanged-negations entry: x = 0 && x != 0 collapses to F") {
		tref fm = get_nso_rr("x = 0 && x != 0.").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("unchanged-negations entry: x != 0 && (y = 0 || x = 0) drops the dead disjunct") {
		tref fm = get_nso_rr("x != 0 && (y = 0 || x = 0).").value().main->get();
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		tref expected = get_nso_rr("x != 0 && y = 0.").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

#ifdef TAU_PACK_HAS_BA_BV
	// Ordering atoms are total-order comparisons on bitvectors; `a <= b` is
	// the complement of `b < a`, which the atom normalisation leaves as two
	// distinct positive atoms.
	TEST_CASE("ordering contradiction collapses to F") {
		tref fm = get_nso_rr("x < { 3 }:bv[4] && { 3 }:bv[4] <= x.").value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK(tau::get(res).equals_F());
	}

	TEST_CASE("ordering tautology collapses to T") {
		tref fm = get_nso_rr("x <= { 3 }:bv[4] || { 3 }:bv[4] < x.").value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		CHECK(tau::get(res).equals_T());
	}

	TEST_CASE("ordering key reaches a sibling in another spelling") {
		// Under x < 3 the disjunct 3 <= x is dead.
		tref fm = get_nso_rr("x < { 3 }:bv[4] && (y = { 1 }:bv[4] || { 3 }:bv[4] <= x).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		tref expected = get_nso_rr("x < { 3 }:bv[4] && y = { 1 }:bv[4].").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
	// The order is total on the points of qlt alone: beside an end of it
	// `x <= s` and `s < x` are no complements.
	TEST_CASE("ordering atoms over an end of the order are no complements") {
		tref conj = with_order_end(get_nso_rr("x:qlt <= s:qlt "
			"&& s:qlt < x:qlt.").value().main->get());
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(conj);
		CHECK(!tau::get(res).equals_F());
		CHECK(matches_tree_mod_and_or(res, conj));
		tref disj = with_order_end(get_nso_rr("x:qlt <= s:qlt "
			"|| s:qlt < x:qlt.").value().main->get());
		res = syntactic_path_simplification<node_t>(disj);
		CHECK(!tau::get(res).equals_T());
		CHECK(matches_tree_mod_and_or(res, disj));
	}

	TEST_CASE("a negated <= over an end of the order does not decide its converse <") {
		// Under !(x <= s) the sibling s < x stays open, so the
		// disjunction keeps y = 0.
		tref fm = with_order_end(get_nso_rr("!(x:qlt <= s:qlt) "
			"&& (s:qlt < x:qlt || y = 0).").value().main->get());
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(matches_tree_mod_and_or(res, fm));
	}

	TEST_CASE("the spellings of one <= over an end of the order meet under its key") {
		for (const char* sample : {
			"x:qlt <= s:qlt && x:qlt !<= s:qlt.",
			"s:qlt >= x:qlt && x:qlt !<= s:qlt.",
			"s:qlt !>= x:qlt && x:qlt <= s:qlt." })
		{
			tref fm = with_order_end(
				get_nso_rr(sample).value().main->get());
			tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
			CAPTURE(sample);
			CHECK(tau::get(res).equals_F());
		}
	}

	TEST_CASE("point and variable ordering atoms are still complements") {
		for (const char* sample : { "x:qlt <= y:qlt && y:qlt < x:qlt.",
			"x:qlt <= {1}:qlt && {1}:qlt < x:qlt." })
		{
			tref fm = get_nso_rr(sample).value().main->get();
			tref res = syntactic_path_simplification<node_t>(fm);
			CAPTURE(sample);
			CHECK(tau::get(res).equals_F());
		}
	}
#endif // TAU_PACK_HAS_BA_QLT
}

// ── stage 4: the memo of already simplified subtrees ─────────────────────────

TEST_SUITE("syntactic_path_simplification_stage4") {

	// A key that cannot occur in a subtree leaves that subtree's result a
	// property of the subtree alone: the same simplified subtree comes back
	// whatever the enclosing conjunction asserts about other atoms.
	TEST_CASE("an unreachable key does not change a subtree's result") {
		tref inner = get_nso_rr("y = 0 || (z = 0 && !(z = 0)).").value().main->get();
		tref alone = syntactic_path_simplification<node_t>(inner);
		tref under = syntactic_path_simplification<node_t>(
			tau::build_wff_and(get_nso_rr("x = 0.").value().main->get(), inner));
		// under x = 0 the inner disjunction is the same simplified node
		CHECK(tau::get(under).find_top([&](tref n) {
			return tau::subtree_equals(n, alone); }) != nullptr);
	}
}

// ── stage 5: the version memo and the capture guard's index ──────────────────

TEST_SUITE("syntactic_path_simplification_stage5") {

	// The memo is keyed by the environment's version, so one subtree
	// reached under two different sets of keys is simplified twice and
	// answered separately. A memo that hit across environments would
	// return the first branch's T for the second branch too, leaving
	// `a = 0 || a != 0`.
	TEST_CASE("the same subtree under two environments simplifies differently") {
		tref fm = nnf_normalised(get_nso_rr(
			"(a = 0 && (a = 0 || y = 0)) || (a != 0 && (a = 0 || y = 0)).")
			.value().main->get());
		tref res = syntactic_path_simplification_simplify_wff<node_t>(fm);
		// under a = 0 the disjunction is T and the conjunct is a = 0;
		// under a != 0 it is y = 0.
		tref expected = get_nso_rr("a = 0 || (a != 0 && y = 0).")
			.value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	// The capture guard is an index from a variable to the keys that
	// mention it, so it is exact however many variables are in force.
	// (The 64-bit Bloom it replaced was exact too, and saturated here.)
	TEST_CASE("capture guard: a binder shadows an outer key past 64 variables") {
		trefs cs;
		for (int i = 0; i < 70; ++i)
			cs.push_back(get_nso_rr(
				("x" + std::to_string(i) + " = 0.").c_str())
				.value().main->get());
		tref x0 = tau::get(cs[0]).find_top(is<node_t, tau::variable>);
		REQUIRE(x0 != nullptr);
		// `ex x0 (x0 != 0 || z = 0)`, built by hand so the bound variable
		// keeps the name of the outer key's variable.
		tref body = get_nso_rr("x0 != 0 || z = 0.").value().main->get();
		cs.push_back(tau::build_wff_ex(x0, body, false));
		tref res = syntactic_path_simplification_simplify_wff<node_t>(
			tau::build_wff_and(cs));
		// the bound x0 is not the outer key's x0: the body is untouched
		CHECK(tau::get(res).find_top([&](tref n) {
			return tau::subtree_equals(n, body); }) != nullptr);
	}

	// The re-sweep of a rebuilt join: a disjunctive conjunct folds to a
	// literal that its siblings were processed without, so the join is
	// swept again with that literal as a key.
	TEST_CASE("a literal exposed by a folded conjunct simplifies its sibling") {
		tref fm = get_nso_rr("b != 0 && (a = 0 || b = 0) && (a != 0 || c = 0).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// b != 0 kills b = 0, exposing a = 0, which kills a != 0.
		tref expected = get_nso_rr("a = 0 && b != 0 && c = 0.")
			.value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	// The trigger is where a literal came from, not its shape: a
	// disjunction that folds to a binder exposes that binder as a key
	// for its siblings, exactly as the eager substitution's re-descent
	// did. (A binder conjunct whose own body was rewritten is not a
	// trigger; its original key already folded every sibling copy.)
	TEST_CASE("a binder exposed by a folded conjunct simplifies its sibling") {
		// (a quantifier's body runs to the right end, hence the brackets)
		tref fm = get_nso_rr("x != 0 && (x = 0 || (ex v (v = 0 && z = 0)))"
			" && ((ex v (v = 0 && z = 0)) || y = 0).").value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		// x != 0 kills x = 0, exposing the binder, which makes the last
		// conjunct a tautology.
		tref expected = get_nso_rr("x != 0 && (ex v (v = 0 && z = 0)).")
			.value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	// Capture is decided at the match: a key applies unless a binder
	// entered AFTER its push binds one of its free variables. A key
	// pushed inside a binder over its own variable therefore still fires
	// inside that binder.
	TEST_CASE("a key pushed inside a binder over its variable fires there") {
		tref fm = get_nso_rr("ex v (v = 0 && (v = 0 || y = 0)).")
			.value().main->get();
		tref res = syntactic_path_simplification<node_t>(fm);
		tref expected = get_nso_rr("ex v (v = 0).").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	// Entering a binder changes which keys apply, so the memo must not
	// answer a subtree inside it with the result of the same subtree
	// outside it: the disjunction folds under `a = 0` outside the binder
	// and must stay inside `ex a`, where `a` is a different variable.
	TEST_CASE("a subtree shared across a binder boundary is not answered from outside") {
		tref a0 = get_nso_rr("a = 0.").value().main->get();
		tref s = get_nso_rr("a = 0 || b = 0.").value().main->get();
		tref c0 = get_nso_rr("c = 0.").value().main->get();
		tref a = tau::get(a0).find_top(is<node_t, tau::variable>);
		REQUIRE(a != nullptr);
		// `ex a ((a = 0 || b = 0) && c = 0)`, built by hand so the bound
		// variable is the outer key's variable.
		tref binder = tau::build_wff_ex(a, tau::build_wff_and(s, c0), false);
		trefs cs{ a0, s, binder };
		tref res = syntactic_path_simplification_simplify_wff<node_t>(
			tau::build_wff_and(cs));
		tref expected = tau::build_wff_and(a0, binder);
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}
}

// ── positions: only a join's own members are its positions ──────────────────

TEST_SUITE("syntactic_path_simplification_positions") {

	// A binder body equal to a literal of the enclosing join, last child in
	// both places, is the same node; it is no position of that join, so the
	// capture guard decides it. Built by hand so the bound name clashes.
	TEST_CASE("a binder body equal to a literal is no position: all") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref X = get_nso_rr("x = 0.").value().main->get();
		tref x = tau::get(X).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		tref binder = tau::build_wff_all(x, X, false);
		tref fm = tau::build_wff_and(tau::build_wff_or(a, binder), X);
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		// `all x (x = 0)` is false, so the formula is `a = 0 && x = 0`.
		CHECK(!tau::subtree_equals(res, X));
		CHECK(tau::get(res).find_top([&](tref n) {
			return tau::subtree_equals(n, binder); }) != nullptr);
	}

	TEST_CASE("a binder body equal to a literal is no position: negated body") {
		tref a = get_nso_rr("a = 0.").value().main->get();
		tref X = get_nso_rr("x = 0.").value().main->get();
		tref x = tau::get(X).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		tref binder = tau::build_wff_ex(x, tau::build_wff_neg(X), false);
		tref fm = tau::build_wff_and(tau::build_wff_or(a, binder), X);
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		// `ex x !(x = 0)` is true, so the formula is `x = 0`.
		tref wrong = tau::build_wff_and(a, X);
		CHECK(tau::get(canonical(res)) != tau::get(canonical(wrong)));
		CHECK(tau::get(res).find_top([&](tref n) {
			return tau::subtree_equals(n, binder); }) != nullptr);
	}

	TEST_CASE("a binder body equal to a literal is no position: term disjunction") {
		tref A = get_bf_nso_rr("", "a").value().main->get();
		tref X = get_bf_nso_rr("", "x").value().main->get();
		tref x = tau::get(X).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		tref binder = tau::build_bf_fex(x, X, false);
		tref fm = tau::build_bf_or(tau::build_bf_xor(A, binder), X);
		tref res = syntactic_path_simplification<node_t>(fm);
		// `fex x x` is 1, so the term is `a' | x`.
		tref wrong = tau::build_bf_or(A, X);
		CHECK(tau::get(canonical(res)) != tau::get(canonical(wrong)));
		CHECK(tau::get(res).find_top([&](tref n) {
			return tau::subtree_equals(n, binder); }) != nullptr);
	}

	// A copy of a literal under a plain connective takes the literal's
	// value as a key, in either order of the conjuncts.
	TEST_CASE("a literal copy under a term xor folds by its key") {
		tref a = get_bf_nso_rr("", "a").value().main->get();
		tref y = get_bf_nso_rr("", "y").value().main->get();
		tref ay = tau::build_bf_xor(a, y);
		for (tref fm : { tau::build_bf_and(y, ay), tau::build_bf_and(ay, y) })
			CHECK(matches_bf_mod_and_or(
				syntactic_path_simplification<node_t>(fm), "a' & y"));
	}
}

// ── independence: a node no key in force is relevant to ─────────────────────

TEST_SUITE("syntactic_path_simplification_independence") {

	// P_k = x_k & P_k+1 | x_k' & N_k+1 and N_k = x_k & N_k+1 | x_k' & P_k+1:
	// every cofactor has two parents, so the ladder has 2^n paths.
	tref ladder(const trefs& xs) {
		tref p = xs.back(), q = tau::build_bf_neg(xs.back());
		for (size_t i = xs.size() - 1; i-- > 0; ) {
			const tref x = xs[i], nx = tau::build_bf_neg(x);
			const tref np = tau::build_bf_or(tau::build_bf_and(x, p),
				tau::build_bf_and(nx, q));
			q = tau::build_bf_or(tau::build_bf_and(x, q),
				tau::build_bf_and(nx, p));
			p = np;
		}
		return p;
	}

	trefs ladder_vars(size_t n) {
		trefs xs;
		for (size_t i = 1; i <= n; ++i)
			xs.push_back(get_bf_nso_rr("",
				("x" + std::to_string(i)).c_str()).value().main->get());
		return xs;
	}

	tref swept_bf(tref fm) {
		path_sweep_options opts;
		opts.tautologies = true;
		return syntactic_path_simplification_simplify_bf<node_t>(fm, opts);
	}

	// No key on a path folds anything below it: the ladder comes back as it
	// went in, under its own keys and an unrelated one.
	TEST_CASE("a shared ladder under keys is unchanged") {
		tref z = get_bf_nso_rr("", "z").value().main->get();
		tref fm = tau::build_bf_and(z, ladder(ladder_vars(12)));
		CHECK(tau::get(canonical(swept_bf(fm))) == tau::get(canonical(fm)));
	}

	// The first member sweeps the ladder under an irrelevant key; the
	// second reaches the same cofactors under `x6`, which must still fold
	// every level that mentions it.
	TEST_CASE("a relevant key still folds a shared node") {
		const trefs xs = ladder_vars(12);
		tref y = get_bf_nso_rr("", "y").value().main->get();
		tref l = ladder(xs);
		tref fm = tau::build_bf_or(tau::build_bf_and(y, l),
			tau::build_bf_and(xs[5], l));
		trefs rest = xs;
		rest.erase(rest.begin() + 5);
		tref expected = tau::build_bf_or(tau::build_bf_and(y, l),
			tau::build_bf_and(xs[5], ladder(rest)));
		CHECK(tau::get(canonical(swept_bf(fm))) == tau::get(canonical(expected)));
	}
}

// ── the asymmetry of `<` ─────────────────────────────────────────────────────

TEST_SUITE("syntactic_path_simplification_asymmetry") {

	// `a < b` true makes `b < a`, `a = b` and `b = a` false, whichever entry
	// runs the sweep.
	tref swept(tref fm, bool negations_kept) {
		return negations_kept
			? syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm)
			: syntactic_path_simplification<node_t>(fm);
	}

	tref swept(const char* src, bool negations_kept) {
		return swept(get_nso_rr(src).value().main->get(), negations_kept);
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a < b && b < a collapses to F") {
		for (bool kept : { false, true }) {
			CAPTURE(kept);
			CHECK(tau::get(swept("x:bv[4] < y:bv[4] && y:bv[4] < x:bv[4].",
				kept)).equals_F());
		}
	}

	TEST_CASE("a < b && a = b collapses to F, in either orientation") {
		for (const char* src : {
			"x:bv[4] < y:bv[4] && x:bv[4] = y:bv[4].",
			"x:bv[4] < y:bv[4] && y:bv[4] = x:bv[4].",
			"x:bv[4] < { 3 }:bv[4] && x:bv[4] = { 3 }:bv[4]." })
		for (bool kept : { false, true }) {
			CAPTURE(src);
			CAPTURE(kept);
			CHECK(tau::get(swept(src, kept)).equals_F());
		}
	}

	TEST_CASE("!(a < b) || !(b < a) collapses to T") {
		CHECK(tau::get(swept("!(x:bv[4] < y:bv[4]) || !(y:bv[4] < x:bv[4]).",
			false)).equals_T());
	}

	TEST_CASE("the other spellings meet under the same keys") {
		for (const char* src : {
			"x:bv[4] > y:bv[4] && x:bv[4] < y:bv[4].",
			"!(x:bv[4] <= y:bv[4]) && x:bv[4] < y:bv[4].",
			"x:bv[4] > y:bv[4] && x:bv[4] = y:bv[4]." })
		{
			CAPTURE(src);
			CHECK(tau::get(swept(src, false)).equals_F());
		}
		CHECK(tau::get(swept("x:bv[4] >= y:bv[4] || y:bv[4] >= x:bv[4].",
			false)).equals_T());
	}

	TEST_CASE("an equation under a strict key is dropped from a sibling") {
		tref res = swept("x:bv[4] < y:bv[4] && (x:bv[4] = y:bv[4] "
			"|| z:bv[4] = { 1 }:bv[4]).", false);
		tref expected = get_nso_rr("x:bv[4] < y:bv[4] "
			"&& z:bv[4] = { 1 }:bv[4].").value().main->get();
		CHECK(tau::get(canonical(res)) == tau::get(canonical(expected)));
	}

	TEST_CASE("two false strict atoms do not give the equation") {
		// The converse needs a total order and is not drawn: the sweep
		// leaves both conjunctions as they are.
		for (const char* src : {
			"!(x:bv[4] < y:bv[4]) && !(y:bv[4] < x:bv[4]).",
			"!(x:bv[4] < y:bv[4]) && !(y:bv[4] < x:bv[4]) "
				"&& !(x:bv[4] = y:bv[4])." })
		{
			CAPTURE(src);
			tref fm = get_nso_rr(src).value().main->get();
			tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
			CHECK(!tau::get(res).equals_F());
			CHECK(matches_tree_mod_and_or(res, fm));
		}
	}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
	// Against an end of the order it is not total: the asymmetry still
	// holds, and nothing more is drawn.
	TEST_CASE("a non-total order gets the asymmetry and nothing more") {
		for (bool kept : { false, true }) {
			CAPTURE(kept);
			CHECK(tau::get(swept(with_order_end(get_nso_rr(
				"x:qlt < s:qlt && s:qlt < x:qlt.")
					.value().main->get()), kept)).equals_F());
		}
		tref fm = with_order_end(get_nso_rr("!(x:qlt < s:qlt) "
			"&& !(s:qlt < x:qlt).").value().main->get());
		tref res = syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm);
		CHECK(!tau::get(res).equals_F());
		CHECK(matches_tree_mod_and_or(res, fm));
	}
#endif // TAU_PACK_HAS_BA_QLT
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_SUITE("syntactic_path_simplification_single_atom") {

	tref parsed(const char* src) {
		return get_nso_rr(src).value().main->get();
	}

	// In bv[1] every term ranges over {0, 1}: `x = 1` is `!(x = 0)`, and
	// `x' = y` is `!(x = y)`, so the spellings of one key meet.
	TEST_CASE("the spellings of one key contradict") {
		for (const char* src : { "x:bv[1] = 0 && x:bv[1] = 1.",
			"x:bv[1] = y:bv[1] && x:bv[1]' = y:bv[1].",
			"x:bv[1]' = 1 && x:bv[1] = 1.",
			"x:bv[1] = y:bv[1]' && !(x:bv[1]' = y:bv[1])." })
		{
			CAPTURE(src);
			CHECK(tau::get(syntactic_path_simplification_unchanged_negations<
				node_t>(parsed(src))).equals_F());
			CHECK(tau::get(syntactic_path_simplification<node_t>(
				parsed(src))).equals_F());
		}
		CHECK(tau::get(syntactic_path_simplification_unchanged_negations<
			node_t>(parsed("x:bv[1] = 0 || x:bv[1] = 1."))).equals_T());
	}

	TEST_CASE("a key in force decides its other spellings in a sibling") {
		tref res = syntactic_path_simplification_unchanged_negations<node_t>(
			parsed("x:bv[1] = 1 && (x:bv[1] = 0 || y:bv[1] = 0)."));
		CHECK(matches_tree_mod_and_or(res,
			parsed("x:bv[1] = 1 && y:bv[1] = 0.")));
	}

	TEST_CASE("at width 2 the spellings are distinct atoms") {
		tref fm = parsed("x:bv[2] = 0 || x:bv[2] = 1.");
		CHECK(!tau::get(syntactic_path_simplification_unchanged_negations<
			node_t>(fm)).equals_T());
	}
}
#endif // TAU_PACK_HAS_BA_BV

// ── the RANGE of a term (anti_prenex.md §1, §3 PATH SWEEP) ───────────────────

TEST_SUITE("syntactic_path_simplification_ranges") {

	tref parsed(const char* src) {
		return get_nso_rr(src).value().main->get();
	}

	tref swept(tref fm) {
		return syntactic_path_simplification_unchanged_negations<node_t>(fm);
	}

	tref swept(const char* src) { return swept(parsed(src)); }

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("the weaker bound of a conjunction folds, in either order") {
		tref a = swept("c:bv[8] < { 2 }:bv[8] && c:bv[8] < { 5 }:bv[8].");
		tref b = swept("c:bv[8] < { 5 }:bv[8] && c:bv[8] < { 2 }:bv[8].");
		CHECK(tau::subtree_equals(a, b));
		CHECK(matches_tree_mod_and_or(a, parsed("c:bv[8] < { 2 }:bv[8].")));
	}

	TEST_CASE("the stronger bound of a disjunction folds, in either order") {
		for (const char* src : {
			"c:bv[8] < { 2 }:bv[8] || c:bv[8] < { 5 }:bv[8].",
			"c:bv[8] < { 5 }:bv[8] || c:bv[8] < { 2 }:bv[8]." })
		{
			CAPTURE(src);
			CHECK(matches_tree_mod_and_or(swept(src),
				parsed("c:bv[8] < { 5 }:bv[8].")));
		}
	}

	TEST_CASE("three bounds, both sides, and a compound member between") {
		CHECK(matches_tree_mod_and_or(swept("c:bv[8] < { 7 }:bv[8] "
			"&& !(c:bv[8] < { 1 }:bv[8]) && (a = 0 || b = 0) "
			"&& c:bv[8] < { 2 }:bv[8] && c:bv[8] < { 5 }:bv[8]."),
			parsed("c:bv[8] < { 2 }:bv[8] && !(c:bv[8] < { 1 }:bv[8]) "
				"&& (a = 0 || b = 0).")));
	}

	TEST_CASE("a crossing decides the junction") {
		CHECK(tau::get(swept("c:bv[8] < { 3 }:bv[8] "
			"&& !(c:bv[8] < { 5 }:bv[8]).")).equals_F());
		CHECK(tau::get(swept("!(c:bv[8] < { 3 }:bv[8]) "
			"|| c:bv[8] < { 5 }:bv[8].")).equals_T());
	}

	TEST_CASE("an outer bound decides an inner literal") {
		CHECK(matches_tree_mod_and_or(swept("c:bv[8] < { 2 }:bv[8] "
			"&& (c:bv[8] < { 5 }:bv[8] || a = 0)."),
			parsed("c:bv[8] < { 2 }:bv[8].")));
		CHECK(matches_tree_mod_and_or(swept("!(z:bv[8] < { 6 }:bv[8]) "
			"&& (a = 0 || !(z:bv[8] < { 2 }:bv[8])) "
			"&& (d = 0 || !(z:bv[8] < { 6 }:bv[8]))."),
			parsed("!(z:bv[8] < { 6 }:bv[8]).")));
	}

	TEST_CASE("a member folding to a bound re-sweeps its junction") {
		// a = 0 is F, so the disjunction is c < 2, which folds c < 5.
		CHECK(matches_tree_mod_and_or(swept("c:bv[8] < { 5 }:bv[8] "
			"&& (c:bv[8] < { 2 }:bv[8] || a = 0) && !(a = 0)."),
			parsed("c:bv[8] < { 2 }:bv[8] && !(a = 0).")));
	}

	TEST_CASE("both constant sides through the plain entry") {
		CHECK(tau::get(syntactic_path_simplification<node_t>(parsed(
			"{ 5 }:bv[8] < c:bv[8] && c:bv[8] < { 3 }:bv[8].")))
			.equals_F());
		tref res = syntactic_path_simplification<node_t>(parsed(
			"c:bv[8] < { 3 }:bv[8] && ({ 5 }:bv[8] < c:bv[8] || a = 0)."));
		CHECK(matches_tree_mod_and_or(res,
			parsed("c:bv[8] < { 3 }:bv[8] && a = 0.")));
	}

	TEST_CASE("leaving a frame restores the range") {
		// The second disjunct sees c < 5, not the first one's c < 2.
		tref fm = parsed("c:bv[8] < { 5 }:bv[8] "
			"&& ((c:bv[8] < { 2 }:bv[8] && a = 0) "
			"|| (!(c:bv[8] < { 3 }:bv[8]) && b = 0)).");
		CHECK(matches_tree_mod_and_or(swept(fm), fm));
	}

	TEST_CASE("one subtree under two ranges gives two results") {
		CHECK(matches_tree_mod_and_or(swept(
			"(c:bv[8] < { 2 }:bv[8] && (c:bv[8] < { 5 }:bv[8] || a = 0)) "
			"|| (!(c:bv[8] < { 3 }:bv[8]) "
			"&& (c:bv[8] < { 5 }:bv[8] || a = 0))."),
			parsed("c:bv[8] < { 2 }:bv[8] || (!(c:bv[8] < { 3 }:bv[8]) "
				"&& (c:bv[8] < { 5 }:bv[8] || a = 0)).")));
	}

	TEST_CASE("a tie keeps a literal, in either order") {
		for (const char* src : {
			"c:bv[8] < { 1 }:bv[8] && c:bv[8] = 0.",
			"c:bv[8] = 0 && c:bv[8] < { 1 }:bv[8]." })
		{
			CAPTURE(src);
			tref res = swept(src);
			CHECK(!tau::get(res).equals_T());
			CHECK((matches_tree_mod_and_or(res,
					parsed("c:bv[8] < { 1 }:bv[8]."))
				|| matches_tree_mod_and_or(res,
					parsed("c:bv[8] = 0."))));
		}
	}

	TEST_CASE("boundary equations bound their term") {
		CHECK(tau::get(swept("c:bv[8] = 0 "
			"&& !(c:bv[8] < { 5 }:bv[8]).")).equals_F());
		CHECK(matches_tree_mod_and_or(swept("!(c:bv[8] < { 5 }:bv[8]) "
			"&& (c:bv[8] = 0 || a = 0)."),
			parsed("!(c:bv[8] < { 5 }:bv[8]) && a = 0.")));
		// the top constant 2^8 - 1
		CHECK(tau::get(swept("c:bv[8] = { 255 }:bv[8] "
			"&& c:bv[8] < { 200 }:bv[8].")).equals_F());
		CHECK(matches_tree_mod_and_or(swept("c:bv[8] = { 255 }:bv[8] "
			"&& (c:bv[8] < { 255 }:bv[8] || a = 0)."),
			parsed("c:bv[8] = { 255 }:bv[8] && a = 0.")));
		// width 1, where 1 is the top
		CHECK(tau::get(swept("x:bv[1] = 0 "
			"&& !(x:bv[1] < { 1 }:bv[1]).")).equals_F());
		CHECK(tau::get(swept("x:bv[1] = 1 "
			"&& x:bv[1] < { 1 }:bv[1].")).equals_F());
	}

	TEST_CASE("a boundary equation with its constant first") {
		tref eq = parsed("c:bv[8] = 0.");
		const tau& e = tau::get(eq)[0];
		tref flipped = tau::build_bf_eq(e.second(), e.first());
		tref lower = parsed("!(c:bv[8] < { 5 }:bv[8]).");
		CHECK(tau::get(swept(tau::build_wff_and(flipped, lower)))
			.equals_F());
		CHECK(tau::subtree_equals(formula_literal_handle<node_t>(flipped),
			formula_literal_handle<node_t>(eq)));
	}

	TEST_CASE("constants wider than 64 bits compare whole") {
		// The low words agree; only the high bit tells 2^76 + 1 from 1.
		CHECK(tau::get(swept(
			"c:bv[80] < { #x00000000000000000005 }:bv[80] "
			"&& !(c:bv[80] < { #x10000000000000000001 }:bv[80]).")).equals_F());
		CHECK(matches_tree_mod_and_or(swept(
			"c:bv[80] < { #x10000000000000000001 }:bv[80] "
			"&& c:bv[80] < { #x00000000000000000005 }:bv[80]."),
			parsed("c:bv[80] < { #x00000000000000000005 }:bv[80].")));
	}

	TEST_CASE("a bound is captured with the key that set it") {
		tref outer = parsed("x:bv[8] < { 5 }:bv[8].");
		tref x = tau::get(outer).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		for (const char* inner_src : { "x:bv[8] < { 5 }:bv[8] || a = 0.",
			"x:bv[8] < { 5 }:bv[8] "
				"|| (x:bv[8] < { 7 }:bv[8] && a = 0)." })
		{
			CAPTURE(inner_src);
			// `ex x (x < 5 && ex x (...))`, built by hand so both
			// binders bind the same variable.
			tref body = parsed(inner_src);
			tref fm = tau::build_wff_ex(x, tau::build_wff_and(outer,
				tau::build_wff_ex(x, body, false)), false);
			CHECK(matches_tree_mod_and_or(swept(fm), fm));
		}
	}

	TEST_CASE("the handle of a literal") {
		tref c = tau::get(parsed("c:bv[8] = 0.")).find_top(
			is<node_t, tau::bf>);
		REQUIRE(c != nullptr);
		for (const char* src : { "c:bv[8] < { 5 }:bv[8].",
			"{ 5 }:bv[8] < c:bv[8].", "!(c:bv[8] >= { 5 }:bv[8]).",
			"c:bv[8] = 0.", "!(c:bv[8] = { 255 }:bv[8])." })
		{
			CAPTURE(src);
			CHECK(tau::subtree_equals(
				formula_literal_handle<node_t>(parsed(src)), c));
		}
		tref eq = parsed("c:bv[8] = { 3 }:bv[8].");
		CHECK(tau::subtree_equals(formula_literal_handle<node_t>(eq), eq));
		tref neq = parsed("!(c:bv[8] = { 3 }:bv[8]).");
		CHECK(tau::subtree_equals(formula_literal_handle<node_t>(neq), eq));
	}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
	TEST_CASE("a dense order: non-strict bounds meet at a point") {
		tref fm = parsed("x:qlt <= {1}:qlt && x:qlt >= {1}:qlt.");
		tref res = swept(fm);
		CHECK(!tau::get(res).equals_F());
		CHECK(matches_tree_mod_and_or(res, fm));
		CHECK(tau::get(swept("x:qlt < {1}:qlt && x:qlt >= {1}:qlt."))
			.equals_F());
		CHECK(tau::get(swept("x:qlt < {1}:qlt && x:qlt >= {2}:qlt."))
			.equals_F());
	}

	TEST_CASE("a dense order: t < k stays open under t <= k") {
		tref fm = parsed("x:qlt <= {1}:qlt && (x:qlt < {1}:qlt || y = 0).");
		CHECK(matches_tree_mod_and_or(swept(fm), fm));
		CHECK(matches_tree_mod_and_or(
			swept("x:qlt < {1}:qlt && (x:qlt < {2}:qlt || y = 0)."),
			parsed("x:qlt < {1}:qlt.")));
	}

	TEST_CASE("a term that is no point has no range") {
		// a join of two points, which no text writes
		const size_t q = qlt_type_id<node_t>();
		tref fm = rewriter::replace<node_t>(
			parsed("!(j:qlt < {3}:qlt) && !({1}:qlt < j:qlt)."),
			tau::build_bf_variable("j", q), tau::build_bf_or(
				tau::build_bf_variable("x", q),
				tau::build_bf_variable("y", q)));
		tref res = swept(fm);
		CHECK(!tau::get(res).equals_F());
		CHECK(matches_tree_mod_and_or(res, fm));
	}
#endif // TAU_PACK_HAS_BA_QLT
}

// ── a result per node and the facts that matter to it (anti_prenex.md §10) ───

TEST_SUITE("syntactic_path_simplification_fact_sets") {

	tref parsed(const char* src) {
		return get_nso_rr(src).value().main->get();
	}

	tref swept(tref fm) {
		return syntactic_path_simplification_unchanged_negations<node_t>(fm);
	}

	// The disjunction of @p members as the sweep rebuilds a junction:
	// sorted, then joined.
	tref sorted_or(trefs members) {
		std::ranges::sort(members,
			syntactic_path_simplification_wff_comp<node_t>);
		return tau::build_wff_or(members);
	}

	TEST_CASE("a key the shared subformula does not hold leaves it one result") {
		tref a = parsed("w = 0."), na = parsed("!(w = 0).");
		tref s = parsed("x = 0 || (x = 0 && y = 0).");
		tref x = parsed("x = 0.");
		for (const auto& [l, r] : { std::pair{ a, na }, std::pair{ na, a } }) {
			tref fm = tau::build_wff_or(tau::build_wff_and(l, s),
				tau::build_wff_and(r, s));
			CHECK(matches_tree_mod_and_or(swept(fm), tau::build_wff_or(
				tau::build_wff_and(l, x), tau::build_wff_and(r, x))));
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a bound on a term of the subformula gives it another result") {
		tref under = parsed("c:bv[8] < { 3 }:bv[8].");
		tref beside = parsed("z = 0.");
		tref s = parsed("c:bv[8] < { 5 }:bv[8] || y = 0.");
		tref want = tau::build_wff_or(under, tau::build_wff_and(beside, s));
		for (bool under_first : { true, false }) {
			tref u = tau::build_wff_and(under, s);
			tref b = tau::build_wff_and(beside, s);
			tref fm = under_first ? tau::build_wff_or(u, b)
				: tau::build_wff_or(b, u);
			CAPTURE(under_first);
			CHECK(matches_tree_mod_and_or(swept(fm), want));
		}
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("a key captured by a binder is no fact of its body") {
		tref key = parsed("x = 0.");
		tref s = parsed("x = 0 || y = 0.");
		tref x = tau::get(key).find_top(is<node_t, tau::variable>);
		REQUIRE(x != nullptr);
		tref bound = tau::build_wff_ex(x, s, false);
		for (bool bound_first : { true, false }) {
			tref fm = tau::build_wff_and(key, bound_first
				? tau::build_wff_and(bound, s)
				: tau::build_wff_and(s, bound));
			CAPTURE(bound_first);
			CHECK(matches_tree_mod_and_or(swept(fm),
				tau::build_wff_and(key, bound)));
		}
	}

	TEST_CASE("a compound key equal to a rebuilt chain is a fact of the chain") {
		tref x = parsed("x = 0."), y = parsed("y = 0.");
		tref nz = parsed("!(z = 0)."), v = parsed("v = 0.");
		// The chain loses `z = 0` and is rebuilt as `x = 0 || y = 0`,
		// the key of the negated compound literal.
		tref key = tau::build_wff_neg(sorted_or({ x, y }));
		tref s = parsed("x = 0 || y = 0 || z = 0.");
		tref under = tau::build_wff_and(key, tau::build_wff_and(nz, s));
		tref beside = tau::build_wff_and(v, tau::build_wff_and(nz, s));
		tref want = tau::build_wff_and(v,
			tau::build_wff_and(nz, sorted_or({ x, y })));
		for (bool under_first : { true, false }) {
			tref fm = under_first ? tau::build_wff_or(under, beside)
				: tau::build_wff_or(beside, under);
			CAPTURE(under_first);
			CHECK(matches_tree_mod_and_or(swept(fm), want));
		}
	}
}
