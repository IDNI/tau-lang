// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_EXTRACTORS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_EXTRACTORS_TMPL_H__

#include <algorithm>
#include <array>
#include <compare>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "tau_tree.h"
#include "definitions.h"
#include "ltl_aba_limits.h"
#include "engine_streams.h"
#include "reset_hooks.h"
#include "union_find.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "extractors"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// various extractors

/** @internal @copydoc get_rr_sig @endinternal */
template <NodeType node>
rr_sig get_rr_sig(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	const tref ref = unwrap_to_ref<node>(n);
	if (!ref) return {};
	const auto r = tt(ref);
	return { tau::get(ref).first_tree().get_string_id(),
		(r | tau::offsets || tau::offset).size(),
		(r | tau::ref_args || tau::ref_arg).size() };
}

// The signatures of the calls in @p n; none when it is null.
template <NodeType node>
std::vector<rr_sig> calls_in(tref n) {
	using tau = tree<node>;
	std::vector<rr_sig> calls;
	if (n) for (tref call : tau::get(n).select_all(is<node, tau::ref>))
		calls.push_back(get_rr_sig<node>(call));
	return calls;
}

// The calls in @p n, also those in its constants of type tau, at any depth, except
// the calls that a constant defines itself. @p all becomes false when it may hold
// others: a source not read yet and a history reference are not looked into.
template <NodeType node>
trefs call_refs_at_any_depth(tref n, bool& all) {
	using tau = tree<node>;
	trefs calls = tau::get(n).select_all(is<node, tau::ref>);
	auto add = [&](const htref& part, const std::vector<rr_sig>& own) {
		if (part) for (tref c : call_refs_at_any_depth<node>(part->get(), all))
			if (!defines_call(own, get_rr_sig<node>(c))) calls.push_back(c);
	};
	for (tref x : tau::get(n).select_all([](tref x) {
		return tau::get(x).is(tau::history) || tau::get(x).is_ba_constant(); }))
	{
		const auto& t = tau::get(x);
		if (t.is(tau::history)) all = false;
		else if (t.data() == 0) all = all && t.children_size() == 0;
		else if (is_spec_type<node>(t.get_ba_type())) with_spec(t, [&](const auto& v) {
			std::vector<rr_sig> own;
			for (const auto& [head, _] : v.nso_rr.rec_relations)
				own.push_back(get_rr_sig<node>(head->get()));
			add(v.term, own);
			add(v.nso_rr.main, own);
			for (const auto& [_, body] : v.nso_rr.rec_relations) add(body, own);
		});
	}
	return calls;
}

// The signatures of these calls.
template <NodeType node>
std::vector<rr_sig> calls_at_any_depth(tref n, bool& all) {
	std::vector<rr_sig> calls;
	for (tref call : call_refs_at_any_depth<node>(n, all))
		calls.push_back(get_rr_sig<node>(call));
	return calls;
}

// The definitions that @p calls reach, each directly or through the body of
// another one: their places in @p defs, in the order they are reached.
// @p calls_of gives the calls of a body. The heads @p local take part
// in the lookup too, but their bodies belong to the text already.
template <NodeType node, typename calls_of_t>
std::vector<size_t> definitions_reached(std::vector<rr_sig> calls,
	const call_definitions<node>& defs, calls_of_t calls_of, const trefs& local)
{
	if (calls.empty() || defs.empty()) return {};
	struct entry { rr_sig sig; size_t at; };
	std::vector<entry> heads;
	heads.reserve(defs.size() + local.size());
	for (size_t i = 0; i < defs.size(); ++i)
		if (tref h = unwrap_to_ref<node>(defs[i].first))
			heads.push_back({ get_rr_sig<node>(h), i });
	const size_t count = heads.size();
	for (tref h : local) heads.push_back({ get_rr_sig<node>(h), defs.size() });
	std::vector<size_t> reached;
	std::set<rr_sig> seen;
	for (size_t i = 0; i < calls.size() && reached.size() < count; ++i) {
		const rr_sig call = calls[i];
		if (!seen.insert(call).second) continue;
		// The first call needs one scan. For more, group the remaining
		// cases by symbol in the same storage, keeping their written order.
		auto cases = std::ranges::subrange(heads);
		if (seen.size() > 1) {
			if (seen.size() == 2) std::ranges::sort(heads, {}, [](const entry& e) {
				return std::pair{ e.sig.name, e.at }; });
			cases = std::ranges::equal_range(heads, call.name, {},
				[](const entry& e) { return e.sig.name; });
		}
		// Only a possible fixed point needs to look past the first match.
		std::optional<rr_sig> family;
		for (auto& [sig, at] : cases) {
			if (at == defs.size() || !defines_call(sig, call)) continue;
			if (!family) family = sig == call ? call : find_called(cases, call);
			if (sig != *family) continue;
			const size_t j = std::exchange(at, defs.size());
			reached.push_back(j);
			for (const rr_sig& c : calls_of(defs[j].second))
				calls.push_back(c);
		}
	}
	return reached;
}

// The heads and the bodies of @p rules.
template <NodeType node>
call_definitions<node> heads_and_bodies(const rewriter::rules& rules) {
	call_definitions<node> defs;
	for (const auto& [head, body] : rules)
		defs.emplace_back(head ? head->get() : nullptr,
			body ? body->get() : nullptr);
	return defs;
}

// Those of @p rules that @p calls reach (definitions_reached), in the order of
// @p rules.
template <NodeType node, typename calls_of_t = decltype(&calls_in<node>)>
rewriter::rules rules_reached(const std::vector<rr_sig>& calls,
	const rewriter::rules& rules, calls_of_t calls_of = &calls_in<node>,
	const trefs& local = {})
{
	auto places = definitions_reached<node>(calls,
		heads_and_bodies<node>(rules), calls_of, local);
	std::ranges::sort(places);
	rewriter::rules reached;
	for (size_t i : places) reached.push_back(rules[i]);
	return reached;
}

/**
 * @brief Classify every io_var in @p fm as input or output by stamping
 * the io_var node's data field: 1 = input, 2 = output, 0 stays as
 * unresolved. Streams registered in @p ctx win; unregistered ones fall
 * back to the name heuristic ('i...'/"this" -> in, 'o...'/"u" -> out).
 * @return @p fm with the stamped io_var nodes substituted in.
 */
template <NodeType node>
tref resolve_io_vars(const io_context<node>& ctx, tref fm) {
	// Classification (public contract): a stream registered in
	// ctx.inputs/outputs wins; otherwise the NAME HEURISTIC applies --
	// first char 'i' or the name "this" -> input; first char 'o' or the
	// name "u" -> output; anything else stays unresolved.
	LOG_TRACE << "resolve_io_vars/fm: " << LOG_FM(fm);
	using tau = tree<node>;
	auto resolve = [&ctx](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::io_var)) return n;
		// The key is built the registrars' way,
		// variable(io_var(var_name)) without the offset, so it
		// equals what add_input_console/add_output_console
		// register. canonize<node>(n) does not fit here: it
		// expects the enclosing `variable` node and returns a bare
		// io_var unchanged, offset subtree and all.
		const tref name = get_var_name_node<node>(n);
		const tref key = name ? tau::get(tau::variable, tau::get(tau::io_var, { name }))
			: canonize<node>(n);
		const size_t direction = ctx.inputs.contains(key) ? 1
			: ctx.outputs.contains(key) ? 2 : io_var_direction<node>(n);
		return direction ? t.replace_value(t.value.replace_data(direction)) : n;
	};
	std::optional<use_hooks_guard<node>> hooks_off;
	if (waits_for_expansion<node>(fm)) hooks_off.emplace(false);
	tref resolved = pre_order<node>(fm).apply_unique(resolve);
	LOG_TRACE << "resolve_io_vars/resolved: " << LOG_VAL(resolved);
	return resolved;
}

/**
 * @brief The streams the main formula of the specification @p written names,
 * as written: each `variable` node that holds one, with its direction
 * (resolve_io_vars). A stream inside a constant (`{ ... }`) is none of them.
 * Beside an entry of a declared function stand its others (add_other_entries).
 *
 * Normalization drops an atom that is true for every value, and its stream
 * with it, which is still a stream of the specification. The hooks are off
 * here for the same reason: giving a stream its direction rebuilds the atom
 * that holds it, and an atom true by itself (`o1[t] <= 1` of a bv[1] o1)
 * would fold.
 */
template <NodeType node>
trefs streams_as_written(const io_context<node>& ctx, tref written) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (written && tau::get(written).is(tau::spec))
		written = tt(written) | tau::main | tt::ref;
	if (!written) return {};
	use_hooks_guard<node> hooks_off(false);
	trefs streams = tau::get(resolve_io_vars<node>(ctx, written)).select_all_until(
		stream_occurrence<node>, is<node, tau::ba_constant>);
	add_other_entries<node>(ctx, streams);
	return streams;
}

/** @internal @copydoc get_rec_relations(io_context<node>&, tref) @endinternal */
template <NodeType node>
rewriter::rules get_rec_relations(io_context<node>& ctx, tref rrs) {
	using tau = tree<node>;
	using tt = tau::traverser;
	rewriter::rules x;
	if (!rrs) return x;
	LOG_TRACE << "get_rec_relations/rrs: " << LOG_FM(rrs);
	auto t = tt(rrs);

	auto resolve_in_formula = [&x, &ctx](tt& t) {
		x.emplace_back(t | tt::first  | tt::handle,
			tau::geth(resolve_io_vars<node>(ctx,
						t | tt::second | tt::ref)));
	};

	if (t.is(tau::rec_relation)) return resolve_in_formula(t), x;
	if (t.is(tau::start)) t = t | tau::spec | tau::definitions;
	else if (t.is(tau::spec))  t = t | tau::definitions;
	t = t || tau::rec_relation;
	for (auto& r : t()) resolve_in_formula(r);

	LOG_TRACE << "get_rec_relations/x: " << LOG_VAL(x);
	return x;
}

/** @internal @copydoc get_rec_relations(tref) @endinternal */
template <NodeType node>
rewriter::rules get_rec_relations(tref rrs) {
	return get_rec_relations<node>(
		*definitions<node>::instance().get_io_context(), rrs);
}

// Effective BA type id of each of @p r's OWN immediate arguments (ref >
// ref_args > ref_arg, one level each way): a recursive descendant search
// would also pick up ref_args belonging to a nested ref used AS one of the
// arguments (e.g. `add(int[0](1), x)`'s `int[0](1)` pattern argument has
// ref_args of its own), inflating the argument count/shape. A ref_arg's
// type lives on its argument variable (ref_arg > bf > variable), not on
// the ref_arg node itself -- see transform_ref_args_to_captures's
// def_transformer, which reads the same t[0][0] for the same reason. A
// non-variable argument (a nested ref, a constant) reads the effective type
// of its own expression node, never a nested call's arguments.
template <NodeType node>
std::vector<size_t> collect_immediate_ref_arg_types(tref r) {
	using tau = tree<node>;
	using tt = tau::traverser;
	std::vector<size_t> types;
	for (tref a : (tt(r) | tau::ref_args || tau::ref_arg).values()) {
		const auto& at = tau::get(a);
		if (at.children_size() == 0) {
			types.push_back(get_effective_ba_type<node>(a));
			continue;
		}
		// A variable can still carry its written annotation.
		if (at[0].children_size() > 0 && at[0][0].is(tau::variable)) {
			types.push_back(get_effective_ba_type<node>(at[0][0].get()));
			continue;
		}
		size_t type = get_effective_ba_type<node>(at[0].get());
		types.push_back(type ? type : get_effective_ba_type<node>(a));
	}
	return types;
}

// The first case names the definition in a call error. A case error
// names the head that first pinned the disputed position, which may be
// a later one. A zero type pins nothing.
template <NodeType node>
struct rr_family_types {
	std::vector<size_t> types;
	trefs pinned_by;
	tref head = nullptr, body = nullptr;
	size_t result = 0;

	tref add(tref h, tref b, bool check_cases) {
		auto args = collect_immediate_ref_arg_types<node>(h);
		if (!head) {
			head = h;
			body = b;
			types = std::move(args);
			if (check_cases) pinned_by.assign(types.size(), h);
			return nullptr;
		}
		if (args.size() != types.size()) {
			if (check_cases) {
				LOG_DEBUG << "Case skipped, its argument count differs "
					"from its family's: " << LOG_FM(h);
			}
			return nullptr;
		}
		for (size_t i = 0; i < args.size(); ++i) {
			if (!args[i]) continue;
			if (!types[i]) {
				types[i] = args[i];
				if (check_cases) pinned_by[i] = h;
			} else if (check_cases && types[i] != args[i]) return pinned_by[i];
		}
		return nullptr;
	}
};

template <NodeType node>
result<bool> case_type_error(tref head, tref expected) {
	result<bool> r;
	return r.with_error(code::type_error,
		"the cases of a recurrence disagree on their argument types; annotate the argument the same way in every case",
		{{label::value, truncate_for_message(TAU_TO_STR(head))},
		 {label::expected, truncate_for_message(TAU_TO_STR(expected))}});
}

// A call whose argument types can never match its definition's
// parameter types is a silent no-op at rule-application time -- the rule
// simply never fires, so `pr2(u) := (u:sbf = 0)` followed by `pr2(z:tau)`
// would echo the call back unexpanded. Functions already
// error on this (their calls unify against the recorded signature type in
// infer_ba_types); predicates have no recorded signature, so their calls
// are checked here instead, where the definitions and every call site are
// both in hand. A parameter has the type that the head of its definition gives
// it. One that the head leaves open takes the type of its calls
// (types_from_calls), and disagrees with none until then. So does an untyped
// term over it or over a name that the body binds, as that one can equal it:
// a command gives the parameter a type before it applies the rule, and is
// checked again. Any other untyped argument, as a stream or a constant, has
// the default type of the pack, and a pairing must be exact. A
// reference matching no definition family is uninterpreted and stays
// legal. Returns true, or a type_error naming the first mismatching call
// in the main formula or a rule body, the definition whose body holds it
// (for a call in a rule body), the definition it calls and both types.
// Definitions that call each other with arguments of the other's types
// (`a[n](x:sbf) := b[n-1](x)` with `b[n](x:tau) := a[n-1](x)`) are such a
// pair, reported before any expansion.
//
// Read the families once, checking the cases before any call. A root
// carries its enclosing rule, or null for the main formula.
template <NodeType node>
result<bool> validate_rr_types_in(const rewriter::rules& rules,
	const std::vector<std::pair<tref, const rewriter::rule*>>& roots,
	bool check_cases)
{
	result<bool> r;
	using tau = tree<node>;
	using tt = typename tau::traverser;
	std::map<rr_sig, rr_family_types<node>> families;
	for (const auto& [head, body] : rules)
		if (tref h = unwrap_to_ref<node>(head->get())) {
			const auto sig = get_rr_sig<node>(h);
			auto& family = families[sig];
			if (!sig.offset_arity) family.result = tau::get(head).get_ba_type();
			if (tref other = family.add(h, body ? body->get() : nullptr, check_cases))
				return case_type_error<node>(h, other);
		}
	if (families.empty()) return r.with_value(true);
	auto open = [](size_t t) { return !t || t == untyped_type_id<node>(); };
	auto norm = [&](size_t t) { return open(t) ? default_type_id<node>() : t; };
	auto type_name = [](size_t t) {
		return type_without_colon(get_ba_type_name<node>(t).value_or("INVALID"));
	};
	auto element = [](tref v) { return tau::get(v).child_is(tau::var_name); };
	// the definition @p head := @p body, as the message names it
	auto definition = [](tref head, tref body) {
		return TAU_TO_STR(head) + " := " + TAU_TO_STR(body);
	};
	// @p caller is the rule whose body holds the calls, or null for the
	// main formula
	auto calls_match = [&](tref root, const rewriter::rule* caller)
		-> bool
	{
		if (!root) return true;
		subtree_map<node, size_t> parameters;
		if (caller) for (tref v : (tt(unwrap_to_ref<node>(caller->first->get()))
			| tau::ref_args || tau::ref_arg || tau::bf || tau::variable).values())
				parameters.emplace(canonize<node>(v), get_effective_ba_type<node>(v));
		const bool leaves_open = std::ranges::any_of(parameters,
			[&](const auto& p) { return open(p.second); });
		tref stale = nullptr;
		for (tref call : tau::get(root).select_all(is<node>({ tau::ref, tau::bf_ref }))) {
			// A stored call can have the right arguments and still
			// expect the old result. Only the wrapper bears that type.
			const auto& t = tau::get(call);
			if (t.is(tau::bf_ref)) {
				if (!caller || stale || !complete_type<node>(t.get_ba_type())) continue;
				const auto it = families.find(get_rr_sig<node>(t.first()));
				if (it != families.end() && complete_type<node>(it->second.result)
					&& t.get_ba_type() != it->second.result) stale = call;
				continue;
			}
			const auto it = find_called(families,
				get_rr_sig<node>(call));
			if (it == families.end()) continue; // uninterpreted
			auto args = collect_immediate_ref_arg_types<node>(call);
			const auto& fs = it->second;
			if (args.size() != fs.types.size()) continue;
			for (size_t i = 0; i < args.size(); ++i) if (open(args[i])) {
				const trefs names = tau::get(tt(call) | tau::ref_args
					| tt::ref)[i].select_top(is<node, tau::variable>);
				const auto v = std::ranges::find_if(names, element);
				if (v == names.end()) continue;
				const auto p = parameters.find(canonize<node>(*v));
				const size_t type = p != parameters.end() ? p->second
					: leaves_open ? size_t{ 0 } : default_type_id<node>();
				args[i] = open(type) ? fs.types[i] : type;
			}
			// Explain the first mismatch and give every correction by its
			// position: the name of an argument in the tree can differ from
			// the one written.
			size_t first = args.size();
			std::string wanted;
			for (size_t i = 0; i < args.size(); ++i) {
				if (open(fs.types[i]) || norm(args[i]) == fs.types[i]) continue;
				if (wanted.empty()) first = i;
				else wanted += ", ";
				wanted += "argument " + std::to_string(i + 1) + " as :"
					+ type_name(fs.types[i]);
			}
			if (wanted.empty()) continue;
			const std::string where = caller
				? "the definition " + truncate_for_message(
					definition(caller->first->get(), caller->second->get()))
					+ " calls "
				: "the call ";
			r.error(code::type_error, where
				+ truncate_for_message(TAU_TO_STR(call))
				+ " with an argument of type " + type_name(norm(args[first]))
				+ " where the definition "
				+ truncate_for_message(definition(fs.head, fs.body))
				+ " takes " + type_name(fs.types[first])
				+ "; the call disagrees with the argument types of its definition and can never match; write " + wanted,
				{{label::value, truncate_for_message(TAU_TO_STR(call))},
				 {label::expected, truncate_for_message(TAU_TO_STR(fs.head))}});
			return false;
		}
		if (stale) {
			const auto sig = get_rr_sig<node>(tau::get(stale).first());
			const std::string name = dict(get_rr_sig<node>(caller->first->get()).name);
			r.error(code::type_error, "the definition of " + name
				+ " was typed with result " + type_name(tau::get(stale).get_ba_type())
				+ " for " + dict(sig.name) + ", which now returns "
				+ type_name(families.at(sig).result) + ". Define " + name + " again");
			return false;
		}
		return true;
	};
	for (const auto& [root, caller] : roots)
		if (!calls_match(root, caller)) return r;
	return r.with_value(true);
}

template <NodeType node>
result<void> validate_recurrence_bodies(const rewriter::rules& rules);

template <NodeType node>
result<bool> validate_rr_types(const rr<node>& defs) {
	result<bool> r;
	TAU_TRY_VOID(validate_recurrence_bodies<node>(defs.rec_relations));
	std::vector<std::pair<tref, const rewriter::rule*>> roots;
	if (defs.main) roots.emplace_back(defs.main->get(), nullptr);
	for (const auto& rel : defs.rec_relations)
		roots.emplace_back(rel.second->get(), &rel);
	return validate_rr_types_in<node>(defs.rec_relations, roots, true);
}

template <NodeType node>
result<bool> validate_rr_call_types_in(const rewriter::rules& rules,
	const std::vector<std::pair<tref, const rewriter::rule*>>& roots)
{
	return validate_rr_types_in<node>(rules, roots, false);
}

// The first argument of the definition head @p head (as written, or wrapped
// by type inference) that is not a parameter, or nullptr when each one is.
// A parameter is a variable, typed or not, a member of one (`x.a`), or a
// pattern capture. A constant (`p(0) := F`), a stream read (`p(o1[0]) :=
// T`), a call or a compound term (`p(x') := T`) is not: it would define the
// function or predicate case by case, and such cases may conflict only
// when a call is evaluated, or describe no function the algebra has at
// all (with a < b < c, no Boolean function has f(a) = f(c) = 0 and
// f(b) = 1).
// Such heads are refused for now; an index (`p[0](x)`, `p[n](x)`) is no
// argument and is not looked at.
template <NodeType node>
tref definition_head_non_parameter(tref head) {
	using tau = tree<node>;
	if (!head) return nullptr;
	tref ref = tau::get(head).is(tau::ref) ? head
		: tau::get(head).find_top(is<node, tau::ref>);
	if (!ref) return nullptr;
	auto parameter = [](tref a) {
		// through the ref_arg and bf wrappers around the argument
		while (a && (tau::get(a).is(tau::ref_arg)
			|| tau::get(a).is(tau::bf)) && tau::get(a).has_child())
				a = tau::get(a).first();
		if (!a) return false;
		const auto& t = tau::get(a);
		return t.is(tau::capture)
			|| (t.is(tau::variable) && t.child_is(tau::var_name));
	};
	for (tref c : tau::get(ref).get_children()) {
		if (!tau::get(c).is(tau::ref_args)) continue;
		for (tref a : tau::get(c).get_children())
			if (!parameter(a)) return a;
	}
	return nullptr;
}

// The error for the argument @p arg of the definition head @p head that
// definition_head_non_parameter found: a user error, naming the head and
// showing the condition form to write instead.
template <NodeType node>
std::string definition_head_non_parameter_message(tref head, tref arg) {
	const std::string h = truncate_for_message(TAU_TO_STR(head));
	const std::string a = truncate_for_message(TAU_TO_STR(arg));
	return "The head " + h + " of a definition has the argument " + a
		+ ", which is not a variable: a definition takes only variables "
		"as its arguments. A head holding a constant, a stream read or "
		"a compound term defines the function or predicate case by "
		"case, and such cases can conflict when they are used or "
		"describe no function at all. Put the condition in the body: "
		"write p(x) := x != 0 instead of p(0) := F and p(x) := T, or "
		"a recurrence with an index, as p[0](x) and p[n](x)";
}

// Checks the definition @p head := @p body before it is registered beside
// the rules @p registered, as the api and the REPL register one: its head
// against the other cases of its recurrence family
// (rr_family_types), and the calls in its body against their
// definitions, this one included (validate_rr_call_types_in). The typed
// parse checks a call to a function of the same offset arity only; this
// checks an offset-free (fixed-point) call to an indexed family and a call
// to a predicate too. A registered rule that the new one takes the place of is
// left out (definitions_beside). Check the scope of temporal operators
// with all the rules in force. Only the new rule is type checked here.
// Existing calls to the new rule are type checked when used (get_nso_rr).
template <NodeType node>
result<bool> validate_new_definition(const rewriter::rules& registered,
	tref head, tref body)
{
	result<bool> r;
	using tau = tree<node>;
	// a head built by hand (api add_definition) is not parsed, where a
	// written one is refused (definition_head_non_parameter)
	if (tref arg = definition_head_non_parameter<node>(head))
		return r.with_error(code::invalid_argument,
			definition_head_non_parameter_message<node>(head, arg),
			{{label::name, truncate_for_message(TAU_TO_STR(head))},
			 {label::value, truncate_for_message(TAU_TO_STR(arg))}});
	rewriter::rules rules = definitions_beside<node>({ head }, registered);
	const rewriter::rule rule{ tau::geth(head), tau::geth(body) };
	if (tref ref = unwrap_to_ref<node>(head); ref) {
		const rr_sig sig = get_rr_sig<node>(ref);
		rr_family_types<node> family;
		// A conflict among old cases is reported when they are used.
		bool consistent = true;
		for (const auto& other : rules)
			if (tref h = unwrap_to_ref<node>(other.first->get());
				h && get_rr_sig<node>(h) == sig && family.add(h, nullptr, true))
			{
				consistent = false;
				break;
			}
		if (consistent)
			if (tref other = family.add(ref, nullptr, true))
				return case_type_error<node>(ref, other);
	}
	rules.push_back(rule);
	// Adding a helper can put an operator in a previously stated rule.
	TAU_TRY_VOID(validate_recurrence_bodies<node>(rules));
	// The check reads only the families a call in the body names: it
	// finds a call's family by its signature, or by its name and argument
	// count. The rules of other names are left out, so a definition costs
	// the calls in its body, not a pass over every registered rule's types.
	std::set<std::pair<size_t, size_t>> called;
	for (tref call : tau::get(body).select_all(is<node, tau::ref>)) {
		const rr_sig sig = get_rr_sig<node>(call);
		called.emplace(sig.name, sig.arg_arity);
	}
	rewriter::rules read;
	if (!called.empty())
		for (const auto& other : rules)
			if (tref h = unwrap_to_ref<node>(other.first->get()); h) {
				const rr_sig sig = get_rr_sig<node>(h);
				if (called.contains({ sig.name, sig.arg_arity }))
					read.push_back(other);
			}
	TAU_TRY(bool call_ok, validate_rr_call_types_in<node>(read,
		{ { body, &rule } }));
	(void)call_ok;
	return r.with_value(true);
}

// Besides the failures documented at the declaration, fails when the cases
// of a recurrence family, or a call and its definition, disagree on their
// argument types (validate_rr_types).
/** @internal @copydoc get_nso_rr(io_context<node>&, tref) @endinternal */
template <NodeType node>
result<rr<node>> get_nso_rr(io_context<node>& ctx, tref ref) {
	result<rr<node>> r;
	using tau = tree<node>;
	using tt = tau::traverser;
	if (!ref) return r.with_error(code::invalid_argument,
		"no expression was given");
	// resolving the I/O variables rebuilds each comparison that reads one
	std::optional<use_hooks_guard<node>> hooks_off;
	if (waits_for_expansion<node>(ref)) hooks_off.emplace(false);
	LOG_TRACE << "get_nso_rr/ref: " << LOG_FM(ref);
	const auto& t = tau::get(ref).is(tau::start) ? tau::get(ref)[0]
						     : tau::get(ref);
	ref = t.get();
	if (t.is(tau::bf) || t.is(tau::wff) || t.is(tau::ref))
		return r.with_value(rr<node>{ {}, tau::geth(ref) });
	if (t.is(tau::rec_relation)) {
		auto rec_only = rr<node>(get_rec_relations<node>(ctx, ref),
			(htref) nullptr);
		TAU_TRY([[maybe_unused]] const bool ok, validate_rr_types<node>(rec_only));
		LOG_TRACE << "get_nso_rr/rec_only: " << LOG_RR(rec_only);
		return r.with_value(std::move(rec_only));
	}

	tref expression = tt(ref) | tau::main | tau::wff | tt::ref;
	if (!expression) expression = tt(ref) | tau::main | tau::bf | tt::ref;
	tref main_fm = resolve_io_vars<node>(ctx, expression);
	if (!main_fm) return r.with_error(code::invalid_argument,
		"the I/O variables of the main formula could not be resolved");

	rewriter::rules rules = get_rec_relations<node>(ctx, ref);
	auto nso_rr = rr<node>(rules, tau::geth(main_fm));
	auto resolved = [&r](const htref& form) {
		for (tref v : tau::get(form).select_all(is<node, tau::io_var>)) {
			if (tau::get(v).data()) continue;
			r.error(code::invalid_argument, "the I/O variable is not defined",
				{{label::name, get_var_name<node>(v)}});
			return false;
		}
		return true;
	};
	if (!resolved(nso_rr.main)) return r;
	for (const auto& rel : nso_rr.rec_relations)
		if (!resolved(rel.second)) return r;
	TAU_TRY([[maybe_unused]] const bool ok, validate_rr_types<node>(nso_rr));
	LOG_TRACE << "get_nso_rr/nso_rr: " << LOG_RR(nso_rr);
	return r.with_value(std::move(nso_rr));
}

/** @internal @copydoc get_nso_rr(tref) @endinternal */
template <NodeType node>
result<rr<node>> get_nso_rr(tref ref) {
	return get_nso_rr<node>(
		*definitions<node>::instance().get_io_context(), ref);
}

// -----------------------------------------------------------------------------

// Explicit-stack pre-order walk along the and/or spine: a DNF's
// or-spine is a left-deep binary chain, so a recursive flatten would
// need one frame per clause and overflow the stack on large inputs
// (GitHub #90), and memoising the leaf list at every spine node would
// be quadratic in the clause count. Leaves are appended left to right with multiplicity preserved (a
// shared or duplicated subtree is spliced in once per occurrence), so
// no memo is needed: the work is linear in the output size.
// The caller chooses which node supplies the operands, or null for a leaf.
template <NodeType node>
static void append_leaves(tref root, trefs& leaves, const auto& branch,
	trefs* inner = nullptr)
{
	trefs stack{ root };
	while (!stack.empty()) {
		const tref m = stack.back();
		stack.pop_back();
		const tref op = branch(m);
		if (!op) {
			leaves.push_back(m);
			continue;
		}
		// The inner spine nodes, for a caller that must recognise
		// them later (the path sweep marks them handled).
		if (inner && m != root) inner->push_back(m);
		// Reversed where they land, so the leftmost child is
		// popped first.
		const size_t start = stack.size();
		for (tref c : tree<node>::get(op).children()) stack.push_back(c);
		std::ranges::reverse(std::span<tref>(stack).subspan(start));
	}
}

/** @internal @copydoc get_leaves(tref, typename node::type, trefs&) @endinternal */
template <NodeType node>
void get_leaves(tref n, typename node::type branch, trefs& leaves,
	trefs* inner)
{
	if (n) append_leaves<node>(n, leaves, [branch](tref m) {
		const auto& t = tree<node>::get(m);
		return t.is(branch) || t.child_is(branch) ? m : nullptr;
	}, inner);
}

/** @internal @copydoc get_leaves(tref, typename node::type) @endinternal */
template <NodeType node>
trefs get_leaves(tref n, typename node::type branch) {
	trefs leaves;
	get_leaves<node>(n, branch, leaves);
	return leaves;
}

/** @internal @copydoc get_dnf_wff_clauses @endinternal */
template <NodeType node>
trefs get_dnf_wff_clauses(tref n) {
	using tau = tree<node>;
	return get_leaves<node>(n, tau::wff_or);
}

/** @internal @copydoc get_dnf_bf_clauses @endinternal */
template <NodeType node>
trefs get_dnf_bf_clauses(tref n) {
	using tau = tree<node>;
	return get_leaves<node>(n, tau::bf_or);
}

/** @internal @copydoc get_cnf_wff_clauses @endinternal */
template <NodeType node>
trefs get_cnf_wff_clauses(tref n) {
	using tau = tree<node>;
	return get_leaves<node>(n, tau::wff_and);
}

/** @internal @copydoc get_cnf_bf_clauses @endinternal */
template <NodeType node>
trefs get_cnf_bf_clauses(tref n) {
	using tau = tree<node>;
	return get_leaves<node>(n, tau::bf_and);
}

// A path forks only at a disjunction reached through conjunctions and
// disjunctions. For a formula !(a || b) stays one formula; in a term a
// complement is pushed in and an xor expanded first, so (a & b)' and a + b
// fork too. Any other node is one conjunct of every path through it, so the
// disjunction of the paths stays equivalent to the expression. Reading and
// removing a path must expose exactly the same forks.
template <NodeType node>
struct path_operations {
	using tau = tree<node>;
	bool term;

	// The nodes a term path is read through; the walk stops at any other node.
	bool enters(tref n) const {
		const auto& t = tau::get(n);
		return term ? t.is(tau::bf) || t.is(tau::bf_and) || t.is(tau::bf_or)
			: t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or);
	}
	bool fork(tref& n) const {
		if (!term) return tau::get(n).is(tau::wff) && tau::get(n)[0].is(tau::wff_or);
		if (!tau::get(n).is(tau::bf)) return false;
		n = apply_xor_def<node>(push_negation_one_in<node, false, true>(n));
		return tau::get(n).child_is(tau::bf_or);
	}
	tref either(tref l, tref r) const {
		return term ? tau::build_bf_or(l, r) : tau::build_wff_or(l, r);
	}
};

// The path the current decisions select: every or-fork (bf_or for a term,
// wff_or outside quantifiers for a formula) is replaced by the branch its
// decision names; a fork met for the first time is pushed as "left".
// nullptr past the end.
template<NodeType node>
tref expression_paths<node>::iterator::operator*() {
	if (!_expr) return nullptr;
	size_t idx = 0;
	const path_operations<node> ops{ tau::get(_expr).is_term() };
	auto select = [&](tref n) {
		// In order to catch chained bf_or we need to loop
		while (ops.fork(n)) {
			// Encounter fork for the first time
			// Go left with save
			if (idx == decisions.size()) decisions.push_back(true);
			n = decisions[idx++] ? tau::get(n)[0].first() : tau::get(n)[0].second();
		}
		return n;
	};
	auto visit = [&](tref n) { return ops.enters(n); };
	tref res = pre_order<node>(_expr).apply(select, visit, identity);
	// Remove dangling decisions
	decisions.resize(idx);
	return res;
}

// Advance to the next path: flip the deepest "left" decision to "right",
// dropping the exhausted "right" ones below it; past the last path the
// iterator becomes end(). Right after an apply() that kept the current
// fork's other branch, it stays put instead.
template<NodeType node>
expression_paths<node>::iterator& expression_paths<node>::iterator::operator++() {
	if (keep_path) {
		keep_path = false;
		return *this;
	}
	while (!decisions.empty() && !decisions.back())
		decisions.pop_back();
	if (!decisions.empty())
		decisions.back() = false;
	else _expr = nullptr; // We have reached the end
	return *this;
}

// Apply f to the current path and erase that path from the expression.
// Returns f's result, or nullptr when f leaves the path unchanged (the
// expression is then kept as is) or the iterator is past the end. The
// erased expression of a single-path expression is 0 (term) or F (formula).
// undo_apply() restores the expression from before this call.
template<NodeType node>
tref expression_paths<node>::iterator::apply(const auto& f) {
	if (!_expr) return nullptr;
	tref path = operator*();
	tref res = f(path);
	// If no change occurs
	if (tau::subtree_equals(res, path)) return nullptr;
	const path_operations<node> ops{ tau::get(_expr).is_term() };
	// Now decisions holds the number of current wff_or occurrences on path
	if (decisions.empty()) {
		// Empty decisions means there is just a single path
		_prev_expr = _expr;
		_expr = ops.term ? tau::_0(find_ba_type<node>(_expr)) : tau::_F();
		return res;
	}
	size_t idx = 0;
	bool removed = false;
	subtree_unordered_set<node> excluded;
	auto remove = [&](tref n) {
		if (removed || !ops.fork(n)) return n;
		DBG(assert(idx < decisions.size());)
		const bool left = decisions[idx++];
		const tref other = left ? tau::get(n)[0].second() : tau::get(n)[0].first();
		// At the last fork keep just the other branch. At earlier
		// forks leave that branch untouched and follow the path.
		if (idx == decisions.size()) {
			// In order to delete the current path
			// we simply exclude it
			removed = true;
			if (left) keep_path = true;
			return other;
		}
		excluded.insert(other);
		return n;
	};
	auto visit = [&](tref n) { return ops.enters(n) && !excluded.contains(n); };
	// Remove path from _expr and return res
	_prev_expr = _expr;
	_expr = pre_order<node>(_expr).apply(remove, visit, identity);
	return res;
}

// Roll back the last apply(): restore the expression saved before the
// path was erased and clear keep_path, so operator++ advances past the
// reinstated path. Only one apply() can be undone -- _prev_expr is a
// single slot, not a history.
template<NodeType node>
void expression_paths<node>::iterator::undo_apply() {
	keep_path = false;
	_expr = _prev_expr;
}

// Iterators are equal iff their expressions are structurally equal and
// their decision vectors agree, with the shorter vector's missing tail
// read as all "left" (true): a fork not yet visited defaults to its
// left branch, so the padded states denote the same path.
template<NodeType node>
bool expression_paths<node>::iterator::operator==(const iterator& other) const {
	if (!tau::subtree_equals(_expr, other._expr)) return false;
	const auto& a = decisions;
	const auto& b = other.decisions;
	const size_t common = std::min(a.size(), b.size());
	for (size_t i = 0; i < common; ++i)
		if (a[i] != b[i]) return false;
	const auto& longer = a.size() > b.size() ? a : b;
	for (size_t i = common; i < longer.size(); ++i)
		if (!longer[i]) return false;
	return true;
}

// Negation of operator==.
template<NodeType node>
bool expression_paths<node>::iterator::operator!=(const iterator& other) const {
	return !(*this == other);
}

// An iterator at the first (leftmost) path of the expression.
template<NodeType node>
expression_paths<node>::iterator expression_paths<node>::begin() const {
	return iterator(_expr);
}

// The past-the-end iterator (null expression).
template<NodeType node>
expression_paths<node>::iterator expression_paths<node>::end() const {
	return iterator(nullptr);
}

// Applies path_transform to every path and returns the disjunction of the
// unchanged remainder and every changed path's result.
template<NodeType node>
tref expression_paths<node>::apply(const auto& path_transform) {
	trefs changes;
	tref res = nullptr;
	for (auto it = begin(); it != end(); ++it) {
		if (tref c = it.apply(path_transform)) changes.push_back(c);
		res = it.get_expr();
	}
	if (tau::get(_expr).is_term()) {
		return tau::build_bf_or(res, tau::build_bf_or(changes,
			find_ba_type<node>(res)));
	} else return tau::build_wff_or(res, tau::build_wff_or(changes));
}

// As apply(path_transform), stopping as soon as callback rejects the
// result built so far; callback is first called with nullptr. Returns the
// last result built (nullptr when callback rejects nullptr or the
// expression is null).
template<NodeType node>
tref expression_paths<node>::apply(const auto& path_transform, const auto& callback) {
	const path_operations<node> ops{ tau::get(_expr).is_term() };
	tref change = ops.term ? tau::_0(find_ba_type<node>(_expr)) : tau::_F();
	tref res = nullptr;
	for (auto it = begin(); callback(res) && it != end(); ++it) {
		if (tref c = it.apply(path_transform)) change = ops.either(change, c);
		res = ops.either(it.get_expr(), change);
	}
	return res;
}

// Applies path_transform to one path at a time and returns the first
// result callback accepts; a rejected change is undone. When no change is
// accepted, returns the expression restored after the last rejected change
// (nullptr when no path changed at all).
template<NodeType node>
tref expression_paths<node>::apply_only_if(const auto& path_transform,
	const auto& callback) {
	const path_operations<node> ops{ _expr && tau::get(_expr).is_term() };
	tref res = nullptr;
	for (auto it = begin(); it != end(); ++it) {
		if (tref c = it.apply(path_transform)) {
			res = ops.either(it.get_expr(), c);
			if (callback(res)) break;
			it.undo_apply();
			res = it.get_expr();
		}
	}
	LOG_TRACE << "apply_only_if/res: " << LOG_VAL(res);
	return res;
}

