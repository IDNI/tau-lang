// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file parse_tree_depth.h
 * @brief The depth limit on a parse tree before it is shaped.
 *
 * The parser shapes a parse tree (get_shaped_tree2: trimming, inlining) with
 * one stack frame per level of the tree, and the depth of the tree is the
 * nesting the user writes: `!(!(...x = 0...))` 20000 deep, or an nlang
 * constant of nested nots, overflowed the process stack there, before Tau
 * read anything. shaped_tree_within_depth measures the depth of the
 * unshaped tree with a stack of its own and shapes only a tree whose depth
 * is within the limit; the caller refuses a deeper one. The limit follows
 * the stack the reading thread has left (parse_tree_max_depth()), so a
 * thread with a large stack, as the CLI's, reads as deep as that stack
 * shapes, and a thread with a small one refuses before it overflows.
 */

#ifndef __IDNI__TAU__PARSE_TREE_DEPTH_H__
#define __IDNI__TAU__PARSE_TREE_DEPTH_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "parser.h"

// The bounds of the calling thread's stack, from which the limit below is
// sized. wasm keeps the fixed limit: its parser recursion also runs on the
// engine's own call stack, whose size the program cannot read.
#if defined(__EMSCRIPTEN__)
#elif defined(_WIN32) && !defined(__CYGWIN__)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define TAU_PARSE_TREE_DEPTH_STACK_BOUNDS
#elif defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#define TAU_PARSE_TREE_DEPTH_STACK_BOUNDS
#endif

