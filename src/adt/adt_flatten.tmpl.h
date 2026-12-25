// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
#define __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "adt_flatten.h"
#include "global_limits.h"
#include "parse_error_hint.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "adt"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// adt_flatten
//
// Shapes relied on below, all pre-infer_ba_types (see parser/tau.tgf and the
// "typed child stripping after inference" tests in test_ba_types_inference.cpp
// for confirmation that these survive intact with infer_ba_types = false):
//
//   variable     -> (uconst|io_var|var_name) [member_path] [typed]
//   member_path  -> member_name+                (dotted path, outer -> inner)
//   typed        -> type [subtype]               (same shape as adt_member's
//                                                  base_type, see adt_types.h)
//   io_var       -> var_name offset               (io_var_name retypes to
//                                                   var_name at parse time)
//
// Every wff-category value is wrapped in a `wff` node and every bf-category
// value in a `bf` node (one wrapper per grammar reference site -- see
// tree<node>::build_wff_and / build_bf_eq / get_0 / get_1 for the same
// convention); a quantifier's bound variable is a plain, unwrapped
// `variable` node. tree<node>::build_* static constructors (declared in
// tau_tree.h, defined in tau_tree_builders.tmpl.h) build exactly this shape,
// so they are used throughout instead of hand-rolling wrapper nodes --
// deferred template instantiation makes the forward use safe: by the time
// any of these are actually instantiated (a test .cpp calling
// adt_flatten<node_t>), tau.h has already pulled in tau_tree_builders.tmpl.h.

// One scope entry: the variable's ADT-type-name sid, plus whether this
// scope's OWN quantifier binds that variable (as opposed to the type having
// been fixed by some other, non-binding annotation found in the same
// scope -- see the "annotation propagates in scope" vs. "conflicting
// annotations" tests for why these are different variables in the same
// local map). Only a quantifier's own bound variable or a rec_relation's
// formal parameter is ever marked is_binder; every other entry (including the whole outermost/global scope,
// which has no binder at all) stays false. Used by pass 2 to decide whether
// a rewritten occurrence needs its own `typed` annotation: a bound
// variable's flat members get it once, on the binder, and every other
// (body) occurrence stays bare -- exactly like an ordinary (non-ADT)
// quantified variable; a genuinely free tuple-typed variable has no binder
// to carry the annotation, so every flattened occurrence keeps it.
struct adt_scope_entry {
	size_t adt_sid = 0;
	bool is_binder = false;
	// Set when this scope's own binder or formal of the name is not a tuple:
	// it has a scalar type or no type (see adt_flatten_bind). A lookup of
	// the name stops here, so an outer tuple of the name stays outside the
	// scope. adt_sid can then still come from an annotation in the scope
	// that conflicts with the binder.
	bool hides = false;
	// For a binder with a member path (`ex x.a`): that path. Only the
	// occurrences that reach the bound member (the path or a longer one) are
	// bound; the other members of the same tuple stay free and keep their
	// annotation. Empty for a binder of the whole variable.
	std::vector<size_t> binder_path{};
};

// A name in a scope: its dict id, and whether it names a stream. A stream
// `o[t]` and a variable or constant `o` are two names, so the type of one
// never types the other.
using adt_scope_key = std::pair<size_t, bool>;

// A scope stack of name -> adt_scope_entry maps, one map per open
// quantifier scope plus the outermost/global one (index 0). Not templated on
// node: sids are plain dict ids either way.
using adt_scope_stack = std::vector<std::map<adt_scope_key, adt_scope_entry>>;

// First direct child of n with nonterminal nt, or nullptr if none.
template <NodeType node>
tref adt_flatten_find_child(tref n, size_t nt) {
	using tau = tree<node>;
	for (tref c : tau::get(n).get_children())
		if (tau::get(c).is(nt)) return c;
	return nullptr;
}

// The scope key of a variable's head (var_name/io_var/uconst_name),
// ignoring an io_var's offset, so that e.g. `x` and `x.a` (and `p[t]` and
// `p[t-1]`) share one scope entry.
template <NodeType node>
adt_scope_key adt_flatten_var_key(tref head) {
	using tau = tree<node>;
	auto t = tau::get(head);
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
		for (tref c : tau::get(mp).get_children())
			s += "." + tau::get(c).get_string();
	return s;
}

// -----------------------------------------------------------------------------
// Shared ADT-type resolution for one `variable` node (bare or with a member
// path), used identically by generic-context rewriting, tuple-equality
// classification, and quantifier-binder expansion.

/// What one `variable` occurrence resolves to: not an ADT, an alias, a full
/// path to a base member (k_full_leaf), or a whole tuple or tuple-valued
/// prefix (k_partial, listing every flat member below it).
template <NodeType node>
struct adt_resolution {
	enum kind_t { k_not_adt, k_alias, k_full_leaf, k_partial } kind = k_not_adt;
	tref alias_target = nullptr;   ///< valid iff kind == k_alias
	bool locally_typed = false;    ///< this occurrence's own `typed` gave the type
	bool is_bound = false;         ///< type came from a scope entry whose quantifier
	                                ///< binds this variable (k_full_leaf/k_partial only)
	std::string flat_name;         ///< valid iff kind == k_full_leaf
	tref base_type = nullptr;      ///< valid iff kind == k_full_leaf
	// One reachable member under a k_partial resolution: its full dotted
	// display name (head + full path), base type, and PATH SUFFIX relative
	// to the resolved prefix (adt_member::path with the matched prefix
	// stripped). The suffix -- not the display name, which starts with
	// whatever head/prefix reached it -- is what structurally IDENTIFIES a
	// member, so two k_partial resolutions reached through different
	// variables/prefixes can still be compared member-for-member (see
	// adt_flatten_rewrite_equality's shape check).
	struct member_ref { std::string name; tref base_type; std::vector<size_t> suffix; };
	std::vector<member_ref> members; ///< valid iff kind == k_partial
	tref head = nullptr;           ///< the occurrence's own head (io_var/var_name/
	                                ///< uconst), always set; used by
	                                ///< adt_flatten_build_flat_var to preserve an
	                                ///< io_var's offset/shift when synthesizing a
	                                ///< flat member variable (see that function).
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
	using tt = typename tau::traverser;

	result<adt_resolution<node>> rep;
	adt_resolution<node> r;
	tref head = tau::get(var_node).first();
	r.head = head;
	tref member_path_node = adt_flatten_find_child<node>(var_node, tau::member_path);
	tref typed_node = adt_flatten_find_child<node>(var_node, tau::typed);

	std::vector<size_t> path_sids;
	if (member_path_node)
		for (tref c : tau::get(member_path_node).get_children())
			path_sids.push_back(tau::get(c).get_string_id());

	// An annotation after a member path types that member, not the head; it
	// is checked against the member's declared type below.
	size_t adt_sid = 0; bool have = false; bool scalar_annotation = false;
	if (typed_node && path_sids.empty()) {
		size_t tname = tt(typed_node) | tau::type | tt::data;
		if (reg.defines(tname)) { adt_sid = tname; have = true; r.locally_typed = true; }
		else scalar_annotation = true;
	}
	auto conflict = [&] {
		return rep.with_error(code::type_error,
			"conflicting type annotations for "
				+ adt_flatten_head_kind<node>(head),
			{{label::name, adt_flatten_head_str<node>(head)}});
	};
	bool is_bound = false;
	// Search the scopes from the innermost out. A binder of the name that is
	// not a tuple hides every outer entry: the occurrence is that binder. A
	// tuple annotation on it then conflicts with the binder, and so does a
	// scalar annotation on a name a scope types as a tuple. An alias of a
	// base type is that type, `ex b:bv[2] (b:A = 0)` with A = bv[2], and
	// whether it is the binder's own is for the inference to say.
	bool is_stream = tau::get(head).is(tau::io_var);
	adt_scope_key key = adt_flatten_var_key<node>(head);
	// A stream read as the type it was declared with keeps that tuple
	// layout, also when its type name was declared again as an alias.
	auto pinned_as = [&](size_t sid) {
		return is_stream ? reg.stream_members(key.first, sid) : nullptr;
	};
	for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
		auto f = it->find(key);
		if (f == it->end()) continue;
		const adt_scope_entry& e = f->second;
		if (e.hides) {
			if (have && (!reg.is_alias(adt_sid) || pinned_as(adt_sid)))
				return conflict();
			break;
		}
		if (!e.adt_sid) continue;
		if (scalar_annotation && (reg.is_tuple(e.adt_sid) || pinned_as(e.adt_sid)))
			return conflict();
		if (!have) {
			adt_sid = e.adt_sid; have = true;
			// An occurrence that does not reach the member a member-path
			// binder binds is not bound by it.
			is_bound = e.is_binder && path_sids.size() >= e.binder_path.size()
				&& std::equal(e.binder_path.begin(), e.binder_path.end(),
					path_sids.begin());
		}
		break;
	}
	// A stream declared on an earlier line keeps the type it was declared
	// with: an annotation of another type on it is a conflict, as two
	// annotations of one stream in one specification are.
	// The stored layout is a tuple even if its name now denotes a
	// scalar. Comparing the two names in the current registry alone
	// would accept an explicit scalar alias on that tuple.
	if (is_stream && r.locally_typed)
		if (size_t declared = reg.stream_type(key.first);
			declared && (!reg.is_tuple(adt_sid)
				|| !reg.same_type(declared, adt_sid)))
			return conflict();
	if (!have) {
		// Only an error when this spec itself declares a type: a printed-
		// and-reparsed flattened spec has no type_def left (flattening
		// erases them) and no annotation reaching here either, so its own
		// stray dotted names must stay k_not_adt, each the variable of that
		// name (adt_flatten_fold_uconst_member), for
		// flatten(flatten(x)) == flatten(x) to hold even when a
		// session_type_defs entry from an earlier parse keeps the registry
		// itself non-empty.
		if (!path_sids.empty() && reg.declares_locally()) {
			return rep.with_error(code::type_error,
				"a member is read of a variable that has no tuple type: "
				"write the type where the variable is bound, as in "
				"`ex x:K ...`, or, for a free variable, beside the "
				"member, as in `x:K = x && x.a = 0`",
				{{label::value, adt_flatten_head_str<node>(head)}});
		}
		// `x.a:K` with a tuple type K of an earlier line: no type of the
		// inference has that name, which would then ask to declare it
		if (const size_t of_member = typed_node && !path_sids.empty()
			? (tt(typed_node) | tau::type | tt::data) : 0;
			of_member && reg.defines(of_member)
			&& !reg.is_alias(of_member))
		{
			std::string named = adt_flatten_describe_var<node>(var_node);
			// a constant as it is written, `<:c>.a`
			if (tau::get(head).is(tau::uconst_name))
				named = "<" + named.insert(
					adt_flatten_head_str<node>(head).size(), ">");
			return rep.with_error(code::type_error,
				"a member of a variable that has no tuple type here "
				"is given a tuple type: the type after a member is "
				"that of the member, and the type of the tuple is "
				"written beside the variable, as in `x:K = x`",
				{{label::value, named},
				 {label::type_name, dict(of_member)}});
		}
		r.kind = adt_resolution<node>::k_not_adt;
		return rep.with_value(std::move(r));
	}
	const auto* pinned = pinned_as(adt_sid);
	if (!pinned && reg.is_alias(adt_sid)) {
		if (!path_sids.empty()) {
			return rep.with_error(code::type_error,
				"the variable has no members: its type is a name for a type "
				"of values, not a tuple",
				{{label::value, adt_flatten_head_str<node>(head)},
				 {label::type_name, dict(adt_sid)}});
		}
		r.kind = adt_resolution<node>::k_alias;
		r.alias_target = reg.alias_target(adt_sid);
		return rep.with_value(std::move(r));
	}

	// tuple type: resolve path_sids as a prefix against the flat member list,
	// the one a stream was declared with when the type was declared again
	const auto& mems = pinned ? *pinned : reg.members(adt_sid);
	// Looked up by path through the index of the type (or of the stream's
	// layout), not by a scan of every leaf for each member access.
	std::vector<const adt_member<node>*> cands = pinned
		? reg.stream_members_with_prefix(key.first, path_sids)
		: reg.members_with_prefix(adt_sid, path_sids);
	if (cands.empty()) {
		for (const auto& m : mems)
			if (m.path.size() < path_sids.size()
				&& std::equal(m.path.begin(), m.path.end(),
					path_sids.begin()))
			{
				std::string at = adt_flatten_head_str<node>(head);
				for (size_t sid : m.path) at += "." + dict(sid);
				return rep.with_error(code::type_error,
					"the member holds a value, not a tuple: "
					"it has no members of its own",
					{{label::value, std::move(at)}});
			}
		// Name the specific failing path segment: the first component of
		// @p path_sids past the longest prefix any registered member's
		// own path actually shares with it.
		size_t match_len = 0;
		for (const auto& m : mems) {
			size_t k = 0;
			while (k < path_sids.size() && k < m.path.size()
				&& m.path[k] == path_sids[k]) ++k;
			match_len = std::max(match_len, k);
		}
		std::string seg = match_len < path_sids.size()
			? "." + dict(path_sids[match_len]) : "";
		// the members there are at that place, each once and in order
		std::vector<std::string> names;
		for (const auto& m : mems)
			if (m.path.size() > match_len && std::equal(m.path.begin(),
				m.path.begin() + static_cast<std::ptrdiff_t>(match_len),
				path_sids.begin()))
				if (std::string n = dict(m.path[match_len]);
					std::ranges::find(names, n) == names.end())
						names.push_back(std::move(n));
		std::string expected;
		for (const auto& n : names)
			expected += (expected.empty() ? "" : ", ") + n;
		return rep.with_error(code::type_error,
			"unknown member in a tuple type",
			{{label::value, adt_flatten_head_str<node>(head) + seg},
			 {label::type_name, dict(adt_sid)},
			 {label::expected, truncate_for_message(expected)}});
	}

	r.is_bound = is_bound;
	std::string hs = adt_flatten_head_str<node>(head);
	// The annotation of a member path names the member's own type: a base
	// type (or an alias of one) for a leaf, a tuple type of the same members
	// for a tuple-valued member. Another type is refused.
	auto type_str = [](tref type) {
		std::string s = tau::get(type).to_str();
		return s.erase(0, s.find_first_not_of(": "));
	};
	// @p declared is the member's own type, null for a tuple-valued member,
	// whose members are what it holds
	auto annotation_conflict = [&](tref declared) {
		std::string expected = declared ? type_str(declared) : "a tuple of ";
		if (!declared) for (size_t i = 0; i < r.members.size(); ++i)
			expected += (i ? ", " : "") + r.members[i].name;
		return rep.with_error(code::type_error,
			"the annotation of a member differs from its declared type",
			{{label::value, adt_flatten_describe_var<node>(var_node)},
			 {label::type_name, type_str(typed_node)},
			 {label::expected, truncate_for_message(expected)}});
	};
	const size_t ann_sid = typed_node && !path_sids.empty()
		? (tt(typed_node) | tau::type | tt::data) : 0;
	const adt_member<node>* full_m = nullptr;
	for (auto* m : cands) if (m->path.size() == path_sids.size()) { full_m = m; break; }
	if (full_m) {
		if (ann_sid) {
			tref ann = !reg.defines(ann_sid) ? typed_node
				: reg.is_alias(ann_sid) ? reg.alias_target(ann_sid) : nullptr;
			if (!ann || !unify<node>(ann, full_m->base_type))
				return annotation_conflict(full_m->base_type);
		}
		r.kind = adt_resolution<node>::k_full_leaf;
		r.flat_name = hs;
		for (size_t sid : full_m->path) r.flat_name += "." + dict(sid);
		r.base_type = full_m->base_type;
		return rep.with_value(std::move(r));
	}

	r.kind = adt_resolution<node>::k_partial;
	for (auto* m : cands) {
		std::string name = hs;
		for (size_t sid : m->path) name += "." + dict(sid);
		// A vector offset is signed; the count below stays below path.size().
		std::vector<size_t> suffix(m->path.begin()
			+ static_cast<std::ptrdiff_t>(path_sids.size()), m->path.end());
		r.members.push_back({ std::move(name), m->base_type, std::move(suffix) });
	}
	// An explicit annotation of the whole stream must match the
	// saved members too. A later declaration may have kept the name
	// while changing a member's path or type.
	if (ann_sid || (pinned && r.locally_typed)) {
		if (ann_sid && !reg.is_tuple(ann_sid))
			return annotation_conflict(nullptr);
		const auto& ann_mems = reg.members(ann_sid ? ann_sid : adt_sid);
		bool same = ann_mems.size() == r.members.size();
		for (size_t i = 0; same && i < ann_mems.size(); ++i)
			same = ann_mems[i].path == r.members[i].suffix
				&& is_same_ba_type<node>(ann_mems[i].base_type,
					r.members[i].base_type);
		if (!same) return ann_sid ? annotation_conflict(nullptr) : conflict();
	}
	return rep.with_value(std::move(r));
}

