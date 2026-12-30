// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__UNPLAYED_STEPS_H__
#define __IDNI__TAU__UNPLAYED_STEPS_H__

// Whether the truth of an update hangs on a step that nobody played.
//
// An update starts at the next step of a run. A read of it can fall on a step before the
// run, or, of an output, on one before the run had the stream. At such a step each
// comparison, as it was written, is T or F on its own, and the update is refused exactly
// where two such choices differ on some trace (docs/design/revision.md). The start of a
// specification asks the same of the steps before its step 0 (open_read_bounds), where
// nothing was played. A discarded sample has one unknown value shared by
// all its reads. A second assignment to these values tests dependence
// after the missing comparisons have been checked.
//
// The whole text is asked once. It is written twice: with the choices that make it true
// most often, and with those that make it true least often. The two have the same truth on
// every trace exactly where no choice matters. The clock says at which steps a comparison
// misses its read, so a stretch of them is one clause however long it is.

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "definitions.h"
#include "early_time.h"
#include "pointwise_revision.h"
#include "scoped_value.h"
#include "steps.h"
#include "tau_tree.h"

namespace idni::tau_lang {

template <NodeType node>
static bool keeps_value(tref fm, bool value);
template <NodeType node, bool rewrite_neq, bool strict_order_literals>
tref normalize_atomic_formula_operators(tref fm);

// A goal whose truth persists in both directions can be asked past
// any finite prefix. Beyond the longest shift all moving reads are
// the continuation's. A fixed read or a past operator can still
// observe that prefix however late we ask.
template <NodeType node>
static bool independent_of_prefix(tref f) {
	using tau = tree<node>;
	const auto& t = tau::get(f);
	return !ltl_finite_routing() && (t.child_is(tau::wff_sometimes)
		|| t.child_is(tau::wff_always))
		&& keeps_value<node>(f, true) && keeps_value<node>(f, false)
		&& !t.find_top(is_child_past_quantifier<node>)
		&& !any_read<node>(f, fixed_before_start<node>);
}

// While solving a move, a read of one of its outputs is a parameter
// of the next program. The step supplies the truth of a test on those
// parameters and keeps the condition under which that answer holds.
template <NodeType node>
struct move_tests {
	subtree_map<node, tref> outputs; // parameter variable -> output term (bind_parameters)
	bool reads_output(tref f) const {
		return f && tree<node>::get(f).find_top([&](tref v) {
			return is_child<node, tree<node>::uconst_name>(v) && outputs.contains(v); });
	}
	// If there is no condition on the parameters, the ordinary set
	// decision can still answer with their values put in.
	using closed_test = std::function<result<bool>(const subtree_map<node, tref>&)>;
	// A non-null last argument is the set term when some operands
	// still need the same free history. Its formula alone then gives
	// the names, while the closed question decides the term.
	std::function<result<bool>(tref, const closed_test&, tref)> empty;
	// The coordinates fixed by a witness of the player's winning
	// relation, keyed by asked_output, at step zero of its query.
	const subtree_map<node, tref>* required = nullptr;
	static inline thread_local const move_tests* active = nullptr;
};

// How a set of which the run played nothing is compared: after every past, as it is written, or,
// beside one that was given truths for what nobody played, with such truths of its own.
enum class unplayed_past { written, given, named };
inline thread_local unplayed_past reading_unplayed = unplayed_past::written;

// The clock of the run is ahead of the update's own t by the
// step at which the update takes effect.
template <NodeType node>
static bool is_clock_of_run(tref n) {
	const auto& t = tree<node>::get(n);
	return t.is(tree<node>::ctnvar) && t.get_string() == run_time_variable;
}

// @p update, taken at step @p at of the run, with the clock of the run as its own:
// `[run < n]` says there what `[t < n - at]` does. Under a past operator it stays, which
// asks it at the steps that the run played, too, unless @p from_here says that it starts
// with the update.
template <NodeType node>
tref run_clock_as_own(tref update, const int_t at, const bool from_here = false) {
	using tau = tree<node>;
	auto own = [at](tref n) {
		if (!is_child<node>(n, tau::constraint)) return n;
		const tref run = tau::get(n).find_top(is_clock_of_run<node>);
		return run ? shift_time_constraints<node>(rewriter::replace<node>(
			n, run, tau::get(tau::ctnvar, std::string("t"))), -at) : n;
	};
	auto of_its_steps = [from_here](tref n) {
		return from_here || !is_child_past_quantifier<node>(n); };
	return pre_order<node>(update).apply_unique(own, of_its_steps);
}

// Keeps in @p kept the last text that is read as it was typed (update_as_typed).
template <NodeType node>
text_reading keep_text_in(htref& kept) {
	return [&kept](tref text) { return kept = tree<node>::geth(text), text; };
}

// Whether @p n speaks of a variable other than a stream. The `t` of `o1[t]` is none.
template <NodeType node>
bool speaks_of_variable(tref n) {
	using tau = tree<node>;
	return std::ranges::any_of(tau::get(n).select_top(is<node, tau::variable>),
		std::not_fn(is_child<node, tau::io_var>));
}

// A stream table read at an open argument, `at' & low | at & high` (table_at). Each entry is
// a stream of its own, and the argument selects which of them are read. A product that was
// written reads its factors whatever they are: the names of the entries tell the two apart.
template <NodeType node>
struct table_choice {
	using tau = tree<node>;
	tref at, low, high;

