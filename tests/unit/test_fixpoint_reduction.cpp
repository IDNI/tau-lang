// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reduction of src/fixpoint_reduction.h over Booleans. Its game reads each
// letter of a word in one way, so it is an automaton: on every word that
// repeats from some step on, the play it makes is won by the system exactly
// where the formula holds, evaluated from the meaning of its operators.

#include "test_init.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "fixpoint_reduction.h"

using namespace idni::tau_lang;

namespace {

template <typename C>
decltype(auto) nth(C& c, int i) { return c[static_cast<size_t>(i)]; }

// A formula over the streams i, p and q. `p@1` is p one step back, `p[2]` p at
// step 2, `t>1` a time constraint.
struct fm {
	std::string op;     // read fixed time T F ! & | -> G F U R W O H S T
	int name = 0;       // of a read; the comparison of a time constraint
	int num = 0;        // steps back, the fixed step or the numeral
	std::vector<fm> of;
};

const std::string streams = "ipq";
const std::array<std::string, 6> comparisons = { "<", "<=", ">", ">=", "=", "!=" };

bool compares(int c, int t, int n) {
	switch (c) {
	case 0: return t < n;
	case 1: return t <= n;
	case 2: return t > n;
	case 3: return t >= n;
	case 4: return t == n;
	default: return t != n;
	}
}

// `(op x y)`, or an atom
fm parse(std::istringstream& in) {
	std::string w;
	in >> std::ws;
	if (in.peek() != '(') {
		while (in.peek() != EOF && !isspace(in.peek()) && in.peek() != ')')
			w += static_cast<char>(in.get());
		if (w == "true" || w == "false") return { w, 0, 0, {} };
		if (w[0] == 't') {
			const size_t n = w.find_first_of("0123456789");
			for (int c = 0; c < 6; ++c)
				if (nth(comparisons, c) == w.substr(1, n - 1))
					return { "time", c, std::stoi(w.substr(n)), {} };
		}
		const int name = static_cast<int>(streams.find(w[0]));
		return w.size() == 1 ? fm{ "read", name, 0, {} }
			: fm{ w[1] == '@' ? "read" : "fixed", name,
				std::stoi(w.substr(2)), {} };
	}
	in.get();
	fm f;
	in >> f.op;
	while ((in >> std::ws).peek() != ')') f.of.push_back(parse(in));
	in.get();
	return f;
}
fm parse(const std::string& s) {
	std::istringstream in(s);
	return parse(in);
}

std::string text(const fm& f) {
	if (f.op == "read") return std::string(1, nth(streams, f.name))
		+ (f.num ? "@" + std::to_string(f.num) : "");
	if (f.op == "fixed") return std::string(1, nth(streams, f.name)) + "["
		+ std::to_string(f.num) + "]";
	if (f.op == "time") return "t" + nth(comparisons, f.name)
		+ std::to_string(f.num);
	if (f.of.empty()) return f.op;
	std::string s = "(" + f.op;
	for (const fm& x : f.of) s += " " + text(x);
	return s + ")";
}

template <typename P>
bool any_in(const fm& f, P p) {
	return p(f) || std::any_of(f.of.begin(), f.of.end(),
		[&](const fm& x) { return any_in(x, p); });
}
bool is_temporal(const fm& f) {
	return any_in(f, [](const fm& x) {
		return x.op.size() == 1 && x.op != "!" && x.op != "&" && x.op != "|";
	});
}
int lookback(const fm& f) {
	int k = f.op == "read" ? f.num : 0;
	for (const fm& x : f.of) k = std::max(k, lookback(x));
	return k;
}

// The letters: Boolean functions of reads, fixed steps and time constraints.
class letters {
public:
	static constexpr int back = 3; // the deepest lookback the solver plays
	bool before_start = false;

	int read(int name, int k) { return atom({ kind::read, name, k }); }
	int fixed(int name, int at) { return atom({ kind::fixed, name, at }); }
	int time(int c, int n) { return atom({ kind::time, c, n }); }

	int neg(int x) { return number(f_.neg(id(x))); }
	int conj(int x, int y) { return number(f_.conj(id(x), id(y))); }
	int disj(int x, int y) { return number(f_.disj(id(x), id(y))); }
	int first_steps(int x) const {
		int n = 0;
		for (const atom_t& a : atoms_in(x))
			n = std::max(n, a.k == kind::read ? a.b : a.b + 1);
		return n;
	}
	void changes(int x, std::set<int>& at) const {
		for (const atom_t& a : atoms_in(x))
			if (a.k != kind::read) at.insert({ a.b, a.b + 1 });
	}
	int clock() { return atom({ kind::clock, 0, 0 }); }
	int clocked(int x, bool last) {
		return replaced(x, [&](const atom_t& a) {
			return a.k == kind::clock ? int{ last } : atom(a); });
	}
	int last_fixed(int x, int t) { return last(at_time(x, t)); }
	int fixed_step(int x) const { return last(x); }
	int fixed_instance(int x) { return instance(x, last(x), last(x)); }
	int instance(int x, int t, int at) {
		const int y = replaced(at_time(x, t), [&](const atom_t& a) {
			if (a.k == kind::fixed) return read(a.a, at - a.b);
			return t < a.b ? atom({ kind::early, a.a, a.b - t })
				: read(a.a, a.b + at - t);
		});
		for (const atom_t& a : atoms_in(y))
			before_start |= a.k == kind::early;
		return y;
	}
	void tick() {}

