// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file competing.tmpl.h
 * @brief Template implementations for competing.h. COUNT_COMPETING spells
 * out its diagrams before building subtraction and returns plain terms.
 * The element solvers share the reader and the projection of inequations.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_TMPL_H__
#include "competing.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "../../boolean_algebras/ba_pack_traits.h"
#include "../../global_limits.h"
#include "../../heuristics/modular_word.h"
#include "atomless.h"
#include "turning_points.h"

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
bool already_met(typename tau_term_bdd<node>::ref f,
	typename tau_term_bdd<node>::ref g, ba_type_id type)
{
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	const auto h = tbdd::bdd_or(f, g);
	if (h == tbdd::T || h == tbdd::F) return h == tbdd::T;
	return node_test<node>(thandle::convert_to_tau_node_or_term(
		thandle(h), type), node_question::nonzero).is(node_question::nonzero);
}

/// Wᵢ = ∀_X(f ∪ gᵢ) can vanish for some parameters. Two rows can both
/// need a choice only where Wᵢ ∪ Wⱼ = 0. Each pair can use a different bit.
template <NodeType node>
bool at_most_one_unmet(typename tau_term_bdd<node>::ref f,
	const typename tau_term_bdd<node>::refs& gs, const block& X, ba_type_id type)
{
	using tbdd = tau_term_bdd<node>;
	if (gs.size() <= 1) return true;
	typename tbdd::refs prior;
	for (const auto g : gs) {
		const auto w = tbdd::bdd_all(tbdd::bdd_or(f, g), X);
		// Unconditionally met rows have already gone.
		if (w == tbdd::F) return false;
		for (const auto v : prior)
			if (!already_met<node>(v, w, type)) return false;
		prior.push_back(w);
	}
	return true;
}

namespace competing_detail {

/// More inequations have more partitions (15 for four), more clauses more
/// copies: past these the binder is the shorter answer. Keep these prices
/// inside the engine and on the first pass over an answer.
constexpr size_t inequations_max = 3, clauses_max = 8;

/// The DNF clauses of @p n, a quantifier-free formula in NNF, appended to every
/// clause of @p cs; `false` when the caller prefers another projection.
template <NodeType node>
bool distribute(tref n, std::vector<trefs>& cs, size_t limit) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.equals_T()) return true;
	if (t.equals_F()) return cs.clear(), true;
	if (is_child<node>(n, tau::wff_and)) {
		for (tref m : members<node>(n))
			if (!distribute<node>(m, cs, limit)) return false;
		return true;
	}
	if (is_child<node>(n, tau::wff_or)) {
		std::vector<trefs> out;
		for (tref m : members<node>(n)) {
			std::vector<trefs> part = cs;
			if (!distribute<node>(m, part, limit)
				|| part.size() > limit - out.size()) return false;
			std::ranges::move(part, std::back_inserter(out));
		}
		cs = std::move(out);
		return true;
	}
	for (trefs& c : cs) {
		poll_limits();
		c.push_back(n);
	}
	return true;
}

/// The partitions of `{0, …, n − 1}`, each class represented by its
/// accumulated meet. Append to each old class, then start a new one.
/// Visit in the old order without a machine-word mask or a table of Bell(n)
/// partitions. No more than width distinct bits can be assigned.
template <typename T, typename Meet, typename Visit>
void partitions(const std::vector<T>& rows, size_t width, Meet meet, Visit visit) {
	std::vector<T> p;
	auto extend = [&](auto& self, size_t k) -> void {
		poll_limits();
		if (k == rows.size()) return visit(p);
		for (size_t i = 0; i < p.size(); ++i) {
			const T saved = p[i];
			p[i] = meet(saved, rows[k]);
			self(self, k + 1);
			p[i] = saved;
		}
		if (p.size() < width) {
			p.push_back(rows[k]);
			self(self, k + 1);
			p.pop_back();
		}
	};
	extend(extend, 0);
}

/// One run `∃X`. Width zero allows only the nonzero test.
template <NodeType node>
struct counter {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using ref = typename tbdd::ref;

	const block& X;
	const size_t type;
	const size_t width;

	/// `|u| ≥ n` for `n ≥ 1`: a nonzero element is left when the lowest
	/// bit of `u` is dropped `n − 1` times.
	tref at_least(ref u, size_t n) const {
		if (u == tbdd::F || (n > 1 && n > width)) return _F<node>();
		if (u == tbdd::T) return _T<node>();
		tref t = thandle::convert_to_tau_terms(
			thandle::convert_to_tau_node_or_term(thandle(u), type));
		if (n > 1) {
			const tref one = pack_modular_constant<node>(type,
				modular_word(width, 1).to_bits());
			for (; n > 1; --n)
				t = tau::build_bf_and(t, build_bf_sub<node>(t, one));
		}
		return tau::build_wff_neg(build_bf_eq_0<node>(t));
	}