// -----------------------------------------------------------------------------

/** @internal @copydoc get_ba_type @endinternal */
template <NodeType node>
size_t get_ba_type(tref n) {
	return tree<node>::get(n).get_ba_type();
}

/** @internal @copydoc get_var_name_node @endinternal */
template <NodeType node>
tref get_var_name_node(tref var) {
	using tau = tree<node>;
	typename tau::traverser v(var);
	if (v.is(tau::ba_constant) || v.is(tau::var_name)) return var;
	// Unwrap layers (bf -> variable -> io_var/uconst_name -> var_name)
	// trying each combination until we find var_name or uconst_name
	// Never descend into the offset.
	auto name = [&]() -> tref {
		if (auto n = v | tau::var_name) return n.value();
		if (auto n = v | tau::uconst_name) return n.value();
		return nullptr;
	};
	// Try direct terminal access
	if (tref n = name()) return n;
	// Try unwrapping one layer at a time, checking terminals at each level
	for (auto wrapper : { tau::bf, tau::variable, tau::io_var }) {
		if (auto next = v | wrapper) {
			v = std::move(next);
			if (tref n = name()) return n;
		}
	}
	return nullptr;
}

/** @internal @copydoc get_var_name @endinternal */
template <NodeType node>
const std::string& get_var_name(tref var) {
	tref vn = get_var_name_node<node>(var);
	if (!vn) { static const std::string empty; return empty; }
	return tree<node>::get(vn).get_string();
}

/** @internal @copydoc get_var_name_sid @endinternal */
template <NodeType node>
size_t get_var_name_sid(tref var) {
	tref vn = get_var_name_node<node>(var);
	// The name id is a pool index, handed back as the caller's size_t.
	return vn ? static_cast<size_t>(tree<node>::get(vn).data()) : 0;
}

// The RANGE tests once the endpoints compare. Both the path sweep and
// construction of a formula use them (the sweep stops at a temporal operator).
inline bool tighter(bool upper, std::strong_ordering comparison,
	bool stricter_at_equality = false)
{
	return comparison == 0 ? stricter_at_equality
		: upper ? comparison < 0 : comparison > 0;
}

inline bool range_crosses(std::strong_ordering comparison, bool strict)
{
	return comparison < 0 || (comparison == 0 && strict);
}

// An upper bound is t < cut, a lower one t >= cut. The cut after a
// numeral fits in uint64_t even at the largest node payload. Keep cut 0:
// a past operator of an update can ask about steps before its origin.
struct time_bound {
	tref clock;
	uint64_t cut;
	bool upper;
};

template <NodeType node>
std::optional<time_bound> time_bound_of(tref w) {
	using tau = tree<node>;
	const auto& t = tau::get(w);
	if (!t.is(tau::wff) || !t.child_is(tau::constraint)) return {};
	const auto& op = t[0][0];
	const bool reversed = op[0].is(tau::num);
	const auto& v = op[reversed ? 1 : 0];
	const auto& n = op[reversed ? 0 : 1];
	if (!v.is(tau::ctnvar) || !n.is(tau::num)) return {};
	const bool less = op.is(tau::ctn_lt) || op.is(tau::ctn_lteq);
	if (!less && !op.is(tau::ctn_gt) && !op.is(tau::ctn_gteq)) return {};
	const bool upper = less != reversed;
	const bool strict = op.is(tau::ctn_lt) || op.is(tau::ctn_gt);
	return time_bound{ tau::trim_right_sibling(v.get()),
		n.get_num() + (upper != strict), upper };
}

/** @internal @copydoc condition_of_comparison @endinternal */
template <NodeType node>
tref condition_of_comparison(tref c, bool mark) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	if (!t.is(tau::wff) || t.children_size() != 1) return c;
	const auto& v = t[0].value;
	if (t[0].children_size() == 0 || (v.ext != 0) == mark) return c;
	use_hooks_guard<node> hooks_off(false);
	return tau::get(t.value, tau::get(node(v.nt, v.data, v.term, v.ba_type,
		mark), t[0].get_children()));
}

/** @internal @copydoc is_condition_of_comparison @endinternal */
template <NodeType node>
bool is_condition_of_comparison(tref c) {
	const auto& t = tree<node>::get(c);
	return t.is(tree<node>::wff) && t.children_size() == 1
		&& t[0].value.ext != 0;
}

/** @internal @copydoc conditions_unmarked @endinternal */
template <NodeType node>
tref conditions_unmarked(tref fm) {
	if (!tree<node>::get(fm).find_top(is_condition_of_comparison<node>))
		return fm;
	use_hooks_guard<node> hooks_off(false);
	auto unmarked = [](tref c) {
		return condition_of_comparison<node>(c, false); };
	return post_order<node>(fm).apply_unique(unmarked);
}

// Whether a read in @p fm is weak (is_weak_read).
template <NodeType node>
static bool has_weak_read(tref fm) {
	return tree<node>::get(fm).find_top(is<node, tree<node>::weak_mark>)
		!= nullptr;
}

template <NodeType node>
static bool fixed_before_start(tref v) {
	return is_io_initial<node>(v) && get_io_time_point<node>(v) < 0;
}

// @p fm without the weak marks of its reads.
template <NodeType node>
static tref strip_weak_marks(tref fm) {
	return fm ? strip_weak_marks<node>(fm, [](tref) { return true; }) : fm;
}

/// The one cache `get_free_vars` fills and `cached_free_vars` reads: a node's
/// free variables, swept with the tree. One per node type, created on first
/// use.
template <NodeType node>
free_vars_cache_t<node>& free_vars_cache() {
	static free_vars_cache_t<node>& cache =
		tree<node>::template create_cache<free_vars_cache_t<node>>();
	return cache;
}

/// A `bf`/`wff` wrapper has exactly the free variables of what it wraps, so
/// both are answered under one key: the wrapped node.
template <NodeType node>
tref free_vars_key(tref n) {
	using tau = tree<node>;
	const tau& root = tau::get(n);
	return root.has_child()
		&& !tau::get(root.first()).has_right_sibling() ? root.first() : n;
}

/// The cached free variables of @p n, or null when none are cached: a `find`
/// and nothing else. See the declaration for what it promises.
template <NodeType node>
const trefs* cached_free_vars(tref n) {
	using tau = tree<node>;
	if (!n) return nullptr;
	if (typename node::type nt = tau::get(n).get_type();
		nt != tau::bf && nt != tau::wff) return nullptr;
	free_vars_cache_t<node>& free_vars_map = free_vars_cache<node>();
	const auto it = free_vars_map.find(free_vars_key<node>(n));
	return it == free_vars_map.end() ? nullptr : &it->second;
}

/**
 * @brief The free variables of @p n, which must be a `bf` or `wff` node.
 *
 * A variable bound by an enclosing quantifier is not free, and an offset
 * inside an io_var (`x[t]`, `x[t-1]`) is not an occurrence at all.
 *
 * The answer is sorted by `subtree_less`, deduplicated and right-sibling
 * trimmed. It is a reference into a cache that `bintree<node>::gc()` rebuilds,
 * so it must not be held across a collection.
 */
template <NodeType node>
const trefs& get_free_vars(tref n) {
	using tau = tree<node>;

	static const trefs no_free_vars{};

	if (!n) return no_free_vars;
	if (typename node::type nt = tau::get(n).get_type();
		nt != tau::bf && nt != tau::wff) return no_free_vars;

	free_vars_cache_t<node>& free_vars_map = free_vars_cache<node>();
	const tref key = free_vars_key<node>(n);
	if (auto it = free_vars_map.find(key); it != free_vars_map.end())
		return it->second;

	LOG_TRACE << "get_free_vars/n: " << LOG_FM(n);
	// A binder removes its bound variable before any enclosing scope sees
	// the result, so a subtree's free variables depend on nothing outside it
	// and every subtree can be cached on its own.
	//
	// Every set below -- cached, under construction, or returned -- carries
	// the shape of the answer: trimmed, sorted by `subtree_less` and
	// deduplicated. That one shape lets a cached set be returned as it is
	// and two sets be combined by a linear merge.

	// What the subtrees of the node being computed contribute: single
	// variables in `loose`, whole sets in `parts`. Both are stacks shared by
	// the walk -- a node notes where its own entries start and truncates
	// back to there when done -- so only a node that owns a cache entry
	// allocates.
	// One record per node that changes the chain its children see: an owner
	// (which opens its own chain, or none for a binder) and any node with
	// several children that ends an open chain. Wrappers, links and atoms
	// push none, so the top frame is always the nearest such ancestor. An
	// owner also records where its own contributions begin. `up` pops a
	// frame exactly when it reaches the node that pushed it.
	struct frame {
		tref at;
		size_t chain;
		size_t lmark;
		size_t mark;
		bool owns;
	};
	// The walk's working storage, lent from a thread-local spare and given
	// back on exit, so that a call on a warm thread allocates none of it.
	// Taken by move rather than shared: a nested call -- get_free_tau_vars
	// computes through this function -- finds the spare empty and works on
	// storage of its own.
	struct workspace {
		trefs loose;
		std::vector<const trefs*> parts;
		std::vector<frame> frames;
		// A flat table cleared by a generation bump, so a link costs no
		// allocation and clearing costs no pass (tree_traversals.tmpl.h).
		subtree_seen<node> opened;
		void clear() {
			loose.clear(), parts.clear(), frames.clear(), opened.clear();
		}
	};
	static thread_local workspace spare;
	workspace ws = std::move(spare);
	ws.clear();
	struct give_back {
		workspace& to;
		workspace& from;
		~give_back() { to = std::move(from); }
	} giver{ spare, ws };
	trefs& loose = ws.loose;
	std::vector<const trefs*>& parts = ws.parts;
	// Chain links already taken apart (see `down`). A link reached again
	// is computed as a node of its own, so a subformula that several
	// branches of the DAG reach is taken apart only once.
	subtree_seen<node>& opened = ws.opened;
	// Lambdas rather than `tau::subtree_less` itself, which would reach the
	// algorithms below as a function pointer and never inline.
	auto less = [](tref a, tref b) { return tau::subtree_less(a, b); };
	auto equal = [](tref a, tref b) { return tau::subtree_equals(a, b); };
	// No node carries this type, so it stands for "no chain open".
	static constexpr size_t no_chain = static_cast<size_t>(-1);
	// The union of two sets that already carry the shape above.
	auto merged = [less](std::span<const tref> a, const trefs& b) {
		trefs out;
		out.reserve(a.size() + b.size());
		std::set_union(a.begin(), a.end(), b.begin(), b.end(),
			std::back_inserter(out), less);
		return out;
	};
	// Everything collected since the two marks, as one set in the shape
	// above. The largest set is merged in rather than sorted with the rest,
	// so one big set meeting a few variables costs a single pass over the
	// big one.
	auto combine = [&](size_t lmark, size_t mark) -> trefs {
		// Two sets and nothing loose: a connective just above the atoms,
		// which is most of them. The rest of this serves the chains.
		if (lmark == loose.size() && mark + 2 == parts.size())
			return merged(*parts[mark], *parts[mark + 1]);
		// One subformula reached through several branches of the DAG is
		// one cached vector, so identical sets are merged once. The pass
		// is over pointers, not variables.
		const auto from = parts.begin()
			+ static_cast<std::ptrdiff_t>(mark);
		std::sort(from, parts.end(), std::less<>{});
		parts.erase(std::unique(from, parts.end()), parts.end());
		// The loose variables and every set but the largest are sorted
		// together, and the largest is then merged into them. They are
		// gathered in the node's own range of `loose`, which is truncated
		// when it closes anyway, so only the answer is allocated.
		size_t big = mark;
		for (size_t i = mark + 1; i < parts.size(); ++i)
			if (parts[i]->size() > parts[big]->size()) big = i;
		for (size_t i = mark; i < parts.size(); ++i)
			if (i != big) loose.insert(loose.end(), parts[i]->begin(),
				parts[i]->end());
		const auto first = loose.begin()
			+ static_cast<std::ptrdiff_t>(lmark);
		std::sort(first, loose.end(), less);
		loose.erase(std::unique(first, loose.end(), equal), loose.end());
		if (mark == parts.size()) return trefs(first, loose.end());
		if (first == loose.end()) return *parts[big];
		return merged(std::span<const tref>(loose).subspan(lmark), *parts[big]);
	};
	std::vector<frame>& frames = ws.frames;
	// A sentinel below every frame: no chain is open above the key, and no
	// node is null, so `up` never matches it.
	frames.push_back({ nullptr, no_chain, 0, 0, false });
	// Pre-order: records what @p m contributes and says whether to descend.
	// The walk builds no node, so the polls of the tree store never reach
	// it: it polls the limits of the command itself (a deep formula, or one
	// walked under --time-limit). The traversal keeps its own stack and its
	// buffers and this walk's workspace are given back on an unwinding.
	auto down = [&](tref m, tref parent) -> bool {
		poll_limits();
		const tau& t = tau::get(m);
		const size_t chain = frames.back().chain;
		// One switch on the type: the branches below are exclusive, and
		// which one a node takes is decided by its type alone.
		switch (static_cast<size_t>(t.get_type())) {
		case tau::variable:
		case tau::capture:
			// A binder's children are its bound variable and its body, in
			// that order (build_binder, tau_tree_builders.tmpl.h). The
			// variable contributes nothing of its own; the occurrences of
			// it the body contributes are removed when the binder closes.
			if (parent && m == tau::get(parent).first()
				&& is_logical_or_functional_quant<node>(parent))
				return false;
			// Not descending: an offset under a variable (`x[t-1]`) is
			// not a free occurrence.
			loose.push_back(tau::trim_right_sibling(m));
			return false;
		case tau::BDD_ID: {
			// A BDD-backed term holds its variables in the BDD, not in
			// the tree. `U` is keyed by the id the `BDD_ID` node carries
			// (tau_bdd.h), and get_free_tau_vars returns them in the shape
			// above.
			const auto& bdd_u = tau_term_bdd_handle<node>::U;
			if (auto it = bdd_u.find(tau_term_bdd_handle<node>::key_of(m));
				it != bdd_u.end())
			{
				const trefs& fv = tau_term_bdd_handle<node>
					::get_free_tau_vars(it->second.get().b);
				if (!fv.empty()) parts.push_back(&fv);
			}
			return false;
		}
		// The nodes that own a cache entry: connectives, which form the
		// chains, and binders, which close a scope. Term connectives
		// (`bf_and`, `bf_or`) count like the formula ones.
		case tau::wff_and: case tau::wff_or:
		case tau::bf_and: case tau::bf_or:
		case tau::wff_all: case tau::wff_ex:
		case tau::bf_fall: case tau::bf_fex:
			if (auto it = free_vars_map.find(m); it != free_vars_map.end()) {
				if (!it->second.empty()) parts.push_back(&it->second);
				return false;
			}
			// A link of the chain contributes its operands instead of a
			// set of its own, so the whole of `a && (b && (c && ...))` --
			// or any tree of `&&` -- is merged in one go, not per link.
			// It owns no frame: its operands belong to the node that does,
			// and they see the same chain.
			if (t.is(chain) && !opened.contains(m)) {
				opened.insert(m);
				return true;
			}
			// A binder opens a fresh scope, which no chain crosses into.
			frames.push_back({ m, is_logical_or_functional_quant<node>(m)
					? no_chain : static_cast<size_t>(t.get_type()),
				loose.size(), parts.size(), true });
			return true;
		default:
			// Any other node contributes what its children do. Any node
			// with a single child passes an open chain through -- a
			// wrapper, but a negation or a temporal operator too, none of
			// which change which variables are free. A node with several
			// children ends the chain, which is the one case that needs
			// recording.
			if (chain != no_chain && t.has_child()
				&& tau::get(t.first()).has_right_sibling())
				frames.push_back({ m, no_chain, 0, 0, false });
			return true;
		}
	};
	// Post-order: closes the frame @p m opened, and stores its answer.
	auto up = [&](tref m) {
		if (frames.back().at != m) return;
		const frame f = frames.back();
		frames.pop_back();
		if (!f.owns) return;
		trefs result = combine(f.lmark, f.mark);
		if (is_logical_or_functional_quant<node>(m)) {
			const tref bound = tau::get(m).first();
			DBG(assert(is_var_or_capture<node>(bound));)
			if (auto it = std::lower_bound(result.begin(), result.end(),
					bound, less);
				it != result.end() && tau::subtree_equals(*it, bound))
				result.erase(it);
		}
		loose.resize(f.lmark), parts.resize(f.mark);
		const trefs& published = free_vars_map.emplace(
			m, std::move(result)).first->second;
		if (!published.empty()) parts.push_back(&published);
	};
	pre_order<node>(key).visit(down, all, up);
	DBG(assert(frames.size() == 1);)
	// A cacheable key has already stored its own answer above. A key that
	// collected one whole set and no loose variable -- an equation over a
	// single term, say -- is that set. Anything else is the union of what
	// was collected, which is stored under the key.
	const trefs& fv = [&]() -> const trefs& {
		if (auto it = free_vars_map.find(key); it != free_vars_map.end())
			return it->second;
		if (loose.empty()) {
			if (parts.empty()) return no_free_vars;
			if (parts.size() == 1) return *parts.front();
		}
		return free_vars_map.emplace(key, combine(0, 0)).first->second;
	}();
	LOG_TRACE << "get_free_vars/fv: " << LOG_VAL(fv);
	DBG(assert(std::is_sorted(fv.begin(), fv.end(), tau::subtree_less));)
	return fv;
}

/**
 * @internal
 * @brief Partition formulas into connected components under shared
 * variables: two formulas land in the same group iff they are linked by a
 * chain of formulas each pair of which has a variable of @p vars in common.
 *
 * This is the factorization behind GitHub #72/#82: for a conjunction whose
 * conjuncts have pairwise disjoint variable support, `ex X (A(X1) && B(X2))`
 * with `X1`, `X2` disjoint is `ex X1 A && ex X2 B`, so each group can be
 * decided on its own instead of feeding the whole conjunction to one Boole
 * decomposition (a 2^N Shannon expansion when nothing is shared).
 * @param fms Formulas to group (order preserved within and across groups:
 *        groups are emitted in order of their first member).
 * @param vars Variables that count as links, in any order; a formula
 *        containing none of them forms a singleton group.
 * @return The groups, each a non-empty subsequence of @p fms.
 * @endinternal
 */
template <NodeType node>
std::vector<trefs> group_by_shared_vars(const trefs& fms, const trefs& vars) {
	index_groups joined(fms.size());
	// Membership by content, not a binary search: callers hand in e.g. a
	// quantifier block in binder order, which is not sorted.
	const subtree_unordered_set<node> links(vars.begin(), vars.end());
	subtree_unordered_map<node, size_t> first_owner;
	for (size_t i = 0; i < fms.size(); ++i)
		for (tref v : get_free_vars<node>(fms[i]))
			if (links.contains(v)) joined.join_by(first_owner, v, i);
	return joined.split(fms);
}

/**
 * @brief Collect the free `variable` nodes of @p expression in order of
 * first appearance (pre-order), without duplicates and, unlike
 * get_free_vars, unsorted and without captures. Occurrences bound by a
 * logical or functional quantifier in scope are skipped, and `bf_ref`
 * subtrees are not entered.
 */
template <NodeType node>
trefs get_free_vars_appearance_order(tref expression) {
	using tau = tree<node>;
	std::multiset<tref, subtree_less<node>> scoped;
	trefs free_vars;
	auto f = [&scoped, &free_vars](tref n) {
		// If encounter of non-scoped and new variable, add to free_vars
		if (tau::get(n).is(tau::variable)) {
			if (!scoped.contains(n) && !subtree_vec_contains<node>(free_vars, n))
				free_vars.push_back(n);
			return false;
		} else if (tau::get(n).is(tau::bf_ref)) return false;
		// If encounter of quantifier, add quantified variable to scoped
		if (is_logical_or_functional_quant<node>(n)) scoped.insert(tau::trim(n));
		return true;
	};
	auto up = [&scoped](tref n) {
		// If quantifier is encountered, remove quantified variable from scoped
		if (is_logical_or_functional_quant<node>(n)) {
			// One entry per closing quantifier: erase-by-key on a
			// multiset drops EVERY equal entry, which under a
			// same-name nested binder would also unbind the outer
			// scope.
			auto it = scoped.find(tau::trim(n));
			if (it != scoped.end()) scoped.erase(it);
		}
	};
	// Every occurrence is walked, not every distinct node: `scoped` holds
	// the binders entered on the way down, so what a variable contributes
	// depends on where it sits. The result is deduplicated by the
	// `subtree_vec_contains` test above instead.
	pre_order<node>(expression).visit(f, all, up);
	return free_vars;
}

// A formula "has a temporal variable" if it contains ANY io_var (including
// constant positions) or, when no io_var exists, a constraint flag.
template <NodeType node>
bool has_temp_var(tref fm) {
	using tau = tree<node>;
	// any input/output stream is a temporal variable, also constant positions
	return tau::get(fm).find_top([](tref x) {
		return is<node>(x, { tau::io_var, tau::constraint }); }) != nullptr;
}

// A fixed read needs no start guard. When a call moves, temporal
// operators in its body also need the step of the call.
template <NodeType node>
static bool reads_the_step(tref fm, bool count_operators = false) {
	return tree<node>::get(fm).find_top([count_operators](tref n) {
		return is_relative_read<node>(n) || is<node, tree<node>::constraint>(n)
			|| (count_operators && is_temporal_quantifier<node>(n));
	}) != nullptr;
}

/** @internal @copydoc free_variable_names @endinternal */
template <NodeType node>
std::vector<std::string> free_variable_names(tref fm) {
	using tau = tree<node>;
	std::vector<std::string> names;
	if (!fm) return names;
	const tau& f = tau::get(fm);
	if (f.is(tau::offsets)) return names;
	if (!f.is(tau::bf) && !f.is(tau::wff)) {
		// a reference, its arguments, or a node above them
		for (tref c : f.children())
			for (auto& n : free_variable_names<node>(c))
				names.push_back(std::move(n));
	} else {
		// the names that occur outside the offsets of a call
		std::set<std::string> outside;
		auto visit = [&outside](tref n) {
			const tau& t = tau::get(n);
			if (t.is(tau::offsets)) return false;
			if (!t.is(tau::variable)) return true;
			outside.insert(get_var_name<node>(n));
			return false;
		};
		pre_order<node>(fm).visit_unique(visit);
		for (tref v : get_free_vars<node>(fm)) {
			const tau& t = tau::get(v);
			if (!t.is(tau::variable) || t.child_is(tau::io_var)
				|| t.child_is(tau::uconst_name)) continue;
			const std::string& name = get_var_name<node>(v);
			// `:p.a` and `ns:p.a` are members of the flattened
			// constants <:p> and <ns:p>: a variable's name has no `:`
			if (name.empty() || name.find(':') != std::string::npos
				|| !outside.contains(name)) continue;
			// `x.a` is a member of the flattened tuple variable x
			names.push_back(name.substr(0, name.find('.')));
		}
	}
	// by name, so that a message naming them depends on the text alone
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	return names;
}

/** @internal @copydoc spec_free_variable_names @endinternal */
template <NodeType node>
std::vector<std::string> spec_free_variable_names(tref spec,
	const std::vector<std::pair<tref, tref>>& defs)
{
	return variables_as_written<node>(spec, defs).names;
}

// Only the outer definitions belong to the text. A command names a
// definition by its reference, while a variable check needs the whole head.
template <NodeType node>
call_definitions<node> stated_definitions(const trefs& defs, bool refs) {
	using tau = tree<node>;
	call_definitions<node> out;
	for (tref d : defs) if (const auto& t = tau::get(d); t.is(tau::rec_relation)) {
		tref h = refs ? t[0].find_top(is<node, tau::ref>) : t.first();
		if (h || !refs) out.emplace_back(h, t.second());
	}
	return out;
}

template <NodeType node>
static call_definitions<node> stated_definitions(tref fm, bool refs) {
	using tau = tree<node>;
	return stated_definitions<node>(
		tau::get(fm).select_top(is<node, tau::rec_relation>), refs);
}

template <NodeType node>
specification_variables<node> variables_as_written(tref spec,
	const std::vector<std::pair<tref, tref>>& defs)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!spec) return {};
	call_definitions<node> all;
	tref main = spec;
	if (tau::get(main).is(tau::start) && tau::get(main).child_is(tau::spec))
		main = tau::get(main).first();
	if (tau::get(main).is(tau::spec)) {
		all = stated_definitions<node>(main, false);
		main = tt(main) | tau::main | tt::first | tt::ref;
	}
	all.insert(all.end(), defs.begin(), defs.end());
	specification_variables<node> out;
	auto& names = out.names;
	names = free_variable_names<node>(main);
	// Look at the same calls that lead to the bodies below. Any definition
	// of a name reserves it, even one that takes another number of arguments.
	struct use { tref call; bool in_body; };
	std::map<size_t, use> applied;
	auto note_function = [&](tref call, bool in_body, tref scope = nullptr) {
		if (out.function && (!in_body || out.function_in_body)) return;
		if (scope) {
			const tref f = second_order::applied_variable<node>(call);
			if (!f || !tau::get(f).child_is(tau::var_name)
				|| !subtree_vec_contains<node>(get_free_vars<node>(scope), f))
				return;
		}
		out.function = call;
		out.function_in_body = in_body;
	};
	auto calls = [&](tref n, bool in_body = true) {
		std::vector<rr_sig> refs;
		auto look = [&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::ref)) refs.push_back(get_rr_sig<node>(x));
			if (!t.is(tau::bf_ref)) return true;
			const tref call = t.first();
			if (second_order::is_application<node>(call)) {
				// Its first argument already contributes the name.
				note_function(call, in_body, n);
			} else if (second_order::plain_call_args<node>(call)
				&& !tau::get(call)[0].get_string().starts_with('@')) {
				// Even one use in a body is outside a binder around the call.
				auto [it, fresh] = applied.try_emplace(
					tau::get(call)[0].get_string_id(), use{ call, in_body });
				if (!fresh && in_body && !it->second.in_body)
					it->second = { call, true };
			}
			return true;
		};
		if (n) pre_order<node>(n).visit_unique(look);
		return refs;
	};
	trefs texts{ main };
	call_definitions<node> reached;
	for (size_t i : definitions_reached<node>(calls(main, false), all, calls)) {
		// the head's variables are its parameters and indices. A member
		// `x.a` of a flattened tuple parameter is the parameter x, by
		// which free_variable_names names a member read in the body.
		std::set<std::string> params;
		auto visit = [&params](tref n) {
			if (!tau::get(n).is(tau::variable)) return true;
			const std::string name = get_var_name<node>(n);
			params.insert(name);
			params.insert(name.substr(0, name.find('.')));
			return false;
		};
		pre_order<node>(all[i].first).visit_unique(visit);
		for (auto& n : free_variable_names<node>(all[i].second))
			if (!params.contains(n)) names.push_back(std::move(n));
		reached.push_back(all[i]);
		if (!params.contains("t")) texts.push_back(all[i].second);
	}
	for (const auto& [head, _] : all) {
		if (applied.empty()) break;
		if (tref ref = unwrap_to_ref<node>(head))
			applied.erase(tau::get(ref)[0].get_string_id());
	}
	// The time that a call gives to a definition, as in `p(t) := o1[t] = 0. G p(t)`, is
	// no variable. Where nothing defines the name, as in `o1(t) = 1`, no parameter takes it.
	out.t_is_time = std::ranges::contains(names, "t")
		&& !has_variable_t<node>(texts, reached);
	if (applied.empty() && out.t_is_time) std::erase(names, "t");
	for (const auto& [_, u] : applied) {
		names.push_back(tau::get(u.call)[0].get_string());
		note_function(u.call, u.in_body);
	}
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	return out;
}

// What to do about the value call @p call, which no definition takes.
template <NodeType node>
std::string function_call_advice(tref call, bool in_body = false) {
	const std::string& f = tree<node>::get(call)[0].get_string();
	std::string note = ". Define " + f;
	// without arguments it is no function that a quantifier can bind
	if (!second_order::function_call_name<node>(call)) return note;
	if (in_body) return note + ". A quantifier around a call does not bind "
		+ f + " in the definition.";
	const bool now = is_readable_var_name(f, pretty_printer_charvar);
	if (now || is_readable_var_name(f, false)) note += ", or let a "
		"quantifier bind it as a function, with ex " + f + " or all "
		+ f + (now ? "" : " under charvar off");
	return note + messages::solve_for_function;
}

template <NodeType node>
std::string spec_free_variables_message(const specification_variables<node>& vars,
	bool formula, bool over_time, tref written)
{
	using tau = tree<node>;
	const auto& names = vars.names;
	if (!vars.function || names.size() != 1)
		return spec_free_variables_message(names, formula, over_time,
			vars.function != nullptr);
	const auto& f = names.front();
	if (tau::get(vars.function).is(tau::ref))
		return messages::no_definition
			+ function_call_advice<node>(vars.function,
				vars.function_in_body);
	if (vars.function_in_body)
		return f + " is a free function in a definition. Give it a value there.";
	// A comparison can give a name its function type without an annotation.
	if (written && !tau::get(written).find_top([&](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::variable) && t.child_is(tau::var_name)
			&& t[0].get_string() == f && t.children_size() > 1; }))
		return f + " is compared with a function but is not bound by ex or all"
			+ messages::solve_for_function;
	const auto type = second_order::function_type<node>(
		second_order::applied_variable<node>(vars.function), vars.function);
	const auto typed = f + ":" + type;
	return typed + " has a type of functions, " + type
		+ ", but no ex or all binds it: write ex " + typed + " or all "
		+ typed + " in front" + messages::solve_for_function;
}

/** @internal @copydoc stated_heads @endinternal */
template <NodeType node>
trefs stated_heads(tref fm) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	trefs heads;
	if (!fm || !tau::get(fm).is(tau::spec)) return heads;
	for (tref d : tt(fm) | tau::definitions || tt::children || tt::refs)
		if (tau::get(d).is(tau::rec_relation))
			heads.push_back(tau::get(d).first());
	return heads;
}

/** @internal @copydoc registered_definitions_called @endinternal */
template <NodeType node>
rewriter::rules registered_definitions_called(tref fm,
	const rewriter::rules& registered)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!fm || registered.empty()) return {};
	const bool spec = tau::get(fm).is(tau::spec);
	tref main = spec ? (tt(fm) | tau::main | tt::first | tt::ref) : fm;
	if (!main || !(tau::get(main).is(tau::wff)
		|| tau::get(main).is(tau::bf))) return {};
	auto calls_of = [](tref n) {
		// a constant not read yet finds its definitions when it is read
		[[maybe_unused]] bool all = true;
		return calls_at_any_depth<node>(n, all);
	};
	const trefs local = stated_heads<node>(fm);
	return rules_reached<node>(calls_of(fm),
		definitions_beside<node>(local, registered), calls_of, local);
}

// A definition or a call by its name and its indexes, nothing for one that is no number.
struct indexed_sig {
	rr_sig sig;
	std::vector<std::optional<int_t>> at;
	bool any_arguments; // of a head: no parameter stands twice
	auto operator<=>(const indexed_sig&) const = default;

	bool at_numbers() const {
		return !at.empty() && !std::ranges::contains(at, std::optional<int_t>());
	}
	bool takes_all_indexes() const {
		return std::ranges::none_of(at, [](const auto& i) { return i.has_value(); });
	}
	// Whether a rule of this head can take @p call. A call without an index asks for
	// the fixed point, which every rule has a part in.
	bool can_take(const indexed_sig& call) const {
		return sig == call.sig && (call.takes_all_indexes()
			|| std::ranges::equal(at, call.at, [](const auto& a, const auto& b) {
				return !a || !b || *a == *b; }));
	}
};

template <NodeType node>
indexed_sig get_indexed_sig(tref ref) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	indexed_sig s{ get_rr_sig<node>(ref), {}, false };
	for (auto offset : (tt(ref) | tau::offsets || tau::offset)())
		s.at.push_back(offset[0].is_integer()
			? std::optional<int_t>(offset[0].get_integer()) : std::nullopt);
	std::set<std::string> names;
	for (tref v : (tt(ref) | tau::ref_args || tau::ref_arg || tau::bf
		|| tau::variable || tau::var_name).values())
			names.insert(tau::get(v).get_string());
	s.any_arguments = names.size() == s.sig.arg_arity;
	return s;
}

// For each coordinate, keep the cases at each number and those at a variable.
// Their positions stay valid on replacement because the head stays the same.
struct case_index {
	using positions = std::vector<size_t>;
	std::vector<std::unordered_map<std::optional<int_t>, positions>> offsets;

	void add(const indexed_sig& head, size_t i) {
		if (head.at.size() > offsets.size()) offsets.resize(head.at.size());
		for (size_t j = 0; j < head.at.size(); ++j)
			offsets[j][head.at[j]].push_back(i);
	}
};

// Keep the places of the heads in declaration order and group them for find_called.
// Only definition_places decides what a new statement displaces. A replacement
// keeps its position within its family, even when it also removes a plain family.
template <NodeType node, typename Case, typename Types>
struct definition_table {
	struct family {
		std::vector<Case> cases;
		case_index index;
		Types types;
		size_t checked = 0;
	};
	struct position { rr_sig sig; size_t index; };
	std::vector<position> order;
	std::map<rr_sig, family> families;
	definition_places<node> places;

	std::pair<family&, bool> put(Case value) {
		const auto p = places.put(untyped_definition_head<node>(value.head));
		for (size_t i : p.out) families.erase(order[i].sig);
		places.take_out(order, p);
		const rr_sig sig = value.sig.sig;
		auto& f = families[sig];
		const bool fresh = p.at == order.size();
		if (fresh) {
			order.push_back({ sig, f.cases.size() });
			f.index.add(value.sig, f.cases.size());
			f.cases.push_back(std::move(value));
		} else {
			f.cases[order[p.at].index] = std::move(value);
			f.types = {};
			f.checked = 0;
		}
		return { f, fresh };
	}
};

// The places in @p cases of the ones that @p call takes; cases of other definitions are
// skipped by their signature. @p sig gives
// the head of a case, and @p call has the signature that find_called gave. A call at numbers
// goes to the case at these numbers, and beside it to others only where that one repeats a
// parameter, which asks something of the arguments.
template <typename Cases, typename Sig = std::identity>
std::vector<size_t> cases_taken(const Cases& cases, const indexed_sig& call,
	Sig sig = {}, const case_index* index = nullptr)
{
	// A single fixed coordinate suffices to cut down the candidates. Use the
	// shortest two lists and keep declaration order across them.
	const case_index::positions empty;
	const auto* fixed = &empty;
	const auto* variable = &empty;
	size_t count = cases.size();
	if (index) for (size_t j = 0; j < call.at.size(); ++j) if (call.at[j]) {
		if (j >= index->offsets.size()) return {};
		const auto& at = index->offsets[j];
		auto list = [&](std::optional<int_t> n) {
			const auto it = at.find(n);
			return it == at.end() ? &empty : &it->second;
		};
		const auto* a = list(call.at[j]);
		const auto* b = list(std::nullopt);
		if (a->size() + b->size() >= count) continue;
		fixed = a;
		variable = b;
		count = a->size() + b->size();
	}
	std::vector<size_t> taken;
	if (count < cases.size())
		std::ranges::merge(*fixed, *variable, std::back_inserter(taken));
	else for (size_t i = 0; i < count; ++i) taken.push_back(i);
	const bool alone = call.at_numbers() && std::ranges::any_of(taken, [&](size_t i) {
		const indexed_sig& h = std::invoke(sig, cases[i]);
		return h.any_arguments && h.at == call.at && h.can_take(call);
	});
	std::erase_if(taken, [&](size_t i) {
		const indexed_sig& h = std::invoke(sig, cases[i]);
		return !h.can_take(call) || (alone && h.at != call.at);
	});
	return taken;
}

// Which of @p rules take a call in @p texts, or a call in the body of one that does
// (cases_taken), at any depth.
template <NodeType node>
std::vector<bool> rules_taken(const trefs& texts, const rewriter::rules& rules) {
	std::vector<indexed_sig> heads;
	case_index index;
	for (const auto& [head, _] : rules) {
		heads.push_back(get_indexed_sig<node>(unwrap_to_ref<node>(head->get())));
		index.add(heads.back(), heads.size() - 1);
	}
	std::vector<bool> taken(rules.size());
	std::vector<indexed_sig> calls;
	auto add_calls = [&calls](tref text) {
		[[maybe_unused]] bool all = true; // a constant not read yet looks for its own
		for (tref call : call_refs_at_any_depth<node>(text, all))
			calls.push_back(get_indexed_sig<node>(call));
	};
	for (tref text : texts) add_calls(text);
	std::set<indexed_sig> seen;
	for (size_t i = 0; i < calls.size(); ++i) {
		indexed_sig call = calls[i];
		if (!seen.insert(call).second) continue;
		call.sig = find_called(heads, call.sig);
		for (size_t j : cases_taken(heads, call, std::identity{}, &index)) if (!taken[j]) {
			taken[j] = true;
			add_calls(rules[j].second->get());
		}
	}
	return taken;
}

template <NodeType node>
bool holds_tau_value(tref fm) {
	using tau = tree<node>;
	return fm && tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is_ba_constant() && is_spec_type<node>(t.get_ba_type());
	});
}

// A specification with @p fm and the definitions of @p registered it
// calls (registered_definitions_called), or @p fm itself when it calls
// none. Joining them lets inference type a formula or term with its
// definitions, as the REPL types a command with its session definitions.
//
// Of a rule that none of the calls takes, at its indexes, the head gives its types to the
// other rules of the recurrence. A constant in its body would be read for nothing, and the
// value of one can ask for @p fm again: so such a body is left out.
template <NodeType node>
tref join_registered_definitions(tref fm, const rewriter::rules& registered)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	rewriter::rules called = registered_definitions_called<node>(fm, registered);
	if (called.empty()) return fm;
	const bool spec = tau::get(fm).is(tau::spec);
	tref main = spec ? (tt(fm) | tau::main | tt::first | tt::ref) : fm;
	trefs defs;
	if (spec) defs = tt(fm) | tau::definitions || tt::children || tt::refs;
	auto holds_programs = [](const rewriter::rule& rule) {
		return holds_tau_value<node>(rule.second->get());
	};
	if (std::ranges::any_of(called, holds_programs)) {
		trefs texts{ main };
		for (tref d : defs) if (tau::get(d).is(tau::rec_relation))
			texts.push_back(tau::get(d).second());
		const std::vector<bool> taken = rules_taken<node>(texts, called);
		for (size_t i = 0; i < called.size(); ++i) {
			auto& body = called[i].second;
			if (taken[i] || !holds_programs(called[i])) continue;
			const auto& t = tau::get(body->get());
			body = tau::geth(t.is(tau::wff) ? tau::_T() : tau::_0(t.get_ba_type()));
		}
	}
	return tau::get(tau::spec, tau::get(tau::definitions,
		with_called_definitions<node>(std::move(defs), called)),
		tau::get(tau::main, main));
}

// join_registered_definitions with the definitions registered now.
template <NodeType node>
tref join_registered_definitions(tref fm) {
	return join_registered_definitions<node>(fm,
		definitions<node>::instance().get_sym_defs());
}

