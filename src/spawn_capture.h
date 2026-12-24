// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Process spawning: run a program directly (no shell), capture its stdout
// and decide its outcome, under an optional watchdog. The Spot backend and
// every other caller that runs a program use it.

#ifndef __IDNI__TAU__SPAWN_CAPTURE_H__
#define __IDNI__TAU__SPAWN_CAPTURE_H__

#include <functional>
#include <string>
#include <vector>

#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// `spot-bin`: a directory searched for the Spot tools before PATH. Empty
/// skips it.
inline std::string spot_bin_param;

/// Extras for `spawn_capture`. The defaults keep the tool-facing contract:
/// the child reads this process's stdin, and its stderr is dropped so a
/// noisy tool cannot corrupt the parsed stdout.
struct spawn_options {
	/// Send the child's stderr to the stdout pipe, a shell's `2>&1`.
	/// `stderr_path` takes precedence when it is set.
	bool merge_stderr = false;
	/// When not empty, the child reads its stdin from this file. When
	/// empty, the child inherits this process's stdin.
	std::string stdin_path;
	/// When not empty, the child writes its stderr to this file, created
	/// or truncated. `merge_stderr` then has no effect.
	std::string stderr_path;
	/// When positive, the watchdog fires after this many milliseconds and
	/// `timeout_sec` is only what the error reports as `label::timeout`.
	/// A caller with a bound in milliseconds sets it, so the child is not
	/// left running up to a second past its bound.
	int64_t timeout_ms = 0;
	/// Let the child's stack grow to its hard limit, not to the default
	/// soft one, where the platform has one (not on Windows). A tool that
	/// recurses on the formula it reads needs it for a formula nested as
	/// deep as a delay is long, an `X` per step: with the default it dies on
	/// its stack before a limit of the command can stop it. The hard limit is
	/// unbounded on Linux, and 64 MiB on macOS, enough for `ltlsynt` at a
	/// delay of 100000 steps but not of a million.
	bool deep_stack = false;
	/// Work of the caller while the child runs, called once when the child has
	/// started, on the calling thread: two ways to one answer can go side by
	/// side without a second thread in the engine. It is given a question to
	/// ask now and then, whether the child has written or ended, and returns
	/// when the answer is yes, since a child that writes more than a pipe holds
	/// waits for its reader. When it returns true the child's answer is not
	/// needed any more: the child is ended, and the call fails with
	/// `code::runtime_error`. An exception that leaves it ends the child too.
	std::function<bool(const std::function<bool()>&)> meanwhile;
};

/// The work of the caller while a tool runs that is started without one of its own
/// (spawn_options::meanwhile), nullptr for none. It is unset while it works, so a
/// tool that it starts itself has none.
inline thread_local const std::function<bool(const std::function<bool()>&)>*
	work_beside_tools = nullptr;

/// Sets work_beside_tools for its lifetime.
struct work_beside_tools_scope {
	const std::function<bool(const std::function<bool()>&)>* outer
		= work_beside_tools;
	explicit work_beside_tools_scope(
		const std::function<bool(const std::function<bool()>&)>& work) {
			work_beside_tools = &work; }
	~work_beside_tools_scope() { work_beside_tools = outer; }
	work_beside_tools_scope(const work_beside_tools_scope&) = delete;
	work_beside_tools_scope& operator=(const work_beside_tools_scope&)
		= delete;
};

/// Spawn `argv` directly (no shell), capture its stdout, and decide the
/// outcome right here -- the raw exit code never leaves this function.
/// `exit_ok` names which exit codes count as success for the tool being
/// spawned (ltlsynt: 0 realizable or 1 unrealizable; autfilt/ltlfilt/ltl2tgba: 0).
/// `timeout_sec <= 0` disables the SIGTERM watchdog; a fired watchdog is
/// reported as a signal death with `label::timeout` attached. A failed
/// report carries the captured output as `label::value`.
///
/// Within a command the child also gets what is left of the command's time
/// limit, and the memory it holds counts in the command's memory limit
/// (global_limits.h): when the command reaches either, the child is ended
/// and reaped, and this throws `limit_reached`.
///
/// A bare `argv[0]` is looked up in `spot-bin`, then in the Spot folder of
/// an installed package (`libexec/tau/spot`), then on PATH; a tool
/// found nowhere is a `code::not_found` error. An empty `argv` is a
/// `code::invalid_argument` error. Under Emscripten every call is a
/// `code::not_found` error. On success the value is the captured stdout.
result<std::string> spawn_capture(const std::vector<std::string>& argv,
	int timeout_sec = 0,
	std::function<bool(int)> exit_ok = [](int c) { return c == 0; },
	const spawn_options& opts = spawn_options{});

} // namespace idni::tau_lang

#include "spawn_capture.tmpl.h"

#endif // __IDNI__TAU__SPAWN_CAPTURE_H__
