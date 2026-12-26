// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_memory_budget.h
 * @brief The boundary of a unit of work, and the interned tree store under
 * the memory limit.
 *
 * Every tree node the process builds is interned in `bintree<node>::M()` and
 * is freed only by a `bintree<node>::gc()` sweep, so the live node count is
 * what a long-running process actually spends. The store has no limit of its
 * own: it is memory like any other, and counts under the memory limit of the
 * command (`memory-limit`, global_limits.h) at @ref tref_node_bytes a node.
 * A sweep frees what no live tree holds: the interpreter forces one once the
 * store nears the memory limit (@ref tree_store_near_memory_limit,
 * `interpreter::maybe_gc`), whatever its own growth trigger says. A command
 * that reaches the limit all the same stops with the error that names it,
 * as at any other memory it takes.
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

/// Live interned node count.
template <NodeType node>
size_t tref_count() { return tree<node>::m_size(); }

/// Nesting depth of @ref with_budget calls on this thread.
inline int& with_budget_depth() {
	static thread_local int depth = 0;
	return depth;
}

/// Bytes an interned tree node takes, with its share of the store's table:
/// the estimate the memory limit accounts where no measure of the process
/// exists (global_limits.h).
inline constexpr uint64_t tref_node_bytes = 128;

/// The interned tree store in the accounted memory.
template <NodeType node>
uint64_t tree_store_bytes() {
	return (uint64_t)tref_count<node>() * tref_node_bytes;
}

/// Counts the tree store in the memory of every command from now on; once.
/// Each boundary that opens a command calls it before it opens the limits,
/// so the store counts from the first command, whichever boundary opens it.
template <NodeType node>
void count_tree_store() {
	static const bool counted =
		(add_memory_accountant_in_command(tree_store_bytes<node>), true);
	(void)counted;
}

/**
 * @brief Whether the tree store nears the memory limit: its nodes take three
 * quarters of the limit or more. False without a memory limit.
 *
 * A sweep frees the nodes no live tree holds and gives their memory back to
 * the commands that follow, so a store this large is swept whatever the
 * growth trigger of the sweeps says (`interpreter::maybe_gc`), before the
 * limit stops a command over nodes a sweep would have freed.
 */
