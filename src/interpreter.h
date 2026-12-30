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
#include "engine_streams.h"
#include "pointwise_revision.h"
#include "revision_by_rule.h"
#include "second_order/so_link_operators.h"
#include "unplayed_steps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/// The program must work on every input path. Feed its hidden universe
/// inputs a fixed path so the run is reproducible.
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
 * @brief Register hidden outputs and universe inputs without overriding remaps.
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

/// Generated choices use a leading underscore unavailable to user constants.
/// A uconst_name may include the leading colon. These choices are private
/// to the game and must never appear among the constants printed for the user.
inline bool is_hidden_choice_constant_name(const std::string& name) {
	return name.starts_with(":_w_ps") || name.starts_with("_w_ps");
}

/// A prediction supplies a stream value before step zero, including the
/// first input a complement predicts. Selectors and memberships are bits.
inline bool is_hidden_prediction_constant_name(const std::string& name) {
	return is_hidden_choice_constant_name(name)
		&& name.find("_d_") != std::string::npos;
}

enum class update_status : uint8_t {
	none,      ///< no update was given
	applied,   ///< the running specification changed
	unchanged, ///< the running specification already implied the update
	refused    ///< the update is not in force; update_result::reason says why
};

enum class update_refusal : uint8_t {
	parse,            ///< its text is no formula
	type,             ///< it gives a stream or a constant of the run another type
	open_time,        ///< it reads a time t outside every temporal operator
	free_variable,    ///< it has a free variable
	constant,         ///< reserved for compatibility with earlier reports
	history,          ///< it reads a step the run does not have
	unsat,            ///< no trace satisfies it
	restricts_inputs, ///< a statement of it constrains input streams alone
	unrealizable,     ///< no choice of the outputs keeps it for every input
	not_taken,        ///< the specification gave the update stream u another value
	failed            ///< it was not decided; the report has the error
};

inline std::string_view update_status_name(update_status s) {
	switch (s) {
	case update_status::none:      return "none";
	case update_status::applied:   return "applied";
	case update_status::unchanged: return "unchanged";
	case update_status::refused:   return "refused";
	}
	return "";
}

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

/// Outcome of an update, including one predicted by can_extend().
struct update_result {
	update_status status = update_status::none;
	/// A refusal may acquire its reason later, in the API.
	std::optional<update_refusal> reason;
	/// Only an applied update advances the revision.
	size_t revision_before = 0, revision_after = 0;

	static update_result nothing(size_t at) {
		return { update_status::none, std::nullopt, at, at };
	}
	static update_result refused(size_t at,
		std::optional<update_refusal> why = std::nullopt)
	{
		return { update_status::refused, why, at, at };
	}
	static update_result accepted(size_t at, bool changes) {
		return { changes ? update_status::applied
			: update_status::unchanged, std::nullopt, at,
			at + (changes ? 1 : 0) };
	}
	bool operator==(const update_result&) const = default;
};

/// Limit on consecutive steps without input before an unbounded run asks.
inline constexpr int_t unasked_steps = 100;

/// A quit word ends input only where the type cannot read it as a value.
template <NodeType node>
bool ends_the_run(const std::string& line, tref type_tree) {
	return is_quit_answer(line) && (!type_tree
		|| !ba_constants<node>::get_input(line, type_tree).has_value());
}

/// One statement of the initial specification or a subsequent update.
template <NodeType node>
struct given_statement {
	/// On the run's clock, with the values played before it substituted.
	htref formula;
	/// The source term for a compiled statement, otherwise the formula.
	htref written;
	int_t step;
	/// Last fixed step, or -1 if there is none.
	int_t last = -1;
	bool of_term = false;
};

/// A statement that preview() finds weaker after an update.
template <NodeType node>
struct lost_statement {
	given_statement<node> given;
	/// True if still intact before this update.
	bool held;
	/// Newly allowed violations by input and past, null for a loss
	/// that cannot be witnessed in a single step.
	htref where;
};

template <NodeType node>
struct update_preview {
	update_result update;
	/// Intact statements first, in submission order within each group.
	std::vector<lost_statement<node>> lost;
};

/** @brief Map from variables to their assigned tree values (solution map). */
template <NodeType node>
using assignment = subtree_map<node, tref>;

/** @brief System of equations to solve, keyed by BA type identifier. */
using system = std::map<size_t, tref>;