	static std::optional<table_choice> of(tref n) {
		const auto x = shaped(n);
		if (!x) return {};
		const tref a = first_entry(x->low), b = first_entry(x->high);
		if (!a || !b || !is_above(a, b)) return {};
		return x;
	}

private:
	static std::optional<table_choice> shaped(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_or)) return {};
		const auto& l = tau::get(t[0].first());
		const auto& r = tau::get(t[0].second());
		if (!l.child_is(tau::bf_and) || !r.child_is(tau::bf_and)) return {};
		// at an argument x' the hooks leave `x & low | x' & high`
		const tref no = l[0].first(), at = r[0].first();
		if (!is_not(no, at) && !is_not(at, no)) return {};
		return table_choice{ at, l[0].second(), r[0].second() };
	}
	static bool is_not(tref x, tref y) {
		const auto& t = tau::get(x);
		return t.child_is(tau::bf_neg) && tau::subtree_equals(t[0].first(), y);
	}
	// The entry that is read where each open argument is 0.
	static tref first_entry(tref n) {
		while (const auto x = shaped(n)) n = x->low;
		const trefs reads = reads_of<node>(n);
		return reads.size() == 1 ? reads.front() : nullptr;
	}
	// Whether @p y is the entry @p x of the same table at the same step with some argument
	// at 1 in place of 0: `o9.b101[t]` and `o9.b001[t]`.
	static bool is_above(tref x, tref y) {
		const std::string& a = get_var_name<node>(x);
		const std::string& b = get_var_name<node>(y);
		const size_t dot = a.rfind(".b");
		if (dot == std::string::npos || a.size() != b.size() || a == b
			|| a.compare(0, dot + 2, b, 0, dot + 2) != 0
			|| !tau::subtree_equals(tau::get(x)[0].second(), tau::get(y)[0].second()))
				return false;
		for (size_t i = dot + 2; i < a.size(); ++i)
			if (a[i] != b[i] && (a[i] != '0' || b[i] != '1')) return false;
		return true;
	}
};

// Where the comparison @p a, or its negation, needs a read that @p missing holds for: T, F or a
// condition on the arguments of its tables, which can be bound variables. And what it says
// elsewhere, where such a read has no part in it. Neither has such a read. After `o9[s](0) = 1`
// alone, `o9[t-1](x) != 0` is true at x = 0 and open at x = 1.
template <NodeType node>
std::pair<tref, tref> where_it_misses(tref a, const auto& missing) {
	using tau = tree<node>;
	const use_hooks_guard<node> hooks_on(true);
	auto without = [&](tref n) { return with_reads<node>(n, [&](tref v) {
		return missing(v) ? tau::trim(build_bf_f_type<node>(tau::get(v).get_ba_type()))
			: nullptr; }); };
	// The table @p n with 1 for each entry that is missing and 0 for the others. An entry is
	// read where the meet of all its arguments is not 0, and this is the join of these meets:
	// `x & x'` selects nothing, though neither x nor x' has to be 0. Its arguments go to @p args.
	auto selected = [&](const auto& self, tref n, size_t type, subtree_set<node>& args) -> tref {
		poll_limits();
		const auto table = table_choice<node>::of(n);
		if (!table) return any_read<node>(n, missing) ? tau::_1(type) : tau::_0(type);
		args.insert(table->at);
		const tref low = self(self, table->low, type, args),
			high = self(self, table->high, type, args);
		if (tau::subtree_equals(low, high)) return low;
		const tref at = without(table->at);
		return tau::build_bf_or(tau::build_bf_and(tau::build_bf_neg(at), low),
			tau::build_bf_and(at, high));
	};
	std::map<tref, tref> done;
	auto needs = [&](const auto& self, tref n) -> tref {
		if (const auto it = done.find(n); it != done.end()) return it->second;
		poll_limits();
		const auto& t = tau::get(n);
		trefs of;
		if (is_child<node, tau::io_var>(n)) of = { missing(n) ? tau::_T() : tau::_F() };
		else if (is_logical_or_functional_quant<node>(n)) {
			// a join or a meet over a variable needs what it needs at some value of it
			const tref some = self(self, t.second());
			const bool told = tau::get(some).equals_T() || tau::get(some).equals_F();
			of = { told ? some : tau::build_wff_ex(t.first(), some, false) };
		} else if (const auto table = table_choice<node>::of(n)) {
			const size_t type = tau::get(table->at).get_ba_type();
			subtree_set<node> args;
			const tref part = selected(selected, n, type, args);
			of = { tau::build_bf_neq(part, tau::_0(type)) };
			for (tref x : args) of.push_back(self(self, x));
		} else for (tref c : t.children()) of.push_back(self(self, c));
		return done.emplace(n, tau::build_wff_or(of)).first->second;
	};
	const tref where = needs(needs, a);
	return { where, without(a) };
}

