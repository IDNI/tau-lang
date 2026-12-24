// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__
#define __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__

#include "backends/cvc5/cvc5.h" // Only for IDE resolution, not really needed.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "cvc5"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// Definitions of the builders declared in cvc5.h: thin mkTerm wrappers
// around the global cvc5_term_manager, one cvc5 Kind each.

// Boolean connectives over Boolean-sorted terms.
inline Term make_term_not(const Term& t) {
	return cvc5_term_manager.mkTerm(Kind::NOT, {t});
}

inline Term make_term_and(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::AND, {l, r});
}

inline Term make_term_or(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::OR, {l, r});
}

// Quantifiers: wrap the bound variable(s) in a VARIABLE_LIST and bind
// them in `body`. Variables must come from mkVar (make_bitvector_var).
inline Term make_term_forall(const Term& var, const Term& body) {
	auto vars = cvc5_term_manager.mkTerm(Kind::VARIABLE_LIST, {var});
	return cvc5_term_manager.mkTerm(Kind::FORALL, {vars, body});
}

inline Term make_term_forall(const std::vector<Term>& vars, const Term& body) {
	auto cvc5_var_list = cvc5_term_manager.mkTerm(Kind::VARIABLE_LIST, vars);
	return cvc5_term_manager.mkTerm(Kind::FORALL, {cvc5_var_list, body});
}

inline Term make_term_exists(const Term& var, const Term& body) {
	auto vars = cvc5_term_manager.mkTerm(Kind::VARIABLE_LIST, {var});
	return cvc5_term_manager.mkTerm(Kind::EXISTS, {vars, body});
}

inline Term make_term_exists(const std::vector<Term>& vars, const Term& body) {
	auto cvc5_var_list = cvc5_term_manager.mkTerm(Kind::VARIABLE_LIST, vars);
	return cvc5_term_manager.mkTerm(Kind::EXISTS, {cvc5_var_list, body});
}

// Sort-generic (dis)equality.
inline Term make_term_equal(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::EQUAL, {l, r});
}

inline Term make_term_distinct(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::DISTINCT, {l, r});
}

// Comparisons. TRAP: all four are UNSIGNED bitvector comparisons
// (ULE/UGT/UGE/ULT) despite the generic make_term_* names.

// l <= r, unsigned (BITVECTOR_ULE).
inline Term make_term_less_equal(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_ULE, {l, r});
}

// l > r, unsigned (BITVECTOR_UGT).
inline Term make_term_greater(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_UGT, {l, r});
}

// l >= r, unsigned (BITVECTOR_UGE).
inline Term make_term_greater_equal(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_UGE, {l, r});
}

// l < r, unsigned (BITVECTOR_ULT).
inline Term make_term_less(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_ULT, {l, r});
}

// Bound variable of sort `s`: only usable inside a quantifier body.
inline Term make_bitvector_var(const Sort& s, const std::string& name) {
	return cvc5_term_manager.mkVar(s, name.c_str());
}

// Bitwise/arithmetic ops: one BITVECTOR_* kind each, operands of equal
// width. Deviations from the obvious kind are noted per function.
inline Term make_bitvector_not(const Term& t) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_NOT, {t});
}

inline Term make_bitvector_and(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_AND, {l, r});
}

inline Term make_bitvector_nand(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_NAND, {l, r});
}

inline Term make_bitvector_or(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_OR, {l, r});
}

inline Term make_bitvector_nor(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_NOR, {l, r});
}

inline Term make_bitvector_xor(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_XOR, {l, r});
}

inline Term make_bitvector_xnor(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::BITVECTOR_XNOR, {l, r});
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

// Unsigned minimum/maximum. SMT-LIB has no bvmin/bvmax kind: both lower
// to ITE over BITVECTOR_ULE (unsigned, like every comparison here).
inline Term make_bitvector_min(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::ITE,
		{cvc5_term_manager.mkTerm(Kind::BITVECTOR_ULE, {l, r}), l, r});
}

