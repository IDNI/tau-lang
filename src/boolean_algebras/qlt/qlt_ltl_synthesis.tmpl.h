// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_ltl_synthesis.tmpl.h
 * @brief qlt's propositional synthesis for LTL(ABA): Algorithm D, under
 * `ltl-alg D`, and the T_3 encoding it shares with the semantic PWR.
 *
 * Included from qlt_descriptor.tmpl.h and nowhere else. Core reaches all of it
 * through one capability, try_propositional_synthesis, so the (Q,<) order-type
 * theory stays out of the LTL pipeline.
 *
 * ltl_aba.h cannot be included here -- it reaches normalizer.h, which is not
 * available where qlt.h enters through the generated pack header -- so what
 * core supplies is forward-declared instead and completed at instantiation.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_LTL_SYNTHESIS_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_LTL_SYNTHESIS_TMPL_H__

#include <cctype>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "algorithm_d_game.h"
#include "ba_types.h"
#include "boolean_algebras/qlt/omcat_constants.h"
#include "boolean_algebras/qlt/qlt.h"
#include "boolean_algebras/qlt/qlt_qe.tmpl.h"
#include "ltl_aba_limits.h"
#include <limits>
// Reaches nothing beyond the standard library itself, unlike normalizer.h,
// so it is safe here; needed for `result<...>` before ltl_aba_result.h.
#include "tau_diagnostics.h"
#include "ltl_aba_result.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "qlt"

namespace idni::tau_lang {

// Core helpers this file uses, declared in ltl_aba.h and
// tau_tree_extractors.tmpl.h and completed at instantiation.
result<std::pair<bool, std::string>> call_ltlsynt(const std::string& formula,
	const std::vector<std::string>& input_props,
	const std::vector<std::string>& output_props);

template <NodeType node>
std::vector<std::pair<tref, std::string>> extract_data_atoms(tref fm);

template <NodeType node>
result<std::string> ltl_skeleton(tref fm,
	const std::vector<std::pair<tref, std::string>>& atoms);

template <NodeType node>
bool atom_has_any_input(tref atom);

// Used by the Algorithm D fast path to un-vacuate the ABA oracle over the
// automaton's own d_i-named atoms (ltl_aba_normalization.tmpl.h).
// Declared without the real definition's default arguments to avoid a
// "redefinition of default argument" diagnostic; the one call site here
// passes every argument explicitly.
template <NodeType node>
static result<void> add_consistency_constraints(
	const std::vector<std::pair<tref, std::string>>& atoms,
	std::string& skeleton,
	std::vector<std::string>* out_constraints,
	bool polarity_complete,
	std::string seed_input_assumptions);

// What a qlt atom's truth value is under one T_3 type; `undecided` marks an
// atom this path cannot evaluate.
enum class atom_verdict { holds, fails, undecided };

// A decided boolean as a verdict: `true` holds, `false` fails.
inline atom_verdict verdict_from_bool(bool b) {
	return b ? atom_verdict::holds : atom_verdict::fails;
}

// ── T_3 type encoding ────────────────────────────────────────────────────────
//
// Algorithm D and the semantic PWR read each atom off the T_3 =
// (memory, input, output) order types of (ℚ,<) over the formula's constants.
// Restricted to the fragment is_algorithm_a_applicable accepts.

// Role of an io_var in the (m=memory, x=input, y=output) T_3 triple.
enum class t3_var_role { M, X, Y };

// The declared direction of the stream of @p io_var (the parent of an io_var
// node): 1 input, 2 output, 0 unknown.
template <NodeType node>
static size_t t3_direction_of(tref io_var) {
	return io_var_direction<node>(tree<node>::trim(io_var));
}

// The T_3 role of an io_var by declared direction and shift: o[t] is Y, i[t]
// is X, o[t-1] is M; nullopt for any other variable, a positional one
// included (its shift reads 0).
template <NodeType node>
static std::optional<t3_var_role> t3_role_of(tref io_var) {
	if (is_io_initial<node>(io_var)) return std::nullopt;
	const size_t dir = t3_direction_of<node>(io_var);
	int_t shift = get_io_var_shift<node>(io_var);
	if (dir == 2 && shift == 0) return t3_var_role::Y;
	if (dir == 1 && shift == 0) return t3_var_role::X;
	if (dir == 2 && shift == 1) return t3_var_role::M;
	return std::nullopt;
}

// The comparisons of the proposition @p f: @p f itself when it is one, the
// comparisons inside it when it is a data subformula.
template <NodeType node>
static trefs qlt_comparisons_of(tref f) {
	using tau = tree<node>;
	return tau::get(f).select_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && t.has_child()
			&& qlt_is_comparison_op<node>(
				qlt_positive_op<node>(t[0].value.get_nt()));
	});
}

