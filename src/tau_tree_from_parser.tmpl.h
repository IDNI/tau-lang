// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_FROM_PARSER_TMPL_H__
#define __IDNI__TAU__TAU_TREE_FROM_PARSER_TMPL_H__

#include <cstring>
#include <fstream>
#include "floating_point/float_calls.h" // the formats and the operations
#include <set>

#include "tau_tree.h"
#include "ltl_aba_limits.h" // defer_past_forward_shift_scope
#include "overflow_mode.h"
#include "declared_names.h"
#include "engine_streams.h"
#include "parse_error_hint.h" // letters_constant_note
#include "second_order/so_link_operators.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "from_parser"

namespace idni::tau_lang {

// A relative read under a temporal operator is already bound. Stop at
// quoted constants too, since the expression inside has its own time.
template <NodeType node>
bool open_time_fragment(tref fm, bool stored = false) {
	using tau = tree<node>;
	if (!fm || !tau::get(fm).find_top_until([stored](tref n) {
		const auto& t = tau::get(n);
		// The scope a call needs depends on the definition at use.
		if (stored && t.is(tau::ref)) return true;
		if (t.is(tau::constraint)) return true;
		if (!t.is(tau::io_var)) return false;
		const tref off = t.child(1);
		return !off || !tau::get(off).has_child() || !tau::get(off)[0].is_integer();
	}, [](tref n) {
		return is_temporal_quantifier<node>(n) || tau::get(n).is(tau::ba_constant);
	})) return false;
	return true;
}

// @p fm, a REPL line, with the formula of each command that stores it in the
// history with its time open (open_time_fragment) written under `always`,
// for the checks of the parse only. A stored formula is a term, not a
// specification: it gets its time scope where a command uses it (`always
// %1`, or a formula around it), and the refusal of a time t outside every
// temporal operator and the warning about a part read at step 0 only are
// made where a command decides or runs it. Under `always` every part of it
// is scoped, and every other check reads it as written. The line keeps the
// command as typed (tree::get, history_lookup). Commands are rebuilt by
// position: the same formula as an argument of a decision is left as is.
template <NodeType node>
tref stored_fragments_under_always(tref fm) {
	using tau = tree<node>;
	if (!fm || !tau::get(fm).is(tau::cli)) return fm;
	trefs commands = tau::get(fm).get_children();
	bool changed = false;
	for (tref& c : commands) {
		const auto& cmd = tau::get(c);
		if (!cmd.child_is(tau::history_store_cmd)
			|| !cmd[0].child_is(tau::wff)
			|| !open_time_fragment<node>(c, true)) continue;
		trefs store = cmd[0].get_children();
		store[0] = tau::build_wff_always(store[0]);
		trefs parts = cmd.get_children();
		parts[0] = tau::get(cmd[0].value, store);
		c = tau::get(cmd.value, parts);
		changed = true;
	}
	return changed ? tau::get(tau::cli, commands) : fm;
}

// The REPL line @p shifted, whose forward references are shifted, with each
// command that gives its formula back or stores it read again from @p typed, the
// line before the shift, with its quantifiers as written
// (quantified_values_as_written). The checks of the parse are made on the line
// shifted whole, so such a command is refused as the others are. Commands are
// rebuilt by position: the same formula as an argument of a decision is left as
// is.
template <NodeType node>
result<tref> with_quantifiers_given_back(tref typed, tref shifted) {
	using tau = tree<node>;
	result<tref> r;
	if (!tau::get(typed).is(tau::cli)) return r.with_value(shifted);
	const defer_past_forward_shift_scope defer;
	const start_reads_at_zero_scope zero;
	const quantified_values_as_written_scope as_written;
	const auto gives_back = is<node>({ tau::history_store_cmd,
		tau::subst_cmd, tau::inst_cmd, tau::select_cmd,
		tau::subformulas_cmd, tau::whatis_cmd });
	trefs commands = tau::get(shifted).get_children();
	bool changed = false;
	for (size_t i = 0; i < commands.size(); ++i) {
		const auto& cmd = tau::get(typed)[i];
		if (!cmd.has_child() || !gives_back(cmd.first())
			|| !cmd.find_top(is_quantifier_over_time<node>)) continue;
		auto again = shift_forward_references<node>(
			tau::get(tau::cli, trefs{ cmd.get() }));
		// its warnings are those of the line shifted whole
		if (!again.has_value()) return again;
		commands[i] = tau::get(again.value()).first();
		changed = true;
	}
	return r.with_value(changed ? tau::get(tau::cli, commands) : shifted);
}

/// The parse-tree wrappers for a formula, including operands of a disjunction.
inline bool is_parsed_wff(size_t nt) {
	return nt == tau_parser::wff || nt == tau_parser::wff_or_operand
		|| nt == tau_parser::wff_or_rhs || nt == tau_parser::wff_or_tail
		|| nt == tau_parser::and_item;
}

/// Whether a history reference right below a node of the kind @p nt stands for
/// the stored formula as it was typed. The others take the entry itself: to
/// show it, to solve it, or to replace parts of it, where a pattern such as
/// `o1[t] = 0` is no part of the specification.
inline bool reads_history_as_typed(size_t nt) {
	return nt != tau_parser::history_print_cmd
		&& nt != tau_parser::explicit_cmd
		&& nt != tau_parser::explicit_valid_cmd
		&& nt != tau_parser::solve_cmd && nt != tau_parser::lgrs_cmd
		&& nt != tau_parser::subst_cmd && nt != tau_parser::subst_group
		&& nt != tau_parser::inst_cmd && nt != tau_parser::inst_group;
}

/// The parse-tree wrappers for a term: a rule per level of precedence.
inline bool is_parsed_bf(size_t nt) {
	switch (nt) {
		case tau_parser::bf:
		case tau_parser::bf_add_level:
		case tau_parser::bf_mul_level:
		case tau_parser::bf_nor_level:
		case tau_parser::bf_xnor_level:
		case tau_parser::bf_nand_level:
		case tau_parser::bf_or_level:
		case tau_parser::bf_xor_level:
		case tau_parser::bf_xor_first:
		case tau_parser::bf_and_level:
		case tau_parser::bf_and_first:
		case tau_parser::bf_factor: return true;
		default: return false;
	}
}

/// The largest step, offset, index, width or count of a specification: half
/// the range of int_t, so that the sum of two of them is exact.
inline constexpr uint64_t max_count_literal = static_cast<uint64_t>(
	std::numeric_limits<int_t>::max() / 2);
/// The largest history position, `%N`: one that size_t holds on every
/// target, wasm32 included.
inline constexpr uint64_t max_history_position =
	std::numeric_limits<uint32_t>::max();
/// What a literal above max_count_literal is refused with.
inline const std::string& count_out_of_range() {
	static const std::string m = "numeric literal is out of range: a step, "
		"offset, index, width or count is at most "
		+ std::to_string(max_count_literal);
	return m;
}
/// What a history position above max_history_position is refused with.
inline const std::string& history_position_out_of_range() {
	static const std::string m = "numeric literal is out of range: a history "
		"position is at most " + std::to_string(max_history_position);
	return m;
}

// The uninterpreted constant <:c> that @p root binds, with a description of
// the binding, or nullptr when there is none. A constant is a symbol of the
// signature: binding it would make a second object of the same name. It is
// bound when it stands as the variable of a quantifier (ex, all, fex, fall)
// or as a whole argument of a definition head, a formal parameter. A
// constant elsewhere in a head (inside a pattern, an offset or a fallback)
// or in the index of a bound stream variable binds nothing.
template <NodeType node>
std::pair<tref, const char*> bound_uconst(tref root) {
	using tau = tree<node>;
	auto as_uconst = [](tref t) -> tref {
		if (tau::get(t).is(tau::bf) && tau::get(t).children_size() == 1)
			t = tau::get(t).first();
		return tau::get(t).is(tau::variable)
			&& tau::get(t).child_is(tau::uconst_name) ? t : nullptr;
	};
	auto binders = tau::get(root).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff_all) || t.is(tau::wff_ex)
			|| t.is(tau::bf_fall) || t.is(tau::bf_fex)
			|| t.is(tau::rec_relation);
	});
	for (tref b : binders) {
		const auto& t = tau::get(b);
		if (!t.is(tau::rec_relation)) {
			if (tref c = as_uconst(t.first()))
				return { c, "by a quantifier" };
			continue;
		}
		// the head's own reference, not one in a pattern of it
		tref ref = tau::get(t.first()).is(tau::ref) ? t.first()
			: tau::get(t.first()).find_top(is<node, tau::ref>);
		tref args = ref ? tau::get(ref).find_top(is<node, tau::ref_args>)
			: nullptr;
		if (args) for (tref arg : tau::get(args).get_children())
			if (tref c = as_uconst(tau::get(arg).is(tau::ref_arg)
					&& tau::get(arg).children_size() == 1
					? tau::get(arg).first() : arg))
				return { c, "as a parameter of a definition" };
	}
	return { nullptr, nullptr };
}

// A reference under @p root that carries both an index and a fixpoint
// fallback, or nullptr when there is none. A fallback picks an iterate where
// a fixed point is evaluated, so it belongs to a call written without an
// index (README, the calculation of a fixpoint); inference rebuilds a
// fallback call without its index, which would make it another call.
template <NodeType node>
tref indexed_call_with_fallback(tref root) {
	using tau = tree<node>;
	return tau::get(root).find_top([](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::ref)) return false;
		bool index = false, fallback = false;
		for (tref c : t.get_children()) {
			index = index || tau::get(c).is(tau::offsets);
			fallback = fallback || tau::get(c).is(tau::fp_fallback);
		}
		return index && fallback;
	});
}

// The name of the first definition under @p root whose head is named by a
// prefix temporal operator word, or the empty string when there is none.
// The grammar reads a call of such a name whose argument is also a formula,
// `G(p(x))`, as the operator over the parenthesized formula, so a definition
// of that name could be called only by some of its calls. The names are
// reserved instead: no definition takes one. The words are the grammar's
// temporal_word (parser/tau.tgf); a name that only starts with one, such as
// Ok, is not reserved, and the grammar never reads its call as the operator.
template <NodeType node>
std::string temporal_word_definition(tref root) {
	using tau = tree<node>;
	for (tref d : tau::get(root).select_all(is<node, tau::rec_relation>)) {
		const auto& t = tau::get(d);
		tref ref = tau::get(t.first()).is(tau::ref) ? t.first()
			: tau::get(t.first()).find_top(is<node, tau::ref>);
		if (!ref || !tau::get(ref).child_is(tau::sym)) continue;
		const std::string name = tau::get(ref).first_tree().get_string();
		if (is_temporal_word(name)) return name;
	}
	return {};
}

