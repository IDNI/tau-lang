// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__
#define __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__

#include "spawn_capture.h" // Only for IDE resolution, not really needed.

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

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
#include "logging.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "spawn_capture"

namespace idni::tau_lang {

#if defined(__EMSCRIPTEN__)
inline std::string spot_tool_path(const std::string&) { return {}; }
#else
// The package carries patched tools. Prefer them to PATH unless spot-bin
// overrides them. The executable is in bin or at the root of a macOS package.
inline std::string find_in_spot_dirs(const auto& search) {
	if (!spot_bin_param.empty())
		if (auto p = search(spot_bin_param); !p.empty()) return p;
	const auto self = self_exe_path();
	if (self.empty()) return {};
	namespace fs = std::filesystem;
	const auto dir = fs::path(self).parent_path();
	const auto tools = fs::path("libexec") / "tau" / "spot";
	auto p = search((dir / ".." / tools).lexically_normal().string());
	return p.empty() ? search((dir / tools).string()) : p;
}

inline std::string find_on_path(const std::string& path, char sep,
	const auto& search)
{
	for (size_t start = 0; ; ) {
		const auto end = path.find(sep, start);
		auto p = search(path.substr(start, end - start));
		if (!p.empty() || end == std::string::npos) return p;
		start = end + 1;
	}
}
#endif

// A report text label needs text: the parser's report cannot hold an empty
// string under one, so a silent child says so instead.
inline std::string spawn_output_text(const std::string& out) {
	return out.empty() ? std::string("(no output)")
		: truncate_for_message(out);
}

// Wake the watchdog on exit, so joining it costs no polling interval.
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

// The work of the caller while the child runs, its own (spawn_options::meanwhile) or that
// of the question that started it (work_beside_tools); true when the child's answer is
// not needed any more.
inline bool worked_meanwhile(const spawn_options& opts,
	const std::function<bool()>& ended)
{
	if (opts.meanwhile) return opts.meanwhile(ended);
	const scoped_value beside{ work_beside_tools, nullptr };
	return beside.outer && (*beside.outer)(ended);
}

#ifndef __EMSCRIPTEN__
struct spawned_child;
inline result<std::string> capture_child(spawned_child& child,
	const std::string& name, int timeout_sec,
	const std::function<bool(int)>& exit_ok, const spawn_options& opts);
#endif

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

// Spot is never linked, for its licence: its tools run as programs of their own.
// SearchPathA would also try the current directory before PATH, and an ltlsynt.exe
// dropped beside tau must not be picked up. Walk the directories explicitly and
// ignore empty entries on Windows.
inline std::string spot_tool_path(const std::string& name) {
	auto found = [](const std::string& file) {
		return file.size() < MAX_PATH
			&& GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES
				? file : std::string{};
	};
	if (name.find_first_of("\\/") != std::string::npos) return found(name);
	const auto exe = name.ends_with(".exe") ? name : name + ".exe";
	auto search = [&](std::string dir) -> std::string {
		if (dir.empty()) return {};
		if (dir.back() != '\\' && dir.back() != '/') dir += '\\';
		return found(dir + exe);
	};
	if (auto p = find_in_spot_dirs(search); !p.empty()) return p;
	const DWORD size = GetEnvironmentVariableA("PATH", nullptr, 0);
	std::string path(size, '\0');
	if (!size || !GetEnvironmentVariableA("PATH", path.data(), size)) return {};
	path.pop_back();
	return find_on_path(path, ';', search);
}

struct spawned_child {
	HANDLE proc, job, pipe;

