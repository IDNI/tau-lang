// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Runs one question in a forked child under a wall-clock limit and an
// address-space cap (setrlimit), so a hang, a blow-up or a crash costs only
// that instance. The question reports the end of its input's parse
// (parse_done): the limit counts from there, the parse under a separate
// safety net, and the cap arms then. The child's stdout goes to stderr,
// keeping stdout for the CSV; its verdict comes back through a pipe.

#ifndef __IDNI__TAU__BENCHMARK__COMMON__RUNNER_H__
#define __IDNI__TAU__BENCHMARK__COMMON__RUNNER_H__

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>

namespace bench {

/// A child's answer. `value` is one word: `T`, `F`, or the question's own
/// word for anything else; `binders` counts the quantifiers left; `text` is
/// a formula the question answers with, when it gives one.
struct verdict {
	std::string value;
	size_t binders = 0;
	double ms = 0;
	std::string text{};
};

struct limits {
	double timeout_s;            // from the end of the parse
	size_t mem_mb;
	double parse_timeout_s;      // for the parse, from the spawn
};

struct child_run {
	enum class end { answered, timeout, parse_timeout, out_of_memory, error };
	end how;
	verdict answer;       // when answered
	std::string reason;   // when error
	double ms;            // wall time the parent saw after the parse
	double parse_ms;      // wall time until the parse ended, or the child
};

child_run run_in_child(const limits& lim, const std::function<verdict()>& question);

/// In a child of run_in_child, once the question's input is parsed: starts
/// the parent's clock for `timeout_s` and caps the address space at the
/// present size plus `mem_mb`, which a large formula's parse would otherwise
/// spend.
void parse_done();

double ms_since(std::chrono::steady_clock::time_point start);

} // namespace bench

#endif // __IDNI__TAU__BENCHMARK__COMMON__RUNNER_H__
