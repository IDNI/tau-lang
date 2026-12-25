// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// AIGER export of an LTL specification over bv[1] streams.
//
// The circuit is that of the strategy the direct fixpoint route plays
// (machine_circuit.h). Where the route gives none, ltlsynt does, as follows.
//
// The skeleton of the LTL pipeline is written over atom propositions, two
// of which can stand for one bit (`o1[t] = 1`, `o1[t] = 0`), and over
// atoms that read the past. Here each atom becomes a Boolean formula over
// the bits of its streams, a past read `x[t-k]` a history output tied by
// `G(x <-> X h)`, and ltlsynt synthesizes and verifies a circuit
// (`--aiger --verify`). The pipeline reads a fixed position `x[k]` at step
// k (step counter, latches, held copies); one left in an atom becomes an
// output that holds x's value at step k from step 0 on, so it must be no
// input of a later step. The bookkeeping outputs (history and fixed copies,
// step guards, step counters, temporal testers) are removed from it, which changes no other
// output, so the circuit shipped is the one Spot checked. With the
// self-check on (`ltl-self-check-steps`, off by default, on in the tests)
// it is also played on the self-check's traces and its clauses read there
// (aiger_detail::circuit_keeps_spec): a circuit that breaks the
// specification is not written, whatever Spot said of it. The same game
// gives the Mealy machine a table program plays (bit_machine_of).

#ifndef __IDNI__TAU__AIGER_EXPORT_H__
#define __IDNI__TAU__AIGER_EXPORT_H__

#include <charconv>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "machine_circuit.h"

namespace idni::tau_lang {

namespace aiger_detail {

// The bits read by the atoms, and the history and frozen outputs they
// need.
struct bits {
	/// A stream's proposition in Spot's formula language, where a stream
	/// named `true` or `false` would read as a constant: double quotes make
	/// any name a proposition. ltlsynt's --ins and --outs take the
	/// proposition itself.
	static std::string quoted(const std::string& name) {
		return "\"" + name + "\"";
	}
	std::set<std::string> inputs, outputs;
	std::map<std::pair<std::string, int_t>, std::string> history;
	/// x[k] at a fixed position: an output that holds x's value at step k
	/// at every step
	std::map<std::pair<std::string, int_t>, std::string> fixed;
	/// The proposition of each stream: its name, or `_u<k>` for a name with
	/// an uppercase letter. ltlsynt lowercases the names of its --ins and
	/// --outs lists and reads the propositions of its formula as written,
	/// so it matches such a name with neither list. A stream name starts
	/// with a letter, so no stream is named `_u<k>`.
	std::map<std::string, std::string> props;
	size_t renamed = 0;

	const std::string& prop(const std::string& name) {
		if (auto it = props.find(name); it != props.end())
			return it->second;
		const bool upper = name.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")
			!= std::string::npos;
		return props.emplace(name, upper ? "_u" + std::to_string(renamed++)
			: name).first->second;
	}

	std::string at(const std::string& name, int_t back, bool input) {
		(input ? inputs : outputs).insert(name);
		const std::string& p = prop(name);
		if (back == 0) return quoted(p);
		// one entry per step back: a lookback up to the largest index
		// is valid, so the user's limit must be able to end the fill
		for (int_t k = 1; k <= back; ++k) {
			poll_limits();
			history.emplace(std::make_pair(name, k),
				"__h_" + p + "_" + std::to_string(k));
		}
		return history.at({ name, back });
	}

