// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file isolate.h
 * @brief §7 "Finite — arithmetic isolation": THE READING, the occurrence
 * each block variable has in one conjunct, and `ISOLATE_ARITHMETIC`, the
 * router's step 1′, with its moves FOLD, COUNT, SOLVE, CONVERT, RENAME, RANGE
 * RENAME, THE PAIR RULE, SPLIT MIN/MAX, THE MONOTONE MOVE, WINDOW FM,
 * ANCHORED ENDS, ENUMERATE and TEST POINTS and the
 * transaction that keeps or drops a part's rewrite.
 *
 * A conjunct is read once for the whole block, in the backed regime: the
 * forms of its sides, and from them every block variable's occurrence.
 * What a move then asks of one variable — its kind, its coefficient, its
 * rest free of it — is a lookup in the reading.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_H__

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "../foundations/fwd.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../foundations/subst.h"
#include "../shared/parts.h"
#include "../normalisers/joins.h"
#include "../normalisers/simplify.h"

namespace idni::tau_lang::anti_prenexing {

/// §7 the OCCURRENCE of a block variable `x` in one conjunct.
enum class occurrence_kind : unsigned char {
	/// A (¬)equation `p = a·x + q`, the monomial `x` the only one holding `x`.
	ring_linear,
	/// An order-atom side `c·x + r`, `c` odd.
	affine,
	/// An order-atom side `c·x + r`, `c` even: read by COUNT, the MULTIPLE,
	/// WINDOW FM and ANCHORED ENDS alone.
	scaled,
	/// The one monomial holding `x`, of an arithmetic leaf or an order-atom
	/// side, is a Boolean atom with every `x` in it at a Boolean position.
	slot,
	/// Every atom of a (¬)equation holding `x` is a whole side read as one
	/// Boolean atom, one side or both.
	boolean_side,
	/// `x` in a product, under an opaque operator, in two monomials of one
	/// form, or hidden.
	unreadable,
	/// `x` in a conjunct that is no literal: a negative tree, a binder unit.
	unread
};

/// One occurrence of a block variable, read in one form of its conjunct.
struct occurrence {
	tref x;  ///< the variable node, trimmed
	occurrence_kind kind;
	/// The form: `0` the equation's difference or the order atom's left
	/// side, `1` its right side.
	unsigned char side = 0;
	/// A leaf of a Boolean atom holds `x`; set on an unreadable occurrence.
	bool hidden = false;
	/// The summand of `x` in the form, the first of two Boolean sides; any
	/// kind but unreadable and unread.
	size_t index = 0;
	/// The slot's key, its BDD under the global order; for a Boolean side
	/// the stored side itself.
	tref key = nullptr;
	/// The other side when both sides of the equation are Boolean sides.
	tref second_key = nullptr;
};

/// A form without one of its summands: the rest of an occurrence, free of
/// its variable; with `skip` past its summands, the whole form.
struct form_rest {
	const arith_form* f;
	size_t skip;
	size_t size() const { return f->terms.size() - (skip < f->terms.size()); }
	const arith_summand& operator[](size_t i) const {
		return f->terms[i < skip ? i : i + 1];
	}
	const modular_word& constant() const { return f->constant; }
};

/**
 * @brief §7 THE READING of the conjunct @p c for the block @p X.
 *
 * A SIDE reads as a form: a BDD-backed side whose BDD is one decision
 * variable alone as its monomial, its complement as `−v − 1`, any other
 * BDD as ONE Boolean atom, the side itself its key; a constant as its value,
 * the terminal `1` as `2ⁿ − 1`; any other plain side — one arithmetic leaf
 * or its complement — as `arith_form_of` reads it. An equation, under its
 * `¬` or not, reads as the difference `READ(l) − READ(r)`; an order atom as
 * its two sides. A side read as one Boolean atom holding a variable of @p X
 * gives it a BOOLEAN SIDE occurrence. A plain Boolean atom of a form — of an
 * arithmetic leaf or an order-atom side — holding a variable of @p X is
 * keyed by its BDD, built as the key alone through `term_of`, so its
 * restricts are read off a BDD as a Boolean side's are; a variable of @p X
 * in a leaf of a key is HIDDEN there.
 *
 * Every variable of @p X free in @p c has its occurrences listed, one per
 * form holding it; a conjunct that is no literal makes each one UNREAD, a
 * literal of no arithmetic type of width at least 2 or of another kind
 * UNREADABLE.
 *
 * Cost: one lookup or BDD root test per side, one sum for an equation, and
 * per atom one cached free-variable set, a key and its leaf set for a
 * Boolean atom; then a sort of the occurrences.
 */
template <NodeType node>
class arith_reading {
public:
	arith_reading(tref c, const block& X);

