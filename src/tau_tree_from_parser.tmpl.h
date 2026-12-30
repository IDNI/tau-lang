// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_FROM_PARSER_TMPL_H__
#define __IDNI__TAU__TAU_TREE_FROM_PARSER_TMPL_H__

#include <array>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include "floating_point/float_calls.h" // the formats and the operations
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "tau_tree.h"
#include "ltl_aba_limits.h" // defer_past_forward_shift_scope
#include "overflow_mode.h"
#include "declared_names.h"
#include "engine_streams.h"
#include "parse_error_hint.h" // letters_constant_note, time_as_argument, value_as_time
#include "second_order/so_link_operators.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "from_parser"

namespace idni::tau_lang {

// A relative read under a temporal operator is already bound. Stop at
// quoted constants too, since the expression inside has its own time.
template <NodeType node>
bool open_time_fragment(tref fm, bool stored = false) {
	using tau = tree<node>;
	return fm && tau::get(fm).find_top_until([stored](tref n) {
		const auto& t = tau::get(n);
		// The scope a call needs depends on the definition at use.
		if (stored && t.is(tau::ref)) return true;
		if (t.is(tau::constraint)) return true;
		if (!t.is(tau::io_var)) return false;
		const tref off = t.child(1);
		return !off || !tau::get(off).has_child() || !tau::get(off)[0].is_integer();
	}, [](tref n) {
		return is_temporal_quantifier<node>(n) || tau::get(n).is(tau::ba_constant);
	});
}

// A formula can also occur in a decision on the same line. Its time is
// open only in the command storing it, so remember command positions.
template <NodeType node>
std::vector<size_t> stored_fragments(tref fm) {
	using tau = tree<node>;
	std::vector<size_t> positions;
	if (!fm || !tau::get(fm).is(tau::cli)) return positions;
	size_t i = 0;
	for (tref c : tau::get(fm).children()) {
		const auto& cmd = tau::get(c);
		if (cmd.child_is(tau::history_store_cmd) && cmd[0].child_is(tau::wff)
			&& open_time_fragment<node>(c, true)) positions.push_back(i);
		++i;
	}
	return positions;
}

template <NodeType node>
tref map_stored_fragments(tref fm, const std::vector<size_t>& positions,
	const auto& replace)
{
	using tau = tree<node>;
	if (positions.empty()) return fm;
	trefs commands = tau::get(fm).get_children();
	for (size_t i : positions)
		if (i < commands.size()) commands[i] = replace(i, commands[i]);
	return tau::get(tau::cli, commands);
}

template <NodeType node>
tref stored_fragments_under_always(tref fm, const std::vector<size_t>& positions) {
	using tau = tree<node>;
	return map_stored_fragments<node>(fm, positions, [](size_t, tref n) {
		const auto& cmd = tau::get(n);
		return tau::get(cmd.value, tau::get(cmd[0].value,
			tau::build_wff_always(cmd[0].first())));
	});
}

// Checks use the shifted form even for a structural command. Keeping a
// value under once, for example, can introduce a refused weak lookback.
// For the returned text shift only the reads the user actually wrote.
template <NodeType node>
result<tref> with_quantifiers_given_back(tref typed, tref checked) {
	using tau = tree<node>;
	result<tref> r;
	trefs commands;
	const auto& line = tau::get(typed);
	for (size_t i = 0, n = line.children_size(); i < n; ++i) {
		const auto& cmd = line[i];
		if (!cmd.has_child() || !is<node>(cmd.first(), {
			tau::history_store_cmd, tau::subst_cmd, tau::inst_cmd,
			tau::select_cmd, tau::subformulas_cmd, tau::whatis_cmd })
			|| !cmd.find_top(is_quantifier_over_time<node>)) continue;
		const defer_past_forward_shift_scope defer;
		const start_reads_at_zero_scope zero;
		const quantified_values_as_written_scope as_written;
		auto shown = shift_forward_references<node>(
			n == 1 ? typed : tau::get(tau::cli, cmd.get()));
		// The check already reported the warnings.
		if (!shown.has_value()) return shown;
		if (n == 1) return r.with_value(shown.value());
		if (commands.empty()) commands = tau::get(checked).get_children();
		commands[i] = tau::get(shown.value()).first();
	}
	return r.with_value(commands.empty() ? checked : tau::get(tau::cli, commands));
}

// Precedence, grouping and the spacing of operators have done their work
// in the grammar. Each production now has one Tau symbol.
inline constexpr auto tree_symbol = [] {
	using enum tau_parser::nonterminal;
	std::array<size_t, size_t{1} << tau_parser_data::nt_bits> of{};
	for (size_t i = 0; i < of.size(); ++i) of[i] = i;
	for (auto nt : { wff_nsem, wff_or_operand, wff_or_rhs, wff_or_tail, and_item,
		tuple_wff, tuple_first })
		of[nt] = wff;
	for (auto nt : { bf_add_level, bf_mul_level, bf_nor_level, bf_xnor_level,
		bf_nand_level, bf_or_level, bf_xor_level, bf_xor_first, bf_and_level,
		bf_and_first, bf_factor, or_item, bf_and_nosep_1st_oprnd,
		bf_and_nosep_2nd_oprnd, nosep_2nd_oprnd, bf_neg_oprnd, bf_cast_oprnd,
		bare_factor, bare_level, minus_factor, minus_operand, applied_factor,
		applied_product, applied_zero, primed_operand }) of[nt] = bf;
	of[wff_scoped_or] = of[wff_or_list] = wff_or;
	of[wff_joined_until] = wff_until;
	of[wff_joined_release] = wff_release;
	of[wff_joined_weak_until] = wff_weak_until;
	of[wff_joined_since] = wff_since;
	of[wff_joined_trigger] = wff_trigger;
	of[bare_constant] = ba_constant;
	of[bare_number] = source;
	of[bare_neg] = of[primed_product] = bf_neg;
	for (auto nt : { bare_and, bf_and_nosep, minus_nosep, closed_product, minus_product,
		bf_at_zero, member_at_zero, product_at_zero, minus_at_zero }) of[nt] = bf_and;
	of[tuple_and] = wff_and;
	of[tuple_xor] = wff_xor;
	of[tuple_eq] = bf_eq;
	of[tuple_neq] = bf_neq;
	of[applied_name] = of[applied_member] = variable;
	of[io_var_name] = var_name;
	of[type_ref] = type;
	of[type_ref_name] = type_name;
	return of;
}();

/// The REPL needs the same wrapper when locating history references.
inline bool is_parsed_wff(size_t nt) {
	return nt < tree_symbol.size() && tree_symbol[nt] == tau_parser::wff;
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

// Keep the first of each kind. Only a bound constant outranks every
// other fault, so only that discovery can end the walk.
struct definition_issues {
	std::string reserved;
	tref hidden = nullptr, indexed_fallback = nullptr;
	std::pair<tref, tref> non_parameter{};
};

// Substitution asks about binding alone. A constant binds only as the
// whole variable or parameter, never inside a pattern, index or fallback.
template <NodeType node>
std::pair<tref, const char*> bound_uconst(tref root,
	definition_issues* issues = nullptr)
{
	using tau = tree<node>;
	auto as_uconst = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::bf) && t.children_size() == 1) n = t.first();
		const auto& v = tau::get(n);
		return v.is(tau::variable) && v.child_is(tau::uconst_name) ? n : nullptr;
	};
	tref bound = nullptr;
	auto check = [&](tref n) {
		const auto& t = tau::get(n);
		if (is_logical_or_functional_quant<node>(n)) {
			bound = as_uconst(t.first());
			return bound != nullptr;
		}
		// With every place of its index written a call has no fallback to choose.
		if (issues && !issues->indexed_fallback && t.is(tau::ref)
			&& syntax_child(t, tau::fp_fallback))
			if (tref at = syntax_child(t, tau::offsets);
				at && !tau::get(at).find_top(is<node, tau::empty_index>))
					issues->indexed_fallback = n;
		if (!t.is(tau::rec_relation)) return false;

		const tref head = t.first();
		const tref ref = tau::get(head).is(tau::ref) ? head
			: tau::get(head).find_top(is<node, tau::ref>);
		if (!ref) return false;
		const auto& call = tau::get(ref);
		const tref args = call.find_top(is<node, tau::ref_args>);
		if (args) for (tref arg : tau::get(args).children()) {
			const auto& a = tau::get(arg);
			bound = as_uconst(a.is(tau::ref_arg) && a.children_size() == 1 ? a.first() : arg);
			if (bound) return true;
		}
		if (!issues || !issues->reserved.empty()) return false;
		if (call.child_is(tau::sym)) {
			const auto& name = call.first_tree().get_string();
			if (is_temporal_word(name)) issues->reserved = name;
			// Only the unindexed binary min and max are always builtins.
			if (!issues->hidden && (name == "min" || name == "max")
				&& args && call[1].is(tau::ref_args) && tau::get(args).children_size() == 2)
				issues->hidden = ref;
		}
		if (!issues->non_parameter.first)
			if (tref arg = definition_head_non_parameter<node>(ref))
				issues->non_parameter = { head, arg };
		return false;
	};
	const tref binder = tau::get(root).find_top(check);
	if (!binder) return {};
	return { bound, tau::get(binder).is(tau::rec_relation)
		? "as a parameter of a definition" : "by a quantifier" };
}

// The error for the constant @p c that bound_uconst found bound @p where.
template <NodeType node>
std::string bound_uconst_message(tref c, const char* where) {
	using tau = tree<node>;
	return "The constant "
		+ TAU_TO_STR(tau::get(tau::variable, tau::get(c).first()))
		+ " cannot be bound " + where + ": a constant is a symbol of "
		"the signature and names one object at its depth. Use a variable.";
}

