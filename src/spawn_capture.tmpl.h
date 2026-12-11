// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "spawn_capture.h" // Only for IDE resolution, not really needed.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "spawn_capture"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>

#if defined(__EMSCRIPTEN__)
// no process model
#elif defined(_WIN32) && !defined(__CYGWIN__)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

#include "global_limits.h"
#include "self_exe_path.h"

namespace idni::tau_lang {

// A package installs the Spot tools in <prefix>/libexec/tau/spot. tau is in
// <prefix>/bin, or at the root of a macOS package.
inline std::vector<std::string> spot_package_dirs() {
	std::string self = self_exe_path();
	if (self.empty()) return {};
	namespace fs = std::filesystem;
	fs::path exe_dir = fs::path(self).parent_path();
	return { (exe_dir / ".." / "libexec" / "tau" / "spot").lexically_normal().string(),
		(exe_dir / "libexec" / "tau" / "spot").string() };
}

// A report text label needs text: the parser's report cannot hold an empty
// string under one, so a silent child says so instead.
inline std::string spawn_output_text(const std::string& out) {
	return out.empty() ? std::string("(no output)")
		: truncate_for_message(out);
}

// Wakes the timeout watchdog the moment the child's output is drained, so
// the caller, which joins the watchdog before reaping the child, never waits
// out a polling interval after every spawn.
struct spawn_watchdog_stop {
	// True when the time ran out with no stop().
	bool wait_for(std::chrono::milliseconds d) {
		std::unique_lock lock(m_);
		return !cv_.wait_for(lock, d, [this] { return stopped_; });
	}
	void stop() {
		{ std::lock_guard lock(m_); stopped_ = true; }
		cv_.notify_all();
	}
private:
	std::mutex m_;
	std::condition_variable cv_;
	bool stopped_ = false;
};

// ── spawn_capture ────────────────────────────────────────────────────────

#if defined(__EMSCRIPTEN__)

inline result<std::string> spawn_capture(const std::vector<std::string>& argv,
	int, std::function<bool(int)>, const spawn_options&)
{
	result<std::string> r;
	// the same refusal as the POSIX path; an empty name would also be an
	// attr value the report cannot hold
	if (argv.empty())
		return r.with_error(code::invalid_argument,
			"spawn_capture requires a non-empty argv");
	// no process model under wasm; matches the not-on-PATH contract
	return r.with_error(code::not_found,
		"no process model is available under this build",
		{{label::name, argv[0]}});
}

#elif defined(_WIN32) && !defined(__CYGWIN__)

// @p arg quoted for a CreateProcess command line (the MSVC runtime's argv
// rules: backslashes doubled only before a quote or the closing quote);
// unchanged when it has no blank and no quote.
inline std::string win_quote_arg(const std::string& arg) {
	if (arg.find_first_of(" \t\n\v\"") == std::string::npos)
		return arg;
	std::string out = "\"";
	for (size_t i = 0; i < arg.size(); ++i) {
		if (arg[i] == '\\') {
			size_t n = 0;
			while (i + n < arg.size() && arg[i + n] == '\\')
				++n;
			if (i + n == arg.size() || arg[i + n] == '"')
				out.append(n * 2, '\\');
			else out.append(n, '\\');
			i += n - 1;
		} else if (arg[i] == '"') out += "\\\"";
		else out += arg[i];
	}
	return out + '"';
}

// spot-bin first (the store package's bin dir, set by configure), then the
// Spot folder of a package, then PATH. Never link Spot; only exec
// ltlsynt/autfilt/ltlfilt/ltl2tgba. SearchPathA with a null base searches the current
// directory before PATH, so the walk is explicit: an ltlsynt.exe dropped
// beside tau must not be picked up. A @p name with a path separator is
// taken as is. Writes the full path into @p exe (size @p exe_sz) and returns
// true when found; false when not found or the path does not fit.
inline bool win_find_exe(const std::string& name, char* exe, DWORD exe_sz) {
	if (name.find_first_of("\\/") != std::string::npos) {
		if (GetFileAttributesA(name.c_str()) == INVALID_FILE_ATTRIBUTES)
			return false;
		if (name.size() >= exe_sz) return false;
		memcpy(exe, name.c_str(), name.size() + 1);
		return true;
	}
	bool ends_exe = name.size() >= 4
		&& name.compare(name.size() - 4, 4, ".exe") == 0;
	auto search_in = [&](const std::string& dir) -> bool {
		if (dir.empty()) return false;
		std::string full = dir;
		if (full.back() != '\\' && full.back() != '/')
			full += '\\';
		full += name;
		if (!ends_exe) full += ".exe";
		if (GetFileAttributesA(full.c_str()) == INVALID_FILE_ATTRIBUTES)
			return false;
		if (full.size() >= exe_sz) return false;
		memcpy(exe, full.c_str(), full.size() + 1);
		return true;
	};
	auto env_var = [](const char* var, std::string& out) -> bool {
		DWORD need = GetEnvironmentVariableA(var, nullptr, 0);
		if (need == 0) return false;
		std::vector<char> buf(need);
		if (!GetEnvironmentVariableA(var, buf.data(), need)) return false;
		out.assign(buf.data(), need - 1);
		return true;
	};
	if (search_in(spot_bin_param)) return true;
	for (const auto& dir : spot_package_dirs())
		if (search_in(dir)) return true;
	std::string path;
	if (env_var("PATH", path)) {
		size_t start = 0;
		for (;;) {
			size_t sep = path.find(';', start);
			std::string dir = path.substr(start,
				sep == std::string::npos ? std::string::npos
					: sep - start);
			if (search_in(dir)) return true;
			if (sep == std::string::npos) break;
			start = sep + 1;
		}
	}
	return false;
}

inline result<std::string> spawn_capture(const std::vector<std::string>& argv,
	int timeout_sec, std::function<bool(int)> exit_ok,
	const spawn_options& opts)
{
	result<std::string> r;

	if (argv.empty())
		return r.with_error(code::invalid_argument,
			"spawn_capture requires a non-empty argv");

	char exe[MAX_PATH];
	if (!win_find_exe(argv[0], exe, MAX_PATH))
		return r.with_error(code::not_found,
			"the command was not found",
			{{label::name, argv[0]}});

	std::string cmdline = win_quote_arg(exe);
	for (size_t i = 1; i < argv.size(); ++i) {
		cmdline += ' ';
		cmdline += win_quote_arg(argv[i]);
	}

	SECURITY_ATTRIBUTES sa{};
	sa.nLength = sizeof(sa);
	sa.bInheritHandle = TRUE;
	HANDLE rd = nullptr, wr = nullptr;
	if (!CreatePipe(&rd, &wr, &sa, 0))
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess pipe", {{label::name, "CreatePipe"}});
	SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

	HANDLE in_file = INVALID_HANDLE_VALUE, err_file = INVALID_HANDLE_VALUE;
	if (!opts.stdin_path.empty()) {
		in_file = CreateFileA(opts.stdin_path.c_str(), GENERIC_READ,
			FILE_SHARE_READ, &sa, OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL, nullptr);
		if (in_file == INVALID_HANDLE_VALUE) {
			CloseHandle(rd); CloseHandle(wr);
			return r.with_error(code::io_error,
				"failed to open the subprocess stdin file",
				{{label::name, "CreateFileA"},
				 {label::value, opts.stdin_path}});
		}
	}
	if (!opts.stderr_path.empty()) {
		err_file = CreateFileA(opts.stderr_path.c_str(), GENERIC_WRITE,
			FILE_SHARE_READ, &sa, CREATE_ALWAYS,
			FILE_ATTRIBUTE_NORMAL, nullptr);
		if (err_file == INVALID_HANDLE_VALUE) {
			CloseHandle(rd); CloseHandle(wr);
			if (in_file != INVALID_HANDLE_VALUE) CloseHandle(in_file);
			return r.with_error(code::io_error,
				"failed to open the subprocess stderr file",
				{{label::name, "CreateFileA"},
				 {label::value, opts.stderr_path}});
		}
	}

	HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE,
		&sa, OPEN_EXISTING, 0, nullptr);

