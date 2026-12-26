// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__
#define __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__

#include <algorithm>
#include <functional>
#include <limits>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "adt_types.h"
#include "global_limits.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "adt"

namespace idni::tau_lang {

/** @internal @copydoc adt_transformation_type @endinternal */
template <NodeType node>
tref adt_transformation_type(tref one, tref k) {
	using tau = tree<node>;
	std::string name = tau::get(one).to_str(); // `bf<B>[n->1]`
	name.replace(name.size() - 2, 1, std::to_string(tau::get(k).get_num()));
	return tau::get(node(tau::type, dict(name)), one, k);
}

/** @internal @copydoc adt_is_transformation @endinternal */
template <NodeType node>
bool adt_is_transformation(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::type) && t.children_size() == 2 && t[1].is(tau::num);
}

// -----------------------------------------------------------------------------
// adt_registry<node>::build
//
// Grammar shapes relied on below (see parser/tau.tgf):
//
//   type_def     -> new_type_name [type_parents] type_body
//   type_parents -> type_name+
//   type_body    -> tuple | type [subtype]     (alias case: no `typed` wrapper)
//   tuple        -> member+
//   member       -> member_name typed
//   typed        -> type [subtype]
//
// `type`, `type_name`, `new_type_name`, `member_name` are string terminals
// whose `.data()` is
// the dict id of the matched text (same pool `dict()` uses). A `typed` node
// (and, for the alias case, a `type_body` node reconstructed the same way)
// is structurally identical to the type trees `ba_types.h`'s constructors
// build (`bv_type`, `sbf_type`, ...), so either can be handed directly to
// `get_ba_type_id` -- no separate extraction step is needed.

