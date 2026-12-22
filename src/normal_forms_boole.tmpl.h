// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_boole.tmpl.h - Boole decomposition, anti_prenex, quantifier elimination
// Split from normal_forms.tmpl.h for readability.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

namespace idni::tau_lang {


/**
 * @brief Do a single Boole decomposition step on term given the provided variable.
 * Assumes that the decomposition is valid.
 * @tparam node Tree node type
 * @param term The term on which to apply Boole decomposition step
 * @param var The variable on which to do Boole decomposition (a `variable`
 * node, not yet wrapped in `bf`)
 * @return `var p1 | var' p2` for the cofactors p1 = term[var:=1] and
 * p2 = term[var:=0]; the shared cofactor when both are equal; @p term itself
 * when it holds a non-Boolean subterm
 */
template<NodeType node>
tref term_boole_decomposition(tref term, tref var) {
	using tau = tree<node>;
	DBG(assert(tau::get(var).is(tau::variable));)
	LOG_TRACE << "term_boole_decomposition/term: " << LOG_FM(term);
	LOG_TRACE << "term_boole_decomposition/var: " << LOG_FM(var);
	if (tau::get(term).find_top(is_non_boolean_term<node>)) {
		LOG_DEBUG << "Term has a non-Boolean operation, not decomposed: "
			<< LOG_FM(term);
		return term;
	}
	var = tau::get(tau::bf, var);
	tref p1 = tau::get(term).replace(var, tau::_1(find_ba_type<node>(var)));
	// Ensure early detection of F
	p1 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p1);
	tref p2 = tau::get(term).replace(var, tau::_0(find_ba_type<node>(var)));
	// Ensure early detection of F
	p2 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p2);
	if (tau::get(p1) == tau::get(p2)) {
		LOG_TRACE << "term_boole_decomposition/p1: " << LOG_FM(p1);
		return p1;
	}
	// Build Boole decomposition step
	tref decomposition = tau::build_bf_or(
		tau::build_bf_and(var, p1), tau::build_bf_and(tau::build_bf_neg(var), p2)
	);
	LOG_TRACE << "term_boole_decomposition/decomposition: "
		<< LOG_FM(decomposition);
	return decomposition;
}

/// Per-level memo for the Boole decomposition recursions: memo[idx] maps a
/// (hash-consed) term already decomposed on vars[idx..] to its result.
using boole_memo_t = std::vector<std::unordered_map<tref, tref>>;

/// Memoized recursion of rec_term_boole_decomposition; @p memo needs one
/// entry per variable plus one.
template<NodeType node>
result<tref> rec_term_boole_decomposition(tref term, const trefs& vars, const size_t idx,
	const bool free_funcs, boole_memo_t& memo);

// Note: Recursion depth is bound by the number of variables, which should
// prevent a stack overflow due to tree size in all use cases
/**
 * @brief Recursively do Boole decomposition on term using the provided variables
 * starting at idx.
 * Assumes that the decomposition is valid for all provided variables.
 * @tparam node Tree node type
 * @param term Term on which to do Boole decomposition
 * @param vars The variables (or `bf_ref` function symbols) to do Boole
 * decomposition on
 * @param idx The current variable index
 * @param free_funcs `false` to normalize each leaf with normalize_ba and then
 * decompose it on its `bf_ref` function symbols; `true` when @p vars already
 * are those symbols
 * @return The resulting Boole decomposition, or the error of normalize_ba
 */
template<NodeType node>
result<tref> rec_term_boole_decomposition(tref term, const trefs& vars, const size_t idx,
	const bool free_funcs = false) {
	boole_memo_t memo(vars.size() + 1);
	return rec_term_boole_decomposition<node>(term, vars, idx, free_funcs, memo);
}

// One unmemoized level of rec_term_boole_decomposition: splits @p term on
// vars[idx] and recurses on both cofactors; at idx == vars.size() it
// normalizes the leaf (unless free_funcs). Errors come from normalize_ba.
template<NodeType node>
result<tref> rec_term_boole_decomposition_step(tref term, const trefs& vars, const size_t idx,
	const bool free_funcs, boole_memo_t& memo) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "rec_term_boole_decomposition_step/term: " << LOG_FM(term);
	if (tau::get(term).equals_0()) return r.with_value(term);
	if (tau::get(term).equals_1()) return r.with_value(term);
	if (idx == vars.size()) {
		if (!free_funcs) {
			TAU_TRY(tref nterm, normalize_ba<node>(term));
			term = nterm;
			auto func_syms = tau::get(term).select_top(is<node, tau::bf_ref>);
			if (!func_syms.empty()) {
				std::ranges::sort(func_syms, tau::subtree_less);
				TAU_TRY(tref decomp,
					rec_term_boole_decomposition<node>(term,
						func_syms, 0, true));
				term = decomp;
			}
		}
		LOG_TRACE << "rec_term_boole_decomposition_step/term: " << LOG_FM(term);
		return r.with_value(term);
	}
	DBG(assert(tau::get(vars[idx]).is(tau::variable) || tau::get(vars[idx]).is(tau::bf_ref));)
	tref p1 = tau::get(term).replace(vars[idx], tau::_1_trimmed(find_ba_type<node>(vars[idx])));
	// Ensure early detection of F
	p1 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p1);
	tref p2 = tau::get(term).replace(vars[idx], tau::_0_trimmed(find_ba_type<node>(vars[idx])));
	// Ensure early detection of F
	p2 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p2);
	// free_funcs has to be forwarded: without it every leaf of the recursion
	// re-enters the !free_funcs block above -- another normalize_ba, another
	// select_top(bf_ref) and another nested decomposition -- and terminates
	// only because substituting a top-level bf_ref also removes the nested
	// ones, i.e. on an invariant nothing states.
	if (tau::get(p1) == tau::get(p2)) {
		TAU_TRY(tref same, rec_term_boole_decomposition<node>(p1, vars,
			idx + 1, free_funcs, memo));
		LOG_TRACE << "rec_term_boole_decomposition_step/same: " << LOG_FM(same);
		return r.with_value(same);
	}
	TAU_TRY(tref q1, rec_term_boole_decomposition<node>(p1, vars, idx + 1, free_funcs, memo));
	TAU_TRY(tref q2, rec_term_boole_decomposition<node>(p2, vars, idx + 1, free_funcs, memo));
	p1 = q1;
	p2 = q2;
	if (tau::get(p1) == tau::get(p2)) {
		LOG_TRACE << "rec_term_boole_decomposition_step/p1: " << LOG_FM(p1);
		return r.with_value(p1);
	}
	tref var = tau::get(tau::bf, vars[idx]);
	// Build Boole decomposition
	if (tau::get(p1).equals_1())
		term = tau::build_bf_or(var,  p2);
	else if (tau::get(p2).equals_1())
		term = tau::build_bf_or(p1, tau::build_bf_neg(var));
	else term = tau::build_bf_or(tau::build_bf_and(var, p1),
		tau::build_bf_and(tau::build_bf_neg(var), p2));
	LOG_TRACE << "rec_term_boole_decomposition_step/term: " << LOG_FM(term);
	return r.with_value(term);
}

