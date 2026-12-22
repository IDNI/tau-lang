// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The precompiled header of the C++ suites (TAU_TEST_PCH, tests/CMakeLists.txt):
// the prefix every suite starts with, parsed once instead of once per suite.
// The headers and their extern template declarations take most of a typical
// suite's parse time and memory. It holds nothing a suite would not include
// first anyway, in the same order, so a suite compiles the same without it.

#include "extern_template_test_pack.h"
#include "test_init.h"