	std::string at_step(const std::string& name, int_t k, bool input) {
		(input ? inputs : outputs).insert(name);
		return fixed.emplace(std::make_pair(name, k), "__f_" + prop(name)
			+ "_" + std::to_string(k)).first->second;
	}
};

// A bv[1] term as a Boolean formula in Spot syntax.
template <NodeType node>
result<std::string> bit_term(tref n, bits& b) {
	using tau = tree<node>;
	result<std::string> r;
	const auto& t = tau::get(n);
	auto sub = [&](size_t i) { return bit_term<node>(t[0].child(i), b); };
	auto bin = [&](const char* op) -> result<std::string> {
		result<std::string> r;
		TAU_TRY(auto a, sub(0));
		TAU_TRY(auto c, sub(1));
		return r.with_value("(" + a + " " + op + " " + c + ")");
	};
	if (t.is(tau::bf) && t.has_child()) {
		switch (t[0].get_type()) {
		case tau::bf_t: return r.with_value("1");
		case tau::bf_f: return r.with_value("0");
		case tau::bf_neg: {
			TAU_TRY(auto a, sub(0));
			return r.with_value("!" + a);
		}
		case tau::bf_and: return bin("&");
		case tau::bf_or: return bin("|");
		case tau::bf_xor: case tau::bf_add: case tau::bf_sub: return bin("^");
		case tau::bf_parenthesis: return sub(0);
		case tau::variable: {
			tref v = t.first();
			if (!tau::get(v).child_is(tau::io_var)) break;
			if (is_io_initial<node>(v)) {
				const int_t k = get_io_time_point<node>(v);
				const bool in = tau::get(v).is_input_variable();
				// the copy is chosen at step 0, before a later input
				// is read
				if (in && k > 0) return r.with_error(
					code::unsupported_operation,
					"the AIGER export does not take an input at a "
					"fixed position after step 0",
					{{label::value, truncate_for_message(TAU_TO_STR(n))}});
				return r.with_value(b.at_step(get_var_name<node>(v), k,
					in));
			}
			return r.with_value(b.at(get_var_name<node>(v),
				get_io_var_shift<node>(v),
				tau::get(v).is_input_variable()));
		}
		case tau::ba_constant: {
			TAU_TRY(bool zero, decide_zero(t));
			if (zero) return r.with_value("0");
			TAU_TRY(bool one, decide_one(t));
			if (one) return r.with_value("1");
			break;
		}
		default: break;
		}
	}
	return r.with_error(code::unsupported_operation,
		"the AIGER export takes atoms over bits only (=, !=, <, <=, >, "
		">= of terms with ', &, |, + and the constants 0 and 1)",
		{{label::value, truncate_for_message(TAU_TO_STR(n))}});
}

// A comparison of bv[1] terms, or a data subformula over such comparisons
// (ltl-propositions subformulas), as a Boolean formula.
template <NodeType node>
result<std::string> bit_atom(tref atom, bits& b) {
	using tau = tree<node>;
	result<std::string> r;
	const auto& t = tau::get(atom);
	if (t.has_child()) {
		const auto& op = t[0];
		auto sub = [&](size_t i) { return bit_atom<node>(op.child(i), b); };
		auto nary = [&](const char* s) -> result<std::string> {
			result<std::string> r;
			std::string out;
			for (size_t i = 0; i < op.children_size(); ++i) {
				TAU_TRY(auto x, sub(i));
				out += (i ? s : "") + x;
			}
			return r.with_value("(" + out + ")");
		};
		auto bin = [&](size_t a, const char* s, size_t c, bool neg_a)
			-> result<std::string>
		{
			result<std::string> r;
			TAU_TRY(auto x, sub(a));
			TAU_TRY(auto y, sub(c));
			return r.with_value("(" + std::string(neg_a ? "!" : "") + x
				+ s + y + ")");
		};
		switch (op.get_type()) {
		case tau::wff_t: return r.with_value("1");
		case tau::wff_f: return r.with_value("0");
		case tau::wff_parenthesis: return sub(0);
		case tau::wff_neg: {
			TAU_TRY(auto x, sub(0));
			return r.with_value("!" + x);
		}
		case tau::wff_and: return nary(" & ");
		case tau::wff_or: return nary(" | ");
		case tau::wff_imply: return bin(0, " | ", 1, true);
		case tau::wff_rimply: return bin(1, " | ", 0, true);
		case tau::wff_equiv: return bin(0, " <-> ", 1, false);
		case tau::wff_xor: return bin(0, " xor ", 1, false);
		case tau::wff_conditional: {
			TAU_TRY(auto c, sub(0));
			TAU_TRY(auto x, sub(1));
			TAU_TRY(auto y, sub(2));
			return r.with_value("((" + c + " & " + x + ") | (!" + c
				+ " & " + y + "))");
		}
		default: break;
		}
	}
	if (!t.has_child() || t[0].children_size() != 2)
		return r.with_error(code::unsupported_operation,
			"the AIGER export takes comparisons of bits only",
			{{label::value, truncate_for_message(TAU_TO_STR(atom))}});
	const auto& c = t[0];
	TAU_TRY(auto x, bit_term<node>(c.child(0), b));
	TAU_TRY(auto y, bit_term<node>(c.child(1), b));
	auto f = [&]() -> std::optional<std::string> {
		switch (c.get_type()) {
		case tau::bf_eq:   return "(" + x + " <-> " + y + ")";
		case tau::bf_neq:  return "!(" + x + " <-> " + y + ")";
		case tau::bf_lt:   case tau::bf_ngteq: return "(!" + x + " & " + y + ")";
		case tau::bf_lteq: case tau::bf_ngt:   return "(!" + x + " | " + y + ")";
		case tau::bf_gt:   case tau::bf_nlteq: return "(" + x + " & !" + y + ")";
		case tau::bf_gteq: case tau::bf_nlt:   return "(" + x + " | !" + y + ")";
		default: return std::nullopt;
		}
	}();
	if (!f) return r.with_error(code::unsupported_operation,
		"the AIGER export takes comparisons of bits only",
		{{label::value, truncate_for_message(TAU_TO_STR(atom))}});
	return r.with_value(*f);
}

// The circuit with only the outputs named in `keep`, in their order, and
// each symbol that is a proposition of `stream_of` replaced by the name of
// its stream. The symbol table runs from the gates to the comment line `c`;
// every line after that one is a comment. After the kept outputs comes one
// that is always 0 for each stream of `free`.
inline result<std::string> keep_outputs(const std::string& aag,
	const std::set<std::string>& keep,
	const std::map<std::string, std::string>& stream_of = {},
	const std::set<std::string>& free = {})
{
	result<std::string> r;
	auto stream = [&stream_of](const std::string& p) {
		const auto it = stream_of.find(p);
		return it == stream_of.end() ? p : it->second;
	};
	std::istringstream in(aag);
	std::string header;
	std::getline(in, header);
	std::istringstream hs(header);
	std::string tag;
	size_t m, ni, nl, no, na;
	if (!(hs >> tag >> m >> ni >> nl >> no >> na) || tag != "aag")
		return r.with_error(code::solver_error,
			"ltlsynt printed no AIGER circuit",
			{{label::value, truncate_for_message(header)}});
	std::vector<std::string> lines;
	for (std::string l; std::getline(in, l); ) lines.push_back(l);
	// each count first on its own, so that their sum cannot wrap
	const size_t n = lines.size();
	if (ni > n || nl > n || no > n || na > n || n < ni + nl + no + na)
		return r.with_error(code::solver_error,
			"the AIGER circuit of ltlsynt is truncated");
	std::vector<std::string> outs(lines.begin() + (long)(ni + nl),
		lines.begin() + (long)(ni + nl + no));
	std::vector<std::string> names(no);
	std::vector<std::string> symbols, rest;
	bool comment = false;
	for (size_t k = ni + nl + no + na; k < lines.size(); ++k) {
		const std::string& l = lines[k];
		comment = comment || l == "c";
		if (comment || l.empty()
			|| (l[0] != 'i' && l[0] != 'l' && l[0] != 'o'))
		{
			rest.push_back(l);
			continue;
		}
		const size_t sp = l.find(' ');
		if (l[0] != 'o') {
			symbols.push_back(sp == std::string::npos ? l
				: l.substr(0, sp + 1) + stream(l.substr(sp + 1)));
			continue;
		}
		// `o<index> <name>`, the index one of the outputs
		const char* first = l.data() + 1;
		const char* last = l.data()
			+ (sp == std::string::npos ? l.size() : sp);
		size_t idx = 0;
		const auto [ptr, ec] = std::from_chars(first, last, idx);
		if (sp == std::string::npos || ec != std::errc{} || ptr != last
			|| idx >= no)
			return r.with_error(code::solver_error,
				"the AIGER circuit of ltlsynt has a malformed output symbol",
				{{label::value, truncate_for_message(l)}});
		names[idx] = stream(l.substr(sp + 1));
	}
	std::vector<size_t> kept;
	for (size_t k = 0; k < no; ++k) if (keep.contains(names[k])) kept.push_back(k);
	std::ostringstream out;
	out << "aag " << m << " " << ni << " " << nl << " "
		<< kept.size() + free.size() << " " << na << "\n";
	for (size_t k = 0; k < ni + nl; ++k) out << lines[k] << "\n";
	for (size_t k : kept) out << outs[k] << "\n";
	for (size_t k = 0; k < free.size(); ++k) out << "0\n";
	for (size_t k = ni + nl + no; k < ni + nl + no + na; ++k)
		out << lines[k] << "\n";
	for (const auto& s : symbols) out << s << "\n";
	for (size_t j = 0; j < kept.size(); ++j)
		out << "o" << j << " " << names[kept[j]] << "\n";
	for (size_t j = kept.size(); const auto& name : free)
		out << "o" << j++ << " " << name << "\n";
	for (const auto& s : rest) out << s << "\n";
	return r.with_value(out.str());
}

// ltlsynt's verified circuit for formula, or nullopt when it is
// unrealizable.
inline result<std::optional<std::string>> synthesize_aiger(
	const std::string& formula, const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	synthesis_options opts)
{
	result<std::optional<std::string>> r;
	opts.aiger = true;
	TAU_TRY(auto v, synthesize(formula, ins, outs, timeout_sec, opts));
	if (!v.realizable) return r.with_value(std::nullopt);
	return r.with_value(std::move(v.hoa));
}

// @p skel with each proposition of @p subst replaced by its value, in one
// pass. A value names streams, and a stream may spell another proposition
// of the skeleton (a stream named p1): replaced one proposition at a time,
// that name was replaced again.
inline std::string replace_propositions(const std::string& skel,
	const std::map<std::string, std::string>& subst)
{
	static const std::regex ident("[A-Za-z_][A-Za-z0-9_]*");
	std::string out;
	size_t last = 0;
	for (auto it = std::sregex_iterator(skel.begin(), skel.end(), ident);
		it != std::sregex_iterator(); ++it)
	{
		const size_t at = (size_t) it->position();
		out.append(skel, last, at - last);
		auto s = subst.find(it->str());
		out += s == subst.end() ? it->str() : s->second;
		last = at + (size_t) it->length();
	}
	out.append(skel, last, std::string::npos);
	return out;
}

// An error unless @p fm is a specification a circuit can follow, as far as its
// streams, its constants and the traces it is read over tell.
template <NodeType node>
result<void> takes_circuit(tref fm) {
	using tau = tree<node>;
	result<void> r;
	if (ltl_finite_semantics())
		return r.with_error(code::unsupported_operation,
			"a circuit follows a strategy over infinite traces, so it "
			"needs ltl-semantics infinite");
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (get_var_name<node>(v) == "u")
			return r.with_error(code::unsupported_operation,
				"the AIGER export does not take the update stream u");
		TAU_TRY(auto tname, get_ba_type_name<node>(find_ba_type<node>(v)));
		if (tname != ":bv[1]")
			return r.with_error(code::unsupported_operation,
				"the AIGER export takes bv[1] streams only",
				{{label::name, get_var_name<node>(v)},
				 {label::type_name, tname}});
	}
	return r.with_value();
}

// Writes @p n, a term or a comparison of a machine of the data game over bits,
// at the end of @p out as a formula over the bits @p bit_of names; false for
// one of another shape.
template <NodeType node>
result<bool> bit_formula(tref n, const std::function<size_t(tref)>& bit_of,
	hoa_label::expr& out)
{
	using tau = tree<node>;
	using hoa_label::kind;
	result<bool> r;
	const auto& t = tau::get(n);
	if (!t.has_child()) return r.with_value(false);
	auto add = [&out](kind k, size_t ap, size_t lhs, size_t rhs) {
		out.nodes.push_back({ k, ap, lhs, rhs });
		return out.nodes.size() - 1;
	};
	std::vector<size_t> of;
	const auto op = t[0].get_type();
	const bool two = op == tau::bf_and || op == tau::bf_eq
		|| op == tau::bf_neq || op == tau::wff_and;
	if (two || op == tau::bf_neg || op == tau::wff_neg) {
		if (t[0].children_size() != (two ? 2 : 1))
			return r.with_value(false);
		for (size_t i = 0; i < t[0].children_size(); ++i) {
			TAU_TRY(const bool known, bit_formula<node>(t[0].child(i),
				bit_of, out));
			if (!known) return r.with_value(false);
			of.push_back(out.nodes.size() - 1);
		}
	}
	switch (op) {
	case tau::variable:
		if (!tau::get(t.first()).child_is(tau::io_var))
			return r.with_value(false);
		add(kind::ap, bit_of(t.first()), 0, 0);
		break;
	case tau::bf_t: case tau::wff_t: add(kind::tt, 0, 0, 0); break;
	case tau::bf_f: case tau::wff_f: add(kind::ff, 0, 0, 0); break;
	case tau::ba_constant: {
		TAU_TRY(const bool zero, decide_zero(t));
		if (!zero) {
			TAU_TRY(const bool one, decide_one(t));
			if (!one) return r.with_value(false);
		}
		add(zero ? kind::ff : kind::tt, 0, 0, 0);
		break;
	}
	case tau::bf_neg: case tau::wff_neg: add(kind::neg, 0, of[0], 0); break;
	case tau::bf_and: case tau::wff_and:
		add(kind::conj, 0, of[0], of[1]);
		break;
	case tau::bf_eq: case tau::bf_neq: {
		// differ: one of them holds, and not both
		const size_t some = add(kind::disj, 0, of[0], of[1]);
		const size_t both = add(kind::conj, 0, of[0], of[1]);
		const size_t open = add(kind::neg, 0, both, 0);
		const size_t differ = add(kind::conj, 0, some, open);
		if (op == tau::bf_eq) add(kind::neg, 0, differ, 0);
		break;
	}
	default: return r.with_value(false);
	}
	return r.with_value(true);
}

// The strategy @p sol of the data game as a machine over the bits of its
// streams and those of @p fm, by name; nullopt when it is none.
template <NodeType node>
result<std::optional<bit_machine>> machine_over_bits(
	const ltl_aba_solution<node>& sol, tref fm)
{
	using tau = tree<node>;
	result<std::optional<bit_machine>> r;
	const auto none = [&] { return r.with_value(std::nullopt); };
	std::set<std::string> inputs, outputs;
	auto streams_of = [&](tref f) -> result<bool> {
		result<bool> r;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			TAU_TRY(auto tname, get_ba_type_name<node>(
				find_ba_type<node>(v)));
			if (tname != ":bv[1]") return r.with_value(false);
			(tau::get(v).is_input_variable() ? inputs : outputs).insert(
				get_var_name<node>(v));
		}
		return r.with_value(true);
	};
	TAU_TRY(bool of_bits, streams_of(fm));
	for (const auto& [atom, _] : sol.atoms) {
		if (!of_bits) return none();
		TAU_TRY(of_bits, streams_of(atom));
	}
	if (!of_bits) return none();
	bit_machine m;
	m.inputs.assign(inputs.begin(), inputs.end());
	m.outputs.assign(outputs.begin(), outputs.end());
	auto stream = [&](tref v) {
		const std::string& name = get_var_name<node>(v);
		const bool in = tau::get(v).is_input_variable();
		const auto& names = in ? m.inputs : m.outputs;
		return static_cast<size_t>(std::ranges::lower_bound(names, name)
			- names.begin()) + (in ? 0 : m.inputs.size());
	};
	std::map<bit_machine::bit, size_t> index;
	std::map<std::string, size_t> proposition;
	for (const auto& [atom, prop] : sol.atoms) {
		if (tau::get(atom).find_top([](tref n) {
			return is_child<node, tau::io_var>(n) && is_io_initial<node>(n);
		})) return none();
		hoa_label::expr e;
		TAU_TRY(const bool known, bit_formula<node>(atom, [&](tref v) {
			const bit_machine::bit x{ stream(v),
				static_cast<size_t>(get_io_var_shift<node>(v)) };
			auto [it, fresh] = index.emplace(x, m.bits.size());
			if (fresh) m.bits.push_back(x);
			return it->second;
		}, e));
		if (!known) return none();
		proposition.emplace(prop, m.propositions.size());
		m.propositions.push_back(std::move(e));
	}
	// a value before step 0 is the one the formula given for it holds for
	for (tref h : sol.history) {
		std::optional<bit_machine::bit> read;
		size_t reads = 0;
		hoa_label::expr e;
		TAU_TRY(const bool known, bit_formula<node>(h, [&](tref v) {
			++reads;
			if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
				read = bit_machine::bit{ stream(v), static_cast<size_t>(
					-static_cast<int64_t>(get_io_time_point<node>(v))) };
			return size_t{ 0 };
		}, e));
		if (!known || !read || reads != 1) return none();
		const auto holds = [&](bool x) {
			return hoa_label::eval(e, [x](size_t) { return x; }); };
		if (holds(true) == holds(false)) return none();
		m.before[*read] = holds(true);
	}
	// the propositions of a label are numbered by the automaton
	std::vector<hoa_label::expr> numbered;
	for (const auto& ap : sol.aut.aps) {
		const auto it = proposition.find(ap);
		if (it == proposition.end()) return none();
		numbered.push_back(m.propositions[it->second]);
	}
	m.propositions = std::move(numbered);
	m.initial = sol.aut.initial_state;
	for (const auto& edges : sol.aut.edges) {
		auto& to = m.states.emplace_back();
		for (const auto& e : edges) {
			auto l = hoa_label::read(e.guard_label);
			if (!l) return none();
			to.push_back({ std::move(*l), e.dst });
		}
	}
	return r.with_value(std::move(m));
}

