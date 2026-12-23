// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What every suite includes first: doctest's macros, the names of the tau
// namespaces and the hooks main() calls. The implementation half of doctest,
// main() and the benchmark listener are the same in every suite, so
// tests/test_main.cpp compiles them once, for the library TAU_test_main that
// every suite links (tests/CMakeLists.txt).

#ifndef __IDNI__TAU__TESTS__TEST_INIT_H__
#define __IDNI__TAU__TESTS__TEST_INIT_H__

#include <cassert>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>
#include "quiet_doctest.h"
#include "defs.h"
#include "logging.h"
#include "test_env.h"
#include "utility/diagnostics.h"
#include "utility/options.h"
// Only the preprocessing/solver placement/cvc5-option parameters, not the
// machinery behind them: this header is included before any tau header in
// every test TU, so it must not pull the tau tree in ahead of them. That is
// exactly why heuristics/preprocess_placement.h and
// backends/cvc5/cvc5_options.h are dependency-free.
#include "heuristics/preprocess_placement.h"
#include "backends/cvc5/cvc5_options.h"
// dependency-free as well: main() (test_main.cpp) starts a bounded child of
// the suite
#include "bounded_call.h"

using namespace std;

namespace idni {}
namespace idni::tau_lang {}

using namespace idni;
// These bring every tau name into the global namespace, where a few of them
// collide with the platform headers. On macOS doctest's implementation half
// (tests/test_main.cpp) includes <sys/sysctl.h>, and <sys/ucred.h> declares a
// global `struct label` that makes an unqualified `label::` ambiguous; write
// `tau_lang::label::` in a test instead.
using namespace idni::tau_lang;

#if defined(_WIN32)
// Windows has no POSIX setenv/unsetenv; MinGW-w64 and MSVC both carry
// _putenv_s, and an empty value removes the variable, which is unsetenv.
inline int setenv(const char* name, const char* value, int overwrite) {
	if (!name || !value) return -1;
	if (!overwrite) {
		auto old = test_env(name);
		old.print_pending();
		if (!old.has_value()) return -1;
		if (old.value()) return 0;
	}
	return _putenv_s(name, value) == 0 ? 0 : -1;
}
inline int unsetenv(const char* name) {
	if (!name) return -1;
	return _putenv_s(name, "") == 0 ? 0 : -1;
}
#endif

#if defined(_WIN32) && defined(_MSC_VER)
// _CRT_DECLARE_NONSTDC_NAMES=0 hides the CRT's popen alias, so map the
// names here for the tests that use them; MinGW-w64 declares them itself.
#define popen  _popen
#define pclose _pclose
#endif

// Set by test_helpers.h once node_t is known; stays a bare pointer here
// so this header, which must not pull in the tau tree, never has to.
inline idni::diagnostics::result<void> (*test_tau_init_hook)() = nullptr;

// Set by test_helpers.h beside test_tau_init_hook; main() calls it once
// every case (or the worker) has run and before any static destructor, so
// the constant pool is cleared after the last case and never between two.
inline void (*test_tau_cleanup_hook)() = nullptr;

// Set by a suite that must re-execute itself as a worker process: main()
// hands argv over before doctest runs, and the hook returns the worker's
// exit code, or -1 when it does not recognize the invocation.
inline int (*test_child_hook)(int argc, char** argv) = nullptr;

#endif // __IDNI__TAU__TESTS__TEST_INIT_H__