	STARTUPINFOA si{};
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = in_file != INVALID_HANDLE_VALUE
		? in_file : GetStdHandle(STD_INPUT_HANDLE);
	si.hStdOutput = wr;
	if (err_file != INVALID_HANDLE_VALUE) si.hStdError = err_file;
	else if (opts.merge_stderr) si.hStdError = wr;
	else si.hStdError = (nul != INVALID_HANDLE_VALUE) ? nul : wr;

	PROCESS_INFORMATION pi{};
	std::vector<char> cl(cmdline.begin(), cmdline.end());
	cl.push_back('\0');
	BOOL ok = CreateProcessA(exe, cl.data(), nullptr, nullptr, TRUE,
		CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
	CloseHandle(wr);
	if (in_file != INVALID_HANDLE_VALUE) CloseHandle(in_file);
	if (err_file != INVALID_HANDLE_VALUE) CloseHandle(err_file);
	if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
	if (!ok) {
		CloseHandle(rd);
		return r.with_error(code::io_error, "failed to spawn the command",
			{{label::name, argv[0]}});
	}
	CloseHandle(pi.hThread);

	// The watchdog ends the child at its own timeout, or when the command
	// reaches a limit (global_limits.h): it checks those every 50 ms.
	spawn_watchdog_stop done;
	std::atomic<bool> watchdog_fired{false};
	std::atomic<limit_kind> stopped_for{limit_kind::none};
	std::thread killer;
	const child_limits command = child_limits::of_command();
	if (timeout_sec > 0 || command.bound()) {
		HANDLE proc = pi.hProcess;
		killer = std::thread([proc, timeout_sec, command, &done,
			&watchdog_fired, &stopped_for]()
		{
			using clock = std::chrono::steady_clock;
			const auto own = clock::now() + std::chrono::seconds(
				timeout_sec > 0 ? timeout_sec : 0);
			const auto step = command.bound()
				? std::chrono::milliseconds(50)
				: std::chrono::milliseconds(int64_t{ timeout_sec } * 1000);
			for (;;) {
				if (!done.wait_for(step)) return;
				// nothing may leave this thread: a measure that fails
				// for want of memory reaches the memory limit
				limit_kind k = limit_kind::none;
				try {
					k = command.check(command.memory
						? windows_private_bytes(proc) : 0);
				} catch (...) {
					if (command.memory) k = limit_kind::memory;
				}
				if (k != limit_kind::none) {
					if (TerminateProcess(proc, 128 + 15))
						stopped_for.store(k);
					return;
				}
				if (timeout_sec > 0 && clock::now() >= own) {
					if (TerminateProcess(proc, 128 + 15))
						watchdog_fired.store(true);
					return;
				}
			}
		});
	}

	std::string out;
	char buf[4096];
	DWORD got = 0;
	try {
		for (;;) {
			if (!ReadFile(rd, buf, sizeof(buf), &got, nullptr)
				|| got == 0)
				break;
			out.append(buf, buf + got);
		}
	} catch (...) {
		// the output does not fit: the child ends, the watchdog with it
		TerminateProcess(pi.hProcess, 128 + 15);
		CloseHandle(rd);
		done.stop();
		if (killer.joinable()) killer.join();
		WaitForSingleObject(pi.hProcess, INFINITE);
		CloseHandle(pi.hProcess);
		throw;
	}
	CloseHandle(rd);

	done.stop();
	if (killer.joinable()) killer.join();
	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD ec = 0;
	GetExitCodeProcess(pi.hProcess, &ec);
	CloseHandle(pi.hProcess);
	// MinGW Spot writes text-mode CRLF; the HOA and line parsers want LF.
	out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
	LOG_DEBUG << "Subprocess " << argv[0] << " exited with status " << ec
		<< ", " << out.size() << " bytes on stdout";

	// the flag, not the code: a child may exit 143 on its own
	int exit_code = (int)ec;
	if (const limit_kind k = stopped_for.load(); k != limit_kind::none) {
		LOG_DEBUG << "Subprocess " << argv[0] << " stopped: "
			<< limit_message(k);
		reach_limit(k);
	}
	if (watchdog_fired.load())
		return r.with_error(code::runtime_error,
			"the command was killed by the timeout watchdog",
			{{label::exit_code, exit_code},
			 {label::timeout, timeout_sec},
			 {label::value, spawn_output_text(out)}});
	if (!exit_ok(exit_code))
		return r.with_error(code::runtime_error,
			"the command exited with an unexpected code",
			{{label::exit_code, exit_code},
			 {label::value, spawn_output_text(out)}});
	return r.with_value(std::move(out));
}

#else // POSIX

inline result<std::string> spawn_capture(const std::vector<std::string>& argv,
	int timeout_sec, std::function<bool(int)> exit_ok,
	const spawn_options& opts)
{
	result<std::string> r;

	if (argv.empty())
		return r.with_error(code::invalid_argument,
			"spawn_capture requires a non-empty argv");

	int pipefd[2];
	if (::pipe(pipefd) != 0) {
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess pipe", {{label::name, "pipe"}});
	}

	posix_spawn_file_actions_t fa;
	if (posix_spawn_file_actions_init(&fa) != 0) {
		::close(pipefd[0]); ::close(pipefd[1]);
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess",
			{{label::name, "posix_spawn_file_actions_init"}});
	}
	// Child: stdout -> pipe write end; stderr -> the named file, the stdout
	// pipe (merged), or /dev/null; stdin -> the named file.
	posix_spawn_file_actions_addclose(&fa, pipefd[0]);
	posix_spawn_file_actions_adddup2 (&fa, pipefd[1], STDOUT_FILENO);
	if (!opts.stderr_path.empty()) {
		posix_spawn_file_actions_addopen(&fa, STDERR_FILENO,
			opts.stderr_path.c_str(),
			O_WRONLY | O_CREAT | O_TRUNC, 0644);
	} else if (opts.merge_stderr) {
		posix_spawn_file_actions_adddup2 (&fa, pipefd[1], STDERR_FILENO);
	} else {
		posix_spawn_file_actions_addopen (&fa, STDERR_FILENO, "/dev/null",
		                                  O_WRONLY, 0);
	}
	posix_spawn_file_actions_addclose(&fa, pipefd[1]);
	if (!opts.stdin_path.empty())
		posix_spawn_file_actions_addopen(&fa, STDIN_FILENO,
			opts.stdin_path.c_str(), O_RDONLY, 0);

