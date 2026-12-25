// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
#ifndef __IDNI__TAU__CPP_CODEGEN_TMPL_H__
#define __IDNI__TAU__CPP_CODEGEN_TMPL_H__

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "dict.h"
#include "io_context.h"
#include "utility/escapes.h"

namespace idni::tau_lang {

namespace codegen_detail {

// Sanitize a name into a valid C++ identifier fragment.
inline std::string sanitize(const std::string& name) {
	std::string r;
	for (char c : name) {
		if (std::isalnum((unsigned char)c) || c == '_') r += c;
		else r += '_';
	}
	if (r.empty() || std::isdigit((unsigned char)r[0])) r = "_" + r;
	return r;
}

// Whether `name` cannot be a member name in the emitted C++: a keyword or an
// alternative operator token (sanitize leaves these as they are).
inline bool is_cpp_reserved_word(const std::string& name) {
	static const std::set<std::string> words = {
		"alignas", "alignof", "and", "and_eq", "asm", "atomic_cancel",
		"atomic_commit", "atomic_noexcept", "auto", "bitand", "bitor",
		"bool", "break", "case", "catch", "char", "char8_t", "char16_t",
		"char32_t", "class", "co_await", "co_return", "co_yield", "compl",
		"concept", "const", "const_cast", "consteval", "constexpr",
		"constinit", "continue", "decltype", "default", "delete", "do",
		"double", "dynamic_cast", "else", "enum", "explicit", "export",
		"extern", "false", "float", "for", "friend", "goto", "if", "inline",
		"int", "long", "mutable", "namespace", "new", "noexcept", "not",
		"not_eq", "nullptr", "operator", "or", "or_eq", "private",
		"protected", "public", "reflexpr", "register", "reinterpret_cast",
		"requires", "return", "short", "signed", "sizeof", "static",
		"static_assert", "static_cast", "struct", "switch", "synchronized",
		"template", "this", "thread_local", "throw", "true", "try",
		"typedef", "typeid", "typename", "union", "unsigned", "using",
		"virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq"
	};
	return words.contains(name);
}

// The cubes of an edge label (`hoa_label::to_dnf`), one generated edge each.
//
// LG-4: Spot prints strategy edge labels as sums of products, so a label
// may carry '|' and parentheses; reading it conjunct by conjunct would pick
// a wrong AP or widen the guard to `true`. Every cube of the label is an
// edge, whatever their number; a label that does not read is an error,
// never an omitted edge: a program or a table that lacks a transition of
// the strategy does not play it.
inline result<hoa_label::dnf> edge_cubes(const std::string& text) {
	result<hoa_label::dnf> r;
	auto cubes = hoa_label::to_dnf(text);
	if (!cubes) return r.with_error(code::parse_error,
		"an edge label of the strategy is not a HOA label",
		{{label::value, truncate_for_message(text)}});
	return r.with_value(std::move(*cubes));
}

// The number of edges the table of @p aut has: one per cube of every edge
// label, as table_layout::build_edges walks them. A label may print as a sum of
// products, so this is not the number of HOA edges; a bound on the size of
// a table counts what the table holds. A label that does not read counts as
// one, and the build of the table reports it.
inline size_t table_edge_count(const hoa_automaton& aut) {
	size_t n = 0;
	for (size_t s = 0; s < aut.num_states && s < aut.edges.size(); ++s)
		for (const auto& e : aut.edges[s]) {
			auto cubes = hoa_label::to_dnf(e.guard_label);
			n += cubes ? cubes->size() : 1;
		}
	return n;
}

// One entry per proposition. Index zero is the don't-care slot for a
// proposition the automaton does not carry.
struct table_prop {
	size_t index = 0;
	tref atom = nullptr, var = nullptr;
	bool input = false, data = false, counter = false, written = false;
	std::optional<bool> negated;
	field_kind kind = field_kind::flag;
	std::string name;
	std::vector<std::string> template_vars;
};

inline bool has_suffix_after(std::string_view name, std::string_view prefix) {
	return name.size() > prefix.size() && name.starts_with(prefix);
}

// Whether a carrier-typed output atom is a flag, and if so whether its guard
// slot is the complement of its prop (true) or the prop itself (false).
// A flag output's guard slot is written into the variable as-is
// (table_step_provider, emit_program), so a carrier-typed output atom is a
// flag only when its prop's truth decides the variable's value: `var = 1`
// (false: the slot is the value), `var = 0` (true: the slot is the value's
// complement, and the table flips it so writers never see the
// difference), or a synthesis-internal state bit (o__ltl_ms*, o__ltl_s*),
// whose atoms are built as `var = 1`. nullopt for any other carrier atom
// (`var = x`), which takes the witness path. The atom reaches here
// canonicalised: bf_eq over two bf children, a constant one being a typed
// bf_t or bf_f.
template <NodeType node>
std::optional<bool> carrier_flag_negated(tref atom_ref, tref io_var_ref) {
	using tau = tree<node>;
	const std::string& name = get_var_name<node>(io_var_ref);
	if (has_suffix_after(name, "o__ltl_ms") || has_suffix_after(name, "o__ltl_s"))
		return false;
	const auto& atom = tau::get(atom_ref);
	if (!atom.child_is(tau::bf_eq) || atom[0].children_size() != 2)
		return std::nullopt;
	const auto& eq = atom[0];
	for (size_t i : { 0u, 1u }) {
		if (!eq[i].child_is(tau::variable)) continue;
		if (eq[1 - i].child_is(tau::bf_t)) return false;
		if (eq[1 - i].child_is(tau::bf_f)) return true;
	}
	return std::nullopt;
}

// Counter bits, past testers and step guards have no output stream.
// The thresholds of step guards occupy input slots of their own.
inline bool is_internal_ltl_output_prop(const std::string& p) {
	return has_suffix_after(p, "o__ltl_ctr") || has_suffix_after(p, "__past_s")
		|| has_suffix_after(p, "__past_t") || has_suffix_after(p, "__step_ge");
}

// A self-lookback reads two variables of one name. It can have one flag
// slot, but its data value depends on the earlier step. Only an emitted
// program can bake a witness. The provider solves data atoms at each step.
template <NodeType node>
void classify_atom_field(table_prop& p, const program_desc* program) {
	using tau = tree<node>;
	const auto& vars = get_free_vars<node>(p.atom);
	const size_t carrier = ba_types<node>::id(bool_carrier_type<node>());
	const size_t tau_id = ba_types<node>::id(tau_type<node>());
	p.data = std::ranges::any_of(vars, [&](tref v) {
		size_t type = tau::get(v).get_ba_type();
		if (!type || type == carrier) return false;
		// A revision carries tau as flags of the update stream.
		return type == tau_id ? !(program && program->revisable)
			: !is_reserved_ba_type<node>(type);
	});
	if (p.input || vars.empty() || (!program && p.data)) return;
	const auto& name = get_var_name<node>(vars.front());
	if (std::ranges::any_of(vars, [&](tref v) {
		return get_var_name<node>(v) != name; }))
	{
		if (!program) return;
		for (tref v : vars)
			if (io_var_direction<node>(io_var_node<node>(v)) != 1)
				p.template_vars.push_back(get_var_name<node>(v));
		if (!p.template_vars.empty()) p.kind = field_kind::witness_template;
		return;
	}
	p.name = name;
	p.var = vars.front();
	p.negated = carrier_flag_negated<node>(p.atom, p.var);
	if (!program || name.empty()) return;
	const size_t type = tau::get(p.var).get_ba_type();
	if (type == carrier && p.negated) return;
	if (type != carrier && !p.data) return;
	if (vars.size() == 1 && pack_type_has_codegen_witness<node>(type))
		p.kind = field_kind::witness;
	else {
		p.kind = field_kind::witness_template;
		p.template_vars.push_back(name);
	}
}

// Whether the output atom @p atom_ref of kind @p kind leaves its output one
// value: a flag, whose bit it decides, or `output = constant`.
template <NodeType node>
bool atom_fixes_output(tref atom_ref, field_kind kind) {
	using tau = tree<node>;
	if (kind == field_kind::flag) return true;
	const auto& atom = tau::get(atom_ref);
	if (kind != field_kind::witness || !atom[0].is(tau::bf_eq)) return false;
	auto variable = [](const auto& t) {
		return t.has_child() && t.child_is(tau::variable); };
	auto constant = [](const auto& t) {
		return t.has_child() && (t.child_is(tau::ba_constant)
			|| t.child_is(tau::bf_f) || t.child_is(tau::bf_t)); };
	const auto &l = atom[0][0], &r = atom[0][1];
	return (variable(l) && constant(r)) || (constant(l) && variable(r));
}

// Snapshot the emitting process's full ba-type registry, in id order, as
// replayable recipes: a reserved builder, a pack family (+param), or a bare
// syntactic type tree. The program replays every entry and checks its
// id, so each numeric type id baked anywhere in the desc resolves to the
// same type in the artifact -- static initialization registers types before
// main in both processes, in an order neither controls, and only a full
// replay-with-assert makes the numbering portable. An unsupported_operation
// error names a type none of the three recipes rebuilds.
template <NodeType node>
result<std::vector<ba_type_entry>> snapshot_ba_type_registry() {
	using namespace ba_types_detail;
	result<std::vector<ba_type_entry>> r;
	std::vector<ba_type_entry> table;
	for (size_t i = 0; i < ba_types<node>::count(); ++i) {
		TAU_TRY(tref t, ba_types<node>::type_tree(i));
		ba_type_entry e;
		e.id = i;
		if (t == untyped_type<node>()) {
			e.kind = ba_type_entry::recipe::reserved;
			e.name = "untyped";
		} else if (t == tau_type<node>()) {
			e.kind = ba_type_entry::recipe::reserved;
			e.name = "tau";
		} else if (t == nat_type<node>()) {
			e.kind = ba_type_entry::recipe::reserved;
			e.name = "nat";
		} else if (auto fp = pack_type_family_param<node>(t);
			fp && pack_type_tree<node>(fp->first, fp->second) == t)
		{
			e.kind = ba_type_entry::recipe::family;
			e.name = fp->first;
			e.param = fp->second;
		} else {
			TAU_TRY(std::string type_name, ba_types<node>::name(i));
			std::string nm = type_name;
			if (!nm.empty() && nm[0] == ':') nm.erase(0, 1);
			if (make_syntactic_type_tree<node>(nm.c_str()) != t) {
				return r.with_assert_check_error(
					code::unsupported_operation,
					"the Boolean-algebra type is not replayable by an "
					"emitted artifact",
					{{label::type_name, type_name}});
			}
			e.kind = ba_type_entry::recipe::syntactic;
			e.name = nm;
		}
		table.push_back(std::move(e));
	}
	return r.with_assert_check_value(std::move(table));
}

inline std::string cpp_string(const std::string& s) {
	return "\"" + idni::escapes::encode(s, idni::escapes::c_like) + "\"";
}

inline constexpr auto program_namespace = "::idni::tau_lang::program::";

// The constant that program::constant(@p family, @p param, @p text) builds;
// nullptr when the pack has no such type or its owner did not write @p text.
template <NodeType node>
tref read_codegen_constant(const std::string& family, int param,
	const std::string& text)
{
	tref type = param < 0 ? pack_type_tree<node>(family)
		: pack_type_tree<node>(family, static_cast<unsigned short>(param));
	if (!type) return nullptr;
	auto c = pack_codegen_constant<node>(type, text);
	if (!c) return nullptr;
	return build_bf_ba_constant<node>(*c, get_ba_type_id<node>(type));
}

// The trimmed constant @p cst as a C++ expression of type tref; nullopt when
// its owner writes no text for it. The program reads the text with the same
// function as the check here, so a text that says another constant is an
// error of the generator and never a wrong value of the program.
template <NodeType node>
result<std::optional<std::string>> build_constant_expr(tref cst) {
	using tau = tree<node>;
	result<std::optional<std::string>> r;
	const auto& t = tau::get(cst);
	TAU_TRY(std::optional<std::string> text,
		pack_codegen_constant_text<node>(t.get_ba_constant()));
	if (!text) return r.with_value(std::nullopt);
	TAU_TRY(tref type, t.get_ba_type_tree());
	auto family = pack_type_family_param<node>(type);
	if (!family) return r.with_value(std::nullopt);
	const int param = family->second ? *family->second : -1;
	// both as terms: the hook of bf writes the constants 0 and 1 as bf_f and bf_t
	tref read = read_codegen_constant<node>(family->first, param, *text);
	if (!read || read != tau::get(tau::bf, cst))
		return r.with_error(code::internal_error,
			"the text of a constant in a generated program does not "
			"read back as the constant", {{label::value, *text}});
	return r.with_value(std::string(program_namespace) + "constant("
		+ cpp_string(family->first) + ", " + std::to_string(param) + ", "
		+ cpp_string(*text) + ")");
}

// Write the calls into one buffer. A comparison lends each operand the
// other's type for bare 0 and 1. Casts and floating operations start afresh.
template <NodeType node>
result<void> write_atom_expr(std::string& out, tref root, size_t sibling_type) {
	using tau = tree<node>;
	result<void> r;
	const auto& t = tau::get(root);
	if (!t.has_child()) return r.with_error(code::unsupported_operation,
		"a table holds comparisons, and this is none",
		{{label::value, truncate_for_message(t.to_str())}});
	const auto& op = t[0];
	const auto nt = op.get_type();
	auto call = [&](std::string_view name) {
		out += program_namespace;
		out += "build_";
		out += name;
		out += '(';
	};
	auto operand = [&](tref x, size_t type = 0) {
		return write_atom_expr<node>(out, x, type);
	};
	size_t type = op.get_ba_type();
	if (t.is(tau::wff)) {
		switch (nt) {
		case tau::wff_t: call("true"); break;
		case tau::wff_f: call("false"); break;
		case tau::wff_parenthesis:
			return operand(op.first());
		case tau::wff_neg:
			call(op.get_type_name());
			TAU_TRY_VOID(operand(op.first()));
			break;
		case tau::wff_and:
		case tau::wff_or: {
			// Left fold, including a connective with more than two children.
			const auto n = op.children_size();
			for (size_t i = 1; i < n; ++i) call(op.get_type_name());
			TAU_TRY_VOID(operand(op.first()));
			for (size_t i = 1; i < n; ++i) {
				out += ", ";
				TAU_TRY_VOID(operand(op.child(i)));
				out += ')';
			}
			return r.with_value();
		}
		case tau::wff_imply:
		case tau::wff_rimply: {
			const bool reverse = nt == tau::wff_rimply;
			call("wff_or");
			call("wff_neg");
			TAU_TRY_VOID(operand(reverse ? op.second() : op.first()));
			out += "), ";
			TAU_TRY_VOID(operand(reverse ? op.first() : op.second()));
			break;
		}
		default:
			if (!is_atomic_fm<node>(root))
				return r.with_error(code::unsupported_operation,
					"a table cannot hold this comparison",
					{{label::value, truncate_for_message(t.to_str())}});
			call(op.get_type_name());
			TAU_TRY_VOID(operand(op.first(), op[1][0].get_ba_type()));
			out += ", ";
			TAU_TRY_VOID(operand(op.second(), op[0][0].get_ba_type()));
		}
	} else if (op.is_ba_constant()) {
		TAU_TRY(auto expr, build_constant_expr<node>(t.first()));
		if (expr) {
			out += *expr;
			return r.with_value();
		}
		// Only the carrier may use a truth bit for an unwritable constant.
		if (type != ba_types<node>::id(bool_carrier_type<node>())) {
			TAU_TRY(auto name, ba_types<node>::name(type));
			return r.with_error(code::unsupported_operation,
				"a table holds no constant of this type", {{label::type_name, name}});
		}
		const auto& c = op.get_ba_constant();
		TAU_TRY(auto one, node::ba::is_one(c));
		if (!one) {
			TAU_TRY(auto zero, node::ba::is_zero(c));
			if (!zero) return r.with_error(code::unsupported_operation,
				"a table cannot hold this constant",
				{{label::value, truncate_for_message(op.to_str())}});
		}
		call(one ? "bf_t_type" : "bf_f_type");
		out += std::to_string(type);
	} else if (nt == tau::bf_t || nt == tau::bf_f) {
		if (!type) type = sibling_type;
		if (!type) return r.with_error(code::missing_type_information,
			"the type of a 0 or 1 in a comparison is not known",
			{{label::value, truncate_for_message(op.to_str())}});
		call(op.get_type_name() + "_type");
		out += std::to_string(type);
	} else if (nt == tau::bf_neg || nt == tau::bf_and || nt == tau::bf_or
		|| nt == tau::bf_xor || is_non_boolean_term<node>(t.first()))
	{
		call(op.get_type_name());
		const bool fp = nt == tau::bf_float_op;
		const bool typed = fp || nt == tau::bf_cast;
		const size_t arity = fp ? op.children_size()
			: typed || nt == tau::bf_neg ? 1 : 2;
		if (fp) out += std::to_string(uint64_t{ op.value.data }) + "ull, { ";
		for (size_t i = 0; i < arity; ++i) {
			if (i) out += ", ";
			TAU_TRY_VOID(operand(op.child(i), typed ? 0 : sibling_type));
		}
		if (fp) out += " }";
		if (typed) out += ", " + std::to_string(type);
	} else {
		tref v = t.first();
		if (!is_io_var<node>(v) || get_free_vars<node>(root).size() != 1)
			return r.with_error(code::unsupported_operation,
				"a table cannot hold this term",
				{{label::value, truncate_for_message(op.to_str())}});
		const auto dir = io_var_direction<node>(io_var_node<node>(v));
		const bool fixed = is_io_initial<node>(v), shifted = is_io_shift<node>(v);
		call(std::string(dir == 1 ? "in_var" : "out_var")
			+ (fixed ? "_at_n" : shifted ? "_at_t_minus" : "_at_t"));
		out += cpp_string(get_var_name<node>(v)) + ", ";
		if (fixed) out += std::to_string(get_io_time_point<node>(v)) + ", ";
		else if (shifted) out += std::to_string(get_io_shift<node>(v)) + ", ";
		out += std::to_string(type);
	}
	out += ')';
	return r.with_value();
}

template <NodeType node>
result<std::string> build_atom_ground_expr(tref root, size_t sibling_type = 0) {
	result<std::string> r;
	std::string expr;
	TAU_TRY_VOID(write_atom_expr<node>(expr, root, sibling_type));
	return r.with_value(std::move(expr));
}

// Returns {lookback, highest_initial_pos}: max relative shift among the
// non-positional atoms' io_vars, highest constant position among the rest.
template <NodeType node>
std::pair<int, int> compute_auto_continue_bounds(
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	int lookback = 0, highest_initial_pos = 0;
	for (auto& [atom_ref, prop] : atoms) {
		if (atom_is_positional<node>(atom_ref)) {
			highest_initial_pos = std::max(highest_initial_pos,
				(int)atom_max_position<node>(atom_ref));
		} else {
			lookback = std::max(lookback, (int)get_max_shift<node>(
				tau::get(atom_ref).select_top(is_child<node, tau::io_var>)));
		}
	}
	return {lookback, highest_initial_pos};
}

// The signed data literals of a cube, in cube order.
struct output_literal {
	const std::string& prop;
	const table_prop& field;
	bool positive;
};

struct table_layout {
	const hoa_automaton& aut;
	std::map<std::string, table_prop> props;
	std::vector<std::pair<size_t, bool>> slots;
	std::vector<std::pair<std::string, tref>> inputs, witnesses;
	std::vector<std::string> flags, templates;

