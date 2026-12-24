// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file interpreter.h
 * @brief Step-by-step execution interpreter for normalized Tau specifications.
 *
 * `interpreter<node>` drives the I/O loop: it reads input streams, solves
 * the current specification step, and writes output streams. `run()` is the
 * convenience entry point for a bounded or unbounded execution.
 */

#ifndef __IDNI__TAU__INTERPRETER_H__
#define __IDNI__TAU__INTERPRETER_H__

#include "solver.h"
#include "ltl_aba.h"
#include "satisfiability.h"
#include "ba_reading.h"
#include "output_preferences.h"
#include "tau_memory_budget.h"
#include "early_time.h"
#include "output_choices.h"
#include "output_rules.h"
#include "pointwise_revision.h"

#include <array>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <optional>
#include <span>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace idni::tau_lang {

/// Where rules give way to an update, and what is left there.
struct rules_given_way {
	/// The condition on a step, T when it is every step; null when the
	/// condition is not given (arithmetic, a failed normalization).
	tref where = nullptr;
	/// The outputs whose rules do not hold at such a step.
	std::set<std::string> rules;
	/// Those of them no rule speaks of there.
	std::set<std::string> free;
};

/**
 * @brief True for a stream name the interpreter keeps for its own outputs,
 * which it solves every step and never writes: the LTL state bits, the
 * hidden streams `w_<...>` of a compiled program set, the step counter bits, a clause's warm-up, and the `_e`
 * and `_f` streams, and the marks `o__zero_<n>` of a read before step 0
 * (zero_open_mark). A specification may not use one.
 */
inline bool is_reserved_stream_name(const std::string& name) {
	return (name.size() > 8 && name.starts_with("o__ltl_s"))
		|| (name.size() > 8 && name.starts_with("o__zero_"))
		|| (name.size() > 9 && name.starts_with("o__ltl_ms"))
		|| (name.size() > 10 && name.starts_with("o__ltl_ctr"))
		|| name == "o__warmup"
		|| (name.size() > 2 && name.starts_with("w_"))
		|| (name.size() > 1 && (name.starts_with("_e")
			|| name.starts_with("_f")));
}

/**
 * @brief The input stream a run feeds to an input of the universe of
 * programs that a compiled value of type tau adds (`w_ps_u<j>`,
 * program_set_compiled::universe_inputs): no user names such an input, so
 * it is never asked for and never printed. The run plays the environment
 * that keeps it at @p value (the carrier's 0) at every step: a program in
 * the set meets the specification on every input path, so one path is as
 * good as another for the run, and this one makes every run of the same
 * specification and inputs the same.
 */
struct universe_input_stream : public serialized_constant_input_stream {
	explicit universe_input_stream(std::string v = "0")
		: value(std::move(v)) {}
	std::shared_ptr<serialized_constant_input_stream> rebuild() override {
		return std::make_shared<universe_input_stream>(value);
	}
	std::optional<std::string> get() override { return value; }
	std::string value;
};

/**
 * @brief Register the streams of @p compiled, a value of type tau compiled
 * for a run (compile_program_set), in @p ctx: its hidden outputs
 * (predictions, selectors, memberships), which the run solves and never
 * prints (is_reserved_stream_name), and its universe inputs, which the run
 * feeds itself (universe_input_stream). A stream @p ctx has already is
 * left as it is.
 * @tparam node Tree node type.
 * @tparam C program_set_compiled<node>.
 * @param ctx The context the run reads its streams from.
 * @param compiled The compiled value.
 */
template <NodeType node, typename C>
void register_compiled_streams(io_context<node>& ctx, const C& compiled) {
	auto has = [&](const std::string& name) {
		return ctx.input_remaps.contains(name)
			|| ctx.output_remaps.contains(name);
	};
	for (const auto& [name, type] : compiled.hidden)
		if (!has(name)) ctx.add_output(name, type,
			std::make_shared<vector_output_stream>());
	for (const auto& name : compiled.universe_inputs) {
		if (has(name)) continue;
		size_t type = 0;
		for (const auto& [n, t] : compiled.inputs)
			if (n == name) { type = t; break; }
		if (type) ctx.add_input(name, type,
			std::make_shared<universe_input_stream>());
	}
}

/**
 * @brief True for the name (as a `uconst_name` holds it, `:` first) of an
 * uninterpreted constant Tau makes for a choice of a compiled value of type
 * tau: in an update (interpreter::update_specification) the selector of a
 * union and the membership of a literal of a symmetric difference, and in a
 * value a program plays from step 0 what a stream was before it
 * (compile_program_set). Its name starts with `_`, which no constant a user writes
 * can (the grammar's `chars` starts with a letter), so it is fresh against
 * every text. It is chosen once, by the revision or before the first step
 * of the run, never printed
 * (print_chosen_constants), and a revision that reads one is planned by
 * the data game (plan_update).
 */
inline bool is_hidden_choice_constant_name(const std::string& name) {
	return name.starts_with(":_w_ps") || name.starts_with("_w_ps");
}

/**
 * @brief True for a hidden choice constant (is_hidden_choice_constant_name)
 * that is a value of a stream: the first value of the input path a
 * complemented literal of an update predicts (`<:_w_psup<n>_<k>_d_<x>>`,
 * interpreter::update_specification), or the value of a stream k steps
 * before step 0 (`<:_w_ps_d_<k>_<x>>`, compile_program_set); the others (a union's selector `_b`, a
 * membership bit `_m`) are bits.
 */
inline bool is_hidden_prediction_constant_name(const std::string& name) {
	return is_hidden_choice_constant_name(name)
		&& name.find("_d_") != std::string::npos;
}

/// What became of an update given to a run (update_result).
enum class update_status : uint8_t {
	none,      ///< no update was given
	applied,   ///< the running specification changed
	unchanged, ///< the running specification already implied the update
	refused    ///< the update is not in force; update_result::reason says why
};

/// Why an update is refused (update_result::reason).
enum class update_refusal : uint8_t {
	parse,            ///< its text is no formula
	type,             ///< it gives a stream or a constant of the run another type
	open_time,        ///< it reads a time t outside every temporal operator
	free_variable,    ///< it has a free variable
	constant,         ///< a `{ }` block of it reads a constant it brings
	history,          ///< it reads a step the run does not have
	unsat,            ///< no trace satisfies it
	restricts_inputs, ///< a statement of it constrains input streams alone
	unrealizable,     ///< no choice of the outputs keeps it for every input
	not_taken,        ///< the specification gave the update stream u another value
	failed            ///< it was not decided; the report has the error
};

/// The word of @p s, as the bindings give it.
inline std::string_view update_status_name(update_status s) {
	switch (s) {
	case update_status::none:      return "none";
	case update_status::applied:   return "applied";
	case update_status::unchanged: return "unchanged";
	case update_status::refused:   return "refused";
	}
	return "";
}

/// The word of @p why, as the bindings give it.
inline std::string_view update_refusal_name(update_refusal why) {
	switch (why) {
	case update_refusal::parse:            return "parse";
	case update_refusal::type:             return "type";
	case update_refusal::open_time:        return "open-time";
	case update_refusal::free_variable:    return "free-variable";
	case update_refusal::constant:         return "constant";
	case update_refusal::history:          return "history";
	case update_refusal::unsat:            return "unsat";
	case update_refusal::restricts_inputs: return "restricts-inputs";
	case update_refusal::unrealizable:     return "unrealizable";
	case update_refusal::not_taken:        return "not-taken";
	case update_refusal::failed:           return "failed";
	}
	return "";
}

/**
 * @brief What became of the update a step, `update` or `can_extend` was
 * given (interpreter::last_update, api::last_update).
 *
 * After `can_extend` it is what `update` would do, and the running
 * specification is as it was.
 */
struct update_result {
	update_status status = update_status::none;
	/// Set exactly when the update is refused.
	std::optional<update_refusal> reason;
	/// The revision (spec_revision) before the update, and after it: one
	/// more when it is applied, else the same.
	size_t revision_before = 0, revision_after = 0;

	/// No update at revision @p at.
	static update_result nothing(size_t at) {
		return { update_status::none, std::nullopt, at, at };
	}
	/// An update refused at revision @p at.
	static update_result refused(size_t at,
		std::optional<update_refusal> why = std::nullopt)
	{
		return { update_status::refused, why, at, at };
	}
	/// An update accepted at revision @p at, which it changes or not.
	static update_result accepted(size_t at, bool changes) {
		return { changes ? update_status::applied
			: update_status::unchanged, std::nullopt, at,
			at + (changes ? 1 : 0) };
	}
	bool operator==(const update_result&) const = default;
};

/// A statement as it was given, by the first specification of a run or by an update.
template <NodeType node>
struct given_statement {
	/// The statement on the clock of the run, the values played before it put in.
	htref formula;
	/// How it shows: the same, or the term of type tau it was compiled from.
	htref written;
	/// The step it holds from.
	int_t step;
	/// The last step at which it asks anything, for one about steps with a
	/// number; -1 when it has none.
	int_t last = -1;
	/// Whether it was compiled from a term of type tau.
	bool of_term = false;
};

/// A statement an update would take something from (interpreter::preview).
template <NodeType node>
struct lost_statement {
	given_statement<node> given;
	/// Whether every run from here on keeps the statement today. Otherwise an
	/// earlier update has taken some of its steps, and this one takes more.
	bool held;
	/// Where a run can break the statement after the update and cannot today: a
	/// condition on the inputs of a step and on what was played before it.
	/// nullptr for a statement that no single step breaks, as a goal.
	htref where;
};

/// What an update would do to a run (interpreter::preview).
template <NodeType node>
struct update_preview {
	/// What update() would answer.
	update_result update;
	/// The statements it takes something from: those that hold as a whole today
	/// first, each kind in the order it was given.
	std::vector<lost_statement<node>> lost;
};

/** @brief Map from variables to their assigned tree values (solution map). */
template <NodeType node>
using assignment = subtree_map<node, tref>;

/** @brief System of equations to solve, keyed by BA type identifier. */
using system = std::map<size_t, tref>;

/**
 * @brief The values a run played at its last steps, the inputs read and the
 * outputs chosen, one column per stream. An update reads a played step
 * through a negative position (prepare_update_at_time_point), and a
 * revision reads the run before it through its past operators
 * (fold_run_history), while the interpreter's memory keeps only what a step
 * can still read. The run keeps the steps from kept_from() on: a step older
 * than them is one the run does not have (forget_before). Each value is kept
 * once, by its handle, which the tree GC keeps without a walk, as long as a
 * kept step holds it; a column holds one index per step.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct run_history {
	/// The value of stream (name, type, input) at @p step, as memory held
	/// it; nullptr when the run did not play the stream there or no longer
	/// keeps the step.
	tref value(const std::string& name, size_t tid, bool input, int_t step)
		const
	{
		auto it = columns.find({ name, tid, input });
		if (it == columns.end() || step < it->second.first) return nullptr;
		const auto& at = it->second.at;
		const size_t i = (size_t)(step - it->second.first);
		if (i >= at.size() || !at[i]) return nullptr;
		return values[at[i] - 1]->get();
	}
	/// Keeps @p v as the value of the stream at @p step, unless the run
	/// keeps no step that old.
	void record(const std::string& name, size_t tid, bool input,
		int_t step, tref v)
	{
		if (step < kept_from_) return;
		auto& c = columns[{ name, tid, input }];
		if (c.at.empty()) c.first = step;
		if (step < c.first) return;
		const size_t i = (size_t)(step - c.first);
		if (c.at.size() <= i) c.at.resize(i + 1, 0);
		const uint32_t id = keep(v);
		if (c.at[i]) release(c.at[i]);
		c.at[i] = id;
	}
	/// Drops the values of every step before @p step, and each value no
	/// kept step holds any more: from then on the run keeps no step before
	/// @p step. A step at or before kept_from() changes nothing.
	void forget_before(int_t step) {
		if (step <= kept_from_) return;
		kept_from_ = step;
		for (auto it = columns.begin(); it != columns.end();) {
			auto& c = it->second;
			while (!c.at.empty() && c.first < step) {
				if (c.at.front()) release(c.at.front());
				c.at.pop_front();
				++c.first;
			}
			if (c.at.empty()) it = columns.erase(it);
			else ++it;
		}
	}
	/// Drops the values of @p step and of every step after it.
	void forget_from(int_t step) {
		for (auto it = columns.begin(); it != columns.end();) {
			auto& c = it->second;
			while (!c.at.empty()
				&& c.first + (int_t)c.at.size() > step)
			{
				if (c.at.back()) release(c.at.back());
				c.at.pop_back();
			}
			if (c.at.empty()) it = columns.erase(it);
			else ++it;
		}
	}
	/// Whether the steps before the run are the values it was given and not
	/// ones it played (begin_after): none of them is dropped, and a value that
	/// is missing is not known, where a run lacks one only for a stream
	/// it did not have.
	bool given = false;
	/// The oldest step the run may still keep: every step before it was
	/// dropped (forget_before).
	int_t kept_from() const { return kept_from_; }
	/// The number of distinct values the kept steps hold.
	size_t kept_values() const { return index.size(); }
	void clear() {
		columns.clear(); values.clear(); refs.clear(); free_ids.clear();
		index.clear(); kept_from_ = 0; given = false;
	}
private:
	struct column {
		/// the step of at[0]
		int_t first = 0;
		/// per step, 1 + the index of its value in `values`; 0 for none
		std::deque<uint32_t> at;
	};
	/// 1 + the index of @p v in `values`, which it is added to when no
	/// kept step holds it yet; one more step holds it.
	uint32_t keep(tref v) {
		if (auto it = index.find(v); it != index.end()) {
			++refs[it->second - 1];
			return it->second;
		}
		uint32_t id;
		if (!free_ids.empty()) {
			id = free_ids.back();
			free_ids.pop_back();
			values[id - 1] = tree<node>::geth(v);
			refs[id - 1] = 1;
		} else {
			values.push_back(tree<node>::geth(v));
			refs.push_back(1);
			id = (uint32_t)values.size();
		}
		index.emplace(v, id);
		return id;
	}
	/// One step less holds the value @p id; with none left it is dropped
	/// and its slot reused.
	void release(uint32_t id) {
		if (--refs[id - 1]) return;
		index.erase(values[id - 1]->get());
		values[id - 1] = htref{};
		free_ids.push_back(id);
	}
	std::map<std::tuple<std::string, size_t, bool>, column> columns;
	std::vector<htref> values;
	/// per value, how many kept steps hold it
	std::vector<size_t> refs;
	/// the slots of `values` no kept step holds
	std::vector<uint32_t> free_ids;
	std::unordered_map<tref, uint32_t> index;
	int_t kept_from_ = 0;
};

/**
 * @brief The value of a past operator (`S` or `T`) at a played step, read
 * from the step its specification started at. The run carries the past
 * operators of its running specification forward with it
 * (carry_past_operators), so a revision reads their value without the
 * steps the run dropped (revision_history_steps).
 */
struct carried_past {
	/// the step the value is of
	int_t step = 0;
	/// 1 true, 0 false, -1 unknown: the steps played leave it so, for
	/// the reason in `failure`
	int value = -1;
	std::string failure;
	/// whether the reason is the tree node budget, which stopped the
	/// reading of the value before the run dropped the steps it reads
	/// (plan_budget_carry)
	bool out_of_budget = false;
};

/**
 * @brief Whether the steps a run keeps, from @p kept_from on, still lead
 * from the carry @p before of a past operator of the part started at
 * @p anchor, or from @p anchor when it has none, to the steps after: a
 * reading from there reads no step the run dropped.
 */
inline bool carry_leads_on(const std::optional<carried_past>& before,
	int_t anchor, int_t kept_from)
{
	return before ? before->step + 1 >= kept_from : anchor >= kept_from;
}

/// What carry_past_operators does with a past operator when the tree node
/// budget kept it, or one it is inside, from being read (plan_budget_carry).
enum class budget_carry {
	/// read as the fold read it
	read,
	/// the carry it had, or none, stays
	keep,
	/// kept unknown at the step, with the budget as its reason
	lost
};

/**
 * @brief What the run keeps for the past operators of the part started at
 * @p anchor when the tree node budget kept the carry from reading some of
 * them (carry_past_operators): `unread[i]` says it did for operator i,
 * `before[i]` is the carry it had, if any, and `inside[i]` lists the
 * operators inside it; the steps before @p kept_from are dropped right
 * after.
 *
 * An unread operator keeps the carry it had while the steps kept still
 * lead on from it and from the carry of each operator inside it
 * (carry_leads_on), none of which is of a step past the one after its
 * own: a later carry or revision reads on from there, under the budget
 * then in force. The operators inside it then keep theirs too,
 * even one read now: the reading of the outer one from its carry reads
 * them at the steps after it, which a carry moved past would not give.
 * Otherwise the steps that led there are gone, and the unread operator is
 * kept unknown at the step, with the budget as its reason: a reading that
 * it leaves undecided reports that budget, and one that later steps
 * decide whatever it was (`S` once its right operand holds) reads on. Any
 * other operator is read as the fold read it.
 */
inline std::vector<budget_carry> plan_budget_carry(
	const std::vector<std::optional<carried_past>>& before,
	const std::vector<std::vector<size_t>>& inside,
	const std::vector<bool>& unread, int_t anchor, int_t kept_from)
{
	const size_t n = unread.size();
	std::vector<budget_carry> plan(n, budget_carry::read);
	std::vector<bool> stays(n, false);
	for (size_t i = 0; i < n; ++i) {
		if (!unread[i]) continue;
		bool leads = carry_leads_on(before[i], anchor, kept_from);
		// the reading of i from its carry reads k from the step after
		// it, which a carry of k at a later step does not give
		for (size_t k : inside[i])
			leads = leads && carry_leads_on(before[k], anchor, kept_from)
				&& (!before[i] || !before[k]
					|| before[k]->step <= before[i]->step + 1);
		if (!leads) {
			plan[i] = budget_carry::lost;
			continue;
		}
		stays[i] = true;
		for (size_t k : inside[i]) stays[k] = true;
	}
	// an operator inside one that stays stays as well, whatever it is
	for (size_t i = 0; i < n; ++i)
		if (stays[i]) plan[i] = budget_carry::keep;
	return plan;
}

template <NodeType node>
struct api;
template <NodeType node>
struct checkpoint;