/**
 * @brief Updates can read older steps than the player needs in memory.
 * A column holds one index per step. One handle per distinct value keeps
 * its tree alive across sweeps until the last retained step releases it.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct run_history {
	/// Null for a missing or forgotten value.
	tref value(const std::string& name, size_t tid, bool input, int_t step)
		const
	{
		auto it = columns.find({ name, tid, input });
		if (it == columns.end() || step < it->second.first) return nullptr;
		const auto& at = it->second.at;
		const size_t i = (size_t)(step - it->second.first);
		if (i >= at.size() || !at[i]) return nullptr;
		return values[at[i] - 1].value->get();
	}
	tref value(tref v, int_t step) const {
		const auto& read = tree<node>::get(v);
		return value(get_var_name<node>(v), read.get_ba_type(),
			read.is_input_variable(), step);
	}
	bool has_stream(const std::string& name) const {
		const auto it = columns.lower_bound({ name, 0, false });
		return it != columns.end() && std::get<0>(it->first) == name;
	}
	void record(const std::string& name, size_t tid, bool input,
		int_t step, tref v)
	{
		if (step < kept_from_) return;
		auto& c = columns[{ name, tid, input }];
		if (c.at.empty()) c.first = step;
		if (step < c.first) return;
		const size_t i = (size_t)(step - c.first);
		if (c.at.size() <= i) c.at.resize(i + 1, 0);
		// Hold the replacement before releasing the old value. They may coincide.
		const uint32_t id = keep(v);
		release(c.at[i]);
		c.at[i] = id;
	}
	/// Advance the retention boundary. Earlier steps cannot be reinserted.
	void forget_before(int_t step) {
		if (step <= kept_from_) return;
		kept_from_ = step;
		for (auto it = columns.begin(); it != columns.end();) {
			auto& c = it->second;
			while (!c.at.empty() && c.first < step) {
				release(c.at.front());
				c.at.pop_front();
				++c.first;
			}
			if (c.at.empty()) it = columns.erase(it);
			else ++it;
		}
	}
	/// Undo the suffix starting at @p step.
	void forget_from(int_t step) {
		for (auto it = columns.begin(); it != columns.end();) {
			auto& c = it->second;
			while (!c.at.empty()
				&& c.first + (int_t)c.at.size() > step)
			{
				release(c.at.back());
				c.at.pop_back();
			}
			if (c.at.empty()) it = columns.erase(it);
			else ++it;
		}
	}
	/// begin_after() can omit values even on active streams. A missing
	/// value in that past is unknown.
	bool given = false;
	int_t kept_from() const { return kept_from_; }
	size_t kept_values() const { return index.size(); }
	void clear() {
		columns.clear(); values.clear(); free_ids.clear();
		index.clear(); kept_from_ = 0; given = false;
	}
private:
	struct column {
		/// Step of at[0].
		int_t first = 0;
		/// One-based slot per step, zero for a gap.
		std::deque<uint32_t> at;
	};
	struct slot {
		htref value;
		size_t refs;
	};
	uint32_t keep(tref v) {
		if (auto it = index.find(v); it != index.end()) {
			++values[it->second - 1].refs;
			return it->second;
		}
		slot held{ tree<node>::geth(v), 1 };
		uint32_t id;
		if (free_ids.empty()) {
			values.push_back(std::move(held));
			id = (uint32_t)values.size();
		} else {
			id = free_ids.back();
			values[id - 1] = std::move(held);
			free_ids.pop_back();
		}
		index.emplace(v, id);
		return id;
	}
	void release(uint32_t id) {
		if (!id) return;
		auto& held = values[id - 1];
		if (--held.refs) return;
		index.erase(held.value->get());
		held.value = htref{};
		free_ids.push_back(id);
	}
	std::map<std::tuple<std::string, size_t, bool>, column> columns;
	std::vector<slot> values;
	std::vector<uint32_t> free_ids;
	std::unordered_map<tref, uint32_t> index;
	int_t kept_from_ = 0;
};

/// Carry S and T forward so revisions need no replay of forgotten steps.
struct carried_past {
	int_t step = 0;
	/// -1 for unknown, with the reason in failure.
	int value = -1;
	std::string failure;
	/// The value where it is one for every value of the inputs that a step did not
	/// read, else -1. `value` is the one with 0 for them.
	int certain = -1;
};

template <NodeType node>
struct api;
template <NodeType node>
struct run_program;
template <NodeType node>
struct checkpoint;
// Defined in interpreter.tmpl.h.
template <NodeType node>
struct fold_run_history;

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
	 * @param step_spec Unused: the interpreter passes none, and a strategy
	 * holds its specification.
	 * @param memory Committed memory so far this step (inputs already merged in).
	 * @param time_point Current execution time point.
	 * @param formula_time_point Time point the running formula is phrased at.
	 * @return The solution, or `std::nullopt` when the step has none; the
	 * report carries what was tried along the way.
	 */
	virtual result<std::optional<solution<node>>> produce(
		const trefs& step_spec, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point) = 0;

	/**
	 * @brief Where supported, list at most @p most choices without advancing.
	 * With the same fixed inputs and no output-prefer, the first is the one
	 * produce() takes. The default provider reports unsupported_operation.
	 * @param memory Committed memory. Each choice includes values for any
	 * required inputs still unknown.
	 * @param time_point Current execution time point.
	 */
	virtual result<std::vector<solution<node>>> admissible(
		const assignment<node>& memory, int_t time_point, size_t most)
	{
		(void)memory, (void)time_point, (void)most;
		return result<std::vector<solution<node>>>{}.with_error(
			code::unsupported_operation, "the outputs that are admissible "
			"at a step cannot be listed for this run; use step to get the "
			"ones it plays");
	}

	/**
	 * @brief The inputs of a step the provider reads.
	 * @param vars The inputs of the step, one io_var each.
	 * @param memory The values of the steps before it, by which the provider
	 * judges what can matter.
	 * @param time_point The step.
	 * @return The ones to read, or nullopt to leave the choice to the
	 * spec's lookback filter (appear_within_lookback).
	 */
	virtual std::optional<trefs> read_set(const trefs& vars,
		const assignment<node>& memory, int_t time_point) const
	{
		(void)vars, (void)memory, (void)time_point;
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

	/// A step can fail after produce() moves the strategy. Stateful providers
	/// must supply an undo operation so a retry starts at the same position,
	/// even with different inputs. Called at most once while the provider lives.
	virtual std::function<void()> place() { return {}; }

	/// @brief Adds the trees the provider reads to @p keep, the roots of
	/// interpreter::maybe_gc.
	virtual void collect_live_refs(std::unordered_set<tref>& keep) const {
		(void)keep;
	}
};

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

// A copy takes every group and clones the provider. A failed operation
// restores only run_state and the provider's place (docs/design/library.md).
// Keep new fields in the groups so the two operations agree.

/// Build identity and host settings preserved across updates.
template <NodeType node>
struct run_fixed {
	/// api::reset calls so far. An interpreter whose `resets_at_build` is
	/// behind it holds raw trefs the last sweep freed.
	static inline size_t resets = 0;
	size_t resets_at_build = resets;
	/// Only copies sharing this identity can restore one another.
	std::shared_ptr<const char> origin_ = std::make_shared<const char>('\0');
	/// Whether a step without outputs says so on the console; a run that
	/// only checks a verdict keeps it off.
	bool announce_no_output = true;
	/// The self-check holds raw trees a sweep would free. With forced
	/// sweeps off, the memory limit can stop it like any other command.
	bool sweeps_near_memory_limit = true;
	/// Table mode only: atoms (input guards + witness templates) a table
	/// strategy may consult, seeded by make_table_interpreter and read by
	/// appear_within_lookback.
	htrefs live_probe_atoms;
	/// Updates and tau inputs resolve calls against the build's definitions.
	rewriter::rules registered_definitions;
	/// Type declarations survive the flattening of the program and are
	/// shared by every step of this run, including a resumed one.
	htrefs input_type_defs;
	tau_dynamic_context input_type_names;
	/// The type id of the Boolean carrier the spec was built with
	/// (bool_carrier_type); every entry of the run reopens its scope, so the
	/// hidden 0/1 streams keep one type from the build to the last step.
	size_t bool_carrier_ = 0;
	/// Only for an undecided specification played via a stronger one.
	/// current_spec() shows the original and plan_update() refuses revision.
	htref written_spec_;
	/// Whole operators chosen before the first input, even when every
	/// statement that used them has since given way.
	second_order::chosen_hemis operators_;
};

/// Share a read-only value across copies until replaced as a whole.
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
	void emplace(T v) { value = std::make_shared<const T>(std::move(v)); }
private:
	std::shared_ptr<const T> value;
};

/// Alternatives for a group of rules that shares no outputs with other groups.
struct rule_ways {
	std::set<std::string> outputs;
	std::vector<htref> ways;
	/// Prefer unbroken alternatives. A broken one can supply rules again
	/// if an update rules out every surviving way.
	std::set<size_t> broken;
	/// Origin for past operators.
	int_t from = 0;

	bool shares(const std::set<std::string>& others) const {
		return std::ranges::any_of(outputs, [&](const std::string& o) {
			return others.contains(o); });
	}
	template <NodeType node>
	static void for_each_output(tref way, auto visit) {
		for (tref v : tree<node>::get(way).select_top(
			is_child<node, tree<node>::io_var>))
				if (!is_input_stream<node>(v)) visit(get_var_name<node>(v));
	}
	template <NodeType node>
	void add(tref way) {
		for_each_output<node>(way, [&](const auto& name) { outputs.insert(name); });
		ways.push_back(tree<node>::geth(way));
	}
	template <NodeType node>
	rule_ways with(const rule_ways& other) const {
		rule_ways out;
		for (size_t i = 0; i < ways.size(); ++i)
			for (size_t j = 0; j < other.ways.size(); ++j) {
				if (broken.contains(i) || other.broken.contains(j))
					out.broken.insert(out.ways.size());
				out.add<node>(build_wff_and<node>(ways[i]->get(),
					other.ways[j]->get()));
			}
		return out;
	}
};

