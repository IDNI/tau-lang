// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <vector>

namespace idni::tau_lang::api_detail {

// The input conflicts and the empty set does not. Ask about the retained
// indices followed by [end, n). Only a definite conflict permits deletion.
// An occurrence is identified by its position, even for repeated clauses.
template <typename Check>
std::vector<std::size_t> core_deletion(std::size_t n, bool batch, Check check) {
	std::vector<std::size_t> kept;
	if (!n) return kept;
	// A successful deletion of m replaces m singleton checks. Spend at
	// most those savings plus one initial binary search on failed batches.
	std::size_t credit = batch ? std::size_t(std::bit_width(n)) : 0;
	std::size_t first = 0, limit = n - 1, stride = limit;
	while (first < n) {
		// Dropping through limit would empty the set or repeat a
		// failed probe with this same prefix. Keep this occurrence
		// also when the singleton check gave no verdict.
		if (first == limit) {
			kept.push_back(first++);
			limit = n;
			stride = 1;
			continue;
		}
		const auto count = credit ? std::min(stride, limit - first) : 1;
		const auto answer = check(kept, first + count);
		if (!answer) {
			// Never infer anything from an undecided range. Retry it
			// one clause at a time. An undecided singleton stays.
			credit = 0;
			limit = count == 1 ? first : (kept.empty() ? n - 1 : n);
		} else if (*answer) {
			// Every intermediate superset conflicts too. The forward
			// singleton pass would discard this entire run.
			first += count;
			credit += count - 1;
			stride = count + std::min(count, limit - first);
		} else {
			limit = first + count - 1;
			if (count > 1) --credit;
			stride = count / 2;
		}
	}
	return kept;
}

} // namespace idni::tau_lang::api_detail