// The head of a definition that no call finds, or null: a definition of `min(x, y)`
// or `max(x, y)`, which are the builtin operations whatever is defined. One with
// an index, `max[0](x, y)`, is found by its calls, and so is a definition with the
// name of any other builtin operation (declared_names.h).
template <NodeType node>
tref definition_no_call_finds(tref root) {
	using tau = tree<node>;
	for (tref d : tau::get(root).select_all(is<node, tau::rec_relation>)) {
		tref head = tau::get(d).first();
		tref ref = tau::get(head).is(tau::ref) ? head
			: tau::get(head).find_top(is<node, tau::ref>);
		if (!ref || !tau::get(ref).child_is(tau::sym)) continue;
		const std::string name = tau::get(ref).first_tree().get_string();
		if (name != "min" && name != "max") continue;
		bool indexed = false;
		size_t arguments = 0;
		for (tref c : tau::get(ref).children())
			if (tau::get(c).is(tau::offsets)) indexed = true;
			else if (tau::get(c).is(tau::ref_args))
				arguments = tau::get(c).children_size();
		if (!indexed && arguments == 2) return ref;
	}
	return nullptr;
}

// The error for the constant @p c that bound_uconst found bound @p where.
template <NodeType node>
std::string bound_uconst_message(tref c, const char* where) {
	using tau = tree<node>;
	return "The constant "
		+ TAU_TO_STR(tau::get(tau::variable, tau::get(c).first()))
		+ " cannot be bound " + where + ": a constant is a symbol of "
		"the signature and names one object everywhere. Use a variable.";
}

template <NodeType node>
result<tref> nso_rr_apply(const rr<node>&);

/// What a specification of several statements says when one of them is a term.
inline constexpr std::string_view several_statements_with_a_term =
	"Multiple main formulas: a specification of several statements is the "
	"conjunction of formulas, and a term is none";

// The children @p ch of a specification as those of one with a single main
// formula: of `A. B.` the conjunction of its statements, as written, each
// definition that stands between them with the definitions before them.
template <NodeType node>
result<trefs> join_statements(const trefs& ch) {
	using tau = tree<node>;
	result<trefs> r;
	trefs mains, defs, rest;
	bool apart = false;
	for (tref c : ch) {
		const auto& t = tau::get(c);
		if (t.is(tau::main)) mains.push_back(c);
		else if (t.is(tau::definitions))
			for (tref d : t.get_children()) defs.push_back(d);
		else if (t.is(tau::rec_relation)) defs.push_back(c), apart = true;
		else rest.push_back(c);
	}
	if (mains.size() < 2 && !apart) return r.with_value(ch);
	tref whole = nullptr;
	for (tref m : mains) {
		tref statement = tau::get(m).first();
		if (mains.size() > 1 && !tau::get(statement).is(tau::wff))
			return r.with_error(code::parse_error,
				several_statements_with_a_term, {{label::value,
					truncate_for_message(TAU_TO_STR(statement))}});
		whole = whole ? tau::build_wff_and(whole, statement) : statement;
	}
	trefs joined;
	if (!defs.empty()) joined.push_back(tau::get(tau::definitions, defs));
	if (whole) joined.push_back(tau::get(tau::main, whole));
	joined.insert(joined.end(), rest.begin(), rest.end());
	return r.with_value(std::move(joined));
}

enum class constant_reading { enclosing, value, as_written };

// Defined in normalizer.tmpl.h.
template <NodeType node>
result<tref> apply_definitions_in_force(const rr<node>& own,
	const rewriter::rules& around, constant_reading how = constant_reading::value);

// @p fm with each constant of type tau in it that a definition of @p around takes a call of
// written out, by the definitions in force there (apply_definitions_in_force). The literals
// of a set expression and the constants inside a constant are read so too.
template <NodeType node>
result<tref> with_enclosing_definitions(tref fm, const rewriter::rules& around,
	constant_reading how = constant_reading::enclosing)
{
	using tau = tree<node>;
	result<tref> r;
	using constant = typename node::constant;
	auto holds_programs = [](tref n) { return tau::get(n).is_ba_constant()
		&& is_tau_type<node>(tau::get(n).get_ba_type()); };
	auto written_out = [&](const auto& v) -> result<std::optional<constant>> {
		using BA = std::decay_t<decltype(v)>;
		result<std::optional<constant>> r;
		if constexpr (is_tau_ba_v<BA>) {
			if (v.term) {
				const tref term = v.term->get();
				TAU_TRY(tref inner,
					with_enclosing_definitions<node>(term, around, how));
				if (inner == term) return r.with_value(std::nullopt);
				TAU_TRY(auto with, tau_with_term(v, inner));
				return r.with_value(constant(std::in_place_type<BA>,
					std::move(with)));
			}
			if (!v.nso_rr.main || (!tau::get(text_of<node>(v.nso_rr))
					.find_top(is_calling_constant<node>)
				&& ((how == constant_reading::enclosing && around.empty())
					|| !tau::get(v.nso_rr.main)
					.find_top([&](tref n) {
						return tau::get(n).is(tau::ref)
							|| holds_programs(n); }))))
				return r.with_value(std::nullopt);
			// as in apply_defs_to_constant
			use_hooks_guard<node> hooks(how != constant_reading::as_written);
			tau_constant_shift_scope constant_shift(true);
			TAU_TRY(tref whole,
				apply_definitions_in_force<node>(v.nso_rr, around, how));
			if (!whole) return r.with_value(std::nullopt);
			return r.with_value(constant(std::in_place_type<BA>,
				BA(BA{ whole }, false, v.written_relative)));
		} else return r.with_value(std::nullopt);
	};
	subtree_map<node, tref> changes;
	for (tref c : tau::get(fm).select_all(holds_programs)) {
		const auto& t = tau::get(c);
		if (!t.get_ba_constant_id()) continue; // not read yet
		TAU_TRY(auto value, std::visit(written_out, t.get_ba_constant()));
		if (value) changes[c] = tau::get_ba_constant(*value, t.get_ba_type());
	}
	return r.with_value(changes.empty() ? fm
		: rewriter::replace<node>(fm, changes));
}

// @p root with the calls in the constants of type tau of each specification in it that
// a definition of that specification takes written out (with_enclosing_definitions). A
// constant is a leaf of the specification: its definitions reach no call inside it
// otherwise, and the closure check (has_open_tau_fm_in_constant) would refuse it. The
// definitions stay the specification's: nothing is registered in the session, and an
// equal constant in another specification is not rewritten. A constant that is read
// while the text around it is typed waits for the definitions of that text. In a text
// that states none, only the constants that hold one that waited are written out.
template <NodeType node>
result<tref> expand_enclosing_definitions(tref root, io_context<node>* ctx,
	size_t session = 0)
{
	using tau = tree<node>;
	result<tref> r;
	if (!texts_around.empty() || !holds_tau_value<node>(root))
		return r.with_value(root);
	// the specification is rebuilt as it was read; only the expansion
	// runs with the hooks
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> specs;
	trefs texts = tau::get(root).select_top(is<node, tau::spec>);
	// a formula or a term read by itself
	if (texts.empty() && is<node>({ tau::bf, tau::wff })(root)) texts.push_back(root);
	for (tref sp : texts) {
		// A command joins the session for typing. Each quotation reads
		// those bodies again with its own heads in scope.
		size_t skip = session;
		// put in place as in tau_spec::build
		placed_definitions<node> placed;
		if (tau::get(sp).child_is(tau::definitions)) {
			for (const auto& rule : get_rec_relations<node>(ctx ? *ctx
				: *definitions<node>::instance().get_io_context(), sp)) {
				if (skip) --skip;
				else placed.put(rule, true);
			}
		}
		TAU_TRY(tref with, with_enclosing_definitions<node>(sp, placed.rules,
			session ? constant_reading::value : constant_reading::enclosing));
		if (with != sp) specs[sp] = with;
	}
	return r.with_value(specs.empty() ? root
		: rewriter::replace<node>(root, specs));
}

//------------------------------------------------------------------------------
// The semantic operators -, &&& and ||| act on
// sets of programs (complement, intersection, union), where !, && and || act
// on traces. They are allowed only at the top level of a specification or
// of a constant's body, above every syntactic operator: a specification is
// then a semantic expression whose sides are formulas. Each is the
// operation of type tau on the values of its sides, the sets of programs
// that realize them: -S is {S}:tau', S1 &&& S2 is {S1}:tau & {S2}:tau and
// S1 ||| S2 is {S1}:tau | {S2}:tau. The sides are typed as the formulas they
// are, with the command, so that a stream has one type in the whole
// specification. Typed, each becomes its constant (with_program_sets), with
// the definitions of its specification if it calls one, as the constant
// { defs. side } has them.
template <NodeType node>
bool is_semantic_operator(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff_semantic_neg) || t.is(tau::wff_sem_and)
		|| t.is(tau::wff_sem_or);
}

/// The refusal of a semantic operator below a syntactic one.
inline const std::string& semantic_operator_nested_message() {
	static const std::string m = "the semantic operators -, &&& and ||| "
		"are allowed only at the top level of a specification or of a "
		"constant's body: not under another operator, a quantifier or a "
		"definition, nor in a stream value";
	return m;
}

