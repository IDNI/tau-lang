// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Names that platform headers define as macros cannot be identifiers here:
// the macOS SDK defines TRUE and FALSE (mach/boolean.h), the Windows SDK near
// and far (minwindef.h). A global struct label of the macOS SDK makes the bare
// name ambiguous where a namespace imports another label. This file compiles
// the library's headers with those names set, as a build there does.
#define TRUE 1
#define FALSE 0
#define near
#define far
struct label;

#include "test_init.h"
#include "test_tau_helpers.h"
#include "satisfiability.h"

TEST_SUITE("platform macros") {

	TEST_CASE("the headers compile with the names of the platforms set") {
		CHECK(TRUE == 1);
		CHECK(FALSE == 0);
	}
}