// Memoized on (term, idx): the cofactors of a term are hash-consed, so the
// same sub-term recurs at the same level whenever the function has shared
// cofactors (x1 ^ ... ^ xn has only two distinct ones per level).
template<NodeType node>
result<tref> rec_term_boole_decomposition(tref term, const trefs& vars, const size_t idx,
	const bool free_funcs, boole_memo_t& memo) {
	using tau = tree<node>;
	result<tref> r;
	if (tau::get(term).equals_0()) return r.with_value(term);
	if (tau::get(term).equals_1()) return r.with_value(term);
	auto& m = memo[idx];
	if (auto it = m.find(term); it != m.end()) return r.with_value(it->second);
	TAU_TRY(tref res, rec_term_boole_decomposition_step<node>(term, vars, idx, free_funcs, memo));
	m.emplace(term, res);
	return r.with_value(res);
}

/**
 * @brief Convert term to Boole normal form. Also treats normalization of
 * encountered tau constants.
 *
 * A term holding a non-Boolean subterm is only simplified by the pack's
 * `simplify_term` and normalize_ba, or returned unchanged when that does not
 * remove the non-Boolean part. Cached per term under `TAU_CACHE`.
 * @tparam node Tree node type
 * @param term The term to do the Boole decomposition on
 * @return The resulting Boole decomposition, or the error of simplify_term or
 * normalize_ba
 */
template<NodeType node>
result<tref> term_boole_decomposition(tref term) {
	using tau = tree<node>;
	result<tref> r;

	LOG_TRACE << "term_boole_decomposition/term: " << LOG_FM(term);
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(term); it != cache.end())
		return r.with_assert_check_value(it->second);
#endif // TAU_CACHE
	if (tau::get(term).find_top(is_non_boolean_term<node>)) {
		LOG_DEBUG << "Term has a non-Boolean operation, simplified by"
			" its algebra instead of decomposed: " << LOG_FM(term);
		[[maybe_unused]] const tref orig = term;
		TAU_TRY(tref simplified, node::ba::simplify_term(term));
		if (!simplified) {
			// A null term is a legitimate simplify_term result here,
			// not a failure -- fall back to the term unchanged.
			LOG_DEBUG << "Simplification produced no term, the term"
				" is kept as is";
			return r.with_assert_check_value(term);
		}
		// Guard: if simplification didn't change the term or still
		// contains non-boolean ops, return as-is to avoid infinite loop.
		if (simplified == term ||
		    tau::get(simplified).find_top(is_non_boolean_term<node>)) {
			LOG_DEBUG << "Simplification did not remove the non-Boolean"
				" operation, the term is kept as is: "
				<< LOG_FM(simplified);
			return r.with_assert_check_value(term);
		}
		term = simplified;
		TAU_TRY(tref res, normalize_ba<node>(term));
		LOG_TRACE << "term_boole_decomposition/res: " << LOG_FM(res);
		// Cache this branch too: it is the bv/tau-constant path, i.e. the
		// expensive one (simplify_term + normalize_ba), and callers hit it
		// repeatedly through apply_unique_until_change. Only orig is keyed:
		// res is not Boole-decomposed here, so it is not a fixed point, and a
		// res -> res entry would shadow the decomposition of an equal term.
#ifdef TAU_CACHE
		return r.with_assert_check_value(
			cache.emplace(orig, res).first->second);
#endif // TAU_CACHE
		return r.with_assert_check_value(res);
	}
	// Simple cases
	if (tau::get(term).equals_0() || tau::get(term).equals_1())
		return r.with_assert_check_value(term);
	tref bd = push_negation_in<node, false>(term);
	auto vars = get_free_vars_appearance_order<node>(bd);
	// No free var, so no boole decomposition step
	if (vars.empty()) {
		TAU_TRY(tref nb, normalize_ba<node>(bd));
		bd = nb;
		auto func_syms = tau::get(bd).select_top(is<node, tau::bf_ref>);
		std::ranges::sort(func_syms, tau::subtree_less);
		LOG_DEBUG << "No free variable: decomposing on the function"
			" symbols " << LOG_VAL(func_syms);
		TAU_TRY(tref dec, rec_term_boole_decomposition<node>(bd, func_syms, 0));
		bd = dec;
		LOG_TRACE << "term_boole_decomposition/bd: " << LOG_FM(bd);
#ifdef TAU_CACHE
		cache.emplace(bd, bd);
		return r.with_assert_check_value(
			cache.emplace(term, bd).first->second);
#endif // TAU_CACHE
		return r.with_assert_check_value(bd);
	}
	std::ranges::stable_sort(vars, variable_order_for_simplification<node>);
	LOG_DEBUG << "Boole decomposition of " << LOG_FM(bd)
		<< " on the variables " << LOG_VAL(vars);
	TAU_TRY(tref dec, rec_term_boole_decomposition<node>(bd, vars, 0));
	bd = dec;
	LOG_TRACE << "term_boole_decomposition/bd: " << LOG_FM(bd);
