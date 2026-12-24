// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ba_types.h
 * @brief Boolean-algebra (BA) type registry, type-tree constructors, and query helpers.
 *
 * Defines type-tree builders (`tau_type`, `untyped_type`, etc.),
 * their corresponding `size_t`-id overloads, `is_*` predicates, and the
 * `ba_types<node>` registry struct that maps tree refs ↔ integer type ids.
 * Also provides the `unify` / `get_ba_type_id` / `find_ba_type` free-function API.
 */

#ifndef __IDNI__TAU__BA_TYPES_H__
#define __IDNI__TAU__BA_TYPES_H__

#include "tau_diagnostics.h"
#include "tau_string_hash.h"
#include "program_set_type.h"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// Type definitions of untyped, tau, bool and nat

/**
 * @brief Creates the type tree associated with the type "tau"
 * @tparam node Tree node type
 * @return Tree reference to type tree
 */
template <NodeType node>
tref tau_type();

/** @brief Return the integer type id for the `tau` type under @p node, registered on first call. */
template <NodeType node>
inline size_t tau_type_id();

/**
 * @brief Checks if t represents the tau type
 * @tparam node Tree node type
 * @param t Type tree object
 * @return If the type tree object represents tau
 */
template <NodeType node>
bool is_tau_type(tref t);

/** @brief Return `true` if type id @p t represents the tau type; `false` for an invalid id. */
template <NodeType node>
bool is_tau_type(size_t t);

/**
 * @brief Creates the type tree associated with the type "nat"
 * @tparam node Tree node type
 * @return Tree reference to type tree
 */
template <NodeType node>
tref nat_type();

/** @brief Return the integer type id for the `nat` type under @p node. */
template <NodeType node>
inline size_t nat_type_id();

/**
 * @brief Checks if t represents the nat type
 * @tparam node Tree node type
 * @param t Type tree object
 * @return If the type tree object represents nat
 */
template <NodeType node>
bool is_nat_type(tref t);

/**
 * @brief Creates the type tree associated with the type "untyped"
 * @tparam node Tree node type
 * @return Tree reference to type tree
 */
template <NodeType node>
tref untyped_type();

/** @brief Return the integer type id for the `untyped` type under @p node. */
template <NodeType node>
inline size_t untyped_type_id();

/**
 * @brief Checks if t has untyped as type information
 * @tparam node Tree node type
 * @param t Type tree object
 * @return If the type tree object represents untyped
 */
template <NodeType node>
bool is_untyped(tref t);

/** @brief Return `true` if type id @p t represents the untyped kind; `false` for an invalid id. */
template <NodeType node>
bool is_untyped(size_t t);

/**
 * @brief Checks if @p t has the classical two-element Boolean algebra as its
 * type ("bool").
 *
 * `Bool` is always present in every pack (it is not a `TAU_BAS` entry), but
 * its descriptor is defined only in `bool_descriptor.tmpl.h`, reached through
 * `base_ba_dispatcher.h` late in the core include order -- too late for
 * callers such as `src/antiprenexing/`. This checks the same thing
 * (`bool_descriptor<Bool, node>::type_name` is `"bool"`) by name, exactly as
 * `is_tau_type` above does for `"tau"`, so it is reachable everywhere `ba_types.h`
 * is.
 * @tparam node Tree node type
 * @param t Type tree object
 * @return If the type tree object represents bool
 */
template <NodeType node>
bool is_bool_type(tref t);

/** @brief Return `true` if type id @p t represents the bool type; `false` for an invalid id. */
template <NodeType node>
bool is_bool_type(size_t t);

/**
 * @brief The type tree of the sets of programs, `:` followed by
 * program_set_type_name (program_set_type.h): what braces around a closed
 * term of type tau make.
 */
template <NodeType node>
tref program_set_type();

/** @brief The type id of program_set_type, registered on first call. */
template <NodeType node>
inline size_t program_set_type_id();

/** @brief Whether @p t is the type tree of the sets of programs. */
template <NodeType node>
bool is_program_set_type(tref t);

/** @brief Whether type id @p t is that of the sets of programs; `false` for an invalid id. */
template <NodeType node>
bool is_program_set_type(size_t t);

