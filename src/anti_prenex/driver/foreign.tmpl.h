// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file foreign.tmpl.h
 * @brief Template implementations for foreign.h. foreign.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members` and the binder readers
 * (foundations/dag.h) with `collect_run` (driver.h) for the walk into a unit,
 * `finite_opaque` (eliminate/finite.h) for what a query reads, `rewrap`
 * (foundations/prims.h) and the result joins (normalisers/joins.h) for the
 * unit rebuilt, and `canonically_factored_neg` (normalisers/nnf.h) and
 * `simplify` (normalisers/simplify.h) for a world.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
#include "foreign.h"

#include <algorithm>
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

/// A junction or a binder of a unit's matrix that holds a variable the unit
/// binds.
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

	/// The body with @p v for the part @p p.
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
		if (s.foreign) ms.push_back(tau::subtree_equals(s.foreign, p)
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
	/// The variables of its leading run, outermost first, and the matrix
	/// below it.
	block run;
	tref matrix;
	/// Every variable it binds.
	block bound;
	/// The algebra whose queries read its types.
	std::optional<size_t> owner;

	unit_parts(quantifier<node> kind, const block& run, tref matrix,
		std::optional<size_t> owner);
	/// The matrix @p m as a world.
	world<node> read(tref m) const;
	/// The unit over the matrix @p m.
	tref over(tref m) const {
		return rewrap<node>(m, fv_intersect<node>(m, run), kind);
	}
	/// The world @p w with its part @p p fixed to @p v, as a matrix.
	tref fix(const world<node>& w, tref p, bool v) const;
	/// Does a variable of @p X stand in @p w outside its foreign parts?
	bool holds_beside(const world<node>& w, const block& X) const;
};

template <NodeType node>
unit_parts<node>::unit_parts(quantifier<node> kind, const block& run,
	tref matrix, std::optional<size_t> owner)
	: kind(kind), run(run), matrix(matrix), bound(run), owner(owner)
{
	using tau = tree<node>;
	auto note = [this](tref m) {
		if (is_child_quantifier<node>(m)
			&& !subtree_vec_contains<node>(bound, binder_var<node>(m)))
				bound.push_back(tau::trim_right_sibling(
					binder_var<node>(m)));
		return true;
	};
	auto up = [](tref) {};
	pre_order<node>(matrix).visit_unique(note, is_formula_skeleton<node>, up);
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
	return simplify<node>(simplified_and_join<node>(ms), regime::plain, run);
}

template <NodeType node>
bool unit_parts<node>::holds_beside(const world<node>& w, const block& X) const
{
	subtree_unordered_set<node> heads;
	for (const site& s : w.sites) heads.insert(s.head);
	auto leaf = [&heads, &X](tref m) {
		return !heads.contains(m) && fv_meets<node>(m, X);
	};
	return leaf(w.body) || std::ranges::any_of(w.sites,
		[&leaf](const site& s) {
			return std::ranges::any_of(s.inner, leaf)
				|| std::ranges::any_of(s.plain, leaf);
		});
}

/// The foreign part of @p w found in the most junctions, the first in content
/// order of several; `nullptr`: none.
template <NodeType node>
tref next_part(const world<node>& w) {
	subtree_map<node, size_t> found;
	for (const site& s : w.sites) if (s.foreign) ++found[s.foreign];
	return found.empty() ? nullptr : std::ranges::max_element(found, {},
		[](const auto& e) { return e.second; })->first;
}

/// `SPLIT_FOREIGN_PARTS` over one formula.
template <NodeType node>
struct splitter {
	/// The free variables of the whole formula.
	const block& open;
	size_t& worlds;
	/// Was a unit split?
	bool split = false;
	/// A unit was met that no split settles: the formula stays whole.
	bool gave_up = false;

	/// @p phi with its units split.
	tref formula(tref phi) {
		return map_units<node>(phi, [this](tref h) { return unit(h); });
	}
	/// The unit @p h with what it holds split.
	tref unit(tref h);
	/// The unit @p u as a formula over its foreign parts, or `nullptr`.
	tref over_parts(const unit_parts<node>& u);
};

template <NodeType node>
tref splitter<node>::over_parts(const unit_parts<node>& u) {
	using tau = tree<node>;
	trefs todo{ u.matrix };
	join_builder<node, false> acc;
	while (!todo.empty()) {
		if (++worlds > split_world_max || call_should_stop<node>())
			return nullptr;
		world<node> w = u.read(todo.back());
		todo.pop_back();
		const tref p = next_part<node>(w);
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

template <NodeType node>
tref splitter<node>::unit(tref h) {
	using tau = tree<node>;
	if (gave_up) return h;
	const run<node> r = collect_run<node>(h);
	// The block of the run that one algebra's queries read, and the rest of
	// it: existentials commute, and so do universals.
	const auto first = std::ranges::find_if(r.vars, [](tref x) {
		return pack_type_is_finite<node>(tau::get(x).get_ba_type()); });
	if (first == r.vars.end()) {
		const tref m = formula(r.matrix);
		return tau::subtree_equals(m, r.matrix) ? h
			: rewrap<node>(m, fv_intersect<node>(m, r.vars), r.kind);
	}
	const std::optional<size_t> owner = pack_owner_index<node>(
		tau::get(*first).get_ba_type());
	finite_types<node> readable(owner);
	block own, rest;
	for (tref x : r.vars) (readable.admits(tau::get(x).get_ba_type())
		? own : rest).push_back(x);
	// A variable of another type bound inside keeps what holds it in the
	// unit: the units below that binder are split first, so that it can go.
	bool binds_other = false;
	auto look = [&](tref m) {
		binds_other = binds_other || (is_child_quantifier<node>(m)
			&& !readable.admits(tau::get(binder_var<node>(m))
				.get_ba_type()));
		return !binds_other;
	};
	auto up = [](tref) {};
	pre_order<node>(r.matrix).visit_unique(look, is_formula_skeleton<node>,
		up);
	const tref m = binds_other ? formula(r.matrix) : r.matrix;
	if (gave_up) return h;
	const unit_parts<node> u(r.kind, own, m, owner);
	const world<node> w = u.read(m);
	if (!next_part<node>(w)) {
		const tref whole = u.over(m);
		// An engine was asked this one before, or will be.
		if (get_free_vars<node>(whole).empty()
			&& !finite_opaque<node>(whole, owner)) gave_up = true;
		return tau::subtree_equals(m, r.matrix) ? h : rewrap<node>(whole,
			fv_intersect<node>(whole, rest), r.kind);
	}
	const tref s = u.holds_beside(w, open) ? nullptr : over_parts(u);
	if (!s) {
		gave_up = true;
		return h;
	}
	split = true;
	return rewrap<node>(s, fv_intersect<node>(s, rest), r.kind);
}

} // namespace foreign_detail

// --- SPLIT_FOREIGN_PARTS ------------------------------------------------------------

template <NodeType node>
tref split_foreign_parts(tref phi, size_t& worlds) {
	using tau = tree<node>;
	if (tau::get(phi).find_top([](tref n) {
		return tau::get(n).is(tau::ref) || is_temporal_quantifier<node>(n)
			|| tau::get(n).is(tau::wff_once)
			|| tau::get(n).is(tau::wff_historically); })) return nullptr;
	const block open = get_free_vars<node>(phi);
	foreign_detail::splitter<node> s{ open, worlds };
	const tref r = s.formula(phi);
	return s.split && !s.gave_up ? r : nullptr;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__FOREIGN_TMPL_H__