#ifdef TAU_CACHE
	cache.emplace(bd, bd);
	return r.with_assert_check_value(
		cache.emplace(term, bd).first->second);
#endif // TAU_CACHE
	return r.with_assert_check_value(bd);
}

// Note: Recursion depth is bound by the number of variables, which should
// prevent a stack overflow due to tree size in all use cases
 /**
 * @brief Recursively do Boole decomposition on formula using the provided variables
 * starting at idx.
 * Assumes that the decomposition is valid for all provided variables.
 * @tparam node Tree node type
 * @param formula The formula to do Boole decomposition on
 * @param vars The atomic formulas (BDD variables, see is_atomic_bdd_var) to
 * perform the Boole decomposition on, in decomposition order
 * @param idx The current variable index
 * @param memo Per-level memo, one entry per atom plus one
 * @return The resulting Boole decomposition
 */
template<NodeType node>
tref rec_boole_decomposition(tref formula, const trefs& vars, const size_t idx,
	boole_memo_t& memo);

/// rec_boole_decomposition with a fresh memo.
template<NodeType node>
tref rec_boole_decomposition(tref formula, const trefs& vars, const size_t idx) {
	boole_memo_t memo(vars.size() + 1);
	return rec_boole_decomposition<node>(formula, vars, idx, memo);
}

// One unmemoized level of rec_boole_decomposition: splits @p formula on the
// atom vars[idx] (replaced by T and F) and recurses on both cofactors.
template<NodeType node>
tref rec_boole_decomposition_step(tref formula, const trefs& vars, const size_t idx,
	boole_memo_t& memo) {
	using tau = tree<node>;
	LOG_TRACE << "rec_boole_decomposition_step/formula: " << LOG_FM(formula);
	if (idx == vars.size()) return formula;
	// Same atom kinds as boole_normal_form's is_atomic_bdd_var: decomposing
	// on an order atom treats it as an opaque Boolean variable, which is
	// sound.
	DBG(assert(is_atomic_bdd_var<node>(vars[idx]));)
	tref p1 = replace_at_current_step<node>(formula, vars[idx], tau::_T());
	// Ensure early detection of F
	p1 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p1);
	tref p2 = replace_at_current_step<node>(formula, vars[idx], tau::_F());
	// Ensure early detection of F
	p2 = syntactic_path_simplification_unsat_on_unchanged_negations<node>(p2);
	if (tau::get(p1) == tau::get(p2)) {
		tref same = rec_boole_decomposition<node>(p1, vars, idx + 1, memo);
		LOG_TRACE << "rec_boole_decomposition_step/same: " << LOG_FM(same);
		return same;
	}
	p1 = rec_boole_decomposition<node>(p1, vars, idx + 1, memo);
	p2 = rec_boole_decomposition<node>(p2, vars, idx + 1, memo);
	if (tau::get(p1) == tau::get(p2)) {
		LOG_TRACE << "rec_boole_decomposition_step/p1: " << LOG_FM(p1);
		return p1;
	}
	// Build Boole decomposition
	if (tau::get(p1).equals_T())
		formula = tau::build_wff_or(vars[idx], p2);
	else if (tau::get(p2).equals_T())
		formula = tau::build_wff_or(p1, tau::build_wff_neg(vars[idx]));
	else formula = tau::build_wff_or(tau::build_wff_and(vars[idx], p1),
		tau::build_wff_and(tau::build_wff_neg(vars[idx]), p2));
	LOG_TRACE << "rec_boole_decomposition_step/formula: " << LOG_FM(formula);
	return formula;
}

// Memoized on (formula, idx); see rec_term_boole_decomposition.
template<NodeType node>
tref rec_boole_decomposition(tref formula, const trefs& vars, const size_t idx,
	boole_memo_t& memo) {
	using tau = tree<node>;
	if (tau::get(formula).equals_F()) return formula;
	if (tau::get(formula).equals_T()) return formula;
	auto& m = memo[idx];
	if (auto it = m.find(formula); it != m.end()) return it->second;
	tref r = rec_boole_decomposition_step<node>(formula, vars, idx, memo);
	m.emplace(formula, r);
	return r;
}

// An equation side with more free variables than this is split into its
// operands before it is Boole-decomposed (see split_on_operands). A side with
// fewer is decomposed whole, as it always was: its decomposition is small, and
// the equation keeps the form it is printed in.
inline constexpr size_t boole_split_min_vars = 8;