// The verdict of the proposition @p f in three-valued logic: each comparison
// is judged by @p judge, and the Boolean structure of a data subformula
// combines the verdicts. A node of any other kind is left to @p judge.
template <NodeType node, typename J>
static result<atom_verdict> qlt_lift_verdict(tref f, J& judge) {
	using tau = tree<node>;
	using V = atom_verdict;
	result<V> r;
	const auto& t = tau::get(f);
	if (!t.has_child()) return judge(f);
	const auto& op = t[0];
	auto neg = [](V v) {
		return v == V::holds ? V::fails : v == V::fails ? V::holds : v; };
	auto conj = [](V a, V b) {
		if (a == V::fails || b == V::fails) return V::fails;
		if (a == V::holds && b == V::holds) return V::holds;
		return V::undecided; };
	auto disj = [&](V a, V b) { return neg(conj(neg(a), neg(b))); };
	auto sub = [&](tref x) { return qlt_lift_verdict<node>(x, judge); };
	switch (op.value.nt) {
	case tau::wff_t: return r.with_value(V::holds);
	case tau::wff_f: return r.with_value(V::fails);
	case tau::wff_parenthesis: return sub(op.first());
	case tau::wff_neg: {
		TAU_TRY(V a, sub(op.first()));
		return r.with_value(neg(a));
	}
	case tau::wff_and:
	case tau::wff_or: {
		const bool is_and = op.value.nt == tau::wff_and;
		V acc = is_and ? V::holds : V::fails;
		for (size_t i = 0; i < op.children_size(); ++i) {
			TAU_TRY(V a, sub(op.child(i)));
			acc = is_and ? conj(acc, a) : disj(acc, a);
		}
		return r.with_value(acc);
	}
	case tau::wff_imply:
	case tau::wff_rimply: {
		const bool right = op.value.nt == tau::wff_rimply;
		TAU_TRY(V a, sub(right ? op.second() : op.first()));
		TAU_TRY(V b, sub(right ? op.first() : op.second()));
		return r.with_value(disj(neg(a), b));
	}
	case tau::wff_equiv:
	case tau::wff_xor: {
		TAU_TRY(V a, sub(op.first()));
		TAU_TRY(V b, sub(op.second()));
		if (a == V::undecided || b == V::undecided)
			return r.with_value(V::undecided);
		return r.with_value(verdict_from_bool(
			(a == b) == (op.value.nt == tau::wff_equiv)));
	}
	case tau::wff_conditional: {
		TAU_TRY(V c, sub(op.first()));
		TAU_TRY(V x, sub(op.second()));
		TAU_TRY(V y, sub(op.third()));
		if (c == V::holds) return r.with_value(x);
		if (c == V::fails) return r.with_value(y);
		return r.with_value(x == y ? x : V::undecided);
	}
	default: return judge(f);
	}
}