/// The specification in force and the state derived from it.
template <NodeType node>
struct run_revision {
	using tau = tree<node>;
	/// The committed approval hash (empty if no commit_realiser call has
	/// occurred). Public so downstream policy checks can read it.
	std::string committed_approval_hash;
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
	size_t spec_revision_ = 0;
	/// Even rejected compilations need fresh names for their hidden choices.
	size_t update_compiles_ = 0;
	/// A compilation awaiting update(). Only its own formula can commit
	/// the registrations in ctx. The term also supplies the preview text.
	struct pending_compilation {
		htref update, term;
		std::vector<std::string> hidden;
		/// Whether its reads of steps nobody played change no membership.
		bool covered = false;
		/// The set as it was given, where the update has the programs of it that fit
		/// every value of an input that its step did not read.
		htref over_unread;
	} pending_;
	/// The update last read from `u` or a text, and what it was typed as
	/// (interpreter::keep_update_text).
	std::pair<htref, htrefs> update_text_;

	/// A compiled term can stand for its clauses in `this` only while
	/// the revision keeps them whole, including the visible ones.
	struct written_term {
		htref value;
		int_t from = 0;
		htrefs visible = {};
		/// Copies can outlive the update. Reasons must have static storage.
		std::string_view unwritable = {};
	};
	/// Keyed by the compilation's prefix (w_ps for the run, w_psup<n>_
	/// for an update). Each term counts its steps from its own start.
	std::map<std::string, written_term> written_terms_;
	/// Only the last revision's candidate can reopen its hidden choices.
	/// A later revision reads them at the values already chosen.
	struct written_choice {
		htref played, written;
		bool missing = false; // the player no longer contains the candidate
	} choices_written_;
	/// The player takes the first way. Display and revision need every way.
	std::vector<rule_ways> open_ways_;
	/// Order of output streams where a specification is split by them.
	static bool stream_comp(tref s1, tref s2) {
		return tau::subtree_less(s1, s2);
	};
	/// Preview includes implied updates too. Copies share the statements
	/// until the next update. Null before the first update.
	std::shared_ptr<const std::vector<given_statement<node>>> given_;
	/// Highest fixed position (o[3]) the spec reads.
	int_t highest_initial_pos = 0;
	/// A quiet step near a change in a time constraint need not mean
	/// the run is idle. Wait through its lookback before prompting.
	int_t first_steps_until_ = 0;
	/// Largest backward shift (o[t-k]) the spec reads.
	int_t lookback = 0;
	/// Always read inputs that an update quoted in the spec may later
	/// need at a negative position.
	std::set<std::string> quoted_inputs_;
	/// The past operators of the statements that the spec quotes: an update can be
	/// asked about them when the steps they read are dropped.
	std::vector<htref> quoted_past_;
	/// A winning strategy assumes these choices. Steps and later
	/// revisions must use the same values, keyed as the solver gave them.
	std::vector<std::pair<htref, htref>> constants_;
	/// Chosen values print in the order of the text, not the solver's.
	/// The list also tells an unchosen name from an unknown one.
	std::vector<std::string> constant_order_;
	/// `this` needs symbolic constants where the player uses their values.
	htref quoted_spec_;
	/// Rule-by-rule revision needs the author's output dependencies,
	/// which normalization may change even for equivalent formulas.
	htref rules_written_;
	/// Reintroducing a stream starts a new history for it. Earlier
	/// values under the same name cannot satisfy a read of this stream.
	std::map<std::string, int_t> stream_since_;
};

template <NodeType node> struct update_dates; // ltl_aba_data_game.tmpl.h

/// Position, memory and outstanding obligations of the player.
template <NodeType node>
struct run_step {
	/// Until the step commits its inputs, a named point needs its value
	/// and a tau formula needs its original text.
	struct input_reading { htref point, text; };
	subtree_htref_map<node, input_reading> input_readings_;
	/// A tau input naming a stream can offer a rule even if it evaluates to 0.
	struct offered_rule {
		std::string stream;
		int_t step;
		htref value;
		htref typed; ///< the text as typed, null where there is none
	};
	/// Only offers still in reach of the specification.
	std::vector<offered_rule> offered_rules;
	/// Distinct (value, text) pairs in arrival order. A delayed update
	/// can still need the symbol order after its offer has expired.
	std::vector<std::pair<htref, htref>> run_input_texts_;
	/// Committed stream values (inputs read and outputs chosen), keyed by
	/// io var at a time point; pruned to what a future step can read.
	assignment<node> memory;
	/// Cache carried tau values only beside the same specification.
	assignment<node> carried_;
	tref carried_beside_ = nullptr;
	/// When u takes a value under that specification, once a value asks.
	std::shared_ptr<const update_dates<node>> update_dates_;
	/// The rule asks about a carried value beyond handing it to u.
	bool compares_updates_ = false;
	/// The last step had no move agreeing with its own comparisons.
	/// Revision still has to ask the offer about the move actually played.
	bool compared_with_outputs_open_ = false;
	run_history<node> history_;
	/// Past operator, start and whether it belongs to an alternative.
	/// Keep the operator alive alongside its value.
	std::map<std::tuple<tref, int_t, bool>, std::pair<htref, carried_past>>
		past_carry_;
	/// The next step to execute.
	int_t time_point = 0;
	/// Time point the running formula is phrased at (time_point + lookback).
	/// Between rebuilds it waits for time_point to catch up, then advances with it.
	int_t formula_time_point = 0;
	/// Warn once per unreadable named point in output-prefer.
	std::vector<std::string> dropped_preferences_;
	/// The output map returned by the previous step(); pinned through the
	/// next sweep so a host may still read it while feeding the next step
	/// (IN-M1, see step()'s lifetime note).
	assignment<node> last_outputs_;
	/// Count witnesses from the last rebuild of this part. A later
	/// witness may still read steps played before that start.
	struct goal_record {
		htref goal;
		int_t start = 0;
		/// A step since `start` witnessed the goal or broke the rule.
		bool met = false;
		/// A body waiting for later fixed steps keeps the clock and
		/// known values of the step that asked it.
		std::vector<htref> waiting;
		/// Enclosing always and its start, if any.
		htref by = {};
		int_t by_start = 0;
	};
	/// Revision needs unmet goals, including those triggered by an always.
	std::vector<goal_record> goal_records_;
};

/// What a call reports or does even if its step is taken back.
struct run_call {
	/// Nested work normally shares the outer whole_or_nothing guard.
	bool unfinished_ = false;
	/// bintree<node>::M() after the last gc sweep.
	size_t m_at_last_gc = 0;
	/// Last step whose "Execution step" line was logged; -1 for none.
	int_t announced_step_ = -1;
	/// Set when a step stops at the end of an input, which is how a run
	/// ends. A step that stops on a value it rejected leaves it unset.
	bool input_ended = false;
	/// The stream that had no more values then, empty where input_ended is
	/// unset.
	std::string ended_stream;
	/// read() names the rejected stream so the driver can retry console
	/// input even if the diagnostic names another stream. Files cannot retry.
	std::string failed_read_stream;
	/// A refusal survives rollback. The API can supply a reason when
	/// the interpreter knows only that no candidate was accepted.
	update_result last_update;
};

