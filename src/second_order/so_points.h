// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__

#include <bit>
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace idni::tau_lang::second_order {

/// The points of a table, first argument changing fastest. Only the index
/// into a table actually written out needs to fit in a machine word.
struct point {
	explicit point(size_t n) : bits(n) {}
	std::vector<bool> bits;
	size_t index = 0;
	bool more = true;

	size_t tail(size_t n) const {
		return n < static_cast<size_t>(std::bit_width(index)) ? index >> n : 0;
	}
	explicit operator bool() const { return more; }
	void operator++() {
		++index;
		for (size_t i = 0; i < bits.size(); ++i) {
			bits[i] = !bits[i];
			if (bits[i]) return;
		}
		more = false;
	}
};

/// Read a Boolean function at args by its values at the corners. An argument already at
/// 0 or 1 reaches only one half of the table, and so does one that is the @p same as one
/// read before it: at every corner the two are one bit.
template <typename Terms, typename Bit, typename Join, typename Value,
	typename Same = std::equal_to<>>
auto at_corners(const Terms& args, Bit bit, Join join, Value value, Same same = {}) {
	std::vector<bool> bits(args.size());
	auto read = [&](auto& self, size_t i) -> typename Terms::value_type {
		if (!i) return value(bits);
		const auto x = args[--i];
		std::optional<bool> known = bit(x);
		for (size_t j = i + 1; !known && j < args.size(); ++j)
			if (same(args[j], x)) known = static_cast<bool>(bits[j]);
		if (known) {
			bits[i] = *known;
			return self(self, i);
		}
		bits[i] = false;
		const auto lo = self(self, i);
		bits[i] = true;
		const auto hi = self(self, i);
		return join(x, lo, hi);
	};
	return read(read, args.size());
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__