template <NodeType node>
result<void> check_parsed_definitions(tref fm) {
	result<void> r;
	definition_issues issues;
	if (auto [c, where] = bound_uconst<node>(fm, &issues); c)
		return r.with_error(code::type_error, bound_uconst_message<node>(c, where));
	if (const auto& name = issues.reserved; !name.empty())
		return r.with_error(code::invalid_argument, "The name " + name + " is "
			"reserved for a temporal operator and cannot name a "
			"definition: " + name + "(...) reads as the operator "
			"applied to a parenthesized formula. Rename the "
			"definition.", {{label::name, name}});
	if (tref head = issues.hidden)
		r.warning("`" + truncate_for_message(TAU_TO_STR(head))
			+ "` is read as the builtin operation, so no call finds "
			"this definition: give it another name");
	if (tref ref = issues.indexed_fallback)
		return r.with_error(code::invalid_argument, "A fallback applies only to "
			"a fixed-point call: leave the index that it goes over empty",
			{{label::value, truncate_for_message(TAU_TO_STR(ref))}});
	if (auto [head, arg] = issues.non_parameter; head)
		return r.with_error(code::invalid_argument,
			definition_head_non_parameter_message<node>(head, arg),
			{{label::name, truncate_for_message(TAU_TO_STR(head))},
			 {label::value, truncate_for_message(TAU_TO_STR(arg))}});
	return r;
}

template <NodeType node>
result<tref> nso_rr_apply(const rr<node>&);

/// What a specification of several statements says when one of them is a term.
inline constexpr std::string_view several_statements_with_a_term =
	"Multiple main formulas: a specification of several statements is the "
	"conjunction of formulas, and a term is none";

enum class constant_reading { enclosing, value, as_written };

// Defined in normalizer.tmpl.h.
template <NodeType node>
result<tref> apply_definitions_in_force(const rr<node>& own,
	const rewriter::rules& around, constant_reading how = constant_reading::value);

template <NodeType node>
bool is_program_constant(tref n) {
	const auto& t = tree<node>::get(n);
	return t.is_ba_constant() && is_tau_type<node>(t.get_ba_type());
}

// A call may be inside the text of a quoted specification.
template <NodeType node>
bool may_call_definition(tref n) {
	return tree<node>::get(n).is(tree<node>::ref) || is_program_constant<node>(n);
}

template <NodeType node>
result<tref> with_enclosing_definitions(tref fm, const rewriter::rules& around,
	constant_reading how = constant_reading::enclosing)
{
	using tau = tree<node>;
	result<tref> r;
	auto needs_expansion = [&](const rr<node>& own) {
		if (!own.main) return false;
		if (tau::get(text_of<node>(own)).find_top(is_calling_constant<node>)) return true;
		return (how != constant_reading::enclosing || !around.empty())
			&& tau::get(own.main).find_top(may_call_definition<node>);
	};
	subtree_map<node, tref> changes;
	for (tref c : tau::get(fm).select_all(is_program_constant<node>)) {
		const auto& t = tau::get(c);
		if (!t.get_ba_constant_id()) continue; // not read yet
		std::optional<typename node::constant> value;
		auto expand = [&]<class BA>(const BA& v) -> result<void> {
			result<void> r;
			if (v.term) {
				const tref term = v.term->get();
				TAU_TRY(tref inner, with_enclosing_definitions<node>(term, around, how));
				if (inner == term) return r;
				TAU_TRY(auto with, tau_with_term(v, inner));
				value.emplace(std::in_place_type<BA>, std::move(with));
			} else if (needs_expansion(v.nso_rr)) {
				use_hooks_guard<node> hooks(how != constant_reading::as_written);
				tau_constant_shift_scope constant_shift(true);
				TAU_TRY(tref whole, apply_definitions_in_force<node>(v.nso_rr, around, how));
				if (whole) value.emplace(std::in_place_type<BA>,
					BA{ whole }, false, v.written_relative);
			}
			return r;
		};
		TAU_TRY_VOID(with_spec<result<void>>(t, expand));
		if (value) changes[c] = tau::get_ba_constant(*value, t.get_ba_type());
	}
	return r.with_value(changes.empty() ? fm : rewriter::replace<node>(fm, changes));
}

// A constant is a leaf. Expand it under its own specification's definitions
// before checking closure. An equal constant elsewhere can mean something
// different, and nested texts must wait for the surrounding definitions.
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
		const typename definitions<node>::text_scope here(placed.rules);
		TAU_TRY(tref with, with_enclosing_definitions<node>(sp, placed.rules,
			session ? constant_reading::value : constant_reading::enclosing));
		if (with != sp) specs[sp] = with;
	}
	return r.with_value(specs.empty() ? root
		: rewriter::replace<node>(root, specs));
}

// Each side is typed with its specification so streams have the same
// type throughout. On the sets of programs realizing the sides, the
// semantic operators are the Boolean operations of type tau.
inline constexpr auto program_set_operation(size_t nt) {
	using enum tau_parser::nonterminal;
	switch (nt) {
		case wff_semantic_neg: return bf_neg;
		case wff_sem_and: return bf_and;
		case wff_sem_or: return bf_or;
		default: return nul;
	}
}

template <NodeType node>
bool is_semantic_operator(tref n) {
	return program_set_operation(tree<node>::get(n).get_type()) != tau_parser::nul;
}

/// The refusal of a semantic operator below a syntactic one.
inline const std::string& semantic_operator_nested_message() {
	static const std::string m = "the semantic operators -, &&& and ||| "
		"are allowed only at the top level of a specification or of a "
		"constant's body: not under another operator, a quantifier or a "
		"definition, nor in a stream value";
	return m;
}

// Collect the outermost semantic expressions with their enclosing
// specifications. A syntactic operator anywhere above one forbids it.
template <NodeType node>
result<std::vector<std::pair<tref, tref>>> semantic_expressions(tref root) {
	using tau = tree<node>;
	result<std::vector<std::pair<tref, tref>>> r;
	std::vector<std::pair<tref, tref>> tops;
	tref nested = nullptr;
	enum class place { outside, inside, forbidden };
	struct scope { tref spec; place at; };
	std::vector<scope> path{{ nullptr, place::outside }};
	auto enter = [&](tref n) {
		if (nested) return false;
		const auto& t = tau::get(n);
		auto [spec, at] = path.back();
		if (is_semantic_operator<node>(n)) {
			if (at == place::forbidden) { nested = n; return false; }
			at = place::inside;
		} else switch (t.get_type()) {
			case tau::spec: spec = n; break;
			case tau::wff:
				if (at == place::outside && t.has_child()
					&& is_semantic_operator<node>(t.first())) tops.emplace_back(n, spec);
				break;
			case tau::main: case tau::start: case tau::cli: case tau::cli_command:
			case tau::sat_cmd: case tau::unsat_cmd: case tau::valid_cmd:
			case tau::realizable_cmd: case tau::unrealizable_cmd:
			case tau::unrealizable_core_cmd: case tau::explain_cmd:
			case tau::run_cmd: case tau::ltl_cmd: case tau::history_store_cmd:
			case tau::explicit_cmd: case tau::explicit_valid_cmd: break;
			default: at = place::forbidden;
		}
		path.push_back({ spec, at });
		return true;
	};
	auto leave = [&](tref) { path.pop_back(); };
	pre_order<node>(root).visit(enter, idni::all, leave);
	if (nested) return r.with_error(code::invalid_argument,
		semantic_operator_nested_message(),
		{{label::value, truncate_for_message(TAU_TO_STR(nested))}});
	return r.with_value(std::move(tops));
}

// Aliases in casts have been resolved. A bad cast takes precedence even
// over an earlier semantic operator. Both checks precede type inference.
template <NodeType node>
result<void> check_parsed_operators(tref root) {
	using tau = tree<node>;
	result<void> r;
	if (!root) return r;
	bool semantic = false;
	auto check = [&](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf_cast)) {
			semantic = semantic || is_semantic_operator<node>(n);
			return true;
		}
		const tref dest = get_ba_type_tree<node>(t.get_ba_type());
		if (!dest) return true; // An invalid id reports at the boundary.
		const auto& name = tau::get(dest)[0].get_string();
		if (pack_owns_ba_type_name<node>(name)) return true;
		r.error(code::type_error, "unknown type in cast",
			{{label::name, name}, {label::expected, node::ba::types_joined()}});
		return false;
	};
	pre_order<node>(root).search_unique(check);
	if (!semantic || r.has_error()) return r;
	if constexpr (!pack_has_tau_ba_v<node>)
		return r.with_error(code::invalid_argument, "the semantic "
			"operators -, &&& and ||| need the tau algebra");
	// a semantic operator inside a constant's own formula, or in a
	// stream value (an update), is under the operators around it
	if (!semantic_operators_allowed) return r.with_error(
		code::invalid_argument, semantic_operator_nested_message());
	TAU_TRY(auto tops, semantic_expressions<node>(root));
	if (tau_constant_body_depth) return r;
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
	return r;
}

/// The constant `{ S }:tau` of the typed specification @p spec, as the reading
/// of a constant gives that of its text (tau_ba.tmpl.h).
template <NodeType node>
result<tref> constant_of_specification(tref spec);

// Parsed definitions are already trees. An absent list stays absent.
template <NodeType node>
tref build_spec(const trefs& defs, tref formula) {
	using tau = tree<node>;
	const tref rules = defs.empty() ? nullptr : tau::get(tau::definitions, defs);
	const tref body = tau::get(tau::main, formula);
	return rules ? tau::get(tau::spec, rules, body) : tau::get(tau::spec, body);
}