	/// Every occurrence, by variable in content order, then by form.
	std::span<const occurrence> occurrences() const { return occ; }
	/// The occurrences of the trimmed variable node @p x: binary search.
	std::span<const occurrence> of(tref x) const;
	/// The variables of the block free in the conjunct, in content order.
	/// One without an occurrence sits in a literal whose form cancels it.
	std::span<const tref> vars() const { return fv; }

	bool is_equation() const { return kind == literal::equation; }
	bool is_order_atom() const { return kind == literal::order; }
	/// The literal is under one `¬`.
	bool negated() const { return neg; }

	/// The form @p side (`occurrence::side`) of an equation or order atom.
	const arith_form& form(unsigned char side) const {
		return own[side] ? *own[side] : *shared[side];
	}
	/// The coefficient of @p o's monomial.
	const modular_word& coefficient(const occurrence& o) const {
		return form(o.side).terms[o.index].c;
	}
	/// @p o's form without its monomial.
	form_rest rest(const occurrence& o) const {
		return { &form(o.side), o.index };
	}

private:
	enum class literal : unsigned char { none, equation, order };
	literal kind = literal::none;
	bool neg = false;
	/// A form is owned when built here, else held in `arith_form_memo`.
	std::array<std::optional<arith_form>, 2> own;
	std::array<const arith_form*, 2> shared{};
	block fv;
	std::vector<occurrence> occ;
};

/// §7 `ISOLATE_ARITHMETIC`'s answer for a clause it rewrote.
template <NodeType node>
struct isolation {
	/// The conjuncts its moves left free of the block, joined; `F` when the
	/// clause is unsatisfiable, the other fields then empty.
	tref indep;
	/// The clause's conjuncts, holding what is left of the block.
	trefs conjuncts;
	/// The block narrowed to the conjuncts, in its order.
	block X;
};

/**
 * @brief §7 `ISOLATE_ARITHMETIC(clause, X)`: the clause rewritten, or
 * nothing when no part kept a move.
 *
 * Per PART (§6). A part is declined, kept as it is, when its variables are
 * not of one arithmetic type of width at least 2, when it holds a cast, or
 * when it holds no CANDIDATE: a variable of the block under an arithmetic
 * operator or in an order atom, a tree's and a unit's atoms included.
 * Otherwise `ISOLATE_PART` runs with ALL the moves, each round FOLD, then
 * COUNT on every candidate it takes, then the next candidate in PIVOT ORDER,
 * each tried once, those failing
 * `RE_CHECK` last: RANGE RENAME first, then THE PAIR RULE, then SPLIT
 * MIN/MAX of its holders whose lattice term holds it, then
 * `ISOLATE_VARIABLE` — FM, THE MONOTONE MOVE on bounds alone, on its
 * own condition, then RENAME, SOLVE or CONVERT, then THE MONOTONE MOVE, FM
 * included, then WINDOW FM or ANCHORED ENDS, a pivot failing
 * `RE_CHECK` taking SOLVE, the mask aside, then THE MONOTONE MOVE, then
 * WINDOW FM or ANCHORED ENDS.
 *
 * ENDS: a literal holding `x` bounds a form `a·x + w` of `x` from below or
 * above, strictly or not, by a term free of `x`, its END — an order atom
 * holding `x` on one side alone, affine or scaled, as written, or a
 * BOUNDARY disequation, a ring-linear one excluding the value `0` or
 * `2ⁿ − 1` of a form, `¬(x = 0)` and `¬(x = 2ⁿ − 1)` on the form `x`, read
 * on another form only where an order atom gives it an end; an
 * order atom holding `x` on both sides with one coefficient on each side's
 * form, `α ⊟ β` on `α` by the second spelling and `β ⊟ α ⊟ 1` on `β` by
 * the third, two coefficients giving none; and an order atom `α < β`
 * without an end on the form `x` as written or on a side, `x` on one side
 * or on both, READ THROUGH A SPELLING — `α < α ⊟ β`, `β ⊟ α ⊟ 1 < β`,
 * `β′ < α′`, `(α ⊟ β)′ < α′` or `β′ < α ⊟ β`, each exactly `α < β` — whose
 * one side is the form `x` and the other free of `x`: `x′ < u` is
 * `u′ < x`, `¬(x ⊞ y < x)` is `¬(y′ < x)`. Its end is one term, the free
 * side, its complement, or the difference of the two rests. A literal's
 * ends are adjacent, the written one or the left and the right side end
 * first, at most one on the form `x`; a side end off it carries no term.
 * A GROUP is the ends on one form, compared as `same_form` compares them.
 * COUNT's bound groups are the groups' written ends; FM's bounds are the
 * ends on the form `x`, or of one group of odd coefficient every literal
 * has an end in; the PLAIN BOUNDS the other moves read and the sources of
 * the static ranges are the ends on the form `x`, a bound on a range
 * term's operand a written end on its form; THE PAIR MERGE takes one end
 * per literal and merges a group's first lower and upper end so taken.
 *
 * STATIC RANGES: each block variable's plain bounds among the literal
 * conjuncts give it the range of their ends, read with every variable at
 * `[0, 2ⁿ − 1]`, a strict end moved by one, met to the tightest; a term is
 * read on its form, first as `k` times a ROW TERM — a monus, a shift or a
 * distance FORM ROW (`form_row_of`) reads at a lattice or shift summand,
 * every summand of the row held by the form — plus its rest, then by THE
 * FORM RULE: the lower end `Σ cⱼ·eⱼ + k`, `eⱼ` the low end of `mⱼ` for
 * `cⱼ ≤ 2ⁿ⁻¹` and the high one above, and the span
 * `Σ min(cⱼ, −cⱼ)·(hi − lo)`, a range when the two stay below `2ⁿ`; an atom
 * by its operator — `min`, `max`, `≫`, `/`, `%` — and any other atom, a
 * monomial of two atoms and a variable outside the block at `[0, 2ⁿ − 1]`.
 * FOLD, at the top
 * of each round and before the final pass: in content order, a literal
 * conjunct that its sides' ranges decide, read from the OTHER literal
 * conjuncts, drops when `T` and makes the part `F` when `F`; an order atom
 * `l < r` is `T` at `hi(l) < lo(r)`, `F` at `lo(l) ≥ hi(r)`, an equation `T`
 * when the range of its difference is `[0, 0]` and `F` when it holds no `0`;
 * an order atom with an end on the form `x` read through a spelling is
 * decided by that end too, on the ranges of its two sides.
 * The first round tries every
 * literal, a later one those built since and the holders of each variable
 * whose range changed.
 *
 * THE MONOTONE MOVE: every literal holding `x` a plain bound of FM's or a
 * literal with a DIRECTION, read on demand from the literal and never
 * stored, all of one direction; a literal with an end on the form `x` is a
 * bound, never asked for a direction. FM, its first case, is bounds alone:
 * `∃x` is FM_BOUNDS, over the ends on the form `x` or, failing that, over
 * those of one group of odd coefficient every literal has an end in, as
 * bounds on its form. A term is INCREASING in
 * `x` when it is `x`; `min` or `max` of increasing terms and terms free of
 * `x`, one increasing; `p ≫ k` or `p / c` over an increasing `p`, `k` a
 * constant and `c` a nonzero one; or a sum read on its form as a monus
 * `s ∸ t` (`form_row_of`, `k = 1`, no rest), `s` increasing or free of `x`
 * and `t` decreasing or free of `x`. DECREASING swaps the two words, and a
 * complement `p′` swaps them for `p`. LOCAL: a sum of form `x − r` is
 * increasing beside a plain lower bound whose end, as it stands or after
 * strictness, has the form `AF(r)`, one of form `r − x` decreasing beside
 * such an upper bound, the complement of either with the reverse trend,
 * and a literal resting on one is anchored on that side, `r` its anchor
 * end; any other sum has none. `l < r` is
 * DOWN when `l` increases or `r` decreases and neither moves the other way,
 * UP the other way round; an equation reads its difference up to its sign
 * as `T = 0`, DOWN for an increasing `T`; `¬` swaps. With every such
 * literal DOWN, `∃x` is FM_BOUNDS and each literal at each lower end after
 * strictness, at the terminal `0` when there is none; with every one UP, at
 * each upper end, at the terminal `1` when there is none. A literal
 * anchored on the side it is taken at is taken at each end there clamped
 * by its anchor ends, those of the end's own bound left out:
 * `max(ℓ*, r₁, …)` below, `min(υ*, r₁, …)` above. Each instance is
 * its own conjunct; every instance passes THE PAIR TEST, else the move
 * declines. An atom of FM_BOUNDS compares two ends as they stand and is not
 * tested. No cap and no LAST.
 *
 * SOLVE on an equation `e`, `2ᵛ·u·x + q = 0` with `v > 0`: COUNT against the
 * pivot, its `k₀` starting at `v`; then THE MULTIPLE, each `c·x` with
 * `v(c) ≥ v` in a literal but `e` becoming `m·q`, `m = −(c ≫ v)·u⁻¹` of
 * least magnitude modulo `2ⁿ⁻ᵛ`; then PROP 3 when `e` alone holds `x`, `e`
 * giving way to `2ⁿ⁻ᵛ·q = 0`, or to `t·M_v = 0` when `q` or `−q` is a plain
 * Boolean term `t`. A residue left takes the mask, on its fresh facts.
 *
 * THE ARCS: a literal holding `x` is an ARC HOLDER when every occurrence of
 * `x` in it is read and it is an order atom with an end on its form
 * `a·x ⊞ t`, as written or on a side, or a disequation with an odd
 * coefficient, each an ARC `b·x ⊟ s ≤ d` under an `x`-free guard, `b` the
 * lesser of `a` and `⊟a`, `1` for a disequation; WINDOW FM and ANCHORED
 * ENDS need every holder an arc holder. A literal enters by one
 * end: its written one, or of `x` on both sides the side whose group holds
 * another literal's written end of the other kind, the left first, else
 * the left; a group's first lower and upper end so taken merge into one
 * arc. A merged pair whose length is no constant is also kept SPLIT into
 * the arcs of its two ends, which ANCHORED ENDS alone reads. A UNIT arc
 * has `b = 1`. A pair of arcs passes THE PAIR TEST when the width guard's
 * rule admits an atom holding the variables of both but `x`.
 *
 * WINDOW FM: every arc read from an order atom and a WINDOW, a unit arc of
 * least length `c`, every length a constant, `d ≥ b − 1` and at most one
 * arc with `b > 1`, with every `bᵢ·c + dᵢ` and, for a pair off the window,
 * `bᵢ·(c + dⱼ) + dᵢ` at most `2ⁿ − 1`, `j` its unit arc; `∃x` is the guards
 * and, per pair, `bᵢ × sⱼ ⊟ sᵢ ⊞ bᵢ·dⱼ ≤ bᵢ·dⱼ + dᵢ`, a conjunction, so `x`
 * need not be LAST. Two arcs, `j` a unit arc, with `dᵢ ≥ bᵢ − 1` and
 * `bᵢ·dⱼ + dᵢ ≥ 2ⁿ − 1` always meet: `∃x` is the guards alone.
 *
 * The pair atoms: two whose forms differ in the constant alone
 * merge into their intersection when they hold at most `2ⁿ + 1` points
 * together. Declined past `window_fm_atoms_max` pair atoms after the merge
 * or when a pair fails the pair test.
 *
 * ANCHORED ENDS, where WINDOW FM declines: every arc read from an order
 * atom, split pairs as their ends, a WINDOW `w`, the unit arc of least
 * constant length `c`, and every other arc `j` ANCHORED to it, all in one
 * direction — START-ANCHORED when `bⱼ × s_w ⊟ sⱼ` is a constant `kⱼ`,
 * END-ANCHORED when `sⱼ ⊞ dⱼ ⊟ bⱼ × s_w ⊟ bⱼ·c` is, each with
 * `kⱼ + bⱼ·c ≤ 2ⁿ − 1`; its length may be any term. `∃x` is the literals
 * holding `x` at the window's end, `x ← s_w ⊞ c`, or at its start,
 * `x ← s_w`, each its own conjunct; the end when both apply. Each anchored
 * arc holds a suffix, or a prefix, of the window. A conjunction, so `x`
 * need not be LAST; `window_fm_atoms_max = 0` switches it off.
 *
 * SPLIT MIN/MAX: a literal one whole side of which, read on its form, is a
 * lattice term `μ = min(s, t)` or `max(s, t)` or its complement `−μ − 1`,
 * or an equation whose difference is `±μ` or `±(μ + 1)`, becomes one literal
 * per arm where its polarity is conjunctive: `max(s, t) < u`,
 * `u < min(s, t)`, `¬(min(s, t) < u)`, `¬(u < max(s, t))`, `max(s, t) = 0`,
 * `¬(min(s, t) = 0)`, `min(s, t) = F` and `¬(max(s, t) = F)`, `F = 2ⁿ − 1`;
 * a complement moves to the other side first, `μ′ < u` being `u′ < μ`.
 * THE LIFT ROW: an order-atom side `c·μ + R` whose form has a STATIC RANGE
 * with `μ` read at the hull of its arms is the `min`, or the `max`, of its
 * arm forms `c·AF(s) + R` and `c·AF(t) + R`, `min` for a `min` with
 * `c ≤ 2ⁿ⁻¹` or a `max` above, and splits as that term; a monus or a
 * distance with no rest and an equation are not lifted. A half of a row's
 * shape is split again in the same step; once a LIFT ROW is among the
 * splits, a literal ending as more than `lift_arms_max` halves is split by
 * its plain rows alone. At the pivot `x` the lattice term
 * must hold `x`, and a term with a bare operand `y` of the block, untried,
 * to which RANGE RENAME applies is kept whole, except in the pins
 * `max(s, t) = 0` and `min(s, t) = F`. Once the loop exits, every literal
 * whose lattice term holds a variable of the block is split.
 *
 * THE FINAL PASS: a candidate still in the block and LAST — every conjunct
 * holding it holds no other variable of the block — takes THE MONOTONE
 * MOVE, FM included, else WINDOW FM, else ANCHORED ENDS, else ENUMERATE or
 * TEST POINTS, the one of fewer CASES, ENUMERATE on a tie, in both passes,
 * and leaves the block; the disjunction ENUMERATE or TEST POINTS emits is
 * free of the block and goes to `indep`. The cases, counted before
 * anything is written, are ENUMERATE's `hᵛ` over its `v` values, `h` the
 * literals holding `x` that hold another variable, and TEST POINTS'
 * product over its candidates of the atoms written there. ENUMERATE: a constant
 * upper bound on `x` itself, at most `enum_max` values the constant bounds
 * allow, and no binder unit holding `x`, nested in a holder or not; `∃x` is
 * the disjunction of the instances `x ← j` of the conjuncts holding `x`,
 * over those values.
 *
 * TEST POINTS: every conjunct holding `x` an arc holder, its arcs unit
 * arcs, or an equation or order literal whose sides are PIECEWISE UNIT —
 * each side's FORMS, every `min` or `max` summand holding `x` read at a
 * form of either operand, at any depth, hold `x` in the monomial `x` alone
 * with coefficient `0`, `1` or `−1` — and no two COMPARED forms, of the two
 * operands of such a summand or of the two sides of the literal, holding
 * `x` with opposite signs. The candidates are each arc's start, a merged
 * pair's that of its merged arc, and for every other literal the start of
 * the arc of each comparison's end on the form holding `x`, the left one
 * when both do: both polarities of `P < Q` for the forms of the operands
 * of each such summand, and per pair of forms of the literal's sides the
 * literal's own, an equation read as each form of its difference against
 * `0`. `∃x` is the arcs' guards and the disjunction over the distinct
 * candidates of the instances `x ← τ` of the other literals beside, for
 * each arc whose start `τ` is not, the instance of its literal, or of a
 * merged pair its arc atom, `τ` on the arc, where that passes the width
 * rule against its two literals and the one its candidate was read from,
 * else its two instances. Declined with no candidate, past
 * `test_points_max` forms of one term or distinct candidates, on an arc
 * with `b > 1`, when an instance fails the pair test of its literal and
 * the one its candidate was read from, or when `x` has a ring-linear
 * equation of valuation `0`, SOLVE's.
 *
 * RANGE RENAME: when every occurrence of `x`, trees and units included, lies
 * inside a copy of one RANGE TERM `g` — `min` or `max` of an operand `p`
 * and a term free of `x`, or `p ≫ k`, `p / c`, `p % c` with constant `k`
 * and nonzero `c`, `p` the bare `x` or a bijection in it: a form `c·x + r`,
 * `c` odd, or the ring sum `x + r`, `r` free of `x` — or in a PLAIN BOUND
 * on `p`, an end on the form `x`, or for a bijection a written end on
 * `p`'s form, every copy becomes `x` and
 * `g`'s range is conjoined as a bound on `x`, in both passes. It repeats
 * at the pivot's turn while it applies, one level of a tower each time.
 * Declined when `x` occurs elsewhere or a binder above a copy of `g` binds
 * a variable of `g`. When no table term takes every occurrence, FORM-LEVEL
 * copies are read instead: forms — a literal equation's difference, else
 * the form of each maximal sum holding the monomial `x` — whose monomials
 * holding `x` are the two of one FORM ROW (`form_row_of`) over the bare
 * `x`, all one row with one other operand `t`, `j` or `E`: `k × (x ∸ t)`,
 * `k × (x ⊟ (x ≫ j))`, `k × (t ∸ x)` or `k × |x − E| − k·E`. Each form
 * becomes `k·x` plus its rest, and the range `[0, t′]`, `[0, F ⊟ (F ≫ j)]`,
 * `[0, t]` or `[0, max(E, E′)]` is conjoined; the last two decline beside a
 * plain bound. THROUGH BOUNDS, beside a plain bound, `g` is no `%`,
 * and each bound is mapped through `g`, a kept bound on a bijection being
 * written with `x` for `p`: a
 * mapped end that folds to a constant replaces its bound; on the
 * conjunctive side, the uppers of `min` and the lowers of `max`, any other
 * end leaves its bound as it stands; elsewhere, a form-level row's
 * `e ⊟ g[x ← e]` included, the mapped bound replaces it. FM_BOUNDS's PAIR
 * atoms, or the LONE atoms of the replaced strict
 * ends, are conjoined, and the range bound only where its side keeps a
 * bound or has none. It stands back when every copy of `g` is the lattice
 * term of a literal SPLIT MIN/MAX reads as a row, THE LIFT ROW where the
 * split takes it first, the other side free of `x`, or when THE MONOTONE
 * MOVE applies to `x` with a literal with a direction, its width rule
 * included; it declines when a mapped
 * bound fails the width rule, or when a constant end would
 * give way to a term while ENUMERATE's count holds.
 *
 * THE PAIR RULE, once RANGE RENAME no longer applies to `x`: `x` and one
 * other variable `y` of the block, the other operand of the first copy met,
 * every occurrence of each, trees and units included, inside a copy of
 * `min(x, y)` or `max(x, y)`, operands in either order, a monomial `k·x` or
 * `k·y` of a form holding both with the same `k` — the difference of a
 * literal equation, else the form of a maximal sum — or the literal `x = y`
 * or `¬(x = y)`. Every copy of `min` becomes the first of the two in
 * content order, every copy of `max` the other, and `¬(other < first)` is
 * conjoined, in both passes; both stay in the block.
 *
 * THE GUARD ON SOLVE: its substitution, the mask's included, passes the
 * WIDTH GUARD (`width_guard`, simplify.h) over the atoms mentioning `x` of
 * the binder units holding it, all or nothing; in the SAFE pass over the
 * part's other atoms mentioning `x` too. A refused SOLVE leaves `e` as it
 * stands, and the ALL pass CONVERTS every ring-linear disequation of `x`
 * unless `x` fails `RE_CHECK`. The MULTIPLE's witness is the lone term of
 * `q`, guarded over the literals it rewrites in the SAFE pass alone.
 *
 * THE ARM-WISE TEST, over the part's own atoms in both passes, for a
 * LATTICE WITNESS: one `min` or `max` atom `μ` with affine arms `s`, `t`.
 * Each other literal holding `x` is a WHOLE SIDE — `x` or `x′` against a
 * side free of `x`, or a BOUNDARY equation — written `L[x ← μ]`; or has a
 * DIRECTION, read with no anchor, LOCAL BY RANGE at `[0, 2ⁿ − 1]` and then
 * at the hull of the arms: UP under `min` and DOWN under `max` it is
 * written as `L[x ← s]` and `L[x ← t]`, the other direction, through no
 * monus and no LOCAL BY RANGE sum, as `L[x ← μ]`. Each rewrite passes the
 * width rule, a half against its arm, a whole one against both. A literal
 * of no row, a negative tree among them, fails the test. Passed with
 * `a ∈ {1, 2ⁿ − 1}`, SOLVE is safe; failed, the ALL pass substitutes `μ`
 * as an unsafe move.
 *
 * THE TRANSACTION: a part keeps that pass when it fired no unsafe move or
 * left the part FULLY PURE; else `ISOLATE_PART` runs again from the part as
 * it entered, with the SAFE moves alone — FOLD, COUNT, THE MONOTONE MOVE,
 * RANGE RENAME, THE PAIR RULE, SPLIT MIN/MAX, WINDOW FM, ANCHORED ENDS,
 * ENUMERATE, TEST POINTS,
 * and SOLVE with `v = 0` and `a ∈ {1, 2ⁿ − 1}` guarded over the whole part,
 * a lattice witness by the arm-wise test, PROP 3, and the MULTIPLE with `a ∈ {2ᵛ, 2ⁿ − 2ᵛ}` when PROP 3 follows.
 * ENUMERATE and TEST POINTS build only atoms free of the block;
 * WINDOW FM brings no inverse and no mask, a sibling in both starts of a
 * pair taking the sum or difference of its two coefficients there, after a
 * coefficient of the formula scaled one start;
 * ANCHORED ENDS folds `bⱼ × x` into a constant at the window's end. A SOLVE or
 * a MULTIPLE in the ALL pass that the SAFE pass would not take counts as an
 * unsafe move, so the SAFE pass takes the same steps as an ALL pass that
 * fired none.
 *
 * A substitution — SOLVE's, the mask of SOLVE with `v > 0`, RANGE
 * RENAME's `[g ← x]` and THE PAIR RULE's — enters negative trees and binder
 * units, and CONVERT
 * and SPLIT MIN/MAX rewrite one literal alone, so none of them needs another
 * occurrence read, but for RANGE RENAME's plain bounds, THE PAIR RULE's
 * sums and literal and the literals the arm-wise test reads;
 * ENUMERATE reads its constant bounds alone, the MULTIPLE its equation and
 * the occurrences it replaces. COUNT, RENAME, FM, WINDOW FM and ANCHORED
 * ENDS need every occurrence of their variable read, a scaled one
 * counting as read for COUNT, the MULTIPLE, WINDOW FM and ANCHORED ENDS
 * alone. A literal whose form cancels `x` keeps its value under `x ← 0`,
 * and gets it before `x` leaves the block by COUNT, FM, PROP 3, WINDOW FM,
 * ANCHORED ENDS, ENUMERATE or TEST POINTS,
 * where `x` must not stay free once its binder is gone, and before a slot
 * RENAME, whose atoms it then need not hand over.
 *
 * Cost: when no conjunct of the clause gives a candidate, one walk of cached
 * sets per conjunct and nothing else. FOLD rebuilds the range of a variable
 * after one of its holders changed, one walk of its bounds' memoised end
 * forms, and reads each literal it tries once, its sides' forms walked with
 * their operands' memoised forms; a literal that is a source meets its
 * variable's other bounds again. A part taken is read once, each
 * conjunct's reading kept for the whole loop, and a move reads only the
 * conjuncts it builds; the SAFE pass reads the part again, its forms and
 * keys memoised. Every test on a variable is a scan of its stored
 * occurrences, redone only after a move touched one of its conjuncts, as
 * is the scan that reads its ends into their groups, one form comparison
 * per end and group, and per order atom without a written end on `x` the
 * coefficients and rests of the spellings' sides compared, one term built
 * when one is the form `x`; per order atom holding `x` on both sides with
 * one coefficient the two differences of its sides are built. The
 * guard on SOLVE reads cached free-variable sets of the atoms mentioning
 * `x` before anything is dropped or substituted, the arm-wise test one
 * direction per literal it reads; the MULTIPLE scans the
 * pivot's holders once and builds one form per side it rewrites. Each
 * firing of RANGE RENAME walks the holders of a pivot whose occurrences are
 * unread, unreadable or may bound its operand, once, pruned at subtrees free
 * of it and at copies of `g`, reading the memoised form of each operand it
 * tries, and collects the binders it passes for its binder test on the way;
 * when that walk fails, a second one reads the memoised form of each
 * maximal sum and builds one rest per form;
 * through bounds it builds one mapped end per bound and tests its width.
 * THE PAIR RULE searches the
 * pivot's holders for its first copy, then walks the holders of the pair
 * once, pruned as RANGE RENAME's walk, reading the memoised form of each
 * maximal sum, and substitutes every copy in one rewrite per holder. SPLIT
 * MIN/MAX reads the
 * forms of the pivot's holders, or once of every conjunct, and builds two
 * halves per lattice operator it takes, THE LIFT ROW reading one static
 * range per lattice summand it tries, a literal past `lift_arms_max`
 * split again by its plain rows alone; its protection runs RANGE RENAME's
 * test once per untried bare operand until that variable's holders change.
 * The arcs of a variable
 * are read once, with one scan of its holders, for WINDOW FM, ANCHORED
 * ENDS and TEST POINTS alike; WINDOW FM checks one product per pair, builds
 * one form per pair, stopping at the first atom past the cap, and merges
 * each into those of its form; ANCHORED ENDS builds
 * two forms per arc and one substitution per holder; ENUMERATE one
 * substitution per value and holder, TEST POINTS at most `test_points_max`
 * forms per term, a start per arc and per pair of compared forms, one arc
 * atom per candidate and merged pair, one pair test per candidate and
 * instance and one substitution per candidate and instance written.
 */
template <NodeType node>
std::optional<isolation<node>> isolate_arithmetic(const trefs& conjuncts,
	const block& X);

} // namespace idni::tau_lang::anti_prenexing

#include "isolate.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_H__