// True iff there is at least one atom, no more than the T3-encoding cap
// (qlt-t3-cap; warns when exceeded), all are qlt-typed, every io_var has a
// T_3 role (so none is positional, of unknown direction or an input read
// with lookback), the atoms name at most one input stream (T_3 has a
// single input slot X), and each comparison side has at most one io_var
// (no compound expressions like o1 & i1).
template <NodeType node>
static bool is_algorithm_a_applicable(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	if (atoms.empty()) return false;
	// Bound K -- the T_3 encodings compute 1 << K (signed-shift
	// UB at K >= 31) and enumerate 2^K masks (exponential strings well
	// before that). The cap is qlt's runtime option `qlt-t3-cap`
	// (qlt_t3_encoding_cap, qlt.h), shared with the semantic PWR.
	const int t3_cap = qlt_t3_encoding_cap_effective();
	if ((int) atoms.size() > t3_cap) {
		LOG_WARNING << "[ltl_aba] " << atoms.size() << " data atoms "
			"exceed the T3-encoding cap (" << t3_cap << ", option "
			"qlt-t3-cap); falling back to the default ABA-oracle path";
		return false;
	}
	std::set<std::string> inputs;
	for (auto& [p, _] : atoms) {
		// a data subformula is judged comparison by comparison
		const trefs comparisons = qlt_comparisons_of<node>(p);
		if (comparisons.empty()) return false;
		for (tref f : comparisons) {
		if (!ba_descriptor<qlt, node>::owns_type(find_ba_type<node>(f))) return false;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			auto role = t3_role_of<node>(v);
			if (!role) return false;
			if (*role == t3_var_role::X)
				inputs.insert(get_var_name<node>(v));
		}
		if (inputs.size() > 1) return false;
		// Reject compound atoms where a comparison side has >1 io_var
		// (e.g. (o1 & i1) = {c}). T3 encoding only handles single-var sides.
		const auto& t = tau::get(f);
		if (t.has_child()) {
			tref lhs = t[0].first();
			tref rhs = t[0].second();
			if (lhs && tau::get(lhs).select_top(is_child<node, tau::io_var>).size() > 1)
				return false;
			if (rhs && tau::get(rhs).select_top(is_child<node, tau::io_var>).size() > 1)
				return false;
		}
		}
	}
	return true;
}

// The verdict of the comparison @p op of @p atom with each stream it reads at
// the point @p value_of gives it, read as qlt_point_eval reads points: `=` a
// constant is being that set, an order atom compares with every point of it.
// The point stands for its whole T1 cell only when every finite endpoint of the
// atom's constants is one of @p constants; otherwise, and for a named or
// inexact endpoint, the verdict is undecided.
template <NodeType node, typename F>
static atom_verdict qlt_atom_at_points(tref atom, size_t op,
	const std::vector<omcat::rational>& constants, F&& value_of)
{
	using tau = tree<node>;
	auto ends = qlt_point_eval<node>::ends_of(atom);
	if (!ends) return atom_verdict::undecided;
	for (const auto& e : *ends) {
		bool cut = false;
		for (const auto& c : constants)
			if (omcat::cmp(c, omcat::rational(e.p, e.q)) == 0) {
				cut = true;
				break;
			}
		if (!cut) return atom_verdict::undecided;
	}
	qlt_point_eval<node> ev(std::move(*ends));
	for (tref v : tau::get(atom).select_all([](tref n) {
		return is_child<node>(n, tau::io_var); }))
	{
		std::optional<omcat::rational> x = value_of(v);
		if (!x) return atom_verdict::undecided;
		ev.env.emplace_back(v, qlt_rational(x->p, x->q));
	}
	const auto& t = tau::get(atom);
	auto h = ev.compare(op, t[0].first(), t[0].second());
	if (!h) return atom_verdict::undecided;
	return verdict_from_bool(*h);
}

