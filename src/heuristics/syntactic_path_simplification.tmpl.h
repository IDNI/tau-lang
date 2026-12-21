// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "syntactic_path_simplification"

namespace idni::tau_lang {

// Forward declaration: defined in normal_forms.tmpl.h, included after this file.
template <NodeType node>
tref normalize_atomic_formula_operators(tref fm);

// ── Internal helpers ─────────────────────────────────────────────────────────

/**
 * @internal
 * @brief Strict ordering used to sort conjuncts: equality atoms (`bf_eq`)
 * sort before non-equality atoms; among same-kind atoms, `subtree_less`
 * breaks ties.
 * @tparam node Tree node type.
 * @param l Left atom.
 * @param r Right atom.
 * @return `true` if @p l strictly precedes @p r.
 *
 * @par Example
 * @code{.cpp}
 * // "x = 0" (equality) precedes "y != 0" (non-equality) (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp:12-17).
 * tref eq_atm  = get_nso_rr("x = 0.").value().main->get();
 * tref neq_atm = get_nso_rr("y != 0.").value().main->get();
 * CHECK( syntactic_path_simplification_wff_comp<node_t>(eq_atm, neq_atm) == true );
 * CHECK( syntactic_path_simplification_wff_comp<node_t>(neq_atm, eq_atm) == false );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool syntactic_path_simplification_wff_comp(tref l, tref r) {
	using tau = tree<node>;
	if (tau::get(l).child_is(tau::bf_eq))
		if (tau::get(r).child_is(tau::bf_eq))
			return tau::subtree_less(l,r);
		else return true;
	else {
		if (tau::get(r).child_is(tau::bf_eq))
			return false;
		else return tau::subtree_less(l, r);
	}
}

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
 *
 * @pre Bound variables are renamed apart from free occurrences. The
 * conjunct-assumption substitution uses rewriter::replace over the whole
 * subtree with no quantifier-scope guard, so a sibling scope rebinding an
 * assumption's variable would have its bound occurrences replaced
 * (`x = 0 && ex x (x != 0)` would collapse to F).
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_wff(tref root) {
	using tau = tree<node>;
	// Substitution must fold `T && T` even for a raw tree. Otherwise
	// the traversal visits that same conjunction again under the
	// rebuilt assumptions.
	use_hooks_guard<node> hooks_on(true);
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
			DBG(for ([[maybe_unused]] tref l : get_cnf_wff_clauses<node>(n))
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
		// Each assumption holds at the step of n, not below a temporal
		// operator that reads its atoms at other steps.
		tref simp = replace_at_current_step<node>(n, assignments);
		// If simp is false, current branch is not sat
		if (tau::get(simp).equals_F()) {
			// Remove branch
			return _F<node>();
		}
		// Rebuild assumptions. Sort the trimmed (always-positive) atoms,
		// not the re-negated ones: `syntactic_path_simplification_wff_comp`
		// recognises an equality only by its direct `bf_eq` child, so a
		// `!(x = y)` would lose the eq-first rule and leave the order to
		// node-hash tie-breaks. The order is observable: the interpreter
		// picks the first solvable disjunct, which decides the witness of
		// a free output.
		trefs sorted_keys;
		sorted_keys.reserve(assignments.size());
		for (auto& [v, k] : assignments) sorted_keys.push_back(v);
		std::ranges::stable_sort(sorted_keys,
			syntactic_path_simplification_wff_comp<node>);
		trefs sorted_assms;
		sorted_assms.reserve(sorted_keys.size());
		for (tref v : sorted_keys)
			sorted_assms.push_back(assignments[v] == tau::_F()
				? tau::build_wff_neg(v) : v);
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
	return pre_order<node>(root).template
		apply_unique<synt_path_simp_m>(down, visit);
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
 *
 * @pre Bound variables are renamed apart from free occurrences. The
 * substitution uses rewriter::replace_if, which descends through every
 * Boolean operation including `bf_fex`/`bf_fall` with no quantifier-scope
 * guard, so a sibling `fex`/`fall` rebinding an assumption's variable would
 * have its bound occurrences replaced.
 * @endinternal
 */
template <NodeType node>
tref syntactic_path_simplification_simplify_bf(tref root) {
	using tau = tree<node>;
	// Substitution must fold `1 & 1` even for a raw tree. Otherwise
	// the traversal visits that same conjunction again under the
	// rebuilt assumptions.
	use_hooks_guard<node> hooks_on(true);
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
	return pre_order<node>(root).template
		apply_unique<synt_path_simp_m>(down, visit);
}

// ── Public functions ──────────────────────────────────────────────────────────

/** @internal @copydoc syntactic_path_simplification @endinternal */
template <NodeType node>
tref syntactic_path_simplification(tref fm) {
	using tau = tree<node>;
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	// fm is reassigned below, so the cache key must be captured before any
	// mutation -- key is always the untouched argument.
	const tref key = fm;
	if (auto it = cache.find(key); it != cache.end()) return it->second;
	auto memo = [&](tref r) { return cache.emplace(key, r).first->second; };
#else
	auto memo = [](tref r) { return r; };
#endif // TAU_CACHE
	LOG_TRACE << "syntactic_path_simplification/fm: " << LOG_FM(fm);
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
	LOG_TRACE << "syntactic_path_simplification/res: " << LOG_FM(res);
	return memo(res);
}

/** @internal @copydoc syntactic_path_simplification_unsat_on_unchanged_negations @endinternal */
template <NodeType node>
tref syntactic_path_simplification_unsat_on_unchanged_negations(tref fm) {
	using tau = tree<node>;
#ifdef TAU_CACHE
	// An A/B measurement on the mixed_lookback cases of
	// test_integration-satisfiability-bool
	// showed medians of 11.23/12.88 s with the cache vs 11.51/16.09 s
	// without, so the cache stays.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(fm); it != cache.end()) return it->second;
	auto memo = [&](tref r) { return cache.emplace(fm, r).first->second; };
#else
	auto memo = [](tref r) { return r; };
#endif // TAU_CACHE
	if (tau::get(fm).is_term()) {
		if (tau::get(fm).equals_0() || tau::get(fm).equals_1())
			return memo(fm);
		// Resolve contradictions
		return memo(syntactic_path_simplification_simplify_bf<node>(fm));
	} else {
		// Resolve contradiction
		return memo(syntactic_path_simplification_simplify_wff<node>(fm));
	}
}

} // namespace idni::tau_lang
