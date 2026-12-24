// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__
#define __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__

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
#include <optional>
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
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <sys/resource.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <unistd.h>
extern char** environ;
#endif

#include "child_processes.h"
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

#if defined(__EMSCRIPTEN__)
// No process model: no tool is ever run.
inline std::string spot_tool_path(const std::string&) { return {}; }
#elif !defined(_WIN32) || defined(__CYGWIN__)
// The file spawn_capture runs for the tool @p name: a name with a slash as
// it is, else the first executable `name` in spot-bin, in the Spot folder of
// a package, then on PATH as posix_spawnp reads it (an empty entry is the
// current folder). Empty when there is none.
inline std::string spot_tool_path(const std::string& name) {
	auto runs = [](const std::string& f) {
		std::error_code ec;
		return ::access(f.c_str(), X_OK) == 0
			&& !std::filesystem::is_directory(f, ec);
	};
	if (name.find('/') != std::string::npos)
		return runs(name) ? name : std::string();
	std::vector<std::string> dirs;
	if (!spot_bin_param.empty()) dirs.push_back(spot_bin_param);
	for (auto& dir : spot_package_dirs()) dirs.push_back(std::move(dir));
	const char* env = std::getenv("PATH");
	const std::string path = env ? env : "/bin:/usr/bin";
	for (size_t start = 0; ; ) {
		const size_t sep = path.find(':', start);
		std::string dir = path.substr(start,
			sep == std::string::npos ? std::string::npos : sep - start);
		dirs.push_back(dir.empty() ? std::string(".") : std::move(dir));
		if (sep == std::string::npos) break;
		start = sep + 1;
	}
	for (const auto& dir : dirs)
		if (runs(dir + "/" + name)) return dir + "/" + name;
	return {};
}
#endif

// A report text label needs text: the parser's report cannot hold an empty
// string under one, so a silent child says so instead.
inline std::string spawn_output_text(const std::string& out) {
	return out.empty() ? std::string("(no output)")
		: truncate_for_message(out);
}

