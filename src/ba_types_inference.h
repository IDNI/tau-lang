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

#include <compare>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <ranges>
#include <limits.h>

#include "tau_tree.h"
#include "ref_types_inference.h"
#include "union_find.h"
#include "ba_types.h"
#include "declared_names.h"
#include "overflow_mode.h"
#include "rounding_mode.h"
#include "floating_point/float_calls.h"
#include "engine_streams.h"

namespace idni::tau_lang {

/// Declarations visible to values read by the current command, including
/// a value supplied to a stream. The reader borrows them for this scope only.
template <NodeType node>
inline thread_local const htrefs* value_type_defs = nullptr;
// Casts use the grammar's dynamic type names. Every value grows its own copy.
inline thread_local const tau_dynamic_context* value_type_names = nullptr;

/// Until a stored body is typed, its operators cannot carry their modes.
/// The command borrows the settings of open definitions by head, also
/// while reading the command's constants.
template <NodeType node>
inline thread_local subtree_map<node, arithmetic_modes>* session_arithmetic = nullptr;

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
	/// The comparisons of a tree over finite traces, with a starred read, or with
	/// one that reads a step back and is several over the bits, and
	/// the operators in them that can fold, are left as typed, for the caller to
	/// decide the comparisons where they read a step that does not exist, and to
	/// lower them (shift_forward_references).
	bool comparisons_wait = false;
	/// Receives the tree as it is left over finite traces, over infinite ones
	/// too: a formula kept to be read again under either semantics.
	tref* as_typed = nullptr;
	/// Receives the tree as typed, before the operators that read a sign are lowered.
	tref* unlowered = nullptr;
	/// Keep the typed bodies of values in source order for solve's coordinates.
	bool keep_value_syntax = false;
	/// The heads of the definitions in the text that it does not state itself: it calls
	/// them, and was joined with them (tau_spec::add_called), each with where it stands
	/// (type_from_call::text). Null: they are not known, and those that the session states
	/// word for word count as given.
	const std::map<rr_sig, size_t>* called = nullptr;
	/// Internal: a part of a line or of a specification, of which only the
	/// operators that read a mode in force are lowered; the whole is
	/// afterwards. Set by infer_ba_types, not by its callers.
	bool in_parts = false;
	/// Internal, for a part of a text: the definitions of the whole text that leave a
	/// type open.
	const std::set<rr_sig>* open = nullptr;
	/// Internal: the definitions of a text that only its constants of type tau call, as
	/// one `definitions` tree. They are typed where they are called, and take part in the
	/// typing of the streams (command_stream_types).
	tref in_values = nullptr;
	/// Internal: only the rounds before the default types, for what they find out about
	/// the other parts. The tree is not kept.
	bool learning = false;
	/// A definition read for storage, before the command that uses it.
	bool declaration = false;
	/// Internal state of one region, shared by its typing rounds.
	void* term_state = nullptr;
};

/// How the names of a text are read from now on, in the grammar and in those of the
/// algebras: one letter with its digits (`charvar`), or a whole word.
template <NodeType node>
void read_names_as(bool charvar);

/// The same for its lifetime.
template <NodeType node>
struct charvar_scope {
	bool saved = pretty_printer_charvar;
	explicit charvar_scope(bool charvar) {
		if (charvar != saved) read_names_as<node>(charvar); }
	~charvar_scope() {
		if (pretty_printer_charvar != saved) read_names_as<node>(saved); }
	charvar_scope(const charvar_scope&) = delete;
	charvar_scope& operator=(const charvar_scope&) = delete;
};

/// A text to be read, and how its names are (charvar_scope).
struct text_to_read {
	std::string text;
	bool charvar;
	auto operator<=>(const text_to_read&) const = default;
};

/// Declarations to carry with a value that must still be read as text.
template <NodeType node>
std::string value_declarations(const std::string& text);

/**
 * @brief The text of the constant @p c, not read yet, for the settings in force.
 *
 * A constant whose type no part of its line gives is read by a later line, which
 * may stand under another `overflow`, `rounding`, `charvar` or type declaration. It means what it
 * does where it is written: its line left these settings beside the text (a second
 * `source`). Modes that are not the ones in force stand in front of the text here,
 * as the language writes them, `{ overflow off. S }`.
 */
template <NodeType node>
text_to_read unread_constant_text(tref c);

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