/// Stream objects shared with the host, keyed by I/O variable.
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

/// The state restored together on failure, including uncommitted input
/// readings and registrations in the stream context.
template <NodeType node>
struct run_state : run_revision<node>, run_step<node>, run_streams<node> {};

/**
 * @brief Step-by-step interpreter for a normalized Tau specification.
 *
 * Manages an I/O context, solves the specification at each time point, and
 * reads/writes streams. Construct via `make_interpreter` rather than directly.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct interpreter : live_registry<interpreter<node>>, private run_fixed<node>,
	private run_state<node>, private run_call
{
	using tau = tree<node>;
	using tt = tau::traverser;
	friend struct api<node>;
	friend struct run_program<node>;
	friend struct checkpoint<node>;

	// The data is in the groups above. A template does not look into a base
	// that depends on its parameter, so each member is named here.
	using run_fixed<node>::resets;
	using run_fixed<node>::resets_at_build;
	using run_fixed<node>::announce_no_output;
	using run_fixed<node>::sweeps_near_memory_limit;
	using run_fixed<node>::live_probe_atoms;
	using run_fixed<node>::registered_definitions;
	using run_fixed<node>::input_type_defs;
	using run_fixed<node>::input_type_names;
	using run_fixed<node>::origin_;
	using run_fixed<node>::written_spec_;
	using run_revision<node>::committed_approval_hash;
	using run_revision<node>::ctx;
	using run_revision<node>::cached_solution;
	using run_call::input_ended;
	using run_call::ended_stream;
	using run_call::failed_read_stream;
	using run_call::last_update;
	using typename run_step<node>::offered_rule;
	using run_step<node>::offered_rules;
	using run_step<node>::run_input_texts_;
	using run_step<node>::memory;
	using run_step<node>::carried_;
	using run_step<node>::carried_beside_;
	using run_step<node>::update_dates_;
	using run_step<node>::compares_updates_;
	using run_step<node>::compared_with_outputs_open_;
	using run_step<node>::history_;
	using run_step<node>::past_carry_;
	using run_step<node>::time_point;
	using run_step<node>::input_readings_;
	using run_streams<node>::inputs;
	using run_streams<node>::outputs;
private:
	using run_fixed<node>::bool_carrier_;
	using run_fixed<node>::operators_;
	using run_revision<node>::spec_revision_;
	using run_revision<node>::update_compiles_;
	using run_revision<node>::pending_;
	using run_revision<node>::update_text_;
	using run_revision<node>::written_terms_;
	using run_revision<node>::choices_written_;
	using run_revision<node>::open_ways_;
	using run_revision<node>::given_;
	using run_revision<node>::highest_initial_pos;
	using run_revision<node>::first_steps_until_;
	using run_revision<node>::lookback;
	using run_revision<node>::quoted_inputs_;
	using run_revision<node>::quoted_past_;
	using run_revision<node>::constants_;
	using run_revision<node>::constant_order_;
	using run_revision<node>::quoted_spec_;
	using run_revision<node>::rules_written_;
	using run_revision<node>::stream_since_;
	using run_step<node>::formula_time_point;
	using run_step<node>::dropped_preferences_;
	using run_step<node>::last_outputs_;
	using typename run_step<node>::goal_record;
	using run_step<node>::goal_records_;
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

	/// revision-history-steps retains this many steps for updates, zero
	/// for all. A dropped value can still be in memory or accounted for
	/// by a carried past operator. Refuse an update that needs it otherwise.
	static inline size_t revision_history_steps = 32;

	/// With revision-by-rule, ordered definitions give way only for the
	/// outputs the update mentions, where they conflict. The other rules
	/// still bind at every step. Otherwise rules sharing outputs give way together.
	static inline bool revision_by_rule = false;

	/**
	 * @brief Definitional propagation before a step's paths are enumerated.
	 *
	 * For the outputs that are solved for from a formula at a step
	 * (solve_step_outputs): a move of the game, or an edge of a compiled
	 * program's table. The step formula
	 * keeps the clauses of its conditionals, and a guard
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

	/// Unless kept, restore run_state and the provider's position on exit,
	/// including cancellation and limit exceptions. Diagnostics and external
	/// I/O survive, so a retry reads the same row for the same step. Nested
	/// work shares the guard unless @p apart isolates a failed update.
	struct whole_or_nothing {
		explicit whole_or_nothing(interpreter& run, bool apart = false);
		whole_or_nothing(const whole_or_nothing&) = delete;
		whole_or_nothing& operator=(const whole_or_nothing&) = delete;
		~whole_or_nothing();
		void keep() { kept = true; }
		/// Keep the change exactly when the result has a value.
		template <typename R> R keep_with(R&& r) {
			if (r.has_value()) keep();
			return std::move(r);
		}
	private:
		interpreter& run;
		const bool inside;
		bool kept = false;
		std::optional<interpreter> before{};
		std::shared_ptr<step_provider<node>> provider{};
		std::function<void()> put_strategy_back{};
		bool keeps_every_step = false;
	};

	explicit interpreter(const io_context<node>& ctx);

	/// Clone the provider at its current position and share stream objects.
	interpreter(const interpreter& other);
	interpreter(interpreter&&) = default;
	interpreter& operator=(interpreter&&) = default;

	/// Copy with no external I/O, even after updates, except for explicit
	/// remaps. Unmapped inputs are empty and outputs discarded. Report any
	/// failure to open a remapped stream.
	result<interpreter> detached(const input_streams_remap& input_remaps = {},
		const output_streams_remap& output_remaps = {}) const;

	/// Restore a state of the same run, keeping current stream objects where
	/// possible. Recover missing streams from the saved run or reopen them
	/// if detached. Report a foreign state or a stream that cannot open.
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
	 * There is no specification: @p lookback and @p highest_initial_pos are
	 * taken as given. The C++ program `tau compile` emits runs its strategy
	 * through this.
	 * @param ctx I/O context; also the source of the input/output streams.
	 * @param provider Solution source `step()` will consult each step.
	 * @param lookback Baked lookback (max relative shift across the table's atoms).
	 * @param highest_initial_pos Baked highest initial position.
	 * @param live_probe_atoms Atoms (input guards + witness templates) the
	 *        table strategy may consult, e.g. `table_step_provider::
	 *        live_probe_atoms()`; seeds `live_probe_atoms` so step()'s
	 *        input filter can tell which declared inputs a given step
	 *        actually needs.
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

	/// The outputs of a step and whether to continue without prompting.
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
	 *        `memory`. A value for an output is an `invalid_argument` error.
	 * @return The step's outputs (always present on success) and whether
	 * to continue automatically (input supplied, or still within the
	 * lookback or initial steps). An `unsat` error when the step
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

	/// @p typed is the text of @p value as it was typed, before a comparison was folded.
	void record_offered_rule(const std::string& stream, int_t step,
		const std::string& line, tref value, const htref& typed = {});

	/// @brief The texts of which `u` made @p update at the step just taken, as they were
	/// typed: the rule it took from an input, or each part of the meet it took, which say
	/// it together. A literal can also carry its own source in @p carried.
	/// Return no texts if any factor needed to reconstruct the update is missing.
	trefs texts_as_typed(tref update, tref carried = nullptr);

	/// @brief Keep @p texts, which say @p update together, for the plan of that update: its
	/// reads of steps nobody played are asked for and decided as they were typed.
	void keep_update_text(tref update, const trefs& texts) {
		update_text_ = { tree<node>::geth(update), {} };
		for (tref text : texts) update_text_.second.push_back(tree<node>::geth(text));
	}

	/// When u is zero, find a rule it could have carried, or null.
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

	/// A union of programs differs from formula disjunction. Choose its
	/// branch once, before the first input, so it holds on every input path.
	/// A complement predicts a violating path from the update's own start.
	/// Its first input needs a choice too, since its predictor has no step -1.
	/// Only a committed update keeps the new streams. Return null for
	/// a non-tau value and report compilation errors (docs/design/revision.md).
	result<tref> update_specification(tref value);

	/// Whether the running rules give way to the update @p part no further than to
	/// @p whole, of whose programs it has some: those found for all values of the
	/// inputs @p unread tells. The whole lies in its reading at any one value, so
	/// it is enough that each way to meet one such reading takes from the rules
	/// all that a way to meet the part takes. False also where that is not known.
	bool takes_no_more_(const program_set_expr<node>& part,
		const program_set_expr<node>& whole, const std::function<bool(tref)>& unread);

	/// One literal of the update starting after the proposed or completed
	/// move. A null result leaves a read for the missing-history check.
	tref update_literal_at_step(tref fm, const std::function<tref(tref)>& current = {},
		bool* needs_history = nullptr) const;

	/// Resolve negative positions in a union or complement from history.
	/// A literal that is empty or universal for every missing value still
	/// gives 0 or 1. The whole set shares the inputs its steps did not read.
	/// Warn and return null for another missing fixed step.
	result<tref> with_steps_before(tref value, bool covered = false);

	/// Until an input is needed the copy can predict the same steps without
	/// I/O. Search at most @p within steps on that detached copy.
	/// A possible update or failure stops prediction at the next
	/// step. Return nullopt if no read is found or a limit stops the search.
	std::optional<int_t> next_read(int_t within) const;

	/// Cache the next predicted read across consecutive idle steps.
	struct reads_to_come {
		int_t idle = 0, next = -1;
		bool any(const interpreter& run) {
			if (idle++ == unasked_steps) return false;
			if (run.time_point <= next) return true;
			const auto at = run.next_read(unasked_steps);
			if (at) next = *at;
			return at.has_value();
		}
	};

	/// Only a typed input can use an unsolicited line at a later step.
	bool reads_typed() const;
	bool reads_files_alone() const { return !inputs.empty() && !reads_typed(); }

	/// At file EOF, explain which row the step needed. Empty otherwise.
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
	/// Fill in played fixed steps since they are no longer open. Show
	/// the original for a stronger fallback, and `T.` for a table.
	std::string current_spec() const;

	/// @brief Reset the interpreter back to time t=0.
	///
	/// Keep the specification and streams, clear past steps and goals,
	/// and recompute lookback. Solve a strategy built for a later start
	/// again from zero. If none exists the next step explains why.
	result<void> reset();

	/// Strategy position, comparable for equality within runs of the same
	/// specification. Zero initially and for a run without a program.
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
	/// another remapped stream is rebuilt as before. Non-const because the dry run opens streams on the run's context.
	/// Only the plan keeps those registrations when stream collection returns.
	/// @param psi Normalized update formula; null is trivially accepted.
	/// @return The verdict; the report carries the rejection reason, and
	/// no value means a type error or a broken invariant, as in update().
	result<bool> can_extend(tref psi);

	/// Seed an unstarted run with a possibly partial past before @p next.
	void begin_after(const assignment<node>& played, int_t next);

	/// Predict the update and report which statements it weakens. Consider
	/// a violation newly possible after any past, even one this run cannot reach.
	/// @param psi Normalized update formula; null is trivially accepted.
	/// @return The answer; no value where can_extend() has none, or where a
	/// question could not be decided.
	result<update_preview<node>> preview(tref psi);

	/// @brief Where supported, list choices at the current step without advancing.
	/// Include values for required inputs still unknown. For the same fixed inputs
	/// and without `output-prefer`, the first choice is the one step() takes.
	/// Include unconstrained outputs but omit those named by is_excluded_output.
	///
	/// @param max_results Maximum number of assignments to return.
	/// @return The assignments and diagnostics. An error can mean unsupported
	/// enumeration or a failed solve. It does not indicate exhaustion.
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

	/// Substitute these values to read a formula as the run does.
	assignment<node> chosen_constants() const;

	/// Resolve a named point, preserving a tau input's own symbols.
	result<tref> read_input_constants(tref value);

	/// Look up a point without choosing it. A wrong type gives type_error,
	/// a known name with no value unsupported_operation and an unknown
	/// name invalid_argument.
	result<tref> named_point_value(tref point) const;

	/// Report the first stream whose update type differs from the run's.
	result<bool> check_stream_types(tref typed) const;

	/// Check only types explicit in the input. Others come from the run.
	result<bool> check_input_stream_types(
		const std::optional<tau_stream_typing>& typing) const;

	result<bool> check_stream_type(const std::string& name, size_t type,
		std::string_view where) const;

	/// Check for pre-run, pre-stream and optionally forgotten steps. An input without a
	/// star had a value at each step from step 0 on, known or not.
	/// With @p reading also detect an unread input just before @p start.
	step_missing missing_in_update_at(int_t start, bool dropped = true,
		const trefs* reading = nullptr) const;

	/// When false only fixed reads such as x[-k] reach before the update.
	/// Keep _update_lookback_reads_run in test_repl-revision_pointwise.cmake in sync.
	static constexpr bool update_lookback_reads_run = true;

	/// Check missing steps for a starred read in an input taken directly by u.
	step_missing missing_in_update_from(tref var, const std::string& text,
		int_t start, const trefs& reading) const;

	/// Expand calls with the definitions saved by this run before checking
	/// closure. The session may since have changed, and defaulting the input
	/// types first can prevent a match with an untyped head.
	result<typename node::constant_with_type> input_with_definitions(
		const std::string& line, typename node::constant_with_type c) const;

	/// Recover symbol order from the original input, its comparisons,
	/// the offers reaching u or, last, inputs sharing a constant.
	trefs input_texts_of(tref fm) const;

	/// @brief Whether the data game's strategy chooses this run's outputs.
	/// Its Mealy view, when it has one, is then `cached_solution`.
	bool plays_data_game() const;

	int_t last_unasked_step() const {
		return std::max(highest_initial_pos, first_steps_until_); }

	/// @brief Return `true` if @p var is an internal output a host never
	/// sees: an auxiliary LTL state bit, a program-set stream or an
	/// `_e`/`_f` output. Input variables are never excluded.
	static bool is_excluded_output(tref var);

	/// @brief Return `true` if write() puts the output keyed by @p key on
	/// an output stream. It skips an excluded output, also one keyed by its
	/// complement, and an unregistered output named with a leading `_`. A
	/// key that is no io variable counts as written: write() reports it.
	bool is_written_output(tref key) const;

	// ── Mealy-strategy introspection (cached_solution-dependent) ─────────
	//
	// All four methods below return meaningful results only when the spec
	// needed Mealy synthesis (general LTL with future operators). Otherwise
	// they return empty / no-op equivalents that document the absence of a
	// strategy.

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
	 * that holds raw trefs (`memory`, `inputs`/`outputs` keys) must
	 * contribute here so that `bintree<node>::gc(keep)` does not free live
	 * nodes. htref-held state (`ctx`) needs no walk.
	 * @param keep Set of tree nodes to preserve across gc.
	 */
	void collect_live_refs(std::unordered_set<tref>& keep) const;

	/// Even an output normalized away must receive a value at each step.
	/// Leave untyped streams alone. A declaration overrides the name, so
	/// o5 declared as an input stays an input. Report any open failure.
	result<bool> keep_written_outputs(tref written);
	/// Capture always rules after definition expansion, before normalization.
	void keep_written_rules(tref applied);

