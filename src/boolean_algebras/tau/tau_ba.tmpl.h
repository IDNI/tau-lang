// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__

#include "boolean_algebras/tau/tau_ba.h"

#include <map>
#include <memory>
#include <set>
#include <unordered_map>

#include "bounded_call.h"
#include "tau_spec.h"
#include "tau_diagnostics.h"
#include "reset_hooks.h"
#include "union_find.h"
#include "ltl_aba_limits.h"
#include "program_set.h"
#include "engine_streams.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "backends/bdds/babdd.h"
#include "backends/bdds/boolean_expr.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <deque>
#include <functional>
#include <optional>
#include <ranges>
#include <type_traits>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_ba"

namespace idni::tau_lang {

namespace detail {

// A constant can have different normal forms and verdicts over finite and
// infinite traces. Each question owns its pair of GC-managed tables.
template <typename node, typename V>
struct trace_memos {
	using memo_table = subtree_unordered_map<node, V>;
	memo_table& infinite = tree<node>::template create_cache<memo_table>();
	memo_table& finite = tree<node>::template create_cache<memo_table>();

	memo_table& of_reading(bool use_finite = ltl_finite_routing()) const {
		return use_finite ? finite : infinite;
	}
};

template <typename node>
struct tau_decision_cache {
	// Each polarity registers its tables only when first asked.
	template <bool One>
	static auto& verdicts() {
		static trace_memos<node, bool> memos;
		return memos.of_reading();
	}

	/// Memo of `normalize_tau`: main tree -> normalized main, or for a
	/// term whose literals stayed the same, term -> rebuilt main.
	template <bool Term = false>
	static auto& normalize_memo() {
		static trace_memos<node, tref> memos;
		return memos.of_reading();
	}
	/// The main of a complement built by `operator~` -> the main of the
	/// element it negates (`negates_realizable`). Simplified complements
	/// keep that link only under the reading that simplified them.
	static auto& complement_bases() {
		static trace_memos<node, tref> memos;
		return memos.of_reading();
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
// - The number of undecided parts a formula may have (undecided_parts_below).
// - What else the decision or the revision around it has set for the game or the
//   abstraction it builds: who owns the past testers, the step a revision
//   starts at, the part of a split, and the work after which a game is given up. Such a game could leave a constant
//   open that a memo answers, and the game around it, and with it the program,
//   would depend on what was asked before (docs/design/same_answer.md).
template <typename node>
struct own_question_scope {
	pack_outside_own_width_scopes<node> widths;
	const undecided_parts_scope any_parts{
		std::numeric_limits<size_t>::max() };
	const scoped_value<bool> testers{ ltl_past_testers_by_environment, false };
	const scoped_value<bool> from_start{ ltl_past_from_start_time, false };
	const scoped_value<bool> later_step{ ltl_played_from_later_step, false };
	const scoped_value<bool> revision{ ltl_revision_planned, false };
	const scoped_value<bool> part{ ltl_compositional_part, false };
	const scoped_value<size_t> most_work{ data_game_most_work, 0 };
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
	// This pass leaves definitions alone. Only local rules disqualify the key.
	using cache_t = subtree_unordered_map<node, tref>;
	cache_t* memo = nullptr;
	result<tref> r;
	const tref key = fm.nso_rr.main->get();
	if (fm.nso_rr.rec_relations.empty()) {
		static cache_t& cache = tree<node>::template create_cache<cache_t>();
		memo = &cache;
		if (auto it = cache.find(key); it != cache.end())
			return r.with_value(it->second);
	}
	TAU_TRY(tref main, (normalize_temporal_quantifiers<node, false>(key)));
	if (memo) memo->insert_or_assign(key, main);
	return r.with_value(main);
}

// The API decides a program-set expression (api::program_set_realizable)
// and the started text of a literal (api::sat_prepared). api.h is included
// after the algebras, and the calls resolve at instantiation.
template <NodeType node> struct api;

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

// A term can also be the bare constant 1 or 0, written that way.
template <typename... BAs>
static bool is_expression(const tau_ba<BAs...>& x) {
	return x.is_term_form() && !has_term_constant(x);
}

template <typename... BAs>
static std::optional<bool> main_truth(const tau_ba<BAs...>& x) {
	if (tref m = element_main(x)) {
		const auto& main = tree<typename tau_ba<BAs...>::node>::get(m);
		if (main.equals_T()) return true;
		if (main.equals_F()) return false;
	}
	return std::nullopt;
}

// Only literals can be folded by the hooks. Even a term with main T,
// such as `{ X }:tau | { X }:tau'`, keeps its spelling.
template <typename... BAs>
static std::optional<bool> literal_truth(const tau_ba<BAs...>& x) {
	return x.is_term_form() ? std::nullopt : main_truth(x);
}

// The operations also use the identities of bare 1 and 0, but must
// preserve local rules.
template <typename... BAs>
std::optional<bool> written_constant(const tau_ba<BAs...>& x) {
	if (is_expression(x) || !x.nso_rr.rec_relations.empty()) return std::nullopt;
	return main_truth(x);
}

template <typename node>
static bool any_spec_constant(tref t, auto&& test, bool check_type = true) {
	using tau = tree<node>;
	if (!t) return false;
	for (tref c : tau::get(t).select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		const auto& tc = tau::get(c);
		if (check_type && !is_spec_type<node>(tc.get_ba_type())) continue;
		if (test(*tc.get_ba_constant_shared())) return true;
	}
	return false;
}

template <typename... BAs>
static bool any_literal(tref t, auto&& test, bool check_type = true) {
	using node = typename tau_ba<BAs...>::node;
	return any_spec_constant<node>(t, [&](const auto& c) {
		const auto* x = std::get_if<tau_ba<BAs...>>(&c);
		return x && test(*x);
	}, check_type);
}

// A memo keyed by the tree would outlive a redefinition, even when the
// call is inside a constant.
template <typename node>
bool reads_definitions(tref t) {
	using tau = tree<node>;
	return t && (tau::get(t).find_top(is<node, tau::ref>)
		|| any_spec_constant<node>(t, [](const auto& c) {
			return reads_definitions<node>(node::ba::unpack_tau_ba(c));
		}));
}

// The tree alone determines the answer only without local or session rules.
template <typename... BAs>
static bool needs_no_definitions(const tau_ba<BAs...>& x, tref key) {
	return x.nso_rr.rec_relations.empty()
		&& !reads_definitions<typename tau_ba<BAs...>::node>(key);
}

template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x);

// Only a literal with a fixed meaning on infinite traces can be taken
// apart into statements for comparison.
template <typename... BAs>
static tref comparable_main(const tau_ba<BAs...>& x) {
	tref m = element_main(x);
	return m && !is_expression(x) && !ltl_finite_reading()
		&& needs_no_definitions(x, m) ? m : nullptr;
}

template <typename... BAs>
requires BAsPack<BAs...>
static result<tau_ba<BAs...>> value_of_term(tref t,
	const std::type_identity_t<std::function<
		result<tau_ba<BAs...>>(const tau_ba<BAs...>&)>>& leaf = nullptr,
	subtree_unordered_map<typename tau_ba<BAs...>::node, tref>* normalized = nullptr);

template <typename... BAs>
requires BAsPack<BAs...>
static result<void> union_sides(const tau_ba<BAs...>& x,
	std::vector<tau_ba<BAs...>>& sides, bool of_operands = false);

template <typename... BAs>
struct term_function;

template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_fewer_literals(const tau_ba<BAs...>& x,
	tref fewer = nullptr);

// Whether a literal of the term or formula @p t reads an input stream; a
// literal is read with its definitions applied, since a definition can
// read an input (`p(x) := G(i1[t] = x)`).
template <typename... BAs>
bool reads_input(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!t) return false;
	if (tau::get(t).is(tau::wff)) return atom_has_any_input<node>(t);
	return any_literal<BAs...>(t, [](const auto& x) {
		return reads_input<BAs...>(expanded_main(x)); });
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

// Whether @p x is read as an update the run carries (tau_ba::run_update),
// inside a run (run_update_scope). Whether it has a program depends on the
// steps before the one it takes effect at, which the element does not know,
// and deciding it from step 0 answers another question: after `i2[0] = 1`,
// `G(O(i2[t] = 1))` has a program, though it has none from step 0. So it
// is 0 or 1 only when it is so whatever the run played: where its
// normalization shows it (run_normalizes_to) or a decision over every past
// does (same_after_any_run). None of its paths is decided, and the revision
// decides it with the run's steps. Any other value, a tau value of the run
// that flows into no update among them, is decided as a specification is.
template <typename... BAs>
static bool read_with_run(const tau_ba<BAs...>& x) {
	return x.run_update && run_update_depth > 0 && x.nso_rr.main;
}

// Whether @p n is the clock of the run in a time constraint (run_time_variable). From
// step 0 it is the clock `t`. In an update, whose `t` counts its own steps, it is later.
template <NodeType node>
static bool is_clock_of_run(tref n) {
	const auto& t = tree<node>::get(n);
	return t.is(tree<node>::ctnvar) && t.get_string() == run_time_variable;
}

// Whether the formula of @p x, its main or a recurrence relation, asks for the
// steps before the one it is read at: by a past operator (`S`, `T`, `O`, `H`) or by
// the clock of the run, which a starred lookback has, too. Typed in place or in the
// body of a definition it calls.
// An update the run carries with such a formula is not decided from step 0
// (read_with_run).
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
				|| t.child_is(tau::wff_historically)
				|| is_clock_of_run<node>(n);
		}) != nullptr;
	};
	if (!x.nso_rr.main) return false;
	if (reads(expanded_main(x))) return true;
	for (const auto& rel : x.nso_rr.rec_relations)
		if (reads(rel.second->get())) return true;
	return false;
}

// Whether @p x says the same of a trace and of that trace with its first step played
// twice, read from the second step on. It does where it reads no clock and each stream at
// its own step alone: past operators and future ones do not count steps. Then what one
// trace shows from step 0 is so after a run of its first step. With an input it need not:
// the step before the update is played before that input is known.
template <typename... BAs>
static bool first_step_can_come_twice(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const tref fm = resolve_io_vars<node>(
		*definitions<node>::instance().get_io_context(), expanded_main(x));
	return !tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::constraint) || t.is(tau::ref)
			|| (t.is(tau::io_var) && (io_var_direction<node>(n) != 2
				|| !t[1][0].is(tau::variable)));
	});
}

// Whether the literal @p x is T from step 0 though it looks back (`x[t-k]`) and asks
// something at a step its lookback reaches before step 0, typed in place or in the
// body of a definition the literal calls. As an update it reads the steps of the run
// before it. So such a value is read as an update too (read_with_run), or it would be
// T and do nothing. An expression does so when one of its literals does: that operand
// would be T, and with it a union.
template <typename... BAs>
static bool asks_before_its_lookback(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!x.nso_rr.main) return false;
	if (is_expression(x)) return any_literal<BAs...>(element_term_tree(x),
		[](const auto& e) { return asks_before_its_lookback(e); });
	const auto& main = tau::get(expanded_main(x));
	if (main.equals_T() || !main.find_top(is<node, tau::constraint>))
		return false;
	if (get_deepest_lookback<node>(main.get()) <= 0)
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
		const int_t start = get_deepest_lookback<node>(body);
		for (int_t u = 0; u < start; ++u) {
			auto asked = normalize_non_temp<node>(
				constraints_at<node>(body, u));
			if (!asked.has_value()
				|| !tau::get(asked.value()).equals_T()) return true;
		}
	}
	return false;
}

// The maximum number of paths an intersection needs, for each requested
// polarity. F and T' rule out an intersection (nullopt). A literal without
// streams needs no path of its own, even under a complement.
template <NodeType node>
static auto paths_needed(const program_set_expr<node>& e, bool pos, bool neg) {
	using tau = tree<node>;
	using count = std::optional<size_t>;
	auto literal = [](tref spec, bool positive, bool negative) {
		program_set_detail::polarities<count> paths;
		if (positive && !tau::get(spec).equals_F()) paths.pos = 0;
		if (!negative || tau::get(spec).equals_T()) return paths;
		// A definition can be the only place that reads the stream.
		if (tau::get(spec).find_top(is<node, tau::ref>)) {
			use_hooks_guard<node> hooks_on(true);
			auto applied = apply_defs_to_spec<node>(spec);
			if (applied.has_value()) spec = applied.value();
			else note_pending_failure(std::move(applied));
		}
		paths.neg = tau::get(spec).find_top(is_child<node, tau::io_var>) ? 1 : 0;
		return paths;
	};
	auto sum = [](count a, count b) -> count {
		if (!a || !b) return std::nullopt;
		return *a + *b;
	};
	return program_set_detail::fold_polarities<count>(e, literal, sum,
		[](count a, count b) { return std::max(a, b); }, pos, neg);
}

// Whether an intersection of the set @p x, or with @p of_one of its complement,
// needs two paths. It requires inputs then, even when no literal names one.
template <typename... BAs>
bool decision_awaits_inputs(const tau_ba<BAs...>& x, bool of_one,
	bool* failed = nullptr)
{
	using node = typename tau_ba<BAs...>::node;
	if (!x.term) return false;
	auto e = program_set_of_term<node>(element_term_tree(x));
	if (!e.has_value()) {
		if (failed) *failed = true;
		return note_pending_failure(std::move(e)), false;
	}
	const auto paths = paths_needed(e.value(), !of_one, of_one);
	return (of_one ? paths.neg : paths.pos) >= 2u;
}

// The main represents the term only if no literal reads an input and one
// trace per intersection suffices for both the set and its complement.
// Each answer walks the term, and is_zero and is_one ask it of the same
// element again and again, so it is kept for the term. A literal that calls
// a definition of the session can change its meaning: of such a term only
// that is kept. A count whose compiled structure failed is made again each
// time, so that every boundary that reads it notes the failure.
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
	const bool awaits = reads_input<BAs...>(t)
		|| decision_awaits_inputs(x, false, &failed)
		|| decision_awaits_inputs(x, true, &failed);
	if (!known && !failed) memo.insert_or_assign(t, reads_definitions<node>(t)
		? calls_definitions : awaits ? yes : no);
	return awaits;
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

