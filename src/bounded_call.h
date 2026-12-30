// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bounded_call.h
 * @brief Work that may not return, run in a child process under a
 * wall-clock bound.
 *
 * A solver that has no interrupt and whose own resource limits are unsound
 * can still be bounded from outside: the process forks, the child does the
 * work and writes one byte of answer to a pipe, and the parent kills the
 * child when the bound passes. The child is a copy of the process, so the
 * work reads the parent's state as it stood at the fork. A caller may
 * also provide shared storage for a result such as the bits of a model.
 *
 * A bound that passes gives no answer. The owner of the work says so with
 * @ref note_time_budget_exhausted, naming the budget, and the boundary of the
 * unit of work (`with_budget`, the REPL) turns the whole unit into the error
 * that names the budget: whatever read the missing answer computed nothing
 * to trust.
 * A caller that reads a missing answer as "undecided" and nothing else can
 * keep its result with @ref time_budget_handled.
 *
 * Without fork (Windows, wasm), @ref run_bounded calls the work in the
 * process. The caller must enforce any deadline there.
 *
 * Within a command the child also gets what is left of the command's time
 * limit, and the pages it does not share with tau count in the command's
 * memory limit (global_limits.h): when the command reaches either, or its
 * caller cancels it, the child is killed and reaped, and the call throws
 * `limit_reached`.
 */

#ifndef __IDNI__TAU__BOUNDED_CALL_H__
#define __IDNI__TAU__BOUNDED_CALL_H__

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <ratio>
#include <string>
#include <type_traits>
#include <utility>

#include "global_limits.h"
#include "tau_diagnostics.h"

#if !defined(__EMSCRIPTEN__) && !defined(_WIN32)
#define TAU_HAS_BOUNDED_CALL 1
#include "child_processes.h"
#include <cerrno>
#include <csignal>
#include <cstring>
#include <atomic>
#include <new>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif

namespace idni::tau_lang {

/// What @ref run_bounded got from its work: the status, the one-byte answer
/// (meaningful only when `status == done`), the wall-clock seconds spent,
/// and an error that says why when the status is not `done`.
struct bounded_outcome {
	enum kind { done, timed_out, failed } status = failed;
	uint8_t value = 0;
	double seconds = 0;
	diag::report rep;
};

struct bounded_run {
	using clock = std::chrono::steady_clock;
	const clock::time_point start = clock::now();
	bounded_outcome out;