// Whether the equation `lhs = rhs` (or `lhs != rhs`) is a meet equated to 1 or
// a join equated to 0 over many variables, whose two operands have no free
// variable in common, so that it is worth splitting into one equation per
// operand. Both are Boolean laws: `a & b = 1` holds iff `a = 1` and `b = 1`,
// and `a | b = 0` iff `a = 0` and `b = 0`. Operands that share a variable are
// left whole: the decomposition over all variables cancels across them (and
// squeeze_absorb has joined the equations that share variables into one on
// purpose). They are not used for a side with a non-Boolean operation, whose
// operands are simplified by the algebra of the type as a whole, nor for a
// side with a function call (its arguments are not read for the variables),
// nor for a type whose `&`, `|` and ends are not those of a Boolean algebra
// (an order of points, or a width not known yet).
template <NodeType node>
static bool split_on_operands(tref lhs, tref rhs) {
	using tau = tree<node>;
	const auto& l = tau::get(lhs);
	const bool meet = l.child_is(tau::bf_and) && tau::get(rhs).equals_1();
	const bool join = l.child_is(tau::bf_or) && tau::get(rhs).equals_0();
	if (!meet && !join) return false;
	if (l.find_top(is_non_boolean_term<node>)) return false;
	if (l.find_top(is<node, tau::bf_ref>)) return false;
	const size_t type = find_ba_type<node>(lhs);
	if (pack_type_is_non_aba_omcat<node>(type)
		|| pack_widening_holds_folds<node>(type)) return false;
	const trefs vars_a = get_free_vars_appearance_order<node>(l[0].first());
	const trefs vars_b = get_free_vars_appearance_order<node>(l[0].second());
	if (vars_a.size() + vars_b.size() <= boole_split_min_vars) return false;
	for (tref v : vars_a)
		if (subtree_vec_contains<node>(vars_b, v)) return false;
	return true;
}

// Step 2 of boole_normal_form and term_boole_normal_form: both sides of
// every equation and inequation of fm Boole-decomposed. A term the
// decomposition could not decide leaves its error in the result.
//
// The decomposition of a side over its variables has a path per cofactor, so
// a meet of n independent joins `(a1|b1) & ... & (an|bn)` equated to 1 costs
// 2^n paths when decomposed as one term, though each join alone has three.
// Such an equation is split first into one equation per operand (joined by
// `&&`; the inequation by `||`), so the cost is the sum of the operands and not
// their product. The result is the same condition. Only operands without a
// common variable are split, and only above boole_split_min_vars variables, so
// the formulas whose operands interact, and the small ones, are not touched.
template <NodeType node>
result<tref> boole_decompose_equation_terms(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	auto decompose = [&r](auto& self, tref c1, tref c2, bool eq) -> tref {
		if (split_on_operands<node>(c1, c2)) {
			const auto& op = tau::get(c1)[0];
			tref a = self(self, op.first(), c2, eq);
			tref b = self(self, op.second(), c2, eq);
			return eq ? tau::build_wff_and(a, b)
				: tau::build_wff_or(a, b);
		}
		auto d1 = r.merge_take(term_boole_decomposition<node>(c1));
		auto d2 = r.merge_take(term_boole_decomposition<node>(c2));
		return eq ? tau::build_bf_eq(d1.value_or(c1), d2.value_or(c2))
			: tau::build_bf_neq(d1.value_or(c1), d2.value_or(c2));
	};
	auto simp_eqs = [&decompose](tref n) {
		const auto& t = tau::get(n);
		const bool eq = t.child_is(tau::bf_eq);
		if (!eq && !t.child_is(tau::bf_neq)) return n;
		if (t.equals_T() || t.equals_F()) return n;
		return decompose(decompose, t[0].first(), t[0].second(), eq);
	};
	fm = pre_order<node>(fm).apply_unique_until_change(simp_eqs,
		visit_wff<node>);
	if (r.has_error()) return r;
	return r.with_value(fm);
}

/** @internal @copydoc boole_normal_form @endinternal */
template<NodeType node>
result<tref> boole_normal_form(tref formula) {
	using tau = tree<node>;
	LOG_TRACE << "boole_normal_form/formula: " << LOG_FM(formula);
	result<tref> r;
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	using report_cache_t = subtree_unordered_map<node, report>;
	static report_cache_t& report_cache
		= tree<node>::template create_cache<report_cache_t>();
	if (auto it = cache.find(formula); it != cache.end()) {
		if (auto rit = report_cache.find(formula); rit != report_cache.end())
			r.report().append(rit->second);
		return r.with_value(it->second);
	}
#endif // TAU_CACHE
	if (tau::get(formula).equals_T() || tau::get(formula).equals_F())
		return r.with_value(formula);
	// Step 1: Syntactically simplify formula
	TAU_TRY(tref bnf, syntactic_formula_simplification<node>(formula));
	LOG_DEBUG << "Boole normal form, step 1, syntactically simplified: "
		<< LOG_FM(bnf);
	// Squeeze and absorb for additional simplifications during term
	// normalization. If a blow-up appears in Boole normal form, this call
	// is the first suspect.
	bnf = squeeze_absorb<node>(bnf);
	LOG_DEBUG << "Boole normal form, equations in scope squeezed and"
		" absorbed: " << LOG_FM(bnf);
	// Step 2: Traverse formula, simplify all encountered equations
	TAU_TRY(bnf, boole_decompose_equation_terms<node>(bnf));
	LOG_DEBUG << "Boole normal form, step 2, terms of every equation"
		" Boole-decomposed: " << LOG_FM(bnf);
	// Step 3: Syntactically simplify resulting formula again after normalization of terms
	TAU_TRY(bnf, syntactic_formula_simplification<node>(bnf));
	TAU_TRY(bnf, fold_modular_value_cover<node>(bnf));
	LOG_DEBUG << "Boole normal form, step 3, simplified again: "
		<< LOG_FM(bnf);
	// Step 4: Convert formula to Boole normal form
	// First get atomic formulas without !=
	tref eq_bnf = normalize_atomic_formula_operators<node>(bnf);
	trefs atms = rewriter::select_top_until<node>(eq_bnf,
		is_atomic_bdd_var<node>, is_quantifier<node>);
	// No variables for Boole decomposition
	if (atms.empty()) {
		LOG_DEBUG << "Boole normal form, step 4 skipped: no atomic formula"
			" to decompose on";
		LOG_TRACE << "boole_normal_form/bnf: " << LOG_FM(bnf);
#ifdef TAU_CACHE
		cache.emplace(bnf, bnf);
		keep_messages_for_hits(report_cache, bnf, r.report());
		cache.emplace(formula, bnf);
		keep_messages_for_hits(report_cache, formula, r.report());
#endif // TAU_CACHE
		return r.with_value(bnf);
	}
	// Sort the BDD variables
	std::ranges::stable_sort(atms, atm_formula_order_for_simplification<node>);
	LOG_DEBUG << "Boole normal form, step 4, decomposing on the atomic"
		" formulas " << LOG_VAL(atms);
	// Apply Boole decomposition
	eq_bnf = rec_boole_decomposition<node>(eq_bnf, atms, 0);
	// Convert !(=) to != again
	eq_bnf = to_nnf<node>(eq_bnf);
	TAU_TRY(eq_bnf, simplify_using_equality<node>(eq_bnf));
	LOG_DEBUG << "Boole normal form: " << LOG_FM(eq_bnf);
	LOG_TRACE << "boole_normal_form/eq_bnf: " << LOG_FM(eq_bnf);
#ifdef TAU_CACHE
	cache.emplace(eq_bnf, eq_bnf);
	keep_messages_for_hits(report_cache, eq_bnf, r.report());
	cache.emplace(formula, eq_bnf);
	keep_messages_for_hits(report_cache, formula, r.report());
#endif // TAU_CACHE
	return r.with_value(eq_bnf);
}

