// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_terms.h
 * @brief The words of float_core.h as cvc5 bit-vector terms.
 *
 * An operation of the core over terms is a bit-vector term: the solver sees no
 * floating-point sort, for any format, and its answer is about the operation
 * the constants are computed with.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__

#include <cstdint>
#include <string>

#include "backends/cvc5/cvc5.h"
#include "floating_point/float_core.h"

namespace idni::tau_lang::float_core {

/// Terms as the words of float_core.h: bit vectors, and Boolean terms as bits.
struct solver_terms {
	using num = std::size_t;
	using word = cvc5::Term;
	using bit = cvc5::Term;
	using kind = cvc5::Kind;

	static num width(const word& a) {
		return a.getSort().getBitVectorSize(); }
	static word number(num n, std::uint64_t k) {
		if (n < 64) k &= (std::uint64_t{ 1 } << n) - 1;
		return cvc5_term_manager.mkBitVector(
			static_cast<std::uint32_t>(n), k);
	}
	static word power(num n, num i) {
		std::string bits(n, '0');
		if (i < n) bits[n - 1 - i] = '1';
		return cvc5_term_manager.mkBitVector(
			static_cast<std::uint32_t>(n), bits, 2);
	}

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
		return cvc5_term_manager.mkTerm(kind::BITVECTOR_NOT, { a }); }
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
		return cvc5_term_manager.mkTerm(cvc5_term_manager.mkOp(
			kind::BITVECTOR_EXTRACT, { static_cast<std::uint32_t>(hi),
				static_cast<std::uint32_t>(lo) }), { a });
	}
	static word concat(const word& high, const word& low) {
		return make(kind::BITVECTOR_CONCAT, high, low); }
	static word zext(const word& a, num n) {
		const num w = width(a);
		return n == w ? a : cvc5_term_manager.mkTerm(cvc5_term_manager.mkOp(
			kind::BITVECTOR_ZERO_EXTEND,
			{ static_cast<std::uint32_t>(n - w) }), { a });
	}

	static bit both(const bit& x, const bit& y) {
		return make(kind::AND, x, y); }
	static bit either(const bit& x, const bit& y) {
		return make(kind::OR, x, y); }
	static bit differ(const bit& x, const bit& y) {
		return make(kind::XOR, x, y); }
	static bit no(const bit& x) {
		return cvc5_term_manager.mkTerm(kind::NOT, { x }); }
	static bit truth(bool b) { return cvc5_term_manager.mkBoolean(b); }
	/// @p a where @p c holds, else @p b: two words or two bits.
	static cvc5::Term pick(const bit& c, const cvc5::Term& a,
		const cvc5::Term& b)
	{
		return cvc5_term_manager.mkTerm(kind::ITE, { c, a, b });
	}

private:
	static cvc5::Term make(kind k, const cvc5::Term& a, const cvc5::Term& b) {
		return cvc5_term_manager.mkTerm(k, { a, b }); }
};

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TERMS_H__
