// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_solver.tmpl.h
 * @brief qlt's solver for pure ordering systems, which the BA-level
 *        solve_inequality_system cannot handle.
 *
 * Included from qlt_descriptor.tmpl.h and qlt_codegen.tmpl.h.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_SOLVER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_SOLVER_TMPL_H__

#include "boolean_algebras/qlt/qlt.h"
#include "boolean_algebras/qlt/qlt_qe.tmpl.h"
#include "solver_types.h"

namespace idni::tau_lang {

// Pick a concrete witness rational from the first non-empty, non-symbolic
// piece. Returns nullopt if none found.
template <NodeType node>
std::optional<qlt_rational> qlt_pick_witness(const qlt& interval) {
	for (const auto& p : interval.pieces) {
		const auto& lo = p.lo.val;
		const auto& hi = p.hi.val;
		if (lo.is_sym() || hi.is_sym()) continue;
		if (lo.is_neg_inf() && hi.is_pos_inf()) return qlt_rational(0, 1);
		// A ray takes the point one past its endpoint.
		if (lo.is_neg_inf() && hi.is_finite())
			return hi.add(qlt_rational(-1, 1));
		if (lo.is_finite() && hi.is_pos_inf())
			return lo.add(qlt_rational(1, 1));
		// both finite
		if (lo == hi) {
			if (p.lo.bound == qlt_bound::CLOSED && p.hi.bound == qlt_bound::CLOSED)
				return lo;
			continue; // empty degenerate interval
		}
		// the simplest rational of the gap: a value picked again and
		// again from a gap that narrows must not double in size
		if (auto m = lo.simplest_between(hi)) return m;
		continue;
	}
	return {};
}

// Joint solver for a conjunction of atoms `a op b`, each side a qlt variable,
// a finite singleton constant or typed 0 / 1, and op one of <, <=, >, >=, =,
// != or a negation of one. Over the dense order (Q,<) such a system is
// decided and solved as a whole:
//   1. `<` / `<=` atoms become strict / non-strict edges, `=` a non-strict
//      edge each way, and distinct constants are chained by strict edges in
//      their numeric order;
//   2. the transitive closure (keeping the strongest edge kind) is
//      unsatisfiable iff some node reaches itself strictly; nodes reaching
//      each other are forced equal and form one class;
//   3. `!=` inside one class is unsatisfiable; any other disequality holds
//      because distinct classes get distinct values;
//   4. classes are assigned in topological order: a constant class keeps its
//      value, any other class takes an unused rational strictly above every
//      earlier class that reaches it and strictly below every constant it
//      reaches (non-empty by density; the closure guarantees lower < upper).
// Anything outside this fragment declines with nullopt, as does an
// unsatisfiable system; qlt_point_search then decides. Disequalities this
// reader cannot parse are skipped (see below), so its model is checked
// against every atom.
namespace qlt_dlo_detail {

// Strength of the order relation between two nodes; a larger value is
// stronger, so the closure keeps the max.
enum class rel : uint8_t { none = 0, le = 1, lt = 2 };

// A rational strictly inside (lo, hi), not in `used`: qlt_pick_point.
inline std::optional<qlt_rational> pick_between(
	const std::optional<qlt_rational>& lo,
	const std::optional<qlt_rational>& hi,
	const std::vector<qlt_rational>& used)
{
	return qlt_pick_point(lo, hi, used);
}

} // namespace qlt_dlo_detail

// Solves a pure DLO ordering system jointly (see above): a model mapping
// each variable's bf node to a singleton qlt constant of options.type_id, or
// nullopt when it declines.
template <NodeType node>
static std::optional<solution<node>> qlt_dlo_order_solve(
	const inequality_system<node>& sys, const solver_options& options)
{
	using tau = tree<node>;
	using namespace qlt_dlo_detail;

	// Nodes: variables (keyed by their bf node, as get_variables returns
	// them) and distinct finite constants.
	std::vector<tref> node_var;                        // nullptr: constant
	std::vector<std::optional<qlt_rational>> node_val; // nullopt: variable
	std::vector<qlt_rational> csts;
	auto var_node = [&](tref v) {
		for (size_t j = 0; j < node_var.size(); ++j)
			if (node_var[j] && (node_var[j] == v
				|| tau::get(node_var[j]) == tau::get(v))) return j;
		node_var.push_back(v), node_val.push_back(std::nullopt);
		return node_var.size() - 1;
	};
	auto cst_node = [&](const qlt_rational& c) {
		for (size_t j = 0; j < node_val.size(); ++j)
			if (node_val[j] && *node_val[j] == c) return j;
		csts.push_back(c);
		node_var.push_back(nullptr), node_val.push_back(c);
		return node_val.size() - 1;
	};
	// Typed 0 / 1 act as the -inf / +inf ends of the order (as in
	// qlt_dlo_qe_interval); no model value is ever one of them.
	constexpr size_t NEG_INF = SIZE_MAX, POS_INF = SIZE_MAX - 1;
	// Finite endpoints of the constants of skipped disequalities: model
	// values avoid them (see below).
	std::vector<qlt_rational> avoid;
	auto collect_endpoints = [&](tref n) {
		for (tref k : tau::get(n).select_all(is<node, tau::ba_constant>)) {
			auto cv = tau::get(k).get_ba_constant();
			if (!std::holds_alternative<qlt>(cv)) continue;
			for (const auto& p : std::get<qlt>(cv).pieces)
				for (const auto& e : { p.lo.val, p.hi.val })
					if (e.is_finite()) avoid.push_back(e);
		}
	};
	// A side is a variable or a finite singleton qlt constant.
	auto side = [&](tref s) -> std::optional<size_t> {
		const auto& t = tau::get(s);
		if (!t.is(tau::bf) || !t.has_child()) return std::nullopt;
		const auto& c = t[0];
		if (c.is(tau::variable)) return var_node(s);
		// the typed 0 and 1 are the rationals 0 and 1
		auto x = qlt_rational_of<node>(c);
		if (!x) return std::nullopt;
		return cst_node(*x);
	};
	struct atom { size_t a, b; size_t op; }; // a op b, op in lt/lteq/eq/neq
	std::vector<atom> atoms;
	for (tref n : sys) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return {};
		size_t op = t[0].value.get_nt();
		tref lhs, rhs;
		bool neg = false;
		if (op == tau::wff_neg) {
			const auto& ti = tau::get(t[0].first());
			if (!ti.is(tau::wff) || !ti.has_child()) return {};
			op = ti[0].value.get_nt(), lhs = ti[0].first(), rhs = ti[0].second();
			neg = true;
		} else lhs = t[0].first(), rhs = t[0].second();
		if      (op == tau::bf_nlt)   op = tau::bf_lt,   neg = !neg;
		else if (op == tau::bf_ngt)   op = tau::bf_gt,   neg = !neg;
		else if (op == tau::bf_nlteq) op = tau::bf_lteq, neg = !neg;
		else if (op == tau::bf_ngteq) op = tau::bf_gteq, neg = !neg;
		if (op != tau::bf_lt && op != tau::bf_gt && op != tau::bf_lteq
			&& op != tau::bf_gteq && op != tau::bf_eq
			&& op != tau::bf_neq) return {};
		auto a = side(lhs), b = side(rhs);
		const bool is_neq = neg ? op == tau::bf_eq : op == tau::bf_neq;
		// A disequality normalization rendered in XOR form (`x != {c}`
		// becomes `x{c}' | x'{c} != 0`) is not read here. Skipping it is
		// safe: distinct classes get distinct values off every constant,
		// so it can fail only if its sides are forced equal, and the
		// caller verifies the model against every atom anyway.
		if ((!a || !b) && is_neq) { collect_endpoints(n); continue; }
		if (!a || !b) return {};
		// orient > and >= as < and <=
		if (op == tau::bf_gt)   op = tau::bf_lt,   std::swap(a, b);
		if (op == tau::bf_gteq) op = tau::bf_lteq, std::swap(a, b);
		// negate over a total order: !(a<b) = b<=a, !(a<=b) = b<a
		if (neg) {
			if      (op == tau::bf_lt)   op = tau::bf_lteq, std::swap(a, b);
			else if (op == tau::bf_lteq) op = tau::bf_lt,   std::swap(a, b);
			else if (op == tau::bf_eq)   op = tau::bf_neq;
			else                         op = tau::bf_eq;
		}
		if (*a >= POS_INF || *b >= POS_INF) {
			// Against an end of the order: decided for every point.
			// A violated one declines (the value may be the typed
			// 0 / 1 itself, which the fallback path can find).
			bool holds;
			if (op == tau::bf_lt) holds = *a != *b
				&& (*a == NEG_INF || *b == POS_INF);
			else if (op == tau::bf_lteq)
				holds = *a == NEG_INF || *b == POS_INF;
			else holds = (op == tau::bf_eq) == (*a == *b);
			if (!holds) return {};
			continue;
		}
		atoms.push_back({ *a, *b, op });
	}
	const size_t n = node_val.size();

