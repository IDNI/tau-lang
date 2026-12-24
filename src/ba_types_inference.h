// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ba_types_inference.h
 * @brief BA type inference for Tau formula trees.
 *
 * Provides `infer_ba_types` which propagates and unifies Boolean-algebra
 * type ids throughout a formula tree, using `type_scoped_resolver` internally.
 */

#ifndef __IDNI__TAU__RESOLVER_H__
#define __IDNI__TAU__RESOLVER_H__

#include <map>
#include <memory>
#include <tuple>
#include <vector>
#include <ranges>
#include <limits.h>

#include "tau_tree.h"
#include "union_find.h"
#include "ba_types.h"
#include "overflow_mode.h"
#include "rounding_mode.h"
#include "floating_point/float_calls.h"
#include "engine_streams.h"

namespace idni::tau_lang {

/**
 * @brief Options controlling type inference behaviour.
 */
struct type_inference_options {
	bool use_defaults = true; ///< Assign unresolved nodes to the default type if `true`.
	/// The default type id; the pack's default type (`default_type_id`) when empty.
	std::optional<size_t> default_type = std::nullopt;
	/// Receives the error of an arithmetic operator over a type without
	/// arithmetic operations; the error is logged when null.
	report* diagnostics = nullptr;
	/// The comparisons of a tree over finite traces, or with a starred read, and
	/// the operators in them that can fold, are left as typed, for the caller to
	/// decide the comparisons where they read a step that does not exist, and to
	/// lower them (shift_forward_references).
	bool comparisons_wait = false;
	/// Receives the tree as it is left over finite traces, over infinite ones
	/// too: a formula kept to be read again under either semantics.
	tref* as_typed = nullptr;
	/// Keep the typed bodies of values in source order for solve's coordinates.
	bool keep_value_syntax = false;
	/// Internal: a part of a line or of a specification, of which only the
	/// operators that read a mode in force are lowered; the whole is
	/// afterwards. Set by infer_ba_types, not by its callers.
	bool in_parts = false;
	/// Internal: the state of the `overflow off` typing of the part being
	/// typed (overflow_off_state in ba_types_inference_off.tmpl.h); null
	/// under `overflow on`. Set by infer_ba_types, not by its callers.
	void* off_state = nullptr;
	/// Internal: the parameter types of the known definitions, by
	/// signature <symbol id, offset arity, argument arity>, one type id per
	/// position (0: none). Under `overflow on` a bare 0 or 1 passed to a
	/// predicate takes its parameter's type from it. Set by
	/// infer_ba_types, not by its callers.
	const std::map<std::tuple<size_t, int_t, int_t>,
		std::vector<size_t>>* definition_parameters = nullptr;
};

/**
 * @brief Infer and propagate BA type ids for all nodes in the tree @p n.
 *
 * Traverses @p n, assigns type ids compatible with each node's constraints,
 * and propagates across scopes. Unassigned nodes receive the default type
 * when `options.use_defaults` holds. Errors are logged, not reported, but
 * for the one `options.diagnostics` receives.
 * Rewrite hooks (`tree::use_hooks`) are off during the call and restored
 * afterwards.
 *
 * The bitvector arithmetic of @p n is typed by the mode in force
 * (`arith_overflow_off`, overflow_mode.h), changed for what follows by an
 * `overflow on|off` directive among the commands of a REPL line or the
 * parts of a specification. Under `overflow off` the width rule is part of
 * the inference (ba_types_inference_off.tmpl.h): a term whose width cannot
 * be determined is a type error, never typed at a default width.
 *
 * @tparam node Tree node type.
 * @param n Root formula node to type-check.
 * @param global_scope Optional map of globally known type bindings; only its
 *        io variables are used.
 * @param definition_heads Optional list of definition heads whose types
 *        are already fixed. An untyped head is a predicate's: a call of it
 *        gives a bare 0 or 1 argument the type of the parameter.
 * @param options Inference control flags.
 * @return Pair of (annotated tree root, canonized element→type-id map of the
 *         global scope), or `{nullptr, {}}` on a type conflict, an
 *         unparsable constant or a scope error.
 */
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
	const subtree_map<node, size_t>* global_scope = nullptr,
	const std::vector<htref> *definition_heads = nullptr,
	const type_inference_options& options = {});

} // namespace idni::tau_lang

#include "ba_types_inference.tmpl.h"

#endif // __IDNI__TAU__RESOLVER_H__