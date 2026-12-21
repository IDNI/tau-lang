// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__HEURISTICS__TRIVIAL_SKOLEM_TMPL_H__
#define __IDNI__TAU__HEURISTICS__TRIVIAL_SKOLEM_TMPL_H__

#include <limits>
#include <unordered_map>
#include <unordered_set>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "trivial_skolem"

// Overview
// --------
// This heuristic eliminates existentially quantified variables by finding,
// anywhere in the formula, an atomic equation that *syntactically isolates*
// the variable using only invertible operators, and substituting `T` for
// that equation in place.
//
// High-level flow:
//  1) `trivial_skolem_ex(vars, phi)` collects every atomic formula in `phi`
//     via `select_all`, stopping descent at negations, wff-level xor,
//     implication-style connectives, and (temporal or plain) quantifiers: an
//     atom under any of those is not in a monotone position (or, for
//     quantifiers, out of scope for this pass), so substituting `T` there
//     would not preserve equivalence. Deliberately, descent does *not* stop at
//     `wff_or`: replacing a defining atom by `T` under disjunction is still
//     equivalence-preserving as long as the atom is not behind one of the
//     non-monotone boundaries above. The implication-style nodes usually
//     desugar into and/or/neg, but the explicit boundary check below keeps the
//     pass safe on raw or partially normalized inputs too.
//  2) For each existential variable `v` in `vars`, it first counts every
//     syntactic occurrence of `v` anywhere in `phi` (expanding shared
//     subtrees, not deduplicating them) and requires exactly one: `v`
//     could otherwise occur once in an eligible atom and again behind a
//     boundary (or via a subtree shared by a desugared connective above),
//     and eliminating it would leave that other occurrence dangling free.
//     Only then does it look up which eligible atom contains that
//     occurrence.
//  3) In that unique atom, `trivial_skolem_invertible_clause` checks whether
//     it is an equality `lhs = rhs` where exactly one side contains `v`.
//  4) `trivial_skolem_invert_term` then recursively inverts operators on the
//     side containing `v` until the base form `v = witness` is obtained.
//  5) The witness is accepted only if it does not mention any variable from
//     `vars` (so it is independent from eliminated existentials in this pass).
//     A variable of a non-ABA omega-categorical type is always kept: its
//     owner's elimination decides it.
//  6) Every accepted atom is replaced by `T` in one pass and the formula is
//     rebuilt (`tree<node>::reget`) so the normal simplification hooks fold
//     away the resulting `T && x`/`T || x` redundancies; `v` is removed from
//     the existential binder list. Because a substitution is sound wherever
//     the atom sits (AND, OR, or otherwise) as long as it isn't negated,
//     this works even when the defining equation is nested inside a
//     disjunction, not just a top-level conjunction.
//
// Inversion details (`trivial_skolem_invert_term`):
//  - Base case: if current side is exactly `var`, the accumulated `other`
//    expression is the witness.
//  - `neg(x) = y`      -> `x = neg(y)`
//  - `x xor c = y`     -> `x = y xor c`   (and symmetrically if `var` is on rhs)
//  - `x + c = y`       -> `x = y - c`
//  - `x - c = y`       -> `x = y + c`
//  - `c - x = y`       -> `x = c - y`
//  If both children contain `var` or neither does, inversion fails for that
//  operator, because isolation is not unique in this simple syntactic scheme.
//
// Why this is written for existential quantifiers (`∃`) and not universally
// quantified elimination (`∀`) in the same way:
//  - For `∃x`, replacing/removing `x` via a witness term is local to
//    satisfiability/definability and does not require deciding an ordering of
//    external free variables in this pass.
//  - For `∀x`, an analogous transformation would require knowing the quantifier
//    status/order of currently free variables (are they truly free, or intended
//    to become `∀`/`∃`, and in what prefix position?). That quantifier context
//    changes semantics, so a local clause-level rewrite is not sound in
//    general without that global information.