// Whether the formula @p n calls a definition, whose body is not here to be read.
// An application `f(x)` of a quantified function is no such call.
template <NodeType node>
static bool calls_definition(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return tree<node>::get(x).is(tree<node>::ref)
			&& !second_order::is_application<node>(x); }) != nullptr;
}

/// While a text is typed, its tree, after those of the texts it stands in. A
/// constant of type tau in it is read and checked on its own meanwhile, and calls
/// the definitions they state (expand_enclosing_definitions).
inline thread_local trefs texts_around{};

/// The extent of the typing of a text.
struct text_around_scope {
	explicit text_around_scope(tref text) { texts_around.push_back(text); }
	~text_around_scope() { texts_around.pop_back(); }
	text_around_scope(const text_around_scope&) = delete;
	text_around_scope& operator=(const text_around_scope&) = delete;
};

// Whether @p n is a constant that calls a definition it does not state. While a text
// around it is typed it waits: that text may state the definition.
template <NodeType node>
static bool is_calling_constant(tref n) {
	bool all = true;
	return tree<node>::get(n).is_ba_constant() && std::ranges::any_of(
		call_refs_at_any_depth<node>(n, all), calls_definition<node>);
}

// Returns true, with a warning naming the constant, at the first converted
// Tau-formula constant that is not closed; constants not converted yet
// (BA constant id 0) are skipped, and so are those that wait for the text around
// them, which is checked in turn. A line that stores a formula or a definition decides
// nothing: a constant in it may call a name that is defined later, and the command that
// takes it asks here again. Fails when is_closed fails.
template <NodeType node>
result<bool> has_open_tau_fm_in_constant(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<bool> r;
	trefs consts = tau::get(fm).select_top(is_child<node, tau::ba_constant>);
	subtree_set<node> stored;
	for (tref s : tau::get(fm).select_top(is<node>({ tau::def_rr_cmd,
		tau::history_store_cmd })))
			for (tref c : tau::get(s).select_top(
				is_child<node, tau::ba_constant>)) stored.insert(c);
	for (tref c : consts) {
		tref ba_const = tt(c) | tau::ba_constant | tt::ref;
		// Skip a ba_constant not converted to a constant yet; aborting
		// the whole scan here would let an open tau constant hide
		// behind an earlier unparsed one.
		if (tau::get(ba_const).get_ba_constant_id() == 0
			|| (!texts_around.empty()
				&& is_calling_constant<node>(ba_const))) continue;
		TAU_TRY(auto is_closed_val,
			node::ba::is_closed(tt(ba_const) | tt::ba_constant));
		if (!is_closed_val) {
			// The scan still returns true here, so the message travels
			// as a warning -- an error would discard that value. The
			// constant is a specification: its free variables are named.
			tref inner = node::ba::unpack_tau_ba(
				tt(ba_const) | tt::ba_constant);
			const auto names = free_variable_names<node>(inner);
			if (names.empty() && stored.contains(c)
				&& is_calling_constant<node>(ba_const)) continue;
			r.warning(names.empty()
				? std::string("a Tau formula constant must be closed")
				: "a Tau formula constant must be closed: "
					+ spec_free_variables_message(names),
				{{label::value, TAU_TO_STR(ba_const)}});
			return r.with_assert_check_value(true);
		}
	}
	return r.with_assert_check_value(false);
}

// Rewrite in operand order. Equal children can have different roles.
static bool rewrite_positions(trefs& ch, const auto& rewrite) {
	bool changed = false;
	for (size_t i = 0; i < ch.size(); ++i) {
		tref next = rewrite(ch[i], i);
		if (next == ch[i]) continue;
		ch[i] = next;
		changed = true;
	}
	return changed;
}

// Keep the original node when nothing changed so no hook runs on it.
template <NodeType node>
static tref rewrite_children(tref n, const auto& rewrite) {
	using tau = tree<node>;
	trefs ch = tau::get(n).get_children();
	return rewrite_positions(ch, rewrite) ? tau::get(tau::get(n).value, ch) : n;
}

// The dual of a temporal operator takes the negation of each operand.
// W needs its negated end twice. The caller decides when it may be copied.
template <NodeType node>
static tref temporal_dual(const tree<node>& op, const auto& negated) {
	using tau = tree<node>;
	const tref a = negated(op.first());
	if (op.is(tau::wff_always)) return tau::build_wff_sometimes(a);
	if (op.is(tau::wff_sometimes)) return tau::build_wff_always(a);
	const tref b = negated(op.second());
	if (op.is(tau::wff_until)) return tau::build_wff_release(a, b);
	if (op.is(tau::wff_release)) return tau::build_wff_until(a, b);
	if (op.is(tau::wff_weak_until))
		return tau::build_wff_until(b, tau::build_wff_and(a, b));
	return op.is(tau::wff_since) ? tau::build_wff_trigger(a, b)
		: tau::build_wff_since(a, b);
}

namespace quantifiers_over_time_detail {

// Whether the binder node @p n (the child of a wff or a bf) binds @p var.
template <NodeType node>
bool binds(tref n, tref var) {
	return is_logical_or_functional_quant<node>(n)
		&& tree<node>::subtree_equals(tree<node>::get(n).first(), var);
}

// A constant has its own scope. An inner binder of the same variable
// hides it from both the search and the substitution.
template <NodeType node>
auto in_scope_of(tref var) {
	return [var](tref n) {
		return !tree<node>::get(n).is_ba_constant() && !binds<node>(n, var); };
}

// Whether @p var occurs free in @p n: outside every binder of @p var.
template <NodeType node>
bool occurs_free(tref var, tref n) {
	return n && any_node<node>(n, [var](tref m) {
		return tree<node>::subtree_equals(m, var);
	}, in_scope_of<node>(var));
}

// Follow a chain of conjunctions or disjunctions in written order.
// Push negation through its temporal leaves so a quantifier can see
// the operator. In particular !(T since !a) needs F as the left operand
// of trigger even with the hooks off.
template <NodeType node>
void chain_operands(tref fm, size_t connective, trefs& out, bool no = false) {
	using tau = tree<node>;
	poll_limits();
	const tau& t = tau::get(fm);
	const bool any = (connective == tau::wff_or) != no;
	if (t.child_is(tau::wff_parenthesis) || t.child_is(tau::wff_neg))
		return chain_operands<node>(t[0].first(), connective, out,
			no != t.child_is(tau::wff_neg));
	if (t.child_is(any ? tau::wff_or : tau::wff_and)
		|| (any && (t.child_is(tau::wff_imply) || t.child_is(tau::wff_rimply)))) {
		for (size_t i = 0; i < t[0].children_size(); ++i)
			chain_operands<node>(t[0].child(i), connective, out,
				no != (operand_way(t[0].value.nt, i) < 0));
	} else if (!no) out.push_back(fm);
	else if (is_child_temporal_quantifier<node>(fm))
		out.push_back(temporal_dual<node>(t[0], formula_algebra<node>::neg));
	else out.push_back(tau::build_wff_neg(fm));
}

// @p scope with @p value in place of each free occurrence of @p var.
template <NodeType node>
tref put_value(tref scope, tref var, tref value) {
	using tau = tree<node>;
	const auto enter = in_scope_of<node>(var);
	std::unordered_map<tref, tref> memo;
	// tau::get builds the parents: a walker's get takes no type from the
	// value and, with the hooks off, polls no limit.
	std::function<tref(tref)> put = [&](tref n) -> tref {
		poll_limits();
		if (tau::subtree_equals(n, var)) return value;
		if (!tau::get(n).has_child() || !enter(n)) return n;
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		tref out = rewrite_children<node>(n, [&](tref c, size_t) { return put(c); });
		memo.emplace(n, out);
		return out;
	};
	return put(scope);
}

// Whether @p var occurs free in @p n where @p below holds of a node above it
// in @p n.
template <NodeType node, typename below_t>
bool occurs_below(tref var, tref n, const below_t& below) {
	using tau = tree<node>;
	const auto tops = tau::get(n).select_top(below);
	return std::any_of(tops.begin(), tops.end(), [&](tref m) {
		return occurs_free<node>(var, m); });
}

// Whether the term @p s can take the place of @p var in @p scope: it does not
// read @p var, and no variable of it is bound there.
template <NodeType node>
bool can_replace(tref s, tref var, tref scope) {
	using tau = tree<node>;
	if (occurs_free<node>(var, s)) return false;
	const trefs vars = tau::get(s).select_top(is<node, tau::variable>);
	return std::none_of(vars.begin(), vars.end(), [scope](tref v) {
		return tau::get(scope).find_top([v](tref n) {
			return binds<node>(n, v); }) != nullptr; });
}

// What the comparison @p fm says @p var is, nullptr when it says no such thing
// or the term cannot go into @p scope: s for `var = s` and `s = var`, s' for
// `var' = s`, s ^ a for `var ^ a = s`, and over numbers, where sums wrap, s - a for
// `var + a = s`; with @p differs the same of `!=`.
template <NodeType node>
tref value_of(tref fm, tref var, bool differs, tref scope) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return value_of<node>(t[0].first(), var, differs, scope);
	if (t.child_is(tau::wff_neg))
		return value_of<node>(t[0].first(), var, !differs, scope);
	if (!t.child_is(differs ? tau::bf_neq : tau::bf_eq)) return nullptr;
	const size_t type = tau::get(var).get_ba_type();
	// a rounded sum cannot be taken back
	const bool wraps = !arith_overflow_off && !pack_widening_active<node>()
		&& pack_modular_width<node>(type) && !pack_keeps_type<node>(type);
	for (const bool left : { true, false }) {
		tref side = t[0].child(left ? 0 : 1), s = t[0].child(left ? 1 : 0);
		if (!occurs_free<node>(var, side)) continue;
		while (s && can_replace<node>(s, var, scope)
			&& tau::get(side).has_child())
		{
			const tau& b = tau::get(side)[0];
			if (tau::subtree_equals(b.get(), var)) return s;
			// what stands beside the variable goes to the other side
			const size_t n = b.is(tau::bf_parenthesis) || b.is(tau::bf_neg)
				? 1 : b.is(tau::bf_xor) || (wraps
					&& (b.is(tau::bf_add) || b.is(tau::bf_sub))) ? 2 : 0;
			if (!n || n != b.children_size()) break;
			const bool in_first = occurs_free<node>(var, b.first());
			const tref a = n == 2 ? b.child(in_first ? 1 : 0) : nullptr;
			if (b.is(tau::bf_neg)) s = tau::build_bf_neg(s);
			else if (b.is(tau::bf_xor)) s = tau::build_bf_xor(s, a);
			else if (b.is(tau::bf_add)) s = tau::build_bf_sub(s, a);
			else if (b.is(tau::bf_sub)) s = in_first
				? tau::build_bf_add(s, a) : tau::build_bf_sub(a, s);
			side = b.child(in_first ? 0 : 1);
		}
	}
	return nullptr;
}

// A candidate for the value of a quantified variable. A fixed read
// can be missing without changing in time. A call may hide a plain
// read of any step, even when its arguments are all fixed.
template <NodeType node>
struct value_reads {
	tref term = nullptr;
	bool plain = false, weak = false, call = false, shifted = false;
	std::optional<int_t> latest;

	value_reads() = default;
	explicit value_reads(tref s) : term(s) {
		using tau = tree<node>;
		const bool finite = ltl_finite_reading();
		auto note = [&](tref v) {
			if (tau::get(v).is(tau::ref)) call = plain = true;
			if (!is_child<node, tau::io_var>(v)) return true;
			const bool fixed = is_io_initial<node>(v);
			const int_t at = fixed ? get_io_time_point<node>(v) : steps_ahead<node>(v);
			if (at < 0 || (finite && at > 0))
				(is_weak_read<node>(v) ? weak : plain) = true;
			if (!fixed) {
				if (at != 0) shifted = true;
				if (!latest || at > *latest) latest = at;
			}
			return true;
		};
		pre_order<node>(s).visit_unique(note);
	}
	bool changes() const { return call || latest.has_value(); }

	// Looking back from the current step needs a value here. Looking
	// forward can also use a later value if the rule can be delayed.
	bool can_keep(bool so_far) const {
		if (so_far) return !weak && !plain && !shifted;
		return !call && (!latest || *latest == 0
			|| (*latest > 0 && !ltl_finite_routing()));
	}

	// Equality with the neighbouring value is vacuous at the boundary.
	// An earlier read that still looks back keeps its star.
	tref neighbour(bool so_far) const {
		return with_reads<node>(term, [&](tref x) -> tref {
			if (is_io_initial<node>(x)) return nullptr;
			const int_t k = steps_ahead<node>(x);
			const bool star = so_far || latest == k || (k < -1 && is_weak_read<node>(x));
			return io_var_read_at<node>(x, step_after<node>(time_of_read<node>(x),
				so_far ? -1 : k + 1), star);
		});
	}
};

// The scope of historically or once, written as F trigger a or T since a.
template <NodeType node>
tref past_scope(tref fm, bool some) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	if (!t.child_is(some ? tau::wff_since : tau::wff_trigger)) return nullptr;
	const tau& start = tau::get(t[0].first());
	return (some ? start.equals_T() : start.equals_F())
		? t[0].second() : nullptr;
}

// The operands of the conjunction @p scope of a `G`, with @p some those of the
// disjunction of an `F`. A `G` among them says of every step what it says of
// this one, so its operands are operands too: `G (a && G b)` is `G (a && b)`.
template <NodeType node>
trefs operands_at_every_step(tref scope, bool some) {
	using tau = tree<node>;
	const size_t c = some ? tau::wff_or : tau::wff_and;
	trefs ops, out;
	chain_operands<node>(scope, c, ops);
	for (size_t i = 0; i < ops.size(); ++i) {
		const tau& t = tau::get(ops[i]);
		if (t.child_is(some ? tau::wff_sometimes : tau::wff_always))
			chain_operands<node>(t[0].first(), c, ops);
		else out.push_back(ops[i]);
	}
	return out;
}

// A predicate call may read its argument at any step.
template <NodeType node>
bool reads_beyond(tref var, tref o, bool so_far) {
	using tau = tree<node>;
	return occurs_below<node>(var, o, [so_far](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::wff_ref) || (so_far
			? is_future_op(t.value.nt) : is_past_op(t.value.nt)); });
}

// `G (x = v && rest)` says that x is v now and v keeps this value from now
// on. With @p so_far, `historically` keeps it through the current step. The
// other operands may read x only where v keeps its value. Without @p keep
// only a constant will do. With @p some use the dual `F (x != v || rest)`
// or `once`.
template <NodeType node>
value_reads<node> kept_value(tref scope, tref var, bool some, bool keep,
	bool so_far, trefs& rest)
{
	using tau = tree<node>;
	trefs ops;
	if (so_far)
		chain_operands<node>(scope, some ? tau::wff_or : tau::wff_and, ops);
	else ops = operands_at_every_step<node>(scope, some);
	for (bool changing : { false, true }) for (tref o : ops) {
		if (changing && !keep) return {};
		const tref term = value_of<node>(o, var, some, scope);
		if (!term) continue;
		const value_reads<node> v(term);
		if (v.changes() != changing || !v.can_keep(so_far)) continue;
		rest.clear();
		for (tref p : ops) if (p != o) rest.push_back(p);
		// x = v also requires the steps v reads plainly to exist.
		if (v.plain) rest.push_back(some ? tau::build_wff_all(var, o, false)
			: tau::build_wff_ex(var, o, false));
		// A missing starred read leaves every value possible.
		if (v.weak && std::ranges::any_of(rest, [var](tref p) {
			return occurs_free<node>(var, p); })) continue;
		if (!changing || std::ranges::none_of(rest, [&](tref p) {
			return reads_beyond<node>(var, p, so_far); })) return v;
	}
	return {};
}

// @p fm for the value @p var has when it is @p s at the current step, without
// the variable: nullptr when it reads the value where no term gives it. For
// one value every connective, and a quantifier of another variable, can be
// taken operand by operand. @p keep as for kept_value.
template <NodeType node>
tref with_value_now(tref fm, tref var, const value_reads<node>& s, bool keep) {
	using tau = tree<node>;
	if (!occurs_free<node>(var, fm)) return fm;
	if (!s.changes() || !occurs_below<node>(var, fm, may_read_other_steps<node>))
		return put_value<node>(fm, var, tau::trim(s.term));
	const tau& t = tau::get(fm);
	const size_t head = static_cast<size_t>(t[0].value.nt);
	if (head == tau::wff_parenthesis)
		return with_value_now<node>(t[0].first(), var, s, keep);
	if (head == tau::wff_neg) {
		const tref in = with_value_now<node>(t[0].first(), var, s, keep);
		return in ? tau::build_wff_neg(in) : nullptr;
	}
	if (tau_lang::is_connective(head)) {
		const bool chain = operand_way(head, 0) != 0;
		const auto c = head == tau::wff_and ? tau::wff_and : tau::wff_or;
		trefs ops;
		if (chain) chain_operands<node>(fm, c, ops);
		else ops = t[0].get_children();
		for (tref& o : ops)
			if (!(o = with_value_now<node>(o, var, s, keep))) return nullptr;
		if (!chain) return tau::get(tau::wff, tau::get(
			static_cast<typename node::type>(head), ops));
		return c == tau::wff_and ? tau::build_wff_and(ops) : tau::build_wff_or(ops);
	}
	if (is_quantifier<node>(t.first())) {
		const tref in = with_value_now<node>(t[0].second(), var, s, keep);
		return !in ? nullptr : head == tau::wff_all
			? tau::build_wff_all(t[0].first(), in, false)
			: tau::build_wff_ex(t[0].first(), in, false);
	}
	// `historically` and `once`, over the steps so far
	const bool so_far = is_past_op(head);
	const bool some = head == tau::wff_sometimes || head == tau::wff_since;
	const tref scope = so_far ? past_scope<node>(fm, some)
		: some || head == tau::wff_always ? t[0].first() : nullptr;
	if (!scope) return nullptr;
	trefs rest;
	const auto v = kept_value<node>(scope, var, some, keep, so_far, rest);
	if (!v.term) return nullptr;
	const bool same = tau::subtree_equals(s.term, v.term);
	if (v.weak && !same) return nullptr;
	auto compare = [some](tref l, tref r) {
		return some ? tau::build_bf_neq(l, r) : tau::build_bf_eq(l, r); };
	auto join = [some](const trefs& ops) {
		return some ? tau::build_wff_or(ops) : tau::build_wff_and(ops); };
	for (tref& o : rest) o = put_value<node>(o, var, tau::trim(v.term));
	if (v.changes()) rest.push_back(compare(v.neighbour(so_far), v.term));
	trefs out;
	if (!same) out.push_back(compare(s.term, v.term));
	if (!rest.empty()) out.push_back(so_far
		? some ? tau::build_wff_since(tau::_T(), join(rest))
			: tau::build_wff_trigger(tau::_F(), join(rest))
		: some ? tau::build_wff_sometimes(join(rest))
			: tau::build_wff_always(join(rest)));
	return join(out);
}

// An equation names the value now, G or historically over a range of
// steps. Combine the G bodies first so they can use each other's values.
// For all, take the dual with != and F or once.
template <NodeType node>
tref without_known_value(bool all, tref var, const trefs& operands, bool keep) {
	using tau = tree<node>;
	auto keeps = [all](tref o) {
		return tau::get(o).child_is(all ? tau::wff_sometimes
			: tau::wff_always); };
	auto join = [all](const trefs& ops) {
		return all ? tau::build_wff_or(ops) : tau::build_wff_and(ops); };
	trefs ops, kept;
	for (tref o : operands)
		if (keeps(o)) kept.push_back(tau::get(o)[0].first());
		else ops.push_back(o);
	if (!kept.empty()) ops.push_back(all
		? tau::build_wff_sometimes(join(kept))
		: tau::build_wff_always(join(kept)));
	const tref scope = join(ops);
	// the value @p s that the operand @p by gives: by a comparison at the
	// current step, or kept from this step on, or at every step so far
	enum class given { now, kept, so_far };
	auto with = [&](const value_reads<node>& s, tref by, given how) -> tref {
		const bool kept_in_g = how != given::now;
		if (s.weak && std::any_of(ops.begin(),
			ops.end(), [&](tref o) { return o != by
				&& occurs_free<node>(var, o); })) return nullptr;
		trefs out;
		if (!kept_in_g && s.plain) out.push_back(all
			? tau::build_wff_all(var, by, false)
			: tau::build_wff_ex(var, by, false));
		for (tref o : ops) if (kept_in_g || o != by) {
			out.push_back(kept_in_g && o != by
					&& !reads_beyond<node>(var, o, how == given::so_far)
				? put_value<node>(o, var, tau::trim(s.term))
				: with_value_now<node>(o, var, s, keep));
			if (!out.back()) return nullptr;
		}
		return join(out);
	};
	for (bool changing : { false, true }) for (tref o : ops) {
		const tref term = value_of<node>(o, var, all, scope);
		if (!term) continue;
		const value_reads<node> s(term);
		if (s.changes() != changing) continue;
		if (const tref out = with(s, o, given::now)) return out;
	}
	for (tref o : ops) {
		const tref so_far = past_scope<node>(o, all);
		if (!keeps(o) && !so_far) continue;
		trefs rest;
		const auto s = kept_value<node>(so_far ? so_far : tau::get(o)[0].first(),
			var, all, keep, so_far != nullptr, rest);
		if (!s.term || !can_replace<node>(s.term, var, scope)) continue;
		if (const tref out = with(s, o, so_far ? given::so_far
			: given::kept)) return out;
	}
	return nullptr;
}

// Whether the operands of @p fm are formulas read at the step of @p fm.
template <NodeType node>
bool is_connective(tref fm) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	return t.is(tau::wff) && t.has_child() && (t[0].is(tau::wff_parenthesis)
		|| tau_lang::is_connective(t[0].value.nt));
}

// An outermost part of @p fm under connectives alone that holds a temporal operator
// and does not read @p var: it has one truth value for all values of @p var.
// nullptr when there is none.
template <NodeType node>
tref part_without(tref var, tref fm) {
	using tau = tree<node>;
	poll_limits();
	if (!has_temporal<node>(fm)) return nullptr;
	if (!occurs_free<node>(var, fm)) return fm;
	if (!is_connective<node>(fm)) return nullptr;
	for (tref o : tau::get(fm)[0].children())
		if (const tref part = part_without<node>(var, o)) return part;
	return nullptr;
}

// @p fm with @p value for @p part where it stands under connectives alone. Under a
// temporal operator @p part is read at other steps, and stays.
template <NodeType node>
tref with_part(tref fm, tref part, tref value) {
	using tau = tree<node>;
	poll_limits();
	if (tau::subtree_equals(fm, part)) return value;
	if (!is_connective<node>(fm)) return fm;
	const auto nt = tau::get(fm)[0].value.nt;
	trefs ops;
	for (tref o : tau::get(fm)[0].children()) ops.push_back(o);
	for (tref& o : ops) o = with_part<node>(o, part, value);
	return tau::get(tau::wff, tau::get(
		static_cast<typename node::type>(nt), ops));
}

// `c ? a : b` as two cases for ex or two rules for all, so the quantifier
// distributes over them.
template <NodeType node>
tref two_ways(tref c, tref a, tref b, bool all) {
	using tau = tree<node>;
	const tref other = tau::build_wff_neg(c);
	return all ? tau::build_wff_and(tau::build_wff_or(other, a),
			tau::build_wff_or(c, b))
		: tau::build_wff_or(tau::build_wff_and(c, a),
			tau::build_wff_and(other, b));
}

// `a <-> b` is `a ? b : !b`, exclusive or the opposite choice.
template <NodeType node>
tref two_ways(tref fm, bool all) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	if (t.child_is(tau::wff_conditional)) return two_ways<node>(
		t[0].first(), t[0].second(), t[0].child(2), all);
	const bool equal = t.child_is(tau::wff_equiv);
	if (!equal && !t.child_is(tau::wff_xor)) return nullptr;
	const tref c = t[0].first(), a = t[0].second(), b = tau::build_wff_neg(a);
	return two_ways<node>(c, equal ? a : b, equal ? b : a, all);
}

} // namespace quantifiers_over_time_detail

/** @internal @copydoc is_quantifier_over_time @endinternal */
template <NodeType node>
bool is_quantifier_over_time(tref n) {
	using tau = tree<node>;
	// A capture binder belongs to a rewrite pattern.
	if (!is_child_quantifier<node>(n)) return false;
	const auto& q = tau::get(n)[0];
	return q[0].is(tau::variable) && has_temporal<node>(q.second());
}

// Given a quantifier over time, can its algebra list the choices? A
// function that the body still calls has the type of its values, which says
// nothing about how many functions there are: it is not listed.
template <NodeType node>
static bool enumerable_binder(tref n) {
	const auto& q = tree<node>::get(n)[0];
	if (second_order::is_function_in<node>(q.second(), q.first())) return false;
	const size_t type = q[0].get_ba_type();
	return type && pack_first_value<node>(type) != nullptr;
}

/** @internal @copydoc is_finite_quantifier_over_time @endinternal */
template <NodeType node>
bool is_finite_quantifier_over_time(tref n) {
	return is_quantifier_over_time<node>(n) && enumerable_binder<node>(n);
}

// Whether @p n reads the stream of a mark (zero_open_mark).
template <NodeType node>
static bool is_open_mark(tref n) {
	return is_child<node, tree<node>::io_var>(n) && is_numbered_stream_name(
		get_var_name<node>(n), zero_open_mark_prefix);
}

// Whether a comparison of the started formula @p fm is open (zero_atom).
template <NodeType node>
static bool holds_open_mark(tref fm) {
	return tree<node>::get(fm).find_top(is_open_mark<node>) != nullptr;
}

/** @internal @copydoc commute_quantifiers_over_time @endinternal */
// Push a binder through operators asking for the same choice of steps
// or operands. A binder moved inward keeps its id and its enclosing binders.
// Only distribute over cases if the copies all lose the binder over time.
template <NodeType node>
tref commute_quantifiers_over_time(tref fm, bool keep) {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	// most formulas normalized have no temporal operator at all
	if (!fm || !has_temporal<node>(fm)
		|| !tau::get(fm).find_top(is_quantifier_over_time<node>))
		return fm;
	// The body of a definition can have brought the operator under the
	// quantifier of a function, after typing.
	if (tref n = second_order::functions_over_time_as_elements<node>(fm);
		n != fm) fm = canonize_quantifier_ids<node>(n);
	// nt is the node type of the quantifier, wff_all or wff_ex
	std::function<tref(size_t, tref, tref)> push =
		[&](size_t nt, tref var, tref body) -> tref
	{
		check_limits();
		const bool all = nt == tau::wff_all;
		// read before any node is built
		size_t head = tau::wff;
		tref first = nullptr;
		if (tau::get(body).has_child()) {
			head = static_cast<size_t>(tau::get(body)[0].value.nt);
			first = tau::get(body)[0].first();
		}
		if (head == tau::wff_parenthesis) return push(nt, var, first);
		if (!occurs_free<node>(var, body)) return body;
		tref q = all ? tau::build_wff_all(var, body, false)
			: tau::build_wff_ex(var, body, false);
		if (!is_quantifier_over_time<node>(q)) return q;
		if (head == tau::wff_neg) return tau::build_wff_neg(
			push(all ? tau::wff_ex : tau::wff_all, var, first));
		if (head == tau::wff_imply) return push(nt, var, tau::build_wff_or(
			tau::build_wff_neg(first), tau::get(body)[0].second()));
		if (head == tau::wff_rimply) return push(nt, var, tau::build_wff_or(
			first, tau::build_wff_neg(tau::get(body)[0].second())));
		// Whether a quantifier of the variable still stands over time in @p n.
		auto stays = [var](tref n) {
			return tau::get(n).find_top([var](tref m) {
				return is_quantifier_over_time<node>(m)
					&& binds<node>(tau::get(m).first(), var); }) != nullptr;
		};
		if (head == (all ? tau::wff_always : tau::wff_sometimes)) {
			tref in = push(nt, var, first);
			return all ? tau::build_wff_always(in)
				: tau::build_wff_sometimes(in);
		}
		if (is_binary_temporal_op(head) && tau::get(body)[0].children_size() == 2) {
			const tref second = tau::get(body)[0].second();
			// the operand asked at every step of a stretch for `all`,
			// the one asked at some step for `ex`
			const bool left = all == keeps_going(head, 0);
			// otherwise a `once` or a `historically` can still name the
			// value (below)
			if (!occurs_free<node>(var, left ? second : first))
				return tau::get(tau::wff, tau::get(static_cast<
					typename node::type>(head),
					left ? push(nt, var, first) : first,
					left ? second : push(nt, var, second)));
		}
		auto join = [head](const trefs& ops) {
			return ops.size() == 1 ? ops[0] : head == tau::wff_and
				? tau::build_wff_and(ops) : tau::build_wff_or(ops);
		};
		const bool chain = head == tau::wff_and || head == tau::wff_or;
		trefs dep, ind;
		if (chain) {
			trefs ops;
			chain_operands<node>(body, head, ops);
			if (all == (head == tau::wff_and)) {
				for (tref& o : ops)
					if (occurs_free<node>(var, o)) o = push(nt, var, o);
				return join(ops);
			}
			for (tref o : ops) (occurs_free<node>(var, o) ? dep : ind).push_back(o);
		} else dep.push_back(body);
		if (tref known = without_known_value<node>(all, var, dep, keep)) {
			ind.push_back(known);
			return join(ind);
		}
		if (!ind.empty()) {
			trefs out{ push(nt, var, join(dep)) };
			out.insert(out.end(), ind.begin(), ind.end());
			return join(out);
		}
		// A part independent of var has one truth value for every choice.
		// Finite domains can instead be enumerated.
		if (!enumerable_binder<node>(q)) {
			if (const tref p = part_without<node>(var, body)) {
				const tref yes = push(nt, var, with_part<node>(body, p, tau::_T()));
				const tref no = push(nt, var, with_part<node>(body, p, tau::_F()));
				tref split = tau::build_wff_or(tau::build_wff_and(p, yes),
					tau::build_wff_and(tau::build_wff_neg(p), no));
				// The split puts p, and so its mark, in two places, and the
				// bounds of open reads (open_read_bounds) let each place have
				// its own truth. Adding yes && no, which the split implies,
				// keeps what holds for either truth of p.
				if (holds_open_mark<node>(p)) split = tau::build_wff_or(split,
					tau::build_wff_and(yes, no));
				if (split != q) return split;
			}
		}
		if (!chain) {
			const tref ways = two_ways<node>(body, all);
			if (!ways) return q;
			const tref out = push(nt, var, ways);
			return stays(out) ? q : out;
		}
		// Prefer a split where each case names the value.
		auto names = [&](tref o) {
			if (!occurs_free<node>(var, o)) return false;
			return is_atomic_fm<node>(o) || is_child<node>(o, tau::wff_neg)
				? value_of<node>(o, var, all, body) != nullptr
				: without_known_value<node>(all, var, { o }, keep) != nullptr;
		};
		size_t at = 0;
		trefs chosen;
		for (size_t i = 0; i < dep.size(); ++i) {
			trefs cases;
			const tref ways = two_ways<node>(dep[i], all);
			chain_operands<node>(ways ? ways : dep[i],
				all ? tau::wff_and : tau::wff_or, cases);
			if (cases.size() < 2) continue;
			const bool named = std::ranges::all_of(cases, names);
			if (chosen.empty() || named) {
				at = i;
				chosen = std::move(cases);
			}
			if (named) break;
		}
		if (chosen.empty()) return q;
		trefs out;
		for (tref o : chosen) {
			dep[at] = o;
			out.push_back(push(nt, var, join(dep)));
			if (stays(out.back())) return q;
		}
		return all ? tau::build_wff_and(out) : tau::build_wff_or(out);
	};
	auto step = [&](tref n) -> tref {
		if (!is_quantifier_over_time<node>(n)) return n;
		const tau& q = tau::get(n)[0];
		return push(static_cast<size_t>(q.value.nt), q.first(), q.second());
	};
	return post_order<node>(fm).apply_unique(step, visit_wff<node>);
}

// The quantifiers over time of a formula once scoped() has moved each binder
// as far in as it goes (commute_quantifiers_over_time): `fm` the result,
// `remaining` a binder over an algebra whose values cannot be listed that
// still stands over a temporal operator, `finite` one whose values can be
// listed. Moving a binder is safe at any time, before the start at step 0 has
// marked the missing reads too; a finite one is then written out value by
// value (expanded) and needs no other procedure.
template <NodeType node>
struct temporal_binders {
	tref fm, remaining, finite;

	static temporal_binders scoped(tref fm) {
		using tau = tree<node>;
		if (!fm || !cached_find_top<node>(fm, [](tref n) {
			return is_quantifier_over_time<node>(n); }))
			return { fm, nullptr, nullptr };
		fm = commute_quantifiers_over_time<node>(fm);
		const auto& t = tau::get(fm);
		return { fm, t.find_top([](tref q) {
			return is_quantifier_over_time<node>(q) && !enumerable_binder<node>(q);
		}), t.find_top(is_finite_quantifier_over_time<node>) };
	}

	// Normalization asks only for the finite expansion. A verdict
	// can avoid it altogether, but a program needs an equivalent text.
	result<tref> expanded() const;
	static bool at_step_zero(tref n) {
		return while_is_formula<node>(n) && !is_child_temporal_quantifier<node>(n);
	}
	static tref question_without_time(tref fm, bool& exact);
	static result<temporal_binders> prepare(tref fm, bool at_zero);
	tref clocked() const;
	template <typename T> result<T> refuse(result<T>& r) const;
};

template <NodeType node>
static bool keeps_quantifier_over_time(tref fm) {
	return temporal_binders<node>::scoped(fm).remaining != nullptr;
}

template <NodeType node>
rr<node> transform_ref_args_to_captures(const rr<node>& nso_rr);
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n);
template <NodeType node>
result<tref> calls_written_out(rr<node> defs);
template <NodeType node>
result<tref> calls_and_fixed_points_written_out(rr<node> defs, bool mark = false);
template <NodeType node>
bool calls_can_come_back(const rr<node>& defs);

// Whether the arguments of the definition head @p h, a reference with captures,
// are distinct variables: it then takes a call whatever the arguments of the
// call. A head that repeats one (`h(x, x)`) selects by them.
template <NodeType node>
bool takes_any_arguments(tref h) {
	using tau = tree<node>;
	using tt = tau::traverser;
	tref args = tt(h) | tau::ref_args | tt::ref;
	if (!args) return true;
	std::set<uint64_t> ids;
	for (tref a : tau::get(args).get_children()) {
		const auto& x = tau::get(a);
		if (!x.has_child() || !x[0].has_child()
			|| !x[0][0].is(tau::capture)
			|| !ids.insert(x[0][0].data()).second) return false;
	}
	return true;
}

// Whether @p n is the wrapper of the reference of a call, of a formula or a
// value. The application of a quantified function is none, and neither is the
// wrapper of a formula around a call of a value (wff > wff_ref > bf): the call is
// the bf inside.
template <NodeType node>
bool wraps_definition_call(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return (t.is(tau::wff_ref) && t.child_is(tau::ref))
		|| (t.is(tau::bf_ref) && !t.child_is(tau::application));
}

// The outermost formulas of @p fm, a formula, a specification or a REPL line, that
// are no part of a definition. A main part that is one call (`p() := ... . p()`), or
// that has the text of a body, is the same node as a part of a definition: only its
// place tells them apart, so a definition is not entered, here and in
// with_top_formulas.
template <NodeType node>
static trefs top_formulas(tref fm) {
	using tau = tree<node>;
	trefs fms = tau::get(fm).select_top(
		is<node>({ tau::wff, tau::rec_relation }));
	std::erase_if(fms, is<node, tau::rec_relation>);
	return fms;
}

// @p fm with the changes made to its top_formulas, and to what stands above them
// (a command). Definitions, and what is within another formula, stay as they are.
template <NodeType node>
static tref with_top_formulas(tref fm, const subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	if (changes.empty()) return fm;
	auto changed = [&changes](tref n) {
		const auto it = changes.find(n);
		return it == changes.end() ? n : it->second;
	};
	// The walk changes no node that it may not enter: a formula is entered where it
	// is exchanged, and nowhere else. A command that is exchanged for itself is not
	// entered either.
	auto enters = [&changes](tref n) {
		if (const auto it = changes.find(n); it != changes.end())
			return !tau::subtree_equals(it->second, n);
		const auto& t = tau::get(n);
		return !t.is(tau::rec_relation) && !t.is(tau::wff);
	};
	return pre_order<node>(fm).apply_unique_until_change(changed, enters);
}

// The time check writes calls out with stream directions resolved.
// The start of a clause needs the bodies as written, including nested rules.
template <NodeType node>
static rewriter::rules rules_in_force(tref fm, bool resolve_streams,
	const trefs& around = {}, const call_definitions<node>& stated = {})
{
	using tau = tree<node>;
	const auto& session = definitions<node>::instance();
	auto relations = [](tref text) {
		return tau::get(text).select_all(is<node, tau::rec_relation>);
	};
	const auto own = fm ? relations(fm) : trefs{};
	if (own.empty() && around.empty() && stated.empty()) return session.get_sym_defs();
	auto known = session.placed();
	auto add = [&](const trefs& defs) {
		for (tref d : defs) {
			if (resolve_streams) {
				for (const auto& rule : get_rec_relations<node>(d)) known.put(rule);
			} else if (unwrap_to_ref<node>(tau::get(d).first()))
				// Keep the wrapper: it bears a function's result type.
				known.put({ tau::geth(tau::get(d).first()), tau::geth(tau::get(d).second()) });
		}
	};
	for (tref text : around) add(relations(text));
	add(own);
	for (const auto& [head, body] : stated)
		known.put({ tau::geth(head), tau::geth(body) });
	return std::move(known.rules);
}