// Build a flattened member `variable` node named @p name (already the full
// dotted path, e.g. "p.a"), based on @p head -- the ORIGINAL occurrence's
// own head node (io_var/var_name/uconst). For an io_var head, the member
// name replaces the io_var's own var_name while its offset/shift subtree is
// carried over UNCHANGED, so the flattened member keeps its own place in
// io_context's inputs/outputs maps (keyed by the SAME construction, see
// adt_flatten_rewrite_io_def below and adt_stream_component::io_var's
// comment in io_context.h): `canonize<node>` (ba_types_inference.tmpl.h),
// used by the interpreter's read()/write() and left untouched by the ADT
// feature, only ever inspects an io_var's own `var_name` child -- never a
// sibling `member_path` -- so folding the member name into that `var_name`
// (rather than keeping the member access as a `member_path` sibling, which
// is what a non-io occurrence's print form might suggest) is what keeps
// `p.a`/`p.b` distinguishable to it. The visible cost is cosmetic: this
// prints as `p.a[t]` (var_name text, then the offset bracket) rather than
// `p[t].a`. For any other head kind (plain var_name, uconst), this is the
// ordinary rule-1 rewrite: a fresh bare var_name node.
template <NodeType node>
tref adt_flatten_build_flat_var(tref head, const std::string& name,
		tref base_type, bool with_type)
{
	using tau = tree<node>;
	tref head_node;
	if (head && tau::get(head).is(tau::io_var)) {
		trefs kids = tau::get(head).get_children();
		trefs new_kids{ tau::build_var_name(name) };
		for (size_t i = 1; i < kids.size(); ++i) new_kids.push_back(kids[i]);
		head_node = tau::get(tau::io_var, new_kids);
	} else if (head && tau::get(head).is(tau::uconst_name)) {
		// A member of an uninterpreted constant is an uninterpreted
		// constant: one value for the whole query, a symbol of the
		// signature. Built as a var_name it became a free variable
		// `:c.a`, which a game reads step by step. The name keeps the
		// constant's own, namespace included (`ns:c.a`).
		head_node = tau::get(tau::uconst_name,
			name.find(':') != std::string::npos ? name : ":" + name);
	} else {
		head_node = tau::build_var_name(name);
	}
	return with_type ? tau::get(tau::variable, head_node, base_type)
			  : tau::get(tau::variable, head_node);
}

// -----------------------------------------------------------------------------
// Pass 1: scope-aware ADT typing.
//
// Collects the LOCAL registry-type annotations of one scope (the region
// spanned by a quantifier's bound variable and body, or the whole spec for
// the outermost/global scope). Inside a nested quantifier it collects only
// the names that quantifier does not bind (@p shadowed holds the names the
// nested quantifiers on the path bind): an annotation types a name in the
// scope that binds it, or in the global scope when the name is free. It
// does not cross into a rec_relation's own scope (a definition's formal
// parameters and body are that definition's own scope, isolated from
// whatever contains the definitions list -- see
// adt_flatten_rewrite_rec_relation; without this, a tuple-typed formal's
// annotation would leak into the enclosing, often global, scope and could
// spuriously "conflict" with an unrelated definition's own same-named
// formal). Called once per scope, at scope-open time, so that "an
// annotation anywhere in the scope fixes it" holds regardless of where in
// the scope's text the annotation and the member access appear relative to
// each other.

// The walk of adt_flatten_collect_local. @p shadowed is one set shared by the
// whole descent: a quantifier adds its bound name for the walk of its body
// and takes it out again after. Copying the set at every quantifier made a
// chain of N nested quantifiers cost N^2 set nodes for one walk, and N^3 for
// the walks adt_flatten_open_quantifier makes of every level's body. The
// walk polls the limits of the command, as the work here is otherwise done
// before the tree store, which polls them, builds a node.
//
// The walk keeps its own stack instead of recursing: the depth of the tree
// is the nesting the user writes (a formula in 20000 parentheses), and one
// native frame per level overflowed the process stack. The nodes are
// visited in the order of a recursive pre-order walk, so the first
// conflicting annotation is the one a recursive walk reported.
template <NodeType node>
result<bool> adt_flatten_collect_local_walk(tref root, const adt_registry<node>& reg,
		std::map<adt_scope_key, adt_scope_entry>& local,
		std::set<adt_scope_key>& shadowed)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<bool> r;
	// A node to visit, or (n == nullptr) the end of a quantifier's body,
	// where the name it added to @p shadowed is taken out again.
	struct item {
		tref n;
		std::set<adt_scope_key>::iterator added;
	};
	std::vector<item> todo;
	if (root) todo.push_back({ root, {} });
	while (!todo.empty()) {
		item cur = todo.back();
		todo.pop_back();
		if (!cur.n) { shadowed.erase(cur.added); continue; }
		tref n = cur.n;
		poll_limits();
		auto t = tau::get(n);
		if (is_logical_or_functional_quant<node>(n)) {
			// Only a name this quantifier adds is taken out again: an outer
			// quantifier of the same name keeps shadowing in the rest of its body.
			if (tref v = t.first(); tau::get(v).is(tau::variable)) {
				auto ins = shadowed.insert(adt_flatten_var_key<node>(tau::get(v).first()));
				if (ins.second) todo.push_back({ nullptr, ins.first });
			}
			if (tref body = t.second(); body) todo.push_back({ body, {} });
			continue;
		}
		if (t.is(tau::rec_relation)) continue; // rec_relation's own scope
		if (t.is(tau::input_def) || t.is(tau::output_def)) {
			// An io def's own head/typed are NOT wrapped in a `variable` node
			// (input_def => io_var_name [member_path] [typed] ... stream, per
			// parser/tau.tgf -- the grammar's own [member_path] on the DEF
			// itself is always rejected before this point is ever reached, by
			// adt_flatten's upfront adt_flatten_check_io_def_head scan) -- unlike every other ADT-typing source (a
			// quantifier binder, a ref formal), so it needs its own branch here
			// rather than falling through to the `variable` case below. A
			// tuple-typed io def (`p:Point := in console.`) is the io-grouping
			// case adt_flatten_rewrite_io_def expands; registering its type here
			// is what lets member-path uses of `p` elsewhere in this (global)
			// scope -- e.g. `p[t] = 0` or `p[t].a` -- resolve at all.
			if (tref typed_node = adt_flatten_find_child<node>(n, tau::typed); typed_node) {
				size_t tname = tt(typed_node) | tau::type | tt::data;
				if (reg.defines(tname)) {
					// the io def's var_name names a stream
					adt_scope_key key{ tau::get(t.first()).get_string_id(), true };
					auto [it, inserted] = local.try_emplace(key, adt_scope_entry{ tname, false });
					if (!inserted && !reg.same_type(it->second.adt_sid, tname)) {
						return r.with_error(code::type_error,
							"conflicting type annotations for a variable",
							{{label::name, dict(key.first)},
							 {label::type_name, dict(tname)},
							 {label::expected, dict(it->second.adt_sid)}});
					}
				}
			}
			continue;
		}
		if (t.is(tau::variable)) {
			// an annotation after a member path types the member, not the
			// variable (adt_resolve_var checks it)
			if (adt_flatten_find_child<node>(n, tau::member_path)) continue;
			if (tref typed_node = adt_flatten_find_child<node>(n, tau::typed); typed_node) {
				size_t tname = tt(typed_node) | tau::type | tt::data;
				adt_scope_key key = adt_flatten_var_key<node>(t.first());
				if (reg.defines(tname) && !shadowed.contains(key)) {
					auto [it, inserted] = local.try_emplace(key, adt_scope_entry{ tname, false });
					if (!inserted && !reg.same_type(it->second.adt_sid, tname)) {
						return r.with_error(code::type_error,
							"conflicting type annotations for a variable",
							{{label::name, adt_flatten_head_str<node>(t.first())},
							 {label::type_name, dict(tname)},
							 {label::expected, dict(it->second.adt_sid)}});
					}
				}
			}
			continue;
		}
		// the children in reverse, so the first child is visited first
		trefs kids = t.get_children();
		for (auto it = kids.rbegin(); it != kids.rend(); ++it)
			todo.push_back({ *it, {} });
	}
	return r.with_value(true);
}

