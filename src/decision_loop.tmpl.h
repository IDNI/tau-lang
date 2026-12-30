// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file decision_loop.tmpl.h
 * @brief Template implementations for decision_loop.h.
 *
 * No rule is written here. The certificates are those of
 * anti_prenex/eliminate/, the free moves those of anti_prenex/witness/ and
 * anti_prenex/driver/, the rules for functions those of second_order/, and the
 * loop says in which order they are asked and what is done where none of them
 * fits.
 */

#ifndef __IDNI__TAU__DECISION_LOOP_TMPL_H__
#define __IDNI__TAU__DECISION_LOOP_TMPL_H__
#include "decision_loop.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <functional>
#include <limits>
#include <set>
#include <string_view>

#include "boolean_algebras/ba_pack_traits.h"
#include "bounded_call.h"
#include "global_limits.h"
#include "scoped_value.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang::decision_loop {

// --- the certificates ---------------------------------------------------------

namespace detail {

template <NodeType node>
std::optional<tref> condition(std::optional<ap::element_solution>&& s) {
	return s ? std::optional<tref>(s->condition) : std::nullopt;
}

/// The equations of @p clause projected, and each inequation alone where they
/// compete for no atom. Where they do, the atoms are counted if @p compete. That
/// is a question for a finite type: without atoms nothing competes, and to ask
/// whether a constant is 0 can be a game there.
template <NodeType node>
std::optional<tref> by_count(const trefs& clause, const ap::block& X,
	bool compete)
{
	using tau = tree<node>;
	using B = tau_term_bdd<node>;
	const size_t type = tau::get(X.front()).get_ba_type();
	if (ap::types_of<node>(X).size() > 1 || !pack_type_is_finite<node>(type))
		return {};
	const ap::competing_detail::counter<node> count{ X, type,
		pack_modular_width<node>(type) };
	typename B::refs fs, gs;
	const auto outside = count.read(clause, fs, gs);
	if (!outside) return {};
	const auto f = B::bdd_or_many(std::move(fs));
	const bool alone = count.independent(f, gs, true).value_or(false);
	if (alone == compete) return {};
	// There are fewer ways to share out the atoms than values of the block
	// up to about this many inequations. The ways are also listed without a
	// look at the limits: with eleven inequations that is a moment, with
	// sixteen it would not end. The values look at the limits at each case.
	if (compete && (gs.size() > 11
		|| gs.size() * gs.size() > 2 * count.width * X.size())) return {};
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
		const tref f = so::is_application<node>(m)
			? so::applied_variable<node>(m) : nullptr;
		return f && tree<node>::subtree_equals(f, x);
	});
}

/// A formula that the loop leaves as it is: a temporal operator, a time
/// constraint, a call of a definition.
template <NodeType node>
bool is_unread(tref n) {
	const auto& t = tree<node>::get(n);
	return is_temporal_quantifier<node>(n) || t.is(tree<node>::constraint)
		|| (t.is(tree<node>::ref) && !so::is_application<node>(n)
			&& !so::is_operator_call<node>(n));
}

/// Does a variable of @p X stand in such a part of @p b?
template <NodeType node>
bool meets_unread(tref b, const ap::block& X) {
	return ap::holds_anywhere<node>(b, [&X](tref m) {
		return is_unread<node>(m) && ap::fv_meets<node>(m, X); });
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
		{ "one by one", [](clause ms, block X, ctx) {
			return detail::by_count<node>(ms, X, false); } },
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
			return detail::by_count<node>(ms, X, true); }, true },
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