/// @p root, typed, with each semantic expression as the term over the constants of
/// its sides. @p terms holds those terms in the order of the expressions: one
/// that is there already is taken.
template <NodeType node>
result<tref> desugar_semantic_operators(tref root, trefs& terms) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(auto tops, semantic_expressions<node>(root));
	subtree_map<node, tref> changes;
	const size_t type = tau_type_id<node>();
	// Fold each side, but keep the operations as written.
	auto term = [&](auto& self, tref w, tref defs) -> result<tref> {
		result<tref> r;
		while (tau::get(w).child_is(tau::wff)) w = tau::get(w).first();
		const auto& t = tau::get(w);
		const auto op = program_set_operation(t[0].get_type());
		if (op != tau::nul) {
			trefs sides;
			for (tref c : t[0].children()) {
				TAU_TRY(tref side, self(self, c, defs));
				sides.push_back(side);
			}
			use_hooks_guard<node> hooks_off(false);
			return r.with_value(tau::get_typed(tau::bf,
				tau::get_typed(op, sides, type), type));
		}
		trefs called;
		if (defs && t.find_top(may_call_definition<node>))
			for (tref d : tau::get(defs).children())
				if (tau::get(d).is(tau::rec_relation)) called.push_back(d);
		return constant_of_specification<node>(
			build_spec<node>(called, tau::trim_right_sibling(w)));
	};
	for (size_t i = 0; i < tops.size(); ++i) {
		const auto& [top, spec] = tops[i];
		if (i == terms.size()) {
			const tref defs = spec ? syntax_child(tau::get(spec), tau::definitions) : nullptr;
			TAU_TRY(tref made, term(term, top, defs));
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
		// Both readings use the same constants in expression order.
		trefs terms;
		for (tref* form : { &typed.first, options.as_typed }) {
			if (!form || !*form) continue;
			auto made = desugar_semantic_operators<node>(*form, terms);
			if (made.has_value()) { *form = made.value(); continue; }
			if (options.diagnostics) options.diagnostics->append(std::move(made).report());
			else LOG_ERROR << std::move(made).report();
			return { nullptr, {} };
		}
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

// A product can stand for an application only after linking. Keep its
// spelling until then, including the primes outside the argument.
inline size_t product_spelling(tref id, const tau_parser::tree& p,
	const std::unordered_set<tref>* spaced)
{
	using second_order::adjacent_product;
	if (p.is(tau_parser::bf_and))
		return spaced && spaced->contains(id) ? second_order::spaced_product : 0;
	if (p.is(tau_parser::bf_at_zero) || p.is(tau_parser::member_at_zero)
		|| p.is(tau_parser::product_at_zero) || p.is(tau_parser::minus_at_zero))
			return adjacent_product;
	if ((!p.is(tau_parser::bf_and_nosep) && !p.is(tau_parser::closed_product))
		|| p.children_size() != 2) return 0;
	// In (f)(0) the closing parenthesis ends the product.
	const auto* s = &p.second_tree();
	if (s->get_location()[1] < p.get_location()[1]) return adjacent_product;
	// In (f)(0)' the opening parenthesis precedes the complemented term.
	size_t complements = 0;
	for (; s->has_child() && !s->first_tree().is_t(); s = &s->first_tree()) {
		if (s->is(tau_parser::bf_neg)) ++complements;
		else if (s->children_size() != 1) break;
		if (s->first_tree().get_location()[0] > s->get_location()[0])
			return complements ? adjacent_product
				+ complements * second_order::outer_complement : 0;
	}
	return 0;
}

/// While a text is read, the definitions it can call. A constant of type tau in it
/// is read from its own text meanwhile, which calls them as well (its calls are
/// expanded by them, expand_enclosing_definitions).
inline thread_local const definition_names* definitions_around = nullptr;

// The definitions a text can call: those that @p root, its tree, states, anywhere in
// it, those of @p heads, and those of the text it stands in.
template <NodeType node>
definition_names definitions_in_reach(tref root, const std::vector<htref>* heads) {
	using tau = tree<node>;
	definition_names out;
	if (definitions_around) out = *definitions_around;
	auto add = [&out](tref head) {
		if (!unwrap_to_ref<node>(head)) return;
		const auto sig = get_rr_sig<node>(head);
		out.emplace(dict(sig.name), sig.arg_arity);
	};
	if (heads) for (const htref& h : *heads) add(h->get());
	if (root) for (tref d : tau::get(root).select_top(is<node, tau::rec_relation>))
		add(tau::get(d).first());
	return out;
}

/// Whether a builtin operation on numbers is written as a call of @p name.
inline bool names_operation(std::string_view name) {
	return std::ranges::contains(declared_names_detail::value_operations, name)
		|| std::ranges::contains(float_core::named_operations, name,
			&float_core::named_operation::name);
}

/// -a is 0 - a and abs(a) is max(a, 0 - a). The data of the operator marks it as such
/// until the tree is typed: abs of an unsigned value is refused then, and -a on type tau
/// is the complement.
template <NodeType node>
tref sign_operation(tref a, bool magnitude, size_t type = 0) {
	using tau = tree<node>;
	const auto wrap = [type](tref x) {
		return type ? tau::get_typed(tau::bf, x, type) : tau::get(tau::bf, x); };
	const tref zero = wrap(tau::get(node(tau::bf_f, 0, type != 0, type)));
	const tref opposite = tau::get(node(tau::bf_sub, 1, type != 0, type), trefs{ zero, a });
	return magnitude ? tau::get(node(tau::bf_max, 1, type != 0, type),
		trefs{ a, wrap(opposite) }) : opposite;
}

// Restore the operation for type checking and for comparison by value.
template <NodeType node>
tref linked_operation(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	return t.is(tau::bf_minus) || t.is(tau::bf_abs)
		? sign_operation<node>(t.first(), t.is(tau::bf_abs), t.get_ba_type()) : x;
}

/** @internal @copydoc with_linked_operations @endinternal */
template <NodeType node>
tref with_linked_operations(tref n) {
	const use_hooks_guard<node> off(false);
	return post_order<node>(n).apply_unique(linked_operation<node>);
}

// The spellings to link again at the next command.
// In particular a comparison printed as signbit is not a call.
template <NodeType node>
bool history_call(tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	return t.is(tau::bf_minus) || t.is(tau::bf_abs)
		|| (t.is(tau::bf_cast) && t.value.data == cast_bits)
		|| ((t.is(tau::bf_float_op) || t.is(tau::bf_float_test))
			&& !float_core::call::unpack(t.value.data).is_typed());
}

// Matching by value (operator_values) also needs to type arithmetic
// reopened by history_syntax, e.g. a shift with its original count.
template <NodeType node>
bool history_operation(tref x) {
	const auto& t = tree<node>::get(x);
	return history_call<node>(x) || (!t.get_ba_type()
		&& term_operator_nt<node>(t.get_type()) == term_operation::arithmetic);
}

// Inference keeps operand order until lowering. Take the typed tree, including
// the values of constants and the types of calls. Only an operation built by
// inference needs its written form back. In particular a signed shift takes
// a numeral or an unsigned term, never the signed word built for its count.
template <NodeType node>
tref history_syntax(tref input, tref typed) {
	using tau = tree<node>;
	auto signed_shift = [](const tau& t) {
		return (t.is(tau::bf_shl) || t.is(tau::bf_shr))
			&& has_signed_reading<node>(t.get_ba_type());
	};
	auto rewrote = [&](tref x) {
		const auto& t = tau::get(x);
		return signed_shift(t) || (t.is(tau::bf_neg) && is_tau_type<node>(t.get_ba_type()));
	};
	if (!arith_overflow_off && !tau::get(typed).find_top(rewrote))
		return with_written_sign_calls<node>(typed);

	// Under two binders one written operand can have two types. Conversely
	// two different spellings can give one typed operand.
	const use_hooks_guard<node> hooks_off(false);
	std::unordered_map<std::pair<tref, tref>, tref> seen;
	auto read = [&](auto& self, tref w, tref y) -> tref {
		w = tau::trim_right_sibling(w);
		y = tau::trim_right_sibling(y);
		if (w == y) return y;
		auto [it, fresh] = seen.try_emplace(std::pair{ w, y }, y);
		tref& result = it->second;
		if (!fresh) return result;
		const auto& a = tau::get(w);
		const auto& b = tau::get(y);
		// Inference can read an entire literal (including a quotient),
		// consume its annotation or turn it into a named constant.
		if (typeable_leaf<node>(a.get_type()) || !a.has_child()) return y;

		// The width rule puts conditions beside an atom and casts and
		// division marks around operands. None occupies a written position.
		if (has_condition<node>(y) && !has_condition<node>(w))
			return result = self(self, w, b[0].first());
		if (b.is(tau::bf) && b.has_child() && b[0].value.ext
			&& (b[0].is(tau::bf_cast) || division_operand<node>(b.first()))
			&& !(a.is(tau::bf) && a[0].value.ext && a[0].is(b[0].get_type())))
				return result = self(self, w, b[0].first());
		// A bare reference can acquire a term or formula wrapper.
		if (a.is(tau::ref) && (b.is(tau::bf) || b.is(tau::bf_ref)
			|| b.is(tau::wff) || b.is(tau::wff_ref)))
				return result = tau::get(b.value, self(self, w, b.first()));

		if (a.is(tau::bf_sub) && a.value.data && b.is(tau::bf_neg))
			return result = sign_operation<node>(
				self(self, a.second(), b.first()), false);
		// An exact right shift can be combined with the next one, or
		// become a meet with zero. Only the word has a typed counterpart.
		const auto kind = term_operator_nt<node>(a.get_type());
		const bool arithmetic = kind == term_operation::arithmetic && !a.get_ba_type();
		const bool exact = arithmetic && (b.value.ext || b.is(tau::bf_and));
		if (kind != term_operation::none && b.is(tau::bf_f)) return result = w;
		if (exact && a.is(tau::bf_shr) && a[0].child_is(tau::bf_shr)
			&& !a[0][0].get_ba_type())
			return result = tau::get(a.value,
				tau::get(tau::bf, self(self, a[0].first(), y)), a.second());
		if (!exact && a.get_type() != b.get_type()) return y;
		trefs ch;
		size_t i = 0;
		tref c = a.first();
		for (tref d : b.children()) {
			while (c && tau::get(c).is(tau::typed) && !tau::get(d).is(tau::typed))
				c = tau::get(c).right_sibling();
			if (!c) return y;
			// Restore literal counts and widthless zeros. A separately
			// typed count survives under a conversion to the word type,
			// with saturation before the conversion if it was wider.
			tref part = c;
			if (arithmetic && separate_operand<tau>(a.get_type(), i)
				&& (exact || signed_shift(b))) {
				if (!exact && tau::get(d).child_is(tau::bf_cast)) {
					tref amount = tau::get(d)[0].first();
					if (tau::get(amount).child_is(tau::bf_min)
						&& pack_modular_width<node>(tau::get(amount).get_ba_type())
							> pack_modular_width<node>(b.get_ba_type()))
						amount = tau::get(amount)[0].first();
					part = self(self, c, amount);
				}
			} else if (!exact || !tau::get(c).child_is(tau::bf_f)
				|| has_ba_type<node>(tau::get(c).first())) part = self(self, c, d);
			if (!tau::subtree_equals(part, d)) {
				if (ch.empty()) ch = b.get_children();
				ch[i] = part;
			}
			++i;
			c = tau::get(c).right_sibling();
		}
		if (ch.empty()) {
			if (!exact) return y;
			ch = b.get_children();
		}
		// term_typer stops at a typed operator. Reopen just the path
		// to an operand it must read again.
		if (kind != term_operation::none)
			return result = tau::get(a.value.ba_retype(0), ch);
		return result = tau::get(b.is(tau::bf) || inference_atom<node>(b.get_type())
			? b.value.ba_retype(0) : b.value, ch);
	};
	return with_written_sign_calls<node>(read(read, input, typed));
}

/// Whether @p n is a variable, and no stream, named @p name.
template <NodeType node>
bool is_variable_named(tref n, const std::string& name) {
	using tau = tree<node>;
	const auto& v = tau::get(n);
	return v.is(tau::variable) && v.child_is(tau::var_name)
		&& v[0].get_string() == name;
}

/// Whether @p n is a quantifier that binds a variable named @p name.
template <NodeType node>
bool binds_name(tref n, const std::string& name) {
	return is_logical_or_functional_quant<node>(n)
		&& is_variable_named<node>(tree<node>::get(n).first(), name);
}

/// Whether @p n is a quantifier or a definition that binds the name `t`. A head binds its
/// parameter, whether it is written with a type or not.
template <NodeType node>
bool binds_t(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return binds_name<node>(n, "t") || (t.is(tau::rec_relation)
		&& std::ranges::any_of(tau::get(t.first()).select_top(is<node, tau::variable>),
			[](tref v) { return is_variable_named<node>(v, "t"); }));
}

// A pass visits one name. Only its arity can distinguish two signatures.
template <NodeType node>
struct numeric_calls {
	using tau = tree<node>;
	const std::string& name;
	const definition_names& own;
	result<tref>& r;
	bool storing_value;
	std::map<size_t, bool> readings{};

	// The operation of the call @p ref as a term or a formula, as @p as_term says, or
	// alone, where either can stand (nullopt). nullptr when it stays or is refused.
	tref operation(tref ref, std::optional<bool> as_term) {
		const tref list = second_order::plain_call_args<node>(ref);
		if (!list || tau::get(ref)[0].get_string() != name) return nullptr;
		// In a plain ref only the optional type can follow ref_args.
		const auto& arguments = tau::get(list);
		const tref typed = arguments.right_sibling();
		trefs args;
		for (tref a : arguments.children())
			args.push_back(tau::trim_right_sibling(tau::get(a).first()));
		if (own.contains({ name, args.size() })) return nullptr;
		auto refuse = [&](const std::string& why) -> tref {
			r.error(code::type_error, why, {{label::value,
				truncate_for_message(TAU_TO_STR(ref))}});
			return nullptr;
		};
		auto refuse_type = [&] { return refuse("a call of " + name + " has the type of "
			"its operands: write the type on one of them"); };
		auto refuse_predicate = [&] {
			return refuse(name + " gives a value: a term, not a formula"); };
		if (storing_value && as_term) {
			const auto [at, fresh] = readings.emplace(args.size(), *as_term);
			if (!fresh && at->second != *as_term) return refuse_predicate();
			if (!*as_term) return nullptr;
		}
		if (args.size() == 1 && name == "abs") {
			if (typed) return refuse_type();
			if (as_term == false) return refuse_predicate();
			return sign_operation<node>(args[0], true);
		}
		static const bool floats = pack_owns_ba_type_name<node>("float");
		if (!floats) return nullptr;
		if (args.size() == 1 && (name == "bits" || name == "frombits")) {
			if (as_term == false) return refuse_predicate();
			// the type is that of the value, or taken from the position
			const tref type = typed ? typed : tau::get(tau::typed, tau::get(
				node(tau::type, dict(name == "bits" ? "bv" : "float"))));
			return tau::get(node(tau::bf_cast, cast_bits, 1,
				get_ba_type_id<node>(type)), args[0]);
		}
		const auto* op = float_core::find_operation(name, args.size());
		if (!op) return nullptr;
		if (typed) return refuse_type();
		if (as_term == op->is_test) return op->is_test
			? refuse(name + " is true or false: a formula, not a term") : refuse_predicate();
		float_core::call c;
		c.op = op->op;
		return tau::get(node(op->is_test ? tau::bf_float_test
			: tau::bf_float_op, c.pack(), !op->is_test, 0), args);
	}
};

// Resolve numeric builtins outside binders and user definitions. A stored
// predicate may be defined later, but all uses of its signature must agree.
template <NodeType node>
result<tref> with_operations(tref root, const declared_name_set& names,
	const definition_names& own, bool storing)
{
	using tau = tree<node>;
	result<tref> r;
	for (const std::string& name : names) {
		numeric_calls<node> calls{ name, own, r, storing &&
			std::ranges::contains(declared_names_detail::value_operations, name) };
		auto replace = [&](tref n) -> tref {
			const auto& t = tau::get(n);
			if (t.is(tau::bf_ref) || t.is(tau::wff_ref)) {
				const tref op = t.children_size() == 1
					? calls.operation(t.first(), t.is(tau::bf_ref)) : nullptr;
				return op ? op : n;
			}
			// alone, as an argument of a command, a body or a fallback. The
			// head of a definition is no call.
			trefs ch;
			size_t i = 0;
			for (tref c : t.children()) {
				const size_t at = i++;
				if (!at && t.is(tau::rec_relation)) continue;
				const tref op = calls.operation(c, std::nullopt);
				if (!op) continue;
				if (ch.empty()) ch = t.get_children();
				ch[at] = tau::get(tau::get(op).is(tau::bf_float_test)
					? tau::wff : tau::bf, op);
			}
			return ch.empty() ? n : tau::get(t.value, ch);
		};
		auto unbound = [&name](tref n) { return !binds_name<node>(n, name); };
		root = post_order<node>(root).apply_unique(replace, unbound);
		if (r.has_error()) return r;
	}
	return r.with_value(root);
}

struct definition_by_sig { rr_sig sig; tref head, body; };

// The definitions @p given in the form that find_called reads.
template <NodeType node>
std::vector<definition_by_sig> definitions_by_sig(const call_definitions<node>& given) {
	std::vector<definition_by_sig> defs;
	for (const auto& [head, body] : given)
		if (tref h = unwrap_to_ref<node>(head))
			defs.push_back({ get_rr_sig<node>(h), h, body });
	return defs;
}

// The name that the argument @p a is, or nullptr for a larger term, a constant and a
// stream. Of an index it is the letter, of `n-1` too, and nullptr for a number.
template <NodeType node>
const std::string* name_of_argument(tref a) {
	using tau = tree<node>;
	while (is<node, tau::bf>(a) || is<node, tau::offset>(a) || is<node, tau::shift>(a))
		a = tau::get(a).first();
	const auto& v = tau::get(a);
	return v.is(tau::variable) && v.child_is(tau::var_name)
		? &v[0].get_string() : nullptr;
}

// Follow a parameter through the definitions that receive it. A parameter
// can occur both as a value and as a step, so each question needs its own
// set of visited positions, even though both read the same definitions.
template <NodeType node>
struct parameter_uses {
	using tau = tree<node>;
	const std::vector<definition_by_sig>& defs;
	std::set<std::pair<size_t, size_t>> asked{};

	static bool is_call(tref n) { return is<node>(n, { tau::ref, tau::application }); }

	// A compound argument needs values even if the parameter goes unused.
	// An unknown definition can belong to a surrounding quotation and must wait.
	bool takes_value(tref call, size_t i, tref arg) {
		if (is<node, tau::application>(call) || second_order::is_operator_call<node>(call))
			return true;
		const rr_sig sig = find_called(defs, get_rr_sig<node>(call));
		for (size_t d = 0; d < defs.size(); ++d) {
			if (defs[d].sig != sig) continue;
			if (!name_of_argument<node>(arg)) return true;
			if (!asked.emplace(d, i).second) continue;
			const auto name = name_of_argument<node>(
				second_order::call_arguments<node>(defs[d].head)[i]);
			if (name && has_value(defs[d].body, *name)) return true;
		}
		return false;
	}

	// A nested call can take the name even if the outer definition is unknown.
	bool has_value(tref n, const std::string& name) {
		auto place = [&](tref x) {
			return is<node, tau::variable>(x) || is_call(x) || binds_name<node>(x, name);
		};
		for (tref u : tau::get(n).select_top(place)) {
			if (is_variable_named<node>(u, name)) return true;
			if (!is_call(u)) continue;
			const trefs args = second_order::call_arguments<node>(u);
			for (size_t i = 0; i < args.size(); ++i) {
				bool direct = false;
				for (tref x : tau::get(args[i]).select_top(place)) {
					if (is_variable_named<node>(x, name)) direct = true;
					else if (is_call(x) && has_value(x, name)) return true;
				}
				if (direct && takes_value(u, i, args[i])) return true;
			}
		}
		return false;
	}

	static tref indexes(tref n) { return syntax_child(tau::get(n), tau::offsets); }
	// Indexes follow arguments so a fixed point keeps the same argument positions.
	static trefs given(tref n) {
		trefs all = second_order::call_arguments<node>(n);
		if (const tref at = indexes(n)) for (tref c : tau::get(at).children())
			all.push_back(c);
		return all;
	}
	bool is_time(tref call, size_t i) {
		const rr_sig sig = find_called(defs, get_rr_sig<node>(call));
		// the rule at the very index of the call goes before one with a letter
		const tref at = indexes(call);
		auto at_index = [&](const definition_by_sig& d) {
			return d.sig == sig && tau::subtree_equals(indexes(d.head), at);
		};
		const bool exact = at && std::ranges::any_of(defs, at_index);
		for (size_t d = 0; d < defs.size(); ++d) {
			if (defs[d].sig != sig || (exact && !at_index(defs[d]))
				|| !asked.emplace(d, i).second) continue;
			const auto name = name_of_argument<node>(given(defs[d].head)[i]);
			if (!name) continue;
			auto named = [name](tref n) {
				return is_variable_named<node>(n, *name); };
			const auto& body = tau::get(defs[d].body);
			if (body.find_top([&](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::ctnvar) ? t.get_string() == *name
					: t.is(tau::io_var) && t.find_top(named);
			})) return true;
			for (tref u : body.select_all(is<node, tau::ref>)) {
				const trefs args = given(u);
				for (size_t j = 0; j < args.size(); ++j)
					if (const auto a = name_of_argument<node>(args[j]);
						a && *a == *name && is_time(u, j)) return true;
			}
		}
		return false;
	}
};

// Under a temporal operator, p(t) is legal if p uses its parameter only
// as a step. An application of a bound function always takes a value.
template <NodeType node>
tref call_of_the_time(tref root, const std::vector<definition_by_sig>& defs) {
	using tau = tree<node>;
	using uses = parameter_uses<node>;
	auto named_t = [](tref n) { return is_variable_named<node>(n, "t"); };
	auto takes_time = [&](tref call) {
		if (!uses::is_call(call)) return false;
		for (tref a : second_order::call_arguments<node>(call))
			if (std::ranges::any_of(tau::get(a).select_top(
				is<node, tau::variable>), named_t)) return true;
		return false;
	};
	if (!tau::get(root).find_top(takes_time)) return nullptr;
	auto written_t = [&named_t](tref n) {
		return named_t(n) && tau::get(n).children_size() > 1;
	};
	// In a history entry the type is in the node. A reserved one can be the default,
	// and one in the arguments of a function that of the call: neither shows that
	// it was written.
	auto stored_t = [&named_t](tref n) {
		const size_t type = tau::get(n).get_ba_type();
		return named_t(n) && type && !is_reserved_ba_type<node>(type);
	};
	auto no_value = [](tref n) {
		return binds_t<node>(n) || is<node, tau::offset>(n);
	};
	if (tau::get(root).find_top_until(written_t, no_value)
		|| tau::get(root).find_top_until(stored_t, [&no_value](tref n) {
			return no_value(n) || is<node, tau::bf_ref>(n); })) return nullptr;
	// Keep the last offending call under the first offending temporal
	// operator in postorder. Its spelling is part of the diagnostic.
	uses parameters{ defs };
	tref found = nullptr;
	auto outside_binders = [](tref n) { return !binds_t<node>(n); };
	auto called = [&](tref n) {
		if (uses::is_call(n) && parameters.has_value(n, "t")) found = n;
		return true;
	};
	auto over_time = [&](tref n) {
		if (is_temporal_quantifier<node>(n))
			post_order<node>(n).search_unique(called, outside_binders);
		return !found;
	};
	post_order<node>(root).search_unique(over_time, outside_binders);
	return found;
}

// A free t outside a call or offset is a variable. Inside a call, keep
// even an unused typed argument unless its parameter stands for the time.
template <NodeType node>
bool has_variable_t(trefs texts, const call_definitions<node>& defs) {
	using tau = tree<node>;
	const auto known = definitions_by_sig<node>(defs);
	auto is_t = [](tref n) { return is_variable_named<node>(n, "t"); };
	auto typed = [](tref v) {
		const size_t type = tau::get(v).get_ba_type();
		return tau::get(v).children_size() > 1
			|| (type && !is_reserved_ba_type<node>(type));
	};
	auto own = [](tref n) {
		return is<node, tau::ref>(n) || is<node, tau::offset>(n) || binds_t<node>(n); };
	while (!texts.empty()) {
		const auto& text = tau::get(texts.back());
		texts.pop_back();
		if (text.find_top_until(is_t, own)) return true;
		for (tref call : text.select_top(own)) {
			if (!is<node, tau::ref>(call)) continue;
			for (tref c : tau::get(call).children())
				if (is<node, tau::fp_fallback>(c)) texts.push_back(c);
			const trefs args = second_order::call_arguments<node>(call);
			for (size_t i = 0; i < args.size(); ++i) {
				const auto name = name_of_argument<node>(args[i]);
				if (!name) texts.push_back(args[i]);
				else if (*name == "t" && typed(tau::get(args[i]).find_top(is_t))
					&& !parameter_uses<node>{ known }.is_time(call, i))
						return true;
			}
		}
	}
	return false;
}

// A value supplied to a time parameter would be lost in the brackets.
// Check the text before any calls reached through its definitions.
template <NodeType node>
tref call_with_a_value_for_the_time(tref root, const std::vector<definition_by_sig>& defs) {
	using tau = tree<node>;
	if (defs.empty()) return nullptr;
	parameter_uses<node> times{ defs };
	auto gives_value = [&](tref c) {
		if (!is<node, tau::ref>(c)) return false;
		const trefs args = times.given(c);
		for (size_t i = 0; i < args.size(); ++i)
			if (!name_of_argument<node>(args[i]) && times.is_time(c, i)) return true;
		return false;
	};
	if (tref c = tau::get(root).find_top(gives_value)) return c;
	for (const auto& d : defs)
		if (tref c = tau::get(d.body).find_top(gives_value)) return c;
	return nullptr;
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
		if (tref head = unwrap_to_ref<node>(h->get()))
			before.definitions.insert(tree<node>::get(head)[0].get_string());
	if (text.find('?') != text.npos) {
		for (const auto n : node::ba::type_names()) before.types.emplace(n);
		if (type_defs) for (const htref& h : *type_defs)
			before.types.emplace(tree<node>::get(h->get())[0].get_string());
	}
	return mark_names(text, [context](std::string_view name) {
		return context && context->declared.contains(std::string(name)); },
		std::move(before), cli);
}

// The functions of @p fm linked, with the checks on the time given to a call. All
// relative reads and clock guards of a text use one step: they get the letter of the
// first one. The parameters of rules and the absolute clock of a run stay alone.
template <NodeType node>
result<tref> functions_linked(tref fm, bool asks, const std::vector<htref>* heads) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(fm, second_order::link_functions<node>(fm, asks, heads));
	if (!fm) return r.with_value(nullptr);
	const auto defs = definitions_by_sig<node>(definitions_read_by_calls<node>(fm));
	// A symbolic image can add a new element at every round. Fixed
	// arguments add only a fixed list of constants, even in a step
	// rule. They are the same parameters of every row of the search.
	for (const auto& d : defs) {
		if (!d.sig.offset_arity || !tau::get(d.body).find_top([](tref x) {
			if (!second_order::is_constant_operator<node>(x)) return false;
			return !second_order::detail::rigid_map<node>::fixed_argument(
				second_order::call_arguments<node>(x).front(), std::set<std::string>{},
				[](const std::string&) { return false; }, false);
		})) continue;
		auto fixed = [&](tref x) {
			if (!is<node, tau::ref>(x)) return false;
			const auto call = get_rr_sig<node>(x);
			return !call.offset_arity && find_called(defs, call) == d.sig;
		};
		if (tau::get(fm).find_top(fixed) || std::ranges::any_of(defs, [&](const auto& rule) {
			return tau::get(rule.body).find_top(fixed) != nullptr;
		})) return r.with_error(code::unsupported_operation, "a recurrence with a constant "
			"operator can produce a new image at every round. Give the call an index");
	}
	if (tref call = call_of_the_time<node>(fm, defs))
		return r.with_error(code::type_error, time_as_argument,
			{{label::value, truncate_for_message(TAU_TO_STR(call))}});
	if (tref call = call_with_a_value_for_the_time<node>(fm, defs))
		return r.with_error(code::type_error, value_as_time,
			{{label::value, truncate_for_message(TAU_TO_STR(call))}});
	std::string name;
	auto bind = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::ctnvar)) {
			const auto& v = t.get_string();
			if (v == run_time_variable) return n;
			if (name.empty()) name = v;
			return name == v ? n : tau::get(tau::ctnvar, name);
		}
		if (!t.is(tau::io_var) || t.children_size() < 2 || is_io_initial<node>(n)) return n;
		const tref time = time_of_read<node>(n);
		const auto* v = name_of_argument<node>(time);
		if (!v) return n;
		if (name.empty()) name = *v;
		if (name == *v) return n;
		return rewriter::replace<node>(n, time,
			tau::get(tau::get(time).value, tau::build_var_name(name)));
	};
	auto outside_rules = [](tref n) { return !is<node, tau::rec_relation>(n); };
	return r.with_value(pre_order<node>(fm).apply_unique(bind, outside_rules));
}

