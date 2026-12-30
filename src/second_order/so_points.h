// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__

#include <bit>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace idni::tau_lang::second_order {

// On each join of a stream lookup with open address bits.
// A join written by the user reads both operands even if it happens
// to have the same terms as the expansion of a table.
inline constexpr size_t stream_choice = 1;

inline size_t high_bits(size_t value, size_t count) {
	return count < static_cast<size_t>(std::bit_width(value)) ? value >> count : 0;
}

/// The points of a table, first argument changing fastest. Only the index
/// into a table actually written out needs to fit in a machine word.
struct point {
	explicit point(size_t n) : bits(n) {}
	std::vector<bool> bits;
	size_t index = 0;
	bool more = true;

	size_t tail(size_t n) const { return high_bits(index, n); }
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

/// Read a Boolean function at args by its values at the corners. An
/// argument already at 0 or 1 reaches only one half of the table. At
/// each point of the algebra equal arguments choose the same bit.
template <typename Terms, typename Bit, typename Join, typename Value,
	typename Key = std::identity, typename Stop = std::nullptr_t>
auto at_corners(const Terms& args, Bit bit, Join join, Value value,
	Key key = {}, Stop stop = nullptr)
{
	std::vector<bool> bits(args.size());
	std::unordered_map<typename Terms::value_type, size_t> index;
	std::vector<size_t> first, next(args.size(), args.size());
	for (size_t i = args.size(); i-- > 0; ) {
		if (auto b = bit(args[i]); b.has_value()) {
			bits[i] = *b;
			continue;
		}
		const auto [it, fresh] = index.try_emplace(key(args[i]), i);
		if (fresh) first.push_back(i);
		else next[it->second] = i, it->second = i;
	}
	auto read = [&](auto& self, size_t i) -> typename Terms::value_type {
		if constexpr (!std::is_same_v<Stop, std::nullptr_t>)
			if (auto r = stop(first.size())) return *r;
		if (i == first.size()) return value(bits);
		for (size_t j = first[i]; j < args.size(); j = next[j]) bits[j] = false;
		const auto lo = self(self, i + 1);
		for (size_t j = first[i]; j < args.size(); j = next[j]) bits[j] = true;
		const auto hi = self(self, i + 1);
		return join(args[first[i]], lo, hi);
	};
	return read(read, 0);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_POINTS_H__