	// word(name, step) is the value of a stream at a step
	template <typename W>
	bool holds(int x, int t, const W& word) const {
		data_bdd::id n = id(x);
		while (n > data_bdd::T) {
			const auto& d = f_.nodes[n];
			const atom_t& a = atoms_[d.var];
			REQUIRE_MESSAGE(a.k == kind::read, "a label reads the step alone");
			n = word(a.a, t - a.b) ? d.hi : d.lo;
		}
		return n == data_bdd::T;
	}

private:
	// `early` is a read of a step before the first
	enum class kind { read, fixed, time, early, clock };
	struct atom_t {
		kind k;
		int a, b;
		bool operator==(const atom_t&) const = default;
	};
	data_bdd f_{ data_bdd::max_ids };
	std::vector<atom_t> atoms_;

	static data_bdd::id id(int x) { return static_cast<data_bdd::id>(x); }
	static int number(data_bdd::id n) { return static_cast<int>(n); }
	int atom(const atom_t& a) {
		const auto at = std::find(atoms_.begin(), atoms_.end(), a);
		const auto v = static_cast<uint32_t>(at - atoms_.begin());
		if (at == atoms_.end()) atoms_.push_back(a);
		return number(f_.var(v));
	}
	std::vector<atom_t> atoms_in(int x) const {
		std::vector<data_bdd::id> todo{ id(x) };
		std::set<data_bdd::id> met;
		std::set<uint32_t> vars;
		while (!todo.empty()) {
			const data_bdd::id n = todo.back();
			todo.pop_back();
			if (n <= data_bdd::T || !met.insert(n).second) continue;
			vars.insert(f_.nodes[n].var);
			todo.push_back(f_.nodes[n].lo), todo.push_back(f_.nodes[n].hi);
		}
		std::vector<atom_t> out;
		for (uint32_t v : vars) out.push_back(atoms_[v]);
		return out;
	}
	// x with by(a) for each atom a
	template <typename By>
	int replaced(int x, const By& by) {
		std::map<data_bdd::id, data_bdd::id> done{ { data_bdd::F, data_bdd::F },
			{ data_bdd::T, data_bdd::T } };
		auto go = [&](auto& self, data_bdd::id n) -> data_bdd::id {
			if (auto it = done.find(n); it != done.end()) return it->second;
			const data_bdd::nd d = f_.nodes[n];
			const atom_t a = atoms_[d.var];
			const data_bdd::id lo = self(self, d.lo), hi = self(self, d.hi);
			return done[n] = f_.ite(id(by(a)), hi, lo);
		};
		return number(go(go, id(x)));
	}
	int last(int x) const {
		int n = -1;
		for (const atom_t& a : atoms_in(x))
			if (a.k == kind::fixed) n = std::max(n, a.b);
		return n;
	}
	int at_time(int x, int t) {
		return replaced(x, [&](const atom_t& a) {
			return a.k == kind::time ? int{ compares(a.a, t, a.b) } : atom(a);
		});
	}
};

using reduction = fixpoint_reduction<letters>;

int as_letter(letters& l, const fm& f) {
	if (f.op == "true" || f.op == "false") return f.op == "true";
	if (f.op == "read") return l.read(f.name, f.num);
	if (f.op == "fixed") return l.fixed(f.name, f.num);
	if (f.op == "time") return l.time(f.name, f.num);
	const int a = as_letter(l, f.of[0]);
	if (f.op == "!") return l.neg(a);
	const int b = as_letter(l, f.of[1]);
	return f.op == "&" ? l.conj(a, b)
		: l.disj(f.op == "->" ? l.neg(a) : a, b);
}
int lowered(reduction& r, letters& l, const fm& f) {
	if (!is_temporal(f)) {
		const bool fixed = any_in(f, [](const fm& x) {
			return x.op == "fixed"; });
		const bool moves = any_in(f, [](const fm& x) {
			return x.op == "read" || x.op == "time"; });
		if (!fixed || f.of.empty() || !moves)
			return fixed ? r.fixed(as_letter(l, f)) : r.letter(as_letter(l, f));
	}
	const int a = lowered(r, l, f.of[0]);
	if (f.op == "!") return r.neg(a);
	if (f.op == "G") return r.always(a);
	if (f.op == "F") return r.sometimes(a);
	if (f.op == "O") return r.since(r.letter(1), a);
	if (f.op == "H") return r.trigger(r.letter(0), a);
	const int b = lowered(r, l, f.of[1]);
	if (f.op == "&") return r.conj(a, b);
	if (f.op == "|") return r.disj(a, b);
	if (f.op == "->") return r.disj(r.neg(a), b);
	if (f.op == "U") return r.until(a, b);
	if (f.op == "R") return r.release(a, b);
	if (f.op == "W") return r.weak_until(a, b);
	return f.op == "S" ? r.since(a, b) : r.trigger(a, b);
}

// clauses joined by one connective, each asked at its own step
struct spec {
	bool all = true;
	std::vector<std::pair<fm, int>> clauses;
};
std::string text(const spec& s) {
	std::string out = s.all ? "all" : "any";
	for (const auto& [f, start] : s.clauses)
		out += "  " + std::to_string(start) + ": " + text(f);
	return out;
}
struct game {
	letters l;
	reduction r;
	std::optional<reduced_arena> arena;
	using clause = reduction::clause_expr;
	explicit game(const spec& s, int longest = 64) : r(l, longest) {
		clause c{ s.all ? clause::kind::all : clause::kind::any, -1, {} };
		for (const auto& [f, start] : s.clauses) c.of.push_back(
			{ clause::kind::clause, r.clause(lowered(r, l, f), start), {} });
		solve(c);
	}
	// the operands of the conjunctions and disjunctions on top, each asked at
	// its deepest lookback
	explicit game(const std::string& f, int longest = 64) : r(l, longest) {
		solve(clauses(parse(f)));
	}
	// the vertex an environment vertex plays as at a step
	size_t played(size_t at, int step) const {
		for (const auto& layer : arena->layers) {
			if (step >= layer.steps) { step -= layer.steps; continue; }
			const auto it = layer.plays.find(at);
			REQUIRE((it != layer.plays.end() || arena->steady[at]));
			return it == layer.plays.end() ? at : it->second;
		}
		REQUIRE((arena->layers.empty() || arena->steady[at]));
		return at;
	}

private:
	clause clauses(const fm& f) {
		if (f.op != "&" && f.op != "|") return { clause::kind::clause,
			r.clause(lowered(r, l, f), lookback(f)), {} };
		return { f.op == "&" ? clause::kind::all : clause::kind::any, -1,
			{ clauses(f.of[0]), clauses(f.of[1]) } };
	}
	void solve(const clause& c) {
		arena = r.game(c);
		if (l.before_start) arena.reset();
	}
};

// ── words ────────────────────────────────────────────────────────────────

// a word whose last `loop` steps repeat, long enough that every subformula
// repeats with them
struct word {
	std::vector<std::array<bool, 3>> steps;
	size_t loop;
	size_t next(size_t t) const {
		return t + 1 < steps.size() ? t + 1 : steps.size() - loop;
	}
};
word random_word(std::mt19937& rng, size_t unroll) {
	auto to = [&](size_t n) { return rng() % n; };
	std::vector<std::array<bool, 3>> pre(4 + to(4)), loop(1 + to(4));
	const size_t bias = 1 + to(5);
	for (auto* part : { &pre, &loop }) for (auto& x : *part)
		for (bool& b : x) b = to(6) < bias;
	word w{ pre, loop.size() };
	while (unroll--)
		w.steps.insert(w.steps.end(), loop.begin(), loop.end());
	return w;
}

std::vector<bool> values(const fm& f, const word& w, size_t start) {
	const size_t n = w.steps.size();
	std::vector<bool> a, b, out(n);
	if (f.of.size() > 0) a = values(f.of[0], w, start);
	if (f.of.size() > 1) b = values(f.of[1], w, start);
	auto each = [&](auto g) {
		for (size_t t = start; t < n; ++t) out[t] = g(t);
	};
	// the least or greatest solution over the steps that repeat
	auto later = [&](bool from, auto g) {
		out.assign(n, from);
		for (int pass = 0; pass < 2; ++pass)
			for (size_t t = n; t-- > start;) out[t] = g(t, out[w.next(t)]);
	};
	auto earlier = [&](bool from, auto g) {
		bool before = from;
		for (size_t t = start; t < n; ++t) out[t] = before = g(t, before);
	};
	const int k = f.num;
	if (f.op == "true") each([&](size_t) { return true; });
	else if (f.op == "read") each([&](size_t t) {
		return t >= (size_t) k && nth(w.steps[t - (size_t) k], f.name); });
	else if (f.op == "fixed") each([&](size_t) {
		return nth(nth(w.steps, k), f.name); });
	else if (f.op == "time") each([&](size_t t) {
		return compares(f.name, (int) t, k); });
	else if (f.op == "!") each([&](size_t t) { return !a[t]; });
	else if (f.op == "&") each([&](size_t t) { return a[t] && b[t]; });
	else if (f.op == "|") each([&](size_t t) { return a[t] || b[t]; });
	else if (f.op == "->") each([&](size_t t) { return !a[t] || b[t]; });
	else if (f.op == "G") later(true, [&](size_t t, bool x) {
		return a[t] && x; });
	else if (f.op == "F") later(false, [&](size_t t, bool x) {
		return a[t] || x; });
	else if (f.op == "U") later(false, [&](size_t t, bool x) {
		return b[t] || (a[t] && x); });
	else if (f.op == "W") later(true, [&](size_t t, bool x) {
		return b[t] || (a[t] && x); });
	else if (f.op == "R") later(true, [&](size_t t, bool x) {
		return b[t] && (a[t] || x); });
	else if (f.op == "O") earlier(false, [&](size_t t, bool x) {
		return a[t] || x; });
	else if (f.op == "H") earlier(true, [&](size_t t, bool x) {
		return a[t] && x; });
	else if (f.op == "S") earlier(false, [&](size_t t, bool x) {
		return b[t] || (a[t] && x); });
	else if (f.op == "T") earlier(true, [&](size_t t, bool x) {
		return b[t] && (a[t] || x); });
	return out;
}
bool meaning(const spec& s, const word& w) {
	bool out = s.all;
	for (const auto& [f, start] : s.clauses) {
		const bool x = values(f, w, (size_t) start)[(size_t) start];
		out = s.all ? out && x : out || x;
	}
	return out;
}

// whether the play of the word is won by the system; every step takes one edge
bool accepts(const game& g, const word& w) {
	const auto& v = g.arena->v;
	auto read = [&](int name, int t) { return nth(nth(w.steps, t), name); };
	std::map<std::pair<size_t, size_t>, size_t> met;
	std::vector<int> priorities;
	size_t at = g.arena->init, t = 0;
	int first = 0; // the steps in layers
	for (const auto& layer : g.arena->layers) first += layer.steps;
	for (int step = 0;; ++step) {
		if (at <= reduced_arena::environment_wins)
			return at == reduced_arena::system_wins;
		if (auto [it, fresh] = met.try_emplace({ at, t }, priorities.size());
			!fresh && step < first) it->second = priorities.size();
		else if (!fresh) return *std::max_element(priorities.begin()
				+ (std::ptrdiff_t) it->second, priorities.end()) % 2;
		at = g.played(at, step);
		priorities.push_back(v[at].priority);
		REQUIRE(!v[at].system);
		REQUIRE(v[at].edges.size() == 1);
		const auto& moves = v[v[at].edges[0].dst];
		REQUIRE(moves.system);
		size_t taken = 0;
		for (const auto& e : moves.edges)
			if (g.l.holds(e.label, (int) t, read)) at = e.dst, ++taken;
		REQUIRE(taken == 1);
		t = w.next(t);
	}
}

// ── the game, solved ─────────────────────────────────────────────────────

// the winner of a finite parity game, by the recursion of Zielonka
struct solver {
	struct vertex { int player, priority; std::vector<size_t> to; };
	std::vector<vertex> v;
	std::vector<std::vector<size_t>> from;
	using region = std::vector<char>;