	// Transitive closure of the strongest relation between nodes.
	std::vector<std::vector<rel>> r(n, std::vector<rel>(n, rel::none));
	auto add = [&](size_t a, size_t b, rel k) {
		if (r[a][b] < k) r[a][b] = k;
	};
	for (const auto& at : atoms) {
		if (at.op == tau::bf_lt) add(at.a, at.b, rel::lt);
		else if (at.op == tau::bf_lteq) add(at.a, at.b, rel::le);
		else if (at.op == tau::bf_eq)
			add(at.a, at.b, rel::le), add(at.b, at.a, rel::le);
	}
	for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < n; ++j)
		if (node_val[i] && node_val[j] && *node_val[i] < *node_val[j])
			add(i, j, rel::lt);
	for (size_t k = 0; k < n; ++k)
		for (size_t i = 0; i < n; ++i) if (r[i][k] != rel::none)
			for (size_t j = 0; j < n; ++j) if (r[k][j] != rel::none)
				add(i, j, std::max(r[i][k], r[k][j]));
	for (size_t i = 0; i < n; ++i) if (r[i][i] == rel::lt) return {};
	// Classes: nodes reaching each other (necessarily non-strictly).
	auto same = [&](size_t i, size_t j) {
		return i == j || (r[i][j] != rel::none && r[j][i] != rel::none);
	};
	for (const auto& at : atoms)
		if (at.op == tau::bf_neq && same(at.a, at.b)) return {};
	std::vector<size_t> cls(n);
	for (size_t i = 0; i < n; ++i) {
		cls[i] = i;
		for (size_t j = 0; j < i; ++j) if (same(i, j)) { cls[i] = cls[j]; break; }
	}
	// Class value when it contains a constant (at most one: two distinct
	// constants are strictly ordered, so merging them was a strict cycle).
	std::vector<std::optional<qlt_rational>> val(n);
	for (size_t i = 0; i < n; ++i)
		if (node_val[i]) val[cls[i]] = node_val[i];
	// Topological order of the representatives: by the number of classes
	// reaching them (a DAG's closure orders ancestors first).
	std::vector<size_t> reps;
	for (size_t i = 0; i < n; ++i) if (cls[i] == i) reps.push_back(i);
	std::vector<size_t> ancestors(n, 0);
	for (size_t v : reps) for (size_t u : reps)
		if (u != v && r[u][v] != rel::none) ++ancestors[v];
	std::stable_sort(reps.begin(), reps.end(), [&](size_t a, size_t b) {
		return ancestors[a] < ancestors[b]; });
	std::vector<qlt_rational> used(csts.begin(), csts.end());
	used.insert(used.end(), avoid.begin(), avoid.end());
	std::vector<bool> done(n, false);
	for (size_t v : reps) {
		std::optional<qlt_rational> lo, hi;
		for (size_t u : reps) if (done[u] && r[u][v] != rel::none)
			if (!lo || *lo < *val[u]) lo = val[u];
		if (!val[v]) {
			for (size_t c : reps)
				if (c != v && val[c] && r[v][c] != rel::none)
					if (!hi || *val[c] < *hi) hi = val[c];
			// hi is a constant, hence reached by `lo`'s class too:
			// the closure makes lo < hi (defensive check).
			if (lo && hi && !(*lo < *hi)) return {};
			val[v] = pick_between(lo, hi, used);
			if (!val[v]) return {};
			used.push_back(*val[v]);
		} else if (lo && !(*lo < *val[v])) return {};
		done[v] = true;
	}
	solution<node> result;
	for (size_t i = 0; i < n; ++i) {
		if (!node_var[i]) continue;
		qlt_piece p;
		p.lo = qlt_endpoint{*val[cls[i]], qlt_bound::CLOSED};
		p.hi = qlt_endpoint{*val[cls[i]], qlt_bound::CLOSED};
		qlt singleton{{p}};
		typename tau::constant c = qlt{singleton};
		tref witness_raw = ba_constants<node>::get(c, options.type_id);
		result[node_var[i]] = tau::get(tau::bf, witness_raw);
	}
	return result;
}

