// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Implementation of the data-driven emit path declared in cpp_codegen.h:
// the codegen_detail helpers (identifier sanitising, HOA guard label to C++
// expression and to cubes, double literals, atom field classification, the
// ba-type registry snapshot, the ground tref expression builders and the
// per-cube guard construction), the two program_desc builders
// (build_program_desc_prop for the purely-propositional case and the
// templated build_program_desc for solved strategies with data atoms), the
// atoms appendix emitter, and the single non-templated
// emit_program() that walks a program_desc into the generated class.

#ifndef __IDNI__TAU__CPP_CODEGEN_TMPL_H__
#define __IDNI__TAU__CPP_CODEGEN_TMPL_H__

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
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

// Parse an HOA edge guard label — a Boolean expression over AP indices —
// into a C++ expression referring to the `ap[i]` evaluated-bool array.
// Supported syntax (per Spot's output): `!`, `&`, `|`, `t`, `f`, parentheses,
// and decimal AP indices.
inline std::string guard_to_cpp(const std::string& g) {
	std::string out;
	out.reserve(g.size() * 3);
	const auto n = g.size();
	for (size_t i = 0; i < n; ) {
		char c = g[i];
		if (std::isspace((unsigned char)c)) { ++i; continue; }
		if (std::isdigit((unsigned char)c)) {
			size_t j = i;
			while (j < n && std::isdigit((unsigned char)g[j])) ++j;
			out += "ap[";
			out.append(g, i, j - i);
			out += "]";
			i = j;
			continue;
		}
		switch (c) {
			case '!': out += "!"; ++i; break;
			case '&': out += "&&"; ++i; break;
			case '|': out += "||"; ++i; break;
			case '(': case ')': out += c; ++i; break;
			case 't': out += "true";  ++i; break;
			case 'f': out += "false"; ++i; break;
			default:  out += c; ++i; break;  // pass through
		}
	}
	if (out.empty()) out = "true";
	return out;
}

// Label every AP by direction: "i_NAME" for an AP in input_props, "o_NAME"
// for any other (output_props is not read). Returns one label per AP index.
inline std::vector<std::string> label_aps(
    const std::vector<std::string>& aps,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& /*output_props*/)
{
	std::vector<std::string> labels(aps.size());
	for (size_t i = 0; i < aps.size(); ++i) {
		const auto& ap = aps[i];
		bool is_input = false;
		for (const auto& p : input_props) if (p == ap) { is_input = true; break; }
		labels[i] = (is_input ? "i_" : "o_") + sanitize(ap);
	}
	return labels;
}

// An AP no cube names: a prop the automaton does not carry.
inline constexpr size_t no_ap_index = SIZE_MAX;

