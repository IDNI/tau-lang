// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file junctions.tmpl.h
 * @brief Template implementations for junctions.h. junctions.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members`, `formula_size`,
 * `fv_meets` and `without` (foundations/dag.h) for the member lists, the
 * orders and the smaller blocks, `incidence` (shared/parts.h) for the
 * narrowing, the result joins (normalisers/joins.h) for every assembly,
 * `eliminate_block` (eliminate/eliminate_block.h) for the sub-block and the
 * consistency question, `try_fast_paths` (push/fast_paths.h) for 2a and 2b,
 * `try_witness` and `try_case_witness` (witness/witness.h) for the two pin
 * matches, `try_common_choice` (witness/common_choice.h) for the variable no
 * two literals compete for, `subst_var` (foundations/subst.h) with `simplify`
 * (normalisers/simplify.h) for a branch's copy, `call_should_stop`
 * (foundations/ctx.h) per branch with `rewrap` (foundations/prims.h) for its
 * exit, `try_decompose` (push/decompose.h) for the licensed decomposition,
 * and `expand` (push/expand.h) for the floor.
 *
 * `push_block` — the hub, `push/push_block.h` — is what every re-entry goes
 * through, so each of them narrows `X` and strips the conjuncts the narrowed
 * block no longer touches on its own.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__JUNCTIONS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__JUNCTIONS_TMPL_H__
#include "junctions.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace junctions_detail {

/**
 * @brief The conjunction of @p cs with the disjunct `d` shared by the most
 * ∨-conjuncts, two at least, factored out:
 * `(d ∨ r₁) ∧ … ∧ (d ∨ rₖ) = d ∨ (r₁ ∧ … ∧ rₖ)`. `d` must meet @p X; a tie
 * goes to the larger disjunct, then to content order. `nullopt` when no such
 * disjunct is shared.
 */
template <NodeType node>
std::optional<tref> factor_shared_disjunct(const trefs& cs, const block& X) {
	using tau = tree<node>;
	// Per disjunct, by content: the ∨-conjuncts holding it and the last one
	// counted, so that a duplicate member counts once.
	subtree_unordered_map<node, std::pair<size_t, size_t>> shared;
	std::vector<trefs> ds(cs.size());
	tref best = nullptr;
	size_t best_n = 1;
	// Size, then content order: the conjunction's member order decides nothing.
	auto wins_tie = [&best](tref d) {
		const size_t s = formula_size<node>(d), b = formula_size<node>(best);
		return s != b ? s > b : tau::subtree_less(d, best);
	};
	for (size_t i = 0; i < cs.size(); ++i) {
		if (!is_child<node>(cs[i], tau::wff_or)) continue;
		ds[i] = members<node>(cs[i]);
		for (tref d : ds[i]) {
			if (!fv_meets<node>(d, X)) continue;
			auto [it, fresh] = shared.try_emplace(d, 0, i);
			auto& [n, last] = it->second;
			if (!fresh && last == i) continue;
			++n, last = i;
			if (n > best_n || (best != nullptr && n == best_n
				&& wins_tie(d)))
				best = d, best_n = n;
		}
	}
	if (best == nullptr) return std::nullopt;
	trefs kept, rs;
	for (size_t i = 0; i < cs.size(); ++i) {
		trefs others;
		for (tref d : ds[i])
			if (!tau::subtree_equals(d, best)) others.push_back(d);
		if (others.size() == ds[i].size()) kept.push_back(cs[i]);
		else rs.push_back(simplified_or_join<node>(others));
	}
	kept.push_back(simplified_or_join<node>(
		{ best, simplified_and_join<node>(rs) }));
	return simplified_and_join<node>(kept);
}

/// Whether the cases of @p ms written out are more than the copies a point type makes
/// when it eliminates @p x from all of them at once: its theory reads ∧ and ∨ around
/// the atoms, and takes at most two copies for each atom of `x` and one more.
template <NodeType node>
bool cases_outnumber_points(const trefs& ms, const block& x) {
	if (method<node>(types_of<node>(x)) != method_kind::omcat) return false;
	// Not an integer: n conjuncts of two members have 2^n cases.
	double cases = 1;
	subtree_unordered_set<node> points;
	for (tref m : ms) {
		if (is_child<node>(m, tree<node>::wff_or))
			cases *= static_cast<double>(members<node>(m).size());
		for (tref a : atoms<node>(m))
			if (fv_meets<node>(a, x)) points.insert(a);
	}
	return cases > 2 * static_cast<double>(points.size()) + 1;
}

/// The inward move (junctions.h, step 4″): the block with one variable
/// eliminated inside the only ∨-conjunct that holds it, or from all that hold it
/// where a point type does that with fewer copies; `nullopt` for neither.
template <NodeType node>
std::optional<tref> narrow_to_one_disjunction(const trefs& cs, const block& X,
	ctx<node>& c)
{
	const auto disjunctions = static_cast<size_t>(
		std::ranges::count_if(cs, [](tref m) {
			return is_child<node>(m, tree<node>::wff_or); }));
	// A lone ∨-conjunct has no other to be multiplied with.
	if (disjunctions < 2) return std::nullopt;
	// Innermost first, the order the leaves retire variables in.
	for (size_t i = X.size(); i-- > 0; ) {
		const block x{ X[i] };
		trefs in, out;
		size_t holding = 0;
		for (tref m : cs) {
			if (!fv_meets<node>(m, x)) { out.push_back(m); continue; }
			in.push_back(m);
			if (is_child<node>(m, tree<node>::wff_or)) ++holding;
		}
		// None holding it, the settle move had it.
		if (holding != 1 && !cases_outnumber_points<node>(in, x)) continue;
		const tref held = simplified_and_join<node>(in);
		const tref r = holding == 1 ? push_block<node>(held, x, c)
			: eliminate_block<node>(held, x, c);
		// A binder that comes back resolves nothing, and its body would
		// be opaque to the steps below.
		if (holds_surviving_binder<node>(r, x)) continue;
		if (tree<node>::get(r).equals_F()) return r;
		out.push_back(r);
		const tref rest = simplified_and_join<node>(out);
		const block left = without<node>(X, x);
		return left.empty() ? rest : push_block<node>(rest, left, c);
	}
	return std::nullopt;
}

} // namespace junctions_detail

// --- 2d ---------------------------------------------------------------------------

template <NodeType node>
tref push_over_disjunction(tref phi, const block& X, ctx<node>& c) {
	DBG(assert(phi != nullptr && !X.empty());)
	DBG(assert(is_child<node>(phi, tree<node>::wff_or));)
	trefs ds = members<node>(phi);
	// SMALLEST FIRST, stably: `|d|` is the cost prediction, and ties keep
	// the member view's order, which is content order.
	std::stable_sort(ds.begin(), ds.end(), [](tref a, tref b) {
		return formula_size<node>(a) < formula_size<node>(b); });
	join_builder<node, false> acc;
	for (tref d : ds)
		// The wrapper narrows `X` to the disjunct itself. A `T` decides
		// the join, and the disjuncts behind it are never pushed
		// (invariant 7).
		if (acc.insert(push_block<node>(d, X, c))) break;
	return acc.result();
}

// --- the conjunction's ladder -------------------------------------------------------

template <NodeType node>
tref push_over_conjunction(tref psi, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	DBG(assert(psi != nullptr && !X.empty());)
	DBG(assert(is_child<node>(psi, tau::wff_and));)
	// THE CONJUNCT LIST, taken once: every sub-formula below is a join of
	// members of it, and every re-entry is a `push_block`, which takes its
	// own view of what it is given.
	const trefs cs = members<node>(psi);

	// 1. SCOPE NARROWING, one incidence pass for both moves.
	const incidence_result<node> inc = incidence<node>(cs, X);
	if (inc.parts.size() > 1) {
		// THE SPLIT: no block variable holds two parts together, so
		// each part is pushed under its own variables and the results
		// are conjoined. `p.vars` is `X ∩ FV(⋀p)` in `X`'s order.
		join_builder<node, true> acc;
		for (const part<node>& p : inc.parts)
			if (acc.insert(push_block<node>(
				simplified_and_join<node>(p.conjuncts),
				p.vars, c))) break;   // eager F (invariant 7)
		return acc.result();
	}
	if (!inc.settled.empty()) {
		// THE SETTLE MOVE. `A` is the conjuncts the settled variables
		// touch — plain conjuncts and final negative trees, by the way
		// `settled` is read off — and `Xs ∩ FV(B) = ∅` for the rest,
		// so the sub-block `∃Xs.A` is an equivalence.
		trefs A, others;
		for (tref m : cs)
			(fv_meets<node>(m, inc.settled) ? A : others)
				.push_back(m);
		// A SUB-BLOCK of the component, eliminated like a block of
		// its own. Under `keep_functional` an emission over variables
		// of `X ∖ Xs` pending below its levels is quantified at once
		// (§7 `DISCHARGE`), so none hides in a leaf, and they ride on
		// as a dependent conjunct.
		const tref r = eliminate_block<node>(
			simplified_and_join<node>(A), inc.settled, c);
		// Eager F (invariant 7): no sibling can make an unsatisfiable
		// sub-block satisfiable.
		if (tau::get(r).equals_F()) return _F<node>();
		// Everything settled: the block is pushed home.
		if (inc.settled.size() == X.size()) return r;
		trefs rest{ r };
		rest.insert(rest.end(), others.begin(), others.end());
		return push_block<node>(simplified_and_join<node>(rest),
			without<node>(X, inc.settled), c);
	}

	// 2. THE FAST PATHS, on the narrowed `ψ`: the wrapper stripped the
	// X-free conjuncts, so 2b's cross product carries nothing it need not.
	if (const std::optional<tref> r = try_fast_paths<node>(psi, X, c))
		return *r;

	// 3. THE CONSISTENCY CHECK, before anything multiplies (invariant 8).
	// The squeeze of the positives, discharged per component, folds to `F`
	// exactly when some component's meet of them is a nonzero constant —
	// joint over every positive and every block variable of that
	// component. Otherwise such a body is multiplied into cases that each
	// die at their own leaf. PURE positives only: anything else would
	// freeze or reach the solver. The elimination narrows `X` to `⋀P`
	// itself, so 2a and this ask `elim_memo` the same question.
	trefs P;
	for (tref m : cs)
		if (is_child<node>(m, tau::bf_eq)
			&& is_pure_equation<node>(m)) P.push_back(m);
	if (!P.empty() && tau::get(eliminate_block<node>(
		simplified_and_join<node>(P), X, c)).equals_F())
			return _F<node>();

	// 4. THE WITNESS STEP: one pin scan per block variable, no copies. The
	// pin deletes its binder and the residual it leaves is free of it, so
	// the re-entry is over a strictly smaller block.
	for (tref x : X)
		if (const std::optional<tref> r = try_witness<node>(x, psi, c))
			return push_block<node>(
				decide_closed_units<node>(*r, psi, c),
				without<node>(X, { x }), c);

	// 4′. THE COMMON CHOICE: a variable no two conjoined literals compete
	// for leaves by squeeze, absorb and distribute, no case built. Only a
	// block of Boolean-algebra elements asks: a point type has no `f₁′`.
	if (const method_kind k = method<node>(types_of<node>(X));
		k == method_kind::finite || k == method_kind::atomless)
		for (tref x : X)
			if (const std::optional<tref> r =
				try_common_choice<node>(x, psi, X,
					k == method_kind::atomless, c))
				return push_block<node>(simplify<node>(*r,
						regime::backed, c.P),
					without<node>(X, { x }), c);

	// 4″. THE INWARD MOVE, before anything multiplies.
	if (const std::optional<tref> r =
		junctions_detail::narrow_to_one_disjunction<node>(cs, X, c))
			return *r;

	// 5. THE CASE WITNESS, LAZY EMISSION: 2d's race over §3's rewrite
	// `∃x.(D ∧ R) = ⋁ᵢ (dᵢ ∧ R)[x ← tᵢ]` without materialising the
	// distribution. One branch at a time is substituted, SIMPLIFIED
	// (invariant 6) and pushed, and a branch that decides `T` leaves every
	// later copy unbuilt.
	for (tref x : X) {
		std::optional<case_witness<node>> cw =
			try_case_witness<node>(x, psi, c);
		if (!cw) continue;
		std::stable_sort(cw->branches.begin(), cw->branches.end(),
			[](const std::pair<tref, tref>& a,
				const std::pair<tref, tref>& b) {
					return formula_size<node>(a.first)
						< formula_size<node>(b.first); });
		const block rest_of_X = without<node>(X, { x });
		join_builder<node, false> acc;
		for (const auto& [d, t] : cw->branches) {
			// Work multiplies per branch, so the check point is
			// here (§3).
			if (call_should_stop<node>())
				return rewrap<node>(psi, X);
			// The branch stands as it is, its pin included: under
			// `[x ← tᵢ]` the pin becomes the branch's residual
			// (§3), and the copy is simplified where it is built.
			const tref b = simplify<node>(subst_var<node>(
				simplified_and_join<node>({ d, cw->rest }),
				x, t, regime::backed), regime::backed, c.P);
			if (acc.insert(push_block<node>(
				decide_closed_units<node>(b, psi, c),
				rest_of_X, c)))
				break;
		}
		return acc.result();
	}

	// 6. THE SHARED DISJUNCT, factored out so that 2d pushes `d` once:
	// `∃X` distributes over `d ∨ (r₁ ∧ … ∧ rₖ)`. A factoring removes at
	// least one ∨-conjunct, so re-entry terminates.
	if (const std::optional<tref> f =
		junctions_detail::factor_shared_disjunct<node>(cs, X))
		return push_block<node>(simplify<node>(*f, regime::backed, c.P),
			X, c);

	// 7. THE LICENSED DECOMPOSITION, then the expansion, the floor (§6).
	if (const std::optional<tref> r = try_decompose<node>(psi, X, c))
		return *r;
	return expand<node>(psi, X, c);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__JUNCTIONS_TMPL_H__