/**
 * @brief Pluggable source of the solution `interpreter::step` commits each step.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct step_provider {
	virtual ~step_provider() = default;

	/**
	 * @brief A provider that goes on from the same place and shares no state
	 * with this one: a step of either changes nothing in the other. What
	 * never changes (a solved game, baked tables) is shared.
	 */
	virtual std::shared_ptr<step_provider> clone() const = 0;

	/**
	 * @brief Produce the (unfiltered) solution for the current step.
	 * @param step_spec Spec parts to satisfy this step.
	 * @param memory Committed memory so far this step (inputs already merged in).
	 * @param time_point Current execution time point.
	 * @param formula_time_point Time point the running formula is phrased at.
	 * @return The solution, or `std::nullopt` when the step has none (for
	 * the default provider: some part of @p step_spec has no solvable
	 * path); the report carries the probes tried along the way.
	 */
	virtual result<std::optional<solution<node>>> produce(
		const trefs& step_spec, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point) = 0;

	/**
	 * @brief produce() for a step whose parts have alternatives: in each
	 * part the provider takes the first alternative it solves, so each part
	 * is solved once. The interpreter asks only a provider that
	 * chooses_alternatives(), and only for a step with no part whose weaker
	 * alternatives were cut off; otherwise it probes the alternatives
	 * itself and calls produce() with the chosen ones. An alternative
	 * whose solve gives up leaves its part undecided, an error.
	 * @param parts The alternatives of each part, in order.
	 * @param memory Committed memory so far this step (inputs already merged in).
	 * @param time_point Current execution time point.
	 * @param formula_time_point Time point the running formula is phrased at.
	 * @param chosen Set to the index of the alternative each part takes.
	 * @return As produce(); an error when no alternative of some part
	 * solves.
	 */
	virtual result<std::optional<solution<node>>> produce_choosing(
		const std::vector<trefs>& parts, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point,
		std::vector<size_t>& chosen)
	{
		trefs first;
		for (const auto& alts : parts) first.push_back(alts.front());
		chosen.assign(parts.size(), 0);
		return produce(first, memory, time_point, formula_time_point);
	}

	/// @brief True when the provider chooses the alternative of each part
	/// itself (produce_choosing).
	virtual bool chooses_alternatives() const { return false; }

	/**
	 * @brief The inputs of a step the provider reads.
	 * @param vars The inputs of the step, one io_var each.
	 * @return The ones to read, or nullopt to leave the choice to the
	 * spec's lookback filter (appear_within_lookback).
	 */
	virtual std::optional<trefs> read_set(const trefs& vars) const {
		(void)vars;
		return std::nullopt;
	}

	/// @brief The state of the strategy the provider plays, when it has one.
	virtual std::optional<size_t> strategy_state() const { return std::nullopt; }

	/// @brief Past steps the provider reads beyond the spec's own lookback.
	virtual int_t lookback() const { return 0; }

	/// @brief The last fixed step the spec the provider plays reads.
	virtual int_t highest_fixed_step() const { return 0; }

	/// @brief Starts the provider's own memory afresh (interpreter::reset).
	virtual void reset() {}

	/**
	 * @brief A function that puts the provider back to where it is now;
	 * empty when no step moves anything in it.
	 *
	 * A strategy moves when it produces a step, and the step can still
	 * fail after that. The interpreter takes such a step back, its values
	 * and the provider's place both, so that a step at the same time point,
	 * with these inputs or others, starts from where the failed one did.
	 * Every provider that keeps a state between steps overrides it. The
	 * function is used at most once, and before the provider goes away.
	 */
	virtual std::function<void()> place() { return {}; }

	/// @brief Adds the trees the provider reads to @p keep, the roots of
	/// interpreter::maybe_gc.
	virtual void collect_live_refs(std::unordered_set<tref>& keep) const {
		(void)keep;
	}
};

/// @brief Default step_provider: re-runs the general solver every step. Full
/// definition in interpreter.tmpl.h; forward-declared for make_interpreter's use.
template <NodeType node>
struct solve_step_provider;

/// @brief step_provider playing a strategy of the data game; defined in
/// interpreter.tmpl.h.
template <NodeType node>
struct data_game_step_provider;

/// @brief step_provider playing the data-game strategies of the parts of a
/// spec that share no output (ltl-compositional); defined in
/// interpreter.tmpl.h.
template <NodeType node>
struct composite_step_provider;

/**
 * @brief The set of live objects of type @p D.
 *
 * The tree store is shared by every interpreter of a process, so a sweep that
 * one interpreter starts must pin the nodes all of them hold. @p D derives
 * from this (CRTP); each constructor adds the object and the destructor
 * removes it, so a copy or a move is in the set at its own address.
 * @tparam D The registered type.
 */
template <typename D>
struct live_registry {
	live_registry() { add(); }
	live_registry(const live_registry&) { add(); }
	live_registry(live_registry&&) noexcept { add(); }
	live_registry& operator=(const live_registry&) { return *this; }
	live_registry& operator=(live_registry&&) noexcept { return *this; }
	~live_registry() {
		std::lock_guard lock(mutex());
		objects().erase(static_cast<D*>(this));
	}

	/// @brief Call @p f on every live object, under the registry lock.
	template <typename F>
	static void for_each(F&& f) {
		std::lock_guard lock(mutex());
		for (D* d : objects()) f(*d);
	}

private:
	void add() {
		std::lock_guard lock(mutex());
		objects().insert(static_cast<D*>(this));
	}
	static std::unordered_set<D*>& objects() {
		static std::unordered_set<D*> set;
		return set;
	}
	static std::mutex& mutex() {
		static std::mutex m;
		return m;
	}
};

// The data of an interpreter, in groups by what changes them. Copied as they are,
// the first five are a run that goes on from the same place, with a provider that
// is at the same place too. A new data member belongs in one of these groups,
// never in the interpreter itself, so that no copy of a run can forget it: the
// constructor does not compile otherwise (interpreter_layout).
// Why a run is a value: docs/design/library.md.

/// @brief What a run is built with. Nothing changes it while the run lives.
template <NodeType node>
struct run_fixed {
	/// api::reset calls so far. An interpreter whose `resets_at_build` is
	/// behind it holds raw trefs the last sweep freed.
	static inline size_t resets = 0;
	size_t resets_at_build = resets;
	/// The same for a run and all its copies: only a state of the same run
	/// can be put back (back_at).
	std::shared_ptr<const char> origin_ = std::make_shared<const char>('\0');
	/// Whether a step without outputs says so on the console; a run that
	/// only checks a verdict keeps it off.
	bool announce_no_output = true;
	/// Whether a step sweeps the store once it nears the memory limit
	/// (tree_store_near_memory_limit), whatever gc_growth_factor says. A
	/// caller that holds trees of its own as raw trefs, which a sweep
	/// would free, turns it off: its store then only grows, and the
	/// memory limit stops it as any command (the self-check of a verdict
	/// does).
	bool sweeps_near_memory_limit = true;
	/// Table mode only: atoms (input guards + witness templates) a table
	/// strategy may consult, seeded by make_table_interpreter and consulted
	/// by appear_within_lookback ALONGSIDE ubt_ctn (which table mode leaves
	/// empty on purpose -- see make_table_interpreter's doc comment). Kept
	/// separate from ubt_ctn so it never reaches calculate_initial_spec /
	/// get_ubt_ctn_at, whose QE machinery table mode is built to bypass.
	htrefs live_probe_atoms;
	/// The registered definitions (definitions<node>) as they were when
	/// api::get_interpreter built the interpreter: the ones a revision
	/// given to api::update or api::can_extend calls, and the value of a
	/// tau input (input_with_definitions).
	rewriter::rules registered_definitions;
	/// LA-N3: auxiliary output names (`o__ltl_s<k>__`) of the inner /
	/// off-spine S operators from the pure-past compile-away, whose t=0
	/// anchor is not expressible in the safety formula itself. Set by
	/// make_interpreter from ltl_to_safety_formula_full's third result;
	/// consumed by seed_since_aux_bits() (make_interpreter and reset()).
	std::vector<std::string> since_aux_anchor_;
	/// The type id of the Boolean carrier the spec was built with
	/// (bool_carrier_type); every entry of the run reopens its scope, so the
	/// hidden 0/1 streams keep one type from the build to the last step.
	size_t bool_carrier_ = 0;
	/// The uninterpreted constants of the text the run was given, typed as
	/// written there (value_text_constant).
	std::vector<htref> text_constants_;
	/// The formula the run was given, when it plays one that implies it
	/// (with_undecided_parts_as), else empty. The played one does not hold
	/// what was written beside it, so no update revises it (plan_update),
	/// and current_spec() gives this one.
	htref written_spec_;
};

/// @brief An optional value that its copies share: for a large value that is
/// read in many places and only ever replaced whole.
template <typename T>
struct shared_optional {
	shared_optional() = default;
	shared_optional(std::optional<T> v)
		: value(v ? std::make_shared<T>(std::move(*v)) : nullptr) {}
	shared_optional(std::shared_ptr<const T> v) : value(std::move(v)) {}

	bool has_value() const { return value != nullptr; }
	explicit operator bool() const { return has_value(); }
	const T& operator*() const { return *value; }
	const T* operator->() const { return value.get(); }
	void reset() { value.reset(); }
	/// @brief Holds @p v from now on; the copies made before keep theirs.
	void emplace(T v) { value = std::make_shared<const T>(std::move(v)); }
private:
	std::shared_ptr<const T> value;
};

/// @brief The specification a run plays and what was computed with it. An update
/// replaces it; a step changes only the constants an input brings, and the far
/// parts it takes back to their step-by-step form.
template <NodeType node>
struct run_revision {
	using tau = tree<node>;
	/// The committed approval hash (empty if no commit_realiser call has
	/// occurred). Public so downstream policy checks can read it.
	std::string committed_approval_hash;
	// I1 (factored spec storage): each spec part holds an ORDERED list of
	// alternative formulas, strongest first. Semantically the part is the
	// disjunction of its alternatives; operationally step() tries them in
	// order and the first solvable one wins, which implements the
	// pointwise-revision preference "follow the accumulated spec when the
	// current inputs allow it, else fall back to the newer update" without
	// ever embedding the ¬∃outs.(S∧U) guard (and thus a second copy of the
	// whole spec) into a stored formula. Stored size grows additively per
	// update instead of doubling.
	/// Per spec part, the executable continuations of its alternatives.
	/// For a registered far part the walk supplies the prefix before P.
	/// Parallel to `original_spec` (same size, same part order) -- the
	/// multi-state Mealy initial-output part pushed by make_interpreter
	/// has a representative-less entry in `original_spec` too.
	std::vector<htrefs> ubt_ctn;
	/// Partition of spec: per part the ordered alternative formulas with a
	/// representative for its set of output streams.
	std::vector<std::pair<htrefs, htref>> original_spec;
	/// The I/O context the streams and the stream types come from.
	io_context<node> ctx;
	/// Cached LTL synthesis solution from `ltl_to_safety_formula_full` if the
	/// spec needed Mealy synthesis (general LTL with future operators). Empty
	/// for pure-safety / pure-past-LTL specs that bypass `solve_ltl_aba`.
	///
	/// When present, downstream code can:
	///   - read sol.aut to introspect the Mealy strategy (states, edges),
	///   - correlate the runtime Mealy state with the auxiliary binary state
	///     bits `o__ltl_ms<i>__` in `memory` (per `encode_mealy_as_safety`),
	///   - emit DOT visualisations, extract boundary traces, etc. — without
	///     re-running synthesis.
	shared_optional<ltl_aba_solution<node>> cached_solution;
	/// Backs strategy_stale().
	bool cached_solution_stale_ = false;
	/// The step the Mealy machine with state the run plays started at in
	/// its initial state: 0 unless a revision started it as a safety
	/// formula (plan_data_game_update). Its warm-up is fixed at that step,
	/// so reset() cannot restart it at step 0 and refuses.
	int_t strategy_start_ = 0;
	/// Counts applied updates; see spec_revision(). An update the running
	/// specification already implies is none.
	size_t spec_revision_ = 0;
	/// Counts the compilations of update_specification, accepted or not:
	/// each names its hidden streams and constants `w_psup<n>_...` with
	/// its own number, so that no two compilations (a rejected update and
	/// the next one among them) share a name.
	size_t update_compiles_ = 0;
	/// The terms of type tau, as written, whose compiled specifications
	/// the run plays: the run's own term (make_interpreter) and each
	/// committed update compiled from an expression, with the prefix of
	/// the hidden streams of that compilation (`w_ps` for the run's own,
	/// `w_psup<n>_` for an update). A `this` value and the printed
	/// specification take such a term in place of the clauses that read
	/// its hidden streams (this_as_written).
	std::vector<std::pair<std::string, htref>> written_terms_;
	/// The step each term of written_terms_ took effect at, by prefix (the
	/// run's own: 0): its literals' fixed steps and time constraints are
	/// read from there, as those of a literal update are.
	std::map<std::string, int_t> written_term_steps_;
	/// By prefix, why a term of written_terms_ no longer stands for the
	/// clauses that read its hidden streams: a revision combined them
	/// with other clauses inside one statement, fixed the first value
	/// of the path a complement predicts, or changed a clause of the term
	/// that reads nothing hidden (update()).
	std::map<std::string, std::string> written_term_unwritable_;
	/// By prefix, the clauses of a term of written_terms_ that read no
	/// hidden stream, as the specification the run first played with the
	/// term held them (the run's own: those of the specification it
	/// started with). this_as_written shows the term whole, so each must
	/// stay a clause of the specification while it reads the term's
	/// hidden streams; update() checks it at every later revision.
	std::map<std::string, std::vector<htref>> written_term_clauses_;
	/// The candidates the run plays with the values of the hidden choices
	/// of the last revision put in, each with its written form
	/// (update_plan::played_choices); with_choices_written reads them back.
	/// A later revision reads those values as every constant the run
	/// chose, so its candidates hold them: they are then bound.
	std::vector<std::pair<htref, htref>> choices_written_;
	/// Why the hidden choices of the last revision cannot be read back as
	/// written in the specification the run plays (empty when they can).
	std::string choices_unwritable_;
	/// Order of the output streams in output_partition.
	static bool stream_comp(tref s1, tref s2) {
		return tau::subtree_less(s1, s2);
	};
	/// Groups the output streams that share a spec part.
	union_find_with_sets<decltype(stream_comp), node> output_partition{
		stream_comp };
	/// A part whose first build took the run side of far fixed steps
	/// (build_far_run): its walk, the clause and warm-up it was built from
	/// (for the step-by-step build that takes its place, demote_far_parts_),
	/// the renames keep_flags_apart made of its flags, the streams it
	/// names, its last fixed position and the options it was built under.
	struct far_entry {
		std::shared_ptr<const far_run<node>> run;
		htref clause;
		int_t w = 0;
		std::map<std::string, std::string> renames;
		std::set<std::string> streams;
		bool reads_input = false;
		int_t P = 0;
		uint64_t options = 0;
	};
	/// The parts built on the run side, by their single alternative (the
	/// tree, held by ubt_ctn). A part is in it only while that tree is in
	/// ubt_ctn, unchanged since step 0 of the run.
	using far_registry = std::unordered_map<tref,
		std::shared_ptr<const far_entry>>;
	far_registry far_runs_;
	/// The parts a revision made of rules that give one output its value
	/// (plan_by_rules_), by their single continuation (the tree, held by
	/// ubt_ctn): the always body the rules stand for. A step looks up the
	/// newest rule that speaks (rules_at_step_) in place of that body.
	using rules_registry = std::unordered_map<tref,
		std::shared_ptr<const output_rules<node>>>;
	rules_registry rule_parts_;
	/// The parts a revision made of updates that leave their outputs a choice
	/// (plan_by_rules_), by their single continuation: the always body the
	/// updates stand for (output_choices::body). A step goes through the updates
	/// (choices_at_step_) in place of that body.
	using choices_registry = std::unordered_map<tref,
		std::shared_ptr<const output_choices<node>>>;
	choices_registry choice_parts_;
	/// How many updates the run has taken, those that asked nothing new included
	/// (output_rule::said_at).
	int_t updates_taken_ = 0;
	/// Rules and choices that a program keeps for good together, which takes a
	/// look at later steps: a part of several outputs, played by its
	/// continuation. A later update that changes one of them finds here which
	/// of them is the newer one.
	struct kept_together {
		std::vector<output_rules<node>> rules;
		std::vector<output_choices<node>> choices;
	};
	using kept_registry = std::unordered_map<tref,
		std::shared_ptr<const kept_together>>;
	kept_registry kept_parts_;
	/// The statements given so far, those of the first specification included,
	/// for preview(); null until the first update. Shared by the copies of a run,
	/// and replaced as a whole by an update.
	std::shared_ptr<const std::vector<given_statement<node>>> given_;
	/// Set when the step-by-step build of a registered part failed: the run
	/// stops there, every later step returns it. With far_timed_out_ the
	/// failure is a bitvector time budget that ran out in that build.
	std::optional<report> demote_failure_;
	bool far_timed_out_ = false;
	/// The values of the registered parts' streams up to their last fixed
	/// position, as memory held them when the initial segment ended (the
	/// switch of calculate_initial_spec): the fold of a part taken back
	/// after it reads them.
	assignment<node> far_fold_memory_;
	/// The step the last safety revision took effect at (update), or -1
	/// when the specification runs from step 0, after a reset, and when a
	/// data game revised it. The parts it built are asked from this step on
	/// (part_at_, README pointwise revision details).
	int_t revision_start_ = -1;
	/// The oldest step the first steps of the parts revisions built read:
	/// memory keeps the steps from it on until formula_time_point.
	int_t revision_reads_from_ = 0;
	/// How a part is asked at its first steps.
	struct part_steps {
		/// the first step its continuations are asked at as they are
		int_t whole_from = 0;
		/// whether a safety revision built it: its first steps are asked
		/// by revised_step_
		bool revised = false;
		/// the step its statements start at where the text does not say so
		/// (asked_from_step). A part asked at each step alone has the start
		/// in its continuation, and is asked at the steps before as well.
		int_t starts = 0;
	};
	/// Per part of ubt_ctn, set by update(); cleared by reset() and by a
	/// revision the data game plays.
	std::vector<part_steps> part_steps_;
	/// How old what a part asks is (output_rule::said_at).
	struct part_age {
		/// the number of the update that made the part, 0 for the first
		/// specification
		int_t said_at = 0;
		/// what later updates said again in the same words, each with the
		/// number of the last one: the clause of a rule, or clauses of a
		/// choice
		std::vector<std::pair<htrefs, int_t>> said_again = {};
	};
	/// Per part of ubt_ctn, set by update(); none before the first one. A part
	/// made of rules or choices (rule_parts_, choice_parts_, kept_parts_) has
	/// the numbers in them.
	std::vector<part_age> part_ages_;
	/// The continuations of ubt_ctn that play an alternative the transform
	/// refuted, one that holds for some inputs only, by its always body
	/// (compute_part_continuations), each with the disjunction of the
	/// continuations after it it is conjoined with (nullptr for none). The
	/// first steps after a revision ask such a body at each step
	/// (revised_step_).
	/// It describes ubt_ctn and goes with it: update() sets both from the
	/// plan, reset() keeps both, or builds the parts anew and clears it.
	std::unordered_map<tref, tref> body_played_;
	/// The continuations of ubt_ctn of the first build that are asked at
	/// each step alone, from step 0 on (own_step_body). It goes with
	/// ubt_ctn: update() keeps those it keeps, reset() keeps all, or builds
	/// the parts anew.
	std::unordered_set<tref> own_step_ctns_;
	/// The rules of the run as they were written, once an update changed
	/// it: those said last first (pwr_written_rules::said_at), those of the
	/// first specification last. A rule goes with the last
	/// alternative that holds it, where an update replaces a part as a
	/// whole. A part that rules or choices play (rule_parts_, choice_parts_)
	/// has none here. Empty before the first update, and for a run the data
	/// game plays.
	std::vector<pwr_written_rules> written_rules_;
	/// What written_rules_ ask of a step before the last step they read
	/// (pwr_rules_asked_later), and per part of ubt_ctn which of them.
	struct later_rules {
		pwr_later_rules all;
		std::vector<std::vector<size_t>> of_part;
		/// Per part, the names of its outputs.
		std::vector<std::set<std::string>> outputs;
		/// The rules of one text that speak of a part, and the place of the
		/// text in written_rules_.
		struct text {
			size_t age;
			std::vector<htref> rules;
		};
		/// Per part, the texts that speak of it, the newest first, where a
		/// step goes by their age (texts_by_age_); none elsewhere.
		std::vector<std::vector<text>> texts;
	};
	/// Made by the first step after a change of written_rules_ or ubt_ctn;
	/// nullptr until then.
	std::shared_ptr<const later_rules> later_rules_;
	/// Highest fixed position (o[3]) the spec reads.
	int_t highest_initial_pos = 0;
	/// The last of the first steps of a spec with time constraints: as many
	/// steps after the last change of one as it looks back, one at least. Such a
	/// step without input is no sign that the run is idle. 0 without a time
	/// constraint, for a spec that plays a goal, and past unasked_steps.
	int_t first_steps_until_ = 0;
	/// Largest backward shift (o[t-k]) the spec reads.
	int_t lookback = 0;
	/// The least value of @c lookback. It is the look back of the text, set
	/// where the executable forms read less far back and the run would start
	/// too early (written_start), otherwise 0. An update that changes the run
	/// sets it to 0, also for a reset that follows.
	int_t least_lookback = 0;
	/// Inputs the spec names at a fixed time position, by name and time.
	std::set<std::pair<std::string, int_t>> fixed_inputs_;
	/// Input streams a quote that can reach u reads before the step an
	/// update takes effect at (`{ ... i2[-1] ... }:tau`): read at every
	/// step, so that the history holds what such an update reads.
	std::set<std::string> quoted_inputs_;
	/// The uninterpreted constants the run has chosen and their values,
	/// as the solver keyed them: by get_executable_spec for a part, or
	/// before the first step from the values the game is won for
	/// (make_interpreter, ltl_constants_condition).
	std::vector<std::pair<htref, htref>> constants_;
	/// The names of the uninterpreted constants in the order they first
	/// occur in the text of the specification and of its updates: the
	/// order the chosen values are printed in, whatever order the solver
	/// or a partition of the specification gives them.
	std::vector<std::string> constant_order_;
	/// Per part of original_spec, the step its goals count from (0 when
	/// missing); set by update() and reset().
	std::vector<int_t> part_goal_start_;
	/// An always body of the specification as it was written.
	struct written_rule {
		htref body;
		/// The outputs a later revision gave other rules: its conjuncts
		/// about them no longer run.
		std::set<std::string> replaced = {};
	};
	/// The rules of the running specification as written, its definitions
	/// applied, for a revision rule by rule. original_spec holds the normal
	/// form, which says the same and can define one output by another
	/// one than the author did: `o1 = i2 && o2 = i2` is kept as
	/// `o1 = o2 && o2 = i2`, and `o1 = 0 && o2 = (o2[t-1] | o1)` as
	/// `o1 = 0 && o2 = o2[t-1]`. An output none of them speaks of has no
	/// written rule.
	std::vector<written_rule> rules_written_;
	/// Per stream an update brought, or brought back, the first step the run
	/// has it at; set by update() and reset().
	std::map<std::string, int_t> stream_since_;
};