/// The variables that no arithmetic reads come first in a formula that is read,
/// as in `push_ex_block`.
template <NodeType node>
ap::ctx<node> projector<node>::context(const ap::block& X, tref b) const {
	if (!written) return ap::ctx<node>::for_component(X, false);
	subtree_unordered_set<node> arithmetic;
	ap::connected_components<node>(X, b, &arithmetic);
	auto c = ap::ctx<node>::for_component(
		ap::expansion_order<node>(X, b, arithmetic),
		(*written)(ap::rewrap<node>(b, X)), arithmetic);
	c.kf = *written;
	return c;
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
	trefs plain, open;
	for (tref m : ms)
		(is_child<node>(m, tau::wff_or) ? open : plain).push_back(m);
	// A clause: what the methods for a block take whole.
	const bool clause = std::ranges::all_of(open, [&X](tref m) {
		return ap::is_negative_tree<node>(m)
			&& !ap::is_mixed_tree<node>(m, X); });
	ap::ctx<node> c = context(X, b);
	// It has a witness pass of its own, and its answer is the one that is read.
	if (clause && written) {
		const tref r = ap::eliminate_block<node>(b, c.P, c);
		if (!costly && ap::holds_surviving_binder<node>(r, X)) return {};
		return r;
	}
	for (tref x : X)
		if (const auto r = ap::try_witness<node>(x, b, c))
			return project(ap::without<node>(X, { x }), (*this)(*r), costly);
	if (clause) {
		auto counts = [](tref n) { return ap::holds_anywhere<node>(n,
			[](tref m) { return is_non_boolean_term<node>(m); }); };
		// A count puts arithmetic where the next variable stands.
		const bool count = costly || counts(b);
		for (const auto& a : asked) {
			if (a.counts && !count) continue;
			if (const auto r = a.ask(ms, X, c); r && (count || !counts(*r)))
				return ap::prepare_terms<node>(*r);
		}
	}
	// An order reads the disjunctions around its comparisons too, at a price for
	// each comparison and not for each case.
	const auto by = ap::method<node>(ap::types_of<node>(X));
	if (clause ? by == ap::method_kind::atomless || by == ap::method_kind::omcat
		: X.size() == 1
			&& ap::junctions_detail::cases_outnumber_points<node>(ms, X))
		if (const tref r = ap::eliminate_block<node>(b, X, c);
			!ap::holds_surviving_binder<node>(r, X)) return r;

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
	ap::run<node> q = ap::collect_run<node>(head);
	const bool all = q.kind == tau_term_bdd<node>::all;
	q.matrix = (*this)(q.matrix);
	tref b = q.matrix;
	if (written && detail::meets_unread<node>(b, q.vars))
		b = ap::process_block<node>(q, *written);
	else {
		if (all) b = ap::canonically_factored_neg<node>(b);
		b = *project(q.vars, b);
		if (all) b = ap::canonically_factored_neg<node>(b);
	}
	// In a formula that is read they are decided once, at its end.
	if (!written && !ap::call_failed()) b = ap::decide_leftovers<node>(b);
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

template <NodeType node>
tref project_elements(tref phi, const ap::keep_functional_fn<node>& kf) {
	projector<node> p;
	p.written = &kf;
	return p(ap::prepare_terms<node>(ap::canonicalise_binder_ids<node>(phi)));
}

// --- functions -------------------------------------------------------------------

inline so::fid function_loop::operator()(so::fid phi) {
	// Some rows do more in a sentence, whose answer nobody reads as a formula. A
	// request says so to them, and this one has nothing else to do.
	if (g.fv(phi).empty()) eliminate_all(g.T());
	return so::once<so::fid>([&](so::fid x, auto& self) -> so::fid {
		const so::fnode& n = g.f(x);
		if (!n.binds()) return g.over(x, self);
		const so::fid body = self(n.ch[0]);
		so::vidset fs;
		so::vids xs;
		for (so::vid v : n.vars) {
			if (g.is_fn(v)) fs.insert(v);
			else xs.push_back(v);
		}
		if (fs.empty()) return g.quant(n.k, xs, body);
		const bool all = n.k == so::fk::all;
		const auto r = project({ std::move(fs), all ? g.neg(body) : body });
		if (!r) return g.quant(n.k, n.vars, body);
		return g.quant(n.k, xs, all ? g.neg(*r) : *r);
	})(phi);
}

inline std::optional<so::fid> function_loop::project(so::quantified b) {
	DBG(assert(!above || measured(b) < *above);)
	so::vids front;
	so::after a;
	do {
		check_limits();
		a = round(b, front);
	} while (a == so::after::again);
	if (a == so::after::refused) return {};
	if (front.empty()) return b.phi;
	return op.narrowed(g.ex(front, b.phi), so::ops::scopes::shared);
}

/// The table once. An `ex` that stands before the functions goes to @p front.
inline so::after function_loop::round(so::quantified& b, so::vids& front) {
	using enum so::after;
	for (const auto& r : rules()) {
		if ((r.on && !(o.*r.on)) || (r.when && !r.when(*this, b))) continue;
		DBG(const so::quantified was = b;)
		const std::string_view name = r.name;
		so::after a = next;
		if (name == "parts") {
			DBG(const scoped_value inside(above, measured(b));)
			a = so::by_parts(*this, b);
		} else if (name == "ex in front") a = to_front(b, front) ? again : next;
		else if (name == "lifting") a = lifting(b, front);
		else a = (this->*r.apply)(b);
		// The value that it names is chosen before the functions.
		if (name == "flatten" && a == again) to_front(b, front);
		DBG(assert(a != again || measured(b) < measured(was));)
		DBG(assert(a != next || b.phi == was.phi || measured(b) <= measured(was));)
		if (a != next) return a;
	}
	return refused;
}

inline bool function_loop::to_front(so::quantified& b, so::vids& front) {
	const so::fnode& n = g.f(b.phi);
	if (n.k != so::fk::ex) return false;
	front.insert(front.end(), n.vars.begin(), n.vars.end());
	b.phi = n.ch[0];
	return true;
}

/// To @p front goes every `ex` over an argument that no `all` encloses.
inline so::after function_loop::lifting(so::quantified& b, so::vids& front) {
	so::binders_apart names(g, op);
	b.phi = names.run(b.phi);
	// Only the last row does without a name of its own for each quantifier.
	if (op.meets(g.fv(b.phi), names.shared)) return (this->*rules().back().apply)(b);
	const size_t before = front.size();
	b.phi = names.lifted(b.phi, op.argument_vars(b.phi, b.F), front);
	return front.size() == before ? so::after::next : so::after::again;
}

inline function_loop::measure function_loop::measured(const so::quantified& b) {
	so::vidset functions;
	std::vector<std::array<size_t, 3>> calls;
	std::vector<size_t> around;
	/// The quantifiers around a place: over an argument, and the others.
	struct place { size_t over = 0, beside = 0; };
	auto count = [&](so::tid t, place at) {
		around.push_back(at.over + at.beside);
		for (so::tid a : op.apps_of(t, b.F)) {
			functions.insert(g.t(a).a);
			std::set<so::tid> inner;
			for (so::tid c : g.t(a).ch)
				for (so::tid i : op.apps_of(c, b.F)) inner.insert(i);
			calls.push_back({ at.over, at.beside, inner.size() });
		}
	};
	auto parts = [&](so::fid x, place at) {
		std::set<std::pair<so::tid, bool>> seen;
		auto read = [&](auto& self, so::tid t, bool neg) -> void {
			if (!seen.emplace(t, neg).second) return;
			const so::tnode& n = g.t(t);
			if (n.k == so::tk::neg) self(self, n.ch[0], !neg);
			else if (n.k == (neg ? so::tk::conj : so::tk::disj))
				for (so::tid c : n.ch) self(self, c, neg);
			else count(t, at);
		};
		// Over one atom `t != 0` is written as `t' = 0`.
		read(read, g.f(x).a, g.f(x).k == so::fk::ne0 && g.C.bits() == 1);
	};
	auto read = [&](auto& self, so::fid x, place at) -> void {
		const so::fnode& n = g.f(x);
		if (n.is_atom()) return parts(x, at);
		if (n.binds()) {
			const so::vidset in = op.argument_vars(n.ch[0], b.F);
			for (so::vid v : n.vars) ++(in.contains(v) ? at.over : at.beside);
		}
		if (n.ch.empty()) around.push_back(at.over + at.beside);
		for (so::fid c : n.ch) self(self, c, at);
	};
	read(read, b.phi, {});
	std::ranges::sort(calls, std::greater{});
	std::ranges::sort(around, std::greater{});
	return { functions.size(), std::move(calls), std::move(around) };
}

namespace detail {

/// The quantifier @p n over a function without functions; @p names counts the
/// new names.
template <NodeType node>
result<tref> without_functions(tref n, size_t& names,
	const so::elimination_options& o)
{
	using tau = tree<node>;
	std::set<size_t> types;
	for (tref q : tau::get(n).select_all(is_quantifier<node>))
		if (const tref v = tau::get(q).first();
			so::application_of<node>(tau::get(q).second(), v))
				types.insert(tau::get(v).get_ba_type());
	// It has the message for a type that is no Boolean algebra.
	if (!std::ranges::all_of(types, [](size_t t) {
		return pack_type_is_atomless<node>(t) || pack_type_is_finite<node>(t); }))
			return so::detail::eliminate_in<node>(n, names);
	n = so::detail::names_apart<node>(tau::trim_right_sibling(n), names);
	for (size_t type : types) {
		so::detail::translation<node> read(type, names);
		read.read_heads(n);
		read.closed = get_free_vars<node>(n).empty();
		const so::fid phi = read.formula(n);
		n = read.back(function_loop(read.g, o)(phi));
	}
	// What stands in a term or an atom that is not read.
	result<tref> r;
	return r.with_value(so::detail::expand_functions<node>(n, names));
}

} // namespace detail

template <NodeType node>
result<tref> project_functions(tref phi, const so::elimination_options& o) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(phi, so::resolve_values<node>(phi));
	// An element that is applied at its letters is read by that pass alone.
	if (tau::get(phi).find_top(so::detail::applies_letters<node>)) {
		TAU_TRY(phi, so::eliminate_functions<node>(phi));
		return r.with_value(phi);
	}
	auto binds = [](tref n) {
		const auto& q = tau::get(n)[0];
		return so::application_of<node>(q.second(), q.first()) != nullptr;
	};
	auto eliminate = [&o](tref n, size_t& names) {
		return detail::without_functions<node>(n, names, o); };
	return so::detail::eliminate_blocks<node>(phi, std::move(r), binds,
		is_temporal_quantifier<node>, eliminate);
}

