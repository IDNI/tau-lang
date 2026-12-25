// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_EXTRACTORS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_EXTRACTORS_TMPL_H__

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "tau_tree.h"
#include "definitions.h"
#include "ltl_aba_limits.h"
#include "engine_streams.h"
#include "reset_hooks.h"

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
	// traverse to ref if n is a head wrapped as wff > wff_ref or bf > bf_ref,
	// or if n is wff_ref or bf_ref
	auto r = tt(n);
	if (auto wrapped = r | tau::wff_ref; wrapped) r = wrapped;
	else if (auto wrapped = r | tau::bf_ref; wrapped) r = wrapped;
	if (auto r_as_child = r | tau::ref; r_as_child) r = r_as_child;
	return { rr_dict(r | tau::sym | tt::string),
		(r | tau::offsets || tau::offset).size(),
		(r | tau::ref_args || tau::ref_arg).size() };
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
		if (t.is(tau::io_var)) {
			// The key is built the registrars' way,
			// variable(io_var(var_name)) without the offset, so it
			// equals what add_input_console/add_output_console
			// register. canonize<node>(n) does not fit here: it
			// expects the enclosing `variable` node and returns a bare
			// io_var unchanged, offset subtree and all.
			tref var_name = get_var_name_node<node>(n);
			tref var = var_name
				? tau::get(tau::variable,
					tau::get(tau::io_var, { var_name }))
				: canonize<node>(n);
			if (auto it = ctx.inputs.find(var); it != ctx.inputs.end())
				return t.replace_value(
					t.value.replace_data(1));
			if (auto it = ctx.outputs.find(var); it != ctx.outputs.end())
				return t.replace_value(
					t.value.replace_data(2));

			size_t direction = io_var_direction<node>(n);
			if (direction) return t.replace_value(
					t.value.replace_data(direction));
		}
		return n;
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
	return tau::get(resolve_io_vars<node>(ctx, written)).select_all_until(
		[](tref n) {
			const tau& t = tau::get(n);
			return t.is(tau::variable) && t.child_is(tau::io_var);
		}, is<node, tau::ba_constant>);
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
		// A spec kept as written leaves the ref_arg untyped; its
		// argument expression still carries the inferred type.
		if (at[0].children_size() > 0 && at[0][0].is(tau::variable)) {
			types.push_back(get_effective_ba_type<node>(at[0][0].get()));
			continue;
		}
		size_t type = get_effective_ba_type<node>(at[0].get());
		types.push_back(type ? type : get_effective_ba_type<node>(a));
	}
	return types;
}

// Every case of one recurrence family (same symbol name, offset
// arity, AND ref-arg arity -- the full rr_sig, as is_functional_ref and the
// fixpoint-call machinery identify a family; an indexed family `f[n]/f[0]`
// and an unrelated plain function `f(x)` sharing the name and argument
// count are different families) must agree on the effective BA types of
// its head arguments. Cases are entered as separate statements and
// inferred independently, so a half-annotated family type-checks per case
// but can never match one set of call arguments: the indexed call silently
// fails to expand and the fixpoint enumeration never reaches its base
// case. Rejecting the family here names both offending cases.
//
// A position no case pins (type 0, e.g. a nested-ref match pattern) is a
// wildcard. Returns true, or a type_error naming the disagreeing case
// heads.
template <NodeType node>
result<bool> validate_rr_case_types(const rr<node>& defs) {
	result<bool> r;
	struct family_state {
		std::vector<size_t> types; // 0 = unpinned/wildcard so far
		std::vector<tref> heads;   // case head that pinned types[i]
	};
	std::map<rr_sig, family_state> families;
	for (const auto& rel : defs.rec_relations) {
		tref head = unwrap_to_ref<node>(rel.first->get());
		if (!head) continue;
		rr_sig fam = get_rr_sig<node>(head);
		std::vector<size_t> types =
			collect_immediate_ref_arg_types<node>(head);
		auto [it, inserted] = families.try_emplace(fam);
		family_state& fs = it->second;
		if (inserted) {
			fs.types.assign(types.size(), 0);
			fs.heads.assign(types.size(), nullptr);
		}
		// arg_arity is part of the family key, so every case should
		// collect exactly that many immediate ref_args; a mismatch would
		// mean this collection and get_rr_sig's own count disagree, which
		// should not happen -- skip rather than index out of bounds or
		// misreport an arity slip as a type disagreement.
		if (types.size() != fs.types.size()) {
			LOG_DEBUG << "Case skipped, its argument count differs "
				"from its family's: " << LOG_FM(head);
			continue;
		}
		for (size_t i = 0; i < types.size(); ++i) {
			if (!types[i]) continue; // wildcard here: pins nothing
			if (!fs.types[i]) { // first case to pin this position
				fs.types[i] = types[i];
				fs.heads[i] = head;
				continue;
			}
			if (fs.types[i] != types[i]) {
				return r.with_error(code::type_error,
					"the cases of a recurrence disagree on their argument types; annotate the argument the same way in every case",
					{{label::value,
						truncate_for_message(TAU_TO_STR(head))},
					 {label::expected, truncate_for_message(
						TAU_TO_STR(fs.heads[i]))}});
			}
		}
	}
	return r.with_value(true);
}

// A call whose argument types can never match its definition's
// parameter types is a silent no-op at rule-application time -- the rule
// simply never fires, so `pr2(u) := (u:sbf = 0)` followed by `pr2(z:tau)`
// would echo the call back unexpanded. Functions already
// error on this (their calls unify against the recorded signature type in
// infer_ba_types); predicates have no recorded signature, so their calls
// are checked here instead, where the definitions and every call site are
// both in hand. Rule matching treats an untyped node and :tau
// interchangeably (an untyped parameter materializes as :tau, and an
// untyped argument matches one -- verified against nso_rr_apply), so both
// normalize to tau before comparing; every other pairing must be exact. A
// reference matching no definition family is uninterpreted and stays
// legal. Returns true, or a type_error naming the first mismatching call
// in the main formula or a rule body, the definition whose body holds it
// (for a call in a rule body), the definition it calls and both types.
// Definitions that call each other with arguments of the other's types
// (`a[n](x:sbf) := b[n-1](x)` with `b[n](x:tau) := a[n-1](x)`) are such a
// pair, reported before any expansion.
//
// validate_rr_call_types_in is the worker: the calls in the roots, each with
// the rule whose body it is (null for the main formula), checked against the
// families of @p rules.
template <NodeType node>
result<bool> validate_rr_call_types_in(const rewriter::rules& rules,
	const std::vector<std::pair<tref, const rewriter::rule*>>& roots,
	const subtree_set<node>* deferred = nullptr)
{
	result<bool> r;
	using tau = tree<node>;
	struct family_state {
		std::vector<size_t> types; // 0 = unpinned by any case so far
		tref head = nullptr;       // one case head, for the message
		tref body = nullptr;       // that case's body
	};
	std::map<rr_sig, family_state> families;
	for (const auto& rel : rules) {
		tref head = unwrap_to_ref<node>(rel.first->get());
		if (!head) continue;
		auto types = collect_immediate_ref_arg_types<node>(head);
		auto [it, inserted] = families.try_emplace(get_rr_sig<node>(head),
			family_state{ types, head, rel.second->get() });
		if (!inserted && it->second.types.size() == types.size())
			// a later case may pin a position an earlier one left open
			for (size_t i = 0; i < types.size(); ++i)
				if (!it->second.types[i])
					it->second.types[i] = types[i];
	}
	if (families.empty()) return r.with_value(true);
	auto norm = [](size_t t) {
		return !t || t == untyped_type_id<node>()
			? tau_type_id<node>() : t;
	};
	// the name of type @p t as the user writes it after a colon
	auto type_name = [](size_t t) {
		auto nm = get_ba_type_name<node>(t);
		std::string s = nm.has_value() ? nm.value() : "INVALID";
		return s.starts_with(":") ? s.substr(1) : s;
	};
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
		for (tref call : tau::get(root).select_all(is<node, tau::ref>)) {
			rr_sig sig = get_rr_sig<node>(call);
			auto it = families.find(sig);
			// An offset-free call to an indexed family is that
			// family's fixpoint-call syntax (same lookup rule as
			// is_functional_ref/find_fpcalls): check it against the
			// family's argument types too.
			if (it == families.end() && sig.offset_arity == 0)
				for (auto jt = families.begin();
						jt != families.end(); ++jt)
					if (jt->first.name == sig.name
						&& jt->first.arg_arity == sig.arg_arity
						&& jt->first.offset_arity > 0) {
						it = jt;
						break;
					}
			if (it == families.end()) continue; // uninterpreted
			auto args = collect_immediate_ref_arg_types<node>(call);
			const auto& fs = it->second;
			if (args.size() != fs.types.size()) continue;
			for (size_t i = 0; i < args.size(); ++i)
				if (norm(args[i]) != norm(fs.types[i])) {
					// The API specializes an untyped formal when it sees
					// the actual arguments. Only a direct use of that
					// formal can defer this check until specialization.
					if (deferred && !args[i]) {
						using tt = typename tau::traverser;
						tref as = tt(call) | tau::ref_args | tt::ref;
						const auto& a = tau::get(as)[i];
						if (a.has_child() && a[0].has_child()
							&& deferred->contains(a[0].first())) continue;
					}
					std::string where = caller
						? "the definition " + truncate_for_message(
							definition(caller->first->get(),
								caller->second->get()))
							+ " calls "
						: "the call ";
					r.error(code::type_error, where
						+ truncate_for_message(TAU_TO_STR(call))
						+ " with an argument of type "
						+ type_name(norm(args[i]))
						+ " where the definition "
						+ truncate_for_message(
							definition(fs.head, fs.body))
						+ " takes " + type_name(norm(fs.types[i]))
						+ "; the call disagrees with the argument types of its definition and can never match; type the arguments and the definition's parameters the same way",
						{{label::value, truncate_for_message(
							TAU_TO_STR(call))},
						 {label::expected, truncate_for_message(
							TAU_TO_STR(fs.head))}});
					return false;
				}
		}
		return true;
	};
	for (const auto& [root, caller] : roots)
		if (!calls_match(root, caller)) return r;
	return r.with_value(true);
}

template <NodeType node>
result<bool> validate_rr_call_types(const rr<node>& defs) {
	std::vector<std::pair<tref, const rewriter::rule*>> roots;
	if (defs.main) roots.emplace_back(defs.main->get(), nullptr);
	for (const auto& rel : defs.rec_relations)
		roots.emplace_back(rel.second->get(), &rel);
	return validate_rr_call_types_in<node>(defs.rec_relations, roots);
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

// The first definition under @p root whose head has an argument that is not
// a parameter (definition_head_non_parameter), as its head and that
// argument, or nullptrs when there is none.
template <NodeType node>
std::pair<tref, tref> definition_with_non_parameter_head(tref root) {
	using tau = tree<node>;
	if (!root) return { nullptr, nullptr };
	for (tref d : tau::get(root).select_all(is<node, tau::rec_relation>)) {
		tref head = tau::get(d).first();
		if (tref arg = definition_head_non_parameter<node>(head))
			return { head, arg };
	}
	return { nullptr, nullptr };
}

// Checks the definition @p head := @p body before it is registered beside
// the rules @p registered, as the api and the REPL register one: its head
// against the other cases of its recurrence family
// (validate_rr_case_types), and the calls in its body against their
// definitions, this one included (validate_rr_call_types_in). The typed
// parse checks a call to a function of the same offset arity only; this
// checks an offset-free (fixed-point) call to an indexed family and a call
// to a predicate too. A registered rule of the same head is left out, as
// definitions::add replaces it. Only the new definition is checked: a
// disagreement among the registered rules alone, or a registered rule that
// calls the new one with other types, is reported when the rules are used
// (get_nso_rr), as before. Returns true, or the type_error of the check
// that failed.
template <NodeType node>
result<bool> validate_new_definition(const rewriter::rules& registered,
	tref head, tref body, bool specialize_parameters = false)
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
	const tref key = untyped_definition_head<node>(head);
	// Only a registered head of the hash of the new one can be of its
	// head: the others are kept without being untyped and compared.
	const size_t hash = definition_head_hash<node>(head);
	rewriter::rules rules;
	for (const auto& rule : registered)
		if (definition_head_hash<node>(rule.first->get()) != hash
			|| !same_definition_head<node>(
				untyped_definition_head<node>(
					rule.first->get()), key))
						rules.push_back(rule);
	const rewriter::rule rule{ tau::geth(head), tau::geth(body) };
	if (tref ref = unwrap_to_ref<node>(head); ref) {
		const rr_sig sig = get_rr_sig<node>(ref);
		rr<node> family(rewriter::rules{}, (htref) nullptr);
		for (const auto& other : rules)
			if (tref h = unwrap_to_ref<node>(other.first->get());
				h && get_rr_sig<node>(h) == sig)
					family.rec_relations.push_back(other);
		// cases already registered that disagree among themselves
		// are theirs to report, when they are used
		if (validate_rr_case_types<node>(family).has_value()) {
			family.rec_relations.push_back(rule);
			TAU_TRY(bool case_ok,
				validate_rr_case_types<node>(family));
			(void)case_ok;
		}
	}
	rules.push_back(rule);
	subtree_set<node> deferred;
	if (specialize_parameters) {
		using tt = typename tau::traverser;
		if (tref h = unwrap_to_ref<node>(head))
			for (tref a : (tt(h) | tau::ref_args || tau::ref_arg).values()) {
				const auto& arg = tau::get(a);
				if (arg.has_child() && arg[0].child_is(tau::variable)
					&& arg[0][0].child_is(tau::var_name)
					&& !get_effective_ba_type<node>(arg[0].first()))
					deferred.insert(arg[0].first());
			}
	}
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
		{ { body, &rule } }, deferred.empty() ? nullptr : &deferred));
	(void)call_ok;
	return r.with_value(true);
}

// Besides the failures documented at the declaration, fails when the cases
// of a recurrence family, or a call and its definition, disagree on their
// argument types (validate_rr_case_types, validate_rr_call_types).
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
	if (t.is(tau::bf) || t.is(tau::ref))
		return r.with_value(rr<node>{ {}, tau::geth(ref) });
	if (t.is(tau::rec_relation)) {
		auto rec_only = rr<node>(get_rec_relations<node>(ctx, ref),
			(htref) nullptr);
		TAU_TRY(bool case_ok, validate_rr_case_types<node>(rec_only));
		(void)case_ok;
		TAU_TRY(bool call_ok, validate_rr_call_types<node>(rec_only));
		(void)call_ok;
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
	auto check_resolved_io_vars = [&r](htref form) -> tref {
		for (tref io_var : tau::get(form).select_all(is<node, tau::io_var>)) {
			if (tau::get(io_var).data() == 0) {
				r.error(code::invalid_argument,
					"the I/O variable is not defined",
					{{label::name, get_var_name<node>(io_var)}});
				return io_var;
			}
		}
		return nullptr;
	};
	if (tref undefined = check_resolved_io_vars(nso_rr.main); undefined)
		return r;
	for (const auto& rec_relation : nso_rr.rec_relations)
		if (tref undefined = check_resolved_io_vars(rec_relation.second);
			undefined)
			return r;
	TAU_TRY(bool case_ok, validate_rr_case_types<node>(nso_rr));
	(void)case_ok;
	TAU_TRY(bool call_ok, validate_rr_call_types<node>(nso_rr));
	(void)call_ok;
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

/** @internal @copydoc get_leaves(tref, typename node::type, trefs&) @endinternal */
template <NodeType node>
void get_leaves(tref n, typename node::type branch, trefs& leaves,
	trefs* inner)
{
	using tau = tree<node>;
	if (!n) return;

	// Explicit-stack pre-order walk along the and/or spine: a DNF's
	// or-spine is a left-deep binary chain, so a recursive flatten would
	// need one frame per clause and overflow the stack on large inputs
	// (GitHub #90), and memoising the leaf list at every spine node would
	// be quadratic in the clause count. Leaves are appended left to right with multiplicity preserved (a
	// shared or duplicated subtree is spliced in once per occurrence), so
	// no memo is needed: the work is linear in the output size.
	std::vector<tref> stack{n};
	while (!stack.empty()) {
		const tref m = stack.back();
		stack.pop_back();
		const auto& t = tau::get(m);
		if (t.is(branch) || t.child_is(branch)) {
			// The inner spine nodes, for a caller that must recognise
			// them later (the path sweep marks them handled).
			if (inner && m != n) inner->push_back(m);
			// Reversed where they land, so the leftmost child is
			// popped first.
			const size_t pushed_from = stack.size();
			for (tref c : t.children()) stack.push_back(c);
			std::reverse(stack.begin()
				+ static_cast<std::ptrdiff_t>(pushed_from), stack.end());
		} else leaves.push_back(m);
	}
}

/** @internal @copydoc get_leaves(tref, typename node::type) @endinternal */
template <NodeType node>
trefs get_leaves(tref n, typename node::type branch) {
	trefs leaves;
	get_leaves<node>(n, branch, leaves);
	return leaves;
}

// The nodes a formula path is read through; the walk stops at any other
// node. A disjunction is a fork of the paths only when it is reached through
// conjunctions and disjunctions: a disjunct below a negation is no
// alternative of the formula (!(X || Y) is not !X || !Y), and the same holds
// below an implication, an equivalence, an exclusive or and a conditional. A
// quantifier and a temporal operator keep their body whole too. Such a
// subformula is one conjunct of every path that reaches it, so the
// disjunction of the paths is equivalent to the formula whatever its shape.
template <NodeType node>
bool is_formula_path_node(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or);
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

// The nodes a term path is read through; the walk stops at any other node.
template <NodeType node>
bool is_term_path_node(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return t.is(tau::bf) || t.is(tau::bf_and) || t.is(tau::bf_or);
}

// The path the current decisions select: every or-fork (bf_or for a term,
// wff_or outside quantifiers for a formula) is replaced by the branch its
// decision names; a fork met for the first time is pushed as "left".
// nullptr past the end.
template<NodeType node>
tref expression_paths<node>::iterator::operator*() {
	if (!_expr) return nullptr;
	size_t idx = 0;
	const bool term = tau::get(_expr).is_term();
	auto f = [&idx, &term, this](tref n) {
		bool check = true;
		// In order to catch chained bf_or we need to loop
		while (check) {
			if (term) {
				if (!tau::get(n).is(tau::bf)) return n;
				n = apply_xor_def<node>(
					push_negation_one_in<node, false, true>(n));
				check = tau::get(n).child_is(tau::bf_or);
			} else {
				if (!tau::get(n).is(tau::wff)) return n;
				check = tau::get(n)[0].is(tau::wff_or);
			}
			if (check) {
				if (idx == decisions.size()) {
					// Encounter fork for the first time
					// Go left with save
					decisions.push_back(true);
					++idx;
					n = tau::get(n)[0].first();
				} else if (decisions[idx++]) {
					// Go left
					n = tau::get(n)[0].first();
				} else {
					// Go right
					n = tau::get(n)[0].second();
				}
			}
		}
		return n;
	};
	// a formula forks below conjunctions and disjunctions only
	auto visit = [](tref n) { return is_formula_path_node<node>(n); };
	tref res = nullptr;
	if (term) res = pre_order<node>(_expr).apply(f,
		is_term_path_node<node>, identity);
	else res = pre_order<node>(_expr).apply(f, visit, identity);
	// Remove dangling decisions
	while (idx < decisions.size()) decisions.pop_back();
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
	// std::cout << "Apply f on " << tau::get(path) << " yields " << tau::get(res) << "\n";
	// If no change occurs
	if (tau::subtree_equals(res, path)) return nullptr;
	const bool term = tau::get(_expr).is_term();
	// Now decisions holds the number of current wff_or occurrences on path
	if (decisions.empty()) {
		// Empty decisions means there is just a single path
		_prev_expr = _expr;
		_expr = (term ? tau::_0(find_ba_type<node>(_expr)) : tau::_F());
		return res;
	}
	size_t idx = 0;
	bool removed = false;
	subtree_unordered_set<node> excluded;
	auto remove = [&](tref n) {
		if (removed) return n;
		bool check;
		if (term) {
			if (!tau::get(n).is(tau::bf)) return n;
			// The same step as operator*, so both meet the same forks
			n = apply_xor_def<node>(
				push_negation_one_in<node, false, true>(n));
			check = tau::get(n).child_is(tau::bf_or);
		} else {
			if (!tau::get(n).is(tau::wff)) return n;
			check = tau::get(n)[0].is(tau::wff_or);
		}
		if (check) {
			DBG(assert(idx < decisions.size());)
			if (idx == decisions.size() - 1) {
				// In order to delete the current path
				// we simply exclude it
				removed = true;
				if (decisions.back()) {
					keep_path = true;
					return tau::get(n)[0].second();
				}
				else return tau::get(n)[0].first();
			}
			else if (decisions[idx++]) {
				// Go left
				excluded.insert(tau::get(n)[0].second());
			} else {
				// Go right
				excluded.insert(tau::get(n)[0].first());
			}
		}
		return n;
	};
	auto visit = [&excluded, &term](tref n) {
		// the same nodes as operator*, so both meet the same forks
		if (!term && !is_formula_path_node<node>(n)) return false;
		if (excluded.contains(n)) return false;
		else if (!term) return is_formula<node>(n);
		else return is_term_path_node<node>(n);
	};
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
	if (tau::subtree_equals(_expr, other._expr)) {
		if (decisions.size() <= other.decisions.size()) {
			for (size_t i = 0; i < decisions.size(); ++i)
				if (decisions[i] != other.decisions[i])
					return false;
			for (size_t i = decisions.size();
			     i < other.decisions.size(); ++i)
				if (!other.decisions[i]) return false;
			return true;
		} else {
			for (size_t i = 0; i < other.decisions.size(); ++i)
				if (decisions[i] != other.decisions[i])
					return false;
			for (size_t i = other.decisions.size();
			     i < decisions.size(); ++i)
				if (!decisions[i]) return false;
			return true;
		}
	} else return false;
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
	iterator it = iterator(_expr);
	trefs changes;
	tref res = nullptr;
	while (it != end()) {
		if (tref c = it.apply(path_transform)) {
			changes.push_back(c);
		}
		res = it.get_expr();
		++it;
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
	auto build_or = [*this](tref l, tref r) {
		if (tau::get(_expr).is_term())
			return tau::build_bf_or(l, r);
		else return tau::build_wff_or(l, r);
	};
	iterator it = iterator(_expr);
	tref change = tau::get(_expr).is_term() ? tau::_0(
		find_ba_type<node>(_expr)) : tau::_F();
	tref res = nullptr;
	while (callback(res) && it != end()) {
		if (tref c = it.apply(path_transform))
			change = build_or(change, c);
		res = build_or(it.get_expr(), change);
		++it;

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
	auto build_or = [*this](tref l, tref r) {
		if (tau::get(_expr).is_term())
			return tau::build_bf_or(l, r);
		else return tau::build_wff_or(l, r);
	};
	iterator it = iterator(_expr);
	tref res = nullptr;
	while (it != end()) {
		if (tref c = it.apply(path_transform)) {
			res = build_or(it.get_expr(), c);
			if (callback(res)) break;
			else it.undo_apply();
			res = it.get_expr();
		}
		++it;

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
	using tt = tau::traverser;
	auto v = tt(var);
	if (v.is(tau::ba_constant) || v.is(tau::var_name)) return var;
	
	// Unwrap layers (bf -> variable -> io_var/uconst_name -> var_name)
	// trying each combination until we find var_name or uconst_name
	constexpr std::array wrappers = {tau::bf, tau::variable, tau::io_var};
	constexpr std::array terminals = {tau::var_name, tau::uconst_name};
	
	// Try direct terminal access
	for (auto term : terminals) {
		if (auto vn = v | term; vn) return vn.value();
	}
	
	// Try unwrapping one layer at a time, checking terminals at each level
	auto current = v;
	for (auto wrapper : wrappers) {
		if (auto next = current | wrapper; next) {
			current = tt(next.value());
			for (auto term : terminals) {
				if (auto vn = current | term; vn) return vn.value();
			}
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
	if (!vn) return 0;
	// The name id is a pool index, handed back as the caller's size_t.
	const uint64_t sid = tree<node>::get(vn).data();
	return static_cast<size_t>(sid);
}

// -----------------------------------------------------------------------------
// Helpers for variables having io_var as child

// Accept either the `variable` node wrapping `io_var` (the documented
// contract below) or a bare `io_var` node directly -- mirroring is_io_var's
// own dual acceptance (tau_tree_queries.tmpl.h). Callers such as
// interpreter::prune_memory/step key their memory map by whatever shape a
// variable happens to have where it was captured (some already unwrapped
// to the bare `variable(io_var(...))` node, others still `bf`-wrapped) and
// use tau::trim() to peel one wrapper level before querying these helpers;
// that peels a `bf` wrapper down to `variable(io_var(...))` correctly, but
// over-strips an already-unwrapped `variable(io_var(...))` down to a bare
// `io_var(...)`. Normalizing here keeps both trimmed forms working.
template <NodeType node>
static tref io_var_node(tref v) {
	using tau = tree<node>;
	return tau::get(v).is(tau::io_var) ? v : tau::get(v).child(0);
}

// The io variable `v` with `at` as the child of its offset. It keeps its
// direction, resolved or not: a spec is shifted while it is parsed, before
// resolve_io_vars stamps directions, and built as an output there, a delayed
// input was an output of the spec as written, to which `run` gave a stream of
// its own and a value at every step (interpreter::keep_written_outputs). It
// keeps the type written on it too, a child of its own until the types are
// inferred: the body of a constant is shifted before that.
template <NodeType node>
static tref io_var_read_at(tref v, tref at) {
	using tau = tree<node>;
	const auto& io = tau::get(io_var_node<node>(v));
	trefs ch = tau::get(v).get_children();
	ch[0] = tau::get(io.value, get_var_name_node<node>(v),
		tau::get(tau::offset, at));
	return tau::get(tau::get(v).value, ch);
}

/** @internal @copydoc is_io_initial @endinternal */
template <NodeType node>
bool is_io_initial(tref io_var) {
	return tree<node>::get(io_var_node<node>(io_var))[1][0].is_integer();
}

/** @internal @copydoc is_io_shift @endinternal */
template <NodeType node>
bool is_io_shift(tref io_var) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(io_var))[1][0].is(tau::shift);
}

/** @internal @copydoc get_io_time_point @endinternal */
template <NodeType node>
int_t get_io_time_point(tref io_var) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(io_var))[1][0].get_integer();
}

/** @internal @copydoc get_payload_int @endinternal */
template <NodeType node>
int_t get_payload_int(const tree<node>& n) {
	const uint64_t payload = n.data();
	DBG(assert(payload <= static_cast<uint64_t>(
		std::numeric_limits<int_t>::max()));)
	return static_cast<int_t>(payload);
}

/** @internal @copydoc get_io_shift @endinternal */
template <NodeType node>
int_t get_io_shift(tref io_var) {
	return get_payload_int<node>(
		tree<node>::get(io_var_node<node>(io_var))[1][0][1]);
}

/** @internal @copydoc get_io_var_shift @endinternal */
template <NodeType node>
int_t get_io_var_shift(tref io_var) {
	// If there is a shift
	if (is_io_shift<node>(io_var)) return get_io_shift<node>(io_var);
	return 0;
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

// Whether the io variable @p io_var is read weakly, `x[t+k*]`, `x[t-k*]` or
// `x[k*]`: a comparison reading it holds where the read falls outside the
// trace. A plain read is strong: the comparison is false there.
template <NodeType node>
static bool is_weak_read(tref io_var) {
	using tau = tree<node>;
	const auto& off = tau::get(io_var_node<node>(io_var))[1];
	return off.children_size() > 1 && off[1].is(tau::weak_mark);
}

// Whether a read in @p fm is weak (is_weak_read).
template <NodeType node>
static bool has_weak_read(tref fm) {
	return tree<node>::get(fm).find_top(is<node, tree<node>::weak_mark>)
		!= nullptr;
}

// @p fm without the weak marks of its reads.
template <NodeType node>
static tref strip_weak_marks(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	subtree_map<node, tref> m;
	for (tref o : tau::get(fm).select_all(is<node, tau::offset>)) {
		const auto& t = tau::get(o);
		if (t.children_size() > 1 && t[1].is(tau::weak_mark))
			m[o] = tau::get(tau::offset, t.child(0));
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

/** @internal @copydoc get_max_shift @endinternal */
template <NodeType node>
int_t get_max_shift(const trefs& io_vars, bool ignore_temps) {
	int_t max_shift = 0;
	for (tref v : io_vars) {
		if (ignore_temps && get_var_name<node>(v)[0] == '_')
			continue;
		max_shift = std::max(max_shift, get_io_var_shift<node>(v));
	}
	return max_shift;
}

/** @internal @copydoc get_deepest_lookback @endinternal */
template <NodeType node>
int_t get_deepest_lookback(tref fm) {
	using tau = tree<node>;
	return get_max_shift<node>(
		tau::get(fm).select_top(is_child<node, tau::io_var>));
}

/** @internal @copydoc get_max_initial @endinternal */
template <NodeType node>
int_t get_max_initial(const trefs& io_vars) {
	int_t max_init = -1;
	for (tref v : io_vars) {
		if (is_io_initial<node>(v)) {
			int_t init = get_io_time_point<node>(v);
			max_init = std::max(max_init, init);
		}
	}
	return max_init;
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
	auto merged = [less](const trefs& a, const trefs& b) {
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
		const trefs& b = *parts[big];
		trefs out;
		out.reserve(static_cast<size_t>(loose.end() - first) + b.size());
		std::set_union(first, loose.end(), b.begin(), b.end(),
			std::back_inserter(out), less);
		return out;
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
	const size_t n = fms.size();
	// Union-find over formula indices, keyed through the variables.
	std::vector<size_t> parent(n);
	for (size_t i = 0; i < n; ++i) parent[i] = i;
	auto find = [&](size_t i) {
		while (parent[i] != i) i = parent[i] = parent[parent[i]];
		return i;
	};
	auto unite = [&](size_t a, size_t b) {
		a = find(a), b = find(b);
		if (a != b) parent[std::max(a, b)] = std::min(a, b);
	};
	// Membership by content, not a binary search: callers hand in e.g. a
	// quantifier block in binder order, which is not sorted.
	const subtree_unordered_set<node> links(vars.begin(), vars.end());
	subtree_unordered_map<node, size_t> first_owner;
	for (size_t i = 0; i < n; ++i)
		for (tref v : get_free_vars<node>(fms[i])) {
			if (!links.contains(v)) continue;
			auto [it, fresh] = first_owner.emplace(v, i);
			if (!fresh) unite(it->second, i);
		}
	std::vector<trefs> groups;
	std::vector<size_t> group_of(n, std::numeric_limits<size_t>::max());
	for (size_t i = 0; i < n; ++i) {
		const size_t r = find(i);
		if (group_of[r] == std::numeric_limits<size_t>::max()) {
			group_of[r] = groups.size();
			groups.emplace_back();
		}
		groups[group_of[r]].push_back(fms[i]);
	}
	return groups;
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
		if (is_quantifier<node>(n) || is_functional_quantifier<node>(n)) {
			scoped.insert(tau::trim(n));
		}
		return true;
	};
	auto up = [&scoped](tref n) {
		// If quantifier is encountered, remove quantified variable from scoped
		if (is_quantifier<node>(n) || is_functional_quantifier<node>(n)) {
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
	const auto& t = tau::get(fm);
	tref io_vars = t.find_top(is<node, tau::io_var>);
	if (io_vars == nullptr)
		return t.find_top(is<node, tau::constraint>) != nullptr;
	// any input/output stream is a temporal variable, also constant positions
	else return true;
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
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!spec) return {};
	std::vector<std::pair<tref, tref>> all;
	tref main = spec;
	if (tau::get(main).is(tau::start) && tau::get(main).child_is(tau::spec))
		main = tau::get(main).first();
	if (tau::get(main).is(tau::spec)) {
		for (tref d : tau::get(main).select_top(
			is<node, tau::rec_relation>))
				all.emplace_back(tt(d) | tt::first | tt::ref,
					tt(d) | tt::second | tt::ref);
		main = tt(main) | tau::main | tt::first | tt::ref;
	}
	all.insert(all.end(), defs.begin(), defs.end());
	// A call reaches the definitions of its signature (symbol, number of
	// offsets, number of arguments), as call resolution matches them: an
	// overload of another arity is not called. An offset-free call is the
	// fixpoint call of an indexed family: it reaches the definitions of
	// every offset arity (defines_call).
	auto calls = [](tref f, std::set<rr_sig>& out) {
		auto visit = [&out](tref n) {
			if (tau::get(n).is(tau::ref))
				out.insert(get_rr_sig<node>(n));
			return true;
		};
		if (f) pre_order<node>(f).visit_unique(visit);
	};
	std::vector<std::string> names = free_variable_names<node>(main);
	std::set<rr_sig> called;
	calls(main, called);
	std::vector<bool> done(all.size(), false);
	for (bool more = true; more; ) {
		more = false;
		for (size_t i = 0; i < all.size(); ++i) {
			auto [head, body] = all[i];
			if (done[i] || !head) continue;
			const rr_sig h = get_rr_sig<node>(head);
			if (!std::ranges::any_of(called, [&h](const rr_sig& c) {
				return defines_call(h, c); })) continue;
			done[i] = more = true;
			// the head's variables are its parameters and indices. A
			// member `x.a` of a flattened tuple parameter is the
			// parameter x, by which free_variable_names names a member
			// read in the body.
			std::set<std::string> params;
			auto visit = [&params](tref n) {
				if (!tau::get(n).is(tau::variable)) return true;
				const std::string name = get_var_name<node>(n);
				params.insert(name);
				params.insert(name.substr(0, name.find('.')));
				return false;
			};
			if (head) pre_order<node>(head).visit_unique(visit);
			for (auto& n : free_variable_names<node>(body))
				if (!params.contains(n)) names.push_back(std::move(n));
			calls(body, called);
		}
	}
	std::sort(names.begin(), names.end());
	names.erase(std::unique(names.begin(), names.end()), names.end());
	return names;
}

/** @internal @copydoc own_definition_heads @endinternal */
template <NodeType node>
std::vector<rr_sig> own_definition_heads(tref fm) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	std::vector<rr_sig> own;
	if (!fm || !tau::get(fm).is(tau::spec)) return own;
	for (tref d : tt(fm) | tau::definitions || tt::children || tt::refs)
		if (tau::get(d).is(tau::rec_relation))
			if (tref h = unwrap_to_ref<node>(tau::get(d).first()))
				own.push_back(get_rr_sig<node>(h));
	return own;
}

/** @internal @copydoc registered_definitions_called @endinternal */
template <NodeType node>
rewriter::rules registered_definitions_called(tref fm,
	const rewriter::rules& registered)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (!fm || registered.empty()
		|| !tau::get(fm).find_top(is<node, tau::ref>)) return {};
	const bool spec = tau::get(fm).is(tau::spec);
	tref main = spec ? (tt(fm) | tau::main | tau::wff | tt::ref) : fm;
	if (!main || !(tau::get(main).is(tau::wff)
		|| tau::get(main).is(tau::bf))) return {};
	const std::vector<rr_sig> own = own_definition_heads<node>(fm);
	std::vector<bool> joined(registered.size(), false);
	std::set<rr_sig> seen;
	trefs todo{ fm };
	while (!todo.empty()) {
		tref n = todo.back();
		todo.pop_back();
		for (tref call : tau::get(n).select_all(is<node, tau::ref>)) {
			const rr_sig sig = get_rr_sig<node>(call);
			if (!seen.insert(sig).second || std::ranges::any_of(own,
				[&](const rr_sig& h) { return defines_call(h, sig); }))
					continue;
			for (size_t i = 0; i < registered.size(); ++i) {
				tref h = unwrap_to_ref<node>(registered[i].first->get());
				if (joined[i] || !h
					|| !defines_call(get_rr_sig<node>(h), sig)) continue;
				joined[i] = true;
				todo.push_back(registered[i].second->get());
			}
		}
	}
	rewriter::rules called;
	for (size_t i = 0; i < registered.size(); ++i)
		if (joined[i]) called.push_back(registered[i]);
	return called;
}

// Whether the formula @p n calls a definition, whose body is not here to be read.
// An application `f(x)` of a quantified function is no such call.
template <NodeType node>
static bool calls_definition(tref n) {
	return tree<node>::get(n).find_top([](tref x) {
		return tree<node>::get(x).is(tree<node>::ref)
			&& !second_order::is_application<node>(x); }) != nullptr;
}

// Returns true, with a warning naming the constant, at the first converted
// Tau-formula constant that is not closed; constants not converted yet
// (BA constant id 0) are skipped. Fails when is_closed fails.
template <NodeType node>
result<bool> has_open_tau_fm_in_constant(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<bool> r;
	trefs consts = tau::get(fm).select_top(is_child<node, tau::ba_constant>);
	for (tref c : consts) {
		tref ba_const = tt(c) | tau::ba_constant | tt::ref;
		// Skip a ba_constant not converted to a constant yet; aborting
		// the whole scan here would let an open tau constant hide
		// behind an earlier unparsed one.
		if (tau::get(ba_const).get_ba_constant_id() == 0) continue;
		TAU_TRY(auto is_closed_val,
			node::ba::is_closed(tt(ba_const) | tt::ba_constant));
		if (!is_closed_val) {
			// The scan still returns true here, so the message travels
			// as a warning -- an error would discard that value. The
			// constant is a specification: its free variables are named.
			tref inner = node::ba::unpack_tau_ba(
				tt(ba_const) | tt::ba_constant);
			const auto names = free_variable_names<node>(inner);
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

// Always false: full LTL is supported, so every temporal quantifier may
// nest freely inside any other (G(F p), F(G p), G((F p) && q), etc.).
template<NodeType node>
bool invalid_nesting_of_temp_quants(tref /*fm*/) {
	return false;
}

namespace quantifiers_over_time_detail {

// Whether the binder node @p n (the child of a wff or a bf) binds @p var.
template <NodeType node>
bool binds(tref n, tref var) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return (t.is(tau::wff_all) || t.is(tau::wff_ex)
		|| t.is(tau::bf_fall) || t.is(tau::bf_fex))
		&& tau::subtree_equals(t.first(), var);
}

// Whether @p var occurs free in @p n: outside every binder of @p var.
template <NodeType node>
bool occurs_free(tref var, tref n) {
	using tau = tree<node>;
	std::unordered_set<tref> seen;
	std::vector<tref> todo{ n };
	while (!todo.empty()) {
		const tref m = todo.back();
		todo.pop_back();
		if (!m || !seen.insert(m).second) continue;
		if (tau::subtree_equals(m, var)) return true;
		const tau& t = tau::get(m);
		if (t.is_ba_constant() || binds<node>(m, var)) continue;
		for (tref c : t.children()) todo.push_back(c);
	}
	return false;
}

// The negation of @p fm. That of a temporal operator is its dual over the negated
// operands, on every trace, a finite one too: `!F a` is `G !a`, and `!(a U b)` is
// `!a R !b`. So a rule that looks for an operator finds it under a negation.
// `once a` is parsed as `T since a` and `historically a` as `!(T since !a)`, whose
// negation here is `F trigger a` whether a hook folds `!T` or not.
template <NodeType node>
tref negation_of(tref fm) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	if (!t.has_child() || !is_child_temporal_quantifier<node>(fm))
		return tau::build_wff_neg(fm);
	auto no = [](tref n) {
		const tau& x = tau::get(n);
		return x.equals_T() ? tau::_F() : x.equals_F() ? tau::_T()
			: tau::build_wff_neg(n); };
	const auto& op = t[0];
	const tref a = no(op.first());
	if (op.is(tau::wff_always)) return tau::build_wff_sometimes(a);
	if (op.is(tau::wff_sometimes)) return tau::build_wff_always(a);
	const tref b = no(op.second());
	if (op.is(tau::wff_until)) return tau::build_wff_release(a, b);
	if (op.is(tau::wff_release)) return tau::build_wff_until(a, b);
	if (op.is(tau::wff_weak_until))
		return tau::build_wff_until(b, tau::build_wff_and(a, b));
	return op.is(tau::wff_since) ? tau::build_wff_trigger(a, b)
		: tau::build_wff_since(a, b);
}

// The operands of the chain of @p connective (wff_and or wff_or) that
// @p fm, or with @p no its negation, heads, in order: parentheses dropped, an
// implication read as the disjunction it is, and a negation moved to the
// operands and into a temporal operator that is one (negation_of).
template <NodeType node>
void chain_operands(tref fm, size_t connective, trefs& out, bool no = false) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	const bool any = (connective == tau::wff_or) != no;
	auto operand = [&](size_t i, bool negated) {
		chain_operands<node>(t[0].child(i), connective, out, negated); };
	if (t.child_is(tau::wff_parenthesis)) return operand(0, no);
	if (t.child_is(tau::wff_neg)) return operand(0, !no);
	if (any && t.child_is(tau::wff_imply)) {
		operand(0, !no);
		return operand(1, no);
	}
	if (any && t.child_is(tau::wff_rimply)) {
		operand(0, no);
		return operand(1, !no);
	}
	if (!t.child_is(any ? tau::wff_or : tau::wff_and)) {
		out.push_back(no ? negation_of<node>(fm) : fm);
		return;
	}
	for (size_t i = 0; i < t[0].children_size(); ++i) operand(i, no);
}

// Whether the quantifier node @p q (wff_all or wff_ex) binds a variable
// and its scope holds an LTL operator (is_quantifier_over_time).
template <NodeType node>
bool over_time(tref q) {
	using tau = tree<node>;
	const tau& t = tau::get(q);
	if (!t.is(tau::wff_all) && !t.is(tau::wff_ex)) return false;
	// a capture binder belongs to a rewrite pattern, not to a formula
	if (!tau::get(t.first()).is(tau::variable)) return false;
	const tau& scope = tau::get(t.second());
	return scope.find_top(is_temporal_quantifier<node>) != nullptr;
}

// over_time, and the type of the variable has finitely many values that
// its algebra lists (is_finite_quantifier_over_time).
template <NodeType node>
bool finite_over_time(tref q) {
	using tau = tree<node>;
	if (!over_time<node>(q)) return false;
	const size_t type = tau::get(tau::get(q).first()).get_ba_type();
	return type && pack_first_value<node>(type) != nullptr;
}

// @p scope with @p value in place of each free occurrence of @p var.
template <NodeType node>
tref put_value(tref scope, tref var, tref value) {
	using tau = tree<node>;
	std::unordered_map<tref, tref> memo;
	std::function<tref(tref)> put = [&](tref n) -> tref {
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		tref out = n;
		if (tau::subtree_equals(n, var)) out = value;
		else if (!tau::get(n).is_ba_constant()
			&& !binds<node>(n, var) && tau::get(n).has_child())
		{
			const trefs ch = tau::get(n).get_children();
			trefs put_ch;
			bool changed = false;
			for (tref c : ch) {
				put_ch.push_back(put(c));
				changed |= put_ch.back() != c;
			}
			if (changed) out = tau::get(tau::get(n).value, put_ch);
		}
		memo.emplace(n, out);
		return out;
	};
	return put(scope);
}

// Whether the term @p n can have another value at another step: it reads a
// stream at a relative step, or calls a definition, which can.
template <NodeType node>
bool changes_in_time(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref v) {
		return tau::get(v).is(tau::ref)
			|| (is_child<node, tau::io_var>(v) && !is_io_initial<node>(v));
	}) != nullptr;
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

// Whether @p n reads its variables at a step that is not the current one, or
// may: a temporal operator, or a predicate call, whose body may hold one.
template <NodeType node>
bool leaves_the_step(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return may_read_other_steps<node>(n) || t.is(tau::wff_once)
		|| t.is(tau::wff_historically);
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
	const auto type = get_ba_type_name<node>(tau::get(var).get_ba_type());
	const bool wraps = type.has_value() && !arith_overflow_off
		&& !pack_widening_active<node>()
		&& (type.value().starts_with("bv[")
			|| type.value().starts_with("int["));
	for (const bool left : { true, false }) {
		tref side = t[0].child(left ? 0 : 1), s = t[0].child(left ? 1 : 0);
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

// How far ahead of the current step the read @p x of a stream at a relative
// step is, negative for a step back.
template <NodeType node>
int_t steps_ahead(tref x) {
	using tau = tree<node>;
	const auto& at = tau::get(io_var_node<node>(x))[1][0];
	return at.is(tau::fwd_shift) ? static_cast<int_t>(at[1].get_num())
		: -get_io_var_shift<node>(x);
}

// Whether the term @p s reads, starred with @p weak and plainly without, a step that
// can be missing: one before the first, or over finite traces after the last. A call
// can read any step plainly.
template <NodeType node>
bool can_miss_a_step(tref s, bool weak) {
	using tau = tree<node>;
	const bool finite = ltl_finite_reading();
	return tau::get(s).find_top([finite, weak](tref v) {
		if (tau::get(v).is(tau::ref)) return !weak;
		if (!is_child<node, tau::io_var>(v) || is_weak_read<node>(v) != weak)
			return false;
		const int_t at = is_io_initial<node>(v)
			? get_io_time_point<node>(v) : steps_ahead<node>(v);
		return at < 0 || (finite && at > 0);
	}) != nullptr;
}

// The scope of `historically`, with @p some of `once`, when @p fm is one, as
// `F trigger a` or `T since a` (negation_of). nullptr otherwise.
template <NodeType node>
tref past_scope(tref fm, bool some) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	if (!t.child_is(some ? tau::wff_since : tau::wff_trigger)) return nullptr;
	const tau& start = tau::get(t[0].first());
	return (some ? start.equals_T() : start.equals_F())
		? t[0].second() : nullptr;
}

// The term @p v, whose relative reads are all at the current step, one step
// earlier. They are weak there: at the first step no comparison with the result
// is false for want of a step before.
template <NodeType node>
tref one_step_earlier(tref v) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref x : tau::get(v).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(x)) continue;
		const auto& io = tau::get(io_var_node<node>(x));
		const auto& at = io[1][0];
		const tref t = at.is(tau::shift) || at.is(tau::fwd_shift)
			? at.first() : at.get();
		trefs ch = tau::get(x).get_children();
		ch[0] = tau::get(io.value, get_var_name_node<node>(x),
			tau::get(tau::offset, trefs{ tau::get(tau::shift, t,
				tau::get_num(size_t{ 1 })), tau::get(tau::weak_mark) }));
		m[x] = tau::get(tau::get(x).value, ch);
	}
	return rewriter::replace<node>(v, m);
}

// The term @p v one step later. Its latest relative read, at the current step
// or ahead of it, is weak there: over finite traces no comparison with the
// result is false for want of a next step.
template <NodeType node>
tref one_step_later(tref v) {
	using tau = tree<node>;
	int_t latest = 0;
	for (tref x : tau::get(v).select_top(is_child<node, tau::io_var>))
		if (!is_io_initial<node>(x))
			latest = std::max(latest, steps_ahead<node>(x));
	subtree_map<node, tref> m;
	for (tref x : tau::get(v).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(x)) continue;
		const auto& io = tau::get(io_var_node<node>(x));
		const auto& at = io[1][0];
		const int_t ahead = steps_ahead<node>(x);
		const tref t = at.is(tau::shift) || at.is(tau::fwd_shift)
			? at.first() : at.get();
		trefs offset{ ahead >= 0
			? tau::get(tau::fwd_shift, t,
				tau::get_num(static_cast<size_t>(ahead + 1)))
			: ahead == -1 ? t : tau::get(tau::shift, t,
				tau::get_num(static_cast<size_t>(-ahead - 1))) };
		// a starred read that still lies before the current step keeps its star
		if (ahead == latest || (ahead < -1 && is_weak_read<node>(x)))
			offset.push_back(tau::get(tau::weak_mark));
		trefs ch = tau::get(x).get_children();
		ch[0] = tau::get(io.value, get_var_name_node<node>(x),
			tau::get(tau::offset, offset));
		m[x] = tau::get(tau::get(x).value, ch);
	}
	return rewriter::replace<node>(v, m);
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

// What @p scope says of the value @p var in `G scope`, and with @p some in
// `F scope`: the v of an operand `var = v` of the conjunction @p scope (of an
// operand `var != v` of the disjunction), and @p rest, the other operands.
// `G (x = v && rest)` says that x is v now and that v keeps this value, so the
// value is read off the current step anywhere in it. The v is one that
// one_step_later takes, and the rest reads x at no earlier step and in no
// predicate call, or it does not change in time, as every one must without
// @p keep. A v that reads ahead is taken over infinite traces: `ex x G (o1[t+1]
// = x)` is `G (o1[t+2] = o1[t+1])`, which is delayed as any rule is, where the
// quantifier would be written out over the values of x. nullptr without one.
template <NodeType node>
tref kept_value(tref scope, tref var, bool some, bool keep, trefs& rest) {
	using tau = tree<node>;
	const trefs ops = operands_at_every_step<node>(scope, some);
	for (const bool constant : { true, false }) for (tref o : ops) {
		const tref v = value_of<node>(o, var, some, scope);
		if (!v || changes_in_time<node>(v) == constant) continue;
		rest.clear();
		for (tref p : ops) if (p != o) rest.push_back(p);
		// where the starred read is missing every value fits, not v
		if (can_miss_a_step<node>(v, true) && std::any_of(rest.begin(),
			rest.end(), [var](tref p) {
				return occurs_free<node>(var, p); })) continue;
		if (constant) return v;
		if (!keep) continue;
		const trefs reads = tau::get(v).select_top(
			is_child<node, tau::io_var>);
		// the latest step v reads
		std::optional<int_t> latest;
		for (tref x : reads) if (!is_io_initial<node>(x))
			latest = std::max(latest.value_or(steps_ahead<node>(x)),
				steps_ahead<node>(x));
		if (!latest || *latest < 0
			|| (*latest > 0 && ltl_finite_routing())
			|| tau::get(v).find_top(is<node, tau::ref>)) continue;
		if (std::none_of(rest.begin(), rest.end(), [&](tref p) {
			return occurs_below<node>(var, p, [](tref n) {
				const tau& t = tau::get(n);
				return t.is(tau::wff_since) || t.is(tau::wff_trigger)
					|| t.is(tau::wff_once)
					|| t.is(tau::wff_historically)
					|| t.is(tau::wff_ref); });
		})) return v;
	}
	return nullptr;
}

// The same of `historically scope`, with @p some of `once scope`: `x = v` at every
// step so far says that x is v now and that v had this value at every step before.
// The value is read off a step so far, so the rest reads x at no later one. The v
// reads the current step alone, where no read is missing, or no step at all.
template <NodeType node>
tref kept_value_so_far(tref scope, tref var, bool some, bool keep, trefs& rest)
{
	using tau = tree<node>;
	trefs ops;
	chain_operands<node>(scope, some ? tau::wff_or : tau::wff_and, ops);
	for (const bool constant : { true, false }) for (tref o : ops) {
		const tref v = value_of<node>(o, var, some, scope);
		if (!v || changes_in_time<node>(v) == constant
			|| (!constant && !keep) || can_miss_a_step<node>(v, true)
			|| can_miss_a_step<node>(v, false)
			|| tau::get(v).find_top([](tref n) {
				return tau::get(n).is(tau::ref)
					|| (is_child<node, tau::io_var>(n)
						&& !is_io_initial<node>(n)
						&& steps_ahead<node>(n) != 0); })) continue;
		rest.clear();
		for (tref p : ops) if (p != o) rest.push_back(p);
		if (constant || std::none_of(rest.begin(), rest.end(), [&](tref p) {
			return occurs_below<node>(var, p, [](tref n) {
				return is_future_temporal_quantifier<node>(n)
					|| tau::get(n).is(tau::wff_ref); });
		})) return v;
	}
	return nullptr;
}

// @p fm for the value @p var has when it is @p s at the current step, without
// the variable: nullptr when it reads the value where no term gives it. For
// one value every connective, and a quantifier of another variable, can be
// taken operand by operand. @p keep as for kept_value.
template <NodeType node>
tref with_value_now(tref fm, tref var, tref s, bool keep) {
	using tau = tree<node>;
	if (!occurs_free<node>(var, fm)) return fm;
	if (!changes_in_time<node>(s) || !occurs_below<node>(var, fm,
		leaves_the_step<node>)) return put_value<node>(fm, var, tau::trim(s));
	const tau& t = tau::get(fm);
	const size_t head = static_cast<size_t>(t[0].value.nt);
	if (head == tau::wff_parenthesis)
		return with_value_now<node>(t[0].first(), var, s, keep);
	if (head == tau::wff_neg) {
		const tref in = with_value_now<node>(t[0].first(), var, s, keep);
		return in ? tau::build_wff_neg(in) : nullptr;
	}
	if (head == tau::wff_equiv || head == tau::wff_xor
		|| head == tau::wff_conditional)
	{
		trefs ops;
		for (tref o : t[0].children()) ops.push_back(o);
		for (tref& o : ops)
			if (!(o = with_value_now<node>(o, var, s, keep))) return nullptr;
		return tau::get(tau::wff, tau::get(
			static_cast<typename node::type>(head), ops));
	}
	if (head == tau::wff_and || head == tau::wff_or
		|| head == tau::wff_imply || head == tau::wff_rimply)
	{
		const size_t c = head == tau::wff_and ? tau::wff_and : tau::wff_or;
		trefs ops;
		chain_operands<node>(fm, c, ops);
		for (tref& o : ops)
			if (!(o = with_value_now<node>(o, var, s, keep))) return nullptr;
		return c == tau::wff_and ? tau::build_wff_and(ops)
			: tau::build_wff_or(ops);
	}
	if (head == tau::wff_all || head == tau::wff_ex) {
		const tref in = with_value_now<node>(t[0].second(), var, s, keep);
		return !in ? nullptr : head == tau::wff_all
			? tau::build_wff_all(t[0].first(), in, false)
			: tau::build_wff_ex(t[0].first(), in, false);
	}
	// `historically` and `once`, over the steps so far
	const bool so_far = head == tau::wff_trigger || head == tau::wff_since;
	const bool some = head == tau::wff_sometimes || head == tau::wff_since;
	const tref scope = so_far ? past_scope<node>(fm, some)
		: some || head == tau::wff_always ? t[0].first() : nullptr;
	if (!scope) return nullptr;
	trefs rest;
	const tref v = so_far
		? kept_value_so_far<node>(scope, var, some, keep, rest)
		: kept_value<node>(scope, var, some, keep, rest);
	if (!v || (can_miss_a_step<node>(v, true) && !tau::subtree_equals(s, v)))
		return nullptr;
	auto compare = [some](tref l, tref r) {
		return some ? tau::build_bf_neq(l, r) : tau::build_bf_eq(l, r); };
	auto join = [some](const trefs& ops) {
		return some ? tau::build_wff_or(ops) : tau::build_wff_and(ops); };
	for (tref& o : rest) o = put_value<node>(o, var, tau::trim(v));
	if (changes_in_time<node>(v)) rest.push_back(compare(so_far
		? one_step_earlier<node>(v) : one_step_later<node>(v), v));
	trefs out;
	if (!tau::subtree_equals(s, v)) out.push_back(compare(s, v));
	if (!rest.empty()) out.push_back(so_far
		? some ? tau::build_wff_since(tau::_T(), join(rest))
			: tau::build_wff_trigger(tau::_F(), join(rest))
		: some ? tau::build_wff_sometimes(join(rest))
			: tau::build_wff_always(join(rest)));
	if (out.empty()) return some ? tau::_F() : tau::_T();
	return join(out);
}

// `ex var` over the conjunction of @p ops, or `all var` over their disjunction,
// without the quantifier when an operand says what the value is: `var = s`, or
// a `G` or a `historically` that keeps it (kept_value, kept_value_so_far); dually
// for `all`. nullptr otherwise. The
// `G` operands are read as one, so that what they say of each other's values
// stays in the scope of a `G`. Where a `G` keeps the value, it is v at every step from
// this one on, so any operand that reads x at such steps alone reads v there:
// `ex x (G (o1[t] = x) && F (o2[t] = x))` is `G (o1[t+1*] = o1[t]) && F (o2[t] =
// o1[t])`; and so at the steps so far where a `historically` keeps it.
// Two things hang on a step that s reads and that can be
// missing: read plainly, the operand says as well that the step exists, and
// `ex var (var = s)` stands in its place; read with a star, any value fits where the
// step is missing, so the quantifier stays when another operand reads @p var.
// @p keep as for kept_value.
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
	// Whether @p o reads the variable at steps that a value is not kept at.
	auto beyond = [var](tref o, bool so_far) {
		return occurs_below<node>(var, o, [so_far](tref n) {
			const tau& t = tau::get(n);
			return t.is(tau::wff_ref) || (so_far
				? is_future_temporal_quantifier<node>(n)
				: t.is(tau::wff_since) || t.is(tau::wff_trigger)
					|| t.is(tau::wff_once)
					|| t.is(tau::wff_historically)); }); };
	// the value @p s that the operand @p by gives: by a comparison at the
	// current step, or kept from this step on, or at every step so far
	enum class given { now, kept, so_far };
	auto with = [&](tref s, tref by, given how) -> tref {
		const bool kept_in_g = how != given::now;
		if (can_miss_a_step<node>(s, true) && std::any_of(ops.begin(),
			ops.end(), [&](tref o) { return o != by
				&& occurs_free<node>(var, o); })) return nullptr;
		trefs out;
		if (!kept_in_g && can_miss_a_step<node>(s, false)) out.push_back(all
			? tau::build_wff_all(var, by, false)
			: tau::build_wff_ex(var, by, false));
		for (tref o : ops) if (kept_in_g || o != by) {
			out.push_back(kept_in_g && o != by
					&& !beyond(o, how == given::so_far)
				? put_value<node>(o, var, tau::trim(s))
				: with_value_now<node>(o, var, s, keep));
			if (!out.back()) return nullptr;
		}
		if (out.empty()) return all ? tau::_F() : tau::_T();
		return join(out);
	};
	for (const bool constant : { true, false }) for (tref o : ops)
		if (const tref s = value_of<node>(o, var, all, scope);
			s && changes_in_time<node>(s) != constant)
				if (const tref out = with(s, o, given::now)) return out;
	for (tref o : ops) {
		const tref so_far = past_scope<node>(o, all);
		if (!keeps(o) && !so_far) continue;
		trefs rest;
		const tref s = so_far
			? kept_value_so_far<node>(so_far, var, all, keep, rest)
			: kept_value<node>(tau::get(o)[0].first(), var, all, keep, rest);
		if (!s || !can_replace<node>(s, var, scope)) continue;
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
	if (!t.is(tau::wff) || !t.has_child()) return false;
	switch (t[0].value.nt) {
	case tau::wff_parenthesis: case tau::wff_neg: case tau::wff_and:
	case tau::wff_or: case tau::wff_xor: case tau::wff_equiv:
	case tau::wff_imply: case tau::wff_rimply: case tau::wff_conditional:
		return true;
	default: return false;
	}
}

// An outermost part of @p fm under connectives alone that holds a temporal operator
// and does not read @p var: it has one truth value for all values of @p var.
// nullptr when there is none.
template <NodeType node>
tref part_without(tref var, tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_temporal_quantifier<node>)) return nullptr;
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
	if (tau::subtree_equals(fm, part)) return value;
	if (!is_connective<node>(fm)) return fm;
	const auto nt = tau::get(fm)[0].value.nt;
	trefs ops;
	for (tref o : tau::get(fm)[0].children()) ops.push_back(o);
	for (tref& o : ops) o = with_part<node>(o, part, value);
	return tau::get(tau::wff, tau::get(
		static_cast<typename node::type>(nt), ops));
}

