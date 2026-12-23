// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ltl_strategy_minimize.h
 * @brief The minimisation of a strategy automaton by bisimulation.
 *
 * Two states are merged when, for every valuation of the propositions, the
 * classes they can move to are the same. The quotient plays exactly the
 * labelled runs of the automaton, so it is a strategy for every formula
 * the automaton is a strategy for.
 *
 * The refinement polls the limits of the command (global_limits.h), so the
 * time and memory limits end it however many rounds it needs.
 *
 * Include ltl_aba_result.h before this file.
 */

#ifndef __IDNI__TAU__LTL_STRATEGY_MINIMIZE_H__
#define __IDNI__TAU__LTL_STRATEGY_MINIMIZE_H__

#include "hoa_label.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace idni::tau_lang {

namespace strategy_minimize_detail {

/// Up to this many propositions a guard is compared by its truth table,
/// above it by its text.
inline constexpr size_t truth_table_max_aps = 16;

/// The truth table of a guard over n propositions: bit v holds the value at
/// the valuation whose bit i is proposition i.
using table = std::vector<uint64_t>;

/// A hash of a vector of words, for the tables and the signatures.
template<class W> struct words_hash {
	size_t operator()(const std::vector<W>& v) const {
		uint64_t h = 1469598103934665603ull;
		for (W w : v) h = (h ^ static_cast<uint64_t>(w))
			* 1099511628211ull, h ^= h >> 29;
		return static_cast<size_t>(h);
	}
};

inline size_t table_words(size_t n) {
	return n >= 6 ? (size_t{ 1 } << (n - 6)) : 1;
}

inline uint64_t last_word_mask(size_t n) {
	return n >= 6 ? ~uint64_t{ 0 } : ((uint64_t{ 1 } << (1u << n)) - 1);
}

inline table constant_table(size_t n, bool v) {
	table t(table_words(n), v ? ~uint64_t{ 0 } : 0);
	t.back() &= last_word_mask(n);
	return t;
}

table variable_table(size_t n, size_t k);

/// The truth table of a HOA label over @p n propositions; nullopt when the
/// text is not a label or names a proposition the automaton does not have.
std::optional<table> guard_table(const std::string& text, size_t n);

/// Whether no valuation satisfies the guard of truth table @p t.
inline bool never(const table& t) {
	for (uint64_t w : t) if (w) return false;
	return true;
}

/// Whether the guard text is the constant false: past the cap of
/// truth_table_max_aps only this case is read, as any other text is kept.
inline bool never(const std::string& text) {
	auto e = hoa_label::read(text);
	return e && e->nodes.size() == 1
		&& e->nodes[0].k == hoa_label::kind::ff;
}

} // namespace strategy_minimize_detail

/**
 * @brief The quotient of a strategy automaton by its coarsest bisimulation.
 *
 * Only the states reachable from the initial one are kept, and the initial
 * state becomes state 0. An edge whose guard is false is never taken, so it
 * is dropped. With at most 16 propositions two guards are equal when their
 * truth tables are; above that, when their texts are, which can only keep
 * more states. An automaton with acceptance marks, or a guard the
 * reader does not know, is returned unchanged.
 * @param aut the strategy automaton
 * @return the minimised automaton
 */
hoa_automaton minimize_strategy(const hoa_automaton& aut);

/**
 * @brief The HOA text of @p aut, with the header lines of @p original.
 *
 * The `States:` and `Start:` lines are rewritten; every other header line
 * (the propositions, the controllable ones, the acceptance) is kept.
 * @param aut the automaton, over the propositions of @p original
 * @param original the HOA text @p aut was read from
 * @return the HOA text, or nullopt when @p original has no `--BODY--`
 */
std::optional<std::string> hoa_text_of(const hoa_automaton& aut,
	const std::string& original);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_STRATEGY_MINIMIZE_H__
