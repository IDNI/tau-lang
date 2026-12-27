// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file global_limits.h
 * @brief The two limits a user sets on a command, and the only ones that
 * stop a decision: `time-limit` (seconds) and `memory-limit` (MB). Neither
 * has a default.
 *
 * A caller can give one call limits of its own, and a token that cancels it
 * from another thread (@ref call_limits, @ref with_limits). A cancelled call
 * ends where a limit would end it, and says that it was cancelled.
 *
 * A command is the unit of work: a REPL command, an api call made outside
 * any other (`with_budget`), the setup of a run or one of its steps. Its
 * @ref limits_scope opens the deadline and the memory budget, and the api
 * calls inside it share them. The work checks them through
 * @ref poll_limits, which the tree store calls for every node it builds and
 * the BDDs for theirs; the waits on a child process (a Spot tool, a forked
 * solver question) check them every 50 ms and kill the child at a limit. A
 * limit found reached throws @ref limit_reached, as a failed allocation
 * throws std::bad_alloc (in cvc5's SAT solver an exception of its own,
 * @ref handling_sat_solver_out_of_memory); the boundary of the command
 * catches both, empties the caches the interrupted work may have written,
 * and answers "time limit reached" or "memory limit reached" in place of a
 * verdict. A command that stays within both limits gives its answer,
 * however long it takes.
 *
 * The time of a command counts from when tau starts to read it. The REPL
 * reads a whole line before any of its commands runs, and charges each
 * command its share of that reading (@ref reading_share,
 * @ref limits_reading); an api call reads its text inside its own scope.
 *
 * The memory of a command is what it adds to what tau held when it started,
 * and all of the child it waits on. It is measured
 * - Linux: by the resident pages of tau that no file backs
 *   (/proc/self/statm); of a tool it runs the same, of a forked child the
 *   pages it does not share with tau (/proc/PID/smaps_rollup);
 * - macOS: by the physical footprint (task_info, proc_pid_rusage);
 * - Windows: by the private bytes (GetProcessMemoryInfo);
 * - wasm: by the bytes allocated on the heap (mallinfo);
 * - elsewhere: by the accounted bytes alone.
 * On every platform the tables tau sizes itself (the BDDs, the tree store)
 * are accounted, and what a command adds is never less than what it adds
 * to them (@ref memory_added). A limit on what a command adds, not on what
 * tau holds, leaves a session usable after a command that reached it: tau
 * does not give back all the memory such a command took.
 */

#ifndef __IDNI__TAU__GLOBAL_LIMITS_H__
#define __IDNI__TAU__GLOBAL_LIMITS_H__

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "tau_diagnostics.h"

#if __has_include(<cxxabi.h>) && !defined(__EMSCRIPTEN__)
#include <cxxabi.h>
#include <typeinfo>
#define TAU_EXCEPTION_TYPE_NAME
#endif

#if defined(__EMSCRIPTEN__)
#include <malloc.h>
#elif defined(_WIN32) && !defined(__CYGWIN__)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <libproc.h>
#include <mach/mach.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#else
#include <sys/types.h>
#endif