// fm, for the checks of the parse, with each outermost formula that calls a
// definition replaced by its text written out, so that a formula with a call goes
// through the checks a formula typed with each call replaced by its body goes
// through: the time check (check_spec_time) reads the formula written out before
// the parse scopes it, and missing_temp_quants after.
//
// fm is one command, or a specification read whole: a line runs command by
// command, each read after those before it ran. Its formulas know the definitions
// the evaluation applies there: the registered ones, with those fm states joined to
// them as tau_spec joins them (placed_definitions). The body of a definition is
// read where it is called.
//
// A formula has its calls written out by them (calls_written_out), and is unnested
// as the parse unnests one (unnest_nested_always). Neither check reads an implicit
// always into it, as the parse reads none into a formula typed: a bare conjunct
// reading t that a body brings beside a temporal operator is refused as too
// open, as it is in the formula written out (`sat o1[t]:sbf = 0 &&
// F (o1[t]:sbf = 1)`), and the scoping check refuses it as well.
//
// A formula with a call left stays as written: the check reads a call as an atom.
// So does one with a call that can come back to itself (calls_can_come_back):
// whether that ends, the command tells when it runs. nullptr when nothing changes.
// The call of a function is a term here, and is no reason to write out a formula.
//
// Both checks look for time outside every temporal operator. A call brings them none
// where neither a definition that it reaches nor an argument speaks of time, and is not
// written out: `c[n](x) := c[n-1](x + {1})` has as many texts as steps. An argument
// alone is a reason, since the definition may drop it.
template <NodeType node>
tref expand_calls_for_check(tref fm)
{
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::wff_ref>)) return nullptr;
	const auto known = rules_in_force<node>(fm, true);
	std::map<rr_sig, bool> heads;
	for (const auto& [head, _] : known)
		if (tref h = unwrap_to_ref<node>(head->get()); h)
			heads.emplace(get_rr_sig<node>(h), true);
	// a call some definition may define
	auto defined = [&heads](tref n) {
		if (!is<node, tau::wff_ref>(n)) return false;
		tref ref = tau::get(n).find_top(is<node, tau::ref>);
		return ref && find_called(heads, get_rr_sig<node>(ref)) != heads.end();
	};
	auto speaks_of_time = [](tref n) {
		return is_io_var<node>(n) || is_temporal_quantifier<node>(n)
			|| tau::get(n).is(tau::constraint);
	};
	auto given_time = [&speaks_of_time](tref n) {
		return is<node, tau::ref>(n)
			&& tau::get(n).find_top(speaks_of_time) != nullptr;
	};
	subtree_map<node, tref> changes;
	for (tref w : top_formulas<node>(fm)) {
		if (!tau::get(w).find_top(defined)) continue;
		if (!tau::get(w).find_top_until(given_time, is_temporal_quantifier<node>)
			&& std::ranges::none_of(rules_reached<node>(calls_in<node>(w), known),
				[&speaks_of_time](const rewriter::rule& rule) {
					return tau::get(rule.second->get()).find_top(
						speaks_of_time) != nullptr;
				})) continue;
		const rr<node> with_defs(known, tau::geth(w));
		if (calls_can_come_back<node>(with_defs)) continue;
		// a call without a text: the command says so when it runs
		if (const auto e = calls_written_out<node>(with_defs);
			e.has_value() && !tau::get(e.value()).find_top(defined))
				changes.emplace(w, unnest_nested_always<node>(e.value()));
	}
	if (changes.empty()) return nullptr;
	return with_top_formulas<node>(fm, changes);
}

// Whether @p n reads the hidden stream of the finite-trace guards.
template <NodeType node>
bool reads_ltl_guard_stream(tref n) {
	return tree<node>::get(n).find_top([](tref v) {
		return stream_occurrence<node>(v) && is_ltl_guard_stream(get_var_name<node>(v));
	}) != nullptr;
}

// @p fm as the user wrote it for a message: under finite semantics
// guard_reads_outside_trace put `o__ltl_alive[k] = 1` beside a comparison that
// can read past the end, a stream the user cannot write; each such guard
// is T here, so a message names the user's comparison and not the guard.
// No hook folds the T away with the operands beside it.
template <NodeType node>
tref without_ltl_guards_for_message(tref fm) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> m;
	for (tref c : tau::get(fm).select_top([](tref n) {
		return is_atomic_fm<node>(n) && reads_ltl_guard_stream<node>(n); }))
		m[c] = tau::_T();
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// @p fm without these guards, with what stood beside them alone: as it was typed.
template <NodeType node>
tref without_ltl_guards(tref fm) {
	const tref shown = without_ltl_guards_for_message<node>(fm);
	return shown == fm ? fm : tree<node>::reget(shown);
}

// The calls that bring no time t of their own: no definition such a call can
// reach reads a stream at a relative step or holds a time constraint
// outside every temporal operator. The check writes out the calls of formulas
// whose expansion ends (expand_calls_for_check). The calls left mean their
// bodies all the same: that of a function, as `o1[0] = k(1)` with `k(x) := x'`,
// and that of a fixpoint, which has no finite text: with `h[n](x) := H (o1[t] =
// x) && h[n-1](x)`, h(0) needs no more scope than H (o1[t] = 0) does.
// A definition without an index that calls itself again
// under a temporal operator, `p() := F (o1[t] = 1) && G (p())`, has no such
// meaning: written out it grows without end, so its call is none of these.
template <NodeType node>
struct timeless_calls {
	using tau = tree<node>;
	explicit timeless_calls(tref fm) {
		for (const auto& [head, body] : rules_in_force<node>(fm, true, texts_around))
			if (tref h = unwrap_to_ref<node>(head->get()))
				bodies[get_rr_sig<node>(h)].push_back(body->get());
	}
	// Whether the call @p ref brings none, its arguments aside.
	bool contains(tref ref) const {
		if (is_reserved(ref)) return true;
		const rr_sig call = get_rr_sig<node>(ref);
		std::set<rr_sig> seen;
		std::vector<rr_sig> todo{ call };
		auto open = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.is(tau::ref) && !is_reserved(n))
				todo.push_back(get_rr_sig<node>(n));
			return t.is(tau::constraint)
				|| (t.is(tau::variable) && reads_stream_at_relative_time<node>(n));
		};
		while (!todo.empty()) {
			const auto it = find_called(bodies, todo.back());
			todo.pop_back();
			if (it == bodies.end()) return false;
			if (!seen.insert(it->first).second) continue;
			for (tref body : it->second)
				if (tau::get(body).find_top_until(open, is_temporal_quantifier<node>))
					return false;
		}
		return !grows_under_time(call);
	}
private:
	std::map<rr_sig, trefs> bodies;

	// Whether @p ref has a name that no text can hold: the application of a
	// function or an operator, which is no call of a definition.
	static bool is_reserved(tref ref) {
		const auto& t = tau::get(ref);
		return t.child_is(tau::sym) && t[0].get_string().starts_with('@');
	}
	// The calls without an index in n. One with an index counts
	// down, or is a step of a fixpoint.
	static std::set<rr_sig> called(tref n) {
		std::set<rr_sig> out;
		for (const auto& sig : calls_in<node>(n))
			if (!sig.offset_arity) out.insert(sig);
		return out;
	}
	std::set<rr_sig> reached(std::set<rr_sig> calls) const {
		std::vector<rr_sig> todo(calls.begin(), calls.end());
		while (!todo.empty()) {
			auto it = find_called(bodies, todo.back());
			todo.pop_back();
			if (it == bodies.end()) continue;
			for (tref body : it->second)
				for (const auto& sig : called(body))
					if (calls.insert(sig).second) todo.push_back(sig);
		}
		return calls;
	}
	// Whether a definition that a call can reach calls itself again
	// under a temporal operator.
	bool grows_under_time(rr_sig call) const {
		for (const auto& n : reached({ call }))
			if (auto it = find_called(bodies, n); it != bodies.end())
				for (tref body : it->second)
					for (tref op : tau::get(body).select_top(
						is_temporal_quantifier<node>))
							if (reached(called(op)).contains(n))
								return true;
		return false;
	}
};

// Whether @p n is -, &&& or ||| (tau_tree_from_parser.tmpl.h).
template <NodeType node>
bool is_semantic_operator(tref n);


// If a temporal quantifier is found, all other parts of the formula
// also have to be in the scope of a temporal quantifier.
//
// "Boolean glue" connectives (and, or, neg, xor, implication, biconditional,
// conditional) are not themselves atoms — descending past them is fine,
// because their operands will be scoped by their own temporal quantifiers.
// Only a non-glue subterm reached without first crossing a temporal
// quantifier is a violation. Returns true, with a warning naming that
// subterm, on a violation; false when fm has no temporal quantifier.
//
// A data quantifier is scoped by the temporal operators its exchanges move
// it under (`all x G φ` is `G all x φ`, commute_quantifiers_over_time), so
// the check reads fm after them. One that stays around a temporal operator is
// asked at step 0, as any statement is, for one value of the whole trace: the
// parts of its scope need what they need outside it, so the check reads the scope
// in its place.
//
// A call of a definition is read as its expansion scopes it: the check
// reads the formula written out (expand_calls_for_check), so it refuses a
// formula with a call exactly when it refuses the formula written out. A call
// that does not expand statically (a fixpoint call, a recursion that does not
// end) is an atom. The body of a definition gets its scope at each call, and is
// checked there.
template <NodeType node>
result<bool> missing_temp_quants(tref fm) {
	result<bool> r;
	using tau = tree<node>;
	if (const tref written = expand_calls_for_check<node>(fm); written)
		fm = written;
	if (!has_temporal<node>(fm)) return r.with_value(false);
	// A side of -, &&& or ||| is a specification of its own: each is asked in the
	// place of the expression, with the definitions of fm. In a typed formula it is
	// a constant, asked where that is built (constant_of_specification).
	if (tref sides = tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && t.has_child()
			&& is_semantic_operator<node>(t.first()); }); sides)
	{
		use_hooks_guard<node> hooks_off(false);
		for (tref side : tau::get(sides)[0].get_children()) {
			TAU_TRY(bool missing, missing_temp_quants<node>(
				rewriter::replace<node>(fm, sides,
					tau::trim_right_sibling(side))));
			if (missing) return r.with_value(true);
		}
		return r.with_value(false);
	}
	fm = commute_quantifiers_over_time<node>(fm);
	// A quantifier over time is asked at step 0 where no operator stands around
	// it, as every statement is, so its scope is read as a formula there is.
	// Whether a road decides it is no matter of the text.
	if (tau::get(fm).find_top(is_quantifier_over_time<node>)) {
		auto scope_of = [](tref n) {
			return is_quantifier_over_time<node>(n)
				? tau::get(n)[0].second() : n;
		};
		fm = post_order<node>(fm).apply_unique(scope_of, visit_wff<node>);
	}
	auto atom = [](tref n) {
		const tau& n_t = tau::get(n);
		// A constant does not depend on time, so it needs no scope.
		return !n_t.is(tau::wff_t) && !n_t.is(tau::wff_f)
			&& !n_t.is(tau::wff) && !tau_lang::is_connective(n_t.value.nt);
	};
	// A part that reads streams only at fixed steps (`o2[0] = 1`), or none at
	// all (`x = 0`, `all x (x = x)`), has the same value at every step, so it
	// needs no scope of its own: it stands beside a temporal operator as it
	// is. A data variable, free or bound, is one value and no function of the
	// step. A part that reads a stream at a relative step, a time constraint
	// or a capture still needs a scope, and so does a call that can bring a
	// relative read, even into a fixed comparison (timeless_calls).
	std::optional<timeless_calls<node>> timeless;
	auto fixed = [&timeless, fm](tref n) {
		return !reads_stream_at_relative_time<node>(n)
			&& !tau::get(n).find_top([&timeless, fm](tref m) {
				const tau& m_t = tau::get(m);
				// the calls in its arguments are asked, too
				if (m_t.is(tau::ref)) {
					if (!timeless) timeless.emplace(fm);
					return !timeless->contains(m);
				}
				return is_temporal_quantifier<node>(m)
					|| m_t.is(tau::constraint) || m_t.is(tau::capture);
			});
	};
	// asked of atoms only, so that each part is read once
	auto scoped = [&atom, &fixed](tref n) {
		return is_temporal_quantifier<node>(n) || (atom(n) && fixed(n));
	};
	for (tref f : top_formulas<node>(fm)) {
		// `subst` holds several formulas, each a text of its own
		if (!has_temporal<node>(f)) continue;
		tref a = tau::get(f).find_top_until(atom, scoped);
		if (!a) continue;
		// a guard stands at the scope of the comparison it guards: name
		// that comparison, or the formula without its guards where no
		// comparison is left beside them
		if (reads_ltl_guard_stream<node>(a)) {
			const tref shown = without_ltl_guards_for_message<node>(f);
			const tref b = tau::get(shown).find_top_until(atom, scoped);
			a = b ? b : shown;
		}
		r.warning(messages::part_without_temporal_operator,
			{{label::value, truncate_for_message(TAU_TO_STR(a))}});
		return r.with_value(true);
	}
	return r.with_value(false);
}

/** @internal @copydoc invalid_nesting_of_quants @endinternal */
template<NodeType node>
result<bool> invalid_nesting_of_quants(tref fm) {
	result<bool> r;
	using tau = tree<node>;
	auto non_temp_quants = rewriter::select_all<node>(fm, is_quantifier<node>);
	for (tref ntq : non_temp_quants) {
		auto temp_quants = rewriter::select_all<node>(ntq,
			is_temporal_quantifier<node>);
		tref var = tau::trim(ntq);
		for (tref tq : temp_quants) {
			// Check that the non-temp quantified variable doesn't appear free
			if (subtree_vec_contains<node>(get_free_vars<node>(tq), var)) {
				r.warning("the variable is captured outside of the temporal quantifier",
					{{label::name, get_var_name<node>(var)},
					 {label::value, truncate_for_message(
						TAU_TO_STR(tq))}});
				return r.with_value(true);
			}
		}
	}
	return r.with_value(false);
}

/** @internal @copydoc has_negative_offset @endinternal */
template<NodeType node>
result<bool> has_negative_offset(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<bool> r;
	// every ref, a definition's head and a call inside a formula, whose
	// ref stands below its bf_ref or wff_ref
	for (tref ref : tau::get(fm).select_all(is<node, tau::ref>)) {
		auto offsets = tt(ref) | tau::offsets;
		if (!offsets) continue;
		for (tref i : tau::get(offsets | tt::ref).select_top(is<node, tau::integer>)) {
			// Check that each integer is positive
			if (tau::get(i).get_integer() < 0) {
				r.warning("Index in recurrence relation is negative",
					{{label::value, truncate_for_message(
						TAU_TO_STR(ref))}});
				return r.with_value(true);
			}
		}
	}
	return r.with_assert_check_value(false);
}

/** @internal @copydoc has_semantic_error @endinternal */
// Each check records its reason as a warning: an info entry is a metric,
// printed with a value column ("...:      0 (value=...)"), and the caller
// adds the error itself.
template<NodeType node>
result<bool> has_semantic_error(tref fm) {
	result<bool> r;
	TAU_TRY(bool nesting, invalid_nesting_of_quants<node>(fm));
	if (nesting) return r.with_assert_check_value(true);
	TAU_TRY(auto open_in_const, has_open_tau_fm_in_constant<node>(fm));
	if (open_in_const) return r.with_assert_check_value(true);
	TAU_TRY(bool missing, missing_temp_quants<node>(fm));
	if (missing) return r.with_assert_check_value(true);
	TAU_TRY(auto neg_offset, has_negative_offset<node>(fm));
	return r.with_assert_check_value(neg_offset);
}

// Rewrite G(A && G(B)) → G(A) && G(B).
// The CFG parser produces G(A && G(B)) when the user writes G(A) && G(B)
// because both are valid parses and the grammar's G rule comes before &&.
// G(G(x)) = G(x) so the rewrite is semantically transparent. Applied
// recursively, but never inside an ABA comparison; returns fm itself when
// nothing changes.
template <NodeType node>
tref unnest_nested_always(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	// A call can occur under many other calls. Unnest each distinct
	// body once, after its children, without entering comparisons.
	auto enter = [](tref n) {
		return !is_atomic_fm<node>(n)
			&& !tau::get(n).child_is(tau::bf_interval);
	};
	auto unnest = [](tref n) {
		if (!tau::get(n).child_is(tau::wff_always)) return n;
		trefs always, plain;
		for (tref c : get_cnf_wff_clauses<node>(tau::trim2(n)))
			(tau::get(c).child_is(tau::wff_always)
				? always : plain).push_back(c);
		if (always.empty()) return n;
		if (plain.empty()) return tau::build_wff_and(always);
		tref out = tau::build_wff_always(tau::build_wff_and(plain));
		for (tref c : always) out = tau::build_wff_and(out, c);
		return out;
	};
	return post_order<node>(fm).apply_unique(unnest, enter);
}

// The definitions of @p all that @p fm calls, directly or through the body
// of another one (definitions_reached). A call is looked for outside the heads
// of the definitions @p fm states, so that a head does not call itself; the
// body of a definition @p fm states counts as a caller (a command that defines
// one).
template <NodeType node>
call_definitions<node> called_definitions(tref fm,
	const call_definitions<node>& all)
{
	using tau = tree<node>;
	if (all.empty()) return {};
	std::vector<rr_sig> calls;
	trefs local;
	for (tref n : tau::get(fm).select_top([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::ref) || t.is(tau::rec_relation); })) {
		if (tau::get(n).is(tau::rec_relation)) {
			local.push_back(tau::get(n).first());
			n = tau::get(n).second();
		}
		for (const rr_sig& call : calls_in<node>(n)) calls.push_back(call);
	}
	call_definitions<node> out;
	for (size_t i : definitions_reached<node>(std::move(calls), all,
		&calls_in<node>, local))
		out.push_back(all[i]);
	return out;
}

// The rules the text calls, including those reached from their bodies.
template <NodeType node>
call_definitions<node> definitions_read_by_calls(tref fm,
	const call_definitions<node>& stated)
{
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::ref>)) return {};
	const auto rules = rules_in_force<node>(fm, false, {}, stated);
	call_definitions<node> all;
	for (const auto& [head, body] : rules)
		if (tref h = unwrap_to_ref<node>(head->get()))
			all.emplace_back(h, body->get());
	return called_definitions<node>(fm, all);
}

// Whether c or a body it reaches holds a future operator. Only in
// its absence does the step-0 warning need to know of a relative read.
template <NodeType node>
static bool calls_future_definition(tref c, const call_definitions<node>& defs,
	bool* relative = nullptr)
{
	auto future = [relative](tref part) {
		if (!relative || *relative) return has_future_op<node>(part);
		return tree<node>::get(part).find_top([relative](tref n) {
			if (!*relative && is_relative_read<node>(n)) *relative = true;
			return is_future_temporal_quantifier<node>(n);
		}) != nullptr;
	};
	if (future(c)) return true;
	if (!defs.empty())
		for (size_t i : definitions_reached<node>(calls_in<node>(c), defs))
			if (future(defs[i].second)) return true;
	return false;
}

// The conjunction of @p fs, at least one, without a `T` in front.
template <NodeType node>
static tref all_of_them(const trefs& fs) {
	tref all = fs[0];
	for (size_t i = 1; i < fs.size(); ++i)
		all = tree<node>::build_wff_and(all, fs[i]);
	return all;
}

// Only for the check of a fragment (scope_bare_clauses), a formula given
// back as written: beside a future operator, each bare conjunct (including
// S/T) is wrapped in always for the check of its time scope. A bare
// statement is still read at step 0 (no implicit always, below). A formula
// without a future operator is left as it is. A call that expands to F
// stays as written, since wrapping it gives GF.
template <NodeType node>
static tref always_of_bare_conjuncts_with(tref fm,
	const call_definitions<node>& defs)
{
	using tau = tree<node>;
	if (!has_future_op<node>(fm)) return fm;
	trefs conjuncts = get_cnf_wff_clauses<node>(fm);
	bool changed = false;
	for (tref& c : conjuncts) {
		const auto& tc = tau::get(c);
		if (tc.equals_T() || tc.equals_F()
			|| calls_future_definition<node>(c, defs)) continue;
		c = tau::build_wff_always(c);
		changed = true;
	}
	return changed ? all_of_them<node>(conjuncts) : fm;
}

/** @internal @copydoc scope_bare_clauses @endinternal */
template <NodeType node>
tref scope_bare_clauses(tref fm) {
	if (!fm) return fm;
	subtree_map<node, tref> changes;
	const call_definitions<node> defs = definitions_read_by_calls<node>(fm);
	// The body of a definition is a wff too, but it acquires its scope at the
	// call site: wrapping its bare conjuncts here would fix them as `G` at
	// every call, even under `F`.
	for (tref w : top_formulas<node>(fm))
		if (tref s = always_of_bare_conjuncts_with<node>(w, defs); s != w)
			changes[w] = s;
	return with_top_formulas<node>(fm, changes);
}

// -----------------------------------------------------------------------------
// No implicit always: a warning. A specification starts at step 0, and a
// conjunct without a future operator (one whose only temporal operators are
// past ones, or a formula with no future operator at all) is read at step 0
// only, as TLSF and LTL read it, never as `always`. Each command warns about
// such a conjunct and suggests `always`; a time t outside every temporal
// operator is refused before (check_spec_time).

/// Depth of the checks that decide parts of a specification already warned
/// about (the subsets of an unrealizable core): warn_implicit_always is
/// silent inside them, so that a command warns once.
inline thread_local size_t implicit_always_quiet_depth = 0;

/// While alive, warn_implicit_always gives no warning.
struct quiet_implicit_always : scoped_value<size_t> {
	quiet_implicit_always() : scoped_value(implicit_always_quiet_depth,
		implicit_always_quiet_depth + 1) {}
};

/**
 * @brief The parts of @p fm, as written, that are read at step 0 only and
 * whose meaning an `always` around them would change.
 *
 * The walk goes down the Boolean structure of @p fm (`&&`, `||`, `!`, `->`,
 * `<-`, `<->`, `^^`, `?:`, data quantifiers) above its temporal operators,
 * and stops at a part that is not `T` or `F` and has no future temporal
 * operator (is_future_temporal_quantifier), neither in itself nor in the
 * body of a definition of @p defs that it calls, directly or through another
 * one. Of those, the ones that read a stream at a relative position
 * (`o1[t]`, `o1[t-1]`, inside a past operator: a bare one is refused before)
 * are returned, each once: a part that reads streams only at fixed
 * positions (`o1[0]`), or none, means the same at step 0 and at every step.
 * So in `(a S b) <-> always (a S b)` the left side is returned.
 * @param fm A formula (wff).
 * @param defs The definitions (rec_relation) its calls may name.
 */
template <NodeType node>
trefs implicit_always_conjuncts(tref fm, const trefs& defs) {
	using tau = tree<node>;
	trefs out;
	const auto stated = stated_definitions<node>(defs);
	auto walk = [&](auto& self, tref c) -> void {
		const auto& tc = tau::get(c);
		if (!tc.is(tau::wff) || tc.equals_T() || tc.equals_F()) return;
		bool current = false;
		if (!calls_future_definition<node>(c, stated, &current)) {
			if (current && std::ranges::find(out, c) == out.end())
				out.push_back(c);
			return;
		}
		if (!tc.has_child()) return;
		const auto& op = tc[0];
		// a temporal operator, a call: what is below it is in its scope
		if (tau_lang::is_connective(op.value.nt) || op.is(tau::wff_parenthesis)
			|| is_quantifier<node>(op.get()))
				for (tref ch : op.children()) self(self, ch);
	};
	walk(walk, fm);
	return out;
}

/**
 * @brief The warning about the parts of @p fm that implicit_always_conjuncts
 * returns: its message and the parts, as written and shortened.
 * @param fm A formula or a specification; of a specification its main formula
 * is checked, with the definitions of the specification.
 * @return Nothing when no conjunct qualifies, or for a term (a set of programs
 * of type tau).
 */
template <NodeType node>
std::optional<std::pair<std::string, std::string>>
	implicit_always_warning(tref fm)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!fm) return {};
	const bool spec = tau::get(fm).is(tau::spec);
	tref main = spec ? (tt(fm) | tau::main | tau::wff | tt::ref) : fm;
	if (!main || !tau::get(main).is(tau::wff)) return {};
	const trefs defs = spec
		? (tt(fm) | tau::definitions || tt::children || tt::refs)
		: trefs{};
	const trefs cs = implicit_always_conjuncts<node>(main, defs);
	if (cs.empty()) return {};
	std::string value;
	for (tref c : cs)
		value += (value.empty() ? "" : "; ")
			+ TAU_TO_STR(without_ltl_guards<node>(c));
	const bool one = cs.size() == 1;
	return std::make_pair(std::string(one
		? "a part with no future temporal operator: Tau reads it at "
			"step 0 only, as TLSF and LTL do, not at every step; "
			"write G (...) around it to state it at every step"
		: "parts with no future temporal operator: Tau reads each at "
			"step 0 only, as TLSF and LTL do, not at every step; "
			"write G (...) around each to state it at every step"),
		truncate_for_message(value));
}

/**
 * @brief Warn about the parts of @p fm, as written, that are read at step 0
 * only (implicit_always_warning): one warning naming them, suggesting
 * `always`.
 * @tparam R A result or report type with a `warning(msg, attrs)` member.
 * @param fm Formula or specification as written, before its definitions are
 * applied; may be null.
 * @param r Receives at most one warning, and none while a
 * quiet_implicit_always is alive.
 */
template <NodeType node, typename R>
void warn_implicit_always(tref fm, R& r) {
	if (implicit_always_quiet_depth) return;
	if (auto w = implicit_always_warning<node>(fm))
		r.warning(w->first, {{label::value, w->second}});
}

// A run plays the statements of a specification and can revise them, and a core names
// them. So these commands keep each as it is; the others ask for a verdict alone.
inline bool keeps_statements(size_t nt) {
	return nt == tau_parser::run_cmd || nt == tau_parser::unrealizable_core_cmd
		|| nt == tau_parser::explain_cmd;
}

inline bool decides_or_runs(size_t nt) {
	return keeps_statements(nt)
		|| nt == tau_parser::sat_cmd || nt == tau_parser::unsat_cmd
		|| nt == tau_parser::valid_cmd || nt == tau_parser::realizable_cmd
		|| nt == tau_parser::unrealizable_cmd || nt == tau_parser::ltl_cmd;
}

// Whether @p n is a command that decides or runs a specification.
template <NodeType node>
static bool takes_specification(tref n) {
	return decides_or_runs(tree<node>::get(n).get_type());
}

// Only a command deciding or running a specification binds time here.
// A definition or stored expression acquires its scope at the call site.
template <NodeType node>
trefs input_specifications(tref fm) {
	using tau = tree<node>;
	trefs targets;
	if (!fm) return targets;
	const trefs cmds = tau::get(fm).select_top(takes_specification<node>);
	for (tref cmd : cmds)
		for (tref arg : tau::get(cmd).children())
			if (tau::get(arg).is(tau::wff) || tau::get(arg).is(tau::spec))
				targets.push_back(arg);
	if (cmds.empty() && !tau::get(fm).is(tau::cli)
		&& !tau::get(fm).find_top(is<node, tau::cli_command>))
	{
		tref spec = tau::get(fm).is(tau::spec) ? fm
			: tau::get(fm).find_top(is<node, tau::spec>);
		tref arg = spec ? spec : fm;
		if (tau::get(arg).is(tau::fm_or_term)) arg = tau::trim(arg);
		if (arg && (tau::get(arg).is(tau::wff) || tau::get(arg).is(tau::spec)))
			targets.push_back(arg);
	}
	return targets;
}

// The time check @p check (check_spec_time) of each specification the REPL
// command @p fm decides or runs (input_specifications), read with its calls
// written out (expand_calls_for_check): a formula with a call is
// refused as too open exactly when the formula typed with each call
// replaced by its body, at the call site, would be. A specification read whole
// (a file) has its definitions expanded by check_spec_time itself, and is
// left to it. A formula with a call left (a fixpoint call, a recursion that
// does not end) is read as written.
template <NodeType node>
result<bool> check_spec_time_written_out(tref fm,
	result<bool> (*check)(tref))
{
	using tau = tree<node>;
	result<bool> r;
	// A file or an API specification can be requested as written,
	// without ever expanding a call or evaluating its main formula.
	if (fm && !tau::get(fm).is(tau::cli))
		for (tref spec : input_specifications<node>(fm)) {
			if (!tau::get(spec).is(tau::spec)
				|| !tau::get(spec).find_top(is<node, tau::rec_relation>)) continue;
			use_hooks_guard<node> off(false);
			TAU_TRY_VOID(validate_recurrence_bodies<node>(
				get_rec_relations<node>(join_registered_definitions<node>(spec))));
		}
	if (!fm || !check || !tau::get(fm).is(tau::cli))
		return r.with_value(true);
	if (const tref written = expand_calls_for_check<node>(fm))
		for (tref spec : input_specifications<node>(written)) {
			TAU_TRY([[maybe_unused]] bool bound, check(spec));
		}
	return r.with_value(true);
}

template <NodeType node, typename R>
void warn_implicit_always_of_input(tref fm, R& r) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	for (tref a : input_specifications<node>(fm)) {
		tref w = tau::get(a).is(tau::spec)
			? (tt(a) | tau::main | tau::wff | tt::ref) : a;
		if (w && has_future_op<node>(w))
			warn_implicit_always<node>(w, r);
	}
}

// Whether the constraints @p a and @p b on one numeral, the two sides of a
// disjunction, are `t < c` and `t > c`: how the hooks write `t != c`.
template <NodeType node>
bool ctns_exclude_one_step(tref a, tref b) {
	using tau = tree<node>;
	auto side = [](tref n) -> std::pair<int, int_t> {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.child_is(tau::constraint)) return {};
		const auto& c = t[0][0];
		if (!c[1].is(tau::num)) return {};
		const int_t k = get_payload_int<node>(c[1]);
		return { c.is(tau::ctn_lt) ? -1 : c.is(tau::ctn_gt) ? 1 : 0, k };
	};
	const auto x = side(a), y = side(b);
	return x.first * y.first == -1 && x.second == y.second;
}

/**
 * @brief Warn on each constant-time constraint of @p fm, as written, that
 * holds at no step its statement is asked at.
 *
 * Every statement of a specification is asked from step 0 on (README.md,
 * "Lookback initialization"), whatever it reads back, so `[t = 0]` beside
 * `o1[t-1]` has its effect and only a constraint that no step satisfies, as
 * `[t < 0]`, is dead.
 *
 * The formula compiled from a set of programs is Tau's own, with copies of its
 * operands at earlier steps: none of its constraints is one the user wrote,
 * and nothing is said of them (program_set_decision_scope). The operands of
 * `-`, `&&&` and `|||` are checked as they are typed
 * (desugar_semantic_operators).
 * @tparam node Tree node type.
 * @tparam R A result or report type with a `warning(msg, attrs)` member.
 * @param fm Formula as written; may be null (nothing is checked).
 * @param r Receives one warning per dead constraint, naming it.
 */
template <NodeType node, typename R>
void warn_dead_time_constraints(tref fm, R& r) {
	using tau = tree<node>;
	if (!fm || program_set_decision_depth) return;
	trefs ctns;
	auto collect = [&ctns](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::constraint)) return !t.is(tau::wff_or)
			|| !ctns_exclude_one_step<node>(t.first(), t.second());
		if (!std::ranges::contains(ctns, n)) ctns.push_back(n);
		return false;
	};
	pre_order<node>(fm).visit_unique(collect);
	for (tref ctn : ctns) if (!ctn_holds_from<node>(ctn, 0))
		r.warning("this time constraint never holds: no step from 0 on "
			"satisfies it",
			{{label::value, truncate_for_message(TAU_TO_STR(ctn))}});
}

/** @internal @copydoc drop_repeated_conjuncts @endinternal */
template <NodeType node>
tref drop_repeated_conjuncts(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	// The `&` of two specifications that share clauses, and a revision that
	// keeps the clauses of the older one, repeat clauses; each copy
	// multiplies the paths of the DNF.
	const trefs clauses = get_cnf_wff_clauses<node>(fm);
	subtree_unordered_set<node> seen;
	trefs out;
	// The conjuncts of each always body, and their reach once it is asked for:
	// that walks the whole body, and only a conjunct of two bodies asks.
	struct always_body {
		trefs conjuncts;
		std::optional<std::array<int_t, 4>> known;
		const std::array<int_t, 4>& reach() {
			if (!known) known = relative_reach<node>(conjuncts);
			return *known;
		}
	};
	std::vector<always_body> bodies;
	subtree_unordered_map<node, std::vector<size_t>> holders;
	bool dropped = false;
	for (tref c : clauses) {
		if (!seen.insert(c).second) {
			dropped = true;
			continue;
		}
		if (!tau::get(c).child_is(tau::wff_always)) {
			out.push_back(c);
			continue;
		}
		const trefs body = get_cnf_wff_clauses<node>(tau::trim2(c));
		// Each conjunct names its bodies in written order, once per body.
		const size_t here = bodies.size();
		auto& own = bodies.emplace_back();
		for (tref b : body) {
			auto& ids = holders[b];
			if (!ids.empty() && ids.back() == here) continue;
			ids.push_back(here);
			own.conjuncts.push_back(b);
		}
		trefs rest;
		for (tref b : own.conjuncts)
			if (std::ranges::none_of(holders[b], [&](size_t i) {
				return i != here && bodies[i].reach() == own.reach(); }))
				rest.push_back(b);
		// Dropping a conjunct must leave both ends of the body unchanged.
		const trefs& kept = rest.empty() || rest.size() == own.conjuncts.size()
			|| relative_reach<node>(rest) == own.reach() ? rest : own.conjuncts;
		if (kept.size() == body.size()) {
			out.push_back(c);
			continue;
		}
		dropped = true;
		if (!kept.empty()) out.push_back(
			tau::build_wff_always(tau::build_wff_and(kept)));
	}
	if (!dropped) return fm;
	return out.empty() ? tau::_T() : tau::build_wff_and(out);
}

// The distinct reads in written order. A caller that only needs a
// witness can stop at the first one. Offsets hold clocks, never reads.
template <NodeType node>
static trefs reads_of(tref fm) {
	return tree<node>::get(fm).select_top(is_child<node, tree<node>::io_var>);
}

template <NodeType node>
static tref any_read(tref fm, const auto& matches) {
	using tau = tree<node>;
	tref found = nullptr;
	any_node<node>(fm, [&](tref n) {
		if (!is_child<node, tau::io_var>(n) || !matches(n)) return false;
		found = n;
		return true;
	}, [](tref n) { return !tau::get(n).is(tau::io_var); });
	return found;
}

// A recurrence index t-k is not a stream read, and a read at t is neither a
// lookback nor a lookahead.
template <NodeType node>
static bool has_lookback(tref fm) {
	return any_read<node>(fm, [](tref v) { return get_io_var_shift<node>(v) > 0; });
}

template <NodeType node>
static bool has_lookahead(tref fm) {
	return any_read<node>(fm, [](tref v) { return forward_offset<node>(v) > 0; });
}

template <NodeType node>
static bool past_trace_end(tref v) {
	return is_io_ahead<node>(v) || (is_io_initial<node>(v)
		&& get_io_time_point<node>(v) > 0);
}

// Whether @p n reads a value that can lie outside a finite trace: a stream
// k steps ahead or at a fixed step k > 0.
template <NodeType node>
static bool reads_outside_trace(tref n) {
	return any_read<node>(n, past_trace_end<node>);
}

// The text given to explicit can still carry its types on the stream names.
// A missing step reverses the answer of a negated comparison.
// On a total order <= and >= negate strict comparisons. On a
// Boolean algebra they are equations. An interval has two <= sides.
template <NodeType node>
static bool comparison_is_totally_ordered(tref n,
	const std::map<std::string, size_t>* types = nullptr)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.has_child()) return false;
	const auto& op = t[0];
	// the numbers of every BA that computes with them are in a line
	auto ordered = [](size_t type) {
		return pack_type_is_non_aba_omcat<node>(type)
			|| pack_type_has_arith_ops<node>(type);
	};
	for (size_t i = 0; i < op.children_size(); ++i)
		if (const size_t type = find_ba_type<node>(op.child(i));
			type && ordered(type)) return true;
	return types && any_read<node>(op.get(), [&](tref v) {
		const auto it = types->find(get_var_name<node>(v));
		return it != types->end() && ordered(it->second);
	});
}

template <NodeType node>
static bool is_negated_comparison(tref n,
	const std::map<std::string, size_t>* types = nullptr)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.has_child()) return false;
	const auto nt = t[0].value.nt;
	if (nt == tau::bf_neq || nt == tau::bf_nlt || nt == tau::bf_ngt) return true;
	if (nt == tau::bf_lteq || nt == tau::bf_gteq || nt == tau::bf_interval)
		return comparison_is_totally_ordered<node>(n, types);
	if (nt == tau::bf_nlteq || nt == tau::bf_ngteq)
		return !comparison_is_totally_ordered<node>(n, types);
	return false;
}

// Whether @p n is a comparison or a test that its own reads decide where they
// lie outside a finite trace. A test of floating-point values (`flt(x, y)`,
// `isnan(x)`) is an atomic relation like `<`.
template <NodeType node>
static bool is_read_comparison(tref n) {
	const auto& t = tree<node>::get(n);
	return is_atomic_fm<node>(n) || t.child_is(tree<node>::bf_interval)
		|| t.child_is(tree<node>::bf_float_test)
		|| (t.is(tree<node>::wff) && t.children_size() == 1
			&& pack_lowers<node>(t.first()));
}

// Whether @p n is a command that looks for values: a read of a stream there is
// a variable like any other.
template <NodeType node>
static bool asks_values(tref n) {
	using tau = tree<node>;
	return tau::get(n).is(tau::solve_cmd) || tau::get(n).is(tau::lgrs_cmd);
}

// Replace the entire term of a read, keeping its type.
template <NodeType node>
static tref replace_read_values(tref fm, bool one, const auto& matches) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref b : tau::get(fm).select_all([&](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.has_child()
			&& stream_occurrence<node>(t.first()) && matches(t.first()); }))
	{
		const size_t type = tau::get(b).get_ba_type();
		m[b] = one ? tau::_1(type) : tau::_0(type);
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// On an infinite trace the hidden stream is 1, even under negation
// or in a normal form that wrote its comparison as x' != 0.
template <NodeType node>
static tref end_guards_held(tref fm) {
	return replace_read_values<node>(fm, true, [](tref v) {
		return is_ltl_guard_stream(get_var_name<node>(v)); });
}

// How many steps back the read @p v of a stream of the specification reaches:
// k for `x[t-k]`, 0 for any other read. The hidden streams Tau adds have values
// before step 0: a complement predicts an input before it is read.
template <NodeType node>
static int_t lookback_of_trace(tref v) {
	return is_engine_hidden_stream_name(get_var_name<node>(v)) ? 0
		: get_io_var_shift<node>(v);
}

// The conjunction `a <= b && b <= c` that the interval @p n, `a <= b <= c`,
// stands for, or nullptr where the interval stays whole: a BA that widens its
// arithmetic computes the three sides at one width, so they are widened before
// they are split, which a call in one of them has to be expanded for
// (get_hook::wff_interval).
template <NodeType node>
static tref comparisons_of_interval(tref n) {
	using tau = tree<node>;
	tref op = tau::get(n).first();
	if (pack_widening_active<node>()) {
		if (tau::get(op).find_top(is<node, tau::bf_ref>)) return nullptr;
		auto wide = pack_widen_arithmetic<node>(op);
		if (!wide.has_value() || !wide.value()) return nullptr;
		if (tau::get(wide.value()).is(tau::bf_interval)) op = wide.value();
	}
	const auto& o = tau::get(op);
	return tau::build_bf_interval(o.first(), o.second(), o.third());
}

// Whether @p n is `a && c` with the condition c of a comparison that
// `overflow off` writes beside it (condition_of_comparison), where a cast may not
// hold the number. The condition belongs to the comparison, so it says nothing
// where the comparison is decided by a step that does not exist.
template <NodeType node>
static bool has_condition(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff) && t.child_is(tau::wff_and)
		&& is_condition_of_comparison<node>(t[0].second());
}

// The comparison in @p n beside its conditions (has_condition), nullptr where @p n is
// none.
template <NodeType node>
static tref conditioned_comparison(tref n) {
	tref a = n;
	while (has_condition<node>(a)) a = tree<node>::get(a)[0].first();
	return a != n && is_read_comparison<node>(a) ? a : nullptr;
}