	/// Keep the equations separate for methods that can avoid their union.
	/// The return value is the part independent of X.
	std::optional<tref> read(const trefs& clause, typename tbdd::refs& fs,
		typename tbdd::refs& gs) const
	{
		tref out = _T<node>();
		for (tref l : clause) {
			if (!fv_meets<node>(l, X)) {
				out = tau::build_wff_and(out, l);
				continue;
			}
			if (is_child<node>(l, tau::bf_neq)) l = normalize_operators<node>(l);
			if (!is_pure_equation<node>(l, &X)) return {};
			const tref h = term_of<node>(l, regime::backed);
			if (find_ba_type<node>(h) != type
				|| atomless_detail::leaf_hides<node>(h, X)) return {};
			(is_negated_equation<node>(l) ? gs : fs).push_back(
				terms_detail::bdd_of<node>(h));
		}
		return out;
	}

	/// COUNT_COMPETING needs a plain formula, including the consistency test.
	std::optional<tref> operator()(const trefs& clause, bool finish = false) const {
		typename tbdd::refs fs, gs;
		const auto outside = read(clause, fs, gs);
		if (!outside) return {};
		const ref f = tbdd::bdd_or_many(std::move(fs));
		// COUNT_COMPETING keeps its direct count for bare inequations.
		const auto alone = independent(f, gs, f != tbdd::F, finish);
		if (!alone) return {};
		// The same price comparison as decision_loop::by_count. When
		// the values cost less, take them in the answer pass instead.
		if (finish && !*alone && gs.size() > 2 * width * X.size() / gs.size())
			return {};
		const ref bad = tbdd::bdd_all(f, X);
		if (bad == tbdd::T) return _F<node>();
		tref out = *outside;
		if (bad != tbdd::F) out = tau::build_wff_and(out,
			build_bf_eq_0<node>(thandle::convert_to_tau_terms(
				thandle::convert_to_tau_node_or_term(thandle(bad), type))));
		return project(out, f, gs, *alone);
	}

	/// True for individual projections, false for counting, nullopt if neither fits.
	std::optional<bool> independent(ref f, typename tbdd::refs& gs,
		bool try_pairs, bool finish = false) const {
		if (gs.size() <= 1) return true;
		// Even for f = 0 the guaranteed regions can cover one another's
		// gaps. Only rows with no guaranteed witness need a partition.
		if (try_pairs) {
			std::erase_if(gs, [&](ref g) { return already_met<node>(f, g, type); });
			if (at_most_one_unmet<node>(f, gs, X, type)) return true;
		}
		if (!width || (!finish && gs.size() > inequations_max)) return {};
		return false;
	}

	/// @p out already includes the consistency of the equations.
	tref project(tref out, ref f, const typename tbdd::refs& gs, bool alone) const {
		trefs xs = X;
		const ref allowed = tbdd::bdd_not(f);
		if (alone) {
			for (ref g : gs)
				out = tau::build_wff_and(out, at_least(
					tbdd::bdd_ex(tbdd::bdd_and(allowed, g), xs), 1));
			return out;
		}
		// A tuple witnessing a group must still be a zero of f.
		tref some = _F<node>();
		partitions(gs, width, [](ref a, ref b) { return tbdd::bdd_and(a, b); },
			[&](const typename tbdd::refs& P) {
			typename tbdd::refs C;
			for (ref h : P) {
				ref c = tbdd::bdd_ex(tbdd::bdd_and(allowed, h), xs);
				if (c == tbdd::F) return;
				C.push_back(c);
			}
			tref all = _T<node>();
			// Hall's tests in binary order, including each class or
			// omitting it, without a shift by the number of classes.
			auto subsets = [&](auto& self, size_t k, ref u, size_t n) -> void {
				poll_limits();
				if (!k) {
					if (n) all = tau::build_wff_and(all, at_least(u, n));
					return;
				}
				self(self, k - 1, u, n);
				self(self, k - 1, tbdd::bdd_or(u, C[k - 1]), n + 1);
			};
			subsets(subsets, C.size(), tbdd::F, 0);
			some = tau::build_wff_or(some, all);
		});
		return tau::build_wff_and(out, some);
	}
};

