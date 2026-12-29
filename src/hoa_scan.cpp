// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The functions of hoa_scan.h, compiled once.

#include "hoa_scan.h"

#include <iterator>
#include <utility>

namespace idni::tau_lang::hoa_scan {

bool starts_header_item(std::string_view s) {
	auto alpha = [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
	};
	if (s.empty() || !alpha(s[0])) return false;
	size_t i = 1;
	while (i < s.size() && (alpha(s[i]) || (s[i] >= '0' && s[i] <= '9')
		|| s[i] == '-')) ++i;
	return i < s.size() && s[i] == ':';
}

bool skippable(std::string_view s) {
	if (s.empty()) return true;
	if (s[0] == '-' || s[0] == '[') return false;
	for (char c : s) if (!printable(c) && c != '\t') return false;
	return true;
}

std::optional<long> keyword_num(std::string_view s,
	std::string_view keyword)
{
	line l{ s };
	if (!l.eat(keyword)) return std::nullopt;
	l.blanks();
	auto n = l.num();
	if (!n) return std::nullopt;
	l.blanks();
	if (!l.done()) return std::nullopt;
	return n;
}

std::optional<std::pair<long, std::vector<std::string>>> ap_line(
	std::string_view s)
{
	line l{ s };
	if (!l.eat("AP:")) return std::nullopt;
	l.blanks();
	auto n = l.num();
	if (!n) return std::nullopt;
	std::vector<std::string> names;
	for (;;) {
		size_t back = l.i;
		if (!l.blanks1()) break;
		size_t b = l.i;
		if (l.eat('"')) {
			while (!l.done() && l.s[l.i] != '"' && printable(l.s[l.i]))
				++l.i;
			if (!l.eat('"')) return std::nullopt;
			names.emplace_back(l.s.substr(b + 1, l.i - b - 2));
			continue;
		}
		while (!l.done() && printable(l.s[l.i]) && l.s[l.i] != ' '
			&& l.s[l.i] != '"') ++l.i;
		if (l.i == b) { l.i = back; break; }
		names.emplace_back(l.s.substr(b, l.i - b));
	}
	l.blanks();
	if (!l.done()) return std::nullopt;
	return std::make_pair(*n, std::move(names));
}

// Both `State:` and an edge label introduce a state number and optional mark.
static std::optional<state_head> state_and_mark(line l) {
	l.blanks();
	auto n = l.num();
	if (!n) return std::nullopt;
	state_head st{ *n, std::nullopt };
	if (!l.mark(st.acc)) return std::nullopt;
	l.blanks();
	if (!l.done()) return std::nullopt;
	return st;
}

std::optional<state_head> state_line(std::string_view s) {
	line l{ s };
	if (!l.eat("State:")) return std::nullopt;
	return state_and_mark(l);
}

std::optional<edge_line_t> edge_line(std::string_view s) {
	line l{ s };
	if (!l.eat('[')) return std::nullopt;
	size_t gb = l.i;
	size_t ge = s.find(']', gb);
	if (ge == std::string_view::npos) return std::nullopt;
	std::string_view g = s.substr(gb, ge - gb);
	auto lab = hoa_label::read(g);
	if (!lab) return std::nullopt;
	auto st = state_and_mark({ s, ge + 1 });
	if (!st) return std::nullopt;
	return edge_line_t{ g, std::move(*lab), st->n, std::move(st->acc) };
}

result<automaton> scan(const std::string& hoa_text,
	std::string_view what)
{
	result<automaton> r;
	const std::string w(what);
	auto error = [&](const std::string& msg, std::string_view ln = {})
		-> result<automaton>
	{
		if (ln.empty()) return r.with_error(code::parse_error, w + msg);
		return r.with_error(code::parse_error, w + msg,
			{{label::value, truncate_for_message(std::string(ln))}});
	};
	// LA-8 / SY-1: text with no `--BODY--`, or truncated before it, is not
	// an automaton. Refuse rather than execute an unconstrained program.
	auto not_hoa = [&](std::string_view ln = {}) {
		return error(" is not a HOA automaton (truncated, a malformed "
			"line, or no `--BODY--`)", ln);
	};

	// The lines of the automaton, each ended by '\n', up to `--END--`; the
	// rest must be blank. Text after it is not skipped: it would be a
	// second automaton or a diagnostic that this reader cannot vouch for.
	std::vector<std::string_view> lines;
	std::string_view text(hoa_text);
	for (;;) {
		const size_t eol = text.find('\n');
		// a text that stops before `--END--` was cut short
		if (eol == std::string_view::npos) return not_hoa();
		auto ln = text.substr(0, eol);
		text.remove_prefix(eol + 1);
		if (ln.ends_with('\r')) ln.remove_suffix(1);
		if (ln == "--END--") break;
		lines.push_back(ln);
	}
	const auto at = text.find_first_not_of(" \t\r\n\f\v");
	if (at != std::string_view::npos)
		return error(" has text after `--END--`",
			text.substr(at, text.find('\n', at) - at));
	auto body_at = std::find(lines.begin(), lines.end(), "--BODY--");
	if (body_at == lines.end()) return not_hoa();

	automaton aut;
	// A reader sizes its tables by the state count, so a count above the
	// bytes of the text is a garbled header, not an automaton (SY-R3): no
	// text of that length lists that many states. Any automaton ltlsynt
	// prints is read, however large; no option bounds it.
	const long max_states = (long) std::min<size_t>(hoa_text.size(),
		(size_t) INT_MAX);
	std::optional<size_t> start;
	bool seen_ap = false; // an AP list can be empty
	for (auto it = lines.begin(); it != body_at; ) {
		std::string ln(*it++);
		while (it != body_at) {
			line more{ *it };
			if (!more.blanks1()) break;
			it->remove_prefix(more.i);
			// an indented item of its own: no value of an item holds a
			// header name outside a quoted string
			if (starts_header_item(*it)) break;
			if (!it->empty()) ln.append(" ").append(*it);
			++it;
		}
		if (ln.starts_with("States:")) {
			// LA-8 / SY-1 / SY-R3: an automaton has at least one
			// state; refuse a garbled or absurd count.
			auto n = keyword_num(ln, "States:");
			if (!n || *n < 1 || *n > max_states)
				return error(" has a malformed state count",
					std::string_view(ln).substr(7));
			if (aut.num_states)
				return error(" has more than one `States:` line", ln);
			aut.num_states = static_cast<size_t>(*n);
		} else if (ln.starts_with("Start:")) {
			auto st = keyword_num(ln, "Start:");
			if (!st || *st < 0)
				return error(" has a malformed `Start:` state", ln);
			if (start)
				return error(" has more than one `Start:` line", ln);
			start = static_cast<size_t>(*st);
		} else if (ln.starts_with("AP:")) {
			auto ap = ap_line(ln);
			if (!ap) return error(" has a malformed `AP:` line", ln);
			auto& [n, names] = *ap;
			if (!std::cmp_equal(n, names.size()))
				return error(" has an AP count that does not match "
					"the names it lists", ln);
			if (seen_ap)
				return error(" has more than one `AP:` line", ln);
			seen_ap = true;
			aut.aps = std::move(names);
		} else if (!skippable(ln)) return not_hoa(ln);
		else aut.other.push_back(std::move(ln));
	}
	if (!aut.num_states) return error(" has no `States:` header");
	// no `Start:` is no initial state in HOA, not state 0: a lost or garbled
	// line must not run the automaton from a state the text never named
	if (!start) return error(" has no `Start:` header");
	if (*start >= aut.num_states)
		return error(" has a `Start:` state that is not one of its "
			"states", std::to_string(*start));
	aut.start = *start;

	auto in_table = [&](long n) {
		return n >= 0 && static_cast<size_t>(n) < aut.num_states;
	};
	for (auto it = std::next(body_at); it != lines.end(); ++it) {
		std::string_view ln = *it;
		if (ln.starts_with("State:")) {
			auto st = state_line(ln);
			if (!st) return error(" has a malformed `State:` line", ln);
			if (!in_table(st->n))
				return error(" has a state number outside the state "
					"table", ln);
			aut.states.push_back({ static_cast<size_t>(st->n),
				std::move(st->acc), {} });
		} else if (auto ed = edge_line(ln)) {
			if (aut.states.empty())
				return error(" has an edge before any `State:` line",
					ln);
			if (!in_table(ed->dst))
				return error(" has a transition to a state outside "
					"the state table", ln);
			if (hoa_label::ap_bound(ed->label) > aut.aps.size())
				return error(" has a label over a proposition outside "
					"its AP table", ln);
			aut.states.back().edges.push_back({ std::string(ed->guard),
				static_cast<size_t>(ed->dst), std::move(ed->acc) });
		} else if (!ln.empty() && (ln[0] == '[' || ln[0] == '-'))
			return not_hoa(ln);
		else if (ln.find_first_not_of(" \t") != std::string_view::npos)
			return error(" has a body line that is neither a `State:` line "
				"nor an edge with a label (an implicit label or a state "
				"label is not read)", ln);
	}
	return r.with_value(std::move(aut));
}

} // namespace idni::tau_lang::hoa_scan
