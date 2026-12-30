// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file adt_flatten.h
 * @brief ADT flattener: rewrites a parsed spec so every ADT construct
 * (member paths, tuple equalities/inequalities, quantifiers over tuple-typed
 * variables, alias annotations) is expanded into ordinary base-typed
 * variables and atoms.
 *
 * Runs on the parsed spec tree right after parsing, before `infer_ba_types`
 * and before ref resolution: `parse -> adt_flatten -> infer_ba_types -> ...`.
 * `type_def` nodes are erased from the rewritten tree; downstream machinery
 * (BA type inference, normalizer, satisfiability, solver) never sees ADTs.
 *
 * Template implementation lives in adt_flatten.tmpl.h. tau_tree.tmpl.h includes
 * adt_flatten.h early (next to adt_types.h) and adt_flatten.tmpl.h later
 * (next to adt_types.tmpl.h) -- see adt_types.h's file header for the same
 * split applied to the registry.
 */

#ifndef __IDNI__TAU__ADT_ADT_FLATTEN_H__
#define __IDNI__TAU__ADT_ADT_FLATTEN_H__

#include "io_context.h"

namespace idni::tau_lang {

/**
 * @brief Flatten every ADT construct reachable under @p spec.
 *
 * Two passes over the parsed (pre-`infer_ba_types`) spec tree:
 * 1. scope-aware ADT typing -- an annotation `x : Point` anywhere in a
 *    quantifier scope (or the top-level/global scope) fixes `x`'s ADT type
 *    for that scope; conflicting registry-type annotations for the same
 *    variable in one scope are an error; member access on a variable with no
 *    known ADT type anywhere in scope is an error.
 * 2. bottom-up rewrite: a full member path to a base member becomes a plain
 *    variable named after the dotted path; `=`/`!=` with a tuple-typed side
 *    expand into a conjunction/disjunction of member-wise atoms; a
 *    quantifier over a tuple-typed variable expands into one binder per flat
 *    member; an alias annotation is rewritten to its base-type target;
 *    `type_def` statements are erased.
 *
 * Collect annotations first because a later use can type an earlier one.
 * A quantifier binds its own name, a definition its parameters. Binding
 * one member leaves the type of the root in its enclosing scope. A tuple
 * variable becomes one variable per leaf. Equalities, inequalities, calls
 * and substitutions also accept members supplied by a written tuple or
 * the value of a transformation. A constant 0 or 1 can supply every leaf.
 *
 * The resulting
 * specification drops type declarations and tuple streams. With @p ctx the
 * member streams are registered and a definition saves its parameters
 * under its expanded arity. Within a specification all heads are visible
 * to every body. A definition inside a REPL command, or in the braces of a
 * constant, ends with it.
 *
 * tau_tree.tmpl.h includes the implementation after the tree queries and
 * builders and the registry implementation.
 *
 * @tparam node Tree node type satisfying `NodeType`.
 * @param spec Parsed spec tree (as produced by `tau::get` with
 * `infer_ba_types = false`).
 * @param ctx I/O context, may be null. When set, a tuple-typed io def
 * replaces its root entry in `ctx->inputs`/`ctx->outputs` with one entry per
 * flat member, or per row of a member that is a function, and records the
 * layout in `ctx->adt_streams`; an io def
 * redefined without a tuple type erases its stale `ctx->adt_streams` entry.
 * When null, a tuple-typed io def is dropped without registration.
 * @param session_type_defs Optional REPL-session `type_def`s (declared on
 * earlier, separately parsed lines) to pre-register into the registry
 * before @p spec's own type_defs -- see `adt_registry::build`'s override
 * semantics. `nullptr` (the default) registers only @p spec's own type_defs.
 * @return The flattened tree as the report's value. It is @p spec itself
 * when no type is declared (here or in @p session_type_defs), no tuple is
 * written, no name is dotted (printed text can hold one) and @p ctx holds no
 * tuple stream or tuple parameter. A type error found gives a report that
 * carries it: in a declaration, an annotation, a member access, or a tuple or
 * table whose shape or place does not fit.
 */
template <NodeType node>
result<tref> adt_flatten(tref spec, io_context<node>* ctx = nullptr,
	const std::vector<htref>* session_type_defs = nullptr);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT_ADT_FLATTEN_H__
