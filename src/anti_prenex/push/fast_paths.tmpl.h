// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file fast_paths.tmpl.h
 * @brief Template implementations for fast_paths.h. fast_paths.h says what
 * each procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `fv_meets` and the shape predicates
 * (foundations/dag.h) for the classification, `is_pure_equation`, `term_of`
 * and `simplify_atom` (foundations/terms.h) for the literals and the terms,
 * the library's `bdd_or` for the squeeze's products, `cof`
 * (shared/cofactors.h) for a retired variable's `∀_x`, `innermost`
 * (foundations/ctx.h) for the order of the conjuncts, the result joins
 * (normalisers/joins.h) for every assembly, and `eliminate_block` with
 * `ex_distributes_over_negatives` (eliminate/eliminate_block.h) for the
 * clauses and for 2a's licence.
 *
 * THE THREE WALKS, and what the library gives them (tree.h,
 * tree_traversals_pre_order.tmpl.h):
 * - `visit_unique(visit, visit_subtree, up)`: `visit` is called on a node
 *   `visit_subtree` admits and on no other, and its `false` PRUNES — the
 *   node's children are not visited. Equal nodes are visited once.
 * - `search_unique` is the same walk except that `visit`'s `false`
 *   TERMINATES it: a stop, and no way to hold a subtree back on its own. The
 *   census needs both, so it prunes with `visit_unique` and carries its
 *   abort in a flag that makes every later `visit` prune at once, classifying
 *   nothing.
 * - `apply_unique_pure(f, visit_subtree, up)`: a node the predicate turns
 *   away gets neither `f` nor `up` and comes back verbatim, and `up` does
 *   run on a node `f` changed into something the predicate then rejects.
 *   Its memo covers the subtrees the walk ENTERED, so `f` still runs per
 *   occurrence of a node it changes into a leaf.
 * - A node that is not a `wff` WRAPPER — the `wff_and` / `wff_or` operator
 *   node under one — has no free-variable set of its own
 *   (`get_free_vars` answers off a `bf` or `wff` node alone,
 *   tau_tree_extractors.tmpl.h), so it would read as X-free. Every predicate
 *   here therefore classifies the wrapper and steps through the operator
 *   node, as `is_negative_tree`'s walk does (foundations/dag.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_TMPL_H__
#include "fast_paths.h"

#include <algorithm>
#include <cassert>
#include <set>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

namespace fast_paths_detail {

/// The ∧/∨ SKELETON a walk of this file stays on: a wrapper and the two
/// connective nodes under one, and nothing else — so no walk enters a term,
/// a unit's body or a reference's arguments.
template <NodeType node>
bool skeleton(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or);
}

/// An ∧-node or an ∨-node (§1), on a wrapper.
template <NodeType node>
bool is_junction(tref n) {
	using tau = tree<node>;
	return is_child<node>(n, tau::wff_and) || is_child<node>(n, tau::wff_or);
}

/// The most literals holding a variable of @p X that one DNF clause of
/// @p n takes, counted to 2: the members of an ∧ add up, of an ∨ the
/// largest counts. @p seen holds the junctions already counted.
template <NodeType node>
size_t clause_degree(tref n, const block& X,
	subtree_unordered_map<node, size_t>& seen)
{
	using tau = tree<node>;
	if (!fv_meets<node>(n, X)) return 0;
	if (!is_junction<node>(n)) return 1;
	if (const auto it = seen.find(n); it != seen.end()) return it->second;
	const bool conj = is_child<node>(n, tau::wff_and);
	size_t d = 0;
	for (tref m : members<node>(n)) {
		const size_t k = clause_degree<node>(m, X, seen);
		d = conj ? d + k : std::max(d, k);
		if (d >= 2) break;
	}
	d = std::min<size_t>(d, 2);
	seen.emplace(n, d);
	return d;
}

} // namespace fast_paths_detail

// --- the census -------------------------------------------------------------------