private:
	/// Synthesize and open the streams of an already prepared formula.
	static result<interpreter> play(tref spec, const io_context<node>& ctx);

	void drop_pending_hidden_streams();
	/// Restore the last candidate's symbolic choices.
	tref with_choices_written(tref fm) const;
	/// Intersect the visible clauses with the intact source terms on their
	/// own clocks, taking the union over hidden bits. Mixing terms in one
	/// clause, dropping clauses or fixing a prediction can invalidate that
	/// substitution. Return null with a public reason if the projection is
	/// unknown, or an empty reason if packing failed.
	tref written_form(tref fm, std::string& why) const;
	/// Share the rendering of hidden terms and errors across reports.
	std::string shown_spec_text(tref fm) const;
public:
	/// Compute `this` or a displayed value with clocks and fixed steps
	/// resolved, reopening the last choices. Pass symbolic constants for
	/// `this`. See written_form for failure.
	tref spec_as_shown(tref fm, std::string& why) const;
	bool shows_as_value(tref fm) const;
	bool spec_reads_hidden() const;
private:
	/// A rollback copy stays in the live registry so a sweep sees its roots.
	struct for_putting_back {};
	interpreter(const interpreter& run, for_putting_back);

	/// Solution source step() consults; set by make_interpreter/make_table_interpreter.
	/// A copy clones the player. Rollback restores its position instead.
	std::shared_ptr<step_provider<node>> provider_;
	std::vector<std::pair<tref, int_t>> running_goals(
		const std::vector<std::pair<tref, int_t>>& statements) const;
	/// Top-level conjuncts paired with their player's start.
	std::vector<std::pair<tref, int_t>> running_statements() const;
	/// In always (A -> F B), each step @p j satisfying A starts a new obligation.
	void record_goals_asked_at(int_t j);
	/// A rebuilt part may ask for the same goal from a different start.
	void sync_goal_records();
	/// Decide pending bodies before pruning memory.
	void record_fulfilled_goals(int_t completed_time_point);
	/// An unknown value cannot rule out a way.
	void record_broken_ways(int_t completed_time_point);
	bool goal_fulfilled(tref st, int_t start) const;
	/// Statements to remember for preview, including an implied update.
	/// Only an applied update can add a compiled term.
	std::shared_ptr<const std::vector<given_statement<node>>> given_after_(
		tref update, bool changes);
	/// Remove met goals and broken alternatives, retain triggered obligations.
	/// A revision can rule out the surviving side, so keep the discarded
	/// rules in @p ways. The flag says whether a choice shrank.
	std::pair<tref, bool> still_asked(tref alt, int_t start,
		std::vector<rule_ways>& ways) const;
	/// @brief Run bintree<node>::gc(keep) if the trigger condition is met.
	/// @param pin Optional caller-held map whose nodes must survive the
	/// sweep (collect_live_refs cannot see locals).
	void maybe_gc(const assignment<node>* pin = nullptr);

	/// A commit or preview needs the winning program. A verdict alone
	/// needs only the stream checks and whether the program changes.
	struct update_plan {
		run_streams<node> streams;
		std::string spec_str;
		// The provider playing the strategy for the revised spec and its
		// Mealy view.
		std::shared_ptr<step_provider<node>> provider;
		shared_optional<ltl_aba_solution<node>> solution;
		/// Held choices followed by the new ones.
		std::vector<std::pair<htref, htref>> constants;
		io_context<node> ctx;
		typename run_revision<node>::written_choice choices;
		/// The accepted candidate before choosing any new user constants.
		htref before_choices;
		std::vector<rule_ways> ways;
		/// On the run's clock with previously chosen constants substituted.
		htref prepared_update;
		/// On the update's own clock, with constants as written.
		htref read_update;
		/// Before normalization changes rule dependencies.
		htref written_update;
		/// An implied update with no new streams leaves the program intact.
		bool keeps_run = false;
		/// Per-part changes for update_cost_text.
		struct revised_part {
			htref before;
			htref by;
			bool replaced = false;
			std::optional<rules_met> met = {};
		};
		std::vector<revised_part> revised;
		std::optional<rule_revision> one_by_one;
	};
	/// Stage inputs first so no new output can truncate one. The run's
	/// context is left as it was: the plan holds the registrations.
	/// On failure return the first stream error.
	result<bool> open_candidate_streams(update_plan& plan, const trefs& fms);
	/// Original rules with chosen constants and played steps substituted.
	tref written_rules_fm() const;
	/// Preserve untouched rules alongside the ones the update defines.
	tref written_rules_after(const update_plan& plan) const;
	void keep_written_terms(tref planned, const update_plan& plan);
	htref quoted_after(tref planned, const update_plan& plan) const;
	std::optional<rules_given_way> change_of(
		const typename update_plan::revised_part& part, tref& body, tref& by) const;
	/// Compare with the running rules before installing the plan. Empty
	/// if none give way, otherwise report where and which outputs lose a rule.
	std::string update_cost_text(const update_plan& plan) const;
	/// Type and check the update once. Both division readings use the
	/// same chosen constants. Only the stronger one can be committed.
	result<update_plan> plan_update(tref update, bool verdict_only);
	/// Plan one update. Only a preview asks for losses, only update commits.
	result<bool> check_update_(tref update, bool apply,
		std::vector<lost_statement<node>>* lost = nullptr);
	result<tref> typed_in_the_run_(tref update);
	/// Express future obligations as a single always, or null for a goal.
	tref from_here_(tref fm) const;
	/// Prefer memory, which includes this step's inputs, then history.
	/// Return null if neither holds the fixed step.
	tref played_value_(tref v) const;
	/// Consider any possible past, even one the player has never reached.
	result<bool> can_hold_from_here_(tref fm) const;
	static std::vector<given_statement<node>> statements_of_(tref fm,
		int_t step);
	result<std::vector<lost_statement<node>>> lost_statements_(
		const update_plan& plan);

	struct revision_input;
	struct revision_steps;
	/// Whole formulas to try in order, shared by all clauses of one update.
	struct update_candidates;

	/// Rebase each part on the played prefix before solving. Only a loss
	/// justifies a weaker candidate. An undecided whole choice can still
	/// be tried clause by clause. Losing with particular new constant
	/// values proves nothing about the others, so stop in that case.
	result<update_plan> plan_data_game_update(tref update,
		const assignment<node>& bound, bool verdict_only);

	/// @brief The update as the step at `time_point` reads it: its fixed
	/// steps and its time constraints counted from `time_point` (the step
	/// it takes effect at is its step 0) and so on the run's clock, the
	/// values in memory substituted, normalized.
	/// @param update The update.
	/// @return The prepared update; nullptr, with a warning, when the
	/// update reads a step below 0, a step older than oldest_kept_step(),
	/// or a value neither memory nor the history holds.
	result<tref> prepare_update_at_time_point(tref update);

	/// Fill played steps outside nested quotes. Quoting preserves symbols
	/// and resolves clocks. Otherwise substitute all but hidden choices.
	tref with_played_values(tref fm, bool quote = false) const;

	/// Keep preference order. With @p prune also discard shadowed or
	/// redundant step rules.
	static result<htrefs> finalize_alternatives(trefs alts, bool prune);

	/// @brief Partition @p spec by output stream representatives.
	/// With @p tie, just link all its names to that representative.
	static std::vector<std::pair<htref, htref>>
	create_spec_partition(tref spec, auto& output_partition, tref* tie = nullptr);

	/// Sort and read the step's inputs. At end of input set input_ended
	/// and return the values read so far. A refusal gives only a report.
	result<assignment<node>> read(trefs& in_vars, int_t time_step);
	/// Validate one nonempty row of failed_read_stream before accepting it.
	/// For an explicit value the API supplies its own diagnostics.
	result<tref> read_value(tref var, const std::string& line, size_t type, auto reject);
	/// @brief Write output assignments to the output context.
	/// @return An error and nothing written when a bdd node table filled
	/// while the outputs were computed (`bdd_node_table_exhausted`), or
	/// when a value cannot be serialized or written.
	result<bool> write(const assignment<node>& outputs);
	/// @brief Rebuild the input stream map from @p current_inputs.
	/// The report says which stream could not be opened; interpretation
	/// should stop on a valueless result.
	/// A candidate gets its own maps so a dry run leaves the live cursors alone.
	result<bool> rebuild_inputs(const subtree_map<node, size_t>& current_inputs,
		run_streams<node>* candidate = nullptr);
	/// @brief Rebuild the output stream map from @p current_outputs.
	/// The report says which stream could not be opened; interpretation
	/// should stop on a valueless result.
	/// A new output file is refused when an input of the run reads it:
	/// one in input_stream_sources, or, for an update, one the
	/// candidate's own inputs read. A remapped file reader counts by its file.
	result<bool> rebuild_outputs(const subtree_map<node, size_t>& current_outputs,
		run_streams<node>* candidate = nullptr);
	/// @brief Hold the file of every output stream of @p outs that
	/// rebuild_outputs deferred, then empty them all. When one cannot be
	/// opened, those held are released (a file holding created is
	/// removed) and the failure is reported: every file is as it was.
	/// Called before the streams are committed (construction, update()).
	result<bool> open_deferred_outputs(output_streams<node>& outs);

	/// Register streams in the run and collect their source ids.
	result<bool> collect_streams(tref fm, subtree_map<node, size_t>& current,
		bool input);

	std::set<std::string> stream_names_() const;

	/// Give independent missing comparisons a representative truth.
	/// With @p test_only just test coverage for a game or a set literal.
	tref decide_missing_reads_(tref update, bool test_only = true);

	/// @brief The first read of the update @p own, on its own clock, that leaves a part of
	/// it open at a step, where @p missing says which steps have no value.
	zero_value first_open_read_(tref own, const step_missing& missing) const;

	/// @brief What the next update finds at the steps before it. While
	/// choosing a move, @p current supplies the step still to be played.
	unplayed_steps<node> steps_before_(
		const std::function<tref(tref)>& current = {}) const;

	/// The missing comparison or discarded value on which the whole
	/// update hangs. Return its checked reading in @p decided when it
	/// needs to be put into the text before normalization. With @p settled no missing
	/// comparison matters, as the set that @p text was compiled from was asked.
	std::optional<typename unplayed_steps<node>::open_read> hangs_on_unplayed_(
		tref text, tref* decided = nullptr, bool settled = false) const;

	/// @brief The update @p update as it was typed (keep_update_text), with its calls
	/// written out and its stars decided; nullptr where there is no such text. The
	/// formula to install can have lost a comparison that was typed.
	result<tref> as_typed_(tref update, htref literal = {});

	/// Refuse the update @p update, which hangs on the read @p on.
	void refuse_unplayed_(report& to, tref update,
		const typename unplayed_steps<node>::open_read& on);

	/// First usable step for a relative read, zero for a fixed position.
	int_t first_step_with_value_(tref v) const;

	void refuse_missing_read_(report& to, tref update, tref read,
		int_t step, bool dropped);
	/// Refuse @p update, as no output fits each value of the input that @p read reads.
	/// Where it has no program for any value of it, the input is not named.
	void refuse_unread_input_(report& to, tref update, tref read);
	/// The same for the value @p set. False where no value of an input would help.
	bool refuse_unread_set_(report& to, tref set);
	void name_unread_input_(report& to, tref update, tref read);

	/// Defer to revision for values that can reach u.
	tref carried_update(tref var, tref value);

	/// Play from this vertex with each comparison of a carried value
	/// constrained by the outputs of the same move where possible.
	result<std::optional<solution<node>>> choose_update_move_();

	/// Both callers have opened whole_or_nothing. Only the stream
	/// reader has already looked for the specification input.
	result<step_result> take_step_(const assignment<node>& values,
		std::optional<bool> has_this = {});

	/// Apply u after writing a step. Only the API asks for a refusal reason.
	void update_after_step(const assignment<node>& output, auto& r,
		const auto& hand_over, auto explain);

	/// @brief The input variables step @p t reads, and whether a tau-typed
	/// `this` input stream is registered.
	/// A stream read also records the inputs of quoted updates. An
	/// explicit assignment may supply those inputs without being asked.
	result<trefs> build_inputs_for_step(int_t t, bool* stream_has_this = nullptr);

	/// A tau-typed `this` input takes its value from the specification.
	bool is_this_input(tref var) const;

	/// @brief Compute and store the lookback and highest initial position.
	void compute_lookback_and_initial();

	/// @brief Evict memory entries that no future step can read.
	/// @param completed_time_point Value of `time_point` for the step
	///        that was just completed, before it was advanced.
	void prune_memory(int_t completed_time_point);

	/// Carry past operators before expiring the steps they still need.
	void record_history(int_t step);

	/// Increasing the history limit cannot recover discarded steps.
	int_t oldest_kept_step(int_t start) const;
	int_t oldest_kept_step() const { return oldest_kept_step(time_point); }
	static std::string dropped_step(int_t at, int_t oldest, const std::string& name);

	/// Count each part from its own start, including unplayed alternatives.
	struct part_read { tref fm; int_t anchor; bool open_way = false; };
	std::vector<part_read> parts_read_by_revision();

	/// Combine retained steps with carried values. An alternative may read
	/// something the player never needed. With @p of_update so may the formula: an
	/// input that its step did not read stays in it, and it gets no carried value
	/// that hangs on such an input.
	fold_run_history<node> history_reader(int_t anchor, int_t start,
		int_t oldest, std::function<tref(tref, int_t)> guess,
		bool open_way, bool of_update = false,
		const std::function<tref(tref, int_t)>& sample = {}) const;

	/// Carry S and T while all reads are available and no other temporal
	/// operators occur inside. Only then can a later revision reuse the
	/// result independently of the step from which it asks.
	void carry_past_operators(int_t step);

	/// Fold the past since the part's start. Null, with a warning, for a read
	/// beyond the steps kept. A way that the run does not play is ruled out
	/// silently where a past operator of it needs a step without a value.
	/// A failure of the LTL computation is passed on.
	enum class past_of { running, update, open_way };
	result<tref> read_history(tref fm, int_t anchor, past_of what);

	/// A chosen constant can simplify away the last use of a live stream.
	void keep_run_streams(subtree_map<node, size_t>& outs,
		subtree_map<node, size_t>& ins) const;

	/// Try whole revisions strongest first, joining the update to each
	/// running clause before trying its clause alone. Return nullopt if
	/// none works, keeping the probe reports. @p revised_clause is the
	/// clause used (the whole update on the temporal route), else null.
	result<std::optional<htrefs>> pointwise_revision(tref running,
		tref update, const int_t start_time, tref& revised_clause);

	/// Fallback for read_set(). Keep inputs still needed by table atoms
	/// within lookback after substituting memory.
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

	/// @brief The specification the run plays, as the provider holds it
	/// (the conjunction of the parts' for a compositional run), and T for a
	/// table, which holds none.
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

	template <NodeType N>
	friend result<interpreter<N>> run(tref,
		const io_context<N>&, const size_t);
};