template <NodeType node>
result<bool> adt_flatten_collect_local(tref n, const adt_registry<node>& reg,
		std::map<adt_scope_key, adt_scope_entry>& local,
		const std::set<adt_scope_key>& shadowed)
{
	std::set<adt_scope_key> names = shadowed;
	return adt_flatten_collect_local_walk<node>(n, reg, local, names);
}

// -----------------------------------------------------------------------------
// Pass 2: bottom-up rewrite.

template <NodeType node>
result<tref> adt_flatten_rewrite(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes, io_context<node>* ctx);

// A member path on an uninterpreted constant whose type no scope knows is
// the printed form of a flattened member of a tuple constant: the printer
// writes the constant `<:c.a>` as `<:c>.a`, which the grammar reads. It
// names that same constant again. The same holds for a stream: the printer
// writes the flattened member `o.a[t]` as `o[t].a` (var_name, on_leave of
// io_var), which reads back as the stream `o[t]` with a sibling member_path.
// Left like that, every place that rebuilds or compares a stream from its
// name and offset alone (canonize<node>, the shifting of offsets, the
// temporal normalization) drops the path and takes `o[t].a` for `o[t]`.
// It names the same flattened member stream again, `o.a[t]` (the head's
// offset kept, adt_flatten_build_flat_var), so that both forms are one
// stream, at a fixed time and at a relative one. And the same holds for a
// plain variable: a formula flattened by an earlier command holds the
// member `x.a` as one variable of that name, and its text, or any formula
// that names the member without the tuple's type, reads as `x` with a
// member_path. Left like that, `%1 && x.a:sbf != 0`, for a stored `x:K = 0`,
// spoke of two variables and was satisfiable, and a definition typed as it
// was printed, `p(y.a:sbf, y.b:sbf) := ...`, repeated its parameter `y`. Any
// other @p var_node is returned as is.
template <NodeType node>
tref adt_flatten_fold_uconst_member(tref var_node) {
	using tau = tree<node>;
	tref head = tau::get(var_node).first();
	const bool is_const = tau::get(head).is(tau::uconst_name);
	const bool is_stream = tau::get(head).is(tau::io_var);
	if (!is_const && !is_stream && !tau::get(head).is(tau::var_name))
		return var_node;
	tref mp = adt_flatten_find_child<node>(var_node, tau::member_path);
	if (!mp) return var_node;
	tref typed = adt_flatten_find_child<node>(var_node, tau::typed);
	std::string name = is_stream
		? tau::get(tau::get(head).first()).get_string()
		: tau::get(head).get_string();
	for (tref c : tau::get(mp).get_children())
		name += "." + tau::get(c).get_string();
	if (!is_const)
		return adt_flatten_build_flat_var<node>(head, name, typed,
			typed != nullptr);
	trefs kids{ tau::get(tau::uconst_name, name) };
	if (typed) kids.push_back(typed);
	return tau::get(tau::variable, kids);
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

// Rule 1 (generic context) / rule 5 (errors): a `variable` node reached
// anywhere other than as a quantifier's bound variable or a direct bf_eq/
// bf_neq operand -- i.e. any "other bf context".
template <NodeType node>
result<tref> adt_flatten_rewrite_variable(tref n,
		const adt_registry<node>& reg, const adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(adt_resolution<node> res, adt_resolve_var<node>(n, reg, scopes));
	switch (res.kind) {
	case adt_resolution<node>::k_not_adt:
		// the member of a variable no scope types may carry the alias of a
		// base type: `x.b:A`, as `x.b:sbf`
		return r.with_value(adt_flatten_fold_uconst_member<node>(
			adt_flatten_rewrite_constant<node>(n, reg)));
	case adt_resolution<node>::k_alias:
		if (res.locally_typed)
			return r.with_value(tau::get(tau::variable, tau::get(n).first(), res.alias_target));
		return r.with_value(n);
	case adt_resolution<node>::k_full_leaf:
		// A bound variable's flat member is annotated once, on its binder
		// (see adt_flatten_open_quantifier); every other occurrence of it
		// stays bare, exactly like an ordinary quantified variable. A free
		// (unbound) tuple-typed variable has no binder to carry the
		// annotation, so every flattened occurrence keeps it.
		return r.with_value(adt_flatten_build_flat_var<node>(res.head, res.flat_name,
			res.base_type, !res.is_bound));
	case adt_resolution<node>::k_partial:
		return r.with_error(code::type_error,
			"tuple-typed term used outside an equality or quantifier context",
			{{label::value, adt_flatten_describe_var<node>(n)}});
	}
	return r.with_value(n); // unreachable
}

// Marks var, a quantifier's bound variable or a definition's formal, as the
// binder of its scope; local is the map collected for that scope. If the
// scope gives the name a tuple type (the binder's own annotation, or for a
// binder without one an annotated occurrence in the scope), the entry is the
// binder's, and its flattened occurrences stay bare. Otherwise the binder has
// a scalar type or none, and it hides an outer tuple of its name: inside the
// scope, the name means this binder, as for any bound variable. A binder
// with a member path binds that member only (recorded in binder_path, so
// the other members stay free) and hides nothing.
template <NodeType node>
void adt_flatten_bind(tref var, const adt_registry<node>& reg,
		std::map<adt_scope_key, adt_scope_entry>& local)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!tau::get(var).is(tau::variable)) return;
	tref head = tau::get(var).first();
	auto it = local.find(adt_flatten_var_key<node>(head));
	if (tref mp = adt_flatten_find_child<node>(var, tau::member_path); mp) {
		if (it != local.end()) {
			it->second.is_binder = true;
			// Record which member is bound: the other members of the
			// tuple are free, and must keep their declared type.
			for (tref c : tau::get(mp).get_children())
				it->second.binder_path.push_back(tau::get(c).get_string_id());
		}
		return;
	}
	tref typed = adt_flatten_find_child<node>(var, tau::typed);
	bool scalar = typed && !reg.defines(tt(typed) | tau::type | tt::data);
	if (!scalar && it != local.end() && it->second.adt_sid) {
		it->second.is_binder = true;
		return;
	}
	if (!tau::get(head).is(tau::io_var) && !tau::get(head).is(tau::var_name)) return;
	local[adt_flatten_var_key<node>(head)].hides = true;
}

// Rule 3: a quantifier over a tuple-typed variable expands into one binder
// per flat member, in flat member order; an ordinary (non-tuple) binder is
// rewritten in place (alias -> base type) if needed. The rewrite comes in two
// halves around the rewrite of the body, which adt_flatten_rewrite does on
// its own stack: adt_flatten_open_quantifier opens the quantifier's scope and
// gives its new binders, adt_flatten_close_quantifier builds the quantifier
// over the new body.
//
// On success the quantifier's scope is pushed on @p scopes, and the caller
// pops it after the body; on an error nothing stays pushed. A copy of the
// stack for each level, kept alive for the whole rewrite of the body, held
// N^2/2 maps for a chain of N quantifiers. The stack is a local of
// adt_flatten (or of a definition's rewrite) and every function that takes
// it reads it only between calls that return, so no one holds a reference
// into it while this one changes it.
template <NodeType node>
result<std::vector<tref>> adt_flatten_open_quantifier(tref n,
		const adt_registry<node>& reg, adt_scope_stack& scopes)
{
	using tau = tree<node>;
	result<std::vector<tref>> r;
	tref bound_var = tau::get(n).first();
	tref body = tau::get(n).second();
	poll_limits();
	struct pop_scope {
		adt_scope_stack& s;
		bool pushed = false;
		~pop_scope() { if (pushed) s.pop_back(); }
	} popper{ scopes };

	std::map<adt_scope_key, adt_scope_entry> local;
	if (!r.merge_take(adt_flatten_collect_local<node>(bound_var, reg, local, {})))
		return r;
	if (!r.merge_take(adt_flatten_collect_local<node>(body, reg, local, {})))
		return r;
	// Only the quantifier's own name is scoped to it. Another name annotated
	// in the body is typed by the scope that binds it, or by the global
	// scope when it is free, which collected the annotation already.
	// A capture binder (`ex $X ...`) has no name or type of its own: it
	// binds nothing here, so no annotation of the body is scoped to it.
	const bool var_binder = tau::get(bound_var).is(tau::variable);
	if (var_binder) {
		const adt_scope_key own = adt_flatten_var_key<node>(tau::get(bound_var).first());
		std::erase_if(local, [own](const auto& e) { return e.first != own; });
	} else local.clear();
	// Mark this scope's own bound variable (not any other annotation found
	// while scanning the body) as the one whose flattened occurrences may
	// stay bare, or as hiding an outer tuple of its name -- see
	// adt_scope_entry's comment.
	adt_flatten_bind<node>(bound_var, reg, local);
	scopes.push_back(std::move(local));
	popper.pushed = true;

	std::vector<tref> member_vars;
	if (!var_binder) {
		// a capture is a leaf with no head to resolve; keep it as the binder
		member_vars.push_back(bound_var);
	} else {
		TAU_TRY(adt_resolution<node> res, adt_resolve_var<node>(bound_var, reg, scopes));
		switch (res.kind) {
		case adt_resolution<node>::k_not_adt:
			// folded as its occurrences in the body are
			// (adt_flatten_rewrite_variable), or it would bind none
			member_vars.push_back(
				adt_flatten_fold_uconst_member<node>(bound_var));
			break;
		case adt_resolution<node>::k_alias:
			member_vars.push_back(res.locally_typed
				? tau::get(tau::variable, tau::get(bound_var).first(), res.alias_target)
				: bound_var);
			break;
		case adt_resolution<node>::k_full_leaf:
			member_vars.push_back(adt_flatten_build_flat_var<node>(
				res.head, res.flat_name, res.base_type, true));
			break;
		case adt_resolution<node>::k_partial:
			// `f(0)` in its scope is no call of a definition named f
			if (tau::get(body).find_top([&res](tref x) {
				const auto& c = tau::get(x);
				return c.is(tau::bf_ref) && c.has_child()
					&& c[0].is(tau::ref) && c[0][0].is(tau::sym)
					&& c[0][0].get_string()
						== adt_flatten_head_str<node>(res.head); }))
				return r.with_error(code::type_error,
					"a variable of a tuple type is applied to arguments",
					{{label::name, adt_flatten_head_str<node>(res.head)}});
			for (auto& m : res.members)
				member_vars.push_back(adt_flatten_build_flat_var<node>(
					res.head, m.name, m.base_type, true));
			break;
		}
	}
	popper.pushed = false; // the caller pops it after the body
	return r.with_value(std::move(member_vars));
}