/// The semantic expressions of @p root, each with its specification or nullptr.
/// An error if a semantic operator stands under another one.
template <NodeType node>
result<std::vector<std::pair<tref, tref>>> semantic_expressions(tref root) {
	using tau = tree<node>;
	result<std::vector<std::pair<tref, tref>>> r;
	// The top of each semantic expression, a wff whose child is a
	// semantic operator with only commands, specifications and
	// other semantic operators above it, with the specification it is the
	// main of, if any; the first nested one.
	std::vector<std::pair<tref, tref>> tops;
	tref spec = nullptr;
	tref nested = nullptr;
	auto keeps_top = [](const tau& t) {
		return t.is(tau::wff) || t.is(tau::spec) || t.is(tau::main)
			|| t.is(tau::start) || t.is(tau::cli)
			|| t.is(tau::cli_command) || t.is(tau::sat_cmd)
			|| t.is(tau::unsat_cmd) || t.is(tau::valid_cmd)
			|| t.is(tau::realizable_cmd)
			|| t.is(tau::unrealizable_cmd)
			|| t.is(tau::unrealizable_core_cmd)
			|| t.is(tau::explain_cmd) || t.is(tau::run_cmd)
			|| t.is(tau::ltl_cmd) || t.is(tau::history_store_cmd)
			|| t.is(tau::explicit_cmd)
			|| t.is(tau::explicit_valid_cmd);
	};
	std::function<void(tref, bool, bool)> walk =
		[&](tref n, bool top, bool inside) {
		if (nested) return;
		const auto& t = tau::get(n);
		if (is_semantic_operator<node>(n)) {
			if (!top) { nested = n; return; }
			for (tref c : t.children()) walk(c, true, true);
			return;
		}
		if (!inside && top && t.is(tau::wff) && t.has_child()
			&& is_semantic_operator<node>(t.first()))
		{
			tops.emplace_back(n, spec);
			walk(t.first(), true, true);
			return;
		}
		const bool k = top && keeps_top(t);
		const tref outer = spec;
		if (t.is(tau::spec)) spec = n;
		for (tref c : t.children()) walk(c, k, inside);
		spec = outer;
	};
	walk(root, true, false);
	if (nested) {
		// The grammar gives an unparenthesized argument of solve
		// priority over an option, so `solve --min x = y` reads as
		// `- - (m & i & n & x = y)`; beside a binary operator the
		// negations sit on its first operand. Name the form that
		// passes the option.
		const auto& t = tau::get(nested);
		auto under_solve = [&] {
			for (tref s : tau::get(root).select_all(
				is<node, tau::solve_cmd>))
				if (tau::get(s).find_top([&](tref x) {
					return x == nested; })) return true;
			return false;
		};
		if (t.is(tau::wff_semantic_neg) && t.has_child()
			&& tau::get(t.first()).child_is(tau::wff_semantic_neg)
			&& under_solve())
				return r.with_error(code::invalid_argument,
					"solve read `--` as two semantic negations of "
					"its formula; put the formula in parentheses to "
					"pass an option: solve --min (x = y)");
		return r.with_error(code::invalid_argument,
			semantic_operator_nested_message(),
			{{label::value, truncate_for_message(TAU_TO_STR(nested))}});
	}
	return r.with_value(std::move(tops));
}

/// Refuses the semantic operators of @p root where they are not allowed, and the
/// sides that no run plays.
template <NodeType node>
result<bool> check_semantic_operators(tref root) {
	using tau = tree<node>;
	result<bool> r;
	if (!root || !tau::get(root).find_top(is_semantic_operator<node>))
		return r.with_value(true);
	if constexpr (!pack_has_tau_ba_v<node>)
		return r.with_error(code::invalid_argument, "the semantic "
			"operators -, &&& and ||| need the tau algebra");
	// a semantic operator inside a constant's own formula, or in a
	// stream value (an update), is under the operators around it
	if (!semantic_operators_allowed) return r.with_error(
		code::invalid_argument, semantic_operator_nested_message());
	TAU_TRY(auto tops, semantic_expressions<node>(root));
	if (tau_constant_body_depth) return r.with_value(true);
	// A side of a specification is played from step 0, and it becomes a
	// constant of type tau, which would read a fixed step before step 0 as a
	// value of the past the program chooses, as the sides inside a
	// constant's braces do.
	for (const auto& [top, spec] : tops) {
		for (tref v : tau::get(top).select_all(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
				return r.with_error(code::unsupported_operation,
					"the stream position " + TAU_TO_STR(v)
					+ " is before step 0, which no run plays",
					{{label::value, truncate_for_message(
						TAU_TO_STR(top))}});
		warn_dead_time_constraints<node>(top, r);
	}
	return r.with_value(true);
}

/// The constant `{ S }:tau` of the typed specification @p spec, as the reading
/// of a constant gives that of its text (tau_ba.tmpl.h).
template <NodeType node>
result<tref> constant_of_specification(tref spec);

/// @p root, typed, with each semantic expression as the term over the constants of
/// its sides. @p terms holds those terms in the order of the expressions: one
/// that is there already is taken.
template <NodeType node>
result<tref> desugar_semantic_operators(tref root, trefs& terms) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	TAU_TRY(auto tops, semantic_expressions<node>(root));
	subtree_map<node, tref> changes;
	const size_t type = tau_type_id<node>();
	for (size_t i = 0; i < tops.size(); ++i) {
		const auto& [top, spec] = tops[i];
		const tref defs = spec ? tt(spec) | tau::definitions | tt::ref : nullptr;
		std::function<result<tref>(tref)> term = [&](tref w) -> result<tref> {
			result<tref> r;
			const auto& t = tau::get(w);
			if (t.child_is(tau::wff)) return term(t.first());
			if (is_semantic_operator<node>(t.first())) {
				// the sides are folded as constants are, the term
				// over them stays as it was written
				const auto& o = t[0];
				trefs sides;
				for (tref c : o.children()) {
					TAU_TRY(tref side, term(c));
					sides.push_back(side);
				}
				use_hooks_guard<node> hooks_off(false);
				return r.with_value(tau::get_typed(tau::bf,
					tau::get_typed(o.is(tau::wff_semantic_neg)
						? tau::bf_neg : o.is(tau::wff_sem_and)
						? tau::bf_and : tau::bf_or, sides, type), type));
			}
			trefs parts;
			// a constant of type tau in the side can hold the call
			if (defs && t.find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::ref) || (t.is_ba_constant()
					&& is_tau_type<node>(t.get_ba_type())); }))
			{
				trefs called;
				for (tref d : tau::get(defs).children())
					if (tau::get(d).is(tau::rec_relation))
						called.push_back(d);
				if (!called.empty()) parts.push_back(
					tau::get(tau::definitions, called));
			}
			parts.push_back(tau::get(tau::main,
				tau::trim_right_sibling(w)));
			return constant_of_specification<node>(
				tau::get(tau::spec, parts));
		};
		if (i == terms.size()) {
			TAU_TRY(tref made, term(top));
			terms.push_back(made);
		}
		// in its own specification: the same expression can stand in
		// another one, with other definitions
		use_hooks_guard<node> hooks_off(false);
		if (spec) changes[spec] = rewriter::replace<node>(spec, top, terms[i]);
		else changes[top] = terms[i];
	}
	use_hooks_guard<node> hooks_off(false);
	return r.with_value(rewriter::replace<node>(root, changes));
}

/** @internal @copydoc with_program_sets @endinternal */
template <NodeType node>
std::pair<tref, subtree_map<node, size_t>> with_program_sets(
	std::pair<tref, subtree_map<node, size_t>> typed,
	const type_inference_options& options)
{
	if constexpr (pack_has_tau_ba_v<node>) {
		// no constant is read while the streams of a command are typed
		if (!typed.first || (tau_stream_typing_in_force
				&& tau_stream_typing_in_force->typing)
			|| !tree<node>::get(typed.first).find_top(
				is_semantic_operator<node>)) return typed;
		trefs terms;
		auto made = desugar_semantic_operators<node>(typed.first, terms);
		if (made.has_value()) {
			typed.first = made.value();
			// the same constants in the tree as it was typed
			if (!options.as_typed || !*options.as_typed) return typed;
			made = desugar_semantic_operators<node>(*options.as_typed, terms);
			if (made.has_value())
				return *options.as_typed = made.value(), typed;
		}
		if (options.diagnostics)
			options.diagnostics->append(std::move(made).report());
		else LOG_ERROR << std::move(made).report();
		return { nullptr, {} };
	}
	return typed;
}

/// The products of the parse tree @p shaped of @p text that are written without
/// `&` and with a parenthesis after the space, `f (0)`: they look like an
/// application of the first factor. The tree has lost how they are written.
inline std::unordered_set<tref> products_like_applications(tref shaped,
	const std::string& text)
{
	using parse_tree = tau_parser::tree;
	std::unordered_set<tref> out;
	// most texts have no such place: after `(` and a space before it comes
	// an operator. A comment can stand there as well
	bool any = text.find('#') != text.npos;
	for (size_t i = text.find('('); !any && i != text.npos;
		i = text.find('(', i + 1))
	{
		const size_t p = i ? text.find_last_not_of(" \t\r\n\v\f", i - 1)
			: text.npos;
		any = p != text.npos && p + 1 != i
			&& !std::strchr("&|=<>!^+-*/%,;:?(", text[p]);
	}
	if (!any) return out;
	auto look = [&](tref t) {
		const auto& p = parse_tree::get(t);
		if (p.is_t() || p.get_nt() != tau_parser::bf_and
			|| p.children_size() != 2) return true;
		const size_t b = p.first_tree().get_location()[1];
		const size_t e = p.second_tree().get_location()[0];
		bool open = false, comment = false;
		for (size_t i = b; i <= e && i < text.size(); ++i) {
			const char c = text[i];
			if (comment) comment = c != '\n';
			else if (c == '#') comment = true;
			else if (c == '&') return true;
			else open = open || c == '(';
		}
		if (open) out.insert(t);
		return true;
	};
	post_order<tau_parser::pnode>(shaped).search(look);
	return out;
}

/// Definitions by name and number of arguments.
using definition_names = std::set<std::pair<std::string, size_t>>;

/// While a text is read, the definitions it can call. A constant of type tau in it
/// is read from its own text meanwhile, which calls them as well (its calls are
/// expanded by them, expand_enclosing_definitions).
inline thread_local const definition_names* definitions_around = nullptr;

// The definitions a text can call, by name and number of arguments: those the
// text @p shaped states, anywhere in it, and those of @p heads, if any.
template <NodeType node>
definition_names definitions_in_reach(
	const tau_parser::tree& shaped, const std::vector<htref>* heads)
{
	using parse_tree = tau_parser::tree;
	definition_names out;
	auto look = [&out](tref t) {
		const auto& p = parse_tree::get(t);
		if (p.is_t() || !p.is(tau_parser::rec_relation)) return true;
		const auto& head = p.first_tree();
		std::string name;
		size_t arguments = 0;
		for (tref c : head.children()) {
			const auto& ct = parse_tree::get(c);
			if (ct.is_t()) continue;
			if (ct.is(tau_parser::sym)) name = unmarked(ct.get_terminals());
			else if (ct.is(tau_parser::ref_args)) for (tref a : ct.children())
				arguments += parse_tree::get(a).is_nt()
					&& parse_tree::get(a).is(tau_parser::ref_arg);
		}
		out.emplace(std::move(name), arguments);
		return true;
	};
	post_order<tau_parser::pnode>(shaped.get()).search(look);
	if (heads) for (const htref& h : *heads)
		if (tref head = unwrap_to_ref<node>(h->get()); head) {
			const auto sig = get_rr_sig<node>(head);
			out.emplace(dict(sig.name), sig.arg_arity);
		}
	return out;
}

