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
#include "unplayed_steps.h"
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

	/// Memo of `normalize_tau`: main tree -> normalized main. The second one is
	/// for the values of a run, which are not decided, and has also term -> rebuilt
	/// main for a term whose literals stayed the same.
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

// The API decides a program-set expression (api::program_set_realizable);
// api.h is included after the algebras, and the call resolves when the
// member is instantiated.
// It also decides the started text of a literal (api::sat_prepared), the
// same way.
template <NodeType node> struct api;

// `f` with its constants bound (ltl_aba_data_game.tmpl.h).
template <NodeType node> tref close_over_constants(tref f, bool exists);

// The refusal of a time t outside every temporal operator (api.tmpl.h).
template <NodeType node> result<bool> check_spec_time(tref input);

template <NodeType node>
result<bool> note_free_time(tref input) {
	auto bound = check_spec_time<node>(input);
	if (report_has_code(bound.report(), code::invalid_argument))
		*free_time_of_value = std::move(bound).report();
	return result<bool>{}.with_value(true);
}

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
	return is_expression(x) || !x.nso_rr.rec_relations.empty()
		? std::nullopt : main_truth(x);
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
	return tau_ba<BAs...>(tau_ba<BAs...>(x.nso_rr.rec_relations, x.nso_rr.main),
		false);
}

// @p x marked as written with a read at a relative step other than t
// (tau_ba::written_relative) when @p written: a literal so written, or an
// expression with such a literal.
template <typename... BAs>
static tau_ba<BAs...> marked_written_relative(const tau_ba<BAs...>& x,
	bool written)
{
	if (!written || x.written_relative) return x;
	return tau_ba<BAs...>(x, true);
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
tau_ba<BAs...>::tau_ba(const tau_ba<BAs...>& x, bool written_relative)
	: nso_rr(x.nso_rr), term(x.term), written_relative(written_relative) {}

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
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	const tref ta = element_term_tree(a), tb = element_term_tree(b);
	if (ta || tb) {
		if (!ta || !tb || a.nso_rr.rec_relations != b.nso_rr.rec_relations) return false;
		if (tau::subtree_equals(ta, tb)) return true;
		return false;
	}
	auto form = [](const tau_ba<BAs...>& x) -> tref {
		auto n = normalize_tau(x);
		// without a normal form a value is decided another way
		return n.has_value() ? element_main(n.value()) : nullptr;
	};
	const tref na = form(a), nb = na ? form(b) : nullptr;
	return nb && tau::subtree_equals(na, nb);
}