/// @brief Where a run is: what every step changes.
template <NodeType node>
struct run_step {
	/// Set when a step stops at the end of an input, which is how a run
	/// ends. A step that stops on a value it rejected leaves it unset.
	bool input_ended = false;
	/// The stream that had no more values then, empty where input_ended is
	/// unset.
	std::string ended_stream;
	/// The stream whose value the last read() could not take, empty after
	/// a read that took every value or ended the input. A driver tells by
	/// it whether a failed step can ask the value again (a console) or not
	/// (a file), whatever names the step's diagnostics carry.
	std::string failed_read_stream;
	/// What became of the update the last step, update() or can_extend() was
	/// given. update() and can_extend() leave `reason` unset for an update
	/// no candidate plays; the api, which can decide why, sets it.
	update_result last_update;
	/// A value of type tau a step read on an input stream whose text names
	/// a stream: an update rule, also when its value is 0.
	struct offered_rule {
		std::string stream;
		int_t step;
		htref value;
	};
	/// What keep_older_ found at the last two steps, by its two formulas:
	/// a step that brings the inputs of the step before asks nothing again.
	struct choice_answers {
		using by_question = std::map<std::pair<tref, tref>,
			std::array<htref, 3>>;
		int_t step = -1;
		by_question now, before;
	} choice_answers_;
	/// The rules offered at the steps the specification still reads.
	std::vector<offered_rule> offered_rules;
	/// Every such input of the run so far, by the formula the run read
	/// (with its values in), with the main formula of its text as written:
	/// an update, at the step it arrives or later, takes the order of its
	/// values from its own text (plan_update, input_texts_of). Kept for
	/// the whole run, each pair once.
	std::vector<std::pair<htref, htref>> run_input_texts_;
	/// Committed stream values (inputs read and outputs chosen), keyed by
	/// io var at a time point; pruned to what a future step can read.
	assignment<node> memory;
	/// The values committed at the steps the run keeps
	/// (revision_history_steps): the run a revision reads
	/// (record_history, read_history).
	run_history<node> history_;
	/// The values of the past operators of the running specification at
	/// the last step they were carried to, per operator and the step its
	/// part started at (carry_past_operators); the handle keeps the
	/// operator.
	std::map<std::pair<tref, int_t>, std::pair<htref, carried_past>>
		past_carry_;
	/// The next step to execute.
	int_t time_point = 0;
	/// Time point the running formula is phrased at (time_point + lookback).
	int_t formula_time_point = 0;
	/// Last step whose "Execution step" line was logged; -1 for none.
	int_t announced_step_ = -1;
	/// The `output-prefer` entries (`stream=value`) a step dropped because
	/// their value names a point the run cannot read (named_point_value),
	/// each warned about once in the run.
	std::vector<std::string> dropped_preferences_;
	// Freshness ledger for step()'s warm-up direct-decode fallback;
	// ledger_commit_witness pins every value committed to it.
	fresh_element_ledger ledger_;
	/// The output map returned by the previous step(); pinned through the
	/// next sweep so a host may still read it while feeding the next step
	/// (IN-M1, see step()'s lifetime note).
	assignment<node> last_outputs_;
	/// Per part, the index (into the part's alternatives) step() executed
	/// last; empty until the first step and after every update (IN-M2).
	std::vector<size_t> chosen_alt_;
	/// A top-level `sometimes` statement of the running spec and the step
	/// its obligation counts from: the start of the run, or the step of
	/// the revision that last rebuilt its part. A witness is a step from
	/// there on; it can read the steps played before.
	struct goal_record {
		htref goal;
		int_t start = 0;
		/// The body held at a step since `start`.
		bool met = false;
		/// The body at a step where it read a value not yet played (a
		/// fixed later step): time constraints evaluated, the memory of
		/// that step put in. Decided by the later steps.
		std::vector<htref> waiting;
	};
	/// One record per running goal and start (running_goals); a
	/// revision drops the met ones from the spec it revises. Cleared by
	/// reset().
	std::vector<goal_record> goal_records_;
};

/// @brief What a run computes from the rest and keeps so as not to compute it
/// again. Dropped, it is computed again at the next step.
template <NodeType node>
struct run_computed {
	/// Per spec part, the alternatives' continuations at the current step.
	std::vector<trefs> step_spec;
	/// Per spec part of step_spec, in the warm-up: the report of the first
	/// alternative whose continuation could not be normalized at this
	/// step. The part keeps only the alternatives before it; when none of
	/// them solves, whether the part solves is undecided (this report), not
	/// refuted. Empty, or nullopt for a part, when nothing was cut.
	std::vector<std::optional<report>> step_spec_cut_;
	/// True once step_spec no longer changes with the time point.
	bool final_system = false;
	/// Time point step_spec was last (re)computed for; -1 means stale.
	int_t step_spec_time_point_ = -1;
	/// bintree<node>::M() after the last gc sweep.
	size_t m_at_last_gc = 0;
	/// Memo for update_to_time_point, valid for a single time point:
	/// identical formulas (duplicate alternatives, repeated
	/// get_ubt_ctn_at calls in one step) are rewritten once. Cleared when
	/// t changes and before gc -- it is a pure cache whose raw trefs are
	/// deliberately NOT walked by collect_live_refs.
	std::unordered_map<tref, tref> tp_rewrite_memo_;
	int_t tp_rewrite_memo_t_ = std::numeric_limits<int_t>::min();
};

/// @brief What one call of a run leaves for the next part of the same call. Between
/// two calls it holds nothing a later one reads.
template <NodeType node>
struct run_call {
	/// Whether work on the run is under way that is taken back unless it is
	/// done whole (interpreter::whole_or_nothing).
	bool unfinished_ = false;
	/// The inputs of the current step whose value was built from their text
	/// (input_definitions_at_the_values), each with its main as written.
	std::vector<std::pair<htref, htref>> inputs_from_text_;
	/// Each tau-typed input of this step that names an uninterpreted
	/// constant, as read() built it, with the main formula of its text as
	/// written (no construction hook run). Cleared with inputs_from_text_,
	/// after step() has moved it to run_input_texts_.
	std::vector<std::pair<htref, htref>> inputs_texts_;
	/// The tau inputs of the current step as read and as written.
	std::vector<std::pair<htref, htref>> inputs_as_written_;
	/// The hidden streams update_specification registered in ctx for the
	/// update it returned last, pending_update_, until update() commits
	/// that update; dropped otherwise
	/// (drop_pending_hidden_streams).
	std::vector<std::string> pending_hidden_;
	htref pending_update_;
	/// The value of u that pending_update_ was compiled from, as written,
	/// and the prefix of the names of its hidden streams.
	htref pending_term_;
	std::string pending_prefix_;
	/// The notes of the attempt under way (far_attempt_) of questions on
	/// a registered part's formula, or on a step spec that holds one
	/// (far_only_notes): kept with the attempt, never put back after its
	/// redo.
	report far_only_notes_;
	/// Set by the attempt under way (far_attempt_) when it fails before it
	/// reads any registered part, so its error is the one the step-by-step
	/// executables give (a step past the last time point, an input whose
	/// constants cannot be read): the attempt is kept, not redone.
	bool far_head_error_ = false;
	/// Whether an attempt (far_attempt_) is under way.
	bool far_attempting_ = false;
};

/// @brief The streams a run reads and writes, by io variable: objects outside the run,
/// shared with whoever gave them.
template <NodeType node>
struct run_streams {
	/// The input streams, per io var.
	input_streams<node>     inputs;
	/// The output streams, per io var.
	output_streams<node>    outputs;
	/// Per io var, the file stream id its current stream object was opened
	/// from (entries exist for file-backed streams only). Lets
	/// `rebuild_inputs`/`rebuild_outputs` keep a file stream's object --
	/// and with it its read position / already-written content -- across
	/// the rebuilds `interpreter::update` performs after an accepted
	/// update, instead of reopening (inputs) or truncating (outputs) the
	/// file.
	subtree_map<node, size_t> input_stream_sources;
	subtree_map<node, size_t> output_stream_sources;
};