// @p text with its names marked for the parse (declared_names.h): the streams
// declared in @p context, if there is one, the definitions of @p heads, if any,
// the types in @p type_defs, if any, and what @p before
// has, the parts of the same text read earlier.
template <NodeType node>
std::string with_names_marked(const std::string& text,
	const io_context<node>* context, const std::vector<htref>* heads,
	names_before before = {}, const std::vector<htref>* type_defs = nullptr,
	bool cli = false)
{
	if (heads) for (const htref& h : *heads)
		if (tref head = unwrap_to_ref<node>(h->get()); head) {
			const auto sig = get_rr_sig<node>(head);
			before.definitions.emplace(dict(sig.name),
				sig.arg_arity);
		}
	if (text.find('?') != text.npos) {
		for (const auto n : node::ba::type_names()) before.types.emplace(n);
		if (type_defs) for (const htref& h : *type_defs)
			before.types.emplace(tree<node>::get(h->get())[0].get_string());
	}
	return mark_names(text, [context](std::string_view name) {
		return context && context->declared.contains(std::string(name)); },
		std::move(before), cli);
}

// Transformer from tau_parser::tree
//
// Converts parser tree nodes to tau tree nodes
// - terminals are collapsed into their parents
//     ie. shift > num > "10" becomes shift > num("10")
//     or  variable > type("sbf") absorbs its type_name child's string
// - does q_vars transformation from ex x, y to ex x ex y
// - transforms offset variables to captures
//
// Important terminals are stored in their pools outside of the tree
// and node's value is actually id in the pool (strings, constants)
//
// Transformer runs post_order search of a parse tree.
// When a node is reached, all its children are already transformed and stored
// in the map `m` of: parse tree node ref -> tau tree node ref.
//
// Transformation of a node is basically copying a node's value and recreating
// the node with children remapped through the map.
//
// See default in the transformer's switch for example of usual transformation.
//