template <NodeType node>
struct unplayed_steps {
	using tau = tree<node>;

	// What a read of a step before the update finds: a value that the run played, one that
	// nobody knows now (its step in `value`), as the run dropped the step or did not read the
	// input there, or nothing, as nobody played the step. `own` is a step of the update.
	enum class found { own, played, lost, dropped, nothing };
	struct sample { found kind = found::own; tref value = nullptr; };
	// What a past operator said at the last step of the run, least often true and most often:
	// one formula where it is `played`. Where it is `nothing`, a read of a step that nobody
	// played makes the difference. Over a future operator it is a formula of the steps to come,
	// read at the first step of the update, and its own past operators count from there.
	// In a comparison of values `exact` is what it said, by the truth of each comparison
	// that no step has (truth_in_comparison), where one can be written.
	struct said { found kind = found::own; tref least = nullptr, greatest = nullptr,
			exact = nullptr;
		tref read = nullptr; int_t step = 0; tref discarded = nullptr, unread_input = nullptr; };
	// A read that finds nothing: at its step of the update, or, in a past operator, at a step
	// of the run.
	struct open_read { tref read = nullptr; int_t step = 0; bool in_past = false;
		bool discarded = false; };

	// How many steps the run played before the update.
	int_t start = 0;
	// Whether a value is compared, not installed. It is 0 where it has no program for any
	// value of what nobody knows, 1 where it has every program for each of them. So one
	// program with one such value settles either question.
	bool comparison_reading = false;
	// What the read finds at a step of the update.
	std::function<sample(tref, int_t)> read;
	std::function<said(tref)> past;

	// The reads of @p fm that find nothing, at the first step of each stretch where they do.
	std::vector<open_read> missing(tref fm, tref* reading = nullptr) {
		const tref text = written(fm, true);
		if (reading) *reading = text;
		return std::exchange(open, {});
	}

	// @p fm, which hangs on nothing that nobody played, from its first step on. A value that
	// nobody knows is a constant there. So without a program it has none for any such value.
	// Once independence has been established, write a representative
	// for execution. Keep unread inputs on the update clock so that
	// revision can still ask for one output for every value.
	tref with_some_values(tref fm, bool for_revision = false, bool free_past = false) {
		const scoped_value fixing{ settled, for_revision };
		const scoped_value leave_open{ keep_samples, free_past };
		const tref here = written(fm, true);
		// Revision will put the text back onto the run clock. Its
		// past operators already have the prefix folded into them.
		return for_revision ? keep_past_ranges<node>(here, start, "t", true) : here;
	}

	// A dropped value, unlike a missing comparison, can occur with
	// either sign any number of times. Compare two independent
	// assignments on the very same continuation.
	std::optional<open_read> dropped;
	bool unresolved = false, bound_truth = false;
	tref unread_input = nullptr; // an input that its step did not read, at that step
	subtree_map<node, tref> other_values;

	// One written occurrence of a literal. Its two readings share the
	// unknown samples of the run with every other literal. A comparison
	// with no sample has its own truth in each reading (truth).
	std::pair<tref, tref> bounds(tref fm) {
		names.clear();
		return { written(fm, false), written(fm, true) };
	}