// The single-point constant of type_id holding v.
template <NodeType node>
static tref qlt_point_constant(const qlt_rational& v, size_t type_id) {
	using tau = tree<node>;
	typename tau::constant c = qlt_cells_detail::point_set(v);
	return tau::get(tau::bf, ba_constants<node>::get(c, type_id));
}

// True when every atom of sys holds with each variable at its point in s.
template <NodeType node>
static bool qlt_model_holds(const inequality_system<node>& sys,
	const solution<node>& s)
{
	using tau = tree<node>;
	auto ends = qlt_point_eval<node>::ends_of(tau::build_wff_and(
		trefs(sys.begin(), sys.end())));
	if (!ends) return false;
	qlt_point_eval<node> ev(std::move(*ends));
	for (const auto& [k, value] : s) {
		const auto& kt = tau::get(k);
		const auto& vt = tau::get(value);
		if (!kt.child_is(tau::variable) || !vt.has_child()
			|| !vt[0].is_ba_constant()) return false;
		auto c = vt[0].get_ba_constant();
		if (!std::holds_alternative<qlt>(c)) return false;
		auto x = qlt_point_of(std::get<qlt>(c));
		if (!x) return false;
		ev.env.emplace_back(kt.first(), *x);
	}
	for (tref a : sys)
		if (auto h = ev.holds(a); !h || !*h) return false;
	return true;
}