inline Term make_bitvector_max(const Term& l, const Term& r) {
	return cvc5_term_manager.mkTerm(Kind::ITE,
		{cvc5_term_manager.mkTerm(Kind::BITVECTOR_ULE, {l, r}), r, l});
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

// The join (`join` set) or the meet of `body` over every value of `var`, one
// quantifier per bit: the union over i of ite(Q var (body & 2^i != 0), 2^i,
// 0), Q exists for the join and forall for the meet. Each condition reads
// one bit of `body`, so the BDD decision (cvc5_bitblast_sat) quantifies that
// bit's circuit alone, and cvc5 sees each bit as a quantified formula of
// its own. Each bit builds a constant of the body's width, so a very wide
// body costs time and memory quadratic in its width: the limits of the
// command are checked at every bit, as no node of a BDD does it here.
inline Term make_bitvector_over_all_values(const Term& var, const Term& body,
	bool join)
{
	const uint32_t w = body.getSort().getBitVectorSize();
	const Term zero = cvc5_term_manager.mkBitVector(w, 0);
	Term acc;
	for (uint32_t i = 0; i < w; ++i) {
		check_limits();
		std::string digits(w, '0');
		digits[w - 1 - i] = '1';
		const Term bit = cvc5_term_manager.mkBitVector(w, digits, 2);
		const Term set = make_term_distinct(
			make_bitvector_and(body, bit), zero);
		const Term sel = cvc5_term_manager.mkTerm(Kind::ITE, {
			join ? make_term_exists(var, set)
				: make_term_forall(var, set), bit, zero });
		acc = acc.isNull() ? sel : make_bitvector_or(acc, sel);
	}
	return acc;
}

inline Term make_bitvector_join_over(const Term& var, const Term& body) {
	return make_bitvector_over_all_values(var, body, true);
}

inline Term make_bitvector_meet_over(const Term& var, const Term& body) {
	return make_bitvector_over_all_values(var, body, false);
}

inline bool bitvector_literal_fits(const size_t size, const std::string& str,
		const size_t base) {
	if (size == 0 || size > UINT32_MAX || str.empty()) return false;
	if (base != 2 && base != 10 && base != 16) return false;
	std::vector<uint8_t> digits;
	for (char c : str) {
		uint8_t d;
		if (c >= '0' && c <= '9') d = static_cast<uint8_t>(c - '0');
		else if (c >= 'a' && c <= 'f') d = static_cast<uint8_t>(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') d = static_cast<uint8_t>(c - 'A' + 10);
		else return false;
		if (d >= base) return false;
		if (!digits.empty() || d != 0) digits.push_back(d);
	}
	// The value is 0 and fits any width.
	if (digits.empty()) return true;
	// Power-of-two bases: every digit after the leading one is exactly
	// log2(base) bits, so the bit length is known without any arithmetic.
	if (base != 10) {
		const size_t per_digit = base == 2 ? 1 : 4;
		size_t lead_bits = 0;
		for (uint8_t d = digits.front(); d != 0; d >>= 1) ++lead_bits;
		// compare without multiplying, so that a huge literal cannot overflow
		if (digits.size() - 1 > size / per_digit) return false;
		return (digits.size() - 1) * per_digit + lead_bits <= size;
	}
	// Decimal: a value below 2^size has at most floor(size * log10(2)) + 1
	// digits. Refusing longer literals here keeps the exact check below
	// bounded by the width, however long the literal is. 30103/100000 rounds
	// log10(2) up, so the cap never refuses a literal that fits.
	if (digits.size() > size / 100000 * 30103
			+ size % 100000 * 30103 / 100000 + 2)
		return false;
	// Convert to 32-bit limbs (least significant first) and take the bit
	// length of the result; this is linear in the digits times the limbs
	// instead of one pass over the digits per counted bit.
	std::vector<uint32_t> limbs;
	for (uint8_t d : digits) {
		uint64_t carry = d;
		for (uint32_t& l : limbs) {
			uint64_t cur = static_cast<uint64_t>(l) * 10 + carry;
			l = static_cast<uint32_t>(cur);
			carry = cur >> 32;
		}
		if (carry != 0) limbs.push_back(static_cast<uint32_t>(carry));
	}
	size_t bits = (limbs.size() - 1) * 32;
	for (uint32_t top = limbs.back(); top != 0; top >>= 1) ++bits;
	return bits <= size;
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

// `base` defaults to 2 at the declaration in cvc5.h. cvc5 throws on a
// string that does not fit: callers check bitvector_literal_fits first.
inline cvc5::Term make_bitvector_value(const size_t size, const std::string& value, const size_t base) {
	DBG(assert(bitvector_literal_fits(size, value, base));)
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), value, static_cast<uint32_t>(base));
}

// TRAP: builds a cvc5 BOOLEAN `true` (mkBoolean), not a bitvector.
inline cvc5::Term make_bitvector_true() {
	return cvc5_term_manager.mkBoolean(true);
}

// TRAP: builds a cvc5 BOOLEAN `false` (mkBoolean), not a bitvector.
inline cvc5::Term make_bitvector_false() {
	return cvc5_term_manager.mkBoolean(false);
}

inline cvc5::Term make_bitvector_one(const size_t size) {
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(size), 1);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__CVC5__CVC5_BUILDERS_TMPL_H__