/** @internal @copydoc term_boole_normal_form @endinternal */
template<NodeType node>
result<tref> term_boole_normal_form(tref formula) {
	using tau = tree<node>;
	result<tref> r;
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	using report_cache_t = subtree_unordered_map<node, report>;
	static report_cache_t& report_cache
		= tree<node>::template create_cache<report_cache_t>();
	if (auto it = cache.find(formula); it != cache.end()) {
		if (auto rit = report_cache.find(formula); rit != report_cache.end())
			r.report().append(rit->second);
		return r.with_value(it->second);
	}
#endif // TAU_CACHE
	if (tau::get(formula).equals_T() || tau::get(formula).equals_F())
		return r.with_value(formula);
	// Step 1: Syntactically simplify formula
	LOG_TRACE << "term_boole_normal_form/formula: " << LOG_FM(formula);
	TAU_TRY(tref tbnf, syntactic_formula_simplification<node>(formula));
	LOG_DEBUG << "Term Boole normal form, step 1, syntactically"
		" simplified: " << LOG_FM(tbnf);
	TAU_TRY(tbnf, boole_decompose_equation_terms<node>(tbnf));
	LOG_DEBUG << "Term Boole normal form, step 2, terms of every equation"
		" Boole-decomposed: " << LOG_FM(tbnf);
	// Step 3: Syntactically simplify resulting formula again after normalization of terms
	TAU_TRY(tbnf, syntactic_formula_simplification<node>(tbnf));
	TAU_TRY(tbnf, fold_modular_value_cover<node>(tbnf));
	LOG_TRACE << "term_boole_normal_form/tbnf: " << LOG_FM(tbnf);
#ifdef TAU_CACHE
	cache.emplace(tbnf, tbnf);
	keep_messages_for_hits(report_cache, tbnf, r.report());
	cache.emplace(formula, tbnf);
	keep_messages_for_hits(report_cache, formula, r.report());
#endif // TAU_CACHE
	return r.with_value(tbnf);
}

// Whether every stream of fm is read at step t: no lookback and no fixed
// step. Every clause of such a formula starts at step 0 (README "Lookback
// initialization"), so its `&&` and `||` above the temporal operators are
// the Boolean ones.
template <NodeType node>
static bool streams_read_step_t_only(tref fm) {
	using tau = tree<node>;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) || get_io_var_shift<node>(v) != 0)
			return false;
	return true;
}

// Absorption on the conjunctions and disjunctions above the temporal
// operators of fm: (A || B) && B is B, and (A && B) || B is B. A conjunct
// is dropped when another conjunct has all its disjuncts among those of the
// first one (it implies the first one), and dually for the disjuncts of a
// disjunction; of two equal operands the first stays. The operands are
// compared as written, nothing below a negation, a quantifier or a temporal
// operator is read, and fm is returned unchanged when nothing is absorbed.
// The DNF route gets this from reduce; a formula left as written gets it
// here, with no DNF. Only for a formula whose `&&` and `||` are the Boolean
// ones (streams_read_step_t_only): with lookbacks a clause starts at its
// deepest one, and A && B need not imply B.
template <NodeType node>
static tref absorb_temporal_layer(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	const bool conj = t.child_is(tau::wff_and);
	if (!conj && !t.child_is(tau::wff_or)) return fm;
	trefs parts = conj ? get_cnf_wff_clauses<node>(fm)
		: get_dnf_wff_clauses<node>(fm);
	bool changed = false;
	for (tref& p : parts) {
		tref q = absorb_temporal_layer<node>(p);
		changed = changed || q != p;
		p = q;
	}
	// the operands of each part under the other connective, and for each
	// such operand the parts that hold it
	std::vector<subtree_unordered_set<node>> ops(parts.size());
	subtree_unordered_map<node, std::vector<size_t>> holders;
	for (size_t i = 0; i < parts.size(); ++i)
		for (tref o : conj ? get_dnf_wff_clauses<node>(parts[i])
				: get_cnf_wff_clauses<node>(parts[i]))
			if (ops[i].insert(o).second) holders[o].push_back(i);
	std::vector<bool> absorbed(parts.size(), false);
	for (size_t j = 0; j < parts.size(); ++j) {
		// a part that holds every operand of part j holds this one
		for (size_t i : holders[*ops[j].begin()]) {
			if (i == j || absorbed[i]) continue;
			if (ops[j].size() > ops[i].size()
				|| (ops[j].size() == ops[i].size() && j > i)) continue;
			if (std::ranges::all_of(ops[j], [&](tref o) {
				return ops[i].contains(o); })) absorbed[i] = true;
		}
	}
	trefs kept;
	for (size_t i = 0; i < parts.size(); ++i)
		if (!absorbed[i]) kept.push_back(parts[i]);
	if (!changed && kept.size() == parts.size()) return fm;
	return conj ? tau::build_wff_and(kept) : tau::build_wff_or(kept);
}