	// First vary the missing comparisons with all samples held fixed.
	// Once that leaves the answer unchanged, any one such reading
	// suffices to ask whether changing the discarded samples matters.
	result<std::optional<open_read>> hangs_on(tref fm, tref reading, bool covered) {
		result<std::optional<open_read>> r;
		if (!covered) { TAU_TRY(covered, no_choice_matters(fm)); }
		if (covered) {
			if (!other_values.empty()) {
				const tref other = rewriter::replace<node>(reading, other_values);
				if (!tau::subtree_equals(reading, other)) {
					TAU_TRY(const bool same, read_orders_agree<node>(reading, other));
					if (!same) return r.with_value(dropped);
				}
			}
			return r.with_value(std::optional<open_read>{});
		}
		// Vary one read at a time to name one that matters. The others keep one truth. The
		// question of all traces can be long, so one that the clocks tell is named first.
		std::vector<std::pair<std::string, open_read>> reads;
		std::set<std::string> texts;
		for (const auto& x : missing(fm))
			if (const auto [text, first] = texts.insert(TAU_TO_STR(x.read)); first)
				reads.emplace_back(*text, x);
		if (reads.size() > 1) for (const bool clocks_alone : { true, false })
			for (const auto& [text, x] : reads)
		{
			const scoped_value one{ only, &text };
			if (clocks_alone) {
				const tref least = written(fm, false);
				if (told_by_clocks(least, written(fm, true)) != false) continue;
			} else {
				TAU_TRY(bool without, no_choice_matters(fm));
				if (without) continue;
			}
			return r.with_value(std::optional<open_read>{ x });
		}
		return r.with_value(std::optional<open_read>{ reads.front().second });
	}

private:
	bool most = true;                  // which of the two texts is written
	bool by_steps = true;              // whether it tells one step from another (written)
	bool apart = true;                 // whether it then lies beyond the one that does
	const std::string* only = nullptr; // the read that varies, null for each of them
	size_t next = 0;                   // counts the free truths, alike in both texts
	size_t truths = 0;                 // the uses of them so far
	bool from_start = false;           // in what a past operator said (said)
	bool settled = false;              // write the update after checking all choices
	bool keep_samples = false;         // retain unplayed reads in a value comparison
	bool timed = false;                // below a temporal operator, where `[t]` is a step
	// the text of each part, by its way and by from_start
	std::map<std::tuple<tref, int, bool>, tref> walked;
	std::map<tref, said> pasts;        // what each past operator said
	subtree_map<node, size_t> alike;   // the free truth of a part that has one (alike_at)
	std::vector<std::string> names;    // of the streams that hold them
	subtree_map<node, tref> unknown;   // for a value nobody knows, by its step: any value
	size_t named = 0;
	std::set<std::string> used;
	std::vector<open_read> open;

	// Whether no choice matters between the two texts, or nothing where that is a question of
	// all traces. A least text that its clocks make F needs none. The update has no program
	// where they make the greatest F too, or where that cannot be at the step at which the
	// least is F. Elsewhere it hangs on the read or has no program. It is refused in each case.
	// No step is counted for that.
	static std::optional<bool> told_by_clocks(tref least, tref greatest) {
		if (least == greatest) return true;
		if (ltl_finite_routing()) return false;
		const auto at = refused_by_clocks(least);
		if (!at) return std::nullopt;
		return refused_by_clocks(greatest) || cannot_be_at(greatest, *at);
	}