// The bound of the watchdog in milliseconds, 0 for none: the milliseconds of
// the options when they are set, else the whole seconds of the call.
inline int64_t spawn_timeout_ms(int timeout_sec, const spawn_options& opts) {
	if (opts.timeout_ms > 0) return opts.timeout_ms;
	return timeout_sec > 0 ? int64_t{ timeout_sec } * 1000 : 0;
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

// The report of a child ended because the work beside it made its answer
// unnecessary (spawn_options::meanwhile).
inline result<std::string> spawn_not_needed(result<std::string>&& r,
	const std::string& name)
{
	return std::move(r).with_error(code::runtime_error, "the command was ended: "
		"its answer is not needed any more", {{label::name, name}});
}

// The work of the caller while the child runs, its own (spawn_options::meanwhile) or that
// of the question that started it (work_beside_tools); true when the child's answer is
// not needed any more.
inline bool worked_meanwhile(const spawn_options& opts,
	const std::function<bool()>& ended)
{
	if (opts.meanwhile) return opts.meanwhile(ended);
	struct unset {
		const std::function<bool(const std::function<bool()>&)>* work
			= std::exchange(work_beside_tools, nullptr);
		~unset() { work_beside_tools = work; }
	} beside;
	return beside.work && (*beside.work)(ended);
}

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

// The file spawn_capture runs for the tool @p name (win_find_exe); empty
// when there is none.
inline std::string spot_tool_path(const std::string& name) {
	char exe[MAX_PATH];
	return win_find_exe(name, exe, MAX_PATH) ? std::string(exe)
		: std::string();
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

	// tau's own stdin, as an inheritable copy the child alone receives
	HANDLE in_copy = nullptr;
	if (in_file == INVALID_HANDLE_VALUE) {
		HANDLE own_in = GetStdHandle(STD_INPUT_HANDLE);
		if (own_in && own_in != INVALID_HANDLE_VALUE)
			DuplicateHandle(GetCurrentProcess(), own_in,
				GetCurrentProcess(), &in_copy, 0, TRUE,
				DUPLICATE_SAME_ACCESS);
	}

	STARTUPINFOEXA si{};
	si.StartupInfo.cb = sizeof(si);
	si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	si.StartupInfo.hStdInput = in_file != INVALID_HANDLE_VALUE
		? in_file : in_copy;
	si.StartupInfo.hStdOutput = wr;
	if (err_file != INVALID_HANDLE_VALUE) si.StartupInfo.hStdError = err_file;
	else if (opts.merge_stderr) si.StartupInfo.hStdError = wr;
	else si.StartupInfo.hStdError = (nul != INVALID_HANDLE_VALUE) ? nul : wr;

	// The child inherits its three handles and no other: every inheritable
	// handle of tau, a pipe of a concurrent spawn included, would otherwise
	// go to it and keep that pipe open.
	std::vector<HANDLE> inherited;
	for (HANDLE h : { si.StartupInfo.hStdInput, si.StartupInfo.hStdOutput,
		si.StartupInfo.hStdError })
		if (h && h != INVALID_HANDLE_VALUE
			&& std::find(inherited.begin(), inherited.end(), h)
				== inherited.end())
			inherited.push_back(h);
	SIZE_T attr_size = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
	std::vector<char> attr_buf(attr_size);
	auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
		attr_buf.data());
	bool listed = attr_size > 0
		&& InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size);
	if (listed && !UpdateProcThreadAttribute(attrs, 0,
		PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited.data(),
		inherited.size() * sizeof(HANDLE), nullptr, nullptr))
	{
		DeleteProcThreadAttributeList(attrs);
		listed = false;
	}
	if (listed) si.lpAttributeList = attrs;

	// The child and every process it starts run in a job that ends with
	// its last handle, held here: the watchdog ends the whole tree, and the
	// tree dies with tau. A descendant left alive would hold the pipe open.
	HANDLE job = CreateJobObjectA(nullptr, nullptr);
	if (job) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
		li.BasicLimitInformation.LimitFlags =
			JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (!SetInformationJobObject(job,
			JobObjectExtendedLimitInformation, &li, sizeof(li)))
		{
			CloseHandle(job);
			job = nullptr;
		}
	}

	PROCESS_INFORMATION pi{};
	std::vector<char> cl(cmdline.begin(), cmdline.end());
	cl.push_back('\0');
	// Suspended until it is in the job, so it starts nothing outside it.
	BOOL ok = CreateProcessA(exe, cl.data(), nullptr, nullptr, TRUE,
		CREATE_NO_WINDOW | CREATE_SUSPENDED
			| (listed ? EXTENDED_STARTUPINFO_PRESENT : 0),
		nullptr, nullptr, &si.StartupInfo, &pi);
	if (listed) DeleteProcThreadAttributeList(attrs);
	if (in_copy) CloseHandle(in_copy);
	CloseHandle(wr);
	if (in_file != INVALID_HANDLE_VALUE) CloseHandle(in_file);
	if (err_file != INVALID_HANDLE_VALUE) CloseHandle(err_file);
	if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
	if (!ok) {
		CloseHandle(rd);
		if (job) CloseHandle(job);
		return r.with_error(code::io_error, "failed to spawn the command",
			{{label::name, argv[0]}});
	}
	if (job && !AssignProcessToJobObject(job, pi.hProcess)) {
		CloseHandle(job);
		job = nullptr;
	}
	ResumeThread(pi.hThread);
	CloseHandle(pi.hThread);

	// The watchdog ends the child at its own timeout, or when the command
	// reaches a limit (global_limits.h): it checks those every 50 ms.
	spawn_watchdog_stop done;
	std::atomic<bool> watchdog_fired{false};
	std::atomic<limit_kind> stopped_for{limit_kind::none};
	std::thread killer;
	const child_limits command = child_limits::of_command();
	const int64_t timeout_ms = spawn_timeout_ms(timeout_sec, opts);
	if (timeout_ms > 0 || command.bound()) {
		HANDLE proc = pi.hProcess;
		killer = std::thread([proc, job, timeout_ms, command, &done,
			&watchdog_fired, &stopped_for]()
		{
			using clock = std::chrono::steady_clock;
			const auto own = clock::now()
				+ std::chrono::milliseconds(timeout_ms);
			const auto step = command.bound()
				? std::chrono::milliseconds(50)
				: std::chrono::milliseconds(timeout_ms);
			// the whole tree of the child when it is in its job
			auto terminate = [&] {
				return job ? TerminateJobObject(job, 128 + 15)
					: TerminateProcess(proc, 128 + 15);
			};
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
					if (terminate()) stopped_for.store(k);
					return;
				}
				if (timeout_ms > 0 && clock::now() >= own) {
					if (terminate()) watchdog_fired.store(true);
					return;
				}
			}
		});
	}

	std::string out;
	char buf[4096];
	DWORD got = 0;
	bool unneeded = false;
	try {
		// a pipe whose writers are gone cannot be looked into
		if (worked_meanwhile(opts, [&] {
			DWORD ready = 0;
			return !PeekNamedPipe(rd, nullptr, 0, nullptr, &ready, nullptr)
				|| ready > 0; }))
		{
			unneeded = true;
			if (!job || !TerminateJobObject(job, 128 + 15))
				TerminateProcess(pi.hProcess, 128 + 15);
		}
		for (;;) {
			if (!ReadFile(rd, buf, sizeof(buf), &got, nullptr)
				|| got == 0)
				break;
			out.append(buf, buf + got);
		}
	} catch (...) {
		// the output does not fit, or the work beside the child ended with
		// an exception: the child ends, with its job, and the watchdog with it
		if (!job || !TerminateJobObject(job, 128 + 15))
			TerminateProcess(pi.hProcess, 128 + 15);
		CloseHandle(rd);
		done.stop();
		if (killer.joinable()) killer.join();
		WaitForSingleObject(pi.hProcess, INFINITE);
		if (job) CloseHandle(job);
		CloseHandle(pi.hProcess);
		throw;
	}
	CloseHandle(rd);

	// A child may close its stdout and keep running, so the watchdog stays
	// up until it has exited; the process handle keeps its id reserved.
	WaitForSingleObject(pi.hProcess, INFINITE);
	done.stop();
	if (killer.joinable()) killer.join();
	// ends what the child left running in the job
	if (job) CloseHandle(job);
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
	if (unneeded) return spawn_not_needed(std::move(r), argv[0]);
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

