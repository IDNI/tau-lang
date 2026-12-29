// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file adt_types.h
 * @brief Resolve declarations eagerly and flatten only the tuples in use.
 *
 * tau_tree.tmpl.h includes the implementation after the tree queries and
 * syntax_child are available.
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

/// A leaf such as p.a, with its path of dictionary ids and its BA type tree,
/// in the form get_ba_type_id takes: a type under a `typed` node.
template <NodeType node>
struct adt_member {
	std::vector<size_t> path;
	tref base_type;
};

/// One level of a tuple. Each member names another tuple or carries a BA type.
template <NodeType node>
struct adt_level_member {
	size_t name = 0;
	size_t adt_type = 0;
	tref base_type = nullptr;
};

/// bf<B>[n->k] for k > 1 declares itself. Its text cannot be a user name.
/// Its children are the type of one result function and the number of results.
template <NodeType node>
tref adt_transformation_type(tref one, tref k);

template <NodeType node>
bool adt_is_transformation(tref n);

template <NodeType node>
struct adt_registry {
	/// The last declaration wins with a warning, whether it came in the
	/// same parse or a later command. Forward references are allowed.
	static result<adt_registry> build(tref spec,
		const std::vector<htref>* session_type_defs = nullptr);

	/// All aliases end at one tuple declaration or one typed BA tree.
	/// An unknown name has neither, so the pack can supply its own types.
	struct resolved_type {
		size_t tuple = 0;
		tref base = nullptr;
		size_t arguments = 0; // n of bf<B>[n->k] for k > 1
		explicit operator bool() const { return tuple || base; }
	};
	resolved_type lookup(size_t name) const {
		if (!name) return {};
		auto it = resolved_.find(name);
		return it == resolved_.end() ? resolved_type{} : it->second;
	}
	bool defines(size_t name) const { return resolved_.contains(name); }
	bool is_tuple(size_t name) const { return lookup(name).tuple != 0; }
	bool is_alias(size_t name) const { return alias_target(name) != nullptr; }
	tref alias_target(size_t name) const { return lookup(name).base; }
	/// An alias is its target. Two tuples declared apart are two types,
	/// whatever their members are.
	bool same_type(size_t a, size_t b) const;
	bool empty() const { return resolved_.empty(); }

	/// A printed flattened spec has lost its type declarations. Dotted
	/// names in it must read back even in a session that knows other types.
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
	// Only the declaration owns the members, even through a chain of
	// aliases. Two links per level can double the flat list at each step.
	struct tuple_type {
		std::vector<adt_level_member<node>> level_members;
		// Empty until first asked for: every tuple has a member.
		mutable layout flat{};
		// Saturated counts bound the storage needed before flattening.
		uint64_t leaves = 0, path_names = 0;
		void append(adt_level_member<node> m,
			const std::unordered_map<size_t, tuple_type>& types);
		uint64_t members_bytes() const;
	};

	std::unordered_map<size_t, resolved_type> resolved_;
	std::unordered_map<size_t, tuple_type> tuples_;
	std::unordered_map<size_t, std::shared_ptr<const stream_layout<node>>> stream_pins_;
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
