// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reduction of src/fixpoint_reduction.h over Booleans. Its game reads each
// letter of a word in one way, so it is an automaton: on every word that
// repeats from some step on, the play it makes is won by the system exactly
// where the formula holds, evaluated from the meaning of its operators.

#include "test_init.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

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

// The letters: Boolean functions of reads up to three steps back, by their
// table where they read nothing else.
class letters {
public:
	static constexpr int back = 3;
	using table = std::bitset<1 << 3 * (back + 1)>;
	bool before_start = false;

	letters() { add({ kind::constant, 0, 0 }), add({ kind::constant, 1, 0 }); }
	int read(int name, int k) { return add({ kind::read, name, k }); }
	int fixed(int name, int at) { return add({ kind::fixed, name, at }); }
	int time(int c, int n) { return add({ kind::time, c, n }); }

	int neg(int x) {
		return x <= 1 ? 1 - x : l_[x].k == kind::neg ? l_[x].a
			: add({ kind::neg, x, 0 });
	}
	int conj(int x, int y) {
		if (x == 0 || y == 0) return 0;
		if (x == 1 || x == y) return y;
		return y == 1 ? x : add({ kind::conj, x, y });
	}
	int disj(int x, int y) { return neg(conj(neg(x), neg(y))); }
	int first_steps(int x) const {
		const node& n = l_[x];
		switch (n.k) {
		case kind::constant: return 0;
		case kind::read: return n.b;
		case kind::fixed: case kind::time: return n.b + 1;
		case kind::neg: return first_steps(n.a);
		default: return std::max(first_steps(n.a), first_steps(n.b));
		}
	}
	int last_fixed(int x, int t) { return last(at_time(x, t)); }
	int fixed_step(int x) const { return last(x); }
	int fixed_instance(int x) { return instance(x, last(x), last(x)); }
	int instance(int x, int t, int at) {
		const int y = placed(at_time(x, t), t, at);
		if (y >= 0) return y;
		before_start = true;
		return 0;
	}
	void tick() {}

	// word(name, step) is the value of a stream at a step
	template <typename W>
	bool holds(int x, int t, const W& word) const {
		const node& n = l_[x];
		switch (n.k) {
		case kind::constant: return n.a;
		case kind::read: return word(n.a, t - n.b);
		case kind::neg: return !holds(n.a, t, word);
		case kind::conj: return holds(n.a, t, word) && holds(n.b, t, word);
		default: REQUIRE_MESSAGE(false, "a label reads a fixed step");
			return false;
		}
	}

private:
	enum class kind { constant, read, fixed, time, neg, conj };
	struct node {
		kind k;
		int a, b;
		bool operator<(const node& o) const {
			return std::tie(k, a, b) < std::tie(o.k, o.a, o.b);
		}
	};
	int_vector<node> l_;
	int_vector<std::shared_ptr<table>> tables_;
	std::map<node, int> ids_;
	std::map<std::string, int> by_table_;