/// Raises the soft limit of the stack of this process to the hard one, which
/// a program started after it keeps (spawn_options::deep_stack). Returns the
/// limit it had, to put back, or nothing when it did not change. It makes
/// system calls only, so the child of a fork may call it.
inline std::optional<rlimit> raise_stack_limit() {
	rlimit own{};
	if (::getrlimit(RLIMIT_STACK, &own) != 0 || own.rlim_cur == own.rlim_max)
		return std::nullopt;
	rlimit raised = own;
	raised.rlim_cur = own.rlim_max;
	if (::setrlimit(RLIMIT_STACK, &raised) != 0) return std::nullopt;
	return own;
}

#ifdef __linux__
/// The full path of @p name: as it is when it holds a '/', else the first
/// executable of that name in a directory of PATH; empty when none.
inline std::string linux_find_exe(const std::string& name) {
	if (name.find('/') != std::string::npos) return name;
	const char* env = std::getenv("PATH");
	std::string path = env ? env : "/usr/local/bin:/usr/bin:/bin";
	for (size_t start = 0; ; ) {
		size_t sep = path.find(':', start);
		std::string dir = path.substr(start,
			sep == std::string::npos ? std::string::npos : sep - start);
		std::string full = (dir.empty() ? std::string(".") : dir) + "/" + name;
		if (::access(full.c_str(), X_OK) == 0) return full;
		if (sep == std::string::npos) return {};
		start = sep + 1;
	}
}

