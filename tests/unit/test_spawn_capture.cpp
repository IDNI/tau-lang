// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "spawn_capture.h"

#include <chrono>
#include <functional>
#include <thread>
#include <vector>

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <signal.h>
#include <spawn.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace idni::tau_lang;
// label is named in full below: the macOS <sys/ucred.h> declares a global
// struct label, which this using-directive makes ambiguous.

// Whether some node of @p rep names @p text as its value.
static bool names_value(const report& rep, const std::string& text) {
	for (const auto& n : rep.nodes())
		if (node_attr_text(rep, n, idni::tau_lang::label::value) == text)
			return true;
	return false;
}

#if !defined(__EMSCRIPTEN__)
// A folder that does not exist, and a command every platform has.
static std::string missing_dir() {
#ifdef _WIN32
	return "C:\\nonexistent-tau-dir";
#else
	return "/nonexistent-tau-dir";
#endif
}
static std::string trivial_command() {
#ifdef _WIN32
	return "whoami";
#else
	return "true";
#endif
}

TEST_SUITE("spawn_capture named files") {

	TEST_CASE("a stdin file that cannot be opened is named") {
		spawn_options o;
		o.stdin_path = missing_dir() + "/in.txt";
		auto r = spawn_capture({ trivial_command() }, 0,
			[](int c) { return c == 0; }, o);
		REQUIRE( r.has_error() );
		CHECK( report_has_code(r.report(), code::io_error) );
		CHECK( !report_has_code(r.report(), code::not_found) );
		CHECK( names_value(r.report(), o.stdin_path) );
	}

	TEST_CASE("a stderr file that cannot be created is named") {
		spawn_options o;
		o.stderr_path = missing_dir() + "/err.log";
		auto r = spawn_capture({ trivial_command() }, 0,
			[](int c) { return c == 0; }, o);
		REQUIRE( r.has_error() );
		CHECK( report_has_code(r.report(), code::io_error) );
		CHECK( names_value(r.report(), o.stderr_path) );
	}

}
#endif

