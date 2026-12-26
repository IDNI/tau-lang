// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__

#include "boolean_algebras/tau/tau_ba.h"

#include <map>
#include <set>
#include <unordered_map>

#include "tau_spec.h"
#include "tau_diagnostics.h"
#include "reset_hooks.h"
#include "ltl_aba_limits.h"
#include "engine_streams.h"
#include "value_parameters.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "backends/bdds/babdd.h"
#include "backends/bdds/boolean_expr.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <deque>
#include <functional>
#include <type_traits>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_ba"

namespace idni::tau_lang {

// tau_memory_budget.h, which comes later (private_session_scope)
inline int& with_budget_depth();

// normalizer.tmpl.h
template <NodeType node>
tref drop_temporal_wrappers(tref fm);

namespace detail {

// Memos for the normalize passes on immutable tau constants: trees are
// hash-consed, so keying by the constant's main tref turns a repeat pass
// into a lookup, and a row lives as long as its key tree.
template <typename node>
struct tau_decision_cache {
	/// Memo of `normalize_tau`: main tree -> normalized main, or for a
	/// term whose literals stayed the same, term -> rebuilt main. One table
	/// for finite and one for infinite traces (`ltl-semantics`): the normal
	/// forms can differ, and a constant is read over the same ones wherever
	/// it is asked (`tau_constant_traces_scope`).
	template <bool Term = false>
	static auto& normalize_memo() {
		using cache_t = subtree_unordered_map<node, tref>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
	/// The main of a complement built by `operator~` -> the main of the
	/// element it negates (`negates_realizable`). Simplified complements
	/// keep that link only under the reading that simplified them.
	static auto& complement_bases() {
		using cache_t = subtree_unordered_map<node, tref>;
		static cache_t& inf = tree<node>::template create_cache<cache_t>();
		static cache_t& fin = tree<node>::template create_cache<cache_t>();
		return ltl_finite_routing() ? fin : inf;
	}
};

} // namespace detail

namespace tau_ba_detail {

// A constant is a question of its own, and has one answer wherever it is asked.
// While one of these lives, what the question around it has switched is set
// aside. Every operation of the algebra holds one, since the memos of the
// answers do not say where a constant was asked. What is set aside:
// - The width of a pass. The elimination of quantifiers computes the formula
//   around the constant at the width of the types, where `o1[t] + 1 = 0` has a
//   solution that it has not under bv-widening; its atoms were widened before,
//   those of the constant were not.
// - The game of a revision without a warm-up (ltl_skeleton_without_warm_up),
//   which goes on from the values played. A constant is asked from its start.
// - The number of undecided parts a formula may have (undecided_parts_below).
template <typename node>
struct own_question_scope {
	pack_outside_own_width_scopes<node> widths;
	const bool without_warm_up
		= std::exchange(ltl_skeleton_without_warm_up, false);
	const undecided_parts_scope any_parts{
		std::numeric_limits<size_t>::max() };
	own_question_scope() {}
	~own_question_scope() {
		ltl_skeleton_without_warm_up = without_warm_up; }
	own_question_scope(const own_question_scope&) = delete;
	own_question_scope& operator=(const own_question_scope&) = delete;
};

} // namespace tau_ba_detail

// Main formula of `fm` with its temporal quantifiers normalized;
// normalize_scopes=false leaves the formulas below the temporal
// quantifiers as they are. Used by ~, &, |, ^ below so newly combined
// mains stay in a comparable form; the rec relations are left untouched.
template <typename... BAs>
requires BAsPack<BAs...>
static result<tref> normalized_tau_ba_main(const tau_ba<BAs...>& fm) {
	using node = typename tau_ba<BAs...>::node;
	const tau_ba_detail::own_question_scope<node> own_question;
	// Memoised per main tree: every Boolean operation on constants
	// (~, &, |, +) normalises the temporal layer of its operands, and the
	// same constants are operands over and over. Same key discipline as
	// cached_tau_ba_predicate: the main tree identifies the element only
	// when it carries no recurrence relations.
	result<tref> r;
	if (!fm.nso_rr.rec_relations.empty()) {
		tref main = fm.nso_rr.main->get();
		TAU_TRY(tref normalized,
			(normalize_temporal_quantifiers<node, false>(main)));
		return r.with_value(normalized);
	}
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	tref key = fm.nso_rr.main->get();
	if (auto it = cache.find(key); it != cache.end())
		return r.with_value(it->second);
	// compute before emplace: normalisation can create new trees, and a
	// rehash of `cache` must not happen with a half-built entry in it.
	TAU_TRY(tref res, (normalize_temporal_quantifiers<node, false>(key)));
	return r.with_value(cache.insert_or_assign(key, res).first->second);
}

// The API decides a program-set expression (api::program_set_realizable);
// api.h is included after the algebras, and the call resolves when the
// member is instantiated.
template <NodeType node> struct api;

// The values of the constants a specification is realizable for, as the
// data game gives them exactly (ltl_aba.h, included after the algebras).
template <NodeType node>
result<tref> ltl_data_game_constants_condition(tref fm);

// The set expression of a set of programs (program_set.h). A set built by
// `~`, `|`, `+`, or by `&` with such an operand, keeps the expression it
// came from beside the Boolean combination of its formulas in its main;
// when the expression reads an input the two differ and the expression
// decides.
namespace tau_ba_detail {

template <typename... BAs>
static tref element_main(const tau_ba<BAs...>& x) {
	return x.nso_rr.main ? x.nso_rr.main->get() : nullptr;
}

template <typename... BAs>
static tref element_term_tree(const tau_ba<BAs...>& x) {
	return x.term ? x.term->get() : nullptr;
}

// Whether the term of @p x is the bare constant `1` or `0` of the term
// form (tau_ba::term_constant): the element prints as that constant.
template <typename... BAs>
static bool has_term_constant(const tau_ba<BAs...>& x) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	tref t = element_term_tree(x);
	return t && (tau::get(t).child_is(tau::bf_t)
		|| tau::get(t).child_is(tau::bf_f));
}

// Whether @p x carries a term (tau_ba::is_term_form), whose main the hooks
// must not fold into the typed `bf_t` or `bf_f`: the element is its term
// and keeps it as written, and its main is only the Boolean combination of
// the formulas of its literals. `{ X }:tau | { X }:tau'` has main T.
template <typename... BAs>
static bool keeps_term_form(const tau_ba<BAs...>& x) {
	return element_term_tree(x) != nullptr;
}

// Whether @p x is an expression: a term over literals, not the bare
// constant `1` or `0` of a term (has_term_constant), which is the literal
// of T or F written so.
template <typename... BAs>
static bool is_expression(const tau_ba<BAs...>& x) {
	return element_term_tree(x) && !has_term_constant(x);
}

// The constant 1 (true) or 0 (false) that @p x is written as, `{ T }:tau`,
// `{ F }:tau` or the bare constant of a term; nullopt for any other
// element, whatever a decision would say of it. The operations apply the
// laws of 1 and 0 to it: `x & 1` is x, `x & 0` is 0, `x'` of 1 is 0.
template <typename... BAs>
std::optional<bool> written_constant(const tau_ba<BAs...>& x) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	tref m = element_main(x);
	if (!m || is_expression(x) || !x.nso_rr.rec_relations.empty())
		return std::nullopt;
	if (tau::get(m).equals_T()) return true;
	if (tau::get(m).equals_F()) return false;
	return std::nullopt;
}

// Whether @p t calls a definition, also inside the tau constants it holds.
// Its meaning then depends on the session's definitions, and a memo keyed
// by the tree would outlive a redefinition: the same query would answer
// differently after other commands (determinism).
template <typename node>
bool reads_definitions(tref t) {
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).find_top(is<node, tau::ref>)) return true;
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		if (reads_definitions<node>(
			node::ba::unpack_tau_ba(tc.get_ba_constant()))) return true;
	}
	return false;
}

template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x);

template <typename... BAs>
static trefs statements_of_literal(const tau_ba<BAs...>& x,
	bool join_always = true);

template <typename... BAs>
requires BAsPack<BAs...>
static result<tau_ba<BAs...>> value_of_term(tref t,
	const std::type_identity_t<std::function<
		result<tau_ba<BAs...>>(const tau_ba<BAs...>&)>>& leaf = nullptr,
	subtree_unordered_map<typename tau_ba<BAs...>::node, tref>* normalized = nullptr);

template <typename... BAs>
tref term_with_fewer_literals(tref t);

template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_fewer_literals(
	const tau_ba<BAs...>& x);

// Whether a literal of the term or formula @p t reads an input stream; a
// literal is read with its definitions applied, since a definition can
// read an input (`p(x) := G(i1[t] = x)`).
template <typename... BAs>
bool reads_input(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).is(tau::wff)) return atom_has_any_input<node>(t);
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		auto cst = tc.get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
			e && reads_input<BAs...>(expanded_main(*e))) return true;
	}
	return false;
}

// The literal of the main of @p x: its rules and main, without its term.
// Of a literal, the element itself, its marks aside.
template <typename... BAs>
static tau_ba<BAs...> formula_part(const tau_ba<BAs...>& x) {
	return tau_ba<BAs...>(x.nso_rr.rec_relations, x.nso_rr.main);
}

// @p x marked as written with a read at a relative step other than t
// (tau_ba::written_relative) when @p written: a literal so written, or an
// expression with such a literal.
template <typename... BAs>
static tau_ba<BAs...> marked_written_relative(const tau_ba<BAs...>& x,
	bool written)
{
	if (!written || x.written_relative) return x;
	return tau_ba<BAs...>(x, x.run_update, true);
}

template <typename... BAs>
bool decision_awaits_inputs(const tau_ba<BAs...>& x, bool of_one,
	bool* failed = nullptr);

// Whether the decisions of @p x go through its compiled set expression
// (program_set.h) and not through its main: it is an expression whose
// literals read an input, or one whose emptiness or that of its
// complement one trace per intersection does not decide
// (decision_awaits_inputs). Only an input-free expression with at most one
// complement per intersection is the Boolean combination of its literals
// that its main is.
// Memoized by the term: is_zero, is_one, the conditions on the
// uninterpreted constants, normalize_tau and printing ask it of the same
// element again and again, and each answer walks the term and counts the
// complements of its compiled structure. The verdict is a function of the
// term tree, except where a literal calls a session definition (the
// definition can read an input, and a redefinition changes it): such a
// term is marked and decided each time, as term_is_zero keeps it. A count
// whose compiled structure failed is decided each time too, so that its
// failure is noted at every boundary that reads it.
template <typename... BAs>
static bool has_input_term(const tau_ba<BAs...>& x) {
	const tau_constant_traces_scope traces;
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!is_expression(x)) return false;
	tref t = element_term_tree(x);
	enum : unsigned char { no, yes, calls_definitions };
	using cache_t = subtree_unordered_map<node, unsigned char>;
	static cache_t& memo = tau::template create_cache<cache_t>();
	auto it = memo.find(t);
	if (it != memo.end() && it->second != calls_definitions)
		return it->second == yes;
	const bool known = it != memo.end();
	bool failed = false;
	const bool v = reads_input<BAs...>(t)
		|| decision_awaits_inputs(x, false, &failed)
		|| decision_awaits_inputs(x, true, &failed);
	if (known || failed) return v;
	memo.insert_or_assign(t, reads_definitions<node>(t)
		? calls_definitions : v ? yes : no);
	return v;
}

// Whether @p x is read by its normalization alone (run_normalizes_to): an
// update the run carries (tau_ba::run_update), inside a run
// (run_update_scope). Whether it has a program depends on the steps
// before the one it takes effect at, which the element does not know, and
// deciding it from step 0 answers another question: after `i2[0] = 1`,
// `G(O(i2[t] = 1))` has a program, though it has none from step 0. So it
// is 0 or 1 only when its normalization is F or T, none of its paths is
// decided, and the revision decides it with the run's steps. Any other
// value, a tau value of the run that flows into no update among them, is
// decided as a specification is.
template <typename... BAs>
static bool read_with_run(const tau_ba<BAs...>& x) {
	return x.run_update && run_update_depth > 0 && x.nso_rr.main;
}

// Whether the formula of @p x, its main or a recurrence relation, reads a
// step before the one it is read at: a past operator (`S`, `T`, `O`, `H`), typed in
// place or in the body of a definition it calls.
// An update the run carries with such a formula is read by its
// normalization alone (read_with_run).
template <typename... BAs>
static bool reads_steps_before(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	auto reads = [](tref fm) {
		return fm && tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.child_is(tau::wff_since)
				|| t.child_is(tau::wff_trigger)
				|| t.child_is(tau::wff_once)
				|| t.child_is(tau::wff_historically);
		}) != nullptr;
	};
	if (!x.nso_rr.main) return false;
	if (reads(expanded_main(x))) return true;
	for (const auto& rel : x.nso_rr.rec_relations)
		if (reads(rel.second->get())) return true;
	return false;
}

// Whether the literal @p x looks back (`x[t-k]`) and asks something only at steps
// its lookback reaches before step 0: `G ([t = 0] -> o1[t] = o2[t-1])`, typed in
// place or in the body of a definition the literal calls. As a
// specification it is met by every program, since a clause starts at its deepest
// lookback. As an update it reads the steps of the run before it, and asks o1 at
// the step it takes effect at. So such a value is read by its normalization alone
// too (read_with_run), or the update would be T and do nothing. An expression does
// so when one of its literals does: that operand would be T, and with it a union.
template <typename... BAs>
static bool asks_before_its_lookback(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!x.nso_rr.main) return false;
	if (is_expression(x)) {
		for (tref c : tau::get(element_term_tree(x)).select_all(
			[](tref n) { return tau::get(n).is_ba_constant(); }))
		{
			const auto& tc = tau::get(c);
			if (!is_spec_type<node>(tc.get_ba_type())) continue;
			auto cst = tc.get_ba_constant();
			if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
				e && asks_before_its_lookback(*e)) return true;
		}
		return false;
	}
	const auto& main = tau::get(expanded_main(x));
	if (main.equals_T() || !main.find_top(is<node, tau::constraint>))
		return false;
	if (get_max_shift<node>(main.select_top(is_child<node, tau::io_var>)) <= 0)
		return false;
	auto decided = normalize_tau(x);
	if (!decided.has_value() || !decided.value().nso_rr.main
		|| !tau::get(decided.value().nso_rr.main->get()).equals_T())
			return false;
	// A value of always statements about steps that asks nothing at those
	// steps either, as `G ([t = 0] -> ([t > 0] -> o1[t] = o1[t-1]))`, is no
	// update: it is T.
	trefs statements{ expanded_main(x) };
	while (!statements.empty()) {
		const tref st = statements.back();
		statements.pop_back();
		const auto& s = tau::get(st);
		if (s.equals_T()) continue;
		if (s.child_is(tau::wff_and)) {
			statements.push_back(s[0].first());
			statements.push_back(s[0].second());
			continue;
		}
		if (!s.child_is(tau::wff_always)) return true;
		const tref body = tau::trim2(st);
		if (tau::get(body).find_top(is_temporal_quantifier<node>))
			return true;
		const int_t start = static_cast<int_t>(get_max_shift<node>(
			tau::get(body).select_top(is_child<node, tau::io_var>)));
		for (int_t u = 0; u < start; ++u) {
			subtree_map<node, tref> at;
			for (tref c : tau::get(body).select_top(
				is<node, tau::constraint>))
					at.emplace(c, tau::trim(ctn_holds_at<node>(c, u)
						? tau::_T() : tau::_F()));
			auto asked = normalize_non_temp<node>(
				rewriter::replace<node>(body, at));
			if (!asked.has_value()
				|| !tau::get(asked.value()).equals_T()) return true;
		}
	}
	return false;
}

// The most complements one intersection holds in an expression and in its
// complement, with the complements pushed to the literals; nullopt when
// every intersection is empty whatever the inputs (it holds `F` or `T'`).
template <NodeType node>
struct complement_counts {
	std::optional<size_t> pos; // of the expression
	std::optional<size_t> neg; // of its complement
};

// The sum of two counts (an intersection), the larger (a union).
static inline std::optional<size_t> sum_counts(
	const std::optional<size_t>& a, const std::optional<size_t>& b)
{
	if (!a || !b) return std::nullopt;
	return *a + *b;
}
static inline std::optional<size_t> max_counts(
	const std::optional<size_t>& a, const std::optional<size_t>& b)
{
	if (!a) return b;
	if (!b) return a;
	return std::max(*a, *b);
}

// The counts of @p e wanted (@p want_pos, @p want_neg), in one pass: a
// symmetric difference holds each operand in both polarities and copies
// nothing. It counts like the expanded `(a & b') | (a' & b)`, its
// complement like `(a & b) | (a' & b')`.
template <NodeType node>
static complement_counts<node> complement_counts_of(
	const program_set_expr<node>& e, bool want_pos, bool want_neg)
{
	using Expr = program_set_expr<node>;
	using kind = typename Expr::kind;
	using tau = tree<node>;
	auto spec_is = [](const Expr& lit, bool one) {
		const auto& t = tau::get(lit.spec);
		return one ? t.equals_T() : t.equals_F();
	};
	switch (e.op) {
	case kind::literal: {
		complement_counts<node> r;
		if (want_pos && !spec_is(e, false)) r.pos = 0;
		if (!want_neg || spec_is(e, true)) return r;
		// The streams of the literal are read with the session's
		// definitions applied, as reads_input reads them: a literal
		// that reaches its streams only through a definition asks for
		// a path as well. The spec as it is when the application
		// fails (the report waits for the next boundary).
		tref spec = e.spec;
		if (tau::get(spec).find_top(is<node, tau::ref>)) {
			use_hooks_guard<node> hooks_on(true);
			auto applied = apply_defs_to_spec<node>(spec);
			if (applied.has_value()) spec = applied.value();
			else note_pending_failure(std::move(applied));
		}
		// A complement of a literal over no stream is none or every
		// program, and asks for no path of its own.
		r.neg = tau::get(spec).find_top(
			is_child<node, tau::io_var>) ? 1 : 0;
		return r;
	}
	case kind::complement: {
		auto a = complement_counts_of<node>(e.args[0], want_neg, want_pos);
		return { a.neg, a.pos };
	}
	case kind::intersection: {
		auto a = complement_counts_of<node>(e.args[0], want_pos, want_neg);
		auto b = complement_counts_of<node>(e.args[1], want_pos, want_neg);
		return { sum_counts(a.pos, b.pos), max_counts(a.neg, b.neg) };
	}
	case kind::set_union: {
		auto a = complement_counts_of<node>(e.args[0], want_pos, want_neg);
		auto b = complement_counts_of<node>(e.args[1], want_pos, want_neg);
		return { max_counts(a.pos, b.pos), sum_counts(a.neg, b.neg) };
	}
	case kind::symmetric_difference: {
		auto a = complement_counts_of<node>(e.args[0], true, true);
		auto b = complement_counts_of<node>(e.args[1], true, true);
		return {
			max_counts(sum_counts(a.pos, b.neg), sum_counts(a.neg, b.pos)),
			max_counts(sum_counts(a.pos, b.pos), sum_counts(a.neg, b.neg)) };
	}
	}
	return { 0, 0 };
}

// The most complements one intersection of @p e holds, with the
// complements of @p e pushed to its literals; nullopt when every
// intersection is empty whatever the inputs (it holds `F` or `T'`).
template <NodeType node>
static std::optional<size_t> complements_per_intersection(
	const program_set_expr<node>& e)
{
	return complement_counts_of<node>(e, true, false).pos;
}

// Whether the emptiness (@p of_one false) or the fullness (@p of_one true)
// of the input-free term of @p x is not that of the Boolean combination of
// its literals: two complements in one intersection ask for two paths,
// which one trace has not and the inputs of the universe of programs give
// (every program may read any input, also one no literal names).
// A failure to read the term as a set expression is noted (its report
// waits for the next boundary), the answer is false, and @p failed, when
// given, is set.
template <typename... BAs>
bool decision_awaits_inputs(const tau_ba<BAs...>& x, bool of_one,
	bool* failed)
{
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	if (!x.term) return false;
	auto e = program_set_of_term<node>(element_term_tree(x));
	if (!e.has_value()) {
		if (failed) *failed = true;
		return note_pending_failure(std::move(e)), false;
	}
	expr pushed = nnf_program_set<node>(
		of_one ? expr::complement(e.value()) : e.value());
	return complements_per_intersection<node>(pushed).value_or(0) >= 2;
}

// The term of the element: its own, else the constant `{main}:tau` of its
// formula, built with the hooks off so that it stays a leaf.
template <typename... BAs>
static tref element_term(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (tref t = element_term_tree(x); t) return t;
	use_hooks_guard<node> hooks_off(false);
	return tau::get(tau::bf, tau::get_ba_constant(
		typename node::constant(formula_part(x)), tau_type<node>()));
}

// The constant the term @p t is, when it is one tau constant.
template <typename... BAs>
static std::optional<tau_ba<BAs...>> constant_of_term(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (n.has_child() && n[0].is_ba_constant()
		&& is_tau_type<node>(n[0].get_ba_type()))
	{
		auto cst = n[0].get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst)) return *e;
	}
	return std::nullopt;
}

// The term of the complement of @p x: a double complement is the element.
template <typename... BAs>
static tref complement_term(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	tref t = element_term(x);
	if (tau::get(t).child_is(tau::bf_neg)) return tau::get(t)[0].first();
	return tau::build_bf_neg(t);
}

// Whether the formula of @p x holds a call of a definition, the constants in
// it aside.
template <typename... BAs>
static bool holds_call(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	return x.nso_rr.main && tau::get(x.nso_rr.main->get()).find_top(
		is<node, tau::ref>) != nullptr;
}

// The normalized main of @p x for a Boolean operator, which is total: a
// main that does not normalize is used as it is, and the report of the
// failure waits for the next boundary. One with a call is used as it is too:
// a call shows no stream, and `sometimes p()` would lose its operator as a
// formula without time.
template <typename... BAs>
requires BAsPack<BAs...>
static tref normalized_main_or_own(const tau_ba<BAs...>& x) {
	if (holds_call(x)) return x.nso_rr.main->get();
	auto normalized = normalized_tau_ba_main(x);
	if (normalized.has_value()) return normalized.value();
	note_pending_failure(std::move(normalized));
	return x.nso_rr.main->get();
}

// A call of a definition: its name and the number of its arguments.
using call_key = std::pair<std::string, size_t>;

template <typename node>
static call_key key_of_call(tref r) {
	using tau = tree<node>;
	call_key key;
	for (tref c : tau::get(r).get_children()) {
		const auto& ct = tau::get(c);
		if (ct.is(tau::sym)) key.first = ct.get_string();
		else if (ct.is(tau::ref_args)) key.second = ct.children_size();
	}
	return key;
}

// The definitions @p x holds, by name and arity of their heads.
template <typename... BAs>
static std::set<call_key> defined_calls(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	std::set<call_key> defined;
	for (const auto& [head, body] : x.nso_rr.rec_relations) {
		tref h = head->get();
		if (!tau::get(h).is(tau::ref))
			h = tau::get(h).find_top(is<node, tau::ref>);
		if (h) defined.insert(key_of_call<node>(h));
	}
	return defined;
}

// The calls in @p main and in the bodies of @p x that no definition of @p x
// answers: the ones the session's definitions answer.
template <typename... BAs>
static std::set<call_key> session_calls(const tau_ba<BAs...>& x, tref main,
	const std::set<call_key>& defined)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	std::set<call_key> calls;
	auto scan = [&](tref t) {
		for (tref r : tau::get(t).select_all(is<node, tau::ref>))
			if (auto k = key_of_call<node>(r); !defined.contains(k))
				calls.insert(k);
	};
	scan(main);
	for (const auto& [head, body] : x.nso_rr.rec_relations)
		scan(body->get());
	return calls;
}

// The definitions of @p x for the name and arity @p key, in order.
template <typename... BAs>
static rewriter::rules definitions_of(const tau_ba<BAs...>& x,
	const call_key& key)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	rewriter::rules out;
	for (const auto& rule : x.nso_rr.rec_relations) {
		tref h = rule.first->get();
		if (!tau::get(h).is(tau::ref))
			h = tau::get(h).find_top(is<node, tau::ref>);
		if (h && key_of_call<node>(h) == key) out.push_back(rule);
	}
	return out;
}

// @p t with the name of every call listed in @p names replaced.
template <typename node>
tref rename_calls(tref t, const std::map<call_key, std::string>& names,
	std::unordered_map<tref, tref>& memo)
{
	using tau = tree<node>;
	if (auto it = memo.find(t); it != memo.end()) return it->second;
	trefs children;
	bool changed = false;
	for (tref c : tau::get(t).get_children()) {
		tref renamed = rename_calls<node>(c, names, memo);
		changed = changed || renamed != c;
		children.push_back(renamed);
	}
	if (tau::get(t).is(tau::ref))
		if (auto it = names.find(key_of_call<node>(t)); it != names.end()) {
			for (tref& c : children)
				if (tau::get(c).is(tau::sym))
					c = tau::get(tau::sym, it->second);
			changed = true;
		}
	if (!changed) return memo[t] = t;
	const auto value = tau::get(t).value;
	return memo[t] = tau::get(value, children);
}

// The rules of @p a and @p b side by side, for the mains @p am and @p bm
// of an operation on the two constants. A definition is local to the
// constant that holds it: one list of rules gives a call to the first rule
// that matches, so the constant that comes second would read the
// definition of the other when both define a name, and one that defines a
// name would answer the call of the other that means the session's
// definition of it. The name is then changed to a new one in the constant
// that can take it (the later one when both define it differently), in its
// rules and in its main. Two constants that define a name the same way
// share its rules as before.
template <typename... BAs>
requires BAsPack<BAs...>
static rewriter::rules merge_rules_by_name(const tau_ba<BAs...>& a,
	const tau_ba<BAs...>& b, tref& am, tref& bm)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (a.nso_rr.rec_relations.empty() && b.nso_rr.rec_relations.empty())
		return {};
	const auto defined_a = defined_calls<BAs...>(a);
	const auto defined_b = defined_calls<BAs...>(b);
	const auto session_a = session_calls<BAs...>(a, am, defined_a);
	const auto session_b = session_calls<BAs...>(b, bm, defined_b);
	std::map<call_key, std::string> rename_a, rename_b;
	// a name that is no name in either constant
	std::set<std::string> used;
	for (const auto* keys : { &defined_a, &defined_b, &session_a,
		&session_b })
			for (const auto& k : *keys) used.insert(k.first);
	auto fresh = [&used](const call_key& k) {
		for (size_t i = 1;; ++i)
			if (auto name = k.first + "_" + std::to_string(i);
				used.insert(name).second) return name;
	};
	for (const auto& k : defined_b)
		if (session_a.contains(k) || (defined_a.contains(k)
			&& definitions_of<BAs...>(a, k) != definitions_of<BAs...>(b, k)))
				rename_b.emplace(k, fresh(k));
	for (const auto& k : defined_a)
		if (session_b.contains(k)) rename_a.emplace(k, fresh(k));
	// the trees keep their shape: only the names change
	use_hooks_guard<node> hooks_off(false);
	rewriter::rules out;
	auto add = [&](const tau_ba<BAs...>& x, tref& m,
		const std::map<call_key, std::string>& names)
	{
		// one memo per constant: a subtree both mains share is renamed
		// by the names of each, not by those of the first that met it
		std::unordered_map<tref, tref> memo;
		if (!names.empty()) m = rename_calls<node>(m, names, memo);
		for (const auto& [head, body] : x.nso_rr.rec_relations)
			out.emplace_back(
				names.empty() ? head
					: tau::geth(rename_calls<node>(head->get(), names, memo)),
				names.empty() ? body
					: tau::geth(rename_calls<node>(body->get(), names, memo)));
	};
	add(a, am, rename_a);
	add(b, bm, rename_b);
	return out;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, htref main)
		: nso_rr({ rec_relations, main }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, tref main)
		: nso_rr({ rec_relations, tau::geth(main) }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(htref main) : nso_rr({ main }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(tref main) : nso_rr({ tau::geth(main) }) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const rewriter::rules& rec_relations, tref main,
	tref term)
	: nso_rr(rec_relations, main ? tau::geth(main) : htref{}),
	  term(term ? tau::geth(term) : htref{}) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const tau_ba<BAs...>& x, bool run_update)
	: nso_rr(x.nso_rr), term(x.term), run_update(run_update),
	  written_relative(x.written_relative) {}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba(const tau_ba<BAs...>& x, bool run_update,
	bool written_relative)
	: nso_rr(x.nso_rr), term(x.term), run_update(run_update),
	  written_relative(written_relative) {}