// The two ways @p fm, an equivalence, an exclusive or or a conditional, can hold:
// `c ? a : b` is `(c && a) || (!c && b)`, and with @p all
// `(!c || a) && (c || b)`, so that the quantifier of the question distributes over
// it; `a <-> b` is `a ? b : !b`. nullptr for any other formula.
template <NodeType node>
tref two_ways(tref fm, bool all) {
	using tau = tree<node>;
	const tau& t = tau::get(fm);
	const bool equal = t.child_is(tau::wff_equiv);
	if (!equal && !t.child_is(tau::wff_xor)
		&& !t.child_is(tau::wff_conditional)) return nullptr;
	auto no = [](tref n) { return tau::build_wff_neg(n); };
	const tref c = t[0].child(0), a = t[0].child(1);
	const bool choice = t.child_is(tau::wff_conditional);
	const tref yes = choice || equal ? a : no(a);
	const tref other = choice ? t[0].child(2) : equal ? no(a) : a;
	return all ? tau::build_wff_and(tau::build_wff_or(no(c), yes),
			tau::build_wff_or(c, other))
		: tau::build_wff_or(tau::build_wff_and(c, yes),
			tau::build_wff_and(no(c), other));
}

} // namespace quantifiers_over_time_detail

/** @internal @copydoc is_quantifier_over_time @endinternal */
template <NodeType node>
bool is_quantifier_over_time(tref n) {
	using tau = tree<node>;
	return is_child_quantifier<node>(n)
		&& quantifiers_over_time_detail::over_time<node>(tau::get(n).first());
}

/** @internal @copydoc is_finite_quantifier_over_time @endinternal */
template <NodeType node>
bool is_finite_quantifier_over_time(tref n) {
	using tau = tree<node>;
	return is_child_quantifier<node>(n)
		&& quantifiers_over_time_detail::finite_over_time<node>(
			tau::get(n).first());
}

/** @internal @copydoc commute_quantifiers_over_time @endinternal */
// The quantifier `nt var body` moved inward by the exchanges, recursively.
// Each one is an identity on every trace: G reads its scope at every step
// from the current one, F at some step, so `all x G` and `G all x` take
// the same pairs of a value and a step, as do `ex x F` and `F ex x`; `all`
// and `&&` are both universal, `ex` and `||` both existential; and the
// domain of a type is not empty, so a quantifier of a variable that does
// not occur is its scope. `all x F` and `ex x G` would let the value depend
// on the step, and stay. An operand of U, W and S, or of their duals R and T,
// is asked at every step of a stretch or at one step of it, so a quantifier
// goes under it as under G or F when the other operand, which ends the
// stretch, does not read the variable. A value the scope names is no
// quantifier any more (without_known_value). Where the scope names it in each of
// several cases, `ex` is asked of each case for itself, `all` of each of the
// statements that hold together: `all x ((G o1 = x) || (G o3 = x) -> G o2 = x)` is
// two implications. That writes the rest of the scope once for each, so it is done
// only where no quantifier over time is left then. A scope without a temporal
// operator is left to quantifier elimination, as before. A moved binder
// keeps its variable: the binders above it stay above it, so the outermost
// binder of a path still carries its largest id (find_biggest_quant_id).
template <NodeType node>
tref commute_quantifiers_over_time(tref fm, bool keep) {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	// most formulas normalized have no temporal operator at all
	if (!fm || !tau::get(fm).find_top(is_temporal_quantifier<node>)
		|| !tau::get(fm).find_top(is_quantifier_over_time<node>))
		return fm;
	// nt is the node type of the quantifier, wff_all or wff_ex
	std::function<tref(size_t, tref, tref)> push =
		[&](size_t nt, tref var, tref body) -> tref
	{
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
		// Nothing moves. A part p without the variable is true or false for all
		// its values: `Q x φ(p)` is `p && Q x φ(T) || !p && Q x φ(F)`. A type
		// of finitely many values is listed instead (eliminate_quantifiers_over_time).
		auto by_cases = [&](tref kept) -> tref {
			if (is_finite_quantifier_over_time<node>(kept)) return kept;
			const tref p = part_without<node>(var, body);
			if (!p) return kept;
			const tref yes = push(nt, var,
				with_part<node>(body, p, tau::_T()));
			const tref no = push(nt, var,
				with_part<node>(body, p, tau::_F()));
			return tau::build_wff_or(tau::build_wff_and(p, yes),
				tau::build_wff_and(tau::build_wff_neg(p), no));
		};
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
		if (tau::get(body)[0].children_size() == 2 && (head == tau::wff_until
			|| head == tau::wff_release || head == tau::wff_weak_until
			|| head == tau::wff_since || head == tau::wff_trigger))
		{
			const tref second = tau::get(body)[0].second();
			// the operand asked at every step of a stretch for `all`,
			// the one asked at some step for `ex`
			const bool left = all == (head == tau::wff_until
				|| head == tau::wff_weak_until || head == tau::wff_since);
			// otherwise a `once` or a `historically` can still name the
			// value (below)
			if (!occurs_free<node>(var, left ? second : first))
				return tau::get(tau::wff, tau::get(static_cast<
					typename node::type>(head),
					left ? push(nt, var, first) : first,
					left ? second : push(nt, var, second)));
		}
		if (head != tau::wff_and && head != tau::wff_or) {
			tref known = without_known_value<node>(all, var, { body },
				keep);
			if (known) return known;
			const tref split = by_cases(q);
			if (split != q) return split;
			const tref ways = two_ways<node>(body, all);
			const tref out = ways ? push(nt, var, ways) : q;
			return stays(out) ? q : out;
		}
		const size_t c = head;
		auto join = [c](const trefs& ops) {
			return ops.size() == 1 ? ops[0] : c == tau::wff_and
				? tau::build_wff_and(ops) : tau::build_wff_or(ops);
		};
		trefs ops, dep, ind;
		chain_operands<node>(body, c, ops);
		for (tref o : ops) (occurs_free<node>(var, o) ? dep : ind).push_back(o);
		// all over && and ex over ||: one quantifier per operand
		if (all == (c == tau::wff_and)) {
			trefs out;
			for (tref o : ops)
				out.push_back(occurs_free<node>(var, o)
					? push(nt, var, o) : o);
			return join(out);
		}
		// otherwise only the operands with the variable stay in scope
		if (tref known = without_known_value<node>(all, var, dep, keep)) {
			ind.push_back(known);
			return join(ind);
		}
		if (ind.empty()) {
			const tref split = by_cases(q);
			if (split != q) return split;
			// The operand to take apart, by the cases it has: one that names
			// the value in each of them first, as nothing else has to be
			// taken apart then.
			const size_t cases = all ? tau::wff_and : tau::wff_or;
			auto cases_of = [&](tref o) {
				trefs out;
				const tref ways = two_ways<node>(o, all);
				chain_operands<node>(ways ? ways : o, cases, out);
				return out;
			};
			auto names = [&](tref o) {
				if (!occurs_free<node>(var, o)) return false;
				return is_atomic_fm<node>(o) || is_child<node>(o,
						tau::wff_neg)
					? value_of<node>(o, var, all, body) != nullptr
					: without_known_value<node>(all, var, { o }, keep)
						!= nullptr; };
			size_t at = dep.size();
			for (size_t i = 0; i < dep.size(); ++i) {
				const trefs cs = cases_of(dep[i]);
				if (cs.size() < 2) continue;
				if (at == dep.size()) at = i;
				if (std::ranges::all_of(cs, names)) { at = i; break; }
			}
			if (at == dep.size()) return q;
			trefs out;
			for (tref o : cases_of(dep[at])) {
				trefs one = dep;
				one[at] = o;
				out.push_back(push(nt, var, join(one)));
				if (stays(out.back())) return q;
			}
			return all ? tau::build_wff_and(out) : tau::build_wff_or(out);
		}
		trefs out{ push(nt, var, join(dep)) };
		out.insert(out.end(), ind.begin(), ind.end());
		return join(out);
	};
	auto step = [&](tref n) -> tref {
		if (!is_quantifier_over_time<node>(n)) return n;
		const tau& q = tau::get(n)[0];
		return push(static_cast<size_t>(q.value.nt), q.first(), q.second());
	};
	auto visit = [](tref x) { return while_is_formula<node>(x); };
	return post_order<node>(fm).apply_unique(step, visit);
}

// Whether @p n is a data quantifier that stays around a temporal operator: its
// variable has too many values to write out, and it does not move under the operator,
// as in `all x F (o1[t] = x)`. The always/sometimes unrolling would take the statement
// inside for one of the formula and lose the quantifier, so such a formula needs the
// game, which refuses it or answers where the answer does not hang on it.
template <NodeType node>
bool is_quantifier_kept_over_time(tref n) {
	auto infinite = [](tref q) { return is_quantifier_over_time<node>(q)
		&& !is_finite_quantifier_over_time<node>(q); };
	return infinite(n) && tree<node>::get(
		commute_quantifiers_over_time<node>(n)).find_top(infinite);
}

template <NodeType node>
rr<node> transform_ref_args_to_captures(const rr<node>& nso_rr);
template <NodeType node>
rewriter::rules order_rules_most_specific_first(const rewriter::rules& rs);
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n);
template <NodeType node>
result<tref> refuse_undecided_calls(const rewriter::rules& rules, tref fm);
template <NodeType node>
tref expansion_state(tref fm);

// Whether each call of e that `defined` tells, and each call its expansion
// by rules holds, depth first, expands and ends: false when such a call is
// left, one that no rule expands (a fixpoint call, a call of a definition
// the rules leave out), or one of a recursion that does not end. A call
// that its own expansion reaches again (the same call with the same
// arguments, up to double negations and repeated operands of a chain, as
// apply_rules_until_repeat compares the states it reaches) repeats without
// end, and so does a call at variable indexes, or those variables less
// numbers, that is on the path but for those indexes, each variable
// lowered by a number of its own (lowered_key), which sets no @p grows,
// with any arguments where the indexes alone select the rules (by_indexes),
// and so does a call of a relation that calls itself again whatever its
// arguments, on the path with any arguments (repeat_key), whose cycle
// sets @p grows as below. A recursion that unrolls statically
// lowers a constant index at each call, so no call repeats and it ends,
// however deep. A safety bound far beyond any nesting of a specification
// holds the walk, past which a call is left as well. Where no rule can tell
// two indexes apart, variables lowered by any numbers are one (lowered_key).
//
// @p grows is set when a call repeats from below an operator other than a
// negation, a conjunction or a disjunction in an expansion of its cycle
// (`p() := F (o1[t]:sbf = 1) && G (p())`): each round of the expansion
// then nests the formula one level deeper, and with nothing folded it
// never comes back to a state it reached. Through those connectives alone
// (`p() := !p()`) the expansion comes back to a state it reached, up to
// double negations and repeated operands of a chain, which the expansion
// refuses as a cycle (apply_rules_until_repeat).
template <NodeType node, typename defined_t>
bool calls_end_statically(tref e, const rewriter::rules& rules,
	const defined_t& defined, bool& grows)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	constexpr size_t max_steps = 10000;
	grows = false;
	auto is_call = [&defined](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::wff) || t.is(tau::bf)) && t.has_child()
			&& defined(t.first());
	};
	// the calls of x reached through negations, conjunctions and
	// disjunctions only
	auto shallow_calls = [&is_call](tref x) {
		subtree_set<node> out;
		trefs stack{ x };
		while (!stack.empty()) {
			const tref n = stack.back();
			stack.pop_back();
			if (is_call(n)) { out.insert(n); continue; }
			const auto& t = tau::get(n);
			if (t.is(tau::wff) || t.is(tau::wff_parenthesis)
				|| t.is(tau::wff_neg) || t.is(tau::wff_and)
				|| t.is(tau::wff_or))
					for (tref c : t.children()) stack.push_back(c);
		}
		return out;
	};
	// a call of the current path, with the calls of its expansion still to
	// visit, those of them reached shallowly, and the call of its expansion
	// the path went on with
	struct call_step {
		tref call;
		trefs todo;
		subtree_set<node> shallow;
		tref next = nullptr;
	};
	// A call is on the path by its state (expansion_state): with the hooks
	// off, as the checks expand, no double negation folds, and a
	// definition that negates its own call (`f3(x):sbf := f3(x)'`, or
	// `g2(x):sbf := h2(g2(x)). h2(x):sbf := x'`) never builds the same
	// call twice. Compared exactly, the walk stacked a negation at each of
	// its 10000 steps, each over the whole call, and the command ran past
	// the test timeout; up to `x'' = x` it is back at its start after two.
	auto call_state = [](tref c) { return expansion_state<node>(c); };
	// the calls of the current path (their states), and those whose
	// expansion is known to end
	std::vector<call_step> path;
	subtree_set<node> on_path, done;
	size_t steps = 0;
	// A call whose indexes that are no number are each a variable, or a
	// variable less a number (`p[n-1](y)` in a definition body), matches
	// no rule with a number at such an index, and the call its expansion
	// makes of its relation may be the same but for those indexes, each
	// variable lowered by a number of its own (`p[n-2](y)` from
	// `p[n](y) := p[n-1](y)`, `g[n-1,n-2](Y)` from `g[n,n-1](Y)` under
	// `g[n,m](Y) := !g[m,n-1](Y)`): it takes the same rules again, without
	// end, as a call its expansion reaches again does. Two indexes over one
	// variable are equal at one lowering exactly when they are at another,
	// and indexes over two variables are never equal, so a rule matches
	// the lowered call exactly when it matches the call. Its key is the
	// call with each such index lowered as little as its variable allows:
	// the least number below each variable taken off its indexes
	// (`g[n-1,n-2](Y)` and `g[n,n-1](Y)` share `g[n,n-1](Y)`). nullptr for
	// a call at numbers only, whose recursion ends, or with an index of
	// another form.
	// A variable less a number may be a shift of a shift, (n - 1) - 1: the
	// substitution of the body builds it so with the hooks off
	// (instantiate_body folds a shift of a number only), and read as no
	// lowered index it let the walk stack a shift at each of its steps
	// (`ro[n](y) := ra0[n-1](y)` after `ra0[n](y) := !ra0[n-1](y)` ran past
	// the test timeout): the shifts are read down to their variable, less
	// the sum of their numbers.
	//
	// Lowered together, the indexes keep their differences, which a rule
	// reads only through a head that repeats an index variable
	// (`g[n,n](x) := ...`). Where no head does, a rule matches a call by the
	// places of its numbers alone, and the key keeps no more: every other
	// index stands as one and the same variable. `g[n,m](x) := g[n-1,m](x)`
	// lowers the first index of `g[n,n](x)` and never the second, so no
	// call of that walk is another one lowered, and it would go on to its
	// bound, each step over a longer shift.
	bool head_repeats_index = false;
	for (const auto& [head, _] : rules) {
		const tref h = unwrap_to_ref<node>(head->get());
		const tref ofs = h ? tt(h) | tau::offsets | tt::ref : nullptr;
		if (!ofs) continue;
		subtree_set<node> seen;
		for (tref o : tau::get(ofs).get_children())
			if (const auto& t = tau::get(o); t.has_child()
				&& !t[0].is(tau::num) && !t[0].is(tau::integer)
				&& !seen.insert(t.first()).second)
					head_repeats_index = true;
	}
	tref some_index = nullptr; // the variable that stands for every index
	auto lowered_key = [&](tref c) -> tref {
		tref ofs = tt(tau::get(c).first()) | tau::ref | tau::offsets
			| tt::ref;
		if (!ofs) return nullptr;
		auto is_var = [](const tau& v) {
			return v.is(tau::variable) || v.is(tau::capture);
		};
		// each index that is no number: its variable and the number
		// below it, the others no entry
		trefs ch = tau::get(ofs).get_children();
		std::vector<std::pair<tref, uint64_t>> below(ch.size(),
			{ nullptr, 0 });
		subtree_map<node, uint64_t> least;
		for (size_t k = 0; k != ch.size(); ++k) {
			const auto& t = tau::get(ch[k]);
			if (!t.has_child() || t[0].is(tau::num)
				|| t[0].is(tau::integer)) continue;
			const auto& x = t[0];
			if (is_var(x)) below[k] = { x.get(), 0 };
			else {
				// the operand of the shifts, (n - a) - b read as n
				// less a + b
				const tau* v = &x;
				uint64_t by = 0;
				while (v->is(tau::shift) && v->children_size() == 2
					&& (*v)[1].is(tau::num))
				{
					by += (*v)[1].get_num();
					v = &(*v)[0];
				}
				if (v == &x || !is_var(*v)) return nullptr;
				below[k] = { v->get(), by };
			}
			auto [it, added] = least.try_emplace(below[k].first,
				below[k].second);
			if (!added) it->second = std::min(it->second,
				below[k].second);
		}
		if (least.empty()) return nullptr;
		if (!head_repeats_index) {
			for (size_t k = 0; k != ch.size(); ++k) {
				if (!below[k].first) continue;
				if (!some_index) some_index = below[k].first;
				ch[k] = tau::get(tau::offset, some_index);
			}
			return rewriter::replace<node>(c, ofs,
				tau::get(tau::offsets, ch));
		}
		bool lowered = false;
		for (size_t k = 0; k != ch.size(); ++k) {
			const auto& [var, n] = below[k];
			if (!var) continue;
			const uint64_t m = least.find(var)->second;
			if (m == 0) continue;
			ch[k] = tau::get(tau::offset, n == m ? var
				: tau::get(tau::shift, { var, tau::get_num(n - m) }));
			lowered = true;
		}
		return lowered ? rewriter::replace<node>(c, ofs,
			tau::get(tau::offsets, ch)) : c;
	};
	// Whether the arguments of the head @p h are distinct variables: it then
	// matches a call whatever the arguments of the call.
	auto takes_any_arguments = [](tref h) {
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
	};
	// The relations whose calls take their rules by their indexes alone:
	// neither a head of theirs nor one of a relation their rules reach
	// reads an argument. Such a call at a lower index takes the same rules
	// again whatever its arguments, so its key leaves them out: under
	// `u[n](x) := u[n-1](r[n-1](x))` the argument is longer at each step, so
	// that no call with its arguments repeats, and the walk to its bound
	// would take ever longer terms.
	std::set<rr_sig> by_indexes;
	// the relations that a rule defines
	std::set<rr_sig> has_rule;
	{
		std::set<rr_sig> reads_arguments;
		for (const auto& [head, _] : rules)
			if (tref h = unwrap_to_ref<node>(head->get())) {
				has_rule.insert(get_rr_sig<node>(h));
				if (!takes_any_arguments(h))
					reads_arguments.insert(get_rr_sig<node>(h));
			}
		by_indexes = has_rule;
		for (bool grew = !reads_arguments.empty(); grew; ) {
			grew = false;
			for (const auto& [head, body] : rules) {
				const tref h = unwrap_to_ref<node>(head->get());
				if (!h || reads_arguments.contains(get_rr_sig<node>(h)))
					continue;
				const trefs called = tau::get(body->get()).select_all(
					is<node, tau::ref>);
				if (std::ranges::none_of(called, [&](tref rf) {
					return reads_arguments.contains(
						get_rr_sig<node>(rf)); })) continue;
				reads_arguments.insert(get_rr_sig<node>(h));
				grew = true;
			}
		}
		for (const auto& s : reads_arguments) by_indexes.erase(s);
	}
	// The relations of which a call never ends: with no index and each
	// rule head taking distinct variables as its arguments, the rule that
	// rewrites a call does not depend on its arguments, and the bodies of
	// such rules alone call the relation again (`add(x, y) := add(pred(x),
	// succ(y))`, whose calls have new arguments at each step, so that no
	// call repeats).
	std::set<rr_sig> looping;
	{
		std::map<rr_sig, std::set<rr_sig>> calls_of;
		std::set<rr_sig> patterned;
		for (const auto& [head, body] : rules) {
			const tref h = unwrap_to_ref<node>(head->get());
			if (!h) continue;
			const rr_sig s = get_rr_sig<node>(h);
			if (s.offset_arity != 0 || !takes_any_arguments(h)) {
				patterned.insert(s);
				continue;
			}
			auto& out = calls_of[s];
			for (tref rf : tau::get(body->get()).select_all(
				is<node, tau::ref>)) out.insert(get_rr_sig<node>(rf));
		}
		for (const auto& s : patterned) calls_of.erase(s);
		for (const auto& [s, _] : calls_of) {
			std::set<rr_sig> seen;
			std::vector<rr_sig> todo{ s };
			bool back = false;
			while (!todo.empty() && !back) {
				const auto it = calls_of.find(todo.back());
				todo.pop_back();
				if (it == calls_of.end()) continue;
				for (const auto& v : it->second) {
					if (v == s) { back = true; break; }
					if (seen.insert(v).second) todo.push_back(v);
				}
			}
			if (back) looping.insert(s);
		}
	}
	// A call of a looping relation on the path repeats whatever its
	// arguments: its key is the call without them. Any other call has its
	// lowered key, without the arguments where they select no rule
	// (by_indexes).
	auto looping_call = [&](tref c) {
		const tref rf = tt(tau::get(c).first()) | tau::ref | tt::ref;
		return rf && looping.contains(get_rr_sig<node>(rf));
	};
	auto without_arguments = [](tref c) -> tref {
		const tref args = tt(tau::get(c).first()) | tau::ref
			| tau::ref_args | tt::ref;
		return args ? rewriter::replace<node>(c, args,
			tau::get(tau::ref_args, trefs{})) : c;
	};
	auto repeat_key = [&](tref c) -> tref {
		if (looping_call(c)) return without_arguments(c);
		const tref key = lowered_key(c);
		const tref rf = tt(tau::get(c).first()) | tau::ref | tt::ref;
		return key && rf && by_indexes.contains(get_rr_sig<node>(rf))
			? without_arguments(key) : key;
	};
	subtree_map<node, size_t> lowered_on_path;
	// false when no rule expands c, the walk is too long, or c is a call
	// on the path at a lower index or of a looping relation (repeat_key).
	// Each step checks the limits of the command: a walk of many steps
	// stops at a limit.
	auto enter = [&](tref c) {
		if (++steps > max_steps) return false;
		check_limits();
		// The rules can rewrite the calls in the arguments of c without
		// end, and c is left all the same when no rule defines its
		// relation: `u[n-1](r[n-1](x))` by the rules of r alone.
		if (const tref rf = tt(tau::get(c).first()) | tau::ref | tt::ref;
			rf && !has_rule.contains(get_rr_sig<node>(rf))) return false;
		const tref key = repeat_key(c);
		if (key && lowered_on_path.contains(key)) {
			// the cycle of a looping relation grows as the cycle of a
			// call reached again does (below)
			if (looping_call(c))
				for (size_t i = path.size(); i-- > 0;) {
					if (!path[i].shallow.contains(path[i].next))
						grows = true;
					if (tau::subtree_equals(
						repeat_key(path[i].call), key)) break;
				}
			return false;
		}
		const tref x = nso_rr_apply<node>(rules, c);
		if (x == c) return false;
		on_path.insert(call_state(c));
		if (key) ++lowered_on_path[key];
		path.push_back({ c, tau::get(x).select_all(is_call),
			shallow_calls(x) });
		return true;
	};
	for (tref c : tau::get(e).select_all(is_call)) {
		if (done.contains(c)) continue;
		if (!enter(c)) return false;
		while (!path.empty()) {
			if (path.back().todo.empty()) {
				on_path.erase(call_state(path.back().call));
				if (tref key = repeat_key(path.back().call)) {
					auto it = lowered_on_path.find(key);
					if (it != lowered_on_path.end() && !--it->second)
						lowered_on_path.erase(it);
				}
				done.insert(path.back().call);
				path.pop_back();
				continue;
			}
			const tref d = path.back().todo.back();
			path.back().todo.pop_back();
			if (done.contains(d)) continue;
			path.back().next = d;
			if (const tref sd = call_state(d); on_path.contains(sd)) {
				// the cycle runs from the step of d to the last one
				for (size_t i = path.size(); i-- > 0;) {
					if (!path[i].shallow.contains(path[i].next))
						grows = true;
					if (tau::subtree_equals(call_state(path[i].call), sd))
						break;
				}
				return false;
			}
			if (!enter(d)) return false;
		}
	}
	return true;
}