/// A maximal run of equal binders at @p n, eliminated; @p n itself when it is
/// not one this step reads.
template <NodeType node>
tref count_run(tref n, bool finish = false) {
	using tau = tree<node>;
	const quantifier<node> kind = binder_kind<node>(n);
	block X;
	tref body = n;
	while (is_child_quantifier<node>(body)
		&& binder_kind<node>(body) == kind)
			X.push_back(tau::trim_right_sibling(binder_var<node>(body))),
			body = binder_body<node>(body);
	const size_t type = find_ba_type<node>(X.front());
	const size_t width = pack_modular_width<node>(type);
	if (width == 0 || std::ranges::any_of(X, [type](tref x) {
		return find_ba_type<node>(x) != type; })
			|| (!finish && get_free_vars<node>(n).empty())
			|| tau::get(body).find_top([](tref m) {
				return is_child_quantifier<node>(m); })) return n;
	// An answer spells `¬(t = 0)` as `t ≠ 0`; the steps below read the first.
	body = normalize_operators<node>(body);
	const bool dual = kind == tau_term_bdd<node>::all;
	body = dual ? canonically_factored_neg<node>(body)
		: to_canonically_factored_nnf<node>(body);
	// Do not distribute an order or arithmetic just to discover that
	// the count cannot read it. Compare the number of copies with the
	// values of one variable and the bit slices of the original formula.
	size_t limit = clauses_max;
	if (finish) {
		if (!is_pure_formula<node>(body, nullptr, &X)) return n;
		limit = width * std::min(formula_size<node>(body), SIZE_MAX / width);
		if (width < std::numeric_limits<size_t>::digits)
			limit = std::min(limit, size_t{1} << width);
	}
	std::vector<trefs> clauses{ {} };
	if (!distribute<node>(body, clauses, limit)) return n;
	const counter<node> ex{ X, type, width };
	tref out = _F<node>();
	for (const trefs& c : clauses) {
		const std::optional<tref> r = ex(c, finish);
		if (!r) return n;
		out = tau::build_wff_or(out, *r);
	}
	return dual ? canonically_factored_neg<node>(out) : out;
}

/// Whether a call of a name without a type holds the element of the quantifier @p q. The
/// name takes its type from its calls where a quantifier stays (with_types_from_calls),
/// and its function is then read at 0 and 1, so the values of the element are not tried.
template <NodeType node>
bool waits_for_a_type(tref q) {
	using tau = tree<node>;
	if (!is_child_quantifier<node>(q)) return false;
	const trefs x{ tau::trim_right_sibling(binder_var<node>(q)) };
	return tau::get(binder_body<node>(q)).find_top([&x](tref m) {
		return tau::get(m).child_is(tau::bf_ref) && fv_meets<node>(m, x);
	}) != nullptr;
}

/// Finish only a reader's answer. A signed order is read on its carrier,
/// exactly as it was for ANTI_PRENEX. Remove inner binders before sampling
/// an outer one, so that no witness can capture an inner variable.
template <NodeType node>
tref finish_numbers(tref n) {
	auto numeric = [](tref q) {
		if (!is_child_quantifier<node>(q)) return false;
		const size_t type = find_ba_type<node>(binder_var<node>(q));
		return pack_type_has_arith_ops<node>(type) && !pack_keeps_type<node>(type)
			&& pack_modular_width<node>(type) && pack_first_value<node>(type);
	};
	auto count = [](tref q) { return count_run<node>(q, true); };
	// Count a whole run before a subtraction for its last variable
	// could make the rest unreadable. A mixed run is handled below.
	auto together = [&](tref q) {
		return numeric(q) && is_child_quantifier<node>(binder_body<node>(q))
			&& binder_kind<node>(q) == binder_kind<node>(binder_body<node>(q))
			? count(q) : q;
	};
	n = pre_order<node>(n).apply_unique_until_change(together, while_is_formula<node>);
	auto project = [&](tref q) -> tref {
		if (!numeric(q)) return q;
		auto r = pack_ask_over_carriers<node>(q, [&](tref k) -> result<tref> {
			return result<tref>{ turning_points<node>(k, count) };
		});
		return r.value();
	};
	return post_order<node>(n).apply_unique(project, while_is_formula<node>);
}

} // namespace competing_detail

template <NodeType node>
tref count_competing(tref phi) {
	using tau = tree<node>;
	bool changed = false, left = false;
	auto replace = [&](tref m) {
		if (!is_child_quantifier<node>(m)) return m;
		const tref r = competing_detail::count_run<node>(m);
		changed |= r != m;
		left |= r == m;
		return r;
	};
	// Outermost binders alone: a run below another would hand that one the
	// subtraction.
	auto skeleton = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	auto keep = [](tref m) { return m; };
	tref got = pre_order<node>(phi).apply_unique_pure(replace, skeleton,
		keep);
	// Cleaned up in the spelling the passes read, left in an answer's.
	auto clean = [](tref r) {
		return canonicalise_binder_ids<node>(tau_lang::to_nnf<node>(
			simplify<node>(to_canonically_factored_nnf<node>(
				normalize_operators<node>(r)))));
	};
	got = changed ? clean(got) : phi;
	if (!left || tau::get(got).find_top(competing_detail::waits_for_a_type<node>))
		return got;
	[[maybe_unused]] pack_own_width_scopes<node> own_widths;
	const tref done = competing_detail::finish_numbers<node>(got);
	return done == got ? got : clean(done);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__COMPETING_TMPL_H__
