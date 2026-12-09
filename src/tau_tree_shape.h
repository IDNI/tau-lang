// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_tree_shape.h
 * @brief The two shapes of a formula tree and the switch between them.
 *
 * A formula or a term is held either under a `wff` or a `bf` node, which is
 * then the node code passes around (its handle) and has the operator as its
 * only child, or as the operator node itself. `tree_wrappers()` says which.
 * The shape accessors of `tree<node>` (`is_wff`, `op`, `as_wff`, ...) and the
 * functions of tau_tree_shape.tmpl.h read and build both shapes.
 */

#ifndef __IDNI__TAU__TAU_TREE_SHAPE_H__
#define __IDNI__TAU__TAU_TREE_SHAPE_H__

#include <cstddef>
#include <string>

#include "read_env.h"

/// Whether a build keeps the `wff` and `bf` nodes when the environment does
/// not say (see tree_wrappers()).
#ifndef TAU_TREE_WRAPPERS
#define TAU_TREE_WRAPPERS 1
#endif

namespace idni::tau_lang {

/**
 * @brief Whether a formula tree holds a `wff` or `bf` node above each of its
 * operators.
 *
 * The environment variable `TAU_TREE_WRAPPERS` decides, `0` meaning no and
 * any other value yes; when it is unset, `TAU_TREE_WRAPPERS` of the build.
 * Read once, at the first call: the shape cannot change once a tree exists.
 */
inline bool tree_wrappers() {
	static const bool on = [] {
		auto e = read_env("TAU_TREE_WRAPPERS");
		if (!e.has_value()) note_pending_failure(std::move(e));
		else if (e.value()) return *e.value() != "0";
		return TAU_TREE_WRAPPERS != 0;
	}();
	return on;
}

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