// The atom's verdict in T3, or `undecided` when it is not a comparison this
// path can evaluate. @p constants are the formula's qlt constants, the cut
// points of T3.
template <NodeType node>
static result<atom_verdict> qlt_comparison_holds_in_type3(
	tref atom,
	const omcat::qlt_type3& T3,
	const std::vector<omcat::rational>& constants)
{
	using tau = tree<node>;
	result<atom_verdict> r;
	const auto& t = tau::get(atom);
	if (!t.has_child()) return r.with_value(atom_verdict::undecided);
	const size_t op = qlt_positive_op<node>(t[0].value.get_nt());
	if (!qlt_is_comparison_op<node>(op))
		return r.with_value(atom_verdict::undecided);

	tref lhs = t[0].first();
	tref rhs = t[0].second();
	// find_top returns the PARENT node (whose first child is io_var) because
	// get_var_name / get_io_var_shift expect that parent, not the io_var itself.
	tref lhs_io = tau::get(lhs).find_top([](tref n) {
		return is_child<node>(n, tau::io_var); });
	tref rhs_io = tau::get(rhs).find_top([](tref n) {
		return is_child<node>(n, tau::io_var); });

	auto flip_rel = [](omcat::relation r) {
		return r == omcat::relation::LT ? omcat::relation::GT :
		       r == omcat::relation::GT ? omcat::relation::LT : omcat::relation::EQ;
	};
	auto rel_holds = [&](omcat::relation rel, size_t nt) -> bool {
		if (nt == tau::bf_lt)   return rel == omcat::relation::LT;
		if (nt == tau::bf_lteq) return rel != omcat::relation::GT;
		if (nt == tau::bf_gt)   return rel == omcat::relation::GT;
		if (nt == tau::bf_gteq) return rel != omcat::relation::LT;
		if (nt == tau::bf_eq)   return rel == omcat::relation::EQ;
		if (nt == tau::bf_neq)  return rel != omcat::relation::EQ;
		return false;
	};

	if (lhs_io && rhs_io) {
		// Only the order of the two slots is known here, so each side
		// must be the bare variable: `o1 | {9}` is not o1.
		if (tau::trim(lhs) != lhs_io || tau::trim(rhs) != rhs_io)
			return r.with_value(atom_verdict::undecided);
		auto rl = t3_role_of<node>(lhs_io);
		auto rr = t3_role_of<node>(rhs_io);
		if (!rl || !rr) return r.with_value(atom_verdict::undecided);
		omcat::relation rel;
		auto p = std::make_pair(*rl, *rr);
		using R = t3_var_role;
		if      (p == std::make_pair(R::M, R::X)) rel = T3.rel_mx;
		else if (p == std::make_pair(R::X, R::M)) rel = flip_rel(T3.rel_mx);
		else if (p == std::make_pair(R::M, R::Y)) rel = T3.rel_my;
		else if (p == std::make_pair(R::Y, R::M)) rel = flip_rel(T3.rel_my);
		else if (p == std::make_pair(R::X, R::Y)) rel = T3.rel_xy;
		else if (p == std::make_pair(R::Y, R::X)) rel = flip_rel(T3.rel_xy);
		else return r.with_value(atom_verdict::undecided); // same role (e.g. y vs y)
		return r.with_value(verdict_from_bool(rel_holds(rel, op)));
	}

	if (lhs_io || rhs_io) {
		return r.with_value(qlt_atom_at_points<node>(atom, op, constants,
			[&](tref io) -> std::optional<omcat::rational> {
				auto role = t3_role_of<node>(io);
				if (!role) return std::nullopt;
				if (*role == t3_var_role::M) return T3.restrict_m().realize();
				if (*role == t3_var_role::X) return T3.restrict_x().realize();
				return T3.restrict_y().realize();
			}));
	}
	return r.with_value(atom_verdict::undecided);
}

// The verdict in T3 of the proposition @p atom, a comparison or a data
// subformula over them (qlt_lift_verdict).
template <NodeType node>
static result<atom_verdict> qlt_atom_holds_in_type3(
	tref atom,
	const omcat::qlt_type3& T3,
	const std::vector<omcat::rational>& constants)
{
	auto judge = [&](tref c) {
		return qlt_comparison_holds_in_type3<node>(c, T3, constants); };
	return qlt_lift_verdict<node>(atom, judge);
}

// ── T_3 encoding soundness guards (shared with semantic_pwr_optimal) ────────
//
// Both guards below gate the T_3 symbolic encoding, here and in the
// semantic PWR, which runs the same encoding (LS-2).

// The T_3 encoding reads the truth of each atom off a T_3 type, so every type
// has to decide every atom. A comparison no type decides (a named endpoint, a
// compound side when both sides read a stream) leaves a data subformula decided
// where its other comparisons settle it and open elsewhere: `a && u` fails
// where `a` fails and is open where `a` holds. qlt_type_A_bitmasks counts an
// open atom as holding, so the encoding would win `F(a && u)` wherever `a`
// alone holds.
// Returns whether every T_3 type decides every atom (false when there is no
// T_3 type); an error when the constants cannot be collected.
template <NodeType node>
static result<bool> alg_a_can_classify(
    tref fm, const std::vector<std::pair<tref, std::string>>& atoms)
{
	result<bool> r;
	TAU_TRY(auto a_constants, omcat::collect_qlt_constants<node>(fm));
	auto a_T3        = omcat::enumerate_qlt_T3(a_constants);
	if (a_T3.empty()) return r.with_value(false);
	for (auto& [f, _] : atoms)
		for (auto& t : a_T3) {
			// One evaluation for each (atom, type) pair, none of them a
			// tree node: poll here so a limit can stop the loop.
			poll_limits();
			TAU_TRY(auto h,
				qlt_atom_holds_in_type3<node>(f, t, a_constants));
			if (h == atom_verdict::undecided) return r.with_value(false);
		}
	return r.with_value(true);
}

