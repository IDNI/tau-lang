// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__HEURISTICS__SIMPLIFY_USING_EQUALITY_TMPL_H__
#define __IDNI__TAU__HEURISTICS__SIMPLIFY_USING_EQUALITY_TMPL_H__

#include <functional>
#include <queue>

#include "union_find_with_sets.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "simplify_using_equality"

namespace idni::tau_lang {

// Forward declaration: defined in normal_forms.tmpl.h, included after this file.
template <NodeType node>
result<tref> syntactic_atomic_formula_simplification(tref atomic_formula);

// ── Internal helpers ────────────────────────────────────────────────────────

// Number of nodes of term @p n, memoised in a tree cache (terms are interned).
template <NodeType node>
size_t simplify_using_equality_term_size(tref n) {
	using tau = tree<node>;
	using cache_t = subtree_unordered_map<node, size_t>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(n); it != cache.end()) return it->second;
	size_t size = 1;
	for (tref c : tau::get(n).children())
		size += simplify_using_equality_term_size<node>(c);
	return cache.emplace(n, size).first->second;
}

/// @internal
/// @brief Strict term ordering used to pick canonical union-find representatives.
///
/// Order: `0` < `1` < `ba_constant` < uninterpreted constant < input stream
/// variable < output stream variable < plain variable < everything else.
/// Ties inside a class are broken by `subtree_less`; compound terms are
/// ordered by node count first, so a representative never contains another
/// member of its class.
/// @tparam node Tree node type.
/// @param l Left term.
/// @param r Right term.
/// @return `true` if @p l strictly precedes @p r in this order.
///
/// @par Example
/// @code{.cpp}
/// // 0 precedes any variable (see the "0 < variable" case of
/// // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
/// tref atm    = get_nso_rr("x = 0.").value().main->get();
/// tref x_t    = tau::get(atm)[0].first();
/// tref zero_t = tau::get(atm)[0].second();
/// CHECK( simplify_using_equality_term_comp<node_t>(zero_t, x_t) == true );
/// CHECK( simplify_using_equality_term_comp<node_t>(x_t, zero_t) == false );
/// @endcode
/// @endinternal
// TODO: For variables, make lower time step < higher time step
template <NodeType node>
bool simplify_using_equality_term_comp(tref l, tref r) {
	using tau = tree<node>;
	if (tau::get(l).equals_0()) {
		if (!tau::get(r).equals_0()) return true;
		else return false;
	}
	if (tau::get(r).equals_0()) return false;
	if (tau::get(l).equals_1()) {
		if (!tau::get(r).equals_1()) return true;
		else return false;
	}
	if (tau::get(r).equals_1()) return false;
	DBG(assert(tau::get(l).has_child() && tau::get(r).has_child()));
	const tau& lc = tau::get(l)[0];
	const tau& rc = tau::get(r)[0];
	if (lc.is(tau::ba_constant)) {
		if (!rc.is(tau::ba_constant)) return true;
		else return tau::subtree_less(l, r);
	}
	if (rc.is(tau::ba_constant)) return false;
	if (lc.is(tau::variable)) {
		if (rc.is(tau::variable)) {
			if (lc[0].is(tau::uconst_name)) {
				if (!rc[0].is(tau::uconst_name))
					return true;
				else return tau::subtree_less(l, r);
			}
			if (rc[0].is(tau::uconst_name)) return false;
			if (lc.is_input_variable()) {
				if (!rc.is_input_variable())
					return true;
				else return tau::subtree_less(l, r);
			}
			if (rc.is_input_variable()) return false;
			if (lc.is_output_variable()) {
				if (!rc.is_output_variable())
					return true;
				else return tau::subtree_less(l, r);
			}
			if (rc.is_output_variable()) return false;
			return tau::subtree_less(l, r);
		} else return true;
	}
	if (rc.is(tau::variable)) return false;
	// Compound terms: the smaller one is the representative. The union-find
	// merges `x & y' = x` together with its negations, so `x' | y` and `x'`
	// share a class; picking by subtree_less (hash first) could make
	// `x' | y` represent its own subterm `x'`, and simplify_equation's
	// pre_order rewrite then descended into the replacement forever
	// (issue #130). With size first, a representative never contains
	// another member of its class and rewriting never grows a term.
	// TODO: also use free_vars count once constant time
	if (size_t sl = simplify_using_equality_term_size<node>(l),
		sr = simplify_using_equality_term_size<node>(r); sl != sr)
		return sl < sr;
	return tau::subtree_less(l, r);
}