	bounded_outcome finish(bounded_outcome::kind status) {
		out.status = status;
		out.seconds = std::chrono::duration<double>(clock::now() - start).count();
		return std::move(out);
	}
};

#ifdef TAU_HAS_BOUNDED_CALL
/// A number a forked child writes and its parent reads; 0 when it is not asked for or
/// there is no page for it.
struct shared_count {
	std::atomic<uint64_t>* count = nullptr;
	explicit shared_count(bool asked) {
		if (!asked) return;
		void* p = ::mmap(nullptr, sizeof *count, PROT_READ | PROT_WRITE,
			MAP_SHARED | MAP_ANONYMOUS, -1, 0);
		if (p != MAP_FAILED) count = new (p) std::atomic<uint64_t>(0);
	}
	~shared_count() { if (count) ::munmap(count, sizeof *count); }
	shared_count(const shared_count&) = delete;
	shared_count& operator=(const shared_count&) = delete;
	uint64_t value() const { return count ? count->load() : 0; }
};
#endif

/// Whether @ref run_bounded can bound the work it runs.
constexpr bool bounded_calls_available() {
#ifdef TAU_HAS_BOUNDED_CALL
	return true;
#else
	return false;
#endif
}

/// A bound of @ref run_bounded that is none: only the limits of the command
/// bound the child.
inline constexpr uint64_t no_bound_ms = UINT64_MAX;

/// @p now plus @p budget, or time_point::max() when the clock holds no such
/// time point: a budget beyond the clock's range is no bound.
template <class Rep, class Period>
std::chrono::steady_clock::time_point deadline_after(
	std::chrono::steady_clock::time_point now,
	std::chrono::duration<Rep, Period> budget)
{
	using clock = std::chrono::steady_clock;
	static_assert(std::ratio_greater_equal_v<Period, clock::period>,
		"a budget is counted in units no finer than the clock's");
	// compared in the budget's unit, over a count that holds both: in the
	// clock's unit a large budget would overflow before the comparison
	using wide = std::chrono::duration<
		std::common_type_t<Rep, clock::rep>, Period>;
	if (wide(budget) >= std::chrono::duration_cast<wide>(
		clock::time_point::max() - now))
			return clock::time_point::max();
	return now + std::chrono::duration_cast<clock::duration>(budget);
}

/// Thrown by the work of @ref run_bounded in a child that has no answer.
struct no_bounded_answer {};

/**
 * @brief Runs @p work in a child process and waits at most @p timeout_ms
 * milliseconds for its answer.
 *
 * `done` carries the answer; `timed_out` means the child was killed at the
 * bound; `failed` means no child could be made or it died without
 * answering. With no process model, @p work runs in the process. When the
 * command reaches a limit first, the child is killed and reaped, and this
 * throws `limit_reached`.
 * @param work The computation. Only writes to shared storage or the pipe
 * reach the caller from a forked child.
 * @param timeout_ms Wall-clock bound in milliseconds, counted from the call;
 * @ref no_bound_ms for none.
 * @param meanwhile Another way to the answer, on the calling thread while the child
 * works, as spawn_options::meanwhile is: it is given a question to ask now and then,
 * whether the child has answered, and returns true when the child's answer is not needed
 * any more. The child is killed then, and the status is `failed`. A child that ends
 * without an answer (@ref no_bounded_answer) has not answered, and one that would pass
 * the memory limit of the command together with this work is killed: neither ends the
 * work here. With no process model it is not called.
 * @return The outcome, with the answer in `value` when `status == done`.
 */
inline bounded_outcome run_bounded(const std::function<uint8_t()>& work,
	uint64_t timeout_ms,
	const std::function<bool(const std::function<bool()>&)>& meanwhile = {})
{
	bounded_run run;
#ifdef TAU_HAS_BOUNDED_CALL
	using clock = bounded_run::clock;
	int fd[2];
	if (::pipe(fd) != 0) {
		run.out.rep.error(code::io_error, "the pipe to a bounded child "
			"could not be made", {{ label::value, std::strerror(errno) }});
		return run.finish(bounded_outcome::failed);
	}
	const pid_t parent = ::getpid();
	// the bound of the call, or of the command when that ends first
	const command_limits command = command_limits::of_command();
	const auto own = deadline_after(run.start,
		std::chrono::duration<uint64_t, std::milli>(timeout_ms));
	const auto deadline = std::min(own, command.deadline.value_or(own));
	// what a tool of the child holds is no memory of the child
	const shared_count tools(meanwhile && command.memory);
	const pid_t pid = ::fork();
	if (pid < 0) {
		const int e = errno;
		::close(fd[0]); ::close(fd[1]);
		run.out.rep.error(code::runtime_error, "the bounded child could not "
			"be started", {{ label::value, std::strerror(e) }});
		return run.finish(bounded_outcome::failed);
	}
	if (pid == 0) {
		// The child leaves through _exit: no destructor, atexit handler or
		// stream flush of the parent's state runs twice. It must not
		// outlive the parent, killed without a chance to kill it, nor
		// its own bound.
#ifdef __linux__
		::prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
		std::thread([parent, deadline] {
			for (;;) {
				if (::getppid() != parent || (deadline
					!= clock::time_point::max() && clock::now()
						> deadline + std::chrono::seconds(1)))
					::_exit(1);
				std::this_thread::sleep_for(
					std::chrono::milliseconds(100));
			}
		}).detach();
		::close(fd[0]);
		if (tools.count) tool_bytes_told = tools.count;
		// whether the answer is still needed is asked by the parent alone
		answered_another_way = nullptr;
		// The work polls the limits of the command, which the child shares,
		// so it may throw them: they, and a failed allocation, end the
		// child, which never unwinds into the parent's frames.
		uint8_t v = 0;
		try { v = work(); }
		catch (const limit_reached& e) {
			::_exit(e.kind == limit_kind::memory ? 4 : 3);
		}
		catch (const std::bad_alloc&) { ::_exit(4); }
		catch (...) {
			::_exit(handling_sat_solver_out_of_memory() ? 4 : 1);
		}
		ssize_t w;
		do w = ::write(fd[1], &v, 1); while (w < 0 && errno == EINTR);
		::_exit(w == 1 ? 0 : 1);
	}
	::close(fd[1]);
	live_child listed(pid);
	auto end_child = [&](bool answered) {
		::close(fd[0]);
		if (!answered) ::kill(pid, SIGKILL);
		listed.release();
		int st = 0;
		while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
		return st;
	};
	if (meanwhile) {
		bool unneeded;
		try {
			auto measured = clock::now();
			unneeded = meanwhile([&] {
				if (command.memory && clock::now() - measured
					> std::chrono::milliseconds(50))
				{
					measured = clock::now();
					if (command.check(child_memory_bytes(pid, true)
						+ tools.value()) == limit_kind::memory)
							::kill(pid, SIGKILL);
				}
				// the end of the pipe alone is no answer
				int written = 0;
				return ::ioctl(fd[0], FIONREAD, &written) == 0
					&& written > 0; });
		} catch (...) {
			end_child(false);
			throw;
		}
		if (unneeded) {
			end_child(false);
			return run.finish(bounded_outcome::failed);
		}
	}
	// under a memory limit the child is measured every 50 ms, and a
	// call that can be cancelled looks at its token as often
	const int max_wait = command.memory || command.cancel || command.interrupted
		|| answered_another_way ? 50 : INT32_MAX;
	// a measure that fails for want of memory reaches the memory
	// limit; nothing may leave the loop with the child running
	auto check = [&](bool measure_child) {
		try { return command.check(!measure_child ? 0
			: child_memory_bytes(pid, true) + tools.value()); }
		catch (...) { return limit_kind::memory; }
	};
	bool answered = false, timed_out = false;
	limit_kind stopped = limit_kind::none;
	for (;;) {
		// rounded up, so the child is never killed before the bound
		const auto left = deadline == clock::time_point::max() ? max_wait
			: std::chrono::ceil<std::chrono::milliseconds>(
				deadline - clock::now()).count();
		if (left <= 0) {
			timed_out = true;
			if (deadline < own) stopped = limit_kind::time;
			break;
		}
		pollfd p{ fd[0], POLLIN, 0 };
		const int wait = static_cast<int>(std::min<int64_t>(left, max_wait));
		const int n = ::poll(&p, 1, wait);
		if (n > 0) {
			ssize_t r;
			do r = ::read(fd[0], &run.out.value, 1); while (r < 0 && errno == EINTR);
			answered = r == 1;
			break;
		}
		if (n < 0) {
			if (errno == EINTR) continue;
			// the wait failed: a limit of the command passed by then is
			// still the answer
			stopped = check(false);
			break;
		}
		if (answered_another_way && (*answered_another_way)()) {
			end_child(false);
			throw question_answered{};
		}
		// no answer yet: the head of the loop tells whose deadline passed,
		// the call's or the command's
		if (command.cancelled() || (command.interrupted && command.interrupted())) {
			stopped = limit_kind::cancelled;
			break;
		}
		if (command.memory && check(true) == limit_kind::memory) {
			stopped = limit_kind::memory;
			break;
		}
	}
	const int st = end_child(answered);
	if (answered) return run.finish(bounded_outcome::done);
	// the child reached a limit of the command itself, or failed to
	// allocate, which in a command is its memory limit too
	if (stopped == limit_kind::none && WIFEXITED(st) && limits().depth) {
		if (WEXITSTATUS(st) == 3) stopped = limit_kind::time;
		if (WEXITSTATUS(st) == 4) stopped = limit_kind::memory;
	}
	if (stopped != limit_kind::none) reach_limit(stopped);
	if (timed_out) {
		// attr_in takes size_t, and uint64_t is another type on macOS
		static_assert(sizeof(size_t) >= sizeof(uint64_t));
		run.out.rep.error(code::runtime_error, "the bounded child was killed "
			"at its bound (ms)",
			{{ label::timeout, static_cast<size_t>(timeout_ms) }});
		return run.finish(bounded_outcome::timed_out);
	}
	// a shell's convention: a signal shows as 128 plus its number
	const int status = WIFSIGNALED(st) ? 128 + WTERMSIG(st)
		: WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	run.out.rep.error(code::runtime_error, "the bounded child ended without "
		"an answer", {{ label::exit_code, status }});
	return run.finish(bounded_outcome::failed);
#else
	(void)timeout_ms, (void)meanwhile;
	try { run.out.value = work(); }
	catch (const no_bounded_answer&) { return run.finish(bounded_outcome::failed); }
	return run.finish(bounded_outcome::done);
#endif
}

/// The answer of two ways to one question that came first: @ref here from this
/// process, or else the byte @ref beside of the child process.
template <typename Answer>
struct first_answer {
	std::optional<Answer> here;
	uint8_t beside = 0;
};

/**
 * @brief The answer of @p here or of @p beside, whichever ends first, where both
 * answer the same question.
 *
 * Neither is the faster one on every question, and the question does not show
 * which. @p here is asked alone for its first @p alone checks of the limits
 * (check_limits), then from the start again while a child process runs
 * @p beside. The child holds up nothing here, and its messages are not shown.
 * Without an answer of it @p here goes on as if it were alone. Where there are
 * no child processes, @p beside is asked in this one and @p here waits. What @p here
 * remembers must not hold anything of work that was stopped.
 * @param settles whether an answer of @p here stands though its work was told
 * to stop: work that must not throw ends early without one
 */
template <typename Here, typename Settles>
auto first_of(const Here& here, const Settles& settles, size_t alone,
	const std::function<uint8_t()>& beside)
	-> first_answer<std::invoke_result_t<const Here&>>
{
	first_answer<std::invoke_result_t<const Here&>> r;
	// This question may stand beside another way to the answer of a larger one.
	const auto* const around = answered_another_way;
	auto not_needed = [around] { return around && (*around)(); };
	auto ask_until = [&](const std::function<bool()>& ended) {
		const std::function<bool()> either = [&] { return not_needed() || ended(); };
		const question_answered_scope stop(either);
		try { r.here.emplace(here()); }
		catch (const question_answered&) { if (not_needed()) throw; }
		if (r.here && !settles(*r.here) && either()) r.here.reset();
		return r.here.has_value();
	};
	size_t checks = 0;
	if (ask_until([&] { return ++checks > alone; })) return r;
	const auto asked = run_bounded(beside, no_bound_ms, ask_until);
	if (r.here) return r;
	if (asked.status == bounded_outcome::done) r.beside = asked.value;
	else r.here.emplace(here());
	return r;
}

/// The message of the first budget that ran out in the current unit of
/// work; empty when none did.
inline std::string& time_budget_exhausted() {
	static std::string message;
	return message;
}

/// The reports of the work that ran past its budgets in the current unit of
/// work, which say why: for example the error of a child killed at its bound.
inline diag::report& time_budget_report() {
	static diag::report rep;
	return rep;
}

/// Whether the budget of @ref time_budget_exhausted was the asking
/// algebra's own bound rather than a deadline shared with it.
inline bool& time_budget_own_bound() {
	static bool own = false;
	return own;
}

/// Records that work ran past its time budget, described by @p message, and
/// why, in @p detail; the first message of a unit of work is kept, later
/// ones are dropped, and every detail is kept. @p own_bound says whether
/// the budget was the algebra's own bound; it is kept with the message.
inline void note_time_budget_exhausted(std::string message,
	diag::report detail = {}, bool own_bound = false)
{
	if (time_budget_exhausted().empty()) {
		time_budget_exhausted() = std::move(message);
		time_budget_own_bound() = own_bound;
	}
	time_budget_report().append(std::move(detail));
}

/// Returns and clears the message of @ref time_budget_exhausted.
inline std::string take_time_budget_exhausted() {
	std::string m;
	m.swap(time_budget_exhausted());
	return m;
}

/// Returns and clears @ref time_budget_report.
inline diag::report take_time_budget_report() {
	diag::report r = std::move(time_budget_report());
	time_budget_report() = diag::report{};
	return r;
}

/// While set, the deadline every bounded question asked shares, in place
/// of each question's own budget.
inline std::optional<std::chrono::steady_clock::time_point>& shared_deadline() {
	static std::optional<std::chrono::steady_clock::time_point> deadline;
	return deadline;
}

/// While a deadline is shared, the most any one question asked may take.
inline std::chrono::steady_clock::duration& shared_question_budget() {
	static std::chrono::steady_clock::duration budget{};
	return budget;
}

/// When a question with a budget of @p budget, asked now, runs out; in a
/// scope that shares a deadline, that deadline, or the scope's own budget
/// of one question when that ends first. A budget beyond the clock's range
/// is no bound (time_point::max()).
template <class Rep, class Period>
std::chrono::steady_clock::time_point budget_deadline(
	std::chrono::duration<Rep, Period> budget)
{
	const auto now = std::chrono::steady_clock::now();
	const auto& shared = shared_deadline();
	if (!shared) return deadline_after(now, budget);
	return std::min(*shared, deadline_after(now, shared_question_budget()));
}

/**
 * @brief Keeps the budgets that run out in its scope from reaching the
 * boundary of the unit of work; with a `share`d budget, the questions asked
 * in it all end by the time that budget, counted from the scope's opening,
 * passes, and each takes at most `per_question`.
 *
 * Only for a caller that reads every missing answer in its scope as
 * "undecided" and derives no verdict from it; what ran out before the scope
 * opened still reaches the boundary.
 */
struct time_budget_handled {
	using duration = std::chrono::steady_clock::duration;
	std::string outer = take_time_budget_exhausted();
	bool outer_own = time_budget_own_bound();
	diag::report outer_report = take_time_budget_report();
	std::optional<std::chrono::steady_clock::time_point> outer_deadline
		= shared_deadline();
	duration outer_question = shared_question_budget();
	/// Takes over the budget state of the enclosing scope; @p share, when
	/// given, opens a shared deadline that far from now, and @p per_question
	/// (default: @p share) caps each question within it.
	explicit time_budget_handled(std::optional<duration> share = {},
		std::optional<duration> per_question = {})
	{
		if (!share) return;
		shared_deadline() = std::chrono::steady_clock::now() + *share;
		shared_question_budget() = per_question.value_or(*share);
	}
	time_budget_handled(const time_budget_handled&) = delete;
	time_budget_handled& operator=(const time_budget_handled&) = delete;
	/// Whether a budget ran out in the scope so far.
	bool ran_out() const { return !time_budget_exhausted().empty(); }
	/// Whether the first budget that ran out in the scope was the algebra's
	/// own bound.
	bool own_bound() const { return ran_out() && time_budget_own_bound(); }
	/// Restores the enclosing scope's budget state. The message of what ran
	/// out here is dropped, since the caller reads its missing answers as
	/// "undecided"; the reports go to the pending report, which the boundary
	/// of the unit of work appends to its result.
	~time_budget_handled() {
		time_budget_exhausted() = std::move(outer);
		time_budget_own_bound() = outer_own;
		// a destructor may run while a limit unwinds: a report that does
		// not fit is dropped, never thrown
		try { note_pending_report(take_time_budget_report()); }
		catch (...) {}
		time_budget_report() = std::move(outer_report);
		shared_deadline() = outer_deadline;
		shared_question_budget() = outer_question;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOUNDED_CALL_H__