// A model of sys in points: each variable in turn tries one point of every
// cell cut by the constants' endpoints and the values chosen before it,
// simplest first. By the argument above qlt_point_eval some such choice is a
// model whenever one exists, so nullopt says that no points satisfy sys. An
// error says the search could not decide: a named endpoint, or a spent
// budget. A function or predicate symbol without a definition is the error
// satisfiability gives for it. Type checking keeps variables of other types
// out of a qlt atom, and qlt_point_eval reads every other atom of a qlt
// system, so either one reaching the search is an internal error.
template <NodeType node>
static result<std::optional<solution<node>>> qlt_point_search(
	const inequality_system<node>& sys, const solver_options& options)
{
	using tau = tree<node>;
	using eval = qlt_point_eval<node>;
	result<std::optional<solution<node>>> r;
	auto undecided = [&](const char* why, tref at) {
		return r.with_error(code::solver_error,
			std::string("UNKNOWN: the qlt point solver could not "
				"decide the system: ") + why,
			{{label::value, truncate_for_message(TAU_TO_STR(at))}});
	};
	auto internal = [&](const char* what, tref at) {
		return r.with_error(code::internal_error,
			std::string("the qlt point solver met ") + what,
			{{label::value, truncate_for_message(TAU_TO_STR(at))}});
	};
	const tref all = tau::build_wff_and(trefs(sys.begin(), sys.end()));
	// A function or predicate symbol still present has no definition that
	// applies to it: no model can be given.
	if (tref ref = tau::get(all).find_top(is<node, tau::ref>))
		return r.with_error(code::not_found, "unresolved function or "
			"predicate symbol: no definition applies to it",
			{{label::value, truncate_for_message(TAU_TO_STR(ref))}});
	auto ends = eval::ends_of(all);
	// said plainly: this is no limit to raise, and no fault of the input
	if (!ends && !eval::names_of(all).empty())
		return r.with_error(code::solver_error,
			"UNKNOWN: solve does not solve for named points yet. A "
			"named point is a rational whose value is not known, and "
			"the system compares with one",
			{{label::value, truncate_for_message(TAU_TO_STR(all))}});
	if (!ends) return undecided("a constant is not one rational", all);
	trefs vars;
	auto index_of = [&](tref v) {
		for (size_t i = 0; i < vars.size(); ++i)
			if (tau::subtree_equals(vars[i], v)) return i;
		vars.push_back(v);
		return vars.size() - 1;
	};
	// due[i]: the atoms whose last variable is the i-th, so each is
	// checked as soon as all its variables have a value
	std::vector<trefs> due(1);
	for (tref a : sys) {
		size_t last = 0;
		for (tref v : get_free_vars<node>(a)) {
			if (!eval::is_point_var(v))
				return internal("a variable of another type", a);
			last = std::max(last, index_of(v) + 1);
		}
		if (due.size() <= last) due.resize(last + 1);
		due[last].push_back(a);
	}
	due.resize(vars.size() + 1);
	eval ev(std::move(*ends));
	tref unread = nullptr;
	auto check = [&](size_t i) {
		for (tref a : due[i]) {
			auto h = ev.holds(a);
			if (!h) { if (!unread) unread = a; return false; }
			if (!*h) return false;
		}
		return true;
	};
	std::function<bool(size_t)> search = [&](size_t i) {
		if (i == vars.size()) return true;
		std::vector<qlt_rational> pts;
		for (const auto& c : ev.cells()) pts.push_back(c.point);
		std::stable_sort(pts.begin(), pts.end(), qlt_cells_detail::simpler);
		for (const auto& p : pts) {
			if (!ev.spend()) return false;
			ev.env.emplace_back(vars[i], p);
			if (check(i + 1) && search(i + 1)) return true;
			ev.env.pop_back();
		}
		return false;
	};
	if (!check(0) || !search(0)) {
		if (ev.exhausted())
			return undecided("the cell budget is spent", all);
		if (unread) return internal("an atom it does not read",
			unread);
		return r.with_value(std::nullopt);
	}
	solution<node> model;
	for (const auto& [v, p] : ev.env)
		model[tau::get(tau::bf, v)] = qlt_point_constant<node>(p,
			options.type_id);
	return r.with_value(std::move(model));
}

