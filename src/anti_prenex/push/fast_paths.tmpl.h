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
#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <unordered_map>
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

/// BIT PATTERNS: what a term is under 256 choices of 0 and 1 for its variables
/// at once, a bit each, read off its BDD with nothing built. A Boolean function
/// is 0 exactly when it is 0 at every such choice, in any Boolean algebra.
template <NodeType node>
struct patterns {
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;
	using bits = std::array<uint64_t, 4>;
	/// `low` where the value is 1, `up` where it is not known to be 0: a leaf
	/// other than a constant 0 or 1 may be anything between.
	struct bounds { bits low, up; };

	/// The variables that take the patterns; any other one stays open, both
	/// 0 and 1 at every pattern. `nullptr`: all of them, at random.
	const block* X;
	subtree_unordered_map<node, bits> chosen;
	std::unordered_map<ref, bounds> memo;
	uint64_t state = 0;

	static bits all(bool b) {
		const uint64_t w = b ? ~uint64_t{ 0 } : 0;
		return { w, w, w, w };
	}

	/// splitmix64: the same numbers in every run.
	uint64_t random() {
		uint64_t z = (state += 0x9e3779b97f4a7c15u);
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9u;
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebu;
		return z ^ (z >> 31);
	}

	/// For a block, pattern `j` gives variable `i < 8` the bit `i` of `j`, so
	/// up to eight variables see every choice; pattern 0 is all 0 and pattern
	/// 255 all 1 whatever their number. At random, a word has half, a quarter,
	/// an eighth, a sixteenth of its bits set: a union of many terms is rarely
	/// 0 at an even choice.
	bits pattern(size_t i) {
		bits b = all(false);
		for (size_t w = 0; w < b.size(); ++w) {
			if (!X) {
				b[w] = random();
				for (size_t k = 0; k < w; ++k) b[w] &= random();
			} else if (i >= 8) b[w] = random();
			else for (size_t k = 0; k < 64; ++k)
				b[w] |= uint64_t{ ((w * 64 + k) >> i) & 1 } << k;
		}
		if (X) b[0] &= ~uint64_t{ 1 }, b[3] |= uint64_t{ 1 } << 63;
		return b;
	}

	bounds variable(tref v) {
		if (auto it = chosen.find(v); it != chosen.end())
			return { it->second, it->second };
		size_t i = chosen.size();
		if (X) {
			const auto at = std::ranges::find_if(*X, [v](tref x) {
				using tau = tree<node>;
				return tau::subtree_equals(
					tau::trim_right_sibling(x), v); });
			if (at == X->end()) return { all(false), all(true) };
			i = static_cast<size_t>(at - X->begin());
		}
		const bits b = pattern(i);
		chosen.emplace(v, b);
		return { b, b };
	}

	bounds of(ref r) {
		if (r == tbdd::F || r == tbdd::T)
			return { all(r == tbdd::T), all(r == tbdd::T) };
		if (tbdd::leaf(r)) return { all(false), all(true) };
		if (const auto it = memo.find(r); it != memo.end())
			return it->second;
		const bounds v = variable(tbdd::get_var(r)),
			h = of(tbdd::child(r, true)),
			l = of(tbdd::child(r, false));
		bounds b;
		for (size_t w = 0; w < b.low.size(); ++w) {
			b.low[w] = (~v.up[w] | h.low[w]) & (v.low[w] | l.low[w]);
			b.up[w] = (v.up[w] & h.up[w]) | (~v.low[w] & l.up[w]);
		}
		memo.emplace(r, b);
		return b;
	}
};

/// The conjuncts of the ∧-node @p n in EXPAND's order (§6), so that the block
/// variables retire in `prio`'s, and beside each the variables of @p X that it is
/// the last to hold.
template <NodeType node>
std::pair<trefs, std::vector<block>> retirement(tref n, const block& X,
	ctx<node>& c)
{
	trefs cs = members<node>(n);
	std::ranges::stable_sort(cs, {}, [&](tref m) {
		return prio_of<node>(innermost<node>(
			fv_intersect<node>(m, X), c), c); });
	std::vector<block> retired(cs.size());
	for (tref x : X) for (size_t j = cs.size(); j-- > 0; )
		if (free_in<node>(cs[j], x)) {
			retired[j].push_back(x);
			break;
		}
	return { std::move(cs), std::move(retired) };
}

/// Past this many BDD nodes the one term of a block is given up for the lists.
constexpr size_t one_term_max = size_t{ 1 } << 16;

