// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_BUILDERS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_BUILDERS_TMPL_H__

#include <algorithm>
#include <charconv>
#include <map>
#include <numeric>
#include <set>

#include "arithmetic_width.h"
#include "tau_tree.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "builders"

namespace idni::tau_lang {

/// Whether @p s is a bound variable's name: purely numeric
/// (canonize_quantifier_ids gives it); every other variable carries its source
/// name.
inline bool is_bound_var_name(const std::string& s) {
	if (s.empty()) return false;
	for (const char c : s)
		if (!std::isdigit(static_cast<unsigned char>(c))) return false;
	return true;
}

/// The id of the bound variable named @p s, or nullopt when @p s is not a
/// bound variable's name. An id too big for int_t saturates to the int_t
/// maximum.
inline std::optional<int_t> bound_var_id(const std::string& s) {
	if (!is_bound_var_name(s)) return std::nullopt;
	return parse_whole_integer<int_t>(s).value_or(
		std::numeric_limits<int_t>::max());
}

/** @internal @copydoc canonize_quantifier_ids @endinternal */
template<NodeType node>
tref canonize_quantifier_ids(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "canonize_quantifier_ids/fm: " << LOG_FM(fm);
	// The quantifier id is the maximal quantifier depth below the current
	// quantifier + 1, raised where a free variable has that number (below).
	// Going down fm, replace found bound variables with corresponding
	// quantifier id variable
	// Formula binders (wff_all/wff_ex) and functional quantifiers
	// (bf_fall/bf_fex) share ONE id space and ONE depth count, so an outer
	// binder's id is strictly greater than the id of any binder below it,
	// whatever the two kinds are. That strict decrease along a path is what
	// makes substitution into a bound scope capture-safe, and it is why the
	// numbering may never restart inside a term.
	// The binder height of a subtree depends on its content alone, so it is
	// measured once per distinct subtree: a Boole-decomposed term is a DAG
	// whose shared cofactors are exponentially larger as a tree.
	subtree_unordered_map<node, size_t> height;
	auto measure = [&height](tref n) {
		size_t h = 0;
		for (tref c : tau::get(n).children())
			h = std::max(h, height.find(c)->second);
		if (is_logical_or_functional_quant<node>(n)) ++h;
		height.emplace(n, h);
	};
	pre_order<node>(fm).visit_unique(all, all, measure);
	// No binder: nothing to rename, and no need to walk the terms.
	if (fm == nullptr || height.find(fm)->second == 0) return fm;
	// The number of a free variable is the id of a binder around fm, which
	// is a part of a formula then: the ids start above each such number
	// they would reach, or a binder here would capture that variable.
	const size_t tallest = height.find(fm)->second;
	std::set<size_t> free_ids;
	for (tref v : get_free_vars<node>(fm))
		if (auto id = bound_var_id(get_var_name<node>(v)))
			free_ids.insert(static_cast<size_t>(*id));
	size_t below = 0;
	for (size_t id : free_ids) {
		if (id > below + tallest) break;
		below = std::max(below, id);
	}
	// Next update variables using the information from var_to_id
	subtree_map<node, std::vector<size_t>> var_to_id;
	subtree_map<node, tref> old_name;
	// A binder binds a variable or a capture (`ex $c ...`, as the grammar
	// allows): either is a bound name, and both are renamed alike.
	auto is_name = [](tref n) {
		return is<node, tau::variable>(n) || is<node, tau::capture>(n);
	};
	// Building a variable from its name re-interns the name each time.
	std::map<std::pair<size_t, size_t>, tref> id_var;
	auto id_variable = [&id_var](size_t id, size_t type) {
		auto [v, fresh] = id_var.try_emplace({ id, type });
		if (fresh) v->second = tau::build_variable(
			std::to_string(id), type);
		return v->second;
	};
	auto update_var = [&](tref n) {
		if (is_logical_or_functional_quant<node>(n)) {
			DBG(assert(height.contains(n));)
			const size_t id = below + height.find(n)->second;
			if (auto it = var_to_id.find(tau::trim(n)); it != var_to_id.end()) {
				it->second.push_back(id);
			} else var_to_id.emplace(tau::trim(n), std::vector{ id });
		} else if (is_name(n)) {
			if (auto it = var_to_id.find(n); it != var_to_id.end()) {
				tref nvar = id_variable(it->second.back(),
					tau::get(n).get_ba_type());
				old_name.emplace(nvar, n);
				return nvar;
			}
		}
		return n;
	};
	auto update_var_up = [&](tref n) {
		if (is_logical_or_functional_quant<node>(n)) {
			DBG(assert(old_name.contains(tau::trim(n)));)
			DBG(assert(var_to_id.contains(
				old_name.find(tau::trim(n))->second));)
			auto it = var_to_id.find(old_name.find(tau::trim(n))->second);
			old_name.erase(tau::trim(n));
			if ( it->second.size() == 1) var_to_id.erase(it);
			else it->second.pop_back();
		}
		return n;
	};
	// A term with no binder below depends only on the binders in scope: it
	// is renamed whole from its parent's `up` with a memoized walk. Only an
	// original subtree is measured; a rebuilt one was descended into. Bare
	// bound names (a binder's own variable or capture) are still visited by
	// update_var, which update_var_up relies on.
	auto binder_free_term = [&height, &is_name](tref n) {
		if (!tau::get(n).is_term() || is_name(n))
			return false;
		auto it = height.find(n);
		return it != height.end() && it->second == 0;
	};
	auto rename_in_term = [&](tref n) -> tref {
		if (is_name(n))
			if (auto it = var_to_id.find(n); it != var_to_id.end())
				return id_variable(it->second.back(),
					tau::get(n).get_ba_type());
		return n;
	};
	// A stream offset (the `t` of `o1[t]`) is no occurrence of a binder's
	// variable.
	auto outside_offsets = [](tref n) { return !tau::get(n).is(tau::offset); };
	auto descend = [&](tref n) {
		return !binder_free_term(n) && outside_offsets(n);
	};
	auto up = [&](tref n) -> tref {
		if (!var_to_id.empty()) {
			trefs ch = tau::get(n).get_children();
			bool changed = false;
			for (tref& c : ch) if (binder_free_term(c)) {
				tref r = pre_order<node>(c).apply_unique(
					rename_in_term, outside_offsets);
				if (r != c) c = r, changed = true;
			}
			if (changed) n = tau::get(tau::get(n).value, ch);
		}
		return update_var_up(n);
	};
	// A formula part with no binder below sees one fixed `var_to_id`, so a
	// memoized run of the same callbacks renames it whole; the one-shot flag
	// keeps the main walk from entering it or running `up` on it again.
	auto binder_free_formula = [&height](tref n) {
		if (tau::get(n).is_term()) return false;
		auto it = height.find(n);
		return it != height.end() && it->second == 0;
	};
	bool whole = false;
	auto down = [&](tref n) -> tref {
		if (!binder_free_formula(n)) return update_var(n);
		whole = true;
		return var_to_id.empty() ? n : pre_order<node>(n)
			.apply_unique_pure(update_var, descend, up);
	};
	auto enter = [&](tref n) { return !whole && descend(n); };
	auto finish = [&](tref n) {
		return std::exchange(whole, false) ? n : up(n);
	};
	// A closed formula has the same numbering wherever it occurs. In
	// particular, two recursive calls can share a whole tree of binders.
	// Only reuse a wrapper, where no binder is pushed or popped.
	auto closed = [](tref n, tref) {
		const auto* vars = cached_free_vars<node>(n);
		return vars && vars->empty();
	};
	fm = pre_order<node>(fm).apply_unique(down, enter, finish, closed);
	LOG_TRACE << "canonize_quantifier_ids/fm: " << LOG_FM(fm);
	return fm;
}

//------------------------------------------------------------------------------
// builders

template <NodeType node>
tref _0(size_t type_id) { return get_0<node>(type_id).get(); }
template <NodeType node>
tref _1(size_t type_id) { return get_1<node>(type_id).get(); }
template <NodeType node>
tref _F() {
	using tau = tree<node>;
	static htref permanent = tau::geth(tau::get(tau::wff, _F_trimmed<node>()));
	return permanent->get();
}
template <NodeType node>
tref _T() {
	using tau = tree<node>;
	static htref permanent = tau::geth(tau::get(tau::wff, _T_trimmed<node>()));
	return permanent->get();
}

template <NodeType node>
tref _0_trimmed(size_t type_id) { return get_0_trimmed<node>(type_id).get(); }
template <NodeType node>
tref _1_trimmed(size_t type_id) { return get_1_trimmed<node>(type_id).get(); }
template <NodeType node>
tref _F_trimmed() {
	using tau = tree<node>;
	static htref permanent = tau::geth(tau::get(tau::wff_f));
	return permanent->get();
}
template <NodeType node>
tref _T_trimmed() {
	using tau = tree<node>;
	static htref permanent = tau::geth(tau::get(tau::wff_t));
	return permanent->get();
}

template <NodeType node>
const tree<node>& get_0(size_t type_id) {
	using tau = tree<node>;
	return tau::get(tau::get_typed(tau::bf,
		_0_trimmed<node>(type_id), type_id));
}

template <NodeType node>
const tree<node>& get_1(size_t type_id) {
	using tau = tree<node>;
	return tau::get(tau::get_typed(tau::bf,
		_1_trimmed<node>(type_id), type_id));
}

template <NodeType node>
const tree<node>& get_F() {
	using tau = tree<node>;
	return tau::get(_F<node>());
}

template <NodeType node>
const tree<node>& get_T() {
	using tau = tree<node>;
	return tau::get(_T<node>());
}

template <NodeType node>
const tree<node>& get_0_trimmed(size_t type_id) {
	using tau = tree<node>;
	return tau::get(tau::get_typed(tau::bf_f, type_id));
}

template <NodeType node>
const tree<node>& get_1_trimmed(size_t type_id) {
	using tau = tree<node>;
	return tau::get(tau::get_typed(tau::bf_t, type_id));
}

template <NodeType node>
const tree<node>& get_F_trimmed() {
	using tau = tree<node>;
	return tau::get(_F_trimmed<node>());
}

template <NodeType node>
const tree<node>& get_T_trimmed() {
	using tau = tree<node>;
	return tau::get(_T_trimmed<node>());
}

// -----------------------------------------------------------------------------
// formula builders

template <NodeType node>
tref build_wff_sometimes(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_sometimes, l));
}

