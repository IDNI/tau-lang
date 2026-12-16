// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The one policy for the processes tau starts: a child never outlives tau.
// On POSIX every live child (a spawned tool's process group, a bounded
// child) is listed here, and a SIGINT, SIGTERM or SIGHUP of tau kills each
// one before the signal takes the course it had before. On Linux a child
// also gets a parent-death signal, so even a SIGKILL of tau ends it (a
// bounded child in bounded_call.h, a spawned tool in spawn_capture.tmpl.h).
// Elsewhere a spawned tool has a guard process that kills its group when
// the pipe that tau holds closes (parent_death_guard in spawn_capture.tmpl.h).
// Windows puts each spawned tool in a job object that dies with tau.

#ifndef __IDNI__TAU__CHILD_PROCESSES_H__
#define __IDNI__TAU__CHILD_PROCESSES_H__

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)

#include <array>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <mutex>

#include <signal.h>
#include <sys/types.h>
#include <unistd.h>

namespace idni::tau_lang {

namespace detail {

/// The live children: a positive entry is a process, a negative one a
/// process group, 0 a free slot. Fixed in size, so the signal handler
/// reads it without allocating or locking.
inline std::array<std::atomic<pid_t>, 64> live_children{};

/// The signals that end tau and its children.
inline constexpr std::array<int, 3> child_ending_signals{
	SIGINT, SIGTERM, SIGHUP };

/// The action each of @ref child_ending_signals had before the guard.
inline std::array<struct sigaction, 3> previous_child_actions{};

/// Kills every live child, then passes @p sig on to the action it had
/// before: the default action ends tau, a handler of the embedding
/// program (Python's, a REPL's) runs as before.
inline void end_live_children(int sig, siginfo_t* info, void* ctx) {
	for (auto& c : live_children)
		if (const pid_t p = c.load(); p != 0) ::kill(p, SIGKILL);
	for (size_t i = 0; i < child_ending_signals.size(); ++i) {
		if (child_ending_signals[i] != sig) continue;
		const struct sigaction& prev = previous_child_actions[i];
		if (prev.sa_flags & SA_SIGINFO) {
			prev.sa_sigaction(sig, info, ctx);
		} else if (prev.sa_handler == SIG_DFL) {
			::sigaction(sig, &prev, nullptr);
			// pending until this handler returns, then the default ends tau
			::raise(sig);
		} else if (prev.sa_handler != SIG_IGN) {
			prev.sa_handler(sig);
		}
	}
}

/// Installs @ref end_live_children for each signal tau does not ignore,
/// again whenever another handler has replaced it (a test framework, an
/// embedding program), keeping that handler as the one to pass the signal
/// on to. A signal tau ignores (nohup's SIGHUP) leaves its children be.
inline void install_child_guard() {
	static std::mutex m;
	std::lock_guard lock(m);
	for (size_t i = 0; i < child_ending_signals.size(); ++i) {
		struct sigaction cur{};
		if (::sigaction(child_ending_signals[i], nullptr, &cur) != 0)
			continue;
		if (cur.sa_flags & SA_SIGINFO) {
			if (cur.sa_sigaction == &end_live_children) continue;
		} else if (cur.sa_handler == SIG_IGN) continue;
		previous_child_actions[i] = cur;
		struct sigaction sa{};
		sa.sa_sigaction = &end_live_children;
		sa.sa_flags = SA_SIGINFO | SA_RESTART;
		sigemptyset(&sa.sa_mask);
		::sigaction(child_ending_signals[i], &sa, nullptr);
	}
}

} // namespace detail

/// Lists one child while it lives. A process group is passed as its
/// negated leader. Release it before the child is reaped: a reaped pid may
/// soon belong to another process.
class live_child {
public:
	explicit live_child(pid_t target) {
		detail::install_child_guard();
		for (size_t i = 0; i < detail::live_children.size(); ++i) {
			pid_t free_slot = 0;
			if (detail::live_children[i].compare_exchange_strong(
				free_slot, target)) { slot_ = i; return; }
		}
	}
	live_child(const live_child&) = delete;
	live_child& operator=(const live_child&) = delete;
	~live_child() { release(); }
	/// Drops the child from the list.
	void release() {
		if (slot_ < detail::live_children.size())
			detail::live_children[slot_].store(0);
		slot_ = detail::live_children.size();
	}
private:
	/// The slot of the child; past the end when it is not listed (the list
	/// was full, or it was released).
	size_t slot_ = detail::live_children.size();
};

} // namespace idni::tau_lang

#endif // !_WIN32 && !__EMSCRIPTEN__

#endif // __IDNI__TAU__CHILD_PROCESSES_H__