/** @internal @copydoc adt_registry::build @endinternal */
template <NodeType node>
result<adt_registry<node>> adt_registry<node>::build(tref spec,
	const std::vector<htref>* session_type_defs) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<adt_registry<node>> r;

	// 1. Collect every type_def: session_type_defs (an earlier, separate
	// parse's declarations) first, then spec's own, both in declaration
	// order, through one path -- a spec is parsed in parts, so whether two
	// declarations for one name land in the same parse or in two separate
	// ones is an artifact of input plumbing, not user intent. A repeated
	// name always replaces the earlier definition, after a warning
	// names the type.
	std::unordered_map<size_t, tref> defs;
	std::vector<size_t> order; // declaration order (for a stable resolution pass)
	auto name_of = [&](tref td) { return tt(td) | tau::new_type_name | tt::data; };
	auto declare = [&](tref td) {
		size_t name_sid = name_of(td);
		if (auto it = defs.find(name_sid); it != defs.end()) {
			r.warning("type '" + dict(name_sid)
				+ "' redeclared, replacing the earlier definition",
				{{label::name, dict(name_sid)}});
			it->second = td;
		} else {
			defs.emplace(name_sid, td);
			order.push_back(name_sid);
		}
	};
	// bf<B>[n->k] declares itself: its type node is its definition
	auto declare_transformations = [&](tref n) {
		for (tref t : tau::get(n).select_all(adt_is_transformation<node>))
			if (defs.emplace(tau::get(t).get_string_id(), t).second)
				order.push_back(tau::get(t).get_string_id());
	};
	if (session_type_defs) for (const htref& h : *session_type_defs) {
		declare(h->get());
		declare_transformations(h->get());
	}
	bool declares_locally = false;
	for (tref td : tau::get(spec).select_all(is<node, tau::type_def>)) {
		declares_locally = true;
		declare(td);
	}
	declare_transformations(spec);

	// A declared type is a new name (README, "Aliases"): the name of a base
	// type would change what every annotation with that name means. Core
	// also reserves nat and untyped, which no pack descriptor lists, so the
	// check asks the pack together with the reserved names.
	for (size_t name_sid : order)
		if (pack_owns_ba_type_name<node>(dict(name_sid))) {
			r.error(code::type_error,
				"a type cannot be declared with the name of a base type",
				{{label::name, dict(name_sid)}});
			return r;
		}

	adt_registry<node> reg;
	reg.declares_locally_ = declares_locally;
	if (defs.empty()) return r.with_value(std::move(reg));

	// 2. Resolve every collected name eagerly (order-independent: a
	// definition may reference a type declared later in the spec), via DFS
	// with a "currently being resolved" set for cycle detection (a cycle can
	// run through members, aliases, or parents alike).
	//
	// The DFS keeps its own stack of frames instead of recursing: a chain of
	// types that each name the next one (declared in any order, as long as
	// the first one is resolved first) is as long as the user writes it, and
	// one native stack frame per type would overflow the process stack. A
	// frame resumes where it stopped when the type it waited for is done, so
	// every check and every error comes in the order a recursive walk had.
	std::unordered_set<size_t> visiting;

	// One type being resolved: its definition, what is built of it so far
	// and how far it has got through its parents and its own members.
	struct frame {
		size_t name_sid = 0;
		tref tuple_ref = nullptr;
		tref def = nullptr;
		tref body = nullptr;
		resolved_type result{};
		// Names claimed by the groups taken so far (see `claim`).
		std::unordered_set<size_t> claimed{};
		std::vector<tref> parents{};  // type_name nodes of a tuple
		std::vector<tref> members{};  // member nodes of a tuple
		size_t next_parent = 0;
		size_t next_member = 0;
	};
	enum class progress { done, wait, fail };

	auto open = [&](size_t name_sid) -> frame {
		visiting.insert(name_sid);
		frame f;
		f.name_sid = name_sid;
		f.def = defs.at(name_sid);
		if (const auto& t = tau::get(f.def); t.is(tau::type)) {
			f.result.is_tuple = true;
			reg.tuple_of_[name_sid] = name_sid;
			for (size_t i = 1; i <= t[1].get_num(); ++i) {
				poll_limits();
				f.result.level_members.push_back({
					.name = dict("r" + std::to_string(i)),
					.base_type = tau::get(tau::typed, t.first()) });
			}
			return f;
		}
		f.body = tt(f.def) | tau::type_body | tt::ref;
		f.tuple_ref = tt(f.body) | tau::tuple | tt::ref;
		if (f.tuple_ref) {
			f.result.is_tuple = true;
			reg.tuple_of_[name_sid] = name_sid;
			if (tref parents = tt(f.def) | tau::type_parents | tt::ref; parents)
				for (tref pn : (tt(parents) || tau::type_name).values())
					f.parents.push_back(pn);
			for (tref mem : (tt(f.tuple_ref) || tau::member).values())
				f.members.push_back(mem);
		}
		return f;
	};

	// Claims a group of one-level members as a unit: either an entire
	// inherited parent's own member list, or one own `member`
	// declaration (always a single member at this level). Rejects the
	// group if any name it introduces was already claimed by an earlier
	// group -- that is what "name clash" / "duplicate member" means
	// here.
	auto claim = [&](frame& f,
		std::vector<adt_level_member<node>> group) -> bool {
		// The first clash in written order is the one named: the
		// order of a hash set of string ids would depend on the
		// names the session interned before.
		std::unordered_set<size_t> names;
		for (const auto& m : group) {
			names.insert(m.name);
			if (f.claimed.contains(m.name)) {
				r.error(code::type_error,
					"duplicate member in type",
					{{label::name, dict(f.name_sid)},
					 {label::value, dict(m.name)}});
				return false;
			}
		}
		for (auto& m : group) f.result.level_members.push_back(std::move(m));
		f.claimed.insert(names.begin(), names.end());
		return true;
	};

	// Takes @p f as far as it goes. A type it needs and that is not
	// resolved yet is handed back in @p dep with `wait`: nothing of that
	// step is kept, so it is taken again when @p dep is done.
	auto advance = [&](frame& f, size_t& dep) -> progress {
		size_t name_sid = f.name_sid;
		if (!f.body) return progress::done; // bf<B>[n->k]
		if (f.tuple_ref) {
			// Parents' own members come first, in declaration order; a
			// parent's OWN resolution already carries its own ancestors, so
			// splicing its level members in is enough to inherit the whole
			// chain.
			for (; f.next_parent < f.parents.size(); ++f.next_parent) {
				size_t pname = tau::get(f.parents[f.next_parent])
					.get_string_id();
				if (!defs.contains(pname)) {
					r.error(code::type_error,
						"type inherits from an unknown type",
						{{label::name, dict(name_sid)},
						 {label::value, dict(pname)}});
					return progress::fail;
				}
				if (!reg.resolved_.contains(pname)) {
					dep = pname;
					return progress::wait;
				}
				if (!reg.resolved_.at(pname).is_tuple) {
					r.error(code::type_error,
						"type inherits from a non-tuple type",
						{{label::name, dict(name_sid)},
						 {label::value, dict(pname)}});
					return progress::fail;
				}
				if (!claim(f, reg.resolved_.at(pname).level_members))
					return progress::fail;
			}

			// Then the type's own members, in declaration order. A member
			// naming a registered tuple type links to it (adt_type); a
			// member naming a registered alias resolves through to that
			// alias's base type right away, same as before.
			for (; f.next_member < f.members.size(); ++f.next_member) {
				tref mem = f.members[f.next_member];
				size_t mname = tt(mem) | tau::member_name | tt::data;
				tref typed_ref = tt(mem) | tau::typed | tt::ref;
				size_t tname = tt(typed_ref) | tau::type | tt::data;

				adt_level_member<node> lm;
				lm.name = mname;
				if (defs.contains(tname)) {
					if (tt(typed_ref) | tau::type | tau::subtype | tt::ref) {
						r.error(code::type_error,
							"a declared type takes no parameter",
							{{label::name, dict(tname)}});
						return progress::fail;
					}
					if (!reg.resolved_.contains(tname)) {
						dep = tname;
						return progress::wait;
					}
					const auto& sub = reg.resolved_.at(tname);
					if (sub.is_tuple) lm.adt_type = tname;
					else lm.base_type = sub.alias_target;
				} else {
					// Unregistered type name: base type passthrough --
					// `typed_ref` is already shaped like a base type tree.
					lm.base_type = typed_ref;
				}
				if (!claim(f, { std::move(lm) })) return progress::fail;
			}
			return progress::done;
		}

		// Only a tuple body inherits: a parent list on an alias would be
		// silently dropped, and the README rejects a parent that is
		// not a tuple or not declared, so the list itself is refused.
		if (tref parents = tt(f.def) | tau::type_parents | tt::ref; parents) {
			r.error(code::type_error,
				"a type with parents must be declared with a tuple body",
				{{label::name, dict(name_sid)}});
			return progress::fail;
		}
		// Alias case: type_body's children are [type, subtype?]
		// directly (no `typed` wrapper -- see grammar note above).
		tref type_child = tt(f.body) | tau::type | tt::ref;
		size_t tname = tau::get(type_child).get_string_id();
		tref subtype_child = tt(f.body) | tau::subtype | tt::ref;

		if (defs.contains(tname)) {
			// Alias of a registered type: a tuple stays a tuple (same
			// level and flat member lists); a base alias chains through.
			// A parameter on it would be dropped: refused instead.
			if (subtype_child) {
				r.error(code::type_error,
					"a declared type takes no parameter",
					{{label::name, dict(tname)}});
				return progress::fail;
			}
			if (!reg.resolved_.contains(tname)) {
				dep = tname;
				return progress::wait;
			}
			const auto& sub = reg.resolved_.at(tname);
			f.result.is_tuple = sub.is_tuple;
			if (sub.is_tuple) {
				f.result.level_members = sub.level_members;
				f.result.members = sub.members;
				reg.tuple_of_[name_sid] = reg.tuple_of_.at(tname);
			} else f.result.alias_target = sub.alias_target;
		} else {
			// Unregistered type name: base type alias. Rebuild the
			// same `typed(type(subtype))` shape ba_types.h's
			// constructors use -- subtype nests inside type, it is not
			// a sibling under typed -- generically, no base type is
			// hardcoded here.
			tref typed_type = subtype_child
				? tau::get(node(tau::type, tname), subtype_child)
				: type_child;
			f.result.alias_target = tau::get(tau::typed, typed_type);
		}
		return progress::done;
	};

	auto resolve = [&](size_t root) -> bool {
		if (reg.resolved_.contains(root)) return true;
		std::vector<frame> stack;
		stack.push_back(open(root));
		while (!stack.empty()) {
			size_t dep = 0;
			switch (advance(stack.back(), dep)) {
			case progress::fail: return false;
			case progress::wait:
				if (visiting.contains(dep)) {
					r.error(code::type_error, "cyclic type definition",
						{{label::name, dict(dep)}});
					return false;
				}
				stack.push_back(open(dep));
				break;
			case progress::done:
				for (const auto& m : stack.back().result.level_members)
					stack.back().result.count_leaves(m, reg.resolved_);
				reg.resolved_.emplace(stack.back().name_sid,
					std::move(stack.back().result));
				visiting.erase(stack.back().name_sid);
				stack.pop_back();
				break;
			}
		}
		return true;
	};

	for (size_t name_sid : order)
		if (!resolve(name_sid)) return r;

	return r.with_value(std::move(reg));
}

