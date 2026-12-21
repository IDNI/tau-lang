// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_tree_substitute.tmpl.h
 * @brief `tree<node>::substitute` and its two helpers, `bound_vars` and
 * `rename_apart`. Included by tau_tree.tmpl.h; tau_tree.h says what each one
 * means, the comments here say how it is built.
 *
 * Substitution is a tree operation, and a `BDD_ID` is one node kind it knows
 * about: a BDD-backed term keeps its variables in the BDD store rather than
 * as tree nodes, so the walk reaches them through
 * `tau_term_bdd_handle<node>`, as `get_free_vars`
 * (tau_tree_extractors.tmpl.h) and `find_biggest_var_id`
 * (tau_tree_builders.tmpl.h) do.
 */

#ifndef __IDNI__TAU__TAU_TREE_SUBSTITUTE_TMPL_H__
#define __IDNI__TAU__TAU_TREE_SUBSTITUTE_TMPL_H__

#include <algorithm>
#include <cctype>
#include <ranges>
#include <stdexcept>
#include <string>

namespace idni::tau_lang {

/** @internal @copydoc tree::bound_vars(tref) @endinternal */
template<NodeType node>
trefs tree<node>::bound_vars(tref t) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using handle = tau_term_bdd_handle<node>;
	subtree_set<node> vs;
	auto in_leaf = [&vs](typename tbdd::ref x, bool is_leaf) {
		if (is_leaf) for (tref v : bound_vars(tbdd::get_var_term(x)))
			vs.insert(v);
		return true;
	};
	auto f = [&](tref m) {
		if (is_logical_or_functional_quant<node>(m))
			vs.insert(tau::trim_right_sibling(tau::get(m).first()));
		else if (tau::get(m).is(tau::BDD_ID))
			tbdd::visit_nodes(handle::convert_to_handle(m).get(),
				in_leaf);
		return true;
	};
	pre_order<node>(t).visit_unique(f);
	return trefs(vs.begin(), vs.end());
}

/** @internal @copydoc tree::rename_apart(tref, tref) @endinternal */
template<NodeType node>
tref tree<node>::rename_apart(tref n, tref t) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using handle = tau_term_bdd_handle<node>;
	const trefs bound = bound_vars(t);
	if (bound.empty()) return t;
	const int_t base = std::max(find_biggest_var_id<node>(n),
		find_biggest_var_id<node>(t));
	subtree_map<node, tref> changes;
	for (tref v : bound) {
		const std::string name = get_var_name<node>(v);
		if (name.empty() || !std::ranges::all_of(name,
			[](unsigned char c) { return std::isdigit(c) != 0; }))
			continue;
		int_t id;
		try { id = static_cast<int_t>(std::stoll(name)); }
		catch (const std::out_of_range&) { continue; }
		changes.emplace(v, tau::build_variable(std::to_string(id + base),
			tau::get(v).get_ba_type()));
	}
	if (changes.empty()) return t;
	// `rewriter::replace`, entering the leaves of every BDD-backed term as
	// well: `map_leaves` builds a changed leaf again through `build_bdd`.
	// The lambda takes itself as its first argument, not as an explicit
	// object parameter (`this const auto& self`), which gcc 13 lacks.
	auto rename = [&changes](const auto& self, tref u) -> tref {
		auto f = [&](tref m) -> tref {
			if (const tref r = get_cached<node>(m, changes); r != m)
				return r;
			if (!handle::is_bdd_backed(m)) return m;
			auto leaf = [&self](tref l) { return self(self, l); };
			return handle::convert_to_tau_node_or_term(handle(
				tbdd::map_leaves(handle::convert_to_handle(m).get(),
					leaf)), find_ba_type<node>(m));
		};
		return pre_order<node>(u).apply_unique_until_change(f);
	};
	return rename(rename, t);
}

/** @internal @copydoc tree::prepare(substitution&, tref, tref, tref) @endinternal */
template<NodeType node>
void tree<node>::prepare(substitution& s, tref formula, tref key, tref value)
{
	using tau = tree<node>;
	tref k = tau::trim_right_sibling(key);
	// A BDD-backed replacement stays its BDD, renamed apart inside its
	// leaves; the walk spells it where an occurrence sits in the tree.
	tref w = tau::trim_right_sibling(value);
	DBG(assert(k != nullptr && w != nullptr);)
	w = rename_apart(formula, w);
	// The key is matched exactly as given. Either spelling of a variable
	// key, bare or in its `bf` wrapper, names the variable the occurrence
	// guard and the compose need.
	tref var = nullptr;
	if (const tau& t = tau::get(k); t.is(tau::variable)) var = k;
	else if (t.is(tau::bf) && t.first() != nullptr
		&& tau::get(t.first()).is(tau::variable))
		var = tau::trim_right_sibling(t.first());
	if (var == nullptr) s.keys_are_variables = false;
	else s.by_variable.emplace_back(var, w);
	s.key_types.set(static_cast<size_t>(tau::get(k).get_type()));
	s.changes.emplace(k, w);
}