/// THE ONE TERM of a skeleton of equations over a single-atom type (§1). Its
/// values are 0 and 1 alone, so `f = 0 ∨ g = 0` is `f g = 0`, as
/// `f = 0 ∧ g = 0` is `f ∪ g = 0` over every algebra: every subformula is one
/// equation `f = 0`, and nothing is multiplied out.
template <NodeType node>
struct one_term {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;

	const block& X;
	ctx<node>& c;
	/// The single-atom type of every equation.
	size_t type;
	/// The term of each junction; a shared one is built once.
	subtree_unordered_map<node, ref> seen;

	/// `f` with `n ≡ f = 0`; `nullopt` past the bound, at an equation of
	/// another type and where a leaf hides a part of a term.
	std::optional<ref> of(tref n) {
		if (!is_junction<node>(n)) {
			if (single_atom_equation_type<node>(n) != type) return {};
			const ref f = tbdd::build_bdd(
				term_of<node>(n, regime::backed));
			auto decision = [](ref, bool is_leaf) {
				return !is_leaf; };
			if (!tbdd::visit_nodes(f, decision)) return {};
			return f;
		}
		if (const auto it = seen.find(n); it != seen.end())
			return it->second;
		const bool conj = is_child<node>(n, tau::wff_and);
		ref f = conj ? tbdd::F : tbdd::T;
		for (tref m : members<node>(n)) {
			const std::optional<ref> g = of(m);
			if (!g || !join(f, *g, conj)) return {};
		}
		seen.emplace(n, f);
		return f;
	}

	/// The term of `f = 0 ∧ g = 0`, or of `f = 0 ∨ g = 0`, into @p f.
	static bool join(ref& f, ref g, bool conj) {
		f = conj ? tbdd::bdd_or(f, g) : tbdd::bdd_and(f, g);
		return tbdd::node_count(f) <= one_term_max;
	}

	/// `f` with `∃X.n ≡ f = 0`: `∀_X` of the term of `n`, each variable as
	/// soon as no conjunct to come holds it.
	std::optional<ref> project(tref n) {
		if (is_child<node>(n, tau::wff_or)) {
			// `∃X` distributes over `∨`.
			ref f = tbdd::T;
			for (tref m : members<node>(n)) {
				const std::optional<ref> g = project(m);
				if (!g || !join(f, *g, false)) return {};
				if (f == tbdd::F) break;
			}
			return f;
		}
		if (!is_child<node>(n, tau::wff_and)) {
			const std::optional<ref> f = of(n);
			if (!f) return {};
			return tbdd::bdd_all(*f, fv_intersect<node>(n, X));
		}
		const auto [cs, retired] = retirement<node>(n, X, c);
		ref f = tbdd::F;
		for (size_t j = 0; j < cs.size() && f != tbdd::T; ++j) {
			const std::optional<ref> g = of(cs[j]);
			if (!g || !join(f, *g, true)) return {};
			if (!retired[j].empty())
				f = tbdd::bdd_all(f, retired[j]);
		}
		return f;
	}
};

/// The truth of the CLOSED block `∃X.φ`, @p phi an ∧/∨ skeleton over equations of
/// one single-atom type; `nullopt` for any other block, and past the bound. An
/// open block keeps the lists: its one term would be one large equation, where
/// their disjuncts are conditions on few variables each.
template <NodeType node>
std::optional<bool> one_bit_truth(tref phi, const block& X, ctx<node>& c) {
	using tbdd = tau_term_bdd<node>;
	const type_set types = types_of<node>(X);
	if (types.size() != 1 || get_free_vars<node>(phi).size()
		!= fv_intersect<node>(phi, X).size()) return {};
	const auto f = one_term<node>{ X, c, *types.begin(), {} }.project(phi);
	if (!f) return {};
	DBG(assert(*f == tbdd::F || *f == tbdd::T);)
	return *f == tbdd::F;
}