// The quantifier @p nt over each of @p member_vars, outermost first, around
// @p new_body (already wrapped: wff for wff_all/ex, bf for bf_fall/fex).
template <NodeType node>
tref adt_flatten_close_quantifier(size_t nt, const std::vector<tref>& member_vars,
		tref new_body)
{
	using tau = tree<node>;
	tref subformula = new_body;
	const bool wff_quant = nt == tau::wff_all || nt == tau::wff_ex;
	for (auto it = member_vars.rbegin(); it != member_vars.rend(); ++it) {
		// A capture binder (`ex $X ...`, kept as the only member by
		// adt_flatten_open_quantifier) is no variable, which the builders
		// below assert; the node is rebuilt as the parser built it.
		if (!tau::get(*it).is(tau::variable)) {
			subformula = tau::get(wff_quant ? tau::wff : tau::bf,
				tau::get(static_cast<typename node::type>(nt),
					*it, subformula));
			continue;
		}
		switch (nt) {
		case tau::wff_all: subformula = tau::build_wff_all(*it, subformula, false); break;
		case tau::wff_ex:  subformula = tau::build_wff_ex(*it, subformula, false); break;
		case tau::bf_fall: subformula = tau::build_bf_fall(*it, subformula, false); break;
		default:           subformula = tau::build_bf_fex(*it, subformula, false); break;
		}
	}
	return tau::get(subformula).first(); // unwrap: caller rewraps
}

// Rule 4 (ref-argument expansion): shared arg-list rewriter used both for a
// rec_relation's own HEAD (formal declarations: `f(x:Point, v)`, dispatched
// from adt_flatten_rewrite_rec_relation below) and for an ordinary CALL SITE
// ref's actual arguments (`f(y, w)`, dispatched from this file's generic
// switch via `case tau::ref:`, for wff_ref/bf_ref call sites and for a
// rec_relation body that is itself a bare ref). A ref_arg whose bf is a
// plain variable or a full member path reaching a tuple type -- the only two
// shapes allowed to fill a tuple-typed slot -- splices
// into one ref_arg per flat member (both shapes already resolve to
// adt_resolve_var's k_partial: an empty member_path lists every flat member,
// a path landing on a nested tuple boundary lists that subtree's). Anything
// else is delegated to the ordinary generic recursive rewrite: a tuple-typed
// variable nested inside some other bf operation (`y'`, `y | z`, ...) already
// errors there via rule 5's "used outside an equality or quantifier context"
// (adt_flatten_rewrite_variable's k_partial branch) -- exactly the "any other
// bf ... = error" rule, with no extra code needed here. (NOTE: `y | y`
// -- same operand on both sides -- is not a usable example here: it folds to
// bare `y` during parsing itself, before adt_flatten ever runs, per Boolean
// idempotence; the "call with non-variable tuple arg fails" test in
// tests/unit/test_adt_flatten.cpp uses `y'` instead.)
//
// @p head_style selects how a flat member is annotated: true (a
// rec_relation's own formal declarations) always types every flat member,
// mirroring how a quantifier types its own binder (adt_flatten_open_quantifier);
// false (an actual call-site argument) types a flat member only if the
// source variable is free in the current scope (!adt_resolution::is_bound),
// mirroring every other occurrence rewrite in this file
// (adt_flatten_rewrite_variable's k_full_leaf case, mk_var_bf in
// adt_flatten_rewrite_equality) -- a bound tuple variable's members are typed
// once, on their binder, and stay bare everywhere else, including as call
// arguments.
//
// A 0 or 1 given for a tuple parameter is the 0 or 1 of the tuple type, one
// argument per member: `p(0:K)`, and `p(0)` where the callee is known.
//
// @p pinned, at a call site, holds the members each formal of the callee was
// read with (io_context::adt_formals): a tuple argument then expands to
// those members, by name and in that order, so a later declaration of the
// type does not change which member a formal binds. @p formals, at a
// definition's head, receives the members of each tuple formal.
template <NodeType node>
result<std::pair<trefs, bool>> adt_flatten_rewrite_ref_args(
		tref ref_args_node, const adt_registry<node>& reg,
		const adt_scope_stack& scopes, bool head_style,
		io_context<node>* ctx, tref sym,
		const std::vector<std::vector<adt_formal_member<node>>>* pinned,
		std::vector<std::vector<adt_formal_member<node>>>* formals)
{
	using tau = tree<node>;
	result<std::pair<trefs, bool>> r;
	trefs new_args;
	bool changed = false;
	size_t pos = 0;
	// With a tuple among the arguments, tuples stand exactly where the
	// definition has tuple parameters. Else the members would be bound
	// across the parameters: with `k(x:sbf, y:P)`, `k(u:P, v:sbf)` has the
	// right number of members, and `y` would be `u.b` and `v`. A call with no
	// tuple in it is the printed form of a call, one argument per member.
	auto takes_tuples = [&](size_t i, bool is_tuple) {
		return !pinned || i >= pinned->size()
			|| (*pinned)[i].empty() != is_tuple;
	};
	bool any_tuple = false;
	tref misplaced = nullptr; // the first argument that does not fit
	auto refuse = [&](tref content) {
		return r.with_error(code::type_error,
			"a tuple argument does not have the members its definition "
			"was read with",
			{{label::name, adt_flatten_head_str<node>(sym)},
			 {label::value, tau::get(content).is(tau::variable)
				? adt_flatten_describe_var<node>(content)
				: tau::get(content).to_str()}});
	};
	for (tref ra : tau::get(ref_args_node).get_children()) {
		const size_t i = pos++;
		tref arg_bf = tau::get(ra).first();
		tref content = tau::get(arg_bf).first();
		bool is_tuple = false;
		const auto* layout = pinned && i < pinned->size()
			&& !(*pinned)[i].empty() ? &(*pinned)[i] : nullptr;
		// The 0 and the 1 of a tuple type are that constant in every member.
		// `p(0:K)` names the type; a bare 0 or 1 has the type of the
		// parameter it is given for, as over a base type: `p(0)` was left
		// as a call that no definition answers.
		if (const auto& c = tau::get(content); !head_style
			&& (c.is(tau::bf_t) || c.is(tau::bf_f)))
		{
			tref typed = adt_flatten_find_child<node>(content, tau::typed);
			size_t tname = 0;
			if (typed) tname = typename tau::traverser(typed)
				| tau::type | tau::traverser::data;
			const bool own = typed && reg.is_tuple(tname)
				&& !reg.members(tname).empty();
			if (own || (!typed && layout)) {
				any_tuple = any_tuple || own;
				if (!misplaced && !takes_tuples(i, true))
					misplaced = arg_bf;
				std::vector<adt_formal_member<node>> members;
				if (own) for (const auto& m : reg.members(tname))
					members.push_back({ m.path, m.base_type });
				if (own && layout && (members.size() != layout->size()
					|| !std::ranges::all_of(*layout, [&](const auto& fm) {
						return std::ranges::any_of(members,
							[&](const auto& m) {
								return m.path == fm.path
									&& is_same_ba_type<node>(m.base_type,
										fm.base_type); }); })))
					return refuse(content);
				for (const auto& m : layout ? *layout : members)
					new_args.push_back(tau::get(tau::ref_arg, tau::get(
						tau::bf, tau::get(c.get_type(),
							trefs{ m.base_type }))));
				changed = true;
				continue;
			}
		}
		if (tau::get(content).is(tau::variable)) {
			TAU_TRY(adt_resolution<node> res,
				adt_resolve_var<node>(content, reg, scopes));
			is_tuple = res.kind == adt_resolution<node>::k_partial;
			any_tuple = any_tuple || is_tuple;
			if (!misplaced && !takes_tuples(i, is_tuple)) misplaced = arg_bf;
			if (is_tuple) {
				changed = true;
				bool bare = !head_style && res.is_bound;
				auto push = [&](const typename adt_resolution<node>::member_ref& m) {
					tref v = adt_flatten_build_flat_var<node>(
						res.head, m.name, m.base_type, !bare);
					new_args.push_back(tau::get(tau::ref_arg, tau::get(tau::bf, v)));
				};
				if (formals && i < formals->size())
					for (const auto& m : res.members)
						(*formals)[i].push_back({ m.suffix, m.base_type });
				if (!layout) {
					for (const auto& m : res.members) push(m);
					continue;
				}
				if (layout->size() != res.members.size())
					return refuse(content);
				for (const auto& fm : *layout) {
					auto it = std::find_if(res.members.begin(), res.members.end(),
						[&](const auto& m) { return m.suffix == fm.path; });
					if (it == res.members.end()
						|| !is_same_ba_type<node>(it->base_type, fm.base_type))
						return refuse(content);
					push(*it);
				}
				continue;
			}
		}
		if (!misplaced && !takes_tuples(i, is_tuple)) misplaced = arg_bf;
		TAU_TRY(tref rc, adt_flatten_rewrite<node>(ra, reg, scopes, ctx));
		changed = changed || (rc != ra);
		new_args.push_back(rc);
	}
	if (any_tuple && misplaced)
		return r.with_error(code::type_error,
			"the tuple arguments of a call must stand where its definition "
			"has tuple parameters",
			{{label::name, adt_flatten_head_str<node>(sym)},
			 {label::value, tau::get(misplaced).to_str()}});
	return r.with_value(std::make_pair(std::move(new_args), changed));
}

// Rewrites one `ref` node (`sym [offsets] ref_args [typed] [fallback]`) in
// full: its ref_args (adt_flatten_rewrite_ref_args above); its own result
// `typed` -- a tuple-typed result (`f(v):Point`) is always an error; an
// alias-typed result is
// rewritten to the alias target, same as any other alias annotation; a
// non-registry result type passes through untouched, same as everywhere
// else; its `fallback` and any `offsets`, both recursed into generically (a
// tuple-typed term surfacing there other than through a ref_arg slot already
// errors via the same rule-5 path as everything else -- see
// "fp_fallback with tuple-typed content fails" test in
// tests/unit/test_adt_flatten.cpp). Used for both a
// rec_relation's own head (@p head_style true, called directly from
// adt_flatten_rewrite_rec_relation -- a rec_relation head is never reached
// through the generic dispatch below) and an ordinary call site (false,
// dispatched from `case tau::ref:`).
template <NodeType node>
result<tref> adt_flatten_rewrite_ref(tref n, const adt_registry<node>& reg,
		const adt_scope_stack& scopes, bool head_style, io_context<node>* ctx)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;

	result<tref> r;
	tref sym = tau::get(n).first();
	tref ref_args_node = adt_flatten_find_child<node>(n, tau::ref_args);
	tref typed_node = adt_flatten_find_child<node>(n, tau::typed);
	tref fallback_node = adt_flatten_find_child<node>(n, tau::fp_fallback);
	tref offsets_node = adt_flatten_find_child<node>(n, tau::offsets);

	// A definition records the members of its tuple formals; a call reads
	// the record of its callee (io_context::adt_formals).
	const size_t arity = tau::get(ref_args_node).children_size();
	const std::array<size_t, 3> callee{ tau::get(sym).get_string_id(), arity,
		offsets_node ? tau::get(offsets_node).children_size() : 0 };
	const std::vector<std::vector<adt_formal_member<node>>>* pinned = nullptr;
	if (ctx && !head_style) {
		auto it = ctx->adt_formals.find(callee);
		// a call with no offset is also the fixpoint call of an indexed
		// definition: the records of one name and arity are neighbours
		if (it == ctx->adt_formals.end() && !callee[2]) {
			it = ctx->adt_formals.lower_bound(callee);
			if (it != ctx->adt_formals.end() && (it->first[0] != callee[0]
				|| it->first[1] != arity)) it = ctx->adt_formals.end();
		}
		if (it != ctx->adt_formals.end()) pinned = &it->second;
	}
	std::vector<std::vector<adt_formal_member<node>>> formals(
		head_style ? arity : 0);
	TAU_TRY(auto args_pair, adt_flatten_rewrite_ref_args<node>(ref_args_node,
		reg, scopes, head_style, ctx, sym, pinned,
		head_style ? &formals : nullptr));
	auto& [new_args, changed] = args_pair;
	if (ctx && std::ranges::any_of(formals, [](const auto& f) { return !f.empty(); }))
		ctx->adt_formals[callee] = std::move(formals);
	// (a later definition of the name without a tuple, on the same line)
	else if (ctx && head_style) ctx->adt_formals.erase(callee);

	tref new_typed = typed_node;
	if (typed_node) {
		size_t tname = tt(typed_node) | tau::type | tt::data;
		if (reg.defines(tname)) {
			if (!reg.is_alias(tname)) {
				return r.with_error(code::type_error,
					"tuple-typed ref result is not allowed",
					{{label::value, adt_flatten_head_str<node>(sym)}});
			}
			new_typed = reg.alias_target(tname);
			changed = true;
		}
	}

	tref new_fallback = fallback_node;
	if (fallback_node) {
		TAU_TRY(tref rc, adt_flatten_rewrite<node>(fallback_node, reg, scopes, ctx));
		new_fallback = rc;
		changed = changed || (new_fallback != fallback_node);
	}

	tref new_offsets = offsets_node;
	if (offsets_node) {
		TAU_TRY(tref rc, adt_flatten_rewrite<node>(offsets_node, reg, scopes, ctx));
		new_offsets = rc;
		changed = changed || (new_offsets != offsets_node);
	}

	if (!changed) return r.with_value(n);
	trefs children{ sym };
	if (new_offsets) children.push_back(new_offsets);
	children.push_back(tau::get(tau::ref_args, new_args));
	if (new_typed) children.push_back(new_typed);
	if (new_fallback) children.push_back(new_fallback);
	return r.with_value(tau::get(tau::ref, children));
}

