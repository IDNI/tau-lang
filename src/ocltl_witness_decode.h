// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ocltl_witness_decode.h
 * @brief Runtime counterpart of ocltl_phi_delta_direct: decodes the new
 * coordinate's target mask from atoms that directly constrain it.
 */

#ifndef __IDNI__TAU__OCLTL_WITNESS_DECODE_H__
#define __IDNI__TAU__OCLTL_WITNESS_DECODE_H__

#include <cstddef>
#include <vector>

#include "ocltl_types.h"

namespace idni::tau_lang {

/// Sentinel `coord` value: the atom's other side is the algebra's own
/// constant (see `const_is_one`), not one of `a`'s coordinates.
inline constexpr size_t ocltl_target_none = static_cast<size_t>(-1);

/// One structured atom directly constraining the new coordinate b: either
/// "b == a[coord]" or "b == the algebra's unit/zero", each with the polarity
/// the edge's D-pattern requires (asserted == the atom must hold).
struct ocltl_target_atom {
	/// Index into `a`, or ocltl_target_none for a constant side.
	size_t coord = ocltl_target_none;
	/// The constant is the unit (true) or zero (false).
	bool const_is_one = false; // meaningful only when coord == ocltl_target_none
	/// `true` for "b == ...", `false` for "b != ...".
	bool asserted = true;
};

/**
 * @brief Builds the (k+1)-bit-wide Prop-4 target mask ocltl_witness_wide
 * expects.
 *
 * "b == value" atoms force full inclusion/exclusion of value's minterms;
 * "!=" atoms stay unconstrained here: the splitter makes b differ, and
 * ocltl_decode_witness checks them on the value.
 * @param k Arity of the committed tuple.
 * @param atoms Atoms constraining the new coordinate.
 * @return A 2^(k+1)-length mask, a minterm no atom forces left split; an
 * error when two asserted atoms disagree on a minterm (the D-pattern has
 * no value for this tuple).
 */
inline result<ocltl_type_mask_wide> ocltl_build_target_mask(size_t k,
	const std::vector<ocltl_target_atom>& atoms)
{
	result<ocltl_type_mask_wide> r;
	size_t n = ocltl_wide_minterm_count(k);
	ocltl_type_mask_wide tau(2 * n, false);
	for (size_t A = 0; A < n; ++A) {
		bool force_in = false, force_out = false;
		for (const auto& c : atoms) {
			if (!c.asserted) continue;
			bool in_minterm = c.coord == ocltl_target_none
				? c.const_is_one : (((A >> c.coord) & 1) != 0);
			if (in_minterm) force_in = true; else force_out = true;
		}
		if (force_in && force_out)
			return r.with_error(code::invalid_argument, "two asserted "
				"atoms disagree on a minterm: the D-pattern has no value "
				"for this tuple");
		if (force_in) tau[A] = true;
		else if (force_out) tau[n + A] = true;
	}
	return r.with_value(std::move(tau));
}

/**
 * @brief Decodes the new coordinate b via Prop. 4 / ocltl_witness_wide from
 * the concrete, already-committed tuple @p a and the atoms that constrain b
 * directly.
 * @param a The committed tuple.
 * @param atoms Atoms constraining b (see ocltl_build_target_mask).
 * @param st Splitter used where a minterm is left split.
 * @return The value of b; an error when two asserted atoms disagree, when
 * a "!=" atom does not hold of the value, or the error of a failed BA
 * decision.
 */
template <typename BA, typename Node>
requires ocltl_atomless_ba<BA, Node>
result<BA> ocltl_decode_witness(const std::vector<BA>& a,
	const std::vector<ocltl_target_atom>& atoms,
	splitter_type st = splitter_type::upper);

} // namespace idni::tau_lang

#include "ocltl_witness_decode.tmpl.h"

#endif // __IDNI__TAU__OCLTL_WITNESS_DECODE_H__
