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
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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

// The outermost matches in text order. Sections and syntax errors are
// outside formulas, so a search for them can skip even a very deep formula.
// Repeated sections append to the same list. Stop at the first syntax error.
inline tref collect(tref n, std::map<size_t, trefs>& sections,
	trefs* into = nullptr)
{
	for (tref c : ptree::get(n).children()) {
		if (ptree::get(c).is_t()) continue;
		const size_t k = nt_of(c);
		auto* items = into;
		switch (k) {
		case nt::unknown_section: case nt::bare_signal:
		case nt::last_fm: case nt::bare_fm:
			return c;
		case nt::semantics: case nt::target: case nt::inputs: case nt::outputs:
		case nt::initially: case nt::preset: case nt::require:
		case nt::assume: case nt::assert: case nt::guarantee:
			items = &sections[k];
			break;
		case nt::ident: case nt::fm:
			if (items) items->push_back(c);
			continue;
		}
		if (tref bad = collect(c, sections, items)) return bad;
	}
	return nullptr;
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

inline std::string at_column(const std::string& text, size_t pos) {
	const auto bol = pos ? text.rfind('\n', pos - 1) : std::string::npos;
	auto at = on_line(text, pos);
	at.insert(at.size() - 2, ", column "
		+ std::to_string(bol == std::string::npos ? pos + 1 : pos - bol));
	return at;
}

// The message of a syntax error at byte loc of text.
inline std::string syntax_error(const std::string& text, size_t loc) {
	loc = std::min(loc, text.size());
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
	return at_column(text, loc)
		+ "the file is not a TLSF basic specification: unexpected "
		+ found;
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
	return at_column(text, g) + "the operator " + text[g]
		+ " touches a name, and TLSF reads letters and digits side by side as one name";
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

inline bool temporal_binary(size_t k) {
	return k == nt::f_until || k == nt::f_release || k == nt::f_weak_until;
}

// Whether TLSF groups the operator `outer` and the operator `inner` of its
// left or right operand, written without parentheses, the other way round.
// In TLSF the binary operators bind, tightest first, as && || (-> <->) W U R,
// with -> and <-> on one level; all but &&, || and R group to the right. Here
// U, R and W bind tightest, the usual order of temporal logic.
inline bool grouped_otherwise(size_t outer, size_t inner, bool left) {
	if (!temporal_binary(inner)) return outer == nt::f_equiv
		&& inner == nt::f_imply && left;
	if (!temporal_binary(outer)) return true;
	auto level = [](size_t k) {
		return k == nt::f_weak_until ? 0 : k == nt::f_until ? 1 : 2; };
	return level(inner) > level(outer)
		|| (outer == nt::f_release && inner == nt::f_release);
}

// The name of the identifier n as the text writes it.
// An unknown section starts with other_name. A bare_signal is just its ident.
inline std::string ident_of(const std::string& text, tref n) {
	if (nt_of(n) == nt::unknown_section) n = ptree::get(n).first_tree().get();
	const auto& range = ptree::get(n).value.second;
	return text.substr(range[0], range[1] - range[0]);
}

// A fixed-step formula has one value for the whole run. Tau only joins
// it directly to a temporal formula as a conjunct. Wrap the largest such
// formula in always where it meets a temporal sibling or ends a clause.
struct formula {
	enum scope { constant, fixed, temporal };
	std::string text;
	scope reads;

	void finish() {
		if (reads == fixed) text = "(always " + std::move(text) + ")";
	}
};

struct converter {
	const std::string& text;
	std::set<std::string> inputs;
	std::map<std::string, tref> outputs; // first declaration for diagnostics

	// The formula n read `ahead` steps later, at the time t when `temporal`
	// and at a fixed step otherwise.
	result<formula> fm(tref n, int_t ahead, bool temporal) const {
		result<formula> r;
		const size_t k = nt_of(n);
		if (k == nt::f_true || k == nt::f_false)
			return r.with_value(formula{ k == nt::f_true ? "T" : "F",
				temporal ? formula::temporal : formula::constant });
		if (k == nt::ident) {
			const auto a = ident_of(text, n);
			if (!inputs.contains(a) && !outputs.contains(a))
				return r.with_error(code::parse_error,
					on_line(text, n) + "signal " + a + " is not "
					"declared: the TLSF formula names a signal that is "
					"neither an input nor an output", {{label::name, a}});
			const std::string at = !temporal ? std::to_string(ahead)
				: ahead ? "t+" + std::to_string(ahead) : "t";
			return r.with_value(formula{ "(" + a + "[" + at + "]:bv[1] = 1)",
				temporal ? formula::temporal : formula::fixed });
		}

		auto args = children(n);
		std::erase_if(args, [](tref c) { return ptree::get(c).is_t(); });
		const char* sign = binary_sign(k);
		if (sign) for (size_t i = 0; i < args.size(); ++i) {
			tref o = open_binary(args[i]);
			if (o && grouped_otherwise(k, nt_of(o), i == 0))
				return r.with_error(code::parse_error,
					on_line(text, o) + "the operators "
					+ sign + " and " + binary_sign(nt_of(o))
					+ " stand side by side without parentheses, "
					"and TLSF groups them otherwise than usual: "
					"U, R and W bind weaker there than any other "
					"operator, and -> and <-> bind alike; write "
					"the parentheses");
		}
		if (args.empty() || (sign && args.size() < 2))
			return r.with_error(code::parse_error,
				on_line(text, n) + "a TLSF formula is incomplete");
		// X only changes the offset. G, F, U, R and W bind the time t.
		if (k == nt::f_next) ++ahead;
		temporal = temporal || temporal_binary(k) || k == nt::f_always
			|| k == nt::f_sometimes;
		const char* prefix = k == nt::f_not ? "!" : k == nt::f_always
			? "always" : k == nt::f_sometimes ? "sometimes" : nullptr;
		if (!sign && !prefix) return fm(args[0], ahead, temporal);
		TAU_TRY(auto a, fm(args[0], ahead, temporal));
		if (prefix) {
			a.text = "(" + std::string(prefix) + " " + std::move(a.text) + ")";
			return r.with_value(std::move(a));
		}
		TAU_TRY(auto b, fm(args[1], ahead, temporal));
		const auto reads = std::max(a.reads, b.reads);
		if (reads == formula::temporal) {
			a.finish();
			b.finish();
		}
		return r.with_value(formula{
			"(" + std::move(a.text) + " " + sign + " " + b.text + ")", reads });
	}
};

// Go[t] and oncereq[t] would read as G o[t] and once req[t].
inline const char* invalid_signal(const std::string& s) {
	static const std::set<std::string_view> words{ "T", "F", "G", "U", "R", "W",
		"S", "O", "H", "always", "sometimes", "once",
		"historically", "until", "since", "trigger", "release", "ex", "all",
		"this", "u" };
	if (words.contains(s)) return "a TLSF signal is named like a Tau operator";
	if (s.size() > 1 && std::string_view("GFOH").find(s[0]) != std::string_view::npos)
		return "a TLSF signal starts with a letter that Tau reads "
			"as an operator (G, F, O or H) before the rest "
			"of the name; rename the signal";
	for (const char* op : { "always", "sometimes", "once", "historically" })
		if (s.starts_with(op))
			return "a TLSF signal starts with a word that Tau reads as "
				"an operator (always, sometimes, once or historically) "
				"before the rest of the name; rename the signal";
	if (is_reserved_stream_name(s))
		return "a TLSF signal bears a name Tau keeps for its own "
			"streams; rename the signal";
	return nullptr;
}

} // namespace tlsf_detail

/**
 * @brief The Tau specification of the TLSF basic specification @p text.
 * @return The specification text, with a stream definition per signal; an
 * error for text that is not TLSF basic, for strict or Moore semantics, for
 * a signal whose name Tau reads as an operator, or as one in front of the
 * rest of the name (G, F, O, H, always, sometimes, once, historically),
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
	std::map<size_t, trefs> sections;
	// the first in the text of an unknown section and a signal or a
	// formula without its ';', at the end of a section or before another
	if (tref b = collect(parsed.get_shaped_tree2(raw), sections)) {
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
	// SEMANTICS and TARGET are independent. A Moore implementation
	// cannot see the current input even for a Mealy specification.
	constexpr size_t info[] = { nt::semantics, nt::target };
	for (size_t kind : info)
		for (tref i : sections[kind]) {
			const auto a = ident_of(text, i);
			if (a != "Mealy") return r.with_error(code::unsupported_operation,
				on_line(text, i) + (kind == nt::semantics
					? "tau imports TLSF with Mealy semantics only"
					: "tau imports TLSF with a Mealy target only"),
				{{label::value, a}});
		}

	converter cv{ text, {}, {} };
	constexpr size_t declarations[] = { nt::inputs, nt::outputs };
	for (size_t kind : declarations)
		for (tref i : sections[kind]) {
			const auto a = ident_of(text, i);
			if (auto why = invalid_signal(a))
				return r.with_error(code::unsupported_operation,
					on_line(text, i) + why, {{label::name, a}});
			if (kind == nt::inputs) cv.inputs.insert(a);
			else cv.outputs.emplace(a, i);
		}
	// TLSF declares the inputs and the outputs as two disjoint sets.
	for (const auto& [a, at] : cv.outputs)
		if (cv.inputs.contains(a)) return r.with_error(code::parse_error,
			on_line(text, at) + "a TLSF signal is declared both as an input and as an "
			"output", {{label::name, a}});
	// the formulas of the sections of `kind`, read under `always` when
	// `temporal`
	auto section = [&](size_t kind, bool temporal)
		-> result<std::vector<std::string>>
	{
		result<std::vector<std::string>> r;
		std::vector<std::string> out;
		for (tref f : sections[kind]) {
			TAU_TRY(auto a, cv.fm(f, 0, temporal));
			a.finish();
			out.push_back(std::move(a.text));
		}
		return r.with_value(std::move(out));
	};
	auto conj = [](const std::vector<std::string>& fs, bool nested = true) {
		std::string out;
		for (const auto& f : fs) {
			if (!out.empty()) out += " && ";
			out += f;
		}
		if (nested && fs.size() > 1) return "(" + std::move(out) + ")";
		return out;
	};
	TAU_TRY(auto initially, section(nt::initially, false));
	TAU_TRY(auto preset, section(nt::preset, false));
	TAU_TRY(auto require, section(nt::require, true));
	TAU_TRY(auto assume, section(nt::assume, false));
	TAU_TRY(auto assert_, section(nt::assert, true));
	TAU_TRY(auto goal, section(nt::guarantee, false));
	if (!assert_.empty()) goal.insert(goal.begin(), "(always " + conj(assert_) + ")");
	if (goal.empty()) goal.push_back("T");
	if (!assume.empty()) goal = { "(" + conj(assume) + " -> " + conj(goal) + ")" };
	if (!require.empty())
		goal = { "((always " + conj(require) + ") -> " + conj(goal) + ")" };
	goal.insert(goal.begin(), std::make_move_iterator(preset.begin()),
		std::make_move_iterator(preset.end()));
	std::string main = conj(goal, false);
	if (!initially.empty())
		main = conj(initially) + " -> (" + std::move(main) + ")";
	std::string spec;
	for (const auto& a : cv.inputs) spec += a + " : bv[1] := in console.\n";
	for (const auto& [a, at] : cv.outputs) spec += a + " : bv[1] := out console.\n";
	spec += main;
	spec += '\n';
	return r.with_value(std::move(spec));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TLSF_IMPORT_H__