// Whether no time constraint of fm stands in the way of leaving its nested
// temporal operators as written. The statements of fm are its top-level
// conjuncts, an always among them once per conjunct of its body (always
// (X && Y) is always X && always Y). Statements that share a stream, a
// variable or an uninterpreted constant form a group, and the groups are
// independent of each other. A time constraint is let through when every
// statement of its group is plain: an always or a sometimes with no temporal
// operator in its body, or a formula with none at all. Such a group holds
// nothing that is left as written for its own sake; the nested operators
// are in other groups, left as written as they are without it, and the
// group is read as it is beside a U. A time constraint anywhere else keeps
// the formula on the DNF route.
template <NodeType node>
static bool time_constraints_stand_apart(tref fm) {
	using tau = tree<node>;
	auto has_constraint = [](tref f) {
		return tau::get(f).find_top(is<node, tau::constraint>) != nullptr;
	};
	if (!has_constraint(fm)) return true;
	auto has_temporal = [](tref f) {
		return tau::get(f).find_top(is_temporal_quantifier<node>)
			!= nullptr;
	};
	// a statement, the group it belongs to, whether it is plain and
	// whether it has a time constraint
	struct statement { size_t group; bool plain, timed; };
	std::vector<statement> statements;
	std::map<std::string, size_t> group_of_name;
	auto find = [&](size_t g) {
		while (statements[g].group != g) g = statements[g].group;
		return g;
	};
	auto add = [&](tref f, bool plain) {
		const size_t id = statements.size();
		statements.push_back({ id, plain, has_constraint(f) });
		std::set<std::string> names;
		const auto& t = tau::get(f);
		for (tref v : t.select_top(is_child<node, tau::io_var>))
			names.insert("s:" + get_var_name<node>(v));
		for (tref v : t.get_free_vars())
			if (!tau::get(v).child_is(tau::io_var))
				names.insert("v:" + tau::get(v).to_str());
		for (tref u : t.select_all(is_uconst<node>))
			names.insert("c:" + tau::get(u).to_str());
		for (const std::string& n : names) {
			auto [it, fresh] = group_of_name.emplace(n, id);
			if (!fresh) statements[find(it->second)].group = find(id);
		}
	};
	for (tref c : get_cnf_wff_clauses<node>(fm)) {
		const auto& t = tau::get(c);
		if (t.child_is(tau::wff_always))
			for (tref b : get_cnf_wff_clauses<node>(tau::trim2(c)))
				add(b, !has_temporal(b));
		else add(c, t.child_is(tau::wff_sometimes)
			? !has_temporal(tau::trim2(c)) : !has_temporal(c));
	}
	// a group with a time constraint and a statement that is not plain
	std::set<size_t> timed, not_plain;
	for (size_t i = 0; i < statements.size(); ++i) {
		if (statements[i].timed) timed.insert(find(i));
		if (!statements[i].plain) not_plain.insert(find(i));
	}
	return std::ranges::none_of(timed, [&](size_t g) {
		return not_plain.contains(g); });
}

/** @internal @copydoc temporal_layer_left_as_written @endinternal */
template <NodeType node>
bool temporal_layer_left_as_written(tref fm) {
	using tau = tree<node>;
	// Full LTL / CTL* operators manage their own temporal scope; do not
	// wrap them in wff_always — pass through unchanged. wff_sometimes is
	// NOT here: like wff_always, it is decided by the safety pipeline and
	// goes through the always/sometimes machinery. A/E and
	// wff_semantic_neg belong here too (kept in sync with
	// is_temporal_quantifier) — without them a formula whose only
	// branching-time ops are A/E would fall into the always/sometimes
	// machinery, where those atoms are not BDD vars and get dropped.
	auto is_ltl_op_node = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tau::wff_until
		    || nt == tau::wff_release || nt == tau::wff_weak_until
		    || nt == tau::wff_since || nt == tau::wff_trigger
		    || nt == tau::wff_A || nt == tau::wff_E
		    || nt == tau::wff_semantic_neg;
	};
	if (tau::get(fm).find_top(is_ltl_op_node)) return true;
	// An always or sometimes with a temporal operator in its body is full
	// LTL too. Its temporal layer in DNF can grow exponentially: n pairs
	// (G F a -> G F b) give 2^n clauses, which ltlsynt may then fail to
	// translate, while the LTL pipeline reads the formula as written. Only
	// a formula whose streams all read step t is left as is: the always
	// part merged in normalize_temporal_quantifiers gives statements with
	// lookbacks one start (README "Lookback initialization"). A time
	// constraint is let through in statements that are independent of the
	// nested ones (time_constraints_stand_apart).
	auto nested = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.child_is(tau::wff_always)
			&& !t.child_is(tau::wff_sometimes)) return false;
		return tau::get(t[0].first()).find_top(
			is_temporal_quantifier<node>) != nullptr;
	};
	if (!tau::get(fm).find_top(nested)) return false;
	return streams_read_step_t_only<node>(fm)
		&& time_constraints_stand_apart<node>(fm);
}