// The dense_order_candidates capability: one point of each cell the finite
// endpoints of the qlt constants of fm cut Q into, the endpoint itself or
// the simplest rational of a gap or ray (simplest_between), simplest first
// (simpler). Every point of a cell gives fm the same truth (qlt_point_eval),
// so the first candidate a condition holds at is its simplest point.
// nullopt when an endpoint is named or inexact, or a point does not fit.
template <NodeType node>
static std::optional<std::vector<tref>> qlt_dense_order_candidates(
	size_t type_id, tref fm)
{
	using namespace qlt_cells_detail;
	auto ends = qlt_point_eval<node>::ends_of(fm);
	if (!ends) return std::nullopt;
	std::vector<qlt_rational> pts;
	std::optional<qlt_rational> lo;
	auto gap = [&](const std::optional<qlt_rational>& hi) {
		auto p = simplest_between(lo, hi);
		if (!p) return false;
		pts.push_back(*p);
		return true;
	};
	for (const auto& e : *ends) {
		if (!gap(e)) return std::nullopt;
		pts.push_back(e);
		lo = e;
	}
	if (!gap(std::nullopt)) return std::nullopt;
	std::stable_sort(pts.begin(), pts.end(), simpler);
	std::vector<tref> out;
	for (const auto& p : pts)
		out.push_back(qlt_point_constant<node>(p, type_id));
	return out;
}

// The omcat_solve_inequality_system capability: a model of sys in points,
// nullopt when no points satisfy it, an error when it cannot be decided. A
// pure ordering system is solved jointly by qlt_dlo_order_solve, which spreads
// unrelated variables apart; anything else, or a model of it that misses an
// atom it skipped, by qlt_point_search.
template <NodeType node>
static result<std::optional<solution<node>>>
	qlt_omcat_solve_inequality_system(const inequality_system<node>& sys,
		const solver_options& options)
{
	if (auto s = qlt_dlo_order_solve<node>(sys, options);
		s && qlt_model_holds<node>(sys, *s))
		return result<std::optional<solution<node>>>{ std::move(s) };
	return qlt_point_search<node>(sys, options);
}

