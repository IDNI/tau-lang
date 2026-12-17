// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A stand-in for tau that prints the answer a case expects and then crashes,
// for check_direct_crash.cmake: on Windows by a fail-fast (0xC0000409, what an
// abort() of the UCRT becomes), elsewhere by SIGABRT.

#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <intrin.h>
#endif

int main() {
	std::fputs("%1: T\n", stdout);
	std::fflush(stdout);
#ifdef _WIN32
	__fastfail(7); // FAST_FAIL_FATAL_APP_EXIT
#else
	std::abort();
#endif
}