	void attract(const region& in, region& to, int who) const {
		std::vector<size_t> todo;
		std::vector<size_t> open(v.size());
		for (size_t x = 0; x < v.size(); ++x) {
			if (to[x]) todo.push_back(x);
			for (size_t y : v[x].to) if (in[y]) ++open[x];
		}
		while (!todo.empty()) {
			const size_t y = todo.back();
			todo.pop_back();
			for (size_t x : from[y]) {
				if (!in[x] || to[x]) continue;
				if (v[x].player != who && --open[x] > 0) continue;
				to[x] = 1, todo.push_back(x);
			}
		}
	}
	// the vertices of `in` the system wins
	region won(const region& in) const {
		int top = -1;
		for (size_t x = 0; x < v.size(); ++x)
			if (in[x]) top = std::max(top, v[x].priority);
		region none(v.size());
		if (top < 0) return none;
		const int who = top % 2;
		region a(v.size());
		for (size_t x = 0; x < v.size(); ++x)
			a[x] = in[x] && v[x].priority == top;
		attract(in, a, who);
		auto minus = [&](const region& x, const region& y) {
			region out(v.size());
			for (size_t i = 0; i < v.size(); ++i) out[i] = x[i] && !y[i];
			return out;
		};
		const region rest = minus(in, a), system = won(rest);
		region other = who ? minus(rest, system) : system;
		if (std::none_of(other.begin(), other.end(), [](char c) { return c; }))
			return who ? in : none;
		attract(in, other, 1 - who);
		region out = won(minus(in, other));
		if (!who) for (size_t i = 0; i < v.size(); ++i) out[i] |= other[i];
		return out;
	}
};

bool realizable(const game& g) {
	const auto& a = *g.arena;
	using letter = std::array<bool, 3>;
	using window = std::array<letter, letters::back>;
	using key = std::tuple<size_t, window, int>; // the input, -1 for none
	solver s;
	std::map<key, size_t> ids;
	std::vector<key> todo;
	auto id = [&](const key& k) {
		auto [it, fresh] = ids.try_emplace(k, s.v.size());
		if (fresh) {
			const auto& x = a.v[std::get<0>(k)];
			s.v.push_back({ x.system, x.priority, {} });
			todo.push_back(k);
		}
		return it->second;
	};
	auto window_of = [](unsigned n) {
		window w;
		for (auto& l : w) for (bool& b : l) b = n & 1, n >>= 1;
		return w;
	};
	auto number = [](const window& w) {
		unsigned n = 0, bit = 1;
		for (const auto& l : w) for (bool b : l) n |= b ? bit : 0, bit <<= 1;
		return n;
	};
	constexpr unsigned windows = 1u << (3 * letters::back);
	if (a.layers.empty()) id({ a.init, {}, -1 });
	else for (size_t x = 2; x < a.v.size(); ++x)
		if (a.steady[x] && !a.v[x].system)
			for (unsigned n = 0; n < windows; ++n) id({ x, window_of(n), -1 });
	while (!todo.empty()) {
		const auto [at, w, input] = todo.back();
		const size_t me = ids.at(todo.back());
		todo.pop_back();
		std::vector<size_t> to;
		if (at <= reduced_arena::environment_wins) to = { me };
		else if (!a.v[at].system) for (int i : { 0, 1 })
			to.push_back(id({ a.v[at].edges[0].dst, w, i }));
		else for (int o = 0; o < 4; ++o) {
			const letter now{ input == 1, (o & 1) != 0, (o & 2) != 0 };
			auto read = [&](int name, int t) {
				REQUIRE(-t <= letters::back);
				return nth(t == 0 ? now : nth(w, -t - 1), name); };
			for (const auto& e : a.v[at].edges)
				if (g.l.holds(e.label, 0, read)) {
					window next = { now, w[0], w[1] };
					if (e.dst <= reduced_arena::environment_wins) next = {};
					to.push_back(id({ e.dst, next, -1 }));
				}
		}
		s.v[me].to = to;
	}
	s.from.resize(s.v.size());
	for (size_t x = 0; x < s.v.size(); ++x)
		for (size_t y : s.v[x].to) s.from[y].push_back(x);
	const auto won = s.won(solver::region(s.v.size(), 1));
	if (a.layers.empty()) return won[0];
	// back over the layers, where equal regions come again from step to step
	using regions = std::vector<std::vector<bool>>;
	regions at_step(a.v.size(), std::vector<bool>(windows));
	at_step[reduced_arena::system_wins].assign(windows, true);
	for (const auto& [k, n] : ids) if (std::get<2>(k) < 0)
		at_step[std::get<0>(k)][number(std::get<1>(k))] = won[n];
	auto before = [&](const reduced_arena::layer& layer, const regions& x) {
		regions out = x;
		for (const auto& [v, plays] : layer.plays)
			for (unsigned n = 0; n < windows; ++n) {
				const window w = window_of(n);
				bool all = true;
				for (int i : { 0, 1 }) {
					bool some = false;
					for (int o = 0; o < 4; ++o) {
						const letter now{ i == 1, (o & 1) != 0, (o & 2) != 0 };
						auto read = [&](int name, int t) {
							REQUIRE(-t <= letters::back);
							return nth(t == 0 ? now : nth(w, -t - 1), name); };
						const unsigned to = number({ now, w[0], w[1] });
						for (const auto& e : a.v[a.v[plays].edges[0].dst].edges)
							some = some || (g.l.holds(e.label, 0, read)
								&& x[e.dst][to]);
					}
					all = all && some;
				}
				out[v][n] = all;
			}
		return out;
	};
	for (size_t i = a.layers.size(); i-- > 0;) {
		std::map<regions, int> met;
		for (int left = a.layers[i].steps; left > 0; --left) {
			if (auto [it, fresh] = met.try_emplace(at_step, left); !fresh)
				left = (left - 1) % (it->second - left) + 1, met.clear();
			at_step = before(a.layers[i], at_step);
		}
	}
	return at_step[a.init][0];
}

// ── random formulas ──────────────────────────────────────────────────────

struct generator {
	std::mt19937 rng;
	int back = 0;             // the deepest lookback
	int fixed = 0, times = 0; // per cent of the atoms
	int past_depth = 0;
	int past_over = 0;        // per cent of the operators: past over any other
	size_t far = 0;           // half of the steps named are up to this later