// The T_3 encoding has a SINGLE current-output slot (Y) and a SINGLE
// past-output slot (M).  Two distinct output variables get conflated into the
// same slot, so `o1[t]>0 && o2[t]<0` becomes "Y>0 && Y<0" — unsatisfiable in
// any T_3 type — and the encoding returns a spurious verdict.  The single
// input slot X conflates inputs the same way; is_algorithm_a_applicable
// declines a second input stream.
// Returns the number of distinct output streams the atoms' sides name.
template <NodeType node>
static size_t count_distinct_output_vars(
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	std::set<std::string> names;
	for (auto& [p, _] : atoms) for (tref f : qlt_comparisons_of<node>(p)) {
		const auto& t = tree<node>::get(f);
		if (!t.has_child()) continue;
		auto add_side = [&](tref side) {
			if (!side) return;
			tref iv = tree<node>::get(side).find_top([](tref n) {
				return is_child<node>(n, tree<node>::io_var); });
			if (!iv) return;
			if (t3_direction_of<node>(iv) == 2)
				names.insert(get_var_name<node>(iv));
		};
		add_side(t[0].first());
		add_side(t[0].second());
	}
	return names.size();
}

// Shared by Algorithm D and the semantic PWR (qlt_semantic_pwr.tmpl.h).
//
// Per-T3-type D-bitmask: bit i of type_A[t] is set iff atom i does not fail in
// T3 type t. Every caller asks alg_a_can_classify first, so no type leaves an
// atom undecided and the bit is the truth of the atom there.
template <NodeType node>
static result<std::vector<int>> qlt_type_A_bitmasks(
	const std::vector<std::pair<tref, std::string>>& atoms,
	const std::vector<omcat::qlt_type3>& T3,
	const std::vector<omcat::rational>& constants)
{
	result<std::vector<int>> r;
	std::vector<int> type_A(T3.size(), 0);
	for (int i = 0; i < (int)atoms.size(); ++i)
		for (size_t t = 0; t < T3.size(); ++t) {
			TAU_TRY(auto h, qlt_atom_holds_in_type3<node>(
				atoms[(size_t) i].first, T3[t], constants));
			if (h != atom_verdict::fails) type_A[t] |= (1 << i);
		}
	return r.with_value(std::move(type_A));
}

// Rename the skeleton's p_i propositions to d_i on word boundaries,
// highest index first so p1 is not clobbered while renaming p10.
static inline std::string rename_skeleton_props_to_d(std::string phi_star,
	int K)
{
	for (int i = K; i-- > 0; ) {
		std::string fp = "p" + std::to_string(i);
		std::string td = "d_" + std::to_string(i);
		size_t pos = 0;
		while ((pos = phi_star.find(fp, pos)) != std::string::npos) {
			size_t end = pos + fp.size();
			bool l_ok = pos == 0
				|| (!std::isalnum((unsigned char)phi_star[pos-1])
				    && phi_star[pos-1] != '_');
			bool r_ok = end >= phi_star.size()
				|| (!std::isalnum((unsigned char)phi_star[end])
				    && phi_star[end] != '_');
			if (l_ok && r_ok) {
				phi_star.replace(pos, fp.size(), td);
				pos += td.size();
			} else pos = end;
		}
	}
	return phi_star;
}
/**
 * @brief Decide @p fm by Algorithm D, when `ltl-alg D` asks for it and qlt's
 * order types can encode the formula.
 *
 * Declining and proving unrealizable are different answers: the first lets core
 * fall through to the default path, the second is final. Algorithm D produces
 * both, so the result carries the distinction rather than collapsing it.
 * Every other `ltl-alg` value, and a formula D does not apply to, declines:
 * the default path, whose data game decides qlt over its order types, decides
 * it then.
 * @param fm The LTL(ABA) formula.
 * @param atoms Its data atoms with their proposition names.
 * @return Solved, unrealizable or declined; an error when a constant
 * collection, a skeleton, ltlsynt or the HOA parse fails.
 */