	result<bool> no_choice_matters(tref fm) {
		result<bool> r;
		const auto [least, greatest] = bounds(fm);
		if (const auto told = told_by_clocks(least, greatest)) return r.with_value(*told);
		// A rule can settle it whatever the step is, and that is asked first, as steps far
		// away make the question long: `G a && G ([t >= 1000] || a || o9[t-1000] = 1)`.
		{
			const scoped_value any_step{ by_steps, false };
			const tref a = written(fm, false), b = written(fm, true);
			if (apart && a == b) return r.with_value(true);
			if (apart && (a != least || b != greatest))
				if (const auto same = read_orders_agree<node>(a, b);
					same.has_value() && same.value()) return r.with_value(true);
		}
		return read_orders_agree<node>(least, greatest);
	}

public:
	// The truth of @p a, a comparison or its negation, whose read v falls on the step @p at(v)
	// of the update, where the run has none for one of them and values are compared. All that
	// write this comparison for these steps share it. Null where it also reads a step of the
	// update or a name that a quantifier binds.
	static tref truth_in_comparison(tref a, const auto& at) {
		bool no = false;
		a = normalize_atomic_formula_operators<node, true, true>(a);
		for (; tau::get(a).child_is(tau::wff_neg); no = !no) a = tau::trim2(a);
		if (!is_read_comparison<node>(a) || speaks_of_variable<node>(a)) return nullptr;
		subtree_map<node, tref> reads;
		for (tref v : tau::get(a).select_top(is_child<node, tau::io_var>)) {
			const int_t j = at(v);
			if (j >= 0) return nullptr;
			reads.emplace(v, read_at_step<node>(v, j));
		}
		{
			const use_hooks_guard<node> hooks_off(false);
			a = rewriter::replace<node>(a, reads);
			// Compare the operands only after all the reads have their dates.
			const auto& op = tau::get(a)[0];
			if (op.is(tau::bf_eq) && subtree_less<node>{}(op.second(), op.first()))
				a = tau::build_bf_eq(op.second(), op.first());
		}
		return no ? tau::build_wff_neg(truth_of(a)) : truth_of(a);
	}
	// With the previous truth folded into the right operand, S and T
	// ask just that operand at step zero. Before folding, only a true
	// right operand of S or a false one of T settles it outright.
	static tref at_first_step(tref text, std::optional<int_t> after = {}) {
		using namespace early_time_detail;
		const use_hooks_guard<node> hooks(!after);
		auto first = [after](tref n) {
			while (is_child_past_quantifier<node>(n)) {
				const auto& op = tau::get(n)[0];
				if (after) {
					const auto [yes, no] = truth_steps<node>(
						run_clock_as_own<node>(op.second(), *after));
					const bool since = op.is(tau::wff_since);
					if (has_step(since ? no : yes, 0)) return n;
					return since ? tau::_T() : tau::_F();
				}
				n = op.second();
			}
			return n;
		};
		// An unsettled operator can ask its children at other steps.
		auto at_it = [](tref n) { return visit_wff<node>(n)
			&& !is_temporal_quantifier<node>(n); };
		return pre_order<node>(text).apply_unique(first, at_it);
	}

	// @p text, the previous truth folded in, where an always statement that its clocks ask at
	// step zero alone, as `G ([t = 0] -> O a && b)`, asks its past operators there too.
	static tref past_at_only_step(tref text) {
		const use_hooks_guard<node> hooks_on(true);
		text = at_first_step(text);
		subtree_map<node, tref> asked;
		for (tref s : tau::get(text).select_top(is_child_temporal_quantifier<node>)) {
			if (!tau::get(s).child_is(tau::wff_always)) continue;
			const tref body = tau::trim2(s);
			const auto fails = early_time_detail::truth_steps<node>(body).second;
			if (fails.iv.empty() || !fails.iv.back().second)
				asked.emplace(s, tau::build_wff_always(at_first_step(body)));
		}
		return asked.empty() ? text : rewriter::replace<node>(text, asked);
	}

	// The first step at which the clocks of @p text alone make it F, where they make it F on
	// every trace: an always statement is, where they make its body F at some step.
	static std::optional<size_t> refused_by_clocks(tref text) {
		using namespace early_time_detail;
		auto holds_at_0 = [](tref n) { return has_step(truth_steps<node>(n).first, 0); };
		text = at_first_step(text);
		subtree_map<node, tref> broken;
		size_t first = early_time_never;
		for (tref s : tau::get(text).select_top(is_child_temporal_quantifier<node>))
			if (tau::get(s).child_is(tau::wff_always)) {
				const tref body = tau::trim2(s);
				const size_t no = !holds_at_0(at_first_step(body)) ? 0
					: complement(truth_steps<node>(body).first).min();
				if (no == early_time_never) continue;
				broken.emplace(s, tau::_F());
				first = std::min(first, no);
			}
		const use_hooks_guard<node> hooks_on(true);
		if (!broken.empty()) text = rewriter::replace<node>(text, broken);
		if (holds_at_0(text)) return std::nullopt;
		return broken.empty() ? 0 : first;
	}

private:
	// Whether what @p text asks at its step @p at alone is F on every trace:
	// `G (o2[t] != o2[0])` at step 0.
	static bool cannot_be_at(tref text, size_t at) {
		const int_t j = static_cast<int_t>(at);
		const use_hooks_guard<node> hooks_on(true);
		trefs statements, asked;
		gather_top_conjuncts<node>(at_first_step(text), statements);
		for (tref s : statements) {
			const bool always = tau::get(s).child_is(tau::wff_always);
			const tref said = always ? tau::trim2(s) : s,
				body = at ? said : at_first_step(said);
			if (has_temporal<node>(body) || (!always && at)) continue;
			asked.push_back(tau::reget(with_reads<node>(constraints_at<node>(body, j),
				[j](tref v) { return is_io_initial<node>(v) ? nullptr
					: read_at_step<node>(v, j - get_io_var_shift<node>(v)); })));
		}
		const auto none = read_orders_agree<node>(build_wff_and<node>(asked), tau::_F());
		return none.has_value() && none.value();
	}

