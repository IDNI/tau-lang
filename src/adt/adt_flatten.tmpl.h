// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
#define __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "adt_flatten.h"
#include "engine_streams.h"
#include "global_limits.h"
#include "parse_error_hint.h"
#include "scoped_value.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "adt"

namespace idni::tau_lang {

// A stream and a variable with the same spelling are distinct names.
// All offsets of the stream have the same type.
using adt_scope_key = std::pair<size_t, bool>;

struct adt_scope_entry {
	size_t adt_sid = 0;
	tref binder = nullptr; // also present for a scalar or an untyped parameter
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
	// Both walks enter the same scopes. In collection a free annotation
	// belongs to the enclosing definition or formula, the last place to
	// look. In the rewrite an unannotated free name can look further out.
	std::vector<adt_scope*> open;
	std::map<tref, adt_scope> binders;
	struct definition {
		adt_scope local;
		tref head = nullptr;
	};
	std::map<tref, definition> definitions;

	adt_scope_entry* lookup(adt_scope_key key, tref path = nullptr,
			adt_scope* collecting = nullptr) const {
		adt_scope_entry* nearest = nullptr;
		for (auto it = open.rbegin(); it != open.rend(); ++it) {
			if (*it == collecting) return &(*collecting)[key];
			auto f = (*it)->find(key);
			if (f == (*it)->end()) continue;
			if (!nearest) nearest = &f->second;
			// Without a declaration for this root anywhere, x.a can
			// be a printed name. An outer declaration makes it a path
			// but can never supply the type past a nearer binder.
			if (!path || f->second.adt_sid) return nearest;
		}
		return nullptr;
	}