template <NodeType node>
census sign_census(tref phi, const block& X, size_t p) {
	using tau = tree<node>;
	using namespace fast_paths_detail;
	DBG(assert(phi != nullptr);)
	census k;
	bool refuted = false;
	// One classification per node, and the counts decide after each one
	// whether the walk still has a question to answer.
	auto classify = [&](tref n) {
		if (refuted) return false;
		if (!tau::get(n).is(tau::wff)) return true;
		bool descend = false;
		if (!fv_meets<node>(n, X)) ++k.free;
		else if (is_junction<node>(n)) descend = true;
		else if (is_child<node>(n, tau::bf_eq)
			&& is_pure_equation<node>(n, &X)) ++k.pos;
		else if (is_negated_equation<node>(n)) ++k.neg;
		else ++k.other;
		refuted = k.other > 0
			|| (k.pos > p && (k.neg > 0 || k.free > 0));
		return descend && !refuted;
	};
	auto up = [](tref) {};
	pre_order<node>(phi).visit_unique(classify, skeleton<node>, up);
	return k;
}

// --- 2a and 2b --------------------------------------------------------------------

template <NodeType node>
std::optional<tref> try_fast_paths(tref phi, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	DBG(assert(phi != nullptr && !X.empty() && fv_meets<node>(phi, X));)
	// The top-level split, taken on the member view once: `P` the pure
	// positive equations, `others` what the distribution rebuilds. A
	// formula that is no conjunction has an empty `P` and is its own rest.
	trefs P, others;
	const bool conj = is_child<node>(phi, tau::wff_and);
	if (conj) for (tref m : members<node>(phi))
		((is_child<node>(m, tau::bf_eq)
			&& is_pure_equation<node>(m)) ? P : others)
				.push_back(m);
	const census k = sign_census<node>(phi, X, P.size());
	if (k.other > 0) return std::nullopt;
	// 2a. Every positive leaf is one of the top-level literals, so it is a
	// conjunct of every DNF clause: with `f` the squeeze of `P`,
	// `∃X(P ∧ ⋀ᵢNᵢ ∧ C)` is `C ∧ ∀_X f = 0 ∧ ⋀ᵢ ∃_X f′gᵢ ≠ 0`
	// (the identity of atomless.h, then the per-leaf one), which refactors back
	// through the ∧/∨ skeleton. The `∀_X f = 0` half is emitted ONCE at
	// the top, however many leaves carry `P`: an X-free clause needs it and
	// every other clause implies it. This is why a top-level positive —
	// what a decomposition's positive arm and an expansion's case leave
	// behind — does not refute the path.
	// Distributing over several negatives is atomlessness. A rest whose
	// every DNF clause holds one at most has nothing to distribute over,
	// whatever the algebra: the Horn case, read per clause and not on the
	// whole formula.
	if (k.pos == P.size() && k.neg > 0) {
		const tref rest = conj ? simplified_and_join<node>(others) : phi;
		if (subtree_unordered_map<node, size_t> seen;
			!ex_distributes_over_negatives<node>(types_of<node>(X))
			&& fast_paths_detail::clause_degree<node>(
				rest, X, seen) > 1)
				return std::nullopt;
		// The elimination narrows `X` to `⋀P` itself, so its key is the
		// one the consistency check builds for the same positives (§6).
		return simplified_and_join<node>({
			eliminate_block<node>(
				simplified_and_join<node>(P), X, c),
			distribute_to_atoms<node>(rest, X, c, P) });
	}
	// 2b. `f₁ = 0 ∧ f₂ = 0 ≡ f₁ ∪ f₂ = 0` (prop:squeeze-pos) and ∧ over ∨,
	// on terms of one value type, in any BA — reaching a clause of one atom
	// per type with no expansion. An X-free part refutes it: the term-level
	// squeeze has no way to carry a formula through the cross product. So
	// does a type of points (an order): `x = y` is no `x + y = 0` there, the
	// sum and the union being none of its elements.
	if (k.free == 0 && k.neg == 0 && k.pos > 0
		&& std::ranges::none_of(types_of<node>(X), [](ba_type_id t) {
			return pack_type_is_non_aba_omcat<node>(t); }))
	{
		// Eager `T` (invariant 7): a `T` among the eliminations
		// stops the rest of the list from being eliminated at all.
		join_builder<node, false> acc;
		for (const trefs& E : project_positives<node>(phi, X, c)) {
			// An atom built here is simplified as it is built
			// (invariant 6).
			trefs atoms;
			atoms.reserve(E.size());
			for (tref t : E) atoms.push_back(simplify_atom<node>(
				build_bf_eq_0<node>(t), regime::backed));
			if (acc.insert(eliminate_block<node>(
				simplified_and_join<node>(atoms), X, c))) break;
		}
		return acc.result();
	}
	return std::nullopt;
}

