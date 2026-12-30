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
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <random>
#include <ranges>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "fixpoint_reading.h"
#include "fixpoint_reduction.h"
#include "run_product.h"

using namespace idni::tau_lang;

namespace {

template <typename C>
decltype(auto) nth(C& c, int i) { return c[static_cast<size_t>(i)]; }

// A formula over the streams i, p and q. `p@1` is p one step back, `p[2]` p at
// step 2, `t>1` a time constraint. On a finite trace `p+1` is p one step ahead,
// and a star after a read makes it true past the end. `(ex x)` is x as one
// literal, as a comparison under a quantifier is with the time constraint in its
// scope: `(ex (& t>=1 p@1))` is false at step 0.
struct fm {
	std::string op;     // read fixed time true false ex ! & | -> <-> G F U R W O H S T
	int name = 0;       // of a read; the comparison of a time constraint
	int num = 0;        // steps back, the fixed step or the numeral
	std::vector<fm> of;
	bool starred = false;
};

constexpr char stream_names[] = "ipq";
struct ready_for_arena {};
const std::string streams = stream_names;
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

const std::set<std::string> operators = { "ex", "!", "&", "|", "->", "<->", "G",
	"F", "U", "R", "W", "O", "H", "S", "T" };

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
		if (w.size() == 1) return { "read", name, 0, {} };
		const int n = std::stoi(w.substr(2));
		return { w[1] == '[' ? "fixed" : "read", name, w[1] == '+' ? -n : n,
			{}, w.back() == '*' };
	}
	in.get();
	fm f;
	in >> f.op;
	REQUIRE_MESSAGE(operators.contains(f.op), f.op);
	while ((in >> std::ws).peek() != ')') f.of.push_back(parse(in));
	in.get();
	return f;
}
fm parse(const std::string& s) {
	std::istringstream in(s);
	return parse(in);
}