/** @internal @copydoc tree::finish(substitution&) @endinternal */
template<NodeType node>
void tree<node>::finish(substitution& s) {
	using tau = tree<node>;
	// The guard searches the key variables, so they are put in order once
	// here; one key is already in it. Duplicates are left as they are,
	// two keys naming one variable being two pairs the compose is entitled
	// to see.
	if (s.by_variable.size() > 1)
		std::ranges::sort(s.by_variable,
			[](tref a, tref b) { return tau::subtree_less(a, b); },
			&std::pair<tref, tref>::first);
#ifdef DEBUG
	subtree_set<node> free_in_with;
	for (const auto& [k, w] : s.changes) {
		const trefs& fv = tau_lang::get_free_vars<node>(w);
		free_in_with.insert(fv.begin(), fv.end());
	}
	s.free_in_with.assign(free_in_with.begin(), free_in_with.end());
#endif
}

/** @internal @copydoc tree::substitute(tref, tref, const argument_hook&, const descent_guard&, const hook_target&) const @endinternal */
template<NodeType node>
tref tree<node>::substitute(tref that, tref with,
	const argument_hook& on_argument, const descent_guard& descend,
	const hook_target& hooked) const
{
	using tau = tree<node>;
	const tref formula = this->get();
	DBG(assert(formula != nullptr && that != nullptr && with != nullptr);)
	// One pair, prepared straight into the substitution: the map the other
	// overload takes would be built only to be read back.
	substitution s;
	if (descend) s.descend = &descend;
	if (hooked) s.hooked = &hooked;
	prepare(s, formula, that, with);
	finish(s);
	return tau::substitute(formula, s, on_argument);
}

/** @internal @copydoc tree::substitute(const subtree_map<node, tref>&, const argument_hook&, const descent_guard&, const hook_target&) const @endinternal */
template<NodeType node>
tref tree<node>::substitute(const subtree_map<node, tref>& changes,
	const argument_hook& on_argument, const descent_guard& descend,
	const hook_target& hooked) const
{
	using tau = tree<node>;
	const tref formula = this->get();
	DBG(assert(formula != nullptr);)
	if (changes.empty()) return formula;
	substitution s = prepare(formula, changes);
	if (descend) s.descend = &descend;
	if (hooked) s.hooked = &hooked;
	return tau::substitute(formula, s, on_argument);
}

/** @internal @copydoc tree::prepare(tref, const subtree_map<node, tref>&) @endinternal */
template<NodeType node>
tree<node>::substitution tree<node>::prepare(tref formula,
	const subtree_map<node, tref>& changes)
{
	DBG(assert(formula != nullptr);)
	substitution s;
	for (const auto& [key, value] : changes)
		prepare(s, formula, key, value);
	finish(s);
	return s;
}