	// @p fm with the choices of its open comparisons that make it true most often, or least.
	// Without `by_steps` a time constraint past step 0, and a comparison that looks back, have a
	// truth of their own at every step, one for each text of them, and a comparison that is open
	// at some step is open at all. The two texts are further apart then (`apart`): where they
	// agree, so do those that tell the steps.
	tref written(tref fm, bool true_most_often) {
		most = true_most_often;
		apart = true;
		next = 0;
		alike.clear();
		walked.clear();
		open.clear();
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
			used.insert(get_var_name<node>(v));
		use_hooks_guard<node> hooks_on(true);
		const tref text = walk(fm, most ? 1 : -1);
		return settled ? text : run_clock_as_own<node>(text, start, true);
	}

	// @p way is 1 where the text that is written has to have @p n true as often as it can be,
	// -1 as seldom, and 0 where the text neither grows nor falls with it. The rounds of a
	// definition can hold one part millions of times: q[n] := q[n-1] || q[n-2]. It is walked
	// once, unless it has a free truth, which is another one in each copy.
	tref walk(tref n, int way) {
		const auto key = std::make_tuple(n, way, from_start);
		if (const auto it = walked.find(key); it != walked.end()) return it->second;
		poll_limits();
		const size_t before = truths;
		const tref text = written_part(n, way);
		if (before == truths) walked.emplace(key, text);
		return text;
	}
	tref written_part(tref n, int way) {
		const auto& t = tau::get(n);
		if (independent_of_prefix<node>(n)) return n;
		const scoped_value below{ timed, timed || is_child_temporal_quantifier<node>(n) };
		if (t.child_is(tau::bf_interval))
			if (tref both = comparisons_of_interval<node>(n)) return walk(both, way);
		if (is_read_comparison<node>(n)) return comparison(n, way);
		if (t.child_is(tau::constraint)) return clock(n);
		if (t.is(tau::bf) || t.is(tau::variable)) return n;
		if (is_child_past_quantifier<node>(n)) return with_past(n, way);
		return rewrite_children<node>(n, [&](tref c, size_t i) {
			return walk(c, way * operand_way(t.value.nt, i)); });
	}

	// The name of a stream that nothing else speaks of.
	std::string unused_name() {
		std::string name;
		do name = "o_choice_" + std::to_string(named++);
		while (used.contains(name) || is_declared_stream<node>(name));
		return name;
	}
	// The free truth number @p i, one at each step. What no temporal operator stands around is
	// asked at step 0 alone.
	tref free_truth(size_t i) {
		while (names.size() <= i) names.push_back(unused_name());
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		return tau::build_bf_eq(timed
			? tau::build_out_var_at_t(build_var_name<node>(names[i]), type)
			: tau::build_out_var_at_n(names[i], 0, type), tau::_1(type));
	}

	// The truth of what misses a step, which lies between @p least and @p greatest: a choice
	// of its own in each text where @p varies, else one that both share. Three numbers from
	// @p mine on are its own.
	tref truth(size_t mine, bool varies, int way, tref least = tau::_F(),
		tref greatest = tau::_T())
	{
		if (settled) return least;
		if (varies && way) return way > 0 ? greatest : least;
		++truths;
		return tau::build_wff_or(least, tau::build_wff_and(greatest,
			free_truth(mine + (!varies ? 0 : most ? 1 : 2))));
	}
	// A truth that is fixed before every path to come, one wherever the sets compared write
	// @p n: a value equals itself, and one that repeats a statement stays below it.
	static tref truth_of(tref n) {
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		return tau::build_bf_eq(tau::build_bf_uconst("", "truth of " + TAU_TO_STR(n), type),
			tau::_1(type));
	}
	bool varies(tref v) const { return !only || TAU_TO_STR(v) == *only; }