/**
 * @brief Step-by-step interpreter for a normalized Tau specification.
 *
 * Manages an I/O context, solves the specification at each time point, and
 * reads/writes streams. Construct via `make_interpreter` rather than directly.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct interpreter : live_registry<interpreter<node>>, private run_fixed<node>,
	private run_revision<node>, private run_step<node>,
	private run_computed<node>, private run_call<node>,
	private run_streams<node>
{
	using tau = tree<node>;
	using tt = tau::traverser;
	friend struct api<node>;
	friend struct checkpoint<node>;

	// The data is in the groups above. A template does not look into a base
	// that depends on its parameter, so each member is named here.
	using run_fixed<node>::resets;
	using run_fixed<node>::resets_at_build;
	using run_fixed<node>::announce_no_output;
	using run_fixed<node>::sweeps_near_memory_limit;
	using run_fixed<node>::live_probe_atoms;
	using run_fixed<node>::registered_definitions;
	using run_fixed<node>::origin_;
	using run_fixed<node>::since_aux_anchor_;
	using run_fixed<node>::written_spec_;
	using run_revision<node>::committed_approval_hash;
	using run_revision<node>::ubt_ctn;
	using run_revision<node>::original_spec;
	using run_revision<node>::ctx;
	using run_revision<node>::cached_solution;
	using run_revision<node>::cached_solution_stale_;
	using run_revision<node>::strategy_start_;
	using run_step<node>::input_ended;
	using run_step<node>::ended_stream;
	using run_step<node>::failed_read_stream;
	using run_step<node>::last_update;
	using typename run_step<node>::offered_rule;
	using run_step<node>::offered_rules;
	using run_step<node>::run_input_texts_;
	using run_step<node>::memory;
	using run_step<node>::history_;
	using run_step<node>::past_carry_;
	using run_step<node>::time_point;
	using run_step<node>::choice_answers_;
	using run_call<node>::inputs_from_text_;
	using run_call<node>::inputs_texts_;
	using run_call<node>::inputs_as_written_;
	using run_streams<node>::inputs;
	using run_streams<node>::outputs;
private:
	using run_fixed<node>::bool_carrier_;
	using run_fixed<node>::text_constants_;
	using run_revision<node>::spec_revision_;
	using run_revision<node>::update_compiles_;
	using run_revision<node>::written_terms_;
	using run_revision<node>::written_term_steps_;
	using run_revision<node>::written_term_unwritable_;
	using run_revision<node>::written_term_clauses_;
	using run_revision<node>::choices_written_;
	using run_revision<node>::choices_unwritable_;
	using run_revision<node>::stream_comp;
	using run_revision<node>::output_partition;
	using typename run_revision<node>::far_entry;
	using typename run_revision<node>::far_registry;
	using run_revision<node>::far_runs_;
	using typename run_revision<node>::rules_registry;
	using run_revision<node>::rule_parts_;
	using run_revision<node>::choice_parts_;
	using run_revision<node>::updates_taken_;
	using run_revision<node>::kept_parts_;
	using typename run_revision<node>::kept_together;
	using typename run_revision<node>::kept_registry;
	using run_revision<node>::given_;
	using typename run_revision<node>::choices_registry;
	using run_revision<node>::demote_failure_;
	using run_revision<node>::far_timed_out_;
	using run_revision<node>::far_fold_memory_;
	using run_revision<node>::revision_start_;
	using run_revision<node>::revision_reads_from_;
	using typename run_revision<node>::part_steps;
	using run_revision<node>::part_steps_;
	using typename run_revision<node>::part_age;
	using run_revision<node>::part_ages_;
	using run_revision<node>::body_played_;
	using run_revision<node>::own_step_ctns_;
	using run_revision<node>::written_rules_;
	using run_revision<node>::later_rules_;
	using run_revision<node>::highest_initial_pos;
	using run_revision<node>::first_steps_until_;
	using run_revision<node>::lookback;
	using run_revision<node>::least_lookback;
	using run_revision<node>::fixed_inputs_;
	using run_revision<node>::quoted_inputs_;
	using run_revision<node>::constants_;
	using run_revision<node>::constant_order_;
	using run_revision<node>::part_goal_start_;
	using run_revision<node>::rules_written_;
	using typename run_revision<node>::written_rule;
	using run_revision<node>::stream_since_;
	using run_step<node>::formula_time_point;
	using run_step<node>::announced_step_;
	using run_step<node>::dropped_preferences_;
	using run_step<node>::ledger_;
	using run_step<node>::last_outputs_;
	using run_step<node>::chosen_alt_;
	using typename run_step<node>::goal_record;
	using run_step<node>::goal_records_;
	using run_computed<node>::step_spec;
	using run_computed<node>::step_spec_cut_;
	using run_computed<node>::final_system;
	using run_computed<node>::step_spec_time_point_;
	using run_computed<node>::m_at_last_gc;
	using run_computed<node>::tp_rewrite_memo_;
	using run_computed<node>::tp_rewrite_memo_t_;
	using run_call<node>::unfinished_;
	using run_call<node>::pending_hidden_;
	using run_call<node>::pending_update_;
	using run_call<node>::pending_term_;
	using run_call<node>::pending_prefix_;
	using run_call<node>::far_only_notes_;
	using run_call<node>::far_head_error_;
	using run_call<node>::far_attempting_;
	using run_streams<node>::input_stream_sources;
	using run_streams<node>::output_stream_sources;
public:

	/**
	 * @brief Runtime size guard for updated specifications.
	 *
	 * When nonzero, update() logs a WARNING whenever the stored
	 * specification exceeds this many printed characters. 0 disables the
	 * check (the default). Set via the option `spec-size-warn`
	 * (`--spec-size-warn`, `set spec-size-warn`, `TAU_SPEC_SIZE_WARN`) or
	 * `api::set_spec_size_warn`; a runtime parameter by policy, never a
	 * header constant.
	 */
	static inline size_t spec_size_warn_threshold = 0;

	/**
	 * @brief The played steps a run keeps for its revisions.
	 *
	 * After each step the run keeps the values of its last
	 * `revision_history_steps` steps (record_history) and drops the
	 * older ones, so its memory stays bounded on a long run. An update's
	 * negative position that reads an older step reads a value the run
	 * does not have, and no update is performed; nor is one that can
	 * depend on an older step it looks back to (missing_in_update_at),
	 * but for a value the running specification keeps in memory. The past
	 * operators of
	 * the running specification are carried forward step by step
	 * (carry_past_operators), so a revision reads them without the
	 * dropped steps; a past operator a revision reads otherwise (one of
	 * the update) reads a dropped step as unknown, and no update is
	 * performed when the value it reads depends on it (read_history).
	 * 0 keeps every step.
	 * 32 by default. Set via the option `revision-history-steps`
	 * (`--revision-history-steps`, `set revision-history-steps`,
	 * `TAU_REVISION_HISTORY_STEPS`) or `api::set_revision_history_steps`.
	 */
	static inline size_t revision_history_steps = 32;

	/**
	 * @brief Whether a revision keeps the rules of a specification one by one.
	 *
	 * The rules that share outputs give way to an update together, at a step
	 * where they have no solution with it. With this option, a part that
	 * defines its outputs one after the other, `o2` from `o1` and the steps
	 * before, is revised rule by rule (revise_rule_by_rule): the update takes
	 * the place of the rules of the outputs it speaks of, where they have no
	 * solution with it, and every other rule holds at every step. A part or
	 * an update of another form is revised as without the option.
	 * It goes before revision_by_rules: an update is then never kept as a
	 * rule beside the ones it revises.
	 * OFF by default. Set via the option `revision-by-rule`
	 * (`--revision-by-rule`, `set revision-by-rule on`,
	 * `TAU_REVISION_BY_RULE`) or `api::set_revision_by_rule`.
	 */
	static inline bool revision_by_rule = false;

	/**
	 * @brief Whether an update made of rules that give outputs their values
	 * revises such rules by keeping them, the newest that speaks first
	 * (plan_by_rules_). The programs are those of the revision operator;
	 * off, that operator writes them out.
	 * Set via the option `revision-by-rules` (`--revision-by-rules`,
	 * `set revision-by-rules`, `TAU_REVISION_BY_RULES`).
	 */
	static inline bool revision_by_rules = true;

	/**
	 * @brief Definitional propagation before a step's paths are enumerated.
	 *
	 * The step formula keeps the clauses of its conditionals, and a guard
	 * reading a value the same step's definitions determine is not folded
	 * by the syntactic simplification, so `expression_paths` enumerates one
	 * path per open guard -- 2^k for k of them -- and each is normalized
	 * and solved until the first satisfiable one (GitHub #126). When on,
	 * the step normalizes the formula once, substitutes every top-level
	 * `o = c` with c a constant and repeats until no new constant appears,
	 * carrying the values into the solution; an identity on the solution
	 * set. On by default; disabled via the option
	 * `step-definitional-propagation` (`--step-definitional-propagation=false`,
	 * `set step-definitional-propagation off`,
	 * `TAU_STEP_DEFINITIONAL_PROPAGATION`) or
	 * `api::set_step_definitional_propagation`.
	 */
	static inline bool definitional_propagation = true;

	/**
	 * @brief Adaptive tree-node gc trigger knobs.
	 *
	 * A sweep fires when bintree<node>::M() has both crossed the
	 * gc_min_size floor AND grown by at least gc_growth_factor since the
	 * last sweep. gc_growth_factor <= 0 turns this trigger off; a store
	 * near the memory limit still sweeps (unless sweeps_near_memory_limit
	 * is off). Self-tunes across
	 * workloads — fast-growing M triggers frequent sweeps at small peak;
	 * slow-growing M sweeps rarely. Runtime parameters (defaults kept at
	 * the tuned 256 / 1.5), public like the two limits above so the REPL
	 * `get` printers can read them back: set via
	 * `--gc-min-size`/`--gc-growth-factor`, REPL `gc-min-size`/`gc-growth-factor`,
	 * or `api::set_gc_min_size`/`api::set_gc_growth_factor`. A floor of 0
	 * leaves the growth factor as the only trigger. A store near the
	 * memory limit sweeps regardless of both
	 * (tree_store_near_memory_limit).
	 */
	static inline size_t gc_min_size = 256;
	/// Growth of bintree<node>::M() since the last sweep that triggers the
	/// next one (default 1.5); <= 0 disables the growth-triggered sweeps
	/// (see gc_min_size).
	static inline double gc_growth_factor = 1.5;

	/**
	 * @brief Work on a run that is done whole or not at all.
	 *
	 * Opened before the first change. When it ends without keep(), by an
	 * error or by an exception such as a limit or a cancellation, the run is
	 * put back: its state, its strategy's place, and which streams it has.
	 * What the streams took in or gave out stays, and a stream gives a step
	 * that is taken again the value it gave it before.
	 *
	 * What failed work says of itself stays as well: the refusal of its
	 * update (last_update), the input it stopped at (input_ended, ended_stream,
	 * failed_read_stream), the step it announced, and the failure of a build
	 * that would fail again (demote_failure_).
	 *
	 * One opened while another is open does nothing: the outer one decides
	 * for all of the work. With @p apart it stands for its own part of that
	 * work, which is taken back alone while the rest goes on
	 * (work_on_update).
	 */
	struct whole_or_nothing {
		explicit whole_or_nothing(interpreter& run, bool apart = false);
		whole_or_nothing(const whole_or_nothing&) = delete;
		whole_or_nothing& operator=(const whole_or_nothing&) = delete;
		~whole_or_nothing();
		/// The work is done, and what comes after it takes nothing back.
		void keep() { kept = true; }
		/// @p r, whose work is kept when it has a value.
		template <typename R> R keep_with(R&& r) {
			if (r.has_value()) keep();
			return std::move(r);
		}
	private:
		interpreter& run;
		/// whether another one is open around it
		const bool inside;
		bool kept = false;
		/// The state to put back; none inside another one, unless apart.
		std::optional<interpreter> before{};
		std::shared_ptr<step_provider<node>> provider{};
		std::function<void()> put_strategy_back{};
		// What grows with the length of a run is not copied: what the work
		// adds to it is dropped again.
		fresh_element_ledger::extent ledger_reach{};
		bool keeps_every_step = false;
	};

	/**
	 * @brief Construct with the given components (prefer `make_interpreter`).
	 * @param ubt_ctn Per spec part, the ordered unbounded continuation
	 *        formulas of its alternatives (parallel to @p original_spec).
	 * @param original_spec Specification partition; per part an ordered
	 *        list of alternative formulas plus its representative.
	 * @param output_partition Union-find structure over output stream groups.
	 * @param memory Current memory (variable-to-value map).
	 * @param ctx I/O context for reading/writing streams.
	 */
	interpreter(std::vector<htrefs>& ubt_ctn, auto& original_spec,
		auto& output_partition,
		assignment<node>& memory, const io_context<node>& ctx);

	/// @brief A copy of the run at the step it is at, with a provider of its
	/// own (step_provider::clone). The two share their stream objects:
	/// detached() gives a copy that has none of them.
	interpreter(const interpreter& other);
	interpreter(interpreter&&) = default;
	interpreter& operator=(interpreter&&) = default;

	/**
	 * @brief A copy of the run that touches nothing outside the process.
	 *
	 * It opens no file and no console, now or when an update gives it a new
	 * stream: such an input has no values and such an output keeps nothing,
	 * so its inputs come from the values given to a step and its outputs are
	 * read from what the step returns. A stream named in @p input_remaps or
	 * @p output_remaps is that stream instead.
	 * @return The copy, or an error when a stream given for it cannot be
	 * opened.
	 */
	result<interpreter> detached(const input_streams_remap& input_remaps = {},
		const output_streams_remap& output_remaps = {}) const;

	/**
	 * @brief This run at the step of @p state, a copy of it or of one of its
	 * copies, to assign to it.
	 *
	 * Everything but the streams is that of @p state. A stream that this run
	 * has stays the object it is; one it no longer has is taken from
	 * @p state, unless that is detached, and is opened anew otherwise, as an
	 * update opens it. What was written stays written.
	 * @return The run, or an error when @p state is of another run or a
	 * stream cannot be opened.
	 */
	result<interpreter> back_at(const interpreter& state) const;

	/**
	 * @brief Build an interpreter from a Tau specification.
	 *
	 * Classifies the io vars against @p ctx, normalizes the spec (or, for game operators, synthesizes a strategy
	 * and encodes it as a safety formula), partitions it by output streams
	 * and opens its streams.
	 * @param spec Tau formula as parsed, or a term of type tau (the set of
	 * programs it denotes, played as its compiled specification, whose
	 * hidden streams are never printed and whose universe inputs the run
	 * feeds itself: register_compiled_streams); must not be null.
	 * @param ctx I/O context.
	 * @return Initialized interpreter, or an error when @p spec is null, a
	 * term of type tau does not compile, it does not normalize, it is unsat or
	 * unrealizable, its realizability cannot be decided, or a stream cannot
	 * be typed or opened.
	 */
	static result<interpreter> make_interpreter(tref spec,
		const io_context<node>& ctx);

	/**
	 * @brief Build a table-driven interpreter with no spec-derived state.
	 *
	 * Bypasses `make_interpreter`'s normalizer/safety-encoding/partitioning
	 * pipeline: constructs directly with empty spec-side state and takes
	 * @p lookback / @p highest_initial_pos as given (they would otherwise be
	 * derived from `ubt_ctn`, which is empty here). The C++ program
	 * `tau compile` emits runs its strategy through this.
	 * @param ctx I/O context; also the source of the input/output streams.
	 * @param provider Solution source `step()` will consult each step.
	 * @param lookback Baked lookback (max relative shift across the table's atoms).
	 * @param highest_initial_pos Baked highest initial position.
	 * @param live_probe_atoms Atoms (input guards + witness templates) the
	 *        table strategy may consult, e.g. `table_step_provider::
	 *        live_probe_atoms()`; seeds `live_probe_atoms` so step()'s
	 *        input filter can tell which declared inputs a given step
	 *        actually needs, the same way the general solve path uses
	 *        `ubt_ctn` (left empty here -- see the member's doc comment).
	 * @param constants The uninterpreted constants of the specification with
	 *        the values the strategy was made for, in the order the
	 *        specification names them: an input that names one is read at
	 *        its value.
	 * @return Initialized interpreter, or a report error if a stream in
	 *         @p ctx could not be opened.
	 */
	static result<interpreter> make_table_interpreter(
		const io_context<node>& ctx,
		std::shared_ptr<step_provider<node>> provider,
		int_t lookback, int_t highest_initial_pos = 0,
		const trefs& live_probe_atoms = {},
		const std::vector<std::pair<tref, tref>>& constants = {});

	/// The outputs of a step, and whether the step read an input (the
	/// caller then continues without prompting).
	using step_result = std::pair<std::optional<assignment<node>>, bool>;

	/**
	 * @brief Execute one time step, reading its inputs from the input streams.
	 *
	 * Only the inputs the step provider or the spec's lookback needs are read.
	 * @return As step(const assignment<node>&); an `invalid_state` error when
	 * an input stream has ended or a value could not be read or parsed.
	 */
	result<step_result> step();

	/**
	 * @brief Execute one time step with the given input @p values.
	 * @param values Input variable assignments for this step; stored in
	 *        `memory`.
	 * @return The step's outputs (always present on success) and whether
	 * @p values was non-empty; an `unsat` error when a spec part or the step
	 * provider finds no solution. Advances the time point on success and
	 * may run the tree-node gc (see gc_min_size). A failed step leaves the
	 * memory as it was, so a step at the same time point may follow. The
	 * report of a completed step keeps the paths and probes it rejected,
	 * but no print shows their messages: they go to the debug log
	 * (hide_rejected_candidates).
	 *
	 * Lifetime of the returned map (IN-M1): its nodes are owned by the
	 * tree store and kept alive by the interpreter until the SECOND
	 * following step() call -- the sweep at the start of step N+1 pins
	 * step N's map, the sweep at the start of step N+2 does not. A host
	 * that needs a step's outputs for longer must serialize them (or copy
	 * the trees into its own htref-held storage) before then.
	 */
	result<step_result> step(const assignment<node>& values);

	/// @brief Keep @p value, read on the input @p stream at step @p step
	/// from the text @p line, as an offered rule when it is one.
	void record_offered_rule(const std::string& stream, int_t step,
		const std::string& line, tref value);

	/// @brief The value of a rule that was offered and that the update
	/// stream u could have carried at the step just taken; nullptr when
	/// there is none. Read when u is 0 there.
	tref rule_not_carried() const;

	/**
	 * @brief Apply a pointwise revision to the running specification.
	 *
	 * Both the running spec and @p update must be normalized before calling.
	 * @param update Normalized update formula.
	 * @return The verdict: true iff the update was accepted and committed;
	 *         false leaves the interpreter exactly as it was (spec,
	 *         streams, memory). The report carries the rejection reason;
	 *         no value means a code::type_error (the update gives a
	 *         stream or a constant of the run another type) or a broken
	 *         internal invariant.
	 */
	result<bool> update(tref update);

	/**
	 * @brief The one specification update() revises with for @p value, the
	 * value of type tau the update stream u carries.
	 *
	 * A literal `{ S }:tau` is S (unpack_tau_constant). An expression over
	 * literals, a union or a complement among them (`{A}:tau | {B}:tau`,
	 * `{A}:tau'`), is no one formula of its literals (the formula
	 * disjunction is another set): it is compiled into one specification
	 * (compile_program_set) over the inputs of the running specification,
	 * whose programs are those of the value. The selector of a union and
	 * the membership bit of a literal of a symmetric difference, constant
	 * streams there, become hidden uninterpreted constants here
	 * (is_hidden_choice_constant_name): `<:s> = 0 -> A`, `<:s> != 0 -> B`.
	 * The revision chooses each once, when it is planned, from the values
	 * its game is won for, the candidates in their order of preference
	 * (the one keeping the running specification first), before any input
	 * of the update's first step: a program of the union is in one
	 * operand whatever its inputs. A complement keeps the hidden
	 * predictions of the input path that breaks the literal; its guard
	 * reads the steps of the update's clock only (`[t = j]`, `[t > j]`),
	 * and the first value of the path, which the compilation reads from
	 * the prediction before step 0, where an update's stream has no value,
	 * is a hidden choice constant `<:_w_psup<n>_<k>_d_<x>>` chosen as the
	 * selector is (is_hidden_prediction_constant_name): the programs of the
	 * update are exactly those that break the literal on some input path
	 * from the update's first step on. The hidden
	 * streams get names no other compilation of the run has (a number per
	 * call, update_compiles_); they are registered in the run's context
	 * and the global one, never printed (is_excluded_output), the universe
	 * inputs fed by the run (universe_input_stream), and dropped again when
	 * update() does not commit this update (drop_pending_hidden_streams).
	 * An intersection of literals is a literal already (`&` is the
	 * conjunction there).
	 * @param value The committed value of u, possibly wrapped.
	 * @return The specification, nullptr when @p value is no tau value,
	 * or the error of an expression that does not compile.
	 */
	result<tref> update_specification(tref value);

	/// @brief @p value, a value of u, with each read of a step before the
	/// update (`o1[-1]`) in a literal of its union or complement at the value
	/// the run played there.
	/// @return The value, or nullptr with a warning when the run does not
	/// have one of them: the update is refused (update_refusal::history).
	result<tref> with_steps_before(tref value);

	/**
	 * @brief The next step that reads an input, if it is one of the @p within steps
	 * to come; nullopt when none of them does.
	 *
	 * A step that reads none has one outcome, so a copy of the run that reads and
	 * writes nothing (detached) takes these steps ahead of it. Where the run may
	 * update itself, or a step fails, the answer is the step to come: the run
	 * finds out by itself. A limit that ends the search ends it without an answer.
	 */
	std::optional<int_t> next_read(int_t within) const;

	/// Whether an input of the run is typed, on the console or at a prompt: only
	/// then is a line that answers no question the value of a later read.
	bool reads_typed() const;

	/**
	 * @brief Where the run stopped at a step that has no row in an input file,
	 * the sentence that names the file and the step and says which row a step
	 * reads; empty where it did not stop there.
	 */
	std::string file_without_row() const;

	/**
	 * @brief The interactive stepping loop run() drives after construction.
	 *
	 * Steps until the spec is exhausted, input ends, the user quits, or
	 * @p steps steps have executed (0 = unlimited); applies `u`-stream
	 * pointwise revisions between steps. Public so a table-mode caller
	 * (make_table_interpreter) reuses the same prompting/reading/writing.
	 *
	 * A step producing no output (an input stream was asked for and given
	 * an empty line) always ends the loop immediately, for every caller,
	 * regardless of @p steps or @p quit_on_idle.
	 *
	 * When @p steps == 0 and a step needed no input (auto_continue is
	 * false), the loop is idle: with @p quit_on_idle false (the default)
	 * it logs a prompt and waits on stdin for ENTER (continue) or q/quit
	 * (stop); any other line is kept as the value of the next read. It
	 * invokes @p idle_hook(true) before and @p idle_hook(false) after the
	 * wait so a caller (e.g. a measuring wrapper) can pause and resume its
	 * own timing around the human wait; with @p quit_on_idle true it stops
	 * immediately instead of prompting.
	 *
	 * @param quit_on_idle Stop instead of prompting when idle (steps == 0
	 *   and no input was needed this step).
	 * @param idle_hook Optional callback invoked with true when the loop
	 *   starts waiting on stdin and with false when the wait ends.
	 * @param steps Number of steps to run; 0 runs until input ends or the
	 *   user quits.
	 * @param step_report Optional callback that takes the report of each
	 *   step that went through, the writing of its outputs and an update
	 *   it made included (an update refused, say, is a warning there),
	 *   once the step is done. Without one, the warnings of the step print
	 *   at the step on stderr and the rest of its report is dropped, so a
	 *   run of any length keeps no report per step.
	 * @return true on a clean stop, including a user- or input-driven one;
	 *   no value, with the error in the report, when a step fails for a
	 *   reason other than awaiting input, an output fails to write, or an
	 *   update breaks an invariant; the report of that step is then in the
	 *   report returned.
	 */
	result<bool> run_loop(const size_t steps = 0, bool quit_on_idle = false,
		const std::function<void(bool)>& idle_hook = {},
		const std::function<void(report&&)>& step_report = {});

	// ── Inspection / introspection ───────────────────────────────────────

	/// @brief The current running spec as a tau-syntax string.
	///
	/// Reflects whatever the interpreter holds in `original_spec` after any
	/// pointwise-revision updates, with the value the run played at each
	/// fixed step it names (with_played_values): a fixed step the run has
	/// played is no longer open. A run the data game plays reports the spec
	/// of its strategy (the conjunction of the parts' specs for a
	/// compositional run), and `T.` when there is none.
	///
	/// IN-M2: a part with several revision alternatives is executed by
	/// step() as its FIRST solvable alternative, not as their disjunction.
	/// Once a step has run, this reports the alternatives that step chose;
	/// before the first step (or after an update, until the next step) it
	/// reports the disjunction, which over-approximates.
	std::string current_spec() const;

	/// @brief True once a pointwise-revision update has been committed after
	/// the Mealy strategy in `cached_solution` was synthesised.
	///
	/// The automaton then no longer describes the running spec, and the
	/// strategy introspection below (visualise_mealy_dot, determinise,
	/// boundary_traces) reports nothing rather than a stale machine.
	bool strategy_stale() const { return cached_solution_stale_; }

	/// @brief Reset the interpreter back to time t=0.
	///
	/// Clears `memory`, `time_point`, `formula_time_point` and the step
	/// state, resets the step provider, recomputes lookback and re-seeds the
	/// S auxiliary anchors (see seed_since_aux_bits). The spec
	/// (`original_spec`, `ubt_ctn`, `cached_solution`, IO streams) is
	/// preserved -- only the execution snapshot is reset.
	/// A revised game solved as a safety formula at step zero uses the
	/// corresponding executable partition and anchors on restart.
	/// @return The result of preparing and seeding the execution state.
	result<void> reset();

	/// @brief Pre-populate `memory` with the strong-past anchors of the
	/// Since/Trigger auxiliaries (LA-N3).
	///
	/// Sets the Boolean carrier's false (bool_carrier_type) for every
	/// S/T auxiliary `o__ltl_s<k>__`
	/// in `since_aux_anchor_`, at t = formula_time_point - 1 -- the anchor
	/// S(-1) = false (equivalently T(-1) = true) that the compile-away pass
	/// cannot state in the formula without a cross-BA-type or negative-time
	/// shape (see compile_since_trigger_rec). Without it the first enforced
	/// step's `φ ∧ prev` arm lets the strategy claim a Since through phantom
	/// memory. Called by make_interpreter and by reset(); no-op when the
	/// list is empty or lookback is 0.
	/// @return An error when an anchor's io var cannot be built.
	result<void> seed_since_aux_bits();

	/// @brief Opaque identifier for the current Mealy state (or interpreter
	/// snapshot if the spec has no Mealy strategy).
	///
	/// Two states with the same identifier are equivalent for value-function
	/// lookup and audit-log purposes. A step provider that plays a strategy
	/// reports its own state. Otherwise, when `cached_solution` holds a
	/// multi-state strategy, this is the state whose code the binary state
	/// bits `o__ltl_ms<i>__` (bit i of the code, mealy_state_bits) hold in
	/// `memory` at the last committed step (the automaton's initial state
	/// before the first step or when a bit has no value there). For
	/// single-state Mealy or pure-safety specs it is 0.
	/// @return The state; an error when a bit's value cannot be decided or
	/// the bits name no state.
	result<size_t> current_state() const;

	/// @brief Whether pointwise-revising the running spec by @p psi would
	/// commit, without changing the interpreter.
	///
	/// Runs the same plan_update() as update(), so can_extend(psi) is true
	/// exactly when update(psi) would commit; plan_update() itself
	/// routes a run of the data game's strategy to plan_data_game_update(),
	/// for both. The one side
	/// effect both share is that unknown console streams named by @p psi get
	/// registered in the io_context during stream collection. A file
	/// output that @p psi names is opened, and so emptied, only when
	/// update(psi) commits: the dry run leaves the file as it was, also
	/// for a remapped file writer (interpreter_options::output_remaps);
	/// another remapped stream is rebuilt as before. Non-const because the dry run copies the output_partition
	/// union-find.
	/// @param psi Normalized update formula; null is trivially accepted.
	/// @return The verdict; the report carries the rejection reason, and
	/// no value means a type error or a broken invariant, as in update().
	result<bool> can_extend(tref psi);

	/// @brief Makes a run that has taken no step one that has played the values
	/// @p played, and takes step @p next as its next one.
	/// @param played Values by the variable of a stream at a fixed step before
	/// @p next. A step can lack values.
	void begin_after(const assignment<node>& played, int_t next);

	/// @brief What update(@p psi) would do, and which statements given so far
	/// would lose steps by it, without changing the interpreter (can_extend()).
	///
	/// A statement is one the first specification or an update gave. It loses a
	/// step where a run can break it after the update, and cannot today. As in the
	/// comparison of an update with the running rules, a step is asked after every
	/// past, also one this run does not reach. So the answer depends on what the
	/// specification says, and not on how its parts are kept.
	/// @param psi Normalized update formula; null is trivially accepted.
	/// @return The answer; no value where can_extend() has none, or where a
	/// question could not be decided.
	result<update_preview<node>> preview(tref psi);

	/// @brief Enumerate output assignments admissible at the current step
	/// without advancing time.
	///
	/// Blocking-clause enumeration over `solve()`:
	///   1. solve(step_spec) → assignment s_1; record.
	///   2. block_1 = ∨_i ((s_1[var_i] ⊕ var_i) ≠ 0); conjunct.
	///   3. solve(step_spec ∧ block_1) → s_2; record.
	///   4. ... loop until UNSAT or max_results.
	///
	/// For Mealy-synthesised specs, the strategy is already encoded into
	/// `step_spec` via `o__ltl_ms<i>__` aux bits (encode_mealy_as_safety),
	/// so a single uniform path covers both safety and Mealy cases. The
	/// returned assignments drop the outputs `is_excluded_output` names
	/// (auxiliary state bits and internal outputs).
	///
	/// IN-M2: for a part with several revision alternatives the constraint
	/// is the FIRST alternative that is solvable under the current memory
	/// -- the one step() would execute -- not the disjunction of all of
	/// them (which admitted outputs step() never emits).
	///
	/// Non-const because it may compute step_spec lazily
	/// (`calculate_initial_spec()`).
	/// @param max_results Maximum number of assignments to return.
	/// @return The admissible assignments. The report carries every solve()
	/// call's diagnostics; an error means the solver failed, not that the
	/// admissibility set is exhausted.
	result<std::vector<assignment<node>>>
	admissible_outputs(size_t max_results = 1024);

	/// @brief Read-only observability of an accumulator: a spec output
	/// stream holding state the strategy updates.
	///
	/// Looks up `name` (then `acc_<name>`) in `memory` at the most recent
	/// committed time step and formats its value via `serialize_constant`.
	/// @param name Name of the output stream, with or without `acc_`.
	/// @return The serialised value, or empty if no entry of that name is
	/// found; an error when entries match but none serialises.
	result<std::string> accumulator_state(const std::string& name) const;

	/// @brief The uninterpreted constants the run has chosen, each with its
	/// value: chosen once, before the first step, when the run was built
	/// (README "Variables and uninterpreted constants"). Substituted in a
	/// formula, they give it as the run reads it.
	assignment<node> chosen_constants() const;

	/// @brief The value of an input as the run reads it: each
	/// uninterpreted constant it names, inside its `{ }` blocks too, at
	/// the value the run chose.
	result<tref> read_input_constants(tref value);

	/// @brief The names of the constants of the run: those its text reads
	/// and those it has a value for.
	std::vector<std::string> held_constant_names() const;

	/// @brief @p fm, an input of type tau or an update, with each comparison
	/// of values in it that has no stream and reads a constant the run does
	/// not hold written as the condition it places on that constant,
	/// however the values are joined (`&`, `|`, `'`, `^`), compared (`=`,
	/// `<=`, `!=`) or quantified, and in the values inside @p fm too. The
	/// name has one value in the whole of an input or an update, so this
	/// is asked before a step or a revision reads @p fm: there each
	/// comparison would be decided with a value of the name of its own.
	/// @p fm itself when no value in it reads such a constant; an error
	/// when a condition cannot be given.
	result<tref> with_conditions_on_constants(tref fm) const;

	/// @brief The value the run has chosen for @p point, the uninterpreted
	/// constant a named point is (`<:c>` of a point type, named_point_of):
	/// what an input or an `output-prefer` value that names the point
	/// reads. It chooses nothing. An error when the run has the name with
	/// another type (type_error), when the specification reads the name
	/// and the run has no value for it (unsupported_operation), or when
	/// the run has no constant of that name (invalid_argument).
	result<tref> named_point_value(tref point) const;

	/// @brief Whether the run can read the tau-typed input whose text as
	/// written is @p as_written (local definitions and main formula): a
	/// code::type_error naming the constant and both types when it names
	/// a constant the run has chosen with another type, and an error when
	/// it names one the specification reads that the run has no value for.
	/// read() refuses such an input and asks for another; the run goes on.
	result<bool> check_input_constants(tref as_written) const;

	/// @brief Whether @p typed gives each stream of the run the type the
	/// run gives it: a code::type_error naming the first stream it types
	/// otherwise and both types, where @p where names @p typed. With
	/// @p only, the streams of those names alone are checked.
	result<bool> check_stream_types(tref typed, std::string_view where,
		const std::set<std::string>* only = nullptr) const;

	/// @brief check_stream_types on the streams the tau-typed input
	/// @p line of a stream of type @p type annotates. A stream it names
	/// without a type is the run's stream of that name, of the run's
	/// type (one namespace of streams; the reading of the value gives it
	/// that type, parse_tau). read() refuses an input it fails and asks
	/// for another; the run goes on.
	result<bool> check_input_stream_types(const std::string& line,
		size_t type) const;

	/// @brief Whether a read of an update whose step 0 is the step @p start
	/// falls on a step that does not exist: one before step 0 of the run,
	/// one before the run had the stream, or, with @p dropped, one the run no
	/// longer keeps (revision_history_steps); without
	/// update_lookback_reads_run any `x[t-k]` before @p start.
	step_missing missing_in_update_at(int_t start, bool dropped = true) const;

	/// @brief Whether `x[t-k]` in an update reads the steps the run played
	/// before the update. When false only a fixed step `x[-k]` reads them.
	/// test_repl-revision_pointwise.cmake holds the expectations for both
	/// values, chosen by `_update_lookback_reads_run` there: change the two
	/// together.
	static constexpr bool update_lookback_reads_run = true;

	/// @brief missing_in_update_at(@p start) for @p text, a value of the
	/// input @p var, when the stream u takes that value at the step it is
	/// read at; empty for any other text, and for one without a `*`.
	step_missing missing_in_update_from(tref var, const std::string& text,
		int_t start) const;

	/// @brief The tau-typed input @p c, read from the text @p line, with
	/// the definitions the interpreter was built with
	/// (registered_definitions) that it calls applied, typed with its
	/// calls, as api::update applies them to a revision; @p c when it
	/// calls none of them. Applied before the closure check
	/// (has_open_tau_fm_in_constant), which reads the definitions
	/// registered now, and with which a call typed by the input's default
	/// types matches no untyped head (api::get_definition).
	result<typename node::constant_with_type> input_with_definitions(
		const std::string& line, typename node::constant_with_type c) const;

	/// @brief The value of the tau-typed input whose text as written is
	/// @p as_written, when a local definition of it, a `{ }` block of it
	/// or a definition of the session it calls reads a constant the run
	/// has chosen: the text with the values in it, in its blocks too, and
	/// its definitions and those of the session applied, their bodies at
	/// the values. The value parsed from the line keeps its definitions
	/// apart from its main formula, where no reader of the value finds
	/// the constant, decides its blocks with the constant free, and calls
	/// the definitions of the session only when the step applies them.
	/// nullptr when none reads one, when the input reads a constant the
	/// run has no value for, or when the text does not build.
	tref input_definitions_at_the_values(tref as_written, size_t type) const;

	/// @brief The text as written of an input of the current step that is
	/// false as the run reads it (its constants at the run's values) and
	/// names a stream as written; nullptr when there is none.
	tref input_false_at_the_values() const;
	/// The texts as written of the inputs @p fm came from
	/// (run_input_texts_): the one the run read as @p fm, else those that
	/// name an uninterpreted constant @p fm reads, in the order they came.
	/// Read for the order of values only, never for streams.
	trefs input_texts_of(tref fm) const;

	/// @brief The input @p fm came from as written, before the run's values
	/// of its constants were put in it (read_input_constants); nullptr
	/// when @p fm is no such input of the current step.
	tref input_as_written(tref fm) const;

	/// @brief Choose a value for @p var, an uninterpreted constant an input
	/// names before the run has chosen it, and keep it. This case is not
	/// decided yet; the value is 0 of its type, as for a constant
	/// a specification leaves free. The one place that choice is made.
	result<bool> choose_constant_at_first_sight(tref var);

	/// @brief Give @p c, a constant an input names, its type's default when
	/// the run's text names it (text_constants_) and the run has no value
	/// of that name: construction folded it away before the run was set
	/// up, so no part of the specification reads it, and setup gives such
	/// a constant that default. Typed as the text types it. Whether it was
	/// given a value now.
	result<bool> value_text_constant(tref c);

	/// @brief Whether the data game's strategy chooses this run's outputs.
	/// Its Mealy view, when it has one, is then `cached_solution`.
	bool plays_data_game() const;

	/// @brief The last step before which the run asks nobody whether to go
	/// on: the last fixed step of the specification it plays, or the last of
	/// the first steps of its time constraints.
	int_t last_unasked_step() const {
		return std::max(highest_initial_pos, first_steps_until_); }

	/// @brief Return `true` if @p var is an internal output a host never
	/// sees: an auxiliary LTL state bit, a program-set stream, a clause warm-up or
	/// an `_e`/`_f` output. Input variables are never excluded.
	static bool is_excluded_output(tref var);

	/// @brief Return `true` if write() puts the output keyed by @p key on
	/// an output stream. It skips an excluded output, also one keyed by its
	/// complement, and an unregistered output named with a leading `_`. A
	/// key that is no io variable counts as written: write() reports it.
	bool is_written_output(tref key) const;

	// ── Mealy-strategy introspection (cached_solution-dependent) ─────────
	//
	// All four methods below return meaningful results only when the spec
	// needed Mealy synthesis (general LTL with future operators) and the
	// strategy is not stale (strategy_stale). Otherwise they return empty /
	// no-op equivalents that document the absence of a strategy.

	/// @brief The cached Mealy strategy as a Graphviz DOT graph, for an
	/// operator audit; "" when no current strategy was synthesised.
	std::string visualise_mealy_dot() const;

	/// @brief The cached deterministic Mealy strategy automaton produced by
	/// ltlsynt at synthesis time (already deterministic by construction).
	/// @return The automaton, or an empty one (num_states == 0) when no
	/// current strategy was synthesised.
	hoa_automaton determinise() const;

	/// @brief Extract up to @p n "boundary" traces: simple paths from the
	/// initial Mealy state, longest first.
	///
	/// This approximates "extremal behaviour" (longest delay before
	/// eventually fires, minimum sequence between until antecedent and
	/// consequent) by returning the longest distinct paths through the
	/// strategy graph. Every prefix of a path is a path too; ties are
	/// ordered lexicographically by state.
	///
	/// The longest simple paths of a graph are NP-hard to find: the search
	/// skips every path that cannot be longer than the n kept, and polls
	/// the time and memory limits of the command it runs in.
	/// @param n Maximum number of traces; <= 0 returns none.
	/// @param max_length Maximum number of states per trace; <= 0 returns none.
	/// @return Sequences of state indices (length ≥ 1, starting at
	/// initial_state); empty when no current strategy was synthesised.
	std::vector<std::vector<size_t>>
	boundary_traces(int n, int max_length = 100) const;

	/// @brief Record an operator's approval hash of the committed Mealy
	/// strategy in `committed_approval_hash`.
	///
	/// Policy checks can read it and refuse or fork a later revision or
	/// re-synthesis. The caller owns the hash's structure; this method only
	/// stores the string.
	/// @param approval_hash The approval hash to store.
	void commit_realiser(const std::string& approval_hash);

	/**
	 * @brief Insert every raw tref reachable from this interpreter into @p keep.
	 *
	 * This is the walk-collect half of the gc strategy: every container
	 * that holds raw trefs (`memory`, `step_spec`, `inputs`/`outputs`
	 * keys, `output_partition`) must contribute here so that
	 * `bintree<node>::gc(keep)` does not free live nodes. htref-held
	 * state (`ubt_ctn`, `original_spec`, `ctx`) needs no walk.
	 * @param keep Set of tree nodes to preserve across gc.
	 */
	void collect_live_refs(std::unordered_set<tref>& keep) const;

	/// @brief Make every output stream that @p written names, and that the
	/// normalized specification @p normalized no longer names at all, an
	/// output of the run. Normalization drops a constraint that holds for
	/// every value (`o1[t] <= 1` of a bv[1] o1), and with it the stream; the
	/// user wrote the stream, so it gets a value at every step, chosen as
	/// for any other output its clause leaves free (zero_default_outputs).
	/// A stream @p normalized still names, in any clause, keeps what
	/// make_interpreter chose for it; a written stream without a type
	/// (neither its own nor a declared one) is left alone. A stream is an
	/// output by its declaration in the context of the run, and by its name
	/// only when it has none: `o5 := in console` is an input.
	/// @param written The specification as written (no hooks applied).
	/// @param normalized The specification the interpreter was made from.
	/// @return true; the report names a stream that cannot be opened.
	result<bool> keep_written_outputs(tref written, tref normalized);
	/// @brief Keeps the always statements of @p applied, the specification
	/// of the run with its definitions applied and not normalized, as its
	/// rules as written (rules_written_).
	void keep_written_rules(tref applied);

