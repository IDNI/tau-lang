// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_nnf.tmpl.h - Negation normal form, push_negation, to_dnf/to_cnf
// Split from normal_forms.tmpl.h for readability.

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
 * @tparam fuse_atoms `true` (default) fuses a negated atom into its negated
 * operator; `false` returns such a node unchanged, so the `!` stays at
 * formula level.
 * @param fm A `wff` or `bf` node.
 * @return The rewritten node, or @p fm when no rule applies.
 */
template <NodeType node, bool is_wff, bool fuse_atoms>
tref push_negation_one_in(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	// Tau formula rules
	if constexpr (is_wff) if (t.child_is(tau::wff_neg)) {
		const tau& ct = t[0][0];
		if (!ct.has_child()) return fm;
		// Without atom fusion the ten atom cases below -- `bf_eq`,
		// `bf_neq` and the eight order operators, which are what
		// `is_atomic_fm` lists -- are skipped in one test and the
		// negation stays where it is.
		if constexpr (!fuse_atoms)
			if (is_atomic_fm<node>(ct.get())) return fm;
		switch (ct[0].value.nt) {
			// !!A ::= A. Without this case to_nnf cannot remove a
			// double negation and depends on the construction hooks
			// doing it -- which squeeze_absorb switches off.
			case tau::wff_neg: return ct[0].first();
			case tau::wff_and: return tau::build_wff_or(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			case tau::wff_or: return tau::build_wff_and(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			case tau::bf_eq: return tau::build_bf_neq(ct[0].first(), ct[0].second());
			case tau::bf_neq: return tau::build_bf_eq(ct[0].first(), ct[0].second());
			case tau::wff_ex: return tau::build_wff_all(ct[0].first(),
						tau::build_wff_neg(ct[0].second()), false);
			case tau::wff_all: return tau::build_wff_ex(ct[0].first(),
						tau::build_wff_neg(ct[0].second()), false);
			case tau::wff_always: return tau::build_wff_sometimes(
						tau::build_wff_neg(ct[0].first()));
			case tau::wff_sometimes: return tau::build_wff_always(
						tau::build_wff_neg(ct[0].first()));
			// LTL(ABA) NNF duals:
			//   ¬(φ U ψ) = (¬φ) R (¬ψ)
			//   ¬(φ R ψ) = (¬φ) U (¬ψ)
			//   ¬(φ W ψ) = (¬φ R ¬ψ) ∧ F(¬φ)  [dual is strong-release M]
			case tau::wff_until: return tau::build_wff_release(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			case tau::wff_release: return tau::build_wff_until(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			case tau::wff_weak_until: {
				tref neg_l = tau::build_wff_neg(ct[0].first());
				tref neg_r = tau::build_wff_neg(ct[0].second());
				// ¬(φ W ψ) = (¬φ R ¬ψ) ∧ F(¬φ)
				return tau::build_wff_and(
					tau::build_wff_release(neg_l, neg_r),
					tau::build_wff_sometimes(neg_l));
			}
			// ¬(φ S ψ) = ¬φ T ¬ψ  (past duals)
			case tau::wff_since: return tau::build_wff_trigger(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			case tau::wff_trigger: return tau::build_wff_since(
						tau::build_wff_neg(ct[0].first()),
						tau::build_wff_neg(ct[0].second()));
			// CTL* NNF duals: ¬A χ = E ¬χ,  ¬E χ = A ¬χ
			case tau::wff_A: return tau::build_wff_E(
						tau::build_wff_neg(ct[0].first()));
			case tau::wff_E: return tau::build_wff_A(
						tau::build_wff_neg(ct[0].first()));
			case tau::bf_lt: return tau::build_bf_nlt(ct[0].first(), ct[0].second());
			case tau::bf_nlt: return tau::build_bf_lt(ct[0].first(), ct[0].second());
			case tau::bf_lteq: return tau::build_bf_nlteq(ct[0].first(), ct[0].second());
			case tau::bf_nlteq: return tau::build_bf_lteq(ct[0].first(), ct[0].second());
			case tau::bf_gt: return tau::build_bf_ngt(ct[0].first(), ct[0].second());
			case tau::bf_ngt: return tau::build_bf_gt(ct[0].first(), ct[0].second());
			case tau::bf_gteq: return tau::build_bf_ngteq(ct[0].first(), ct[0].second());
			case tau::bf_ngteq: return tau::build_bf_gteq(ct[0].first(), ct[0].second());
			// Negated sugar connectives, dualised with the same builders
			// the construction hooks use. See the bare-sugar block below
			// for why these can reach to_nnf at all.
			case tau::wff_imply: return tau::build_wff_and(
						ct[0].first(),
						tau::build_wff_neg(ct[0].second()));
			case tau::wff_rimply: return tau::build_wff_and(
						ct[0].second(),
						tau::build_wff_neg(ct[0].first()));
			case tau::wff_equiv: return tau::build_wff_xor(
						ct[0].first(), ct[0].second());
			case tau::wff_xor: return tau::build_wff_equiv(
						ct[0].first(), ct[0].second());
			case tau::wff_conditional: return tau::build_wff_conditional(
						ct[0].first(),
						tau::build_wff_neg(ct[0].child(1)),
						tau::build_wff_neg(ct[0].child(2)));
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
	if constexpr (is_wff) if (t.has_child()) switch (t[0].value.nt) {
		case tau::wff_imply: return tau::build_wff_imply(
					t[0].first(), t[0].second());
		case tau::wff_rimply: return tau::build_wff_rimply(
					t[0].first(), t[0].second());
		case tau::wff_equiv: return tau::build_wff_equiv(
					t[0].first(), t[0].second());
		case tau::wff_xor: return tau::build_wff_xor(
					t[0].first(), t[0].second());
		case tau::wff_conditional: return tau::build_wff_conditional(
					t[0].first(), t[0].child(1), t[0].child(2));
		default: break;
	}
	// Boolean function rules
	if constexpr (!is_wff) if (t.child_is(tau::bf_neg)) {
		const tau& ct = t[0][0];
		if (!ct.has_child()) return fm;
		switch (ct[0].value.nt) {
			// A'' ::= A, the bf dual of the wff_neg case above.
			case tau::bf_neg: return ct[0].first();
			case tau::bf_and: return tau::build_bf_or(
				tau::build_bf_neg(ct[0].first()),
				tau::build_bf_neg(ct[0].second()));
			case tau::bf_or: return tau::build_bf_and(
				tau::build_bf_neg(ct[0].first()),
				tau::build_bf_neg(ct[0].second()));
			case tau::bf_xor: {
				// TODO: strategy for negating first or second argument
				return tau::build_bf_xor(tau::build_bf_neg(ct[0].first()), ct[0].second());
			}
			default: return fm;
		}
	}
	return fm;
}

/** @internal @copydoc push_negation_in @endinternal */
template <NodeType node, bool is_wff, bool fuse_atoms>
tref push_negation_in(tref fm) {
	auto pn = [](tref n) {
		return push_negation_one_in<node, is_wff, fuse_atoms>(n);
	};
	// The two `fuse_atoms` instantiations produce different trees for the
	// same input, so each needs its own memo slot.
	constexpr size_t slot = fuse_atoms
		? MemorySlotPre::push_negation_in_m
		: MemorySlotPre::push_negation_in_nofuse_m;
	if constexpr (is_wff) return pre_order<node>(fm)
		.template apply_unique<slot>(pn, visit_wff<node>);
	else return pre_order<node>(fm).template apply_unique<slot>(pn);
}

/** @internal @copydoc to_dnf @endinternal */
template <NodeType node, bool is_wff>
result<tref> to_dnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "to_dnf: " << LOG_FM(fm);
	auto layer_to_dnf = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if constexpr (is_wff) if (t.is(tau::wff)) {
			if (t.child_is(tau::wff_and)) {
				auto conj = conjunct_dnfs_to_dnf<node>(
					t[0].first(), t[0].second());
				// Perform simplification
				if (tau::get(conj) != tau::get(n)) {
					auto red = reduce<node>(conj);
					if (!red.has_value()) {
						r.merge(std::move(red));
						return nullptr;
					}
					return red.value();
				}
				else return n;
			}
		}
		if constexpr (!is_wff) if (t.is(tau::bf)) {
			if (t.child_is(tau::bf_and)) {
				auto conj = conjunct_dnfs_to_dnf<node>(
					t[0].first(), t[0].second());
				// Perform simplification. Structural comparison, as in the
				// wff branch above (see to_cnf for the rationale).
				if (tau::get(conj) != tau::get(n)) {
					auto red = reduce<node>(conj);
					if (!red.has_value()) {
						r.merge(std::move(red));
						return nullptr;
					}
					return red.value();
				}
				else return n;
			}
		}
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
		.template apply_unique_pure<MemorySlotPre::to_dnf_m>(
					pn, visit_wff<node>, layer_to_dnf);
	else out = pre_order<node>(fm)
		.template apply_unique_pure<MemorySlotPre::to_dnf_m>(
					pn, all, layer_to_dnf);
	LOG_TRACE << "to_dnf result: " << LOG_FM(out);
	return r.with_value(out);
}

// The temporal layer of fm in DNF: like to_dnf, but the descent stops at
// every temporal quantifier, whose body is left as it is. A failed reduce
// travels in the returned result.
template <NodeType node>
result<tref> temporal_layer_to_dnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	auto layer_to_dnf = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_and)) {
			auto conj = conjunct_dnfs_to_dnf<node>(
				t[0].first(), t[0].second());
			// Perform simplification
			if (tau::get(conj) != tau::get(n)) {
				auto red = reduce<node>(conj);
				if (!red.has_value()) {
					r.merge(std::move(red));
					return nullptr;
				}
				return red.value();
			}
			else return n;
		}
		return n;
	};
	auto pn = [](tref n) {
		return push_negation_one_in<node>(n);
	};
	auto visit = [](tref n){
		if (is_temporal_quantifier<node>(n)) return false;
		return true;
	};
	tref out = pre_order<node>(fm).apply_unique_pure(pn, visit, layer_to_dnf);
	return r.with_value(out);
}

/** @internal @copydoc to_cnf @endinternal */
template <NodeType node, bool is_wff>
result<tref> to_cnf(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	auto layer_to_cnf = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if constexpr (is_wff) if (t.is(tau::wff)) {
			if (t.child_is(tau::wff_or)) {
				auto dis = disjunct_cnfs_to_cnf<node>(
					t[0].first(), t[0].second());
				// Perform simplification
				if (tau::get(dis) != tau::get(n)) {
					auto red = reduce<node, true>(dis);
					if (!red.has_value()) {
						r.merge(std::move(red));
						return nullptr;
					}
					return red.value();
				}
				else return n;
			}
		}
		if constexpr (!is_wff) if (t.is(tau::bf) && t.child_is(tau::bf_or)) {
				auto dis = disjunct_cnfs_to_cnf<node>(
						t[0].first(), t[0].second());
				// Perform simplification. Compare structurally, as the wff
				// branch above does: `dis` is a freshly built root with no
				// right sibling while `n` generally has one, so a raw tref
				// comparison reports "changed" even for a no-op
				// distribution and pays a full reduce for nothing.
				if (tau::get(dis) != tau::get(n)) {
					auto red = reduce<node, true>(dis);
					if (!red.has_value()) {
						r.merge(std::move(red));
						return nullptr;
					}
					return red.value();
				}
				else return n;
			}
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
		.template apply_unique_pure<MemorySlotPre::to_cnf_m>(
					pn, visit_wff<node>, layer_to_cnf);
	else out = pre_order<node>(fm)
		.template apply_unique_pure<MemorySlotPre::to_cnf_m>(
					pn, all, layer_to_cnf);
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
			? tau::trim(build_in_var_at_t_minus<node>(get_var_name_node<node>(
				io_var), new_shift, type))
			: tau::trim(build_out_var_at_t_minus<node>(get_var_name_node<node>(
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
			? tau::trim(build_in_var_at_n<node>(
				get_var_name_node<node>(io_var), tp + shift, type))
			: tau::trim(build_out_var_at_n<node>(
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
	auto fm1 = is_child<node>(fm1_aw, tau::wff_always)
				? tau::trim2(fm1_aw) : fm1_aw;
	auto fm2 = is_child<node>(fm2_aw, tau::wff_always)
				? tau::trim2(fm2_aw) : fm2_aw;
	// Short-circuit identity: T ∧ x = x
	// _T() returns a hash-wrapped node, so use address comparison.
	if (fm1 == tau::_T()) return fm2;
	if (fm2 == tau::_T()) return fm1;
	if (fm1 == tau::_F()) return fm1;
	if (fm2 == tau::_F()) return fm2;
	return tau::build_wff_and(fm1, fm2);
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
	LOG_TRACE << "squeeze_positives: " << LOG_FM(n);
	auto match = [&type_id](tref n) {
		return is<node, tau::bf_eq>(n) &&
			find_ba_type<node>(n) == type_id;
	};
	// select_top descends through wff_neg, so a bf_eq inside a `!(f = 0)`
	// would be collected here as if it were positive and its negation
	// dropped. Callers must therefore hand this an NNF formula, in which a
	// negated equation is a bf_neq; the assert makes that precondition loud
	// rather than leaving it to the to_nnf ordering around the call site.
	DBG(assert(!tau::get(n).find_top([](tref m) {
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
			LOG_TRACE << "(I) squeeze_positives result: none (reshaped away)";
			return nullptr;
		}
		tref res = tau::build_bf_or(eqs, find_ba_type<node>(eqs[0]));
		LOG_TRACE << "squeeze_positives result: " << LOG_FM(res);
		return res;
	}
	LOG_TRACE << "(I) squeeze_positives result: none";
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
