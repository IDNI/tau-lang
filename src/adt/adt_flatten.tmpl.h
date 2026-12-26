// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
#define __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "adt_flatten.h"
#include "global_limits.h"
#include "parse_error_hint.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "adt"

namespace idni::tau_lang {

// A stream and a variable with the same spelling are distinct names.
// All offsets of the stream have the same type.
using adt_scope_key = std::pair<size_t, bool>;

struct adt_scope_entry {
	size_t adt_sid = 0;
	bool is_binder = false;
	bool hides = false; // a scalar or untyped binder hides any outer tuple
	std::vector<size_t> binder_path{}; // ex x.a binds only that member
	size_t conflict = 0;

	bool valid(auto& report, adt_scope_key key) const {
		if (!conflict) return true;
		report.error(code::type_error, "conflicting type annotations for a variable",
			{{label::name, dict(key.first)}, {label::type_name, dict(conflict)},
			 {label::expected, dict(adt_sid)}});
		return false;
	}
};

using adt_scope = std::map<adt_scope_key, adt_scope_entry>;

struct adt_scope_stack {
	std::vector<adt_scope> open;
	std::map<tref, adt_scope_entry> binders;
	std::set<tref> applied;

	const adt_scope_entry* lookup(adt_scope_key key) const {
		for (auto it = open.rbegin(); it != open.rend(); ++it)
			if (auto f = it->find(key); f != it->end()) return &f->second;
		return nullptr;
	}
};

// Restore the enclosing scopes on every exit, including a command limit.
struct adt_restore_scopes {
	adt_scope_stack& scopes;
	size_t depth = scopes.open.size();
	~adt_restore_scopes() { scopes.open.resize(depth); }
};

// First direct child of n with nonterminal nt, or nullptr if none.
template <NodeType node>
tref adt_flatten_find_child(tref n, size_t nt) {
	using tau = tree<node>;
	for (tref c : tau::get(n).children())
		if (tau::get(c).is(nt)) return c;
	return nullptr;
}

// The scope key of a variable's head (var_name/io_var/uconst_name),
// ignoring an io_var's offset, so that e.g. `x` and `x.a` (and `p[t]` and
// `p[t-1]`) share one scope entry.
template <NodeType node>
adt_scope_key adt_flatten_var_key(tref head) {
	using tau = tree<node>;
	const auto& t = tau::get(head);
	if (t.is(tau::io_var))
		return { tau::get(t.first()).get_string_id(), true };
	return { t.get_string_id(), false };
}

// Spelling of a variable head's scope key (see adt_flatten_var_key).
template <NodeType node>
std::string adt_flatten_head_str(tref head) {
	return dict(adt_flatten_var_key<node>(head).first);
}

// What an annotation names in a conflict message: a constant, or a variable
// (a stream included).
template <NodeType node>
std::string adt_flatten_head_kind(tref head) {
	using tau = tree<node>;
	return tau::get(head).is(tau::uconst_name)
		? "an uninterpreted constant" : "a variable";
}

// Dotted description of a `variable` node (head + member_path, ignoring any
// `typed` child) for error messages -- e.g. `x` or `l.p.a`.
template <NodeType node>
std::string adt_flatten_describe_var(tref var_node) {
	using tau = tree<node>;
	std::string s = adt_flatten_head_str<node>(tau::get(var_node).first());
	if (tref mp = adt_flatten_find_child<node>(var_node, tau::member_path); mp)
		for (tref c : tau::get(mp).children())
			s += "." + tau::get(c).get_string();
	return s;
}

// The content of a term for a message: a variable without its type.
template <NodeType node>
std::string adt_flatten_describe(tref content) {
	using tau = tree<node>;
	return tau::get(content).is(tau::variable)
		? adt_flatten_describe_var<node>(content)
		: truncate_for_message(tau::get(content).to_str());
}

// A missing annotation names no declared type.
template <NodeType node>
size_t adt_type_name(tref typed) {
	using tau = tree<node>;
	tref type = typed ? adt_flatten_find_child<node>(typed, tau::type) : nullptr;
	return type ? static_cast<size_t>(tau::get(type).data()) : 0;
}

inline std::string adt_member_name(std::string name, std::span<const size_t> path) {
	for (size_t sid : path) name += "." + dict(sid);
	return name;
}

template <NodeType node>
tref adt_flatten_build_flat_var(tref head, const std::string& name,
		tref base_type, bool with_type);

// A member is identified by the path below the selected prefix. Both
// l.p and r.q can have members a and b. The registry keeps the paths
// alive throughout the rewrite, including those of earlier declarations.
// A member of a written tuple `(x, y)` and a value of a transformation are a
// rewritten term instead, with a place but no name.
struct adt_field {
	std::span<const size_t> path;
	tref base_type;
	tref term = nullptr;
};

template <NodeType node>
struct adt_resolution {
	using tau = tree<node>;
	tref head = nullptr;
	tref alias_target = nullptr;
	bool locally_typed = false;
	bool is_bound = false;
	std::string flat_name; // name through the selected prefix
	tref base_type = nullptr;
	std::vector<adt_field> members;
	size_t arguments = 0; // the n of a whole variable of type bf<B>[n->k], k > 1

	// A 0 or 1 takes its type from its neighbour in an equality with a
	// variable. Between constants and in a call it carries the member type.
	tref constant = nullptr;
	size_t constant_type = 0;
	tref broadcast = nullptr;

	// By position. Two names, and two types, must be the same.
	bool matches(const auto& other, size_t* difference = nullptr) const {
		if (members.size() != other.size()) return false;
		for (size_t i = 0; i < members.size(); ++i) {
			if ((members[i].path.empty() || other[i].path.empty()
					|| std::ranges::equal(members[i].path, other[i].path))
				&& (!members[i].base_type || !other[i].base_type
					|| is_same_ba_type<node>(members[i].base_type,
						other[i].base_type)))
				continue;
			if (difference) *difference = i;
			return false;
		}
		return true;
	}

	void take_members(const auto& fields) {
		members.reserve(fields.size());
		for (const auto& m : fields) members.push_back({ m.path, m.base_type });
	}

	// Only calls match by name. Usually the definition and the argument
	// still have the same order, so no index is needed.
	bool in_formal_order(const std::vector<adt_formal_member<node>>& layout) {
		if (members.size() != layout.size()) return false;
		if (matches(layout)) return true;
		auto less = [](auto a, auto b) { return std::ranges::lexicographical_compare(a, b); };
		std::map<std::span<const size_t>, adt_field, decltype(less)> by_path;
		for (auto m : members) by_path.emplace(m.path, m);
		for (size_t i = 0; i < layout.size(); ++i) {
			auto it = by_path.find(layout[i].path);
			if (it == by_path.end()) return false;
			members[i] = it->second;
		}
		return matches(layout);
	}

	bool plain_variable() const {
		return head && !alias_target && !base_type && members.empty()
			&& !tau::get(head).is(tau::uconst_name);
	}

	tref variable(adt_field m, bool bind) const {
		return adt_flatten_build_flat_var<node>(head,
			adt_member_name(flat_name, m.path), m.base_type, bind || !is_bound);
	}

	// The member at the place i, for a message and as a term. Each side of an
	// equation is asked for its own: the member of one says nothing of the other.
	std::string shown(size_t i) const {
		const adt_field& m = members[i];
		return m.term ? truncate_for_message(tau::get(m.term).to_str())
			: adt_member_name(flat_name, m.path);
	}