// The facts a call needs beyond its own subtree.
template <NodeType node>
struct parsed_calls {
	using tau = tree<node>;
	declared_name_set operations;
	bool numeric = false, marked_products = false;

	void note_operation(const tau& head) {
		if (head.is(tau::sym) && names_operation(head.get_string()))
			operations.insert(head.get_string());
	}

	result<tref> link(tref fm, const typename tau::get_options& options, bool storing) {
		result<tref> r;
		numeric |= !operations.empty();
		const auto* heads = options.definition_heads ? options.definition_heads
			: definitions<node>::instance().get_definition_heads();
		own = definitions_in_reach<node>(fm, heads);
		// A builtin sharing a name with a definition waits for the arity
		// after tuple expansion.
		declared_name_set shared;
		std::erase_if(operations, [&](const std::string& name) {
			const auto it = own.lower_bound({ name, 0 });
			return it != own.end() && it->first == name && shared.insert(name).second;
		});
		TAU_TRY(fm, with_operations<node>(fm, operations, own, storing));
		LOG_DEBUG << "Parse tree transformed into: " << LOG_VAL(fm);
		TAU_TRY_VOID(check_parsed_definitions<node>(fm));

		const tref written = fm;
		if (options.flatten_adts) {
			TAU_TRY(fm, adt_flatten<node>(fm, options.context, options.session_type_defs));
		}
		const bool spread = fm != written;
		if (spread) own = definitions_in_reach<node>(fm, heads);
		definitions_around = &own;
		TAU_TRY(fm, with_operations<node>(fm, shared, own, storing));
		if (options.as_written) *options.as_written = plain(spread ? written : fm);

		// A function argument can itself apply an operator.
		if (second_order::uses_operators<node>(fm)) {
			TAU_TRY(fm, second_order::constant_operators<node>(fm, options.operator_facts));
			TAU_TRY(fm, second_order::link_operators<node>(fm));
		}
		TAU_TRY(fm, functions_linked<node>(fm, options.asks_functions, options.definition_heads));
		if (fm && marked_products) if (tref x = tau::get(fm).find_top(at_zero)) {
			const std::string u = TAU_TO_STR(tau::get(x).first());
			return r.with_error(code::type_error, "(" + u + ")(0) applies a term "
				"that is no function to 0. Write (" + u + ") & 0 for the product, "
				"or a definition with an argument, as in g(x) := ..., and g(0)");
		}
		return r.with_value(fm ? plain(fm) : nullptr);
	}

private:
	// A constant reads its own text during inference. Restore the outer
	// definitions before destroying this text's set.
	definition_names own;
	const scoped_value<const definition_names*> around{
		definitions_around, definitions_around };