/**
 * @brief Whether type id @p t is one of the two types whose constants are
 * specifications held by the tau algebra: tau, or the sets of programs.
 */
template <NodeType node>
bool is_spec_type(size_t t);

// -----------------------------------------------------------------------------
// Deriving a BA's type surface from its descriptor's type_name
//
// Every unparameterized BA's type tree is `:name` and its type check is a
// comparison against that name, so a descriptor states the name once and these
// derive the rest. A BA whose types carry a subtype, and which therefore matches
// a family rather than a name, builds its own instead.
namespace ba_types_detail {

/** @brief Build the syntactic type tree `:name`. */
template <NodeType node>
tref make_syntactic_type_tree(const char* name);

/** @brief Memo tags of the type predicates core states over a name. */
struct tau_name;
struct nat_name;
struct untyped_name;
struct bool_name;
struct program_set_name;

// Templated on the owning BA (or a tag above) so the memo is per name; one
// cache shared across names would answer a later name from an earlier
// name's entry.
/** @brief Return `true` if type tree @p t is named @p name. */
template <typename BA, NodeType node>
bool type_tree_name_is(tref t, const char* name);

/** @brief Return `true` if type id @p ba_type_id is named @p name; `false` for an invalid id. */
template <typename BA, NodeType node>
bool type_tree_name_is(size_t ba_type_id, const char* name);

} // namespace ba_types_detail

/**
 * @brief Registry mapping BA type trees ↔ integer ids for a specific node type.
 *
 * Scoped per `node` so each BA pack has its own independent id space.
 * @tparam node Tree node type satisfying `NodeType`.
 */
template <NodeType node>
struct ba_types {
	/**
	 * @brief Return the integer id for type tree @p ba_type, inserting it if absent.
	 *
	 * A new entry stores @p ba_type without its right sibling.
	 */
	static size_t id(tref ba_type);

	/**
	 * @brief Return the type tree corresponding to @p ba_type_id.
	 *
	 * An id at or past `count()` is an out-of-range report, never a throw.
	 */
	static result<tref> type_tree(size_t ba_type_id);

	/**
	 * @brief Return the string name for @p ba_type_id.
	 *
	 * An id at or past `count()` is an out-of-range report, never a throw.
	 */
	static result<std::string> name(size_t ba_type_id);

	/**
	 * @brief The name of @p ba_type_id, or `INVALID` for an id at or past
	 * `count()`; `:untyped` for id 0 before the registry holds it.
	 *
	 * Builds no report, so a printer or a log line can ask without
	 * dropping one; every other caller uses `name()`.
	 */
	static std::string name_or_invalid(size_t ba_type_id);

	/**
	 * @brief The type tree of @p ba_type_id, or nullptr for an id at or
	 * past `count()`; builds no report, for printers only.
	 */
	static tref type_tree_or_null(size_t ba_type_id);

	/**
	 * @brief Number of registered ba_type ids (valid ids are `[0, count())`).
	 *
	 * `type_tree()` and `name()` report out-of-range for anything at or past
	 * this bound, so code that scans the registry must consult it rather than
	 * probing for a sentinel name.
	 */
	static size_t count();

	/**
	 * @brief Hash of `name(ba_type_id)`, computed once per registered type.
	 *
	 * On the `node::hashit` hot path, so the value is cached per id. Derived
	 * from the name (not the registration-order id), so it stays
	 * deterministic across runs. Id 0 answers the hash of `":untyped"`
	 * without touching the registry; an invalid id answers the hash of
	 * `":invalid"`.
	 */
	static std::uint64_t name_hash(size_t ba_type_id);

	/** @brief Print the type name for @p ba_type to @p os, or `INVALID` for an invalid id. */
	static std::ostream& print(std::ostream& os, size_t ba_type);

	/** @brief Dump the full type registry to @p os. */
	static std::ostream& dump(std::ostream& os);

	/** @brief Return a string dump of the full type registry. */
	static std::string dump_to_str();

private:
	/// @brief Per-id type-tree vector (index = ba_type id).
	static std::vector<htref>& type_trees();

	/// @brief Reverse map: type tree → ba_type id.
	static subtree_map<node, size_t>& type_tree_to_idx();
};