// e with the calls of definitions written out by rules as the evaluation
// expands them (apply_defs_to_spec: the rules most specific first, applied
// round by round), for expand_calls_for_check; `defined` tells a call of a
// formula that some definition may define. nullptr when such a call is
// left (calls_end_statically). Only when every call ends do the rounds
// write e out, until no call is left, under the same safety bound.
template <NodeType node, typename defined_t>
static tref expand_calls_statically(tref e, const rewriter::rules& rules,
	const defined_t& defined)
{
	using tau = tree<node>;
	constexpr size_t max_steps = 10000;
	bool grows = false;
	if (!calls_end_statically<node>(e, rules, defined, grows))
		return nullptr;
	for (size_t i = 0; i < max_steps && tau::get(e).find_top(defined); ++i) {
		check_limits();
		const tref next = nso_rr_apply<node>(rules, e);
		if (next == e) break;
		e = next;
	}
	return tau::get(e).find_top(defined) ? nullptr : e;
}

// @p n with each untyped argument of a call typed as its term, as the
// construction hooks type it. transform_ref_args_to_captures types the
// arguments of a head, and the matcher compares the types: a call read with
// the hooks off (the REPL's parse) keeps its arguments untyped, and no head
// with an argument would match it.
template <NodeType node>
tref type_call_arguments(tref n) {
	using tau = tree<node>;
	if (!n || !tau::get(n).find_top(is<node, tau::ref_arg>)) return n;
	auto type_argument = [](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::ref_arg) && !t.get_ba_type() && t.has_child())
			return t.replace_value(
				t.value.ba_retype(t[0].get_ba_type()));
		return m;
	};
	return post_order<node>(n).apply_unique(type_argument);
}

// Whether a call of the main formula of @p nso_rr, or a call its expansion
// holds, reaches itself again in its own expansion by the definitions of
// @p nso_rr in a way that grows (calls_end_statically): with nothing folded
// the expansion of such a recursion runs without end.
template <NodeType node>
bool calls_recur_growing(const rr<node>& nso_rr) {
	using tau = tree<node>;
	if (!nso_rr.main || nso_rr.rec_relations.empty()) return false;
	std::set<size_t> names;
	for (const auto& rule : nso_rr.rec_relations)
		if (tref h = unwrap_to_ref<node>(rule.first->get()); h)
			names.insert(get_rr_sig<node>(h).name);
	auto defined = [&names](tref n) {
		if (!is<node>(n, tau::wff_ref)) return false;
		tref ref = tau::get(n).find_top(is<node, tau::ref>);
		return ref && names.contains(get_rr_sig<node>(ref).name);
	};
	if (!tau::get(nso_rr.main->get()).find_top(defined)) return false;
	const rr<node> captured = transform_ref_args_to_captures<node>(nso_rr);
	const rewriter::rules rules =
		order_rules_most_specific_first<node>(captured.rec_relations);
	bool grows = false;
	calls_end_statically<node>(captured.main->get(), rules, defined, grows);
	return grows;
}

// Each head untyped, kept so that a head is untyped once however often it
// is looked up (definition_of_head).
template <NodeType node>
using untyped_heads = subtree_unordered_map<node, tref>;

// @p head untyped as definitions::add and def_rr_cmd untype a head
// (untyped_definition_head), from @p untyped when it was untyped before
template <NodeType node>
static tref untyped_head(tref head, untyped_heads<node>& untyped) {
	if (auto it = untyped.find(head); it != untyped.end())
		return it->second;
	const tref key = untyped_definition_head<node>(head);
	untyped.emplace(head, key);
	return key;
}

// The index in @p rules of the rule whose head is @p head, up to its types
// and the names of its parameters, as definitions::add and the REPL's
// definition command (def_rr_cmd) find the definition a new one replaces:
// the heads untyped (each once, kept in @p untyped), then compared
// (same_definition_head). rules.size() when there is none. Heads of
// another definition_head_hash are different heads, so only the heads of
// the hash of @p head are untyped and compared.
template <NodeType node>
static size_t definition_of_head(const rewriter::rules& rules, tref head,
	untyped_heads<node>& untyped)
{
	const size_t hash = definition_head_hash<node>(head);
	tref key = nullptr;
	for (size_t i = 0; i < rules.size(); ++i) {
		const tref other = rules[i].first->get();
		if (definition_head_hash<node>(other) != hash) continue;
		if (!key) key = untyped_head<node>(head, untyped);
		if (same_definition_head<node>(
			untyped_head<node>(other, untyped), key))
				return i;
	}
	return rules.size();
}

// @p rule put among @p rules as a later definition of a head is put: in
// place of the rule of the same head (definition_of_head, the heads untyped
// kept in @p untyped), else after them. So definitions::add registers a
// definition, and tau_spec::get joins a command's own definitions to the
// session's (add_session_defs): the command's own definition of a head
// wins.
template <NodeType node>
static void put_definition(rewriter::rules& rules, const rewriter::rule& rule,
	untyped_heads<node>& untyped)
{
	const size_t at = definition_of_head<node>(rules, rule.first->get(),
		untyped);
	if (at == rules.size()) rules.push_back(rule);
	else rules[at] = rule;
}

// For each command of @p commands, the definitions in force when it runs,
// before its own: those registered when fm is read, then, in a REPL line
// (@p line), those of each definition command before it, put in as
// def_rr_cmd puts them (put_definition), none from before a `reset` of the
// line, which empties the registry. A definition written inside another
// command is local to it (local_rules_guard) and is not among them.
//
// The REPL reads each command of a line after the commands before it ran
// (eval): the definitions registered then are those in force, a refused
// definition command having left the one it would replace. A line read
// whole cannot tell whether a definition command will be refused: with
// @p refused each definition command that replaces a definition in force
// is read as refused, the one it replaces staying in force; @p replaces is
// set when such a definition command has a command after it, which the
// caller then checks under both readings.
template <NodeType node>
std::vector<rewriter::rules> definitions_in_force(
	const trefs& commands, bool line, bool refused, bool& replaces)
{
	using tau = tree<node>;
	replaces = false;
	std::vector<rewriter::rules> in_force;
	rewriter::rules now = definitions<node>::instance().get_sym_defs();
	untyped_heads<node> untyped;
	for (size_t i = 0; i < commands.size(); ++i) {
		in_force.push_back(now);
		if (!line) continue;
		const auto& c = tau::get(commands[i]);
		if (c.child_is(tau::reset_cmd)) {
			now.clear();
			continue;
		}
		if (!c.child_is(tau::def_rr_cmd)) continue;
		for (tref d : c.select_all(is<node, tau::rec_relation>))
			for (const auto& rule : get_rec_relations<node>(d)) {
				const size_t at = definition_of_head<node>(now,
					rule.first->get(), untyped);
				if (at == now.size()) {
					now.push_back(rule);
					continue;
				}
				if (i + 1 < commands.size()) replaces = true;
				if (!refused) now[at] = rule;
			}
	}
	return in_force;
}

// fm, for the checks of the parse, with each outermost formula and each
// definition body that calls a definition replaced by its text written out,
// so that a formula with a call goes through the checks a formula typed
// with each call replaced by its body goes through: the time check
// (check_spec_time) reads the formula written out before the parse scopes
// it, `scope` false, and missing_temp_quants after, `scope` true.
//
// The definitions known at a part of fm are those the evaluation applies
// there. A command, or a specification read whole, runs with the
// definitions in force when it runs (definitions_in_force, under the
// reading @p refused, @p replaces set as there), and with its own
// definitions joined to them as tau_spec joins them (put_definition): a
// specification's own definition of a head wins over the session's, and a
// formula of it knows all of them. A definition written inside a command is
// local to that command.
//
// An outermost formula has its calls expanded by the definitions it knows
// (expand_calls_statically, the arguments read as captures as
// apply_defs_to_spec reads them), and unnested as the parse unnests a
// formula (unnest_nested_always). Neither check reads an implicit always
// into it, as the parse reads none into a formula typed (`scope` is kept for
// the callers and changes nothing): a bare conjunct reading t that a body
// brings beside a temporal operator is refused as too open, as it is in the
// formula written out (`sat o1[t]:sbf = 0 && F (o1[t]:sbf = 1)`), and the
// scoping check refuses it as well.
//
// A definition body has its calls expanded by the definitions known where
// it is stated: those in force when its command runs and the command's own
// stated before it, but none of its own name or of the name of a later
// definition of fm, whose calls stay calls. It is unnested as the parse
// unnests a body, and keeps its bare conjuncts, which the check scopes as
// those of a body (scope_bare_conjuncts_for_check).
//
// A formula or a body with a call left (expand_calls_statically) stays as
// written: the check reads it as before, a call as an atom. nullptr when
// nothing changes.
//
// Each command is written out on its own, so a tree written the same in two
// commands (one tref) is read in each by the definitions in force there.
// Within a command one replacement serves every copy of a tree: `differ` is
// set when two copies there would read differently, and fm or a text
// written out has a temporal quantifier (the caller then refuses fm).
//
// With @p terms the calls of functions are written out as well, and a part
// with one left stays as written: the start at step 0 asks for it
// (zero_write_out_calls). The checks read such a call as a term.
template <NodeType node>
tref expand_calls_for_check(tref fm, bool& differ,
	[[maybe_unused]] bool scope, bool refused = false,
	bool* replaces = nullptr, bool terms = false)
{
	using tau = tree<node>;
	differ = false;
	if (replaces) *replaces = false;
	auto is_ref = [terms](tref n) {
		return is<node>(n, tau::wff_ref)
			|| (terms && is<node>(n, tau::bf_ref)); };
	if (!tau::get(fm).find_top(is_ref)) return nullptr;
	// the commands of a line, in the order they run; a specification is
	// one command
	const bool line = tau::get(fm).is(tau::cli);
	const trefs commands = line ? tau::get(fm).get_children() : trefs{ fm };
	// the definitions fm states, in order, one rule each, and the command
	// that states each
	trefs stated;
	std::vector<size_t> command_of;
	for (size_t i = 0; i < commands.size(); ++i)
		for (tref d : tau::get(commands[i]).select_all(
			is<node, tau::rec_relation>))
		{
			stated.push_back(d);
			command_of.push_back(i);
		}
	rewriter::rules defs;
	for (tref d : stated)
		for (const auto& rule : get_rec_relations<node>(d))
			defs.push_back(rule);
	if (defs.size() != stated.size()) return nullptr;
	// the definitions in force when each command runs, before its own
	bool replacing = false;
	const std::vector<rewriter::rules> session = definitions_in_force<node>(
		commands, line, refused, replacing);
	if (replaces) *replaces = replacing;
	const auto registered = definitions<node>::instance().get_sym_defs();
	if (defs.empty() && registered.empty()) return nullptr;
	auto name_of = [](const rewriter::rule& rule) -> std::optional<size_t> {
		if (tref h = unwrap_to_ref<node>(rule.first->get()); h)
			return get_rr_sig<node>(h).name;
		return std::nullopt;
	};
	std::set<size_t> names;
	for (const auto& rule : defs)
		if (auto name = name_of(rule); name) names.insert(*name);
	for (const auto& rule : registered)
		if (auto name = name_of(rule); name) names.insert(*name);
	// a call some definition may define
	auto defined = [&names, &is_ref](tref n) {
		if (!is_ref(n)) return false;
		tref ref = tau::get(n).find_top(is<node, tau::ref>);
		return ref && names.contains(get_rr_sig<node>(ref).name);
	};
	// the definitions known at a part of the command `command` after the
	// first `at` definitions of fm: those in force when it runs, with the
	// command's own among the first `at` put in as tau_spec puts them,
	// none named in `left_out`
	untyped_heads<node> untyped;
	auto known_at = [&](size_t at, size_t command,
		const std::set<size_t>& left_out) -> rewriter::rules
	{
		rewriter::rules all = session[command];
		for (size_t j = 0; j < at; ++j)
			if (command_of[j] == command)
				put_definition<node>(all, defs[j], untyped);
		rewriter::rules known;
		for (const auto& rule : all)
			if (auto name = name_of(rule);
				!name || !left_out.contains(*name))
					known.push_back(rule);
		return known;
	};
	// w written out by the definitions ds, nullptr when a call is left
	auto expand = [&defined](tref w, const rewriter::rules& ds,
		bool body) -> tref
	{
		// the arguments typed as the heads, which the matcher compares
		rewriter::rules typed;
		for (const auto& [head, def] : ds)
			typed.emplace_back(
				tau::geth(type_call_arguments<node>(head->get())),
				tau::geth(type_call_arguments<node>(def->get())));
		w = type_call_arguments<node>(w);
		const rr<node> captured = transform_ref_args_to_captures<node>(
			rr<node>(typed, tau::geth(w)));
		const rewriter::rules rules =
			order_rules_most_specific_first<node>(captured.rec_relations);
		tref e = expand_calls_statically<node>(
			body ? w : captured.main->get(), rules, defined);
		if (!e) return nullptr;
		return unnest_nested_always<node>(canonize_quantifier_ids<node>(e));
	};
	// fm written out command by command, each by its own replacements,
	// which replace whole parts and reach nothing within a part. Two copies
	// of a part in one command differ when written out by different
	// definitions, or when one is written out and the other kept as
	// written. `temporal` tells whether fm or a text written out has a
	// temporal quantifier: without one no reading of fm has one, and the
	// check accepts it however its copies are read.
	bool temporal = tau::get(fm).find_top(is_temporal_quantifier<node>)
		!= nullptr;
	bool changed = false;
	trefs written;
	// the parts of a command that are written out or kept as a whole
	const auto top = is<node>({ tau::wff, tau::rec_relation });
	// the definitions of fm stated before the current part
	size_t seen = 0;
	for (size_t i = 0; i < commands.size(); ++i) {
		subtree_map<node, tref> changes;
		// the parts of the command kept as written
		trefs kept;
		auto put = [&](tref w, tref e) {
			if (!e || e == w) { kept.push_back(w); return; }
			if (tau::get(e).find_top(is_temporal_quantifier<node>))
				temporal = true;
			if (auto it = changes.find(w); it != changes.end()) {
				if (it->second != e) differ = true;
				return;
			}
			changes.emplace(w, e);
		};
		for (tref w : tau::get(commands[i]).select_top(top)) {
			if (tau::get(w).is(tau::wff)) {
				if (!tau::get(w).find_top(defined)) {
					put(w, nullptr);
					continue;
				}
				// a command states its definitions together
				const rewriter::rules known =
					known_at(stated.size(), i, {});
				put(w, known.empty() ? nullptr
					: expand(w, known, false));
				continue;
			}
			size_t at = seen;
			while (at < stated.size() && stated[at] != w) ++at;
			if (at == stated.size()) { put(w, nullptr); continue; }
			seen = at + 1;
			const tref body = tau::get(w).second();
			if (!body || !tau::get(body).is(tau::wff)
				|| !tau::get(body).find_top(defined))
			{
				put(w, nullptr);
				continue;
			}
			std::set<size_t> later;
			for (size_t j = at; j < stated.size(); ++j)
				if (auto name = name_of(defs[j]); name)
					later.insert(*name);
			const rewriter::rules known = known_at(at, i, later);
			const tref e = known.empty() ? nullptr
				: expand(body, known, true);
			if (!e || e == body) { put(w, nullptr); continue; }
			subtree_map<node, tref> body_written{ { body, e } };
			put(w, rewriter::replace<node>(w, body_written));
		}
		for (tref k : kept)
			if (changes.find(k) != changes.end()) differ = true;
		if (changes.empty()) {
			written.push_back(commands[i]);
			continue;
		}
		changed = true;
		// the parts written out replaced, nothing within a part reached
		auto replaced = [&changes](tref n) {
			const auto it = changes.find(n);
			return it == changes.end() ? n : it->second;
		};
		auto visit = [&changes, &top](tref n) {
			return !top(n) || changes.find(n) != changes.end();
		};
		written.push_back(pre_order<node>(commands[i])
			.apply_unique_until_change(replaced, visit));
	}
	if (!temporal) differ = false;
	if (!changed) return nullptr;
	return line ? tau::get(tau::get(fm).value, written) : written[0];
}

// If a temporal quantifier is found, all other parts of the formula
// also have to be in the scope of a temporal quantifier.
//
// "Boolean glue" connectives (and, or, neg, xor, implication, biconditional,
// conditional) are not themselves atoms — descending past them is fine,
// because their operands will be scoped by their own temporal quantifiers.
// Only a non-glue subterm reached without first crossing a temporal
// quantifier is a violation. Returns true, with an info naming that
// subterm, on a violation; false when fm has no temporal quantifier.
//
// A data quantifier is scoped by the temporal operators its exchanges move
// it under (`all x G φ` is `G all x φ`, commute_quantifiers_over_time), so
// the check reads fm after them. One that stays around a temporal operator is
// asked at step 0, as any statement is, for one value of the whole trace: the
// parts of its scope need what they need outside it, so the check reads the scope
// in its place.
//
// A definition body keeps its bare conjuncts as written, though they get
// their scope at each call: the check reads them with that scope written
// out (scope_bare_conjuncts_for_check).
//
// A call of a definition is read as its expansion scopes it: the check
// reads the formula written out (expand_calls_for_check), so it refuses a
// formula with a call exactly when it refuses the formula written out, and
// a definition whose body calls one stated before it exactly when it
// refuses the definition written out. A call that does not expand
// statically (a fixpoint call, a recursion that does not end, a call of the
// definition itself or of a later one in its body) is an atom. Two copies
// of a formula in one command that read differently there are refused.
template <NodeType node>
static tref scope_bare_conjuncts_for_check(tref fm);

// missing_temp_quants of fm with its calls written out
template <NodeType node>
result<bool> missing_temp_quants_written_out(tref fm);

// Whether @p n reads the hidden stream of the finite-trace guards.
template <NodeType node>
bool reads_ltl_guard_stream(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref v) {
		const auto& t = tau::get(v);
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& is_ltl_guard_stream(get_var_name<node>(v));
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

template<NodeType node>
result<bool> missing_temp_quants(tref fm) {
	result<bool> r;
	// two copies of a tree in one command that read differently are not
	// told apart by the written out fm: refused (expand_calls_for_check).
	// A line read whole whose definition command may be refused is read
	// with it run and with it refused (definitions_in_force): refused when
	// either reading is.
	bool differ = false, replaces = false;
	const tref expanded = expand_calls_for_check<node>(fm, differ, true,
		false, &replaces);
	tref kept = nullptr;
	if (!differ && replaces)
		kept = expand_calls_for_check<node>(fm, differ, true, true);
	if (differ) {
		r.warning(messages::part_without_temporal_operator,
			{{label::value, truncate_for_message(TAU_TO_STR(
				without_ltl_guards_for_message<node>(fm)))}});
		return r.with_value(true);
	}
	if (replaces) {
		auto missing = missing_temp_quants_written_out<node>(
			kept ? kept : fm);
		if (!missing.has_value() || missing.value()) return missing;
	}
	return missing_temp_quants_written_out<node>(expanded ? expanded : fm);
}

/// While a text is typed, its tree, after those of the texts it stands in. A
/// constant of type tau in it is read and checked on its own meanwhile, and calls
/// the definitions they state (expand_enclosing_definitions).
inline thread_local trefs texts_around{};

// The calls that bring no time t of their own: no definition such a call can
// reach, by name, reads a stream at a relative step or holds a time constraint
// outside every temporal operator. The check writes out the calls of formulas
// whose expansion ends (expand_calls_for_check). The calls left mean their
// bodies all the same: that of a function, as `o1[0] = k(1)` with `k(x) := x'`,
// and that of a fixpoint, which has no finite text: with `h[n](x) := H (o1[t] =
// x) && h[n-1](x)`, h(0) needs no more scope than H (o1[t] = 0) does. Every
// definition of a name counts, those fm states, those of the texts around it and
// those of the session, whichever is in force. A definition without an index that calls itself again
// under a temporal operator, `p() := F (o1[t] = 1) && G (p())`, has no such
// meaning: written out it grows without end, so its call is none of these.
template <NodeType node>
struct timeless_calls {
	using tau = tree<node>;
	explicit timeless_calls(tref fm) {
		auto add = [&](tref head, tref body) {
			if (tref h = unwrap_to_ref<node>(head); h)
				bodies[get_rr_sig<node>(h).name].push_back(body); };
		trefs texts = texts_around;
		texts.push_back(fm);
		for (tref text : texts) for (tref d : tau::get(text).select_all(
			is<node, tau::rec_relation>))
				for (const auto& [head, body]
					: get_rec_relations<node>(d))
						add(head->get(), body->get());
		for (const auto& [head, body]
			: definitions<node>::instance().get_sym_defs())
				add(head->get(), body->get());
	}
	// Whether the call @p ref brings none, its arguments aside.
	bool contains(tref ref) const {
		if (is_reserved(ref)) return true;
		std::set<size_t> seen;
		std::vector<size_t> todo{ get_rr_sig<node>(ref).name };
		while (!todo.empty()) {
			const size_t name = todo.back();
			todo.pop_back();
			if (!seen.insert(name).second) continue;
			auto it = bodies.find(name);
			if (it == bodies.end()) return false;
			for (tref body : it->second) {
				bool open = false;
				tau::get(body).find_top_until([&](tref n) {
					const tau& t = tau::get(n);
					if (t.is(tau::ref) && !is_reserved(n))
						todo.push_back(get_rr_sig<node>(n).name);
					open = t.is(tau::constraint)
						|| (t.is(tau::variable)
							&& reads_stream_at_relative_time<node>(n));
					return open;
				}, is_temporal_quantifier<node>);
				if (open) return false;
			}
		}
		return !grows_under_time(get_rr_sig<node>(ref).name);
	}
private:
	std::map<size_t, trefs> bodies;

	// Whether @p ref has a name that no text can hold: the application of a
	// function or an operator, which is no call of a definition.
	static bool is_reserved(tref ref) {
		const auto& t = tau::get(ref);
		return t.child_is(tau::sym) && t[0].get_string().starts_with('@');
	}
	// The names of the calls without an index in n. One with an index counts
	// down, or is a step of a fixpoint.
	static std::set<size_t> called(tref n) {
		std::set<size_t> out;
		for (tref r : tau::get(n).select_all(is<node, tau::ref>))
			if (const auto sig = get_rr_sig<node>(r); !sig.offset_arity)
				out.insert(sig.name);
		return out;
	}
	// The names those calls can reach, themselves included.
	std::set<size_t> reached(std::set<size_t> names) const {
		std::vector<size_t> todo(names.begin(), names.end());
		while (!todo.empty()) {
			auto it = bodies.find(todo.back());
			todo.pop_back();
			if (it == bodies.end()) continue;
			for (tref body : it->second)
				for (size_t name : called(body))
					if (names.insert(name).second)
						todo.push_back(name);
		}
		return names;
	}
	// Whether a definition that a call of name can reach calls itself again
	// under a temporal operator.
	bool grows_under_time(size_t name) const {
		for (size_t n : reached({ name }))
			if (auto it = bodies.find(n); it != bodies.end())
				for (tref body : it->second)
					for (tref op : tau::get(body).select_top(
						is_temporal_quantifier<node>))
							if (reached(called(op)).contains(n))
								return true;
		return false;
	}
};

template <NodeType node>
result<bool> missing_temp_quants_written_out(tref fm) {
	result<bool> r;
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_temporal_quantifier<node>))
		return r.with_value(false);
	fm = scope_bare_conjuncts_for_check<node>(fm);
	fm = commute_quantifiers_over_time<node>(fm);
	// A quantifier over time is asked at step 0 where no operator stands around
	// it, as every statement is, so its scope is read as a formula there is.
	// Whether a road decides it is no matter of the text.
	if (tau::get(fm).find_top(is_quantifier_over_time<node>)) {
		auto scope_of = [](tref n) {
			return is_quantifier_over_time<node>(n)
				? tau::get(n)[0].second() : n;
		};
		auto visit = [](tref x) { return while_is_formula<node>(x); };
		fm = post_order<node>(fm).apply_unique(scope_of, visit);
	}
	// All parts of the formula have to be under a temporal quantifier
	const trefs fms = tau::get(fm).select_top(
		is<node>({ tau::wff, tau::rec_relation }));
	if (fms.empty()) return r.with_value(false);
	auto atom = [](tref n) {
		const tau& n_t = tau::get(n);
		// A constant does not depend on time, so it needs no scope.
		if (n_t.is(tau::wff_t)       || n_t.is(tau::wff_f) ||
			n_t.is(tau::wff)         || n_t.is(tau::wff_or) ||
			n_t.is(tau::wff_and)     || n_t.is(tau::wff_neg) ||
			n_t.is(tau::wff_xor)     ||
			n_t.is(tau::wff_imply)   || n_t.is(tau::wff_rimply) ||
			n_t.is(tau::wff_equiv)   ||
			n_t.is(tau::wff_conditional))
			return false;
		return true;
	};
	// A part that reads streams only at fixed steps (`o2[0] = 1`), or none at
	// all (`x = 0`, `all x (x = x)`), has the same value at every step, so it
	// needs no scope of its own: it stands beside a temporal operator as it
	// is. A data variable, free or bound, is one value and no function of the
	// step. A part that reads a stream at a relative step, a time constraint
	// or a capture still needs a scope, and so does a call that can bring a
	// relative read, even into a fixed comparison (timeless_calls).
	const timeless_calls<node> timeless(fm);
	auto fixed = [&timeless](tref n) {
		return !reads_stream_at_relative_time<node>(n)
			&& !tau::get(n).find_top([&timeless](tref m) {
				const tau& m_t = tau::get(m);
				// the calls in its arguments are asked, too
				return is_temporal_quantifier<node>(m)
					|| m_t.is(tau::constraint) || m_t.is(tau::capture)
					|| (m_t.is(tau::ref) && !timeless.contains(m));
			});
	};
	// asked of atoms only, so that each part is read once
	auto scoped = [&atom, &fixed](tref n) {
		return is_temporal_quantifier<node>(n) || (atom(n) && fixed(n));
	};
	for (tref f : fms) {
		const bool body = tau::get(f).is(tau::rec_relation);
		if (body) {
			f = tau::get(f).second();
			if (!f || !tau::get(f).is(tau::wff)) continue;
		}
		// A body gets its scope at each call: without a future operator,
		// a conjunct of it with no temporal operator needs no scope of its
		// own (a call outside every temporal operator that brings a time t
		// is refused there, check_spec_time). A formula a command reads
		// has no implicit always: each of its parts needs a scope.
		const bool invariant = body && !tau::get(f).find_top(
			is_future_temporal_quantifier<node>);
		for (tref c : invariant ? get_cnf_wff_clauses<node>(f) : trefs{ f }) {
			if (invariant && !tau::get(c).find_top(is_temporal_quantifier<node>))
				continue;
			if (tref a = tau::get(c).find_top_until(atom, scoped); a) {
				// a guard stands at the scope of the comparison it
				// guards: name that comparison, or the clause without
				// its guards where no comparison is left beside them
				if (reads_ltl_guard_stream<node>(a)) {
					const tref shown =
						without_ltl_guards_for_message<node>(c);
					const tref b = tau::get(shown).find_top_until(atom, scoped);
					a = b ? b : shown;
				}
				r.warning(messages::part_without_temporal_operator,
					{{label::value, truncate_for_message(
						TAU_TO_STR(a))}});
				return r.with_value(true);
			}
		}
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

/**
 * @brief Return true if some `rec_relation` in @p fm has a body that is
 * itself a reference carrying a fixpoint `fallback` clause; a fallback
 * picks an iterate where a fixpoint is evaluated, so it has no meaning
 * on the defining side of a definition. Records a warning naming the
 * offending definition.
 */
template<NodeType node>
result<bool> has_missplaced_fallback(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<bool> r;

	auto missplaced_fallback = [](tref n) {
		// Maybe reject only the same rr
		if (is<node>(n, tau::rec_relation)) {
			return (tt(n) // rec_relation
				| tt::second // body bf/wff
				| tt::first // bf_ref/wff_ref
				| tau::ref
				| tau::fp_fallback | tt::ref) != nullptr;
		};
		return false;
	};

	if (tref rr = tau::get(fm).find_top(missplaced_fallback); rr) {
		r.warning("a fallback has no meaning in the body of a definition",
			{{label::value, truncate_for_message(TAU_TO_STR(rr))}});
		return r.with_value(true);
	}
	return r.with_value(false);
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
	if (invalid_nesting_of_temp_quants<node>(fm)) return r.with_assert_check_value(true);
	TAU_TRY(bool missing, missing_temp_quants<node>(fm));
	if (missing) return r.with_assert_check_value(true);
	TAU_TRY(auto neg_offset, has_negative_offset<node>(fm));
	if (neg_offset) return r.with_assert_check_value(true);
	TAU_TRY(bool misplaced, has_missplaced_fallback<node>(fm));
	return r.with_assert_check_value(misplaced);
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
	const auto& t = tau::get(fm);
	if (!t.has_child()) return fm;

	// Is this a G(body) node? (wff wrapping wff_always)
	if (t.child_is(tau::wff_always)) {
		tref body = tau::trim2(fm); // unwrap wff > wff_always > body

		trefs conjuncts = get_cnf_wff_clauses<node>(body);

		// Recurse into each conjunct; separate G-parts from plain parts
		std::vector<tref> g_parts, plain_parts;
		bool changed = false;
		for (tref c : conjuncts) {
			tref rc = unnest_nested_always<node>(c);
			if (rc != c) changed = true;
			if (tau::get(rc).child_is(tau::wff_always))
				g_parts.push_back(rc);
			else
				plain_parts.push_back(rc);
		}

		if (g_parts.empty()) {
			if (!changed) return fm;
			tref nb = plain_parts[0];
			for (size_t i = 1; i < plain_parts.size(); ++i)
				nb = tau::build_wff_and(nb, plain_parts[i]);
			return tau::build_wff_always(nb);
		}

		tref result;
		if (!plain_parts.empty()) {
			tref pb = plain_parts[0];
			for (size_t i = 1; i < plain_parts.size(); ++i)
				pb = tau::build_wff_and(pb, plain_parts[i]);
			result = tau::build_wff_always(pb);
			for (tref g : g_parts) result = tau::build_wff_and(result, g);
		} else {
			result = g_parts[0];
			for (size_t i = 1; i < g_parts.size(); ++i)
				result = tau::build_wff_and(result, g_parts[i]);
		}
		return result;
	}

	// Do not recurse into ABA comparison nodes (bf_eq, bf_neq, …).
	// Their internal subtrees (BA constants) use a different tree
	// layout; calling get_children()/get() on them causes SIGSEGV.
	if (is_atomic_fm<node>(fm) || t.child_is(tau::bf_interval)) return fm;

	// Recurse into all children of non-comparison, non-G nodes.
	trefs ch = t.get_children();
	bool changed = false;
	trefs new_ch;
	for (tref c : ch) {
		tref rc = unnest_nested_always<node>(c);
		if (rc != c) changed = true;
		new_ch.push_back(rc);
	}
	if (!changed) return fm;
	// Preserve the full node value (including ba_type) with new children.
	return tau::get(t.value, new_ch);
}

/** @internal @copydoc is_future_temporal_quantifier @endinternal */
template <NodeType node>
bool is_future_temporal_quantifier(tref n) {
	using tau = tree<node>;
	return is_temporal_quantifier<node>(n)
		&& !tau::get(n).is(tau::wff_since)
		&& !tau::get(n).is(tau::wff_trigger);
}

// A definition as its head and body: the definitions a formula states and
// those registered.
template <NodeType node>
using call_definitions = std::vector<std::pair<tref, tref>>;

// The definitions of @p all that @p fm calls, directly or through the body
// of another one, by signature: the name and the number of arguments, with
// the same number of offsets or none (a fixpoint call `g(y)` of
// `g[n](x) := ...`). A call is looked for outside the heads of the
// definitions @p fm states, so that a head does not call itself; the body
// of a definition @p fm states counts as a caller (a command that defines
// one).
template <NodeType node>
call_definitions<node> called_definitions(tref fm,
	const call_definitions<node>& all)
{
	using tau = tree<node>;
	call_definitions<node> out;
	trefs parts;
	for (tref n : tau::get(fm).select_top([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::ref) || t.is(tau::rec_relation); }))
		parts.push_back(tau::get(n).is(tau::ref) ? n
			: tau::get(n).second());
	std::vector<bool> taken(all.size(), false);
	for (size_t i = 0; i < parts.size(); ++i)
		for (tref call : tau::get(parts[i]).select_all(is<node, tau::ref>)) {
			const rr_sig k = get_rr_sig<node>(call);
			for (size_t j = 0; j < all.size(); ++j) {
				if (taken[j]) continue;
				const rr_sig h = get_rr_sig<node>(all[j].first);
				if (h.name != k.name || h.arg_arity != k.arg_arity
					|| (h.offset_arity != k.offset_arity
						&& k.offset_arity != 0)) continue;
				taken[j] = true;
				out.push_back(all[j]);
				parts.push_back(all[j].second);
			}
		}
	return out;
}

