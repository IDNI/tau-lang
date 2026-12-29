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
 * What a part hangs on is a set of choices and no single number. The second
 * side of a choice stands in for every product its first side cannot give,
 * so it hangs on all the choices that spoilt the first side. One number
 * would have to name the last choice of all, which goes back one choice at a
 * time, or an earlier one, which passes over products.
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

#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/// What a part of the expression is to the product that is being read.
enum class product_step {
	taken,   ///< true, or a literal the product now holds
	refused, ///< false, or a literal that contradicts the product
	both,    ///< an "and" of two parts
	either   ///< an "or" of two parts
};

/// A set of open choices, by their numbers from 0 on. The words from the one
/// of its first member to the one of its last are kept: one word, without an
/// allocation, while the members are close together, and as many as it takes
/// otherwise.
class choice_set {
public:
	/// The first @p n choices.
	static choice_set first(size_t n) {
		choice_set s;
		for (size_t w = 0; w < n / 64; ++w) s.at(w) = ~uint64_t{ 0 };
		if (n % 64) s.at(n / 64) = (uint64_t{ 1 } << n % 64) - 1;
		return s;
	}
	bool empty() const { return !word; }
	/// The largest member. The set is not empty.
	size_t last() const {
		return (from + more.size()) * 64 + static_cast<size_t>(
			std::bit_width(more.empty() ? word : more.back())) - 1;
	}
	void insert(size_t c) { at(c / 64) |= uint64_t{ 1 } << c % 64; }
	/// Takes the largest member out. The set is not empty.
	void drop_last() {
		uint64_t& w = more.empty() ? word : more.back();
		w ^= std::bit_floor(w);
		while (!more.empty() && !more.back()) more.pop_back();
	}
	choice_set& operator|=(const choice_set& o) {
		if (o.empty()) return *this;
		at(o.from) |= o.word;
		for (size_t i = o.more.size(); i-- > 0;)
			at(o.from + 1 + i) |= o.more[i];
		return *this;
	}
private:
	/// `word` is the word number `from` and is 0 only in the empty set,
	/// `more` the ones after it, whose last is not 0.
	size_t from = 0;
	uint64_t word = 0;
	std::vector<uint64_t> more;

	/// The word number @p w, for a caller that puts a member into it.
	uint64_t& at(size_t w) {
		if (empty()) from = w;
		if (w < from) {
			more.insert(more.begin(), from - w, 0);
			more[from - w - 1] = std::exchange(word, 0);
			from = w;
		} else if (w > from + more.size()) more.resize(w - from);
		return w == from ? word : more[w - from - 1];
	}
};

/**
 * @brief Walks the products of the expression @p root.
 *
 * @p product reads the expression and holds the literals of one product:
 * - `product_step read(const Part& part, choice_set& by, Part& first, Part&
 *   second)` says what @p part is, with its operands in `first` and
 *   `second`. @p by comes in as the choices that brought @p part into the
 *   product, which a literal is held with. A refusal adds to it the choices
 *   of the held literals that @p part contradicts: no product the caller
 *   looks for may hold these together with @p part, whatever is read later.
 *   Any other step leaves it as it is.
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
	struct unread { Part part; choice_set by; size_t next; };
	struct choice { Part second; choice_set by; size_t next, length, size; };
	std::vector<unread> parts;
	parts.push_back({ root, {}, none });
	std::vector<choice> choices;
	for (size_t at = 0;;) {
		poll_limits();
		choice_set by;
		if (at == none) {
			if (!product.whole()) return false;
			// the next product differs in the last open choice
			by = choice_set::first(choices.size());
		} else {
			unread now = parts[at];
			Part first = now.part, second = now.part;
			const product_step step
				= product.read(now.part, now.by, first, second);
			if (step == product_step::taken) {
				at = now.next;
				continue;
			}
			if (step != product_step::refused) {
				if (step == product_step::either) {
					choices.push_back({ second, now.by, now.next,
						parts.size(), product.size() });
					now.by.insert(choices.size() - 1);
				} else {
					parts.push_back({ second, now.by, now.next });
					now.next = parts.size() - 1;
				}
				at = parts.size();
				parts.push_back({ first, std::move(now.by), now.next });
				continue;
			}
			by = std::move(now.by);
		}
		// Only another side of a choice in `by` can mend the refusal.
		if (by.empty()) return true;
		const auto turned = choices.begin()
			+ static_cast<std::ptrdiff_t>(by.last());
		const choice last = std::move(*turned);
		choices.erase(turned, choices.end());
		product.keep(last.size);
		parts.erase(parts.begin()
			+ static_cast<std::ptrdiff_t>(last.length), parts.end());
		// The second side is there by the "or", and in place of the first
		// by the other choices that end the first.
		by.drop_last();
		by |= last.by;
		at = parts.size();
		parts.push_back({ last.second, std::move(by), last.next });
	}
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PRODUCT_WALK_H__