/** @internal @copydoc one_comparison_in_parts_reads_back @endinternal */
template <NodeType node>
bool one_comparison_in_parts_reads_back(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		if (conditioned_comparison<node>(n)) return has_lookback<node>(n);
		if (!is_read_comparison<node>(n) || !has_lookback<node>(n)
			|| !tau::get(n).find_top(pack_lowers<node>)) return false;
		use_hooks_guard<node> hooks_off(false);
		auto over_bits = pack_lower_readings<node>(n);
		if (!over_bits.has_value()) return false;
		tref c = over_bits.value();
		while (tau::get(c).child_is(tau::wff_neg)) c = tau::get(c)[0].first();
		return !is_read_comparison<node>(c);
	}) != nullptr;
}

// Whether @p n is `ex v (says && a)` with a name v for the value of an operator at
// some argument, which `says` defines and comparisons in a use: an operator is no
// part of a term, so `h(o1[t+1]) = 0` is written in this way. The conjunction has
// the mark (second_order::detail::operator_linker::with_values).
template <NodeType node>
static bool names_operator_value(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff) && t.child_is(tau::wff_ex)
		&& tau::get(t[0].second()).child_is(tau::wff_and)
		&& is_condition_of_comparison<node>(t[0].second());
}

// The reads that decide a comparison where a step does not exist: its own, and
// those of the operator values that it uses by a name (names_operator_value). They
// were its own as it was typed.
template <NodeType node>
struct comparison_reads {
	using tau = tree<node>;
	struct value {
		std::string name;
		samples_read reads;
		size_t scope;
	};
	std::function<samples_read(tref)> in = nullptr; // trace_guards::reads
	std::vector<value> values{}; // of the names in scope, the innermost last
	size_t scopes = 0;

	static bool uses(tref n, const std::string& name) {
		return tau::get(n).find_top([&name](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::variable) && !t.child_is(tau::io_var)
				&& get_var_name<node>(x) == name; }) != nullptr;
	}
	// The reads of the comparison, or of the formula of a value, @p n.
	samples_read of(tref n) const {
		samples_read out = in ? in(n) : samples_read{ reads_of<node>(n) };
		for (const value& v : values)
			if (!v.reads.none() && uses(n, v.name)) out.also(v.reads);
		return out;
	}
	bool uses_a_read(tref n) const {
		return std::ranges::any_of(values, [n](const value& v) {
			return !v.reads.none() && uses(n, v.name); });
	}
	// Opens the scope of the name that @p n binds (names_operator_value).
	void open(tref n) {
		const auto& q = tau::get(n)[0];
		samples_read reads = of(tau::get(q.second())[0].first());
		values.push_back({ get_var_name<node>(q.first()), std::move(reads),
			++scopes });
	}
	void close() { values.pop_back(); }
	// The scope of the names, 0 outside all of them: what was found for a
	// comparison holds in one scope.
	size_t scope() const { return values.empty() ? 0 : values.back().scope; }
};

// A chain of names around a single comparison can share its guard only if
// every name reaches the comparison. A predicate can ignore an argument.
template <NodeType node>
static tref named_comparison(tref n) {
	using tau = tree<node>;
	if (!names_operator_value<node>(n)) return nullptr;
	do {
		const auto& q = tau::get(n)[0];
		n = tau::get(q.second())[0].second();
		if (!comparison_reads<node>::uses(n, get_var_name<node>(q.first())))
			return nullptr;
	} while (names_operator_value<node>(n));
	return is_read_comparison<node>(n) && !tau::get(n).child_is(tau::bf_interval)
		? n : nullptr;
}

// @p n (names_operator_value) with the formula @p says of its value and @p a, which
// uses it, in place of its own. With @p marked the conjunction keeps its mark: a
// comparison in a still waits for its reads to be decided.
template <NodeType node>
static tref with_operator_value(tref n, tref says, tref a, bool marked) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	const auto& both = tau::get(t[0].second());
	use_hooks_guard<node> hooks_off(false);
	return tau::get(t.value, tau::get(t[0].value, trefs{
		tau::trim_right_sibling(t[0].first()),
		condition_of_comparison<node>(tau::get(both.value,
			tau::get(both[0].value, trefs{ says, a })), marked) }));
}

// The comparisons in @p a that have a value only where @p condition, which stands
// beside @p a, holds: those that read what it reads. The condition itself where
// there is none, as beside a call that was expanded to several comparisons.
template <NodeType node>
static trefs comparisons_with_condition(tref a, tref condition) {
	using tau = tree<node>;
	while (has_condition<node>(a)) a = tau::get(a)[0].first();
	trefs parts;
	if (tref both = tau::get(a).child_is(tau::bf_interval)
		? comparisons_of_interval<node>(a) : nullptr)
			parts = { tau::get(both)[0].first(),
				tau::get(both)[0].second() };
	else if (is_read_comparison<node>(a)) parts = { a };
	const trefs needed = reads_of<node>(condition);
	std::erase_if(parts, [&](tref p) {
		const trefs reads = reads_of<node>(p);
		return !std::ranges::all_of(needed, [&](tref v) {
			return subtree_vec_contains<node>(reads, v); });
	});
	if (parts.empty()) parts = { condition };
	return parts;
}

// Whether a comparison can read outside a finite trace, at its end or,
// with a read of an earlier step, at its start.
template <NodeType node>
static bool can_leave_trace(tref v) {
	return lookback_of_trace<node>(v) > 0 || (past_trace_end<node>(v)
		&& !is_ltl_guard_stream(get_var_name<node>(v)));
}

// The same numbered argument can be bound to different values in sibling
// scopes. Ask at occurrences of the whole call. The writer can also see
// reads introduced by definitions, including calls inside a binding.
struct read_scope {
	tref within = nullptr, call = nullptr;
	const rewriter::rules* rules = nullptr;
};

// A shared call needs its text if any occurrence reads another step.
template <NodeType node>
static bool reads_other_steps(tref n, read_scope at = {}) {
	using tau = tree<node>;
	// One witness per value suffices. The comparison collects all its
	// actual reads after the selected rounds have been written out.
	auto witness = [at](tref x) -> tref {
		if (tref v = any_read<node>(x, can_leave_trace<node>)) return v;
		if (at.rules) for (const auto& [_, body] :
			rules_reached<node>(calls_in<node>(x), *at.rules))
			if (tref v = any_read<node>(body->get(), can_leave_trace<node>)) return v;
		return nullptr;
	};
	if (witness(n)) return true;
	if (!at.within || !cached_find_top<node>(at.within, [](tref x) {
		return names_operator_value<node>(x); })) return false;
	comparison_reads<node> reads{ [&](tref x) {
		if (tref v = witness(x)) return samples_read{ { v } };
		return samples_read{};
	} };
	const tref call = at.call ? at.call : n;
	auto through_names = [&](auto& self, tref part) -> bool {
		for (tref binding : tau::get(part).select_top(names_operator_value<node>)) {
			const auto& both = tau::get(tau::get(binding)[0].second())[0];
			if (contains<node>(both.first(), call) && self(self, both.first())) return true;
			if (!contains<node>(both.second(), call)) continue;
			reads.open(binding);
			if (reads.uses_a_read(n) || self(self, both.second())) return true;
			reads.close();
		}
		return false;
	};
	return through_names(through_names, at.within);
}

template <NodeType node>
static tref step_clock(typename node::type op, std::string_view time, std::integral auto k) {
	using tau = tree<node>;
	return build_wff_constraint<node>(op, tau::get(tau::ctnvar, std::string(time)),
		tau::get_num(static_cast<uint64_t>(k)));
}

// The steps known to exist where a formula is asked, up to t-from,
// t+ahead and the fixed step `fixed`. Only these bounds travel down the tree.
struct known_steps {
	int_t from = 0, ahead = 0, fixed = 0;
	auto operator<=>(const known_steps&) const = default;
	bool none() const { return *this == known_steps{}; }
	template <NodeType node>
	void need_end(tref v) {
		if (is_io_initial<node>(v)) fixed = std::max(fixed, get_io_time_point<node>(v));
		else ahead = std::max(ahead, forward_offset<node>(v));
	}
	void also(const known_steps& k) {
		from = std::max(from, k.from);
		ahead = std::max(ahead, k.ahead);
		fixed = std::max(fixed, k.fixed);
	}
};

// An update can also need step `run` of the run's clock, lack a sample
// at the steps in `but`, or never have it. The formulas `more` say where further samples
// exist (samples_read). Keep these out of the walk's keys.
struct needed_steps : known_steps {
	int_t run = 0;
	std::set<int_t> but;
	bool never = false;
	trefs more{};
	bool operator==(const needed_steps&) const = default;
	bool only_from() const {
		return !ahead && !fixed && !run && but.empty() && !never && more.empty(); }
	bool none() const { return !from && only_from(); }
	void also(const needed_steps& k) {
		known_steps::also(k);
		run = std::max(run, k.run);
		but.insert(k.but.begin(), k.but.end());
		never = never || k.never;
		more.insert(more.end(), k.more.begin(), k.more.end());
	}
	void but_for(const known_steps& k) {
		if (from <= k.from) from = 0;
		if (ahead <= k.ahead) ahead = 0;
		if (fixed <= k.fixed) fixed = 0;
		while (!but.empty() && *but.begin() < k.from) but.erase(but.begin());
	}
	// What is left of these beside the steps of @p k.
	void beside(const needed_steps& k) {
		if (k.never) { *this = {}; return; }
		but_for(k);
		if (run <= k.run) run = 0;
		std::erase_if(but, [&k](int_t j) { return k.but.contains(j); });
	}
};

// Whether the read @p v (a variable), at step @p j of the formula it stands
// in, reads a step that does not exist. For an update, `start` is the step
// of the run its step 0 is, and @p j can be negative: a past operator of an
// update reads the steps of the run before it.
struct step_missing {
	std::function<bool(tref v, int_t j)> at;
	int_t start = 0;
	step_missing() = default;
	template <typename F>
	requires std::is_invocable_r_v<bool, const F&, tref, int_t>
	step_missing(F f, int_t first = 0) : at(std::move(f)), start(first) {}
	bool operator()(tref v, int_t j) const { return at(v, j); }
	explicit operator bool() const { return static_cast<bool>(at); }
};

// Inside a past operator the steps before the update count: a
// stream the run has is missing before step 0 of the run, and one it never had at
// every step before the update. One it had at some of them only has no clock: it is
// read there as at the steps from the update on.
template <NodeType node>
static needed_steps steps_of_update(tref v, const step_missing& missing,
	bool in_past)
{
	needed_steps needs;
	if (is_io_initial<node>(v)) return needs.never = missing(v, 0), needs;
	const int_t k = get_io_shift<node>(v);
	if (in_past && !missing(v, k - 1)) return needs.run = k, needs;
	bool had = false;
	for (int_t j = k - missing.start; in_past && !had && j < k; ++j)
		had = !missing(v, j);
	if (in_past && !had) return needs.from = k, needs;
	// the steps that read before step 0 of the run
	int_t j = std::max(int_t{ 0 }, k - missing.start);
	if (j > 0 && missing(v, 0)) needs.from = j;
	for (; j < k; ++j) if (missing(v, j)) {
		// (a past operator reads steps before the update that are there)
		if (j == needs.from && (j || !in_past)) ++needs.from;
		else needs.but.insert(j);
	}
	// A restart can ask the comparison before the update's first
	// step. The beginning of the run stays on the run's own clock.
	if (!needs.from) needs.run = k;
	return needs;
}

// Only a numeral on the right can be the bound of a written start.
template <NodeType node>
static tref clock_bound(tref w, typename node::type op) {
	using tau = tree<node>;
	if (!tau::get(w).child_is(tau::constraint)) return nullptr;
	const auto& c = tau::get(w)[0][0];
	return c.is(op) && c.children_size() == 2 && c[1].is(tau::num)
		? c.second() : nullptr;
}

// Steps known to exist when n has the given truth value. Shared
// subformulas can be reached along many paths with the same value.
template <NodeType node>
static known_steps steps_known(tref n, bool value,
	std::map<std::pair<tref, bool>, known_steps>& found)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	known_steps known;
	if (!t.is(tau::wff) || !t.has_child()) return known;
	if (t.child_is(tau::wff_parenthesis))
		return steps_known<node>(t[0].first(), value, found);
	if (t.child_is(tau::wff_neg))
		return steps_known<node>(t[0].first(), !value, found);
	if (t.child_is(value ? tau::wff_and : tau::wff_or)) {
		if (auto it = found.find({ n, value }); it != found.end())
			return it->second;
		for (tref c : t[0].get_children())
			known.also(steps_known<node>(c, value, found));
		return found[{ n, value }] = known;
	}
	if (t.child_is(tau::constraint)) {
		tref c = t.first();
		if (tau::get(c)[0].children_size() != 2) return known;
		const int_t k = constraint_numeral<node>(c);
		if (k == std::numeric_limits<int_t>::max()) return known;
		for (int_t s : { int_t{ 0 }, k, k + 1 })
			if (ctn_holds_at<node>(c, s) == value)
				return known.from = s, known;
		return known;
	}
	if (value && t.child_is(tau::wff_sometimes)) {
		if (tref k = clock_bound<node>(t[0].first(), tau::ctn_gteq))
			known.fixed = get_payload_int<node>(tau::get(k));
		return known;
	}
	if (!is_atomic_fm<node>(n)) return known;
	known_steps read;
	const trefs reads = reads_of<node>(n);
	for (tref v : reads) {
		if (!is_ltl_guard_stream(get_var_name<node>(v))) return known;
		read.need_end<node>(v);
	}
	if (reads.empty()) return known;
	// the value the comparison has where the hidden stream is 1
	use_hooks_guard<node> hooks_on(true);
	const auto& held = tau::get(tau::reget(end_guards_held<node>(n)));
	return (value ? held.equals_T() : held.equals_F()) ? read : known;
}

// In a printed answer a plain comparison already asks for the step it
// reads. Leave its end guard implicit. If a normal form has separated
// the guard from the comparison, x[k] = x[k] asks for that step alone.
// The stored formula keeps the guards, even when printed under another
// trace semantics.
template <NodeType node>
tref written_trace_guards(tref fm, const htrefs& texts) {
	using tau = tree<node>;
	if (!reads_ltl_guard_stream<node>(fm)) return fm;
	use_hooks_guard<node> hooks_off(false);
	auto step_read = [](tref g) { return step_of_read<node>(
		tau::get(g).find_top(is_child<node, tau::io_var>)); };
	auto visible = [](tref v) {
		return is_child<node, tau::io_var>(v)
			&& !is_engine_hidden_stream_name(get_var_name<node>(v));
	};
	std::map<std::pair<tref, bool>, known_steps> found;
	auto guard = [](tref n) {
		return is_atomic_fm<node>(n) && reads_ltl_guard_stream<node>(n);
	};
	auto required = [&](tref n, bool value) {
		return !steps_known<node>(n, value, found).none();
	};
	auto implicit = [&](tref n) {
		const auto& t = tau::get(n);
		const bool both = t.child_is(tau::wff_and);
		if (!both && !t.child_is(tau::wff_or)) return n;
		for (size_t i = 0; i < 2; ++i) {
			tref g = t[0].child(i), a = t[0].child(1 - i);
			if (!guard(g) || !is_read_comparison<node>(a)
				|| is_negated_comparison<node>(a) == both
				|| !required(g, both)) continue;
			tref at = step_read(g);
			if (tau::get(a).find_top([&](tref v) {
				return visible(v) && tau::subtree_equals(
					step_of_read<node>(v), at); }))
					return tau::trim_right_sibling(a);
		}
		return n;
	};
	fm = post_order<node>(fm).apply_unique(implicit, while_is_formula<node>);
	subtree_map<node, tref> shown;
	tref stream = nullptr;
	for (tref g : tau::get(fm).select_top(guard)) {
		const bool present = required(g, true);
		if (!present && !required(g, false)) {
			// A comparison with other operands keeps them.
			shown.emplace(g, end_guards_held<node>(g));
			continue;
		}
		if (!stream) {
			stream = tau::get(fm).find_top(visible);
			// A comparison that folded away may have held the
			// only stream of the entry.
			for (const htref& text : texts) {
				if (stream) break;
				stream = tau::get(text).find_top(visible);
			}
		}
		tref at = step_read(g);
		// When only the length remains, the stream's value is arbitrary.
		tref read = stream ? tau::get(tau::bf, io_var_read_at<node>(stream, at))
			: build_io_var_at<node>(node::output_variable(),
				build_var_name<node>("o1"), at, untyped_type_id<node>());
		shown.emplace(g, present ? tau::build_bf_eq(read, read)
			: tau::build_bf_neq(read, read));
	}
	return shown.empty() ? fm : rewriter::replace<node>(fm, shown);
}

// The first since or trigger in @p fm with a read of a later step `x[t+k]`
// inside, nullptr when there is none.
template <NodeType node>
static tref past_reads_ahead(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		return is_child_past_quantifier<node>(n)
			&& tau::get(n).find_top(is<node, tau::fwd_shift>); });
}

// The reads guard_reads_outside_trace has named in the command being run, so
// that the several passes of one command name each once. The REPL clears it
// before each command and api::reset clears it, so an equal command, or one
// after a reset, warns again.
inline std::set<std::string>& finite_trace_warned() {
	static thread_local std::set<std::string> warned;
	static const bool reset_registered =
		(on_reset([] { finite_trace_warned().clear(); }), true);
	(void)reset_registered;
	return warned;
}

// How a formula is asked: whether it is wanted true, or false, at every step that
// the innermost temporal operator around it reaches, or at one of them alone. Under
// `<->` it is asked in both ways.
struct asked_as {
	bool true_at_all = false, true_at_one = false,
		false_at_all = false, false_at_one = false;
	auto operator<=>(const asked_as&) const = default;
	asked_as negated() const {
		return { false_at_all, false_at_one, true_at_all, true_at_one }; }
	asked_as both() const {
		const bool all = true_at_all || false_at_all,
			one = true_at_one || false_at_one;
		return { all, one, all, one };
	}
	// The operand of an operator that asks it at @p every step, or at some.
	asked_as below(bool every) const {
		const bool t = true_at_all || true_at_one,
			f = false_at_all || false_at_one;
		return every ? asked_as{ t, false, false, f }
			: asked_as{ false, t, f, false };
	}
	// The operand @p i of the formula with the operator @p op.
	asked_as operand(size_t op, size_t i) const {
		const int way = operand_way(op, i);
		if (way <= 0) return way ? negated() : both();
		return is_temporal_op(op) ? below(keeps_going(op, i)) : *this;
	}
};

// The two readings of one specification, guarded but not yet lowered.
template <NodeType node>
result<bool> read_orders_agree(tref a, tref b);

enum class trace_position { outside, future, past };

struct trace_context {
	trace_position position = trace_position::outside;
	known_steps known{};
	asked_as as{};
	auto operator<=>(const trace_context&) const = default;
};

// The game sets this stream to 1 at each step of the trace.
template <NodeType node>
static tref trace_alive_at(tref off) {
	using tau = tree<node>;
	const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
	return tau::build_bf_eq(build_io_var_at<node>(node::output_variable(),
		build_var_name<node>(ltl_alive_stream), off, type),
		build_bf_t_type<node>(type));
}

// A stream table read at an open argument, `at' & low | at & high` (table_at). Each entry is
// a stream of its own, and the argument selects which of them are read. A product that was
// written reads its factors whatever they are: the names of the entries tell the two apart.
template <NodeType node>
struct table_choice {
	using tau = tree<node>;
	tref at, low, high;

	static std::optional<table_choice> of(tref n) {
		const auto x = shaped(n);
		if (!x) return {};
		const tref a = first_entry(x->low), b = first_entry(x->high);
		if (!a || !b || !is_above(a, b)) return {};
		return x;
	}

private:
	static std::optional<table_choice> shaped(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_or)) return {};
		const auto& l = tau::get(t[0].first());
		const auto& r = tau::get(t[0].second());
		if (!l.child_is(tau::bf_and) || !r.child_is(tau::bf_and)) return {};
		// at an argument x' the hooks leave `x & low | x' & high`
		const tref no = l[0].first(), at = r[0].first();
		if (!is_not(no, at) && !is_not(at, no)) return {};
		return table_choice{ at, l[0].second(), r[0].second() };
	}
	static bool is_not(tref x, tref y) {
		const auto& t = tau::get(x);
		return t.child_is(tau::bf_neg) && tau::subtree_equals(t[0].first(), y);
	}
	// The entry that is read where each open argument is 0.
	static tref first_entry(tref n) {
		while (const auto x = shaped(n)) n = x->low;
		const trefs reads = reads_of<node>(n);
		return reads.size() == 1 ? reads.front() : nullptr;
	}
	// Whether @p y is the entry @p x of the same table at the same step with some argument
	// at 1 in place of 0: `o9.b101[t]` and `o9.b001[t]`. A field of a tuple can be named b0x.
	static bool is_above(tref x, tref y) {
		const std::string& a = get_var_name<node>(x);
		const std::string& b = get_var_name<node>(y);
		const size_t dot = a.rfind(".b");
		if (dot == std::string::npos || a.size() != b.size() || a == b
			|| a.find_first_not_of("01", dot + 2) != std::string::npos
			|| a.compare(0, dot + 2, b, 0, dot + 2) != 0
			|| !tau::subtree_equals(tau::get(x)[0].second(), tau::get(y)[0].second()))
				return false;
		for (size_t i = dot + 2; i < a.size(); ++i)
			if (a[i] != b[i] && (a[i] != '0' || b[i] != '1')) return false;
		return true;
	}
};

// Where the comparison @p a, or its negation, needs a read that @p missing holds for: T, F or a
// condition on the arguments of its tables, which can be bound variables. And what it says
// elsewhere, where such a read has no part in it. Neither has such a read. After `o9[s](0) = 1`
// alone, `o9[t-1](x) != 0` is true at x = 0 and open at x = 1.
template <NodeType node>
std::pair<tref, tref> where_it_misses(tref a, const auto& missing) {
	using tau = tree<node>;
	const use_hooks_guard<node> hooks_on(true);
	auto without = [&](tref n) { return with_reads<node>(n, [&](tref v) {
		return missing(v) ? tau::trim(build_bf_f_type<node>(tau::get(v).get_ba_type()))
			: nullptr; }); };
	// The table @p n with 1 for each entry that is missing and 0 for the others. An entry is
	// read where the meet of all its arguments is not 0, and this is the join of these meets:
	// `x & x'` selects nothing, though neither x nor x' has to be 0. Its arguments go to @p args.
	auto selected = [&](const auto& self, tref n, size_t type, subtree_set<node>& args) -> tref {
		poll_limits();
		const auto table = table_choice<node>::of(n);
		if (!table) return any_read<node>(n, missing) ? tau::_1(type) : tau::_0(type);
		args.insert(table->at);
		const tref low = self(self, table->low, type, args),
			high = self(self, table->high, type, args);
		if (tau::subtree_equals(low, high)) return low;
		const tref at = without(table->at);
		return tau::build_bf_or(tau::build_bf_and(tau::build_bf_neg(at), low),
			tau::build_bf_and(at, high));
	};
	std::map<tref, tref> done;
	auto needs = [&](const auto& self, tref n) -> tref {
		if (const auto it = done.find(n); it != done.end()) return it->second;
		poll_limits();
		const auto& t = tau::get(n);
		trefs of;
		if (is_child<node, tau::io_var>(n)) of = { missing(n) ? tau::_T() : tau::_F() };
		else if (is_logical_or_functional_quant<node>(n)) {
			// a join or a meet over a variable needs what it needs at some value of it
			tref some = self(self, t.second());
			const bool told = tau::get(some).equals_T() || tau::get(some).equals_F();
			// a name for the value of an operator (names_operator_value) has that one alone
			if (const auto& both = t[1]; !told && both.child_is(tau::wff_and)
				&& is_condition_of_comparison<node>(t.second())
				&& contains<node>(some, t.first()))
					some = tau::build_wff_and(without(both[0].first()), some);
			of = { told ? some : tau::build_wff_ex(t.first(), some, false) };
		} else if (const auto table = table_choice<node>::of(n)) {
			const size_t type = tau::get(table->at).get_ba_type();
			subtree_set<node> args;
			const tref part = selected(selected, n, type, args);
			of = { tau::build_bf_neq(part, tau::_0(type)) };
			for (tref x : args) of.push_back(self(self, x));
		} else for (tref c : t.children()) of.push_back(self(self, c));
		return done.emplace(n, tau::build_wff_or(of)).first->second;
	};
	const tref where = needs(needs, a);
	return { where, without(a) };
}

// Steps still needed by one comparison. Its domain conditions and the
// definitions of its operator values use the same test.
template <NodeType node>
struct comparison_steps {
	using tau = tree<node>;
	needed_steps plain, starred;
	// Each entry of a stream of functions is a stream of its own, and an update can find one
	// of them played at a step and another not. Those that the comparison needs for some
	// arguments alone stand here, with the condition on the arguments (where_it_misses).
	struct entries { bool star; needed_steps steps; tref where; };
	std::vector<entries> selected;
	std::string time = "t";
	bool future, wait = false;
	trefs lacking; // plain reads to name in a warning

	// @p in is the text that holds the reads @p of, null where some stand outside it.
	comparison_steps(const samples_read& of, const trace_guards<node>& g,
		const trace_context& here, tref in = nullptr)
		: future(here.position == trace_position::future)
	{
		const bool selects = g.update && in && tau::get(in).find_top([](tref n) {
			return table_choice<node>::of(n).has_value(); });
		std::vector<subtree_set<node>> reads; // those of each of @ref selected
		plain.more = of.plain, starred.more = of.starred;
		for (tref v : of.reads) {
			if (is_ltl_guard_stream(get_var_name<node>(v))) continue;
			const bool star = is_weak_read<node>(v);
			needed_steps k;
			k.from = lookback_of_trace<node>(v);
			if (g.update && (k.from || fixed_before_start<node>(v)))
				k = steps_of_update<node>(v, *g.update, here.position == trace_position::past);
			else if (!g.infinite && !k.from) k.need_end<node>(v);
			else if (g.infinite && star && fixed_before_start<node>(v)) wait = true;
			if (is_io_shift<node>(v) || is_io_ahead<node>(v))
				time = get_var_name<node>(time_of_read<node>(v));
			if (selects && !k.none()) {
				size_t i = 0;
				while (i < selected.size() && !(selected[i].star == star
					&& selected[i].steps == k)) ++i;
				if (i == selected.size()) {
					selected.push_back({ star, k, nullptr });
					reads.emplace_back();
				}
				reads[i].insert(v);
			} else (star ? starred : plain).also(k);
			if (!star && g.warn) {
				k.but_for(here.known);
				if (!k.none()) lacking.push_back(v);
			}
		}
		for (size_t i = 0; i < selected.size(); ++i) {
			auto& x = selected[i];
			x.where = where_it_misses<node>(in, [&](tref v) {
				return reads[i].contains(v); }).first;
			if (tau::get(x.where).equals_T())
				(x.star ? starred : plain).also(std::exchange(x.steps, {}));
			else if (tau::get(x.where).equals_F()) x.steps = {};
		}
		// An update checks missing plain samples against the played history.
		if (g.update) starred.beside(plain);
		for (auto& x : selected) {
			x.steps.beside(plain);
			if (x.star) x.steps.beside(starred);
			x.steps.but_for(here.known);
		}
		std::erase_if(selected, [](const entries& x) { return x.steps.none(); });
		starred.but_for(here.known);
		plain.but_for(here.known);
		if (!g.past_end) {
			// Opposite ends must be guarded together.
			if ((starred.from && (plain.ahead || plain.fixed))
				|| (plain.from && (starred.ahead || starred.fixed))) wait = true;
			plain.ahead = plain.fixed = starred.ahead = starred.fixed = 0;
		}
	}

	// Only in a future statement can F [t >= k] ask for a fixed step.
	tref present(const needed_steps& k) const {
		tref all = nullptr;
		auto add = [&](tref x) { all = all ? tau::build_wff_and(all, x) : x; };
		if (k.ahead) add(trace_alive_at<node>(step_after<node>(
			build_io_time_offset<node>(time), k.ahead)));
		if (k.fixed) add(future
			? tau::build_wff_sometimes(step_clock<node>(tau::ctn_gteq, time, k.fixed))
			: trace_alive_at<node>(tau::get_integer(k.fixed)));
		if (k.from) add(step_clock<node>(tau::ctn_gteq, time, k.from));
		if (k.run) add(step_clock<node>(tau::ctn_gteq, run_time_variable, k.run));
		for (tref x : k.more) add(x);
		for (int_t j : k.but) add(step_clock<node>(tau::ctn_neq, time, j));
		return all;
	}
	tref absent(const needed_steps& k) const {
		return k.only_from()
			? step_clock<node>(tau::ctn_lt, time, k.from)
			: tau::build_wff_neg(present(k));
	}
	// A negated comparison exchanges the answers at a missing step.
	tref guard(const needed_steps& k, bool holds, tref x) const {
		if (k.none()) return x;
		return holds ? tau::build_wff_or(absent(k), x)
			: tau::build_wff_and(present(k), x);
	}
	bool has_all(bool star) const {
		return (star ? starred : plain).none() && std::ranges::none_of(selected,
			[star](const entries& x) { return x.star == star; });
	}
	// Whether a star decides at every step and for all arguments.
	bool star_always() const { return starred.never && has_all(false); }
	// On infinite traces the comparison stays open if a plain sample
	// is missing, even where a starred one is missing too.
	tref star_decides() const {
		tref has = present(plain), lacks = starred.never || starred.none()
			? nullptr : absent(starred);
		for (const entries& x : selected) {
			const tref at = x.steps.never ? x.where
				: tau::build_wff_and(absent(x.steps), x.where);
			if (x.star) lacks = lacks ? tau::build_wff_or(lacks, at) : at;
			else {
				const tref no = tau::build_wff_neg(at);
				has = has ? tau::build_wff_and(has, no) : no;
			}
		}
		return !lacks ? has : has ? tau::build_wff_and(has, lacks) : lacks;
	}
};

// A fixed starred read which an update never has can take any value.
// It survives only where a missing plain read decides first.
template <NodeType node>
static tref unmarked_read(tref x, const step_missing* update) {
	if (update) x = replace_read_values<node>(x, false, [&](tref v) {
		return is_weak_read<node>(v) && is_io_initial<node>(v) && (*update)(v, 0); });
	return conditions_unmarked<node>(strip_weak_marks<node>(x));
}

template <NodeType node>
static void warn_missing_step(result<tref>& r, tref v, tref c) {
	using tau = tree<node>;
	const std::string why = is_io_ahead<node>(v)
		? "reads past the end of a finite trace at its last steps, where "
			"the comparison is false; a starred read (x[t+k*]) is true "
			"there"
		: is_io_initial<node>(v)
		? "reads a step a shorter finite trace does not have, where the "
			"comparison is false; a starred read (x[k*]) is true there"
		: "reads before step 0 at its first steps, where the comparison "
			"is false; a starred read (x[t-k*]) is true there, or guard "
			"it with a clock ([t > 0] -> ...)";
	// one per stream and offset, whatever type it is printed with
	auto& warned = finite_trace_warned();
	if (warned.size() > 4096) warned.clear();
	if (warned.insert(get_var_name<node>(v) + "["
		+ TAU_TO_STR(tau::trim(v)) + "]" + why).second)
			r.warning(TAU_TO_STR(v) + " is asked at every step here and "
				+ why, {{label::value, truncate_for_message(
					TAU_TO_STR(c))}});
}

// A fixed bit keeps every other occurrence in the same order on
// both sides of the validity check, even for identical comparisons.
template <NodeType node>
struct mixed_read {
	tref choice, plain, star, comparison;
	comparison_steps<node> steps;
	trefs of;
	bool negated;

	// A self-comparison asks for the step using the user's own stream.
	std::string advice() const {
		auto guard = [&](bool weak, bool exists) {
			const auto& k = weak ? steps.starred : steps.plain;
			std::string text;
			auto add = [&](const std::string& part) {
				if (!text.empty()) text += exists ? " && " : " || ";
				text += part;
			};
			if (k.from) add("[" + steps.time
				+ (exists ? " >= " : " < ") + std::to_string(k.from) + "]");
			for (tref v : of) {
				if (is_weak_read<node>(v) != weak) continue;
				if (is_io_initial<node>(v)
					? !k.fixed || get_io_time_point<node>(v) != k.fixed
					: !k.ahead || forward_offset<node>(v) != k.ahead) continue;
				const auto x = TAU_TO_STR(strip_weak_marks<node>(v));
				add(x + (exists ? " = " : " != ") + x);
			}
			return text;
		};
		const std::string first = guard(true, negated)
			+ (negated ? " && " : " || ")
			+ TAU_TO_STR(strip_weak_marks<node>(comparison));
		const std::string second = guard(false, !negated)
			+ (negated ? " || (" : " && (") + first + ")";
		auto where = [](const needed_steps& k) {
			return k.from ? "before" : k.ahead ? "after"
				: k.fixed ? "at the fixed position" : "that a function reads";
		};
		const std::string why = "Each read in " + TAU_TO_STR(comparison)
			+ " is a quantifier. The plain read says there is a step "
			+ where(steps.plain) + ", the starred read says for every step "
			+ where(steps.starred) + ". Where both steps are missing, "
			"the two orders give T and F and the formula depends on the order. ";
		if (!steps.plain.more.empty() || !steps.starred.more.empty()) return why
			+ "Write the text of the function in place of its call, and the order you mean";
		return why + "Write the order you mean\n  " + first + "\n  " + second;
	}
};

// Guard the comparison as typed, before lowering or copying it.
// Each occurrence can have its own context and its own read order.
// A plain read requires its step and a starred read is vacuous without it. On finite
// traces both orders are checked where both kinds can be missing (docs/design/time.md).
// On infinite traces only a missing starred read with all plain reads present decides
// the comparison here. The other cases need the start at step 0, or the history that an
// update was played on.
// In an update it decides only for the arguments of a function that select a missing entry.
template <NodeType node>
result<tref> guard_reads_outside_trace(tref fm, const trace_guards<node>& g) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || (g.infinite ? !has_weak_read<node>(fm) : reads_as_written))
		return r.with_value(fm);
	use_hooks_guard<node> hooks_off(false);
	// A call can supply reads to a comparison only after expansion.
	std::set<tref> calling;
	if (!g.with_calls)
		for (tref w : tau::get(fm).select_top(is<node, tau::wff>))
			if (calls_definition<node>(w)) calling.insert(w);
	comparison_reads<node> reads{ g.reads };
	tref refused = nullptr;
	size_t deferred = 0; // a name keeps its mark while a read in its scope waits
	std::vector<mixed_read<node>> mixed;
	size_t next = 0;
	auto choose = [&](tref plain, tref star) {
		std::string name;
		do name = "o_read_order_" + std::to_string(next++);
		while (is_declared_stream<node>(name) || tau::get(fm).find_top(
			[&](tref x) { return is_io_var<node>(x)
				&& get_var_name<node>(x) == name; }));
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		const tref bit = tau::build_bf_eq(build_out_var_at_n<node>(name, 0,
			type), tau::_1(type));
		return tau::build_wff_conditional(bit, plain, star);
	};
	// With a comparison a, guard its text c (including any operator
	// bindings). With no a, c is a condition or definition required
	// only where the missing steps leave the answer undecided. The reads
	// `of` are those of the text `in`.
	auto guard = [&](tref c, tref a, tref in, samples_read of,
		const trace_context& here) -> tref
	{
		comparison_steps<node> s(of, g, here, reads.uses_a_read(in) ? nullptr : in);
		if (s.wait) return ++deferred, c;
		auto star_decides = [&] {
			return unmarked_read<node>(s.star_decides(), g.update); };
		if (!a) {
			if (s.star_always()) return tau::_T();
			tref x = unmarked_read<node>(c, g.update);
			if (g.infinite && s.has_all(true)) return x;
			if (g.update) return tau::build_wff_or(star_decides(), x);
			s.plain.also(s.starred);
			return s.guard(s.plain, true, x);
		}
		tref x = g.past_end ? unmarked_read<node>(c, g.update)
			: strip_weak_marks<node>(c, is_io_shift<node>);
		if (s.has_all(true) && (g.infinite || s.plain.none())) return x;
		if (!refused && g.refuse_orders_over_bits
			&& pack_is_lowered_comparison<node>(a)) refused = c;
		const bool negated = is_negated_comparison<node>(a, g.types);
		const bool both = !g.infinite && !s.plain.none() && !s.starred.none();
		if (!both && (negated ? here.as.false_at_all : here.as.true_at_all))
			for (tref v : s.lacking) warn_missing_step<node>(r, v, a);
		if (s.star_always()) return negated ? tau::_F() : tau::_T();
		if (g.infinite) return negated
			? tau::build_wff_and(tau::build_wff_neg(star_decides()), x)
			: tau::build_wff_or(star_decides(), x);
		// In a positive comparison a plain read requires its step and
		// a starred read holds without it. Try each kind outermost.
		const tref p = s.guard(s.plain, negated, s.guard(s.starred, !negated, x));
		if (!both) return p;
		const tref w = s.guard(s.starred, !negated, s.guard(s.plain, negated, x));
		const tref choice = choose(p, w);
		mixed.push_back({ choice, p, w, a, std::move(s), std::move(of.reads), negated });
		return choice;
	};

	// by occurrence: one comparison can stand inside and outside a since
	std::map<std::tuple<tref, trace_context, size_t>, tref> done;
	std::map<std::pair<tref, bool>, known_steps> found;
	auto rebuild = [&](auto& self, tref n, trace_context here) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::bf) || t.is(tau::ba_constant) || (!g.with_calls
			&& (t.is(tau::rec_relation) || asks_values<node>(n)
				|| calling.contains(n)))) return n;
		constexpr int_t all = std::numeric_limits<int_t>::max();
		auto& [position, known, as] = here;
		if (g.over_infinite && g.over_infinite->contains(n))
			known.from = known.ahead = known.fixed = all;
		const std::tuple key{ n, here, reads.scope() };
		if (auto it = done.find(key); it != done.end()) return it->second;
		// Two occurrences with a plain and a starred read choose their orders apart.
		auto keep = [&, orders = mixed.size()](tref x) {
			if (mixed.size() == orders) done[key] = x;
			return x;
		};
		const tref named = named_comparison<node>(n);
		if (named || is_read_comparison<node>(n)) {
			if (g.lowered_only && !t.find_top(pack_lowers<node>)) return keep(n);
			samples_read of = reads.of(n);
			if (g.infinite && std::ranges::none_of(of.reads, is_weak_read<node>))
				return keep(n);
			// Each half is decided by its own reads. `1 <= o1[t] <= o2[t+1]`
			// asks `1 <= o1[t]` at the last step too.
			if (t.child_is(tau::bf_interval)
				&& (g.infinite || !of.only_reads() || reads.uses_a_read(n)
					|| std::ranges::any_of(of.reads, can_leave_trace<node>)))
				if (tref both = comparisons_of_interval<node>(n))
					return keep(self(self, both, here));
			return keep(guard(n, named ? named : n, n, std::move(of), here));
		}
		if (names_operator_value<node>(n)) {
			const auto& both = tau::get(t[0].second())[0];
			tref says = both.first(), a = both.second();
			const size_t before = deferred;
			reads.open(n);
			tref x = self(self, a, here);
			reads.close();
			const bool waits = g.lowered_only || !g.past_end || deferred != before;
			if (!waits) says = guard(says, nullptr, says, reads.of(says), here);
			return keep(waits && x == a ? n
				: with_operator_value<node>(n, says, x, waits));
		}
		if (has_condition<node>(n)) {
			tref a = t[0].first(), c = t[0].second();
			tref x = self(self, a, here);
			if ((g.lowered_only || g.infinite) && x == a) return keep(n);
			tref out = nullptr;
			for (tref p : comparisons_with_condition<node>(a, c)) {
				tref y = guard(c, nullptr, p, reads.of(p), here);
				out = out ? tau::build_wff_and(out, y) : y;
			}
			return keep(tau::build_wff_and(x, out));
		}
		// a call that is left hides the comparisons that use its argument
		if (!g.call && t.child_is(tau::wff_ref) && reads.uses_a_read(n)
			&& std::ranges::any_of(reads.of(n).reads, is_weak_read<node>))
				return ++deferred, n;
		const bool formula = t.is(tau::wff) && t.has_child();
		const bool past = formula && is_past_op(t[0].value.nt);
		const bool future = formula && is_future_op(t[0].value.nt);
		if (past) position = trace_position::past;
		else if (future && position == trace_position::outside)
			position = trace_position::future;
		// a temporal operator asks its operands at other steps, a past one
		// at earlier ones too
		if (past && known.from != all) known.from = 0;
		if ((past || future) && known.ahead != all) known.ahead = 0;
		if (!g.infinite && (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)))
			known.also(steps_known<node>(n, t.child_is(tau::wff_and), found));
		const bool implication = !g.infinite && (t.is(tau::wff_imply) || t.is(tau::wff_rimply));
		const tref x = rewrite_children<node>(n, [&](tref c, size_t i) {
			trace_context there{ position, known, as.operand(t.value.nt, i) };
			// The premise matters when the conclusion fails and vice versa.
			if (implication) there.known.also(steps_known<node>(t.child(1 - i),
				operand_way(t.value.nt, 1 - i) < 0, found));
			return self(self, c, there);
		});
		return keep(!g.call || !t.child_is(tau::wff_ref) ? x
			: g.call(x, [&reads](tref a) { return reads.of(a); }));
	};
	tref out = rebuild(rebuild, fm, trace_context{ .as = { .true_at_one = g.warn } });
	if (refused) return r.with_error(code::unsupported_operation,
		std::string(order_over_bits_message),
		{{label::value, truncate_for_message(TAU_TO_STR(refused))}});
	if (mixed.empty()) return r.with_value(out);
	subtree_map<node, tref> fixed;
	const trefs formulas = top_formulas<node>(out);
	for (const auto& m : mixed) {
		fixed[m.choice] = m.plain;
		for (tref w : formulas) {
			const tref p = rewriter::replace<node>(w, m.choice, m.plain);
			if (p == w) continue;
			const tref s = rewriter::replace<node>(w, m.choice, m.star);
			TAU_TRY(bool same, read_orders_agree<node>(p, s));
			if (!same) return r.with_error(code::unsupported_operation, m.advice());
		}
	}
	return r.with_value(rewriter::replace<node>(out, fixed));
}