// The term records the operation on sets of programs. The main combines
// the specifications, with local definitions renamed apart. @p of_values: a step
// of a run computes it from two of its values, not from the literals of a term.
template <typename... BAs>
requires BAsPack<BAs...>
static tau_ba<BAs...> combine(const tau_ba<BAs...>& a, const tau_ba<BAs...>& b,
	tau_parser::nonterminal op, bool of_values = false)
{
	++ba_fold_effects;
	using value = tau_ba<BAs...>;
	using node = typename value::node;
	using tau = tree<node>;
	const own_question_scope<node> own_question;
	const tau_constant_traces_scope traces;
	const bool written = a.written_relative || b.written_relative;
	auto with_constant = [op, written](const value& c, bool one, const value& x) {
		if (op == tau::bf_xor)
			return marked_written_relative(one ? ~x : x, written);
		const bool identity = op == tau::bf_and ? one : !one;
		return marked_written_relative(identity ? x : c, written);
	};
	if (auto c = written_constant(a)) return with_constant(a, *c, b);
	if (auto c = written_constant(b)) return with_constant(b, *c, a);
	// A step compares a typed value with the normal form it committed. One set needs
	// no decision to be recognized there.
	if (op == tau::bf_xor && of_values && run_values_depth > 0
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
	return tau_ba_detail::combine(*this, other, tau::bf_xor, true);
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
result<std::optional<bool>> emptiness_by_choices(tref key,
	const std::type_identity_t<program_set_expr<typename tau_ba<BAs...>::node>>* expr = nullptr);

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
// one game, is asked one choice of literals after the other. For an
// unresolved intersection a single trace suffices where neither sign
// needs inputs. Otherwise the term is compiled, its literals floating (floating_literals_scope), and the
// compiled specification decided (api::program_set_realizable). Memoized
// by the term; the memo is one of
// the tree's caches, which a BA option write clears. A term whose constants
// call a session definition is not memoized: the tree outlives a
// redefinition and would answer from the old body.
template <typename... BAs>
requires BAsPack<BAs...>
result<bool> term_is_zero(tref key, bool inputs, const auto& on_trace) {
	using node = typename tau_ba<BAs...>::node;
	using cache_t = subtree_unordered_map<node, bool>;
	static detail::trace_memos<node, bool> cache;
	result<bool> r;
	const detail::decision_memo<node> verdicts{cache.of_reading(),
		!tau_ba_detail::reads_definitions<node>(key)};
	if (auto hit = verdicts.find(key)) return r.with_value(*hit);
	std::optional<program_set_expr<node>> set;
	if (inputs) {
		TAU_TRY(auto expr, program_set_of_term<node>(key));
		set.emplace(std::move(expr));
	}
	TAU_TRY(auto empty, tau_ba_detail::emptiness_by_choices<BAs...>(
		key, set ? &*set : nullptr));
	if (empty) return r.with_value(verdicts.keep(key, *empty));
	if (!set) {
		TAU_TRY(bool answer, on_trace());
		return r.with_value(verdicts.keep(key, answer));
	}
	const auto& expr = *set;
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
		[](const tau_ba<BAs...>& literal) -> result<tau_ba<BAs...>> {
			result<tau_ba<BAs...>> r;
			if (!holds_call(literal)) return r.with_value(literal);
			TAU_TRY(tref fm, apply_defs_to_constant<node>(
				literal.nso_rr));
			if (tref call = tau::get(fm).find_top(is<node, tau::ref>))
				return r.with_error(code::not_found, messages::no_definition,
					{{label::value, truncate_for_message(tau::get(call).to_str())}});
			return r.with_value(tau_ba<BAs...>(tau::geth(fm)));
		});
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
	// answers also where a decision is refused.
	const tref fewer = tau_ba_detail::is_expression(*this)
		? tau_ba_detail::term_function<BAs...>::reduced(
			tau_ba_detail::element_term_tree(*this)) : nullptr;
	if (fewer && (one ? tau::get(fewer).equals_1() : tau::get(fewer).equals_0()))
		return result<bool>{}.with_value(true);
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

	// A literal's complement exchanges the two questions. In particular
	// S' = 1 asks S = 0 on the original text, even when S reads inputs.
	if (term && tau::get(term->get()).child_is(tau::bf_neg)) {
		auto c = tau_ba_detail::constant_of_term<BAs...>(
			tau::get(term->get())[0].first());
		if (c && !c->term && c->nso_rr.main) return c->decide(!one);
	}
	auto on_trace = [this, one]() -> result<bool> {
		using cache = detail::tau_decision_cache<node>;
		auto& verdicts = one ? cache::template verdicts<true>()
			: cache::template verdicts<false>();
		return cached_tau_ba_predicate(*this, verdicts, [this, one]() -> result<bool> {
			result<bool> r;
			TAU_TRY(tref fm, decided_constant<node>(nso_rr));
			// Zero asks for a realizing program, one for a violating
			// trace. Both range only over admissible operator images.
			TAU_TRY(fm, second_order::operator_domain<node>(fm, one));
			// A formula that keeps a quantifier over a temporal scope is not
			// normalized: a normal form could join `G (all x F A)` to a rule
			// that looks back. It is started as written. Whether it is 0 is
			// asked of the whole as written (api::sat_prepared); whether it
			// is 1 is asked part by part, as written for each part that keeps
			// such a quantifier, the others as usual.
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
			// this before any question about a conjunct that keeps a
			// quantifier over a temporal scope.
			auto parts = kept ? written_conjuncts<node>(started)
				: get_cnf_wff_clauses<node>(started);
			if (kept) std::stable_partition(parts.begin(), parts.end(),
				[](tref p) { return !keeps_quantifier_over_time<node>(p); });
			return tau_ba_detail::decide_all(std::move(r), parts, test);
		});
	};
	if (!tau_ba_detail::is_expression(*this)) return on_trace();
	const tref key = one ? tau_ba_detail::complement_term(*this) : term->get();
	return term_is_zero<BAs...>(key, tau_ba_detail::has_input_term(*this), on_trace);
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
	auto applied = apply_defs_to_constant<node>(x.nso_rr);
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
	return r.with_value(tau_ba<BAs...>(v, x.written_relative));
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& lhs, const tau_ba<BAs...>& rhs) {
	return lhs.nso_rr.main == rhs.nso_rr.main &&
		lhs.nso_rr.rec_relations == rhs.nso_rr.rec_relations &&
		tau_ba_detail::element_term_tree(lhs)
			== tau_ba_detail::element_term_tree(rhs) &&
		lhs.written_relative == rhs.written_relative;
}

/// Normalizes a tau_ba constant: applies its rec relations to the main
/// formula (apply_defs_to_constant) and simplifies its unrealizable and valid
/// subformulas (simp_tau_unsat_valid), except inside a run, and where it keeps a
/// quantifier over a temporal scope (keeps_quantifier_over_time): that text is returned
/// with its definitions applied but not simplified, and is not memoized;
/// decide() starts it. The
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
			&& !fm.written_relative
			&& tau_ba_detail::needs_no_definitions(fm, t);
		TAU_TRY(auto v, tau_ba_detail::value_of_term<BAs...>(
			t, [](const tau_ba<BAs...>& literal) {
				return normalize_tau(literal); },
			remember ? &cache::template normalize_memo<true>() : nullptr));
		const auto fewer = tau_ba_detail::with_fewer_literals<BAs...>(v);
		return r.with_value(tau_ba_detail::marked_written_relative(
			fewer ? *fewer : v, fm.written_relative));
	}
	// A literal written as the constant `1` or `0` keeps that term, which
	// it prints as.
	auto with_term = [&](tref main) {
		return tau_ba<BAs...>(
			tau_ba<BAs...>(rewriter::rules{}, main,
				tau_ba_detail::element_term_tree(fm)),
			fm.written_relative);
	};
	const tref key = fm.nso_rr.main->get();
	// A run writes a value in its normal form and asks for no program of it. Whether it
	// has one is asked where the value is compared or taken.
	const bool in_run = run_values_depth > 0;
	const bool memoize = tau_ba_detail::needs_no_definitions(fm, key);
	auto& memo = in_run ? cache::template normalize_memo<true>()
		: cache::normalize_memo();
	if (memoize) {
		if (auto it = memo.find(key); it != memo.end())
			return result<tau_ba<BAs...>>{ with_term(it->second) };
	}
	result<tau_ba<BAs...>> r;
	TAU_TRY(tref applied, decided_constant<node>(fm.nso_rr));
	// Simplifying a value is optional. Where it keeps a quantifier over a
	// temporal scope, simplifying would ask validity of the whole text and
	// then decide each path; decide() asks only the comparison that is
	// needed, on the text as written.
	if (keeps_quantifier_over_time<node>(applied))
		return r.with_value(with_term(applied));
	auto remember = [&](tref normal) {
		const bool whole = memoize && !bdd_node_table_exhausted
			&& time_budget_exhausted().empty();
		if (whole) memo.insert_or_assign(key, normal);
		return whole;
	};
	if (in_run) {
		TAU_TRY(applied, normalizer_keeping_parts<node>(applied));
		remember(applied);
		return r.with_value(with_term(applied));
	}
	const bool may_be_valid = !negates_realizable(fm);
	LOG_DEBUG << "Constant to normalize: " << LOG_FM(applied);
	TAU_TRY(tref simplified, simp_tau_unsat_valid<node>(applied, 0, false,
		may_be_valid));
	// Normalization can rebuild a complement. The trace of its
	// realizable base still refutes it after impossible paths
	// have been removed. Keep that proof for the next validity check.
	if (remember(simplified) && !may_be_valid && key != simplified
		&& !tree<node>::get(simplified).equals_F()) {
		auto& bases = cache::complement_bases();
		if (auto it = bases.find(key); it != bases.end()) {
			tref base = it->second;
			if (base != simplified) bases.emplace(simplified, base);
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
	if (normalized && element_term_tree(*acc) == t
		&& !acc->written_relative && acc->nso_rr.rec_relations.empty()
		&& !bdd_node_table_exhausted && time_budget_exhausted().empty())
		normalized->emplace(t, element_main(*acc));
	return r.with_value(std::move(*acc));
}

// Which bodies can be written under the same always when shortening a term.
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

// For the spelling of a shortened term, keep the plain always bodies
// together and in their written order.
template <NodeType node>
static trefs grouped_statements(tref fm) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	trefs out;
	tref plain = nullptr;
	for (tref c : get_cnf_wff_clauses<node>(fm)) {
		const auto& t = tau::get(c);
		const bool wrapped = t.child_is(tau::wff_always);
		if (!wrapped && t.find_top(is_temporal_quantifier<node>)) {
			out.push_back(c);
			continue;
		}
		for (tref b : get_cnf_wff_clauses<node>(wrapped ? t[0].first() : c)) {
			if (!is_plain_body<node>(b)) out.push_back(tau::build_wff_always(b));
			else plain = plain ? tau::build_wff_and(plain, b) : b;
		}
	}
	if (plain) out.push_back(tau::build_wff_always(plain));
	return out;
}

