// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The functions of ltl_strategy_minimize.h, compiled once.

// hoa_automaton, which ltl_aba_result.h defines, wants the tree header first
#include "tau_tree.h"
#include "ltl_aba_result.h"
#include "ltl_strategy_minimize.h"

namespace idni::tau_lang::strategy_minimize_detail {

table variable_table(size_t n, size_t k) {
	// within a word, bit b of the valuation is the pattern of k < 6;
	// above it, whole words are set or clear
	static constexpr uint64_t low[6] = { 0xAAAAAAAAAAAAAAAAull,
		0xCCCCCCCCCCCCCCCCull, 0xF0F0F0F0F0F0F0F0ull,
		0xFF00FF00FF00FF00ull, 0xFFFF0000FFFF0000ull,
		0xFFFFFFFF00000000ull };
	table t(table_words(n), 0);
	for (size_t w = 0; w < t.size(); ++w)
		t[w] = k < 6 ? low[k]
			: (((w >> (k - 6)) & 1) ? ~uint64_t{ 0 } : 0);
	t.back() &= last_word_mask(n);
	return t;
}

std::optional<table> guard_table(const std::string& text, size_t n) {
	auto e = hoa_label::read(text);
	if (!e || hoa_label::ap_bound(*e) > n) return std::nullopt;
	using hoa_label::kind;
	return hoa_label::fold<table>(*e,
		[&](const hoa_label::node& nd, std::vector<table>& v) -> table
	{
		switch (nd.k) {
		case kind::tt: return constant_table(n, true);
		case kind::ff: return constant_table(n, false);
		case kind::ap: return variable_table(n, nd.ap);
		case kind::neg: {
			table t = std::move(v[nd.lhs]);
			for (auto& w : t) w = ~w;
			t.back() &= last_word_mask(n);
			return t;
		}
		case kind::conj: case kind::disj: {
			table t = std::move(v[nd.lhs]);
			const table& u = v[nd.rhs];
			for (size_t w = 0; w < t.size(); ++w)
				t[w] = nd.k == kind::conj ? t[w] & u[w] : t[w] | u[w];
			return t;
		}
		}
		return constant_table(n, false);
	});
}

} // namespace idni::tau_lang::strategy_minimize_detail

