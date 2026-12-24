// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file independent_parts.h
 * @brief A condition without time as the conjunction of its independent parts.
 *
 * `x | y = 0` and `x = 0 && y = 0` say the same in every Boolean algebra, so
 * they have to cost the same. A decision diagram makes them differ: twelve
 * equations `o1 ^ i1 = 0`, ..., `o12 ^ i12 = 0` have twelve diagrams of three
 * nodes, while the diagram of their union, whose variables are ordered by name
 * with every `i` before every `o`, has a node for each of the 2^12 choices of
 * the `i`. Both are read as one form before a diagram is built.
 *
 * THE FORM. The solutions of an equation are a product in one finest way: if
 * the variables split into sets that do not restrict each other in two ways,
 * the common refinement of the two is such a splitting as well. The part of a
 * set `A` says what the equation says about `A` alone, `all` of the other
 * variables quantified in its term (Boole). So the finest splitting and its
 * parts are determined by the equation and not by its writing.
 *
 * FOR GIVEN OUTER VALUES. In `all s ex x, y ((x ^ s) | (y ^ s)) = 0` the
 * unknowns `x` and `y` do not restrict each other once `s` is given. The caller
 * says which variables join (@ref joining): a member of a union is joined to
 * another one by a variable of the innermost level it reads.
 *
 * HOW IT IS FOUND. From the parts up, since the diagram of the whole is what
 * is too large. The members of the union, read through complements and De
 * Morgan's laws, are grouped by the variables they share: that is linear, and
 * it is all that is done where no diagram exists yet (@ref part_search). A
 * diagram built ahead of an elimination can be exponential where the one built
 * after it is small: in `(a1 & b1) | (a2 & b2) | ... = 1` the values of the
 * `a` may be given by other equations. Who has a diagram, or needs one in any
 * case, splits each group on it as well (@ref diagram_parts), which finds the
 * parts no union shows.
 *
 * WHAT STAYS WITH THE WRITING. Members joined by a common unknown stay one
 * part. Without the diagram, so do parts that no union shows, as in
 * `x ^ y ^ (x & y) = 0`, which is `x | y = 0`; with it, such parts are found
 * where they share no variable at all, an outer one included.
 *
 * WHY NOT A CUT AT EVERY `|`. `(x & y') | (x' & y) = 0` is `x = y`, which
 * the elimination of a quantifier substitutes. Cut in two it is a pair of
 * inclusions, and there is nothing to substitute. The two members share their
 * variables, so they are one part.
 */

#ifndef __IDNI__TAU__INDEPENDENT_PARTS_H__
#define __IDNI__TAU__INDEPENDENT_PARTS_H__

#include <algorithm>
#include <functional>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

#include "tau_tree.h"
#include "tau_bdd.h"
#include "second_order/so_link_operators.h"