	size_t to(size_t n) { return rng() % n; }
	template <size_t N>
	std::string pick(const std::array<const char*, N>& xs) { return xs[to(N)]; }
	int step() {
		return static_cast<int>(far && to(2) ? 3 + to(far) : to(3));
	}
	fm atom() {
		const int r = static_cast<int>(to(100)), name = static_cast<int>(to(3));
		if (r < fixed) return { "fixed", name, step(), {} };
		if (r < fixed + times) return { "time", (int) to(6), step(), {} };
		fm x{ "read", name, (int) to((size_t) back + 1), {} };
		return to(5) < 2 ? fm{ "!", 0, 0, { x } } : x;
	}
	fm data(int depth) {
		if (depth == 0 || to(2)) return atom();
		return { pick<2>({ "&", "|" }), 0, 0,
			{ data(depth - 1), data(depth - 1) } };
	}
	fm past(int depth) {
		if (depth == 0 || to(9) < 5) return data(1);
		fm f{ pick<6>({ "O", "H", "S", "T", "&", "|" }), 0, 0, {} };
		f.of.push_back(past(depth - 1));
		if (f.op != "O" && f.op != "H") f.of.push_back(past(depth - 1));
		return f;
	}
	fm future(int depth) {
		if (depth == 0 || to(7) == 0) return past(past_depth);
		if (past_over && static_cast<int>(to(100)) < past_over) {
			fm f{ pick<4>({ "O", "H", "S", "T" }), 0, 0, {} };
			f.of.push_back(future(depth - 1));
			if (f.op == "S" || f.op == "T") f.of.push_back(future(depth - 1));
			return f;
		}
		fm f{ pick<11>({ "G", "F", "G", "F", "U", "W", "R", "&", "|", "->",
			"!" }), 0, 0, {} };
		f.of.push_back(future(depth - 1));
		if (f.op != "G" && f.op != "F" && f.op != "!")
			f.of.push_back(future(depth - 1));
		return f;
	}
	spec specification() {
		past_depth = static_cast<int>(to(4)) - 1;
		if (past_depth < 0) past_depth = 0;
		spec s{ to(3) != 0, {} };
		for (size_t n = 1 + to(3); n--;) {
			const fm f = future(1 + static_cast<int>(to(3)));
			// a clause starts at its lookback, or later
			s.clauses.emplace_back(f, lookback(f)
				+ (to(4) == 0 && lookback(f) < 2 ? 1 : 0));
		}
		return s;
	}
};

// whether the game accepts the random words that the formula holds on
bool agrees(const game& g, const spec& s, std::mt19937& rng, size_t words,
	size_t far = 0)
{
	while (words--) {
		const word w = random_word(rng, 8 + far);
		if (accepts(g, w) != meaning(s, w)) return false;
	}
	return true;
}

// every game on `words` random words; the specifications that were reduced
size_t check_words(generator g, size_t specs, size_t words, int longest = 64) {
	size_t reduced = 0;
	while (specs--) {
		const spec s = g.specification();
		const std::string shown = text(s);
		CAPTURE(shown);
		const game built(s, longest);
		if (!built.arena) continue;
		++reduced;
		if (!agrees(built, s, g.rng, words, g.far)) {
			CHECK_MESSAGE(false, "the game and the meaning differ");
			return reduced;
		}
	}
	return reduced;
}

} // namespace

