// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file own_stack.h
 * @brief Stacks for walks on any thread and for the two program entry points.
 */

#ifndef __IDNI__TAU__OWN_STACK_H__
#define __IDNI__TAU__OWN_STACK_H__

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

// Windows links its own stack size (cmake/tau-common.cmake, and for a
// generated program cmake/tau-artifact-CMakeLists.txt.in), wasm sets STACK_SIZE.
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#define TAU_HAS_OWN_STACK
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#endif

namespace idni::tau_lang {

// A library call can be on a small stack even when the CLI has a large one.
// For folds needing their own operands, keep only the unfinished parents.
// Both callbacks return true with an answer in r. Otherwise enter calls
// descend(first_child, parent) and resume sets the next child in x.
// A fold that needs the return edge leaves the answered argument in x.
// A stop on a leaf (an error, a visitor stopping) bypasses all parents.
// The operation decides which answers to reuse and which children to skip.
template <typename Frame, typename R, typename Arg>
R fold_on_stack(Arg x, const auto& enter, const auto& resume, const auto&... stop) {
	std::vector<Frame> path;
	R r{};
	auto descend = [&](Arg first, Frame parent) {
		path.push_back(std::move(parent));
		x = std::move(first);
		return false;
	};
	for (;;) {
		if (!enter(x, r, descend)) continue;
		if ((stop(r) || ...)) return r;
		while (!path.empty() && resume(path.back(), r, x)) path.pop_back();
		if (path.empty()) return r;
	}
}

// Reading a formula takes a native stack frame per level of its nesting in
// walks of the parser library, its extraction of the parse tree from the
// forest (forest::_traverse) among them, so the stack bounds how deep a
// formula the user writes may nest. The 8 MiB of a main thread ended a formula
// in 10000 nested negations with SIGSEGV before any answer. 1 GiB takes
// formulas a hundred times as deep; it is address space only, of which a
// command touches the pages its depth reaches. Under an address-space limit
// (ulimit -v) the stack takes an eighth of it at most, so that the reservation
// does not take the memory a command may use.
inline constexpr std::size_t own_stack_bytes = std::size_t{ 1 } << 30;

/// @brief Runs @p f on a thread with a stack of up to @ref own_stack_bytes
/// and waits for it. It runs on the calling thread when that may grow as far
/// (a 32-bit process, or a stack limit the user raised that far), when the
/// thread could not be made, and where the linker sizes the stack.
/// @return What @p f returns.
inline int on_own_stack(const std::function<int()>& f) {
#ifdef TAU_HAS_OWN_STACK
	if constexpr (sizeof(void*) < 8) return f();
	std::size_t bytes = own_stack_bytes;
	struct rlimit lim{};
	if (::getrlimit(RLIMIT_AS, &lim) == 0 && lim.rlim_cur != RLIM_INFINITY
		&& lim.rlim_cur / 8 < bytes)
		// a multiple of 64 KiB, so of the page size, as macOS requires
		bytes = static_cast<std::size_t>(lim.rlim_cur / 8)
			& ~std::size_t{ 0xffff };
	if (::getrlimit(RLIMIT_STACK, &lim) == 0
		&& (lim.rlim_cur == RLIM_INFINITY || lim.rlim_cur >= bytes))
		return f();
	struct call { const std::function<int()>& f; int rc; } work{ f, 1 };
	pthread_attr_t attr;
	if (::pthread_attr_init(&attr) != 0) return f();
	pthread_t worker{};
	const bool started = ::pthread_attr_setstacksize(&attr, bytes) == 0
		&& ::pthread_create(&worker, &attr, [](void* p) -> void* {
			auto& c = *static_cast<call*>(p);
			c.rc = c.f();
			return nullptr;
		}, &work) == 0;
	::pthread_attr_destroy(&attr);
	if (!started) return f();
	// The thread took the signal mask it was made with. Blocked in this
	// thread, which only waits, a signal sent to the process (Ctrl-C,
	// SIGTERM) goes to the threads of the work, as it went to the main
	// thread when that did the work: a blocking read is interrupted as before.
	sigset_t all;
	(void) sigfillset(&all);
	::pthread_sigmask(SIG_BLOCK, &all, nullptr);
	::pthread_join(worker, nullptr);
	return work.rc;
#else
	return f();
#endif
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__OWN_STACK_H__