// The strategy with a machine that the direct fixpoint route gives for @p fm,
// read as the game of `run` reads it (ltl_to_safety_formula_full); nullptr
// where the route gives none, and an error when it finds @p fm unrealizable.
template <NodeType node>
result<std::shared_ptr<ltl_aba_solution<node>>> route_machine(tref fm) {
	result<std::shared_ptr<ltl_aba_solution<node>>> r;
	// a circuit has no input that chooses the constants
	if (tree<node>::get(fm).find_top(is_uconst<node>))
		return r.with_value(nullptr);
	std::shared_ptr<data_game_strategy<node>> strategy;
	const machine_chooses_scope chooses;
	TAU_TRY(const fixpoint_verdict v, fixpoint_route_strategy<node>(
		inputs_before_start_as_outputs<node>(
			flatten_always_conjuncts<node>(fm)), strategy, true));
	if (v == fixpoint_verdict::unrealizable) return r.with_error(code::unsat,
		"the specification is unrealizable: there is no circuit");
	return r.with_value(strategy ? strategy->view : nullptr);
}

// The skeleton of a formula over the bits of its streams, with the names
// ltlsynt reads and the streams a controller drives.
struct bit_game {
	std::string formula;
	std::vector<std::string> ins, outs;
	/// the proposition of each stream (bits::props)
	std::map<std::string, std::string> props;
};