// The AP index of @p prop in @p prop_to_ap, or no_ap_index when the
// automaton carries no AP for it: its guard slot then reads as either value.
inline size_t ap_index_of(const std::map<std::string, size_t>& prop_to_ap,
	const std::string& prop)
{
	auto it = prop_to_ap.find(prop);
	return it == prop_to_ap.end() ? no_ap_index : it->second;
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
// label, as for_each_edge_cube walks them. A label may print as a sum of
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

// Format a double as a C++ literal with full precision.
inline std::string double_to_cpp(double v) {
	char buf[64];
	snprintf(buf, sizeof(buf), "%.17g", v);
	// Ensure the literal looks like a floating-point constant
	std::string s(buf);
	bool has_dot_or_e = false;
	for (char c : s) if (c == '.' || c == 'e' || c == 'E') { has_dot_or_e = true; break; }
	if (!has_dot_or_e) s += ".0";
	return s;
}

// The atom-metadata a data-atom emitter groups witnesses by: which io_var
// (if any) this atom is single-variable over, and whether that var's owner
// contributes a flag or a witness (see classify_output_field).
struct atom_field_info {
	field_kind kind = field_kind::flag;
	std::string var_name;      // the io_var's base name, when single-variable
	tref io_var_ref = nullptr; // io_var tref (for the witness query)
	// Output-direction vars of a witness_template atom: each is a field
	// whose value the runtime solve produces.
	std::vector<std::pair<std::string, tref>> template_vars;
};

// Whether a carrier-typed output atom is a flag, and if so whether its guard
// slot is the complement of its prop (true) or the prop itself (false).
// A flag output's guard slot is written into the variable as-is
// (table_step_provider, emit_program), so a carrier-typed output atom is a
// flag only when its prop's truth decides the variable's value: `var = 1`
// (false: the slot is the value), `var = 0` (true: the slot is the value's
// complement, and guard_from_cube flips it so writers never see the
// difference), or a synthesis-internal state bit (o__ltl_ms*, o__ltl_s*),
// whose atoms are built as `var = 1`. nullopt for any other carrier atom
// (`var = x`), which takes the witness path. The atom reaches here
// canonicalised: bf_eq over two bf children, a constant one being a typed
// bf_t or bf_f.
template <NodeType node>
std::optional<bool> carrier_flag_negated(tref atom_ref, tref io_var_ref) {
	using tau = tree<node>;
	const std::string& name = get_var_name<node>(io_var_ref);
	if ((name.size() > 9 && name.compare(0, 9, "o__ltl_ms") == 0)
		|| (name.size() > 8 && name.compare(0, 8, "o__ltl_s") == 0))
		return false;
	const auto& atom = tau::get(atom_ref);
	if (!atom.has_child()) return std::nullopt;
	const auto& eq = tau::get(atom.child(0));
	if (!eq.is(tau::bf_eq) || eq.children_size() != 2) return std::nullopt;
	auto child_is = [&](tref b, size_t nt) {
		const auto& n = tau::get(b);
		return n.has_child() && tau::get(n.child(0)).is(nt);
	};
	for (auto [v, c] : { std::pair{ eq.child(0), eq.child(1) },
			std::pair{ eq.child(1), eq.child(0) } }) {
		if (!child_is(v, tau::variable)) continue;
		if (child_is(c, tau::bf_t)) return false;
		if (child_is(c, tau::bf_f)) return true;
	}
	return std::nullopt;
}

// Classify an OUTPUT atom's field kind purely from what owns @p io_var_ref's
// type: flag when it's the pack's resolved bool carrier and the atom is
// flag-shaped, witness otherwise. A spec reaching codegen has already passed
// type inference, so ba_type 0 (no type at all, distinct from the real
// "untyped" BA type) means inference did not run for this variable -- an
// invariant violation, not an ordinary case.
template <NodeType node>
field_kind classify_output_field(tref atom_ref, tref io_var_ref) {
	const size_t vtype = tree<node>::get(io_var_ref).get_ba_type();
	// build_program_desc's precondition already refused a vtype 0 atom;
	// this assert only guards direct misuse of the classifier.
	DBG(assert(vtype != 0);)
	if (vtype == 0) return field_kind::witness;
	if (vtype == ba_types<node>::id(bool_carrier_type<node>())
		&& carrier_flag_negated<node>(atom_ref, io_var_ref).has_value())
		return field_kind::flag;
	return field_kind::witness;
}

// The one variable name shared by every free-var node of atom_ref -- a
// self-lookback atom (e.g. o2[t] vs o2[t-1]) is two distinct nodes naming the
// same variable, so it still has a single stream key. nullopt when the atom
// has zero free vars or more than one distinct name; the shared answer both
// classify_atom_field and build_program_desc's flag-stream extraction need,
// so a self-lookback flag atom is never refused by one after being accepted
// by the other.
template <NodeType node>
std::optional<std::string> atom_single_var_name(tref atom_ref) {
	std::optional<std::string> name;
	for (tref v : get_free_vars<node>(atom_ref)) {
		const std::string& nm = get_var_name<node>(v);
		if (!name) name = nm;
		else if (nm != *name) return std::nullopt;
	}
	return name;
}

// True for a synthesis-internal output prop with no backing atom/io_var at
// all: the step-counter's o__ltl_ctr bits (apply_step_counter_encoding),
// the ppLTLTT past-operator DFA testers (__past_s*/__past_t*,
// ltl_aba_helpers.tmpl.h's skeleton_wff_with_testers), and the __step_ge<k>
// lookback guards (append_step_guard_drivers) are automaton bookkeeping
// registered straight into sol.output_props with no entry in sol.atoms --
// unlike an ordinary flag atom, there is no io stream to key them on, so
// they must never reach the emitted Outputs surface.
// __step_ge<k> alone is carried forward, though: build_program_desc pulls
// its threshold into step_guard_ks and matches it like an extra input
// rather than dropping it.
inline bool is_internal_ltl_output_prop(const std::string& p) {
	return (p.size() > 10 && p.compare(0, 10, "o__ltl_ctr") == 0)
		|| (p.size() > 8 && p.compare(0, 8, "__past_s") == 0)
		|| (p.size() > 8 && p.compare(0, 8, "__past_t") == 0)
		|| (p.size() > 9 && p.compare(0, 9, "__step_ge") == 0);
}

// True when `atom_ref` has a free io_var typed by a real, pack-registered data
// BA (not the bool carrier, not a reserved core type id) -- with one carve
// out: the reserved tau type is a real data type for an ordinary spec (it
// owns no codegen_witness, so it lands on witness_template), and only reads
// as flag-worthy PWR update-stream data when @p revisable positively
// marks this whole build a PWR revision (build_program_desc's own hard
// refusal then guarantees every other output is flag too).
template <NodeType node>
bool atom_is_data_typed(tref atom_ref, bool revisable) {
	const size_t carrier = ba_types<node>::id(bool_carrier_type<node>());
	const size_t tau_id = ba_types<node>::id(tau_type<node>());
	for (tref v : get_free_vars<node>(atom_ref)) {
		size_t vt = tree<node>::get(v).get_ba_type();
		if (vt == 0 || vt == carrier) continue;
		if (vt == tau_id) {
			if (!revisable) return true;
			continue;
		}
		if (!is_reserved_ba_type<node>(vt)) return true;
	}
	return false;
}

// Classifies one atom for build_program_desc(): which io_vars it is over and
// how their values are produced.
//
// Inputs are always flag. A multi-variable output atom is always
// witness_template (no BA type can bake a constant for it), solved at
// runtime by table_step_provider. A single-variable output atom is flag
// over the bool carrier when it is flag-shaped (carrier_flag_negated), or
// over the reserved tau type in a PWR revision (@p revisable); every other
// reserved core type is flag too. Over a real data BA otherwise, or over the
// carrier in any other shape, it yields a witness when the owner bakes
// constants (codegen_witness), else witness_template.
template <NodeType node>
atom_field_info classify_atom_field(
	tref atom_ref, bool is_output, bool revisable) {
	using tau = tree<node>;
	atom_field_info m;
	if (!is_output) return m;
	const trefs& fvars = get_free_vars<node>(atom_ref);
	if (fvars.empty()) return m;
	auto single = atom_single_var_name<node>(atom_ref);
	bool multi = !single.has_value();
	std::string var_name = multi ? std::string{} : *single;
	tref io_ref = multi ? nullptr : fvars[0];
	if (var_name.empty() && !multi) return m;
	if (multi) {
		std::set<std::string> seen;
		for (tref v : fvars) {
			const std::string& nm = get_var_name<node>(v);
			if (!seen.insert(nm).second) continue;
			tref io_node = tau::get(v).is(tau::io_var)
				? v : tau::get(v).child(0);
			if (io_var_direction<node>(io_node) != 1)
				m.template_vars.emplace_back(nm, v);
		}
		if (m.template_vars.empty()) return m;
		m.kind = field_kind::witness_template;
		return m;
	}
	const bool carrier_not_flag = !atom_is_data_typed<node>(atom_ref, revisable)
		&& tree<node>::get(io_ref).get_ba_type()
			== ba_types<node>::id(bool_carrier_type<node>())
		&& !carrier_flag_negated<node>(atom_ref, io_ref).has_value();
	if (!atom_is_data_typed<node>(atom_ref, revisable) && !carrier_not_flag)
		return m;
	if (classify_output_field<node>(atom_ref, io_ref) != field_kind::witness)
		return m;
	// An atom that also reads the variable at another step (o[t] < o[t-1])
	// has no constant witness: it is solved at runtime, once that step's
	// value is known, for the variable at the current step.
	const bool lookback = fvars.size() > 1;
	if (lookback)
		for (tref v : fvars)
			if (get_io_var_shift<node>(v) == 0) io_ref = v;
	if (!lookback && pack_type_has_codegen_witness<node>(
		tree<node>::get(io_ref).get_ba_type()))
	{
		m.var_name = var_name;
		m.io_var_ref = io_ref;
		m.kind = field_kind::witness;
		return m;
	}
	m.template_vars.emplace_back(var_name, io_ref);
	m.kind = field_kind::witness_template;
	return m;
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

// The start of a call of the builder @p fn of program_main.h.
inline std::string program_call(const std::string& fn) {
	return "::idni::tau_lang::program::" + fn + "(";
}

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
	tref read = read_codegen_constant<node>(family->first, param, *text);
	if (!read || tau::trim(read) != cst)
		return r.with_error(code::internal_error,
			"the text of a constant in a generated program does not "
			"read back as the constant", {{label::value, *text}});
	return r.with_value(program_call("constant") + "\"" + family->first
		+ "\", " + std::to_string(param) + ", \""
		+ idni::escapes::encode(*text, idni::escapes::c_like) + "\")");
}

// Reconstruct one ABA-comparison operand (a ground BA constant, a bare bf_t/
// bf_f literal, a plain variable reference, or a bf complement or binary bf
// operator over such operands) as a self-contained C++ expression of type
// tref; an unsupported_operation (or missing_type_information) error for
// any other shape or a constant its owner cannot spell. A bare literal (e.g. the `1` in `o1[t] = 1`) never
// becomes a ba_constant node -- type inference only ever retypes it in place
// -- so it carries the atom's real BA type once inference has run; when it
// is still 0 (untyped), fall back to `sibling_type`, the other operand's type.
template <NodeType node>
result<std::string> build_atom_term_expr(tref term, size_t sibling_type = 0) {
	using tau = tree<node>;
	result<std::string> r;
	tref trimmed = tau::trim(term);
	if (tau::get(trimmed).is_ba_constant()) {
		size_t bt = tau::get(trimmed).get_ba_type();
		TAU_TRY(std::optional<std::string> e,
			build_constant_expr<node>(trimmed));
		if (e) return r.with_value(*e);
		// is_one/is_zero are mandatory descriptor members (unlike
		// codegen_constant_text), so a carrier-typed constant that is
		// trivially one or zero is a truth bit rendered as a marker, even
		// when the carrier writes nothing else. Any other BA type's
		// constant must be rebuilt for real: a
		// marker there would misrepresent it, so its owner declining
		// codegen_constant_text is a hard error, not a fallback.
		if (bt == ba_types<node>::id(bool_carrier_type<node>())) {
			const auto& cst = tau::get(trimmed).get_ba_constant();
			TAU_TRY(auto one, node::ba::is_one(cst));
			if (one) return r.with_value(
				program_call("build_bf_t_type") + std::to_string(bt) + ")");
			TAU_TRY(auto zero, node::ba::is_zero(cst));
			if (zero) return r.with_value(
				program_call("build_bf_f_type") + std::to_string(bt) + ")");
			return r.with_error(code::unsupported_operation,
				"atom constant's owning BA declined codegen_constant_text "
				"for a feasible edge");
		}
		{
			TAU_TRY(std::string bt_name, ba_types<node>::name(bt));
			return r.with_error(code::unsupported_operation,
				"atom constant's owning BA type declined "
				"codegen_constant_text; atom emission does not support "
				"this shape",
				{{label::type_name, bt_name}});
		}
	}
	if (tau::get(trimmed).is(tau::bf_t) || tau::get(trimmed).is(tau::bf_f)) {
		size_t bt = tau::get(trimmed).get_ba_type();
		if (bt == 0) bt = sibling_type;
		if (bt == 0) return r.with_error(code::missing_type_information,
			"atom's bare literal operand is untyped and its sibling "
			"operand names no BA type either; atom emission does not "
			"support this shape");
		const char* fn = tau::get(trimmed).is(tau::bf_t)
			? "build_bf_t_type" : "build_bf_f_type";
		return r.with_value(program_call(fn) + std::to_string(bt) + ")");
	}
	// A BA-level complement over an otherwise-plain operand (e.g. the tau BA's
	// own `x'`) is not itself a ground constant or a variable reference, but
	// its operand may recursively be one; build_bf_neg is the runtime builder
	// this rebuilds it with, mirroring how the comparison operators above are
	// rebuilt with their own build_bf_* counterparts.
	if (tau::get(trimmed).is(tau::bf_neg)) {
		tref inner = tau::get(trimmed).child(0);
		TAU_TRY(auto inner_expr, build_atom_term_expr<node>(inner, sibling_type));
		return r.with_value(program_call("build_bf_neg") + inner_expr + ")");
	}
	// A cast is rebuilt at its type; its operand has a type of its own.
	if (tau::get(trimmed).is(tau::bf_cast)) {
		TAU_TRY(auto operand_expr, build_atom_term_expr<node>(
			tau::get(trimmed).first(), 0));
		return r.with_value(program_call("build_bf_cast") + operand_expr + ", "
			+ std::to_string(tau::get(trimmed).get_ba_type()) + ")");
	}
	// A floating-point operation is rebuilt with its data, which say all its
	// value depends on: the program computes it as the engine does.
	if (tau::get(trimmed).is(tau::bf_float_op)) {
		std::string operands;
		for (tref c : tau::get(trimmed).children()) {
			TAU_TRY(auto operand_expr, build_atom_term_expr<node>(c, 0));
			operands += (operands.empty() ? "" : ", ") + operand_expr;
		}
		return r.with_value(program_call("build_bf_float_op")
			+ std::to_string(uint64_t{ tau::get(trimmed).value.data })
			+ "ull, { " + operands + " }, "
			+ std::to_string(tau::get(trimmed).get_ba_type()) + ")");
	}
	// A binary bf operator (e.g. `x & y`) is likewise rebuilt with its own
	// build_bf_* runtime builder, recursing into both operands.
	{
		const char* fn = nullptr;
		if (tau::get(trimmed).is(tau::bf_and)) fn = "build_bf_and";
		else if (tau::get(trimmed).is(tau::bf_or)) fn = "build_bf_or";
		else if (tau::get(trimmed).is(tau::bf_xor)) fn = "build_bf_xor";
		else if (tau::get(trimmed).is(tau::bf_nand)) fn = "build_bf_nand";
		else if (tau::get(trimmed).is(tau::bf_nor)) fn = "build_bf_nor";
		else if (tau::get(trimmed).is(tau::bf_xnor)) fn = "build_bf_xnor";
		else if (tau::get(trimmed).is(tau::bf_shl)) fn = "build_bf_shl";
		else if (tau::get(trimmed).is(tau::bf_shr)) fn = "build_bf_shr";
		else if (tau::get(trimmed).is(tau::bf_add)) fn = "build_bf_add";
		else if (tau::get(trimmed).is(tau::bf_sub)) fn = "build_bf_sub";
		else if (tau::get(trimmed).is(tau::bf_mul)) fn = "build_bf_mul";
		else if (tau::get(trimmed).is(tau::bf_div)) fn = "build_bf_div";
		else if (tau::get(trimmed).is(tau::bf_mod)) fn = "build_bf_mod";
		else if (tau::get(trimmed).is(tau::bf_min)) fn = "build_bf_min";
		else if (tau::get(trimmed).is(tau::bf_max)) fn = "build_bf_max";
		if (fn) {
			tref lhs = tau::get(trimmed).first();
			tref rhs = tau::get(trimmed).second();
			TAU_TRY(auto lhs_expr, build_atom_term_expr<node>(lhs, sibling_type));
			TAU_TRY(auto rhs_expr, build_atom_term_expr<node>(rhs, sibling_type));
			return r.with_value(program_call(fn)
				+ lhs_expr + ", " + rhs_expr + ")");
		}
	}
	if (get_free_vars<node>(term).size() != 1 || !is_io_var<node>(trimmed))
		return r.with_error(code::unsupported_operation,
			"atom operand is neither a ground constant nor a plain "
			"variable reference; atom emission does not support this shape");
	tref io_node = tau::get(trimmed).is(tau::io_var)
		? trimmed : tau::get(trimmed).child(0);
	size_t dir = io_var_direction<node>(io_node);
	size_t type_id = tau::get(trimmed).get_ba_type();
	const std::string& name = get_var_name<node>(trimmed);
	const std::string fn = dir == 1 ? "build_in_var" : "build_out_var";
	std::ostringstream ss;
	if (is_io_initial<node>(trimmed))
		ss << program_call(fn + "_at_n") << "\"" << name << "\", "
		   << get_io_time_point<node>(trimmed) << ", " << type_id << ")";
	else if (is_io_shift<node>(trimmed))
		ss << program_call(fn + "_at_t_minus") << "\"" << name << "\", "
		   << get_io_shift<node>(trimmed) << ", " << type_id << ")";
	else ss << program_call(fn + "_at_t") << "\"" << name << "\", "
		   << type_id << ")";
	return r.with_value(ss.str());
}

// Reconstruct a relative-time ABA-comparison atom (sol.atoms[i].first) as a self-contained C++ expression of type tref.
// An unsupported_operation error for an interval or unknown comparison, or
// an operand build_atom_term_expr refuses.
template <NodeType node>
result<std::string> build_atom_ground_expr(tref atom_ref) {
	using tau = tree<node>;
	result<std::string> r;
	const auto& t = tau::get(atom_ref);
	if (!t.has_child())
		return r.with_error(code::unsupported_operation,
			"atom has no comparison operator; atom emission does not "
			"support this shape");
	auto nt = t[0].value.nt;
	// a data subformula: its Boolean structure over the comparisons
	switch (nt) {
	case tau::wff_t: return r.with_value(program_call("build_true") + ")");
	case tau::wff_f: return r.with_value(program_call("build_false") + ")");
	case tau::wff_parenthesis:
		return build_atom_ground_expr<node>(t[0].first());
	case tau::wff_neg: {
		TAU_TRY(auto x, build_atom_ground_expr<node>(t[0].first()));
		return r.with_value(program_call("build_wff_neg") + x + ")");
	}
	case tau::wff_and:
	case tau::wff_or: {
		const char* f = nt == tau::wff_and ? "build_wff_and" : "build_wff_or";
		TAU_TRY(auto acc, build_atom_ground_expr<node>(t[0].child(0)));
		for (size_t i = 1; i < t[0].children_size(); ++i) {
			TAU_TRY(auto x, build_atom_ground_expr<node>(t[0].child(i)));
			acc = program_call(f) + acc + ", " + x + ")";
		}
		return r.with_value(acc);
	}
	case tau::wff_imply:
	case tau::wff_rimply: {
		const bool right = nt == tau::wff_rimply;
		TAU_TRY(auto a, build_atom_ground_expr<node>(
			right ? t[0].second() : t[0].first()));
		TAU_TRY(auto b, build_atom_ground_expr<node>(
			right ? t[0].first() : t[0].second()));
		return r.with_value(program_call("build_wff_or") + program_call("build_wff_neg")
			+ a + "), " + b + ")");
	}
	default: break;
	}
	const char* fn = nullptr;
	if (nt == tau::bf_eq) fn = "build_bf_eq";
	else if (nt == tau::bf_neq) fn = "build_bf_neq";
	else if (nt == tau::bf_lt) fn = "build_bf_lt";
	else if (nt == tau::bf_nlt) fn = "build_bf_nlt";
	else if (nt == tau::bf_lteq) fn = "build_bf_lteq";
	else if (nt == tau::bf_nlteq) fn = "build_bf_nlteq";
	else if (nt == tau::bf_gt) fn = "build_bf_gt";
	else if (nt == tau::bf_ngt) fn = "build_bf_ngt";
	else if (nt == tau::bf_gteq) fn = "build_bf_gteq";
	else if (nt == tau::bf_ngteq) fn = "build_bf_ngteq";
	else return r.with_error(code::unsupported_operation,
		"atom's comparison operator (bf_interval or unrecognized) is "
		"not supported by atom emission");
	tref lhs_term = t[0].first(), rhs_term = t[0].second();
	size_t lhs_type = tau::get(tau::trim(lhs_term)).get_ba_type();
	size_t rhs_type = tau::get(tau::trim(rhs_term)).get_ba_type();
	TAU_TRY(auto lhs, build_atom_term_expr<node>(lhs_term, rhs_type));
	TAU_TRY(auto rhs, build_atom_term_expr<node>(rhs_term, lhs_type));
	return r.with_value(program_call(fn) + lhs + ", " + rhs + ")");
}

// Returns {lookback, highest_initial_pos}: max relative shift among the
// non-positional atoms' io_vars, highest constant position among the rest.
template <NodeType node>
std::pair<int, int> compute_auto_continue_bounds(
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	int highest_initial_pos = 0;
	trefs relative_io_vars;
	for (auto& [atom_ref, prop] : atoms) {
		if (atom_is_positional<node>(atom_ref)) {
			highest_initial_pos = std::max(highest_initial_pos,
				(int)atom_max_position<node>(atom_ref));
		} else {
			auto io_vars = tau::get(atom_ref).select_top(
				is_child<node, tau::io_var>);
			relative_io_vars.insert(relative_io_vars.end(),
				io_vars.begin(), io_vars.end());
		}
	}
	int lookback = (int)get_max_shift<node>(relative_io_vars);
	return {lookback, highest_initial_pos};
}

} // namespace codegen_detail