	int add(const node& n) {
		if (auto it = ids_.find(n); it != ids_.end()) return it->second;
		std::shared_ptr<table> t;
		if (n.k == kind::constant) {
			t = std::make_shared<table>();
			if (n.a) t->set();
		} else if (n.k == kind::read) {
			REQUIRE(n.b <= back);
			t = std::make_shared<table>();
			for (size_t i = 0; i < t->size(); ++i)
				(*t)[i] = i >> (3 * n.b + n.a) & 1;
		} else if (n.k == kind::neg && tables_[n.a])
			t = std::make_shared<table>(~*tables_[n.a]);
		else if (n.k == kind::conj && tables_[n.a] && tables_[n.b])
			t = std::make_shared<table>(*tables_[n.a] & *tables_[n.b]);
		if (t) {
			auto [it, fresh] = by_table_.try_emplace(t->to_string(),
				(int) l_.size());
			if (!fresh) return ids_[n] = it->second;
		}
		l_.push_back(n), tables_.push_back(t);
		return ids_[n] = (int) l_.size() - 1;
	}
	int last(int x) const {
		const node& n = l_[x];
		switch (n.k) {
		case kind::fixed: return n.b;
		case kind::neg: return last(n.a);
		case kind::conj: return std::max(last(n.a), last(n.b));
		default: return -1;
		}
	}
	int at_time(int x, int t) {
		const node n = l_[x];
		if (n.k == kind::time) return compares(n.a, t, n.b);
		if (n.k == kind::neg) return neg(at_time(n.a, t));
		if (n.k == kind::conj) return conj(at_time(n.a, t), at_time(n.b, t));
		return x;
	}
	// -1 where the value needs a step before the first
	int placed(int x, int t, int at) {
		const node n = l_[x];
		switch (n.k) {
		case kind::read: return t < n.b ? -1 : read(n.a, n.b + at - t);
		case kind::fixed: return read(n.a, at - n.b);
		case kind::neg: {
			const int a = placed(n.a, t, at);
			return a < 0 ? a : neg(a);
		}
		case kind::conj: {
			const int a = placed(n.a, t, at), b = placed(n.b, t, at);
			return a == 0 || b == 0 ? 0 : a < 0 || b < 0 ? -1 : conj(a, b);
		}
		default: return x;
		}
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
	reduction r{ l };
	std::optional<reduced_arena> arena;
	using clause = reduction::clause_expr;
	explicit game(const spec& s) {
		clause c{ s.all ? clause::kind::all : clause::kind::any, -1, {} };
		for (const auto& [f, start] : s.clauses) c.of.push_back(
			{ clause::kind::clause, r.clause(lowered(r, l, f), start), {} });
		solve(c);
	}
	// the operands of the conjunctions and disjunctions on top, each asked at
	// its deepest lookback
	explicit game(const std::string& f) { solve(clauses(parse(f))); }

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
	while (true) {
		if (at <= reduced_arena::environment_wins)
			return at == reduced_arena::system_wins;
		if (auto [it, fresh] = met.try_emplace({ at, t }, priorities.size());
			!fresh) return *std::max_element(priorities.begin()
				+ (std::ptrdiff_t) it->second, priorities.end()) % 2;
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
	id({ a.init, {}, -1 });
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
	return s.won(solver::region(s.v.size(), 1))[0];
}

// ── random formulas ──────────────────────────────────────────────────────

struct generator {
	std::mt19937 rng;
	int back = 0;             // the deepest lookback
	int fixed = 0, times = 0; // per cent of the atoms
	int past_depth = 0;

	size_t to(size_t n) { return rng() % n; }
	template <size_t N>
	std::string pick(const std::array<const char*, N>& xs) { return xs[to(N)]; }
	fm atom() {
		const int r = static_cast<int>(to(100)), name = static_cast<int>(to(3));
		if (r < fixed) return { "fixed", name, (int) to(3), {} };
		if (r < fixed + times) return { "time", (int) to(6), (int) to(3), {} };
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

// every game on `words` random words; the specifications that were reduced
size_t check_words(generator g, size_t specs, size_t words) {
	size_t reduced = 0;
	while (specs--) {
		const spec s = g.specification();
		const std::string shown = text(s);
		CAPTURE(shown);
		const game built(s);
		if (!built.arena) continue;
		++reduced;
		for (size_t i = 0; i < words; ++i) {
			const word w = random_word(g.rng, 8);
			if (accepts(built, w) != meaning(s, w)) {
				CHECK_MESSAGE(false, "the game and the meaning differ");
				return reduced;
			}
		}
	}
	return reduced;
}

const char* refusal(const std::string& f) {
	const game g(f);
	return g.arena ? nullptr : g.r.refused();
}

} // namespace

TEST_SUITE("the game of a reduced formula follows its meaning") {
	TEST_CASE("every temporal operator") {
		CHECK(check_words({ std::mt19937(1) }, 400, 60) > 250);
	}
	TEST_CASE("reads of earlier steps, clauses at their own starts") {
		CHECK(check_words({ std::mt19937(2), 2 }, 400, 60) > 250);
	}
	TEST_CASE("time constraints") {
		CHECK(check_words({ std::mt19937(3), 1, 0, 25 }, 400, 60) > 250);
	}
	TEST_CASE("fixed steps") {
		CHECK(check_words({ std::mt19937(4), 1, 25, 10 }, 400, 60) > 200);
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
	TEST_CASE("reads of other steps") {
		CHECK(wins("(G (| (& p i@1) (& (! p) (! i@1))))"));
		CHECK(wins("(G (| (& p i[0]) (& (! p) (! i[0]))))"));
		CHECK(!wins("(G (| (& p@1 i) (& (! p@1) (! i))))"));
		CHECK(!wins("(& (G (| t>0 (! p))) (G p))"));
	}
}

TEST_SUITE("what is refused") {
	TEST_CASE("no reduction") {
		CHECK(refusal("(G (O (F p)))") != nullptr);
		CHECK(refusal("(F (G (U p q)))") != nullptr);
		CHECK(refusal("(G (-> i (F p)))") == nullptr);
	}
}

TEST_SUITE("the size of the game") {
	auto vertices = [](const std::string& f) {
		const game g(f);
		REQUIRE_MESSAGE(g.arena, f);
		return g.arena->v.size();
	};
	TEST_CASE("what plays alike is one vertex") {
		// the start, then one vertex of each player, and the two sinks
		CHECK(vertices("(G p)") == 5);
		CHECK(vertices("(G (& (W p q) (| p q)))") == 5);
		CHECK(vertices("(& (G (| p q)) (G (| (O i) (H (! i)))))") == 5);
	}
	TEST_CASE("weak untils and their negations do not multiply") {
		CHECK(vertices("(F (! (| (| (U (| p (! p)) i) (W (! p) (! p)))"
			" (-> (W (! q) (! q)) (G (| q i))))))") <= 12);
		CHECK(vertices("(-> (& (W (W p (! q)) (U i (! p)))"
			" (G (F (| i q)))) (G q))") <= 30);
	}
}
