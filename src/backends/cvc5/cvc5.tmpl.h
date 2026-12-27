// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__
#define __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__

#include "backends/cvc5/cvc5.h" // Only for IDE resolution, not really needed.

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "cvc5"

namespace cvc5 {

using namespace idni::tau_lang;

// Boolean-algebra operators over cvc5::Term, declared in cvc5.h. Each one
// delegates to the matching make_bitvector_* builder (cvc5_builders.tmpl.h);
// see the kind mapping in cvc5.h. Note the unsigned/logical choices there:
// `/` UDIV, `%` UREM, `>>` LSHR.
//
// The four Boolean operators fold BA constants, and every reader of a bv
// constant expects a bit-vector value, so they return the normalised value.

Term operator|(const Term& lhs, const Term& rhs) {
	return normalize_bv(make_bitvector_or(lhs, rhs));
}

Term operator&(const Term& lhs, const Term& rhs) {
	return normalize_bv(make_bitvector_and(lhs, rhs));
}

Term operator^(const Term& lhs, const Term& rhs) {
	return normalize_bv(make_bitvector_xor(lhs, rhs));
}

Term operator~(const Term& operand) {
	return normalize_bv(make_bitvector_not(operand));
}

Term operator+(const Term& lhs, const Term& rhs) {
	return make_bitvector_add(lhs, rhs);
}

Term operator-(const Term& lhs, const Term& rhs) {
	return make_bitvector_sub(lhs, rhs);
}

Term operator*(const Term& lhs, const Term& rhs) {
	return make_bitvector_mul(lhs, rhs);
}

Term operator/(const Term& lhs, const Term& rhs) {
	return make_bitvector_div(lhs, rhs);
}

Term operator%(const Term& lhs, const Term& rhs) {
	return make_bitvector_mod(lhs, rhs);
}

Term operator<<(const Term& lhs, const Term& rhs) {
	return make_bitvector_shl(lhs, rhs);
}

Term operator>>(const Term& lhs, const Term& rhs) {
	return make_bitvector_shr(lhs, rhs);
}

} // namespace cvc5

#endif // __IDNI__TAU__BACKENDS__CVC5__CVC5_TMPL_H__