// The definitions @p fm states (a specification) and the registered ones.
template <NodeType node>
call_definitions<node> stated_and_registered_definitions(tref fm) {
	using tau = tree<node>;
	call_definitions<node> out;
	for (tref d : tau::get(fm).select_all(is<node, tau::rec_relation>))
		if (tref h = tau::get(d)[0].find_top(is<node, tau::ref>); h)
			out.emplace_back(h, tau::get(d)[1].get());
	for (const auto& rule :
		definitions<node>::instance().get_sym_defs())
			if (tref h = unwrap_to_ref<node>(rule.first->get()); h)
				out.emplace_back(h, rule.second->get());
	return out;
}

// Of the definitions @p fm states (a specification) and the registered
// ones, those @p fm calls (called_definitions).
template <NodeType node>
static call_definitions<node> definitions_of_calls(tref fm) {
	using tau = tree<node>;
	if (tau::get(fm).find_top(is<node, tau::ref>) == nullptr) return {};
	return called_definitions<node>(fm,
		stated_and_registered_definitions<node>(fm));
}

// Whether @p c calls, directly or through another definition of @p defs, a
// definition whose body holds a future temporal operator.
template <NodeType node>
static bool calls_future_definition(tref c, const call_definitions<node>& defs)
{
	using tau = tree<node>;
	trefs parts{ c };
	for (size_t i = 0; i < parts.size(); ++i)
		for (tref call : tau::get(parts[i]).select_all(is<node, tau::ref>))
			for (const auto& [head, body] : defs) {
				// as the api matches a call to its definition
				if (!defines_call(get_rr_sig<node>(head),
					get_rr_sig<node>(call))) continue;
				if (std::ranges::find(parts, body) == parts.end())
					parts.push_back(body);
			}
	return std::ranges::any_of(parts, [](tref p) {
		return tau::get(p).find_top(is_future_temporal_quantifier<node>)
			!= nullptr; });
}

// always_of_bare_conjuncts, leaving a conjunct as written when it calls a
// definition of @p defs with a future temporal operator in its body: the call
// is expanded later, and an `always` around it would turn that `F` into `GF`.
template <NodeType node>
static tref always_of_bare_conjuncts_with(tref fm,
	const call_definitions<node>& defs)
{
	using tau = tree<node>;
	trefs conjuncts = get_cnf_wff_clauses<node>(fm);
	bool changed = false;
	for (tref& c : conjuncts) {
		const auto& tc = tau::get(c);
		if (tc.equals_T() || tc.equals_F()
			|| tc.find_top(is_future_temporal_quantifier<node>)
			|| calls_future_definition<node>(c, defs)) continue;
		c = tau::build_wff_always(c);
		changed = true;
	}
	if (!changed) return fm;
	tref out = conjuncts[0];
	for (size_t i = 1; i < conjuncts.size(); ++i)
		out = tau::build_wff_and(out, conjuncts[i]);
	return out;
}

/** @internal @copydoc always_of_bare_conjuncts @endinternal */
template <NodeType node>
tref always_of_bare_conjuncts(tref fm) {
	return always_of_bare_conjuncts_with<node>(fm, {});
}

// A conjunct reads as `always` beside a future temporal one as it does
// alone, so a formula with a future operator gets the `always` of its other
// conjuncts written out before the scoping check. A formula without one
// keeps its spelling: the decision procedures read it as an invariant.
template <NodeType node>
static tref scope_bare_clauses_of_wff(tref fm,
	const call_definitions<node>& defs)
{
	if (!tree<node>::get(fm).find_top(is_future_temporal_quantifier<node>))
		return fm;
	return always_of_bare_conjuncts_with<node>(fm, defs);
}

// scope_bare_clauses_of_wff on each outermost formula of `fm`, which may be
// a command or a specification holding it.
template <NodeType node>
tref scope_bare_clauses(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	subtree_map<node, tref> changes;
	const call_definitions<node> defs = definitions_of_calls<node>(fm);
	// The body of a definition is a wff too, but it acquires its scope at the
	// call site: wrapping its bare conjuncts here would fix them as `G` at
	// every call, even under `F`. select_top does not enter a match, so
	// selecting the definitions as well keeps their bodies out.
	for (tref w : tau::get(fm).select_top(
			is<node>({ tau::wff, tau::rec_relation })))
		if (tau::get(w).is(tau::wff))
			if (tref s = scope_bare_clauses_of_wff<node>(w, defs);
				s != w) changes[w] = s;
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

// fm with the bare conjuncts of a definition body beside a future operator
// written under `always`, for missing_temp_quants: a body gets its scope at
// each call. A formula a command reads, the argument of explicit_valid too,
// is checked as written (no implicit always). A part that no reading scopes
// is still found.
template <NodeType node>
static tref scope_bare_conjuncts_for_check(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::rec_relation>)) return fm;
	const call_definitions<node> defs = definitions_of_calls<node>(fm);
	subtree_map<node, tref> changes;
	for (tref d : tau::get(fm).select_top(is<node, tau::rec_relation>)) {
		// a definition rebuilt as a whole: a body may also stand
		// outside it
		subtree_map<node, tref> body;
		for (tref w : tau::get(d).select_top(is<node, tau::wff>))
			if (tref s = scope_bare_clauses_of_wff<node>(w, defs); s != w)
				body[w] = s;
		if (!body.empty()) changes[d] = rewriter::replace<node>(d, body);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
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
struct quiet_implicit_always {
	quiet_implicit_always() { ++implicit_always_quiet_depth; }
	~quiet_implicit_always() { --implicit_always_quiet_depth; }
	quiet_implicit_always(const quiet_implicit_always&) = delete;
	quiet_implicit_always& operator=(const quiet_implicit_always&) = delete;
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
	// whether c, with the bodies of the definitions it calls, holds a
	// future operator, and whether it reads a stream at a relative step
	auto inspect = [&](tref c, bool& future, bool& current) {
		trefs parts{ c };
		for (size_t i = 0; i < parts.size(); ++i)
			for (tref call : tau::get(parts[i]).select_all(
				is<node, tau::ref>))
				for (tref d : defs) {
					const auto& def = tau::get(d);
					if (!def.is(tau::rec_relation)) continue;
					// the head is a call wrapped in a formula
					// or a term
					tref head = def[0].find_top(is<node, tau::ref>);
					if (!head || !defines_call(get_rr_sig<node>(head),
						get_rr_sig<node>(call))) continue;
					tref body = def[1].get();
					bool seen = false;
					for (tref p : parts) seen = seen || p == body;
					if (!seen) parts.push_back(body);
				}
		for (tref p : parts) {
			future = future || tau::get(p).find_top(
				is_future_temporal_quantifier<node>);
			for (tref v : tau::get(p).select_top(
				is_child<node, tau::io_var>))
					current = current || !is_io_initial<node>(v);
		}
	};
	std::function<void(tref)> walk = [&](tref c) {
		const auto& tc = tau::get(c);
		if (!tc.is(tau::wff) || tc.equals_T() || tc.equals_F()) return;
		bool future = false, current = false;
		inspect(c, future, current);
		if (!future) {
			if (current && std::ranges::find(out, c) == out.end())
				out.push_back(c);
			return;
		}
		if (!tc.has_child()) return;
		const auto& op = tc[0];
		switch (op.value.nt) {
		case tau::wff_and: case tau::wff_or: case tau::wff_neg:
		case tau::wff_imply: case tau::wff_rimply: case tau::wff_equiv:
		case tau::wff_xor: case tau::wff_conditional:
		case tau::wff_parenthesis: case tau::wff_ex: case tau::wff_all:
			for (tref ch : op.children())
				if (tau::get(ch).is(tau::wff)) walk(ch);
			return;
		// a temporal operator, a call: what is below it is in its scope
		default: return;
		}
	};
	walk(fm);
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
		value += (value.empty() ? "" : "; ") + TAU_TO_STR(c);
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

// Whether @p n is a command that decides or runs a specification.
template <NodeType node>
static bool takes_specification(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::sat_cmd) || t.is(tau::unsat_cmd) || t.is(tau::valid_cmd)
		|| t.is(tau::realizable_cmd) || t.is(tau::unrealizable_cmd)
		|| t.is(tau::unrealizable_core_cmd) || t.is(tau::explain_cmd)
		|| t.is(tau::run_cmd) || t.is(tau::ltl_cmd);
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

// Whether each command of the REPL line @p fm runs with definitions other
// than those registered when fm is read: one after a definition command or
// a `reset` of the line. Empty when fm is no line.
template <NodeType node>
static std::vector<bool> runs_with_other_definitions(tref fm) {
	using tau = tree<node>;
	std::vector<bool> other;
	if (!fm || !tau::get(fm).is(tau::cli)) return other;
	bool after = false;
	for (tref c : tau::get(fm).get_children()) {
		other.push_back(after);
		if (tau::get(c).child_is(tau::def_rr_cmd)
			|| tau::get(c).child_is(tau::reset_cmd)) after = true;
	}
	return other;
}

// The specifications of @p fm (input_specifications) whose calls the time
// check of the specification as written (check_spec_time) reads by the
// definitions in force: all of them, but in a REPL line read whole none of
// a command that runs with other definitions than those registered now
// (runs_with_other_definitions), which check_spec_time_written_out reads.
template <NodeType node>
static trefs input_specifications_of_registered(tref fm) {
	using tau = tree<node>;
	const std::vector<bool> other = runs_with_other_definitions<node>(fm);
	if (std::find(other.begin(), other.end(), true) == other.end())
		return input_specifications<node>(fm);
	const trefs commands = tau::get(fm).get_children();
	trefs now;
	for (size_t i = 0; i < commands.size(); ++i)
		if (!other[i]) now.push_back(commands[i]);
	if (now.empty()) return {};
	return input_specifications<node>(tau::get(tau::get(fm).value, now));
}

// The specification @p s, a formula or a specification a command decides
// or runs, with the definitions of @p in_force it calls joined to its own,
// as join_registered_definitions joins the registered ones: the time check
// then reads its calls by them, and joins none registered for a call they
// or its own define.
template <NodeType node>
static tref with_definitions_in_force(tref s, const rewriter::rules& in_force)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const rewriter::rules called =
		registered_definitions_called<node>(s, in_force);
	if (called.empty()) return s;
	const bool spec = tau::get(s).is(tau::spec);
	const tref main = spec ? (tt(s) | tau::main | tau::wff | tt::ref) : s;
	if (!main) return s;
	trefs defs;
	if (spec) defs = tt(s) | tau::definitions || tt::children || tt::refs;
	for (const auto& [head, body] : called)
		defs.push_back(tau::get(tau::rec_relation, head->get(),
			body->get()));
	return tau::get(tau::spec, tau::get(tau::definitions, defs),
		tau::get(tau::main, main));
}

// The time check @p check (check_spec_time) of each specification a
// command of the REPL line @p fm decides or runs (input_specifications),
// read with its calls written out by the definitions in force when the
// command runs (expand_calls_for_check, unscoped): a formula with a call is
// refused as too open exactly when the formula typed with each call
// replaced by its body, at the call site, would be. The check of the
// formula as written reads a call by the definitions registered when the
// line is read, and a definition the line states is registered only when
// its command runs: a body's bare conjunct reading t, which no temporal
// operator at the call binds, is found here. A specification read whole
// (a file) has its definitions expanded by check_spec_time itself, and is
// left to it. A formula with a call left (a fixpoint call, a recursion that
// does not end) is read as written.
//
// The REPL reads each command of a line after the commands before it ran,
// with the definitions they left registered. In a line read whole, a
// command after a definition command or a `reset` runs with other
// definitions than those registered: the check of its specifications as
// written (input_specifications_of_registered leaves them out) is made here,
// with the definitions in force when it runs joined to them
// (with_definitions_in_force). A definition command that may be refused is
// read both run and refused (definitions_in_force).
template <NodeType node>
result<bool> check_spec_time_written_out(tref fm,
	result<bool> (*check)(tref))
{
	using tau = tree<node>;
	result<bool> r;
	if (!fm || !check || !tau::get(fm).is(tau::cli))
		return r.with_value(true);
	const trefs commands = tau::get(fm).get_children();
	const std::vector<bool> other = runs_with_other_definitions<node>(fm);
	// without a call, and with each command run with the definitions
	// registered now, the check as written read fm
	if (!tau::get(fm).find_top(is<node, tau::wff_ref>)
		&& std::find(other.begin(), other.end(), true) == other.end())
			return r.with_value(true);
	// the definitions in force with each definition command run, and
	// whether one may be refused, which is read so too
	bool replaces = false;
	const std::vector<rewriter::rules> run = definitions_in_force<node>(
		commands, true, false, replaces);
	for (const bool refused : { false, true }) {
		if (refused && !replaces) break;
		bool differ = false, unused = false;
		const tref written = expand_calls_for_check<node>(fm, differ,
			false, refused);
		const trefs parts = written ? tau::get(written).get_children()
			: commands;
		const std::vector<rewriter::rules> in_force = refused
			? definitions_in_force<node>(commands, true, true, unused)
			: run;
		for (size_t i = 0; i < commands.size() && i < parts.size(); ++i) {
			// a command written out, as typed so
			if (parts[i] != commands[i])
				for (tref spec : input_specifications<node>(tau::get(
					tau::get(fm).value, trefs{ parts[i] })))
				{
					TAU_TRY([[maybe_unused]] bool bound, check(spec));
				}
			if (!other[i]) continue;
			for (tref spec : input_specifications<node>(tau::get(
				tau::get(fm).value, trefs{ commands[i] })))
			{
				TAU_TRY([[maybe_unused]] bool bound,
					check(with_definitions_in_force<node>(spec,
						in_force[i])));
			}
		}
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
		if (w && tau::get(w).find_top(is_future_temporal_quantifier<node>))
			warn_implicit_always<node>(w, r);
	}
}

/**
 * @internal
 * @brief Evaluate a constant-time constraint (e.g. `t <= 3`) at a concrete
 * time point.
 * @tparam node Tree node type.
 * @param constraint Constraint node comparing `t` against a fixed numeral
 * (`ctn_eq`, `ctn_neq`, `ctn_lt`, `ctn_lteq`, `ctn_gt`, or `ctn_gteq`);
 * must not be null.
 * @param time_point Concrete value substituted for `t`.
 * @return `true` if the constraint holds at `time_point`.
 * @endinternal
 *
 * @par Example
 * For the constraint `t <= 3`, `time_point = 2` evaluates `2 <= 3` and
 * returns `true`; `time_point = 5` evaluates `5 <= 3` and returns `false`.
 */
template <NodeType node>
bool ctn_holds_at(tref constraint, int_t time_point) {
	DBG(assert(constraint != nullptr);)
	using tau = tree<node>;
	using tt = tau::traverser;
	const auto& ctn = tau::get(constraint);
	tt t = ctn();
	int_t condition;
	bool is_left;
	if (ctn[0][0].is(tau::num))
		is_left = true,  condition = get_payload_int<node>(ctn[0][0]);
	else    is_left = false, condition = get_payload_int<node>(ctn[0][1]);

	if (t | tau::ctn_neq) return condition != time_point;
	if (t | tau::ctn_eq)  return condition == time_point;
	if (t | tau::ctn_gteq)
		return is_left ? condition >= time_point : time_point >= condition;
	if (t | tau::ctn_gt)
		return is_left ? condition > time_point : time_point > condition;
	if (t | tau::ctn_lteq)
		return is_left ? condition <= time_point : time_point <= condition;
	if (t | tau::ctn_lt)
		return is_left ? condition < time_point : time_point < condition;
	// The above is exhaustive for the possible children of a constraint;
	// the grammar admits only these kinds, so an unrecognized one is a
	// shape error caught in debug. Return false to keep the caller total.
	DBG(assert(false && "Unrecognized constraint kind");)
	return false;
}

// True when the constant-time constraint holds at some time point from
// @p start on. Each kind is constant past its numeral, so the start, the
// numeral and the point after both decide it.
template <NodeType node>
bool ctn_holds_from(tref constraint, int_t start) {
	const auto& ctn = tree<node>::get(constraint);
	const int_t c = ctn[0][0].is(tree<node>::num)
		? get_payload_int<node>(ctn[0][0])
		: get_payload_int<node>(ctn[0][1]);
	return ctn_holds_at<node>(constraint, start)
		|| (c >= start && ctn_holds_at<node>(constraint, c))
		|| ctn_holds_at<node>(constraint, std::max(start, c) + 1);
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
	std::function<void(tref)> collect = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::constraint)) {
			if (std::ranges::find(ctns, n) == ctns.end())
				ctns.push_back(n);
			return;
		}
		if (t.is(tau::wff_or) && ctns_exclude_one_step<node>(
			t.first(), t.second())) return;
		for (tref c : t.get_children()) collect(c);
	};
	collect(fm);
	for (tref ctn : ctns) if (!ctn_holds_from<node>(ctn, 0))
		r.warning("this time constraint never holds: no step from 0 on "
			"satisfies it",
			{{label::value, truncate_for_message(TAU_TO_STR(ctn))}});
}

// How far ahead the io variable `v` reads: k for `x[t+k]`, else 0.
template <NodeType node>
static int_t forward_offset(tref v) {
	const auto& off = tree<node>::get(io_var_node<node>(v))[1][0];
	return off.is(tree<node>::fwd_shift) ? get_payload_int<node>(off[1]) : 0;
}

// The steps relative to t that @p conjuncts read: the deepest lookback and
// lookahead of their strong reads, then of their weak reads. A read at a
// fixed step is no relative read. Two always bodies of one reach start and
// end at the same steps, under a decision that gives each body its own
// start as under one that merges them.
template <NodeType node>
static std::array<int_t, 4> relative_reach(const trefs& conjuncts) {
	using tau = tree<node>;
	std::array<int_t, 4> reach{};
	for (tref c : conjuncts)
		for (tref v : tau::get(c).select_top(
			is_child<node, tau::io_var>))
		{
			if (is_io_initial<node>(v)) continue;
			const size_t w = is_weak_read<node>(v) ? 2 : 0;
			reach[w] = std::max(reach[w],
				get_io_var_shift<node>(v));
			reach[w + 1] = std::max(reach[w + 1],
				forward_offset<node>(v));
		}
	return reach;
}

/** @internal @copydoc drop_repeated_conjuncts @endinternal */
template <NodeType node>
tref drop_repeated_conjuncts(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	// Joined specifications repeat their clauses: the `&` of two specs
	// that share clauses, and a revision that conjoins an update with the
	// clauses of the spec it keeps. Each copy multiplies the paths the
	// decisions of the spec expand (a DNF over its clauses): the copies of
	// a spec replayed a few times would stall a run.
	auto contains = [](const trefs& v, tref x) {
		return std::ranges::any_of(v, [&](tref y) {
			return tau::subtree_equals(x, y); });
	};
	const trefs clauses = get_cnf_wff_clauses<node>(fm);
	trefs seen, out;
	// The conjuncts of each always body, and their reach once it is asked for:
	// that walks the whole body, and only a conjunct of two bodies asks.
	struct always_body {
		trefs conjuncts;
		std::optional<std::array<int_t, 4>> known = {};
		const std::array<int_t, 4>& reach() {
			if (!known) known = relative_reach<node>(conjuncts);
			return *known;
		}
	};
	std::vector<always_body> bodies;
	bool dropped = false;
	for (tref c : clauses) {
		if (contains(seen, c)) {
			dropped = true;
			continue;
		}
		seen.push_back(c);
		if (!tau::get(c).child_is(tau::wff_always)) {
			out.push_back(c);
			continue;
		}
		const trefs body = get_cnf_wff_clauses<node>(tau::trim2(c));
		trefs uniq;
		for (tref b : body) if (!contains(uniq, b)) uniq.push_back(b);
		always_body own{ uniq };
		trefs rest;
		for (tref b : uniq)
			if (std::ranges::none_of(bodies, [&](always_body& earlier) {
				return contains(earlier.conjuncts, b)
					&& earlier.reach() == own.reach(); }))
				rest.push_back(b);
		// Without the conjuncts an earlier body holds, this body must
		// still read as far: else it would start or end at other steps.
		const trefs& kept = (rest.empty() || rest.size() == uniq.size()
			|| relative_reach<node>(rest) == own.reach()) ? rest : uniq;
		bodies.push_back(std::move(own));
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

template <NodeType node>
static int_t max_forward_offset(tref part) {
	using tau = tree<node>;
	int_t ahead = 0;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>))
		ahead = std::max(ahead, forward_offset<node>(v));
	return ahead;
}

// Whether @p n reads a value that can lie outside a finite trace: a stream
// k steps ahead or at a fixed step k > 0. The guard pass leaves out the
// hidden stream of its own guards (@p guards false).
template <NodeType node>
static bool reads_outside_trace(tref n, bool guards = true) {
	using tau = tree<node>;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
		if (!guards && is_ltl_guard_stream(get_var_name<node>(v))) continue;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		if (off.is(tau::fwd_shift)
			|| (off.is_integer() && off.get_integer() > 0)) return true;
	}
	return false;
}

// Whether the comparison @p n abbreviates the negation of an atomic one, so
// that it is true where the atomic one reads outside the trace and is
// false. `!=` is `!(=)` in every type. On a total order (bv,
// qlt) the atomic relations are `=` and `<`, with `>` its
// converse: `<=`, `>=`, `!<` and `!>` are negations, an interval is a
// conjunction of two, and `!<=` and `!>=` are the strong `>` and `<`. In
// a Boolean algebra (sbf, tau) `<=` is the equation `x & y' = 0`, strong
// like `<`, `>` and `>=`; there the forms written with `!` are negations.
//
// @p types gives the types of the streams of a formula that has none.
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
	if (types) for (tref v : op.select_top(is_child<node, tau::io_var>))
		if (auto it = types->find(get_var_name<node>(v));
			it != types->end() && ordered(it->second)) return true;
	return false;
}

template <NodeType node>
static bool is_negated_comparison(tref n,
	const std::map<std::string, size_t>* types = nullptr)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.has_child()) return false;
	const auto nt = t[0].value.nt;
	if (nt == tau::bf_neq) return true;
	const bool order = nt == tau::bf_lt || nt == tau::bf_nlt
		|| nt == tau::bf_lteq || nt == tau::bf_nlteq
		|| nt == tau::bf_gt || nt == tau::bf_ngt
		|| nt == tau::bf_gteq || nt == tau::bf_ngteq
		|| nt == tau::bf_interval;
	if (!order) return false;
	if (comparison_is_totally_ordered<node>(n, types))
		return nt == tau::bf_lteq || nt == tau::bf_gteq
			|| nt == tau::bf_nlt || nt == tau::bf_ngt
			|| nt == tau::bf_interval;
	return nt == tau::bf_nlt || nt == tau::bf_nlteq
		|| nt == tau::bf_ngt || nt == tau::bf_ngteq;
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

// Whether @p fm holds a constraint guard_reads_outside_trace puts beside a read
// past the end: the hidden stream, or `F([t >= k])` for a fixed read.
template <NodeType node>
static bool has_end_guards(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::io_var))
			return is_ltl_guard_stream(get_var_name<node>(n));
		return t.is(tau::wff) && t.child_is(tau::wff_sometimes)
			&& t[0][0].child_is(tau::constraint)
			&& t[0][0][0][0].is(tau::ctn_gteq); }) != nullptr;
}

// @p fm with every read of the hidden stream of the guards as 1, also under a
// negation or in a normal form that wrote its comparison as `x' != 0`: every step
// it reads exists.
template <NodeType node>
static tref end_guards_held(tref fm) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref b : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& t[0].child_is(tau::io_var)
			&& is_ltl_guard_stream(get_var_name<node>(t.first())); }))
		m[b] = tau::_1(tau::get(b).get_ba_type());
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// How many steps back the read @p v of a stream of the specification reaches:
// k for `x[t-k]`, 0 for any other read. The hidden streams Tau adds have values
// before step 0: a complement predicts an input before it is read.
template <NodeType node>
static int_t lookback_of_trace(tref v) {
	using tau = tree<node>;
	const auto& off = tau::get(io_var_node<node>(v))[1][0];
	return off.is(tau::shift)
		&& !is_engine_hidden_stream_name(get_var_name<node>(v))
			? get_payload_int<node>(off[1]) : 0;
}

// @p n without the weak marks of its reads of an earlier step (`x[t-k*]` to
// `x[t-k]`).
template <NodeType node>
static tref strip_lookback_marks(tref n) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref o : tau::get(n).select_all(is<node, tau::offset>)) {
		const auto& t = tau::get(o);
		if (t.children_size() > 1 && t[1].is(tau::weak_mark)
			&& t[0].is(tau::shift))
			m[o] = tau::get(tau::offset, t.child(0));
	}
	return m.empty() ? n : rewriter::replace<node>(n, m);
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
	return tau::build_wff_and(tau::build_bf_lteq(o.first(), o.second()),
		tau::build_bf_lteq(o.second(), o.third()));
}

// Whether @p n is `a && c` with the condition c of a comparison that
// `overflow off` writes beside it (condition_of_comparison): `x / y = z` has no
// value where y is 0. The condition belongs to the comparison, so it says nothing
// where the comparison is decided by a step that does not exist.
template <NodeType node>
static bool has_condition(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff) && t.child_is(tau::wff_and)
		&& is_condition_of_comparison<node>(t[0].second());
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
		trefs reads;
		size_t scope;
	};
	std::vector<value> values; // of the names in scope, the innermost last
	size_t scopes = 0;

	static bool uses(tref n, const std::string& name) {
		return tau::get(n).find_top([&name](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::variable) && !t.child_is(tau::io_var)
				&& get_var_name<node>(x) == name; }) != nullptr;
	}
	// The reads of the comparison, or of the formula of a value, @p n.
	trefs of(tref n) const {
		trefs out = tau::get(n).select_top(is_child<node, tau::io_var>);
		for (const value& v : values) if (!v.reads.empty() && uses(n, v.name))
			out.insert(out.end(), v.reads.begin(), v.reads.end());
		return out;
	}
	bool uses_a_read(tref n) const {
		return std::ranges::any_of(values, [n](const value& v) {
			return !v.reads.empty() && uses(n, v.name); });
	}
	// Opens the scope of the name that @p n binds (names_operator_value).
	void open(tref n) {
		const auto& q = tau::get(n)[0];
		trefs reads = of(tau::get(q.second())[0].first());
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
	auto reads_of = [](tref n) {
		return tau::get(n).select_top(is_child<node, tau::io_var>); };
	const trefs needed = reads_of(condition);
	std::erase_if(parts, [&](tref p) {
		const trefs reads = reads_of(p);
		return !std::ranges::all_of(needed, [&](tref v) {
			return std::ranges::any_of(reads, [&](tref w) {
				return tau::subtree_equals(v, w); }); });
	});
	if (parts.empty()) parts = { condition };
	return parts;
}

// Whether the comparison @p n can read outside a finite trace, at its end or,
// with a read of an earlier step, at its start.
template <NodeType node>
static bool reads_other_steps(tref n) {
	using tau = tree<node>;
	if (reads_outside_trace<node>(n, false)) return true;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
		if (lookback_of_trace<node>(v) > 0) return true;
	return false;
}

// The steps known to exist where a formula is asked: t-from, t+ahead and the
// fixed step `fixed`, and with each those between it and step t or step 0.
struct known_steps {
	int_t from = 0, ahead = 0, fixed = 0;
	auto operator<=>(const known_steps&) const = default;
	void also(const known_steps& k) {
		from = std::max(from, k.from);
		ahead = std::max(ahead, k.ahead);
		fixed = std::max(fixed, k.fixed);
	}
};

// The steps that exist where @p n has the value @p value: elsewhere `n && a` is
// false (@p value true) and `n || a` is true (false), whatever a says. Told by
// time constraints, by `F [t >= k]` and by the hidden stream of
// guard_reads_outside_trace. @p found keeps the answers: a formula whose parts
// share subformulas has many more paths than nodes.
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
		const auto& op = tau::get(c)[0];
		if (op.children_size() != 2) return known;
		const int_t k = get_payload_int<node>(
			op[0].is(tau::num) ? op[0] : op[1]);
		if (k == std::numeric_limits<int_t>::max()) return known;
		for (int_t s : { int_t{ 0 }, k, k + 1 })
			if (ctn_holds_at<node>(c, s) == value)
				return known.from = s, known;
		return known;
	}
	if (value && t.child_is(tau::wff_sometimes)
		&& t[0][0].child_is(tau::constraint))
	{
		const auto& op = t[0][0][0][0];
		if (op.is(tau::ctn_gteq) && op.children_size() == 2
			&& op[1].is(tau::num))
				known.fixed = get_payload_int<node>(op[1]);
		return known;
	}
	if (!is_atomic_fm<node>(n)) return known;
	known_steps read;
	const trefs reads = t.select_top(is_child<node, tau::io_var>);
	for (tref v : reads) {
		if (!is_ltl_guard_stream(get_var_name<node>(v))) return known;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		if (off.is(tau::fwd_shift)) read.ahead = std::max(read.ahead,
			get_payload_int<node>(off[1]));
		else if (off.is_integer()) read.fixed = std::max(read.fixed,
			static_cast<int_t>(off.get_integer()));
	}
	if (reads.empty()) return known;
	// the value the comparison has where the hidden stream is 1
	use_hooks_guard<node> hooks_on(true);
	const auto& held = tau::get(tau::reget(end_guards_held<node>(n)));
	return (value ? held.equals_T() : held.equals_F()) ? read : known;
}

// The first since or trigger in @p fm with a read of a later step `x[t+k]`
// inside, nullptr when there is none.
template <NodeType node>
static tref past_reads_ahead(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
			&& t.find_top(is<node, tau::fwd_shift>); });
}

// @p fm over finite traces, where an atomic comparison (`=`, `<`, `<=`,
// `>`, `>=`) is false where it reads outside the trace, a starred read
// makes it true there, and a negated one (`!=`, `!<`, ...) is its
// negation. Every comparison that can read outside the trace is guarded, so that
// its value there stays whatever the hooks and the normalizer make of it: a forward
// read `x[t+d]` by `o__ltl_alive[t+d] = 1` (a hidden stream, 1 at every
// step of the trace), a fixed read `x[k]` under a future operator by
// `F([t >= k])` (the trace reaches step k: a formula, so the system
// chooses the end as it plays, and quicker to decide beside a since than
// the fixed read of the hidden stream), elsewhere by `o__ltl_alive[k] = 1`
// (a formula under no temporal operator takes no time constraint, and the
// engine reads no future operator inside a past one).
// An atomic comparison A becomes `E && (W -> A')`, a negated one
// `!E || (W && A')`, E the plain reads' guard, W the starred reads', A'
// the comparison (as the hooks fold it, where they keep its operator and
// its reads).
//
// So is one inside S, T, O and H. A read of a fixed step stood there without its
// guard, unless a fold was in sight here, since ltlsynt does not end on some
// games with it. But nothing here can foresee what a normal form writes: over
// one bit it has `x = 0` for `x != 1`, which is false past the end, where the
// first is true. The direct fixpoint route decides these games with the guard
// as fast as without it, in 0.3 s or less. With `ltl-fixpoint-route off`, 14 of
// the 16 questions of this kind in the tests take no longer either; two over
// bv[2] take 19 s for 10 s and more than 45 s for 1 s.
//
// A step before 0 is outside the trace too. A read `x[t-k]` says that there is
// a step t-k, so its guard is the time constraint `[t >= k]`, inside a past
// operator as well. Every statement is asked from step 0 on: no clause starts
// later for its lookback (body_max_lookback), so with the guards the values
// before step 0 are data no truth value depends on, whatever is folded. A
// comparison that the time constraints beside it keep from the steps below k
// (`[t > 0] -> o1[t] = o1[t-1]`) needs no guard, and a formula read twice gets
// none twice. The formulas in @p over_infinite are read over infinite traces,
// where the start at step 0 covers these reads (start_reads_at_zero).
//
// Comparisons inside a constant are data, not reads of the trace, and so are
// those of the hidden stream of these guards, as in a result read again. An order
// of `int[n]` or `float[e,p]` is guarded before it is written over the bits
// (comparisons_over_finite): there it is several comparisons, some of them
// negated, or folded to another one, and guarded so `o1[t-1] < 1.0` would be true
// at step 0. A formula that calls a definition waits for its body: an argument
// and the body read as one comparison (`p(o1[t-1])` with `p(x) := x = x`).
template <NodeType node>
result<tref> guard_reads_outside_trace(tref fm, const trace_guards<node>& g) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || reads_as_written) return r.with_value(fm);
	use_hooks_guard<node> hooks_off(false);
	// what is no formula read now: a constant, a formula whose reads are
	// values, a definition, a formula that waits for one
	std::set<tref> calling;
	if (!g.with_calls)
		for (tref w : tau::get(fm).select_top(is<node, tau::wff>))
			if (calls_definition<node>(w)) calling.insert(w);
	auto left_alone = [&calling](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::ba_constant) || t.is(tau::rec_relation)
			|| asks_values<node>(n) || calling.contains(n);
	};
	// an interval is two comparisons, each decided by its own reads:
	// `1 <= o1[t] <= o2[t+1]` asks `1 <= o1[t]` at the last step too
	auto lowers = [](tref n) {
		return tau::get(n).find_top(pack_lowers<node>) != nullptr; };
	comparison_reads<node> reads;
	auto halves = [&](tref n) -> tref {
		if (!tau::get(n).child_is(tau::bf_interval)
			|| (g.lowered_only && !lowers(n))
			|| !(reads_other_steps<node>(n) || reads.uses_a_read(n)))
				return nullptr;
		return comparisons_of_interval<node>(n);
	};
	auto negated = [&g](tref c) {
		return is_negated_comparison<node>(c, g.types); };
	// the first comparison that can not be guarded any more
	tref refused = nullptr;
	const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
	auto alive_at = [&](tref off) {
		return tau::build_bf_eq(build_io_var_at<node>(
			node::output_variable(),
			build_var_name<node>(ltl_alive_stream), off, type),
			build_bf_t_type<node>(type));
	};
	auto step_from = [](typename node::type shift, int_t k,
		const std::string& tv)
	{
		return tau::get(shift, build_variable<node>(tv,
			get_ba_type_id<node>(nat_type<node>())),
			tau::get_num(static_cast<size_t>(k)));
	};
	auto alive = [&](int_t k, bool fixed, const std::string& tv) {
		return alive_at(fixed ? tau::get_integer(k)
			: step_from(tau::fwd_shift, k, tv));
	};
	// step k exists: the trace reaches it, F([t >= k]), true from step k
	// on and before it whether the trace gets there. A formula, not an
	// output: an output would make the system say at step 0 where the
	// trace ends, before the inputs it may end it on.
	auto has = [](int_t k, const std::string& tv) {
		return tau::build_wff_sometimes(tau::build_wff_ctn_gteq(
			tau::get(tau::ctnvar, tv),
			tau::get_num(static_cast<uint64_t>(k))));
	};
	auto join = [](tref a, tref b) {
		return a ? tau::build_wff_and(a, b) : b; };
	auto outside = [](const auto& off) {
		return off.is(tau::fwd_shift)
			|| (off.is_integer() && off.get_integer() > 0);
	};
	// the reads of @p c that can lie outside the trace, by text
	auto outside_reads = [&](tref c) {
		std::set<std::string> out;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
			const auto& off = tau::get(io_var_node<node>(v))[1][0];
			if (outside(off)) out.insert(get_var_name<node>(v) + "["
				+ TAU_TO_STR(off.get()) + "]");
		}
		return out;
	};
	// The form of the comparison @p c, whose place says how step k is guarded:
	// where an occurrence stands: 0 under no temporal operator, 1 under a
	// future one (outside past operators), 2 inside S, T, O or H
	//
	// `[t >= k]` and `[t < k]`: step t-k exists, and it does not
	auto since = [&](int_t k, const std::string& tv) {
		return tau::build_wff_ctn_gteq(tau::get(tau::ctnvar, tv),
			tau::get_num(static_cast<uint64_t>(k)));
	};
	auto before = [&](int_t k, const std::string& tv) {
		return tau::build_wff_ctn_lt(tau::get(tau::ctnvar, tv),
			tau::get_num(static_cast<uint64_t>(k)));
	};
	// @p res, which stands for a comparison, from step k on: before it the
	// comparison is false for a plain read and true for a starred one, and the
	// other way round when it is @p negative (is_negated_comparison)
	auto from_start = [&](bool negative, tref res, int_t k, bool weak,
		const std::string& tv)
	{
		if (k <= 0) return res;
		return weak != negative
			? tau::build_wff_or(before(k, tv), res)
			: tau::build_wff_and(since(k, tv), res);
	};
	// @p known: the steps that exist wherever the comparison is asked
	std::map<std::tuple<tref, int, known_steps, size_t>, tref> forms;
	auto form = [&](tref c, int ctx, const known_steps& known) -> tref {
		// the comparison itself where c names operator values for it
		const tref named = named_comparison<node>(c);
		const bool negative = negated(named ? named : c);
		// how far back and ahead the plain and the starred reads reach, and
		// their last fixed step
		int_t bs = 0, bw = 0, ds = 0, dw = 0, ks = 0, kw = 0;
		bool starred = false;
		std::string tv = "t";
		for (tref v : reads.of(c)) {
			if (is_ltl_guard_stream(get_var_name<node>(v))) continue;
			const auto& off = tau::get(io_var_node<node>(v))[1][0];
			const bool weak = is_weak_read<node>(v);
			auto reach = [&](int_t& plain, int_t& star, int_t k) {
				int_t& d = weak ? star : plain;
				d = std::max(d, k);
				starred = starred || weak;
			};
			if (const int_t k = lookback_of_trace<node>(v); k > 0)
				reach(bs, bw, k);
			else if (off.is(tau::fwd_shift))
				reach(ds, dw, get_payload_int<node>(off[1]));
			else if (off.is_integer() && off.get_integer() > 0)
				reach(ks, kw, static_cast<int_t>(off.get_integer()));
			else continue;
			if (!off.is_integer()) tv = get_var_name<node>(off.first());
		}
		// A step that exists needs no constraint, nor does a starred read
		// whose step exists wherever those of the plain ones do.
		auto open = [](int_t& plain, int_t& star, int_t k) {
			if (star <= std::max(plain, k)) star = 0;
			if (plain <= k) plain = 0;
		};
		open(bs, bw, known.from);
		open(ds, dw, known.ahead);
		open(ks, kw, known.fixed);
		// Asked for the reads before step 0 alone. A plain read decides before
		// a starred one, whichever way out of the trace each reads: where a
		// starred one looks back beside a plain one past the end that has no
		// guard yet, both wait for the pass that guards both.
		if (!g.past_end) {
			if (bw > 0 && (ds > 0 || ks > 0)) return c;
			ds = dw = ks = kw = 0;
		}
		const bool outside = ds > 0 || dw > 0 || ks > 0 || kw > 0;
		// with nothing left to decide, the marks of the values go too
		auto unmarked = [&](tref x) {
			if (!g.past_end) return strip_lookback_marks<node>(x);
			x = strip_weak_marks<node>(x);
			return named ? conditions_unmarked<node>(x) : x;
		};
		if (!outside && bs == 0 && bw == 0)
			return starred || named ? unmarked(c) : c;
		if (!refused && g.refuse_orders_over_bits
			&& pack_is_lowered_comparison<node>(named ? named : c))
				refused = c;
		const std::tuple key{ c, ctx, known, reads.scope() };
		if (auto it = forms.find(key); it != forms.end())
			return it->second;
		if (!outside) {
			tref res = from_start(negative, unmarked(c), bw, true, tv);
			return forms[key] = from_start(negative, res, bs, false, tv);
		}
		tref folded;
		if (named) folded = unmarked(c);
		else {
			use_hooks_guard<node> hooks_on(true);
			folded = tau::reget(strip_weak_marks<node>(c));
		}
		// the hooks may fold the comparison (`x = x` to T), write it as
		// the negation of its complement (`x >= y` as `!(x < y)` on a
		// total order) or drop some of its reads (`o1[t+2] * 0 =
		// o2[t+1]` to `o2[t+1] = 0`)
		const bool kept = !named && reads_outside_trace<node>(folded, false)
			&& tau::get(folded).has_child() && tau::get(c).has_child()
			&& tau::get(folded)[0].value.nt == tau::get(c)[0].value.nt
			&& outside_reads(folded)
				== outside_reads(strip_weak_marks<node>(c));
		if (kept) folded = strip_weak_marks<node>(c);
		tref plain_guard = nullptr, weak_guard = nullptr;
		if (ds > 0) plain_guard = join(plain_guard, alive(ds, false, tv));
		if (ks > 0) plain_guard = join(plain_guard,
			ctx == 1 ? has(ks, tv) : alive(ks, true, tv));
		if (dw > 0) weak_guard = join(weak_guard, alive(dw, false, tv));
		if (kw > 0) weak_guard = join(weak_guard,
			ctx == 1 ? has(kw, tv) : alive(kw, true, tv));
		// of several reads in one comparison the plain ones decide
		// first, whichever way out of the trace they read
		if (bs > 0) plain_guard = join(plain_guard, since(bs, tv));
		if (bw > 0) weak_guard = join(weak_guard, since(bw, tv));
		tref res = folded;
		if (!negative) {
			if (weak_guard) res = tau::build_wff_or(
				tau::build_wff_neg(weak_guard), res);
			if (plain_guard) res = tau::build_wff_and(plain_guard, res);
		} else {
			if (weak_guard) res = tau::build_wff_and(weak_guard, res);
			if (plain_guard) res = tau::build_wff_or(
				tau::build_wff_neg(plain_guard), res);
		}
		return forms[key] = res;
	};
	// by occurrence: one comparison can stand inside and outside a since
	auto is_past = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && (t.child_is(tau::wff_since)
			|| t.child_is(tau::wff_trigger) || t.child_is(tau::wff_once)
			|| t.child_is(tau::wff_historically));
	};
	auto is_future = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && (t.child_is(tau::wff_always)
			|| t.child_is(tau::wff_sometimes)
			|| t.child_is(tau::wff_until)
			|| t.child_is(tau::wff_weak_until)
			|| t.child_is(tau::wff_release));
	};
	// A condition of `overflow off` or the definition of an operator value
	// is asked only where all steps of its reads exist.
	auto condition_where = [&](const trefs& of, tref c, int ctx,
		const known_steps& known)
	{
		tref asked = condition_of_comparison<node>(
			strip_weak_marks<node>(c), false);
		known_steps read;
		std::string tv = "t";
		for (tref v : of) {
			const auto& off = tau::get(io_var_node<node>(v))[1][0];
			if (!off.is_integer()) tv = get_var_name<node>(off.first());
			read.from = std::max(read.from, lookback_of_trace<node>(v));
			if (!g.past_end) continue;
			if (off.is(tau::fwd_shift)) read.ahead = std::max(read.ahead,
				get_payload_int<node>(off[1]));
			else if (off.is_integer()) read.fixed = std::max(read.fixed,
				static_cast<int_t>(off.get_integer()));
		}
		tref exist = nullptr;
		if (read.ahead > known.ahead) exist = alive(read.ahead, false, tv);
		if (read.fixed > known.fixed) exist = join(exist, ctx == 1
			? has(read.fixed, tv) : alive(read.fixed, true, tv));
		if (read.from > known.from) exist = join(exist, since(read.from, tv));
		return exist ? tau::build_wff_or(tau::build_wff_neg(exist), asked)
			: asked;
	};
	// the condition @p c beside @p a: it is asked where the steps exist that
	// the comparison it belongs to reads
	auto condition = [&](tref a, tref c, int ctx, const known_steps& known) {
		tref out = nullptr;
		for (tref p : comparisons_with_condition<node>(a, c))
			out = join(out, condition_where(reads.of(p), c, ctx, known));
		return out;
	};
	std::map<std::tuple<tref, int, known_steps, size_t>, tref> done;
	std::map<std::pair<tref, bool>, known_steps> found;
	std::function<tref(tref, int, known_steps)> rebuild = [&](tref n,
		int ctx, known_steps known) -> tref
	{
		const auto& t = tau::get(n);
		if (t.is(tau::bf) || left_alone(n)) return n;
		constexpr int_t all = std::numeric_limits<int_t>::max();
		if (g.over_infinite && g.over_infinite->contains(n))
			known = { all, all, all };
		if (tref both = halves(n)) return rebuild(both, ctx, known);
		if (is_read_comparison<node>(n) || named_comparison<node>(n))
			return g.lowered_only && !lowers(n)
				? n : form(n, ctx, known);
		const std::tuple key{ n, ctx, known, reads.scope() };
		if (auto it = done.find(key); it != done.end()) return it->second;
		if (names_operator_value<node>(n)) {
			const auto& both = tau::get(t[0].second())[0];
			tref says = both.first(), a = both.second();
			// while some reads wait for another pass, so does the mark
			const bool waits = g.lowered_only || !g.past_end;
			// Where a step is missing no use needs a value. The definition
			// itself must impose nothing there, also when read again.
			if (!waits) says = condition_where(reads.of(says),
				conditions_unmarked<node>(says), ctx, known);
			reads.open(n);
			tref x = rebuild(a, ctx, known);
			reads.close();
			return done[key] = waits && x == a ? n
				: with_operator_value<node>(n, says, x, waits);
		}
		if (has_condition<node>(n)) {
			tref a = t[0].first(), c = t[0].second();
			tref x = rebuild(a, ctx, known);
			return done[key] = g.lowered_only && x == a
				? n : tau::build_wff_and(x,
					condition(a, c, ctx, known));
		}
		const int p = ctx == 2 || is_past(n) ? 2
			: ctx == 1 || is_future(n) ? 1 : 0;
		// a temporal operator asks its operands at other steps, a past one
		// at earlier ones too
		known_steps below = known;
		if (is_past(n) && known.from != all) below.from = 0;
		if ((is_past(n) || is_future(n)) && known.ahead != all)
			below.ahead = 0;
		trefs ch = t.get_children();
		std::vector<known_steps> asked(ch.size(), below);
		if (t.is(tau::wff) && t.has_child()
			&& (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)))
		{
			below.also(steps_known<node>(n, t.child_is(tau::wff_and),
				found));
			asked.assign(ch.size(), below);
		} else if (t.is(tau::wff_imply) || t.is(tau::wff_rimply)) {
			// `a -> b` is `!a || b`, `b <- a` the same
			const size_t a = t.is(tau::wff_imply) ? 0 : 1;
			asked[1 - a].also(steps_known<node>(ch[a], true, found));
			asked[a].also(steps_known<node>(ch[1 - a], false, found));
		}
		bool changed = false;
		for (size_t i = 0; i < ch.size(); ++i) {
			tref y = rebuild(ch[i], p, asked[i]);
			changed = changed || y != ch[i];
			ch[i] = y;
		}
		tref out = changed ? tau::get(t.value, ch) : n;
		return done[key] = out;
	};
	tref out = rebuild(fm, 0, {});
	if (refused) return r.with_error(code::unsupported_operation,
		std::string(order_over_bits_message),
		{{label::value, truncate_for_message(TAU_TO_STR(refused))}});
	return r.with_value(out);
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
	return fm && ltl_finite_routing() && !reads_as_written
		&& (tau::get(fm).find_top(is<node, tau::rec_relation>)
			|| calls_definition<node>(fm));
}

