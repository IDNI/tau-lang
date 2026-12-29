// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The functions of ltl_synth_game.h, compiled once.

#include "ltl_synth_game.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <string_view>
#include <utility>

namespace idni::tau_lang {

namespace {

// Read both operands even when the first decides the result. In particular
// a bad right operand must still make the condition unknown.
struct acceptance_reader : hoa_scan::line {
	uint64_t inf;
	bool failed = false;

	void space() {
		while (!done() && std::isspace(static_cast<unsigned char>(peek()))) ++i;
	}
	bool take(char c) { space(); return eat(c); }

	bool primary() {
		space();
		if (eat('(')) {
			bool v = disjunction();
			if (!take(')')) failed = true;
			return v;
		}
		if (eat('!')) return !primary();
		if (eat('t')) return true;
		if (eat('f')) return false;
		const bool seen = eat("Inf");
		if ((seen || eat("Fin")) && take('(')) {
			space();
			const size_t start = i;
			unsigned c = 0;
			while (c < 64 && std::isdigit(static_cast<unsigned char>(peek())))
				c = c * 10 + static_cast<unsigned>(s[i++] - '0');
			if (i > start && c < 64 && take(')'))
				return bool((inf >> c) & 1) == seen;
		}
		failed = true;
		return false;
	}

	bool conjunction() {
		bool v = primary();
		while (!failed && take('&')) v = primary() && v;
		return v;
	}

	bool disjunction() {
		bool v = conjunction();
		while (!failed && take('|')) v = conjunction() || v;
		return v;
	}
};

} // namespace

std::optional<bool> acceptance_holds(const std::string& cond, uint64_t inf) {
	acceptance_reader reader{ { cond }, inf };
	const bool holds = reader.disjunction();
	if (reader.failed || !reader.done()) return std::nullopt;
	return holds;
}

std::optional<std::vector<int>> parity_priorities(
	const std::string& cond, int n)
{
	if (n < 0 || n > 12) return std::nullopt;
	const size_t sets = size_t{1} << n;
	std::vector<char> holds(sets);
	for (size_t s = 0; s < sets; ++s) {
		auto v = acceptance_holds(cond, s);
		if (!v) return std::nullopt;
		holds[s] = *v;
	}
	// From the top down: the next colour is one that decides every set of
	// the colours left that holds it.
	std::vector<int> order;
	for (size_t left = sets - 1; left; ) {
		int top = -1;
		for (int c = 0; c < n && top < 0; ++c) {
			const size_t bit = size_t{1} << c;
			if (!(left & bit)) continue;
			bool decides = true;
			for (size_t s = left; decides; s = (s - 1) & left) {
				if ((s & bit) && holds[s] != holds[bit]) decides = false;
				if (!s) break;
			}
			if (decides) top = c;
		}
		if (top < 0) return std::nullopt;
		order.push_back(top);
		left &= ~(size_t{1} << top);
	}
	// From the bottom up: a priority grows where the acceptance changes.
	std::vector<int> prio(static_cast<size_t>(n), 0);
	int p = -1;
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		const int odd = holds[size_t{1} << *it] ? 1 : 0;
		p = p < 0 ? odd : (p % 2 == odd ? p : p + 1);
		prio[static_cast<size_t>(*it)] = p;
	}
	return prio;
}

namespace {

std::string_view word(hoa_scan::line& l) {
	l.blanks();
	const size_t start = l.i;
	while (!l.done() && !hoa_scan::blank(l.peek())) ++l.i;
	return l.s.substr(start, l.i - start);
}

struct game_acceptance {
	// If names repeat, all takes precedence over Buchi, then co-Buchi,
	// then the last parity convention.
	enum kind { unnamed, parity, cobuchi, buchi, all };
	kind named = unnamed;
	bool minimum = false, even = false;
	std::string condition;   // the condition after the colour count
	std::optional<std::vector<int>> order;