	/// Whether @p x is still the application of a term to 0 (bf_at_zero in
	/// parser/tau.tgf): the grammar reads no product so.
	static bool at_zero(tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf_and) && (t.value.data & second_order::adjacent_product)
			&& t[1].child_is(tau::bf_f);
	}
	tref plain(tref fm) const {
		return marked_products ? second_order::plain_products<node>(fm) : fm;
	}
};

template <NodeType node>
struct parse_tree_reader : tau_parser_nonterminals {
	using tau = tree<node>;
	using parsed = tau_parser::tree;
	using symbol = tau_parser::nonterminal;

	const typename tau::get_options& options;
	result<tref>& r;
	parsed_calls<node>& calls;

	parse_tree_reader(const typename tau::get_options& options, result<tref>& r,
		parsed_calls<node>& calls) : options(options), r(r), calls(calls) {}

	tref read(const parsed& root) {
		// In postorder only the result survives a production.
		trefs parts;
		auto visit = [&](tref id, tref) {
			const auto& p = parsed::get(id);
			if (p.is_t()) return true;
			auto [it, fresh] = converted.try_emplace(id);
			if (fresh) it->second = read_node(id, p, parts);
			return true;
		};
		post_order<tau_parser::pnode>(root.get()).search(visit);
		const auto at = converted.find(root.get());
		if (r.has_error() || at == converted.end()) return nullptr;
		return spliced ? entry_names(at->second, false) : at->second;
	}

private:
	std::unordered_map<tref, tref> converted;
	bool nlang_warned = false, letters_warned = false, arrow_reported = false;

