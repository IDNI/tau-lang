// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The functions of hoa_scan.h, compiled once.

#include "hoa_scan.h"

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

std::optional<state_head> state_line(std::string_view s) {
	line l{ s };
	if (!l.eat("State:")) return std::nullopt;
	l.blanks();
	auto n = l.num();
	if (!n) return std::nullopt;
	state_head st{ *n, std::nullopt };
	if (!l.mark(st.acc)) return std::nullopt;
	l.blanks();
	if (!l.done()) return std::nullopt;
	return st;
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
	l.i = ge + 1;
	l.blanks();
	auto n = l.num();
	if (!n) return std::nullopt;
	edge_line_t e{ g, std::move(*lab), *n, std::nullopt };
	if (!l.mark(e.acc)) return std::nullopt;
	l.blanks();
	if (!l.done()) return std::nullopt;
	return e;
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
	bool ended = false;
	std::string_view text(hoa_text);
	for (size_t i = 0; i < text.size(); ) {
		size_t eol = text.find('\n', i);
		if (eol == std::string_view::npos) return not_hoa();
		std::string_view ln = text.substr(i, eol - i);
		i = eol + 1;
		if (!ln.empty() && ln.back() == '\r') ln.remove_suffix(1);
		if (ln == "--END--") {
			std::string_view rest = text.substr(i);
			size_t at = rest.find_first_not_of(" \t\r\n\f\v");
			if (at != std::string_view::npos)
				return error(" has text after `--END--`",
					rest.substr(at, rest.find('\n', at) - at));
			ended = true;
			break;
		}
		lines.push_back(ln);
	}
	// a text that stops before `--END--` was cut short
	if (!ended) return not_hoa();
	auto body_at = std::find(lines.begin(), lines.end(), "--BODY--");
	if (body_at == lines.end()) return not_hoa();

	std::vector<std::string> header;
	for (auto it = lines.begin(); it != body_at; ++it) {
		std::string_view ln = *it;
		if (!ln.empty() && blank(ln[0]) && !header.empty()) {
			size_t b = ln.find_first_not_of(" \t");
			if (b == std::string_view::npos) continue;
			// an indented item of its own: no value of an item holds a
			// header name outside a quoted string
			if (starts_header_item(ln.substr(b)))
				header.emplace_back(ln.substr(b));
			else header.back() += " " + std::string(ln.substr(b));
			continue;
		}
		header.emplace_back(ln);
	}

	automaton aut;
	// A reader sizes its tables by the state count, so a count above the
	// bytes of the text is a garbled header, not an automaton (SY-R3): no
	// text of that length lists that many states. Any automaton ltlsynt
	// prints is read, however large; no option bounds it.
	const long max_states = (long) std::min<size_t>(hoa_text.size(),
		(size_t) INT_MAX);
	long start = 0;
	bool seen_states = false, seen_start = false, seen_ap = false;
	for (auto& ln : header) {
		if (ln.rfind("States:", 0) == 0) {
			// LA-8 / SY-1 / SY-R3: an automaton has at least one
			// state; refuse a garbled or absurd count.
			auto n = keyword_num(ln, "States:");
			if (!n || *n < 1 || *n > max_states)
				return error(" has a malformed state count",
					std::string_view(ln).substr(7));
			if (seen_states)
				return error(" has more than one `States:` line", ln);
			aut.num_states = static_cast<size_t>(*n);
			seen_states = true;
		} else if (ln.rfind("Start:", 0) == 0) {
			auto st = keyword_num(ln, "Start:");
			if (!st || *st < 0)
				return error(" has a malformed `Start:` state", ln);
			if (seen_start)
				return error(" has more than one `Start:` line", ln);
			seen_start = true;
			start = *st;
		} else if (ln.rfind("AP:", 0) == 0) {
			auto ap = ap_line(ln);
			if (!ap) return error(" has a malformed `AP:` line", ln);
			auto& [n, names] = *ap;
			if (n < 0 || names.size() != static_cast<size_t>(n))
				return error(" has an AP count that does not match "
					"the names it lists", ln);
			if (seen_ap)
				return error(" has more than one `AP:` line", ln);
			seen_ap = true;
			aut.aps = std::move(names);
		} else if (!skippable(ln)) return not_hoa(ln);
		else aut.other.push_back(std::move(ln));
	}
	if (!seen_states) return error(" has no `States:` header");
	// no `Start:` is no initial state in HOA, not state 0: a lost or garbled
	// line must not run the automaton from a state the text never named
	if (!seen_start) return error(" has no `Start:` header");
	if (static_cast<size_t>(start) >= aut.num_states)
		return error(" has a `Start:` state that is not one of its "
			"states", std::to_string(start));
	aut.start = static_cast<size_t>(start);

	for (auto it = std::next(body_at); it != lines.end(); ++it) {
		std::string_view ln = *it;
		if (ln.rfind("State:", 0) == 0) {
			auto st = state_line(ln);
			if (!st) return error(" has a malformed `State:` line", ln);
			if (st->n < 0
				|| static_cast<size_t>(st->n) >= aut.num_states)
				return error(" has a state number outside the state "
					"table", ln);
			aut.states.push_back({ static_cast<size_t>(st->n),
				std::move(st->acc), {} });
		} else if (auto ed = edge_line(ln)) {
			if (aut.states.empty())
				return error(" has an edge before any `State:` line",
					ln);
			if (ed->dst < 0
				|| static_cast<size_t>(ed->dst) >= aut.num_states)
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