	bool read_name(hoa_scan::line& l) {
		// Exact names only. Generalized Buchi needs the condition itself.
		const auto name = word(l);
		if (name.empty()) return false;
		if (name == "all") named = all;
		else if (name == "Buchi") named = std::max(named, buchi);
		else if (name == "co-Buchi") named = std::max(named, cobuchi);
		else if (name == "parity") {
			named = std::max(named, parity);
			// capture the flavor; normalized to max-odd (the
			// solver's convention) below.
			minimum = even = false;
			while (!l.done()) {
				const auto w = word(l);
				if (w == "min") minimum = true;
				if (w == "even") even = true;
			}
		}
		return true;
	}

	// Convention: odd priority = good for player 1 (sys = controller).
	int priority(int c, int last) const {
		if (order) return c < 0 ? 0 : (*order)[size_t(c)];
		if (named == all) return 1;
		if (named == buchi) return c == 0;
		// Color 0 marks the rejecting states: a run visiting them
		// infinitely often must lose for sys, so color 0 needs an EVEN
		// priority that DOMINATES the uncolored (odd) one.  Mapping it to
		// 0 instead would let any run that also revisits an uncolored
		// state have max recurring priority 1 (odd) and be scored sys-win.
		if (named == cobuchi) return c == 0 ? 2 : 1;
		if (c < 0) return 0;
		if (named != parity) return c;             // no acc-name: raw color
		// normalize any parity flavor to the solver's max-odd
		// convention. min flavors reflect (c' = k-1-c, so the min color
		// becomes the max priority); a flavor whose winning parity lands on
		// even after that reflection shifts by one (parity of k-1 decides
		// whether reflection flips it).
		const bool flip = minimum && last % 2 != 0;
		return (minimum ? last - c : c) + (even != flip);
	}

	result<void> apply(synth_game& g, std::vector<hoa_scan::state>& states) {
		result<void> r;
		using mark = std::vector<long>;
		// The scanner owns the marks. Repeated state blocks append edges
		// and the last nonempty state mark stands.
		struct state_info { const mark* acc = nullptr; size_t edges = 0; };
		std::vector<state_info> info(g.num_states);
		bool too_wide = false;
		auto inspect = [&](const std::optional<mark>& m) -> const mark* {
			if (!hoa_scan::marked(m)) return nullptr;
			if (m->size() > 1) g.multi_colored = true;
			if (m->front() > INT_MAX) too_wide = true;
			return &*m;
		};
		for (const auto& st : states) {
			if (auto m = inspect(st.acc)) info[st.n].acc = m;
			info[st.n].edges += st.edges.size();
			for (const auto& e : st.edges) inspect(e.acc);
		}
		if (too_wide) return r.with_error(code::parse_error,
			"the synthesis game HOA has a colour beyond the integer range");

		// a header without `acc-name:` but with the trivially-all
		// condition `Acceptance: 0 t` would otherwise give every state
		// priority 0 (env-good) and the all-even game is won by env everywhere
		// — a blanket UNREALIZABLE for hand-fed HOA.  (Spot always emits
		// acc-name; this only matters for fixtures and foreign tools.)
		if (named == unnamed && !g.n_colors) {
			auto i = condition.find_first_not_of(" \t\r");
			if (i != std::string::npos && condition[i] == 't') named = all;
		}
		const auto empty = acceptance_without_colors(condition);
		// For another name (Rabin 1, Streett 1, ...) or several colours,
		// use the condition's order only if it covers every mark.
		if (empty && (named == unnamed || g.multi_colored)) {
			order = parity_priorities(condition, g.n_colors);
			auto covered = [&](const auto& item) {
				return !item.acc || std::ranges::all_of(*item.acc,
					[&](long c) { return c < g.n_colors; });
			};
			if (order && (!std::ranges::all_of(info, covered)
				|| !std::ranges::all_of(states, [&](const auto& st) {
					return std::ranges::all_of(st.edges, covered); })))
				order.reset();
		}
		if (order) g.multi_colored = false;
		g.acc_known = empty.has_value() && (named != unnamed || order);
		g.acc_accepts_uncolored = g.acc_known && empty.value_or(false);

		// A repeated mark is decided by its greatest priority. Keep the
		// first colour on a tie, or when there is no such order.
		auto colour = [&](const mark& m) {
			if (!order) return static_cast<int>(m.front());
			return static_cast<int>(*std::ranges::max_element(m, {},
				[&](long c) { return (*order)[size_t(c)]; }));
		};
		const int last = g.n_colors - 1;
		g.trans.resize(g.num_states);
		g.edge_priority.resize(g.num_states);
		g.state_color.reserve(g.num_states);
		g.state_priority.reserve(g.num_states);
		for (size_t q = 0; q < info.size(); ++q) {
			auto [m, count] = info[q];
			const int c = m ? colour(*m) : -1;
			g.state_color.push_back(c);
			g.state_priority.push_back(priority(c, last));
			g.trans[q].reserve(count);
			g.edge_priority[q].reserve(count);
		}
		for (auto& st : states) for (auto& e : st.edges) {
			const int c = hoa_scan::marked(e.acc) ? colour(*e.acc) : -1;
			g.trans[st.n].emplace_back(std::move(e.guard), e.dst, c);
			g.edge_priority[st.n].push_back(c < 0 ? -1 : priority(c, last));
		}
		return r.with_value();
	}
};

} // namespace