// Share the stored variant's lifetime. Reading a literal need not copy
// its local rules.
template <typename... BAs>
static std::shared_ptr<const tau_ba<BAs...>> constant_of_term(tref t) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (!n.has_child() || !n[0].is_ba_constant()
		|| !is_tau_type<node>(n[0].get_ba_type())) return {};
	auto c = n[0].get_ba_constant_shared();
	const auto* value = std::get_if<tau_ba<BAs...>>(c.get());
	return { std::move(c), value };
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

// A rule head may wrap the call in a term or formula.
template <NodeType node>
static std::optional<call_key> defined_call(tref head) {
	using tau = tree<node>;
	if (!tau::get(head).is(tau::ref))
		head = tau::get(head).find_top(is<node, tau::ref>);
	if (!head) return std::nullopt;
	return key_of_call<node>(head);
}

template <typename... BAs>
static std::set<call_key> defined_calls(const tau_ba<BAs...>& x) {
	std::set<call_key> defined;
	for (const auto& [head, body] : x.nso_rr.rec_relations)
		if (auto k = defined_call<typename tau_ba<BAs...>::node>(head->get()))
			defined.insert(std::move(*k));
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
	// Rule order decides which body answers a call. Compare in place.
	auto same_rules = [&](const call_key& key) {
		auto named = std::views::filter([&](const auto& rule) {
			return defined_call<node>(rule.first->get()) == key;
		});
		return std::ranges::equal(a.nso_rr.rec_relations | named,
			b.nso_rr.rec_relations | named);
	};
	for (const auto& k : defined_b)
		if (session_a.contains(k) || (defined_a.contains(k) && !same_rules(k)))
			rename_b.emplace(k, fresh(k));
	for (const auto& k : defined_a)
		if (session_b.contains(k)) rename_a.emplace(k, fresh(k));
	// the trees keep their shape: only the names change
	use_hooks_guard<node> hooks_off(false);
	rewriter::rules out;
	auto add = [&](const tau_ba<BAs...>& x, tref& m,
		const std::map<call_key, std::string>& names)
	{
		const auto& rules = x.nso_rr.rec_relations;
		if (names.empty()) {
			out.insert(out.end(), rules.begin(), rules.end());
			return;
		}
		// A shared subtree may have a different name in each constant.
		std::unordered_map<tref, tref> memo;
		m = rename_calls<node>(m, names, memo);
		for (const auto& [head, body] : rules)
			out.emplace_back(
				tau::geth(rename_calls<node>(head->get(), names, memo)),
				tau::geth(rename_calls<node>(body->get(), names, memo)));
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
	: tau_ba(x, run_update, x.written_relative) {}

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

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator~() const {
	++ba_fold_effects;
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
	// normalized forms after double negation: the main an input-free
	// expression is decided by.
	tref nmain = to_nnf<node>(
		tau::build_wff_neg(tau_ba_detail::normalized_main_or_own(*this)));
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

// The term records the operation on sets of programs. The main combines
// the specifications, with local definitions renamed apart.
template <typename... BAs>
requires BAsPack<BAs...>
static tau_ba<BAs...> combine(const tau_ba<BAs...>& a, const tau_ba<BAs...>& b,
	tau_parser::nonterminal op)
{
	++ba_fold_effects;
	using value = tau_ba<BAs...>;
	using node = typename value::node;
	using tau = tree<node>;
	const own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	if (a.run_update || b.run_update) {
		// In a run the difference of identical updates need not normalize
		// to F. Compare them as updates before stripping the mark.
		if (op == tau::bf_xor) {
			const value left(a, true), right(b, true);
			if (read_with_run(left) && same_as_written(left, right))
				return value(value(tau::_F()), true);
		}
		return value(combine(value(a, false), value(b, false), op), true);
	}

	const bool written = a.written_relative || b.written_relative;
	auto with_constant = [op, written](const value& c, bool one, const value& x) {
		if (op == tau::bf_xor)
			return marked_written_relative(one ? ~x : x, written);
		const bool identity = op == tau::bf_and ? one : !one;
		return marked_written_relative(identity ? x : c, written);
	};
	if (auto c = written_constant(a)) return with_constant(a, *c, b);
	if (auto c = written_constant(b)) return with_constant(b, *c, a);
	// A step compares a typed value with the normal form it committed.
	if (op == tau::bf_xor && run_values_depth > 0
		&& a.written_relative == b.written_relative && same_as_written(a, b))
			return value(tau::_F());

	tref lhs = normalized_main_or_own(a), rhs = normalized_main_or_own(b);
	// Only the meet of two input-free literals can be kept as a literal
	// with the caller's hooks. A call may hide an input.
	const bool keep_term = op != tau::bf_and || a.term || b.term
		|| holds_call(a) || holds_call(b)
		|| reads_input<BAs...>(expanded_main(a))
		|| reads_input<BAs...>(expanded_main(b));
	std::optional<use_hooks_guard<node>> hooks_off;
	if (keep_term) hooks_off.emplace(false);
	auto make_term = [&] {
		return build_bf_binary<node>(op, element_term(a), element_term(b));
	};
	const tref term = keep_term && op != tau::bf_or ? make_term() : nullptr;
	auto rules = merge_rules_by_name(a, b, lhs, rhs);
	if (op == tau::bf_or)
		return marked_written_relative(
			value(rules, tau::build_wff_or(lhs, rhs), make_term()), written);
	// Repeated clauses multiply the paths of an accumulating specification.
	const tref main = op == tau::bf_and
		? drop_repeated_conjuncts<node>(tau::build_wff_and(lhs, rhs))
		: tau::build_wff_xor(lhs, rhs);
	return marked_written_relative(value(rules, main, term), written);
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator&(const tau_ba<BAs...>& other) const {
	return tau_ba_detail::combine(*this, other, tau::bf_and);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator|(const tau_ba<BAs...>& other) const {
	return tau_ba_detail::combine(*this, other, tau::bf_or);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator+(const tau_ba<BAs...>& other) const {
	return tau_ba_detail::combine(*this, other, tau::bf_xor);
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::operator^(const tau_ba<BAs...>& other) const {
	return *this + other;
}

/// The pinned decision keys, oldest first. One deque for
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

namespace detail {

// Pin only decided keys. A sweep may drop any other row, including a
// normal form, without changing the answer when it is computed again.
template <typename node>
struct decision_memo {
	subtree_unordered_map<node, bool>& rows;
	bool enabled = true;

	std::optional<bool> find(tref key) const {
		if (!enabled) return std::nullopt;
		if (auto it = rows.find(key); it != rows.end()) return it->second;
		return std::nullopt;
	}

	// A decision can call back into this memo and rehash it. Insert only
	// when the answer is known. After a time budget ran out, a "no" may only
	// say that a normal form was not finished.
	bool keep(tref key, bool answer) const {
		if (!enabled || !time_budget_exhausted().empty()) return answer;
		if (ba_decision_pins != 0)
			decided_key_pins().push_back(tree<node>::geth(key));
		trim_decided_key_pins();
		rows.insert_or_assign(key, answer);
		return answer;
	}
};

} // namespace detail

// A BDD reduction can ask the same temporal question at every node. The
// verdicts are needed even with TAU_CACHE off to avoid solving it each time.
// A failed normalization or decision leaves no verdict.
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> cached_tau_ba_predicate(const tau_ba<BAs...>& fm,
	subtree_unordered_map<typename tau_ba<BAs...>::node, bool>& cache,
	auto&& compute)
{
	using node = typename tau_ba<BAs...>::node;
	result<bool> r;
	const tref key = tau_ba_detail::element_main(fm);
	const detail::decision_memo<node> memo{cache,
		tau_ba_detail::needs_no_definitions(fm, key)};
	if (auto hit = memo.find(key)) return r.with_value(*hit);
	if (memo.enabled) ++tau_ba_predicate_misses;
	TAU_TRY(bool answer, compute());
	return r.with_value(memo.keep(key, answer));
}

// An always distributes over its body's conjunction. Keep the first
// clause in place and append the others in the order they are read.
template <typename node>
static trefs factored_tau_units(tref fm) {
	using tau = tree<node>;
	trefs units = get_cnf_wff_clauses<node>(fm);
	for (size_t i = 0; i < units.size(); ++i) {
		if (!tau::get(units[i]).child_is(tau::wff_always)) continue;
		const trefs body = get_cnf_wff_clauses<node>(tau::trim2(units[i]));
		units[i] = tau::build_wff_always(body[0]);
		for (size_t j = 1; j < body.size(); ++j)
			units.push_back(tau::build_wff_always(body[j]));
	}
	return units;
}

// A separate decision can take a different start step. Only a relative
// always is independent of it. One with a temporal operator of its own is
// left to the whole formula too: its decision can take another procedure
// there, and over finite traces the units share the end of the trace, so it
// can need more steps than another unit has. For realizability we also need
// to see the whole support, which an embedded constant can hide.
template <typename node>
static bool independent_of_start(tref unit, bool need_support) {
	using tau = tree<node>;
	return tau::get(unit).child_is(tau::wff_always)
		&& !tau::get(tau::trim2(unit)).find_top([need_support](tref t) {
			const auto& n = tau::get(t);
			return (need_support && n.is_ba_constant()) || n.is(tau::constraint)
				|| (n.child_is(tau::io_var) && is_io_initial<node>(t))
				|| is_temporal_quantifier<node>(t);
		});
}

// Group by name, so o1[t] and o1[t-1] belong together. The order of
// conjunction matters for memo keys. Append a bridging unit to the first
// group it touches, then append the other groups from last to first.
template <typename node>
static std::vector<trefs> tau_components(const trefs& units) {
	for (tref u : units)
		if (!independent_of_start<node>(u, true)) return {};
	std::vector<trefs> groups(units.size());
	index_groups joined(units.size());
	std::unordered_map<std::string, size_t> earliest;
	for (size_t i = 0; i < units.size(); ++i) {
		std::vector<size_t> hit;
		for (tref v : tree<node>::get(units[i]).get_free_vars()) {
			const auto& name = get_var_name<node>(v);
			if (name.empty()) return {};
			const size_t before = earliest.try_emplace(name, i).first->second;
			if (before != i) hit.push_back(joined.root(before));
		}
		std::sort(hit.begin(), hit.end());
		hit.erase(std::unique(hit.begin(), hit.end()), hit.end());
		const size_t base = hit.empty() ? i : hit.front();
		joined.join(i, base);
		auto& group = groups[base];
		group.push_back(units[i]);
		for (size_t k = hit.size(); k > 1; --k) {
			const size_t other = hit[k - 1];
			group.insert(group.end(), groups[other].begin(), groups[other].end());
			groups[other].clear();
			joined.join(other, base);
		}
	}
	std::erase_if(groups, [](const trefs& g) { return g.empty(); });
	return groups;
}

// Realizability factors over disjoint supports. Both factored decisions
// return -1 for a question left to the whole formula.
template <typename node>
result<int> factored_tau_realizable(tref fm) {
	using tau = tree<node>;
	result<int> r;
	const auto units = factored_tau_units<node>(fm);
	if (units.size() < 2) return r.with_value(-1);
	const auto groups = tau_components<node>(units);
	if (groups.size() < 2) return r.with_value(-1);
	static detail::trace_memos<node, bool> caches;
	const detail::decision_memo<node> memo{caches.of_reading()};
	for (const auto& group : groups) {
		tref f = group.front();
		for (size_t j = 1; j < group.size(); ++j)
			f = tau::build_wff_and(f, group[j]);
		auto realizable = memo.find(f);
		if (!realizable) {
			LOG_DEBUG << "Realizability of the component: " << LOG_FM(f);
			TAU_TRY(bool answer, is_tau_formula_sat<node>(f));
			realizable = memo.keep(f, answer);
		}
		if (!*realizable) return r.with_value(0);
	}
	return r.with_value(1);
}

// Validity distributes over conjunction even with shared names.
template <typename node>
result<int> factored_tau_valid(tref fm) {
	using tau = tree<node>;
	result<int> r;
	const auto units = factored_tau_units<node>(fm);
	if (units.size() < 2) return r.with_value(-1);
	static detail::trace_memos<node, bool> caches;
	auto& cache = caches.of_reading();
	for (tref unit : units) {
		const detail::decision_memo<node> memo{cache,
			!tau_ba_detail::reads_definitions<node>(unit)};
		auto valid = memo.find(unit);
		if (!valid) {
			if (!independent_of_start<node>(unit, false)) return r.with_value(-1);
			LOG_DEBUG << "Validity of the unit: " << LOG_FM(unit);
			TAU_TRY(bool answer, is_tau_impl<node>(tau::_T(), unit));
			valid = memo.keep(unit, answer);
		}
		// An invalid unit independent of absolute time fails from every start.
		if (!*valid) return r.with_value(0);
	}
	return r.with_value(1);
}

namespace tau_ba_detail {

using program_set_detail::floating_literals_scope;

// defined below, with the function of a term it reads
template <typename... BAs>
result<std::optional<bool>> emptiness_by_choices(tref key, bool each);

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
		using tau = tree<node>;
		std::map<std::string, size_t> types;
		program_set_detail::visit_literals(expr, [&](tref spec, bool) {
			if (!spec) return true;
			for (tref v : tau::get(spec).select_all(is_child<node, tau::io_var>))
				if (const size_t type = tau::get(v).get_ba_type(); type)
					types.try_emplace(get_var_name<node>(v), type);
			return true;
		});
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
};
} // namespace tau_ba_detail

// Whether the set of programs of the term @p key is empty: read off the
// literals where they are independent (emptiness_by_choices).
// A union of more intersections than program-set-max-disjuncts, which would go into
// one game, is asked one choice of literals after the other. Otherwise the term is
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
	const detail::decision_memo<node> verdicts{cache,
		!tau_ba_detail::reads_definitions<node>(key)};
	if (auto hit = verdicts.find(key)) return r.with_value(*hit);
	TAU_TRY(auto empty, tau_ba_detail::emptiness_by_choices<BAs...>(key, false));
	if (empty) return r.with_value(verdicts.keep(key, *empty));
	TAU_TRY(auto expr, program_set_of_term<node>(key));
	if (const size_t most = program_set_max_disjuncts_param; most > 0
		&& program_set_intersections<node>(expr, most).empty())
	{
		TAU_TRY(empty, tau_ba_detail::emptiness_by_choices<BAs...>(key, true));
		if (empty) return r.with_value(verdicts.keep(key, *empty));
	}
	const tau_ba_detail::literal_stream_types_scope<node> own_types(expr);
	tau_ba_detail::floating_literals_scope floating;
	// A run that takes a part of its last value at every step asks about a
	// term with one literal more each time. The memo above has never seen
	// it, but every part of it except the new one was decided before
	// (split_program_set): the verdicts of the parts are kept too, until a
	// limit that a decision depends on changes.
	static const detail::decision_memo<node> parts{
		tree<node>::template create_cache<cache_t>()};
	static uint64_t parts_budget = verdict_budget_fingerprint<node>();
	if (const uint64_t fp = verdict_budget_fingerprint<node>();
		fp != parts_budget) { parts.rows.clear(); parts_budget = fp; }
	const program_set_detail::set_verdict_memo memo{
		[](tref fm) { return parts.find(fm); },
		[](tref fm, bool nonempty) { parts.keep(fm, nonempty); } };
	program_set_detail::set_verdict_memo_scope parts_remembered(
		verdicts.enabled ? &memo : nullptr);
	TAU_TRY(bool nonempty, api<node>::program_set_realizable(expr));
	return r.with_value(verdicts.keep(key, !nonempty));
}

namespace tau_ba_detail {
// A second pass can see a contradiction exposed by the first, such as
// `always o = 0` beside `!always o = 0` after rewriting `o != 1`.
enum class form_test { zero, one, twice_zero };

template <typename... BAs>
static result<bool> normal_form_is(const tau_ba<BAs...>& x, form_test test) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	static detail::trace_memos<node, bool> caches[3];
	auto& cache = caches[static_cast<size_t>(test)].of_reading();
	return cached_tau_ba_predicate(x, cache, [&x, test]() -> result<bool> {
		result<bool> r;
		TAU_TRY(tref fm, normalized_constant<node>(x.nso_rr, x.run_update));
		if (test == form_test::one)
			return r.with_value(tau::get(fm).equals_T());
		if (test == form_test::twice_zero && !tau::get(fm).equals_F()) {
			TAU_TRY(fm, normalizer<node>(fm));
		}
		return r.with_value(tau::get(fm).equals_F());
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
		TAU_TRY(const bool none, normal_form_is(*all, form_test::twice_zero));
		if (none) return r.with_value(true);
	}
	for (tref spec : outside) {
		const tau_ba<BAs...> b = ~literal(spec);
		TAU_TRY(const bool none, normal_form_is(
			all ? *all & b : b, form_test::twice_zero));
		if (none) return r.with_value(true);
	}
	// A past operator is compared by its text, so by the one of the normal form.
	auto comparable = [](tref spec) -> result<tref> {
		if (!holds_past_operator<node>(spec))
			return result<tref>{}.with_value(spec);
		return normalized_constant<node>(
			rr<node>(tree<node>::geth(spec)), true);
	};
	if (!meet.empty() && !outside.empty()) {
		trefs statements;
		for (tref spec : meet) {
			TAU_TRY(tref s, comparable(spec));
			statements.push_back(s);
		}
		for (tref spec : outside) {
			TAU_TRY(tref s, comparable(spec));
			if (is_meet_below<node>(statements, s)) return r.with_value(true);
		}
	}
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
		program_set_detail::push_complement(b, true) }));
	if (!none) return r.with_value(false);
	TAU_TRY(const bool other, none_with({
		program_set_detail::push_complement(a, true), b }));
	return r.with_value(other);
}

} // namespace tau_ba_detail

// @p x with @p change done to its formula, in which the definitions it calls are
// written out. The formula of an expression is changed in each of its literals, and
// the whole is asked for first. nullopt where nothing changes.
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_formula_changed(const tau_ba<BAs...>& x,
	const std::function<tref(tref)>& change)
{
	using value = tau_ba<BAs...>;
	if (!x.nso_rr.main) return std::nullopt;
	const tref main = tau_ba_detail::expanded_main(x), changed = change(main);
	if (changed == main) return std::nullopt;
	if (!tau_ba_detail::is_expression(x))
		return value(value(x.nso_rr.rec_relations, changed), x.run_update,
			x.written_relative);
	auto v = tau_ba_detail::value_of_term<BAs...>(
		tau_ba_detail::element_term_tree(x), [&change](const value& literal) {
			return result<value>{}.with_value(
				with_formula_changed(literal, change).value_or(literal)); });
	if (!v.has_value()) {
		note_pending_failure(std::move(v));
		return std::nullopt;
	}
	return value(v.value(), x.run_update, x.written_relative);
}

// Whether the normalization of an update the run carries (read_with_run) shows
// that it is 1 (@p one) or 0. Nothing else is decided, so an
// expression of such values is shown to be 0 only when it is a contradiction of
// its parts as written, like `x & x'`. Its normalization is one formula about one
// trace: where the parts can ask for two (decision_awaits_inputs) it says
// nothing, and each complement is asked for alone (none_by_one_trace). So is
// one the normalization of the whole does not see.
template <typename... BAs>
result<bool> run_normalizes_to(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	using expr = program_set_expr<node>;
	using tau_ba_detail::form_test;
	const auto test = one ? form_test::one : form_test::zero;
	if (!tau_ba_detail::is_expression(x))
		return tau_ba_detail::normal_form_is(x, test);
	result<bool> r;
	if (!tau_ba_detail::decision_awaits_inputs(x, one)) {
		TAU_TRY(const bool is, tau_ba_detail::normal_form_is(x, test));
		if (is) return r.with_value(true);
	}
	TAU_TRY(expr e, program_set_of_term<node>(
		tau_ba_detail::element_term_tree(x)));
	std::vector<expr> open;
	open.push_back(program_set_detail::push_complement(e, one));
	return tau_ba_detail::none_by_one_trace<BAs...>(
		std::move(open), trefs{}, trefs{});
}

namespace tau_ba_detail {

// Whether a literal of the expression @p x calls a definition.
template <typename... BAs>
bool expression_calls(const tau_ba<BAs...>& x) {
	return is_expression(x) && any_literal<BAs...>(element_term_tree(x),
		[](const auto& e) { return holds_call(e); }, /*check_type=*/false);
}

// The expression @p x with the calls of its literals expanded, joined again by
// the operations. They read the formula of a literal: whether it has a
// temporal operator, how far back it reads, and which streams it reads.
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
			if (tref call = tau::get(fm).find_top(is<node, tau::ref>))
				return r.with_error(code::not_found, messages::no_definition,
					{{label::value, truncate_for_message(tau::get(call).to_str())}});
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
	using node = typename tau_ba<BAs...>::node;
	result<void> r;
	for (tref c : get_cnf_bf_clauses<node>(t)) {
		TAU_TRY(auto v, value_of_term<BAs...>(c));
		const tref main = comparable_main(v);
		const trefs statements = main ? get_cnf_wff_clauses<node>(main) : trefs{};
		if (statements.size() < 2) parts.push_back(std::move(v));
		else for (tref m : statements)
			parts.push_back(tau_ba<BAs...>(tree<node>::geth(m)));
	}
	return r;
}

// Whether the formula @p fm holds a goal, something it asks for once: a `sometimes`,
// an until and the like, or an always statement under a connective that negates it.
template <NodeType node>
static bool holds_goal(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return false;
		const size_t op = t[0].value.nt;
		return op == tau::wff_sometimes || is_binary_future_op(op)
			|| (is_connective(op) && op != tau::wff_and && op != tau::wff_or
				&& t.find_top(is<node, tau::wff_always>));
	}) != nullptr;
}