template <NodeType node>
tref build_wff_always(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_always, l));
}

// LTL(ABA) operators: U (until), R (release), W (weak until), S, T
// (F/finally is wff_sometimes -- build_wff_sometimes above.)
template <NodeType node>
tref build_wff_until(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_until, l, r));
}

template <NodeType node>
tref build_wff_release(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_release, l, r));
}

template <NodeType node>
tref build_wff_weak_until(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_weak_until, l, r));
}

template <NodeType node>
tref build_wff_since(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_since, l, r));
}

template <NodeType node>
tref build_wff_trigger(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_trigger, l, r));
}

template <NodeType node>
tref build_wff_conditional(tref x, tref y, tref z) {
	DBG(assert(x != nullptr && y != nullptr && z != nullptr);)
	// Guarded branches: an assignment under its guard stays a branch the
	// anti-prenex case witness can read (anti_prenex.md §3, TRY_CASE_WITNESS).
	return build_wff_or<node>(build_wff_and<node>(x, y),
		build_wff_and<node>(build_wff_neg<node>(x), z));
}

// Calls f(name) for the name of every variable of fm, bound and free, below
// quantifiers too.
//
// A BDD_ID is no black box here: its names count too. A term backed by a BDD
// holds its variables in the store, not as tree nodes -- a decision variable
// has no node at all -- so the stored BDD is read through U, as get_free_vars
// does (tau_tree_extractors.tmpl.h): its decision variables, and every name in
// its leaves, bound ones included. Without that a fresh name could land on a
// variable that only occurs inside a backed term, and the collision would
// surface when the BDD is spelled out again.
template <NodeType node, typename F>
void for_each_variable_name(tref fm, const F& f) {
	using tau = tree<node>;
	// A numeric id sits on a `variable` holding its `var_name` as its
	// child, which is the shape `build_binder` mints, so it is read there
	// directly. Any other spelling -- an io variable keeps its name a
	// level deeper, and is never a plain number -- is asked the general
	// way, which unwraps through the traverser.
	auto consider = [&](tref v) {
		const tau& t = tau::get(v);
		if (t.is(tau::variable) && t.first() != nullptr
			&& tau::get(t.first()).is(tau::var_name))
			f(tau::get(t.first()).get_string());
		else f(get_var_name<node>(v));
	};
	using tbdd = tau_term_bdd<node>;
	auto visit = [&](tref n) {
		if (is<node, tau::variable>(n)) consider(n);
		else if (tau::get(n).is(tau::BDD_ID)) {
			// `U` is keyed by the id the `BDD_ID` node carries (tau_bdd.h).
			const auto& bdd_u = tau_term_bdd_handle<node>::U;
			auto in_bdd = [&](typename tbdd::ref x, bool is_leaf) {
				if (!is_leaf) consider(tbdd::get_var(x));
				else for_each_variable_name<node>(
					tbdd::get_var_term(x), f);
				return true;
			};
			if (auto jt = bdd_u.find(
					tau_term_bdd_handle<node>::key_of(n));
				jt != bdd_u.end())
				tbdd::visit_nodes(jt->second.get(), in_bdd);
		}
		return true;
	};
	pre_order<node>(fm).visit_unique(visit);
}

// Largest purely numeric variable name in fm, bound or free (0 when there is
// none). The bound ones are the quantifier ids -- formula binders and
// functional quantifiers alike, one shared space -- and the free ones are
// the ids of binders enclosing fm when fm is a fragment. A fresh binder over
// fm takes id + 1: above every binder inside fm (ids strictly decrease along
// a path) and on no free variable of it. Every variable node is visited -- a
// free numeric name can sit below a numeric quantifier. Names too big for
// int_t saturate to one below the int_t maximum, as callers compute id + 1.
template <NodeType node>
int_t find_biggest_var_id(tref fm) {
	int_t id = 0;
	for_each_variable_name<node>(fm, [&](const std::string& name) {
		if (auto v = bound_var_id(name)) id = std::max(id,
			std::min(*v, std::numeric_limits<int_t>::max() - 1));
	});
	return id;
}

// Alpha-renaming: every bound variable of fm becomes id + off. The binding
// structure is untouched (each binder and its occurrences move together),
// so this only moves fm's names out of the way of another formula's. A number that is
// free in fm is bound by a quantifier around it, and stays.
template <NodeType node>
tref shift_bound_var_ids(tref fm, int_t off) {
	using tau = tree<node>;
	if (off <= 0) return fm;
	std::set<int_t> free_ids;
	for (tref v : get_free_vars<node>(fm))
		if (const auto id = bound_var_id(get_var_name<node>(v)))
			free_ids.insert(*id);
	subtree_map<node, tref> changes;
	auto f = [&](tref n) {
		if (!tau::get(n).is(tau::variable)) return;
		const auto parsed = bound_var_id(get_var_name<node>(n));
		if (!parsed || free_ids.contains(*parsed)) return;
		const int_t id = *parsed;
		if (id > std::numeric_limits<int_t>::max() - off) return;
		changes.emplace(n, tau::build_variable(
			std::to_string(id + off),
			tau::get(n).get_ba_type()));
	};
	pre_order<node>(fm).visit_unique(f);
	if (changes.empty()) return fm;
	return rewriter::replace<node>(fm, changes);
}

