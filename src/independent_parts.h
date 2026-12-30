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
 * THE FORM. The solutions of an equation are a product in one finest way. The
 * part of a set `A` says what the equation says about `A` alone, `all` of the
 * other variables quantified in its term (Boole). So the finest splitting and
 * its parts are determined by the equation and not by its writing.
 *
 * FOR GIVEN OUTER VALUES. In `all s ex x, y ((x ^ s) | (y ^ s)) = 0` the
 * unknowns `x` and `y` do not restrict each other once `s` is given. The caller
 * says which variables join (@ref joining): a member of a union is joined to
 * another one by a variable of the innermost level it reads.
 *
 * HOW IT IS FOUND. From the parts up, since the diagram of the whole is what
 * is too large. The members of the union, read through complements and De
 * Morgan's laws, are grouped by the variables they share: that is linear. The
 * members are not split on their diagrams, which would find the parts that no
 * union shows: a diagram built ahead of an elimination can be exponential where
 * the one built after it is small, as in `(a1 & b1) | (a2 & b2) | ... = 1`,
 * where the values of the `a` may be given by other equations.
 *
 * WHAT STAYS WITH THE WRITING. Members joined by a common unknown stay one
 * part, and so do parts that no union shows, as in `x ^ y ^ (x & y) = 0`, which
 * is `x | y = 0`.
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
#include <utility>
#include <vector>

#include "tau_tree.h"
#include "union_find.h"
#include "second_order/so_link_operators.h"
#include "second_order/so_points.h"
#include "second_order/so_tau.h"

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
	index_groups joined(ms.size());
	std::map<std::pair<size_t, size_t>, size_t> first_of;
	for (size_t i = 0; i < ms.size(); ++i) {
		std::vector<joining> js;
		size_t level = 0;
		for (tref v : get_free_vars<node>(ms[i])) {
			js.push_back(joins(v));
			level = std::max(level, js.back().level);
		}
		if (level == 0) continue;
		for (const joining& j : js) if (j.level == level)
			joined.join_by(first_of, std::pair{ j.level, j.group }, i);
	}
	return joined.split(ms);
}

} // namespace independent_parts_detail

/**
 * @brief The independent parts of the equation @p eq, a `wff` over a `bf_eq`:
 * equations whose conjunction is @p eq, under the joining @p joins.
 *
 * An equation of one part comes back as it is written, and so does a member
 * of a union that is a part.
 */