// A rec_relation (`f(args) := body`) is its own scope: its formal
// parameters' annotations (a valid ADT-typing source in pass 1, like a
// quantifier binder) are visible to member-path resolution in its own
// body only, isolated from whatever contains the definitions list (sibling
// definitions, `main`) -- see adt_flatten_collect_local's matching stop
// condition. Each formal found in the collected local scope is additionally
// marked as this scope's own binder -- exactly like a quantifier's bound
// variable (adt_flatten_open_quantifier) -- so that, like a bound
// variable's flat members, the HEAD's own flattened formal always carries
// its type (adt_flatten_rewrite_ref_args's head_style=true) while every BODY
// occurrence of it resolves is_bound and stays bare, matching a quantified
// variable's binder-vs-body split exactly (see
// adt_flatten_rewrite_ref/adt_flatten_rewrite_ref_args above).
template <NodeType node>
result<tref> adt_flatten_rewrite_rec_relation(tref n,
		const adt_registry<node>& reg, const adt_scope_stack& open_scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	tref wrapped_head = tau::get(n).first();
	tref body = tau::get(n).second();
	// A head as written is a ref. A stored definition, flattened again
	// with a later command, comes typed: its head is wrapped by type
	// inference (wff > wff_ref > ref, bf > bf_ref > ref). The ref below the
	// wrappers is rewritten, and the wrappers are put back around it.
	trefs wrappers;
	tref head = wrapped_head;
	while (head && !tau::get(head).is(tau::ref)) {
		const auto& w = tau::get(head);
		if (w.children_size() == 0 || !(w.is(tau::bf)
			|| w.is(tau::bf_ref) || w.is(tau::wff)
			|| w.is(tau::wff_ref))) return r.with_value(n);
		wrappers.push_back(head);
		head = w.first();
	}
	if (!head) return r.with_value(n);
	// The definition's scope is pushed on the stack of the caller and popped
	// on every way out, as a quantifier's is (adt_flatten_open_quantifier),
	// instead of copying every frame (the global one holds every tuple-typed
	// stream of the session) for each definition. The stack is a local of
	// adt_flatten and no function holds a reference into it across a call
	// that returns.
	adt_scope_stack& scopes = const_cast<adt_scope_stack&>(open_scopes);
	struct pop_scope {
		adt_scope_stack& s;
		bool pushed = false;
		~pop_scope() { if (pushed) s.pop_back(); }
	} popper{ scopes };

	std::map<adt_scope_key, adt_scope_entry> local;
	if (!r.merge_take(adt_flatten_collect_local<node>(head, reg, local, {})))
		return r;
	if (!r.merge_take(adt_flatten_collect_local<node>(body, reg, local, {})))
		return r;
	if (tref ref_args_node = adt_flatten_find_child<node>(head, tau::ref_args); ref_args_node)
		for (tref ra : tau::get(ref_args_node).get_children()) {
			tref content = tau::get(tau::get(ra).first()).first();
			adt_flatten_bind<node>(content, reg, local);
		}
	scopes.push_back(std::move(local));
	popper.pushed = true;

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

// Rule 2: `=`/`!=` with a tuple-typed side expands into a conjunction (for
// `=`) / disjunction (for `!=`) of member-wise atoms. The other side must be
// a same-shaped tuple term or the constant 0/1 (broadcast to every member);
// anything else is a shape mismatch.
template <NodeType node>
result<tref> adt_flatten_rewrite_equality(tref n, size_t nt,
		const adt_registry<node>& reg, const adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;

	result<tref> r;
	tref l_bf = tau::get(n).first(), r_bf = tau::get(n).second();
	tref l_content = tau::get(l_bf).first(), r_content = tau::get(r_bf).first();

	struct side { bool is_partial = false; bool is_bound = false;
		std::vector<typename adt_resolution<node>::member_ref> members;
		tref head = nullptr; };
	auto classify = [&](tref content) -> result<side> {
		result<side> cr;
		if (!tau::get(content).is(tau::variable)) return cr.with_value(side{});
		auto ar = adt_resolve_var<node>(content, reg, scopes);
		if (!ar.has_value()) { cr.merge(std::move(ar)); return cr; }
		auto& res = ar.value();
		if (res.kind == adt_resolution<node>::k_partial)
			return cr.with_value(side{ true, res.is_bound, std::move(res.members), res.head });
		return cr.with_value(side{});
	};
	auto lc = classify(l_content);
	if (!lc.has_value()) { r.merge(std::move(lc)); return r; }
	auto rc = classify(r_content);
	if (!rc.has_value()) { r.merge(std::move(rc)); return r; }
	bool l_const = tau::get(l_content).is(tau::bf_t) || tau::get(l_content).is(tau::bf_f);
	bool r_const = tau::get(r_content).is(tau::bf_t) || tau::get(r_content).is(tau::bf_f);
	const char* op = nt == tau::bf_eq ? "equality" : "inequality";
	auto describe_side = [&](tref content) -> std::string {
		if (tau::get(content).is(tau::variable))
			return adt_flatten_describe_var<node>(content);
		if (tau::get(content).is(tau::bf_t)) return "1";
		if (tau::get(content).is(tau::bf_f)) return "0";
		return truncate_for_message(tau::get(content).to_str());
	};

	auto make_atom = [&](tref lo, tref ro) -> tref {
		return nt == tau::bf_eq ? tau::build_bf_eq(lo, ro) : tau::build_bf_neq(lo, ro);
	};
	auto combine = [&](tref acc, tref atom) -> tref {
		return nt == tau::bf_eq ? tau::build_wff_and(acc, atom) : tau::build_wff_or(acc, atom);
	};
	// Same bare-if-bound rule as adt_flatten_rewrite_variable's k_full_leaf
	// case: an expanded member atom of a bound tuple variable stays bare
	// (the binder already carries the type), a free one keeps it. @p head is
	// the ORIGINAL side's own head (io_var/var_name/uconst), threaded through
	// so an io_var side keeps its offset/shift (see
	// adt_flatten_build_flat_var).
	auto mk_var_bf = [&](tref head, const std::string& name, tref base_type,
			bool is_bound) -> tref
	{
		tref v = adt_flatten_build_flat_var<node>(head, name, base_type, !is_bound);
		return tau::get(tau::bf, v);
	};
	// The 0 or 1 broadcast to every member of @p s. Annotated with a tuple
	// type, it is that type's 0 or 1: the type must have the members of
	// @p s, and each member atom takes a bare 0 or 1, typed by its member.
	auto broadcast = [&](tref c_bf, tref c_content, const auto& s) -> result<tref> {
		using tt = typename tau::traverser;
		result<tref> br;
		tref typed_node = adt_flatten_find_child<node>(c_content, tau::typed);
		if (!typed_node) return br.with_value(c_bf);
		size_t tname = tt(typed_node) | tau::type | tt::data;
		if (!reg.is_tuple(tname))
			return adt_flatten_rewrite<node>(c_bf, reg, scopes, ctx);
		const auto& mems = reg.members(tname);
		bool same = mems.size() == s.members.size();
		for (size_t i = 0; same && i < mems.size(); ++i)
			same = mems[i].path == s.members[i].suffix
				&& is_same_ba_type<node>(mems[i].base_type,
					s.members[i].base_type);
		if (!same) return br.with_error(code::type_error,
			"the type of the constant differs from the type of the tuple",
			{{label::name, describe_side(c_content)},
			 {label::type_name, dict(tname)}});
		const auto& ct = tau::get(c_content);
		trefs kids;
		for (tref k : ct.get_children()) if (k != typed_node) kids.push_back(k);
		return br.with_value(tau::get(tau::bf,
			tau::get_typed(ct.get_type(), kids, ct.get_ba_type())));
	};

	// Two constants, one or both annotated with a tuple type (`0:K = 0:K`,
	// `0:K = 1`): the atom holds in every member of the type. A constant
	// annotated with the tuple type is, in each member atom, that constant
	// at the member's type; the other side is broadcast as it is (an alias
	// on it resolved). Two tuple annotations must name types of the same
	// members (paths and types), as two tuple sides must.
	auto tuple_of_const = [&](bool is_const, tref content) -> size_t {
		using tt = typename tau::traverser;
		if (!is_const) return 0;
		tref typed_node = adt_flatten_find_child<node>(content, tau::typed);
		if (!typed_node) return 0;
		size_t tname = tt(typed_node) | tau::type | tt::data;
		return reg.is_tuple(tname) ? tname : 0;
	};
	size_t l_tuple = tuple_of_const(l_const, l_content);
	size_t r_tuple = tuple_of_const(r_const, r_content);
	if (l_const && r_const && (l_tuple || r_tuple)
		&& !reg.members(l_tuple ? l_tuple : r_tuple).empty())
	{
		const auto& mems = reg.members(l_tuple ? l_tuple : r_tuple);
		if (l_tuple && r_tuple && l_tuple != r_tuple) {
			const auto& other = reg.members(r_tuple);
			bool same = mems.size() == other.size();
			for (size_t i = 0; same && i < mems.size(); ++i)
				same = mems[i].path == other[i].path
					&& is_same_ba_type<node>(mems[i].base_type,
						other[i].base_type);
			if (!same) return r.with_error(code::type_error,
				"the type of the constant differs from the type of the other constant",
				{{label::name, dict(l_tuple)},
				 {label::value, dict(r_tuple)}});
		}
		// The constant @p content (annotated with a tuple type) at the
		// member type @p base_type: its annotation replaced by the member's.
		auto member_const = [&](tref content, tref base_type) -> tref {
			tref typed_node = adt_flatten_find_child<node>(content, tau::typed);
			trefs kids;
			for (tref k : tau::get(content).get_children())
				kids.push_back(k == typed_node ? base_type : k);
			return tau::get(tau::bf, tau::get(tau::get(content).get_type(), kids));
		};
		tref l_other = nullptr, r_other = nullptr;
		if (!l_tuple) {
			TAU_TRY(tref nl, adt_flatten_rewrite<node>(l_bf, reg, scopes, ctx));
			l_other = nl;
		}
		if (!r_tuple) {
			TAU_TRY(tref nr, adt_flatten_rewrite<node>(r_bf, reg, scopes, ctx));
			r_other = nr;
		}
		tref combined = nullptr;
		for (const auto& m : mems) {
			tref atom = make_atom(
				l_tuple ? member_const(l_content, m.base_type) : l_other,
				r_tuple ? member_const(r_content, m.base_type) : r_other);
			combined = combined ? combine(combined, atom) : atom;
		}
		return r.with_value(tau::get(combined).first());
	}

	if (!lc->is_partial && !rc->is_partial) {
		TAU_TRY(tref nl, adt_flatten_rewrite<node>(l_bf, reg, scopes, ctx));
		TAU_TRY(tref nr, adt_flatten_rewrite<node>(r_bf, reg, scopes, ctx));
		return r.with_value(tau::get(make_atom(nl, nr)).first());
	}

	std::vector<tref> atoms;
	if (lc->is_partial && rc->is_partial) {
		if (lc->members.size() != rc->members.size()) {
			std::string msg = std::string("shape mismatch in a tuple ") + op
				+ ": " + std::to_string(lc->members.size()) + " member(s) vs "
				+ std::to_string(rc->members.size());
			return r.with_error(code::type_error, msg,
				{{label::name, describe_side(l_content)},
				 {label::value, describe_side(r_content)}});
		}
		for (size_t i = 0; i < lc->members.size(); ++i) {
			const auto& lm = lc->members[i];
			const auto& rm = rc->members[i];
			// Structural comparison: two
			// same-arity tuple sides only actually match member-for-member
			// when each pair also resolves to the SAME member path (its
			// registry-path SUFFIX relative to whatever prefix reached it --
			// see adt_resolution::member_ref), not merely the same base
			// type at each position. Without this, two same-arity,
			// same-base-type but differently NAMED tuples (or a same-arity
			// tuple reached at a different nesting depth) would silently
			// expand positionally instead of failing.
			bool same_path = lm.suffix == rm.suffix;
			bool same_type = is_same_ba_type<node>(lm.base_type, rm.base_type);
			if (!same_path || !same_type) {
				return r.with_error(code::type_error,
					!same_path
						? "tuple equality or inequality members have different paths"
						: "tuple equality or inequality members differ in type",
					{{label::name, lm.name}, {label::value, rm.name}});
			}
			atoms.push_back(make_atom(
				mk_var_bf(lc->head, lm.name, lm.base_type, lc->is_bound),
				mk_var_bf(rc->head, rm.name, rm.base_type, rc->is_bound)));
		}
	} else if (lc->is_partial && r_const) {
		TAU_TRY(tref c, broadcast(r_bf, r_content, *lc));
		for (auto& m : lc->members)
			atoms.push_back(make_atom(mk_var_bf(lc->head, m.name, m.base_type, lc->is_bound), c));
	} else if (rc->is_partial && l_const) {
		TAU_TRY(tref c, broadcast(l_bf, l_content, *rc));
		for (auto& m : rc->members)
			atoms.push_back(make_atom(c, mk_var_bf(rc->head, m.name, m.base_type, rc->is_bound)));
	} else {
		bool l_is_tuple = lc->is_partial;
		return r.with_error(code::type_error,
			"a tuple is compared with a tuple of the same members or with 0 "
			"or 1; compare its members one by one with anything else",
			{{label::name, describe_side(l_is_tuple ? l_content : r_content)},
			 {label::value, describe_side(l_is_tuple ? r_content : l_content)}});
	}

	tref combined = atoms[0];
	for (size_t i = 1; i < atoms.size(); ++i) combined = combine(combined, atoms[i]);
	return r.with_value(tau::get(combined).first());
}

// Rewrite one `input_def`/`output_def` node (`io_var_name [member_path]
// [typed] stream`, per parser/tau.tgf -- never wrapped in a `variable`
// node; a member_path on the def itself never reaches here, rejected
// earlier by adt_flatten's upfront scan). A
// non-registry `typed` (an ordinary base type) passes through
// untouched, same as everywhere else. An alias-typed def (`i:byte := in
// console.`) rewrites its `typed` to the alias target, same as any other
// alias annotation (adt_flatten_rewrite_ref's own `typed` handling). A
// tuple-typed def (`p:Point := in console.`) is an io
// grouping: `process_io_def` (tau_tree_from_parser.tmpl.h) already
// registered the bare root under `ctx->inputs`/`outputs` during tree
// construction, before the flattener ever runs -- that entry is REPLACED
// here by one entry per flat member (dotted name, same stream_id), the
// layout is recorded in `ctx->adt_streams` (keyed by the root's own name
// sid), and the def statement's caller is told to drop it (returning a null
// tref) -- called from adt_flatten_rewrite's `definitions`/`spec_multiline`
// case, which actually drops it, and its `def_input_cmd`/`def_output_cmd`
// case (the REPL form of the same def), which does NOT: that case keeps the
// original child for def_stream_cmd() (repl_evaluator) to
// still store/echo, while this function's registration side effect on
// `ctx` has already happened by the time it returns.
// The formula side (`p[t] = 0`, `p[t].a`, ...) is flattened member-wise
// through the ordinary equality/quantifier/ref-arg rules elsewhere in this
// file, using the SAME per-member io_var construction
// (adt_flatten_build_flat_var) as the member entries registered here, so
// canonize<node> (ba_types_inference.tmpl.h, unmodified by the ADT feature)
// resolves a live occurrence to the same key a member was registered under.
template <NodeType node>
result<tref> adt_flatten_rewrite_io_def(tref n,
		const adt_registry<node>& reg, io_context<node>* ctx)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;

	result<tref> r;
	tref head = tau::get(n).first(); // io def's own var_name (bare, no `variable` wrapper)
	size_t root_sid = tau::get(head).get_string_id();
	// A redefinition of this SAME root name under a non-tuple annotation
	// retires any STALE ctx->adt_streams entry a PRIOR tuple-typed
	// declaration of the same root left behind, with the member streams
	// that declaration registered: a redeclaration replaces the earlier
	// definition (README, "Errors and re-declaration"), so they are no
	// streams any more. Without this: (1) repl_evaluator::get_applied's own
	// adt_streams-contains skip (repl_evaluator.tmpl.h) would keep treating
	// this now-plain stream as an already-registered tuple forever, silently
	// dropping every later normalize/sat/solve/run reference to it; (2)
	// io_context::update_types' own adt_streams-contains skip
	// (io_context.tmpl.h) would likewise keep refusing
	// to (re)type/register the redefined plain stream at all. Harmless when
	// there was nothing to retire (map::erase on a missing key is a no-op).
	auto retire_stale_adt_stream = [&] {
		if (!ctx) return;
		auto prev = ctx->adt_streams.find(root_sid);
		if (prev == ctx->adt_streams.end()) return;
		auto& prev_map = prev->second.is_input ? ctx->inputs : ctx->outputs;
		for (const auto& c : prev->second.components) {
			prev_map.erase(c.io_var);
			ctx->types.erase(c.io_var);
		}
		ctx->adt_streams.erase(prev);
	};

	tref typed_node = adt_flatten_find_child<node>(n, tau::typed);
	// Without an annotation the def is a plain stream, unless an earlier
	// declaration gave the root a tuple type: the stream keeps the type it
	// was first declared with (README, "Errors and re-declaration"), so it
	// goes down the tuple path below with the members of its layout.
	std::vector<adt_member<node>> kept_members;
	size_t tname = 0;
	if (!typed_node) {
		if (!ctx) return r.with_value(n);
		auto prev = ctx->adt_streams.find(root_sid);
		if (prev == ctx->adt_streams.end()) return r.with_value(n);
		tname = prev->second.type_sid;
		for (const auto& c : prev->second.components)
			kept_members.push_back(adt_member<node>{ c.path, c.base_type });
	} else tname = tt(typed_node) | tau::type | tt::data;
	if (typed_node && !reg.defines(tname)) { retire_stale_adt_stream(); return r.with_value(n); } // ordinary base type: untouched

	if (typed_node && reg.is_alias(tname)) {
		retire_stale_adt_stream();
		trefs children;
		for (tref c : tau::get(n).get_children())
			children.push_back(c == typed_node ? reg.alias_target(tname) : c);
		return r.with_value(tau::get_typed(tau::get(n).get_type(), children, tau::get(n).get_ba_type()));
	}

	// Tuple type: split into one member io var per flat member.
	if (!ctx) {
		// No io_context to record the layout in -- the interpreter would
		// have nowhere to route the members -- but the def statement still
		// cannot survive as-is (its `typed` names a registry tuple type,
		// meaningless to infer_ba_types); drop it. Consistent with
		// process_io_def itself, which only registers a root when
		// `options.context` is set (tau_tree_from_parser.tmpl.h:222-223), so
		// there is no root entry to preserve here either.
		return r.with_value(tref{ nullptr });
	}

	std::string root_name = dict(root_sid);
	bool is_input = tau::get(n).is(tau::input_def);
	auto& root_map = is_input ? ctx->inputs : ctx->outputs;

	tref root_var = build_canonized_io_var<node>(root_name);
	htref root_hvar = tau::geth(root_var);
	size_t stream_id = 0;
	if (auto it = root_map.find(root_hvar); it != root_map.end()) {
		stream_id = it->second;
		root_map.erase(it);
	} else if (auto prev = ctx->adt_streams.find(root_sid);
		prev != ctx->adt_streams.end()
			&& prev->second.is_input == is_input) {
		// Re-declared tuple root within one parse: process_io_def
		// registered the root once per def during construction,
		// last-def-wins (each registration overwrites the same key), and
		// the FIRST def's rewrite already consumed and erased that entry
		// -- so a LATER def of the same root finds no root entry here.
		// Reuse the id the prior rewrite claimed (the last def's, i.e.
		// exactly the plain-stream last-def-wins outcome) instead of
		// silently defaulting to 0/console. Same-direction only: an
		// input layout's id says nothing about an output def's stream.
		// (The member entries of the earlier layout leave their map
		// below, whatever its direction or tuple type.)
		stream_id = prev->second.stream_id;
	}
	// C2: the root's own BA type entry -- if any (e.g. left behind by a
	// PRIOR REPL line's own inference pass over this same root name, or by
	// this very parse's inference once it reaches the def_input_cmd/
	// def_output_cmd path's preserved, un-flattened echo copy of this def --
	// see io_context::update_types' own adt_streams-contains guard for that
	// second half of the fix) -- is meaningless once only this def's flat
	// members survive in the tree. Erasing it here keeps ctx->types
	// consistent with ctx->inputs/outputs at the point this function itself
	// controls; update_types' guard (io_context.tmpl.h) is what keeps it
	// from being reinstated afterward within the SAME parse.
	ctx->types.erase(root_hvar);

	// A redeclaration replaces the earlier definition (README, "Errors and
	// re-declaration"): the members of an earlier layout of this root leave
	// its map before this def registers its own, so that a redeclaration in
	// the other direction does not leave the stream both an input and an
	// output (a run would read it as an input).
	if (auto prev = ctx->adt_streams.find(root_sid);
		prev != ctx->adt_streams.end())
	{
		auto& prev_map = prev->second.is_input
			? ctx->inputs : ctx->outputs;
		for (const auto& c : prev->second.components)
			prev_map.erase(c.io_var);
	}

	adt_stream_layout<node> layout;
	layout.root_name_sid = root_sid;
	layout.type_sid = tname;
	layout.is_input = is_input;
	layout.stream_id = stream_id;

	for (const auto& m : typed_node ? reg.members(tname) : kept_members) {
		std::string name = root_name;
		for (size_t sid : m.path) name += "." + dict(sid);
		tref member_var = build_canonized_io_var<node>(name);
		htref member_hvar = tau::geth(member_var);
		root_map[member_hvar] = stream_id;
		layout.components.push_back(adt_stream_component<node>{
			m.path, member_hvar, m.base_type });
	}

	ctx->adt_streams[root_sid] = std::move(layout);
	return r.with_value(tref{ nullptr }); // drop the def statement
}