#ifdef _WIN32
TEST_SUITE("spawn_capture child processes") {

	// The job object ends the tree, so a grandchild holding the pipe does
	// not keep the read waiting past the bound.
	TEST_CASE("a timeout ends a grandchild that holds the pipe") {
		const auto start = std::chrono::steady_clock::now();
		auto r = spawn_capture({ "cmd", "/c",
			"start /b ping -n 60 127.0.0.1 & ping -n 60 127.0.0.1" }, 2);
		const double s = std::chrono::duration<double>(
			std::chrono::steady_clock::now() - start).count();
		CHECK( r.has_error() );
		CHECK( report_attr_value(r.report(),
			idni::tau_lang::label::timeout) == 2 );
		CHECK( s < 20 );
	}
}
#endif

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
TEST_SUITE("spawn_capture child processes") {

	// A tool that recurses on a formula nested an `X` per step of a delay
	// (spawn_options::deep_stack) gets the hard limit of the stack; any other
	// child keeps the limit of this process, which does not change.
	TEST_CASE("a child with a deep stack gets the hard limit of the stack") {
		auto limit_in_child = [](const char* command, bool deep) {
			spawn_options opts;
			opts.deep_stack = deep;
			auto out = spawn_capture({ "/bin/sh", "-c", command }, 10,
				[](int c) { return c == 0; }, opts);
			REQUIRE( out.has_value() );
			return out.value();
		};
		rlimit before{}, after{};
		REQUIRE( ::getrlimit(RLIMIT_STACK, &before) == 0 );
		const std::string hard = limit_in_child("ulimit -H -s", false);
		const std::string soft = limit_in_child("ulimit -S -s", false);
		CHECK( limit_in_child("ulimit -S -s", true) == hard );
		CHECK( limit_in_child("ulimit -S -s", false) == soft );
		REQUIRE( ::getrlimit(RLIMIT_STACK, &after) == 0 );
		CHECK( after.rlim_cur == before.rlim_cur );
		CHECK( after.rlim_max == before.rlim_max );
	}

	// A child closing its stdout ends the read, not the bound.
	TEST_CASE("a child that closes its stdout is still timed out") {
		const auto start = std::chrono::steady_clock::now();
		auto r = spawn_capture({ "sh", "-c", "exec >&-; exec sleep 30" }, 1);
		const double s = std::chrono::duration<double>(
			std::chrono::steady_clock::now() - start).count();
		CHECK( r.has_error() );
		CHECK( report_attr_value(r.report(),
			idni::tau_lang::label::timeout) == 1 );
		CHECK( s < 10 );
	}

	using tool_work = std::function<bool(const std::function<bool()>&)>;

	TEST_CASE("work beside a child that is done first ends the child") {
		const auto start = std::chrono::steady_clock::now();
		size_t calls = 0;
		const tool_work work = [&](const std::function<bool()>& answered) {
			++calls;
			CHECK( !answered() );
			return true;
		};
		const work_beside_tools_scope beside(work);
		auto r = spawn_capture({ "sleep", "30" });
		const double s = std::chrono::duration<double>(
			std::chrono::steady_clock::now() - start).count();
		CHECK( r.has_error() );
		CHECK( calls == 1 );
		CHECK( s < 10 );
	}

	// More than a pipe holds: the child waits for the reader, so the work has
	// to stop when the child has written, not when it has ended.
	TEST_CASE("work beside a child stops when the child answers") {
		size_t asked = 0;
		const tool_work work = [&](const std::function<bool()>& answered) {
			while (!answered()) ++asked,
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			return false;
		};
		const work_beside_tools_scope beside(work);
		auto r = spawn_capture({ "sh", "-c", "sleep 0.2; "
			"head -c 300000 /dev/zero | tr '\\0' x" }, 30);
		REQUIRE( r.has_value() );
		CHECK( r.value().size() == 300000 );
		CHECK( asked > 0 );
	}

	TEST_CASE("work beside a child that ends without a word") {
		const tool_work work = [](const std::function<bool()>& answered) {
			while (!answered())
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			return false;
		};
		const work_beside_tools_scope beside(work);
		auto r = spawn_capture({ "true" }, 30);
		REQUIRE( r.has_value() );
		CHECK( r.value().empty() );
	}

	TEST_CASE("an exception of the work beside a child ends the child") {
		const auto start = std::chrono::steady_clock::now();
		struct stop {};
		const tool_work work = [](const std::function<bool()>&) -> bool {
			throw stop{}; };
		const work_beside_tools_scope beside(work);
		CHECK_THROWS_AS( (void) spawn_capture({ "sleep", "30" }), stop );
		CHECK( std::chrono::duration<double>(
			std::chrono::steady_clock::now() - start).count() < 10 );
	}

	TEST_CASE("the work of a question goes on beside each tool it starts") {
		size_t calls = 0;
		const tool_work work = [&](const std::function<bool()>& answered) {
			++calls;
			// a tool that the work starts has none beside it
			CHECK( spawn_capture({ "true" }).has_value() );
			while (!answered()) std::this_thread::sleep_for(
				std::chrono::milliseconds(1));
			return false;
		};
		{
			const work_beside_tools_scope beside(work);
			CHECK( spawn_capture({ "true" }).has_value() );
			CHECK( spawn_capture({ "true" }).has_value() );
		}
		CHECK( calls == 2 );
		CHECK( spawn_capture({ "true" }).has_value() );
		CHECK( calls == 2 );
	}

	TEST_CASE("the named files still reach the child") {
		const std::string dir = "/tmp/tau-spawn-files-"
			+ std::to_string(::getpid());
		REQUIRE( std::system(("mkdir -p " + dir
			+ " && printf hello > " + dir + "/in.txt").c_str()) == 0 );
		spawn_options o;
		o.stdin_path = dir + "/in.txt";
		o.stderr_path = dir + "/err.log";
		auto r = spawn_capture({ "sh", "-c", "cat; echo oops >&2" }, 10,
			[](int c) { return c == 0; }, o);
		REQUIRE( r.has_value() );
		CHECK( r.value() == "hello" );
		std::string err;
		if (FILE* f = std::fopen(o.stderr_path.c_str(), "r")) {
			char buf[64];
			err.assign(buf, std::fread(buf, 1, sizeof buf, f));
			std::fclose(f);
		}
		CHECK( err == "oops\n" );
		(void)!std::system(("rm -rf " + dir).c_str());
	}

	// A worker spawns a child that holds a pipe; once the worker is ended
	// by SIGTERM, the pipe closes only when the child is gone too.
	TEST_CASE("a child does not outlive the process that spawned it") {
		int p[2];
		REQUIRE( ::pipe(p) == 0 );
		const pid_t worker = ::fork();
		REQUIRE( worker >= 0 );
		if (worker == 0) {
			::close(p[0]);
			// SIGTERM ends the worker as it ends tau, not through the
			// crash report of the test framework
			::signal(SIGTERM, SIG_DFL);
			(void)!::write(p[1], "r", 1);
			(void)spawn_capture({ "sh", "-c", "exec sleep 60" });
			::_exit(0);
		}
		::close(p[1]);
		char c = 0;
		REQUIRE( ::read(p[0], &c, 1) == 1 );
		// time for the spawn: the child is in the list once it runs
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		::kill(worker, SIGTERM);
		int st = 0;
		::waitpid(worker, &st, 0);
		CHECK( WIFSIGNALED(st) );
		CHECK( WTERMSIG(st) == SIGTERM );
		pollfd pf{ p[0], POLLIN, 0 };
		const int n = ::poll(&pf, 1, 10'000);
		CHECK( n == 1 );
		if (n == 1) CHECK( ::read(p[0], &c, 1) == 0 );
		::close(p[0]);
	}

#ifdef __linux__
	// A SIGKILL leaves no handler to run: the parent-death signal ends the
	// child.
	TEST_CASE("a child does not outlive a SIGKILL of its parent") {
		int p[2];
		REQUIRE( ::pipe(p) == 0 );
		const pid_t worker = ::fork();
		REQUIRE( worker >= 0 );
		if (worker == 0) {
			::close(p[0]);
			(void)!::write(p[1], "r", 1);
			(void)spawn_capture({ "sh", "-c", "exec sleep 60" });
			::_exit(0);
		}
		::close(p[1]);
		char c = 0;
		REQUIRE( ::read(p[0], &c, 1) == 1 );
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		::kill(worker, SIGKILL);
		::waitpid(worker, nullptr, 0);
		pollfd pf{ p[0], POLLIN, 0 };
		const int n = ::poll(&pf, 1, 10'000);
		CHECK( n == 1 );
		if (n == 1) CHECK( ::read(p[0], &c, 1) == 0 );
		::close(p[0]);
	}
#endif

	// The fallback of the platforms without a parent-death signal, run
	// here as well: a worker starts a sleeping command in its own group
	// with a guard, and tells the id of the group. With @p release the
	// worker ends the guard first, as spawn_capture does when the command
	// has ended.
	static pid_t guarded_worker(int out[2], int ready[2], bool release) {
		const pid_t worker = ::fork();
		if (worker != 0) return worker;
		::close(out[0]); ::close(ready[0]);
		posix_spawn_file_actions_t fa;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, out[1], STDOUT_FILENO);
		posix_spawnattr_t attr;
		posix_spawnattr_init(&attr);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_setpgroup(&attr, 0);
		char* argv[] = { const_cast<char*>("sleep"),
			const_cast<char*>("60"), nullptr };
		pid_t child = 0;
		if (posix_spawnp(&child, "sleep", &fa, &attr, argv, environ) != 0)
			::_exit(1);
		parent_death_guard guard(child, { out[0], out[1] });
		if (release) guard.release();
		(void)!::write(ready[1], &child, sizeof child);
		::pause();
		::_exit(0);
	}

	TEST_CASE("the guard ends the group of a parent killed by SIGKILL") {
		int out[2], ready[2];
		REQUIRE( ::pipe(out) == 0 );
		REQUIRE( ::pipe(ready) == 0 );
		const pid_t worker = guarded_worker(out, ready, false);
		REQUIRE( worker > 0 );
		::close(out[1]); ::close(ready[1]);
		pid_t child = 0;
		REQUIRE( ::read(ready[0], &child, sizeof child) == sizeof child );
		::kill(worker, SIGKILL);
		::waitpid(worker, nullptr, 0);
		// the pipe closes once the command is gone
		pollfd pf{ out[0], POLLIN, 0 };
		const int n = ::poll(&pf, 1, 10'000);
		CHECK( n == 1 );
		char c = 0;
		if (n == 1) CHECK( ::read(out[0], &c, 1) == 0 );
		else ::kill(-child, SIGKILL);
		::close(out[0]); ::close(ready[0]);
	}

	// The control: once the guard is released, the death of the parent
	// leaves the group alone.
	TEST_CASE("a released guard leaves the group alone") {
		int out[2], ready[2];
		REQUIRE( ::pipe(out) == 0 );
		REQUIRE( ::pipe(ready) == 0 );
		const pid_t worker = guarded_worker(out, ready, true);
		REQUIRE( worker > 0 );
		::close(out[1]); ::close(ready[1]);
		pid_t child = 0;
		REQUIRE( ::read(ready[0], &child, sizeof child) == sizeof child );
		::kill(worker, SIGKILL);
		::waitpid(worker, nullptr, 0);
		pollfd pf{ out[0], POLLIN, 0 };
		CHECK( ::poll(&pf, 1, 1'500) == 0 ); // still running
		::kill(-child, SIGKILL);
		CHECK( ::poll(&pf, 1, 10'000) == 1 );
		::close(out[0]); ::close(ready[0]);
	}
}
#endif