/**
 * @internal
 * @brief Stable-sorts @p conjs in place so equality conjuncts come before
 * non-equality ones, and among equalities, equational assignments
 * (`variable = ...`) come before non-assignment equalities; the assignments
 * are then ordered so that one defining `x` precedes every assignment that
 * reads `x` (a dependency cycle keeps its input order).
 * @tparam node Tree node type.
 * @param conjs Conjuncts to sort in place.
 *
 * @par Example
 * @code{.cpp}
 * // "x != 0 && y = 0": the equality moves to the front (see the
 * // "equality precedes inequality" case of
 * // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
 * tref fm = get_nso_rr("x != 0 && y = 0.").value().main->get();
 * trefs conjs = get_cnf_wff_clauses<node_t>(fm);
 * simplify_using_equality_sort_atms<node_t>(conjs);
 * CHECK( tau::get(conjs[0]).child_is(tau::bf_eq) );
 * CHECK( !tau::get(conjs[1]).child_is(tau::bf_eq) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
void simplify_using_equality_sort_atms(auto& conjs) {
	using tau = tree<node>;
	auto eq_comp = [](tref l, tref r) {
		const tau& nl = tau::get(l);
		const tau& nr = tau::get(r);
		if (nl.child_is(tau::bf_eq)) {
			if (!nr.child_is(tau::bf_eq)) return true;
			if (is_equational_assignment<node>(l))
				return !is_equational_assignment<node>(r);
			return false;
		} else return false;
	};
	std::ranges::stable_sort(conjs, eq_comp);
	// The assignments now lead. Each is rewritten with the union-find as it
	// stands and registered afterwards, and nothing is visited twice, so
	// `x = t` has to come before every assignment whose other side reads
	// `x`; otherwise the reader keeps `x` symbolic and the chain never folds
	// (GitHub #120). A topological order on that dependency, stable on ties;
	// a cycle keeps its input order.
	size_t n_assign = 0;
	while (n_assign < conjs.size()
		&& is_equational_assignment<node>(conjs[n_assign])) ++n_assign;
	if (n_assign < 2) return;
	// `x = t` defines x and reads the variables of t. `x = y` links two
	// variables: it defines and reads both, so it follows whatever defines
	// either of them and precedes whatever reads either.
	std::vector<subtree_set<node>> defines(n_assign), reads(n_assign);
	for (size_t i = 0; i < n_assign; ++i) {
		const tau& eq = tau::get(conjs[i])[0];
		const bool both_vars = eq[0].child_is(tau::variable)
			&& eq[1].child_is(tau::variable);
		for (size_t side = 0; side < 2; ++side) {
			tref operand = eq[side].get();
			if (tau::get(operand).child_is(tau::variable)) {
				defines[i].insert(tau::get(operand).first());
				if (both_vars) reads[i].insert(tau::get(operand).first());
				continue;
			}
			for (tref v : tau::get(operand).select_all(is<node, tau::variable>))
				reads[i].insert(v);
		}
	}
	// j depends on i when j reads a variable i defines. The readers of each
	// variable are indexed once, so a definition meets only the assignments
	// that read what it defines, not every other assignment.
	subtree_map<node, std::vector<size_t>> readers_of;
	for (size_t j = 0; j < n_assign; ++j)
		for (tref v : reads[j]) readers_of[v].push_back(j);
	std::vector<size_t> indegree(n_assign, 0);
	std::vector<std::vector<size_t>> dependents(n_assign);
	// the last definition that listed j as a dependent, plus one: j reading
	// two variables i defines is still one edge
	std::vector<size_t> listed_by(n_assign, 0);
	for (size_t i = 0; i < n_assign; ++i)
		for (tref v : defines[i]) {
			auto it = readers_of.find(v);
			if (it == readers_of.end()) continue;
			for (size_t j : it->second) {
				if (i == j || listed_by[j] == i + 1) continue;
				listed_by[j] = i + 1;
				dependents[i].push_back(j);
				++indegree[j];
			}
		}
	std::vector<tref> ordered;
	ordered.reserve(n_assign);
	// Kahn's algorithm, always taking the lowest ready index so that
	// independent assignments keep their input order; a min-heap of the
	// ready indices gives that without scanning all assignments per pick.
	std::priority_queue<size_t, std::vector<size_t>, std::greater<size_t>>
		ready;
	for (size_t i = 0; i < n_assign; ++i)
		if (indegree[i] == 0) ready.push(i);
	std::vector<bool> placed(n_assign, false);
	while (ordered.size() < n_assign) {
		if (ready.empty()) {
			// A cycle among the remaining assignments: keep their order.
			for (size_t i = 0; i < n_assign; ++i)
				if (!placed[i]) ordered.push_back(conjs[i]);
			break;
		}
		const size_t pick = ready.top();
		ready.pop();
		placed[pick] = true;
		ordered.push_back(conjs[pick]);
		for (size_t j : dependents[pick])
			if (--indegree[j] == 0) ready.push(j);
	}
	for (size_t i = 0; i < n_assign; ++i) conjs[i] = ordered[i];
}

/**
 * @internal
 * @brief Reorients an equality/inequality atom so its `term_comp`-larger
 * side is on the left; non-equality atoms are returned unchanged.
 * @tparam node Tree node type.
 * @param atm Atomic formula to reorient.
 * @return The reoriented atom, or @p atm unchanged if it isn't `=`/`!=` or
 * is already correctly oriented.
 *
 * @par Example
 * @code{.cpp}
 * // "0 = x" is reoriented to "x = 0" (see the "reversed equality 0 = x is
 * // reoriented to x = 0" case of
 * // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
 * tref orig   = get_nso_rr("x = 0.").value().main->get();
 * tref x_t    = tau::get(orig)[0].first();
 * tref zero_t = tau::get(orig)[0].second();
 * tref rev    = tau::build_bf_eq(zero_t, x_t);
 * tref result = simplify_using_equality_direct_atm<node_t>(rev);
 * // tau::get(result).to_str() == "x = 0"
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref simplify_using_equality_direct_atm(tref atm) {
	using tau = tree<node>;
	const tau& c = tau::get(atm)[0];
	if (!c.is(tau::bf_eq) && !c.is(tau::bf_neq)) return atm;
	const size_t sym = c.get_type();
	tref c1 = tau::get(atm)[0].first();
	tref c2 = tau::get(atm)[0].second();
	if (simplify_using_equality_term_comp<node>(c1, c2))
		return tau::get(tau::wff, tau::get(sym, c2, c1));
	return atm;
}

// ── Public helpers ───────────────────────────────────────────────────────────

// Derived consequence terms for one registered `lhs = rhs` equality
// (negations and the and/or combinations merged into the union-find),
// cached per (lhs, rhs) pair by simplify_using_equality_add_raw_equality
// so they are built once. for_each_tref visits every held tref so the
// cache's entries can be kept alive by gc_expand_callbacks.
struct simplify_using_equality_cached_consequences {
	tref lhs_neg = nullptr;
	tref rhs_neg = nullptr;
	tref lhs_and_rhs_neg = nullptr;
	tref rhs_and_lhs_neg = nullptr;
	tref lhs_or_rhs_neg = nullptr;
	tref rhs_or_lhs_neg = nullptr;
	// helper for gc_expand_callbacks
	template <typename F>
	void for_each_tref(F&& f) const {
		f(lhs_neg); f(rhs_neg);
		f(lhs_and_rhs_neg); f(rhs_and_lhs_neg);
		f(lhs_or_rhs_neg); f(rhs_or_lhs_neg);
	}
};

/**
 * @internal
 * @brief Registers `lhs = rhs` (from @p eq) in @p uf, also merging the
 * derived negation/conjunction/disjunction consequences (`!lhs~!rhs`,
 * `lhs&&!rhs~0`, `lhs||!rhs~1`, and their mirror images).
 * @tparam node Tree node type.
 * @param uf Union-find to register the equality (and consequences) in.
 * @param eq The equality atom to add (`T`/`F` are accepted as trivial cases).
 * @return `false` if @p eq is `F` or a syntactic contradiction is detected
 * (`lhs` and `!lhs` become connected, or `0` and `1` do); `true` otherwise.
 * The derived terms are cached per (lhs, rhs) pair in a tree cache.
 *
 * @par Example
 * @code{.cpp}
 * // x = 0 then x = 1 is a contradiction (see the case of that name in the
 * // simplify_using_equality_add_raw_equality suite of
 * // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
 * auto uf = union_find_with_sets<
 *     decltype(simplify_using_equality_term_comp<node_t>), node_t>(
 *         simplify_using_equality_term_comp<node_t>);
 * tref eq0 = get_nso_rr("x = 0.").value().main->get();
 * tref eq1 = get_nso_rr("x = 1.").value().main->get();
 * CHECK( simplify_using_equality_add_raw_equality<node_t>(uf, eq0) == true );
 * CHECK( simplify_using_equality_add_raw_equality<node_t>(uf, eq1) == false );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool simplify_using_equality_add_raw_equality(auto& uf, tref eq) {
	using tau = tree<node>;
	if (tau::get(eq).equals_T()) return true;
	if (tau::get(eq).equals_F()) return false;
	tref lhs = tau::trim2(eq);
	tref rhs = tau::get(tau::trim(eq)).child(1);
	size_t type_id = find_ba_type<node>(eq);
	static auto& cache = tau::template create_cache<std::map<
		std::pair<tref, tref>,
		simplify_using_equality_cached_consequences>>();
	auto key = std::make_pair(lhs, rhs);
	auto it = cache.find(key);
	if (it == cache.end()) {
		simplify_using_equality_cached_consequences derived;
		derived.lhs_neg = push_negation_in<node, false>(build_bf_neg<node>(lhs));
		derived.rhs_neg = push_negation_in<node, false>(build_bf_neg<node>(rhs));
		derived.lhs_and_rhs_neg = build_bf_and<node>(lhs, derived.rhs_neg);
		derived.rhs_and_lhs_neg = build_bf_and<node>(rhs, derived.lhs_neg);
		derived.lhs_or_rhs_neg = build_bf_or<node>(lhs, derived.rhs_neg);
		derived.rhs_or_lhs_neg = build_bf_or<node>(rhs, derived.lhs_neg);
		it = cache.emplace(key, derived).first;
	}
	const auto& derived = it->second;
	uf.merge(lhs, rhs);
	uf.merge(derived.lhs_neg, derived.rhs_neg);
	uf.merge(derived.lhs_and_rhs_neg, _0<node>(type_id));
	uf.merge(derived.rhs_and_lhs_neg, _0<node>(type_id));
	uf.merge(derived.lhs_or_rhs_neg, _1<node>(type_id));
	uf.merge(derived.rhs_or_lhs_neg, _1<node>(type_id));
	return !uf.connected(lhs, derived.lhs_neg)
		&& !uf.connected(rhs, derived.rhs_neg)
		&& !uf.connected(_0<node>(type_id), _1<node>(type_id));
}

/**
 * @internal
 * @brief Registers @p eq in @p uf, decomposing `f = 0` via DNF first so each
 * disjunct of `f` gets connected to `0` individually; any other equality is
 * registered as is.
 * @tparam node Tree node type.
 * @param uf Union-find to register the equality (and derived facts) in.
 * @param eq The equality atom to add.
 * @return `false` if a contradiction is detected in any decomposed part;
 * `true` otherwise.
 *
 * @par Example
 * @code{.cpp}
 * // "x|y = 0" decomposes: x and y are each individually connected to 0
 * // (see the "x|y = 0 decomposes" case of
 * // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
 * auto uf = union_find_with_sets<
 *     decltype(simplify_using_equality_term_comp<node_t>), node_t>(
 *         simplify_using_equality_term_comp<node_t>);
 * tref eq = get_nso_rr("x|y = 0.").value().main->get();
 * tref eq_x = get_nso_rr("x = 0.").value().main->get();
 * tref x_t = tau::get(eq_x)[0].first();
 * tref zero_t = tau::get(eq_x)[0].second();
 * CHECK( simplify_using_equality_add_equality<node_t>(uf, eq) == true );
 * CHECK( uf.connected(x_t, zero_t) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool simplify_using_equality_add_equality(auto& uf, tref eq) {
	using tau = tree<node>;
	// A named point of a dense order (`{c}:qlt`) is one rational that is
	// not known, so it may be any other constant: an equation with one
	// joins no class, whose distinct constants would refute it.
	for (tref k : tau::get(eq).select_all(is<node, tau::ba_constant>))
		if (size_t ty = tau::get(k).get_ba_type();
			pack_type_is_non_aba_omcat<node>(ty))
			if (auto names = pack_constant_names<node>(ty, k);
				names && !names->empty()) return true;
	if (const tau& c = tau::get(eq)[0]; c[1].equals_0()) {
		tref func = push_negation_in<node, false>(c.first());
		bool valid = true;
		for (tref disj : get_dnf_bf_clauses<node>(func))
			valid = valid && simplify_using_equality_add_raw_equality<node>(uf,
				tau::build_bf_eq_0(disj));
		return valid;
	} else return simplify_using_equality_add_raw_equality<node>(uf, eq);
}

/**
 * @internal
 * @brief Rewrites sub-terms of @p eq with their union-find canonical
 * representatives from @p uf, leaving @p eq unchanged where no rewrite
 * applies. A sub-term whose variables are all input-stream variables is kept
 * as is.
 * @tparam node Tree node type.
 * @param uf Union-find holding previously-registered equalities.
 * @param eq Equation to rewrite.
 * @return The rewritten equation (or @p eq itself if `T`/`F`, or if no
 * known equality applies).
 *
 * @par Example
 * @code{.cpp}
 * // x = 0 is known; simplifying "x = y" replaces x by 0 (see the "term
 * // known equal to 0 is replaced" case of
 * // tests/integration/test_integration-heuristics-simplify_using_equality.cpp).
 * auto uf = union_find_with_sets<
 *     decltype(simplify_using_equality_term_comp<node_t>), node_t>(
 *         simplify_using_equality_term_comp<node_t>);
 * tref eq_x0 = get_nso_rr("x = 0.").value().main->get();
 * simplify_using_equality_add_raw_equality<node_t>(uf, eq_x0);
 * tref eq_xy = get_nso_rr("x = y.").value().main->get();
 * tref res = simplify_using_equality_simplify_equation<node_t>(uf, eq_xy);
 * CHECK( tau::get(res) != tau::get(eq_xy) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref simplify_using_equality_simplify_equation(auto& uf, tref eq) {
	using tau = tree<node>;
	if (tau::get(eq).equals_T() || tau::get(eq).equals_F()) return eq;
	auto uf_find = [&uf](tref n) {
		if (uf.contains(n)) {
			bool all_inputs = false;
			auto input_vars = [&all_inputs](tref cur) {
				if (tau::get(cur).is(tau::variable)) {
					if (tau::get(cur).is_input_variable()) {
						all_inputs = true;
						return true;
					}
					all_inputs = false;
					return false;
				}
				return true;
			};
			// Skip io_var subtrees: the time-offset inside io_var (e.g. the 't'
			// in i1[t]) is a plain 'variable' node that is not an input stream,
			// so visiting it would incorrectly set all_inputs = false.
			auto skip_io_var = [](tref cur) {
				return !tau::get(cur).is(tau::io_var);
			};
			pre_order<node>(n).search_unique(input_vars, skip_io_var, identity);
			return all_inputs ? n : uf.find(n);
		}
		return n;
	};
	// Memoized: a Boole-decomposed term is a DAG whose shared cofactors are
	// exponentially larger as a tree, and uf_find answers the same for a
	// node wherever it occurs (find only path-compresses).
	tref simp_eq = pre_order<node>(eq).apply_unique(uf_find);
	if (tau::get(simp_eq) != tau::get(eq))
		return simp_eq;
	else return eq;
}

/**
 * @internal
 * @brief The equality classes of simplify_using_equality, with one scope per
 * disjunct that is opened by push() and undone by pop().
 *
 * Each disjunct of a `wff_or` sees the equalities of its enclosing scopes
 * and adds its own, which must not reach its siblings. Copying a whole
 * union-find for each disjunct costs the size of the inherited classes per
 * disjunct; here only the parent links a scope writes are logged, and pop()
 * restores them. find, merge and connected pick the same representative as
 * union_find_with_sets with simplify_using_equality_term_comp: the lesser root
 * by term_comp, no merge of roots that compare equal. Only non-roots have a
 * parent entry, since the simplifier never lists a class.
 * @tparam node Tree node type.
 * @endinternal
 */