template <NodeType node>
result<bit_game> bit_game_of(tref fm) {
	using tau = tree<node>;
	result<bit_game> r;
	// fm is the formula `realizable` decides (api::bit_spec), read as
	// is_ltl_aba_realizable reads it: at step 0, with no implicit always,
	// so a formula with past operators only holds at its first step, as
	// `run` plays it.
	tref target = fm;
	ltl_aba_solution<node> partial;
	TAU_TRY(auto solved, solve_ltl_aba<node>(target, &partial));
	const auto& sol = solved ? *solved : partial;

	bits b;
	// bit formulas are exact, so the game needs none of the consistency
	// constraints and shift chains ltlsynt reads over atom propositions
	std::string skel = sol.game_skeleton.empty() ? sol.skeleton
		: sol.game_skeleton;
	std::set<std::string> atom_props;
	std::map<std::string, std::string> subst;
	for (const auto& [atom, prop] : sol.atoms) {
		TAU_TRY(auto f, bit_atom<node>(atom, b));
		atom_props.insert(prop);
		subst[prop] = "(" + f + ")";
	}
	// a proposition that is no atom, an output of the skeleton's own, gets
	// a name no stream spells, as the history bits do
	auto own = [](const std::string& p) { return "__s_" + p; };
	for (const auto& p : sol.output_props)
		if (!atom_props.contains(p)) subst[p] = own(p);
	skel = replace_propositions(skel, subst);
	for (const auto& p : sol.input_props)
		if (!atom_props.contains(p))
			return r.with_error(code::unsupported_operation,
				"the AIGER export does not take this specification: "
				"its skeleton has an input that is no stream",
				{{label::name, p}});
	// The constraints are appended to the skeleton once, not wrapped around
	// it one by one: a wrap copies the whole formula and nests it one
	// parenthesis deeper, which is quadratic for a long lookback.
	std::string constraints;
	for (const auto& [key, h] : b.history) {
		poll_limits();
		const auto& [name, k] = key;
		const std::string prev = k == 1 ? bits::quoted(b.prop(name))
			: b.history.at({ name, k - 1 });
		constraints += " & G(" + prev + " <-> X(" + h + "))";
	}
	for (const auto& [key, f] : b.fixed) {
		const auto& [name, k] = key;
		// X^k, grown by one letter a step, not by prepending
		std::string xs;
		for (int_t j = 0; j < k; ++j) poll_limits(), xs += 'X';
		constraints += " & " + xs + "(" + f + " <-> "
			+ bits::quoted(b.prop(name)) + ") & G(" + f + " <-> X(" + f
			+ "))";
	}
	skel = "(" + skel + ")" + constraints;
	bit_game g;
	g.formula = std::move(skel);
	for (const auto& a : b.inputs) g.ins.push_back(b.prop(a));
	std::set<std::string> outset;
	for (const auto& a : b.outputs) outset.insert(b.prop(a));
	for (const auto& [_, h] : b.history) outset.insert(h);
	for (const auto& [_, f] : b.fixed) outset.insert(f);
	for (const auto& p : sol.output_props)
		if (!atom_props.contains(p)) outset.insert(own(p));
	// a stream no atom reads is still an output of the circuit
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		const std::string name = get_var_name<node>(v);
		if (!tau::get(v).is_input_variable()) {
			outset.insert(b.prop(name));
		} else if (!b.inputs.contains(name))
			g.ins.push_back(b.prop(name)), b.inputs.insert(name);
	}
	g.outs.assign(outset.begin(), outset.end());
	g.props = std::move(b.props);
	return r.with_value(std::move(g));
}