template<typename ... BAs> requires BAsPack<BAs...>
tau_ba<BAs...>::tau_ba() : nso_rr() {}

template <typename... BAs>
requires BAsPack<BAs...>
auto tau_ba<BAs...>::operator<=>(const tau_ba<BAs...>&) const = default;

namespace tau_ba_detail {

// Whether @p m reads a stream at a relative offset. Mains that read none
// hold always parts that all start at step 0.
template <typename node>
static bool reads_relative_offset(tref m) {
	using tau = tree<node>;
	return m && tau::get(m).find_top([](tref n) {
		const auto& x = tau::get(n);
		return x.is(tau::shift) || x.is(tau::fwd_shift); });
}

/**
 * @internal
 * @brief @p x with the definitions it holds applied, when they read a stream
 * at a relative offset and leave no call in its formula; nothing otherwise.
 *
 * The start of an always part is read from its formula, and
 * `{ q(x) := o2[t-1] = x. always q(0) }:tau` shows no lookback behind the
 * call. Met as written with `{ always o1[t] = 0 }:tau`, its always part joined
 * the other one, which then started at step 1 and left o1[0] free.
 * @endinternal
 */
template <typename... BAs>
std::optional<tau_ba<BAs...>> with_own_lookbacks(
	const tau_ba<BAs...>& x)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (x.term || x.nso_rr.rec_relations.empty() || !x.nso_rr.main)
		return std::nullopt;
	auto applied = apply_defs_to_constant<node>(x.nso_rr, x.run_update);
	if (!applied.has_value()) {
		note_pending_failure(std::move(applied));
		return std::nullopt;
	}
	tref m = applied.value();
	if (!reads_relative_offset<node>(m)
		|| tau::get(m).find_top(is<node, tau::ref>)) return std::nullopt;
	return marked_written_relative(tau_ba<BAs...>(tau::geth(m)),
		x.written_relative);
}

/**
 * @internal
 * @brief The negation @p nnf of the main of a formula constant, in
 * negation normal form, with each always statement outside every temporal
 * operator written as a clause of its own, `φ W F`
 * (program_set_detail::always_as_own_clause).
 *
 * The normalized main holds one always part per clause, so the always
 * statements of the negation are the negations of its sometimes
 * statements, each of which starts at its own lookback. A decision would
 * merge them into one always part that starts at the deepest lookback
 * among them, and the steps before that start would go unasked: the
 * complement of `{ F o1[t] = 0 || F o2[t-1] = 0 }:tau` would leave o1[0]
 * free, where the constant asks o1[0] = 0, and would not be disjoint from
 * it. As a clause of its own each keeps its start: `φ W F` is `always φ`
 * from its own deepest lookback. The negation of a merged always part is
 * one sometimes statement of the disjunction of the negated bodies, which
 * keeps the start of the part, and the negation of `φ W F` is `F !φ`
 * (to_nnf, `ψ R T = T`). Negations that read no stream at a relative
 * offset are left as they are.
 * @endinternal
 */
template <typename node>
static tref complement_own_starts(tref nnf) {
	// over finite traces every statement starts at step 0
	if (ltl_finite_routing() || !reads_relative_offset<node>(nnf)) return nnf;
	tref own = program_set_detail::always_as_own_clause<node>(nnf);
	if (own != nnf) {
		LOG_DEBUG << "Complement with the start of each of its always "
			"statements: " << LOG_FM(own);
	}
	return own;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator~() const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	// Inside a run an update the run carries keeps the negation in place
	// as its main: its normalization, which reads it (read_with_run), then
	// folds `x & x'` to F. The complement of such an update is one, and it
	// is the complement of its set of programs, not the negation of its
	// specification: it keeps the term `x'`, which the revision compiles
	// (interpreter::update_specification). A double complement is the
	// element.
	if (tau_ba_detail::read_with_run(*this)) {
		tref t = tau_ba_detail::complement_term(*this);
		if (auto c = tau_ba_detail::constant_of_term<BAs...>(t))
			return tau_ba<BAs...>(*c, true);
		return tau_ba<BAs...>(tau_ba_detail::marked_written_relative(
			tau_ba<BAs...>(nso_rr.rec_relations,
				tau::build_wff_neg(nso_rr.main->get()), t),
			written_relative), true);
	}
	if (run_update)
		return tau_ba<BAs...>(~tau_ba<BAs...>(*this, false), true);
	// The negation of the specification is not the complement of its set
	// of programs: one input path breaking it puts a program outside. The
	// expression `x'` is the element, and decides once the universe of
	// programs gives it more than one trace per intersection or a literal
	// reads an input (program_set.h, has_input_term). A double complement
	// is the element.
	if (auto c = tau_ba_detail::written_constant(*this))
		return tau_ba_detail::marked_written_relative(
			term ? term_constant(!*c)
				: tau_ba<BAs...>(*c ? tau::_F() : tau::_T()),
			written_relative);
	tref t = tau_ba_detail::complement_term(*this);
	if (auto c = tau_ba_detail::constant_of_term<BAs...>(t)) return *c;
	// Beside it, the negation, pushed in at the end in order to keep
	// normalized forms after double negation, with each always statement
	// keeping its start (complement_own_starts): the main an input-free
	// expression is decided by.
	tref nmain = tau_ba_detail::complement_own_starts<node>(to_nnf<node>(
		tau::build_wff_neg(tau_ba_detail::normalized_main_or_own(*this))));
	// The complement of a literal records the specification it negates
	// (negates_realizable); the main identifies the literal only without
	// rec relations.
	if (!term && nso_rr.rec_relations.empty())
		detail::tau_decision_cache<node>::complement_bases()
			.insert_or_assign(nmain, nso_rr.main->get());
	return tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nso_rr.rec_relations, nmain, t), written_relative);
}

/**
 * @internal
 * @brief Whether the main of @p fm is the negation of a specification that
 * is realizable as written (`operator~` records the specification of the
 * literal it complements). A program that realizes a specification produces a trace of
 * it, and that trace violates the negation: the negation is not valid
 * over traces, and `is_one` and the validity pass of `normalize_tau` need
 * no trace decision of it. The base's realizability is its own memoized
 * `is_zero`, computed when it is not known yet; an undecided or
 * unrealizable base says nothing about the negation.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
static bool negates_realizable(const tau_ba<BAs...>& fm) {
	using node = typename tau_ba<BAs...>::node;
	if (!fm.nso_rr.main || !fm.nso_rr.rec_relations.empty()) return false;
	auto& bases = detail::tau_decision_cache<node>::complement_bases();
	auto it = bases.find(fm.nso_rr.main->get());
	if (it == bases.end()) return false;
	auto zero = tau_ba<BAs...>(tree<node>::geth(it->second)).is_zero();
	const bool realizable = zero.has_value() && !zero.value();
	if (realizable)
		LOG_DEBUG << "Negation of a realizable specification, not valid "
			"over traces: " << LOG_FM(fm.nso_rr.main->get());
	return realizable;
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator&(const tau_ba<BAs...>& other) const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	// an operation on an update the run carries is one (run_update)
	if (run_update || other.run_update)
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			& tau_ba<BAs...>(other, false), true);
	const bool written = written_relative || other.written_relative;
	if (auto c = tau_ba_detail::written_constant(*this))
		return tau_ba_detail::marked_written_relative(
			*c ? other : *this, written);
	if (auto c = tau_ba_detail::written_constant(other))
		return tau_ba_detail::marked_written_relative(
			*c ? *this : other, written);
	// each operand keeps its start, also behind a definition it holds
	if (auto x = tau_ba_detail::with_own_lookbacks(*this))
		return *x & other;
	if (auto y = tau_ba_detail::with_own_lookbacks(other))
		return *this & *y;
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	// The intersection of two sets of programs is the set of the
	// conjunction of the specifications, but over infinite traces each
	// operand keeps its own warm-up, which the one always part of the
	// conjunction does not: an operand that is an expression, reads an input
	// or calls a definition keeps the expression (program_set.h,
	// with_calls_expanded).
	using tau_ba_detail::expanded_main, tau_ba_detail::reads_input;
	if (term || other.term || tau_ba_detail::holds_call(*this)
		|| tau_ba_detail::holds_call(other)
		|| reads_input<BAs...>(expanded_main(*this))
		|| reads_input<BAs...>(expanded_main(other)))
	{
		use_hooks_guard<node> hooks_off(false);
		tref t = tau::build_bf_and(tau_ba_detail::element_term(*this),
			tau_ba_detail::element_term(other));
		auto rules = tau_ba_detail::merge_rules_by_name<BAs...>(
			*this, other, lhs, rhs);
		return tau_ba_detail::marked_written_relative(
			tau_ba<BAs...>(rules, drop_repeated_conjuncts<node>(
				tau::build_wff_and(lhs, rhs)), t), written);
	}
	// Two input-free literals: the literal of the conjunction, a program
	// realizing both specifications exactly when it realizes their
	// conjunction. A decision starts each statement of it at step 0, over
	// infinite traces (constant_at_step_zero) and over finite ones
	// (guard_reads_outside_trace), so `{A} & {B}` is decided as `{A && B}`.
	auto nrec_relations = tau_ba_detail::merge_rules_by_name<BAs...>(
		*this, other, lhs, rhs);
	// Two specs that share clauses (a spec and the one it grew into)
	// join with each shared clause once: a copy only multiplies the paths
	// the decisions of the element expand.
	return tau_ba_detail::marked_written_relative(tau_ba<BAs...>(
		nrec_relations, drop_repeated_conjuncts<node>(
			tau::build_wff_and(lhs, rhs)), nullptr), written);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator|(const tau_ba<BAs...>& other) const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	// as in operator&
	if (run_update || other.run_update)
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			| tau_ba<BAs...>(other, false), true);
	const bool written = written_relative || other.written_relative;
	if (auto c = tau_ba_detail::written_constant(*this))
		return tau_ba_detail::marked_written_relative(
			*c ? *this : other, written);
	if (auto c = tau_ba_detail::written_constant(other))
		return tau_ba_detail::marked_written_relative(
			*c ? other : *this, written);
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	// A program of a union of sets is in one operand for every input, which
	// the disjunction of the specifications does not say: the expression is
	// the element, kept beside the disjunction and compiled with a selector
	// when it decides (program_set.h). `{A}:tau | {B}:tau` is `{A ||| B}`,
	// not `{A || B}`.
	use_hooks_guard<node> hooks_off(false);
	auto rules = tau_ba_detail::merge_rules_by_name<BAs...>(
		*this, other, lhs, rhs);
	return tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(rules, tau::build_wff_or(lhs, rhs),
			tau::build_bf_or(tau_ba_detail::element_term(*this),
				tau_ba_detail::element_term(other))), written);
}

namespace tau_ba_detail {

// Whether @p a and @p b are one element as they are written: two expressions
// with one term, or two literals with one normal form, which is what a step
// commits (normalize_tau). False says nothing.
template <typename... BAs>
static bool same_as_written(const tau_ba<BAs...>& a, const tau_ba<BAs...>& b) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	const tref ta = element_term_tree(a), tb = element_term_tree(b);
	if (ta || tb) return ta && tb && tau::subtree_equals(ta, tb)
		&& a.nso_rr.rec_relations == b.nso_rr.rec_relations;
	auto form = [](const tau_ba<BAs...>& x) -> tref {
		auto n = normalize_tau(x);
		if (n.has_value()) return element_main(n.value());
		// without a normal form a value is decided another way, an
		// update of a run is not
		if (x.run_update) note_pending_failure(std::move(n));
		return nullptr;
	};
	const tref na = form(a), nb = na ? form(b) : nullptr;
	return nb && tau::subtree_equals(na, nb);
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator+(const tau_ba<BAs...>& other) const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	// Two that are one element have no difference, and that is seen here: written
	// out as `(x & y') | (x' & y)`, as below, it is a question about all runs of
	// both, and inside a run (read_with_run), with the start of each statement, it
	// need not normalize to F. A step compares a program as it was typed with the
	// value it committed for an output, its normal form.
	// As in operator&.
	if (run_update || other.run_update) {
		const tau_ba<BAs...> a(*this, true), b(other, true);
		if (tau_ba_detail::read_with_run(a)
			&& tau_ba_detail::same_as_written(a, b))
				return tau_ba<BAs...>(tau_ba<BAs...>(tau::_F()), true);
		return tau_ba<BAs...>(tau_ba<BAs...>(*this, false)
			+ tau_ba<BAs...>(other, false), true);
	}
	const bool written = written_relative || other.written_relative;
	if (auto c = tau_ba_detail::written_constant(*this))
		return tau_ba_detail::marked_written_relative(
			*c ? ~other : other, written);
	if (auto c = tau_ba_detail::written_constant(other))
		return tau_ba_detail::marked_written_relative(
			*c ? ~*this : *this, written);
	// outside a run nobody has the normal forms, and they can be long
	if (run_values_depth > 0 && written_relative == other.written_relative
		&& tau_ba_detail::same_as_written(*this, other))
			return tau_ba<BAs...>(tau::_F());
	auto lhs = tau_ba_detail::normalized_main_or_own(*this);
	auto rhs = tau_ba_detail::normalized_main_or_own(other);
	tref t;
	{
		use_hooks_guard<node> hooks_off(false);
		t = build_bf_xor<node>(tau_ba_detail::element_term(*this),
			tau_ba_detail::element_term(other));
	}
	// The symmetric difference of sets holds a complement and a union: the
	// expression is the element, like theirs (program_set.h). Beside it,
	// the main an input-free expression is decided by: of operands that
	// read back, that of `(x & y') | (x' & y)`, whose
	// complements keep the start of each always statement
	// (complement_own_starts), where the decision of the
	// exclusive or would push the negations in itself and merge the
	// negated sometimes statements of an operand into one always part.
	if (tau_ba_detail::reads_relative_offset<node>(lhs)
		|| tau_ba_detail::reads_relative_offset<node>(rhs))
	{
		auto expanded = (*this & ~other) | (~*this & other);
		return tau_ba_detail::marked_written_relative(tau_ba<BAs...>(
			expanded.nso_rr.rec_relations,
			tau_ba_detail::element_main(expanded), t), written);
	}
	use_hooks_guard<node> hooks_off(false);
	rewriter::rules nrec_relations =
		tau_ba_detail::merge_rules_by_name<BAs...>(*this, other, lhs, rhs);
	return tau_ba_detail::marked_written_relative(tau_ba<BAs...>(
		nrec_relations, tau::build_wff_xor(lhs, rhs), t), written);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator^(const tau_ba<BAs...>& other) const {
	return *this + other;
}

/// The key trees pin_decided_key keeps alive, oldest first. One deque for
/// the program, whichever translation unit decides, so that setting the cap
/// releases every pin above it.
inline std::deque<htref>& decided_key_pins() {
	static std::deque<htref> pins;
	static const bool reset_registered =
		(on_reset([] { pins.clear(); }), true);
	(void)reset_registered;
	return pins;
}

/// Releases the oldest pins until at most `ba_decision_pins` are held. The
/// option `ba-decision-pins` and the api setter call it when they set the cap.
inline void trim_decided_key_pins() {
	auto& pins = decided_key_pins();
	while (pins.size() > ba_decision_pins) pins.pop_front();
}

/*
 * Memoise a Tau-BA constant/valid test over the element's main tree.
 *
 * `is_zero`/`is_one` are what every layer above probes a Tau-BA leaf with --
 * `nso_ba`'s `operator==(tree, bool)` routes through `node::ba::is_zero/is_one`,
 * so each BDD node reduction over Tau-BA content asks the question at least
 * once. Unlike every other BA in the pack, answering it here costs a full
 * temporal decision procedure (`normalizer` re-normalizes and re-applies the
 * recurrence relations, then `is_tau_formula_sat`/`is_tau_impl` unroll the spec
 * to its unbounded continuation). Quantifier elimination over Tau-BA content
 * asks it tens of thousands of times about a handful of distinct elements, so
 * without memoisation a single elimination step runs for hours. Measured on a
 * `run` over nested conditionals with `:tau` streams: 35843 `is_one` and 35892
 * `is_zero` calls in the first two minutes over *three* distinct elements,
 * driving 71735 `transform_to_execution` and 215590 `normalize` calls; the memo
 * takes those to 11 and 26.
 *
 * This is a memo over an unchanged predicate, so no test pins it directly --
 * the existing tau_ba suites cover the answers and the cost is not something a
 * suite can assert without becoming a timing test.
 *
 * Deliberately NOT under `#ifdef TAU_CACHE`: this keeps the algorithm out of a
 * pathological regime rather than shaving a constant factor, and Debug builds
 * (where `TAU_CACHE` is off) run the same specs and the same tests.
 *
 * Registered through `tree<node>`'s GC-aware cache registry, so entries whose
 * key does not survive a sweep are dropped. Keyed by the element's main tree,
 * which is only a complete identity when the element carries no recurrence
 * relations -- `rewriter::rules` is not a tref-shaped key, and `normalizer`
 * folds those rules into the answer. Elements that carry them are therefore
 * computed uncached.
 */
/// Keeps the trees behind the most recent decided rows alive across the
/// interpreter's per-step sweep, so a decision made for a constant at one
/// step is found again at the next (GitHub #92). The caches themselves are
/// registered with the GC and drop any row whose key does not survive; a
/// pinned key survives. Bounded: the oldest pin is released first once
/// `ba_decision_pins` handles are held, and 0 disables the pinning.
template <typename node>
static void pin_decided_key(tref key) {
	if (ba_decision_pins != 0)
		decided_key_pins().push_back(tree<node>::geth(key));
	trim_decided_key_pins();
}

/**
 * @internal
 * @brief Memoise a Tau-BA constant/valid test over the element's main tree
 * (the note above `pin_decided_key` gives the reasons and the key
 * discipline).
 * @param fm The element to decide.
 * @param cache The memo of this predicate, keyed by main tree; used only
 * when @p fm has no recurrence relations.
 * @param compute Decides the normalized formula: `result<bool>(tref)`.
 * @return The verdict, or the report of a failed normalization or decision
 * (a failure is not memoized).
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> cached_tau_ba_predicate(const tau_ba<BAs...>& fm,
	subtree_unordered_map<typename tau_ba<BAs...>::node, bool>& cache,
	auto&& compute)
{
	using node = typename tau_ba<BAs...>::node;
	result<bool> r;
	if (!fm.nso_rr.rec_relations.empty()
		|| tau_ba_detail::reads_definitions<node>(fm.nso_rr.main->get()))
	{
		auto normalized = r.merge_take(
			normalized_constant<node>(fm.nso_rr, fm.run_update));
		if (!normalized) return r;
		auto res = r.merge_take(compute(*normalized));
		if (!res) return r;
		return r.with_value(*res);
	}
	tref key = fm.nso_rr.main->get();
	if (auto it = cache.find(key); it != cache.end())
		return r.with_value(it->second);
	auto normalized = r.merge_take(
		normalized_constant<node>(fm.nso_rr, fm.run_update));
	if (!normalized) return r;
	// compute() before emplace: it can create new trees, and a rehash of
	// `cache` must not happen with a half-built entry in it.
	++tau_ba_predicate_misses;
	auto res = r.merge_take(compute(*normalized));
	if (!res) return r;
	pin_decided_key<node>(key);
	return r.with_value(cache.insert_or_assign(key, *res).first->second);
}

// Splits @p fm into its CNF clauses, an `always` clause further into one
// `always` per clause of its body. Returns 0 with the clauses in @p units,
// or -1 (leaving @p units untouched) when there are fewer than two.
template <typename node>
static int factored_tau_units(tref fm, trefs& units) {
	using tau = tree<node>;
	trefs clauses = get_cnf_wff_clauses<node>(fm);
	for (size_t i = 0; i < clauses.size(); ++i) {
		if (tau::get(clauses[i]).child_is(tau::wff_always)) {
			trefs aw = get_cnf_wff_clauses<node>(
				tau::trim2(clauses[i]));
			clauses[i] = tau::build_wff_always(aw[0]);
			for (size_t j = 1; j < aw.size(); ++j)
				clauses.push_back(
					tau::build_wff_always(aw[j]));
		}
	}
	if (clauses.size() < 2) return -1;
	units = std::move(clauses);
	return 0;
}

// In the body of an `always` unit: a constraint on the time point, a stream
// read at a fixed time point, or a temporal operator of its own.
template <typename node>
static bool at_absolute_time(tref t) {
	using tau = tree<node>;
	const auto& n = tau::get(t);
	return n.is(tau::constraint)
		|| (n.child_is(tau::io_var) && is_io_initial<node>(t))
		|| is_temporal_quantifier<node>(t);
}

/**
 * @brief Whether a unit refers to absolute time.
 *
 * The decision of a formula takes quantities from the formula as a whole,
 * among them the step from which its always part is enforced; a unit or a
 * group decided on its own takes them from itself. An `always` unit whose
 * streams are read at the current step and at steps back from it says the
 * same from every step, so its verdict does not depend on that step. A
 * `sometimes` clause, a stream read at a fixed time point and a constraint
 * on the time point refer to absolute time: their verdict can depend on
 * that step. Two kinds of unit are left to the decision of the whole
 * formula with them: a unit that is no `always` unit, and an `always` unit
 * whose body holds a temporal operator of its own, for which the decision
 * of the whole formula may take another procedure than the decision of a
 * group.
 *
 * Over finite traces the units share the end of the trace, so a unit with
 * temporal operators of its own is never decided apart: it can need more
 * steps than another unit has.
 */
template <typename node>
static bool refers_to_absolute_time(tref unit) {
	using tau = tree<node>;
	return !tau::get(unit).child_is(tau::wff_always)
		|| tau::get(tau::trim2(unit)).find_top(at_absolute_time<node>);
}

/**
 * @internal
 * @brief Per-support-component zero/one decision for a `:tau` constant:
 * its realizability and its validity.
 *
 * `is_zero`/`is_one` decide a constant by running the full temporal decision
 * procedure over its formula. When that formula is a conjunction of units
 * with pairwise disjoint free supports -- the shape a constant takes when
 * independent clauses accumulate into it -- every question pays for all
 * units, although the answer factors: a model of each unit assigns only its
 * own variables, so the programs of units over disjoint supports compose
 * where no unit refers to absolute time (`refers_to_absolute_time`), and
 * validity distributes over conjunction.
 * `factored_tau_realizable`/`factored_tau_valid`
 * decide per unit group and cache the verdicts per group (the `create_cache`
 * discipline of `cached_tau_ba_predicate`, compute before emplace), so a
 * constant that grows by one clause pays for that clause.
 *
 * Supports are compared by variable NAME, not by variable node: `o1[t]`,
 * `o1[t-1]` and `o1[0]` are one stream and must land in one group (a
 * node-identity grouping such as `group_by_shared_vars` would keep them
 * apart); the time offset variable is not part of the support
 * (`get_free_vars` does not descend into io variables). Bound-variable names
 * are included, which can only merge groups, never split them.
 *
 * Conservative gates, each falling back to the monolithic path: any embedded
 * BA constant inside a unit (its support is invisible from the outside), any
 * free variable without a printable name, fewer than two groups, and any
 * unit that refers to absolute time (`refers_to_absolute_time`). A single
 * `always` hull is split into per-unit hulls first (`always` distributes
 * over conjunction). Both decisions are taken at start time 0, which is the
 * only start time the callers use.
 * @endinternal
 */
// Component-wise realizability, the zero test of a constant (decided by
// is_tau_formula_sat, which despite its name decides this realizability);
// -1 = not applicable (fall back), 0 = unrealizable, 1 = realizable. A group whose
// decision fails gives no value and its report; the failure is not cached.
template <typename node>
result<int> factored_tau_realizable(tref fm) {
	using tau = tree<node>;
	result<int> r;
	trefs units;
	if (factored_tau_units<node>(fm, units) < 0) return r.with_value(-1);
	// one pass over the body of a unit finds an embedded constant and a
	// reference to absolute time
	for (tref u : units)
		if (!tau::get(u).child_is(tau::wff_always)
			|| tau::get(tau::trim2(u)).find_top([](tref t) {
				return tree<node>::get(t).is_ba_constant()
					|| at_absolute_time<node>(t); }))
			return r.with_value(-1);
	std::vector<std::vector<std::string>> supp(units.size());
	for (size_t i = 0; i < units.size(); ++i)
		for (tref v : tau::get(units[i]).get_free_vars()) {
			const std::string& nm = get_var_name<node>(v);
			if (nm.empty()) return r.with_value(-1);
			supp[i].push_back(nm);
		}
	// Group the units by shared names. Each name is looked up once in a map
	// to the component that holds it, and merged components are joined in
	// a union-find over component slots, so the grouping costs near
	// linear in the total support instead of a scan of every component
	// name for every unit. A slot keeps its place in creation order, which
	// the loop below reads; a merged-away slot is left empty. A merge
	// puts the units in the order the earlier name-by-name scan gave: the
	// lowest hit slot, then the unit, then the other hit slots from the
	// last to the first, so the conjunction built per group, its memo key
	// and the order of the decisions stay as they were.
	std::vector<trefs> cc;
	std::vector<size_t> up; // union-find parent of a slot
	auto root = [&up](size_t c) {
		while (up[c] != c) c = up[c] = up[up[c]];
		return c;
	};
	std::unordered_map<std::string, size_t> owner;
	size_t groups = 0;
	for (size_t i = 0; i < units.size(); ++i) {
		std::vector<size_t> hit;
		for (const auto& nm : supp[i])
			if (auto it = owner.find(nm); it != owner.end())
				hit.push_back(root(it->second));
		std::sort(hit.begin(), hit.end());
		hit.erase(std::unique(hit.begin(), hit.end()), hit.end());
		size_t base;
		if (hit.empty()) {
			base = cc.size();
			cc.push_back(trefs{ units[i] });
			up.push_back(base);
			++groups;
		} else {
			base = hit[0];
			cc[base].push_back(units[i]);
			for (size_t k = hit.size(); k-- > 1; ) {
				size_t c = hit[k];
				cc[base].insert(cc[base].end(),
					cc[c].begin(), cc[c].end());
				cc[c].clear();
				up[c] = base;
				--groups;
			}
		}
		for (const auto& nm : supp[i]) owner[nm] = base;
	}
	if (groups < 2) return r.with_value(-1);
	// drop the merged-away slots
	std::erase_if(cc, [](const trefs& g) { return g.empty(); });
	// one memo for finite and one for infinite traces, as for the verdicts
	// of is_zero / is_one
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tree<node>::template create_cache<cache_t>();
	static cache_t& cache_fin = tree<node>::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	bool all_realizable = true;
	for (size_t c = 0; c < cc.size() && all_realizable; ++c) {
		tref f = cc[c][0];
		for (size_t j = 1; j < cc[c].size(); ++j)
			f = tau::build_wff_and(f, cc[c][j]);
		if (auto it = cache.find(f); it != cache.end()) {
			all_realizable = it->second;
			continue;
		}
		// compute() before emplace: it can create new trees, and a
		// rehash of `cache` must not happen with a half-built entry.
		LOG_DEBUG << "Realizability of the component: " << LOG_FM(f);
		auto realizable = r.merge_take(is_tau_formula_sat<node>(f));
		if (!realizable) return r;
		pin_decided_key<node>(f);
		cache.insert_or_assign(f, *realizable);
		all_realizable = *realizable;
	}
	return r.with_value(all_realizable ? 1 : 0);
}