// ── Data-driven emit path (program_desc / emit_program) ───────────────────────
//
// One program_desc walked by one non-templated emit_program(): the prop,
// data-atom and PWR shapes are all data over this one path.
// See src/codegen_strategy.h for the runtime shape and its guard convention;
// program_desc/edge_desc/field_desc are declared in cpp_codegen.h since
// build_program_desc()/emit_program() return/consume them across the
// template boundary.

namespace codegen_detail {

// One cube's literal-at-AP lookup, shared by build_edge_guard and
// build_program_desc's per-cube witness grouping.
inline std::int8_t cube_lit_at(const hoa_label::cube& cube, size_t ap) {
	for (const auto& [idx, pos] : cube) if (idx == ap) return pos ? 1 : -1;
	return 0;
}

// Build one edge_desc's guard vector from a single cube: the first
// `in_ap_idx` entries mirror `in_ap_idx`'s APs (matching literals), the
// rest mirror `flag_out_ap_idx`'s APs (assignment literals) — see
// codegen_strategy.h's guard convention. An assignment slot holds the
// variable's value, so a flag whose atom is `var = 0` (flag_out_negated)
// takes the complement of its prop's literal.
inline std::vector<std::int8_t> guard_from_cube(const hoa_label::cube& cube,
    const std::vector<size_t>& in_ap_idx, const std::vector<size_t>& flag_out_ap_idx,
    const std::vector<bool>& flag_out_negated = {})
{
	std::vector<std::int8_t> guard(
		in_ap_idx.size() + flag_out_ap_idx.size(), 0);
	for (size_t k = 0; k < in_ap_idx.size(); ++k)
		guard[k] = cube_lit_at(cube, in_ap_idx[k]);
	for (size_t k = 0; k < flag_out_ap_idx.size(); ++k) {
		std::int8_t g = cube_lit_at(cube, flag_out_ap_idx[k]);
		if (k < flag_out_negated.size() && flag_out_negated[k])
			g = static_cast<std::int8_t>(-g);
		guard[in_ap_idx.size() + k] = g;
	}
	return guard;
}

// Calls `f(state, dst, cube, guard)`, a result<void>, once per cube of
// every edge of `aut`, state by state: a disjunct of a guard is never
// dropped or mis-read. The guard is guard_from_cube's; the first error of
// `f` or of edge_cubes stops the walk.
template <typename F>
result<void> for_each_edge_cube(const hoa_automaton& aut,
	const std::vector<size_t>& in_ap_idx,
	const std::vector<size_t>& flag_out_ap_idx,
	const std::vector<bool>& flag_out_negated, F&& f)
{
	result<void> r;
	for (size_t s = 0; s < aut.num_states && s < aut.edges.size(); ++s)
		for (const auto& e : aut.edges[s]) {
			TAU_TRY(auto cubes, edge_cubes(e.guard_label));
			for (const auto& cube : cubes)
				TAU_TRY_VOID(f(s, e.dst, cube, guard_from_cube(cube,
					in_ap_idx, flag_out_ap_idx, flag_out_negated)));
		}
	return r.with_value();
}

// Build one HOA edge's guard vector(s) from its raw guard string: the first
// `in_ap_idx` entries of each result mirror `in_ap_idx`'s APs (matching
// literals), the rest mirror `flag_out_ap_idx`'s APs (assignment literals)
// — see codegen_strategy.h's guard convention. A disjunctive guard (LG-4:
// spot can merge an edge's alternatives into one guard, e.g. "!0&!1 | 0&1"
// for a single self-loop) expands through edge_cubes into one guard vector
// per cube; the caller creates one edge_desc per returned vector, all to the
// same destination.
inline result<std::vector<std::vector<std::int8_t>>> build_edge_guard(
    const std::string& guard_label,
    const std::vector<size_t>& in_ap_idx,
    const std::vector<size_t>& flag_out_ap_idx)
{
	result<std::vector<std::vector<std::int8_t>>> r;
	TAU_TRY(auto cubes, edge_cubes(guard_label));
	std::vector<std::vector<std::int8_t>> out;
	out.reserve(cubes.size());
	for (const auto& cube : cubes)
		out.push_back(guard_from_cube(cube, in_ap_idx, flag_out_ap_idx));
	return r.with_value(std::move(out));
}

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
	d.needs_tau_link = false;