// An error unless `realizable` gives, on the specification as written
// (@p written), the verdict ltlsynt gave on the bit game. The verdict is
// asked of the specification as written, not of the prepared formula of the
// game: that formula holds internal streams (the warm-up of a clause that
// keeps its later start), which the self-check of a realizable verdict
// refuses in a specification.
template <NodeType node>
result<bool> same_verdict(tref written, bool realizable) {
	result<bool> r;
	TAU_TRY(bool tau_real, api<node>::realizable(written));
	if (tau_real != realizable)
		return r.with_error(code::internal_error,
			"the AIGER export and `realizable` disagree on this "
			"specification; nothing is emitted",
			{{label::value, tau_real ? "realizable says T"
				: "realizable says F"}});
	if (!realizable) return r.with_error(code::unsat,
		"the specification is unrealizable: there is no circuit");
	return r.with_value(true);
}

// An AIGER circuit (ASCII `aag`) to play step by step: its inputs, latches,
// outputs and gates by literal, and the names its symbol table gives the
// inputs and outputs.
struct aig {
	struct latch { size_t lit, next; bool init; };
	size_t maxvar = 0;
	std::vector<size_t> inputs, outputs;
	std::vector<latch> latches;
	/// the gate of each variable an and gate defines: its two operands
	std::map<size_t, std::pair<size_t, size_t>> ands;
	std::vector<std::string> input_names, output_names;

	// The value of literal @p lit at the step whose inputs and latches
	// @p val holds (0 or 1; -1 not yet computed, 2 being computed), the
	// gates it reads computed on the way; nullopt for a gate that reads
	// itself.
	std::optional<bool> value(size_t lit, std::vector<signed char>& val)
		const
	{
		auto known = [&val](size_t v) { return val[v] == 0 || val[v] == 1; };
		std::vector<size_t> todo{ lit / 2 };
		while (!todo.empty()) {
			const size_t v = todo.back();
			if (known(v)) { todo.pop_back(); continue; }
			// every variable is an input, a latch or a gate (parse_aig)
			const auto& [a, b] = ands.at(v);
			if (known(a / 2) && known(b / 2)) {
				const bool x = (val[a / 2] != 0) != ((a & 1) != 0);
				const bool y = (val[b / 2] != 0) != ((b & 1) != 0);
				val[v] = static_cast<signed char>(x && y ? 1 : 0);
				todo.pop_back();
				continue;
			}
			// back at a gate whose operands are not all known: one of
			// them reads the gate itself
			if (val[v] == 2) return std::nullopt;
			val[v] = 2;
			if (!known(a / 2)) todo.push_back(a / 2);
			if (!known(b / 2)) todo.push_back(b / 2);
		}
		return (val[lit / 2] != 0) != ((lit & 1) != 0);
	}