/** @internal @copydoc tree::get(const tau_parser::tree&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(const tau_parser::tree& ptr, get_options& options) {
	using type = typename node::type;

	// map of parse tree nodes' refs to tau tree nodes' refs
	std::unordered_map<tref, tref> m;
	// exist in map (to check if a node is transformed)
	auto m_ex = [&m](tref t) { return m.find(t) != m.end(); };
	// get tau tree node ref from parse tree node ref
	auto m_ref = [&m](tref t) { return m.at(t); };
	// get tau tree node instance from parse tree node ref
	// Explicit return type: deduction would decay the reference to a
	// by-value tree copy, and `.get()` on a copy interns a pointer to a
	// stack temporary.
	auto m_get = [&m](tref t) -> const tree<node>& { return get(m.at(t)); };

	result<tref> r;
	// one warning per parse, whatever the number of nlang types written
	bool nlang_warned = false;
	// and one for a word in an sbf constant (letters_constant_note)
	bool letters_warned = false;
	bool function_spelling_reported = false;
	auto require_function_arrow = [&] {
		if (function_spelling_reported) return;
		function_spelling_reported = true;
		r.error(code::invalid_argument, "write a function type as "
			"bf<B>[n->1], for example bf<sbf>[2->1] or bf[2->1]");
	};

	// A history entry is spliced in as its stored tree (history_lookup), and
	// its free variables stay free under the binders around it. While the
	// line is converted every name of an entry ends in entry_mark, which the
	// grammar cannot spell: the names of the line and those of the entry
	// stay apart wherever the entry stands, at the left or the right of a
	// connective or as the whole body of a quantifier, and also where the
	// line writes the same formula itself. Neither the node of the entry nor
	// a set of such nodes tells them apart: a node changes with what stands
	// to its right, and two equal formulas are one node.
	static constexpr char entry_mark = '#';
	bool spliced = false;
	// the counter of the names that keep a binder apart from an entry
	size_t apart = 0;
	// @p n with every var_name renamed by @p rename
	auto rename_names = [](tref n, auto&& rename) -> tref {
		subtree_map<node, tref> change;
		auto named = [](tref k) { return get(k).is(var_name); };
		for (tref v : get(n).select_all(named)) {
			const std::string name = get(v).get_string();
			if (std::string to = rename(name); to != name)
				change.emplace(v, build_var_name(to));
		}
		return change.empty() ? n : rewriter::replace<node>(n, change);
	};
	auto mark_entry = [&rename_names](tref n) {
		return rename_names(n, [](const std::string& name) {
			return name + entry_mark; });
	};
	auto unmark_entries = [&rename_names](tref n) {
		return rename_names(n, [](const std::string& name) {
			return name.ends_with(entry_mark)
				? name.substr(0, name.size() - 1) : name; });
	};
	// Whether @p body, a converted subtree, holds an entry in which a
	// variable is named @p name. A binder of the entry that keeps its name
	// only makes a renaming apart needless.
	auto entry_uses = [&spliced](tref body, const std::string& name) {
		if (!spliced) return false;
		const std::string marked = name + entry_mark;
		return get(body).find_top([&marked](tref k) {
			const auto& t = get(k);
			return t.is(var_name) && t.get_string() == marked;
		}) != nullptr;
	};

	// A product that is written like an application of its first factor:
	// 0, or one of these. Its node keeps it as its data until functions are
	// linked, which happens in this call.
	bool written_like_applications = false;
	auto like_application = [&options](tref t, const parse_tree& p) -> size_t {
		if (p.is(tau_parser::bf_and)) return options.like_applications
			&& options.like_applications->contains(t)
				? second_order::spaced_product : 0;
		if (!p.is(tau_parser::bf_and_nosep) || p.children_size() != 2) return 0;
		// (f)(0): the parenthesis of the second factor ends the product
		const parse_tree* s = &p.second_tree();
		if (s->get_location()[1] < p.get_location()[1])
			return second_order::adjacent_product;
		// (f)(0)': it starts before what is complemented
		for (size_t complements = 0; s->has_child() && !s->first_tree().is_t();
			s = &s->first_tree())
		{
			if (s->is(tau_parser::bf_neg)) ++complements;
			else if (s->children_size() != 1) break;
			if (s->first_tree().get_location()[0] > s->get_location()[0])
				return complements ? second_order::adjacent_product
					+ complements * second_order::outer_complement : 0;
		}
		return 0;
	};

	// The definitions the text can call, by name and number of arguments:
	// those it states, those of the session, also where the caller passes
	// none, and those of the text it stands in (definitions_around). A call
	// of one of them is no builtin operation, whatever its name.
	definition_names own = definitions_in_reach<node>(ptr,
		options.definition_heads ? options.definition_heads
			: idni::tau_lang::definitions<node>::instance()
				.get_definition_heads());
	if (definitions_around)
		own.insert(definitions_around->begin(), definitions_around->end());
	struct around_scope {
		const definition_names* before;
		explicit around_scope(const definition_names& names)
			: before(std::exchange(definitions_around, &names)) {}
		~around_scope() { definitions_around = before; }
	} around(own);

	// neg(a) is 0 - a and abs(a) is max(a, 0 - a). The data of the operator
	// marks it as such a call until the tree is typed: abs of an unsigned
	// value is refused then.
	auto sign_operation = [](tref a, bool magnitude) -> tref {
		tref zero = get(bf, get(node(bf_f, 0, false, 0)));
		tref opposite = get(node(bf_sub, 1, false, 0), trefs{ zero, a });
		return magnitude ? get(node(bf_max, 1, false, 0),
			trefs{ a, get(bf, opposite) }) : opposite;
	};

	// The call @p ref of a builtin operation on numbers: neg or abs, or an
	// operation on floating-point values, a node bf_float_op or
	// bf_float_test, or a marked cast for bits(x) and frombits(b). It stands
	// as a term or as a formula as @p as_term says, or alone where either
	// can (nullopt). nullptr when it is a call of another name, or of a
	// definition (own).
	const bool storing = ptr.is(tau_parser::cli) && ptr.children_size() == 1
		&& ptr.first_tree().children_size() == 1
		&& ptr.first_tree().first_tree().is(tau_parser::history_store_cmd);
	std::map<std::pair<std::string, size_t>, bool> readings;
	auto builtin_call_of = [&r, &own, &sign_operation, storing, &readings](tref ref,
		std::optional<bool> as_term) -> tref
	{
		using tau = tree<node>;
		const auto& t = tau::get(ref);
		if (!t.has_child() || !t.first_tree().is(tau::sym)) return nullptr;
		const std::string name = t.first_tree().get_string();
		trefs args;
		tref typed = nullptr;
		for (tref c : t.children()) {
			const auto& ct = tau::get(c);
			if (ct.is(tau::ref_args)) for (tref a : ct.children())
				args.push_back(tau::trim_right_sibling(
					tau::get(a).first()));
			else if (ct.is(tau::typed)) typed = tau::trim_right_sibling(c);
			else if (!ct.is(tau::sym)) return nullptr;
		}
		if (own.contains({ name, args.size() })) return nullptr;
		auto refuse = [&](const std::string& why) {
			r.error(code::type_error, why, {{label::value,
				truncate_for_message(TAU_TO_STR(ref))}});
			return ref;
		};
		const std::string has_type = "a call of " + name + " has the type of "
			"its operands: write the type on one of them";
		const std::string is_value
			= name + " gives a value: a term, not a formula";
		// A value name in predicate position can wait for a definition
		// in the history. All calls of that signature must agree.
		if (storing && as_term && std::ranges::contains(
			declared_names_detail::value_operations, name)) {
			auto [at, fresh] = readings.emplace(
				std::pair{ name, args.size() }, *as_term);
			if (!fresh && at->second != *as_term) return refuse(is_value);
			if (!*as_term) return nullptr;
		}
		if (args.size() == 1 && (name == "neg" || name == "abs")) {
			if (typed) return refuse(has_type);
			if (as_term == false) return refuse(is_value);
			return sign_operation(args[0], name == "abs");
		}
		if (!pack_owns_ba_type_name<node>("float")) return nullptr;
		if (args.size() == 1 && (name == "bits" || name == "frombits")) {
			if (as_term == false) return refuse(is_value);
			// the type is that of the value, or taken from the position
			tref type = typed ? typed : tau::get(tau::typed, tau::get(
				node(tau::type, dict(name == "bits" ? "bv" : "float"))));
			return tau::get(node(tau::bf_cast, cast_bits, 1,
				get_ba_type_id<node>(type)), args[0]);
		}
		const auto* op = float_core::find_operation(name, args.size());
		if (!op) return nullptr;
		if (typed) return refuse(has_type);
		if (as_term == op->is_test) return refuse(op->is_test
			? name + " is true or false: a formula, not a term" : is_value);
		float_core::call c;
		c.op = op->op;
		return tau::get(node(op->is_test ? tau::bf_float_test
			: tau::bf_float_op, c.pack(), !op->is_test, 0), args);
	};

	auto transformer = [&](tref t, [[maybe_unused]] tref parent) {
		if (m_ex(t)) return true; // already transformed
		const auto& ptr = parse_tree::get(t); // get parse tree node
		if (ptr.is_t()) return true; // terminals are processed by their parents

		// get node type and parent node type
		type nt = static_cast<type>(ptr.get_nt());
		//type parent_nt = static_cast<type>(parent == nullptr ? 0
		//			: parse_tree::get(parent).get_nt());

		// simple renaming transformations
		// TODO (LOW) this should be supported directly by the parser
		auto retype_nonterminal = [&nt, &ptr, &m_get]() -> type {
			if (is_parsed_wff(nt)) return wff;
			if (is_parsed_bf(nt)) return bf;
			switch (nt) { // of intermediate nodes
				case tau_parser::wff_scoped_or:
					nt = wff_or; break;
				// bf_and_nosep, bf_neg_oprnd and bf_cast_oprnd
				case tau_parser::or_item:
				case bf_and_nosep_1st_oprnd:
				case bf_and_nosep_2nd_oprnd:
				case bf_neg_oprnd:
				case bf_cast_oprnd:
				case tau_parser::bare_factor:
				case tau_parser::bare_level:
					nt = bf; break;
				// a number without braces is the constant `{ }` of
				// the same text, and so is its complement
				case tau_parser::bare_constant:
					nt = tau_parser::ba_constant; break;
				case tau_parser::bare_number:
					nt = tau_parser::source; break;
				case tau_parser::bare_neg:
					nt = tau_parser::bf_neg; break;
				case tau_parser::bare_and:
					nt = tau_parser::bf_and; break;
				case bf_and_nosep:
					nt = bf_and; break;
				case tau_parser::tuple_eq:
					nt = tau_parser::bf_eq; break;
				case tau_parser::tuple_neq:
					nt = tau_parser::bf_neq; break;
				case io_var_name:
					nt = var_name; break;
				// type_ref is the open counterpart of type, used
				// only in annotation positions; it must never
				// reach the tree, so it collapses onto type here.
				case type_ref:
					nt = tau_parser::type; break;
				// type_ref_name is the open counterpart of
				// type_name, used for a parent in type_parents.
				case type_ref_name:
					nt = tau_parser::type_name; break;
				// `rounding ...` is parsed as a form of the overflow
				// directive, and so is the command it is.
				case tau_parser::overflow_directive:
					if (m_get(ptr.first()).is(tau_parser::rounding_sym))
						nt = tau_parser::rounding_directive;
					break;
				case tau_parser::overflow_cmd:
					if (m_get(ptr.first()).is(
						tau_parser::rounding_directive))
							nt = tau_parser::rounding_cmd;
					break;
				default: break;
			}
			return static_cast<type>(nt);
		};
		// retype if needed
		nt = retype_nonterminal();

		// determine node types
		bool is_term = false; //is_term_nt(nt, parent_nt);
		size_t ba_type = 0;

		/*bool unresolved_ref = nt == ref && !is_term
			&& parent_nt != wff_ref && parent_nt != bf_ref;
		if (unresolved_ref) ba_type = 1; // is_term = 0 and ba_type = 1*/

		// helper to create a new node with current node type and provided children
		auto getx = [&nt, &is_term, &ba_type](const auto& ch) -> tref {
			auto n = node(nt, 0, is_term, ba_type);
			// if (nt != node::constant) std::cout << "getx node:" << n << "\n";
			return get(n, ch);
		};
		// helper to create a new node with current node type and provided data
		auto getx_data = [&nt, &is_term, &ba_type](uint64_t data) -> tref{
			return get(node(nt, data, is_term, ba_type));
		};

		// auto process_var = [](tref x) -> tref {
		// 	return x;
		// };

		// q_vars transformation (ex x,y to ex x ex y)
		auto process_quantifier_vars =
			[&ptr, &m_get, &getx, &entry_uses, &apart]
			(type nt) -> tref
		{
			const auto& q_vars = m_get(ptr.first());
			const auto& expr = m_get(ptr.second());
			trefs vars = q_vars.get_children();
			if (vars.empty()) // TODO (LOW) is this even reachable?
				return getx(trefs{ q_vars.get(), expr.get() });
			tref x = expr.only_child();
			// A history entry spliced into the body keeps its free
			// variables free: a binder of the same name is renamed apart
			// (`ex x:sbf (x = 0 && %1)` with %1 holding `x:sbf = 1`), to
			// a name the grammar cannot spell
			for (tref& v : vars) {
				const auto& vv = get(v);
				if (!vv.is(variable) || !vv.has_child()
					|| !vv[0].is(var_name)) continue;
				const std::string name = vv[0].get_string();
				if (!entry_uses(x, name)) continue;
				subtree_map<node, tref> change{ { vv.first(),
					build_var_name(name + entry_mark
						+ std::to_string(++apart)) } };
				x = rewriter::replace<node>(x, change);
				v = rewriter::replace<node>(v, change);
			}
			for (size_t vi = 0; vi != vars.size(); ++vi) {
				// create a new quantifier node with var and new
				// children. Note the reversed order!
				x = getx(trefs{ vars[vars.size() - 1 - vi],
								get(nt, x) });
			}
			return x;
		};

		// A step, an offset, an index, a width or a count is read back as
		// an int_t (get_payload_int, get_integer) and added to others, as
		// a lookback to a step. A larger literal used to be cut to 32 bits
		// without a word: `F [t = 2147483648]` was asked at step
		// -2147483648. Half the range keeps the sum of two of them exact.
		// The value of the digits child <d>, or 0 after reporting the
		// literal as written with <message> when it is above <max>.
		auto checked_digits = [&r, &m_get](tref d, uint64_t max,
			const std::string& message) -> uint64_t
		{
			const uint64_t value = m_get(d).data();
			if (value <= max) return value;
			r.error(code::out_of_range, message, {{label::value,
				tau_parser::tree::get(d).get_terminals()}});
			return 0;
		};
		auto checked_count = [&checked_digits](tref d) -> uint64_t {
			return checked_digits(d, max_count_literal,
				count_out_of_range());
		};

		// takes data value from a preprocessed digit subnode
		// and negates if '-' sign is parsed (if children size == 2)
		auto process_integer = [&ptr, &checked_count]() -> int_t {
			trefs ch = ptr.get_children(); // 1 or 2
			bool neg = ch.size() == 2;
			int_t i = static_cast<int_t>(checked_count(
				ch[neg])); // data of child 0 or 1
			return neg ? -i : i;
		};

		// extract stream information from a type definition
		// and store it in io context
		auto process_io_def = [&nt, &options](tref x) {
			size_t stream_id = 0;
			const auto& io_definition = tau::get(x);
			if (auto filename = tt(x) | tau::stream | tau::q_file_name
					| tau::file_name | tt::ref; filename) {
				// The stream id is a string-pool id.
				stream_id = tau::get(filename).get_string_id();
			}

			DBG(assert(options.context != nullptr));

			auto io_var = tau::get(tau::variable,
				tau::get(tau::io_var, io_definition.first()));
			// A redeclaration replaces the earlier definition (README,
			// "Errors and re-declaration"). One in the same direction
			// overwrites the entry; one in the other direction must also
			// take the stream out of the other map, or the stream is both
			// an input and an output and a run reads it as an input.
			auto key = tree<node>::geth(io_var);
			auto& io_ctx = *options.context;
			(nt == input_def ? io_ctx.outputs : io_ctx.inputs).erase(key);
			(nt == input_def ? io_ctx.inputs : io_ctx.outputs)[key]
				= stream_id;
			if (!options.defer_declarations) io_ctx.declare(io_var);
		};

		tref x = nullptr; // result of node transformation

		switch (nt) {
			// tau tree terminals
			case digits: { // preprocess digits
				// TODO: ??? if the number does not fit into the
				// data bitsize, create an ext node instead of
				// failing. Maybe only if --ext_nodes is used?
				//
				// Two ways a literal can go wrong here:
				//  - above 2^64-1 the digits do not
				//    parse at 64 bits;
				//  - node::data is a bitfield narrower than 64
				//    bits, so the node constructor would truncate
				//    anything above node::data_mask.
				// The digits are a step, an offset, an index,
				// a width or a count (num, integer), or a
				// history position (history_id), and each of
				// those refuses a literal above its own bound,
				// far below data_mask, with the literal as
				// written. A literal that does not parse at 64
				// bits or fit the node is kept as data_mask,
				// above every bound, so that its parent
				// refuses it with the same message on every
				// target.
				static_assert(node::data_mask > max_history_position
					&& max_history_position > max_count_literal);
				const std::string ds = ptr.get_terminals();
				uint64_t value = node::data_mask;
				if (auto v = parse_whole_integer<uint64_t>(ds))
					if (*v < node::data_mask) value = *v;
				x = getx_data(value);
				break;
			}

			case integer: x = getx_data(
				node::integer_data(process_integer())); break;

			// digital terminals (same as is_digital_nt())
			case num:
				x = getx_data(checked_count(ptr.only_child()));
				break;
			case history_id:
				x = getx_data(checked_digits(ptr.only_child(),
					max_history_position,
					history_position_out_of_range()));
				break;

			// Keep the arity before the base in the tree, as in named_type.
			case tau_parser::fn_type: {
				tref arity = nullptr, base = nullptr, outputs = nullptr;
				for (tref c : ptr.children()) {
					const auto& part = m_get(c);
					if (part.is(tau_parser::subtype)) arity = m_ref(c);
					else if (part.is(tau_parser::type)) base = m_ref(c);
					else if (part.is(tau_parser::digits)) outputs = c;
				}
				if (arity && !outputs) require_function_arrow();
				trefs ch;
				if (arity) ch.push_back(arity);
				if (base) ch.push_back(base);
				x = get(node(tau_parser::type, dict("bf"), is_term,
					ba_type), ch);
				// bf<B>[n->k] is the type of k functions with one name
				const uint64_t k = outputs ? m_get(outputs).data() : 1;
				constexpr uint64_t most = second_order::max_arguments;
				if (k < 1 || k > most) r.error(code::invalid_argument,
					"in bf<B>[n->k] the number k of values is from 1 to "
						+ std::to_string(most),
					{{label::value, parse_tree::get(outputs).get_terminals()}});
				else if (k > 1 && !base) r.error(code::invalid_argument,
					"a function with several values names its algebra, as in "
						"bf<sbf>[2->" + std::to_string(k) + "]");
				else if (k > 1) x = adt_transformation_type<node>(x,
					tree<node>::get_num(k));
				break;
			}
			// hemi<A,C>: the type hemi with its two algebras. The
			// grammar keeps the characters of these two types,
			// which say the kind of the operator.
			case tau_parser::op_type: case tau_parser::lh_type: {
				trefs ch;
				for (tref c : ptr.children())
					if (parse_tree::get(c).is_nt())
						ch.push_back(m_ref(c));
				const std::string written = ptr.get_terminals();
				x = get(node(tau_parser::type,
					dict(written.substr(0, written.find('<'))),
					is_term, ba_type), ch);
				break;
			}
			case tau_parser::type: {
				// a type_ref that is a fn_type or an op_type is
				// converted already
				if (tref only = ptr.first(); ptr.children_size() == 1
					&& parse_tree::get(only).is_nt()
					&& (parse_tree::get(only).get_nt()
							== tau_parser::fn_type
						|| parse_tree::get(only).get_nt()
							== tau_parser::op_type))
				{
					x = m_ref(only);
					break;
				}
				// type_name/type_ref_name (a string leaf) converts
				// first; reuse its interned data and keep subtype as
				// a child, rather than interning the whole span as
				// one string.
				trefs ch;
				for (tref c : ptr.children()) ch.push_back(c);
				// type_name's interned data is a string-pool id.
				size_t name_data = m_get(ch[0]).get_string_id();
				if (ch.size() == 2 && m_get(ch[0]).get_string() == "bf")
					require_function_arrow();
				// nlang is defunct: a constant or type of it is
				// warned about where it is first accepted
				if (!nlang_warned && pack_owns_ba_type_name<node>("nlang")
					&& m_get(ch[0]).get_string() == "nlang")
				{
					nlang_warned = true;
					r.warning(std::string(messages::nlang_defunct));
				}
				// A bitvector width outside 1 to 65535 (get_bv_width's
				// range) is refused where it is written, before a type
				// with no bits is stored or a later path names an
				// internal check: the error discards the whole tree, as
				// for a numeral out of range.
				if (const std::string family = m_get(ch[0]).get_string();
					ch.size() == 2 && (family == "bv" || family == "int")
					&& pack_owns_ba_type_name<node>(family))
				{
					const std::string w = parse_tree::get(ch[1])
						.get_terminals();
					auto v = parse_whole_integer<uint64_t>(w);
					if (!v || *v < 1 || *v > 0xffff)
						r.error(code::invalid_argument, family == "bv"
							? "a bitvector width is a number from 1 to 65535"
							: "an integer width is a number from 1 to 65535",
							{{label::value, family + "[" + w + "]"}});
				}
				// float[e,p], and the short names of the usual formats
				const std::string name = m_get(ch[0]).get_string();
				if (const auto f = float_core::named_format(name);
					f && ch.size() == 1 && pack_owns_ba_type_name<node>(name))
				{
					x = tree<node>::get(node(nt, dict("float"), is_term,
						ba_type), trefs{
							get(node::type::subtype, tree<node>::get_num(f->e)),
							get(node::type::subtype, tree<node>::get_num(f->p))
						});
					break;
				}
				if (name == "float" && pack_owns_ba_type_name<node>(name)) {
					std::string written = "float";
					std::vector<uint64_t> numbers;
					for (size_t i = 1; i < ch.size(); ++i) {
						const std::string s = parse_tree::get(ch[i])
							.get_terminals();
						written += (i == 1 ? "[" : ",") + s;
						numbers.push_back(parse_whole_integer<uint64_t>(s)
							.value_or(0));
					}
					if (ch.size() > 1) written += "]";
					if (numbers.size() == 1 || (numbers.size() == 2
						&& !float_core::is_format(numbers[0], numbers[1])))
						r.error(code::invalid_argument, "a floating-point "
							"type is float[e,p], e exponent bits from 3 to 15 "
							"and a precision p from 2 to 113 that is at most "
							"2^(e-1) - 1, as f16, f32, f64 and f128 are",
							{{label::value, written}});
				}
				if (ch.size() == 3) {
					if (name != "float") r.error(code::invalid_argument,
						"only a floating-point type takes two numbers",
						{{label::name, name}});
					x = get(node(nt, name_data, is_term, ba_type),
						trefs{ m_ref(ch[1]), m_ref(ch[2]) });
					break;
				}
				x = ch.size() == 2
					? get(node(nt, name_data, is_term, ba_type),
						m_ref(ch[1]))
					: getx_data(name_data);
				break;
			}

			case wff_all:
			case wff_ex: x = process_quantifier_vars(wff); break;

			case wff_and:
			case bf_or:
			case tau_parser::wff_or_list: {
				// All three lists group to the right. Use raw nodes
				// here so as_written keeps every operand and its grouping.
				const auto operands = ptr.get_children();
				DBG(assert(operands.size() >= 2);)
				const auto op = nt == tau_parser::wff_or_list ? wff_or : nt;
				const auto wrapper = op == bf_or ? bf : wff;
				tref tail = m_ref(operands.back());
				for (size_t i = operands.size() - 1; i > 1; --i)
					tail = get(wrapper, get(op, m_ref(operands[i - 1]), tail));
				x = get(op, m_ref(operands.front()), tail);
				break;
			}

			// once φ is T S φ, and historically φ is !once !φ
			case wff_once:
			case wff_historically: {
				tref arg = nullptr;
				for (tref c : ptr.children())
					if (m_ref(c)) arg = m_ref(c);
				DBG(assert(arg != nullptr);)
				const bool hist = nt == wff_historically;
				tref since = tau_lang::build_wff_since<node>(tree<node>::_T(),
					hist ? tau_lang::build_wff_neg<node>(arg) : arg);
				x = tree<node>::trim(hist
					? tau_lang::build_wff_neg<node>(since) : since);
				break;
			}
			case bf_fall:
			case bf_fex: x = process_quantifier_vars(bf); break;

			case bf_t:
			case bf_f: {
				// Integrate type information
				/*process_type_tree(nt);*/
				trefs ch;
				for (tref c : ptr.children())
					if (m_ref(c)) ch.push_back(m_ref(c));
				x = ch.empty() ? getx_data(0) : getx(ch);
				break;
			}

			// neg(a) and abs(a) in a term: the builtin, or the call of a
			// definition of that name
			case tau_parser::bf_opposite:
			case tau_parser::bf_abs: {
				tref a = m_ref(ptr.only_child());
				const bool magnitude = nt == tau_parser::bf_abs;
				const std::string name = magnitude ? "abs" : "neg";
				x = own.contains({ name, 1 })
					? get(bf_ref, get(ref, trefs{
						get(node(sym, dict(name))),
						get(ref_args, get(ref_arg, a)) }))
					: sign_operation(a, magnitude);
				break;
			}

			case bf_cast: {
				// children after @trim: [type, bf_operand]; the
				// same type shape a ':name[n]' annotation builds,
				// so no BA is named here.
				trefs ch;
				for (tref c : ptr.children())
					if (m_ref(c)) ch.push_back(m_ref(c));
				DBG(assert(ch.size() == 2);)
				// A name no pack owns may be a declared type alias
				// (`type A = bv[8]`), which only the ADT flattening
				// below can resolve; it is interned as written here
				// and the name is checked again after flattening.
				ba_type = get_ba_type_id<node>(
					tree<node>::get(tree<node>::typed, ch[0]));
				// marked as written: from and to a floating-point type
				// it converts the number (cast_mark)
				x = get(node(nt, cast_written, is_term, ba_type), ch.back());
				break;
			}

			default:
				// Integrate type information
				/*process_type_tree(nt);*/
				if (is_string_nt(nt)) {
					x = getx_data(
						dict(unmarked(ptr.get_terminals())));
					break;
				}

				// arbitrary nonterminal
				trefs ch;
				for (tref c : ptr.children()) {
					DBG(assert(c != nullptr && m_ex(c));)
					if (m_ref(c)) ch.push_back(m_ref(c));
				}
				// An alias can carry a single number on type_body itself.
				if (nt == tau_parser::type_body && ch.size() == 2
					&& get(ch[0]).is(tau_parser::type)
					&& get(ch[0]).get_string() == "bf")
					require_function_arrow();
				// The type before a tuple of arguments belongs to the
				// function. Keep it on the variable until linking.
				if (nt == bf_ref && ch.size() > 1 && get(ch[0]).is(var_name)) {
					std::string name = get(ch[0]).get_string();
					tref typed = nullptr;
					trefs args;
					for (size_t i = 1; i < ch.size(); ++i) {
						const auto& part = get(ch[i]);
						if (part.is(tau_parser::member_path))
							for (tref m : part.children())
								name += "." + get(m).get_string();
						else if (part.is(tau_parser::typed)) typed = ch[i];
						else args.push_back(part.is(ref_arg) ? ch[i]
							: get(ref_arg, ch[i]));
					}
					trefs f{ get(ref, build_sym(name), get(ref_args, args)) };
					if (typed) f.push_back(get(variable,
						build_var_name(name), typed));
					x = get(bf_ref, f);
					break;
				}
				if (nt == tau_parser::ba_constant && !letters_warned
					&& pretty_printer_charvar)
				{
					// the tree keeps neither the braces nor the colon
					std::string inner, type;
					for (tref c : ptr.children()) {
						const auto& ct = parse_tree::get(c);
						if (!ct.is_nt()) continue;
						if (ct.get_nt() == tau_parser::source)
							inner = ct.get_terminals();
						else if (ct.get_nt() == tau_parser::typed)
							type = ct.get_terminals();
					}
					if (std::string note = letters_constant_note(
						unmarked("{" + inner + "}:" + type));
						!note.empty())
					{
						letters_warned = true;
						r.warning(note);
					}
				}
				// a builtin call that stands alone, as an argument of a
				// command or as the body of a definition: a term or a
				// formula. The head of a definition is none.
				if (nt != bf_ref && nt != wff_ref)
					for (size_t i = nt == rec_relation; i < ch.size(); ++i)
						if (tree<node>::get(ch[i]).is(tree<node>::ref))
							if (tref c = builtin_call_of(ch[i], std::nullopt);
								c && c != ch[i])
									ch[i] = get(tree<node>::get(c).is(
										tree<node>::bf_float_test)
										? wff : bf, c);
				if (nt == spec) {
					auto joined = r.merge_take(
						join_statements<node>(ch));
					if (!joined) break;
					ch = std::move(*joined);
				}
				// a history reference standing as a formula, or alone as
				// what a command takes: the stored tree, as it is typed.
				// A stored term that a command takes stays a reference.
				tref entry = nullptr;
				if (options.history_lookup && reads_history_as_typed(nt))
					for (tref& c : ch) {
						if (!tree<node>::get(c).is(tree<node>::history))
							continue;
						entry = (*options.history_lookup)(c);
						if (entry) c = entry = mark_entry(entry), spliced = true;
						else if (nt == wff) r.error(code::invalid_argument,
							"the history reference cannot be used here");
					}
				x = nt == wff && entry ? entry : getx(ch);
				if (nt == tau_parser::bf_tuple) x = get(bf, x);
				if (const size_t how = like_application(t, ptr); how) {
					x = get(node(nt, how, is_term, ba_type), ch);
					written_like_applications = true;
				}
				// a call of a builtin operation
				if ((nt == bf_ref || nt == wff_ref) && ch.size() == 1
					&& tree<node>::get(ch[0]).is(tree<node>::ref))
						if (tref c = builtin_call_of(ch[0], nt == bf_ref))
							x = c;

				// A stream Tau makes for itself (engine_streams.h) is
				// refused where the text names it: read, or declared
				// (before the declaration is recorded). Only a text is
				// checked here: a tree Tau built, a stored history entry
				// among them, is never parsed.
				if ((nt == io_var || nt == input_def || nt == output_def)
					&& x && tree<node>::get(x).has_child())
				{
					tref name_node = tree<node>::get(x).first();
					const std::string name = tree<node>::get(name_node)
						.is(tree<node>::var_name)
						? tree<node>::get(name_node).get_string()
						: std::string();
					if (!name.empty() && refuses_engine_stream_name(name,
						nt != io_var))
					{
						r.error(code::invalid_argument,
							std::string(engine_stream_name_refused),
							{{label::name, name}});
						break;
					}
				}

				// update io_context by stream's input_def or output_def
				if ((nt == input_def || nt == output_def)
					&& options.context) process_io_def(x);

				break;
		}

		m.emplace(t, x); // store new node into map

		return true;
	};
	tref transformed = nullptr;
	{
		// Hooks stay off for the whole transformation, and the guard
		// puts them back on every exit from this scope -- including one
		// taken by an exception thrown out of the transformer, which
		// would otherwise leave hooks disabled process-wide. The reget() below
		// is deliberately outside the scope: it wants hooks back on.
		use_hooks_guard<node> hooks_off(false);
		post_order<tau_parser::pnode>(ptr.get()).search(transformer);
		if (r.has_error()) return r;
		if (m.find(ptr.get()) == m.end()) return r.with_value(nullptr);
		if (spliced) m.insert_or_assign(ptr.get(),
			unmark_entries(m_ref(ptr.get())));
		transformed = m_ref(ptr.get());
		if (options.as_written) *options.as_written = written_like_applications
			? second_order::plain_products<node>(transformed) : transformed;
		LOG_DEBUG << "Parse tree transformed into: " << LOG_VAL(transformed);

		if (auto [c, where] = bound_uconst<node>(transformed); c) {
			r.error(code::type_error,
				bound_uconst_message<node>(c, where));
			return r;
		}
		if (auto name = temporal_word_definition<node>(transformed);
			!name.empty())
		{
			r.error(code::invalid_argument, "The name " + name + " is "
				"reserved for a temporal operator and cannot name a "
				"definition: " + name + "(...) reads as the operator "
				"applied to a parenthesized formula. Rename the "
				"definition.", {{label::name, name}});
			return r;
		}
		if (tref head = definition_no_call_finds<node>(transformed); head)
			r.warning("`" + truncate_for_message(TAU_TO_STR(head))
				+ "` is read as the builtin operation, so no call finds "
				"this definition: give it another name");
		if (tref ref = indexed_call_with_fallback<node>(transformed); ref) {
			r.error(code::invalid_argument, "A fallback applies only to "
				"a fixed-point call, which is written without an index",
				{{label::value, truncate_for_message(TAU_TO_STR(ref))}});
			return r;
		}
		// A definition takes only variables as its arguments: refused
		// here, every definition (REPL, spec file, API text) is parsed
		// before it is used or stored.
		if (auto [head, arg] = definition_with_non_parameter_head<node>(
			transformed); head)
		{
			r.error(code::invalid_argument,
				definition_head_non_parameter_message<node>(head, arg),
				{{label::name, truncate_for_message(TAU_TO_STR(head))},
				 {label::value, truncate_for_message(TAU_TO_STR(arg))}});
			return r;
		}

		if (options.flatten_adts) {
			TAU_TRY(transformed, adt_flatten<node>(transformed, options.context,
				options.session_type_defs));
		}

		// ex h, all h over operators, and what is applied in their scope,
		// before the functions, whose arguments may hold an application.
		// The braces of constants are read by the inference below.
		second_order::operator_constants applied;
		const bool operators = second_order::uses_operators<node>(transformed);
		if (operators || second_order::operator_constants::any_outside()) {
			TAU_TRY(transformed,
				second_order::constant_operators<node>(transformed,
					options.operator_facts));
		}
		if (operators) {
			TAU_TRY(transformed,
				second_order::link_operators<node>(transformed));
		}

		// ex f, all f over Boolean functions, and what is applied to
		// arguments in their scope: with the declared types resolved and
		// before the types are inferred, since a function is no element of
		// an algebra of the pack
		TAU_TRY(transformed,
			second_order::link_functions<node>(transformed,
				options.asks_functions, options.definition_heads));
		if (written_like_applications)
			transformed = second_order::plain_products<node>(transformed);

		// Reject a cast to a type the configured pack does not have and
		// no declaration aliased away: '(x) y' also parses as an implicit
		// and, and an unowned type left in the tree would defer the
		// complaint to somewhere unrecognizable.
		if (transformed) for (tref c : tree<node>::get(transformed)
			.select_all(tau_lang::is<node, tree<node>::bf_cast>))
		{
			tref type_tree = tau_lang::get_ba_type_tree<node>(
				tree<node>::get(c).get_ba_type());
			if (!type_tree) continue; // an invalid id reports at the boundary
			std::string tname = tree<node>::get(type_tree)[0].get_string();
			if (pack_owns_ba_type_name<node>(tname)) continue;
			r.error(code::type_error, "unknown type in cast",
				{{label::name, tname},
				 {label::expected, node::ba::types_joined()}});
			return r;
		}

		// -, &&& and ||| over specifications: the inference makes them
		// the sets of programs they stand for (with_program_sets)
		TAU_TRY([[maybe_unused]] bool allowed,
			check_semantic_operators<node>(transformed));

		// the tree get_options::before_shift receives
		tref as_typed = nullptr;
		if (options.infer_ba_types) {
			// the constants of the text are read while it is typed
			const text_around_scope text(transformed);
			auto inferred = infer_ba_types<node>(transformed,
				options.global_scope, options.definition_heads,
				{ .use_defaults = options.use_default_types,
					.diagnostics = &r.report(),
					.comparisons_wait = true,
					.as_typed = options.before_shift
						? &as_typed : nullptr });
			transformed = inferred.first;
			// If type inference failed: its own error says why; this
			// one is only for an inference that failed without one
			if (!transformed) {
				if (!r.report().has_error()) r.error(code::type_error,
					"type inference produced no tree");
				return r;
			}
			// a function that solve is asked for is bound by nothing, so
			// the inference has left its algebra open
			if (const std::string wrong
				= second_order::function_error<node>(transformed);
				!wrong.empty())
			{
				r.error(code::type_error, wrong);
				return r;
			}
			// the names of the values of operators are of this text
			std::erase_if(inferred.second, [](const auto& e) {
				return second_order::names_value<node>(e.first); });
			if (options.context) {
				TAU_TRY_VOID(
					options.context->update_types(inferred.second));
			}
			if (options.global_scope)
				*options.global_scope = std::move(inferred.second);
			// A term as the main part of a spec stands for a
			// specification only when it is a combination of
			// constants of type tau, the set of programs it denotes;
			// any other term stands where a formula must be.
			using tt = tau::traverser;
			if (tref sp = tau::get(transformed).is(tau::spec)
					? transformed
					: (tt(transformed) | tau::spec | tt::ref))
			{
				tref term = tt(sp) | tau::main | tau::bf | tt::ref;
				if (term && (!is_spec_type<node>(
						tau::get(term).get_ba_type())
					|| tau::get(term).find_top(
						tau_lang::is<node, tau::variable>)))
				{
					r.error(code::type_error,
						messages::term_is_no_specification);
					return r;
				}
			}
		}

		// the steps below would fold a comparison that waits for the text around
		std::optional<use_hooks_guard<node>> waiting;
		if (!texts_around.empty() && waits_for_expansion<node>(transformed))
			waiting.emplace(false);

		if (options.check_spec_time) {
			// as written, each specification run with the definitions
			// registered now
			for (tref spec : input_specifications<node>(transformed)) {
				TAU_TRY([[maybe_unused]] bool bound, options.check_spec_time(spec));
			}
			// and, in a REPL command, with the calls written out, as the
			// formula typed with each call replaced by its body is
			TAU_TRY([[maybe_unused]] bool written_bound,
				check_spec_time_written_out<node>(transformed,
					options.check_spec_time));
		}

		const tref before_scope = transformed;
		const tref fragment = options.keep_free_time
			&& open_time_fragment<node>(transformed) ? transformed : nullptr;
		// Rewrite G(A && G(B)) → G(A) && G(B) before semantic error check.
		transformed = unnest_nested_always<node>(transformed);
		// No implicit always: a conjunct without a future operator is read
		// at step 0, as written, and the warning suggests `always`. A time
		// t outside every temporal operator is refused (check_spec_time
		// above, and the scoping check below). A fragment gets its time
		// scope where it is used (`always (%1)`): it is checked with its
		// bare conjuncts beside a future operator under `always`, and given
		// back as written (below). A formula a REPL line stores in the
		// history is checked under `always` as a whole, and stored as
		// written (stored_fragments_under_always): it is refused only
		// where a command decides or runs it.
		if (options.warn_implicit_always && !fragment)
			warn_implicit_always_of_input<node>(transformed, r);
		auto scoped = [&](tref fm) {
			return fragment ? scope_bare_clauses<node>(fm)
				: options.history_lookup
					? stored_fragments_under_always<node>(fm) : fm;
		};
		transformed = scoped(transformed);
		if (options.before_shift)
			*options.before_shift = as_typed && as_typed != before_scope
				? scoped(unnest_nested_always<node>(as_typed))
				: transformed;
		const tref unshifted = transformed;
		// the start at step 0 writes calls out, and the index is gone then
		TAU_TRY(const bool below_0, has_negative_offset<node>(transformed));
		if (below_0) return r.with_error(code::type_error,
			messages::formula_has_semantic_error);
		{
			std::optional<defer_past_forward_shift_scope> defer;
			if (options.defer_past_forward_shift) defer.emplace();
			// a formula a decision or a run takes starts at step 0
			std::optional<start_reads_at_zero_scope> zero;
			if (options.check_spec_time && options.start_at_zero)
				zero.emplace();
			// without types `<=` can be a negated comparison or none: the
			// inference that comes later guards it
			std::optional<reads_untyped_scope> untyped;
			if (!options.infer_ba_types) untyped.emplace();
			// a side of -, &&& or ||| that waits for its types is moved
			// by itself (constant_of_specification)
			if (options.infer_ba_types || !tau::get(transformed)
				.find_top(is_semantic_operator<node>))
			{
				TAU_TRY(transformed,
					shift_forward_references<node>(transformed));
			}
		}

		if constexpr (pack_has_tau_ba_v<node>) {
			if (options.infer_ba_types) {
				TAU_TRY(transformed, expand_enclosing_definitions<node>(
					transformed, options.context));
			}
		}
		//Check for semantic errors in expression
		TAU_TRY(bool sem_error, has_semantic_error<node>(transformed));
		if (sem_error) {
			r.error(code::type_error,
				messages::formula_has_semantic_error);
			return r;
		}

		if (options.history_lookup) {
			const tref checked = transformed;
			TAU_TRY(transformed, with_quantifiers_given_back<node>(
				unshifted, transformed));
			// `whatis` takes a specification: the constants of one read
			// again call its definitions once more. Those of the other
			// commands call none that is left.
			if constexpr (pack_has_tau_ba_v<node>) {
				if (transformed != checked) {
					TAU_TRY(transformed,
						expand_enclosing_definitions<node>(
							transformed, options.context));
				}
			}
		}

		// A stored formula can acquire its temporal scope at the use of %1.
		// Keep the typed command after checking it, before any shift of its
		// free time indices.
		if (options.history_lookup && before_scope != transformed
			&& tau::get(before_scope).is(tau::cli))
		{
			const auto& input = tau::get(before_scope);
			trefs commands = tau::get(transformed).get_children();
			trefs typed = options.before_shift && as_typed
				? tau::get(*options.before_shift).get_children() : trefs{};
			bool changed = false;
			for (size_t i = 0; i < commands.size(); ++i) {
				const auto& cmd = input[i];
				if (!cmd.child_is(tau::history_store_cmd)
					|| !cmd[0].child_is(tau::wff)
					|| !open_time_fragment<node>(cmd.get(), true)) continue;
				commands[i] = cmd.get();
				if (i < typed.size())
					typed[i] = tau::get(as_typed)[i].get();
				changed = true;
			}
			if (changed) transformed = tau::get(tau::cli, commands);
			if (changed && !typed.empty())
				*options.before_shift = tau::get(tau::cli, typed);
		}
		// Validate the complete input above, then give a fragment back
		// without shifting its written positions.
		if (fragment) transformed = fragment;
	}
	const bool waits = waits_for_expansion<node>(transformed);
	if (options.reget_with_hooks)
		transformed = reget_read_now<node>(transformed);