template <typename BA, typename Node>
struct ba_descriptor;

/** @brief The type tree of @p BA, as its descriptor builds it. */
template <typename BA, NodeType node>
tref ba_type_tree();

/** @brief The type id of @p BA's type tree, computed once per node type. */
template <typename BA, NodeType node>
size_t ba_type_id();

// ---------------------------------------------------------------------------
// Functional API for ba_types
// ---------------------------------------------------------------------------

/** @brief Return the integer id for BA type tree @p ba_type. */
template <NodeType node>
size_t get_ba_type_id(tref ba_type);

/** @brief Return the type tree for @p ba_type_id, or `nullptr` when the id is out of range. */
template <NodeType node>
tref get_ba_type_tree(size_t ba_type_id);

/**
 * @brief Return the string name for @p ba_type_id.
 *
 * Id 0 answers `":untyped"` without touching the registry. An id at or past
 * `get_ba_type_count()` is an out-of-range report, never a throw.
 */
template <NodeType node>
result<std::string> get_ba_type_name(size_t ba_type_id);

/** @brief Number of registered ba_type ids; valid ids are `[0, count())`. */
template <NodeType node>
size_t get_ba_type_count();

/** @brief Return `true` if @p t1 and @p t2 represent the same BA type. */
template <NodeType node>
bool is_same_ba_type(tref t1, tref t2);

/**
 * @brief Unify type trees @p t1 and @p t2.
 *
 * Untyped unifies with anything; two types of one family unify when one of
 * them has no subtype; `nat` never unifies.
 * @return The more informative type if compatible, or `nullptr` on conflict.
 */
template <NodeType node>
tref unify(tref t1, tref t2);

/**
 * @brief Unify type ids @p tid1 and @p tid2.
 * @return The unified type id when compatible; a value-less, error-less
 * result when @p tid1 and @p tid2 conflict (a legitimate answer, not a
 * failure); or an out-of-range error when either id is invalid.
 */
template <NodeType node>
result<size_t> unify(size_t tid1, size_t tid2);

/**
 * @brief Unify the type trees in @p ns, folded left starting from @p default_type.
 * @return Compatible type, or `nullptr` on conflict.
 */
template <NodeType node>
tref unify(const trefs& ns, tref default_type);

/** @brief Unify the type trees of @p ns1 and @p ns2 pairwise, starting from @p default_type; `nullptr` on conflict or different sizes. */
template <NodeType node>
tref unify(const trefs& ns1, const trefs& ns2, tref default_type);

/**
 * @brief Unify the type ids in @p nids, folded left starting from @p default_type.
 * @return The compatible type id; a value-less, error-less result on a
 * conflict; an out-of-range error on an invalid id.
 */
template <NodeType node>
result<size_t> unify(const std::vector<size_t>& nids, size_t default_type);

/** @brief Unify the type ids of @p nids1 and @p nids2 pairwise, starting from @p default_type; no value on a conflict or different sizes, an error on an invalid id. */
template <NodeType node>
result<size_t> unify(const std::vector<size_t>& nids1, const std::vector<size_t>& nids2, size_t default_type);

/** @brief Return `true` if @p term has a non-zero BA type or a direct `typed` child (negation of is_untyped_tref). */
template <NodeType node>
bool has_ba_type (tref term);

/** @brief Return `true` if @p t has `ba_type == 0` and no directly typed structural child. */
template <NodeType node>
bool is_untyped_tref(tref t);

/** @brief Return the effective BA type id: from `ba_type` if non-zero, else from the typed child. */
template <NodeType node>
size_t get_effective_ba_type(tref t);

/** @brief Whether @p ba_type_id is one of the type ids core reserves for itself, which no BA owns. */
template <NodeType node>
bool is_reserved_ba_type(size_t ba_type_id);

/** @brief Whether @p name names one of the type trees core reserves for itself. */
template <NodeType node>
bool is_reserved_ba_type_name(const std::string& name);

/** @brief Whether @p name is a reserved type or a family name (e.g. "bv" for `bv[8]`) the configured pack owns. */
template <NodeType node>
bool pack_owns_ba_type_name(const std::string& name);