TEST_SUITE("the game of a reduced formula follows its meaning") {
	TEST_CASE("every temporal operator") {
		CHECK(check_words({ std::mt19937(1) }, 400, 60) == 400);
	}
	TEST_CASE("reads of earlier steps, clauses at their own starts") {
		CHECK(check_words({ std::mt19937(2), 2 }, 400, 60) == 400);
	}
	TEST_CASE("time constraints") {
		CHECK(check_words({ std::mt19937(3), 1, 0, 25 }, 400, 60) == 400);
	}
	TEST_CASE("fixed steps") {
		CHECK(check_words({ std::mt19937(4), 1, 25, 10 }, 400, 60) == 400);
	}
	TEST_CASE("past operators over future ones") {
		generator g{ std::mt19937(6), 1, 10, 10 };
		g.past_over = 30;
		CHECK(check_words(g, 400, 60) == 400);
	}
	TEST_CASE("a part followed as a whole beside one the rules follow") {
		const char* f = "(U p (W (| (R p@2 q) (U p i)) (-> (F p) (G i@1))))";
		const game g(f);
		REQUIRE(g.arena);
		std::mt19937 rng(8);
		CHECK(agrees(g, { true, { { parse(f), 2 } } }, rng, 1000));
	}
	TEST_CASE("untils under other operators, in any nesting") {
		std::mt19937 rng(5);
		for (const char* f : { "(F (G (U p q)))", "(G (F (G (U p q))))",
			"(F (G (| (U p q) (U q (! p)))))", "(U (U i p) q)",
			"(U (F (R i p)) (G i))", "(W (U (F i) p) (G (! p)))",
			"(U (& (U i p) (U (! i) q)) (G p))", "(R (U p i) (F q))",
			"(U (& (F i) (F (! p))) (& q (G p)))",
			"(U (W (U i p) q) (& i p))",
			"(-> (F (G (U i q))) (F (G (U p (& i q)))))",
			"(F (G (& (| (! i) (F p)) (| (! p) (F (! p))))))",
			// the goal of an until is an until under a weak one, twice
			"(R (G q) (W (U (U p q) (! q)) i))",
			"(U (W (W (U p q) i) q) (W (U p q) i))" })
		{
			const game g(f);
			REQUIRE_MESSAGE(g.arena, f);
			CHECK_MESSAGE(agrees(g, { true, { { parse(f), 0 } } }, rng, 400),
				f);
		}
	}
}