template <NodeType node>
static result<propositional_synthesis<node>> qlt_try_propositional_synthesis(
	tref fm, const std::vector<std::pair<tref, std::string>>& atoms)
{
	result<propositional_synthesis<node>> r;
	LOG_TRACE << "qlt_try_propositional_synthesis/fm: " << LOG_FM(fm);

	if (ltl_algorithm_choice() != "D")
		return r.with_value(synthesis_declined<node>());

	ltl_aba_solution<node> sol;
	sol.atoms = atoms;

	bool alg_d_has_input = false;
	for (auto& [f, _] : sol.atoms)
		if (atom_has_any_input<node>(f)) { alg_d_has_input = true; break; }
	// D reads each atom off a T_3 type, so it needs one output slot, and
	// every atom decided by every T_3 type
	bool alg_d_classifiable = false;
	if (!alg_d_has_input
	    && is_algorithm_a_applicable<node>(sol.atoms)
	    && count_distinct_output_vars<node>(sol.atoms) <= 1) {
		TAU_TRY(alg_d_classifiable,
			alg_a_can_classify<node>(fm, sol.atoms));
	}
	if (!alg_d_classifiable) {
		LOG_DEBUG << "Algorithm D not applicable (input variables, non-qlt, "
			"large lookback, several outputs or an atom outside T_3): "
			"default routing";
		return r.with_value(synthesis_declined<node>());
	}

	TAU_TRY(auto constants, omcat::collect_qlt_constants<node>(fm));
	auto T3 = omcat::enumerate_qlt_T3(constants);
	int K = (int)sol.atoms.size();
	size_t T1_size = 2 * constants.size() + 1;

	// Compute D-bitmask for each T3 type.
	TAU_TRY(auto type_A,
		qlt_type_A_bitmasks<node>(sol.atoms, T3, constants));

	// Build φ*(D_i).
	TAU_TRY(auto phi_star_skel, ltl_skeleton<node>(fm, sol.atoms));
	std::string phi_star = rename_skeleton_props_to_d(
		std::move(phi_star_skel), K);

	LOG_DEBUG << "Algorithm D over " << K << " atoms, " << T3.size()
		<< " T_3 types, |T_1| = " << T1_size << ", skeleton phi*: "
		<< phi_star;

	// LG-12: fixed initial memory ρ₀ = type_of(0) — the
	// interpreter's own lookback-at-t=0 convention.
	TAU_TRY(auto realizable, alg_d::solve_algorithm_d(phi_star,
		T1_size, T3, type_A, K,
		alg_d::initial_memory(constants)));
	LOG_DEBUG << "Algorithm D verdict: "
		<< (realizable ? "realizable" : "unrealizable");

	if (!realizable) {
		count_ltl_route("qlt algorithm D");
		return r.with_value(synthesis_unrealizable<node>());
	}

	// Realizable: call ltlsynt for the strategy automaton.
	//
	// The automaton carries the d_i names, so sol.atoms is renamed
	// to d_i: the ABA oracle and the safety
	// encoding match atoms by name. The strategy call carries the
	// add_consistency_constraints suffix the default path uses,
	// over the renamed atoms, so ltlsynt cannot pick an
	// output-contradictory edge (`d_0 & d_1` for (o1>0) U (o1<0),
	// ALG-D-28): the data-infeasible combinations are excluded from
	// the strategy instead of being scored by the oracle afterwards.
	for (int i = 0; i < K; ++i)
		sol.atoms[(size_t) i].second = "d_" + std::to_string(i);
	std::string strategy_skeleton = phi_star;
	TAU_TRY_VOID(add_consistency_constraints<node>(sol.atoms,
		strategy_skeleton, nullptr, /*polarity_complete=*/false,
		/*seed_input_assumptions=*/""));
	std::vector<std::string> D_outs;
	for (int i = 0; i < K; ++i) D_outs.push_back("d_" + std::to_string(i));
	TAU_TRY(auto ltlsynt_out, call_ltlsynt(strategy_skeleton, {}, D_outs));
	auto& [real2, hoa_text] = ltlsynt_out;
	if (!real2) {
		// The propositional call disagrees with D: neither answer is
		// taken, and the default path decides the formula.
		LOG_DEBUG << "The ltlsynt strategy call disagrees with "
			"Algorithm D: the default path decides";
		return r.with_value(synthesis_declined<node>());
	}
	sol.skeleton = strategy_skeleton;
	sol.output_props = D_outs;
	TAU_TRY(sol.aut, parse_hoa(hoa_text));
	count_ltl_route("qlt algorithm D");
	return r.with_value(synthesis_solved(sol));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_LTL_SYNTHESIS_TMPL_H__
