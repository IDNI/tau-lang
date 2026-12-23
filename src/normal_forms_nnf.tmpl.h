// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// normal_forms_nnf.tmpl.h - Negation normal form, push_negation, to_dnf/to_cnf
// Split from normal_forms.tmpl.h for readability.

#ifndef __IDNI__TAU__NORMAL_FORMS_NNF_TMPL_H__
#define __IDNI__TAU__NORMAL_FORMS_NNF_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

namespace idni::tau_lang {


/**
 * @brief Push one negation one level down, or desugar one connective.
 *
 * For a negated wff (`is_wff`) or bf (`!is_wff`) node, returns the dual of
 * the negated connective with the negation moved onto its operands
 * (De Morgan, quantifier, temporal, LTL and comparison duals, and the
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
			// doing it -- which squeeze_absorb switches off. The
			// pre_order callers never revisit the returned node, so
			// A is rewritten here too: `!!!B` must become the dual
			// of `!B`, not stay `!B`.
			case tau::wff_neg: return push_negation_one_in<node, true>(
						ct[0].first());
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
			// The returned node is not revisited by the traversal,
			// so it is rewritten here (`!!!B` -> dual of `!B`).
			case tau::bf_neg: return push_negation_one_in<node, false>(
						ct[0].first());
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

// The distribution step of to_dnf (an `&` of two DNFs at n) or to_cnf (cnf:
// an `|` of two CNFs), followed by a reduce: n when distributing changes
// nothing, nullptr with the reduce error merged into r. merge_always merges
// the always statements of each clause before the reduce.
template <NodeType node, bool cnf, bool merge_always = false>
tref distribute_normal_form_layer(tref n, result<tref>& r) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref d = distribute_normal_forms<node, cnf>(t[0].first(), t[0].second());
	// Compare structurally: `d` is a freshly built root with no right
	// sibling while `n` generally has one, so a raw tref comparison reports
	// "changed" even for a no-op distribution and pays a full reduce for
	// nothing.
	if (tau::get(d) == tau::get(n)) return n;
	if constexpr (merge_always) d = merge_clause_always_statements<node>(d);
	// With merge_always, n is a conjunction inside the temporal layer and
	// not its root, so the clauses of d are not complete: an always
	// statement conjoined above n still joins their always parts and
	// delays their start. The reduce leaves those parts out, and with them
	// every temporal dual, `always x && sometimes !x`: the caller of
	// temporal_layer_to_dnf reduces it on the merged clauses of the result.
	auto reduce_layer = [](tref f) {
		if constexpr (merge_always)
			return reduce_beside_always_parts<node>(f);
		else return reduce<node, cnf>(f);
	};
	auto red = reduce_layer(d);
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
		if (is_wff ? t.is(tau::wff) && t.child_is(tau::wff_and)
			: t.is(tau::bf) && t.child_is(tau::bf_and))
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
		.template apply_unique_pure<MemorySlotPre::to_dnf_m>(
					pn, visit_wff<node>, layer_to_dnf);
	else out = pre_order<node>(fm)
		.template apply_unique_pure<MemorySlotPre::to_dnf_m>(
					pn, all, layer_to_dnf);
	LOG_TRACE << "to_dnf/out: " << LOG_FM(out);
	return r.with_value(out);
}

// The always and sometimes statements of the temporal layer of fm, once per
// occurrence (select_top would give equal statements once). regular is
// false when a statement or a stream sits under anything but `&&`, `||`
// and `!`, where this walk does not look.
template <NodeType node>
struct temporal_statements {
	trefs occurrences;
	bool regular = true;
};

template <NodeType node>
temporal_statements<node> collect_temporal_statements(tref fm) {
	using tau = tree<node>;
	temporal_statements<node> out;
	auto statement = [](tref n) {
		return is_child<node>(n, tau::wff_always)
			|| is_child<node>(n, tau::wff_sometimes);
	};
	trefs todo{ fm };
	while (!todo.empty()) {
		tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (statement(n)) out.occurrences.push_back(n);
		else if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else if (t.child_is(tau::wff_neg)) todo.push_back(t[0].first());
		else if (t.find_top(statement)
			|| t.find_top(is_child<node, tau::io_var>))
				out.regular = false;
	}
	return out;
}

// True when every always and sometimes statement of fm starts at the same
// step: fm has no constraint and no stream at a fixed step, and either no
// stream is shifted, so every statement starts at step 0, or every
// statement has the same lookback k, so every one starts at step k. In the
// second case the statements must be all there is to see: a forward
// reference, or a statement or stream under anything but `&&`, `||` and
// `!`, answers false.
template <NodeType node>
bool always_statements_start_together(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.find_top(is<node, tau::constraint>)) return false;
	bool shifted = false;
	for (tref v : t.select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) return false;
		if (get_io_var_shift<node>(v) != 0) shifted = true;
	}
	if (!shifted) return true;
	if (t.find_top(is<node, tau::fwd_shift>)) return false;
	const auto statements = collect_temporal_statements<node>(fm);
	if (!statements.regular) return false;
	std::optional<int_t> start;
	for (tref s : statements.occurrences) {
		const int_t lookback = get_max_shift<node>(
			tau::get(s).select_top(is_child<node, tau::io_var>));
		if (start && *start != lookback) return false;
		start = lookback;
	}
	return true;
}

// True when the always statements @p group, the conjuncts of a negated
// conjunction of the formula with the statements @p all, share nothing
// with the rest of it: each occurs once, and no other statement reads a
// stream that one of them reads. reduce then has nothing to cancel them
// against, one by one.
template <NodeType node>
bool always_statements_stand_alone(const trefs& group,
	const temporal_statements<node>& all)
{
	using tau = tree<node>;
	if (!all.regular) return false;
	auto streams = [](tref s) {
		std::set<size_t> names;
		for (tref v : tau::get(s).select_top(is_child<node, tau::io_var>))
			names.insert(get_var_name_sid<node>(v));
		return names;
	};
	std::set<size_t> read;
	for (tref g : group) read.merge(streams(g));
	std::vector<size_t> seen(group.size(), 0);
	for (tref s : all.occurrences) {
		bool member = false;
		for (size_t i = 0; i < group.size(); ++i)
			if (tau::get(group[i]) == tau::get(s))
				member = true, ++seen[i];
		if (member) continue;
		for (size_t name : streams(s))
			if (read.contains(name)) return false;
	}
	return std::all_of(seen.begin(), seen.end(),
		[](size_t n) { return n == 1; });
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
		if (tau::get(n).child_is(tau::wff_and)) return merge
			? distribute_normal_form_layer<node, false, true>(n, r)
			: distribute_normal_form_layer<node, false, false>(n, r);
		return n;
	};
	// Pushing `!` over `&&` splits a conjunction of always statements, so
	// its operand is first put in DNF with each clause merged: the negation
	// then reads the clause's always part as a whole.
	//
	// Without merge the negation is pushed over the conjunction as it
	// stands, with one exception. `!(G a && G b)` would become
	// `F !a || F !b`, two clauses where the merged `F !(a && b)` is one
	// goal, and a conjunction of n such negations 2^n clauses that no
	// reduce folds: ten of them over twenty streams gave 1024 clauses.
	// Keeping the statements apart only pays when reduce can cancel one of
	// them against the rest of the formula, as in a chain of `<->`, where
	// every statement occurs on both sides. So the always statements under
	// a negated conjunction are still merged when they stand alone in the
	// formula (always_statements_stand_alone): the statements start
	// together here, so `G a && G b` is `G (a && b)`.
	std::optional<temporal_statements<node>> statements;
	auto merge_alone = [&](tref n) {
		tref c = tau::get(n)[0].first();
		trefs always;
		tref rest = tau::_T();
		for (tref conj : get_cnf_wff_clauses<node>(c)) {
			if (is_child<node>(conj, tau::wff_always))
				always.push_back(conj);
			else rest = tau::build_wff_and(rest, conj);
		}
		if (always.size() < 2) return n;
		if (!statements)
			statements = collect_temporal_statements<node>(fm);
		if (!always_statements_stand_alone<node>(always, *statements))
			return n;
		tref always_part = tau::_T();
		for (tref a : always)
			always_part = always_conjunction<node>(always_part, a);
		tref merged = tau::build_wff_always(always_part);
		return tau::build_wff_neg(tau::get(rest).equals_T() ? merged
			: tau::build_wff_and(merged, rest));
	};
	auto pn = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_neg) && tau::get(t[0].first())
				.child_is(tau::wff_and))
		{
			if (!merge) return push_negation_one_in<node>(
				merge_alone(n));
			tref c = t[0].first();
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
// statement as a variable of its own. When every statement of the formula
// starts at the same step, 0 or a common lookback k, a statement means the
// same alone as in any always part: the part starts at k whichever of them
// it holds, and so does each sometimes statement, a clause of its own. They
// are one always part already (`G a && G b` is `G (a && b)`), and merging
// only renames them: `!(G a && G b)` becomes `F !(a && b)`, an atom beside
// `F !a` and `F !b`, which reduce cannot cancel against `G a`. Each `<->`
// negates a conjunction, so a chain of them over always statements grew
// clauses reduce could not fold: four statements took minutes. Such a
// formula is put in DNF without the merges, but for the always statements
// under a negated conjunction that stand alone in it (see pn above);
// normalize_with_temp_simp still merges the clauses of the result.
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
		if (is_wff ? t.is(tau::wff) && t.child_is(tau::wff_or)
			: t.is(tau::bf) && t.child_is(tau::bf_or))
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
		.template apply_unique_pure<MemorySlotPre::to_cnf_m>(
					pn, visit_wff<node>, layer_to_cnf);
	else out = pre_order<node>(fm)
		.template apply_unique_pure<MemorySlotPre::to_cnf_m>(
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
		// magnitude, so their sum, made in 64 bits so that it cannot
		// wrap around, is a valid size_t shift.
		const size_t new_shift = static_cast<size_t>(
			int64_t{ get_io_var_shift<node>(io_var) } + shift);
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
 * @brief Merge the always statements of each clause of a temporal DNF.
 *
 * The always statements of a clause, and its conjuncts over streams without a
 * temporal operator, join one always statement, as normalize_with_temp_simp
 * merges them after reduce. A clause keeps its other conjuncts: a `sometimes`,
 * and an until, release, weak until, since or trigger, which are asked at one
 * step only.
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
				&& (is_child<node>(conj, tau::wff_always)
					|| !tau::get(conj).find_top(
						is_temporal_quantifier<node>)))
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
 * @brief Squeeze the equations of type @p type_id that are conjuncts of the
 * clause @p n into one term.
 *
 * Each `f = g` becomes `f + g = 0` and the term is the disjunction of the
 * sides, so it is 0 exactly when all those equations hold.
 * @pre @p n is a clause in NNF (both asserted in DEBUG): every equation of
 *      the type is a conjunct of @p n, none below a `||`, a quantifier or a
 *      temporal operator, where it need not hold whenever @p n does; and an
 *      equation under a `!` would be read as positive.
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
	// The operand of a wff_neg is a wff, whose child is the equation.
	DBG(assert(!tau::get(n).find_top([](tref m) {
		return is<node, tau::wff_neg>(m)
			&& tree<node>::get(m)[0].child_is(tau::bf_eq);
	}));)
	if (trefs eqs = tau::get(n).select_top(match);
		eqs.size() > 0)
	{
		// select_top also finds an equation below a `||`, a quantifier or
		// a temporal operator: every distinct one it finds must be a
		// conjunct.
		DBG(subtree_set<node> conjuncts;
		for (tref c : get_cnf_wff_clauses<node>(n))
			if (tau::get(c).child_is(tau::bf_eq)
				&& match(tau::trim(c))) conjuncts.insert(tau::trim(c));
		assert(conjuncts.size() == eqs.size());)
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

#endif // __IDNI__TAU__NORMAL_FORMS_NNF_TMPL_H__
