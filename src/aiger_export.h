// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// AIGER export of an LTL specification over bv[1] streams.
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
// output, so the circuit shipped is the one Spot checked. The same game
// gives the Mealy machine a table program plays (bit_machine_of).

#ifndef __IDNI__TAU__AIGER_EXPORT_H__
#define __IDNI__TAU__AIGER_EXPORT_H__

#include <charconv>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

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
// every line after that one is a comment.
inline result<std::string> keep_outputs(const std::string& aag,
	const std::set<std::string>& keep,
	const std::map<std::string, std::string>& stream_of = {})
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
	out << "aag " << m << " " << ni << " " << nl << " " << kept.size() << " "
		<< na << "\n";
	for (size_t k = 0; k < ni + nl; ++k) out << lines[k] << "\n";
	for (size_t k : kept) out << outs[k] << "\n";
	for (size_t k = ni + nl + no; k < ni + nl + no + na; ++k)
		out << lines[k] << "\n";
	for (const auto& s : symbols) out << s << "\n";
	for (size_t j = 0; j < kept.size(); ++j)
		out << "o" << j << " " << names[kept[j]] << "\n";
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

// The skeleton of a formula over the bits of its streams, with the names
// ltlsynt reads and the streams a controller drives.
struct bit_game {
	std::string formula;
	std::vector<std::string> ins, outs;
	/// the output streams, the outputs a controller keeps
	std::set<std::string> streams;
	/// the proposition of each stream (bits::props)
	std::map<std::string, std::string> props;
};

template <NodeType node>
result<bit_game> bit_game_of(tref fm) {
	using tau = tree<node>;
	result<bit_game> r;
	if (ltl_finite_semantics())
		return r.with_error(code::unsupported_operation,
			"a circuit follows a strategy over infinite traces, so it "
			"needs ltl-semantics infinite");
	if (has_ctl_star_operators<node>(fm))
		return r.with_error(code::unsupported_operation,
			"the AIGER export does not take CTL* operators: a circuit "
			"is one linear-time controller, and A/E quantify over its "
			"runs");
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
	// fm is the formula `realizable` decides (api::bit_spec). As
	// is_ltl_aba_realizable reads it, a formula with past operators only
	// holds at every step, which the normalizer does not write out for
	// it: read once, at its first step, `(o1[t]:bv[1] = 0) T
	// (o1[t]:bv[1] = 0)` gave the circuit o1 = 0, 1, 1, ... where `run`
	// gives 0 at every step, and both verdicts were T.
	tref target = fm;
	if (has_past_operators<node>(target) && !tau::get(target).find_top(
		is_future_temporal_quantifier<node>))
			target = always_of_bare_conjuncts<node>(target);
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
			g.streams.insert(name);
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
 * atom, a CTL* operator, the update stream, an atom that is
 * not a comparison of bits), for an unrealizable formula, and when
 * ltlsynt's verdict on the circuit's formula differs from the one
 * `realizable` gives.
 */
template <NodeType node>
result<std::string> aiger_of(tref fm, tref written) {
	using namespace aiger_detail;
	result<std::string> r;
	TAU_TRY(auto g, bit_game_of<node>(fm));
	TAU_TRY(auto circuit, synthesize_aiger(g.formula, g.ins, g.outs,
		0, ltlsynt_options()));
	TAU_TRY(bool agreed, same_verdict<node>(written, circuit.has_value()));
	(void)agreed;
	std::map<std::string, std::string> stream_of;
	for (const auto& [name, p] : g.props) stream_of.emplace(p, name);
	// The outputs are the streams of the specification: an internal stream
	// of the prepared formula (the warm-up of a clause that keeps its later
	// start) stays a signal of the circuit, not an output of it.
	std::set<std::string> outputs;
	for (const auto& name : g.streams)
		if (!is_reserved_stream_name(name)) outputs.insert(name);
	return keep_outputs(*circuit, outputs, stream_of);
}

/**
 * @brief The Mealy machine ltlsynt synthesizes and verifies for the bit
 * game of @p fm, written as @p written (see aiger_of), as a solution whose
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
