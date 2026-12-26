// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file adt_types.h
 * @brief ADT type registry: collects and resolves `type_def`s from a parsed spec.
 *
 * Defines `adt_member<node>` -- one flattened field of a resolved tuple type
 * -- and `adt_registry<node>`, built once per spec via `adt_registry::build`.
 * Every `type_def` reachable under the spec is resolved eagerly to either:
 * - an alias of a base BA type tree (e.g. `type byte = bv[8]`), or
 * - a flat, ordered member list (e.g. `Line -> [(p.a, sbf), (p.b, sbf), ...]`),
 *   with a type's parents' flattened members placed first, in declaration
 *   order, followed by the type's own members (`type X of (A, B) is {...}`).
 * Aliasing a tuple type resolves to that same flat member list; aliasing a
 * subtyped base (`bv[8]`) or a plain base name resolves to that type tree.
 *
 * The registry never hardcodes a list of base BA type names: any annotation
 * that does not name a registered type is passed through untouched as a base
 * type, so custom BAs keep working unchanged. An unregistered name is only
 * an error in a `type_parents` position (inheriting from something unknown);
 * in a member position it is simply a base-typed leaf.
 *
 * Template implementations live in adt_types.tmpl.h. Unlike the usual
 * .h-includes-its-own-.tmpl.h idiom used elsewhere in this codebase, this
 * header does NOT include adt_types.tmpl.h at its own end: adt_types.tmpl.h
 * uses the tree traverser (`tt`) and `select_all`, which are only fully
 * defined partway through tau_tree.tmpl.h's include chain -- well after
 * tau_tree.h has already pulled in this header. tau_tree.tmpl.h includes
 * adt_types.h early (with the other plain headers) and adt_types.tmpl.h
 * later, next to tau_tree_from_parser.tmpl.h.
 */

#ifndef __IDNI__TAU__ADT_ADT_TYPES_H__
#define __IDNI__TAU__ADT_ADT_TYPES_H__

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief One flattened field of a resolved ADT tuple type.
 *
 * `path` holds the member-name dict ids from the tuple's own member down to
 * the leaf, outer to inner (e.g. member `p.a` is `[sid("p"), sid("a")]`).
 * `base_type` is the leaf's base BA type tree, shaped exactly like the type
 * trees `ba_types.h`'s constructors build (`bv_type`, `sbf_type`, ...), so it
 * can be handed directly to `get_ba_type_id`.
 *
 * @tparam node Tree node type satisfying `NodeType`.
 */
template <NodeType node>
struct adt_member {
	std::vector<size_t> path; ///< Member-name dict ids, outer -> inner.
	tref base_type;           ///< Leaf's base BA type tree.
};

/**
 * @brief One member of a resolved ADT type, one nesting level deep.
 *
 * `name` holds the member's own dict id. A member either links to another
 * registered ADT tuple type, or it is base-typed directly. `adt_type` holds
 * the linked type's dict id, 0 when the member does not link. `base_type`
 * holds the member's own base BA type tree, null when it links. `adt_member`
 * is the flat leaf list a chain of these walks to.
 *
 * @tparam node Tree node type satisfying `NodeType`.
 */
template <NodeType node>
struct adt_level_member {
	size_t name = 0;           ///< This member's own dict id.
	size_t adt_type = 0;       ///< The ADT type this member links to, 0 if none.
	tref base_type = nullptr;  ///< This member's own base BA type tree, null when it links.
};

/**
 * @brief The type `bf<B>[n->k]`, k > 1, of @p k functions of the type @p one,
 * `bf<B>[n->1]`: a type node with the children @p one and @p k whose name is its
 * text. No declaration can have such a name. In the registry it is a tuple type
 * that declares itself, with the members r1, .., rk of the type @p one.
 */
template <NodeType node>
tref adt_transformation_type(tref one, tref k);

/// Whether @p n is a type made by @ref adt_transformation_type.
template <NodeType node>
bool adt_is_transformation(tref n);

/**
 * @brief Registry mapping ADT type names to their resolved definition.
 *
 * Built once per spec from every `type_def` reachable under it, resolved
 * eagerly and order-independently (a `type_def` may reference a type
 * declared later in the same spec). Each registered name resolves to either
 * an alias of a base type tree, or a flat member list (see `adt_member`).
 *
 * @tparam node Tree node type satisfying `NodeType`.
 */
