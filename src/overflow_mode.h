// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file overflow_mode.h
 * @brief The arithmetic mode of the directive `overflow on|off`.
 *
 * `overflow off` is the intended semantics of bitvector arithmetic: a term
 * has the width its syntax gives it (a sum is one bit wider than its widest
 * operand, a product as wide as its operands together), nothing wraps, a
 * comparison of different widths is a type error and every change of width
 * is a cast the user writes. The rule is part of type inference
 * (ba_types_inference_off.tmpl.h). `overflow on` is wrap-around arithmetic
 * at the declared width (`1 + 3 = 0` in bv[2]).
 *
 * The directive is part of the program: it holds from where it stands (a
 * command of a REPL line, a part of a specification, the first part of a
 * tau constant) until the next one. Type inference reads the mode of each
 * part when it types that part, and a typed tree carries its widths and no
 * mode, so a block keeps its meaning wherever it is used.
 */

#ifndef __IDNI__TAU__OVERFLOW_MODE_H__
#define __IDNI__TAU__OVERFLOW_MODE_H__

#include <cstddef>

namespace idni::tau_lang {

/// TEMPORARY, for the migration only: with no directive, arithmetic wraps
/// (`overflow on`), so that existing programs and tests keep their meaning.
/// The migration branch flips it to false, making `overflow off` the
/// default, and then removes it.
inline constexpr bool overflow_on_by_default = true;

/// The mode in force for what is typed next: true under `overflow off`.
/// A REPL session sets it from its own state before reading a line and when
/// it runs the directive; type inference sets it, for the part it types,
/// from the directives in the tree and restores it when it returns. NOT
/// thread-safe, as the other modes.
inline bool arith_overflow_off = !overflow_on_by_default;

/// Set by a REPL session while it types a run of commands whose mode it
/// has planned (repl_evaluator::eval: the mode does not change inside the
/// run): type inference types such a command line as a whole in
/// arith_overflow_off, without splitting it at a directive that changes
/// nothing. A tau constant's own directive still holds inside it. NOT
/// thread-safe, as the mode.
inline bool arith_planned_run = false;

/// Sets the mode for its lifetime and restores the previous one after.
struct overflow_mode_scope {
	bool saved = arith_overflow_off;
	explicit overflow_mode_scope(bool off) { arith_overflow_off = off; }
	~overflow_mode_scope() { arith_overflow_off = saved; }
	overflow_mode_scope(const overflow_mode_scope&) = delete;
	overflow_mode_scope& operator=(const overflow_mode_scope&) = delete;
};

/// How many scopes hold in which every node computes at the width of its
/// type (`settled_widths_scope`). NOT thread-safe, as the modes.
inline size_t settled_widths_depth = 0;

/// A scope in which every node that is built computes at the width of its
/// type, as inside and after a widening pass: a construction-time fold that
/// waits for the pass, since it reads that width, fires
/// (`pack_widening_holds_folds`).
struct settled_widths_scope {
	settled_widths_scope() { ++settled_widths_depth; }
	~settled_widths_scope() { --settled_widths_depth; }
	settled_widths_scope(const settled_widths_scope&) = delete;
	settled_widths_scope& operator=(const settled_widths_scope&) = delete;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__OVERFLOW_MODE_H__
