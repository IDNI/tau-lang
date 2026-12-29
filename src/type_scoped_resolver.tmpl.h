// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TYPE_SCOPED_RESOLVER_TMPL_H__
#define __IDNI__TAU__TYPE_SCOPED_RESOLVER_TMPL_H__

#include <map>
#include <memory>
#include <vector>
#include <ranges>
#include <limits.h>

#include "tau_tree.h"
#include "union_find.h"
#include "ba_types.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "resolver"

namespace idni::tau_lang {

template<NodeType node>
void type_scoped_resolver<node>::open(const subtree_map<node, typename type_scoped_resolver<node>::type_id>& elements) {
	scoped.open();
	for (auto [n, tid] : elements) {
		auto element = scoped.push(n);
		type_ids.emplace(element, tid);
	}
}

template<NodeType node>
std::optional<typename type_scoped_resolver<node>::scope_error> type_scoped_resolver<node>::close() {
	return scoped.close();
}

template<NodeType node>
typename type_scoped_resolver<node>::element type_scoped_resolver<node>::insert(tref n) {
	return scoped.insert(n);
}

template<NodeType node>
typename type_scoped_resolver<node>::type_id type_scoped_resolver<node>::type_id_of(tref n) {
	auto root = scoped.root(scoped.insert(n));
	if(auto it = type_ids.find(root); it != type_ids.end())
		return it->second;
	 // has no type info, type as untyped
	return type_ids.emplace(root, untyped_type_id<node>()).first->second;
}

template<NodeType node>
typename type_scoped_resolver<node>::scope type_scoped_resolver<node>::scope_of(tref n) {
	auto element = scoped.insert(n);
	return element.first;
}

template<NodeType node>
std::variant<size_t, inference_error> type_scoped_resolver<node>::assign(tref n, typename type_scoped_resolver<node>::type_id tid) {
	auto element = scoped.insert(n);
	auto root = scoped.root(element);
	if (auto it = type_ids.find(root); it != type_ids.end()) {
		auto merged_tid = unify<node>(it->second, tid);
		if (!merged_tid.has_value()) // conflicting or invalid type id
			return inference_error{n, it->second, tid,
				std::move(merged_tid).report()};
		if (it->second != merged_tid.value()) scoped.note_change(root.first);
		return it->second = merged_tid.value();
	}
	// Store under the ROOT -- type_id_of looks the root up, so a type
	// attached to a non-root member would be silently invisible.
	type_ids.insert_or_assign(root, tid);
	scoped.note_change(root.first);
	return tid;
}

template<NodeType node>
std::variant<size_t, inference_error> type_scoped_resolver<node>::merge(tref a, tref b) {
	auto type_a = type_id_of(a);
	auto type_b = type_id_of(b);
	auto merged = unify<node>(type_a, type_b);
	if (!merged.has_value()) // conflicting or invalid type id
		return inference_error{a, type_a, type_b, std::move(merged).report()};
	const element ra = scoped.root(scoped.insert(a)), rb = scoped.root(scoped.insert(b));
	const element new_root = scoped.uf.merge(ra, rb);
	if (ra != rb) {
		// An outer class that gains a name of an inner scope is changed for
		// the outer one only by a new type.
		scoped.note_change(std::max(ra.first, rb.first));
		if (auto other = defaults.extract(ra == new_root ? rb : ra); other)
			defaults.try_emplace(new_root, other.mapped());
	}
	if (merged.value() != (ra == new_root ? type_a : type_b))
		scoped.note_change(new_root.first);
	type_ids.insert_or_assign(new_root, merged.value());
	return merged.value();
}

template<NodeType node>
std::variant<size_t, inference_error> type_scoped_resolver<node>::merge(const trefs& ts) {
	if (ts.empty()) return untyped_type_id<node>();
	if (ts.size() < 2) return type_id_of(ts[0]);
	size_t type_id = type_id_of(ts[0]);
	// the element whose set last changed the merged type: a conflict names
	// it beside the element that conflicts
	tref source = ts[0];
	for (size_t i = 1; i < ts.size(); ++i) {
		auto res = merge(ts[0], ts[i]);
		if (auto* e = std::get_if<inference_error>(&res))
			return inference_error{ts[i], type_id_of(ts[0]),
				type_id_of(ts[i]), std::move(e->detail), source};
		const size_t merged = std::get<size_t>(res);
		if (merged != type_id) source = ts[i];
		type_id = merged;
	}
	return type_id;
}

template<NodeType node>
subtree_map<node, typename type_scoped_resolver<node>::type_id> type_scoped_resolver<node>::current_types() {
	subtree_map<node, typename type_scoped_resolver<node>::type_id> current_types;
	// Read the innermost scope's own list: scanning every element of the
	// union-find made each scope close cost the size of all scopes so far,
	// the closed ones included. type_id_of finds each element already in
	// this scope, so it adds none while the list is read.
	for (tref v : scoped.innermost_members())
		current_types[v] = type_id_of(v);
	return current_types;
}

template<NodeType node>
subtree_map<node, typename type_scoped_resolver<node>::type_id> type_scoped_resolver<node>::all_types() {
	subtree_map<node, typename type_scoped_resolver<node>::type_id> all_types;
	// Every scope's entries, closed ones included (the per-scope lists
	// keep the active scopes only). A node held by several scopes is
	// typed once: type_id_of resolves it by the innermost active scope,
	// whichever entry it was reached through, so a second call gives the
	// same id.
	for (auto [scoped_var, _] : scoped.uf)
		if (!all_types.contains(scoped_var.second))
			all_types.emplace(scoped_var.second,
				type_id_of(scoped_var.second));
	return all_types;
}

#ifdef DEBUG

template<NodeType node>
std::ostream& type_scoped_resolver<node>::dump(std::ostream& os) {
	os << "scopes: ";
	for (auto scope: scoped.scopes)
		os << scope << ", ";
	os << "\n";
	for (auto [e,_]: scoped.uf) {
		auto type = type_ids.at(e);
		os << "\tscope: " << e.first << ", tref: " << LOG_FM(e.second)
			<< ", type: " << ba_types<node>::name_or_invalid(type) << "\n";
	}
	return os;
}

template<NodeType node>
std::string type_scoped_resolver<node>::dump_to_str() {
	std::stringstream ss;
	return dump(ss), ss.str();
}

#endif // DEBUG

// Helper functions

namespace type_scoped_resolver_detail {

// Each overload pair of the helpers below takes its typeables maps either
// as the values of a map keyed by node kind or as a list; both forward
// here with a range of those maps.

template<NodeType node, typename maps_t>
std::optional<inference_error> insert(type_scoped_resolver<node>& resolver, const maps_t& maps) {
	for (const auto& typeables : maps)
		for (const auto& [t, type] : typeables) {
			resolver.insert(t);
			if (auto assigned = resolver.assign(t, type); std::holds_alternative<inference_error>(assigned)) return std::get<inference_error>(assigned);
		}
	return std::nullopt;
}

template<NodeType node, typename maps_t>
void open(type_scoped_resolver<node>& resolver, const maps_t& maps) {
	subtree_map<node, size_t> scoped;
	for (const auto& typeables : maps)
		for (const auto& [t, type] : typeables)
			scoped[t] = type;
	resolver.open(scoped);
}

template<NodeType node, typename maps_t>
std::variant<size_t, inference_error> merge(type_scoped_resolver<node>& resolver, const maps_t& maps) {
	trefs mergeables;
	for (const auto& typeables : maps)
		for (const auto& [t, _] : typeables)
			mergeables.push_back(t);
	return resolver.merge(mergeables);
}

} // namespace type_scoped_resolver_detail

template<NodeType node>
std::optional<inference_error> insert(type_scoped_resolver<node>& resolver, const std::map<size_t, subtree_map<node, size_t>>& types) {
	return type_scoped_resolver_detail::insert<node>(resolver, types | std::views::values);
}

template<NodeType node>
std::optional<inference_error> insert(type_scoped_resolver<node>& resolver, const std::initializer_list<subtree_map<node, size_t>>& types) {
	return type_scoped_resolver_detail::insert<node>(resolver, types);
}

template<NodeType node>
void open(type_scoped_resolver<node>& resolver, const std::initializer_list<trefs>& ns, size_t type) {
	subtree_map<node, size_t> scoped;
	for (const auto& typeables : ns)
		for (auto t : typeables)
			scoped[t] = type;
	return resolver.open(scoped);
}

template<NodeType node>
void open(type_scoped_resolver<node>& resolver, const std::initializer_list<trefs>& ns, tref type) {
	auto type_id = ba_types<node>::id(type);
	return open<node>(resolver, ns, type_id);
}

template<NodeType node>
void open(type_scoped_resolver<node>& resolver, const std::map<size_t, subtree_map<node, size_t>>& types) {
	type_scoped_resolver_detail::open<node>(resolver, types | std::views::values);
}

template<NodeType node>
void open(type_scoped_resolver<node>& resolver, const std::initializer_list<subtree_map<node, size_t>>& types) {
	type_scoped_resolver_detail::open<node>(resolver, types);
}

template<NodeType node>
std::variant<size_t, inference_error> open_same_type(type_scoped_resolver<node>& resolver, const std::map<size_t, subtree_map<node, size_t>>& types,
		size_t default_type) {
	subtree_set<node> keys;
	size_t inferred_type = default_type;
	for (const auto& [_, typeables] : types) {
		for (const auto& [typeable, type] : typeables) {
			auto unified = unify<node>(inferred_type, type);
			if (!unified.has_value())
				return inference_error{typeable, inferred_type, type,
					std::move(unified).report()};
			else inferred_type = unified.value();
			keys.insert(typeable);
		}
	}
	// Open a scope, as the callers (the functional rec_relation and
	// fixpoint-fallback branches of infer_ba_types) require: both close() it
	// on leave. Assigning into the current scope would leak a functional
	// definition's argument types into the surrounding (global) scope, so
	// an unrelated later use of the same variable name would inherit them.
	subtree_map<node, size_t> scoped;
	for (auto t : keys) scoped[t] = inferred_type;
	resolver.open(scoped);
	return inferred_type;
}

template<NodeType node>
std::variant<size_t, inference_error> merge(type_scoped_resolver<node>& resolver, const std::initializer_list<subtree_map<node, size_t>>& types) {
	return type_scoped_resolver_detail::merge<node>(resolver, types);
}

template<NodeType node>
std::variant<size_t, inference_error> merge(type_scoped_resolver<node>& resolver, const std::map<size_t, subtree_map<node, size_t>>& types) {
	return type_scoped_resolver_detail::merge<node>(resolver, types | std::views::values);
}

template<NodeType node>
std::variant<size_t, inference_error> unify(const std::map<size_t, subtree_map<node, size_t>>& types, size_t default_type) {
	auto unified_type = default_type;
	for (auto [_, typeables] : types) {
		for (auto [typeable, type] : typeables) {
			if (auto unified = unify<node>(unified_type, type); unified.has_value()) {
				unified_type = unified.value();
			} else return inference_error{ typeable, unified_type, type, // conflicting or invalid type id
				std::move(unified).report() };
		}
	}
	return unified_type;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TYPE_SCOPED_RESOLVER_TMPL_H__
