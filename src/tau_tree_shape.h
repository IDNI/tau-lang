// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_tree_shape.h
 * @brief The shape of a formula tree: the counts of its wrapper nodes.
 */

#ifndef __IDNI__TAU__TAU_TREE_SHAPE_H__
#define __IDNI__TAU__TAU_TREE_SHAPE_H__

#include <cstddef>

namespace idni::tau_lang {

/**
 * @brief Counts of the nodes interned for one node type (`tree::census`).
 *
 * `under_wrapper` is the number of distinct nodes that are the first child
 * of a `wff` or a `bf` node.
 */
struct tree_census {
	size_t nodes = 0;         ///< Interned nodes.
	size_t wff = 0;           ///< Interned `wff` nodes.
	size_t bf = 0;            ///< Interned `bf` nodes.
	size_t under_wrapper = 0; ///< Distinct first children of a `wff` or a `bf` node.
	/// Interned `wff` and `bf` nodes.
	size_t wrappers() const { return wff + bf; }
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_SHAPE_H__
