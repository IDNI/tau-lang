// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__
#define __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <ranges>
#include <cctype>
#include <limits.h>

#include "global_limits.h"
#include "tau_tree.h"
#include "union_find.h"
#include "ba_types.h"
#include "type_scoped_resolver.h"
#include "ltl_aba_limits.h"
#include "second_order/so_link_operators.h"
#include "natural_bits.h"
#include <set>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "inference"

namespace idni::tau_lang {

// Declared here as well: this header is read ahead of the normal-form
// headers that define it.
template <NodeType node> tref fuse_constants(tref fm);

// A ba_constant whose source text could not be parsed under the type id
// that inference assigned to it, or an element annotated with a type the
// pack does not own.
struct parse_error {
	/// The ba_constant, or the annotated element.
	tref element;
	/// The type it failed to parse under, or the annotated type.
	size_t type_id;
	/// What the BA parser reported, when it reported anything.
	std::shared_ptr<report> detail = nullptr;
	/// The annotation names a type the pack does not own: nothing was
	/// parsed.
	bool unknown_type = false;
	/// A refusal with a message of its own: nothing was parsed, and the
	/// message replaces the one of an unparsable constant.
	std::string message{};
};

// Whether @p s is a number as it is written without braces: 5, 255, 0.5.
inline bool is_plain_number(std::string_view s) {
	const size_t dot = s.find('.');
	auto digits = [](std::string_view d) {
		return !d.empty() && std::ranges::all_of(d, [](char c) {
			return c >= '0' && c <= '9'; }); };
	return dot == s.npos ? digits(s)
		: digits(s.substr(0, dot)) && digits(s.substr(dot + 1));
}

// The parse report of a failed get_ba_constant_from_source, kept for the
// parse_error it turns into.
inline std::shared_ptr<report> parse_detail(result<tref>&& parsed) {
	return std::make_shared<report>(std::move(parsed).report());
}

// A type that names a parameterized family but never acquires the
// parameter: neither its own annotation, nor a cast's operand, supplies one.
struct incomplete_type_error {
	/// The node carrying the type.
	tref element;
	/// The parameterless family type.
	size_t type_id;
};

// A type error of the width rule of `overflow off`
// (ba_types_inference_off.tmpl.h), with its own message.
struct width_error {
	std::string message;
};

// Node kind -> (canonized node -> type id); see get_typeable_type_ids_by_type.
template<NodeType node>
using typeables_type_id_map = std::map<size_t, subtree_map<node, size_t>>;

// True for the node kinds that can carry a BA type and take part in
// inference: variables, BA constants, bf_t/bf_f and references. Default
// query of get_typeable_type_ids_by_type.
template<NodeType node>
bool is_typeable(tref t) {
	using tau = tree<node>;

	return is<node, tau::variable>(t)
		|| is<node, tau::ba_constant>(t)
		|| is<node, tau::bf_t>(t)
		|| is<node, tau::bf_f>(t)
		|| is<node, tau::ref>(t);
}

// An iterative preorder search of @p t's own subtree for the first node
// with a non-zero effective BA type (own type or a `typed` structural
// child); 0 when nothing under @p t is typed yet.
template <NodeType node>
size_t find_effective_ba_type(tref t) {
	size_t type = 0;
	auto f = [&type](const tref n) {
		type = get_effective_ba_type<node>(n);
		return type == 0;
	};
	pre_order<node>(t).search_unique(f);
	return type;
}

// `true` when @p type_id is not a complete type of its family: a
// parameterized family with no parameter of its own (the pack supplies no
// default for it any more), or a parameter on a family that takes none.
template <NodeType node>
bool type_needs_param(size_t type_id) {
	using tau = tree<node>;
	auto type_tree = ba_types<node>::type_tree(type_id);
	// an invalid id needs nothing; its report waits for the next boundary
	if (!type_tree.has_value())
		return note_pending_failure(std::move(type_tree)), false;
	if (pack_type_family_incomplete<node>(type_id, type_tree.value()))
		return true;
	// `sbf[8]`: the owner reads no parameter where the tree has one
	if (!type_tree.value()
		|| !tau::get(type_tree.value()).find_top(is<node, tau::subtype>))
		return false;
	auto family = pack_type_family_param<node>(type_tree.value());
	return family && !family->second.has_value();
}

// Logs, at debug level, that @p var received the default type inside the
// environment @p env; @p bv selects the "Default bv width" wording. The
// type name is omitted for io variables and ba_constants.
template <NodeType node>
void default_typing_message(tref var, tref env, const bool bv = false) {
	using tau = tree<node>;

	const size_t type = tau::get(var).get_ba_type();
	if (bv) LOG_DEBUG << "Default bv width given to " << LOG_FM(var)
		<< ": " << LOG_BA_TYPE(type) << ", in " << LOG_FM(env);
	else LOG_DEBUG << "Default type given to " << LOG_FM(var)
		<< ": " << LOG_BA_TYPE(type) << ", in " << LOG_FM(env);
}

// canonize is the type-inference KEY builder -- it untypes,
// unwraps a `bf` wrapper, and rewrites any io_var to
// variable(io_var(var_name)) DROPPING the offset/shift. That last part is
// load-bearing: it is what makes typed history entries of one stream match
// across time points, so scope maps stay per-stream, not per-instant.
template<NodeType node>
tref canonize(tref t) {
	using tau = tree<node>;
	using tt = tau::traverser;

	// A bf_cast is keyed as itself: its target type IS its identity (two
	// casts of one operand to different widths are different members of a
	// scope), and stripping it would also make a conflict report print the
	// cast as "(bv[0]) x" instead of what the user wrote.
	if (tau::get(t).is(tau::bf_cast)) return t;
	tref new_t = untype<node>(t);
	if (tau::get(new_t).is(tau::bf)) new_t = tau::trim(new_t);
	if (auto var_name = tt(new_t) | tau::io_var | tau::var_name | tt::ref; var_name)
		new_t = tau::get(tau::variable, tau::get(tau::io_var, { var_name }));
	return new_t;
}

// Element-wise canonize.
template<NodeType node>
trefs canonize(trefs ts) {
	trefs new_ts;
	for (auto t : ts)
		new_ts.push_back(canonize<node>(t));
	return new_ts;
}

// Returns true if n has already been typed (ba_type != 0).
template<NodeType node>
bool is_processed(tref n) {
	return tree<node>::get(n).get_ba_type() != 0;
}

// Descends through the single-child wrappers the grammar puts around a
// reference (`bf` > `bf_ref` > `ref`, `wff` > `wff_ref` > `ref`, and the
// `wff` > `wff_ref` > `bf` > `bf_ref` > `ref` mix a reclassified head can
// carry) and returns the `ref` inside, or nullptr if @p n does not wrap one.
// Only those four kinds are wrappers. An operator with one operand (`!`,
// `'`, a temporal operator, `-`) is not: `!q(x)` wraps
// no reference, and read as one it lost its `!`.
template<NodeType node>
tref unwrap_to_ref(tref n) {
	using tau = tree<node>;
	while (n && !tau::get(n).is(tau::ref)) {
		const auto& t = tau::get(n);
		if (t.children_size() != 1 || !(t.is(tau::bf) || t.is(tau::bf_ref)
			|| t.is(tau::wff) || t.is(tau::wff_ref))) return nullptr;
		n = t.first();
	}
	return n;
}

// Returns the signature <symbol id, offset arity, argument arity>
// identifying a reference. @p func must be a `ref` or wrap one (see
// unwrap_to_ref); anything else is a debug-assert violation.
template <NodeType node>
std::tuple<size_t, int_t, int_t> get_function_signature(tref func) {
	using tau = tree<node>;
	using tt = tau::traverser;

	// We accept any of the wrappers a reference can come in, not just
	// bf > bf_ref > ref: a definition head reclassified as functional is
	// still wrapped in the wff_ref the parser gave it.
	if (tref ref = unwrap_to_ref<node>(func); ref) func = ref;
	DBG(assert(tau::get(func).is(tau::ref)));

	const tau& ref_head = tau::get(func);
	size_t sym = ref_head[0].get_string_id();
	int_t offset_args = 0;
	if (auto o = tt(ref_head) | tau::offsets; o)
		offset_args = static_cast<int_t>(tau::get(o | tt::ref).children_size());
	int_t params = static_cast<int_t>(
		tau::get(tt(ref_head) | tau::ref_args | tt::ref).children_size());

	return std::make_tuple(sym, offset_args, params);
}

// True iff a bf under @p parent starts its own type context: the parent
// is null or is none of the bf/bv operators, bf quantifiers and atomic
// formulas, which type their operands through their own scope instead.
template<NodeType node>
bool is_top_level_bf(tref parent) {
	using tau = tree<node>;
	if (parent == nullptr) return true;
	auto nt = tau::get(parent).get_type();
	switch (nt) {
		// bf logical connectives
		case tau::bf_and: case tau::bf_or: case tau::bf_neg:
		case tau::bf_xor:
		// bv ops
		case tau::bf_nor: case tau::bf_nand: case tau::bf_xnor:
		case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
		case tau::bf_div: case tau::bf_mod: case tau::bf_shr:
		case tau::bf_shl: case tau::bf_min: case tau::bf_max:
		case tau::bf_float_op:
		// bf quantifiers
		case tau::bf_fall: case tau::bf_fex:
		// bf atomic formulas
		case tau::bf_eq: case tau::bf_neq: case tau::bf_lteq:
		case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
		case tau::bf_gteq: case tau::bf_ngteq: case tau::bf_lt:
		case tau::bf_nlt: case tau::bf_interval: case tau::bf_float_test:
			return false;
		default:
			return true;
	}
}

// Rebuilds @p n with its value retyped to @p new_type; the children are
// kept as they are.
template<NodeType node>
tref retype(tref n, const size_t new_type) {
	using tau = tree<node>;
	auto t = tau::get(n);
	return (tau::get(n).has_child())
		? tau::get(t.value.ba_retype(new_type), t.get_children())
		: tau::get(t.value.ba_retype(new_type));
};

// Collects the nodes under @p n matching @p query, without descending
// into nodes matching @p stop (offsets by default), and groups them by
// node kind into canonized-node -> effective-type maps. Repeated
// occurrences of one canonized element are unified; returns an
// inference_error on the first incompatible pair.
template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> get_typeable_type_ids_by_type(
		tref n,	const std::function<bool(tref)>& query = is_typeable<node>,
		const std::function<bool(tref)>& stop = is<node, tree<node>::offset>) {
	using tau = tree<node>;

	auto typeables = tau::get(n).select_all_until(query, stop);
	typeables_type_id_map<node> typeable_type_ids_by_type;
	for (tref typeable : typeables) {
		auto canonized = canonize<node>(typeable);
		auto nt = tau::get(typeable).get_type();
		if (typeable_type_ids_by_type.find(nt) == typeable_type_ids_by_type.end())
			typeable_type_ids_by_type[nt] = subtree_map<node, size_t>();
		if (auto it = typeable_type_ids_by_type[nt].find(canonized); it !=
				typeable_type_ids_by_type[nt].end()) {
			auto type_id = unify<node>(it->second, get_effective_ba_type<node>(typeable));
			if (type_id.has_value()) {
				typeable_type_ids_by_type[nt][canonized] = type_id.value();
				continue;
			}
			return inference_error{typeable, it->second, // conflicting or invalid type id
				get_effective_ba_type<node>(typeable),
				std::move(type_id).report()};
		}
		typeable_type_ids_by_type[nt][canonized] = get_effective_ba_type<node>(typeable);
	}
	return typeable_type_ids_by_type;
}

// Convenience overload: collect exactly the node kinds listed in
// @p types.
template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> get_typeable_type_ids_by_type(
		tref n, const std::initializer_list<size_t>& types) {
	return get_typeable_type_ids_by_type<node>(n, is<node>(types));
}

// A bf_cast is a type boundary: its operand is typed from its own
// annotations (type_annotated_operands), never from the enclosing atomic
// formula, whose scope merges every member into one type -- the whole point
// of `(bv[16]) x:bv[8] = c` is that x and c differ in width. A quantifier
// binder, however, must still learn the width of the variable it binds
// when that variable only occurs inside a cast: `ex x ((bv[16]) x:bv[8] =
// c)` otherwise binds an untyped x nobody uses, the binder is dropped, and
// the annotated x is left free. This lifts, for the variables @p bound
// already declares, the type each cast operand below @p body annotates
// them with.
template <NodeType node>
std::optional<inference_error> unify_bound_vars_with_cast_operands(tref body,
		typeables_type_id_map<node>& bound) {
	using tau = tree<node>;
	auto vars_it = bound.find(tau::variable);
	if (vars_it == bound.end()) return std::nullopt;
	auto& vars = vars_it->second;
	// A quantifier inside @p body that binds a variable of the same name
	// hides it: a cast under it annotates that other variable (`ex y:bv[3]
	// (ex y:bv[2] ((bv[3]) y = 0))`), not this one.
	std::optional<inference_error> err;
	std::function<void(tref, bool, const subtree_set<node>&)> go
		= [&](tref x, bool in_cast, const subtree_set<node>& hidden)
	{
		if (err) return;
		const auto& xt = tau::get(x);
		if (xt.is(tau::offset)) return;
		if (xt.is(tau::variable)) {
			if (!in_cast) return;
			tref canonized = canonize<node>(x);
			if (hidden.contains(canonized)) return;
			auto it = vars.find(canonized);
			if (it == vars.end()) return; // free here: typed by its annotation
			size_t type_id = get_effective_ba_type<node>(x);
			if (!type_id || is_untyped<node>(type_id)) return;
			auto unified = unify<node>(it->second, type_id);
			if (unified.has_value()) it->second = unified.value();
			else err = inference_error{canonized, it->second, type_id,
				std::move(unified).report()};
			return;
		}
		const bool cast = in_cast || xt.is(tau::bf_cast);
		if ((xt.is(tau::wff_ex) || xt.is(tau::wff_all) || xt.is(tau::bf_fex)
			|| xt.is(tau::bf_fall)) && xt.children_size() == 2)
		{
			subtree_set<node> h = hidden;
			for (tref v : tau::get(xt.child(0)).select_all(
					is<node, tau::variable>))
				h.insert(canonize<node>(v));
			go(xt.child(1), cast, h);
			return;
		}
		for (tref c : xt.children()) go(c, cast, hidden);
	};
	go(body, false, {});
	return err;
}

// A name that occurs in a cast operand is one symbol with its occurrences
// outside casts: one name, one type in its scope. The operand is typed apart
// from the atom around the cast (see unify_bound_vars_with_cast_operands),
// so without this the operand and the rest of the formula typed the same
// `x` differently (`(bv[1]) x:bv[1] = 0 && x = 1` was satisfiable), and an
// operand read only the types met before it (`(bv[1]) x = 0 && x:bv[1] = 0`
// failed, the other order did not). Before the traversal, every symbol that
// occurs in a cast operand gets the type it has anywhere in its scope:
// - an annotation of one of its occurrences, or
// - the one type the other members of an atom it occurs in agree on
//   (`x = 0:bv[1]`), the members of a cast operand inside that atom left
//   out (a cast is a type boundary).
// A symbol is found by lexical binding: a variable bound by a quantifier is
// the binder's (its occurrences in the binder's scope), a variable of a
// definition is that definition's (its formals and the other names of its
// body), any other variable is free. An uninterpreted constant (`<:c>`) is
// one symbol per name everywhere, and so is a stream (canonize drops the
// offset).
// A free variable or a stream or a constant is assigned its type in the
// outermost scope of @p resolver. A bound variable or a variable of a
// definition is annotated, at each of its occurrences that has no type, in
// @p fm itself. A free variable whose name a `fall` or `fex` also binds is
// left alone: inference types a free variable and a `fall`/`fex` binder of
// one name together, and leaves them to it. A variable that `all` or `ex`
// binds is a symbol of its own scope and exempts nothing.
template <NodeType node>
tref update_tref(tref n, size_t type);

template <NodeType node>
std::optional<inference_error> type_free_cast_operand_vars(tref& fm,
		type_scoped_resolver<node>& resolver) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::bf_cast>)) return std::nullopt;
	// "v:" + variable name, "s:" + stream name, "c:" + constant name, each
	// followed by the member path (`x.a` and `x.b` are two symbols), ""
	// for anything else
	auto key_of = [](tref v) -> std::string {
		tref head = tau::get(v).first();
		if (!head) return {};
		std::string path;
		for (tref c : tau::get(v).get_children())
			if (tau::get(c).is(tau::member_path))
				for (tref m : tau::get(c).get_children())
					path += "." + tau::get(m).get_string();
		if (tau::get(head).is(tau::var_name))
			return "v:" + tau::get(head).get_string() + path;
		if (tau::get(head).is(tau::uconst_name))
			return "c:" + tau::get(head).get_string() + path;
		if (tau::get(head).is(tau::io_var)) {
			tref vn = tau::get(head).first();
			if (vn && tau::get(vn).is(tau::var_name))
				return "s:" + tau::get(vn).get_string() + path;
		}
		return {};
	};
	auto usable = [](size_t ty) {
		return ty && !is_untyped<node>(ty) && !type_needs_param<node>(ty);
	};
	// a symbol: its key and the scope that binds it (0: free or global)
	using symbol = std::pair<std::string, size_t>;
	// the names in scope, innermost last; a key "" with a scope marks the
	// start of a definition, whose other names are its own
	std::vector<symbol> env;
	size_t scopes = 0;
	auto symbol_of = [&](const std::string& key) -> symbol {
		if (key.empty() || key[0] != 'v') return { key, 0 };
		for (auto it = env.rbegin(); it != env.rend(); ++it) {
			if (it->first == key) return *it;
			if (it->first.empty()) return { key, it->second };
		}
		return { key, 0 };
	};
	std::map<symbol, std::set<size_t>> types;
	std::map<symbol, tref> occurrence;
	std::set<symbol> in_cast;
	// the names a fall or fex binds
	std::set<std::string> bound_by_functional;
	// the leaves of an atom outside its casts
	std::function<void(tref, trefs&, std::set<size_t>&)> atom_leaves =
		[&](tref n, trefs& vars, std::set<size_t>& tys) {
			const auto& t = tau::get(n);
			if (t.is(tau::offset)) return;
			if (t.is(tau::bf_cast)) {
				// the cast is a member of the atom through its target
				// type; its operand is not
				if (size_t ty = get_effective_ba_type<node>(n); usable(ty))
					tys.insert(ty);
				return;
			}
			if (t.is(tau::variable)) {
				vars.push_back(n);
				if (size_t ty = get_effective_ba_type<node>(n); usable(ty))
					tys.insert(ty);
				return;
			}
			if (t.is(tau::ba_constant) || t.is(tau::bf_t) || t.is(tau::bf_f)) {
				if (size_t ty = get_effective_ba_type<node>(n); usable(ty))
					tys.insert(ty);
				return;
			}
			for (tref c : t.get_children()) atom_leaves(c, vars, tys);
		};
	// The symbols to annotate in the tree (bound or of a definition), with
	// their type; filled between the two passes.
	std::map<symbol, size_t> annotate;
	// One pass over @p n: collects (annotating = false) or rebuilds with
	// the symbols of `annotate` typed (true). Both passes number the scopes
	// alike.
	std::function<tref(tref, bool, bool)> walk =
		[&](tref n, bool under_cast, bool annotating) -> tref
	{
		const auto& t = tau::get(n);
		if (t.is(tau::offset)) return n;
		size_t pushed = 0;
		if (t.is(tau::rec_relation)) {
			// a definition: its head's variables, and every other
			// variable of its body, are its own
			env.emplace_back(std::string(), ++scopes), ++pushed;
		} else if (is_logical_or_functional_quant<node>(n)) {
			if (std::string k = key_of(t.first()); !k.empty()) {
				if (!annotating && is_functional_quantifier<node>(n))
					bound_by_functional.insert(k);
				env.emplace_back(k, ++scopes), ++pushed;
			}
		}
		if (!annotating && !under_cast && (is_atomic_fm<node>(n)
			|| (t.is(tau::wff) && t.child_is(tau::bf_float_test))))
		{
			trefs vars;
			std::set<size_t> tys;
			atom_leaves(n, vars, tys);
			if (tys.size() == 1)
				for (tref v : vars)
					if (std::string k = key_of(v); !k.empty())
						types[symbol_of(k)].insert(*tys.begin());
		}
		tref out = n;
		if (t.is(tau::variable)) {
			const std::string k = key_of(n);
			if (!k.empty()) {
				const symbol s = symbol_of(k);
				const size_t ty = get_effective_ba_type<node>(n);
				if (!annotating) {
					if (under_cast) in_cast.insert(s);
					if (usable(ty)) types[s].insert(ty);
					occurrence.try_emplace(s, n);
				} else if (auto it = annotate.find(s);
					it != annotate.end() && (!ty || is_untyped<node>(ty)))
					out = update_tref<node>(n, it->second);
			}
		} else {
			trefs ch;
			bool changed = false;
			for (tref c : t.get_children()) {
				tref rc = walk(c, under_cast || t.is(tau::bf_cast),
					annotating);
				changed |= rc != c;
				ch.push_back(rc);
			}
			if (changed) out = tau::get(t.value, ch);
		}
		env.resize(env.size() - pushed);
		return out;
	};
	walk(fm, false, false);
	for (const symbol& s : in_cast) {
		auto it = types.find(s);
		if (it == types.end() || it->second.empty()) continue;
		const size_t ty = *it->second.begin();
		if (s.second) {
			// two types for one symbol
			if (it->second.size() > 1)
				return inference_error{ occurrence.at(s), ty,
					*std::next(it->second.begin()) };
			annotate.emplace(s, ty);
			continue;
		}
		if (s.first[0] == 'v' && bound_by_functional.contains(s.first))
			continue;
		// each type in turn: a second one is a conflict
		for (size_t t : it->second) {
			auto assigned = resolver.assign(
				canonize<node>(occurrence.at(s)), t);
			if (auto err = std::get_if<inference_error>(&assigned))
				return *err;
		}
	}
	if (!annotate.empty()) {
		scopes = 0;
		fm = walk(fm, false, true);
	}
	return std::nullopt;
}

// Classifies a rec_relation as a function definition (true) or a
// predicate definition (false). Functional when either side carries a
// type or is a term, or when the body is a bare reference whose head
// symbol is recorded in @p function_symbols as called from a term
// position (see the note in the body). Non-rec_relation nodes return
// false.
template<NodeType node>
bool is_functional_relation(tref n, const auto& function_symbols) {
	using tau = tree<node>;

	auto t = tau::get(n);
	if (!is<node, tau::rec_relation>(n)) return false;
	// If the head is typed we have a functional relation.
	if (!is_untyped_tref<node>(t[0].get()) || t[0].is_term()) {
		return true;
	}
	if (!is_untyped_tref<node>(t[1].get()) || t[1].is_term()) {
		return true;
	}
	// A relation whose body is nothing but a reference says nothing about
	// being a formula; it was classified as a predicate only because
	// neither side carried a type. If its head symbol is also called from a
	// term position, it is a function. Without this,
	// `pred(int[t](1)) := int[t-1](1)` got a `wff_ref` head while every
	// call `add(pred(x), ...)` is a `bf_ref`, so the definition silently
	// never matched at the call site (issue 36). A body that is a genuine
	// formula (`p(x) := x' = 0`) stays a predicate: calling it from a term
	// position is a type error, not a reason to reinterpret it.
	if (unwrap_to_ref<node>(t[1].get()))
		if (tref head = unwrap_to_ref<node>(t[0].get()); head
			&& function_symbols.contains(
				get_function_signature<node>(head)))
		{
			return true;
		}
	// Otherwise, we have a predicate relation.
	return false;
}

// True iff the fixpoint reference @p n is to be typed as a function:
// the reference itself, or its fp_fallback expression, carries a type
// or is a term. Call only on refs that carry a fallback; non-ref nodes
// return false.
template<NodeType node>
bool is_functional_fallback(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;

	if (!is<node, tau::ref>(n)) return false;
	// If the head is typed we have a functional relation.
	if (!is_untyped_tref<node>(n) || tau::get(n).is_term()) {
		return true;
	}
	auto fallback = tt(n) | tau::fp_fallback | tt::first | tt::ref;
	if (!is_untyped_tref<node>(fallback) || tau::get(fallback).is_term()) {
		return true;
	}
	// Otherwise, we have a predicate callback.
	return false;
}

// True iff the reference @p n stands in a term position: it carries a
// type itself, or its signature was previously recorded as a function
// in @p function_symbols. An offset-free reference also counts when an
// INDEXED function signature with the same name and argument arity is
// recorded: that is how a fixpoint of a function recurrence is called
// (`g(y)` for `g[n](x) := ...`, resolved the same way by find_fpcalls
// in nso_rr.tmpl.h), so the exact-signature lookup alone can never see
// it. Non-ref nodes return false.
template<NodeType node>
bool is_functional_ref(tref n, const auto& function_symbols) {
	using tau = tree<node>;

	if (!is<node, tau::ref>(n)) return false;
	// If the head is typed we have a functional relation.
	if (!is_untyped_tref<node>(n)) {
		return true;
	}
	// If the head was previously defined as a function we also have a functional ref
	// Otherwise, we have a predicate callback.
	auto sig = get_function_signature<node>(n);
	if (function_symbols.contains(sig)) return true;
	// Offset-free fixpoint call to an indexed function recurrence.
	if (std::get<1>(sig) == 0)
		for (const auto& [fsig, _] : function_symbols)
			if (std::get<0>(fsig) == std::get<0>(sig)
				&& std::get<2>(fsig) == std::get<2>(sig)
				&& std::get<1>(fsig) > 0) return true;
	return false;
}

// Retypes an interior term node from its children: rebuilds @p n typed
// with the first non-zero type found among them (0 when none carries
// one). The children themselves are kept as they are.
template<NodeType node>
tref update_ba_symbol(tref n) {
	using tau = tree<node>;

	// We have one child at least and we know that the types of the
	// children have already been updated and they are consistent.
	auto t = tau::get(n);
	auto chs = t.get_children();
	size_t n_type = 0;
	for (tref c : chs) {
		const size_t ct = tau::get(c).get_ba_type();
		if (ct != 0) {
			n_type = ct;
			break;
		}
	}
	auto new_n = tau::get_raw(t.value.ba_retype(n_type), chs.data(), chs.size());
	return new_n;
}

// Whether an operand of the operator @p n has no type yet, or only the family
// of one.
template<NodeType node>
bool has_open_operand(tref n) {
	using tau = tree<node>;
	for (tref c : tau::get(n).children()) {
		const size_t type = tau::get(c).get_ba_type();
		if (!type || is_untyped<node>(type) || type_needs_param<node>(type))
			return true;
	}
	return false;
}

// Retypes an arithmetic operator (add/sub/..., shifts, nand/nor/xnor) from
// its children like update_ba_symbol, but only when the first child's
// type declares arith_ops. Otherwise: returns @p n unchanged when
// defaults are off (it may still be typed later), an inference_error
// when they are on.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_arith_symbol(tref n,
		const type_inference_options& options) {
	using tau = tree<node>;

	// We have one child at least and we know that the types of the
	// children have already been updated and they are consistent.
	// We only need to check that the type declares arith_ops.
	auto t = tau::get(n)[0].get_ba_type();
	if (pack_type_has_arith_ops<node>(t))
		return update_ba_symbol<node>(n);
	else if (!options.use_defaults) return n;
	// expected = a type declaring arith_ops (report as
	// untyped-expected slot per the error's rendering order: found first),
	// found = t.
	return inference_error{n, untyped_type_id<node>(), t};
}

// What a term or a comparison of a point type may not hold.
enum class point_misuse {
	end,       // a bare 0 or 1
	operation, // a Boolean operator (&, |, ', ^, fex, fall)
	order      // an order comparison of points that have no order
};

// Whether node type @p nt is an order comparison of terms.
template <NodeType node>
bool is_order_comparison_nt(size_t nt) {
	using tau = tree<node>;
	return nt == tau::bf_lt || nt == tau::bf_nlt || nt == tau::bf_lteq
		|| nt == tau::bf_nlteq || nt == tau::bf_gt || nt == tau::bf_ngt
		|| nt == tau::bf_gteq || nt == tau::bf_ngteq
		|| nt == tau::bf_interval;
}

// The first part of @p n that a point type, one that is no Boolean algebra
// (qlt, str), does not have, and what is wrong with it; nullopt when there is
// none. A bare 0 or 1 that the type reads as one of its points
// (pack_bare_end_point) is replaced in @p n by that point instead.
template<NodeType node>
std::optional<std::pair<tref, point_misuse>> point_type_misuse(tref& n) {
	using tau = tree<node>;
	std::optional<std::pair<tref, point_misuse>> bad;
	subtree_map<node, tref> points;
	auto visit = [&](tref x) {
		if (bad) return false;
		const auto& t = tau::get(x);
		const bool end = t.is(tau::bf_t) || t.is(tau::bf_f);
		// a Boolean-function quantifier is a join (fex) or a meet (fall)
		const bool fq = t.is(tau::bf_fex) || t.is(tau::bf_fall);
		if (is_order_comparison_nt<node>(t.value.nt)) {
			if (!pack_type_is_equality_only<node>(find_ba_type<node>(x)))
				return true;
			bad = std::pair{ x, point_misuse::order };
			return false;
		}
		if (!end && !fq && !t.is(tau::bf_and) && !t.is(tau::bf_or)
			&& !t.is(tau::bf_xor) && !t.is(tau::bf_neg)) return true;
		const size_t type = fq ? find_ba_type<node>(x) : t.get_ba_type();
		if (!type || !pack_type_is_non_aba_omcat<node>(type)) return true;
		if (end) {
			if (tref p = pack_bare_end_point<node>(type,
				t.is(tau::bf_t)))
			{
				points.emplace(x, p);
				return true;
			}
		}
		bad = std::pair{ x, end ? point_misuse::end
			: point_misuse::operation };
		return false;
	};
	pre_order<node>(n).visit(visit);
	if (!bad && !points.empty()) n = rewriter::replace<node>(n, points);
	return bad;
}