	// The values of the outputs at one step, whose inputs @p bit gives by
	// name and whose latches @p state holds, which then holds those of the
	// next step; nullopt for a gate that reads itself.
	std::optional<std::vector<bool>> step(
		const std::map<std::string, bool>& bit, std::vector<bool>& state)
		const
	{
		std::vector<signed char> val(maxvar + 1, -1);
		val[0] = 0;
		for (size_t j = 0; j < inputs.size(); ++j)
			val[inputs[j] / 2] = static_cast<signed char>(
				bit.at(input_names[j]) ? 1 : 0);
		for (size_t j = 0; j < latches.size(); ++j)
			val[latches[j].lit / 2] = static_cast<signed char>(
				state[j] ? 1 : 0);
		std::vector<bool> outs;
		for (size_t o : outputs) {
			auto v = value(o, val);
			if (!v) return std::nullopt;
			outs.push_back(*v);
		}
		for (size_t j = 0; j < latches.size(); ++j) {
			auto v = value(latches[j].next, val);
			if (!v) return std::nullopt;
			state[j] = *v;
		}
		return outs;
	}
};

// The circuit of the text @p aag, as keep_outputs writes it; an error for a
// text that is no such circuit: a literal out of range, a variable defined
// twice or never, a latch without a reset value of 0 or 1, an input without
// a name. An output without a name has the empty one.
inline result<aig> parse_aig(const std::string& aag) {
	result<aig> r;
	auto bad = [&r](const std::string& why, const std::string& line)
		-> result<aig>
	{
		return r.with_error(code::solver_error,
			"the AIGER circuit cannot be played: " + why,
			{{label::value, truncate_for_message(line)}});
	};
	std::istringstream in(aag);
	std::string header;
	std::getline(in, header);
	std::istringstream hs(header);
	std::string tag;
	size_t ni, nl, no, na;
	aig c;
	if (!(hs >> tag >> c.maxvar >> ni >> nl >> no >> na) || tag != "aag")
		return bad("no header", header);
	// a variable is written in the text: so many more are no circuit of
	// it, and a vector of them would only exhaust the memory
	if (c.maxvar / 64 > aag.size())
		return bad("more variables than its text can define", header);
	std::vector<std::string> lines;
	for (std::string l; std::getline(in, l); ) lines.push_back(l);
	const size_t n = lines.size();
	if (ni > n || nl > n || no > n || na > n || n < ni + nl + no + na)
		return bad("it is truncated", header);
	// the variables an input, a latch or a gate defines
	std::vector<bool> defined(c.maxvar + 1, false);
	defined[0] = true;
	// the literals of line @p k, at least @p min and at most @p max of
	// them; nullopt for any other line
	auto fields = [&](size_t k, size_t min, size_t max)
		-> std::optional<std::vector<size_t>>
	{
		std::istringstream ls(lines[k]);
		std::vector<size_t> xs;
		for (std::string w; ls >> w; ) {
			size_t x = 0;
			const auto [ptr, ec] = std::from_chars(w.data(),
				w.data() + w.size(), x);
			if (ec != std::errc{} || ptr != w.data() + w.size()
				|| x / 2 > c.maxvar) return std::nullopt;
			xs.push_back(x);
		}
		if (xs.size() < min || xs.size() > max) return std::nullopt;
		return xs;
	};
	auto define = [&](size_t lit) {
		if (lit < 2 || lit % 2 != 0 || defined[lit / 2]) return false;
		defined[lit / 2] = true;
		return true;
	};
	size_t k = 0;
	for (size_t j = 0; j < ni; ++j, ++k) {
		auto xs = fields(k, 1, 1);
		if (!xs || !define((*xs)[0])) return bad("a bad input", lines[k]);
		c.inputs.push_back((*xs)[0]);
	}
	for (size_t j = 0; j < nl; ++j, ++k) {
		auto xs = fields(k, 2, 3);
		if (!xs || !define((*xs)[0]) || (xs->size() == 3 && (*xs)[2] > 1))
			return bad("a bad latch", lines[k]);
		c.latches.push_back({ (*xs)[0], (*xs)[1],
			xs->size() == 3 && (*xs)[2] == 1 });
	}
	for (size_t j = 0; j < no; ++j, ++k) {
		auto xs = fields(k, 1, 1);
		if (!xs) return bad("a bad output", lines[k]);
		c.outputs.push_back((*xs)[0]);
	}
	for (size_t j = 0; j < na; ++j, ++k) {
		auto xs = fields(k, 3, 3);
		if (!xs || !define((*xs)[0])) return bad("a bad gate", lines[k]);
		c.ands.emplace((*xs)[0] / 2, std::make_pair((*xs)[1], (*xs)[2]));
	}
	// every literal read reads a variable something defines
	auto reads_defined = [&defined](size_t lit) { return defined[lit / 2]; };
	for (const auto& l : c.latches)
		if (!reads_defined(l.next))
			return bad("a latch reads an undefined variable", header);
	for (size_t o : c.outputs)
		if (!reads_defined(o))
			return bad("an output reads an undefined variable", header);
	for (const auto& [v, g] : c.ands)
		if (!reads_defined(g.first) || !reads_defined(g.second))
			return bad("a gate reads an undefined variable", header);
	// the symbol table, up to the comment line `c`
	c.input_names.assign(ni, std::string());
	c.output_names.assign(no, std::string());
	for (; k < n && lines[k] != "c"; ++k) {
		const std::string& l = lines[k];
		const size_t sp = l.find(' ');
		if (l.empty() || (l[0] != 'i' && l[0] != 'o')
			|| sp == std::string::npos) continue;
		size_t idx = 0;
		const auto [ptr, ec] = std::from_chars(l.data() + 1, l.data() + sp,
			idx);
		if (ec != std::errc{} || ptr != l.data() + sp) continue;
		auto& names = l[0] == 'i' ? c.input_names : c.output_names;
		if (idx < names.size()) names[idx] = l.substr(sp + 1);
	}
	for (size_t j = 0; j < ni; ++j)
		if (c.input_names[j].empty())
			return bad("an input has no name", lines[j]);
	return r.with_value(std::move(c));
}

