// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file decision_loop.tmpl.h
 * @brief Template implementations for decision_loop.h.
 *
 * No rule is written here. The certificates are those of
 * anti_prenex/eliminate/, the free moves those of anti_prenex/witness/ and
 * anti_prenex/driver/, and the loop says in which order they are asked and
 * what is done where none of them fits.
 */

#ifndef __IDNI__TAU__DECISION_LOOP_TMPL_H__
#define __IDNI__TAU__DECISION_LOOP_TMPL_H__
#include "decision_loop.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <limits>

#include "boolean_algebras/ba_pack_traits.h"
#include "global_limits.h"

namespace idni::tau_lang::decision_loop {

// --- the certificates ---------------------------------------------------------

namespace detail {

template <NodeType node>
std::optional<tref> condition(std::optional<ap::element_solution>&& s) {
	return s ? std::optional<tref>(s->condition) : std::nullopt;
}

/// The equations of @p clause projected, and the atoms counted that its
/// inequations compete for.
template <NodeType node>
std::optional<tref> by_count(const trefs& clause, const ap::block& X) {
	using tau = tree<node>;
	using B = tau_term_bdd<node>;
	const size_t type = tau::get(X.front()).get_ba_type();
	if (ap::types_of<node>(X).size() > 1) return {};
	const ap::competing_detail::counter<node> count{ X, type,
		pack_modular_width<node>(type) };
	typename B::refs fs, gs;
	const auto outside = count.read(clause, fs, gs);
	if (!outside) return {};
	const auto f = B::bdd_or_many(std::move(fs));
	const bool alone = count.independent(f, gs, true).value_or(false);
	// There are fewer ways to share out the atoms than values of the block
	// up to about this many inequations. Past them the values are cheaper.
	if (!alone && gs.size() * gs.size() > 2 * count.width * X.size()) return {};
	const auto bad = B::bdd_all(f, X);
	return count.project(tau::build_wff_and(*outside, build_bf_eq_0<node>(
		term_handle<node>::convert_to_tau_node_or_term(
			term_handle<node>(bad), type))), f, gs, alone);
}

/// Does @p x stand for a function in @p b? The values of its type are then the
/// constant functions alone.
template <NodeType node>
bool applied(tref b, tref x) {
	return ap::holds_anywhere<node>(b, [x](tref m) {
		const tref f = second_order::is_application<node>(m)
			? second_order::applied_variable<node>(m) : nullptr;
		return f && tree<node>::subtree_equals(f, x);
	});
}

} // namespace detail

template <NodeType node>
std::span<const certificate<node>> certificates() {
	using clause = const trefs&;
	using block = const ap::block&;
	using ctx = ap::ctx<node>&;
	static const certificate<node> all[] = {
		{ "Horn", [](clause ms, block X, ctx) {
			return detail::condition<node>(ap::solve_horn<node>(ms, X)); } },
		{ "dual Horn", [](clause ms, block X, ctx) {
			return detail::condition<node>(
				ap::solve_horn<node>(ms, X, true)); } },
		{ "two literals", [](clause ms, block X, ctx) {
			return detail::condition<node>(
				ap::solve_two_literals<node>(ms, X)); } },
		{ "finite clause", [](clause ms, block X, ctx c)
			-> std::optional<tref>
		{
			if (ap::method<node>(ap::types_of<node>(X))
				!= ap::method_kind::finite) return {};
			const tref r = ap::eliminate_block<node>(
				ap::simplified_and_join<node>(ms), X, c);
			if (ap::holds_surviving_binder<node>(r, X)) return {};
			return r;
		} },
		{ "count", [](clause ms, block X, ctx) {
			return detail::by_count<node>(ms, X); } },
	};
	return all;
}

// --- what a formula holds ------------------------------------------------------

/// The most quantifiers of @p n one inside another.
template <NodeType node>
size_t projector<node>::depth(tref n) {
	subtree_unordered_map<node, size_t> found;
	auto every = [](tref) { return true; };
	auto up = [&found](tref m) {
		size_t d = 0;
		for (tref k : tau::get(m).children())
			if (const auto it = found.find(k); it != found.end())
				d = std::max(d, it->second);
		found.emplace(m, d + is_quantifier<node>(m));
	};
	pre_order<node>(n).visit_unique(every, while_is_formula<node>, up);
	return found.at(n);
}

template <NodeType node>
size_t projector<node>::disjunctions(tref n, const ap::block& X) {
	const bool some = is_child<node>(n, tau::wff_or);
	if (!some && !is_child<node>(n, tau::wff_and)) return 0;
	if (!ap::fv_meets<node>(n, X)) return 0;
	size_t c = some;
	for (tref m : ap::members<node>(n)) c += disjunctions(m, X);
	return c;
}

template <NodeType node>
typename projector<node>::measure projector<node>::measured(const ap::block& X,
	tref b)
{
	return { X.size() + depth(b), disjunctions(b, X),
		ap::formula_size<node>(b) };
}

/// The clauses that the disjunctions of @p ms around @p x split into, or the
/// largest number.
template <NodeType node>
size_t projector<node>::cases(tref x, const trefs& ms) {
	constexpr size_t most = std::numeric_limits<size_t>::max();
	size_t n = 1;
	for (tref m : ms) {
		if (!is_child<node>(m, tau::wff_or) || !ap::free_in<node>(m, x)) continue;
		const size_t k = ap::members<node>(m).size();
		n = n > most / k ? most : n * k;
	}
	return n;
}

/// First the variable that leaves the fewest cases, then the one that meets
/// the fewest others, then the one in the fewest members of @p ms.
template <NodeType node>
ap::block projector<node>::in_order(const ap::block& X, const trefs& ms) {
	std::vector<std::pair<std::array<size_t, 3>, tref>> keyed;
	for (tref x : X) {
		size_t held = 0;
		ap::block met;
		for (tref m : ms) {
			if (!ap::free_in<node>(m, x)) continue;
			++held;
			for (tref y : ap::fv_intersect<node>(m, ap::without<node>(X, met)))
				met.push_back(y);
		}
		keyed.push_back({ { cases(x, ms), met.size(), held }, x });
	}
	std::ranges::stable_sort(keyed, {},
		&std::pair<std::array<size_t, 3>, tref>::first);
	ap::block out;
	for (const auto& k : keyed) out.push_back(k.second);
	return out;
}

// --- the steps ------------------------------------------------------------------

template <NodeType node>
template <bool conj>
std::optional<tref> projector<node>::each(std::vector<ap::part<node>> ps,
	bool costly)
{
	std::vector<std::pair<tref, ap::block>> todo;
	for (auto& p : ps) todo.emplace_back(
		ap::simplified_and_join<node>(p.conjuncts), std::move(p.vars));
	// One part can decide them all, so the small ones go first.
	std::ranges::stable_sort(todo, {}, [](const auto& p) {
		return ap::formula_size<node>(p.first); });
	ap::join_builder<node, conj> joined;
	bool open = false;
	for (const auto& [b, X] : todo) {
		const auto r = project(X, b, costly);
		if (r) { if (joined.insert(*r)) return joined.result(); }
		// Another part can still be false, and then all of them are.
		else if (conj) open = true;
		else return {};
	}
	if (open) return {};
	return joined.result();
}

/// One case for each value of @p x.
template <NodeType node>
tref projector<node>::values(const ap::block& X, tref b, tref x) {
	const size_t type = tau::get(x).get_ba_type();
	const ap::block rest = ap::without<node>(X, { x });
	ap::join_builder<node, false> some;
	for (tref v = pack_first_value<node>(type); v; ) {
		if (ap::call_should_stop<node>()) return ap::rewrap<node>(b, X);
		const tref at = ap::simplify<node>(ap::subst_var<node>(b, x, v,
			ap::regime::backed), ap::regime::backed, rest);
		// A quantified part that held x can be readable now.
		if (some.insert(*project(rest, (*this)(at)))) break;
		const auto next = pack_next_value<node>(type, v);
		DBG(assert(next);)
		v = next.value_or(nullptr);
	}
	return some.result();
}

template <NodeType node>
std::optional<tref> projector<node>::step(const ap::block& X, tref b, bool costly) {
	auto refused = [&]() -> std::optional<tref> {
		if (!costly) return {};
		return ap::rewrap<node>(b, X);
	};
	for (size_t t : ap::types_of<node>(X)) {
		if (t == untyped_type_id<node>())
			ap::fail<node>(ap::untyped_block_failure);
		if (!pack_type_is_atomless<node>(t) && !pack_type_is_finite<node>(t)
			&& !pack_type_is_non_aba_omcat<node>(t)) return refused();
	}

	const trefs ms = ap::members<node>(b);
	if (is_child<node>(b, tau::wff_or)) {
		std::vector<ap::part<node>> ps;
		for (tref m : ms) ps.push_back({ { m }, X });
		return each<false>(std::move(ps), costly);
	}
	if (auto ps = ap::parts<node>(ms, X); ps.size() > 1)
		return each<true>(std::move(ps), costly);

	// The moves that take a variable away and copy nothing.
	if (const tref r = ap::delete_unate_binders<node>(b, X); r != b)
		return project(X, r, costly);
	ap::ctx<node> c = ap::ctx<node>::for_component(X, false);
	for (tref x : X)
		if (const auto r = ap::try_witness<node>(x, b, c))
			return project(ap::without<node>(X, { x }), (*this)(*r), costly);

	trefs plain, open;
	for (tref m : ms)
		(is_child<node>(m, tau::wff_or) ? open : plain).push_back(m);
	// A clause: what the methods for a block take whole.
	if (std::ranges::all_of(open, [&X](tref m) {
		return ap::is_negative_tree<node>(m)
			&& !ap::is_mixed_tree<node>(m, X); }))
	{
		auto counts = [](tref n) { return ap::holds_anywhere<node>(n,
			[](tref m) { return is_non_boolean_term<node>(m); }); };
		for (const auto& a : asked)
			// A count puts arithmetic where the next variable stands.
			if (const auto r = a.ask(ms, X, c);
				r && (costly || !counts(*r) || counts(b)))
					return ap::prepare_terms<node>(*r);
		const auto by = ap::method<node>(ap::types_of<node>(X));
		if (by == ap::method_kind::atomless || by == ap::method_kind::omcat)
			if (const tref r = ap::eliminate_block<node>(b, X, c);
				!ap::holds_surviving_binder<node>(r, X)) return r;
	}

	const ap::block order = in_order(X, ms);
	if (X.size() > 1) for (tref x : order) {
		trefs with, rest;
		for (tref m : ms) (ap::free_in<node>(m, x) ? with : rest).push_back(m);
		const auto r = project({ x }, ap::simplified_and_join<node>(with), false);
		if (!r) continue;
		rest.push_back(*r);
		return project(ap::without<node>(X, { x }),
			ap::simplified_and_join<node>(rest), costly);
	}

	// The general step: the values of a variable or the cases of the least
	// disjunction, whichever are fewer.
	if (costly) for (tref x : order) {
		const size_t type = tau::get(x).get_ba_type();
		const size_t width = pack_modular_width<node>(type);
		const bool few = width && width < std::numeric_limits<size_t>::digits
			&& size_t{1} << width <= cases(x, ms);
		if ((open.empty() || few) && pack_first_value<node>(type)
			&& !detail::applied<node>(b, x)) return values(X, b, x);
	}
	if (open.empty()) return refused();
	if (!plain.empty())
		if (const auto r = project(X, ap::simplified_and_join<node>(plain), false);
			r && tau::get(*r).equals_F()) return r;
	const auto least = std::ranges::min_element(open, {}, [](tref m) {
		return ap::formula_size<node>(m); });
	const tref split = *least;
	open.erase(least);
	std::vector<ap::part<node>> ps;
	for (tref m : ap::members<node>(split))
		ps.push_back({ ap::concat(trefs{ m }, plain, open), X });
	return each<false>(std::move(ps), costly);
}

template <NodeType node>
std::optional<tref> projector<node>::project(ap::block X, tref b, bool costly) {
	check_limits();
	X = ap::fv_intersect<node>(b, X);
	if (X.empty()) return b;
	const tref whole = ap::rewrap<node>(b, X);
	if (ap::call_should_stop<node>())
		return costly ? std::optional<tref>(whole) : std::nullopt;
	const std::pair<tref, bool> key{ whole, costly };
	if (const auto it = rows.find(key); it != rows.end()) return it->second;
	DBG(const measure here = measured(X, b);)
	DBG(assert(!above || here < *above);)
	DBG(const scoped_value inside(above, here);)
	const size_t cut = ap::taint_count<node>();
	const auto r = step(X, b, costly);
	// What a limit cut short is no answer to keep.
	if (ap::taint_count<node>() == cut) rows.emplace(key, r);
	return r;
}

/// The run of equal quantifiers at @p head, its matrix first.
template <NodeType node>
tref projector<node>::process(tref head) {
	if (const auto it = heads.find(head); it != heads.end()) return it->second;
	const size_t cut = ap::taint_count<node>();
	const ap::run<node> q = ap::collect_run<node>(head);
	const bool all = q.kind == tau_term_bdd<node>::all;
	tref b = (*this)(q.matrix);
	if (all) b = ap::canonically_factored_neg<node>(b);
	b = *project(q.vars, b);
	if (all) b = ap::canonically_factored_neg<node>(b);
	if (!ap::call_failed()) b = ap::decide_leftovers<node>(b);
	if (ap::taint_count<node>() == cut) heads.emplace(head, b);
	return b;
}

template <NodeType node>
tref projector<node>::operator()(tref phi) {
	auto down = [](tref m) { return m; };
	// The node of a quantifier is not entered, and the one around it is: so
	// `up` meets each run at its head, before anything is done inside it.
	auto enter = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m); };
	auto up = [this](tref m) -> tref {
		if (is_child_quantifier<node>(m)) return process(m);
		if (is_child<node>(m, tau::wff_and))
			return ap::simplified_and_join<node>(ap::members<node>(m));
		if (is_child<node>(m, tau::wff_or))
			return ap::simplified_or_join<node>(trefs{ m });
		return m;
	};
	return pre_order<node>(phi).apply_unique_pure(down, enter, up);
}