struct interpreter_options;

template <NodeType node>
result<interpreter<node>> interpreter_from_spec(tau_spec<node>& spec,
	const interpreter_options& options, bool started, const std::string* text = nullptr,
	second_order::chosen_hemis maps = {});

/// With @p started, reads before step zero are already prepared.
template <NodeType node>
result<interpreter<node>> interpreter_from_formula(tref spec,
	const interpreter_options& options, bool started);

/// The same application of the definitions gives the rules a revision
/// reads and the formula a strategy plays.
template <NodeType node>
struct run_program {
	htref rules, formula;
	second_order::chosen_hemis operators = second_order::choosing_operators<node>
		? *second_order::choosing_operators<node> : second_order::chosen_hemis{};

	static result<tref> start(tref spec);
	static result<tref> normalize(tref applied, bool from_its_start);
	static result<run_program> prepare(const rr<node>& spec,
		bool every_definition = true);
	static result<run_program> from_formula(tref spec, const io_context<node>& ctx);
	result<interpreter<node>> open(const io_context<node>& ctx, tref written) const;
};

/// Size guard against adding data outside the groups and provider.
template <NodeType node>
struct interpreter_layout : live_registry<interpreter<node>>, run_fixed<node>,
	run_state<node>, run_call
{
	std::shared_ptr<step_provider<node>> provider_;
};

