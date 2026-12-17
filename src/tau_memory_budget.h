// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_memory_budget.h
 * @brief Budget on the interned tree store, measured in nodes.
 *
 * Every tree node the process builds is interned in `bintree<node>::M()` and
 * is freed only by a `bintree<node>::gc()` sweep, so the live node count is
 * what a long-running process actually spends. This file caps it.
 *
 * The cap is checked **on entry** to a unit of work, the outermost call (a
 * call made inside one is part of it), never during it and never
 * after: a call that starts with the store already at its cap is refused
 * before it does anything, and a call that was allowed to start runs to
 * completion and hands back its value even if it ends over the cap. Work that
 * was permitted is never thrown away, and work that cannot be permitted is
 * never paid for.
 *
 * Checking on entry also keeps the node-creation path untouched -- no counter,
 * no branch in `tree<node>::get_raw` -- and means nothing is ever abandoned
 * half-way, so no traversal memo is left holding a partial answer. It needs no
 * state of its own either: the check is a fresh measurement, so a store that
 * drops back under its cap (through `interpreter::maybe_gc`, or because the
 * trees went out of scope) admits the next call with nothing to reset.
 *
 * The consequence, stated plainly: a single call can overshoot the cap without
 * being stopped. What is bounded is the store a call is allowed to *start*
 * from, so growth is caught one call later, not within the call that caused
 * it.
 *
 * Runtime parameter by policy, like every limit in `ltl_aba_limits.h`: the CLI
 * flag, the REPL `set` command and the `api::set_*` setter write the
 * parameter, and the accessor reads it.
 */

#ifndef __IDNI__TAU__TAU_MEMORY_BUDGET_H__
#define __IDNI__TAU__TAU_MEMORY_BUDGET_H__

#include "backends/bdds/babdd.h"
#include "bounded_call.h"
#include "global_limits.h"
#include "logging.h"
#include "tau_diagnostics.h"
#include "tau_tree.h"

#include <atomic>
#include <cstddef>
#include <new>
#include <optional>
#include <string>
#include <utility>