// @p fm, built with the hooks off, with the types the hooks give: a node without a
// type takes that of its first child with one (tree::get). Nothing is folded. An
// argument of a call without its type matches no head whose parameter has one.
template <NodeType node>
static tref typed_by_operands(tref fm) {
	using tau = tree<node>;
	auto typed = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.get_ba_type() || t.is(tau::wff) || t.is(tau::ref_args)
			|| t.is(tau::fp_fallback)) return n;
		for (tref c : t.children())
			if (const size_t type = tau::get(c).get_ba_type(); type)
				return t.replace_value(t.value.ba_retype(type));
		return n;
	};
	use_hooks_guard<node> hooks_off(false);
	return post_order<node>(fm).apply_unique(typed);
}

/** @internal @copydoc reget_read_now @endinternal */
template <NodeType node>
tref reget_read_now(tref fm) {
	using tau = tree<node>;
	if (!waits_for_expansion<node>(fm)) return tau::reget(fm);
	subtree_map<node, tref> m;
	for (tref w : tau::get(fm).select_top(is<node>({
		tau::wff, tau::rec_relation })))
			if (!waits_for_expansion<node>(w))
				if (tref x = tau::reget(w); x != w) m[w] = x;
	use_hooks_guard<node> hooks_off(false);
	return typed_by_operands<node>(m.empty() ? fm
		: rewriter::replace<node>(fm, m));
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
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
			back = std::max(back, lookback_of_trace<node>(v));
		return back;
	};
	// `[t >= k]` (@p op) or `[t < k]` with k up to @p back
	auto decided = [](tref n, typename node::type op, int_t back) {
		if (!tau::get(n).child_is(tau::constraint)) return false;
		const auto& c = tau::get(tau::get(n).first())[0];
		return c.is(op) && c.children_size() == 2 && c[1].is(tau::num)
			&& get_payload_int<node>(c[1]) <= back;
	};
	auto held = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff)) return n;
		const bool all = t.child_is(tau::wff_and);
		if (!all && !t.child_is(tau::wff_or)) return n;
		const trefs parts = all ? get_cnf_wff_clauses<node>(n)
			: get_dnf_wff_clauses<node>(n);
		if (std::ranges::none_of(parts, [](tref p) {
			return tau::get(p).child_is(tau::constraint); })) return n;
		int_t back = 0;
		for (tref p : parts) back = std::max(back, lookback(p));
		trefs kept;
		for (tref p : parts)
			if (!decided(p, all ? tau::ctn_gteq : tau::ctn_lt, back))
				kept.push_back(p);
		if (kept.size() == parts.size()) return n;
		return all ? tau::build_wff_and(kept) : tau::build_wff_or(kept);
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

// The reads warn_reads_outside_trace has named in the command being run, so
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

// Warns, through @p r, of each plain read in @p fm that can fall outside a
// finite trace where a missing value decides the answer: a forward read
// (`x[t+1]`, false at the last step) or a fixed read past step 0 (`x[5]`,
// false on a shorter trace) in an atomic comparison asked positively in a
// universal position. A position is universal when the innermost temporal
// operator around it asks it at every step it reaches: under `G` or `H`,
// under `F` or `O` negated, on the left of `U`, `W` and `S`, on the right
// of `R` and `T` (and their duals under a negation). A comparison asked
// negatively, or a negated one (`!=`, ...), is true where the value is
// missing and decides nothing. No warning under an existential position
// (`F`), for a starred read, or on infinite traces. @p lookbacks also
// warns of a plain lookback (`x[t-1]`, false at step 0) that no clock
// guards: `[t >= k] && ...`, `[t > 0] -> ...` or `[t < k] || ...`
// (guard_reads_outside_trace).
template <NodeType node, typename R>
void warn_reads_outside_trace(tref fm, R& r, bool past_end,
	bool lookbacks)
{
	using tau = tree<node>;
	if (!fm || (!past_end && !lookbacks)) return;
	// a formula already guarded was named when it was read; its comparisons
	// have lost their stars since
	if (has_end_guards<node>(fm)) return;
	// A formula passes here more than once (the parser, the api's
	// inference, a decision): each read is named once per command.
	auto& warned = finite_trace_warned();
	if (warned.size() > 4096) warned.clear();
	// the step from which the time constraint @p n holds (`[t >= k]`,
	// `[t > k-1]`), or, with @p below, the step before which it holds
	// (`[t < k]`, `[t <= k-1]`); -1 for any other formula
	auto clock_of = [](tref n, bool below = false) -> int_t {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.child_is(tau::constraint)) return -1;
		const auto& op = t[0][0];
		if (!op[0].is(tau::ctnvar) || !op[1].is(tau::num)) return -1;
		const int_t k = get_payload_int<node>(op[1]);
		if (!below) return op.is(tau::ctn_gteq) ? k
			: op.is(tau::ctn_gt) ? k + 1 : -1;
		return op.is(tau::ctn_lt) ? k : op.is(tau::ctn_lteq) ? k + 1 : -1;
	};
	comparison_reads<node> reads;
	auto read = [&](tref c, int_t guarded) {
		for (tref v : reads.of(c)) {
			if (is_weak_read<node>(v)
				|| is_ltl_guard_stream(get_var_name<node>(v))) continue;
			const auto& off = tau::get(io_var_node<node>(v))[1][0];
			std::string why;
			if (past_end && off.is(tau::fwd_shift))
				why = "reads past the end of a finite trace at its "
					"last steps, where the comparison is false; "
					"a starred read (x[t+k*]) is true there";
			else if (past_end && off.is_integer()
				&& off.get_integer() > 0)
				why = "reads a step a shorter finite trace does not "
					"have, where the comparison is false; a starred "
					"read (x[k*]) is true there";
			else if (lookbacks
				&& lookback_of_trace<node>(v) > std::max(guarded, int_t{ 0 }))
				why = "reads before step 0 at its first steps, where "
					"the comparison is false; a starred read "
					"(x[t-k*]) is true there, or guard it with a "
					"clock ([t > 0] -> ...)";
			if (why.empty()) continue;
			const std::string s = TAU_TO_STR(v);
			// one per stream and offset, whatever type it is printed with
			const std::string key = get_var_name<node>(v) + "["
				+ TAU_TO_STR(io_var_node<node>(v)) + "]" + why;
			if (!warned.insert(key).second) continue;
			r.warning(s + " is asked at every step here and " + why,
				{{label::value, truncate_for_message(
					TAU_TO_STR(c))}});
		}
	};
	// pos: the polarity; uni: whether the innermost temporal operator
	// makes the position universal; guarded: the clock of the
	// conjunction around it
	std::function<void(tref, bool, bool, int_t)> walk =
		[&](tref n, bool pos, bool uni, int_t guarded)
	{
		const auto& t = tau::get(n);
		if (t.is(tau::bf) || !t.has_child()) return;
		if (t.is(tau::ba_constant) || asks_values<node>(n)) return;
		if (names_operator_value<node>(n)) {
			reads.open(n);
			walk(tau::get(t[0].second())[0].second(), pos, uni, guarded);
			reads.close();
			return;
		}
		if (is_read_comparison<node>(n)) {
			// asked positively as an atomic relation: false where
			// a value is missing
			if (uni && pos != is_negated_comparison<node>(n))
				read(n, guarded);
			return;
		}
		if (!t.is(tau::wff)) {
			for (size_t i = 0; i < t.children_size(); ++i)
				walk(t.child(i), pos, uni, guarded);
			return;
		}
		const auto& op = t[0];
		const auto nt = op.value.nt;
		auto sub = [&](size_t i, bool p, bool u, int_t g) {
			walk(op.child(i), p, u, g); };
		switch (nt) {
		case tau::wff_neg: sub(0, !pos, uni, 0); return;
		case tau::wff_and: {
			int_t g = guarded;
			for (size_t i = 0; i < 2; ++i)
				g = std::max(g, clock_of(op.child(i)));
			sub(0, pos, uni, g); sub(1, pos, uni, g); return;
		}
		case tau::wff_or: {
			// [t < k] || A asks A from step k on
			int_t g = guarded;
			for (size_t i = 0; i < 2; ++i)
				g = std::max(g, clock_of(op.child(i), true));
			sub(0, pos, uni, g); sub(1, pos, uni, g); return;
		}
		case tau::wff_imply: {
			// [t > 0] -> A guards A
			const int_t g = clock_of(op.child(0));
			sub(0, !pos, uni, 0); sub(1, pos, uni, std::max(g, 0));
			return;
		}
		case tau::wff_equiv: case tau::wff_xor:
			for (size_t i = 0; i < 2; ++i) {
				sub(i, pos, uni, 0); sub(i, !pos, uni, 0); }
			return;
		case tau::wff_always: case tau::wff_historically:
			sub(0, pos, pos, 0); return;
		case tau::wff_sometimes: case tau::wff_once:
			sub(0, pos, !pos, 0); return;
		case tau::wff_until: case tau::wff_weak_until: case tau::wff_since:
			sub(0, pos, pos, 0); sub(1, pos, !pos, 0); return;
		case tau::wff_release: case tau::wff_trigger:
			sub(0, pos, !pos, 0); sub(1, pos, pos, 0); return;
		default:
			for (size_t i = 0; i < op.children_size(); ++i)
				sub(i, pos, uni, 0);
			return;
		}
	};
	// no implicit always: a part outside every temporal operator is read
	// at step 0 only
	for (tref w : tau::get(fm).select_top(is<node, tau::wff>))
		walk(w, true, false, 0);
}

// How far ahead `part` reads, plainly and weakly: a plain read past the end
// of a finite trace makes its comparison false, a weak one true.
template <NodeType node>
static std::pair<int_t, int_t> forward_reach(tref part) {
	using tau = tree<node>;
	int_t strong = 0, weak = 0;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>)) {
		const int_t k = forward_offset<node>(v);
		(is_weak_read<node>(v) ? weak : strong)
			= std::max(is_weak_read<node>(v) ? weak : strong, k);
	}
	return { strong, weak };
}

// Adds to @p m each time constraint of @p part with its numbers @p delta later.
template <NodeType node>
static void constraints_later(tref part, int_t delta, subtree_map<node, tref>& m) {
	using tau = tree<node>;
	for (tref c : tau::get(part).select_top(is<node, tau::constraint>)) {
		const auto& op = tau::get(c)[0];
		trefs ch;
		for (size_t i = 0; i < op.children_size(); ++i) {
			tref x = op.child(i);
			ch.push_back(tau::get(x).is(tau::num) ? tau::get_num(
				static_cast<size_t>(get_payload_int<node>(tau::get(x))
					+ delta)) : x);
		}
		m[c] = tau::get(tau::constraint, tau::get(op.get_type(), ch));
	}
}

// `part` read `delta` steps later: every relative io variable reads `delta`
// steps further back, `x[t+k]` becoming `x[t-(delta-k)]`, and every time
// constraint's numeral grows by `delta`. Fixed positions are kept.
//
// Only the step of a read changes: its time variable is the read's own
// node, spelled as it was. The parser and type inference leave the time
// variable of every offset untyped, while build_io_time_offset types it
// nat, and io variables are compared as whole trees (when atoms are merged
// or interned and when pairs of atoms are checked for consistency): a
// delayed `o1[t+1]` built as `o1[t:nat]` would be another variable than the
// formula's `o1[t]`, as a fixed position moved to step t or a held copy's
// definition reads it, and a contradiction between them would be missed.
// A read built with the nat time variable (such as the guard of a read past
// the end of a finite trace) keeps it, and so stays the variable that its
// definition reads.
template <NodeType node>
tref delay_part(tref part, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		const bool shifted = off.is(tau::shift) || off.is(tau::fwd_shift);
		const int_t back = off.is(tau::shift) ? get_io_shift<node>(v)
			: -forward_offset<node>(v);
		tref tv = shifted ? off.first() : off.get();
		const size_t sh = static_cast<size_t>(back + delta);
		m[v] = io_var_read_at<node>(v, sh == 0 ? tv
			: tau::get(tau::shift, tv, tau::get_num(sh)));
	}
	constraints_later<node>(part, delta, m);
	return m.empty() ? part : rewriter::replace<node>(part, m);
}

// The part @p part on a clock that starts @p delta steps later: its time constraints
// and the steps it reads by their number move, and a read of its own step or of one
// before it stays.
template <NodeType node>
static tref on_later_clock(tref part, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v)) m[v] = io_var_read_at<node>(v,
			tau::get_integer(get_io_time_point<node>(v) + delta));
	constraints_later<node>(part, delta, m);
	return m.empty() ? part : rewriter::replace<node>(part, m);
}

// The time variable of a constraint that counts from step 0 of the run, where
// the others of an update count from the step it takes effect at. In a formula
// decided or run from step 0 it says the same as they do.
inline constexpr std::string_view run_time_variable = "t__run";

// `part`, read `delta` steps later by delay_part, with each since and
// trigger kept to the steps it ranged over before the delay. A past
// operator reads every step from step 0 on, and the first `delta` steps of
// the delayed part stand for steps before step 0, which it never read: a
// since takes no witness there (its right operand gets `[tvar >= delta]`)
// and a trigger asks nothing there (its right operand gets `[tvar <
// delta]`). Every later step reads what the step `delta` earlier read. With
// @p of_run the part can be an update, whose past operators read the steps of
// the run before it too: the bounds count from step 0 of the run
// (run_time_variable), and the left operands get them as well, since the
// reads there of the steps left out need not exist.
template <NodeType node>
tref keep_past_ranges(tref part, int_t delta, const std::string& tvar,
	bool of_run = false)
{
	using tau = tree<node>;
	auto is_past = [](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger);
	};
	if (delta <= 0 || !tau::get(part).find_top(is_past)) return part;
	tref ctn = tau::get(tau::ctnvar,
		of_run ? std::string(run_time_variable) : tvar);
	tref num = tau::get_num(static_cast<uint64_t>(delta));
	tref from = tau::build_wff_ctn_gteq(ctn, num);
	tref before = tau::build_wff_ctn_lt(ctn, num);
	// inner operators first, so that an outer one keeps their guards
	std::function<tref(tref)> keep = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.find_top(is_past)) return n;
		trefs ch;
		bool changed = false;
		for (size_t i = 0; i < t.children_size(); ++i) {
			ch.push_back(keep(t.child(i)));
			changed = changed || ch.back() != t.child(i);
		}
		tref m = changed ? tau::get(t.value, ch) : n;
		if (!is_past(m)) return m;
		const auto& op = tau::get(m)[0];
		return tau::get(m).child_is(tau::wff_since)
			? tau::build_wff_since(of_run
				? tau::build_wff_or(op.first(), before) : op.first(),
				tau::build_wff_and(op.second(), from))
			: tau::build_wff_trigger(of_run
				? tau::build_wff_and(op.first(), from) : op.first(),
				tau::build_wff_or(op.second(), before));
	};
	return keep(part);
}

// The time variable of the first relative io variable of `part`, `t` when
// it reads fixed positions only.
template <NodeType node>
static std::string relative_time_variable(tref part) {
	using tau = tree<node>;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		const bool shifted = off.is(tau::shift) || off.is(tau::fwd_shift);
		return get_var_name<node>(shifted ? off.first() : off.get());
	}
	return "t";
}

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

// While the text of an update is read, which of its reads fall on a step
// that does not exist: its step 0 is a step of the run. Null otherwise.
inline thread_local const step_missing* missing_in_update = nullptr;

// The extent of the reading of an update's text; an empty @p missing reads
// it as any other text.
struct missing_in_update_scope {
	const step_missing missing;
	const step_missing* const saved = missing_in_update;
	explicit missing_in_update_scope(step_missing m) : missing(std::move(m)) {
		missing_in_update = missing ? &missing : nullptr;
	}
	~missing_in_update_scope() { missing_in_update = saved; }
	missing_in_update_scope(const missing_in_update_scope&) = delete;
	missing_in_update_scope& operator=(const missing_in_update_scope&)
		= delete;
};

// Whether `part` reads some relative io variable at `t` or before.
template <NodeType node>
static bool reads_now_or_before(tref part) {
	for (tref v : tree<node>::get(part).select_top(is_child<node, tree<node>::io_var>))
		if (!is_io_initial<node>(v) && forward_offset<node>(v) == 0)
			return true;
	return false;
}

// The first io variable of `n` read at a relative step, null when none is.
template <NodeType node>
static tref first_relative_read(tref n) {
	using tau = tree<node>;
	for (tref x : tau::get(n).select_top(is_child<node, tau::io_var>))
		if (!is_io_initial<node>(x)) return x;
	return nullptr;
}

// `part` with the written literal `v[t] = v[t]` on its first relative io
// variable `v`, or on the first one of `clause` when `part` reads none,
// conjoined at the body of child `i` when `part` is a statement, a since or a
// trigger, else at the top. A statement starts at its deepest written lookback
// (pin_written_warm_ups), so once delayed the literal keeps the start a
// statement without a reference at `t` or before would lose; one that reads
// no relative stream, such as `F [t < 0]`, has its time constraints delayed
// all the same.
template <NodeType node>
tref anchor_at_now(tref part, size_t i, bool statement,
	tref clause = nullptr)
{
	using tau = tree<node>;
	tref v = first_relative_read<node>(part);
	if (!v && clause) v = first_relative_read<node>(clause);
	if (!v) return part;
	// v at `t`: `x[t+k]` delayed by k, `x[t-k]` by -k
	const auto& off = tau::get(io_var_node<node>(v))[1][0];
	const int_t ahead = off.is(tau::shift) ? -get_io_shift<node>(v)
		: forward_offset<node>(v);
	// typed like the read it copies: the caller builds with the hooks
	// off, where a node does not take the type of its child
	tref at = delay_part<node>(v, ahead);
	tref now = tau::get_typed(tau::bf, at, tau::get(at).get_ba_type());
	tref lit = tau::build_bf_eq(now, now);
	if (!statement) return tau::build_wff_and(part, lit);
	trefs ch = tau::get(part)[0].get_children();
	ch[i] = tau::build_wff_and(ch[i], lit);
	return tau::get(tau::wff, tau::get(tau::get(part)[0].value, ch));
}

template <NodeType node>
static int_t zero_lookback(tref n);
template <NodeType node>
static bool zero_has_temporal(tref n);
template <NodeType node>
static tref zero_op(tref w);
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
				|| t.is(tau::wff_once) || t.is(tau::wff_historically)
				|| t.is(tau::ref) || t.is(tau::capture);
		});
}

// The conjunction of @p fs, at least one, without a `T` in front.
template <NodeType node>
static tref all_of_them(const trefs& fs) {
	tref all = fs[0];
	for (size_t i = 1; i < fs.size(); ++i)
		all = tree<node>::build_wff_and(all, fs[i]);
	return all;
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
	tref o = zero_op<node>(f);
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
			if (max_forward_offset<node>(value) > 0) return 2;
			tref directed = resolve_io_vars<node>(declared, value);
			return tau::get(directed).find_top([](tref n) {
				return is_child<node, tau::io_var>(n)
					&& tau::get(n).is_output_variable(); }) ? 1 : 0;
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
					&& zero_lookback<node>(c) == 0
					&& !tau::get(c).find_top([](tref n) {
						return is_child<node, tau::io_var>(n)
							&& is_io_initial<node>(n); });
			};
			if (written)
				for (tref c : get_cnf_wff_clauses<node>(at_value))
					if (!says_nothing(c)) beside.push_back(c);
			if (beside.empty()) return tau::_T();
		}
	}
	if (!written && beside.empty() && scope == t.second()) return f;
	if (!written && !of_x.empty()) beside.push_back(tau::build_wff_ex(x,
		all_of_them<node>(of_x), false));
	return all_of_them<node>(beside);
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
	const trefs whole{ negated(m, negate) };
	tref o = zero_op<node>(m);
	if (!o || max_forward_offset<node>(m) == 0) return whole;
	const auto& t = tau::get(o);
	auto apart = [&whole](const trefs& parts) {
		const int_t k = max_forward_offset<node>(parts[0]);
		return std::ranges::any_of(parts, [k](tref p) {
			return max_forward_offset<node>(p) != k; }) ? parts : whole;
	};
	auto both = [&](tref a, tref b, bool n) {
		trefs parts = parts_by_reads_ahead<node>(a, n);
		for (tref p : parts_by_reads_ahead<node>(b, n)) parts.push_back(p);
		return apart(parts);
	};
	// `a || b`, @p na and @p nb for the negation of a side
	auto either = [&](tref a, bool na, tref b, bool nb) {
		for (int side = 0; side < 2; ++side) {
			trefs parts = parts_by_reads_ahead<node>(b, nb);
			if (parts.size() > 1) {
				tref other = negated(a, na);
				for (tref& p : parts) p = tau::build_wff_or(other, p);
				if (parts = apart(parts); parts.size() > 1)
					return parts;
			}
			std::swap(a, b);
			std::swap(na, nb);
		}
		return whole;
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
	if (t.is(tau::wff_conditional)) {
		tref c = t.child(0);
		return both(tau::build_wff_or(tau::build_wff_neg(c),
				negated(t.child(1), negate)),
			tau::build_wff_or(c, negated(t.child(2), negate)), false);
	}
	if (t.is(tau::wff_ex) && !negate) {
		tref written = local_values_written<node>(m);
		tref top = zero_op<node>(written);
		if (!top || tau::get(top).is(tau::wff_ex)) return whole;
		trefs parts = parts_by_reads_ahead<node>(written);
		return parts.size() > 1 ? parts : whole;
	}
	if (t.is(negate ? tau::wff_ex : tau::wff_all)) {
		trefs parts = parts_by_reads_ahead<node>(t.second(), negate);
		if (parts.size() > 1) for (tref& p : parts)
			p = tau::build_wff_all(t.first(), p, false);
		return parts.size() > 1 ? parts : whole;
	}
	return whole;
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
	for (tref m : get_cnf_wff_clauses<node>(tau::get(c)[0].first())) {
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

// The top-level statements `always B` of `fm` (is_plain_always), each member
// of B that reads k steps ahead as a statement of its own, read k steps later
// and with its start written: `always ([t < k] || B')`. The members that read
// nothing ahead keep the step they are written at, which a revision needs: it
// asks a rule at the step being played, and a rule moved with its neighbour
// speaks of a step whose values are played. The members are the conjuncts of B,
// also those below a condition (parts_by_reads_ahead). Any other conjunct of
// `fm` stays as it is.
template <NodeType node>
tref delay_plain_always_alone(tref fm) {
	using tau = tree<node>;
	if (max_forward_offset<node>(fm) == 0) return fm;
	use_hooks_guard<node> hooks_off(false);
	trefs out, clauses;
	const trefs as_written = get_cnf_wff_clauses<node>(fm);
	for (tref c : as_written) rules_beside_operators<node>(c, clauses);
	bool changed = clauses.size() != as_written.size();
	for (tref c : clauses) {
		if (!is_plain_always<node>(c)
			|| max_forward_offset<node>(c) == 0)
		{
			out.push_back(c);
			continue;
		}
		changed = true;
		trefs now, members;
		for (tref m : get_cnf_wff_clauses<node>(tau::get(c)[0].first()))
			for (tref p : parts_by_reads_ahead<node>(m))
				members.push_back(p);
		for (tref m : members) {
			const int_t k = max_forward_offset<node>(m);
			if (k == 0) {
				now.push_back(m);
				continue;
			}
			tref v = tau::get(tau::ctnvar,
				relative_time_variable<node>(m));
			out.push_back(tau::build_wff_always(tau::build_wff_or(
				tau::build_wff_ctn_lt(v, tau::get_num(
					static_cast<size_t>(k))),
				delay_part<node>(m, k))));
		}
		if (now.empty()) continue;
		out.push_back(tau::build_wff_always(all_of_them<node>(now)));
	}
	if (!changed) return fm;
	tref all = all_of_them<node>(out);
	return all;
}

// Whether @p fm holds a past operator.
template <NodeType node>
static bool holds_past_operator(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger)
			|| t.child_is(tau::wff_once)
			|| t.child_is(tau::wff_historically); }) != nullptr;
}

// The temporal statement @p s asked from step @p k on, with its operands as @p moved
// gives them: `G p` as `G ([t < k] || moved(p))`, `F p` as `F (moved(p) && [t >= k])`
// and `a U b` as `([t < k] || moved(a)) U (moved(b) && [t >= k])`. nullptr where it
// holds a past operator, which would range over the steps before k.
template <NodeType node>
static tref statement_from(tref s, int_t k, const auto& moved) {
	using tau = tree<node>;
	if (holds_past_operator<node>(s)) return nullptr;
	tref v = tau::get(tau::ctnvar, relative_time_variable<node>(s));
	tref before = tau::build_wff_ctn_lt(v,
		tau::get_num(static_cast<size_t>(k)));
	auto kept = [&](tref x) { return tau::build_wff_or(before,
		moved(x)); };
	auto met = [&](tref x) { return tau::build_wff_and(
		tau::build_wff_neg(before), moved(x)); };
	const auto& t = tau::get(s);
	if (t.child_is(tau::wff_always))
		return tau::build_wff_always(kept(t[0].first()));
	if (t.child_is(tau::wff_sometimes))
		return tau::build_wff_sometimes(met(t[0].first()));
	if (t.child_is(tau::wff_until))
		return tau::build_wff_until(kept(t[0].first()), met(t[0].second()));
	if (t.child_is(tau::wff_weak_until))
		return tau::build_wff_weak_until(kept(t[0].first()),
			met(t[0].second()));
	if (t.child_is(tau::wff_release))
		return tau::build_wff_release(met(t[0].first()), kept(t[0].second()));
	return nullptr;
}

// The temporal statement @p s read @p k steps later and asked from the step on that
// was its step 0: `G p` as `G ([t < k] || p')`, `F p` as `F (p' && [t >= k])` and
// `a U b` as `([t < k] || a') U (b' && [t >= k])`. It says what @p s says from step 0
// on, whichever of the steps up to k it is asked from. nullptr where it holds a past
// operator, which would range over the steps the delay adds.
template <NodeType node>
static tref statement_later(tref s, int_t k) {
	return statement_from<node>(s, k, [&](tref x) {
		return delay_part<node>(x, k); });
}

// The specification @p fm asked from step @p k on, with the steps before it free:
// `G (o1[t] = o1[t-1])` with one free step is `G ([t < 1] || o1[t] = o1[t-1])`. The
// free steps stand for steps played before an update @p fm, whose outputs a program
// chooses then. nullptr where it holds a past operator or a call, or asks something
// outside its temporal statements.
template <NodeType node>
static tref after_free_steps(tref fm, int_t k) {
	using tau = tree<node>;
	if (holds_past_operator<node>(fm)
		|| tau::get(fm).find_top(is<node, tau::ref>)
		|| tau::get(fm).find_top(is<node, tau::capture>)) return nullptr;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> later, gone;
	for (tref s : tau::get(fm).select_top(is_child_temporal_quantifier<node>)) {
		tref x = statement_from<node>(s, k, [&](tref part) {
			return on_later_clock<node>(part, k); });
		if (!x) return nullptr;
		later.emplace(s, x);
		gone.emplace(s, tau::_T());
	}
	if (later.empty()) return nullptr;
	if (tau::get(rewriter::replace<node>(fm, gone)).find_top([](tref n) {
		return is_child<node, tau::io_var>(n)
			|| tau::get(n).is(tau::constraint); })) return nullptr;
	return rewriter::replace<node>(fm, later);
}

// The formula @p fm with each of its outermost temporal statements that looks back
// less than @p depth steps read later (statement_later), so that all of them look
// back as far: a clause that starts there asks each what it asks from step 0 on.
// nullptr with a past operator, which is asked at the start of its clause.
template <NodeType node>
tref statements_looking_back(tref fm, int_t depth) {
	using tau = tree<node>;
	if (holds_past_operator<node>(fm)) return nullptr;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> later;
	for (tref s : tau::get(fm).select_top(is_child_temporal_quantifier<node>)) {
		const int_t k = depth - zero_lookback<node>(s);
		if (k <= 0) continue;
		tref x = statement_later<node>(s, k);
		if (!x) return nullptr;
		later.emplace(s, x);
	}
	return later.empty() ? fm : rewriter::replace<node>(fm, later);
}

// The clause @p c with each of its outermost temporal statements that reads ahead
// read later by as many steps as it does itself: `G (p[t] -> F q[t+1])` as
// `G ([t < 1] || (p[t-1] -> F q[t]))` (statement_later). Each says what it said, so
// it can stand under any connective. nullptr where a statement that reads ahead
// holds a past operator, or where something outside the statements reads ahead.
template <NodeType node>
static tref delay_statements_alone(tref c) {
	using tau = tree<node>;
	subtree_map<node, tref> later, gone;
	for (tref s : tau::get(c).select_top(
		is_child_temporal_quantifier<node>))
	{
		gone.emplace(s, tau::_T());
		const int_t k = max_forward_offset<node>(s);
		if (k == 0) continue;
		tref x = statement_later<node>(s, k);
		if (!x) return nullptr;
		later.emplace(s, x);
	}
	if (max_forward_offset<node>(rewriter::replace<node>(c, gone)) > 0)
		return nullptr;
	return later.empty() ? c : rewriter::replace<node>(c, later);
}