private:
	/// Prepare the execution state of one safety clause at step zero.
	/// The caller owns the streams. A rejected clause lets the caller try
	/// the next one. A failure to initialize a selected strategy does not.
	static result<interpreter> prepare_safety_clause(tref clause,
		const io_context<node>& ctx,
		std::vector<std::pair<htref, htref>> constants,
		const std::optional<ltl_aba_solution<node>>& solution,
		const std::vector<std::string>& anchors, bool& rejected);

	/// @brief Give the refusal of an update plan_update turned down its
	/// reason, where its @p rep tells it.
	void note_refusal(const report& rep);

	/// Takes the hidden streams of an update that was compiled and not
	/// committed out of ctx again.
	void drop_pending_hidden_streams();
	/// @p fm with each candidate of choices_written_ in it as written:
	/// the hidden choices of the last revision as constants again.
	tref with_choices_written(tref fm) const;
	/// this_as_written: the value, or nullptr with @p why set to the
	/// reason there is no exact written form (nullptr with @p why empty:
	/// @p fm cannot be packed). The reason names nothing hidden.
	tref written_form(tref fm, std::string& why) const;
	/// The text of spec_as_shown(@p fm), or of why it has none: what the
	/// "Updated specification" line and current_spec() print when @p fm
	/// reads something hidden.
	std::string shown_spec_text(tref fm) const;
public:
	/// @p fm, a specification the run plays, as `this` shows it and the
	/// printed specification of a compiled value of type tau: the hidden
	/// choices of the last revision as constants again
	/// (with_choices_written), the values the run played at its fixed
	/// steps (with_played_values), re-wrapped in always, then
	/// this_as_written. The one path for all of them, so `this` and the
	/// printed specification agree. nullptr with @p why set when there is
	/// no exact written form (see written_form).
	tref spec_as_shown(tref fm, std::string& why) const;
	/// Whether the running specification, the hidden choices of the last
	/// revision as constants again, reads a hidden stream or a hidden
	/// choice constant of a compiled union or complement: then it is
	/// printed only as current_spec() prints it (spec_as_shown).
	bool spec_reads_hidden() const;
	/// @brief Whether a part of the specification is kept as choices: its
	/// text is then the one of current_spec().
	bool spec_has_choices() const { return !choice_parts_.empty(); }
	/// @p fm, a specification the run plays (with_choices_written applied
	/// first), as a value of type tau that names nothing hidden: the set
	/// of programs it admits, its hidden streams projected away.
	/// - A hidden choice bit (a union's selector, a membership) is a choice
	///   of the program, not of the specification: the value is the union
	///   over its values 0 and 1 (the only ones its clauses tell apart) of
	///   @p fm with the value put in.
	/// - With none and no hidden stream: @p fm packed as a constant.
	/// - Otherwise `{ V }:tau & T1 & ...`: V the clauses (top-level
	///   conjuncts, and the conjuncts of an always body) that read no
	///   hidden stream and no hidden prediction constant, each Tk a term of
	///   written_terms_ whose hidden streams @p fm reads, as written, its
	///   fixed steps and time constraints moved to the step it took effect
	///   at. The clauses that read Tk's hidden streams are its compiled
	///   clauses, and Tk's clauses that read nothing hidden are still
	///   clauses of @p fm (update() checks both at every revision): the
	///   programs of those clauses, the hidden outputs projected away,
	///   are Tk's, so the value is exact.
	/// An error, naming the reason, when no exact written form is known:
	/// a revision combined a term's clauses with others inside one
	/// statement, fixed the first value of the path a complement
	/// predicts or changed a clause of a term (written_term_unwritable_,
	/// choices_unwritable_), or a clause reads hidden streams of no
	/// written term or of two. The reason names no hidden stream or
	/// constant. nullptr when @p fm cannot be packed.
	result<tref> this_as_written(tref fm) const;