#ifdef DEBUG
	// Check that all term nodes have been typed. NOTE: unqualified
	// lookup here resolves to the WIDE member tree::is_term_nt, not the
	// narrow namespace-scope free function -- and that is load-bearing:
	// qualifying the call to the narrow set makes the assert fire on
	// ordinary qlt parses (e.g. `always o1[t] > {0}:qlt`), because atoms
	// the narrow set classifies as terms are legitimately still untyped at
	// this stage. The invariant actually enforced is the member set's.
	auto check = [](tref n) {
		if (is_term_nt(tau::get(n).value.nt)
			&& !tau::get(n).is(tau::capture)) {
			if (tau::get(n).get_ba_type() == 0) {
				LOG_ERROR << "Untyped term node: " << LOG_FM(n);
				assert(false);
			}
		}
		return true;
	};
	auto visit = [](tref n) {
		if (tau::get(n).is(tau::offset)) return false;
		return true;
	};
	if (options.infer_ba_types && options.reget_with_hooks &&
		options.use_default_types) pre_order<node>(transformed)
						.visit(check, visit, identity);
#endif

	// As final step, convert the bound variables to a canonical numbered representation
	// This only makes sense in combination with type inference since
	// otherwise quantified variables cannot be correctly caught.
	// The renaming rebuilds every node above a bound variable, so it runs
	// with the hooks only when the parse asked for them: a parse without
	// them (the REPL's) would otherwise fold what is under a quantifier and
	// nothing else, before the types are known (`ex v (v & v = z)` became
	// `ex v (v = z)`, and a later substitution of a qlt point for z met no
	// meet to refuse).
	if (options.infer_ba_types) {
		std::optional<use_hooks_guard<node>> hooks_off;
		if (!options.reget_with_hooks || waits) hooks_off.emplace(false);
		const tref written = transformed;
		transformed = canonize_quantifier_ids<node>(transformed);
		second_order::keep_written_names<node>(written, transformed);
	}
	LOG_TRACE << "get/transformed: " << LOG_VAL(transformed);
	return r.with_value(transformed);
}