namespace idni::tau_lang {

/**
 * @brief The fewest levels the limit on an unshaped parse tree allows, and
 * the limit where the stack of the reading thread is not known.
 *
 * A level of nesting the user writes is a few levels of the tree: four for
 * `!(...)` in a formula, four for `(...) + x` in a term, two for
 * `not (...)` in an nlang constant, and in a TLSF formula one per
 * precedence level a `!(...)` passes through. A 2000-deep chain of sums
 * (8000 levels) is read on any thread.
 */
inline constexpr size_t parse_tree_min_max_depth = 10000;

/**
 * @brief The bytes of stack the limit counts for a level of an unshaped
 * parse tree.
 *
 * Calibrated so that half of an 8 MiB stack, the default of a Linux main
 * thread, holds about parse_tree_min_max_depth levels: the shaping of the
 * parser overflowed 8 MiB at about 14000 levels in a Devel build.
 */
inline constexpr size_t parse_tree_stack_bytes_per_level = 400;

/// The most levels the limit allows on any stack, however large: a stack
/// whose size is unlimited reports the whole gap below it.
inline constexpr size_t parse_tree_max_depth_cap = size_t{ 1 } << 31;

/**
 * @brief The lowest address of the calling thread's stack, toward which it
 * grows, or 0 when the platform does not say.
 *
 * On Linux the main thread's stack is sized by its RLIMIT_STACK (glibc
 * reports the gap below it when that is unlimited), and a thread's by the
 * size it was made with: the CLI reads on a thread of 1 GiB (own_stack.h).
 */
inline std::uintptr_t this_thread_stack_low_end() {
#if !defined(TAU_PARSE_TREE_DEPTH_STACK_BOUNDS)
	return 0;
#elif defined(_WIN32)
	// in kernel32 since Windows 8: looked up, so that an older one keeps
	// the fixed limit
	using get_limits = VOID (WINAPI*)(PULONG_PTR, PULONG_PTR);
	static const get_limits get = [] {
		HMODULE k = ::GetModuleHandleA("kernel32.dll");
		if (!k) return get_limits{};
		return reinterpret_cast<get_limits>(reinterpret_cast<void (*)()>(
			::GetProcAddress(k, "GetCurrentThreadStackLimits")));
	}();
	if (!get) return 0;
	ULONG_PTR low = 0, high = 0;
	get(&low, &high);
	return static_cast<std::uintptr_t>(low);
#elif defined(__APPLE__)
	const pthread_t self = ::pthread_self();
	const auto top = reinterpret_cast<std::uintptr_t>(
		::pthread_get_stackaddr_np(self));
	const size_t size = ::pthread_get_stacksize_np(self);
	return top > size ? top - size : 0;
#else
	pthread_attr_t attr;
	if (::pthread_getattr_np(::pthread_self(), &attr) != 0) return 0;
	void* low = nullptr;
	size_t size = 0;
	const int rc = ::pthread_attr_getstack(&attr, &low, &size);
	::pthread_attr_destroy(&attr);
	return rc == 0 ? reinterpret_cast<std::uintptr_t>(low) : 0;
#endif
}

/**
 * @brief The bytes of the calling thread's stack below the caller, or
 * nullopt when the platform does not say.
 *
 * The bounds of a thread's stack do not change, so they are asked once per
 * thread (for the main thread of Linux, glibc reads /proc/self/maps).
 */
inline std::optional<size_t> this_thread_stack_remaining() {
	thread_local const std::uintptr_t low = this_thread_stack_low_end();
	if (!low) return std::nullopt;
#if defined(__GNUC__) || defined(__clang__)
	// the frame itself: a local may live on a heap copy of the stack under
	// AddressSanitizer
	const auto here = reinterpret_cast<std::uintptr_t>(
		__builtin_frame_address(0));
#else
	volatile char mark = 0;
	const auto here = reinterpret_cast<std::uintptr_t>(&mark);
#endif
	return here > low ? static_cast<size_t>(here - low) : size_t{ 0 };
}

/**
 * @brief The most levels an unshaped parse tree read on the calling thread
 * may have.
 *
 * The parser shapes the tree with a stack frame per level, so the limit
 * follows the stack the calling thread has left: the levels of
 * parse_tree_stack_bytes_per_level that fit in half of it, the other half
 * left as a margin for the frames of a level larger than counted and for
 * the steps after the shaping. It is never below parse_tree_min_max_depth,
 * the fixed limit that was used before on every thread, nor above
 * parse_tree_max_depth_cap. On a stack of 8 MiB it is about 10000; the CLI
 * reads on a stack of 1 GiB, where it is about 1.3 million, so formulas a
 * hundred times as deep are read there. A thread whose stack is small
 * keeps the refusal at 10000 levels.
 */
inline size_t parse_tree_max_depth() {
	const std::optional<size_t> left = this_thread_stack_remaining();
	if (!left) return parse_tree_min_max_depth;
	return (std::min)((std::max)(*left / 2 / parse_tree_stack_bytes_per_level,
		parse_tree_min_max_depth), parse_tree_max_depth_cap);
}

/**
 * @brief A node of the tree at @p root that a path reaches at its
 * @p max_depth + 1st node, or nullptr when no path of the tree has more
 * than @p max_depth nodes.
 *
 * Walks with a stack of its own, so a tree of any depth is measured. A node
 * shared by several parents is walked again only when it is reached deeper.
 * The node found lies inside a nesting deeper than @p max_depth, so its
 * position in the text says where the input is nested too deeply.
 * @tparam Parser The generated parser whose tree @p root is.
 */
template <typename Parser>
tref parse_tree_node_beyond_depth(tref root, size_t max_depth) {
	if (!root) return nullptr;
	std::vector<std::pair<tref, size_t>> todo{ { root, 1 } };
	std::unordered_map<tref, size_t> deepest;
	while (!todo.empty()) {
		const auto [n, d] = todo.back();
		todo.pop_back();
		if (d > max_depth) return n;
		auto [it, added] = deepest.try_emplace(n, d);
		if (!added) {
			if (it->second >= d) continue;
			it->second = d;
		}
		for (tref c : Parser::tree::get(n).children())
			todo.emplace_back(c, d + 1);
	}
	return nullptr;
}

/**
 * @brief `true` when a path of the tree at @p root has more than
 * @p max_depth nodes.
 * @tparam Parser The generated parser whose tree @p root is.
 */
template <typename Parser>
bool parse_tree_deeper_than(tref root, size_t max_depth) {
	return parse_tree_node_beyond_depth<Parser>(root, max_depth) != nullptr;
}

/// The refusal of a parse tree deeper than @p max_depth, the limit
/// parse_tree_max_depth() gave the reading thread.
inline std::string parse_tree_too_deep_message(size_t max_depth) {
	return "the input is too deep to be read: its parse tree has more "
		"than " + std::to_string(max_depth) + " levels (nesting, and "
		"long runs such as a comment, a string or a chain of one "
		"operator, count toward the limit)";
}

/**
 * @brief The shaped tree of the found parse @p parsed, the tree
 * get_shaped_tree2() gives, or nullopt when the unshaped tree is deeper than
 * @p max_depth and is not shaped.
 * @param max_depth parse_tree_max_depth() of the calling thread, which
 * shapes the tree; the caller names it in its refusal.
 * @tparam Parser The generated parser of @p parsed.
 */
template <typename Parser>
std::optional<tref> shaped_tree_within_depth(typename Parser::result& parsed,
	size_t max_depth)
{
	tref raw = parsed.get_bintree();
	if (parse_tree_deeper_than<Parser>(raw, max_depth)) return std::nullopt;
	return parsed.get_shaped_tree2(raw);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_TREE_DEPTH_H__
