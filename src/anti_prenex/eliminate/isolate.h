// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file isolate.h
 * @brief §7 "Finite — arithmetic isolation": THE READING, the occurrence
 * each block variable has in one conjunct.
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

namespace idni::tau_lang::anti_prenexing {

/// §7 the OCCURRENCE of a block variable `x` in one conjunct.
enum class occurrence_kind : unsigned char {
	/// A (¬)equation `p = a·x + q`, the monomial `x` the only one holding `x`.
	ring_linear,
	/// An order-atom side `c·x + r`, `c` odd.
	affine,
	/// The one monomial holding `x` is a Boolean atom with every `x` in it at
	/// a Boolean position.
	slot,
	/// `x` in a product, under an opaque operator, with an even coefficient
	/// in an order atom, in two monomials of one form, or hidden.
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
	/// The summand of `x` in the form; ring_linear, affine and slot.
	size_t index = 0;
	/// The slot's key, its BDD under the global order; slot only.
	tref key = nullptr;
};

/// A form without one of its summands: the rest of an occurrence, free of
/// its variable.
struct form_rest {
	const arith_form* f;
	size_t skip;
	size_t size() const { return f->terms.size() - 1; }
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
 * its two sides. A Boolean atom of a form holding a variable of @p X is
 * keyed by its BDD, built as the key alone through `term_of`, so a slot met
 * as a backed side and inside a leaf has one key; a variable of @p X in a
 * leaf of the key is HIDDEN there.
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
	std::vector<occurrence> occ;
};

} // namespace idni::tau_lang::anti_prenexing

#include "isolate.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_H__
