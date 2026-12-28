// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file hoa_label.h
 * @brief The one reader of HOA edge labels, and the folds over what it reads.
 *
 * A label is a Boolean expression over AP indices:
 *
 *     label := disj | (nothing)
 *     disj  := conj ('|' conj)*
 *     conj  := atom ('&' atom)*
 *     atom  := 't' | 'f' | N | '!' atom | '(' disj ')'
 *
 * Blanks (space, tab) may stand between tokens, and an empty label is `t`.
 * Every consumer of a label (the strategy reader, the game reader, the ABA
 * oracle, minimisation and code generation) reads it here
 * and folds over the result, so a label means the same everywhere and a
 * malformed one is refused everywhere.
 */

#ifndef __IDNI__TAU__HOA_LABEL_H__
#define __IDNI__TAU__HOA_LABEL_H__

#include "global_limits.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang::hoa_label {

/** @brief The kind of a node of a label expression. */
enum class kind : uint8_t { tt, ff, ap, neg, conj, disj };

/** @brief One node of a label expression. */
struct node {
	kind k = kind::tt;
	size_t ap = 0;   // the AP index of an `ap` node
	size_t lhs = 0;  // the operand of `neg`, the left operand of `conj`/`disj`
	size_t rhs = 0;  // the right operand of `conj`/`disj`
};

/** @brief A label expression; operands precede their operator, the root is
 * the last node. */
struct expr {
	std::vector<node> nodes;
	const node& root() const { return nodes.back(); }
};

/** @brief The longest AP index read, in digits: an index that fits an int. */
inline constexpr size_t max_index_digits = 9;

namespace detail {

inline bool blank(char c) { return c == ' ' || c == '\t'; }
inline bool digit(char c) { return c >= '0' && c <= '9'; }

} // namespace detail

/**
 * @brief Read a label.
 *
 * Iterative (operator precedence), so a deeply nested label cannot exhaust
 * the stack.
 * @param text the label, without its brackets
 * @return the expression, or nullopt when @p text is not a label
 */
std::optional<expr> read(std::string_view text);

/** @brief One more than the largest AP index of @p e; 0 without an AP. */
size_t ap_bound(const expr& e);

/**
 * @brief Fold @p e bottom up.
 * @param f called once per node, operands first, as `f(node, done)`, where
 * `done[k]` is the value of node `k` (it may be moved from)
 * @return the value of the root
 */
template <typename R, typename F>
R fold(const expr& e, F&& f) {
	std::vector<R> done;
	done.reserve(e.nodes.size());
	for (const node& n : e.nodes) {
		R v = f(n, done);
		done.push_back(std::move(v));
	}
	return std::move(done.back());
}

/**
 * @brief The value of @p e under an assignment.
 * @param value_of the value of an AP index
 */
template <typename V>
bool eval(const expr& e, V&& value_of) {
	return fold<char>(e, [&](const node& n, std::vector<char>& v) -> char {
		switch (n.k) {
		case kind::tt:   return 1;
		case kind::ff:   return 0;
		case kind::ap:   return value_of(n.ap) ? 1 : 0;
		case kind::neg:  return !v[n.lhs];
		case kind::conj: return v[n.lhs] && v[n.rhs];
		case kind::disj: return v[n.lhs] || v[n.rhs];
		}
		return 0;
	}) != 0;
}

// ── Products ─────────────────────────────────────────────────────────────────

/** @brief A conjunction of literals: the sign of each AP index in it. The
 * empty cube is true. */
using cube = std::map<size_t, bool>;
/** @brief A question about a cube. */
using cube_test = std::function<bool(const cube&)>;

/**
 * @brief Calls @p whole on the cubes of @p e, whose disjunction is @p e, until
 * it answers false.
 *
 * The cubes come one at a time and in the order written, `(0|1)&2` as `0&2`
 * and `1&2`; no list of them is made (product_walk.h). A label printed as a
 * sum of products (as ltlsynt prints them) gives one cube per product. A
 * nested label may give more, and only the limits of the command bound them.
 * A cube with an AP of both signs is false and left out, so a false label has
 * no cube.
 * @param dead when given, asked with each literal that joins a cube: true
 * leaves out every cube that begins with these literals
 * @return false when @p whole ended the walk
 */
bool for_each_cube(const expr& e, const cube_test& whole,
	const cube_test& dead = {});

// ── Sum of products as printed ───────────────────────────────────────────────

/** @brief A literal as the label spells it: an AP index or a constant, with
 * its polarity. */
struct sop_lit {
	kind k;         // tt, ff or ap
	size_t ap = 0;
	bool pos = true;
	std::string str() const {
		return (pos ? "" : "!") + (k == kind::ap ? std::to_string(ap)
			: std::string(k == kind::tt ? "t" : "f"));
	}
};

/**
 * @brief The products of @p e as written, when @p e is a disjunction of
 * conjunctions of literals (`t`, `f`, an AP index, or one of them negated).
 * @return the products, or nullopt for any other shape
 */
std::optional<std::vector<std::vector<sop_lit>>> sum_of_products(
	const expr& e);

} // namespace idni::tau_lang::hoa_label

#endif // __IDNI__TAU__HOA_LABEL_H__
