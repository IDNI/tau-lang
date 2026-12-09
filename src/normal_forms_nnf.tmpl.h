// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_nnf.tmpl.h - Negation normal form, push_negation, to_dnf/to_cnf
// Split from normal_forms.tmpl.h for readability.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

namespace idni::tau_lang {


/**
 * @brief Push one negation one level down, or desugar one connective.
 *
 * For a negated wff (`is_wff`) or bf (`!is_wff`) node, returns the dual of
 * the negated connective with the negation moved onto its operands
 * (De Morgan, quantifier, temporal, LTL, CTL* and comparison duals, and the
 * sugar connectives). For a wff whose child is `->`, `<-`, `<->`, `^^` or
 * `? :`, rebuilds it with the construction builders, which desugar it.
 * @tparam node Tree node type.
 * @tparam is_wff `true` for wff rules, `false` for bf rules.
 * @param fm A `wff` or `bf` node.
 * @return The rewritten node, or @p fm when no rule applies.
 */
template <NodeType node, bool is_wff>
tref push_negation_one_in(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	// Tau formula rules
	if constexpr (is_wff) if (t.op_is(tau::wff_neg)) {
		const tau& ct = t.op_tree()[0];
		if (!ct.has_child()) return fm;
		switch (ct.op_tree().value.nt) {
			// !!A ::= A. Without this case to_nnf cannot remove a
			// double negation and depends on the construction hooks
			// doing it -- which squeeze_absorb switches off.
			case tau::wff_neg: return ct.op_tree().first();
			case tau::wff_and: return tau::build_wff_or(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::wff_or: return tau::build_wff_and(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::bf_eq: return tau::build_bf_neq(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_neq: return tau::build_bf_eq(ct.op_tree().first(), ct.op_tree().second());
			case tau::wff_ex: return tau::build_wff_all(ct.op_tree().first(),
						tau::build_wff_neg(ct.op_tree().second()), false);
			case tau::wff_all: return tau::build_wff_ex(ct.op_tree().first(),
						tau::build_wff_neg(ct.op_tree().second()), false);
			case tau::wff_always: return tau::build_wff_sometimes(
						tau::build_wff_neg(ct.op_tree().first()));
			case tau::wff_sometimes: return tau::build_wff_always(
						tau::build_wff_neg(ct.op_tree().first()));
			// LTL(ABA) NNF duals:
			//   ¬(φ U ψ) = (¬φ) R (¬ψ)
			//   ¬(φ R ψ) = (¬φ) U (¬ψ)
			//   ¬(φ W ψ) = (¬φ R ¬ψ) ∧ F(¬φ)  [dual is strong-release M]
			case tau::wff_until: return tau::build_wff_release(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::wff_release: return tau::build_wff_until(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::wff_weak_until: {
				tref neg_l = tau::build_wff_neg(ct.op_tree().first());
				tref neg_r = tau::build_wff_neg(ct.op_tree().second());
				// ¬(φ W ψ) = (¬φ R ¬ψ) ∧ F(¬φ)
				return tau::build_wff_and(
					tau::build_wff_release(neg_l, neg_r),
					tau::build_wff_sometimes(neg_l));
			}
			// ¬(φ S ψ) = ¬φ T ¬ψ  (past duals)
			case tau::wff_since: return tau::build_wff_trigger(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::wff_trigger: return tau::build_wff_since(
						tau::build_wff_neg(ct.op_tree().first()),
						tau::build_wff_neg(ct.op_tree().second()));
			// CTL* NNF duals: ¬A χ = E ¬χ,  ¬E χ = A ¬χ
			case tau::wff_A: return tau::build_wff_E(
						tau::build_wff_neg(ct.op_tree().first()));
			case tau::wff_E: return tau::build_wff_A(
						tau::build_wff_neg(ct.op_tree().first()));
			case tau::bf_lt: return tau::build_bf_nlt(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_nlt: return tau::build_bf_lt(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_lteq: return tau::build_bf_nlteq(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_nlteq: return tau::build_bf_lteq(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_gt: return tau::build_bf_ngt(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_ngt: return tau::build_bf_gt(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_gteq: return tau::build_bf_ngteq(ct.op_tree().first(), ct.op_tree().second());
			case tau::bf_ngteq: return tau::build_bf_gteq(ct.op_tree().first(), ct.op_tree().second());
			// Negated sugar connectives, dualised with the same builders
			// the construction hooks use. See the bare-sugar block below
			// for why these can reach to_nnf at all.
			case tau::wff_imply: return tau::build_wff_and(
						ct.op_tree().first(),
						tau::build_wff_neg(ct.op_tree().second()));
			case tau::wff_rimply: return tau::build_wff_and(
						ct.op_tree().second(),
						tau::build_wff_neg(ct.op_tree().first()));
			case tau::wff_equiv: return tau::build_wff_xor(
						ct.op_tree().first(), ct.op_tree().second());
			case tau::wff_xor: return tau::build_wff_equiv(
						ct.op_tree().first(), ct.op_tree().second());
			case tau::wff_conditional: return tau::build_wff_conditional(
						ct.op_tree().first(),
						tau::build_wff_neg(ct.op_tree().child(1)),
						tau::build_wff_neg(ct.op_tree().child(2)));
			default: return fm;
		}
	}
	// The sugar connectives the construction hooks always rewrite away
	// (`->`, `<-`, `<->`, `^^`, `? :`) can still reach here: a tree built
	// with hooks off keeps them, and a Tau-BA constant is parsed exactly
	// that way -- `tau_spec` sets `reget_with_hooks = false` and, unlike
	// every other parsed formula, a constant never goes through
	// `api::simplify` (whose `reget` is what desugars them everywhere
	// else). Negation normal form means `&&`, `||` and negated atoms and
	// nothing else, and every consumer of it reads the tree that way:
	// `simplify_using_equality` walked into an implication and registered
	// its antecedent as an *asserted* equality of the enclosing conjunctive
	// scope, rewriting and dropping the surrounding conjuncts and returning
	// a formula that was neither implied by nor implying the input
	// (issue #69). Rewrite them here with the hooks' own builders so the
	// contract to_nnf's callers rely on actually holds.
	if constexpr (is_wff) if (t.is_wff()) switch (t.op_tree().value.nt) {
		case tau::wff_imply: return tau::build_wff_imply(
					t.op_tree().first(), t.op_tree().second());
		case tau::wff_rimply: return tau::build_wff_rimply(
					t.op_tree().first(), t.op_tree().second());
		case tau::wff_equiv: return tau::build_wff_equiv(
					t.op_tree().first(), t.op_tree().second());
		case tau::wff_xor: return tau::build_wff_xor(
					t.op_tree().first(), t.op_tree().second());
		case tau::wff_conditional: return tau::build_wff_conditional(
					t.op_tree().first(), t.op_tree().child(1),
					t.op_tree().child(2));
		default: break;
	}
	// Boolean function rules
	if constexpr (!is_wff) if (t.op_is(tau::bf_neg)) {
		const tau& ct = t.op_tree()[0];
		if (!ct.has_child()) return fm;
		switch (ct.op_tree().value.nt) {
			// A'' ::= A, the bf dual of the wff_neg case above.
			case tau::bf_neg: return ct.op_tree().first();
			case tau::bf_and: return tau::build_bf_or(
				tau::build_bf_neg(ct.op_tree().first()),
				tau::build_bf_neg(ct.op_tree().second()));
			case tau::bf_or: return tau::build_bf_and(
				tau::build_bf_neg(ct.op_tree().first()),
				tau::build_bf_neg(ct.op_tree().second()));
			case tau::bf_xor: {
				// TODO: strategy for negating first or second argument
				return tau::build_bf_xor(tau::build_bf_neg(ct.op_tree().first()), ct.op_tree().second());
			}
			default: return fm;
		}
	}
	return fm;
}

/** @internal @copydoc push_negation_in @endinternal */
template <NodeType node, bool is_wff>
tref push_negation_in(tref fm) {
	auto pn = [](tref n) {
		return push_negation_one_in<node, is_wff>(n);
	};
	if constexpr (is_wff) return pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::push_negation_in_m>(
							pn, visit_wff<node>);
	else return pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::push_negation_in_m>(pn);
}

// The distribution step of to_dnf (an `&` of two DNFs at n) or to_cnf (cnf:
// an `|` of two CNFs), followed by a reduce: n when distributing changes
// nothing, nullptr with the reduce error merged into r. merge_always merges
// the always statements of each clause before the reduce.
template <NodeType node, bool cnf, bool merge_always = false>
tref distribute_normal_form_layer(tref n, result<tref>& r) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref d = distribute_normal_forms<node, cnf>(t.op_tree().first(),
		t.op_tree().second());
	// Compare structurally: `d` is a freshly built root with no right
	// sibling while `n` generally has one, so a raw tref comparison reports
	// "changed" even for a no-op distribution and pays a full reduce for
	// nothing.
	if (tau::get(d) == tau::get(n)) return n;
	if constexpr (merge_always) d = merge_clause_always_statements<node>(d);
	auto red = reduce<node, cnf>(d);
	if (!red.has_value()) {
		r.merge(std::move(red));
		return nullptr;
	}
	return red.value();
}

/** @internal @copydoc to_dnf @endinternal */
template <NodeType node, bool is_wff>
result<tref> to_dnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "to_dnf/fm: " << LOG_FM(fm);
	auto layer_to_dnf = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (is_wff ? t.is_wff() && t.op_is(tau::wff_and)
			: t.is_bf() && t.op_is(tau::bf_and))
				return distribute_normal_form_layer<node, false>(n, r);
		return n;
	};
	// Push negation in and expand XOR in the same pre-order step: the
	// distribution below and the reduce() it calls read only `&`, `|` and
	// negated literals, so a `bf_xor` left in place was later expanded by
	// reduce() with its negations unpushed and read as a clause (issue #129).
	auto pn = [](const auto& n) {
		tref r = push_negation_one_in<node, is_wff>(n);
		if constexpr (!is_wff) r = apply_xor_def<node>(r);
		return r;
	};
	tref out;
	if constexpr (is_wff) out = pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::to_dnf_m>(
					pn, visit_wff<node>, layer_to_dnf);
	else out = pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::to_dnf_m>(
					pn, all, layer_to_dnf);
	LOG_TRACE << "to_dnf/out: " << LOG_FM(out);
	return r.with_value(out);
}

// True when every always statement of fm starts at step 0: fm has no
// constraint, and each of its streams reads step t (no shift, no fixed
// step), so no statement has a lookback.
template <NodeType node>
bool always_statements_start_together(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.find_top(is<node, tau::constraint>)) return false;
	for (tref v : t.select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) || get_io_var_shift<node>(v) != 0)
			return false;
	return true;
}

// The temporal layer of fm in DNF: like to_dnf, but the descent stops at
// every temporal quantifier, whose body is left as it is. With merge, the
// always statements of each clause are merged before every reduce (see
// merge_clause_always_statements). A failed reduce travels in the returned
// result.
template <NodeType node>
result<tref> temporal_layer_to_dnf(tref fm, bool merge) {
	using tau = tree<node>;
	result<tref> r;
	auto layer_to_dnf = [&](tref n) -> tref {
		if (tau::get(n).op_is(tau::wff_and)) return merge
			? distribute_normal_form_layer<node, false, true>(n, r)
			: distribute_normal_form_layer<node, false, false>(n, r);
		return n;
	};
	// Pushing `!` over `&&` splits a conjunction of always statements, so
	// its operand is first put in DNF with each clause merged: the negation
	// then reads the clause's always part as a whole.
	auto pn = [&](tref n) {
		const auto& t = tau::get(n);
		if (merge && t.op_is(tau::wff_neg) && tau::get(t.op_tree().first())
				.op_is(tau::wff_and))
		{
			tref c = t.op_tree().first();
			auto d = temporal_layer_to_dnf<node>(c, merge);
			if (!d.has_value()) {
				r.merge(std::move(d));
				return n;
			}
			if (tref m = merge_clause_always_statements<node>(
				d.value()); m != c)
					n = tau::build_wff_neg(m);
		}
		return push_negation_one_in<node>(n);
	};
	auto visit = [](tref n){
		if (is_temporal_quantifier<node>(n)) return false;
		return true;
	};
	tref out = pre_order<node>(fm).apply_unique(pn, visit, layer_to_dnf);
	if (r.has_error()) return r;
	return r.with_value(out);
}

// The always statements of a clause are one always part, enforced from its
// deepest lookback, so they are merged before each reduce, which reads every
// statement as a variable of its own. When they all start at step 0 they
// are one always part already (`G a && G b` is `G (a && b)`), and merging
// only renames them: `!(G a && G b)` becomes `F !(a && b)`, an atom beside
// `F !a` and `F !b`, which reduce cannot cancel against `G a`. Each `<->`
// negates a conjunction, so a chain of them over always statements grew
// clauses reduce could not fold: four statements took minutes. Such a
// formula is put in DNF without the merges; normalize_temporal_quantifiers
// still merges the clauses of the result.
template <NodeType node>
result<tref> temporal_layer_to_dnf(tref fm) {
	return temporal_layer_to_dnf<node>(fm,
		!always_statements_start_together<node>(fm));
}

/** @internal @copydoc to_cnf @endinternal */
template <NodeType node, bool is_wff>
result<tref> to_cnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "to_cnf/fm: " << LOG_FM(fm);
	auto layer_to_cnf = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (is_wff ? t.is_wff() && t.op_is(tau::wff_or)
			: t.is_bf() && t.op_is(tau::bf_or))
				return distribute_normal_form_layer<node, true>(n, r);
		return n;
	};
	// See to_dnf: XOR is expanded while descending, here straight into its
	// conjunctive shape `(A | B) & (A' | B')` so no distribution is needed.
	auto pn = [](tref n) {
		tref r = push_negation_one_in<node, is_wff>(n);
		if constexpr (!is_wff) r = apply_xor_def_cnf<node>(r);
		return r;
	};
	tref out;
	if constexpr (is_wff) out = pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::to_cnf_m>(
					pn, visit_wff<node>, layer_to_cnf);
	else out = pre_order<node>(fm)
		.template apply_unique<MemorySlotPre::to_cnf_m>(
					pn, all, layer_to_cnf);
	LOG_TRACE << "to_cnf/out: " << LOG_FM(out);
	return r.with_value(out);
}

/**
 * @brief Deepen the lookback of the io variables of a formula.
 *
 * Every non-initial io variable `x[t-k]` of @p io_vars is replaced in @p fm
 * by `x[t-(k+shift)]`; initial conditions (`x[n]`) are kept.
 * @param fm Formula to rewrite.
 * @param io_vars The io variables of @p fm to shift.
 * @param shift How many steps to add; @p fm is returned unchanged when it
 *        is not positive.
 * @return The rewritten formula.
 */
template <NodeType node>
tref shift_io_vars_in_fm(tref fm, const auto& io_vars, const int_t shift) {
	using tau = tree<node>;
	if (shift <= 0) return fm;
	subtree_map<node, tref> changes;
	for (tref io_var : io_vars) {
		// Skip initial conditions
		if (is_io_initial<node>(io_var)) continue;
		// shift is positive here and get_io_var_shift is a lookback
		// magnitude, so their sum is a valid size_t shift.
		const size_t new_shift = static_cast<size_t>(
			get_io_var_shift<node>(io_var) + shift);
		size_t type = tau::get(io_var).get_ba_type();
		changes[io_var] = tau::get(io_var).is_input_variable()
			? tau::op(build_in_var_at_t_minus<node>(get_var_name_node<node>(
				io_var), new_shift, type))
			: tau::op(build_out_var_at_t_minus<node>(get_var_name_node<node>(
				io_var), new_shift, type));
	}
	return rewriter::replace<node>(fm, changes);
}

/**
 * @brief Move the initial conditions of a formula later in time.
 *
 * Every initial io variable `x[n]` of @p io_vars is replaced in @p fm by
 * `x[n+shift]`; other io variables are kept.
 * @param fm Formula to rewrite.
 * @param io_vars The io variables of @p fm to shift.
 * @param shift How many steps to add; @p fm is returned unchanged when it
 *        is not positive.
 * @return The rewritten formula, or `F` when a time point would become
 *         negative.
 */
template <NodeType node>
tref shift_const_io_vars_in_fm(tref fm, const auto& io_vars, const int_t shift){
	using tau = tree<node>;
	if (shift <= 0) return fm;
	subtree_map<node, tref> changes;
	for (tref io_var : io_vars) {
		if (!is_io_initial<node>(io_var)) continue;
		int_t tp = get_io_time_point<node>(io_var);
		// Make sure that the resulting time point is positive
		if (tp + shift < 0) return tau::_F();
		size_t type = tau::get(io_var).get_ba_type();
		changes.emplace(io_var, tau::get(io_var).is_input_variable()
			? tau::op(build_in_var_at_n<node>(
				get_var_name_node<node>(io_var), tp + shift, type))
			: tau::op(build_out_var_at_n<node>(
				get_var_name_node<node>(io_var), tp + shift, type)));
	}
	return rewriter::replace<node>(fm, changes);
}

/**
 * @brief Conjunction of the bodies of two always statements.
 *
 * They form one always part, enforced from its deepest lookback (README
 * "Lookback initialization"), so the bodies are conjoined as they stand.
 * @param fm1_aw An always statement or its body.
 * @param fm2_aw An always statement or its body.
 * @return The conjunction of the two bodies, without the `always` wrapper;
 *         `T` and `F` operands are folded.
 */
template <NodeType node>
tref always_conjunction(tref fm1_aw, tref fm2_aw) {
	using tau = tree<node>;
	// Trim the always node if present
	auto fm1 = op_is<node>(fm1_aw, tau::wff_always)
				? tau::trim(tau::op(fm1_aw)) : fm1_aw;
	auto fm2 = op_is<node>(fm2_aw, tau::wff_always)
				? tau::trim(tau::op(fm2_aw)) : fm2_aw;
	// Short-circuit identity: T ∧ x = x
	// _T() returns a hash-wrapped node, so use address comparison.
	if (fm1 == tau::_T()) return fm2;
	if (fm2 == tau::_T()) return fm1;
	if (fm1 == tau::_F()) return fm1;
	if (fm2 == tau::_F()) return fm2;
	return tau::build_wff_and(fm1, fm2);
}

/**
 * @brief Merge the always statements of each clause of a temporal DNF.
 *
 * A clause keeps its other conjuncts; every conjunct with a temporal
 * variable that is not a `sometimes` statement joins one always statement,
 * as normalize_temporal_quantifiers merges them after reduce.
 * @param fm A formula whose temporal layer is in DNF.
 * @return @p fm with at most one such always statement per clause.
 */
template <NodeType node>
tref merge_clause_always_statements(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "merge_clause_always_statements/fm: " << LOG_FM(fm);
	tref res = tau::_F();
	bool changed = false;
	for (tref clause : get_dnf_wff_clauses<node>(fm)) {
		tref always_part = tau::_T();
		tref rest = tau::_T();
		size_t merged = 0;
		for (tref conj : get_cnf_wff_clauses<node>(clause)) {
			if (has_temp_var<node>(conj)
				&& !op_is<node>(conj, tau::wff_sometimes))
			{
				always_part = always_conjunction<node>(
					always_part, conj);
				++merged;
			} else rest = tau::build_wff_and(rest, conj);
		}
		if (merged > 1) {
			clause = tau::build_wff_and(
				tau::build_wff_always(always_part), rest);
			changed = true;
		}
		res = tau::build_wff_or(res, clause);
	}
	if (!changed) res = fm;
	else LOG_DEBUG << "Always statements of each clause merged before"
		" reduce: " << LOG_FM(res);
	LOG_TRACE << "merge_clause_always_statements/res: " << LOG_FM(res);
	return res;
}

/**
 * @brief Squeeze the topmost equations of type @p type_id in @p n into one
 * term.
 *
 * Each `f = g` becomes `f + g = 0` and the term is the disjunction of the
 * sides, so it is 0 exactly when all those equations hold.
 * @pre @p n is in NNF: an equation under a `!` would be read as positive
 *      (asserted in DEBUG).
 * @param n Formula to search.
 * @param type_id Type id of the equations to collect.
 * @return The squeezed `bf` term, or nullptr when @p n has no such equation.
 */
template <NodeType node>
tref squeeze_positives(tref n, size_t type_id) {
	using tau = tree<node>;
	using tt = tau::traverser;
	LOG_TRACE << "squeeze_positives/n: " << LOG_FM(n);
	auto match = [&type_id](tref n) {
		return is<node, tau::bf_eq>(n) &&
			find_ba_type<node>(n) == type_id;
	};
	// select_top descends through wff_neg, so a bf_eq inside a `!(f = 0)`
	// would be collected here as if it were positive and its negation
	// dropped. Callers must therefore hand this an NNF formula, in which a
	// negated equation is a bf_neq; the assert makes that precondition loud
	// rather than leaving it to the to_nnf ordering around the call site.
	// With the wrappers the child of a `wff_neg` is a `wff` node, so the
	// test never holds; it is not run without them either.
	DBG(assert(!tree_wrappers() || !tau::get(n).find_top([](tref m) {
		return is<node, tau::wff_neg>(m)
			&& tree<node>::get(m).child_is(tau::bf_eq);
	}));)
	if (trefs eqs = tau::get(n).select_top(match);
		eqs.size() > 0)
	{
		for (tref& eq : eqs) {
			eq = norm_trimmed_equation<node>(eq);
		}
		eqs = tt(eqs) | tt::children | tt::refs;
		// The reshape above can in principle change the vector's size, so
		// re-check before indexing it.
		if (eqs.empty()) {
			LOG_DEBUG << "No equation left to squeeze after normalizing them";
			return nullptr;
		}
		tref res = tau::build_bf_or(eqs, find_ba_type<node>(eqs[0]));
		LOG_TRACE << "squeeze_positives/res: " << LOG_FM(res);
		return res;
	}
	LOG_DEBUG << "No positive equation of type " << LOG_BA_TYPE(type_id)
		<< " to squeeze";
	return nullptr;
}

/**
 * @brief Replace every free variable of @p fm by @p val.
 * @param fm Formula to rewrite.
 * @param val Replacement; must not be a `bf` wrapper node (asserted in
 *        DEBUG).
 * @return The rewritten formula, or @p fm when it has no free variable.
 */
template <NodeType node>
tref replace_free_vars_by(tref fm, tref val) {
	DBG(assert(!is<node>(val, tree<node>::bf));)
	const trefs& free_vars = get_free_vars<node>(fm);
	if (free_vars.size()) {
		subtree_map<node, tref> free_var_assgm;
		for (tref free_var : free_vars)
			free_var_assgm.emplace(free_var, val);
		return rewriter::replace<node>(fm, free_var_assgm);
	} else return fm;
}


} // namespace idni::tau_lang