	explicit table_layout(const hoa_automaton& a) : aut(a) {
		for (size_t i = 0; i < a.aps.size(); ++i)
			props[a.aps[i]].index = i + 1;
	}

	void slot(const std::string& name, bool negate = false) {
		slots.emplace_back(props[name].index, negate);
	}

	// Index a cube once. In guard order a missing literal stays free and
	// the sign of a flag testing zero is reversed. Each consumer supplies
	// only what it does with the signed output atoms.
	template <typename Edge, typename Values>
	result<void> build_edges(std::vector<std::vector<Edge>>& rows, Values values) {
		result<void> r;
		rows.resize(aut.num_states);
		std::vector<const table_prop*> by_ap;
		for (const auto& p : aut.aps) by_ap.push_back(&props.at(p));
		std::vector<std::int8_t> bits(by_ap.size() + 1);
		std::vector<output_literal> outputs;
		for (size_t s = 0; s < rows.size() && s < aut.edges.size(); ++s)
			for (const auto& e : aut.edges[s]) {
				TAU_TRY(auto cubes, edge_cubes(e.guard_label));
				for (const auto& cube : cubes) {
					outputs.clear();
					for (auto [i, pos] : cube) {
						if (i >= by_ap.size()) continue;
						bits[i + 1] = pos ? 1 : -1;
						if (by_ap[i]->kind != field_kind::flag)
							outputs.push_back({aut.aps[i], *by_ap[i], pos});
					}
					auto& edge = rows[s].emplace_back();
					edge.dst = e.dst;
					edge.guard.reserve(slots.size());
					for (auto [index, flip] : slots)
						edge.guard.push_back(static_cast<std::int8_t>(
							flip ? -bits[index] : bits[index]));
					TAU_TRY_VOID(values(s, edge, outputs));
					for (auto lit : cube)
						if (lit.ap < by_ap.size()) bits[lit.ap + 1] = 0;
				}
			}
		return r.with_value();
	}
};

// How many of `d.outputs`' leading entries are flag fields (by construction
// flag fields always come first — see build_program_desc/build_program_desc_prop).
inline size_t num_flag_outputs(const program_desc& d) {
	size_t n = 0;
	for (auto& f : d.outputs) { if (f.kind != field_kind::flag) break; ++n; }
	return n;
}

} // namespace codegen_detail

/** @internal @copydoc build_program_desc_prop @endinternal */
inline result<program_desc> build_program_desc_prop(
    const hoa_automaton& aut,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& output_props,
    const std::string& class_name,
    bool revisable)
{
	using namespace codegen_detail;

	result<program_desc> r;
	program_desc d;
	d.class_name = class_name;
	d.num_states = aut.num_states;
	d.initial_state = aut.initial_state;
	d.revisable = revisable;
	table_layout table(aut);
	std::set<std::string> named;
	auto add = [&](auto& fields, const std::string& p) {
		fields.push_back({p, sanitize(p)});
		named.insert(p);
		table.slot(p);
	};
	for (const auto& p : input_props) add(d.inputs, p);
	for (const auto& p : output_props) add(d.outputs, p);
	// The caller's lists may leave an AP unnamed. It is an extra output.
	for (const auto& p : aut.aps)
		if (!named.contains(p)) add(d.outputs, p);
	TAU_TRY_VOID(table.build_edges(d.edges, [](size_t, auto&, const auto&) {
		result<void> done;
		return done.with_value();
	}));
	return r.with_value(std::move(d));
}

namespace codegen_detail {

// Borrow the supplied machine when it plays as is. Only a refinement
// needs a new owner, the view of the data game's strategy.
template <NodeType node>
result<std::shared_ptr<ltl_aba_solution<node>>> table_refinement(
	const ltl_aba_solution<node>& sol, std::pair<int, int>& bounds)
{
	using tau = tree<node>;
	result<std::shared_ptr<ltl_aba_solution<node>>> r;
	if (sol.data_game) return r.with_value(nullptr);
	bounds = compute_auto_continue_bounds<node>(sol.atoms);
	// A table grounds every atom at the deepest lookback until the play
	// reaches it, so a part of the spec starting earlier (a step guard
	// below that lookback) goes unplayed on the steps between.
	const int_t lookback = bounds.first;
	const bool staggered = std::ranges::any_of(sol.step_guard_ks,
		[&](int_t k) { return k < lookback; });
	std::optional<tref> unforced;
	if (!staggered) {
		TAU_TRY(auto first, first_unforced_claim<node>(sol));
		unforced = first;
		if (!unforced) return r.with_value(nullptr);
	}
	std::string reason;
	if (sol.game_skeleton.empty())
		reason = "the solution carries no game skeleton to refine it by";
	else {
		std::shared_ptr<data_game_strategy<node>> strategy;
		std::string unbuilt;
		// a program plays codes only: no formula regions follow
		TAU_TRY(auto verdict, solve_data_game<node>(sol.game_skeleton,
			sol.atoms, sol.input_props, sol.output_props, false,
			&strategy, &unbuilt, true));
		if (strategy && strategy->view)
			return r.with_value(strategy->view);
		reason = verdict == data_game_verdict::undecided
			? "the data game does not decide the skeleton"
			: verdict == data_game_verdict::unrealizable
			? "the data game finds the skeleton unrealizable"
			: !strategy && !unbuilt.empty()
			? "the data game's strategy could not be built (" + unbuilt
				+ ")"
			: "the data game's strategy has no Mealy view: the node "
				"table of its codes ran out";
	}
	if (staggered) return r.with_error(code::unsupported_operation,
		"the parts of the spec start at different steps, which a table of "
		"the abstraction's strategy follows only from the latest one on, "
		"and " + reason);
	const std::string claim = truncate_for_message(
		tau::get(*unforced).to_str());
	return r.with_error(code::unsupported_operation,
		"the abstraction's strategy makes a claim the outputs of a step "
		"cannot always meet, whatever the inputs and the earlier values, "
		"so a table of it can break the spec or stop, and " + reason,
		{ { label::value, claim } });
}

template <NodeType node>
trefs table_atoms(const ltl_aba_solution<node>& sol) {
	trefs atoms;
	atoms.reserve(sol.atoms.size());
	for (const auto& [atom, prop] : sol.atoms) atoms.push_back(atom);
	return atoms;
}

template <NodeType node>
struct table_source {
	// The provider as well as the atoms must be built under this carrier.
	bool_carrier_scope<node> carrier;
	std::shared_ptr<ltl_aba_solution<node>> refined;
	std::pair<int, int> bounds;