/**
 * @brief The least (or, with @p maximum, the greatest) model of @p form, a
 * formula over at most three qlt variables, for `solve --min` and `--max`.
 *
 * One variable: the constants of @p form (and the values already fixed) cut
 * Q into cells (each constant a point, the open gaps and rays between them)
 * on which the formula has one truth value. The first cell from below (from
 * above) where it holds decides: a point cell is the extreme; a gap or a ray
 * has no least (greatest) point, since the point that bounds it holds no
 * model.
 *
 * Several variables: the extreme in the lexicographic order of the
 * variables, ordered as @p order lists them (the order of their first
 * appearance in the text the user wrote), then any other in the order of
 * its first appearance in @p form. The first variable takes the extreme of
 * the projection of @p form to it (`ex` the later ones), the next the
 * extreme of the projection with the first fixed, and so on. When one of
 * them has none (an open bound, or no bound), no lexicographic extreme
 * exists, though each variable may be bounded.
 *
 * A named point is a rational whose value is not known. The answer is
 * computed for every position of the names among the constants and each
 * other, and given when it is the same for all of them: no model, no extreme
 * (`x < {c}` has no least solution whatever c is), or a model whose values
 * are the same constants or the same names everywhere (`{c} <= x` has the
 * least solution c). An answer that changes with the position of a name
 * (`{c} <= x && {2} <= x`) is UNKNOWN, and says that it depends on the names.
 *
 * nullopt when there is no model. An error says why it does not answer: no
 * extreme exists, the names, more than three variables, more names than
 * `qlt-cells-max-params`, or a part the evaluator does not read.
 */