	const tau& child(tref id) const { return tau::get(converted.at(id)); }

	// Only spec[loosedot] admits statements after the main formula.
	// A term can stand alone, even with definitions after it.
	tref join_statements(const trefs& ch) {
		const size_t first = !ch.empty() && tau::get(ch.front()).is(definitions);
		if (ch.size() <= first + 1) return tau::get(spec, ch);
		trefs defs;
		if (first) defs = tau::get(ch.front()).get_children();
		tref whole = tau::get(ch[first]).first();
		for (size_t i = first + 1; i < ch.size(); ++i) {
			const auto& t = tau::get(ch[i]);
			if (t.is(rec_relation)) { defs.push_back(ch[i]); continue; }
			DBG(assert(t.is(main));)
			const tref next = t.first();
			for (tref side : { whole, next }) if (!tau::get(side).is(wff)) {
				r.error(code::parse_error, several_statements_with_a_term,
					{{label::value, truncate_for_message(TAU_TO_STR(side))}});
				return nullptr;
			}
			whole = tau::build_wff_and(whole, next);
		}
		return build_spec<node>(defs, whole);
	}

	uint64_t checked_digits(tref d, bool position = false) {
		const uint64_t value = child(d).data();
		if (value <= (position ? max_history_position : max_count_literal)) return value;
		r.error(code::out_of_range, position ? history_position_out_of_range()
			: count_out_of_range(), {{label::value, parsed::get(d).get_terminals()}});
		return 0;
	}

	void require_function_arrow() {
		if (arrow_reported) return;
		arrow_reported = true;
		r.error(code::invalid_argument, "write a function type as "
			"bf<B>[n->1], for example bf<sbf>[2->1] or bf[2->1]");
	}

	tref function_type(const parsed& p) {
		tref arity = nullptr, base = nullptr, outputs = nullptr;
		for (tref c : p.children()) {
			const tref value = converted.at(c);
			const auto& part = tau::get(value);
			if (part.is(subtype)) arity = value;
			else if (part.is(type)) base = value;
			else if (part.is(digits)) outputs = c;
		}
		if (arity && !outputs) require_function_arrow();
		// The tree keeps the arity before the base, even in bf<B>[n->1].
		trefs args;
		if (arity) args.push_back(arity);
		if (base) args.push_back(base);
		const tref one = tau::get(node(type, dict("bf")), args);
		if (!outputs) return one;
		// An out-of-range count also gives zero from checked_digits.
		const uint64_t k = checked_digits(outputs);
		if (!child(outputs).data())
			r.error(code::invalid_argument, "in bf<B>[n->k] "
				"the number k of values is at least 1");
		else if (k > 1 && !base) r.error(code::invalid_argument,
			"a function with several values names its algebra, as in "
				"bf<sbf>[2->" + std::to_string(k) + "]");
		else if (k > 1) return adt_transformation_type<node>(one, tau::get_num(k));
		return one;
	}

	tref read_type(const parsed& p, const trefs& ch) {
		const auto& head = tau::get(ch.front());
		// A function or operator already supplied the whole type.
		if (head.is(type)) return ch.front();
		const auto& name = head.get_string();
		if (ch.size() == 2 && name == "bf") require_function_arrow();
		if (!nlang_warned && name == "nlang" && pack_owns_ba_type_name<node>(name)) {
			nlang_warned = true;
			r.warning(std::string(messages::nlang_defunct));
		}
		// Use the checked numbers for the bounds, the original digits for errors.
		auto number = [&](size_t i) { return tau::get(ch[i])[0].get_num(); };
		auto spelling = [&] {
			std::string text = name + "[" + p.second_tree().get_terminals();
			if (p.children_size() == 3) text += "," + p.third_tree().get_terminals();
			return text + "]";
		};
		if (ch.size() == 2 && (name == "bv" || name == "int")
			&& pack_owns_ba_type_name<node>(name)) {
			const auto width = number(1);
			if (!width || width > 0xffff)
				r.error(code::invalid_argument, name == "bv"
					? "a bitvector width is a number from 1 to 65535"
					: "an integer width is a number from 1 to 65535",
					{{label::value, spelling()}});
		}
		if (const auto f = float_core::named_format(name);
			f && ch.size() == 1 && pack_owns_ba_type_name<node>(name))
			return tau::get(node(type, dict("float")),
				tau::get(subtype, tau::get_num(f->e)),
				tau::get(subtype, tau::get_num(f->p)));
		if (name == "float" && pack_owns_ba_type_name<node>(name)
			&& (ch.size() == 2 || (ch.size() == 3
				&& !float_core::is_format(number(1), number(2)))))
			r.error(code::invalid_argument, "a floating-point "
				"type is float[e,p], e exponent bits from 3 to 15 "
				"and a precision p from 2 to 113 that is at most "
				"2^(e-1) - 1, as f16, f32, f64 and f128 are",
				{{label::value, spelling()}});
		if (ch.size() == 3 && name != "float")
			r.error(code::invalid_argument, "only a floating-point type takes two numbers",
				{{label::name, name}});
		return tau::get(node(type, head.get_string_id()),
			ch.data() + 1, ch.size() - 1);
	}

	// Equal subtrees share a node, even when only one came from history.
	// Mark the entry's names until all enclosing binders have been read.
	static constexpr char entry_mark = '#';
	bool spliced = false;
	size_t apart = 0;

	tref entry_names(tref n, bool mark) {
		subtree_map<node, tref> change;
		subtree_set<node> linked;
		auto relinked = [&](tref v) { linked.insert(v); return v; };
		const bool relink = mark && tau::get(n).find_top(history_call<node>);
		auto rename = [&](tref v) {
			const auto& t = tau::get(v);
			// A splice bypassed read_node. Its calls resolve here too,
			// including against definitions local to this text.
			if (mark && t.is(ref) && t.has_child()) calls.note_operation(t[0]);
			if (relink && t.is(bf_minus)) {
				calls.numeric = true;
				return relinked(sign_operation<node>(t.first(), false));
			}
			if (relink && history_call<node>(v)) {
				std::string name;
				tref type = nullptr;
				if (t.is(bf_abs)) name = "abs";
				else if (t.is(bf_cast)) {
					type = ba_types<node>::type_tree_or_null(t.get_ba_type());
					name = type && tau::get(type)[0].get_string() == "float"
						? "frombits" : "bits";
				} else name = float_core::operation_name(
					float_core::call::unpack(t.value.data).op);
				calls.operations.insert(name);
				tref call = tau::build_ref(name, t.get_children());
				if (type) call = tau::get(ref, trefs{ tau::get(call).first(),
					tau::get(call).second(), type });
				return relinked(tau::get(t.is(bf_float_test) ? wff_ref : bf_ref, call));
			}
			// A typed operator hides the call below it from term_typer. Only
			// reopen its ancestors. A sibling spliced from another entry may
			// already be a typed shift, including its converted count.
			if (relink) for (tref c : t.children()) if (linked.contains(c)) {
				if (!t.value.ext && t.get_ba_type()
					&& term_operator_nt<node>(t.get_type()) != term_operation::none)
					return relinked(t.replace_value(t.value.ba_retype(0)));
				return relinked(v);
			}
			if (!t.is(var_name)) return v;
			const auto& name = t.get_string();
			if (!mark && !name.ends_with(entry_mark)) return v;
			// The traversal memoizes parents only. A long name can be a repeated leaf.
			auto [it, fresh] = change.try_emplace(v);
			if (fresh) it->second = tau::build_var_name(
				mark ? name + entry_mark : name.substr(0, name.size() - 1));
			return it->second;
		};
		return relink ? post_order<node>(n).apply_unique(rename)
			: pre_order<node>(n).apply_unique_until_change(rename);
	}