// What to write where two types of numbers of one algebra meet: a signed and an
// unsigned one (`x:int[4] < y:bv[4]`), the cast that says which number is
// meant; two widths (`x:bv[8] = y:bv[16]`), the cast to the wider. Empty for any
// other two types.
template <NodeType node>
std::string mixed_readings_hint(size_t a, size_t b) {
	const auto algebra = pack_owner_index<node>(a);
	if (!algebra || algebra != pack_owner_index<node>(b)) return {};
	auto width = [](size_t t) -> size_t {
		tref tt = ba_types<node>::type_tree_or_null(t);
		return tt ? pack_type_width<node>(t, tt).value_or(0) : 0;
	};
	auto with_width = [](size_t t, size_t w) {
		return pack_type_with_width<node>(t, static_cast<unsigned short>(
			std::min<size_t>(w, 0xffff))); };
	auto name_of = [](size_t t) {
		std::string name = ba_types<node>::name_or_invalid(t);
		if (!name.empty() && name.front() == ':') name.erase(0, 1);
		return name;
	};
	if (pack_ends_order<node>(a) == pack_ends_order<node>(b)) {
		const size_t wa = width(a), wb = width(b);
		if (!wa || !wb || wa == wb) return {};
		const size_t wide = wa > wb ? a : b, narrow = wide == a ? b : a;
		const auto widened = with_width(narrow, std::max(wa, wb));
		// two types of one family only: no whole number beside a fraction
		return !widened || *widened != wide ? std::string()
			: ". Two widths meet through a cast: `(" + name_of(wide)
				+ ")` before the narrower value keeps its number";
	}
	const size_t s = pack_ends_order<node>(a) ? b : a, u = s == a ? b : a;
	const size_t ws = width(s), wu = width(u);
	if (!ws || !wu) return {};
	const auto both = with_width(s, std::max(ws, wu + 1));
	if (!both) return {};
	const std::string name = name_of(*both);
	return ". A signed and an unsigned value meet through a cast: `(" + name
		+ ")` on both keeps the numbers";
}

// The bare `1`s of a tree typed before, at a type that refuses a bare `1`
// (all ones of int[n]), as the constants they stand for: every `1` of such a
// type that the inference of @p n then leaves is one the text writes.
template <NodeType node>
tref typed_tops_as_constants(tref n) {
	using tau = tree<node>;
	auto is_top = [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf_t) && t.get_ba_type() != 0
			&& !pack_bare_one_refusal<node>(t.get_ba_type()).empty();
	};
	if (!n || !tau::get(n).find_top(is_top)) return n;
	subtree_map<node, tref> changes;
	use_hooks_guard<node> hooks_off(false);
	for (tref x : tau::get(n).select_all(is_top)) {
		const size_t type = tau::get(x).get_ba_type();
		auto text = node::ba::one(get_ba_type_tree<node>(type));
		if (!text.has_value()) continue;
		auto c = tau::get_ba_constant_from_source(dict(text.value()), type);
		if (c.has_value() && c.value()) changes.emplace(x, c.value());
	}
	return changes.empty() ? n : rewriter::replace<node>(n, changes);
}

// The refusal of a bare `1` written at a type where it would not be the
// number one nor the greatest value (int[n]: all ones is -1), with the `1`;
// nullopt when @p n has none.
template <NodeType node>
std::optional<std::pair<tref, std::string>> bare_one_refused(tref n) {
	using tau = tree<node>;
	tref bad = tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf_t) && t.get_ba_type() != 0
			&& !pack_bare_one_refusal<node>(t.get_ba_type()).empty();
	});
	if (!bad) return std::nullopt;
	return std::pair{ bad, pack_bare_one_refusal<node>(
		tau::get(bad).get_ba_type()) };
}

// Whether the text of @p n writes a `1` without its type. In a tree typed
// before, a definition of the session or an entry of the history, each has one.
template <NodeType node>
bool writes_bare_one(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		const auto& t = tree<node>::get(x);
		// the type written with it, as in `1:bv[3]`, is its child
		return t.is(tree<node>::bf_t) && t.get_ba_type() == 0
			&& !t.has_child();
	}) != nullptr;
}

// The warnings for the bare `1`s of the typed tree @p n that stand where a
// number is meant at a type whose top is not the number one
// (pack_bare_one_note), one for each type: beside an operator, in an order, in
// a call, and in an equation with a term that is no Boolean combination. In
// `x | y = 1` and `x' = 1` it is the top of the algebra.
template <NodeType node>
std::vector<std::string> bare_one_notes(tref n) {
	using tau = tree<node>;
	auto one = [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf) && t.has_child() && t.child_is(tau::bf_t); };
	auto boolean = [](tref x) {
		const auto& t = tau::get(x);
		if (!t.is(tau::bf) || !t.has_child()) return false;
		switch (t.first_tree().value.nt) {
		case tau::bf_t: case tau::bf_f: case tau::bf_neg:
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_nand: case tau::bf_nor: case tau::bf_xnor:
			return true;
		default: return false;
		}
	};
	std::vector<std::string> notes;
	auto f = [&](tref x) {
		const auto& t = tau::get(x);
		// `1'` is 0, however it is meant
		if (t.is(tau::bf_neg)) return true;
		const trefs ch = t.get_children();
		for (size_t i = 0; i < ch.size(); ++i) {
			if (!one(ch[i])) continue;
			if ((t.is(tau::bf_eq) || t.is(tau::bf_neq)) && ch.size() == 2
				&& boolean(ch[1 - i])) continue;
			std::string note = pack_bare_one_note<node>(
				tau::get(ch[i]).get_ba_type());
			if (!note.empty() && std::ranges::find(notes, note)
				== notes.end()) notes.push_back(std::move(note));
		}
		return true;
	};
	pre_order<node>(n).search_unique(f);
	return notes;
}

// @p n with each constant that its type reads as a constant symbol, not a
// value (pack_constant_symbol: a qlt named point `{c}`), replaced by the
// uninterpreted constant it is (`<:c>` of its type): one constant per name,
// however it is written, whose value belongs to the model.
template<NodeType node>
tref constants_as_symbols(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> symbols;
	for (tref c : tau::get(n).select_all(is<node, tau::ba_constant>)) {
		const size_t type = tau::get(c).get_ba_type();
		if (!type) continue;
		if (auto name = pack_constant_symbol<node>(type, c))
			symbols.emplace(c, tau::get(
				tau::build_bf_uconst("", *name, type)).first());
	}
	if (symbols.empty()) return n;
	return rewriter::replace<node>(n, symbols);
}

// The refusal of point_type_misuse in the point type named @p type_name,
// whose values have no order when @p equality_only.
inline std::string point_type_misuse_message(const std::string& type_name,
	point_misuse what, bool equality_only)
{
	if (what == point_misuse::end)
		return "A bare 0 or 1 is not a value of the type " + type_name + ".";
	if (what == point_misuse::order)
		return "The values of the type " + type_name + " have no order: "
			"compare them with = and != only.";
	return "The type " + type_name + " is not a Boolean algebra: its "
		"values are points, and &, |, ', ^, fex and fall do not "
		"apply to them. Compare points with " + (equality_only
			? "= and !=." : "=, !=, <, <=, > and >=.");
}

// Hoists the reference's type onto its bf_ref wrapper: takes the first
// BA type found anywhere in the subtree (reference head or arguments),
// or, when the subtree carries none, the type @p types gives the
// reference itself, strips the type annotations from the inner ref, and
// rebuilds the bf_ref carrying that type.
template<NodeType node>
tref update_bf_ref(tref n, const subtree_map<node, size_t>& types) {
	using tau = tree<node>;

	auto type = find_ba_type<node>(n);
	auto new_n = untype<node>(tau::get(n).child(0)); //ref
	// A call without arguments, k(), has no subtree to carry its type:
	// only its scope knows it, from the definition or the other side of
	// its atom. Left untyped, it never matches the typed head of k.
	if (type == 0)
		if (auto it = types.find(canonize<node>(new_n)); it != types.end())
			type = it->second;
	return tau::get_typed(tau::bf_ref, new_n, type);
}

// Returns the type to assign to @p n: if @p n is already typed, the
// unification of its effective type with the scope's entry (nullopt on
// conflict); otherwise the scope's entry itself, or the default type
// when that entry is still untyped and defaults are enabled.
// Precondition: @p types contains @p canonized.
template<NodeType node>
result<size_t> get_inferred_type(tref n,	tref canonized,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	// TODO (LOW) I think this could be simplified
	result<size_t> r;
	if (has_ba_type<node>(n)) {
		// We check that the type is compatible
		auto current_type = get_effective_ba_type<node>(n);
		auto inferred_type = types.at(canonized);
		// a conflict has no value and no error, an invalid id an error
		return unify<node>(current_type, inferred_type);
	}
	return r.with_value(
		(types.at(canonized) == untyped_type_id<node>()) && options.use_defaults
		? options.default_type.value_or(default_type_id<node>())
		: types.at(canonized));
}

// Moves the error @p v holds, if it holds one, into @p error and returns
// true. The value alternative of a variant is its first.
template <typename error_t, typename value_t, typename... errors_t>
bool take_error(std::optional<error_t>& error,
		const std::variant<value_t, errors_t...>& v) {
	if (v.index() == 0) return false;
	std::visit([&error]<typename alt_t>(const alt_t& alt) {
		if constexpr (!std::is_same_v<alt_t, value_t>) error = alt;
	}, v);
	return true;
}

// Moves @p e, if set, into @p error and returns true.
template <typename error_t, typename e_t>
bool take_error(std::optional<error_t>& error, const std::optional<e_t>& e) {
	if (!e) return false;
	error = e.value();
	return true;
}

// Rebuilds @p n retyped to @p type, dropping any `typed` annotation
// children.
template<NodeType node>
tref update_tref(tref n, size_t type) {
	using tau = tree<node>;

	auto t = tau::get(n);
	auto retyped_val = t.value.ba_retype(type);
	trefs ch;
	for (auto c : t.get_children())
		if (!tau::get(c).is(tau::typed)) ch.push_back(c);
	return ch.empty()
		? tau::get(retyped_val)
		: tau::get(retyped_val, ch);
}

// Resolves the type the scope snapshot @p types gives @p n and records it
// in @p resolver: nullopt when @p types has no entry for @p n; otherwise
// the final type (get_inferred_type), which is the untyped id when the
// entry is still untyped and defaults are off. parse_error for an
// annotation naming a type the configured pack does not own (an untyped
// @p n is not checked); inference_error when the node's own type, or the
// resolver's, conflicts with the inferred one.
template<NodeType node>
std::variant<std::optional<size_t>, inference_error, parse_error>
resolve_scope_type(type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	using tau = tree<node>;

	tref canonized = canonize<node>(n);
	if (!types.contains(canonized)) return std::optional<size_t>{};
	if (has_ba_type<node>(n)) {
		size_t own_type = get_effective_ba_type<node>(n);
		if (!pack_owns_ba_type<node>(own_type))
			return parse_error{ .element = canonized,
				.type_id = own_type, .unknown_type = true };
	}
	auto type = get_inferred_type<node>(n, canonized, types, options);
	if (!type.has_value())
		return inference_error{n, types.at(canonized),
			tau::get(n).get_ba_type(), std::move(type).report()};
	if (auto assigned = resolver.assign(canonized, type.value());
			std::holds_alternative<inference_error>(assigned))
		return std::get<inference_error>(assigned);
	return std::optional<size_t>{type.value()};
}

// Retypes @p n from the scope snapshot @p types (resolve_scope_type,
// whose errors it returns); @p n untouched when the snapshot has no entry
// for it.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_tref(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	auto resolved = resolve_scope_type<node>(resolver, n, types, options);
	if (auto e = std::get_if<inference_error>(&resolved)) return *e;
	if (auto e = std::get_if<parse_error>(&resolved)) return *e;
	auto type = std::get<std::optional<size_t>>(resolved);
	return type ? update_tref<node>(n, type.value()) : n;
}

// bf_t/bf_f constants: plain update_tref retyping.
template<NodeType node>
inline std::variant<tref, inference_error, parse_error> update_bf_constant(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	return update_tref<node>(resolver, n, types, options);
}

// Variables: plain update_tref retyping.
template<NodeType node>
inline std::variant<tref, inference_error, parse_error> update_variable(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	return update_tref<node>(resolver, n, types, options);
}

// What is said of the text @p text of a constant that the type @p type does not
// read when it is a number and the type, tau or sbf, has none but 0 and 1; empty
// for any other.
template<NodeType node>
std::string number_of_no_number_type(const std::string& text, size_t type) {
	if (!is_plain_number(text)) return {};
	std::string name = ba_types<node>::name_or_invalid(type);
	if (name.starts_with(':')) name.erase(0, 1);
	if (name == "sbf") return "The number " + text + " is no constant of type "
		"sbf, whose only numbers are 0 and 1";
	if (name == "tau" && typed_text_now) {
		// `t > 3` for `[t > 3]`: t is a variable of the default type then
		const std::string live = scan_live_text(
			std::string(typed_text_now->text)).text;
		if (longest_regex_run(live) <= hint_regex_max_run)
			if (const std::string step = step_without_brackets(live);
				step.ends_with(" " + text + "]"))
					return "The step t is compared in square brackets, as in `"
						+ step + "`";
	}
	if (name == "tau") return "The number " + text + " is no constant of type "
		"tau, the type of a term for which none is written: write one, as in "
		+ text + ":" + (text.find('.') == text.npos
			? bv_type_for(text) : std::string("f32"));
	return {};
}

// Retypes a ba_constant from the scope snapshot (resolve_scope_type,
// whose errors it returns) and, if the constant is still unevaluated
// (data() == 0), parses its source text under the inferred type: a
// parse_error when it does not parse. @p n comes back unchanged, never
// nullptr, when the snapshot has no entry for it or the entry is still
// untyped: the caller stores the returned tref verbatim, and a null child
// in the rebuilt tree is dereferenced by any later traversal.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_ba_constant(
		type_scoped_resolver<node>& resolver, tref n,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	using tau = tree<node>;

	auto resolved = resolve_scope_type<node>(resolver, n, types, options);
	if (auto e = std::get_if<inference_error>(&resolved)) return *e;
	if (auto e = std::get_if<parse_error>(&resolved)) return *e;
	auto type = std::get<std::optional<size_t>>(resolved);
	if (!type || type.value() == untyped_type_id<node>()) return n;
	if (tau::get(n).data() == 0) {
		auto parsed = [&] {
			use_hooks_guard<node> hooks_on(true);
			return tau::get_ba_constant_from_source(
				tau::get(n).first_tree().get_string_id(),
				type.value());
		}();
		if (!parsed.has_value() || parsed.value() == nullptr)
			return parse_error{canonize<node>(n), type.value(),
				parse_detail(std::move(parsed)), false,
				number_of_no_number_type<node>(tau::get(n)
					.first_tree().get_string(), type.value())};
		n = parsed.value();
	}
	return update_tref<node>(n, type.value());
}

// The quotient @p n of two numbers, `1/2`, at a type whose values are the points
// of an order and that has no arithmetic (qlt): one constant of that type, the
// one of the text `{1/2}`. @p typed is @p n with its operands typed. nullptr for
// any other term, a division like every other.
template<NodeType node>
std::variant<tref, inference_error, parse_error> quotient_as_constant(tref n,
	tref typed)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::bf_div) || t.children_size() != 2) return tref{ nullptr };
	const size_t type = find_effective_ba_type<node>(typed);
	if (!type || is_untyped<node>(type)
		|| !pack_type_is_non_aba_omcat<node>(type)
		|| pack_type_has_arith_ops<node>(type)) return tref{ nullptr };
	auto number = [](tref operand) -> std::string {
		const auto& b = tau::get(operand);
		if (!b.is(tau::bf) || b.children_size() != 1) return {};
		const auto& c = b.first_tree();
		if (c.is(tau::bf_t)) return "1";
		if (c.is(tau::bf_f)) return "0";
		if (!c.is(tau::ba_constant) || c.data() != 0 || !c.has_child()
			|| !c.first_tree().is(tau::source)) return {};
		const std::string s = c.first_tree().get_string();
		return is_plain_number(s) ? s : std::string();
	};
	const std::string a = number(t.first()), b = number(t.second());
	if (a.empty() || b.empty()) return tref{ nullptr };
	const std::string text = a + "/" + b;
	auto parsed = [&] {
		use_hooks_guard<node> hooks_on(true);
		return tau::get_ba_constant_from_source(dict(text), type);
	}();
	if (!parsed.has_value() || parsed.value() == nullptr)
		return parse_error{ tau::get(tau::ba_constant,
			tau::get(tau::source, text)), type,
			parse_detail(std::move(parsed)) };
	return update_tref<node>(parsed.value(), type);
}

// True iff the scope snapshot knows @p n but its entry is still the
// untyped id -- i.e. the node is about to be typed by default.
template<NodeType node>
bool using_default_type(tref n, const subtree_map<node, size_t>& types) {
	tref canonized = canonize<node>(n);
	if (!types.contains(canonized)) return false;
	return types.at(canonized) == untyped_type_id<node>();
}

// Rewraps a fixpoint reference whose fallback makes it a function:
// retypes its constants, bf_t/bf_f and variables via update(), checks a
// plain-term fallback's annotated type against the reference's own type
// (TI-2 note below), wraps a ref-shaped fallback in the reference's
// typed bf > bf_ref, and rebuilds the ref as {sym, ref_args, fallback}.
// Errors from update() and fallback/reference type conflicts propagate.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_functional_fallback(
		type_scoped_resolver<node>& resolver, tref n,
		const type_inference_options& options) {
	using tau = tree<node>;
	using tt = tau::traverser;

	// First we update the ba_constant, the variables and bf_t/bf_f in the rr and
	// close the body scope
	auto updated = update<node>(resolver, n, { tau::ba_constant, tau::bf_t, tau::bf_f, tau::variable }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	auto sym = tt(std::get<tref>(updated)) | tau::sym | tt::ref;
	auto ref_args = tt(std::get<tref>(updated)) | tau::ref_args | tt::ref;
	auto fallback = tt(std::get<tref>(updated)) | tau::fp_fallback | tt::first | tt::ref;
	auto type = find_ba_type<node>(std::get<tref>(updated));
	// With use_defaults == false everything can legitimately stay
	// untyped here; handle it gracefully like update_functional_rr's
	// `if (is_untyped) return updated;` instead of aborting debug builds.
	if (is_untyped<node>(type)) return updated;
	// TI-2: a ref-shaped fallback gets wrapped in the reference's type
	// below, but a plain term fallback was never checked against it, so
	// `g(x) fallback x:sbf` with a bv[8] `g` sailed through inference --
	// even though the same annotation one position to the left, in the
	// definition body, is rejected. Unify the two and report a conflict.
	if (!is<node, tau::ref>(fallback)) {
		size_t fallback_type = get_effective_ba_type<node>(fallback);
		if (fallback_type && !is_untyped<node>(fallback_type)
			&& !is_untyped<node>(type)) {
			auto unified = unify<node>(fallback_type, type);
			if (!unified.has_value())
				return inference_error{ fallback, type,
					fallback_type, std::move(unified).report() };
		}
	}
	if (is<node, tau::ref>(fallback))
		fallback = tau::get_typed(tau::bf,
			tau::get_typed(tau::bf_ref, fallback, type), type);
	fallback = tau::get(tau::fp_fallback, fallback);
	// Wrap like update_functional_ref does: the call stands in a term
	// position, so it must come back as a bf > bf_ref chain for the
	// recurrence's bf rules (and the fixpoint calculation) to see it in
	// their own world -- a bare ref would keep its parser-given wff
	// wrapping and match nothing.
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
		tau::get(tau::ref, { sym, ref_args, fallback }), type), type);
}

// Predicate counterpart of update_functional_fallback: retypes the
// leaves via update(), wraps a ref-shaped fallback in an untyped
// wff > wff_ref, and rebuilds the ref as {sym, ref_args, fallback}.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_predicate_fallback(
		type_scoped_resolver<node>& resolver, tref n,
		const type_inference_options& options) {
	using tau = tree<node>;
	using tt = tau::traverser;

	// First we update the ba_constant, the variables and bf_t/bf_f in the rr and
	// close the body scope
	auto updated = update<node>(resolver, n, { tau::ba_constant, tau::bf_t, tau::bf_f, tau::variable }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	auto sym = tt(std::get<tref>(updated)) | tau::sym | tt::ref;
	auto ref_args = tt(std::get<tref>(updated)) | tau::ref_args | tt::ref;
	auto fallback = tt(std::get<tref>(updated)) | tau::fp_fallback | tt::first | tt::ref;
	if (is<node, tau::ref>(fallback))
		fallback = tau::get(tau::wff, tau::get(tau::wff_ref, fallback));
	fallback = tau::get(tau::fp_fallback, fallback);
	return tau::get(tau::ref, { sym, ref_args, fallback });
}

// Rewraps a rec_relation classified as functional: retypes its
// constants, bf_t/bf_f and variables via update(), strips head/body
// annotations and any parser-given wff_ref wrapper (see below), wraps
// ref-shaped sides in the relation's typed bf > bf_ref, records the
// head signature with that type in @p function_symbols, and rebuilds
// the rec_relation. Returns a parse_error when the body turns out to be a
// formula (a wff cannot define a function). A relation whose type is
// still untyped is wrapped untyped, as an untyped call is
// (update_functional_ref), and its signature is not recorded. The type is
// resolved through any alias first, and a typed relation records its callee.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_functional_rr(
		type_scoped_resolver<node>& resolver, tref n, auto& function_symbols,
		const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the ba_constant, the variables, bf_t/bf_f and the
	// calls (tau::ref, see update_bf_ref) in the rr and close the body scope
	auto updated = update<node>(resolver, n, { tau::ba_constant, tau::bf_t, tau::bf_f, tau::variable, tau::ref }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	// Finally, we get the new body and reference and create a new rr
	// assuming the type of the head
	tref head = untype<node>(tau::get(std::get<tref>(updated)).child(0));
	tref body = untype<node>(tau::get(std::get<tref>(updated)).child(1));
	// A relation reclassified as functional because its symbol is called
	// from a term position still carries the wff_ref the parser gave it,
	// and rewrapping that as-is yields a wff_ref holding a bf, which
	// matches nothing. Strip that wrapper so the rewrap below sees the bare
	// reference. A bf > bf_ref wrapper is stripped too and made again with
	// the type found now: a relation wrapped untyped and typed in a later
	// round must match its typed calls.
	auto unwrap_wff_ref = [](tref n) {
		if (!tau::get(n).is(tau::wff)) return n;
		tref ref = unwrap_to_ref<node>(n);
		return ref ? ref : n;
	};
	auto unwrap_bf_ref = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return n;
		tref ref = tau::get(t.first()).first();
		return is<node, tau::ref>(ref) ? ref : n;
	};
	head = unwrap_bf_ref(unwrap_wff_ref(head));
	body = unwrap_bf_ref(unwrap_wff_ref(body));
	// If the body is a formula and not a term, reject with a proper error:
	// a null tref returned here used to flow into the caller's transformed
	// map unchecked and crash the parent rebuild (update_default) on a null
	// child. The head's type is what classified this relation as functional,
	// so say exactly that.
	if (tau::get(body).is(tau::wff))
		return parse_error{ .element = body, .type_id = 0,
			.message = "a formula cannot define a function: the head of `"
				+ truncate_for_message(TAU_TO_STR(head)) + "` carries a "
				"type, so its body must be a term; remove the head type "
				"to define a predicate" };
	size_t type = find_ba_type<node>(std::get<tref>(updated));
	// The type written at a call without arguments, `b():sbf := c()`, is on
	// no node of the relation yet: it stands in the annotation of the head,
	// or in that of the body.
	if (is_untyped<node>(type))
		for (size_t i : { size_t{ 0 }, size_t{ 1 } })
			if (tref r = unwrap_to_ref<node>(tau::get(
					std::get<tref>(updated)).child(i)); r)
				if (const size_t written = get_effective_ba_type<node>(r);
					written && !is_untyped<node>(written)
					&& !type_needs_param<node>(written))
				{
					type = written;
					break;
				}
	// A function that is only an alias of another (`b() := c()`, or `c()
	// := 0` called only from such a body) has no type of its own: it takes
	// the type its symbol got from a call or from the definition that
	// calls it.
	if (is_untyped<node>(type))
		if (tref h = unwrap_to_ref<node>(head); h)
			if (auto it = function_symbols.find(
					get_function_signature<node>(h));
				it != function_symbols.end()
				&& !is_untyped<node>(it->second))
					type = it->second;
	// The body of an alias calls a function of the same type. A written
	// operator is no function that another definition calls too.
	if (tref callee = unwrap_to_ref<node>(body);
		callee && !is_untyped<node>(type)
		&& !second_order::is_step_call<node>(callee))
	{
		auto sig = get_function_signature<node>(callee);
		auto it = function_symbols.find(sig);
		if (it == function_symbols.end() || is_untyped<node>(it->second))
			function_symbols.insert_or_assign(sig, type);
	}
	tref new_head = is<node, tau::ref>(head)
				? tau::get_typed(tau::bf,
					tau::get_typed(tau::bf_ref, head, type),
					type)
				: head;
	tref new_body = is<node, tau::ref>(body)
				? tau::get_typed( tau::bf,
					tau::get_typed(tau::bf_ref, body, type),
					type)
				: body;

	// Add new function definition to available definitions
	if (!is_untyped<node>(type)) {
		auto sig = get_function_signature<node>(tau::trim2(new_head));
		function_symbols.insert_or_assign(sig, type);
	}
	return tau::get(tau::rec_relation, { new_head, new_body });
}

// Rewraps a rec_relation classified as a predicate: retypes its
// variables via update(), then wraps ref-shaped head and body in an
// untyped wff > wff_ref and rebuilds the rec_relation.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_predicate_rr(
		type_scoped_resolver<node>& resolver, tref n, const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the variables in the rr head and body and close
	// the rr scope
	auto updated = update<node>(resolver, n, { tau::variable }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	// Finally, we get the new body and reference and create a new rr
	// assuming boolean type
	auto head = tau::get(std::get<tref>(updated)).child(0);
	auto body = tau::get(std::get<tref>(updated)).child(1);
	auto new_head = is<node, tau::ref>(head)
				? tau::get(tau::wff, tau::get(tau::wff_ref, head))
				: head;
	auto new_body = is<node, tau::ref>(body)
				? tau::get(tau::wff, tau::get(tau::wff_ref, body))
				: body;
	return tau::get(tau::rec_relation, { new_head, new_body });
}

// Rewraps a standalone reference in term position: retypes its
// constants, bf_t/bf_f and variables via update(), then wraps the
// untyped ref in bf > bf_ref typed with whatever type the updated
// subtree carries (possibly none -- untyped is allowed here).
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_functional_ref(
		type_scoped_resolver<node>& resolver, tref n,
		const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the ba_constant, the variables and bf_t/bf_f in the ref
	auto updated = update<node>(resolver, n, { tau::ba_constant, tau::bf_t, tau::bf_f, tau::variable }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	// Finally, we wrap the new ref accordingly
	auto type = find_ba_type<node>(std::get<tref>(updated));
	// Now we allow untyped
	//DBG(assert(!is_untyped<node>(type)));
	auto new_n = untype<node>(std::get<tref>(updated));
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref, new_n, type), type);
}

// Rewraps a standalone predicate reference: retypes its variables via
// update(), then wraps it in wff > wff_ref unless @p parent is already
// a wff_ref providing that wrapper.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update_predicate_ref(
		type_scoped_resolver<node>& resolver, tref n, tref parent,
		const type_inference_options& options) {
	using tau = tree<node>;

	// First we update the variables in the ref
	auto updated = update<node>(resolver, n, { tau::variable }, options);
	if (!std::holds_alternative<tref>(updated)) return updated;
	// Finally, we wrap the new ref accordingly
	return is<node, tau::wff_ref>(parent)
		? std::get<tref>(updated)
		: tau::get(tau::wff, tau::get(tau::wff_ref, std::get<tref>(updated)));
}

// The parameter types of definitions by signature, one per position, 0
// where a position has none (off_head_params reads them from a head).
using definition_parameter_types =
	std::map<std::tuple<size_t, int_t, int_t>, std::vector<size_t>>;

// Records in @p known the parameter types @p types of the definition with
// signature @p sig. A position @p types gives a type replaces the one
// recorded; a position it leaves at 0 keeps it: a head as written may
// type fewer parameters than the same head after inference, or than
// another case of its family.
inline void merge_definition_parameters(definition_parameter_types& known,
	const std::tuple<size_t, int_t, int_t>& sig, std::vector<size_t> types)
{
	auto [it, inserted] = known.try_emplace(sig, types);
	if (inserted) return;
	if (it->second.size() != types.size()) {
		it->second = std::move(types);
		return;
	}
	for (size_t i = 0; i < types.size(); ++i)
		if (types[i]) it->second[i] = types[i];
}

// The parameter types @p known holds for the definition the call @p ref
// refers to, or nullptr. An offset-free call to an indexed family is that
// family's fixpoint call (the lookup of validate_rr_call_types).
template <NodeType node>
const std::vector<size_t>* find_definition_parameters(
	const definition_parameter_types& known, tref ref)
{
	auto sig = get_function_signature<node>(ref);
	if (auto it = known.find(sig); it != known.end()) return &it->second;
	if (std::get<1>(sig) != 0) return nullptr;
	for (const auto& [s, types] : known)
		if (std::get<0>(s) == std::get<0>(sig)
			&& std::get<2>(s) == std::get<2>(sig) && std::get<1>(s) > 0)
				return &types;
	return nullptr;
}

