// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file hoa_scan.h
 * @brief The one scanner of HOA text, shared by the strategy reader
 * (`parse_hoa`) and the synthesis game reader (`parse_synth_game_hoa`).
 *
 * `scan` reads what both need: the lines up to `--END--`, the `States:`,
 * `Start:` and `AP:` headers, and the body with its acceptance marks. Every
 * other header line is handed back, so each reader keeps only its own items.
 */

#ifndef __IDNI__TAU__HOA_SCAN_H__
#define __IDNI__TAU__HOA_SCAN_H__

#include "tau_diagnostics.h"
#include "ltl_aba_limits.h"
#include "hoa_label.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// A single linear pass over the lines of the text: a strategy of a few
// hundred states runs to megabytes, so the reader must stay linear. In the
// header it skips an unknown printable line. The exact `--END--` line is
// required, and only blank text may follow it: text after it is a second
// automaton or a stray diagnostic, and a text without it is truncated, so
// the tool output is not trusted. A line it does read must be well formed: a
// `States:`, `Start:`, `AP:` or `State:` line, an edge (a line that starts
// with `[`) and a marker (a line that starts with `-`). In the body a line
// that is not blank is a `State:` line or an edge with its label: an edge
// line without a label of its own (implicit labels, or a state label) is a
// transition the reader cannot read, so it refuses the text rather than
// lose the transition. `--BODY--` is required, an edge must follow a
// `State:` line, and a byte outside printable ASCII, tab and CR refuses the
// text; so does a text with no `Start:` line, as it names no initial state.
// A second `Start:` line (an alternating automaton, or a garbled
// header) and an `AP:` line that lists more names than its count refuse the
// text, as does a second `States:` or `AP:` line (the last would silently
// win and re-bind every label); the reader keeps one start state and one
// name per AP. A CR before the '\n' is dropped, and a header line that starts with
// a blank continues the line before it, as Spot wraps a long item, unless
// it starts with a header item name (`Acceptance:`): that is an item of its
// own, indented.
//
// Do not replace this reader with the generated parser of parser/hoa.tgf.
// That grammar is unambiguous and accepts Spot's output
// (tests/unit/test_hoa_grammar.cpp), but the Earley parser costs about
// 40 µs and 10 KB of RSS per input byte. Measured with `tgf hoa.tgf parse`
// on `ltl2tgba -D -H` automata: 8.7 KB took 0.28 s and 118 MB, 71 KB (384
// states) took 2.8 s and 720 MB, and 144 KB took 6.5 s and 1.4 GB. A
// megabyte strategy would take tens of seconds and more than 10 GB. Parsing
// one `State:` block at a time bounds the memory but still costs about
// 7 µs per byte. This pass reads the same 71 KB in 6 ms, even unoptimized.

