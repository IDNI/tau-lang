// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// `tau import-tlsf`: a TLSF basic specification (the SYNTCOMP format, no
// parameters) as a Tau specification over bv[1] streams.
//
// Each input and output of the TLSF file becomes a bv[1] console stream of
// the same name, a proposition `a` the atom `a[t]:bv[1] = 1` under a temporal
// operator and `a[0]:bv[1] = 1` outside one, since a TLSF formula is read at
// step 0, and `X φ` the formula φ read one step later (`a[t+1]` or `a[1]`).
// Each largest formula of such fixed steps is written under `always`, since
// Tau joins it to a temporal formula only as a conjunct.
// The sections combine as TLSF's Mealy semantics says:
//
//   INITIALLY -> (PRESET && ((G REQUIRE) -> (ASSUME -> ((G ASSERT) && GUARANTEE))))
//
// an empty section being true and left out, so a specification of
// guarantees only is a conjunction of clauses. Strict and Moore semantics
// are refused. Each error message starts with the line of the TLSF text it
// is about.

#ifndef __IDNI__TAU__TLSF_IMPORT_H__
#define __IDNI__TAU__TLSF_IMPORT_H__

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "tlsf_parser.generated.h"
#include "parse_tree_depth.h"
#include "tau_diagnostics.h"
#include "interpreter.h"

