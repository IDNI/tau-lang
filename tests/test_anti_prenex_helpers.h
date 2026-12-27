// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__
#define __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__

// Helpers shared by the anti-prenex suites; include after test_tau_helpers.h.
// Apart from test_tau_helpers.h, so that no other suite compiles the module.
#include "anti_prenex/foundations/options.h"
#include "anti_prenex/normalisers/nnf.h"

#include <chrono>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/// Phase 1's operator normalisation, then its NNF, in the pipeline's order
/// (anti_prenex.md §3); the simplification is left to the caller.
inline tref normalised(tref body) {
	return anti_prenexing::to_canonically_factored_nnf<node_t>(
		anti_prenexing::normalize_operators<node_t>(body));
}

/// `solver_turns` for the scope of one case, restored on the way out; empty
/// unless given, for a case that tests the sweep itself.
struct solver_turns_guard {
	const std::vector<std::chrono::steady_clock::duration> saved =
		anti_prenexing::solver_turns;
	explicit solver_turns_guard(
		std::vector<std::chrono::steady_clock::duration> turns = {})
	{
		anti_prenexing::solver_turns = std::move(turns);
	}
	~solver_turns_guard() { anti_prenexing::solver_turns = saved; }
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TESTS__TEST_ANTI_PRENEX_HELPERS_H__