// Whether a parameter of the type @p type types an argument that has no type
// itself: not one that is untyped, tau or a family without its parameter.
template <NodeType node>
bool types_its_argument(size_t type) {
	return type && !is_untyped<node>(type) && !is_tau_type<node>(type)
		&& !type_needs_param<node>(type);
}

// Whether the argument @p arg of a call is made of constants whose text no type
// has read, `{2}` or `{2} + {1}`: one at least, and no variable, call, cast or
// constant with a type.
template <NodeType node>
bool is_untyped_constant_argument(tref arg) {
	using tau = tree<node>;
	bool holds_one = false;
	const tref other = tau::get(arg).find_top([&](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::variable) || t.is(tau::ref) || t.is(tau::capture)
			|| t.is(tau::bf_cast) || t.is(tau::application)) return true;
		const bool constant = t.is(tau::ba_constant);
		if (!constant && !t.is(tau::bf_t) && !t.is(tau::bf_f)) return false;
		if (constant) holds_one = true;
		const size_t own = get_effective_ba_type<node>(x);
		return (constant && t.data() != 0) || (own && !is_untyped<node>(own));
	});
	return !other && holds_one;
}

// The arguments of the predicate call @p call that take the type of their
// parameters, @p params, and that inference leaves alone until the call is typed
// (type_constant_arguments): typed on their own they would be of the default type.
template <NodeType node>
std::unordered_set<tref> constant_arguments(tref call,
	const std::vector<size_t>& params)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	std::unordered_set<tref> found;
	if (tref args = tt(call) | tau::ref_args | tt::ref; args) {
		const trefs ch = tau::get(args).get_children();
		for (size_t i = 0; i < ch.size() && i < params.size(); ++i)
			if (types_its_argument<node>(params[i])
				&& is_untyped_constant_argument<node>(ch[i]))
					found.insert(ch[i]);
	}
	return found;
}

// The predicate call @p ref, @p written as it is written, with each of its
// constant_arguments typed as the parameter at its position: f(2) is f(2:bv[8])
// where f takes a bv[8]. One text at two positions is one node and may take two
// types, so they are typed here, for the call, and not where they stand. At a
// position whose parameter has no type to give, such a text is of the default type.
template <NodeType node>
std::variant<tref, inference_error, parse_error> type_constant_arguments(
	type_scoped_resolver<node>& resolver, tref ref, tref written,
	const std::vector<size_t>& params, const type_inference_options& options)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	const auto left = constant_arguments<node>(written, params);
	if (left.empty()) return ref;
	tref args = tt(ref) | tau::ref_args | tt::ref;
	const trefs wa = tau::get(tt(written) | tau::ref_args | tt::ref)
		.get_children();
	if (!args) return ref;
	trefs ch = tau::get(args).get_children();
	if (ch.size() != wa.size()) return ref;
	for (size_t i = 0; i < ch.size(); ++i) {
		if (!left.contains(wa[i])) continue;
		const size_t type = i < params.size()
			&& types_its_argument<node>(params[i]) ? params[i]
			: options.default_type.value_or(default_type_id<node>());
		subtree_map<node, size_t> types;
		for (tref c : tau::get(wa[i]).select_all(is<node>({
			tau::ba_constant, tau::bf_t, tau::bf_f })))
				types.insert_or_assign(canonize<node>(c), type);
		// a scope of its own that holds the constants: the same text may
		// stand in another argument, of a parameter of another type
		resolver.open(types);
		auto typed = update<node>(resolver, wa[i], std::set<size_t>{
			tau::ba_constant, tau::bf_t, tau::bf_f }, types, options);
		(void) resolver.close();
		if (!std::holds_alternative<tref>(typed)) return typed;
		ch[i] = std::get<tref>(typed);
	}
	tref new_args = tau::get_raw(tau::get(args).value, ch.data(), ch.size());
	trefs rch = tau::get(ref).get_children();
	for (auto& c : rch) if (c == args) c = new_args;
	return tau::get_raw(tau::get(ref).value, rch.data(), rch.size());
}

// The predicate call @p ref with each argument written as a bare 0 or 1
// typed as the definition's parameter at its position (@p params). Such an
// argument holds nothing typed, so the scope of its own that inference
// opens for it (the ref_arg case) gives it no type but the default one,
// and a call whose argument types differ from its definition's can never
// match it (validate_rr_call_types refuses it). A 0 or 1 in an atom takes
// the atom's type and a function's argument takes the function's type
// (type_by_function_symbol); a predicate's argument takes its parameter's.
// Bareness is read from the call as written, @p written: by now the
// argument's own scope may have typed it by default, and the two zeros of
// `m(0, 0)` are one node that may take two types. A 0 or 1 with an
// annotation (`0:sbf`) is not bare: it keeps its type, and a disagreement
// stays the call check's to report, as `x:sbf = 1:bv[4]` is refused. The
// rebuilt argument wrapper is untyped, as a parsed one is. A parameter that
// is untyped, tau or a family without its parameter leaves the argument
// as it is.
template <NodeType node>
tref type_bare_call_arguments(tref ref, tref written,
	const std::vector<size_t>& params)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	tref args = tt(ref) | tau::ref_args | tt::ref;
	tref written_args = tt(written) | tau::ref_args | tt::ref;
	if (!args || !written_args) return ref;
	trefs ch = tau::get(args).get_children();
	const auto& wa = tau::get(written_args);
	if (wa.children_size() != ch.size()) return ref;
	bool changed = false;
	for (size_t i = 0; i < ch.size() && i < params.size(); ++i) {
		const size_t type = params[i];
		if (!types_its_argument<node>(type)) continue;
		// ref_arg > bf > bf_t | bf_f, none of them typed as written
		const auto& a = wa[i];
		if (a.children_size() != 1 || !a[0].is(tau::bf)
			|| a[0].children_size() != 1) continue;
		const auto& leaf = a[0][0];
		if (!leaf.is(tau::bf_t) && !leaf.is(tau::bf_f)) continue;
		if (size_t own = get_effective_ba_type<node>(leaf.get());
			own && !is_untyped<node>(own)) continue;
		if (size_t own = get_effective_ba_type<node>(a[0].get());
			own && !is_untyped<node>(own)) continue;
		tref typed_leaf = update_tref<node>(leaf.get(), type);
		tref typed_bf = update_tref<node>(
			tau::get_raw(a[0].value, &typed_leaf, 1), type);
		ch[i] = tau::get_raw(a.value.ba_retype(untyped_type_id<node>()),
			&typed_bf, 1);
		changed = true;
	}
	if (!changed) return ref;
	tref new_args = tau::get_raw(tau::get(args).value, ch.data(), ch.size());
	trefs rch = tau::get(ref).get_children();
	for (auto& c : rch) if (c == args) c = new_args;
	return tau::get_raw(tau::get(ref).value, rch.data(), rch.size());
}

// Generic bottom-up rebuild step: replaces each child of @p n with its
// recorded replacement from @p changes, records the rebuilt node under
// @p n when anything changed, and returns @p n's current replacement
// (or @p n itself).
template<NodeType node>
tref update_default(tref n, subtree_map<node, tref>& changes) {
	using tau = tree<node>;

	trefs ch;
	for (tref c : tau::get(n).children()) {
		if (auto it = changes.find(c); it != changes.end()) {
			DBG(assert(it->second != nullptr);)
			ch.push_back(it->second);
		}
		else ch.push_back(c);
	}

	if (auto new_n = tau::get_raw(tau::get(n).value, ch.data(), ch.size()); new_n != n)
		changes.insert_or_assign(n, new_n);
	return (changes.find(n) != changes.end()) ? changes[n] : n;
};

// Type variables, constants, and bf nodes in a bf_cast operand subtree
// purely from their explicit type annotations, without consulting the resolver.
// This avoids conflicts when the same numeric constant appears with different
// types inside and outside a bf_cast boundary. A parse_error for an
// annotated constant that does not parse under its own annotation.
template<NodeType node>
std::variant<tref, parse_error> type_annotated_operands(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> changes;
	std::optional<parse_error> failed;

	auto f = [&](tref x) -> bool {
		size_t nt = tau::get(x).get_type();
		tref new_x = update_default<node>(x, changes);
		if (new_x != x) changes.insert_or_assign(x, new_x);
		x = new_x;

		if (is_processed<node>(x)) return true;
		switch (nt) {
			case tau::variable:
			case tau::bf_t: case tau::bf_f: {
				// A bare family (`x:bv`) is not a resolved type; leave it
				// for the later pass that may complete it from the cast.
				if (size_t type = get_effective_ba_type<node>(x);
						type && !type_needs_param<node>(type)) {
					if (auto typed = update_tref<node>(x, type); typed != x)
						changes.insert_or_assign(x, typed);
				}
				break;
			}
			case tau::ba_constant: {
				// A literal cannot be sized until its parameter is known;
				// leave it for the later pass that reads the resolver.
				if (size_t type = get_effective_ba_type<node>(x);
						type && !type_needs_param<node>(type)) {
					tref typed = x;
					if (tau::get(typed).data() == 0) {
						auto parsed = tau::get_ba_constant_from_source(
							tau::get(typed).first_tree().get_string_id(), type);
						if (!parsed.has_value() || parsed.value() == nullptr) {
							failed = parse_error{ canonize<node>(x), type,
								parse_detail(std::move(parsed)) };
							return false;
						}
						typed = parsed.value();
					}
					if (typed)
						if (auto retyped = update_tref<node>(typed, type); retyped != x)
							changes.insert_or_assign(x, retyped);
				}
				break;
			}
			default:
				if (tau::is_term_nt(nt))
					if (auto upd = update_ba_symbol<node>(x); upd != x)
						changes.insert_or_assign(x, upd);
				break;
		}
		return true;
	};

	post_order<node>(n).search(f);
	if (failed) return failed.value();
	return changes.contains(n) ? changes[n] : n;
}

// The retyping pass infer_ba_types runs when a scope's type information
// is complete (from on_leave, just before the scope closes). Post-order
// walk of @p r that rewrites the tree bottom up against a snapshot of
// resolver.current_types() taken once at entry:
// - leaves whose node kind is listed in @p types_to_update (variable,
//   ba_constant, bf_t/bf_f) are retyped from the snapshot, and every
//   assignment is echoed back into @p resolver so the still-open scopes
//   stay in sync with the rewritten tree;
// - bf operators always absorb their children's replacements and, when
//   selected (their own kind, or tau::typeable_symbol as a wildcard, is
//   listed), take their type from a child (update_ba_symbol; the
//   arithmetic operators require arith_ops via update_arith_symbol);
// - bf_ref wrappers, when listed, hoist the subtree type onto
//   themselves (update_bf_ref);
// - every other node just absorbs child replacements (update_default);
//   kinds without a case of their own are ignored even if listed.
// Leaves already typed by a previous infer_ba_types run are skipped.
// A quantifier nested in @p r that binds a name of the snapshot is walked
// on its own, with a snapshot without that name: its occurrences of the
// name belong to its own scope, which retyped them when it closed or left
// them for the defaults. Walked with the rest, they would take the
// snapshot's type, as leaves or, the subtree being shared, through the
// replacement of an outer occurrence. The quantifier over the name of an
// operator's value has no scope of its own and is walked with the rest.
// A separate type_environment stack tracks the nearest enclosing atomic
// formula / rec_relation / ref only to keep the "default typing" log
// message small. Returns the rewritten root (or @p r unchanged), or the
// first inference_error / parse_error met.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r,
		const std::set<size_t>& to_be_updated,
		const subtree_map<node, size_t>& types,
		const type_inference_options& options) {
	using tau = tree<node>;

	subtree_map<node, tref> changes;

	std::optional<std::variant<inference_error, parse_error>> error = std::nullopt;
	std::vector type_environment = {r};

	// The snapshot without the names @p q binds, when it binds one.
	auto without_bound_names = [&](tref q)
		-> std::optional<subtree_map<node, size_t>>
	{
		const auto& t = tau::get(q);
		if (q == r || !(t.is(tau::wff_all) || t.is(tau::wff_ex)))
			return std::nullopt;
		// the name of an operator's value lives in the scope around its
		// quantifier (see on_enter): nothing else types it
		if (second_order::names_value<node>(t.child(0)))
			return std::nullopt;
		std::optional<subtree_map<node, size_t>> inner;
		for (tref v : tau::get(t.child(0)).select_all(is<node, tau::variable>)) {
			tref key = canonize<node>(v);
			if (!types.contains(key)) continue;
			if (!inner) inner = types;
			inner->erase(key);
		}
		return inner;
	};

	// Records the retyped leaf @p updated holds as the replacement of @p n,
	// or the error it holds.
	auto take_leaf = [&](tref n,
			const std::variant<tref, inference_error, parse_error>& updated) {
		if (take_error(error, updated)) return;
		tref u = std::get<tref>(updated);
		if (u != n) changes.insert_or_assign(n, u);
		if (options.use_defaults && using_default_type<node>(n, types))
			default_typing_message<node>(u, type_environment.back());
	};

	auto f = [&](tref n) -> bool {
		auto t = tau::get(n);

		if (is_atomic_fm<node>(n)) type_environment.pop_back();
		else if (t.is(tau::rec_relation)) type_environment.pop_back();
		else if (t.is(tau::ref)) type_environment.pop_back();
		// Do not pop the bf environment

		size_t nt = t.get_type();

		// return error if present
		if (error.has_value()) return false;

		switch (nt) {
			case tau::variable: {
				// Skip variables already typed by a previous infer_ba_types call.
				if (is_processed<node>(n)) break;
				if (!to_be_updated.contains(nt)) break;
				take_leaf(n, update_variable<node>(resolver, n, types, options));
				break;
			}
			case tau::ba_constant: {
				if (is_processed<node>(n)) break;
				if (!to_be_updated.contains(nt)) break;
				take_leaf(n, update_ba_constant<node>(resolver, n, types, options));
				break;
			}
			case tau::bf_t: case tau::bf_f: {
				if (is_processed<node>(n)) break;
				if (!to_be_updated.contains(nt)) break;
				take_leaf(n, update_bf_constant<node>(resolver, n, types, options));
				break;
			}
			case tau::bf:
			case tau::bf_interval: case tau::bf_eq: case tau::bf_neq:
			case tau::bf_lteq: case tau::bf_nlteq: case tau::bf_gt:
			case tau::bf_ngt: case tau::bf_gteq: case tau::bf_ngteq:
			case tau::bf_lt: case tau::bf_nlt: case tau::bf_float_test:
			case tau::bf_or:
			case tau::bf_xor: case tau::bf_and: case tau::bf_neg: {
				// all types allowed; no is_processed check — always propagate child changes
				auto nn = update_default<node>(n, changes);
				if(!to_be_updated.contains(nt) && !to_be_updated.contains(tau::typeable_symbol)) {
					if (nn != n) changes.insert_or_assign(n, nn);
				} else if (auto updated = update_ba_symbol<node>(nn); updated != n)
					changes.insert_or_assign(n, updated);
				break;
			}
			case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
			case tau::bf_div: case tau::bf_mod: case tau::bf_shr:
			case tau::bf_shl: case tau::bf_xnor: case tau::bf_nand:
			case tau::bf_nor: case tau::bf_min: case tau::bf_max:
			case tau::bf_float_op: {
				auto nn = update_default<node>(n, changes);
				auto quotient = quotient_as_constant<node>(n, nn);
				if (take_error(error, quotient)) break;
				if (tref c = std::get<tref>(quotient)) {
					changes.insert_or_assign(n, c);
					break;
				}
				// A floating-point operation of a tree typed before has its
				// type, the bits of its value: a conversion's is not that
				// of its operand.
				if (nt == tau::bf_float_op && float_core::call::unpack(
					tau::get(n).value.data).is_typed())
				{
					if (nn != n) changes.insert_or_assign(n, nn);
					break;
				}
				// requires a type that declares arith_ops
				if(!to_be_updated.contains(nt) && !to_be_updated.contains(tau::typeable_symbol)) {
					if (nn != n) changes.insert_or_assign(n, nn);
				} else if (options.off_state && nt != tau::bf_nand
					&& nt != tau::bf_nor && nt != tau::bf_xnor
					&& nt != tau::bf_float_op
					// min and max may stand in a function, whose terms have
					// one type. Of the type of its left operand while the
					// other has none, the operator would pass as typed, and
					// the other operand would stay without a type.
					&& ((nt != tau::bf_min && nt != tau::bf_max)
						|| has_open_operand<node>(nn)))
				{
					// Under `overflow off` only the width rule types an
					// arithmetic operator (off_typer): a typed one keeps
					// its type, an untyped one is left for a later round,
					// and is an error once nothing can type it.
					if (tau::get(nn).get_ba_type() != 0) {
						if (nn != n) changes.insert_or_assign(n, nn);
					} else if (options.use_defaults) {
						error = inference_error{ n, untyped_type_id<node>(),
							untyped_type_id<node>() };
					} else if (nn != n) changes.insert_or_assign(n, nn);
				} else {
					auto updated = update_arith_symbol<node>(nn, options);
					if (take_error(error, updated)) break;
					if (n != std::get<tref>(updated))
						changes.insert_or_assign(n, std::get<tref>(updated));
				}

				break;
			}
			case tau::bf_fall: case tau::bf_fex: {
				// A functional quantifier denotes a value of its body's
				// type (its variable's, while the body has none). Left
				// untyped, it could not be the left operand of
				// arithmetic, which takes its type from that operand.
				auto nn = update_default<node>(n, changes);
				if (!to_be_updated.contains(nt)
					&& !to_be_updated.contains(tau::typeable_symbol))
				{
					if (nn != n) changes.insert_or_assign(n, nn);
					break;
				}
				const auto& q = tau::get(nn);
				size_t type = tau::get(q.second()).get_ba_type();
				if (!type) type = tau::get(q.first()).get_ba_type();
				auto chs = q.get_children();
				tref updated = tau::get_raw(q.value.ba_retype(type),
					chs.data(), chs.size());
				if (updated != n) changes.insert_or_assign(n, updated);
				break;
			}
			case tau::bf_ref: {
				auto nn = update_default<node>(n, changes);
				// An atom's scope lists its references (tau::ref): it
				// is the only scope that knows the type of a call
				// without arguments.
				if (!to_be_updated.contains(nt)
					&& !to_be_updated.contains(tau::ref)) break;
				// TODO (HIGH) check if we need to pass options
				if (auto updated = update_bf_ref<node>(nn, types); updated != n)
					changes.insert_or_assign(n, updated);
				break;
			}
			default: {
				if (auto updated = update_default<node>(n, changes); updated != n) {
					changes.insert_or_assign(n, updated);
				}
			}
		}

		return !error;
	};

	// Solution to not printing the entire tau command tree for default typing
	auto update_type_env = [&](tref n) {
		if (error) return false;
		if (auto inner = without_bound_names(n); inner) {
			auto updated = update<node>(resolver, n, to_be_updated,
				inner.value(), options);
			if (take_error(error, updated)) return false;
			if (tref u = std::get<tref>(updated); u != n)
				changes.insert_or_assign(n, u);
			return false;
		}
		const tau& n_t = tau::get(n);
		if (is_atomic_fm<node>(n)) type_environment.push_back(n);
		else if (n_t.is(tau::rec_relation)) type_environment.push_back(n);
		else if (n_t.is(tau::ref)) type_environment.push_back(n);
		// A single bf needs no push of its own: the environment is seeded
		// with {r} and pushes/pops are balanced, so it is never empty.
		return true;
	};
	post_order<node>(r).search(f, update_type_env);
	if (error) {
		auto error_value = error.value();
		if (std::holds_alternative<inference_error>(error_value))
			return std::get<inference_error>(error_value);
		if (std::holds_alternative<parse_error>(error_value))
			return std::get<parse_error>(error_value);
	}
	bool root_changed = changes.find(r) != changes.end();
	return root_changed ? changes[r] : r;
}

// update() against the snapshot of @p resolver's current scope.
template<NodeType node>
std::variant<tref, inference_error, parse_error> update(
		type_scoped_resolver<node>& resolver, tref r,
		std::initializer_list<size_t> types_to_update,
		const type_inference_options& options) {
	return update<node>(resolver, r,
		std::set<size_t>(types_to_update.begin(), types_to_update.end()),
		resolver.current_types(), options);
}

// Reconciles a scope's merged type with previously recorded function
// definitions. @p type_map maps each canonized reference in the scope
// to its type id (the tau::ref slice of a typeables map). If @p type is
// still untyped, the first reference whose signature has a genuinely
// typed entry in @p available_function_symbols gets that type assigned
// through @p resolver (signature-only entries recorded merely to classify a
// symbol as functional are skipped). The resulting type, assigned or
// already concrete, must then unify with every referenced definition's
// recorded type (TI-1 note below); on success the untyped id is returned --
// callers only test for inference_error.
template <NodeType node>
std::variant<size_t, inference_error> type_by_function_symbol(
		type_scoped_resolver<node>& resolver,
		std::map<std::tuple<size_t, int_t, int_t>, size_t>& available_function_symbols,
		size_t type, const auto& type_map) {
	// If the merged type is untyped, we try to update the type
	// information by considering previously defined function definitions
	// contained in available_function_symbols
	if (type == untyped_type_id<node>()) {
		bool assigned = false;
		for (auto [func, _] : type_map) {
			if (auto it = available_function_symbols.find(get_function_signature<node>(func));
					it != available_function_symbols.end()) {
				// A signature recorded only to mark the symbol as a
				// function carries no type; assigning it would
				// pin the scope to untyped.
				if (is_untyped<node>(it->second)) continue;
				// The first typed definition gives the scope its type;
				// the TI-1 check below then compares every other
				// referenced definition against it, so the outcome does
				// not depend on the order of the references.
				auto res = resolver.assign(func, it->second);
				if (std::holds_alternative<inference_error>(res))
					return res;
				type = std::get<size_t>(res);
				assigned = true;
				break;
			}
		}
		if (!assigned) return untyped_type_id<node>();
	}
	// TI-1: when the scope already has a type, this used to return
	// immediately and never look at what the callee was declared as, so
	// `f(x:bv[8]) := x. g(y:sbf) := f(y).` passed -- a reference handing a
	// bv[8] function an sbf. A definition carries ONE type across its head,
	// body and parameters (update_functional_rr unifies its arguments with
	// the header type), so a call site whose own type disagrees with the
	// callee's recorded type is inconsistent with that same model.
	for (auto [func, _] : type_map) {
		auto it = available_function_symbols.find(
			get_function_signature<node>(func));
		if (it == available_function_symbols.end()
			|| is_untyped<node>(it->second)) continue;
		auto unified = unify<node>(type, it->second);
		if (unified.has_value()) continue;
		return inference_error{ func, it->second, type,
			std::move(unified).report() };
	}
	return untyped_type_id<node>();
}

// The type `F[n]` of the pack that @p name, F with the digits n right behind
// it, was probably meant for (`bv8`), or "".
template <NodeType node>
std::string sized_type_name(const std::string& name) {
	const size_t d = name.find_last_not_of("0123456789") + 1;
	if (d == 0 || d == name.size() || name.size() - d > 5) return {};
	const unsigned long n = std::stoul(name.substr(d));
	if (n == 0 || n > 65535) return {};
	const std::string family = name.substr(0, d);
	const tref type = pack_type_tree<node>(family,
		static_cast<unsigned short>(n));
	if (!type) return {};
	std::string s = tree<node>::get(type).to_str();
	if (s.starts_with(":")) s.erase(0, 1);
	return s == family + "[" + std::to_string(n) + "]" ? s : std::string();
}

// Reports @p error into @p diagnostics when given, at ERROR level otherwise:
// parse_error as an unparsable constant (or an annotation naming a type the
// pack does not own), with the BA parser's own report; scope_error as an
// improperly closed scope, incomplete_type_error as a family with no
// parameter, inference_error as an expected/found mismatch that also names
// the element that gave the expected type, when one did.
template <NodeType node>
void inference_error_message(
		const std::variant<inference_error, parse_error, incomplete_type_error,
		typename type_scoped_resolver<node>::scope_error, width_error>& error,
		report* diagnostics = nullptr) {
	using tau = tree<node>;
	using scope_error = typename type_scoped_resolver<node>::scope_error;

	// The name of a type id, or INVALID with the report of name() kept.
	auto type_name_of = [&](size_t type_id) -> std::string {
		auto nm = ba_types<node>::name(type_id);
		if (nm.has_value()) return nm.value();
		if (diagnostics) diagnostics->append(nm.report());
		else LOG_ERROR << nm.report();
		return "INVALID";
	};
	auto element_of = [](tref element) {
		const std::string part = second_order::operator_part<node>(element);
		return part.empty() ? truncate_for_message(TAU_TO_STR(element)) : part;
	};
	// The annotation of @p element names the type @p type_name, which is none.
	auto unknown_type_message = [](const std::string& element,
		std::string type_name)
	{
		if (type_name.starts_with(":")) type_name.erase(0, 1);
		// `progs` named the braces around a term of type tau, which are
		// no longer part of the language: say what to write instead
		const std::string removed_hint = type_name == "progs"
			? ". " + std::string(tau_term_in_braces_hint) : std::string();
		const std::string none = element + ": the type " + type_name
			+ " is not one of " + std::string(node::ba::types_joined());
		// `bv8` for `bv[8]`, and `all x: x = 0`, whose `:` is no type
		if (const std::string meant = sized_type_name<node>(type_name);
			!meant.empty()) return none + "; did you mean " + meant + "?";
		if (const std::string near_by = near_type(type_name,
			node::ba::type_names()); !near_by.empty())
				return none + "; did you mean " + near_by + "?";
		if (const std::string note = foreign_type_note(type_name);
			!note.empty()) return none + note;
		if (typed_text_now) if (const std::string note
			= quantifier_colon_note(scan_live_text(std::string(
				typed_text_now->text)).text, typed_text_now->text.size(),
				[&type_name](std::string_view n) {
					return n != type_name; }); !note.empty())
						return none + "; " + note;
		// an unknown name is most often a type of the user's own that
		// is declared after its use, or in the same command
		return none
			+ ", and no type declaration names it: declare it "
			"first, in a command of its own (type " + type_name
			+ " = ...)" + removed_hint;
	};
	auto emit = [&](code c, const std::string& msg) {
		if (diagnostics) diagnostics->error(c, msg);
		else LOG_ERROR << msg << "\n";
	};

	if (auto we = std::get_if<width_error>(&error)) {
		emit(code::type_error, we->message);
	} else if (std::holds_alternative<parse_error>(error)
		&& !std::get<parse_error>(error).message.empty())
	{
		emit(code::type_error, std::get<parse_error>(error).message);
	} else if (std::holds_alternative<parse_error>(error)) {
		auto parse_err = std::get<parse_error>(error);
		// The element is still untyped here, which its printed suffix says
		// and the written type does not.
		std::string element = TAU_TO_STR(parse_err.element);
		if (const std::string_view sfx = ":untyped"; element.size() > sfx.size()
			&& element.ends_with(sfx))
			element.resize(element.size() - sfx.size());
		auto nm = ba_types<node>::name(parse_err.type_id);
		if (!nm.has_value() && diagnostics) diagnostics->append(nm.report());
		std::string type_name = nm.has_value() ? nm.value() : std::string();
		if (!type_name.empty() && type_name.front() == ':')
			type_name.erase(0, 1);
		// what a constant of the type is, and, where digits met the type of
		// specifications, which no digits are a constant of, how a type is
		// written
		std::string form;
		if (!parse_err.unknown_type && !type_name.empty())
			if (auto tree = ba_types<node>::type_tree(parse_err.type_id);
				tree.has_value())
		{
			form = pack_constant_form<node>(tree.value());
			if (!form.empty()) form = ", which is " + form;
			if (is_tau_type<node>(parse_err.type_id)
				&& element.find_first_not_of("{} 0123456789")
					== std::string::npos)
			{
				// `{ 300 }`: the digits alone
				std::string digits;
				for (char c : element) if (std::isdigit(
					static_cast<unsigned char>(c))) digits += c;
				form += "; a constant of another type is written with "
					"its type, as in " + element + ":"
					+ bv_type_for(digits);
			}
		}
		const std::string msg = parse_err.unknown_type
			? unknown_type_message(element, type_name)
			: type_name.empty()
			? "Unable to parse " + element + ": its type is not one of "
				+ std::string(node::ba::types_joined())
			: "Unable to parse " + element + " as a constant of type "
				+ type_name + form;
		// A semantic operator as the operand of a formula operator in a
		// constant, as in `{ a && -(b) }`: the grammar takes `-`, `&&&`
		// and `|||` only at the top of a specification or of a constant's
		// body, never below another operator, and the parser gives up at
		// it.
		// Scanned by hand: a regex would recurse once per blank.
		// (said once, at the tau constant: a set around it fails with it)
		const auto holds_nested_semantic = [](const std::string& e) {
			if (e.find("&&&") != std::string::npos
				|| e.find("|||") != std::string::npos) return true;
			auto blank = [](char c) {
				return std::isspace(static_cast<unsigned char>(c)); };
			for (size_t i = e.find('-'); i != std::string::npos;
				i = e.find('-', i + 1))
			{
				size_t a = i;
				while (a > 0 && blank(e[a - 1])) --a;
				if (a < 2) continue;
				const std::string before = e.substr(a - 2, 2);
				if (before != "&&" && before != "||" && before != "^^"
					&& before != "->" && before != "<-") continue;
				size_t z = i + 1;
				while (z < e.size() && blank(e[z])) ++z;
				if (z < e.size() && !std::isdigit(
					static_cast<unsigned char>(e[z]))) return true;
			}
			return false;
		};
		const bool nested_semantic = type_name == "tau"
			&& holds_nested_semantic(element);
		if (diagnostics) {
			diagnostics->error(code::parse_error, msg);
			if (parse_err.detail) diagnostics->append(*parse_err.detail);
			if (nested_semantic) diagnostics->error(code::parse_error,
				"the semantic operators -, &&& and ||| are allowed only "
				"at the top level of a specification or of a constant's "
				"body, not under another operator");
		} else {
			LOG_ERROR << msg << "\n";
			if (parse_err.detail && parse_err.detail->has_error())
				LOG_ERROR << *parse_err.detail;
		}
	} else if (std::holds_alternative<scope_error>(error)) {
		auto scope_err = std::get<scope_error>(error);
		emit(code::type_error, "Improper closed scope in "
			+ element_of(scope_err.element) + ".");
	} else if (std::holds_alternative<incomplete_type_error>(error)) {
		auto incomplete_err = std::get<incomplete_type_error>(error);
		// a parameter the family does not take reads as none: say which
		auto type_tree = ba_types<node>::type_tree(incomplete_err.type_id);
		if (!type_tree.has_value() && diagnostics)
			diagnostics->append(type_tree.report());
		const bool has_param = type_tree.has_value() && type_tree.value()
			&& tau::get(type_tree.value()).find_top(is<node, tau::subtype>);
		const std::string family = type_name_of(incomplete_err.type_id);
		const std::string sized = sized_type_name<node>(
			family.substr(family.starts_with(":")) + "8");
		emit(code::type_error, "Incomplete type " + family
			+ " in " + element_of(incomplete_err.element)
			+ (has_param ? ". The parameter is not one the type takes."
				: ". The type needs a parameter"
					+ (sized.empty() ? "." : ", as in " + sized + ".")));
	} else {
		DBG(assert(std::holds_alternative<inference_error>(error));)
		auto inference_err = std::get<inference_error>(error);
		const std::string expected = type_name_of(inference_err.expected);
		const std::string found = type_name_of(inference_err.found);
		// a name that is no type agrees with nothing: that is the error,
		// and not the type it met
		auto unknown = [](size_t type) {
			return type && !is_untyped<node>(type)
				&& !pack_owns_ba_type<node>(type); };
		if (unknown(inference_err.found)) return emit(code::type_error,
			unknown_type_message(element_of(inference_err.element), found));
		if (inference_err.other && unknown(inference_err.expected))
			return emit(code::type_error, unknown_type_message(
				element_of(inference_err.other), expected));
		// the element that gave the expected type, when one did
		const std::string source = inference_err.other
			? " (" + element_of(inference_err.other) + " has "
				+ expected + ")"
			: std::string();
		emit(code::type_error, "Incompatible type information in "
			+ element_of(inference_err.element)
			+ ", expected " + expected + ", found " + found + source
			// without another element one name has two types, and no cast
			// helps
			+ (inference_err.other ? mixed_readings_hint<node>(
				inference_err.expected, inference_err.found)
				: std::string()));
		if (diagnostics) diagnostics->append(std::move(inference_err.detail));
		else if (inference_err.detail.has_error())
			LOG_ERROR << inference_err.detail;
	}
}