/** @internal @copydoc refuse_orders_over_bits @endinternal */
template <NodeType node>
result<void> refuse_orders_over_bits(tref fm) {
	result<void> r;
	trace_guards<node> check;
	check.refuse_orders_over_bits = true;
	TAU_TRY([[maybe_unused]] tref guarded,
		guard_reads_outside_trace<node>(fm, check));
	return r;
}

// @p fm with the comparisons of each formula in it that is read now constrained
// (guard_reads_outside_trace) and then written over the bits, with its terms: a
// command, a specification, one formula or one term. Its definitions, and a
// formula or a term that calls one, stay as they were typed, for the expansion
// (nso_rr_apply).
template <NodeType node>
result<tref> comparisons_over_finite(tref fm, const trace_guards<node>& g) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(fm, guard_reads_outside_trace<node>(fm, g));
	if (!fm || reads_untyped || !tau::get(fm).find_top(pack_lowers<node>))
		return r.with_value(fm);
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> m;
	for (tref w : tau::get(fm).select_top(is<node>({
		tau::wff, tau::bf, tau::ref, tau::rec_relation })))
	{
		if (tau::get(w).is(tau::rec_relation) || tau::get(w).is(tau::ref)
			|| (!g.with_calls && calls_definition<node>(w))) continue;
		TAU_TRY(tref lowered, pack_lower_readings<node>(w));
		if (lowered != w) m[w] = lowered;
	}
	return r.with_value(m.empty() ? fm : rewriter::replace<node>(fm, m));
}

/** @internal @copydoc waits_for_expansion @endinternal */
template <NodeType node>
bool waits_for_expansion(tref fm) {
	using tau = tree<node>;
	return fm && (holds_partial_cast<node>(fm)
		|| (!texts_around.empty()
			&& tau::get(fm).find_top(is_calling_constant<node>))
		|| (ltl_finite_routing() && !reads_as_written
			&& (tau::get(fm).find_top(is<node, tau::rec_relation>)
				|| calls_definition<node>(fm))));
}

/** @internal @copydoc reget_read_now @endinternal */
template <NodeType node>
tref reget_read_now(tref fm) {
	using tau = tree<node>;
	if (!waits_for_expansion<node>(fm)) return tau::reget(fm);
	// The main formula alone cannot see a conversion in a body.
	if (holds_partial_cast<node>(fm)) return fm;
	subtree_map<node, tref> m;
	for (tref w : tau::get(fm).select_top(is<node>({
		tau::wff, tau::rec_relation })))
			if (!waits_for_expansion<node>(w))
				if (tref x = tau::reget(w); x != w) m[w] = x;
	use_hooks_guard<node> hooks_off(false);
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

/** @internal @copydoc reget_canonized @endinternal */
template <NodeType node>
tref reget_canonized(tref fm) {
	std::optional<use_hooks_guard<node>> hooks_off;
	if (waits_for_expansion<node>(fm)) hooks_off.emplace(false);
	return canonize_quantifier_ids<node>(reget_read_now<node>(fm));
}

// @p fm, whose reads are values (reads_as_written), as it is at a step where
// all of them exist. A formula read over finite traces has the constraints of
// guard_reads_outside_trace beside its comparisons: those hold there, and `solve`
// takes none. What such a constraint says is left out: `[t >= k] && A` and
// `[t < k] || A` with a read k steps back or more in A. Any other one is the
// user's, as `[t < 1]` in `[t < 1] && o1[t-1] = 1`, and stays for `solve` to refuse.
// A normal form moves a constraint away from its comparison: with @p rewritten each
// one no deeper than the reads is decided.
template <NodeType node>
tref where_all_reads_exist(tref fm, bool rewritten = false) {
	using tau = tree<node>;
	auto lookback = [](tref n) {
		int_t back = 0;
		for (tref v : reads_of<node>(n))
			back = std::max(back, lookback_of_trace<node>(v));
		return back;
	};
	// `[t >= k]` (@p op) or `[t < k]` with k up to @p back
	auto decided = [](tref n, typename node::type op, int_t back) {
		const tref k = clock_bound<node>(n, op);
		return k && get_payload_int<node>(tau::get(k)) <= back;
	};
	auto held = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff)) return n;
		const bool all = t.child_is(tau::wff_and);
		if (!all && !t.child_is(tau::wff_or)) return n;
		trefs parts = all ? get_cnf_wff_clauses<node>(n) : get_dnf_wff_clauses<node>(n);
		if (std::ranges::none_of(parts, [](tref p) {
			return tau::get(p).child_is(tau::constraint); })) return n;
		int_t back = 0;
		for (tref p : parts) back = std::max(back, lookback(p));
		if (!std::erase_if(parts, [&](tref p) {
			return decided(p, all ? tau::ctn_gteq : tau::ctn_lt, back); })) return n;
		return all ? tau::build_wff_and(parts) : tau::build_wff_or(parts);
	};
	fm = end_guards_held<node>(strip_weak_marks<node>(fm));
	const int_t back = lookback(fm);
	if (back == 0) return fm;
	if (!rewritten) return post_order<node>(fm).apply_unique(held);
	subtree_map<node, tref> m;
	for (tref n : tau::get(fm).select_all(is<node, tau::wff>)) {
		if (decided(n, tau::ctn_gteq, back)) m[n] = tau::_T();
		else if (decided(n, tau::ctn_lt, back)) m[n] = tau::_F();
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// In an entry returned to solve, [t < k] || A reduces to A from step k on.
template <NodeType node>
tref without_starts(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).is(tau::wff)) return fm;
	auto is_start = [](tref n) { return clock_bound<node>(n, tau::ctn_lt) != nullptr; };
	bool changed = false;
	trefs conjuncts = get_cnf_wff_clauses<node>(fm);
	for (tref& c : conjuncts) {
		trefs parts = get_dnf_wff_clauses<node>(c);
		const size_t starts = std::erase_if(parts, is_start);
		if (!starts || parts.empty()) continue;
		c = tau::build_wff_or(parts);
		changed = true;
	}
	return changed ? tau::build_wff_and(conjuncts) : fm;
}

// A delay adds steps before the start. An operand required throughout
// the stretch is true there, and one that ends it has no witness there.
template <NodeType node>
static tref guarded_statement(const tree<node>& op, const auto& bound,
	bool guard_left = true)
{
	using tau = tree<node>;
	auto operand = [&](size_t i) {
		return bound(keeps_going(op.value.nt, i), op.child(i)); };
	const tref a = guard_left ? operand(0) : op.first();
	return tau::get(tau::wff, is_binary_temporal_op(op.value.nt)
		? tau::get(op.value, a, operand(1)) : tau::get(op.value, a));
}

// A since or trigger still ranges from its original step 0. Only an
// update needs the left operand guarded too, since its reads of the
// omitted steps may not exist. Its clock counts from the start of the run.
template <NodeType node>
tref keep_past_ranges(tref part, int_t delta, const std::string& tvar,
	bool of_run = false)
{
	using tau = tree<node>;
	if (delta <= 0 || !holds_past_operator<node>(part)) return part;
	tref ctn = tau::get(tau::ctnvar,
		of_run ? std::string(run_time_variable) : tvar);
	tref num = tau::get_num(static_cast<uint64_t>(delta));
	tref from = tau::build_wff_ctn_gteq(ctn, num);
	tref before = tau::build_wff_ctn_lt(ctn, num);
	// inner operators first, so that an outer one keeps their guards
	std::function<tref(tref)> keep = [&](tref n) -> tref {
		if (!holds_past_operator<node>(n)) return n;
		tref m = rewrite_children<node>(n, [&](tref c, size_t) { return keep(c); });
		if (!is_child_past_quantifier<node>(m)) return m;
		return guarded_statement<node>(tau::get(m)[0], [&](bool holds, tref x) {
			return holds ? tau::build_wff_or(x, before) : tau::build_wff_and(x, from);
		}, of_run);
	};
	return keep(part);
}

// While the text of an update is read, which of its reads fall on a step
// that does not exist: its step 0 is a step of the run. Null otherwise.
inline thread_local const step_missing* missing_in_update = nullptr;

// The extent of the reading of an update's text; an empty @p missing reads
// it as any other text.
struct missing_in_update_scope {
	const step_missing missing;
	const scoped_value<const step_missing*> here{ missing_in_update,
		missing ? &missing : nullptr };
	explicit missing_in_update_scope(step_missing m) : missing(std::move(m)) {}
};

// Whether `part` reads some relative io variable at `t` or before.
template <NodeType node>
static bool reads_now_or_before(tref part) {
	return any_read<node>(part, [](tref v) {
		return !is_io_initial<node>(v) && forward_offset<node>(v) == 0; });
}

// The interpreter, fixpoint and normalization passes use these names.
template <NodeType node>
static bool zero_has_temporal(tref n) { return has_temporal<node>(n); }
template <NodeType node>
static tref zero_op(tref w) { return op_of<node>(w); }
template <NodeType node>
static bool zero_reads_relative(tref c) { return reads_stream_at_relative_time<node>(c); }

template <NodeType node>
tref ex_subs_based_elimination(tref var, tref ex_clause);

// Whether `c` is `always B` with no temporal operator, call or capture in B.
template <NodeType node>
static bool is_plain_always(tref c) {
	using tau = tree<node>;
	return tau::get(c).child_is(tau::wff_always)
		&& !tau::get(tau::get(c)[0].first()).find_top([](tref n) {
			const auto& t = tau::get(n);
			return is_temporal_quantifier<node>(n)
				|| t.is(tau::ref) || t.is(tau::capture);
		});
}

// The formula @p f without temporal operators with each local value that an
// equation gives written where it is used, and what does not speak of it beside
// its quantifier: `ex x (o1[t] = x && x = i1[t] && o2[t+1] = x)` as `o1[t] = i1[t] &&
// o2[t+1] = i1[t]`. Of several equations the one that reads no output counts,
// then one that reads no later step: with x = o1[t] the two rules would be
// joined by o1. The streams of a specification that is being read do not carry
// their directions yet, so these are taken from the declarations and the names.
// The equation stays, as `c = c`, where c looks back or reads a fixed step, which
// a start may not have. @p f itself where there is nothing to write.
template <NodeType node>
static tref local_values_written(tref f) {
	using tau = tree<node>;
	tref o = op_of<node>(f);
	if (!o) return f;
	const auto& t = tau::get(o);
	if (t.is(tau::wff_and)) {
		tref a = local_values_written<node>(t.first());
		tref b = local_values_written<node>(t.second());
		return a == t.first() && b == t.second() ? f
			: tau::build_wff_and(a, b);
	}
	if (!t.is(tau::wff_ex)) return f;
	tref x = t.first();
	tref scope = local_values_written<node>(t.second());
	trefs beside, of_x;
	for (tref c : get_cnf_wff_clauses<node>(scope))
		(contains<node>(c, x) ? of_x : beside).push_back(c);
	const auto& declared = *definitions<node>::instance().get_io_context();
	// how well the conjunct @p c gives x, 3 for not at all
	auto gives = [&](tref c) {
		const auto& eq = tau::get(c)[0];
		if (!eq.is(tau::bf_eq)) return 3;
		for (int side = 0; side < 2; ++side) {
			tref v = side ? eq.second() : eq.first();
			tref value = side ? eq.first() : eq.second();
			if (!tau::subtree_equals(tau::get(v).first(), x)
				|| contains<node>(value, x)) continue;
			if (has_lookahead<node>(value)) return 2;
			tref directed = resolve_io_vars<node>(declared, value);
			return any_read<node>(directed, is_output_var<node>) ? 1 : 0;
		}
		return 3;
	};
	bool written = false;
	if (!of_x.empty()) {
		auto best = std::ranges::min_element(of_x, {}, gives);
		if (gives(*best) < 3) {
			// the first equation is the one replaced
			std::rotate(of_x.begin(), best, std::next(best));
			tref all = all_of_them<node>(of_x);
			tref at_value = ex_subs_based_elimination<node>(x, all);
			written = at_value != all;
			// `c = c` where c is there at every step
			auto says_nothing = [](tref c) {
				const auto& eq = tau::get(c)[0];
				return eq.is(tau::bf_eq)
					&& tau::subtree_equals(eq.first(), eq.second())
					&& !any_read<node>(c, [](tref v) {
						return get_io_var_shift<node>(v) > 0 || is_io_initial<node>(v); });
			};
			if (written)
				for (tref c : get_cnf_wff_clauses<node>(at_value))
					if (!says_nothing(c)) beside.push_back(c);
		}
	}
	if (!written && beside.empty() && scope == t.second()) return f;
	// The quantifier stays also where a binder would capture the value.
	if (!written && !of_x.empty()) beside.push_back(tau::build_wff_ex(x,
		all_of_them<node>(of_x), false));
	return beside.empty() ? tau::_T() : all_of_them<node>(beside);
}

// The steps where a formula can be true and where it can be false.
// The delay writes guards. Coverage and revision use sets of intervals.
template <typename Steps>
struct step_truth : Steps {
	using value = typename Steps::value;
	bool reverse; // Keep the order of the guards in `a <- b` as `a || !b`.
	static value neg(value a) {
		std::swap(a.first, a.second);
		return a;
	}
	static value conj(const value& a, const value& b) {
		return { Steps::both(a.first, b.first), Steps::either(a.second, b.second) };
	}
	value disj(const value& a, const value& b) const {
		const auto& x = reverse ? b : a;
		const auto& y = reverse ? a : b;
		return { Steps::either(x.first, y.first), Steps::both(x.second, y.second) };
	}
};

// A missing guard imposes no condition on the step.
template <NodeType node>
struct step_requirements {
	using tau = tree<node>;
	using value = std::pair<tref, tref>;
	static tref all() { return nullptr; }
	static tref none() { return tau::_F(); }
	static value clock(tref w, tref) { return { w, tau::build_wff_neg(w) }; }
	static tref both(tref a, tref b) {
		return a && b ? tau::build_wff_and(a, b) : a ? a : b;
	}
	static tref either(tref a, tref b) {
		return a && b ? tau::build_wff_or(a, b) : nullptr;
	}
	static value ite(value c, value a, value b) {
		auto rule = [c](tref x, tref y) {
			return both(either(c.second, x), either(c.first, y)); };
		return { rule(a.first, b.first), rule(a.second, b.second) };
	}
	static value iff(value a, value b) { return ite(a, b, { b.second, b.first }); }
};

// Only the clocks constrain the step. Compute both answers on one descent
// since `<->` and `^^` need both of each side. A formula that many calls bring shares its
// parts, so @p done keeps what each connective says and each part is read once.
template <NodeType node, typename Steps>
static typename Steps::value asked_of_the_step(tref w,
	std::unordered_map<tref, typename Steps::value>& done)
{
	using tau = tree<node>;
	tref o = op_of<node>(w);
	if (!o) return { Steps::all(), Steps::all() };
	const auto& t = tau::get(o);
	auto of = [&t, &done](size_t i) {
		return asked_of_the_step<node, Steps>(
			i < t.children_size() ? t.child(i) : nullptr, done);
	};
	if (t.is(tau::wff_t)) return { Steps::all(), Steps::none() };
	if (t.is(tau::wff_f)) return { Steps::none(), Steps::all() };
	if (t.is(tau::constraint)) return Steps::clock(w, o);
	if (is_quantifier<node>(o)) return of(t.children_size() - 1);
	if (!tau_lang::is_connective(t.value.nt)) return { Steps::all(), Steps::all() };
	if (auto it = done.find(o); it != done.end()) return it->second;
	typename Steps::value both = connective_value(t.value.nt,
		step_truth<Steps>{ {}, t.is(tau::wff_rimply) }, of);
	return done.emplace(o, std::move(both)).first->second;
}
template <NodeType node, typename Steps = step_requirements<node>>
static typename Steps::value asked_of_the_step(tref w) {
	std::unordered_map<tref, typename Steps::value> done;
	return asked_of_the_step<node, Steps>(w, done);
}

// The parts @p parts of the conjunction @p m, each to be read without the others:
// `[t > 0] && B` as `[t > 0]` and `[t > 0] -> B`, since B alone would read before step
// 0. What @p m asks of the step is a part of its own, which the parts that read back
// may assume. A part may not assume what another one asks: two that ask the same would
// excuse each other.
template <NodeType node>
static trefs reads_back_covered(trefs parts, tref m) {
	using tau = tree<node>;
	if (parts.size() < 2) return parts;
	auto first = std::ranges::find_if(parts, has_lookback<node>);
	if (first == parts.end()) return parts;
	tref asked = asked_of_the_step<node>(m).first;
	if (!asked) return parts;
	const bool stated = subtree_vec_contains<node>(parts, asked);
	for (auto it = first; it != parts.end(); ++it)
		if (it == first || has_lookback<node>(*it))
			*it = tau::build_wff_imply(asked, *it);
	if (!stated) parts.insert(parts.begin(), asked);
	return parts;
}

// The conjuncts of the body of the statement `always B` @p c (reads_back_covered).
template <NodeType node>
static trefs conjuncts_of_body(tref c) {
	tref body = tree<node>::get(c)[0].first();
	return reads_back_covered<node>(get_cnf_wff_clauses<node>(body), body);
}

// The formula @p m without temporal operators, or its negation with @p negate,
// as the conjunction of parts that read ahead by different steps, or as it is
// where there is no such part. A condition over two rules is the condition over
// each: `c -> (a && b)` is `(c -> a) && (c -> b)`, and a choice `c ? a : b` is
// `(c -> a) && (!c -> b)`. Under one condition a rule would move with the one
// beside it that reads ahead. Rules that share a local value are split once it is
// written out (local_values_written). Of a disjunction with a conjunction on both
// sides one side is split, so each step copies the other side once for each part
// and the text does not double with every operand.
template <NodeType node>
static trefs parts_by_reads_ahead(tref m, bool negate = false) {
	using tau = tree<node>;
	auto negated = [](tref f, bool n) {
		return n ? tau::build_wff_neg(f) : f; };
	const tref whole = negated(m, negate);
	tref o = op_of<node>(m);
	if (!o || !has_lookahead<node>(m)) return { whole };
	const auto& t = tau::get(o);
	auto apart = [](const trefs& parts) {
		const int_t k = max_forward_offset<node>(parts.front());
		for (size_t i = 1; i < parts.size(); ++i)
			if (max_forward_offset<node>(parts[i]) != k) return true;
		return false;
	};
	auto both = [&](tref a, tref b, bool n) -> trefs {
		trefs parts = parts_by_reads_ahead<node>(a, n);
		for (tref p : parts_by_reads_ahead<node>(b, n)) parts.push_back(p);
		if (!apart(parts)) return { whole };
		return reads_back_covered<node>(std::move(parts),
			tau::build_wff_and(negated(a, n), negated(b, n)));
	};
	// `a || b`, @p na and @p nb for the negation of a side
	auto either = [&](tref a, bool na, tref b, bool nb) -> trefs {
		for (int side = 0; side < 2; ++side) {
			trefs parts = parts_by_reads_ahead<node>(b, nb);
			if (parts.size() > 1) {
				tref other = negated(a, na);
				for (tref& p : parts) p = tau::build_wff_or(other, p);
				if (apart(parts)) return parts;
			}
			std::swap(a, b);
			std::swap(na, nb);
		}
		return { whole };
	};
	if (t.is(tau::wff_neg))
		return parts_by_reads_ahead<node>(t.first(), !negate);
	if (t.is(tau::wff_and) || t.is(tau::wff_or))
		return t.is(tau::wff_and) != negate
			? both(t.first(), t.second(), negate)
			: either(t.first(), negate, t.second(), negate);
	// `a -> b` is `!a || b`, and its negation `a && !b`
	if (t.is(tau::wff_imply) || t.is(tau::wff_rimply)) {
		tref a = t.is(tau::wff_imply) ? t.first() : t.second();
		tref b = t.is(tau::wff_imply) ? t.second() : t.first();
		return negate ? both(a, tau::build_wff_neg(b), false)
			: either(a, true, b, false);
	}
	trefs parts;
	if (t.is(tau::wff_conditional)) {
		parts = parts_by_reads_ahead<node>(
			quantifiers_over_time_detail::two_ways<node>(t.first(),
				negated(t.second(), negate), negated(t.child(2), negate), true));
	} else if (t.is(tau::wff_ex) && !negate) {
		tref written = local_values_written<node>(m);
		tref top = op_of<node>(written);
		if (top && !tau::get(top).is(tau::wff_ex))
			parts = parts_by_reads_ahead<node>(written);
	} else if (t.is(negate ? tau::wff_ex : tau::wff_all)) {
		parts = parts_by_reads_ahead<node>(t.second(), negate);
		if (parts.size() > 1) for (tref& p : parts)
			p = tau::build_wff_all(t.first(), p, false);
	}
	if (parts.size() > 1) return parts;
	return { whole };
}

// The clause @p c into @p out, `always (a && F b)` as `always a` and `always F b`:
// a rule beside an operator is a plain always statement of its own, and each
// other conjunct of the body one that holds the operator.
template <NodeType node>
static void rules_beside_operators(tref c, trefs& out) {
	using tau = tree<node>;
	if (!tau::get(c).child_is(tau::wff_always) || is_plain_always<node>(c)) {
		out.push_back(c);
		return;
	}
	trefs plain, others;
	for (tref m : conjuncts_of_body<node>(c)) {
		tref alone = tau::build_wff_always(m);
		if (is_plain_always<node>(alone)) plain.push_back(m);
		else others.push_back(alone);
	}
	if (plain.empty()) {
		out.push_back(c);
		return;
	}
	out.insert(out.end(), others.begin(), others.end());
	out.push_back(tau::build_wff_always(all_of_them<node>(plain)));
}

// The temporal statement @p s asked from step @p k on, with its operands as @p moved
// gives them: `G p` as `G ([t < k] || moved(p))`, `F p` as `F ([t >= k] && moved(p))`
// and `a U b` as `([t < k] || moved(a)) U ([t >= k] && moved(b))`. A past operator in
// it still sees the steps before k. nullptr for a since or a trigger.
template <NodeType node>
static tref statement_from(tref s, int_t k, const auto& moved) {
	using tau = tree<node>;
	const auto& t = tau::get(s);
	if (!t.has_child() || !is_future_op(t[0].value.nt)) return nullptr;
	const tref before = step_clock<node>(tau::ctn_lt,
		relative_time_variable<node>(s), k);
	return guarded_statement<node>(t[0], [&](bool holds, tref x) {
		return holds ? tau::build_wff_or(before, moved(x))
			: tau::build_wff_and(tau::build_wff_neg(before), moved(x));
	});
}

// Move each outer temporal statement to its own clock. A delay removes
// its forward reads, leaving it unchanged under any connective. nullptr where
// what remains outside all the statements reads ahead.
template <NodeType node>
static tref delay_statements_alone(tref fm) {
	using tau = tree<node>;
	subtree_map<node, tref> later, gone;
	for (tref s : tau::get(fm).select_top(is_child_temporal_quantifier<node>)) {
		gone.emplace(s, tau::_T());
		const int_t k = max_forward_offset<node>(s);
		if (!k) continue;
		// A past operator would see the extra steps of the delay.
		if (holds_past_operator<node>(s)) return nullptr;
		tref x = statement_from<node>(s, k,
			[k](tref part) { return delay_part<node>(part, k); });
		if (!x) return nullptr;
		later.emplace(s, x);
	}
	if (has_lookahead<node>(rewriter::replace<node>(fm, gone))) return nullptr;
	return later.empty() ? fm : rewriter::replace<node>(fm, later);
}

// A revision needs rules that read the present to stay at the step
// being played. Constants and updates split only plain G rules here.
// A decision or run can also move statements under connectives, then
// write their first steps. If that fails, leave the shared delay intact.
template <NodeType node>
tref delay_alone(tref fm, bool plain_only = false) {
	using tau = tree<node>;
	const int_t ahead = max_forward_offset<node>(fm);
	if (ahead == 0) return fm;
	if (!plain_only && (int64_t{ahead} + get_deepest_lookback<node>(fm)
			> std::numeric_limits<int_t>::max()
		|| tau::get(fm).find_top(is<node, tau::ref>)
		|| tau::get(fm).find_top(is<node, tau::capture>))) return fm;
	use_hooks_guard<node> hooks_off(false);
	const trefs as_written = get_cnf_wff_clauses<node>(fm);
	trefs clauses;
	for (tref c : as_written) rules_beside_operators<node>(c, clauses);
	bool moved = false;
	if (!plain_only) for (tref& c : clauses) {
		if (is_plain_always<node>(c)) continue;
		if (tau::get(c).find_top([](tref n) {
			return is_child_quantifier<node>(n) && has_temporal<node>(n); })) return fm;
		const int_t k = max_forward_offset<node>(c);
		const auto& t = tau::get(c);
		if (k == 0 || (is_child_temporal_quantifier<node>(c)
			&& !t.child_is(tau::wff_always))) continue;
		tref goal = t.child_is(tau::wff_always) ? t[0].first() : nullptr;
		const bool recurs = goal
			&& tau::get(goal).child_is(tau::wff_sometimes)
			&& !has_temporal<node>(tau::get(goal)[0].first());
		tref later = recurs ? delay_part<node>(c, k)
			: delay_statements_alone<node>(c);
		if (!later) return fm;
		c = later;
		moved = true;
	}
	// Rejoining moved statements can fold or expose conjuncts. Split
	// that result again for the plain rules only.
	if (moved) return delay_alone<node>(all_of_them<node>(clauses), true);
	trefs out;
	bool changed = clauses.size() != as_written.size();
	for (tref c : clauses) {
		if (!is_plain_always<node>(c) || !has_lookahead<node>(c)) {
			out.push_back(c);
			continue;
		}
		changed = true;
		trefs now;
		for (tref m : conjuncts_of_body<node>(c)) {
			for (tref p : parts_by_reads_ahead<node>(m)) {
				const int_t k = max_forward_offset<node>(p);
				if (!k) { now.push_back(p); continue; }
				tref before = step_clock<node>(tau::ctn_lt,
					relative_time_variable<node>(p), k);
				out.push_back(tau::build_wff_always(tau::build_wff_or(
					before, delay_part<node>(p, k))));
			}
		}
		if (!now.empty()) out.push_back(tau::build_wff_always(all_of_them<node>(now)));
	}
	return changed ? all_of_them<node>(out) : fm;
}

// Statements that cannot move separately share the maximum delay of
// the always part, including statements under connectives.
template <NodeType node>
result<tref> shift_forward_references_of_wff(tref fm, bool together = true) {
	using tau = tree<node>;
	result<tref> r;
	// the time constraints must reach the decision procedures unfolded
	use_hooks_guard<node> hooks_off(false);
	// a constant or an update, which speaks of the steps from a later one on
	const bool floats = tau_constant_shift || tau_value_shift
		|| missing_in_update;
	const bool alone = floats || !together;
	if (alone) fm = delay_alone<node>(fm, true);
	if (!has_lookahead<node>(fm)) return r.with_value(fm);
	// The command shifts the whole clause once its calls are expanded.
	if (defer_past_forward_shift
		&& tau::get(fm).find_top(is<node, tau::ref>))
		return r.with_value(fm);
	// With only past operators each conjunct still has its own start.
	const bool future = has_future_op<node>(fm);
	const bool bare_past = !future && holds_past_operator<node>(fm);
	trefs conjuncts = future || bare_past
		? get_cnf_wff_clauses<node>(fm) : trefs{ fm };
	// A registered definition can hide the future operator which
	// determines the grouping of a past clause.
	if (bare_past) {
		const call_definitions<node> defs =
			definitions_read_by_calls<node>(fm);
		for (tref c : conjuncts)
			if (calls_future_definition<node>(c, defs))
				return r.with_error(code::unsupported_operation,
					"a forward reference [t+k] in a formula with "
					"since or trigger whose future operator a call "
					"brings in is not supported",
					{{label::value, truncate_for_message(
						TAU_TO_STR(c))}});
	}
	auto as_written = [](tref c) {
		return truncate_for_message(TAU_TO_STR(c));
	};
	// Normalization can merge a positive G or a negative F into
	// the always part. A zero sign reads the operand both ways.
	auto joins_always_part = [](tref c) {
		if (tau::get(c).child_is(tau::wff_always)) return true;
		std::vector<std::pair<tref, int>> todo{ { c, 1 } };
		while (!todo.empty()) {
			const auto [n, read] = todo.back();
			todo.pop_back();
			const auto& t = tau::get(n);
			if (!t.is(tau::wff) || !t.has_child()) continue;
			const auto& op = t[0];
			if ((op.is(tau::wff_always) && read >= 0)
				|| (op.is(tau::wff_sometimes) && read <= 0)) return true;
			// A quantifier can move inside G. Another temporal
			// operator keeps the statement on its own clock.
			if (is_quantifier<node>(op.get()))
				todo.emplace_back(op.second(), read);
			else if (op.is(tau::wff_parenthesis)
				|| tau_lang::is_connective(op.value.nt))
				for (size_t i = 0; i < op.children_size(); ++i)
					todo.emplace_back(op.child(i), read * operand_way(op.value.nt, i));
		}
		return false;
	};
	// The since or trigger `st`, outside every statement, asked at step 0. The
	// bound moves with the clause (delay_part). `φ W F` is `always φ` as a clause
	// of its own, whose start is no other statement's: the always part of a clause
	// is delayed as one.
	auto past_at_start = [](tref st, const std::string& tvar) -> tref {
		return tau::build_wff_weak_until(tau::build_wff_or(
			step_clock<node>(tau::ctn_neq, tvar, 0), st), tau::_F());
	};
	// Whether a conjunct of `d` without a temporal operator reads a relative
	// stream.
	auto bare_reads = [&](tref d) {
		for (tref e : get_cnf_wff_clauses<node>(d))
			if (!has_temporal<node>(e) && reads_stream_at_relative_time<node>(e))
				return true;
		return false;
	};
	// An empty entry shares the maximum. A plain rule already
	// delayed on its own contributes to the maximum but stays put.
	int_t always_ahead = 0;
	std::vector<std::optional<int_t>> delays(conjuncts.size());
	for (size_t i = 0; i < conjuncts.size(); ++i) {
		tref c = conjuncts[i];
		const int_t k = max_forward_offset<node>(c);
		if (joins_always_part(c)) always_ahead = std::max(always_ahead, k);
		else delays[i] = k;
		if (alone && is_plain_always<node>(c)) delays[i] = 0;
	}
	// The command determines the trace semantics. Defer the whole
	// formula before any clause can be refused under the wrong one.
	if (defer_past_forward_shift)
		for (size_t i = 0; i < conjuncts.size(); ++i)
			if (delays[i].value_or(always_ahead) && holds_past_operator<node>(conjuncts[i]))
				return r.with_value(fm);
	// A guard at 0 moves with its statement. Fixed reads need none.
	auto with_start = [&](tref c) -> result<tref> {
		result<tref> r;
		auto refused = [&](const char* why) -> result<tref> {
			return r.with_error(code::unsupported_operation, why,
				{{label::value, as_written(c)}});
		};
		if (tau_constant_shift
			&& tau::get(c).find_top(is<node, tau::ref>))
				return refused("a forward reference [t+k] in a constant "
					"of type tau is not supported in a clause that calls "
					"a definition");
		const std::string tvar = relative_time_variable<node>(c);
		tref v = tau::get(tau::ctnvar, tvar);
		tref zero = tau::get_num(size_t{0});
		// @p body, true (@p holds) or false before the start
		auto bound = [&](bool holds, tref body) -> tref {
			return holds
				? tau::build_wff_or(tau::build_wff_ctn_lt(v, zero), body)
				: tau::build_wff_and(tau::build_wff_ctn_gteq(v, zero),
					body);
		};
		// A formula without a temporal operator is one invariant, and so is
		// a conjunct of a constant. Elsewhere a `t` under no operator is no
		// statement, and is refused as typed. Where each read is a variable
		// (reads_as_written) no step is asked for.
		if (!has_temporal<node>(c)) return r.with_value(
			(floats || (!future && !bare_past && !reads_as_written))
				&& reads_the_step<node>(c) ? bound(true, c) : c);
		if (tau_constant_shift)
			for (tref d : get_dnf_wff_clauses<node>(c))
				if (!has_future_op<node>(d)
					&& !reads_now_or_before<node>(d) && bare_reads(d))
					return refused("a forward reference [t+k] in a "
						"constant of type tau is not supported in a "
						"disjunct beside a temporal statement");
		subtree_map<node, tref> starts;
		for (tref st : tau::get(c).select_top(is_child_temporal_quantifier<node>)) {
			if (is_child_past_quantifier<node>(st))
				starts[st] = past_at_start(st, tvar);
			else if (reads_the_step<node>(st))
				starts[st] = guarded_statement<node>(tau::get(st)[0], bound);
		}
		if (auto whole = starts.find(c); whole != starts.end())
			return r.with_value(whole->second);
		return r.with_value(starts.empty() ? c
			: rewriter::replace<node>(c, starts));
	};
	for (size_t i = 0; i < conjuncts.size(); ++i) {
		tref& c = conjuncts[i];
		const int_t delta = delays[i].value_or(always_ahead);
		if (delta == 0) continue;
		// A finite trace could end within the delay.
		if (ltl_finite_reading() && holds_past_operator<node>(c))
			return r.with_error(code::unsupported_operation,
				"a forward reference [t+k] in a clause with since or "
				"trigger is not supported over finite traces",
				{{label::value, as_written(c)}});
		TAU_TRY(c, with_start(c));
		// a since or a trigger keeps to the steps it read before
		c = keep_past_ranges<node>(delay_part<node>(c, delta), delta,
			relative_time_variable<node>(c), floats);
	}
	return r.with_value(all_of_them<node>(conjuncts));
}

// After guard_reads_outside_trace, a star left on an infinite trace
// needs a plain read at least as deep. They start together, or in a
// Tau constant read the same past. A fixed negative step needs a run's
// history. On finite traces relative stars wait for the comparison.
template <NodeType node>
static result<tref> strip_covered_weak_lookbacks(tref fm, bool finite) {
	using tau = tree<node>;
	result<tref> r;
	auto needs_cover = [finite](tref v) {
		return (!finite && is_io_shift<node>(v)) || fixed_before_start<node>(v); };
	const trefs weak = tau::get(fm).select_all([&](tref v) {
		return tau::get(v).is(tau::io_var) && is_weak_read<node>(v) && needs_cover(v); });
	if (weak.empty()) return r.with_value(fm);

	// One comparison, or all comparisons of a flat always body, have
	// one start. Only reads in comparisons count. Constants are data
	// and internal slots have initial values.
	// A shared subtree can occur many times in one body. Keep its
	// first occurrence in that body for the order of refusals.
	std::map<tref, tref> checked_in;
	trefs stars;
	auto check = [&](tref group) -> tref {
		int_t back = 0;
		stars.clear();
		auto scan = [&](auto& self, tref x, bool inside) -> void {
			const auto& t = tau::get(x);
			if (t.is(tau::ba_constant)) return;
			if (t.is(tau::io_var)) {
				if (!inside) return;
				if (is_weak_read<node>(x)) {
					if (needs_cover(x) && std::exchange(checked_in[x], group) != group)
						stars.push_back(x);
				} else if (!finite && is_io_shift<node>(x)) {
					const auto& name = get_var_name<node>(x);
					if (!name.empty() && name[0] != '_' && !name.starts_with("o__")
						&& !name.starts_with("w_ps"))
						back = std::max(back, get_io_shift<node>(x));
				}
				return;
			}
			inside = inside || is_read_comparison<node>(x);
			for (tref c : t.children()) self(self, c, inside);
		};
		scan(scan, group, false);
		for (tref v : stars)
			if (fixed_before_start<node>(v) || get_io_shift<node>(v) > back) return v;
		return nullptr;
	};
	// A definition or a past operator can ask a body before its start.
	// A shared comparison outside that body must pass on its own too.
	std::set<std::pair<tref, bool>> seen;
	auto walk = [&](auto& self, tref n, bool open) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::ba_constant) || !seen.emplace(n, open).second) return nullptr;
		if (is_read_comparison<node>(n)) return check(n);
		if (t.is(tau::rec_relation) || (t.is(tau::wff) && is_child_past_quantifier<node>(n)))
			open = false;
		if (open && t.is(tau::wff) && t.child_is(tau::wff_always)) {
			tref body = t[0].first();
			if (!tau::get(body).find_top([](tref w) {
				return tau::get(w).is(tau::wff) && is_child_temporal_quantifier<node>(w);
			})) return check(body);
		}
		for (tref c : t.children()) if (tref v = self(self, c, open)) return v;
		return nullptr;
	};
	tref refused = walk(walk, fm, true);
	// a starred read the walk did not reach stands outside a comparison
	if (!refused) for (tref v : weak)
		if (!checked_in.contains(v)) { refused = v; break; }
	if (refused && fixed_before_start<node>(refused))
		return r.with_error(code::unsupported_operation,
			"a weak read of a negative position (x[-k*]) is not "
			"supported", {{label::value,
				truncate_for_message(TAU_TO_STR(refused))}});
	if (refused)
		return r.with_error(code::unsupported_operation,
			"a weak read before the current step (x[t-k*]) is supported "
			"in a formula that a decision or a run takes over infinite "
			"traces, and in an update that a value on the stream u gives "
			"at the step it is read at. Elsewhere it is supported only "
			"where its comparison, or the body of the always "
			"statement that holds it, reads k or more steps back with a "
			"plain read", {{label::value,
				truncate_for_message(TAU_TO_STR(refused))}});
	return r.with_value(strip_weak_marks<node>(fm, is_io_shift<node>));
}