// The one binder builder behind build_wff_all/ex and build_bf_fall/fex: `nt`
// over `bound_var` and `body`, in the wff or bf wrapper `nt` calls for. With
// calculate_quant_id the bound variable becomes a fresh canonical id,
// find_biggest_var_id + 1, and only the FREE occurrences of `bound_var` in
// `body` are renamed: the rename stops at an inner binder of either kind over
// the same variable, so a shadowing binder keeps its own name. Without it
// nothing is renamed and `bound_var` is assumed to have its correct
// representation already; nothing but the two node constructions runs.
template <NodeType node>
tref build_binder(const typename node::type& nt, tref bound_var, tref body,
	bool calculate_quant_id)
{
	using tau = tree<node>;
	DBG(assert(bound_var != nullptr && body != nullptr);)
	const bool term = nt == tau::bf_fall || nt == tau::bf_fex;
	DBG(assert(term || nt == tau::wff_all || nt == tau::wff_ex);)
	DBG(assert(tau::get(bound_var).is(tau::variable));)
	DBG(assert(tau::get(body).is(term ? tau::bf : tau::wff));)
	if (calculate_quant_id) {
		tref fresh = tau::build_variable(
			std::to_string(find_biggest_var_id<node>(body) + 1),
			tau::get(bound_var).get_ba_type());
		auto shadows = [&bound_var](tref n) {
			return is_logical_or_functional_quant<node>(n)
				&& tau::subtree_equals(tau::trim(n), bound_var);
		};
		subtree_map<node, tref> changes{ { bound_var, fresh } };
		body = rewriter::replace_until<node, decltype(shadows)>(
			body, changes, shadows);
		bound_var = fresh;
	}
	return tau::get(term ? tau::bf : tau::wff, tau::get(nt, bound_var, body));
}

// The block form of build_binder: one scan and one rename for the whole
// block, always renaming. The last bound variable is innermost and takes
// the smallest fresh id.
template <NodeType node>
tref build_binder_many(const typename node::type& nt, const trefs& bound_vars,
	tref body)
{
	using tau = tree<node>;
#ifdef DEBUG
	for ([[maybe_unused]] tref bv : bound_vars)
		assert(bv != nullptr && tau::get(bv).is(tau::variable));
	assert(body != nullptr);
#endif
	int_t id = find_biggest_var_id<node>(body);
	subtree_map<node, tref> changes;
	for (tref bv : bound_vars | std::views::reverse)
		changes.emplace(bv, tau::build_variable(std::to_string(++id),
			tau::get(bv).get_ba_type()));
	auto shadows = [&changes](tref n) {
		return is_logical_or_functional_quant<node>(n)
			&& changes.contains(tau::trim(n));
	};
	body = rewriter::replace_until<node, decltype(shadows)>(
		body, changes, shadows);
	for (tref bv : bound_vars | std::views::reverse)
		body = build_binder<node>(nt, changes.find(bv)->second, body, false);
	return body;
}

// If calculate_quant_id is false no variable renaming in subformula
// is performed, and it is assumed that bound_var has correct representation
template <NodeType node>
tref build_wff_all(tref bound_var, tref subformula, bool calculate_quant_id) {
	return build_binder<node>(tree<node>::wff_all, bound_var, subformula,
		calculate_quant_id);
}

template <NodeType node>
tref build_wff_all_many(const trefs& bound_vars, tref subformula) {
	return build_binder_many<node>(tree<node>::wff_all, bound_vars, subformula);
}

template <NodeType node>
tref build_wff_ex(tref bound_var, tref subformula, bool calculate_quant_id) {
	return build_binder<node>(tree<node>::wff_ex, bound_var, subformula,
		calculate_quant_id);
}

template <NodeType node>
tref build_wff_ex_many(const trefs& bound_vars, tref subformula) {
	return build_binder_many<node>(tree<node>::wff_ex, bound_vars, subformula);
}

template <NodeType node>
tref build_wff_imply(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_or,
		build_wff_neg<node>(l), r));
}

template <NodeType node>
tref build_wff_rimply(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_or,
		build_wff_neg<node>(r), l));
}

template <NodeType node>
tref build_wff_equiv(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_and,
		build_wff_imply<node>(l, r),
		build_wff_imply<node>(r, l)));
}

template <NodeType node>
tref build_wff_or(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	// Short-circuit T/F before entering hooks.
	// _T()/_F() return hash-wrapped nodes, so use address comparison.
	if (l == tau::_F()) return r;
	if (r == tau::_F()) return l;
	if (l == tau::_T()) return l;
	if (r == tau::_T()) return r;
	return tau::get(tau::wff, tau::get(tau::wff_or, l, r));
}

template <NodeType node>
tref build_wff_or(const auto& wffs) {
	return std::accumulate(wffs.begin(), wffs.end(), _F<node>(),
		[](tref l, tref r) { return build_wff_or<node>(l, r); });
}


template <NodeType node>
tref build_wff_xor(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff) && tau::get(r).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_or,
		build_wff_and<node>(build_wff_neg<node>(l), r),
		build_wff_and<node>(build_wff_neg<node>(r), l)));
}

template <NodeType node>
tref build_wff_and(tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	// Short-circuit T/F before entering hooks.
	// _T()/_F() return hash-wrapped nodes, so use address comparison.
	if (l == tau::_T()) return r;
	if (r == tau::_T()) return l;
	if (l == tau::_F()) return l;
	if (r == tau::_F()) return r;
	return tau::get(tau::wff, tau::get(tau::wff_and, l, r));
}

template <NodeType node>
tref build_wff_and(const auto& wffs) {
	return std::accumulate(wffs.begin(), wffs.end(), _T<node>(),
		[](tref l, tref r) { return build_wff_and<node>(l, r); });
}

template <NodeType node>
tref build_wff_neg(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::wff));)
	return tau::get(tau::wff, tau::get(tau::wff_neg, l));
}

// -----------------------------------------------------------------------------
// constraint builders

// The wff `ctnvar nt num` of the constraint comparison nt.
template <NodeType node>
tref build_wff_constraint(typename node::type nt, tref ctnvar, tref num) {
	DBG(assert(ctnvar != nullptr && num != nullptr);)
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(tau::constraint,
		tau::get(nt, { ctnvar, num })));
}

template <NodeType node>
tref build_wff_ctn_gteq(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_gteq, ctnvar, num);
}

template <NodeType node>
tref build_wff_ctn_gt(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_gt, ctnvar, num);
}

template <NodeType node>
tref build_wff_ctn_lteq(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_lteq, ctnvar, num);
}

template <NodeType node>
tref build_wff_ctn_lt(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_lt, ctnvar, num);
}

template <NodeType node>
tref build_wff_ctn_eq(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_eq, ctnvar, num);
}

template <NodeType node>
tref build_wff_ctn_neq(tref ctnvar, tref num) {
	return build_wff_constraint<node>(tree<node>::ctn_neq, ctnvar, num);
}

// -----------------------------------------------------------------------------
// wff relational operators of terms

// The wff `l nt r` of the term relation nt.
template <NodeType node>
tref build_wff_bf_relation(typename node::type nt, tref l, tref r) {
	DBG(assert(l != nullptr && r != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::bf) && tau::get(r).is(tau::bf));)
	return tau::get(tau::wff, tau::get(nt, l, r));
}

template <NodeType node>
tref build_bf_interval(tref x, tref y, tref z) {
	DBG(assert(x != nullptr && y != nullptr && z != nullptr);)
	return build_wff_and<node>(build_bf_lteq<node>(x, y),
		build_bf_lteq<node>(y, z));
}

template <NodeType node>
tref build_bf_eq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_eq, l, r);
}

template <NodeType node>
tref build_bf_eq_0(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::bf));)
	return tau::get(tau::wff, tau::get(tau::bf_eq, l, _0<node>(tau::get(l).get_ba_type())));
}

template <NodeType node>
tref build_bf_eq_1(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::bf));)
	return tau::get(tau::wff, tau::get(tau::bf_eq, l, _1<node>(tau::get(l).get_ba_type())));
}

template <NodeType node>
tref build_bf_neq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_neq, l, r);
}

template <NodeType node>
tref build_bf_neq_0(tref l) {
	DBG(assert(l != nullptr);)
	using tau = tree<node>;
	DBG(assert(tau::get(l).is(tau::bf));)
	return tau::get(tau::wff, tau::get(tau::bf_neq, l, _0<node>(
		tau::get(l).get_ba_type())));
}