// The formula @p fm of a run that takes updates (it has the stream `u`), with
// its plain always statements delayed one by one (delay_plain_always_alone).
// What it yields reads back, so it has to be started at step 0
// (start_reads_at_zero), which keeps the start of every clause beside them:
// one that reads fixed steps or no stream and a goal as they are, any other
// with its first steps written out. Of the clauses that read ahead themselves,
// a goal of its own (F, U, R, W) is delayed alone by
// shift_forward_references_of_wff, `G F B` says the same read k steps later,
// and the statements of any other are delayed where they stand
// (delay_statements_alone). @p fm itself where they cannot be, or where a
// quantifier stands over a temporal operator, whose first steps
// start_reads_at_zero cannot write out: every always statement is delayed
// together then.
template <NodeType node>
tref delay_alone_for_updates(tref fm) {
	using tau = tree<node>;
	const int_t ahead = max_forward_offset<node>(fm);
	if (ahead == 0 || static_cast<size_t>(ahead) > zero_start_max_lookback
		|| tau::get(fm).find_top(is<node, tau::ref>)
		|| tau::get(fm).find_top(is<node, tau::capture>)) return fm;
	bool updates = false;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		updates = updates || get_var_name<node>(v) == "u";
	if (!updates) return fm;
	use_hooks_guard<node> hooks_off(false);
	trefs clauses;
	for (tref c : get_cnf_wff_clauses<node>(fm))
		rules_beside_operators<node>(c, clauses);
	bool moved = false;
	for (tref& c : clauses) {
		if (is_plain_always<node>(c)) continue;
		if (tau::get(c).find_top([](tref n) {
			const auto& t = tau::get(n);
			return (t.child_is(tau::wff_all) || t.child_is(tau::wff_ex))
				&& zero_has_temporal<node>(n); })) return fm;
		const int_t k = max_forward_offset<node>(c);
		const auto& t = tau::get(c);
		if (k == 0 || t.child_is(tau::wff_sometimes)
			|| t.child_is(tau::wff_until)
			|| t.child_is(tau::wff_release)
			|| t.child_is(tau::wff_weak_until)) continue;
		tref goal = t.child_is(tau::wff_always) ? t[0].first() : nullptr;
		const bool recurs = goal
			&& tau::get(goal).child_is(tau::wff_sometimes)
			&& !zero_has_temporal<node>(tau::get(goal)[0].first());
		tref later = recurs ? delay_part<node>(c, k)
			: delay_statements_alone<node>(c);
		if (!later) return fm;
		c = later;
		moved = true;
	}
	if (!moved) return delay_plain_always_alone<node>(fm);
	return delay_plain_always_alone<node>(all_of_them<node>(clauses));
}

// shift_forward_references on one outermost formula. In a formula with a
// future operator the top-level `always` clauses, whatever their bodies,
// are one always part (README "Lookback initialization"): they share one
// start, so they are delayed together by the furthest forward reference
// among them, and each is anchored at that delay. A conjunct with a
// statement that joins them from under `||`, `!` or `->` is delayed with
// them, by the furthest forward reference among them all. Any other
// top-level clause is delayed alone, and each statement in it starts at its
// own lookback. A statement read `delta` steps later starts `delta` steps
// later, so each keeps its meaning. A formula without a future operator
// (below) keeps the old grouping: only the always
// clauses whose bodies have no temporal operator are its always part, with
// one anchor. Unless @p joint_always, a formula keeps the grouping above
// with one anchor too, as it was before every statement started at step
// 0: the caller clears @p joint_always for a formula a command takes over
// finite traces and one no decision takes on the line it is read on.
template <NodeType node>
result<tref> shift_forward_references_of_wff(tref fm,
	bool joint_always = true)
{
	using tau = tree<node>;
	result<tref> r;
	// the written literals must reach the decision procedures unfolded
	use_hooks_guard<node> hooks_off(false);
	// The statements of a constant and of an update keep their starts by time
	// constraints, so they need no shared delay.
	const bool constrained = tau_constant_shift || tau_value_shift
		|| missing_in_update;
	if (constrained) fm = delay_plain_always_alone<node>(fm);
	if (max_forward_offset<node>(fm) == 0) return r.with_value(fm);
	// A command line leaves a formula that calls a definition as written:
	// its command shifts it with the calls expanded, so that a clause moves
	// with the definitions it calls, and sees their since and trigger.
	if (defer_past_forward_shift
		&& tau::get(fm).find_top(is<node, tau::ref>))
		return r.with_value(fm);
	auto has_past = [](tref c) {
		return tau::get(c).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.child_is(tau::wff_since)
				|| t.child_is(tau::wff_trigger); }) != nullptr;
	};
	// No implicit always: a conjunct without a future operator is a
	// statement of its own, read at step 0, as written. Without a future
	// operator, each conjunct of a formula with since or trigger is such a
	// clause, read from its own lookback, and delayed alone.
	const bool future = tau::get(fm).find_top(
		is_future_temporal_quantifier<node>) != nullptr;
	const bool bare_past = !future && has_past(fm);
	trefs conjuncts = future || bare_past
		? get_cnf_wff_clauses<node>(fm) : trefs{ fm };
	// A call to a definition with a future operator in its body hides that
	// operator here, and with it the reads that delay its clause. A
	// specification that states its definitions is shifted with its calls
	// expanded (nso_rr_apply) and a command line shifts it once its
	// command expands them, so this is a call to a registered definition
	// in a formula read whole: refused.
	if (bare_past) {
		const call_definitions<node> defs =
			definitions_of_calls<node>(fm);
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
	auto is_temporal = [](tref n) {
		return tau::get(n).find_top(is_temporal_quantifier<node>) != nullptr;
	};
	// A formula without a future operator (bare_past) has no always
	// statement: each conjunct of it, one with since or trigger too, is
	// read from its own lookback and delayed alone (`((o1[t+1] = 1) S
	// (o3[t] = 1)) && o3[0] = 0` is unsat: the since asks o3[0] = 1). A
	// formula the caller does not start at step 0 (not @p joint_always)
	// keeps the grouping of the others, a conjunct that joins the always
	// part from under a connective included, and has the one anchor below.
	const bool old_grouping = bare_past;
	// A top-level clause that is an always statement. Otherwise every
	// always statement of the formula belongs to one group, also one whose
	// body holds a temporal operator, such as `G (a S b)` or `G F b`: the
	// engine starts all of them together, so the group is delayed by one
	// amount, and each member is anchored at that delay below. A member
	// with since, trigger or a future operator in its body, delayed alone,
	// would move the start of the always part by its lookback, and the
	// other always statements would lose their first steps.
	auto is_always = [&](tref c) {
		return tau::get(c).child_is(tau::wff_always)
			&& (!old_grouping
				|| !is_temporal(tau::get(c)[0].first()));
	};
	// the body a statement's anchor joins: the right side of U, R and W
	auto body_of = [](tref st) -> size_t {
		const auto& t = tau::get(st);
		return t.child_is(tau::wff_until) || t.child_is(tau::wff_release)
			|| t.child_is(tau::wff_weak_until) ? 1 : 0;
	};
	auto is_statement = [](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_always) || t.child_is(tau::wff_sometimes)
			|| t.child_is(tau::wff_until) || t.child_is(tau::wff_release)
			|| t.child_is(tau::wff_weak_until);
	};
	// Whether a statement of the conjunct `c` joins the always part from
	// under a Boolean connective: an `always` statement read positively, or
	// a `sometimes` statement read under a negation, with a body is_always
	// would accept. The normalizer merges it with the top-level always
	// clauses in each clause of the disjunctive normal form that holds it
	// (merge_clause_always_statements), where they share one start.
	auto joins_always_part = [&](tref c) {
		auto body_joins = [&](tref body) {
			return !old_grouping || !is_temporal(body);
		};
		// how a subformula is read: 1 positively, 2 under a negation, 3 both
		std::vector<std::pair<tref, int>> todo{ { c, 1 } };
		while (!todo.empty()) {
			const auto [n, read] = todo.back();
			todo.pop_back();
			const auto& t = tau::get(n);
			if (!t.is(tau::wff) || !t.has_child()) continue;
			const auto& op = t[0];
			const int negated = read == 3 ? 3 : 3 - read;
			switch (op.value.nt) {
			case tau::wff_always:
				if ((read & 1) && body_joins(op.first())) return true;
				break;
			case tau::wff_sometimes:
				if ((read & 2) && body_joins(op.first())) return true;
				break;
			case tau::wff_parenthesis:
			case tau::wff_and:
			case tau::wff_or:
				for (tref x : op.get_children()) todo.emplace_back(x, read);
				break;
			case tau::wff_neg:
				todo.emplace_back(op.first(), negated);
				break;
			case tau::wff_imply:
				todo.emplace_back(op.first(), negated);
				todo.emplace_back(op.second(), read);
				break;
			case tau::wff_rimply:
				todo.emplace_back(op.first(), read);
				todo.emplace_back(op.second(), negated);
				break;
			case tau::wff_equiv:
			case tau::wff_xor:
				for (tref x : op.get_children()) todo.emplace_back(x, 3);
				break;
			case tau::wff_conditional:
				todo.emplace_back(op.child(0), 3);
				todo.emplace_back(op.child(1), read);
				todo.emplace_back(op.child(2), read);
				break;
			// The normalizer takes an always statement out of a quantifier
			// that does not bind in it, and one under `all` with it: `all x
			// always (x = 1 || o2[t] = 1)` is `always o2[t] = 1`.
			case tau::wff_all:
			case tau::wff_ex:
				todo.emplace_back(op.second(), read);
				break;
			// a temporal operator or a comparison: what is below it does
			// not join the always part of the clause
			default: break;
			}
		}
		return false;
	};
	auto reads_relative_stream = [](tref c) {
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v)) return true;
		return false;
	};
	auto is_past = [](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger);
	};
	// The since or trigger `st`, outside every statement, asked at step 0.
	// It starts at its own lookback, which the delay moves only by a read at
	// `t` or before, and such a read may simplify away later; the bound moves
	// with the clause (delay_part). `φ W F` is `always φ` as a clause of its
	// own (program_set_detail::always_as_own_clause): an always statement
	// would join the always part of its clause, which starts at the deepest
	// lookback among its members, and the ones delayed less would lose their
	// first steps: `always o1[t] = 0` beside `(o2[t+1] = 1) S (o3[t] = 1)`
	// left o1[0] free, and one of two such sinces that read ahead by
	// different steps was not asked at all.
	auto past_at_start = [](tref st, const std::string& tvar) -> tref {
		return tau::build_wff_weak_until(tau::build_wff_or(
			tau::build_wff_ctn_neq(tau::get(tau::ctnvar, tvar),
				tau::get_num(size_t{0})), st), tau::_F());
	};
	// Whether a conjunct of `d` without a temporal operator reads a relative
	// stream.
	auto bare_reads = [&](tref d) {
		for (tref e : get_cnf_wff_clauses<node>(d))
			if (!is_temporal(e) && reads_relative_stream(e)) return true;
		return false;
	};
	int_t always_ahead = 0;
	// An always member that reads a relative stream: its read carries the
	// anchor of a member that reads none (anchor_at_now puts its literal
	// on a relative stream).
	tref always_reader = nullptr;
	// with one anchor: whether a member of the group reads at `t` or before
	bool always_now = false;
	for (tref c : conjuncts) if (is_always(c)) {
		always_ahead = std::max(always_ahead, max_forward_offset<node>(c));
		always_now = always_now || reads_now_or_before<node>(c);
		if (!always_reader && reads_relative_stream(c)) always_reader = c;
	}
	// The furthest forward reference among the conjuncts that join the
	// always part from under a connective. Delayed alone, their always
	// statements would read further back than the always clauses they are
	// merged with, and the deepest lookback starts them all: in
	// `(G a) && ((G b) || (G c))` with a forward reference in b and in c,
	// `G a` would start one step late, and with one in `G a`, b and c would.
	for (tref c : conjuncts) if (!is_always(c) && joins_always_part(c))
		always_ahead = std::max(always_ahead,
			max_forward_offset<node>(c));
	auto delay_of = [&](tref c) {
		if (constrained && is_plain_always<node>(c)) return int_t{0};
		return is_always(c) || joins_always_part(c) ? always_ahead
			: max_forward_offset<node>(c);
	};
	// With no always member that reads a relative stream, the anchor of a
	// member with a time constraint sits on the read of a conjunct that
	// joins the always part from under a connective: the delay comes from
	// such a conjunct then. `G ([t < 0] -> o1[0] = 1)` beside
	// `(G F o2[t+1] = 1) || (G F o3[t+1] = 1)` is delayed to `[t < 1]`,
	// which must not hold at step 0.
	tref group_reader = always_reader;
	if (!group_reader)
		for (tref c : conjuncts)
			if (!is_always(c) && joins_always_part(c)
				&& reads_relative_stream(c))
			{
				group_reader = c;
				break;
			}
	// one anchor on the first member that reads a relative stream
	const bool one_anchor = old_grouping || !joint_always;
	// Under a quantifier a statement can lose the literal that keeps its
	// start: the normalizer splits it by the values of the variable, takes it
	// out and joins it with the always statements beside it, and nothing looks
	// after the literal there (pin_written_warm_ups leaves a quantifier as
	// written). A formula with a quantifier around a temporal operator writes
	// every start as a time constraint, as a constant does (constant_start).
	// One that looks back needs none: the start at step 0 has written it
	// (start_reads_at_zero).
	const bool start_in_text = !constrained && joint_always
		&& !ltl_finite_reading() && zero_lookback<node>(fm) == 0
		&& std::ranges::any_of(conjuncts, [](tref c) {
			return tau::get(c).find_top(is_quantifier_over_time<node>)
				!= nullptr; });
	// A clause with since or trigger is delayed or refused by the trace
	// semantics (below), which a command line does not know while it is
	// parsed: the formula is left as written for the command that takes it.
	if (defer_past_forward_shift)
		for (tref c : conjuncts)
			if (delay_of(c) > 0 && has_past(c))
				return r.with_value(fm);
	// In a constant of type tau (tau_constant_shift), and beside a quantifier
	// around a temporal operator (start_in_text), a delayed statement
	// keeps its start with a time constraint, which the construction hooks
	// keep, where anchor_at_now writes a literal they fold away. The bound
	// is written at 0 and delay_part moves it to the delay: `always ([t <
	// 0] || b)` becomes `always ([t < k] || b')`, which asks nothing before
	// step k, and `sometimes ([t >= 0] && b)` takes no witness before it.
	// `a U b` becomes `([t < k] || a') U ([t >= k] && b')`, `a W b` the same,
	// and `a R b` `([t >= k] && a') R ([t < k] || b')`: true where the
	// statement is at step k. A since or a trigger outside every statement
	// becomes `([t != k] || a') W F` (past_at_start).
	// One that reads at `t` or before gets it too: in a constant it would
	// start there by its own lookback once delayed, but an update asks its
	// statements from its first step on. One that reads no relative stream
	// and has no time constraint says the same at every step. Where no
	// constraint keeps the start, `refused` names why.
	auto constant_start = [&](tref c, bool aw, const char*& refused)
		-> tref
	{
		tref v = tau::get(tau::ctnvar, relative_time_variable<node>(c));
		tref zero = tau::get_num(size_t{0});
		// @p body, true (@p holds) or false before the start
		auto bound = [&](bool holds, tref body) -> tref {
			return holds
				? tau::build_wff_or(tau::build_wff_ctn_lt(v, zero), body)
				: tau::build_wff_and(tau::build_wff_ctn_gteq(v, zero),
					body);
		};
		auto needs = [&](tref n) {
			return reads_relative_stream(n) || tau::get(n).find_top(
				is<node, tau::constraint>);
		};
		auto guarded = [&](tref st) -> tref {
			const auto& t = tau::get(st);
			trefs ch = t[0].get_children();
			if (ch.size() == 1)
				ch[0] = bound(t.child_is(tau::wff_always), ch[0]);
			else {
				const bool release = t.child_is(tau::wff_release);
				ch[0] = bound(!release, ch[0]);
				ch[1] = bound(release, ch[1]);
			}
			return tau::get(tau::wff, tau::get(t[0].value, ch));
		};
		if (tau::get(c).find_top(is<node, tau::ref>)) {
			refused = "a forward reference [t+k] in a constant of type "
				"tau is not supported in a clause that calls a "
				"definition";
			return c;
		}
		if (aw) return needs(c) ? guarded(c) : c;
		// a formula without a temporal operator is one invariant
		if (!is_temporal(c)) return needs(c) ? bound(true, c) : c;
		for (tref d : get_dnf_wff_clauses<node>(c))
			if (!tau::get(d).find_top(is_future_temporal_quantifier<node>)
				&& !reads_now_or_before<node>(d)
				&& bare_reads(d)
				&& (tau_constant_shift || !has_past(d)))
			{
				refused = "a forward reference [t+k] in a constant of "
					"type tau is not supported in a disjunct beside "
					"a temporal statement";
				return c;
			}
		subtree_map<node, tref> starts;
		for (tref st : tau::get(c).select_top([&](tref n) {
			return is_statement(n) || is_past(n); }))
		{
			if (is_statement(st)) {
				if (needs(st)) starts[st] = guarded(st);
			} else starts[st] = past_at_start(st,
				relative_time_variable<node>(c));
		}
		if (auto whole = starts.find(c); whole != starts.end())
			return whole->second;
		return starts.empty() ? c : rewriter::replace<node>(c, starts);
	};
	for (tref& c : conjuncts) {
		const bool aw = is_always(c);
		const int_t delta = delay_of(c);
		if (delta == 0) continue;
		// Over finite traces the delayed clause asks nothing at the steps
		// the trace may end within, which drops obligations of the steps
		// before them, such as a since that holds at step 0. A clause with
		// since or trigger is refused there, as it was.
		if (ltl_finite_reading() && has_past(c))
			return r.with_error(code::unsupported_operation,
				"a forward reference [t+k] in a clause with since or "
				"trigger is not supported over finite traces",
				{{label::value, as_written(c)}});
		// Each member of the always group starts at the shared delay on
		// its own: one that reads at `t` or before does once delayed, and
		// one that reads only ahead gets the anchor. A single anchor on
		// one member would hold only where the engine joins the group into
		// one always part, which it does not for a body with a nested
		// temporal operator. A member that reads no relative stream gets
		// its anchor on the read of another member when the delay moves
		// its time constraints: `G ([t < 0] -> F o1[0] = 1)` beside
		// `G o2[t+1] = 1` is delayed to `[t < 1]`, which must not hold at
		// step 0. With fixed steps only, it says the same at every step
		// and needs none.
		const char* refused = nullptr;
		const bool by_constraint = constrained
			|| (start_in_text && is_temporal(c));
		tref started = by_constraint ? constant_start(c, aw, refused) : c;
		if (refused && tau_constant_shift)
			return r.with_error(code::unsupported_operation,
				refused, {{label::value, as_written(c)}});
		if (by_constraint && !refused) c = started;
		else if (aw && one_anchor) {
			if (!always_now && c == always_reader)
				c = anchor_at_now<node>(c, 0, true);
		} else if (aw) {
			if (!reads_now_or_before<node>(c)
				&& (reads_relative_stream(c)
					|| tau::get(c).find_top(is<node, tau::constraint>)))
				c = anchor_at_now<node>(c, 0, true, group_reader);
		} else if (!is_temporal(c)) {
			if (!reads_now_or_before<node>(c))
				c = anchor_at_now<node>(c, 0, false);
		} else {
			subtree_map<node, tref> anchored;
			for (tref st : tau::get(c).select_top([&](tref n) {
				return is_statement(n) || is_past(n); }))
			{
				if (is_past(st)) anchored[st] = past_at_start(st,
					relative_time_variable<node>(c));
				else if (!reads_now_or_before<node>(st))
					anchored[st] = anchor_at_now<node>(st,
						body_of(st), true, c);
			}
			// so does what a disjunct reads outside every temporal
			// operator: it starts at its own lookback, which the delay
			// must move with it
			for (tref d : get_dnf_wff_clauses<node>(c)) {
				if (tau::get(d).find_top(
						is_future_temporal_quantifier<node>)
					|| reads_now_or_before<node>(d)) continue;
				if (!has_past(d))
					anchored[d] = anchor_at_now<node>(d, 0, false);
				else for (tref e : get_cnf_wff_clauses<node>(d))
					if (!is_temporal(e) && reads_relative_stream(e))
						anchored[e] = anchor_at_now<node>(e, 0,
							false);
			}
			if (auto whole = anchored.find(c); whole != anchored.end())
				c = whole->second;
			else if (!anchored.empty())
				c = rewriter::replace<node>(c, anchored);
		}
		// a since or a trigger keeps to the steps it read before
		c = keep_past_ranges<node>(delay_part<node>(c, delta), delta,
			relative_time_variable<node>(c), constrained);
	}
	tref out = conjuncts[0];
	for (size_t i = 1; i < conjuncts.size(); ++i)
		out = tau::build_wff_and(out, conjuncts[i]);
	return r.with_value(out);
}

// A starred lookback `x[t-k*]` makes its comparison true at a step t < k
// (an atomic one; a negated one false there), where a plain lookback
// cannot be read. A clause is asked from the deepest lookback it reads,
// starred or not (README "Lookback initialization"), so a star cannot keep
// the steps before k in its clause. It is read where its clause starts at
// k or later all the same: there it never falls before step 0, and it is
// the plain read. In a constant of type tau over infinite traces it can fall
// there, and reads the past as the plain read beside it does. A formula that starts at step 0 and an update have their
// starred lookbacks decided before (decide_weak_lookbacks). That holds where
// its comparison reads k or more steps back with a plain read, or where the
// body of the always statement that holds it does, the body having no
// temporal operator: every clause that holds the statement is asked from
// that lookback on, and the statement's body only from its clause's start.
// Inside a past operator or a definition the body of an always statement can
// be read before that start, so there only the comparison counts. In a
// comparison a plain read that falls before step 0 decides it whatever its
// starred reads give, as a plain read past the end of a finite trace does
// beside a starred one (guard_reads_outside_trace). Returns @p fm with those
// stars removed, or the refusal of any other starred lookback, which would
// move the start of its clause, and of a starred negative position
// (`x[-k*]`), which reads the history of a running specification. Over
// @p finite traces every other one is decided where it stands
// (guard_reads_outside_trace) and keeps its star here.
template <NodeType node>
static result<tref> strip_covered_weak_lookbacks(tref fm, bool finite) {
	using tau = tree<node>;
	result<tref> r;
	auto is_lookback = [finite](tref v) {
		return !finite && tau::get(v)[1][0].is(tau::shift); };
	auto is_negative = [](tref v) {
		const auto& off = tau::get(v)[1][0];
		return off.is_integer() && off.get_integer() < 0;
	};
	bool any = false;
	for (tref v : tau::get(fm).select_all(is<node, tau::io_var>))
		if (is_weak_read<node>(v) && (is_lookback(v) || is_negative(v))) {
			any = true;
			break;
		}
	if (!any) return r.with_value(fm);
	auto is_comparison = [](tref n) { return is_read_comparison<node>(n); };
	// the stream reads of @p n, constants left out: they are data
	auto reads = [](tref n) {
		trefs out;
		std::function<void(tref)> go = [&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::ba_constant)) return;
			if (t.is(tau::io_var)) { out.push_back(x); return; }
			for (tref c : t.children()) go(c);
		};
		go(n);
		return out;
	};
	// the deepest plain lookback of the comparison @p n; a hidden stream
	// of the compiler is an initialized slot and does not count
	auto plain_lookback = [&](tref n) {
		int_t k = 0;
		for (tref v : reads(n)) {
			if (!is_lookback(v) || is_weak_read<node>(v)) continue;
			const std::string name = get_var_name<node>(v);
			if (name.empty() || name[0] == '_' || name.starts_with("o__")
				|| name.starts_with("w_ps")) continue;
			k = std::max(k, get_payload_int<node>(tau::get(v)[1][0][1]));
		}
		return k;
	};
	// the deepest plain lookback of the comparisons in @p n
	auto body_lookback = [&](tref n) {
		int_t k = 0;
		std::function<void(tref)> go = [&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::ba_constant)) return;
			if (is_comparison(x)) {
				k = std::max(k, plain_lookback(x));
				return;
			}
			for (tref c : t.children()) go(c);
		};
		go(n);
		return k;
	};
	auto is_temporal = [](const tau& t) {
		return t.is(tau::wff) && (t.child_is(tau::wff_always)
			|| t.child_is(tau::wff_sometimes)
			|| t.child_is(tau::wff_until)
			|| t.child_is(tau::wff_weak_until)
			|| t.child_is(tau::wff_release)
			|| t.child_is(tau::wff_since)
			|| t.child_is(tau::wff_trigger)
			|| t.child_is(tau::wff_once)
			|| t.child_is(tau::wff_historically));
	};
	// where the body of an always statement may be read before its
	// clause starts
	auto is_closing = [](const tau& t) {
		return t.is(tau::rec_relation) || (t.is(tau::wff)
			&& (t.child_is(tau::wff_since)
			|| t.child_is(tau::wff_trigger)
			|| t.child_is(tau::wff_once)
			|| t.child_is(tau::wff_historically)));
	};
	// Per occurrence: trees are shared, and one comparison can stand in a
	// covering statement and elsewhere. `bound` is the plain lookback of
	// the always statement around, `open` whether one may count.
	std::set<tref> covered;
	tref refused = nullptr;
	std::set<std::tuple<tref, int_t, bool>> seen;
	std::function<void(tref, int_t, bool)> walk = [&](tref n, int_t bound,
		bool open)
	{
		if (refused) return;
		const auto& t = tau::get(n);
		if (t.is(tau::ba_constant)) return;
		if (!seen.emplace(n, bound, open).second) return;
		if (is_comparison(n)) {
			const int_t have = std::max(bound, plain_lookback(n));
			for (tref v : reads(n)) {
				if (!is_weak_read<node>(v)) continue;
				if (is_negative(v)) { refused = v; return; }
				if (!is_lookback(v)) continue;
				if (get_payload_int<node>(tau::get(v)[1][0][1]) > have)
				{
					refused = v;
					return;
				}
				covered.insert(v);
			}
			return;
		}
		if (is_closing(t)) {
			open = false;
			bound = 0;
		} else if (is_temporal(t)) {
			bound = 0;
			if (open && t.child_is(tau::wff_always)) {
				tref body = t[0].first();
				if (!tau::get(body).find_top([&](tref x) {
						return is_temporal(tau::get(x)); }))
					bound = body_lookback(body);
			}
		}
		for (tref c : t.children()) walk(c, bound, open);
	};
	walk(fm, 0, true);
	// a starred read the walk did not reach stands outside a comparison
	if (!refused)
		for (tref v : tau::get(fm).select_all(is<node, tau::io_var>))
			if (is_weak_read<node>(v) && (is_negative(v)
				|| (is_lookback(v) && !covered.contains(v))))
			{
				refused = v;
				break;
			}
	if (refused && is_negative(refused))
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
			"plain read: a clause starts at its deepest lookback there, so "
			"the star would move that start instead of making "
			"the comparison true before step 0", {{label::value,
				truncate_for_message(TAU_TO_STR(refused))}});
	subtree_map<node, tref> m;
	for (tref o : tau::get(fm).select_all(is<node, tau::offset>)) {
		const auto& t = tau::get(o);
		if (t.children_size() > 1 && t[1].is(tau::weak_mark)
			&& t[0].is(tau::shift))
			m[o] = tau::get(tau::offset, t.child(0));
	}
	return r.with_value(m.empty() ? fm : rewriter::replace<node>(fm, m));
}

// ── every statement starts at step 0 ──────────────────────────────────────
//
// A specification a decision or a run takes starts at step 0: each of its
// statements is asked from step 0 on. A comparison that reads `x[t-k]` at a
// step below k reads a step before 0, which does not exist. Such a missing
// sample gets one truth value per comparison as written and per step, and a
// specification is accepted only when no choice of these values changes its
// truth on any trace. The engine starts a clause at its deepest lookback
// instead, so start_reads_at_zero rewrites a formula into one that means the
// same under both starts, or refuses it:
//
// - `G B`, B free of temporal operators, becomes the instances of B at the
//   fixed steps 0 to K-1 and `G ([t > K-1] -> B)`, K the deepest lookback of
//   the formula. An instance reads `x[t+j]` at the fixed step `u+j` and
//   evaluates each time constraint at u. A comparison that reads a step
//   before 0 there must drop out once the constraints are T or F (`[t > 0]
//   -> ...` at step 0); otherwise the formula is refused, naming the read.
//   One that drops out is not read by the instance, and the comparison at
//   that step is asked nowhere else, so no choice changes the truth.
// - `F B`, B free of temporal operators with lookback k > 0, becomes the
//   instances of B at the steps 0 to k-1, joined by `||`, and
//   `F ([t > k-1] && B)`, with the same refusal.
// - `G F B` and `F G B`, B free of temporal operators, are kept: on infinite
//   traces they depend neither on the step they start at nor on B at
//   finitely many steps.
// - A conjunct that reads no relative stream and no time constraint is
//   kept, and so is a `F`, `U`, `R` or `W` statement that reads no step
//   back: the engine starts it at step 0 as a clause of its own.
// - Any other statement, a temporal operator over or beside another one or
//   a past operator, becomes its value at step 0 with the steps 0 to K-1
//   written out and its operators kept from step K on (zero_unroll), with
//   the refusal of the first case. The value of a quantifier over a temporal
//   operator is the one of its scope, quantified.
// - Before the statements are read, the Boolean structure above them is put
//   in negation normal form (zero_nnf), so that each one occurs positively
//   (`!G B` is `F !B`, `a -> b` is `!a || b`, ...). A disjunction of
//   statements is read like a conjunction, each statement where it stands;
//   a `F B` under `||` takes the instances 0 to K-1 and `[t > K-1]`, so
//   that its truth is the same from any start up to K, and a U, R or W
//   there is written out (zero_unroll).
// - In a formula that only sat, unsat or valid take, a comparison that
//   still reads before step 0 at a fixed step, where its polarity is
//   known, becomes a mark (zero_open_mark) instead of a refusal. The
//   command fixes each mark to the bound of its polarity and accepts only
//   the verdict that holds for every choice (repl_evaluator::verdict_cmd).
// - A formula with no temporal operator is an invariant B, which the engine
//   reads from step K on: it becomes the instances of B at the fixed steps
//   0 to K-1 and B, with the same refusal.
// - Beside a temporal statement, each part without temporal operators the
//   result holds (a fixed-step instance, a mark, the instances of a
//   sometimes statement, a fixed-step part outside every statement) is
//   written as `always`: it reads fixed steps only, so it says the same at
//   every step, and every part of the result is then scoped by a temporal
//   quantifier, as the semantic check asks.
//
// The result reads a relative stream back only under `[t > K-1]`, under
// `[t > k-1]` in its own statement, in `G F` and `F G`, or in an invariant
// the engine reads from step K on, and the engine starts each clause at
// most at K, so its start no longer matters. A formula with no read back
// is left as it is. One that reads back and holds a capture
// is refused. The caller leaves a formula read over finite traces as it is:
// there each comparison says itself whether the step it reads exists
// (guard_reads_outside_trace), and every statement is asked from step 0 on.
//
// Why step 0, and why such a read is refused: docs/design/time.md.

// The value of a formula at a fixed step: true, false, a formula, or open
// when a comparison that reads before step 0 decides it.
struct zero_value {
	enum kind_t { t_v, f_v, formula_v, open_v } kind = formula_v;
	tref fm = nullptr;
	// the read of an open value and the step it is read at
	tref read = nullptr;
	int_t step = 0;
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
static zero_value zero_and(const zero_value& x, const zero_value& y) {
	using zv = zero_value;
	if (x.kind == zv::f_v || y.kind == zv::f_v) return { zv::f_v };
	if (x.kind == zv::t_v) return y;
	if (y.kind == zv::t_v) return x;
	if (x.kind == zv::open_v) return x;
	if (y.kind == zv::open_v) return y;
	return { zv::formula_v, tree<node>::build_wff_and(x.fm, y.fm) };
}

template <NodeType node>
static zero_value zero_or(const zero_value& x, const zero_value& y) {
	using zv = zero_value;
	if (x.kind == zv::t_v || y.kind == zv::t_v) return { zv::t_v };
	if (x.kind == zv::f_v) return y;
	if (y.kind == zv::f_v) return x;
	if (x.kind == zv::open_v) return x;
	if (y.kind == zv::open_v) return y;
	return { zv::formula_v, tree<node>::build_wff_or(x.fm, y.fm) };
}

// The operator node under the wff @p w, through parentheses; null for a
// node that is no wff.
template <NodeType node>
static tref zero_op(tref w) {
	using tau = tree<node>;
	while (w && tau::get(w).is(tau::wff) && tau::get(w).has_child()) {
		const auto& o = tau::get(w)[0];
		if (!o.is(tau::wff_parenthesis)) return o.get();
		w = o.first();
	}
	return nullptr;
}

template <NodeType node>
static bool zero_has_temporal(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically);
	}) != nullptr;
}

// The deepest lookback k of a read `x[t-k]` under @p n, 0 when there is none.
template <NodeType node>
static int_t zero_lookback(tref n) {
	using tau = tree<node>;
	int_t k = 0;
	for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		if (tau::get(io_var_node<node>(v))[1][0].is(tau::shift))
			k = std::max(k, get_io_shift<node>(v));
	}
	return k;
}