// Formulas as functions of their statements, one letter for each statement: `G (a &&
// b)` is `G a && G b`, `F (a || b)` is `F a || F b`, and what has no temporal
// operator is asked at every step. A union with such a side is one letter: it is
// asked at every step as a whole.
template <NodeType node>
struct statement_letters {
	using tau = tree<node>;
	data_bdd bdd{ size_t{1} << 14 };
	subtree_unordered_map<node, uint32_t> letters;
	std::vector<data_bdd::id> formulas;
	bool compare_bodies = false;
	std::vector<std::pair<tref, uint32_t>> bodies;

	data_bdd::id letter(tref s) {
		auto [it, fresh] = letters.emplace(s, (uint32_t)letters.size());
		const auto& t = tau::get(s);
		// Equivalent bodies of the same operator get one letter. Only for
		// speed: the bodies of a distributed formula are rewritten, and
		// without this all its alternatives would go to one temporal game.
		if (fresh && compare_bodies && (t.child_is(tau::wff_always)
			|| t.child_is(tau::wff_sometimes))) {
			const tref body = t[0].first();
			if (bare(body) && !tau::get(body).find_top([](tref x) {
				const auto& n = tau::get(x);
				return n.is(tau::constraint) || n.is(tau::ref)
					|| (n.is_ba_constant() && is_spec_type<node>(n.get_ba_type()));
			})) {
				use_hooks_guard<node> hooks_on(true);
				for (const auto& [other, i] : bodies) {
					const auto& op = tau::get(other)[0];
					if (op.value.nt == t[0].value.nt
						&& are_nso_equivalent<node>(body, op.first()).value_or(false))
							return bdd.var(it->second = i);
				}
				bodies.emplace_back(s, it->second);
			}
		}
		return bdd.var(it->second);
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
		if (compare_bodies && (t.child_is(tau::wff_always)
			|| t.child_is(tau::wff_sometimes))) return letter(f);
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

// The function a term of type tau is of its literals, atom i the i-th
// literal met from the left, and how often it writes a literal. A subterm
// is read once, however often the term holds it: the operations share
// their operands, and written out a term can be far longer than it is.
//
// Which literals can hold together is one question (@p empty). A program outside
// a literal has a trace outside it, and that trace meets every literal the
// program is in. So a choice of literals is impossible when the meet of those that
// hold lies below one that fails, and with the statements as independent letters
// for no other reason, `!(always a)` being a letter of its own. What else makes a
// set of programs empty is the game's to find.
//
template <typename... BAs>
struct term_function {
	using node = typename tau_ba<BAs...>::node;
	using tau = tree<node>;
	struct part { data_bdd::id f; size_t occurrences; };

	boolean_shortener s;
	trefs literals; // atom -> the `bf` of its constant
	// null where the literal is not taken apart (no comparable main, an update
	// the run carries, or written relative): one opaque letter
	trefs statements;
	subtree_unordered_map<node, part> parts;
	bool unread = false;
	bool apart = false, several = false, open = false;
	bool deciding = false, split = false;
	using choice = boolean_shortener::cube;

	part literal(tref t, const tau_ba<BAs...>* e) {
		const tref fm = e ? comparable_main(*e) : nullptr;
		if (fm) {
			open = open || !start_at_step_zero<node>(fm).has_value();
			if (!deciding) {
				const trefs of = grouped_statements<node>(fm);
				several |= of.size() > 1;
				if (apart && of.size() > 1) return intersection(of);
			}
		}
		statements.push_back(fm && !e->written_relative
			? fm : nullptr);
		literals.push_back(t);
		return { s.bdd.var((uint32_t)(literals.size() - 1)), 1 };
	}

	part intersection(const trefs& of) {
		part p{ data_bdd::T, 0 };
		for (tref m : of) {
			const part q = read(element_term(tau_ba<BAs...>(tau::geth(m))));
			p.f = s.bdd.conj(p.f, q.f);
			p.occurrences += q.occurrences;
		}
		return p;
	}

	// Prefer the branch that skips more letters, in particular a
	// direct edge to true or the first failure of a conjunction.
	bool take_high(const data_bdd::nd& x) const {
		return x.lo == data_bdd::F || (x.hi != data_bdd::F
			&& s.bdd.nodes[x.hi].var >= s.bdd.nodes[x.lo].var);
	}

	// Each round removes every path with the same impossible part.
	// Keep the original root for needed(), including after learning.
	std::optional<bool> empty(data_bdd::id f, bool branches,
		const auto& impossible_part)
	{
		auto& table = s.bdd;
		if (unread || table.full) return std::nullopt;
		if (f <= data_bdd::T) return f == data_bdd::F;
		auto left = f;
		std::optional<statement_letters<node>> text, bodies;
		while (!table.full && left != data_bdd::F) {
			poll_limits();
			choice now;
			for (auto n = left; n != data_bdd::T; ) {
				const auto x = table.nodes[n];
				now.emplace_back(x.var, take_high(x));
				n = now.back().second ? x.hi : x.lo;
			}
			std::optional<choice> reason;
			if (std::ranges::any_of(now, [](auto l) { return !l.second; })
				&& std::ranges::any_of(now, [](auto l) { return l.second; })) {
				if (!text) text.emplace();
				reason = impossible(now, *text);
				if (!reason && open) {
					if (!bodies) bodies.emplace().compare_bodies = true;
					reason = impossible(now, *bodies);
				}
			}
			if (!reason) {
				reason = impossible_part(branches ? needed(f, now) : now);
				if (!reason) return false;
			}
			if (!branches) return true;
			auto clause = data_bdd::F;
			for (const auto& [x, holds] : std::views::reverse(*reason))
				clause = table.disj(clause, holds ? table.neg(table.var(x)) : table.var(x));
			left = table.conj(left, clause);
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

	// A program that breaks a specification has a trace that meets
	// every positive literal and breaks that one. Each exclusion has
	// its own such trace. No reason is found where the table is full
	// (bdd.full) or where no excluded literal is ruled out by the others.
	std::optional<choice> impossible(const choice& all, statement_letters<node>& shared) {
		auto& bdd = shared.bdd;
		if (bdd.full) return std::nullopt;
		auto& by_statements = shared.formulas;
		for (size_t i = by_statements.size(); i < literals.size(); ++i)
			by_statements.push_back(statements[i] ? shared.read(statements[i])
				: shared.letter(literals[i]));
		std::vector<uint32_t> held;
		auto meet = data_bdd::T;
		for (const auto& [x, holds] : all) if (holds) {
			held.push_back(x);
			meet = bdd.conj(meet, by_statements[x]);
		}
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
		for (const auto& [above, holds] : all) {
			if (holds) continue;
			const auto outside = bdd.neg(by_statements[above]);
			if (bdd.conj(meet, outside) != data_bdd::F) continue;
			choice part{ { above, false } };
			for (uint32_t x : reason(outside)) part.emplace_back(x, true);
			if (bdd.full) return std::nullopt;
			return part;
		}
		return std::nullopt;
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
			// A program breaks a conjunction by breaking any one conjunct.
			// So in a decision, the complement of a tau constant whose
			// formula has several conjuncts is read as the union of their
			// complements: each choice then holds one statement to break.
			trefs of;
			if (deciding) {
				split |= tau::get(c.first()).child_is(tau::bf_and);
				if (auto e = constant_of_term<BAs...>(c.first()))
					if (tref fm = comparable_main(*e))
						of = get_cnf_wff_clauses<node>(fm);
			}
			if (of.size() > 1) {
				// The smallest statement to break goes first.
				std::ranges::stable_sort(of, {}, [](tref m) {
					return tau::get(m).select_all([](tref) { return true; }).size();
				});
				split = true;
				p = intersection(of);
			} else p = read(c.first());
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
// Only a union needs another choice. For a small product of unions
// the API has its own split, controlled by program-set-max-disjuncts.
template <typename... BAs>
result<std::optional<bool>> emptiness_by_choices(tref key,
	const std::type_identity_t<program_set_expr<typename tau_ba<BAs...>::node>>* expr)
{
	using element = tau_ba<BAs...>;
	using node = typename element::node;
	using tau = tree<node>;
	using choice = typename term_function<BAs...>::choice;
	using names = std::optional<std::set<std::string>>;
	result<std::optional<bool>> r;
	const bool finite = ltl_finite_semantics() || ltl_finite_routing();
	term_function<BAs...> fn;
	fn.deciding = true;
	const auto p = fn.read(key);
	if (fn.unread || fn.s.bdd.full) return r.with_value(std::nullopt);
	// A single cube is already an intersection. Never send it back
	// to itself as a choice of one.
	bool branches = false;
	for (auto n = p.f; n > data_bdd::T; ) {
		const auto& x = fn.s.bdd.nodes[n];
		if (x.lo && x.hi) { branches = true; break; }
		n = x.lo ? x.lo : x.hi;
	}
	const size_t max = program_set_max_disjuncts_param;
	// Leave a bounded product to the API's configured route. A zero
	// limit asks the API for one game of that product.
	const bool each = branches && (!expr || fn.split
		|| !tau::get(key).child_is(tau::bf_and)
		|| (max && !program_set_detail::intersection_count(*expr, max)));
	auto read = [&](tref literal) -> names {
		auto c = constant_of_term<BAs...>(literal);
		if (!c || is_expression(*c) || !c->nso_rr.main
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
		if (!expr || finite) return each ? std::vector<choice>{ all }
			: std::vector<choice>{};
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
	bool left = false, tried_shared = false;
	auto impossible_part = [&](const choice& all) -> std::optional<choice> {
		// If the opposite of a sign has no path to true, every
		// intersection shares it. Test all such operands together once.
		auto shared_fails = [&] {
			if (!branches || tried_shared) return false;
			tried_shared = true;
			choice shared;
			auto& bdd = fn.s.bdd;
			for (auto [x, holds] : all) {
				const auto v = bdd.var(x);
				if (!bdd.conj(p.f, holds ? bdd.neg(v) : v))
					shared.emplace_back(x, holds);
			}
			return !bdd.full && !shared.empty() && shared.size() < all.size()
				&& has_none(shared).value_or(false);
		};
		if (each && shared_fails()) return choice{};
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
	const auto empty = fn.empty(p.f, branches, impossible_part);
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
template <typename... BAs>
tref term_function<BAs...>::reduced(tref t) {
	// the term -> the shorter one, or itself
	static detail::trace_memos<node, tref> memos;
	auto& memo = memos.of_reading(ltl_finite_reading());
	if (auto it = memo.find(t); it != memo.end()) return it->second;
	std::optional<term_function> function;
	part p{ data_bdd::F, 0 };
	auto& whole = function.emplace();
	p = whole.read(t);
	// A statement repeated inside the conjunction of one literal is found
	// only when the literals are read apart into their statements. That
	// second reading is made where the first one was finished and the term
	// as written does not reduce to 1 or 0, some literal has several
	// statements and some literal does not start at step 0.
	if (!whole.unread && !whole.s.bdd.full && p.f > data_bdd::T
		&& whole.open && whole.several) {
		auto& separated = function.emplace();
		separated.apart = true;
		p = separated.read(t);
	}
	auto& fn = *function;
	tref fewer = t;
	if (!fn.unread) {
		use_hooks_guard<node> hooks_off(false);
		fewer = fn.s.template shorter<tref>(p.f, p.occurrences,
			p.f <= data_bdd::T ? 0 : fn.literals.size(), [&](const boolean_expr& x) {
				if (x.op == boolean_expr::kind::atom) return fn.literals[x.atom];
				return x.op == boolean_expr::kind::one
					? tau::_1(tau_type_id<node>()) : tau::_0(tau_type_id<node>());
			}, tau::build_bf_neg, tau::build_bf_and, tau::build_bf_or).value_or(t);
	}
	if (!bdd_node_table_exhausted && time_budget_exhausted().empty())
		memo.insert_or_assign(t, fewer);
	if (fewer != t) LOG_DEBUG << "Expression of " << p.occurrences << " literals, "
		<< fn.literals.size() << " of them distinct, written as "
		<< LOG_FM(fewer);
	return fewer;
}

// The value @p x with the shorter term @p fewer (term_function::reduced), which is looked
// for where the caller has none.
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tau_ba<BAs...>> with_fewer_literals(const tau_ba<BAs...>& x, tref fewer) {
	if (!is_expression(x)) return std::nullopt;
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
	// Asked before a comparison folds and takes its read away. A constant
	// can read the past of the step it is used at, so its statements do
	// not start at step 0.
	if (!as_value) s.check_spec_time(check_spec_time<node>, false);
	else if (free_time_of_value) s.check_spec_time(note_free_time<node>, false);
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
	return element(tau_ba<BAs...>(tau_ba<BAs...>(nso_rr.rec_relations, nso_rr.main),
		!as_value && tau_ba_detail::written_reads_relative<node>(s.as_written())));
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
				T(read.rec_relations, read.main), relative),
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