template <NodeType node>
tref build_bf_lteq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_lteq, l, r);
}

template <NodeType node>
tref build_bf_nlteq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_nlteq, l, r);
}

template <NodeType node>
tref build_bf_gt(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_gt, l, r);
}

template <NodeType node>
tref build_bf_ngt(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_ngt, l, r);
}

template <NodeType node>
tref build_bf_gteq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_gteq, l, r);
}

template <NodeType node>
tref build_bf_ngteq(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_ngteq, l, r);
}

template <NodeType node>
tref build_bf_lt(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_lt, l, r);
}

template <NodeType node>
tref build_bf_nlt(tref l, tref r) {
	return build_wff_bf_relation<node>(tree<node>::bf_nlt, l, r);
}

// -----------------------------------------------------------------------------
// term builders

// The term `l nt r` of the binary term operator nt.
template <NodeType node>
tref build_bf_binary(typename node::type nt, tref l, tref r) {
	using tau = tree<node>;
	DBG(assert(l != nullptr && r != nullptr);)
	DBG(assert(tau::get(l).is(tau::bf) && tau::get(r).is(tau::bf));)
	// The operands of a built operation are already at its working type.
	// A parsed operation gets that type from term_typer.
	const size_t type = tau::get(l).get_ba_type();
	DBG(assert(arithmetic_of<tau>(nt) == arithmetic_op::c_none
		|| (type && type == tau::get(r).get_ba_type()));)
	return tau::get(tau::bf, tau::get_typed(nt, l, r,
		type == tau::get(r).get_ba_type() ? type : 0));
}

// If calculate_quant_id is false no variable renaming in r is performed,
// and it is assumed that l has correct representation -- the same contract
// build_wff_all/ex carry, over the one shared quantifier id space.
template <NodeType node>
tref build_bf_fall(tref l, tref r, bool calculate_quant_id) {
	return build_binder<node>(tree<node>::bf_fall, l, r, calculate_quant_id);
}

template <NodeType node>
tref build_bf_fex(tref l, tref r, bool calculate_quant_id) {
	return build_binder<node>(tree<node>::bf_fex, l, r, calculate_quant_id);
}

template <NodeType node>
tref build_bf_or(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_or, l, r);
}

template <NodeType node>
tref build_bf_or(const auto& bfs, size_t type_id) {
	return std::accumulate(bfs.begin(), bfs.end(), _0<node>(type_id),
	[](tref l, tref r) { return build_bf_or<node>(l, r); });
}

template <NodeType node>
tref build_bf_nor(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_nor, l, r);
}

template <NodeType node>
tref build_bf_xor(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_xor, l, r);
}

template <NodeType node>
tref build_bf_xnor(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_xnor, l, r);
}

template <NodeType node>
tref build_bf_and(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_and, l, r);
}

template <NodeType node>
tref build_bf_and(const auto& bfs, size_t type_id) {
	return std::accumulate(bfs.begin(), bfs.end(), _1<node>(type_id),
		[](tref l, tref r) { return build_bf_and<node>(l, r);});
}

template <NodeType node>
tref build_bf_nand(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_nand, l, r);
}

template <NodeType node>
tref build_bf_neg(tref l) {
	using tau = tree<node>;

	DBG(assert(l != nullptr);)
	DBG(assert(tau::get(l).is(tau::bf));)
	return tau::get(tau::bf, tau::get(tau::bf_neg, l));
}

template <NodeType node>
tref build_bf_shl(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_shl, l, r);
}

template <NodeType node>
tref build_bf_shr(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_shr, l, r);
}

template <NodeType node>
tref build_bf_add(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_add, l, r);
}

template <NodeType node>
tref build_bf_sub(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_sub, l, r);
}

template <NodeType node>
tref build_bf_mul(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_mul, l, r);
}

template <NodeType node>
tref build_bf_div(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_div, l, r);
}

template <NodeType node>
tref build_bf_mod(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_mod, l, r);
}

template <NodeType node>
tref build_bf_min(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_min, l, r);
}

template <NodeType node>
tref build_bf_max(tref l, tref r) {
	return build_bf_binary<node>(tree<node>::bf_max, l, r);
}

template <NodeType node>
tref build_bf_cast(tref operand, size_t target_type_id) {
	DBG(assert(operand != nullptr);)
	DBG(assert(target_type_id > 0);)
	using tau = tree<node>;
	return tau::get(tau::bf, tau::get_typed(tau::bf_cast, operand, target_type_id));
}

/** @internal @copydoc build_bf_float_op @endinternal */
template <NodeType node>
tref build_bf_float_op(uint64_t data, const trefs& operands, size_t type_id) {
	using tau = tree<node>;
	return tau::get_typed(tau::bf, tau::get(node(tau::bf_float_op, data, 1,
		type_id), operands), type_id);
}

// -----------------------------------------------------------------------------
// terminals, variables and constants

template <NodeType node>
tref build_bf_t_type(size_t ba_tid) {
	DBG(assert(ba_tid > 0);)
	using tau = tree<node>;
	return tau::get(tau::bf, tau::get(node::ba_typed(tau::bf_t, ba_tid)));
}

template <NodeType node>
tref build_bf_t_type(const std::string& type) {
	return build_bf_t_type<node>(get_ba_type_id<node>(type));
}

template <NodeType node>
tref build_bf_f_type(size_t ba_tid) {
	DBG(assert(ba_tid > 0);)
	using tau = tree<node>;
	return tau::get(tau::bf, tau::get(node::ba_typed(tau::bf_f, ba_tid)));
}

template <NodeType node>
tref build_bf_f_type(const std::string& type) {
	return build_bf_f_type<node>(get_ba_type_id<node>(type));
}

template <NodeType node>
tref build_ba_constant(const typename node::constant& constant,
		       size_t ba_type_id)
{
	return tree<node>::get_ba_constant(constant, ba_type_id);
}

// The bf wrapping the constant @p constant of the type @p ba_type_id;
// nullptr when the pool refuses the constant for that type (an open qlt
// interval given the type qlt, see ba_constant_fits_type): a bf with a
// null child would be dereferenced by the type propagation of tree::get.
template <NodeType node>
tref build_bf_ba_constant(const typename node::constant& constant,
		size_t ba_type_id, tref right) {
	using tau = tree<node>;
	tref c = tau::get_ba_constant(constant, ba_type_id);
	if (!c) return nullptr;
	return tau::get(tau::bf, { c }, right);
}

template <NodeType node>
tref build_bf_uconst(const std::string& n1, const std::string& n2, size_t type_id) {
	using tau = tree<node>;

	return tau::get(tau::bf, tau::get_typed(tau::variable,
			tau::get(tau::uconst_name, n1 + ":" + n2), type_id));
}

template <NodeType node>
tref build_var_name(size_t sid) {
	using tau = tree<node>;
	return tau::get(node(tau::var_name, sid));
}

template <NodeType node>
tref build_var_name(const std::string& name) {
	using tau = tree<node>;
	return tau::get(tau::var_name, name);
}

template <NodeType node>
tref build_var_name_indexed(size_t index, const std::string& prefix) {
	// Both the direction bit and the name prefix classify a stream (the
	// LTL layer's is_pure_input_atom falls back to the prefix), so the
	// out-var builders must pass "o".
	std::stringstream name;
	return build_var_name<node>((name << prefix << index, name.str()));
}

template <NodeType node>
tref build_canonized_io_var(const std::string& name) {
	using tau = tree<node>;
	return tau::get(tau::variable, tau::get(tau::io_var, { build_var_name<node>(name) }));
}

template <NodeType node>
tref build_variable(tref var_name_node, size_t type_id) {
	using tau = tree<node>;
	return tau::get_typed(tau::variable, var_name_node, type_id);
}

template <NodeType node>
tref build_variable(const std::string& name, size_t type_id) {
	using tau = tree<node>;
	return tau::get_typed(tau::variable, build_var_name<node>(name), type_id);
}