// Unit-wise validity (distributes over conjunction unconditionally);
// -1 = not applicable, 0 = not valid, 1 = valid. A unit whose decision fails
// gives no value and its report; the failure is not cached.
template <typename node>
result<int> factored_tau_valid(tref fm) {
	using tau = tree<node>;
	result<int> r;
	trefs units;
	if (factored_tau_units<node>(fm, units) < 0) return r.with_value(-1);
	// one memo per reading, as in factored_tau_realizable
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tree<node>::template create_cache<cache_t>();
	static cache_t& cache_fin = tree<node>::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	bool all = true;
	for (size_t i = 0; i < units.size() && all; ++i) {
		// A unit holding a tau constant that calls a session definition
		// is decided under the definitions as they are now: a verdict
		// kept by the unit's tree would outlive a redefinition.
		const bool memoize
			= !tau_ba_detail::reads_definitions<node>(units[i]);
		if (memoize)
			if (auto it = cache.find(units[i]); it != cache.end()) {
				all = it->second;
				continue;
			}
		// the units before this one are valid. A unit that is not valid
		// ends the loop, and the units after it are not read: it does
		// not refer to absolute time, so it is not valid from any step,
		// and neither is the conjunction.
		if (refers_to_absolute_time<node>(units[i]))
			return r.with_value(-1);
		LOG_DEBUG << "Validity of the unit: " << LOG_FM(units[i]);
		auto imp = r.merge_take(is_tau_impl<node>(tau::_T(), units[i]));
		if (!imp) return r;
		if (memoize) {
			pin_decided_key<node>(units[i]);
			cache.insert_or_assign(units[i], *imp);
		}
		all = *imp;
	}
	return r.with_value(all ? 1 : 0);
}

namespace tau_ba_detail {

using program_set_detail::floating_literals_scope;

} // namespace tau_ba_detail

namespace tau_ba_detail {
// defined below, with the function of a term it reads
template <typename... BAs>
std::optional<bool> emptiness_of_independent_literals(tref key);

// While a set of programs is decided, a stream has in the session the type its
// literals give it. The decision types the literals against the session
// (api::infer), which in a step of a run holds the types of the run, and a
// value given to the run can hold one of its streams at another type: an update
// is refused for that after it was compared (check_stream_types). The first
// literal that reads a stream gives its type. When the scope ends, also on
// unwinding, the session is as it was; where the types agree nothing is done.
template <typename node>
struct literal_stream_types_scope {
	explicit literal_stream_types_scope(const program_set_expr<node>& expr) {
		std::map<std::string, size_t> types;
		collect(expr, types);
		auto& defs = definitions<node>::instance();
		subtree_map<node, size_t>& scope = *defs.get_global_scope();
		for (const auto& [name, type] : types) {
			tref stream = build_canonized_io_var<node>(name);
			auto it = scope.find(stream);
			if (it == scope.end() || it->second == type) continue;
			if (!session) session.emplace();
			defs.get_types().insert_or_assign(
				tree<node>::geth(stream), type);
			scope.insert_or_assign(stream, type);
		}
	}
	literal_stream_types_scope(const literal_stream_types_scope&) = delete;
	literal_stream_types_scope& operator=(
		const literal_stream_types_scope&) = delete;
private:
	std::optional<definitions_scope<node>> session;

	static void collect(const program_set_expr<node>& expr,
		std::map<std::string, size_t>& types)
	{
		using tau = tree<node>;
		if (expr.spec) for (tref v : tau::get(expr.spec).select_all(
			is_child<node, tau::io_var>))
				if (const size_t type = tau::get(v).get_ba_type(); type)
					types.try_emplace(get_var_name<node>(v), type);
		for (const auto& arg : expr.args) collect(arg, types);
	}
};
} // namespace tau_ba_detail

// Whether the set of programs of the term @p key is empty: read off the
// literals where they are independent (emptiness_of_independent_literals).
// Otherwise the term is
// compiled, its literals floating (floating_literals_scope), and the
// compiled specification decided (api::program_set_realizable). Memoized
// by the term; the memo is one of
// the tree's caches, which a BA option write clears. A term whose constants
// call a session definition is not memoized: the tree outlives a
// redefinition and would answer from the old body.
template <typename... BAs>
requires BAsPack<BAs...>
result<bool> term_is_zero(tref key) {
	using node = typename tau_ba<BAs...>::node;
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	result<bool> r;
	const bool memoize = !tau_ba_detail::reads_definitions<node>(key);
	if (memoize)
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(it->second);
	if (auto empty = tau_ba_detail::
		emptiness_of_independent_literals<BAs...>(key))
	{
		if (!memoize) return r.with_value(*empty);
		pin_decided_key<node>(key);
		return r.with_value(
			cache.insert_or_assign(key, *empty).first->second);
	}
	TAU_TRY(auto expr, program_set_of_term<node>(key));
	const tau_ba_detail::literal_stream_types_scope<node> own_types(expr);
	tau_ba_detail::floating_literals_scope floating;
	// A run that takes a part of its last value at every step asks about a
	// term with one literal more each time. The memo above has never seen
	// it, but every part of it except the new one was decided before
	// (program_set_independent_parts, program_set_single_complements): the
	// verdicts of the parts are kept too, until a limit that a decision
	// depends on changes.
	static cache_t& parts = tree<node>::template create_cache<cache_t>();
	static uint64_t parts_budget = verdict_budget_fingerprint<node>();
	if (const uint64_t fp = verdict_budget_fingerprint<node>();
		fp != parts_budget) { parts.clear(); parts_budget = fp; }
	const program_set_detail::set_verdict_memo memo{
		[](tref fm) -> std::optional<bool> {
			auto it = parts.find(fm);
			if (it == parts.end()) return std::nullopt;
			return it->second;
		},
		[](tref fm, bool nonempty) {
			pin_decided_key<node>(fm);
			parts.insert_or_assign(fm, nonempty);
		} };
	program_set_detail::set_verdict_memo_scope parts_remembered(
		memoize ? &memo : nullptr);
	auto nonempty = r.merge_take(api<node>::program_set_realizable(expr));
	if (!nonempty) return r;
	if (!memoize) return r.with_value(!*nonempty);
	pin_decided_key<node>(key);
	return r.with_value(cache.insert_or_assign(key, !*nonempty).first->second);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_zero_condition(const tau_ba<BAs...>& x);

namespace tau_ba_detail {
/// Depth of tau_zero_condition in progress: inside it the decisions of
/// the parts of an element are the plain ones.
inline thread_local unsigned zero_condition_depth = 0;

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x);

/// A condition on the constants is a verdict whatever their values when it
/// is valid or unrealizable (it reads no stream, so it then holds at no
/// value). The normalizer gives T or F for most; one it leaves as a
/// formula (a valid DNF over several constants, the condition of a
/// complement) is decided as an element without constants is: valid by
/// is_tau_impl(T, ·), empty by the realizability is_tau_formula_sat
/// decides, the constants free in both. Any other condition is returned as
/// it is: it is neither valid nor unrealizable. When neither decision gives a verdict, the error of the
/// one that failed is passed on (a decision that fails is no answer that
/// the condition depends on the constants); a verdict of one of them
/// stands whatever the other gave. Memoized by the condition, verdicts and
/// conditions alone, never an error: an undecided one comes back on every
/// is_zero / is_one of its element (the splitter and the strategy export
/// ask in loops), and it reads no stream, so its answer is the same each
/// time.
template <typename node>
result<tref> decided_condition(tref cond) {
	using tau = tree<node>;
	result<tref> r;
	if (tau::get(cond).equals_T() || tau::get(cond).equals_F())
		return r.with_value(cond);
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& memo = tau::template create_cache<cache_t>();
	if (auto it = memo.find(cond); it != memo.end())
		return r.with_value(it->second);
	TAU_TRY(tref nc, normalizer<node>(cond));
	tref d = cond;
	if (tau::get(nc).equals_T() || tau::get(nc).equals_F()) d = nc;
	else {
		auto valid = is_tau_impl<node>(tau::_T(), nc);
		if (valid.has_value() && valid.value()) d = tau::_T();
		else {
			auto realizable = is_tau_formula_sat<node>(nc);
			if (realizable.has_value() && !realizable.value())
				d = tau::_F();
			else if (!realizable.has_value()) {
				(void)r.merge_take(std::move(realizable));
				return r;
			} else if (!valid.has_value()) {
				(void)r.merge_take(std::move(valid));
				return r;
			}
		}
	}
	memo.emplace(cond, d);
	return r.with_value(d);
}

} // namespace tau_ba_detail

namespace tau_ba_detail {

// Whether the normalization of @p x is T (@p one) or F; with @p again also
// whether the normalization of that is. The first writes `o != 1` as
// `o = 0`, and then has `always o = 0` beside `!always o = 0`, which only the
// second sees. One memo per question and routing, as for the decisions below.
template <typename... BAs>
static result<bool> normal_form_is(const tau_ba<BAs...>& x, bool one,
	bool again = false)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	using cache_t = subtree_unordered_map<node, bool>;
	static const auto caches = [] {
		std::array<cache_t*, 8> made{};
		for (cache_t*& c : made) c = &tau::template create_cache<cache_t>();
		return made;
	}();
	const size_t question = (one ? 4 : 0) + (again ? 2 : 0)
		+ (ltl_finite_routing() ? 1 : 0);
	return cached_tau_ba_predicate(x, *caches[question],
		[one, again](tref normalized) -> result<bool> {
			result<bool> r;
			auto is = [one](tref fm) {
				const auto& n = tau::get(fm);
				return one ? n.equals_T() : n.equals_F(); };
			if (is(normalized) || !again)
				return r.with_value(is(normalized));
			TAU_TRY(tref twice, normalizer<node>(normalized));
			return r.with_value(is(twice));
		});
}

template <NodeType node>
static bool is_meet_below(const trefs& meet, tref b,
	bool* undecided = nullptr);

// Whether the programs of every specification of @p meet and of none of
// @p outside that are in every expression of @p open, each in NNF, are none
// by one trace: in each intersection of them, one complement `B'` alone
// normalizes to F with the operands that are no complement, or the
// statements of those say B (is_meet_below). A program of
// those breaks B on one trace, which meets them, too. Two complements may
// be broken on two traces, so `A' & B'` is not none where `!A && !B` is F.
// False says nothing.
template <typename... BAs>
static result<bool> none_by_one_trace(
	std::vector<program_set_expr<typename tau_ba<BAs...>::node>> open,
	trefs meet, trefs outside)
{
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	using kind = typename expr::kind;
	result<bool> r;
	check_limits();
	auto literal = [](tref spec) {
		return tau_ba<BAs...>(tau_ba<BAs...>(spec), true);
	};
	std::vector<expr> choices;
	while (!open.empty()) {
		expr e = std::move(open.back());
		open.pop_back();
		switch (e.op) {
		case kind::literal:
			meet.push_back(e.spec);
			break;
		case kind::complement:
			outside.push_back(e.args[0].spec);
			break;
		case kind::intersection:
			for (expr& a : e.args) open.push_back(std::move(a));
			break;
		case kind::set_union:
		case kind::symmetric_difference:
			choices.push_back(std::move(e));
			break;
		}
	}
	std::optional<tau_ba<BAs...>> all;
	for (tref spec : meet)
		all.emplace(all ? *all & literal(spec) : literal(spec));
	if (outside.empty() && all) {
		TAU_TRY(const bool none, normal_form_is(*all, false, true));
		if (none) return r.with_value(true);
	}
	for (tref spec : outside) {
		const tau_ba<BAs...> b = ~literal(spec);
		TAU_TRY(const bool none, normal_form_is(
			all ? *all & b : b, false, true));
		if (none) return r.with_value(true);
	}
	if (!meet.empty()) for (tref spec : outside)
		if (is_meet_below<node>(meet, spec)) return r.with_value(true);
	if (choices.empty()) return r.with_value(false);
	const expr choice = std::move(choices.back());
	choices.pop_back();
	const expr& a = choice.args[0];
	const expr& b = choice.args[1];
	auto none_with = [&](std::vector<expr> taken) {
		taken.insert(taken.end(), choices.begin(), choices.end());
		return none_by_one_trace<BAs...>(std::move(taken), meet, outside);
	};
	if (choice.op == kind::set_union) {
		TAU_TRY(const bool none, none_with({ a }));
		if (!none) return r.with_value(false);
		TAU_TRY(const bool other, none_with({ b }));
		return r.with_value(other);
	}
	TAU_TRY(const bool none, none_with({ a,
		nnf_program_set<node>(expr::complement(b)) }));
	if (!none) return r.with_value(false);
	TAU_TRY(const bool other, none_with({
		nnf_program_set<node>(expr::complement(a)), b }));
	return r.with_value(other);
}

} // namespace tau_ba_detail

// The reading of an update the run carries (read_with_run): whether its
// normalization is T (@p one) or F. Nothing else is decided, so an
// expression of such values is 0 only when it is a contradiction of its
// parts as written, like `x & x'`. Its normalization is one formula about one
// trace: where the parts can ask for two (decision_awaits_inputs) it says
// nothing, and each complement is asked for alone (none_by_one_trace). So is
// one the normalization of the whole does not see.
template <typename... BAs>
result<bool> run_normalizes_to(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	if (!tau_ba_detail::is_expression(x))
		return tau_ba_detail::normal_form_is(x, one);
	result<bool> r;
	if (!tau_ba_detail::decision_awaits_inputs(x, one)) {
		TAU_TRY(const bool is, tau_ba_detail::normal_form_is(x, one));
		if (is) return r.with_value(true);
	}
	TAU_TRY(expr e, program_set_of_term<node>(
		tau_ba_detail::element_term_tree(x)));
	if (one) e = expr::complement(std::move(e));
	std::vector<expr> open;
	open.push_back(nnf_program_set<node>(e));
	return tau_ba_detail::none_by_one_trace<BAs...>(
		std::move(open), trefs{}, trefs{});
}

namespace tau_ba_detail {

// Whether the term of @p x is @p one (1) or 0 whatever sets its literals
// are, as `A & A'` is 0, by the laws of Boolean algebras alone. No literal
// is decided or compiled, so it answers also where a decision is refused,
// and before the run's steps are known (read_with_run). False says nothing.
template <typename... BAs>
bool constant_by_its_form(const tau_ba<BAs...>& x, bool one) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	if (!is_expression(x)) return false;
	const auto& t = tau::get(term_with_fewer_literals<BAs...>(
		element_term_tree(x)));
	return one ? t.equals_1() : t.equals_0();
}

} // namespace tau_ba_detail

namespace tau_ba_detail {

// Whether a literal of the expression @p x calls a definition.
template <typename... BAs>
bool expression_calls(const tau_ba<BAs...>& x) {
	using tau = tree<typename tau_ba<BAs...>::node>;
	if (!is_expression(x)) return false;
	for (tref c : tau::get(element_term_tree(x)).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		auto cst = tau::get(c).get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
			e && holds_call(*e)) return true;
	}
	return false;
}

// The expression @p x with the calls of its literals expanded, joined again by
// the operations. They read the formula of a literal: whether it has a
// temporal operator, where its always parts start, and which streams it reads.
// A call shows none of it.
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> with_calls_expanded(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	return value_of_term<BAs...>(element_term_tree(x),
		[&x](const tau_ba<BAs...>& literal) -> result<tau_ba<BAs...>> {
			result<tau_ba<BAs...>> r;
			if (!holds_call(literal)) return r.with_value(literal);
			TAU_TRY(tref fm, apply_defs_to_constant<node>(
				literal.nso_rr, x.run_update));
			if (tref call = tau::get(fm).find_top(
				is<node, tau::ref>))
				return r.with_error(code::not_found, "unresolved "
					"function or predicate symbol: no definition "
					"applies to it", {{label::value,
						truncate_for_message(
							tau::get(call).to_str())}});
			return r.with_value(tau_ba<BAs...>(tau::geth(fm)));
		});
}

// Adds to @p parts the elements whose intersection the term @p t is: the
// operands of an intersection, and over infinite traces the statements of a
// literal, as `{ A && B }` is `{ A } & { B }`. One element when it is neither.
template <typename... BAs>
requires BAsPack<BAs...>
static result<void> intersection_parts(tref t, std::vector<tau_ba<BAs...>>& parts)
{
	using tau = tree<typename tau_ba<BAs...>::node>;
	result<void> r;
	if (tau::get(t).child_is(tau::bf_and)) {
		for (tref c : tau::get(t)[0].get_children())
			TAU_TRY_VOID(intersection_parts<BAs...>(c, parts));
		return r;
	}
	TAU_TRY(auto v, value_of_term<BAs...>(t));
	const trefs statements = statements_of_literal(v, false);
	if (statements.size() < 2) parts.push_back(std::move(v));
	else for (tref m : statements)
		parts.push_back(tau_ba<BAs...>(tau::geth(m)));
	return r;
}

// Whether the formula @p fm holds a goal, something it asks for once: a `sometimes`,
// an until and the like, or an always statement under a connective that negates it.
template <NodeType node>
static bool holds_goal(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_sometimes) || t.child_is(tau::wff_until)
			|| t.child_is(tau::wff_release)
			|| t.child_is(tau::wff_weak_until)
			|| ((t.child_is(tau::wff_neg) || t.child_is(tau::wff_imply)
				|| t.child_is(tau::wff_rimply)
				|| t.child_is(tau::wff_equiv)
				|| t.child_is(tau::wff_xor)
				|| t.child_is(tau::wff_conditional))
				&& t.find_top(is<node, tau::wff_always>));
	}) != nullptr;
}

// A specification with at least (@p more) or at most the programs that @p fm has as
// an update, whatever the run played before. A goal that looks back can be met by a
// step before, so there it has more programs than from step 0. An always statement
// that looks back asks its first steps too, so there it has fewer.
template <NodeType node>
static tref formula_after_any_run(tref fm, bool more) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
		tref l = formula_after_any_run<node>(t[0].first(), more);
		tref r = formula_after_any_run<node>(t[0].second(), more);
		return t.child_is(tau::wff_and) ? tau::build_wff_and(l, r)
			: tau::build_wff_or(l, r);
	}
	if (get_max_shift<node>(t.select_top(is_child<node, tau::io_var>)) <= 0)
		return fm;
	if (more) return holds_goal<node>(fm) ? tau::_T() : fm;
	const bool once = t.child_is(tau::wff_sometimes)
		&& !tau::get(tau::trim2(fm)).find_top([](tref n) {
			const auto& c = tau::get(n);
			return c.child_is(tau::wff_always) || c.child_is(tau::wff_until)
				|| c.child_is(tau::wff_release)
				|| c.child_is(tau::wff_weak_until); });
	return once ? fm : tau::_F();
}

// The set the expression @p e writes, with each specification S in it replaced by
// @p leaf(S, m). m says whether a larger S makes the set larger (@p more: whether the
// set is to be larger itself), as below no complement or below two. nullopt when
// @p leaf gives none for one of them.
template <typename... BAs>
static std::optional<tau_ba<BAs...>> set_with_leaves(
	const program_set_expr<typename tau_ba<BAs...>::node>& e, bool more,
	const std::function<tref(tref, bool)>& leaf)
{
	using node = typename tau_ba<BAs...>::node;
	using kind = typename program_set_expr<node>::kind;
	if (e.op != kind::complement && e.op != kind::intersection
		&& e.op != kind::set_union && e.op != kind::symmetric_difference)
	{
		tref fm = leaf(e.spec, more);
		if (!fm) return std::nullopt;
		return tau_ba<BAs...>(fm);
	}
	auto a = set_with_leaves<BAs...>(e.args[0],
		e.op == kind::complement ? !more : more, leaf);
	if (!a) return std::nullopt;
	if (e.op == kind::complement) return ~*a;
	auto b = set_with_leaves<BAs...>(e.args[1], more, leaf);
	if (!b) return std::nullopt;
	if (e.op == kind::intersection) return *a & *b;
	if (e.op == kind::set_union) return *a | *b;
	auto less_a = set_with_leaves<BAs...>(e.args[0], !more, leaf);
	auto less_b = set_with_leaves<BAs...>(e.args[1], !more, leaf);
	if (!less_a || !less_b) return std::nullopt;
	return (*a & ~*less_b) | (*b & ~*less_a);
}

// Whether @p x, which is 0 (1 with @p one) from step 0, is 0 (1) as an update too,
// whatever the run played before. It is when it is so with free steps before it
// (after_free_steps), as many as it looks back: a program that has an update after some
// outputs can play these outputs first. An input played before is no choice of a
// program, so where one is read back only the bounds of formula_after_any_run say it,
// except that a specification every trace meets is met after every run. False too
// when neither decides it.
template <typename... BAs>
static bool same_after_any_run(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const bool expression = is_expression(x);
	std::optional<program_set_expr<node>> written;
	if (expression) {
		auto spelled = with_calls_expanded(x);
		if (!spelled.has_value() || !is_expression(spelled.value()))
			return false;
		auto e = program_set_of_term<node>(
			element_term_tree(spelled.value()));
		if (!e.has_value()) return false;
		written.emplace(std::move(e.value()));
	}
	const tref main = expanded_main(x);
	auto holds = [&](const std::function<tref(tref, bool)>& leaf) {
		std::optional<tau_ba<BAs...>> set;
		if (expression) {
			if (auto v = set_with_leaves<BAs...>(*written, !one, leaf); v)
				set.emplace(*v);
		} else if (tref fm = leaf(main, !one)) set.emplace(fm);
		if (!set) return false;
		auto v = one ? set->is_one() : set->is_zero();
		return v.has_value() && v.value();
	};
	int_t back = 0;
	bool reads_input_back = false;
	for (tref v : tau::get(resolve_io_vars<node>(
		*definitions<node>::instance().get_io_context(), main))
			.select_top(is_child<node, tau::io_var>))
	{
		const int_t k = is_io_initial<node>(v)
			? -get_io_time_point<node>(v) : get_io_var_shift<node>(v);
		if (k <= 0) continue;
		back = std::max(back, k);
		reads_input_back = reads_input_back
			|| io_var_direction<node>(tau::trim(v)) != 2;
	}
	if ((!reads_input_back || (one && !expression))
		&& holds([&](tref spec, bool) {
			return after_free_steps<node>(spec, back); })) return true;
	return holds([](tref spec, bool more) {
		return formula_after_any_run<node>(spec, more); });
}

// Whether @p x is 0 or 1 from step 0 only because something it asks for once can be
// met by a comparison with a step before (`x[t-k]`): `F (o1[t] != o1[t-1])`, typed in
// place or in the body of a definition, or the complement of `G (o1[t] = o1[t-1])`. As
// a specification it is not met at the steps its lookback reaches before step 0. As
// an update it is asked with the steps the run played: after o1 = 1 the update
// `(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` is met at once, and from step 0 it has no
// program. So such a value is read by its normalization alone too (read_with_run), or
// the update would be 0 and be dropped. A value that is 0 or 1 whatever the run played
// (same_after_any_run) is not: a program that asks whether an update is 0 is told so.
// Of any other value, normalize_tau drops the paths that are 0 from step 0, so it is
// read by its normalization alone too when one of them is not 0 after every run. A
// path that reads an input is never dropped. A decision that fails here is made again,
// and reported, by the step that reads the value.
template <typename... BAs>
static bool goal_looks_back(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!x.nso_rr.main) return false;
	auto can_be_met_before = [](tref fm) {
		return get_max_shift<node>(tau::get(fm).select_top(
			is_child<node, tau::io_var>)) > 0 && holds_goal<node>(fm); };
	const tref main = expanded_main(x);
	if (get_max_shift<node>(tau::get(main).select_top(
		is_child<node, tau::io_var>)) <= 0) return false;
	const bool expression = is_expression(x);
	// a complement or a symmetric difference breaks an always statement once
	if (!holds_goal<node>(main) && !(expression
		&& tau::get(element_term_tree(x)).find_top([](tref n) {
			return tau::get(n).is(tau::bf_neg)
				|| tau::get(n).is(tau::bf_xor); }))) return false;
	for (const bool one : { false, true }) {
		auto from_step_zero = one ? x.is_one() : x.is_zero();
		if (from_step_zero.has_value() && from_step_zero.value())
			return !same_after_any_run(x, one);
	}
	if (expression) {
		for (tref c : tau::get(element_term_tree(x)).select_all(
			[](tref n) { return tau::get(n).is_ba_constant(); }))
		{
			const auto& tc = tau::get(c);
			if (!is_spec_type<node>(tc.get_ba_type())) continue;
			auto cst = tc.get_ba_constant();
			if (auto* e = std::get_if<tau_ba<BAs...>>(&cst);
				e && goal_looks_back(*e)) return true;
		}
		return false;
	}
	auto normal = normalizer_keeping_parts<node>(main);
	if (!normal.has_value()) return false;
	trefs paths;
	for (tref path : expression_paths<node>(normal.value()))
		paths.push_back(path);
	return paths.size() > 1 && std::ranges::any_of(paths, [&](tref path) {
		if (!can_be_met_before(path) || atom_has_any_input<node>(path))
			return false;
		const tau_ba<BAs...> side(path);
		auto from_step_zero = side.is_zero();
		return from_step_zero.has_value() && from_step_zero.value()
			&& !same_after_any_run(side, false);
	});
}

