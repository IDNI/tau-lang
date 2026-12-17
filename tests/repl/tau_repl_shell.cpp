// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The shell of a REPL case, and the recorder of each tau it starts (POSIX).
//
//   bash <args>                   (this program, built as `bash`) runs the real
//                                 bash with <args> as the case's shell
//   bash --exec <prog> <args>     the same for a case that is no bash command
//                                 line (a cmake -P checker)
//   bash --record <prog> <args>   runs <prog> for the launcher tau-run
//
// A ctest case passes on its transcript whatever its exit status, and a case
// may filter the output of tau (`2>&1 | grep '^%'`) or keep its status in a
// variable, so neither the status nor a line tau-run prints can show that tau
// ended by a signal. The recorder therefore writes how each program it starts
// ended, as the kernel reports it, to the file TAU_REPL_STATUS_FILE names:
// `signal <n>` or `exit <n>`, one line each. It then ends as its program did,
// by the same signal, so a launcher that ctest or a checker starts without the
// shell still shows the signal. The shell creates that file for the case, runs it, and when a line
// says `signal`, prints "tau-repl-test: the program ended abnormally (signal
// <n>)" on stderr and ends itself by that signal, without a core file. ctest
// fails a test ended by a signal under any pass pattern and also under
// WILL_FAIL. An exit status above 128 is an exit, not a signal.
//
// A case whose launcher could not start its program (`nostart <errno>`), or
// that started no program through a launcher at all (a launcher path the
// shell split, a missing tau), is failed the same way, by SIGABRT, unless it
// exits with 77, the skip status of the REPL cases.
//
// Both forward the signals a test runner or a case sends to their own process
// id (HUP, INT, QUIT, TERM, USR1, USR2, ALRM) to the program they run, as if
// the launcher had exec'd it.

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef TAU_REPL_REAL_BASH
#define TAU_REPL_REAL_BASH "/bin/bash"
#endif

namespace {

const char* const marker = "tau-repl-test: the program ended abnormally";
volatile sig_atomic_t child_pid = 0;
const int forwarded[] = { SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGUSR1, SIGUSR2,
	SIGALRM };

extern "C" void forward(int sig) {
	if (child_pid > 0) kill(static_cast<pid_t>(child_pid), sig);
}

// Appends <line> to the status file of the case, if there is one. One write
// of a short line to an O_APPEND file stays whole beside the lines of the
// other programs of the same case.
void append_record(const std::string& line) {
	const char* file = std::getenv("TAU_REPL_STATUS_FILE");
	if (!file || !*file) return;
	int fd = open(file, O_WRONLY | O_APPEND | O_CREAT, 0600);
	if (fd < 0) return;
	ssize_t n = write(fd, line.data(), line.size());
	(void)n;
	close(fd);
}

// Runs argv[0] with argv, forwarding signals; returns the wait status, or -1
// when the program could not be forked or waited for (reported on stderr).
int run(const std::vector<char*>& argv) {
	struct sigaction sa;
	std::memset(&sa, 0, sizeof sa);
	sa.sa_handler = forward;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	pid_t pid = fork();
	if (pid < 0) {
		std::perror("tau-repl-test: fork");
		return -1;
	}
	if (pid == 0) {
		execvp(argv[0], argv.data());
		const int e = errno;
		std::fprintf(stderr, "tau-repl-test: cannot run %s: %s\n",
			argv[0], std::strerror(e));
		append_record("nostart " + std::to_string(e) + "\n");
		_exit(127);
	}
	child_pid = pid;
	for (int sig : forwarded) sigaction(sig, &sa, nullptr);
	int status = 0;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) {
			std::perror("tau-repl-test: waitpid");
			return -1;
		}
	child_pid = 0;
	return status;
}

// The exit status a shell gives for the wait status <status>.
int shell_status(int status) {
	if (status < 0) return 127;
	if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
	return WEXITSTATUS(status);
}

// Ends this process by <sig> without a core file, as ctest must see it.
[[noreturn]] void end_by(int sig) {
	struct rlimit none = { 0, 0 };
	setrlimit(RLIMIT_CORE, &none);
	std::fflush(stderr);
	std::signal(sig, SIG_DFL);
	sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, sig);
	sigprocmask(SIG_UNBLOCK, &set, nullptr);
	raise(sig);
	std::signal(SIGABRT, SIG_DFL);
	std::abort();
}

int record(int argc, char** argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: %s --record <program> [args...]\n",
			argv[0]);
		return 2;
	}
	std::vector<char*> args(argv + 2, argv + argc);
	args.push_back(nullptr);
	const int status = run(args);
	if (status < 0) return shell_status(status);
	append_record((WIFSIGNALED(status)
		? "signal " + std::to_string(WTERMSIG(status))
		: "exit " + std::to_string(WEXITSTATUS(status))) + "\n");
	if (WIFSIGNALED(status)) {
		std::fprintf(stderr, "%s (signal %d)\n", marker, WTERMSIG(status));
		end_by(WTERMSIG(status));
	}
	return WEXITSTATUS(status);
}

int case_shell(int argc, char** argv) {
	const char* tmp = std::getenv("TMPDIR");
	std::string path = std::string(tmp && *tmp ? tmp : "/tmp")
		+ "/tau-repl-case.XXXXXX";
	std::vector<char> name(path.begin(), path.end());
	name.push_back('\0');
	int fd = mkstemp(name.data());
	if (fd < 0) {
		std::perror("tau-repl-test: mkstemp");
		return 2;
	}
	close(fd);
	setenv("TAU_REPL_STATUS_FILE", name.data(), 1);
	std::vector<char*> args;
	static char bash[] = TAU_REPL_REAL_BASH;
	int first = 1;
	if (argc >= 3 && std::strcmp(argv[1], "--exec") == 0) first = 2;
	else args.push_back(bash);
	for (int i = first; i < argc; ++i) args.push_back(argv[i]);
	args.push_back(nullptr);
	const int status = run(args);
	int sig = 0, records = 0, nostart = 0;
	if (FILE* f = std::fopen(name.data(), "r")) {
		char word[16];
		int n = 0;
		while (std::fscanf(f, "%15s %d", word, &n) == 2) {
			++records;
			if (std::strcmp(word, "signal") == 0) {
				std::fprintf(stderr, "%s (signal %d)\n", marker, n);
				if (sig == 0) sig = n;
			} else if (std::strcmp(word, "nostart") == 0) {
				std::fprintf(stderr, "%s (a launcher could not start "
					"its program: %s)\n", marker, std::strerror(n));
				++nostart;
			}
		}
		std::fclose(f);
	}
	std::remove(name.data());
	if (sig) end_by(sig);
	if (nostart) end_by(SIGABRT);
	if (records == 0 && shell_status(status) != 77) {
		std::fprintf(stderr, "%s (the case started no program through "
			"a launcher; exit status %d)\n", marker, shell_status(status));
		end_by(SIGABRT);
	}
	// a case whose shell itself a signal ended ends the same way
	if (status >= 0 && WIFSIGNALED(status)) end_by(WTERMSIG(status));
	return shell_status(status);
}

} // namespace

int main(int argc, char** argv) {
	if (argc >= 2 && std::strcmp(argv[1], "--record") == 0)
		return record(argc, argv);
	return case_shell(argc, argv);
}