	std::vector<char*> cargv;
	cargv.reserve(argv.size() + 1);
	for (const auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
	cargv.push_back(nullptr);

	// The child leads its own process group, so the watchdog reaches the
	// processes it starts too: one of them left alive would hold the pipe
	// open and the read below would wait for it.
	posix_spawnattr_t attr;
	if (posix_spawnattr_init(&attr) != 0) {
		posix_spawn_file_actions_destroy(&fa);
		::close(pipefd[0]); ::close(pipefd[1]);
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess", {{label::name, "posix_spawnattr_init"}});
	}
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&attr, 0);
	// The spot-bin option, which configure exports as TAU_SPOT_BIN for the
	// store package, and the Spot folder of a package come before PATH: a
	// host Spot does not carry the patches of the store package.
	std::string own;
	if (argv[0].find('/') == std::string::npos) {
		std::vector<std::string> dirs;
		if (!spot_bin_param.empty()) dirs.push_back(spot_bin_param);
		for (auto& dir : spot_package_dirs()) dirs.push_back(std::move(dir));
		for (const auto& dir : dirs) {
			std::string full = dir + "/" + argv[0];
			if (::access(full.c_str(), X_OK) != 0) continue;
			own = std::move(full);
			cargv[0] = const_cast<char*>(own.c_str());
			break;
		}
	}
	pid_t pid;
	int rc = posix_spawnp(&pid, cargv[0], &fa, &attr, cargv.data(), environ);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);
	::close(pipefd[1]);
	if (rc != 0) {
		::close(pipefd[0]);
		if (rc == ENOENT)
			return r.with_error(code::not_found,
				"the command was not found",
				{{label::name, argv[0]}});
		std::string why = rc == E2BIG
			? std::string("E2BIG: the argument list is too long")
			: std::string(std::strerror(rc));
		return r.with_error(code::io_error,
			"failed to spawn the command (" + why + ")",
			{{label::name, argv[0]}});
	}

	// Watchdog thread: after timeout_sec seconds, or when the command
	// reaches a limit (global_limits.h), which it checks every 50 ms,
	// SIGTERM the child's process group, and SIGKILL it when it is still
	// running 2 s later (a child may ignore SIGTERM). The group stays valid
	// until the child is reaped, which happens only after the watchdog
	// stops.
	spawn_watchdog_stop done;
	std::atomic<bool> fired{false};
	std::atomic<limit_kind> stopped_for{limit_kind::none};
	std::thread killer;
	const child_limits command = child_limits::of_command();
	if (timeout_sec > 0 || command.bound()) {
		killer = std::thread([pid, timeout_sec, command, &done, &fired,
			&stopped_for]()
		{
			using clock = std::chrono::steady_clock;
			const auto own = clock::now() + std::chrono::seconds(
				timeout_sec > 0 ? timeout_sec : 0);
			const auto step = command.bound()
				? std::chrono::milliseconds(50)
				: std::chrono::milliseconds(int64_t{ timeout_sec } * 1000);
			for (;;) {
				if (!done.wait_for(step)) return;
				// nothing may leave this thread: a measure that fails
				// for want of memory reaches the memory limit
				limit_kind k = limit_kind::none;
				try {
					k = command.check(command.memory
						? child_memory_bytes(pid, false) : 0);
				} catch (...) {
					if (command.memory) k = limit_kind::memory;
				}
				if (k != limit_kind::none) { stopped_for.store(k); break; }
				if (timeout_sec > 0 && clock::now() >= own) {
					fired.store(true);
					break;
				}
			}
			::kill(-pid, SIGTERM);
			if (done.wait_for(std::chrono::seconds(2)))
				::kill(-pid, SIGKILL);
		});
	}

	// Drain pipe.
	std::string out;
	std::array<char, 4096> buf;
	try {
		for (;;) {
			ssize_t n = ::read(pipefd[0], buf.data(), buf.size());
			if (n > 0) out.append(buf.data(), buf.data() + n);
			else if (n == 0) break;
			else if (errno == EINTR) continue;
			else break;
		}
	} catch (...) {
		// the output does not fit: the child's group ends, the watchdog
		// stops, and the child is reaped
		::kill(-pid, SIGKILL);
		::close(pipefd[0]);
		done.stop();
		if (killer.joinable()) killer.join();
		int st = 0;
		while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
		throw;
	}
	::close(pipefd[0]);

	// Stop the watchdog BEFORE the child is reaped: after waitpid returns
	// the pid may already belong to another process, and a poll firing in
	// that window would signal it instead. The pipe is drained, so the
	// child has already closed its stdout and is exiting either way.
	done.stop();
	if (killer.joinable()) killer.join();
	int status = 0, wp;
	do { wp = ::waitpid(pid, &status, 0); } while (wp < 0 && errno == EINTR);
	if (wp < 0) {
		return r.with_error(code::io_error,
			"failed to wait for the subprocess",
			{{label::name, "waitpid"}});
	}

	LOG_DEBUG << "Subprocess " << argv[0] << " exited with status " << status
		<< ", " << out.size() << " bytes on stdout";

	// the command reached a limit: it ends here, as a whole
	if (const limit_kind k = stopped_for.load(); k != limit_kind::none) {
		LOG_DEBUG << "Subprocess " << argv[0] << " stopped: "
			<< limit_message(k);
		reach_limit(k);
	}
	if (fired.load())
		return r.with_error(code::runtime_error,
			"the command was killed by the timeout watchdog",
			{{label::exit_code, WIFSIGNALED(status)
				? 128 + WTERMSIG(status) : WEXITSTATUS(status)},
			 {label::timeout, timeout_sec},
			 {label::value, spawn_output_text(out)}});
	if (WIFSIGNALED(status)) {
		int exit_code = 128 + WTERMSIG(status);
		return r.with_error(code::runtime_error,
			"the command was killed by a signal",
			{{label::exit_code, exit_code},
			 {label::value, spawn_output_text(out)}});
	}
	int exit_code = WEXITSTATUS(status);
	if (!exit_ok(exit_code))
		return r.with_error(code::runtime_error,
			"the command exited with an unexpected code",
			{{label::exit_code, exit_code},
			 {label::value, spawn_output_text(out)}});
	return r.with_value(std::move(out));
}

#endif // spawn_capture platforms

} // namespace idni::tau_lang