	// What the read @p v of a step with a value that nobody knows is there: one value for
	// all comparisons of both texts.
	tref any_value(tref v, bool discarded) {
		const size_t type = tau::get(v).get_ba_type();
		// One counterexample program and one assignment disprove
		// inclusion, equality or universality. The name fixes the
		// sample across paths, quotations and both comparison sides.
		if (comparison_reading) return tau::build_bf_uconst("",
			get_var_name<node>(v) + "[" + std::to_string(get_io_time_point<node>(v) - start)
				+ "]", type);
		if (settled) return discarded ? build_bf_f_type<node>(type)
			: tau::get(tau::bf, read_at_step<node>(v, get_io_time_point<node>(v) - start));
		const auto [at, first] = unknown.try_emplace(v, nullptr);
		if (!first) return at->second;
		// The sample predates every input path of a program. Use a
		// constant in each assignment, including under complement.
		auto fresh = [&] {
			return tau::build_bf_uconst("", unused_name() + "[past]", type); };
		at->second = fresh();
		if (discarded) other_values.emplace(at->second, fresh());
		return at->second;
	}

	// The one free truth of all parts that are written as @p n.
	tref alike_at(tref n) {
		const auto [at, first] = alike.try_emplace(n, next);
		if (first) ++next;
		return free_truth(at->second);
	}
	// A clock that tells the first step from the others costs the question that one step, so it
	// stays, as with_past keeps the step at which what a past operator said before counts.
	tref clock(tref c) {
		return by_steps || !constraint_numeral<node>(tau::get(c).first()) ? c : alike_at(c);
	}

	// The comparison @p a at each step: with the values that the run played, and with a truth
	// of its own where it reads what nobody played. All its reads at a step are looked at
	// before a value is put in, which could fold the others away.
	tref comparison(tref a, int way) {
		const size_t mine = std::exchange(next, next + 3);
		const std::string t = relative_time_variable<node>(a);
		const trefs reads = tau::get(a).select_top(is_child<node, tau::io_var>);
		// At the last step asked: whether @p a needs a read that nobody played whatever the
		// arguments of its tables are, and whether its truth varies there for some of them.
		bool unread = false, open_here = false;
		// @p a where its reads @p vs are asked at the step @p j of the update, and with
		// @p alone at no other step
		auto at_step = [&](const trefs& vs, int_t j, bool alone = true) {
			subtree_map<node, tref> values;
			subtree_set<node> nobody; // the reads that find nothing
			found worst = found::own;
			tref by = nullptr;
			for (tref v : vs) {
				const sample s = read(v, j);
				if (s.kind == found::nothing) nobody.insert(v);
				if (s.kind == found::played) values.emplace(tau::get(tau::bf, v), s.value);
				if (s.kind == found::lost || s.kind == found::dropped) {
					const bool discarded = s.kind == found::dropped;
					if (discarded && !dropped) dropped = open_read{ v, j, from_start, true };
					if (!discarded) {
						if (tau::get(v).is_input_variable()) unread_input = s.value;
						else unresolved = true;
					}
					values.emplace(tau::get(tau::bf, v), any_value(s.value, discarded));
				}
				if (s.kind > worst) worst = s.kind, by = v;
			}
			// (a comparison that can stay is read again, which folds `x = x`)
			auto with_values = [&values](tref f) { return values.empty() ? tau::reget(f)
				: rewriter::replace<node>(f, values); };
			unread = open_here = false;
			if (nobody.empty()) return with_values(a);
			open.push_back({ by, j });
			open_here = varies(by);
			const auto split = where_it_misses<node>(a,
				[&nobody](tref v) { return nobody.contains(v); });
			unread = tau::get(split.first).equals_T();
			if (!unread || speaks_of_variable<node>(a)) bound_truth = true;
			tref there = nullptr;
			if (!keep_samples) there = truth(mine, open_here, way);
			else if (alone) there = truth_in_comparison(a, [j](tref v) {
				return is_io_initial<node>(v) ? get_io_time_point<node>(v)
					: j - get_io_var_shift<node>(v); });
			if (!there) return with_values(a);
			if (unread) return there;
			const tref misses = with_values(split.first);
			return tau::build_wff_or(tau::build_wff_and(misses, there),
				tau::build_wff_and(tau::build_wff_neg(misses), with_values(split.second)));
		};
		trefs fixed = reads, relative = reads;
		std::erase_if(fixed, [](tref v) { return !is_io_initial<node>(v); });
		std::erase_if(relative, is_io_initial<node>);
		const int_t k = get_max_shift<node>(relative);
		// from step k on each relative read is one of the update, and a fixed step is
		// read at every step
		const tref later = at_step(fixed, 0, relative.empty());
		if ((unread && !keep_samples) || !k) return later;
		// The steps before k in stretches: each step that the run played is one, and so are
		// those before the run.
		std::set<int_t> begins{ 0, k };
		for (tref v : relative) {
			const int_t back = get_io_var_shift<node>(v);
			for (int_t j = std::max(int_t{ 0 }, back - start); j <= back && j < k; ++j)
				begins.insert(j);
		}
		if (!by_steps) {
			// One that speaks of a variable has no one truth at a step: it is T or F for
			// all values where the text grows or falls with it. Elsewhere no bit stands for
			// it: `ex x (a <-> x != o2[t])` holds for each truth of a, but not with
			// `x = o1[t-1]` in place of a.
			bool open_at_some = speaks_of_variable<node>(a);
			if (open_at_some && !way) apart = false;
			for (int_t j : begins) if (j < k && !open_at_some) {
				at_step(reads, j);
				open_at_some = open_here;
			}
			return open_at_some ? truth(mine, true, way) : alike_at(a);
		}
		trefs cases;
		for (auto it = begins.begin(); *it < k;) {
			poll_limits();
			const int_t j = *it++, last = *it - 1;
			const tref here = j == last ? step_clock<node>(tau::ctn_eq, t, j)
				: tau::build_wff_and(step_clock<node>(tau::ctn_gteq, t, j),
					step_clock<node>(tau::ctn_lteq, t, last));
			cases.push_back(tau::build_wff_and(here, at_step(reads, j, j == last)));
		}
		cases.push_back(tau::build_wff_and(step_clock<node>(tau::ctn_gteq, t, k), later));
		return tau::build_wff_or(cases);
	}