/// A reusable snapshot of a run for api::restore.
template <NodeType node>
struct checkpoint {
	explicit checkpoint(const interpreter<node>& run) : state_(run) {}
	int_t time_point() const { return state_.time_point; }
	size_t spec_revision() const { return state_.spec_revision(); }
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
 * @brief An unrealizable program set is zero. For a comparison made
 * by @p run use the completed move. Leave unread values and an offer
 * compared with the outputs still open to revision.
 * @tparam node Tree node type.
 * @param value The committed value of u, possibly wrapped.
 * @return `true` when @p value is 0.
 */
template <NodeType node>
bool is_update_value_zero(tref value, const interpreter<node>* run = nullptr);

/**
 * @brief Give @p work the update's share of the limits. A failure or
 * interruption rolls back just the update so the step can still commit.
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

/// Free names including those in called global definitions.
template <NodeType node>
specification_variables<node> spec_free_variables(tref spec);

/// Reject free names before deciding a specification or query.
template <NodeType node>
result<bool> open_specification_refusal(tref written, bool formula = false);

/// A quantifier over a stream read or temporal operator can be decided
/// only for a type with finitely many values.
template <NodeType node>
bool is_over_time(tref fm);

/**
 * @brief Update formula @p f to reflect time point @p t.
 *
 * Free function (no interpreter state read, hence unmemoized): shared by
 * any `step_provider` (e.g. table_step_provider) that needs to phrase a
 * formula at a time point without an interpreter instance to hand.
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

/// Explain a fixed read before step zero, legal only in an update. The
/// REPL's run asks it too, so both refuse the same specifications.
template <NodeType node>
std::string stream_before_start_message(tref fm);

/**
 * @brief Run a Tau specification for at most @p steps time steps.
 *
 * Check unbound time, free variables, reserved streams and reads before
 * step zero in REPL order. The REPL sees the original text, so it can also
 * reject a bare conjunct that parsing has already simplified away here.
 * There is no implicit `always`. A past-only conjunct applies at step zero.
 * Shift forward references for infinite runs and apply the registered
 * definitions before clearing them and starting run_loop().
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

/// What the caller needs from a specification. Only a strategy may
/// need the normal form just to check the input. A revision has a past.
enum class specification_use { run, formula, strategy, revision };

/// A parsed specification has already bound time. A prepared tree can
/// contain streams named by Tau itself.
enum class specification_source { direct, parsed, prepared };

/// A free variable as written in the revision of can_extend() or update()
/// is checked with the registered definitions the interpreter was built
/// with, which the revision is applied with. Such a revision is not applied.
/// Return false with the reason as a warning in that case.
template <NodeType node>
result<bool> admit_specification(tref input, specification_use use,
	specification_source source = specification_source::direct,
	const rewriter::rules* revision_rules = nullptr);

/// Defined, as the two below, in api.tmpl.h, which run() is instantiated with.
template <NodeType node>
result<bool> check_spec_time(tref input);

template <NodeType node>
result<bool> reserved_stream_refusal(tref written);

/// Null for a term or program set.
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

template <NodeType node>
std::shared_ptr<file_input_stream> find_file_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream);

} // namespace idni::tau_lang

#include "interpreter.tmpl.h"

#endif //__IDNI__TAU__INTERPRETER_H__