template <NodeType node>
struct adt_registry {
	/**
	 * @brief Collect every `type_def` under @p spec, plus every tree in
	 * @p session_type_defs, and resolve all of them, with every
	 * `bf<B>[n->k]`, k > 1, that one of them names.
	 *
	 * @p session_type_defs supplies declarations from earlier, separately
	 * parsed statements (a REPL session's own accumulated `type_def`s) so
	 * a name they declared resolves here too; they are collected first, in
	 * order, followed by @p spec's own `type_def`s, in declaration order. A
	 * `type_def` for a name already collected -- whether the earlier one came
	 * from @p session_type_defs or from @p spec itself -- always replaces it,
	 * after a warning in the returned report names the type: whether two
	 * declarations for one name land in the same parse or in two separate
	 * ones is an artifact of how the caller fed text in, not a distinction in
	 * what the user meant, so both are handled through the one path.
	 *
	 * @param spec Parsed tree whose `type_def` nodes are collected.
	 * @param session_type_defs Earlier `type_def` trees, collected first; may
	 * be null.
	 * @return The built registry as the report's value, or a report carrying
	 * an error on: a duplicate member (including one introduced via
	 * inheritance), a cycle (through members, aliases, or parents), a type
	 * inheriting from something that does not resolve to a tuple, or a
	 * `type_parents` entry naming an unregistered type. An unregistered
	 * type name in a *member* position is not an error: it is treated as a
	 * base (non-ADT) type and passed through unchanged.
	 */
	static result<adt_registry> build(tref spec,
		const std::vector<htref>* session_type_defs = nullptr);

	/** @brief Return `true` if @p name_sid has a `type_def` in this registry. */
	bool defines(size_t name_sid) const;
	/**
	 * @brief Return `true` if @p name_sid resolves to a flat member list.
	 * Safe probe: `false` (not a throw) for a @p name_sid this registry
	 * does not define -- the common case for an ordinary base-typed name.
	 */
	bool is_tuple(size_t name_sid) const;
	/**
	 * @brief Return `true` if @p name_sid resolves to a base type alias.
	 * Safe probe: `false` (not a throw) for a @p name_sid this registry
	 * does not define.
	 */
	bool is_alias(size_t name_sid) const;
	/** @brief The n of a name for `bf<B>[n->k]`, k > 1; 0 for any other name. */
	size_t arguments(size_t name_sid) const;
	/** @brief Return the aliased base type tree for @p name_sid. @pre `is_alias(name_sid)`. */
	tref alias_target(size_t name_sid) const;
	/** @brief Return the flat member list for @p name_sid. @pre `is_tuple(name_sid)`. */
	const std::vector<adt_member<node>>& members(size_t name_sid) const;
	/**
	 * @brief Return the members of @p name_sid whose path starts with
	 * @p prefix, in flat member order: what a scan of `members` for them
	 * returns, found through an index of the paths built on the first call
	 * with a non-empty prefix instead of a scan of every leaf.
	 * @pre `is_tuple(name_sid)`.
	 */
	std::vector<const adt_member<node>*> members_with_prefix(size_t name_sid,
		const std::vector<size_t>& prefix) const;
	/**
	 * @brief The same as `members_with_prefix`, over the layout
	 * `pin_stream` recorded for stream @p root_sid. @pre the stream is
	 * pinned (`stream_members` found it for the type being read).
	 */
	std::vector<const adt_member<node>*> stream_members_with_prefix(
		size_t root_sid, const std::vector<size_t>& prefix) const;
	/** @brief Return `true` if this registry defines no types at all (fast-path check). */
	bool empty() const;
	/**
	 * @brief Return `true` if @p a and @p b, two names this registry
	 * defines, name one type: the same name, two aliases of one base type,
	 * or two names whose alias chains end at one tuple type. An alias means
	 * its target anywhere (README, "Aliases"). Two tuple types declared
	 * apart are not related here.
	 */
	bool same_type(size_t a, size_t b) const;
	/**
	 * @brief Return `true` if @p build's own @p spec argument held at least
	 * one `type_def` (independent of any @p session_type_defs supplied).
	 *
	 * Distinguishes "this parse itself asserts ADT types" from "every type
	 * this registry knows about was declared elsewhere": an unresolvable
	 * member access is only ever a spec's own mistake when the spec itself
	 * declares a type. A printed-and-reparsed flattened spec (no `type_def`
	 * left, since flattening erases them) never does, so a stray dotted name
	 * such flattening produced elsewhere is not one -- even though a
	 * @p session_type_defs entry from an earlier, separate parse may still make
	 * this registry non-empty. See adt_resolve_var's use of this in
	 * adt_flatten.tmpl.h for why that keeps flatten(flatten(x)) == flatten(x).
	 */
	bool declares_locally() const;