/// Starts @p cargv as the leader of a new process group with stdout on the
/// pipe, stderr on @p err_fd, the pipe (@p merge) or /dev/null, and stdin on
/// @p in_fd when it is open. Unlike posix_spawn it sets a parent-death
/// signal, so the child dies with tau even when tau is killed by SIGKILL.
/// The death signal follows the thread that forks, which waits for the
/// child. Between fork and exec the child makes async-signal-safe calls
/// only. @p deep_stack is spawn_options::deep_stack. Returns 0, or the errno
/// of the failed start.
inline int linux_spawn_child(pid_t& pid, const std::vector<char*>& cargv,
	const int pipefd[2], int in_fd, int err_fd, bool merge, bool deep_stack)
{
	const std::string path = linux_find_exe(cargv[0]);
	if (path.empty()) return ENOENT;
	int status_pipe[2];
	if (::pipe2(status_pipe, O_CLOEXEC) != 0) return errno;
	const pid_t parent = ::getpid();
	pid = ::fork();
	if (pid < 0) {
		const int e = errno;
		::close(status_pipe[0]); ::close(status_pipe[1]);
		return e;
	}
	if (pid == 0) {
		auto fail = [&](int e) {
			(void)!::write(status_pipe[1], &e, sizeof e);
			::_exit(127);
		};
		::close(status_pipe[0]);
		::setpgid(0, 0);
		if (::prctl(PR_SET_PDEATHSIG, SIGKILL) != 0) fail(errno);
		if (::getppid() != parent) ::_exit(127);
		// tau's handlers do not survive exec, and a signal before it must
		// not run them in the child; an ignored signal stays ignored
		for (int sig : { SIGINT, SIGTERM, SIGHUP }) {
			struct sigaction cur{};
			if (::sigaction(sig, nullptr, &cur) != 0) continue;
			if (!(cur.sa_flags & SA_SIGINFO) && cur.sa_handler == SIG_IGN)
				continue;
			::signal(sig, SIG_DFL);
		}
		::close(pipefd[0]);
		if (::dup2(pipefd[1], STDOUT_FILENO) < 0) fail(errno);
		if (err_fd >= 0) {
			if (::dup2(err_fd, STDERR_FILENO) < 0) fail(errno);
		} else if (merge) {
			if (::dup2(pipefd[1], STDERR_FILENO) < 0) fail(errno);
		} else {
			const int null_fd = ::open("/dev/null", O_WRONLY);
			if (null_fd < 0) fail(errno);
			if (::dup2(null_fd, STDERR_FILENO) < 0) fail(errno);
			if (null_fd > STDERR_FILENO) ::close(null_fd);
		}
		if (pipefd[1] > STDERR_FILENO) ::close(pipefd[1]);
		if (in_fd >= 0 && ::dup2(in_fd, STDIN_FILENO) < 0) fail(errno);
		if (deep_stack) (void)raise_stack_limit();
		::execve(path.c_str(), cargv.data(), environ);
		fail(errno);
	}
	// both sides set the group, so the watchdog never signals before it is
	// there
	::setpgid(pid, pid);
	::close(status_pipe[1]);
	int e = 0;
	ssize_t n;
	do n = ::read(status_pipe[0], &e, sizeof e); while (n < 0 && errno == EINTR);
	::close(status_pipe[0]);
	if (n == sizeof e) {
		while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
		return e;
	}
	return 0;
}
#endif

