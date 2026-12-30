// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <numeric>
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

// refine_by_moves where @p targets gives the members whose classes the moves of one
// name. A member is asked again only after one of these got another name, and of the
// parts of a class the largest keeps its name. So a member gets a new name at most
// log2(n) times, and a chain of n members is told apart with at most n log2(n) further
// questions, where rounds over all members ask n * n.
size_t refine_by_targets(std::vector<size_t>& block, size_t count, auto moves,
	auto targets)
{
	const size_t n = block.size();
	std::vector<std::vector<size_t>> members(count), sources(n);
	std::vector<size_t> place(n), asked(n);
	std::iota(asked.begin(), asked.end(), size_t{});
	for (size_t i = 0; i < n; ++i) {
		for (size_t to : targets(i)) sources[to].push_back(i);
		place[i] = members[block[i]].size();
		members[block[i]].push_back(i);
	}
	while (!asked.empty()) {
		// Those not asked stay behind in their class: none of their moves changed.
		std::map<std::pair<size_t, std::remove_cvref_t<decltype(moves(size_t{}))>>,
			std::vector<size_t>> parts;
		for (size_t i : asked) {
			auto& left = members[block[i]];
			place[left.back()] = place[i];
			left[place[i]] = left.back();
			left.pop_back();
			auto& part = parts[{ block[i], moves(i) }];
			place[i] = part.size();
			part.push_back(i);
		}
		asked.clear();
		for (auto& [key, part] : parts) {
			auto& largest = members[key.first];
			if (part.size() > largest.size()) part.swap(largest);
			if (part.empty()) continue;
			for (size_t i : part) {
				block[i] = members.size();
				asked.insert(asked.end(), sources[i].begin(), sources[i].end());
			}
			members.push_back(std::move(part));
		}
		std::ranges::sort(asked);
		asked.erase(std::unique(asked.begin(), asked.end()), asked.end());
	}
	return initial_blocks(block, [&](size_t i) { return block[i]; });
}

} // namespace idni::tau_lang