/** @internal @copydoc tree::substitute(tref, const substitution&, const argument_hook&, bool) @endinternal */
template<NodeType node>
tref tree<node>::substitute(tref formula, const substitution& s,
	const argument_hook& on_argument, bool hook_root)
{
	using tau   = tree<node>;
	using tbdd  = tau_term_bdd<node>;
	using handle = tau_term_bdd_handle<node>;
	// The occurrence guard: a `wff` or `bf` node is entered only if a key
	// variable may be free in it, so a node none of them reaches comes back
	// as the same tref and a key rebound below it is left alone. When some
	// key is not a variable there is no such test and every node is
	// entered.
	// Both sides are sorted and deduplicated, so the intersection is found
	// by searching each element of the shorter one in the longer: a clause
	// whose row holds two variables costs two searches against sixty-four
	// keys, not sixty-four. The comparator is a lambda because
	// `tau::subtree_less` passed by name reaches the search as a function
	// pointer and never inlines.
	auto holds_key = [&s](const trefs& fv) {
		if (fv.empty()) return false;
		auto less = [](tref a, tref b) {
			return tau::subtree_less(a, b); };
		// The key variables are the `.first` of the pairs, in the same
		// order the row is in, so either side can be the one searched.
		if (s.by_variable.size() < fv.size()) {
			for (const auto& [v, w] : s.by_variable)
				if (std::binary_search(fv.begin(), fv.end(), v,
					less)) return true;
			return false;
		}
		for (tref v : fv)
			if (std::ranges::binary_search(s.by_variable, v, less,
				&std::pair<tref, tref>::first)) return true;
		return false;
	};
	// The connective a `wff`/`bf` wrapper stands for, or null when it wraps
	// anything else. `get_free_vars` answers a chain of one connective from
	// its top: the top and every clause under it get an answer of their own,
	// the links between them are taken apart and get none.
	auto wrapped_connective = [](const tau& t) -> tref {
		const tref c = t.first();
		if (c == nullptr || tau::get(c).has_right_sibling())
			return nullptr;
		const tau& ct = tau::get(c);
		return ct.is(tau::wff_and) || ct.is(tau::wff_or)
			|| ct.is(tau::bf_and) || ct.is(tau::bf_or) ? c : nullptr;
	};
	auto visit_subtree = [&](tref n, tref parent) {
		// The caller's guard, where there is one, decides first: what
		// it turns away is left as it stands, the occurrences under it
		// included.
		if (s.descend != nullptr && !(*s.descend)(n)) return false;
		if (!s.keys_are_variables) return true;
		const tau& t = tau::get(n);
		if (!t.is(tau::wff) && !t.is(tau::bf)) return true;
		const tref c = wrapped_connective(t);
		// The root of this walk, and every node that is not a chain
		// link, are asked outright. Each of them owns its answer, and
		// the root's is what fills in the answers below it: from any
		// node it is asked at, the walk answers every owner it reaches
		// and stops only where one is answered already.
		if (parent == nullptr || c == nullptr)
			return holds_key(tau_lang::get_free_vars<node>(n));
		// A wrapper of the very connective it stands under is a link of
		// that connective's chain, which its shape says outright: the
		// chain's answer is kept at its top and a link has none, so
		// there is nothing here to look up.
		if (tau::get(c).get_type() == tau::get(parent).get_type())
			return true;
		// A link with a negation or a temporal operator above it is not
		// told apart by the parent, which is then not the connective,
		// and neither is a wrapper of another connective than the one
		// above it, which is a chain top and owns an answer. A cached
		// answer, where there is one, decides; no answer means a link,
		// which is ENTERED rather than asked: asking would walk the
		// whole subtree below the link and keep an answer for it, at
		// every link of the chain, which costs a k-clause chain k walks
		// and k answers of k variables each. Its clauses do own answers,
		// so nothing below is entered that asking would have pruned.
		const trefs* fv = cached_free_vars<node>(n);
		return fv == nullptr || holds_key(*fv);
	};
	// The compose list, built at the first BDD-backed node a walk meets and
	// reused by every later one: a formula with no backed node in it must
	// not pay for a BDD it never composes. A BDD-backed replacement is its
	// own BDD, a plain one is built.
	auto compose_list = [&s]() -> const typename tbdd::subs_t& {
		if (!s.compose_prepared) {
			for (const auto& [v, w] : s.by_variable)
				s.compose_subs.emplace_back(v, handle::is_bdd_backed(w)
					? handle::convert_to_handle(w).get()
					: tbdd::build_bdd(w));
			// The order a compose descends in, sorted once here
			// instead of at every node.
			std::sort(s.compose_subs.begin(), s.compose_subs.end(),
				[](const auto& a, const auto& b) {
					return tbdd::less_then(a.first,
						b.first); });
			s.compose_prepared = true;
		}
		return s.compose_subs;
	};
	// One key takes the single-pair compose, which is the shape the
	// module's calls have and the one that routes a constant replacement
	// through the cofactor.
	auto compose = [](typename tbdd::ref x,
		const typename tbdd::subs_t& subs)
	{
		if (subs.size() == 1) return tbdd::bdd_compose(x,
			subs.front().first, subs.front().second);
		return subs.empty() ? x : tbdd::bdd_compose(x, subs);
	};
	// What an occurrence in the tree receives: a plain replacement as it
	// is, a BDD-backed one spelled at its first such occurrence, the
	// spelling then reused.
	auto in_tree = [&s](tref w) -> tref {
		if (!handle::is_bdd_backed(w)) return w;
		auto it = s.spellings.find(w);
		if (it == s.spellings.end()) it = s.spellings.emplace(w,
			handle::convert_to_tau_terms(w)).first;
		return it->second;
	};
	// A reference argument or a named node is rewritten whole by a walk of
	// its own, which leaves its root to this step, and passed through the
	// hook once per substitution: a node the walk changes never enters the
	// traversal's cache, so the memo is what spares a shared one.
	auto rewrite_whole = [&](tref a) -> tref {
		auto it = s.hook_memo.find(a);
		if (it == s.hook_memo.end()) {
			tref r = tau::substitute(a, s, on_argument, false);
			if (r != a) r = on_argument(r);
			it = s.hook_memo.emplace(a, r).first;
		}
		return it->second;
	};
	auto f = [&](tref n) -> tref {
		const tau& t = tau::get(n);
		// An occurrence, compared by content. The walk stops here, so
		// nothing inside a replacement is rewritten again. Only a node
		// whose type some key has is looked up at all: the comparison
		// is by content and content includes the type, so no other node
		// can match, and most of what a walk meets -- wrappers,
		// connectives, names, constants -- is of no key's type.
		if (s.key_types.test(static_cast<size_t>(t.get_type())))
			if (const tref r = get_cached<node>(n, s.changes);
				r != n) return in_tree(r);
		// A named node is finished here, so its parent is rebuilt
		// around the hook's result.
		if (s.hooked != nullptr && (hook_root || n != formula)
			&& (*s.hooked)(n))
		{
			const tref a = tau::trim_right_sibling(n);
			const tref r = rewrite_whole(a);
			return r == a ? n : r;
		}
		// A BDD-backed term holds its variables in the BDD store, not
		// as tree nodes. Its leaves are rewritten first, on the
		// original leaves, so a key inside a replacement is not
		// substituted again; then one compose removes the keys that
		// are decision variables. Most terms hold no key in a leaf,
		// which the cached leaf variables tell without a walk.
		if (handle::is_bdd_backed(n)) {
			const typename tbdd::ref x =
				handle::convert_to_handle(n).get();
			DBG(assert(tbdd::is_ordered(x));)
			auto leaf = [&](tref l) {
				return tau::substitute(l, s, on_argument);
			};
			const typename tbdd::ref mapped = !s.keys_are_variables
				|| holds_key(handle::get_free_leaf_vars(x.b))
				? tbdd::map_leaves(x, leaf) : x;
			const typename tbdd::ref r = compose(mapped,
				compose_list());
#ifdef DEBUG
			// The compose with each backed replacement's own BDD is
			// the compose with its spelling built again (small terms).
			constexpr size_t small = 64;
			auto is_small = [](tref w) {
				return !handle::is_bdd_backed(w) || tbdd::node_count(
					handle::convert_to_handle(w).get()) <= small;
			};
			if (tbdd::node_count(mapped) <= small
				&& std::ranges::all_of(s.by_variable, is_small,
					&std::pair<tref, tref>::second))
			{
				typename tbdd::subs_t spelled;
				for (const auto& [v, w] : s.by_variable)
					spelled.emplace_back(v, tbdd::build_bdd(
						handle::is_bdd_backed(w)
						? handle::convert_to_tau_terms(w) : w));
				std::sort(spelled.begin(), spelled.end(),
					[](const auto& a, const auto& b) {
						return tbdd::less_then(a.first,
							b.first); });
				assert(compose(mapped, spelled) == r);
			}
#endif
			if (r == x) return n;
			return handle::convert_to_tau_node_or_term(handle(r),
				find_ba_type<node>(n));
		}
		// A reference nested inside the argument is finished by the
		// argument's own walk first.
		if (t.is(tau::ref_arg)) {
			const tref a = tau::trim_right_sibling(t.first());
			const tref r = rewrite_whole(a);
			if (r == a) return n;
			return tau::get(t.value, r);
		}
		// A binder is where capture would happen. The replacements are
		// renamed apart and their free variables are free at the site,
		// so it cannot; Debug checks it, and only under the occurrence
		// guard, since without it subtrees holding no occurrence are
		// entered too.
		DBG(if (s.keys_are_variables
			&& is_logical_or_functional_quant<node>(n))
			assert(!std::binary_search(s.free_in_with.begin(),
				s.free_in_with.end(),
				tau::trim_right_sibling(t.first()),
				tau::subtree_less));)
		return n;
	};
	return pre_order<node>(formula).apply_unique_until_change(f,
		visit_subtree);
}

// --- the free functions -----------------------------------------------------------

template <NodeType node>
tref substitute(tref formula, tref that, tref with,
	const typename tree<node>::argument_hook& on_argument,
	const typename tree<node>::descent_guard& descend,
	const typename tree<node>::hook_target& hooked)
{
	return tree<node>::get(formula).substitute(that, with, on_argument,
		descend, hooked);
}

template <NodeType node>
tref substitute(tref formula, const subtree_map<node, tref>& changes,
	const typename tree<node>::argument_hook& on_argument,
	const typename tree<node>::descent_guard& descend,
	const typename tree<node>::hook_target& hooked)
{
	return tree<node>::get(formula).substitute(changes, on_argument,
		descend, hooked);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_SUBSTITUTE_TMPL_H__
