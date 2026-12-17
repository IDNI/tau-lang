// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_lang_api.h
 * @brief The engine functions under the C++ API, and what a caller that
 * calls them directly has to do itself.
 *
 * The C++ API is `api<node>` (api.h): it parses, normalizes, decides, solves
 * and runs, and reports every failure in a `result<T>`. It is not stable
 * (api.h). Call `tau_init<node>()` (api.h) once before the first parse.
 *
 * The api builds on three engine functions. A caller that uses them
 * directly does the preparation the api does:
 *
 * - `get_nso_rr<node>(tref)` (tau_tree.tmpl.h) splits a parsed
 *   specification (`tree<node>::get(text)`) into its definitions and its
 *   main formula, and classifies its io variables. It applies no definition
 *   and does not normalize.
 * - `is_tau_formula_sat<node>(fm, start_time, output)` (satisfiability.h)
 *   answers whether `fm` is satisfiable: whether it can run forever whatever
 *   its inputs, which for full LTL is realizability. `fm` must not be null.
 *   `api<node>::sat` shows the preparation it expects: the formula is
 *   normalized first (`api<node>::normalize_formula`), except that a formula
 *   with full-LTL operators whose normal form still holds a data quantifier
 *   goes in as written. A question it cannot decide is an error, not
 *   `false`.
 * - `run<node>(fm, ctx, steps)` (interpreter.h) executes `fm` over the
 *   streams of `ctx`. It refuses what the REPL's `run` refuses: a time t
 *   outside every temporal operator (write `always (...)` around it), a
 *   free variable and a stream named with a prefix Tau keeps for its own
 *   streams. `api<node>::get_interpreter` and `api<node>::step` are the
 *   api's way to the same.
 *
 * The options that steer these functions (`ltl-alg`, `ltl-verify-strategy`,
 * ...) are those that `tau --help` lists, read and written through
 * `idni::options()` or their `TAU_` variables. `time-limit` and
 * `memory-limit` bound a command, which these functions do not open: a
 * caller runs them inside `within_limits` (global_limits.h) for the two
 * limits to apply.
 */

#ifndef __IDNI__TAU__TAU_LANG_API_H__
#define __IDNI__TAU__TAU_LANG_API_H__

#include "tau.h"
#include "interpreter.h"

#endif // __IDNI__TAU__TAU_LANG_API_H__
