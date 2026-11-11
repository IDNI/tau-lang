// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The two questions the benchmark asks the tau library about a formula given
// as text; each is meant to run inside a child (runner.h). Both parse the
// text afresh, so a failing instance replays from its printed formula alone,
// and both throw when the text does not parse. The parse runs uncapped and
// outside the child's time limit, the question under both. `ms` times the
// question only.

#ifndef __IDNI__TAU__BENCHMARK__COMMON__ENGINE_H__
#define __IDNI__TAU__BENCHMARK__COMMON__ENGINE_H__

#include "runner.h"

namespace bench {

/// `anti_prenexing::anti_prenex`: `T`, `F`, `open` with the binders left, or
/// `timeout` past its time limit; with `residual`, the result as text too.
/// `timeout_s` is the child's limit (runner.h); the call's own limit ends a
/// little before it.
verdict engine_verdict(const std::string& formula, double timeout_s,
	bool residual = false);

/// `bv_formula_sat_status` on the closed formula: `T` (sat), `F` (unsat),
/// `unknown`, or `untranslated` when the solver cannot read it.
verdict oracle_verdict(const std::string& formula);

} // namespace bench

#endif // __IDNI__TAU__BENCHMARK__COMMON__ENGINE_H__