template <NodeType node>
fresh_name_scope<node>::fresh_name_scope(const trefs& fms) : outer(next()) {
	constexpr std::string_view family = "_X";
	uint64_t first = 0;
	auto above = [&](const std::string& name) {
		if (!name.starts_with(family)) return;
		uint64_t n = 0;
		const char* end = name.data() + name.size();
		if (auto [p, ec] = std::from_chars(
				name.data() + family.size(), end, n);
			ec == std::errc{} && p == end) first = std::max(first, n + 1);
	};
	for (tref fm : fms) if (fm) for_each_variable_name<node>(fm, above);
	next() = first;
}

template <NodeType node>
fresh_name_scope<node>::~fresh_name_scope() { next() = outer; }

template <NodeType node>
std::string fresh_name_scope<node>::next_name() {
	DBG(assert(next().has_value());)
	// Outside of every scope, where no name may be asked, names still differ.
	static uint64_t outside = 0;
	auto& n = next();
	return n ? "_X" + std::to_string((*n)++)
		: "_X_" + std::to_string(outside++);
}

template <NodeType node>
std::optional<uint64_t>& fresh_name_scope<node>::next() {
	static std::optional<uint64_t> n;
	return n;
}

template <NodeType node>
tref build_variable(size_t type_id) {
	using tau = tree<node>;
	return tau::get_typed(tau::variable, build_var_name<node>(
		fresh_name_scope<node>::next_name()), type_id);
}

template <NodeType node>
tref build_bf_variable(tref var_name_node, size_t type_id) {
	using tau = tree<node>;
	return tau::get_typed(tau::bf, build_variable<node>(var_name_node, type_id), type_id);
}

template <NodeType node>
tref build_bf_variable(const std::string& name, size_t type_id) {
	using tau = tree<node>;

	return tau::get_typed(tau::bf, build_variable<node>(name, type_id), type_id);
}

template <NodeType node>
tref build_bf_variable(const std::string& name) {
	return build_bf_variable<node>(name, untyped_type_id<node>());
}

template <NodeType node>
tref build_bf_variable(size_t type_id) {
	using tau = tree<node>;

	return tau::get_typed(tau::bf, build_variable<node>(type_id), type_id);
}

// The io variable (node::input_variable() or node::output_variable())
// named by var_name_node, with offset_node when it is not null.
template <NodeType node>
tref build_io_var(const node& io, tref var_name_node, tref offset_node,
	size_t type_id)
{
	using tau = tree<node>;
	return tau::get(tau::bf, tau::get_typed(tau::variable, offset_node
		? tau::get(io, var_name_node, offset_node)
		: tau::get(io, var_name_node), type_id));
}

// The io variable named by var_name_node at the offset whose child is
// offset_child.
template <NodeType node>
tref build_io_var_at(const node& io, tref var_name_node, tref offset_child,
	size_t type_id)
{
	using tau = tree<node>;
	DBG(assert(var_name_node != nullptr);)
	DBG(assert(tau::get(var_name_node).is(tau::var_name));)
	return build_io_var<node>(io, var_name_node,
		tau::get(tau::offset, offset_child), type_id);
}

// The offset `t` of an io variable, or `t - shift` when shift is given
// (`t - 0` included). The shift is read back as an int_t (get_io_shift), so
// it must fit one.
template <NodeType node>
tref build_io_time_offset(const std::string& t,
	std::optional<size_t> shift = std::nullopt)
{
	using tau = tree<node>;
	tref tv = build_variable<node>(t, get_ba_type_id<node>(nat_type<node>()));
	return shift ? tau::get(tau::shift, tv, tau::get_num(*shift)) : tv;
}

template <NodeType node>
tref build_in_var(tref var_name_node, size_t type_id) {
	return build_io_var<node>(node::input_variable(), var_name_node,
		nullptr, type_id);
}

template <NodeType node>
tref build_in_var(tref var_name_node, tref offset_node, size_t type_id) {
	return build_io_var<node>(node::input_variable(), var_name_node,
		offset_node, type_id);
}

template <NodeType node>
tref build_in_var_at_n(tref var_name_node, int_t pos, size_t type_id) {
	return build_io_var_at<node>(node::input_variable(), var_name_node,
		tree<node>::get_integer(pos), type_id);
}

template <NodeType node>
tref build_in_var_at_n(const std::string& name, int_t pos, size_t type_id) {
	return build_in_var_at_n<node>(build_var_name<node>(name), pos, type_id);
}

template <NodeType node>
tref build_in_var_at_n_indexed(size_t index, int_t pos, size_t type_id) {
	return build_in_var_at_n<node>(
		build_var_name_indexed<node>(index), pos, type_id);
}

template <NodeType node>
tref build_in_var_at_t(tref var_name_node, size_t type_id, std::string t) {
	return build_io_var_at<node>(node::input_variable(), var_name_node,
		build_io_time_offset<node>(t), type_id);
}

template <NodeType node>
tref build_in_var_at_t_indexed(size_t index, size_t type_id, std::string t) {
	return build_in_var_at_t<node>(build_var_name_indexed<node>(index), type_id, t);
}

template <NodeType node>
tref build_in_var_at_t_minus(tref var_name_node, size_t shift, size_t type_id, std::string t) {
	return build_io_var_at<node>(node::input_variable(), var_name_node,
		build_io_time_offset<node>(t, shift), type_id);
}

template <NodeType node>
tref build_in_var_at_t_minus(const std::string& var_name, size_t shift, size_t type_id, std::string t) {
	return build_in_var_at_t_minus<node>(
		build_var_name<node>(var_name), shift, type_id, t);
}

template <NodeType node>
tref build_in_var_at_t_minus_indexed(size_t index, size_t shift, size_t type_id, std::string t) {
	return build_in_var_at_t_minus<node>(
		build_var_name_indexed<node>(index), shift, type_id, t);
}

template <NodeType node>
tref build_out_var(tref var_name_node, size_t type_id) {
	return build_io_var<node>(node::output_variable(), var_name_node,
		nullptr, type_id);
}

template <NodeType node>
tref build_out_var(tref var_name_node, tref offset_node, size_t type_id) {
	return build_io_var<node>(node::output_variable(), var_name_node,
		offset_node, type_id);
}

template <NodeType node>
tref build_out_var_at_n(tref var_name_node, int_t pos, size_t type_id) {
	return build_io_var_at<node>(node::output_variable(), var_name_node,
		tree<node>::get_integer(pos), type_id);
}

template <NodeType node>
tref build_out_var_at_n(const std::string& name, int_t pos, size_t type_id) {
	return build_out_var_at_n<node>(build_var_name<node>(name), pos, type_id);
}

template <NodeType node>
tref build_out_var_at_n_indexed(size_t index, int_t pos, size_t type_id) {
	return build_out_var_at_n<node>(
		build_var_name_indexed<node>(index, "o"), pos, type_id);
}

template <NodeType node>
tref build_out_var_at_t(tref var_name_node, size_t type_id, std::string t) {
	return build_io_var_at<node>(node::output_variable(), var_name_node,
		build_io_time_offset<node>(t), type_id);
}

template <NodeType node>
tref build_out_var_at_t_indexed(size_t index, size_t type_id, std::string t) {
	return build_out_var_at_t<node>(
		build_var_name_indexed<node>(index, "o"), type_id, t);
}

template <NodeType node>
tref build_out_var_at_t_minus(tref var_name_node, size_t shift, size_t type_id, std::string t) {
	return build_io_var_at<node>(node::output_variable(), var_name_node,
		build_io_time_offset<node>(t, shift), type_id);
}

template <NodeType node>
tref build_out_var_at_t_minus(const std::string& name, size_t shift, size_t type_id, std::string t) {
	return build_out_var_at_t_minus<node>(build_var_name<node>(name), shift, type_id, t);
}

template <NodeType node>
tref build_out_var_at_t_minus_indexed(size_t index, size_t shift, size_t type_id, std::string t) {
	return build_out_var_at_t_minus<node>(
		build_var_name_indexed<node>(index, "o"), shift, type_id, t);
}