// --- a whole formula --------------------------------------------------------------

template <NodeType node>
result<tref> normalize(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	tref phi = tau::trim_right_sibling(fm);
	if (tau::get(phi).find_top([](tref n) {
		return tau::get(n).is(tau::capture) || detail::is_unread<node>(n); }))
			return r.with_value(fm);
	const ap::call_scope call(ap::time_limit_sec
		? std::chrono::steady_clock::duration(
			std::chrono::seconds(ap::time_limit_sec))
		: std::chrono::steady_clock::duration::max());
	[[maybe_unused]] pack_own_width_scopes<node> own_widths;

	// One spelling for each literal, and the quantifiers over functions out.
	TAU_TRY(phi, so::eliminate_operators<node>(phi));
	phi = ap::normalize_operators<node>(
		ap::resolve_functional_quantifiers_plain<node>(
			ap::canonicalise_binder_ids<node>(phi)));
	if (so::has_application<node>(phi)) {
		TAU_TRY(phi, project_functions<node>(phi));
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
	phi = ap::decide_leftovers<node>(ap::simplify<node>(
		ap::one_order_of_sides<node>(phi), ap::regime::backed));
	if (ap::call_failed())
		return r.with_error(ap::call_failure().kind, ap::call_failure().message);
	if (ap::time_limit_expired())
		r.warning("the decision loop hit its time limit; a quantifier may be "
			"left", {{ label::limit, ap::time_limit_sec }});
	else if (!ap::call_cut_off().empty())
		r.warning(ap::call_cut_off(), {{ label::timeout, size_t{0} }});

	phi = ap::canonicalise_binder_ids<node>(ap::fold_degenerate_binders<node>(
		fuse_constants<node>(term_handle<node>::convert_to_tau_terms(phi))));
	// The join of a sum over all x has no expansion: `fex x (x + y)` goes to its owner.
	phi = decide_closed_functional_parts<node>(phi);
	return r.with_value(to_nnf<node>(ap::resorted<node>(phi)));
}

// --- beside the other way -----------------------------------------------------------

namespace detail {

/// The answer of @p work. What it leaves for the end of the command goes to
/// @p told, the reports that wait, and to @p late, the message of the first time that ran
/// out. It would stand there beside an answer that is not the one of @p work.
template <typename Work>
auto set_aside(Work&& work, report& told, std::string& late) {
	const scoped_value waiting(pending_report(), report{});
	auto answer = [&] {
		const time_budget_handled own;
		auto a = work();
		late = time_budget_exhausted();
		return a;
	}();
	told = take_pending_report();
	return answer;
}

} // namespace detail

template <NodeType node>
result<tref> decide_rest(tref left) {
	using tau = tree<node>;
	result<tref> r;
	// Past a time that the user set nothing more is asked, and the refusal of a
	// constant of type tau is the answer (decision_of).
	if (!tau::get(left).find_top(is_logical_or_functional_quant<node>)
		|| !time_budget_exhausted().empty()
		|| (holds_tau_value<node>(left)
			&& has_nested_tau_refusal(pending_report())))
				return r.with_value(left);
#ifdef TAU_CACHE
	static const normalization_cache<node> cache;
	if (const auto hit = cache.find(left, r.report())) return r.with_value(*hit);
#endif // TAU_CACHE
	tref answer = left;
	std::string limit; // the message of a time that ran out
	[[maybe_unused]] bool cut = false;
	{
		// This name in a report marks a question that went on to the loop.
		auto sg = r.open("decision_loop");
		report told;
		auto by = detail::set_aside([left] {
			[[maybe_unused]] pack_own_width_scopes<node> own_widths;
			return pack_ask_over_carriers<node>(left, [](tref q) {
				return decision_loop::normalize<node>(q); });
		}, told, limit);
		if (limit.empty()) limit = time_limit_message(by.report());
		cut = !limit.empty() || report_has_attr(by.report(), label::timeout);
		told.demote_errors_to_warnings();
		if (by.has_value() && (tau::get(by.value()).equals_T()
			|| tau::get(by.value()).equals_F()))
		{
			answer = by.value();
			r.merge(std::move(by));
		} else {
			append_rejected_candidate(told, "the loop leaves the formula "
				"undecided", tau::get(left).to_str(), std::move(by).report());
			// A caller that goes on without an answer prints what it printed.
			hide_scope_messages(told, "", [](const std::string&) {});
		}
		r.append(std::move(told));
	}
	// A stop that the work took for an end is no answer to keep.
	check_limits();
#ifdef TAU_CACHE
	if (!cut) cache.keep(left, answer, r.report());
#endif // TAU_CACHE
	if (answer == left && !limit.empty()) return r.with_error(code::solver_error, limit);
	return r.with_value(answer);
}

template <NodeType node>
result<tref> verdict(tref fm) {
	result<tref> r;
	TAU_TRY(const tref left, normalize_non_temp<node>(fm));
	TAU_TRY(const tref answer, decide_rest<node>(left));
	return r.with_value(answer);
}

template <typename First, typename Second>
auto in_turns(First&& first, Second&& second, size_t turn) {
	DBG(assert(turn);)
	for (bool other = false;; other = !other, turn *= 2) {
		size_t left = turn;
		const auto* const around = answered_another_way;
		const std::function<bool()> over = [&] {
			if (left && (!--left || (around && (*around)()))) left = 0;
			return !left;
		};
		try {
			const question_answered_scope stop(over);
			auto answer = other ? second() : first();
			// Some work ends early where it may not throw, and what it gives
			// then is no answer.
			if (left) return answer;
		} catch (const question_answered&) {}
		// The question around this one can be answered too.
		check_limits();
	}
}

} // namespace idni::tau_lang::decision_loop

#endif // __IDNI__TAU__DECISION_LOOP_TMPL_H__