// Adds to @p sides the elements whose union the expression @p x is, none when
// it is no union. A symmetric difference is `(a & b') | (a' & b)`, and under a
// complement `(a & b)'` is `a' | b'` and `(a ^ b)'` is `a' ^ b`. So is an
// intersection with the complement of one, `a & (b & c)'`, which is `(a & b')
// | (a & c')`: each has one statement to break, where the whole can ask for
// a game over all of them. They come shortest first, as one that is not empty
// ends the question. Any other intersection is not taken apart: a program can
// leave two sets on different inputs, which no single trace shows.
template <typename... BAs>
requires BAsPack<BAs...>
static result<void> union_sides(const tau_ba<BAs...>& x,
	std::vector<tau_ba<BAs...>>& sides)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<void> r;
	tref t = element_term_tree(x);
	if (!t || !tau::get(t).has_child()) return r;
	if (tau::get(t).child_is(tau::bf_and)) {
		// the first complement of an intersection beside the other operands
		trefs operands = get_cnf_bf_clauses<node>(t);
		for (size_t i = 0; i < operands.size(); ++i) {
			if (!tau::get(operands[i]).child_is(tau::bf_neg)) continue;
			std::vector<tau_ba<BAs...>> parts;
			TAU_TRY_VOID(intersection_parts<BAs...>(
				tau::get(operands[i])[0].first(), parts));
			if (parts.size() < 2) continue;
			// (elements are not assignable: their order is sorted)
			std::vector<std::pair<size_t, size_t>> order;
			for (size_t k = 0; k < parts.size(); ++k)
				order.emplace_back(tau::get(element_main(parts[k]))
					.select_all([](tref) { return true; })
					.size(), k);
			std::ranges::sort(order);
			for (const auto& next : order) {
				std::optional<tau_ba<BAs...>> side(
					~parts[next.second]);
				for (size_t k = 0; k < operands.size(); ++k) {
					if (k == i) continue;
					TAU_TRY(auto o, value_of_term<BAs...>(
						operands[k]));
					side.emplace(o & *side);
				}
				sides.push_back(std::move(*side));
			}
			return r;
		}
		return r;
	}
	const bool out = tau::get(t).child_is(tau::bf_neg);
	const auto& e = out ? tau::get(tau::get(t)[0].first())[0] : tau::get(t)[0];
	const bool either = e.is(out ? tau::bf_and : tau::bf_or);
	if (!either && !(e.is(tau::bf_xor) && e.children_size() == 2)) return r;
	// Read a union or a complemented meet without rebuilding each prefix.
	const trefs parts = either ? get_leaves<node>(e.get(), e.get_type())
		: e.get_children();
	std::vector<tau_ba<BAs...>> v;
	for (size_t i = 0; i < parts.size(); ++i) {
		TAU_TRY(auto side, value_of_term<BAs...>(parts[i]));
		if (out && (either || i == 0)) v.push_back(~side);
		else v.push_back(std::move(side));
	}
	if (either) for (auto& side : v) sides.push_back(std::move(side));
	else {
		sides.push_back(v[0] & ~v[1]);
		sides.push_back(v[1] & ~v[0]);
	}
	return r;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> tau_ba<BAs...>::is_zero() const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	if (!nso_rr.main) return result<bool>{}.with_value(true);
	if (tau_ba_detail::constant_by_its_form(*this, false))
		return result<bool>{}.with_value(true);
	// An update the run carries is read by its normalization alone, before
	// any reading below: each of them decides the element or its parts.
	if (tau_ba_detail::read_with_run(*this))
		return run_normalizes_to(*this, false);
	if (tau_ba_detail::expression_calls(*this)) {
		result<bool> r;
		TAU_TRY(auto x, tau_ba_detail::with_calls_expanded(*this));
		TAU_TRY(const bool zero, x.is_zero());
		return r.with_value(zero);
	}
	// A literal written more than once can cancel, and the decisions below
	// take time and memory in the literals written, not in the function.
	if (auto fewer = tau_ba_detail::with_fewer_literals<BAs...>(*this))
		return fewer->is_zero();
	// An element that reads an uninterpreted constant is empty or not
	// according to the constant's value: deciding it with a value chosen
	// for it alone answers another question. Where no condition on the
	// value can be given, its emptiness is undecided, whichever route
	// asks (the comparison hooks put the condition in place where one is
	// given).
	if (tau_ba_detail::zero_condition_depth == 0) {
		auto zc = tau_zero_condition<BAs...>(*this);
		if (!zc.has_value()) {
			result<bool> r;
			(void)r.merge_take(std::move(zc));
			return r;
		}
		// A condition on a constant's value is a verdict only when it is
		// T or F; otherwise the emptiness is undecided here, and the
		// comparison hooks put the condition in place.
		if (tref cond = zc.value().value_or(nullptr)) {
			result<bool> r;
			TAU_TRY(cond, tau_ba_detail::decided_condition<node>(cond));
			if (tau::get(cond).equals_T()) return r.with_value(true);
			if (tau::get(cond).equals_F()) return r.with_value(false);
			std::stringstream ss;
			ss << "the emptiness of " << tau::get(tau_ba_detail::
				element_term(*this)) << " depends on the value of an "
				"uninterpreted constant: it is empty exactly when "
				<< tau::get(cond);
			return r.with_error(code::unsupported_operation, ss.str());
		}
	}
	// A union is empty when each side is, and two values are equal when
	// neither has a program the other lacks. The sides are decided one by
	// one, as `x <= y` and `y <= x` are, so that `=` never differs from the
	// two (union_sides).
	if (tau_ba_detail::is_expression(*this)) {
		result<bool> r;
		std::vector<tau_ba<BAs...>> sides;
		if (!r.merge_ok(tau_ba_detail::union_sides(*this, sides))) return r;
		if (!sides.empty()) {
			std::optional<report> undecided;
			for (const auto& side : sides) {
				auto zero = side.is_zero();
				if (!zero.has_value()) {
					if (!undecided)
						undecided = std::move(zero).report();
				} else if (!zero.value()) return r.with_value(false);
			}
			if (!undecided) return r.with_value(true);
			r.append(std::move(*undecided));
			return r;
		}
	}
	// An expression its main does not decide is decided as its compiled
	// expression.
	if (tau_ba_detail::has_input_term(*this)) {
		// The complement of one literal is empty when every program is in
		// it, that is when every trace satisfies it: a causal program
		// produces any one trace. That is the validity the literal
		// decides, which needs no game.
		using tau = tree<node>;
		tref t = term->get();
		if (tau::get(t).child_is(tau::bf_neg))
			if (auto c = tau_ba_detail::constant_of_term<BAs...>(
				tau::get(t)[0].first()); c && !c->term)
			{
				result<bool> r;
				auto one = r.merge_take(c->is_one());
				if (!one) return r;
				return r.with_value(*one);
			}
		return term_is_zero<BAs...>(t);
	}
	// The verdicts over finite and over infinite traces can differ: one
	// memo for each.
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	return cached_tau_ba_predicate(*this, cache,
		[](tref normalized) -> result<bool> {
			result<bool> r;
			if (ba_component_factoring) {
				auto f = r.merge_take(
					factored_tau_realizable<node>(normalized));
				if (!f) return r;
				if (*f >= 0) return r.with_value(*f == 0);
			}
			LOG_DEBUG << "Realizability of the whole constant: "
				<< LOG_FM(normalized);
			TAU_TRY(tref started,
				constant_at_step_zero<node>(normalized));
			auto realizable = r.merge_take(
				is_tau_formula_sat<node>(started));
			if (!realizable) return r;
			return r.with_value(!*realizable);
		});
}

template <typename... BAs>
requires BAsPack<BAs...>
bool tau_ba<BAs...>::is_term_form() const {
	return term && term->get();
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::term_constant(bool one) {
	const size_t tid = tau_type_id<node>();
	return tau_ba<BAs...>(rewriter::rules{}, one ? tau::_T() : tau::_F(),
		one ? tau::build_bf_t_type(tid) : tau::build_bf_f_type(tid));
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> tau_ba<BAs...>::is_one() const {
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	if (!nso_rr.main) return result<bool>{}.with_value(false);
	// as in is_zero
	if (tau_ba_detail::constant_by_its_form(*this, true))
		return result<bool>{}.with_value(true);
	if (tau_ba_detail::read_with_run(*this))
		return run_normalizes_to(*this, true);
	if (tau_ba_detail::expression_calls(*this)) {
		result<bool> r;
		TAU_TRY(auto x, tau_ba_detail::with_calls_expanded(*this));
		TAU_TRY(const bool one, x.is_one());
		return r.with_value(one);
	}
	if (auto fewer = tau_ba_detail::with_fewer_literals<BAs...>(*this))
		return fewer->is_one();
	// An element that reads an uninterpreted constant is every program or
	// not according to the constant's value: it is one exactly when its
	// complement is empty, a condition that is a verdict only when it is
	// T or F (as in is_zero).
	if (tau_ba_detail::zero_condition_depth == 0
		&& tau_ba_detail::element_reads_uconst<BAs...>(*this))
	{
		result<bool> r;
		auto zc = tau_zero_condition<BAs...>(~(*this));
		if (!zc.has_value()) {
			(void)r.merge_take(std::move(zc));
			return r;
		}
		if (tref cond = zc.value().value_or(nullptr)) {
			TAU_TRY(cond, tau_ba_detail::decided_condition<node>(cond));
			if (tau::get(cond).equals_T()) return r.with_value(true);
			if (tau::get(cond).equals_F()) return r.with_value(false);
			std::stringstream ss;
			ss << "whether " << tau::get(tau_ba_detail::element_term(
				*this)) << " holds every program depends on the "
				"value of an uninterpreted constant: it does exactly "
				"when " << tau::get(cond);
			return r.with_error(code::unsupported_operation, ss.str());
		}
	}
	// every program is in the set when none is in its complement
	if (tau_ba_detail::has_input_term(*this))
		return term_is_zero<BAs...>(tau_ba_detail::complement_term(*this));
	// A literal holds every program exactly when its specification is
	// valid over traces: a program can produce any one trace, and one that
	// breaks the specification is outside. The validity of the main
	// (is_tau_impl pins the warm-ups the formula is written with) is the
	// test, and no realizability of the negation of the formula, which
	// answers another question (`always (i1[t] = 0 || o1[t] = 1)` has an
	// unrealizable negation and is not valid).
	if (negates_realizable(*this)) return result<bool>{}.with_value(false);
	// The verdicts over finite and over infinite traces can differ: one
	// memo for each.
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	cache_t& cache = ltl_finite_routing() ? cache_fin : cache_inf;
	return cached_tau_ba_predicate(*this, cache,
		[](tref normalized) -> result<bool> {
			result<bool> r;
			if (ba_component_factoring) {
				auto f = r.merge_take(
					factored_tau_valid<node>(normalized));
				if (!f) return r;
				if (*f >= 0) return r.with_value(*f == 1);
			}
			LOG_DEBUG << "Validity of the whole constant: "
				<< LOG_FM(normalized);
			TAU_TRY(tref started,
				constant_at_step_zero<node>(normalized));
			// A conjunction holds on every trace exactly when each of its
			// parts does. Asked as one, its negation is one disjunction,
			// whose clauses can start later than the parts do.
			std::optional<report> undecided;
			for (tref part : get_cnf_wff_clauses<node>(started))
			{
				auto valid = is_tau_impl<node>(tau::_T(), part);
				if (!valid.has_value()) {
					if (!undecided) undecided =
						std::move(valid).report();
				} else if (!valid.value())
					return r.with_value(false);
			}
			if (!undecided) return r.with_value(true);
			r.append(std::move(*undecided));
			return r;
		});
}

namespace tau_ba_detail {

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x);

// The main of @p x with its own rules and the session's definitions
// applied: a constant read only in a definition's body is read by the
// element. The main itself when it calls no definition; the main as it is
// when the application fails (its report waits for the next boundary).
template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	tref m = element_main(x);
	if (!m || (x.nso_rr.rec_relations.empty()
		&& !reads_definitions<node>(m))) return m;
	auto applied = apply_defs_to_constant<node>(x.nso_rr, x.run_update);
	if (!applied.has_value()) {
		note_pending_failure(std::move(applied));
		return m;
	}
	return applied.value();
}

template <typename... BAs>
static bool element_reads_uconst(const tau_ba<BAs...>& x) {
	auto reads = [](tref t) {
		return !names_of<typename tau_ba<BAs...>::node>(t, true).empty(); };
	return reads(expanded_main(x)) || reads(element_term_tree(x))
		|| std::ranges::any_of(x.nso_rr.rec_relations, [&](const auto& def) {
			return reads(def.first->get()) || reads(def.second->get()); });
}

// Whether @p f reads no stream, no time point and no temporal operator.
template <typename node>
static bool without_time(tref f) {
	using tau = tree<node>;
	return !tau::get(f).find_top([](tref n) {
		return is_io_var<node>(n) || tau::get(n).is(tau::constraint)
			|| is_temporal_quantifier<node>(n);
	});
}

// The conjuncts of @p f, an `always` or `sometimes` of a formula without
// time read as that formula, an `always` of a conjunction as a conjunction
// of `always`.
template <typename node>
void time_conjuncts(tref f, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(f);
	if (t.child_is(tau::wff_and)) {
		time_conjuncts<node>(t[0].first(), out);
		time_conjuncts<node>(t[0].second(), out);
		return;
	}
	if (t.child_is(tau::wff_always) || t.child_is(tau::wff_sometimes)) {
		tref body = tau::trim2(f);
		if (without_time<node>(body)) {
			time_conjuncts<node>(body, out);
			return;
		}
		if (t.child_is(tau::wff_always)
			&& tau::get(body).child_is(tau::wff_and))
		{
			trefs parts;
			time_conjuncts<node>(body, parts);
			for (tref p : parts)
				if (without_time<node>(p)) out.push_back(p);
				else out.push_back(tau::build_wff_always(p));
			return;
		}
	}
	out.push_back(f);
}

template <typename node>
static tref conjunction(const trefs& fs) {
	using tau = tree<node>;
	if (fs.empty()) return tau::_T();
	tref f = fs[0];
	for (size_t i = 1; i < fs.size(); ++i) f = tau::build_wff_and(f, fs[i]);
	return f;
}

// The names of the free variables of @p f that are no uninterpreted
// constant, and those variables.
template <typename node>
static std::set<std::string> plain_free_vars(tref f, trefs* vars = nullptr) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref v : tau::get(f).get_free_vars()) {
		if (tau::get(v).find_top(is_uconst<node>)) continue;
		names.insert(get_var_name<node>(v));
		if (vars) vars->push_back(v);
	}
	return names;
}

// Whether @p f reads a constant of a non-aba omega-categorical type (qlt)
// together with a temporal operator. Its decision goes through a game that
// sets the initial point itself and can find no program for a value that
// has one (`T U (<:c>:qlt = {2}:qlt)` normalizes to F), so no condition
// on the constant is drawn from it as it is: tau_zero_condition reads it
// at one value of each order type of the constant instead.
template <typename node>
static bool omcat_constant_in_time(tref f) {
	using tau = tree<node>;
	return tau::get(f).find_top(is_temporal_quantifier<node>)
		&& tau::get(f).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::variable)
				&& t.child_is(tau::uconst_name)
				&& pack_type_is_non_aba_omcat<node>(
					t.get_ba_type()); });
}

// A proof-local copy of the session's definitions for the duration of a
// proof that builds streams of its own: the session's rules, streams and
// types, without any stream whose name @p hide accepts, so that no session
// declaration of such a name reaches the proof (the decision re-reads
// streams by name against the session's context). Whatever the proof
// registers goes into the copy, and the session's state as it was is put
// back when the scope ends, also on unwinding. Both copies are made before
// the session is touched; putting back is a move. The hooks switch and the
// depth of the budget boundaries are put back too: a code path that sets
// either and is left by an exception does not restore it.
template <typename node>
struct private_session_scope {
	using defs_t = definitions<node>;
	typename defs_t::snapshot saved;
	const bool saved_hooks = tree<node>::use_hooks;
	const int saved_budget_depth = with_budget_depth();
	// the constants a proof reads are not those of the command being
	// typed: each is typed against the proof's copy of the session, and
	// records its streams there (parse_tau)
	tau_stream_typing_scope no_command_typing{ nullptr };
	template <typename Hide>
	explicit private_session_scope(Hide hide)
		: saved(defs_t::instance().save())
	{
		auto local = saved;
		auto drop = [&hide](auto& m) {
			for (auto it = m.begin(); it != m.end(); )
				if (hide(get_var_name<node>(key_tree(it->first))))
					it = m.erase(it);
				else ++it;
		};
		drop(local.ctx.types);
		drop(local.ctx.inputs);
		drop(local.ctx.outputs);
		drop(local.global_scope);
		defs_t::instance().restore(std::move(local));
	}
	~private_session_scope() {
		tree<node>::use_hooks = saved_hooks;
		with_budget_depth() = saved_budget_depth;
		defs_t::instance().restore(std::move(saved));
	}
	private_session_scope(const private_session_scope&) = delete;
	private_session_scope& operator=(const private_session_scope&) = delete;
private:
	static tref key_tree(const htref& k) { return k->get(); }
	static tref key_tree(tref k) { return k; }
};

// The session's types of streams, set aside while a constant of type tau is
// read: the reading's inference works on a scope of its own, which the
// inference of the formula around the constant, still running, does not
// see. That scope holds the types @p types gives the streams of the
// constant, by name: the typing of the command it is read in, or of the
// constant on its own (tau_stream_typing, command_stream_types), so that
// one stream has one type in the command and in all its constants. The
// session's declarations of inputs and outputs stay: they give a stream's
// direction. When the scope ends, also on unwinding, the session has its own
// types back; a constant read on its own (@p record) records there the
// streams the session had no type for, as any command records the streams
// it reads (a run of a program-set term reads them). A constant of a
// command is recorded with the command, once its whole line is typed.
template <typename node>
struct own_types_scope {
	using defs_t = definitions<node>;
	subtree_htref_map<node, size_t> saved_types;
	subtree_map<node, size_t> saved_scope;
	const bool record;
	own_types_scope(const std::map<std::string, size_t>& types, bool record)
		: saved_types(std::exchange(defs_t::instance().get_types(), {}))
		, saved_scope(std::exchange(
			*defs_t::instance().get_global_scope(), {}))
		, record(record)
	{
		subtree_map<node, size_t> scope;
		for (const auto& [name, type] : types)
			scope.emplace(build_canonized_io_var<node>(name), type);
		defs_t::instance().set_global_scope(std::move(scope));
	}
	~own_types_scope() {
		auto& defs = defs_t::instance();
		if (record) {
			for (const auto& [var, type] : defs.get_types())
				saved_types.try_emplace(var, type);
			for (const auto& [var, type] : *defs.get_global_scope())
				saved_scope.try_emplace(var, type);
		}
		defs.get_types() = std::move(saved_types);
		defs.set_global_scope(std::move(saved_scope));
	}
	own_types_scope(const own_types_scope&) = delete;
	own_types_scope& operator=(const own_types_scope&) = delete;
};

// Whether the formula @p fm is shown realizable for every value of the
// uninterpreted constants @p params it reads. The question is about the
// constants and is asked from outside the logic, which never quantifies a
// constant (a constant is a symbol of the signature, program_set.h). The
// answer is one sided: T says so, F only that it was not shown.
//
// Each constant is stood in for by a fresh input stream, and realizability
// is asked, in two readings; T when either is realizable. The formula is
// Tau's (a stand-in, the hidden streams of a compiled program set), so it is
// decided without realizable's check of the user's input
// (decide_realizable):
// - the input at the current step, `i[t]`: a strategy that wins whatever
//   value the environment gives at each step wins for every value held
//   over the whole trace. It adds no lookback, so each clause keeps its
//   start. Outside every temporal operator, where a part is read at step 0
//   only (`o1[0] = c`), it is the input at step 0.
// - the input at step 0, `i[0]`: a strategy that wins for every value the
//   environment gives at step 0 is, restricted to one value, a strategy
//   for that value. It decides what needs the value fixed over time
//   (`o1[t-1] = c`, `o1[0] = c`), which `i[t]` cannot.
// Both hold of a game only (tau_zero_condition).
template <typename node>
result<bool> realizable_for_every_value(tref fm,
	const std::vector<program_set_parameter<node>>& params)
{
	using tau = tree<node>;
	result<bool> r;
	// An input in a stored specification would be read by another program.
	if (!parameters_in_values<node>(fm).empty()) return r.with_value(false);
	// fresh names, inputs by their first letter, none the formula reads
	std::vector<std::string> used, chosen;
	for (tref v : tau::get(fm).select_all(is_child<node, tau::io_var>))
		used.push_back(get_var_name<node>(v));
	struct stand_in { tref var; tref now; tref at_0; };
	std::vector<stand_in> inputs;
	size_t k = 0;
	for (const auto& p : params) {
		std::string name;
		do name = "i__every" + std::to_string(k++);
		while (std::ranges::find(used, name) != used.end());
		chosen.push_back(name);
		inputs.push_back({
			value_key_variable<node>(p.constant),
			build_in_var_at_t<node>(build_var_name<node>(name), p.type),
			build_in_var_at_n<node>(name, 0, p.type) });
	}
	// the constants as the compiled literals hold them, matched by their
	// variable, as program_set_with_values matches them
	auto stand_for_constants = [&](tref part, bool at_0) {
		subtree_map<node, tref> changes;
		for (tref c : tau::get(part).select_all(
			is_parameter_constant<node>))
		{
			for (const auto& in : inputs)
				if (in.var == tau::trim(c)) {
					changes[c] = at_0 ? in.at_0 : in.now;
					break;
				}
		}
		return changes.empty() ? part : substitute<node>(part, changes);
	};
	auto with_inputs = [&](bool at_0) {
		if (at_0) return stand_for_constants(fm, true);
		// the parts under a temporal operator first: a constant left
		// stands outside every one
		subtree_map<node, tref> parts;
		for (tref p : tau::get(fm).select_top(is_temporal_quantifier<node>))
			if (tref q = stand_for_constants(p, false); q != p)
				parts[p] = q;
		return stand_for_constants(parts.empty() ? fm
			: rewriter::replace<node>(fm, parts), true);
	};
	// a session declaration of a chosen name must not make it an output;
	// the user's own streams, which the formula reads, keep theirs
	private_session_scope<node> private_session([&](const std::string& n) {
		return std::ranges::find(chosen, n) != chosen.end(); });
	TAU_TRY(bool now, api<node>::decide_realizable(with_inputs(false)));
	if (now || inputs.empty()) return r.with_value(now);
	TAU_TRY(bool at_0, api<node>::decide_realizable(with_inputs(true)));
	return r.with_value(at_0);
}

// Whether the program-set expression @p expr is shown nonempty for every
// value of the uninterpreted constants it reads: its compiled specification
// realizable for every value (realizable_for_every_value), one sided as
// that is. Under every interpretation of the constants some program is then
// in it; F only says that this was not shown, and the caller then gives no
// condition (UNKNOWN).
template <typename node>
result<bool> nonempty_for_every_value(const program_set_expr<node>& expr) {
	result<bool> r;
	TAU_TRY(auto compiled, compile_program_set_to_decide<node>(expr));
	TAU_TRY(bool every, realizable_for_every_value<node>(
		compiled.formula, compiled.parameters));
	return r.with_value(every);
}

// The number of values of the type @p tid when pack_value_constant names
// each of them: the two of bool, 2^n for a bitvector of n bits read
// modularly. 0 for any other type: an atomless or an order type has
// infinitely many values, a bitvector under widening has no modular width,
// and a width of 64 bits or more has a count that no size_t holds.
template <typename node>
static size_t finite_value_count(size_t tid) {
	if (is_bool_type<node>(tid)) return 2;
	const size_t width = pack_modular_width<node>(tid);
	if (!width || width >= std::numeric_limits<size_t>::digits) return 0;
	return size_t{ 1 } << width;
}

// A point of a cell of a type of points, with the formula over a constant that
// says the constant is in that cell; `gap` when the cell is no single point.
template <typename node>
struct dense_order_cell {
	tref value = nullptr;
	tref formula = nullptr;
	bool gap = false;
};

// A constant of a type of points given a point of a gap: the cells of the
// constants after it are cut by that point, which stands for the constant.
template <typename node>
struct dense_order_placed {
	tref value = nullptr;
	tref constant = nullptr;
	size_t type = 0;
};

// The cells of the dense order of the parameter @p p that the ends of the
// constants of the literals of @p expr and the point 0, the value of every
// stream before step 0 (input_before_start), cut the order into: one point
// of each, in the order of the order, with the formula over the constant of
// @p p that says it is in that cell. A point of @p placed is named by its
// constant in the formulas. Every point of a cell gives the expression the
// same set of programs up to an automorphism of the order that fixes every
// end, so one point decides the cell. Nullopt when the points cannot be
// listed or ordered (a named end: the position of another constant).
// A type that only equality compares has a cell for each point the literals
// name and one for all the others (equality_points).
template <typename node>
static std::optional<std::vector<dense_order_cell<node>>> dense_order_cells(
	const program_set_expr<node>& expr, const program_set_parameter<node>& p,
	const std::vector<dense_order_placed<node>>& placed)
{
	using tau = tree<node>;
	using expr_t = program_set_expr<node>;
	// A point in another stored value can cut a cell of this parameter.
	trefs specs;
	auto add_formula = [&](const auto& self, tref fm) -> void {
		specs.push_back(fm);
		for (tref b : tau::get(fm).select_top(is_child<node, tau::ba_constant>))
			map_value_formulas<node>(b, [&](tref inner) {
				self(self, inner);
				return inner;
			});
	};
	auto add = [&](const auto& self, const expr_t& e) -> void {
		if (e.op == expr_t::kind::literal) add_formula(add_formula, e.spec);
		for (const auto& a : e.args) self(self, a);
	};
	add(add, expr);
	if (pack_type_is_equality_only<node>(p.type)) {
		const trefs points = equality_points<node>(p.type, specs);
		std::vector<dense_order_cell<node>> cells;
		tref other = tau::_T();
		for (tref x : points) {
			if (x == points.back()) break;
			tref name = x;
			for (const auto& q : placed)
				if (q.type == p.type && tau::subtree_equals(q.value, x))
					name = q.constant;
			cells.push_back({ x, tau::build_bf_eq(p.constant, name), false });
			other = tau::build_wff_and(other,
				tau::build_bf_neq(p.constant, name));
		}
		cells.push_back({ points.back(), other, true });
		return cells;
	}
	tref zero = pack_zero_constant<node>(p.type);
	if (!zero) return std::nullopt;
	tref ends;
	{
		// the formula only lists the ends: the hooks must not fold the 0
		use_hooks_guard<node> hooks(false);
		ends = tau::build_bf_eq(p.constant, zero);
		for (tref fm : specs)
			if (tau::get(fm).is(tau::wff)) ends = tau::build_wff_and(ends, fm);
	}
	auto points = pack_dense_order_candidates<node>(p.type, ends);
	if (!points) return std::nullopt;
	trefs sorted;
	for (tref x : *points) {
		size_t at = sorted.size();
		for (; at > 0; --at) {
			auto o = pack_dense_order_compare<node>(p.type,
				sorted[at - 1], x);
			if (!o || *o == 0) return std::nullopt;
			if (*o < 0) break;
		}
		sorted.insert(sorted.begin() + (std::ptrdiff_t) at, x);
	}
	// the cells alternate from a ray to a ray: gap, end, gap, ..., gap
	if (sorted.size() % 2 == 0) return std::nullopt;
	auto named = [&](tref x) {
		for (const auto& q : placed)
			if (q.type == p.type && pack_dense_order_compare<node>(
				p.type, q.value, x) == std::optional<int>(0))
					return q.constant;
		return x;
	};
	std::vector<dense_order_cell<node>> cells;
	for (size_t k = 0; k < sorted.size(); ++k) {
		dense_order_cell<node> cell{ sorted[k], nullptr, k % 2 == 0 };
		if (!cell.gap)
			cell.formula = tau::build_bf_eq(p.constant, named(sorted[k]));
		else {
			cell.formula = tau::_T();
			if (k > 0) cell.formula = tau::build_wff_and(cell.formula,
				tau::build_bf_lt(named(sorted[k - 1]), p.constant));
			if (k + 1 < sorted.size()) cell.formula = tau::build_wff_and(
				cell.formula, tau::build_bf_lt(p.constant,
					named(sorted[k + 1])));
		}
		cells.push_back(cell);
	}
	return cells;
}

