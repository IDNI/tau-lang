// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__
#define __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__

#include "backends/cvc5/cvc5.h" // Only for IDE resolution, not really needed.
#include "boolean_algebras/big_int.h"

#include <string_view>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "cvc5"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// Binary builders take operands of the same sort.

// Boolean connectives over Boolean-sorted terms.
inline Term make_term_not(const Term& t) {
	return cvc5_term_manager.mkTerm(Kind::NOT, {t});
}

inline Term make_term_and(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::AND, {l, r});
}

// Of two terms of any one sort.
inline Term make_term_equal(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::EQUAL, {l, r});
}

// Bitwise/arithmetic ops: one BITVECTOR_* kind each, operands of equal
// width. Deviations from the obvious kind are noted per function.
inline Term make_bitvector_not(const Term& t) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_NOT, {t});
}

inline Term make_bitvector_and(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_AND, {l, r});
}

inline Term make_bitvector_or(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_OR, {l, r});
}

inline Term make_bitvector_xor(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_XOR, {l, r});
}

inline Term make_bitvector_add(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_ADD, {l, r});
}

inline Term make_bitvector_sub(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_SUB, {l, r});
}

inline Term make_bitvector_mul(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_MULT, {l, r});
}

// UNSIGNED division (BITVECTOR_UDIV), not signed SDIV.
inline Term make_bitvector_div(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_UDIV, {l, r});
}

// UNSIGNED remainder (BITVECTOR_UREM), not signed SREM/SMOD.
inline Term make_bitvector_mod(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_UREM, {l, r});
}

inline Term make_bitvector_shl(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_SHL, {l, r});
}

// Logical (zero-filling) right shift (BITVECTOR_LSHR), not ASHR.
inline Term make_bitvector_shr(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_LSHR, {l, r});
}

// Widen `t` by `extra_bits` leading zero bits.
inline Term make_bitvector_zero_extend(const Term& t, size_t extra_bits) {
	auto op = cvc5_term_manager.mkOp(Kind::BITVECTOR_ZERO_EXTEND, {(uint32_t)extra_bits});
	return cvc5_term_manager.mkTerm(op, {t});
}

// Extract bits hi..lo of `t`, inclusive (hi >= lo, both within width).
inline Term make_bitvector_extract(const Term& t, size_t hi, size_t lo) {
	auto op = cvc5_term_manager.mkOp(Kind::BITVECTOR_EXTRACT, {(uint32_t)hi, (uint32_t)lo});
	return cvc5_term_manager.mkTerm(op, {t});
}

inline bool bitvector_literal_fits(const size_t size, const std::string& str,
		const size_t base) {
	if (size == 0 || size > UINT32_MAX || str.empty()) return false;
	if (base != 2 && base != 10 && base != 16) return false;
	const auto first = str.find_first_not_of('0');
	if (first == std::string::npos) return true;
	const auto digits = std::string_view(str).substr(first);
	// Bound the conversion by the width even for a million-digit input.
	// 30103/100000 rounds log10(2) up. The width fits in 32 bits.
	const uint64_t cap = base == 10 ? uint64_t{30103} * size / 100000 + 2
		: base == 16 ? (size - 1) / 4 + 1 : size;
	if (digits.size() > cap) return false;
	const auto value = big_int::from_digits(digits, static_cast<int>(base));
	return value && value->bit_width() <= size;
}

// All-zeros value (the algebra's bottom element).
inline cvc5::Term make_bitvector_bottom_elem(const size_t size) {
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), 0);
}

// All-ones value (the algebra's top element).
inline cvc5::Term make_bitvector_top_elem(const size_t size) {
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), std::string(size, '1'), 2);
}

inline bool bitvector_value_fits(const size_t size, const uint64_t value) {
	if (size == 0 || size > UINT32_MAX) return false;
	return size >= 64 || (value >> size) == 0;
}

// cvc5 keeps the low `size` bits of a wider value: callers check
// bitvector_value_fits first.
inline cvc5::Term make_bitvector_value(const size_t size, const uint64_t value) {
	DBG(assert(bitvector_value_fits(size, value));)
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), value);
}

// cvc5 throws on a string that does not fit.
inline Term make_bitvector_value(size_t size, const std::string& value, size_t base = 2) {
	DBG(assert(bitvector_literal_fits(size, value, base));)
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), value, static_cast<uint32_t>(base));
}

/// The terms of the persistent manager under the names of word_terms
/// (cvc5_bitblast.h), so that one reading of a formula writes either.
struct cvc5_terms {
	using term = Term;

	static cvc5_terms& current() { static cvc5_terms all; return all; }

	static Kind kind(const term& t) { return t.getKind(); }
	/// The bits of a word; 0 for a truth value.
	static size_t width(const term& t) {
		const Sort s = t.getSort();
		return s.isBitVector() ? s.getBitVectorSize() : 0;
	}
	static size_t count(const term& t) { return t.getNumChildren(); }
	static term operand(const term& t, size_t i) { return t[i]; }
	/// The binary digits of a constant, the highest first.
	static std::string digits(const term& t) { return t.getBitVectorValue(2); }

	/// A new variable named @p name(): Kind::CONSTANT is free, Kind::VARIABLE is
	/// for a binder.
	static term open(Kind k, size_t width, const auto& name) {
		const Sort s = cvc5_term_manager.mkBitVectorSort(static_cast<uint32_t>(width));
		return k == Kind::CONSTANT ? cvc5_term_manager.mkConst(s, name())
			: cvc5_term_manager.mkVar(s, name());
	}
	static term truth(bool b) { return cvc5_term_manager.mkBoolean(b); }
	static term number(size_t width, uint64_t k) {
		return make_bitvector_value(width, k); }
	/// 2^i, or 0 when that does not fit.
	static term power(size_t width, size_t i) {
		std::string digits(width, '0');
		if (i < width) digits[width - 1 - i] = '1';
		return value(width, digits);
	}
	static term value(size_t width, const std::string& digits) {
		return make_bitvector_value(width, digits, 2); }
	static term make(Kind k, const std::vector<term>& x) {
		return cvc5_term_manager.mkTerm(k, x); }
	static term extend(const term& t, size_t bits) {
		return make_bitvector_zero_extend(t, bits); }
	/// The bits @p high to @p low.
	static term extract(const term& t, size_t high, size_t low) {
		return make_bitvector_extract(t, high, low); }
};

} // namespace idni::tau_lang

#include "backends/cvc5/cvc5.tmpl.h"

#endif // __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__