// --- the distribution to the atoms --------------------------------------------------

template <NodeType node>
tref distribute_to_atoms(tref phi, const block& X, ctx<node>& c,
	const trefs& P)
{
	using tau = tree<node>;
	using namespace fast_paths_detail;
	DBG(assert(phi != nullptr);)
	// The literal's clause, with the top-level positives riding in it. The
	// `¬` goes INSIDE the elimination: replacing the atom under a kept `¬`
	// would compute `¬(∀_X f = 0)` instead of `∃_X f ≠ 0`.
	auto down = [&](tref n) -> tref {
		if (!tau::get(n).is(tau::wff) || is_junction<node>(n)) return n;
		DBG(assert(is_child<node>(n, tau::bf_eq)
			|| is_negated_equation<node>(n));)
		trefs clause = P;
		clause.push_back(n);
		return eliminate_block<node>(
			simplified_and_join<node>(clause), X, c);
	};
	// An X-free subtree is never entered, so it comes back verbatim and
	// carries no binder of its own. What `down` hands back is X-free —
	// resolved, or a re-wrapped clause binding `X` — so the predicate does
	// not enter that either.
	auto enter = [&](tref n) {
		if (!tau::get(n).is(tau::wff)) return skeleton<node>(n);
		return fv_meets<node>(n, X);
	};
	// A junction is re-emitted through its join, so a literal that decided
	// folds through the skeleton.
	auto up = [](tref r) -> tref {
		if (is_child<node>(r, tau::wff_and))
			return simplified_and_join<node>(members<node>(r));
		if (is_child<node>(r, tau::wff_or))
			return simplified_or_join<node>(trefs{ r });
		return r;
	};
	// The walk's memo holds the sub-skeletons it entered, so a shared one
	// is rebuilt once; a literal is not one of them, and a second
	// occurrence of it is a hit in `elim_memo` (§7), which keys exactly
	// this clause.
	return pre_order<node>(phi).apply_unique_pure(down, enter, up);
}

// --- the squeeze ---------------------------------------------------------------------