// Specifications as updates, after any steps of a run. The trace begins with the last
// steps of the run, as many as are read back and one at least, and the update begins at
// step `back` of it: its fixed steps and its clock are those of the trace, moved. What a
// past operator said at the last step of the run is a sample that is played before the
// update, and the clock of the run is a counter. Some run has to end so. One is played
// beside the update, in streams of its own, and at one of its steps all of this is true
// of it. Any step of a run can have been played, inputs too. So an input that is read
// there is an output, which is the input from the first step of the update on.
// The shortest run, of `back` steps, is all on the trace. A past operator and the clock
// of the run read it there, so none of this is needed.
template <NodeType node>
struct after_any_run {
	using tau = tree<node>;

	// With @p wanted 1 the goals in a past operator are held to the one way in which the
	// updates are easier to meet, with -1 to that of their complements (said). A program
	// after such a run is one after a run. That there is none says nothing.
	explicit after_any_run(bool shortest, int wanted = 0)
		: shortest(shortest), wanted(wanted) {}

	// Whether the updates can tell a longer run from the shortest one.
	bool tell_length = false;

	// How many goals one past operator of theirs holds at most after a longer run. What it
	// said at the end of that run has a sample for each way in which these can hold later
	// (said).
	size_t goals_in_past = 0;

	// One of the updates that are asked together, before any of them is written.
	void add(tref fm) {
		fm = resolved(fm);
		for (tref p : tau::get(past_apart_from_future<node>(fm))
			.select_top(is_child_past_quantifier<node>))
		{
			const trefs goals = tau::get(p).select_all(is_future);
			goals_in_past = std::max(goals_in_past,
				subtree_set<node>(goals.begin(), goals.end()).size());
		}
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			const std::string name = get_var_name<node>(v);
			// no stream has a name that begins as those of its own do
			while (name.starts_with(mark)) mark += "_";
			stream& s = streams[name];
			s.read = v;
			const bool moves = !is_io_initial<node>(v);
			const int_t n = moves ? get_io_var_shift<node>(v)
				: -get_io_time_point<node>(v);
			if (moves) s.back = std::max(s.back, n);
			else if (n > 0) s.fixed.insert(n);
			back = std::max(back, n);
		}
		for (tref p : tau::get(fm).select_top(is_child_past_quantifier<node>)) {
			tell_length = true;
			if (shortest) for (tref v : tau::get(p).select_top(
				is_child<node, tau::io_var>))
					streams.at(get_var_name<node>(v)).whole = true;
		}
		for (tref w : tau::get(fm).select_top(is_child<node, tau::constraint>)) {
			if (!run_clock(w)) continue;
			tell_length = true;
			if (shortest) continue;
			const tref c = tau::get(w)[0].get();
			int_t n = constraint_numeral<node>(c);
			if (ctn_holds_at<node>(c, n) != ctn_holds_at<node>(c, n + 1)) ++n;
			digits = std::max(digits,
				static_cast<size_t>(std::bit_width(static_cast<uint64_t>(n))));
		}
	}

	// The update @p fm so.
	tref operator()(tref fm) {
		use_hooks_guard<node> hooks_off(false);
		fm = resolved(fm);
		if (wanted) each_way(fm, wanted, [this](tref n, int grows) {
			if (grows && is_future(n)) easier.insert_or_assign(n, grows > 0);
			return true;
		});
		return at_first_step(has_temporal<node>(fm) ? fm : tau::build_wff_always(fm));
	}

	// What the streams say that it adds. A program could choose the run by the first input it
	// sees. That gives nothing where all its traces have to meet the update. But two
	// complements in one intersection are broken on two inputs, and each could take a run of
	// its own: with @p one_run what was played before is one for every input.
	tref rules(bool one_run) const {
		use_hooks_guard<node> hooks_off(false);
		trefs always, once = ends, alike;
		if (one_run) for (tref x : said_before) alike.push_back(on_every_input(x));
		for (const auto& [_, s] : streams) {
			const tref x = is_replaced(s) ? named(s.read, "input_") : s.read;
			if (is_replaced(s))
				always.push_back(from(back, equal(ago(x, 0), ago(s.read, 0))));
			// the steps before the first one of the run are not known
			const tref beside = s.in_run ? named(s.read, "run_") : nullptr;
			if (beside) each_read(s, [&](int_t j) {
				once.push_back(from(j - 1,
					equal(ago(beside, j - 1), at_step(x, back - j)))); });
			if (one_run) each_read(s, [&](int_t j) {
				alike.push_back(on_every_input(
					tau::get(tau::bf, at_step(x, back - j)))); });
		}
		for (size_t i = 0; i < digits; ++i) {
			always.push_back(from(back, counts("clock_", i)));
			if (one_run) alike.push_back(on_every_input(
				value_at("clock_" + std::to_string(i), back - 1)));
			if (ends.empty()) continue;
			const std::string digit = std::to_string(i);
			always.push_back(from(1, counts("steps_", i)));
			always.push_back(tau::build_wff_or(tau::build_wff_neg(before(1)),
				tau::build_wff_neg(bit("steps_" + digit))));
			once.push_back(tau::build_wff_equiv(bit("steps_" + digit),
				bit_at("clock_" + digit, back - 1)));
		}
		if (end_is_read) {
			always.push_back(from(1, tau::build_wff_or(
				tau::build_wff_neg(bit("ended", 1)), bit("ended"))));
			once.push_back(bit("ended"));
			once.push_back(tau::build_wff_neg(after_end()));
		}
		tref all = tau::build_wff_and(alike);
		if (!held.empty()) all = tau::build_wff_and(all, tau::build_wff_and(held));
		if (!always.empty()) all = tau::build_wff_and(all,
			tau::build_wff_always(tau::build_wff_and(always)));
		if (!once.empty()) all = tau::build_wff_and(all,
			tau::build_wff_sometimes(tau::build_wff_and(once)));
		return all;
	}

	bool of_longer_run() const { return !shortest; }

	// Whether past operators read the shortest run on the trace.
	bool past_on_trace() const {
		return std::ranges::any_of(streams, [](const auto& s) { return s.second.whole; }); }

	// Whether the samples of past operators are all that the updates read of the run.
	bool told_by_samples() const {
		return !digits && std::ranges::none_of(streams, [](const auto& s) {
			return s.second.back || s.second.whole || !s.second.fixed.empty(); }); }

	// Whether past operators have samples whatever the update plays.
	bool has_samples() const { return !said_before.empty(); }

	// @p fm, an update or the rules of the runs, after a run that ends with just the samples
	// @p said at 1. Written as values they need no stream that keeps them. Each is replaced
	// where it is read, whatever form the comparison has: one that stayed in the update could
	// have another value there than in the rules, and a program would be found too often.
	tref after_samples(tref fm, const subtree_set<node>& said) const {
		use_hooks_guard<node> hooks_on(true);
		subtree_map<node, tref> values;
		for (tref x : said_before) {
			values.emplace(x, said.contains(x) ? build_bf_t_type<node>(bit_type)
				: build_bf_f_type<node>(bit_type));
			values.emplace(on_every_input(x), tau::_T());
		}
		return rewriter::replace<node>(fm, values);
	}

	// Adds to @p said the samples of past operators that the update @p fm, or with @p way -1
	// its complement, is easier to meet with at 1.
	void add_wished(tref fm, int way, subtree_set<node>& said) const {
		use_hooks_guard<node> hooks_off(false);
		subtree_map<node, tref> sample;
		for (tref x : said_before) sample.emplace(is_one(x), x);
		each_way(fm, way, [&](tref n, int grows) {
			const auto it = sample.find(n);
			if (it != sample.end() && grows > 0) said.insert(it->second);
			return it == sample.end();
		});
	}