// A constant (ba_constant, bf_t, bf_f), or a member of a variable that no
// scope types: an alias on it names its base type, as on a variable.
template <NodeType node>
tref adt_flatten_rewrite_constant(tref n, const adt_registry<node>& reg) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	tref typed_node = adt_flatten_find_child<node>(n, tau::typed);
	if (!typed_node) return n;
	size_t tname = typename tau::traverser(typed_node) | tau::type
		| tau::traverser::data;
	if (!reg.defines(tname) || !reg.is_alias(tname)) return n;
	trefs children;
	for (tref c : t.get_children())
		children.push_back(c == typed_node ? reg.alias_target(tname) : c);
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
			if (reg.defines(tname) && reg.is_alias(tname)
				&& !(tr | tau::type | tau::subtype | tau::traverser::ref))
			{
				ba_type = get_ba_type_id<node>(reg.alias_target(tname));
				changed = true;
			}
		}
	if (!changed) return n;
	// the data of an operator say how it was written (a cast, neg, abs)
	if (t.is(tau::bf_cast) || t.is(tau::bf_sub) || t.is(tau::bf_max)
		|| t.is(tau::bf_float_op) || t.is(tau::bf_float_test))
		return tau::get(t.value.ba_retype(ba_type), new_kids);
	return tau::get_typed(t.get_type(), new_kids, ba_type);
}