/// Does one choice of 0 and 1 for @p X make @p phi, an ∧/∨ skeleton over
/// equations, hold whatever the other variables are? It is a witness then, and
/// `∃X.φ` is `T`.
template <NodeType node>
bool has_constant_witness(tref phi, const block& X) {
	using tau = tree<node>;
	using bits = typename patterns<node>::bits;
	patterns<node> p{ &X, {}, {} };
	subtree_unordered_map<node, bits> seen;
	// The patterns at which `n` holds.
	auto holds = [&](auto&& self, tref n) -> bits {
		if (!is_junction<node>(n)) {
			DBG(assert(is_child<node>(n, tau::bf_eq));)
			bits b = p.of(tau_term_bdd<node>::build_bdd(
				term_of<node>(n, regime::backed))).up;
			for (uint64_t& w : b) w = ~w;
			return b;
		}
		if (const auto it = seen.find(n); it != seen.end())
			return it->second;
		const bool conj = is_child<node>(n, tau::wff_and);
		bits b = patterns<node>::all(conj);
		for (tref m : members<node>(n)) {
			const bits c = self(self, m);
			for (size_t w = 0; w < b.size(); ++w)
				b[w] = conj ? b[w] & c[w] : b[w] | c[w];
		}
		seen.emplace(n, b);
		return b;
	};
	return std::ranges::any_of(holds(holds, phi),
		[](uint64_t w) { return w != 0; });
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
		// Two ways to decide with nothing multiplied out; a kept chain is
		// emitted, not decided. Over a type of the two values 0 and 1 a
		// closed block is one term. And a choice of 0 and 1 that makes `φ`
		// hold is a witness over any algebra.
		if (!c.keep_functional) {
			if (const auto holds = fast_paths_detail::one_bit_truth<node>(
				phi, X, c)) return *holds ? tau::_T() : tau::_F();
			if (fast_paths_detail::has_constant_witness<node>(phi, X))
				return tau::_T();
		}
		const std::optional<std::vector<trefs>> es =
			project_positives<node>(phi, X, c);
		if (!es) return std::nullopt;
		// Eager `T` (invariant 7): a `T` among the eliminations
		// stops the rest of the list from being eliminated at all.
		join_builder<node, false> acc;
		for (const trefs& E : *es) {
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

namespace fast_paths_detail {

/// More disjuncts than this left after pruning and 2b declines: the other
/// steps of the ladder take the block, one case at a time.
constexpr size_t positives_max = 256;

/// 2b's lists of partial unions, pruned wherever two meet: at every junction,
/// not at the top alone, or a product nested below a disjunction multiplies out
/// before anything looks at it.
template <NodeType node>
struct live_unions {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using ref = typename tbdd::ref;
	/// A disjunct: one union per value type, `0` where it has none.
	using disjunct = std::vector<ref>;
	using list = std::vector<disjunct>;

	const block& X;
	ctx<node>& c;
	/// Is `X` over a Boolean algebra? Only there is one disjunct implied by
	/// another, and `∀_x` an element's.
	const bool algebra;
	type_set types;
	/// The list of each junction below the top level; a shared one is built
	/// once.
	subtree_unordered_map<node, list> seen;

	tref term(const disjunct& h, size_t i) const {
		return thandle::convert_to_tau_node_or_term(thandle(h[i]),
			types[i]);
	}

	/// Random choices of 0 and 1, which tell most pairs of unions apart.
	mutable patterns<node> sample{ nullptr, {}, {} };

	/// Is there a sampled choice at which `h` is 1 and `g` is 0?
	bool told_apart(const disjunct& h, const disjunct& g) const {
		using bits = typename patterns<node>::bits;
		for (size_t i = 0; i < h.size(); ++i) {
			const bits one = sample.of(h[i]).low, rest = i < g.size()
				? sample.of(g[i]).up : patterns<node>::all(false);
			for (size_t w = 0; w < one.size(); ++w)
				if (one[w] & ~rest[w]) return true;
		}
		return false;
	}

	/// `h ≤ g` slot by slot: `g = 0` implies `h = 0`. Most pairs fail, and the
	/// product, which builds nodes, is not for them. It is derived, so its node
	/// test's sweep is dropped.
	bool below(const disjunct& h, const disjunct& g) const {
		if (told_apart(h, g)) return false;
		for (size_t i = 0; i < h.size(); ++i) {
			const ref d = tbdd::bdd_and(h[i],
				i < g.size() ? tbdd::bdd_not(g[i]) : tbdd::T);
			if (d != tbdd::F && !node_test<node>(
				thandle::convert_to_tau_node_or_term(
					thandle(d), types[i]),
				node_question::zero).is(node_question::zero))
					return false;
		}
		return true;
	}

	/// Has a union no zero, whatever joins it: do its leaves meet in a nonzero
	/// constant?
	bool refuted(const disjunct& h) const {
		for (size_t i = 0; i < h.size(); ++i)
			if (h[i] != tbdd::F && node_test<node>(term(h, i),
				node_question::nonzero).is(node_question::nonzero))
					return true;
		return false;
	}

	/// @p g joins @p l: THE WEAKEST SURVIVE, as `h ≤ g` makes `g = 0` imply
	/// `h = 0`, and every later union and `∀_x` is monotone. `false` when the
	/// list is past `positives_max`.
	bool add(list& l, disjunct g) const {
		while (!g.empty() && g.back() == tbdd::F) g.pop_back();
		if (refuted(g)) return true;
		for (const disjunct& h : l)
			if (h == g || (algebra && below(h, g))) return true;
		if (algebra) std::erase_if(l, [&](const disjunct& h) {
			return below(g, h); });
		l.push_back(std::move(g));
		return l.size() <= positives_max;
	}

	/// `f₁ = 0 ∧ f₂ = 0` is `f₁ ∪ f₂ = 0`, slot by slot.
	static disjunct joined(disjunct a, const disjunct& b) {
		if (a.size() < b.size()) a.resize(b.size(), tbdd::F);
		for (size_t i = 0; i < b.size(); ++i)
			a[i] = tbdd::bdd_or(a[i], b[i]);
		return a;
	}

	/// The disjuncts of @p n, nothing quantified; `nullopt` past the bound.
	std::optional<list> of(tref n) {
		list out;
		if (!is_junction<node>(n)) {
			DBG(assert(is_child<node>(n, tau::bf_eq));)
			const ba_type_id b = find_ba_type<node>(n);
			const auto i = static_cast<size_t>(
				std::ranges::find(types, b) - types.begin());
			if (i == types.size()) types.push_back(b);
			disjunct h(i + 1, tbdd::F);
			h[i] = tbdd::build_bdd(term_of<node>(n, regime::backed));
			add(out, std::move(h));
			return out;
		}
		if (const auto it = seen.find(n); it != seen.end())
			return it->second;
		const bool conj = is_child<node>(n, tau::wff_and);
		if (conj) out.emplace_back();
		for (tref m : members<node>(n)) {
			const std::optional<list> l = of(m);
			if (!l || !(conj ? multiply(out, *l) : unite(out, *l)))
				return {};
		}
		seen.emplace(n, out);
		return out;
	}

	bool unite(list& l, const list& r) const {
		for (const disjunct& g : r) if (!add(l, g)) return false;
		return true;
	}

	bool multiply(list& l, const list& r, const block& retired = {}) const {
		list out;
		for (const disjunct& h : l) for (const disjunct& g : r)
			if (!add(out, without_variables(joined(h, g), retired)))
				return false;
		l = std::move(out);
		return true;
	}

	/// `∀_x (h ∪ g) = ∀_x h ∪ g` for every `g` still to come. An `x` hidden in
	/// a leaf stays for the leaf method.
	disjunct without_variables(disjunct h, const block& xs) const {
		for (size_t i = 0; i < h.size(); ++i) for (tref x : xs) {
			const tref f = term(h, i);
			if (!free_in<node>(f, x)) continue;
			if (const cof_entry e = cof<node>(f, x); e.usable)
				h[i] = tbdd::build_bdd(e.p);
		}
		return h;
	}

	/// Disjuncts `E₁ … E_k` with `∃X.n ≡ ∃X.E₁ ∨ … ∨ ∃X.E_k`.
	std::optional<list> project(tref n) {
		if (!is_junction<node>(n)) return of(n);
		list out;
		// `∃X` distributes over `∨`: every member quantifies on its own.
		if (is_child<node>(n, tau::wff_or)) {
			for (tref m : members<node>(n)) {
				const std::optional<list> l = project(m);
				if (!l || !unite(out, *l)) return {};
			}
			return out;
		}
		// A kept chain needs its body whole.
		auto [cs, retired] = retirement<node>(n, X, c);
		if (!algebra || c.keep_functional)
			for (block& xs : retired) xs.clear();
		out.emplace_back();
		for (size_t j = 0; j < cs.size() && !out.empty(); ++j) {
			const std::optional<list> l = of(cs[j]);
			if (!l || !multiply(out, *l, retired[j])) return {};
		}
		return out;
	}
};

} // namespace fast_paths_detail

template <NodeType node>
std::optional<std::vector<trefs>> project_positives(tref phi, const block& X,
	ctx<node>& c)
{
	using tbdd = tau_term_bdd<node>;
	const method_kind k = method<node>(types_of<node>(X));
	fast_paths_detail::live_unions<node> u{ X, c, k == method_kind::finite
		|| k == method_kind::atomless, {}, {} };
	const auto live = u.project(phi);
	if (!live) return {};
	std::vector<trefs> out;
	out.reserve(live->size());
	for (const auto& h : *live) {
		trefs E;
		// An empty slot is `0 = 0`, which holds.
		for (size_t i = 0; i < h.size(); ++i)
			if (h[i] != tbdd::F) E.push_back(u.term(h, i));
		out.push_back(std::move(E));
	}
	return out;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__FAST_PATHS_TMPL_H__