TEST_SUITE("the winner of the game") {
	auto wins = [](const std::string& f) {
		const game g(f);
		REQUIRE_MESSAGE(g.arena, f);
		return realizable(g);
	};
	TEST_CASE("invariants and goals") {
		CHECK(wins("(G (| p i))"));
		CHECK(!wins("(G i)"));
		CHECK(wins("(& (F p) (F (! p)))"));
		CHECK(!wins("(F i)"));
		CHECK(wins("(& (G (F p)) (G (F (! p))))"));
		CHECK(!wins("(G (F (& i p)))"));
		CHECK(wins("(F (G p))"));
		CHECK(!wins("(F (G i))"));
	}
	TEST_CASE("assumptions") {
		CHECK(wins("(-> (G (F i)) (G (F (& i p))))"));
		CHECK(wins("(-> (F i) (F (& i p)))"));
		CHECK(!wins("(-> (G (F i)) (F (G i)))"));
		CHECK(wins("(-> (F (G i)) (F (G (& i p))))"));
		CHECK(wins("(& (G (| p q)) (-> (G (F i)) (G (F (& i p)))))"));
	}
	TEST_CASE("responses, untils and past operators") {
		CHECK(wins("(G (-> i (F p)))"));
		CHECK(!wins("(& (F p) (G (-> p (F i))))"));
		CHECK(wins("(& (G (-> i (F p))) (G (F (! p))))"));
		CHECK(wins("(U (! p) q)"));
		CHECK(!wins("(U p i)"));
		CHECK(wins("(W p i)"));
		CHECK(wins("(G (-> p (O i)))"));
		CHECK(!wins("(& (G (-> p (O i))) (F p))"));
		CHECK(wins("(G (F (| (S p i) (H (! i)))))"));
	}
	TEST_CASE("an until that holds from some step on") {
		CHECK(wins("(F (G (U (! p) p)))"));
		CHECK(!wins("(F (G (U (! p) i)))"));
		CHECK(wins("(-> (G (F i)) (F (G (U (! p) (& i p)))))"));
		CHECK(!wins("(F (G (& (| (! i) (F (& i p))) (| (! p) (F (! i))))))"));
	}
	TEST_CASE("past operators over future ones that ask much of them") {
		CHECK(wins("(W (H (S (R i (! q)) (G p)))"
			" (R (R (G (! q)) (O (! q))) (H (F (! p)))))"));
		CHECK(wins("(R (S i (F q)) (-> (F p) (H (W q (G i)))))"));
		CHECK(!wins("(U (T (W q i) (! (T (F p) p))) (R i (! i)))"));
	}
	TEST_CASE("reads of other steps") {
		CHECK(wins("(G (| (& p i@1) (& (! p) (! i@1))))"));
		CHECK(wins("(G (| (& p i[0]) (& (! p) (! i[0]))))"));
		CHECK(!wins("(G (| (& p@1 i) (& (! p@1) (! i))))"));
		CHECK(!wins("(& (G (| t>0 (! p))) (G p))"));
	}
}