// The typeables an atom or a top level term scope holds. An outermost
// bf_cast is one of them through its own target type (the query is tested
// before the stop, so the cast node is collected and nothing below it).
template <NodeType node>
std::variant<typeables_type_id_map<node>, inference_error> get_scope_typeables(tref n) {
	using tau = tree<node>;
	return get_typeable_type_ids_by_type<node>(n,
		is<node>({tau::ref, tau::variable, tau::ba_constant,
			tau::bf_t, tau::bf_f, tau::bf_cast}),
		is<node>({tau::offset, tau::bf_cast}));
}

// Opens the scope of the function definition, or of the functional call
// with a fallback, @p n: its arguments @p arguments_map unified with
// @p header_type, then one scope holding every typeable of @p n outside its
// casts under that type, merged and typed by the definitions of the functions it calls. A
// call whose signature is @p own_signature, the definition's own head,
// does not take part in that last step. The caller closes the scope.
template <NodeType node>
std::optional<inference_error> open_function_scope(
		type_scoped_resolver<node>& resolver, tref n,
		const typeables_type_id_map<node>& arguments_map, size_t header_type,
		std::map<std::tuple<size_t, int_t, int_t>, size_t>& available_function_symbols,
		std::optional<std::tuple<size_t, int_t, int_t>> own_signature = std::nullopt) {
	using tau = tree<node>;

	auto unified = unify<node>(arguments_map, header_type);
	if (auto e = std::get_if<inference_error>(&unified)) return *e;
	// We gather all the data about the body typeables. A cast is one of them
	// by the type it gives; what it stands over is typed on its own, as in
	// every other scope.
	auto rec_type_ids = get_scope_typeables<node>(n);
	if (auto e = std::get_if<inference_error>(&rec_type_ids)) return *e;
	auto& rec_type_ids_map = std::get<typeables_type_id_map<node>>(rec_type_ids);
	// We create a new scope with all the inferable typeables
	// taking into account that they should have the same type.
	if (auto opened = open_same_type<node>(resolver, rec_type_ids_map,
			std::get<size_t>(unified)); std::holds_alternative<inference_error>(opened))
		return std::get<inference_error>(opened);
	// We merge all the header and the body typeables together.
	auto merged_type = merge<node>(resolver, rec_type_ids_map);
	if (auto e = std::get_if<inference_error>(&merged_type)) return *e;
	if (own_signature)
		std::erase_if(rec_type_ids_map[tau::ref], [&](const auto& el) {
			return get_function_signature<node>(el.first) == *own_signature;
		});
	// Take type definition due to function symbols into account
	if (auto typed = type_by_function_symbol(resolver, available_function_symbols,
			std::get<size_t>(merged_type), rec_type_ids_map[tau::ref]);
			std::holds_alternative<inference_error>(typed))
		return std::get<inference_error>(typed);
	return std::nullopt;
}

// The message for arithmetic over the type named @p type, which has none.
template <NodeType node>
std::string no_arithmetic_message(const std::string& type) {
	return "The type " + type + " has no arithmetic operations"
		+ number_type_note(node::ba::type_names());
}

// The numeric readings of int and float, including a family without a width.
template <NodeType node>
bool has_signed_reading(size_t type) {
	return type && !is_untyped<node>(type) && !pack_ends_order<node>(type);
}

// Why @p amount, a count of a shift that is negative or signed, is refused.
template <NodeType node>
std::string signed_amount_message(tref amount) {
	const auto& a = tree<node>::get(amount);
	const bool number = a.has_child() && (a[0].is(tree<node>::ba_constant)
		|| a[0].is(tree<node>::bf_t) || a[0].is(tree<node>::bf_f));
	return "a shift count is a written number or an unsigned value, and `"
		+ truncate_for_message(TAU_TO_STR(amount)) + "` is neither: "
		+ (number ? "write the number without a type, as in `x >> {2}`"
			: "cast it, as in `x >> (bv[n]) k`");
}

} // namespace idni::tau_lang

#include "ba_types_inference_off.tmpl.h"

namespace idni::tau_lang {

// Infers the types of variables and constants in the tree n. It assumes that
// the types of the scoped variables are known when closing the scope.
// If a variable or constant remains unassigned, it is assigned the default
// type when options.use_defaults holds.
// We assume that the types of the constants could also be propagated across
// scopes (in the future we will restrict it to equations)
// If conflicting type information is found, the function returns nullptr.

// | Element  | Found in          | On enter     | On leave     | Case
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | bf       | nf_cmd_arg        | bf           | bf           | top level
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | bf       | bf_cmd_arg        | bf           | bf           | top level
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | bf       | rec_relation      | bf           | bf           | top level
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | bf       | ref_arg           | ref_arg      | ref_arg      | top level
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | bf       | bf_eq             | bf_eq        | bf_eq        | skip (treated at the bf_eq level)
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | wff      | nf_cmd_arg        | default      | default      |
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | wff      | wff_cmd_arg       | default      | default      |
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | wff      | rec_relation      | default      | default      |
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | ref	  | nf_cmd_arg        | ref	         | ref          | (fallback or continue)
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | ref      | rec_relation      | rec_relation | rec_relation |
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | ref      | bf_ref 			  | bf_eq        | bf_eq        | (treated at the bf_eq level))
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | ref      | wff_ref			  | ref	         | ref          | ref_args also deal with this case for args
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | wff      | wff_all           | wff_all      | wff_all      | resolve the quantified variables
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// | wff      | wff_ex            | wff_ex       | wff_ex       | resolve the quantified variables
// |----------|-------------------|--------------|--------------|-----------------------------------------------
// The worker, defined below.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
	std::map<std::tuple<size_t, int_t, int_t>, size_t>& available_function_symbols,
	type_scoped_resolver<node>& resolver,
	const type_inference_options& user_options);

// The parameter types of the definition head @p head: of each argument
// variable, or of each argument term; 0 where none is known.
template <NodeType node>
std::vector<size_t> off_head_params(tref head) {
	using tau = tree<node>;
	using tt = tau::traverser;
	std::vector<size_t> ps;
	tref r = unwrap_to_ref<node>(head);
	if (!r) return ps;
	if (tref args = tt(r) | tau::ref_args | tt::ref; args)
		for (tref a : tau::get(args).children()) {
			const auto& at = tau::get(a);
			size_t ty = 0;
			if (at.children_size() == 1) {
				const auto& b = at.first_tree();
				ty = b.children_size() == 1
					? get_effective_ba_type<node>(b.first()) : 0;
				if (!ty) ty = b.get_ba_type();
			}
			if (ty && (is_untyped<node>(ty) || type_needs_param<node>(ty)))
				ty = 0;
			ps.push_back(ty);
		}
	return ps;
}

// The rounding mode the directive `rounding ...` under @p n names.
template <NodeType node>
float_core::rounding rounding_directive_mode(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	auto says = [&](size_t nt) {
		return t.find_top([nt](tref x) {
			return tau::get(x).value.nt == nt; }) != nullptr; };
	return says(tau::rounding_away) ? float_core::rounding::away
		: says(tau::rounding_up) ? float_core::rounding::up
		: says(tau::rounding_down) ? float_core::rounding::down
		: says(tau::rounding_zero) ? float_core::rounding::zero
		: float_core::rounding::even;
}

// Whether @p n holds a `rounding` directive.
template <NodeType node>
bool holds_rounding_directive(tref n) {
	return tree<node>::get(n).find_top(
		is<node, tree<node>::rounding_directive>) != nullptr;
}

// Whether @p n is a REPL line or a specification with an `overflow on|off`
// or a `rounding` directive among its commands or parts.
template <NodeType node>
bool off_has_directive_parts(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	const auto& t = tau::get(n);
	// Only a directive that types a part under `overflow off` splits: an
	// `overflow off`, or, while the mode is `off`, any directive or a
	// `reset`. Under `overflow on` a line or specification without one is
	// typed as a whole, as on devel, whatever `overflow on` or `reset` it
	// holds. A `rounding` directive always splits.
	if (t.is(tau::cli)) {
		for (tref c : t.children())
			if (holds_rounding_directive<node>(c)
				|| (rounding_mode != float_core::rounding::even
					&& tau::get(c).find_top(is<node, tau::reset_cmd>))
				|| tau::get(c).find_top(is<node, tau::overflow_off>)
				|| (arith_overflow_off
					&& (tau::get(c).find_top(is<node,
							tau::overflow_directive>)
						|| tau::get(c).find_top(is<node, tau::reset_cmd>))))
				return true;
		return false;
	}
	if (t.is(tau::spec))
		if (tref ds = tt(n) | tau::definitions | tt::ref; ds)
			for (tref d : tau::get(ds).children())
				if (tau::get(d).is(tau::rounding_directive)
					|| (tau::get(d).is(tau::overflow_directive)
					&& (arith_overflow_off
						|| tau::get(d).find_top(is<node, tau::overflow_off>))))
					return true;
	return false;
}

// Whether the directive under @p n says `overflow off`.
template <NodeType node>
bool off_directive_is_off(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top(is<node, tau::overflow_off>) != nullptr;
}

/** @internal @copydoc off_after_command @endinternal */
template <NodeType node>
bool off_after_command(tref c) {
	using tau = tree<node>;
	if (tau::get(c).find_top(is<node, tau::overflow_directive>))
		return off_directive_is_off<node>(c)
			&& (!pack_widening_active<node>() || arith_overflow_off);
	return tau::get(c).find_top(is<node, tau::reset_cmd>)
		? !overflow_on_by_default : arith_overflow_off;
}

// An uninterpreted constant <:c> is a symbol of the signature: one name is one
// constant with one type in a whole command or program, inside its tau
// constants `{ ... }:tau` at any depth and in the definitions it calls too.
// A tau constant is read by an inference of its own (parse_tau), which runs
// while the inference of the formula around it runs and does not see that
// formula's types (own_types_scope hides the session's). The inferences that
// run inside one outermost inference therefore share what they learn about
// the constants here, one record per thread.
template <NodeType node>
struct uconst_types {
	struct entry {
		htref key;      ///< The canonized constant, kept alive.
		size_t type = 0;
		/// The default type an untyped use took where no type was
		/// known: a type found elsewhere replaces it.
		bool weak = false;
		htref where;    ///< The formula the type comes from.
	};
	subtree_map<node, entry> types;
	size_t depth = 0;     ///< Nesting of the running inferences.
	bool changed = false; ///< A firm type was found or refined in this pass.
	bool stale = false;   ///< A use took a type that a firm type replaces.
	/// The definitions <head, body> of the commands before the one typed,
	/// on its input line (infer_ba_types_by_command): they are stored by the
	/// time it runs.
	std::vector<std::pair<htref, htref>> line_rules;
	static uconst_types& instance() {
		thread_local uconst_types t;
		return t;
	}
};

// The stored definitions of a session (definitions.h, which includes this
// file first).
template <NodeType node> struct definitions;
// Whether two heads are one definition, as definitions::add decides it.
template <NodeType node> bool same_definition_head(tref a, tref b);

template <typename T>
concept uconst_holds_spec = requires(const T& c) {
	c.nso_rr.main; c.nso_rr.rec_relations; c.term; };

// Calls @p f(occurrence, in_value) on every use of an uninterpreted constant
// in @p root, and in the formulas of the tau constants already read in it
// (in_value true), at any depth.
template <NodeType node>
void for_each_uconst(tref root, const auto& f, bool in_value = false) {
	using tau = tree<node>;
	if (!root) return;
	for (tref n : tau::get(root).select_all([](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::variable) && t.child_is(tau::uconst_name))
			|| (t.is_ba_constant() && t.data() != 0
				&& is_spec_type<node>(t.get_ba_type()));
	})) {
		const auto& t = tau::get(n);
		if (t.is(tau::variable)) { f(n, in_value); continue; }
		std::visit([&](const auto& v) {
			if constexpr (uconst_holds_spec<std::decay_t<decltype(v)>>) {
				if (v.term) for_each_uconst<node>(v.term->get(), f, true);
				if (v.nso_rr.main) for_each_uconst<node>(
					v.nso_rr.main->get(), f, true);
				for (const auto& rel : v.nso_rr.rec_relations)
					for_each_uconst<node>(rel.second->get(), f, true);
			}
		}, t.get_ba_constant());
	}
}

// Notes in @p uc that the constant @p key has the type @p type in @p where,
// part of the inference of @p n. Firm types unify: an incomplete type takes
// the parameter of a complete one. Two firm types that do not unify are the
// type error of a conflict inside one formula, followed by where the two
// types come from; false then. A weak type never conflicts: when it differs
// from a firm one, the outermost inference runs again with the firm type.
template <NodeType node>
bool note_uconst_type(uconst_types<node>& uc, tref key, size_t type,
	bool weak, tref where, tref n, const type_inference_options& options)
{
	using tau = tree<node>;
	auto it = uc.types.find(key);
	if (it == uc.types.end()) {
		uc.types.emplace(key, typename uconst_types<node>::entry{
			tau::geth(key), type, weak, tau::geth(where) });
		if (!weak) uc.changed = true;
		return true;
	}
	auto& e = it->second;
	if (weak) {
		if (e.type != type) uc.stale = true;
		return true;
	}
	if (e.weak) {
		if (e.type != type) uc.stale = true;
		e = { tau::geth(key), type, false, tau::geth(where) };
		uc.changed = true;
		return true;
	}
	if (auto u = unify<node>(e.type, type); u.has_value()) {
		if (u.value() != e.type)
			e.type = u.value(), uc.changed = true, uc.stale = true;
		return true;
	}
	inference_error_message<node>(inference_error{ key, e.type, type },
		options.diagnostics);
	// a conflict inside one formula is told by the error above
	if (e.where->get() == n || e.where->get() == where) return false;
	auto name = [](size_t t) {
		auto nm = ba_types<node>::name(t);
		return nm.has_value() ? nm.value() : std::string("INVALID");
	};
	const std::string msg = "The constant " + TAU_TO_STR(key)
		+ " has one type in the whole command or program: it is "
		+ name(e.type) + " in "
		+ truncate_for_message(TAU_TO_STR(e.where->get()))
		+ " and " + name(type) + " in "
		+ truncate_for_message(TAU_TO_STR(where));
	if (options.diagnostics)
		options.diagnostics->error(code::type_error, msg);
	else LOG_ERROR << msg << "\n";
	return false;
}

// Notes in @p uc the types of the constants in @p typed, the tree the
// inference of @p n built (or @p n itself), where @p annotated holds the
// constants @p n gives a type to: an occurrence with the default type that
// no annotation gave is weak. False on a conflict.
template <NodeType node>
bool record_uconst_types(uconst_types<node>& uc, tref n, tref typed,
	const subtree_map<node, size_t>& annotated,
	const type_inference_options& options)
{
	const size_t default_type = options.default_type.value_or(
		tau_type_id<node>());
	bool ok = true;
	for_each_uconst<node>(typed, [&](tref occ, bool in_value) {
		if (!ok) return;
		const size_t type = get_effective_ba_type<node>(occ);
		if (type == 0 || is_untyped<node>(type)) return;
		tref key = canonize<node>(occ);
		const bool weak = type == default_type
			&& (in_value || !annotated.contains(key));
		ok = note_uconst_type<node>(uc, key, type, weak, typed, n, options);
	});
	return ok;
}

// The signature <symbol, offset arity, argument arity> of the definition
// head or call @p t, or of the first reference in it; none when it has none.
template <NodeType node>
std::optional<off_signature> uconst_ref_sig(tref t) {
	using tau = tree<node>;
	tref ref = tau::get(t).is(tau::ref) ? t : tau::get(t).find_top(
		[](tref x) { return tau::get(x).is(tau::ref); });
	if (!ref) return std::nullopt;
	return get_function_signature<node>(ref);
}

// Whether a rule of the head signature @p head applies to a call of the
// signature @p call, as defines_call has it: the same symbol and number of
// arguments, and the same number of offsets or none (the fixpoint call of
// an indexed family).
inline bool uconst_rule_applies(const off_signature& head,
	const off_signature& call)
{
	return std::get<0>(head) == std::get<0>(call)
		&& std::get<2>(head) == std::get<2>(call)
		&& (std::get<1>(head) == std::get<1>(call)
			|| std::get<1>(call) == 0);
}

// Calls @p f(signature) on every call in @p root, and in the formulas of
// the tau constants already read in it, at any depth.
template <NodeType node>
void for_each_uconst_call(tref root, const auto& f) {
	using tau = tree<node>;
	if (!root) return;
	for (tref n : tau::get(root).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::ref) || (t.is_ba_constant() && t.data() != 0
			&& is_spec_type<node>(t.get_ba_type()));
	})) {
		const auto& t = tau::get(n);
		if (t.is(tau::ref)) { f(get_function_signature<node>(n)); continue; }
		std::visit([&](const auto& v) {
			if constexpr (uconst_holds_spec<std::decay_t<decltype(v)>>) {
				if (v.term) for_each_uconst_call<node>(v.term->get(), f);
				if (v.nso_rr.main) for_each_uconst_call<node>(
					v.nso_rr.main->get(), f);
				for (const auto& rel : v.nso_rr.rec_relations)
					for_each_uconst_call<node>(rel.second->get(), f);
			}
		}, t.get_ba_constant());
	}
}

// Whether the command @p c may hold an uninterpreted constant.
template <NodeType node>
bool uconst_command(tref c);

// The definitions of the specification @p n that are no part of the
// program of its main formula and may hold an uninterpreted constant: a
// definition the main formula calls, directly or through other
// definitions, is a part of it, and so is a call in a tau constant it
// holds. The REPL assembles the specification of every command with every
// stored definition (repl_evaluator::add_session_defs), and a constant of a
// definition `p(x)` that a call `p()` does not reach has a type of its own
// (seed_uconst_types_from_definitions). None when @p n is no specification
// with definitions and a main formula, or holds a constant source not read
// yet, whose calls are not seen.
template <NodeType node>
std::set<tref> uconst_definitions_outside_program(tref n) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!n || !tau::get(n).is(tau::spec)) return {};
	tref main = tt(n) | tau::main | tt::ref;
	tref defs = tt(n) | tau::definitions | tt::ref;
	if (!main || !defs) return {};
	auto unread_source = [](tref x) {
		const auto& t = tau::get(x);
		return t.is_ba_constant() && t.data() == 0
			&& t.children_size() > 0 && t.first_tree().is_string();
	};
	if (tau::get(main).find_top(unread_source)) return {};
	trefs rels;
	std::vector<std::optional<off_signature>> heads;
	for (tref d : tau::get(defs).children())
		if (tau::get(d).is(tau::rec_relation)) {
			rels.push_back(d);
			heads.push_back(uconst_ref_sig<node>(tau::get(d).first()));
		}
	std::vector<bool> reached(rels.size(), false);
	std::set<off_signature> seen;
	std::vector<off_signature> todo;
	auto calls_in = [&](tref t) {
		for_each_uconst_call<node>(t, [&](const off_signature& s) {
			if (seen.insert(s).second) todo.push_back(s);
		});
	};
	calls_in(main);
	while (!todo.empty()) {
		const off_signature s = todo.back();
		todo.pop_back();
		for (size_t i = 0; i < rels.size(); ++i) {
			if (reached[i] || !heads[i]
				|| !uconst_rule_applies(*heads[i], s)) continue;
			reached[i] = true;
			if (tau::get(tau::get(rels[i]).second()).find_top(
				unread_source)) return {};
			calls_in(tau::get(rels[i]).second());
		}
	}
	std::set<tref> outside;
	for (size_t i = 0; i < rels.size(); ++i)
		if (!reached[i] && uconst_command<node>(rels[i]))
			outside.insert(rels[i]);
	return outside;
}

// Notes in @p uc the constant types in the bodies of the stored definitions
// @p n calls, directly or through other definitions, except the ones @p n
// defines itself, and in those of the commands before @p n on its line
// (uconst_types::line_rules), which replace the stored ones of their
// heads. A call reads the rules of its signature only: `p()` is not
// `p(x)`. False on a conflict.
template <NodeType node>
bool seed_uconst_types_from_definitions(uconst_types<node>& uc, tref n,
	const type_inference_options& options)
{
	using tau = tree<node>;
	auto& defs = definitions<node>::instance();
	if (defs.size() == 0 && uc.line_rules.empty()) return true;
	std::vector<off_signature> own;
	for (tref rr : tau::get(n).select_all(is<node, tau::rec_relation>))
		if (auto s = uconst_ref_sig<node>(tau::get(rr).first()))
			own.push_back(*s);
	std::set<off_signature> called;
	std::vector<off_signature> todo;
	auto calls_in = [&](tref t) {
		for (tref ref : tau::get(t).select_all(is<node, tau::ref>)) {
			const off_signature s = get_function_signature<node>(ref);
			if (std::ranges::any_of(own, [&](const off_signature& h) {
					return uconst_rule_applies(h, s); }))
				continue;
			if (called.insert(s).second) todo.push_back(s);
		}
	};
	calls_in(n);
	if (todo.empty()) return true;
	// A rule of the line replaces the stored rule of the same head only,
	// as definitions::add will (types left out): a stored rule of another
	// head of its symbol stays in force.
	auto untyped = [](tref h) {
		// apply_unique takes its callback as an lvalue
		auto untype = [](tref x) { return tau::untype(x); };
		// children first, as untyped_definition_head: a node built
		// untyped takes the type of its first typed child
		return post_order<node>(h).apply_unique(untype);
	};
	using rule_t = std::pair<off_signature, std::pair<htref, htref>>;
	std::multimap<size_t, rule_t> by_symbol;
	std::vector<std::pair<off_signature, tref>> on_line;
	for (const auto& rule : uc.line_rules) {
		const auto s = uconst_ref_sig<node>(rule.first->get());
		if (!s) continue;
		on_line.emplace_back(*s, untyped(rule.first->get()));
		by_symbol.emplace(std::get<0>(*s), rule_t{ *s, rule });
	}
	for (size_t i = 0; i < defs.size(); ++i) {
		const auto rule = defs[i];
		const auto s = uconst_ref_sig<node>(rule.first->get());
		if (!s) continue;
		tref key = nullptr;
		if (std::ranges::any_of(on_line, [&](const auto& l) {
			if (l.first != *s) return false;
			if (!key) key = untyped(rule.first->get());
			return same_definition_head<node>(l.second, key);
		})) continue;
		by_symbol.emplace(std::get<0>(*s), rule_t{ *s,
			std::make_pair(rule.first, rule.second) });
	}
	const size_t default_type = options.default_type.value_or(
		tau_type_id<node>());
	while (!todo.empty()) {
		const off_signature s = todo.back();
		todo.pop_back();
		for (auto [it, end] = by_symbol.equal_range(std::get<0>(s));
			it != end; ++it)
		{
			if (!uconst_rule_applies(it->second.first, s)) continue;
			tref head = it->second.second.first->get();
			tref body = it->second.second.second->get();
			calls_in(body);
			bool ok = true;
			for_each_uconst<node>(body, [&](tref occ, bool) {
				if (!ok) return;
				const size_t type = get_effective_ba_type<node>(occ);
				if (type == 0 || is_untyped<node>(type)) return;
				ok = note_uconst_type<node>(uc, canonize<node>(occ), type,
					type == default_type, head, n, options);
			});
			if (!ok) return false;
		}
	}
	return true;
}

// Types @p n in the mode in force (arith_overflow_off): under `overflow on`
// by one walk of the worker; under `overflow off` by rounds of it, each
// one typing what the previous ones learned (overflow_off_state), and a
// last round in which a term still untyped is an error. @p symbols and
// @p params, the known definitions, are extended with those of @p n.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_region(tref n,
	const subtree_map<node, size_t>& global,
	std::map<off_signature, size_t>& symbols,
	std::map<off_signature, std::vector<size_t>>& params,
	const type_inference_options& options)
{
	using tau = tree<node>;
	auto seeded = [&](type_scoped_resolver<node>& resolver) {
		// We only insert io streams into the global scope
		for (auto [var, type] : global) {
			if (!is_io_var<node>(var)) continue;
			auto untyped = canonize<node>(var);
			resolver.insert(untyped);
			resolver.assign(untyped, type);
		}
		// and the firm types of the constants known in this outermost
		// inference (uconst_types), so that an untyped use takes them
		for (const auto& [key, e] : uconst_types<node>::instance().types) {
			if (e.weak || type_needs_param<node>(e.type)) continue;
			resolver.insert(key);
			resolver.assign(key, e.type);
		}
	};
	if (!arith_overflow_off) {
		type_scoped_resolver<node> resolver;
		seeded(resolver);
		// the known predicates' parameters type a bare 0 or 1 passed to
		// them (type_bare_call_arguments)
		type_inference_options on = options;
		on.definition_parameters = &params;
		auto r = infer_ba_types<node>(n, symbols, resolver, on);
		// A function typed only through the body of a definition that
		// comes after its own (`c() := 0. b() := c(). ... b() = 0`) is
		// still untyped when its definition is typed: type the result once
		// more, with the function types now known. Without it the
		// definition kept an untyped head, and expanding c() inside b() = 0
		// left `0 = 0` undecided.
		auto untyped_function_left = [&](tref m) {
			for (tref rel : tau::get(m).select_all(
					is<node, tau::rec_relation>))
			{
				// a bare head, or one wrapped untyped (update_functional_rr)
				tref head = tau::get(rel).first();
				const auto& h = tau::get(head);
				if (!h.is(tau::ref) && !(h.is(tau::bf)
					&& h.child_is(tau::bf_ref)
					&& is_untyped<node>(h.get_ba_type()))) continue;
				auto it = symbols.find(get_function_signature<node>(head));
				if (it != symbols.end() && !is_untyped<node>(it->second))
					return true;
			}
			return false;
		};
		if (r.first && untyped_function_left(r.first)) {
			type_scoped_resolver<node> again;
			seeded(again);
			auto second = infer_ba_types<node>(r.first, symbols, again,
				on);
			if (second.first) r = std::move(second);
		}
		// the parameter types of the definitions typed here, for the
		// calls of a later part under `overflow off`
		if (r.first)
			for (tref d : tau::get(r.first).select_all(
					is<node, tau::rec_relation>))
				if (tref h = unwrap_to_ref<node>(tau::get(d).first()); h)
					params.insert_or_assign(get_function_signature<node>(h),
						off_head_params<node>(h));
		return r;
	}
	overflow_off_state<node> st;
	st.params = params;
	auto new_round = [&](bool final_round) {
		st.final_round = final_round;
		st.pending = 0;
		st.guards.clear();
	};
	tref cur = n;
	// Rounds without defaults while they make progress: each one types
	// the terms whose widths the previous ones determined. A round that
	// makes progress types at least one more atom or term, so there are at
	// most as many as the tree has of them (and a fixed count would refuse
	// a long enough chain that has a solution).
	size_t max_rounds = 2;
	if (n) max_rounds += tau::get(n).select_all([](tref x) {
		poll_limits();
		const auto& xt = tau::get(x);
		return xt.is(tau::bf) || is_atomic_fm<node>(x)
			|| xt.is(tau::ref_arg); }).size();
	for (size_t round = 0; round < max_rounds; ++round) {
		poll_limits();
		new_round(false);
		// the first round types what the walk reaches in order; a later one
		// first propagates among the atoms (off_prelearn)
		st.prelearn = round > 0;
		type_scoped_resolver<node> resolver;
		seeded(resolver);
		auto syms = symbols;
		type_inference_options o = options;
		o.use_defaults = false;
		o.off_state = &st;
		auto r = infer_ba_types<node>(cur, syms, resolver, o);
		if (!r.first) return r;
		const bool progress = r.first != cur;
		cur = r.first;
		if (st.pending == 0 || !progress) break;
	}
	new_round(true);
	type_scoped_resolver<node> resolver;
	seeded(resolver);
	type_inference_options o = options;
	o.off_state = &st;
	auto r = infer_ba_types<node>(cur, symbols, resolver, o);
	params = st.params;
	// This round does not enter an operator that an earlier one typed
	// (i_typed), so its types leave out a stream that stands below such
	// operators only. The run reads the types of its streams from here. A
	// stream that a quantifier binds is a variable of its own and types no
	// stream of the run.
	if (r.first) {
		subtree_set<node> bound;
		for (tref q : tau::get(r.first).select_all(
			is_logical_or_functional_quant<node>))
				if (tref v = tau::get(q).first(); is_io_var<node>(v))
					bound.insert(canonize<node>(v));
		for (tref v : tau::get(r.first).select_all([](tref x) {
			return tau::get(x).is(tau::variable) && is_io_var<node>(x); }))
		{
			const size_t type = get_effective_ba_type<node>(v);
			if (type == 0 || is_untyped<node>(type)
				|| type_needs_param<node>(type)) continue;
			tref stream = canonize<node>(v);
			if (bound.contains(stream)) continue;
			auto [it, added] = r.second.emplace(stream, type);
			if (!added && (it->second == 0
				|| is_untyped<node>(it->second))) it->second = type;
		}
	}
	return r;
}

