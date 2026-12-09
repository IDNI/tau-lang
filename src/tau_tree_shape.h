// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_tree_shape.h
 * @brief The shape of a formula tree.
 *
 * The node code passes around for a formula or a term (its handle) is its
 * operator: `wff` and `bf` are grammar symbols and parse starts, never nodes
 * of a tree. The shape accessors of `tree<node>` (`is_wff`, `as_wff`,
 * `get_bare`, ...) and the functions of tau_tree_shape.tmpl.h read and build
 * it.
 */

#ifndef __IDNI__TAU__TAU_TREE_SHAPE_H__
#define __IDNI__TAU__TAU_TREE_SHAPE_H__

#include <cstddef>
#include <string>

#include "read_env.h"

namespace idni::tau_lang {

/// The count of the nodes interned for one node type (`tree::census`).
struct tree_census {
	size_t nodes = 0; ///< Interned nodes.
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_SHAPE_H__
