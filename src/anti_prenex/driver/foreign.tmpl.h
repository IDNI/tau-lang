// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file foreign.tmpl.h
 * @brief Template implementations for foreign.h. foreign.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members` and the binder readers
 * (foundations/dag.h) for the walk into a unit, `finite_opaque`
 * (eliminate/finite.h) for what a query reads, `rewrap`
 * (foundations/prims.h) and the result joins (normalisers/joins.h) for the
 * unit rebuilt, `canonically_factored_neg` and `simplify`
 * (normalisers/simplify.h) for a world, and `unit_truth` (driver.tmpl.h) for
 * the questions.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
#include "foreign.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

// --- the units of a formula --------------------------------------------------------

template <NodeType node, typename F>
tref map_units(tref phi, F&& f) {
	using tau = tree<node>;
	bool changed = false;
	auto down = [](tref m) { return m; };
	// ∧, ∨ and ¬ alone. A unit's head `wff` is entered and its binder
	// node turned away, so the head's `up` fires and its body is never
	// walked (`process_node`'s convention).
	auto skeleton = [](tref m) {
		const tau& t = tau::get(m);
		return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or)
			|| t.is(tau::wff_neg);
	};
	auto up = [&](tref r) -> tref {
		if (is_child_quantifier<node>(r)) {
			const tref u = f(r);
			changed = changed || !tau::subtree_equals(u, r);
			return u;
		}
		// Post-order: a junction above a changed unit comes after it, and
		// before the first change there is nothing to re-join.
		if (!changed) return r;
		if (is_child<node>(r, tau::wff_and))
			return simplified_and_join<node>(members<node>(r));
		if (is_child<node>(r, tau::wff_or))
			return simplified_or_join<node>(trefs{ r });
		return r;
	};
	return pre_order<node>(phi).apply_unique_pure(down, skeleton, up);
}

// --- a unit and its foreign parts ----------------------------------------------------

namespace foreign_detail {

/// A junction or a binder below a unit's leading run that holds a variable
/// the unit binds.
struct site {
	tref head;
	/// The members that hold one, or the body of a binder.
	trefs inner{};
	/// The other members a finite query reads.
	trefs plain{};
	/// The rest of the members, joined as the junction is; `nullptr`: none.
	tref foreign = nullptr;
};

/// The conjuncts of @p phi, itself when it is no ∧-node.
template <NodeType node>
trefs conjuncts_of(tref phi) {
	return is_child<node>(phi, tree<node>::wff_and)
		? members<node>(phi) : trefs{ phi };
}

/// One assignment of truths to some foreign parts of a unit.
template <NodeType node>
struct world {
	/// The conjuncts of the matrix that hold no variable the unit binds: the
	/// parts fixed so far and what they say of each other.
	trefs fixed;
	/// The rest of the matrix.
	tref body;
	/// The sites of the body, each after those inside it.
	std::vector<site> sites;

	/// The body with @p v for the part @p p, for every one when `p` is
	/// `nullptr`.
	tref with(tref p, tref v) const;
};

template <NodeType node>
tref world<node>::with(tref p, tref v) const {
	using tau = tree<node>;
	subtree_unordered_map<node, tref> now;
	auto at = [&now](tref m) {
		const auto it = now.find(m);
		return it == now.end() ? m : it->second;
	};
	for (const site& s : sites) {
		if (is_child_quantifier<node>(s.head)) {
			const tref b = at(s.inner.front());
			now[s.head] = tau::subtree_equals(b, s.inner.front())
				? s.head
				: rewrap<node>(b, fv_intersect<node>(b,
					block{ tau::trim_right_sibling(
						binder_var<node>(s.head)) }),
					binder_kind<node>(s.head));
			continue;
		}
		trefs ms = s.plain;
		if (s.foreign) ms.push_back(!p || tau::subtree_equals(s.foreign, p)
			? v : s.foreign);
		for (tref m : s.inner) ms.push_back(at(m));
		now[s.head] = is_child<node>(s.head, tau::wff_and)
			? simplified_and_join<node>(ms)
			: simplified_or_join<node>(ms);
	}
	return at(body);
}

/// A unit over a finite block, taken apart.
template <NodeType node>
struct unit_parts {
	quantifier<node> kind;
	/// Its leading run, outermost first, and the matrix below it.
	block run;
	tref matrix;
	/// Every variable it binds.
	block bound;
	/// The algebra whose queries read its types.
	std::optional<size_t> owner;

	explicit unit_parts(tref u);
	/// The matrix @p m as a world.
	world<node> read(tref m) const;
	/// The unit over the matrix @p m.
	tref over(tref m) const {
		return rewrap<node>(m, fv_intersect<node>(m, run), kind);
	}
	/// The world @p w with its part @p p fixed to @p v, as a matrix.
	tref fix(const world<node>& w, tref p, bool v) const;
	/// With no foreign part, is @p w closed and read by a finite query?
	bool answerable(const world<node>& w) const;
};

template <NodeType node>
unit_parts<node>::unit_parts(tref u)
	: kind(binder_kind<node>(u)), matrix(u),
	owner(pack_owner_index<node>(
		tree<node>::get(binder_var<node>(u)).get_ba_type()))
{
	using tau = tree<node>;
	while (is_child_quantifier<node>(matrix)
		&& binder_kind<node>(matrix) == kind)
	{
		run.push_back(tau::trim_right_sibling(binder_var<node>(matrix)));
		matrix = tau::trim_right_sibling(binder_body<node>(matrix));
	}
	auto note = [this](tref m) {
		if (is_child_quantifier<node>(m)
			&& !subtree_vec_contains<node>(bound, binder_var<node>(m)))
				bound.push_back(tau::trim_right_sibling(
					binder_var<node>(m)));
		return true;
	};
	auto up = [](tref) {};
	pre_order<node>(u).visit_unique(note, is_formula_skeleton<node>, up);
}

template <NodeType node>
world<node> unit_parts<node>::read(tref m) const {
	using tau = tree<node>;
	world<node> w;
	trefs rest;
	for (tref c : conjuncts_of<node>(m))
		(fv_meets<node>(c, bound) ? rest : w.fixed).push_back(c);
	w.body = simplified_and_join<node>(rest);
	// A site is on the stack once to be read, with no inner member yet, and
	// once more to be written after the sites inside it.
	std::vector<site> todo;
	subtree_unordered_set<node> seen;
	auto open = [&todo, &seen](tref n) {
		if ((is_child_quantifier<node>(n) || is_child<node>(n, tau::wff_and)
			|| is_child<node>(n, tau::wff_or))
			&& seen.insert(n).second) todo.push_back({ n });
	};
	if (fv_meets<node>(w.body, bound)) open(w.body);
	while (!todo.empty()) {
		// What is opened holds a bound variable, so a site that was read
		// has an inner member.
		if (!todo.back().inner.empty()) {
			w.sites.push_back(std::move(todo.back()));
			todo.pop_back();
			continue;
		}
		site& s = todo.back();
		if (is_child_quantifier<node>(s.head))
			s.inner = { tau::trim_right_sibling(
				binder_body<node>(s.head)) };
		else {
			trefs foreign;
			for (tref c : members<node>(s.head))
				(fv_meets<node>(c, bound) ? s.inner
					: finite_opaque<node>(c, owner, true)
						? foreign : s.plain).push_back(c);
			if (!foreign.empty())
				s.foreign = is_child<node>(s.head, tau::wff_and)
					? simplified_and_join<node>(foreign)
					: simplified_or_join<node>(foreign);
		}
		// `open` moves `s`.
		const trefs inside = s.inner;
		for (tref c : inside) open(c);
	}
	return w;
}

template <NodeType node>
tref unit_parts<node>::fix(const world<node>& w, tref p, bool v) const {
	trefs ms = w.fixed;
	ms.push_back(v ? p : canonically_factored_neg<node>(p));
	ms.push_back(w.with(p, v ? _T<node>() : _F<node>()));
	return simplify<node>(simplified_and_join<node>(ms), regime::backed, run);
}

template <NodeType node>
bool unit_parts<node>::answerable(const world<node>& w) const {
	subtree_unordered_set<node> heads;
	for (const site& s : w.sites) heads.insert(s.head);
	auto leaf = [this, &heads](tref m) {
		return heads.contains(m) || (!finite_opaque<node>(m, owner, true)
			&& std::ranges::all_of(get_free_vars<node>(m),
				[this](tref x) { return subtree_vec_contains<node>(
					bound, x); }));
	};
	return leaf(w.body) && std::ranges::all_of(w.sites,
		[&leaf](const site& s) {
			return std::ranges::all_of(s.inner, leaf)
				&& std::ranges::all_of(s.plain, [](tref m) {
					return get_free_vars<node>(m).empty(); });
		});
}

/// The foreign part of @p w found in the most junctions among those @p take
/// accepts, the first in content order of several; `nullptr`: none.
template <NodeType node>
tref next_part(const world<node>& w, auto&& take) {
	subtree_map<node, size_t> found;
	for (const site& s : w.sites)
		if (s.foreign && take(s.foreign)) ++found[s.foreign];
	return found.empty() ? nullptr : std::ranges::max_element(found, {},
		[](const auto& e) { return e.second; })->first;
}

/// Is @p n a unit over a finite block?
template <NodeType node>
bool is_finite_unit(tref n) {
	return is_child_quantifier<node>(n) && pack_type_is_finite<node>(
		tree<node>::get(binder_var<node>(n)).get_ba_type());
}

/// Is @p n a unit over a finite block that no finite query reads?
template <NodeType node>
bool is_frozen_finite_unit(tref n) {
	return is_finite_unit<node>(n)
		&& finite_opaque<node>(n, pack_owner_index<node>(
			tree<node>::get(binder_var<node>(n)).get_ba_type()));
}

/// `DECIDE_OVER_FOREIGN` on one unit, with the units its worlds leave on
/// their own.
template <NodeType node>
struct unit_decision {
	const keep_functional_fn<node>& kf;
	size_t worlds = 0;

	/// The frozen unit @p h as a formula over its foreign parts, or
	/// `nullptr`.
	tref unit(tref h);
	/// The unit @p u over the matrix @p m as a formula over its foreign
	/// parts, or `nullptr`.
	tref decide(const unit_parts<node>& u, tref m);
	/// The truth of a formula over closed units, or `nullptr`.
	tref truth(tref phi, bool brief) const;
};

template <NodeType node>
tref unit_decision<node>::truth(tref phi, bool brief) const {
	const tref r = map_units<node>(phi, [this, brief](tref c) {
		const tref d = unit_truth<node>(c, kf, brief);
		return d ? d : c;
	});
	const tree<node>& t = tree<node>::get(r);
	return t.equals_T() || t.equals_F() ? r : nullptr;
}

template <NodeType node>
tref unit_decision<node>::unit(tref h) {
	const unit_parts<node> u(h);
	return u.answerable(u.read(u.matrix)) ? decide(u, u.matrix) : nullptr;
}

template <NodeType node>
tref unit_decision<node>::decide(const unit_parts<node>& u, tref m) {
	using tau = tree<node>;
	if (++worlds > split_world_max || call_should_stop<node>())
		return nullptr;
	world<node> w = u.read(m);
	// An inner unit that lost the last variable of `u` is one of its own.
	for (tref& c : w.fixed) if (is_finite_unit<node>(c))
		if (const tref d = is_frozen_finite_unit<node>(c) ? unit(c)
			: unit_truth<node>(c, kf, false)) c = d;
	const tref p = next_part<node>(w, [](tref) { return true; });
	tref d = nullptr;
	if (!p) {
		d = truth(u.over(w.body), false);
		if (!d) return nullptr;
	} else if (const tref most = truth(
		u.over(w.with(nullptr, _T<node>())), true);
		most && tau::get(most).equals_F()) d = most;
	else if (const tref least = truth(
		u.over(w.with(nullptr, _F<node>())), true);
		least && tau::get(least).equals_T()) d = least;
	if (d) {
		w.fixed.push_back(d);
		return simplified_and_join<node>(w.fixed);
	}
	join_builder<node, false> acc;
	for (const bool v : { true, false }) {
		const tref next = u.fix(w, p, v);
		if (tau::get(next).equals_F()) continue;
		const tref r = decide(u, next);
		if (!r) return nullptr;
		if (acc.insert(r)) break;
	}
	return acc.result();
}

} // namespace foreign_detail

// --- DECIDE_OVER_FOREIGN ------------------------------------------------------------

template <NodeType node>
tref decide_over_foreign(tref phi, const block& P,
	const keep_functional_fn<node>& kf)
{
	using namespace foreign_detail;
	return map_units<node>(phi, [&P, &kf](tref h) {
		if (!holds_surviving_binder<node>(h, P)
			|| !is_frozen_finite_unit<node>(h)) return h;
		const tref r = unit_decision<node>{ kf }.unit(h);
		return r ? r : h;
	});
}

// --- SPLIT_ON_FOREIGN ---------------------------------------------------------------

namespace foreign_detail {

/// Is @p h a frozen unit whose foreign parts alone can hold the variables of
/// @p P, and does one?
template <NodeType node>
bool holds_as_foreign(tref h, const block& P) {
	const ba_type_id own = tree<node>::get(binder_var<node>(h)).get_ba_type(),
		type = tree<node>::get(P.front()).get_ba_type();
	return fv_meets<node>(h, P) && is_frozen_finite_unit<node>(h)
		&& !finite_types<node>(pack_owner_index<node>(own)).admits(type);
}

/// `SPLIT_ON_FOREIGN` on one unit; `nullptr` when it stays as it is. @p worlds
/// counts what was looked at so far.
template <NodeType node>
tref split_unit(tref h, const block& P, size_t& worlds) {
	using tau = tree<node>;
	const unit_parts<node> u(h);
	trefs todo{ u.matrix };
	join_builder<node, false> acc;
	while (!todo.empty()) {
		if (++worlds > split_world_max || call_should_stop<node>())
			return nullptr;
		world<node> w = u.read(todo.back());
		todo.pop_back();
		// An inner unit that lost the last variable of `u` is one of
		// its own.
		for (tref& c : w.fixed)
			if (is_finite_unit<node>(c) && holds_as_foreign<node>(c, P)
				&& !(c = split_unit<node>(c, P, worlds)))
					return nullptr;
		const tref p = next_part<node>(w, [&P](tref c) {
			return fv_meets<node>(c, P); });
		if (!p) {
			w.fixed.push_back(u.over(w.body));
			if (acc.insert(simplified_and_join<node>(w.fixed))) break;
			continue;
		}
		for (const bool v : { false, true })
			if (const tref m = u.fix(w, p, v); !tau::get(m).equals_F())
				todo.push_back(m);
	}
	return acc.result();
}

} // namespace foreign_detail

template <NodeType node>
bool sits_in_foreign(tref phi, const block& P) {
	bool hit = false;
	map_units<node>(phi, [&hit, &P](tref h) {
		hit = hit || foreign_detail::holds_as_foreign<node>(h, P);
		return h;
	});
	return hit;
}

template <NodeType node>
tref split_on_foreign(tref phi, const block& P) {
	return map_units<node>(phi, [&P](tref h) {
		if (!foreign_detail::holds_as_foreign<node>(h, P)) return h;
		size_t worlds = 0;
		const tref s = foreign_detail::split_unit<node>(h, P, worlds);
		return s ? s : h;
	});
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