template <NodeType node>
class simplify_using_equality_scoped_classes {
	subtree_unordered_map<node, tref> parent;
	// (element, previous parent or nullptr when it had none), in write order
	std::vector<std::pair<tref, tref>> undo;
	// undo.size() when each open scope was pushed
	std::vector<size_t> checkpoints;

	void set_parent(tref x, tref p) {
		auto [it, inserted] = parent.try_emplace(x, p);
		// The outermost scope is never popped, so it needs no log.
		if (!checkpoints.empty())
			undo.emplace_back(x, inserted ? nullptr : it->second);
		it->second = p;
	}

public:
	/// The number of open scopes above the outermost one.
	size_t depth() const { return checkpoints.size(); }
	void push() { checkpoints.push_back(undo.size()); }
	/// Undoes every parent link written since the matching push().
	void pop() {
		DBG(assert(!checkpoints.empty());)
		while (undo.size() > checkpoints.back()) {
			auto [x, prev] = undo.back();
			if (prev) parent.find(x)->second = prev;
			else parent.erase(x);
			undo.pop_back();
		}
		checkpoints.pop_back();
	}

	bool contains(tref x) const { return parent.contains(x); }
	tref find(tref x) {
		tref root = x;
		for (auto it = parent.find(root); it != parent.end();
			it = parent.find(root)) root = it->second;
		// Path compression is a write too: logged like a merge, so a
		// popped scope leaves the links of its parent scope as they were.
		while (!tree<node>::subtree_equals(x, root)) {
			tref next = parent.find(x)->second;
			if (!tree<node>::subtree_equals(next, root))
				set_parent(x, root);
			x = next;
		}
		return root;
	}
	bool connected(tref x, tref y) {
		return tree<node>::subtree_equals(find(x), find(y));
	}
	void merge(tref x, tref y) {
		x = find(x);
		y = find(y);
		if (tree<node>::subtree_equals(x, y)) return;
		if (simplify_using_equality_term_comp<node>(x, y)) set_parent(y, x);
		else if (simplify_using_equality_term_comp<node>(y, x))
			set_parent(x, y);
		// Roots that compare equal are not merged, as in
		// union_find_with_sets.
	}
};