template <NodeType node>
bool tree_store_near_memory_limit() {
	if (!memory_limit_param) return false;
	const uint64_t limit = uint64_t{ std::min(memory_limit_param,
		memory_limit_max) } << 20;
	return tree_store_bytes<node>() >= limit / 4 * 3;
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
/// the REPL leaves them to the next line (leave_caches_after_limit), and a
/// clear that failed leaves them too. The next command empties them before
/// it starts.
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
/// one that reached its memory limit. Where an allocation failed since the last
/// call, the bdd tables are swept whatever their size, and memory is kept back again.
template <NodeType node>
bool clear_left_after_limit() noexcept {
	const bool ran_out = memory_reserve_given_up();
	if (caches_left_after_limit || ran_out) clear_after_limit<node>();
	// This boundary also runs before independent API calls, REPL commands
	// and interpreter steps. Raw references inside BDD operations are gone.
	if (!caches_left_after_limit) {
		try { collect_bdd_tables(ran_out); }
		catch (const std::bad_alloc&) { /* optional sweep, work may proceed */ }
	}
	if (ran_out) keep_memory_reserve();
	return !caches_left_after_limit;
}

/// What the work that @p stopped ended computed may sit in any cache. To empty
/// them takes long after a large command, so they are left to the next line:
/// the answer and the end of the session come at once. Where memory ran out
/// they are emptied now, as the next line could not be read.
template <NodeType node>
void leave_caches_after_limit(limit_kind stopped) noexcept {
	caches_left_after_limit = true;
	if (stopped == limit_kind::memory) clear_left_after_limit<node>();
}

/**
 * @brief Runs @p f, a unit of work, and gives its result, or the error of
 * what stopped it.
 *
 * @p f must return a `result<T>`. What @p f would have returned cannot carry
 * a failure of its own: an `std::optional<solution>` whose `nullopt` means
 * UNSAT, a `bool` whose `false` means "not equivalent" and a `tref` a caller
 * will dereference are all ordinary returns, so there is no sentinel a
 * failure could ride on without being read as an answer. A failure is the
 * error of the result, and no value.
 *
 * A bdd node table fills during a call: its value is then unknown and is
 * replaced by an error. Only the outermost call recovers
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
 * filled or a time budget ran out during it; an error and no value when a
 * limit stopped it or the call was refused.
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
	using R = std::invoke_result_t<F>;
	count_tree_store<node>();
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
 * @brief Runs @p f, work on an update of a run that anybody who gives the run
 * an input can have written, so that nothing it meets ends the run.
 *
 * Inside a command, a run of the REPL or a step of the api, it works on half
 * of what is left of the limits, and the command has the rest; else it is a
 * command of its own. Work that began at @p began stops update_time_limit_param
 * seconds later as well. Stopped there, or by a bdd node table that filled or a
 * time budget that ran out in it, it gives the error of what stopped it, and no
 * value; what it wrote in the caches is dropped. A limit of the command
 * itself, or its cancellation, ends the command, as anywhere in it.
 * @tparam F A nullary callable returning `result<T>`.
 */
template <NodeType node, typename F>
std::invoke_result_t<F> limited_update(limits_state::clock::time_point began,
	F&& f)
{
	using R = std::invoke_result_t<F>;
	count_tree_store<node>();
	limits_scope here;
	const bool own = limits().depth == 1;
	if (own) {
		limits().boundary_clears = true;
		if (!clear_left_after_limit<node>())
			return limit_result<R>(limit_kind::memory);
		if (const auto k = limits_scope::reached(); k != limit_kind::none)
			return limit_result<R>(k);
	} else check_limits();
	// what the work before the update left is that work's own
	const bool clean = time_budget_exhausted().empty()
		&& !bdd_node_table_exhausted;
	std::optional<limits_state::clock::time_point> until;
	if (update_time_limit_param) until = began + std::chrono::seconds(
		static_cast<std::chrono::seconds::rep>(
			std::min(update_time_limit_param, time_limit_max)));
	limit_kind caught = limit_kind::none;
	std::optional<R> done;
	bool stopped = false;
	{
		limits_share share(own ? 100 : 50, until);
		try {
			done.emplace(f());
			check_limits();
		} catch (const limit_reached& e) { caught = e.kind; }
		catch (const std::bad_alloc&) { caught = limit_kind::memory; }
		catch (...) {
			if (!handling_sat_solver_out_of_memory()) throw;
			caught = limit_kind::memory;
		}
		stopped = share.end();
	}
	// a limit of the command itself, and whoever called it off
	if (!own) {
		if (caught == limit_kind::cancelled)
			reach_limit(limit_kind::cancelled);
		check_limits();
	}
	if (caught != limit_kind::none || stopped || !done) {
		done.reset();
		if (own) here.close();
		clear_after_limit<node>();
		return limit_result<R>(caught != limit_kind::none ? caught
			: limit_kind::time);
	}
	if (!clean || (time_budget_exhausted().empty()
		&& !bdd_node_table_exhausted)) return std::move(*done);
	// an answer is missing in what it computed, as in with_budget
	R failed;
	report why = std::move(*done).report();
	if (!time_budget_exhausted().empty()) {
		hide_superseded_unknowns(why);
		failed.append(std::move(why));
		failed.append(take_time_budget_report());
		failed.error(code::solver_error, take_time_budget_exhausted());
		tree<node>::clear_caches();
	} else {
		failed.append(std::move(why));
		failed.error(code::runtime_error,
			messages::bdd_node_table_exhausted);
	}
	take_bdd_node_table_exhausted<node>();
	return failed;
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
	count_tree_store<node>();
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
	// A bdd node table that filled during the step left unknown values in
	// what it computed (babdd.h reads them as F): the step is no answer,
	// as with_budget refuses a command, and the run writes nothing of it.
	if (time_budget_exhausted().empty()) {
		if (!bdd_node_table_exhausted) return r;
		take_bdd_node_table_exhausted<node>();
		r.error(code::runtime_error, messages::bdd_node_table_exhausted);
		return r;
	}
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