/** @internal @copydoc normalize_temporal_quantifiers @endinternal */
template <NodeType node, bool normalize_scopes>
result<tref> normalize_temporal_quantifiers(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "normalize_temporal_quantifiers/fm: " << LOG_FM(fm);
	// norm keeps returning a plain tref -- the tree walker below uses its
	// return value as the replacement node -- but merges each decomposition
	// report into r first, falling back to the argument only afterward; an
	// error it merged ends the function before a value is set.
	auto norm = [&r](tref arg) {
		if (!normalize_scopes) return arg;
		return r.merge_take(term_boole_normal_form<node>(arg)).value_or(arg);
	};
	auto st_aw = [](tref n) {
		return is_child<node>(n, tau::wff_sometimes)
			|| is_child<node>(n, tau::wff_always);
	};
	auto rm_temp_quant = [&st_aw](tref n) {
		if (st_aw(n)) return tau::trim2(n);
		return n;
	};
	if (temporal_layer_left_as_written<node>(fm)) {
		// The reductions that need no DNF still run: absorption can drop
		// the operand that makes the formula full LTL, or one the LTL
		// pipeline cannot read, and what is left is decided as before.
		tref absorbed = streams_read_step_t_only<node>(fm)
			? absorb_temporal_layer<node>(fm) : fm;
		if (absorbed != fm) {
			LOG_DEBUG << "Absorbed above the temporal operators: "
				<< LOG_FM(absorbed);
		}
		if (temporal_layer_left_as_written<node>(absorbed)) {
			LOG_DEBUG << "Formula has LTL or CTL* operators, or nests "
				"temporal operators and reads step t only: left as is";
			return r.with_value(absorbed);
		}
		LOG_DEBUG << "Nothing of what is left is kept as written: its "
			"temporal layer is normalized";
		fm = absorbed;
	}
	if (has_temp_var<node>(fm)) {
		const bool has_temp_quant = tau::get(fm).find_top(st_aw);
		if (has_temp_quant) {
			// By assumption, all temporal variables are explicitly
			// quantified by temporal quantifier without nesting.
			// DNF conversion is only done on temporal level
			TAU_TRY(fm, temporal_layer_to_dnf<node>(fm));
			// reduce reads each always statement as a variable of its
			// own, but the always statements of a clause form one always
			// part, enforced from its deepest lookback. Merge them first,
			// or reduce folds statements that start at different steps.
			fm = merge_clause_always_statements<node>(fm);
			// Simplify temporal layer
			TAU_TRY(fm, reduce<node>(fm));
			LOG_DEBUG << "Temporal layer in reduced DNF: " << LOG_FM(fm);
			trefs clauses = get_dnf_wff_clauses<node>(fm);
			tref non_temp_clauses = tau::_F();
			tref res = tau::_F();
			for (tref clause : clauses) {
				if (!has_temp_var<node>(clause)) {
					// Remove all temporal quantifiers
					clause = pre_order<node>(clause).
							apply_unique(rm_temp_quant);
					non_temp_clauses = tau::build_wff_or(
						non_temp_clauses, clause);
					continue;
				}
				tref always_part = tau::_T();
				tref staying = tau::_T();
				// In each clause squeeze all always statements
				for (tref conj : get_cnf_wff_clauses<node>(clause)) {
					// All parts are temporally quantified
					// NOTE: conjuncts may be temporal without G/F wrapping (e.g. bare
					// constraints like [t>0], S/T operators, pointwise revision output);
					// the code below handles them correctly so the assertion is removed.
					if (!has_temp_var<node>(conj))
						always_part = tau::build_wff_and(
							always_part, rm_temp_quant(conj));
					// TODO: always conjunction is inefficient
					else if (!is_child<node>(conj, tau::wff_sometimes))
						always_part = always_conjunction<node>(
							always_part, conj);
					else staying = tau::build_wff_and(
						staying,
						tau::build_wff_sometimes(
							norm(tau::trim2(conj))));
				}
				always_part = tau::build_wff_always(norm(always_part));
				clause = tau::build_wff_and(always_part, staying);
				LOG_DEBUG << "Clause with its always statements merged"
					" into one: " << LOG_FM(clause);
				res = tau::build_wff_or(res, clause);
			}
			if (!tau::get(non_temp_clauses).equals_F()) {
				non_temp_clauses = tau::build_wff_always(
					norm(non_temp_clauses));
				res = tau::build_wff_or(res, non_temp_clauses);
			}
			if (r.has_error()) return r;
			LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
			return r.with_value(res);
		} else {
			// Temporal variable without temporal quantifier
			// By assumption we quantify fm universally
			LOG_DEBUG << "Temporal variables without a temporal quantifier:"
				" the formula is quantified by always";
			tref res = build_wff_always<node>(norm(fm));
			if (r.has_error()) return r;
			LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
			return r.with_value(res);
		}
	} else {
		// No temporal variable, so no temporal quantifier needed
		LOG_DEBUG << "No temporal variable: temporal quantifiers dropped";
		fm = pre_order<node>(fm).apply_unique(rm_temp_quant);
		tref res = norm(fm);
		if (r.has_error()) return r;
		LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
		return r.with_value(res);
	}
}


