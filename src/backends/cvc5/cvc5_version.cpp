// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// make_cvc5_term_manager: the global cvc5_term_manager of cvc5.h, created
// after checking that the loaded cvc5 library is the release Tau was
// compiled against (see cvc5_version.h). One translation unit carries the
// version, so the check is the same wherever cvc5.h is included.

#include <cstdio>
#include <cstdlib>
#include <string>

#include <cvc5/cvc5.h>

#include "backends/cvc5/cvc5_version.h"

#ifndef TAU_CVC5_BUILD_VERSION
#error "TAU_CVC5_BUILD_VERSION is not set: src/CMakeLists.txt sets it from the cvc5 package found at configure time"
#endif

namespace idni::tau_lang {

cvc5::TermManager& make_cvc5_term_manager() {
	std::string loaded;
	{
		// A term manager of its own, so the probe adds nothing to the one
		// every bv term lives in.
		cvc5::TermManager probe_tm;
		cvc5::Solver probe(probe_tm);
		loaded = probe.getVersion();
	}
	if (const std::string err =
		cvc5_version_mismatch(TAU_CVC5_BUILD_VERSION, loaded);
		!err.empty())
	{
		// This runs while static objects are initialised, before main and
		// before any logging is set up: write the message directly and end
		// the process without running exit handlers of half-built statics.
		std::fputs(err.c_str(), stderr);
		std::fputc('\n', stderr);
		std::fflush(stderr);
		std::_Exit(EXIT_FAILURE);
	}
	return *new cvc5::TermManager();
}

} // namespace idni::tau_lang