// An error unless the circuit @p aag, the text written to the file, keeps
// @p fm, the formula `realizable` decides, on the trace the self-check
// reads a run of `run` on (ltl_self_check_finding): for
// ltl_self_check_steps() steps, each input of a step 0 or 1, drawn with the
// self-check's seed, each output the circuit's, and each clause of @p fm
// read on the trace as the self-check reads it (first_violated_clause).
// ltlsynt verified its circuit against the formula of the bit game; this
// checks the circuit written against the specification. The streams of
// @p fm the circuit written does not output, internal ones that the
// export removes (keep_outputs), take the values of the outputs of
// @p whole, the circuit ltlsynt printed, whose propositions @p stream_of
// names by stream: the same gates on the same inputs. A violated clause
// names the step of a short prefix of the trace that violates it. Not
// checked where the self-check is not (self_check_applies).
template <NodeType node>
result<bool> circuit_keeps_spec(const std::string& aag,
	const std::string& whole,
	const std::map<std::string, std::string>& stream_of, tref fm)
{
	using tau = tree<node>;
	namespace sc = self_check_detail;
	result<bool> r;
	if (!self_check_applies<node>(fm)) return r.with_value(true);
	tref spec = fm;
	if (tau::get(spec).is(tau::spec))
		spec = tau::get(spec).find_top(is<node, tau::wff>);
	if (!spec) return r.with_value(true);
	TAU_TRY(auto c, parse_aig(aag));
	TAU_TRY(auto w, parse_aig(whole));
	for (auto* names : { &w.input_names, &w.output_names })
		for (auto& name : *names)
			if (auto it = stream_of.find(name); it != stream_of.end())
				name = it->second;
	// the streams of the formula: their types, and which are inputs
	std::map<std::string, size_t> types;
	std::set<std::string> in_streams;
	for (tref x : tau::get(spec).select_top(is_child<node, tau::io_var>)) {
		const std::string& name = get_var_name<node>(x);
		if (tau::get(x).is_input_variable()) in_streams.insert(name);
		if (const size_t tid = find_ba_type<node>(x); tid)
			types.emplace(name, tid);
	}
	// each input is drawn once a step, by name, in the order of the names
	std::set<std::string> drawn(in_streams);
	drawn.insert(c.input_names.begin(), c.input_names.end());
	drawn.insert(w.input_names.begin(), w.input_names.end());
	const std::set<std::string> written(c.output_names.begin(),
		c.output_names.end());
	// Each output of the formula is named exactly once by the circuit
	// written: an output with no value leaves its clauses open, which no
	// step would read as broken. (Bookkeeping streams, the start a clause
	// keeps (o__warmup) and those whose names start with `_`, are no outputs
	// of the circuit written, see aiger_of: they take their values from the
	// whole circuit, as below.)
	{
		std::map<std::string, size_t> named;
		for (const auto& name : c.output_names)
			if (!name.empty()) ++named[name];
		for (const auto& entry : named)
			if (entry.second > 1) return r.with_error(
				code::solver_error,
				"the AIGER circuit names the output "
				+ entry.first + " more than once; nothing is written");
		for (const auto& entry : types) {
			const std::string& name = entry.first;
			if (in_streams.contains(name)) continue;
			if (name.starts_with("_")
				|| is_reserved_stream_name(name)) continue;
			if (!written.contains(name)) return r.with_error(
				code::solver_error,
				"the AIGER circuit gives no value to the "
				"output " + name + "; nothing is written");
		}
	}
	const int_t steps = static_cast<int_t>(ltl_self_check_steps());
	std::mt19937 rng(0x5e1fc4ec);
	sc::trace<node> tr;
	// a value of an input is the one drawn for it
	auto put = [&](const std::string& name, int_t at, bool one) {
		if (auto t = types.find(name); t != types.end())
			tr.values[{ name, at }] = tau::geth(
				one ? tau::_1(t->second) : tau::_0(t->second));
	};
	std::vector<bool> state_c, state_w;
	for (const auto& l : c.latches) state_c.push_back(l.init);
	for (const auto& l : w.latches) state_w.push_back(l.init);
	for (int_t k = 0; k < steps; ++k) {
		poll_limits();
		std::map<std::string, bool> bit;
		for (const auto& name : drawn) {
			bit[name] = (rng() & 1) != 0;
			put(name, k, bit[name]);
		}
		auto outs_c = c.step(bit, state_c);
		auto outs_w = w.step(bit, state_w);
		if (!outs_c || !outs_w) return r.with_error(code::solver_error,
			"the AIGER circuit cannot be played: a gate reads "
			"itself");
		for (size_t j = 0; j < c.outputs.size(); ++j)
			if (!in_streams.contains(c.output_names[j]))
				put(c.output_names[j], k, (*outs_c)[j]);
		for (size_t j = 0; j < w.outputs.size(); ++j)
			if (!in_streams.contains(w.output_names[j])
				&& !written.contains(w.output_names[j]))
					put(w.output_names[j], k, (*outs_w)[j]);
	}
	tr.length = steps;
	fixpoint_trace_scope no_trace(false);
	sc::eval_memo memo;
	tref clause = sc::first_violated_clause<node>(spec, tr, memo);
	if (!clause) return r.with_value(true);
	// The step that breaks it: a short prefix of the trace that violates a
	// clause, as the whole trace does, and the clause that prefix violates.
	auto prefix_violated = [&](int_t length) {
		sc::trace<node> p;
		for (const auto& [key, v] : tr.values)
			if (key.second < length) p.values.emplace(key, v);
		p.length = length;
		sc::eval_memo m;
		return sc::first_violated_clause<node>(spec, p, m);
	};
	int_t lo = 0, hi = steps;
	while (hi - lo > 1) {
		const int_t mid = lo + (hi - lo) / 2;
		if (tref at = prefix_violated(mid)) {
			hi = mid;
			clause = at;
		} else lo = mid;
	}
	return r.with_error(code::solver_error,
		"the AIGER circuit violates the specification at step "
		+ std::to_string(hi - 1) + "; nothing is written",
		{{label::value, truncate_for_message(TAU_TO_STR(clause))}});
}

} // namespace aiger_detail