namespace idni::tau_lang {

/**
 * @brief How a variable joins the members of a condition: two members are one
 * part when they share a `group` of the highest `level` each of them reads.
 * Level 0 joins nothing.
 *
 * For a quantified formula the level is the depth of the binder and the group
 * the variable. For the condition of a step it can be 1 and the stream for an
 * output, and 0 for an input, which every part may read.
 */
struct joining {
	size_t level = 0;
	size_t group = 0;
};

/// The @ref joining of a `variable` node.
using joins_fn = std::function<joining(tref)>;

/// Where parts are looked for: among the members of a union, which costs a walk
/// over the term, or on the diagram of each group of them as well.
enum class part_search { members, diagram };

namespace independent_parts_detail {

/// Is `x | y = 0` read as `x = 0 && y = 0` in the equation @p eq over the type
/// @p type? It holds in every Boolean algebra. A type with arithmetic is one
/// too, but the members of a union with a sum or a cast in it may be computed at
/// another width than the union is, and then a complement or 1 is another value:
/// there every operation has to be Boolean and every term of the one type. A
/// type that is no Boolean algebra has no union.
template <NodeType node>
bool has_parts(tref eq, size_t type) {
	using tau = tree<node>;
	if (type == 0 || is_untyped<node>(type)
		|| pack_type_is_non_aba_omcat<node>(type)
		|| pack_type_is_equality_only<node>(type)) return false;
	return !pack_type_has_arith_ops<node>(type)
		|| tau::get(eq).find_top([type](tref n) {
			return is_non_boolean_term<node>(n)
				|| (tau::get(n).is(tau::bf)
					&& tau::get(n).get_ba_type() != type);
		}) == nullptr;
}

/// The terms that are all 0 exactly when @p t is 0, or 1 for @p one: the
/// members of the union, through `'` and `&`, each once and in their order.
template <NodeType node>
trefs members_of(tref t, bool one) {
	using tau = tree<node>;
	trefs out;
	// A shared subterm is entered once for each of the two values.
	subtree_unordered_set<node> seen[2];
	std::vector<std::pair<tref, bool>> todo{ { t, one } };
	while (!todo.empty()) {
		const bool is_one = todo.back().second;
		const tref m = tau::trim_right_sibling(todo.back().first);
		todo.pop_back();
		if (!seen[is_one].insert(m).second) continue;
		const tau& x = tau::get(m);
		if (x.child_is(tau::bf_neg))
			todo.emplace_back(x[0].first(), !is_one);
		else if (x.child_is(is_one ? tau::bf_and : tau::bf_or))
			for (tref c : x[0].children())
				todo.emplace_back(c, is_one);
		else out.push_back(is_one ? tau::build_bf_neg(m) : m);
	}
	// The last operand was taken first.
	std::ranges::reverse(out);
	return out;
}

/// @p ms grouped by what @p joins joins, each group and the groups themselves
/// in the order of @p ms. A member that reads no joining variable is a group.
template <NodeType node>
std::vector<trefs> joined_members(const trefs& ms, const joins_fn& joins) {
	std::vector<size_t> up(ms.size());
	for (size_t i = 0; i < up.size(); ++i) up[i] = i;
	auto root = [&up](size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	};
	std::map<std::pair<size_t, size_t>, size_t> first_of;
	for (size_t i = 0; i < ms.size(); ++i) {
		std::vector<joining> js;
		size_t level = 0;
		for (tref v : get_free_vars<node>(ms[i])) {
			js.push_back(joins(v));
			level = std::max(level, js.back().level);
		}
		if (level == 0) continue;
		for (const joining& j : js) if (j.level == level) {
			const auto [it, fresh] = first_of.try_emplace(
				{ j.level, j.group }, i);
			if (fresh) continue;
			// The earlier member is the root: it keeps the order.
			const size_t a = root(it->second), b = root(i);
			up[std::max(a, b)] = std::min(a, b);
		}
	}
	std::vector<trefs> groups;
	std::unordered_map<size_t, size_t> of_root;
	for (size_t i = 0; i < ms.size(); ++i) {
		const auto [it, fresh]
			= of_root.try_emplace(root(i), groups.size());
		if (fresh) groups.emplace_back();
		groups[it->second].push_back(ms[i]);
	}
	return groups;
}

} // namespace independent_parts_detail

/**
 * @brief The finest splitting of a term's diagram into a union of diagrams of
 * which no two read a common decision variable.
 *
 * On a node `v ? h : l`, with `f = g | p` where only `g` reads `v`, the
 * cofactors are `h = g1 | p` and `l = g0 | p`: the parts of `p` are parts of
 * both. A part of both reads no variable of the rest of either, so it can be
 * split off. So the parts of `f` are the common parts of `h` and `l`, and one
 * part `v ? (rest of h) : (rest of l)`. Where `h` is 1, `f = v | l`, and `v`
 * is a part beside those of `l`; dually where `l` is 1.
 *
 * One pass, each node once. The union of the parts is the term whatever its
 * leaves are. A leaf, such as `f(x)`, may read a variable that another part
 * decides on: who needs parts that share none groups them again, as
 * @ref condition_parts does.
 */
template <NodeType node>
struct diagram_parts {
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;
	using refs = typename tbdd::refs;