/** @brief Whether @p ba_type_id is reserved or owned by the configured pack, compared by family name. */
template <NodeType node>
bool pack_owns_ba_type(size_t ba_type_id);

/** @brief Return the first non-zero BA type id of @p term or its descendants in pre-order; 0 if none (memoized under `TAU_CACHE`). */
template <NodeType node>
size_t find_ba_type (tref term);

/** @brief Return the type id of `node::ba::default_type()`, the pack's default type, registered on first call. */
template <NodeType node>
inline size_t default_type_id();

/** @brief Whether @p t is the pack's default type, the one a text without an annotation has. */
template <NodeType node>
bool is_default_type(size_t t);

/** @brief find_ba_type(term), falling back to the configured pack's default BA type when unresolved. */
template <NodeType node>
size_t find_ba_type_or_default (tref term);

/** @brief Print the type name for @p ba_type_id to @p os, or `INVALID` for an invalid id. */
template <NodeType node>
std::ostream& print_ba_type(std::ostream& os, size_t ba_type_id);

/**
 * @brief Return `true` if the binary operator @p op can be applied to nodes @p n and @p m.
 *
 * Both nodes must share the node type and have unifiable BA types; `bf_and`,
 * `bf_or` and `bf_xor` are then always buildable, the arithmetic operators
 * only when the unified type has arithmetic operations or is untyped, and
 * every other @p op is not.
 */
template <NodeType node>
bool is_buildable(size_t op, tref n, tref m);

/**
 * @brief The Boolean carrier of a formula: of the pack's carriers, in the
 * order of `TAU_BOOL_CARRIERS`, the first whose type family the formula
 * holds; the pack's carrier (`pack_bool_carrier_type`) when it holds none.
 *
 * A formula over sbf alone gets its hidden 0/1 streams in sbf in a pack
 * whose carrier is `bv[1]`, so deciding it never brings up the bitvector
 * solver; one with a bitvector stream keeps `bv[1]`. The streams built in
 * the chosen carrier do not change the choice, so every pass of one
 * decision agrees on it.
 * @tparam node Tree node type.
 * @param fm The formula, null for none.
 * @return The carrier's type tree, never null.
 */
template <NodeType node>
tref formula_bool_carrier_type(tref fm);

/** @brief `formula_bool_carrier_type` over the types of all of @p fms. */
template <NodeType node>
tref formula_bool_carrier_type(const trefs& fms);

/**
 * @brief The Boolean carrier of the decision in progress: the one the
 * innermost live `bool_carrier_scope` set, else the pack's. Every hidden
 * 0/1 stream core builds (an LTL state bit, a CTL* witness, a constraint
 * flag, a program-set selector) is of this type.
 * @tparam node Tree node type.
 * @return The carrier's type tree, never null.
 */
template <NodeType node>
tref bool_carrier_type();

/**
 * @brief Sets the carrier of the decision in progress (`bool_carrier_type`)
 * for its lifetime and restores the previous one after. Opened at the entry
 * of a decision, a compilation and a run from the formula decided; a run
 * reopens it at every step with the carrier its specification was built
 * with. Scopes nest: an inner decision over other types gets its own.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct bool_carrier_scope {
	/// The carrier of @p fm (`formula_bool_carrier_type`).
	explicit bool_carrier_scope(tref fm);
	/// The carrier of the formulas @p fms together.
	explicit bool_carrier_scope(const trefs& fms);
	/// A carrier chosen before, by its type id; 0 is the pack's.
	explicit bool_carrier_scope(size_t type_id);
	~bool_carrier_scope();
	bool_carrier_scope(const bool_carrier_scope&) = delete;
	bool_carrier_scope& operator=(const bool_carrier_scope&) = delete;
private:
	size_t saved_;
};

/// True if type T appears in the std::variant V (used for compile-time BA pack checks).
template<typename T, typename V>
struct ba_variant_includes : std::false_type {};
template<typename T, typename... Ts>
struct ba_variant_includes<T, std::variant<Ts...>>
    : std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};
template<typename T, typename V>
inline constexpr bool ba_variant_includes_v = ba_variant_includes<T, V>::value;

} // namespace idni::tau_lang

#include "ba_types.tmpl.h"

#endif // __IDNI__TAU__BA_TYPES_H__