// --- a whole formula --------------------------------------------------------------

template <NodeType node>
result<tref> normalize(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	tref phi = tau::trim_right_sibling(fm);
	if (tau::get(phi).find_top([](tref n) {
		const auto& t = tau::get(n);
		return is_temporal_quantifier<node>(n) || t.is(tau::constraint)
			|| t.is(tau::capture) || t.is(tau::ref); }))
				return r.with_value(fm);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	[[maybe_unused]] pack_own_width_scopes<node> own_widths;

	// One spelling for each literal, and the quantifiers over functions out.
	TAU_TRY(phi, second_order::eliminate_operators<node>(phi));
	phi = ap::normalize_operators<node>(
		ap::resolve_functional_quantifiers_plain<node>(
			ap::canonicalise_binder_ids<node>(phi)));
	if (second_order::has_application<node>(phi)) {
		TAU_TRY(phi, second_order::eliminate_functions<node>(phi));
		phi = ap::canonicalise_binder_ids<node>(phi);
	}
	auto spelled = [](tref n) {
		return ap::simplify<node>(ap::to_canonically_factored_nnf<node>(n),
			ap::regime::plain, {}, true); };
	phi = spelled(ap::one_order_of_sides<node>(phi));
	if (const tref n = ap::eliminate_by_substitution<node>(phi); n != phi)
		phi = ap::simplify<node>(n);
	if (const tref n = ap::calls_at_corners<node>(phi); n != phi)
		phi = spelled(ap::resolve_functional_quantifiers_plain<node>(
			ap::canonicalise_binder_ids<node>(n)));

	projector<node> elements;
	phi = elements(ap::prepare_terms<node>(
		ap::canonicalise_binder_ids<node>(phi)));
	if (ap::call_failed())
		return r.with_error(ap::call_failure().kind, ap::call_failure().message);
	phi = ap::decide_leftovers<node>(ap::simplify<node>(
		ap::one_order_of_sides<node>(phi), ap::regime::backed));
	if (!ap::call_cut_off().empty())
		r.warning(ap::call_cut_off(), {{ label::timeout, size_t{0} }});

	phi = ap::canonicalise_binder_ids<node>(ap::fold_degenerate_binders<node>(
		fuse_constants<node>(term_handle<node>::convert_to_tau_terms(phi))));
	return r.with_value(to_nnf<node>(ap::resorted<node>(phi)));
}

} // namespace idni::tau_lang::decision_loop

#endif // __IDNI__TAU__DECISION_LOOP_TMPL_H__