	std::set<std::string> input_set(input_props.begin(), input_props.end());
	for (auto& p : input_props)
		d.inputs.push_back({p, sanitize(p), field_kind::flag});
	for (auto& p : output_props)
		d.outputs.push_back({p, sanitize(p), field_kind::flag});
	// An AP the caller's lists didn't name (shouldn't happen for a complete
	// HOA parse, but stay defensive rather than silently dropping an edge's
	// literal on it) is treated as an extra flag output.
	for (auto& ap : aut.aps) {
		if (input_set.count(ap)) continue;
		bool have = false;
		for (auto& f : d.outputs) if (f.prop == ap) { have = true; break; }
		if (!have) d.outputs.push_back({ap, sanitize(ap), field_kind::flag});
	}

	std::map<std::string, size_t> prop_to_ap;
	for (size_t i = 0; i < aut.aps.size(); ++i)
		prop_to_ap[aut.aps[i]] = i;
	std::vector<size_t> in_ap_idx, out_ap_idx;
	for (auto& f : d.inputs)
		in_ap_idx.push_back(ap_index_of(prop_to_ap, f.prop));
	for (auto& f : d.outputs)
		out_ap_idx.push_back(ap_index_of(prop_to_ap, f.prop));

	// num_states is a non-negative state count.
	const size_t n_states = aut.num_states;
	d.edges.resize(n_states);
	for (size_t s = 0; s < n_states; ++s) {
		const auto& edges = aut.edges.size() > s
		                  ? aut.edges[s] : std::vector<hoa_edge>{};
		for (auto& e : edges) {
			// LG-4: one edge_desc per cube of a (possibly disjunctive)
			// guard -- see build_edge_guard's doc comment.
			TAU_TRY(auto guards, build_edge_guard(
				e.guard_label, in_ap_idx, out_ap_idx));
			for (auto& guard : guards) {
				edge_desc ed;
				ed.dst = e.dst;
				ed.guard = std::move(guard);
				d.edges[s].push_back(std::move(ed));
			}
		}
	}
	return r.with_value(std::move(d));
}