// The count of a shift that @p typed, the tree @p n with its types, holds and that is
// a signed value; nullptr for none. A negative count has no meaning, so a count is
// a written number or an unsigned value. Beside an `int[n]` an unsigned one is
// under a cast to that type, which keeps its bits (shift_counts_apart).
//
// It is asked when a shift gets its type and never again. The cast folds with one
// that is written, `(bv[4]) y` for a y of int[4], as they keep the bits, and what
// is left is y: read again, in a normal form or in the call of a definition, the
// count would look signed.
template <NodeType node>
tref signed_shift_count(tref n, tref typed) {
	using tau = tree<node>;
	auto is_shift = [](tref x) {
		const auto& t = tau::get(x);
		return (t.is(tau::bf_shl) || t.is(tau::bf_shr))
			&& t.children_size() == 2; };
	if (!tau::get(typed).find_top(is_shift)) return nullptr;
	std::unordered_set<tref> before;
	for (tref x : tau::get(n).select_all(is_shift))
		if (tau::get(x).get_ba_type()) before.insert(x);
	for (tref x : tau::get(typed).select_all(is_shift)) {
		if (before.contains(x)) continue;
		tref k = tau::get(x).second();
		// a written number was looked at when it was read
		if (!has_signed_reading<node>(find_ba_type<node>(k))
			|| tau::get(k).child_is(tau::ba_constant)
			|| tau::get(k).child_is(tau::bf_t)
			|| tau::get(k).child_is(tau::bf_f)) continue;
		if (const auto& c = tau::get(k)[0]; c.is(tau::bf_cast)
			&& c.has_child() && !has_signed_reading<node>(
				find_ba_type<node>(c.first()))) continue;
		return k;
	}
	return nullptr;
}

// The typed tree @p r that the inference gave of @p n, with the operators whose
// meaning depends on how a type reads its bits written over the types the engines
// read. The typing runs with the hooks off, which build them so. A tree
// lowered already is left as it is. Over finite traces a comparison is
// constrained first (comparisons_over_finite), here or, with
// type_inference_options::comparisons_wait, by the caller. Over infinite ones
// the caller decides the starred reads first (shift_forward_references).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> lower_inferred(tref n,
		std::pair<tref, subtree_map<node, size_t>> r,
		const type_inference_options& options) {
	if (!r.first) return r;
	r.first = second_order::without_typing<node>(r.first);
	const bool finite = ltl_finite_routing() && !reads_as_written;
	const bool wait = finite || options.in_parts
		|| (options.comparisons_wait && !reads_as_written
			&& tree<node>::get(r.first).find_top(
				is<node, tree<node>::weak_mark>));
	auto lowered = pack_lower_readings<node>(r.first, !wait);
	if (lowered.has_value())
		if (tref count = signed_shift_count<node>(n, r.first); count) {
			inference_error_message<node>(width_error{
				signed_amount_message<node>(count) }, options.diagnostics);
			return { nullptr, {} };
		}
	if (options.as_typed && lowered.has_value()) {
		*options.as_typed = lowered.value();
		if (!wait) if (auto typed = pack_lower_readings<node>(r.first, false);
			typed.has_value()) *options.as_typed = typed.value();
	}
	if (finite && !options.in_parts && !options.comparisons_wait
		&& lowered.has_value())
	{
		trace_guards<node> guards;
		guards.lowered_only = true;
		lowered = comparisons_over_finite<node>(lowered.value(), guards);
	}
	if (lowered.has_value()) return r.first = wait ? lowered.value()
		: conditions_unmarked<node>(lowered.value()), r;
	if (options.diagnostics)
		options.diagnostics->append(std::move(lowered).report());
	else LOG_ERROR << std::move(lowered).report();
	return { nullptr, {} };
}

// One pass of infer_ba_types, with the constant types known so far.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_pass(tref n,
 		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;

	check_limits();
	// The mode is the caller's again on return: a directive in @p n holds
	// for the rest of @p n only (a REPL session runs its directive
	// commands itself).
	overflow_mode_scope keep_mode(arith_overflow_off);
	rounding_mode_scope keep_rounding(rounding_mode);

	// In order to infer types of function symbols depending on predefined
	// definitions, we keep a map of those present symbol definitions
	// The map sends <symbol_name, offset_arity, argument_arity> to a type
	std::map<off_signature, size_t> available_function_symbols;
	// and, for `overflow off`, the types of their parameters
	std::map<off_signature, std::vector<size_t>> params;
	// Only a tree with a call or a definition needs them, and the map
	// costs the size of the registry.
	if (definition_heads && tau::get(n).find_top(is<node, tau::ref>)) {
		// A definition of @p n with a type in its head stands before the
		// known one of the same head (same_definition_head, types left
		// out), as it does when the calls are resolved: typed by the
		// known one, `sat f(y:sbf):sbf := y'. f(0) = 1` would be refused in a
		// session that has an f over bv[2]. A head without a type takes
		// the known type, as one typed as a line of its own does.
		auto is_type = [](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::typed) || (t.get_ba_type() != 0
				&& !is_untyped<node>(t.get_ba_type()));
		};
		// the head without its types, written and inferred, the children
		// first: a node built untyped takes the type of a typed child
		auto without_types = [](tref h) {
			auto bare = [](tref x) {
				const auto& t = tau::get(x);
				trefs ch;
				bool written = false;
				for (tref c : t.get_children())
					if (tau::get(c).is(tau::typed)) written = true;
					else ch.push_back(c);
				return tau::untype(written
					? tau::get(t.value, ch) : x);
			};
			return post_order<node>(h).apply_unique(bare);
		};
		std::vector<std::pair<off_signature, tref>> own;
		for (tref rel : tau::get(n).select_all(
			is<node, tau::rec_relation>))
			if (tref h = unwrap_to_ref<node>(tau::get(rel).first());
				h && tau::get(tau::get(rel).first()).find_top(is_type))
					own.emplace_back(get_function_signature<node>(h),
						without_types(h));
		auto defined_here = [&](tref head, const off_signature& sig) {
			tref key = nullptr;
			return std::ranges::any_of(own, [&](const auto& o) {
				if (o.first != sig) return false;
				if (!key) key = without_types(head);
				return same_definition_head<node>(o.second, key);
			});
		};
		for (htref func_def : *definition_heads) {
			const size_t type_id = tau::get(func_def).get_ba_type();
			if (!unwrap_to_ref<node>(func_def->get())) continue;
			auto sig = get_function_signature<node>(func_def->get());
			if (defined_here(func_def->get(), sig)) continue;
			params.insert_or_assign(sig,
				off_head_params<node>(func_def->get()));
			// Exclude definitions that are not functions
			if (type_id == 0) continue;
			available_function_symbols.insert_or_assign(sig, type_id);
		}
	}
	subtree_map<node, size_t> global;
	if (global_scope) global = *global_scope;

	if (!n || (arith_planned_run && tau::get(n).is(tau::cli))
		|| !off_has_directive_parts<node>(n))
		return infer_ba_types_region<node>(n, global,
			available_function_symbols, params, options);

	// A directive among the commands of a line or the parts of a
	// specification: each command or part is typed in the mode in force
	// where it stands, the definitions and stream types of the earlier
	// ones known to the later ones.
	auto failed = std::pair<tref, subtree_map<node, size_t>>{ nullptr, {} };
	auto part = [&](tref c) -> tref {
		auto r = infer_ba_types_region<node>(c, global,
			available_function_symbols, params, options);
		if (!r.first) return nullptr;
		// the operators that read the rounding mode, in the mode in force
		// for this part
		type_inference_options here = options;
		here.in_parts = true;
		r = lower_inferred<node>(c, std::move(r), here);
		if (!r.first) return nullptr;
		for (auto& [k, v] : r.second) global.insert_or_assign(k, v);
		return r.first;
	};
	const auto& t = tau::get(n);
	if (t.is(tau::cli)) {
		// A run of commands is typed as a whole in its mode, as devel types
		// a line, and is cut only where the effective mode changes between
		// `on` and `off`: a directive that changes nothing (or that the
		// REPL refuses, `overflow off` while bv-widening is on) and a
		// `reset` under `on` stay in the run.
		trefs out, run;
		auto flush = [&]() {
			if (run.empty()) return true;
			tref typed = part(tau::get(t.value, run));
			run.clear();
			if (!typed) return false;
			for (tref c : tau::get(typed).children()) out.push_back(c);
			return true;
		};
		for (tref c : t.children()) {
			if (holds_rounding_directive<node>(c)) {
				if (!flush()) return failed;
				rounding_mode = rounding_directive_mode<node>(c);
				out.push_back(c);
				continue;
			}
			if (tau::get(c).find_top(is<node, tau::overflow_directive>)) {
				const bool to = off_after_command<node>(c);
				if (to == arith_overflow_off) { run.push_back(c); continue; }
				if (!flush()) return failed;
				arith_overflow_off = to;
				out.push_back(c);
				continue;
			}
			// `reset` restores the default modes for what follows it
			if (tau::get(c).find_top(is<node, tau::reset_cmd>)
				&& (arith_overflow_off != !overflow_on_by_default
					|| rounding_mode != float_core::rounding::even))
			{
				if (!flush()) return failed;
				arith_overflow_off = !overflow_on_by_default;
				rounding_mode = float_core::rounding::even;
			}
			run.push_back(c);
		}
		if (!flush()) return failed;
		return { tau::get(t.value, out), global };
	}
	trefs out;
	for (tref c : t.children()) {
		if (tau::get(c).is(tau::definitions)) {
			trefs ds;
			for (tref d : tau::get(c).children()) {
				if (tau::get(d).is(tau::rounding_directive)) {
					rounding_mode = rounding_directive_mode<node>(d);
					ds.push_back(d);
					continue;
				}
				if (tau::get(d).is(tau::overflow_directive)) {
					arith_overflow_off = off_directive_is_off<node>(d);
					ds.push_back(d);
					continue;
				}
				tref typed = part(d);
				if (!typed) return failed;
				ds.push_back(typed);
			}
			out.push_back(tau::get(tau::get(c).value, ds));
			continue;
		}
		tref typed = part(c);
		if (!typed) return failed;
		out.push_back(typed);
	}
	return { tau::get(t.value, out), global };
}

// Whether the command @p c may hold an uninterpreted constant: one written
// in it, a tau constant of it not read yet (its source may spell one in any
// form the grammar takes, `<:c>`, `<foo:c>` or `< :c>`). What a call in it
// calls is not looked at here.
template <NodeType node>
bool uconst_command(tref c) {
	using tau = tree<node>;
	bool found = false;
	for_each_uconst<node>(c, [&](tref, bool) { found = true; });
	return found || tau::get(c).find_top([](tref x) {
			const auto& t = tau::get(x);
			return t.is_ba_constant() && t.data() == 0
				&& t.children_size() > 0 && t.first_tree().is_string();
		});
}

// Types the commands of the input line @p n one after the other, each by an
// outermost inference of its own: one type for a constant holds in one
// command, and the streams of a command and of its constants of type tau
// have one typing (command_stream_types). Each command sees the stream
// types, the definitions and the `overflow` mode the commands before it
// leave, as infer_ba_types_pass carries them between the runs of a line;
// the session records them once the whole line is typed (the caller).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_by_command(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;
	auto& uc = uconst_types<node>::instance();
	struct line_guard {
		uconst_types<node>& uc;
		~line_guard() { uc.line_rules.clear(); }
	} guard{ uc };
	overflow_mode_scope keep_mode(arith_overflow_off);
	rounding_mode_scope keep_rounding(rounding_mode);
	const bool modes = !arith_planned_run && off_has_directive_parts<node>(n);
	subtree_map<node, size_t> scope;
	if (global_scope) scope = *global_scope;
	std::vector<htref> heads;
	if (definition_heads) heads = *definition_heads;
	type_inference_options command = options;
	command.in_parts = true;
	trefs out;
	for (tref c : tau::get(n).children()) {
		if (modes && holds_rounding_directive<node>(c)) {
			rounding_mode = rounding_directive_mode<node>(c);
			out.push_back(c);
			continue;
		}
		if (modes && tau::get(c).find_top(is<node, tau::overflow_directive>)) {
			const bool to = off_after_command<node>(c);
			if (to != arith_overflow_off) {
				arith_overflow_off = to;
				out.push_back(c);
				continue;
			}
		} else if (modes && tau::get(c).find_top(is<node, tau::reset_cmd>)) {
			arith_overflow_off = !overflow_on_by_default;
			rounding_mode = float_core::rounding::even;
		}
		// a line of this one command, as infer_ba_types_pass types a run
		auto [line, types] = infer_ba_types<node>(
			tau::get(tau::get(n).value, trefs{ c }), &scope, &heads,
			command);
		if (!line) return { nullptr, {} };
		const tref typed = tau::get(line).first();
		out.push_back(typed);
		for (auto& [k, v] : types) scope.insert_or_assign(k, v);
		for (tref rr : tau::get(typed).select_all(
				is<node, tau::rec_relation>)) {
			heads.push_back(tau::geth(tau::get(rr).first()));
			uc.line_rules.emplace_back(tau::geth(tau::get(rr).first()),
				tau::geth(tau::get(rr).second()));
		}
	}
	return { tau::get(tau::get(n).value, out), std::move(scope) };
}

// Whether @p x is a constant of type tau, or of no type yet, still to be
// read from its source.
template <NodeType node>
bool is_unread_tau_constant(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	if (!t.is(tau::ba_constant) || t.data() != 0 || !t.has_child()
		|| !t.first_tree().is(tau::source)) return false;
	const size_t ty = get_effective_ba_type<node>(x);
	return !ty || is_untyped<node>(ty) || is_tau_type<node>(ty);
}

// Whether @p n holds a constant of type tau, or of no type yet, still to be
// read from its source.
template <NodeType node>
bool holds_unread_tau_constant(tref n) {
	return n && tree<node>::get(n).find_top(is_unread_tau_constant<node>);
}

// Whether the text of a constant begins with a directive, `overflow off.` or
// `rounding up.`, after white space and comments.
inline bool starts_with_directive(std::string_view text) {
	for (;;) {
		const size_t at = text.find_first_not_of(" \t\r\n\v\f");
		if (at == text.npos) return false;
		text.remove_prefix(at);
		if (text.front() != '#') break;
		const size_t end = text.find('\n');
		if (end == text.npos) return false;
		text.remove_prefix(end);
	}
	for (std::string_view word : { "overflow", "rounding" })
		if (text.starts_with(word) && text.size() > word.size()
			&& std::isspace(static_cast<unsigned char>(text[word.size()])))
				return true;
	return false;
}

// A specification that says of each stream the constant @p source writes a type
// on that it has it, `o1[t]:bv[8] = o1[t]:bv[8]`, or nullptr. A constant that
// begins with a directive is typed in the mode it sets, in which an arithmetic
// term can have another width, so its formula takes no part in the typing of a
// command; a type that is written holds in every mode.
template <NodeType node>
tref streams_annotated_in(const std::string& source) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	typename tau::get_options opts{ .parse = { .start = tau::spec_multiline },
		.infer_ba_types = false, .reget_with_hooks = false,
		.context = definitions<node>::instance().get_io_context() };
	auto parsed = tau::get(source, opts);
	if (!parsed.has_value() || !parsed.value()) return nullptr;
	tref all = nullptr;
	for (tref v : tau::get(parsed.value()).select_all([](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::variable)
			|| !t[0].child_is(tau::io_var)) return false;
		// before the inference a type stands beside the name as written
		for (tref c : t[0].children())
			if (tau::get(c).is(tau::typed)) return true;
		return t[0].get_ba_type()
			&& !is_untyped<node>(t[0].get_ba_type()); }))
	{
		tref eq = tau::build_bf_eq(v, v);
		all = all ? tau::build_wff_and(all, eq) : eq;
	}
	return all ? tau::get(tau::spec, tau::get(tau::main, all)) : nullptr;
}

// The bodies @p sources, of constants of type tau, and those of the
// constants of type tau in @p n and in them, at any depth, each parsed as a
// specification of its own and not typed. A constant of no type yet counts
// when its body names a stream or holds a constant, at any depth, other than
// a number in a body that names no uninterpreted constant. A definition a body gives is its own: one
// whose name @p n, another body or the session (@p definition_heads) defines
// too is renamed apart, and prints with its written name. A body that does not
// parse is left out: its reading says why.
template <NodeType node>
trefs tau_constant_bodies(tref n, std::vector<std::string> sources,
	const std::vector<htref>* definition_heads)
{
	using tau = tree<node>;
	// whether a source is of type tau, or else of no type yet
	std::vector<bool> tau_typed(sources.size(), true);
	auto collect = [&](tref t) {
		for (tref c : tau::get(t).select_all(is_unread_tau_constant<node>))
		{
			sources.push_back(tau::get(c).first_tree().get_string());
			const size_t ty = get_effective_ba_type<node>(c);
			tau_typed.push_back(ty && is_tau_type<node>(ty));
		}
	};
	// (a body that names a stream, or holds a constant of type tau or of
	// no type yet, at any depth: the body of `{ -(always o2[t] = 1) }`
	// holds the constant of its leaf, which is collected and kept or left
	// out in its turn. A number without braces does not count: `{3/4}` is a
	// value of qlt and no division of the command. Beside an uninterpreted
	// constant it does: `{ <:c>:bv[8] = 5 }` gives a stream compared with
	// <:c> its type)
	auto counts = [](tref t) {
		const bool names_constant
			= tau::get(t).find_top(is_uconst<node>) != nullptr;
		return tau::get(t).find_top([names_constant](tref x) {
			const auto& v = tau::get(x);
			return (v.is(tau::variable) && v.has_child()
				&& v.child_is(tau::io_var))
				|| (is_unread_tau_constant<node>(x)
					&& (names_constant || !is_plain_number(
						v.first_tree().get_string())));
		});
	};
	if (n) collect(n);
	use_hooks_guard<node> hooks_off(false);
	struct body_scope {
		const bool saved = semantic_operators_allowed;
		body_scope() { semantic_operators_allowed = true; }
		~body_scope() { semantic_operators_allowed = saved; }
		body_scope(const body_scope&) = delete;
		body_scope& operator=(const body_scope&) = delete;
	} top_level;
	tau_constant_body_scope constant_body;
	trefs bodies;
	std::set<std::string> seen;
	// (a bound, against a body that names itself through its leaves)
	for (size_t i = 0; i < sources.size() && bodies.size() < 4096; ++i) {
		if (seen.contains(sources[i])) continue;
		if (starts_with_directive(sources[i])) {
			seen.insert(sources[i]);
			if (tref types = streams_annotated_in<node>(sources[i]))
				bodies.push_back(types);
			continue;
		}
		// (a stream declared with a record type is flattened as the
		// reading of the constant flattens it, each member of its type)
		typename tau::get_options opts{ .parse = { .start = tau::spec },
			.infer_ba_types = false, .reget_with_hooks = false,
			.context = definitions<node>::instance().get_io_context() };
		auto parsed = tau::get(sources[i], opts);
		if (!parsed.has_value() || !parsed.value()) continue;
		tref body = parsed.value();
		if (!tau_typed[i] && !counts(body)) continue;
		seen.insert(sources[i]);
		collect(body);
		bodies.push_back(body);
	}
	// The names each body defines, @p n defines and the session defines:
	// the definitions of a body are its own, each renamed apart when
	// another body, @p n or the session defines its name too, by where
	// it is written, not by what it is (two bodies that write the same
	// definition each type their own, a leaf that repeats the
	// definitions of its specification too). The new names print as
	// written in what the typing says (tau_body_definition_names).
	auto defined = [](tref t) {
		std::set<size_t> names;
		for (tref rr : tau::get(t).select_all(is<node, tau::rec_relation>))
			if (tref h = unwrap_to_ref<node>(tau::get(rr).first()); h)
				names.insert(tau::get(h)[0].get_string_id());
		return names;
	};
	std::vector<std::set<size_t>> own;
	std::map<size_t, size_t> bodies_defining;
	for (tref b : bodies) {
		own.push_back(defined(b));
		for (size_t sid : own.back()) ++bodies_defining[sid];
	}
	std::set<size_t> elsewhere;
	if (n) elsewhere = defined(n);
	if (definition_heads) for (const htref& h : *definition_heads)
		if (tref r = unwrap_to_ref<node>(h->get()); r)
			elsewhere.insert(tau::get(r)[0].get_string_id());
	for (size_t k = 0; k < bodies.size(); ++k) {
		std::map<size_t, tref> apart;
		for (size_t sid : own[k])
			if (bodies_defining[sid] > 1 || elsewhere.contains(sid)) {
				const std::string written(dict(sid));
				const std::string name = written + "#"
					+ std::to_string(k + 1);
				tau_body_definition_names.insert_or_assign(name,
					written);
				apart.emplace(sid, build_sym<node>(name));
			}
		if (apart.empty()) continue;
		subtree_map<node, tref> renamed;
		for (tref s : tau::get(bodies[k]).select_all(is<node, tau::sym>))
			if (auto it = apart.find(tau::get(s).get_string_id());
				it != apart.end()) renamed.emplace(s, it->second);
		bodies[k] = rewriter::replace<node>(bodies[k], renamed);
	}
	return bodies;
}

// The typing of the streams of a command that holds a constant of type tau
// (tau_stream_typing), before any of its constants is read: the formula
// @p n of the command (none for a constant read on its own) and the bodies
// @p bodies of its constants, at any depth (tau_constant_bodies), typed
// together, the streams of one name being one stream, in @p base, the
// session as the commands before this one left it. A type the session
// gives a stream binds, as in any command: the text types only the streams
// the session leaves untyped, and a stream nothing types has the default
// type, tau. Two types for a stream, from the text or from the session and
// the text, are the type error, reported in @p options. A value read on
// its own (@p text_first: a stream value, a constant of an API call) keeps
// the types its text gives, the declared streams of the session but those
// binding, for the run's own check of the value to report a type other
// than the run's. Gives the scope to type the command in, @p base with the
// types found, and every type by name; nullopt on an error.
template <NodeType node>
std::optional<std::pair<subtree_map<node, size_t>, std::map<std::string,
	size_t>>> command_stream_types(tref n, const trefs& bodies,
		const subtree_map<node, size_t>* base,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options, bool text_first = false)
{
	using tau = tree<node>;
	trefs parts;
	if (n) parts.push_back(n);
	parts.insert(parts.end(), bodies.begin(), bodies.end());
	// no constant of type tau is read meanwhile: its body takes part
	tau_stream_typing typing;
	typing.typing = true;
	tau_stream_typing_scope in_force(&typing);
	const tref joint = tau::get(tau::cli, parts);
	auto is_stream = [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::variable) && t.has_child()
			&& t.child_is(tau::io_var);
	};
	// the type the typed @p joint gives each stream, 0 for none
	auto types_of = [&](tref typed) {
		std::map<std::string, size_t> m;
		for (tref v : tau::get(typed).select_all(is_stream)) {
			size_t ty = tau::get(v).get_ba_type();
			if (!ty || is_untyped<node>(ty) || type_needs_param<node>(ty))
				ty = 0;
			auto [it, fresh] = m.emplace(get_var_name<node>(v), ty);
			if (!fresh && !it->second) it->second = ty;
		}
		return m;
	};
	subtree_map<node, size_t> scope;
	if (base) scope = *base;
	std::map<std::string, size_t> types;
	// a command: typed once, in the session
	bool again = true;
	if (text_first) {
		// what the text gives: typed without the session's types but
		// those of its declared streams; a failure here leaves the
		// session's types as they are, for the typing below to report
		subtree_map<node, size_t> declared;
		const auto& names
			= definitions<node>::instance().get_io_context()->declared;
		for (const auto& [k, ty] : scope)
			if (is_io_var<node>(k)
				&& names.contains(get_var_name<node>(k)))
					declared.emplace(k, ty);
		report scratch;
		type_inference_options quiet = options;
		quiet.use_defaults = false;
		quiet.diagnostics = &scratch;
		const auto text = infer_ba_types_pass<node>(joint, &declared,
			definition_heads, quiet);
		if (text.first) types = types_of(text.first);
		std::erase_if(scope, [&](const auto& kv) {
			if (!is_io_var<node>(kv.first)) return false;
			auto it = types.find(get_var_name<node>(kv.first));
			return it != types.end() && it->second; });
		for (const auto& [name, ty] : types) if (ty)
			scope.emplace(build_canonized_io_var<node>(name), ty);
		// with the session's types of the streams the text leaves
		// untyped
		std::set<std::string> in_session;
		for (const auto& [k, ty] : scope) if (is_io_var<node>(k))
			in_session.insert(get_var_name<node>(k));
		again = !text.first;
		for (const auto& [name, ty] : types)
			if (!ty && in_session.contains(name)) again = true;
	}
	if (again) {
		auto typed = infer_ba_types_pass<node>(joint, &scope,
			definition_heads, options);
		if (!typed.first) return std::nullopt;
		types = types_of(typed.first);
	}
	// (a stream nothing types is left to the command's own defaults, which
	// are the same)
	const size_t by_default = options.default_type
		? *options.default_type : tau_type_id<node>();
	for (auto& [name, ty] : types) {
		if (ty) scope.insert_or_assign(build_canonized_io_var<node>(name),
			ty);
		else ty = by_default;
	}
	return std::make_pair(std::move(scope), std::move(types));
}

// infer_ba_types, before the operators that read a sign are lowered.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types_unlowered(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	using tau = tree<node>;
	auto& uc = uconst_types<node>::instance();
	// An input line of more than one command is typed command by command,
	// each against the session as the commands before it leave it,
	// whatever they hold: how a line is split does not change a typing.
	if (uc.depth == 0 && n && tau::get(n).is(tau::cli)
		&& tau::get(n).children_size() > 1)
			return infer_ba_types_by_command<node>(n, global_scope,
				definition_heads, options);
	// A specification is typed without the definitions outside the program
	// of its main formula that may hold a constant: they were typed when
	// they were given, and their constants are not those of this program.
	// They are put back at their places.
	if (uc.depth == 0 && n && tau::get(n).is(tau::spec)) {
		const std::set<tref> outside =
			uconst_definitions_outside_program<node>(n);
		if (!outside.empty()) {
			using tt = typename tau::traverser;
			const tref defs = tt(n) | tau::definitions | tt::ref;
			const trefs written = tau::get(defs).get_children();
			trefs kept;
			for (tref d : written) if (!outside.contains(d)) kept.push_back(d);
			trefs ch;
			for (tref c : tau::get(n).get_children())
				if (c != defs) ch.push_back(c);
				else if (!kept.empty())
					ch.push_back(tau::get(tau::definitions, kept));
			auto typed = infer_ba_types<node>(tau::get(tau::get(n).value, ch),
				global_scope, definition_heads, options);
			if (!typed.first) return typed;
			const tref tdefs = tt(typed.first) | tau::definitions | tt::ref;
			trefs typed_kept;
			if (tdefs) typed_kept = tau::get(tdefs).get_children();
			trefs all;
			if (typed_kept.size() == kept.size()) {
				size_t k = 0;
				for (tref d : written)
					all.push_back(outside.contains(d) ? d : typed_kept[k++]);
			} else {
				all = typed_kept;
				for (tref d : written)
					if (outside.contains(d)) all.push_back(d);
			}
			trefs out;
			for (tref c : tau::get(typed.first).get_children())
				if (c != tdefs) out.push_back(c);
			out.insert(out.begin(), tau::get(tau::definitions, all));
			return { tau::get(tau::get(typed.first).value, out),
				std::move(typed.second) };
		}
	}
	// The record of the constant types lives as long as the outermost
	// inference, also when a limit unwinds it.
	struct depth_guard {
		uconst_types<node>& uc;
		~depth_guard() {
			if (--uc.depth) return;
			uc.types.clear(), uc.changed = uc.stale = false;
		}
	} guard{ uc };
	const bool outermost = ++uc.depth == 1;
	if (!n) return infer_ba_types_pass<node>(n, global_scope,
		definition_heads, options);
	const std::pair<tref, subtree_map<node, size_t>> failed{ nullptr, {} };

	// The constants @p n gives a type to.
	subtree_map<node, size_t> annotated;
	for (tref c : tau::get(n).select_all([](tref x) {
		return tau::get(x).is(tau::variable)
			&& tau::get(x).child_is(tau::uconst_name)
			&& has_ba_type<node>(x); }))
		annotated.insert_or_assign(canonize<node>(c),
			get_effective_ba_type<node>(c));

	if (outermost && tau::get(n).find_top(is<node, tau::ref>)
		&& !seed_uconst_types_from_definitions<node>(uc, n, options))
			return failed;

	// The streams of a formula that holds a constant of type tau are typed
	// once with the bodies of its constants, before any of them is read
	// (command_stream_types): the formula is typed in the scope that gives,
	// and its constants are read with those types (tau_stream_typing), and
	// record nothing in the session themselves: the command records its
	// types once its line is typed. So also when no body is typed (no
	// constant names a stream): no constant of a command is read on its
	// own. Not again for a formula read while such a typing is in force, a
	// body.
	std::optional<tau_stream_typing> streams;
	std::optional<tau_stream_typing_scope> streams_in_force;
	subtree_map<node, size_t> command_scope;
	const subtree_map<node, size_t>* scope = global_scope;
	if (outermost && !tau_stream_typing_in_force
		&& holds_unread_tau_constant<node>(n))
	{
		streams.emplace();
		streams->keep_value_syntax = options.keep_value_syntax;
		const trefs bodies = tau_constant_bodies<node>(n, {},
			definition_heads);
		if (!bodies.empty()) {
			auto typed = command_stream_types<node>(n, bodies,
				global_scope, definition_heads, options);
			if (!typed) return failed;
			command_scope = std::move(typed->first);
			scope = &command_scope;
			streams->types = std::move(typed->second);
		}
		streams_in_force.emplace(&*streams);
	}

	// A pass that found or refined a firm type that some use did not have
	// runs again, with the firm types, which reads the tau constants of @p n
	// again. Each such pass makes a constant firm or completes its type,
	// and a firm type is never dropped: the passes end.
	for (;;) {
		if (outermost) uc.changed = uc.stale = false;
		if (!record_uconst_types<node>(uc, n, n, annotated, options))
			return failed;
		auto result = infer_ba_types_pass<node>(n, scope,
			definition_heads, options);
		if (!result.first) return result;
		if (!record_uconst_types<node>(uc, n, result.first, annotated,
				options))
			return failed;
		if (!outermost || !uc.stale || !uc.changed) return result;
		LOG_DEBUG << "Typing again with the constant types found: "
			<< LOG_FM(n);
		std::erase_if(uc.types, [](const auto& kv) {
			return kv.second.weak; });
		// (the constants are read again, with the firm types, also those
		// of a constant read on its own)
		if (tau_stream_typing_in_force)
			tau_stream_typing_in_force->read.clear();
	}
}