private:
	struct stream {
		tref read = nullptr; // one of its reads
		int_t back = 0;      // how many steps of the run its moving reads reach
		std::set<int_t> fixed; // the steps of the run that others name, 1 for the last
		bool in_run = false; // whether a past operator reads it there
		bool whole = false;  // the same for the shortest run, on the trace
	};
	// Calls @p f with each step of the run at which @p s is read, 1 for the last. One read
	// far back asks nothing of the steps between.
	void each_read(const stream& s, const auto& f) const {
		const int_t moving = s.whole ? back : s.back;
		for (int_t j = 1; j <= moving; ++j) f(j);
		for (auto it = s.fixed.upper_bound(moving); it != s.fixed.end(); ++it) f(*it);
	}

	// Calls @p f with each part of @p fm and with 1 where @p way times @p fm grows with it,
	// -1 where it falls and 0 where it can do both. @p f says whether to look into the part.
	static void each_way(tref fm, int way, const auto& f) {
		std::set<std::pair<tref, int>> seen;
		auto walk = [&](auto& self, tref n, int grows) -> void {
			if (!seen.emplace(n, grows).second || !f(n, grows)) return;
			const auto& t = tau::get(n);
			for (size_t i = 0; i < t.children_size(); ++i)
				self(self, t.child(i), grows * operand_way(t.value.nt, i));
		};
		walk(walk, fm, way);
	}

	const bool shortest;
	const int wanted;
	subtree_map<node, bool> easier; // whether a goal had better hold, with `wanted`
	trefs held;                     // the goals so, at the first step of the update
	std::map<std::string, stream> streams; // of the updates, by their names
	std::string mark = "o__update_";
	int_t back = 1;
	size_t digits = 0; // of the counter for the clock of the run
	trefs ends;        // what is true at the last step of the run
	trefs said_before; // what past operators said there, whatever the update plays
	bool end_is_read = false; // whether something in them asks which step that is
	subtree_map<node, tref> written; // the parts of the updates on the trace
	subtree_map<node, tref> written_first; // the same at the first step (on_first_step)
	subtree_map<node, tref> samples;       // what each past operator said (said)
	const size_t bit_type = get_ba_type_id<node>(bool_carrier_type<node>());

	// What a past operator said in the run is one bit. So a quantifier around it is
	// written out where its variable has finitely many values, with a bit for each, and
	// for a longer run it holds no future operator where it can be written without.
	// Without the hooks, which could leave out a stream for one caller alone.
	tref resolved(tref fm) const {
		use_hooks_guard<node> hooks_off(false);
		fm = resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), fm);
		fm = eliminate_quantifiers_over_time<node>(fm).value_or(fm);
		return shortest ? fm : past_apart_from_future<node>(fm);
	}
	static bool is_future(tref n) {
		return is_child_temporal_quantifier<node>(n)
			&& is_future_op(tau::get(n)[0].value.nt);
	}
	static tref equal(tref x, tref y) {
		return tau::build_bf_eq(tau::get(tau::bf, x), tau::get(tau::bf, y)); }

	// `[t < n]`, and @p x from step @p n of the trace on.
	static tref before(int_t n) { return step_clock<node>(tau::ctn_lt, "t", n); }
	static tref from(int_t n, tref x) {
		return n ? tau::build_wff_or(before(n), x) : x; }

	// Whether the stream @p name of its own is 1, @p ago steps ago or at step @p n.
	tref is_one(tref x) const {
		return tau::build_bf_eq(x, build_bf_t_type<node>(bit_type)); }
	tref bit(const std::string& name, size_t ago = 0) const {
		return is_one(ago
			? tau::build_out_var_at_t_minus(mark + name, ago, bit_type)
			: tau::build_out_var_at_t(build_var_name<node>(mark + name), bit_type));
	}
	tref value_at(const std::string& name, int_t n) const {
		return tau::build_out_var_at_n(mark + name, n, bit_type); }
	tref bit_at(const std::string& name, int_t n) const {
		return is_one(value_at(name, n)); }

	// The value @p x of a stream at a fixed step is that of a constant.
	static tref on_every_input(tref x) {
		const auto& v = tau::get(x)[0];
		return tau::build_bf_eq(x, tau::build_bf_uconst("", "_w_ps_d_run_"
			+ std::to_string(get_io_time_point<node>(v.get())) + "_"
			+ get_var_name<node>(v.get()), v.get_ba_type()));
	}

	// The read @p v @p steps ago, at step @p n, or of the output @p prefix and its name.
	static tref ago(tref v, int_t steps) {
		return io_var_read_at<node>(v,
			step_after<node>(build_io_time_offset<node>("t"), -steps));
	}
	static tref at_step(tref v, int_t n) {
		return io_var_read_at<node>(v, tau::get_integer(n)); }
	tref named(tref v, const char* prefix) const {
		return read_of_output<node>(v, mark + prefix + get_var_name<node>(v)); }
	// Whether the stream is an input that is read in the run.
	static bool is_replaced(const stream& s) {
		return (s.back || s.whole || !s.fixed.empty())
			&& is_input_stream<node>(s.read); }

	// @p n, a formula at the first step of the update, as one at step 0 of the trace. A
	// past operator is asked at that step as a whole, also with a future one in it: its
	// operands are asked at the steps before, too.
	tref at_first_step(tref n) {
		const auto& t = tau::get(n);
		if (is_future(n)) return statement_from<node>(n, back,
			[this](tref x) { return on_trace(x); });
		if (!t.is(tau::wff) || is_connective(t[0].value.nt)
			|| (has_future_op<node>(n) && !is_child_past_quantifier<node>(n)))
			return rewrite_children<node>(n,
				[this](tref c, size_t) { return at_first_step(c); });
		const tref x = on_first_step(n);
		return has_past_op<node>(n) || reads_bare_time<node>(n)
			|| t.find_top(is<node, tau::constraint>)
			? tau::build_wff_sometimes(tau::build_wff_and(
				step_clock<node>(tau::ctn_eq, "t", back), x)) : x;
	}

	// @p n, a formula at the first step of the update, as one at that step of the trace.
	// For a longer run a past operator is not kept: it says there what its operands say and
	// what it said at the step before.
	tref on_first_step(tref n) {
		if (shortest || is_future(n) || !has_past_op<node>(n)) return on_trace(n);
		if (auto it = written_first.find(n); it != written_first.end())
			return it->second;
		tref x;
		if (is_child_past_quantifier<node>(n)) {
			const auto& op = tau::get(n)[0];
			const tref a = on_first_step(op.first()), b = on_first_step(op.second()),
				last = said(n);
			x = op.is(tau::wff_since)
				? tau::build_wff_or(b, tau::build_wff_and(a, last))
				: tau::build_wff_and(b, tau::build_wff_or(a, last));
		} else x = rewrite_children<node>(n,
			[this](tref c, size_t) { return on_first_step(c); });
		written_first.emplace(n, x);
		return x;
	}

	// @p n, a formula at a step of the update, as one at that step of the trace.
	tref on_trace(tref n) {
		if (auto it = written.find(n); it != written.end()) return it->second;
		tref x = n;
		if (is_child<node>(n, tau::io_var)) x = read(n);
		else if (is_child<node>(n, tau::constraint))
			x = !run_clock(n) ? shift_time_constraints<node>(n, back)
				: shortest ? on_clock_of_trace(n)
				: on_run_counter(tau::get(n)[0].get());
		else x = rewrite_children<node>(n,
			[this](tref c, size_t) { return on_trace(c); });
		if (!shortest && is_child_past_quantifier<node>(n)) {
			// before the update it is what it was at the last step of the run
			const auto& op = tau::get(x)[0];
			x = tau::get(tau::wff, tau::get(op.value, op.first(),
				tau::build_wff_conditional(before(back), said(n), op.second())));
		}
		written.emplace(n, x);
		return x;
	}

	// The read @p v of an update.
	tref read(tref v) const {
		if (is_replaced(streams.at(get_var_name<node>(v)))) v = named(v, "input_");
		return is_io_initial<node>(v) ? at_step(v, get_io_time_point<node>(v) + back) : v;
	}

	// The truth of @p n at the first step of the update as far as the future operators in it
	// give it, whose own is in @p holds.
	static zero_value known(tref n, const subtree_map<node, bool>& holds) {
		if (auto it = holds.find(n); it != holds.end())
			return { it->second ? zero_value::t_v : zero_value::f_v };
		const auto& t = tau::get(n);
		if (t.equals_T()) return { zero_value::t_v };
		if (t.equals_F()) return { zero_value::f_v };
		const tref o = op_of<node>(n);
		if (!o || !is_connective(tau::get(o).value.nt) || !t.find_top(is_future))
			return { zero_value::open_v };
		return connective_value(tau::get(o).value.nt, zero_algebra<node>{},
			[&](size_t i) { return known(tau::get(o).child(i), holds); });
	}

	// The same of the future operator @p q, from what its operands say there: `a U b` holds
	// where b does and fails where neither does.
	static zero_value settled(tref q, const subtree_map<node, bool>& holds) {
		using logic = zero_algebra<node>;
		const auto& op = tau::get(q)[0];
		const zero_value a = known(op.first(), holds), next{ zero_value::open_v };
		const bool goes_on = keeps_going(op.value.nt, 0);
		if (!is_binary_temporal_op(op.value.nt))
			return goes_on ? logic::conj(a, next) : logic::disj(a, next);
		const zero_value b = known(op.second(), holds);
		return goes_on ? logic::disj(b, logic::conj(a, next))
			: logic::conj(b, logic::disj(a, next));
	}

	// What the past operator @p p of an update said at the last step of the run. A future
	// operator in it that has not ended there goes on in the update, so it is asked for
	// each of the values that they can have at the first step of it. Those that others give
	// are not chosen: of untils one in another, each holds that is around one that does, and
	// n of them have n + 1 cases. A comparison with a step of the update itself is known
	// there and not before.
	tref said(tref p) {
		if (auto it = samples.find(p); it != samples.end()) return it->second;
		trefs later; // each after those in it
		subtree_set<node> seen;
		auto gather = [&](auto& self, tref n) -> void {
			if (!tau::get(n).is(tau::wff) || !seen.insert(n).second) return;
			const auto& op = tau::get(n)[0];
			for (size_t i = 0; i < op.children_size(); ++i) self(self, op.child(i));
			if (is_future(n)) later.push_back(n);
		};
		gather(gather, p);
		end_is_read = end_is_read || !later.empty();
		trefs at_first(later.size());
		const int_t last = last_fixed_step<node>(p);
		subtree_map<node, bool> holds;
		// the case that @p holds says, or the two for the next of these operators
		auto cases = [&](auto& self, size_t i) -> tref {
			if (i < later.size()) {
				auto with = [&](bool x) {
					holds.insert_or_assign(later[i], x);
					return self(self, i + 1);
				};
				const zero_value only = settled(later[i], holds);
				if (only.constant()) return with(only.kind == zero_value::t_v);
				if (!at_first[i]) at_first[i] = at_first_step(later[i]);
				if (wanted) {
					const auto it = easier.find(later[i]);
					const bool x = it == easier.end() || it->second;
					held.push_back(x ? at_first[i] : tau::build_wff_neg(at_first[i]));
					return with(x);
				}
				const tref yes = with(true);
				return tau::build_wff_conditional(at_first[i], yes, with(false));
			}
			check_limits();
			const tref sample = value_at("said_" + std::to_string(ends.size()),
				last < 0 ? 0 : last + back);
			if (last < 0) said_before.push_back(sample);
			subtree_map<node, tref> done;
			ends.push_back(tau::build_wff_equiv(is_one(sample),
				in_run(p, holds, done)));
			return is_one(sample);
		};
		const tref x = cases(cases, 0);
		samples.emplace(p, x);
		return x;
	}

	// Whether the run that is played beside the update has ended before this step.
	tref after_end() const {
		return tau::build_wff_and(tau::build_wff_neg(before(1)), bit("ended", 1)); }

	// The part @p n of a past operator at a step of the run that is played beside the
	// update. @p holds says which future operators hold at the first step of the update.
	tref in_run(tref n, const subtree_map<node, bool>& holds,
		subtree_map<node, tref>& done)
	{
		if (auto it = done.find(n); it != done.end()) return it->second;
		tref x = n;
		if (is_child<node>(n, tau::io_var)) {
			if (is_io_initial<node>(n)) x = read(n);
			else {
				streams.at(get_var_name<node>(n)).in_run = true;
				x = named(n, "run_");
			}
		} else if (is_child<node>(n, tau::constraint)) {
			// a step of the run is before every step that the update counts
			if (run_clock(n)) x = on_clock_of_trace(n);
			else x = ctn_holds_at<node>(tau::get(n)[0].get(), -1)
				? tau::_T() : tau::_F();
		} else x = rewrite_children<node>(n,
			[&](tref c, size_t) { return in_run(c, holds, done); });
		if (auto q = holds.find(n); q != holds.end()) x = tau::get(tau::wff,
			rewrite_children<node>(tau::get(x)[0].get(), [&](tref c, size_t) {
				return q->second ? tau::build_wff_or(after_end(), c)
					: tau::build_wff_and(tau::build_wff_neg(after_end()), c);
			}));
		done.emplace(n, x);
		return x;
	}

	// The clock of the run in the time constraint @p w, nullptr when it has another.
	static tref run_clock(tref w) {
		return tau::get(w).find_top(is_clock_of_run<node>); }

	// The constraint @p w on the clock of a run that begins with the trace.
	static tref on_clock_of_trace(tref w) {
		return rewriter::replace<node>(w, run_clock(w),
			tau::get(tau::ctnvar, std::string("t")));
	}

	// The digit @p i of the counter @p name one step after the last. It goes up by one and
	// stays at its largest value.
	tref counts(const std::string& name, size_t i) const {
		tref all = tau::_T(), carry = tau::_T();
		for (size_t j = 0; j < digits; ++j) {
			const tref digit = bit(name + std::to_string(j), 1);
			if (j < i) carry = tau::build_wff_and(carry, digit);
			all = tau::build_wff_and(all, digit);
		}
		const std::string digit = name + std::to_string(i);
		return tau::build_wff_equiv(bit(digit), tau::build_wff_or(all,
			tau::build_wff_xor(bit(digit, 1), carry)));
	}

	// Whether the counter for the clock of the run is below @p n.
	tref run_below(int_t n) const {
		tref below = tau::_F();
		for (size_t i = 0; i < digits; ++i) {
			const tref zero = tau::build_wff_neg(bit("clock_" + std::to_string(i)));
			below = (n >> i) & 1 ? tau::build_wff_or(zero, below)
				: tau::build_wff_and(zero, below);
		}
		return below;
	}

	// The time constraint @p c on the clock of the run.
	tref on_run_counter(tref c) const {
		const int_t n = constraint_numeral<node>(c);
		const bool first = ctn_holds_at<node>(c, n - 1), at = ctn_holds_at<node>(c, n),
			last = ctn_holds_at<node>(c, n + 1);
		// it changes its value at its number, at the step after it or at both
		const tref then = first == last ? tau::build_wff_or(run_below(n),
				tau::build_wff_neg(run_below(n + 1)))
			: run_below(first == at ? n + 1 : n);
		return first ? then : tau::build_wff_neg(then);
	}
};