// ── Main entry point ─────────────────────────────────────────────────────────

/** @internal @copydoc simplify_using_equality @endinternal */
template <NodeType node>
result<tref> simplify_using_equality(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	fm = to_nnf<node>(fm);
	if (tau::get(fm).equals_T() || tau::get(fm).equals_F())
		return r.with_value(fm);
	LOG_TRACE << "simplify_using_equality/fm: " << LOG_FM(fm);
	// One scope per disjunct: entering a disjunct opens a scope, leaving it
	// undoes what the scope wrote, so a disjunct costs what it adds, not a
	// copy of the classes it inherits.
	simplify_using_equality_scoped_classes<node> uf;
	subtree_unordered_set<node> mark;
	bool uf_stack_imbalance = false;
	bool simplification_failed = false;
	auto f = [&](tref n, tref parent) {
		if (simplification_failed || !is<node>(n, tau::wff)) return n;
		const tau& cn = tau::get(n)[0];
		if (parent != nullptr && is<node>(parent, tau::wff_or)) {
			if (!cn.is(tau::wff_or))
				uf.push();
			else mark.insert(parent);
		}
		if (cn.is(tau::bf_eq)) {
			auto simplified = r.merge_take(
				syntactic_atomic_formula_simplification<node>(n));
			if (!simplified) return simplification_failed = true, n;
			n = *simplified;
			n = simplify_using_equality_direct_atm<node>(n);
			tref s = simplify_using_equality_simplify_equation<node>(uf, n);
			// Union-find substitution rewrites operands in place, so the
			// left/right slot each keeps is whatever direct_atm decided
			// for the PRE-substitution operands above -- stale once a
			// substituted operand's term_comp category differs from what
			// it replaced (e.g. an output variable's slot now holding its
			// input-variable representative). Re-orient against the
			// operands actually present in s.
			s = simplify_using_equality_direct_atm<node>(s);
			if (!is_child<node>(s, tau::bf_eq)) return s;
			if (simplify_using_equality_add_equality<node>(uf, s)) return s;
			else return _F<node>();
		} else if (is_atomic_fm<node>(n)) {
			auto simplified = r.merge_take(
				syntactic_atomic_formula_simplification<node>(n));
			if (!simplified) return simplification_failed = true, n;
			n = *simplified;
			n = simplify_using_equality_direct_atm<node>(n);
			n = simplify_using_equality_simplify_equation<node>(uf, n);
			return simplify_using_equality_direct_atm<node>(n);
		} else if (cn.is(tau::wff_and)) {
			if (mark.contains(n)) return n;
			trefs conjs = get_cnf_wff_clauses<node>(n);
			simplify_using_equality_sort_atms<node>(conjs);
			n = conjs[0];
			for (size_t i = 1; i < conjs.size(); ++i) {
				n = tau::build_wff_and(n, conjs[i]);
				mark.insert(n);
			}
			return n;
		} else return n;
	};
	auto up = [&](tref n, tref parent) {
		// After a failure `f` stops pushing scopes, so the pops of the
		// rest of the traversal would find nothing to pop. The result is
		// dropped and the stack is not looked at again, so leave it be.
		if (simplification_failed) return n;
		if (!is<node>(n, tau::wff)) return n;
		if (parent != nullptr && is<node>(parent, tau::wff_or)) {
			auto pop_scope = [&]() {
				if (uf.depth() == 0) {
					uf_stack_imbalance = true;
					r.error(code::internal_error,
						"UF scope stack underflow in "
						"simplify_using_equality");
					return;
				}
				uf.pop();
			};
			if (!is_child<node>(n, tau::wff_or)) {
				if (auto it = mark.find(parent); it != mark.end())
					mark.erase(it);
				else pop_scope();
			} else {
				if (auto it = mark.find(parent); it == mark.end())
					pop_scope();
				else mark.erase(it);
			}
		}
		return n;
	};
	auto visit = [](tref n) {
		if (is_quantifier<node>(n)) return false;
		if (is_temporal_quantifier<node>(n)) return false;
		if (!is_formula<node>(n)) return false;
		// `f` models three shapes: a conjunction, whose conjuncts are
		// facts of the current scope; a disjunction, which opens a new
		// scope; and an atomic formula. A sub-formula of anything else
		// is not a fact of the enclosing scope, so descending into one
		// would register its equalities in the wrong scope -- an
		// implication's antecedent would become an assertion, silently
		// rewriting and dropping the sibling conjuncts (issue #69).
		// `to_nnf` above is what normally rules these out; declining
		// here keeps a gap in it costing precision, not soundness.
		if (is<node>(n, tau::wff) && tau::get(n).has_child())
			switch (tau::get(n)[0].value.nt) {
			case tau::wff_imply:
			case tau::wff_rimply:
			case tau::wff_equiv:
			case tau::wff_xor:
			case tau::wff_conditional: return false;
			default: break;
			}
		return true;
	};
	fm = pre_order<node>(fm).apply(f, visit, up);
	if (simplification_failed) return r;
	if (uf_stack_imbalance || uf.depth() != 0)
		return r.with_error(code::internal_error,
			"simplify_using_equality: union-find stack imbalance",
			{{label::size, uf.depth() + 1}});
	DBG(assert(uf.depth() == 0);)
	LOG_DEBUG << "Atoms rewritten to their union-find representatives, "
		<< "one scope per disjunct: " << LOG_FM(fm);
	LOG_TRACE << "simplify_using_equality/fm: " << LOG_FM(fm);
	return r.with_value(fm);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HEURISTICS__SIMPLIFY_USING_EQUALITY_TMPL_H__