	tref term(size_t i, bool bind = false) const {
		if (broadcast) return broadcast;
		const adt_field& m = members[i];
		if (m.term) return m.term;
		return tau::get(tau::bf, constant
			? tau::get(tau::get(constant).get_type(), m.base_type)
			: variable(m, bind));
	}
};

/**
 * Resolve @p var_node's ADT type (from its own `typed` child, or from the
 * scope stack) and, if it names a tuple type, resolve its member path (empty
 * path = the whole tuple) against the registry. Returns a report carrying an
 * error on: member access with no known ADT type in scope, member access
 * through a non-tuple (alias or past a leaf), or an unknown member.
 */
template <NodeType node>
result<adt_resolution<node>> adt_resolve_var(tref var_node,
		const adt_registry<node>& reg, const adt_scope_stack& scopes)
{
	using tau = tree<node>;

	result<adt_resolution<node>> rep;
	adt_resolution<node> r;
	r.head = tau::get(var_node).first();
	const auto key = adt_flatten_var_key<node>(r.head);
	const auto* entry = scopes.lookup(key);
	tref path = adt_flatten_find_child<node>(var_node, tau::member_path);
	tref typed = adt_flatten_find_child<node>(var_node, tau::typed);
	const size_t annotation = adt_type_name<node>(typed);
	// A type after a path belongs to the selected member. Only an
	// annotation on the head itself can override a scope entry.
	r.locally_typed = !path && typed && reg.defines(annotation);
	const size_t adt_sid = r.locally_typed ? annotation
		: entry && !entry->hides ? entry->adt_sid : 0;
	auto conflict = [&] {
		return rep.with_error(code::type_error,
			"conflicting type annotations for " + adt_flatten_head_kind<node>(r.head),
			{{label::name, dict(key.first)}});
	};
	// An earlier stream keeps its layout even if the name now denotes
	// a scalar. An explicit annotation must still name the same tuple.
	const auto* pinned = key.second ? reg.stream_members(key.first, adt_sid) : nullptr;
	if (key.second && r.locally_typed && reg.stream_type(key.first)
		&& (!pinned || !reg.is_tuple(adt_sid))) return conflict();
	if (entry && !path && typed && (pinned || reg.is_tuple(adt_sid))
		&& (entry->hides || !r.locally_typed)) return conflict();

	if (!adt_sid) {
		// A dotted name printed by an earlier command reads back as
		// one name unless this specification declares types of its own.
		if (!path) return rep.with_value(std::move(r));
		if (reg.declares_locally())
			return rep.with_error(code::type_error,
				"a member is read of a variable that has no tuple type: "
				"write the type where the variable is bound, as in "
				"`ex x:K ...`, or, for a free variable, beside the "
				"member, as in `x:K = x && x.a = 0`",
				{{label::value, dict(key.first)}});
		if (reg.is_tuple(annotation)) {
			std::string named = adt_flatten_describe_var<node>(var_node);
			if (tau::get(r.head).is(tau::uconst_name))
				named = "<" + named.insert(dict(key.first).size(), ">");
			return rep.with_error(code::type_error,
				"a member of a variable that has no tuple type here "
				"is given a tuple type: the type after a member is "
				"that of the member, and the type of the tuple is "
				"written beside the variable, as in `x:K = x`",
				{{label::value, named},
				 {label::type_name, dict(annotation)}});
		}
		return rep.with_value(std::move(r));
	}
	if (!pinned && reg.is_alias(adt_sid)) {
		if (path)
			return rep.with_error(code::type_error,
				"the variable has no members: its type is a name for a type "
				"of values, not a tuple",
				{{label::value, dict(key.first)}, {label::type_name, dict(adt_sid)}});
		r.alias_target = reg.alias_target(adt_sid);
		return rep.with_value(std::move(r));
	}

	std::vector<size_t> prefix;
	if (path) for (tref c : tau::get(path).children())
		prefix.push_back(tau::get(c).get_string_id());
	r.is_bound = !r.locally_typed && entry && entry->is_binder
		&& entry->binder_path.size() <= prefix.size()
		&& std::equal(entry->binder_path.begin(), entry->binder_path.end(), prefix.begin());
	r.flat_name = adt_member_name(dict(key.first), prefix);
	const auto& mems = pinned ? *pinned : reg.members(adt_sid);
	if (!path) {
		r.take_members(mems);
		r.arguments = reg.arguments(adt_sid);
	} else {
		const auto selected = pinned ? reg.stream_members_with_prefix(key.first, prefix)
			: reg.members_with_prefix(adt_sid, prefix);
		if (selected.empty()) {
			// At the longest matching prefix, list the possible next
			// names once each in declaration order.
			size_t depth = 0;
			std::set<size_t> seen;
			std::string expected;
			for (const auto& m : mems) {
				auto mismatch = std::ranges::mismatch(m.path, prefix);
				if (mismatch.in1 == m.path.end())
					return rep.with_error(code::type_error,
						"the member holds a value, not a tuple: "
						"it has no members of its own",
						{{label::value, adt_member_name(dict(key.first), m.path)}});
				size_t k = static_cast<size_t>(mismatch.in2 - prefix.begin());
				if (k < depth) continue;
				if (k > depth) {
					depth = k;
					seen.clear();
					expected.clear();
				}
				if (seen.insert(*mismatch.in1).second)
					expected += (expected.empty() ? "" : ", ") + dict(*mismatch.in1);
			}
			return rep.with_error(code::type_error, "unknown member in a tuple type",
				{{label::value, dict(key.first) + "." + dict(prefix[depth])},
				 {label::type_name, dict(adt_sid)},
				 {label::expected, truncate_for_message(expected)}});
		}
		// A leaf has no descendants, so it is the only candidate.
		if (selected.front()->path.size() == prefix.size())
			r.base_type = selected.front()->base_type;
		else {
			r.members.reserve(selected.size());
			for (auto* m : selected)
				r.members.push_back({ std::span(m->path).subspan(prefix.size()), m->base_type });
		}
	}

	if (!path && pinned && r.locally_typed && !r.matches(reg.members(adt_sid)))
		return conflict();
	if (!path || !annotation) return rep.with_value(std::move(r));

	if (r.base_type) {
		tref ann = reg.is_alias(annotation) ? reg.alias_target(annotation) : typed;
		if (!reg.is_tuple(annotation) && unify<node>(ann, r.base_type))
			return rep.with_value(std::move(r));
	} else if (reg.is_tuple(annotation) && r.matches(reg.members(annotation)))
		return rep.with_value(std::move(r));

	auto type_str = [](tref type) {
		std::string s = tau::get(type).to_str();
		return s.erase(0, s.find_first_not_of(": "));
	};
	std::string expected = r.base_type ? type_str(r.base_type) : "a tuple of ";
	for (size_t i = 0; i < r.members.size(); ++i)
		expected += (i ? ", " : "") + adt_member_name(r.flat_name, r.members[i].path);
	return rep.with_error(code::type_error,
		"the annotation of a member differs from its declared type",
		{{label::value, r.flat_name}, {label::type_name, type_str(typed)},
		 {label::expected, truncate_for_message(expected)}});
}

// The offset is part of the occurrence. The path goes in the name so
// stream lookup can distinguish p[t].a from p[t].b after canonization.
// An uninterpreted constant keeps its namespace and stays a constant.
template <NodeType node>
tref adt_flatten_build_flat_var(tref head, const std::string& name,
		tref base_type, bool with_type)
{
	using tau = tree<node>;
	tref head_node;
	if (head && tau::get(head).is(tau::io_var)) {
		trefs kids = tau::get(head).get_children();
		kids.front() = tau::build_var_name(name);
		head_node = tau::get(tau::io_var, kids);
	} else if (head && tau::get(head).is(tau::uconst_name)) {
		head_node = tau::get(tau::uconst_name,
			name.find(':') != std::string::npos ? name : ":" + name);
	} else {
		head_node = tau::build_var_name(name);
	}
	return with_type ? tau::get(tau::variable, head_node, base_type)
			  : tau::get(tau::variable, head_node);
}

// Visit each occurrence in source order. Its annotation belongs to the
// innermost quantifier of the name, or to the enclosing definition or
// formula. A conflict on a bound name is reported when that quantifier
// opens, after the checks in the enclosing scope.
template <NodeType node>
result<bool> adt_flatten_collect_local_walk(tref root, const adt_registry<node>& reg,
		adt_scope& local, adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<bool> r;
	std::map<adt_scope_key, trefs> bound;
	// At scope exit a call of the bound name belongs to the body if
	// its number reaches first_call. Nested binders can share a name.
	std::map<size_t, size_t> last_call;
	size_t next_call = 1;
	struct item { tref n; size_t first_call = 0; };
	std::vector<item> todo;
	if (root) todo.push_back({ root });
	while (!todo.empty()) {
		auto [n, first_call] = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (first_call) {
			auto key = adt_flatten_var_key<node>(t.first());
			auto& active = bound[key];
			auto it = last_call.find(key.first);
			if (it != last_call.end() && it->second >= first_call)
				scopes.applied.insert(active.back());
			active.pop_back();
			if (active.empty()) bound.erase(key);
			continue;
		}
		poll_limits();
		if (t.is(tau::rec_relation)) continue;
		if (is_logical_or_functional_quant<node>(n)) {
			tref v = t.first();
			if (tau::get(v).is(tau::variable)) {
				bound[adt_flatten_var_key<node>(tau::get(v).first())].push_back(n);
				todo.push_back({ v, next_call });
			}
		} else if (!bound.empty() && t.is(tau::bf_ref) && t.has_child()
			&& t[0].is(tau::ref) && t[0].has_child() && t[0][0].is(tau::sym))
			last_call[t[0][0].get_string_id()] = next_call++;
		const bool stream = t.is(tau::input_def) || t.is(tau::output_def);
		if (!stream && !t.is(tau::variable)) {
			auto kids = t.get_children();
			for (auto it = kids.rbegin(); it != kids.rend(); ++it)
				todo.push_back({ *it });
			continue;
		}
		// An annotation after a path types the member itself.
		tref typed = adt_flatten_find_child<node>(n, tau::typed);
		if (!typed || adt_flatten_find_child<node>(n, tau::member_path)) continue;
		const size_t type = adt_type_name<node>(typed);
		if (!reg.defines(type)) continue;
		auto key = adt_flatten_var_key<node>(t.first());
		if (stream) key.second = true;
		auto it = bound.find(key);
		tref binder = it == bound.end() ? nullptr : it->second.back();
		auto& e = binder ? scopes.binders[binder] : local[key];
		if (!e.adt_sid) e.adt_sid = type;
		else if (!e.conflict && !reg.same_type(e.adt_sid, type)) e.conflict = type;
		if (!binder && !e.valid(r, key)) return r;
	}
	return r.with_value(true);
}

// -----------------------------------------------------------------------------
// Pass 2: bottom-up rewrite.

template <NodeType node>
result<tref> adt_flatten_rewrite(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, io_context<node>* ctx);

// Where no tuple type reaches, the printed forms x.a, o[t].a and
// <:c>.a each name a single variable, stream or constant again.
template <NodeType node>
tref adt_flatten_fold_uconst_member(tref var_node) {
	using tau = tree<node>;
	if (!adt_flatten_find_child<node>(var_node, tau::member_path)) return var_node;
	tref head = tau::get(var_node).first();
	if (!is<node>(head, { tau::uconst_name, tau::io_var, tau::var_name }))
		return var_node;
	tref typed = adt_flatten_find_child<node>(var_node, tau::typed);
	return adt_flatten_build_flat_var<node>(head,
		adt_flatten_describe_var<node>(var_node), typed, typed != nullptr);
}

// adt_flatten_fold_uconst_member over every variable of @p spec, for a spec
// no type reaches.
template <NodeType node>
tref adt_flatten_fold_uconst_members(tref spec) {
	using tau = tree<node>;
	subtree_map<node, tref> folded;
	for (tref v : tau::get(spec).select_all(is<node, tau::variable>))
		if (tref f = adt_flatten_fold_uconst_member<node>(v); f != v)
			folded.emplace(v, f);
	return folded.empty() ? spec : rewriter::replace<node>(spec, folded);
}

// @p n with an alias in its `typed` child replaced by the base type.
template <NodeType node>
tref adt_flatten_rewrite_constant(tref n, const adt_registry<node>& reg);

// The binder keeps the annotation of a printed member as written.
// Elsewhere an alias after a dotted name denotes its base type.
template <NodeType node>
tref adt_scalar_variable(tref v, const adt_resolution<node>& res,
		const adt_registry<node>& reg, bool binder)
{
	using tau = tree<node>;
	if (res.base_type)
		return adt_flatten_build_flat_var<node>(res.head, res.flat_name,
			res.base_type, binder || !res.is_bound);
	if (res.alias_target) return res.locally_typed
		? tau::get(tau::variable, res.head, res.alias_target) : v;
	return adt_flatten_fold_uconst_member<node>(
		binder ? v : adt_flatten_rewrite_constant<node>(v, reg));
}

// The refusal of a tuple that is an operand, or stands where a value does.
template <NodeType node>
result<tref> adt_tuple_out_of_place(tref n) {
	using tau = tree<node>;
	return result<tref>{}.with_error(code::type_error,
		"tuple-typed term used outside an equality or quantifier context: "
		"no operation takes tuples, only = and !=, a function and "
		"another tuple", {{label::value, adt_flatten_describe<node>(n)}});
}

template <NodeType node>
result<tref> adt_flatten_rewrite_variable(tref n,
		const adt_registry<node>& reg, const adt_scope_stack& scopes)
{
	result<tref> r;
	TAU_TRY(auto res, adt_resolve_var<node>(n, reg, scopes));
	if (!res.members.empty()) return adt_tuple_out_of_place<node>(n);
	return r.with_value(adt_scalar_variable<node>(n, res, reg, false));
}

// The transformation that the term @p n applies, with its k functions as the
// members, or no members: `f(x)` names it, and in `f:T(x)`, a product marked as an
// application, it is the first factor.
template <NodeType node>
result<adt_resolution<node>> adt_resolve_applied(tref n,
		const adt_registry<node>& reg, const adt_scope_stack& scopes)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref f = nullptr;
	if (t.is(tau::bf_and)) {
		if (t.data() == second_order::adjacent_product
			&& t[0].child_is(tau::variable)) f = t[0].first();
	} else if (t.is(tau::bf_ref) && t.child_is(tau::ref) && t[0].child_is(tau::sym)
		&& scopes.lookup({ t[0][0].get_string_id(), false }))
		f = t.children_size() > 1 ? t.second()
			: tau::get(tau::variable, tau::build_var_name(t[0][0].get_string()));
	result<adt_resolution<node>> r;
	if (f) {
		TAU_TRY(auto applied, adt_resolve_var<node>(f, reg, scopes));
		if (applied.arguments) return r.with_value(std::move(applied));
	}
	return r.with_value(adt_resolution<node>{});
}

