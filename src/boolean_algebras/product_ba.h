/**
 * @file product_ba.h
 * @brief Product Boolean algebra over a pack of BA types.
 *
 * `product_ba<BAS...>` stores one element of each BA in a `std::tuple` and
 * applies operators component-wise.  Used to combine multiple independent
 * Boolean algebras into a single algebraic structure.
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__PRODUCT_BA_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__PRODUCT_BA_H__

#include <cstddef>
#include <tuple>
#include <utility>

namespace idni::tau_lang {

/**
 * @brief Component-wise product of multiple Boolean algebras.
 *
 * Holds one element per BA type in `BAS...` and applies operators
 * (AND, OR, XOR, NOT) component-wise across the tuple. Components are taken
 * by position, so a product may repeat a BA.
 *
 * @tparam BAS Pack of Boolean algebra types.
 */
template <typename...BAS>
struct product_ba: std::tuple<BAS...> {

	/** @brief Default-construct all components. */
	product_ba(): std::tuple<BAS...>() {}
	/** @brief Construct from @p bas, one value per BA type, in pack order. */
	product_ba(BAS... bas): std::tuple<BAS...>(bas...) {}

	/** @brief Three-way comparison (defaulted, compares tuple members lexicographically). */
	auto operator<=>(const product_ba<BAS...>& that) const = default;

	/** @brief Component-wise bitwise NOT. */
	product_ba<BAS...> operator~() const {
		return map([](auto a, auto) { return ~a; }, *this, *this);
	}

	/** @brief Component-wise bitwise AND with @p that. */
	product_ba<BAS...> operator&(const product_ba<BAS...>& that) const {
		return map([](auto a, auto b) { return a & b; }, *this, that);
	}

	/** @brief Component-wise bitwise OR with @p that. */
	product_ba<BAS...> operator|(const product_ba<BAS...>& that) const {
		return map([](auto a, auto b) { return a | b; }, *this, that);
	}

	/** @brief Component-wise bitwise XOR with @p that. */
	product_ba<BAS...> operator^(const product_ba<BAS...>& that) const {
		return map([](auto a, auto b) { return a ^ b; }, *this, that);
	}

private:
	// The product of op applied to the components of x and y at each
	// position. The operands are copies, as a BA's operators need not be
	// const.
	template <typename Op>
	static product_ba<BAS...> map(Op op, const product_ba<BAS...>& x,
		const product_ba<BAS...>& y)
	{
		return [&]<std::size_t... Is>(std::index_sequence<Is...>) {
			return product_ba<BAS...>(op(std::get<Is>(x), std::get<Is>(y))...);
		}(std::index_sequence_for<BAS...>{});
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__PRODUCT_BA_H__
