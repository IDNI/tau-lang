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
 * Resolve declarations eagerly and flatten only the tuples in use.
 *
 * The registry never hardcodes a list of base BA type names: any annotation
 * that does not name a registered type is passed through untouched as a base
 * type, so custom BAs keep working unchanged. An unregistered name is only
 * an error in a `type_parents` position (inheriting from something unknown);
 * in a member position it is simply a base-typed leaf.
 *
 * Template implementations live in adt_types.tmpl.h. tau_tree.tmpl.h includes
 * adt_types.h early (with the other plain headers) and adt_types.tmpl.h
 * later, next to tau_tree_from_parser.tmpl.h.
 * There the tree queries and syntax_child are available.
 */

#ifndef __IDNI__TAU__ADT_ADT_TYPES_H__
#define __IDNI__TAU__ADT_ADT_TYPES_H__

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace idni::tau_lang {

template <NodeType node> struct stream_layout;

/**
 * @brief One flattened field of a resolved ADT tuple type.
 *
 * `path` holds the member-name dict ids from the tuple's own member down to
 * the leaf, outer to inner (e.g. member `p.a` is `[sid("p"), sid("a")]`).
 * Its BA type tree is in the form get_ba_type_id takes: a type under a
 * `typed` node.
 *
 * @tparam node Tree node type satisfying `NodeType`.
 */
template <NodeType node>
struct adt_member {
	std::vector<size_t> path; ///< Member-name dict ids, outer -> inner.
	tref base_type;           ///< Leaf's base BA type tree.
	bool entry = false;       ///< Value of a function at zeros and ones (`adt_stream_rows`).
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

/// bf<B>[n->k] for k > 1 declares itself. Its text cannot be a user name.
/// Its children are the type of one result function and the number of results.
template <NodeType node>
tref adt_transformation_type(tref one, tref k);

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
	 * @p session_type_defs, and resolve all of them.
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
	 * It is an error too when a type is declared with the name of a base
	 * type, when a type with parents has no tuple body, and when a declared
	 * type is given a parameter.
	 */
	static result<adt_registry> build(tref spec,
		const std::vector<htref>* session_type_defs = nullptr);

	/**
	 * @brief One resolved type: either a base-type alias or a tuple.
	 *
	 * All aliases end at one tuple declaration or one typed BA tree.
	 * An unknown name has neither, so the pack can supply its own types.
	 */
	struct resolved_type {
		size_t tuple = 0;
		/// Aliased base type tree; null for a tuple.
		tref base = nullptr;
		size_t arguments = 0; // n of bf<B>[n->k] for k > 1
		explicit operator bool() const { return tuple || base; }
	};
	resolved_type lookup(size_t name) const {
		if (!name) return {};
		auto it = resolved_.find(name);
		return it == resolved_.end() ? resolved_type{} : it->second;
	}
	// @p name is the dictionary id of a type name. A name this registry does
	// not define is no tuple and no alias: the probes give false, and
	// alias_target gives null.
	bool defines(size_t name) const { return resolved_.contains(name); }
	bool is_tuple(size_t name) const { return lookup(name).tuple != 0; }
	bool is_alias(size_t name) const { return alias_target(name) != nullptr; }
	tref alias_target(size_t name) const { return lookup(name).base; }
	/// An alias is its target. Two tuples declared apart are two types,
	/// whatever their members are.
	bool same_type(size_t a, size_t b) const;
	/** @brief Return `true` if this registry defines no types at all (fast-path check). */
	bool empty() const { return resolved_.empty(); }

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
	bool declares_locally() const { return declares_locally_; }

	size_t arguments(size_t name) const { return lookup(name).arguments; }
	/// Parents first, then own members, all in declaration order.
	/// @pre is_tuple(name)
	const std::vector<adt_member<node>>& members(size_t name) const {
		return fields_of(lookup(name).tuple).members;
	}
	/// First use of a nonempty prefix indexes the paths in the flat list.
	/// @pre is_tuple(name)
	std::vector<const adt_member<node>*> members_with_prefix(size_t name,
		const std::vector<size_t>& prefix) const;

	/// A stream keeps the members of its declaration even if the type
	/// name is later declared again. An alias of the same type also fits.
	void pin_stream(size_t root_sid, std::shared_ptr<const stream_layout<node>> saved) {
		stream_pins_.insert_or_assign(root_sid, std::move(saved));
	}
	/// @pre the stream is pinned
	std::vector<const adt_member<node>*> stream_members_with_prefix(
		size_t root_sid, const std::vector<size_t>& prefix) const;

private:
	struct path_hash {
		size_t operator()(const std::vector<size_t>& p) const {
			uint64_t h = 1469598103934665603ull;
			for (size_t sid : p)
				h = (h ^ sid) * 1099511628211ull + (h >> 29);
			return static_cast<size_t>(h);
		}
	};
	// Each prefix occupies one range in a depth-first walk. An empty
	// index after construction means the layout needs a scan.
	struct member_range { size_t lo, hi; };
	using member_index = std::unordered_map<std::vector<size_t>, member_range, path_hash>;

public:
	// Once the declaration or saved stream is chosen, a whole tuple
	// and any path through it use the same list and index.
	struct layout {
		std::vector<adt_member<node>> members;
		mutable std::optional<member_index> index{};
	};
	const layout& fields_of(size_t tuple) const;
	static std::vector<const adt_member<node>*> select_prefix(
		const layout& fields, const std::vector<size_t>& prefix);

	const stream_layout<node>* stream(size_t root) const {
		auto it = stream_pins_.find(root);
		return it == stream_pins_.end() ? nullptr : it->second.get();
	}

private:
	// A tuple's `level_members` is its own representation, one nesting level
	// deep (parents' members first, in declaration order, then the type's
	// own).
	// Only the declaration owns the members, even through a chain of
	// aliases. Two links per level can double the flat list at each step.
	struct tuple_type {
		/// Tuple members one nesting level deep.
		std::vector<adt_level_member<node>> level_members;
		// Empty until first asked for: every tuple has a member.
		mutable layout flat{};
		// Saturated counts bound the storage needed before flattening.
		uint64_t leaves = 0, path_names = 0;
		void append(adt_level_member<node> m,
			const std::unordered_map<size_t, tuple_type>& types);
		uint64_t members_bytes() const;
	};

	/// @brief name dict id -> resolved definition, populated by `build`.
	std::unordered_map<size_t, resolved_type> resolved_;
	std::unordered_map<size_t, tuple_type> tuples_;
	std::unordered_map<size_t, std::shared_ptr<const stream_layout<node>>> stream_pins_;
	/// @brief Set by `build` when its own @p spec argument held a `type_def`.
	bool declares_locally_ = false;
};

// Source type of a stream, before its tuple members or table rows
// replace it. The spelling is for diagnostics. A tuple is identified
// by its declaration and retains the fields as they were at that time.
template <NodeType node>
struct stream_layout {
	size_t written = 0, type = 0, tuple = 0;
	typename adt_registry<node>::layout fields{};

	bool table() const;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT_ADT_TYPES_H__
