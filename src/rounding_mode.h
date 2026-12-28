// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file rounding_mode.h
 * @brief The rounding mode of the directive `rounding even|away|up|down|zero`.
 *
 * A floating-point operation whose exact result is no value of its type
 * rounds it in the mode in force where the operation is written. The mode is
 * read when the operation is typed and is part of its node from then on
 * (floating_point/float_calls.h): a typed tree depends on no mode.
 */

#ifndef __IDNI__TAU__ROUNDING_MODE_H__
#define __IDNI__TAU__ROUNDING_MODE_H__

#include "floating_point/float_core.h"
#include "overflow_mode.h"
#include "scoped_value.h"

namespace idni::tau_lang {

/// The mode in force for what is typed next. Set as arith_overflow_off is
/// (overflow_mode.h): by a REPL session from its own state before it reads a
/// line, by type inference for the part it types. NOT thread-safe, as the
/// other modes.
inline float_core::rounding rounding_mode = float_core::rounding::even;

/// Sets the mode for its lifetime and restores the previous one after.
struct rounding_mode_scope : scoped_value<float_core::rounding> {
	explicit rounding_mode_scope(float_core::rounding m)
		: scoped_value(rounding_mode, m) {}
};

/// How the mode @p m is written after `rounding`.
inline const char* rounding_mode_name(float_core::rounding m) {
	switch (m) {
	case float_core::rounding::away: return "away";
	case float_core::rounding::up: return "up";
	case float_core::rounding::down: return "down";
	case float_core::rounding::zero: return "zero";
	default: return "even";
	}
}

/// The modes that arithmetic is typed in, by default those in force.
struct arithmetic_modes {
	bool overflow_off = arith_overflow_off;
	float_core::rounding rounding = rounding_mode;
	bool operator==(const arithmetic_modes&) const = default;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ROUNDING_MODE_H__