// Whether the term @p n has members.
template <NodeType node>
result<bool> adt_is_tuple(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<bool> r;
	const auto& t = tau::get(n);
	if (t.is(tau::bf_tuple) || (!t.is(tau::variable) && reg.is_tuple(
		adt_type_name<node>(adt_flatten_find_child<node>(n, tau::typed)))))
			return r.with_value(true); // (x, y), 0:P
	TAU_TRY(auto term, t.is(tau::variable) ? adt_resolve_var<node>(n, reg, scopes)
		: adt_resolve_applied<node>(n, reg, scopes));
	return r.with_value(!term.members.empty());
}

// `f:T(x)` as the call that `f:T(x, y)` is. The parser marks it as a product; it stays
// one, for the linker of functions, unless f or x is a tuple.
template <NodeType node>
result<tref> adt_flatten_as_call(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(n);
	if (!t.is(tau::bf_and) || !(t.data() & second_order::adjacent_product)
		|| !t[0].child_is(tau::variable)) return r.with_value(n);
	// `f:T(x)'` is marked at the product of f and x'
	const size_t complements = t.data() / second_order::outer_complement;
	tref arg = t.second(), f = t[0].first();
	for (size_t i = 0; i < complements; ++i) arg = tau::get(arg)[0].first();
	TAU_TRY(bool tuple, adt_is_tuple<node>(tau::get(arg).first(), reg, scopes));
	TAU_TRY(auto applied, adt_resolve_var<node>(f, reg, scopes));
	if (!tuple && !applied.arguments) return r.with_value(n);
	trefs parts{ tau::get(tau::ref,
		tau::build_sym(adt_flatten_describe_var<node>(f)),
		tau::get(tau::ref_args, tau::get(tau::ref_arg, arg))) };
	// beside a call the variable stands for its type only
	if (applied.members.empty())
		f = adt_scalar_variable<node>(f, applied, reg, false);
	if (adt_flatten_find_child<node>(f, tau::typed)) parts.push_back(f);
	tref call = tau::get(tau::bf, tau::get(tau::bf_ref, parts));
	for (size_t i = 0; i < complements; ++i)
		call = tau::get(tau::bf, tau::get(tau::bf_neg, call));
	return r.with_value(tau::get(call).first());
}