	/// The parts of @p f: none of 0, and @p f itself where it is a leaf.
	refs of(ref f) {
		if (f == tbdd::F) return {};
		if (tbdd::leaf(f)) return { f };
		if (const auto it = memo.find(f); it != memo.end())
			return it->second;
		const tref v = tbdd::get_var(f);
		const ref h = tbdd::child(f, true), l = tbdd::child(f, false);
		refs r;
		if (h == tbdd::T) {
			r = of(l);
			r.push_back(tbdd::add(v, tbdd::T, tbdd::F));
		} else if (l == tbdd::T) {
			r = of(h);
			r.push_back(tbdd::add(v, tbdd::F, tbdd::T));
		} else {
			const refs hs = of(h), ls = of(l);
			refs rest_h, rest_l;
			for (ref p : hs)
				(holds(ls, p) ? r : rest_h).push_back(p);
			for (ref p : ls)
				if (!holds(hs, p)) rest_l.push_back(p);
			r.push_back(tbdd::add(v,
				tbdd::bdd_or_many(std::move(rest_h)),
				tbdd::bdd_or_many(std::move(rest_l))));
		}
		return memo.emplace(f, std::move(r)).first->second;
	}

private:
	static bool holds(const refs& ps, ref p) {
		return std::ranges::find(ps, p) != ps.end();
	}
	std::unordered_map<ref, refs> memo;
};

/**
 * @brief The independent parts of the equation @p eq, a `wff` over a `bf_eq`:
 * equations whose conjunction is @p eq, under the joining @p joins.
 *
 * An equation of one part comes back as it is written, and so does a member
 * of a union that is a part. A part found on a diagram is spelled from it.
 */
template <NodeType node>
trefs equation_parts(tref eq, const joins_fn& joins,
	part_search search = part_search::members)
{
	using namespace independent_parts_detail;
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	DBG(assert(tau::get(eq).child_is(tau::bf_eq));)
	const tref l = tau::trim_right_sibling(tau::get(eq)[0].first());
	const tref r = tau::trim_right_sibling(tau::get(eq)[0].second());
	const size_t type = find_ba_type<node>(l);
	if (get_free_vars<node>(eq).size() < 2 || !has_parts<node>(eq, type))
		return { eq };
	const bool on_diagram = search == part_search::diagram;
	const bool is_0 = tau::get(r).child_is(tau::bf_f),
		is_1 = tau::get(r).child_is(tau::bf_t);
	// Two terms that are compared show no union.
	if (!is_0 && !is_1 && !on_diagram) return { eq };
	const auto groups = joined_members<node>(is_0 || is_1
		? members_of<node>(l, is_1)
		: trefs{ build_bf_xor<node>(l, r) }, joins);
	if (groups.size() == 1 && !on_diagram) return { eq };
	trefs parts;
	for (const trefs& g : groups) {
		tref t = g.front();
		for (size_t i = 1; i < g.size(); ++i)
			t = tau::build_bf_or(t, g[i]);
		typename tbdd::refs ps;
		if (on_diagram && get_free_vars<node>(t).size() > 1)
			ps = diagram_parts<node>{}.of(tbdd::build_bdd(t));
		if (ps.size() > 1) for (const auto& p : ps) parts.push_back(
			tau::build_bf_eq(tbdd::to_tau_term(p, type),
				_0<node>(type)));
		else if (groups.size() == 1) return { eq };
		else parts.push_back(tau::build_bf_eq(t, _0<node>(type)));
	}
	return parts;
}

/**
 * @brief The equation or disequation @p atom, a `wff`, in its parts under
 * @p joins: an equation as their conjunction, a disequation (`!=`, or `!` of an
 * equation) as the disjunction of theirs. @p atom itself where it has one part.
 */
template <NodeType node>
tref atom_in_parts(tref atom, const joins_fn& joins) {
	using tau = tree<node>;
	const tau& t = tau::get(atom);
	const bool unequal = t.child_is(tau::bf_neq);
	const bool negated = t.child_is(tau::wff_neg);
	const tref eq = unequal
		? tau::build_bf_eq(t[0].first(), t[0].second())
		: negated ? tau::trim_right_sibling(t[0].first()) : atom;
	// `x = x` and the like fold when they are built.
	if (!tau::get(eq).child_is(tau::bf_eq)) return atom;
	const trefs parts = equation_parts<node>(eq, joins);
	if (parts.size() == 1) return atom;
	tref r = nullptr;
	for (tref p : parts) {
		if (unequal) {
			const tau& e = tau::get(p);
			// A part that folded is a truth value.
			p = e.child_is(tau::bf_eq)
				? tau::build_bf_neq(e[0].first(), e[0].second())
				: tau::build_wff_neg(p);
		} else if (negated) p = tau::build_wff_neg(p);
		r = r == nullptr ? p : unequal || negated
			? tau::build_wff_or(r, p) : tau::build_wff_and(r, p);
	}
	return r;
}

/**
 * @brief @p fm with every equation and disequation outside a quantifier in its
 * parts under @p joins (@ref atom_in_parts).
 */
template <NodeType node>
tref equations_in_parts(tref fm, const joins_fn& joins) {
	using tau = tree<node>;
	auto down = [&joins](tref n) -> tref {
		return tau::get(n).is(tau::wff)
			? atom_in_parts<node>(n, joins) : n;
	};
	auto enters = [](tref n) {
		return while_is_formula<node>(n) && !is_quantifier<node>(n);
	};
	return pre_order<node>(fm).apply_unique_until_change(down, enters);
}

/**
 * @brief The independent parts of the condition @p fm, a formula without a
 * temporal operator: formulas whose conjunction is @p fm, of which no two
 * share a group of @p joins at the highest level they read.
 *
 * Read are the conjunctions of @p fm, those below a negation among them, and
 * its equations. Any other conjunct stays whole. A condition that does not
 * split comes back as one entry.
 */
template <NodeType node>
trefs condition_parts(tref fm, const joins_fn& joins,
	part_search search = part_search::members)
{
	using tau = tree<node>;
	trefs conjuncts;
	std::vector<std::pair<tref, bool>> todo{ { fm, false } };
	while (!todo.empty()) {
		const bool negated = todo.back().second;
		const tref n = tau::trim_right_sibling(todo.back().first);
		todo.pop_back();
		const tau& t = tau::get(n);
		if (t.child_is(tau::wff_neg))
			todo.emplace_back(t[0].first(), !negated);
		else if (t.child_is(negated ? tau::wff_or : tau::wff_and))
			for (tref c : t[0].children())
				todo.emplace_back(c, negated);
		else if (t.child_is(negated ? tau::bf_neq : tau::bf_eq)) {
			const tref eq = negated ? tau::build_bf_eq(
				t[0].first(), t[0].second()) : n;
			// `x = x` and the like fold when they are built.
			if (tau::get(eq).child_is(tau::bf_eq)) {
				const trefs ps = equation_parts<node>(
					eq, joins, search);
				// The conjuncts are collected from the last on.
				conjuncts.insert(conjuncts.end(),
					ps.rbegin(), ps.rend());
			}
			else conjuncts.push_back(eq);
		}
		else conjuncts.push_back(
			negated ? tau::build_wff_neg(n) : n);
	}
	std::ranges::reverse(conjuncts);
	trefs parts;
	for (const trefs& g : independent_parts_detail
		::joined_members<node>(conjuncts, joins))
	{
		tref p = g.front();
		for (size_t i = 1; i < g.size(); ++i)
			p = tau::build_wff_and(p, g[i]);
		parts.push_back(p);
	}
	return parts;
}

namespace independent_parts_detail {

/// @ref in_independent_parts with the binders above the formula read.
template <NodeType node>
struct parts_reader {
	using tau = tree<node>;