// ── every statement starts at step 0 ──────────────────────────────────────
//
// On an infinite trace a missing read leaves its written comparison open.
// A second visit to that comparison at the same step sees the same choice.
// Decisions and runs mark the open comparisons so open_read_bounds can
// check whether any choice changes the truth on any trace (docs/design/time.md).
//
// From the deepest lookback K on, every relative read has a value. Before
// K, an invariant needs all its instances and a goal needs one. Nested
// temporal operators also need the value at the boundary (zero_unroll).
// On finite traces the comparison itself has a missing-step value
// (guard_reads_outside_trace).

// The value of a formula at a fixed step: true, false, a formula, or open
// when a comparison that reads before step 0 decides it.
struct zero_value {
	enum kind_t { t_v, f_v, formula_v, open_v } kind = formula_v;
	tref fm = nullptr;
	// the read of an open value and the step it is read at
	tref read = nullptr;
	int_t step = 0;

	bool constant() const { return kind == t_v || kind == f_v; }
	template <NodeType node>
	tref as_formula() const {
		return kind == t_v ? tree<node>::_T() : kind == f_v ? tree<node>::_F() : fm;
	}
};

// `!x`, `x && y` and `x || y` of values at fixed steps: T and F fold away,
// and an open value decides the result unless the other operand does.
template <NodeType node>
static zero_value zero_not(const zero_value& x) {
	using zv = zero_value;
	if (x.kind == zv::t_v) return { zv::f_v };
	if (x.kind == zv::f_v) return { zv::t_v };
	if (x.kind == zv::open_v) return x;
	return { zv::formula_v, tree<node>::build_wff_neg(x.fm) };
}

template <NodeType node>
static zero_value zero_join(const zero_value& x, const zero_value& y,
	bool any, bool fold_equal = false)
{
	using zv = zero_value;
	const auto decides = any ? zv::t_v : zv::f_v;
	if (x.kind == decides || y.kind == decides) return { decides };
	if (x.constant()) return y;
	if (y.constant()) return x;
	if (x.kind == zv::open_v) return x;
	if (y.kind == zv::open_v) return y;
	if (fold_equal && x.fm == y.fm) return x;
	return { zv::formula_v, any ? tree<node>::build_wff_or(x.fm, y.fm)
		: tree<node>::build_wff_and(x.fm, y.fm) };
}

// The least and the greatest truth of a formula when each comparison with an open read
// can be true or false, each occurrence independently of the others.
template <NodeType node>
struct open_ends {
	using tau = tree<node>;
	zero_value least, greatest;
	static open_ends formulas(tref l, tref h) {
		return { { zero_value::formula_v, l }, { zero_value::formula_v, h } }; }
	static open_ends neg(const open_ends& x) {
		return { zero_not<node>(x.greatest), zero_not<node>(x.least) }; }
	static open_ends join(const open_ends& x, const open_ends& y, bool any) {
		return { zero_join<node>(x.least, y.least, any),
			zero_join<node>(x.greatest, y.greatest, any) }; }
	static open_ends conj(const open_ends& x, const open_ends& y) { return join(x, y, false); }
	static open_ends disj(const open_ends& x, const open_ends& y) { return join(x, y, true); }

	// Those of @p f, whose reads @p open are open. Each part is visited once.
	static open_ends of(tref f, const subtree_set<node>& open,
		std::map<tref, open_ends>& done)
	{
		if (auto it = done.find(f); it != done.end()) return it->second;
		tref o = op_of<node>(f);
		const auto& t = tau::get(o ? o : f);
		open_ends x = formulas(f, f);
		std::vector<open_ends> ch;
		bool marked = false, same = true;
		for (tref c : t.children()) {
			const bool term = tau::get(c).is(tau::bf);
			marked = marked || (term && tau::get(c).find_top([&open](tref n) {
				return open.contains(n); }));
			ch.push_back(term ? formulas(c, c) : of(c, open, done));
			same = same && ch.back().least.fm == c && ch.back().greatest.fm == c;
		}
		// every operator that is no connective grows with its operands
		auto with = [&](zero_value open_ends::*end) {
			trefs parts;
			for (const open_ends& c : ch)
				parts.push_back((c.*end).template as_formula<node>());
			tref n = tau::get(t.value, parts);
			return zero_value{ zero_value::formula_v, o ? tau::get(tau::wff, n) : n };
		};
		if (marked) x = { { zero_value::f_v }, { zero_value::t_v } };
		else if (!same) x = is_connective(t.value.nt)
			? connective_value(t.value.nt, x, [&ch](size_t i) { return ch[i]; })
			: open_ends{ with(&open_ends::least), with(&open_ends::greatest) };
		return done.emplace(f, x).first->second;
	}
};

// The quantifier binds one value for all steps. At a given step it
// quantifies the value of its scope there.
template <NodeType node>
static zero_value zero_quantified(const tree<node>& t, zero_value body) {
	if (body.kind != zero_value::formula_v) return body;
	using tau = tree<node>;
	trefs ch = t.get_children();
	ch.back() = body.fm;
	return { zero_value::formula_v, tau::get(tau::wff, tau::get(t.value, ch)) };
}

// The comparison @p w at the fixed step @p u: each relative read `x[t+j]`
// read at `u+j`, open when that step is before 0, unless the formula is that
// of a constant (reads_before_start_are_past). With @p way an open
// comparison becomes a mark instead (zero_open_mark), `o__zero_<n>[0] = 1` on
// a fresh output of two values: odd where the formula grows with it, or falls with
// the sign, even where it does neither. With @p missing, which says the steps that do
// not exist in place of those before 0, it is open when it reads one, and else @p w as
// it is. With @p way, a mark that the rounds of a recurrence brought
// (zero_open_mark::at_each_step) and that would be read before step 0 is read at @p u
// itself; where its step exists it is left for with_played_marks.
template <NodeType node>
zero_value zero_atom(tref w, int_t u, int way,
	const step_missing* missing = nullptr)
{
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : reads_of<node>(w)) {
		if (is_io_initial<node>(v)) continue;
		if (missing) {
			if ((*missing)(v, u)) return { zero_value::open_v, nullptr, v, u };
			continue;
		}
		const int_t j = steps_ahead<node>(v);
		// where its comparison has the sample it has no say (with_played_marks)
		if (is_open_mark<node>(v) && (way || u + j >= 0)) {
			if (u + j < 0) m[v] = io_var_read_at<node>(v, tau::get_integer(u));
			continue;
		}
		if (u + j < 0 && way) {
			// open_at_start runs before stars have their guards. Only a
			// missing plain read can leave the comparison open.
			if (is_weak_read<node>(v)) continue;
			const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
			const std::string name = std::string(zero_open_mark_prefix)
				+ std::to_string(zero_open_marks.size());
			tref b = build_out_var_at_n<node>(name, 0, type);
			const bool mixed = way % 2 == 0;
			zero_open_marks.push_back({ TAU_TO_STR(v), static_cast<long long>(u),
				mixed ? 0 : way > 0 ? 1 : -1, name, -j,
				mixed ? TAU_TO_STR(w) : std::string() });
			return { zero_value::formula_v, tau::get(tau::wff,
				tau::get(tau::bf_eq, b, tau::_1(type))), nullptr };
		}
		if (u + j < 0 && !reads_before_start_are_past)
			return { zero_value::open_v, nullptr, v, u };
		m[v] = io_var_read_at<node>(v, tau::get_integer(u + j));
	}
	return { zero_value::formula_v,
		m.empty() ? w : rewriter::replace<node>(w, m), nullptr };
}

// The formula @p w, free of temporal operators, at the fixed step @p u, with
// its time constraints evaluated and T and F folded away. With @p way, that of
// @p w itself, a comparison that stays open becomes a mark (zero_atom). Under
// `<->`, `^^` and in the condition of `? :` it has no single one. @p missing as in
// zero_atom. Without a way nothing is marked, and a part is asked once however many
// copies of it the rounds of a definition make: @p answered has these.
template <NodeType node>
zero_value zero_at(tref w, int_t u, int way = 0,
	const step_missing* missing = nullptr, std::map<tref, zero_value>* answered = nullptr)
{
	using tau = tree<node>;
	using zv = zero_value;
	std::map<tref, zv> first_answers;
	if (!answered) answered = &first_answers;
	const zv yes{ zv::t_v }, no{ zv::f_v };
	tref o = op_of<node>(w);
	if (!o) return zero_atom<node>(w, u, way, missing);
	const auto& t = tau::get(o);
	const auto nt = t.value.nt;
	if (t.is(tau::wff_t)) return yes;
	if (t.is(tau::wff_f)) return no;
	if (t.is(tau::constraint)) return ctn_holds_at<node>(o, u) ? yes : no;
	if (conditioned_comparison<node>(w)) return zero_atom<node>(w, u, way, missing);
	auto at = [&](size_t i) {
		const int sign = operand_way(nt, i);
		const tref c = t.child(i);
		if (way) return zero_at<node>(c, u, sign ? sign * way : 2, missing);
		if (const auto it = answered->find(c); it != answered->end()) return it->second;
		return answered->emplace(c, zero_at<node>(c, u, 0, missing, answered)).first->second;
	};
	if (is_quantifier<node>(o))
		return zero_quantified<node>(t, at(t.children_size() - 1));
	if (!is_connective(nt)) return zero_atom<node>(w, u, way, missing);
	if (t.is(tau::wff_neg)) return zero_not<node>(at(0));
	// Ask the premise first. A clock that decides the step must not
	// create marks in the part it excludes.
	if (operand_way(nt, 0) != 0) {
		const size_t first = t.is(tau::wff_rimply) ? 1 : 0;
		const bool any = !t.is(tau::wff_and);
		zv x = at(first);
		if (operand_way(nt, first) < 0) x = zero_not<node>(x);
		if (x.kind == (any ? zv::t_v : zv::f_v)) return x;
		return zero_join<node>(x, at(1 - first), any);
	}
	// Keep the written connective. Expanding it duplicates the marks
	// and doubles the size at every link of an equivalence chain.
	auto keep = [&](std::initializer_list<zv> xs) -> zv {
		tref ch[3]; // two operands, three for the conditional
		size_t i = 0;
		for (const zv& x : xs) {
			if (x.kind == zv::open_v) return x;
			ch[i++] = x.as_formula<node>();
		}
		return { zv::formula_v, tau::get(tau::wff, tau::get(t.value, ch, i)) };
	};
	const zv a = at(0);
	if (t.is(tau::wff_conditional)) {
		if (a.constant()) return at(a.kind == zv::t_v ? 1 : 2);
		return keep({ a, at(1), at(2) });
	}
	const zv b = at(1);
	if (a.constant() && b.constant())
		return (a.kind == b.kind) == t.is(tau::wff_equiv) ? yes : no;
	return keep({ a, b });
}

// `[v > n]`.
template <NodeType node>
static tref zero_after(const std::string& v, int_t n) {
	return step_clock<node>(tree<node>::ctn_gt, v, static_cast<size_t>(n));
}

// The conjunction, or with @p any the disjunction, of @p fs as a
// balanced tree, T or F for none: the K instances the start at step 0
// writes out (start_reads_at_zero) nest log K deep, so no later walker
// recurses K deep or rebuilds a chain of K for each of them.
template <NodeType node>
static tref zero_balanced(std::span<const tref> fs, bool any = false) {
	using tau = tree<node>;
	if (fs.empty()) return any ? tau::_F() : tau::_T();
	if (fs.size() == 1) return fs.front();
	const size_t mid = fs.size() / 2;
	tref a = zero_balanced<node>(fs.first(mid), any);
	tref b = zero_balanced<node>(fs.subspan(mid), any);
	return any ? tau::build_wff_or(a, b) : tau::build_wff_and(a, b);
}

// The time constraint that a message names for a read of @p fm that has a value
// from step @p k on. A constraint around a since or an until covers no read
// inside it, which is read at other steps than the operator, so a formula with
// one is told where to write it. `->` alone would let a `sometimes` hold at a
// step it leaves out, so the message says what each of the two forms is there.
template <NodeType node>
std::string read_guard_advice(tref fm, long long k) {
	const std::string later = "[t > " + std::to_string(k - 1) + "]";
	std::string m = "as in " + later + " -> ...";
	if (fm && has_binary_temporal<node>(fm))
		m += ", written beside the read: inside the operand of a "
			"since, once or until that holds it, not around the "
			"operator";
	return m + ". That is true at the steps before, and " + later
		+ " && ... is false there";
}

// The end of a message about reads before step 0 of @p fm, the deepest of
// them @p k steps back.
template <NodeType node>
std::string cover_read_advice(tref fm, long long k) {
	return "Cover the read with a time constraint, "
		+ read_guard_advice<node>(fm, k);
}

// The refusal of the read before step 0 @p open, which decides @p statement.
template <NodeType node, typename T = tref>
result<T> zero_open_read(tref statement, const zero_value& open) {
	result<T> r;
	const tref read = open.read;
	const int_t k = get_io_shift<node>(read);
	return r.with_error(code::unsupported_operation,
		"the read " + TAU_TO_STR(read) + " at step " + std::to_string(open.step)
		+ " is a read before step 0, and the statement can depend on "
		"it there: every statement starts at step 0, and a stream has no "
		"value before it. "
		+ cover_read_advice<node>(statement, k),
		{{label::value, truncate_for_message(TAU_TO_STR(statement))}});
}

// Move negations down to statements, through G and F and optionally
// through U, R and W. A part without time operators stays as written.
// Before the start gives open comparisons their marks, a connective
// that needs a part twice must keep it in one place (docs/design/time.md).
template <NodeType node>
static tref statement_nnf(tref fm, bool negate, bool open, bool through_until) {
	using tau = tree<node>;
	auto as_is = [&]() { return negate ? tau::build_wff_neg(fm) : fm; };
	if (!has_temporal<node>(fm)) return as_is();
	tref o = op_of<node>(fm);
	if (!o) return as_is();
	const auto& t = tau::get(o);
	const auto nt = t.value.nt;
	auto at = [&](size_t i, bool n) {
		return statement_nnf<node>(t.child(i), n, open, through_until); };
	auto one_place = [&](size_t i) {
		return open && has_lookback<node>(t.child(i)); };
	if (t.is(tau::wff_neg)) return at(0, !negate);
	if (is_connective(nt) && operand_way(nt, 0) != 0) {
		tref a = at(0, negate != (operand_way(nt, 0) < 0));
		tref b = at(1, negate != (operand_way(nt, 1) < 0));
		if (!negate && (t.is(tau::wff_and) || t.is(tau::wff_or))
			&& a == t.first() && b == t.second()) return fm;
		return t.is(tau::wff_and) != negate
			? tau::build_wff_and(a, b) : tau::build_wff_or(a, b);
	}
	if (operand_way(nt, 0) == 0) {
		const bool choice = t.is(tau::wff_conditional);
		if (one_place(0) || (!choice && one_place(1))) {
			tref ch[] = { at(0, false), at(1, negate),
				choice ? at(2, negate) : nullptr };
			return tau::get(tau::wff, tau::get(t.value, ch, choice ? 3 : 2));
		}
		// Equivalence is a ? b : !b, exclusive or the opposite choice.
		const bool flip = negate != t.is(tau::wff_xor);
		return tau::build_wff_or(
			tau::build_wff_and(at(0, false), at(1, flip)),
			tau::build_wff_and(at(0, true), choice ? at(2, negate) : at(1, !flip)));
	}
	if (!negate || !is_future_op(nt)) return as_is();
	if (is_binary_future_op(nt) && (!through_until
		|| (t.is(tau::wff_weak_until) && one_place(1)))) return as_is();
	return temporal_dual<node>(t, [&](tref c) {
		return statement_nnf<node>(c, true, open, through_until); });
}

template <NodeType node>
tref zero_nnf(tref fm, bool negate, bool open = false) {
	return statement_nnf<node>(fm, negate, open, false);
}

template <NodeType node>
static tref negated_nnf(tref fm, bool open = false) {
	return statement_nnf<node>(fm, true, open, true);
}

// Once each operand has its marks, equal formulas can fold. Combining
// the operands needs no step cache or search for a time variable.
template <NodeType node>
struct zero_algebra {
	using zv = zero_value;
	static zv neg(const zv& x) { return zero_not<node>(x); }
	static zv conj(const zv& x, const zv& y) { return zero_join<node>(x, y, false, true); }
	static zv disj(const zv& x, const zv& y) { return zero_join<node>(x, y, true, true); }
};

// G Q F a, for any string Q of value quantifiers and negations (each
// negation swaps F and G), has the same truth when a finite prefix is
// skipped; dually F Q G a. Keep the binders in place.
template <NodeType node>
static tref recurring_body(tref body, bool always) {
	using tau = tree<node>;
	tref in = op_of<node>(body);
	while (in) {
		const auto& t = tau::get(in);
		if (t.is(tau::wff_neg)) always = !always;
		else if (!is_quantifier<node>(in))
			return t.is(always ? tau::wff_sometimes : tau::wff_always)
				? t.first() : nullptr;
		in = op_of<node>(t.child(t.children_size() - 1));
	}
	return nullptr;
}

// A nested statement at step 0 with the same truth from any start up to K.
//
// The steps 0 to K-1 are written out. With `x` the value of an operator at
// the next step (the step before, for a past operator), its value at a step
// is `B || (A && x)`: `a U b` and `a W b` have A = a, B = b, `a R b` has
// A = b, B = a && b, `G a` has A = a, B = F, `F a` has A = T, B = a, and the
// past operators S, T, H, O likewise. Two such steps compose to one of the
// same form, so the steps are read over a balanced tree (part()), whose
// parts every step shares. A future operator ends at step K, where its value
// is the operator itself with its operands kept from step K on by
// `[t > K-1]`. A past operator read from step K on has its value
// at step K-1 written into it at `[t = K]`.
template <NodeType node>
struct zero_unroll : zero_algebra<node> {
	using tau = tree<node>;
	using zv = zero_value;
	using zero_algebra<node>::neg;
	using zero_algebra<node>::conj;
	using zero_algebra<node>::disj;
	// How a comparison is read: odd where the statement grows with it, or falls with
	// the sign, 0 where it stays open, and any other even number where it does
	// neither. Parts of the same text keep truth values of their own by different
	// numbers (below()).
	using way_t = int;

	const int_t K;
	const std::string var;
	zero_unroll(tref w, int_t k, bool mark)
		: K(k), var(relative_time_variable<node>(w))
	{
		if (mark) find_branches(w);
	}

	// The entry at K is the formula for the entire suffix. A comparison
	// there keeps its relative reads.
	zv at(tref w, int_t u, way_t p) {
		const auto key = std::make_tuple(w, u, p);
		if (auto it = values_.find(key); it != values_.end())
			return it->second;
		if (u != K) check_limits();
		const bool temporal = has_temporal<node>(w);
		if (u == K && !temporal && !tau::get(w).find_top(is<node, tau::constraint>))
			return formula(w);
		const zv x = value(w, u, p, temporal);
		values_.emplace(key, x);
		return x;
	}

private:
	// the form `B || (A && x)`
	struct step_t { zv a, b; };

	std::map<std::tuple<tref, int_t, way_t>, zv> values_;
	std::map<std::tuple<tref, int_t, int_t, way_t>, step_t> parts_;
	std::map<std::tuple<tref, size_t, way_t>, way_t> below_;
	// A part, and whether it stands under a `<->`, `^^` or `? :`, where the statement
	// neither grows nor falls with it.
	using part_t = std::pair<tref, bool>;
	std::set<part_t> branches_;

	// When two operands contain repeated reads with no single polarity,
	// they need distinct numbers. Count incoming edges once, then carry
	// that information up from the leaves before visiting any steps.
	void find_branches(tref root) {
		struct occurrence { bool reads = false, repeated = false; };
		std::map<part_t, occurrence> parts;
		std::vector<part_t> order;
		auto operands = [](part_t x, const auto& visit) {
			tref o = op_of<node>(x.first);
			if (!o) return o;
			const auto& t = tau::get(o);
			for (size_t i = 0; i < t.children_size(); ++i)
				if (tau::get(t.child(i)).is(tau::wff))
					visit(part_t{ t.child(i),
						x.second || operand_way(t.value.nt, i) == 0 });
			return o;
		};
		auto count = [&](auto& self, part_t x) -> void {
			auto [it, fresh] = parts.try_emplace(x);
			if (!fresh) { it->second.repeated = true; return; }
			operands(x, [&](part_t c) { self(self, c); });
			order.push_back(x);
		};
		count(count, { root, false });
		for (const part_t& x : order) {
			auto& here = parts.at(x);
			size_t shared = 0;
			bool leaf = true;
			tref o = operands(x, [&](part_t c) {
				leaf = false;
				const auto& child = parts.at(c);
				here.reads |= child.reads;
				shared += child.repeated;
			});
			if (leaf && x.second) here.reads = has_lookback<node>(x.first);
			here.repeated = shared || (here.reads && here.repeated);
			if (shared > 1) branches_.emplace(o, x.second);
		}
	}

	static zv yes() { return { zv::t_v }; }
	static zv no() { return { zv::f_v }; }
	static zv formula(tref fm) { return { zv::formula_v, fm }; }
	// The way of the operand @p i of the operator @p t. It has a number of its own
	// under a `<->`, `^^` or `? :`, and where a part that stands twice is in two
	// operands.
	way_t below(const tau& t, size_t i, way_t p) {
		if (!p) return p;
		const int way = operand_way(t.value.nt, i);
		if (way < 0) p = -p;
		if (way && !branches_.contains({ t.get(), p % 2 == 0 })) return p;
		const way_t n = 2 * below_.try_emplace({ t.get(), i, p },
			static_cast<way_t>(below_.size()) + 1).first->second;
		return !way || p % 2 == 0 ? n : p > 0 ? n + 1 : -n - 1;
	}
	// `[t > K-1]` and `[t = K]`
	tref late() const { return zero_after<node>(var, K - 1); }
	tref first() const {
		return step_clock<node>(tau::ctn_eq, var, static_cast<size_t>(K));
	}
	// @p x from step K on, T before it, or F with @p none
	zv late_or(const zv& x, bool none) const {
		if (none) return zero_join<node>(formula(late()), x, false);
		if (x.kind == zv::t_v || x.kind == zv::open_v) return x;
		return formula(tau::build_wff_imply(late(), x.as_formula<node>()));
	}

	zv value(tref w, int_t u, way_t p, bool temporal) {
		const bool suffix = u == K;
		if (!suffix && !temporal) return zero_at<node>(w, u, p);
		tref o = op_of<node>(w);
		if (!o) return formula(w);
		const auto& t = tau::get(o);
		if (t.is(tau::constraint)) return constraint_from_k(w, o);
		if (tau_lang::is_connective(t.value.nt))
			return connective_value(t.value.nt, *this, [&](size_t i) {
				return at(t.child(i), u, below(t, i, p)); });
		if (!temporal) return formula(w);
		if (is_quantifier<node>(o))
			return zero_quantified<node>(t,
				at(t.child(t.children_size() - 1), u, p));
		if (is_past_op(t.value.nt)) return suffix ? past_from_k(w, t, p)
			: run(w, 0, K, u, p, true, t.is(tau::wff_since) ? no() : yes());
		if (suffix) return future(t, p, false);
		if ((t.is(tau::wff_always) || t.is(tau::wff_sometimes))
			&& recurring_body<node>(t.first(), t.is(tau::wff_always)))
			return at(w, K, p);
		return run(w, 0, K, u, p, false, future(t, p, true));
	}

	// At the boundary the operator is read from an earlier step, so
	// the operands have to exclude the prefix. Within the suffix they
	// are already asked only from K on.
	zv future(const tau& t, way_t p, bool boundary) {
		trefs ch;
		ch.reserve(t.children_size());
		for (size_t i = 0; i < t.children_size(); ++i) {
			zv x = at(t.child(i), K, below(t, i, p));
			if (boundary) x = late_or(x, !keeps_going(t.value.nt, i));
			if (x.kind == zv::open_v || (t.children_size() == 1 && x.constant())
				|| (boundary && i == 1 && t.is(tau::wff_until) && x.kind == zv::f_v))
				return x;
			ch.push_back(x.as_formula<node>());
		}
		return formula(tau::get(tau::wff, boundary
			? tau::get(t.get_type(), ch) : tau::get(t.value, ch)));
	}

	// The operator @p w at the step @p j.
	step_t step(tref w, int_t j, way_t p) {
		const auto& t = tau::get(op_of<node>(w));
		const zv a = at(t.child(0), j, below(t, 0, p));
		const bool left = keeps_going(t.value.nt, 0);
		if (!is_binary_temporal_op(t.value.nt))
			return left ? step_t{ a, no() } : step_t{ yes(), a };
		const zv b = at(t.child(1), j, below(t, 1, p));
		return left ? step_t{ a, b } : step_t{ b, conj(a, b) };
	}

	// The steps @p lo to @p hi - 1 of the operator @p w as one step.
	step_t part(tref w, int_t lo, int_t hi, way_t p, bool past) {
		if (hi - lo == 1) return step(w, lo, p);
		const auto key = std::make_tuple(w, lo, hi, p);
		if (auto it = parts_.find(key); it != parts_.end())
			return it->second;
		const int_t mid = lo + (hi - lo) / 2;
		const step_t l = part(w, lo, mid, p, past);
		const step_t h = part(w, mid, hi, p, past);
		const step_t &outer = past ? h : l, &inner = past ? l : h;
		const step_t x{ conj(outer.a, inner.a),
			disj(outer.b, conj(outer.a, inner.b)) };
		parts_.emplace(key, x);
		return x;
	}

	// The operator @p w at the step @p u, over the steps @p lo to @p hi - 1:
	// a future one from its value @p x at @p hi, a past one from its value
	// @p x before @p lo.
	zv run(tref w, int_t lo, int_t hi, int_t u, way_t p, bool past,
		zv x)
	{
		if (past ? hi - 1 <= u : u <= lo) {
			const step_t s = part(w, lo, hi, p, past);
			return disj(s.b, conj(s.a, x));
		}
		const int_t mid = lo + (hi - lo) / 2;
		if (past) {
			x = run(w, lo, mid, u, p, past, x);
			return u >= mid ? run(w, mid, hi, u, p, past, x) : x;
		}
		x = run(w, mid, hi, u, p, past, x);
		return u < mid ? run(w, lo, mid, u, p, past, x) : x;
	}

	// The time constraint @p c of @p w, T or F when it has one value from
	// step K on.
	zv constraint_from_k(tref w, tref c) const {
		if (tau::get(c)[0].children_size() != 2) return formula(w);
		if (last_constraint_change<node>(c) >= K) return formula(w);
		return ctn_holds_at<node>(c, K) ? yes() : no();
	}
	zv past_from_k(tref w, const tau& t, way_t p) {
		const zv before = at(w, K - 1, p);
		if (before.kind == zv::open_v) return before;
		const zv a = at(t.child(0), K, below(t, 0, p));
		const zv b = at(t.child(1), K, below(t, 1, p));
		if (a.kind == zv::open_v) return a;
		if (b.kind == zv::open_v) return b;
		if (t.is(tau::wff_since)) {
			const zv goal = disj(late_or(b, true),
				conj(formula(first()), conj(a, before)));
			return past(t, a, goal);
		}
		const zv held = disj(a, before);
		const zv kept = conj(late_or(b, false),
			disj(neg(formula(first())), held));
		// `kept` holds at the steps before K, so the value there does not
		// depend on `a`. Where `a` reads back it says so itself: a start
		// written over this one (delay_and_start) would find a
		// read before step 0 in it, without the constraint that covered it.
		const bool reads_back = a.kind == zv::formula_v && has_lookback<node>(a.fm);
		return past(t, reads_back ? late_or(a, true) : a, kept);
	}
	static zv past(const tau& t, const zv& a, const zv& b) {
		return formula(tau::get(tau::wff, tau::get(t.value,
			a.as_formula<node>(), b.as_formula<node>())));
	}
};

// @p x, a formula zero_unroll gives, with each part of its Boolean structure
// that has no temporal operator, and so reads fixed steps only, given by
// @p scope.
template <NodeType node, typename scope_t>
tref zero_scoped(tref x, const scope_t& scope,
	std::map<tref, tref>& done)
{
	using tau = tree<node>;
	if (!has_temporal<node>(x)) return scope(x);
	if (auto it = done.find(x); it != done.end()) return it->second;
	tref o = op_of<node>(x);
	const auto& t = tau::get(o);
	tref y = x;
	if (t.is(tau::wff_and) || t.is(tau::wff_or) || t.is(tau::wff_neg)) {
		trefs ch;
		for (tref c : t.children())
			ch.push_back(zero_scoped<node>(c, scope, done));
		y = tau::get(tau::wff, tau::get(t.value, ch));
	}
	done.emplace(x, y);
	return y;
}

// Who bounds the comparisons left open before step 0 in a formula that stands under no
// command: nobody, a verdict, or a run or a core, which must still keep the outputs and
// the statements (keeps_statements).
enum class marking { none, verdict, statements };
inline thread_local marking marked_for = marking::none;

// The formula @p w, without temporal operators, at its first @p K steps: their
// conjunction, or with @p any their disjunction. Open at the first step where it is,
// and T or F at the first step that decides it. Where the time constraints alone make
// @p w T or F, it stays so up to the next step at which one of them changes: `[t >
// 16999] -> o1[t] = o1[t-17000]` is asked at step 0 and not at 17000 steps.
// With @p before_zero the caller needs only to know whether a step is open. @p beside is
// a conjunct that the caller states by itself: only a step where it is F counts here.
template <NodeType node>
static zero_value at_first_steps(tref w, int_t K, bool mark, bool any,
	const step_missing* before_zero = nullptr, tref beside = nullptr)
{
	using tau = tree<node>;
	std::set<int64_t> changes;
	for (tref x : { w, beside }) if (x)
		for (tref c : tau::get(x).select_top(is<node, tau::constraint>)) {
			const auto at = constraint_changes<node>(c);
			changes.insert(at.begin(), at.end());
		}
	const auto decides = any ? zero_value::t_v : zero_value::f_v;
	trefs instances;
	for (int64_t u = 0; u < K;) {
		check_limits();
		if (beside && zero_at<node>(beside, static_cast<int_t>(u), 0, before_zero)
				.kind == zero_value::f_v) return { zero_value::f_v };
		const zero_value x = zero_at<node>(w, static_cast<int_t>(u),
			mark ? 1 : 0, before_zero);
		if (x.kind == zero_value::open_v || x.kind == decides) return x;
		// When checking coverage alone, a read that exists stays
		// available. Only a change of clock can expose another one.
		if (!before_zero && x.kind == zero_value::formula_v) {
			instances.push_back(x.fm), ++u;
			continue;
		}
		const auto next = changes.upper_bound(u);
		u = next == changes.end() ? int64_t{ K } : *next;
	}
	if (instances.empty())
		return { any ? zero_value::f_v : zero_value::t_v };
	return { zero_value::formula_v, zero_balanced<node>(instances, any) };
}

// Whether @p m, without temporal operators, says the same at the steps before @p k
// whatever stood before step 0. It needs no guard then: it does not look back, or has
// a guard of its own. @p any as in at_first_steps, where no step decides @p m.
template <NodeType node>
static bool told_from_0(tref m, int_t k, bool any) {
	const step_missing before_zero{ [](tref v, int_t u) {
		return get_io_var_shift<node>(v) > u; } };
	return at_first_steps<node>(m, std::min(k, get_deepest_lookback<node>(m)),
		false, any, &before_zero).kind != zero_value::open_v;
}

// The invariant @p b, without a temporal operator, at its first @p K steps, and for the
// steps from there on. A conjunct that no read before step 0 leaves open stands as it is
// and says the first steps too. Each other one has its instances there and stands under
// `[t > K-1]`: behind one guard for them all a decision reads each comparison as a
// proposition of its own, and grows with their number.
template <NodeType node>
static std::pair<zero_value, tref> invariant_from_0(tref b, int_t K, bool mark) {
	using tau = tree<node>;
	const tref after = zero_after<node>(relative_time_variable<node>(b), K - 1);
	trefs early, told, later;
	for (tref m : get_cnf_wff_clauses<node>(b)) {
		const bool whole = told_from_0<node>(m, K, false);
		(whole ? told : early).push_back(m);
		later.push_back(whole ? m : tau::build_wff_imply(after, m));
	}
	return { at_first_steps<node>(zero_balanced<node>(early), K, mark, false, nullptr,
		told.empty() ? nullptr : zero_balanced<node>(told)), zero_balanced<node>(later) };
}

// Keep written order and multiplicity, looking through parentheses.
template <NodeType node>
static trefs written_conjuncts(tref fm) {
	trefs conjuncts;
	append_leaves<node>(fm, conjuncts, [](tref c) {
		poll_limits();
		const tref op = op_of<node>(c);
		return op && is<node, tree<node>::wff_and>(op) ? op : nullptr;
	});
	return conjuncts;
}

// Append the parts of one statement started at step 0. Under a disjunction
// even a goal must account for the steps before the common lookback K.
template <NodeType node>
static result<void> zero_start_leaf(tref c, int_t K, bool under_or,
	bool mark, trefs& out)
{
	using tau = tree<node>;
	result<void> r;
	// A fixed instance says the same at every step. G gives it scope
	// and keeps its marks visible to the command.
	auto at_every_step = [](tref x) {
		const auto& t = tau::get(x);
		return t.equals_T() || t.equals_F() || has_temporal<node>(x)
			? x : tau::build_wff_always(x);
	};
	if (!reads_the_step<node>(c)) {
		out.push_back(at_every_step(c));
		return r;
	}
	tref o = op_of<node>(c);
	const auto is_op = [o](size_t nt) { return o && tau::get(o).is(nt); };
	// A constant can carry G as a separate clause φ W F.
	const bool always = is_op(tau::wff_always)
		|| (reads_before_start_are_past && is_op(tau::wff_weak_until)
			&& tau::get(tau::get(o).second()).equals_F());
	const bool sometimes = is_op(tau::wff_sometimes);
	tref b = nullptr;
	if (always || sometimes) {
		tref body = tau::get(o).first();
		if (!has_temporal<node>(body)) b = body;
		else if (tref inner = recurring_body<node>(body, always);
			inner && !has_temporal<node>(inner)) {
			out.push_back(c);
			return r;
		}
		// In a Tau constant the operations on specifications can have
		// joined several G statements into one, whose body keeps a
		// quantifier over time. G distributes over conjunction: start
		// each conjunct as a statement of its own, at the same K, so that
		// a read beside a G F part cannot make it be written out step by
		// step.
		else if (always && reads_before_start_are_past
			&& keeps_quantifier_over_time<node>(body)) {
			const auto parts = written_conjuncts<node>(body);
			if (parts.size() > 1) {
				for (tref part : parts) {
					TAU_TRY_VOID(zero_start_leaf<node>(
						tau::build_wff_always(part), K, under_or, mark, out));
				}
				return r;
			}
		}
	}
	// A goal or a binary future operator can start on its own.
	if (!under_or && o && (sometimes || is_binary_future_op(tau::get(o).value.nt))
		&& !has_lookback<node>(c))
	{
		out.push_back(c);
		return r;
	}
	// For a constant or a verdict alone, write a nested always statement
	// with no earlier read as `φ W F`. This avoids tracking another copy of
	// each since for every step written out. In a run, keep the always form
	// for a rule an update can override at a single step.
	const bool verdict = mark && marked_for != marking::statements;
	if ((verdict || reads_before_start_are_past)
		&& !under_or && is_op(tau::wff_always) && !b
		&& !has_lookback<node>(c))
	{
		++early_steps_written;
		trefs plain, nested;
		for (tref m : get_cnf_wff_clauses<node>(tau::get(o).first()))
			(has_temporal<node>(m) ? nested : plain).push_back(m);
		if (!plain.empty()) {
			TAU_TRY_VOID(zero_start_leaf<node>(
				tau::build_wff_always(zero_balanced<node>(plain)), K, under_or, mark, out));
		}
		if (!nested.empty()) out.push_back(tau::build_wff_weak_until(
			zero_balanced<node>(nested), tau::_F()));
		return r;
	}
	// A lone goal can start at its own lookback. Other statements
	// account for every step before the common start K.
	const int_t k = b && sometimes && !under_or
		? get_deepest_lookback<node>(b) : K;
	zero_value x;
	tref from_k = nullptr;
	if (b && always) std::tie(x, from_k) = invariant_from_0<node>(b, K, mark);
	else if (b) x = at_first_steps<node>(b, k, mark, true);
	else {
		++early_steps_written;
		zero_unroll<node> unroll(c, K, mark);
		x = unroll.at(c, 0, mark ? 1 : 0);
	}
	if (x.kind == zero_value::open_v) return zero_open_read<node, void>(c, x);
	if (b) {
		const bool written = x.kind != (sometimes ? zero_value::f_v : zero_value::t_v);
		if (written) ++early_steps_written;
		if (always) {
			// One invariant over the instances keeps later passes from
			// treating K instances as K separate statements.
			if (written) out.push_back(at_every_step(x.as_formula<node>()));
			out.push_back(tau::build_wff_always(from_k));
			return r;
		}
	}
	if (x.kind == zero_value::t_v) {
		// The first steps met the statement. A run still plays its outputs.
		if (under_or || verdict) return r;
		std::set<std::string> names;
		for (tref v : reads_of<node>(c)) {
			const std::string& name = get_var_name<node>(v);
			if (is_input_stream<node>(v) || !names.insert(name).second) continue;
			tref output = tau::build_out_var_at_t(build_var_name<node>(name),
				find_ba_type<node>(v));
			out.push_back(tau::build_wff_always(tau::build_bf_eq(output, output)));
		}
	} else if (b) {
		tref later = tau::build_wff_sometimes(told_from_0<node>(b, k, true) ? b
			: tau::build_wff_and(zero_after<node>(
				relative_time_variable<node>(b), k - 1), b));
		out.push_back(x.fm
			? tau::build_wff_or(at_every_step(x.fm), later) : later);
	} else if (x.kind == zero_value::f_v) out.push_back(tau::_F());
	else {
		std::map<tref, tref> done;
		out.push_back(zero_scoped<node>(x.fm, at_every_step, done));
	}
	return r;
}