	// A stored formula replaces its wff wrapper. A command can take several
	// entries, including a term that stays a reference.
	tref splice(symbol nt, trefs& ch) {
		for (tref& c : ch) {
			if (!tau::get(c).is(history)) continue;
			if (tref entry = (*options.history_lookup)(c)) {
				spliced = true;
				c = entry_names(entry, true);
				if (nt == wff) return c;
			} else if (nt == wff) r.error(code::invalid_argument,
				"the history reference cannot be used here");
		}
		return nullptr;
	}

	void separate_binder(tref& v, tref& body) {
		const auto& var = tau::get(v);
		if (!var.is(variable) || !var.child_is(var_name)) return;
		const std::string marked = var[0].get_string() + entry_mark;
		if (!tau::get(body).find_top([&](tref k) {
			const auto& t = tau::get(k);
			return t.is(var_name) && t.get_string() == marked;
		})) return;
		const tref fresh = tau::build_var_name(marked + std::to_string(++apart));
		body = rewriter::replace<node>(body, var.first(), fresh);
		v = rewriter::replace<node>(v, var.first(), fresh);
	}

	// Lists and binders nest to the right. Only the outer node gets its
	// wrapper from the parent production.
	static tref nest(symbol op, symbol wrapper, const trefs& left, tref right) {
		DBG(assert(!left.empty());)
		for (size_t i = left.size() - 1; i; --i)
			right = tau::get(wrapper, tau::get(op, left[i], right));
		return tau::get(op, left.front(), right);
	}

	tref quantify(symbol nt, const trefs& ch) {
		const auto wrapper = nt == wff_all || nt == wff_ex ? wff : bf;
		auto vars = tau::get(ch[0]).get_children();
		// Only a history entry can bring a wrapper of its own.
		if (!spliced) return nest(nt, wrapper, vars, ch[1]);
		tref body = tau::get(ch[1]).only_child();
		for (tref& v : vars) separate_binder(v, body);
		return nest(nt, wrapper, vars, tau::get(wrapper, body));
	}

	// The type beside a name stays on the variable until linking. A type
	// after the arguments belongs to the result of the call.
	static tref applied(trefs& ch) {
		const auto& first = tau::get(ch[0]);
		const bool annotated = first.is(variable);
		const auto& base = annotated ? first[0] : first;
		const auto& path = annotated ? first[1] : tau::get(ch[1]);
		std::string name = base.is(io_var) ? base.to_str() : base.get_string();
		if (path.is(member_path))
			for (tref m : path.children()) name += "." + tau::get(m).get_string();
		// An unannotated member has one tuple argument.
		if (!annotated) return tau::get(bf_ref, tau::build_ref(name, { ch[2] }));
		const tref v = ch[0];
		ch[0] = tau::build_sym(name);
		return tau::get(bf_ref, tau::get(ref, ch), v);
	}

	// -a. Without parentheses a quantified term or a call with a fallback would take in
	// more than the - does, and `-G -x = 0` has the operator G.
	tref opposite(const parsed& p, tref a) {
		using tt = typename tau::traverser;
		const auto& x = tau::get(a)[0];
		const bool closed = p.first_tree().get_location()[1] < p.get_location()[1];
		if (!closed && (x.is(bf_fall) || x.is(bf_fex)
			|| (tt(a) | bf_ref | ref | fp_fallback | tt::ref)
			|| (x.is(variable) && x.child_is(var_name)
				&& is_temporal_word(x[0].get_string()))))
			r.error(code::invalid_argument, "put the term behind the - in "
				"parentheses", {{label::value, "-" + truncate_for_message(
					TAU_TO_STR(a))}});
		return sign_operation<node>(a, false);
	}

	void warn_letters(const parsed& p, const trefs& ch) {
		if (letters_warned || !pretty_printer_charvar || p.children_size() != 2
			|| !p.first_tree().is(source)) return;
		auto note = letters_constant_note(tau::get(ch[0]).get_string(),
			unmarked(p.second_tree().get_terminals()));
		if (note.empty()) return;
		letters_warned = true;
		r.warning(note);
	}

	void read_stream(symbol nt, tref x) {
		using tt = typename tau::traverser;
		const bool declaration = nt != io_var;
		const auto& stream_node = tau::get(x);
		if (stream_node.child_is(var_name)) {
			const auto& name = stream_node[0].get_string();
			if (!name.empty() && refuses_engine_stream_name(name, declaration)) {
				r.error(code::invalid_argument, is_engine_hidden_stream_name(name)
					? std::string(engine_stream_name_refused) : reserved_stream_message,
					{{label::name, name}});
				return;
			}
		}
		if (!declaration || !options.context) return;
		auto& ctx = *options.context;
		const tref filename = tt(x) | stream | q_file_name | file_name | tt::ref;
		const auto id = filename ? tau::get(filename).get_string_id() : 0;
		const tref v = tau::get(variable, tau::get(io_var, stream_node.first()));
		auto key = tau::geth(v);
		// A redeclaration can change direction. A run reads inputs first.
		(nt == input_def ? ctx.outputs : ctx.inputs).erase(key);
		(nt == input_def ? ctx.inputs : ctx.outputs)[key] = id;
		if (!options.defer_declarations) ctx.declare(v);
	}

	tref read_node(tref id, const parsed& p, trefs& ch) {
		auto nt = static_cast<symbol>(tree_symbol[p.get_nt()]);
		switch (nt) {
			case digits: {
				// Saturate above both bounds. The parent knows which applies.
				static_assert(node::data_mask > max_history_position
					&& max_history_position > max_count_literal);
				const auto n = parse_whole_integer<uint64_t>(p.get_terminals());
				return tau::get(node(nt, std::min<uint64_t>(
					n.value_or(node::data_mask), node::data_mask)));
			}
			case integer: {
				const bool neg = p.children_size() == 2;
				const int_t i = static_cast<int_t>(checked_digits(
					neg ? p.second() : p.first()));
				return tau::get(node(nt, node::integer_data(neg ? -i : i)));
			}
			case num: case history_id:
				return tau::get(node(nt, checked_digits(p.only_child(), nt == history_id)));
			case fn_type: return function_type(p);
			default: break;
		}
		if (nt != type && tau::is_string_nt(nt)) return tau::get(nt, unmarked(p.get_terminals()));

		ch.clear();
		for (tref c : p.children()) {
			const auto it = converted.find(c);
			if (it != converted.end() && it->second) ch.push_back(it->second);
		}
		switch (nt) {
			case op_type: case lh_type: {
				const auto text = p.get_terminals();
				return tau::get(node(type, dict(text.substr(0, text.find('<')))), ch);
			}
			case type: return read_type(p, ch);
			case wff_all: case wff_ex: case bf_fall: case bf_fex:
				return quantify(nt, ch);
			case wff_once: case wff_historically: {
				// once φ is T S φ, historically φ is !once !φ.
				const bool hist = nt == wff_historically;
				const tref since = tau::build_wff_since(tau::_T(),
					hist ? tau::build_wff_neg(ch[0]) : ch[0]);
				return tau::trim(hist ? tau::build_wff_neg(since) : since);
			}
			case bf_abs:
				calls.operations.insert("abs");
				return tau::get(bf_ref, tau::build_ref("abs", ch));
			case bf_minus: calls.numeric = true; return opposite(p, ch[0]);
			case bf_cast: {
				// An alias can supply the type. Check the name after flattening.
				const auto dest = tau::get(typed, ch[0]);
				return tau::get(node(nt, cast_written, false, get_ba_type_id<node>(dest)), ch[1]);
			}
			case wff_and: case wff_or: case bf_or: {
				DBG(assert(ch.size() >= 2);)
				const tref last = ch.back();
				ch.pop_back();
				return nest(nt, nt == bf_or ? bf : wff, ch, last);
			}
			case bf_and: {
				// A product applied to 0 behind a minus comes as the only part.
				if (ch.size() == 1) return ch[0];
				// A member or a product that touches its (0) comes without a term around it.
				if (!tau::get(ch[0]).is(bf)) ch[0] = tau::get(bf, ch[0]);
				const size_t how = product_spelling(id, p, options.like_applications);
				calls.marked_products |= how != 0;
				return tau::get(node(nt, how), ch);
			}
			case bf_ref:
				if (ch.size() > 1) return applied(ch);
				break;
			case ref: calls.note_operation(tau::get(ch[0])); break;
			case bf_tuple: return tau::get(bf, tau::get(nt, ch));
			case ba_constant: warn_letters(p, ch); break;
			case type_body:
				// An alias can carry the arity on the body itself.
				if (ch.size() == 2 && tau::get(ch[0]).is(type)
					&& tau::get(ch[0]).get_string() == "bf") require_function_arrow();
				break;
			// Rounding shares the grammar's directive and command with overflow.
			case overflow_directive:
				if (tau::get(ch[0]).is(rounding_sym)) nt = rounding_directive;
				break;
			case overflow_cmd:
				if (tau::get(ch[0]).is(rounding_directive)) nt = rounding_cmd;
				break;
			case spec: return join_statements(ch);
			case io_var: case input_def: case output_def: {
				const tref x = tau::get(nt, ch);
				read_stream(nt, x);
				return x;
			}
			default: break;
		}
		if (options.history_lookup && reads_history_as_typed(nt))
			if (tref formula = splice(nt, ch)) return formula;
		return tau::get(nt, ch);
	}
};

// While the text of an update is read, what takes the text as it was typed, before any of
// it is folded (keep_text_in), and gives the text to read on. Null otherwise.
using text_reading = std::function<tref(tref)>;
inline thread_local const text_reading* update_as_typed = nullptr;

