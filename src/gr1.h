// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file gr1.h
 * @brief GR(1) games over the data, decided with tau's own fixpoints.
 *
 * The engine iterates backward steps over windows of the streams (see
 * `controllable_pre` in satisfiability.tmpl.h), each in one of three
 * quantifier modes.
 */

#ifndef __IDNI__TAU__GR1_H__
#define __IDNI__TAU__GR1_H__

#include <cstdint>

namespace idni::tau_lang {

/**
 * @brief Who moves in a backward step, and how the next step's streams are
 * quantified.
 */
enum class pre_mode : uint8_t {
	system,        ///< all next inputs, then some next outputs
	environment,   ///< some next inputs, then all next outputs
	single_player  ///< some next inputs and outputs
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__GR1_H__