/** @internal @copydoc adt_registry::defines @endinternal */
template <NodeType node>
bool adt_registry<node>::defines(size_t name_sid) const {
	return resolved_.contains(name_sid);
}

/** @internal @copydoc adt_registry::is_tuple @endinternal */
template <NodeType node>
bool adt_registry<node>::is_tuple(size_t name_sid) const {
	auto it = resolved_.find(name_sid);
	return it != resolved_.end() && it->second.is_tuple;
}

/** @internal @copydoc adt_registry::is_alias @endinternal */
template <NodeType node>
bool adt_registry<node>::is_alias(size_t name_sid) const {
	auto it = resolved_.find(name_sid);
	return it != resolved_.end() && !it->second.is_tuple;
}

/** @internal @copydoc adt_registry::arguments @endinternal */
template <NodeType node>
size_t adt_registry<node>::arguments(size_t name_sid) const {
	using tau = tree<node>;
	auto it = tuple_of_.find(name_sid);
	if (it == tuple_of_.end() || !dict(it->second).starts_with("bf<")) return 0;
	const auto& one = tau::get(members(name_sid).front().base_type)[0];
	return static_cast<size_t>(one[0][0].get_num());
}

/** @internal @copydoc adt_registry::same_type @endinternal */
template <NodeType node>
bool adt_registry<node>::same_type(size_t a, size_t b) const {
	if (a == b) return true;
	if (is_tuple(a) || is_tuple(b)) {
		auto ta = tuple_of_.find(a), tb = tuple_of_.find(b);
		return ta != tuple_of_.end() && tb != tuple_of_.end()
			&& ta->second == tb->second;
	}
	return is_alias(a) && is_alias(b)
		&& tree<node>::get(alias_target(a)) == tree<node>::get(alias_target(b));
}

