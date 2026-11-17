// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__
#define __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__

// Helpers shared by the anti-prenex suites; include after test_tau_helpers.h.
// Apart from test_tau_helpers.h, so that no other suite compiles the module.
#include "anti_prenex/normalisers/nnf.h"

namespace idni::tau_lang {

/// Phase 1's operator normalisation, then its NNF, in the pipeline's order
/// (anti_prenex.md §3); the simplification is left to the caller.
inline tref normalised(tref body) {
	return anti_prenexing::to_canonically_factored_nnf<node_t>(
		anti_prenexing::normalize_operators<node_t>(body));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__