	// Match the function linker's choice before spreading any arguments.
	template <NodeType node>
	const adt_scope_entry* application(tref ref) const {
		if (!second_order::function_call_name<node>(ref)) return nullptr;
		return lookup({ tree<node>::get(ref)[0].get_string_id(), false });
	}
};

// Restore the enclosing scopes on every exit, including a command limit.
struct adt_restore_scopes {
	adt_scope_stack& scopes;
	size_t depth = scopes.open.size();
	~adt_restore_scopes() { scopes.open.resize(depth); }
};

// The scope key of a variable's head (var_name/io_var/uconst_name),
// ignoring an io_var's offset, so that e.g. `x` and `x.a` (and `p[t]` and
// `p[t-1]`) share one scope entry.
template <NodeType node>
adt_scope_key adt_flatten_var_key(tref head) {
	using tau = tree<node>;
	const auto& t = tau::get(head);
	if (t.is(tau::io_var)) return { t[0].get_string_id(), true };
	return { t.get_string_id(), false };
}

// Spelling of a variable head's scope key (see adt_flatten_var_key).
template <NodeType node>
std::string adt_flatten_head_str(tref head) {
	return dict(adt_flatten_var_key<node>(head).first);
}

// Dotted description of a `variable` node (head + member_path, ignoring any
// `typed` child) for error messages -- e.g. `x` or `l.p.a`.
template <NodeType node>
std::string adt_flatten_describe_var(tref var_node) {
	using tau = tree<node>;
	const auto& t = tau::get(var_node);
	std::string s = adt_flatten_head_str<node>(t.first());
	if (tref mp = syntax_child(t, tau::member_path))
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
	if (!typed) return 0;
	tref type = syntax_child(tau::get(typed), tau::type);
	return type ? tau::get(type).get_string_id() : 0;
}

// Keep the names of a stored rule before and after expansion. A rule
// can use a root even when simplification leaves none of its members.
template <NodeType node>
void add_stream_names(const io_context<node>& ctx, tref t,
	std::set<std::string>& names)
{
	using tau = tree<node>;
	auto collect = [&](tref v) {
		const auto& x = tau::get(v);
		if (x.is(tau::input_def) || x.is(tau::output_def)) {
			const auto root = x[0].get_string_id();
			names.insert(dict(root));
			if (auto it = ctx.adt_streams.find(root); it != ctx.adt_streams.end())
				for (const auto& c : it->second.components)
					names.insert(get_var_name<node>(c.io_var->get()));
		} else if (x.is(tau::variable) && x.child_is(tau::io_var)) {
			const auto root = x[0][0].get_string_id();
			// A dotted spelling by itself has no claim on the root.
			if (!syntax_child(x, tau::member_path)
				|| (ctx.layouts.contains(root) && ctx.layouts.at(root)->tuple))
				names.insert(dict(root));
		}
		return true;
	};
	if (t) pre_order<node>(t).visit_unique(collect);
}

// A replacement releases only names whose last reader went away.
template <NodeType node>
void release_stream_names(io_context<node>& ctx, subtree_map<node, size_t>& scope,
	const std::set<std::string>& retired, const std::set<std::string>& live)
{
	for (const auto& name : retired) {
		if (live.contains(name) || ctx.declared.contains(name)) continue;
		auto v = tree<node>::geth(build_canonized_io_var<node>(name));
		if (find_adt_stream_for_member(ctx, v->get())) continue;
		scope.erase(v->get());
		ctx.types.erase(v);
		ctx.inputs.erase(v);
		ctx.outputs.erase(v);
		ctx.layouts.erase(dict(name));
	}
}

// Both spellings refer to the root. A path is checked against the selected
// members in adt_resolve_var and never supplies a type for the root.
template <NodeType node>
std::string stream_type_conflict(const std::string& name,
	const stream_layout<node>& first, const stream_layout<node>& next)
{
	auto spelling = [](size_t id) { return ba_types<node>::name_or_invalid(id); };
	const std::string use = first.written == next.written
		? "the type declaration changed. write " + name + "[t] without the new annotation"
		: first.table()
		? "write the function type " + spelling(first.written).substr(1)
			+ " at every read of " + name
		: "write " + name + "[t]" + spelling(first.written) + " at every read";
	return "conflicting type annotations for a variable " + name + ", "
		+ name + spelling(first.written) + " and " + name + spelling(next.written)
		+ ". " + use + ", or use another stream name";
}

inline std::string adt_member_name(std::string name, std::span<const size_t> path) {
	for (size_t sid : path) name += "." + dict(sid);
	return name;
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

// A member is identified by the path below the selected prefix. Both
// l.p and r.q can have members a and b. The registry keeps the paths
// alive throughout the rewrite, including those of earlier declarations.
// A member of a written tuple `(x, y)` and a value of a transformation are a
// rewritten term instead, with a place but no name.
struct adt_field {
	std::span<const size_t> path;
	tref base_type;
	tref term = nullptr;

	bool same_path(const auto& other) const {
		return path.empty() || other.path.empty() || std::ranges::equal(path, other.path);
	}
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
	tref scalar_type = nullptr; // known type of a scalar argument before inference
	std::vector<adt_field> members;
	size_t arguments = 0; // the n of a whole variable of type bf<B>[n->k], k > 1

	// A 0 or 1 takes its type from its neighbour in an equality with a
	// variable. Between constants and in a call it carries the member type.
	tref constant = nullptr;
	size_t constant_type = 0;
	tref broadcast = nullptr;

	static bool compatible_types(tref a, tref b) {
		return !a || !b || is_same_ba_type<node>(a, b);
	}

	// By position. Two names, and two types, must be the same.
	bool matches(const auto& other, size_t* difference = nullptr) const {
		if (members.size() != other.size()) return false;
		for (size_t i = 0; i < members.size(); ++i) {
			const auto& a = members[i];
			const auto& b = other[i];
			if (a.same_path(b) && compatible_types(a.base_type, b.base_type)) continue;
			if (difference) *difference = i;
			return false;
		}
		return true;
	}

	void take_members(const auto& fields) {
		members.reserve(fields.size());
		for (const auto& m : fields) members.push_back({ m.path, m.base_type });
	}

	bool bare_constant() const {
		return constant && !tau::get(constant).has_child();
	}

	void expand_constant(const adt_registry<node>& reg) {
		if (constant_type) take_members(reg.members(constant_type));
	}

	// Only calls match by name. Usually the definition and the argument
	// still have the same order, so no index is needed. When choosing a
	// head just check the match. For the chosen head, reorder members
	// in place from the original fields saved in by_path.
	bool match_formal(const std::vector<adt_formal_member<node>>& layout,
			std::span<adt_field> reorder = {}) const {
		if (matches(layout)) return true;
		if (members.size() != layout.size()) return false;
		auto less = [](auto a, auto b) { return std::ranges::lexicographical_compare(a, b); };
		std::map<std::span<const size_t>, adt_field, decltype(less)> by_path;
		for (auto m : members) by_path.emplace(m.path, m);
		for (size_t i = 0; i < layout.size(); ++i) {
			auto it = by_path.find(layout[i].path);
			if (it == by_path.end()
				|| !compatible_types(it->second.base_type, layout[i].base_type))
				return false;
			if (!reorder.empty()) reorder[i] = it->second;
		}
		return true;
	}

	bool plain_variable() const {
		return head && !alias_target && !base_type && members.empty()
			&& !tau::get(head).is(tau::uconst_name);
	}

	tref variable(const adt_field& m, bool bind) const {
		return adt_flatten_build_flat_var<node>(head,
			adt_member_name(flat_name, m.path), m.base_type, bind || !is_bound);
	}

	// For a broadcast or a bare replacement variable, the other side
	// supplies the layout. A named member always keeps its own path.
	const auto& layout(const adt_resolution& other) const {
		return members.empty() ? other.members : members;
	}

	std::string shown(size_t i) const {
		const adt_field& m = members[i];
		return m.term ? truncate_for_message(tau::get(m.term).to_str())
			: adt_member_name(flat_name, m.path);
	}

	tref term(const adt_field& m, bool bind = false) const {
		if (broadcast) return broadcast;
		if (m.term) return m.term;
		return tau::get(tau::bf, constant
			? tau::get(tau::get(constant).get_type(), m.base_type)
			: variable(m, bind));
	}
};

// The entries of a stream's member that is a function, below.
template <NodeType node>
result<std::vector<adt_member<node>>> adt_stream_rows(const adt_member<node>& m,
	size_t written);

template <NodeType node>
result<adt_resolution<node>> adt_missing_member(size_t root, size_t type,
		const std::vector<size_t>& prefix, const std::vector<adt_member<node>>& mems)
{
	result<adt_resolution<node>> r;
	// At the longest matching prefix, list the possible next
	// names once each in declaration order.
	size_t depth = 0;
	std::set<size_t> seen;
	std::string expected;
	for (const auto& m : mems) {
		auto mismatch = std::ranges::mismatch(m.path, prefix);
		if (mismatch.in1 == m.path.end())
			return r.with_error(code::type_error,
				"the member holds a value, not a tuple: "
				"it has no members of its own",
				{{label::value, adt_member_name(dict(root), m.path)}});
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
	return r.with_error(code::type_error, "unknown member in a tuple type",
		{{label::value, dict(root) + "." + dict(prefix[depth])},
		 {label::type_name, dict(type)},
		 {label::expected, truncate_for_message(expected)}});
}

template <NodeType node>
result<adt_resolution<node>> adt_resolve_var(tref var_node,
		const adt_registry<node>& reg, const adt_scope_stack& scopes)
{
	using tau = tree<node>;

	result<adt_resolution<node>> rep;
	adt_resolution<node> r;
	const auto& var = tau::get(var_node);
	r.head = var.first();
	const auto key = adt_flatten_var_key<node>(r.head);
	tref path = syntax_child(var, tau::member_path);
	const auto* entry = scopes.lookup(key, path);
	tref typed = syntax_child(var, tau::typed);
	const size_t annotation = adt_type_name<node>(typed);
	const auto written = reg.lookup(annotation);
	// A type after a path belongs to the selected member. The owner
	// has already collected every annotation of the root.
	r.locally_typed = !path && written;
	const auto* stream = key.second ? reg.stream(key.first) : nullptr;
	const size_t adt_sid = stream ? stream->tuple : r.locally_typed ? annotation
		: entry ? entry->adt_sid : 0;
	const auto type = r.locally_typed ? written : reg.lookup(adt_sid);
	if (!stream && entry && !path && typed && type.tuple && !r.locally_typed)
		return rep.with_error(code::type_error,
			tau::get(r.head).is(tau::uconst_name)
				? "conflicting type annotations for an uninterpreted constant"
				: "conflicting type annotations for a variable",
			{{label::name, dict(key.first)}});

	if (!adt_sid) {
		// A dotted name printed by an earlier command reads back as
		// one name unless this specification declares types of its own.
		if (!path) {
			r.scalar_type = typed;
			if (!typed && entry && entry->binder)
				r.scalar_type = syntax_child(tau::get(entry->binder), tau::typed);
			return rep.with_value(std::move(r));
		}
		if (reg.declares_locally())
			return rep.with_error(code::type_error,
				"a member is read of a variable that has no tuple type: "
				"write the type where the variable is bound, as in "
				"`ex x:K ...`, or, for a free variable, beside the "
				"member, as in `x:K = x && x.a = 0`",
				{{label::value, dict(key.first)}});
		// Folding x.a to a printed name here could bind it to a leaf
		// of an outer x. A stream o[t].a can name an independent stream.
		if (entry && entry->binder && !key.second)
			return rep.with_error(code::type_error,
				"the bound variable has no tuple type here",
				{{label::name, tau::get(entry->binder).to_str()},
				 {label::value, adt_flatten_describe_var<node>(var_node)}});
		if (written.tuple) {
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
	if (!stream && type.base) {
		if (path)
			return rep.with_error(code::type_error,
				"the variable has no members: its type is a name for a type "
				"of values, not a tuple",
				{{label::value, dict(key.first)}, {label::type_name, dict(adt_sid)}});
		r.alias_target = type.base;
		return rep.with_value(std::move(r));
	}

	std::vector<size_t> prefix;
	if (path) for (tref c : tau::get(path).children())
		prefix.push_back(tau::get(c).get_string_id());
	r.is_bound = !r.locally_typed && entry && entry->binder;
	r.flat_name = adt_member_name(dict(key.first), prefix);
	const auto& fields = stream ? stream->fields : reg.fields_of(type.tuple);
	if (!path) {
		r.take_members(fields.members);
		r.arguments = type.arguments;
		return rep.with_value(std::move(r));
	}

	auto selected = reg.select_prefix(fields, prefix);
	// An entry of a member of a stream that is a function, `stock[t].m.b0`,
	// is a stream of its own (adt_stream_rows), printed under this name.
	std::vector<adt_member<node>> rows;
	if (selected.empty() && stream) for (const auto& m : fields.members)
		if (m.path.size() + 1 == prefix.size()
			&& std::ranges::equal(m.path, prefix | std::views::take(m.path.size()))
			&& second_order::detail::function_syntax<node>::is_function_type(
				tau::get(m.base_type).first()))
		{
			auto of = adt_stream_rows<node>(m, get_ba_type_id<node>(m.base_type));
			if (of.has_value()) rows = of.value();
			for (const auto& row : rows)
				if (row.path == prefix) selected.push_back(&row);
			break;
		}
	if (selected.empty())
		return adt_missing_member<node>(key.first, adt_sid, prefix, fields.members);
	// A leaf has no descendants. For a tuple keep only the path suffixes.
	if (selected.front()->path.size() == prefix.size())
		r.base_type = selected.front()->base_type;
	else {
		r.members.reserve(selected.size());
		for (auto* m : selected)
			r.members.push_back({ std::span(m->path).subspan(prefix.size()), m->base_type });
	}
	if (!annotation) return rep.with_value(std::move(r));
	if (r.base_type) {
		if (!written.tuple && unify<node>(written.base ? written.base : typed, r.base_type))
			return rep.with_value(std::move(r));
	} else if (written.tuple && r.matches(reg.fields_of(written.tuple).members))
		return rep.with_value(std::move(r));

	auto type_str = [](tref annotation_tree) {
		std::string s = tau::get(annotation_tree).to_str();
		return s.erase(0, s.find_first_not_of(": "));
	};
	std::string expected = r.base_type ? type_str(r.base_type) : "a tuple of ";
	for (size_t i = 0; i < r.members.size(); ++i)
		expected += (i ? ", " : "") + r.shown(i);
	return rep.with_error(code::type_error,
		"the annotation of a member differs from its declared type",
		{{label::value, r.flat_name}, {label::type_name, type_str(typed)},
		 {label::expected, truncate_for_message(expected)}});
}

// Only a binder of the whole name owns its type. A quantifier of x.a
// binds the leaves selected from x when it is rewritten, never x itself.
template <NodeType node>
void adt_flatten_bind(tref var, const adt_registry<node>&, adt_scope& local) {
	using tau = tree<node>;
	const auto& t = tau::get(var);
	if (!t.is(tau::variable) || syntax_child(t, tau::member_path)) return;
	if (is<node>(t.first(), { tau::io_var, tau::var_name }))
		local[adt_flatten_var_key<node>(t.first())].binder = var;
}

// Visit each occurrence in source order. A conflict on a bound name
// is reported when that quantifier opens, after the enclosing checks.
template <NodeType node>
result<bool> adt_flatten_collect_local_walk(tref root, const adt_registry<node>& reg,
		adt_scope& local, adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<bool> r;
	adt_restore_scopes restore{ scopes };
	auto enter = [&](tref n) {
		if (r.has_error()) return false;
		poll_limits();
		const auto& t = tau::get(n);
		if (t.is(tau::rec_relation)) return false;
		if (is_logical_or_functional_quant<node>(n)) {
			auto& scope = scopes.binders[n];
			adt_flatten_bind<node>(t.first(), reg, scope);
			scopes.open.push_back(&scope);
			return true;
		}
		if (!t.is(tau::variable)) return true;
		// Streams belong to the text as a whole, across lexical scopes.
		if (t.child_is(tau::io_var) || syntax_child(t, tau::member_path)) return false;
		const size_t type = adt_type_name<node>(syntax_child(t, tau::typed));
		if (!reg.defines(type)) return false;
		auto key = adt_flatten_var_key<node>(t.first());
		auto& e = *scopes.lookup(key, nullptr, &local);
		if (!e.adt_sid) e.adt_sid = type;
		else if (!e.conflict && !reg.same_type(e.adt_sid, type)) e.conflict = type;
		if (!e.binder) e.valid(r, key);
		return false;
	};
	auto leave = [&](tref n) {
		if (!r.has_error() && is_logical_or_functional_quant<node>(n))
			scopes.open.pop_back();
	};
	if (root) pre_order<node>(root).visit(enter, idni::all, leave);
	if (r.has_error()) return r;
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
	const auto& t = tau::get(var_node);
	if (!syntax_child(t, tau::member_path)) return var_node;
	tref head = t.first();
	if (!is<node>(head, { tau::uconst_name, tau::io_var, tau::var_name }))
		return var_node;
	tref typed = syntax_child(t, tau::typed);
	return adt_flatten_build_flat_var<node>(head,
		adt_flatten_describe_var<node>(var_node), typed, typed != nullptr);
}

// A constant (ba_constant, bf_t, bf_f), or a member of a variable that no
// scope types: an alias on it names its base type, as on a variable.
template <NodeType node>
tref adt_flatten_rewrite_constant(tref n, const adt_registry<node>& reg) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref typed_node = syntax_child(t, tau::typed);
	if (!typed_node) return n;
	tref base = reg.alias_target(adt_type_name<node>(typed_node));
	if (!base) return n;
	trefs children = t.get_children();
	std::ranges::replace(children, typed_node, base);
	return tau::get_typed(t.get_type(), children, t.get_ba_type());
}

// The binder keeps the annotation of a printed member as written, and so does a
// use of it: x.a:sbf(y) is x.a applied, the product x.a(y) is not.
// Elsewhere an alias after a dotted name denotes its base type.
template <NodeType node>
tref adt_scalar_variable(tref v, const adt_resolution<node>& res,
		const adt_registry<node>& reg, bool binder)
{
	using tau = tree<node>;
	if (res.base_type)
		return adt_flatten_build_flat_var<node>(res.head, res.flat_name,
			res.base_type, binder || !res.is_bound
				|| syntax_child(tau::get(v), tau::typed));
	if (res.alias_target) return res.locally_typed
		? tau::get(tau::variable, res.head, res.alias_target) : v;
	return adt_flatten_fold_uconst_member<node>(
		binder ? v : adt_flatten_rewrite_constant<node>(v, reg));
}

// The refusal of a tuple that is an operand, or stands where a value does.
template <NodeType node>
result<tref> adt_tuple_out_of_place(tref n) {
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

// A probe for (f)(x) or for an operand needs only the shape. A caller
// expanding the term keeps the variable (or applied function) it resolved.
// Probing never expands arguments or the members of a written tuple.
template <NodeType node>
result<bool> adt_has_members(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes, adt_resolution<node>* out = nullptr)
{
	using tau = tree<node>;
	result<bool> r;
	const auto& t = tau::get(n);
	if (t.is(tau::bf_tuple)) return r.with_value(true);
	tref v = n;
	if (!t.is(tau::variable)) {
		const bool literal = t.is(tau::bf_f) || t.is(tau::bf_t);
		// A tuple annotation alone suffices to recognise an argument, 0:P.
		// Only 0 and 1 can supply a value for every member.
		if (!out || literal) {
			size_t name = adt_type_name<node>(syntax_child(t, tau::typed));
			const bool tuple = reg.is_tuple(name);
			if (out && literal) {
				out->constant = n;
				if (tuple) out->constant_type = name;
			}
			if (literal || tuple) return r.with_value(tuple);
		}
		// The variable applied in (f)(x), f:T(x) or f(x)
		if (t.is(tau::bf_and) && t.data() == second_order::adjacent_product
			&& t[0].child_is(tau::variable)) v = t[0].first();
		else if (t.is(tau::bf_ref) && t.child_is(tau::ref)) {
			if (!scopes.application<node>(t.first())) return r.with_value(false);
			v = t.children_size() > 1 ? t.second()
				: tau::get(tau::variable, tau::build_var_name(t[0][0].get_string()));
		} else return r.with_value(false);
	}
	TAU_TRY(auto term, adt_resolve_var<node>(v, reg, scopes));
	if (v != n && !term.arguments) return r.with_value(false);
	const bool tuple = !term.members.empty();
	if (out) *out = std::move(term);
	return r.with_value(tuple);
}

// In (f)(x) a tuple on either side needs its members before function linking.
template <NodeType node>
result<tref> adt_flatten_as_call(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(n);
	if (!(t.data() & second_order::adjacent_product) || !t[0].child_is(tau::variable))
		return r.with_value(n);
	// `(f)(x)'` is marked at the product of f and x'
	const size_t complements = t.data() / second_order::outer_complement;
	tref arg = t.second(), f = t[0].first();
	for (size_t i = 0; i < complements; ++i) arg = tau::get(arg)[0].first();
	TAU_TRY(bool tuple, adt_has_members<node>(tau::get(arg).first(), reg, scopes));
	TAU_TRY(auto applied, adt_resolve_var<node>(f, reg, scopes));
	if (!tuple && !applied.arguments) return r.with_value(n);
	trefs parts{ tau::build_ref(adt_flatten_describe_var<node>(f), { arg }) };
	// Beside a call the variable stands for its type only.
	if (applied.members.empty())
		f = adt_scalar_variable<node>(f, applied, reg, false);
	if (syntax_child(tau::get(f), tau::typed)) parts.push_back(f);
	tref call = tau::get(tau::bf, tau::get(tau::bf_ref, parts));
	for (size_t i = 0; i < complements; ++i)
		call = tau::get(tau::bf, tau::get(tau::bf_neg, call));
	return r.with_value(tau::get(call).first());
}

template <NodeType node>
result<tref> adt_flatten_rewrite_ref(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style, io_context<node>* ctx);

// A scalar variable or literal was already read while looking for
// members. Preserve the wrappers and their type ids, also in a call.
// A printed member in a pattern keeps the spelling stored in history.
template <NodeType node>
result<tref> adt_scalar_term(tref n, const adt_resolution<node>& term,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx, bool pattern = false)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	const bool arg = t.is(tau::ref_arg);
	const auto& bf = arg ? t[0] : t;
	if ((!term.head && !term.constant) || !term.members.empty()
		|| !bf.is(tau::bf) || bf.children_size() != 1 || (arg && bf.has_right_sibling()))
		return adt_flatten_rewrite<node>(n, reg, scopes, ctx);
	poll_limits();
	tref v = bf.first();
	if (pattern && term.plain_variable())
		if (tref f = adt_flatten_fold_uconst_member<node>(v); f != v)
			return result<tref>{}.with_value(tau::get(tau::bf, f));
	tref value = term.constant ? adt_flatten_rewrite_constant<node>(v, reg)
		: adt_scalar_variable<node>(v, term, reg, false);
	if (value == v) return result<tref>{}.with_value(n);
	tref one = tau::get(bf.value, value);
	return result<tref>{}.with_value(arg ? tau::get(t.value, one) : one);
}

// A variable already has its fields. A written tuple and a transformation
// give values by position. Leave 0 and 1 for the caller to type.
template <NodeType node>
result<adt_resolution<node>> adt_resolve_term(tref content,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<adt_resolution<node>> r;
	adt_resolution<node> term;
	if (!content) return r.with_value(std::move(term));
	TAU_TRY(bool tuple, adt_has_members<node>(content, reg, scopes, &term));
	const auto& t = tau::get(content);
	if (!tuple || term.constant || t.is(tau::variable)) return r.with_value(std::move(term));
	if (t.is(tau::bf_tuple)) {
		for (tref c : t.children()) {
			TAU_TRY(auto part, adt_resolve_term<node>(tau::get(c).first(),
				reg, scopes, ctx));
			part.expand_constant(reg);
			for (const auto& m : part.members)
				term.members.push_back({ {}, m.base_type, part.term(m) });
			if (!part.members.empty()) continue;
			TAU_TRY(tref one, adt_scalar_term<node>(c, part, reg, scopes, ctx));
			term.members.push_back({ {}, nullptr, one });
		}
		return r.with_value(std::move(term));
	}
	// The head is already known to be a transformation. Only its
	// arguments need expansion, once for all the result functions.
	tref call = t.is(tau::bf_and) ? tau::build_ref(term.flat_name, { t.second() }) : t.first();
	TAU_TRY(tref ref, adt_flatten_rewrite_ref<node>(call, reg, scopes, false, ctx));
	trefs parts = tau::get(ref).get_children();
	const size_t given = tau::get(syntax_child(tau::get(ref), tau::ref_args)).children_size();
	if (given != term.arguments)
		return r.with_error(code::type_error, term.flat_name + " takes "
			+ std::to_string(term.arguments) + " argument(s), but is applied to "
			+ std::to_string(given), {{label::value,
				truncate_for_message(tau::get(content).to_str())}});
	for (size_t i = 0; i < term.members.size(); ++i) {
		parts.front() = tau::build_sym(term.shown(i));
		trefs one{ tau::get(tau::ref, parts) };
		if (!term.is_bound) one.push_back(term.variable(term.members[i], true));
		term.members[i] = { {}, nullptr, tau::get(tau::bf, tau::get(tau::bf_ref, one)) };
	}
	// The result is a tuple of values. Only the function has a name.
	adt_resolution<node> value;
	value.members = std::move(term.members);
	return r.with_value(std::move(value));
}

// The binder carries the type of every member it binds. Its occurrences
// in the body have the types written there, just as those of a scalar binder do.
template <NodeType node>
result<std::vector<tref>> adt_flatten_open_quantifier(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<std::vector<tref>> r;
	tref bound_var = tau::get(n).first();
	poll_limits();
	auto& local = scopes.binders.at(n);
	scopes.open.push_back(&local);
	if (!tau::get(bound_var).is(tau::variable)) return r.with_value(trefs{ bound_var });
	auto key = adt_flatten_var_key<node>(tau::get(bound_var).first());
	if (auto it = local.find(key); it != local.end() && !it->second.valid(r, key))
		return r;

	TAU_TRY(auto res, adt_resolve_var<node>(bound_var, reg, scopes));
	if (res.members.empty())
		return r.with_value(trefs{ adt_scalar_variable<node>(bound_var, res, reg, true) });

	trefs binders;
	binders.reserve(res.members.size());
	for (const auto& m : res.members) binders.push_back(res.variable(m, true));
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
struct adt_callee {
	using tau = tree<node>;
	using parameter_layout = typename io_context<node>::parameter_layout;
	tref sym, args = nullptr, offsets = nullptr, typed = nullptr, fallback = nullptr;

	adt_callee(tref constant, const trefs& terms)
		: sym(constant), args(tau::build_ref_args(terms)) {}

	explicit adt_callee(tref ref) : sym(tau::get(ref).first()) {
		for (tref c : tau::get(ref).children()) switch (tau::get(c).get_type()) {
			case tau::ref_args: args = c; break;
			case tau::offsets: offsets = c; break;
			case tau::typed: typed = c; break;
			case tau::fp_fallback: fallback = c; break;
			default: break;
		}
	}

	std::array<size_t, 3> key(size_t arity) const {
		return { tau::get(sym).get_string_id(), arity,
			offsets ? tau::get(offsets).children_size() : 0 };
	}

	// A typed scalar is one field at the root. Only a path below
	// the root makes a tuple, even if it has just one member.
	static bool tuple_slot(const std::vector<adt_formal_member<node>>& slot) {
		return !slot.empty() && !slot.front().path.empty();
	}

	static bool has_tuple(const parameter_layout& layout) {
		return std::ranges::any_of(layout.slots, tuple_slot);
	}

	// The tuple parameters of the definition that takes a call with the
	// arguments @p given, or nullptr if it takes them one by one. A bare 0
	// or 1 is as wide as the parameter it stands for, so a head written with
	// as many parameters that the call fills comes first, the last one
	// stated among several, then a head with one parameter for each member.
	// At each number of arguments a direct call precedes a fixed point, as
	// in find_called. A call that fills no head is refused by the
	// parameters of one written with as many.
	const adt_parameters<node>* parameters(const io_context<node>& ctx,
			const std::vector<adt_resolution<node>>& given) const {
		const auto call = key(given.size());
		size_t width = 0;
		for (const auto& arg : given)
			width += arg.members.empty() ? 1 : arg.members.size();
		std::optional<size_t> seen;
		const parameter_layout* best = nullptr;
		enum fit { by_parameter, by_member, wrong_members, wrong_width };
		fit best_rank = wrong_width;
		const auto& known = ctx.adt_formals;
		for (auto it = known.lower_bound({ call[0], 0, 0 }); it != known.end(); ++it) {
			const auto& [name, arity, indices] = it->first;
			if (name != call[0]) break;
			// The first applicable head at this arity has the fewest
			// indices. Indices give no priority across different arities.
			if (seen == arity || !defines_call(rr_sig{ name, indices, arity },
					rr_sig{ name, call[2], arity })) continue;
			seen = arity;
			const auto& slots = it->second.slots;
			const bool alike = given.size()
				== (slots.empty() ? arity : slots.size());
			if (!alike && arity != width) continue;
			size_t filled = width;
			bool matches = true;
			if (alike && !slots.empty()) for (size_t i = 0; i < given.size(); ++i) {
				const auto& arg = given[i];
				const auto& slot = slots[i];
				if (!tuple_slot(slot)) {
					// A bare argument can fit several heads. Its neighbours
					// must agree with the scalar parameters as well.
					if (!arg.members.empty() || (!slot.empty() && arg.scalar_type
						&& !unify<node>(arg.scalar_type, slot.front().base_type)))
						matches = false;
				} else if (arg.bare_constant()) filled += slot.size() - 1;
				else if (!arg.match_formal(slot)) matches = false;
			}
			const fit rank = !alike ? by_member : filled != arity ? wrong_width
				: matches ? by_parameter : wrong_members;
			if (best && (rank > best_rank || (rank == best_rank
				&& it->second.order < best->order))) continue;
			best = &it->second;
			best_rank = rank;
		}
		return best && best_rank != by_member && has_tuple(*best) ? &best->slots : nullptr;
	}

	// As in definition_places::put, a recurrence also replaces the
	// ordinary definition whose calls now ask for its fixed point.
	void record(io_context<node>& ctx, tref expanded, adt_parameters<node> slots) const {
		// Read the expanded head, where aliases already name their base
		// types. A scalar-only head can acquire a tuple overload later.
		const auto types = off_head_params<node>(expanded);
		for (size_t i = 0, pos = 0; pos < types.size(); ++i) {
			if (!slots.empty() && !slots[i].empty()) {
				pos += slots[i].size();
				continue;
			}
			if (const size_t type = types[pos++]) {
				if (slots.empty()) slots.resize(types.size());
				slots[i].push_back({ {}, get_ba_type_tree<node>(type) });
			}
		}
		const auto head = key(types.size());
		auto& known = ctx.adt_formals;
		if (head[2]) known.erase({ head[0], head[1], 0 });
		size_t order = 0;
		for (auto it = known.lower_bound({ head[0], 0, 0 });
			it != known.end() && it->first[0] == head[0]; ++it)
			order = std::max(order, it->second.order + 1);
		known[head] = { std::move(slots), order };
	}
};

template <NodeType node>
result<std::pair<trefs, bool>> adt_flatten_rewrite_ref_args(
		const adt_callee<node>& callee, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style,
		io_context<node>* ctx, tref ref, adt_parameters<node>* formals)
{
	using tau = tree<node>;
	result<std::pair<trefs, bool>> r;
	const tref sym = callee.sym, ref_args_node = callee.args;
	// Resolve once before a bare literal borrows any members. Thus a pair
	// and a triple can both be written as f(X), also for nested tuples.
	std::vector<adt_resolution<node>> args;
	args.reserve(tau::get(ref_args_node).children_size());
	auto known_type = [&](tref value) -> tref {
		const size_t id = value ? get_effective_ba_type<node>(value) : 0;
		if (!id) return nullptr;
		const tref type = get_ba_type_tree<node>(id);
		if (tref base = reg.alias_target(adt_type_name<node>(type))) return base;
		return type;
	};
	// A constant application has no definition or parameters to match.
	const bool check_types = ref && !head_style && ctx;
	bool any_tuple = false;
	for (tref ra : tau::get(ref_args_node).children()) {
		const tref content = tau::get(ra)[0].first();
		TAU_TRY(auto arg, adt_resolve_term<node>(content, reg, scopes, ctx));
		if (!head_style) arg.expand_constant(reg);
		if (!arg.members.empty()) {
			any_tuple = true;
			// A written tuple has positions in place of member names.
			// Its explicitly typed values still constrain the call.
			if (check_types) for (auto& m : arg.members)
				if (m.term && !m.base_type) m.base_type = known_type(tau::get(m.term).first());
		} else if (check_types && !arg.bare_constant() && !arg.scalar_type) {
			arg.scalar_type = arg.base_type ? arg.base_type : arg.alias_target;
			if (!arg.scalar_type) arg.scalar_type = known_type(content);
		}
		args.push_back(std::move(arg));
	}
	const auto* applied = head_style || !ref ? nullptr : scopes.application<node>(ref);
	const bool bound = applied && applied->binder;
	// f(0) below a tuple binder f is no call of a definition, also where it
	// stands as a formula. Only a tuple of functions can be applied.
	if (const auto type = reg.lookup(bound ? applied->adt_sid : 0);
		type.tuple && !type.arguments)
			return r.with_error(code::type_error,
				"a variable of a tuple type is applied to arguments",
				{{label::name, adt_flatten_head_str<node>(sym)}});
	const auto* pinned = check_types && !bound ? callee.parameters(*ctx, args) : nullptr;

	trefs new_args;
	bool changed = false;
	tref misplaced = nullptr;
	size_t pos = 0;
	for (tref ra : tau::get(ref_args_node).children()) {
		const size_t i = pos++;
		auto& arg = args[i];
		tref bf = tau::get(ra).first(), content = tau::get(bf).first();
		const auto* layout = pinned && adt_callee<node>::tuple_slot((*pinned)[i])
			? &(*pinned)[i] : nullptr;
		// A bare 0 or 1 inherits the recorded type, even after a
		// redeclaration of its name.
		if (layout && arg.bare_constant())
			arg.take_members(*layout);
		const bool has_tuple = !arg.members.empty();
		if (pinned && !misplaced && has_tuple != (layout != nullptr)) misplaced = bf;
		if (!has_tuple) {
			TAU_TRY(tref rc, adt_scalar_term<node>(ra, arg, reg, scopes, ctx));
			changed = changed || rc != ra;
			new_args.push_back(rc);
			continue;
		}
		if (layout && !arg.match_formal(*layout, arg.members))
			return r.with_error(code::type_error,
				"a tuple argument does not have the members its definition "
				"was read with",
				{{label::name, adt_flatten_head_str<node>(sym)},
				 {label::value, adt_flatten_describe<node>(content)}});

		changed = true;
		if (formals && formals->empty())
			formals->resize(tau::get(ref_args_node).children_size());
		for (const auto& m : arg.members) {
			if (formals)
				(*formals)[i].push_back({ { m.path.begin(), m.path.end() }, m.base_type });
			new_args.push_back(tau::get(tau::ref_arg, arg.term(m, head_style)));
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

template <NodeType node>
result<tref> adt_flatten_rewrite_ref(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, bool head_style, io_context<node>* ctx)
{
	using tau = tree<node>;

	result<tref> r;
	adt_callee<node> ref(n);
	if (head_style && ref.args) for (tref ra : tau::get(ref.args).children())
		adt_flatten_bind<node>(tau::get(ra)[0].first(), reg, *scopes.open.back());
	adt_parameters<node> formals;
	TAU_TRY(auto args_pair, adt_flatten_rewrite_ref_args<node>(ref,
		reg, scopes, head_style, ctx, n, head_style && ctx ? &formals : nullptr));
	auto& [new_args, changed] = args_pair;

	const auto type = reg.lookup(adt_type_name<node>(ref.typed));
	if (type.tuple)
		return r.with_error(code::type_error,
			"tuple-typed ref result is not allowed",
			{{label::value, adt_flatten_head_str<node>(ref.sym)}});
	if (type.base) {
		ref.typed = type.base;
		changed = true;
	}

	for (tref* child : { &ref.fallback, &ref.offsets }) {
		if (!*child) continue;
		TAU_TRY(tref rc, adt_flatten_rewrite<node>(*child, reg, scopes, ctx));
		changed = changed || rc != *child;
		*child = rc;
	}

	if (changed) {
		trefs children{ ref.sym };
		if (ref.offsets) children.push_back(ref.offsets);
		children.push_back(tau::get(tau::ref_args, new_args));
		if (ref.typed) children.push_back(ref.typed);
		if (ref.fallback) children.push_back(ref.fallback);
		n = tau::get(tau::ref, children);
	}
	if (head_style && ctx) ref.record(*ctx, n, std::move(formals));
	return r.with_value(n);
}

// Read the head once, including types supplied by the body. A specification
// makes all these heads visible before any of the bodies is expanded.
template <NodeType node>
result<void> adt_definition_head(tref n, const adt_registry<node>& reg,
		adt_scope_stack& scopes, io_context<node>* ctx)
{
	using tau = tree<node>;
	result<void> r;
	const auto& rule = tau::get(n);
	auto& def = scopes.definitions[n];
	tref head = unwrap_to_ref<node>(rule.first());
	if (!head) return r;
	adt_restore_scopes restore{ scopes };
	scopes.open.push_back(&def.local);
	for (tref part : { head, rule.second() })
		if (!r.merge_take(adt_flatten_collect_local_walk<node>(part, reg, def.local, scopes)))
			return r;
	TAU_TRY(tref expanded, adt_flatten_rewrite_ref<node>(head, reg, scopes, true, ctx));
	// Inference can have wrapped a stored head in bf/bf_ref or wff/wff_ref.
	def.head = expanded == head ? rule.first() : head == rule.first() ? expanded
		: rule[0].replace(head, expanded);
	return r;
}

template <NodeType node>
result<tref> adt_flatten_rewrite_rec_relation(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	// A definition entered on its own becomes visible at this point.
	if (!scopes.definitions.contains(n)) {
		TAU_TRY_VOID(adt_definition_head<node>(n, reg, scopes, ctx));
	}
	auto entry = scopes.definitions.extract(n);
	auto& def = entry.mapped();
	if (!def.head) return r.with_value(n);
	adt_restore_scopes restore{ scopes };
	scopes.open.push_back(&def.local);
	const auto& rule = tau::get(n);
	TAU_TRY(tref body, adt_flatten_rewrite<node>(rule.second(), reg, scopes, ctx));
	return r.with_value(def.head == rule.first() && body == rule.second() ? n
		: tau::get(tau::rec_relation, def.head, body));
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
	// A typed 0 or 1 needs a tuple or another literal opposite it.
	// Only between literals do we build a constant for each member.
	const bool constants = a.constant && b.constant;
	if (constants) {
		a.expand_constant(reg);
		b.expand_constant(reg);
	}
	const bool left_tuple = !a.members.empty(), right_tuple = !b.members.empty();
	if (!left_tuple && !right_tuple) {
		TAU_TRY(tref lhs, adt_scalar_term<node>(left, a, reg, scopes, ctx));
		TAU_TRY(tref rhs, adt_scalar_term<node>(right, b, reg, scopes, ctx));
		return r.with_value(tau::get(atom(lhs, rhs)).first());
	}

	if (left_tuple != right_tuple) {
		const auto& tuple = left_tuple ? a : b;
		auto& value = left_tuple ? b : a;
		const tref one = left_tuple ? right : left;
		if (value.constant_type) {
			const auto& c = tau::get(value.constant);
			if (!tuple.matches(reg.members(value.constant_type)))
				return r.with_error(code::type_error,
					"the type of the constant differs from the type of the tuple",
					{{label::name, c.is(tau::bf_t) ? "1" : "0"},
					 {label::type_name, dict(value.constant_type)}});
			value.broadcast = tau::get(tau::bf,
				tau::get_typed(c.get_type(), trefs{}, c.get_ba_type()));
		} else if (value.bare_constant()) value.broadcast = one;
		else {
			// a tuple inside the one value is the fault to name: `f(x)' = (x, y)`
			TAU_TRY(value.broadcast, adt_scalar_term<node>(one, value, reg, scopes, ctx));
			if (!value.constant) return r.with_error(code::type_error,
				"a tuple is compared with a tuple of the same members or with 0 "
				"or 1; compare its members one by one with anything else: "
				+ std::to_string(tuple.members.size()) + " member(s) vs one value",
				{{label::name, shown(left_tuple ? left : right)}, {label::value, shown(one)}});
		}
	} else if (size_t i = 0; !a.matches(b.members, &i)) {
		if (constants) return r.with_error(code::type_error,
			"the type of the constant differs from the type of the other constant",
			{{label::name, dict(a.constant_type)}, {label::value, dict(b.constant_type)}});
		if (a.members.size() != b.members.size())
			return r.with_error(code::type_error,
				std::string("shape mismatch in a tuple ") + (eq ? "equality" : "inequality")
				+ ": " + std::to_string(a.members.size()) + " member(s) vs "
				+ std::to_string(b.members.size()),
				{{label::name, shown(left)}, {label::value, shown(right)}});
		return r.with_error(code::type_error, !a.members[i].same_path(b.members[i])
				? "tuple equality or inequality members have different paths"
				: "tuple equality or inequality members differ in type",
			{{label::name, a.shown(i)}, {label::value, b.shown(i)}});
	}

	tref combined = nullptr;
	const auto& lhs = a.layout(b);
	const auto& rhs = b.layout(a);
	for (size_t i = 0; i < lhs.size(); ++i) {
		tref current = atom(a.term(lhs[i]), b.term(rhs[i]));
		combined = !combined ? current : eq ? tau::build_wff_and(combined, current)
			: tau::build_wff_or(combined, current);
	}
	return r.with_value(tau::get(combined).first());
}

// A stream holds a function as its values at zeros and ones, each a stream of an element
// with a name of its own, `o.b01`, which second_order::detail::linker::stream_at reads.
// Every declaration gets them here: of the function @p m, whose type is @p written in the
// text, below its path. Listing all 2^n is the way for a small n only.
template <NodeType node>
result<std::vector<adt_member<node>>> adt_stream_rows(const adt_member<node>& m,
		size_t written)
{
	result<std::vector<adt_member<node>>> r;
	second_order::detail::linker<node> tables;
	const auto* f = tables.stream_table(m.base_type);
	if (!f) return r.with_error(code::type_error, "the type "
		+ ba_types<node>::name_or_invalid(written).substr(1)
		+ " is for the functions of ex and all. For a stream, "
		+ tables.error.value_or("write its algebra and arity"));
	std::vector<adt_member<node>> rows;
	const tref base = get_ba_type_tree<node>(get_ba_type_id<node>(f->typed));
	for (second_order::point p(tables.points(f->dims)); p; ++p) {
		poll_limits();
		rows.push_back({ m.path, base, true });
		rows.back().path.push_back(dict(tables.stream_row(p)));
	}
	return r.with_value(std::move(rows));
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
	const auto* declared = reg.stream(root);
	// The layout keeps a member that is a function whole, for the reads of it.
	std::vector<adt_member<node>> parts;
	if (declared) for (const auto& m : declared->fields.members) {
		if (!second_order::detail::function_syntax<node>::is_function_type(
			tau::get(m.base_type).first()))
		{
			parts.push_back(m);
			continue;
		}
		TAU_TRY(auto rows, adt_stream_rows<node>(m, get_ba_type_id<node>(m.base_type)));
		std::ranges::move(rows, std::back_inserter(parts));
	}
	if (!ctx) return r.with_value(declared ? nullptr
		: adt_flatten_rewrite_constant<node>(n, reg));

	auto old = ctx->adt_streams.find(root);
	const bool known = old != ctx->adt_streams.end();
	const bool tuple = declared != nullptr;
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
	if (!known || syntax_child(def, tau::typed)) {
		layout.root_name_sid = root;
		layout.type_sid = declared->tuple;
		for (const auto& m : parts) {
			auto member = build_canonized_io_var<node>(adt_member_name(name, m.path));
			layout.components.push_back({ m.path, tau::geth(member),
				m.base_type, m.entry });
		}
	} else layout = std::move(old->second);
	layout.is_input = input;
	layout.stream_id = id;
	for (const auto& c : layout.components) streams[c.io_var] = id;
	ctx->adt_streams[root] = std::move(layout);
	return r.with_value(tref{ nullptr });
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
	// A cast holds its type in the id. Leave a parameter on a declared
	// name for the parser to refuse. adt_flatten refuses a tuple type.
	if (t.is(tau::bf_cast)) {
		tref dest = get_ba_type_tree<node>(ba_type);
		if (tref base = reg.alias_target(adt_type_name<node>(dest));
			base && !syntax_child(tau::get(dest)[0], tau::subtype)) {
			ba_type = get_ba_type_id<node>(base);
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
	trefs out;
	bool changed = false;
	for (size_t i = 0; i + 1 < kids.size(); i += 2) {
		poll_limits();
		tref match = kids[i], with = kids[i + 1];
		TAU_TRY(auto a, adt_resolve_term<node>(content(match), reg, scopes, ctx));
		tref fm = nullptr;
		if (a.members.empty()) {
			TAU_TRY(fm, adt_scalar_term<node>(match, a, reg, scopes, ctx, true));
		}
		tref value = content(with);
		TAU_TRY(auto b, adt_resolve_term<node>(value, reg, scopes, ctx));
		if (a.members.empty()) {
			TAU_TRY(tref fw, adt_scalar_term<node>(with, b, reg, scopes, ctx, true));
			changed = changed || fm != match || fw != with;
			out.push_back(fm);
			out.push_back(fw);
			continue;
		}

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
		else if (a.head && b.plain_variable() && tau::get(value).children_size() == 1)
			b.flat_name = adt_flatten_head_str<node>(b.head);
		else return refuse("a tuple is replaced member by member: "
			"replace it by 0, 1 or a variable of its type");

		changed = true;
		const auto& values = b.layout(a);
		for (size_t j = 0; j < a.members.size(); ++j) {
			out.push_back(a.term(a.members[j], true));
			out.push_back(b.term(values[j], true));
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
		case tau::cli_command: {
			// A definition in the argument of a command ends with the
			// command. Only a definition command changes the session.
			std::optional<scoped_value<decltype(ctx->adt_formals)>> saved;
			if (ctx && !t.child_is(tau::def_rr_cmd) && t.find_top(is<node, tau::rec_relation>))
				saved.emplace(ctx->adt_formals, ctx->adt_formals);
			TAU_TRY(tref child, adt_flatten_rewrite<node>(t.first(), reg, scopes, ctx));
			value = child == t.first() ? n : tau::get(t.value, child);
			break;
		}
		case tau::definitions: case tau::spec_multiline: {
			for (tref g : t.children()) if (tau::get(g).is(tau::rec_relation)) {
				TAU_TRY_VOID(adt_definition_head<node>(g, reg, scopes, ctx));
			}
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
			if (nt == tau::bf_and) {
				TAU_TRY(tref call, adt_flatten_as_call<node>(n, reg, scopes));
				if (call != n) {
					n = call;
					continue;
				}
			} else {
				TAU_TRY(bool tuple, adt_has_members<node>(n, reg, scopes));
				if (tuple) return adt_tuple_out_of_place<node>(n);
			}
		}
		[[fallthrough]];
		case tau::op_call:
			// A constant can get its function type from another occurrence.
			// Its arguments have the same positions as those of a named call.
			if (nt == tau::op_call && t.child_is(tau::uconst_name)) {
				trefs parts{ t.first() }, args;
				for (tref c : t.children()) {
					if (tau::get(c).is(tau::bf)) args.push_back(c);
					if (tau::get(c).is(tau::typed)) {
						TAU_TRY(tref type, adt_flatten_rewrite<node>(c, reg, scopes, ctx));
						parts.push_back(type);
					}
				}
				const adt_callee<node> call(t.first(), args);
				TAU_TRY(auto flat, adt_flatten_rewrite_ref_args<node>(call, reg,
					scopes, false, ctx, nullptr, nullptr));
				for (tref a : flat.first) parts.push_back(tau::get(a).first());
				value = tau::get(t.value, parts);
				break;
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
	if (!syntax_child(tau::get(n), tau::member_path)) return r.with_value(true);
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
	tref typed = syntax_child(tau::get(n), tau::typed);
	if (!typed) return r.with_value(true);
	size_t type = adt_type_name<node>(typed), unknown = 0;
	// A declared alias or tuple may itself name an undeclared type.
	// A function type gets its own diagnostic later.
	auto check = [&](size_t name) {
		if (name && dict(name) != "bf" && !pack_owns_ba_type_name<node>(dict(name)))
			unknown = name;
	};
	const auto declared = reg.lookup(type);
	if (declared.tuple) {
		if (declared.arguments) return r.with_error(code::type_error,
			"for a transformation write one stream per result and one element per row, "
			"as in type Rows = {b0:sbf, b1:sbf}",
			{{label::name, dict(type)}, {label::value, adt_flatten_describe_var<node>(n)}});
		for (const auto& m : reg.fields_of(declared.tuple).members) {
			check(adt_type_name<node>(m.base_type));
			if (unknown) break;
		}
	} else check(declared.base ? adt_type_name<node>(declared.base) : type);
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
		trefs ch = t.get_children();
		bool changed = false;
		for (tref& c : ch) {
			const auto& inner = tau::get(c);
			if (!inner.is(tau::type)) continue;
			const auto type = reg.lookup(inner.get_string_id());
			if (type.tuple) {
				if (!r.has_error()) r.error(code::type_error, "a function "
					"or an operator takes and gives elements of a "
					"Boolean algebra, not tuples: write one argument, or "
					"one function, for each member", {{label::name, inner.get_string()}});
				return n;
			}
			if (!type.base) continue;
			c = tau::trim_right_sibling(tau::get(type.base).first());
			changed = true;
		}
		return changed ? tau::get(t.value, ch) : n;
	};
	tref out = post_order<node>(spec).apply_unique(resolve);
	if (r.has_error()) return r;
	return r.with_value(out);
}

template <NodeType node>
struct stream_use {
	std::shared_ptr<const stream_layout<node>> layout;
	bool bare = false, wire = false;
};

template <NodeType node>
result<bool> read_stream_layout(tref n, bool resolved_aliases, const adt_registry<node>& reg,
	const io_context<node>* ctx, std::map<size_t, stream_use<node>>& streams)
{
	using tau = tree<node>;
	using layout = stream_layout<node>;
	result<bool> r;
	const auto& t = tau::get(n);
	const bool read = t.is(tau::variable);
	const size_t root = adt_flatten_var_key<node>(t.first()).first;
	const tref typed = syntax_child(t, tau::typed);
	auto [it, fresh] = streams.try_emplace(root);
	auto& use = it->second;
	use.wire |= !read || (ctx && ctx->adt_streams.contains(root));
	if (fresh && ctx) {
		// A second raw parse can replace an I/O registration until
		// update_types has accepted it as a typed declaration.
		auto wire = ctx->adt_streams.find(root);
		auto known = ctx->layouts.find(root);
		if (known != ctx->layouts.end()) {
			if (read || !typed || wire == ctx->adt_streams.end() || wire->second.typed)
				use.layout = known->second;
		} else if (size_t type = ctx->type_of(build_canonized_io_var<node>(dict(root)));
			type && !is_untyped<node>(type))
				use.layout = std::make_shared<layout>(layout{ type, type });
	}
	if (read && syntax_child(t, tau::member_path))
		return r.with_value(true);

	// Keep the spelling even when the algebra inside a function type
	// was an alias. Compare by the resolved type.
	tref annotation = typed;
	if (resolved_aliases && typed) {
		TAU_TRY(annotation, adt_flatten_function_types<node>(typed, reg));
	}
	const size_t sid = adt_type_name<node>(annotation);
	const size_t written = typed ? get_ba_type_id<node>(typed) : t.get_ba_type();
	if (!written || is_untyped<node>(written)) use.bare |= read;
	else {
		const size_t type = reg.is_alias(sid)
			? get_ba_type_id<node>(reg.alias_target(sid))
			: annotation == typed ? written : get_ba_type_id<node>(annotation);
		// A spec or a run can retain its stream after the type declaration
		// itself has gone out of scope. An explicit new declaration wins
		// for resolving the annotation and must still match the old one.
		if (use.layout && use.layout->tuple && !reg.defines(sid)
			&& (sid == use.layout->tuple || written == use.layout->written))
			return r.with_value(true);
		layout next{ written, type, reg.lookup(sid).tuple };
		// Two element types still go to the BA resolver, which can
		// complete a type that leaves its width open.
		if (use.layout) {
			if (!use.layout->tuple && !next.tuple && !use.layout->table() && !next.table())
				return r.with_value(true);
			bool same = use.layout->tuple == next.tuple;
			if (same && next.tuple) {
				adt_resolution<node> pinned;
				pinned.take_members(use.layout->fields.members);
				same = pinned.matches(reg.fields_of(next.tuple).members);
			} else if (same) same = use.layout->type == next.type;
			if (!same)
				return r.with_error(code::type_error,
					stream_type_conflict<node>(dict(root), *use.layout, next));
		} else {
			if (next.tuple) {
				next.fields.members = reg.members(sid);
				// The stream can outlive the declaration of its type.
				for (auto& m : next.fields.members)
					m.base_type = get_ba_type_tree<node>(get_ba_type_id<node>(m.base_type));
			}
			use.layout = std::make_shared<layout>(std::move(next));
		}
	}
	return r.with_value(true);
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
	bool paths = false, tuples = false, nested_types = false, parameters = false;
	trefs streams, casts;
	bool definitions = false, calls = false, command = false;
	trefs inputs, outputs, stated;
	auto collect = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::type)) {
			if (adt_is_transformation<node>(n)) types = true;
			else if (!nested_types) nested_types = syntax_child(t, tau::type) != nullptr;
		} else if (t.is(tau::type_def)) types = true;
		else if (t.is(tau::bf_tuple)) tuples = true;
		else if (t.is(tau::member_path)) paths = true;
		else if (t.is(tau::input_def) || t.is(tau::output_def)) {
			(t.is(tau::input_def) ? inputs : outputs).push_back(n);
			streams.push_back(n);
		} else if (t.is(tau::variable) && t.child_is(tau::io_var))
			streams.push_back(n);
		else if (t.is(tau::subtype)) parameters = true;
		else if (t.is(tau::bf_cast)) casts.push_back(n);
		else if (t.is(tau::ref)) calls = true;
		else if (t.is(tau::cli_command)) {
			// A definition in the argument of a command ends with it.
			command = true;
			if (t.child_is(tau::def_rr_cmd)) stated.push_back(t[0].first());
		} else if (t.is(tau::rec_relation)) {
			definitions = true;
			if (!command) stated.push_back(n);
		}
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
		}

	// Declarations were checked while resolving them. Check annotations
	// even on occurrences that will disappear during flattening.
	if (parameters && !reg.empty()) {
		for (tref t : tau::get(spec).select_all(is<node, tau::typed>)) {
			tref type = syntax_child(tau::get(t), tau::type);
			if (!type) continue;
			const auto& name = tau::get(type);
			if (reg.defines(name.get_string_id())
				&& !adt_check_parameter(r, name.get_string_id(), syntax_child(name, tau::subtype)))
				return r;
		}
	}

	// TODO (MEDIUM) cast a tuple to a tuple with the same number of members in
	// the same order, each member to the same type or a bv to a wider bv. The
	// member names do not matter.
	if (!reg.empty()) for (tref c : casts) {
		const size_t name = adt_type_name<node>(
			get_ba_type_tree<node>(tau::get(c).get_ba_type()));
		if (reg.is_tuple(name)) return r.with_error(code::type_error,
			"a cast of a tuple type is not implemented",
			{{label::name, dict(name)}});
	}

	bool resolved_aliases = false;
	if (nested_types && !reg.empty()) {
		TAU_TRY(tref resolved, adt_flatten_function_types<node>(spec, reg));
		// a bf<A>[n->k] over an alias A is known by the name of its algebra
		if (resolved != spec) {
			resolved_aliases = true;
			spec = resolved;
			auto named = adt_registry<node>::build(spec, session_type_defs);
			if (named.has_value()) reg = std::move(named.value());
		}
	}

	// Read every occurrence before replacing any tuple or table by its
	// parts. The original annotation still knows the spelling of an alias.
	std::map<size_t, stream_use<node>> uses;
	bool pinned = false;
	if (!reg.empty() || nested_types || parameters || (ctx && !ctx->layouts.empty())) {
		for (tref n : streams)
			if (!r.merge_take(read_stream_layout<node>(n, resolved_aliases, reg, ctx, uses)))
				return r;
		for (auto& [root, use] : uses) if (auto& l = use.layout) {
			if (l->table() && !use.wire && use.bare)
				return r.with_error(code::type_error, "write the function type "
					+ ba_types<node>::name_or_invalid(l->written).substr(1)
					+ " at every read of " + dict(root));
			if (l->table() && use.wire && l->fields.members.empty()) {
				auto rows = std::make_shared<stream_layout<node>>(*l);
				TAU_TRY(rows->fields.members, adt_stream_rows<node>(
					{ {}, get_ba_type_tree<node>(l->type) }, l->written));
				l = std::move(rows);
			}
			if (l->tuple || (use.wire && l->table())) {
				reg.pin_stream(root, l);
				pinned = true;
			}
			if (ctx && (l->tuple || l->table())) ctx->layouts.insert_or_assign(root, l);
			else if (ctx) ctx->layouts.erase(root);
		}
		// A declaration supplies the same annotation as an explicit
		// o[t]:bf<B>[m->1]. Without it the grammar reads o[t](x)
		// as an indexed reference. Leave ordinary recurrences alone.
		auto table_type = [&](size_t root) -> tref {
			const auto* l = reg.stream(root);
			if (!l && ctx && ctx->adt_streams.contains(root)) {
				auto it = ctx->layouts.find(root);
				if (it != ctx->layouts.end()) l = it->second.get();
			}
			return l && l->table() ? get_ba_type_tree<node>(l->type) : nullptr;
		};
		auto annotate = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.is(tau::variable) && t.child_is(tau::io_var) && t.children_size() == 1) {
				if (tref type = table_type(t[0][0].get_string_id()))
					return tau::get(tau::variable, t.first(), type);
			}
			if (!t.is(tau::bf_ref) || !t.child_is(tau::ref) || t.children_size() != 1)
				return n;
			const adt_callee<node> call(t.first());
			if (!call.offsets || tau::get(call.offsets).children_size() != 1
				|| !call.args || call.fallback) return n;
			tref type = table_type(tau::get(call.sym).get_string_id());
			if (!type) return n;
			tref io = tau::get(tau::io_var, tau::build_var_name(tau::get(call.sym).get_string()),
				tau::get(call.offsets).first());
			trefs args{ tau::build_sym(tau::get(io).to_str()), call.args };
			if (call.typed) args.push_back(call.typed);
			return tau::get(tau::bf_ref, tau::get(tau::ref, args),
				tau::get(tau::variable, io, type));
		};
		if (pinned || (ctx && !ctx->adt_streams.empty()))
			spec = post_order<node>(spec).apply_unique(annotate);
	}

	// The text of a tau constant can use a stream from the session
	// even when it is read apart from the session's type declarations.
	bool expand = !reg.empty() || tuples || pinned;
	if (!expand && ctx)
		expand = std::ranges::any_of(ctx->adt_streams | std::views::values,
			[](const auto& stream) { return stream.type_sid; })
			|| (calls && std::ranges::any_of(ctx->adt_formals | std::views::values,
				adt_callee<node>::has_tuple));
	if (!expand) {
		// A type declared later can give this name a second definition.
		if (ctx && !tau_constant_body_depth) for (tref d : stated)
			if (tref head = unwrap_to_ref<node>(tau::get(d).first())) {
				const adt_callee<node> callee(head);
				callee.record(*ctx, head, {});
			}
		if (!paths) return r.with_value(spec);
		auto fold = [](tref n) {
			return tau::get(n).is(tau::variable) ? adt_flatten_fold_uconst_member<node>(n) : n;
		};
		return r.with_value(pre_order<node>(spec).apply_unique_until_change(fold));
	}

	adt_scope_stack scopes;
	adt_scope global;
	scopes.open.push_back(&global);
	if (!r.merge_take(adt_flatten_collect_local_walk<node>(spec, reg, global, scopes)))
		return r;

	// A standalone parse has the same parameter layouts as a session,
	// for the lifetime of this text.
	std::optional<io_context<node>> local;
	if (definitions && !ctx) ctx = &local.emplace();
	// A definition in the braces of a constant ends with the constant.
	std::optional<scoped_value<decltype(ctx->adt_formals)>> saved;
	if (definitions && tau_constant_body_depth)
		saved.emplace(ctx->adt_formals, ctx->adt_formals);
	TAU_TRY(tref flattened, adt_flatten_rewrite<node>(spec, reg, scopes, ctx));
	return r.with_value(flattened);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