template <NodeType node>
result<tref> adt_flatten_rewrite_ref(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style, io_context<node>* ctx);

// The members of a term: those of a variable of a tuple type, of a written tuple and
// of the value of a transformation; a term with none is one value, left to its
// caller. The type of a constant 0 or 1 is read lazily, once the context admits a
// tuple constant.
template <NodeType node>
result<adt_resolution<node>> adt_resolve_term(tref content,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	if (content && tau::get(content).is(tau::variable))
		return adt_resolve_var<node>(content, reg, scopes);
	result<adt_resolution<node>> r;
	adt_resolution<node> term;
	if (!content) return r.with_value(std::move(term));
	const auto& t = tau::get(content);
	if (t.is(tau::bf_f) || t.is(tau::bf_t)) {
		term.constant = content;
		size_t id = adt_type_name<node>(adt_flatten_find_child<node>(content, tau::typed));
		if (reg.is_tuple(id)) term.constant_type = id;
		return r.with_value(std::move(term));
	}
	if (t.is(tau::bf_tuple)) {
		for (tref c : t.children()) {
			TAU_TRY(auto part, adt_resolve_term<node>(tau::get(c).first(),
				reg, scopes, ctx));
			if (part.constant_type)
				part.take_members(reg.members(part.constant_type));
			for (size_t i = 0; i < part.members.size(); ++i)
				term.members.push_back({ {}, part.members[i].base_type,
					part.term(i) });
			if (!part.members.empty()) continue;
			TAU_TRY(tref one, adt_flatten_rewrite<node>(c, reg, scopes, ctx));
			term.members.push_back({ {}, nullptr, one });
		}
		return r.with_value(std::move(term));
	}
	TAU_TRY(auto f, adt_resolve_applied<node>(content, reg, scopes));
	if (f.members.empty()) return r.with_value(std::move(term));
	TAU_TRY(tref call, adt_flatten_as_call<node>(content, reg, scopes));
	TAU_TRY(tref ref, adt_flatten_rewrite_ref<node>(tau::get(call).first(),
		reg, scopes, false, ctx));
	trefs parts = tau::get(ref).get_children();
	const size_t given = tau::get(adt_flatten_find_child<node>(ref,
		tau::ref_args)).children_size();
	if (given != f.arguments)
		return r.with_error(code::type_error, f.flat_name + " takes "
			+ std::to_string(f.arguments) + " argument(s), but is applied to "
			+ std::to_string(given), {{label::value,
				truncate_for_message(tau::get(content).to_str())}});
	for (size_t i = 0; i < f.members.size(); ++i) {
		parts.front() = tau::build_sym(f.shown(i));
		trefs one{ tau::get(tau::ref, parts) };
		if (!f.is_bound) one.push_back(f.variable(f.members[i], true));
		term.members.push_back({ {}, nullptr,
			tau::get(tau::bf, tau::get(tau::bf_ref, one)) });
	}
	return r.with_value(std::move(term));
}

// A binder of x hides an outer x even without a type. A binder of
// x.a leaves the other members of x free.
template <NodeType node>
void adt_flatten_bind(tref var, const adt_registry<node>& reg,
		adt_scope& local)
{
	using tau = tree<node>;
	if (!tau::get(var).is(tau::variable)) return;
	tref head = tau::get(var).first();
	auto key = adt_flatten_var_key<node>(head);
	auto it = local.find(key);
	if (tref mp = adt_flatten_find_child<node>(var, tau::member_path)) {
		if (it == local.end()) return;
		it->second.is_binder = true;
		for (tref c : tau::get(mp).children())
			it->second.binder_path.push_back(tau::get(c).get_string_id());
		return;
	}
	tref typed = adt_flatten_find_child<node>(var, tau::typed);
	if (it != local.end() && it->second.adt_sid
		&& (!typed || reg.defines(adt_type_name<node>(typed))))
		it->second.is_binder = true;
	else if (is<node>(head, { tau::io_var, tau::var_name }))
		local[key].hides = true;
}

// The binder carries the type of every member it binds. Its occurrences
// in the body stay bare, just as occurrences of a scalar binder do.
template <NodeType node>
result<std::vector<tref>> adt_flatten_open_quantifier(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<std::vector<tref>> r;
	tref bound_var = tau::get(n).first();
	poll_limits();
	adt_scope& local = scopes.open.emplace_back();
	if (!tau::get(bound_var).is(tau::variable)) return r.with_value(trefs{ bound_var });
	if (auto it = scopes.binders.find(n); it != scopes.binders.end()) {
		auto key = adt_flatten_var_key<node>(tau::get(bound_var).first());
		if (!it->second.valid(r, key)) return r;
		local.emplace(key, it->second);
	}
	adt_flatten_bind<node>(bound_var, reg, local);

	TAU_TRY(auto res, adt_resolve_var<node>(bound_var, reg, scopes));
	if (res.members.empty())
		return r.with_value(trefs{ adt_scalar_variable<node>(bound_var, res, reg, true) });

	// f(0) in the scope of a tuple binder f cannot be a call, unless the
	// members of f are functions.
	if (!res.arguments && scopes.applied.contains(n))
		return r.with_error(code::type_error,
			"a variable of a tuple type is applied to arguments",
			{{label::name, adt_flatten_head_str<node>(res.head)}});
	trefs binders;
	binders.reserve(res.members.size());
	for (auto m : res.members) binders.push_back(res.variable(m, true));
	return r.with_value(std::move(binders));
}

// Rebuild in reverse to keep the first member outermost. As at parse
// time the binder may also be a capture. No bound name is renamed here.
template <NodeType node>
tref adt_flatten_close_quantifier(size_t nt, const std::vector<tref>& binders,
		tref body)
{
	using tau = tree<node>;
	const auto wrapper = nt == tau::wff_all || nt == tau::wff_ex ? tau::wff : tau::bf;
	for (auto it = binders.rbegin(); it != binders.rend(); ++it)
		body = tau::get(wrapper, tau::get(static_cast<typename node::type>(nt), *it, body));
	return tau::get(body).first();
}

// The head records its parameters in declaration order. A call with
// explicit tuples must place them in those slots. A call written out
// member by member has no tuple and can be read back as printed.
template <NodeType node>
using adt_parameters = std::vector<std::vector<adt_formal_member<node>>>;