// A union that is being taken apart, and the one that it is a side of.
template <typename... BAs>
struct union_taken_apart {
	const tau_ba<BAs...>& set;
	union_taken_apart* outer;
	std::optional<bool> shared_hold; // what shared_operands_hold found
};

// Whether @p test holds for the operands together that all sides of @p u share, those
// that are no union. The unions around it are asked first, each once: they share fewer.
// Operands that cannot be decided so say nothing.
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> shared_operands_hold(union_taken_apart<BAs...>& u, const auto& test) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<bool> r;
	if (u.outer) {
		TAU_TRY(const bool outer, shared_operands_hold(*u.outer, test));
		if (!outer) return r.with_value(false);
	}
	if (u.shared_hold) return r.with_value(*u.shared_hold);
	std::optional<tau_ba<BAs...>> all;
	for (tref o : get_cnf_bf_clauses<node>(element_term_tree(u.set))) {
		TAU_TRY(const auto operand, value_of_term<BAs...>(o));
		std::vector<tau_ba<BAs...>> parts;
		if (tau::get(o).child_is(tau::bf_neg)) {
			TAU_TRY_VOID(intersection_parts<BAs...>(tau::get(o)[0].first(), parts));
		}
		if (parts.size() < 2) {
			TAU_TRY_VOID(union_sides(operand, parts));
		}
		if (parts.size() < 2) all.emplace(all ? *all & operand : operand);
	}
	u.shared_hold = !all || test(*all).value_or(true);
	return r.with_value(*u.shared_hold);
}

// Whether @p test holds for one of the intersections whose union @p x is. Each is made
// when it is asked: a symmetric difference of n sets is a union of 2^(n-1) of them.
// Where @p test fails for some operands, it fails for each intersection with them. So
// once one side has failed, the operands that all sides share are asked before another
// is. Two sets that exclude each other beside n unions are two questions then, not 2^n.
// With @p shared_first they are asked before any side: one question more, about fewer
// operands, where some side holds, and the only one where they exclude each other.
template <typename... BAs>
requires BAsPack<BAs...>
static result<bool> any_intersection(const tau_ba<BAs...>& x, const auto& test,
	bool shared_first, union_taken_apart<BAs...>* outer = nullptr)
{
	result<bool> r;
	std::vector<tau_ba<BAs...>> sides;
	if (is_expression(x)) {
		TAU_TRY_VOID(union_sides(x, sides, true));
	}
	if (sides.empty()) return test(x);
	union_taken_apart<BAs...> here{ x, outer, {} };
	for (size_t i = 0; i < sides.size(); ++i) {
		check_limits();
		if (i || shared_first) {
			TAU_TRY(const bool shared, shared_operands_hold(here, test));
			if (!shared) return r.with_value(false);
		}
		TAU_TRY(const bool holds, any_intersection(sides[i], test, false, &here));
		if (holds) return r.with_value(true);
	}
	return r.with_value(false);
}

// The element @p x with @p change of the formula of each specification in it.
template <typename... BAs>
static result<tau_ba<BAs...>> with_formulas(const tau_ba<BAs...>& x, auto&& change) {
	using element = tau_ba<BAs...>;
	auto changed = [&change](const element& e) {
		return result<element>{}.with_value(element(change(element_main(e)))); };
	return is_expression(x) ? value_of_term<BAs...>(element_term_tree(x), changed)
		: changed(x);
}

// Whether the update @p x, or with @p one its complement, has a program after one of the
// runs of @p updates. Nothing when this fails or is left to a longer run.
template <typename... BAs>
static std::optional<bool> has_program_after(const tau_ba<BAs...>& x, bool one,
	after_any_run<typename tau_ba<BAs...>::node>& updates)
{
	using element = tau_ba<BAs...>;
	using node = typename element::node;
	using tau = tree<node>;
	std::optional<element> set;
	if (is_expression(x)) {
		auto spelled = with_calls_expanded(x);
		if (!spelled.has_value() || !is_expression(spelled.value())) return {};
		const tref term = element_term_tree(spelled.value());
		any_literal<BAs...>(term, [&updates](const element& e) {
			updates.add(element_main(e));
			return false;
		}, /*check_type=*/false);
		auto after = with_formulas<BAs...>(spelled.value(), updates);
		if (!after.has_value()) return {};
		set.emplace(std::move(after.value()));
	} else {
		const tref main = expanded_main(x);
		updates.add(main);
		set.emplace(updates(main));
	}
	auto has_program = [&](const element& y) -> result<bool> {
		result<bool> r;
		// after a run with just the samples @p said at 1, or after any
		auto has_one = [&](bool one_run, const subtree_set<node>* said) -> result<bool> {
			result<bool> r;
			auto after = [&](tref fm) { return said ? updates.after_samples(fm, *said) : fm; };
			TAU_TRY(const auto update, with_formulas<BAs...>(y, after));
			TAU_TRY(const bool never,
				(element(after(updates.rules(one_run))) & update).is_zero());
			return r.with_value(!never);
		};
		subtree_set<node> said;
		auto wish = [&](const element& e, int way) {
			updates.add_wished(element_main(e), way, said); };
		const trefs operands = is_expression(y)
			? get_cnf_bf_clauses<node>(element_term_tree(y)) : trefs{};
		if (operands.empty()) wish(y, 1);
		for (tref o : operands) any_literal<BAs...>(o, [&](const element& e) {
			wish(e, tau::get(o).child_is(tau::bf_neg) ? -1 : 1);
			return false;
		}, /*check_type=*/false);
		if (!decision_awaits_inputs(y, false)) {
			// The run that suits it best is the smaller question, where its samples need no
			// stream. It can show a program.
			if (updates.has_samples()) {
				TAU_TRY(const bool best, has_one(false, &said));
				if (best) return r.with_value(true);
			}
			return has_one(false, nullptr);
		}
		// One run comes before all the complements. With past operators that read it on
		// the trace they are one game, which has the states of them all. Their samples
		// tell a run without that. The game grows with each complement and the samples
		// with each goal in a past operator, so this is left to the samples where there
		// are fewer goals.
		if (updates.past_on_trace() && std::cmp_less_equal(updates.goals_in_past,
			std::ranges::count_if(operands, [](tref o) {
				return tau::get(o).child_is(tau::bf_neg); }))) return r;
		// It has a program where it has one after the run that suits each operand best, and
		// none where it has none with a run for each input. Each complement is asked on its
		// own with a run for each input, and where samples are all that is read of a run
		// also after the best one, which they fix. That one is asked first then, as it can
		// show a program.
		const bool fixed = updates.told_by_samples();
		for (const bool best : { fixed, !fixed }) {
			TAU_TRY(const bool has, has_one(best, best ? &said : nullptr));
			if (has == best) return r.with_value(best);
		}
		return has_one(true, nullptr);
	};
	// Longer runs are asked where the shortest one gives no program, and mostly there is none.
	// A side is large there: its statements on the clock of the run are one game, whatever
	// streams they have.
	const auto some = any_intersection(one ? ~*set : *set, has_program, updates.of_longer_run());
	if (!some.has_value()) return {};
	return some.value();
}

// Whether @p x is 0 (1 with @p one) as an update, whatever the run played before
// (after_any_run). False too when this fails. One that has a program after the shortest
// run is not 0. Longer runs are asked where that gives none and they can be told apart.
template <typename... BAs>
static bool same_after_any_run(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	after_any_run<node> shortest(true);
	auto some = has_program_after(x, one, shortest);
	if (shortest.tell_length && !some.value_or(false)) {
		// The one way that suits it best needs each past operator once, and all of them
		// once for each way. So it is asked first where there are several.
		if (shortest.goals_in_past > 1) {
			after_any_run<node> best(false, one ? -1 : 1);
			some = has_program_after(x, one, best);
			if (some.value_or(false)) return false;
		}
		after_any_run<node> any(false);
		some = has_program_after(x, one, any);
	}
	return !some.value_or(true);
}

// Whether step 0 tells of the update @p x: where it is not 0 from there, or with @p one
// not 1, it is not so after some run either. It tells where @p x reads no step before its
// own. Else one trace has to show it: two complements in one intersection are broken on
// two, which can begin with different steps from step 0 and have one run before them in an
// update. The first steps of a run are free where only lookbacks read them. A past operator
// says at step 0 that no step was played, and the clock of the run is 0 there, as neither
// is in any update. So with one of them the first step has to be one that can come twice.
template <typename... BAs>
static bool step_zero_tells(const tau_ba<BAs...>& x, bool one) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const bool past = reads_steps_before(x);
	if (!past && !tau::get(expanded_main(x)).find_top([](tref v) {
		return is_child<node>(v, tau::io_var) && (fixed_before_start<node>(v)
			|| get_io_var_shift<node>(v) > 0); })) return true;
	return (!past || first_step_can_come_twice(x)) && !decision_awaits_inputs(x, one);
}

// Whether @p x is 0 or 1 from step 0 only because something it asks for once can be
// met by a comparison with a step before (`x[t-k]`): `F (o1[t] != o1[t-1])`, typed in
// place or in the body of a definition, or the complement of `G (o1[t] = o1[t-1])`. As
// a specification it is not met at the steps its lookback reaches before step 0. As
// an update it is asked with the steps the run played: after o1 = 1 the update
// `(F (o1[t] != o1[t-1])) && G (o1[t] = 0)` is met at once, and from step 0 it has no
// program. So such a value is read as an update too (read_with_run), or
// it would be 0 and be dropped. A value that is 0 or 1 whatever the run played
// (same_after_any_run) is not: a program that asks whether an update is 0 is told so.
// Of any other value, normalize_tau drops the paths that are 0 from step 0, so it is
// read as an update too when one of them is not 0 after every run. A
// path that reads an input is never dropped. A decision that fails here is made again,
// and reported, by the step that reads the value.
template <typename... BAs>
static bool goal_looks_back(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	if (!x.nso_rr.main) return false;
	const tref main = expanded_main(x);
	if (get_deepest_lookback<node>(main) <= 0) return false;
	const bool expression = is_expression(x);
	// a complement or a symmetric difference breaks an always statement once
	if (!holds_goal<node>(main) && !(expression
		&& tau::get(element_term_tree(x)).find_top([](tref n) {
			return tau::get(n).is(tau::bf_neg)
				|| tau::get(n).is(tau::bf_xor); }))) return false;
	for (const bool top : { false, true })
		if (x == top) return !same_after_any_run(x, top);
	if (expression) return any_literal<BAs...>(element_term_tree(x),
		[](const auto& e) { return goal_looks_back(e); });
	auto normal = normalizer_keeping_parts<node>(main);
	if (!normal.has_value()) return false;
	// each path is asked as it is met, since n unions beside each other make 2^n
	for (tref path : expression_paths<node>(normal.value())) {
		// the only path is the whole, which was asked above
		if (tau::subtree_equals(path, normal.value())) return false;
		if (get_deepest_lookback<node>(path) <= 0 || !holds_goal<node>(path)
			|| atom_has_any_input<node>(path)) continue;
		const tau_ba<BAs...> side(path);
		if (side == false && !same_after_any_run(side, false)) return true;
	}
	return false;
}