namespace idni::tau_lang {

hoa_automaton minimize_strategy(const hoa_automaton& aut) {
	using namespace strategy_minimize_detail;
	if (aut.num_states == 0 || aut.initial_state >= aut.num_states)
		return aut;
	for (size_t s = 0; s < aut.num_states; ++s) {
		if (aut.state_accepting[s]) return aut;
		for (const auto& e : aut.edges[s]) if (e.accepting) return aut;
	}

	// each guard as a key: its truth table, or its text past the cap
	const bool by_table = aut.aps.size() <= truth_table_max_aps;
	std::vector<std::vector<table>> tables(aut.num_states);
	// whether each edge can be taken: an edge whose guard is false moves
	// nowhere, so it reaches no state, is in no signature (else it would
	// keep apart states that move alike) and is not copied
	std::vector<std::vector<bool>> taken(aut.num_states);

	// the reachable states, in breadth-first order from the initial one;
	// the guards are read as their state is reached, since only an edge
	// that can be taken reaches a state
	std::vector<size_t> order{ aut.initial_state };
	std::vector<bool> seen(aut.num_states, false);
	seen[aut.initial_state] = true;
	for (size_t k = 0; k < order.size(); ++k) {
		poll_limits();
		const size_t s = order[k];
		for (const auto& e : aut.edges[s]) {
			bool can = true;
			if (by_table) {
				poll_limits();
				auto t = guard_table(e.guard_label, aut.aps.size());
				if (!t) return aut;
				can = !never(*t);
				tables[s].push_back(std::move(*t));
			} else can = !never(e.guard_label);
			taken[s].push_back(can);
			if (can && !seen[e.dst])
				seen[e.dst] = true, order.push_back(e.dst);
		}
	}

	// A state's moves are fixed apart from the classes of its targets, so
	// they are read once: per target state, the union of the guards of the
	// edges to it, as a small integer (the id of that truth table, or the
	// sorted ids of the guard texts past the cap). A round then compares and
	// hashes integers instead of copying and OR-ing truth tables.
	struct group { size_t dst; std::vector<size_t> val; };
	std::vector<std::vector<group>> groups(aut.num_states);
	std::unordered_map<table, size_t, words_hash<uint64_t>> table_ids;
	std::vector<const table*> table_of;
	std::unordered_map<std::string, size_t> text_ids;
	for (size_t s : order) {
		poll_limits();
		std::map<size_t, table> joined;
		std::map<size_t, std::set<size_t>> texts;
		for (size_t k = 0; k < aut.edges[s].size(); ++k) {
			if (!taken[s][k]) continue;
			const auto& e = aut.edges[s][k];
			if (!by_table) {
				auto id = text_ids.try_emplace(e.guard_label,
					text_ids.size()).first->second;
				texts[e.dst].insert(id);
				continue;
			}
			auto& t = joined[e.dst];
			if (t.empty()) t = tables[s][k];
			else for (size_t w = 0; w < t.size(); ++w)
				t[w] |= tables[s][k][w];
		}
		for (auto& [dst, t] : joined) {
			auto [it, fresh] = table_ids.try_emplace(std::move(t),
				table_of.size());
			// the nodes of the map keep their address
			if (fresh) table_of.push_back(&it->first);
			groups[s].push_back({ dst, { it->second } });
		}
		for (auto& [dst, ids] : texts)
			groups[s].push_back({ dst, { ids.begin(), ids.end() } });
	}
	tables.clear();

	// the union of a set of truth tables, given by its sorted ids, is made
	// once, however many rounds meet it
	std::unordered_map<std::vector<size_t>, size_t, words_hash<size_t>>
		unions;
	auto union_of = [&](const std::vector<size_t>& parts) {
		auto [it, fresh] = unions.try_emplace(parts, table_of.size());
		if (!fresh) return it->second;
		table t = *table_of[parts[0]];
		for (size_t i = 1; i < parts.size(); ++i)
			for (size_t w = 0; w < t.size(); ++w)
				t[w] |= (*table_of[parts[i]])[w];
		auto [at, added] = table_ids.try_emplace(std::move(t),
			table_of.size());
		if (added) table_of.push_back(&at->first);
		it->second = at->second;
		return it->second;
	};

	// Moore refinement from a single class: a state's signature is, for each
	// class it moves to, the union of its guards into that class
	std::vector<size_t> cls(aut.num_states, 0);
	size_t classes = 1;
	for (;;) {
		std::unordered_map<std::vector<size_t>, size_t,
			words_hash<size_t>> ids;
		std::vector<size_t> next(aut.num_states, 0);
		std::vector<std::pair<size_t, size_t>> hits;
		std::vector<size_t> parts;
		for (size_t s : order) {
			// the rounds are as many as the longest chain of states
			// with distinct futures: the limits of the command bound them
			poll_limits();
			hits.clear();
			for (size_t k = 0; k < groups[s].size(); ++k)
				hits.emplace_back(cls[groups[s][k].dst], k);
			std::sort(hits.begin(), hits.end());
			// the signature: the class of s, then per class moved to its
			// number of values and the values
			std::vector<size_t> sig{ cls[s] };
			for (size_t i = 0; i < hits.size();) {
				parts.clear();
				size_t j = i;
				for (; j < hits.size() && hits[j].first == hits[i].first;
					++j)
					parts.insert(parts.end(),
						groups[s][hits[j].second].val.begin(),
						groups[s][hits[j].second].val.end());
				std::sort(parts.begin(), parts.end());
				parts.erase(std::unique(parts.begin(), parts.end()),
					parts.end());
				if (by_table && parts.size() > 1)
					parts.assign(1, union_of(parts));
				sig.push_back(hits[i].first);
				sig.push_back(parts.size());
				sig.insert(sig.end(), parts.begin(), parts.end());
				i = j;
			}
			auto it = ids.try_emplace(std::move(sig), ids.size()).first;
			next[s] = it->second;
		}
		const size_t count = ids.size();
		cls = std::move(next);
		if (count == classes) break;
		classes = count;
	}

	// number the classes by their first state in breadth-first order
	std::vector<size_t> id(classes, SIZE_MAX), rep;
	for (size_t s : order) if (id[cls[s]] == SIZE_MAX)
		id[cls[s]] = rep.size(), rep.push_back(s);

	hoa_automaton q;
	q.num_states = rep.size();
	q.initial_state = 0;
	q.aps = aut.aps;
	q.edges.assign(q.num_states, {});
	q.state_accepting.assign(q.num_states, false);
	for (size_t c = 0; c < rep.size(); ++c) {
		std::set<std::pair<std::string, size_t>> kept;
		for (size_t k = 0; k < aut.edges[rep[c]].size(); ++k) {
			if (!taken[rep[c]][k]) continue;
			const auto& e = aut.edges[rep[c]][k];
			size_t dst = id[cls[e.dst]];
			if (kept.emplace(e.guard_label, dst).second)
				q.edges[c].push_back(hoa_edge{ e.guard_label, dst, false });
		}
	}
	return q;
}

std::optional<std::string> hoa_text_of(const hoa_automaton& aut,
	const std::string& original)
{
	const auto body = original.find("--BODY--");
	if (body == std::string::npos) return std::nullopt;
	std::string out;
	for (size_t at = 0; at < body;) {
		size_t eol = original.find('\n', at);
		if (eol == std::string::npos || eol > body) eol = body;
		std::string line = original.substr(at, eol - at);
		at = eol + 1;
		if (line.rfind("States:", 0) == 0)
			line = "States: " + std::to_string(aut.num_states);
		else if (line.rfind("Start:", 0) == 0)
			line = "Start: " + std::to_string(aut.initial_state);
		if (!line.empty()) out += line + "\n";
	}
	out += "--BODY--\n";
	for (size_t s = 0; s < aut.num_states; ++s) {
		out += "State: " + std::to_string(s) + "\n";
		for (const auto& e : aut.edges[s])
			out += "[" + e.guard_label + "] " + std::to_string(e.dst)
				+ "\n";
	}
	out += "--END--\n";
	return out;
}

} // namespace idni::tau_lang