template <NodeType node>
result<std::pair<trefs, bool>> adt_flatten_rewrite_ref_args(
		tref ref_args_node, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style,
		io_context<node>* ctx, tref sym,
		const adt_parameters<node>* pinned, adt_parameters<node>* formals)
{
	using tau = tree<node>;
	result<std::pair<trefs, bool>> r;
	trefs new_args;
	bool changed = false, any_tuple = false;
	tref misplaced = nullptr;
	size_t pos = 0;
	for (tref ra : tau::get(ref_args_node).children()) {
		const size_t i = pos++;
		tref bf = tau::get(ra).first(), content = tau::get(bf).first();
		TAU_TRY(auto arg, adt_resolve_term<node>(content, reg, scopes, ctx));
		const auto* layout = pinned && !(*pinned)[i].empty()
			? &(*pinned)[i] : nullptr;
		if (!head_style && arg.constant_type)
			arg.take_members(reg.members(arg.constant_type));
		if (!arg.members.empty()) any_tuple = true;
		// A bare 0 or 1 inherits the recorded type, even after a
		// redeclaration of its name.
		if (layout && arg.constant && !tau::get(content).has_child())
			arg.take_members(*layout);
		const bool has_tuple = !arg.members.empty();
		if (pinned && !misplaced && has_tuple != (layout != nullptr))
			misplaced = bf;

		if (!has_tuple) {
			TAU_TRY(tref rc, adt_flatten_rewrite<node>(ra, reg, scopes, ctx));
			changed = changed || rc != ra;
			new_args.push_back(rc);
			continue;
		}
		if (layout && !arg.in_formal_order(*layout))
			return r.with_error(code::type_error,
				"a tuple argument does not have the members its definition "
				"was read with",
				{{label::name, adt_flatten_head_str<node>(sym)},
				 {label::value, adt_flatten_describe<node>(content)}});

		changed = true;
		for (size_t j = 0; j < arg.members.size(); ++j) {
			const adt_field& m = arg.members[j];
			if (formals)
				(*formals)[i].push_back({ { m.path.begin(), m.path.end() }, m.base_type });
			new_args.push_back(tau::get(tau::ref_arg, arg.term(j, head_style)));
		}
	}
	if (any_tuple && misplaced)
		return r.with_error(code::type_error,
			"the tuple arguments of a call must stand where its definition "
			"has tuple parameters",
			{{label::name, adt_flatten_head_str<node>(sym)},
			 {label::value, tau::get(misplaced).to_str()}});
	return r.with_value(std::make_pair(std::move(new_args), changed));
}

// Inference wraps the head of a stored definition in wff and wff_ref
// or bf and bf_ref. Save the wrappers only when rebuilding the head.
template <NodeType node>
tref adt_definition_head(tref rr, trefs* wrappers = nullptr) {
	using tau = tree<node>;
	tref h = tau::get(rr).first();
	while (h && !tau::get(h).is(tau::ref)) {
		if (!is<node>(h, { tau::bf, tau::bf_ref, tau::wff, tau::wff_ref })
			|| !tau::get(h).has_child()) return nullptr;
		if (wrappers) wrappers->push_back(h);
		h = tau::get(h).first();
	}
	return h;
}

template <NodeType node>
struct adt_callee {
	using tau = tree<node>;
	tref sym, args, offsets;

	explicit adt_callee(tref ref) : sym(tau::get(ref).first()),
		args(adt_flatten_find_child<node>(ref, tau::ref_args)),
		offsets(adt_flatten_find_child<node>(ref, tau::offsets)) {}

	std::array<size_t, 3> key() const {
		return { tau::get(sym).get_string_id(), args ? tau::get(args).children_size() : 0,
			offsets ? tau::get(offsets).children_size() : 0 };
	}
};

template <NodeType node>
result<tref> adt_flatten_rewrite_ref(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style, io_context<node>* ctx)
{
	using tau = tree<node>;

	result<tref> r;
	adt_callee<node> ref(n);
	const auto callee = ref.key();
	const adt_parameters<node>* pinned = nullptr;
	if (ctx && !head_style) {
		// A call without offsets may be the fixed point of the first
		// indexed definition of that name and arity.
		auto it = ctx->adt_formals.lower_bound(callee);
		if (it != ctx->adt_formals.end() && it->first[0] == callee[0]
			&& it->first[1] == callee[1] && (!callee[2] || it->first[2] == callee[2]))
			pinned = &it->second;
	}
	adt_parameters<node> formals(head_style && ctx ? callee[1] : 0);
	TAU_TRY(auto args_pair, adt_flatten_rewrite_ref_args<node>(ref.args,
		reg, scopes, head_style, ctx, ref.sym, pinned, head_style && ctx ? &formals : nullptr));
	auto& [new_args, changed] = args_pair;
	if (head_style && ctx) {
		if (std::ranges::any_of(formals, [](const auto& f) { return !f.empty(); }))
			ctx->adt_formals[callee] = std::move(formals);
		else ctx->adt_formals.erase(callee);
	}

	tref typed = adt_flatten_find_child<node>(n, tau::typed);
	size_t type = adt_type_name<node>(typed);
	if (reg.is_tuple(type))
		return r.with_error(code::type_error,
			"tuple-typed ref result is not allowed",
			{{label::value, adt_flatten_head_str<node>(ref.sym)}});
	if (reg.is_alias(type)) {
		typed = reg.alias_target(type);
		changed = true;
	}

	tref fallback = adt_flatten_find_child<node>(n, tau::fp_fallback);
	for (tref* child : { &fallback, &ref.offsets }) {
		if (!*child) continue;
		TAU_TRY(tref rc, adt_flatten_rewrite<node>(*child, reg, scopes, ctx));
		changed = changed || rc != *child;
		*child = rc;
	}

	if (!changed) return r.with_value(n);
	trefs children{ ref.sym };
	if (ref.offsets) children.push_back(ref.offsets);
	children.push_back(tau::get(tau::ref_args, new_args));
	if (typed) children.push_back(typed);
	if (fallback) children.push_back(fallback);
	return r.with_value(tau::get(tau::ref, children));
}

// A definition's parameters and body have one scope of their own.
template <NodeType node>
result<tref> adt_flatten_rewrite_rec_relation(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	tref wrapped_head = tau::get(n).first();
	tref body = tau::get(n).second();
	trefs wrappers;
	tref head = adt_definition_head<node>(n, &wrappers);
	if (!head) return r.with_value(n);
	adt_restore_scopes restore{ scopes };
	adt_scope& local = scopes.open.emplace_back();
	if (!r.merge_take(adt_flatten_collect_local_walk<node>(head, reg, local, scopes))
		|| !r.merge_take(adt_flatten_collect_local_walk<node>(body, reg, local, scopes)))
		return r;
	if (tref ref_args_node = adt_flatten_find_child<node>(head, tau::ref_args); ref_args_node)
		for (tref ra : tau::get(ref_args_node).get_children()) {
			tref content = tau::get(tau::get(ra).first()).first();
			adt_flatten_bind<node>(content, reg, local);
		}

	TAU_TRY(tref new_head, adt_flatten_rewrite_ref<node>(head, reg, scopes, true, ctx));
	TAU_TRY(tref new_body, adt_flatten_rewrite<node>(body, reg, scopes, ctx));
	if (new_head == head && new_body == body) return r.with_value(n);
	if (new_head == head) new_head = wrapped_head;
	else for (auto it = wrappers.rbegin(); it != wrappers.rend(); ++it) {
		const auto& w = tau::get(*it);
		trefs kids = w.get_children();
		kids[0] = new_head;
		new_head = tau::get_typed(w.get_type(), kids, w.get_ba_type());
	}
	return r.with_value(tau::get(tau::rec_relation, new_head, new_body));
}