	explicit table_source(const ltl_aba_solution<node>& given)
		: carrier(table_atoms(given)) {}

	result<void> select(const ltl_aba_solution<node>& given) {
		result<void> r;
		TAU_TRY(refined, table_refinement(given, bounds));
		const auto& sol = refined ? *refined : given;
		if (sol.data_game || refined) {
			bounds = compute_auto_continue_bounds<node>(sol.atoms);
			if (sol.data_game)
				bounds.first = std::max(bounds.first, (int)sol.lookback);
		}
		// Positional atoms now read the step counter.
		if (sol.counter_highest_initial_pos >= 0)
			bounds.second = (int)sol.counter_highest_initial_pos;
		return r.with_value();
	}
};

// A data-game step solves its outputs jointly in the presence of a
// choice. Even a fixed output can then affect the solver's other choices.
template <NodeType node>
result<void> program_fields(const ltl_aba_solution<node>& sol,
	table_layout& table, program_desc& d)
{
	result<void> r;
	auto& props = table.props;
	if (sol.data_game && !std::ranges::all_of(sol.atoms, [&](const auto& a) {
		const auto& p = props.at(a.second);
		return p.input || atom_fixes_output<node>(a.first, p.kind); }))
	{
		for (const auto& [atom, name] : sol.atoms) {
			auto& p = props.at(name);
			if (p.input || p.kind == field_kind::witness_template) continue;
			for (tref v : get_free_vars<node>(atom))
				if (get_io_var_shift<node>(v) == 0) {
					p.kind = field_kind::witness_template;
					p.template_vars.push_back(get_var_name<node>(v));
					break;
				}
		}
	}

	// Preserve the order of the atoms and their diagnostics: data first,
	// then remaining guards and formulas solved at the step.
	for (bool data : { true, false })
		for (const auto& [atom, name] : sol.atoms) {
			auto& p = props.at(name);
			if (p.data != data || p.written || (!data && !p.input
				&& p.kind != field_kind::witness_template)) continue;
			TAU_TRY(auto expr, build_atom_ground_expr<node>(atom));
			d.atoms.push_back({name, std::move(expr)});
			p.written = true;
		}

	// A stream with even one template is solved with all its atoms.
	// Within each kind the first occurrence fixes the field order.
	std::set<std::string> solved, baked;
	for (const auto& name : sol.output_props)
		for (const auto& v : props[name].template_vars)
			if (solved.insert(v).second) table.templates.push_back(v);
	for (const auto& name : sol.output_props) {
		auto& p = props.at(name);
		if (p.kind != field_kind::witness) continue;
		if (solved.contains(p.name)) p.kind = field_kind::witness_template;
		else if (baked.insert(p.name).second)
			table.witnesses.emplace_back(p.name, p.var);
	}
	if (d.revisable && (!baked.empty() || !solved.empty()))
		return r.with_error(code::unsupported_operation,
			"PWR revision with data-atom outputs is not supported");
	return r.with_value();
}

// Guards match the visible inputs and the step thresholds, in that
// order. Every subsequent slot gives one flag output its value.
template <NodeType node>
result<void> prepare_table(const ltl_aba_solution<node>& sol,
	table_layout& table, program_desc* program = nullptr)
{
	result<void> r;
	auto& props = table.props;
	for (const auto& name : sol.input_props) props[name].input = true;
	for (const auto& [atom, name] : sol.atoms) {
		auto& p = props[name];
		p.atom = atom;
		p.counter = sol.counter_relativized_props.contains(name);
		if (program || !p.input) classify_atom_field<node>(p, program);
	}
	for (const auto& name : sol.input_props) {
		if (name.starts_with(hidden_tester_prefix)) continue;
		table.slot(name);
		if (program) program->inputs.push_back({name, sanitize(name)});
		else table.inputs.emplace_back(name, props.at(name).atom);
	}
	for (int_t k : sol.step_guard_ks) table.slot(step_guard_prop(k));

	if (program) {
		TAU_TRY_VOID(program_fields(sol, table, *program));
	}
	// The class can expose an extra propositional output with no atom.
	// A provider needs a stream key and solves all non-flag values itself.
	for (const auto& name : sol.output_props) {
		auto& p = props[name];
		if (program) {
			if (is_internal_ltl_output_prop(name)) continue;
		} else {
			if (!p.atom) continue;
			if (!p.data && !p.var && is_aba_comparison<node>(p.atom))
				return r.with_error(code::unsupported_operation,
					"a carrier-typed output atom over several variables "
					"has no flag slot to play it by",
					{{label::value, truncate_for_message(
						tree<node>::get(p.atom).to_str())}});
			if (p.data || !p.negated) p.kind = field_kind::witness_template;
		}
		if (p.kind != field_kind::flag) continue;
		table.slot(name, p.negated.value_or(false)
			&& (!program || get_free_vars<node>(p.atom).size() == 1));
		table.flags.push_back(p.name);
		if (program) program->outputs.push_back({name, sanitize(name)});
	}
	if (program) {
		for (const auto& [name, var] : table.witnesses)
			program->outputs.push_back({name, sanitize(name), field_kind::witness});
		for (const auto& name : table.templates)
			program->outputs.push_back({name, sanitize(name), field_kind::witness_template});
	}
	return r.with_value();
}

// Conjoin the signed literals for each baked value. The first literal
// supplies the variable at this edge's position, which can differ from
// the first position of the same stream elsewhere in the machine.
template <NodeType node>
result<void> edge_values(edge_desc& edge, const std::vector<output_literal>& lits,
	const table_layout& table)
{
	using tau = tree<node>;
	result<void> r;
	std::map<std::string, std::pair<tref, tref>> claims;
	for (const auto& [name, p, positive] : lits) {
		if (p.kind == field_kind::witness_template) {
			edge.witness_template_props.push_back(name);
			edge.witness_template_negated.push_back(!positive);
			edge.witness_template_is_counter.push_back(p.counter);
		} else {
			auto& [var, claim] = claims[p.name];
			if (!var) var = p.var;
			tref atom = positive ? p.atom : tau::build_wff_neg(p.atom);
			claim = claim ? tau::build_wff_and(claim, atom) : atom;
		}
	}
	auto give = [&](const std::string& name, tref var, tref claim) {
		const size_t type = tau::get(var).get_ba_type();
		// A free output gets zero if possible, otherwise any value.
		tref zero = claim ? nullptr : tau::get(tau::wff, tau::get(
			tau::bf_eq, tau::get(tau::bf, var), tau::_0(type)));
		auto w = pack_codegen_witness<node>(type, var, claim ? claim : zero);
		if (!claim && !w) w = pack_codegen_witness<node>(type, var, tau::_T());
		if (w) {
			auto expr = r.merge_take(build_constant_expr<node>(*w));
			if (!expr) return false;
			if (*expr) {
				edge.witness_ctors.emplace_back(name, std::move(**expr));
				return true;
			}
		}
		r.error(code::unsupported_operation, claim
			? "a table holds no value of the type of this output for one of its moves"
			: "a table holds no value of the type of this output for a move that leaves it free",
			{{label::name, name}});
		return false;
	};
	for (const auto& [name, c] : claims)
		if (!give(name, c.first, c.second)) return r;
	for (const auto& [name, var] : table.witnesses)
		if (!claims.contains(name) && !give(name, var, nullptr)) return r;
	return r.with_value();
}

} // namespace codegen_detail

/** @internal @copydoc playable_table_solution @endinternal */
template <NodeType node>
result<ltl_aba_solution<node>> playable_table_solution(
	const ltl_aba_solution<node>& sol)
{
	result<ltl_aba_solution<node>> r;
	std::pair<int, int> bounds;
	TAU_TRY(auto view, codegen_detail::table_refinement(sol, bounds));
	return r.with_value(view ? *view : sol);
}

/** @internal @copydoc build_program_desc @endinternal */
template <NodeType node>
result<program_desc> build_program_desc(
    const ltl_aba_solution<node>& given,
    const std::string& class_name,
    bool revisable,
    const io_context<node>* stream_ctx)
{
	using tau = tree<node>;
	using namespace codegen_detail;
	result<program_desc> r;
	table_source<node> source(given);

	// Refuse an untyped variable before any attempt at refinement.
	for (auto& [atom_ref, prop] : given.atoms)
		for (tref v : get_free_vars<node>(atom_ref))
			if (tau::get(v).get_ba_type() == 0) {
				return r.with_error(code::missing_type_information,
					"the variable carries no BA type; the formula did not "
					"go through type inference before reaching "
					"build_program_desc",
					{{label::name, get_var_name<node>(v)}});
			}
	TAU_TRY_VOID(source.select(given));
	const auto& sol = source.refined ? *source.refined : given;

	program_desc d;
	d.class_name = class_name;
	d.revisable = revisable;
	d.num_states = sol.aut.num_states;
	d.initial_state = sol.aut.initial_state;
	d.bool_carrier = get_ba_type_id<node>(bool_carrier_type<node>());
	std::tie(d.lookback, d.highest_initial_pos) = source.bounds;
	d.data_game = sol.data_game;
	d.step_guard_ks = sol.step_guard_ks;
	table_layout table(sol.aut);
	TAU_TRY_VOID(prepare_table(sol, table, &d));
	d.flag_output_vars = std::move(table.flags);
	for (tref h : sol.history) {
		TAU_TRY(auto ge, build_atom_ground_expr<node>(h));
		d.history.push_back(std::move(ge));
	}

	// Real io streams, from the atoms' own variables; the counter's
	// o__ltl_ctr streams are internal bookkeeping.
	{
		// Name -> stream_id from the spec's own io_context (0 == console,
		// else a dict() id resolving to the bound filename), mirroring how
		// the interpreter itself resolves a stream's binding
		// (interpreter.tmpl.h's rebuild_inputs/rebuild_outputs).
		std::map<std::string, size_t> stream_id_of_name;
		if (stream_ctx) {
			for (auto& [hv, sid] : stream_ctx->inputs)
				stream_id_of_name[get_var_name<node>(hv->get())] = sid;
			for (auto& [hv, sid] : stream_ctx->outputs)
				stream_id_of_name[get_var_name<node>(hv->get())] = sid;
		}
		std::set<std::string> seen_streams;
		for (auto& [atom_ref, prop] : sol.atoms)
			for (tref v : get_free_vars<node>(atom_ref)) {
				const std::string& nm = get_var_name<node>(v);
				if (has_suffix_after(nm, "o__ltl_ctr")) continue;
				if (!seen_streams.insert(nm).second) continue;
				tref io_node = io_var_node<node>(v);
				auto& list = io_var_direction<node>(io_node) == 1
					? d.input_streams : d.output_streams;
				stream_desc sd;
				sd.name = nm;
				sd.ba_type = tau::get(v).get_ba_type();
				if (auto it = stream_id_of_name.find(nm);
					it != stream_id_of_name.end() && it->second != 0) {
					sd.bind = stream_desc::binding::file;
					sd.filename = dict(it->second);
				}
				list.push_back(std::move(sd));
			}
		// Before the registry snapshot below: the type of a member no atom
		// reads gets its id here.
		if (stream_ctx) for (const auto& [root_sid, layout]
			: stream_ctx->adt_streams)
		{
			adt_stream_desc ad;
			ad.root = dict(root_sid);
			ad.type = dict(layout.type_sid);
			ad.is_input = layout.is_input;
			if (layout.stream_id != 0) ad.filename = dict(layout.stream_id);
			for (const auto& c : layout.components) {
				adt_stream_desc::member m;
				for (size_t sid : c.path) m.path.push_back(dict(sid));
				m.name = get_var_name<node>(c.io_var->get());
				m.ba_type = get_ba_type_id<node>(c.base_type);
				ad.members.push_back(std::move(m));
			}
			d.adt_streams.push_back(std::move(ad));
		}
	}
	TAU_TRY(d.ba_type_table, snapshot_ba_type_registry<node>());
	TAU_TRY_VOID(table.build_edges(d.edges,
		[&](size_t, edge_desc& edge, const auto& lits) {
			return edge_values<node>(edge, lits, table);
		}));
	// A run solves the atoms of an edge in the order its label names them,
	// and a solver can choose otherwise for another order; a cube is sorted.
	if (sol.data_game) for (size_t s = 0;
		s < d.edges.size() && s < sol.aut.edges.size(); ++s)
	{
		const auto& labels = sol.aut.edges[s];
		// the label of a Mealy view's edge is one conjunction
		if (labels.size() != d.edges[s].size()) return r.with_error(
			code::internal_error, "an edge of the data game's Mealy view "
			"is no single conjunction");
		for (size_t k = 0; k < labels.size(); ++k) {
			auto& props = d.edges[s][k].witness_template_props;
			if (props.size() < 2) continue;
			auto read = hoa_label::read(labels[k].guard_label);
			auto products = read
				? hoa_label::sum_of_products(*read) : std::nullopt;
			if (!products || products->size() != 1) return r.with_error(
				code::internal_error, "the label of an edge of the data "
				"game's Mealy view is no conjunction",
				{{label::value, labels[k].guard_label}});
			std::map<std::string, size_t> place;
			for (const auto& l : products->front())
				if (l.k == hoa_label::kind::ap && l.ap < sol.aut.aps.size())
					place.emplace(sol.aut.aps[l.ap], place.size());
			// every output atom of such a label is positive and none is
			// relative to the step counter: the other two lists stay
			std::ranges::stable_sort(props, {}, [&](const std::string& p) {
				auto it = place.find(p);
				return it == place.end() ? place.size() : it->second;
			});
		}
	}
	// A witness of a stream solved jointly is needed only on edges
	// that actually name it.
	for (const auto& es : d.edges)
		for (const auto& ed : es)
			for (const auto& name : ed.witness_template_props) {
				auto& p = table.props.at(name);
				if (p.written) continue;
				TAU_TRY(auto expr, build_atom_ground_expr<node>(p.atom));
				d.atoms.push_back({name, std::move(expr)});
				p.written = true;
			}
	d.needs_tau_link = !table.witnesses.empty() || !d.atoms.empty();
	return r.with_value(std::move(d));
}

// Emit program_desc::atoms as a lookup table of (prop, lazily-built tref) entries, for a future runtime consumer (not read by step() itself).
inline void emit_atoms_appendix(const program_desc& d, std::ostream& out) {
	out << "\tstruct atom_entry { const char* prop; tref (*value)(); };\n";
	out << "\tstatic const atom_entry* atoms() noexcept {\n";
	out << "\t\tstatic const atom_entry table[] = {\n";
	for (auto& a : d.atoms) {
		out << "\t\t\t{\"" << a.prop << "\", []() -> tref {\n";
		out << "\t\t\t\tstatic const tref v = " << a.ground_expr << ";\n";
		out << "\t\t\t\treturn v;\n";
		out << "\t\t\t}},\n";
	}
	out << "\t\t\t{nullptr, nullptr}\n";
	out << "\t\t};\n\t\treturn table;\n\t}\n\n";
	out << "\tstatic constexpr std::size_t atoms_count() noexcept {\n";
	out << "\t\treturn " << d.atoms.size() << ";\n\t}\n\n";
}

/** @internal @copydoc emit_program @endinternal */
inline result<bool> emit_program(const program_desc& d, std::ostream& out)
{
	using namespace codegen_detail;
	result<bool> r;

	const size_t nflag = num_flag_outputs(d);
	const bool has_witness = nflag != d.outputs.size();
	// Guard layout is [inputs][step guards][flag outputs] (edge_desc's own
	// doc comment) -- nstepg is every offset below's addend between the two.
	const size_t nstepg = d.step_guard_ks.size();

	// The standalone step() reads its atoms from step `lookback` on, with
	// no values before step 0; a Mealy view reading earlier steps from
	// step 0 on needs the values its history gives them.
	if (d.data_game && (d.lookback > 0 || !d.history.empty()))
		return r.with_assert_check_error(code::unsupported_operation,
			"the strategy is a Mealy view of the data game, played from "
			"step 0 on over values before step 0, which the standalone "
			"emitted step() does not carry; drive the program through "
			"the interpreter's table step provider");
	// A witness-template output's value is solved at runtime from the atom
	// templates; this standalone step() has no solver, so such programs run
	// through the interpreter's table_step_provider instead.
	for (auto& f : d.outputs)
		if (f.kind == field_kind::witness_template) {
			return r.with_assert_check_error(code::unsupported_operation,
				"the output needs runtime witness solving, which the "
				"standalone emitted step() does not support; drive the "
				"program through the interpreter's table step provider",
				{{label::name, f.prop}});
		}
	// An edge names a witness by the prop of its output, whose cpp_name is
	// the member the witness sets.
	std::map<std::string, std::string> witness_member;
	for (auto& f : d.outputs)
		if (f.kind == field_kind::witness) witness_member[f.prop] = f.cpp_name;
	for (auto& edges : d.edges)
		for (auto& e : edges)
			for (auto& w : e.witness_ctors)
				if (!witness_member.contains(w.first))
					return r.with_assert_check_error(
						code::invalid_argument,
						"an edge gives a witness to no witness output",
						{{label::name, w.first}});

	// The names become members of the emitted `inputs` and `outputs` structs
	// as sanitize left them, so a keyword, a repeated name (two props that
	// sanitize alike, e.g. a-b and a_b) or the `ok` member that `outputs`
	// always ends with would give a header that does not compile, or merge
	// two fields; refuse the program, naming the prop, instead.
	auto check_member_names = [&](const std::vector<field_desc>& fields,
	    bool is_output) -> std::optional<std::string> {
		std::set<std::string> seen;
		if (is_output) seen.insert("ok");
		for (auto& f : fields) {
			if (is_cpp_reserved_word(f.cpp_name)
			    || (f.kind != field_kind::flag && f.cpp_name == "tref")
			    || !seen.insert(f.cpp_name).second)
				return f.prop;
		}
		return std::nullopt;
	};
	for (bool is_output : {false, true})
		if (auto bad = check_member_names(
		        is_output ? d.outputs : d.inputs, is_output))
			return r.with_assert_check_error(code::invalid_argument,
				"a field name is a C++ keyword or another field's "
				"name, or is `ok`, which the outputs struct reserves",
				{{label::name, *bad}});

	out << "// Auto-generated by tau-lang's C++ program emitter.\n";
	out << "// Do not edit by hand — regenerate from the source .tau spec.\n\n";
	out << "#pragma once\n";
	out << "#include <cstdint>\n";
	if (!d.needs_tau_link || !d.atoms.empty()) out << "#include <cstddef>\n";
	if (!d.needs_tau_link) out << "#include <vector>\n";
	if (!has_witness) out << "#include <utility>\n#include <string>\n";
	if (d.needs_tau_link) {
		// tref and the builders of the terms baked into step()
		out << "#include \"program_main.h\"\n";
		out << "using tref = ::idni::tref;\n";
	}
	out << "\n";

	// The strategy shape (codegen::edge/strategy/strategy_step) is only
	// needed for the flag-only (table-driven-capable) step(); a
	// witness-bearing program never builds a strategy at all (see below).
	if (!has_witness) {
		if (d.needs_tau_link) {
			out << "#include \"codegen_strategy.h\"\n";
			out << "namespace tau_codegen_detail = ::idni::tau_lang::codegen;\n\n";
		} else {
			// Inlined so the artifact has no path dependency on this tree
			// at compile time -- see codegen_strategy.h, whose shape this
			// mirrors exactly.
			out << "namespace tau_codegen_detail {\n";
			out << "struct edge { std::vector<std::int8_t> guard; size_t dst = 0; };\n";
			out << "struct strategy {\n";
			out << "\tsize_t num_states = 0;\n";
			out << "\tsize_t initial_state = 0;\n";
			out << "\tsize_t num_inputs = 0;\n";
			out << "\tstd::vector<std::vector<edge>> edges;\n";
			out << "\tstd::vector<std::string> aps;\n";
			out << "};\n";
			out << "inline const edge* strategy_step(\n";
			out << "    const strategy& s, size_t src, const bool* ap) {\n";
			out << "\tif (src >= s.edges.size())\n";
			out << "\t\treturn nullptr;\n";
			out << "\tfor (const auto& e : s.edges[src]) {\n";
			out << "\t\tbool match = true;\n";
			out << "\t\tconst size_t n = s.num_inputs < e.guard.size()\n";
			out << "\t\t            ? s.num_inputs : e.guard.size();\n";
			out << "\t\tfor (size_t i = 0; i < n; ++i) {\n";
			out << "\t\t\tif (e.guard[i] == 1 && !ap[i]) { match = false; break; }\n";
			out << "\t\t\tif (e.guard[i] == -1 && ap[i]) { match = false; break; }\n";
			out << "\t\t}\n";
			out << "\t\tif (match) return &e;\n";
			out << "\t}\n";
			out << "\treturn nullptr;\n";
			out << "}\n";
			out << "} // namespace tau_codegen_detail\n\n";
		}
	}

	out << "class " << d.class_name << " {\n";
	out << "public:\n";

	out << "\tstruct inputs {\n";
	for (auto& f : d.inputs)
		out << "\t\tbool " << f.cpp_name << " = false;\n";
	out << "\t};\n\n";

	out << "\tstruct outputs {\n";
	for (auto& f : d.outputs) {
		if (f.kind == field_kind::flag)
			out << "\t\tbool " << f.cpp_name << " = false;\n";
		else
			out << "\t\ttref " << f.cpp_name << " = nullptr;"
			       "  // witness computed at synthesis time\n";
	}
	out << "\t\tbool ok = true;  // false: no edge matched (synthesis invariant violated)\n";
	out << "\t};\n\n";

	// Driver loops read these to decide whether to keep stepping.
	out << "\tstatic constexpr int lookback = " << d.lookback << ";\n";
	out << "\tstatic constexpr int highest_initial_pos = "
	    << d.highest_initial_pos << ";\n\n";

	if (!d.atoms.empty()) emit_atoms_appendix(d, out);

	if (!has_witness) {
		// ── Flag-only: one generic table-driven step(), shared by the
		// propositional and PWR-capable shapes (revisable only changes
		// whether revise()/revision_count()/strategy() are exposed).
		out << "\t" << d.class_name << "() { load_initial_strategy(); }\n\n";
		out << "\tsize_t state() const noexcept { return state_; }\n\n";

		// Order (inputs, then step guards, then flag outputs) must match
		// codegen_strategy.h's edge::guard -- revise() checks a strategy's
		// aps against it.
		out << "\tstatic const std::vector<std::string>& program_aps() noexcept {\n";
		out << "\t\tstatic const std::vector<std::string> v = {\n";
		for (auto& f : d.inputs)
			out << "\t\t\t\"" << f.prop << "\",\n";
		for (int_t k : d.step_guard_ks)
			out << "\t\t\t\"__step_ge" << k << "\",\n";
		for (size_t k = 0; k < nflag; ++k)
			out << "\t\t\t\"" << d.outputs[k].prop << "\",\n";
		out << "\t\t};\n";
		out << "\t\treturn v;\n";
		out << "\t}\n\n";

		const size_t nmatched = d.inputs.size() + nstepg;
		out << "\toutputs step(const inputs& in) noexcept {\n";
		out << "\t\toutputs o;\n";
		if (d.inputs.empty()) out << "\t\t(void)in;\n";
		if (nmatched) {
			out << "\t\tbool ap[" << nmatched << "] = {};\n";
			for (size_t k = 0; k < d.inputs.size(); ++k)
				out << "\t\tap[" << k << "] = in." << d.inputs[k].cpp_name << ";\n";
			// Each __step_ge<k> slot is a deterministic function of the
			// artifact's own step count, never a caller choice -- computed
			// here rather than read off `in`, then matched like an input.
			for (size_t k = 0; k < nstepg; ++k)
				out << "\t\tap[" << d.inputs.size() + k << "] = step_ >= "
				    << d.step_guard_ks[k] << ";\n";
		}
		out << "\t\tconst auto* e = tau_codegen_detail::strategy_step(\n";
		out << "\t\t    strat_, state_, " << (nmatched ? "ap" : "nullptr") << ");\n";
		out << "\t\tif (!e) { o.ok = false; return o; }\n";
		for (size_t k = 0; k < nflag; ++k) {
			out << "\t\tif (e->guard[" << d.inputs.size() + nstepg + k << "] == 1) o."
			    << d.outputs[k].cpp_name << " = true;\n";
			out << "\t\telse if (e->guard[" << d.inputs.size() + nstepg + k << "] == -1) o."
			    << d.outputs[k].cpp_name << " = false;\n";
		}
		out << "\t\tstate_ = e->dst;\n";
		if (nstepg) out << "\t\t++step_;\n";
		out << "\t\treturn o;\n";
		out << "\t}\n\n";

		if (d.revisable) {
			out << "\t// Swap the strategy at runtime (PWR). A malformed strategy\n";
			out << "\t// is refused: revise() returns false and leaves the\n";
			out << "\t// running strategy and state as they were. On success the\n";
			out << "\t// state machine restarts at the new initial state, as a\n";
			out << "\t// revised spec restarts the unbound continuation from the\n";
			out << "\t// current time point in the interpreter.\n";
			// Public alias for the strategy type revise()/strategy() trade in,
			// so callers do not need to spell tau_codegen_detail::strategy.
			out << "\tusing strategy_type = tau_codegen_detail::strategy;\n";
			out << "\tbool revise(tau_codegen_detail::strategy new_strat) noexcept {\n";
			out << "\t\tbool valid = new_strat.num_states > 0\n";
			out << "\t\t\t&& new_strat.initial_state < new_strat.num_states\n";
			out << "\t\t\t&& new_strat.num_inputs == " << d.inputs.size() + nstepg << "\n";
			out << "\t\t\t&& new_strat.edges.size() == new_strat.num_states\n";
			out << "\t\t\t// Empty aps means \"unset\"; only a non-empty, mismatching\n";
			out << "\t\t\t// list is refused.\n";
			out << "\t\t\t&& (new_strat.aps.empty() || new_strat.aps == program_aps());\n";
			out << "\t\tif (valid)\n";
			out << "\t\t\tfor (const auto& sv : new_strat.edges)\n";
			out << "\t\t\t\tfor (const auto& e : sv)\n";
			out << "\t\t\t\t\tvalid = valid\n";
			out << "\t\t\t\t\t\t&& e.guard.size() == "
			    << d.inputs.size() + nstepg + nflag << "\n";
			out << "\t\t\t\t\t\t&& e.dst < new_strat.num_states;\n";
			out << "\t\tif (!valid) return false;\n";
			out << "\t\tstrat_ = std::move(new_strat);\n";
			out << "\t\tstate_ = strat_.initial_state;\n";
			out << "\t\t++revision_count_;\n";
			out << "\t\treturn true;\n";
			out << "\t}\n\n";
			out << "\tint revision_count() const noexcept { return revision_count_; }\n";
			out << "\tconst tau_codegen_detail::strategy& strategy() const noexcept {\n";
			out << "\t\treturn strat_;\n\t}\n\n";
		}

		out << "\nprivate:\n";
		out << "\tsize_t state_ = " << d.initial_state << ";\n";
		if (nstepg) out << "\tstd::size_t step_ = 0;\n";
		if (d.revisable) out << "\tint revision_count_ = 0;\n";
		out << "\ttau_codegen_detail::strategy strat_;\n\n";
		out << "\tvoid load_initial_strategy() {\n";
		out << "\t\tstrat_.num_states = " << d.num_states << ";\n";
		out << "\t\tstrat_.initial_state = " << d.initial_state << ";\n";
		out << "\t\tstrat_.num_inputs = " << d.inputs.size() + nstepg << ";\n";
		out << "\t\tstrat_.aps = program_aps();\n";
		out << "\t\tstrat_.edges.resize(" << d.num_states << ");\n";
		for (size_t s = 0; s < d.num_states; ++s) {
			const auto& edges = s < d.edges.size()
			                   ? d.edges[s]
			                   : std::vector<edge_desc>{};
			for (auto& e : edges) {
				out << "\t\tstrat_.edges[" << s << "].push_back({{";
				for (size_t k = 0; k < e.guard.size(); ++k) {
					if (k) out << ",";
					out << (int)e.guard[k];
				}
				out << "}, " << e.dst << "});\n";
			}
		}
		out << "\t\tstate_ = strat_.initial_state;\n";
		out << "\t}\n";
	} else {
		// ── Witness-bearing: a per-edge unrolled step() (revise()/
		// table-driven is refused for this shape at build_program_desc()).
		out << "\t" << d.class_name << "() = default;\n\n";
		out << "\tsize_t state() const noexcept { return state_; }\n\n";

		out << "\toutputs step(const inputs& in) noexcept {\n";
		out << "\t\toutputs o;\n";
		if (d.inputs.empty()) out << "\t\t(void)in;\n";
		out << "\n\t\tswitch (state_) {\n";
		for (size_t s = 0; s < d.num_states; ++s) {
			out << "\t\tcase " << s << ": {\n";
			const auto& edges = s < d.edges.size()
			                   ? d.edges[s]
			                   : std::vector<edge_desc>{};
			bool first = true;
			size_t edge_idx = 0;
			for (auto& e : edges) {
				std::ostringstream ig;
				bool any = false;
				for (size_t k = 0; k < d.inputs.size(); ++k) {
					if (e.guard[k] == 0) continue;
					if (any) ig << " && ";
					if (e.guard[k] == -1) ig << "!";
					ig << "in." << d.inputs[k].cpp_name;
					any = true;
				}
				// Each __step_ge<k> slot matches like an input (see
				// program_desc::step_guard_ks) even though its value comes
				// from the artifact's own step count, never from `in`.
				for (size_t k = 0; k < nstepg; ++k) {
					std::int8_t g = e.guard[d.inputs.size() + k];
					if (g == 0) continue;
					if (any) ig << " && ";
					if (g == -1) ig << "!";
					ig << "(step_ >= " << d.step_guard_ks[k] << ")";
					any = true;
				}
				out << "\t\t\t" << (first ? "if (" : "else if (")
				    << (any ? ig.str() : "true") << ") {\n";
				for (size_t k = 0; k < nflag; ++k) {
					std::int8_t g = e.guard[d.inputs.size() + nstepg + k];
					if (g == 0) continue;
					out << "\t\t\t\to." << d.outputs[k].cpp_name << " = "
					    << (g == 1 ? "true" : "false") << ";\n";
				}
				// Hoisted to a function-local static: the factory expression
				// runs once (thread-safe, order-independent init) rather than
				// re-registering the same constant on every step().
				for (auto& [prop, expr] : e.witness_ctors) {
					const std::string& cpp_name =
						witness_member.find(prop)->second;
					std::string sv = "w_s" + std::to_string(s) + "_e"
						+ std::to_string(edge_idx) + "_" + cpp_name;
					out << "\t\t\t\tstatic const tref " << sv << " = "
					    << expr << ";\n";
					out << "\t\t\t\to." << cpp_name << " = " << sv << ";\n";
				}
				out << "\t\t\t\tstate_ = " << e.dst << ";\n";
				if (nstepg) out << "\t\t\t\t++step_;\n";
				out << "\t\t\t\treturn o;\n";
				out << "\t\t\t}\n";
				first = false;
				++edge_idx;
			}
			out << "\t\t\to.ok = false; return o;\n";
			out << "\t\t}\n";
		}
		out << "\t\t}\n";
		out << "\t\to.ok = false; return o;  // unreachable\n";
		out << "\t}\n\n";

		out << "\nprivate:\n";
		out << "\tsize_t state_ = " << d.initial_state << ";\n";
		if (nstepg) out << "\tstd::size_t step_ = 0;\n";
	}

	out << "};\n";
	return r.with_assert_check_value(true);
}


} // namespace idni::tau_lang

#endif // __IDNI__TAU__CPP_CODEGEN_TMPL_H__
