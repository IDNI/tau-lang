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
#include <iterator>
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

// ── DNF (sum of products) ────────────────────────────────────────────────────

/** @brief One literal of a cube: AP index and polarity. */
struct lit { size_t ap; bool pos; };
/** @brief A conjunction of literals; the empty cube is true. A DNF is a
 * vector of cubes, and the empty vector is false. */
using cube = std::vector<lit>;
using dnf = std::vector<cube>;

namespace detail {

/// Sort a cube by AP and drop duplicates; false when an AP occurs with both
/// polarities (the cube is unsatisfiable).
bool normalise_cube(cube& c);

// The product of two DNFs. Each pair of cubes polls the limits of the
// command: the product of products grows with the number of factors, and
// only the user's time and memory limits bound it.
dnf dnf_and(const dnf& a, const dnf& b);

inline dnf dnf_or(dnf a, dnf&& b) {
	a.insert(a.end(), std::make_move_iterator(b.begin()),
		std::make_move_iterator(b.end()));
	return a;
}

// Give back the storage of a value that its only reader has consumed.
inline void release(dnf& d) { dnf().swap(d); }

// ¬(c1 ∨ … ∨ cn) = ∧_i (∨_l ¬l)
dnf dnf_not(const dnf& a);

} // namespace detail

/**
 * @brief The DNF cubes of @p e, all of them.
 *
 * No count of cubes ends the expansion: a partial reading would widen the
 * label, and a refused one would leave the game or the program without
 * the edge. A label printed as a sum of products (as ltlsynt prints them)
 * gives one cube per product; a nested label may give more, and only the
 * time and memory limits of the command bound them.
 * @return the cubes; none when @p e is false
 */
dnf to_dnf(const expr& e);

/**
 * @brief The DNF cubes of the label @p text, all of them (see the overload
 * on an expression).
 * @return the cubes, or nullopt when @p text is not a label
 */
inline std::optional<dnf> to_dnf(std::string_view text) {
	auto e = read(text);
	if (!e) return std::nullopt;
	return to_dnf(*e);
}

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