// A tuple equality is the conjunction of its member equalities. For
// inequality one differing member suffices.
template <NodeType node>
result<tref> adt_flatten_rewrite_equality(tref n, size_t nt,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	const bool eq = nt == tau::bf_eq;
	auto atom = [eq](tref a, tref b) {
		return eq ? tau::build_bf_eq(a, b) : tau::build_bf_neq(a, b);
	};
	tref left = tau::get(n).first(), right = tau::get(n).second();
	auto shown = [](tref side) {
		return adt_flatten_describe<node>(tau::get(side).first()); };
	TAU_TRY(auto a, adt_resolve_term<node>(tau::get(left).first(), reg, scopes, ctx));
	TAU_TRY(auto b, adt_resolve_term<node>(tau::get(right).first(), reg, scopes, ctx));
	const bool constants = a.constant && b.constant;
	if (a.members.empty() && b.members.empty()
		&& !(constants && (a.constant_type || b.constant_type))) {
		TAU_TRY(tref lhs, adt_flatten_rewrite<node>(left, reg, scopes, ctx));
		TAU_TRY(tref rhs, adt_flatten_rewrite<node>(right, reg, scopes, ctx));
		return r.with_value(tau::get(atom(lhs, rhs)).first());
	}

	if ((a.members.empty() && !a.constant) || (b.members.empty() && !b.constant)) {
		const bool first = !a.members.empty();
		// a tuple inside the one value is the fault to name: `f(x)' = (x, y)`
		TAU_TRY([[maybe_unused]] tref one, adt_flatten_rewrite<node>(
			first ? right : left, reg, scopes, ctx));
		return r.with_error(code::type_error,
			"a tuple is compared with a tuple of the same members or with 0 "
			"or 1; compare its members one by one with anything else: "
			+ std::to_string((first ? a : b).members.size())
			+ " member(s) vs one value",
			{{label::name, shown(first ? left : right)},
			 {label::value, shown(first ? right : left)}});
	}

	if (a.constant_type) a.take_members(reg.members(a.constant_type));
	if (b.constant_type) b.take_members(reg.members(b.constant_type));
	size_t i = 0;
	if (!a.members.empty() && !b.members.empty() && !a.matches(b.members, &i)) {
		if (constants) return r.with_error(code::type_error,
			"the type of the constant differs from the type of the other constant",
			{{label::name, dict(a.constant_type)}, {label::value, dict(b.constant_type)}});
		if (tref c = a.constant ? a.constant : b.constant; c)
			return r.with_error(code::type_error,
				"the type of the constant differs from the type of the tuple",
				{{label::name, tau::get(c).is(tau::bf_t) ? "1" : "0"},
				 {label::type_name, dict(a.constant_type ? a.constant_type : b.constant_type)}});
		if (a.members.size() != b.members.size())
			return r.with_error(code::type_error,
				std::string("shape mismatch in a tuple ") + (eq ? "equality" : "inequality")
				+ ": " + std::to_string(a.members.size()) + " member(s) vs "
				+ std::to_string(b.members.size()),
				{{label::name, shown(left)}, {label::value, shown(right)}});
		auto lhs = a.members[i], rhs = b.members[i];
		return r.with_error(code::type_error,
			!lhs.path.empty() && !rhs.path.empty()
				&& !std::ranges::equal(lhs.path, rhs.path)
				? "tuple equality or inequality members have different paths"
				: "tuple equality or inequality members differ in type",
			{{label::name, a.shown(i)}, {label::value, b.shown(i)}});
	}

	for (auto* side : { &a, &b }) {
		if (!side->constant) continue;
		const auto& c = tau::get(side->constant);
		if (!side->constant_type) {
			tref bf = side == &a ? left : right;
			side->broadcast = bf;
			if (c.has_child()) {
				TAU_TRY(side->broadcast, adt_flatten_rewrite<node>(bf, reg, scopes, ctx));
			}
		} else if (!constants)
			side->broadcast = tau::get(tau::bf,
				tau::get_typed(c.get_type(), trefs{}, c.get_ba_type()));
	}

	tref combined = nullptr;
	// a side without members is a broadcast 0 or 1
	const size_t places = std::max(a.members.size(), b.members.size());
	for (i = 0; i < places; ++i) {
		tref current = atom(a.term(i), b.term(i));
		combined = !combined ? current : eq ? tau::build_wff_and(combined, current)
			: tau::build_wff_or(combined, current);
	}
	return r.with_value(tau::get(combined).first());
}

// A tuple declaration leaves only its member streams. An unannotated
// redeclaration reuses the recorded members, including their types and
// canonized stream keys, even if the type name has since changed.
template <NodeType node>
result<tref> adt_flatten_rewrite_io_def(tref n,
		const adt_registry<node>& reg, io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& def = tau::get(n);
	const size_t root = tau::get(def.first()).get_string_id();
	tref typed = adt_flatten_find_child<node>(n, tau::typed);
	const size_t type = adt_type_name<node>(typed);
	if (!ctx) return r.with_value(reg.is_tuple(type) ? nullptr
		: adt_flatten_rewrite_constant<node>(n, reg));

	auto old = ctx->adt_streams.find(root);
	const bool known = old != ctx->adt_streams.end();
	const bool tuple = typed ? reg.is_tuple(type) : known;
	if (known) {
		// A change of direction must remove the earlier registration.
		auto& streams = old->second.is_input ? ctx->inputs : ctx->outputs;
		for (const auto& c : old->second.components) {
			streams.erase(c.io_var);
			if (!tuple) ctx->types.erase(c.io_var);
		}
	}
	if (!tuple) {
		if (known) ctx->adt_streams.erase(old);
		return r.with_value(adt_flatten_rewrite_constant<node>(n, reg));
	}

	const bool input = def.is(tau::input_def);
	auto& streams = input ? ctx->inputs : ctx->outputs;
	const std::string name = dict(root);
	htref key = tau::geth(build_canonized_io_var<node>(name));
	// Parsing registers the last stream id once. An earlier declaration
	// in this parse may already have taken it for the same direction.
	size_t id = known && old->second.is_input == input ? old->second.stream_id : 0;
	if (auto it = streams.find(key); it != streams.end()) {
		id = it->second;
		streams.erase(it);
	}
	ctx->types.erase(key);

	adt_stream_layout<node> layout;
	if (typed) {
		layout.root_name_sid = root;
		layout.type_sid = type;
		for (const auto& m : reg.members(type)) {
			auto member = build_canonized_io_var<node>(adt_member_name(name, m.path));
			layout.components.push_back({ m.path, tau::geth(member), m.base_type });
		}
	} else layout = std::move(old->second);
	layout.is_input = input;
	layout.stream_id = id;
	for (const auto& c : layout.components) streams[c.io_var] = id;
	ctx->adt_streams[root] = std::move(layout);
	return r.with_value(tref{ nullptr });
}

// A constant (ba_constant, bf_t, bf_f), or a member of a variable that no
// scope types: an alias on it names its base type, as on a variable.
template <NodeType node>
tref adt_flatten_rewrite_constant(tref n, const adt_registry<node>& reg) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref typed_node = adt_flatten_find_child<node>(n, tau::typed);
	if (!typed_node) return n;
	size_t tname = adt_type_name<node>(typed_node);
	if (!reg.is_alias(tname)) return n;
	trefs children = t.get_children();
	std::ranges::replace(children, typed_node, reg.alias_target(tname));
	return tau::get_typed(t.get_type(), children, t.get_ba_type());
}

// @p n rebuilt from @p new_kids, the rewrites of its children (a child
// rewritten to null is left out of them); @p changed says whether any child
// changed. The original node is reused when nothing under it changed.
template <NodeType node>
tref adt_flatten_rebuild(tref n, const trefs& new_kids, bool changed,
		const adt_registry<node>& reg)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	size_t ba_type = t.get_ba_type();
	// A cast names its target type in the node's own type id, not in a
	// `typed` child, so a declared alias is looked up by that type's name
	// and the id is swapped for the alias target's. A parameter on a
	// declared type is left alone: the name stays unowned and the parser
	// refuses the cast, as it refuses any declared type that is not an
	// alias.
	if (t.is(tau::bf_cast))
		if (tref type_tree = get_ba_type_tree<node>(ba_type); type_tree) {
			typename tau::traverser tr(type_tree);
			size_t tname = tr | tau::type | tau::traverser::data;
			if (reg.is_alias(tname)
				&& !(tr | tau::type | tau::subtype | tau::traverser::ref))
			{
				ba_type = get_ba_type_id<node>(reg.alias_target(tname));
				changed = true;
			}
		}
	// the data of a node say how it was written: a cast, neg, abs, `(f)(x)`
	return changed ? tau::get(t.value.ba_retype(ba_type), new_kids) : n;
}

