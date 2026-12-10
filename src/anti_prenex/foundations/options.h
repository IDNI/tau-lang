// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file options.h
 * @brief Anti-prenexing foundations: the eighteen knobs of the §1 ctx table
 * as process-wide defaults, plain `inline` globals in a dependency-free
 * header.
 *
 * `ctx::for_component` (ctx.h) copies the first six into a component's ctx
 * when the component is set up. The last twelve are read bare wherever they
 * are used. `propagate_growth`, which belongs to `SIMPLIFY`, `pin_width_max`,
 * which belongs to the pin sites, and `absorb_occ_max` and `guard_size_max`,
 * which belong to the result joins, run in every phase, with or without a
 * ctx; `expand_case_max`'s budget spans the components of a call; `arc_max`,
 * `window_fm_atoms_max`, `enum_max`, `lift_arms_max` and `test_points_max`
 * belong to the arithmetic isolation, which has no ctx;
 * `case_literal_bits_max` and `case_bits_max` belong to `EXPAND`'s case
 * order, a pure function of the expanded formula and its block.
 *
 * Every knob is a size or count limit. Exhausting one costs precision, never
 * soundness: the algorithm can always exit gracefully by re-wrapping the
 * block it was pushing (invariant 3). Some budget hits also TAINT the
 * computation: its result is returned but not cached (ctx.h). Not
 * thread-safe, like every other knob in the library.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__

#include <cstddef>

namespace idni::tau_lang::anti_prenexing {

/// §1 `subsume_max`: threshold on a clause's negative count above which
/// `SUBSUME_NEGATIVES` (finite method only) skips its O4 scan. Neither taint
/// nor flush attaches: subsumption costs no precision.
inline size_t subsume_max = 32;

/// §1 `qbf_node_max`: node budget for `DECIDE_FINITE`'s BDD sweep — peak live nodes of
/// ONE sweep — past which it falls back to `ASK`. A sweep abandoned to an
/// `ASK` that ends `unknown` taints its computation.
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

/// §1 `propagate_growth`: cap on `SIMPLIFY`'s pin environment (§3). Once
/// `Σ‖witnesses‖` would exceed this factor times `Σ‖TERM_OF(pinning
/// conjunct)‖`, the pass admits no further pin. Not a component knob: read
/// bare, here. Precision, never soundness.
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

/// §1 `absorb_occ_max`: occurrence limit of the result joins' absorption pass
/// (§3). A part occurring in more members than this is no candidate key, and
/// a member all of whose parts exceed it stays unabsorbed. Not a component
/// knob: read bare, here. Precision, never soundness.
inline size_t absorb_occ_max = 32;

/// §1 `guard_size_max`: size limit `|g|` of a COMPOUND GUARD, an ∧- or ∨-node
/// the result joins, `SIMPLIFY`'s path sweep and `TRY_DECOMPOSE`'s unit census
/// treat as one unit with its `neg(g)`. Not a component knob: read bare,
/// here. Precision, never soundness.
inline size_t guard_size_max = 32;

/// §1 `arc_max`: the most arcs the isolation's `ARCS` (§7) takes, after the
/// pair merge; `0` switches it off. Its output is a disjunction, which an
/// enclosing `∀` multiplies. Not a component knob: read bare, here.
/// Precision, never soundness.
inline size_t arc_max = 3;

/// §1 `window_fm_atoms_max`: the most pair atoms the isolation's `HELLY`
/// and `WINDOW FM` (§7) leave after their merge; `0` switches the whole
/// family off, `ANCHORED ENDS` included.
/// Their output is a conjunction, so the cap bounds its size alone. Not a
/// component knob: read bare, here. Precision, never soundness.
inline size_t window_fm_atoms_max = 6;

/// §1 `enum_max`: the most values the isolation's `ENUMERATE` (§7) takes;
/// `0` switches it off. Not a component knob: read bare, here. Precision,
/// never soundness.
inline size_t enum_max = 4;

/// §1 `lift_arms_max`: the most literals the isolation's `SPLIT MIN/MAX`
/// (§7) leaves of one literal once THE LIFT ROW is among its splits; past it
/// the literal is split by its plain rows alone, and `0` switches THE LIFT
/// ROW off. Not a component knob: read bare, here. Precision, never
/// soundness.
inline size_t lift_arms_max = 4;

/// §1 `test_points_max`: the most distinct candidates the isolation's
/// `TEST POINTS` (§7) takes, `0` among them, and the most forms its reading
/// gives one term; `0` switches it off. Not a component knob: read bare,
/// here. Precision, never soundness.
inline size_t test_points_max = 4;

/// §1 `case_literal_bits_max`: the most bits `EXPAND`'s case order (§6)
/// charges one conjunct of a member, or the constant bounds of one variable.
/// Not a component knob: read bare, here. Precision, never soundness.
inline size_t case_literal_bits_max = 3;

/// §1 `case_bits_max`: the most bits `EXPAND`'s case order (§6) charges one
/// member, summed over its conjuncts. Not a component knob: read bare, here.
/// Precision, never soundness.
inline size_t case_bits_max = 16;

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__OPTIONS_H__