// The comparison @p w at the fixed step @p u: each relative read `x[t+j]`
// read at `u+j`, open when that step is before 0, unless the formula is that
// of a constant (reads_before_start_are_past). With @p mark an open
// comparison becomes a mark instead (zero_open_mark), read with the
// polarity @p positive: `o__zero_<n>[0] = 1` on a fresh output of the type
// of the read. With @p missing, which says the steps that do not exist in
// place of those before 0, it is open when it reads one, and else @p w as it
// is.
template <NodeType node>
zero_value zero_atom(tref w, int_t u, bool mark, bool positive,
	const step_missing* missing = nullptr)
{
	using tau = tree<node>;
	if (missing) {
		for (tref v : tau::get(w).select_top(is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v) && (*missing)(v, u))
				return { zero_value::open_v, nullptr, v, u };
		return { zero_value::formula_v, w, nullptr };
	}
	subtree_map<node, tref> m;
	for (tref v : tau::get(w).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		const int_t j = off.is(tau::shift) ? -get_io_shift<node>(v)
			: forward_offset<node>(v);
		if (u + j < 0 && mark) {
			const size_t type = tau::get(v).get_ba_type();
			const std::string name = std::string(zero_open_mark_prefix)
				+ std::to_string(zero_open_marks.size());
			tref b = build_out_var_at_n<node>(name, 0, type);
			zero_open_marks.push_back({ TAU_TO_STR(v),
				static_cast<long long>(u), positive, name, -j });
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

// Whether the time constraint @p c, `[t rel n]` or `[n rel t]`, holds at
// the step @p u.
template <NodeType node>
static bool zero_constraint_holds(tref c, int_t u) {
	using tau = tree<node>;
	const auto& op = tau::get(c)[0];
	if (op.children_size() != 2) return true;
	const bool num_first = op[0].is(tau::num);
	const int_t n = get_payload_int<node>(num_first ? op[0] : op[1]);
	// the step on the left: `[n < t]` is `[t > n]`
	const int_t a = num_first ? n : u, b = num_first ? u : n;
	if (op.is(tau::ctn_gteq)) return a >= b;
	if (op.is(tau::ctn_gt)) return a > b;
	if (op.is(tau::ctn_eq)) return a == b;
	if (op.is(tau::ctn_neq)) return a != b;
	if (op.is(tau::ctn_lt)) return a < b;
	if (op.is(tau::ctn_lteq)) return a <= b;
	return true;
}

// The formula @p w, free of temporal operators, at the fixed step @p u, with
// its time constraints evaluated and T and F folded away. With @p mark a
// comparison that stays open becomes a mark (zero_atom) where its polarity
// is known, @p positive for @p w itself: through `!`, `&&`, `||`, `->`,
// `<-`, the branches of `?:` and a quantifier. Under `<->`, `^` and the
// condition of `?:` it stays open. @p missing as in zero_atom.
template <NodeType node>
zero_value zero_at(tref w, int_t u, bool mark = false,
	bool positive = true, const step_missing* missing = nullptr)
{
	using tau = tree<node>;
	using zv = zero_value;
	const zv yes{ zv::t_v, nullptr, nullptr };
	const zv no{ zv::f_v, nullptr, nullptr };
	tref o = zero_op<node>(w);
	if (!o) return zero_atom<node>(w, u, mark, positive, missing);
	const auto& ot = tau::get(o);
	// the operand i read with the polarity of w, negated with `flip`
	auto at = [&](size_t i, bool flip = false) {
		return zero_at<node>(ot.child(i), u, mark, positive != flip,
			missing); };
	// an operand of no single polarity
	auto at_open = [&](size_t i) {
		return zero_at<node>(ot.child(i), u, false, true, missing); };
	auto as_fm = [](const zv& x) {
		return x.kind == zv::t_v ? tau::_T()
			: x.kind == zv::f_v ? tau::_F() : x.fm;
	};
	// a connective whose operands are neither T nor F: kept, unless one of
	// them is open
	auto keep = [&](const std::vector<zv>& xs) -> zv {
		trefs ch;
		for (const zv& x : xs) {
			if (x.kind == zv::open_v) return x;
			ch.push_back(as_fm(x));
		}
		return { zv::formula_v,
			tau::get(tau::wff, tau::get(ot.value, ch)), nullptr };
	};
	if (ot.is(tau::wff_t)) return yes;
	if (ot.is(tau::wff_f)) return no;
	if (ot.is(tau::constraint))
		return zero_constraint_holds<node>(o, u) ? yes : no;
	if (ot.is(tau::wff_neg)) return zero_not<node>(at(0, true));
	if (ot.is(tau::wff_and)) return zero_and<node>(at(0), at(1));
	if (ot.is(tau::wff_or)) return zero_or<node>(at(0), at(1));
	if (ot.is(tau::wff_imply))
		return zero_or<node>(zero_not<node>(at(0, true)), at(1));
	// `a <- b` is `b -> a`
	if (ot.is(tau::wff_rimply))
		return zero_or<node>(zero_not<node>(at(1, true)), at(0));
	if (ot.is(tau::wff_equiv) || ot.is(tau::wff_xor)) {
		const zv a = at_open(0), b = at_open(1);
		const bool eq = ot.is(tau::wff_equiv);
		if ((a.kind == zv::t_v || a.kind == zv::f_v)
			&& (b.kind == zv::t_v || b.kind == zv::f_v))
			return (a.kind == b.kind) == eq ? yes : no;
		return keep({ a, b });
	}
	if (ot.is(tau::wff_conditional)) {
		const zv c = at_open(0);
		if (c.kind == zv::t_v) return at(1);
		if (c.kind == zv::f_v) return at(2);
		return keep({ c, at(1), at(2) });
	}
	if (ot.is(tau::wff_all) || ot.is(tau::wff_ex)) {
		const size_t last = ot.children_size() - 1;
		const zv b = at(last);
		if (b.kind != zv::formula_v) return b;
		trefs ch = ot.get_children();
		ch[last] = b.fm;
		return { zv::formula_v,
			tau::get(tau::wff, tau::get(ot.value, ch)), nullptr };
	}
	return zero_atom<node>(w, u, mark, positive, missing);
}

// `[v > n]`.
template <NodeType node>
static tref zero_after(const std::string& v, int_t n) {
	using tau = tree<node>;
	return tau::get(tau::wff, tau::get(tau::constraint, tau::get(tau::ctn_gt,
		{ tau::get(tau::ctnvar, v),
			tau::get_num(static_cast<size_t>(n)) })));
}

// The conjunction, or with @p any the disjunction, of @p fs[lo, hi) as a
// balanced tree, T or F for none: the K instances the start at step 0
// writes out (start_reads_at_zero) nest log K deep, so no later walker
// recurses K deep or rebuilds a chain of K for each of them.
template <NodeType node>
static tref zero_balanced(const trefs& fs, size_t lo, size_t hi, bool any) {
	using tau = tree<node>;
	if (lo >= hi) return any ? tau::_F() : tau::_T();
	if (hi - lo == 1) return fs[lo];
	const size_t mid = lo + (hi - lo) / 2;
	tref a = zero_balanced<node>(fs, lo, mid, any);
	tref b = zero_balanced<node>(fs, mid, hi, any);
	return any ? tau::build_wff_or(a, b) : tau::build_wff_and(a, b);
}

// @p fm with its starred lookbacks decided. A comparison with the read
// `x[t-k*]` is true at each step where that read falls on a step that does not
// exist (@p missing) and no plain read of it does: `[t < n] || a` for the
// comparison a without its stars, where these are the steps up to n-1. One that
// is a negation (is_negated_comparison), as `x[t-k*] != 0` is of `x[t-k*] = 0`,
// is false there: `!([t < n]) && a`. In an update (@p update) the same holds at
// every step for one with the starred negative position `x[-k*]`. Inside a past
// operator of an update the steps before the update count too: the steps up to
// k-1 of the run for a stream it has, and every step before the update as well
// for one it does not have. An interval is its two comparisons, and a condition of `overflow off` is asked where its
// comparison is. Read on the comparisons as typed, before the hooks write one as
// the negation of another and before an order of `int[n]` or `float[e,p]` is
// written over the bits. Left as they are, for strip_covered_weak_lookbacks to
// refuse: a negative position outside an update, or beside a plain read of a
// missing step; a read of an update past zero_start_max_lookback.
template <NodeType node>
static tref decide_weak_lookbacks(tref fm, const step_missing& missing,
	bool update)
{
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::weak_mark>)) return fm;
	use_hooks_guard<node> hooks_off(false);
	auto at = [](auto op, const std::string& v, int_t n) {
		return tau::get(tau::wff, tau::get(tau::constraint, tau::get(op,
			{ tau::get(tau::ctnvar, v),
				tau::get_num(static_cast<size_t>(n)) })));
	};
	// whether the walk below is inside a past operator of an update
	bool in_past = false;
	auto is_past = [](const tau& t) {
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger)
			|| t.child_is(tau::wff_once)
			|| t.child_is(tau::wff_historically); };
	// The bound of the steps at which the read @p v of a comparison there
	// does not exist, with the clock it counts on: its lookback k on the
	// run's clock (run_time_variable) for a stream the run has, and on the
	// update's, which every step before the update is below, for one it does
	// not have; no clock for one the run had at some of those steps only.
	auto missing_below = [&](tref v, const std::string& own)
		-> std::pair<std::string, int_t>
	{
		const int_t k = get_io_shift<node>(v);
		if (!missing(v, k - 1)) return { std::string(run_time_variable), k };
		for (int_t s = 0; s < missing.start; ++s)
			if (!missing(v, s - missing.start + k)) return { {}, k };
		return { own, k };
	};
	comparison_reads<node> reads;
	// the steps at which the starred reads of the comparison @p a decide it,
	// as a formula: F for none, T for all, nullptr where it is left as it is
	auto decided_at = [&](tref a) -> tref {
		// the reads that can fall on a missing step
		trefs strong, weak;
		bool starred = false, position = false;
		int_t k = 0;
		std::string time; // the time variable of its reads
		for (tref v : reads.of(a)) {
			if (time.empty() && !is_io_initial<node>(v))
				time = relative_time_variable<node>(v);
			const bool star = is_weak_read<node>(v);
			if (is_io_initial<node>(v)) {
				if (get_io_time_point<node>(v) >= 0) continue;
				position = position || star;
			} else {
				if (!tau::get(io_var_node<node>(v))[1][0].is(tau::shift))
					continue;
				starred = starred || star;
				k = std::max(k, get_io_shift<node>(v));
			}
			(star ? weak : strong).push_back(v);
		}
		if (time.empty()) time = "t";
		if ((!starred && !position) || (position && !update))
			return nullptr;
		// a formula from step 0 is refused for its depth
		if (static_cast<size_t>(k) > zero_start_max_lookback)
			return update ? nullptr : tau::_F();
		if (in_past && starred && !position) {
			// where a starred read does not exist and every plain one
			// does, at the steps from the update on too
			tref below = nullptr, exist = nullptr;
			bool known = true;
			for (const bool star : { true, false })
				for (tref v : star ? weak : strong) {
					if (is_io_initial<node>(v)) continue;
					const auto [clock, n] = missing_below(v, time);
					if (clock.empty()) { known = false; continue; }
					tref& all = star ? below : exist;
					tref c = star ? at(tau::ctn_lt, clock, n)
						: at(tau::ctn_gteq, clock, n);
					all = !all ? c : star ? tau::build_wff_or(all, c)
						: tau::build_wff_and(all, c);
				}
			if (known) return exist
				? tau::build_wff_and(below, exist) : below;
		}
		trefs steps;
		bool prefix = true, decided = false;
		for (int_t j = 0; j < k || (j == 0 && position); ++j) {
			auto falls = [&](tref v) { return missing(v, j); };
			const bool plain = std::ranges::any_of(strong, falls);
			if (std::ranges::any_of(weak, [&](tref v) {
				return is_io_initial<node>(v) && falls(v); }))
			{
				if (plain) return nullptr;
				decided = true;
			}
			if (plain || !std::ranges::any_of(weak, falls)) continue;
			prefix = prefix && steps.size() == static_cast<size_t>(j);
			steps.push_back(at(tau::ctn_eq, time, j));
		}
		if (decided) return tau::_T();
		if (steps.empty()) return tau::_F();
		return prefix ? at(tau::ctn_lt, time,
				static_cast<int_t>(steps.size()))
			: zero_balanced<node>(steps, 0, steps.size(), true);
	};
	// @p a at the steps @p outside, where it is @p value, and at the others
	auto with = [](tref a, tref outside, bool value) {
		tref plain = strip_weak_marks<node>(a);
		if (tau::get(outside).equals_F()) return plain;
		if (tau::get(outside).equals_T())
			return value ? tau::_T() : tau::_F();
		return value ? tau::build_wff_or(outside, plain)
			: tau::build_wff_and(tau::build_wff_neg(outside), plain);
	};
	auto condition = [&](tref a, tref c) {
		tref out = nullptr;
		for (tref p : comparisons_with_condition<node>(a, c)) {
			tref outside = decided_at(p);
			tref asked = outside ? with(condition_of_comparison<node>(c,
				false), outside, true) : c;
			out = out ? tau::build_wff_and(out, asked) : asked;
		}
		return out;
	};
	std::map<std::tuple<tref, bool, size_t>, tref> done;
	// whether a starred read is left as it is
	bool left = false;
	std::function<tref(tref)> rebuild = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::bf) || t.is(tau::ba_constant)) return n;
		const tref named = named_comparison<node>(n);
		if (named || is_read_comparison<node>(n)) {
			if (std::ranges::none_of(reads.of(n), [](tref v) {
				return is_weak_read<node>(v); })) return n;
			if (t.child_is(tau::bf_interval))
				if (tref both = comparisons_of_interval<node>(n))
					return rebuild(both);
			tref outside = decided_at(n);
			left = left || !outside;
			return outside ? with(n, outside, !is_negated_comparison<node>(
				named ? named : n)) : n;
		}
		const std::tuple key{ n, in_past, reads.scope() };
		if (auto it = done.find(key); it != done.end()) return it->second;
		const bool outer = in_past;
		in_past = outer || (update && is_past(t));
		tref out = n;
		if (names_operator_value<node>(n)) {
			const auto& both = tau::get(t[0].second())[0];
			tref says = both.first(), a = both.second();
			const bool before = std::exchange(left, false);
			reads.open(n);
			tref x = rebuild(a);
			reads.close();
			// Like a condition, the definition is asked only where its
			// starred reads do not decide. Keep any undecided marks for
			// strip_covered_weak_lookbacks.
			if (!left) {
				if (tref outside = decided_at(says))
					says = with(says, outside, true);
				else says = strip_weak_marks<node>(says);
			}
			if (x != a || says != both.first())
				out = with_operator_value<node>(n, says, x, left);
			left = left || before;
		} else if (has_condition<node>(n)) {
			tref a = t[0].first(), c = t[0].second();
			tref x = rebuild(a), y = condition(a, c);
			if (x != a || y != c) out = tau::build_wff_and(x, y);
		} else if (t.child_is(tau::wff_ref) && reads.uses_a_read(n)) {
			// A call left by zero_write_out_calls still hides the
			// comparisons that use the argument.
			left = left || std::ranges::any_of(reads.of(n), is_weak_read<node>);
		} else {
			trefs ch = t.get_children();
			bool changed = false;
			for (tref& c : ch) {
				tref y = rebuild(c);
				changed = changed || y != c;
				c = y;
			}
			if (changed) out = tau::get(t.value, ch);
		}
		in_past = outer;
		return done[key] = out;
	};
	return rebuild(fm);
}

// The end of a message about reads before step 0 of @p fm, the deepest of
// them @p k steps back: the time constraint that covers them. A constraint
// around a since or an until covers no read inside it, which is read at other
// steps than the operator, so a formula with one is told where to write it.
template <NodeType node>
std::string cover_read_advice(tref fm, long long k) {
	using tau = tree<node>;
	std::string m = "Cover the read with a time constraint, as in [t > "
		+ std::to_string(k - 1) + "] -> ...";
	if (fm && tau::get(fm).find_top(is<node>({ tau::wff_since,
		tau::wff_trigger, tau::wff_once, tau::wff_historically,
		tau::wff_until, tau::wff_release, tau::wff_weak_until })))
			m += ", written beside the read: inside the operand of a "
				"since, once or until that holds it, not around the "
				"operator";
	return m;
}

