// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file linear_arithmetic.h
 * @brief §7 `LINEAR_ARITHMETIC_TO_BA`: each LINEAR operator (§1) computed
 * on its operands' bit vectors, the result's bits out.
 *
 * A WORD is its bits, bit `i` of weight `2^i`, read unsigned mod `2^n`: the
 * reading `ba_has_modular_bits` declares and the solver shares. A BIT is any
 * type with `&`, `|`, `^` and `~` that compares equal to `true` exactly when
 * it is the constant one and to `false` when it is the constant zero. A
 * constant operand — a multiplier, a divisor, a shift count — is a `bits`.
 *
 * Constants fold: no bit operation is built whose result a constant bit
 * already decides. A carry or a borrow runs from bit 0 up, as it does by
 * nature. A comparison of its own runs from the top bit down: the sweep's
 * slice-major order puts bit 0 at the top of a BDD, and a BDD is cheapest to
 * build from the bottom of its order up.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_H__

#include <cstddef>
#include <optional>
#include <vector>

#include "defs.h"

namespace idni::tau_lang::anti_prenexing {

template <typename B>
class linear_arithmetic {
public:
	/// A word's bits, bit `i` of weight `2^i`.
	using word = std::vector<B>;
	/// A constant's bits, bit `i` of weight `2^i`.
	using bits = std::vector<bool>;

	/// `⌊t / c⌋` and `t − c·⌊t / c⌋`.
	struct division {
		word quotient;
		word remainder;
	};

	linear_arithmetic(B zero, B one);

	/// The constant @p c as a word of its own width.
	word constant(const bits& c) const;
	/// The constant the word @p x is, nothing when a bit is not constant.
	static std::optional<bits> constant_of(const word& x);
	/// The value of @p k, or @p n when it is at least @p n.
	static size_t count(const bits& k, size_t n);

	/// `s ⊞ t`.
	word add(const word& s, const word& t) const;
	/// The borrows `b_0 = 0 … b_{count−1}` of `s ⊟ t`: `b_i` enters bit
	/// `i`, and `b_n` is `s < t`. @p count is at most `n + 1`.
	word borrows(const word& s, const word& t, size_t count) const;
	/// `s ⊟ t` from its first `n` borrows @p b.
	word difference(const word& s, const word& t, const word& b) const;
	/// `s < t` when the operands' constant top bits decide it.
	static std::optional<bool> decided_less(const word& s, const word& t);
	/// `s < t`, built from the top bit down.
	B less(const word& s, const word& t) const;
	/// Bitwise `c ? s : t`.
	word select(const B& c, const word& s, const word& t) const;

	/// `t ≪ k` and `t ≫ k`; `k ≥ n` gives `0`.
	word shift_left(const word& t, size_t k) const;
	word shift_right(const word& t, size_t k) const;
	/// `c × t` mod `2^n`.
	word multiply(const word& t, const bits& c) const;
	/// `t / c` and `t % c` for a nonzero @p c, over the integers.
	division divide(const word& t, const bits& c) const;
	/// `(τ) t` for `τ` of width @p n: the low bits kept, zero-extended.
	word cast(const word& t, size_t n) const;

private:
	B zero, one;

	static bool bit(const bits& c, size_t i);
	static bool is_constant(const B& b);
	B conj(const B& a, const B& b) const;
	B disj(const B& a, const B& b) const;
	B sum(const B& a, const B& b) const;
	B neg(const B& a) const;
	/// The majority of @p a, @p b and @p c, with `a ⊕ b` at hand.
	B maj(const B& a, const B& b, const B& c, const B& a_sum_b) const;
	/// The borrow out of one bit of `s ⊟ t`, `maj(¬s, t, b)`.
	B borrow(const B& s, const B& t, const B& b) const;
	B mux(const B& c, const B& a, const B& b) const;
};

} // namespace idni::tau_lang::anti_prenexing

#include "linear_arithmetic.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__LINEAR_ARITHMETIC_H__
