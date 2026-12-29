// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file options.h
 * @brief Anti-prenexing foundations: the twelve knobs of the §1 ctx table and
 * the default of §3 `time_limit` as process-wide defaults, plain `inline`
 * globals in a dependency-free header.
 *
 * `ctx::for_component` (ctx.h) copies the first six knobs into a component's
 * ctx when the component is set up. The other six are read bare wherever
 * they are used. `propagate_growth`, which belongs to `SIMPLIFY`,
 * `pin_width_max`, which belongs to the pin sites, and `absorb_occ_max` and
 * `guard_size_max`, which belong to the result joins, run in every phase,
 * with or without a ctx; `expand_case_max`'s budget spans the components of
 * a call; `solver_turns` belongs to `DECIDE_FINITE`.
 *
 * Every knob is a size, count or time limit. Exhausting one costs precision,
 * never soundness: the algorithm can always exit gracefully by re-wrapping
 * the block it was pushing (invariant 3). Some budget hits also TAINT the
 * computation: its result is returned but not cached (ctx.h). Not
 * thread-safe, like every other knob in the library.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__

#include <chrono>
#include <cstddef>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

/// §1 `subsume_max`: threshold on a clause's negative count above which
/// `SUBSUME_NEGATIVES` (finite method only) skips its O4 scan. Neither taint
/// nor flush attaches: subsumption costs no precision.
inline size_t subsume_max = 32;

/// §1 `qbf_node_max`: node budget for `DECIDE_FINITE`'s BDD sweep — peak live
/// nodes of ONE sweep — past which the sweep gives up and the solver, unless
/// it gave up first, decides alone. A `DECIDE_FINITE` in which both gave up
/// taints its computation.
inline size_t qbf_node_max = size_t(1) << 25;

/// §1 `qbf_open_node_max`: node budget for `DECIDE_FINITE_OPEN`'s BDD sweep,
/// past which the open query re-wraps undecided and taints, no `ASK` posed:
/// the enclosing block that closes the re-wrap decides it.
inline size_t qbf_open_node_max = size_t(1) << 20;

/// §1 `case_max`: threshold on a case pin's branch count above which the case
/// witness (`TRY_CASE_WITNESS`, `TRY_WITNESS_DEEP`) declines. Phase 2 reads
/// this constant directly: it runs before any component, so there is no ctx.
inline size_t case_max = 16;

/// §1 `accept_growth`: growth factor of the per-component size acceptance (§5). A
/// component push whose result exceeds `max(accept_growth·|input|, accept_floor)` is
/// discarded in favour of the re-wrapped input. Neither taint nor flush
/// attaches.
inline size_t accept_growth = 16;

/// §1: absolute `|·|` below which the size acceptance never fires.
inline size_t accept_floor = size_t(1) << 20;

/// §1 `propagate_growth`: cap on a pin of `SIMPLIFY` (§3). A pin is refused
/// when its witness, or a range it rewrites, would exceed this factor times
/// `‖TERM_OF(pinning conjunct)‖` of that pin's own conjunct. Not a component
/// knob: read bare, here. Precision, never soundness.
inline size_t propagate_growth = 4;

/// §1 `pin_width_max`: budget `B` of the width guard on arithmetic pins (§3).
/// An affine pin rewrites an atom `a` into one of width `≤ max(|a|, B)`. Not a
/// component knob: read bare, here. Precision, never soundness.
inline size_t pin_width_max = 10;

/// §1 `expand_case_max`: THE CASE BUDGET of `EXPAND` (§6), the live cases one
/// outermost finite `EXPAND` may push, the finite `EXPAND`s nested in it
/// included. A stop on it taints. Not a component knob: read bare, here.
/// Precision, never soundness.
inline size_t expand_case_max = 1024;

/// How often the elimination of a closed question checks the limits of the command
/// (check_limits) before the solver of its type is asked beside it. Counted, not
/// timed, so that which way answers first does not hang on the load of the machine;
/// both give the same truth value.
inline constexpr size_t elimination_alone_checks = size_t(1) << 10;

/// §1 `absorb_occ_max`: occurrence limit of the result joins' absorption pass
/// (§3). A part occurring in more members than this is no candidate key, and
/// a member all of whose parts exceed it stays unabsorbed. Not a component
/// knob: read bare, here. Precision, never soundness.
inline size_t absorb_occ_max = 32;

/// §1 `split_world_max`: the WORLDS `SPLIT_FOREIGN_PARTS` (§5) may look at in
/// one `anti_prenex` call; a formula that needs more keeps the units as they
/// are, and so does every formula at 0. Not a component knob: read bare, here.
/// Precision, never soundness.
inline size_t split_world_max = 256;

/// §1 `guard_size_max`: size limit `|g|` of a COMPOUND GUARD, an ∧- or ∨-node
/// the result joins, `SIMPLIFY`'s path sweep and `TRY_DECOMPOSE`'s unit census
/// treat as one unit with its `neg(g)`. Not a component knob: read bare,
/// here. Precision, never soundness.
inline size_t guard_size_max = 32;

/// §1 `solver_turns`: the lengths of the solver's first turns in
/// `DECIDE_FINITE` (§7); past the list a turn is `solver_turn_growth` times
/// the one before it, and sweep slice i is `sweep_slice_factor` times solver
/// turn i. An empty list gives the solver no turn before the sweep gave up.
/// Not a component knob: read bare, here, and in no fingerprint. Precision
/// and time, never soundness: both engines are exact.
inline std::vector<std::chrono::steady_clock::duration> solver_turns = {
	std::chrono::milliseconds(100), std::chrono::seconds(1),
	std::chrono::seconds(10), std::chrono::seconds(60) };

/// §7 a solver turn past `solver_turns` is this many times the one before.
inline constexpr int solver_turn_growth = 6;

/// §7 sweep slice i is this many times solver turn i.
inline constexpr int sweep_slice_factor = 5;

/// §3 `time_limit`'s default, in seconds, for a call that passes none; 0 is
/// no limit. Past it the call returns its partly pushed formula, sound as it
/// stands (invariant 3), and warns.
inline size_t time_limit_sec = 0;

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__