// The extent of the reading of an update's text; an empty reading reads it as any other.
struct update_as_typed_scope {
	const text_reading reading;
	const scoped_value<const text_reading*> here{ update_as_typed,
		reading ? &reading : nullptr };
	explicit update_as_typed_scope(text_reading r) : reading(std::move(r)) {}
};

// A decision starts at step zero. Check the original offsets first,
// since writing out a call can remove its index.
template <NodeType node>
result<tref> shift_and_check_input(tref unshifted,
	const typename tree<node>::get_options& options)
{
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(bool negative, has_negative_offset<node>(unshifted));
	if (negative) return r.with_error(code::type_error,
		messages::formula_has_semantic_error);

	tref fm = unshifted;
	{
		std::optional<defer_past_forward_shift_scope> defer;
		if (options.defer_past_forward_shift) defer.emplace();
		std::optional<start_reads_at_zero_scope> zero;
		if (options.check_spec_time && options.start_at_zero) zero.emplace();
		// Inference will guard comparisons and shift each side of a
		// semantic operator when its types are known.
		std::optional<reads_untyped_scope> untyped;
		if (!options.infer_ba_types) untyped.emplace();
		if (options.infer_ba_types || !tau::get(fm).find_top(is_semantic_operator<node>)) {
			// Typed, and with the hooks still off. A constant inside an update has
			// a past of its own.
			if (update_as_typed && options.infer_ba_types && !tau_constant_shift
				&& !ltl_finite_routing()) fm = (*update_as_typed)(fm);
			TAU_TRY(fm, shift_forward_references<node>(fm));
		}
	}

	if constexpr (pack_has_tau_ba_v<node>) {
		if (options.infer_ba_types) {
			TAU_TRY(fm, expand_enclosing_definitions<node>(fm, options.context));
		}
	}
	TAU_TRY(bool invalid, has_semantic_error<node>(fm));
	if (invalid) return r.with_error(code::type_error,
		messages::formula_has_semantic_error);

	if (!options.history_lookup || !tau::get(unshifted).is(tau::cli))
		return r.with_value(fm);
	TAU_TRY(tref shown, with_quantifiers_given_back<node>(unshifted, fm));
	// A specification returned by whatis can itself refer to its
	// definitions inside a constant.
	if constexpr (pack_has_tau_ba_v<node>) {
		if (shown != fm) {
			TAU_TRY(shown, expand_enclosing_definitions<node>(shown, options.context));
		}
	}
	return r.with_value(shown);
}

// Check an open fragment under a time binder, then give back its free
// indices. The typed copy kept for the next command needs them too.
template <NodeType node>
result<tref> read_input_time(tref input, tref as_typed,
	const typename tree<node>::get_options& options)
{
	using tau = tree<node>;
	result<tref> r;
	if (options.check_spec_time) {
		for (tref spec : input_specifications<node>(input)) {
			TAU_TRY([[maybe_unused]] bool bound, options.check_spec_time(spec));
		}
		TAU_TRY([[maybe_unused]] bool written_bound,
			check_spec_time_written_out<node>(input, options.check_spec_time));
	}

	const bool fragment = options.keep_free_time && open_time_fragment<node>(input);
	auto scope = [&](tref fm, std::vector<size_t>& positions, bool warn) {
		const tref flat = unnest_nested_always<node>(fm);
		if (warn && !fragment) warn_implicit_always_of_input<node>(flat, r);
		if (options.history_lookup) positions = stored_fragments<node>(fm);
		return fragment ? scope_bare_clauses<node>(flat)
			: stored_fragments_under_always<node>(flat, positions);
	};
	std::vector<size_t> wrapped;
	const tref unshifted = scope(input, wrapped, options.warn_implicit_always);
	if (options.before_shift) {
		std::vector<size_t> other;
		*options.before_shift = as_typed && as_typed != input
			? scope(as_typed, other, false) : unshifted;
	}
	TAU_TRY(tref fm, shift_and_check_input<node>(unshifted, options));
	if (!wrapped.empty() && input != fm) {
		auto restore = [&](tref& line, tref original) {
			line = map_stored_fragments<node>(line, wrapped,
				[original](size_t i, tref) { return tau::get(original)[i].get(); });
		};
		restore(fm, input);
		if (options.before_shift && as_typed) restore(*options.before_shift, as_typed);
	}
	return r.with_value(fragment ? input : fm);
}

/** @internal @copydoc tree::get(const tau_parser::tree&, get_options&) @endinternal */
template <NodeType node>
result<tref> tree<node>::get(const tau_parser::tree& ptr, get_options& options) {
	result<tref> r;
	parsed_calls<node> calls;
	tref fm = nullptr;
	{
		// A comparison can wait for an enclosing text. Leave hooks off
		// through the time checks, then restore them before reget.
		use_hooks_guard<node> hooks_off(false);
		fm = parse_tree_reader<node>(options, r, calls).read(ptr);
		if (r.has_error()) return r;
		if (!fm) return r.with_value(nullptr);
		const auto* inherited = options.session_type_defs
			? options.session_type_defs : value_type_defs<node>;
		const auto local = options.infer_ba_types && holds_unread_tau_constant<node>(fm)
			? types_for_values<node>(fm, inherited) : htrefs{};
		const scoped_value types{ value_type_defs<node>, local.empty() ? inherited : &local };
		const bool storing = ptr.is(cli) && ptr.children_size() == 1
			&& ptr.first_tree().children_size() == 1
			&& ptr.first_tree().first_tree().is(history_store_cmd);
		TAU_TRY(fm, calls.link(fm, options, storing));
		TAU_TRY_VOID(check_parsed_operators<node>(fm));

		tref as_typed = nullptr;
		if (options.infer_ba_types) {
			// A constant reads its text during inference. The report also
			// tells inference which warnings have already been given.
			const text_around_scope text(fm);
			// The definitions of a text are typed in the order of their calls, some of
			// them in a text of their own: no one tree has them all before lowering.
			tref unlowered = nullptr;
			const bool keeps = options.operators && calls.numeric
				&& !get(fm).find_top(tau_lang::is<node, tau::definitions>);
			// Pair applications in the call form used by inference. Restoring
			// them can expand one function over time into a table of values.
			const bool applications = keeps && second_order::has_application<node>(fm);
			if (applications) fm = second_order::as_calls<node>(fm);
			const type_inference_options how{ .use_defaults = options.use_default_types,
				.diagnostics = &r.report(), .comparisons_wait = true,
				.as_typed = options.before_shift ? &as_typed : nullptr,
				.unlowered = keeps ? &unlowered : nullptr };
			auto [inferred, scope] = infer_ba_types<node>(fm, options.global_scope,
				options.definition_heads, how);
			if (!inferred) {
				if (!r.has_error()) r.error(code::type_error,
					"type inference produced no tree");
				return r;
			}
			// Even an operation that needs a type from a later command compares like
			// the corresponding call.
			if (unlowered) unlowered = history_syntax<node>(fm, unlowered);
			if (applications) for (tref* form : { &inferred, &as_typed, &unlowered })
				if (*form) *form = second_order::as_applications<node>(*form);
			if (unlowered && get(unlowered).find_top(history_call<node>))
				*options.operators = canonize_quantifier_ids<node>(unlowered);
			fm = inferred;
			if (auto wrong = second_order::function_error<node>(fm); !wrong.empty())
				return r.with_error(code::type_error, wrong);

			// The names of operator values belong only to this text.
			std::erase_if(scope, [](const auto& e) {
				return second_order::names_value<node>(e.first); });
			if (options.context) {
				TAU_TRY_VOID(options.context->update_types(scope));
			}
			if (options.global_scope) *options.global_scope = std::move(scope);

			// Only a closed term denoting a set of programs can be a specification.
			const auto sp = get(fm).is(spec) ? tt(fm) : tt(fm) | spec;
			const tref term = sp | main | bf | tt::ref;
			if (term && (!is_spec_type<node>(get(term).get_ba_type())
				|| get(term).find_top(tau_lang::is<node, variable>)))
				return r.with_error(code::type_error, messages::term_is_no_specification);
		}
		TAU_TRY(fm, read_input_time<node>(fm, as_typed, options));
	}

	// Renaming rebuilds the ancestors of a bound variable. It must not
	// fold just that part of a text requested without simplification.
	const bool rename_without_hooks = !options.reget_with_hooks
		|| (options.infer_ba_types && waits_for_expansion<node>(fm));
	if (options.reget_with_hooks) fm = reget_read_now<node>(fm);

#ifdef DEBUG
	if (options.infer_ba_types && options.reget_with_hooks && options.use_default_types) {
		auto check = [](tref n) {
			const auto& t = get(n);
			// Use the full term set, including arithmetic and functional operators.
			if (tau::is_term_nt(t.value.nt) && !t.is(capture) && !t.get_ba_type()) {
				LOG_ERROR << "Untyped term node: " << LOG_FM(n);
				assert(false);
			}
			return true;
		};
		auto visit = [](tref n) { return !get(n).is(offset); };
		pre_order<node>(fm).visit(check, visit, identity);
	}
#endif

	if (options.infer_ba_types) {
		std::optional<use_hooks_guard<node>> hooks_off;
		if (rename_without_hooks) hooks_off.emplace(false);
		const tref written = fm;
		fm = canonize_quantifier_ids<node>(fm);
		second_order::keep_written_names<node>(written, fm);
	}
	LOG_TRACE << "get/transformed: " << LOG_VAL(fm);
	return r.with_value(fm);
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
	if (!parse.dynamic_ctx) {
		if (options.session_type_defs && value_type_names)
			fallback_names.values = value_type_names->values;
		parse.dynamic_ctx = &fallback_names;
	}
	const std::string marked = with_names_marked<node>(source,
		options.context, options.definition_heads, {}, options.session_type_defs,
		parse.start == tau_parser::cli);
	limited_reading text(marked, command_limits_due());
	auto result = parse_tau_text(text, parse);
	answer_stopped_reading(text);
	auto with_source = options;
	with_source.source = &source;
	// Casts inside a quotation see the names registered by this parse.
	const scoped_value names{ value_type_names,
		parse.dynamic_ctx->values.empty() ? value_type_names : parse.dynamic_ctx };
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