// The pairs of a substitution (`s`) or instantiation (`i`) group, match and
// replacement in turn. A tuple-typed match side (a variable of a tuple type,
// or a member that is itself a tuple) stands for its members, as it does in
// an equality: the pair becomes one pair per member, so that
// `s x:K = 0 [x:K / 1]` means the same as the substitution written member by
// member. The replacement is 0 or 1, which every member takes, or a
// variable: a tuple of the same members, or one with no type, whose member
// of the same path replaces each member. A member access whose head
// has no type here (`x.a`, against an entry of the history that was
// flattened earlier) is written as the flattened member is named (`x.a`, see
// adt_flatten_build_flat_var), so that it can match it.
template <NodeType node>
result<tref> adt_flatten_rewrite_subst_group(tref n,
		const adt_registry<node>& reg, const adt_scope_stack& scopes,
		io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(n);
	const trefs kids = t.get_children();
	// the `variable` right under a `bf` (an argument as parsed), or null
	auto var_of = [](tref c) -> tref {
		const auto& tc = tau::get(c);
		if (!tc.is(tau::bf) || tc.children_size() != 1) return nullptr;
		return tau::get(tc.first()).is(tau::variable) ? tc.first() : nullptr;
	};
	// `x.a` with no type here, as the flattened member `x.a`; null when
	// @p c is no such member access
	auto fold = [&reg, &scopes, &var_of](tref c) -> result<tref> {
		result<tref> r;
		tref v = var_of(c);
		if (!v || !adt_flatten_find_child<node>(v, tau::member_path)
			|| tau::get(tau::get(v).first()).is(tau::uconst_name))
			return r.with_value(tref{ nullptr });
		TAU_TRY(adt_resolution<node> res,
			adt_resolve_var<node>(v, reg, scopes));
		if (res.kind != adt_resolution<node>::k_not_adt)
			return r.with_value(tref{ nullptr });
		tref typed_node = adt_flatten_find_child<node>(v, tau::typed);
		return r.with_value(tau::get(tau::bf,
			adt_flatten_build_flat_var<node>(res.head,
				adt_flatten_describe_var<node>(v), typed_node,
				typed_node != nullptr)));
	};
	// a match or replacement that is no tuple, rewritten as any term
	auto plain = [&](tref c) -> result<tref> {
		result<tref> r;
		TAU_TRY(tref f, fold(c));
		if (!f) { TAU_TRY(f, adt_flatten_rewrite<node>(c, reg, scopes, ctx)); }
		return r.with_value(f);
	};
	auto refuse = [&r](const std::string& msg, tref match, tref with)
		-> result<tref>
	{
		return r.with_error(code::type_error, msg,
			{{label::name, tau::get(match).to_str()},
			 {label::value, tau::get(with).to_str()}});
	};
	const std::string by_member = "a tuple is replaced member by member: "
		"replace it by 0, 1 or a variable of its type";
	const std::string other_members =
		"a tuple is replaced by a tuple of other members";
	trefs out;
	bool changed = false;
	for (size_t i = 0; i + 1 < kids.size(); i += 2) {
		poll_limits();
		tref match = kids[i], with = kids[i + 1];
		tref mv = var_of(match);
		adt_resolution<node> res;
		if (mv) { TAU_TRY(res, adt_resolve_var<node>(mv, reg, scopes)); }
		if (!mv || res.kind != adt_resolution<node>::k_partial) {
			TAU_TRY(tref fm, plain(match));
			TAU_TRY(tref fw, plain(with));
			changed = changed || fm != match || fw != with;
			out.push_back(fm), out.push_back(fw);
			continue;
		}
		changed = true;
		// the replacement of each member, in the order of res.members
		trefs reps;
		const auto& wc = tau::get(with);
		tref wcontent = wc.is(tau::bf) && wc.children_size() == 1
			? wc.first() : nullptr;
		if (wcontent && (tau::get(wcontent).is(tau::bf_f)
				|| tau::get(wcontent).is(tau::bf_t))
			&& !tau::get(wcontent).has_child())
		{
			reps.assign(res.members.size(), with);
		} else if (tref wv = var_of(with); wv) {
			TAU_TRY(adt_resolution<node> wres,
				adt_resolve_var<node>(wv, reg, scopes));
			if (wres.kind == adt_resolution<node>::k_partial) {
				if (wres.members.size() != res.members.size())
					return refuse(other_members, match, with);
				for (size_t k = 0; k < res.members.size(); ++k) {
					const auto& m = res.members[k];
					const auto& wm = wres.members[k];
					if (m.suffix != wm.suffix || !is_same_ba_type<node>(
							m.base_type, wm.base_type))
						return refuse(other_members, match, with);
					reps.push_back(tau::get(tau::bf,
						adt_flatten_build_flat_var<node>(wres.head,
							wm.name, wm.base_type, true)));
				}
			} else if (wres.kind == adt_resolution<node>::k_not_adt
				&& !adt_flatten_find_child<node>(wv, tau::typed)
				&& !adt_flatten_find_child<node>(wv, tau::member_path)
				&& !tau::get(tau::get(wv).first()).is(tau::uconst_name))
			{
				// a variable of no type takes the members' paths
				// and types
				const std::string base =
					adt_flatten_describe_var<node>(wv);
				for (const auto& m : res.members) {
					std::string name = base;
					for (size_t sid : m.suffix) name += "." + dict(sid);
					reps.push_back(tau::get(tau::bf,
						adt_flatten_build_flat_var<node>(wres.head,
							name, m.base_type, true)));
				}
			} else return refuse(by_member, match, with);
		} else return refuse(by_member, match, with);
		for (size_t k = 0; k < res.members.size(); ++k) {
			const auto& m = res.members[k];
			out.push_back(tau::get(tau::bf, adt_flatten_build_flat_var<node>(
				res.head, m.name, m.base_type, true)));
			out.push_back(reps[k]);
		}
	}
	if (!changed) return r.with_value(n);
	return r.with_value(tau::get_typed(t.get_type(), out, t.get_ba_type()));
}

// Generic dispatch: quantifiers and `=`/`!=` are special-cased,
// `variable` nodes are resolved/rewritten in place, rec_relation opens its
// own scope (formals untouched, see adt_flatten_rewrite_rec_relation),
// `definitions`/`spec_multiline` have their `type_def` children erased,
// `wff`/`bf` wrappers and every other node kind (`spec`/`start`, `main`,
// wff_and, bf_or, ref_args, offsets, ...) are rebuilt bottom-up with
// rewritten children, reusing the original node (no reconstruction) when
// nothing under it changed. This is deliberately
// agnostic about which nonterminal is the tree's actual root (`spec` vs.
// whatever the grammar's start symbol really materializes as, or
// `spec_multiline` when a caller parses with that start symbol instead --
// e.g. REPL scripting): `definitions`/`spec_multiline` are found and erased
// wherever normal descent from the root reaches them, and if
// erasing every type_def empties a `definitions` (which, unlike
// `spec_multiline`, cannot itself be empty per the grammar's `+` repetition
// -- `spec_multiline`'s own `_` alternative already allows zero items, so an
// emptied one is a legitimately printable node as-is), a child that comes
// back as a null tref (adt_flatten_rewrite's own "drop me" signal, distinct
// from an error in the report) is simply omitted from its parent's rebuilt
// children list -- so an emptied `definitions` node disappears the same way
// it would if the source had no definitions at all, however many/few levels
// above the root that turns out to be.
//
// The descent through the rebuilt nodes and the quantifiers keeps its own
// stack instead of recursing: the depth of the tree is the nesting the user
// writes (a formula in 20000 parentheses, or as many nested quantifiers),
// and one native frame per level overflowed the process stack. The
// children of a node are rewritten in order, so the reports come in the
// order a recursive descent gave them.
template <NodeType node>
result<tref> adt_flatten_rewrite(tref root, const adt_registry<node>& reg,
		const adt_scope_stack& open_scopes, io_context<node>* ctx)
{
	using tau = tree<node>;
	result<tref> r;
	// The scope of each open quantifier is pushed here and popped after its
	// body; see adt_flatten_open_quantifier for why the stack is shared.
	adt_scope_stack& scopes = const_cast<adt_scope_stack&>(open_scopes);
	// An input_def/output_def appears as a direct child of `definitions`/
	// `spec_multiline` (parser/tau.tgf's `spec_part`) in a spec-file-shaped
	// tree, or as the sole child of a `def_input_cmd`/`def_output_cmd` node
	// (parser/tau.tgf's `input_def :def_input_cmd` / `output_def
	// :def_output_cmd`) in the REPL's `cli` grammar -- never nested inside a
	// quantifier/rec_relation/ref/equality -- so these are the only two
	// places that need to special-case it (adt_flatten_rewrite_io_def is
	// never reached any other way). See the `case tau::def_input_cmd`
	// below for the REPL path.
	auto rewrite_child = [&](tref g) -> result<tref> {
		if (tau::get(g).is(tau::input_def) || tau::get(g).is(tau::output_def))
			return adt_flatten_rewrite_io_def<node>(g, reg, ctx);
		return adt_flatten_rewrite<node>(g, reg, scopes, ctx);
	};

	// A node whose children are being rewritten: a quantifier, whose only
	// child here is its body, or a node rebuilt from its children.
	struct frame {
		tref n;
		trefs kids;
		size_t next = 0;
		trefs new_kids{};
		bool changed = false;
		bool quantifier = false; // its scope is pushed on scopes
		std::vector<tref> member_vars{};
	};
	std::vector<frame> stack;
	// The scope of every quantifier still open is popped on every way out,
	// a limit_reached thrown from below included.
	struct pop_scopes {
		adt_scope_stack& s;
		const std::vector<frame>& f;
		~pop_scopes() { for (const frame& x : f) if (x.quantifier) s.pop_back(); }
	} popper{ scopes, stack };

	if (!root) return r.with_value(root);
	tref value = nullptr;   // the rewrite of the node last done
	bool done = false;      // whether value is to be handed to its parent
	tref pending = root;    // the node to start next
	for (;;) {
		if (pending) {
			tref n = pending;
			pending = nullptr;
			poll_limits();
			const auto& t = tau::get(n);
			const auto nt = t.get_type();
			done = true;
			switch (nt) {
			case tau::wff_all: case tau::wff_ex:
			case tau::bf_fall: case tau::bf_fex: {
				stack.push_back(frame{ n, trefs{ t.second() } });
				TAU_TRY(stack.back().member_vars,
					adt_flatten_open_quantifier<node>(n, reg, scopes));
				stack.back().quantifier = true;
				done = false;
				break;
			}
			case tau::bf_eq: case tau::bf_neq: {
				TAU_TRY(value, adt_flatten_rewrite_equality<node>(
					n, nt, reg, scopes, ctx));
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
				// A CALL SITE ref (inside wff_ref/bf_ref, or a rec_relation body
				// that is itself a bare ref) -- a rec_relation's own HEAD ref is
				// never reached here, see adt_flatten_rewrite_rec_relation.
				TAU_TRY(value, adt_flatten_rewrite_ref<node>(
					n, reg, scopes, false, ctx));
				break;
			}
			case tau::rec_relation: {
				TAU_TRY(value, adt_flatten_rewrite_rec_relation<node>(
					n, reg, scopes, ctx));
				break;
			}
			case tau::subst_group: case tau::inst_group: {
				TAU_TRY(value, adt_flatten_rewrite_subst_group<node>(
					n, reg, scopes, ctx));
				break;
			}
			case tau::def_input_cmd: case tau::def_output_cmd: {
				// REPL form of an io def. adt_flatten_rewrite_io_def's registration
				// side effect (ctx->adt_streams plus the per-member ctx->inputs/
				// outputs entries -- what lets the grouped reader/writer and
				// continue_running's combined tuple-literal prompt find a tuple
				// stream's members) must run here too, exactly like the
				// definitions/spec_multiline case below. Unlike that case, though,
				// a REPL command is never erased: def_input_cmd()/def_output_cmd()
				// (repl_evaluator.tmpl.h) need their own child intact afterward, to
				// store and echo it back to the user -- so a tuple-typed def's
				// "drop me" (nullptr) signal is deliberately NOT propagated
				// upward here; only an alias rewrite (a non-null, changed tref)
				// replaces the child, and the original child is kept otherwise.
				tref g = t.first();
				TAU_TRY(tref new_child, adt_flatten_rewrite_io_def<node>(g, reg, ctx));
				if (!new_child) new_child = g;
				value = new_child == g ? n
					: tau::get_typed(nt, trefs{ new_child }, t.get_ba_type());
				break;
			}
			case tau::definitions: {
				trefs kept;
				for (tref g : t.get_children()) {
					if (tau::get(g).is(tau::type_def)) continue; // erased
					TAU_TRY(tref child, rewrite_child(g));
					if (child) kept.push_back(child); // child == nullptr: a tuple-typed io def, dropped
				}
				value = kept.empty() ? nullptr // signal: drop this node
					: tau::get(tau::definitions, kept);
				break;
			}
			case tau::spec_multiline: {
				trefs kept;
				for (tref g : t.get_children()) {
					if (tau::get(g).is(tau::type_def)) continue; // erased
					TAU_TRY(tref child, rewrite_child(g));
					if (child) kept.push_back(child); // child == nullptr: a tuple-typed io def, dropped
				}
				value = tau::get(tau::spec_multiline, kept); // may legitimately be empty
				break;
			}
			default: // a cast, or a node rebuilt from its children
				stack.push_back(frame{ n, t.get_children() });
				done = false;
				break;
			}
		}
		if (done) {
			if (stack.empty()) return r.with_value(value);
			frame& p = stack.back();
			tref c = p.kids[p.next++];
			if (p.quantifier) p.new_kids.push_back(value);
			else if (value == nullptr) p.changed = true; // dropped (emptied definitions)
			else {
				p.changed = p.changed || value != c;
				p.new_kids.push_back(value);
			}
			done = false;
		}
		frame& f = stack.back();
		if (f.next < f.kids.size()) {
			pending = f.kids[f.next];
			continue;
		}
		if (f.quantifier) {
			value = adt_flatten_close_quantifier<node>(
				tau::get(f.n).get_type(), f.member_vars, f.new_kids[0]);
			scopes.pop_back();
		} else value = adt_flatten_rebuild<node>(f.n, f.new_kids, f.changed, reg);
		stack.pop_back();
		done = true;
	}
}