/**
 * @brief The AIGER circuit (ASCII, `aag`) of a controller for @p fm, the
 * formula `realizable` decides, whose streams are all bv[1]
 * (api::bit_spec), whose verdict `realizable` gives on @p written, the
 * specification as written (api::get_spec_as_written).
 *
 * The inputs and outputs of the circuit are the input and output streams,
 * by name. The circuit is a correct controller, not the one `run` executes:
 * where the strategy leaves an output free, `run` picks it per step and the
 * circuit fixes it.
 * @return The circuit; an error for a formula outside the fragment (a
 * non-bv[1] stream, an input at a fixed position after step 0 left in an
 * atom, the update stream, an atom that is
 * not a comparison of bits), for an unrealizable formula, when
 * ltlsynt's verdict on the circuit's formula differs from the one
 * `realizable` gives, and when the circuit, played on the traces of the
 * self-check (aiger_detail::circuit_keeps_spec), violates a clause of
 * @p fm.
 */
template <NodeType node>
result<std::string> aiger_of(tref fm, tref written) {
	using namespace aiger_detail;
	using tau = tree<node>;
	result<std::string> r;
	TAU_TRY_VOID(takes_circuit<node>(fm));
	std::optional<std::string> circuit;
	std::map<std::string, std::string> stream_of;
	TAU_TRY(const auto machine, route_machine<node>(fm));
	if (machine) {
		TAU_TRY(const auto over_bits, machine_over_bits<node>(*machine, fm));
		if (over_bits) circuit = machine_circuit(*over_bits);
	}
	if (!circuit) {
		TAU_TRY(auto g, bit_game_of<node>(fm));
		TAU_TRY(circuit, synthesize_aiger(g.formula, g.ins, g.outs,
			0, ltlsynt_options()));
		TAU_TRY(bool agreed, same_verdict<node>(written,
			circuit.has_value()));
		(void)agreed;
		for (const auto& [name, p] : g.props) stream_of.emplace(p, name);
	}
	// The outputs are the streams of the specification: an internal stream
	// of the prepared formula (the warm-up of a clause that keeps its later
	// start) stays a signal of the circuit, not an output of it.
	std::set<std::string> outputs;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		if (const std::string& name = get_var_name<node>(v);
			!tau::get(v).is_input_variable()
			&& !is_reserved_stream_name(name)) outputs.insert(name);
	// An output whose constraint the normalization dropped is in no formula
	// of the game, and no strategy gives it a signal: any value does, and the
	// circuit outputs 0, as `run` plays it.
	std::set<std::string> free;
	auto& ctx = *definitions<node>::instance().get_io_context();
	for (tref v : streams_as_written<node>(ctx, written)) {
		const std::string& name = get_var_name<node>(v);
		if (tau::get(v).is_input_variable() || outputs.contains(name)
			|| is_reserved_stream_name(name)) continue;
		size_t type = find_ba_type<node>(v);
		if (type == 0) type = ctx.type_of(v);
		// no type, its own or a declared one: no stream `run` writes
		if (type == 0) continue;
		TAU_TRY(auto type_name, get_ba_type_name<node>(type));
		if (type_name != ":bv[1]")
			return r.with_error(code::unsupported_operation,
				"the AIGER export takes bv[1] streams only",
				{{label::name, name}, {label::type_name, type_name}});
		free.insert(name);
	}
	TAU_TRY(auto kept, keep_outputs(*circuit, outputs, stream_of, free));
	// The circuit written, played on the self-check's traces: a strategy, or
	// the circuit ltlsynt verified, is not this text.
	TAU_TRY(bool keeps, circuit_keeps_spec<node>(kept, *circuit, stream_of,
		fm));
	(void)keeps;
	return r.with_value(std::move(kept));
}

/**
 * @brief The machine of the strategy the direct fixpoint route plays for
 * @p fm, else the Mealy machine ltlsynt synthesizes and verifies for its bit
 * game, written as @p written (see aiger_of), as a solution whose
 * atoms are the streams:
 * `x[t] = 1` for each stream x, whose proposition is the one of x in the
 * game (x's name, unless ltlsynt does not take it, see bits::props).
 *
 * The history copies and the bookkeeping of the bit game are propositions
 * of the machine only, so a table of the solution keeps them as its state.
 * Like the circuit, the machine is a controller of @p fm, not the strategy
 * `run` executes.
 * @return The solution; the errors of aiger_of, and an error when Spot
 * does not verify the machine.
 */
template <NodeType node>
result<ltl_aba_solution<node>> bit_machine_of(tref fm, tref written) {
	using tau = tree<node>;
	using namespace aiger_detail;
	result<ltl_aba_solution<node>> r;
	TAU_TRY_VOID(takes_circuit<node>(fm));
	TAU_TRY(const auto machine, route_machine<node>(fm));
	if (machine) return r.with_value(*machine);
	TAU_TRY(auto g, bit_game_of<node>(fm));
	auto opts = ltlsynt_options();
	opts.verify = true;
	TAU_TRY(auto v, synthesize(g.formula, g.ins, g.outs, 0, opts));
	TAU_TRY(bool agreed, same_verdict<node>(written, v.realizable));
	(void)agreed;
	ltl_aba_solution<node> sol;
	TAU_TRY(sol.aut, parse_hoa(v.hoa));
	std::set<std::string> seen;
	for (tref x : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		const std::string& name = get_var_name<node>(x);
		if (!seen.insert(name).second) continue;
		const size_t tid = find_ba_type<node>(x);
		const bool in = tau::get(x).is_input_variable();
		tref var = in
			? tau::build_in_var_at_t(build_var_name<node>(name), tid)
			: tau::build_out_var_at_t(build_var_name<node>(name), tid);
		const auto p = g.props.find(name);
		const std::string& prop = p == g.props.end() ? name : p->second;
		sol.atoms.emplace_back(tau::build_bf_eq(var,
			build_bf_t_type<node>(tid)), prop);
		(in ? sol.input_props : sol.output_props).push_back(prop);
	}
	return r.with_value(std::move(sol));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__AIGER_EXPORT_H__