template <NodeType node>
trefs equation_parts(tref eq, const joins_fn& joins) {
	using namespace independent_parts_detail;
	using tau = tree<node>;
	DBG(assert(tau::get(eq).child_is(tau::bf_eq));)
	const tref l = tau::trim_right_sibling(tau::get(eq)[0].first());
	const tref r = tau::trim_right_sibling(tau::get(eq)[0].second());
	const size_t type = find_ba_type<node>(l);
	if (get_free_vars<node>(eq).size() < 2 || !has_parts<node>(eq, type))
		return { eq };
	const bool is_1 = tau::get(r).child_is(tau::bf_t);
	// Two terms that are compared show no union.
	if (!is_1 && !tau::get(r).child_is(tau::bf_f)) return { eq };
	const auto groups = joined_members<node>(members_of<node>(l, is_1), joins);
	if (groups.size() == 1) return { eq };
	trefs parts;
	for (const trefs& g : groups) {
		tref t = g.front();
		for (size_t i = 1; i < g.size(); ++i)
			t = tau::build_bf_or(t, g[i]);
		parts.push_back(tau::build_bf_eq(t, _0<node>(type)));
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

namespace independent_parts_detail {

// A constant compared with a whole table keeps its arguments, `f(x) = 0(x)`, as long as
// their types and reads are looked at. Written out, the equation has parts and corners.
template <NodeType node>
tref constants_written_out(tref fm) {
	return second_order::has_application<node>(fm)
		? second_order::resolve_values<node>(fm).value_or(fm) : fm;
}

// The conditions at the corners of a single block and the number of
// different corners that read each variable.
template <NodeType node>
struct corner_parts {
	trefs rows;
	subtree_unordered_map<node, size_t> uses;
};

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

	// If a side selects a different variable at each of r corners,
	// reading those variables before the address leaves 2^r different
	// residual functions. This holds also for variables bound outside
	// this block (the inputs and outputs of a closed step). Their
	// binders stay where they are.
	// Read the whole condition at each corner before building that side.
	tref separate_corners(tref body, const trefs& vars, bool universal,
		corner_parts<node>* step) {
		const size_t k = vars.size();
		// Even allowing inverted edges, 2^(r-1) residuals must beat
		// the substitutions per corner, charged by the variable count.
		// Two (side and body) cannot pay for k <= 3 since width >= r + k.
		// A step needs just the body, which can pay from k = 3 on.
		if (k < (step ? 3u : 4u)) return nullptr;
		const size_t width = get_free_vars<node>(body).size();
		if (width <= k || !second_order::high_bits(width - k, k)) return nullptr;
		const size_t rows = size_t{1} << k;
		if (!step && second_order::high_bits(width, rows - k - 2)) return nullptr;
		const size_t type = tau::get(vars.front()).get_ba_type();
		if (!type || !std::ranges::all_of(vars, [type](tref x) {
			return tau::get(x).is(tau::variable) && tau::get(x).get_ba_type() == type;
		})) return nullptr;
		const auto& m = tau::get(body);
		trefs sides = m.select_top(is<node, tau::bf>);
		std::erase_if(sides, [rows, k](tref s) {
			return get_free_vars<node>(s).size() < rows + k; });
		if (sides.empty()) return nullptr;
		if (!has_parts<node>(body, type) || m.find_top([type](tref n) {
			const tau& t = tau::get(n);
			if (t.is(tau::bf)) return t.get_ba_type() != type
				|| !(t.child_is(tau::variable) || t.child_is(tau::ba_constant)
					|| t.child_is(tau::bf_f) || t.child_is(tau::bf_t)
					|| t.child_is(tau::bf_parenthesis)
					|| is_boolean_operation<node>(t.first()));
			return is_logical_or_functional_quant<node>(n)
				|| is_temporal_quantifier<node>(n) || t.is(tau::ref)
				|| t.is(tau::capture);
		})) return nullptr;
		trefs keys;
		for (tref x : vars) keys.push_back(tau::get(tau::bf, x));
		// A Boolean polynomial vanishes everywhere iff it vanishes
		// at all corners, dually for some nonzero. Other formulas need the
		// two-element domain or a guard excluding every other value.
		const bool negated = m.child_is(tau::wff_neg);
		const tau& atom = negated ? m[0][0] : m;
		if (!atom.child_is(universal != negated ? tau::bf_eq : tau::bf_neq)
			&& !pack_type_is_two_element<node>(type)
			&& pack_modular_width<node>(type) != 1) {
			for (tref x : keys) {
				subtree_map<node, tref> outside;
				for (tref b : { tau::_0(type), tau::_1(type) }) {
					outside.emplace(tau::build_bf_eq(x, b), tau::_F());
					outside.emplace(tau::build_bf_neq(x, b), tau::_T());
				}
				const auto& other = tau::get(rewriter::replace<node>(body, outside));
				if (!(universal ? other.equals_T() : other.equals_F())) return nullptr;
			}
		}
		// In a move we need the support of the whole condition, even
		// when neither side selects a single variable. Read it once.
		if (step) sides.resize(1);
		for (tref side : sides) {
			subtree_unordered_map<node, size_t> uses;
			trefs parts, selected;
			for (second_order::point p(k); p; ++p) {
				poll_limits();
				subtree_map<node, tref> values;
				for (size_t i = 0; i < k; ++i)
					values.emplace(keys[i], p.bits[i] ? tau::_1(type) : tau::_0(type));
				const auto at = tau::prepare(body, values);
				if (!step) {
					tref v = tau::substitute(side, at, identity);
					if (tau::get(v).child_is(tau::bf_neg)) v = tau::trim2(v);
					if (!tau::get(v).child_is(tau::variable)
						|| uses.contains(tau::trim(v)))
						break;
					selected.push_back(tau::trim(v));
				}
				const tref part = tau::substitute(body, at, identity);
				// In the game the common variables go first, so
				// compare one row with the original cut. Otherwise
				// charge a full tree on the remaining variables
				// separately for every corner.
				const auto& free = get_free_vars<node>(part);
				if (step) {
					if (free.size() >= rows) break;
				} else if (free.size() + k >= rows - 1
					|| !subtree_vec_contains<node>(free, selected.back())) break;
				for (tref x : free) ++uses[x];
				parts.push_back(part);
			}
			// A selected variable must belong to its own part alone.
			// Other parameters (e.g. the inputs of a step) may be shared.
			if (parts.size() == rows && std::ranges::all_of(selected,
				[&](tref v) { return uses.at(v) == 1; })
				&& std::ranges::none_of(vars, [&](tref x) { return uses.contains(x); })) {
				tref f = universal ? tau::build_wff_and(parts) : tau::build_wff_or(parts);
				if (step) *step = { std::move(parts), std::move(uses) };
				return f;
			}
		}
		return nullptr;
	}

	/// The run of binders of one kind from @p n on: one block. With
	/// @p step, read just this block and return its row conditions too.
	tref block(tref n, corner_parts<node>* step = nullptr) {
		const auto kind = tau::get(n)[0].get_type();
		trefs vars;
		tref body = n;
		while (tau::get(body).child_is(kind)) {
			const tau& q = tau::get(body)[0];
			vars.push_back(tau::trim_right_sibling(q.first()));
			body = tau::trim_right_sibling(q.second());
		}
		if (tref parts = separate_corners(body, vars, kind == tau::wff_all, step))
			return step ? parts : of(parts);
		if (step) return n;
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

public:
	// A step is already typed and its missing reads accounted for. The
	// hooks fold the selectors at their corners even if the caller is
	// reading a formula with the hooks off. No other binder moves.
	static tref at_step(tref q, corner_parts<node>& parts) {
		if (!is_child_quantifier<node>(q)
			|| !tau::get(q).find_top(is_child<node, tau::io_var>)) return q;
		const use_hooks_guard<node> fold(true);
		return parts_reader{}.block(constants_written_out<node>(q), &parts);
	}
};

} // namespace independent_parts_detail

/**
 * @brief @p fm with every equation read as the conjunction of its independent
 * parts, and every disequation as the disjunction of theirs: the form in which
 * a question is handed to the elimination of quantifiers.
 *
 * The unknowns of an equation are the variables of the innermost block it
 * reads. The parts are members of unions: variables may still be substituted,
 * so no diagram is built here.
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
	if (!tau::get(fm).find_top(is_child_quantifier<node>)) return fm;
	const tref plain = independent_parts_detail::constants_written_out<node>(fm);
	if (second_order::has_application<node>(plain)
		|| second_order::has_operator<node>(plain)) return fm;
	return independent_parts_detail::parts_reader<node>{}.of(plain);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__INDEPENDENT_PARTS_H__