template <NodeType node>
std::vector<trefs> squeeze_positives(tref phi) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using refs = typename tbdd::refs;
	using namespace fast_paths_detail;
	DBG(assert(phi != nullptr);)
	// One SLOT per value type of the leaves, read before any list is built,
	// since a list's layout depends on them all.
	type_set types;
	auto collect = [&types](tref n) {
		if (!tau::get(n).is(tau::wff) || is_junction<node>(n))
			return true;
		const ba_type_id t = find_ba_type<node>(n);
		if (std::ranges::find(types, t) == types.end())
			types.push_back(t);
		return false;
	};
	auto none = [](tref) {};
	pre_order<node>(phi).visit_unique(collect, skeleton<node>, none);
	const size_t width = types.size();
	// One list per junction, filled in POST ORDER, so a junction reads
	// lists its children left behind and a shared sub-skeleton is squeezed
	// once. A LEAF has no list: its one term is read where it is used. A
	// list holds its disjuncts one after another, `width` BDDs each, `0` in
	// a slot no leaf of the disjunct fills; converted to terms once, at the
	// end.
	subtree_unordered_map<node, refs> lists;
	auto list_of = [&](tref n) -> refs {
		if (const auto it = lists.find(n); it != lists.end())
			return it->second;
		DBG(assert(is_child<node>(n, tau::bf_eq));)
		const auto slot = std::ranges::find(types,
			find_ba_type<node>(n));
		refs l(width, tbdd::F);
		l[static_cast<size_t>(slot - types.begin())] =
			tbdd::build_bdd(term_of<node>(n, regime::backed));
		return l;
	};
	// `f₁ = 0 ∧ f₂ = 0` squeezes to `f₁ ∪ f₂ = 0`, slot by slot.
	auto product = [width](const refs& l, const refs& r) {
		refs out;
		out.reserve(l.size() / width * r.size());
		for (size_t a = 0; a < l.size(); a += width)
			for (size_t b = 0; b < r.size(); b += width)
				for (size_t i = 0; i < width; ++i)
					out.push_back(tbdd::bdd_or(
						l[a + i], r[b + i]));
		return out;
	};
	// Over the operator node's OWN children, not the flattened member view:
	// a chain's spine then holds partial products its parent goes on with,
	// and no node computes a product twice.
	auto up = [&](tref n) {
		const tau& t = tau::get(n);
		if (!t.is(tau::wff) || !is_junction<node>(n)) return;
		const bool conj = is_child<node>(n, tau::wff_and);
		refs out;
		bool opened = false;
		for (tref m : tau::get(t.first()).children()) {
			refs l = list_of(m);
			if (!conj) out.insert(out.end(), l.begin(), l.end());
			else if (!opened) out = std::move(l);
			else out = product(out, l);
			opened = true;
		}
		lists.emplace(n, std::move(out));
	};
	auto classify = [&](tref n) {
		if (!tau::get(n).is(tau::wff)) return true;
		if (is_junction<node>(n)) return true;
		// 2b's precondition: the leaves are positive equations.
		DBG(assert(is_child<node>(n, tau::bf_eq));)
		return false;
	};
	pre_order<node>(phi).visit_unique(classify, skeleton<node>, up);
	const refs bs = list_of(phi);
	std::vector<trefs> out;
	out.reserve(bs.size() / width);
	for (size_t a = 0; a < bs.size(); a += width) {
		trefs E;
		for (size_t i = 0; i < width; ++i) {
			// An empty slot is `0 = 0`, which holds.
			if (bs[a + i] == tbdd::F) continue;
			E.push_back(thandle::convert_to_tau_node_or_term(
				thandle(bs[a + i]), types[i]));
		}
		out.push_back(std::move(E));
	}
	return out;
}

// --- the squeeze, conjunct by conjunct ------------------------------------------------

