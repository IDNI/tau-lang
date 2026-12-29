// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file anti_prenex.tmpl.h
 * @brief Template implementation for anti_prenex.h: the phases of §3
 * `ANTI_PRENEX`, each one call into the module below, in the order the spec
 * fixes.
 *
 * Phases 1 to 3 run in the PLAIN regime, phase 5's `simplify` in the BACKED
 * one: every equation side is backed from phase 4's conversion to phase 5's
 * spelling (§1). No block is in scope in either, so `simplify`'s propagation
 * guard is vacuous.
 *
 * The call's deadline covers the partition, the owner's questions
 * and every phase. A failed elimination always outranks a verdict.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#include "anti_prenex.h"
#include "backends/bdds/data_bdd.h"
#include "../independent_parts.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>
#include <vector>

namespace idni::tau_lang {

// normalizer.tmpl.h
template <NodeType node>
trefs long_operations(tref fm);

// Whether one question of the closed formula @p q to an algebra can take long: it has a
// long operation (long_operations) on words of more than four bits. Read off the
// formula, so it is the same on every machine.
template <NodeType node>
bool can_take_long(tref q) {
	return !std::ranges::all_of(long_operations<node>(q), [](tref n) {
		const size_t width = pack_modular_width<node>(find_ba_type<node>(n));
		return width && width <= 4; });
}

} // namespace idni::tau_lang