/// A fallback for the platforms without a parent-death signal (macOS and
/// the other BSDs, which start the child with posix_spawn): a small shell
/// beside the child waits on a pipe whose write end only tau holds. When
/// tau dies, by SIGKILL as well, the system closes that end, the shell
/// reads end-of-file and kills the child's process group. A normal end
/// calls @ref release, which kills the shell first, so it never fires for
/// a group that is gone. The guard is best effort: when it cannot start,
/// the child runs as it would without it.
class parent_death_guard {
public:
	/// Guards the process group @p group. The shell is started with
	/// @p close_fds closed, so it holds no end of a pipe that tau reads
	/// to its end (the output of the child).
	parent_death_guard(pid_t group, const std::vector<int>& close_fds) {
		int p[2];
		if (::pipe(p) != 0) return;
		// out of the way of the descriptors the shell gets by number, and
		// closed on exec, so no child but the shell's own copy holds it
		for (int& fd : p) {
			const int moved = ::fcntl(fd, F_DUPFD_CLOEXEC, 3);
			::close(fd);
			fd = moved;
		}
		if (p[0] < 0 || p[1] < 0) {
			if (p[0] >= 0) ::close(p[0]);
			if (p[1] >= 0) ::close(p[1]);
			return;
		}
		posix_spawn_file_actions_t fa;
		if (posix_spawn_file_actions_init(&fa) != 0) {
			::close(p[0]); ::close(p[1]);
			return;
		}
		posix_spawn_file_actions_adddup2(&fa, p[0], STDIN_FILENO);
		posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null",
			O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null",
			O_WRONLY, 0);
		for (int fd : close_fds)
			posix_spawn_file_actions_addclose(&fa, fd);
		posix_spawnattr_t attr;
		if (posix_spawnattr_init(&attr) != 0) {
			posix_spawn_file_actions_destroy(&fa);
			::close(p[0]); ::close(p[1]);
			return;
		}
		// its own group: a terminal's SIGINT must not end it before tau
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_setpgroup(&attr, 0);
		// read fails at end-of-file: tau is gone
		const std::string group_arg = std::to_string(group);
		std::vector<char*> args{
			const_cast<char*>("sh"), const_cast<char*>("-c"),
			const_cast<char*>("read -r line; kill -s KILL -- \"-$1\""),
			const_cast<char*>("sh"), const_cast<char*>(group_arg.c_str()),
			nullptr };
		pid_t sh;
		if (posix_spawn(&sh, "/bin/sh", &fa, &attr, args.data(), environ)
			== 0) { pid_ = sh; write_end_ = p[1]; }
		else ::close(p[1]);
		::close(p[0]);
		posix_spawnattr_destroy(&attr);
		posix_spawn_file_actions_destroy(&fa);
	}
	parent_death_guard(const parent_death_guard&) = delete;
	parent_death_guard& operator=(const parent_death_guard&) = delete;
	~parent_death_guard() { release(); }
	/// Ends the guard: the shell dies first, then the pipe closes, so the
	/// group is left alone. Call it before the child is reaped, while the
	/// group id is still its own.
	void release() {
		if (pid_ <= 0) return;
		::kill(pid_, SIGKILL);
		while (::waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
		::close(write_end_);
		pid_ = -1;
		write_end_ = -1;
	}
private:
	pid_t pid_ = -1;
	int write_end_ = -1;
};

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

	// The named files open here, so a file that cannot be opened is
	// reported as itself and not as a command that was not found.
	int in_fd = -1, err_fd = -1;
	auto close_files = [&] {
		if (in_fd >= 0) ::close(in_fd);
		if (err_fd >= 0) ::close(err_fd);
	};
	if (!opts.stdin_path.empty()) {
		in_fd = ::open(opts.stdin_path.c_str(), O_RDONLY | O_CLOEXEC);
		if (in_fd < 0) {
			const int e = errno;
			::close(pipefd[0]); ::close(pipefd[1]);
			return r.with_error(code::io_error,
				"failed to open the subprocess stdin file ("
				+ std::string(std::strerror(e)) + ")",
				{{label::name, "open"},
				 {label::value, opts.stdin_path}});
		}
	}
	if (!opts.stderr_path.empty()) {
		err_fd = ::open(opts.stderr_path.c_str(),
			O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (err_fd < 0) {
			const int e = errno;
			close_files();
			::close(pipefd[0]); ::close(pipefd[1]);
			return r.with_error(code::io_error,
				"failed to open the subprocess stderr file ("
				+ std::string(std::strerror(e)) + ")",
				{{label::name, "open"},
				 {label::value, opts.stderr_path}});
		}
	}

	std::vector<char*> cargv;
	cargv.reserve(argv.size() + 1);
	for (const auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
	cargv.push_back(nullptr);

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
	// The child leads its own process group, so the watchdog reaches the
	// processes it starts too: one of them left alive would hold the pipe
	// open and the read below would wait for it.
	pid_t pid;
#ifdef __linux__
	int rc = linux_spawn_child(pid, cargv, pipefd, in_fd, err_fd,
		opts.merge_stderr, opts.deep_stack);
#else
	posix_spawn_file_actions_t fa;
	if (posix_spawn_file_actions_init(&fa) != 0) {
		close_files();
		::close(pipefd[0]); ::close(pipefd[1]);
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess",
			{{label::name, "posix_spawn_file_actions_init"}});
	}
	// Child: stdout -> pipe write end; stderr -> the named file, the stdout
	// pipe (merged), or /dev/null; stdin -> the named file. A descriptor
	// dup2 gives the child does not keep O_CLOEXEC.
	posix_spawn_file_actions_addclose(&fa, pipefd[0]);
	posix_spawn_file_actions_adddup2 (&fa, pipefd[1], STDOUT_FILENO);
	if (err_fd >= 0) {
		posix_spawn_file_actions_adddup2(&fa, err_fd, STDERR_FILENO);
	} else if (opts.merge_stderr) {
		posix_spawn_file_actions_adddup2 (&fa, pipefd[1], STDERR_FILENO);
	} else {
		posix_spawn_file_actions_addopen (&fa, STDERR_FILENO, "/dev/null",
		                                  O_WRONLY, 0);
	}
	posix_spawn_file_actions_addclose(&fa, pipefd[1]);
	if (in_fd >= 0)
		posix_spawn_file_actions_adddup2(&fa, in_fd, STDIN_FILENO);

	posix_spawnattr_t attr;
	if (posix_spawnattr_init(&attr) != 0) {
		posix_spawn_file_actions_destroy(&fa);
		close_files();
		::close(pipefd[0]); ::close(pipefd[1]);
		return r.with_error(code::io_error, "failed to prepare the "
			"subprocess", {{label::name, "posix_spawnattr_init"}});
	}
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&attr, 0);
	// The child starts with the limits of this process.
	const std::optional<rlimit> own_stack = opts.deep_stack
		? raise_stack_limit() : std::nullopt;
	int rc = posix_spawnp(&pid, cargv[0], &fa, &attr, cargv.data(), environ);
	if (own_stack) (void)::setrlimit(RLIMIT_STACK, &*own_stack);
	posix_spawnattr_destroy(&attr);
	posix_spawn_file_actions_destroy(&fa);