// A substitution or instantiation is a sequence of match/replacement
// pairs. Only a tuple variable on the match side expands a pair.
template <NodeType node>
result<tref> adt_flatten_rewrite_subst_group(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(n);
	const trefs kids = t.get_children();
	auto content = [](tref c) -> tref {
		const auto& b = tau::get(c);
		return b.is(tau::bf) && b.children_size() == 1 ? b.first() : nullptr;
	};
	// A printed member in a pattern keeps the annotation as written,
	// so it can match the member of an earlier entry of the history.
	auto plain = [&](tref c, const adt_resolution<node>& term) -> result<tref> {
		if (term.plain_variable()) {
			tref v = content(c);
			tref folded = adt_flatten_fold_uconst_member<node>(v);
			if (folded != v) return result<tref>{}.with_value(tau::get(tau::bf, folded));
		}
		return adt_flatten_rewrite<node>(c, reg, scopes, ctx);
	};

	trefs out;
	bool changed = false;
	for (size_t i = 0; i + 1 < kids.size(); i += 2) {
		poll_limits();
		tref match = kids[i], with = kids[i + 1];
		TAU_TRY(auto a, adt_resolve_term<node>(content(match), reg, scopes, ctx));
		if (a.members.empty()) {
			TAU_TRY(tref fm, plain(match, a));
			TAU_TRY(auto b, adt_resolve_term<node>(content(with), reg, scopes, ctx));
			TAU_TRY(tref fw, plain(with, b));
			changed = changed || fm != match || fw != with;
			out.push_back(fm);
			out.push_back(fw);
			continue;
		}

		tref value = content(with);
		TAU_TRY(auto b, adt_resolve_term<node>(value, reg, scopes, ctx));
		auto refuse = [&](const char* msg) {
			return r.with_error(code::type_error, msg,
				{{label::name, tau::get(match).to_str()},
				 {label::value, tau::get(with).to_str()}});
		};
		if (!b.members.empty()) {
			if (!a.matches(b.members))
				return refuse("a tuple is replaced by a tuple of other members");
		} else if (b.constant && !tau::get(value).has_child())
			b.broadcast = with;
		else if (a.head && b.plain_variable()
			&& tau::get(value).children_size() == 1)
		{
			b.flat_name = adt_flatten_head_str<node>(b.head);
			b.members = a.members;
		}
		else return refuse("a tuple is replaced member by member: "
			"replace it by 0, 1 or a variable of its type");

		changed = true;
		for (size_t j = 0; j < a.members.size(); ++j) {
			out.push_back(a.term(j, true));
			out.push_back(b.term(j, true));
		}
	}
	return r.with_value(changed ? tau::get_typed(t.get_type(), out, t.get_ba_type()) : n);
}

// Walk in source order on an explicit stack. An ordinary frame replaces
// its children in place. A quantifier visits just its body and saves the
// binders to wrap around the result.
template <NodeType node>
result<tref> adt_flatten_rewrite(tref root, const adt_registry<node>& reg,
		adt_scope_stack& scopes, io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	if (!root) return r.with_value(root);
	adt_restore_scopes restore{ scopes };
	struct frame {
		tref n;
		trefs kids;
		bool quantifier = false;
		bool changed = false;
		size_t next = 0;
	};
	std::vector<frame> stack;
	tref n = root;
	for (;;) {
		poll_limits();
		const auto& t = tau::get(n);
		const auto nt = t.get_type();
		tref value;
		switch (nt) {
		case tau::wff_all: case tau::wff_ex:
		case tau::bf_fall: case tau::bf_fex: {
			TAU_TRY(auto binders, adt_flatten_open_quantifier<node>(n, reg, scopes));
			stack.push_back({ n, std::move(binders), true });
			n = t.second();
			continue;
		}
		case tau::bf_eq: case tau::bf_neq: {
			TAU_TRY(value, adt_flatten_rewrite_equality<node>(n, nt, reg, scopes, ctx));
			break;
		}
		case tau::variable: {
			TAU_TRY(value, adt_flatten_rewrite_variable<node>(n, reg, scopes));
			break;
		}
		case tau::ba_constant: case tau::bf_t: case tau::bf_f:
			value = adt_flatten_rewrite_constant<node>(n, reg);
			break;
		case tau::ref: {
			TAU_TRY(value, adt_flatten_rewrite_ref<node>(n, reg, scopes, false, ctx));
			break;
		}
		case tau::rec_relation: {
			TAU_TRY(value, adt_flatten_rewrite_rec_relation<node>(n, reg, scopes, ctx));
			break;
		}
		case tau::subst_group: case tau::inst_group: {
			TAU_TRY(value, adt_flatten_rewrite_subst_group<node>(n, reg, scopes, ctx));
			break;
		}
		case tau::def_input_cmd: case tau::def_output_cmd: {
			// The REPL stores and echoes even a tuple declaration.
			TAU_TRY(tref child, adt_flatten_rewrite_io_def<node>(t.first(), reg, ctx));
			value = !child || child == t.first() ? n
				: tau::get_typed(nt, child, t.get_ba_type());
			break;
		}
		case tau::definitions: case tau::spec_multiline: {
			trefs kept;
			for (tref g : t.children()) {
				if (tau::get(g).is(tau::type_def)) continue;
				TAU_TRY(tref child, is<node>(g, { tau::input_def, tau::output_def })
					? adt_flatten_rewrite_io_def<node>(g, reg, ctx)
					: adt_flatten_rewrite<node>(g, reg, scopes, ctx));
				if (child) kept.push_back(child);
			}
			// Only spec_multiline can be empty.
			value = kept.empty() && nt == tau::definitions ? nullptr : tau::get(nt, kept);
			break;
		}
		case tau::bf_and: case tau::bf_ref: case tau::bf_tuple: {
			TAU_TRY(tref call, adt_flatten_as_call<node>(n, reg, scopes));
			if (call != n) {
				n = call;
				continue;
			}
			TAU_TRY(bool tuple, adt_is_tuple<node>(n, reg, scopes));
			if (tuple) return adt_tuple_out_of_place<node>(n);
		}
		[[fallthrough]];
		default:
			if (t.has_child()) {
				stack.push_back({ n, t.get_children() });
				n = t.first();
				continue;
			}
			value = adt_flatten_rebuild<node>(n, {}, false, reg);
		}

		// Return completed subtrees until the next sibling is due.
		for (;;) {
			if (stack.empty()) return r.with_value(value);
			auto& f = stack.back();
			if (f.quantifier) {
				value = adt_flatten_close_quantifier<node>(
					tau::get(f.n).get_type(), f.kids, value);
				scopes.open.pop_back();
			} else {
				tref& child = f.kids[f.next++];
				f.changed = f.changed || child != value;
				child = value;
				if (f.next < f.kids.size()) {
					n = f.kids[f.next];
					break;
				}
				if (f.changed) std::erase(f.kids, nullptr);
				value = adt_flatten_rebuild<node>(f.n, f.kids, f.changed, reg);
			}
			stack.pop_back();
		}
	}
}

// The grammar accepts a member path here, but a declaration registers
// the whole stream by its head.
template <NodeType node>
result<bool> adt_flatten_check_io_def_head(tref n) {
	using tau = tree<node>;
	result<bool> r;
	if (!adt_flatten_find_child<node>(n, tau::member_path)) return r.with_value(true);
	const std::string name = adt_flatten_describe_var<node>(n);
	return r.with_error(code::type_error,
		"an io stream definition takes a plain stream name; declare the "
		"stream with a tuple type instead ('"
			+ name + "' := "
			+ (tau::get(n).is(tau::input_def) ? "in" : "out")
			+ " ...)",
		{{label::value, name}});
}