// The values of the constants for which @p expr holds a program, by the runs of
// its literals; nullopt when that way gives none. Another one follows it, so
// its failure is a rejected candidate in the report of @p r.
template <typename node, typename T>
std::optional<tref> values_by_runs(const program_set_expr<node>& expr,
	result<T>& r)
{
	auto w = api<node>::program_set_values_by_runs(expr);
	if (w.has_value()) return r.merge_take(std::move(w)).value();
	append_rejected_candidate(r, "the game on the runs of this set of programs "
		"gave no values of its constants", "", std::move(w).report());
	return std::nullopt;
}

template <typename node>
bool has_nested_parameters(const program_set_expr<node>& expr) {
	if (expr.op == program_set_expr<node>::kind::literal)
		return !parameters_in_values<node>(expr.spec).empty();
	return std::ranges::any_of(expr.args, has_nested_parameters<node>);
}

// The condition on the constants of the program set @p expr that @p values
// leaves without a value, under which it has no program: what the routes
// of tau_zero_condition for a constant of infinitely many values give,
// once the constants in @p values are fixed in the literals. T when its
// compiled specification is unrealizable (then at every value of them), F
// when it is shown realizable for every value (realizable_for_every_value),
// else `!W`, W the values the data game of that specification is won for,
// which holds the constants rigid (ltl_data_game_constants_condition).
// Nullopt where no such condition is given: the game gives no exact W.
template <typename node>
result<std::optional<tref>> empty_for_rigid_constants(
	const program_set_expr<node>& expr, const subtree_map<node, tref>& values)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	// A constant can sit in the body of a definition a literal calls: the
	// values go in once the calls are expanded (program_set_realizable).
	TAU_TRY(auto expanded, program_set_detail::map_literals<node>(
		expr, program_set_detail::expand_literal<node>));
	const auto at_values = program_set_with_values<node>(expanded, values);
	if (has_nested_parameters<node>(at_values)) return r.with_value(std::nullopt);
	if (program_set_runs_first<node>(at_values)) {
		const auto w = values_by_runs<node>(at_values, r);
		if (w) return r.with_value(std::optional<tref>(
			tau::get(*w).equals_T() ? tau::_F()
			: tau::get(*w).equals_F() ? tau::_T()
			: tau::build_wff_neg(*w)));
	}
	TAU_TRY(auto compiled, compile_program_set_to_decide<node>(at_values));
	TAU_TRY(bool some, api<node>::decide_realizable(compiled.formula));
	if (!some) return r.with_value(std::optional<tref>(tau::_T()));
	TAU_TRY(bool every, realizable_for_every_value<node>(
		compiled.formula, compiled.parameters));
	if (every) return r.with_value(std::optional<tref>(tau::_F()));
	auto by_data_game = [&]() -> result<tref> {
		result<tref> r;
		TAU_TRY(tref target,
			api<node>::realizability_target(compiled.formula));
		auto w = r.merge_take(
			ltl_data_game_constants_condition<node>(target));
		if (!w) return r;
		return r.with_value(*w);
	};
	auto won = by_data_game();
	if (won.has_value() && won.value()) {
		tref w = won.value();
		r.append(std::move(won).report());
		return r.with_value(std::optional<tref>(
			tau::get(w).equals_T() ? tau::_F()
			: tau::get(w).equals_F() ? tau::_T()
			: tau::build_wff_neg(w)));
	}
	append_rejected_candidate(r, "the data game gives no exact condition "
		"on the constants", TAU_TO_STR(compiled.formula),
		std::move(won).report());
	return r.with_value(std::nullopt);
}

// The condition on the constants of the program set @p expr under which it
// has no program, when every constant has finitely many values
// (finite_value_count) or is a point of a dense order: the disjunction,
// over the assignments at which the set is empty, of the formulas that give
// them. A constant of finitely many values takes each of them, given by an
// equality; one of a dense order takes one point of each of its cells
// (dense_order_cells), cut by the constants assigned before it, given by
// the formula of the cell. A set that is empty at every assignment gives T,
// at none F. Each assignment fixes the constants in the literals before the
// set is compiled, so what the compile holds rigid (a stand-in input, the
// initial point a game sets) plays no
// part. The decisions poll the limits, and so does the walk over the
// assignments, which grows with the product of the numbers of values and
// cells. Nullopt when a constant has neither, or its cells are not listed.
// With @p rigid_rest, a constant that has neither is not listed but left a
// constant, and each assignment of the others is joined with the
// condition on those left under which the set is then empty
// (empty_for_rigid_constants); nullopt where that gives none.
template <typename node>
result<std::optional<tref>> empty_at_values(
	const program_set_expr<node>& expr, bool rigid_rest = false)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	std::vector<program_set_parameter<node>> params;
	bool rest = false;
	for (const auto& p : program_set_parameters<node>(expr))
		if (finite_value_count<node>(p.type)
			|| pack_type_is_dense_order<node>(p.type)
			|| pack_type_is_equality_only<node>(p.type))
				params.push_back(p);
		else if (rigid_rest) rest = true;
		else return r.with_value(std::nullopt);
	if (params.empty()) return r.with_value(std::nullopt);
	tref empty_at = tau::_F();
	bool every_assignment_empty = true;
	subtree_map<node, tref> values;
	std::vector<dense_order_placed<node>> placed;
	// The constants from the i-th on, each earlier one at its value in
	// `values` as `here` says: false when the values or the cells of one
	// are not listed.
	auto assign = [&](const auto& self, size_t i, tref here)
		-> result<bool>
	{
		result<bool> r;
		if (i == params.size()) {
			poll_limits();
			if (rest) {
				TAU_TRY(auto e,
					empty_for_rigid_constants<node>(expr, values));
				if (!e) return r.with_value(false);
				if (!tau::get(*e).equals_T())
					every_assignment_empty = false;
				if (!tau::get(*e).equals_F())
					empty_at = tau::build_wff_or(empty_at,
						tau::get(*e).equals_T() ? here
						: tau::build_wff_and(here, *e));
				return r.with_value(true);
			}
			TAU_TRY(bool nonempty,
				api<node>::program_set_realizable(expr, values));
			if (nonempty) every_assignment_empty = false;
			else empty_at = tau::build_wff_or(empty_at, here);
			return r.with_value(true);
		}
		const auto& p = params[i];
		if (const size_t n = finite_value_count<node>(p.type)) {
			for (size_t k = 0; k < n; ++k) {
				tref v = pack_value_constant<node>(p.type, k);
				if (!v) return r.with_value(false);
				values.insert_or_assign(p.constant, v);
				TAU_TRY(bool listed, self(self, i + 1, tau::build_wff_and(
					here, tau::build_bf_eq(p.constant, v))));
				if (!listed) return r.with_value(false);
			}
			values.erase(p.constant);
			return r.with_value(true);
		}
		auto cells = dense_order_cells<node>(
			program_set_with_values<node>(expr, values), p, placed);
		if (!cells) return r.with_value(false);
		LOG_DEBUG << "Cells a dense-order constant is read at, one point "
			"each: " << cells->size();
		for (const auto& cell : *cells) {
			values.insert_or_assign(p.constant, cell.value);
			if (cell.gap) placed.push_back({ cell.value, p.constant,
				p.type });
			auto sub = self(self, i + 1,
				tau::build_wff_and(here, cell.formula));
			if (cell.gap) placed.pop_back();
			TAU_TRY(bool listed, std::move(sub));
			if (!listed) return r.with_value(false);
		}
		values.erase(p.constant);
		return r.with_value(true);
	};
	TAU_TRY(bool listed, assign(assign, 0, tau::_T()));
	if (!listed) return r.with_value(std::nullopt);
	return r.with_value(std::optional<tref>(
		every_assignment_empty ? tau::_T() : empty_at));
}

// With only outputs at step zero, a program exists exactly when the
// outputs have a joint value. The same holds of a single always clause
// reading only current outputs: the choice can be repeated at every step.
// Project the outputs with the parameters free. This also works when a
// parameter in a value has infinitely many possible interpretations.
template <NodeType node, typename T>
static std::optional<tref> output_condition(tref fm, result<T>& r) {
	using tau = tree<node>;
	bool fixed = false, current = false;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (io_var_direction<node>(tau::trim(v)) != 2) return std::nullopt;
		if (is_io_initial<node>(v)) {
			if (get_io_time_point<node>(v) != 0) return std::nullopt;
			fixed = true;
		} else {
			if (get_io_var_shift<node>(v) != 0) return std::nullopt;
			current = true;
		}
	}
	if (current && (fixed || !tau::get(fm).child_is(tau::wff_always)))
		return std::nullopt;
	// A test on step zero has the same truth value at every step.
	const tref body = current ? tau::trim2(fm) : drop_temporal_wrappers<node>(fm);
	if (tau::get(body).find_top([](tref n) {
		const auto& t = tau::get(n);
		return is_temporal_quantifier<node>(n) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically) || t.is(tau::constraint)
			|| t.is(tau::ref) || t.is(tau::weak_mark) || t.is(tau::fwd_shift);
	})) return std::nullopt;
	trefs vars;
	plain_free_vars<node>(body, &vars);
	auto projected = normalize_non_temp<node>(tau::build_wff_ex_many(vars, body));
	if (projected.has_value() && plain_free_vars<node>(projected.value()).empty()
		&& parameters_in_values<node>(projected.value()).empty())
			return r.merge_take(std::move(projected));
	append_rejected_candidate(r, "eliminating the outputs gave no exact "
		"condition on the constants", TAU_TO_STR(body), std::move(projected).report());
	return std::nullopt;
}

// The element @p x with a constant of its own in place of each value that its
// specification compares or writes and that reads a name, one constant for
// each distinct value; @p stands receives the value each stands for. nullopt
// where a name is still read inside a value then.
//
// Such a value is one element at each interpretation of its names. So the
// condition on the new constants under which the set is empty, asked at the
// values themselves, is the condition on the names.
template <typename... BAs>
requires BAsPack<BAs...>
static std::optional<tau_ba<BAs...>> with_constants_for_values(
	const tau_ba<BAs...>& x,
	subtree_map<typename tau_ba<BAs...>::node, tref>& stands)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const tref main = expanded_main(x), term = element_term_tree(x);
	// a name that nothing in x has
	std::string text = tau::get(main).to_str();
	if (term) text += tau::get(term).to_str();
	std::string prefix = "value";
	while (text.find(prefix) != std::string::npos) prefix += "_";
	subtree_map<node, tref> constants; // of each value
	auto in_spec = [&](tref fm) -> tref {
		subtree_map<node, tref> changes;
		for (tref b : tau::get(fm).select_top(is_child<node, tau::ba_constant>)) {
			if (parameters_in_values<node>(b).empty()) continue;
			auto it = constants.find(b);
			if (it == constants.end()) {
				tref c = build_bf_uconst<node>("", prefix
					+ std::to_string(constants.size()),
					tau::get(b).get_ba_type());
				it = constants.emplace(b, c).first;
				stands.emplace(c, b);
			}
			changes.emplace(b, it->second);
		}
		return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
	};
	// the literals of a term are values that hold the specifications
	auto in_term = [&](tref t) -> tref {
		subtree_map<node, tref> changes;
		for (tref b : tau::get(t).select_top(is_child<node, tau::ba_constant>))
			if (tref m = map_value_formulas<node>(b, in_spec); m != b)
				changes.emplace(b, m);
		return changes.empty() ? t : rewriter::replace<node>(t, changes);
	};
	tref new_main = in_spec(main), new_term = term ? in_term(term) : nullptr;
	if (stands.empty() || !parameters_in_values<node>(new_main).empty())
		return std::nullopt;
	return tau_ba<BAs...>(tau_ba<BAs...>(rewriter::rules{}, new_main, new_term),
		x.run_update, x.written_relative);
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_zero_condition(const tau_ba<BAs...>& x);