// The formula @p fm, in negation normal form above its temporal statements,
// started at step 0 (start_reads_at_zero): its conjunctions and
// disjunctions as they are, each other statement by zero_start_leaf. An operand of
// `<->`, `^^` or `? :` is started once, as the statement that it is, and then stands
// wherever the connective needs it. The marks of one that is needed both ways have
// their sign in that operand (open_read_bounds::ends).
template <NodeType node>
result<tref> zero_start_statements(tref fm, int_t K, bool under_or,
	bool mark)
{
	using tau = tree<node>;
	result<tref> r;
	trefs out;
	for (tref c : written_conjuncts<node>(fm)) {
		tref o = op_of<node>(c);
		const bool mixed = o && operand_way(tau::get(o).value.nt, 0) == 0
			&& has_temporal<node>(c);
		if (!mixed && !(o && tau::get(o).is(tau::wff_or))) {
			TAU_TRY_VOID(zero_start_leaf<node>(c, K, under_or, mark, out));
			continue;
		}
		const auto& t = tau::get(o);
		// Start in written order even when the first operand decides.
		std::array<tref, 3> operands{};
		const size_t before = zero_open_marks.size();
		bool open_condition = false;
		const bool choice = t.is(tau::wff_conditional);
		for (size_t i = 0; i < (choice ? 3u : 2u); ++i) {
			TAU_TRY(operands[i], zero_start_statements<node>(
				t.child(i), K, true, mark));
			if (i == 0 && choice)
				open_condition = zero_open_marks.size() != before;
		}
		if (!mixed) {
			if (operands[0] != tau::_T() && operands[1] != tau::_T())
				out.push_back(tau::build_wff_or(operands[0], operands[1]));
			continue;
		}
		auto value = [&](size_t i) {
			tref x = operands[i];
			return zero_value{ x == tau::_T() ? zero_value::t_v
				: x == tau::_F() ? zero_value::f_v : zero_value::formula_v, x }; };
		zero_value x = connective_value(t.value.nt, zero_algebra<node>{}, value);
		// What both branches say holds for every choice in the condition.
		if (open_condition) x = zero_join<node>(x,
			zero_join<node>(value(1), value(2), false), true);
		if (x.kind != zero_value::t_v)
			out.push_back(zero_nnf<node>(x.as_formula<node>(), false));
	}
	return r.with_value(out.empty() ? tau::_T() : all_of_them<node>(out));
}

// Whether a call of one of @p called in @p fm, with lookback K, says something else
// at another step than the instances start_reads_at_zero writes of it would move.
// A definition whose body reads no relative stream, has no temporal operator and no
// time constraint says the same at every step. Any other body is read at the step of
// its call, which the instances do not move, and so is one that reads back itself,
// whatever K. A time constraint counts as a relative read: `p(x) := [t = 0]` called
// in `G (p(0) -> ...)` holds at step 0 only. Which comparisons read an argument that
// reads back, and whether any does, says the body too: `p(x, y) := y = 0` reads
// nothing of `o1[t-1]` in `p(o1[t-1], 0)`.
template <NodeType node>
static bool calls_read_their_step(tref fm, const call_definitions<node>& called) {
	using tau = tree<node>;
	if (called.empty()) return false;
	const bool early = has_lookback<node>(fm);
	if (early && tau::get(fm).find_top([](tref n) {
		return is<node, tau::ref>(n) && has_lookback<node>(n); }))
			return true;
	// With early instances even a current read must move. Without
	// them only a lookback in the body can introduce an early step.
	return std::ranges::any_of(called, [early](const auto& d) {
		return early ? reads_the_step<node>(d.second, true)
			: has_lookback<node>(d.second);
	});
}

// The formula @p fm and the definitions @p rules it calls typed as one text, as the
// evaluation types a command with the definitions of the session (api::infer): what
// one of them leaves open can be told by another, and what all leave open has the
// default type. So every constant is read, those of an argument that no body reads
// too. A definition called at other types than its own is an error, in the words of
// the evaluation.
template <NodeType node>
static result<rr<node>> typed_with_definitions(tref fm, const rewriter::rules& rules) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<rr<node>> r;
	const text_of_its_own_scope own; // a constant read meanwhile is one
	auto& defs = definitions<node>::instance();
	const tref joined = join_registered_definitions<node>(fm, rules);
	const text_around_scope around(joined);
	const tref text = infer_ba_types<node>(joined, defs.get_global_scope(),
		defs.get_definition_heads(), { .diagnostics = &r.report(),
			.comparisons_wait = true }).first;
	if (!text) {
		if (!r.has_error()) r.error(code::type_error,
			"a formula does not type with the definitions it calls",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		return r;
	}
	rewriter::rules typed;
	for (tref d : (tt(text) | tau::definitions || tau::rec_relation).values())
		typed.emplace_back(tau::geth(tau::get(d).first()),
			tau::geth(tau::get(d).second()));
	rr<node> read(typed, tau::geth(tt(text) | tau::main | tau::wff | tt::ref));
	TAU_TRY([[maybe_unused]] const bool ok, validate_rr_types<node>(read));
	return r.with_value(std::move(read));
}

// The names free in the formula @p fm, which calls the definitions @p called, when
// @p written, @p fm with the calls written out, has lost one of them: a name in an
// argument that no body reads. None when the evaluation finds them all in @p written.
template <NodeType node>
static specification_variables<node> names_lost_with_calls(tref fm,
	const call_definitions<node>& called, tref written)
{
	const auto left = variables_as_written<node>(written, called).names;
	auto out = variables_as_written<node>(fm, called);
	if (std::ranges::includes(left, out.names)) return {};
	return out;
}

// The free names of the text @p written (tau_spec::as_written). Its types are left
// out: a quantifier or a head writes `x:sbf` once and its scope writes `x`. A name that
// is applied is none of them: the text around can define it.
template <NodeType node>
std::vector<std::string> free_names_as_written(tref written) {
	using tau = tree<node>;
	if (!written) return {};
	use_hooks_guard<node> hooks_off(false); // they fold `x = 0 || T`
	// the type of a t that a call takes says that it is not the time
	const auto typed = variables_as_written<node>(written, {});
	written = untype_all<node>(written);
	auto names = variables_as_written<node>(written, {}).names;
	// the text around can define a name that is called with the time
	if (typed.t_is_time || !std::ranges::contains(typed.names, "t")) std::erase(names, "t");
	else if (!std::ranges::contains(names, "t")) names.push_back("t");
	for (tref call : tau::get(written).select_all(is<node, tau::bf_ref>))
		if (tref ref = tau::get(call).first();
			second_order::plain_call_args<node>(ref))
				std::erase(names, tau::get(ref)[0].get_string());
	return names;
}

// The formula @p fm with its calls of @p called (definitions_read_by_calls)
// written out, typed with them (typed_with_definitions), and the text is read as the
// parse reads a formula typed so. A call is short for its body, so the text means what
// @p fm means. A call that no rule takes stays, and the evaluation says so. So does a
// call that asks for a fixed point where @p fm is no formula over infinite traces
// (@p infinite): over finite ones the evaluation constrains the comparisons first.
// With @p mark and @p infinite the start at step 0 marks the comparisons that it leaves
// open. An error when the types do not match, when the call comes back to itself, when its
// arguments leave open which rule takes it, or when a name is free that the text has no
// more (names_lost_with_calls).
template <NodeType node>
static result<tref> text_of_calls(tref fm, const call_definitions<node>& called,
	bool infinite, bool mark = false)
{
	using tau = tree<node>;
	result<tref> r;
	rewriter::rules rules;
	for (const auto& [ref, body] : called) {
		const bool formula = tau::get(body).is(tau::wff);
		const size_t type = tau::get(body).get_ba_type();
		const tref head = formula
			? build_wff_ref<node>(ref) : build_bf_ref<node>(ref, type);
		rules.emplace_back(tau::geth(head), tau::geth(body));
	}
	TAU_TRY(rr<node> typed, typed_with_definitions<node>(fm, rules));
	TAU_TRY(tref e, infinite
		? calls_and_fixed_points_written_out<node>(std::move(typed), mark)
		: calls_written_out<node>(std::move(typed)));
	if (const auto free = names_lost_with_calls<node>(fm, called, e); !free.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message<node>(free));
	return r.with_value(unnest_nested_always<node>(e));
}

// The text of the calls of @p fm (text_of_calls) as it can be started at step 0.
// nullptr when there is none here: a starred read is left, which is decided before the
// start. @p why then says which calls these are, as in "the call of @p why".
template <NodeType node>
static result<tref> write_calls_out(tref fm, const call_definitions<node>& called,
	std::string_view* why = nullptr, bool mark = false)
{
	using tau = tree<node>;
	result<tref> r;
	auto no_text = [&r, why](std::string_view calls) -> result<tref> {
		if (why) *why = calls;
		return r.with_value(nullptr);
	};
	if (!tau::get(fm).is(tau::wff)) return no_text("a definition in a term");
	TAU_TRY(tref text, text_of_calls<node>(fm, called, true, mark));
	if (has_weak_read<node>(text))
		return no_text("a definition with or beside a starred read such as "
			"`o1[t+1*]`");
	return r.with_value(text);
}

// The first steps must see every body whose meaning depends on its
// step. A delay done before expansion may also need the remaining
// bodies to separate rules that read ahead. @p mark as in text_of_calls.
template <NodeType node>
static result<tref> calls_written_for_start(tref fm,
	const call_definitions<node>& stated, bool delay = false, bool mark = false)
{
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	auto called = definitions_read_by_calls<node>(fm, stated);
	if (calls_read_their_step<node>(fm, called)) {
		std::string_view why;
		TAU_TRY(tref written, write_calls_out<node>(fm, called, &why, mark));
		if (!written) return r.with_error(code::unsupported_operation,
			"the call of " + std::string(why) + " is not supported yet where "
			"an earlier step is read, as by `o1[t-1]`: write its body in "
			"place of the call",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		LOG_DEBUG << "Calls written out for the start at step 0: "
			<< LOG_FM(written);
		if (!delay) return r.with_value(written);
		fm = written;
		called = definitions_read_by_calls<node>(fm, stated);
	}
	// If a body cannot be used for this split, the statements share a delay.
	if (delay && !called.empty() && (has_lookahead<node>(fm)
		|| std::ranges::any_of(called, [](const auto& d) {
			return has_lookahead<node>(d.second); }))) {
		auto written = write_calls_out<node>(fm, called, nullptr, mark);
		if (written.has_value() && written.value()) fm = written.value();
	}
	return r.with_value(fm);
}

// True while a formula is started that only its negation is decided of, as valid
// decides it: every statement is read there with the opposite sign.
inline thread_local bool decided_by_negation = false;

// The extent of the start of such a formula, with @p on.
struct decided_by_negation_scope : scoped_value<bool> {
	explicit decided_by_negation_scope(bool on)
		: scoped_value(decided_by_negation, decided_by_negation || on) {}
};

// True while a text is read whose validity is asked, with no command in it to
// say so (api::valid of a string).
inline thread_local bool validity_asked = false;

// The extent of reading such a text.
struct validity_asked_scope : scoped_value<bool> {
	validity_asked_scope() : scoped_value(validity_asked, true) {}
};

// Given a formula with a temporal operator and a read ahead, does a
// statement reading ahead occur negatively, or with both signs?
template <NodeType node>
static bool reads_ahead_negated(tref fm, bool negated) {
	using tau = tree<node>;
	tref o = op_of<node>(fm);
	if (!o) return negated;
	const auto& t = tau::get(o);
	if (!is_connective(t.value.nt)) return negated;
	// `<->`, `^^` and `? :` read an operand both ways
	if (operand_way(t.value.nt, 0) == 0) return true;
	for (size_t i = 0; i < t.children_size(); ++i) {
		const tref c = t.child(i);
		if (has_temporal<node>(c) && has_lookahead<node>(c)
			&& reads_ahead_negated<node>(c, negated != (operand_way(t.value.nt, i) < 0)))
				return true;
	}
	return false;
}

// The formula @p fm, which reads nothing back, with every negation above a
// statement that reads ahead moved into the statement, where one stands under a
// negation; @p fm itself elsewhere. With @p negation the negation of @p fm is
// what is decided, and its statements are the ones brought to that form.
template <NodeType node>
tref negations_moved_in(tref fm, bool negation) {
	using tau = tree<node>;
	if (!has_lookahead<node>(fm) || !has_temporal<node>(fm)) return fm;
	auto both = [](tref n) {
		const auto& t = tau::get(n);
		return t.has_child() && operand_way(t[0].value.nt, 0) == 0 && has_temporal<node>(n);
	};
	if (!reads_ahead_negated<node>(fm, negation) && !tau::get(fm).find_top(both))
		return fm;
	use_hooks_guard<node> hooks_off(false);
	tref moved = statement_nnf<node>(fm, negation, false, true);
	return negation ? tau::build_wff_neg(moved) : moved;
}

// The negation of the formula @p fm; of `!g`, the form the start at step 0 gives a
// formula whose negation is decided, it is g as it stands, whether the hooks run or
// not.
template <NodeType node>
tref negation_decided(tref fm) {
	using tau = tree<node>;
	const tref o = op_of<node>(fm);
	return o && tau::get(o).is(tau::wff_neg) ? tau::get(o).first()
		: tau::build_wff_neg(fm);
}

// Whether the start at step 0 has to move the calls of @p fm
// (calls_read_their_step) and finds their text only in the command: a body with a
// starred read, which is decided before the start. Every other call is written out
// where the formula starts (calls_written_for_start).
template <NodeType node>
static bool calls_need_the_command(tref fm, const call_definitions<node>& stated) {
	using tau = tree<node>;
	// The comparison that decides a starred read in an argument is in
	// the body, even when the argument is given by an operator value.
	if (has_weak_read<node>(fm) && tau::get(fm).find_top(is<node, tau::wff_ref>))
		return true;
	const auto called = definitions_read_by_calls<node>(fm, stated);
	return calls_read_their_step<node>(fm, called)
		&& std::ranges::any_of(called, [](const auto& d) {
			return has_weak_read<node>(d.second); });
}

// Whether a predicate call of @p fm reads the variable of a quantifier over time.
// The definition can read it at other steps, so the value that a `G` beside the
// call keeps in a stream (keep_quantified_values) shows only once the call is
// written out.
template <NodeType node>
static bool calls_read_a_value_over_time(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		return is_quantifier_over_time<node>(n)
			&& quantifiers_over_time_detail::occurs_below<node>(
				tau::get(n)[0].first(), tau::get(n)[0].second(),
				is<node, tau::wff_ref>);
	}) != nullptr;
}

// @p fm, a REPL command or a specification, with the calls written out in each
// formula of @p zero, the formulas that start at step 0, whose calls the
// start has to move and finds no text for (calls_need_the_command), and in each
// formula a decision or a run takes whose calls read a value over time
// (calls_read_a_value_over_time). Each call is replaced by its body
// (text_of_calls), so the formula starts as the same formula typed without calls
// does. A command that takes a call alone (`sat p()`), in @p calls as a formula,
// takes that formula. A formula stays as written when a call would be left in it.
template <NodeType node>
static result<tref> zero_write_out_calls(tref fm, const std::set<tref>& zero,
	const trefs& calls, const call_definitions<node>& stated)
{
	using tau = tree<node>;
	result<tref> r;
	// Only calls read over infinite traces may expand a fixed point here.
	std::map<tref, bool> moved;
	for (tref w : zero)
		if (calls_need_the_command<node>(w, stated)) moved[w] = true;
	for (tref s : input_specifications<node>(fm))
		for (tref w : top_formulas<node>(s))
			if (calls_read_a_value_over_time<node>(w)) moved[w] = zero.contains(w);
	// the calls taken alone, each with the formula it stands for
	subtree_map<node, tref> alone;
	for (tref w : calls)
		if (calls_need_the_command<node>(w, stated)) {
			moved[w] = true;
			alone[tau::get(w)[0].first()] = w;
		}
	if (moved.empty()) return r.with_value(fm);
	const tref formulas = with_top_formulas<node>(fm, alone);
	subtree_map<node, tref> texts;
	for (tref w : top_formulas<node>(formulas)) {
		const auto it = moved.find(w);
		if (it == moved.end() || texts.contains(w)) continue;
		const auto called = definitions_read_by_calls<node>(w, stated);
		if (called.empty()) continue;
		TAU_TRY(tref text, text_of_calls<node>(w, called, it->second));
		if (definitions_read_by_calls<node>(text, stated).empty()) texts[w] = text;
	}
	return r.with_value(with_top_formulas<node>(formulas, texts));
}

// The started formula @p fm with 1 for each mark that the rounds of a recurrence brought
// and that is still read at a step after the first ones: there each comparison has its
// sample, and its mark has no say.
template <NodeType node>
static tref with_played_marks(tref fm) {
	using tau = tree<node>;
	auto is_left = [](tref n) {
		return is_open_mark<node>(n) && !is_io_initial<node>(n); };
	if (!tau::get(fm).find_top(is_left)) return fm;
	subtree_map<node, tref> played;
	{
		use_hooks_guard<node> hooks_on(true);
		for (tref a : tau::get(fm).select_top(is_read_comparison<node>)) {
			subtree_map<node, tref> m;
			for (tref b : tau::get(a).select_all(is<node, tau::bf>))
				if (tau::get(b).child_is(tau::variable) && is_left(tau::get(b).first()))
					m.emplace(b, tau::_1(tau::get(b).get_ba_type()));
			if (!m.empty()) played.emplace(a, rewriter::replace<node>(a, m));
		}
	}
	return rewriter::replace<node>(fm, played);
}

template <NodeType node>
result<tref> start_reads_at_zero(tref fm,
	const call_definitions<node>& stated, bool mark = false)
{
	using tau = tree<node>;
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	TAU_TRY(fm, calls_written_for_start<node>(fm, stated, false, mark));
	// K counts the reads of streams only. The offsets of a call, as in
	// `p[t-1](x)`, index a recurrence, which the normalizer unrolls to
	// fixed indices: they read no stream and name no step, so they do not
	// count (the streams the body reads do, once it stands in the text).
	const int_t K = get_deepest_lookback<node>(fm);
	// a constant in the formula is no part of the question
	const bool refuted = decided_by_negation && !reads_before_start_are_past;
	if (K == 0) return r.with_value(negations_moved_in<node>(fm, refuted));
	// an interval is two comparisons, each with its own reads
	{
		subtree_map<node, tref> m;
		for (tref n : tau::get(fm).select_all([](tref n) {
			return tau::get(n).child_is(tau::bf_interval)
				&& has_lookback<node>(n); }))
			if (tref both = comparisons_of_interval<node>(n)) m[n] = both;
		if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	}
	// The instances below read up to the step K-1 plus the furthest forward
	// reference: one past the last step an int_t holds is refused before any
	// is written.
	if (const int64_t last = int64_t{K} - 1
			+ int64_t{max_forward_offset<node>(fm)};
		last > int64_t{std::numeric_limits<int_t>::max()})
		return r.with_error(code::unsupported_operation,
			"the start at step 0 needs time point " + std::to_string(last)
			+ ", past " + std::to_string(std::numeric_limits<int_t>::max())
			+ ", the last one Tau represents",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	// A capture reads its formula from a step of its own, which the
	// instances below would not move: refused, so that no verdict comes
	// from the old start.
	if (tau::get(fm).find_top(is<node, tau::capture>))
		return r.with_error(code::unsupported_operation,
			"a read before the current step in a formula with a capture "
			"is not supported yet, as every statement starts at step 0",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	// Without a temporal operator the formula is an invariant B: B at the fixed
	// steps 0 to K-1, and B itself, which reads no step before 0 from K on.
	if (!has_temporal<node>(fm)) {
		const auto [x, from_k] = invariant_from_0<node>(fm, K, mark);
		if (x.kind == zero_value::open_v) return zero_open_read<node>(fm, x);
		const tref later = with_played_marks<node>(from_k);
		if (x.kind == zero_value::t_v) return r.with_value(later);
		++early_steps_written;
		return r.with_value(tau::build_wff_and(
			x.template as_formula<node>(), later));
	}
	// Every temporal statement occurs positively from here on (zero_nnf),
	// so that a negation, an implication or an equivalence around one is
	// started like a conjunction: `!G B` is `F !B`, and the instances and
	// guards below are those of the statement in negation normal form.
	//
	// Where the negation of the formula is what is decided, it is written as the
	// negation of that one, whose statements occur positively, as in
	// negations_moved_in: `!(p && q)` is `!p || !q`, each asked from step 0 on, and
	// one that a forward reference delays keeps its start, which it has under no
	// negation. Where a statement of the negation cannot be started, the formula is
	// started as it stands: a refusal then names the statement as written.
	if (refuted) {
		const size_t marks = zero_open_marks.size();
		auto negation = zero_start_statements<node>(
			negated_nnf<node>(fm, mark), K, false, mark);
		if (negation.has_value()) {
			// the marks are read under the negation in front
			for (size_t i = marks; i < zero_open_marks.size(); ++i)
				zero_open_marks[i].way = -zero_open_marks[i].way;
			return r.with_value(negations_moved_in<node>(tau::build_wff_neg(
				with_played_marks<node>(negation.value())), true));
		}
		zero_open_marks.erase(zero_open_marks.begin()
			+ static_cast<std::ptrdiff_t>(marks), zero_open_marks.end());
	}
	TAU_TRY(tref started, zero_start_statements<node>(
		zero_nnf<node>(fm, false, mark), K, false, mark));
	// Each comparison before step 0 has its value now, so a part that stayed as
	// written can be copied.
	return r.with_value(negations_moved_in<node>(
		with_played_marks<node>(started), refuted));
}

// A bare argument such as `sat rules()` needs a formula position before
// its body can replace it.
template <NodeType node>
static tref lone_calls_as_formulas(tref fm) {
	using tau = tree<node>;
	const auto stated = stated_definitions<node>(fm, true);
	subtree_map<node, tref> changes;
	auto wrap = [&](tref a, size_t) {
		if (!tau::get(a).is(tau::ref)) return a;
		const auto called = definitions_read_by_calls<node>(a, stated);
		if (!calls_read_their_step<node>(a, called)) return a;
		const rr_sig s = get_rr_sig<node>(a);
		for (const auto& [head, body] : called)
			if (defines_call(get_rr_sig<node>(head), s) && tau::get(body).is(tau::wff))
				return build_wff_ref<node>(a);
		return a;
	};
	for (tref cmd : tau::get(fm).select_top(takes_specification<node>))
		if (tref x = rewrite_children<node>(cmd, wrap); x != cmd) changes[cmd] = x;
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

/** @internal @copydoc delay_and_start @endinternal */
template <NodeType node>
result<tref> delay_and_start(tref fm, bool mark) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !tau::get(fm).is(tau::wff)) return r.with_value(fm);
	tref alone = delay_alone<node>(fm);
	if (alone == fm) return r.with_value(fm);
	// no call is left in it: with one it would be fm
	return start_reads_at_zero<node>(alone, {}, mark);
}

// Whether the start at step 0 leaves a comparison of the statement @p fm open, which
// calls definitions of @p stated. A read that a time constraint covers is not open.
template <NodeType node>
static bool open_at_start(tref fm, const call_definitions<node>& stated) {
	const size_t marks = zero_open_marks.size();
	const auto started = start_reads_at_zero<node>(fm, stated, true);
	zero_open_marks.resize(marks);
	return started.has_value() && holds_open_mark<node>(started.value());
}

/** @internal @copydoc start_at_step_zero @endinternal */
template <NodeType node>
result<tref> start_at_step_zero(tref fm) {
	result<tref> r;
	if (!fm) return r.with_value(fm);
	if (!ltl_finite_reading()) fm = end_guards_held<node>(fm);
	return start_reads_at_zero<node>(fm, {});
}

/** @internal @copydoc constant_at_step_zero @endinternal */
template <NodeType node>
result<tref> constant_at_step_zero(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || ltl_finite_reading()) return r.with_value(fm);
	const size_t written = early_steps_written;
	auto started = [&] {
		const scoped_value past{ reads_before_start_are_past, true };
		return start_at_step_zero<node>(fm);
	}();
	if (!started.has_value()) return started;
	if (!started.value() || early_steps_written == written)
		return r.with_value(fm);
	use_hooks_guard<node> hooks_on(true);
	tref s = tau::reget(started.value());
	LOG_DEBUG << "Constant with every statement started at step 0: "
		<< LOG_FM(s);
	return r.with_value(s);
}

// Whether the formula @p n reads a stream at a relative step outside every
// temporal operator.
template <NodeType node>
static bool reads_bare_time(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top_until([](tref v) {
		return is_child<node, tau::io_var>(v)
			&& reads_stream_at_relative_time<node>(v); },
		is_temporal_quantifier<node>) != nullptr;
}

// @p n with its reads outside every temporal operator at step 0, where such a
// part of a statement is read. nullptr when one of them would be before step 0.
template <NodeType node>
static tref bare_reads_at_zero(tref n) {
	using tau = tree<node>;
	bool before = false;
	auto fixed = [&before](tref v) -> tref {
		if (!is_child<node, tau::io_var>(v) || is_io_initial<node>(v))
			return v;
		const int_t j = steps_ahead<node>(v);
		if (j < 0) before = true;
		return j < 0 ? v : io_var_read_at<node>(v, tau::get_integer(j));
	};
	auto visit = [](tref v) { return !is_temporal_quantifier<node>(v); };
	const tref out = pre_order<node>(n).apply_unique_until_change(fixed, visit);
	return before ? nullptr : out;
}

// The commands of the line @p fm that take no specification.
template <NodeType node>
static trefs other_commands(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).select_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::cli_command)
			&& !(t.has_child() && takes_specification<node>(t.first()));
	});
}

// Keep a quantified value in a stream before the delay, so any added reads
// move with the written ones. Only a formula used at step 0 can fix a new
// bare read there. A history entry may later stand under another operator.
// Moving a binder could copy an open comparison or merge two, so in that
// case wait for the comparison to receive its mark.
template <NodeType node>
static tref keep_quantified_values(tref fm, const std::set<tref>& at_zero) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	// @p n with the values kept in each part of it that @p top selects
	auto keep_parts = [](tref n, auto top, auto keep) {
		subtree_map<node, tref> m;
		for (tref p : tau::get(n).select_top(top))
			if (tref k = keep(p); k != p) m[p] = k;
		return m.empty() ? n : rewriter::replace<node>(n, m);
	};
	auto keep = [](tref n) {
		return commute_quantifiers_over_time<node>(n, true); };
	// The rewrite of a formula replaces it under every command of the line: one
	// that stands under another command as well is not written for step 0.
	std::optional<trefs> others;
	auto starts_at_zero = [&](tref w) {
		if (!at_zero.contains(w)) return false;
		if (!others) others = other_commands<node>(fm);
		return std::ranges::none_of(*others, [w](tref o) { return contains<node>(o, w); });
	};
	subtree_map<node, tref> m;
	for (tref w : top_formulas<node>(fm)) {
		bool quantified = false;
		const bool untyped = any_node<node>(w, [&](tref q) {
			if (!is_quantifier_over_time<node>(q)) return false;
			quantified = true;
			return tau::get(q)[0][0].get_ba_type() == 0;
		}, idni::all);
		if (!quantified || untyped) continue;
		// each outermost quantifier over time or temporal operator by itself
		const tref k = keep_parts(w, [&](tref n) {
			return is_quantifier_over_time<node>(n) || is_child_temporal_quantifier<node>(n);
		}, [&](tref n) -> tref {
			const tref kept = keep(n);
			if (kept != n && at_zero.contains(w)
				&& quantifiers_over_time_detail::value_reads<node>(n).plain
				&& open_at_start<node>(n, stated_definitions<node>(fm, true)))
					return n;
			// a bare read that was written is refused as before
			if (!reads_bare_time<node>(kept) || reads_bare_time<node>(n))
				return kept;
			if (starts_at_zero(w))
				if (tref z = bare_reads_at_zero<node>(kept)) return z;
			return keep_parts(n, is_child_temporal_quantifier<node>, keep);
		});
		if (k != w) m[w] = k;
	}
	return with_top_formulas<node>(fm, m);
}

// A mark can survive only if every use of the formula bounds it.
// The statements of some formulas stay as they are (keeps_statements).
struct start_marks {
	std::set<tref> bounded, kept;
};

// Decisions and runs over infinite traces start at step 0. Read changes of
// trace semantics in command order, since the whole line is parsed at once.
// A command taking a bare call starts the formula the call stands for.
template <NodeType node>
static std::set<tref> zero_starts(tref f, trefs* calls = nullptr,
	start_marks* marks = nullptr)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	std::set<tref> out, unbounded;
	if (!start_reads_at_zero_on) return out;
	std::map<tref, size_t> taken;
	bool finite = ltl_finite_routing(), has_arg = false;
	for (tref cmd : tau::get(f).select_top([](tref n) {
		return takes_specification<node>(n) || tau::get(n).is(tau::set_cmd); }))
	{
		if (tau::get(cmd).is(tau::set_cmd)) {
			auto name = tt(cmd) | tau::option_name;
			auto value = tt(cmd) | tau::option_value;
			if (!name || !value || (name | tt::string) != "ltl-semantics")
				continue;
			std::string v = value | tt::string;
			if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
				v = v.substr(1, v.size() - 2);
			// A refused setting leaves the previous semantics in force.
			if (v == "finite") finite = true;
			else if (v == "infinite" || v.empty()) finite = false;
			continue;
		}
		const bool keeps = keeps_statements(tau::get(cmd).get_type());
		for (tref a : tau::get(cmd).children()) {
			const bool call = tau::get(a).is(tau::ref);
			if (!call && !tau::get(a).is(tau::wff) && !tau::get(a).is(tau::spec))
				continue;
			has_arg = true;
			if (call && calls && !finite) calls->push_back(a);
			if (!marks && (finite || call)) continue;
			for (tref w : top_formulas<node>(a)) {
				if (marks) {
					if (finite) unbounded.insert(w);
					else ++taken[w];
				}
				if (finite || call) continue;
				out.insert(w);
				if (marks && keeps) marks->kept.insert(w);
			}
		}
	}
	if (calls) for (tref& a : *calls) a = build_wff_ref<node>(a);
	if (!has_arg && !finite) {
		for (tref a : input_specifications<node>(f))
			for (tref w : top_formulas<node>(a)) out.insert(w);
		if (marks && marked_for != marking::none) marks->bounded = out;
	}
	if (!marks) return out;
	// Replacement also reaches uses in other commands. A definition stays as it is
	// (with_top_formulas), so the head of `p() := ...` is no use of `p()`.
	const trefs others = other_commands<node>(f);
	for (const auto& [w, n] : taken)
		if (n == 1 && out.contains(w) && !unbounded.contains(w)
			&& std::ranges::none_of(others, [w](tref o) { return contains<node>(o, w); }))
				marks->bounded.insert(w);
	return out;
}

// A set counts each formula once. Visit it in text order for diagnostics.
template <NodeType node>
static trefs ordered_starts(const std::set<tref>& zero) {
	trefs in_order(zero.begin(), zero.end());
	std::ranges::sort(in_order, tree<node>::subtree_less);
	return in_order;
}

/** @internal @copydoc shift_forward_references @endinternal */
template <NodeType node>
result<tref> shift_forward_references(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm) return r.with_value(fm);
	// a reference's offsets index a recurrence, which only looks back
	for (tref o : tau::get(fm).select_all(is<node, tau::offsets>)) {
		if (tau::get(o).find_top(is<node, tau::fwd_shift>))
			return r.with_error(code::invalid_argument,
				"a forward offset [n+k] is not allowed in a recurrence "
				"relation", {{label::value, truncate_for_message(
					TAU_TO_STR(o))}});
		if (has_weak_read<node>(o))
			return r.with_error(code::invalid_argument,
				"a weak mark * is not allowed in the offsets of a "
				"recurrence relation", {{label::value,
					truncate_for_message(TAU_TO_STR(o))}});
	}
	// Over infinite traces a constraint of a formula read under `ltl-semantics
	// finite` (the hidden stream, 1 at every step of a trace) holds, also
	// before step 0, where such a formula says nothing.
	if (!ltl_finite_routing()) fm = end_guards_held<node>(fm);
	// Step 0 is on every trace: a star there marks nothing (`x[0*]`).
	fm = strip_weak_marks<node>(fm, [](tref v) {
		return is_io_initial<node>(v) && get_io_time_point<node>(v) == 0; });
	if (start_reads_at_zero_on && tau::get(fm).find_top(is<node, tau::ref>)) {
		use_hooks_guard<node> hooks_off(false);
		trefs calls;
		const auto zero = zero_starts<node>(fm, &calls);
		TAU_TRY(fm, zero_write_out_calls<node>(fm, zero, calls,
			stated_definitions<node>(fm, true)));
	}
	if (!keeps_quantifiers_as_written()
		&& tau::get(fm).find_top(is_quantifier_over_time<node>))
		fm = keep_quantified_values<node>(fm, zero_starts<node>(fm));
	const bool finite = ltl_finite_routing();
	if (has_weak_read<node>(fm)) {
		trace_guards<node> stars;
		stars.infinite = stars.with_calls = true;
		// Constants inside an update have a past of their own.
		if (missing_in_update && !tau_constant_shift && !finite) {
			stars.update = missing_in_update;
			TAU_TRY(fm, guard_reads_outside_trace<node>(fm, stars));
		} else {
			subtree_map<node, tref> m;
			const trefs starts = ordered_starts<node>(zero_starts<node>(fm));
			for (tref w : starts) {
				TAU_TRY(tref d, guard_reads_outside_trace<node>(w, stars));
				if (d != w) m[w] = d;
			}
			fm = with_top_formulas<node>(fm, m);
		}
		TAU_TRY(fm, strip_covered_weak_lookbacks<node>(fm, finite));
		// No read can fall past the end of an infinite trace.
		if (!finite) fm = strip_weak_marks<node>(fm);
	}
	if (!finite && start_reads_at_zero_on) fm = lone_calls_as_formulas<node>(fm);
	trefs calls;
	start_marks marks;
	const auto zero = zero_starts<node>(fm, &calls, &marks);
	const auto stated = finite && zero.empty() && calls.empty()
		? call_definitions<node>{} : stated_definitions<node>(fm, true);
	for (tref c : calls) {
		TAU_TRY([[maybe_unused]] tref z, start_reads_at_zero<node>(c, stated));
	}
	if (finite) {
		// Only commands after a switch to infinite traces start here.
		// Their delay waits for the command. Finite reads keep their
		// written step so a read beyond the last step is still asked.
		std::set<tref> over_infinite;
		if (!zero.empty()) {
			subtree_map<node, tref> m;
			const trefs starts = ordered_starts<node>(zero);
			for (tref w : starts) {
				const scoped_value by{ marked_for,
					marks.kept.contains(w) ? marking::statements : marked_for };
				TAU_TRY(tref z, start_reads_at_zero<node>(w, stated,
					marks.bounded.contains(w)));
				over_infinite.insert(z);
				if (z != w) m[w] = z;
			}
			fm = with_top_formulas<node>(fm, m);
		}
		// Now, and not when the command runs: until then a hook can write
		// `x <= 0` over one bit as `x = 0`, which is another comparison where
		// x is missing.
		trace_guards<node> guards;
		guards.over_infinite = &over_infinite;
		guards.warn = true;
		TAU_TRY(fm, comparisons_over_finite<node>(fm, guards));
		return r.with_value(fm);
	}
	// Lower a comparison only once its missing reads have been decided.
	auto over_bits = [](tref x) -> result<tref> {
		result<tref> r;
		x = conditions_unmarked<node>(x);
		if (reads_untyped || !tau::get(x).find_top(pack_lowers<node>))
			return r.with_value(x);
		return pack_lower_readings<node>(x);
	};
	// A delay must move a rule and the streams its definitions read
	// together. A command or a specification with local definitions
	// can do that after expanding the calls.
	const bool at_call_site = !defer_past_forward_shift && !stated.empty();
	// History entries get their start when the command takes them.
	auto together = [&](tref w) {
		return !ltl_finite_reading()
			&& (!start_reads_at_zero_on || zero.contains(w));
	};
	// The formula @p w of the line as its command reads it, started and delayed.
	// With @p refutes the command decides the negation of @p w.
	auto shifted = [&](tref w, bool refutes) -> result<tref> {
		result<tref> r;
		// A formula that a decision or a run takes over infinite traces
		// starts at step 0, as written, before any delay: a definition is
		// not started, it is read where it is called.
		tref z = w;
		if (zero.contains(w)) {
			const decided_by_negation_scope negated(refutes);
			const scoped_value by{ marked_for,
				marks.kept.contains(w) ? marking::statements : marked_for };
			const bool mark = marks.bounded.contains(w);
			// A command or a local definition leaves the split until expansion.
			TAU_TRY(tref text, calls_written_for_start<node>(w, stated,
				!defer_past_forward_shift && !at_call_site, mark));
			TAU_TRY(z, start_reads_at_zero<node>(text, stated, mark));
			// An open comparison has one truth at a step, whatever becomes of
			// the text around it. So the quantifiers and the delay move the
			// started formula then, and the text itself where none is open.
			const bool open = holds_open_mark<node>(z);
			if (open) {
				use_hooks_guard<node> hooks_off(false);
				text = z = commute_quantifiers_over_time<node>(z);
			}
			TAU_TRY(tref alone, delay_and_start<node>(text, mark && !open));
			if (alone != text) z = alone;
		}
		TAU_TRY(z, over_bits(z));
		// A formula that calls a definition is delayed once its calls
		// are expanded (nso_rr_apply), started at step 0 here.
		if (at_call_site && tau::get(z).find_top(is<node, tau::ref>))
			return r.with_value(z);
		TAU_TRY(tref s,
			shift_forward_references_of_wff<node>(z, together(w)));
		return r.with_value(s);
	};
	// valid decides the negation of its formula. The same formula can stand
	// under another command of the line, which reads it as it is written, and a
	// replaced node is not descended into: a valid command is replaced whole.
	// So are solve and lgrs, which take each read as a variable.
	const bool refuted = validity_asked && !tau_constant_shift
		&& !tau_value_shift;
	subtree_map<node, tref> changes;
	for (tref x : tau::get(fm).select_top(is<node>({
		tau::wff, tau::rec_relation, tau::valid_cmd, tau::solve_cmd,
		tau::lgrs_cmd })))
	{
		// a definition is left as written: what calls it moves it
		if (tau::get(x).is(tau::rec_relation)) continue;
		if (tau::get(x).is(tau::wff)) {
			TAU_TRY(tref s, shifted(x, refuted));
			if (s != x) changes[x] = s;
			continue;
		}
		std::optional<reads_as_written_scope> values;
		if (asks_values<node>(x)) values.emplace();
		subtree_map<node, tref> own;
		for (tref w : top_formulas<node>(x)) {
			TAU_TRY(tref s, shifted(w, !values));
			if (s != w) own[w] = s;
		}
		// also where it is x itself: a change of the same formula under
		// another command is none of x
		changes[x] = with_top_formulas<node>(x, own);
	}
	return over_bits(with_top_formulas<node>(fm, changes));
}

// Fast extractors (not depending in extractors, just direct access to the tree structure)

/** @internal @copydoc get_temporally_quantified_formula @endinternal */
template <NodeType node>
tref get_temporally_quantified_formula(tref n) {
	using tau = tree<node>;

	if (is_child_temporal_quantifier<node>(n)) return tau::trim2(n);
	else if (is_temporal_quantifier<node>(n)) return tau::trim(n);
	return n;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_EXTRACTORS_TMPL_H__
