// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <cstddef>
#include <map>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace idni::tau_lang {

size_t initial_blocks(std::vector<size_t>& block, auto key) {
	std::map<std::remove_cvref_t<decltype(key(size_t{}))>, size_t> ids;
	for (size_t i = 0; i < block.size(); ++i)
		block[i] = ids.try_emplace(key(i), ids.size()).first->second;
	return ids.size();
}

// Each signature includes the old class, so equal counts mean no split.
// Classes are numbered on first encounter, or named by that member itself.
template<class Ids>
size_t refine_blocks(std::vector<size_t>& block, size_t count,
	const auto& order, auto signature, bool compact = true, const bool& aborted = false)
{
	std::vector<size_t> next(block.size());
	for (;;) {
		Ids ids;
		for (size_t i : order)
			next[i] = ids.try_emplace(signature(i), compact ? ids.size() : i).first->second;
		if (aborted) return 0;
		block.swap(next);
		if (ids.size() == count) return count;
		count = ids.size();
	}
}

size_t refine_by_moves(std::vector<size_t>& block, size_t count,
	auto moves, bool compact = true, const bool& aborted = false)
{
	auto signature = [&](size_t i) { return std::pair{ block[i], moves(i) }; };
	return refine_blocks<std::map<decltype(signature(size_t{})), size_t>>(
		block, count, std::views::iota(size_t{}, block.size()), signature, compact, aborted);
}

} // namespace idni::tau_lang