/**
 * @internal
 * @brief The condition on the uninterpreted constants under which the
 * element @p x is the empty set of programs, or nullopt when the element
 * reads no uninterpreted constant.
 *
 * An uninterpreted constant `<:c>` is one symbol of the signature: inside a
 * tau constant it denotes the value it denotes outside. So, once the value
 * is fixed, a constant that reads it is either empty or not, and its
 * emptiness is a condition on the value, which belongs to the formula the
 * constant appears in. Deciding the emptiness with the constant chosen
 * afresh would let the block and the formula around it read two values
 * (`<:c> = 0 && { <:c> != 0 }:tau != 0` would be T).
 *
 * The normalized spec is split into its conjuncts; an `always` or a
 * `sometimes` of a formula without streams is that formula, and an `always`
 * of a conjunction is a conjunction of `always`. The conjuncts without
 * streams, time constraints or temporal operators make the part P, the
 * others the part R. Then, with the other free variables xs of P closed
 * existentially:
 * - R empty: the element is empty iff `!(ex xs P)`;
 * - R reads no uninterpreted constant: the element is empty iff R is
 *   unrealizable, else iff `!(ex xs P)`;
 * - R reads one: if R is unrealizable for every value it is empty (`T`);
 *   if R is shown nonempty for every value (nonempty_for_every_value,
 *   asked from outside the logic) it is empty iff `!(ex xs P)`; otherwise,
 *   where every constant has finitely many values or is a point of a
 *   dense order, R is read at each assignment of values, a point of a
 *   dense order at one point of each cell its order type names
 *   (empty_at_values), and the element is empty iff `!(ex xs P)` or the
 *   constants are one of the assignments at which R is empty; for any
 *   other type, the data game of R, which holds the constants rigid,
 *   gives the values W for which R has a program
 *   (ltl_data_game_constants_condition), and the element is empty iff
 *   `!(ex xs P)` or `!W`; where that game gives no exact W the condition
 *   is not expressed and the result is an error. R with a qlt constant or
 *   a program-set term with inputs is read at each
 *   assignment first, a constant of another type of infinitely many
 *   values beside a qlt one left a constant with the condition the routes
 *   above give it at each assignment (empty_for_rigid_constants); a qlt
 *   constant not so read gives the error. For other
 *   types a term with inputs is then read as above.
 * Each error names the route that gave no condition.
 * P and R sharing a free variable other than a constant makes P empty and R
 * the whole spec, and so does a qlt constant read with a temporal
 * operator (omcat_constant_in_time). Inside a run's step or update
 * (run_values_depth) this returns nullopt.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_zero_condition(const tau_ba<BAs...>& x) {
	const tau_constant_traces_scope traces;
	using node = typename tau_ba<BAs...>::node;
	const tau_ba_detail::own_question_scope<node> own_question;
	using tau = tree<node>;
	using namespace tau_ba_detail;
	result<std::optional<tref>> r;
	if (!x.nso_rr.main
		|| run_values_depth > 0 || !element_reads_uconst<BAs...>(x))
		return r.with_value(std::nullopt);
	if (expression_calls(x)) {
		TAU_TRY(auto expanded, with_calls_expanded(x));
		TAU_TRY(auto cond, tau_zero_condition<BAs...>(expanded));
		return r.with_value(cond);
	}
	if (auto fewer = with_fewer_literals<BAs...>(x))
		return tau_zero_condition<BAs...>(*fewer);
	// a union is empty where each side is (tau_ba::is_zero)
	if (is_expression(x)) {
		std::vector<tau_ba<BAs...>> sides;
		if (!r.merge_ok(union_sides(x, sides))) return r;
		tref all = nullptr;
		for (const auto& side : sides) {
			TAU_TRY(auto cond, tau_zero_condition<BAs...>(side));
			if (!cond) {
				TAU_TRY(const bool zero, side.is_zero());
				cond = zero ? tau::_T() : tau::_F();
			}
			all = all ? tau::build_wff_and(all, *cond) : *cond;
		}
		if (all) return r.with_value(std::optional<tref>(all));
	}
	// The routes below decide R as a set expression (program_set_of_term),
	// its literals floating as those of every value of type tau
	// (floating_literals_scope).
	floating_literals_scope literal_scope;
	// Memoized by the main with its definitions applied, when the element
	// is a plain constant, apart for finite traces.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	const bool finite = ltl_finite_routing();
	cache_t& cache = finite ? cache_fin : cache_inf;
	tref key = expanded_main(x);
	const bool memoize = !x.term && !reads_definitions<node>(key);
	if (memoize)
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(std::optional<tref>(it->second));
	// The refusals: the text of the refusal of each element whose condition
	// is not supported, kept so that the same element is refused once, by
	// the same words. A refusal is asked again by every comparison hook and
	// every is_zero / is_one that reaches the element, each time with the
	// same words, as one report it must say them once. The text is a
	// function of the term of the element only, so it is kept by the term
	// of an element that has one; the decision to refuse, by the main of a
	// plain constant, as the condition is.
	using refusal_cache_t = subtree_unordered_map<node, std::string>;
	static refusal_cache_t& refusal_inf =
		tau::template create_cache<refusal_cache_t>();
	static refusal_cache_t& refusal_fin =
		tau::template create_cache<refusal_cache_t>();
	refusal_cache_t& refusals = finite ? refusal_fin : refusal_inf;
	tref refusal_key = x.term ? element_term_tree(x) : key;
	const bool keep_refusal = x.term ? refusal_key != nullptr : memoize;
	// @p why names the route that gave no condition.
	auto unsupported_error = [&](std::string_view why = {}) {
		if (keep_refusal) {
			auto it = refusals.find(refusal_key);
			if (it != refusals.end()) return r.with_error(
				code::unsupported_operation, it->second);
		}
		std::stringstream ss;
		ss << "the set of programs of " << tau::get(element_term(x))
			<< " " << messages::tau_constant_condition_refused;
		if (!why.empty()) ss << ": " << why;
		if (keep_refusal) {
			pin_decided_key<node>(refusal_key);
			refusals.insert_or_assign(refusal_key, ss.str());
		}
		return r.with_error(code::unsupported_operation, ss.str());
	};
	auto done = [&](tref cond) {
		if (memoize) {
			pin_decided_key<node>(key);
			cache.insert_or_assign(key, cond);
		}
		return std::optional<tref>(cond);
	};
	// A plain constant refused before is refused again, at once.
	if (memoize && refusals.contains(key)) return unsupported_error();
	// A game on the streams of the literals cannot bind a name inside a
	// value written to one of those streams. Project the outputs where
	// this gives an exact condition. Otherwise ask with a constant in place
	// of each value inside, and only then specialize all literals together
	// before asking for a closed verdict.
	if (!parameters_in_values<node>(key).empty()) {
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		TAU_TRY(auto expr, program_set_of_term<node>(element_term(x)));
		if (has_nested_parameters<node>(expr)) {
			const literal_stream_types_scope<node> own_types(expr);
			if (!has_input_term(x)) {
				if (auto exists = output_condition<node>(key, r))
					return r.with_value(done(tau::build_wff_neg(*exists)));
			}
			subtree_map<node, tref> stands;
			if (auto y = with_constants_for_values<BAs...>(x, stands)) {
				auto of_constants = tau_zero_condition<BAs...>(*y);
				if (of_constants.has_value() && of_constants.value()) {
					auto at_values = normalize_non_temp<node>(
						bind_parameters<node>(*of_constants.value(),
							stands));
					if (at_values.has_value() && parameters_in_values<node>(
						at_values.value()).empty())
							return r.with_value(done(at_values.value()));
				}
			}
			TAU_TRY(auto cond, empty_at_values<node>(expr, true));
			if (cond) return r.with_value(done(*cond));
			return unsupported_error("a parameter inside a nested value "
				"has no exact condition");
		}
	}
	// Only here are the parts of this element read plainly. A value
	// inside it is a question of its own and still needs its condition
	// on the parameters when the outputs above are eliminated.
	++zero_condition_depth;
	struct depth_guard { ~depth_guard() { --zero_condition_depth; } } dg;
	// An element whose term reads an input is decided by its term: its
	// condition is that of a set of programs, decided below as R. So is one
	// that reads a qlt constant together with a temporal operator, which
	// is not normalized (omcat_constant_in_time) but read cell by cell.
	const bool omcat_in_time = omcat_constant_in_time<node>(key);
	trefs p, rest;
	// Otherwise the main decides: a literal is its main, and an expression
	// that has_input_term leaves to it reads no input and holds at most one
	// complement per intersection, so it is empty exactly when no trace
	// meets its main, and the literal R of the main's conjuncts with streams
	// exactly when none meets them.
	if (has_input_term(x) || omcat_in_time) rest.push_back(nullptr);
	else {
		TAU_TRY(tref phi, normalized_constant<node>(x.nso_rr, x.run_update));
		trefs units;
		time_conjuncts<node>(phi, units);
		for (tref u : units)
			(without_time<node>(u) ? p : rest).push_back(u);
		if (!p.empty() && !rest.empty()) {
			auto pv = plain_free_vars<node>(conjunction<node>(p));
			auto rv = plain_free_vars<node>(conjunction<node>(rest));
			for (const auto& n : pv) if (rv.contains(n)) {
				p.clear();
				rest = { phi };
				break;
			}
		}
	}
	// the condition under which P is false
	auto p_false = [&]() {
		tref pf = conjunction<node>(p);
		trefs vars;
		plain_free_vars<node>(pf, &vars);
		if (!vars.empty()) pf = tau::build_wff_ex_many(vars, pf);
		return tau::build_wff_neg(pf);
	};
	if (rest.empty()) return r.with_value(done(p_false()));
	// the element R stands for
	std::optional<tau_ba<BAs...>> re;
	if (rest.size() == 1 && rest[0] == nullptr) re.emplace(x);
	else re.emplace(conjunction<node>(rest));
	bool r_reads = element_reads_uconst<BAs...>(*re);
	// The condition for the element to be empty when R holds a program
	// exactly for the values @p w of the constants.
	auto empty_outside = [&](tref w) -> tref {
		return tau::get(w).equals_T() ? p_false()
			: tau::get(w).equals_F() ? tau::_T()
			: tau::build_wff_or(p_false(), tau::build_wff_neg(w));
	};
	// R read at each assignment of values to its constants, when each has
	// finitely many or is a point of a dense order, read at one point of
	// each cell (empty_at_values): the condition under which the element
	// is empty, or nullopt when a constant has neither or no name for its
	// values. A value is part of the literals, so no decision has a
	// constant to keep rigid. With @p rigid_rest, the constants of other
	// types are left constants, and each assignment is joined with their
	// condition (empty_at_values).
	auto by_values = [&](bool rigid_rest = false)
		-> result<std::optional<tref>>
	{
		result<std::optional<tref>> r;
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the proof.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		auto expr = program_set_of_term<node>(element_term(*re));
		if (!expr.has_value()) return r.with_value(std::nullopt);
		const literal_stream_types_scope<node> own_types(expr.value());
		TAU_TRY(auto empty_at, empty_at_values<node>(expr.value(),
			rigid_rest));
		if (!empty_at) return r.with_value(std::nullopt);
		if (tau::get(*empty_at).equals_T() || tau::get(*empty_at).equals_F())
			return r.with_value(std::optional<tref>(
				tau::get(*empty_at).equals_T() ? tau::_T() : p_false()));
		return r.with_value(std::optional<tref>(
			tau::build_wff_or(p_false(), *empty_at)));
	};
	// Where R reads a constant, its decisions must hold the constant
	// rigid, one value on every path and at every step. Where they do not
	// by themselves, the condition is first given value by value
	// (by_values), and for constants of infinitely many values:
	// - a program-set term with inputs: its compiled specification holds
	//   the constant as any specification does, and its stand-in input
	//   at step 0 is the constant fixed on every path;
	// - a constant of a non-aba omega-categorical type (qlt): its game
	//   route sets the initial point itself and can find no program for
	//   a value that has one. Its values are infinitely many, but its
	//   order types over the ends of the constants of R are finitely
	//   many, and by_values reads one value of each. A constant of
	//   another type with infinitely many values beside it is left a
	//   constant there, and at each value of the qlt constant it gets the
	//   condition the routes below give it (empty_for_rigid_constants).
	//   Where none is given, no condition is: none of the routes above or below
	//   holds a qlt constant rigid.
	if (r_reads) {
		tref rf = rest[0] ? conjunction<node>(rest) : element_main(x);
		const bool input_term = has_input_term(x);
		const bool omcat = omcat_in_time
			|| tau::get(rf).find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::variable)
					&& t.child_is(tau::uconst_name)
					&& pack_type_is_non_aba_omcat<node>(
						t.get_ba_type()); });
		// One game on the runs of the literals gives the values R holds a
		// program for, each constant one value throughout, whatever its
		// type but a dense order's.
		if ((program_set_route_param == "runs" || input_term) && !omcat) {
			TAU_TRY(auto expr, program_set_of_term<node>(element_term(*re)));
			const literal_stream_types_scope<node> own_types(expr);
			if (program_set_runs_first<node>(expr)) {
				const auto w = tau_ba_detail::values_by_runs<node>(expr, r);
				if (w) return r.with_value(done(empty_outside(*w)));
			}
		}
		if (omcat || input_term) {
			auto cond = by_values(omcat);
			if (!cond.has_value()) {
				(void)r.merge_take(std::move(cond));
				return r;
			}
			if (cond.value()) return r.with_value(done(*cond.value()));
			// the routes below hold no qlt constant rigid
			if (omcat) return unsupported_error(
				"its constant of a type of points (qlt, str) is read at "
				"one value of each of its types over the other constants, "
				"and these are not listed, or at one of them "
				"a constant of another type of infinitely many values "
				"gets no exact condition");
		}
	}
	auto zero = r.merge_take(re->is_zero());
	if (!zero) return r;
	if (*zero) return r.with_value(done(tau::_T()));
	if (!r_reads) return r.with_value(done(p_false()));
	// R is nonempty for some value; whether it is for every value is asked
	// of the logic from outside (nonempty_for_every_value).
	// Only the verdict of that question is kept, not its warnings.
	auto every_value = [&]() -> result<bool> {
		result<bool> r;
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the proof.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		TAU_TRY(auto expr, program_set_of_term<node>(element_term(*re)));
		const literal_stream_types_scope<node> own_types(expr);
		TAU_TRY(bool v, nonempty_for_every_value<node>(expr));
		return r.with_value(v);
	};
	auto every = every_value();
	if (!every.has_value()) {
		(void)r.merge_take(std::move(every));
		return r;
	}
	if (every.value()) return r.with_value(done(p_false()));
	// R is empty at some values and not at others: where the constants
	// have finitely many, each value decides.
	auto cond = by_values();
	if (!cond.has_value()) {
		(void)r.merge_take(std::move(cond));
		return r;
	}
	if (cond.value()) return r.with_value(done(*cond.value()));
	// Otherwise the data game of R, whose regions hold the constants
	// rigid, gives the values W it is won for: R is empty exactly at !W.
	// nullptr when it gives no exact W.
	auto by_data_game = [&]() -> result<tref> {
		result<tref> r;
		// The compile names its hidden streams `w_ps...`: a session
		// declaration of such a name must not reach the game.
		private_session_scope<node> private_session([](const std::string& n) {
			return n.starts_with("w_ps"); });
		TAU_TRY(auto expr, program_set_of_term<node>(element_term(*re)));
		const literal_stream_types_scope<node> own_types(expr);
		TAU_TRY(auto compiled, compile_program_set_to_decide<node>(expr));
		// the formula decide_realizable decides for R
		TAU_TRY(tref target,
			api<node>::realizability_target(compiled.formula));
		auto w = r.merge_take(
			ltl_data_game_constants_condition<node>(target));
		if (!w) return r;
		return r.with_value(*w);
	};
	auto won = by_data_game();
	if (won.has_value() && won.value()) {
		tref w = won.value();
		r.append(std::move(won).report());
		LOG_DEBUG << "The values of the constants the data game of R is "
			"won for: " << LOG_FM(w);
		return r.with_value(done(empty_outside(w)));
	}
	// no condition is given: the refusal stands, and what the game found
	// explains it
	append_rejected_candidate(r, "the data game gives no exact condition "
		"on the constants", TAU_TO_STR(element_term(*re)),
		std::move(won).report(), false);
	return unsupported_error("the data game of its part with streams, "
		"which holds the constant rigid, gives no exact set of values it "
		"has a program for");
}

/**
 * @internal
 * @brief The condition on the uninterpreted constants under which the
 * element @p x is 1, when @p x is 0 or 1 for every value of them: its spec,
 * once normalized, reads no stream, no time point and no temporal operator,
 * so it holds on every trace or on none. Nullopt for any other element, and
 * where tau_zero_condition gives nullopt.
 *
 * The block is then the case split on that condition P: a comparison
 * A[{x}] that reads the block is `(P && A[1]) || (!P && A[0])`, decided in
 * the formula around the block, where its conditions on the constants
 * apply (`<:c>:tau = { <:c>:tau = 0 }:tau` is F: at c = 0 the block is 1,
 * at c != 0 it is 0).
 *
 * Exact for the set of programs (checked 21 Dec 2026 against the one
 * algebra): a literal whose specification is a condition P on the
 * constants is realized by every program where P holds and by none
 * elsewhere. An expression reaches the main only when has_input_term is
 * false: it reads no input, and it and its complement hold at most one
 * complement per intersection, so it is empty when no trace meets its main
 * and full when every trace does, and a main that normalizes to P makes the
 * expression 1 where P holds and 0 elsewhere. Any other expression gives
 * nullopt (`{ always o1[t] = 0 }:tau | { sometimes o1[t] != 0 }:tau` has the
 * main T, and is not 1: a program may write o1 by an input no literal
 * names).
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<std::optional<tref>> tau_one_condition(const tau_ba<BAs...>& x) {
	const tau_constant_traces_scope traces;
	using node = typename tau_ba<BAs...>::node;
	const tau_ba_detail::own_question_scope<node> own_question;
	using tau = tree<node>;
	using namespace tau_ba_detail;
	result<std::optional<tref>> r;
	if (x.nso_rr.main && run_values_depth == 0 && expression_calls(x)) {
		TAU_TRY(auto expanded, with_calls_expanded(x));
		TAU_TRY(auto cond, tau_one_condition<BAs...>(expanded));
		return r.with_value(cond);
	}
	if (!x.nso_rr.main
		|| run_values_depth > 0 || has_input_term(x)
		|| !element_reads_uconst<BAs...>(x))
		return r.with_value(std::nullopt);
	// Memoized by the main with its definitions applied, for a plain
	// constant, apart for finite traces; an element that is not 0 or 1 by
	// a condition is kept apart, as the caches hold no null tree.
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache_inf = tau::template create_cache<cache_t>();
	static cache_t& cache_fin = tau::template create_cache<cache_t>();
	using flag_cache_t = subtree_unordered_map<node, bool>;
	static flag_cache_t& other_inf =
		tau::template create_cache<flag_cache_t>();
	static flag_cache_t& other_fin =
		tau::template create_cache<flag_cache_t>();
	const bool finite = ltl_finite_routing();
	cache_t& cache = finite ? cache_fin : cache_inf;
	flag_cache_t& other = finite ? other_fin : other_inf;
	tref key = expanded_main(x);
	const bool memoize = !x.term && !reads_definitions<node>(key);
	if (memoize) {
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(std::optional<tref>(it->second));
		if (other.contains(key)) return r.with_value(std::nullopt);
	}
	if (omcat_constant_in_time<node>(key))
		return r.with_value(std::nullopt);
	TAU_TRY(tref phi, normalized_constant<node>(x.nso_rr, x.run_update));
	trefs units;
	time_conjuncts<node>(phi, units);
	tref cond = nullptr;
	if (std::ranges::all_of(units, without_time<node>)) {
		cond = conjunction<node>(units);
		trefs vars;
		plain_free_vars<node>(cond, &vars);
		if (!vars.empty()) cond = tau::build_wff_ex_many(vars, cond);
	}
	if (memoize) {
		pin_decided_key<node>(key);
		if (cond) cache.insert_or_assign(key, cond);
		else other.insert_or_assign(key, true);
	}
	return r.with_value(cond ? std::optional<tref>(cond) : std::nullopt);
}

/** @internal @copydoc tau_with_term @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> tau_with_term(const tau_ba<BAs...>& x, tref term) {
	result<tau_ba<BAs...>> r;
	TAU_TRY(auto v, tau_ba_detail::value_of_term<BAs...>(term));
	return r.with_value(tau_ba<BAs...>(v, x.run_update,
		x.written_relative));
}

// The scoped parameters of a block occur in its expanded specification and
// in the term of an expression.
template <typename... BAs, typename Transform>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> tau_map_parameter_formulas(
	const tau_ba<BAs...>& x, const Transform& transform) {
	using namespace tau_ba_detail;
	const own_question_scope<typename tau_ba<BAs...>::node> own_question;
	const tau_constant_traces_scope traces;
	if (!x.nso_rr.main) return std::nullopt;
	tref main = expanded_main(x), term = element_term_tree(x);
	tref new_main = transform(main);
	tref new_term = term ? transform(term) : nullptr;
	if (new_main == main && new_term == term) return std::nullopt;
	return tau_ba<BAs...>(tau_ba<BAs...>(rewriter::rules{}, new_main, new_term),
		x.run_update, x.written_relative);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& other, const bool& b) {
	// The contract of `x == b` (ba_descriptor_complete): true only when it
	// is decided, so an undecided element equals neither truth value. The
	// report of the decision is that of is_one() / is_zero().
	return b ? other.is_one().value_or(false)
		 : other.is_zero().value_or(false);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const bool& b, const tau_ba<BAs...>& other) {
	return other == b;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& lhs, const tau_ba<BAs...>& rhs) {
	return lhs.nso_rr.main == rhs.nso_rr.main &&
		lhs.nso_rr.rec_relations == rhs.nso_rr.rec_relations &&
		tau_ba_detail::element_term_tree(lhs)
			== tau_ba_detail::element_term_tree(rhs) &&
		lhs.run_update == rhs.run_update &&
		lhs.written_relative == rhs.written_relative;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const tau_ba<BAs...>& other, const bool& b) {
	// The negation of `other == b` (devel's contract, test_tau_ba): an
	// undecided element equals neither truth value, so it is unequal to
	// both. A verdict asks is_zero() / is_one(), whose failed decision is
	// the undecided answer.
	return !(other == b);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const bool& b, const tau_ba<BAs...>& other) {
	return !(other == b);
}

/// Normalizes a tau_ba constant: applies its rec relations to the main
/// formula (apply_defs_to_constant) and simplifies its unrealizable and valid
/// subformulas (simp_tau_unsat_valid). The
/// result carries the normalized main only — the rec relations, already
/// applied, are not copied into the returned tau_ba — or the report of a
/// failed step. Memoized by main tree when @p fm has no rec relations and
/// the BDD node table is not exhausted.
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> normalize_tau(const tau_ba<BAs...>& fm) {
	const tau_constant_traces_scope traces;
	using node = typename tau_ba<BAs...>::node;
	const tau_ba_detail::own_question_scope<node> own_question;
	using cache = detail::tau_decision_cache<node>;
	// A qlt constant under a temporal operator: the decisions that would
	// simplify the element can find no program for a value that has one
	// (omcat_constant_in_time); the element is kept as it is.
	if (fm.nso_rr.main && tau_ba_detail::omcat_constant_in_time<node>(
		tau_ba_detail::expanded_main(fm)))
		return result<tau_ba<BAs...>>{}.with_value(fm);
	// Inside a run an update the run carries is read by its normalization
	// alone (read_with_run): none of its paths is decided, the memo, whose
	// rows are decided, is neither read nor written, and the normal form
	// is an update the run carries. An expression (a union, an
	// intersection, a complement of such updates) keeps its term as
	// written beside the normalized main: the term is the element, which
	// the revision compiles (interpreter::update_specification), and the
	// main only the Boolean combination of the formulas of its literals,
	// so `{A}:tau | {B}:tau` stays that union, never the literal
	// `{A || B}:tau`.
	if (tau_ba_detail::read_with_run(fm)) {
		result<tau_ba<BAs...>> r;
		TAU_TRY(tref applied, apply_defs_to_constant<node>(fm.nso_rr,
			fm.run_update));
		TAU_TRY(tref normalized, normalizer_keeping_parts<node>(applied));
		if (tref t = tau_ba_detail::element_term_tree(fm))
			return r.with_value(tau_ba<BAs...>(
				tau_ba_detail::marked_written_relative(
					tau_ba<BAs...>(rewriter::rules{}, normalized, t),
					fm.written_relative), true));
		return r.with_value(tau_ba<BAs...>(
			tau_ba<BAs...>(tree<node>::geth(normalized)), true));
	}
	// An expression is normalized literal by literal and keeps its term:
	// no decision of the whole collapses it into T or F, or into another
	// value it equals (a value is kept as written). The operations rebuild
	// it from the normalized literals (value_of_term), each written once
	// where the laws of Boolean algebra allow it (with_fewer_literals): so
	// a value computed from the one before does not grow at every step.
	if (tau_ba_detail::is_expression(fm)) {
		result<tau_ba<BAs...>> r;
		const tref t = fm.term->get();
		const bool remember = run_values_depth && tree<node>::use_hooks
			&& !fm.run_update && !fm.written_relative
			&& fm.nso_rr.rec_relations.empty()
			&& !tau_ba_detail::reads_definitions<node>(t);
		TAU_TRY(auto v, tau_ba_detail::value_of_term<BAs...>(
			t, [](const tau_ba<BAs...>& literal) {
				return normalize_tau(literal); },
			remember ? &cache::template normalize_memo<true>() : nullptr));
		const auto fewer = tau_ba_detail::with_fewer_literals<BAs...>(v);
		return r.with_value(tau_ba_detail::marked_written_relative(
			tau_ba<BAs...>(fewer ? *fewer : v, fm.run_update),
			fm.written_relative));
	}
	// A literal written as the constant `1` or `0` keeps that term, which
	// it prints as.
	auto with_term = [&](tref main) {
		return tau_ba_detail::marked_written_relative(
			tau_ba<BAs...>(rewriter::rules{}, main,
				tau_ba_detail::element_term_tree(fm)),
			fm.written_relative);
	};
	// The main tref identifies the constant only when it carries no rec
	// relations and calls no definition, so only that case may use the memo.
	bool memoize = fm.nso_rr.rec_relations.empty()
		&& !tau_ba_detail::reads_definitions<node>(fm.nso_rr.main->get());
	auto& memo = cache::normalize_memo();
	tref key = fm.nso_rr.main->get();
	if (memoize) {
		if (auto it = memo.find(key); it != memo.end())
			return result<tau_ba<BAs...>>{ with_term(it->second) };
	}
	result<tau_ba<BAs...>> r;
	const bool may_be_valid = !negates_realizable(fm);
	TAU_TRY(tref applied, apply_defs_to_constant<node>(fm.nso_rr,
		fm.run_update));
	LOG_DEBUG << "Constant to normalize: " << LOG_FM(applied);
	TAU_TRY(tref simplified, simp_tau_unsat_valid<node>(applied, 0, false,
		may_be_valid));
	if (memoize && !bdd_node_table_exhausted) {
		memo.insert_or_assign(key, simplified);
		// Normalization can rebuild a complement. The trace of its
		// realizable base still refutes it after impossible paths
		// have been removed. Keep that proof for the next validity check.
		if (!may_be_valid && key != simplified
			&& !tree<node>::get(simplified).equals_F()) {
			auto& bases = cache::complement_bases();
			if (auto it = bases.find(key); it != bases.end()) {
				tref base = it->second;
				if (base != simplified) bases.emplace(simplified, base);
			}
		}
	}
	return r.with_value(with_term(simplified));
}

/// Purely syntactic check: a literal whose main formula is literally T. No
/// rec relations are applied and no decision runs — a semantically
/// valid but non-literal main returns false (use is_one() for that). An
/// element with a term (an expression, or `1` written so) is not literal
/// either: it keeps its term as written.
template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_one(const tau_ba<BAs...>& fm) {
	return tree<node<tau_ba<BAs...>, BAs...>>::get(fm.nso_rr.main).equals_T()
		&& !fm.written_relative
		&& !tau_ba_detail::keeps_term_form(fm);
}

/// Purely syntactic check: a literal whose main formula is literally F. No
/// rec relations are applied and no realizability check runs — an
/// unrealizable but non-literal main returns false (use is_zero() for that).
/// An element with a term is not literal either (is_tau_syntactic_one).
template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_zero(const tau_ba<BAs...>& fm) {
	return tree<node<tau_ba<BAs...>, BAs...>>::get(fm.nso_rr.main).equals_F()
		&& !fm.written_relative
		&& !tau_ba_detail::keeps_term_form(fm);
}

namespace tau_ba_detail {

// The formulas whose streams a split of @p x must not read (split_guard):
// the main of @p x with its definitions applied, its rules, and the same of
// every literal of its term, at any depth. A literal of an expression is a
// specification of its own, and the guard must be free in each of them.
template <typename... BAs>
void split_avoided(const tau_ba<BAs...>& x, trefs& avoid) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (tref m = expanded_main(x)) avoid.push_back(m);
	for (const auto& [head, body] : x.nso_rr.rec_relations) {
		avoid.push_back(head->get());
		avoid.push_back(body->get());
	}
	tref t = element_term_tree(x);
	if (!t) return;
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (!is_spec_type<node>(tc.get_ba_type())) continue;
		auto cst = tc.get_ba_constant();
		if (auto* e = std::get_if<tau_ba<BAs...>>(&cst))
			split_avoided<BAs...>(*e, avoid);
	}
}

// The literal `{ always o__split<n>[t]:tau = 0 }:tau` (over finite traces
// `{ sometimes (o__split<n>[t]:tau = 0 && [t = 0]) }:tau`), n the least
// index no formula of split_avoided(@p x) reads
// (temporal_split_guard_avoiding).
template <typename... BAs>
requires BAsPack<BAs...>
static tau_ba<BAs...> split_guard(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	trefs avoid;
	split_avoided<BAs...>(x, avoid);
	return tau_ba<BAs...>(temporal_split_guard_avoiding<node>(avoid));
}

// At most this many output streams of a value are tried by
// split_over_read_streams before the fresh guard of split_guard.
inline constexpr size_t split_streams_max = 4;

// The output streams a split of @p x tries before a fresh one
// (split_over_read_streams): every output stream a formula of
// split_avoided(@p x) reads, at its top level (a constant it holds is a
// value of its own), with the type it is read at, in the order of
// (name, type id), the first split_streams_max of them. The update stream
// `u`, a stream without a type and a hidden stream of the engine
// (engine_streams.h: no value may constrain one) are left out.
template <typename... BAs>
requires BAsPack<BAs...>
static std::vector<std::pair<std::string, size_t>> split_streams(
	const tau_ba<BAs...>& x)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	trefs fms;
	split_avoided<BAs...>(x, fms);
	std::set<std::pair<std::string, size_t>> found;
	for (tref f : fms) {
		if (!f) continue;
		for (tref v : tau::get(f).select_top(
			is_child<node, tau::io_var>))
		{
			if (io_var_direction<node>(tau::get(v).first()) != 2)
				continue;
			const size_t type = tau::get(v).get_ba_type();
			if (!type || is_untyped<node>(type)) continue;
			const std::string& name = get_var_name<node>(v);
			if (name.empty() || name == "u"
				|| is_engine_hidden_stream_name(name)) continue;
			found.emplace(name, type);
		}
	}
	std::vector<std::pair<std::string, size_t>> out;
	for (const auto& p : found) {
		if (out.size() == split_streams_max) break;
		out.push_back(p);
	}
	return out;
}

// Points need literals their type admits. In particular the internal
// Boolean ends of an equality-only type cannot be written as its values.
template <typename... BAs>
requires BAsPack<BAs...>
static std::vector<tref> split_values(size_t type) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (pack_type_is_non_aba_omcat<node>(type)) {
		trefs points;
		for (bool one : { false, true }) {
			if (pack_type_is_equality_only<node>(type)) {
				if (tref x = pack_fresh_point<node>(type, points))
					points.push_back(x);
			// the constant alone, which stands in the place of a 0 or 1
			} else if (tref x = pack_bare_end_point<node>(type, one))
				points.push_back(tau::get(tau::bf, x));
		}
		return points;
	}
	trefs vs{ pack_order_end<node>(type, false), pack_order_end<node>(type, true) };
	if (!is_tau_type<node>(type) && pack_type_is_atomless<node>(type)) {
		tref m = node::ba::splitter_one(get_ba_type_tree<node>(type));
		if (m && tau::get(m).get_ba_type() == type
			&& !tau::get(m).equals_0() && !tau::get(m).equals_1())
			vs.push_back(m);
	}
	return vs;
}

/*
 * A proper nonzero part of the nonzero value @p e over the streams it
 * already reads, or nothing (splitter()). For each output stream o of type
 * T of split_streams(e), in its order, and each value c of
 * split_values(T), in its order, and then each constant of type T that e
 * names, in the order written, the candidate is C = e & D with D the
 * literal `{ always o[t]:T = c }:tau` (over finite traces
 * `{ sometimes (o[t]:T = c && [t = 0]) }:tau`, the shape of the fresh
 * guard, temporal_split_guard_on). The first candidate with
 * - C != 0 (C.is_zero() decided false), and
 * - e & C' != 0, decided as e & D' != 0 ((e & D)' = e' | D', so
 *   e & (e & D)' = e & D' in every Boolean algebra)
 * is returned: then 0 < C < e exactly, by the algebra's own zero tests.
 * A candidate whose test is undecided is not used (the next one, or the
 * fresh guard, is exact). When C != 0 and e & D' = 0, every program of e
 * writes c on o (at every step; at step 0 over finite traces): the other
 * values of o are disjoint from c there, so their candidates are 0 and are
 * skipped. Bound: split_streams_max streams, at most three values each
 * beside the constants that e names, and two zero tests for a candidate.
 * Deterministic: the order is a function of e alone.
 *
 * A value that reads an uninterpreted constant: is_zero gives a verdict
 * only when the condition on the constant's value is T or F, so a decided
 * candidate is proper for every value of the constant
 * (`{ always o1[t]:sbf = <:c>:sbf }:tau` decides none: o1 = 0 gives 0 or
 * the value, as <:c> is 0 or not, and the fresh guard splits it). Inside
 * the computation of such a condition (zero_condition_depth > 0), and in
 * a run's reading of values (run_values_depth > 0), the tests read the
 * constant as a plain symbol, and no candidate is tried.
 *
 * Why a stream e reads can split it: a program may write any value on any
 * output, and D asks one output to hold c. When e leaves o free or only
 * partly constrained (`{ always o1[t]:sbf != 0 }:tau` allows o1 = 1 and
 * o1 = x1), some programs of e write c and some do not, and both tests
 * hold; when e fixes o (`{ always o1[t]:sbf = 0 }:tau`, or o1 = i1) no
 * test of o splits it, and a stream e does not read must.
 */
template <typename... BAs>
requires BAsPack<BAs...>
static std::optional<tau_ba<BAs...>> split_over_read_streams(
	const tau_ba<BAs...>& e)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if ((zero_condition_depth > 0 || run_values_depth > 0)
		&& element_reads_uconst<BAs...>(e)) return std::nullopt;
	trefs named;
	split_avoided<BAs...>(e, named);
	for (const auto& [name, type] : split_streams<BAs...>(e)) {
		trefs values = split_values<BAs...>(type);
		for (tref f : named)
			for (tref c : tau::get(f).select_top(
				is_child<node, tau::ba_constant>))
					if (tau::get(c).get_ba_type() == type
						&& std::ranges::none_of(values, [&](tref v) {
							return tau::subtree_equals(v, c); }))
								values.push_back(c);
		for (tref c : values) {
			const tau_ba<BAs...> d(temporal_split_guard_on<node>(
				tau::build_bf_eq(build_out_var_at_t<node>(
					tau::build_var_name(name), type), c)));
			tau_ba<BAs...> part = e & d;
			auto part_zero = part.is_zero();
			if (!part_zero.has_value() || part_zero.value()) continue;
			auto rest_zero = (e & ~d).is_zero();
			if (!rest_zero.has_value()) continue;
			if (!rest_zero.value()) return part;
			break;
		}
	}
	return std::nullopt;
}

} // namespace tau_ba_detail

