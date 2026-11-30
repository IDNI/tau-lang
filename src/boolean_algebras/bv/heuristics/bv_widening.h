// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bv_widening.h
 * @brief Bottom-up bitwidth computation for opt-in exact bitvector arithmetic.
 *
 * `needed_width` computes, bottom-up over a single `bf` (bitvector term)
 * subtree, the width wide enough to evaluate it without silently
 * overflowing; `widen_bv_arithmetic` elaborates a whole formula with it.
 *
 * Width rules (`W` = the operand width(s) as computed by recursion, `base_w`
 * = the width contributed by an untyped/typed leaf):
 *  - `variable`, `ba_constant`, `bf_t`, `bf_f` (leaves): `base_w`.
 *  - `bf_parenthesis`: transparent -- the width of its single inner `bf`.
 *  - `bf_cast`: a boundary -- its own target type's width, regardless of
 *    what is inside. The operand is left untouched: it computes exactly as
 *    it does in the default (modular) mode, at its own widths, and its
 *    result enters the surrounding widened computation at the cast's
 *    declared width.
 *  - `bf_add`: `max(l, r) + 1` (a carry-out bit may be needed).
 *  - `bf_sub`: `max(l, r)` (two's-complement subtraction does not grow).
 *  - `bf_mul`: `l + r` (the product of an l-bit and an r-bit value fits in
 *    `l + r` bits).
 *  - `bf_div`, `bf_mod`: `l` (the left/dividend operand's width; the result
 *    magnitude is bounded by the dividend).
 *  - `bf_min`, `bf_max`, `bf_and`, `bf_or`, `bf_xor`, `bf_nand`, `bf_nor`,
 *    `bf_xnor`: `max(l, r)` (bitwise/selection ops never grow beyond the
 *    wider operand).
 *  - `bf_neg`: `l` (bitwise complement does not change the width).
 *  - `bf_shr`: `l` (a right shift never grows the needed width).
 *  - `bf_shl`: `l + k` where `k` is the shift amount when it is a literal
 *    bitvector constant, else `0` (a variable shift amount executes at
 *    width `l` and may wrap -- the elaboration pass cannot know `k` ahead
 *    of time).
 *  - anything else (e.g. `bf_ref`, `capture`): opaque -- returns `0`.
 *
 * Any `0` returned by a child call propagates: an operator with an opaque
 * child is itself opaque, and returns `0`. Callers are expected to skip
 * (leave untouched) any atom for which the top-level `needed_width` call
 * returns `0`. A bv-family operand whose bitwidth cannot be looked up is a
 * separate case: it carries a report instead of folding into `0`.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__

#include <unordered_map>
#include <cstddef>

#include "tau_tree.h"
#include "ba_types.h"
#include "boolean_algebras/bv/bv_ba.h" // Only for IDE resolution, not really needed.

namespace idni::tau_lang {

/// Opt-in exact bitvector arithmetic: atoms are elaborated to compute at
/// the minimum overflow-free width and truncate at the output assignment.
/// Default false = modular semantics, pass fully inert.
/// NOT thread-safe (single-threaded library assumption, as bv_blasting).
inline bool bv_widening = false;

/// Cap on the computed width W (inclusive), default 1024; exceeding it is an
/// elaboration error. The option `bv-max-width`; 0 passed to the setter
/// leaves the current cap unchanged, and 0 given to the option restores the
/// default.
inline constexpr size_t bv_max_width_default = 1024;
/// @copydoc bv_max_width_default
inline size_t bv_max_width = bv_max_width_default;

/// The widths of measured `bf` subtrees, for one leaf width `base_w`: the
/// exact-result width `needed_width` returns, and the widest width any node
/// of the subtree needs (what it adds to `maxW`).
using bv_width_memo = std::unordered_map<tref, std::pair<size_t, size_t>>;

/**
 * @brief Compute the exact-result bitwidth needed to evaluate a `bf` subtree
 * without silently wrapping/overflowing, updating the running maximum.
 *
 * @tparam node Tree node type.
 * @param bf A `bf`-nonterminal node ref (the tree wraps every operator/leaf
 *   in a `bf` node -- see the doc comment above for the per-operator rules).
 * @param base_w The width contributed by a leaf (`variable`, `ba_constant`,
 *   `bf_t`, `bf_f`) that is untyped or whose declared width should not be
 *   consulted here (the caller decides `base_w`, typically the atom's own
 *   declared/inferred width).
 * @param maxW [in,out] Running maximum width seen while descending the
 *   subtree; the caller initializes it (typically to `0`) before the
 *   top-level call.
 * @param memo The widths of the subtrees already measured, for one `base_w`
 *   (`widen_term` measures each operand of a complement again), or null.
 * @return The subtree's exact-result width, or `0` if `bf` (or any
 *   descendant) is an opaque subterm (e.g. `bf_ref`, `capture`) that the
 *   elaboration pass cannot reason about -- the caller should then skip the
 *   enclosing atom entirely. Returns no value when a bv-family operand's
 *   bitwidth cannot be looked up.
 *
 * @par Example
 * @code{.cpp}
 * // "x * y", both operands untyped (base width 8): needed width is 16.
 * auto opts = tau::get_options{ .parse = { .start = tau::bf },
 *                                .infer_ba_types = false,
 *                                .reget_with_hooks = false };
 * tref src = tree<node_t>::get("x * y", opts).value();
 * size_t maxW = 0;
 * CHECK( needed_width<node_t>(src, 8, maxW).value_or(0) == 16 );
 * CHECK( maxW == 16 );
 * @endcode
 */
template <NodeType node>
result<size_t> needed_width(tref bf, size_t base_w, size_t& maxW,
	bv_width_memo* memo = nullptr);

/**
 * @brief Rebuild a `bf` subtree at width `W`, upcasting leaves and
 * retyping every operator node to `bv[W]` -- the term-level half of the
 * `bv_widening` atom-elaboration pass (see `widen_atom` for the atom-level
 * rules that call this).
 *
 * Every leaf (`variable`, `ba_constant`, `bf_t`, `bf_f`) is wrapped in a
 * single zero-extending `(bv[W])` cast (`build_bf_cast`). An existing
 * user-written `bf_cast` is treated the same way -- it is a boundary, so
 * its own operand is left completely untouched (it keeps computing exactly
 * as in the default mode, at its own widths, and its result enters the
 * surrounding widened computation at the cast's declared width) and the
 * whole existing cast is simply wrapped in one more, outer, `(bv[W])`
 * cast.
 *
 * Every other operator node (`bf_add`, `bf_sub`, `bf_mul`, `bf_div`,
 * `bf_mod`, `bf_min`, `bf_max`, `bf_and`, `bf_or`, `bf_xor`, `bf_shl`,
 * `bf_shr`, both shift operands included) is rebuilt with its children
 * widened first, then retyped `bv[W]` via `tree<node>::get_typed`. A
 * negating bitwise operator (`bf_neg`, `bf_nand`, `bf_nor`, `bf_xnor`)
 * whose value is narrower than `W` runs at the width of its operands' value
 * instead and is wrapped in one zero-extending `(bv[W])` cast: every
 * operation returns a result as wide as its operands need, and at `W` a
 * complement would fill all `W` bits. Each of its operands is computed
 * exactly first, at the widest width its own subterms need (`x >> (y + y)`
 * has an 8-bit value, but `y + y` needs 9 bits), then narrowed to the width
 * of its value, which keeps the value. There are no other truncations.
 *
 * `bf_parenthesis` needs no special case: like `bf_neg` it wraps a single
 * child, so it falls into the same generic rebuild and is simply retyped
 * `bv[W]` -- it is a purely transparent grouping wrapper, so widening it
 * this way does not change what it means.
 *
 * @tparam node Tree node type.
 * @param bf_node A `bf`-nonterminal node ref (see `needed_width`'s doc
 *   comment above for the `bf -> op -> ...` shape every `bf` subtree has).
 * @param base_w The already-declared/unified width of the atom this term
 *   belongs to (used only to decide whether any work is needed at all).
 * @param W The target width to elaborate at (`>= base_w`, computed by the
 *   caller via `needed_width`).
 * @return `bf_node` unchanged (same tref) when `W == base_w` -- the no-op
 *   fast path; otherwise a newly built (or hash-consed-identical) `bf`
 *   node, always typed `bv[W]`.
 *
 * @par Example
 * @code{.cpp}
 * // The left side of "x:bv[8] * y <= z", rebuilt at 16 bits: the product
 * // is retyped bv[16] and each variable gets one zero-extending cast, so
 * // it prints as "(bv[16]) x*(bv[16]) y" (see boolean_algebras/bv/tests/test_bv_widening.cpp,
 * // "widen_term: a variable leaf becomes one (bv[W]) cast ...").
 * tref src = tree<node_t>::get("x:bv[8] * y <= z",
 *     tau::get_options{ .parse = { .start = tau::wff } }).value();
 * tref atom = tree<node_t>::get(src).find_top(is<node_t>(tau::bf_lteq));
 * tref side = tree<node_t>::get(atom).child(0);
 * tref wide = widen_term<node_t>(side, 8, 16);
 * CHECK( get_bv_width<node_t>(tree<node_t>::get(wide).get_ba_type()).value() == 16 );
 * CHECK( widen_term<node_t>(side, 8, 8) == side ); // W == base_w: identity
 * @endcode
 */
template <NodeType node>
tref widen_term(tref bf_node, size_t base_w, size_t W,
	bv_width_memo* memo = nullptr);

/**
 * @brief Elaborate one bv-family atomic formula per the `bv_widening`
 * mode's rules (README, "Exact (widened) arithmetic mode"): compute the
 * atom's overflow-free width `W` (via `needed_width` on every side), then
 * either extend every side exactly or extend one side and wrap it in a
 * truncating cast:
 *
 *  - **Comparisons** (`bf_lt`, `bf_nlt`, `bf_lteq`, `bf_nlteq`, `bf_gt`,
 *    `bf_ngt`, `bf_gteq`, `bf_ngteq`), **`bf_interval`**, and an
 *    **equality/inequality between two compound sides**: every side is
 *    rebuilt with `widen_term(side, base_w, W)` and the atom is
 *    reassembled with the same nt -- both/all sides end up typed `bv[W]`,
 *    exactly, with no truncation.
 *  - **`bf_eq`/`bf_neq` with exactly one bare-storage side** (a
 *    `variable` -- which covers io_vars and uninterpreted constants
 *    alike, they all parse into `tau::variable`, see the `variable` rule
 *    of `parser/tau.tgf`, possibly under transparent `bf_parenthesis`
 *    wrappers): the bare side is left completely untouched, the other
 *    side is elaborated at `W` via `widen_term`, and the result is
 *    wrapped in a truncating `build_bf_cast<node>(..., bv_type_id<node>(
 *    base_w))` -- "assignment" semantics.
 *
 * @tparam node Tree node type.
 * @param atom A node ref whose own nt is one of `bf_eq`, `bf_neq`,
 *   `bf_lt`, `bf_nlt`, `bf_lteq`, `bf_nlteq`, `bf_gt`, `bf_ngt`,
 *   `bf_gteq`, `bf_ngteq`, or `bf_interval` -- the comparison/equality
 *   node itself, *not* the enclosing `wff` wrapper that `build_bf_eq`
 *   (etc.) puts around it. Its two (three for `bf_interval`) children are
 *   `bf`-nonterminal sides.
 * @return `atom` unchanged (same tref) when: its own BA type is not
 *   bv-family (nothing to elaborate); every side is ALREADY uniformly
 *   expressed at the atom's own current width and at least one leaf is
 *   pinned there by a `(bv[W])` cast over a strictly narrower operand
 *   (`is_side_saturated_at` -- the idempotency guard for the
 *   extend-all-sides shapes: re-running `needed_width` on an
 *   already-widened comparison/interval/both-compound-equality atom would
 *   otherwise inflate `W` without bound, since a `bf_cast` boundary's
 *   declared width is always trusted at face value; see that function's
 *   own comment for why the narrowing-cast requirement is what keeps a
 *   fresh, never-widened atom such as `{16}*{16} <= {10}` widenable);
 *   any side is opaque to `needed_width` (a `bf_ref`/`capture`/...
 *   subterm the pass cannot reason about); or the computed `W` equals the
 *   atom's already-declared width (this is what makes repeated application
 *   idempotent for the truncating-assignment shape specifically, since the
 *   outer truncating cast resets the rebuilt atom's own auto-propagated
 *   type back down to `base_w` -- the saturation guard above never matches
 *   that shape, because its untouched bare side is never "saturated").
 *   Returns no value, carrying a `code::out_of_range` error (the `{label::limit,
 *   ...}`/`{label::width, ...}` attrs give the cap and the required width),
 *   when the computed `W` exceeds `bv_max_width` (the cap itself is
 *   inclusive, `W == bv_max_width` is allowed).
 *
 * @par Example
 * @code{.cpp}
 * // Assignment shape: "o:bv[8] = min(x * y, {200})" needs W = 16 (the
 * // product). o is bare storage and stays untouched; the other side is
 * // computed at 16 bits and truncated back once, giving
 * //   o = (bv[8]) min((bv[16]) x*(bv[16]) y, {200}:bv[16])
 * // (see boolean_algebras/bv/tests/test_bv_widening.cpp, "assignment truncation").
 * tref src = tree<node_t>::get("o:bv[8] = min(x * y, { 200 })",
 *     tau::get_options{ .parse = { .start = tau::wff } }).value();
 * tref atom = tree<node_t>::get(src).find_top(is<node_t>(tau::bf_eq));
 * tref wide = widen_atom<node_t>(atom).value_or(nullptr);
 * CHECK( tree<node_t>::get(wide).get_ba_type() == bv_type_id<node_t>(8) );
 * CHECK( widen_atom<node_t>(wide).value_or(nullptr) == wide ); // idempotent
 *
 * // Comparison shape: "x:bv[8] * y <= z" extends every side to bv[16] and
 * // truncates nothing, so the atom itself is typed bv[16] afterwards.
 * src = tree<node_t>::get("x:bv[8] * y <= z",
 *     tau::get_options{ .parse = { .start = tau::wff } }).value();
 * atom = tree<node_t>::get(src).find_top(is<node_t>(tau::bf_lteq));
 * CHECK( tree<node_t>::get(widen_atom<node_t>(atom).value_or(nullptr)).get_ba_type()
 *     == bv_type_id<node_t>(16) );
 * @endcode
 */
template <NodeType node>
result<tref> widen_atom(tref atom);

/**
 * @brief Whole-formula `bv_widening` pass: rewrite every bv-family atom in
 * `fm` via `widen_atom`.
 *
 * A pure pass-through no-op (returns `fm` unchanged, same tref) when the
 * `bv_widening` runtime flag (declared above) is `false`, or
 * when `fm` contains no bv atom that `widen_atom` actually changes -- so
 * callers may call this unconditionally without checking the flag
 * themselves.
 *
 * Collects every node whose own nt is one of `bf_eq`, `bf_neq`, `bf_lt`,
 * `bf_nlt`, `bf_lteq`, `bf_nlteq`, `bf_gt`, `bf_ngt`, `bf_gteq`, `bf_ngteq`,
 * or `bf_interval` (the comparison alternatives of `wff` in
 * `parser/tau.tgf`) anywhere in `fm` -- including
 * under quantifiers, since the search descends through the whole tree --
 * runs `widen_atom` on each, and rewrites only the ones that actually
 * changed (a non-bv-family atom, or a bv atom already at its saturated
 * width, comes back unchanged from `widen_atom` and is left out of the
 * replacement map entirely, so an all-unchanged formula also short-circuits
 * to the `fm`-unchanged fast path).
 *
 * @tparam node Tree node type.
 * @param fm A `wff`-nonterminal (or any other) node ref to rewrite.
 * @return `fm` unchanged (same tref) when `bv_widening` is off or no atom
 *   needs rewriting; otherwise `fm` with every changed bv atom replaced by
 *   its `widen_atom` result. Returns no value, carrying `widen_atom`'s own
 *   error report, the moment any one atom's required width exceeds
 *   `bv_max_width` -- callers should treat that the same
 *   way they treat a failed normalization.
 *
 * @par Example
 * @code{.cpp}
 * // 16 * 16 wraps to 0 at 8 bits, so "{16}*{16} <= {10}" is valid in the
 * // default mode; widened, the product is the exact 256 and the atom is
 * // false. The flag must be on at PARSE time too: the construction-time
 * // constant folding reads it and leaves an overflowing product symbolic
 * // only when it is set (see boolean_algebras/bv/tests/test_bv_widening.cpp, "mul
 * // comparison no longer wraps").
 * bv_widening = true;
 * tref fm = tree<node_t>::get("{ 16 }:bv[8] * { 16 }:bv[8] <= { 10 }:bv[8]",
 *     tau::get_options{ .parse = { .start = tau::wff } }).value();
 * CHECK( !is_bv_formula_valid<node_t>(widen_bv_arithmetic<node_t>(fm).value()) );
 * bv_widening = false;
 * CHECK( widen_bv_arithmetic<node_t>(fm).value() == fm ); // off: pass-through
 * @endcode
 */
template <NodeType node>
result<tref> widen_bv_arithmetic(tref fm);

} // namespace idni::tau_lang

#include "bv_widening.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_WIDENING_H__