template <NodeType node>
result<std::optional<solution<node>>> qlt_solve_extreme_in_order(tref form,
	bool maximum, size_t type_id, const trefs& order)
{
	using tau = tree<node>;
	using eval = qlt_point_eval<node>;
	result<std::optional<solution<node>>> r;
	auto undecided = [&](const std::string& why) {
		return r.with_error(code::solver_error, "UNKNOWN: " + why,
			{{label::value, truncate_for_message(
				tau::get(form).to_str())}});
	};
	// the variables of form, those of order first and in its order, then
	// the others as they first appear in form; a variable is known by its
	// name, whatever type its node carries
	auto key = [](tref v) { return tau::get(untype<node>(v)).to_str(); };
	trefs vars;
	{
		trefs own = get_free_vars_appearance_order<node>(form);
		for (tref v : get_free_vars<node>(form))
			if (std::ranges::find(own, v) == own.end()) own.push_back(v);
		std::vector<std::string> seen;
		auto take = [&](tref v) {
			if (std::ranges::find(seen, key(v)) != seen.end()) return;
			for (tref w : own) if (key(w) == key(v)) {
				vars.push_back(w);
				seen.push_back(key(v));
				return;
			}
		};
		for (tref v : order) take(v);
		for (tref v : own) take(v);
	}
	if (vars.empty() || vars.size() > 3)
		return undecided("--min and --max of qlt are decided for one to "
			"three variables");
	for (tref v : vars) if (!eval::is_point_var(v))
		return undecided("a variable is not of the qlt type");
	auto ends = eval::ends_of(form, true);
	if (!ends) return undecided("a constant is not one rational");
	const auto names = eval::names_of(form);
	if (qlt_cells_too_many(names.size()))
		return undecided(qlt_cells_cap_message(names.size(),
			"named points"));
	const std::vector<qlt_rational> numbers = *ends;
	eval ev(std::move(*ends));
	// The lexicographic extreme with the names where ev.named puts them:
	// each variable in turn, over the projection of form to it and the ones
	// before, into @p model; or no extreme (@p stuck: the variable that has
	// none), no model at all, or undecided (@p why).
	enum class answer { model, no_extreme, no_model, undecided };
	auto here = [&](std::vector<qlt_rational>& model, size_t& stuck,
		std::string& why) -> answer
	{
		ev.env.clear();
		for (size_t k = 0; k < vars.size(); ++k) {
			tref phi = form;
			for (size_t j = vars.size(); j-- > k + 1;)
				phi = tau::build_wff_ex(vars[j], phi, false);
			auto cells = ev.cells();
			if (maximum) std::reverse(cells.begin(), cells.end());
			bool hit = false;
			for (const auto& c : cells) {
				if (!ev.spend()) {
					why = "the cell budget (qlt-cells-budget) is "
						"spent";
					return answer::undecided;
				}
				ev.env.emplace_back(vars[k], c.point);
				auto h = ev.holds(phi);
				ev.env.pop_back();
				if (!h) {
					why = "the qlt point solver does not read a "
						"part of the formula";
					return answer::undecided;
				}
				if (!*h) continue;
				if (!(c.piece.lo == c.piece.hi)) {
					stuck = k;
					ev.env.clear();
					return answer::no_extreme;
				}
				ev.env.emplace_back(vars[k], c.point);
				model.push_back(c.point);
				hit = true;
				break;
			}
			if (!hit) { ev.env.clear(); return answer::no_model; }
		}
		ev.env.clear();
		return answer::model;
	};
	// Every position of the names. A value of a model is a constant of the
	// formula or the value of a name; what it is called must not change
	// with the position: per variable, the numbers and names that equal
	// its value in every position so far.
	std::optional<answer> all;
	std::optional<size_t> stuck_at;
	bool stuck_same = true;
	std::vector<std::vector<qlt_rational>> called(vars.size());
	bool same = true;
	std::string why;
	ev.each_naming(names, 0, [&] {
		std::vector<qlt_rational> model;
		size_t stuck = 0;
		const answer a = here(model, stuck, why);
		if (a == answer::undecided) return all = a, false;
		if (all && *all != a) return same = false;
		if (a == answer::no_extreme) {
			if (stuck_at && *stuck_at != stuck) stuck_same = false;
			stuck_at = stuck;
		}
		if (a == answer::model) for (size_t i = 0; i < vars.size(); ++i) {
			std::vector<qlt_rational> now;
			for (const auto& n : numbers)
				if (n == model[i]) now.push_back(n);
			for (const auto& [name, v] : ev.named)
				if (v == model[i])
					now.push_back(qlt_rational::make_sym(name));
			if (!all) called[i] = std::move(now);
			else std::erase_if(called[i], [&](const qlt_rational& c) {
				return std::find(now.begin(), now.end(), c)
					== now.end(); });
			if (called[i].empty()) return same = false;
		}
		all = a;
		return true;
	});
	if (all && *all == answer::undecided) return undecided(why);
	if (same && ev.exhausted())
		return undecided("the cell budget (qlt-cells-budget) is spent");
	if (!same || !all) return undecided("the answer depends on where the "
		"named points lie, and their values are not known");
	if (*all == answer::no_model) return r.with_value(std::nullopt);
	if (*all == answer::no_extreme) {
		const char* least = maximum ? "greatest" : "least";
		std::string said = std::string(maximum ? messages::no_maximum_found
			: messages::no_minimum_found) + ": the solutions have no "
			+ least + " point";
		if (vars.size() == 1) said += " here";
		else {
			// the order, and the variable that has no extreme
			said += " in the order ";
			for (size_t i = 0; i < vars.size(); ++i)
				said += (i ? ", " : "") + key(vars[i]);
			said += " (the order of first appearance)";
			if (stuck_same && stuck_at) {
				said += ": " + key(vars[*stuck_at]) + " has no "
					+ least + " value";
				if (*stuck_at > 0) {
					said += " once ";
					for (size_t i = 0; i < *stuck_at; ++i)
						said += (i ? ", " : "") + key(vars[i]);
					said += *stuck_at > 1 ? " are " : " is ";
					said += maximum ? "greatest" : "least";
				}
			}
		}
		return r.with_error(code::solver_error, said,
			{{label::value, truncate_for_message(tau::get(form).to_str())}});
	}
	solution<node> model;
	for (size_t i = 0; i < vars.size(); ++i)
		// a number before a name, the first name otherwise
		model[tau::get(tau::bf, vars[i])] = qlt_point_constant<node>(
			called[i].front(), type_id);
	return r.with_value(std::move(model));
}

/// qlt_solve_extreme_in_order with the variables in the order of their first
/// appearance in @p form.
template <NodeType node>
result<std::optional<solution<node>>> qlt_solve_extreme(tref form,
	bool maximum, size_t type_id)
{
	return qlt_solve_extreme_in_order<node>(form, maximum, type_id, {});
}

/// The extreme of qlt in the order @p order of the variables, for
/// pack_solve_extreme (found by argument-dependent lookup).
template <NodeType node>
result<std::optional<solution<node>>> tau_solve_extreme_in_order(const qlt*,
	const node*, tref form, bool maximum, const trefs& order)
{
	return qlt_solve_extreme_in_order<node>(form, maximum,
		ba_types<node>::id(qlt_type<node>()), order);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_SOLVER_TMPL_H__