/**
 * @internal
 * The splitter of the tau algebra: of a value E, a proper nonzero part.
 * Streams are few on purpose (a split uses a stream the value already has
 * when one serves, and a new one only when none does): the stream a split
 * tests becomes part of
 * the value, prints with it and is read wherever the value goes.
 *
 * 1. Over the streams E reads (split_over_read_streams): the first
 *    candidate E & `{ always o[t]:T = c }:tau`, o an output E reads and c
 *    one of 0, 1, T's own split of 1 and the constants of type T that E
 *    names, that the algebra's zero tests show strictly between 0 and E.
 *    `{ always o1[t]:sbf != 0 }:tau` is split into its programs that write 1
 *    on o1 (`= 0` gives 0, `= 1` a proper part). Candidate order and bound:
 *    there.
 * 2. Otherwise (E fixes every output it reads, as `{ always o1[t]:sbf = 0
 *    }:tau` or `{ always o1[t]:bv[1] = i1[t]:bv[1] }:tau`, or reads none,
 *    as 1, or a test was undecided): `E & G` with the guard G =
 *    split_guard(E), `{ always o__split<n>[t]:tau = 0 }:tau`, whose output
 *    o__split<n> no literal of E reads. This one always exists, so the
 *    algebra stays atomless: over the fixed universe of every input and
 *    output stream 0 < E & G < E for every nonzero E. Of a zero E it is 0.
 *
 * The split is an element like any other: of two input-free literals the
 * intersection is the literal of their conjunction (operator&), otherwise
 * the term `E & D` (1.) or `E & G` (2.). The splitter type does not change it (every split
 * here is proper; none is larger or smaller in a sense the solver reads).
 * An update the run carries is split as the element it is, unmarked: the
 * split is no update. A trace-level split of the main formula (tau_splitter
 * of splitter.h) is not used: a formula strictly below S can have the
 * same programs as S or none, and the main of an expression is no
 * specification of its set.
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> splitter(const tau_ba<BAs...>& fm, splitter_type) {
	const tau_ba_detail::own_question_scope<
		typename tau_ba<BAs...>::node> own_question;
	const tau_constant_traces_scope traces;
	result<tau_ba<BAs...>> r;
	const tau_ba<BAs...> e = fm.run_update ? tau_ba<BAs...>(fm, false) : fm;
	// a part over the streams e reads, when one is proper (parsimony:
	// no new stream enters the value); of a zero or undecided e, none is
	// looked for
	if (auto z = e.is_zero(); z.has_value() && !z.value())
		if (auto part = tau_ba_detail::split_over_read_streams<BAs...>(e))
			return r.with_value(std::move(*part));
	return r.with_value(e & tau_ba_detail::split_guard<BAs...>(e));
}

/// The splitter of the top element: the split of `T` (splitter()), the
/// guard over `o__split1` alone.
template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_splitter_one() {
	const tau_constant_traces_scope traces;
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	return tau_ba<BAs...>(temporal_split_guard_avoiding<node>({ tau::_T() }));
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> is_tau_closed(const tau_ba<BAs...>& fm) {
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	const tau_ba_detail::own_question_scope<node> own_question;
	using tau = tree<node>;
	result<bool> r;
	// The parser decides this with the hooks off, but an indexed
	// recurrence g[n] := g[n-1] only reaches its base case when the hooks
	// fold the offset n-1 of each step; unfolded, it rewrites forever.
	use_hooks_guard<node> hooks_on(true);
	TAU_TRY(tref simp_fm, apply_defs_to_spec<node>(fm.nso_rr));
	if (tau::get(simp_fm).find_top(is<node, tau::ref>))
		return r.with_value(false);
	TAU_TRY(bool open_inside, has_open_tau_fm_in_constant<node>(simp_fm));
	if (open_inside) return r.with_value(false);
	const trefs& vars = get_free_vars<node>(simp_fm);
	for (tref v : vars) {
		const tau& t = tau::get(v);
		if (!(t.child_is(tau::io_var)
			|| t.child_is(tau::uconst_name)))
				return r.with_value(false);
	}
	return r.with_value(true);
}

namespace tau_ba_detail {

// Whether the specification @p written, as it was typed (tau_spec::
// as_written), reads at a relative step other than t (`x[t-k]`, `x[t+k]`):
// a stream or a call in its main formula, or a stream in a definition
// when that formula calls one. What tau_ba::written_relative marks.
template <NodeType node>
bool written_reads_relative(tref written) {
	using tau = tree<node>;
	if (!written) return false;
	auto relative = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::shift) || t.is(tau::fwd_shift);
	};
	bool calls = false;
	for (tref m : tau::get(written).select_top(is<node, tau::main>)) {
		if (tau::get(m).find_top(relative)) return true;
		if (tau::get(m).find_top(is<node, tau::ref>)) calls = true;
	}
	if (calls)
		for (tref v : tau::get(written).select_all(is<node, tau::io_var>))
			if (tau::get(v).find_top(relative)) return true;
	return false;
}

// The value the closed term @p t over tau constants denotes, its operators
// read as the operations of type tau (tau_ba::operator~, &, |, +): the
// set expression, not the formula the connectives of formulas would give.
// An error when @p t is no such term. A leaf that type inference left
// untyped is a tau constant, read from its source; `1` and `0` are the
// literals T and F. @p leaf, when given, maps each constant leaf first
// (normalize_tau maps each literal to its normal form).
template <typename... BAs>
requires BAsPack<BAs...>
static result<tau_ba<BAs...>> value_of_term(tref t,
	const std::type_identity_t<std::function<
		result<tau_ba<BAs...>>(const tau_ba<BAs...>&)>>& leaf,
	subtree_unordered_map<typename tau_ba<BAs...>::node, tref>* normalized)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<tau_ba<BAs...>> r;
	auto refuse = [&](tref at) {
		return r.with_error(code::type_error,
			"A term of type tau is a Boolean combination of closed tau "
			"constants; found " + truncate_for_message(
				tau::get(at).to_str()));
	};
	auto mapped = [&](const tau_ba<BAs...>& e) -> result<tau_ba<BAs...>> {
		if (leaf) return leaf(e);
		return result<tau_ba<BAs...>>{}.with_value(e);
	};
	const auto& n = tau::get(t);
	if (!n.is(tau::bf) || !n.has_child()) return refuse(t);
	const auto& c = n[0];
	if (c.is(tau::bf_t)) return mapped(tau_ba<BAs...>(tau::_T()));
	if (c.is(tau::bf_f)) return mapped(tau_ba<BAs...>(tau::_F()));
	if (c.is_ba_constant()) {
		const size_t ty = c.get_ba_type();
		if (c.data() == 0 && c.has_child()
			&& c.first_tree().is(tau::source)
			&& (!ty || is_untyped<node>(ty) || is_tau_type<node>(ty)))
		{
			TAU_TRY(auto parsed, parse_tau<BAs...>(
				c.first_tree().get_string()));
			auto* e = std::get_if<tau_ba<BAs...>>(&parsed.first);
			if (!e) return refuse(t);
			return mapped(*e);
		}
		if (!is_tau_type<node>(ty)) return refuse(t);
		auto cst = c.get_ba_constant();
		auto* e = std::get_if<tau_ba<BAs...>>(&cst);
		if (!e) return refuse(t);
		return mapped(*e);
	}
	// A value of a preceding step can be a whole operand of this one.
	if (normalized) {
		t = tau::trim_right_sibling(t);
		if (auto it = normalized->find(t); it != normalized->end())
			return r.with_value(tau_ba<BAs...>(rewriter::rules{}, it->second, t));
	}
	auto operand = [&](size_t i) {
		return value_of_term<BAs...>(c.child(i), leaf, normalized);
	};
	if (c.is(tau::bf_neg)) {
		TAU_TRY(auto a, operand(0));
		return r.with_value(~a);
	}
	if (!c.is(tau::bf_and) && !c.is(tau::bf_or) && !c.is(tau::bf_xor))
		return refuse(t);
	// tau_ba is not assignable (const members): accumulate by emplace
	std::optional<tau_ba<BAs...>> acc;
	{
		TAU_TRY(auto first, operand(0));
		acc.emplace(std::move(first));
	}
	for (size_t i = 1; i < c.children_size(); ++i) {
		TAU_TRY(auto next, operand(i));
		if (c.is(tau::bf_and)) acc.emplace(*acc & next);
		else if (c.is(tau::bf_or)) acc.emplace(*acc | next);
		else acc.emplace(*acc + next);
	}
	if (normalized && element_term_tree(*acc) == t && !acc->run_update
		&& !acc->written_relative && acc->nso_rr.rec_relations.empty()
		&& !bdd_node_table_exhausted)
		normalized->emplace(t, element_main(*acc));
	return r.with_value(std::move(*acc));
}

// Whether the body @p b of a statement is compared with others: it holds no
// temporal operator and no call. Its time constraints are read as truth values
// (constraints_as_values).
template <NodeType node>
static bool is_plain_body(tref b) {
	using tau = tree<node>;
	return !tau::get(b).find_top([](tref n) {
		const auto& t = tau::get(n);
		return is_temporal_quantifier<node>(n) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically) || t.is(tau::ref)
			|| (t.is(tau::constraint) && t[0].children_size() != 2);
	});
}

// The body @p b with each time constraint as a truth value, `v = 0` for a
// variable of its own: one for `[t < n]` however it is written, `[t >= n]` as
// its negation, and one for `[t = n]`. An implication that holds for all their
// values holds at every step.
template <NodeType node>
static tref constraints_as_values(tref b) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref w : tau::get(b).select_top(is_child<node, tau::constraint>)) {
		tref c = tau::get(w)[0].get();
		const auto& op = tau::get(c)[0];
		const int_t n = get_payload_int<node>(
			op[0].is(tau::num) ? op[0] : op[1]);
		// no step after the last one a time point has
		if (n == std::numeric_limits<int_t>::max()) continue;
		const bool before = zero_constraint_holds<node>(c, n - 1),
			at = zero_constraint_holds<node>(c, n),
			after = zero_constraint_holds<node>(c, n + 1);
		// one step or all but one, else the steps before n or up to n
		const std::string name = before == after
			? "_step" + std::to_string(n)
			: "_before" + std::to_string(n + (before == at ? 1 : 0));
		tref v = tau::build_bf_eq_0(tau::build_bf_variable(name,
			get_ba_type_id<node>(tau_type<node>())));
		values.emplace(w, (before == after ? at : before) ? v
			: tau::build_wff_neg(v));
	}
	return values.empty() ? b : rewriter::replace<node>(b, values);
}

// The body @p b with the time constraints that say the same at every step from
// @p from on as truth values.
template <NodeType node>
static tref constraints_from_step(tref b, int_t from) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref w : tau::get(b).select_top(is_child<node, tau::constraint>)) {
		tref c = tau::get(w)[0].get();
		const auto& op = tau::get(c)[0];
		const int_t n = get_payload_int<node>(
			op[0].is(tau::num) ? op[0] : op[1]);
		// a constraint changes its value next to its number only
		if (n > from) continue;
		const bool at = zero_constraint_holds<node>(c, from);
		if (at == zero_constraint_holds<node>(c, from + 1))
			values.emplace(w, at ? tau::_T() : tau::_F());
	}
	return values.empty() ? b : rewriter::replace<node>(b, values);
}

// Whether `G p` is below `G q` for the plain bodies @p p and @p q, where q at a
// step follows from p at several. A constant writes a rule that reads k steps
// ahead k steps later, `[t < k] || ...`, each rule by its own k, so one rule
// and its parts are asked at different steps. The conjuncts of q are asked one
// by one, each beside the conjuncts of p it shares a stream with, also through
// others: at a step s from which the guards of both are over, q at s - m follows
// from p at the steps up to s.
template <NodeType node>
static bool is_always_below_over_steps(tref p, tref q, bool& undecided) {
	using tau = tree<node>;
	constexpr int_t most = 4; // steps, each a copy of p
	auto streams = [](tref c) {
		std::set<std::string> names;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			names.insert(get_var_name<node>(v));
		return names;
	};
	// the steps before the first one at which c asks anything
	auto silent = [](tref c) {
		int_t k = 0;
		while (k <= most && zero_at<node>(c, k).kind == zero_value::t_v) ++k;
		return k;
	};
	struct rule { tref fm; std::set<std::string> names; int_t silent, ahead; };
	auto rule_of = [&](tref c) -> rule {
		return { c, streams(c), silent(c), max_forward_offset<node>(c) }; };
	std::vector<rule> rules;
	for (tref c : get_cnf_wff_clauses<node>(p)) rules.push_back(rule_of(c));
	for (tref c : get_cnf_wff_clauses<node>(q)) {
		rule asked = rule_of(c);
		std::vector<bool> beside(rules.size(), false);
		int_t m = 0, ahead = asked.ahead;
		for (bool more = true; more;) {
			more = false;
			for (size_t i = 0; i < rules.size(); ++i) {
				if (beside[i] || std::ranges::none_of(rules[i].names,
					[&](const std::string& s) {
						return asked.names.contains(s); })) continue;
				beside[i] = more = true;
				asked.names.insert(rules[i].names.begin(),
					rules[i].names.end());
				m = std::max(m, rules[i].silent);
				ahead = std::max(ahead, rules[i].ahead);
			}
		}
		const int_t last = m + asked.silent;
		if (last > most) return false;
		use_hooks_guard<node> hooks_on(true);
		auto at = [&](tref f, int_t back) {
			return constraints_as_values<node>(constraints_from_step<node>(
				delay_part<node>(f, back + ahead), last + ahead)); };
		tref from = tau::_T();
		for (size_t i = 0; i < rules.size(); ++i) if (beside[i])
			for (int_t j = 0; j <= last; ++j)
				from = tau::build_wff_and(from, at(rules[i].fm, j));
		auto implied = is_nso_impl<node>(from, at(c, m));
		if (!implied.has_value()) return undecided = true, false;
		if (!implied.value()) return false;
	}
	return true;
}

// Whether every infinite trace of the formula @p x is one of @p y, whatever was
// before step 0, as their shape shows it: `G p` is below `G q` and `F q`, and
// `F p` below `F q`, where p implies q (plain bodies, is_plain_body); a union
// is below what its sides are, an intersection what one of its sides is, and
// the other way for y. Any other statement is below itself. False says
// nothing.
struct statement_comparison {
	bool undecided = false; // an implication was not decided
	size_t steps = 256; // left for this pair: distributing can double them
};
template <NodeType node>
static bool is_statement_below(tref x, tref y, statement_comparison& state) {
	using tau = tree<node>;
	if (tau::subtree_equals(x, y)) return true;
	if (!state.steps || !--state.steps) return false;
	auto below = [&state](tref a, tref b) {
		return is_statement_below<node>(a, b, state); };
	auto is = [](tref s, const auto& op) { return tau::get(s).child_is(op); };
	auto body = [](tref s) { return tau::get(s)[0].first(); };
	// statements are put together as they are, the implications decided
	// with the hooks
	auto always = [](tref a) {
		use_hooks_guard<node> hooks_off(false);
		return tau::build_wff_always(a); };
	auto sometimes = [](tref a) {
		use_hooks_guard<node> hooks_off(false);
		return tau::build_wff_sometimes(a); };
	// A formula without a temporal operator is asked at every step, a union
	// as one: `a || b` is `G (a || b)` and not `G a || G b`. So a side of a
	// union with a temporal one beside it is compared only as it is.
	auto bare = [](tref s) {
		return !tau::get(s).find_top(is_temporal_quantifier<node>); };
	if (bare(x)) return below(always(x), y);
	if (bare(y)) return below(x, always(y));
	if (is(x, tau::wff_or)) return std::ranges::all_of(
		get_dnf_wff_clauses<node>(x),
		[&](tref a) { return !bare(a) && below(a, y); });
	if (is(y, tau::wff_and)) return std::ranges::all_of(
		get_cnf_wff_clauses<node>(y),
		[&](tref b) { return below(x, b); });
	auto join = [](tref a, tref b, bool all) {
		use_hooks_guard<node> hooks_off(false);
		return !a ? b : all ? tau::build_wff_and(a, b)
			: tau::build_wff_or(a, b); };
	// first a side that fits as it is: distributing doubles the steps
	const trefs xs = get_cnf_wff_clauses<node>(x);
	const trefs ys = get_dnf_wff_clauses<node>(y);
	auto is_or = [&](tref s) { return is(s, tau::wff_or); };
	auto is_and = [&](tref s) { return is(s, tau::wff_and); };
	const bool intersections = std::ranges::any_of(ys, is_and);
	if (!std::ranges::any_of(xs, is_or)) {
		if (intersections && std::ranges::any_of(ys,
			[&](tref b) { return below(x, b); })) return true;
	} else if (!intersections && xs.size() > 1 && std::ranges::any_of(xs,
		[&](tref a) { return is_or(a) && below(a, y); })) return true;
	// `(a || b) && s` is `(a && s) || (b && s)` on the left, and `(a && b) ||
	// s` is `(a || s) && (b || s)` on the right, as the normal form writes them
	for (const bool all : { true, false }) {
		const trefs& of = all ? xs : ys;
		auto it = std::ranges::find_if(of, [&](tref s) {
			return all ? is_or(s) : is_and(s); });
		if (it == of.end()) continue;
		tref rest = nullptr;
		for (tref s : of) if (s != *it) rest = join(rest, s, all);
		return std::ranges::all_of(all ? get_dnf_wff_clauses<node>(*it)
			: get_cnf_wff_clauses<node>(*it), [&](tref s) {
				return all ? !bare(s) && below(join(rest, s, true), y)
					: below(x, join(rest, s, false)); });
	}
	// The statements x is the intersection of and y the union of, with the
	// plain bodies of `G` in x as one and those of `F` in y: `G a && G b` is
	// `G (a && b)`, `F a || F b` is `F (a || b)`.
	auto global = [&](tref s) { return is(s, tau::wff_always) || bare(s); };
	auto global_body = [&](tref s) {
		return is(s, tau::wff_always) ? body(s) : s; };
	trefs left, right;
	tref p = nullptr, q = nullptr;
	for (tref a : xs) {
		if (!global(a)) left.push_back(a);
		else for (tref c : get_cnf_wff_clauses<node>(global_body(a))) {
			if (!is_plain_body<node>(c)) left.push_back(always(c));
			else p = join(p, c, true);
		}
	}
	for (tref b : ys) {
		if (!is(b, tau::wff_sometimes)) right.push_back(b);
		else for (tref c : get_dnf_wff_clauses<node>(body(b))) {
			if (!is_plain_body<node>(c)) right.push_back(sometimes(c));
			else q = join(q, c, false);
		}
	}
	if (p) left.push_back(always(p));
	if (q) right.push_back(sometimes(q));
	auto one_below = [&](tref a, tref b) {
		if (tau::subtree_equals(a, b)) return true;
		if (global(b)) {
			// `G (c && d)` with a conjunct that is not compared
			const trefs cs = get_cnf_wff_clauses<node>(global_body(b));
			if (cs.size() > 1 && !is_plain_body<node>(global_body(b)))
				return std::ranges::all_of(cs, [&](tref c) {
					return below(x, always(c)); });
			if (!global(a)) return false;
		} else if (!is(b, tau::wff_sometimes)) return false;
		if (!global(a) && !is(a, tau::wff_sometimes)) return false;
		tref from = global(a) ? global_body(a) : body(a);
		tref to = global(b) ? global_body(b) : body(b);
		if (!is_plain_body<node>(from) || !is_plain_body<node>(to))
			return false;
		auto implied = is_nso_impl<node>(constraints_as_values<node>(from),
			constraints_as_values<node>(to));
		if (!implied.has_value()) return state.undecided = true, false;
		if (implied.value() || !global(a) || !global(b)) return bool(implied.value());
		// the same rule can be written at another step
		auto constrained = [](tref f) { return tau::get(f).find_top(
			tau_lang::is<node, tau::constraint>) != nullptr; };
		return (constrained(from) || constrained(to))
			&& is_always_below_over_steps<node>(from, to, state.undecided);
	};
	return std::ranges::any_of(left, [&](tref a) {
		return std::ranges::any_of(right, [&](tref b) {
			return one_below(a, b); }); });
}

// Whether @p x is below @p y, as is_statement_below, for unions and
// intersections of statements: each statement is a letter, and x is below y when
// that follows from which letter of x is below which letter of y. Distributing
// asks for every case of the unions of x against every alternative of y, 64 for
// three unions of two against their eight intersections; here each pair of
// letters is asked once, 36 of them. What takes two statements of x together to
// give one of y is left to is_statement_below.
template <NodeType node>
static bool is_combination_below(tref x, tref y, statement_comparison& state) {
	using tau = tree<node>;
	constexpr size_t most = 12; // letters of a side
	data_bdd bdd{ size_t{1} << 14 };
	trefs letters;
	std::set<size_t> used; // the letters of the side read
	bool combined = false, bare = false;
	auto read = [&](auto& self, tref f) -> data_bdd::id {
		const auto& t = tau::get(f);
		if (t.child_is(tau::wff_parenthesis)) return self(self, t[0].first());
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			combined = true;
			const bool all = t.child_is(tau::wff_and);
			const auto a = self(self, t[0].first());
			const auto b = self(self, t[0].second());
			return all ? bdd.conj(a, b) : bdd.disj(a, b);
		}
		// asked at every step as a whole, or beside others not so
		bare = bare || !t.find_top(is_temporal_quantifier<node>);
		size_t i = 0;
		while (i < letters.size() && !tau::subtree_equals(letters[i], f)) ++i;
		if (i == letters.size()) letters.push_back(f);
		used.insert(i);
		return bdd.var((uint32_t)i);
	};
	const auto a = read(read, x);
	const auto of_x = std::exchange(used, {});
	const auto b = read(read, y);
	auto open = bdd.conj(a, bdd.neg(b));
	if (!combined || bare || bdd.full) return false;
	if (open == data_bdd::F) return true;
	if (of_x.size() > most || used.size() > most) return false;
	// both sides grow with their letters, so these relations are enough
	for (size_t i : of_x)
		for (size_t j : used) {
			if (i == j || open == data_bdd::F) continue;
			statement_comparison one{ .steps = 4 };
			if (is_statement_below<node>(letters[i], letters[j], one))
				open = bdd.conj(open, bdd.disj(
					bdd.neg(bdd.var((uint32_t)i)),
					bdd.var((uint32_t)j)));
			state.undecided = state.undecided || one.undecided;
		}
	return !bdd.full && open == data_bdd::F;
}

// Whether every infinite trace that meets each specification of @p meet meets
// @p b, whatever was before step 0, as the shape of their statements shows it
// (is_statement_below). A normal form writes `G a && G b` as `G (a && b)`,
// and `!(G a)` beside that is not F where b holds a past operator. A definition
// can change, and a value of type tau quoted in one is not decided here. False
// says nothing; @p undecided is set when an implication was not decided.
template <NodeType node>
static bool is_meet_below(const trefs& meet, tref b, bool* undecided) {
	using tau = tree<node>;
	using memo_t = subtree_unordered_map<node, bool>;
	static memo_t& memo = tau::template create_cache<memo_t>();
	if (ltl_finite_reading()) return false;
	auto unread = [](tref fm) {
		return reads_definitions<node>(fm)
			|| tau::get(fm).find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is_ba_constant()
					&& is_spec_type<node>(t.get_ba_type()); });
	};
	if (unread(b) || std::ranges::any_of(meet, unread)) return false;
	tref x = nullptr, pair = nullptr;
	{
		use_hooks_guard<node> hooks_off(false);
		for (tref m : meet) x = x ? tau::build_wff_and(x, m) : m;
		pair = tau::build_wff_imply(x, b);
	}
	if (auto it = memo.find(pair); it != memo.end()) return it->second;
	statement_comparison state;
	const bool below = is_combination_below<node>(x, b, state)
		|| is_statement_below<node>(x, b, state);
	if (below || !state.undecided) memo.insert_or_assign(pair, below);
	else if (undecided) *undecided = true;
	return below;
}

// Formulas as functions of their statements, one letter for each text: `G (a &&
// b)` is `G a && G b`, `F (a || b)` is `F a || F b`, and what has no temporal
// operator is asked at every step. A union with such a side is one letter: it is
// asked at every step as a whole.
template <NodeType node>
struct statement_letters {
	using tau = tree<node>;
	data_bdd bdd{ size_t{1} << 14 };
	subtree_unordered_map<node, uint32_t> letters;

	data_bdd::id letter(tref s) {
		return bdd.var(letters.emplace(s, (uint32_t)letters.size())
			.first->second);
	}
	static bool bare(tref f) {
		return !tau::get(f).find_top(is_temporal_quantifier<node>); }

	data_bdd::id read(tref f) {
		if (tau::get(f).child_is(tau::wff_parenthesis))
			return read(tau::get(f)[0].first());
		auto p = data_bdd::T;
		for (tref c : get_cnf_wff_clauses<node>(f))
			p = bdd.conj(p, bare(c) ? at_every_step(c)
				: tau::get(c).child_is(tau::wff_parenthesis)
					? read(c) : statement(c));
		return p;
	}

private:
	data_bdd::id at_every_step(tref body) {
		use_hooks_guard<node> hooks_off(false);
		auto p = data_bdd::T;
		for (tref c : get_cnf_wff_clauses<node>(body))
			p = bdd.conj(p, letter(tau::build_wff_always(c)));
		return p;
	}
	data_bdd::id statement(tref f) {
		const auto& t = tau::get(f);
		if (t.child_is(tau::wff_parenthesis))
			return statement(t[0].first());
		if (t.child_is(tau::wff_always))
			return at_every_step(t[0].first());
		if (t.child_is(tau::wff_sometimes)) {
			use_hooks_guard<node> hooks_off(false);
			auto p = data_bdd::F;
			for (tref d : get_dnf_wff_clauses<node>(t[0].first()))
				p = bdd.disj(p, letter(tau::build_wff_sometimes(d)));
			return p;
		}
		const bool all = t.child_is(tau::wff_and);
		if (!all && !t.child_is(tau::wff_or)) return letter(f);
		const trefs of = all ? get_cnf_wff_clauses<node>(f)
			: get_dnf_wff_clauses<node>(f);
		if (std::ranges::any_of(of, bare)) return letter(f);
		auto p = all ? data_bdd::T : data_bdd::F;
		for (tref c : of) p = all ? bdd.conj(p, statement(c))
			: bdd.disj(p, statement(c));
		return p;
	}
};

// The formula a literal is compared by over infinite traces, none for one with
// definitions. @p open when it reads a value before step 0 that decides what
// it asks there.
struct literal_statement { tref fm = nullptr; bool open = false; };

template <typename... BAs>
static literal_statement statement_of_literal(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	tref m = element_main(x);
	if (!m || is_expression(x) || !x.nso_rr.rec_relations.empty()
		|| ltl_finite_reading() || reads_definitions<node>(m)) return {};
	return { m, !start_at_step_zero<node>(m).has_value() };
}

// The statements over infinite traces a literal is the intersection of, as `{ A
// && B }` is `{ A } & { B }`: as its formula writes them, or for a comparison
// (@p join_always), as `G (a && b)` is `G a && G b`, one `always` of all the
// plain conjuncts of its `always` statements (is_plain_body), an `always` of
// each other conjunct, as one with a temporal operator, and each other
// statement. None when it is read as it is.
template <typename... BAs>
static trefs statements_of_literal(const tau_ba<BAs...>& x, bool join_always) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	tref m = element_main(x);
	if (!m || is_expression(x) || !x.nso_rr.rec_relations.empty()
		|| ltl_finite_reading() || reads_definitions<node>(m)) return {};
	use_hooks_guard<node> hooks_off(false);
	trefs statements;
	tref always = nullptr;
	for (tref c : get_cnf_wff_clauses<node>(m)) {
		const bool globally = tau::get(c).child_is(tau::wff_always);
		if (!join_always || (!globally
			&& tau::get(c).find_top(is_temporal_quantifier<node>)))
		{
			statements.push_back(c);
			continue;
		}
		for (tref b : get_cnf_wff_clauses<node>(globally
			? tau::get(c)[0].first() : c))
		{
			if (!is_plain_body<node>(b))
				statements.push_back(tau::build_wff_always(b));
			else always = always ? tau::build_wff_and(always, b) : b;
		}
	}
	if (always) statements.push_back(tau::build_wff_always(always));
	return statements;
}

// The function a term of type tau is of its literals, atom i the i-th
// literal met from the left, and how often it writes a literal. A subterm
// is read once, however often the term holds it: the operations share
// their operands, and written out a term can be far longer than it is.
//
// Two literals whose statements have equivalent bodies are one: they ask the
// same at every step, whatever was before step 0. Where one body implies the
// other, the one literal is below the other (@p related). This saves a game
// over both and has to say what that game would: a literal is one set of
// programs however it is written, so "below" may be said only where every
// trace of the one is a trace of the other, whatever the past
// (is_statement_below). It is asked only where one of them reads a value
// before step 0 (literal_statement::open), whose first steps are written out
// for the game, once per literal.
//
// Which literals can hold together is one question (@p empty). A program outside
// a literal has a trace outside it, and that trace meets every literal the
// program is in. So a choice of literals is impossible when the meet of those that
// hold lies below one that fails, and with the statements as independent letters
// for no other reason, `!(always a)` being a letter of its own. What else makes a
// set of programs empty is the game's to find.
//
// The letters are the texts of the statements. What one says of another is asked
// with @p by_meaning, and only where a value before step 0 is read, as above.
//
// A literal of several statements is read as the intersection of them when
// @p apart is set: a term neither 0 nor 1 can be shorter so. A term is read so
// when one literal holds several and one reads a value before step 0
// (@p several, @p open).
template <typename... BAs>
struct term_function {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	struct part { data_bdd::id f; size_t occurrences; };

	boolean_shortener s;
	trefs literals; // atom -> the `bf` of its constant
	std::vector<literal_statement> statements; // of the literals
	subtree_unordered_map<node, part> parts;
	bool unread = false; // the term holds something else
	bool undecided = false; // whether a statement implies another
	// what holds of the literals: the meet of `held` lies below `above`
	struct relation { std::vector<uint32_t> held; uint32_t above; };
	std::vector<relation> related;
	bool apart = false, several = false, open = false, by_meaning = true;
	statement_letters<node> shared;
	std::vector<data_bdd::id> by_statements; // of the literals, in `shared`
	std::vector<std::set<std::string>> names; // the streams of the literals

	part literal(tref t, const std::optional<tau_ba<BAs...>>& e) {
		const trefs of = e ? statements_of_literal(*e) : trefs{};
		if (of.size() > 1) several = true, open = open
			|| !start_at_step_zero<node>(element_main(*e)).has_value();
		if (!apart || of.size() < 2) return atom(t, e);
		part p{ data_bdd::T, 0 };
		for (tref m : of) {
			const part q = read(element_term(
				tau_ba<BAs...>(tau::geth(m))));
			p.f = s.bdd.conj(p.f, q.f);
			p.occurrences += q.occurrences;
		}
		return p;
	}

	part atom(tref t, const std::optional<tau_ba<BAs...>>& e) {
		const auto a = e ? statement_of_literal(*e) : literal_statement{};
		open = open || a.open;
		std::vector<std::pair<size_t, size_t>> pairs;
		const size_t n = literals.size();
		if (a.fm && by_meaning) for (size_t i = 0; i < n; ++i) {
			const auto& b = statements[i];
			if (!b.fm || !(a.open || b.open)) continue;
			statement_comparison above, under;
			const bool up = is_combination_below<node>(b.fm, a.fm, above)
				|| is_statement_below<node>(b.fm, a.fm, above);
			const bool down = is_combination_below<node>(a.fm, b.fm, under)
				|| is_statement_below<node>(a.fm, b.fm, under);
			undecided = undecided || above.undecided || under.undecided;
			if (up && down) return { s.bdd.var((uint32_t)i), 1 };
			if (up) pairs.emplace_back(i, n);
			if (down) pairs.emplace_back(n, i);
		}
		statements.push_back(a);
		literals.push_back(t);
		for (const auto& [x, y] : pairs)
			related.push_back({ { static_cast<uint32_t>(x) },
				static_cast<uint32_t>(y) });
		return { s.bdd.var((uint32_t)n), 1 };
	}

	// Follow a path to true, taking a direct edge to true first.
	static bool take_high(const data_bdd::nd& x) {
		return x.lo != data_bdd::T && x.hi != data_bdd::F;
	}

	// Whether no program makes @p f true, a function of the literals, as far as
	// their statements show it. Each round takes a choice of literals that f allows
	// and learns why it is impossible; true when none is left. The bounds cost no
	// answer that the game has: it decides what is left.
	bool empty(data_bdd::id f) {
		if (f <= data_bdd::T) return f == data_bdd::F;
		// a table of its own, since what is learned is no part of the term
		data_bdd table{ size_t{1} << 18 };
		std::unordered_map<data_bdd::id, data_bdd::id> copies;
		auto copy = [&](auto& self, data_bdd::id n) -> data_bdd::id {
			if (n <= data_bdd::T) return n;
			if (auto it = copies.find(n); it != copies.end())
				return it->second;
			const auto x = s.bdd.nodes[n];
			const auto lo = self(self, x.lo), hi = self(self, x.hi);
			return copies[n] = table.mk(x.var, lo, hi);
		};
		auto left = copy(copy, f);
		auto learn = [&](const relation& r) {
			auto c = table.var(r.above);
			for (uint32_t x : r.held)
				c = table.disj(c, table.neg(table.var(x)));
			left = table.conj(left, c);
		};
		for (const relation& r : related) learn(r);
		size_t rounds = 256 + 16 * literals.size();
		while (!table.full && left != data_bdd::F) {
			poll_limits();
			if (!rounds--) return false;
			std::vector<uint32_t> held, failed;
			for (auto n = left; n != data_bdd::T; ) {
				const auto x = table.nodes[n];
				const bool holds = take_high(x);
				(holds ? held : failed).push_back(x.var);
				n = holds ? x.hi : x.lo;
			}
			auto r = impossible(held, failed);
			if (!r) return false;
			learn(*r);
			related.push_back(std::move(*r));
		}
		return !table.full;
	}

	// Why no program is in all the literals @p held and in none of @p failed;
	// nullopt when it is not seen. By the texts of their statements first, and
	// then no literal of the reason can be left out.
	std::optional<relation> impossible(const std::vector<uint32_t>& held,
		const std::vector<uint32_t>& failed)
	{
		for (size_t i = by_statements.size(); i < literals.size(); ++i) {
			tref fm = formula_of(i);
			by_statements.push_back(fm ? shared.read(fm)
				: shared.letter(literals[i]));
			names.push_back(fm ? names_in(fm) : std::set<std::string>{});
		}
		auto& bdd = shared.bdd;
		auto meet = data_bdd::id{ data_bdd::T };
		for (uint32_t x : held) meet = bdd.conj(meet, by_statements[x]);
		// the literal that completes the reason belongs to it, and what comes
		// after that one does not
		auto reason = [&](data_bdd::id outside) {
			std::vector<uint32_t> needed;
			for (size_t last = held.size(); outside != data_bdd::F && last; ) {
				size_t i = 0;
				for (auto p = outside; p != data_bdd::F && i < last; ++i)
					p = bdd.conj(p, by_statements[held[i]]);
				last = i - 1;
				needed.push_back(held[last]);
				outside = bdd.conj(outside, by_statements[held[last]]);
			}
			return needed;
		};
		std::optional<relation> seen;
		for (uint32_t above : failed) {
			const auto outside = bdd.neg(by_statements[above]);
			if (bdd.conj(meet, outside) != data_bdd::F) continue;
			seen = relation{ reason(outside), above };
			break;
		}
		// a full table says F of everything
		if (bdd.full) return std::nullopt;
		if (seen || !open || !by_meaning) return seen;
		for (uint32_t above : failed) {
			tref fm = formula_of(above);
			// one literal below another is known since they were read
			auto of = fm ? beside(held, above) : std::vector<uint32_t>{};
			if (of.size() < 2 || !meets_left) continue;
			--meets_left;
			trefs all;
			for (uint32_t x : of) all.push_back(formula_of(x));
			if (is_meet_below<node>(all, fm, &undecided))
				return relation{ std::move(of), above };
		}
		return std::nullopt;
	}
	size_t meets_left = 16; // to ask by their meaning

	// The literals of @p held that share a stream with the literal @p above, or
	// with one that does. The others have a part in it only where they contradict
	// each other, which is left to the game.
	std::vector<uint32_t> beside(std::vector<uint32_t> held, uint32_t above) const {
		std::set<std::string> known = names[above];
		std::vector<uint32_t> with;
		for (bool more = true; more; ) {
			more = false;
			for (auto it = held.begin(); it != held.end(); ) {
				const auto& own = names[*it];
				if (std::ranges::none_of(own, [&](const std::string& n) {
					return known.contains(n); })) { ++it; continue; }
				known.insert(own.begin(), own.end());
				with.push_back(*it);
				it = held.erase(it);
				more = true;
			}
		}
		return with;
	}

	// The streams and uninterpreted constants of @p fm; one that has none shares
	// the empty name with the others like it.
	static std::set<std::string> names_in(tref fm) {
		std::set<std::string> names;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
			names.insert(get_var_name<node>(v));
		for (tref u : tau::get(fm).select_top(is_uconst<node>))
			names.insert(tau::get(u).to_str());
		if (names.empty()) names.insert("");
		return names;
	}

	// The formula of the @p i-th literal; none for one whose steps count from an
	// update, or that has no statements to read.
	tref formula_of(size_t i) const {
		const auto e = constant_of_term<BAs...>(literals[i]);
		return e && !e->run_update && !e->written_relative
			? statements[i].fm : nullptr;
	}
	part read(tref t) {
		if (unread || s.bdd.full) return { data_bdd::F, 0 };
		if (auto it = parts.find(t); it != parts.end()) return it->second;
		const auto& n = tau::get(t);
		if (!n.is(tau::bf) || !n.has_child())
			return unread = true, part{ data_bdd::F, 0 };
		const auto& c = n[0];
		part p{ data_bdd::F, 0 };
		if (c.is(tau::bf_t)) p.f = data_bdd::T;
		else if (c.is(tau::bf_f)) p.f = data_bdd::F;
		else if (c.is_ba_constant()) {
			// a constant that is an expression is what it holds
			auto e = constant_of_term<BAs...>(t);
			if (e && is_expression(*e)) p = read(element_term_tree(*e));
			else p = literal(t, e);
		} else if (c.is(tau::bf_neg)) {
			p = read(c.first());
			p.f = s.bdd.neg(p.f);
		} else if (c.is(tau::bf_and) || c.is(tau::bf_or)
			|| c.is(tau::bf_xor))
		{
			p = read(c.first());
			for (size_t i = 1; i < c.children_size(); ++i) {
				const part q = read(c.child(i));
				p.f = c.is(tau::bf_and) ? s.bdd.conj(p.f, q.f)
					: c.is(tau::bf_or) ? s.bdd.disj(p.f, q.f)
					: s.bdd.exor(p.f, q.f);
				// a count past the sizes that matter stays there
				p.occurrences = std::min(size_t{1} << 20,
					p.occurrences + q.occurrences);
			}
		} else return unread = true, p;
		parts.emplace(t, p);
		return p;
	}
	tref term(const boolean_expr& e) const {
		using kind = boolean_expr::kind;
		switch (e.op) {
		case kind::zero: return tau::_0(tau_type_id<node>());
		case kind::one: return tau::_1(tau_type_id<node>());
		case kind::atom: return literals[e.atom];
		case kind::negation: return tau::build_bf_neg(term(e.args[0]));
		case kind::conjunction: return tau::build_bf_and(
			term(e.args[0]), term(e.args[1]));
		case kind::disjunction: return tau::build_bf_or(
			term(e.args[0]), term(e.args[1]));
		}
		return nullptr;
	}
};

// Whether the expression @p key is empty by its form, or has a path to true
// over independent literals. Otherwise nullopt.
//
// The literals of the path are independent when no two share an output
// stream or an uninterpreted constant, and none is empty or holds every
// program. The other literals can share outputs freely.
//
// A value the solver computes in a run is of this kind: each literal
// speaks of a splitter stream or a constant of its own. Compiled, one such
// expression took a hidden stream or a goal per complement and a normal form
// over all of them.
//
// Not seen: a call, a value of type tau quoted inside a literal (it can name
// the constants of another one), `this`, an input read at an earlier step (its
// value before step 0 is one for all literals), and finite traces, which end
// for all literals together.
template <typename... BAs>
std::optional<bool> emptiness_of_independent_literals(tref key) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (ltl_finite_semantics() || ltl_finite_routing()) return std::nullopt;
	term_function<BAs...> fn;
	const auto p = fn.read(key);
	if (fn.unread || fn.s.bdd.full) return std::nullopt;
	// empty by its form, whatever the literals are, given which meets of them
	// lie below another
	if (fn.empty(p.f)) return true;
	if (fn.s.bdd.full) return std::nullopt;
	std::vector<tau_ba<BAs...>> literals;
	std::set<std::string> taken; // the outputs and constants of literals read
	for (auto n = p.f; n != data_bdd::T; ) {
		const auto x = fn.s.bdd.nodes[n];
		n = fn.take_high(x) ? x.hi : x.lo;
		const tref l = fn.literals[x.var];
		auto c = constant_of_term<BAs...>(l);
		if (!c || is_expression(*c) || c->run_update || !c->nso_rr.main
			|| !c->nso_rr.rec_relations.empty()) return std::nullopt;
		const auto& fm = tau::get(c->nso_rr.main->get());
		if (fm.find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::ref) || (t.is_ba_constant()
				&& is_spec_type<node>(t.get_ba_type())); }))
					return std::nullopt;
		std::set<std::string> own;
		for (tref v : fm.select_top(is_child<node, tau::io_var>)) {
			const std::string& name = get_var_name<node>(v);
			const size_t direction = io_var_direction<node>(tau::trim(v));
			if (direction == 2) own.insert(name);
			else if (direction != 1 || name == "this"
				|| (is_io_initial<node>(v)
					? get_io_time_point<node>(v) < 0
					: get_io_var_shift<node>(v) != 0))
						return std::nullopt;
		}
		for (tref u : fm.select_top(is_uconst<node>))
			own.insert("<" + tau::get(u).get_string());
		for (const std::string& name : own)
			if (!taken.insert(name).second) return std::nullopt;
		literals.push_back(std::move(*c));
	}
	for (const auto& c : literals) {
		auto zero = c.is_zero();
		if (!zero.has_value() || zero.value()) return std::nullopt;
		auto one = c.is_one();
		if (!one.has_value() || one.value()) return std::nullopt;
	}
	LOG_DEBUG << "Not empty by its " << literals.size()
		<< " independent literals: " << LOG_FM(key);
	return false;
}

// The term @p t by the laws of Boolean algebras alone, with fewer literals:
// `c & (c & s)'` is `c & s'`, and `c & c' | (c' | c) & c` is `c`; 1 or 0 when
// it is that whatever its literals are. @p t itself when it writes each
// literal once, or none with fewer is found.
//
// The operations of tau_ba keep every operand they are given, so a value
// computed in many steps, as the solver's, is a term that writes a few
// literals hundreds of times. A decision compiles one hidden stream per
// input and complement it finds, so such a value was undecidable in
// practice where the set it denotes is one of its literals. No literal is
// decided here: sets of programs obey these laws whatever the literals are, so
// the result is the same element and is no other value a test calls equal.
// Literals that say the same are one, and of one that is below another the
// term knows it (term_function).
template <typename... BAs>
tref term_with_fewer_literals(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	// the term -> the shorter one, or itself
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& memo_inf = tau::template create_cache<cache_t>();
	static cache_t& memo_fin = tau::template create_cache<cache_t>();
	cache_t& memo = ltl_finite_reading() ? memo_fin : memo_inf;
	if (auto it = memo.find(t); it != memo.end()) return it->second;
	std::optional<term_function<BAs...>> function;
	typename term_function<BAs...>::part p{ data_bdd::F, 0 };
	bool settled = false, undecided = false;
	// p becomes 0 or 1 where it is that for all the sets the literals can be
	auto read = [&](bool by_meaning, bool apart) {
		auto& fn = function.emplace();
		fn.by_meaning = by_meaning, fn.apart = apart;
		p = fn.read(t);
		if (fn.unread || fn.s.bdd.full) return;
		if (fn.empty(p.f)) p.f = data_bdd::F;
		else if (fn.empty(fn.s.bdd.neg(p.f))) p.f = data_bdd::T;
		settled = !fn.s.bdd.full
			&& (p.f == data_bdd::F || p.f == data_bdd::T);
		undecided = undecided || fn.undecided;
	};
	// what the texts settle needs no question about their meaning
	read(false, false);
	if (!settled && function->open) read(true, false);
	if (!settled && function->open && function->several) read(true, true);
	auto& fn = *function;
	tref fewer = t;
	if (!fn.unread && (p.occurrences > fn.literals.size()
		|| p.f == data_bdd::F || p.f == data_bdd::T))
		if (auto e = fn.s.shorter(p.f, p.occurrences)) {
			use_hooks_guard<node> hooks_off(false);
			fewer = fn.term(*e);
		}
	if (settled || !undecided) memo.insert_or_assign(t, fewer);
	if (fewer != t) LOG_DEBUG << "Expression of " << p.occurrences << " literals, "
		<< fn.literals.size() << " of them distinct, written as "
		<< LOG_FM(fewer);
	return fewer;
}

// The expression @p x with the literals of term_with_fewer_literals; nullopt
// when that is its own term. An update the run carries is left as it is: its
// main is read as written (read_with_run).
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_fewer_literals(
	const tau_ba<BAs...>& x)
{
	if (!is_expression(x) || read_with_run(x)) return std::nullopt;
	tref t = element_term_tree(x);
	tref fewer = term_with_fewer_literals<BAs...>(t);
	if (fewer == t) return std::nullopt;
	auto v = value_of_term<BAs...>(fewer);
	if (!v.has_value()) return std::nullopt;
	return tau_ba<BAs...>(v.value(), x.run_update, x.written_relative);
}

// Prints the set expression @p t: each leaf as the constant it is,
// `{ A }:tau`, and the constants 1 and 0 as `{ T }:tau` and `{ F }:tau`, so
// that the text reads back as the same value; never as braces around a
// term of type tau, which is a syntax error.
template <typename... BAs>
static void print_set_term(std::ostream& os, tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (!n.is(tau::bf) || !n.has_child()) { os << n; return; }
	const auto& c = n[0];
	auto binary = [&](const char* op) {
		os << "(";
		for (size_t i = 0; i < c.children_size(); ++i) {
			if (i) os << " " << op << " ";
			print_set_term<BAs...>(os, c.child(i));
		}
		os << ")";
	};
	if (c.is(tau::bf_neg)) {
		print_set_term<BAs...>(os, c.child(0));
		os << "'";
	}
	else if (c.is(tau::bf_and)) binary("&");
	else if (c.is(tau::bf_or)) binary("|");
	else if (c.is(tau::bf_xor)) binary("^");
	else if (c.is(tau::bf_t)) os << "{ T }:tau";
	else if (c.is(tau::bf_f)) os << "{ F }:tau";
	else os << n;
}

// Reads the constant of type tau, or the stream value (@p as_value), whose
// source is @p src, its streams typed by @p types (parse_tau); @p record
// when it is read on its own (own_types_scope).
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	read_tau_constant(const std::string& src, bool as_value,
		const std::map<std::string, size_t>& types, bool record)
{
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	result<typename node::constant_with_type> r;
	using tau = tree<node>;
	using out_t = result<typename node::constant_with_type>;
	auto element = [&](tau_ba<BAs...> e) -> out_t {
		return r.with_value(typename node::constant_with_type{
			std::variant<tau_ba<BAs...>, BAs...>(std::move(e)),
			tau_type<node>() });
	};
	// -, &&& and ||| combine whole specifications: at the top level of a
	// constant's body, a specification, whose value is then the term over
	// the constants of the leaves (`{ A ||| B }:tau` is `{A}:tau |
	// {B}:tau`), and never in a stream value.
	struct semantic_operators_scope {
		bool saved = semantic_operators_allowed;
		explicit semantic_operators_scope(bool allowed) {
			semantic_operators_allowed = allowed;
		}
		~semantic_operators_scope() { semantic_operators_allowed = saved; }
		semantic_operators_scope(const semantic_operators_scope&) = delete;
		semantic_operators_scope& operator=(
			const semantic_operators_scope&) = delete;
	} semantic_operators(!as_value);
	// Braces around a term of type tau are no value: a value `{ A }:tau`
	// is the set of programs of A already. They are a syntax error, which
	// the grammar cannot give (a body may begin with a brace group, as the
	// formula `{ {A}:tau = 0 }` does), so the body is classified here. A
	// stream value may be such a term, without the braces.
	const auto body = classify_brace_body(src);
	if (!as_value && body != brace_body_kind::other)
		return r.with_error(code::parse_error, "{ "
			+ truncate_for_message(src) + " }: "
			+ std::string(tau_term_in_braces_hint));
	if (body == brace_body_kind::open_tau_term)
		return r.with_error(code::type_error, "A value of type tau is a "
			"specification or a term over closed tau constants; "
			+ truncate_for_message(src) + " holds a variable, a stream "
			"or an uninterpreted constant");
	// The bare constant `1` or `0` written as a value of type tau: the
	// literal T or F, which keeps the constant as its term and prints back
	// as it is.
	auto bare_constant = [](tref t) -> std::optional<bool> {
		if (!t || !tau::get(t).is(tau::bf)) return std::nullopt;
		const size_t ty = tau::get(t).get_ba_type();
		if (ty && !is_untyped<node>(ty) && !is_tau_type<node>(ty))
			return std::nullopt;
		if (tau::get(t).child_is(tau::bf_t)) return true;
		if (tau::get(t).child_is(tau::bf_f)) return false;
		return std::nullopt;
	};
	auto is_tau_term = [](tref t) {
		return t && tau::get(t).is(tau::bf)
			&& is_tau_type<node>(tau::get(t).get_ba_type());
	};
	// Why a value written with an operator is no term over tau constants,
	// reported if it is no other value either.
	std::optional<result<tau_ba<BAs...>>> term_failure;
	auto add_term_failure = [&]() {
		if (term_failure) r.merge(std::move(*term_failure));
		term_failure.reset();
	};
	if (as_value && !is_statement(src)) {
		// A stream value written as a term over tau constants is the set
		// expression the operations of type tau give. It is read with the
		// hooks off, which would fold the term into one constant; what
		// reads as no such term is read below.
		std::string_view text = src;
		while (!text.empty() && std::isspace(
			static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
		if (text.ends_with('.')) text.remove_suffix(1);
		tref t = nullptr;
		{
			use_hooks_guard<node> hooks_off(false);
			typename tau::get_options term_opts{
				.parse = { .start = tau::bf } };
			if (auto term = tau::get(std::string(text), term_opts);
				term.has_value()) t = term.value();
		}
		// The bare constant `1` or `0`, with its period or not: the
		// literal T or F written so. Read as a specification it is a term
		// that stands where a formula must be, which the parse refuses.
		if (auto one = bare_constant(t))
			return element(tau_ba<BAs...>::term_constant(*one));
		const bool connective = t && tau::get(t).is(tau::bf)
			&& (tau::get(t).child_is(tau::bf_neg)
				|| tau::get(t).child_is(tau::bf_and)
				|| tau::get(t).child_is(tau::bf_or)
				|| tau::get(t).child_is(tau::bf_xor));
		if (connective) {
			auto v = tau_ba_detail::value_of_term<BAs...>(t);
			if (v.has_value()) return element(v.value());
			term_failure.emplace(std::move(v));
		}
	}
	// A term of type tau that is no closed term over tau constants is no
	// value; in braces, a term of type tau is the syntax error above.
	auto refuse_term = [&]() -> out_t {
		add_term_failure();
		if (!as_value) return r.with_error(code::parse_error, "{ "
			+ truncate_for_message(src) + " }: "
			+ std::string(tau_term_in_braces_hint));
		return r.with_error(code::type_error, "A value of type tau is a "
			"specification or a term over closed tau constants: "
			+ truncate_for_message(src));
	};
	// typed in a scope of its own, with the types of its streams
	own_types_scope<node> own_types(types, record);
	// a specification of the programs in the set, which names no hidden
	// stream of a compiled value (engine_streams.h)
	tau_constant_body_scope constant_body;
	// A constant keeps its main as the construction hooks fold it, so a
	// statement its reads ahead delay keeps its start with a time
	// constraint (tau_constant_shift). A stream value is decided from step
	// 0 as it is, also when it is parsed inside a constant's parse.
	tau_constant_shift_scope constant_shift(!as_value);
	tau_spec<node> s;
	s.no_implicit_always_warning();
	if (tau_stream_typing_in_force && tau_stream_typing_in_force->keep_value_syntax)
		s.keep_as_written();
	if (!s.parse(src)) {
		typename tau::get_options term_opts{
			.parse = { .start = tau::bf } };
		if (auto term = tau::get(src, term_opts); term.has_value()) {
			if (auto one = bare_constant(term.value()))
				return element(tau_ba<BAs...>::term_constant(*one));
			if (is_tau_term(term.value())) return refuse_term();
		}
		add_term_failure();
		for (const auto& error : s.errors())
			r.error(code::parse_error, error);
		if (s.errors().empty())
			r.error(code::parse_error, "Failed to parse tau constant");
		return r;
	}
	auto read = s.get_nso_rr();
	if (!read.has_value()) add_term_failure();
	TAU_TRY(auto nso_rr, std::move(read));
	// a source that is a term parses as a specification whose main is
	// that term
	if (nso_rr.main && nso_rr.rec_relations.empty())
		if (auto one = bare_constant(nso_rr.main->get()))
			return element(tau_ba<BAs...>::term_constant(*one));
	// A body whose top level combines specifications with -, &&& or |||
	// is the term over the constants of its leaves (each leaf carries the
	// definitions of the body it calls): its value is that term's. A
	// body whose main is a term of type tau as written, `{ {A}:tau. }`
	// or `{ f(x) := ... . {A}:tau | {B}:tau. }`, is braces around a term
	// of type tau, the syntax error above, which the reading of the body
	// from its text does not see past a period or a definition: the
	// specification as written (before the semantic operators are read
	// as the operations of type tau) holds no semantic operator then.
	if (nso_rr.main && is_tau_term(nso_rr.main->get())) {
		if (!as_value) {
			tref written = s.as_written();
			if (!written || !tau::get(written).find_top(
				is_semantic_operator<node>)) return refuse_term();
		}
		auto v = tau_ba_detail::value_of_term<BAs...>(nso_rr.main->get());
		if (!v.has_value()) {
			(void)r.merge_take(std::move(v));
			return refuse_term();
		}
		return element(v.value());
	}
	// A constant keeps its main with its reads ahead moved back, and the
	// read that kept their start may fold away (`o1[t-1] = o1[t-1]` is
	// T): whether it read at t-k or t+k as typed is marked beside it, for
	// a decision or a run that takes it as its specification. A stream
	// value is decided from step 0 as it is, and is not marked.
	const bool written = !as_value
		&& tau_ba_detail::written_reads_relative<node>(s.as_written());
	return element(tau_ba_detail::marked_written_relative(
		tau_ba<BAs...>(nso_rr.rec_relations, nso_rr.main), written));
}

} // namespace tau_ba_detail

/** @internal @copydoc constant_of_specification @endinternal */
template <NodeType node>
result<tref> constant_of_specification(tref spec) {
	using tau = tree<node>;
	result<tref> r;
	// read as the body of a constant is (read_tau_constant), but typed already,
	// with its command
	const tau_constant_traces_scope traces;
	tau_ba_detail::own_types_scope<node> own_types({}, false);
	tau_constant_body_scope constant_body;
	tau_constant_shift_scope constant_shift(true);
	const bool relative = tau_ba_detail::written_reads_relative<node>(spec);
	TAU_TRY(spec, shift_forward_references<node>(unnest_nested_always<node>(
		second_order::as_applications<node>(spec))));
	TAU_TRY(spec, expand_enclosing_definitions<node>(spec,
		definitions<node>::instance().get_io_context()));
	TAU_TRY(bool wrong, has_semantic_error<node>(spec));
	if (wrong) return r.with_error(code::type_error,
		messages::formula_has_semantic_error);
	// The command is typed with the hooks off. A constant is read with them on,
	// from its text too (update_ba_constant): they type the arguments of a call,
	// and a head with parameters matches no call without these types.
	use_hooks_guard<node> hooks_on(true);
	tau_spec<node> s;
	s.no_implicit_always_warning();
	if (tau_stream_typing_in_force
		&& tau_stream_typing_in_force->keep_value_syntax) s.keep_as_written();
	s.add(spec);
	TAU_TRY(auto read, s.get_nso_rr());
	auto packed = node::ba::pack_tau_ba(read.main->get());
	DBG(assert(packed);)
	return r.with_value(std::visit([&](const auto& v) -> tref {
		using T = std::decay_t<decltype(v)>;
		if constexpr (is_tau_ba_v<T>) return tau::build_bf_ba_constant(
			typename node::constant(std::in_place_type<T>,
				tau_ba_detail::marked_written_relative(T(
					read.rec_relations, read.main), relative)),
			tau_type_id<node>());
		else return nullptr;
	}, *packed));
}