// An io stream def's own head may never carry a member_path; returns an
// error report when it does. parser/tau.tgf's grammar still allows one
// syntactically (`input_def/output_def => io_var_name [member_path] [typed]
// ...` -- changing the grammar shifts nonterminal ids, which reorders
// id-derived test output, so it is rejected here instead), but it is always
// meaningless:
// input_def/output_def are never wrapped in a `variable` node (see
// adt_flatten_collect_local's own comment on this same shape), so nothing
// downstream ever resolves a path against a registry for it, and
// process_io_def (tau_tree_from_parser.tmpl.h) would silently register the
// stream under the BARE head name regardless, discarding the path
// (`p.a := in console.` would silently register under `p`).
template <NodeType node>
result<bool> adt_flatten_check_io_def_head(tref n) {
	using tau = tree<node>;
	result<bool> r;
	tref mp = adt_flatten_find_child<node>(n, tau::member_path);
	if (!mp) return r.with_value(true);
	return r.with_error(code::type_error,
		"an io stream definition takes a plain stream name; declare the "
		"stream with a tuple type instead ('"
			+ adt_flatten_describe_var<node>(n) + "' := "
			+ (tau::get(n).is(tau::input_def) ? "in" : "out")
			+ " ...)",
		{{label::value, adt_flatten_describe_var<node>(n)}});
}

// Returns an error report when a parsed io stream def's annotation names a
// type that is neither a base type of the configured pack nor declared (by
// this spec, in any order, or earlier in the session, @p reg), or a declared
// one that is an alias of such a type or a tuple with a member of it, as for
// a variable's annotation (resolve_scope_type) and a cast. A stream keeps the
// type it was first given for the rest of a REPL session, so an opaque name
// would stay its type even after a later line declares that name, while
// each reread of the stored def resolves the declared type: the two would
// disagree on every formula that reads the stream.
template <NodeType node>
result<bool> adt_flatten_check_io_def_type(tref n,
		const adt_registry<node>& reg) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<bool> r;
	tref typed_node = adt_flatten_find_child<node>(n, tau::typed);
	if (!typed_node) return r.with_value(true);
	size_t tname = tt(typed_node) | tau::type | tt::data;
	// a type of functions, `bf`, is refused with its reason (so_link.h)
	auto known = [](size_t name) { return dict(name) == "bf"
		|| pack_owns_ba_type_name<node>(dict(name)); };
	size_t unknown = 0;
	if (!reg.defines(tname)) {
		if (!known(tname)) unknown = tname;
	} else {
		// a declared type may name one that is not, as an alias of it or
		// as a member (adt_registry::build passes the name on)
		auto check = [&](tref base) {
			tref type = tau::get(base).find_top(is<node, tau::type>);
			const size_t name = type ? tt(type) | tt::data : 0;
			if (!unknown && name && !known(name)) unknown = name;
		};
		if (reg.is_alias(tname)) check(reg.alias_target(tname));
		else if (reg.is_tuple(tname))
			for (const auto& m : reg.members(tname)) check(m.base_type);
	}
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

// The declared types inside the types of functions and operators, `bf[2]<A>` and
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
	TAU_TRY(adt_registry<node> registered,
		adt_registry<node>::build(spec, session_type_defs));

	// Reject every input_def/output_def whose own head carries a
	// member_path, unconditionally -- BEFORE the empty-registry fast path
	// below, so this applies even to a spec with no type_defs at all (e.g.
	// a plain `p.a := in console.`, no ADTs involved). select_all finds an
	// input_def/output_def wherever it sits in the tree, so this covers
	// both a spec-file def (under definitions/spec_multiline) and a REPL
	// def (under def_input_cmd/def_output_cmd) alike, with no separate
	// per-path handling needed. The same scan refuses a def annotated with
	// a type no one declared, which the fast path would otherwise keep.
	for (tref d : tau::get(spec).select_all(is<node, tau::input_def>))
		if (!r.merge_take(adt_flatten_check_io_def_head<node>(d))
			|| !r.merge_take(adt_flatten_check_io_def_type<node>(
				d, registered)))
			return r;
	for (tref d : tau::get(spec).select_all(is<node, tau::output_def>))
		if (!r.merge_take(adt_flatten_check_io_def_head<node>(d))
			|| !r.merge_take(adt_flatten_check_io_def_type<node>(
				d, registered)))
			return r;

	// Fast path for the fully-empty case: nothing declared anywhere, so no
	// variable could carry an ADT type. @p session_type_defs can make the
	// registry non-empty on a spec with no type_def of its own -- the
	// printed-and-reparsed output of an earlier flatten reparses "x.a" as a
	// bare variable "x" plus a member_path ".a" (there is no type_def left
	// to erase, so this fast path does not apply then) -- so
	// adt_resolve_var's own "no known ADT type in scope" check, gated on
	// adt_registry::declares_locally, is what keeps that case a no-op and
	// preserves flatten(flatten(x)) == flatten(x); see its comment there.
	// A member of a tuple printed by an earlier command still reads as
	// that member (adt_flatten_fold_uconst_member).
	// A spec read apart from the session's type declarations (the text of
	// a tau constant, parse_tau) has an empty registry, yet it can name a
	// stream an earlier line declared with a tuple type: that stream's
	// layout (ctx->adt_streams) is pinned below, so it is flattened as in
	// a plain formula and not typed with the member's type and then
	// refused against its declaration.
	const bool pinned_streams = ctx && std::ranges::any_of(
		ctx->adt_streams, [](const auto& p) { return p.second.type_sid; });
	if (registered.empty() && !pinned_streams)
		return r.with_value(adt_flatten_fold_uconst_members<node>(spec));
	const adt_registry<node>& reg = registered;

	// A declared type takes no parameter (`x:Byte[16]` with type Byte =
	// bv[8]): every site below reads only the name of a declared type, so
	// a parameter on it would be dropped. Refused wherever an annotation
	// names one; the registry refuses it in a type definition. Without a
	// declared type (the fast path above) there is nothing to refuse.
	for (tref t : tau::get(spec).select_all(is<node, tau::typed>)) {
		using tt = typename tau::traverser;
		size_t tname = tt(t) | tau::type | tt::data;
		if (reg.defines(tname)
			&& (tt(t) | tau::type | tau::subtype | tt::ref))
			return r.with_error(code::type_error,
				"a declared type takes no parameter",
				{{label::name, dict(tname)}});
	}

	TAU_TRY(spec, adt_flatten_function_types<node>(spec, reg));

	adt_scope_stack scopes;
	std::map<adt_scope_key, adt_scope_entry> global;
	if (!r.merge_take(adt_flatten_collect_local<node>(spec, reg, global, {})))
		return r;
	if (ctx) {
		// A tuple-typed stream an earlier parse declared (a REPL line)
		// carries no annotation here: its layout names its type and its
		// members, unless this spec declares the stream again with an
		// annotation of its own. An un-annotated redeclaration keeps the
		// layout (adt_flatten_rewrite_io_def), so the stream stays typed
		// for the formulas of this spec too.
		std::set<size_t> declared;
		for (tref d : tau::get(spec).select_all([](tref n) {
			return is<node, tau::input_def>(n) || is<node, tau::output_def>(n); }))
			if (adt_flatten_find_child<node>(d, tau::typed))
				declared.insert(tau::get(tau::get(d).first()).get_string_id());
		for (const auto& [root, layout] : ctx->adt_streams) {
			// The layout is the stream's tuple type, also when its name
			// now names another type.
			if (!layout.type_sid || declared.contains(root)) continue;
			global.try_emplace(adt_scope_key{ root, true },
				adt_scope_entry{ layout.type_sid });
			std::vector<adt_member<node>> members;
			for (const auto& c : layout.components)
				members.push_back({ c.path, c.base_type });
			registered.pin_stream(root, layout.type_sid, std::move(members));
		}
		// A definition this spec writes is read with the types this spec
		// sees: an earlier record of its formals is stale.
		for (tref rr : tau::get(spec).select_all(is<node, tau::rec_relation>)) {
			// a stored head is wrapped by type inference (wff > wff_ref >
			// ref, bf > bf_ref > ref); its symbol is the ref's first child
			tref head = tau::get(rr).first();
			while (head && !tau::get(head).is(tau::ref)) {
				const auto& w = tau::get(head);
				if (w.children_size() == 0 || !(w.is(tau::bf)
					|| w.is(tau::bf_ref) || w.is(tau::wff)
					|| w.is(tau::wff_ref))) { head = nullptr; break; }
				head = w.first();
			}
			if (!head || tau::get(head).children_size() == 0) continue;
			const auto& sym = tau::get(tau::get(head).first());
			if (!sym.is_string()) continue;
			tref args = adt_flatten_find_child<node>(head, tau::ref_args);
			tref offs = adt_flatten_find_child<node>(head, tau::offsets);
			ctx->adt_formals.erase({ sym.get_string_id(),
				args ? tau::get(args).children_size() : 0,
				offs ? tau::get(offs).children_size() : 0 });
		}
	}
	scopes.push_back(std::move(global));

	// `definitions` (and, within it, type_def erasure) is handled generically
	// by adt_flatten_rewrite wherever normal recursive descent from @p spec
	// reaches it -- see that function's header comment. No special-casing of
	// @p spec's own shape is needed here.
	TAU_TRY(tref flattened, adt_flatten_rewrite<node>(spec, reg, scopes, ctx));
	return r.with_value(flattened);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ADT__ADT_FLATTEN_TMPL_H__