result<synth_game> parse_synth_game_hoa(const std::string& hoa_text) {
	result<synth_game> r;

	// A decomposed specification prints one game per part. Parsing only the
	// first would drop the other parts' constraints, and their output APs
	// with them, which reads downstream as those APs being false.
	size_t n_games = 0;
	for (size_t p = hoa_text.find("HOA:"); p != std::string::npos;
		p = hoa_text.find("HOA:", p + 4))
		if (p == 0 || hoa_text[p - 1] == '\n') ++n_games;
	if (n_games > 1) {
		return r.with_error(code::unsupported_operation,
			"the synthesis game HOA holds several games (a decomposed "
			"specification); only a single game can be parsed -- run "
			"ltlsynt with --decompose=no",
			{{label::value, std::to_string(n_games)}});
	}

	TAU_TRY(auto scanned, hoa_scan::scan(hoa_text, "the synthesis game HOA"));
	synth_game g;
	g.num_states = scanned.num_states;
	g.init = scanned.start;
	g.aps = std::move(scanned.aps);
	g.controllable.assign(g.aps.size(), false);
	g.player.assign(g.num_states, 0);
	game_acceptance acc;
	auto malformed = [&r](const std::string& ln) -> result<synth_game> {
		return r.with_error(code::parse_error,
			"the synthesis game HOA has a malformed header item",
			{{label::value, truncate_for_message(ln)}});
	};
	for (const auto& ln : scanned.other) {
		hoa_scan::line l{ ln };
		if (l.eat("controllable-AP:")) {
			auto idxs = l.nums();
			if (!idxs) return malformed(ln);
			for (long i : *idxs) {
				if (static_cast<size_t>(i) >= g.controllable.size())
					return r.with_error(code::parse_error,
						"the synthesis game HOA has a "
						"controllable AP index outside the "
						"AP table",
						{{label::value, truncate_for_message(ln)}});
				g.controllable[static_cast<size_t>(i)] = true;
			}
		} else if (l.eat("spot-state-player:")
			|| l.eat("spot.state-player:"))
		{
			// Spot 2.16 (--print-game-hoa) spells the header name with a
			// dash; the dotted form is accepted too for hand-written
			// fixtures. Getting this wrong silently leaves every state
			// env-owned.
			auto players = l.nums();
			if (!players) return malformed(ln);
			// A player list shorter than the state table is ordinary;
			// fill only the states it covers.
			for (size_t q = 0; q < players->size() && q < g.player.size(); ++q)
				g.player[q] = (*players)[q] != 0;
		} else if (l.eat("acc-name:")) {
			if (!acc.read_name(l)) return malformed(ln);
		} else if (l.eat("Acceptance:")) {
			l.blanks();
			auto n = l.num();
			if (!n || *n < 0 || *n > INT_MAX) return malformed(ln);
			g.n_colors = static_cast<int>(*n);
			acc.condition = l.s.substr(l.i);
		} else if (l.eat("properties:")) {
			while (!l.done()) if (word(l) == "trans-acc") g.trans_acc = true;
		}
	}

	TAU_TRY_VOID(acc.apply(g, scanned.states));
	return r.with_value(std::move(g));
}

} // namespace idni::tau_lang