	/// Every equation and disequation of @p fm in its parts.
	tref of(tref fm) {
		const joins_fn by_level = [this](tref v) { return joins(v); };
		auto down = [this, &by_level](tref n) -> tref {
			if (!tau::get(n).is(tau::wff)) return n;
			return is_child_quantifier<node>(n) ? block(n)
				: atom_in_parts<node>(n, by_level);
		};
		// The walk stops at a binder: `block` reads its body, where
		// other variables are the innermost ones.
		auto enters = [](tref n) {
			return while_is_formula<node>(n) && !is_quantifier<node>(n);
		};
		return pre_order<node>(fm).apply_unique_until_change(
			down, enters);
	}

private:
	/// A free variable has level 1, one of the n-th block from outside n + 1.
	subtree_unordered_map<node, joining> bound;
	size_t depth = 1;
	/// A number for each variable: its group.
	subtree_unordered_map<node, size_t> number;

	joining joins(tref v) {
		v = tau::trim_right_sibling(v);
		if (const auto it = bound.find(v); it != bound.end())
			return it->second;
		return { 1, number.try_emplace(v, number.size()).first->second };
	}

	/// The run of binders of one kind from @p n on: one block.
	tref block(tref n) {
		const auto kind = tau::get(n)[0].get_type();
		trefs vars;
		tref body = n;
		while (tau::get(body).child_is(kind)) {
			const tau& q = tau::get(body)[0];
			vars.push_back(tau::trim_right_sibling(q.first()));
			body = tau::trim_right_sibling(q.second());
		}
		const auto outer = bound;
		++depth;
		for (tref v : vars) bound.insert_or_assign(v, joining{ depth,
			number.try_emplace(v, number.size()).first->second });
		const tref read = of(body);
		--depth;
		bound = outer;
		if (tau::subtree_equals(read, body)) return n;
		tref r = read;
		for (size_t i = vars.size(); i-- > 0; )
			r = kind == tau::wff_ex
				? tau::build_wff_ex(vars[i], r, false)
				: tau::build_wff_all(vars[i], r, false);
		return r;
	}
};

} // namespace independent_parts_detail

/**
 * @brief @p fm with every equation read as the conjunction of its independent
 * parts, and every disequation as the disjunction of theirs: the form in which
 * a question is handed to the elimination of quantifiers.
 *
 * The unknowns of an equation are the variables of the innermost block it
 * reads. The parts are members of unions (`part_search::members`): variables
 * may still be substituted, so no diagram is built here.
 *
 * A formula without a quantifier comes back as it is: nothing is eliminated
 * from it. The step of a run is such a formula, and its clauses are taken in
 * parts where a run and an update make them (clauses_behind_guard). A formula
 * that applies a quantified function comes back as it is too: there the matrix
 * is read as a whole, before any equation is.
 */
template <NodeType node>
tref in_independent_parts(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_child_quantifier<node>)
		|| second_order::has_application<node>(fm)
		|| second_order::has_operator<node>(fm)) return fm;
	return independent_parts_detail::parts_reader<node>{}.of(fm);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__INDEPENDENT_PARTS_H__