namespace idni::tau_lang::anti_prenexing {

namespace anti_prenex_detail {

/// Does `phi` carry a quantifier anywhere: a formula binder (`wff_ex` /
/// `wff_all`) or a term-level functional one (`bf_fex` / `bf_fall`)? Both
/// count, because a chain phase 1 kept still meets phase 4's conversion
/// (§1, §3). The search enters everything, temporal bodies and reference
/// arguments included.
template <NodeType node>
bool carries_quantifier(tref phi) {
	using tau = tree<node>;
	return tau::get(phi).find_top([](tref n) {
		return is_child_quantifier<node>(n)
			|| is_functional_quantifier<node>(n);
	}) != nullptr;
}

/// §3 `DECIDE_LEFTOVERS` on a constant-only piece: @p fm decided by the
/// owner's ground decision (`pack_decide_ground`) when it holds no variable,
/// capture, stream, reference or temporal operator and its BA constants are
/// all of one type; @p fm itself otherwise, when the owner leaves it
/// undecided, or when a check point stops the call.
template <NodeType node>
tref decide_ground_formula(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return fm;
	if (t.find_top([](tref n) {
		const auto& m = tau::get(n);
		return m.is(tau::variable) || m.is(tau::capture)
			|| m.is(tau::io_var) || m.is(tau::ref)
			|| is_temporal_quantifier<node>(n);
	})) return fm;
	std::optional<size_t> type;
	for (tref k : t.select_all(is<node, tau::ba_constant>)) {
		const size_t ty = tau::get(k).get_ba_type();
		if (type && *type != ty) return fm;
		type = ty;
	}
	if (!type) return fm;
	if (call_should_stop<node>()) return fm;
	auto v = pack_decide_ground<node>(*type, fm);
	if (!v) return fm;
	return *v ? tau::_T() : tau::_F();
}

// A single owner must also accept the combination of types.
template <NodeType node>
ba_type_id closed_owner(tref q) {
	using tau = tree<node>;
	const auto type = ask_detail::owning_type<node>(q);
	if (!type || !pack_type_decides_closed<node>(type)) return 0;
	if (!pack_type_decides_closed_across_types<node>(type)
		&& tau::get(q).find_top([type](tref m) {
			return (tau::get(m).is(tau::variable) || is_atomic_fm<node>(m))
				&& find_ba_type<node>(m) != type; })) return 0;
	return type;
}

// §7. A conjunction of Boolean equations with coefficients 0 and 1
// asks the same question at every point. Rank inner runs first so a
// selector can choose a term before the diagram branches on its values.
// The reverse order can also be costly, so bound this local table.
template <NodeType node>
std::optional<bool> project_equations(const std::vector<run<node>>& prefix,
	tref matrix)
{
	using tau = tree<node>;
	if (prefix.size() < 2 || (!is_child<node>(matrix, tau::bf_eq)
		&& !is_child<node>(matrix, tau::wff_and))) return {};
	const auto type = tau::get(prefix.front().vars.front()).get_ba_type();
	if (!type || !pack_type_is_atomless<node>(type)
		|| call_should_stop<node>()) return {};
	data_bdd d{ size_t{1} << 16, size_t{1} << 18 };
	if (auto b = ask_bound()) d.stop_at(b->deadline);
	subtree_unordered_map<node, data_bdd::id> value;
	for (auto b = prefix.rbegin(); b != prefix.rend(); ++b)
		for (tref v : b->vars) {
			if (!tau::get(v).child_is(tau::var_name)
				|| tau::get(v).get_ba_type() != type) return {};
			const auto bit = d.var(static_cast<uint32_t>(value.size()));
			if (d.full || !value.emplace(v, bit).second) return {};
		}
	bool ok = true;
	auto get = [&](tref x) {
		const auto it = value.find(x);
		if (it != value.end()) return it->second;
		ok = false;
		return data_bdd::F;
	};
	auto enter = [&](tref n) { return ok && !d.full && !value.contains(n); };
	auto read = [&](tref n) {
		const auto& t = tau::get(n);
		if (!ok || d.full || (!t.is(tau::bf) && !t.is(tau::wff))) return;
		if (!t.has_child() || (t.is(tau::bf) && t.get_ba_type() != type)) {
			ok = false;
			return;
		}
		const auto& op = t[0];
		data_bdd::id r;
		switch (op.get_type()) {
		case tau::bf_t: r = data_bdd::T; break;
		case tau::bf_f: r = data_bdd::F; break;
		case tau::variable: r = get(t.first()); break;
		case tau::bf_parenthesis: case tau::wff_parenthesis:
			r = get(op.first()); break;
		case tau::bf_neg: r = d.neg(get(op.first())); break;
		case tau::bf_eq: r = d.iff(get(op.first()), get(op.second())); break;
		case tau::bf_and: case tau::wff_and: case tau::bf_or: case tau::bf_xor:
			r = get(op.first());
			for (size_t i = 1; i < op.children_size(); ++i) {
				const auto a = get(op.child(i));
				r = op.is(tau::bf_or) ? d.disj(r, a)
					: op.is(tau::bf_xor) ? d.exor(r, a) : d.conj(r, a);
			}
			break;
		default: ok = false; return;
		}
		value.emplace(n, r);
	};
	pre_order<node>(matrix).visit_unique(all, enter, read);
	auto r = get(matrix);
	if (call_should_stop<node>() || !ok || d.full) return {};
	std::vector<bool> eliminated;
	for (auto b = prefix.rbegin(); b != prefix.rend() && r > data_bdd::T; ++b) {
		eliminated.resize(eliminated.size() + b->vars.size(), true);
		r = d.quantify(r, eliminated, b->kind == tau_term_bdd<node>::ex);
		if (call_should_stop<node>() || d.full) return {};
	}
	if (r > data_bdd::T) return {};
	return r == data_bdd::T;
}

/// §3. Project each prefix run in place onto the components that mention
/// its variables. Include the runs outside the innermost one.
/// A leaf returns T, F or an equivalent residual. Only an absorbing truth
/// can settle a junction with a residual.
template <NodeType node, typename Decide>
tref fold_closed(tref q, const Decide& decide, bool* split = nullptr) {
	using tau = tree<node>;
	check_limits();
	q = tau::trim_right_sibling(q);
	tref m = tau_lang::to_nnf<node>(q);
	std::vector<run<node>> prefix;
	block vars;
	for (;;) {
		while (is_child<node>(m, tau::wff_parenthesis)) m = tau::get(m)[0].first();
		if (!is_child_quantifier<node>(m)) break;
		const auto& b = prefix.emplace_back(collect_run<node>(m));
		vars.insert(vars.end(), b.vars.begin(), b.vars.end());
		m = b.matrix;
	}
	auto leaf = [&] {
		if constexpr (requires { decide(q, prefix, m); })
			return decide(q, prefix, m);
		else return decide(q);
	};
	const bool all = is_child<node>(m, tau::wff_and);
	if (!all && !is_child<node>(m, tau::wff_or)) return leaf();
	const auto ps = parts<node>(members<node>(m), vars);
	if (ps.size() < 2) return leaf();
	if (split) *split = true;
	auto join = [all](const trefs& cs) {
		return all ? tau::build_wff_and(cs) : tau::build_wff_or(cs); };
	trefs children;
	for (const auto& p : ps) {
		tref c = join(p.conjuncts);
		for (auto b = prefix.rbegin(); b != prefix.rend(); ++b)
			c = rewrap<node>(c, fv_intersect<node>(c, b->vars), b->kind);
		children.push_back(c);
	}
	std::ranges::stable_partition(children, [](tref c) {
		return !can_take_long<node>(c); });
	for (tref& c : children) {
		c = fold_closed<node>(c, decide);
		if (all ? tau::get(c).equals_F() : tau::get(c).equals_T()) return c;
	}
	return join(children);
}

/// The phases of §3 over @p phi, once. @p cut is set when a limit cut them
/// short, which the report says too.
template <NodeType node>
result<tref> run_phases(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, bool& cut, asked_for what);

} // namespace anti_prenex_detail

template <NodeType node>
tref decide_leftovers(tref phi) {
	using tau = tree<node>;
	// Stopping one level inside a unit's head keeps the walk off its body.
	auto skeleton = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	// No block is in scope: the knobs alone.
	ctx<node> c;
	subtree_unordered_map<node, tref> decided;
	// The open units the sweep reads, each with its binder type's algebra.
	subtree_unordered_map<node, std::optional<size_t>> open;
	// What a group stands for: an ∧-node, or a unit outside one. The node
	// above collects it, since the walk meets a shared node from one parent.
	trefs heads;
	subtree_unordered_set<node> seen;
	auto head = [&](tref h) {
		if ((is_child_quantifier<node>(h) || is_child<node>(h, tau::wff_and))
			&& seen.insert(h).second) heads.push_back(h);
	};
	auto visit = [&](tref m, tref parent) {
		if (parent == nullptr) head(m);
		if (is_child_quantifier<node>(m)) {
			const tref x = binder_var<node>(m);
			if (method<node>(types_of<node>(block{ x }))
				!= method_kind::finite) return;
			if (get_free_vars<node>(m).empty()) {
				if (const tref d = decide_closed_finite_unit<node>(
					m, c); d != m) decided.emplace(m, d);
				return;
			}
			const std::optional<size_t> owner = pack_owner_index<node>(
				tau::get(x).get_ba_type());
			// The sweep FAILs on what it cannot read.
			if (!finite_opaque<node>(m, owner)
				&& is_pure_formula<node>(m)) open.emplace(m, owner);
		} else if (tau::get(m).is(tau::wff)
			&& !is_child<node>(m, tau::wff_and))
		{
			for (tref o : tau::get(m)[0].children())
				if (tau::get(o).is(tau::wff)) head(o);
		}
		if constexpr (pack_has_ground_decision_v<node>)
			if (tau::get(m).is(tau::wff) && !is_child_quantifier<node>(m)
				&& get_free_vars<node>(m).empty())
				if (const tref d = anti_prenex_detail::decide_ground_formula<
					node>(m); d != m) decided.emplace(m, d);
	};
	auto up = [](tref) {};
	pre_order<node>(phi).visit_unique(visit, skeleton, up);
	if (decided.empty() && open.empty()) return phi;
	auto decide = [&c](tref q) { return decide_finite<node>(q, c); };
	auto close = [&c](tref all, tref ex) {
		return decide_finite_open<node>(all, ex, c); };
	for (tref h : heads) {
		// One sweep reads the types of one algebra.
		std::vector<std::pair<std::optional<size_t>, trefs>> groups;
		for (tref u : is_child<node>(h, tau::wff_and) ? members<node>(h)
			: trefs{ h })
		{
			const auto it = open.find(u);
			if (it == open.end()) continue;
			const auto g = std::ranges::find(groups, it->second,
				&decltype(groups)::value_type::first);
			if (g == groups.end()) groups.push_back({ it->second, { u } });
			else g->second.push_back(u);
		}
		for (const auto& g : groups) {
			const tref r = query_or_rewrap<node>(g.second, {}, decide,
				close);
			if (tau::get(r).equals_F()) {
				decided.insert_or_assign(h, r);
				break;
			}
			if (tau::get(r).equals_T())
				for (tref u : g.second) decided.emplace(u, r);
		}
	}
	if (decided.empty()) return phi;
	// Every entry is an equivalence, so it holds wherever its node occurs;
	// the construction hooks fold each `T` and `F` into its connective.
	auto replace = [&decided](tref m) {
		const auto it = decided.find(m);
		return it == decided.end() ? m : it->second;
	};
	auto keep = [](tref m) { return m; };
	return pre_order<node>(phi).apply_unique_pure(replace, skeleton, keep);
}

template <NodeType node>
result<tref> anti_prenex(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, asked_for what)
{
	using namespace anti_prenex_detail;
	// A function is chosen only when every call that takes it is written out.
	if (second_order::given_function<node>(phi))
		return result<tref>{}.with_value(phi);
	auto binds = [](tref f) { return tree<node>::get(f).find_top(
		is_child_quantifier<node>) != nullptr; };
	// The phases that run again share the limit of the first.
	const call_scope call(time_limit, what);
	bool cut = false;
	auto r = run_phases<node>(phi, kf, time_limit, cut, what);
	if (!r.has_value() || cut) return r;
	size_t worlds = 0;
	for (tref left = r.value(); binds(left); ) {
		const tref split = split_foreign_parts<node>(
			to_canonically_factored_nnf<node>(
				normalize_operators<node>(left)), worlds);
		if (!split) break;
		auto again = run_phases<node>(split, kf, time_limit, cut, what);
		if (cut) r.append(std::move(again).report());
		if (cut || !again.has_value()) break;
		left = again.value();
		if (!binds(left)) return again;
	}
	return r;
}

namespace anti_prenex_detail {

// Phases 1–5 on a connected question or an open formula.
template <NodeType node>
result<tref> eliminate(tref phi, const keep_functional_fn<node>& kf) {
	result<tref> r;
	// 1. The operator normalisation precedes NNF, so NEG, the joins and every
	//    atom's simplification meet one spelling of each literal (invariant
	//    4); the `ref_args` simplification gives invariant 6 (§3).
	phi = resolve_functional_quantifiers_plain<node>(phi, kf);
	phi = normalize_operators<node>(phi);
	//    The quantifiers over Boolean functions leave here, before any
	//    first-order one is pushed: their method reads the whole matrix
	//    with its inner quantifiers (second_order/so_tau.h). What it
	//    returns is first order, its binders numbered anew.
	const bool applications = second_order::has_application<node>(phi);
	if (applications) {
		TAU_TRY(phi, second_order::eliminate_functions<node>(phi));
		phi = canonicalise_binder_ids<node>(phi);
	}
	phi = one_order_of_sides<node>(phi);
	//    A closed prefix of bits can use the same Horn rule without
	//    any application. Read it whole, even under a negation.
	phi = second_order::horn_bits<node>(phi);
	phi = to_canonically_factored_nnf<node>(phi);
	phi = simplify<node>(phi, regime::plain, {}, true);
	//    The last step of both exits: the parts in order by what they say now,
	//    then each negation fused into its atom. The order given above does not
	//    last, since SIMPLIFY respells an atom and shortens a part where it
	//    stands: the normal form of a normal form would be another text, and a
	//    run would not see that a value typed is the value it committed. The
	//    parts are only sorted: joined once more they would be factored in
	//    another way, which can double the text.
	auto finished = [](tref m) {
		return tau_lang::to_nnf<node>(resorted<node>(m)); };
	// Nothing to push: the formula leaves simplified, its constant-only
	// pieces decided and its BA constants fused. With no unit it meets no
	// FAIL, so only the expired flag is read (§3).
	if (!anti_prenex_detail::carries_quantifier<node>(phi)) {
		phi = decide_leftovers<node>(phi);
		return r.with_assert_check_value(finished(fuse_constants<node>(phi)));
	}
	// 2. The deep witness pass, then the global simplification it
	//    leaves to its caller (§3, `TRY_WITNESS_DEEP`).
	const tref pre_witness = phi;
	phi = eliminate_by_substitution<node>(phi);
	// Nothing rewritten, nothing to clean up after phase 1's
	// simplification.
	if (phi != pre_witness) phi = simplify<node>(phi);
	// 3. The calls that a quantified element is still an argument of, by
	//    the values of their functions at 0 and 1 (normalisers/corners.h):
	//    no block variable is left in such a leaf, where no cofactor
	//    reaches it. After the witnesses, which go into a call as it is
	//    written. A chain that was stuck on a call is resolved now.
	if (const tref read = calls_at_corners<node>(phi); read != phi) {
		phi = resolve_functional_quantifiers_plain<node>(
			canonicalise_binder_ids<node>(read), kf);
		phi = to_canonically_factored_nnf<node>(phi);
		phi = simplify<node>(phi, regime::plain, {}, true);
	}
	// 4. The one conversion, then every quantifier run pushed inward
	//    and eliminated over its final matrix (§4, §5).
	phi = process_all_blocks<node>(phi, kf);
	// A FAIL is never a verdict, so it outranks the timeout (§3).
	if (call_failed())
		return r.with_assert_check_error(call_failure().kind,
			call_failure().message);
	// 5. The close: the equations the push brought in beside those that were
	//    there, simplify, decide the units and the constant-only
	//    pieces left, the ONE spelling, fuse the BA constants, drop the
	//    binders that bind nothing, fuse the negations, and canonicalise the
	//    ids again (§3).
	phi = one_order_of_sides<node>(phi);
	phi = simplify<node>(phi, regime::backed);
	// Inside the push a weak pin can block a strict fold, but on the
	// final result nothing follows it.
	phi = simplify<node>(phi, regime::backed, {}, false,
		pin_admission::weak_too);
	phi = decide_leftovers<node>(phi);
	if (call_failed())
		return r.with_assert_check_error(call_failure().kind,
			call_failure().message);
	// A BDD spells the decision variables before its leaf, which can be a
	// free application. Give the resulting products and sums the same
	// literal order as a plain term on input.
	phi = term_handle<node>::convert_to_tau_terms(phi, [applications](tref t) {
		return applications && second_order::has_application<node>(t)
			? syntactic_path_simplification<node>(t) : t;
	});
	// The spelling is total: no stored BDD leaves the call.
	DBG(assert(tree<node>::get(phi).find_top([](tref m) {
		return tree<node>::get(m).is(tree<node>::BDD_ID);
	}) == nullptr);)
	phi = fuse_constants<node>(phi);
	phi = fold_degenerate_binders<node>(phi);
	return r.with_assert_check_value(finished(canonicalise_binder_ids<node>(phi)));
}

template <NodeType node>
result<tref> run_phases(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, bool& cut, asked_for what)
{
	using tau = tree<node>;
	result<tref> r;
	const call_scope call(time_limit, what);
	DBG(assert(phi && tau::use_hooks);)
	phi = tau::trim_right_sibling(phi);
	//    The quantifiers over operators leave first: a refusal then names
	//    the variables as they are written (second_order/so_tau_operators.h).
	TAU_TRY(phi, second_order::eliminate_operators<node>(phi));
	// 0. Binder ids by depth: it makes every later substitution
	//    capture-safe and lets alpha-variants share one node (§3).
	phi = canonicalise_binder_ids<node>(phi);
	phi = in_independent_parts<node>(phi);
	const bool closed = tau::get(phi).is(tau::wff)
		&& get_free_vars<node>(phi).empty()
		&& !tau::get(phi).find_top([](tref m) {
			return is_temporal_quantifier<node>(m) || tau::get(m).is(tau::constraint)
				|| tau::get(m).is(tau::ref) || tau::get(m).is(tau::capture); })
		&& !second_order::has_application<node>(phi);

	// A decisive part cannot excuse a malformed binder in another part.
	if (closed && tau::get(phi).find_top([](tref m) {
		return is_child_quantifier<node>(m)
			&& tau::get(binder_var<node>(m)).get_ba_type() == untyped_type_id<node>()
			&& free_in<node>(binder_body<node>(m), binder_var<node>(m)); }))
		return r.with_assert_check_error(untyped_block_failure.kind,
			untyped_block_failure.message);

	// solver_memo also holds an inconclusive LINEAR answer. Here
	// each mode needs its own attempt, even under the same key.
	auto whole = [&](ba_type_id type, tref q, closed_decision mode)
		-> std::optional<bool>
	{
		if (!type || call_should_stop<node>()) return std::nullopt;
		const auto b = ask_bound();
		time_budget_handled scope(b ? std::optional(b->per_question)
			: std::nullopt);
		if (b) shared_deadline() = b->deadline;
		auto v = pack_decide_closed<node>(type, q, mode);
		if (scope.ran_out()) {
			if (!call_should_stop<node>() && mode == closed_decision::plain)
				note_cut_off(time_budget_exhausted());
			return std::nullopt;
		}
		if (v.has_value()) return v.value();
		if (mode == closed_decision::plain) r.append(std::move(v).report());
		return std::nullopt;
	};
	auto settled = [&](tref q) {
		return r.has_error() || tau::get(q).equals_T() || tau::get(q).equals_F(); };
	auto decide = [&](tref q, const std::vector<run<node>>& prefix, tref matrix) {
		if (settled(q)) return q;
		q = canonicalise_binder_ids<node>(q);
		const auto type = closed_owner<node>(q);
		if (type && pack_type_decides_closed_quickly<node>(type))
			if (auto v = whole(type, q, closed_decision::quick))
				return *v ? tau::_T() : tau::_F();
		if (auto v = project_equations<node>(prefix, matrix))
			return *v ? tau::_T() : tau::_F();
		auto left = r.merge_take(eliminate<node>(q, kf));
		if (!left) return q;
		// The original may still be readable when a residual is not.
		if (!settled(*left))
			if (auto v = whole(type, q, closed_decision::plain))
				return *v ? tau::_T() : tau::_F();
		return *left;
	};
	tref out;
	if (closed) {
		bool split = false;
		out = fold_closed<node>(phi, decide, &split);
		if (split && !settled(out) && call_cut_off().empty())
			if (auto v = whole(closed_owner<node>(phi), phi, closed_decision::plain))
				out = *v ? tau::_T() : tau::_F();
	} else { TAU_TRY(out, eliminate<node>(phi, kf)); }
	if (r.has_error()) return r;
	if (time_limit_expired() || !call_cut_off().empty()) {
		cut = true;
		if (time_limit_expired()) r.warning("anti-prenexing hit its time limit; "
			"the result is partly pushed",
			{{ label::limit, size_t(std::chrono::duration_cast<
				std::chrono::seconds>(time_limit).count()) }});
		else r.warning(call_cut_off(), {{ label::timeout, size_t{0} }});
	}
	return r.with_assert_check_value(out);
}

} // namespace anti_prenex_detail

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
