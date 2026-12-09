// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <shared_mutex>
#include <tuple>
#include <unordered_set>

#include "tau_tree.h"

namespace idni::tau_lang {

template <NodeType node>
tree_census tree<node>::census() {
	std::shared_lock lock(bintree<node>::mutex());
	tree_census c;
	std::unordered_set<tref> under;
	for (const auto& [n, _] : bintree<node>::M()) {
		++c.nodes;
		const size_t nt = n->value.nt;
		if (nt != wff && nt != bf) continue;
		if (nt == wff) ++c.wff;
		else ++c.bf;
		if (n->l) under.insert(n->l);
	}
	c.under_wrapper = under.size();
	return c;
}

//------------------------------------------------------------------------------
// kinds

template <NodeType node>
bool tree<node>::is_wff_nt(size_t nt) {
	switch (nt) {
	case wff_and: case wff_or: case wff_neg: case wff_xor:
	case wff_imply: case wff_rimply: case wff_equiv: case wff_conditional:
	case wff_all: case wff_ex:
	case wff_always: case wff_sometimes: case wff_until: case wff_release:
	case wff_weak_until: case wff_since: case wff_trigger:
	case wff_A: case wff_E: case wff_semantic_neg:
	case wff_ref: case constraint: case history: case wff_capture:
	case wff_t: case wff_f:
	case bf_interval: case bf_eq: case bf_neq: case bf_lt: case bf_nlt:
	case bf_lteq: case bf_nlteq: case bf_gt: case bf_ngt: case bf_gteq:
	case bf_ngteq:
		return true;
	default: return false;
	}
}

template <NodeType node>
bool tree<node>::is_binder_position(size_t parent_nt, size_t index) {
	return index == 0 && (parent_nt == wff_all || parent_nt == wff_ex
		|| parent_nt == bf_fall || parent_nt == bf_fex);
}

template <NodeType node>
bool tree<node>::is_handle_position(size_t parent_nt, size_t index) {
	switch (parent_nt) {
	case variable: case io_var: case offset: case offsets: case shift:
	case fwd_shift: case ba_constant: case typed: case q_vars:
		return false;
	default: return !is_binder_position(parent_nt, index);
	}
}

//------------------------------------------------------------------------------
// shape accessors

template <NodeType node>
bool tree<node>::is_wff() const {
	if (tree_wrappers()) return is(wff);
	return is_wff_nt(this->value.nt);
}

template <NodeType node>
bool tree<node>::is_bf() const {
	if (tree_wrappers()) return is(bf);
	return is_term_nt(this->value.nt) || is(BDD_ID);
}

template <NodeType node>
tref tree<node>::op() const {
	if (!tree_wrappers()) return get();
	DBG(assert(is(wff) || is(bf));)
	return first();
}

template <NodeType node>
tref tree<node>::op(tref h) { return get(h).op(); }

template <NodeType node>
const tree<node>& tree<node>::op_tree() const {
	if (!tree_wrappers()) return *this;
	DBG(assert(is(wff) || is(bf));)
	return first_tree();
}

template <NodeType node>
node::type tree<node>::op_nt() const { return op_tree().get_type(); }

template <NodeType node>
bool tree<node>::op_is(size_t nt) const {
	if (tree_wrappers()) return child_is(nt);
	return is(nt);
}

template <NodeType node>
size_t tree<node>::handle_type() const {
	if (!tree_wrappers() && is_wff()) return 0;
	return get_ba_type();
}

template <NodeType node>
tref tree<node>::as_wff(tref x) {
	if (tree_wrappers()) return get(wff, x);
	return get(x, nullptr);
}

template <NodeType node>
tref tree<node>::as_bf(tref x) {
	if (tree_wrappers()) return get(bf, x);
	const tree& t = get(x);
	// A constant is built again through its hook, which folds a typed
	// syntactic 0 or 1 as the hook of its `bf` node does with the wrappers.
	if (t.is_ba_constant()) return get(t.value, t.get_children());
	return get(x, nullptr);
}

template <NodeType node>
tref tree<node>::as_bf(tref x, size_t type_id) {
	if (tree_wrappers()) return get_typed(bf, x, type_id);
	const tree& t = get(x);
	if (t.value.ba_type == type_id) return as_bf(x);
	return get(t.value.ba_retype(type_id), t.get_children());
}

template <NodeType node>
tref tree<node>::as_wff_raw(tref x, tref r) {
	if (tree_wrappers()) return get_raw(node(wff), &x, 1, r);
	return get(x, r);
}

template <NodeType node>
tref tree<node>::as_bf_raw(tref x, size_t type_id, tref r) {
	if (tree_wrappers())
		return get_raw(node::ba_typed(bf, type_id), &x, 1, r);
	const tree& t = get(x);
	if (type_id == 0 || t.value.ba_type == type_id) return get(x, r);
	trefs ch = t.get_children();
	return get_raw(t.value.ba_retype(type_id), ch.data(), ch.size(), r);
}

namespace shape_detail {

/// The type tree::get() gives the node @p v over @p ch: its own, else that of
/// its first typed child. A formula child gives none: with the wrappers it is
/// a `wff` node, which takes no type.
template <NodeType node>
size_t propagated_type(const node& v, const tref* ch, size_t len) {
	using tau = tree<node>;
	if (v.ba_type != 0) return v.ba_type;
	for (size_t i = 0; i < len; ++i) {
		const tau& c = tau::get(ch[i]);
		if (!tree_wrappers() && tau::is_wff_nt(c.value.nt)) continue;
		if (size_t t = c.get_ba_type(); t != 0) return t;
	}
	return v.ba_type;
}

} // namespace shape_detail

template <NodeType node>
tref tree<node>::get_bare(const node& v, const tref* ch, size_t len, tref r) {
	if (tree_wrappers()) return get(v, ch, len, r);
	if (!base_t::use_hooks || v.nt == ref_args || v.nt == fp_fallback)
		return get_raw(v, ch, len, r);
	return get_raw(v.ba_retype(shape_detail::propagated_type<node>(
		v, ch, len)), ch, len, r);
}

template <NodeType node>
tref tree<node>::get_bare(const node& v, const trefs& ch, tref r) {
	return get_bare(v, ch.data(), ch.size(), r);
}

template <NodeType node>
tref tree<node>::get_bare(const node::type& nt, const trefs& ch, tref r) {
	return get_bare(node(nt), ch.data(), ch.size(), r);
}

template <NodeType node>
tref tree<node>::get_bare(const node::type& nt, tref ch) {
	return get_bare(node(nt), &ch, 1);
}

template <NodeType node>
tref tree<node>::get_bare(const node::type& nt, tref ch1, tref ch2) {
	tref ch[2] = { ch1, ch2 };
	return get_bare(node(nt), ch, 2);
}

template <NodeType node>
tref tree<node>::finish_wff(tref x) {
	if (tree_wrappers()) return get(wff, x);
	const tree& t = get(x);
	trefs ch = t.get_children();
	return get(t.value, ch.data(), ch.size());
}

template <NodeType node>
tref tree<node>::finish_bf(tref x) {
	if (tree_wrappers()) return get(bf, x);
	const tree& t = get(x);
	trefs ch = t.get_children();
	return get(t.value, ch.data(), ch.size());
}

//------------------------------------------------------------------------------
// traverser steps

template <NodeType node>
bool tree<node>::traverser::is_wff() const {
	DBG(assert(has_value());)
	return value_tree().is_wff();
}

template <NodeType node>
bool tree<node>::traverser::is_bf() const {
	DBG(assert(has_value());)
	return value_tree().is_bf();
}

template <NodeType node>
bool tree<node>::traverser::op_is(size_t nt) const {
	DBG(assert(has_value());)
	return value_tree().op_is(nt);
}

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::op =
		typename tree<node>::template extractor<traverser>(
			[](const traverser& t) -> traverser {
				if (!t || !tree_wrappers()) return t;
				return t | first;
			});

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::op_of(size_t nt)
{
	return extractor<traverser>([nt](const traverser& t) -> traverser {
		if (!t) return traverser();
		if (tree_wrappers()) return t | nt;
		trefs r;
		for (tref v : t.values()) if (get(v).is(nt)) r.push_back(v);
		return traverser(r);
	});
}

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::wff_child =
		typename tree<node>::template extractor<traverser>(
			[](const traverser& t) -> traverser {
				if (!t) return traverser();
				if (tree_wrappers()) return t | tau::wff;
				for (tref v : t.values())
					for (tref c : get(v).children())
						if (get(c).is_wff()) return traverser(c);
				return traverser();
			});

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::bf_child =
		typename tree<node>::template extractor<traverser>(
			[](const traverser& t) -> traverser {
				if (!t) return traverser();
				if (tree_wrappers()) return t | tau::bf;
				for (tref v : t.values()) {
					const size_t pnt = get(v).value.nt;
					size_t i = 0;
					for (tref c : get(v).children())
						if (get(c).is_bf()
							&& !is_binder_position(pnt, i++))
							return traverser(c);
				}
				return traverser();
			});

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::wff_children =
		typename tree<node>::template extractor<traverser>(
			[](const traverser& t) -> traverser {
				if (tree_wrappers()) return t || tau::wff;
				trefs r;
				for (tref v : t.values())
					for (tref c : get(v).children())
						if (get(c).is_wff()) r.push_back(c);
				return traverser(r);
			});

template <NodeType node>
const typename tree<node>::template extractor<typename tree<node>::traverser>
	tree<node>::traverser::bf_children =
		typename tree<node>::template extractor<traverser>(
			[](const traverser& t) -> traverser {
				if (tree_wrappers()) return t || tau::bf;
				trefs r;
				for (tref v : t.values()) {
					const size_t pnt = get(v).value.nt;
					size_t i = 0;
					for (tref c : get(v).children())
						if (get(c).is_bf()
							&& !is_binder_position(pnt, i++))
							r.push_back(c);
				}
				return traverser(r);
			});

//------------------------------------------------------------------------------
// predicates

template <NodeType node>
bool is_wff(tref n) { return tree<node>::get(n).is_wff(); }

template <NodeType node>
bool is_bf(tref n) { return tree<node>::get(n).is_bf(); }

template <NodeType node>
bool op_is(tref n, size_t nt) { return tree<node>::get(n).op_is(nt); }

template <NodeType node, size_t nt>
bool op_is(tref n) { return op_is<node>(n, nt); }

template <NodeType node>
inline std::function<bool(tref)> op_is(size_t nt) {
	return [nt](tref n) { return op_is<node>(n, nt); };
}

//------------------------------------------------------------------------------
// selection of handles

namespace shape_detail {

// A node whose children hold no handle of a formula or a term: a variable, a
// constant, the offsets of a stream or a reference, a time constraint.
template <NodeType node>
bool holds_no_handle(const tree<node>& t) {
	using tau = tree<node>;
	return t.is(tau::variable) || t.is(tau::ba_constant)
		|| t.is(tau::offsets) || t.is(tau::offset) || t.is(tau::shift)
		|| t.is(tau::fwd_shift) || t.is(tau::typed) || t.is(tau::q_vars)
		|| t.is(tau::constraint);
}

// The handles under @p root, @p root included, in pre-order, each subtree
// once: of terms when @p terms, of formulas otherwise; the topmost only
// unless @p all. A variable a quantifier binds is no term handle.
template <NodeType node>
trefs select_handles(tref root, bool terms, bool all) {
	using tau = tree<node>;
	trefs out;
	auto add = [&out](tref n) {
		const tau& t = tau::get(n);
		for (tref s : out) if (tau::get(s) == t) return;
		out.push_back(n);
	};
	subtree_unordered_set<node> explored;
	std::vector<std::tuple<tref, size_t, size_t>> todo{ { root, 0, 1 } };
	while (!todo.empty()) {
		auto [n, pnt, i] = todo.back();
		todo.pop_back();
		const tau& t = tau::get(n);
		const bool handle = terms
			? t.is_bf() && !tau::is_binder_position(pnt, i)
			: t.is_wff();
		if (handle) {
			add(n);
			if (!all) continue;
		}
		if (holds_no_handle(t) || !explored.insert(n).second) continue;
		trefs ch = t.get_children();
		for (size_t j = ch.size(); j-- > 0; )
			todo.emplace_back(ch[j], t.value.nt, j);
	}
	return out;
}

} // namespace shape_detail

template <NodeType node>
trefs select_top_bf(tref n) {
	using tau = tree<node>;
	if (tree_wrappers()) return tau::get(n).select_top(is<node, tau::bf>);
	return shape_detail::select_handles<node>(n, true, false);
}

template <NodeType node>
trefs select_all_bf(tref n) {
	using tau = tree<node>;
	if (tree_wrappers()) return tau::get(n).select_all(is<node, tau::bf>);
	return shape_detail::select_handles<node>(n, true, true);
}

template <NodeType node>
trefs select_top_wff(tref n) {
	using tau = tree<node>;
	if (tree_wrappers()) return tau::get(n).select_top(is<node, tau::wff>);
	return shape_detail::select_handles<node>(n, false, false);
}

template <NodeType node>
trefs select_all_wff(tref n) {
	using tau = tree<node>;
	if (tree_wrappers()) return tau::get(n).select_all(is<node, tau::wff>);
	return shape_detail::select_handles<node>(n, false, true);
}

//------------------------------------------------------------------------------
// substitution

template <NodeType node>
tref replace_boolean(tref term, const subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	if (tree_wrappers()) return rewriter::replace_if<node>(term, changes,
		while_is_boolean_operation<node>);
	// A key is replaced where a `bf` node would hold it: at the root and
	// under a Boolean operation, a variable a quantifier binds excepted.
	auto visit = [&changes](tref n) {
		return is_boolean_operation<node>(n) || changes.contains(n);
	};
	auto f = [&changes](tref n, tref parent) -> tref {
		if (parent && tau::get(parent).first() == n
			&& tau::is_binder_position(tau::get(parent).value.nt, 0))
				return n;
		if (auto it = changes.find(n); it != changes.end())
			return it->second;
		return n;
	};
	return pre_order<node>(term).apply_unique_until_change(f, visit);
}

template <NodeType node>
tref replace_boolean(tref term, tref key, tref with) {
	subtree_map<node, tref> changes{ { key, with } };
	return replace_boolean<node>(term, changes);
}

template <NodeType node>
tref replace_uses(tref fm, const subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	if (tree_wrappers()) return rewriter::replace<node>(fm, changes);
	// A key is replaced wherever a `bf` node would hold it: never as the
	// variable a quantifier binds nor in the offsets of a stream.
	auto visit = [](tref n) {
		const tau& t = tau::get(n);
		return !(t.is(tau::offsets) || t.is(tau::offset)
			|| t.is(tau::shift) || t.is(tau::fwd_shift)
			|| t.is(tau::typed));
	};
	auto f = [&changes](tref n, tref parent) -> tref {
		if (parent && tau::get(parent).first() == n
			&& tau::is_binder_position(tau::get(parent).value.nt, 0))
				return n;
		if (auto it = changes.find(n); it != changes.end())
			return it->second;
		return n;
	};
	return pre_order<node>(fm).apply_unique_until_change(f, visit);
}

template <NodeType node>
tref replace_uses(tref fm, tref key, tref with) {
	subtree_map<node, tref> changes{ { key, with } };
	return replace_uses<node>(fm, changes);
}

} // namespace idni::tau_lang
