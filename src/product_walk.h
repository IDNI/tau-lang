// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file product_walk.h
 * @brief The walk over the products of an expression built with "and" and "or".
 *
 * Multiplied out, `(a|b) & (c|d) & ...` of n factors is a list of 2^n
 * products. A question about the products seldom needs the list: it looks
 * for the first product with some property, or reads one after the other.
 * The walk holds one product at a time, in the order in which multiplying
 * out would list them. A product is given up at the first literal that
 * contradicts it, and with it every other product that holds the same two
 * parts: the walk goes back to the last choice the contradiction hangs on.
 *
 * The products are those of the text, not the disjoint paths of a diagram:
 * `a|b` gives `a` and `b`, not `a` and `!a&b`. The rows of a compiled
 * program and the part a half-space element is split at come out of them,
 * and disjoint paths would give others.
 *
 * All products can still be as many as the clauses of a DNF. A caller that
 * needs each of them pays for each, in time and not in memory.
 */

#ifndef __IDNI__TAU__PRODUCT_WALK_H__
#define __IDNI__TAU__PRODUCT_WALK_H__

#include "global_limits.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace idni::tau_lang {

/// What a part of the expression is to the product that is being read.
enum class product_step {
	taken,   ///< true, or a literal the product now holds
	refused, ///< false, or a literal that contradicts the product
	both,    ///< an "and" of two parts
	either   ///< an "or" of two parts
};

/**
 * @brief Walks the products of the expression @p root.
 *
 * @p product reads the expression and holds the literals of one product:
 * - `product_step read(const Part& part, size_t& by, Part& first, Part&
 *   second)` says what @p part is, with its operands in `first` and
 *   `second`. @p by comes in as the number of choices, counted from the
 *   first one, that brought @p part into the product. A refusal leaves in it
 *   the number of choices it hangs on: the larger of that number and the one
 *   of the literal it contradicts, or SIZE_MAX when that is not known.
 * - `size_t size()` is the number of literals held.
 * - `void keep(size_t n)` drops all literals but the first @p n.
 * - `bool whole()` is called on each product that is read to its end. False
 *   ends the walk.
 * @return false when `whole()` ended the walk
 */
template <typename Part, typename Product>
bool for_each_product(const Part& root, Product& product) {
	// The parts still to be read are a list. The two sides of a choice share
	// what comes after them.
	constexpr size_t none = SIZE_MAX;
	struct unread { Part part; size_t by, next; };
	struct choice { Part second; size_t next, length, size; };
	std::vector<unread> parts{ { root, 0, none } };
	std::vector<choice> choices;
	for (size_t at = 0;;) {
		poll_limits();
		size_t by = none;
		if (at == none) {
			if (!product.whole()) return false;
		} else {
			const unread now = parts[at];
			Part first = now.part, second = now.part;
			by = now.by;
			const product_step step
				= product.read(now.part, by, first, second);
			if (step == product_step::taken) {
				at = now.next;
				continue;
			}
			if (step != product_step::refused) {
				size_t next = now.next, chosen = now.by;
				if (step == product_step::either) {
					choices.push_back({ second, next, parts.size(),
						product.size() });
					chosen = choices.size();
				} else {
					parts.push_back({ second, now.by, next });
					next = parts.size() - 1;
				}
				at = parts.size();
				parts.push_back({ first, chosen, next });
				continue;
			}
		}
		// The choices after the ones the refusal hangs on cannot mend it.
		while (choices.size() > by) choices.pop_back();
		if (choices.empty()) return true;
		const choice last = choices.back();
		choices.pop_back();
		product.keep(last.size);
		parts.erase(parts.begin()
			+ static_cast<std::ptrdiff_t>(last.length), parts.end());
		at = parts.size();
		parts.push_back({ last.second, choices.size(), last.next });
	}
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PRODUCT_WALK_H__
