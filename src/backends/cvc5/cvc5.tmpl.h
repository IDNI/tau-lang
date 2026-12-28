// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__
#define __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__

#include "backends/cvc5/cvc5.h" // Only for IDE resolution, not really needed.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "cvc5"

namespace cvc5 {

using namespace idni::tau_lang;

// ADL finds these in cvc5. Bitwise operators fold BA constants, whose
// readers require a value. Arithmetic builds a term for later evaluation.
inline Term operator|(const Term& l, const Term& r) {
	return normalize_bv(make_bitvector_or(l, r));
}
inline Term operator&(const Term& l, const Term& r) {
	return normalize_bv(make_bitvector_and(l, r));
}
inline Term operator^(const Term& l, const Term& r) {
	return normalize_bv(make_bitvector_xor(l, r));
}
inline Term operator~(const Term& t) {
	return normalize_bv(make_bitvector_not(t));
}

inline Term operator+(const Term& l, const Term& r) { return make_bitvector_add(l, r); }
inline Term operator-(const Term& l, const Term& r) { return make_bitvector_sub(l, r); }
inline Term operator*(const Term& l, const Term& r) { return make_bitvector_mul(l, r); }
inline Term operator/(const Term& l, const Term& r) { return make_bitvector_div(l, r); }
inline Term operator%(const Term& l, const Term& r) { return make_bitvector_mod(l, r); }
inline Term operator<<(const Term& l, const Term& r) { return make_bitvector_shl(l, r); }
inline Term operator>>(const Term& l, const Term& r) { return make_bitvector_shr(l, r); }

} // namespace cvc5

#endif // __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__