namespace idni::tau_lang {

/**
 * @brief Cap on live interned tree nodes; 0 = unlimited (the default).
 *
 * Runtime parameter by policy: the option `tref-budget` (`--tref-budget`,
 * `set tref-budget`, `TAU_TREF_BUDGET`) and `api::set_tref_budget`. Read
 * through @ref tref_budget.
 */
inline size_t tref_budget_param = 0;

/**
 * @brief Percentage of @ref tref_budget at which the store counts as
 * "approaching the limit" and a sweep is worth forcing.
 *
 * Runtime parameter by policy: the option `tref-budget-soft`
 * (`--tref-budget-soft`, `set tref-budget-soft`, `TAU_TREF_BUDGET_SOFT`) and
 * `api::set_tref_budget_soft_percent`. Default 75. Read through
 * @ref tref_budget_soft_percent.
 */
inline size_t tref_budget_soft_param = 75;

/// Effective node cap (0 = unlimited).
inline size_t tref_budget() { return tref_budget_param; }

/// Effective soft-mark percentage, clamped to 1..100.
inline size_t tref_budget_soft_percent() {
	size_t pct = tref_budget_soft_param;
	if (pct == 0 || pct > 100) {
		static thread_local bool warned = false;
		if (!warned) {
			warned = true;
			TAU_LOG_WARNING << "tref budget soft mark " << pct
				<< " is not a percentage in 1..100; using 75";
		}
		pct = 75;
	}
	return pct;
}

/// Node count at which the store counts as approaching the cap; 0 when
/// unlimited, since there is then nothing to approach.
inline size_t tref_soft_mark() {
	const size_t cap = tref_budget();
	if (!cap) return 0;
	const size_t pct = tref_budget_soft_percent();
	// Multiply first: cap / 100 * pct truncates to 0 for every cap below
	// 100, which would make a small budget never approach itself. Divide
	// first only where multiplying would overflow.
	return cap > (size_t) -1 / pct ? cap / 100 * pct : cap * pct / 100;
}

/// Live interned node count.
template <NodeType node>
size_t tref_count() { return tree<node>::m_size(); }

/// True while the store is at or above the soft mark (never when unlimited).
template <NodeType node>
bool over_tref_soft_mark() {
	const size_t soft = tref_soft_mark();
	return soft && tref_count<node>() >= soft;
}

/// True while the store is at or above the cap (never when unlimited).
template <NodeType node>
bool over_tref_budget() {
	const size_t cap = tref_budget();
	return cap && tref_count<node>() >= cap;
}

/// The message a refusal carries. Built here so every refusal reads alike.
template <NodeType node>
std::string tref_budget_message() {
	return "memory budget exhausted: " + std::to_string(tref_count<node>())
		+ " interned tree nodes against a limit of "
		+ std::to_string(tref_budget())
		+ " (--tref-budget / TAU_TREF_BUDGET)";
}

/// Nesting depth of @ref with_budget calls on this thread.
inline int& with_budget_depth() {
	static thread_local int depth = 0;
	return depth;
}

/// Whether the work in progress on this thread holds the permission of the
/// tree node budget already: a REPL command, which is checked once when it
/// starts, so the api calls it makes are part of it and are not checked
/// again.
inline bool& tref_budget_admitted() {
	static thread_local bool admitted = false;
	return admitted;
}

/// Sets @ref tref_budget_admitted for its lifetime: true for a command that
/// passed the check, false for work inside it that is a command of its own
/// (a step of a run).
struct tref_budget_admission {
	explicit tref_budget_admission(bool admitted)
		: saved(std::exchange(tref_budget_admitted(), admitted)) {}
	~tref_budget_admission() { tref_budget_admitted() = saved; }
	tref_budget_admission(const tref_budget_admission&) = delete;
	tref_budget_admission& operator=(const tref_budget_admission&) = delete;
private:
	bool saved;
};

/// Bytes an interned tree node takes, with its share of the store's table:
/// the estimate the memory limit accounts where no measure of the process
/// exists (global_limits.h).
inline constexpr uint64_t tref_node_bytes = 128;

/// The interned tree store in the accounted memory.
template <NodeType node>
uint64_t tree_store_bytes() {
	return (uint64_t)tref_count<node>() * tref_node_bytes;
}

/**
 * @brief Whether a bdd node table filled since the last boundary; if so,
 * readies the process for the next unit of work.
 *
 * The work that filled the table computed with F in place of the nodes that
 * did not fit (see @ref bdd_node_table_exhausted), and its unknown values may
 * sit in any tree cache. The bdd memos, handle tables and constant caches took
 * no write meanwhile. Emptying the tree caches, lowering the flag and freeing
 * the bdd handles and nodes nothing else holds (collect_bdd_tables) readies
 * the process: the next unit of work fails the same way only if it needs more
 * nodes than the live ones leave free. Call it only where no reference into a
 * cache and no bdd reference outside a handle is held, that is, between units
 * of work.
 */
template <NodeType node>
bool take_bdd_node_table_exhausted() {
	if (!bdd_node_table_exhausted) return false;
	tree<node>::clear_caches();
	bdd_node_table_exhausted = false;
	collect_bdd_tables();
	return true;
}

/// Set when the caches were not emptied after a command a limit stopped:
/// the REPL leaves them to the next line, so that its answer and its end
/// come at once, and a clear that found no memory to list the live nodes
/// leaves them too. The next command empties them before it starts.
inline bool caches_left_after_limit = false;

/**
 * @brief Empties the tree caches after a command a limit stopped, and the
 * budget state the interrupted work left; it throws nothing, since it runs
 * after the boundary caught the limit.
 */
template <NodeType node>
void clear_after_limit() noexcept {
	try {
		take_time_budget_exhausted();
		take_time_budget_report();
		tree<node>::clear_caches();
		caches_left_after_limit = false;
	} catch (...) { caches_left_after_limit = true; }
	bdd_node_table_exhausted = false;
}

/// Empties the caches a stopped command could not, before the next one;
/// false when they still cannot be: the next command is then refused, as
/// one that reached its memory limit.
template <NodeType node>
bool clear_left_after_limit() noexcept {
	if (caches_left_after_limit) clear_after_limit<node>();
	// This boundary also runs before independent API calls, REPL commands
	// and interpreter steps. Raw references inside BDD operations are gone.
	if (!caches_left_after_limit) {
		try { collect_bdd_tables(false); }
		catch (const std::bad_alloc&) { /* optional sweep, work may proceed */ }
	}
	return !caches_left_after_limit;
}

/**
 * @brief Refuses @p f when it is the outermost call, outside a command
 * admitted as a whole (@ref tref_budget_admitted), and the store is already
 * at its cap; runs it otherwise.
 *
 * @p f must return a `result<T>`. A refusal never runs @p f at all, so no
 * value is computed to be thrown away and no report is lost. A call that is
 * allowed to start keeps its value whatever it does to the store: the budget
 * says which calls may begin, not which results are fit to return. So a call
 * made inside it, or inside an admitted command, however far the work has
 * grown the store, is never refused.
 *
 * The refusal is deliberately blind to what @p f would have returned. It has
 * to be: an `std::optional<solution>` whose `nullopt` means UNSAT, a `bool`
 * whose `false` means "not equivalent" and a `tref` a caller will dereference
 * are all ordinary returns, so there is no sentinel a budget failure could
 * ride on without being read as an answer.
 *
 * A bdd node table, in contrast, fills during a call: its value is then
 * unknown and is replaced by an error. Only the outermost call recovers
 * (@ref take_bdd_node_table_exhausted); a nested one leaves the flag up, so
 * its caller cannot turn the failure into an answer either. A call that
 * starts with the flag already up, raised by work outside any boundary, is
 * refused, since that work may have left unknown values in the caches.
 *
 * A time budget (bounded_call.h) that ran out during the outermost call adds
 * its message as a `code::solver_error` to the result and clears the tree
 * caches; one left over from work outside any boundary clears them and
 * hands its reports to the pending report. The outermost call also drains
 * the pending report (tau_diagnostics.h) into its result, as warnings when
 * the result has a value.
 *
 * The call is a command under the time and memory limits (global_limits.h),
 * unless it runs inside one, whose limits it then shares. The outermost
 * call catches the limit its work reaches, and a failed allocation: its
 * result is then the error that names the limit, and no value, and the
 * tree caches the interrupted work may have written are emptied. A call
 * made once a limit of its command is reached does not run.
 *
 * @tparam F A nullary callable returning `result<T>`.
 * @param f The unit of work.
 * @param limited Whether the call is a command under the limits; false for
 * a run, whose steps are each a command (@ref limited_step).
 * @return What @p f returned, with an error added when a bdd node table
 * filled or a time budget ran out during it; an error and no value when the
 * call was refused.
 */
template <NodeType node, typename F>
std::invoke_result_t<F> with_budget(F&& f, bool limited = true) {
	int& depth = with_budget_depth();
	auto exhausted = [] {
		std::invoke_result_t<F> r;
		r.error(code::runtime_error, messages::bdd_node_table_exhausted);
		return r;
	};
	if (depth == 0 && !clear_left_after_limit<node>())
		return limit_result<std::invoke_result_t<F>>(limit_kind::memory);
	if (depth == 0 && take_bdd_node_table_exhausted<node>())
		return exhausted();
	// what work outside any unit left behind, after a budget ran out, may
	// sit in the caches; its reports ride this call's result
	if (depth == 0 && !take_time_budget_exhausted().empty()) {
		note_pending_report(take_time_budget_report());
		tree<node>::clear_caches();
	}
	// Permission is decided once, when the command starts: a call inside
	// it was allowed to start with it.
	if (depth == 0 && !tref_budget_admitted() && over_tref_budget<node>()) {
		std::invoke_result_t<F> refused;
		refused.error(code::runtime_error, tref_budget_message<node>());
		return refused;
	}
	using R = std::invoke_result_t<F>;
	static const bool store_counted =
		(add_memory_accountant_in_command(tree_store_bytes<node>), true);
	(void)store_counted;
	std::optional<limits_scope> limits_here;
	if (limited) limits_here.emplace();
	// whether this call opened the command, so that it is its boundary
	const bool opened = limited && limits().depth == 1;
	// whether the boundary of the command empties the caches after a limit
	const bool boundary_clears = !opened && limits().boundary_clears;
	if (const auto k = limits_scope::reached(); k != limit_kind::none)
		return limit_result<R>(k);
	// The depth comes back down when f leaves by an exception too (cvc5's
	// API throws), or no later call would ever be the outermost.
	struct depth_guard {
		int& d;
		explicit depth_guard(int& counter) : d(counter) { ++d; }
		~depth_guard() { --d; }
	};
	// the limit this call caught; a failed allocation outside a command
	// (a run) has no limits state to note it in
	limit_kind caught = limit_kind::none;
	auto r = [&]() -> R {
		depth_guard inside(depth);
		// an inner call leaves the limit to the outermost, or to the one
		// that opened the command
		if (depth > 1 && !opened) return f();
		try {
			R v = f();
			// The polls of the work check the limits once in a period of
			// calls, and work that blocks without polling (a solver
			// running in this process) ends between two checks: the
			// call checks them when its work returns, so an answer that
			// came after a limit is no answer. This holds inside a
			// command that opened the limits already (the REPL's): it
			// is the call that answers, before the command prints it.
			if (limited) check_limits();
			return v;
		} catch (const limit_reached& e) {
			caught = e.kind;
			return limit_result<R>(e.kind);
		} catch (const std::bad_alloc&) {
			note_memory_exhausted();
			caught = limit_kind::memory;
			return limit_result<R>(limit_kind::memory);
		} catch (...) {
			if (!handling_sat_solver_out_of_memory()) throw;
			note_memory_exhausted();
			caught = limit_kind::memory;
			return limit_result<R>(limit_kind::memory);
		}
	}();
	const limit_kind k = limits_scope::reached() != limit_kind::none
		? limits_scope::reached() : caught;
	// The command ends here: what follows is no work of it, and throws no
	// limit.
	if (opened) limits_here.reset();
	if (depth == 0) append_pending_report(r);
	// A limit reached: what the interrupted work computed may sit in any
	// cache, and nothing it left half done is an answer. The caches are
	// emptied once, here unless the boundary of the command does it.
	if ((depth == 0 || opened) && k != limit_kind::none) {
		if (!boundary_clears) clear_after_limit<node>();
		return limit_result<R>(k);
	}
	// A query that passed its time budget left an answer missing, and what
	// read it computed nothing to trust. The answer is the budget, the last
	// error, after the reports of the children that gave no answer; what
	// the missing answer left undecided keeps its UNKNOWN lines in the
	// report, out of its print.
	if (depth == 0 && !time_budget_exhausted().empty()) {
		hide_superseded_unknowns(r.report());
		r.append(take_time_budget_report());
		r.error(code::solver_error, take_time_budget_exhausted());
		// the caches may hold what was computed from the missing answer
		tree<node>::clear_caches();
		if (bdd_node_table_exhausted) {
			bdd_node_table_exhausted = false;
			collect_bdd_tables();
		}
		return r;
	}
	if (!bdd_node_table_exhausted) return r;
	if (depth == 0) take_bdd_node_table_exhausted<node>();
	r.error(code::runtime_error, messages::bdd_node_table_exhausted);
	return r;
}

/**
 * @brief Runs @p f, a step of a run, as a command of its own under the time
 * and memory limits (global_limits.h), unless it runs inside a command,
 * whose limits it then shares.
 *
 * A limit the step reaches, or a failed allocation, is its result: the
 * error that names the limit, and no value; the tree caches the
 * interrupted step may have written are emptied. A time budget
 * (bounded_call.h) that ran out during the step is its result the same way
 * (a `code::solver_error` naming the budget, and no value), not left for
 * the end of the run.
 * @tparam F A nullary callable returning `result<T>`.
 */
template <NodeType node, typename F>
std::invoke_result_t<F> limited_step(F&& f) {
	using R = std::invoke_result_t<F>;
	limits_scope here;
	if (limits().depth > 1) return f();
	// the step empties the caches after a limit, once
	limits().boundary_clears = true;
	if (!clear_left_after_limit<node>())
		return limit_result<R>(limit_kind::memory);
	if (const auto k = limits_scope::reached(); k != limit_kind::none)
		return limit_result<R>(k);
	R r = [&]() -> R {
		try {
			R v = f();
			// work that returned between two polls is checked here: an
			// answer that came after a limit is no answer
			check_limits();
			return v;
		}
		catch (const limit_reached& e) { return limit_result<R>(e.kind); }
		catch (const std::bad_alloc&) {
			note_memory_exhausted();
			return limit_result<R>(limit_kind::memory);
		} catch (...) {
			if (!handling_sat_solver_out_of_memory()) throw;
			note_memory_exhausted();
			return limit_result<R>(limit_kind::memory);
		}
	}();
	const limit_kind k = limits_scope::reached();
	if (k != limit_kind::none) {
		// the step ends here: what follows throws no limit
		here.close();
		clear_after_limit<node>();
		return limit_result<R>(k);
	}
	// A query of the step that passed its time budget left an answer
	// missing, and the step that read it computed nothing to trust. The
	// run's one with_budget would answer that only when the whole run
	// ends, after every later step was answered from the spent budget
	// (each query then says unknown at once) and written. The step is
	// the boundary: its answer is the budget, as with_budget gives it.
	if (time_budget_exhausted().empty()) return r;
	hide_superseded_unknowns(r.report());
	r.append(take_time_budget_report());
	r.error(code::solver_error, take_time_budget_exhausted());
	// the caches may hold what was computed from the missing answer
	tree<node>::clear_caches();
	if (bdd_node_table_exhausted) {
		bdd_node_table_exhausted = false;
		collect_bdd_tables();
	}
	return r;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_MEMORY_BUDGET_H__