template <NodeType node>
std::vector<trefs> project_positives(tref phi, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using ref = typename tbdd::ref;
	// One conjunct has nothing to multiply with.
	if (!is_child<node>(phi, tau::wff_and))
		return squeeze_positives<node>(phi);
	// The conjuncts in EXPAND's order (§6), so that the block variables
	// retire in `prio`'s; the last conjunct holding a variable retires it.
	trefs cs = members<node>(phi);
	std::ranges::stable_sort(cs, {}, [&](tref m) {
		return prio_of<node>(innermost<node>(
			fv_intersect<node>(m, X), c), c); });
	// `∀_x` is an element's only over a Boolean algebra, and a kept chain
	// needs its body whole: elsewhere the leaf quantifies as before.
	const method_kind k = method<node>(types_of<node>(X));
	const bool algebra = k == method_kind::finite
		|| k == method_kind::atomless;
	std::vector<block> retired(cs.size());
	if (algebra && !c.keep_functional) for (tref x : X)
		for (size_t j = cs.size(); j-- > 0; )
			if (free_in<node>(cs[j], x)) {
				retired[j].push_back(x);
				break;
			}
	// A live disjunct: one union per value type, `0` where it has none.
	type_set types;
	using disjunct = std::vector<ref>;
	auto slot = [&types](tref t) {
		const ba_type_id b = find_ba_type<node>(t);
		const size_t i = static_cast<size_t>(
			std::ranges::find(types, b) - types.begin());
		if (i == types.size()) types.push_back(b);
		return i;
	};
	auto term = [&types](const disjunct& h, size_t i) {
		return thandle::convert_to_tau_node_or_term(thandle(h[i]),
			types[i]);
	};
	// `h ≤ g` slot by slot: `g = 0` implies `h = 0`. The product is
	// derived, so its node test's sweep is dropped.
	auto below = [&](const disjunct& h, const disjunct& g) {
		for (size_t i = 0; i < h.size(); ++i) {
			const ref d = tbdd::bdd_and(h[i],
				i < g.size() ? tbdd::bdd_not(g[i]) : tbdd::T);
			if (d == tbdd::F) continue;
			if (!node_test<node>(
				thandle::convert_to_tau_node_or_term(
					thandle(d), types[i]),
				node_question::zero).is(node_question::zero))
					return false;
		}
		return true;
	};
	std::vector<disjunct> live{ disjunct{} };
	for (size_t j = 0; j < cs.size(); ++j) {
		std::vector<disjunct> next;
		std::set<disjunct> seen;
		const std::vector<trefs> es = squeeze_positives<node>(cs[j]);
		for (const disjunct& h : live) for (const trefs& E : es) {
			disjunct g = h;
			for (tref t : E) {
				const size_t i = slot(t);
				if (g.size() <= i) g.resize(i + 1, tbdd::F);
				g[i] = tbdd::bdd_or(g[i], tbdd::build_bdd(t));
			}
			// `∀_x (h ∪ g) = ∀_x h ∪ g` for every `g` still to
			// come. `x` hidden in a leaf stays for the leaf method.
			bool dead = false;
			for (size_t i = 0; i < g.size(); ++i) {
				for (tref x : retired[j]) {
					const tref f = term(g, i);
					if (!free_in<node>(f, x)) continue;
					const cof_entry e = cof<node>(f, x);
					if (e.usable) g[i] = tbdd::build_bdd(e.p);
				}
				// A union whose leaves meet in a nonzero constant
				// has no zero, whatever joins it.
				if (g[i] != tbdd::F && node_test<node>(term(g, i),
					node_question::nonzero).is(
						node_question::nonzero))
							dead = true;
			}
			while (!g.empty() && g.back() == tbdd::F) g.pop_back();
			if (dead || !seen.insert(g).second) continue;
			next.push_back(std::move(g));
		}
		// THE WEAKEST SURVIVE: `h ≤ g` keeps `h`, and every later union
		// and `∀_x` is monotone. The scan is quadratic, so past the
		// subsumption cap it is skipped, which costs precision alone.
		if (algebra && next.size() <= c.subsume_max) {
			std::vector<disjunct> kept;
			for (size_t a = 0; a < next.size(); ++a) {
				bool implied = false;
				for (size_t b = 0; b < next.size() && !implied; ++b)
					implied = a != b && below(next[b], next[a])
						&& (b < a || !below(next[a], next[b]));
				if (!implied) kept.push_back(next[a]);
			}
			next = std::move(kept);
		}
		live = std::move(next);
		if (live.empty()) break;
	}
	std::vector<trefs> out;
	out.reserve(live.size());
	for (const disjunct& h : live) {
		trefs E;
		for (size_t i = 0; i < h.size(); ++i)
			if (h[i] != tbdd::F) E.push_back(term(h, i));
		out.push_back(std::move(E));
	}
	return out;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_TMPL_H__