namespace idni::tau_lang::hoa_scan {

inline bool blank(char c) { return c == ' ' || c == '\t'; }
inline bool printable(char c) {
	return static_cast<unsigned char>(c) >= 0x20
		&& static_cast<unsigned char>(c) < 0x7f;
}
inline bool digit(char c) { return c >= '0' && c <= '9'; }

// A cursor over one line, without its '\n'.
struct line {
	std::string_view s;
	size_t i = 0;
	bool done() const { return i == s.size(); }
	char peek() const { return done() ? '\0' : s[i]; }
	bool eat(char c) {
		if (peek() != c) return false;
		++i;
		return true;
	}
	bool eat(std::string_view w) {
		if (s.substr(i, w.size()) != w) return false;
		i += w.size();
		return true;
	}
	void blanks() { while (!done() && blank(s[i])) ++i; }
	// at least one blank
	bool blanks1() {
		if (!blank(peek())) return false;
		blanks();
		return true;
	}
	// digits, read with strtol; -1 when out of range
	std::optional<long> num() {
		size_t b = i;
		while (!done() && digit(s[i])) ++i;
		if (b == i) return std::nullopt;
		std::string t(s.substr(b, i - b));
		errno = 0;
		long v = std::strtol(t.c_str(), nullptr, 10);
		return errno == ERANGE ? -1 : v;
	}
	// `( b num )* b` up to the end of the line, each number in range
	std::optional<std::vector<long>> nums() {
		std::vector<long> out;
		for (blanks(); !done(); blanks()) {
			auto n = num();
			if (!n || *n < 0) return std::nullopt;
			out.push_back(*n);
		}
		return out;
	}
	// `{ b ( num b )* }`: the acceptance sets of a mark
	std::optional<std::vector<long>> acc() {
		if (!eat('{')) return std::nullopt;
		std::vector<long> sets;
		for (blanks(); !eat('}'); blanks()) {
			auto n = num();
			if (!n || *n < 0) return std::nullopt;
			sets.push_back(*n);
		}
		return sets;
	}
	// `[ b1 acc ]`: the sets of a mark, nullopt for none; false when the
	// mark is malformed
	bool mark(std::optional<std::vector<long>>& sets) {
		size_t back = i;
		if (!(blanks1() && peek() == '{')) { i = back; return true; }
		sets = acc();
		return sets.has_value();
	}
};

// Whether @p s starts with a header item name, `[a-zA-Z_][0-9a-zA-Z_-]*:`
// (`Acceptance:`, `AP:`): an indented line that does starts an item of its
// own and is not the wrapped rest of the item before it.
bool starts_header_item(std::string_view s);

// A header line skipped as unknown: empty, or not starting with '-' or '[',
// and printable or tab throughout.
bool skippable(std::string_view s);

// `<keyword> b num b` with nothing else on the line
std::optional<long> keyword_num(std::string_view s,
	std::string_view keyword);

// `AP: b num ( b1 name )* b`, a name quoted or a run of printable chars
// without blank or quote
std::optional<std::pair<long, std::vector<std::string>>> ap_line(
	std::string_view s);

struct state_head {
	long n;
	std::optional<std::vector<long>> acc;
};

// `State: b num [ b1 acc ] b`
std::optional<state_head> state_line(std::string_view s);

struct edge_line_t {
	std::string_view guard;
	hoa_label::expr label;
	long dst;
	std::optional<std::vector<long>> acc;
};

// `[ label ] b num [ b1 acc ] b`, the label read by hoa_label::read
std::optional<edge_line_t> edge_line(std::string_view s);

/// True when the mark @p acc names an acceptance set: an empty mark `{}`
/// names none.
inline bool marked(const std::optional<std::vector<long>>& acc) {
	return acc && !acc->empty();
}

/// An edge of a scanned automaton; `acc` holds the sets of its mark, and
/// is nullopt when it carries none.
struct edge {
	std::string guard;
	size_t dst = 0;
	std::optional<std::vector<long>> acc;
};

/// A `State:` block of a scanned automaton, in body order.
struct state {
	size_t n = 0;
	std::optional<std::vector<long>> acc;
	std::vector<edge> edges;
};

/// The parts of an automaton every reader needs.
struct automaton {
	size_t num_states = 0;
	size_t start = 0;
	std::vector<std::string> aps;
	/// The header lines `scan` does not read, wrapped lines joined.
	std::vector<std::string> other;
	std::vector<state> states;
};

/**
 * @brief Scan the HOA text of one automaton.
 *
 * The state count is bounded by the length of the text, and by no option.
 * @param hoa_text The HOA text, `--BODY--` included.
 * @param what How the errors name the text, e.g. "the HOA strategy".
 * @return The automaton, or a `code::parse_error` when the text is not an
 * automaton, has no `--END--` line or has text after it, a line it reads is
 * malformed, a header count is out of range, `Start:` is repeated, the AP
 * count does not match the names, a state or transition
 * target is outside the state table, an edge comes before any state, an
 * edge label is not a label (`hoa_label::read`) or names a proposition
 * outside the AP table, or a body line that is not blank is neither a
 * `State:` line nor an edge with a label.
 */
result<automaton> scan(const std::string& hoa_text,
	std::string_view what);

} // namespace idni::tau_lang::hoa_scan

#endif // __IDNI__TAU__HOA_SCAN_H__