/** @internal @copydoc pnf @endinternal */
template <NodeType node>
result<tref> pnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !tau::get(fm).is(tau::wff)) return r.with_assert_check_error(
		code::invalid_argument, messages::invalid_arguments);
	LOG_TRACE << "pnf/fm: " << LOG_FM(fm);
	// In negation normal form a quantifier is only below &&, || and other
	// quantifiers, or below an operator it cannot be moved out of.
	tref n = to_nnf<node>(fm);
	// Tau does not read a formula with a temporal operator as the formula
	// of its operands: normalize puts every conjunct of a clause that is
	// not a sometimes into the always part, and it never removes a
	// quantifier above the temporal layer. So a binder moved over a
	// temporal operand changes the meaning even when no quantifier is
	// under the operator: (ex x x != y) && sometimes o1[t] = 0 is read as
	// a sometimes, ex x (x != y && sometimes o1[t] = 0) as always
	// sometimes. A formula with both an `all` or `ex` and a temporal
	// operator (past, LTL and CTL* ones included) is refused; with no
	// temporal operator the formula is read as one whole, under always
	// when it has a stream, so moving its binders keeps its meaning.
	auto is_temporal = [](tref x) {
		const tau& t = tau::get(x);
		return is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically);
	};
	auto mixes = [&](tref x) {
		return tau::get(x).find_top(is_temporal)
			&& tau::get(x).find_top(is_quantifier<node>);
	};
	if (mixes(fm) || mixes(n)) return r.with_error(
		code::unsupported_operation, "Prenex normal form: Tau reads a "
		"formula with always, sometimes or another temporal operator by "
		"its temporal layer, so a quantifier cannot be moved over a "
		"temporal operator, nor out of one, without changing the "
		"meaning; no prenex normal form is given for a formula with "
		"both a quantifier and a temporal operator");
	// Which subtrees hold an `all` or `ex`, terms included, once per
	// shared subtree: the walk below goes position by position only along
	// the paths to the binders and takes every other subtree whole.
	std::unordered_map<tref, bool> binder_below;
	auto holds_binder = [&](auto& self, tref x) -> bool {
		if (auto it = binder_below.find(x); it != binder_below.end())
			return it->second;
		poll_limits();
		bool res = is_quantifier<node>(x);
		for (tref c : tau::get(x).children()) {
			if (res) break;
			res = self(self, c);
		}
		binder_below.emplace(x, res);
		return res;
	};
	// Every binder gets a name of its own, numeric (as bound names are)
	// and above every numeric name the formula has, so no name is bound
	// twice and none is also free. Then for a binder Q x of one operand of
	// && or ||, x is not free in the other operand, and the domain of every
	// type is not empty, so (Q x A) && B = Q x (A && B), and so for ||.
	int_t next = max_bound_var_id<node>(n);
	struct binder { bool all; tref var; };
	std::vector<binder> prefix;
	// The new name of each name bound by a binder in scope; the walk
	// renames a subtree with no binder once, with all of them, so a deep
	// prefix costs no renaming per binder.
	subtree_map<node, tref> names;
	// Why there is no prenex normal form given; empty while there is one.
	std::string refused;
	// The quantifier-free matrix of m with its names renamed; the binders
	// of m, outermost first, are appended to prefix. The walk is over the
	// tree, not the shared subtrees: two equal subformulas at two places
	// get binders of their own.
	auto matrix = [&](auto& self, tref m) -> tref {
		poll_limits();
		// A functional quantifier binding a renamed name is renamed
		// with it, which keeps its binding.
		if (!holds_binder(holds_binder, m)) return names.empty() ? m
			: rewriter::replace<node>(m, names);
		const tau& t = tau::get(m);
		const bool is_and = t.child_is(tau::wff_and);
		if (is_and || t.child_is(tau::wff_or)) {
			tref a = self(self, t[0].first());
			if (!a) return nullptr;
			tref b = self(self, t[0].second());
			if (!b) return nullptr;
			return is_and ? tau::build_wff_and(a, b)
				: tau::build_wff_or(a, b);
		}
		const bool is_all = t.child_is(tau::wff_all);
		if (is_all || t.child_is(tau::wff_ex)) {
			tref var = t[0].first(), body = t[0].second();
			if (next == std::numeric_limits<int_t>::max()) {
				refused = "Prenex normal form: the formula has "
					"a variable whose name is too large a "
					"number to name its binders apart";
				return nullptr;
			}
			tref nvar = tau::build_variable(std::to_string(++next),
				tau::get(var).get_ba_type());
			prefix.push_back({ is_all, nvar });
			// The binder shadows a binder of the same name above it
			// for its body only.
			auto above = names.find(var);
			const tref shadowed = above == names.end() ? nullptr
				: above->second;
			names.insert_or_assign(var, nvar);
			tref res = self(self, body);
			if (shadowed) names.insert_or_assign(var, shadowed);
			else names.erase(var);
			return res;
		}
		// The temporal operators were refused above; a quantifier under
		// any other operator that negation normal form leaves (or in a
		// term) is not moved out of it.
		refused = "Prenex normal form: a quantifier under an operator "
			"other than &&, || and the quantifiers cannot be moved "
			"out of it, so no prenex normal form is given for this "
			"formula";
		return nullptr;
	};
	tref res = matrix(matrix, n);
	if (!res) return r.with_error(code::unsupported_operation, refused);
	for (size_t i = prefix.size(); i-- > 0; )
		res = prefix[i].all
			? tau::build_wff_all(prefix[i].var, res, false)
			: tau::build_wff_ex(prefix[i].var, res, false);
	// The names given above become the canonical ones: the innermost
	// binder is 1.
	res = canonize_quantifier_ids<node>(res);
	LOG_TRACE << "pnf/res: " << LOG_FM(res);
	return r.with_assert_check_value(res);
}

} // namespace idni::tau_lang
