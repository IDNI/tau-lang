// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_terms.h
 * @brief The words of float_core.h as bit-vector terms.
 *
 * An operation of the core over terms is a bit-vector term: neither cvc5 nor the
 * bits of a question see a floating-point sort, for any format, and the answer is
 * about the operation the constants are computed with.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__

#include <cstdint>

#include "backends/cvc5/cvc5.h"
#include "floating_point/float_core.h"

namespace idni::tau_lang::float_core {

/// The terms of @p Terms, cvc5_terms or word_terms, as the words of float_core.h:
/// bit vectors, and Boolean terms as bits.
template <typename Terms>
struct term_words {
	using num = std::size_t;
	using word = typename Terms::term;
	using bit = word;
	using kind = cvc5::Kind;

	static num width(const word& a) { return to().width(a); }
	static word number(num n, std::uint64_t k) {
		if (n < 64) k &= (std::uint64_t{ 1 } << n) - 1;
		return to().number(n, k);
	}
	static word power(num n, num i) { return to().power(n, i); }

	static word add(const word& a, const word& b) {
		return make(kind::BITVECTOR_ADD, a, b); }
	static word sub(const word& a, const word& b) {
		return make(kind::BITVECTOR_SUB, a, b); }
	static word mul(const word& a, const word& b) {
		return make(kind::BITVECTOR_MULT, a, b); }
	static word udiv(const word& a, const word& b) {
		return make(kind::BITVECTOR_UDIV, a, b); }
	static word urem(const word& a, const word& b) {
		return make(kind::BITVECTOR_UREM, a, b); }

	static word band(const word& a, const word& b) {
		return make(kind::BITVECTOR_AND, a, b); }
	static word bor(const word& a, const word& b) {
		return make(kind::BITVECTOR_OR, a, b); }
	static word bxor(const word& a, const word& b) {
		return make(kind::BITVECTOR_XOR, a, b); }
	static word bnot(const word& a) {
		return to().make(kind::BITVECTOR_NOT, { a }); }
	static word shl(const word& a, const word& k) {
		return make(kind::BITVECTOR_SHL, a, k); }
	static word lshr(const word& a, const word& k) {
		return make(kind::BITVECTOR_LSHR, a, k); }

	static bit ult(const word& a, const word& b) {
		return make(kind::BITVECTOR_ULT, a, b); }
	static bit ule(const word& a, const word& b) {
		return make(kind::BITVECTOR_ULE, a, b); }
	static bit eq(const word& a, const word& b) {
		return make(kind::EQUAL, a, b); }

	static word extract(const word& a, num hi, num lo) {
		return to().extract(a, hi, lo); }
	static word concat(const word& high, const word& low) {
		return make(kind::BITVECTOR_CONCAT, high, low); }
	static word zext(const word& a, num n) {
		const num w = width(a);
		return n == w ? a : to().extend(a, n - w);
	}

	static bit both(const bit& x, const bit& y) {
		return make(kind::AND, x, y); }
	static bit either(const bit& x, const bit& y) {
		return make(kind::OR, x, y); }
	static bit differ(const bit& x, const bit& y) {
		return make(kind::XOR, x, y); }
	static bit no(const bit& x) {
		return to().make(kind::NOT, { x }); }
	static bit truth(bool b) { return to().truth(b); }
	/// @p a where @p c holds, else @p b: two words or two bits.
	static word pick(const bit& c, const word& a, const word& b) {
		return to().make(kind::ITE, { c, a, b }); }

private:
	static Terms& to() { return Terms::current(); }
	static word make(kind k, const word& a, const word& b) {
		return to().make(k, { a, b }); }
};

/// The words of the terms of cvc5.
using solver_terms = term_words<cvc5_terms>;

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__