// Adds to @p sides the elements whose union the expression @p x is, none when
// it is no union. A symmetric difference is `(a & b') | (a' & b)`, and under a
// complement `(a & b)'` is `a' | b'` and `(a ^ b)'` is `a' ^ b`. So is an
// intersection with the complement of one, `a & (b & c)'`, which is `(a & b')
// | (a & c')`: each has one statement to break, where the whole can ask for
// a game over all of them. They come shortest first, as one that is not empty
// ends the question. Any other intersection is not taken apart: a program can
// leave two sets on different inputs, which no single trace shows. With
// @p of_operands one with a union among its operands is, `a & (b ^ c)`, too.
template <typename... BAs>
requires BAsPack<BAs...>
static result<void> union_sides(const tau_ba<BAs...>& x,
	std::vector<tau_ba<BAs...>>& sides, bool of_operands)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	result<void> r;
	tref t = element_term_tree(x);
	if (!t || !tau::get(t).has_child()) return r;
	if (tau::get(t).child_is(tau::bf_and)) {
		// the first complement of an intersection beside the other operands
		trefs operands = get_cnf_bf_clauses<node>(t);
		// adds @p side, one of the operand i, with the other operands
		auto add_beside = [&](tau_ba<BAs...> side, size_t i) -> result<void> {
			result<void> r;
			std::optional<tau_ba<BAs...>> all(std::move(side));
			for (size_t k = 0; k < operands.size(); ++k) {
				if (k == i) continue;
				TAU_TRY(auto o, value_of_term<BAs...>(
					operands[k]));
				all.emplace(o & *all);
			}
			sides.push_back(std::move(*all));
			return r;
		};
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
				TAU_TRY_VOID(add_beside(~parts[next.second], i));
			}
			return r;
		}
		for (size_t i = 0; of_operands && i < operands.size(); ++i) {
			std::vector<tau_ba<BAs...>> of_one;
			TAU_TRY(auto operand, value_of_term<BAs...>(operands[i]));
			TAU_TRY_VOID(union_sides(operand, of_one));
			for (const auto& side : of_one) {
				TAU_TRY_VOID(add_beside(side, i));
			}
			if (!of_one.empty()) return r;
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

// One false answer settles the whole question, even after an undecided
// part. Only when no part says false does the first failure matter.
static result<bool> decide_all(result<bool> r, const auto& all, auto test) {
	std::optional<report> undecided;
	for (const auto& part : all) {
		auto answer = test(part);
		if (!answer.has_value()) {
			if (!undecided) undecided = std::move(answer).report();
		} else if (!answer.value()) return r.with_value(false);
	}
	if (!undecided) return r.with_value(true);
	r.append(std::move(*undecided));
	return r;
}

} // namespace tau_ba_detail

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> tau_ba<BAs...>::decide(bool one) const {
	++ba_fold_effects;
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	if (!nso_rr.main) return result<bool>{}.with_value(!one);
	// Whatever sets the literals are, `A & A'` is 0. This decides no literal, so it
	// answers also where a decision is refused, and before the run's steps are known.
	const tref fewer = tau_ba_detail::is_expression(*this)
		? tau_ba_detail::term_function<BAs...>::reduced(
			tau_ba_detail::element_term_tree(*this)) : nullptr;
	if (fewer && (one ? tau::get(fewer).equals_1() : tau::get(fewer).equals_0()))
		return result<bool>{}.with_value(true);
	// The steps before an update are known only to the run. Even a
	// decision of one of its parts from step zero can change the update. So
	// it is 0 or 1 only where it is so after every run. Step zero is asked first where
	// it can show that it is not (step_zero_tells). That question is the smaller one:
	// it has no clock that tells the update from the run.
	if (tau_ba_detail::read_with_run(*this)) {
		result<bool> r;
		TAU_TRY(const bool shown, run_normalizes_to(*this, one));
		if (shown) return r.with_value(true);
		const tau_ba<BAs...> alone(*this, false, written_relative);
		return r.with_value(
			(!tau_ba_detail::step_zero_tells(alone, one) || alone == one)
			&& tau_ba_detail::same_after_any_run(alone, one));
	}
	if (tau_ba_detail::expression_calls(*this)) {
		result<bool> r;
		TAU_TRY(auto x, tau_ba_detail::with_calls_expanded(*this));
		TAU_TRY(bool answer, x.decide(one));
		return r.with_value(answer);
	}
	// Repeated literals can cancel before the decision compiles them.
	if (fewer)
		if (auto x = tau_ba_detail::with_fewer_literals<BAs...>(*this, fewer))
			return x->decide(one);

	// A union is empty exactly when every side is. For a symmetric
	// difference these are the two inclusions that decide equality.
	if (!one && tau_ba_detail::is_expression(*this)) {
		result<bool> r;
		std::vector<tau_ba<BAs...>> sides;
		TAU_TRY_VOID(tau_ba_detail::union_sides(*this, sides));
		if (!sides.empty()) return tau_ba_detail::decide_all(std::move(r),
			sides, [](const auto& side) { return side.is_zero(); });
	}
	// A literal's complement exchanges the two questions. In particular
	// S' = 1 asks S = 0 on the original text, even when S reads inputs.
	const bool inputs = tau_ba_detail::has_input_term(*this);
	if (term && tau::get(term->get()).child_is(tau::bf_neg)) {
		auto c = tau_ba_detail::constant_of_term<BAs...>(
			tau::get(term->get())[0].first());
		if (c && !c->term && c->nso_rr.main
			&& ((!one && inputs) || keeps_quantifier_over_time<node>(
				c->nso_rr.main->get()))) return c->decide(!one);
	}
	if (inputs)
		return term_is_zero<BAs...>(one
			? tau_ba_detail::complement_term(*this) : term->get());
	using cache = detail::tau_decision_cache<node>;
	auto& verdicts = one ? cache::template verdicts<true>()
		: cache::template verdicts<false>();
	return cached_tau_ba_predicate(*this, verdicts,
		[this, one]() -> result<bool> {
			result<bool> r;
			TAU_TRY(tref fm, decided_constant<node>(nso_rr, run_update));
			// Start the written statements before a normal form can join
			// G (all x F A) to a rule that looks back. The ordinary decision
			// then chooses between the written and normalized questions.
			const bool kept = keeps_quantifier_over_time<node>(fm);
			if (!kept) {
				if (one && negates_realizable(*this)) return r.with_value(false);
				TAU_TRY(fm, normalizer<node>(fm));
			}
			if (ba_component_factoring) {
				TAU_TRY(int factored, one
					? factored_tau_valid<node>(fm)
					: factored_tau_realizable<node>(fm));
				if (factored >= 0)
					return r.with_value(factored == (one ? 1 : 0));
			}
			LOG_DEBUG << (one ? "Validity of the whole constant: "
				: "Realizability of the whole constant: ")
				<< LOG_FM(fm);
			TAU_TRY(tref started, constant_at_step_zero<node>(fm));
			// A witness against zero is a program. Against one it is
			// a single violating trace, with its inputs chosen too.
			auto test = [kept, one](tref part) -> result<bool> {
				result<bool> r;
				if (kept && (!one || keeps_quantifier_over_time<node>(part))) {
					const inner_question_scope quiet;
					const definitions_scope<node> session;
					const tau_ba_detail::literal_stream_types_scope<node> own_types{
						program_set_expr<node>::literal(part) };
					if (one) {
						use_hooks_guard<node> hooks_off(false);
						part = inputs_as_outputs<node>(negation_decided<node>(part),
							definitions<node>::instance().get_io_context());
					}
					TAU_TRY(bool witness, api<node>::sat_prepared(part));
					return r.with_value(!witness);
				}
				if (one) return is_tau_impl<node>(tau::_T(), part);
				TAU_TRY(bool realizable, is_tau_formula_sat<node>(part));
				return r.with_value(!realizable);
			};
			if (!one) {
				TAU_TRY(bool empty, test(started));
				return r.with_value(empty);
			}
			// A program can produce any one trace, so every conjunct
			// must hold on every trace. A plain conjunct can settle
			// this before any question about a retained value.
			auto parts = kept ? written_conjuncts<node>(started)
				: get_cnf_wff_clauses<node>(started);
			if (kept) std::stable_partition(parts.begin(), parts.end(),
				[](tref p) { return !keeps_quantifier_over_time<node>(p); });
			return tau_ba_detail::decide_all(std::move(r), parts, test);
		});
}

template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_ba<BAs...>::term_constant(bool one) {
	const size_t tid = tau_type_id<node>();
	return tau_ba<BAs...>(rewriter::rules{}, one ? tau::_T() : tau::_F(),
		one ? tau::build_bf_t_type(tid) : tau::build_bf_f_type(tid));
}

namespace tau_ba_detail {

// The main of @p x with its own rules and the session's definitions
// applied: a constant read only in a definition's body is read by the
// element. The main itself when it calls no definition; the main as it is
// when the application fails (its report waits for the next boundary).
template <typename... BAs>
static tref expanded_main(const tau_ba<BAs...>& x) {
	using node = typename tau_ba<BAs...>::node;
	tref m = element_main(x);
	if (!m || needs_no_definitions(x, m)) return m;
	auto applied = apply_defs_to_constant<node>(x.nso_rr, x.run_update);
	if (!applied.has_value()) {
		note_pending_failure(std::move(applied));
		return m;
	}
	return applied.value();
}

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

} // namespace tau_ba_detail