	uint64_t bytes() const { return windows_private_bytes(proc); }
	bool expire(spawn_watchdog_stop&) const {
		return job ? TerminateJobObject(job, 128 + 15)
			: TerminateProcess(proc, 128 + 15);
	}
	void kill_now() const {
		if (!job || !TerminateJobObject(job, 128 + 15))
			TerminateProcess(proc, 128 + 15);
	}
	bool ready() const {
		DWORD n = 0;
		// a pipe whose writers are gone cannot be looked into
		return !PeekNamedPipe(pipe, nullptr, 0, nullptr, &n, nullptr) || n > 0;
	}
	void drain(std::string& out) const {
		char buf[4096];
		DWORD n;
		while (ReadFile(pipe, buf, sizeof(buf), &n, nullptr) && n)
			out.append(buf, n);
	}
	void close_pipe() const { CloseHandle(pipe); }
	void wait() const { WaitForSingleObject(proc, INFINITE); }
	std::optional<DWORD> reap() const {
		if (job) CloseHandle(job); // ends any descendants
		DWORD ec = 0;
		GetExitCodeProcess(proc, &ec);
		CloseHandle(proc);
		return ec;
	}
};

inline result<std::string> spawn_capture(const std::vector<std::string>& argv,
	int timeout_sec, std::function<bool(int)> exit_ok,
	const spawn_options& opts)
{
	result<std::string> r;

	if (argv.empty())
		return r.with_error(code::invalid_argument,
			"spawn_capture requires a non-empty argv");

	const auto exe = spot_tool_path(argv[0]);
	if (exe.empty())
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
	// Suspended until it is in the job, so it starts nothing outside it.
	BOOL ok = CreateProcessA(exe.c_str(), cmdline.data(), nullptr, nullptr, TRUE,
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

	spawned_child child{ pi.hProcess, job, rd };
	return capture_child(child, argv[0], timeout_sec, exit_ok, opts);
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

// A probe needs a file. For a launch let exec report its own errors,
// including a directory with search permission and an explicit bad path.
inline std::string posix_tool(const std::string& file, bool probe) {
	std::error_code ec;
	if (::access(file.c_str(), X_OK) != 0) return {};
	if (probe && std::filesystem::is_directory(file, ec)) return {};
	return file;
}

inline std::string spot_local_tool(const std::string& name, bool probe) {
	if (name.find('/') != std::string::npos) return {};
	return find_in_spot_dirs([&](const std::string& dir) {
		return posix_tool(dir + "/" + name, probe);
	});
}

inline std::string posix_path_tool(const std::string& name, bool probe) {
	const char* path = std::getenv("PATH");
	if (!path) path = probe ? "/bin:/usr/bin" : "/usr/local/bin:/usr/bin:/bin";
	return find_on_path(path, ':', [&](const std::string& dir) {
		// POSIX counts an empty entry as the current directory.
		return posix_tool((dir.empty() ? "." : dir) + "/" + name, probe);
	});
}

inline std::string spot_tool_path(const std::string& name) {
	if (name.find('/') != std::string::npos) return posix_tool(name, true);
	auto local = spot_local_tool(name, true);
	return local.empty() ? posix_path_tool(name, true) : local;
}

#ifdef __linux__
/// Starts @p cargv as the leader of a new process group with stdout on the
/// pipe, stderr on @p err_fd or /dev/null, and stdin on
/// @p in_fd when it is open. Unlike posix_spawn it sets a parent-death
/// signal, so the child dies with tau even when tau is killed by SIGKILL.
/// The death signal follows the thread that forks, which waits for the
/// child. Between fork and exec the child makes async-signal-safe calls
/// only. @p deep_stack is spawn_options::deep_stack. Returns 0, or the errno
/// of the failed start.
inline int linux_spawn_child(pid_t& pid, const std::vector<char*>& cargv,
	const int pipefd[2], int in_fd, int err_fd, bool deep_stack)
{
	const std::string name = cargv[0];
	const std::string path = name.find('/') != std::string::npos
		? name : posix_path_tool(name, false);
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

struct spawned_child {
	pid_t pid;
	int pipe;
	live_child listed;
#ifndef __linux__
	// posix_spawn has no parent-death signal.
	parent_death_guard guard;
#endif
	spawned_child(pid_t pid, const int fd[2])
		: pid(pid), pipe(fd[0]), listed(-pid)
#ifndef __linux__
		, guard(pid, { fd[0], fd[1] })
#endif
	{}

	uint64_t bytes() const { return child_memory_bytes(pid, false); }
	void kill_now() const { ::kill(-pid, SIGKILL); }
	bool expire(spawn_watchdog_stop& done) const {
		// A tool or a descendant holding the pipe may ignore SIGTERM.
		::kill(-pid, SIGTERM);
		if (done.wait_for(std::chrono::seconds(2))) kill_now();
		return true;
	}
	bool ready() const {
		pollfd p{ pipe, POLLIN, 0 };
		return ::poll(&p, 1, 0) > 0;
	}
	void drain(std::string& out) const {
		char buf[4096];
		for (;;) {
			ssize_t n = ::read(pipe, buf, sizeof(buf));
			if (n > 0) out.append(buf, static_cast<size_t>(n));
			else if (n == 0 || errno != EINTR) return;
		}
	}
	void close_pipe() const { ::close(pipe); }
	void wait() const {
		siginfo_t exited{};
		while (::waitid(P_PID, static_cast<id_t>(pid), &exited,
			WEXITED | WNOWAIT) < 0 && errno == EINTR) {}
	}
	std::optional<int> reap() {
		listed.release();
#ifndef __linux__
		guard.release();
#endif
		int status = 0;
		while (::waitpid(pid, &status, 0) < 0)
			if (errno != EINTR) return std::nullopt;
		return status;
	}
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
	auto file_error = [&](const char* stream, const std::string& path)
		-> result<std::string>
	{
		const int e = errno;
		close_files();
		::close(pipefd[0]); ::close(pipefd[1]);
		return r.with_error(code::io_error,
			"failed to open the subprocess " + std::string(stream)
			+ " file (" + std::strerror(e) + ")",
			{{label::name, "open"}, {label::value, path}});
	};
	if (!opts.stdin_path.empty()) {
		in_fd = ::open(opts.stdin_path.c_str(), O_RDONLY | O_CLOEXEC);
		if (in_fd < 0) return file_error("stdin", opts.stdin_path);
	}
	if (!opts.stderr_path.empty()) {
		err_fd = ::open(opts.stderr_path.c_str(),
			O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (err_fd < 0) return file_error("stderr", opts.stderr_path);
	}

	std::vector<char*> cargv;
	cargv.reserve(argv.size() + 1);
	for (const auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
	cargv.push_back(nullptr);

	// Only the package and spot-bin replace argv[0]. A PATH lookup keeps
	// the bare name, including when posix_spawnp performs the lookup.
	std::string own = spot_local_tool(argv[0], false);
	if (!own.empty()) cargv[0] = own.data();
	const int child_err = err_fd >= 0 ? err_fd
		: opts.merge_stderr ? pipefd[1] : -1;
	// Give the child its own process group. A surviving descendant
	// could otherwise hold the pipe open after a timeout.
	pid_t pid;
#ifdef __linux__
	int rc = linux_spawn_child(pid, cargv, pipefd, in_fd, child_err,
		opts.deep_stack);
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
	posix_spawn_file_actions_adddup2(&fa, pipefd[1], STDOUT_FILENO);
	if (child_err >= 0)
		posix_spawn_file_actions_adddup2(&fa, child_err, STDERR_FILENO);
	else posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null",
		O_WRONLY, 0);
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

	spawned_child child(pid, pipefd);
	return capture_child(child, argv[0], timeout_sec, exit_ok, opts);
}

#endif // spawn_capture platforms

#ifndef __EMSCRIPTEN__
// Only the watchdog writes the reason. Joining publishes it to the caller.
struct spawn_watchdog {
	spawn_watchdog_stop done;
	std::thread worker;
	limit_kind stopped_for = limit_kind::none;
	bool timed_out = false;

	void start(const spawned_child& child, int timeout_sec, const spawn_options& opts) {
		using std::chrono::milliseconds;
		const auto timeout = opts.timeout_ms > 0 ? milliseconds(opts.timeout_ms)
			: std::chrono::seconds(std::max(timeout_sec, 0));
		const auto command = command_limits::of_command();
		if (!timeout.count() && !command.bound()) return;
		worker = std::thread([this, &child, command, timeout] {
			using std::chrono::steady_clock;
			const auto end = steady_clock::now() + timeout;
			const auto step = command.bound() ? milliseconds(50) : timeout;
			while (done.wait_for(step)) {
				limit_kind k = limit_kind::none;
				try {
					const uint64_t held = command.memory ? child.bytes() : 0;
					if (tool_bytes_told) *tool_bytes_told = held;
					k = command.check(held);
				} catch (...) {
					// A failed measurement cannot unwind out of this thread.
					if (command.memory) k = limit_kind::memory;
				}
				if (k == limit_kind::none
					&& (!timeout.count() || steady_clock::now() < end))
						continue;
				if (child.expire(done)) {
					stopped_for = k;
					timed_out = k == limit_kind::none;
				}
				return;
			}
		});
	}

	void stop() {
		done.stop();
		if (worker.joinable()) worker.join();
		if (tool_bytes_told) *tool_bytes_told = 0;
	}
};

// A child can close stdout and keep running. Watch it through exit, then
// stop the watchdog before reaping it so a reused pid is never signalled.
inline result<std::string> capture_child(spawned_child& child,
	const std::string& name, int timeout_sec,
	const std::function<bool(int)>& exit_ok, const spawn_options& opts)
{
	result<std::string> r;
	spawn_watchdog watch;
	std::string out;
	bool unneeded = false;
	try {
		watch.start(child, timeout_sec, opts);
		unneeded = worked_meanwhile(opts, [&] { return child.ready(); });
		if (unneeded) child.kill_now();
		child.drain(out);
	} catch (...) {
		// the output does not fit, or the work beside the child threw
		child.kill_now();
		child.close_pipe();
		watch.stop();
		child.wait();
		child.reap();
		throw;
	}
	child.close_pipe();
	child.wait();
	watch.stop();
	const auto status = child.reap();
#if defined(_WIN32) && !defined(__CYGWIN__)
	// MinGW Spot writes CRLF, and the HOA and line parsers expect LF.
	out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
	const int exit_code = static_cast<int>(*status);
	const bool signalled = false;
#else
	if (!status) return r.with_error(code::io_error,
		"failed to wait for the subprocess", {{label::name, "waitpid"}});
	const bool signalled = WIFSIGNALED(*status);
	const int exit_code = signalled ? 128 + WTERMSIG(*status)
		: WEXITSTATUS(*status);
#endif
	LOG_DEBUG << "Subprocess " << name << " exited with status " << *status
		<< ", " << out.size() << " bytes on stdout";
	if (watch.stopped_for != limit_kind::none) {
		LOG_DEBUG << "Subprocess " << name << " stopped: "
			<< limit_message(watch.stopped_for);
		reach_limit(watch.stopped_for);
	}
	if (unneeded) return r.with_error(code::runtime_error,
		"the command was ended: its answer is not needed any more",
		{{label::name, name}});
	// The watchdog, not the exit code, tells a timeout from an exit of 143.
	if (watch.timed_out)
		return r.with_error(code::runtime_error,
			"the command was killed by the timeout watchdog",
			{{label::exit_code, exit_code}, {label::timeout, timeout_sec},
			 {label::value, spawn_output_text(out)}});
	if (signalled || !exit_ok(exit_code))
		return r.with_error(code::runtime_error, signalled
			? "the command was killed by a signal"
			: "the command exited with an unexpected code",
			{{label::exit_code, exit_code}, {label::value, spawn_output_text(out)}});
	return r.with_value(std::move(out));
}
#endif

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SPAWN_CAPTURE_TMPL_H__