// One namespace of streams: a stream a constant of type tau names is the
// stream of that name of its command and of the session, at any depth of
// nested constants, with one type. A constant of a command is read with the
// types the command's typing gives its streams (tau_stream_typing): once
// in each mode it stands in, its value kept for the rest of that typing, and
// not at all while that typing runs, which types its body as a tree of its
// own. A constant read on its own is typed so by itself first (typing_on_its_own),
// here or by the run, which checks its types against its own. A constant
// that does not type with those types is a type error, never read with
// others.
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	parse_tau(const std::string& src, bool as_value)
{
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	const tau_constant_traces_scope traces;
	using value_t = typename node::constant_with_type;
	result<value_t> r;
	tau_stream_typing* typing = tau_stream_typing_in_force;
	if (typing && typing->typing)
		return r.with_value(value_t{ std::variant<tau_ba<BAs...>, BAs...>(
			tau_ba<BAs...>::term_constant(true)), tau_type<node>() });
	const tau_stream_typing::read_key key{ src, as_value,
		arith_overflow_off, static_cast<int>(rounding_mode) };
	if (typing)
		if (auto it = typing->read.find(key); it != typing->read.end())
			return r.with_value(
				*std::static_pointer_cast<const value_t>(it->second));
	std::optional<tau_stream_typing> own;
	std::optional<tau_stream_typing_scope> own_in_force;
	if (!typing) {
		TAU_TRY(own, typing_on_its_own<node>(src));
		own_in_force.emplace(&*own);
		typing = &*own;
	}
	auto read = tau_ba_detail::read_tau_constant<BAs...>(src, as_value,
		typing->types, std::exchange(typing->on_its_own, false));
	if (read.has_value() && !own)
		typing->read.emplace(key,
			std::make_shared<const value_t>(read.value()));
	return read;
}

template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const tau_ba<BAs...>& rs) {
	// The constant `1` or `0` written so prints as it is (term_constant).
	if (tau_ba_detail::has_term_constant(rs))
		return os << tree<node<tau_ba<BAs...>, BAs...>>::get(rs.term->get());
	// An expression prints as its term, each leaf as the constant it is,
	// so that it reads back as the same value; a literal as its
	// specification, which the printer of the constant puts in braces.
	if (tau_ba_detail::is_expression(rs)) {
		tau_ba_detail::print_set_term<BAs...>(os, rs.term->get());
		return os;
	}
	return print<node<tau_ba<BAs...>, BAs...>>(os, rs.nso_rr);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__