/** @internal @copydoc tree::get(const tau_parser::tree&, get_options&&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(const tau_parser::tree& t, get_options&& options) {
	return get(t, options);
}

//------------------------------------------------------------------------------

/** @internal @copydoc tree::get(tau_parser::result&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(tau_parser::result& presult, get_options& options) {
	if (!presult.found) {
		const std::string marked = presult.parse_error
			.to_str(tau_parser::error::info_lvl::INFO_BASIC);
		auto msg = options.source ? unmarked_error(marked,
			*options.source, presult.parse_error.loc) : unmarked(marked);
		result<tref> r;
		r.error(code::parse_error, msg);
		return r;
	}
	// a tree nested deeper than the parser shapes within the stack this
	// thread has left is refused
	const size_t max_depth = parse_tree_max_depth();
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(presult, max_depth);
	if (!shaped) {
		result<tref> r;
		r.error(code::parse_error, parse_tree_too_deep_message(max_depth));
		return r;
	}
	auto pt = parse_tree::get(*shaped);
	if (!options.source) return tree<node>::get(pt, options);
	const auto like = products_like_applications(*shaped, *options.source);
	auto with_like = options;
	with_like.like_applications = &like;
	return tree<node>::get(pt, with_like);
}

/** @internal @copydoc tree::get(tau_parser::result&, get_options&&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(tau_parser::result& result, get_options&& options) {
	return get(result, options);
}

/** @internal @copydoc tree::get(const std::string&) @endinternal */
template<NodeType node>
result<tref> tree<node>::get(const std::string& str) {
	get_options opts;
	// The (const std::string&, get_options&) overload below falls back to a
	// local container when opts.parse.dynamic_ctx is null, same as here.
	return get(str, opts);
}