/// @p typed with each side of -, &&& and ||| as the constant of type tau of the
/// programs that realize it (tau_tree_from_parser.tmpl.h).
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> with_program_sets(
	std::pair<tref, subtree_map<node, size_t>> typed,
	const type_inference_options& options);

/** @internal @copydoc infer_ba_types @endinternal */
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
		const subtree_map<node, size_t>* global_scope,
		const std::vector<htref>* definition_heads,
		const type_inference_options& options) {
	// the application of a function is typed as a call is
	if (second_order::has_application<node>(n)) {
		auto r = infer_ba_types<node>(second_order::as_calls<node>(n),
			global_scope, definition_heads, options);
		if (r.first) r.first = second_order::as_applications<node>(r.first);
		if (r.first && options.as_typed && *options.as_typed)
			*options.as_typed = second_order::as_applications<node>(
				*options.as_typed);
		return r;
	}
	auto r = infer_ba_types_unlowered<node>(n, global_scope,
		definition_heads, options);
	return with_program_sets<node>(
		lower_inferred<node>(n, std::move(r), options), options);
}

// fall and fex bind a variable inside a term. Type inference opens a scope
// for the variable of all and ex only, and identifies every other variable
// by its name, so the variable of a fall or fex was typed together with a
// free variable of the same name, or with a variable another quantifier
// binds: `x:bv[1] = 0 && (fex x:sbf x) != 0` was a type error, and in
// `(fex x:bv[1] 0) = 0 && x != 0 && x != 1` the free x became a bv[1]
// (sat gave F, right T). The functions below give such a variable a name
// that nothing else in the formula uses for the time of the inference, and
// give the typed result the written names back.

// The string id of the name at the head of @p var: its own name, with or
// without a member path, or the name of its stream; 0 for a constant or
// anything else.
template <NodeType node>
size_t head_name_sid(tref var) {
	using tau = tree<node>;
	if (!var || !tau::get(var).is(tau::variable)) return 0;
	tref head = tau::get(var).first();
	if (head && tau::get(head).is(tau::io_var)) head = tau::get(head).first();
	return head && tau::get(head).is(tau::var_name)
		? tau::get(head).get_string_id() : 0;
}

// What inference identifies @p var by (its canonized form: the name, the
// member path, the stream without its offset), or nullptr when @p var
// cannot be bound (a constant).
template <NodeType node>
tref binder_key(tref var) {
	return head_name_sid<node>(var) ? canonize<node>(var) : nullptr;
}

// Counts by inference key the binders (all, ex, fall, fex) in @p n, and
// collects the keys of the variables that occur free in it; @p bound holds
// the keys bound around @p n. The index variable of a stream offset
// (`o[t]`) is not a term.
template <NodeType node>
void count_binder_names(tref n, std::vector<tref>& bound,
	std::map<tref, size_t>& binders, std::set<tref>& free_names)
{
	using tau = tree<node>;
	if (tau::get(n).is(tau::offset)) return;
	if (is_logical_or_functional_quant<node>(n)) {
		tref key = binder_key<node>(tau::get(n).first());
		if (key) ++binders[key];
		bound.push_back(key);
		for (tref c : tau::get(n).get_children())
			count_binder_names<node>(c, bound, binders, free_names);
		bound.pop_back();
		return;
	}
	if (tau::get(n).is(tau::variable)) {
		if (tref key = binder_key<node>(n); key
			&& std::find(bound.begin(), bound.end(), key) == bound.end())
			free_names.insert(key);
		return;
	}
	for (tref c : tau::get(n).get_children())
		count_binder_names<node>(c, bound, binders, free_names);
}

// @p var with the name at its head replaced by the name of string id
// @p sid; a member path and a stream offset are kept.
template <NodeType node>
tref head_name_replaced(tref var, size_t sid) {
	using tau = tree<node>;
	const auto& t = tau::get(var);
	trefs kids = t.get_children();
	if (tau::get(kids[0]).is(tau::io_var)) {
		const auto& io = tau::get(kids[0]);
		trefs io_kids = io.get_children();
		io_kids[0] = tau::build_var_name(sid);
		kids[0] = tau::get(io.value, io_kids);
	} else kids[0] = tau::build_var_name(sid);
	return tau::get(t.value, kids);
}

// @p n with the variable of every fall and fex whose key is in @p clash
// renamed, in the binder and where the binder binds it, to the written name
// followed by the first number that gives a name not in @p used; only the
// name at the head changes. @p env maps a key to the names its enclosing
// binders give it (0: kept); @p written maps each new name to the written
// one.
template <NodeType node>
tref functional_binders_renamed(tref n, const std::set<tref>& clash,
	std::map<tref, std::vector<size_t>>& env,
	std::set<std::string>& used, std::map<size_t, size_t>& written)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.is(tau::offset)) return n;
	if (t.is(tau::variable)) {
		tref key = binder_key<node>(n);
		if (!key) return n;
		auto it = env.find(key);
		if (it == env.end() || it->second.empty() || !it->second.back())
			return n;
		return head_name_replaced<node>(n, it->second.back());
	}
	tref bound = is_logical_or_functional_quant<node>(n)
		? binder_key<node>(t.first()) : nullptr;
	if (bound) {
		size_t fresh = 0;
		if (is_functional_quantifier<node>(n) && clash.contains(bound)) {
			const size_t sid = head_name_sid<node>(t.first());
			const std::string base = dict(sid);
			std::string name;
			for (size_t k = 1; ; ++k)
				if (name = base + std::to_string(k); !used.contains(name))
					break;
			used.insert(name);
			fresh = dict(name);
			written.emplace(fresh, sid);
		}
		env[bound].push_back(fresh);
	}
	trefs kids = t.get_children();
	bool changed = false;
	for (tref& c : kids)
		if (tref r = functional_binders_renamed<node>(c, clash, env, used,
				written); r != c)
			c = r, changed = true;
	if (bound) env[bound].pop_back();
	return changed ? tau::get(t.value, kids) : n;
}

// @p n with the variable of each fall and fex renamed apart, as
// functional_binders_renamed does, when another binder binds the same
// variable too or it also occurs free; @p written receives the new names.
template <NodeType node>
tref functional_binders_apart(tref n, std::map<size_t, size_t>& written) {
	using tau = tree<node>;
	if (!n || !tau::get(n).find_top(is_functional_quantifier<node>))
		return n;
	std::vector<tref> bound;
	std::map<tref, size_t> binders;
	std::set<tref> free_names;
	count_binder_names<node>(n, bound, binders, free_names);
	std::set<tref> clash;
	for (const auto& [key, k] : binders)
		if (k > 1 || free_names.contains(key)) clash.insert(key);
	if (clash.empty()) return n;
	std::set<std::string> used;
	for (tref v : tau::get(n).select_all(is<node, tau::var_name>))
		used.insert(tau::get(v).get_string());
	std::map<tref, std::vector<size_t>> env;
	return functional_binders_renamed<node>(n, clash, env, used, written);
}

// @p n with the names functional_binders_apart gave (the keys of
// @p written) replaced by the written ones; types, annotations, member
// paths and offsets are kept.
template <NodeType node>
tref written_names_restored(tref n, const std::map<size_t, size_t>& written) {
	using tau = tree<node>;
	if (!n || written.empty()) return n;
	subtree_map<node, tref> back;
	for (tref v : tau::get(n).select_all(is<node, tau::var_name>))
		if (auto it = written.find(tau::get(v).get_string_id());
				it != written.end())
			back.emplace(v, tau::build_var_name(it->second));
	return back.empty() ? n : rewriter::replace<node>(n, back);
}

// The types that the text gives before the inference, by the rules it follows
// itself (README "Type inference"): the terms of an atom have one type, and so
// has a variable under its binder. Two steps read them: the width of `bits(x)`
// is that of x, and whether the amount of a shift is a number of its own
// depends on the type of the value shifted. Both may be written elsewhere, at
// the other side of the atom (`z:int[8] = {5} >> y:bv[8]`) or in another atom,
// and one name may be bound twice with two types.
//
// Terms that have one type share a class. What stands under a cast, the amount
// of a shift and each argument of a call are classes of their own. A class
// holds the first usable type the text gives it; when it gives two, the
// inference refuses the formula, whatever is read here.
template <NodeType node>
struct written_types {
	using tau = tree<node>;
	// edit(x, children, s, i) is the replacement of the cast or shift @p x,
	// whose children are rewritten already: s is the class of x, i that of
	// the operand of the cast or of the amount. It returns x to keep it.
	using edit_t = std::function<tref(tref, trefs&, size_t, size_t)>;

	written_types(tref n, type_scoped_resolver<node>& resolver)
		: n(n), session(resolver.current_types())
	{ walk(n, fresh(), nullptr); }

	// The type of the class @p c, 0 when the text gives none.
	size_t type_of(size_t c) { return types[root(c)]; }

	// The formula with every cast and every shift replaced by @p edit.
	tref rewritten(const edit_t& edit) {
		next = 0;
		return walk(n, fresh(), &edit);
	}

private:
	tref n;
	// The names the resolver holds before the inference begins. A copy:
	// asked for a name it does not hold (type_id_of), it would enter the
	// name in the outermost scope, and what a name first met under a
	// quantifier is typed by depends on the scope it is entered in.
	const subtree_map<node, size_t> session;
	std::vector<size_t> parents, types; // by class, joined ones by the root
	// The classes the walk begins, in its order, which is the same in the
	// walk that reads the types and in the one that rewrites.
	std::vector<size_t> begun;
	size_t next = 0;
	std::map<tref, std::vector<size_t>> bound; // by key, innermost last
	std::map<tref, size_t> unbound;

	size_t new_class() {
		parents.push_back(parents.size()), types.push_back(0);
		return parents.size() - 1;
	}
	size_t fresh() {
		if (next == begun.size()) begun.push_back(new_class());
		return begun[next++];
	}
	size_t root(size_t c) {
		while (parents[c] != c) c = parents[c] = parents[parents[c]];
		return c;
	}
	void give(size_t c, size_t type) {
		if (!type || is_untyped<node>(type) || type_needs_param<node>(type))
			return;
		if (size_t& known = types[root(c)]; !known) known = type;
	}
	void join(size_t a, size_t b) {
		a = root(a), b = root(b);
		if (a == b) return;
		if (a > b) std::swap(a, b);
		parents[b] = a;
		if (!types[a]) types[a] = types[b];
	}
	void bind(tref key) { bound[key].push_back(fresh()); }
	void unbind(tref key) { bound[key].pop_back(); }

	size_t class_of(tref var) {
		tref key = canonize<node>(var);
		if (auto it = bound.find(key);
			it != bound.end() && !it->second.empty())
				return it->second.back();
		auto [it, first] = unbound.try_emplace(key, 0);
		if (first) {
			it->second = new_class();
			if (auto known = session.find(key); known != session.end())
				give(it->second, known->second);
		}
		return it->second;
	}

	// @p x, a part of the class @p s, rewritten by @p edit; without one its
	// types are read and x is returned.
	tref walk(tref x, size_t s, const edit_t* edit) {
		const auto& t = tau::get(x);
		if (t.is(tau::offset)) return x;
		if (t.is(tau::variable)) {
			if (edit) return x;
			const size_t c = class_of(x);
			give(c, get_effective_ba_type<node>(x));
			join(c, s);
			return x;
		}
		const bool cast = t.is(tau::bf_cast);
		const bool shift = (t.is(tau::bf_shl) || t.is(tau::bf_shr))
			&& t.children_size() == 2;
		if (cast || t.is(tau::ba_constant) || t.is(tau::bf_t)
			|| t.is(tau::bf_f))
		{
			if (!edit) give(s, get_effective_ba_type<node>(x));
			if (!cast) return x;
		}
		trefs ch = t.get_children();
		std::vector<tref> keys;
		if (is_logical_or_functional_quant<node>(x)) {
			if (tref key = binder_key<node>(t.first()); key)
				keys.push_back(key);
		} else if (t.is(tau::rec_relation))
			// a definition binds the variables of its head
			for (tref v : tau::get(t.first()).select_all(
				is<node, tau::variable>))
					if (tref key = binder_key<node>(v); key
						&& std::ranges::find(keys, key) == keys.end())
							keys.push_back(key);
		for (tref key : keys) bind(key);
		// a formula and a definition begin a class: the terms of one atom
		// are beside each other under one formula
		size_t inner = s;
		if (cast || t.is(tau::wff) || t.is(tau::rec_relation))
			inner = fresh();
		if (t.is(tau::rec_relation) && !edit)
			give(inner, get_effective_ba_type<node>(t.first()));
		bool changed = false;
		for (size_t i = 0; i < ch.size(); ++i) {
			if (t.is(tau::ref_args) || (shift && i == 1)) inner = fresh();
			if (tref r = walk(ch[i], inner, edit); r != ch[i])
				ch[i] = r, changed = true;
		}
		for (tref key : keys) unbind(key);
		tref r = changed ? tau::get_raw(t.value, ch.data(), ch.size()) : x;
		return edit && (cast || shift) ? (*edit)(r, ch, s, inner) : r;
	}
};

// `bits(x)` is a cast to `bv` of as many bits as x has, and the text gives no
// number: only the type of x does. In an atom the other side may give it as
// well, but `frombits(bits(x))` and `(f32) (bits(x))` have no other side, so
// the width is written here, before the inference, wherever the type of x is
// known (written_types). A `bits(x)` whose x has no known type is left for the
// atom.
template <NodeType node>
tref bits_widths_written(tref n, type_scoped_resolver<node>& resolver) {
	using tau = tree<node>;
	auto open_bits = [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf_cast) && t.value.data == cast_bits
			&& pack_ends_order<node>(t.get_ba_type())
			&& type_needs_param<node>(t.get_ba_type()); };
	if (!n || !tau::get(n).find_top(open_bits)) return n;
	written_types<node> types(n, resolver);
	return types.rewritten([&](tref x, trefs& ch, size_t, size_t inner) {
		if (!open_bits(x)) return x;
		const auto& t = tau::get(x);
		const size_t own = types.type_of(inner);
		const auto w = static_cast<unsigned short>(
			own && !pack_ends_order<node>(own)
				? pack_modular_width<node>(own) : 0);
		if (!w) return x;
		auto sized = pack_type_with_width<node>(t.get_ba_type(), w);
		return !sized ? x : tau::get_raw(t.value.ba_retype(*sized),
			ch.data(), ch.size());
	});
}

// The amount of a shift is a number of its own: a written one, or a value
// that is not signed. Under `overflow on` an atom is one type scope, and
// beside a value whose type is signed (int[n]) the amount would have to be
// signed too. So there an amount of an unsigned type is put under a cast to
// the type of the value shifted, which keeps its bits, and the bits are what a
// shift reads. A type of fewer bits than the amount would keep the low ones
// only, and `x:int[4] >> {16}:bv[8]` would shift by 0; so such an amount is
// first cut down to the width of the value, beyond which every amount shifts
// all bits out. A written amount is a natural number and not one of the type of
// the value: it is cut down likewise, and one that this type does not hold as a
// number (`x:int[3] >> {4}`) is spelled by its bits. A written amount that is
// negative or has a signed type is none, and @p signed_amount receives it; once
// typed here it cannot be told from the others. @p n is changed in shifts of signed
// values only; the type of the value is the one of its atom (written_types).
template <NodeType node>
tref shift_counts_apart(tref n, type_scoped_resolver<node>& resolver,
	tref& signed_amount)
{
	using tau = tree<node>;
	auto is_shift = [](tref x) {
		const auto& t = tau::get(x);
		return (t.is(tau::bf_shl) || t.is(tau::bf_shr))
			&& t.children_size() == 2 && t.get_ba_type() == 0; };
	if (!n || !tau::get(n).find_top(is_shift)) return n;
	// The amount @p k has type @p own, independent of the value of type
	// @p ty. Either type can still be unknown.
	auto apart = [&](tref k, size_t own, size_t ty) -> tref {
		const auto& b = tau::get(k);
		if (!b.is(tau::bf) || b.children_size() != 1) return k;
		const auto& c = b.first_tree();
		// The class gives a complete type only. Even a family written without
		// a width, as in `{2}:int`, settles the reading of the amount.
		if (has_signed_reading<node>(own)
			|| has_signed_reading<node>(get_effective_ba_type<node>(c.get())))
				return signed_amount = k;
		if (own) {
			if (!has_signed_reading<node>(ty)
				|| pack_owner_index<node>(own) != pack_owner_index<node>(ty))
					return k;
			tref amount = tau::trim_right_sibling(k);
			const size_t w = pack_modular_width<node>(ty);
			if (const size_t from = pack_modular_width<node>(own);
				w && from > w)
			{
				std::string bits(from, '0');
				for (size_t i = 0; i < from && (w >> i); ++i)
					if ((w >> i) & 1) bits[from - 1 - i] = '1';
				if (tref most = pack_modular_constant<node>(own, bits); most)
					amount = tau::get(tau::bf, tau::get(tau::bf_min,
						amount, most));
			}
			return tau::get(tau::bf, tau::get_typed(tau::bf_cast,
				amount, ty));
		}
		if (!c.is(tau::ba_constant) || c.data() || !c.has_child()) return k;
		const std::string text = c.first_tree().get_string();
		if (const auto at = text.find_first_not_of(" \t\r\n");
			at != std::string::npos && text[at] == '-')
				return signed_amount = k;
		if (!has_signed_reading<node>(ty)) return k;
		const auto bits = natural_bits::of_numeral(text);
		tref tt = ba_types<node>::type_tree_or_null(ty);
		const size_t w = tt ? pack_type_width<node>(ty, tt).value_or(0) : 0;
		if (!bits || !w) return k;
		// (w bits hold the number w, a signed type of w bits for w > 3 only)
		const size_t amount = std::min(w,
			natural_bits::to_size(*bits).value_or(w));
		const auto digits = natural_bits::of_size(amount);
		if (digits == *bits && digits.size() < w) return k;
		return tau::get(tau::bf, tau::get(c.value, trefs{ tau::get(tau::source,
			digits.size() < w ? std::to_string(amount)
				: "#b" + digits) }));
	};
	written_types<node> types(n, resolver);
	return types.rewritten([&](tref x, trefs& ch, size_t s, size_t amount) {
		if (!is_shift(x)) return x;
		tref k = apart(ch[1], types.type_of(amount), types.type_of(s));
		if (k == ch[1]) return x;
		ch[1] = k;
		return tau::get_raw(tau::get(x).value, ch.data(), ch.size());
	});
}