/** @internal @copydoc adt_registry::alias_target @endinternal */
template <NodeType node>
tref adt_registry<node>::alias_target(size_t name_sid) const {
	return resolved_.at(name_sid).alias_target;
}

template <NodeType node>
void adt_registry<node>::resolved_type::count_leaves(
	const adt_level_member<node>& m,
	const std::unordered_map<size_t, resolved_type>& types)
{
	auto add = [](uint64_t& to, uint64_t n) {
		to = to > std::numeric_limits<uint64_t>::max() - n
			? std::numeric_limits<uint64_t>::max() : to + n;
	};
	uint64_t n = 1, names = 1;
	if (m.adt_type) if (auto it = types.find(m.adt_type); it != types.end()) {
		n = names = it->second.leaves;
		add(names, it->second.path_names);
	}
	add(leaves, n);
	add(path_names, names);
}

template <NodeType node>
uint64_t adt_registry<node>::resolved_type::members_bytes() const {
	constexpr uint64_t all = std::numeric_limits<uint64_t>::max();
	auto times = [](uint64_t n, uint64_t size) {
		return n > all / size ? all : n * size;
	};
	const uint64_t entries = times(leaves, sizeof(adt_member<node>));
	const uint64_t paths = times(path_names, sizeof(size_t));
	return entries > all - paths ? all : entries + paths;
}

/** @internal @copydoc adt_registry::members @endinternal */
template <NodeType node>
const std::vector<adt_member<node>>& adt_registry<node>::members(size_t name_sid) const {
	const resolved_type& t = resolved_.at(name_sid);
	if (!t.members.empty()) return t.members;
	// the leaves of nested tuples double with every level (a member naming
	// a tuple twice per level has 2^n of them): a list no memory can hold
	// ends the command before it is built, not once it has filled the
	// memory
	require_memory(t.members_bytes());
	// Walk the one-level members to the flat leaf list, once: a
	// base-typed member is already a leaf; a linking member's leaves are
	// its target's own, with the names of the links walked down to it
	// prefixed onto each path. A link never reaches back to this type
	// (build refuses a cycle), so the walk ends. It keeps its own stack of
	// levels instead of recursing, and only the list of this type is kept:
	// a chain of nested types is as deep as the user writes it, so one
	// native stack frame per level would overflow the process stack, and
	// keeping the list of every level on the way (each holding a path as
	// long as the levels below it) would take memory quadratic in the
	// depth. It polls the limits of the command for each leaf: a time or
	// memory limit stops it, and as nothing is stored before the end, a
	// walk that throws leaves the type as it was.
	struct level {
		const std::vector<adt_level_member<node>>* members;
		size_t next;
	};
	std::vector<adt_member<node>> flat;
	std::vector<level> levels{ { &t.level_members, 0 } };
	std::vector<size_t> path; // names of the links entered, outer to inner
	while (!levels.empty()) {
		level& l = levels.back();
		if (l.next == l.members->size()) {
			levels.pop_back();
			if (!levels.empty()) path.pop_back();
			continue;
		}
		const auto& lm = (*l.members)[l.next++];
		if (lm.base_type) {
			if (!path.empty()) poll_limits();
			std::vector<size_t> leaf = path;
			leaf.push_back(lm.name);
			flat.push_back(adt_member<node>{ std::move(leaf), lm.base_type });
			continue;
		}
		path.push_back(lm.name);
		levels.push_back({ &resolved_.at(lm.adt_type).level_members, 0 });
	}
	t.members = std::move(flat);
	return t.members;
}

