// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__
#define __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__

#include <algorithm>
#include <limits>
#include <string>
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

// A parameter on a declared name would disappear on expansion.
inline bool adt_check_parameter(auto& report, size_t name, tref subtype) {
	if (!subtype) return true;
	report.error(code::type_error, "a declared type takes no parameter",
		{{label::name, dict(name)}});
	return false;
}

template <NodeType node>
result<adt_registry<node>> adt_registry<node>::build(tref spec,
	const std::vector<htref>* session_type_defs)
{
	using tau = tree<node>;
	result<adt_registry> r;
	adt_registry reg;
	std::unordered_map<size_t, tref> defs;
	std::vector<size_t> order;

	// Resolve in first declaration order, with the last body of each name.
	// A transformation declares itself once, however often it occurs.
	auto declare = [&](tref td) {
		const auto& t = tau::get(td);
		const bool implicit = t.is(tau::type);
		const size_t name = implicit ? t.get_string_id() : t[0].get_string_id();
		auto [it, fresh] = defs.emplace(name, td);
		if (fresh) order.push_back(name);
		else if (!implicit) {
			r.warning("type '" + dict(name)
				+ "' redeclared, replacing the earlier definition",
				{{label::name, dict(name)}});
			it->second = td;
		}
	};
	auto transformations = [&](tref n) {
		for (tref t : tau::get(n).select_all(adt_is_transformation<node>)) declare(t);
	};
	if (session_type_defs) for (const htref& h : *session_type_defs) {
		declare(h->get());
		transformations(h->get());
	}
	for (tref td : tau::get(spec).select_all(is<node, tau::type_def>)) {
		reg.declares_locally_ = true;
		declare(td);
	}
	transformations(spec);

	// Shadowing a base type would change every annotation using it.
	// The pack check includes the core names nat and untyped.
	for (size_t name : order)
		if (pack_owns_ba_type_name<node>(dict(name)))
			return r.with_error(code::type_error,
				"a type cannot be declared with the name of a base type",
				{{label::name, dict(name)}});

	// A forward chain can be as deep as the text. Keep cursors into the
	// declaration so a dependency resumes at the same parent, member or
	// alias. A name taken from defs but still unresolved is on the stack.
	struct frame {
		size_t name;
		tref parent, part;
		tuple_type* tuple;
		std::unordered_set<size_t> claimed{};
	};
	std::vector<frame> stack;
	auto open = [&](size_t name) {
		tref def = std::exchange(defs.at(name), nullptr);
		if (!def) {
			r.error(code::type_error, "cyclic type definition",
				{{label::name, dict(name)}});
			return false;
		}
		const auto& t = tau::get(def);
		if (t.is(tau::type)) {
			auto& tuple = reg.tuples_[name];
			const tref one = tau::get(tau::typed, t.first());
			const auto count = t[1].get_num();
			for (size_t i = 1; i <= count; ++i) {
				poll_limits();
				tuple.append({ dict("r" + std::to_string(i)), 0, one }, reg.tuples_);
			}
			// The first child is bf<B>[n->1], with the arity before B.
			reg.resolved_[name] = { name, nullptr, static_cast<size_t>(t[0][0][0].get_num()) };
			return true;
		}
		tref parents = syntax_child(t, tau::type_parents);
		tref body = syntax_child(t, tau::type_body);
		if (tref tuple = syntax_child(tau::get(body), tau::tuple))
			stack.push_back({ name, parents ? tau::get(parents).first() : nullptr,
				tau::get(tuple).first(), &reg.tuples_[name] });
		else if (parents) {
			// Only a tuple body can receive inherited members.
			r.error(code::type_error,
				"a type with parents must be declared with a tuple body",
				{{label::name, dict(name)}});
			return false;
		} else stack.push_back({ name, nullptr, body, nullptr });
		return true;
	};

	// Inherited lists already include their ancestors. Claim one name
	// at a time so the first clash is always the first in written order.
	auto claim = [&](frame& f, adt_level_member<node> m) {
		if (!f.claimed.insert(m.name).second) {
			r.error(code::type_error, "duplicate member in type",
				{{label::name, dict(f.name)}, {label::value, dict(m.name)}});
			return false;
		}
		f.tuple->append(m, reg.tuples_);
		return true;
	};

	for (size_t name : order) {
		if (reg.defines(name)) continue;
		if (!open(name)) return r;
		while (!stack.empty()) {
			auto& f = stack.back();
			tref& next = f.parent ? f.parent : f.part;
			if (!next) {
				reg.resolved_[f.name].tuple = f.name;
				stack.pop_back();
				continue;
			}
			const auto& item = tau::get(next);
			// A parent is a type_name. A member has a typed child.
			// An alias holds its type directly under type_body.
			tref typed = item.is(tau::member) ? item.second() : nullptr;
			tref type = typed ? tau::get(typed).first()
				: f.parent ? next : item.first();
			const size_t dep = tau::get(type).get_string_id();
			resolved_type target;
			if (defs.contains(dep)) {
				const tref subtype = f.parent ? nullptr
					: syntax_child(typed ? tau::get(type) : item, tau::subtype);
				if (!adt_check_parameter(r, dep, subtype)) return r;
				target = reg.lookup(dep);
				if (!target) {
					if (!open(dep)) return r;
					continue;
				}
			} else if (typed) target.base = typed;
			else if (!f.parent) {
				// BA constructors nest a subtype inside its type, even
				// when the grammar puts it beside the type in an alias.
				if (tref sub = syntax_child(item, tau::subtype))
					type = tau::get(node(tau::type, dep), sub);
				target.base = tau::get(tau::typed, type);
			}

			if (f.parent) {
				if (!target.tuple)
					return r.with_error(code::type_error, target.base
						? "type inherits from a non-tuple type"
						: "type inherits from an unknown type",
						{{label::name, dict(f.name)}, {label::value, dict(dep)}});
				const auto& inherited = reg.tuples_.at(target.tuple).level_members;
				for (const auto& m : inherited) if (!claim(f, m)) return r;
			} else if (typed) {
				if (!claim(f, { item[0].get_string_id(), target.tuple, target.base }))
					return r;
			} else {
				reg.resolved_[f.name] = target;
				stack.pop_back();
				continue;
			}
			next = item.right_sibling();
		}
	}
	return r.with_value(std::move(reg));
}