	// The past operator @p op from the first step of the update on, with what it said at the
	// step before: `a S b` holds at that first step where b does, or where a does and it held
	// before. `a T b` fails there where b does, or where a does and it failed before.
	tref with_past(tref op, int way) {
		const size_t mine = std::exchange(next, next + 3);
		const auto& t = tau::get(op)[0];
		const bool since = t.is(tau::wff_since);
		const tref a = walk(t.first(), way), b = walk(t.second(), way);
		said s;
		if (!from_start) {
			const auto [at, first] = pasts.try_emplace(op);
			if (first) at->second = past(op);
			s = at->second;
		}
		if (s.kind == found::own) return since ? tau::build_wff_since(a, b)
			: tau::build_wff_trigger(a, b);
		if (s.kind == found::nothing) open.push_back({ s.read, s.step, true });
		if (s.kind == found::lost) unresolved = true;
		if (s.unread_input) unread_input = s.unread_input;
		// A name free in the operand may be bound around the past
		// operator. The missing comparison still has one truth for
		// the entire range of that binder.
		if (s.read && speaks_of_variable<node>(op)) bound_truth = true;
		if (s.discarded && !dropped) dropped = open_read{ s.discarded, 0, true, true };
		const scoped_value here{ from_start, true };
		const tref least = walk(s.least, way), greatest = walk(s.greatest, way);
		// Where a missing comparison has no truth of its own, as below a quantifier that
		// binds a name in it, the operator has one. It tells all that several missing steps
		// leave open only where the operator is T or F after them, so with no future inside.
		const bool compares = settled && keep_samples;
		if (compares && !s.exact && s.kind != found::played
			&& (has_temporal<node>(least) || has_temporal<node>(greatest))) unresolved = true;
		const tref held = s.kind == found::played ? least
				: compares && s.exact ? walk(s.exact, way)
				: compares ? tau::build_wff_or(least,
					tau::build_wff_and(greatest, truth_of(op)))
				: truth(mine, s.kind == found::lost
					|| (s.kind == found::nothing && varies(s.read)), way, least, greatest);
		// Once true with an always-true left side stays true. The
		// dual trigger stays false. Neither needs a clock or a bit.
		if (since && tau::get(a).equals_T() && tau::get(held).equals_T()) return tau::_T();
		if (!since && tau::get(a).equals_F() && tau::get(held).equals_F()) return tau::_F();
		// The hooks write `[t = 0]` as two constraints, so it is not one for clock to look at.
		const tref when = step_clock<node>(since ? tau::ctn_eq : tau::ctn_gt,
			relative_time_variable<node>(op), 0);
		if (since) return tau::build_wff_since(a, tau::build_wff_or(b,
			tau::build_wff_and(when, tau::build_wff_and(a, held))));
		return tau::build_wff_trigger(a, tau::build_wff_and(b,
			tau::build_wff_or(when, tau::build_wff_or(a, held))));
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__UNPLAYED_STEPS_H__