template <NodeType node>
tref build_spec(const rr<node>& nso_rr) {
	using tau = tree<node>;
	trefs rels(nso_rr.rec_relations.size());
	for (size_t i = 0; i < nso_rr.rec_relations.size(); ++i) {
		auto& r = nso_rr.rec_relations[i];
		rels[i] = tau::get(tau::rec_relation, r.first->get(), r.second->get());
	}
	return tau::get(tau::spec,
		tau::get(tau::definitions, rels),
		tau::get(tau::main, nso_rr.main->get()));
}

// -----------------------------------------------------------------------------
// reference and symbol builders

template<NodeType node>
tref build_sym(size_t sid) {
	using tau = tree<node>;

	return tau::get(node(tau::sym, sid));
}

template<NodeType node>
tref build_sym(const std::string& sym_name) {
	using tau = tree<node>;

	return tau::get(tau::sym, sym_name);
}

// Wraps each given tree in an offset node and collects them under one
// offsets node.
template<NodeType node>
tref build_offsets(const trefs& offsets) {
	using tau = tree<node>;

	trefs offset_refs;
	for (const auto& offset : offsets)
		offset_refs.push_back(tau::get(tau::offset, offset));
	return tau::get(tau::offsets, offset_refs);
}

// Builds an offsets node from variable names; each name becomes an
// untyped variable offset.
template<NodeType node>
tref build_offsets(const std::vector<std::string>& offsets) {
	trefs vars;
	for (const auto& var : offsets) {
		vars.push_back(build_variable<node>(var, untyped_type_id<node>()));
	}
	return build_offsets<node>(vars);
}

// Single-name convenience: an offsets node holding one untyped variable
// offset.
template<NodeType node>
tref build_offsets(const std::string& offset) {
	return build_offsets<node>(std::vector<std::string>{ offset });
}

// Builds a shift node `var - shift` from a variable tree and a numeric
// shift amount.
template<NodeType node>
tref build_shift(tref var, size_t shift) {
	using tau = tree<node>;

	return tau::get(tau::shift, var, tau::get_num(shift));
}

// Name-based overload; note the parameter order: the variable's BA
// type_id sits between the name and the shift amount (the tref overload
// takes just (var, shift)).
template<NodeType node>
tref build_shift(std::string var_name, size_t type_id, size_t shift) {
	return build_shift<node>(build_variable<node>(var_name, type_id), shift);
}

template<NodeType node>
tref build_ref_args(const trefs& args) {
	using tau = tree<node>;

	trefs ref_args;
	for (auto arg: args) ref_args.push_back(tau::get(tau::ref_arg, arg));
	return tau::get(tau::ref_args, ref_args);
}

template<NodeType node>
tref build_ref_arg(tref arg, tref value) {
	using tau = tree<node>;
	const node& kept = tau::get(arg).value;
	const size_t type = tau::get(value).get_ba_type();
	return tau::get(type ? kept.ba_retype(type) : kept, value);
}

template<NodeType node>
tref build_ref_args(const std::vector<std::string>& args, size_t type_id) {
	trefs vars;
	for (auto arg: args) vars.push_back(build_bf_variable<node>(arg, type_id));
	return build_ref_args<node>(vars);
}

template<NodeType node>
tref build_ref(tref sym, const trefs& args) {
	using tau = tree<node>;

	trefs children;
	children.push_back(sym);
	children.push_back(build_ref_args<node>(args));
	return tau::get(tau::ref, children);
}

template<NodeType node>
tref build_ref(const std::string& sym_name, const trefs& args) {
	return build_ref<node>(build_sym<node>(sym_name), args);
}

template<NodeType node>
tref build_wff_ref(tref ref) {
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(tau::wff_ref, ref));
}

template<NodeType node>
tref build_bf_ref(tref ref, size_t type) {
	using tau = tree<node>;
	return tau::get_typed(tau::bf,
		tau::get_typed(tau::bf_ref, ref, type), type);
}

template<NodeType node>
tref build_rr_ref(tref sym, const trefs& offsets, const trefs& args) {
	using tau = tree<node>;

	trefs children;
	children.push_back(sym);
	if (!offsets.empty()) children.push_back(build_offsets<node>(offsets));
	children.push_back(build_ref_args<node>(args));
	return tau::get(tau::ref, children);
}

template<NodeType node>
tref build_rr_ref(const std::string& sym_name, const trefs& offsets, const trefs& args) {
	return build_rr_ref<node>(build_sym<node>(sym_name), offsets, args);
}

template<NodeType node>
tref build_rr_ref(const std::string& sym_name, const std::string offset, const trefs& args) {
	auto var = build_variable<node>(offset, untyped_type_id<node>());
	return build_rr_ref<node>(build_sym<node>(sym_name), {var}, args);
}

template<NodeType node>
tref build_rr_ref(const std::string& sym_name, size_t offset, const trefs& args) {
	using tau = tree<node>;

	auto int_node = tau::get_integer(static_cast<int_t>(offset));
	return build_rr_ref<node>(build_sym<node>(sym_name), {int_node}, args);
}

template<NodeType node>
tref build_rr_ref(tref sym, tref offset, size_t shift, const trefs& args) {
	auto offset_node = build_shift<node>(offset, shift);
	return build_rr_ref<node>(sym, {offset_node}, args);
}

template<NodeType node>
tref build_rr_ref(const std::string& sym_name, tref offset, size_t shift, const trefs& args) {
	return build_rr_ref<node>(build_sym<node>(sym_name), offset, shift, args);
}

template<NodeType node>
tref build_rr_ref(const std::string& sym_name, const std::string& offset, size_t shift, const trefs& args) {
	auto offset_node = build_shift<node>(
		build_variable<node>(offset, untyped_type_id<node>()), shift);
	return build_rr_ref<node>(build_sym<node>(sym_name), {offset_node}, args);
}

// -----------------------------------------------------------------------------
// same builders on the tree API
// -----------------------------------------------------------------------------

template <NodeType node>
tref tree<node>::_0(size_t type_id) { return tau_lang::_0<node>(type_id); }
template <NodeType node>
tref tree<node>::_1(size_t type_id) { return tau_lang::_1<node>(type_id); }
template <NodeType node>
tref tree<node>::_F() { return tau_lang::_F<node>(); }
template <NodeType node>
tref tree<node>::_T() { return tau_lang::_T<node>(); }
template <NodeType node>
tref tree<node>::_0_trimmed(size_t type_id) { return tau_lang::_0_trimmed<node>(type_id); }
template <NodeType node>
tref tree<node>::_1_trimmed(size_t type_id) { return tau_lang::_1_trimmed<node>(type_id); }
template <NodeType node>
tref tree<node>::_F_trimmed() { return tau_lang::_F_trimmed<node>(); }
template <NodeType node>
tref tree<node>::_T_trimmed() { return tau_lang::_T_trimmed<node>(); }

template <NodeType node>
const tree<node>& tree<node>::get_0(size_t type_id) { return tau_lang::get_0<node>(type_id); }
template <NodeType node>
const tree<node>& tree<node>::get_1(size_t type_id) { return tau_lang::get_1<node>(type_id); }
template <NodeType node>
const tree<node>& tree<node>::get_F() { return tau_lang::get_F<node>(); }
template <NodeType node>
const tree<node>& tree<node>::get_T() { return tau_lang::get_T<node>(); }
template <NodeType node>
const tree<node>& tree<node>::get_0_trimmed(size_t type_id) { return tau_lang::get_0_trimmed<node>(type_id); }
template <NodeType node>
const tree<node>& tree<node>::get_1_trimmed(size_t type_id) { return tau_lang::get_1_trimmed<node>(type_id); }
template <NodeType node>
const tree<node>& tree<node>::get_F_trimmed() { return tau_lang::get_F_trimmed<node>(); }
template <NodeType node>
const tree<node>& tree<node>::get_T_trimmed() { return tau_lang::get_T_trimmed<node>(); }