TEST_SUITE("steps far away") {
	TEST_CASE("a stretch of steps that read alike is one that repeats") {
		generator g{ std::mt19937(31), 1, 20, 20 };
		g.far = 12;
		CHECK(check_words(g, 400, 40, 1) == 400);
		g.past_over = 25;
		CHECK(check_words(g, 300, 40, 1) == 300);
	}
	TEST_CASE("the winner is that of the game step by step") {
		// p goes round every step, every second one, or as the input does
		size_t won = 0, lost = 0, repeats = 0;
		for (const char* turn : { "(| (& p (! p@1)) (& (! p) p@1))",
			"(| (& p (! p@2)) (& (! p) p@2))", "(-> p@1 p)",
			"(| (& p i@1) (& (! p) (! i@1)))" })
		for (int at = 3; at < 12; ++at)
		for (const char* asked : { "p", "(! p)", "(& p q)" })
		for (const char* start : { "p[2]", "(! p[2])", "(& p[2] (! p[1]))" }) {
			const std::string n = std::to_string(at);
			const std::string f = std::string("(& ") + start + " (& (G (-> t>2 "
				+ turn + ")) (G (-> (& t>=" + n + " (! t>" + n + ")) "
				+ asked + "))))";
			const game jumps(f, 1), walks(f, 1000);
			REQUIRE_MESSAGE((jumps.arena && walks.arena), f);
			CHECK(walks.arena->layers.empty());
			repeats += !jumps.arena->layers.empty();
			const bool is = realizable(walks);
			CHECK_MESSAGE(realizable(jumps) == is, f);
			++(is ? won : lost);
		}
		CHECK(won > 50);
		CHECK(lost > 50);
		CHECK(repeats > 200);
	}
	TEST_CASE("the last step there is") {
		auto wins = [](const std::string& f) {
			const game g(f);
			REQUIRE_MESSAGE(g.arena, f);
			CHECK(g.arena->v.size() < 100);
			return realizable(g);
		};
		const std::string turns = "(& (! p[0]) (G (-> t>0 "
			"(| (& p (! p@1)) (& (! p) p@1)))))";
		CHECK(wins("(& " + turns + " p[1073741823])"));
		CHECK(!wins("(& " + turns + " p[1073741822])"));
		CHECK(wins("(F t>1000000)"));
		CHECK(!wins("(G t<1000000)"));
		CHECK(wins("(& (G (F p)) p[1073741823])"));
		CHECK(!wins("(& (G (F p)) i[1073741823])"));
		CHECK(wins("(G (-> t>=1000000 (& p (! q))))"));
	}
	TEST_CASE("a deep lookback") {
		CHECK(game("(G (| p@5000 q))").arena->v.size() < 20);
	}
}