	/**
	 * @brief Read the tuple-typed stream @p root_sid as type @p type_sid
	 * with @p members, the layout it was declared with.
	 *
	 * A stream keeps the type it was first declared with (README, "Errors
	 * and re-declaration"), so a later declaration of @p type_sid does not
	 * change which member streams an occurrence of the stream reads.
	 */
	void pin_stream(size_t root_sid, size_t type_sid,
		std::vector<adt_member<node>> members);
	/**
	 * @brief Return the members @p pin_stream recorded for stream
	 * @p root_sid read as type @p type_sid, a name of the type it was
	 * declared with (see `same_type`), or null when there are none.
	 */
	const std::vector<adt_member<node>>* stream_members(size_t root_sid,
		size_t type_sid) const;
	/**
	 * @brief Return the type @p pin_stream recorded for stream @p root_sid,
	 * or 0 when the stream has no pinned layout.
	 */
	size_t stream_type(size_t root_sid) const;

private:
	/// Hash of a member path, for the index of a flat member list.
	struct path_hash {
		size_t operator()(const std::vector<size_t>& p) const {
			uint64_t h = 1469598103934665603ull;
			for (size_t sid : p)
				h = (h ^ sid) * 1099511628211ull + (h >> 29);
			return static_cast<size_t>(h);
		}
	};
	/**
	 * @brief The flat leaves of a member list that share a path prefix, as
	 * the range of positions they take in it.
	 *
	 * The list is a depth-first walk of the nested members, so the leaves
	 * below one link are next to each other and a prefix names one range.
	 * Built once, by one pass over the list, when a prefix is first looked
	 * up; a list in which some prefix is not contiguous (none a walk of a
	 * type produces) is not indexed and is scanned instead.
	 */
	struct member_index {
		struct range { size_t lo = 0, hi = 0; };
		bool built = false;
		bool contiguous = true;
		std::unordered_map<std::vector<size_t>, range, path_hash> ranges{};
	};
	/// Members of @p mems with @p prefix as the start of their path, in list
	/// order, through @p idx (see `member_index`).
	static std::vector<const adt_member<node>*> select_prefix(
		const std::vector<adt_member<node>>& mems, member_index& idx,
		const std::vector<size_t>& prefix);

	/// A stream's declared layout (see `pin_stream`).
	struct stream_pin {
		size_t type_sid = 0;
		std::vector<adt_member<node>> members{};
		/// Index of `members`, built on the first lookup by path.
		mutable member_index index{};
	};
	/// @brief stream root name dict id -> its declared layout.
	std::unordered_map<size_t, stream_pin> stream_pins_{};

	/**
	 * @brief One resolved type: either a base-type alias or a tuple.
	 *
	 * A tuple's `level_members` is its own representation, one nesting level
	 * deep (parents' members first, in declaration order, then the type's
	 * own). `members` is that same tuple walked to its flat leaf list, built
	 * once, when `adt_registry::members` is first asked for it, so it can
	 * keep returning a reference: the flat list of a type that has two
	 * members of the type below it doubles with each level, and a type no
	 * command uses never pays for it.
	 */
	struct resolved_type {
		/// `true` for a tuple, `false` for a base-type alias.
		bool is_tuple = false;
		/// Aliased base type tree; null for a tuple.
		tref alias_target = nullptr;
		/// Tuple members one nesting level deep.
		std::vector<adt_level_member<node>> level_members{};
		/// Tuple members walked to their flat leaf list by the first call
		/// of `members` for the type (empty until then; a tuple has at
		/// least one member).
		mutable std::vector<adt_member<node>> members{};
		/// Index of `members`, built on the first lookup by path.
		mutable member_index index{};
		/// The leaves `members` will hold and the sum of the lengths of
		/// their paths, saturated: counted by `build` from the types of
		/// the members, without walking them, so that the memory the
		/// list takes is known before it is built.
		uint64_t leaves = 0, path_names = 0;

		/// Adds the leaves of member @p m to the counts, read from
		/// @p types, which holds the type it links to.
		void count_leaves(const adt_level_member<node>& m,
			const std::unordered_map<size_t, resolved_type>& types);
		/// The bytes the flat list takes at least.
		uint64_t members_bytes() const;
	};

	/// @brief name dict id -> resolved definition, populated by `build`.
	std::unordered_map<size_t, resolved_type> resolved_{};
	/// @brief For a name that resolves to a tuple: the tuple type its alias
	/// chain ends at (its own name for a tuple declared with a body).
	std::unordered_map<size_t, size_t> tuple_of_{};
	/// @brief Set by `build` when its own @p spec argument held a `type_def`.
	bool declares_locally_ = false;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT_ADT_TYPES_H__