/** @internal @copydoc tau_with_term @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> tau_with_term(const tau_ba<BAs...>& x, tref term) {
	result<tau_ba<BAs...>> r;
	TAU_TRY(auto v, tau_ba_detail::value_of_term<BAs...>(term));
	return r.with_value(tau_ba<BAs...>(v, x.run_update,
		x.written_relative));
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

/// Normalizes a tau_ba constant: applies its rec relations to the main
/// formula (apply_defs_to_constant) and simplifies its unrealizable and valid
/// subformulas (simp_tau_unsat_valid) where a retained quantifier does
/// not need the written text. The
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
		TAU_TRY(tref applied, decided_constant<node>(fm.nso_rr, fm.run_update));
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
			&& tau_ba_detail::needs_no_definitions(fm, t);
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
	const tref key = fm.nso_rr.main->get();
	const bool memoize = tau_ba_detail::needs_no_definitions(fm, key);
	auto& memo = cache::normalize_memo();
	if (memoize) {
		if (auto it = memo.find(key); it != memo.end())
			return result<tau_ba<BAs...>>{ with_term(it->second) };
	}
	result<tau_ba<BAs...>> r;
	TAU_TRY(tref applied, decided_constant<node>(fm.nso_rr, fm.run_update));
	// Simplifying a value is optional. For a retained choice it would
	// ask validity of the whole text (a search on the opposite question)
	// and then decide individual paths. Leave both questions to decide(),
	// which knows which comparison is needed and starts the text first.
	if (keeps_quantifier_over_time<node>(applied))
		return r.with_value(with_term(applied));
	const bool may_be_valid = !negates_realizable(fm);
	LOG_DEBUG << "Constant to normalize: " << LOG_FM(applied);
	TAU_TRY(tref simplified, simp_tau_unsat_valid<node>(applied, 0, false,
		may_be_valid));
	if (memoize && !bdd_node_table_exhausted
		&& time_budget_exhausted().empty())
	{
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

// Keep a relative read until its start is known, even if its main folded.
template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_one(const tau_ba<BAs...>& fm) {
	return !fm.written_relative && tau_ba_detail::literal_truth(fm) == true;
}

template <typename... BAs>
requires BAsPack<BAs...>
bool is_tau_syntactic_zero(const tau_ba<BAs...>& fm) {
	return !fm.written_relative && tau_ba_detail::literal_truth(fm) == false;
}

namespace tau_ba_detail {

// The same formulas supply candidate values and rule out fresh names.
// Include the rules and every literal, since a fresh output must be free
// in the whole set.
template <typename... BAs>
void split_avoided(const tau_ba<BAs...>& x, trefs& avoid) {
	if (tref m = expanded_main(x)) avoid.push_back(m);
	for (const auto& [head, body] : x.nso_rr.rec_relations) {
		avoid.push_back(head->get());
		avoid.push_back(body->get());
	}
	any_literal<BAs...>(element_term_tree(x), [&](const auto& e) {
		split_avoided(e, avoid);
		return false;
	});
}

// Try the first four visible typed outputs in (name, type) order.
// A nested value has its own specification.
template <NodeType node>
static std::vector<std::pair<std::string, size_t>> split_streams(const trefs& fms) {
	using tau = tree<node>;
	constexpr size_t split_streams_max = 4;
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
template <NodeType node>
static trefs split_values(size_t type) {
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

// A test D on an existing output splits E when E & D and E & D' both
// hold programs: E & (E & D)' = E & D' in every Boolean algebra. Try the type's points first, then the constants as
// written. If every program writes c, no other point can split that output.
template <typename... BAs>
requires BAsPack<BAs...>
static std::optional<tau_ba<BAs...>> split_over_read_streams(
	const tau_ba<BAs...>& e, const trefs& named)
{
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	for (const auto& [name, type] : split_streams<node>(named)) {
		trefs values = split_values<node>(type);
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

// A split becomes part of the printed value. Use a fresh output only
// when no test on an existing output gave a proper part.
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> splitter(const tau_ba<BAs...>& fm, splitter_type) {
	using value = tau_ba<BAs...>;
	using node = typename value::node;
	const tau_ba_detail::own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	result<value> r;
	const value e(fm, false); // a split carries no update mark
	const bool nonempty = !e.is_zero().value_or(true);
	trefs named;
	tau_ba_detail::split_avoided(e, named);
	if (nonempty)
		if (auto part = tau_ba_detail::split_over_read_streams(e, named))
			return r.with_value(std::move(*part));
	return r.with_value(e & value(temporal_split_guard_avoiding<node>(named)));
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
			const auto written = unread_constant_text<node>(c.get());
			const charvar_scope<node> names(written.charvar);
			TAU_TRY(auto parsed, parse_tau<BAs...>(written.text));
			auto* e = std::get_if<tau_ba<BAs...>>(&parsed.first);
			if (!e) return refuse(t);
			return mapped(*e);
		}
		if (auto e = constant_of_term<BAs...>(t)) return mapped(*e);
		return refuse(t);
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
		acc.emplace(combine(*acc, next, c.get_type()));
	}
	if (normalized && element_term_tree(*acc) == t && !acc->run_update
		&& !acc->written_relative && acc->nso_rr.rec_relations.empty()
		&& !bdd_node_table_exhausted && time_budget_exhausted().empty())
		normalized->emplace(t, element_main(*acc));
	return r.with_value(std::move(*acc));
}

// Whether the body @p b of a statement is compared with others: it holds no
// operator that looks ahead and no call. Its time constraints and past operators are
// read as truth values (constraints_as_values, past_as_streams).
template <NodeType node>
static bool is_plain_body(tref b) {
	using tau = tree<node>;
	return !tau::get(b).find_top([](tref n) {
		const auto& t = tau::get(n);
		return is_future_temporal_quantifier<node>(n) || t.is(tau::ref)
			|| (t.is(tau::constraint) && t[0].children_size() != 2)
			// what a past operator says can change with a variable bound around it
			|| (is_logical_or_functional_quant<node>(n)
				&& holds_past_operator<node>(n));
	});
}

// The body @p b with each past operator (`S`, `T`, so also `O` and `H`) as a truth
// value of the step it is read at, `s[t] = 0` for a stream of its own: one for the same
// text in all bodies that are read with @p streams. What it says depends on the steps
// before, of which a body says nothing.
template <NodeType node>
static tref past_as_streams(tref b, subtree_map<node, tref>& streams) {
	using tau = tree<node>;
	auto value = [&streams](tref n) -> tref {
		if (!is_child_past_quantifier<node>(n)) return n;
		const auto [it, fresh] = streams.try_emplace(n, nullptr);
		if (fresh) it->second = tau::build_bf_eq_0(tau::build_out_var_at_t(
			build_var_name<node>("_past" + std::to_string(streams.size())),
			get_ba_type_id<node>(tau_type<node>())));
		return it->second;
	};
	return pre_order<node>(b).apply_unique_until_change(value);
}

// The body @p b with each time constraint as a truth value, `v = 0` for a
// variable of its own: one for `[t < n]` however it is written, `[t >= n]` as
// its negation, and one for `[t = n]`. An implication that holds for all their
// values holds at every step. The clock of the run has variables of its own. With
// @p of_run the constraints on `t` stay.
template <NodeType node>
static tref constraints_as_values(tref b, bool of_run = false) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref w : tau::get(b).select_top(is_child<node, tau::constraint>)) {
		tref c = tau::get(w)[0].get();
		const bool run = tau::get(c).find_top(is_clock_of_run<node>) != nullptr;
		if (of_run && !run) continue;
		const int_t n = constraint_numeral<node>(c);
		// no step after the last one a time point has
		if (n == std::numeric_limits<int_t>::max()) continue;
		const bool before = ctn_holds_at<node>(c, n - 1),
			at = ctn_holds_at<node>(c, n),
			after = ctn_holds_at<node>(c, n + 1);
		// one step or all but one, else the steps before n or up to n
		const std::string name = (run ? "_run" : "") + (before == after
			? "_step" + std::to_string(n)
			: "_before" + std::to_string(n + (before == at ? 1 : 0)));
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
		const int_t n = constraint_numeral<node>(c);
		// a constraint changes its value next to its number only
		if (n > from) continue;
		const bool at = ctn_holds_at<node>(c, from);
		if (at == ctn_holds_at<node>(c, from + 1))
			values.emplace(w, at ? tau::_T() : tau::_F());
	}
	return values.empty() ? b : rewriter::replace<node>(b, values);
}

// The streams and uninterpreted constants of @p fm. One that has none shares the empty
// name with the others like it.
template <NodeType node>
static std::set<std::string> names_in(tref fm) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		names.insert(get_var_name<node>(v));
	for (tref u : tau::get(fm).select_top(is_uconst<node>))
		names.insert(tau::get(u).to_str());
	if (names.empty()) names.insert("");
	return names;
}

// The places in @p names of those that share a name with the first one, or with one that
// does. The others have a part in it only where they contradict each other.
inline std::vector<size_t> beside_the_first(
	const std::vector<const std::set<std::string>*>& names)
{
	index_groups groups(names.size());
	std::map<std::string, size_t> first;
	for (size_t i = 0; i < names.size(); ++i)
		for (const auto& name : *names[i]) groups.join_by(first, name, i);
	std::vector<size_t> with;
	for (size_t i = 1; i < names.size(); ++i)
		if (groups.root(i) == groups.root(0)) with.push_back(i);
	return with;
}

// Whether `G p` is below `G q` for the plain bodies @p p and @p q, where q at a
// step follows from p at several. A constant writes a rule that reads k steps
// ahead k steps later, `[t < k] || ...`, each rule by its own k, so one rule
// and its parts are asked at different steps. The conjuncts of q are asked one
// by one, each beside the conjuncts of p it hangs together with by their names
// (beside_the_first): at a step s from which the guards of both are over, q at s - m
// follows from p at the steps up to s.
template <NodeType node>
static bool is_always_below_over_steps(tref p, tref q, bool& undecided) {
	using tau = tree<node>;
	constexpr int_t most = 4; // steps, each a copy of p
	// the steps before the first one at which c asks anything
	auto silent = [](tref c) {
		int_t k = 0;
		while (k <= most && zero_at<node>(c, k).kind == zero_value::t_v) ++k;
		return k;
	};
	struct rule { tref fm; std::set<std::string> names; int_t silent, ahead; };
	auto rule_of = [&](tref c) -> rule {
		return { c, names_in<node>(c), silent(c), max_forward_offset<node>(c) }; };
	std::vector<rule> rules;
	for (tref c : get_cnf_wff_clauses<node>(p)) rules.push_back(rule_of(c));
	for (tref c : get_cnf_wff_clauses<node>(q)) {
		// an update asks at its first step what waits for the run's clock alone
		const rule asked = rule_of(constraints_as_values<node>(c, true));
		std::vector<const std::set<std::string>*> names{ &asked.names };
		for (const rule& x : rules) names.push_back(&x.names);
		const std::vector<size_t> beside = beside_the_first(names);
		int_t m = 0, ahead = asked.ahead;
		for (size_t i : beside) {
			m = std::max(m, rules[i - 1].silent);
			ahead = std::max(ahead, rules[i - 1].ahead);
		}
		const int_t last = m + asked.silent;
		if (last > most) return false;
		use_hooks_guard<node> hooks_on(true);
		auto at = [&](tref f, int_t back) {
			return constraints_as_values<node>(constraints_from_step<node>(
				delay_part<node>(f, back + ahead), last + ahead)); };
		tref from = tau::_T();
		for (size_t i : beside) for (int_t j = 0; j <= last; ++j)
			from = tau::build_wff_and(from, at(rules[i - 1].fm, j));
		auto implied = is_nso_impl<node>(from, at(c, m));
		if (!implied.has_value()) return undecided = true, false;
		if (!implied.value()) return false;
	}
	return true;
}

// Collect the plain bodies of G in a meet, or of F in a join. Other
// temporal statements stay separate. A bare conjunct holds at every step.
template <NodeType node>
static trefs grouped_statements(const trefs& clauses, bool meet) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	auto wrap = [meet](tref b) {
		return meet ? tau::build_wff_always(b) : tau::build_wff_sometimes(b);
	};
	trefs out;
	tref plain = nullptr;
	for (tref c : clauses) {
		const auto& t = tau::get(c);
		const bool wrapped = t.child_is(meet ? tau::wff_always : tau::wff_sometimes);
		if (!wrapped && (!meet || t.find_top(is_temporal_quantifier<node>))) {
			out.push_back(c);
			continue;
		}
		const tref body = wrapped ? t[0].first() : c;
		for (tref b : meet ? get_cnf_wff_clauses<node>(body)
			: get_dnf_wff_clauses<node>(body))
		{
			if (!is_plain_body<node>(b)) out.push_back(wrap(b));
			else if (!plain) plain = b;
			else plain = meet ? tau::build_wff_and(plain, b)
				: tau::build_wff_or(plain, b);
		}
	}
	if (plain) out.push_back(wrap(plain));
	return out;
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
	auto global = [&](tref s) { return is(s, tau::wff_always) || bare(s); };
	auto global_body = [&](tref s) {
		return is(s, tau::wff_always) ? body(s) : s; };
	const trefs left = grouped_statements<node>(xs, true);
	const trefs right = grouped_statements<node>(ys, false);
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
		subtree_map<node, tref> past;
		from = past_as_streams<node>(from, past);
		to = past_as_streams<node>(to, past);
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

// Try the Boolean combination first, then compare whole statements
// with the same budget. An undecided implication must survive both tries.
template <NodeType node>
static bool below_by_statements(tref a, tref b, bool& undecided) {
	statement_comparison state;
	const bool below = is_combination_below<node>(a, b, state)
		|| is_statement_below<node>(a, b, state);
	undecided |= state.undecided;
	return below;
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
	bool open = false;
	const bool below = below_by_statements<node>(x, b, open);
	if (below || !open) memo.insert_or_assign(pair, below);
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

// The formula a literal is compared by, none for one with definitions. It is
// open when it reads a value before step 0 that decides what it asks there. A
// marked literal can be compared with another, but its steps can depend on an
// update. Keep it opaque in the meet of several literals.
struct literal_statement {
	tref fm = nullptr;
	bool open = false;
	bool marked = false;
};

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
	// Literals, each with whether a program is in it.
	using choice = std::vector<std::pair<uint32_t, bool>>;
	std::vector<choice> related; // the choices that no program makes
	bool apart = false, several = false, open = false, by_meaning = true;
	statement_letters<node> shared;
	std::vector<data_bdd::id> by_statements; // of the literals, in `shared`
	std::vector<std::set<std::string>> names; // the streams of the literals

	part literal(tref t, const tau_ba<BAs...>* e) {
		const tref fm = e ? comparable_main(*e) : nullptr;
		if (!fm) return atom(t, {});
		const trefs of = grouped_statements<node>(
			get_cnf_wff_clauses<node>(fm), true);
		several |= of.size() > 1;
		const bool split = apart && of.size() > 1;
		auto reads_past = [fm] {
			return !start_at_step_zero<node>(fm).has_value(); };
		if (!split) {
			const bool own = reads_past();
			open |= own;
			return atom(t, { fm, own, e->run_update || e->written_relative });
		}
		open = open || reads_past();
		part p{ data_bdd::T, 0 };
		for (tref m : of) {
			const part q = read(element_term(
				tau_ba<BAs...>(tau::geth(m))));
			p.f = s.bdd.conj(p.f, q.f);
			p.occurrences += q.occurrences;
		}
		return p;
	}

	part atom(tref t, literal_statement a) {
		std::vector<std::pair<size_t, size_t>> pairs;
		const size_t n = literals.size();
		if (a.fm && by_meaning) for (size_t i = 0; i < n; ++i) {
			const auto& b = statements[i];
			if (!b.fm || !(a.open || b.open)) continue;
			const bool up = below_by_statements<node>(b.fm, a.fm, undecided);
			const bool down = below_by_statements<node>(a.fm, b.fm, undecided);
			if (up && down) return { s.bdd.var((uint32_t)i), 1 };
			if (up) pairs.emplace_back(i, n);
			if (down) pairs.emplace_back(n, i);
		}
		statements.push_back(a);
		literals.push_back(t);
		for (const auto& [x, y] : pairs)
			related.push_back({ { static_cast<uint32_t>(x), true },
				{ static_cast<uint32_t>(y), false } });
		return { s.bdd.var((uint32_t)n), 1 };
	}

	// Follow a path to true, taking a direct edge to true first.
	static bool take_high(const data_bdd::nd& x) {
		return x.lo != data_bdd::T && x.hi != data_bdd::F;
	}

	// Whether no program makes @p f true, a function of the literals. Each round
	// takes a choice of literals that f allows and learns why it is impossible; true
	// when none is left. First their statements are read. What those do not show is
	// asked of @p impossible_part: it gets the part of the choice that f needs, and
	// gives the part of that which no program makes, or nothing where one makes it all.
	// Without it the question stays open then. The bounds cost no answer that the
	// game has.
	std::optional<bool> empty(data_bdd::id f,
		const std::function<std::optional<choice>(const choice&)>&
			impossible_part = nullptr)
	{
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
		auto learn = [&](const choice& r) {
			auto c = data_bdd::id{ data_bdd::F };
			for (const auto& [x, holds] : r) c = table.disj(c,
				holds ? table.neg(table.var(x)) : table.var(x));
			left = table.conj(left, c);
		};
		for (const choice& r : related) learn(r);
		size_t rounds = 256 + 16 * literals.size();
		while (!table.full && left != data_bdd::F) {
			poll_limits();
			choice now;
			for (auto n = left; n != data_bdd::T; ) {
				const auto x = table.nodes[n];
				now.emplace_back(x.var, take_high(x));
				n = now.back().second ? x.hi : x.lo;
			}
			auto r = rounds ? impossible(now) : std::nullopt;
			if (rounds) --rounds;
			if (!r) {
				if (!impossible_part) return std::nullopt;
				r = impossible_part(needed(f, now));
				if (!r) return false;
			}
			learn(*r);
			related.push_back(std::move(*r));
		}
		if (table.full) return std::nullopt;
		return true;
	}

	// The part of the choice @p all that makes @p f true already.
	choice needed(data_bdd::id f, const choice& all) const {
		std::map<uint32_t, bool> kept(all.begin(), all.end());
		for (const auto& literal : all) {
			kept.erase(literal.first);
			std::set<data_bdd::id> seen;
			auto stays_true = [&](const auto& self, data_bdd::id n) -> bool {
				if (n <= data_bdd::T || !seen.insert(n).second)
					return n != data_bdd::F;
				const auto x = s.bdd.nodes[n];
				const auto it = kept.find(x.var);
				const bool fixed = it != kept.end();
				return ((fixed && it->second) || self(self, x.lo))
					&& ((fixed && !it->second) || self(self, x.hi));
			};
			if (!stays_true(stays_true, f)) kept.insert(literal);
		}
		return choice(kept.begin(), kept.end());
	}

	// The part of the choice @p all that no program makes, nullopt when it is not
	// seen. By the texts of the statements first, and then no literal of the part can
	// be left out.
	std::optional<choice> impossible(const choice& all) {
		std::vector<uint32_t> held, failed;
		for (const auto& [x, holds] : all) (holds ? held : failed).push_back(x);
		auto below = [](const std::vector<uint32_t>& meet, uint32_t above) {
			choice part{ { above, false } };
			for (uint32_t x : meet) part.emplace_back(x, true);
			return part;
		};
		for (size_t i = by_statements.size(); i < literals.size(); ++i) {
			tref fm = formula_of(i);
			by_statements.push_back(fm ? shared.read(fm)
				: shared.letter(literals[i]));
			names.push_back(fm ? names_in<node>(fm) : std::set<std::string>{});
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
		std::optional<choice> seen;
		for (uint32_t above : failed) {
			const auto outside = bdd.neg(by_statements[above]);
			if (bdd.conj(meet, outside) != data_bdd::F) continue;
			seen = below(reason(outside), above);
			break;
		}
		// a full table says F of everything
		if (bdd.full) return std::nullopt;
		if (seen || !open || !by_meaning) return seen;
		for (uint32_t above : failed) {
			tref fm = formula_of(above);
			// one literal below another is known since they were read
			if (!fm || !meets_left) continue;
			std::vector<const std::set<std::string>*> named{ &names[above] };
			for (uint32_t x : held) named.push_back(&names[x]);
			std::vector<uint32_t> of;
			for (size_t i : beside_the_first(named)) of.push_back(held[i - 1]);
			if (of.size() < 2) continue;
			--meets_left;
			trefs all;
			for (uint32_t x : of) all.push_back(formula_of(x));
			if (is_meet_below<node>(all, fm, &undecided))
				return below(of, above);
		}
		return std::nullopt;
	}
	size_t meets_left = 16; // to ask by their meaning

	tref formula_of(size_t i) const {
		return statements[i].marked ? nullptr : statements[i].fm;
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
			else p = literal(t, e.get());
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
	static tref reduced(tref t);
};

// Whether the expression @p key is empty: by its form, or because no choice of its
// literals that makes it true has a program (term_function::empty). Nullopt where that
// is left to the game of the whole.
//
// The literals of a choice that share what a program chooses once
// (program_set_detail::choices_of) stand together, and a program for each of these parts
// makes one for all. A part without a program ends every choice that has it, whatever
// stands beside it. So `{G o1 = i1} & {G o1 = 0}` beside n unions over other outputs is
// one question, where the 2^n intersections of it all hold these two.
//
// A choice whose literals are all independent is asked here, each literal alone. A value
// the solver computes in a run is of this kind: each literal speaks of a splitter stream
// or a constant of its own. Compiled, one such expression took a hidden stream or a goal
// per complement and a normal form over all of them. Any other is left to the game,
// unless @p each is set: then each part is a question of its own.
//
// Literals that choices_of does not see into are one part with all others, and so
// are all over finite traces, which end for all literals together.
template <typename... BAs>
result<std::optional<bool>> emptiness_by_choices(tref key, bool each) {
	using element = tau_ba<BAs...>;
	using node = typename element::node;
	using choice = typename term_function<BAs...>::choice;
	using names = std::optional<std::set<std::string>>;
	result<std::optional<bool>> r;
	const bool finite = ltl_finite_semantics() || ltl_finite_routing();
	if (finite && !each) return r.with_value(std::nullopt);
	term_function<BAs...> fn;
	const auto p = fn.read(key);
	if (fn.unread || fn.s.bdd.full) return r.with_value(std::nullopt);
	auto read = [&](tref literal) -> names {
		auto c = constant_of_term<BAs...>(literal);
		if (finite || !c || is_expression(*c) || c->run_update || !c->nso_rr.main
			|| !c->nso_rr.rec_relations.empty()) return std::nullopt;
		const auto started = constant_at_step_zero<node>(
			c->nso_rr.main->get());
		if (!started.has_value() || !started.value()) return std::nullopt;
		auto choices = program_set_detail::choices_of<node>(started.value());
		if (!choices) return std::nullopt;
		return std::move(choices->names);
	};
	std::map<uint32_t, names> chosen; // by the literals
	// the parts of a choice, none where it is not asked here
	auto taken_apart = [&](const choice& all) -> std::vector<choice> {
		index_groups groups(all.size());
		std::map<std::string, size_t> first;
		for (size_t i = 0; i < all.size(); ++i) {
			const uint32_t x = all[i].first;
			auto it = chosen.find(x);
			if (it == chosen.end())
				it = chosen.emplace(x, read(fn.literals[x])).first;
			if (!it->second) return each ? std::vector<choice>{ all }
				: std::vector<choice>{};
			const size_t before = first.size();
			for (const auto& name : *it->second) groups.join_by(first, name, i);
			if (!each && first.size() < before + it->second->size()) return {};
		}
		return groups.split(all);
	};
	auto has_none = [&](const choice& part) -> result<bool> {
		result<bool> r;
		std::optional<element> all;
		for (const auto& [x, holds] : part) {
			TAU_TRY(const auto set, value_of_term<BAs...>(fn.literals[x]));
			if (part.size() == 1) return holds ? set.is_zero() : set.is_one();
			const element side = holds ? set : ~set;
			all.emplace(all ? *all & side : side);
		}
		return all->is_zero();
	};
	std::optional<report> undecided;
	bool left = false;
	auto impossible_part = [&](const choice& all) -> std::optional<choice> {
		const auto pieces = taken_apart(all);
		left = pieces.empty();
		if (left) return std::nullopt;
		// one part without a program settles it, even after an undecided one
		std::optional<choice> open;
		std::optional<report> why;
		for (const choice& part : pieces) {
			auto none = has_none(part);
			const bool known = none.has_value();
			if (known && !none.value()) continue;
			left = !each;
			if (left) return std::nullopt;
			if (known) return part;
			if (!open) open = part, why = std::move(none).report();
		}
		if (open && !undecided) undecided = std::move(why);
		return open;
	};
	const auto empty = fn.empty(p.f, impossible_part);
	if (left || !empty) return r.with_value(std::nullopt);
	if (*empty && undecided) {
		r.append(std::move(*undecided));
		return r;
	}
	LOG_DEBUG << (*empty ? "Empty" : "Not empty")
		<< " by the choices of its literals: " << LOG_FM(key);
	return r.with_value(empty);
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
tref term_function<BAs...>::reduced(tref t) {
	// the term -> the shorter one, or itself
	static detail::trace_memos<node, tref> memos;
	auto& memo = memos.of_reading(ltl_finite_reading());
	if (auto it = memo.find(t); it != memo.end()) return it->second;
	std::optional<term_function> function;
	part p{ data_bdd::F, 0 };
	bool settled = false, undecided = false;
	// p becomes 0 or 1 where it is that for all the sets the literals can be
	auto read = [&](bool by_meaning, bool apart) {
		auto& fn = function.emplace();
		fn.by_meaning = by_meaning, fn.apart = apart;
		p = fn.read(t);
		if (fn.unread || fn.s.bdd.full) return;
		if (fn.empty(p.f) == true) p.f = data_bdd::F;
		else if (fn.empty(fn.s.bdd.neg(p.f)) == true) p.f = data_bdd::T;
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
	if (!fn.unread) {
		use_hooks_guard<node> hooks_off(false);
		fewer = fn.s.template shorter<tref>(p.f, p.occurrences,
			settled ? 0 : fn.literals.size(), [&](const boolean_expr& x) {
				if (x.op == boolean_expr::kind::atom) return fn.literals[x.atom];
				return x.op == boolean_expr::kind::one
					? tau::_1(tau_type_id<node>()) : tau::_0(tau_type_id<node>());
			}, tau::build_bf_neg, tau::build_bf_and, tau::build_bf_or).value_or(t);
	}
	if (settled || !undecided) memo.insert_or_assign(t, fewer);
	if (fewer != t) LOG_DEBUG << "Expression of " << p.occurrences << " literals, "
		<< fn.literals.size() << " of them distinct, written as "
		<< LOG_FM(fewer);
	return fewer;
}

// The value @p x with the shorter term @p fewer (term_function::reduced), which is looked
// for where the caller has none. An update the run carries keeps its main as written
// (read_with_run).
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_fewer_literals(const tau_ba<BAs...>& x, tref fewer) {
	if (!is_expression(x) || read_with_run(x)) return std::nullopt;
	const tref t = element_term_tree(x);
	if (!fewer) fewer = term_function<BAs...>::reduced(t);
	if (fewer == t) return std::nullopt;
	auto v = tau_with_term(x, fewer);
	if (!v.has_value()) return std::nullopt;
	return std::move(v.value());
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
	// The free names of the text. The value can have lost them, as in
	// `{ x = 0 || T }`. Those it still has are found where it is asked
	// whether it is closed (has_open_tau_fm_in_constant).
	std::vector<std::string> free_names;
	auto element = [&](tau_ba<BAs...> e) -> out_t {
		if (!free_names.empty()) {
			const auto closed = r.merge_take(is_tau_closed<BAs...>(e));
			if (!closed) return std::move(r);
			if (*closed) return r.with_error(code::type_error,
				"a Tau formula constant must be closed: "
				+ spec_free_variables_message(free_names));
		}
		return r.with_value(typename node::constant_with_type{
			std::variant<tau_ba<BAs...>, BAs...>(std::move(e)),
			tau_type<node>() });
	};
	// -, &&& and ||| combine whole specifications: at the top level of a
	// constant's body, a specification, whose value is then the term over
	// the constants of the leaves (`{ A ||| B }:tau` is `{A}:tau |
	// {B}:tau`), and never in a stream value.
	const scoped_value semantic_operators{ semantic_operators_allowed, !as_value };
	// Braces around a term of type tau are no value: a value `{ A }:tau`
	// is the set of programs of A already. They are a syntax error, which
	// the grammar cannot give (a body may begin with a brace group, as the
	// formula `{ {A}:tau = 0 }` does), so the body is classified here. A
	// stream value may be such a term, without the braces.
	const auto body = classify_brace_body(src);
	auto in_braces = [&src] {
		return "braces around a term of type tau, { " + truncate_for_message(src)
			+ " }: " + tau_term_in_braces_hint; };
	if (!as_value && body != brace_body_kind::other)
		return r.with_error(code::parse_error, in_braces());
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
		if (!as_value) return r.with_error(code::parse_error, in_braces());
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
	free_names = free_names_as_written<node>(s.as_written());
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
	tref made = std::visit([&](const auto& v) -> tref {
		using T = std::decay_t<decltype(v)>;
		if constexpr (is_tau_ba_v<T>) return tau::build_bf_ba_constant(
			typename node::constant(std::in_place_type<T>,
				tau_ba_detail::marked_written_relative(T(
					read.rec_relations, read.main), relative)),
			tau_type_id<node>());
		else return nullptr;
	}, *packed);
	// A constant with the guards of a finite trace is shown as its text
	// (shown_as_its_text). A side has none yet, and gets one that can be typed
	// again.
	if (const tref main = read.main->get(), typed = without_ltl_guards<node>(main);
		made && typed != main)
	{
		const scoped_value highlighting{ pretty_printer_highlighting, false };
		const scoped_value indenting{ pretty_printer_indenting, false };
		const print_read_back_types_scope read_back;
		made = tau::get(tau::bf, tau::get(tau::get(made)[0].value,
			tau::get(tau::source, to_str<node>(rr<node>(
				read.rec_relations, tau::geth(typed))))));
	}
	return r.with_value(made);
}

// One namespace of streams: a stream a constant of type tau names is the
// stream of that name of its command and of the session, at any depth of
// nested constants, with one type. A constant of a command is read with the
// types the command's typing gives its streams (tau_stream_typing): once
// per depth and mode, its value kept for the rest of that typing, and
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
		arith_overflow_off, static_cast<int>(rounding_mode),
		pretty_printer_charvar, tau_constant_body_depth };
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
	using node = typename tau_ba<BAs...>::node;
	if (!rs.is_term_form()) return print<node>(os, rs.nso_rr);
	if (tau_ba_detail::has_term_constant(rs))
		return os << tree<node>::get(rs.term->get());
	tau_ba_detail::print_set_term<BAs...>(os, rs.term->get());
	return os;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_TMPL_H__