/** @internal @copydoc tree::get(const std::string&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(const std::string& source, get_options& options) {
	// A parse with no caller-owned context still needs one, so a name a
	// type_def declares can be used later in this same parse.
	tau_dynamic_context fallback_names;
	auto parse = options.parse;
	if (!parse.dynamic_ctx) parse.dynamic_ctx = &fallback_names;
	const std::string marked = with_names_marked<node>(source,
		options.context, options.definition_heads, {}, options.session_type_defs,
		parse.start == tau_parser::cli);
	limited_reading text(marked, command_limits_due());
	auto result = parse_tau_text(text, parse);
	answer_stopped_reading(text);
	auto with_source = options;
	with_source.source = &source;
	return tree<node>::get(result, with_source);
}

/** @internal @copydoc tree::get(const std::string&, get_options&&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(const std::string& source, get_options&& options) {
	return get(source, options);
}

/** @internal @copydoc tree::get(std::istream&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(std::istream& is, get_options& options) {
	// Reading back a type name or an earlier character must not move
	// the input cursor. Keep the text from the current position, also
	// for streams that cannot seek. Leave a delimiter for the caller.
	using traits = std::char_traits<char>;
	std::string source;
	auto* buf = is.rdbuf();
	const auto& opt = options.parse;
	while (buf && (!opt.max_length || source.size() < opt.max_length)) {
		poll_limits();
		const auto c = buf->sgetc();
		if (traits::eq_int_type(c, traits::eof())
			|| traits::eq_int_type(c, opt.eof)) break;
		source.push_back(traits::to_char_type(buf->sbumpc()));
	}
	// Both boundaries were applied above. Under a command limit the
	// parser reads this copy through a buffer whose end is real EOF.
	auto buffered = options;
	buffered.parse.eof = traits::eof();
	buffered.parse.max_length = 0;
	return get(source, buffered);
}

/** @internal @copydoc tree::get(std::istream&, get_options&&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(std::istream& is, get_options&& options) {
	return get(is, options);
}

/** @internal @copydoc tree::get_from_file(const std::string&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get_from_file(const std::string& filename,
	get_options& options)
{
	// the text of the file, read as one given directly is
	if (std::ifstream is(filename, std::ios::binary); is)
		return get(is, options);
	// See the (const std::string&, get_options&) overload's own comment.
	tau_dynamic_context fallback_names;
	auto parse = options.parse;
	if (!parse.dynamic_ctx) parse.dynamic_ctx = &fallback_names;
	tau_guards::use_configured();
	auto result = tau_parser::instance().parse(filename, parse);
	return tree<node>::get(result, options);
}

/** @internal @copydoc tree::get_from_file(const std::string&, get_options&&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get_from_file(const std::string& filename,
	get_options&& options)
{
	return get_from_file(filename, options);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_FROM_PARSER_TMPL_H__