TEST_SUITE("the size of the game") {
	auto vertices = [](const std::string& f) {
		const game g(f);
		REQUIRE_MESSAGE(g.arena, f);
		return g.arena->v.size();
	};
	TEST_CASE("what plays alike is one vertex") {
		// one vertex of each player, and the two sinks
		CHECK(vertices("(G p)") == 4);
		CHECK(vertices("(G (& (W p q) (| p q)))") == 4);
		CHECK(vertices("(& (G (| p q)) (G (| (O i) (H (! i)))))") == 4);
	}
	// each literal is a game of its own before they are played together
	TEST_CASE("a since over what stays true needs no flag") {
		CHECK(game("(G (S i (G p)))").r.flags() == 0);
		CHECK(game("(G (S i (F (G p))))").r.flags()
			== game("(F (G p))").r.flags());
	}
	TEST_CASE("an until over weak untils is followed as a whole") {
		CHECK(vertices("(U (& (W q@1 i) (W i p)) (G q))") < 60);
		CHECK(vertices("(U (& (W i@2 i) (W q (& i@1 p[1]))) (G (! q)))")
			< 200);
	}
	// one way to follow each of these has few flags, the other hundreds
	TEST_CASE("the longer of two descriptions is not finished") {
		CHECK(vertices("(U (W (& (U (& i q) (| i (! q))) (G (| (! i) p)))"
			" (R (| q (| p (! q))) (R (! i) (| i (! p)))))"
			" (R (R (& (| p i) (! i)) (& q (! p)))"
			" (W (R p (! i)) (G (| p i)))))") < 80);
		CHECK(vertices("(U (T (& (S (G q) (W q i)) (S (| q p) (F p)))"
			" (! (T (F p) (R (! p) (! p))))) (S (-> (G (O p))"
			" (T (O (! p)) (F i))) (S (R (O i) (H (! i)))"
			" (F (S q (! i))))))") < 10);
	}
	TEST_CASE("weak untils and their negations do not multiply") {
		CHECK(vertices("(F (! (| (| (U (| p (! p)) i) (W (! p) (! p)))"
			" (-> (W (! q) (! q)) (G (| q i))))))") <= 12);
		CHECK(vertices("(-> (& (W (W p (! q)) (U i (! p)))"
			" (G (F (| i q)))) (G q))") <= 30);
	}
}