// A stream keeps its type across commands. All its member types must
// already be known when it is declared.
template <NodeType node>
result<bool> adt_flatten_check_io_def_type(tref n,
		const adt_registry<node>& reg) {
	using tau = tree<node>;
	result<bool> r;
	tref typed = adt_flatten_find_child<node>(n, tau::typed);
	if (!typed) return r.with_value(true);
	size_t type = adt_type_name<node>(typed), unknown = 0;
	// A declared alias or tuple may itself name an undeclared type.
	// A function type gets its own diagnostic later.
	auto check = [&](size_t name) {
		if (name && dict(name) != "bf" && !pack_owns_ba_type_name<node>(dict(name)))
			unknown = name;
	};
	if (reg.arguments(type)) return r.with_error(code::type_error,
		"a stream of functions is not supported yet",
		{{label::name, dict(type)}, {label::value, adt_flatten_describe_var<node>(n)}});
	if (reg.is_tuple(type)) {
		for (const auto& m : reg.members(type)) {
			check(adt_type_name<node>(m.base_type));
			if (unknown) break;
		}
	} else check(reg.is_alias(type) ? adt_type_name<node>(reg.alias_target(type)) : type);
	if (!unknown) return r.with_value(true);
	return r.with_error(code::type_error,
		"unknown type in stream declaration: declare the type before "
		"the stream" + foreign_type_note(dict(unknown)),
		{{label::name, dict(unknown)},
		 {label::value, adt_flatten_describe_var<node>(n)},
		 {label::expected, node::ba::types_joined()}});
}

// -----------------------------------------------------------------------------
// Top-level entry point.

// The declared types inside the types of functions and operators, `bf<A>[2->1]` and
// `hemi<A,B>`: an alias is replaced by its base type; a tuple type is no Boolean
// algebra whose elements a function takes one by one.
template <NodeType node>
result<tref> adt_flatten_function_types(tref spec,
	const adt_registry<node>& reg)
{
	using tau = tree<node>;
	result<tref> r;
	auto resolve = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::type)) return n;
		if (adt_is_transformation<node>(n)) // its name follows its algebra
			return adt_transformation_type<node>(t.first(), t.second());
		trefs ch;
		bool changed = false;
		for (tref c : t.children()) {
			const auto& inner = tau::get(c);
			if (!inner.is(tau::type) || !reg.defines(inner.get_string_id())) {
				ch.push_back(c);
				continue;
			}
			if (!reg.is_alias(inner.get_string_id())) {
				if (!r.has_error()) r.error(code::type_error, "a function "
					"or an operator takes and gives elements of a "
					"Boolean algebra, not tuples: write one argument, or "
					"one function, for each member", {{label::name, inner.get_string()}});
				return n;
			}
			ch.push_back(tau::trim_right_sibling(tau::get(
				reg.alias_target(inner.get_string_id())).first()));
			changed = true;
		}
		return changed ? tau::get(t.value, ch) : n;
	};
	tref out = post_order<node>(spec).apply_unique(resolve);
	if (r.has_error()) return r;
	return r.with_value(out);
}

/** @internal @copydoc adt_flatten @endinternal */
template <NodeType node>
result<tref> adt_flatten(tref spec, io_context<node>* ctx,
		const std::vector<htref>* session_type_defs) {
	using tau = tree<node>;
	result<tref> r;
	// In the common case one walk suffices. A dotted name can come from
	// printed text even when the text declares no types.
	bool types = session_type_defs && !session_type_defs->empty();
	bool paths = false, tuples = false, nested_types = false;
	const bool session_streams = ctx && !ctx->adt_streams.empty();
	std::set<size_t> referenced;
	trefs inputs, outputs;
	auto collect = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::type_def) || adt_is_transformation<node>(n)) types = true;
		else if (t.is(tau::bf_tuple)) tuples = true;
		else if (t.is(tau::member_path)) paths = true;
		else if (t.is(tau::input_def)) inputs.push_back(n);
		else if (t.is(tau::output_def)) outputs.push_back(n);
		else if (session_streams && t.is(tau::io_var) && t.has_child())
			referenced.insert(adt_flatten_var_key<node>(n).first);
		else if (!nested_types && t.is(tau::type))
			nested_types = adt_flatten_find_child<node>(n, tau::type) != nullptr;
		return true;
	};
	pre_order<node>(spec).visit_unique(collect);
	adt_registry<node> reg;
	if (types) {
		TAU_TRY(reg, adt_registry<node>::build(spec, session_type_defs));
	}
	// Check inputs before outputs, even with an empty registry.
	for (const auto* defs : { &inputs, &outputs })
		for (tref d : *defs) {
			if (!r.merge_take(adt_flatten_check_io_def_head<node>(d))
				|| !r.merge_take(adt_flatten_check_io_def_type<node>(d, reg)))
				return r;
			if (!referenced.empty() && adt_flatten_find_child<node>(d, tau::typed))
				referenced.erase(tau::get(tau::get(d).first()).get_string_id());
		}

	// The text of a tau constant can use a stream from the session
	// even when it is read apart from the session's type declarations.
	if (reg.empty() && !tuples && (!ctx || std::ranges::none_of(ctx->adt_streams,
			[](const auto& p) { return p.second.type_sid; })))
		return r.with_value(paths ? adt_flatten_fold_uconst_members<node>(spec) : spec);

	// A declared type takes no parameter (`x:Byte[16]` with type Byte =
	// bv[8]): every site below reads only the name of a declared type, so
	// a parameter on it would be dropped. Refused wherever an annotation
	// names one; the registry refuses it in a type definition. Without a
	// declared type (the fast path above) there is nothing to refuse.
	for (tref t : tau::get(spec).select_all(is<node, tau::typed>)) {
		using tt = typename tau::traverser;
		size_t tname = adt_type_name<node>(t);
		if (reg.defines(tname)
			&& (tt(t) | tau::type | tau::subtype | tt::ref))
			return r.with_error(code::type_error,
				"a declared type takes no parameter",
				{{label::name, dict(tname)}});
	}

	if (nested_types) {
		TAU_TRY(tref resolved, adt_flatten_function_types<node>(spec, reg));
		// a bf<A>[n->k] over an alias A is known by the name of its algebra
		if (resolved != std::exchange(spec, resolved)) {
			auto named = adt_registry<node>::build(spec, session_type_defs);
			if (named.has_value()) reg = std::move(named.value());
		}
	}

	adt_scope_stack scopes;
	auto& global = scopes.open.emplace_back();
	if (!r.merge_take(adt_flatten_collect_local_walk<node>(spec, reg, global, scopes)))
		return r;
	if (ctx) {
		// Only a stream mentioned here and without a fresh annotation
		// needs the members saved by its earlier declaration.
		for (size_t root : referenced) {
			auto it = ctx->adt_streams.find(root);
			if (it == ctx->adt_streams.end() || !it->second.type_sid) continue;
			const auto& layout = it->second;
			global.try_emplace(adt_scope_key{ root, true },
				adt_scope_entry{ layout.type_sid });
			std::vector<adt_member<node>> members;
			members.reserve(layout.components.size());
			for (const auto& c : layout.components)
				members.push_back({ c.path, c.base_type });
			reg.pin_stream(root, layout.type_sid, std::move(members));
		}
		// A definition this spec writes is read with the types this spec
		// sees: an earlier record of its formals is stale.
		for (tref rr : tau::get(spec).select_all(is<node, tau::rec_relation>)) {
			tref head = adt_definition_head<node>(rr);
			if (!head || !tau::get(head).has_child()) continue;
			adt_callee<node> ref(head);
			if (tau::get(ref.sym).is_string()) ctx->adt_formals.erase(ref.key());
		}
	}

	TAU_TRY(tref flattened, adt_flatten_rewrite<node>(spec, reg, scopes, ctx));
	return r.with_value(flattened);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
