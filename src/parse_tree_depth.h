// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file parse_tree_depth.h
 * @brief The depth limit on a parse tree before it is shaped.
 *
 * The parser shapes a parse tree (get_shaped_tree2: trimming, inlining) with
 * one stack frame per level of the tree, and the depth of the tree is the
 * nesting the user writes: `!(!(...x = 0...))` 20000 deep, or an nlang
 * constant of nested nots, overflowed the process stack there, before Tau
 * read anything. shaped_tree_within_depth measures the depth of the
 * unshaped tree with a stack of its own and shapes only a tree whose depth
 * is within the limit; the caller refuses a deeper one.
 */

#ifndef __IDNI__TAU__PARSE_TREE_DEPTH_H__
#define __IDNI__TAU__PARSE_TREE_DEPTH_H__

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "parser.h"

namespace idni::tau_lang {

/**
 * @brief The most levels an unshaped parse tree may have.
 *
 * A level of nesting the user writes is a few levels of the tree: four for
 * `!(...)` in a formula, four for `(...) + x` in a term, two for
 * `not (...)` in an nlang constant, and in a TLSF formula one per
 * precedence level a `!(...)` passes through. The limit keeps the parser's
 * shaping and the steps after it within the stack: a 2000-deep chain of sums
 * (8000 levels) is read, as before. It is below the depth at which the
 * shaping overflows a stack of 8 MiB, with a margin, so some input that was
 * read before is refused: in a Devel build, 2501 to about 3500 nested `!(`
 * in a formula were read before and are refused now.
 */
inline constexpr size_t parse_tree_max_depth = 10000;

/**
 * @brief A node of the tree at @p root that a path reaches at its
 * @p max_depth + 1st node, or nullptr when no path of the tree has more
 * than @p max_depth nodes.
 *
 * Walks with a stack of its own, so a tree of any depth is measured. A node
 * shared by several parents is walked again only when it is reached deeper.
 * The node found lies inside a nesting deeper than @p max_depth, so its
 * position in the text says where the input is nested too deeply.
 * @tparam Parser The generated parser whose tree @p root is.
 */
template <typename Parser>
tref parse_tree_node_beyond_depth(tref root, size_t max_depth) {
	if (!root) return nullptr;
	std::vector<std::pair<tref, size_t>> todo{ { root, 1 } };
	std::unordered_map<tref, size_t> deepest;
	while (!todo.empty()) {
		const auto [n, d] = todo.back();
		todo.pop_back();
		if (d > max_depth) return n;
		auto [it, added] = deepest.try_emplace(n, d);
		if (!added) {
			if (it->second >= d) continue;
			it->second = d;
		}
		for (tref c : Parser::tree::get(n).children())
			todo.emplace_back(c, d + 1);
	}
	return nullptr;
}

/**
 * @brief `true` when a path of the tree at @p root has more than
 * @p max_depth nodes.
 * @tparam Parser The generated parser whose tree @p root is.
 */
template <typename Parser>
bool parse_tree_deeper_than(tref root, size_t max_depth) {
	return parse_tree_node_beyond_depth<Parser>(root, max_depth) != nullptr;
}

/// The refusal of a parse tree deeper than @p max_depth.
inline std::string parse_tree_too_deep_message(
	size_t max_depth = parse_tree_max_depth)
{
	return "the input is too deep to be read: its parse tree has more "
		"than " + std::to_string(max_depth) + " levels (nesting, and "
		"long runs such as a comment, a string or a chain of one "
		"operator, count toward the limit)";
}

/**
 * @brief The shaped tree of the found parse @p parsed, the tree
 * get_shaped_tree2() gives, or nullopt when the unshaped tree is deeper than
 * @p max_depth and is not shaped.
 * @tparam Parser The generated parser of @p parsed.
 */
template <typename Parser>
std::optional<tref> shaped_tree_within_depth(typename Parser::result& parsed,
	size_t max_depth = parse_tree_max_depth)
{
	tref raw = parsed.get_bintree();
	if (parse_tree_deeper_than<Parser>(raw, max_depth)) return std::nullopt;
	return parsed.get_shaped_tree2(raw);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PARSE_TREE_DEPTH_H__