private:
	/// The copy of @p run that whole_or_nothing puts back: its state without
	/// what the run was built with and without its provider.
	struct for_putting_back {};
	interpreter(const interpreter& run, for_putting_back);

	/// Solution source step() consults; set by make_interpreter/make_table_interpreter.
	/// The one data member outside the groups: a copy of the run has a clone
	/// of it.
	std::shared_ptr<step_provider<node>> provider_;
	/// @brief The step the goals of part @p i of original_spec count
	/// from (part_goal_start_, 0 when missing).
	int_t part_goal_start(size_t i) const;
	/// @brief The step the goals of a part with the continuations
	/// @p ctn count from: those of the running part with the same
	/// continuations, which plays on; else time_point, the step a
	/// rebuilt part starts at.
	int_t part_goal_start_of(const htrefs& ctn) const;
	/// @brief How part @p i is asked at its first steps: from
	/// formula_time_point on, by no revision, when part_steps_ has none.
	part_steps part_steps_of(size_t i) const;
	/// @brief The running part with the continuations @p ctn, if any.
	std::optional<size_t> running_part_of(const htrefs& ctn) const;
	/// @brief The first step the continuations @p ctn, built from
	/// time_point for an update that looks back @p warm_up steps, are asked
	/// at: the end of the deepest lookback of both.
	int_t whole_from_of(const htrefs& ctn, int_t warm_up) const;
	/// @brief The top-level `sometimes` statements of the running spec, those
	/// a top-level disjunction offers too, each with the step it counts from: the data game's specs when the
	/// run plays one, else the parts of original_spec.
	std::vector<std::pair<tref, int_t>> running_goals() const;
	/// @brief Keep the records of the running goals only, adding a fresh
	/// record for a goal or start not seen before.
	void sync_goal_records();
	/// @brief Record which goals step @p completed_time_point meets:
	/// a waiting body decided by the values now in memory, or the body
	/// at this step. Called at the end of step(), before the memory of
	/// that step can be pruned.
	void record_fulfilled_goals(int_t completed_time_point);
	/// @brief Whether the goal @p st counting from @p start is met.
	bool goal_fulfilled(tref st, int_t start) const;
	/// The statements given so far once @p update is applied (preview()):
	/// @p changes says whether it changes the specification, and @p term is the
	/// term of type tau it was compiled from, if any.
	std::vector<given_statement<node>> given_after_(tref update, bool changes,
		const htref& term);
	/// @brief @p alt without its top-level `sometimes` statements that
	/// are met, counting from @p start, and without the disjunctions one
	/// of whose `sometimes` statements is.
	tref drop_fulfilled_goals(tref alt, int_t start) const;
	/// @brief Run bintree<node>::gc(keep) if the trigger condition is met.
	/// @param pin Optional caller-held map whose nodes must survive the
	/// sweep (collect_live_refs cannot see locals).
	void maybe_gc(const assignment<node>* pin = nullptr);

	/// Shared memory pre-population for auxiliary state bits (the Mealy
	/// state bits and the LA-N3 inner-S anchors): for each (name → bit)
	/// entry whose `name[t-1]` lookback occurs in `ubt_ctn`, emplace
	/// memory[name[t = formula_time_point - 1]] := the Boolean carrier's
	/// true (bit 1) or false (bit 0). No-op when `formula_time_point` is 0
	/// (no lookback, nothing to seed) or @p bits is empty.
	result<void> seed_aux_lookback_bits(const std::map<std::string, int>& bits);

	/// @brief Everything update() needs to commit, computed without
	/// mutating the interpreter.
	struct update_plan {
		std::vector<htrefs> ubt_ctn;
		/// The registered parts (far_runs_) the plan keeps as they
		/// were, by their tree; empty for a plan that rebuilds them.
		std::unordered_set<tref> kept_far;
		std::vector<std::pair<htrefs, htref>> spec;
		union_find_with_sets<decltype(stream_comp), node> partition;
		input_streams<node>  inputs;
		output_streams<node> outputs;
		subtree_map<node, size_t> input_sources;
		subtree_map<node, size_t> output_sources;
		std::string spec_str;
		// Set by a revision of a run of the data game's strategy: the
		// provider playing the strategy for the revised spec and its
		// Mealy view.
		std::shared_ptr<step_provider<node>> provider;
		std::optional<ltl_aba_solution<node>> solution;
		// The constants chosen once the update is applied: those the
		// run had chosen, and the ones the update brought.
		std::vector<std::pair<htref, htref>> constants;
		/// The io context with the streams the candidate registers;
		/// update() makes it the interpreter's.
		std::optional<io_context<node>> ctx;
		/// A candidate that brought hidden choice constants
		/// (is_hidden_choice_constant_name): as played, their values put
		/// in, and as written, them left as constants (this_as_written).
		htref played_choices, written_choices;
		/// The update as the data game's revision read it (prepared at
		/// the step it takes effect at), before any value was put in.
		htref prepared_update;
		/// The step a Mealy machine with state, which a revision
		/// started as a safety formula, starts at in its initial state
		/// (0 for any other plan); update() keeps it in strategy_start_.
		int_t strategy_start = 0;
		/// Set by a safety plan that keeps every part of the running
		/// specification as it was and adds none: an update the
		/// specification already implies. The run then goes on as it
		/// did, with no restart of its lookback (update()).
		bool keeps_run = false;
		/// The lookback of the always statements of the update clause the
		/// plan took: the executable forms of the parts it built are asked
		/// no earlier than that many steps after the revision.
		int_t warm_up = 0;
		/// The values of the steps before the revision that the first
		/// steps of the parts the plan built read and memory does not
		/// hold (values_before_). update() puts them in memory.
		std::vector<std::pair<htref, htref>> values_before;
		/// The continuations of ubt_ctn the plan built that play an
		/// alternative by its always body, each with the continuations
		/// after it it is conjoined with (body_played_).
		std::unordered_map<tref, tref> body_played;
		/// A part of the running specification the plan revised, as it
		/// was, and the update clause it is revised by.
		struct revised_part {
			htrefs before;
			htref by;
			/// Whether the clause alone took the place of the part.
			bool replaced = false;
			/// Whether a step of the revision can play the clause alone
			/// where the part would have played.
			bool can_give_way = true;
			/// Whether the outputs the clause leaves open keep to the rules
			/// that give way as far as they can: none is free then.
			bool keeps_the_rest = false;
			/// Set when the part was revised rule by rule: the rules that
			/// give way, each alone.
			std::optional<std::vector<rules_given_way>> by_rule = {};
		};
		/// What the lines about the cost of the update are read from
		/// (update_cost_text).
		std::vector<revised_part> revised;
		/// Whether the plan was made part by part: `revised` then holds
		/// every part that did not stay as it was.
		bool by_parts = false;
		/// The parts of ubt_ctn the plan made of rules (rule_parts_).
		rules_registry rule_parts;
		/// The parts of ubt_ctn the plan made of choices (choice_parts_).
		choices_registry choice_parts;
		/// The ages of the parts played by their text that the plan keeps and
		/// the update says something of again, by their place in the run
		/// (renew_ages_).
		std::map<size_t, part_age> said_again;
		/// The parts of ubt_ctn whose rules a program keeps for good
		/// together (kept_parts_).
		kept_registry kept_parts;
		/// The rules of the revised run as they were written
		/// (written_rules_); empty for a plan of the data game.
		std::vector<pwr_written_rules> written_rules;
		// The union-find's move constructor is explicit, so the members
		// are direct-initialized here rather than brace-aggregated.
		update_plan(std::vector<htrefs>&& c,
			std::vector<std::pair<htrefs, htref>>&& s,
			union_find_with_sets<decltype(stream_comp), node>&& p,
			input_streams<node>&& i, output_streams<node>&& o,
			subtree_map<node, size_t>&& is,
			subtree_map<node, size_t>&& os,
			std::string&& str)
			: ubt_ctn(std::move(c)), spec(std::move(s)),
			  partition(std::move(p)), inputs(std::move(i)),
			  outputs(std::move(o)), input_sources(std::move(is)),
			  output_sources(std::move(os)), spec_str(std::move(str)) {}
	};
	/// @brief The streams of a candidate specification, opened without
	/// changing the interpreter.
	struct candidate_streams {
		input_streams<node>  inputs;
		output_streams<node> outputs;
		subtree_map<node, size_t> input_sources;
		subtree_map<node, size_t> output_sources;
		/// `ctx` with the console streams the candidate adds.
		io_context<node> ctx;
	};
	/// @brief Collect, validate and open the streams of the candidate
	/// formulas @p fms: inputs before outputs, and a new output file is
	/// refused when an input of the run or of the candidate reads it. The
	/// streams the run has stay open (keep_run_streams): every caller opens
	/// a revision. Leaves the interpreter, `ctx` included, unchanged.
	/// @return The streams, or the report of the first that fails.
	result<candidate_streams> open_candidate_streams(const trefs& fms);
	/// @brief The revision by @p update, prepared at time_point, where it and
	/// what the run holds for its outputs are rules that give outputs their
	/// values (output_rules_reader): each output keeps its rules, those of
	/// the update last, and is a part of its own. No quantifier is
	/// eliminated and no continuation is computed: such rules have an
	/// answer after every past.
	/// @param given The update as it was given, for its streams.
	/// An update that says nothing new leaves every part as it is.
	/// @return The plan, or nullopt where the revision operator has to make
	/// it: another form, a value before the update the run does not have, or a
	/// rule that reads the past of an output that is free at some step, whose
	/// choice can decide whether a rule that ran is kept.
	result<std::optional<update_plan>> plan_by_rules_(tref update,
		tref given);
	/// @brief plan_by_rules_ for the always statements of @p update that share no
	/// part with a goal of it, where they revise a choice.
	/// @param[in,out] update The update prepared at time_point; what the plan
	/// does leaves it.
	/// @return The plan, or nullopt where @p update stays as it is.
	result<std::optional<update_plan>> plan_rules_beside_goals_(tref& update,
		tref given);
	/// @brief Puts the parts that @p rules (plan_rules_beside_goals_) made in the
	/// place of the running ones that @p plan, about the rest of the same
	/// update, left as they were.
	void put_together_(update_plan&& rules, update_plan& plan);
	/// @brief The rules and the choices that the always statements @p fm, on the
	/// clock of the run, are made of.
	/// @return nullopt where they are not, and for a null @p fm.
	result<std::optional<output_rules_reader<node>>> read_rules_(tref fm)
		const;
	/// @brief Makes what @p plan keeps of the run and its update says again in
	/// the same words as new as the update (output_rule::said_at).
	/// @param said What the update asks at every step.
	result<void> renew_ages_(const output_rules_reader<node>& said,
		update_plan& plan) const;
	/// @brief The rules of the part with the continuations @p part, if a
	/// revision made it of rules.
	const output_rules<node>* rules_of_(const htrefs& part) const;
	/// @brief The updates of the part with the continuations @p part, if a
	/// revision made it of choices.
	const output_choices<node>* choices_of_(const htrefs& part) const;
	/// @brief Puts what the part with the continuations @p part asks, one made of
	/// rules or choices (kept_parts_ included), into @p said by the number of the
	/// update that said it last (output_rule::said_at): clauses of an always body.
	void said_by_(const htrefs& part, std::map<int_t, trefs>& said) const;
	/// @brief Whether a step looks up what the part with the continuations
	/// @p part asks (rules_of_, choices_of_).
	bool by_lookup_(const htrefs& part) const {
		return rules_of_(part) || choices_of_(part); }
	/// @brief The rules and choices that the part with the continuations @p part
	/// keeps together; null where a revision made no such part of it.
	const kept_together* kept_of_(const htrefs& part) const;
	/// @brief What the updates @p of leave to the outputs at step @p t: from
	/// the newest to the oldest each is kept as far as it can be. A clause that
	/// reads a step before step 0 asks nothing.
	/// @param values What the clauses read; without one of them, or with none
	/// at all, the formula for every value.
	result<tref> choices_at_step_(const output_choices<node>& of, int_t t,
		const assignment<node>* values);
	/// @brief The answers of @p newer that @p older has too, or where there are
	/// none, those that differ from one of @p older in as few of the outputs
	/// @p outs as possible. The two name no other stream.
	result<tref> keep_older_(tref newer, tref older, const trefs& outs);
	/// @brief The text of the revised specification @p fm of @p plan.
	std::string spec_text_(const update_plan& plan, tref fm) const;
	/// @brief The text of the parts @p spec, those in @p made or in
	/// choice_parts_ as definitions (output_choices::definitions), which come
	/// first. @p shown maps the formula of the others before it is printed.
	std::string text_with_choices_(
		std::vector<std::pair<htrefs, htref>> spec,
		const std::vector<htrefs>& ubt, const choices_registry& made,
		const std::function<tref(tref)>& shown) const;
	/// @brief What the newest of the rules @p of that speaks at step @p t
	/// says there; T where none speaks. A rule whose condition is not decided
	/// stays a case, and one that reads a step before step 0 asks nothing.
	/// @param values What the conditions read; none for the formula of all
	/// the rules at @p t.
	/// @param cases Takes the rules that can speak at the step, newest first,
	/// each as its condition and what it says there.
	result<tref> rules_at_step_(const output_rules<node>& of, int_t t,
		const assignment<node>* values,
		std::vector<std::pair<tref, tref>>* cases = nullptr);
	/// @brief Whether the rules @p of already give the output of @p rule its
	/// value wherever @p rule speaks, at every step from time_point on and
	/// after every past.
	result<bool> rules_ask_already_(const output_rules<node>& of,
		const output_rule<node>& rule);
	/// @brief Whether the updates @p of read the input @p v, one of step
	/// @p t, at that step or later.
	bool choices_read_input_(const output_choices<node>& of, tref v,
		int_t t) const;
	/// @brief Whether the rules @p of read the input @p v, one of step
	/// @p t, at that step or later.
	bool rules_read_input_(const output_rules<node>& of, tref v,
		int_t t) const;
	/// @brief The plan made of @p cs and the other parts of an update.
	/// @brief The rules as written that still run, with the values of the
	/// constants and of the steps the run played in place; nullptr when
	/// there are none.
	tref written_rules_fm() const;
	/// @brief Brings rules_written_ up to date with @p plan, before it is
	/// committed.
	void revise_written_rules(const update_plan& plan);
	/// @brief What the update of @p plan costs, for the lines under
	/// "Updated specification": the steps at which old rules give way to
	/// the new one, the outputs without a rule there, and the outputs whose
	/// rules hold at every step. Empty when no rule gives way. Read before
	/// the plan is committed.
	std::string update_cost_text(const update_plan& plan) const;
	update_plan make_update_plan(std::vector<htrefs>&& ubt,
		std::vector<std::pair<htrefs, htref>>&& spec,
		union_find_with_sets<decltype(stream_comp), node>&& partition,
		candidate_streams&& cs, std::string&& spec_str);
	/// @brief Dry-run the pointwise revision of the running spec by
	/// @p update: the first update clause that yields an entirely
	/// executable revised spec (with its streams resolvable) wins. An
	/// update that no clause plays (several paths, or a game operator) is
	/// handed to plan_data_game_update.
	/// @return The plan, or a structured error/warning report when no
	///         clause does.
	result<update_plan> plan_update(tref update);
	/// @p update with each stream it leaves without a type at the one the run
	/// gives it.
	result<tref> typed_in_the_run_(tref update);
	/// What the specification @p fm asks from here on as one always statement that
	/// names no fixed step, where that can be said; nullptr when it has a goal.
	tref from_here_(tref fm) const;
	/// Whether the step formula @p fm can hold at a step from here on, after some
	/// past.
	result<bool> can_hold_from_here_(tref fm) const;
	/// The statements of @p fm, a specification on the clock of the run, given at
	/// @p step.
	static std::vector<given_statement<node>> statements_of_(tref fm,
		int_t step);
	/// The statements of @p update, which takes effect at the current step.
	std::vector<given_statement<node>> statements_of_update_(tref update);
	/// The statements given so far that lose a step by @p plan (preview()).
	result<std::vector<lost_statement<node>>> lost_statements_(
		const update_plan& plan);

	/// @brief Whether the accepted @p plan changes the run: false only for
	/// an update the running specification was found to imply, which brings
	/// no stream and no constant either.
	bool plan_changes_run(const update_plan& plan) const;

	/// @brief plan_update for a run of the data game's strategy, and for a
	/// safety run whose update no clause plays: the running spec (the spec
	/// partition of a safety run) is revised by @p update as in
	/// plan_update, and the data game is solved again for the revised spec,
	/// from the values of the steps already played when its game without
	/// warm-up is won from them. A stream the run never had takes 0 there,
	/// which no comparison of the update depends on (decide_missing_reads_).
	/// The update reads the run before this step in its past operators,
	/// and a running part the run since it started (read_history); when
	/// one reads a step the run no longer keeps, no update is performed.
	/// A fixed step already played reads the value the run played there,
	/// from memory, else from the run's history; an alternative reading
	/// one that neither holds is not played, and a step older than the
	/// ones the run keeps is named.
	/// Every
	/// part reads its time constraints on the run's clock, which the game
	/// moves onto its own, counted from this step.
	/// A revision lost from those values is skipped. A revised spec the
	/// game does not decide,
	/// whose strategy another route gives as a safety formula of one
	/// state, runs as that formula with the solve provider.
	/// An uninterpreted constant the revision brings is chosen once,
	/// before its game is played, from the values that game is won for
	/// (ltl_constants_condition, choose_constant_values), and kept in the
	/// plan's constants; a game lost with the values chosen is not
	/// declared lost for other values: the update is not performed.
	result<update_plan> plan_data_game_update(tref update);

	/// @brief The update as the step at `time_point` reads it: its fixed
	/// steps and its time constraints counted from `time_point` (the step
	/// it takes effect at is its step 0) and so on the run's clock, the
	/// values in memory substituted, normalized.
	/// @param update The update.
	/// @return The prepared update; nullptr, with a warning, when the
	/// update reads a step below 0, a step older than oldest_kept_step(),
	/// or a value neither memory nor the history holds.
	result<tref> prepare_update_at_time_point(tref update);

	/// @brief The index of the first alternative of part @p part whose
	/// continuation is solvable at the current time point under the
	/// current memory -- the one step() would execute (IN-M2). An error
	/// with code unsat alone when every alternative is refuted; when a
	/// probe of an alternative gives up before one solves, an error with
	/// the code of that failure, since a later alternative is not taken
	/// in place of an undecided one. The report carries the probes tried
	/// along the way.
	result<std::optional<size_t>> first_solvable_alternative(size_t part);

	/// @brief Whether @p fm, an alternative of a part at formula_time_point,
	/// has a solution at the current time point under the current memory;
	/// nothing when a probe of it gave up. @p probes gets each path tried
	/// that did not solve, with its report.
	result<std::optional<bool>> solves_at_step_(tref fm,
		std::vector<std::pair<tref, report>>& probes);

	/// @brief The rules of later_rules_ that ask something of the outputs of
	/// part @p part, as positions in it: none for a part no update touched,
	/// whose executable form leaves an answer to every later step, none for a
	/// registered part, and none for one with the state of a strategy, which
	/// a step solves together with the others of that kind.
	result<std::span<const size_t>> rules_asked_later_(size_t part);

	/// @brief The rules of an update that share outputs (pwr_parts_of_rules),
	/// one formula per stretch of steps, as a step is asked that they go on, for
	/// each step or run of steps at which that is the same, the earlier steps
	/// first.
	///
	/// What each rule asks before its last step (pwr_rules_asked_later) does
	/// not say whether a value starts a chain that ends badly: with `o2 = o1'`
	/// and `o3 = o2'`, o1 = 1 has an o2 at the next step, and o3 two steps later
	/// has no answer where it must be 0. The executable form of the rules
	/// together says it.
	///
	/// From the last change of a time constraint on it is the executable form
	/// of the rules. Before that it is found from the end of each stretch
	/// back: `[t < 6] -> o7 = 0` with `o7 = o6'` asks for o6 = 0 up to step 4
	/// and for nothing at step 5. A step with nothing to ask is left out.
	static result<std::vector<pwr_written_rules::whole>> whole_by_step_(
		const std::vector<pwr_stretch>& stretches);

	/// @brief Puts before the rules of each update in @p later, where an
	/// older text asks something, what the step is asked so that the update
	/// goes on after it (whole_by_step_, pwr_go_on_after), where it can
	/// beside the newer ones (pwr_go_on_beside). So an older rule is not
	/// asked for at the cost of a later step of the update. A part that goes by
	/// the age of the texts is asked what the update needs by itself where that
	/// helps (pwr_later_rules::rule::where), and after all rules what it needs
	/// beside the newer ones (pwr_later_rules::rule::beside_newer).
	///
	/// Rules of an update without a common output are asked for apart, so
	/// where a newer update overrules some of them for good the others still
	/// are. And they are asked for only where they share a part of ubt_ctn
	/// with what an older text asks: no other step can be taken from them.
	/// @param later What single rules ask; gets the questions of the updates.
	/// @param parts The outputs of the parts of ubt_ctn that ask something.
	/// @param by_age The outputs of those that go through the texts one by one
	/// (texts_by_age_). There every text is asked, the first specification too: a
	/// rule that asks nothing of a later step, as `o5 = 1`, or the choice of a
	/// value that no rule names can take the step from it as well.
	result<void> ask_updates_whole_(pwr_later_rules& later,
		const std::vector<std::set<std::string>>& parts,
		const std::set<std::string>& by_age);

	/// @brief The texts of written_rules_ that speak of the outputs @p outs of
	/// part @p part, the newest first, where a step of the part goes by their
	/// age (newest_first_): a part of several alternatives without a goal, one
	/// of whose rules reads an earlier step of an output. None for another part.
	/// Without such a read the first alternative that solves is the right one
	/// (docs/design/revision.md).
	std::vector<typename run_revision<node>::later_rules::text> texts_by_age_(
		size_t part, const std::set<std::string>& outs) const;

	/// @brief The formula part @p part plays at this step, where @p chosen is
	/// that of @p alternative, the first one that has an answer.
	///
	/// Every alternative holds the newest update. Which of the others a step
	/// keeps is a question of their age and not of the order of the
	/// alternatives: the first of them can hold an old rule at the cost of a
	/// later step of a newer update. So the step goes through the texts from
	/// the newest to the oldest. It asks for each rule, and then for what the
	/// text by itself asks of the step before the last step it reads: that
	/// there are later values with which it holds (rules_asked_later_). What
	/// several texts ask of such a step together comes after all of them: it
	/// chooses among the answers the rules leave, and takes none from an older
	/// rule. What has no answer with what was kept before it, in any
	/// alternative, gives way at this step; at the next one it is asked for
	/// again. Of the alternatives that hold all that was kept the first one
	/// plays, which changes the fewest outputs.
	///
	/// A part whose steps do not go by age (texts_by_age_) plays @p chosen, with
	/// what its rules ask of later steps where that has an answer beside it.
	/// @param part The part.
	/// @param chosen The formula of @p alternative at this step.
	/// @param alternative The first alternative that has an answer; becomes the
	/// one that plays.
	/// @return The formula the step plays.
	result<tref> newest_first_(size_t part, tref chosen, size_t& alternative);

	/// What one probe of first_solvable_alternative found, kept to be
	/// replayed: the pick and the report of the probe.
	struct solvable_pick {
		size_t alt;
		report rep;
	};
	/// Per part, the pick executed_spec_fm(true) probed (nullopt for a
	/// part it did not probe, or whose probe found none).
	using solvable_picks = std::vector<std::optional<solvable_pick>>;

	/// @brief Thin wrapper over the free solution_with_max_update,
	/// supplying this interpreter's own time_point.
	/// @param spec The formula to solve.
	/// @return As the free solution_with_max_update.
	result<assignment<node>> solution_with_max_update(tref spec);

	/// @brief The running spec as step() executes it: per part its chosen
	/// alternative when known (@p use_memory picks by solvability under
	/// the current memory, else the last step's choice), the
	/// disjunction otherwise; for a run of the data game, which has no
	/// spec partition, the spec its provider keeps (the conjunction of the
	/// parts' specs for a compositional run). The report carries the
	/// per-part solvability probes. When @p picks is given, it receives
	/// the probe of each part that found an alternative.
	result<tref> executed_spec_fm(bool use_memory,
		solvable_picks* picks = nullptr);
	/// The spec restricted to the alternatives the last step chose
	/// (executed_spec_fm(false)); const, reads chosen_alt_ only.
	tref chosen_spec_fm() const;
	/// @brief @p fm with the value the run played at each of its fixed
	/// steps: one before `time_point`, or an input of `time_point` the step
	/// has read, from memory, else from history_. A `{ }` block keeps the
	/// steps it names. Each uninterpreted constant the run chose is read
	/// at its value, inside the `{ }` blocks too. The `this` stream quotes
	/// the running spec so, at every step, whether or not a revision
	/// substituted them before. A hidden choice constant
	/// (is_hidden_choice_constant_name) stays a constant: its value is
	/// the program's choice, kept for running only, and never shown or
	/// compared as part of the specification (with_choices_written,
	/// this_as_written).
	tref with_played_values(tref fm) const;

	/// @brief Drop dead and duplicate alternatives (keeping the earliest,
	/// i.e. strongest, position); every preference tier is kept. The value
	/// is always present.
	static result<htrefs> finalize_alternatives(const trefs& alts);

	/// @brief Partition @p spec by output stream representatives.
	static std::vector<std::pair<htref, htref>>
	create_spec_partition(tref spec, auto& output_partition);

	/// @brief Read input variables at the given @p time_step.
	/// @return On success, the assignment (always present) and whether
	/// the stream signalled quit. On a hard read/parse failure the
	/// result carries no value; the report says why, including any
	/// child diagnostic (e.g. from ba_constants<node>::get).
	result<std::pair<std::optional<assignment<node>>, bool>> read(
		const trefs& in_vars, int_t time_step);
	/// @brief Write output assignments to the output context.
	/// @return An error and nothing written when a bdd node table filled
	/// while the outputs were computed (`bdd_node_table_exhausted`), or
	/// when a value cannot be serialized or written.
	result<bool> write(const assignment<node>& outputs);
	/// @brief Rebuild the input stream map from @p current_inputs.
	/// The report says which stream could not be opened; interpretation
	/// should stop on a valueless result.
	result<bool> rebuild_inputs(const subtree_map<node, size_t>& current_inputs);
	/// @brief Rebuild the output stream map from @p current_outputs.
	/// The report says which stream could not be opened; interpretation
	/// should stop on a valueless result.
	result<bool> rebuild_outputs(const subtree_map<node, size_t>& current_outputs);
	/// @brief Hold the file of every output stream of @p outs that
	/// build_outputs deferred, then empty them all. When one cannot be
	/// opened, those held are released (a file holding created is
	/// removed) and the failure is reported: every file is as it was.
	/// Called before the streams are committed (construction, update()).
	result<bool> open_deferred_outputs(output_streams<node>& outs);
	/// @brief Build the input stream map for @p current_inputs into
	/// @p out_inputs/@p out_sources, reusing a stream from
	/// @p previous_inputs when @p previous_sources says the same file
	/// backs the variable. Touches no member state -- callers (including
	/// a dry run such as can_extend) decide whether to keep the result.
	/// The report says which stream could not be opened or found.
	result<bool> build_inputs(const subtree_map<node, size_t>& current_inputs,
		const input_streams<node>& previous_inputs,
		const subtree_map<node, size_t>& previous_sources,
		input_streams<node>& out_inputs,
		subtree_map<node, size_t>& out_sources) const;
	/// @brief Build the output stream map for @p current_outputs; see
	/// build_inputs for the continuity/side-effect contract.
	/// A new output file is refused when an input of the run reads it:
	/// one in input_stream_sources, or, for an update, one the
	/// candidate's own inputs read: @p candidate_inputs, the sources
	/// build_inputs gave them (a remapped file reader by its file).
	result<bool> build_outputs(const subtree_map<node, size_t>& current_outputs,
		const output_streams<node>& previous_outputs,
		const subtree_map<node, size_t>& previous_sources,
		output_streams<node>& out_outputs,
		subtree_map<node, size_t>& out_sources,
		const subtree_map<node, size_t>* candidate_inputs = nullptr) const;

	/// @brief Collect all input stream variables from @p dnf into @p current_inputs.
	/// The report names an input stream that must be typed.
	result<bool> collect_input_streams(tref dnf,
		subtree_map<node, size_t>& current_inputs);
	/// @brief Return the set of input stream variables present in @p dnf.
	result<subtree_map<node, size_t>> collect_input_streams(tref dnf);
	/// @brief Collect all output stream variables from @p dnf into @p current_outputs.
	/// The report names an output stream that must be typed.
	result<bool> collect_output_streams(tref dnf,
		subtree_map<node, size_t>& current_outputs);
	/// @brief Return the set of output stream variables present in @p dnf.
	result<subtree_map<node, size_t>> collect_output_streams(tref dnf);

	/// @brief Return the unbounded continuation formulas at time @p t,
	/// per spec part in alternative order. The report carries any
	/// alternative dropped because it did not normalize. A warm-up step
	/// reads each continuation at formula_time_point, and also at @p t
	/// where a time constraint it holds as written reads differently there
	/// (written_clock_step). An alternative whose step @p t reads a past
	/// value the run did not keep is read at formula_time_point alone.
	result<std::vector<trefs>> get_ubt_ctn_at(int_t t,
		bool* demote = nullptr);

	/// @brief The alternatives of part @p part_idx at step @p t, read at
	/// @p ut (get_ubt_ctn_at), or at the first step the part itself is asked
	/// at when that is earlier (part_steps): a part a revision kept
	/// plays on as without it. At the first steps of a part a revision
	/// built, each alternative is asked by revised_step_. @p cut gets the
	/// report of an alternative cut off. With @p demote, a registered part
	/// is asked on its window-sized formula, and a give-up there sets
	/// *demote instead of an error.
	result<trefs> part_at_(size_t part_idx, int_t t, int_t ut,
		std::optional<report>& cut, bool* demote);

	/// @brief What alternative @p j of a part a revision built from step
	/// @p start on asks at step @p t, before the first step @p ut its
	/// continuations are asked at: the continuation at @p ut and each clause
	/// of the alternative at the steps from @p t to @p ut - 1, the steps
	/// before @p t read in @p values. @p alts are the alternatives of the
	/// part, @p ctns their continuations, @p by_body those played by an
	/// always body (body_played_): one of these is asked at step @p t
	/// only. The steps after @p t are left free.
	result<tref> revised_step_(const htrefs& alts, const htrefs& ctns,
		const std::unordered_map<tref, tref>& by_body, size_t j, int_t t,
		int_t ut, int_t start, const assignment<node>& values) const;

	/// @brief The names of the streams of the run.
	std::set<std::string> stream_names_() const;

	/// @brief @p update, whose step 0 is time_point, with its reads of steps
	/// that do not exist decided (missing_in_update_at, @p dropped as there). As
	/// in a specification (start_reads_at_zero), an update that can depend on
	/// such a read is refused: no formula, and the read to name. A comparison
	/// nothing depends on at that step is left out there by a time
	/// constraint. With @p dropped, a step the run played and no longer keeps
	/// (revision_history_steps) is none that exists either, whether or not its
	/// memory still holds it.
	struct decided_reads {
		tref update = nullptr;
		tref read = nullptr;  // of the refusal; update is null then
		int_t step = 0;       // the step of the update that reads it
		bool dropped = false; // a step the run played and no longer keeps
	};
	decided_reads decide_missing_reads_(tref update,
		bool dropped = true) const;

	/// @brief Says in @p to that no update was performed since the update can
	/// depend on the step @p reads names, one that does not exist or that the
	/// run no longer keeps (decide_missing_reads_).
	void refuse_missing_read_(report& to, const decided_reads& reads);

	/// @brief The values of the steps before time_point that the always
	/// statements of @p alts read at the steps from time_point to @p ut - 1
	/// and memory does not hold: the values the run played, from its
	/// history.
	result<assignment<node>> values_before_(const htrefs& alts,
		int_t ut) const;

	/// @brief Whether the part with the alternatives @p alts and the
	/// continuations @p ctns, which a revision builds from time_point on,
	/// has a program from the values the run played (memory and @p values)
	/// on which @p update, its part of the update, holds at every step from
	/// time_point on: whether one of its alternatives that answer every
	/// input does. True for a part with none (every one of them is in
	/// @p by_body), whose alternatives hold for some inputs only. @p ut is
	/// the first step the continuations are asked at.
	result<bool> plays_from_here_(const htrefs& alts, const htrefs& ctns,
		const std::unordered_map<tref, tref>& by_body, tref update,
		int_t ut, const assignment<node>& values) const;

	/// @brief Whether @p alt, an alternative that holds the update
	/// @p update, has a program from the values the run played that keeps it
	/// at every step from time_point on, whatever the inputs. False for one
	/// that holds for some inputs only.
	/// @param aw_warm_up As in pointwise_revision.
	/// @param continuations Set to those of @p alt where the answer is yes and
	/// they can play from time_point on with no alternative after them.
	result<bool> alternative_plays_(tref alt, tref update,
		int_t aw_warm_up, htrefs* continuations = nullptr) const;

	/// @brief The registered entry of @p part in @p reg, when it has one
	/// alternative that is a key; nullptr otherwise.
	const far_entry* far_of_(const htrefs& part,
		const far_registry& reg) const;
	const far_entry* far_of_(const htrefs& part) const;

	/// @brief Whether a give-up of the run side is injected at this step
	/// (continuation_run_inject_giveup).
	bool far_injected_() const;

	/// @brief The window-sized formula of the registered part @p f at
	/// warm-up step @p t, its flags renamed as in ubt_ctn; nullptr when the
	/// walk holds no state for it.
	tref far_surrogate_(const far_entry& f, int_t t) const;
	/// Restore instances normally supplied by the walk before discarding it.
	void expand_far_parts_(std::vector<htrefs>& parts, const far_registry& which) const;

	/// @brief The step-by-step executables of the parts of @p parts that
	/// are keys of @p which, built as the first build of the run would have
	/// built them, put in their place. With @p commit (an update commit)
	/// nothing else changes, the builds note nothing and use no bitvector
	/// time of the update, and a build that fails or runs out of that time
	/// leaves every part as it is; otherwise the registry is emptied, step_spec is brought to the
	/// new trees, and a build that fails stops the run (demote_failure_).
	result<void> demote_far_parts_(std::vector<htrefs>& parts,
		const far_registry& which, bool commit);

	/// @brief Runs @p body as an attempt of the run side while parts are
	/// registered: a give-up of a registered part's formula (the body sets
	/// its flag, an error that is no refutation and not one of those
	/// far_head_error_ marks, or a bitvector time budget that ran out)
	/// undoes it, takes the step-by-step executables back
	/// (demote_far_parts_) and runs @p body again on them.
	template <typename R, typename Body>
	R far_attempt_(Body&& body);

	/// @brief calculate_initial_spec's body, with the flag of a give-up of a
	/// registered part (far_attempt_).
	result<bool> calculate_initial_spec_attempt_(bool* demote);

	/// @brief step(values)'s body, with the flag of a give-up of a
	/// registered part (far_attempt_).
	result<step_result> step_attempt_(const assignment<node>& values,
		bool* demote);

	/// @brief admissible_outputs's body, with the flag of a give-up of a
	/// registered part (far_attempt_).
	result<std::vector<assignment<node>>> admissible_outputs_attempt_(
		size_t max_results, bool* demote);

	/// @brief Compute and store the initial specification. The report
	/// carries get_ubt_ctn_at's report. The value is whether the initial
	/// spec was calculated.
	result<bool> calculate_initial_spec();

	/// @brief The input variables step @p t reads, and whether a tau-typed
	/// `this` input stream is registered.
	std::pair<trefs, bool> build_inputs_for_step(const int_t t);

	/** @brief Return `true` if a tau-typed `this` input stream is registered. */
	bool has_this_input_stream() const;

	/// @brief Update formula @p f to reflect time point @p t (memoized;
	/// see the free-function counterpart below for callers with no
	/// interpreter instance, e.g. a step_provider).
	result<tref> update_to_time_point(tref f, const int_t t);

	/// @brief Return `true` if every io var of @p io_vars at a fixed time
	/// point below the current one has a value in `memory`.
	bool is_memory_access_valid(const auto& io_vars) const;

	/// @brief Compute and store the lookback and highest initial position.
	void compute_lookback_and_initial();

	/// @brief Note the input streams that the quoted `{ ... }:tau` constants
	/// assigned to the update stream u in @p fm read at a position before the
	/// step the update takes effect at, in quoted_inputs_.
	void note_quoted_update_inputs(tref fm);

	/// @brief Evict memory entries that no future step can read.
	/// @param completed_time_point Value of `time_point` for the step
	///        that was just completed, before it was advanced.
	void prune_memory(int_t completed_time_point);

	/// @brief Keep in history_ the values memory holds for @p step, the
	/// step just completed, and drop the steps older than the last
	/// revision_history_steps, once the past operators of the running
	/// specification are carried to @p step (carry_past_operators).
	void record_history(int_t step);

	/// @brief The oldest played step a revision at `time_point` reads:
	/// the run keeps the last revision_history_steps steps, and no step it
	/// dropped before (run_history::kept_from).
	int_t oldest_kept_step() const;

	/// @brief The running parts a revision reads with the steps before it
	/// (read_history), each with the step it started at: what
	/// plan_data_game_update revises, every part of a compositional run.
	std::vector<std::pair<tref, int_t>> parts_read_by_revision();

	/// @brief Carry the value of each past operator of the running parts
	/// (parts_read_by_revision) to step @p step, from the value it
	/// carried before and the steps since, which history_ keeps
	/// (past_carry_). Only an operator with no other temporal operator
	/// than `S` and `T` inside is carried, and only while each step it
	/// reads is kept or carried: its value at a step is then true, false
	/// or unknown whatever step a revision reads it from. An operator the
	/// tree node budget kept the carry from reading keeps the carry it had
	/// while the steps kept lead on from it and from the carries of the
	/// operators inside it, which then keep theirs too, and is otherwise
	/// kept unknown for that budget (plan_budget_carry).
	void carry_past_operators(int_t step);

	/// @brief @p fm, read from the step at `time_point` on, with what the
	/// run played since step @p anchor read into its past operators
	/// (fold_run_history, from the values past_carry_ holds and the steps
	/// the run keeps), its time constraints counting from step 0;
	/// nullptr for a read beyond retained history, and, where @p fm is an
	/// update (@p update), when a past operator of it depends on a step that
	/// does not exist or that the run has no value of: the warning names the
	/// read. A failed LTL history computation returns its error instead.
	result<tref> read_history(tref fm, int_t anchor, bool update = false);

	/// @brief The executable form (unbounded continuation) of a spec clause.
	/// Solves the clause's uninterpreted constants and substitutes their
	/// model into both the clause and the result. A clause whose always
	/// body names a time constraint and reads, like the clause, no step
	/// before its own gets that body as written instead of its unbounded
	/// continuation, beside what it asks of fixed steps (clock_read_body):
	/// the flags of the continuation read one step back, which would start
	/// the run a step late. No continuation is built when a few steps
	/// decide whether the body can be kept (steps_that_decide).
	/// @param clause The clause; rewritten in place with that model.
	/// @param start_time Time point the clause starts at.
	/// @param chosen When not null, the constants chosen so far with their
	/// values: they are substituted in @p clause before it is solved, so a
	/// constant keeps the value it has, and each constant solved here is
	/// added. The caller then prints the values (print_chosen_constants);
	/// without @p chosen they are printed here.
	/// @param aw_warm_up Lookback of the always part of the clause, of the
	/// specification or of an update, that @p clause is a part of: its
	/// always statements start there (transform_to_execution).
	/// @return The executable formula; an error when @p clause is null,
	/// reduces to false, reads a negative fixed position, or its
	/// uninterpreted constants have no model.
	/// @param far When not null, the part may be built on the run side of
	/// far fixed steps (build_far_run): its walk is put there, or null when
	/// the part took the step-by-step build. Only the first build of a
	/// part (prepare_safety_clause) passes it.
	/// @param own Whether the part can be asked at each step alone, and
	/// where it comes from (own_step_body); the default never does.
	/// @param own_steps When not null, set to whether it is.
	static result<tref> get_executable_spec(tref& clause,
		const int_t start_time = 0,
		std::vector<std::pair<htref, htref>>* chosen = nullptr,
		const int_t aw_warm_up = 0,
		std::shared_ptr<const far_run<node>>* far_off = nullptr,
		const own_step_use own = own_step_use::none,
		bool* own_steps = nullptr);

	/// @brief Recompute the executable continuations of a part's ordered
	/// alternatives, each by the executability transform. Alternatives that
	/// are not executable are dropped from @p alts (they could never fire in
	/// step()). A pure always alternative the transform refutes, one that
	/// holds for some input sequences only, is kept as a preference: its
	/// step formula is its always body with the disjunction of the
	/// continuations of the transformed alternatives after it, so a step
	/// it plays leaves one of them able to answer every input.
	/// @param aw_warm_up Lookback of the always part of the update clause
	/// the part is revised by: the always statements of each alternative
	/// start there (get_executable_spec).
	/// @param by_body With it, for each continuation of @p ctns, the always
	/// body it plays an alternative by and the disjunction of the
	/// continuations after it it is conjoined with (nullptr for none), or
	/// nothing for a continuation the transform built.
	/// @return An error when no alternative survives; the report carries
	/// why each dropped alternative was rejected either way.
	static result<bool> compute_part_continuations(htrefs& alts, htrefs& ctns,
		const int_t start_time,
		std::vector<std::pair<htref, htref>>* chosen = nullptr,
		const int_t aw_warm_up = 0,
		std::vector<std::optional<std::pair<tref, tref>>>* by_body
			= nullptr);

	/// @brief Add the streams the run has to the streams of a revision. A
	/// revision does not end a stream: the specification it builds on reads
	/// the constants at their values, and a value can drop a stream from a
	/// formula (G(o1[t] & <:c> = 0) at <:c> := 0 is T).
	void keep_run_streams(subtree_map<node, size_t>& outs,
		subtree_map<node, size_t>& ins) const;

	/// @brief Apply the pointwise revision algorithm to a part's ordered
	/// alternatives (I1). Conjoins @p update into every alternative; when
	/// the plain conjunction is unsat, appends the update clause as a
	/// last-resort alternative instead of embedding the guarded
	/// ¬∃outs.(S∧U) disjunction into a stored formula.
	/// @param check_goals Keep an alternative's sometimes clauses only
	/// when they stay satisfiable with it; false keeps them unchecked, for
	/// a caller that decides each alternative itself and falls back to
	/// the one without them.
	/// @param revised_clause When not null, receives the update clause the
	/// returned alternatives were revised by (the whole update on the
	/// temporal route), or nullptr when none is returned.
	/// @param aw_warm_up Lookback of the always part of the update clause
	/// @p update is a part of: the satisfiability checks of the factored
	/// revision ask its always statements from there (is_tau_formula_sat),
	/// as the restart of the revised specification does (README "Pointwise
	/// revision details").
	/// @param step_guards True for a list a run plays step by step, its
	/// first alternative that solves at each step: the guards "the update
	/// where an alternative solves" go in, so the list is the revision operator
	/// at every step. False for a caller that decides each alternative as
	/// a whole (the data game): a guard is no program of the revision
	/// there, and the caller builds the operator as one formula itself.
	/// @param own_steps As in pwr_free_where_named, for every alternative.
	/// @param by_rule When not null, receives the rules that give way when
	/// the part was revised rule by rule (@ref revision_by_rule); left as
	/// it is otherwise.
	/// @return The revised ordered alternatives, or a value of
	/// `std::nullopt` when no update clause yields a satisfiable
	/// revision; the report carries the probes tried along the way.
	result<std::optional<htrefs>> pointwise_revision(const htrefs& alts,
		tref update, const int_t start_time, bool check_goals = true,
		tref* revised_clause = nullptr, const int_t aw_warm_up = 0,
		bool step_guards = true, bool* own_steps = nullptr,
		std::optional<std::vector<rules_given_way>>* by_rule = nullptr);

	/// @brief Return those variables in @p vars that still occur, after
	/// substituting `memory` and simplifying, in a continuation at some time
	/// point from the current one to `lookback` steps ahead (or in
	/// live_probe_atoms in table mode). Computes step_spec if needed.
	result<trefs> appear_within_lookback(const trefs& vars);

	/// @brief Re-fold the per-clause `always` wrappers of one partition
	/// part into a single `always`, conjoining the bodies verbatim.
	///
	/// The clauses were split from one `always` body by
	/// create_spec_partition, so they share a time frame and must not be
	/// re-aligned to a common lookback (that shift asserts the shorter
	/// clause one step before the start and makes guarded latches with an
	/// initial condition read as unsat, GitHub #100).
	static tref unsqueeze_always(tref cnf_expression);

	/// @brief Combine a spec partition into the single formula it denotes.
	static tref spec_partition_fm(
		const std::vector<std::pair<htrefs, htref>>& parts);

	/// @brief This interpreter's current specification, as a formula.
	///
	/// Recomputed from `original_spec`, so it follows every `update()`
	/// rather than being a snapshot taken at construction. This is the
	/// value the "Updated specification" log line stringifies -- both go
	/// through spec_partition_fm, so the two cannot drift apart.
	///
	/// Not the `u` output stream: `u` carries the incoming revision that
	/// `update()` merges in, this is the merged result.
	tref current_spec_fm() const;