namespace idni::tau_lang {

/**
 * @brief The time limit of a command, in seconds; 0 sets none, the default.
 *
 * Runtime parameter by policy (`--time-limit`, REPL `set time-limit`,
 * `api::set_time_limit`, TAU_TIME_LIMIT). At most @ref time_limit_max.
 */
inline size_t time_limit_param = 0;

/**
 * @brief The time an update of a run may take, in seconds; 0 sets none, the
 * default. One that takes longer is refused, and the run goes on
 * (limited_update).
 *
 * Runtime parameter by policy (`--update-time-limit`, REPL `set
 * update-time-limit`, `api::set_update_time_limit`,
 * TAU_UPDATE_TIME_LIMIT). At most @ref time_limit_max.
 */
inline size_t update_time_limit_param = 0;

/**
 * @brief The memory limit of a command, in MB (2^20 bytes); 0 sets none,
 * the default.
 *
 * Runtime parameter by policy (`--memory-limit`, REPL `set memory-limit`,
 * `api::set_memory_limit`, TAU_MEMORY_LIMIT). At most
 * @ref memory_limit_max.
 */
inline size_t memory_limit_param = 0;

/// Largest time limit: a year of seconds; a larger value is clamped.
inline constexpr size_t time_limit_max = size_t{366} * 86400;
/// Largest memory limit: 2^30 MB (an exabyte); a larger value is clamped.
inline constexpr size_t memory_limit_max = size_t{1} << 30;

/// Which limit stopped a command, or that its caller cancelled it.
enum class limit_kind : uint8_t { none, time, memory, cancelled };

/**
 * @brief What a caller cancels a call with: cancel() may run on any thread
 * while the call works, and before it. One token can serve several calls, and
 * each of them ends; a cancelled token stays cancelled.
 */
struct cancel_token {
	/// Asks the calls that hold this token to end.
	void cancel() noexcept { asked.store(true, std::memory_order_relaxed); }
	/// Whether cancel() was called.
	bool is_cancelled() const noexcept {
		return asked.load(std::memory_order_relaxed);
	}
private:
	std::atomic<bool> asked{ false };
};

/// The limits of one call (@ref with_limits).
struct call_limits {
	/// The time the call may take, 0 for no limit; unset, the time-limit
	/// option.
	std::optional<std::chrono::milliseconds> time = std::nullopt;
	/// The MB the call may add, 0 for no limit; unset, the memory-limit
	/// option.
	std::optional<size_t> memory_mb = std::nullopt;
	/// What cancels the call; null when nothing does.
	std::shared_ptr<const cancel_token> cancel = nullptr;
	/// Asked on the thread of the call whenever the call checks its limits;
	/// true ends it as cancel does. For a host that must look for a signal
	/// itself: no question is moved to a child process for it, so one a
	/// solver works on ends first. Null when there is none.
	bool (*interrupted)() = nullptr;
};

/// The limits the calls of this thread are made with; null for the options.
inline const call_limits*& limits_of_call() {
	static thread_local const call_limits* given = nullptr;
	return given;
}

/// Makes the calls of this thread with @p given while it lives. A command
/// that is open already keeps its own limits.
struct call_limits_scope {
	explicit call_limits_scope(const call_limits& given)
		: outer(std::exchange(limits_of_call(), &given)) {}
	~call_limits_scope() { limits_of_call() = outer; }
	call_limits_scope(const call_limits_scope&) = delete;
	call_limits_scope& operator=(const call_limits_scope&) = delete;
private:
	const call_limits* outer;
};

/**
 * @brief Makes one api call, @p f, under the limits @p given in place of the
 * time-limit and memory-limit options.
 *
 * `with_limits(l, [&] { return api<node>::sat(spec); })`. A call that a
 * limit or its token stops gives an error and no value, as under the
 * options. Of a run made in one call (api::run) the limits hold for each
 * step.
 */
template <typename F>
std::invoke_result_t<F> with_limits(const call_limits& given, F&& f) {
	call_limits_scope scope(given);
	return f();
}

/// The time limit a command that starts now has; zero for none.
inline std::chrono::milliseconds command_time_limit() {
	const auto most = std::chrono::milliseconds(std::chrono::seconds(
		static_cast<std::chrono::seconds::rep>(time_limit_max)));
	if (const auto* given = limits_of_call(); given && given->time)
		return std::clamp(*given->time, std::chrono::milliseconds(0), most);
	return std::chrono::milliseconds(std::chrono::seconds(
		static_cast<std::chrono::seconds::rep>(
			std::min(time_limit_param, time_limit_max))));
}

/// The memory limit in MB a command that starts now has; 0 for none.
inline size_t command_memory_limit() {
	const auto* given = limits_of_call();
	return std::min(given && given->memory_mb ? *given->memory_mb
		: memory_limit_param, memory_limit_max);
}

/// The answer of a cancelled command.
inline constexpr std::string_view cancelled_message = "the call was cancelled";

/// The answer of a command a limit stopped. A failed allocation stops a
/// command as its memory limit does, also with no limit set: then no limit
/// was reached, and the answer says that the machine ran out of memory.
/// A limit is named by its option and its value, as the one who meets it may
/// not be the one who set it (an environment variable, a script).
inline std::string limit_message(limit_kind k) {
	if (k == limit_kind::cancelled) return std::string(cancelled_message);
	if (k == limit_kind::memory) {
		const size_t mb = command_memory_limit();
		return mb ? "memory limit reached (memory-limit, "
				+ std::to_string(mb) + " MB)"
			: std::string("the machine ran out of memory");
	}
	const auto ms = command_time_limit().count();
	if (!ms) return "time limit reached";
	return "time limit reached (time-limit, " + (ms % 1000
		? std::to_string(ms) + " ms)" : std::to_string(ms / 1000) + " s)");
}

/// Thrown where the work finds a limit reached; the boundary of the
/// command catches it. No exception type of the standard library, so that
/// no handler of one takes it.
struct limit_reached { limit_kind kind; };

struct spent_bv_questions;

/// The limits of the command a thread runs.
struct limits_state {
	using clock = std::chrono::steady_clock;
	/// Open @ref limits_scope s; none outside a command.
	int depth = 0;
	/// When the time limit is reached; `max()` without one.
	clock::time_point deadline = clock::time_point::max();
	/// The bytes the command may add; 0 without a memory limit.
	uint64_t memory = 0;
	/// What cancels the command; null when nothing does. The caller of the
	/// command holds the token while it runs (call_limits).
	const cancel_token* cancel = nullptr;
	/// call_limits::interrupted; null when there is none.
	bool (*interrupted)() = nullptr;
	/// What the process held, by its platform's measure, and what its
	/// tables accounted for when the command started.
	uint64_t process_start = 0, accounted_start = 0;
	/// The limit reached so far; it stays reached until the command ends.
	limit_kind reached = limit_kind::none;
	/// Per-question timeouts belong to the same outer scope as the limits.
	/// Allocated only when a bitvector question spends its own allowance.
	std::shared_ptr<spent_bv_questions> spent_bv;
	/// The memory is measured again from then on.
	clock::time_point next_measure{};
	/// Whether the boundary that opened the command empties the caches
	/// after a limit, as the REPL's and a run step's do: the api call that
	/// caught the limit inside then leaves it to that boundary.
	bool boundary_clears = false;
};

/// The limits of this thread's command.
inline limits_state& limits() {
	static thread_local limits_state s;
	return s;
}

// ── the reading of a command ────────────────────────────────────────────

/**
 * @brief The time the next command of this thread spent being read before
 * its scope opens. The outermost @ref limits_scope that opens next takes
 * it, and starts the clock of its command that much earlier.
 */
inline limits_state::clock::duration& limits_spent_reading() {
	static thread_local limits_state::clock::duration spent{};
	return spent;
}

/**
 * @brief Charges @p read, the time reading the text of a command took, to
 * the next command this thread opens, while it lives
 * (@ref limits_spent_reading). A reading no command took by its end, as
 * for a `run` that opened none, is no later command's.
 */
struct limits_reading {
	explicit limits_reading(limits_state::clock::duration read) {
		limits_spent_reading() = read;
	}
	~limits_reading() { limits_spent_reading() = {}; }
	limits_reading(const limits_reading&) = delete;
	limits_reading& operator=(const limits_reading&) = delete;
};

/**
 * @brief The sum of @p lengths, the denominator of reading_share (0 when
 * @p lengths tells none: a count other than @p count). A line of many
 * commands computes it once, not once per command.
 */
inline long double reading_total(const std::vector<size_t>& lengths,
	size_t count)
{
	long double total = 0;
	if (lengths.size() == count)
		for (size_t n : lengths) total += static_cast<long double>(n);
	return total;
}

/**
 * @brief The share of @p read, the time the parser took to read a line of
 * @p count commands whose texts are @p lengths characters long, that
 * counts in the time of command @p i of the line (0 for the first).
 *
 * The parser reads a line in one pass, before any of its commands runs,
 * and tells no command's own time. Each command is charged in proportion
 * to the length of its text: no command counts the reading of another's
 * text, and every moment of the reading is one command's. Equal shares
 * when @p lengths tells none (a count other than @p count, or no text).
 */
inline limits_state::clock::duration reading_share(
	limits_state::clock::duration read,
	const std::vector<size_t>& lengths, size_t i, size_t count,
	const long double total)
{
	using duration = limits_state::clock::duration;
	if (read <= duration::zero() || i >= count) return duration::zero();
	const long double part = total > 0
		? static_cast<long double>(lengths[i]) / total
		: 1.0L / static_cast<long double>(count);
	return duration(static_cast<duration::rep>(std::llround(
		static_cast<long double>(read.count()) * part)));
}

/// The share of command @p i when the total is not at hand (once per line).
inline limits_state::clock::duration reading_share(
	limits_state::clock::duration read,
	const std::vector<size_t>& lengths, size_t i, size_t count)
{
	return reading_share(read, lengths, i, count,
		reading_total(lengths, count));
}

// ── measuring memory ────────────────────────────────────────────────────

/// Bytes tables of tau hold that no accountant function tells.
inline std::atomic<uint64_t>& accounted_bytes() {
	static std::atomic<uint64_t> bytes{ 0 };
	return bytes;
}

/// The other accounted tables: functions that tell their bytes.
inline std::vector<uint64_t (*)()>& memory_accountants() {
	static std::vector<uint64_t (*)()> fs;
	return fs;
}

/// Guards @ref memory_accountants.
inline std::mutex& memory_accountants_mutex() {
	static std::mutex m;
	return m;
}

/// Counts the bytes @p f tells in the accounted memory; once per function.
inline void add_memory_accountant(uint64_t (*f)()) {
	std::lock_guard lock(memory_accountants_mutex());
	auto& fs = memory_accountants();
	if (std::find(fs.begin(), fs.end(), f) == fs.end()) fs.push_back(f);
}

/// The bytes the tables of tau account for.
inline uint64_t accounted_memory_bytes() {
	uint64_t n = accounted_bytes().load(std::memory_order_relaxed);
	std::lock_guard lock(memory_accountants_mutex());
	for (auto f : memory_accountants()) n += f();
	return n;
}

/// Counts the bytes @p f tells in the accounted memory, as
/// @ref add_memory_accountant does, where a command may be running already.
/// The bytes @p f tells on its first registration were held before the
/// command could add them: they go to the baseline of the command, so the
/// command's limit is the same whether or not it was the first to register
/// @p f.
inline void add_memory_accountant_in_command(uint64_t (*f)()) {
	{
		std::lock_guard lock(memory_accountants_mutex());
		auto& fs = memory_accountants();
		if (std::find(fs.begin(), fs.end(), f) != fs.end()) return;
		fs.push_back(f);
	}
	auto& s = limits();
	if (s.depth && s.memory) s.accounted_start += f();
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
/// The text of /proc file @p path, at most @p cap bytes; empty on failure.
inline std::string read_proc_file(const char* path, size_t cap = 4096) {
	std::string text;
	const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return text;
	text.resize(cap);
	size_t got = 0;
	while (got < cap) {
		const ssize_t n = ::read(fd, text.data() + got, cap - got);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		got += (size_t)n;
	}
	::close(fd);
	text.resize(got);
	return text;
}

/// The resident bytes of the process whose statm is at @p path that no
/// file backs: the pages of its code and of the libraries it loads, which
/// it maps as it first runs them, are not memory a command took.
inline uint64_t statm_resident_bytes(const char* path) {
	const std::string text = read_proc_file(path, 256);
	unsigned long long size = 0, resident = 0, shared = 0;
	if (std::sscanf(text.c_str(), "%llu %llu %llu", &size, &resident,
		&shared) != 3) return 0;
	const long page = ::sysconf(_SC_PAGESIZE);
	return (uint64_t)(resident > shared ? resident - shared : 0)
		* (uint64_t)(page > 0 ? page : 4096);
}

/// The private dirty bytes, and the swapped ones, of the process whose
/// smaps_rollup is at @p path: what a forked child wrote and does not share
/// with its parent. Its clean private pages are code and data of files it
/// maps as it first runs them, not memory it took.
inline uint64_t smaps_private_bytes(const char* path) {
	const std::string text = read_proc_file(path);
	uint64_t kb = 0;
	for (const char* key : { "\nPrivate_Dirty:", "\nSwap:" }) {
		const size_t at = text.find(key);
		if (at == std::string::npos) continue;
		kb += std::strtoull(text.c_str() + at + std::strlen(key),
			nullptr, 10);
	}
	return kb << 10;
}
#endif

#if defined(_WIN32) && !defined(__CYGWIN__) && !defined(__EMSCRIPTEN__)
/// The private bytes of the process @p h; 0 when they cannot be read.
inline uint64_t windows_private_bytes(HANDLE h) {
	// K32GetProcessMemoryInfo is in kernel32 since Windows 7: looked up, so
	// that no import library is needed
	using get_info = BOOL (WINAPI*)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
	static const get_info get = [] {
		HMODULE k = ::GetModuleHandleA("kernel32.dll");
		if (!k) return get_info{};
		return reinterpret_cast<get_info>(reinterpret_cast<void (*)()>(
			::GetProcAddress(k, "K32GetProcessMemoryInfo")));
	}();
	if (!get) return 0;
	PROCESS_MEMORY_COUNTERS_EX pmc{};
	pmc.cb = sizeof pmc;
	if (!get(h, reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&pmc), sizeof pmc))
		return 0;
	return (uint64_t)pmc.PrivateUsage;
}
#endif

/// The bytes the process holds by the measure of its platform; 0 where
/// there is none.
inline uint64_t process_memory_bytes() {
#if defined(__EMSCRIPTEN__)
	// the heap of a 32-bit wasm memory: at most 4 GB
	return (uint64_t)(uint32_t)::mallinfo().uordblks;
#elif defined(_WIN32) && !defined(__CYGWIN__)
	return windows_private_bytes(::GetCurrentProcess());
#elif defined(__APPLE__)
	task_vm_info_data_t info{};
	mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
	if (::task_info(::mach_task_self(), TASK_VM_INFO,
		reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
			return 0;
	return (uint64_t)info.phys_footprint;
#elif defined(__linux__)
	return statm_resident_bytes("/proc/self/statm");
#else
	return 0;
#endif
}

/// The bytes the process added since it held @p process_start by its
/// platform's measure and its tables accounted for @p accounted_start: the
/// growth of the process, and never less than that of its tables.
inline uint64_t memory_added(uint64_t process_start,
	uint64_t accounted_start)
{
	const uint64_t p = process_memory_bytes(), a = accounted_memory_bytes();
	return std::max(p > process_start ? p - process_start : uint64_t{0},
		a > accounted_start ? a - accounted_start : uint64_t{0});
}

#if !defined(__EMSCRIPTEN__) && !(defined(_WIN32) && !defined(__CYGWIN__))
/**
 * @brief The bytes child @p pid holds that tau does not: all of a tool it
 * runs, and of a @p forked copy of itself the pages it does not share.
 * @return The bytes; 0 when they cannot be read.
 */
inline uint64_t child_memory_bytes(pid_t pid, bool forked) {
#if defined(__APPLE__)
	(void)forked; // the footprint counts only what the child owns
	rusage_info_v2 ri{};
	if (::proc_pid_rusage(pid, RUSAGE_INFO_V2,
		reinterpret_cast<rusage_info_t*>(&ri)) != 0) return 0;
	return (uint64_t)ri.ri_phys_footprint;
#elif defined(__linux__)
	const std::string dir = "/proc/" + std::to_string(pid);
	return forked ? smaps_private_bytes((dir + "/smaps_rollup").c_str())
		: statm_resident_bytes((dir + "/statm").c_str());
#else
	(void)pid; (void)forked;
	return 0;
#endif
}
#endif

// ── the command and its checks ──────────────────────────────────────────

/// How many polls pass between two checks of the limits. A check reads the
/// clock once (the memory is measured at most every 20 ms), so a short period
/// costs little where the work polls densely, and keeps a stretch that polls
/// sparsely within its limit: at 4096, a quantifier elimination that polled
/// about every 35 ms ran 145 s past a 10 s limit before the next check.
inline constexpr uint32_t limits_poll_period = 32;
/// Polls left before the next check.
inline thread_local constinit uint32_t limits_countdown = limits_poll_period;

/// Whether a command of this process reached a limit. Such a process may
/// hold a large store, and ends without destroying it (main.cpp).
inline std::atomic<bool>& limit_reached_in_process() {
	static std::atomic<bool> reached{ false };
	return reached;
}

/// Notes limit @p k reached in @p s, unless one already is.
inline void note_limit(limits_state& s, limit_kind k) {
	if (s.reached == limit_kind::none) s.reached = k;
	limit_reached_in_process() = true;
}

/// Notes limit @p k reached, unless one already is, and throws it.
[[noreturn]] inline void reach_limit(limit_kind k) {
	auto& s = limits();
	note_limit(s, k);
	throw limit_reached{ s.reached };
}

/// Notes the memory limit reached when an allocation failed in a command.
inline void note_memory_exhausted() {
	auto& s = limits();
	if (s.depth) note_limit(s, limit_kind::memory);
}

/// Memory the program keeps back for what follows a failed allocation: the first
/// part lets the work reach its next check, the second is for the end of the work,
/// its answer and the emptying of the caches. A process that never calls
/// @ref keep_memory_reserve keeps none.
inline std::atomic<void*> memory_reserve[2]{};

/// Whether an allocation failed, on any thread, since the reserve was last kept:
/// the memory limit of the command is then reached (@ref check_limits).
inline std::atomic<bool> allocation_failed{ false };

/// Whether a line is read outside a command, where no check ends the work.
inline thread_local bool reading_line = false;

/// What operator new calls when an allocation fails. The first failure gives up the
/// first part of the reserve, and the allocation is tried again. The next one, or one
/// larger than that part, gives up the second part and fails, and so does the first
/// while a line is read.
inline void give_up_memory_reserve() {
	allocation_failed = true;
	void* const first = memory_reserve[0].exchange(nullptr);
	std::free(first);
	if (first && (!reading_line || limits().depth)) return;
	std::free(memory_reserve[1].exchange(nullptr));
	throw std::bad_alloc();
}

/// Whether the program gave up a part of its reserve and has not taken it back.
inline bool memory_reserve_given_up() noexcept {
	return std::get_new_handler() == give_up_memory_reserve
		&& !(memory_reserve[0] && memory_reserve[1]);
}

/// Keeps the reserve, for the first time or again; what there is no memory for is
/// not kept.
inline void keep_memory_reserve() noexcept {
	std::set_new_handler(give_up_memory_reserve);
	for (auto& part : memory_reserve)
		if (!part) part = std::malloc(size_t{ 16 } << 20);
	allocation_failed = false;
}

/**
 * @brief Whether the exception being handled is the failed allocation of
 * MiniSat, the SAT solver inside cvc5, which throws an exception of its own
 * when realloc fails.
 *
 * MiniSat's Minisat::OutOfMemoryException (BVMinisat has one too) derives
 * from no standard exception and cvc5's API passes it on, so a boundary
 * that caught std::bad_alloc alone let it end the process. cvc5's installed
 * headers do not declare it: it is recognized by the name of its type,
 * where the ABI gives that name (not with MSVC, nor in WebAssembly).
 *
 * Call it only inside a catch handler.
 */
inline bool handling_sat_solver_out_of_memory() noexcept {
#ifdef TAU_EXCEPTION_TYPE_NAME
	const std::type_info* t = abi::__cxa_current_exception_type();
	if (!t) return false;
	const std::string_view name = t->name();
	return name.starts_with("N4cvc5")
		&& name.ends_with("20OutOfMemoryExceptionE");
#else
	return false;
#endif
}

/// Thrown by @ref check_limits when the work is not needed any more, since
/// the question it is for has its answer another way (question_answered_scope).
struct question_answered {};

/// Whether the question the work of this thread is for has its answer another
/// way, nullptr when no other way is asked.
inline thread_local const std::function<bool()>* answered_another_way = nullptr;

/// Sets answered_another_way for its lifetime.
struct question_answered_scope {
	const std::function<bool()>* outer = answered_another_way;
	explicit question_answered_scope(const std::function<bool()>& asked) {
		answered_another_way = &asked; }
	~question_answered_scope() { answered_another_way = outer; }
	question_answered_scope(const question_answered_scope&) = delete;
	question_answered_scope& operator=(const question_answered_scope&)
		= delete;
};

/// Checks both limits of the command now; throws @ref limit_reached when
/// one is reached, and again at every check of the command after it.
/// Outside a command it does nothing, and so while an exception unwinds the
/// stack: a destructor that checks would end the process by throwing. The
/// memory is measured at most every 20 ms.
inline void check_limits() {
	auto& s = limits();
	if (std::uncaught_exceptions()) return;
	if (answered_another_way && (*answered_another_way)())
		throw question_answered{};
	if (!s.depth) return;
	if (s.reached != limit_kind::none) throw limit_reached{ s.reached };
	if (allocation_failed) reach_limit(limit_kind::memory);
	if ((s.cancel && s.cancel->is_cancelled())
		|| (s.interrupted && s.interrupted()))
			reach_limit(limit_kind::cancelled);
	if (s.deadline == limits_state::clock::time_point::max() && !s.memory)
		return;
	const auto now = limits_state::clock::now();
	if (now >= s.deadline) reach_limit(limit_kind::time);
	if (s.memory && now >= s.next_measure) {
		s.next_measure = now + std::chrono::milliseconds(20);
		if (memory_added(s.process_start, s.accounted_start) > s.memory)
			reach_limit(limit_kind::memory);
	}
}

/// What the work calls as it goes: every @ref limits_poll_period calls,
/// @ref check_limits.
inline void poll_limits() {
	if (--limits_countdown) return;
	limits_countdown = limits_poll_period;
	check_limits();
}

/// Whether a limit of the command is reached now, noted as reached as
/// @ref check_limits notes it, but without throwing: for code an exception
/// must not leave, as the parser's reading (limited_reading.h) and a sweep
/// over bits. Also true once the question has its answer another way. False
/// outside a command. A failed allocation while measuring is the memory
/// limit, as in a command.
inline bool limits_due() noexcept {
	try { check_limits(); }
	catch (const limit_reached&) { return true; }
	catch (const question_answered&) { return true; }
	catch (...) { note_memory_exhausted(); return true; }
	return false;
}

/// The deadline of the command; nullopt without a time limit or outside a
/// command.
inline std::optional<limits_state::clock::time_point> limits_deadline() {
	const auto& s = limits();
	if (!s.depth || s.deadline == limits_state::clock::time_point::max())
		return std::nullopt;
	return s.deadline;
}

/// The bytes the command may add; 0 without a memory limit or outside a
/// command.
inline uint64_t limits_memory() {
	const auto& s = limits();
	return s.depth ? s.memory : 0;
}

/// The bytes the command may still add; 0 when none are left, and without
/// a memory limit (@ref limits_memory tells the two apart).
inline uint64_t limits_memory_left() {
	const auto& s = limits();
	if (!s.depth || !s.memory) return 0;
	const uint64_t added = memory_added(s.process_start, s.accounted_start);
	return added < s.memory ? s.memory - added : 0;
}

/// The bytes of physical memory of the machine; 0 when it cannot be told.
inline uint64_t physical_memory_bytes() {
#if defined(_WIN32) && !defined(__CYGWIN__)
	MEMORYSTATUSEX status;
	status.dwLength = sizeof(status);
	if (GlobalMemoryStatusEx(&status)) return status.ullTotalPhys;
#elif defined(__APPLE__)
	uint64_t bytes = 0;
	size_t size = sizeof(bytes);
	if (sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0)
		return bytes;
#elif defined(__unix__) && !defined(__EMSCRIPTEN__) && defined(_SC_PHYS_PAGES)
	const long pages = ::sysconf(_SC_PHYS_PAGES);
	const long page  = ::sysconf(_SC_PAGESIZE);
	if (pages > 0 && page > 0) return (uint64_t)pages * (uint64_t)page;
#endif
	return 0;
}

/// Ends the command with its memory limit (@ref reach_limit) when it cannot
/// hold @p bytes more: the limit leaves less, or neither the address space
/// of the process nor the machine's memory can hold them. For work whose
/// size is known before it starts, which would otherwise fill the memory
/// before a limit or a failed allocation ended it. It throws outside a
/// command too, as the failed allocation would: the reading of a line
/// catches both (within_reading_deadline).
inline void require_memory(uint64_t bytes) {
	const auto& s = limits();
	if (std::uncaught_exceptions()) return;
	if ((s.memory && bytes > limits_memory_left())
		|| bytes > std::numeric_limits<size_t>::max())
		reach_limit(limit_kind::memory);
	if (const uint64_t ram = physical_memory_bytes(); ram && bytes > ram)
		reach_limit(limit_kind::memory);
}

/// Whether a limit bounds the command.
inline bool limits_bound() {
	return limits_deadline().has_value() || limits_memory() != 0;
}

/// Whether the command can be cancelled.
inline bool limits_cancellable() {
	const auto& s = limits();
	return s.depth && s.cancel;
}

/// Whether anything can stop the command, so that work which does not poll
/// by itself must look: a limit, its token, or its host
/// (call_limits::interrupted). How the command decides depends on its limits
/// alone (@ref limits_bound), never on whether it can be cancelled.
inline bool limits_watched() {
	const auto& s = limits();
	return limits_bound() || limits_cancellable()
		|| (s.depth && s.interrupted);
}

/**
 * @brief Stops the clock of the command while it waits for its user: the
 * time between its opening and its closing does not count in the time
 * limit.
 */
struct limits_pause {
	limits_state::clock::time_point start = limits_state::clock::now();
	limits_pause() = default;
	limits_pause(const limits_pause&) = delete;
	limits_pause& operator=(const limits_pause&) = delete;
	~limits_pause() {
		using clock = limits_state::clock;
		auto& s = limits();
		if (!s.depth || s.deadline == clock::time_point::max()) return;
		const auto waited = clock::now() - start;
		s.deadline = s.deadline > clock::time_point::max() - waited
			? clock::time_point::max() : s.deadline + waited;
	}
};

/**
 * @brief The limits of the command, taken on its thread for the watchdog of
 * a process it runs, which checks them on another thread.
 *
 * The process gets what is left of the time, and the memory it holds counts
 * with what the command added to tau. The processes it starts in turn are
 * not counted.
 */
struct child_limits {
	std::optional<limits_state::clock::time_point> deadline;
	uint64_t memory = 0, process_start = 0, accounted_start = 0;
	const cancel_token* cancel = nullptr;
	bool (*interrupted)() = nullptr;
	/// The limits of the command running on this thread.
	static child_limits of_command() {
		const auto& s = limits();
		return { limits_deadline(), limits_memory(), s.process_start,
			s.accounted_start, s.depth ? s.cancel : nullptr,
			s.depth ? s.interrupted : nullptr };
	}
	/// Whether the watchdog has something to look at.
	bool bound() const {
		return deadline.has_value() || memory != 0 || cancel;
	}
	/// Whether the command was cancelled.
	bool cancelled() const { return cancel && cancel->is_cancelled(); }
	/// The limit reached while the child holds @p child_bytes; none while
	/// within both.
	limit_kind check(uint64_t child_bytes) const {
		if (cancelled()) return limit_kind::cancelled;
		if (deadline && limits_state::clock::now() >= *deadline)
			return limit_kind::time;
		if (memory && memory_added(process_start, accounted_start)
			+ child_bytes > memory)
			return limit_kind::memory;
		return limit_kind::none;
	}
};

/**
 * @brief The command: the outermost scope opens the deadline and the
 * memory budget from the limits of the call (@ref call_limits), else from the
 * two options, and closing it ends them. Inner scopes share them.
 *
 * The time counts from when the command started to be read: the outermost
 * scope takes the reading charged to it (@ref limits_spent_reading). A
 * command whose reading took all of its time starts with its time limit
 * reached, and one whose start cannot even be measured, for want of
 * memory, with its memory limit reached: its boundary answers it at once.
 */
struct limits_scope {
	limits_scope() {
		auto& s = limits();
		if (s.depth) { ++s.depth; return; }
		using clock = limits_state::clock;
		const auto now = clock::now();
		const auto read = std::max(clock::duration::zero(),
			std::exchange(limits_spent_reading(), clock::duration{}));
		limits_state opened;
		const auto time = command_time_limit();
		opened.deadline = time.count() ? (now - read) + time
			: clock::time_point::max();
		if (const auto* given = limits_of_call()) {
			opened.cancel = given->cancel.get();
			opened.interrupted = given->interrupted;
		}
		if (opened.cancel && opened.cancel->is_cancelled())
			note_limit(opened, limit_kind::cancelled);
		if (opened.deadline <= now) note_limit(opened, limit_kind::time);
		opened.memory = uint64_t{ command_memory_limit() } << 20;
		opened.next_measure = now + std::chrono::milliseconds(20);
		if (opened.memory && opened.reached == limit_kind::none) try {
			opened.process_start = process_memory_bytes();
			opened.accounted_start = accounted_memory_bytes();
		} catch (const std::bad_alloc&) {
			opened.reached = limit_kind::memory;
		}
		opened.depth = 1;
		s = opened;
		limits_countdown = limits_poll_period;
	}
	/// While a REPL line is being typed, its reading deadline continues
	/// to run. No command has started yet, so leave the memory budget
	/// and the share of reading time for the command itself.
	explicit limits_scope(limits_state::clock::time_point deadline) {
		auto& s = limits();
		if (s.depth) {
			++s.depth;
			saved_deadline = s.deadline;
			s.deadline = std::min(s.deadline, deadline);
			return;
		}
		s = limits_state{};
		s.depth = 1;
		s.deadline = deadline;
		limits_countdown = limits_poll_period;
	}
	~limits_scope() { close(); }
	/// Ends the scope before its destructor: a boundary that answered the
	/// limit its command reached closes it, so that what it does next
	/// (cleaning up, printing) checks no limit and throws nothing.
	void close() {
		if (closed) return;
		closed = true;
		auto& s = limits();
		if (saved_deadline) s.deadline = *saved_deadline;
		if (--s.depth == 0) s = limits_state{};
	}
	limits_scope(const limits_scope&) = delete;
	limits_scope& operator=(const limits_scope&) = delete;
	/// The limit the command reached so far; none while within both.
	static limit_kind reached() { return limits().reached; }
private:
	bool closed = false;
	std::optional<limits_state::clock::time_point> saved_deadline;
};

/**
 * @brief Narrows the limits of the command, while it is open, to
 * @p percent of what is left of each limit set, for work that another
 * route can stand in for: the work stops at its share as at a limit
 * (@ref limit_reached), and the other route has the rest.
 *
 * @ref end gives the command its own limits back. A stop at the share
 * alone is then no limit reached, and the command goes on; a limit of the
 * command itself, reached too, stays reached. Outside a command, or once a
 * limit is reached, the share narrows nothing. With @p until the work stops at
 * that time at the latest, also in a command without a time limit.
 */
struct limits_share {
	explicit limits_share(unsigned percent,
		std::optional<limits_state::clock::time_point> until = {})
	{
		auto& s = limits();
		if (!s.depth || s.reached != limit_kind::none) return;
		using clock = limits_state::clock;
		open = true;
		deadline = s.deadline, memory = s.memory;
		in_process = limit_reached_in_process().load();
		const auto now = clock::now();
		if (s.deadline != clock::time_point::max() && s.deadline > now)
			s.deadline = now + (s.deadline - now) * percent / 100;
		if (until) s.deadline = std::min(s.deadline, *until);
		if (s.memory) try {
			const uint64_t added = memory_added(s.process_start,
				s.accounted_start);
			if (added < s.memory) s.memory = added + std::max<uint64_t>(
				1, (s.memory - added) / 100 * percent);
		} catch (const std::bad_alloc&) { s.memory = memory; }
	}
	/// Ends the share: the command has its own limits again. Returns
	/// whether the work stopped, at its share or at a limit of the
	/// command; only the latter stays reached.
	bool end() noexcept {
		if (!open) return false;
		open = false;
		auto& s = limits();
		s.deadline = deadline, s.memory = memory;
		if (s.reached == limit_kind::none && !allocation_failed)
			return false;
		s.reached = limit_kind::none;
		if (memory_reserve_given_up()) keep_memory_reserve();
		if (s.cancel && s.cancel->is_cancelled())
			s.reached = limit_kind::cancelled;
		else if (limits_state::clock::now() >= s.deadline)
			s.reached = limit_kind::time;
		else if (s.memory) try {
			if (memory_added(s.process_start, s.accounted_start)
				> s.memory) s.reached = limit_kind::memory;
		} catch (const std::bad_alloc&) { s.reached = limit_kind::memory; }
		if (s.reached == limit_kind::none)
			limit_reached_in_process() = in_process;
		return true;
	}
	~limits_share() { end(); }
	limits_share(const limits_share&) = delete;
	limits_share& operator=(const limits_share&) = delete;
private:
	bool open = false, in_process = false;
	limits_state::clock::time_point deadline{};
	uint64_t memory = 0;
};

/// The result of a command that limit @p k stopped: the error that names
/// the limit, and no value.
template <typename R>
R limit_result(limit_kind k) {
	R r;
	r.error(code::runtime_error, std::string(limit_message(k)));
	return r;
}

/**
 * @brief Runs @p f, a nullary callable returning a `result<T>`, as a
 * command under the limits, catching the limit it reaches.
 *
 * For a boundary that the api calls do not cover (the cmake build of
 * `tau compile`); `with_budget` is the boundary of the api calls.
 */
template <typename F>
std::invoke_result_t<F> within_limits(F&& f) {
	using R = std::invoke_result_t<F>;
	limits_scope here;
	if (const auto k = limits_scope::reached(); k != limit_kind::none)
		return limit_result<R>(k);
	R r = [&]() -> R {
		try {
			R v = f();
			// Work that returned between two polls (a solver running in
			// this process does not poll) is checked here: an answer that
			// came after a limit is no answer.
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
	// an api call inside answered the limit, and what read its answer
	// computed nothing to trust
	const limit_kind k = limits_scope::reached();
	if (k == limit_kind::none) return r;
	// the command ends here: what follows is no work of it
	here.close();
	return limit_result<R>(k);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__GLOBAL_LIMITS_H__