namespace idni::tau_lang {

namespace tlsf_detail {

using ptree = tlsf_parser::tree;
using nt = tlsf_parser_nonterminals;

inline size_t nt_of(tref n) { return ptree::get(n).get_nt(); }

inline trefs children(tref n) { return ptree::get(n).get_children(); }

// The children of n that are nonterminals of kind k, at any depth below
// nodes of other kinds.
inline void collect(tref n, size_t k, trefs& out) {
	for (tref c : children(n)) {
		if (ptree::get(c).is_t()) continue;
		if (nt_of(c) == k) out.push_back(c);
		else collect(c, k, out);
	}
}

// The text "line N: " that starts a message about the text at byte pos.
inline std::string on_line(const std::string& text, size_t pos) {
	pos = std::min(pos, text.size());
	return "line " + std::to_string(1 + std::count(text.begin(),
		text.begin() + static_cast<std::ptrdiff_t>(pos), '\n'))
		+ ": ";
}

// The same for the text of the node n, at its first byte.
inline std::string on_line(const std::string& text, tref n) {
	return on_line(text, ptree::get(n).value.second[0]);
}

// The message of a syntax error at byte loc of text: its line and column,
// and the character found there.
inline std::string syntax_error(const std::string& text, size_t loc) {
	if (loc > text.size()) loc = text.size();
	const size_t bol = text.rfind('\n', loc == 0 ? 0 : loc - 1);
	const size_t col = loc == 0 || bol == std::string::npos ? loc + 1
		: loc - bol;
	std::string at = on_line(text, loc);
	at.insert(at.size() - 2, ", column " + std::to_string(col));
	std::string found;
	if (loc == text.size()) found = "the end of the file";
	else if (text[loc] == '\n' || text[loc] == '\r')
		found = "the end of the line";
	else {
		// a UTF-8 character whole, not its first byte
		size_t n = 1;
		while (loc + n < text.size() && n < 4
			&& (static_cast<unsigned char>(text[loc + n]) & 0xC0) == 0x80)
			++n;
		found = "'" + text.substr(loc, n) + "'";
	}
	return at + "the file is not a TLSF basic specification: unexpected "
		+ found;
}

// Whether the formula n reads a signal.
inline bool reads_signal(tref n) {
	if (nt_of(n) == nt::ident) return true;
	for (tref c : children(n))
		if (!ptree::get(c).is_t() && reads_signal(c)) return true;
	return false;
}

// Whether the formula n holds an operator over time, X aside, which only
// reads a later step.
inline bool reads_over_time(tref n) {
	switch (nt_of(n)) {
	case nt::f_until: case nt::f_release: case nt::f_weak_until:
	case nt::f_always: case nt::f_sometimes: return true;
	default: break;
	}
	for (tref c : children(n))
		if (!ptree::get(c).is_t() && reads_over_time(c)) return true;
	return false;
}

// Whether c can stand in a TLSF name.
inline bool name_char(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

// The words of a TLSF file that are no names.
inline bool file_word(std::string_view s) {
	static const std::set<std::string_view> words{ "INFO", "TITLE",
		"DESCRIPTION", "SEMANTICS", "TARGET", "TAGS", "MAIN", "INPUTS",
		"OUTPUTS", "INITIALLY", "PRESET", "REQUIRE", "ASSUME",
		"ASSUMPTIONS", "ASSERT", "INVARIANTS", "GUARANTEE",
		"GUARANTEES" };
	return words.contains(s);
}

// The text with an `x` for each operator letter inside a longer name, at the
// same places. TLSF reads letters, digits and '_' side by side as one name,
// as the reference tool SyFCo does, but the grammar reads character by
// character and would find `is R eady` in `!isReady`. A word of operator
// letters X, G and F only (`GF a`) keeps them. Names and messages are taken
// from the text as written.
inline std::string with_whole_names(std::string text) {
	static constexpr std::string_view prefix = "XGF", letters = "XGFURW";
	for (size_t i = 0; i < text.size(); ) {
		if (!name_char(text[i])) { ++i; continue; }
		size_t e = i;
		while (e < text.size() && name_char(text[e])) ++e;
		const std::string_view word(text.data() + i, e - i);
		if (word.size() > 1 && !file_word(word)
			&& word.find_first_not_of(prefix) != std::string_view::npos)
				for (size_t k = i; k < e; ++k)
					if (letters.find(text[k]) != std::string_view::npos)
						text[k] = 'x';
		i = e;
	}
	return text;
}

// The byte of an operator letter U, R or W that touches a name at pos, where
// the text stops being a formula: at the end of the name before pos (`aU b`)
// or at the start of the one at pos (`a Ub`); text.size() when there is none.
// The letter belongs to the name, so neither is an until of a and b.
inline size_t glued_operator(const std::string& text, size_t pos) {
	auto letter = [&](size_t p) {
		return text[p] == 'U' || text[p] == 'R' || text[p] == 'W';
	};
	auto space = [&](size_t p) {
		return std::isspace(static_cast<unsigned char>(text[p])) != 0;
	};
	size_t e = pos = std::min(pos, text.size());
	while (e > 0 && space(e - 1)) --e;
	while (pos < text.size() && space(pos)) ++pos;
	// an operand has to stand on the other side of the letter
	if (e == 0 || pos == text.size()) return text.size();
	if (e >= 2 && letter(e - 1) && name_char(text[e - 2])
		&& (name_char(text[pos]) || text[pos] == '('
			|| text[pos] == '!')) return e - 1;
	if (pos + 1 < text.size() && letter(pos) && name_char(text[pos + 1])
		&& (name_char(text[e - 1]) || text[e - 1] == ')')) return pos;
	return text.size();
}

// The message about the operator letter at byte g that touches a name.
inline std::string glued_message(const std::string& text, size_t g) {
	const size_t bol = g == 0 ? std::string::npos : text.rfind('\n', g - 1);
	std::string at = on_line(text, g);
	at.insert(at.size() - 2, ", column "
		+ std::to_string(bol == std::string::npos ? g + 1 : g - bol));
	return at + "the operator " + text[g] + " touches a name, and TLSF reads "
		"letters and digits side by side as one name";
}

// The TLSF sign of a binary operator, nullptr for any other node kind.
inline const char* binary_sign(size_t k) {
	switch (k) {
	case nt::f_equiv: return "<->";
	case nt::f_imply: return "->";
	case nt::f_or: return "||";
	case nt::f_and: return "&&";
	case nt::f_until: return "U";
	case nt::f_release: return "R";
	case nt::f_weak_until: return "W";
	default: return nullptr;
	}
}

// The binary operator node of the operand n when n is written without
// parentheses, nullptr when n has parentheses or no binary operator on top.
inline tref open_binary(tref n) {
	while (!binary_sign(nt_of(n))) {
		const size_t k = nt_of(n);
		if (k != nt::fm && k != nt::imp && k != nt::disj
			&& k != nt::conj && k != nt::temp) return nullptr;
		tref next = nullptr;
		for (tref c : children(n))
			if (!ptree::get(c).is_t()) { next = c; break; }
		if (!next) return nullptr;
		n = next;
	}
	return n;
}

// Whether TLSF groups the operator `outer` and the operator `inner` of its
// left or right operand, written without parentheses, the other way round.
// In TLSF the binary operators bind, tightest first, as && || (-> <->) W U R,
// with -> and <-> on one level; all but &&, || and R group to the right. Here
// U, R and W bind tightest, the usual order of temporal logic.
inline bool grouped_otherwise(size_t outer, size_t inner, bool left) {
	auto temporal = [](size_t k) { return k == nt::f_until
		|| k == nt::f_release || k == nt::f_weak_until; };
	if (!temporal(inner)) return outer == nt::f_equiv
		&& inner == nt::f_imply && left;
	if (!temporal(outer)) return true;
	auto level = [](size_t k) {
		return k == nt::f_weak_until ? 0 : k == nt::f_until ? 1 : 2; };
	return level(inner) > level(outer)
		|| (outer == nt::f_release && inner == nt::f_release);
}

// The name of the identifier n as the text writes it.
inline std::string ident_of(const std::string& text, tref n) {
	trefs names;
	if (nt_of(n) == nt::name) names.push_back(n);
	else collect(n, nt::name, names);
	if (names.empty()) return {};
	const size_t from = ptree::get(names[0]).value.second[0];
	const size_t to = ptree::get(names[0]).value.second[1];
	return text.substr(from, to - from);
}

struct converter {
	std::set<std::string> inputs, outputs;
	// the TLSF text, for the line of a message
	const std::string* text = nullptr;
	// set while the formula of fixed steps under construction has its
	// `always`
	bool fixed = false;
	// The text of n read `ahead` steps later, under a temporal operator
	// when `temporal`. Tau joins a formula of fixed steps to a temporal one
	// only as a conjunct, so outside a temporal operator each largest
	// formula that reads signals at fixed steps only is written under
	// `always`, which says the same of a formula with one value for the
	// whole run.
	result<std::string> fm(tref n, int_t ahead, bool temporal) {
		result<std::string> r;
		if (!temporal && !fixed && reads_signal(n)
			&& !reads_over_time(n))
		{
			fixed = true;
			auto s = fm(n, ahead, false);
			fixed = false;
			if (!s.has_value()) return s;
			return r.with_value("(always " + s.value() + ")");
		}
		auto sub = [&](size_t i, int_t a, bool tm) -> result<std::string> {
			trefs fs;
			for (tref c : children(n)) if (!ptree::get(c).is_t())
				fs.push_back(c);
			if (i >= fs.size()) {
				result<std::string> e;
				return e.with_error(code::parse_error,
					on_line(*text, n) + "a TLSF formula is incomplete");
			}
			return fm(fs[i], a, tm);
		};
		auto bin = [&](const char* op, bool tm) -> result<std::string> {
			result<std::string> r;
			TAU_TRY(auto a, sub(0, ahead, tm));
			TAU_TRY(auto b, sub(1, ahead, tm));
			return r.with_value("(" + a + " " + op + " " + b + ")");
		};
		auto un = [&](const char* op, bool tm) -> result<std::string> {
			result<std::string> r;
			TAU_TRY(auto a, sub(0, ahead, tm));
			return r.with_value("(" + std::string(op) + " " + a + ")");
		};
		if (const char* sign = binary_sign(nt_of(n))) {
			bool left = true;
			for (tref c : children(n)) if (!ptree::get(c).is_t()) {
				tref o = open_binary(c);
				if (o && grouped_otherwise(nt_of(n), nt_of(o), left))
					return r.with_error(code::parse_error,
						on_line(*text, o) + "the operators "
						+ sign + " and " + binary_sign(nt_of(o))
						+ " stand side by side without parentheses, "
						"and TLSF groups them otherwise than usual: "
						"U, R and W bind weaker there than any other "
						"operator, and -> and <-> bind alike; write "
						"the parentheses");
				left = false;
			}
		}
		switch (nt_of(n)) {
		case nt::fm: case nt::imp: case nt::disj: case nt::conj:
		case nt::temp: case nt::unary: return sub(0, ahead, temporal);
		case nt::f_equiv: return bin("<->", temporal);
		case nt::f_imply: return bin("->", temporal);
		case nt::f_or: return bin("||", temporal);
		case nt::f_and: return bin("&&", temporal);
		case nt::f_until: return bin("U", true);
		case nt::f_release: return bin("R", true);
		case nt::f_weak_until: return bin("W", true);
		case nt::f_not: return un("!", temporal);
		case nt::f_always: return un("always", true);
		case nt::f_sometimes: return un("sometimes", true);
		case nt::f_next: return sub(0, ahead + 1, temporal);
		case nt::f_true: return r.with_value("T");
		case nt::f_false: return r.with_value("F");
		case nt::ident: {
			const std::string a = ident_of(*text, n);
			if (!inputs.contains(a) && !outputs.contains(a))
				return r.with_error(code::parse_error,
					on_line(*text, n) + "signal " + a + " is not "
					"declared: the TLSF formula names a signal that is "
					"neither an input nor an output",
					{{label::name, a}});
			const std::string at = !temporal ? std::to_string(ahead)
				: ahead ? "t+" + std::to_string(ahead) : "t";
			return r.with_value("(" + a + "[" + at + "]:bv[1] = 1)");
		}
		default: break;
		}
		return sub(0, ahead, temporal);
	}
};

// The names Tau reads as operators or constants, which a stream cannot take.
inline bool reserved(const std::string& s) {
	static const std::set<std::string> words{ "T", "F", "G", "U", "R", "W",
		"S", "O", "H", "always", "sometimes", "once",
		"historically", "until", "since", "trigger", "release", "ex", "all",
		"this", "u" };
	return words.contains(s);
}

// Whether Tau reads the name as a prefix operator applied to the rest of it:
// `Go[t]` is `G o[t]` there.
inline bool read_as_operator(const std::string& s) {
	return s.size() > 1 && std::string_view("GFOH").find(s[0])
		!= std::string_view::npos;
}

// Whether the name starts with a word Tau reads as a prefix operator, with or
// without a space after it: `oncereq[t]` is `once req[t]` there.
inline bool starts_with_operator_word(const std::string& s) {
	static const char* words[] = { "always", "sometimes", "once",
		"historically" };
	for (const char* w : words)
		if (s.size() > std::string_view(w).size()
			&& s.starts_with(w)) return true;
	return false;
}

} // namespace tlsf_detail

/**
 * @brief The Tau specification of the TLSF basic specification @p text.
 * @return The specification text, with a stream definition per signal; an
 * error for text that is not TLSF basic, for strict or Moore semantics, for
 * a signal whose name Tau reads as an operator, or as one in front of the
 * rest of the name (G, F, O, H, A, E, always, sometimes, once, historically),
 * or keeps for its own streams (is_reserved_stream_name), for a signal
 * declared both as an input and as an output, for an operator letter U,
 * R or W that touches a name on one side (`aU b`, `a Ub`), which TLSF reads
 * as part of the name, for operators side by side without parentheses that
 * TLSF groups otherwise than Tau (`a -> b U c`), and for a formula whose
 * parse tree has more than parse_tree_max_depth() levels on the calling
 * thread.
 */
inline result<std::string> tlsf_to_tau(const std::string& text) {
	using namespace tlsf_detail;
	result<std::string> r;
	const std::string whole = with_whole_names(text);
	auto parsed = tlsf_parser::instance().parse(whole.c_str(), whole.size());
	if (!parsed.found) {
		const size_t loc = parsed.parse_error.loc;
		if (loc == SIZE_MAX) return r.with_error(code::parse_error,
			"the file is not a TLSF basic specification");
		if (const size_t g = glued_operator(text, loc); g < text.size())
			return r.with_error(code::parse_error, glued_message(text, g));
		return r.with_error(code::parse_error, syntax_error(text, loc));
	}
	// the parser shapes the tree with a stack frame per level: a formula
	// nested deeper than the levels of the unshaped tree that the stack
	// this thread has left shapes is refused, at the line where its
	// nesting passes the limit, before it overflows the stack
	tref raw = parsed.get_bintree();
	const size_t max_depth = parse_tree_max_depth();
	if (tref deep = parse_tree_node_beyond_depth<tlsf_parser>(raw,
		max_depth))
			return r.with_error(code::parse_error, on_line(text, deep)
				+ "the TLSF file is too deep to be read: its parse "
				"tree has more than "
				+ std::to_string(max_depth) + " levels "
				"(nesting, and long runs such as a comment, a string "
				"or a chain of one operator, count toward the limit)");
	tref root = parsed.get_shaped_tree2(raw);
	// the first in the text of an unknown section and a signal or a
	// formula without its ';', at the end of a section or before another
	{
		trefs bad;
		for (size_t k : { static_cast<size_t>(nt::unknown_section),
				static_cast<size_t>(nt::bare_signal),
				static_cast<size_t>(nt::last_fm),
				static_cast<size_t>(nt::bare_fm) })
			collect(root, k, bad);
		auto start = [](tref n) { return ptree::get(n).value.second[0]; };
		if (!bad.empty()) {
			tref b = *std::min_element(bad.begin(), bad.end(),
				[&](tref x, tref y) { return start(x) < start(y); });
			if (nt_of(b) == nt::unknown_section) {
				const std::string a = ident_of(text, b);
				return r.with_error(code::parse_error, on_line(text, b)
					+ "unknown section " + a + ": the MAIN of TLSF "
					"basic has INPUTS, OUTPUTS, INITIALLY, PRESET, "
					"REQUIRE, ASSUME, ASSERT and GUARANTEE",
					{{label::name, a}});
			}
			// the line of its end, where the ';' is missing
			const size_t end = ptree::get(b).value.second[1];
			const std::string at = on_line(text, end == 0 ? 0 : end - 1);
			if (nt_of(b) == nt::bare_signal) {
				const std::string a = ident_of(text, b);
				return r.with_error(code::parse_error,
					at + "missing ';' after the signal " + a,
					{{label::name, a}});
			}
			if (nt_of(b) == nt::bare_fm) {
				// `aU b` or `a Ub` in a block also reads as two formulas
				// without their ';': an operator letter glued to a name
				// at the gap is the error named, not a missing ';'
				if (const size_t g = glued_operator(text, end);
					g < text.size()) return r.with_error(
						code::parse_error, glued_message(text, g));
				return r.with_error(code::parse_error,
					at + "missing ';' between two formulas");
			}
			return r.with_error(code::parse_error,
				at + "missing ';' after the last formula of a section");
		}
	}
	trefs sems;
	collect(root, nt::semantics, sems);
	for (tref s : sems) {
		trefs ids;
		collect(s, nt::ident, ids);
		for (tref i : ids) if (ident_of(text, i) != "Mealy")
			return r.with_error(code::unsupported_operation,
				on_line(text, i)
				+ "tau imports TLSF with Mealy semantics only",
				{{label::value, ident_of(text, i)}});
	}
	// SEMANTICS and TARGET are independent: a Mealy specification can ask
	// for a Moore implementation, whose output cannot see the current input
	trefs targets;
	collect(root, nt::target, targets);
	for (tref t : targets) {
		trefs ids;
		collect(t, nt::ident, ids);
		for (tref i : ids) if (ident_of(text, i) != "Mealy")
			return r.with_error(code::unsupported_operation,
				on_line(text, i)
				+ "tau imports TLSF with a Mealy target only",
				{{label::value, ident_of(text, i)}});
	}
	converter cv;
	cv.text = &text;
	// the first declaration of each output, for the line of a message
	std::map<std::string, tref> output_at;
	auto signals = [&](size_t kind, std::set<std::string>& into,
		std::map<std::string, tref>* at) -> result<void>
	{
		result<void> rv;
		trefs secs;
		collect(root, kind, secs);
		for (tref sec : secs) {
			trefs ids;
			collect(sec, nt::ident, ids);
			for (tref i : ids) {
				const std::string a = ident_of(text, i);
				const std::string ln = on_line(text, i);
				if (reserved(a)) return rv.with_error(
					code::unsupported_operation,
					ln + "a TLSF signal is named like a Tau operator",
					{{label::name, a}});
				if (read_as_operator(a)) return rv.with_error(
					code::unsupported_operation,
					ln + "a TLSF signal starts with a letter that Tau reads "
					"as an operator (G, F, O or H) before the rest "
					"of the name; rename the signal",
					{{label::name, a}});
				if (starts_with_operator_word(a)) return rv.with_error(
					code::unsupported_operation,
					ln + "a TLSF signal starts with a word that Tau reads as "
					"an operator (always, sometimes, once or historically) "
					"before the rest of the name; rename the signal",
					{{label::name, a}});
				if (is_reserved_stream_name(a)) return rv.with_error(
					code::unsupported_operation,
					ln + "a TLSF signal bears a name Tau keeps for its own "
					"streams; rename the signal", {{label::name, a}});
				into.insert(a);
				if (at) at->emplace(a, i);
			}
		}
		return rv;
	};
	TAU_TRY_VOID(signals(nt::inputs, cv.inputs, nullptr));
	TAU_TRY_VOID(signals(nt::outputs, cv.outputs, &output_at));
	// TLSF declares the inputs and the outputs as two disjoint sets
	for (const auto& a : cv.outputs)
		if (cv.inputs.contains(a)) return r.with_error(code::parse_error,
			on_line(text, output_at.at(a)) + "a TLSF signal is declared both as an input and as an "
			"output", {{label::name, a}});
	// the formulas of the sections of `kind`, read under `always` when
	// `temporal`
	auto section = [&](size_t kind, bool temporal)
		-> result<std::vector<std::string>>
	{
		result<std::vector<std::string>> r;
		trefs secs, fms;
		collect(root, kind, secs);
		for (tref sec : secs) collect(sec, nt::fm, fms);
		std::vector<std::string> out;
		for (tref f : fms) {
			TAU_TRY(auto s, cv.fm(f, 0, temporal));
			out.push_back(s);
		}
		return r.with_value(std::move(out));
	};
	auto conj = [](const std::vector<std::string>& fs) {
		std::string out;
		for (const auto& f : fs) out += (out.empty() ? "" : " && ") + f;
		return fs.size() == 1 ? out : "(" + out + ")";
	};
	TAU_TRY(auto initially, section(nt::initially, false));
	TAU_TRY(auto preset, section(nt::preset, false));
	TAU_TRY(auto require, section(nt::require, true));
	TAU_TRY(auto assume, section(nt::assume, false));
	TAU_TRY(auto assert_, section(nt::assert, true));
	TAU_TRY(auto guarantee, section(nt::guarantee, false));
	std::vector<std::string> goal;
	if (!assert_.empty()) goal.push_back("(always " + conj(assert_) + ")");
	goal.insert(goal.end(), guarantee.begin(), guarantee.end());
	if (goal.empty()) goal.push_back("T");
	if (!assume.empty()) goal = { "(" + conj(assume) + " -> " + conj(goal) + ")" };
	if (!require.empty())
		goal = { "((always " + conj(require) + ") -> " + conj(goal) + ")" };
	goal.insert(goal.begin(), preset.begin(), preset.end());
	std::string main;
	for (const auto& g : goal) main += (main.empty() ? "" : " && ") + g;
	if (!initially.empty())
		main = conj(initially) + " -> (" + main + ")";
	std::string spec;
	for (const auto& a : cv.inputs) spec += a + " : bv[1] := in console.\n";
	for (const auto& a : cv.outputs) spec += a + " : bv[1] := out console.\n";
	spec += main + "\n";
	return r.with_value(spec);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TLSF_IMPORT_H__