/** @internal @copydoc playable_table_solution @endinternal */
template <NodeType node>
result<ltl_aba_solution<node>> playable_table_solution(
	const ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<ltl_aba_solution<node>> r;
	if (sol.data_game) return r.with_value(sol);
	// A table grounds every atom at the deepest lookback until the play
	// reaches it, so a part of the spec starting earlier (a step guard
	// below that lookback) goes unplayed on the steps between.
	const int_t lookback =
		codegen_detail::compute_auto_continue_bounds<node>(sol.atoms).first;
	const bool staggered = std::ranges::any_of(sol.step_guard_ks,
		[&](int_t k) { return k < lookback; });
	std::optional<tref> unforced;
	if (!staggered) {
		TAU_TRY(auto first, first_unforced_claim<node>(sol));
		unforced = first;
		if (!unforced) return r.with_value(sol);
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
			return r.with_value(*strategy->view);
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
	// the fields in the carrier the strategy's atoms name
	trefs atom_trees;
	for (const auto& [atom_ref, prop] : given.atoms)
		atom_trees.push_back(atom_ref);
	bool_carrier_scope<node> carrier(atom_trees);

	// Precondition: build_program_desc is handed a solved strategy, not a
	// formula, so it cannot run inference itself -- that is compile_spec's
	// job, at the string->tree step. Scan every atom's free io variables
	// up front and refuse immediately, naming the offending variable,
	// rather than let classify_output_field discover it mid-emission.
	for (auto& [atom_ref, prop] : given.atoms)
		for (tref v : get_free_vars<node>(atom_ref))
			if (tau::get(v).get_ba_type() == 0) {
				return r.with_error(code::missing_type_information,
					"the variable carries no BA type; the formula did not "
					"go through type inference before reaching "
					"build_program_desc",
					{{label::name, get_var_name<node>(v)}});
			}
	TAU_TRY(const auto sol, playable_table_solution<node>(given));

	std::set<std::string> input_set(sol.input_props.begin(), sol.input_props.end());
	std::map<std::string, atom_field_info> ameta;
	std::vector<atom_desc> atoms;
	for (auto& [atom_ref, prop] : sol.atoms)
		ameta[prop] = classify_atom_field<node>(atom_ref,
			!input_set.count(prop), revisable);
	// A run solves all the output atoms of an edge of the data game's Mealy
	// view together. What they leave open depends on all of them and on
	// `output-prefer`, so the program holds values, and reads bits off a
	// guard, only when every output atom leaves its output one value.
	if (sol.data_game && !std::ranges::all_of(sol.atoms, [&](const auto& a) {
		return input_set.count(a.second)
			|| atom_fixes_output<node>(a.first, ameta.at(a.second).kind); }))
	{
		for (auto& [atom_ref, prop] : sol.atoms) {
			auto& m = ameta.at(prop);
			if (input_set.count(prop)
				|| m.kind == field_kind::witness_template) continue;
			for (tref v : get_free_vars<node>(atom_ref)) {
				if (get_io_var_shift<node>(v) != 0) continue;
				m.template_vars.emplace_back(get_var_name<node>(v), v);
				m.kind = field_kind::witness_template;
				break;
			}
		}
	}
	for (auto& [atom_ref, prop] : sol.atoms) {
		if (atom_is_data_typed<node>(atom_ref, revisable)) {
			TAU_TRY(auto ge, build_atom_ground_expr<node>(atom_ref));
			atoms.push_back({prop, std::move(ge)});
		}
	}

	// The emitted artifact needs a ground tref for every input guard atom
	// (table_step_provider's evaluate_atom) and every witness_template output
	// atom (an edge of emit_main's program names each by its place) --
	// collect whichever the data gate above skipped. Carrier-typed atoms
	// included: build_atom_term_expr's is_one/is_zero path covers a carrier
	// whose owner spells no constants of its own (an undecided constant is an
	// error, not a fallback), and a plain variable reference is reconstructed
	// generically regardless of type.
	{
		std::set<std::string> have;
		for (auto& a : atoms) have.insert(a.prop);
		for (auto& [atom_ref, prop] : sol.atoms) {
			if (have.count(prop)) continue;
			auto it = ameta.find(prop);
			bool is_template = it != ameta.end()
				&& it->second.kind == field_kind::witness_template;
			if (input_set.count(prop) || is_template) {
				TAU_TRY(auto ge, build_atom_ground_expr<node>(atom_ref));
				atoms.push_back({prop, std::move(ge)});
				have.insert(prop);
			}
		}
	}

	// Runtime-template variables, in first-appearance order; a variable
	// with any template atom is template-kind even when other atoms on it
	// could bake -- the per-edge joint solve then covers those too.
	std::vector<std::string> template_vars;
	std::set<std::string> template_var_set;
	for (auto& p : sol.output_props) {
		auto it = ameta.find(p);
		if (it == ameta.end()
			|| it->second.kind != field_kind::witness_template) continue;
		for (auto& [vn, ref] : it->second.template_vars)
			if (template_var_set.insert(vn).second)
				template_vars.push_back(vn);
	}

	// Baked witness variables, in first-appearance order over sol.output_props.
	std::vector<std::string> witness_vars;
	std::map<std::string, tref> var_io_ref;
	{
		std::set<std::string> seen;
		for (auto& p : sol.output_props) {
			auto it = ameta.find(p);
			if (it != ameta.end() && it->second.kind == field_kind::witness
			    && !seen.count(it->second.var_name)
			    && !template_var_set.count(it->second.var_name))
			{
				witness_vars.push_back(it->second.var_name);
				var_io_ref[it->second.var_name] = it->second.io_var_ref;
				seen.insert(it->second.var_name);
			}
		}
	}

	// HARD REFUSAL: a revisable (PWR) revision only carries flag data;
	// a witness field's value is a per-edge C++ expression baked into
	// source, which revise() cannot swap. Fail here, at build time, rather
	// than emit a program whose revise() would silently strand stale
	// witnesses.
	if (revisable && (!witness_vars.empty() || !template_vars.empty()))
		return r.with_error(code::unsupported_operation,
			"PWR revision with data-atom outputs is not supported");

	program_desc d;
	d.class_name = class_name;
	d.bool_carrier = get_ba_type_id<node>(bool_carrier_type<node>());
	d.num_states = sol.aut.num_states;
	d.initial_state = sol.aut.initial_state;
	d.revisable = revisable;
	d.atoms = std::move(atoms);
	// An atom template needs the same tau_pack/ba_constants surface a witness factory expression does.
	d.needs_tau_link = !witness_vars.empty() || !d.atoms.empty();
	std::tie(d.lookback, d.highest_initial_pos) =
		compute_auto_continue_bounds<node>(sol.atoms);
	// The Mealy view's atoms all read the step played; the steps before 0
	// its strategy reads are the view's own lookback, as in
	// make_table_provider.
	if (sol.data_game) d.lookback = std::max(d.lookback, (int)sol.lookback);
	// Atoms carrying a positional step were rewritten to current-time
	// equivalents by apply_step_counter_encoding, so the scan above finds
	// none -- highest_initial_pos comes from the pre-desugared step it
	// recorded instead.
	if (sol.counter_highest_initial_pos >= 0)
		d.highest_initial_pos = (int)sol.counter_highest_initial_pos;
	d.data_game = sol.data_game;
	for (tref h : sol.history) {
		TAU_TRY(auto ge, build_atom_ground_expr<node>(h));
		d.history.push_back(std::move(ge));
	}

	// a past tester hidden from the system is no stream: the strategy does
	// not read it (hidden_tester_props)
	for (auto& p : sol.input_props)
		if (!p.starts_with(hidden_tester_prefix))
			d.inputs.push_back({p, sanitize(p), field_kind::flag});
	// Flag fields first (their guard slot maps 1:1 to their AP), witness
	// fields after (no guard slot -- see edge_desc's own doc comment).
	// The step-counter's own bit props (see apply_step_counter_encoding) are
	// internal bookkeeping, never part of the emitted program's public
	// surface -- excluded the same way the interpreter excludes them from
	// its own output streams (interpreter.tmpl.h's is_excluded_output).
	std::map<std::string, size_t> prop_to_ap;
	std::map<std::string, tref> prop_to_atom;
	for (size_t i = 0; i < sol.aut.aps.size(); ++i)
		prop_to_ap[sol.aut.aps[i]] = i;
	for (auto& [atom_ref, prop] : sol.atoms) prop_to_atom[prop] = atom_ref;

	// __step_ge<k> props (see is_internal_ltl_output_prop) carry no atom,
	// so they're pulled out of the same skip rather than joining d.outputs;
	// their thresholds come straight from sol.step_guard_ks, ascending,
	// each resolved to the AP index matched_ap_idx appends below.
	std::vector<size_t> step_guard_ap_idx;
	for (int_t k : sol.step_guard_ks) {
		const std::string& g = step_guard_prop(k);
		step_guard_ap_idx.push_back(ap_index_of(prop_to_ap, g));
	}
	for (auto& p : sol.output_props) {
		if (is_internal_ltl_output_prop(p)) continue;
		auto it = ameta.find(p);
		if (it == ameta.end() || it->second.kind == field_kind::flag) {
			d.outputs.push_back({p, sanitize(p), field_kind::flag});
			// The real variable this flag slot writes; empty when the atom
			// spans several distinct variable names (compile_spec then
			// refuses this desc -- no single variable to key the flag's
			// stream on). A self-lookback atom (o2[t] vs o2[t-1]) is two
			// free-var nodes naming the same variable, so it still counts
			// as single here, matching classify_atom_field.
			auto ai = prop_to_atom.find(p);
			auto single = ai != prop_to_atom.end()
				? atom_single_var_name<node>(ai->second) : std::nullopt;
			d.flag_output_vars.push_back(single.value_or(std::string{}));
		}
	}
	for (auto& v : witness_vars)
		d.outputs.push_back({v, sanitize(v), field_kind::witness});
	for (auto& v : template_vars)
		d.outputs.push_back({v, sanitize(v), field_kind::witness_template});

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
				if (nm.size() > 10
					&& nm.compare(0, 10, "o__ltl_ctr") == 0) continue;
				if (!seen_streams.insert(nm).second) continue;
				tref io_node = tau::get(v).is(tau::io_var)
					? v : tau::get(v).child(0);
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
	d.step_guard_ks = sol.step_guard_ks;

	std::vector<size_t> in_ap_idx, flag_out_ap_idx;
	std::vector<bool> flag_out_negated;
	for (auto& f : d.inputs) in_ap_idx.push_back(ap_index_of(prop_to_ap, f.prop));
	for (auto& f : d.outputs) {
		if (f.kind != field_kind::flag) break;
		flag_out_ap_idx.push_back(ap_index_of(prop_to_ap, f.prop));
		bool negated = false;
		if (auto ai = prop_to_atom.find(f.prop); ai != prop_to_atom.end()) {
			const trefs& fv = get_free_vars<node>(ai->second);
			if (fv.size() == 1)
				negated = carrier_flag_negated<node>(ai->second, fv[0])
					.value_or(false);
		}
		flag_out_negated.push_back(negated);
	}
	// Step guards are matched like inputs (mirroring make_table_provider's
	// matched_ap_idx): appended after the real inputs, before flag outputs,
	// in both the guard layout and num_inputs.
	std::vector<size_t> matched_ap_idx = in_ap_idx;
	matched_ap_idx.insert(matched_ap_idx.end(),
		step_guard_ap_idx.begin(), step_guard_ap_idx.end());

	// num_states is a non-negative state count.
	const size_t n_states = sol.aut.num_states;
	d.edges.resize(n_states);
	TAU_TRY_VOID(for_each_edge_cube(sol.aut, matched_ap_idx,
		flag_out_ap_idx, flag_out_negated,
		[&](size_t s, size_t dst, const hoa_label::cube& cube,
			std::vector<std::int8_t> guard) -> result<void>
	{
		result<void> er;
		edge_desc ed;
		ed.dst = dst;
		ed.guard = std::move(guard);
		// Gives the output @p var the constant @p w on this edge; false
		// with an error, @p refused when its BA has none, else.
		auto add_witness = [&](const std::string& var,
			std::optional<tref> w, const char* refused) -> bool
		{
			std::optional<std::string> expr;
			if (w) {
				auto e = er.merge_take(build_constant_expr<node>(*w));
				if (!e) return false;
				expr = std::move(*e);
			}
			if (!expr) {
				er.error(code::unsupported_operation, refused,
					{{label::name, var}});
				return false;
			}
			ed.witness_ctors.emplace_back(var, std::move(*expr));
			return true;
		};

		// A negative-signed literal enters the conjunction negated,
		// so the witness the BA picks still satisfies the cube.
		std::map<std::string, std::vector<std::pair<tref, bool>>>
			var_atoms;
		for (auto& [ap_idx, positive] : cube) {
			if (ap_idx >= sol.aut.aps.size())
				continue;
			const auto& prop = sol.aut.aps[ap_idx];
			auto it = ameta.find(prop);
			if (it == ameta.end()) continue;
			// Routed by prop, with its sign, for the runtime joint
			// solve.
			if (it->second.kind == field_kind::witness_template
				|| (it->second.kind == field_kind::witness
					&& template_var_set.count(it->second.var_name))) {
				ed.witness_template_props.push_back(prop);
				ed.witness_template_negated.push_back(!positive);
				ed.witness_template_is_counter.push_back(
					sol.counter_relativized_props.count(prop) > 0);
			}
			else if (it->second.kind == field_kind::witness) {
				tref atom = prop_to_atom.at(prop);
				var_atoms[it->second.var_name]
					.emplace_back(atom, positive);
			}
		}

		for (auto& [var, atom_list] : var_atoms) {
			// Not var_io_ref's first-occurrence io_var: a positional
			// variable's steps are distinct io_var nodes despite sharing var_name.
			tref io_ref = nullptr;
			for (tref v : get_free_vars<node>(atom_list[0].first))
				if (get_var_name<node>(v) == var) { io_ref = v; break; }
			if (!io_ref) io_ref = var_io_ref.at(var);
			size_t ba_type = tau::get(io_ref).get_ba_type();

			// The witness meets every literal of the cube: a value
			// meeting only the positive ones can make a negative
			// one true, and the play then leaves the strategy.
			tref full_conj = nullptr;
			for (auto& [atom, positive] : atom_list) {
				tref signed_atom = positive
					? atom : tau::build_wff_neg(atom);
				full_conj = full_conj
					? tau::build_wff_and(full_conj, signed_atom)
					: signed_atom;
			}

			if (!add_witness(var, pack_codegen_witness<node>(
				ba_type, io_ref, full_conj), "the output is owned "
					"by a data BA that declined to supply a codegen "
					"witness for a feasible edge")) return er;
		}

		// A Mealy label may leave an output's atom out of the cube (a
		// don't care), so no literal above named that output. Its field
		// would keep the nullptr it is initialised with, which is no value
		// of any BA. Give it a satisfying value like every other edge: the
		// type's zero, else any value (the empty conjunction).
		for (const auto& var : witness_vars) {
			if (var_atoms.count(var)) continue;
			tref io_ref = var_io_ref.at(var);
			size_t ba_type = tau::get(io_ref).get_ba_type();
			tref zero_eq = tau::get(tau::wff, tau::get(tau::bf_eq,
				tau::get(tau::bf, io_ref), tau::_0(ba_type)));
			auto w = pack_codegen_witness<node>(ba_type, io_ref, zero_eq);
			if (!w) w = pack_codegen_witness<node>(
				ba_type, io_ref, tau::_T());
			if (!add_witness(var, w, "the output is owned by a data BA "
				"that declined to supply a default codegen witness for "
				"an edge that leaves it free")) return er;
		}

		d.edges[s].push_back(std::move(ed));
		return er.with_value();
	}));
	// A run solves the atoms of an edge in the order its label names them,
	// and a solver can choose otherwise for another order; a cube is sorted.
	if (sol.data_game) for (size_t s = 0; s < d.edges.size(); ++s) {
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
	// An edge solves a witness atom of a template variable jointly with
	// the templates, so the artifact needs that atom too.
	{
		std::set<std::string> have;
		for (const auto& a : d.atoms) have.insert(a.prop);
		for (const auto& es : d.edges)
			for (const auto& ed : es)
				for (const auto& prop : ed.witness_template_props) {
					if (!have.insert(prop).second) continue;
					TAU_TRY(auto ge, build_atom_ground_expr<node>(
						prop_to_atom.at(prop)));
					d.atoms.push_back({prop, std::move(ge)});
					d.needs_tau_link = true;
				}
	}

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