// -----------------------------------------------------------------------------
// formula builders

template <NodeType node>
tref tree<node>::build_wff_sometimes(tref l) {
	return tau_lang::build_wff_sometimes<node>(l);
}

template <NodeType node>
tref tree<node>::build_wff_always(tref l) {
	return tau_lang::build_wff_always<node>(l);
}

template <NodeType node>
tref tree<node>::build_wff_until(tref l, tref r) {
	return tau_lang::build_wff_until<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_release(tref l, tref r) {
	return tau_lang::build_wff_release<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_weak_until(tref l, tref r) {
	return tau_lang::build_wff_weak_until<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_since(tref l, tref r) {
	return tau_lang::build_wff_since<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_trigger(tref l, tref r) {
	return tau_lang::build_wff_trigger<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_conditional(tref x, tref y, tref z) {
	return tau_lang::build_wff_conditional<node>(x, y, z);
}

template <NodeType node>
tref tree<node>::build_wff_all(tref bound_var, tref subformula, bool calculate_quant_id) {
	return tau_lang::build_wff_all<node>(bound_var, subformula, calculate_quant_id);
}

template <NodeType node>
tref tree<node>::build_wff_all_many(const trefs& bound_vars, tref subformula) {
	return tau_lang::build_wff_all_many<node>(bound_vars, subformula);
}

template <NodeType node>
tref tree<node>::build_wff_ex(tref bound_var, tref subformula, bool calculate_quant_id) {
	return tau_lang::build_wff_ex<node>(bound_var, subformula, calculate_quant_id);
}

template <NodeType node>
tref tree<node>::build_wff_ex_many(const trefs& bound_vars, tref subformula) {
	return tau_lang::build_wff_ex_many<node>(bound_vars, subformula);
}

template <NodeType node>
tref tree<node>::build_wff_imply(tref l, tref r) {
	return tau_lang::build_wff_imply<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_rimply(tref l, tref r) {
	return tau_lang::build_wff_rimply<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_equiv(tref l, tref r) {
	return tau_lang::build_wff_equiv<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_or(tref l, tref r) {
	return tau_lang::build_wff_or<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_or(const auto& wffs) {
	return tau_lang::build_wff_or<node>(wffs);
}

template <NodeType node>
tref tree<node>::build_wff_xor(tref l, tref r) {
	return tau_lang::build_wff_xor<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_and(tref l, tref r) {
	return tau_lang::build_wff_and<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_wff_and(const auto& wffs) {
	return tau_lang::build_wff_and<node>(wffs);
}

template <NodeType node>
tref tree<node>::build_wff_neg(tref l) {
	return tau_lang::build_wff_neg<node>(l);
}

// -----------------------------------------------------------------------------
// constraint builders

template <NodeType node>
tref tree<node>::build_wff_ctn_gteq(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_gteq<node>(ctnvar, num);
}

template <NodeType node>
tref tree<node>::build_wff_ctn_gt(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_gt<node>(ctnvar, num);
}

template <NodeType node>
tref tree<node>::build_wff_ctn_lteq(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_lteq<node>(ctnvar, num);
}

template <NodeType node>
tref tree<node>::build_wff_ctn_lt(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_lt<node>(ctnvar, num);
}

template <NodeType node>
tref tree<node>::build_wff_ctn_eq(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_eq<node>(ctnvar, num);
}

template <NodeType node>
tref tree<node>::build_wff_ctn_neq(tref ctnvar, tref num) {
	return tau_lang::build_wff_ctn_neq<node>(ctnvar, num);
}

// -----------------------------------------------------------------------------
// wff relational operators of terms

template <NodeType node>
tref tree<node>::build_bf_interval(tref x, tref y, tref z) {
	return tau_lang::build_bf_interval<node>(x, y, z);
}

template <NodeType node>
tref tree<node>::build_bf_eq(tref l, tref r) {
	return tau_lang::build_bf_eq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_eq_0(tref l) {
	return tau_lang::build_bf_eq_0<node>(l);
}

template <NodeType node>
tref tree<node>::build_bf_eq_1(tref l) {
	return tau_lang::build_bf_eq_1<node>(l);
}

template<NodeType node>
tref tree<node>::build_bf_neq(tref l, tref r) {
	return tau_lang::build_bf_neq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_neq_0(tref l) {
	return tau_lang::build_bf_neq_0<node>(l);
}

template <NodeType node>
tref tree<node>::build_bf_lteq(tref l, tref r) {
	return tau_lang::build_bf_lteq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_nlteq(tref l, tref r) {
	return tau_lang::build_bf_nlteq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_gt(tref l, tref r) {
	return tau_lang::build_bf_gt<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_ngt(tref l, tref r) {
	return tau_lang::build_bf_ngt<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_gteq(tref l, tref r) {
	return tau_lang::build_bf_gteq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_ngteq(tref l, tref r) {
	return tau_lang::build_bf_ngteq<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_lt(tref l, tref r) {
	return tau_lang::build_bf_lt<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_nlt(tref l, tref r) {
	return tau_lang::build_bf_nlt<node>(l, r);
}

// -----------------------------------------------------------------------------
// term builders

template <NodeType node>
tref tree<node>::build_bf_fall(tref l, tref r, bool calculate_quant_id) {
	return tau_lang::build_bf_fall<node>(l, r, calculate_quant_id);
}

template <NodeType node>
tref tree<node>::build_bf_fex(tref l, tref r, bool calculate_quant_id) {
	return tau_lang::build_bf_fex<node>(l, r, calculate_quant_id);
}

template <NodeType node>
tref tree<node>::build_bf_or(tref l, tref r) {
	return tau_lang::build_bf_or<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_or(const auto& bfs, size_t type_id) {
	return tau_lang::build_bf_or<node>(bfs, type_id);
}

template <NodeType node>
tref tree<node>::build_bf_nor(tref l, tref r) {
	return tau_lang::build_bf_nor<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_xor(tref l, tref r) {
	return tau_lang::build_bf_xor<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_xnor(tref l, tref r) {
	return tau_lang::build_bf_xnor<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_and(tref l, tref r) {
	return tau_lang::build_bf_and<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_and(const auto& bfs, size_t type_id) {
	return tau_lang::build_bf_and<node>(bfs, type_id);
}

template <NodeType node>
tref tree<node>::build_bf_nand(tref l, tref r) {
	return tau_lang::build_bf_nand<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_neg(tref l) {
	return tau_lang::build_bf_neg<node>(l);
}

template <NodeType node>
tref tree<node>::build_bf_shl(tref l, tref r) {
	return tau_lang::build_bf_shl<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_shr(tref l, tref r) {
	return tau_lang::build_bf_shr<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_add(tref l, tref r) {
	return tau_lang::build_bf_add<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_sub(tref l, tref r) {
	return tau_lang::build_bf_sub<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_mul(tref l, tref r) {
	return tau_lang::build_bf_mul<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_div(tref l, tref r) {
	return tau_lang::build_bf_div<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_mod(tref l, tref r) {
	return tau_lang::build_bf_mod<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_min(tref l, tref r) {
	return tau_lang::build_bf_min<node>(l, r);
}

template <NodeType node>
tref tree<node>::build_bf_max(tref l, tref r) {
	return tau_lang::build_bf_max<node>(l, r);
}

// -----------------------------------------------------------------------------
// terminals, variables and constants

template <NodeType node>
tref tree<node>::build_bf_t_type(size_t ba_tid) {
	return tau_lang::build_bf_t_type<node>(ba_tid);
}

template <NodeType node>
tref tree<node>::build_bf_f_type(size_t ba_tid) {
	return tau_lang::build_bf_f_type<node>(ba_tid);
}

template <NodeType node>
tref tree<node>::build_ba_constant(const constant& constant,
	size_t ba_type_id)
{
	return tau_lang::build_ba_constant<node>(constant, ba_type_id);
}

template <NodeType node>
tref tree<node>::build_bf_ba_constant(const constant& constant,
	size_t ba_type_id, tref right)
{
	return tau_lang::build_bf_ba_constant<node>(constant, ba_type_id, right);
}


template <NodeType node>
tref tree<node>::build_bf_uconst(const std::string& n1, const std::string& n2, size_t type_id) {
	return tau_lang::build_bf_uconst<node>(n1, n2, type_id);
}

template <NodeType node>
tref tree<node>::build_var_name(size_t sid) {
	return tau_lang::build_var_name<node>(sid);
}

template <NodeType node>
tref tree<node>::build_var_name(const std::string& name) {
	return tau_lang::build_var_name<node>(name);
}

template <NodeType node>
tref tree<node>::build_var_name_indexed(size_t index,
	const std::string& prefix)
{
	return tau_lang::build_var_name_indexed<node>(index, prefix);
}

template <NodeType node>
tref tree<node>::build_canonized_io_var(const std::string& name) {
	return tau_lang::build_canonized_io_var<node>(name);
}

template <NodeType node>
tref tree<node>::build_variable(tref var_name_node, size_t type_id) {
	return tau_lang::build_variable<node>(var_name_node, type_id);
}

template <NodeType node>
tref tree<node>::build_variable(const std::string& name, size_t type_id) {
	return tau_lang::build_variable<node>(name, type_id);
}

template <NodeType node>
tref tree<node>::build_variable(size_t type_id) {
	return tau_lang::build_variable<node>(type_id);
}

template <NodeType node>
tref tree<node>::build_bf_variable(tref var_name_node, size_t type_id) {
	return tau_lang::build_bf_variable<node>(var_name_node, type_id);
}

template <NodeType node>
tref tree<node>::build_bf_variable(const std::string& name, size_t type_id) {
	return tau_lang::build_bf_variable<node>(name, type_id);
}

template <NodeType node>
tref tree<node>::build_bf_variable(const std::string& name) {
	return tau_lang::build_bf_variable<node>(name);
}

template <NodeType node>
tref tree<node>::build_bf_variable(size_t type_id) {
	return tau_lang::build_bf_variable<node>(type_id);
}

template <NodeType node>
tref tree<node>::build_in_var(tref var_name_node, size_t type_id) {
	return tau_lang::build_in_var<node>(var_name_node, type_id);
}

template <NodeType node>
tref tree<node>::build_in_var(tref var_name_node, tref offset_node, size_t type_id) {
	return tau_lang::build_in_var<node>(var_name_node, offset_node, type_id);
}

template <NodeType node>
tref tree<node>::build_in_var_at_n(tref var_name_node, int_t pos, size_t type_id) {
	return tau_lang::build_in_var_at_n<node>(var_name_node, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_in_var_at_n(const std::string& name, int_t pos, size_t type_id) {
	return tau_lang::build_in_var_at_n<node>(name, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_in_var_at_n_indexed(size_t index, int_t pos, size_t type_id) {
	return tau_lang::build_in_var_at_n_indexed<node>(index, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_in_var_at_t(tref var_name_node, size_t type_id, std::string t) {
	return tau_lang::build_in_var_at_t<node>(var_name_node, type_id, t);
}

template <NodeType node>
tref tree<node>::build_in_var_at_t_indexed(size_t index, size_t type_id, std::string t) {
	return tau_lang::build_in_var_at_t_indexed<node>(index, type_id, t);
}

template <NodeType node>
tref tree<node>::build_in_var_at_t_minus(
	tref var_name_node, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_in_var_at_t_minus<node>(var_name_node, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_in_var_at_t_minus(
	const std::string& name, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_in_var_at_t_minus<node>(name, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_in_var_at_t_minus_indexed(
	size_t index, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_in_var_at_t_minus_indexed<node>(index, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_out_var(tref var_name_node, size_t type_id) {
	return tau_lang::build_out_var<node>(var_name_node, type_id);
}

template <NodeType node>
tref tree<node>::build_out_var(tref var_name_node, tref offset_node, size_t type_id) {
	return tau_lang::build_out_var<node>(var_name_node, offset_node, type_id);
}

template <NodeType node>
tref tree<node>::build_out_var_at_n(tref var_name_node, int_t pos, size_t type_id) {
	return tau_lang::build_out_var_at_n<node>(var_name_node, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_out_var_at_n(const std::string& name, int_t pos, size_t type_id){
	return tau_lang::build_out_var_at_n<node>(name, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_out_var_at_n_indexed(size_t index, int_t pos, size_t type_id) {
	return tau_lang::build_out_var_at_n_indexed<node>(index, pos, type_id);
}

template <NodeType node>
tref tree<node>::build_out_var_at_t(tref var_name_node, size_t type_id, std::string t) {
	return tau_lang::build_out_var_at_t<node>(var_name_node, type_id, t);
}

template <NodeType node>
tref tree<node>::build_out_var_at_t_indexed(size_t index, size_t type_id, std::string t) {
	return tau_lang::build_out_var_at_t_indexed<node>(index, type_id, t);
}

template <NodeType node>
tref tree<node>::build_out_var_at_t_minus(
	tref var_name_node, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_out_var_at_t_minus<node>(var_name_node, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_out_var_at_t_minus(
	const std::string& name, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_out_var_at_t_minus<node>(name, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_out_var_at_t_minus_indexed(
	size_t index, size_t shift, size_t type_id, std::string t)
{
	return tau_lang::build_out_var_at_t_minus_indexed<node>(index, shift, type_id, t);
}

template <NodeType node>
tref tree<node>::build_spec(const rr<node>& nso_rr) {
	return tau_lang::build_spec<node>(nso_rr);
}

// -----------------------------------------------------------------------------
// reference and symbol builders

template<NodeType node>
tref tree<node>::build_sym(size_t sid) {
	return tau_lang::build_sym<node>(sid);
}

template<NodeType node>
tref tree<node>::build_sym(const std::string& sym_name) {
	return tau_lang::build_sym<node>(sym_name);
}

template<NodeType node>
tref tree<node>::build_offsets(const trefs& offsets) {
	return tau_lang::build_offsets<node>(offsets);
}

template<NodeType node>
tref tree<node>::build_offsets(const std::string& offset) {
	return tau_lang::build_offsets<node>(offset);
}

template<NodeType node>
tref tree<node>::build_offsets(const std::vector<std::string>& offsets) {
	return tau_lang::build_offsets<node>(offsets);
}

template<NodeType node>
tref tree<node>::build_shift(tref var, size_t shift) {
	return tau_lang::build_shift<node>(var, shift);
}

template<NodeType node>
tref tree<node>::build_shift(const std::string& var_name, size_t shift) {
	return tau_lang::build_shift<node>(
		tau_lang::build_variable<node>(var_name, tau_lang::untyped_type_id<node>()),
		shift);
}

template<NodeType node>
tref tree<node>::build_ref_args(const trefs& args) {
	return tau_lang::build_ref_args<node>(args);
}

template<NodeType node>
tref tree<node>::build_ref_args(const std::vector<std::string>& args, size_t type_id) {
	return tau_lang::build_ref_args<node>(args, type_id);
}

template<NodeType node>
tref tree<node>::build_ref(tref sym, const trefs& args) {
	return tau_lang::build_ref<node>(sym, args);
}

template<NodeType node>
tref tree<node>::build_ref(const std::string& sym_name, const trefs& args) {
	return tau_lang::build_ref<node>(sym_name, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(tref sym, const trefs& offsets, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym, offsets, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(const std::string& sym_name, const trefs& offsets, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym_name, offsets, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(const std::string& sym_name, const std::string offset, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym_name, offset, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(const std::string& sym_name, size_t offset, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym_name, offset, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(tref sym, tref offset, size_t shift, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym, offset, shift, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(const std::string& sym_name, tref offset, size_t shift, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym_name, offset, shift, args);
}

template<NodeType node>
tref tree<node>::build_rr_ref(const std::string& sym_name, const std::string& offset, size_t shift, const trefs& args) {
	return tau_lang::build_rr_ref<node>(sym_name, offset, shift, args);
}


} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_BUILDERS_TMPL_H__