// The refusal of the read before step 0 @p open, which decides @p statement.
template <NodeType node>
result<tref> zero_open_read(tref statement, const zero_value& open) {
	result<tref> r;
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

// Whether zero_nnf moves a negation through U, R and W too.
inline thread_local bool nnf_through_until = false;

// Sets nnf_through_until for its lifetime.
struct nnf_through_until_scope {
	const bool saved = std::exchange(nnf_through_until, true);
	nnf_through_until_scope() = default;
	~nnf_through_until_scope() { nnf_through_until = saved; }
	nnf_through_until_scope(const nnf_through_until_scope&) = delete;
	nnf_through_until_scope& operator=(const nnf_through_until_scope&) = delete;
};

// The Boolean structure of @p fm above its temporal statements in negation
// normal form, of the negation of @p fm with @p negate: `!` is pushed down
// to the temporal statements and through them, `!G B` to `F !B` and `!F B`
// to `G !B`, so that every temporal statement occurs positively. `a -> b`
// is `!a || b`, `a <- b` is `a || !b`, `a <-> b` is
// `(a && b) || (!a && !b)`, `a ^ b` its negation, `c ? a : b` is
// `(c && a) || (!c && b)`, and `!!a` is `a`. On infinite traces each of
// these is an identity at every step, so the meaning stays, also from step
// 0 with the reads before it: every comparison keeps the step it is read
// at, and one written once may be copied (`<->`), each copy read at the
// same step. A part without temporal operators is left as it is, negated
// with `!` where it has to be; so is a statement under a negation that is
// neither G nor F (U, R, W, since, trigger, a quantifier). With
// nnf_through_until the negation goes through U, R and W as well: `!(a U b)` is
// `!a R !b`, `!(a R b)` is `!a U !b` and `!(a W b)` is `!b U (!a && !b)`, as
// they are over infinite traces.
template <NodeType node>
tref zero_nnf(tref fm, bool negate) {
	using tau = tree<node>;
	auto as_is = [&]() { return negate ? tau::build_wff_neg(fm) : fm; };
	if (!zero_has_temporal<node>(fm)) return as_is();
	tref o = zero_op<node>(fm);
	if (!o) return as_is();
	const auto& t = tau::get(o);
	auto at = [&](size_t i, bool n) {
		return zero_nnf<node>(t.child(i), n); };
	// `a && b`, or `a || b` with @p any
	auto join = [](tref a, tref b, bool any) {
		return any ? tau::build_wff_or(a, b) : tau::build_wff_and(a, b); };
	if (t.is(tau::wff_neg)) return at(0, !negate);
	if (t.is(tau::wff_and) || t.is(tau::wff_or)) {
		tref a = at(0, negate), b = at(1, negate);
		// a conjunction or disjunction with nothing to rewrite is kept
		if (!negate && a == t.child(0) && b == t.child(1)) return fm;
		return join(a, b, t.is(tau::wff_or) != negate);
	}
	if (t.is(tau::wff_imply))
		return join(at(0, !negate), at(1, negate), !negate);
	if (t.is(tau::wff_rimply))
		return join(at(0, negate), at(1, !negate), !negate);
	if (t.is(tau::wff_equiv) || t.is(tau::wff_xor)) {
		// (a && b) || (!a && !b), or (a && !b) || (!a && b) for a xor
		const bool apart = negate != t.is(tau::wff_xor);
		return tau::build_wff_or(
			tau::build_wff_and(at(0, false), at(1, apart)),
			tau::build_wff_and(at(0, true), at(1, !apart)));
	}
	if (t.is(tau::wff_conditional))
		return tau::build_wff_or(
			tau::build_wff_and(at(0, false), at(1, negate)),
			tau::build_wff_and(at(0, true), at(2, negate)));
	if (negate && t.is(tau::wff_always))
		return tau::build_wff_sometimes(at(0, true));
	if (negate && t.is(tau::wff_sometimes))
		return tau::build_wff_always(at(0, true));
	if (negate && nnf_through_until) {
		if (t.is(tau::wff_until))
			return tau::build_wff_release(at(0, true), at(1, true));
		if (t.is(tau::wff_release))
			return tau::build_wff_until(at(0, true), at(1, true));
		if (t.is(tau::wff_weak_until))
			return tau::build_wff_until(at(1, true),
				tau::build_wff_and(at(0, true), at(1, true)));
	}
	return as_is();
}

// The negation of @p fm in negation normal form (zero_nnf), moved through U, R and
// W too.
template <NodeType node>
static tref negated_nnf(tref fm) {
	const nnf_through_until_scope through_until;
	return zero_nnf<node>(fm, true);
}


// A statement with temporal operators at any place in it, started at step 0
// beside a read back: at() is its value there, a formula whose truth is the
// same from any start up to K.
//
// The steps 0 to K-1 are written out. With `x` the value of an operator at
// the next step (the step before, for a past operator), its value at a step
// is `B || (A && x)`: `a U b` and `a W b` have A = a, B = b, `a R b` has
// A = b, B = a && b, `G a` has A = a, B = F, `F a` has A = T, B = a, and the
// past operators S, T, H, O likewise. Two such steps compose to one of the
// same form, so the steps are read over a balanced tree (part()), whose
// parts every step shares. A future operator ends at step K, where its value
// is the operator itself with its operands kept from step K on by
// `[t > K-1]`. A past operator read from step K on (from_k()) has its value
// at step K-1 written into it at `[t = K]`.
template <NodeType node>
struct zero_unroll {
	using tau = tree<node>;
	using zv = zero_value;
	// the polarity a comparison is read with; `no_mark` where it has none
	// or stays open
	enum polarity_t { negative, positive, no_mark };

	const int_t K;
	const std::string var;
	// @p v names the time variable of the constraints it adds.
	zero_unroll(int_t K, std::string v) : K(K), var(std::move(v)) {}

	zv at(tref w, int_t u, polarity_t p) {
		const auto key = std::make_tuple(w, u, p);
		if (auto it = values_.find(key); it != values_.end())
			return it->second;
		const zv x = value(w, u, p);
		values_.emplace(key, x);
		return x;
	}

private:
	// the form `B || (A && x)`
	struct step_t { zv a, b; };

	std::map<std::tuple<tref, int_t, polarity_t>, zv> values_;
	std::map<std::tuple<tref, int_t, int_t, polarity_t>, step_t> parts_;
	std::map<std::pair<tref, polarity_t>, zv> from_k_;

	static zv yes() { return { zv::t_v }; }
	static zv no() { return { zv::f_v }; }
	static zv formula(tref fm) { return { zv::formula_v, fm }; }
	static tref fm_of(const zv& x) {
		return x.kind == zv::t_v ? tau::_T()
			: x.kind == zv::f_v ? tau::_F() : x.fm;
	}
	static polarity_t flip(polarity_t p) {
		return p == no_mark ? p : p == positive ? negative : positive;
	}
	static zv both(const zv& x, const zv& y) {
		return x.kind == zv::formula_v && y.kind == zv::formula_v
			&& x.fm == y.fm ? x : zero_and<node>(x, y);
	}
	static zv either(const zv& x, const zv& y) {
		return x.kind == zv::formula_v && y.kind == zv::formula_v
			&& x.fm == y.fm ? x : zero_or<node>(x, y);
	}
	static bool is_past(const tau& t) {
		return t.is(tau::wff_since) || t.is(tau::wff_trigger)
			|| t.is(tau::wff_once) || t.is(tau::wff_historically);
	}
	// `[t > K-1]` and `[t = K]`
	tref late() const { return zero_after<node>(var, K - 1); }
	tref first() const {
		return tau::get(tau::wff, tau::get(tau::constraint,
			tau::get(tau::ctn_eq, { tau::get(tau::ctnvar, var),
				tau::get_num(static_cast<size_t>(K)) })));
	}
	// @p x from step K on, T before it, or F with @p none
	zv late_or(const zv& x, bool none) const {
		if (none) return zero_and<node>(formula(late()), x);
		if (x.kind == zv::t_v || x.kind == zv::open_v) return x;
		return formula(tau::build_wff_imply(late(), fm_of(x)));
	}

	// A connective or a statement whose operands @p of gives, with the
	// index of the operand and its polarity.
	template <typename operand_t>
	zv connective(const tau& t, polarity_t p, const operand_t& of) {
		auto not_ = [](const zv& x) { return zero_not<node>(x); };
		if (t.is(tau::wff_neg)) return not_(of(0, flip(p)));
		if (t.is(tau::wff_and)) return both(of(0, p), of(1, p));
		if (t.is(tau::wff_or)) return either(of(0, p), of(1, p));
		if (t.is(tau::wff_imply))
			return either(not_(of(0, flip(p))), of(1, p));
		if (t.is(tau::wff_rimply))
			return either(not_(of(1, flip(p))), of(0, p));
		if (t.is(tau::wff_equiv) || t.is(tau::wff_xor)) {
			const zv a = of(0, no_mark), b = of(1, no_mark);
			const zv same = either(both(a, b), both(not_(a), not_(b)));
			return t.is(tau::wff_equiv) ? same : not_(same);
		}
		// a conditional
		const zv c = of(0, no_mark);
		return either(both(c, of(1, p)), both(not_(c), of(2, p)));
	}
	static bool is_connective(const tau& t) {
		return t.is(tau::wff_neg) || t.is(tau::wff_and)
			|| t.is(tau::wff_or) || t.is(tau::wff_imply)
			|| t.is(tau::wff_rimply) || t.is(tau::wff_equiv)
			|| t.is(tau::wff_xor) || t.is(tau::wff_conditional);
	}
	// `G F a` and `F G a`: on infinite traces the same at every step
	static bool is_recurrence(const tau& t) {
		if (!t.is(tau::wff_always) && !t.is(tau::wff_sometimes))
			return false;
		tref in = zero_op<node>(t.first());
		return in && tau::get(in).is(t.is(tau::wff_always)
			? tau::wff_sometimes : tau::wff_always);
	}
	static bool is_quantifier(const tau& t) {
		return t.is(tau::wff_all) || t.is(tau::wff_ex);
	}
	// The quantifier @p t over the value @p x of its scope: it binds one
	// value for all steps, so its value at a step is the one of its scope
	// there, quantified.
	static zv quantified(const tau& t, const zv& x) {
		if (x.kind != zv::formula_v) return x;
		trefs ch = t.get_children();
		ch.back() = x.fm;
		return formula(tau::get(tau::wff, tau::get(t.value, ch)));
	}

	zv value(tref w, int_t u, polarity_t p) {
		if (!zero_has_temporal<node>(w))
			return zero_at<node>(w, u, p != no_mark, p == positive);
		const auto& t = tau::get(zero_op<node>(w));
		if (is_connective(t)) return connective(t, p,
			[&](size_t i, polarity_t q) { return at(t.child(i), u, q); });
		if (is_quantifier(t)) return quantified(t,
			at(t.child(t.children_size() - 1), u, p));
		if (is_recurrence(t)) return from_k(w, p);
		if (is_past(t)) return run(w, 0, K, u, p, true,
			t.is(tau::wff_since) || t.is(tau::wff_once) ? no() : yes());
		return run(w, 0, K, u, p, false, at_k(t, p));
	}

	// The future operator @p t at step K, from any start up to K.
	zv at_k(const tau& t, polarity_t p) {
		const bool one = t.is(tau::wff_always) || t.is(tau::wff_sometimes);
		// an operand that ends the operator does not hold before step K,
		// one that keeps it going does
		const zv a = late_or(from_k(t.child(0), p),
			t.is(tau::wff_sometimes) || t.is(tau::wff_release));
		if (a.kind == zv::open_v) return a;
		if (one && a.kind != zv::formula_v) return a;
		if (one) return formula(t.is(tau::wff_always)
			? tau::build_wff_always(fm_of(a))
			: tau::build_wff_sometimes(fm_of(a)));
		const zv b = late_or(from_k(t.child(1), p),
			!t.is(tau::wff_release));
		if (b.kind == zv::open_v
			|| (b.kind == zv::f_v && t.is(tau::wff_until))) return b;
		return formula(t.is(tau::wff_until)
			? tau::build_wff_until(fm_of(a), fm_of(b))
			: t.is(tau::wff_release)
				? tau::build_wff_release(fm_of(a), fm_of(b))
				: tau::build_wff_weak_until(fm_of(a), fm_of(b)));
	}

	// The operator @p w at the step @p j.
	step_t step(tref w, int_t j, polarity_t p) {
		const auto& t = tau::get(zero_op<node>(w));
		const zv a = at(t.child(0), j, p);
		if (t.is(tau::wff_always) || t.is(tau::wff_historically))
			return { a, no() };
		if (t.is(tau::wff_sometimes) || t.is(tau::wff_once))
			return { yes(), a };
		const zv b = at(t.child(1), j, p);
		if (t.is(tau::wff_release) || t.is(tau::wff_trigger))
			return { b, both(a, b) };
		return { a, b };
	}

	// The steps @p lo to @p hi - 1 of the operator @p w as one step.
	step_t part(tref w, int_t lo, int_t hi, polarity_t p, bool past) {
		if (hi - lo == 1) return step(w, lo, p);
		const auto key = std::make_tuple(w, lo, hi, p);
		if (auto it = parts_.find(key); it != parts_.end())
			return it->second;
		const int_t mid = lo + (hi - lo) / 2;
		const step_t l = part(w, lo, mid, p, past);
		const step_t h = part(w, mid, hi, p, past);
		const step_t &outer = past ? h : l, &inner = past ? l : h;
		const step_t x{ both(outer.a, inner.a),
			either(outer.b, both(outer.a, inner.b)) };
		parts_.emplace(key, x);
		return x;
	}

	// The operator @p w at the step @p u, over the steps @p lo to @p hi - 1:
	// a future one from its value @p x at @p hi, a past one from its value
	// @p x before @p lo.
	zv run(tref w, int_t lo, int_t hi, int_t u, polarity_t p, bool past,
		zv x)
	{
		if (past ? hi - 1 <= u : u <= lo) {
			const step_t s = part(w, lo, hi, p, past);
			return either(s.b, both(s.a, x));
		}
		const int_t mid = lo + (hi - lo) / 2;
		if (past) {
			x = run(w, lo, mid, u, p, past, x);
			return u >= mid ? run(w, mid, hi, u, p, past, x) : x;
		}
		x = run(w, mid, hi, u, p, past, x);
		return u < mid ? run(w, lo, mid, u, p, past, x) : x;
	}

	// @p w as it is read at the steps from K on, from any start up to K.
	zv from_k(tref w, polarity_t p) {
		if (!zero_has_temporal<node>(w)
			&& !tau::get(w).find_top(is<node, tau::constraint>))
			return formula(w);
		const auto key = std::make_pair(w, p);
		if (auto it = from_k_.find(key); it != from_k_.end())
			return it->second;
		const zv x = value_from_k(w, p);
		from_k_.emplace(key, x);
		return x;
	}
	zv value_from_k(tref w, polarity_t p) {
		tref o = zero_op<node>(w);
		if (!o) return formula(w);
		const auto& t = tau::get(o);
		if (t.is(tau::constraint)) return constraint_from_k(w, o);
		if (is_connective(t)) return connective(t, p,
			[&](size_t i, polarity_t q) {
				return from_k(t.child(i), q); });
		if (!zero_has_temporal<node>(w)) return formula(w);
		if (is_past(t)) return past_from_k(w, t, p);
		if (is_quantifier(t)) return quantified(t,
			from_k(t.child(t.children_size() - 1), p));
		trefs ch;
		for (tref c : t.children()) {
			const zv x = from_k(c, p);
			if (x.kind == zv::open_v
				|| (t.children_size() == 1
					&& x.kind != zv::formula_v)) return x;
			ch.push_back(fm_of(x));
		}
		return formula(tau::get(tau::wff, tau::get(t.value, ch)));
	}
	// The time constraint @p c of @p w, T or F when it has one value from
	// step K on.
	zv constraint_from_k(tref w, tref c) const {
		const auto& op = tau::get(c)[0];
		if (op.children_size() != 2) return formula(w);
		const int_t n = std::max(K, get_payload_int<node>(
			op[0].is(tau::num) ? op[0] : op[1]));
		const bool at_k = zero_constraint_holds<node>(c, K);
		if (n == std::numeric_limits<int_t>::max()
			|| zero_constraint_holds<node>(c, n) != at_k
			|| zero_constraint_holds<node>(c, n + 1) != at_k)
			return formula(w);
		return at_k ? yes() : no();
	}
	zv past_from_k(tref w, const tau& t, polarity_t p) {
		const zv before = at(w, K - 1, p);
		if (before.kind == zv::open_v) return before;
		const bool one = t.is(tau::wff_once)
			|| t.is(tau::wff_historically);
		const zv a = one ? yes() : from_k(t.child(0), p);
		const zv b = from_k(t.child(one ? 0 : 1), p);
		if (a.kind == zv::open_v) return a;
		if (b.kind == zv::open_v) return b;
		if (t.is(tau::wff_since) || t.is(tau::wff_once)) {
			const zv goal = either(late_or(b, true),
				both(formula(first()), both(a, before)));
			return past(t, a, goal);
		}
		const zv held = one ? before : either(a, before);
		const zv kept = both(late_or(b, false),
			either(zero_not<node>(formula(first())), held));
		// `kept` holds at the steps before K, so the value there does not
		// depend on `a`. Where `a` reads back it says so itself: a start
		// written over this one (keep_rule_steps_for_updates) would find a
		// read before step 0 in it, without the constraint that covered it.
		const bool reads_back = a.kind == zv::formula_v
			&& zero_lookback<node>(a.fm) > 0;
		return past(t, reads_back ? late_or(a, true) : a, kept);
	}
	// the past operator @p t over the operands @p a, unless it has one, and
	// @p b
	static zv past(const tau& t, const zv& a, const zv& b) {
		const bool one = t.children_size() == 1;
		return formula(tau::get(tau::wff, tau::get(t.value, one
			? trefs{ fm_of(b) } : trefs{ fm_of(a), fm_of(b) })));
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
	if (!zero_has_temporal<node>(x)) return scope(x);
	if (auto it = done.find(x); it != done.end()) return it->second;
	tref o = zero_op<node>(x);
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

// Whether @p c reads a stream at a relative step.
template <NodeType node>
static bool zero_reads_relative(tref c) {
	using tau = tree<node>;
	for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
		if (!is_io_initial<node>(v)) return true;
	return false;
}

// The parts of the statement @p c, neither a conjunction nor a disjunction,
// of a formula in negation normal form above its temporal statements,
// started at step 0 and appended to @p out (start_reads_at_zero). K is the
// deepest lookback of the whole formula. With @p under_or a disjunction is
// above @p c: the clause the engine reads it in can then start anywhere up
// to K, so a sometimes statement takes the instances up to K and the guard
// `[t > K-1]`, which give the same truth from any start up to K, and a
// statement that only holds from step 0 is written out (zero_unroll). Its
// value is T when a disjunct is.
template <NodeType node>
static result<tref> zero_start_leaf(tref c, int_t K, bool under_or,
	bool mark, trefs& out)
{
	using tau = tree<node>;
	result<tref> r;
	auto is_op = [](tref o, typename node::type nt) {
		return o && tau::get(o).is(nt);
	};
	auto temporal_free_body = [](tref o) -> tref {
		tref b = tau::get(o).first();
		return zero_has_temporal<node>(b) ? nullptr : b;
	};
	// A part without temporal operators that the pass gives (a fixed-step
	// instance, a mark in it, the instances a sometimes statement takes
	// before its lookback), or one written outside every statement that a
	// negation normal form leaves beside them, reads fixed steps only and
	// says the same at every step: it is written as `always`, which
	// changes nothing there, so that the check that every part is scoped by
	// a temporal quantifier (missing_temp_quants) reads it as scoped. A mark keeps its
	// tree under the `always`, so the command still finds it.
	auto at_every_step = [](tref x) {
		const auto& t = tau::get(x);
		return t.equals_T() || t.equals_F() || zero_has_temporal<node>(x)
			? x : tau::build_wff_always(x);
	};
	tref o = zero_op<node>(c);
	if (!zero_reads_relative<node>(c)
		&& !tau::get(c).find_top(is<node, tau::constraint>))
	{
		out.push_back(at_every_step(c));
		return r.with_value(tau::_T());
	}
	// `φ W F` is `always φ`, which a constant of type tau has where the
	// parts of an intersection or a complement keep their starts
	// (program_set_detail::always_as_own_clause)
	const bool always = is_op(o, tau::wff_always)
		|| (reads_before_start_are_past && is_op(o, tau::wff_weak_until)
			&& tau::get(tau::get(o).second()).equals_F());
	const bool sometimes = is_op(o, tau::wff_sometimes);
	tref b = always || sometimes ? temporal_free_body(o) : nullptr;
	// G F B and F G B
	if ((always || sometimes) && !b) {
		tref inner = zero_op<node>(tau::get(o).first());
		if (is_op(inner, always ? tau::wff_sometimes : tau::wff_always)
			&& temporal_free_body(inner))
		{
			out.push_back(c);
			return r.with_value(tau::_T());
		}
	}
	// a clause of its own that starts at step 0 today: a conjunct of the
	// formula, not a disjunct, whose clause could start later
	if (!under_or && (sometimes || is_op(o, tau::wff_until)
			|| is_op(o, tau::wff_release)
			|| is_op(o, tau::wff_weak_until))
		&& zero_lookback<node>(c) == 0)
	{
		out.push_back(c);
		return r.with_value(tau::_T());
	}
	// An always statement of a constant that nests a temporal operator and
	// reads no earlier step is written as the clause of its own it is, `φ W
	// F`, which starts at step 0 whatever stands beside it. Written out over
	// the steps before K, each copy of a since in it would be one more for the
	// game to follow. The p of `always (p && q)` without such an operator stays
	// an always statement: an update of a run overrules it at one step alone,
	// where `(p && q) W F` would end for good.
	if (reads_before_start_are_past && !under_or && is_op(o, tau::wff_always)
		&& !b && zero_lookback<node>(c) == 0)
	{
		++early_steps_written;
		trefs plain, nested;
		for (tref m : get_cnf_wff_clauses<node>(tau::get(o).first()))
			(zero_has_temporal<node>(m) ? nested : plain).push_back(m);
		if (!plain.empty()) {
			TAU_TRY([[maybe_unused]] tref kept, zero_start_leaf<node>(
				tau::build_wff_always(zero_balanced<node>(plain, 0,
					plain.size(), false)), K, under_or, mark, out));
		}
		if (!nested.empty()) out.push_back(tau::build_wff_weak_until(
			zero_balanced<node>(nested, 0, nested.size(), false),
			tau::_F()));
		return r.with_value(tau::_T());
	}
	if (always && b) {
		// The instances are one statement, `always` over their
		// conjunction: K statements of their own would make an always
		// part of K members, which the later passes read member by
		// member. G a && G b is G (a && b).
		trefs instances;
		bool none = false;
		for (int_t u = 0; u < K; ++u) {
			const zero_value x = zero_at<node>(b, u, mark);
			if (x.kind == zero_value::open_v)
				return zero_open_read<node>(c, x);
			if (x.kind == zero_value::f_v) none = true;
			else if (x.kind == zero_value::formula_v)
				instances.push_back(x.fm);
		}
		if (none || !instances.empty()) ++early_steps_written;
		if (none) out.push_back(tau::_F());
		if (!instances.empty()) out.push_back(at_every_step(
			zero_balanced<node>(instances, 0, instances.size(), false)));
		// A conjunct of a constant that reads nothing before step 0 is asked at
		// every step, so it needs no guard: it does not look back, or has a
		// guard of its own. Behind the one guard of the others a decision
		// reads each comparison of it as a proposition of its own, and grows
		// with their number.
		tref after = zero_after<node>(relative_time_variable<node>(b), K - 1);
		auto asked_always = [&](tref m) {
			// a read before step 0 is left open here, not read as the past
			struct open_reads_scope {
				const bool saved = std::exchange(
					reads_before_start_are_past, false);
				~open_reads_scope() {
					reads_before_start_are_past = saved; }
			} open;
			for (int_t u = 0; u < K; ++u)
				if (zero_at<node>(m, u).kind == zero_value::open_v)
					return false;
			return true;
		};
		trefs later;
		if (!reads_before_start_are_past)
			later.push_back(tau::build_wff_imply(after, b));
		else for (tref m : get_cnf_wff_clauses<node>(b)) later.push_back(
			asked_always(m) ? m : tau::build_wff_imply(after, m));
		out.push_back(tau::build_wff_always(
			zero_balanced<node>(later, 0, later.size(), false)));
		return r.with_value(tau::_T());
	}
	if (sometimes && b) {
		const int_t k = under_or ? K : zero_lookback<node>(b);
		trefs instances;
		for (int_t u = 0; u < k; ++u) {
			const zero_value x = zero_at<node>(b, u, mark);
			if (x.kind == zero_value::open_v)
				return zero_open_read<node>(c, x);
			if (x.kind == zero_value::t_v) {
				++early_steps_written;
				return r.with_value(tau::_T());
			}
			if (x.kind == zero_value::formula_v)
				instances.push_back(x.fm);
		}
		if (!instances.empty()) ++early_steps_written;
		tref alts = instances.empty() ? nullptr
			: zero_balanced<node>(instances, 0, instances.size(), true);
		tref later = tau::build_wff_sometimes(tau::build_wff_and(
			zero_after<node>(relative_time_variable<node>(b), k - 1),
			b));
		out.push_back(alts
			? tau::build_wff_or(at_every_step(alts), later) : later);
		return r.with_value(tau::_T());
	}
	// any other statement is written out over the steps before K
	++early_steps_written;
	zero_unroll<node> unroll(K, relative_time_variable<node>(c));
	const zero_value x = unroll.at(c, 0, mark ? zero_unroll<node>::positive
		: zero_unroll<node>::no_mark);
	if (x.kind == zero_value::open_v) return zero_open_read<node>(c, x);
	if (x.kind == zero_value::f_v) out.push_back(tau::_F());
	if (x.kind == zero_value::formula_v) {
		std::map<tref, tref> done;
		out.push_back(zero_scoped<node>(x.fm, at_every_step, done));
	}
	return r.with_value(tau::_T());
}

// The formula @p fm, in negation normal form above its temporal statements,
// started at step 0 (start_reads_at_zero): its conjunctions and
// disjunctions as they are, each other statement by zero_start_leaf.
template <NodeType node>
result<tref> zero_start_statements(tref fm, int_t K, bool under_or,
	bool mark)
{
	using tau = tree<node>;
	result<tref> r;
	trefs conjuncts, todo{ fm };
	while (!todo.empty()) {
		tref c = todo.back();
		todo.pop_back();
		tref o = zero_op<node>(c);
		if (o && tau::get(o).is(tau::wff_and)) {
			todo.push_back(tau::get(o).child(1));
			todo.push_back(tau::get(o).child(0));
		} else conjuncts.push_back(c);
	}
	trefs out;
	for (tref c : conjuncts) {
		tref o = zero_op<node>(c);
		if (o && tau::get(o).is(tau::wff_or)) {
			TAU_TRY(tref a, zero_start_statements<node>(
				tau::get(o).child(0), K, true, mark));
			TAU_TRY(tref b, zero_start_statements<node>(
				tau::get(o).child(1), K, true, mark));
			if (a == tau::_T() || b == tau::_T()) continue;
			out.push_back(tau::build_wff_or(a, b));
			continue;
		}
		TAU_TRY([[maybe_unused]] tref kept,
			zero_start_leaf<node>(c, K, under_or, mark, out));
	}
	if (out.empty()) return r.with_value(tau::_T());
	tref all = out[0];
	for (size_t i = 1; i < out.size(); ++i)
		all = tau::build_wff_and(all, out[i]);
	return r.with_value(all);
}

// The definitions @p fm calls (called_definitions), among those it is read
// with: the registered ones, with its own and then those of @p stated put in
// as tau_spec puts them (put_definition), so that a specification's own
// definition of a head wins over the session's.
template <NodeType node>
static call_definitions<node> definitions_read_by_calls(tref fm,
	const call_definitions<node>& stated)
{
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is<node, tau::ref>)) return {};
	rewriter::rules rules = definitions<node>::instance().get_sym_defs();
	untyped_heads<node> untyped;
	auto put = [&](tref head, tref body) {
		put_definition<node>(rules,
			{ tau::geth(head), tau::geth(body) }, untyped);
	};
	for (tref d : tau::get(fm).select_all(is<node, tau::rec_relation>))
		if (tref h = tau::get(d)[0].find_top(is<node, tau::ref>); h)
			put(h, tau::get(d).second());
	for (const auto& [head, body] : stated) put(head, body);
	call_definitions<node> all;
	for (const auto& [head, body] : rules)
		if (tref h = unwrap_to_ref<node>(head->get()); h)
			all.emplace_back(h, body->get());
	return called_definitions<node>(fm, all);
}

// Whether a call of one of @p called says something else at another step
// than the instances start_reads_at_zero writes of a formula with lookback
// @p K would move. A definition whose body reads no relative stream, has no
// temporal operator and no time constraint says the same at every step. Any
// other body is read at the step of its call, which the instances do not
// move, and so is one that reads back itself, whatever K. A time constraint
// counts as a relative read: `p(x) := [t = 0]` called in `G (p(0) -> ...)`
// holds at step 0 only.
template <NodeType node>
static bool calls_read_their_step(const call_definitions<node>& called,
	int_t K)
{
	using tau = tree<node>;
	return std::ranges::any_of(called, [K](const auto& d) {
		const tref b = d.second;
		return zero_lookback<node>(b) > 0
			|| (K > 0 && (zero_reads_relative<node>(b)
				|| zero_has_temporal<node>(b)
				|| tau::get(b).find_top(is<node, tau::constraint>)));
	});
}

// The formula @p fm with its calls of @p called (definitions_read_by_calls)
// written out: each is replaced by the body of its definition as the
// evaluation replaces it (nso_rr_apply(rules), the most specific head
// first), and the text is read as the parse reads a formula typed so. A call
// is short for its body, so the text means what @p fm means, and it can be
// started at step 0. The binders of @p fm and of each body are numbered first
// (canonize_quantifier_ids): the evaluation tells a binder from an argument
// and from a parameter by its number, and what is read here, with the
// definitions of the same text, still has the names it was written with.
// `q(x) := ex w w != x` called in `all w q(w)` would read `ex w w != w`.
// nullptr when a call has no such text here:
// - its definition is a recurrence or reaches itself again;
// - the types of its arguments, or of a stream its body reads, are not those
//   the definition was read with: the evaluation infers the types of both
//   together;
// - a starred read is left, which is decided before the start.
// @p why then says which calls these are, as in "the call of @p why".
// An error when the evaluation refuses the call as well
// (refuse_undecided_calls).
template <NodeType node>
static result<tref> write_calls_out(tref fm,
	const call_definitions<node>& called, std::string_view* why = nullptr)
{
	using tau = tree<node>;
	result<tref> r;
	auto no_text = [&r, why](std::string_view calls) -> result<tref> {
		if (why) *why = calls;
		return r.with_value(nullptr);
	};
	constexpr std::string_view indexed = "an indexed definition such as "
			"`f[n](x)`", recursive = "a recursive definition",
		other_types = "a definition at other types than it was defined with";
	if (!tau::get(fm).is(tau::wff)) return no_text("a definition in a term");
	std::map<rr_sig, std::set<rr_sig>> calls_of;
	for (const auto& [head, body] : called) {
		const rr_sig s = get_rr_sig<node>(head);
		if (s.offset_arity != 0) return no_text(indexed);
		auto& out = calls_of[s];
		for (tref c : tau::get(body).select_all(is<node, tau::ref>))
			out.insert(get_rr_sig<node>(c));
	}
	// Every definition that calls none of those left ends: what is left
	// when there is none such reaches itself.
	for (std::map<rr_sig, std::set<rr_sig>> left = calls_of; !left.empty(); ) {
		const size_t before = left.size();
		std::erase_if(left, [&left](const auto& d) {
			return std::ranges::none_of(d.second, [&left](const rr_sig& c) {
				return left.contains(c); }); });
		if (left.size() == before) return no_text(recursive);
	}
	auto numbered = [](tref n) {
		return canonize_quantifier_ids<node>(type_call_arguments<node>(n));
	};
	rewriter::rules rules;
	for (const auto& [ref, body] : called) {
		const bool formula = tau::get(body).is(tau::wff);
		const size_t type = tau::get(body).get_ba_type();
		const tref head = formula
			? tau::get(tau::wff, tau::get(tau::wff_ref, ref))
			: tau::get_typed(tau::bf,
				tau::get_typed(tau::bf_ref, ref, type), type);
		// the arguments typed as those of the calls, which the matcher
		// compares
		rules.emplace_back(tau::geth(type_call_arguments<node>(head)),
			tau::geth(numbered(body)));
	}
	tref e = numbered(fm);
	rules = order_rules_most_specific_first<node>(
		transform_ref_args_to_captures<node>(
			rr<node>(rules, tau::geth(e))).rec_relations);
	auto called_here = [&calls_of](tref n) {
		return tau::get(n).is(tau::ref)
			&& calls_of.contains(get_rr_sig<node>(n)); };
	// no definition reaches itself, so the rounds end
	while (tau::get(e).find_top(called_here)) {
		check_limits();
		TAU_TRY(e, refuse_undecided_calls<node>(rules, e));
		const tref next = nso_rr_apply<node>(rules, e);
		if (next == e) return no_text(other_types);
		e = next;
	}
	std::map<std::string, size_t> type_of;
	for (tref v : tau::get(e).select_all(is_child<node, tau::io_var>)) {
		const size_t type = tau::get(v).get_ba_type();
		if (type_of.emplace(get_var_name<node>(v), type).first->second != type)
			return no_text(other_types);
	}
	// the starred reads of a formula are decided before its start
	if (tau::get(e).find_top(is<node, tau::weak_mark>))
		return no_text("a definition with or beside a starred read such as "
			"`o1[t+1*]`");
	return r.with_value(unnest_nested_always<node>(
		canonize_quantifier_ids<node>(e)));
}

// How many first steps the start at step 0 writes out for the formula @p fm: up to
// its deepest lookback, or that of the values beside it (start_lookback_beside).
template <NodeType node>
static int_t start_lookback(tref fm) {
	return std::max(zero_lookback<node>(fm),
		static_cast<int_t>(start_lookback_beside));
}

// The text the start at step 0 reads for the formula @p fm: @p fm itself when
// each of its calls says the same at every step (calls_read_their_step), and
// otherwise @p fm with its calls replaced by their bodies (write_calls_out),
// which the start then moves with the rest. An error when a call that has to
// be replaced has no text to stand in its place.
template <NodeType node>
static result<tref> calls_written_for_start(tref fm,
	const call_definitions<node>& stated)
{
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	const auto called = definitions_read_by_calls<node>(fm, stated);
	if (!calls_read_their_step<node>(called, start_lookback<node>(fm)))
		return r.with_value(fm);
	std::string_view why;
	TAU_TRY(tref written, write_calls_out<node>(fm, called, &why));
	if (!written) return r.with_error(code::unsupported_operation,
		"the call of " + std::string(why) + " is not supported yet where "
		"an earlier step is read, as by `o1[t-1]`: write its body in "
		"place of the call",
		{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	LOG_DEBUG << "Calls written out for the start at step 0: "
		<< LOG_FM(written);
	return r.with_value(written);
}

// True while a formula is started that only its negation is decided of, as valid
// decides it: every statement is read there with the opposite sign.
inline thread_local bool decided_by_negation = false;

// The extent of the start of such a formula, with @p on.
struct decided_by_negation_scope {
	const bool saved = decided_by_negation;
	explicit decided_by_negation_scope(bool on) {
		if (on) decided_by_negation = true; }
	~decided_by_negation_scope() { decided_by_negation = saved; }
	decided_by_negation_scope(const decided_by_negation_scope&) = delete;
	decided_by_negation_scope& operator=(const decided_by_negation_scope&)
		= delete;
};

// True while a text is read whose validity is asked, with no command in it to
// say so (api::valid of a string).
inline thread_local bool validity_asked = false;

// The extent of reading such a text.
struct validity_asked_scope {
	const bool saved = std::exchange(validity_asked, true);
	validity_asked_scope() = default;
	~validity_asked_scope() { validity_asked = saved; }
	validity_asked_scope(const validity_asked_scope&) = delete;
	validity_asked_scope& operator=(const validity_asked_scope&) = delete;
};

// Whether a temporal statement that reads ahead stands under a negation in the
// Boolean structure of @p fm, on the left of an implication too, or below a
// connective that reads its sides both ways. With @p negated @p fm stands under one.
template <NodeType node>
static bool reads_ahead_negated(tref fm, bool negated = false) {
	using tau = tree<node>;
	if (!zero_has_temporal<node>(fm) || max_forward_offset<node>(fm) == 0)
		return false;
	tref o = zero_op<node>(fm);
	if (!o) return negated;
	const auto& t = tau::get(o);
	auto at = [&](size_t i, bool n) {
		return reads_ahead_negated<node>(t.child(i), n); };
	if (t.is(tau::wff_neg)) return at(0, !negated);
	if (t.is(tau::wff_and) || t.is(tau::wff_or))
		return at(0, negated) || at(1, negated);
	if (t.is(tau::wff_imply)) return at(0, !negated) || at(1, negated);
	if (t.is(tau::wff_rimply)) return at(0, negated) || at(1, !negated);
	return negated || t.is(tau::wff_equiv) || t.is(tau::wff_xor)
		|| t.is(tau::wff_conditional);
}

// The formula @p fm, which reads nothing back, with every negation above a
// statement that reads ahead moved into the statement, where one stands under a
// negation; @p fm itself elsewhere. With @p negation the negation of @p fm is
// what is decided, and its statements are the ones brought to that form.
//
// A statement delayed by a forward reference keeps its start by a literal, which
// holds only where `&&` and `||` join statements that occur positively
// (pin_written_warm_ups). Under a negation a run lost it where the body folds,
// or two bodies joined do: of `!always (o1[t+1] ^ o1[t]) = o1[t]`, that o1 is 1
// at a step from 1 on, `o1[0] = 1` was taken for that step. A statement that
// reads nothing ahead has no start to lose, and is left as written.
template <NodeType node>
tref negations_moved_in(tref fm, bool negation) {
	using tau = tree<node>;
	const bool apart = max_forward_offset<node>(fm) > 0
		&& (reads_ahead_negated<node>(fm, negation)
			|| tau::get(fm).find_top([](tref n) {
				const auto& t = tau::get(n);
				return (t.child_is(tau::wff_equiv)
						|| t.child_is(tau::wff_xor)
						|| t.child_is(tau::wff_conditional))
					&& zero_has_temporal<node>(n); }));
	if (!apart) return fm;
	use_hooks_guard<node> hooks_off(false);
	if (negation) return tau::build_wff_neg(negated_nnf<node>(fm));
	// an until or a release under the negation reads ahead as well
	const nnf_through_until_scope through_until;
	return zero_nnf<node>(fm, false);
}

// The negation of the formula @p fm; of `!g`, the form the start at step 0 gives a
// formula whose negation is decided, it is g as it stands, whether the hooks run or
// not.
template <NodeType node>
tref negation_decided(tref fm) {
	using tau = tree<node>;
	const tref o = zero_op<node>(fm);
	return o && tau::get(o).is(tau::wff_neg) ? tau::get(o).first()
		: tau::build_wff_neg(fm);
}

// Whether the start at step 0 has to move the calls of @p fm
// (calls_read_their_step) and finds their text only in the command: a recursion
// over an index, as `c[2](0)`, and a body with a starred read, which is decided
// before the start. Every other call is written out where the formula starts
// (calls_written_for_start).
template <NodeType node>
static bool calls_need_the_command(tref fm, const call_definitions<node>& stated) {
	using tau = tree<node>;
	// The comparison that decides a starred read in an argument is in
	// the body, even when the argument is given by an operator value.
	if (has_weak_read<node>(fm) && tau::get(fm).find_top(is<node, tau::wff_ref>))
		return true;
	const auto called = definitions_read_by_calls<node>(fm, stated);
	return calls_read_their_step<node>(called, start_lookback<node>(fm))
		&& std::ranges::any_of(called, [](const auto& d) {
			return get_rr_sig<node>(d.first).offset_arity != 0
				|| tau::get(d.second).find_top(is<node, tau::weak_mark>); });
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

// @p fm, a REPL line or a specification, with the calls written out in each
// formula of @p zero, the formulas that start at step 0, whose calls the
// start has to move and finds no text for (calls_need_the_command), and in each
// formula a decision or a run takes whose calls read a value over time
// (calls_read_a_value_over_time). The text is the one the time check reads
// (expand_calls_for_check): each call replaced by its body by the definitions
// in force when the command runs, so the formula starts as the same formula
// typed without calls does. A command that takes a call
// alone (`sat p()`), in @p calls as a formula, takes that formula. A
// formula stays as written when a call would be left in it, when two copies
// of it in one command read differently, and in a line whose definition
// command may be refused.
template <NodeType node>
static tref zero_write_out_calls(tref fm, const std::set<tref>& zero,
	const trefs& calls, const call_definitions<node>& stated)
{
	using tau = tree<node>;
	std::set<tref> moved;
	for (tref w : zero)
		if (calls_need_the_command<node>(w, stated)) moved.insert(w);
	const auto top = is<node>({ tau::wff, tau::rec_relation });
	for (tref s : input_specifications<node>(fm))
		for (tref w : tau::get(s).select_top(top))
			if (tau::get(w).is(tau::wff)
				&& calls_read_a_value_over_time<node>(w)) moved.insert(w);
	// the calls taken alone, each with the formula it stands for
	subtree_map<node, tref> alone;
	for (tref w : calls)
		if (calls_need_the_command<node>(w, stated)) {
			moved.insert(w);
			alone[tau::get(w)[0].first()] = w;
		}
	if (moved.empty()) return fm;
	const bool line = tau::get(fm).is(tau::cli);
	const trefs commands = line ? tau::get(fm).get_children() : trefs{ fm };
	auto whole = [&](const trefs& parts) {
		return line ? tau::get(tau::get(fm).value, parts) : parts[0]; };
	trefs formulas = commands;
	if (!alone.empty()) for (tref& c : formulas)
		for (tref cmd : tau::get(c).get_children())
			for (tref a : tau::get(cmd).get_children())
				if (alone.contains(a)) {
					c = rewriter::replace<node>(c, alone);
					break;
				}
	bool differ = false, replaces = false;
	const tref written = expand_calls_for_check<node>(whole(formulas),
		differ, false, false, &replaces, true);
	if (!written || differ || replaces) return fm;
	const trefs texts = line ? tau::get(written).get_children()
		: trefs{ written };
	// the parts a text replaces, in the same order in both
	trefs out = commands;
	bool changed = false;
	for (size_t i = 0; i < formulas.size() && i < texts.size(); ++i) {
		const trefs was = tau::get(formulas[i]).select_top(top);
		const trefs now = tau::get(texts[i]).select_top(top);
		if (was.size() != now.size()) continue;
		subtree_map<node, tref> m;
		for (size_t j = 0; j < was.size(); ++j)
			if (was[j] != now[j] && moved.contains(was[j]))
				m[was[j]] = now[j];
		if (m.empty()) continue;
		out[i] = rewriter::replace<node>(formulas[i], m);
		changed = true;
	}
	return changed ? whole(out) : fm;
}

// Whether the formula @p fm calls a definition and, read with the bodies
// @p called of its calls (definitions_read_by_calls), takes updates (it has
// the stream `u`) and reads ahead. delay_alone_for_updates has to see its
// statements then, and those of the bodies: the stream, the read ahead and the
// rule beside it can each stand in a body.
template <NodeType node>
static bool calls_hide_delays_from_updates(tref fm,
	const call_definitions<node>& called)
{
	using tau = tree<node>;
	if (called.empty()) return false;
	bool updates = false, ahead = false;
	auto look = [&](tref part) {
		ahead = ahead || max_forward_offset<node>(part) > 0;
		for (tref v : tau::get(part).select_top(
			is_child<node, tau::io_var>))
				updates = updates || get_var_name<node>(v) == "u";
	};
	look(fm);
	for (const auto& [head, body] : called) look(body);
	return updates && ahead;
}

// The text of a formula read whole that calls registered definitions, as
// delay_alone_for_updates is asked about it: the one the start reads
// (calls_written_for_start), and @p fm with its calls written out also where
// only that question needs them (calls_hide_delays_from_updates). Such a
// formula is delayed before its calls are expanded, so the question cannot wait
// for nso_rr_apply_to_run. One with a call that has no text to stand in its
// place, or that the evaluation has to refuse, stays as it is, and its
// statements share one delay.
template <NodeType node>
static result<tref> calls_written_for_updates(tref fm,
	const call_definitions<node>& stated)
{
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	TAU_TRY(tref text, calls_written_for_start<node>(fm, stated));
	const auto called = definitions_read_by_calls<node>(text, stated);
	if (!calls_hide_delays_from_updates<node>(text, called))
		return r.with_value(text);
	auto written = write_calls_out<node>(text, called);
	return r.with_value(written.has_value() && written.value()
		? written.value() : text);
}

template <NodeType node>
result<tref> start_reads_at_zero(tref fm,
	const call_definitions<node>& stated, bool mark = false)
{
	using tau = tree<node>;
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	TAU_TRY(fm, calls_written_for_start<node>(fm, stated));
	// K counts the reads of streams only. The offsets of a call, as in
	// `p[t-1](x)`, index a recurrence, which the normalizer unrolls to
	// fixed indices: they read no stream and name no step, so they do not
	// count (the streams the body reads do, once it stands in the text).
	const int_t K = start_lookback<node>(fm);
	if (K == 0) return r.with_value(
		negations_moved_in<node>(fm, decided_by_negation));
	// an interval is two comparisons, each with its own reads
	{
		subtree_map<node, tref> m;
		for (tref n : tau::get(fm).select_all([](tref n) {
			return tau::get(n).child_is(tau::bf_interval)
				&& zero_lookback<node>(n) > 0; }))
			if (tref both = comparisons_of_interval<node>(n)) m[n] = both;
		if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	}
	// The instances below are written out at each of the K steps before
	// the lookback, and read up to the step K-1 plus the furthest forward
	// reference: a lookback past zero_start_max_lookback, or a step past
	// the last one an int_t holds, is refused before any is written.
	if (static_cast<size_t>(K) > zero_start_max_lookback)
		return r.with_error(code::unsupported_operation,
			"a read " + std::to_string(K) + " steps before the current "
			"step is not supported, as every statement starts at step 0 "
			"and is written out at each step before its lookback: a "
			"formula may read at most "
			+ std::to_string(zero_start_max_lookback) + " steps back",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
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
	// Without a temporal operator the formula is an invariant B, which the
	// engine reads from its deepest lookback K on: B at the fixed steps 0 to
	// K-1, and B itself, which reads no step before 0 from K on. `o1[t] = 0
	// && (o1[t-1] = 0 || o2[t] = 0) && o1[0] = 1` is asked at step 0 too.
	if (!zero_has_temporal<node>(fm)) {
		trefs instances;
		for (int_t u = 0; u < K; ++u) {
			const zero_value x = zero_at<node>(fm, u, mark);
			if (x.kind == zero_value::open_v)
				return zero_open_read<node>(fm, x);
			if (x.kind == zero_value::t_v) continue;
			instances.push_back(x.kind == zero_value::f_v ? tau::_F()
				: x.fm);
		}
		if (!instances.empty()) ++early_steps_written;
		return r.with_value(instances.empty() ? fm
			: tau::build_wff_and(zero_balanced<node>(instances, 0,
				instances.size(), false), fm));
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
	// negation. A constant in the formula is no part of the question. Where a
	// statement of the negation cannot be started, the formula is started as it
	// stands: a refusal then names the statement as written.
	if (decided_by_negation && !reads_before_start_are_past) {
		const size_t marks = zero_open_marks.size();
		auto refuted = zero_start_statements<node>(
			negated_nnf<node>(fm), K, false, mark);
		if (refuted.has_value()) {
			// the marks are read under the negation in front
			for (size_t i = marks; i < zero_open_marks.size(); ++i)
				zero_open_marks[i].positive = !zero_open_marks[i].positive;
			return r.with_value(tau::build_wff_neg(refuted.value()));
		}
		zero_open_marks.erase(zero_open_marks.begin()
			+ static_cast<std::ptrdiff_t>(marks), zero_open_marks.end());
	}
	fm = zero_nnf<node>(fm, false);
	return zero_start_statements<node>(fm, K, false, mark);
}

// The input @p fm with each call that a command takes alone (`sat rules()`)
// turned into the formula of that call, `sat (rules())`, when the start at
// step 0 has to write the call out (calls_read_their_step): a command's
// argument that is a bare reference is no formula, so nothing could take its
// place there.
template <NodeType node>
static tref lone_calls_as_formulas(tref fm) {
	using tau = tree<node>;
	call_definitions<node> stated;
	for (tref d : tau::get(fm).select_top(is<node, tau::rec_relation>))
		if (tref h = tau::get(d)[0].find_top(is<node, tau::ref>))
			stated.emplace_back(h, tau::get(d).second());
	subtree_map<node, tref> changes;
	for (tref cmd : tau::get(fm).select_top(is<node>({
		tau::sat_cmd, tau::unsat_cmd, tau::valid_cmd,
		tau::realizable_cmd, tau::unrealizable_cmd,
		tau::unrealizable_core_cmd, tau::explain_cmd, tau::run_cmd,
		tau::ltl_cmd })))
	{
		trefs args = tau::get(cmd).get_children();
		bool changed = false;
		for (tref& a : args) {
			if (!tau::get(a).is(tau::ref)) continue;
			const auto called = definitions_read_by_calls<node>(a, stated);
			if (!calls_read_their_step<node>(called, zero_lookback<node>(a)))
				continue;
			// a term's call is no formula
			const rr_sig s = get_rr_sig<node>(a);
			if (std::ranges::none_of(called, [&s](const auto& d) {
				return get_rr_sig<node>(d.first) == s
					&& tau::get(d.second).is(tau::wff); })) continue;
			a = tau::get(tau::wff, tau::get(tau::wff_ref, a));
			changed = true;
		}
		if (changed) changes[cmd] = tau::get(tau::get(cmd).value, args);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

/** @internal @copydoc keep_rule_steps_for_updates @endinternal */
template <NodeType node>
result<tref> keep_rule_steps_for_updates(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !tau::get(fm).is(tau::wff)) return r.with_value(fm);
	tref alone = delay_alone_for_updates<node>(fm);
	if (alone == fm) return r.with_value(fm);
	// no call is left in it: with one it would be fm
	return start_reads_at_zero<node>(alone, {});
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
	struct past_reads_scope {
		const bool saved = std::exchange(reads_before_start_are_past, true);
		~past_reads_scope() { reads_before_start_are_past = saved; }
	};
	const size_t written = early_steps_written;
	auto started = [&] {
		past_reads_scope past;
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
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		const int_t j = off.is(tau::shift) ? -get_io_shift<node>(v)
			: forward_offset<node>(v);
		if (j < 0) before = true;
		return j < 0 ? v : io_var_read_at<node>(v, tau::get_integer(j));
	};
	auto visit = [](tref v) { return !is_temporal_quantifier<node>(v); };
	const tref out = pre_order<node>(n).apply_unique_until_change(fixed, visit);
	return before ? nullptr : out;
}

// @p fm, a REPL line or a specification, with each formula in it that is no
// definition read by commute_quantifiers_over_time, a stream that keeps a
// quantified value in place of the value. Before the start at step 0 and the
// delay, so that the reads this adds are read as those written. A variable
// whose type is not inferred yet is not the one its quantifier binds as a tree,
// so such a formula is left for later.
//
// Beside the `G` that keeps it the value is the one of the current step: in
// `ex v (f(v) = 1 && G (o1[t] = v))` the part f(v) = 1 stands outside every
// temporal operator, and f(o1[t]) = 1 there would be a bare read of t, which
// is refused (missing_temp_quants, check_spec_time) though nobody wrote it. A
// formula of @p at_zero, those a decision or a run takes, is read at step 0,
// so the value is o1[0] there. Any other formula can come to stand at another
// step, as an entry of the history under a `G`, so there the quantifier stays.
template <NodeType node>
static tref keep_quantified_values(tref fm, const std::set<tref>& at_zero) {
	using tau = tree<node>;
	auto over_time = [](tref n) { return is_quantifier_over_time<node>(n); };
	if (!tau::get(fm).find_top(over_time)) return fm;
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
	// The rewrite of a formula replaces it wherever it stands in the line: one
	// that stands in a definition or under another command as well is not
	// written for step 0.
	auto starts_at_zero = [&](tref w) {
		if (!at_zero.contains(w)) return false;
		const trefs others = tau::get(fm).select_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::rec_relation) || (t.is(tau::cli_command)
				&& !(t.has_child() && takes_specification<node>(t.first())));
		});
		return std::none_of(others.begin(), others.end(), [w](tref o) {
			return tau::get(o).find_top([w](tref n) {
				return tau::subtree_equals(n, w); }) != nullptr; });
	};
	subtree_map<node, tref> m;
	for (tref w : tau::get(fm).select_top([](tref n) {
		return tau::get(n).is(tau::rec_relation)
			|| tau::get(n).is(tau::wff); }))
	{
		if (!tau::get(w).is(tau::wff)) continue;
		const trefs qs = tau::get(w).select_all(over_time);
		if (qs.empty() || std::any_of(qs.begin(), qs.end(), [](tref q) {
			return tau::get(tau::get(q)[0].first()).get_ba_type() == 0; }))
				continue;
		// each outermost quantifier over time or temporal operator by itself
		const tref k = keep_parts(w, [&](tref n) {
			return over_time(n) || is_child_temporal_quantifier<node>(n);
		}, [&](tref n) -> tref {
			const tref kept = keep(n);
			// a bare read that was written is refused as before
			if (!reads_bare_time<node>(kept) || reads_bare_time<node>(n))
				return kept;
			if (starts_at_zero(w))
				if (tref z = bare_reads_at_zero<node>(kept)) return z;
			return keep_parts(n, is_child_temporal_quantifier<node>, keep);
		});
		if (k != w) m[w] = k;
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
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
		if (tau::get(o).find_top(is<node, tau::weak_mark>))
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
	{
		subtree_map<node, tref> m;
		for (tref o : tau::get(fm).select_all(is<node, tau::offset>)) {
			const auto& t = tau::get(o);
			if (t.children_size() > 1 && t[1].is(tau::weak_mark)
				&& t[0].is_integer() && t[0].get_integer() == 0)
				m[o] = tau::get(tau::offset, t.child(0));
		}
		if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	}
	// On finite traces a forward read stays at the step it is written at:
	// the LTLf skeleton reads its comparison with a next operator, strong
	// for a plain read and weak for a starred one, so that a plain read
	// past the end of the trace is false. Delaying the clause instead
	// would drop the steps that read past the end. A command line leaves
	// as written a formula with a forward read inside since or trigger: its
	// command reads it under the trace semantics in force when it runs
	// (defer_past_forward_shift).
	// The definitions fm states, as heads and bodies, and the formulas a
	// decision or a run takes: every top-level formula of fm that is
	// neither the head nor the body of a definition.
	auto stated_of = [](tref f) {
		call_definitions<node> out;
		for (tref d : tau::get(f).select_top(is<node, tau::rec_relation>))
			if (tref h = tau::get(d)[0].find_top(is<node, tau::ref>))
				out.emplace_back(h, tau::get(d).second());
		return out;
	};
	auto is_definition_part = [](tref f, tref w) {
		for (tref d : tau::get(f).select_top(is<node, tau::rec_relation>))
			if (w == tau::get(d).first() || w == tau::get(d).second())
				return true;
		return false;
	};
	// The top-level formulas of @p f that start at step 0: those a decision
	// or a run takes (input_specifications) over infinite traces, as the
	// trace semantics stands when its command runs. On a command line a
	// `set ltl-semantics` before the command runs after the parse, so the
	// semantics of each command is read off the line. A formula read over
	// finite traces needs none of it (guard_reads_outside_trace). A command
	// that takes a call alone
	// (`sat p()`) takes the formula the call stands for: the call, written
	// as a formula, goes to @p calls. A formula only sat, unsat or valid
	// take goes to @p marked too: a read before step 0 that does not drop
	// out may stay in it as a mark, which the command bounds
	// (zero_open_mark).
	auto zero_starts = [&](tref f, trefs* calls = nullptr,
		std::set<tref>* marked = nullptr)
	{
		std::set<tref> out;
		if (!start_reads_at_zero_on) return out;
		using tt = typename tau::traverser;
		bool finite = ltl_finite_routing();
		// the argument, its trace semantics, and whether its command
		// bounds a mark
		std::vector<std::tuple<tref, bool, bool>> args;
		for (tref cmd : tau::get(f).select_top(is<node>({
			tau::sat_cmd, tau::unsat_cmd, tau::valid_cmd,
			tau::realizable_cmd, tau::unrealizable_cmd,
			tau::unrealizable_core_cmd, tau::explain_cmd, tau::run_cmd,
			tau::ltl_cmd, tau::set_cmd })))
		{
			if (tau::get(cmd).is(tau::set_cmd)) {
				auto name = tt(cmd) | tau::option_name;
				auto value = tt(cmd) | tau::option_value;
				if (!name || !value
					|| (name | tt::string) != "ltl-semantics")
					continue;
				std::string v = value | tt::string;
				if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
					v = v.substr(1, v.size() - 2);
				// a value set refuses leaves the semantics as it was
				if (v == "finite") finite = true;
				else if (v == "infinite" || v.empty()) finite = false;
				continue;
			}
			const bool bounds = tau::get(cmd).is(tau::sat_cmd)
				|| tau::get(cmd).is(tau::unsat_cmd)
				|| tau::get(cmd).is(tau::valid_cmd);
			for (tref a : tau::get(cmd).children())
				if (tau::get(a).is(tau::wff) || tau::get(a).is(tau::spec)
					|| tau::get(a).is(tau::ref))
					args.emplace_back(a, finite, bounds);
		}
		if (args.empty())
			for (tref a : input_specifications<node>(f))
				args.emplace_back(a, finite, false);
		// The formulas of the argument @p a that start at step 0: the
		// argument itself, or the main formula of a specification.
		auto formulas_of = [&](tref a) {
			trefs ws;
			if (tau::get(a).is(tau::wff)) ws.push_back(a);
			else for (tref w : tau::get(a).select_top(is<node, tau::wff>))
				if (!is_definition_part(f, w)) ws.push_back(w);
			return ws;
		};
		// A formula that another command takes too, or that stands
		// elsewhere in the input (the rewrite replaces it everywhere),
		// gets no mark.
		std::set<tref> unbounded;
		std::map<tref, size_t> taken;
		for (const auto& [a, fin, bounds] : args)
			for (tref w : formulas_of(a))
				if (!bounds || fin) unbounded.insert(w);
				else ++taken[w];
		for (const auto& [w, n] : taken) {
			const tref x = w;
			if (tau::get(f).select_all([x](tref y) { return y == x; })
				.size() != n) unbounded.insert(x);
		}
		for (const auto& [a, fin, bounds] : args) {
			if (fin) continue;
			if (tau::get(a).is(tau::ref)) {
				if (calls) calls->push_back(tau::get(tau::wff,
					tau::get(tau::wff_ref, a)));
				continue;
			}
			for (tref w : formulas_of(a)) {
				out.insert(w);
				if (marked && bounds && !unbounded.contains(w))
					marked->insert(w);
			}
		}
		return out;
	};
	if (start_reads_at_zero_on && tau::get(fm).find_top(is<node, tau::ref>)) {
		use_hooks_guard<node> hooks_off(false);
		trefs calls;
		const std::set<tref> zero = zero_starts(fm, &calls);
		fm = zero_write_out_calls<node>(fm, zero, calls, stated_of(fm));
	}
	if (!keeps_quantifiers_as_written())
		fm = keep_quantified_values<node>(fm, zero_starts(fm));
	// The starred lookbacks of an update, and of the formulas that start at
	// step 0. Elsewhere one reads as a plain read where its clause starts at
	// its step all the same, and any other is refused. The constants an
	// update holds are read on their own (tau_constant_shift).
	if (missing_in_update && !tau_constant_shift && !ltl_finite_routing())
		fm = decide_weak_lookbacks<node>(fm, *missing_in_update, true);
	else if (tau::get(fm).find_top(is<node, tau::weak_mark>)) {
		const step_missing before_zero = [](tref v, int_t j) {
			return !is_io_initial<node>(v) && get_io_shift<node>(v) > j; };
		subtree_map<node, tref> m;
		for (tref w : zero_starts(fm))
			if (tref d = decide_weak_lookbacks<node>(w, before_zero, false);
				d != w) m[w] = d;
		if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	}
	TAU_TRY(fm, strip_covered_weak_lookbacks<node>(fm, ltl_finite_routing()));
	if (ltl_finite_routing()) {
		// A formula a command on the same line takes over infinite traces,
		// after a `set ltl-semantics infinite`, starts at step 0: it is
		// rewritten here, and delayed when the command shifts it.
		trefs calls;
		std::set<tref> marked, over_infinite;
		if (const auto zero = zero_starts(fm, &calls, &marked);
			!zero.empty() || !calls.empty())
		{
			const call_definitions<node> stated = stated_of(fm);
			for (tref c : calls) {
				TAU_TRY([[maybe_unused]] tref z,
					start_reads_at_zero<node>(c, stated));
			}
			subtree_map<node, tref> m;
			for (tref w : zero) {
				TAU_TRY(tref z, start_reads_at_zero<node>(w, stated,
					marked.contains(w)));
				over_infinite.insert(z);
				if (z != w) m[w] = z;
			}
			if (!m.empty()) fm = rewriter::replace<node>(fm, m);
		}
		// Now, and not when the command runs: until then a hook can write
		// `x <= 0` over one bit as `x = 0`, which is another comparison where
		// x is missing.
		if (!reads_as_written)
			warn_reads_outside_trace<node>(fm, r, true, true);
		trace_guards<node> guards;
		guards.over_infinite = &over_infinite;
		TAU_TRY(fm, comparisons_over_finite<node>(fm, guards));
		return r.with_value(fm);
	}
	// On infinite traces no read falls past the end: a starred read means
	// the same as a plain one.
	fm = conditions_unmarked<node>(strip_weak_marks<node>(fm));
	if (start_reads_at_zero_on) fm = lone_calls_as_formulas<node>(fm);
	// a comparison that waited for its star, and a definition or an entry kept
	// as it was typed
	if (!reads_untyped && tau::get(fm).find_top(pack_lowers<node>)) {
		TAU_TRY(fm, pack_lower_readings<node>(fm));
	}
	// the bodies of the definitions in fm
	trefs bodies;
	for (tref d : tau::get(fm).select_top(is<node, tau::rec_relation>))
		bodies.push_back(tau::get(d).second());
	// A definition that reads ahead cannot be delayed on its own: its
	// body is read inside the clause that calls it, which the delay of the
	// body does not move (a predicate `q(x) := o1[t+1] = x` called in
	// `always (q(1) || o2[t] = 1)`), and a function body is not visited at
	// all. Nor can a clause that calls a definition be delayed with the
	// call unexpanded, whatever the body: the delay moves the streams of
	// the clause back, not those of the body, and the operators the body
	// brings in decide how the clause is scoped and grouped (a future
	// operator scopes the bare conjuncts beside it as `always`, so that a
	// clause with since or trigger joins the always part, and without one
	// a call beside a since would be wrapped in `always`, its F read as
	// G F). Read whole (a file, a string given to the API), a
	// specification that states definitions is read as a command line
	// reads one: every definition, and every formula that calls one, is
	// left as written, and nso_rr_apply delays the formula once its calls
	// are expanded, as the same formula written in place
	// (shift_forward_references_of_wff scopes it first when the expansion
	// brought in its future operator).
	const bool at_call_site = !defer_past_forward_shift && !bodies.empty();
	const call_definitions<node> stated = stated_of(fm);
	trefs calls;
	std::set<tref> marked;
	const std::set<tref> zero = zero_starts(fm, &calls, &marked);
	// A call a command takes alone is started as a formula when its body
	// has to be (lone_calls_as_formulas), and kept as it is otherwise.
	for (tref c : calls) {
		TAU_TRY([[maybe_unused]] tref z,
			start_reads_at_zero<node>(c, stated));
	}
	// The always statements of a formula that starts at step 0 are
	// delayed as one group (shift_forward_references_of_wff). While a
	// command line or a specification is read, any other formula keeps the
	// old grouping: one a command takes over finite traces, which sees what
	// it saw before the start at step 0, and one no decision or run takes
	// there, such as one stored in the history, which a later command reads
	// again (repl_evaluator::get_spec_as_written). Read later, by a command
	// that shifts it over infinite traces, a formula has the group. One
	// read over finite traces keeps the old grouping.
	auto joint_always = [&](tref w) {
		if (ltl_finite_reading()) return false;
		if (start_reads_at_zero_on && !zero.contains(w)) return false;
		return true;
	};
	// The formula @p w of the line as its command reads it, started and delayed.
	// With @p refutes the command decides the negation of @p w.
	auto shifted = [&](tref w, bool refutes) -> result<tref> {
		result<tref> r;
		const bool body = std::ranges::find(bodies, w) != bodies.end();
		// A formula that a decision or a run takes over infinite traces
		// starts at step 0, as written, before any delay: a definition is
		// not started, it is read where it is called.
		tref z = w;
		if (zero.contains(w)) {
			const decided_by_negation_scope negated(refutes);
			TAU_TRY(z, start_reads_at_zero<node>(w, stated,
				marked.contains(w)));
			if (!marked.contains(w)) {
				// A rule keeps its step under an update whether it
				// has a name or not. The calls the start left are
				// expanded later on a command line and in a
				// specification that states definitions, and the
				// question is asked again then
				// (nso_rr_apply_to_run).
				const bool expanded_later =
					defer_past_forward_shift || !bodies.empty();
				TAU_TRY(tref text, expanded_later
					? calls_written_for_start<node>(w, stated)
					: calls_written_for_updates<node>(w, stated));
				TAU_TRY(tref alone,
					keep_rule_steps_for_updates<node>(text));
				if (alone != text) z = alone;
			}
		}
		// A command line leaves a definition as written: the command
		// that calls it shifts it with the formula it is expanded in.
		if (body && defer_past_forward_shift) return r.with_value(w);
		// A formula that calls a definition is delayed once its calls
		// are expanded (nso_rr_apply), started at step 0 here.
		if (at_call_site && (body
			|| tau::get(z).find_top(is<node, tau::ref>)))
				return r.with_value(z);
		TAU_TRY(tref s,
			shift_forward_references_of_wff<node>(z, joint_always(w)));
		return r.with_value(s);
	};
	// valid decides the negation of its formula. The same formula can stand
	// under another command of the line, which reads it as it is written, and a
	// replaced node is not descended into: a valid command is replaced whole.
	const bool refuted = validity_asked && !tau_constant_shift
		&& !tau_value_shift;
	subtree_map<node, tref> changes;
	for (tref x : tau::get(fm).select_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) || t.is(tau::valid_cmd); }))
	{
		if (tau::get(x).is(tau::wff)) {
			TAU_TRY(tref s, shifted(x, refuted));
			if (s != x) changes[x] = s;
			continue;
		}
		subtree_map<node, tref> own;
		for (tref w : tau::get(x).select_top(is<node, tau::wff>)) {
			TAU_TRY(tref s, shifted(w, true));
			if (s != w) own[w] = s;
		}
		if (!own.empty()) changes[x] = rewriter::replace<node>(x, own);
	}
	return r.with_value(changes.empty() ? fm
		: rewriter::replace<node>(fm, changes));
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