// Worker of infer_ba_types over a caller-owned @p resolver, so the resolver
// state can be inspected after the inference. @p available_function_symbols
// maps <symbol id, offset arity, argument arity> to the type of a known
// function definition and is extended with the definitions found in @p n.
// Returns the same pair as the public overload.
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> infer_ba_types(tref n,
	std::map<std::tuple<size_t, int_t, int_t>, size_t>& available_function_symbols,
	type_scoped_resolver<node>& resolver,
	const type_inference_options& user_options)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	using scope_error = typename type_scoped_resolver<node>::scope_error;

	LOG_TRACE << "infer_ba_types/n: " << LOG_FM(n);
	LOG_DEBUG << "Inferring the BA types of: " << LOG_FM(n);

	// off for the call, and restored however it ends: an error, or a limit
	// of the command thrown through it
	use_hooks_guard<node> hooks_off(false);

	type_inference_options options = user_options;

	// The variable of a fall or fex whose name clashes is typed under a
	// name of its own; the result and the messages carry the written names.
	std::map<size_t, size_t> written;
	n = second_order::value_names_apart<node>(n);
	n = functional_binders_apart<node>(n, written);
	n = bits_widths_written<node>(n, resolver);
	n = typed_tops_as_constants<node>(n);
	const bool bare_ones = options.diagnostics && writes_bare_one<node>(n);
	// (under `overflow off` an amount is a written number, read as one)
	tref signed_amount = nullptr;
	if (!options.off_state)
		n = shift_counts_apart<node>(n, resolver, signed_amount);
	auto restored = [&written](tref r) {
		return written_names_restored<node>(r, written);
	};
	// Reports the inference error @p e with the written names.
	auto report = [&](auto e) {
		// a width error of `overflow off` names no element
		std::visit([&](auto& x) {
			if constexpr (requires { x.element; })
				x.element = restored(x.element);
			if constexpr (requires { x.other; })
				x.other = restored(x.other);
		}, e);
		inference_error_message<node>(e, options.diagnostics);
	};

	// A reference the grammar put under a `bf_ref` sits in a term position,
	// so its definition is a function definition -- whatever that
	// definition's own head and body look like in isolation. Recording
	// those signatures before the traversal starts means the classification
	// does not depend on whether the definition or its first use is seen
	// first. The type is left untyped: this only settles predicate versus
	// function, the type comes from the definition itself.
	for (tref bf_ref : tau::get(n).select_all(is<node, tau::bf_ref>))
		if (tref ref = unwrap_to_ref<node>(bf_ref); ref)
			available_function_symbols.try_emplace(
				get_function_signature<node>(ref),
				untyped_type_id<node>());
	// The same for a definition whose whole body is a call, `b() := c()`,
	// when b is a function: c is one too.
	{
		const auto rels = tau::get(n).select_all(
			is<node, tau::rec_relation>);
		std::vector<off_signature> heads;
		for (tref rel : rels)
			if (tref h = unwrap_to_ref<node>(tau::get(rel)[0].get()); h)
				heads.push_back(get_function_signature<node>(h));
		for (bool grew = true; grew; ) {
			grew = false;
			// A call without an index of a family that has one, `h(v)`
			// for `h[n](x) := g[n](x)`, is the fixed point of that
			// family (is_functional_ref): called from a term, the
			// family is one of functions, although its own signature
			// has an index and that of the call has none. Not so when
			// `h(x)` has a definition of its own: the call is of it.
			for (const auto& h : heads) {
				const off_signature called{ std::get<0>(h), 0,
					std::get<2>(h) };
				if (std::get<1>(h) > 0
					&& available_function_symbols.contains(called)
					&& std::ranges::find(heads, called) == heads.end()
					&& available_function_symbols.try_emplace(h,
						untyped_type_id<node>()).second)
							grew = true;
			}
			for (tref rel : rels) {
				const auto& t = tau::get(rel);
				tref head = unwrap_to_ref<node>(t[0].get());
				tref body = unwrap_to_ref<node>(t[1].get());
				if (!head || !body || !available_function_symbols.contains(
					get_function_signature<node>(head))) continue;
				if (available_function_symbols.try_emplace(
					get_function_signature<node>(body),
					untyped_type_id<node>()).second) grew = true;
			}
		}
	}

	// Under `overflow on`, the parameter types of the known predicates
	// (type_bare_call_arguments): those the caller gives, those of the
	// definitions in @p n as their heads are written, so that a call met
	// before its definition is typed too (a spec file defines its
	// predicates in any order, and a recurrence's step may call its own
	// family), and each definition's again once it is typed. Under
	// `overflow off` the width rule types a call's arguments by its own
	// record of them (overflow_off_state::params).
	definition_parameter_types predicate_params;
	if (!options.off_state) {
		if (options.definition_parameters)
			predicate_params = *options.definition_parameters;
		for (tref rel : tau::get(n).select_all(is<node, tau::rec_relation>))
			if (!is_functional_relation<node>(rel,
					available_function_symbols))
				if (tref h = unwrap_to_ref<node>(tau::get(rel).first()); h)
					merge_definition_parameters(predicate_params,
						get_function_signature<node>(h),
						off_head_params<node>(h));
	}
	// The arguments that the calls entered and not left yet keep for
	// type_bare_arguments. Of a text at several calls the last one says.
	std::unordered_set<tref> left_arguments;
	auto leave_constant_arguments = [&](tref call) {
		if (options.off_state) return;
		if (tref args = tt(call) | tau::ref_args | tt::ref; args)
			for (tref a : tau::get(args).children()) left_arguments.erase(a);
		if (const auto* params = find_definition_parameters<node>(
			predicate_params, call); params)
				left_arguments.merge(constant_arguments<node>(call, *params));
	};

	subtree_map<node, tref> transformed;
	std::optional<std::variant<inference_error, parse_error,
		incomplete_type_error, scope_error, width_error>> error = std::nullopt;
	// most formulas have no function to look for where a scope closes
	const bool has_functions = tau::get(n).find_top(
		second_order::is_application<node>) != nullptr;
	const bool has_operators = tau::get(n).find_top(
		second_order::is_operator_call<node>) != nullptr;
	// Under `overflow off` its width rule types the operand of a cast
	// (ba_types_inference_off.tmpl.h), and the operand keeps its own width.
	if (!options.off_state)
		if (auto e = type_free_cast_operand_vars<node>(n, resolver); e) {
			error = e.value();
			report(error.value());
		}
	if (signed_amount && !error) {
		error = width_error{ signed_amount_message<node>(signed_amount) };
		report(error.value());
	}

	// The top level terms whose scope is open, innermost last: the bf case
	// of enter_node opens one and that of leave_node closes it.
	trefs open_terms;
	// The predicate call @p call (@p written as written) with its bare 0
	// and 1 arguments and those of constants without a type typed as their
	// parameters, when its definition is known.
	auto type_bare_arguments = [&](tref call, tref written)
		-> std::variant<tref, inference_error, parse_error>
	{
		if (options.off_state) return call;
		const auto* params = find_definition_parameters<node>(
			predicate_params, written);
		if (!params) return call;
		auto typed = type_constant_arguments<node>(resolver, call, written,
			*params, options);
		if (auto c = std::get_if<tref>(&typed); c)
			return type_bare_call_arguments<node>(*c, written, *params);
		return typed;
	};
	// The arguments of applications of functions: unlike those of a call they
	// have the type of the term around them and are typed with it.
	std::unordered_set<tref> application_args;
	// The type @p family, which names only its family and never a pack default,
	// with the parameter of the first operand of @p casts, the casts of a scope,
	// that carries one; @p family where none does.
	auto completed_by_a_cast = [](const auto& casts, size_t family) -> size_t {
		size_t completed = family;
		for (const auto& [cast, cast_type] : casts) {
			if (!type_needs_param<node>(cast_type)) continue;
			size_t operand_type = find_effective_ba_type<node>(
				tau::get(cast).first());
			if (!operand_type) continue;
			// `(int) x:bv[4]`: the width of an operand read otherwise,
			// whose bits the cast keeps
			if (pack_owner_index<node>(completed)
					== pack_owner_index<node>(operand_type)
				&& pack_ends_order<node>(completed)
					!= pack_ends_order<node>(operand_type))
			{
				tref tt = ba_types<node>::type_tree_or_null(operand_type);
				const auto w = tt ? pack_type_width<node>(operand_type, tt)
					: std::nullopt;
				if (w) completed = pack_type_with_width<node>(completed, *w)
					.value_or(completed);
				if (!type_needs_param<node>(completed)) break;
				continue;
			}
			auto unified = unify<node>(completed, operand_type);
			// a cast that does not unify is not the one; an invalid id's
			// report waits for the next boundary
			if (!unified.has_value()) {
				note_pending_failure(std::move(unified));
				continue;
			}
			completed = unified.value();
			if (!type_needs_param<node>(completed)) break;
		}
		return completed;
	};
	// Gives all @p typeables of the innermost scope the type @p type.
	auto type_scope = [&resolver](const typeables_type_id_map<node>& typeables,
		size_t type)
	{
		trefs all;
		for (const auto& [_, of_kind] : typeables)
			for (const auto& [t, __] : of_kind) all.push_back(t);
		std::variant<size_t, inference_error> assigned = type;
		for (tref t : all) {
			assigned = resolver.assign(t, type);
			if (!std::holds_alternative<size_t>(assigned)) break;
		}
		return assigned;
	};
	auto top_level_bf = [&application_args](tref parent) {
		return is_top_level_bf<node>(parent)
			&& !application_args.contains(parent);
	};

	// ---- `overflow off` (ba_types_inference_off.tmpl.h) ----------------
	auto* off = static_cast<overflow_off_state<node>*>(options.off_state);
	// The type a call argument must have: its parameter's, by ref_arg.
	std::map<tref, size_t> arg_required;
	// The heads of the predicate definitions: their arguments are
	// parameters, not arguments of a call.
	std::set<tref> off_head_refs;
	// Whether @p t holds an untyped arithmetic operator: its typing is
	// the first one.
	// The first untyped arithmetic operator (`+ - * / % << >>`, min and
	// max excluded) under @p t, or nullptr: a function definition typed for
	// the first time under `overflow off` may hold none.
	auto untyped_arith_of = [](tref t) {
		return tau::get(t).find_top([](tref x) {
			const auto& xt = tau::get(x);
			return xt.get_ba_type() == 0 && off_detail::is_arith_nt(
				xt.get_type(), tau::bf_add, tau::bf_sub, tau::bf_mul,
				tau::bf_div, tau::bf_mod, tau::bf_shl, tau::bf_shr,
				tau::bf_add, tau::bf_add); // min and max: not refused
		});
	};
	// Under `overflow off` the width rule cannot type arithmetic next to
	// a capture (`$k` as a term of an indexed definition): refused.
	auto off_capture_refused = [](tref n) {
		return width_error{ "under overflow off a capture cannot be a term "
			"of an atom that does arithmetic: `" + off_str<node>(n) + "`. "
			"Name the value instead, or use `overflow on` for this "
			"definition" };
	};
	// A typer over this walk's scopes.
	auto make_typer = [&](bool read_only = false) {
		off_typer<node> ty(resolver, available_function_symbols, *off,
			read_only);
		if (off->final_round && options.use_defaults)
			ty.default_type = options.default_type.value_or(
				tau_type_id<node>());
		return ty;
	};
	// What to do with a term the width rule could not type yet.
	auto off_unresolved = [&](off_typer<node>& ty, tref where) {
		if (off->final_round && (options.use_defaults
			|| ty.arith_unresolved()))
			error = width_error{ ty.undetermined(where) };
		else ++off->pending;
	};
	// Types the atom, argument or term @p n by the width rule, when the
	// walk enters it: no scope of its own is opened for it and its
	// children are not walked.
	auto off_type_leave = [&](tref n, tref parent) {
		const size_t nt = tau::get(n).get_type();
		auto ty = make_typer();
		tref typed = nullptr;
		bool ok = false;
		(void)parent;
		if (nt == tau::bf) {
			std::tie(typed, ok) = ty.type_term(n, 0);
		} else if (nt == tau::ref_arg) {
			size_t required = 0;
			if (auto it = arg_required.find(n); it != arg_required.end())
				required = it->second;
			std::tie(typed, ok) = ty.type_term(tau::get(n).first(),
				required);
			if (ok) typed = tau::get(tau::ref_arg, typed);
		} else std::tie(typed, ok) = ty.type_atom(n);
		if (ty.err) { error = width_error{ *ty.err }; return; }
		if (!ok) { off_unresolved(ty, n); return; }
		if (typed != n) transformed.insert_or_assign(n, typed);
		if (nt == tau::bf) {
			// a term on its own: no formula to make false. Each
			// condition `d != 0` of its divisors, and that of a cast
			// whose type may not hold the number, is decided here. One
			// over a variable, a call or a capture can be false. A
			// closed one is a constant condition, evaluated: false when
			// its divisor computes to 0 (`{2}:bv[3] / ({1}:bv[3] ^
			// {1}:bv[3])`), which no written-zero test sees.
			bool zero = ty.zero_divisor, open = false;
			for (tref g : ty.guards_out) {
				if (tau::get(g).find_top([](tref x) {
					const auto& xt = tau::get(x);
					return xt.is(tau::variable) || xt.is(tau::bf_ref)
						|| xt.is(tau::capture); }))
				{
					open = true;
					continue;
				}
				if (zero) continue;
				// the hooks fold the constant operators and the
				// comparison, once the constants of the Boolean ones
				// are merged and an order of signed or floating-point
				// numbers is read over their bits; a condition they
				// leave open is taken as one that can be false
				use_hooks_guard<node> hooks_on(true);
				const auto low = pack_lower_readings<node>(g);
				const auto& v = tau::get(tau::reget(fuse_constants<node>(
					tau::reget(low.has_value() ? low.value() : g))));
				if (v.equals_F()) zero = true;
				else if (!v.equals_T()) open = true;
			}
			const bool cast = ty.partial_cast && !ty.zero_divisor;
			if (zero) error = width_error{ "`"
				+ off_str<node>(n) + (cast ? "` casts a number to a type "
				"that does not hold it" : "` divides by 0")
				+ ", so it has no value (overflow off)" };
			// a divisor that can be 0: the term has no value there, and
			// alone it has no formula to carry that condition (folded
			// or stored, it would read as a total term)
			else if (open)
				error = width_error{ "`"
				+ off_str<node>(n) + (cast ? "` casts a number to a type "
				"that may not hold it" : "` divides by a term that can be 0")
				+ ", where it has no value; a term on its own cannot say so "
				"(overflow off). Write it inside a formula" };
		} else if (!ty.guards_out.empty()) {
			// keyed by the source occurrence: two different atoms that
			// are typed to one tree do not share their conditions
			auto& gs = off->guards[tau::trim_right_sibling(n)];
			for (tref g : ty.guards_out)
				gs.push_back(condition_of_comparison<node>(g));
		}
	};
	// The type of the value of the term @p b: its own, or that of the
	// first typed member of its top position (Boolean operators keep the
	// type), 0 when none is known.
	std::function<size_t(tref)> result_type_of = [&](tref b) -> size_t {
		const auto& bt = tau::get(b);
		if (size_t ty = bt.get_ba_type(); ty) return ty;
		if (!bt.is(tau::bf) || bt.children_size() != 1) return 0;
		const auto& in = bt.first_tree();
		switch (in.get_type()) {
		case tau::variable: case tau::ba_constant: case tau::bf_t:
		case tau::bf_f: case tau::bf_ref: case tau::bf_cast: {
			size_t ty = get_effective_ba_type<node>(in.get());
			return ty && !type_needs_param<node>(ty) ? ty : 0;
		}
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_neg: case tau::bf_nand: case tau::bf_nor:
		case tau::bf_xnor:
			for (tref c : in.children())
				if (size_t ty = result_type_of(c); ty) return ty;
			return 0;
		case tau::bf_fall: case tau::bf_fex:
			return result_type_of(in.child(in.children_size() - 1));
		default: return 0;
		}
	};
	// The type recorded for the function a call of signature @p sig calls,
	// 0 when none is: an offset-free call of an indexed function
	// recurrence calls its fixed point, which has the recurrence's type
	// (is_functional_ref).
	auto function_type_of = [&](const auto& sig) -> size_t {
		auto typed = [](size_t ty) { return ty && !is_untyped<node>(ty); };
		if (auto f = available_function_symbols.find(sig);
			f != available_function_symbols.end() && typed(f->second))
			return f->second;
		if (std::get<1>(sig) == 0)
			for (const auto& [fs, fty] : available_function_symbols)
				if (std::get<0>(fs) == std::get<0>(sig)
					&& std::get<2>(fs) == std::get<2>(sig)
					&& std::get<1>(fs) > 0 && typed(fty)) return fty;
		return size_t{ 0 };
	};
	// A call with a fallback under `overflow off`: its type is the
	// function's, and the fallback must have it.
	auto off_update_functional_fallback = [&](tref new_n)
		-> std::variant<tref, inference_error, parse_error>
	{
		auto updated = update<node>(resolver, new_n, { tau::ba_constant,
			tau::bf_t, tau::bf_f, tau::variable }, options);
		if (!std::holds_alternative<tref>(updated)) return updated;
		tref u = std::get<tref>(updated);
		auto sym = tt(u) | tau::sym | tt::ref;
		auto ref_args = tt(u) | tau::ref_args | tt::ref;
		auto fallback = tt(u) | tau::fp_fallback | tt::first | tt::ref;
		size_t rt = function_type_of(get_function_signature<node>(u));
		size_t ft = tau::get(fallback).is(tau::bf)
			? result_type_of(fallback) : 0;
		if (rt && ft) {
			auto un = unify<node>(rt, ft);
			if (!un.has_value()) {
				note_pending_failure(std::move(un));
				error = width_error{ "the fallback `" + off_str<node>(fallback)
					+ "` has type " + off_type_name<node>(ft)
					+ ", but the function has type " + off_type_name<node>(rt) };
				return u;
			}
		}
		if (!rt) rt = ft;
		if (!rt) return u;
		if (is<node, tau::ref>(fallback))
			fallback = tau::get_typed(tau::bf,
				tau::get_typed(tau::bf_ref, fallback, rt), rt);
		fallback = tau::get(tau::fp_fallback, fallback);
		return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			tau::get(tau::ref, { sym, ref_args, fallback }), rt), rt);
	};
	// A call standing on its own under `overflow off`: its type is the
	// function's, never one of its arguments'.
	auto off_update_functional_ref = [&](tref new_n)
		-> std::variant<tref, inference_error, parse_error>
	{
		auto updated = update<node>(resolver, new_n, { tau::ba_constant,
			tau::bf_t, tau::bf_f, tau::variable }, options);
		if (!std::holds_alternative<tref>(updated)) return updated;
		size_t rt = function_type_of(get_function_signature<node>(new_n));
		auto u = untype<node>(std::get<tref>(updated));
		return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref, u, rt), rt);
	};
	// The conjuncts `d != 0` of the children of @p n, keyed by the
	// source occurrences (never by a rebuilt tree, which another
	// occurrence can share), go up the source tree to the first formula
	// node, which gets them.
	auto off_place_guards = [&](tref n) {
		if (!off || error || off->guards.empty()) return;
		trefs gs;
		// a child linked to its right sibling is another tref than the
		// child on its own, which the guards are keyed by. An entry is
		// taken, not read: the key is a hash-consed subtree, and an equal
		// occurrence met later (under another binder, where its variables
		// have other widths) brings its own conditions, not these.
		for (tref c : tau::get(n).children())
			if (auto it = off->guards.find(tau::trim_right_sibling(c));
				it != off->guards.end())
			{
				gs.insert(gs.end(), it->second.begin(), it->second.end());
				off->guards.erase(it);
			}
		if (gs.empty()) return;
		tref cur = transformed.contains(n) ? transformed[n] : n;
		if (tau::get(cur).is(tau::wff)) {
			tref w = cur;
			for (tref g : gs) w = tau::build_wff_and(w, g);
			transformed.insert_or_assign(n, w);
		} else {
			auto& v = off->guards[tau::trim_right_sibling(n)];
			v.insert(v.end(), gs.begin(), gs.end());
		}
	};

	// We gather info about types and scopes while entering nodes
	auto enter_node = [&](tref n, tref parent) {
		DBG(assert(n != nullptr);)

		// Stop traversal on error
		if (error) return false;

		// if set to true, we skip traversing the children
		bool skip = false;

		// Get the node type
		auto t = tau::get(n);
		size_t nt = t.get_type();
		// Depoending on the node type...
		switch (nt) {
			case tau::input_def: case tau::output_def: {
				// Samples:
				// i1 : tau = in console
				// o1 : bv[8] = out console
				// ...
				// Extract typed annotation if present and seed resolver with io var type
				{
					auto& io_def = tau::get(n);
					tref io_var_name_child = io_def.first();
					auto io_var = tau::get(tau::variable,
						tau::get(tau::io_var, io_var_name_child));
					auto canonized_io_var = canonize<node>(io_var);
					for (auto c : io_def.get_children()) {
						if (tau::get(c).is(tau::typed)) {
							// A child tref carries its right sibling, the stream,
							// which the registry would keep in the type tree.
							auto type_id = get_ba_type_id<node>(
								tau::trim_right_sibling(c));
							resolver.insert(canonized_io_var);
							// An io var has no merge to complete a bare
							// family from, unlike an atom's cast.
							if (type_needs_param<node>(type_id)) {
								error = incomplete_type_error{n, type_id};
							} else if (auto assigned = resolver.assign(
									canonized_io_var, type_id);
									std::holds_alternative<inference_error>(assigned)) {
								error = std::get<inference_error>(assigned);
							}
							break;
						}
					}
				}
				skip = true; break;
			}
			case tau::rec_relation: {
				// Samples:
				// p(x):sbf := x'    (F) head is typed, body is bf
				// p(x):sbf := q(x)  (F) head is typed, body is ref
				// p(x) := x' ^1:sbf (E) head is untyped, body is bf
				// p(x:sbf) := q(x)  (P) head untyped, body is a ref
				// p(x:sbf) := x = 0 (P) head untyped, body is a wff
				// p(x) := x = 0     (E) x is untyped
				// p(x) := x = 1:sbf (P) x is sbf typed in body
				// ...
				// p(x) := q(x):sbf  (F) x is sbf typed in body
				// p(x, y) := x + y  (F) x and y are typed in body

				// We open a new scope with all the vars in the header.
				auto header_type = has_ba_type<node>(t[0].get())
					? get_effective_ba_type<node>(t[0].get())
					: get_effective_ba_type<node>(t[1].get());
				auto arguments = get_typeable_type_ids_by_type<node>(t[0].get(), { tau::variable });
				if (take_error(error, arguments)) break;
				auto arguments_map = get<typeables_type_id_map<node>>(arguments);
				// Under `overflow off` a function is a Boolean function: one
				// type for its result and its parameters, as under
				// `overflow on`, and it cannot do arithmetic (a present
				// limitation): its definition typed for the first time may
				// hold no `+ - * / % << >>`.
				if (off && is_functional_relation<node>(n,
					available_function_symbols))
					if (tref a = untyped_arith_of(n); a) {
						error = width_error{ "under overflow off a function "
							"cannot do arithmetic (a present limitation): `"
							+ off_str<node>(a) + "` in the definition of `"
							+ off_str<node>(t[0].get()) + "`. Write a "
							"predicate, or the expression in place" };
						break;
					}
				if (is_functional_relation<node>(n, available_function_symbols)) {
					LOG_DEBUG << "Function definition, its head, arguments "
						"and body share one scope: " << LOG_FM(t[0].get());
					take_error(error, open_function_scope<node>(resolver, n,
						arguments_map, header_type, available_function_symbols,
						get_function_signature<node>(t.first())));
					break;
				}
				// Otherwise, we have a predicate relation. We create a new scope
				// with all the variables in the header. Under `overflow off` a
				// head pattern may not divide: a pattern has no formula a
				// condition `d != 0` could go in.
				if (off) if (tref d = t[0].find_top([](tref x) {
						const auto& xt = tau::get(x);
						return xt.get_ba_type() == 0
							&& (xt.is(tau::bf_div) || xt.is(tau::bf_mod)); }); d)
				{
					error = width_error{ "under overflow off a definition head "
						"may not divide: `" + off_str<node>(d) + "` in `"
						+ off_str<node>(t[0].get()) + "`. A pattern has no "
						"formula to say that the divisor is not 0" };
					break;
				}
				if (off) if (tref h = unwrap_to_ref<node>(t[0].get()); h)
					off_head_refs.insert(h);
				open<node>(resolver, arguments_map);
				LOG_DEBUG << "Predicate definition, scope opened for its "
					"head variables: " << LOG_FM(t[0].get());
				break;
			}
			case tau::wff_all: case tau::wff_ex: {
				// Samples:
				// all x:sbf x = 0
				// ex x x = 0:sbf
				//...

				// We open a new scope, we get all the quantified variables,
				// add them to the scope (with the given type if any).
				auto quantified_vars = get_typeable_type_ids_by_type<node>(t.child(0), { tau::variable });
				if (take_error(error, quantified_vars)) break;
				auto quantified_vars_map = std::get<typeables_type_id_map<node>>(quantified_vars);
				// the name of an operator's value has the type of the
				// operator's range, which the formula around may tell:
				// it lives in the scope around, and no other quantifier
				// binds its name (value_names_apart)
				if (second_order::names_value<node>(t.child(0))) {
					take_error(error, insert<node>(resolver,
						quantified_vars_map));
					break;
				}
				if (auto lifted = unify_bound_vars_with_cast_operands<node>(
						t.child(1), quantified_vars_map); lifted) {
					error = lifted.value();
					break;
				}
				open<node>(resolver, quantified_vars_map);
				LOG_DEBUG << "Quantifier scope opened for: "
					<< LOG_FM(t.child(0));
				break;
			}
			case tau::bf: {
				// Be aware that if we have a command with unconnected bf's
				// this would fail.
				//
				// If bf is not a top level one, it must have been treated
				// somewhere else.  We still let traversal descend when the bf
				// contains a bf_cast anywhere below it, so the cast boundary
				// is processed: the cast may sit under an operator
				// (`((bv[16]) x:bv[8]) * y`), not only directly under this bf,
				// and skipping here would leave its operand untyped for the
				// enclosing equation's update to trip over.
				if (!top_level_bf(parent)) {
					bool has_cast = tau::get(n).find_top(
						[](tref c){ return tau::get(c).is(tau::bf_cast); })
						!= nullptr;
					if (!has_cast) { skip = true; break; }
					break; // has cast below: descend but open no resolver scope
				}
				// bf_cast is a type boundary: its operand is typed directly
				// from annotations in on_leave, not via the resolver.
				if (parent && tau::get(parent).is(tau::bf_cast)) break;
				// Under `overflow off` a term with arithmetic, a call or
				// a cast is typed by the width rule. The head and the body of a
				// function definition are not: a function has one type,
				// typed by its own scope below.
				if (off && off_has_arith_or_call<node>(n)
					&& off_has_capture<node>(n)
					&& !(parent && tau::get(parent).is(tau::rec_relation)))
				{
					error = off_capture_refused(n);
					break;
				}
				if (off && !off_has_capture<node>(n)
					&& off_needs_typing<node>(n)
					&& !(parent && tau::get(parent).is(tau::rec_relation)))
				{
					// typed here: a node whose children are skipped is
					// never left
					off_type_leave(n, parent);
					skip = true;
					break;
				}
				// Otherwise the term is a scope of its own, as an atom is
				// (see the atomic-formula case below): its constants are its
				// own, so two arguments of one command may hold one constant
				// with two types (`[x / {0}:sbf, y / {0}:bv[1]]`), while its
				// variables are those of the enclosing scopes. An outermost
				// bf_cast is a member of this scope too: its RESULT must
				// agree with the surrounding term, even though its operand
				// is typed on its own. The bf case of on_leave closes the
				// scope.
				auto typeables = get_scope_typeables<node>(n);
				if (take_error(error, typeables)) break;
				auto typeables_map = std::get<typeables_type_id_map<node>>(typeables);
				open<node>(resolver, {
						typeables_map[tau::ref],
						typeables_map[tau::ba_constant],
						typeables_map[tau::bf_t],
						typeables_map[tau::bf_f],
						typeables_map[tau::bf_cast] });
				open_terms.push_back(n);
				if (take_error(error, insert<node>(resolver, {
						typeables_map[tau::variable] }))) break;
				auto merged_type = merge<node>(resolver, typeables_map);
				if (take_error(error, merged_type)) break;
				// `bits({1.0}:f16)` alone has the type it has in an atom;
				// a term whose casts give none is left as it is written
				if (const size_t resolved = std::get<size_t>(merged_type);
					type_needs_param<node>(resolved))
				{
					const size_t completed = completed_by_a_cast(
						typeables_map[tau::bf_cast], resolved);
					if (!type_needs_param<node>(completed)) {
						merged_type = type_scope(typeables_map, completed);
						if (take_error(error, merged_type)) break;
					}
				}
				// Take type definition due to function symbols into account
				take_error(error, type_by_function_symbol(resolver, available_function_symbols,
						std::get<size_t>(merged_type), typeables_map[tau::ref]));
				break;
			}
			case tau::ref: {
				if (has_functions && second_order::is_application<node>(n)) {
					if (tref args = tt(n) | tau::ref_args | tt::ref; args)
						for (tref a : tau::get(args).children())
							application_args.insert(a);
					break;
				}
				// We skip the traversal if the parent is not a wff_ref or
				// is a functional ref as are treated elsewhere.
				if (parent && is_functional_relation<node>(parent, available_function_symbols)) {
					skip = true; break;
				}
				if (off) {
					// Its arguments are typed by the width rule, each
					// against its parameter's type, not merged with the
					// call: a function's result and parameters may differ.
					auto sig = get_function_signature<node>(n);
					if (auto p = off->params.find(sig); p != off->params.end()
						&& !off_head_refs.contains(n))
						if (tref args = tt(n) | tau::ref_args | tt::ref; args) {
							size_t i = 0;
							for (tref a : tau::get(args).children()) {
								if (i < p->second.size() && p->second[i])
									arg_required[a] = p->second[i];
								++i;
							}
						}
					if (has_fallback<node>(n)) resolver.open();
					break;
				}
				if (has_fallback<node>(n)) {
					// we must deal with it as a rec relation
					auto fallback = tt(n) | tau::fp_fallback | tt::first | tt::ref;
					auto header_type = has_ba_type<node>(n)
						? get_effective_ba_type<node>(n)
						: get_effective_ba_type<node>(fallback);
					auto arguments = get_typeable_type_ids_by_type<node>(n, { tau::variable });
					if (take_error(error, arguments)) break;
					auto arguments_map = std::get<typeables_type_id_map<node>>(arguments);
					// TI-2: a fallback is written at the call site, inside
					// whatever scope encloses the reference, so its
					// annotations have to agree with that scope. Both
					// branches below open a fresh scope -- right for the
					// reference's own arguments, which are treated as a rec
					// relation -- but that let a fallback's `x:sbf` shadow an
					// enclosing `x:bv[8]` instead of conflicting with it, so
					// `all x:bv[8] g(x) fallback x:sbf = 0.` was accepted
					// while the same annotation in a definition body is
					// rejected. Check the fallback against the enclosing
					// scope before the new one hides it.
					if (tref fb = tt(n) | tau::fp_fallback | tt::first | tt::ref; fb) {
						auto fb_types = get_typeable_type_ids_by_type<node>(
							fb, { tau::variable });
						if (take_error(error, fb_types)) break;
						bool conflict = false;
						for (const auto& [_, by_node] : std::get<
							typeables_type_id_map<node>>(fb_types))
						{
							for (const auto& [canonized, tid] : by_node) {
								size_t outer = resolver.type_id_of(canonized);
								if (!outer || !tid
									|| is_untyped<node>(outer)
									|| is_untyped<node>(tid))
										continue;
								auto unified = unify<node>(outer, tid);
								if (unified.has_value())
									continue;
								error = inference_error{ canonized,
									outer, tid,
									std::move(unified).report() };
								conflict = true;
								break;
							}
							if (conflict) break;
						}
						if (conflict) break;
					}
					// A fallback call is also functional when it is an
					// offset-free call to an indexed function recurrence
					// (is_functional_ref's fixpoint-call matching); its own
					// annotations alone cannot tell (is_functional_fallback).
					if (is_functional_fallback<node>(n)
						|| is_functional_ref<node>(n,
							available_function_symbols)) {
						LOG_DEBUG << "Functional call with fallback, typed "
							"as a function definition: " << LOG_FM(n);
						take_error(error, open_function_scope<node>(resolver, n,
							arguments_map, header_type, available_function_symbols));
						break;
					}
					// Otherwise, we have a predicate relation. We create a new scope
					// with all the variables in the header.
					open<node>(resolver, arguments_map);
					leave_constant_arguments(n);
					LOG_DEBUG << "Predicate call with fallback, scope opened "
						"for its arguments: " << LOG_FM(n);
					break;
				}
				if (is_functional_ref<node>(n, available_function_symbols)) {
					auto arguments = get_typeable_type_ids_by_type<node>(n);
					if (take_error(error, arguments)) break;
					auto arguments_map = std::get<typeables_type_id_map<node>>(arguments);
					if (take_error(error, insert<node>(resolver, arguments_map))) break;
					const auto merged_type = merge<node>(resolver, arguments_map);
					if (take_error(error, merged_type)) break;
					// Take type definition due to function symbols into account
					take_error(error, type_by_function_symbol(resolver, available_function_symbols,
							std::get<size_t>(merged_type), arguments_map[tau::ref]));
					break;
				}
				// Anyway, we continue the traversal so that we can treat
				// the ref_args as above, but for those the call types.
				leave_constant_arguments(n);
				break;
			}
			case tau::ref_arg:
				if (application_args.contains(n)) break;
				if (left_arguments.contains(n)) { skip = true; break; }
				[[fallthrough]];
				// This case only happens when we are processing a wff_ref in
				// a formula.
			case tau::bf_eq: case tau::bf_neq: case tau::bf_lteq: case tau::bf_nlteq:
			case tau::bf_gt: case tau::bf_ngt: case tau::bf_gteq: case tau::bf_ngteq:
			case tau::bf_lt: case tau::bf_nlt: case tau::bf_float_test:
			case tau::bf_interval: {
				// Under `overflow off` an argument, and an atom with
				// arithmetic, a call or a cast, is typed by the width rule when
				// it is left.
				if (off && off_has_arith_or_call<node>(n)
					&& off_has_capture<node>(n))
				{
					error = off_capture_refused(n);
					break;
				}
				if (off && !off_has_capture<node>(n)
					&& (nt == tau::ref_arg || off_needs_typing<node>(n)))
				{
					// typed here: a node whose children are skipped is
					// never left
					off_type_leave(n, parent);
					skip = true;
					break;
				}
				// A bf_cast is a type boundary for its OPERAND (typed on
				// its own in the bf on_leave case, never from this scope),
				// but its RESULT is an ordinary member of the atom: the
				// cast node carries its target width from the parser, and
				// is collected here as a typeable of its own (the query is
				// tested before the stop, so the outermost cast is taken
				// and nothing under it is walked). That is what makes
				// `((bv[8]) x:bv[4]) & y:sbf = 0` an incompatible-type
				// error and `(bv[8]) x:bv[4] = y` type y as bv[8], instead
				// of letting a bv/sbf mix through to the solver.
				auto typeables = get_scope_typeables<node>(n);
				if (take_error(error, typeables)) break;
				auto typeables_map = std::get<typeables_type_id_map<node>>(typeables);
				open<node>(resolver, {
						typeables_map[tau::ref],
						typeables_map[tau::ba_constant],
						typeables_map[tau::bf_t],
						typeables_map[tau::bf_f],
						typeables_map[tau::bf_cast] });
				if (take_error(error, insert<node>(resolver, {
						typeables_map[tau::variable]
						}))) break;
				auto merged_type = merge<node>(resolver, typeables_map);
				if (take_error(error, merged_type)) break;
				// A merged type naming only its family needs a parameter
				size_t resolved = std::get<size_t>(merged_type);
				if (type_needs_param<node>(resolved)) {
					const size_t completed = completed_by_a_cast(
						typeables_map[tau::bf_cast], resolved);
					if (type_needs_param<node>(completed)) {
						error = incomplete_type_error{n, resolved};
						break;
					}
					merged_type = type_scope(typeables_map, completed);
					if (take_error(error, merged_type)) break;
				}
				// Take type definition due to function symbols into account
				take_error(error, type_by_function_symbol(resolver, available_function_symbols,
						std::get<size_t>(merged_type), typeables_map[tau::ref]));
				break;
			}
			default:
			// Otherwise, we continue the traversal of children
			// without doing anything special in this node.
			break;
		}

		if (error) report(error.value());

		// Stop traversal on error
		return !error && !skip;
	};

	// Do nothing between nodes
	auto on_between = [&] (tref, tref) {
		// Stop traversal on error
		return !error;
	};

	// We update types (changing nodes while leaving them) while closing scopes
	auto leave_node = [&] (tref n, tref parent) {
		// We use transformed map to update children if they were any changes
		// and add the current node if resulted changed.
		DBG(assert(n != nullptr);)
		// Records the tref @p updated holds as the replacement of @p m when
		// it differs from @p m; false, with `error` set, when it holds an
		// error.
		auto take_update = [&](tref m,
				const std::variant<tref, inference_error, parse_error>& updated) {
			if (take_error(error, updated)) return false;
			if (tref u = std::get<tref>(updated); u != m)
				transformed.insert_or_assign(m, u);
			return true;
		};

		// Stop traversal on error
		if (error) return;
		// Get the node type
		const auto& t = tau::get(n);
		size_t nt = t.get_type();
		// Depoending on the node type...
		switch (nt) {
			case tau::input_def: case tau::output_def: {
				// Strip the typed structural child (type info already seeded in on_enter)
				auto t2 = tau::get(n);
				trefs filtered_ch;
				for (auto c : t2.get_children())
					if (!tau::get(c).is(tau::typed)) filtered_ch.push_back(c);
				if (filtered_ch.size() != t2.get_children().size()) {
					tref new_n = filtered_ch.empty()
						? tau::get(t2.value)
						: tau::get_raw(t2.value, filtered_ch.data(), filtered_ch.size());
					transformed.insert_or_assign(n, new_n);
				}
				break;
			}
			case tau::rec_relation: {
				// We need to adjust the wrapping around refs in the body and
				// the header accordingly.
				auto new_n = update_default<node>(n, transformed);
				// a predicate body that is a bare call is no formula yet:
				// the conditions of the divisions in its arguments wait for
				// the formula update_predicate_rr wraps it in
				trefs body_guards;
				if (off)
					if (auto it = off->guards.find(tau::trim_right_sibling(
						tau::get(n).child(1))); it != off->guards.end())
					{
						body_guards = std::move(it->second);
						off->guards.erase(it);
					}
				const bool functional = is_functional_relation<node>(
					new_n, available_function_symbols);
				auto updated = functional
					? update_functional_rr<node>(resolver, new_n, available_function_symbols, options)
					: update_predicate_rr<node>(resolver, new_n, options);
				if (take_error(error, updated)) break;
				// a later call of this predicate gives a bare 0 or 1 the
				// type inference found for its parameter
				if (!functional && !off)
					if (tref h = unwrap_to_ref<node>(tau::get(
							std::get<tref>(updated)).first()); h)
						merge_definition_parameters(predicate_params,
							get_function_signature<node>(h),
							off_head_params<node>(h));
				if (!body_guards.empty()) {
					tref u = std::get<tref>(updated);
					tref b = tau::get(u).child(1);
					if (tau::get(b).is(tau::wff)) {
						for (tref g : body_guards) b = tau::build_wff_and(b, g);
						updated = tau::get(tau::rec_relation,
							{ tau::get(u).first(), b });
					}
				}
				// the parameter types of a function or predicate, for its
				// calls under `overflow off`
				if (off) if (tref h = unwrap_to_ref<node>(tau::get(
						std::get<tref>(updated)).first()); h)
					off->params.insert_or_assign(
						get_function_signature<node>(h),
						off_head_params<node>(h));
				if (tref u = std::get<tref>(updated); !u) {
					// Never insert a null replacement: the parent's
					// update_default would rebuild with a null child.
					error = parse_error{ .element = n, .type_id = 0,
						.message = "the definition could not be typed" };
					break;
				} else if (u != new_n) transformed.insert_or_assign(n, u);
				LOG_DEBUG << "Definition typed: "
					<< LOG_FM(std::get<tref>(updated));
				if (resolver.close()) {
					error = scope_error{n};
					break;
				}
				break;
			}
			case tau::wff_all: case tau::wff_ex: {
				tref new_n = update_default<node>(n, transformed);
				if (second_order::names_value<node>(
					tau::get(new_n).child(0)))
				{
					// it has no scope to close (see on_enter)
					if (new_n != n) transformed.insert_or_assign(n, new_n);
					break;
				}
				auto updated = update<node>(resolver, new_n, { tau::variable}, options);
				if (!take_update(n, updated)) break;
				// A function has no default algebra: which functions there
				// are, and so the answer, depends on it.
				trefs open;
				if (has_functions) for (tref f : second_order::free_functions<node>(
						tau::get(new_n).child(1)))
					if (resolver.type_id_of(canonize<node>(f))
						== untyped_type_id<node>()) open.push_back(f);
				if (has_operators) for (tref h : second_order::free_operators<
						node>(tau::get(new_n).child(1)))
					if (resolver.type_id_of(canonize<node>(h))
						== untyped_type_id<node>()) open.push_back(h);
				auto unknown = [new_n](tref f) { return parse_error{
					.element = f, .type_id = 0,
					.message = second_order::is_operator_variable<node>(f)
						? second_order::unknown_operator_algebra<node>(f)
						: second_order::unknown_algebra<node>(f, new_n) }; };
				if (const tref v = canonize<node>(tau::get(new_n).child(0));
					std::ranges::any_of(open, [v](tref f) {
						return tau::subtree_equals(canonize<node>(f), v); }))
				{
					error = unknown(v);
					break;
				}
				// Nothing outside its scope can type a bound variable, so
				// one still untyped when the scope closes gets the pack's
				// default type even with defaults off, and so does every free
				// variable unified with it: a later different type is a mismatch.
				// Assigned after the update, the scope's own nodes stay as
				// they are, to be typed with the defaults.
				if (!options.use_defaults) {
					auto bound = get_typeable_type_ids_by_type<node>(
						tau::get(new_n).child(0), { tau::variable });
					if (take_error(error, bound)) break;
					for (const auto& [_, vars] : std::get<typeables_type_id_map<node>>(bound))
						for (const auto& [v, tid] : vars) {
							if (error.has_value()
								|| resolver.type_id_of(v) != untyped_type_id<node>())
								continue;
							auto a = resolver.assign(v, default_type_id<node>());
							if (std::holds_alternative<inference_error>(a))
								error = std::get<inference_error>(a);
						}
					// nor does a function get the default of an element
					for (tref f : open)
						if (!error.has_value() && resolver.type_id_of(
							canonize<node>(f)) != untyped_type_id<node>())
								error = unknown(f);
					if (error.has_value()) break;
				}
				if(resolver.close()) {
					error = scope_error{n};
					break;
				}
				break;
			}
			case tau::ref: {
				if (parent && (is_cli_cmd<node>(parent) || is<node, tau::wff_ref>(parent))) {
					if (has_fallback<node>(n)) {
						// we must deal with it as a rec relation
						// We need to adjust the wrapping around refs in the body and
						// the header accordingly.
						auto new_n = update_default<node>(n, transformed);
						// Same functional test as on_enter: an offset-free
						// fixpoint call to an indexed function recurrence
						// carries no annotation of its own, so it is
						// recognized through the recorded function
						// signatures (is_functional_ref).
						const bool functional = is_functional_fallback<node>(new_n)
							|| is_functional_ref<node>(new_n,
								available_function_symbols);
						if (!functional) {
							auto typed = type_bare_arguments(new_n, n);
							if (take_error(error, typed)) break;
							new_n = std::get<tref>(typed);
						}
						auto updated = functional
							? (off ? off_update_functional_fallback(new_n)
								: update_functional_fallback<node>(resolver, new_n, options))
							: update_predicate_fallback<node>(resolver, new_n, options);
						if (!take_update(n, updated)) break;
						if (resolver.close()) {
							error = scope_error{n};
							break;
						}
						break;
					}
					auto new_n = update_default<node>(n, transformed);
					const bool functional = is_functional_ref<node>(new_n,
						available_function_symbols);
					if (!functional) {
						auto typed = type_bare_arguments(new_n, n);
						if (take_error(error, typed)) break;
						new_n = std::get<tref>(typed);
					}
					auto updated = functional
						? (off ? off_update_functional_ref(new_n)
							: update_functional_ref<node>(resolver, new_n, options))
						: update_predicate_ref<node>(resolver, new_n, parent, options);
					if (!take_update(n, updated)) break;
					break;
				}
				tref new_n = update_default<node>(n, transformed);
				// a predicate definition whose body is one call
				// (`p(x:qlt) := q(x, 0)`): its bare arguments too
				if (parent && is<node, tau::rec_relation>(parent)
					&& tau::get(parent).first() != n
					&& !is_functional_relation<node>(parent,
						available_function_symbols))
				{
					auto typed = type_bare_arguments(new_n, n);
					if (take_error(error, typed)) break;
					new_n = std::get<tref>(typed);
				}
				auto updated = update<node>(resolver, new_n, { tau::variable }, options);
				if (!take_update(n, updated)) break;
				break;
			}
			case tau::ref_arg:
				if (application_args.contains(n)) {
					if (tref u = update_default<node>(n, transformed); u != n)
						transformed.insert_or_assign(n, u);
					break;
				}
				[[fallthrough]];
				// This case only happens when we are processing a wff_ref in
				// a formula.
			case tau::bf_eq: case tau::bf_neq: case tau::bf_lteq: case tau::bf_nlteq:
			case tau::bf_gt: case tau::bf_ngt: case tau::bf_gteq: case tau::bf_ngteq:
			case tau::bf_lt: case tau::bf_nlt: case tau::bf_float_test:
			case tau::bf_interval: {
				// For children whose subtree contains a bf_cast, pick up
				// the pre-typed version from transformed (produced by
				// type_annotated_operands in bf on_leave and propagated up
				// through the intermediate operators).  Leave all other
				// children untouched so update<node> types them from the
				// resolver, avoiding stale entries from earlier scopes.
				//
				// The cast may sit anywhere below the child, not only as
				// its direct wrapper: `((bv[16]) x:bv[8]) * y = z` used to
				// re-walk the untyped operand from this equation's scope,
				// record a null replacement for it (update_ba_constant on a
				// constant the scope never saw) and abort in update_default.
				tref new_n = n;
				{
					const auto& t = tau::get(n);
					auto ch = t.get_children();
					bool changed = false;
					for (auto& c : ch) {
						if (auto it = transformed.find(c); it != transformed.end()) {
							bool child_has_cast = tau::get(c).find_top(
								[](tref x) { return tau::get(x).is(tau::bf_cast); })
								!= nullptr;
							if (child_has_cast) {
								c = it->second;
								changed = true;
							}
						}
					}
					if (changed)
						new_n = tau::get_raw(t.value, ch.data(), ch.size());
				}
				auto updated = update<node>(resolver, new_n, { tau::ref, tau::ba_constant, tau::bf_t, tau::bf_f }, options);
				if (!take_update(n, updated)) break;
				if (resolver.close()) {
					error = scope_error{n};
				}
				break;
			}
			case tau::bf: {
				tref new_n = update_default<node>(n, transformed);
				if (top_level_bf(parent)) {
					if (parent && tau::get(parent).is(tau::bf_cast)) {
						// bf_cast operand: type directly from annotations,
						// not via the resolver, to avoid conflicts with the
						// surrounding context's type scope.
						auto annotated = type_annotated_operands<node>(new_n);
						if (auto pe = std::get_if<parse_error>(&annotated)) {
							error = *pe;
							break;
						}
						tref updated = std::get<tref>(annotated);
						// A variable the annotations left untyped may still
						// be declared by an enclosing binder
						// (`ex x:bv[8] ((bv[16]) x = c)`): take its type from
						// the open scopes. Whatever leaf is still untyped
						// after that is an error here, not an untyped node
						// for the solver to abort on (`(bv[8]) y = c`).
						// Annotations elsewhere in the same operand count
						// too (`fall x:bv[4] x`), then the enclosing scopes.
						// The resolver already holds the cast's own type at
						// this point, even though the bf_cast node itself is
						// not stamped until its own on_leave case runs below.
						size_t cast_type = resolver.type_id_of(canonize<node>(parent));
						subtree_map<node, size_t> known;
						for (tref v : tau::get(updated).select_all_until(
								is<node, tau::variable>, is<node, tau::offset>))
							if (size_t t = tau::get(v).get_ba_type(); t)
								known.insert_or_assign(canonize<node>(v), t);
						for (const auto& [v, t] : resolver.all_types())
							if (t && t != untyped_type_id<node>())
								known.try_emplace(v, t);
						subtree_map<node, tref> retyped;
						tref untyped_leaf = nullptr;
						// An operand is a term of one type: a 0, 1 or
						// constant with no annotation takes the type its
						// other leaves agree on (`(bv[2]) (x:bv[1] * 0)`).
						// A cast inside the operand is such a leaf, of its
						// target type (`(bv[4]) (((bv[2]) x:bv[1]) * 0)`).
						size_t operand_type = 0;
						bool operand_types_agree = true;
						for (tref v : tau::get(updated).select_all_until(
								is<node>({tau::variable, tau::ba_constant,
									tau::bf_t, tau::bf_f, tau::bf_cast}),
								is<node>({tau::offset, tau::bf_cast}))) {
							size_t ty = tau::get(v).is(tau::bf_cast)
								? get_effective_ba_type<node>(v)
								: tau::get(v).get_ba_type();
							if (!ty && tau::get(v).is(tau::variable))
								if (auto it = known.find(canonize<node>(v));
									it != known.end()) ty = it->second;
							if (!ty || is_untyped<node>(ty)
								|| type_needs_param<node>(ty)) continue;
							if (operand_type && operand_type != ty)
								operand_types_agree = false;
							operand_type = ty;
						}
						if (!operand_types_agree) operand_type = 0;
						// Whether a type is of the algebra of the cast's own
						// type (bv[n] and int[n] for `(bv[8])`).
						auto same_family_as_cast = [&](size_t ty) {
							const size_t target = tau::get(parent).get_ba_type();
							if (!target || is_untyped<node>(target)) return false;
							const auto a = pack_owner_index<node>(ty);
							return a && a == pack_owner_index<node>(target);
						};
						// Two leaves of two types are a type error, as
						// outside a cast. A call's arguments have types of
						// their own, so the check does not enter a call.
						tref typed_leaf = nullptr;
						size_t leaf_type = 0;
						for (tref v : tau::get(updated).select_all_until(
								is<node>({tau::variable, tau::ba_constant,
									tau::bf_t, tau::bf_f, tau::bf_cast}),
								is<node>({tau::offset, tau::bf_cast, tau::ref}))) {
							size_t ty = tau::get(v).is(tau::bf_cast)
								? get_effective_ba_type<node>(v)
								: tau::get(v).get_ba_type();
							if (!ty && tau::get(v).is(tau::variable))
								if (auto it = known.find(canonize<node>(v));
									it != known.end()) ty = it->second;
							if (!ty || is_untyped<node>(ty)
								|| type_needs_param<node>(ty)) continue;
							if (!leaf_type) {
								typed_leaf = v, leaf_type = ty;
								continue;
							}
							auto un = unify<node>(leaf_type, ty);
							if (!un.has_value()) {
								error = inference_error{ v, leaf_type, ty,
									std::move(un).report(), typed_leaf };
								break;
							}
						}
						if (error) break;
						// offsets (`i1[t]`) hold untyped index variables
						// that are not terms: never descend into them
						auto untyped_leaves = tau::get(updated).select_all_until(
							[](tref x) {
								const auto& xt = tau::get(x);
								return xt.get_ba_type() == 0
									&& (xt.is(tau::variable) || xt.is(tau::ba_constant)
										|| xt.is(tau::bf_t) || xt.is(tau::bf_f));
							}, is<node, tau::offset>);
						for (tref x : untyped_leaves) {
							if (tau::get(x).is(tau::variable)) {
								if (auto it = known.find(canonize<node>(x));
									it != known.end())
								{
									retyped.insert_or_assign(x,
										update_tref<node>(x, it->second));
									continue;
								}
							}
							if (operand_type && (tau::get(x).is(tau::bf_t)
									|| tau::get(x).is(tau::bf_f))
								&& !get_effective_ba_type<node>(x))
							{
								retyped.insert_or_assign(x,
									update_tref<node>(x, operand_type));
								continue;
							}
							// A constant with no annotation takes that type
							// too (`(bv[16]) (x:bv[8] + { 1 })`), when it is of
							// the cast's family: one of another family is the
							// type error the family check below reports.
							if (operand_type && tau::get(x).is(tau::ba_constant)
								&& !get_effective_ba_type<node>(x)
								&& same_family_as_cast(operand_type))
							{
								tref typed = x;
								if (tau::get(typed).data() == 0) {
									auto parsed = tau::get_ba_constant_from_source(
										tau::get(typed).first_tree().get_string_id(),
										operand_type);
									if (!parsed.has_value() || parsed.value() == nullptr) {
										error = parse_error{ canonize<node>(x),
											operand_type, parse_detail(std::move(parsed)) };
										break;
									}
									typed = parsed.value();
								}
								retyped.insert_or_assign(x,
									update_tref<node>(typed, operand_type));
								continue;
							}
							// A bare 0 that no other leaf types (`(bv[8]) 0`)
							// takes the cast's own width: 0 is 0 at every
							// width, so the cast reads the same either way. A
							// bare 1 is the top of its width and stays an
							// error: `(bv[3]) 1` is 7 from 3 bits and 3 from
							// 2, so it must say its width.
							if (!operand_type && tau::get(x).is(tau::bf_f)
								&& !get_effective_ba_type<node>(x)
								&& cast_type && !is_untyped<node>(cast_type)
								&& !type_needs_param<node>(cast_type))
							{
								retyped.insert_or_assign(x,
									update_tref<node>(x, cast_type));
								continue;
							}
							// Only a leaf whose own annotation needs a param
							// (`x:bv`, `{ 5 }:bv`) may borrow it; an
							// unannotated leaf stays an error below.
							if (cast_type && !is_untyped<node>(cast_type)
									&& !type_needs_param<node>(cast_type)
									&& type_needs_param<node>(get_effective_ba_type<node>(x))) {
								if (tau::get(x).is(tau::variable)) {
									retyped.insert_or_assign(x,
										update_tref<node>(x, cast_type));
									continue;
								}
								if (tau::get(x).is(tau::ba_constant)) {
									tref typed = x;
									if (tau::get(typed).data() == 0) {
										auto parsed = tau::get_ba_constant_from_source(
											tau::get(typed).first_tree().get_string_id(), cast_type);
										if (!parsed.has_value() || parsed.value() == nullptr) {
											error = parse_error{ canonize<node>(x),
												cast_type, parse_detail(std::move(parsed)) };
											break;
										}
										typed = parsed.value();
									}
									if (typed) {
										retyped.insert_or_assign(x,
											update_tref<node>(typed, cast_type));
										continue;
									}
								}
							}
							untyped_leaf = x; break;
						}
						if (error) break;
						if (untyped_leaf) {
							error = inference_error{untyped_leaf,
								tau::get(parent).get_ba_type(),
								untyped_type_id<node>()};
							break;
						}
						if (!retyped.empty()) {
							auto reannotated = type_annotated_operands<node>(
								rewriter::replace<node>(updated, retyped));
							if (auto pe = std::get_if<parse_error>(&reannotated)) {
								error = *pe;
								break;
							}
							updated = std::get<tref>(reannotated);
						}
						// A cast's operand must belong to the same algebra
						// as the cast's own type (e.g. `(bv[8]) x:sbf`,
						// `:tau`, or an uninterpreted constant is a type
						// error HERE, not a solver-side abort); bv[n] and
						// int[n] are one algebra.
						// Leaves under a nested cast belong to that cast's
						// own operand and were checked when its bf was
						// left; a still-untyped ref is left to the
						// definition machinery.
						const size_t target_type = tau::get(parent).get_ba_type();
						const auto target_algebra
							= pack_owner_index<node>(target_type);
						tref foreign = nullptr;
						size_t foreign_type = 0;
						for (tref x : tau::get(updated).select_all_until(
								is<node>({tau::variable, tau::ba_constant,
									tau::bf_t, tau::bf_f, tau::ref}),
								is<node>({tau::offset, tau::bf_cast}))) {
							const size_t t = get_effective_ba_type<node>(x);
							if (t == 0) continue;
							if (target_algebra
								&& pack_owner_index<node>(t) == target_algebra)
									continue;
							foreign = x, foreign_type = t;
							break;
						}
						if (foreign) {
							error = inference_error{foreign, target_type,
								foreign_type};
							break;
						}
						if (updated != new_n) transformed.insert_or_assign(n, updated);
					} else {
						// The term's variables live in the enclosing
						// scopes (insert never puts a new one in the
						// term's own), its constants in its own scope,
						// which wins.
						auto types = resolver.all_types();
						for (auto& [k, t] : resolver.current_types())
							types.insert_or_assign(k, t);
						auto updated = update<node>(resolver, new_n,
							std::set<size_t>{ tau::variable, tau::ba_constant,
								tau::bf_t, tau::bf_f }, types, options);
						if (!take_update(n, updated)) break;
					}
				} else {
					if (new_n != n) transformed.insert_or_assign(n, new_n);
				}
				if (!open_terms.empty() && open_terms.back() == n) {
					open_terms.pop_back();
					if (resolver.close()) error = scope_error{n};
				}
				break;
			}
			case tau::bf_cast: {
				// bf_cast is excluded from is_typeable, so update<node> never
				// retypes it; write back what the atom's scope resolved for
				// it in on_enter.
				tref new_n = update_default<node>(n, transformed);
				size_t resolved = resolver.type_id_of(canonize<node>(n));
				if (resolved && !is_untyped<node>(resolved)
						&& resolved != tau::get(n).get_ba_type())
					new_n = tau::get(tau::get(new_n).value.ba_retype(resolved),
						tau::get(new_n).first());
				if (new_n != n) transformed.insert_or_assign(n, new_n);
				break;
			}
			default: {
				tref new_n = update_default<node>(n, transformed);
				// For the root node, we type untyped variables with the default type.
				if (!parent) {
					auto updated = update<node>(resolver, new_n, { tau::variable }, options);
					if (take_error(error, updated)) break;
					new_n = std::get<tref>(updated);
				}
				if (new_n != n) transformed.insert_or_assign(n, new_n);
				break;
			}
		}

		off_place_guards(n);

		if (error) report(error.value());

		return;
	};

	// Each node is rebuilt from the replacements of its own children only.
	// One subtree can stand in two scopes with two types, as the two x = 0
	// in ex x:tau (x = 0 && (all x:sbf (x = 0))) do. With one map for the
	// whole walk, the replacement of the inner one, recorded last, also
	// replaced the outer one. So each node being visited gets its own map:
	// leave_node sees the map of the node it leaves as transformed, and the
	// node's own replacement then goes to its parent's map. A node whose
	// children enter_node skips gets no leave_node, so it needs no map.
	// After the walk, transformed is the map of the root.
	std::vector<subtree_map<node, tref>> child_maps(1);
	auto on_enter = [&](tref n, tref parent) {
		poll_limits();
		// a node typed as the walk enters it (an atom under `overflow
		// off`) is a replacement among its parent's children
		transformed = std::move(child_maps.back());
		const bool walk = enter_node(n, parent);
		child_maps.back() = std::move(transformed);
		if (!walk) return false;
		child_maps.emplace_back();
		return true;
	};
	auto on_leave = [&](tref n, tref parent) {
		transformed = std::move(child_maps.back());
		child_maps.pop_back();
		leave_node(n, parent);
		if (auto it = transformed.find(n); it != transformed.end())
			child_maps.back().insert_or_assign(n, it->second);
	};

	// Under `overflow off` a round types an atom only with the variable
	// types known when the walk reaches it, and a type learned from a later
	// atom reaches an earlier one only in the next round. A chain of atoms
	// each needing the width of the next (`a = b + 0 && b = c + 0 && ...`,
	// the known one last) then takes one round per atom, each a walk of
	// the whole tree. So, before the walk of a later round, the atoms of the
	// outermost scope are typed to a fixed point on their own: an atom is
	// typed again only when a variable it uses has just got a type, which
	// is what the next rounds would have done one atom at a time. Only the
	// resolver is changed (as the walk does by typing the same atoms, and
	// the variables are annotated from it when the walk ends): the result
	// of a typer is dropped, an error is left to the walk, which reports it
	// (with variable types known sooner, an ill-typed line may report the
	// error of an earlier atom than without the pass).
	auto off_prelearn = [&]() {
		// the atoms the walk types where the global scope is open, in the
		// order of the walk: not those under a binder, a definition, a call
		// or a stream definition, which open scopes of their own
		trefs atoms;
		trefs todo{ n };
		while (!todo.empty()) {
			poll_limits();
			tref x = todo.back();
			todo.pop_back();
			const auto& xt = tau::get(x);
			switch (xt.get_type()) {
			case tau::wff_all: case tau::wff_ex: case tau::rec_relation:
			case tau::ref: case tau::bf: case tau::ref_arg:
			case tau::input_def: case tau::output_def:
				continue;
			case tau::bf_eq: case tau::bf_neq: case tau::bf_lteq:
			case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
			case tau::bf_gteq: case tau::bf_ngteq: case tau::bf_lt:
			case tau::bf_nlt: case tau::bf_interval: case tau::bf_float_test:
				if (off_needs_typing<node>(x) && !off_has_capture<node>(x))
					atoms.push_back(x);
				continue;
			default: break;
			}
			trefs cs;
			for (tref c : xt.children()) cs.push_back(c);
			for (auto c = cs.rbegin(); c != cs.rend(); ++c)
				todo.push_back(*c);
		}
		if (atoms.size() < 2) return;
		// the atoms using each variable
		subtree_map<node, std::vector<size_t>> users;
		for (size_t i = 0; i < atoms.size(); ++i)
			for (tref v : tau::get(atoms[i]).select_all(
					is<node, tau::variable>))
			{
				auto& us = users[canonize<node>(v)];
				if (us.empty() || us.back() != i) us.push_back(i);
			}
		// What the typers note as failed attempts is the walk's to note.
		auto noted = take_pending_report();
		std::vector<size_t> queue(atoms.size());
		for (size_t i = 0; i < queue.size(); ++i) queue[i] = i;
		std::vector<char> queued(atoms.size(), 1), done(atoms.size(), 0);
		// A variable gets a type a few times at most (untyped, a family, a
		// width), so the queue is short; the cap only guards that.
		const size_t cap = 8 * atoms.size() + 64;
		off->log_learned = true;
		off->learned_keys.clear();
		for (size_t h = 0; h < queue.size(); ++h) {
			poll_limits();
			const size_t i = queue[h];
			queued[i] = 0;
			auto ty = make_typer();
			auto typed = ty.type_atom(atoms[i]);
			if (!ty.err && typed.second) done[i] = 1;
			for (tref k : off->learned_keys)
				if (auto it = users.find(k); it != users.end())
					for (size_t j : it->second)
						if (j != i && !done[j] && !queued[j]
							&& queue.size() < cap)
						{
							queued[j] = 1;
							queue.push_back(j);
						}
			off->learned_keys.clear();
		}
		off->log_learned = false;
		(void) take_pending_report();
		note_pending_report(std::move(noted));
	};
	if (off && off->prelearn && !off->final_round && !error) off_prelearn();

	// We visit the tree and return the transformed root if no error happened.
	// If an error happened we return nullptr.
	pre_order<node>(n).visit(on_enter, idni::all, on_leave, on_between);
	if (error) return
		std::pair<tref, subtree_map<node, size_t>>{ nullptr, subtree_map<node, size_t>{} };
	// We add to the transformed map the untyping of the bf_t's and the bf_f's.
	// ...some code here...
	tref new_n = transformed.contains(n) ? transformed[n] : n;

	LOG_DEBUG << "Scopes typed, retyping the operators and references of: "
		<< LOG_VAL(new_n);

	if (new_n == nullptr) return
		std::pair<tref, subtree_map<node, size_t>>{ nullptr, subtree_map<node, size_t>{} };
	auto updated = update<node>(resolver, new_n, { tau::typeable_symbol, tau::bf_ref }, options);
	// a message names the variables as written
	std::visit([&](auto& e) {
		if constexpr (!std::is_same_v<std::decay_t<decltype(e)>, tref>)
			e.element = restored(e.element);
	}, updated);

	if (!std::holds_alternative<tref>(updated)) {
		// Of the kinds updated here, only an arithmetic operator fails:
		// update_arith_symbol, on a type that declares no arith_ops.
		if (auto err = std::get_if<inference_error>(&updated);
			err && options.off_state && is_untyped<node>(err->found))
		{
			// an arithmetic operator nothing typed under `overflow off`
			const std::string msg = "the width of `"
				+ off_str<node>(err->element) + "` is not determined: "
				"write the types of its operands (overflow off)";
			if (options.diagnostics)
				options.diagnostics->error(code::type_error, msg);
			else LOG_ERROR << msg << "\n";
		} else if (auto err = std::get_if<inference_error>(&updated)) {
			auto found_nm = ba_types<node>::name(err->found);
			if (!found_nm.has_value() && options.diagnostics)
				options.diagnostics->append(found_nm.report());
			const std::string msg = no_arithmetic_message<node>(
				found_nm.has_value() ? found_nm.value() : "INVALID");
			if (options.diagnostics)
				options.diagnostics->error(code::type_error, msg,
					{{label::value, truncate_for_message(
						TAU_TO_STR(err->element))}});
			else LOG_ERROR << msg << ", in " << tau::get(err->element) << ".\n";
		} else inference_error_message<node>(std::get<parse_error>(updated),
			options.diagnostics);
		return
			std::pair<tref, subtree_map<node, size_t>>{ nullptr, subtree_map<node, size_t>{} };
	}

	new_n = restored(std::get<tref>(updated));

	// A type whose values are the points of an order that is no Boolean
	// algebra (qlt: one rational each) takes no Boolean operator and no
	// bare 0 or 1. Checked here, before hooks can rewrite `x & x` to `x`.
	if (auto bad = point_type_misuse<node>(new_n)) {
		auto type_nm = ba_types<node>::name(find_ba_type<node>(bad->first));
		const std::string nm = type_nm.has_value() ? type_nm.value()
			: std::string("INVALID");
		const std::string msg = point_type_misuse_message(nm, bad->second,
			pack_type_is_equality_only<node>(
				find_ba_type<node>(bad->first)));
		if (options.diagnostics)
			options.diagnostics->error(code::type_error, msg,
				{{label::value, truncate_for_message(
					TAU_TO_STR(bad->first))}});
		else LOG_ERROR << msg << ", in " << tau::get(bad->first) << ".\n";
		return
			std::pair<tref, subtree_map<node, size_t>>{ nullptr, subtree_map<node, size_t>{} };
	}
	if (auto bad = bare_one_refused<node>(new_n)) {
		if (options.diagnostics)
			options.diagnostics->error(code::type_error, bad->second);
		else LOG_ERROR << bad->second << "\n";
		return
			std::pair<tref, subtree_map<node, size_t>>{ nullptr, subtree_map<node, size_t>{} };
	}
	if (bare_ones) for (const std::string& note : bare_one_notes<node>(new_n))
		if (std::ranges::none_of(options.diagnostics->nodes(),
			[&](const auto& said) {
				return options.diagnostics->str(said.key) == note; }))
					options.diagnostics->warning(note);
	new_n = constants_as_symbols<node>(new_n);

	auto n_global_scope = resolver.current_types();
	// the renamed variables are bound: none belongs to the global scope
	std::erase_if(n_global_scope, [&written](const auto& entry) {
		return written.contains(head_name_sid<node>(entry.first));
	});

	LOG_DEBUG << "BA types inferred: " << LOG_VAL(new_n);
	LOG_TRACE << "infer_ba_types/new_n: " << LOG_VAL(new_n);

	return std::pair<tref, subtree_map<node, size_t>>{ new_n, std::move(n_global_scope) };
}


} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_TYPES_INFERENCE_TMPL_H__