public:
	/// @brief Number of updates this interpreter has applied.
	///
	/// Maintained by `update()`: bumped once per applied update, never on
	/// a rejected one. Lets a caller detect that `current_spec_fm()`
	/// changed without diffing it.
	size_t spec_revision() const { return spec_revision_; }

	/// @brief Number of distinct input texts the run keeps for the order
	/// of the values of its updates (run_input_texts_).
	size_t run_input_texts_size() const { return run_input_texts_.size(); }
private:

	/// @brief Dump interpreter state (spec, step spec, memory) to @p os.
	std::ostream& dump(std::ostream& os) const;
	/// @brief Dump interpreter state to a string.
	std::string dump_to_str() const;

	template <NodeType N>
	friend result<interpreter<N>> run(tref,
		const io_context<N>&, const size_t);
};

/// @brief What an interpreter holds: its groups and its provider. It has the
/// size of the interpreter as long as no other data member is added there.
template <NodeType node>
struct interpreter_layout : live_registry<interpreter<node>>, run_fixed<node>,
	run_revision<node>, run_step<node>, run_computed<node>, run_call<node>,
	run_streams<node>
{
	std::shared_ptr<step_provider<node>> provider_;
};

/// @brief The state of a run at one step, kept for going back to it
/// (api::restore). It is not changed by what the run does afterwards, and a
/// run can go back to it any number of times.
template <NodeType node>
struct checkpoint {
	explicit checkpoint(const interpreter<node>& run) : state_(run) {}
	/// @brief The step the run was about to take.
	int_t time_point() const { return state_.time_point; }
	/// @brief The revision of its specification (interpreter::spec_revision).
	size_t spec_revision() const { return state_.spec_revision(); }
	/// @brief The state itself: a run that takes no step.
	const interpreter<node>& state() const { return state_; }
private:
	interpreter<node> state_;
};