template <NodeType node>
bool adt_registry<node>::same_type(size_t a, size_t b) const {
	if (a == b) return true;
	const auto x = lookup(a), y = lookup(b);
	if (x.tuple) return x.tuple == y.tuple;
	return x.base && y.base && tree<node>::get(x.base) == tree<node>::get(y.base);
}

template <NodeType node>
void adt_registry<node>::tuple_type::append(adt_level_member<node> m,
	const std::unordered_map<size_t, tuple_type>& types)
{
	level_members.push_back(m);
	auto add = [](uint64_t& to, uint64_t n) {
		to = to > std::numeric_limits<uint64_t>::max() - n
			? std::numeric_limits<uint64_t>::max() : to + n;
	};
	uint64_t n = 1, names = 1;
	if (m.adt_type) {
		const auto& child = types.at(m.adt_type);
		n = names = child.leaves;
		add(names, child.path_names);
	}
	add(leaves, n);
	add(path_names, names);
}

template <NodeType node>
uint64_t adt_registry<node>::tuple_type::members_bytes() const {
	constexpr uint64_t all = std::numeric_limits<uint64_t>::max();
	auto times = [](uint64_t n, uint64_t size) {
		return n > all / size ? all : n * size;
	};
	const uint64_t entries = times(leaves, sizeof(adt_member<node>));
	const uint64_t paths = times(path_names, sizeof(size_t));
	return entries > all - paths ? all : entries + paths;
}

template <NodeType node>
const typename adt_registry<node>::layout& adt_registry<node>::fields_of(size_t tuple) const {
	const auto& t = tuples_.at(tuple);
	if (!t.flat.members.empty()) return t.flat;
	require_memory(t.members_bytes());
	// An explicit stack handles arbitrary depth. Caching every intermediate
	// list would take quadratic space on a chain. Publish only the final
	// list so a limit reached at a leaf leaves no partial result.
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
		levels.push_back({ &tuples_.at(lm.adt_type).level_members, 0 });
	}
	t.flat.members = std::move(flat);
	return t.flat;
}

template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::select_prefix(
	const layout& fields, const std::vector<size_t>& prefix)
{
	const auto& mems = fields.members;
	auto& idx = fields.index;
	// first[d] is the first leaf sharing the current path through d.
	// Only the prefixes shared with the next leaf stay open.
	auto build_index = [&]() -> member_index {
		member_index ranges;
		std::vector<size_t> first;
		for (size_t i = 0; i < mems.size(); ++i) {
			const auto& p = mems[i].path;
			first.resize(p.size(), i);
			size_t common = i + 1 == mems.size() ? 0 : static_cast<size_t>(
				std::ranges::mismatch(p, mems[i + 1].path).in1 - p.begin());
			while (first.size() > common) {
				auto end = p.begin() + static_cast<std::ptrdiff_t>(first.size());
				// A pinned layout can visit the same prefix in separate runs.
				if (!ranges.try_emplace(std::vector<size_t>(p.begin(), end),
					member_range{ first.back(), i + 1 }).second) return {};
				first.pop_back();
			}
		}
		return ranges;
	};
	std::vector<const adt_member<node>*> out;
	member_range selected{ 0, mems.size() };
	if (!prefix.empty()) {
		if (!idx) idx.emplace(build_index());
		if (idx->empty()) {
			for (const auto& m : mems)
				if (m.path.size() >= prefix.size()
					&& std::equal(prefix.begin(), prefix.end(), m.path.begin()))
					out.push_back(&m);
			return out;
		}
		auto it = idx->find(prefix);
		if (it == idx->end()) return out;
		selected = it->second;
	}
	out.reserve(selected.hi - selected.lo);
	for (size_t i = selected.lo; i < selected.hi; ++i) out.push_back(&mems[i]);
	return out;
}

/** @internal @copydoc adt_registry::members_with_prefix @endinternal */
template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::members_with_prefix(
	size_t name_sid, const std::vector<size_t>& prefix) const
{
	return select_prefix(fields_of(lookup(name_sid).tuple), prefix);
}

/** @internal @copydoc adt_registry::stream_members_with_prefix @endinternal */
template <NodeType node>
std::vector<const adt_member<node>*> adt_registry<node>::stream_members_with_prefix(
	size_t root_sid, const std::vector<size_t>& prefix) const
{
	return select_prefix(stream_pins_.at(root_sid).fields, prefix);
}

/** @internal @copydoc adt_registry::pin_stream @endinternal */
template <NodeType node>
void adt_registry<node>::pin_stream(size_t root_sid, size_t type_sid,
	std::vector<adt_member<node>> members)
{
	stream_pins_[root_sid] = stream_pin{ type_sid, { std::move(members) } };
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT__ADT_TYPES_TMPL_H__
