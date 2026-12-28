// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT_ADT_FLATTEN_H__
#define __IDNI__TAU__ADT_ADT_FLATTEN_H__

#include "io_context.h"

namespace idni::tau_lang {

/**
 * @brief Replace declared types with base types before linking and inference.
 *
 * Collect annotations first because a later use can type an earlier one.
 * A quantifier binds its own name, a definition its parameters. Binding
 * one member leaves the type of the root in its enclosing scope. A tuple
 * variable becomes one variable per leaf. Equalities, inequalities, calls
 * and substitutions also accept members supplied by a written tuple or
 * the value of a transformation. A constant 0 or 1 can supply every leaf.
 *
 * Earlier session declarations precede those in @p spec. The resulting
 * specification drops type declarations and tuple streams. With @p ctx the
 * member streams are registered and a definition saves its parameters
 * under its expanded arity. Within a specification all heads are visible
 * to every body. A definition inside a REPL command, or in the braces of a
 * constant, ends with it.
 *
 * tau_tree.tmpl.h includes the implementation after the tree queries and
 * builders and the registry implementation.
 */
template <NodeType node>
result<tref> adt_flatten(tref spec, io_context<node>* ctx = nullptr,
	const std::vector<htref>* session_type_defs = nullptr);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT_ADT_FLATTEN_H__