#endif
	close_files();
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

	// The group dies with tau (child_processes.h).
	live_child listed(-pid);
#ifndef __linux__
	// posix_spawn gives no parent-death signal: a SIGKILL of tau would
	// leave the child running, so a guard ends its group then.
	parent_death_guard guard(pid, { pipefd[0], pipefd[1] });
#endif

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
	const int64_t timeout_ms = spawn_timeout_ms(timeout_sec, opts);
	if (timeout_ms > 0 || command.bound()) {
		killer = std::thread([pid, timeout_ms, command, &done, &fired,
			&stopped_for]()
		{
			using clock = std::chrono::steady_clock;
			const auto own = clock::now()
				+ std::chrono::milliseconds(timeout_ms);
			const auto step = command.bound()
				? std::chrono::milliseconds(50)
				: std::chrono::milliseconds(timeout_ms);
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
				if (timeout_ms > 0 && clock::now() >= own) {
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
	bool unneeded = false;
	try {
		if (worked_meanwhile(opts, [&] {
			pollfd p{ pipefd[0], POLLIN, 0 };
			return ::poll(&p, 1, 0) > 0; }))
		{
			unneeded = true;
			::kill(-pid, SIGKILL);
		}
		for (;;) {
			ssize_t n = ::read(pipefd[0], buf.data(), buf.size());
			if (n > 0) out.append(buf.data(), buf.data() + n);
			else if (n == 0) break;
			else if (errno == EINTR) continue;
			else break;
		}
	} catch (...) {
		// the output does not fit, or the work beside the child ended with
		// an exception: the child's group ends, the watchdog stops, and the
		// child is reaped
		::kill(-pid, SIGKILL);
		::close(pipefd[0]);
		done.stop();
		if (killer.joinable()) killer.join();
#ifndef __linux__
		guard.release();
#endif
		int st = 0;
		while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
		throw;
	}
	::close(pipefd[0]);

	// A child may close its stdout and keep running, so the watchdog stays
	// up until the child has exited. It stops BEFORE the child is reaped:
	// after waitpid returns the pid may already belong to another process,
	// and a watchdog firing in that window would signal it instead.
	// waitid with WNOWAIT waits for the exit and leaves the child unreaped.
	siginfo_t exited{};
	while (::waitid(P_PID, static_cast<id_t>(pid), &exited,
		WEXITED | WNOWAIT) < 0 && errno == EINTR) {}
	done.stop();
	if (killer.joinable()) killer.join();
	listed.release();
#ifndef __linux__
	guard.release(); // before the reap, while the group id is still ours
#endif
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
	if (unneeded) return spawn_not_needed(std::move(r), argv[0]);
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

#endif // __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__
