// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bv_widening.h
 * @brief Opt-in widening of unsigned arithmetic, one atom at a time.
 *
 * The operator rules are in `bv_width_rule::of`. A question gets the
 * widest width required anywhere in each atom. Only an assignment cuts
 * the value back to the width of the storage. The operators introduced
 * by signed and float lowering keep their own widths (docs/design/numbers.md).
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__

#include <cstddef>
#include <utility>

#include "scoped_value.h"
#include "tau_tree.h"
#include "ba_types.h"
#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.
#include "bv_lowering.h"

namespace idni::tau_lang {

/// Opt-in exact bitvector arithmetic: atoms are elaborated to compute at
/// the minimum overflow-free width and truncate at the output assignment.
/// Default false = modular semantics, pass fully inert.
/// NOT thread-safe (single-threaded library assumption, as bv_blasting).
inline bool bv_widening = false;

/// Cap on the computed width W (inclusive): the widest bitvector type, which
/// is the only width a term can have; a width past it is an elaboration
/// error. It is no option: the option `bv-max-width` is retired (it still
/// reads and writes @ref bv_max_width_option, which nothing consults).
inline constexpr size_t bv_max_width_default = bv_type_max_width;
/// The cap in force. Only the tests lower it, to reach the error with small
/// types; nothing sets it from an option.
inline size_t bv_max_width = bv_max_width_default;
/// The value of the retired option `bv-max-width`, which has no effect; 0
/// given to it restores the default.
inline size_t bv_max_width_option = bv_max_width_default;

/// The width the pass may compute at: `bv_max_width`, and never more than
/// a type can carry.
inline size_t bv_width_cap() {
	return bv_max_width < bv_type_max_width ? bv_max_width
		: bv_type_max_width;
}

/// How many widening passes (`widen_bv_arithmetic`) are rebuilding atoms.
/// NOT thread-safe, as `bv_widening`.
inline size_t bv_widening_pass_depth = 0;

/// @brief Marks the scope of one widening pass, in which the folds held by
/// `bv_widening_holds_folds` fire again.
struct bv_widening_pass_scope {
	const scoped_value<size_t> depth{ bv_widening_pass_depth,
		bv_widening_pass_depth + 1 };
};

/// @brief Sets the widening passes under way aside while a formula is
/// computed that is not part of the one they rebuild: it is widened by a pass
/// of its own. They go on when the scope ends.
struct bv_outside_widening_pass_scope {
	const scoped_value<size_t> passes{ bv_widening_pass_depth, 0 };
};

/// Before widening, even an identity such as `x + 0 = x` can lose a carry
/// bit that determines the value of a complement elsewhere in the atom.
/// Folds run again when the pass rebuilds the atom at its final width.
inline bool bv_widening_holds_folds() {
	return bv_widening && bv_widening_pass_depth == 0;
}

/// Signed, floating-point and exact (ext) operators keep their own width.
/// A surrounding unsigned operation can still grow, as in
/// `(bv[4]) x:int[2] + {1}:bv[4]`. Leaves and casts have separate rules.
template <NodeType node>
bool bv_keeps_own_width(const tree<node>& op);

/// Whether a fold using the declared width as a bound must wait. A term
/// may grow, fill the eventual width, or contain an unexpanded call.
template <NodeType node>
bool bv_widening_exceeds_type(tref bf);

/**
 * @brief Width needed by the term @p bf with leaves of width @p base_w.
 *
 * @p maxW accumulates the widest intermediate, including the operands
 * of operations with narrower results. A closed left shift adds its
 * count, saturating at SIZE_MAX. A variable shift runs at the width
 * eventually chosen for the atom and may wrap there.
 * @return Zero for an opaque term (reference, capture or opaque child).
 * A malformed bitvector type gives an error instead.
 */
template <NodeType node>
result<size_t> needed_width(tref bf, size_t base_w, size_t& maxW);

/// Rebuild a term at width @p W, extending leaves, casts and operators
/// of their own width as units. A cast protects all arithmetic inside
/// it. Returns @p bf_node unchanged when @p W equals @p base_w.
template <NodeType node>
tref widen_term(tref bf_node, size_t base_w, size_t W);

/**
 * @brief Widen a comparison, equation or interval (the node under `wff`).
 *
 * An equality or inequality with one bare variable stores the low bits
 * of the other side. In `o:bv[8] = min(x * y, {200})` the product and
 * minimum get sixteen bits and only the minimum is cut back to eight.
 * Every other atom compares all sides at the common width.
 *
 * Non-bitvector atoms pass through. Opaque, already widened and
 * unchanged-width atoms need only the pending folds, unless marked
 * exact. A widening cast alone cannot identify a previous pass since
 * the user may have written it. The values must fit too.
 * @return The rebuilt atom, or code::out_of_range if even moving
 * literal shift levels cannot bring the width within bv_width_cap().
 * The report gives the limit and, when representable, the width.
 */
template <NodeType node>
result<tref> widen_atom(tref atom);

/// Widen every atom in @p fm, also under quantifiers, unless widening is
/// off or a pass is already running. A side that depends on the chosen
/// width keeps it under a cast through substitutions and later passes.
/// Returns the original tree when nothing changes, or the first error.
template <NodeType node>
result<tref> widen_bv_arithmetic(tref fm);

/// Keep the widths of atoms written by normalization or elimination.
/// Over two bits, `y < x - {3}` may come back as `y < x + {1}`. Wrapping
/// the sum in `(bv[2])` prevents a later pass from giving it three bits.
/// A storage assignment already keeps the low bits where those suffice.
template <NodeType node>
result<tref> pin_bv_atom_widths(tref fm);

} // namespace idni::tau_lang

#include "bv_widening.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__