std::string text(const fm& f) {
	const std::string star = f.starred ? "*" : "";
	if (f.op == "read") return std::string(1, nth(streams, f.name))
		+ (f.num > 0 ? "@" + std::to_string(f.num)
			: f.num < 0 ? "+" + std::to_string(-f.num) : "") + star;
	if (f.op == "fixed") return std::string(1, nth(streams, f.name)) + "["
		+ std::to_string(f.num) + "]" + star;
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
	int k = f.op == "read" ? std::max(f.num, 0) : 0;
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
	// The reduction asks for the boundaries and the steady tail together.
	int changes(int x, std::set<int>& at, bool fixed) const {
		int n = 0;
		for (const atom_t& a : atoms_in(x)) {
			if (a.k != kind::read) at.insert({ a.b, a.b + 1 });
			if (!fixed || a.k == kind::fixed)
				n = std::max(n, a.k == kind::read ? a.b : a.b + 1);
		}
		return n;
	}
	int remembered(int i, int) { return atom({ kind::bit, i, 0 }); }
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
	bool reduce_only = false;
	size_t ticks = 0;
	void tick() { ++ticks; }
	size_t size() const { return f_.nodes.size(); }
	// bound_labels is the boundary between reduction and arena construction.
	void grow_at_most(size_t n) {
		if (reduce_only) throw ready_for_arena{};
		f_.grow_at_most(std::min(n, f_.room()));
	}
	bool full() const { return f_.full; }
	void grow_freely() { f_.grow_freely(), f_.full = false; }
	// word(name, step) is the value of a stream at a step
	using values = std::map<int, bool>; // of the bits a player remembers
	template <typename W>
	bool holds(int x, int t, const W& word, const values& bits = {}) const {
		data_bdd::id n = id(x);
		while (n > data_bdd::T) {
			const auto& d = f_.nodes[n];
			const atom_t& a = atoms_[d.var];
			const auto set = a.k == kind::bit ? bits.find(a.a) : bits.end();
			// asked millions of times: only a failure is counted
			if (a.k != kind::read && set == bits.end())
				FAIL("a label reads the step and the bits set before");
			n = (a.k == kind::read ? word(a.a, t - a.b) : set->second)
				? d.hi : d.lo;
		}
		return n == data_bdd::T;
	}
	// the bits that a step sets
	template <typename W>
	values set(const std::vector<std::pair<int, int>>& to, int t,
		const W& word, const values& bits) const
	{
		values out;
		for (const auto& [bit, x] : to) out[bit] = holds(x, t, word, bits);
		return out;
	}

private:
	// `early` is a read of a step before the first
	enum class kind { read, fixed, time, early, clock, bit };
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
	if (f.op == "ex") return a;
	if (f.op == "!") return l.neg(a);
	const int b = as_letter(l, f.of[1]);
	if (f.op == "<->")
		return l.disj(l.conj(a, b), l.conj(l.neg(a), l.neg(b)));
	return f.op == "&" ? l.conj(a, b)
		: l.disj(f.op == "->" ? l.neg(a) : a, b);
}
int lowered(reduction& r, letters& l, const fm& f) {
	if (!is_temporal(f)) {
		const bool fixed = any_in(f, [](const fm& x) {
			return x.op == "fixed"; });
		// a statement over fixed steps is read comparison by comparison
		if (!fixed || f.of.empty())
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
	if (f.op == "<->")
		return r.disj(r.conj(a, b), r.conj(r.neg(a), r.neg(b)));
	if (f.op == "U") return r.until(a, b);
	if (f.op == "R") return r.release(a, b);
	if (f.op == "W") return r.weak_until(a, b);
	return f.op == "S" ? r.since(a, b) : r.trigger(a, b);
}

// The formulas as nodes of fixpoint_reading; q says that the trace goes on.
class written {
	std::vector<fm> fms_;
	std::map<std::string, int> numbers_;
	int make(const char* op, std::vector<int> of) {
		fm f{ op, 0, 0, {} };
		for (int x : of) f.of.push_back(formula(x));
		return number(f);
	}
	static bool any_read(const fm& f, const char* op) {
		return any_in(f, [&](const fm& x) { return x.op == op; });
	}
public:
	static constexpr int alive_stream = 2;
	using node = int;
	const fm& formula(int n) const { return nth(fms_, n); }
	int number(const fm& f) {
		auto [it, fresh] = numbers_.try_emplace(text(f),
			static_cast<int>(fms_.size()));
		if (fresh) fms_.push_back(f);
		return it->second;
	}
	reading_op op(int n) const {
		static const std::map<std::string, reading_op> ops = {
			{ "!", reading_op::neg }, { "&", reading_op::conj },
			{ "|", reading_op::disj }, { "->", reading_op::imply },
			{ "<->", reading_op::equiv }, { "?", reading_op::choice },
			{ "G", reading_op::always }, { "F", reading_op::sometimes },
			{ "U", reading_op::until }, { "W", reading_op::weak_until },
			{ "R", reading_op::release }, { "S", reading_op::since },
			{ "T", reading_op::trigger }, { "O", reading_op::since },
			{ "H", reading_op::trigger } };
		const auto it = ops.find(formula(n).op);
		return it == ops.end() ? reading_op::literal : it->second;
	}
	int operand(int n, int i) {
		// `once x` is `true since x`, `historically x` `false trigger x`
		const fm f = formula(n);
		return f.op == "O" || f.op == "H" ? i ? number(f.of[0])
			: truth(f.op == "O") : number(nth(f.of, i));
	}
	int truth(bool b) { return number({ b ? "true" : "false", 0, 0, {} }); }
	int neg(int x) { return make("!", { x }); }
	int conj(int x, int y) { return make("&", { x, y }); }
	int disj(int x, int y) { return make("|", { x, y }); }
	int temporal(reading_op k, int x, int y) {
		return k == reading_op::always ? make("G", { x })
			: k == reading_op::sometimes ? make("F", { x })
			: make(k == reading_op::until ? "U"
				: k == reading_op::weak_until ? "W"
				: k == reading_op::release ? "R"
				: k == reading_op::since ? "S" : "T", { x, y });
	}
	bool moves(int n) const { return any_read(formula(n), "read"); }
	int ahead(int n) const {
		const fm& f = formula(n);
		return f.op == "read" ? std::max(-f.num, 0) : 0;
	}
	int later(int n, int d) {
		auto moved = [d](auto& self, fm f) -> fm {
			if (f.op == "read" || f.op == "time") f.num += d;
			for (fm& x : f.of) x = self(self, x);
			return f;
		};
		return number(moved(moved, formula(n)));
	}
	bool constant(int n) const {
		return !any_read(formula(n), "read") && !any_read(formula(n), "time");
	}
	int before(int k) { return number({ "time", 0, k, {} }); }
	int at(int k) { return number({ "time", 4, k, {} }); }
	int alive(int d) { return number({ "read", alive_stream, d, {} }); }
	int alive_at(int k) { return number({ "fixed", alive_stream, k, {} }); }
};

// Over finite traces the formula says itself what a read of a step past the end
// is, as Tau writes it into every formula (guard_reads_outside_trace): the plain
// `p+1` is `(& q+1 p+1)`, false there, and `p+1*` is `(| (! q+1) p+1)`, true. So
// is a fixed step the trace does not reach.
fm with_the_end(fm f) {
	if (f.num < 0 ? f.op == "read" : f.num > 0 && f.op == "fixed") {
		const fm there{ f.op, written::alive_stream, f.num, {} };
		if (!std::exchange(f.starred, false))
			return { "&", 0, 0, { there, f } };
		return { "|", 0, 0, { fm{ "!", 0, 0, { there } }, f } };
	}
	f.starred = false;
	for (fm& x : f.of) x = with_the_end(x);
	return f;
}

// clauses joined by one connective, each asked at its own step
struct spec {
	bool all = true;
	std::vector<std::pair<fm, int>> clauses;
};
spec conjuncts(const fm& f) {
	if (f.op != "&") return { true, { { f, lookback(f) } } };
	spec s = conjuncts(f.of[0]);
	for (const auto& c : conjuncts(f.of[1]).clauses) s.clauses.push_back(c);
	return s;
}
std::string text(const spec& s) {
	std::string out = s.all ? "all" : "any";
	for (const auto& [f, start] : s.clauses)
		out += "  " + std::to_string(start) + ": " + text(f);
	return out;
}
reduction::clause_expr clauses(reduction& r, letters& l, const spec& s) {
	using clause = reduction::clause_expr;
	clause c{ s.all ? clause::kind::all : clause::kind::any, -1, {} };
	for (const auto& [f, start] : s.clauses) c.of.push_back(
		{ clause::kind::clause, r.clause(lowered(r, l, f), start), {} });
	return c;
}

struct game;
bool realizable(const game&);
struct game {
	letters l;
	reduction r;
	std::optional<reduced_arena> arena;
	size_t beside_bits = 0; // the vertices of a game with bits, not step by step
	using clause = reduction::clause_expr;
	explicit game(const spec& s, int longest = 64) : r(l, longest) {
		solve(clauses(r, l, s));
	}
	// where the game takes more than so much work, one with the same winner
	game(const spec& s, int longest, size_t work, size_t small = 64)
		: r(l, longest, work)
	{
		arena = r.game(clauses(r, l, s), [&](const reduced_arena& a) {
			arena = a;
			return std::optional<bool>(realizable(*this));
		}, [](size_t) { return std::optional<reduced_arena>(); }, small,
			[](const reduced_arena&, size_t) { return std::optional<bool>(); });
		if (l.before_start) arena.reset();
	}
	// the same with another way to the winner beside it
	template <typename Beside>
	game(const spec& s, size_t work, Beside beside, bool program = false)
		: r(l, 64, work)
	{
		auto won = [&](const reduced_arena& a) {
			arena = a;
			return std::optional<bool>(realizable(*this));
		};
		auto made = r.game(clauses(r, l, s), won,
			[](size_t) { return std::optional<reduced_arena>(); }, 64,
			[](const reduced_arena&, size_t) { return std::optional<bool>(); },
			program, true, beside);
		arena = std::move(made);
		if (l.before_start) arena.reset();
	}
	// the operands of the conjunctions and disjunctions on top, each asked at
	// its deepest lookback
	explicit game(const std::string& f, int longest = 64) : r(l, longest) {
		solve(parts(parse(f)));
	}
	// the clauses over finite traces as fixpoint_reading writes them; with `bits`
	// the flags are bits
	game(const spec& s, bool bits) : r(l) {
		written w;
		fixpoint_reading<written> reading(w, true);
		auto asked = [&](const fixpoint_reading<written>::clause& c) {
			const int x = lowered(r, l, w.formula(c.formula));
			auto of = [&](int n) { return lowered(r, l, w.formula(n)); };
			return clause{ clause::kind::clause, c.until
				? r.clause_until(of(c.until->over), of(c.until->runs), x,
					c.start) : r.clause(x, c.start), {} };
		};
		clause c{ s.all ? clause::kind::all : clause::kind::any, -1, {} };
		for (const auto& [f, _] : s.clauses)
			c.of.push_back(asked(reading.asked(w.number(with_the_end(f)))));
		c = { clause::kind::all, -1,
			{ std::move(c), asked(reading.trace()) } };
		if (!bits) { solve(c); return; }
		solve_bits(c);
	}
	// the game with bits
	static game on_bits(const spec& s, int longest = 64) {
		game g(longest);
		g.solve_bits(clauses(g.r, g.l, s));
		return g;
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
	explicit game(int longest) : r(l, longest) {}
	clause parts(const fm& f) {
		if (f.op != "&" && f.op != "|") return { clause::kind::clause,
			r.clause(lowered(r, l, f), lookback(f)), {} };
		return { f.op == "&" ? clause::kind::all : clause::kind::any, -1,
			{ parts(f.of[0]), parts(f.of[1]) } };
	}
	void solve_bits(const clause& c) {
		arena = r.game_with_bits(c, SIZE_MAX);
		if (l.before_start) arena.reset();
		if (!arena) return;
		beside_bits = arena->v.size();
		arena = step_by_step(*arena, [] {});
	}
	void solve(const clause& c) {
		arena = r.game(c);
		if (l.before_start) arena.reset();
	}
};

// ── words ────────────────────────────────────────────────────────────────

using letter = std::array<bool, sizeof(stream_names) - 1>;
using window = std::array<letter, letters::back>;

letter letter_of(int i, int o) { return { i == 1, (o & 1) != 0, (o & 2) != 0 }; }
window pushed(const letter& now, const window& w) { return { now, w[0], w[1] }; }

// The last loop steps repeat, unrolled until every subformula repeats.
struct word {
	std::vector<letter> steps;
	size_t loop;
	size_t next(size_t t) const {
		return t + 1 < steps.size() ? t + 1 : steps.size() - loop;
	}
};
word random_word(std::mt19937& rng, size_t unroll) {
	auto to = [&](size_t n) { return rng() % n; };
	std::vector<letter> pre(4 + to(4)), loop(1 + to(4));
	const size_t bias = 1 + to(5);
	for (auto* part : { &pre, &loop }) for (auto& x : *part)
		for (bool& b : x) b = to(6) < bias;
	word w{ pre, loop.size() };
	while (unroll--)
		w.steps.insert(w.steps.end(), loop.begin(), loop.end());
	return w;
}

// A nonempty finite trace ends at end. With end == 0 the last loop repeats.
// A read before the first step has any value: a time constraint beside the
// literal decides there.
std::vector<bool> values(const fm& f, const word& w, size_t start, size_t end) {
	const size_t n = end ? end : w.steps.size();
	if (f.op == "ex") return values(f.of[0], w, start, end);
	std::vector<bool> a, b, out(n);
	if (!f.of.empty()) a = values(f.of[0], w, start, end);
	if (f.of.size() > 1) b = values(f.of[1], w, start, end);
	auto each = [&](auto g) {
		for (size_t t = start; t < n; ++t) out[t] = g(t);
	};
	auto later = [&](bool from, auto g) {
		if (end) {
			bool next = from;
			for (size_t t = end; t-- > 0;) out[t] = next = g(t, next);
			return;
		}
		// The least or greatest solution over the steps that repeat.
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
		if (!end) return t >= (size_t) k && nth(w.steps[t - (size_t) k], f.name);
		const int at = (int) t - k;
		return at >= 0 && (at >= (int) end ? f.starred : nth(nth(w.steps, at), f.name));
	});
	else if (f.op == "fixed") each([&](size_t) {
		return end && k >= (int) end ? f.starred : nth(nth(w.steps, k), f.name); });
	else if (f.op == "?") {
		const auto c = values(f.of[2], w, start, end);
		each([&](size_t t) { return a[t] ? b[t] : c[t]; });
	}
	else if (f.op == "time") each([&](size_t t) {
		return compares(f.name, (int) t, k); });
	else if (f.op == "!") each([&](size_t t) { return !a[t]; });
	else if (f.op == "&") each([&](size_t t) { return a[t] && b[t]; });
	else if (f.op == "|") each([&](size_t t) { return a[t] || b[t]; });
	else if (f.op == "->") each([&](size_t t) { return !a[t] || b[t]; });
	else if (f.op == "<->") each([&](size_t t) { return a[t] == b[t]; });
	else if (f.op == "G") later(true, [&](size_t t, bool x) {
		return a[t] && x; });
	else if (f.op == "F") later(false, [&](size_t t, bool x) {
		return a[t] || x; });
	else if (f.op == "U" || f.op == "W")
		later(f.op == "W", [&](size_t t, bool x) { return b[t] || (a[t] && x); });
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
bool meaning(const spec& s, const word& w, size_t end = 0) {
	bool out = s.all;
	for (const auto& [f, start] : s.clauses) {
		const size_t first = end ? 0 : static_cast<size_t>(start);
		const bool x = values(f, w, first, end)[first];
		out = s.all ? out && x : out || x;
	}
	return out;
}

// whether the play of the word is won by the system; every step takes one edge
bool accepts(const game& g, const word& w) {
	const auto& v = g.arena->v;
	auto read = [&](int name, int t) { return nth(nth(w.steps, t), name); };
	letters::values bits;
	std::map<std::tuple<size_t, size_t, letters::values>, size_t> met;
	std::vector<int> priorities;
	size_t at = g.arena->init, t = 0;
	int first = 0; // the steps in layers
	for (const auto& layer : g.arena->layers) first += layer.steps;
	for (int step = 0;; ++step) {
		if (at <= reduced_arena::environment_wins)
			return at == reduced_arena::system_wins;
		if (auto [it, fresh] = met.try_emplace({ at, t, bits },
			priorities.size()); !fresh && step < first) it->second = priorities.size();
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
			if (g.l.holds(e.label, (int) t, read, bits))
				at = e.dst, ++taken;
		REQUIRE(taken == 1);
		bits = g.l.set(moves.bits, (int) t, read, bits);
		t = w.next(t);
	}
}

// ── the game, solved ─────────────────────────────────────────────────────

// the winner of a finite parity game, by the recursion of Zielonka
struct solver {
	struct vertex { int player, priority; std::vector<size_t> to; };
	std::vector<vertex> v;
	std::vector<std::vector<size_t>> from;

	void predecessors() {
		from.resize(v.size());
		for (size_t x = 0; x < v.size(); ++x)
			for (size_t y : v[x].to) from[y].push_back(x);
	}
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
	// the input, -1 for none, and the bits set before
	using key = std::tuple<size_t, window, int, letters::values>;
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
	if (a.layers.empty()) id({ a.init, {}, -1, {} });
	else for (size_t x = 2; x < a.v.size(); ++x)
		if (a.steady[x] && !a.v[x].system)
			for (unsigned n = 0; n < windows; ++n) id({ x, window_of(n), -1, {} });
	while (!todo.empty()) {
		const auto [at, w, input, bits] = todo.back();
		const size_t me = ids.at(todo.back());
		todo.pop_back();
		std::vector<size_t> to;
		if (at <= reduced_arena::environment_wins) to = { me };
		else if (!a.v[at].system) for (int i : { 0, 1 })
			to.push_back(id({ a.v[at].edges[0].dst, w, i, bits }));
		else for (int o = 0; o < 4; ++o) {
			const letter now = letter_of(input, o);
			auto read = [&](int name, int t) {
				REQUIRE(-t <= letters::back);
				return nth(t == 0 ? now : nth(w, -t - 1), name); };
			for (const auto& e : a.v[at].edges)
				if (!g.l.holds(e.label, 0, read, bits)) continue;
				else if (e.dst <= reduced_arena::environment_wins)
					to.push_back(id({ e.dst, {}, -1, {} }));
				else to.push_back(id({ e.dst, pushed(now, w), -1,
					g.l.set(a.v[at].bits, 0, read, bits) }));
		}
		s.v[me].to = to;
	}
	s.predecessors();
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
						const letter now = letter_of(i, o);
						auto read = [&](int name, int t) {
							REQUIRE(-t <= letters::back);
							return nth(t == 0 ? now : nth(w, -t - 1), name); };
						const unsigned to = number(pushed(now, w));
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
	size_t far_off = 0;           // half of the steps named are up to this later
	int same = 0;             // per cent of the operators: `<->`
	size_t events = 0;        // at least so many `G` and `F` over the past

	size_t to(size_t n) { return rng() % n; }
	template <size_t N>
	std::string pick(const std::array<const char*, N>& xs) { return xs[to(N)]; }
	int step() {
		return static_cast<int>(far_off && to(2) ? 3 + to(far_off) : to(3));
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
		if (same && static_cast<int>(to(100)) < same)
			return { "<->", 0, 0, { future(depth - 1), future(depth - 1) } };
		fm f{ pick<11>({ "G", "F", "G", "F", "U", "W", "R", "&", "|", "->",
			"!" }), 0, 0, {} };
		f.of.push_back(future(depth - 1));
		if (f.op != "G" && f.op != "F" && f.op != "!")
			f.of.push_back(future(depth - 1));
		return f;
	}
	// `n` statements that one event decides, some that recur among them
	fm of_events(size_t n) {
		if (n > 1) return { pick<2>({ "&", "|" }), 0, 0,
			{ of_events(n / 2), of_events(n - n / 2) } };
		const fm x = past(1);
		if (to(12) == 0) return { "G", 0, 0, { { "F", 0, 0, { x } } } };
		return { pick<2>({ "G", "F" }), 0, 0, { x } };
	}
	spec specification() {
		past_depth = static_cast<int>(to(4)) - 1;
		if (past_depth < 0) past_depth = 0;
		if (events) {
			spec s{ to(2) != 0, {} };
			for (size_t n = 1 + to(3), i = n; i--;) {
				const fm f = of_events((events + to(4)) / n + 1);
				s.clauses.emplace_back(f, lookback(f));
			}
			return s;
		}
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
	size_t far_off = 0)
{
	for (size_t i = 0; i < words; ++i) {
		const word w = random_word(rng, 8 + far_off);
		const bool got = accepts(g, w), want = meaning(s, w);
		if (got != want) {
			CHECK_MESSAGE(got == want, text(s), ", word ", i);
			return false;
		}
	}
	return true;
}

// Formula and word draws alternate on the same generator. Count only
// reductions for which the whole game exists.
template <typename Check>
size_t check_games(generator& g, size_t specs, int longest, Check check) {
	size_t reduced = 0;
	for (size_t i = 0; i < specs; ++i) {
		const spec s = g.specification();
		INFO("formula ", i, ": ", text(s));
		game whole(s, longest);
		reduced += whole.arena.has_value();
		if (!check(s, whole)) break;
	}
	return reduced;
}

size_t check_words(generator g, size_t specs, size_t words, int longest = 64) {
	return check_games(g, specs, longest, [&](const spec& s, game& built) {
		if (!built.arena) return true;
		if (!agrees(built, s, g.rng, words, g.far_off)) return false;
		if (built.arena->layers.empty()) return true;
		INFO("step by step");
		built.arena = step_by_step(*built.arena, [] {});
		return agrees(built, s, g.rng, words, g.far_off);
	});
}

// Bits must preserve the winner. The explicit solver has bounded lookback.
std::pair<size_t, size_t> check_bits(generator g, size_t specs, size_t words,
	int longest = 64)
{
	size_t with = 0;
	const auto reduced = check_games(g, specs, longest, [&](const spec& s, const game& whole) {
		const game built = game::on_bits(s, longest);
		REQUIRE(whole.arena.has_value() == built.arena.has_value());
		if (!whole.arena) return true;
		with += whole.r.flags() > 0;
		if (!agrees(built, s, g.rng, words, g.far_off)) return false;
		if (!g.far_off) CHECK(realizable(built) == realizable(whole));
		return true;
	});
	return { reduced, with };
}

// every game of the clauses fixpoint_reading writes over finite traces, on random
// words of each length, on the game with bits too
size_t check_reading(generator g, size_t specs, size_t words) {
	size_t reduced = 0;
	auto written_for = [&](auto& self, fm& f) -> void {
		if (f.op == "read" || f.op == "fixed") {
			f.name %= 2;
			if (f.op == "read" && g.to(4) == 0) f.num = -1 - (int) g.to(2);
			f.starred = (f.op == "fixed" || f.num < 0) && g.to(3) == 0;
			// a plain read of an earlier step is false before it, a
			// starred one true
			if (f.op == "read" && f.num > 0) {
				const bool star = g.to(2) == 0;
				const fm since{ "time", star ? 0 : 3, f.num, {} };
				f = { star ? "|" : "&", 0, 0, { since, f } };
				// one literal with its constraint, or two
				if (g.to(3) == 0) f = { "ex", 0, 0, { f } };
				return;
			}
		}
		if ((f.op == "&" || f.op == "|") && g.to(6) == 0) f.op = "<->";
		for (fm& x : f.of) self(self, x);
	};
	while (specs--) {
		spec s = g.specification();
		for (auto& [f, _] : s.clauses) written_for(written_for, f);
		const std::string shown = text(s);
		CAPTURE(shown);
		const game built(s, false);
		if (!built.arena) continue;
		++reduced;
		const game bits(s, true);
		REQUIRE(bits.arena.has_value());
		for (size_t n = 0; n < words; ++n) {
			word w = random_word(g.rng, 8);
			const size_t end = 1 + n % 6;
			for (size_t t = 0; t < w.steps.size(); ++t)
				w.steps[t][written::alive_stream] = t < end;
			const bool means = meaning(s, w, end);
			const bool plain = accepts(built, w);
			const bool got = plain == means ? accepts(bits, w) : plain;
			if (got != means) {
				CHECK_MESSAGE(got == means, "word ", n, ", length ", end,
					plain != means ? ", plain game" : ", game with bits");
				return reduced;
			}
		}
	}
	return reduced;
}

// The game made with little work has the winner of the whole one, and what wins
// it wins the formula, or what loses it loses the formula. The specifications
// reduced and those with another game than their own.
std::pair<size_t, size_t> check_nearby(generator g, size_t specs, size_t words,
	size_t work)
{
	size_t others = 0;
	const auto reduced = check_games(g, specs, 64, [&](const spec& s, const game& whole) {
		const game built(s, 64, work);
		REQUIRE(whole.arena.has_value() == built.arena.has_value());
		if (!whole.arena) return true;
		const bool won = realizable(whole);
		CHECK(realizable(built) == won);
		bool other = false;
		for (size_t n = 0; n < words; ++n) {
			const word w = random_word(g.rng, 8 + g.far_off);
			const bool in = accepts(built, w), means = meaning(s, w);
			other = other || in != means;
			if (won ? in && !means : means && !in) {
				CHECK_MESSAGE(in == means, "word ", n, won ? ", stronger" : ", weaker");
				return false;
			}
		}
		others += other;
		return true;
	});
	return { reduced, others };
}

bool same_arena(const reduced_arena& a, const reduced_arena& b) {
	return a.init == b.init && a.steady == b.steady
		&& std::ranges::equal(a.v, b.v, [](const auto& x, const auto& y) {
			return x.system == y.system && x.priority == y.priority
				&& std::ranges::equal(x.edges, y.edges,
					[](const auto& e, const auto& f) {
						return e.label == f.label && e.dst == f.dst; });
		})
		&& std::ranges::equal(a.layers, b.layers,
			[](const auto& x, const auto& y) {
				return x.steps == y.steps && x.plays == y.plays; });
}

// ── the runs of the core (run_product.h) ─────────────────────────────────

spec negated(const spec& s) {
	spec n{ !s.all, {} };
	for (const auto& [f, start] : s.clauses)
		n.clauses.emplace_back(fm{ "!", 0, 0, { f } }, start);
	return n;
}

// Specifications over the same letters, and the runs of the core of one that
// break another: as the searches find them and, with no search, on the
// positions of the two automata.
struct core_runs {
	using position = std::tuple<size_t, window, int>; // the input, -1 for none
	letters l;

	std::optional<reduced_arena> arena(const spec& s) {
		reduction r(l);
		auto a = r.game(clauses(r, l, s));
		if (!a || l.before_start) return std::nullopt;
		return a->layers.empty() ? a
			: std::optional(step_by_step(*a, [] {}));
	}
	bool holds(int label, const letter& now, const window& w) const {
		return l.holds(label, 0, [&](int name, int t) {
			return nth(t == 0 ? now : w.at(static_cast<size_t>(-t - 1)), name);
		});
	}

	// the positions reached from the first one, of a game or of the automaton
	// of a specification
	struct positions {
		solver s;
		std::map<position, size_t> ids;
		std::vector<position> all;

		bool won() const { return s.won(solver::region(all.size(), 1))[0]; }
	};
	static run_game as_game(const reduced_arena& a) {
		run_game g;
		using chooses = run_game::chooses;
		for (size_t x = 2; x < a.v.size(); ++x) g.add({ a.v[x].system,
			a.v[x].system ? chooses::outputs : chooses::inputs,
			a.v[x].priority, a.v[x].edges });
		g.init = a.init;
		return g;
	}
	positions expand(const run_game& g) const {
		using chooses = run_game::chooses;
		positions p;
		auto id = [&](const position& k) {
			auto [it, fresh] = p.ids.try_emplace(k, p.all.size());
			if (fresh) {
				const auto& x = g.v[std::get<0>(k)];
				p.all.push_back(k);
				p.s.v.push_back({ x.system, x.priority, {} });
			}
			return it->second;
		};
		id({ g.init, {}, -1 });
		for (size_t n = 0; n < p.all.size(); ++n) {
			const auto [at, w, input] = p.all[n];
			std::vector<size_t> to;
			for (const auto& e : g.v[at].edges) {
				if (g.v[at].what != chooses::outputs && e.label != 1)
					FAIL("a choice of inputs has a label");
				if (e.dst == at) to.push_back(n);
				else if (g.v[at].what == chooses::nothing)
					to.push_back(id({ e.dst, w, -1 }));
				else if (g.v[at].what == chooses::inputs)
					for (int i : { 0, 1 }) to.push_back(id({ e.dst, w, i }));
				else for (int o = 0; o < 4; ++o)
					if (const letter now = letter_of(input, o);
						holds(e.label, now, w))
							to.push_back(id({ e.dst, pushed(now, w), -1 }));
			}
			// a search without a move is lost
			if (to.empty()) to.push_back(id(
				{ reduced_arena::environment_wins, {}, -1 }));
			p.s.v[n].to = to;
		}
		p.s.predecessors();
		return p;
	}

	// The positions of both automata together, which each letter moves to one
	// other, over the positions the system wins the game at: a run is a path
	// whose largest priority met for ever is odd in both. A set of positions a
	// path can stay in holds one when both of its largest priorities are odd;
	// else the path must leave out those of the even one.
	struct place {
		size_t a, b;
		window w;
		auto operator<=>(const place&) const = default;
	};
	struct step { size_t to; letter by; };
	struct run { std::vector<letter> steps; size_t loop; };

	// the game of a specification, and the positions the system wins it from
	struct solved {
		const reduced_arena& a;
		positions p;
		solver::region won;
	};
	solved solve(const reduced_arena& a) const {
		positions p = expand(as_game(a));
		auto won = p.s.won(solver::region(p.all.size(), 1));
		return { a, std::move(p), std::move(won) };
	}

	std::optional<run> searched(const solved& game, const reduced_arena& b)
		const
	{
		const reduced_arena& a = game.a;
		auto allowed = [&](size_t x, const window& w) {
			return x == reduced_arena::system_wins
				|| (x != reduced_arena::environment_wins
					&& game.won[game.p.ids.at({ x, w, -1 })]);
		};
		auto moved = [&](const reduced_arena& of, size_t x, const letter& now,
			const window& w)
		{
			if (x <= reduced_arena::environment_wins) return x;
			for (const auto& e : of.v[of.v[x].edges[0].dst].edges)
				if (holds(e.label, now, w)) return e.dst;
			REQUIRE(false);
			return x;
		};
		if (!allowed(a.init, {})) return std::nullopt;
		std::map<place, size_t> ids{ { { a.init, b.init, {} }, 0 } };
		std::vector<place> all{ { a.init, b.init, {} } };
		std::vector<std::vector<step>> to;
		for (size_t n = 0; n < all.size(); ++n) {
			const place at = all[n];
			to.emplace_back();
			for (int m = 0; m < 8; ++m) {
				const letter now = letter_of(m & 1, m >> 1);
				const window w = pushed(now, at.w);
				const place next{ moved(a, at.a, now, at.w),
					moved(b, at.b, now, at.w), w };
				if (!allowed(next.a, w)) continue;
				auto [it, fresh] = ids.try_emplace(next, all.size());
				if (fresh) all.push_back(next);
				to[n].push_back({ it->second, now });
			}
		}
		// a path from x to a place `goal` accepts, of one step or more
		using region = std::vector<char>;
		auto path = [&](size_t x, const region& in, auto goal)
			-> std::optional<std::pair<std::vector<letter>, size_t>>
		{
			std::map<size_t, std::pair<size_t, letter>> from;
			std::vector<size_t> todo{ x };
			for (size_t n = 0; n < todo.size(); ++n)
				for (const step& e : to[todo[n]]) {
					if (!in[e.to] || from.contains(e.to)) continue;
					from[e.to] = { todo[n], e.by };
					if (!goal(e.to)) { todo.push_back(e.to); continue; }
					std::vector<letter> steps;
					size_t y = e.to;
					do steps.push_back(from[y].second), y = from[y].first;
					while (y != x);
					std::ranges::reverse(steps);
					return { { steps, e.to } };
				}
			return std::nullopt;
		};
		// the places of `in` that x reaches and that reach x
		auto around = [&](size_t x, const region& in) {
			region out(all.size());
			std::vector<std::vector<size_t>> from(all.size());
			for (size_t y = 0; y < all.size(); ++y) if (in[y])
				for (const step& e : to[y]) if (in[e.to])
					from[e.to].push_back(y);
			region ahead(all.size()), back(all.size());
			std::vector<size_t> todo{ x };
			while (!todo.empty()) {
				const size_t y = todo.back();
				todo.pop_back();
				for (const step& e : to[y]) if (in[e.to] && !ahead[e.to])
					ahead[e.to] = 1, todo.push_back(e.to);
			}
			todo = { x };
			while (!todo.empty()) {
				const size_t y = todo.back();
				todo.pop_back();
				for (size_t z : from[y]) if (!back[z])
					back[z] = 1, todo.push_back(z);
			}
			for (size_t y = 0; y < all.size(); ++y) out[y] = ahead[y] && back[y];
			return out;
		};
		auto rank = [&](const reduced_arena& of, size_t x) {
			return of.v[x].priority; };
		const region every(all.size(), 1);
		auto look = [&](auto& self, region in) -> std::optional<run> {
			for (size_t x = 0; x < all.size(); ++x) {
				if (!in[x]) continue;
				const region c = around(x, in);
				in[x] = 0;
				if (!c[x]) continue;
				int m = -1, n = -1;
				for (size_t y = 0; y < all.size(); ++y) if (c[y])
					m = std::max(m, rank(a, all[y].a)),
					n = std::max(n, rank(b, all[y].b));
				if (m % 2 == 0 || n % 2 == 0) {
					region less = c;
					for (size_t y = 0; y < all.size(); ++y)
						if ((m % 2 == 0 && rank(a, all[y].a) == m)
							|| (n % 2 == 0 && rank(b, all[y].b) == n))
							less[y] = 0;
					if (auto r = self(self, less)) return r;
				} else {
					run r;
					if (x != 0) r.steps = path(0, every,
						[&](size_t y) { return y == x; })->first;
					const size_t first = r.steps.size();
					size_t at = x;
					for (auto goal : { std::function<bool(size_t)>(
						[&](size_t y) { return rank(a, all[y].a) == m; }),
						std::function<bool(size_t)>([&](size_t y) {
							return rank(b, all[y].b) == n; }),
						std::function<bool(size_t)>([&](size_t y) {
							return y == x; }) })
					{
						const auto go = path(at, c, goal);
						r.steps.insert(r.steps.end(), go->first.begin(),
							go->first.end());
						at = go->second;
					}
					r.loop = r.steps.size() - first;
					return r;
				}
				for (size_t y = 0; y < all.size(); ++y) if (c[y]) in[y] = 0;
			}
			return std::nullopt;
		};
		return look(look, every);
	}
	// whether every step of a word keeps to the positions the system wins
	bool in_core(const solved& game, const word& w) const {
		const auto& [a, p, won] = game;
		size_t at = 0;
		for (const auto& now : w.steps) {
			if (!won[at]) return false;
			const auto [x, before, none] = p.all[at];
			if (x == reduced_arena::system_wins) return true;
			for (const auto& e : a.v[a.v[x].edges[0].dst].edges)
				if (holds(e.label, now, before)) {
					at = p.ids.at({ e.dst, pushed(now, before), -1 });
					break;
				}
		}
		return won[at];
	}
};

struct set_counts { size_t specs = 0, empty = 0, some = 0; };

// Unions of sets of programs, each those that realize one specification `next`
// gives and break up to two others, against a search on the positions of the
// automata, and what that finds against the meaning on words.
set_counts check_sets(generator g, const std::function<spec(generator&)>& next,
	size_t specs, size_t words)
{
	set_counts out;
	while (specs--) {
		core_runs r;
		run_game_maker<letters> make(r.l);
		std::string shown;
		bool usable = true, some = false;
		for (size_t parts = 1 + g.to(3) / 2; usable && parts--;) {
			const spec a = next(g);
			shown += (shown.empty() ? "" : "  OR  ") + text(a);
			const auto game = r.arena(a);
			usable = game && game->v.size() <= 60;
			if (!usable) break;
			std::vector<reduced_arena> breaks;
			const auto solved = r.solve(*game);
			bool all = solved.p.won();
			for (size_t n = g.to(3); usable && n--;) {
				const spec c = next(g);
				shown += "  AND NOT  " + text(c);
				CAPTURE(shown);
				auto b = r.arena(negated(c));
				usable = b && b->v.size() <= 60;
				if (!usable) break;
				const auto run = r.searched(solved, *b);
				all = all && run;
				// the game of c turned round accepts what that of !c does
				if (const auto own = r.arena(c); own) {
					reduced_arena turned = complement(*own);
					CHECK(r.searched(solved, turned).has_value()
						== run.has_value());
					if (turned.v.size() <= 60 && g.to(2))
						b = std::move(turned);
				}
				breaks.push_back(std::move(*b));
				if (run) {
					word w{ run->steps, run->loop };
					for (int k = 0; k < 8 || w.steps.size() < 24; ++k)
						w.steps.insert(w.steps.end(), run->steps.end()
							- (std::ptrdiff_t) run->loop, run->steps.end());
					CHECK(meaning(a, w));
					CHECK(!meaning(c, w));
					CHECK(r.in_core(solved, w));
				} else for (size_t k = 0; k < words; ++k) {
					const word w = random_word(g.rng, 8 + g.far_off);
					if (!meaning(a, w) || meaning(c, w)) continue;
					CHECK(!r.in_core(solved, w));
				}
			}
			if (usable) make.add(*game, breaks);
			some = some || all;
		}
		if (!usable) continue;
		CAPTURE(shown);
		++out.specs, ++(some ? out.some : out.empty);
		CHECK(r.expand(make.made()).won() == some);
	}
	return out;
}

enum class traces { finite, infinite };

void check_winners(traces scope, std::initializer_list<std::pair<bool, std::string>> rows,
	size_t vertex_limit = 0)
{
	for (const auto& [won, formula] : rows) {
		INFO(formula, ", expected winner ", won ? "system" : "environment");
		const game g = scope == traces::finite
			? game(conjuncts(parse(formula)), false) : game(formula);
		REQUIRE(g.arena);
		if (vertex_limit) CHECK(g.arena->v.size() < vertex_limit);
		CHECK(realizable(g) == won);
	}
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
	TEST_CASE("formulas that hold at the same steps") {
		generator g{ std::mt19937(7), 1, 10, 10 };
		g.same = 40;
		CHECK(check_words(g, 400, 60) == 400);
	}
	TEST_CASE("what is asked in bits, not in vertices") {
		generator g{ std::mt19937(8), 1, 10, 10 };
		g.past_over = 20;
		const auto [reduced, with] = check_bits(g, 400, 60);
		CHECK(reduced == 400);
		CHECK(with > 100);
		// stretches of steps that read alike
		g.far_off = 12;
		CHECK(check_bits(g, 200, 60, 1).first == 200);
	}
	TEST_CASE("many events in bits, not in vertices") {
		generator g{ std::mt19937(51), 1, 5, 10 };
		g.events = 8;
		CHECK(check_bits(g, 100, 60).first == 100);
		g.far_off = 12;
		CHECK(check_bits(g, 40, 60, 1).first == 40);
		// each of ten statements breaks at a step of its own
		std::string any = "(G p)";
		for (int k = 1; k < 10; ++k) any = "(| (G p@" + std::to_string(k)
			+ ") " + any + ")";
		const game built = game::on_bits(conjuncts(parse(any)));
		REQUIRE(built.arena);
		CHECK(built.beside_bits < 64);
	}
	// six past operators that each start from what a step before the statement said:
	// one flag for each of these steps, not a statement for each set of their values
	TEST_CASE("the steps behind a statement are remembered") {
		std::string all = "p";
		for (const char* of : { "i[", "p[" }) for (int k = 1; k < 4; ++k) {
			const std::string n = std::to_string(k);
			all = "(& (-> p@" + n + " (O (| (& i q@" + n + ") (& t=3 "
				+ of + std::to_string(k - 1) + "])))) " + all + ")";
		}
		const spec s = conjuncts(parse("(G (-> t>0 " + all + "))"));
		const game built = game::on_bits(s);
		REQUIRE(built.arena);
		CHECK(built.r.flags() < 24);
		const game own(s);
		REQUIRE(own.arena);
		CHECK(realizable(own) == realizable(built));
	}
	TEST_CASE("a stronger or a weaker formula with the same winner") {
		for (unsigned work : { 1u, 300u, 3000u }) {
			CAPTURE(work);
			generator g{ std::mt19937(16 + work), 1, 5, 10 };
			g.past_over = 20;
			const auto [reduced, others] = check_nearby(g, 400, 60, work);
			CHECK(reduced == 400);
			CHECK(others > 0);
		}
	}
	// Each of the values of three steps of i that recurs lets the same value of p
	// recur. The game that follows which of them recur has a vertex for each
	// order of the eight.
	TEST_CASE("goals that each wait for an input") {
		std::string goals = "true";
		for (int k = 0; k < 8; ++k) {
			auto value = [&](const std::string& of) {
				std::string all = "true";
				for (int back = 0; back < 3; ++back) {
					const std::string bit = of + (back
						? "@" + std::to_string(back) : "");
					all = "(& " + all + " " + (k >> back & 1 ? bit
						: "(! " + bit + ")") + ")";
				}
				return "(G (F " + all + "))";
			};
			goals = "(& " + goals + " (-> " + value("i") + " " + value("p") + "))";
		}
		std::mt19937 rng(8);
		for (const bool won : { true, false }) {
			CAPTURE(won);
			// lost where p may not hold twice in a row
			const spec s = conjuncts(parse(won ? goals
				: "(& " + goals + " (G (| (! p) (! p@1))))"));
			const game built(s, 64, size_t{ 3000 });
			REQUIRE(built.arena);
			CHECK(realizable(built) == won);
			CHECK(built.arena->v.size() < 200);
			for (int n = 0; n < 400; ++n) {
				const word w = random_word(rng, 12);
				if (won) CHECK((!accepts(built, w) || meaning(s, w)));
				else CHECK((accepts(built, w) || !meaning(s, w)));
			}
		}
	}
	TEST_CASE("another way to the winner beside the rest of a game") {
		using question = std::function<bool()>;
		generator g{ std::mt19937(31), 1, 5, 10 };
		g.past_over = 20;
		size_t beside = 0, stopped = 0;
		for (size_t n = 0; n < 200; ++n) {
			const spec s = g.specification();
			const std::string shown = text(s);
			CAPTURE(shown);
			const game alone(s, 64, size_t{ 1 });
			if (!alone.arena) continue;
			// the other way has no answer: the rest makes the same game
			size_t calls = 0;
			const game through(s, 1, [&](const auto& rest) {
				++calls;
				CHECK(rest(question([] { return false; })));
				return false;
			});
			CHECK(calls <= 1);
			beside += calls;
			REQUIRE(through.arena.has_value());
			CHECK(same_arena(*alone.arena, *through.arena));
			// the other way ends at once and then has none: made after it
			const game after(s, 1, [&](const auto& rest) {
				stopped += !rest(question([] { return true; }));
				return false;
			});
			REQUIRE(after.arena.has_value());
			CHECK(realizable(after) == realizable(alone));
			// it has one: no game is made
			const game none(s, 1, [&](const auto&) { return true; });
			CHECK(none.arena.has_value() == !calls);
		}
		CHECK(beside > 100);
		CHECK(stopped > 0);
	}
	TEST_CASE("a program takes the first round before the other way is asked") {
		generator g{ std::mt19937(37), 1, 5, 10 };
		g.past_over = 20;
		size_t asked = 0, spared = 0;
		for (size_t n = 0; n < 200; ++n) {
			const spec s = g.specification();
			const std::string shown = text(s);
			CAPTURE(shown);
			if (!game(s, 64, size_t{ 1 }).arena) continue;
			size_t for_verdict = 0, for_program = 0;
			const game verdict(s, 64, [&](const auto&) {
				++for_verdict; return true; });
			const game program(s, 64, [&](const auto&) {
				++for_program; return true; }, true);
			CHECK(for_verdict <= 1);
			CHECK(for_program <= for_verdict);
			CHECK(program.arena.has_value() == !for_program);
			asked += for_program, spared += for_verdict - for_program;
			// the other way has nothing: the program is the one without it
			const game alone(s, 64, [](const auto&) { return false; }, true);
			REQUIRE(alone.arena.has_value());
			if (program.arena) CHECK(same_arena(*alone.arena, *program.arena));
		}
		CHECK(asked > 0);
		CHECK(spared > 0);
	}
	TEST_CASE("a formula has the same game each time") {
		generator g{ std::mt19937(29), 1, 5, 10 };
		g.past_over = 20;
		for (size_t n = 0; n < 200; ++n) {
			const spec s = g.specification();
			const std::string shown = text(s);
			CAPTURE(shown);
			for (size_t work : { size_t{ 300 }, reduction::verdict_work }) {
				CAPTURE(work);
				const game once(s, 64, work);
				const game other(g.specification(), 64, work);
				const game again(s, 64, work);
				REQUIRE(once.arena.has_value());
				REQUIRE(again.arena.has_value());
				CHECK(same_arena(*once.arena, *again.arena));
			}
		}
	}
	TEST_CASE("a formula with a game too large to make") {
		const char* f =
			"(R (R (U (R (R (T (O (| q i)) (| i@2 i)) q@2) (| p (H (& p (! "
			"p))))) (F (! (| i@2 (! p))))) (U (| (R (! p@1) i@2) (-> (| p@2 (| "
			"i@1 q)) i@2)) (! i))) (R (W (U (F (| (! i@2) i@2)) (G (| (! q) (| "
			"(& q@1 q@1) q@2)))) (W (T (T (! i) (| (! p@2) (! q@2))) (| i@1 i)) "
			"(& (S (| p (! i)) (& p@2 (| (! i) (! q)))) (| i@1 (| (! p@1) "
			"q))))) (W (U (U (T (& (| p (! i@2)) i@2) p@2) (T (T (! q) i) (! "
			"q))) (& (H (H (| (! q@1) (! p)))) q)) (R (R (& i@1 q@2) (| (& q (! "
			"p@2)) q@1)) (R (T (O i) (O (& (! p@1) i@1))) (& (! q@1) (! "
			"p@2)))))))";
		const spec s{ true, { { parse(f), 2 } } };
		const game g(s, 64, size_t{1} << 16);
		REQUIRE(g.arena);
		CHECK(realizable(g));
		CHECK(g.arena->v.size() < 1000);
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
	TEST_CASE("invariants and goals") {
		check_winners(traces::infinite, {
			{ true, "(G (| p i))" }, { false, "(G i)" },
			{ true, "(& (F p) (F (! p)))" }, { false, "(F i)" },
			{ true, "(& (G (F p)) (G (F (! p))))" }, { false, "(G (F (& i p)))" },
			{ true, "(F (G p))" }, { false, "(F (G i))" } });
	}
	TEST_CASE("assumptions") {
		check_winners(traces::infinite, {
			{ true, "(-> (G (F i)) (G (F (& i p))))" },
			{ true, "(-> (F i) (F (& i p)))" }, { false, "(-> (G (F i)) (F (G i)))" },
			{ true, "(-> (F (G i)) (F (G (& i p))))" },
			{ true, "(& (G (| p q)) (-> (G (F i)) (G (F (& i p)))))" } });
	}
	TEST_CASE("responses, untils and past operators") {
		check_winners(traces::infinite, {
			{ true, "(G (-> i (F p)))" }, { false, "(& (F p) (G (-> p (F i))))" },
			{ true, "(& (G (-> i (F p))) (G (F (! p))))" }, { true, "(U (! p) q)" },
			{ false, "(U p i)" }, { true, "(W p i)" }, { true, "(G (-> p (O i)))" },
			{ false, "(& (G (-> p (O i))) (F p))" },
			{ true, "(G (F (| (S p i) (H (! i)))))" } });
	}
	TEST_CASE("formulas that hold at the same steps") {
		check_winners(traces::infinite, {
			{ true, "(G (<-> p i))" }, { true, "(<-> (G (F p)) (G (F i)))" },
			// p and q would tell at some step whether i is still to come
			{ false, "(<-> (F i) (W p q))" },
			{ false, "(<-> (F i) (F (& p (! i))))" } });
	}
	TEST_CASE("an until that holds from some step on") {
		check_winners(traces::infinite, {
			{ true, "(F (G (U (! p) p)))" }, { false, "(F (G (U (! p) i)))" },
			{ true, "(-> (G (F i)) (F (G (U (! p) (& i p)))))" },
			{ false, "(F (G (& (| (! i) (F (& i p))) (| (! p) (F (! i))))))" } });
	}
	TEST_CASE("past operators over future ones that ask much of them") {
		check_winners(traces::infinite, {
			{ true, "(W (H (S (R i (! q)) (G p)))"
				" (R (R (G (! q)) (O (! q))) (H (F (! p)))))" },
			{ true, "(R (S i (F q)) (-> (F p) (H (W q (G i)))))" },
			{ false, "(U (T (W q i) (! (T (F p) p))) (R i (! i)))" } });
	}
	TEST_CASE("reads of other steps") {
		check_winners(traces::infinite, {
			{ true, "(G (| (& p i@1) (& (! p) (! i@1))))" },
			{ true, "(G (| (& p i[0]) (& (! p) (! i[0]))))" },
			{ false, "(G (| (& p@1 i) (& (! p@1) (! i))))" },
			{ false, "(& (G (| t>0 (! p))) (G p))" } });
	}
}

TEST_SUITE("finite traces") {
	TEST_CASE("every temporal operator, on every length") {
		CHECK(check_reading({ std::mt19937(51) }, 400, 60) == 400);
	}
	TEST_CASE("reads back and ahead, fixed steps, time constraints") {
		CHECK(check_reading({ std::mt19937(52), 2, 15, 10 }, 600, 60)
			== 600);
	}
	TEST_CASE("past operators over future ones") {
		generator g{ std::mt19937(54), 1, 10, 10 };
		g.past_over = 30;
		CHECK(check_reading(g, 400, 60) == 400);
	}
	// i is the input and p the output; the system ends the trace
	TEST_CASE("the system ends the trace") {
		// at the last step both would hold
		check_winners(traces::finite, {
			{ false, "(& (G (F p)) (G (F (! p))))" },
			{ true, "(-> (G (F i)) (F (G i)))" }, { false, "(G i)" },
			{ false, "(F i)" }, { true, "(G p)" },
			// p has to hold while i does not, and the trace may end at once
			{ true, "(G (-> i p))" }, { true, "(U p (| i p))" } });
	}
	TEST_CASE("a read past the end") {
		// at the last step the comparison is false, a starred one true
		check_winners(traces::finite, {
			{ false, "(G p+1)" }, { true, "(G p+1*)" }, { false, "(G (| p+1 i+1))" },
			{ true, "(G (<-> p i+1))" },
			{ true, "(G (| (& p i+1*) (& (! p) (! i+1))))" }, { true, "(F p+1)" },
			{ false, "(F i+1)" }, { true, "(G (! p+1))" }, { true, "p[2]" },
			{ false, "i[2]" }, { true, "i[2]*" } });
	}
	// The constraint that says what a read before the first step is stands in
	// the literal. With a past operator beside it and a read ahead, which makes
	// the clause late, the literal was given a value of its own there.
	TEST_CASE("a literal that holds its own time constraint") {
		check_winners(traces::finite, {
			{ false, "(G (& (ex (& t>=1 p@1)) (O p+1*)))" },
			{ false, "(G (& (& t>=1 p@1) (O p+1*)))" },
			{ true, "(G (& (ex (| t<1 p@1)) (O p+1*)))" },
			{ false, "(& (G (H p+1*)) (G (ex (& t>=1 i@1))))" },
			{ true, "(G (-> (ex (& t>=1 p@1)) (O p+1*)))" },
			{ true, "(F (& (ex (& t>=1 p@1)) (O p+1)))" },
			{ false, "(G (O (& (ex (& t>=1 p@1)) p+1*)))" } });
	}
	TEST_CASE("what is asked at the end is all of a formula") {
		// read over infinite traces their goals recur in too many ways
		check_winners(traces::finite, {
			{ true, "(W (U (G (W p i+2)) (U (G i+2*) (G i+1))) (R (-> (F i+1*)"
				" (G i)) (<-> (U i p) (U i+2* p))))" },
			{ false, "(R (<-> (W (-> i+2 p+2) (G p)) (U (G i) (F i+1))) (<->"
				" (& (-> p+2 i+2) (R p i)) (W (F i+2*) (G p+1))))" } });
		const game g(conjuncts(parse("(U (! (! (W i i+2))) (<-> (G (G p+1))"
			" (-> (U i p) (! p+2))))")), false);
		REQUIRE(g.arena);
		CHECK(realizable(g));
		CHECK(g.r.flags() < 40);
		CHECK(g.arena->v.size() < 200);
	}
	TEST_CASE("what is asked of the end is asked of one step") {
		// eight goals and their opposites, on eight outputs
		std::string f = "(G p)";
		for (int k = 0; k < 8; ++k) {
			const std::string x = "p+" + std::to_string(k);
			f = "(& " + f + " (& (G (F " + x + ")) (G (F (! " + x + ")))))";
		}
		const game g(conjuncts(parse(f)), false);
		REQUIRE(g.arena);
		CHECK(!realizable(g));
		CHECK(g.arena->v.size() < 100);
	}
	TEST_CASE("a step far away") {
		check_winners(traces::finite, {
			{ false, "(G (| t>1000000000 i[1]))" },
			{ true, "(& (G (| t>1000000000 p)) (F t>1000000000))" },
			{ false, "(& (G (| t>1000000000 i)) (F t>1000000000))" },
			// two far steps in one statement, in any brackets
			{ true, "(G (& p (& p[1000] p[1000000])))" },
			{ true, "(G (& (& p p[1000]) p[1000000]))" },
			{ true, "(G (| t<1 (& p (& p[1000] p[1000000]))))" },
			// the end of the trace is no way out: it would come before both
			{ false, "(G (& p (& p[1000000] (! p[1000]))))" },
			{ false, "(G (& p (& i[1000] p[1000000])))" } });
	}
	// a plain read of an earlier step x@k is `t>=k & x@k`, a starred one
	// `t<k | x@k`; on a trace of one step they are false and true
	TEST_CASE("a read before the first step") {
		check_winners(traces::finite, {
			{ false, "(G (& t>=1 p@1))" }, { true, "(G (! (& t>=1 i@1)))" },
			{ true, "(G (| t<1 i@1))" }, { false, "(F (& t>=1 i@1))" },
			{ true, "(F (& t>=1 p@1))" }, { true, "(F (| t<1 i@1))" },
			{ true, "(& (G p) (G (! (& t>=1 p@1))))" },
			{ false, "(& (& (G p) (G (! (& t>=1 p@1)))) (F t>0))" },
			{ false, "(| (G (& t>=1 p@1)) (G (& t>=1 q@1)))" },
			{ false, "(G (& (| t<1 p@1) i[0]))" },
			{ true, "(G (<-> p (& t>=1 i@1)))" } });
	}
}

TEST_SUITE("steps far away") {
	TEST_CASE("a stretch of steps that read alike is one that repeats") {
		generator g{ std::mt19937(31), 1, 20, 20 };
		g.far_off = 12;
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
			game steps(f, 1);
			steps.arena = step_by_step(*steps.arena, [] {});
			CHECK(steps.arena->layers.empty());
			CHECK_MESSAGE(realizable(steps) == is, f);
			++(is ? won : lost);
		}
		CHECK(won > 50);
		CHECK(lost > 50);
		CHECK(repeats > 200);
	}
	TEST_CASE("the last step there is") {
		const std::string turns = "(& (! p[0]) (G (-> t>0 "
			"(| (& p (! p@1)) (& (! p) p@1)))))";
		check_winners(traces::infinite, {
			{ true, "(& " + turns + " p[1073741823])" },
			{ false, "(& " + turns + " p[1073741822])" },
			{ true, "(F t>1000000)" }, { false, "(G t<1000000)" },
			{ true, "(& (G (F p)) p[1073741823])" },
			{ false, "(& (G (F p)) i[1073741823])" },
			{ true, "(G (-> t>=1000000 (& p (! q))))" } }, 100);
	}
	TEST_CASE("a vertex for each step") {
		const auto a = step_by_step(*game("(& (G (-> t>0 (| (& p (! p@1))"
			" (& (! p) p@1)))) (G (-> t>=100000 (F q))))").arena, [] {});
		CHECK(a.layers.empty());
		CHECK(a.v.size() > 200000);
		CHECK(a.v.size() < 200100);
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
	// Each goal remembers whether it is met since the earliest begin. Asked
	// together they would take a flag for each subset of them.
	TEST_CASE("a since over many goals follows each of them alone") {
		letters l;
		l.reduce_only = true;
		reduction r(l);
		int goals = r.letter(1);
		for (int k = 0; k < 14; ++k)
			goals = r.conj(goals, r.sometimes(r.letter(l.read(k, 0))));
		const int x = r.always(r.since(r.always(r.letter(l.read(14, 0))), goals));
		const reduction::clause_expr c{ reduction::clause_expr::kind::clause, r.clause(x, 0) };
		CHECK_THROWS_AS(r.game_within(c, SIZE_MAX - 1), ready_for_arena);
		CHECK(r.flags() <= 6 * 14);
	}
	TEST_CASE("goals of one since that are met at different steps") {
		std::mt19937 rng(3014);
		for (const char* f : {
			"(G (S (G p) (& (F q) (F i))))", "(G (S (F p) (& (F q) (F i))))",
			"(F (& t>=2 (S (G p) (& (F q) (F i)))))",
			"(G (S (| p (G i)) (& (& q (F i)) (F (& p (! q))))))",
			"(F (G (S (U p q) (& (F (G i)) (& (F q) (G p))))))",
			"(G (T (F p) (| (G q) (G i))))",
			"(G (<-> p (S (G i) (& (& (F q) (F (! p))) (W p false)))))",
			"(G (S (G p) (& (W (F q) (F i)) (& (U i (F q)) (F i)))))" })
		{
			CAPTURE(f);
			const spec s = conjuncts(parse(f));
			const game g(s);
			REQUIRE(g.arena.has_value());
			CHECK(agrees(g, s, rng, 200));
		}
	}
	TEST_CASE("a successful reduction pays only a multiple of its steps for another") {
		// Each alternative needs just its last unbroken stretch. Following
		// the disjunction as a whole tries a guard for each subset.
		letters l;
		l.reduce_only = true;
		reduction r(l);
		int alternatives = 0;
		for (int k = 0; k < 14; ++k)
			alternatives = r.disj(alternatives, r.always(r.letter(l.read(k, 0))));
		const int x = r.sometimes(r.conj(r.letter(l.time(3, 1)), alternatives));
		const reduction::clause_expr c{ reduction::clause_expr::kind::clause, r.clause(x, 0) };
		reduction_choices choices;
		const scoped_value recording(reduction_choices::current, &choices);
		l.ticks = 0;
		CHECK_THROWS_AS(r.game_within(c, SIZE_MAX - 1), ready_for_arena);
		CHECK(l.ticks < 8192);
		CHECK(choices.compared > 0);
		CHECK(choices.compared <= 8 * choices.required);
		CHECK(r.flags() <= 14);
	}
	TEST_CASE("an event already reduced as a disjunct is reused on its own") {
		letters l;
		l.reduce_only = true;
		reduction r(l);
		const auto both = clauses(r, l, conjuncts(parse("(F (| (G p) (G q)))")));
		const auto one = clauses(r, l, conjuncts(parse("(F (G p))")));
		CHECK_THROWS_AS(r.game_within(both, SIZE_MAX - 1), ready_for_arena);
		// Asking for the first alternative takes only the ticks of
		// placing the result, just as on its next direct use.
		l.ticks = 0;
		CHECK_THROWS_AS(r.game_within(one, SIZE_MAX - 1), ready_for_arena);
		const size_t first = std::exchange(l.ticks, 0);
		CHECK_THROWS_AS(r.game_within(one, SIZE_MAX - 1), ready_for_arena);
		CHECK(l.ticks == first);
	}
	TEST_CASE("an invariant settles both occurrences of a future test inside the past") {
		std::mt19937 rng(3012);
		for (const char* f : {
			"(& (G (! i)) (F (O (& (| (F i) p) (| (G (F i)) q)))))",
			"(& (F (O (& (| (G (F i)) q) (| (F i) p)))) (G (! i)))",
			"(& (G i) (F (S q (<-> (G i) p))))",
			"(& (G (| t<1 (! i))) (F (& t=1 (O (F i)))))" })
		{
			CAPTURE(f);
			const spec s = conjuncts(parse(f));
			const game g(s);
			REQUIRE(g.arena.has_value());
			// Only the past operator can still need a flag.
			CHECK(g.r.flags() <= 1);
			CHECK(g.r.following_flags() == 0);
			CHECK(agrees(g, s, rng, 100));
		}
	}
	TEST_CASE("a later or optional invariant cannot erase an earlier witness") {
		std::mt19937 rng(3013);
		for (const spec& s : {
			spec{ true, { { parse("(G (! i))"), 2 }, { parse("(O (F i))"), 0 } } },
			spec{ false, { { parse("(G (! i))"), 0 }, { parse("(O (F i))"), 0 } } },
			conjuncts(parse("(& (G (| t<2 (! i))) (F (& t=2 (O (F i)))))")) })
		{
			const game g(s);
			REQUIRE(g.arena.has_value());
			CHECK(agrees(g, s, rng, 100));
		}
	}
	TEST_CASE("a comparison of a fixed step is recalled where a time constraint guards it") {
		// one flag for each comparison and one for each since; told by cases,
		// each comparison would double them
		std::string f = "(S i q)";
		for (size_t k = 1; k < 9; ++k) {
			const std::string n = std::to_string(k);
			f = "(S (& t>=" + n + " i[" + n + "]) " + f + ")";
			const game g("(G (<-> p " + f + "))");
			REQUIRE_MESSAGE(g.arena, f);
			CHECK(g.r.flags() == 2 * k + 1);
		}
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
	// Four waits that begin at different steps are four events. Asked together in every
	// set of them, they were 78 flags.
	TEST_CASE("a way asks only for what needs its operators") {
		std::string waits = "(-> i (U (! i) p))";
		for (const char* x : { "q", "i@1", "q@1" })
			waits = "(& " + waits + " (-> " + x + " (U (! " + x + ") p)))";
		CHECK(game("(G " + waits + ")").r.flags() <= 5);
		CHECK(game("(G (| q (S (<-> i (& (G p) (F (& i (! p))))) (! p))))")
			.r.flags() <= 8);
	}
	// the rules follow these with 13 and 27 flags
	TEST_CASE("of two descriptions the one with fewer flags is taken") {
		CHECK(game("(G (F (! (S (| i (| (F p) (G i))) p))))").r.flags() <= 6);
		CHECK(game("(U (<-> (G p) (O (& i (-> (F p) (G (& p i))))))"
			" (! (S (| (! p) (& (G (! p)) (<-> (G (! p)) (G (! i)))))"
			" (! p))))").r.flags() <= 10);
	}
	// a step of n goals has n ways to go on, not one for each set of them
	TEST_CASE("goals that recur do not multiply") {
		std::string goals = "p";
		for (int k = 0; k < 6; ++k)
			goals = "(& (G (F (& p i@" + std::to_string(k + 1)
				+ "))) (& (G (F (& (! p) q@" + std::to_string(k + 1)
				+ "))) " + goals + "))";
		const game g(goals);
		REQUIRE(g.arena);
		size_t edges = 0;
		for (const auto& v : g.arena->v)
			edges = std::max(edges, v.edges.size());
		CHECK(edges < 40);
	}
	// goals the system can meet at once need no state for what is pending
	TEST_CASE("goals met at once need no memory of the requests") {
		const std::string requests = "(& (G (-> i (F q)))"
			" (& (G (-> (& i@1 (! i)) (F (& q p))))"
			" (& (G (-> (& i@2 i) (F p)))"
			" (G (-> (& i@3 (! i@1)) (F (& q (| p i@1))))))))";
		CHECK(vertices(requests) > 64);
		const game g(conjuncts(parse(requests)), 64, reduction::verdict_work);
		REQUIRE(g.arena);
		CHECK(g.arena->v.size() <= 12);
		CHECK(realizable(g));
	}
	// a program that may hold any of five promises: more than 100 bits, whose labels
	// have tens of millions of nodes
	TEST_CASE("one label takes no more nodes than the work allows") {
		letters l;
		reduction r(l, 64);
		int promises = r.letter(0);
		for (int k = 0; k < 5; ++k) promises = r.disj(promises,
			r.conj(r.letter(l.read(2 * k, 0)),
				r.always(r.letter(l.read(2 * k + 1, 0)))));
		const reduction::clause_expr asked{ reduction::clause_expr::kind::clause,
			r.clause(r.always(promises), 0), {} };
		CHECK(!r.game_with_bits(asked, reduction::program_work));
		CHECK(l.size() < size_t{ 5'000'000 });
		// the letters serve the next game
		CHECK(!l.full());
		const int one = r.clause(r.always(r.letter(l.read(0, 0))), 0);
		CHECK(r.game_with_bits({ reduction::clause_expr::kind::clause, one, {} },
			reduction::program_work));
	}
	TEST_CASE("steps that are refused are not written out") {
		// i or p as at step 20, at every step: with all i before all p in the table,
		// what the first 20 steps ask of step 20 has 2^20 nodes
		letters l;
		reduction r(l, 64);
		for (int name : { 0, 1 }) for (int k = 0; k <= 20; ++k) l.read(name, k);
		const int p = l.read(1, 0), far_off = l.fixed(1, 20);
		const int as_there = l.disj(l.conj(p, far_off),
			l.conj(l.neg(p), l.neg(far_off)));
		const int x = r.always(r.letter(l.disj(l.read(0, 0), as_there)));
		CHECK(!r.game({ reduction::clause_expr::kind::clause, r.clause(x, 0), {} }));
		CHECK(r.refused());
		CHECK(l.size() < size_t{ 1000 });
	}
	TEST_CASE("many steps that wait for one fixed step are left to another way") {
		// i or p as at step n, at each step before n
		auto made = [](int n, size_t most) {
			letters l;
			reduction r(l, 64);
			r.most_waiting = most;
			const int p = l.read(1, 0), later = l.fixed(1, n);
			const int as_there = l.disj(l.conj(p, later),
				l.conj(l.neg(p), l.neg(later)));
			const int x = r.always(r.letter(l.disj(l.time(3, n), // [t >= n]
				l.disj(l.read(0, 0), as_there))));
			const bool game = r.game({ reduction::clause_expr::kind::clause,
				r.clause(x, 0), {} }).has_value();
			CHECK(game == !r.refused());
			return game;
		};
		CHECK(made(8, 8));
		CHECK(!made(9, 8));
		CHECK(made(9, reduction::no_limit));
	}
	TEST_CASE("weak untils and their negations do not multiply") {
		CHECK(vertices("(F (! (| (| (U (| p (! p)) i) (W (! p) (! p)))"
			" (-> (W (! q) (! q)) (G (| q i))))))") <= 12);
		CHECK(vertices("(-> (& (W (W p (! q)) (U i (! p)))"
			" (G (F (| i q)))) (G q))") <= 30);
	}
}

TEST_SUITE("sets of programs, by the runs of the core") {
	size_t of(generator g, size_t specs, size_t words,
		const std::function<spec(generator&)>& next = &generator::specification)
	{
		const set_counts c = check_sets(std::move(g), next, specs, words);
		CHECK(c.some > c.specs / 10);
		CHECK(c.empty > c.specs / 10);
		return c.specs;
	}
	TEST_CASE("every temporal operator") {
		CHECK(of({ std::mt19937(61) }, 200, 40) > 100);
	}
	TEST_CASE("reads of earlier steps, clauses at their own starts") {
		CHECK(of({ std::mt19937(62), 2 }, 100, 40) > 50);
	}
	TEST_CASE("fixed steps and time constraints") {
		CHECK(of({ std::mt19937(63), 1, 15, 10 }, 100, 40) > 50);
	}
	// both automata ask for something that comes again and again
	TEST_CASE("what recurs") {
		auto recurring = [](generator& g) {
			auto part = [&] {
				static const char* const of[]{ "p", "(! p)", "i", "(! i)",
					"(& p i)", "(| p i)", "(<-> p i)", "q" };
				const std::string x = of[g.to(8)];
				return g.to(2) ? "(G (F " + x + "))" : "(F (G " + x + "))";
			};
			std::string f = part();
			for (size_t n = g.to(3); n--;) f = std::string("(")
				+ std::array{ "&", "|", "->" }[static_cast<size_t>(g.to(3))]
				+ " " + part() + " " + f + ")";
			return spec{ true, { { parse(f.c_str()), 0 } } };
		};
		CHECK(of({ std::mt19937(64) }, 120, 10, recurring) > 60);
	}
	// whether a program realizes `a` and none of `broken`: the answers are
	// those of the meaning
	bool some_program(const char* a, const std::vector<const char*>& broken) {
		core_runs r;
		const auto of = [&](const std::string& f) {
			auto game = r.arena({ true, { { parse(f.c_str()), 0 } } });
			REQUIRE(game.has_value());
			return *game;
		};
		// each complement by the game of the negation, and by its own game
		// turned round
		bool some[2];
		for (int turned : { 0, 1 }) {
			std::vector<reduced_arena> breaks;
			for (const char* c : broken) breaks.push_back(turned
				? complement(of(c)) : of("(! " + std::string(c) + ")"));
			run_game_maker<letters> make(r.l);
			make.add(of(a), breaks);
			some[turned] = r.expand(make.made()).won();
		}
		CHECK(some[0] == some[1]);
		return some[1];
	}
	TEST_CASE("a complement accepts the other words") {
		generator g{ std::mt19937(65), 2, 10, 10 };
		size_t in = 0, out = 0;
		for (size_t n = 0; n < 200; ++n) {
			const spec s = g.specification();
			const std::string shown = text(s);
			CAPTURE(shown);
			game built(s);
			REQUIRE(built.arena);
			built.arena = complement(step_by_step(*built.arena, [] {}));
			for (int k = 0; k < 40; ++k) {
				const word w = random_word(g.rng, 8 + g.far_off);
				const bool means = meaning(s, w);
				++(means ? in : out);
				CHECK(accepts(built, w) == !means);
			}
		}
		CHECK(in > 500);
		CHECK(out > 500);
	}
	TEST_CASE("a run meets what is asked and breaks the complement for ever") {
		CHECK(!some_program("(G (F p))", { "(F p)" }));
		CHECK(!some_program("(G (F p))", { "(G (F p))" }));
		CHECK(!some_program("(F (G p))", { "(G (F p))" }));
		CHECK(some_program("(G (F p))", { "(F (G p))" }));
		CHECK(!some_program("(& (G (F p)) (G (F q)))", { "(G (F p))" }));
		CHECK(some_program("(& (G (F p)) (G (F q)))",
			{ "(G (F (& p q)))", "(F (G (| p q)))" }));
		// i need not recur
		CHECK(some_program("(-> (G (F i)) (G (F p)))", { "(G (F p))" }));
		CHECK(!some_program("(-> (G (F i)) (G (F p)))",
			{ "(-> (F (G i)) (G (F p)))" }));
		CHECK(some_program("(F (G (<-> p i)))",
			{ "(-> (G (F i)) (F (G p)))" }));
		CHECK(!some_program("(F (G (<-> p i)))",
			{ "(-> (F (G i)) (F (G p)))" }));
	}
	TEST_CASE("a run no program can make breaks nothing") {
		// after p = 0 at step 0 the next i = 0 would break the first
		CHECK(!some_program("(| p (G i))", { "p" }));
		CHECK(some_program("(| p (G i))", { "(G p)" }));
		CHECK(!some_program("(G i)", { "p" }));
		CHECK(!some_program("(G i)", {}));
	}
	TEST_CASE("each complement has a run of its own") {
		CHECK(some_program("(| p (! p))", { "p", "(! p)" }));
		CHECK(some_program("(G (<-> p i))", { "(G p)", "(G (! p))" }));
		CHECK(!some_program("(G (<-> p i))", { "(G p)", "(-> i p)" }));
	}
	TEST_CASE("no set holds no program") {
		core_runs r;
		run_game_maker<letters> make(r.l);
		CHECK(!r.expand(make.made()).won());
	}
}

// Members with moves to others, each with a label. Two members play alike where they
// have the same labels to members that play alike.
struct moved {
	std::vector<std::vector<std::pair<size_t, int>>> to;
	std::vector<size_t> block;
	size_t count, questions = 0;

	explicit moved(size_t n) : to(n), block(n), count(1) {}
	auto moves() {
		return [this](size_t i) {
			++questions;
			std::set<std::pair<size_t, int>> out;
			for (const auto& [x, label] : to[i]) out.emplace(block[x], label);
			return out;
		};
	}
	size_t by_targets() {
		return refine_by_targets(block, count, moves(), [this](size_t i) {
			return to[i] | std::views::transform(&std::pair<size_t, int>::first); });
	}
};

TEST_SUITE("what plays alike") {
	TEST_CASE("the classes are those of rounds over all members") {
		std::mt19937 random(7);
		auto below = [&](size_t n) { return static_cast<size_t>(random() % n); };
		for (int i = 0; i < 2000; ++i) {
			moved all(1 + below(12));
			for (auto& moves : all.to)
				for (size_t k = below(4); k > 0; --k)
					moves.emplace_back(below(all.to.size()), below(2) ? 1 : 0);
			all.count = initial_blocks(all.block, [&](size_t) { return below(3); });
			moved some = all;
			const size_t classes = refine_by_moves(all.block, all.count, all.moves());
			CHECK(some.by_targets() == classes);
			CHECK(some.block == all.block);
		}
	}
	TEST_CASE("a long chain asks each member a few times") {
		constexpr size_t n = 4096;
		moved chain(n);
		for (size_t i = 1; i < n; ++i) chain.to[i].emplace_back(i - 1, 0);
		CHECK(chain.by_targets() == n);
		CHECK(chain.questions <= 3 * n);
	}
}