/** @internal @copydoc adt_registry::select_prefix @endinternal */
template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::select_prefix(
	const std::vector<adt_member<node>>& mems, member_index& idx,
	const std::vector<size_t>& prefix)
{
	std::vector<const adt_member<node>*> out;
	auto starts_with_prefix = [&](const adt_member<node>& m) {
		return m.path.size() >= prefix.size()
			&& std::equal(prefix.begin(), prefix.end(), m.path.begin());
	};
	if (prefix.empty()) {
		for (const auto& m : mems) out.push_back(&m);
		return out;
	}
	if (!idx.built) {
		// One pass: the entries of the path of the previous leaf stay open
		// while the next leaf shares them, so each prefix is hashed once,
		// when its first leaf opens it.
		idx.built = true;
		std::vector<typename member_index::range*> open;
		const std::vector<size_t>* prev = nullptr;
		for (size_t i = 0; i < mems.size() && idx.contiguous; ++i) {
			const auto& p = mems[i].path;
			size_t common = 0;
			while (prev && common < prev->size() && common < p.size()
				&& (*prev)[common] == p[common]) ++common;
			open.resize(common);
			for (auto* e : open) e->hi = i + 1;
			for (size_t l = common; l < p.size(); ++l) {
				auto [it, fresh] = idx.ranges.try_emplace(
					std::vector<size_t>(p.begin(),
						p.begin() + static_cast<std::ptrdiff_t>(l + 1)),
					typename member_index::range{ i, i + 1 });
				if (!fresh) { idx.contiguous = false; break; }
				open.push_back(&it->second);
			}
			prev = &p;
		}
		if (!idx.contiguous) idx.ranges.clear();
	}
	if (!idx.contiguous) {
		for (const auto& m : mems)
			if (starts_with_prefix(m)) out.push_back(&m);
		return out;
	}
	if (auto it = idx.ranges.find(prefix); it != idx.ranges.end())
		for (size_t i = it->second.lo; i < it->second.hi; ++i)
			out.push_back(&mems[i]);
	return out;
}

/** @internal @copydoc adt_registry::members_with_prefix @endinternal */
template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::members_with_prefix(
	size_t name_sid, const std::vector<size_t>& prefix) const
{
	const auto& mems = members(name_sid);
	return select_prefix(mems, resolved_.at(name_sid).index, prefix);
}

/** @internal @copydoc adt_registry::stream_members_with_prefix @endinternal */
template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::stream_members_with_prefix(
	size_t root_sid, const std::vector<size_t>& prefix) const
{
	const stream_pin& pin = stream_pins_.at(root_sid);
	return select_prefix(pin.members, pin.index, prefix);
}

/** @internal @copydoc adt_registry::empty @endinternal */
template <NodeType node>
bool adt_registry<node>::empty() const {
	return resolved_.empty();
}

/** @internal @copydoc adt_registry::declares_locally @endinternal */
template <NodeType node>
bool adt_registry<node>::declares_locally() const {
	return declares_locally_;
}

/** @internal @copydoc adt_registry::pin_stream @endinternal */
template <NodeType node>
void adt_registry<node>::pin_stream(size_t root_sid, size_t type_sid,
	std::vector<adt_member<node>> members)
{
	stream_pins_[root_sid] = stream_pin{ type_sid, std::move(members) };
}

/** @internal @copydoc adt_registry::stream_members @endinternal */
template <NodeType node>
const std::vector<adt_member<node>>* adt_registry<node>::stream_members(
	size_t root_sid, size_t type_sid) const
{
	auto it = stream_pins_.find(root_sid);
	if (it == stream_pins_.end() || !same_type(it->second.type_sid, type_sid))
		return nullptr;
	return &it->second.members;
}

/** @internal @copydoc adt_registry::stream_type @endinternal */
template <NodeType node>
size_t adt_registry<node>::stream_type(size_t root_sid) const {
	auto it = stream_pins_.find(root_sid);
	return it == stream_pins_.end() ? 0 : it->second.type_sid;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__