namespace idni::tau_lang {

/**
 * @internal
 * @brief Attempts to invert `side = other` for @p var: recursively peels
 * invertible term operators (negation, xor, add, sub) off @p side until
 * @p var is isolated, accumulating the witness expression in @p result.
 * @tparam node Tree node type.
 * @param side The (possibly composed) side of the equation containing @p var.
 * @param other The other side of the equation.
 * @param var The variable to isolate.
 * @param result Output: the witness expression for @p var, if isolation succeeds.
 * @return `true` if @p var could be isolated this way, `false` otherwise
 * (e.g. both or neither operand of a binary operator contains @p var).
 *
 * @par Example
 * @code{.cpp}
 * // "a1 ^ c = d": xor is invertible, isolating a1 as "d ^ c" (see the
 * // "xor is invertible (left operand)" case of
 * // tests/integration/test_integration-heuristics-trivial_skolem.cpp, exercised through trivial_skolem_ex).
 * auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
 * tref phi = get_nso_rr("a1 ^ c = d.").value().main->get();
 * tref side  = tau::get(phi)[0].first();
 * tref other = tau::get(phi)[0].second();
 * tref witness;
 * CHECK( trivial_skolem_invert_term<node_t>(side, other, a1, witness) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool trivial_skolem_invert_term(tref side, tref other, tref var, tref& result) {
	using tau = tree<node>;
	// side/other/result are "bf"-wrapped terms; var is a raw variable node,
	// so it must be compared against side's unwrapped content. Compared as
	// subtrees: a binder's variable node carries the scope as its right
	// sibling, so it is never the same tref as an occurrence in the scope.
	if (tau::subtree_equals(tau::get(side)[0].get(), var))
		{ result = other; return true; }
	const tau& t = tau::get(side)[0];
	if (t.is(tau::bf_neg)) {
		tref inner = t.first();
		return trivial_skolem_invert_term<node>(inner,
			build_bf_neg<node>(other), var, result);
	}
	if (t.is(tau::bf_xor)) {
		tref l = t.first(), r = t.second();
		bool l_has = contains<node>(l, var), r_has = contains<node>(r, var);
		if (l_has == r_has) return false;
		return l_has
			? trivial_skolem_invert_term<node>(l, build_bf_xor<node>(other, r), var, result)
			: trivial_skolem_invert_term<node>(r, build_bf_xor<node>(other, l), var, result);
	}
	if (t.is(tau::bf_add)) {
		tref l = t.first(), r = t.second();
		bool l_has = contains<node>(l, var), r_has = contains<node>(r, var);
		if (l_has == r_has) return false;
		return l_has
			? trivial_skolem_invert_term<node>(l, build_bf_sub<node>(other, r), var, result)
			: trivial_skolem_invert_term<node>(r, build_bf_sub<node>(other, l), var, result);
	}
	if (t.is(tau::bf_sub)) {
		tref l = t.first(), r = t.second();
		bool l_has = contains<node>(l, var), r_has = contains<node>(r, var);
		if (l_has == r_has) return false;
		return l_has
			? trivial_skolem_invert_term<node>(l, build_bf_add<node>(other, r), var, result)
			: trivial_skolem_invert_term<node>(r, build_bf_sub<node>(l, other), var, result);
	}
	return false;
}

namespace trivial_skolem_detail {

// Whether @p t holds a node equal to a member of @p vars, in one walk of
// @p t: asked member by member with contains, a pass over many variables
// cost their number for every clause it looked at.
template <NodeType node>
bool mentions_any(tref t, const subtree_set<node>& vars) {
	if (vars.empty()) return false;
	bool found = false;
	auto visit = [&](tref n) {
		if (vars.contains(n)) return found = true, false;
		return true;
	};
	pre_order<node>(t).search_unique(visit);
	return found;
}

// trivial_skolem_invertible_clause, with the variables a witness may not
// mention given as a set.
template <NodeType node>
bool invertible_clause(tref clause, tref var, const subtree_set<node>& vars,
	tref& witness)
{
	using tau = tree<node>;
	const tau& c0 = tau::get(clause)[0];
	if (!c0.is(tau::bf_eq)) return false;
	tref l = c0.first(), r = c0.second();
	bool l_has = contains<node>(l, var), r_has = contains<node>(r, var);
	if (l_has == r_has) return false;
	tref candidate;
	bool ok = l_has
		? trivial_skolem_invert_term<node>(l, r, var, candidate)
		: trivial_skolem_invert_term<node>(r, l, var, candidate);
	if (!ok) return false;
	if (mentions_any<node>(candidate, vars)) return false;
	witness = candidate;
	return true;
}

} // namespace trivial_skolem_detail

/**
 * @internal
 * @brief Checks whether @p clause (a wff-wrapped formula) is a `bf_eq` with
 * exactly one side containing @p var, and that side can be inverted (via
 * `trivial_skolem_invert_term`) to isolate @p var with a witness free of
 * every variable in @p vars.
 * @tparam node Tree node type.
 * @param clause Candidate atomic clause.
 * @param var The variable to isolate.
 * @param vars The full set of variables being eliminated in this pass
 * (the witness must be independent of all of them, not just @p var).
 * @param witness Output: the accepted witness expression, if any.
 * @return `true` if @p clause isolates @p var with an acceptable witness.
 *
 * @par Example
 * @code{.cpp}
 * // "a1 = a2 && c = 0": a1 = a2 isolates a1 with witness "a2", but a2 is
 * // itself one of the variables being eliminated, so the witness is
 * // rejected (see the "witness referencing another target variable is
 * // rejected, both kept" case of
 * // tests/integration/test_integration-heuristics-trivial_skolem.cpp).
 * auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
 * auto a2 = build_variable<node_t>("a2", tau_type_id<node_t>());
 * tref clause = get_nso_rr("a1 = a2.").value().main->get();
 * tref witness;
 * CHECK( !trivial_skolem_invertible_clause<node_t>(clause, a1, { a1, a2 }, witness) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool trivial_skolem_invertible_clause(tref clause, tref var,
	const trefs& vars, tref& witness)
{
	return trivial_skolem_detail::invertible_clause<node>(clause, var,
		subtree_set<node>(vars.begin(), vars.end()), witness);
}

/**
 * @internal
 * @brief Predicate marking the non-monotone-position boundaries this pass
 * must not descend past: negation, wff-level xor/implication-family
 * connectives, and any (including temporal or functional) quantifier.
 *
 * Atomic formulas under negation, wff-level xor, or implication-style
 * connectives are not in a monotone position (see file overview). We also
 * stop at nested (possibly temporal or functional) quantifiers because those
 * atoms are out of scope for this pass. We intentionally do *not* stop at
 * `wff_or`: once a defining atom is proven equivalent to `T`, replacing it by
 * `T` remains sound under disjunction, and doing so lets the simplifier
 * remove the now-trivial branch.
 * @tparam node Tree node type.
 * @param n Node to test.
 * @return `true` if @p n is one of these boundary node types.
 *
 * @par Example
 * @code{.cpp}
 * // An atom under negation is out of scope (negation is one of the
 * // boundaries; compare the "atom under negation ..." cases of
 * // tests/integration/test_integration-heuristics-trivial_skolem.cpp).
 * tref neg = get_nso_rr("!(a1 = c).").value().main->get();
 * tref inner = tau::get(neg)[0].get();
 * // tau::get(inner).to_str() == "!a1 = c" (the wff_neg node itself)
 * CHECK( trivial_skolem_atom_boundary<node_t>(inner) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool trivial_skolem_atom_boundary(tref n) {
	using tau = tree<node>;
	return is<node>(n, tau::wff_neg)
		|| is<node>(n, tau::wff_xor)
		|| is<node>(n, tau::wff_imply)
		|| is<node>(n, tau::wff_rimply)
		|| is<node>(n, tau::wff_equiv)
		|| is<node>(n, tau::wff_conditional)
		|| is_quantifier<node>(n)
		|| is_functional_quantifier<node>(n)
		|| is_temporal_quantifier<node>(n);
}

/**
 * @internal
 * @brief Counts every syntactic occurrence of @p var in @p fm, expanding
 * shared subtrees rather than deduplicating them.
 *
 * A variable could be reachable through more than one path (e.g. an operand
 * shared by a desugared `wff_equiv`, which references it once negated and
 * once positively), and a variable that occurs more than once anywhere in
 * @p fm must never be eliminated, even if exactly one of its occurrences
 * sits inside an otherwise-eligible atom.
 * @tparam node Tree node type.
 * @param fm Formula to scan.
 * @param var Variable to count occurrences of.
 * @return The number of syntactic occurrences of @p var in @p fm,
 * capped at the largest size_t.
 *
 * @par Example
 * @code{.cpp}
 * // a1 occurs in two separate clauses -> count is 2, so trivial_skolem_ex
 * // keeps it quantified rather than eliminating it (see the "variable
 * // occurring in two clauses is kept, both clauses preserved" case of
 * // tests/integration/test_integration-heuristics-trivial_skolem.cpp).
 * auto a1 = build_variable<node_t>("a1", tau_type_id<node_t>());
 * tref phi = get_nso_rr("a1 = c && a1 = d.").value().main->get();
 * CHECK( trivial_skolem_count_occurrences<node_t>(phi, a1) == 2 );
 * @endcode
 * @endinternal
 */
template <NodeType node>
size_t trivial_skolem_count_occurrences(tref fm, tref var) {
	// An explicit stack, not recursion: the formula of a strategy check can
	// be tens of thousands of levels deep, and a call per level overflowed
	// the stack there (sat ended with SIGSEGV). A node is visited twice:
	// first its children are pushed, then, with all of them counted, its
	// own count is the sum. A shared subtree is counted once per path to
	// it, as before; the memo only saves the work.
	std::unordered_map<tref, size_t> memo;
	std::vector<std::pair<tref, bool>> todo{ { fm, false } };
	while (!todo.empty()) {
		auto [n, expanded] = todo.back();
		if (memo.contains(n)) { todo.pop_back(); continue; }
		if (!expanded) {
			todo.back().second = true;
			for (tref child : tree<node>::get(n).children())
				if (!memo.contains(child))
					todo.emplace_back(child, false);
			continue;
		}
		// as subtrees, see trivial_skolem_invert_term
		size_t total = tree<node>::subtree_equals(n, var) ? 1 : 0;
		// Shared subtrees can have exponentially many paths. Wrapping
		// to one would allow elimination of a repeated variable.
		constexpr auto limit = std::numeric_limits<size_t>::max();
		for (tref child : tree<node>::get(n).children()) {
			const size_t count = memo.at(child);
			if (count > limit - total) { total = limit; break; }
			total += count;
		}
		memo.emplace(n, total);
		todo.pop_back();
	}
	return memo.at(fm);
}

/** @internal @copydoc trivial_skolem_eliminate @endinternal */
template <NodeType node>
tref trivial_skolem_eliminate(const trefs& vars, const trefs& bound,
	tref phi, trefs& kept)
{
	using tau = tree<node>;
	trefs atoms = rewriter::select_all_until<node>(phi, is_atomic_fm<node>,
		trivial_skolem_atom_boundary<node>);
	subtree_map<node, tref> changes;
	// The occurrences of every variable, counted in one pass over phi.
	// trivial_skolem_count_occurrences walks the whole formula for a single
	// variable, so asking it once per candidate costs candidates times the
	// size of phi. The count is the same: the paths from the root to each
	// node equal to a variable, summed (saturating, as there), taken parents
	// before children so that every node is expanded once. The two must keep
	// agreeing.
	subtree_map<node, size_t> occurrences;
	for (tref v : vars) occurrences.emplace(v, 0);
	if (!vars.empty()) {
		constexpr auto limit = std::numeric_limits<size_t>::max();
		// The post-order of the DAG below phi, by an explicit stack for
		// the depth reasons given at trivial_skolem_count_occurrences. A
		// node is marked when it is expanded, not when it is pushed: only
		// then does it finish after everything below it.
		std::unordered_set<tref> seen;
		std::vector<std::pair<tref, bool>> todo{ { phi, false } };
		trefs post;
		while (!todo.empty()) {
			auto [n, expanded] = todo.back();
			todo.pop_back();
			if (expanded) { post.push_back(n); continue; }
			if (!seen.insert(n).second) continue;
			todo.emplace_back(n, true);
			for (tref child : tau::get(n).children())
				if (!seen.contains(child))
					todo.emplace_back(child, false);
		}
		std::unordered_map<tref, size_t> paths{ { phi, 1 } };
		for (auto it = post.rbegin(); it != post.rend(); ++it) {
			const size_t reach = paths.at(*it);
			if (auto o = occurrences.find(*it); o != occurrences.end())
				o->second = reach > limit - o->second
					? limit : o->second + reach;
			for (tref child : tau::get(*it).children()) {
				size_t& into = paths.try_emplace(child, 0).first->second;
				into = reach > limit - into ? limit : into + reach;
			}
		}
	}
	// The first eligible atom each variable occurs in, found in one walk
	// of the atoms, and the variables a witness may not mention as a set:
	// asked with contains for each variable, atom by atom and member of
	// bound by member, both cost the number of variables times the size
	// of phi, and a cache entry for each pair.
	subtree_map<node, size_t> first_atom;
	if (!vars.empty()) for (size_t i = 0; i < atoms.size(); ++i) {
		auto visit = [&](tref n) {
			if (occurrences.contains(n)) first_atom.emplace(n, i);
			return true;
		};
		pre_order<node>(atoms[i]).search_unique(visit);
	}
	const subtree_set<node> bound_set(bound.begin(), bound.end());
	for (tref v : vars) {
		// A variable occurring more than once anywhere in phi (whether in
		// another eligible atom or hidden behind a boundary) can't be
		// eliminated: dropping its quantifier would leave the other
		// occurrence(s) dangling free.
		if (occurrences.at(v) != 1) {
			kept.push_back(v);
			continue;
		}
		// A variable of a non-ABA omega-categorical type is a point,
		// and the isolated side need not denote one: the owner's
		// elimination decides it.
		if (pack_type_is_non_aba_omcat<node>(
			tau::get(v).get_ba_type()))
		{
			kept.push_back(v);
			continue;
		}
		const auto occurrence = first_atom.find(v);
		tref witness;
		if (occurrence != first_atom.end()
				&& trivial_skolem_detail::invertible_clause<node>(
					atoms[occurrence->second], v, bound_set, witness))
			changes.emplace(atoms[occurrence->second], tau::_T());
		else kept.push_back(v);
	}
	if (!changes.empty())
		LOG_DEBUG << "Atoms solvable for their single-occurrence variable, "
			<< "replaced by T: " << LOG_VAL(changes) << ", variables kept: "
			<< LOG_VAL(kept);
	return changes.empty()
		? phi : tau::reget(rewriter::replace(phi, changes));
}

/** @internal @copydoc trivial_skolem_ex @endinternal */
template <NodeType node>
tref trivial_skolem_ex(const trefs& vars, tref phi) {
	LOG_TRACE << "trivial_skolem_ex/vars: " << LOG_VAL(vars);
	LOG_TRACE << "trivial_skolem_ex/phi: " << LOG_FM(phi);
	trefs kept_vars;
	tref matrix = trivial_skolem_eliminate<node>(vars, vars, phi, kept_vars);
	LOG_TRACE << "trivial_skolem_ex/matrix: " << LOG_FM(matrix);
	if (kept_vars.empty()) return matrix;
	return tree<node>::build_wff_ex_many(kept_vars, matrix);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HEURISTICS__TRIVIAL_SKOLEM_TMPL_H__