/**
 * @brief Unpack a typed Tau constant node to its value tree.
 * @tparam node Tree node type.
 * @param constant Typed constant node, possibly wrapped.
 * @return The formula the tau constant holds; nullptr when @p constant is
 * not a BA constant.
 */
template <NodeType node>
tref unpack_tau_constant(tref constant);

/**
 * @brief Whether the committed value @p value of the update stream u is 0:
 * no update. A value of type tau is kept as written
 * (canonicalize_committed_value), so 0 is decided here by the zero test of
 * the set, `value = 0` normalized: no program realizes it (17 Dec ruling:
 * the zero of an update is unrealizability). `0` and `F` are 0 at once. An
 * update the run carries (tau_ba::run_update), which reads the run's
 * steps, is decided by the revision with them, and so is a value whose
 * test gives no verdict: neither is 0 here.
 * @tparam node Tree node type.
 * @param value The committed value of u, possibly wrapped.
 * @return `true` when @p value is 0.
 */
template <NodeType node>
bool is_update_value_zero(tref value);

/**
 * @brief Runs @p work, work on an update of @p run, so that it ends neither the
 * run nor the step the update came with: on its share of the limits
 * (limited_update), and taken back by itself when it fails or is stopped.
 * @tparam node Tree node type.
 * @tparam F A nullary callable returning `result<T>`.
 * @param run The run, inside the step that gave the update.
 * @param began When the work on this update began (update-time-limit).
 * @return What @p work returned, or the error of what stopped it.
 */
template <NodeType node, typename F>
std::invoke_result_t<F> work_on_update(interpreter<node>& run,
	limits_state::clock::time_point began, F&& work);

/**
 * @brief Return `true` if @p fm contains a variable that must be quantified
 * but appears free (io_var streams must be declared inputs/outputs;
 * uninterpreted-constant names are allowed free).
 *
 * @tparam node Tree node type.
 * @param fm Formula to check.
 * @return `true` if a disallowed free variable (or undeclared stream) exists;
 * the report names each one in an info message.
 */
template <NodeType node>
result<bool> has_free_vars(tref fm);

/**
 * @brief The free variables of the specification @p spec as written
 * (spec_free_variable_names), with the global definitions it calls.
 */
template <NodeType node>
std::vector<std::string> spec_free_variables(tref spec);

/// Does @p fm read a stream or have a temporal operator? A quantifier in front
/// of one is decided only for a type with finitely many values.
template <NodeType node>
bool is_over_time(tref fm);

/**
 * @brief Update formula @p f to reflect time point @p t.
 *
 * Free function (no interpreter state read, hence unmemoized): shared by
 * any `step_provider` (e.g. table_step_provider) that needs to phrase a
 * spec part at a time point without an interpreter instance to hand.
 * `interpreter::step` and other members use the memoized member of the
 * same name instead.
 * @tparam node Tree node type.
 * @param f Formula whose io vars are relative to the time variable.
 * @param t Time point to phrase @p f at.
 * @return @p f at @p t; an error when an io var cannot be shifted.
 */
template <NodeType node>
result<tref> update_to_time_point(tref f, const int_t t);

/**
 * @brief Ground @p atom_ref at @p formula_time_point against @p memory and
 * return its truth.
 *
 * update_to_time_point, then rewriter::replace with @p memory, then
 * normalize_non_temp: a step_provider's guard-evaluation counterpart to
 * update_to_time_point.
 * @return Whether the grounded atom normalizes to T; an error when it does
 * not normalize, or normalizes to neither T nor F, so "unknown" is never
 * read as false.
 */
template <NodeType node>
result<bool> evaluate_atom(tref atom_ref, const assignment<node>& memory,
	int_t formula_time_point);

/**
 * @brief Whether the ground step constraint @p constraint keeps a solution
 * once the values of @p probe are substituted into it.
 *
 * Satisfiability, not validity: the constraint may still read coordinates
 * @p probe leaves open, and it only has to keep a solution over them. The
 * step uses it to check the zero it gives an output no provider set.
 * @return Whether a solution is left; an error, with the failure's code,
 * when the normalization or the satisfiability check gave up, so an
 * undecided check is never read as either answer.
 */
template <NodeType node>
result<bool> probe_keeps_step_constraint(tref constraint,
	const assignment<node>& probe);

/**
 * @brief How a step ends for an unset output whose zero it did not commit
 * (the zero check refused the zero or gave up) and which the fallback
 * solve left without a value.
 */
struct missing_witness_verdict {
	enum kind_t {
		/// Commit the refused zero, with a warning: a zero committed
		/// with no check (a state output's) took part in the refusal,
		/// and this output's own check decided.
		commit_refused_zero,
		/// Fail with the code of the check that gave up: whether the
		/// output has a witness is not decided.
		undecided,
		/// Fail: the fallback solved the constraint but gave the
		/// output no value; nothing is refuted.
		no_value,
		/// Fail: the output has no witness under the step's constraint.
		unsat
	};
	kind_t kind;
	/// The code the step fails with (unused for commit_refused_zero).
	code failure;
};

/**
 * @brief Decide how a step ends for an unset output with no value.
 * @param zero_gave_up The code of this output's zero check, if it gave up
 * instead of deciding.
 * @param fallback_gave_up The code of the fallback solve, if it gave up.
 * @param fallback_refuted Whether the fallback solve refuted the constraint.
 * @param fallback_solved Whether the fallback solve found a solution.
 * @param unchecked_zero_in_memory Whether a zero committed with no check
 * was in memory during the probes and the fallback solve.
 */
inline missing_witness_verdict decide_missing_witness(
	std::optional<code> zero_gave_up, std::optional<code> fallback_gave_up,
	bool fallback_refuted, bool fallback_solved,
	bool unchecked_zero_in_memory)
{
	// A refusal an unchecked zero took part in decides nothing; the
	// refused zero is committed as before the check existed. A check of
	// this output that gave up is never turned into a committed zero.
	if (unchecked_zero_in_memory && !zero_gave_up)
		return { missing_witness_verdict::commit_refused_zero,
			code::unsat };
	if (fallback_gave_up)
		return { missing_witness_verdict::undecided, *fallback_gave_up };
	// A fallback refutation is the answer unless an unchecked zero took
	// part in it: then only the give-up of this output's check is left.
	if (zero_gave_up && (!fallback_refuted || unchecked_zero_in_memory))
		return { missing_witness_verdict::undecided, *zero_gave_up };
	if (fallback_solved)
		return { missing_witness_verdict::no_value, code::internal_error };
	return { missing_witness_verdict::unsat, code::unsat };
}

/**
 * @brief Find the maximal update-stream solution for @p spec.
 *
 * Free function: the only interpreter state it reads is the current
 * @p time_point, passed explicitly so a `step_provider` can call it too.
 * @tparam node Tree node type.
 * @param spec The formula to solve.
 * @param time_point The step whose update stream `u` is maximized.
 * @return A solution of @p spec; an `unsat` error when it has none. A
 * solve that gives up on a path is returned as its error: another path
 * or the fallback could give a smaller update than that path admits.
 */
template <NodeType node>
result<assignment<node>> solution_with_max_update(tref spec, int_t time_point);

/**
 * @brief Why no run can play @p fm, when it reads a stream at a fixed
 * position before step 0 (`o1[-1]`): that position is the step before a
 * revision, and a specification has no such step.
 *
 * The REPL's run and the C++ run() both ask it, so they refuse the same
 * specifications.
 * @return The message naming the position; empty when @p fm has none.
 */
template <NodeType node>
std::string stream_before_start_message(tref fm);

/**
 * @brief Run a Tau specification for at most @p steps time steps.
 *
 * Prepares @p form as the REPL's `run` does: refuses a time t read outside
 * every temporal operator (check_spec_time), so a formula is run under an
 * explicit `always` and never under an implicit one; refuses a free
 * variable (spec_free_variables), a stream named with a prefix Tau keeps
 * for its own streams (reserved_stream_refusal) and a stream position
 * before step 0 (stream_before_start_message); reads it under the infinite
 * semantics a run follows (shift_forward_references), and applies the
 * registered definitions it calls (api::add_definition), which the REPL
 * takes from its session. Then clears the global definitions<node>, builds
 * an interpreter with make_interpreter, and drives it with
 * run_loop(@p steps).
 *
 * These checks read @p form as it is given, that is after the parser's
 * simplification, not the text the caller wrote. So a bare conjunct that
 * simplifies away (to T, say) is not seen here, though the REPL's `run`,
 * which reads the text as written, refuses it. No implicit `always` is
 * read into a formula anywhere: parsing a specification leaves a bare
 * conjunct beside a future temporal operator as written, so `always o1[t] =
 * 0 && o2[t] = 0` is refused, by the parse's scoping check or here, and a
 * conjunct whose only temporal operators are past ones is run at step 0
 * only.
 * @tparam node Tree node type.
 * @param form Tau formula, as make_interpreter takes it.
 * @param ctx I/O context for stream I/O.
 * @param steps Maximum number of steps (0 = until input ends or the user
 *        quits).
 * @return Interpreter after execution, with the report of every step it
 * ran (an update refused, say, is a warning there), or an error if
 * initialization or a step failed.
 */
template <NodeType node>
result<interpreter<node>> run(tref form,
	const io_context<node>& ctx, const size_t steps = 0);

/// The refusal of a time t outside every temporal operator that the REPL's
/// run gives; defined in api.tmpl.h, which run() is instantiated with.
template <NodeType node>
result<bool> check_spec_time(tref input);

/// The refusal of a stream named with a prefix Tau keeps for its own streams
/// (is_reserved_stream_name) that the REPL's run gives; defined in
/// api.tmpl.h, which run() is instantiated with.
template <NodeType node>
result<bool> reserved_stream_refusal(tref written);

/// The specification or formula run() reads of @p input, null for a term of
/// type tau or a set of programs; defined in api.tmpl.h.
template <NodeType node>
tref run_input_of(tref input);

/**
 * @brief The stream at the bottom of @p stream's wrapper chain, @p stream
 * itself where nothing wraps it.
 *
 * Sees through the ADT grouping wrappers `interpreter<node>::rebuild_inputs`
 * can put between an io var's entry in `interpreter::inputs` and its
 * physical stream -- `adt_member_input_stream`'s shared `adt_tuple_reader`,
 * and this library's own ownership-bridging physical-stream wrapper used
 * where a stream can only be handed back as a `shared_ptr` -- so whoever
 * asks what a stream reads doesn't need to know those wrapper types exist.
 * @param stream Any input stream, as stored in `interpreter::inputs`.
 */
template <NodeType node>
std::shared_ptr<serialized_constant_input_stream> physical_input(
	std::shared_ptr<serialized_constant_input_stream> stream);

/**
 * @brief The `repl_pending_input_stream` that @p stream reads (physical_input),
 * if any: the REPL's `continue_running` scans for the one that awaits a value.
 * @param stream Any input stream, as stored in `interpreter::inputs`.
 * @return The underlying `repl_pending_input_stream`, or `nullptr` if
 * @p stream isn't (transitively) one.
 */
template <NodeType node>
std::shared_ptr<repl_pending_input_stream> find_repl_pending_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream);

/// The file that @p stream reads, by itself or as the stream of a tuple's
/// member; `nullptr` where it reads none.
template <NodeType node>
std::shared_ptr<file_input_stream> find_file_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream);

} // namespace idni::tau_lang

#include "interpreter.tmpl.h"

#endif //__IDNI__TAU__INTERPRETER_H__
