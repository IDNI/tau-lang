// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reduction of a temporal formula to a parity game, without a synthesis
// tool. A formula asked at its first step is a Boolean expression over three
// kinds of literals, each about one past formula p:
//   event p       p holds at some step,
//   recurrence p  p holds at infinitely many steps,
//   start p       p holds at the first step.
// `always p` is `!event(!p)`, `always sometimes p` is `recurrence p`, and a
// goal that waits, as `p until q`, is an event whose past formula remembers
// the wait: `q && !(before (once !p))`. Where no such rule applies, and for a
// past operator over a future one, flags follow what the formula still asks of
// the steps ahead. A past formula reads the letters of its step and one flag
// for each `since` in it.
// Each event and recurrence has a small game of its own: is it still to come,
// is it met for ever. The game of the expression walks its residual beside
// them: a literal that one side has won is replaced by its value. The
// recurrences left in a residual are played on the leaves of its Zielonka tree.
//
// Few formulas have a game that is very large. A stronger formula that is won,
// or a weaker one that is lost, often has a small one and the same winner: the
// caller can have the first such game made (game with `won`).
//
// The letters are values of the caller, numbers its class L gives a meaning to:
//   int  neg(int), conj(int, int), disj(int, int)   0 is false, 1 is true
//   int  first_steps(int l)          the steps before l reads alike at each
//   void changes(int l, std::set<int>& at)   adds the steps l reads otherwise
//                                    at than one step before, those it reads
//                                    a fixed step at, and the steps after
//   int  clock()                     true at the last step of a stretch
//   int  clocked(int l, bool last)   l where the clock says that
//   int  last_fixed(int l, int t)    the last fixed step l reads at step t, -1
//                                    for none
//   int  instance(int l, int t, int at)   l of step t as step at >= t reads it
//   int  fixed_step(int l)           the last step a letter over fixed
//                                    steps alone reads
//   int  fixed_instance(int l)       such a letter as that step reads it
//   int  remembered(int i, int l)    bit i as the step before set it; l is a letter
//                                    its value reads, 0 for none
//   void tick()                      called in every loop that can be long
//   size_t size()                    the nodes of the table that holds them

#ifndef __IDNI__TAU__FIXPOINT_REDUCTION_H__
#define __IDNI__TAU__FIXPOINT_REDUCTION_H__

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

/// The parity game of a reduced formula: max parity, odd for the system.
/// Vertex 0 is won by the system, vertex 1 by the environment. An environment
/// vertex chooses the inputs of a step, the system vertex after it the
/// outputs; its labels are letters of that step.
struct reduced_arena {
	struct edge { int label; size_t dst; };
	struct vertex {
		bool system;
		int priority;
		std::vector<edge> edges;
		/// Of a system vertex: the bits that the next step reads, each with
		/// the letter that is its value (L::remembered).
		std::vector<std::pair<int, int>> bits = {};
	};
	static constexpr size_t system_wins = 0, environment_wins = 1;
	std::vector<vertex> v;
	size_t init = 0;
	/// Steps played in a row from the first one: a play that stands at an
	/// environment vertex of `plays` moves at each of them as the vertex it
	/// names. After the last layer, and elsewhere, a vertex plays itself.
	struct layer {
		int steps;
		std::map<size_t, size_t> plays;
	};
	std::vector<layer> layers;
	/// With layers: the vertices no layer matters to any more.
	std::vector<bool> steady;
};

/// The same game without layers, a vertex for each of their steps. @p tick is
/// called at each vertex.
template <typename Tick>
reduced_arena step_by_step(const reduced_arena& a, Tick tick) {
	const size_t last = a.layers.size();
	if (last == 0) return a;
	// a vertex, the layer it is played in and the step there; one no layer
	// matters to stands after them all
	using place = std::tuple<size_t, size_t, int>;
	reduced_arena out;
	std::map<place, size_t> ids;
	std::vector<place> todo;
	auto at = [&](size_t x, size_t layer, int step) {
		if (layer < last && step == a.layers[layer].steps) ++layer, step = 0;
		if (layer == last || a.steady[x]) layer = last, step = 0;
		const auto [it, fresh] = ids.try_emplace({ x, layer, step },
			out.v.size());
		if (fresh) out.v.push_back({ a.v[x].system, a.v[x].priority, {} }),
			todo.emplace_back(x, layer, step);
		return it->second;
	};
	at(reduced_arena::system_wins, last, 0);
	at(reduced_arena::environment_wins, last, 0);
	out.init = at(a.init, 0, 0);
	while (!todo.empty()) {
		const auto [x, layer, step] = todo.back();
		todo.pop_back(), tick();
		size_t plays = x;
		if (layer < last && !a.v[x].system) {
			const auto& in = a.layers[layer].plays;
			if (const auto it = in.find(x); it != in.end()) plays = it->second;
		}
		std::vector<reduced_arena::edge> edges;
		for (const auto& e : a.v[plays].edges) edges.push_back({ e.label,
			at(e.dst, layer, a.v[x].system ? step + 1 : step) });
		auto& v = out.v[ids.at({ x, layer, step })];
		v.edges = std::move(edges), v.bits = a.v[plays].bits;
	}
	return out;
}

// A vector read by the numbers of the reduction, which are ints.
template <typename T>
struct int_vector : std::vector<T> {
	using base = std::vector<T>;
	using base::base, base::operator[];
	decltype(auto) operator[](int i) {
		return base::operator[](static_cast<size_t>(i));
	}
	decltype(auto) operator[](int i) const {
		return base::operator[](static_cast<size_t>(i));
	}
};

template <typename L>
class fixpoint_reduction {
public:
	/// A stretch of more than @p longest steps that read alike is one step of
	/// the game that repeats (reduced_arena::layers).
	/// The first game with `won` asked for gets @p first_work steps of work.
	explicit fixpoint_reduction(L& letters, int longest = 64,
		size_t first_work = verdict_work)
		: l_(letters), longest_(longest), first_work_(first_work)
	{
		false_ = letter(0), true_ = letter(1);
		bottom_ = make_expr({ junction::none, false, about::event, 0, {} });
		top_ = make_expr({ junction::none, true, about::event, 0, {} });
	}

	/// The first work for a verdict, and for a program: the game of a stronger
	/// formula gives one that does more than was asked, so few should need it.
	static constexpr size_t verdict_work = size_t{1} << 13,
		program_work = size_t{1} << 19;
	/// A game of at most so many vertices is played before any other question.
	static constexpr size_t small_game = 64, no_limit = SIZE_MAX;

	/// Why there is no game, nullptr when there is one: a letter that is read
	/// at every step, or at each of a stretch, reads a fixed step beside its
	/// own.
	const char* refused() const { return refused_; }

	// ── formulas, by number ──────────────────────────────────────────────

	int letter(int value) { return make({ op::letter, value, -1 }); }
	/// A letter over fixed steps alone: one value for the whole trace.
	int fixed(int value) {
		return value <= 1 ? letter(value) : make({ op::fixed, value, -1 });
	}
	int neg(int x) {
		const formula f = f_[x];
		if (f.k == op::letter) return letter(l_.neg(f.a));
		if (f.k == op::neg) return f.a;
		if (is_past(x)) return make({ op::neg, x, -1 });
		if (f.k == op::conj) return disj(neg(f.a), neg(f.b));
		if (f.k == op::disj) return conj(neg(f.a), neg(f.b));
		if (auto it = neg_.find(x); it != neg_.end()) return it->second;
		const int p = neg(f.a), q = neg(f.b), both = conj(p, q);
		const int n = f.k == op::since_ahead ? ahead(op::trigger_ahead, p, q)
			: f.k == op::trigger_ahead ? ahead(op::since_ahead, p, q)
			: f.k == op::until ? weak_(q, both) : until_(q, both);
		return neg_.emplace(n, x), neg_[x] = n;
	}
	int conj(int x, int y) { return join(op::conj, x, y); }
	int disj(int x, int y) { return join(op::disj, x, y); }
	int always(int x) { return always_(x); }
	int sometimes(int x) { return until_(true_, x); }
	int until(int x, int y) { return until_(x, y); }
	int weak_until(int x, int y) { return weak_(x, y); }
	int release(int x, int y) { return weak_(y, conj(x, y)); }
	int since(int x, int y) {
		return is_past(x) && is_past(y) ? since_(x, y)
			: ahead(op::since_ahead, x, y);
	}
	int trigger(int x, int y) { return neg(since(neg(x), neg(y))); }

	// ── clauses ──────────────────────────────────────────────────────────

	/// The formula @p x asked at step @p start, reading nothing before it.
	int clause(int x, int start) { return clause_until(-1, -1, x, start); }
	/// The same of a formula that asks nothing from some step on: once the
	/// past formula @p over holds each until in @p x is false, and each weak
	/// until true, at every step. A play where the past formula @p runs fails
	/// up to then is lost.
	int clause_until(int over, int runs, int x, int start) {
		starts_.push_back({ over, runs, x, start });
		return static_cast<int>(starts_.size()) - 1;
	}
	/// The game of a Boolean expression over clauses; nullopt when it is
	/// refused.
	struct clause_expr {
		enum class kind { clause, all, any } k;
		int clause = -1;
		std::vector<clause_expr> of = {};
	};
	std::optional<reduced_arena> game(const clause_expr& c) {
		most_work_ = no_limit;
		return made(c);
	}
	/// For game() with no other way to the winner.
	struct nothing_beside {
		bool operator()(const auto&) const { return false; }
	};
	/// The same, or where that game takes long to make or has more than
	/// @p small vertices, the game of a stronger expression that the system
	/// wins or of a weaker one that it loses: won(a) says whether it wins the
	/// game a, nullopt when that is not known. Every strategy that wins this
	/// game wins the expression too. other(work) may give another game the
	/// caller takes in place of it, made with at most that work. With
	/// @p on_bits, the game with bits is played before those: on_bits(a, work)
	/// is as won(a), but plays with at most that work, and where it answers
	/// the game is a vertex that its winner wins; with @p follow, that game
	/// itself when the system wins, and otherwise the game of the expression
	/// before any other, whatever its size. Without @p near no stronger or
	/// weaker expression is asked: one of a clause_until may ask something
	/// after the end.
	///
	/// @p beside is another way to the winner. Where the first work does not
	/// make the game of the expression, beside(rest) is called once, and
	/// rest(ended) goes on with the search: it returns true when it is
	/// through, and false once ended() has said that the other way has. When
	/// beside returns true the winner is known without a game, and there is
	/// none; otherwise the game is made here.
	template <typename Won, typename Other, typename On_bits,
		typename Beside = nothing_beside>
	std::optional<reduced_arena> game(const clause_expr& c, Won won,
		Other other, size_t small, On_bits on_bits, bool follow = false,
		bool near_by = true, Beside beside = {})
	{
		const int_vector<asked_clause> written = starts_;
		// making a game costs far less a step than playing one, and
		// without @p near its own game is the only other answer
		auto own = [&](size_t work) {
			return game_within(c, near_by ? work : 64 * work); };
		// the game with its flags in bits, where that is much smaller
		auto with_bits = [&](size_t work,
			const std::optional<reduced_arena>& large)
			-> std::optional<reduced_arena>
		{
			auto b = game_with_bits(c, work);
			if (!b || flags_.empty()
				|| (large && b->v.size() >= large->v.size() / 2))
					return std::nullopt;
			const auto wins = on_bits(*b, work);
			if (!wins || (*wins && follow)) return wins ? b : std::nullopt;
			reduced_arena out = sinks();
			out.init = *wins ? reduced_arena::system_wins
				: reduced_arena::environment_wins;
			return out;
		};
		// what is taken instead of the expression's own game: that one is not
		// small, or not made with this work; nullopt when it needs more
		auto instead = [&](size_t work, std::optional<reduced_arena> large)
			-> std::optional<reduced_arena>
		{
			if (auto b = with_bits(work, large)) return b;
			if (!near_by || other_ended_ || (large && follow)) return large;
			for (bool now : { true, false }) {
				auto b = without_waits(c, won, work, now,
					large ? large->v.size() / 2 : no_limit);
				starts_ = written;
				if (b) return b;
			}
			if (auto b = other(work)) return b;
			if (large || other_ended_) return large;
			auto b = nearby(c, won, work);
			starts_ = written;
			return b;
		};
		// the bits ask for just what the formula asks, so a program tries them
		// after a small part of its first work
		const size_t early = std::min(first_work_, 4 * verdict_work);
		auto a = own(early);
		if (!a && !refused_ && early < first_work_) {
			if (auto b = with_bits(early, a)) return b;
			a = own(first_work_);
		}
		if (refused_ || (a && a->v.size() <= small)) return a;
		if (a) return instead(first_work_, std::move(a));
		bool through = false;
		auto rest = [&](const std::function<bool()>& ended) {
			ended_ = ended, other_ended_ = false;
			// the other games of a round take at most a few times its work
			for (size_t work = first_work_; !through && !other_ended_; ) {
				a = instead(work, std::move(a));
				through = a.has_value();
				if (through || other_ended_) break;
				a = own(work *= 4);
				through = refused_ || (a && a->v.size() <= small);
			}
			ended_ = nullptr;
			return through;
		};
		if (beside(rest)) return std::nullopt;
		if (!through) rest(nullptr);
		return a;
	}
	/// The same where nothing but stronger and weaker expressions is asked
	/// beside the other way.
	template <typename Won, typename Beside>
	std::optional<reduced_arena> game(const clause_expr& c, Won won,
		Beside beside)
	{
		return game(c, won,
			[](size_t) { return std::optional<reduced_arena>(); }, small_game,
			[](const reduced_arena&, size_t) { return std::optional<bool>(); },
			false, true, beside);
	}
	/// The game of @p c, nullopt also when it takes more than @p work to make.
	std::optional<reduced_arena> game_within(const clause_expr& c,
		size_t work)
	{
		most_work_ = work;
		return made(c);
	}
	/// The same game with the flags in bits that the player remembers, not in
	/// its vertices: a vertex says what is won, the bits what is asked.
	std::optional<reduced_arena> game_with_bits(const clause_expr& c,
		size_t work)
	{
		in_bits_ = true;
		auto a = game_within(c, work);
		in_bits_ = false;
		return a;
	}
	/// Whether the other game() is one, as far as the first work on it shows.
	bool has_game(const clause_expr& c) {
		most_work_ = first_work_;
		return made(c) || !refused_;
	}
	/// The steps before every one reads alike.
	int steps() const { return from_.empty() ? 0 : from_.back(); }
	size_t flags() const { return flags_.size(); }

private:
	L& l_;
	int longest_;
	size_t first_work_;
	const char* refused_ = nullptr;
	bool in_bits_ = false; // the flags are bits, see game_with_bits

	// The work spent on a game, and the most it may take: past that none is
	// made, and what the functions below return is not used.
	size_t work_ = 0, most_work_ = no_limit;
	// how large the table of the letters was before
	size_t size_ = 0;
	// Whether another way to the winner is through, asked now and then, and
	// whether it was: no more work is done then.
	std::function<bool()> ended_;
	size_t asked_ = 0;
	bool other_ended_ = false;
	void tick() {
		++work_, l_.tick();
		if (ended_ && !other_ended_ && ++asked_ % 64 == 0)
			other_ended_ = ended_();
	}
	// 64 nodes in the table count as a step: with five `since` and a value of the step
	// before, few steps write labels that fill the memory, and with the flags in bits
	// (game_with_bits) there is one label.
	size_t worked() const { return work_ + (l_.size() - size_) / 64; }
	bool spent() const { return other_ended_ || worked() > most_work_; }

	int refuse(const char* why, int value) {
		if (!refused_) refused_ = why;
		return value;
	}

	// ── formulas ─────────────────────────────────────────────────────────

	// the last two read the future in an operand, up to followed();
	// now and before are a since of a clause and its value one step back,
	// by the number of its flag
	enum class op { letter, fixed, neg, conj, disj, since, prev, now, before,
		until, weak, since_ahead, trigger_ahead };
	struct formula {
		op k;
		int a, b;
		bool operator==(const formula&) const = default;
	};
	struct formula_hash {
		size_t operator()(const formula& f) const {
			uint64_t h = static_cast<uint64_t>(f.k);
			for (int x : { f.a, f.b }) h = (h ^ static_cast<uint32_t>(x))
				* 0x9e3779b97f4a7c15u, h ^= h >> 32;
			return static_cast<size_t>(h);
		}
	};
	int_vector<formula> f_;
	int_vector<bool> past_;
	std::unordered_map<formula, int, formula_hash> formula_ids_;
	std::map<int, int> neg_; // of the untils
	int false_ = 0, true_ = 0;

	bool is_past(int x) const { return past_[x]; }
	int make(const formula& f) {
		++work_;
		auto [it, fresh] = formula_ids_.try_emplace(f, (int) f_.size());
		if (!fresh) return it->second;
		bool past = f.k < op::until;
		if (f.k == op::neg || f.k == op::conj || f.k == op::disj)
			past = past_[f.a] && (f.b < 0 || past_[f.b]);
		f_.push_back(f), past_.push_back(past);
		return it->second;
	}
	void operands(op k, int x, std::set<int>& out) const {
		if (f_[x].k == k) operands(k, f_[x].a, out), operands(k, f_[x].b, out);
		else out.insert(x);
	}
	std::unordered_map<int, int> last_steps_; // of the letters over fixed steps
	int last_step_of(int l) {
		const auto [it, fresh] = last_steps_.try_emplace(l, 0);
		if (fresh) it->second = l_.fixed_step(l);
		return it->second;
	}
	// flat and sorted, its letters one, those over fixed steps one for each last
	// step they read, no operand another one implies
	int join(op k, int x, int y) {
		const int unit = k == op::conj ? true_ : false_;
		const int zero = k == op::conj ? false_ : true_;
		if (x == zero || y == zero) return zero;
		if (x == unit || x == y) return y;
		if (y == unit) return x;
		std::set<int> all;
		operands(k, x, all), operands(k, y, all);
		return join(k, all);
	}
	int join(op k, const std::set<int>& all) {
		const int unit = k == op::conj ? true_ : false_;
		const int zero = k == op::conj ? false_ : true_;
		const op other = k == op::conj ? op::disj : op::conj;
		std::set<int> xs;
		int value = k == op::conj ? 1 : 0;
		auto joined_with = [&](int a, int b) {
			return k == op::conj ? l_.conj(a, b) : l_.disj(a, b); };
		std::map<int, int> at_step;
		for (int o : all) {
			const formula f = f_[o];
			if (f.k == op::letter) value = joined_with(value, f.a);
			else if (f.k != op::fixed) xs.insert(o);
			else if (auto [it, fresh] = at_step.try_emplace(
				last_step_of(f.a), f.a); !fresh)
					it->second = joined_with(it->second, f.a);
		}
		for (const auto& [_, a] : at_step) {
			const int o = fixed(a);
			if (o == zero) return zero;
			if (o != unit) xs.insert(o);
		}
		const int l = letter(value);
		if (l == zero) return zero;
		if (l != unit) xs.insert(l);
		for (int o : xs)
			if (f_[o].k == op::neg && xs.contains(f_[o].a)) return zero;
		int out = unit;
		const std::vector<int> each(xs.rbegin(), xs.rend());
		for (int o : each) {
			std::set<int> parts;
			if (f_[o].k == other) operands(other, o, parts);
			if (std::any_of(parts.begin(), parts.end(),
				[&](int p) { return xs.contains(p); })
				|| (!is_past(o) && std::any_of(xs.begin(), xs.end(),
					[&](int p) { return p != o && !is_past(p)
						&& (k == op::conj ? implies(p, o)
							: implies(o, p)); }))) xs.erase(o);
		}
		for (int o : xs) out = out == unit ? o : make({ k, out, o });
		return out;
	}
	// whether the shapes of two formulas show that x implies y
	std::unordered_map<uint64_t, bool> implies_; // by both numbers
	bool implies(int x, int y) {
		if (x == y || x == false_ || y == true_) return true;
		if (x == true_ || y == false_) return false;
		const uint64_t both = static_cast<uint64_t>(x) << 32
			| static_cast<uint64_t>(y);
		if (auto it = implies_.find(both); it != implies_.end())
			return it->second;
		const bool known = implies(x, f_[x], y, f_[y]);
		return implies_[both] = known;
	}
	bool implies(int x, const formula f, int y, const formula g) {
		tick();
		if (f.k == op::letter && g.k == op::letter)
			return l_.conj(f.a, g.a) == f.a;
		if (f.k == op::disj) return implies(f.a, y) && implies(f.b, y);
		if (g.k == op::conj) return implies(x, g.a) && implies(x, g.b);
		if (f.k == op::conj && (implies(f.a, y) || implies(f.b, y)))
			return true;
		if (g.k == op::disj && (implies(x, g.a) || implies(x, g.b)))
			return true;
		const bool waits = f.k == op::until || f.k == op::weak;
		if (waits && implies(f.a, y) && implies(f.b, y)) return true;
		if (g.k != op::until && g.k != op::weak) return false;
		if (implies(x, g.b)) return true;
		return waits && (f.k == op::until || g.k == op::weak)
			&& implies(f.b, y) && (implies(f.a, g.a) || implies(f.a, g.b));
	}
	// p without the disjuncts that imply q: (a || q) until q is a until q
	int without(int p, int q) {
		std::set<int> ps, out;
		operands(op::disj, p, ps);
		for (int x : ps) if (!implies(x, q)) out.insert(x);
		return out.size() == ps.size() ? p : join(op::disj, out);
	}
	int until_(int p, int q) {
		return wait(op::until, p, q);
	}
	// p until q, or p at every step
	int weak_(int p, int q) {
		return wait(op::weak, p, q);
	}
	int wait(op k, int p, int q) {
		p = without(p, q);
		if (q == true_ || p == false_ || p == q) return q;
		if (k == op::until && q == false_) return q;
		if (k == op::weak && p == true_) return p;
		// each step waits or ends
		if (disj(p, q) == true_ && p != true_)
			return k == op::weak ? true_ : until_(true_, q);
		// a goal `sometimes r` and an `always r` waited with stand outside
		std::set<int> goals, holds;
		operands(op::disj, q, goals), operands(op::conj, p, holds);
		int goal = false_, once = false_, hold = true_, ever = true_;
		for (int g : goals) (is_sometimes(g) ? once : goal)
			= disj(is_sometimes(g) ? once : goal, g);
		for (int h : holds) (is_always(h) ? ever : hold)
			= conj(is_always(h) ? ever : hold, h);
		if (once != false_ && !(k == op::until && p == true_))
			return disj(once, wait(k, p, goal));
		if (ever != true_ && !(k == op::weak && q == false_))
			return disj(q, conj(ever, wait(k, hold, q)));
		// p until (p until q), sometimes (p until q)
		if (k == op::until && f_[q].k == k && (f_[q].a == p || p == true_))
			return wait(k, p, f_[q].b);
		// p at every step: `r weak q` says `r || q` there
		if (k == op::weak && q == false_ && f_[p].k == k)
			return f_[p].b == false_ ? p
				: wait(k, disj(f_[p].a, f_[p].b), false_);
		return make({ k, p, q });
	}
	int always_(int x) { return weak_(x, false_); }
	bool is_always(int x) const {
		return f_[x].k == op::weak && f_[x].b == false_;
	}
	int since_(int p, int q) {
		if (q == true_ || q == false_ || p == false_ || p == q) return q;
		p = disj(p, q);
		return make({ op::since, p, q });
	}
	// the value of the past formula x one step back, false at the first one
	int prev(int x) {
		if (x == false_) return x;
		return make({ op::prev, f_[x].k == op::since ? x
			: make({ op::since, false_, x }), -1 });
	}
	bool is_sometimes(int x) const {
		return f_[x].k == op::until && f_[x].a == true_;
	}

	// ── expressions over literals, by number ─────────────────────────────

	enum class junction { none, literal, all, any };
	enum class about { event, recurrence, start };
	struct expr {
		junction j;
		bool holds;             // of a literal; the value of none
		about k;
		int of;                 // the past formula, once placed the row
		std::vector<int> parts; // sorted
		auto key() const { return std::tie(j, holds, k, of, parts); }
		bool operator<(const expr& o) const { return key() < o.key(); }
	};
	int_vector<expr> e_;
	std::map<expr, int> expr_ids_;
	int bottom_ = 0, top_ = 0;

	int make_expr(const expr& e) {
		auto [it, fresh] = expr_ids_.try_emplace(e, (int) e_.size());
		if (fresh) e_.push_back(e);
		return it->second;
	}
	int literal(about k, int of) {
		return make_expr({ junction::literal, true, k, of, {} });
	}
	int past_literal(about k, int p) {
		return p == false_ ? bottom_ : p == true_ ? top_ : literal(k, p);
	}
	std::map<int, int> negated_; // of the connectives, which share operands
	int negated(int e) {
		if (e == top_) return bottom_;
		if (e == bottom_) return top_;
		expr x = e_[e];
		if (x.j == junction::literal)
			return x.holds = !x.holds, make_expr(x);
		if (auto it = negated_.find(e); it != negated_.end())
			return it->second;
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(negated(p));
		const int n = joined(x.j == junction::all ? junction::any
			: junction::all, parts);
		return negated_[e] = n;
	}
	int joined(junction j, const std::vector<int>& xs) {
		const int unit = j == junction::all ? top_ : bottom_;
		const int zero = j == junction::all ? bottom_ : top_;
		std::set<int> out;
		for (int x : xs) {
			if (x == zero) return zero;
			if (x == unit) continue;
			if (e_[x].j == j) out.insert(e_[x].parts.begin(),
				e_[x].parts.end());
			else out.insert(x);
		}
		for (int x : out) if (e_[x].j == junction::literal && e_[x].holds
			&& out.contains(negated(x))) return zero;
		if (out.empty()) return unit;
		if (out.size() == 1) return *out.begin();
		return make_expr({ j, true, about::event, 0,
			{ out.begin(), out.end() } });
	}
	int all(const std::vector<int>& xs) { return joined(junction::all, xs); }
	int any(const std::vector<int>& xs) { return joined(junction::any, xs); }
	void literals(int e, std::vector<int>& out) const {
		if (e_[e].j == junction::literal) out.push_back(e);
		for (int p : e_[e].parts) literals(p, out);
	}

	// ── the reduction ────────────────────────────────────────────────────

	// set where no rule below follows the untils of a formula; what the
	// rules return from there on is not used
	bool no_rule_ = false;
	int no_rule(int value) { return no_rule_ = true, value; }
	bool stopped() { return no_rule_ = no_rule_ || spent(); }

	// event_of(x) is `sometimes x`, recurrence_of(x) `always sometimes x`,
	// at_start(x) x itself, each asked at the first step.

	// The descriptions found, and where there is none: by the rules alone, or
	// with so many flags at most.
	struct found {
		std::map<int, int> known;
		std::set<int> no_rule;
		std::map<int, size_t> too_long;
	};
	template <typename F>
	int once(found& of, int x, F describe) {
		if (stopped()) return bottom_;
		if (auto it = of.known.find(x); it != of.known.end())
			return it->second;
		if (depth_ > 0 ? of.no_rule.contains(x)
			: of.too_long.contains(x) && of.too_long.at(x) >= most_)
				return no_rule(bottom_);
		const int e = describe();
		if (!no_rule_) return of.known[x] = e;
		if (spent()) return bottom_;
		if (depth_ > 0) of.no_rule.insert(x);
		else of.too_long[x] = most_;
		return bottom_;
	}
	found events_, recurrences_, at_starts_;

	// `always sometimes x` and `sometimes always x` have one value for the
	// whole trace, wherever they stand
	bool is_constant(int x) const {
		return (is_always(x) && is_sometimes(f_[x].a))
			|| (is_sometimes(x) && is_always(f_[x].b));
	}
	int constant_in(int x) const {
		return find(x, [&](int y) { return is_constant(y); });
	}
	// each subformula of x that reads the future, once
	void each_of(int x, auto visit) const {
		find(x, [&](int y) { return visit(y), false; });
	}
	// a subformula of x that reads the future and that `is` picks
	int find(int x, auto is) const {
		std::set<int> seen;
		auto in = [&](auto&& self, int y) -> int {
			if (is_past(y) || !seen.insert(y).second) return -1;
			if (is(y)) return y;
			const int a = self(self, f_[y].a);
			return a >= 0 || f_[y].b < 0 ? a : self(self, f_[y].b);
		};
		return in(in, x);
	}
	int constant_value(int x) {
		return is_always(x) ? recurrence_of(f_[f_[x].a].b)
			: negated(recurrence_of(neg(f_[f_[x].b].a)));
	}
	int replaced(int x, int c, int value) {
		return rebuilt(x, [&](int y) {
			return y == c ? value : is_past(y) ? y : -1; });
	}
	int any_of_all(const std::set<int>& xs) {
		std::set<int> parts;
		for (int x : xs) operands(op::disj, x, parts);
		return join(op::disj, parts);
	}
	// each operand of x changed, joined once
	int join_each(op k, int x, auto change) {
		std::set<int> before, after;
		operands(k, x, before);
		for (int o : before) operands(k, change(o), after);
		return join(k, after);
	}
	// x with `by` of the subformulas for which it is not negative
	int rebuilt(int x, auto by) {
		std::map<int, int> done;
		auto in = [&](auto&& self, int y) -> int {
			if (const int v = by(y); v >= 0) return v;
			if (auto it = done.find(y); it != done.end()) return it->second;
			const formula f = f_[y];
			if (f.k == op::conj || f.k == op::disj)
				return done[y] = join_each(f.k, y,
					[&](int o) { return self(self, o); });
			const int a = self(self, f.a);
			const int b = f.b < 0 ? -1 : self(self, f.b);
			return done[y] = f.k == op::neg ? neg(a)
				: f.k == op::prev ? prev(a) : f.k == op::since ? since_(a, b)
				: f.k == op::until ? until_(a, b)
				: f.k == op::weak ? weak_(a, b) : is_past(a) && is_past(b)
				? followed(make({ f.k, a, b })) : ahead(f.k, a, b);
		};
		return in(in, x);
	}
	// value(x) by the two values of a constant in it
	template <typename V>
	int by_constant(int x, V value) {
		const int c = constant_in(x);
		if (c < 0) return no_rule(bottom_);
		const int v = constant_value(c);
		return any({ all({ v, value(replaced(x, c, true_)) }),
			all({ negated(v), value(replaced(x, c, false_)) }) });
	}

	// a disjunct of a formula: a past formula, bodies of always, and untils
	using until_t = std::pair<int, int>;
	struct cube {
		int past;
		std::vector<int> always;
		std::vector<until_t> until;
	};
	template <typename T>
	static void add_new(std::vector<T>& to, const std::vector<T>& from) {
		for (const T& x : from)
			if (std::find(to.begin(), to.end(), x) == to.end())
				to.push_back(x);
	}
	std::vector<cube> cubes(int x) {
		tick();
		if (stopped()) return {};
		const formula f = f_[x];
		if (is_past(x)) return x == false_ ? std::vector<cube>{}
			: std::vector<cube>{ { x, {}, {} } };
		if (is_always(x)) return { { true_, { f.a }, {} } };
		if (f.k == op::until) return { { true_, {}, { { f.a, f.b } } } };
		if (f.k == op::weak) return { { true_, {}, { { f.a, f.b } } },
			{ true_, { f.a }, {} } };
		auto as = cubes(f.a), bs = cubes(f.b);
		std::vector<cube> out;
		if (f.k == op::disj) {
			// the past disjuncts stay one
			int past = false_;
			as.insert(as.end(), bs.begin(), bs.end());
			for (const auto& c : as)
				if (c.always.empty() && c.until.empty())
					past = disj(past, c.past);
			if (past != false_) out.push_back({ past, {}, {} });
			for (const auto& c : as)
				if (!c.always.empty() || !c.until.empty())
					out.push_back(c);
			return absorbed(out);
		}
		for (const auto& a : as) for (const auto& b : bs) {
			tick();
			if (stopped()) return {};
			cube c = a;
			if ((c.past = conj(a.past, b.past)) == false_) continue;
			add_new(c.always, b.always);
			add_new(c.until, b.until);
			if (possible(c)) out.push_back(std::move(c));
		}
		return absorbed(out);
	}
	// whether the past formulas a cube asks at its step agree
	bool possible(const cube& c) {
		int now = c.past;
		for (int b : c.always) if (is_past(b)) now = conj(now, b);
		return now != false_;
	}
	// the cubes that no other one implies
	std::vector<cube> absorbed(const std::vector<cube>& cs) {
		auto within = [](const auto& a, const auto& b) {
			return std::all_of(a.begin(), a.end(), [&](const auto& x) {
				return std::find(b.begin(), b.end(), x) != b.end(); });
		};
		auto implies = [&](const cube& a, const cube& b) {
			return within(b.always, a.always) && within(b.until, a.until)
				&& conj(a.past, b.past) == a.past;
		};
		std::vector<cube> out = cs;
		for (size_t i = out.size(); i-- > 0;) {
			tick();
			for (size_t j = 0; j < out.size(); ++j)
				if (j != i && implies(out[i], out[j])) {
					out.erase(out.begin() + (std::ptrdiff_t) i);
					break;
				}
		}
		return out;
	}
	int formula_of(int past, const std::vector<int>& bodies,
		const std::vector<until_t>& untils)
	{
		int x = past;
		for (int b : bodies) x = conj(x, always_(b));
		for (const auto& [p, q] : untils) x = conj(x, until_(p, q));
		return x;
	}
	std::vector<int> clauses_of(int x) {
		tick();
		if (stopped()) return {};
		const formula f = f_[x];
		if (!is_past(x) && f.k == op::conj) {
			auto out = clauses_of(f.a);
			for (int c : clauses_of(f.b)) out.push_back(c);
			return out;
		}
		if (!is_past(x) && f.k == op::disj) {
			std::vector<int> out;
			const auto bs = clauses_of(f.b);
			for (int a : clauses_of(f.a)) for (int b : bs) {
				tick();
				if (stopped()) return {};
				out.push_back(disj(a, b));
			}
			return out;
		}
		return { x };
	}
	void disjuncts(int x, std::vector<int>& out) {
		const formula f = f_[x];
		if (f.k == op::disj && !is_past(x))
			disjuncts(f.a, out), disjuncts(f.b, out);
		else if (f.k == op::weak && !is_always(x))
			out.push_back(until_(f.a, f.b)), out.push_back(always_(f.a));
		else out.push_back(x);
	}
	std::vector<int> disjuncts(int x) {
		std::vector<int> out;
		return disjuncts(x, out), out;
	}

	int event_of(int x) {
		return once(events_, x, [&] {
			std::vector<int> es;
			for (const cube& c : cubes(x)) es.push_back(event_of(c));
			return any(es);
		});
	}
	int event_of(const cube& c) {
		return or_tracked([&] { return event_by_rule(c); }, [&] {
			return at_start_tracked(until_(true_,
				formula_of(c.past, c.always, c.until))); });
	}
	int event_by_rule(const cube& c) {
		tick();
		if (c.past == false_) return bottom_;
		// invariant: the past formula held from the event on; todo: the
		// clauses held from there on that are not read yet
		int invariant = true_;
		std::vector<int> todo;
		for (int b : c.always) for (int x : clauses_of(b)) todo.push_back(x);
		auto with = [&](int extra) {
			std::vector<int> bodies{ invariant };
			bodies.insert(bodies.end(), todo.begin(), todo.end());
			return event_of(conj(formula_of(c.past, bodies, c.until),
				extra));
		};
		while (!todo.empty()) {
			const int x = todo.back();
			todo.pop_back();
			if (is_past(x)) { invariant = conj(invariant, x); continue; }
			int past = false_, constant = false_, always = false_,
				goal = false_, others = false_;
			bool waits = false;
			std::vector<int> constants;
			const auto ds = disjuncts(x);
			for (int d : ds) {
				if (is_constant(d)) {
					constants.push_back(d);
					constant = disj(constant, d);
					continue;
				}
				others = disj(others, d);
				if (is_past(d)) past = disj(past, d);
				else if (is_always(d)) always = disj(always, d);
				else if (is_sometimes(d)) goal = disj(goal, f_[d].b);
				else waits = true;
			}
			if (!constants.empty()) {
				std::vector<int> es;
				for (int d : constants) es.push_back(all({
					constant_value(d), with(true_) }));
				es.push_back(with(always_(others)));
				return any(es);
			}
			if (ds.size() == 1 && is_always(x)) {
				for (int y : clauses_of(f_[x].a)) todo.push_back(y);
				continue;
			}
			if (goal != false_) {
				// each step has the rest or a goal at or after it: the
				// goal recurs, or the rest holds after the last one
				int rest = false_;
				for (int d : ds) if (!is_sometimes(d)) rest = disj(rest, d);
				const int recurs = recurrence_of(goal);
				const int held = always_(disj(rest, goal));
				return any({ all({ recurs, with(true_) }),
					with(disj(held, until_(true_, conj(goal, held)))) });
			}
			if (waits) return no_rule(bottom_);
			return with(disj(always_(past), until_(past, always)));
		}
		if (invariant == false_) return bottom_;
		if (c.until.empty()) {
			if (invariant == true_)
				return past_literal(about::event, c.past);
			// some event has the invariant from it on: from some step
			// on, the last event is served without a break
			return negated(past_literal(about::recurrence, neg(since_(
				invariant, conj(invariant, c.past)))));
		}
		const int held = always_(invariant);
		if (c.until.size() > 1 && std::any_of(c.until.begin(),
			c.until.end(), [&](const auto& u) { return u.first != true_; }))
		{
			auto one = first_two_untils(c.until);
			if (no_rule_) return bottom_;
			std::vector<until_t> rest(c.until.begin() + 2, c.until.end());
			return event_of(conj(formula_of(c.past, {}, rest),
				conj(held, until_(one.first, one.second))));
		}
		if (c.until[0].first == true_) {
			// each goal after an event, the invariant held between
			const int open = since_(invariant, conj(invariant, c.past));
			std::vector<int> es;
			for (const auto& u : c.until)
				es.push_back(event_of(conj(conj(u.second, open), held)));
			return all(es);
		}
		const auto [p, q] = c.until[0];
		if (!is_past(p)) {
			if (auto s = split_left(p, q))
				return event_of(formula_of(c.past, { invariant }, { *s }));
			if (constant_in(p) >= 0) return by_constant(formula_of(c.past,
				{ invariant }, c.until), [&](int x) { return event_of(x); });
			return event_of(conj(conj(q, held),
				served(c.past, conj(p, held), false_)));
		}
		const int wait = conj(p, invariant);
		return event_of(conj(conj(q, held), disj(c.past,
			prev(since_(wait, conj(wait, c.past))))));
	}
	// `(p1 until q1) && (p2 until q2)` as one until
	until_t first_two_untils(const std::vector<until_t>& us) {
		for (const auto& u : us) if (!is_past(u.first))
			return no_rule(0), until_t{ true_, true_ };
		const auto [p1, q1] = us[0];
		const auto [p2, q2] = us[1];
		return { conj(p1, p2), disj(conj(q1, until_(p2, q2)),
			conj(q2, until_(p1, q1))) };
	}
	// `(c && (a || always y)) until q` as `(c && a) until (q || (always y
	// && (c until q)))`: once `always y` holds it stays
	std::optional<until_t> split_left(int p, int q) {
		const auto cs = clauses_of(p);
		for (size_t i = 0; i < cs.size(); ++i) {
			const auto ds = disjuncts(cs[i]);
			for (int g : ds) {
				if (!is_always(g) || constant_in(g) >= 0) continue;
				int rest = true_, others = false_;
				for (size_t j = 0; j < cs.size(); ++j)
					if (j != i) rest = conj(rest, cs[j]);
				for (int d : ds) if (d != g) others = disj(others, d);
				return until_t{ conj(rest, others),
					disj(q, conj(g, until_(rest, q))) };
			}
		}
		return std::nullopt;
	}
	// p has held from the last step with `from` up to the step before this
	// one, or this step has `from`; the untils of p still open there are
	// asked from here on. No start is taken from before the last step with
	// `stop`.
	int served(int from, int p, int stop) {
		const int go = neg(stop), keep = conj(neg(from), go);
		const int open_start = since_(go, conj(go, from));
		int out = true_;
		for (int c : clauses_of(p)) {
			int a = false_, u = -1;
			for (int d : disjuncts(c)) {
				if (is_past(d)) { a = disj(a, d); continue; }
				if (u >= 0 || f_[d].k != op::until || !is_past(f_[d].a)
					|| !is_past(f_[d].b))
					return no_rule(false_);
				u = d;
			}
			if (u < 0) {
				const int ok = conj(a, go);
				out = conj(out, prev(since_(ok, conj(ok, from))));
				continue;
			}
			const int b = f_[u].a, h = f_[u].b;
			const int wait = conj(b, neg(h));
			const int open = since_(conj(keep, wait),
				conj(go, conj(neg(a), wait)));
			const int miss = conj(neg(h), neg(b));
			const int failed = since_(keep, conj(go, conj(miss, disj(neg(a),
				conj(neg(from), prev(open))))));
			const int good = conj(prev(open_start), neg(prev(failed)));
			out = conj(out, disj(conj(good, neg(prev(open))),
				conj(good, u)));
		}
		return disj(from, out);
	}
	int recurrence_of(int x) {
		return once(recurrences_, x, [&] {
			std::vector<int> es;
			for (const cube& c : cubes(x)) es.push_back(recurrence_of(c));
			return any(es);
		});
	}
	int recurrence_of(const cube& c) {
		return or_tracked([&] { return recurrence_by_rule(c); }, [&] {
			return recurrence_tracked(
				formula_of(c.past, c.always, c.until)); });
	}
	int recurrence_by_rule(const cube& c) {
		tick();
		if (c.past == false_) return bottom_;
		std::vector<int> out;
		for (int b : c.always)
			out.push_back(negated(recurrence_of(neg(b))));
		std::vector<until_t> us;
		for (const auto& u : c.until)
			if (u.first == true_) out.push_back(recurrence_of(u.second));
			else us.push_back(u);
		if (us.empty()) {
			out.push_back(past_literal(about::recurrence, c.past));
			return all(out);
		}
		if (us.size() > 1) {
			const auto one = first_two_untils(us);
			if (no_rule_) return bottom_;
			us.erase(us.begin(), us.begin() + 2);
			us.push_back(one);
			out.push_back(recurrence_of(formula_of(c.past, {}, us)));
			return all(out);
		}
		const auto [p, q] = us[0];
		if (constant_in(p) >= 0) {
			out.push_back(by_constant(formula_of(c.past, {}, us),
				[&](int x) { return recurrence_of(x); }));
			return all(out);
		}
		if (auto s = split_left(p, q)) {
			out.push_back(recurrence_of(formula_of(c.past, {}, { *s })));
			return all(out);
		}
		if (is_past(q)) {
			// each q ends the waits before it
			if (is_past(p)) {
				const int wait = conj(p, neg(q));
				out.push_back(past_literal(about::recurrence, conj(q,
					disj(c.past, prev(since_(wait,
						conj(wait, c.past)))))));
			} else out.push_back(recurrence_of(conj(q,
				served(c.past, p, q))));
			return all(out);
		}
		// where p holds from some step on, any later q serves a start;
		// else infinitely many ends have infinitely many starts
		const int stays = negated(recurrence_of(neg(p)));
		out.push_back(any({
			all({ negated(stays), recurrence_of(conj(q,
				served(c.past, p, false_))) }),
			all({ stays, recurrence_of(c.past), recurrence_of(q) }) }));
		return all(out);
	}
	int at_start(int x) {
		return once(at_starts_, x, [&] { return at_start_new(x); });
	}
	int at_start_new(int x) {
		const op k = f_[x].k;
		// the operands of these are asked each on its own
		if (is_past(x) || is_always(x) || k == op::conj || k == op::disj)
			return at_start_by_rule(x);
		return or_tracked([&] { return at_start_by_rule(x); }, [&] {
			// the flags of a formula without the fixed step are fewer than
			// those that follow both of its values
			const int c = fixed_in(x);
			return c < 0 ? at_start_tracked(x) : by_fixed(x, c,
				[&](int y) { return at_start(y); });
		});
	}
	int at_start_by_rule(int x) {
		const formula f = f_[x];
		if (is_past(x)) return past_literal(about::start, x);
		if (f.k == op::conj)
			return all({ at_start(f.a), at_start(f.b) });
		if (f.k == op::disj)
			return any({ at_start(f.a), at_start(f.b) });
		if (is_always(x)) return negated(event_of(neg(f.a)));
		if (f.k == op::weak) return is_past(f.b) || is_past(f_[neg(x)].a)
			? negated(at_start(neg(x)))
			: any({ at_start(until_(f.a, f.b)), at_start(always_(f.a)) });
		if (f.a == true_) return event_of(f.b);
		if (is_past(f.a)) return event_of(conj(f.b,
			neg(prev(since_(true_, neg(f.a))))));
		if (is_past(f.b)) {
			// the negation is `a weak b`: some `!a`, and no `a until b`
			const formula g = f_[neg(x)];
			if (g.k == op::weak) return all({ event_of(neg(g.a)),
				negated(at_start(until_(g.a, g.b))) });
		}
		if (constant_in(f.a) >= 0)
			return by_constant(x, [&](int y) { return at_start(y); });
		if (auto s = split_left(f.a, f.b))
			return at_start(until_(s->first, s->second));
		const int first = neg(prev(true_));
		return any({ at_start(f.b), event_of(conj(f.b,
			served(first, f.a, false_))) });
	}

	// ── the waits no rule above follows ──────────────────────────────────
	// The formula is followed step by step: what it still asks after a step
	// is a conjunction of disjunctions of its untils, one flag for each
	// disjunction. Cases of what recurs first bring the formula to a shape
	// where these flags decide it (Sickert and Esparza, An Efficient
	// Normalisation Procedure for Linear Temporal Logic, 2020). The cases do
	// not go back to the rules above, which could undo them: each has fewer
	// temporal subformulas, or fewer or smaller weak untils over an until.

	// What the rules make of a formula. Where none applies to a part of it,
	// it is followed as a whole or that part is, whichever reads fewer flags.
	// One of the two can be far larger than the other: both are made with few
	// flags at first, then with twice as many, until there is one. The rules
	// are left where they take far more work than following the whole.
	template <typename R, typename F>
	int or_tracked(R by_rule, F tracked) {
		if (no_rule_) return bottom_;
		const size_t outer = most_work_;
		if (depth_ == 0 && worked() + some_work < outer)
			most_work_ = worked() + some_work;
		++depth_;
		int e = by_rule();
		--depth_;
		most_work_ = outer;
		if (!no_rule_ || depth_ > 0) return no_rule_ ? bottom_ : e;
		no_rule_ = false;
		if (most_ != no_limit) return shorter(by_rule, tracked, most_);
		for (size_t most = 16;; most *= 2) {
			e = shorter(by_rule, tracked, most);
			if (spent()) return no_rule(bottom_);
			if (!std::exchange(no_rule_, false)) return e;
		}
	}
	template <typename R, typename F>
	int shorter(R by_rule, F tracked, size_t most) {
		auto within = [&](auto make, size_t flags, size_t work = no_limit)
			-> std::optional<int>
		{
			const size_t outer = std::exchange(most_, flags);
			const size_t outer_work = most_work_;
			if (work < no_limit - worked())
				most_work_ = std::min(most_work_, worked() + work);
			const int e = make();
			most_ = outer, most_work_ = outer_work;
			if (std::exchange(no_rule_, false)) return std::nullopt;
			return e;
		};
		const size_t before = worked();
		auto whole = within(tracked, most);
		const auto parts = within(by_rule, whole
			? std::min(most, flags_of(*whole)) : most,
			some_work + 64 * (worked() - before));
		if (!parts) return whole ? *whole : no_rule(bottom_);
		const size_t flags = flags_of(*parts);
		if (!whole) whole = within(tracked, flags);
		return whole && flags_of(*whole) <= flags ? *whole : *parts;
	}
	static constexpr size_t some_work = size_t{1} << 14;
	int depth_ = 0; // how many of these try the rules
	// More flags than this for one formula, and what follows it counts as a
	// rule that does not apply.
	size_t most_ = no_limit;
	size_t flags_of(int e) const {
		std::vector<int> todo;
		literals(e, todo);
		for (int& x : todo) x = e_[x].of;
		return flags_in(std::move(todo));
	}
	size_t flags_in(int x) const { return flags_in(std::vector<int>{ x }); }
	size_t flags_in(std::vector<int> todo) const {
		std::set<int> met;
		size_t flags = 0;
		while (!todo.empty()) {
			const int x = todo.back();
			todo.pop_back();
			if (x < 0 || !met.insert(x).second) continue;
			const formula f = f_[x];
			if (f.k == op::letter || f.k == op::fixed) continue;
			flags += f.k == op::since;
			todo.push_back(f.a);
			if (f.k == op::conj || f.k == op::disj || f.k == op::since)
				todo.push_back(f.b);
		}
		return flags;
	}
	int find(int x, op k) const {
		return find(x, [&](int y) { return f_[y].k == k; });
	}
	std::map<int, int> recurrences_tracked_, starts_tracked_;
	int recurrence_tracked(int x) {
		if (auto it = recurrences_tracked_.find(x);
			it != recurrences_tracked_.end()) return it->second;
		const int e = no_rule_ ? bottom_ : recurrence_by_cases(x);
		return no_rule_ ? bottom_ : recurrences_tracked_[x] = e;
	}
	int at_start_tracked(int x) {
		if (auto it = starts_tracked_.find(x); it != starts_tracked_.end())
			return it->second;
		const int e = no_rule_ ? bottom_ : at_start_by_cases(x);
		return no_rule_ ? bottom_ : starts_tracked_[x] = e;
	}
	int recurrence_by_cases(int x) {
		auto recurs = [&](int y) { return recurrence_tracked(y); };
		if (is_past(x)) return past_literal(about::recurrence, x);
		if (f_[x].k == op::disj) {
			std::set<int> parts;
			operands(op::disj, x, parts);
			std::vector<int> es;
			for (int y : parts) es.push_back(recurs(y));
			return any(es);
		}
		if (constant_in(x) >= 0) return by_constant(x, recurs);
		if (const int c = fixed_in(x); c >= 0) return by_fixed(x, c, recurs);
		if (const int w = find(x, op::weak); w >= 0) {
			const formula f = f_[w];
			return any({ recurs(replaced(x, w, until_(f.a, f.b))),
				all({ negated(recurs(neg(f.a))),
					recurs(replaced(x, w, true_)) }) });
		}
		// one x after another, each from the step after the last was met
		const auto asked = after_step(until_(true_, x));
		const auto open = disjunctions(asked);
		if (no_rule_) return bottom_;
		int waits = false_;
		for (const auto& [d, flag] : open) waits = disj(waits, prev(flag));
		follow(open, asked, neg(waits), true_);
		int met = true_;
		for (const auto& [d, flag] : open) met = conj(met, neg(flag));
		return past_literal(about::recurrence, met);
	}
	int at_start_by_cases(int x) {
		auto start = [&](int y) { return at_start_tracked(y); };
		if (is_past(x)) return past_literal(about::start, x);
		if (f_[x].k == op::conj || f_[x].k == op::disj) {
			std::set<int> parts;
			operands(f_[x].k, x, parts);
			std::vector<int> es;
			for (int y : parts) es.push_back(start(y));
			return f_[x].k == op::conj ? all(es) : any(es);
		}
		if (constant_in(x) >= 0) return by_constant(x, start);
		if (const int c = fixed_in(x); c >= 0) return by_fixed(x, c, start);
		if (find(x, op::until) < 0) return negated(at_start_tracked(neg(x)));
		// an outermost weak until over an until, and an innermost until of its
		// left side, by their numbers: a formula has a larger one than its
		// operands. Another choice may bring back a case it came from.
		std::vector<int> over;
		each_of(x, [&](int y) { if (f_[y].k == op::weak
			&& find(y, op::until) >= 0) over.push_back(y); });
		if (!over.empty()) {
			const int w = *std::max_element(over.begin(), over.end());
			const formula f = f_[w];
			std::vector<int> untils;
			each_of(f.a, [&](int y) {
				if (f_[y].k == op::until) untils.push_back(y); });
			if (untils.empty()) return start(replaced(x, w,
				disj(until_(f.a, f.b), always_(f.a))));
			const int u = *std::min_element(untils.begin(), untils.end());
			// the goal of u recurs, or u is false from some step on
			return any({ all({ recurrence_of(f_[u].b), start(replaced(x, u,
					weak_(f_[u].a, f_[u].b))) }),
				start(replaced(x, w, until_(f.a, disj(f.b,
					always_(replaced(f.a, u, false_)))))) });
		}
		const auto asked = after_step(x);
		const auto open = disjunctions(asked);
		if (no_rule_) return bottom_;
		follow(open, asked, neg(prev(true_)), true_);
		if (find(x, op::weak) < 0) {
			int met = true_;
			for (const auto& [d, flag] : open) met = conj(met, neg(flag));
			return past_literal(about::event, met);
		}
		// from some step on the weak untils alone hold: `run` while those
		// asked at one step do, else those of the next step are tried
		guarded tried;
		for (const auto& [d, flag] : open) {
			std::set<int> weak;
			for (int y : d) if (f_[y].k == op::weak) weak.insert(y);
			add(tried, weak, flag);
		}
		auto held = disjunctions(tried);
		if (no_rule_) return bottom_;
		const std::set<int> nothing;
		const int run = held.contains(nothing) ? held.at(nothing)
			: make_flag();
		held.erase(nothing);
		const int before = prev(run);
		int broken = false_;
		for (const auto& [d, flag] : held) for (const auto& [n, g]
			: after_step(d)) if (n.empty())
				broken = disj(broken, conj(prev(flag), g));
		const auto none = tried.find(nothing);
		set_flag(run, neg(broken), conj(neg(before),
			none == tried.end() ? true_ : neg(none->second)));
		tried.erase(nothing);
		follow(held, tried, neg(before), before, run);
		return negated(past_literal(about::recurrence, neg(run)));
	}
	// The value of x is read at one step, the first with `over`, off the
	// disjunctions still open there: one with a weak until holds. They are
	// followed while `runs` holds, those of x or of its negation, whichever
	// takes fewer flags.
	std::map<std::array<int, 3>, int> at_ends_;
	int at_end(int x, int over, int runs) {
		if (is_past(x)) return past_literal(about::start, x);
		const std::array<int, 3> key{ x, over, runs };
		if (auto it = at_ends_.find(key); it != at_ends_.end())
			return it->second;
		const int e = at_end_new(x, over, runs);
		return no_rule_ || spent() ? no_rule(bottom_) : at_ends_[key] = e;
	}
	int at_end_new(int x, int over, int runs) {
		auto met = [&](int value) { return past_literal(about::event,
			conj(conj(over, runs), value)); };
		const op k = f_[x].k;
		if (k == op::conj || k == op::disj) {
			std::set<int> parts;
			operands(k, x, parts);
			std::vector<int> es;
			// what is read at one step is one event
			int value = k == op::conj ? true_ : false_;
			bool read = false;
			for (int y : parts) if (!read_at_end(y))
				es.push_back(at_end(y, over, runs));
			else {
				const int v = end_value(y, runs);
				value = k == op::conj ? conj(value, v) : disj(value, v);
				read = true;
			}
			if (read) es.push_back(met(value));
			return k == op::conj ? all(es) : any(es);
		}
		if (const int c = fixed_in(x); c >= 0) return by_fixed(x, c,
			[&](int y) { return at_end(y, over, runs); });
		return met(end_value(x, runs));
	}
	// whether the value of x is that of its untils alone
	bool read_at_end(int x) const {
		const formula f = f_[x];
		if (is_past(x)) return false;
		return f.k == op::conj || f.k == op::disj
			? read_at_end(f.a) && read_at_end(f.b) : fixed_in(x) < 0;
	}
	int end_value(int x, int runs) {
		if (f_[x].k == op::conj || f_[x].k == op::disj)
			return join_each(f_[x].k, x,
				[&](int y) { return end_value(y, runs); });
		auto within = [&](int y, size_t flags) -> std::optional<int> {
			most_ = flags;
			const auto asked = after_step(y);
			const auto open = disjunctions(asked);
			most_ = no_limit;
			if (std::exchange(no_rule_, false)) return std::nullopt;
			follow(open, asked, conj(runs, neg(prev(true_))), runs);
			int broken = false_;
			for (const auto& [d, flag] : open)
				if (std::none_of(d.begin(), d.end(), [&](int z) {
					return f_[z].k == op::weak; }))
						broken = disj(broken, flag);
			return y == x ? neg(broken) : broken;
		};
		for (size_t most = 16;; most *= 2) {
			const auto one = within(x, most);
			const auto other = within(neg(x),
				one ? std::min(most, flags_in(*one)) : most);
			if (spent()) return no_rule(false_);
			if (one && (!other || flags_in(*one) <= flags_in(*other)))
				return *one;
			if (other) return *other;
		}
	}
	template <typename V>
	int by_fixed(int x, int c, V value) {
		const int v = past_literal(about::start, c);
		return any({ all({ v, value(with_fixed(x, c, true_)) }),
			all({ negated(v), value(with_fixed(x, c, false_)) }) });
	}

	// Guards are past formulas that grow as products of sums. Each is read
	// off its decision diagram over the letters and flags in it, so that equal
	// ones are one formula and one test tells whether a guard implies another.
	data_bdd guards_{ data_bdd::max_ids };
	std::vector<int> guard_atoms_; // of the variables
	std::map<int, data_bdd::id> diagrams_;
	std::map<data_bdd::id, int> guard_of_;
	data_bdd::id diagram(int x) {
		if (x == true_ || x == false_)
			return x == true_ ? data_bdd::T : data_bdd::F;
		if (auto it = diagrams_.find(x); it != diagrams_.end())
			return it->second;
		tick();
		const formula f = f_[x];
		data_bdd::id d;
		if (f.k == op::neg) d = guards_.neg(diagram(f.a));
		else if (f.k == op::conj || f.k == op::disj) {
			const auto a = diagram(f.a), b = diagram(f.b);
			d = f.k == op::conj ? guards_.conj(a, b) : guards_.disj(a, b);
		} else {
			d = guards_.var(static_cast<uint32_t>(guard_atoms_.size()));
			guard_atoms_.push_back(x);
		}
		return diagrams_[x] = d;
	}
	int guard(data_bdd::id d) {
		if (d <= data_bdd::T) return d == data_bdd::T ? true_ : false_;
		if (auto it = guard_of_.find(d); it != guard_of_.end())
			return it->second;
		tick();
		const data_bdd::nd n = guards_.nodes[d];
		const int x = guard_atoms_[n.var], hi = guard(n.hi), lo = guard(n.lo);
		const int g = guards_.conj(n.lo, n.hi) == n.lo
			? disj(lo, conj(x, hi)) : guards_.conj(n.lo, n.hi) == n.hi
			? disj(hi, conj(neg(x), lo))
			: disj(conj(x, hi), conj(neg(x), lo));
		return diagrams_.emplace(g, d), guard_of_[d] = g;
	}

	// a conjunction of disjunctions asked from the next step on, each where
	// a past formula holds at this one
	using guarded = std::map<std::set<int>, int>;
	std::map<int, guarded> after_step_;
	void add(guarded& to, const std::set<int>& d, int where) {
		if (where == false_) return;
		auto [it, fresh] = to.try_emplace(d, where);
		if (!fresh) it->second = guard(guards_.disj(diagram(it->second),
			diagram(where)));
	}
	// disjunctions as sets of bits, one for each disjunct in them
	using bits = std::vector<uint64_t>;
	struct numbering {
		std::vector<int> each; // sorted
		explicit numbering(std::initializer_list<const guarded*> xs) {
			for (const guarded* x : xs) add(*x);
			sort();
		}
		// of the disjunctions that are the keys of x
		template <typename M>
		explicit numbering(const M& x) { add(x), sort(); }
		template <typename M>
		void add(const M& x) {
			for (const auto& [d, of_d] : x)
				each.insert(each.end(), d.begin(), d.end());
		}
		void sort() {
			std::sort(each.begin(), each.end());
			each.erase(std::unique(each.begin(), each.end()), each.end());
		}
		bits none() const { return bits((each.size() + 63) / 64, 0); }
		size_t at(int y) const {
			return static_cast<size_t>(std::lower_bound(each.begin(),
				each.end(), y) - each.begin());
		}
		bits of(const std::set<int>& d) const {
			bits b = none();
			for (int y : d) set(b, at(y));
			return b;
		}
	};
	static uint64_t bit(size_t i) { return uint64_t{1} << i % 64; }
	static void set(bits& b, size_t i) { b[i / 64] |= bit(i); }
	static bool has(const bits& b, size_t i) { return b[i / 64] & bit(i); }
	static bool within(const bits& a, const bits& b) {
		for (size_t w = 0; w < a.size(); ++w) if (a[w] & ~b[w]) return false;
		return true;
	}
	// for each disjunct, those that imply it
	std::vector<bits> implying(const numbering& n) {
		std::vector<bits> below(n.each.size(), n.none());
		for (size_t i = 0; i < n.each.size(); ++i)
			for (size_t k = 0; k < n.each.size(); ++k)
				if (implies(n.each[k], n.each[i])) set(below[i], k);
		return below;
	}
	// the disjuncts that imply one of d
	static bits implying(const std::set<int>& d, const numbering& n,
		const std::vector<bits>& below)
	{
		bits all = n.none();
		for (int y : d) for (size_t w = 0; w < all.size(); ++w)
			all[w] |= below[n.at(y)][w];
		return all;
	}
	guarded either(const guarded& a, const guarded& b) {
		const numbering n{ &a, &b };
		// a disjunct that implies another one goes; a weak until stays beside
		// an until, for the steps after the last until
		std::vector<bits> spares(n.each.size(), n.none());
		for (size_t i = 0; i < n.each.size(); ++i)
			for (size_t k = 0; k < n.each.size(); ++k) {
				const int x = n.each[i], z = n.each[k];
				if (i != k && (f_[x].k == op::until || f_[z].k == op::weak)
					&& implies(x, z)) set(spares[i], k);
			}
		std::vector<std::pair<bits, data_bdd::id>> bs;
		for (const auto& [e, h] : b) bs.emplace_back(n.of(e), diagram(h));
		std::map<bits, data_bdd::id> guards;
		for (const auto& [d, g] : a) {
			const bits in = n.of(d);
			const data_bdd::id at = diagram(g);
			for (const auto& [e, h] : bs) {
				tick();
				const data_bdd::id where = guards_.conj(at, h);
				if (where == data_bdd::F) continue;
				bits both = in;
				for (size_t w = 0; w < both.size(); ++w) both[w] |= e[w];
				for (size_t i = n.each.size(); i-- > 0;)
					if (both[i / 64] & bit(i))
						for (size_t w = 0; w < both.size(); ++w)
							if (both[w] & spares[i][w]) {
								both[i / 64] &= ~bit(i);
								break;
							}
				data_bdd::id& all = guards[both];
				all = guards_.disj(all, where);
			}
		}
		guarded out;
		for (const auto& [both, g] : guards) {
			std::set<int> d;
			for (size_t i = 0; i < n.each.size(); ++i)
				if (both[i / 64] & bit(i)) d.insert(n.each[i]);
			add(out, d, guard(g));
		}
		return absorbed(out);
	}
	// without the disjunctions another one implies where they are asked
	guarded absorbed(const guarded& x) {
		const numbering n{ &x };
		const std::vector<bits> below = implying(n);
		struct entry {
			const std::set<int>* d;
			data_bdd::id guard;
			bits in, below; // its disjuncts, and what implies one of them
		};
		std::vector<entry> kept;
		for (const auto& [d, g] : x) kept.push_back({ &d, diagram(g),
			n.of(d), implying(d, n, below) });
		for (size_t i = kept.size(); i-- > 0;) {
			tick();
			const entry& e = kept[i];
			auto spares = [&](const entry& o) {
				return &o != &e && within(o.in, e.below)
					&& guards_.conj(e.guard, o.guard) == e.guard;
			};
			if (std::any_of(kept.begin(), kept.end(), spares))
				kept.erase(kept.begin() + (std::ptrdiff_t) i);
		}
		guarded out;
		for (const entry& e : kept)
			out.emplace_hint(out.end(), *e.d, guard(e.guard));
		return out;
	}
	// what x asked at this step asks from the next one on
	guarded after_step(int x) {
		if (is_past(x)) return x == true_ ? guarded{}
			: guarded{ { {}, neg(x) } };
		if (auto it = after_step_.find(x); it != after_step_.end())
			return it->second;
		const formula f = f_[x];
		guarded a = after_step(f.a), b = after_step(f.b);
		if (f.k == op::conj) a = both(a, b);
		else {
			if (f.k != op::disj) add(a, { x }, true_);
			a = either(a, b);
		}
		return after_step_[x] = a;
	}
	std::map<std::set<int>, guarded> after_steps_;
	const guarded& after_step(const std::set<int>& d) {
		if (auto it = after_steps_.find(d); it != after_steps_.end())
			return it->second;
		if (d.empty()) return after_steps_[d] = { { {}, true_ } };
		std::set<int> rest = d;
		rest.erase(std::prev(rest.end()));
		return after_steps_[d] = either(after_step(rest),
			after_step(*d.rbegin()));
	}
	// what x asks at this step, of this step on
	guarded at_step(int x) {
		if (is_past(x)) return after_step(x);
		const formula f = f_[x];
		if (f.k != op::conj && f.k != op::disj) return { { { x }, true_ } };
		return f.k == op::conj ? both(at_step(f.a), at_step(f.b))
			: either(at_step(f.a), at_step(f.b));
	}
	guarded both(guarded a, const guarded& b) {
		for (const auto& [d, g] : b) add(a, d, g);
		return absorbed(a);
	}
	// whether x holds at every later step once it holds
	bool stays(int x) const {
		const formula f = f_[x];
		switch (f.k) {
		case op::letter: return x == true_ || x == false_;
		case op::fixed: return true;
		case op::neg: return over_fixed(f.a);
		case op::conj:
		case op::disj: return stays(f.a) && stays(f.b);
		case op::until: return f.a == true_ && stays(f.b);
		case op::weak: return f.b == false_ || (stays(f.a) && stays(f.b));
		default: return false;
		}
	}
	int ahead(op k, int p, int q) {
		return q == true_ || q == false_ ? q : make({ k, p, q });
	}
	// x with flags for its past operators over the future
	std::map<int, int> followed_;
	int followed(int x) {
		if (is_past(x) || no_rule_) return x;
		if (auto it = followed_.find(x); it != followed_.end())
			return it->second;
		const formula f = f_[x];
		int out;
		if (f.k == op::conj || f.k == op::disj)
			out = join_each(f.k, x, [&](int o) { return followed(o); });
		else {
			const int p = followed(f.a), q = followed(f.b);
			out = no_rule_ ? x : f.k == op::until ? until_(p, q)
				: f.k == op::weak ? weak_(p, q)
				: f.k == op::since_ahead ? since_followed(p, q)
				: neg(since_followed(neg(p), neg(q)));
		}
		return no_rule_ ? x : followed_[x] = out;
	}
	int since_followed(int p, int q) {
		return is_past(p) && is_past(q) ? since_(p, q)
			: stays(q) ? q : since_ahead(p, q);
	}
	// `p since q` where these read the future: q, or p and the same one step
	// before. What that step asked is a conjunction of disjunctions from
	// this one on, each asked where its flag says so.
	int since_ahead(int p, int q) {
		if (const int c = std::max(fixed_in(p), fixed_in(q)); c >= 0) {
			auto with = [&](int value) { return since_followed(
				with_fixed(p, c, value), with_fixed(q, c, value)); };
			return disj(conj(c, with(true_)), conj(neg(c), with(false_)));
		}
		std::map<std::set<int>, int> flags;
		guarded asked;
		size_t known;
		do {
			if (spent()) return no_rule(false_);
			known = flags.size();
			std::map<std::set<int>, std::set<int>> guards;
			for (const auto& [d, flag] : flags)
				for (const auto& [n, g] : after_step(d))
					guards[n].insert(conj(flag, g));
			// nothing holds before the first step
			guarded before{ { {}, neg(prev(true_)) } };
			for (const auto& [n, gs] : guards)
				add(before, n, prev(guard(diagram(any_of_all(gs)))));
			asked = either(at_step(q), both(at_step(p), before));
			for (const auto& [d, g] : asked)
				if (!flags.contains(d)) flags[d] = make_flag();
		} while (flags.size() != known);
		int out = true_;
		for (const auto& [d, flag] : flags) {
			const auto it = asked.find(d);
			const int g = it == asked.end() ? false_ : it->second;
			set_flag(flag, false_, g);
			out = conj(out, disj(neg(g), join(op::disj, d)));
		}
		return out;
	}
	// a flag for each disjunction that can come up
	std::map<std::set<int>, int> disjunctions(const guarded& asked) {
		std::map<std::set<int>, int> out;
		std::vector<std::set<int>> todo;
		auto meet = [&](const guarded& x) {
			for (const auto& [d, g] : x) if (!out.contains(d))
				out[d] = make_flag(), todo.push_back(d);
		};
		meet(asked);
		while (!todo.empty()) {
			if (out.size() > most_ || spent()) return no_rule_ = true, out;
			const auto d = todo.back();
			todo.pop_back(), meet(after_step(d));
		}
		return out;
	}
	// a flag f = b || (a && f one step before), its operands set later
	int make_flag() {
		const int x = make({ op::since, -1 - static_cast<int>(f_.size()), -1 });
		return own_flags_.insert(x), x;
	}
	std::set<int> own_flags_; // these may read each other, and no fixed step
	void set_flag(int x, int a, int b) { f_[x].a = a, f_[x].b = b; }
	// The flags: `asked` where `from` holds, and what the open ones ask where
	// `keep` holds; none where another one implies it or `run` fails.
	void follow(const std::map<std::set<int>, int>& flags,
		const guarded& asked, int from, int keep, int run = -1)
	{
		std::map<std::set<int>, int> stays, comes;
		for (const auto& [d, x] : flags) stays[d] = comes[d] = false_;
		for (const auto& [d, g] : asked) if (flags.contains(d))
			comes[d] = conj(from, g);
		for (const auto& [d, x] : flags)
			for (const auto& [n, g] : after_step(d)) {
				if (!flags.contains(n)) continue;
				if (n == d) stays[n] = conj(keep, g);
				else comes[n] = disj(comes[n],
					conj(conj(keep, prev(x)), g));
			}
		const numbering n(flags);
		const std::vector<bits> below = implying(n);
		std::vector<bits> in, by; // the disjuncts of each, and what implies it
		std::vector<int> number;  // the flag of each
		for (const auto& [d, x] : flags)
			in.push_back(n.of(d)), number.push_back(x);
		for (const auto& [d, x] : flags) {
			tick();
			const bits all = implying(d, n, below);
			bits& es = by.emplace_back((flags.size() + 63) / 64, 0);
			for (size_t e = 0; e < in.size(); ++e)
				if (e + 1 != by.size() && within(in[e], all)) set(es, e);
		}
		// closed under implication, so that of the disjunctions that imply
		// each other the first one stays, and no flag waits for itself
		for (size_t m = 0; m < by.size(); ++m) for (bits& es : by)
			if (has(es, m)) for (size_t w = 0; w < es.size(); ++w)
				es[w] |= by[m][w];
		size_t i = 0;
		for (const auto& [d, x] : flags) {
			std::set<int> others;
			if (run >= 0) others.insert(run);
			for (size_t e = 0; e < by.size(); ++e)
				if (e != i && has(by[i], e) && !(e > i && has(by[e], i)))
					others.insert(neg(number[e]));
			++i;
			const int alone = join(op::conj, others);
			set_flag(x, conj(alone, stays[d]), conj(alone, comes[d]));
		}
	}

	// ── the clauses at their steps ───────────────────────────────────────

	struct asked_clause { int over, runs, x, start; };
	int_vector<asked_clause> starts_;
	int_vector<int> exprs_; // of the clauses
	int first_steps_ = 0; // from this step on every step reads alike
	// Up to there the steps are counted in stretches, one of a single step or
	// of more than longest_ that read alike; the last one never ends.
	int_vector<int> from_; // the first step of each
	int last_ = 0; // the number of the last one
	int number_of(int step) const {
		return static_cast<int>(std::upper_bound(from_.begin(), from_.end(),
			step) - from_.begin()) - 1;
	}
	bool repeats(int i) const {
		return i < last_ && from_[i + 1] - from_[i] > 1;
	}

	template <typename F>
	void each_node(int x, std::set<int>& seen, F f) const {
		if (!seen.insert(x).second) return;
		f(x);
		const formula n = f_[x];
		if (n.k == op::letter || n.k == op::fixed || n.k == op::now
			|| n.k == op::before) return;
		each_node(n.a, seen, f);
		if (n.b >= 0) each_node(n.b, seen, f);
	}
	void count_first_steps() {
		std::set<int> nodes, at;
		for (int i = 0; i < static_cast<int>(starts_.size()); ++i) {
			const int start = starts_[i].start;
			first_steps_ = std::max(first_steps_, start);
			std::vector<int> ls;
			literals(exprs_[i], ls);
			at.insert({ start, start + 1 });
			for (int l : ls) {
				if (e_[l].k == about::start)
					first_steps_ = std::max(first_steps_, start + 1);
				each_node(e_[l].of, nodes, [&](int x) {
					const formula f = f_[x];
					if (f.k != op::letter && f.k != op::fixed) return;
					l_.changes(f.a, at);
					first_steps_ = std::max(first_steps_, f.k == op::letter
						? l_.first_steps(f.a) : l_.fixed_step(f.a) + 1);
				});
			}
		}
		at.insert({ 0, first_steps_ });
		for (auto it = at.lower_bound(0); *it < first_steps_; ++it) {
			const int next = *std::next(it);
			from_.push_back(*it);
			if (next - *it <= longest_)
				for (int t = *it + 1; t < next; ++t) from_.push_back(t);
		}
		last_ = static_cast<int>(from_.size());
		from_.push_back(first_steps_);
	}

	// the instances of a literal, one for each stretch
	int_vector<int_vector<int>> rows_;
	std::map<int_vector<int>, int> row_ids_;
	// the operands of a since of a clause there
	struct flag { int_vector<int> a, b; };
	int_vector<flag> flags_;
	std::map<std::pair<int, int>, int> flag_ids_; // since, first step

	int row_literal(about k, const int_vector<int>& row) {
		if (k == about::recurrence) {
			if (row.back() == false_) return bottom_;
			if (row.back() == true_) return top_;
		} else {
			if (std::find(row.begin(), row.end(), true_) != row.end())
				return top_;
			if (std::all_of(row.begin(), row.end(),
				[&](int x) { return x == false_; })) return bottom_;
		}
		auto [it, fresh] = row_ids_.try_emplace(row, (int) rows_.size());
		if (fresh) rows_.push_back(row);
		return literal(k, it->second);
	}
	// whether x reads fixed steps alone: one value for the whole trace
	mutable std::map<int, bool> over_fixed_;
	bool over_fixed(int x) const {
		const formula f = f_[x];
		if (f.k == op::fixed) return true;
		if (f.k != op::neg && f.k != op::conj && f.k != op::disj)
			return false;
		if (auto it = over_fixed_.find(x); it != over_fixed_.end())
			return it->second;
		const bool all = over_fixed(f.a) && (f.b < 0 || over_fixed(f.b));
		return over_fixed_[x] = all;
	}
	// a part of x over fixed steps alone, as large as x has one among the
	// operands of its connectives; -1 for none
	int fixed_in(int x) const {
		std::set<int> seen;
		auto in = [&](auto&& self, int y) -> int {
			if (over_fixed(y)) return y;
			const formula f = f_[y];
			if (f.k == op::letter || f.k == op::now || f.k == op::before
				|| f.a < 0 || !seen.insert(y).second) return -1;
			std::set<int> xs;
			if (f.k == op::conj || f.k == op::disj) operands(f.k, y, xs);
			else {
				xs.insert(f.a);
				if (f.b >= 0) xs.insert(f.b);
			}
			for (int o : xs)
				if (const int c = self(self, o); c >= 0) return c;
			return -1;
		};
		return in(in, x);
	}
	int with_fixed(int x, int c, int value) {
		return rebuilt(x, [&](int y) { return y == c ? value
			: f_[y].k == op::letter || f_[y].k == op::fixed
				|| own_flags_.contains(y) ? y : -1; });
	}
	bool has_flag(int x) const {
		bool found = false;
		std::set<int> seen;
		each_node(x, seen, [&](int y) {
			found = found || f_[y].k == op::since; });
		return found;
	}
	// the last fixed step x reads at step t, outside its flags
	std::map<std::pair<int, int>, int> last_fixed_;
	int last_fixed(int x, int t) {
		const formula f = f_[x];
		if (f.k == op::letter) return l_.last_fixed(f.a, t);
		if (f.k == op::since || f.k == op::prev || f.k == op::now) return -1;
		if (auto it = last_fixed_.find({ x, t }); it != last_fixed_.end())
			return it->second;
		int last = last_fixed(f.a, t);
		if (f.b >= 0) last = std::max(last, last_fixed(f.b, t));
		return last_fixed_[{ x, t }] = last;
	}
	std::map<std::array<int, 4>, int> instances_;
	int instance(int x, int t, int at, int start) {
		const std::array<int, 4> key{ x, t, at, start };
		if (auto it = instances_.find(key); it != instances_.end())
			return it->second;
		return instances_[key] = instance_of(f_[x], x, t, at, start);
	}
	int instance_of(const formula f, int x, int t, int at, int start) {
		switch (f.k) {
		case op::letter: return letter(l_.instance(f.a, t, at));
		case op::since: return make({ op::now, flag_of(x, start), -1 });
		case op::prev: return make({ op::before, flag_of(f.a, start), -1 });
		case op::now: return x;
		case op::neg: return neg(instance(f.a, t, at, start));
		default: return join_each(f.k, x,
				[&](int o) { return instance(o, t, at, start); });
		}
	}
	// the instance of x at the steps of stretch i, and the one that reads it
	std::pair<int, int> read_at(int x, int i, int start) {
		const int t = from_[i], last = last_fixed(x, t);
		if (last >= 0 && (i == last_ || repeats(i)
			|| (last > t && has_flag(x)))) {
			return refuse("a statement read at every step compares a fixed "
				"step with it", 0), std::make_pair(false_, i);
		}
		const int at = last > t ? number_of(last) : i;
		return { instance(x, t, from_[at], start), at };
	}
	int flag_of(int x, int start) {
		if (auto it = flag_ids_.find({ x, start }); it != flag_ids_.end())
			return it->second;
		const int id = static_cast<int>(flags_.size());
		flag_ids_[{ x, start }] = id;
		flags_.emplace_back();
		flag s;
		for (int i = 0; i <= last_; ++i) {
			auto operand = [&](int y) {
				if (from_[i] < start) return false_;
				const auto [v, at] = read_at(y, i, start);
				if (at != i)
					refuse("a past operator reads a later fixed step", 0);
				return v;
			};
			s.a.push_back(operand(f_[x].a));
			s.b.push_back(operand(f_[x].b));
		}
		flags_[id] = std::move(s);
		return id;
	}
	// A formula over fixed steps alone is placed by its connectives, each
	// comparison at its step.
	std::map<int, int> placed_fixed_;
	int placed_fixed(int x) {
		// comparisons of one step, joined, can hold always or never
		if (x == true_ || x == false_) return x == true_ ? top_ : bottom_;
		if (auto it = placed_fixed_.find(x); it != placed_fixed_.end())
			return it->second;
		tick();
		const formula f = f_[x];
		int e;
		if (f.k == op::fixed) {
			int_vector<int> row(from_.size(), false_);
			row[number_of(l_.fixed_step(f.a))] = letter(l_.fixed_instance(f.a));
			e = row_literal(about::event, row);
		} else if (f.k == op::neg) e = negated(placed_fixed(f.a));
		else {
			const int a = placed_fixed(f.a), b = placed_fixed(f.b);
			e = f.k == op::conj ? all({ a, b }) : any({ a, b });
		}
		return placed_fixed_[x] = e;
	}
	// p as a connective and its operands, a negation moved to them; one
	// operand where it is none
	std::pair<op, std::set<int>> opened(int p) {
		const bool no = f_[p].k == op::neg;
		const int x = no ? f_[p].a : p;
		const op k = f_[x].k;
		if (k != op::conj && k != op::disj) return { k, { p } };
		std::set<int> xs, turned;
		operands(k, x, xs);
		if (!no) return { k, xs };
		for (int o : xs) turned.insert(neg(o));
		return { k == op::conj ? op::disj : op::conj, turned };
	}
	std::map<std::array<int, 3>, int> placed_;
	int placed(about k, int p, int start) {
		if (refused_ || p == false_) return bottom_;
		if (p == true_) return top_;
		if (over_fixed(p)) return placed_fixed(p);
		const std::array<int, 3> key{ static_cast<int>(k), p, start };
		if (auto it = placed_.find(key); it != placed_.end())
			return it->second;
		tick();
		const int e = fixed_in(p) < 0 ? placed_moving(k, p, start)
			: placed_beside_fixed(k, p, start);
		return placed_[key] = e;
	}
	// Whether no step that x fixes is later than @p start.
	bool fixed_by(int x, int start) const {
		bool all = true;
		std::set<int> seen;
		each_node(x, seen, [&](int y) { all = all && (f_[y].k != op::fixed
			|| l_.fixed_step(f_[y].a) <= start); });
		return all;
	}
	// What the comparison @p x of a fixed step said, from that step on: a flag. No
	// formula reads a step before the first one of the game (see `letters`).
	int recalled(int x) {
		const auto [it, fresh] = flag_ids_.try_emplace({ x, 0 },
			static_cast<int>(flags_.size()));
		if (fresh) {
			flag s{ int_vector<int>(from_.size(), true_),
				int_vector<int>(from_.size(), false_) };
			s.b[number_of(l_.fixed_step(f_[x].a))]
				= letter(l_.fixed_instance(f_[x].a));
			flags_.push_back(std::move(s));
		}
		return make({ op::now, it->second, -1 });
	}
	// The parts over fixed steps have one value for the whole trace: they
	// stand outside where they are operands. Others are recalled, each by one flag,
	// where the statement starts no earlier, and else are told by cases.
	int placed_beside_fixed(about k, int p, int start) {
		const auto [o, xs] = opened(p);
		if (o == op::conj || o == op::disj) {
			std::vector<int> es;
			std::set<int> rest;
			for (int x : xs) {
				if (over_fixed(x)) es.push_back(placed_fixed(x));
				else if (o == op::disj && fixed_in(x) >= 0)
					es.push_back(placed(k, x, start));
				else rest.insert(x);
			}
			if (!es.empty()) {
				if (!rest.empty())
					es.push_back(placed(k, join(o, rest), start));
				return o == op::conj ? all(es) : any(es);
			}
		}
		if (fixed_by(p, start)) return placed_moving(k, rebuilt(p, [&](int y) {
			return f_[y].k == op::fixed ? recalled(y)
				: f_[y].k == op::letter || own_flags_.contains(y)
					? y : -1; }), start);
		if (o == op::conj || o == op::disj) {
			for (int x : xs) {
				const auto [q, ys] = opened(x);
				if (q != op::disj) continue;
				std::set<int> fixed, moving, others = xs;
				for (int y : ys) (over_fixed(y) ? fixed : moving).insert(y);
				if (fixed.empty()) continue;
				others.erase(x);
				const int v = placed_fixed(join(op::disj, fixed));
				const int beside = join(op::conj, others);
				return any({ all({ v, placed(k, beside, start) }),
					all({ negated(v), placed(k, conj(beside,
						join(op::disj, moving)), start) }) });
			}
		}
		const int c = fixed_in(p), v = placed_fixed(c);
		return any({ all({ v, placed(k, with_fixed(p, c, true_), start) }),
			all({ negated(v),
				placed(k, with_fixed(p, c, false_), start) }) });
	}
	int placed_moving(about k, int p, int start) {
		int_vector<int> row(from_.size(), false_);
		const int first = number_of(start);
		const int from = k == about::recurrence ? last_ : first;
		const int to = k == about::start ? first : last_;
		for (int i = from; i <= to; ++i) {
			tick();
			const auto [v, at] = read_at(p, i, start);
			row[at] = disj(row[at], v);
		}
		return row_literal(k == about::recurrence ? k : about::event, row);
	}
	int placed(int e, int start) {
		const expr x = e_[e];
		if (x.j == junction::none) return e;
		if (x.j == junction::literal) {
			const int v = placed(x.k, x.of, start);
			return x.holds ? v : negated(v);
		}
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(placed(p, start));
		return joined(x.j, parts);
	}
	// @p c with the clauses of a connective that start and end together as one
	// clause: the end is one step, so what they say of it is one event.
	clause_expr ends_joined(const clause_expr& c) {
		using kind = clause_expr::kind;
		if (c.k == kind::clause) return c;
		clause_expr out{ c.k, -1, {} };
		std::map<std::array<int, 3>, int> ends;
		auto put = [&](auto&& self, const clause_expr& x) -> void {
			const clause_expr y = x.k == c.k ? x : ends_joined(x);
			if (y.k == c.k) {
				for (const auto& z : y.of) self(self, z);
				return;
			}
			if (y.k == kind::clause && starts_[y.clause].over >= 0) {
				const asked_clause s = starts_[y.clause];
				const auto [it, fresh] = ends.try_emplace(
					{ s.over, s.runs, s.start }, y.clause);
				if (!fresh) {
					const int z = starts_[it->second].x;
					const int both = c.k == kind::all ? conj(z, s.x)
						: disj(z, s.x);
					it->second = clause_until(s.over, s.runs, both, s.start);
				}
				return;
			}
			out.of.push_back(y);
		};
		put(put, c);
		for (const auto& [_, i] : ends)
			out.of.push_back({ kind::clause, i, {} });
		return out;
	}
	void clauses_in(const clause_expr& c, std::set<int>& out) const {
		if (c.k == clause_expr::kind::clause) out.insert(c.clause);
		for (const auto& x : c.of) clauses_in(x, out);
	}
	int placed(const clause_expr& c) {
		if (c.k == clause_expr::kind::clause)
			return placed(exprs_[c.clause], starts_[c.clause].start);
		std::vector<int> parts;
		for (const auto& p : c.of) parts.push_back(placed(p));
		return joined(c.k == clause_expr::kind::all ? junction::all
			: junction::any, parts);
	}
	// events of a disjunction as one event, the same of recurrences, and of
	// their negations in a conjunction
	std::map<int, int> merged_;
	int merged(int e) {
		if (auto it = merged_.find(e); it != merged_.end())
			return it->second;
		const int m = merged_new(e);
		return merged_[e] = m;
	}
	int merged_new(int e) {
		const expr x = e_[e];
		if (x.j != junction::all && x.j != junction::any) return e;
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(merged(p));
		const int j = joined(x.j, parts);
		if (e_[j].j != x.j) return j;
		const bool holds = x.j == junction::any;
		std::map<about, int_vector<int>> rows;
		std::vector<int> out;
		for (int p : e_[j].parts) {
			const expr y = e_[p];
			if (y.j != junction::literal || y.holds != holds) {
				out.push_back(p);
				continue;
			}
			auto [it, fresh] = rows.try_emplace(y.k, rows_[y.of]);
			if (!fresh) for (size_t t = 0; t < it->second.size(); ++t)
				it->second[t] = disj(it->second[t], rows_[y.of][t]);
		}
		for (const auto& [k, row] : rows) {
			const int v = row_literal(k, row);
			out.push_back(holds ? v : negated(v));
		}
		return joined(x.j, out);
	}

	// An expression that many events decide one after the other has a vertex for
	// each set of those that came, as `ex x always o1 != x` for each set of values
	// that o1 took. With the flags in bits it is one recurrence, of what it says when
	// no event but those so far comes: that stays as it is once the last one has come.
	int events_in_flags(int e) {
		const expr x = e_[e];
		if (x.j != junction::all && x.j != junction::any) return e;
		std::vector<int> events, rest;
		size_t many = 0;
		for (int p : x.parts) {
			std::vector<int> ls;
			literals(p, ls);
			if (std::all_of(ls.begin(), ls.end(), [&](int l) {
				return e_[l].k == about::event; }))
					events.push_back(p), many += ls.size();
			else rest.push_back(events_in_flags(p));
		}
		if ((size_t{1} << std::min<size_t>(many, 32)) <= small_game)
			rest.insert(rest.end(), events.begin(), events.end());
		else {
			int_vector<int> row(from_.size(), false_);
			row.back() = so_far(joined(x.j, events));
			rest.push_back(row_literal(about::recurrence, row));
		}
		return joined(x.j, rest);
	}
	// What an expression over events says when none but those so far comes.
	int so_far(int e) {
		const expr x = e_[e];
		if (x.j == junction::none) return x.holds ? true_ : false_;
		if (x.j == junction::literal) {
			auto [it, fresh] = came_.try_emplace(x.of, (int) flags_.size());
			if (fresh) flags_.push_back(
				{ int_vector<int>(from_.size(), true_), rows_[x.of] });
			const int came = make({ op::now, it->second, -1 });
			return x.holds ? came : neg(came);
		}
		int out = x.j == junction::all ? true_ : false_;
		for (int p : x.parts) out = x.j == junction::all
			? conj(out, so_far(p)) : disj(out, so_far(p));
		return out;
	}
	std::map<int, int> came_; // the flag of an event, by its row

	// ── the game ─────────────────────────────────────────────────────────

	// The game of the clauses as they are; nullopt when it is refused or takes
	// more than the most work.
	std::optional<reduced_arena> made(const clause_expr& written) {
		work_ = 0, size_ = l_.size(), no_rule_ = false;
		const size_t clauses = starts_.size();
		auto a = made_of(ends_joined(written));
		starts_.resize(clauses);
		return a;
	}
	std::optional<reduced_arena> made_of(const clause_expr& c) {
		exprs_.assign(starts_.size(), bottom_);
		std::set<int> used;
		clauses_in(c, used);
		for (int i : used) {
			const auto [over, runs, x, start] = starts_[i];
			if (refused_) break;
			const int y = followed(x);
			exprs_[i] = over < 0 ? at_start(y)
				: at_end(y, over, conj(runs, neg(prev(since_(true_,
					disj(over, neg(runs)))))));
			if (std::exchange(no_rule_, false)) return std::nullopt;
		}
		if (refused_) return std::nullopt;
		// what is numbered by the steps of the game made before
		first_steps_ = 0, from_.clear(), flags_.clear(), flag_ids_.clear();
		rows_.clear(), row_ids_.clear(), instances_.clear();
		placed_.clear(), placed_fixed_.clear(), merged_.clear();
		row_reads_.clear(), flag_reads_.clear(), all_read_.clear();
		subjects_.clear(), came_.clear();
		decided_.clear(), renamed_.clear(), trees_.clear();
		count_first_steps();
		int e = merged(placed(c));
		if (refused_) return std::nullopt;
		if (in_bits_) e = events_in_flags(e);
		reduced_arena a = build(e);
		if (spent()) return std::nullopt;
		std::vector<size_t> starts{ a.init };
		a = quotient(std::move(a), starts);
		a.init = starts[0];
		a = in_layers(std::move(a));
		if (refused_) return std::nullopt;
		return a;
	}

	// x with each goal met at once, which implies x, or with each wait allowed
	// to go on for ever, which x implies. Below a negation there are past
	// formulas alone.
	int without_waits(int x, bool now, std::map<int, int>& done) {
		if (is_past(x)) return x;
		if (auto it = done.find(x); it != done.end()) return it->second;
		tick();
		const formula f = f_[x];
		const int p = without_waits(f.a, now, done);
		const int q = without_waits(f.b, now, done);
		return done[x] = f.k == op::conj ? conj(p, q)
			: f.k == op::disj ? disj(p, q)
			: f.k == op::until && now ? q
			: f.k == op::until || f.k == op::weak ? weak_(p, q)
			: ahead(f.k, p, q);
	}
	// The game of the clauses without their waits where it settles the winner
	// and has at most `most` vertices.
	template <typename Won>
	std::optional<reduced_arena> without_waits(const clause_expr& c, Won& won,
		size_t work, bool now, size_t most)
	{
		bool waits = false;
		std::map<int, int> done;
		for (auto& s : starts_) {
			const int x = without_waits(s.x, now, done);
			waits = waits || x != s.x;
			s.x = x;
		}
		if (!waits) return std::nullopt;
		auto a = game_within(c, work);
		if (std::exchange(refused_, nullptr) || !a || a->v.size() > most)
			return std::nullopt;
		const auto wins = a->init > reduced_arena::environment_wins
			? won(*a) : a->init == reduced_arena::system_wins;
		return wins == now ? std::move(a) : std::nullopt;
	}

	// The formulas one change away from x that imply it, or that it implies,
	// each with the depth of the change. Below a negation there are past
	// formulas alone, so what is stronger inside x makes x stronger.
	std::vector<std::pair<int, size_t>> nearer(int x, bool stronger) {
		std::vector<std::pair<int, size_t>> out;
		std::set<int> met{ x };
		std::vector<int> level{ x };
		for (size_t depth = 0; !level.empty(); ++depth) {
			std::vector<int> below;
			for (int y : level) {
				if (is_past(y)) continue;
				const formula f = f_[y];
				std::set<int> parts{ f.a, f.b }, to;
				if (f.k == op::conj || f.k == op::disj) {
					parts.clear(), operands(f.k, y, parts);
					if ((f.k == op::disj) == stronger) to = parts;
				} else if (f.k == op::trigger_ahead) {
					to.insert(stronger ? ahead(f.k, false_, f.b) : f.b);
				} else if (stronger) {
					to.insert(f.b);
					if (f.k == op::weak) to.insert(always_(f.a));
				} else {
					to.insert(disj(f.a, f.b));
					if (f.k == op::until) to.insert(until_(true_, f.b));
					if (f.k == op::since_ahead)
						to.insert(ahead(f.k, true_, f.b));
				}
				for (int z : to) if (z != y) {
					tick();
					const int by = replaced(x, y, z);
					if (by != x && by != true_ && by != false_)
						out.emplace_back(by, depth);
				}
				for (int p : parts) if (met.insert(p).second)
					below.push_back(p);
			}
			level = std::move(below);
		}
		return out;
	}
	size_t waits_in(int x) const {
		size_t n = 0;
		each_of(x, [&](int y) { n += f_[y].k >= op::until; });
		return n;
	}
	// The first game with the winner of the clauses among those of stronger
	// and of weaker ones, the nearest and shortest first, for 4 times `work`
	// in all. One that settles the winner most often has a small game: each
	// gets a small part of the work. Below one with a game of its own no other
	// is asked: what is stronger than a lost one is lost.
	template <typename Won>
	std::optional<reduced_arena> nearby(const clause_expr& c, Won& won,
		size_t work)
	{
		most_work_ = work / 16;
		using clauses = std::vector<int>; // the formula of each
		struct candidate {
			size_t cost, waits, number;
			bool stronger;
			clauses xs;
			bool operator<(const candidate& o) const {
				return std::tie(cost, waits, number)
					< std::tie(o.cost, o.waits, o.number);
			}
		};
		std::set<candidate> open;
		std::set<std::pair<bool, clauses>> met;
		auto open_from = [&](const clauses& xs, bool stronger, size_t cost) {
			for (size_t i = 0; i < xs.size(); ++i) {
				auto changes = nearer(xs[i], stronger);
				// a clause of several can go
				if (xs.size() > 1) changes.emplace_back(
					stronger ? false_ : true_, 0);
				for (const auto& [y, depth] : changes) {
					clauses to = xs;
					to[i] = y;
					if (!met.emplace(stronger, to).second) continue;
					size_t waits = 0;
					for (int x : to) waits += waits_in(x);
					open.insert({ cost + 1 + depth, waits, met.size(),
						stronger, std::move(to) });
				}
			}
		};
		clauses written;
		for (const auto& s : starts_) written.push_back(s.x);
		for (bool stronger : { true, false }) open_from(written, stronger, 0);
		for (size_t done = 0;
			done < 4 * work && !open.empty() && !other_ended_;
			done += worked())
		{
			const candidate at = *open.begin();
			open.erase(open.begin());
			for (size_t i = 0; i < at.xs.size(); ++i)
				starts_[static_cast<int>(i)].x = at.xs[i];
			auto a = made(c);
			if (std::exchange(refused_, nullptr)) continue;
			if (!a) { open_from(at.xs, at.stronger, at.cost); continue; }
			const auto wins = a->init > reduced_arena::environment_wins
				? won(*a) : a->init == reduced_arena::system_wins;
			if (wins == at.stronger) return a;
		}
		return std::nullopt;
	}

	using flags_t = int_vector<bool>;
	// the stretch the step is in and the flags before it; with the flags in
	// bits, whether it is the first step, before which none is set
	struct state {
		int step;
		flags_t flags;
		bool first = false;
	};
	int flag_before(int i, const state& s) {
		return !in_bits_ ? int{ s.flags[i] }
			: s.first ? 0 : bit_of(i);
	}
	// The letter of flag i in bits. It is read beside what sets the flag, at the
	// steps before too where the last ones set none: a table that has these letters
	// first and all the bits after them remembers each set of flags.
	int bit_of(int i) {
		if (static_cast<size_t>(i) >= bits_.size()) bits_.resize(flags_.size(), -1);
		if (bits_[i] >= 0) return bits_[i];
		int read = 0;
		std::set<int> seen;
		const auto& b = flags_[i].b;
		for (auto x = b.rbegin(); x != b.rend() && !read; ++x)
			each_node(*x, seen, [&](int y) {
				if (!read && f_[y].k == op::letter && f_[y].a > 1)
					read = f_[y].a; });
		return bits_[i] = l_.remembered(i, read);
	}
	int_vector<int> bits_;

	// the letters the formulas say at the state read last, each with the
	// number of its reading
	std::vector<std::pair<size_t, int>> said_;
	size_t reading_ = 0;
	void read_next_state() {
		said_.resize(f_.size());
		++reading_;
	}
	int value_at(int x, const state& s) {
		if (const auto& [at, v] = said_[static_cast<size_t>(x)];
			at == reading_) return v;
		++work_;
		const formula f = f_[x];
		int v = 0;
		switch (f.k) {
		case op::letter: v = f.a; break;
		case op::before: v = flag_before(f.a, s); break;
		case op::now: v = next_flag(f.a, s); break;
		case op::neg: v = l_.neg(value_at(f.a, s)); break;
		case op::conj: v = l_.conj(value_at(f.a, s), value_at(f.b, s)); break;
		default: v = l_.disj(value_at(f.a, s), value_at(f.b, s));
		}
		said_[static_cast<size_t>(x)] = { reading_, v };
		return v;
	}
	int next_flag(int i, const state& s) {
		const int b = value_at(flags_[i].b[s.step], s);
		const int before = flag_before(i, s);
		if (before == 0) return b;
		const int a = value_at(flags_[i].a[s.step], s);
		return l_.disj(b, before == 1 ? a : l_.conj(before, a));
	}
	// the flags that instances read from stretch t on
	int_vector<int> flags_in(const int_vector<int>& row, int t) {
		std::set<int> seen, out;
		for (size_t u = static_cast<size_t>(t); u < row.size(); ++u)
			each_node(row[u], seen, [&](int y) {
				++work_;
				if (f_[y].k == op::now || f_[y].k == op::before)
					out.insert(f_[y].a);
			});
		return { out.begin(), out.end() };
	}
	// the same by a row and by a flag's operands, with its number and step
	std::map<std::pair<int, int>, int_vector<int>> row_reads_, flag_reads_;
	const int_vector<int>& row_reads(int row, int t) {
		auto [it, fresh] = row_reads_.try_emplace({ row, t });
		if (fresh) it->second = flags_in(rows_[row], t);
		return it->second;
	}
	const int_vector<int>& flag_reads(int i, int t) {
		auto [it, fresh] = flag_reads_.try_emplace({ i, t });
		if (fresh) {
			int_vector<int> both = flags_[i].a;
			both.insert(both.end(), flags_[i].b.begin() + t,
				flags_[i].b.end());
			it->second = flags_in(both, t);
		}
		return it->second;
	}
	// the flags a row can read from step t on
	std::vector<int> flags_read(int row, int t, const flags_t& flags) {
		std::vector<int> todo, out;
		add_all(todo, row_reads(row, t));
		std::vector<bool> seen(flags_.size(), false);
		while (!todo.empty()) {
			const auto i = static_cast<size_t>(todo.back());
			todo.pop_back();
			++work_;
			if (seen[i]) continue;
			seen[i] = true, out.push_back(static_cast<int>(i));
			const flag& s = flags_[static_cast<int>(i)];
			// a flag that stays reads nothing more
			if (!flags[i] || !std::all_of(s.a.begin() + t, s.a.end(),
				[&](int x) { return x == true_; }))
					add_all(todo, flag_reads(static_cast<int>(i), t));
		}
		std::sort(out.begin(), out.end());
		return out;
	}
	// the same where no flag holds
	std::map<std::pair<int, int>, std::vector<int>> all_read_;
	const std::vector<int>& flags_read(int row, int t) {
		auto [it, fresh] = all_read_.try_emplace({ row, t });
		if (fresh) it->second = flags_read(row, t,
			flags_t(flags_.size(), false));
		return it->second;
	}
	static void add_all(std::vector<int>& to, const int_vector<int>& from) {
		to.insert(to.end(), from.begin(), from.end());
	}
	// a literal of an expression, its value left out
	using subject = std::pair<about, int>;
	// e with a literal decided, or renamed to another row
	std::map<std::tuple<int, subject, int>, int> decided_, renamed_;
	int decided(int e, const subject& l, bool value) {
		const expr x = e_[e];
		if (x.j == junction::none) return e;
		if (x.j == junction::literal) return subject{ x.k, x.of } != l ? e
			: value == x.holds ? top_ : bottom_;
		auto [it, fresh] = decided_.try_emplace({ e, l, value }, e);
		if (!fresh) return it->second;
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(decided(p, l, value));
		return it->second = joined(x.j, parts);
	}
	int renamed(int e, const subject& l, int row) {
		const expr x = e_[e];
		if (x.j == junction::none) return e;
		if (x.j == junction::literal) {
			if (subject{ x.k, x.of } != l) return e;
			const int y = literal(x.k, row);
			return x.holds ? y : negated(y);
		}
		auto [it, fresh] = renamed_.try_emplace({ e, l, row }, e);
		if (!fresh) return it->second;
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(renamed(p, l, row));
		return it->second = joined(x.j, parts);
	}
	// the literals of e, each once, its events first
	std::map<int, std::vector<subject>> subjects_;
	const std::vector<subject>& subjects(int e) {
		auto [it, fresh] = subjects_.try_emplace(e);
		if (!fresh) return it->second;
		for (about k : { about::event, about::recurrence })
			for (int row : rows_of(e, k)) it->second.emplace_back(k, row);
		return it->second;
	}
	// the rows of e of one kind, each once, in the order they stand
	std::vector<int> rows_of(int e, about k) const {
		std::vector<int> ls, out;
		literals(e, ls);
		for (int l : ls) if (e_[l].k == k) add_new(out, { e_[l].of });
		return out;
	}

	// The Zielonka tree of a residual whose events have not happened: a play
	// holds a leaf, and each step moves it by the recurrences it meets.
	using colours = std::set<size_t>;
	struct zielonka {
		struct move {
			bool lowest;     // no node below: `some` is not asked
			colours some;    // one of these met,
			colours none;    // and none of these
			size_t leaf;
			int priority;
		};
		std::vector<int> rows; // of the colours
		std::vector<std::vector<move>> moves; // per leaf, in this order
	};
	struct tree_node {
		colours in;
		std::vector<tree_node> sub;
		size_t leaf; // the first one below
	};
	// what a set of recurrences met forever holds, and lacks
	using condition = std::pair<colours, colours>;
	std::map<int, zielonka> trees_;

	static bool within(const colours& a, const colours& b) {
		return std::includes(b.begin(), b.end(), a.begin(), a.end());
	}
	static colours minus(const colours& a, const colours& b) {
		colours out;
		for (size_t x : a) if (!b.contains(x)) out.insert(x);
		return out;
	}
	void absorb(std::vector<condition>& cs) {
		std::vector<condition> out;
		for (size_t i = 0; i < cs.size() && !spent(); ++i) {
			bool kept = true;
			for (size_t j = 0; kept && j < cs.size(); ++j)
				if (tick(), i != j && within(cs[j].first, cs[i].first)
					&& within(cs[j].second, cs[i].second)
					&& (cs[i] != cs[j] || j < i)) kept = false;
			if (kept) out.push_back(cs[i]);
		}
		cs = std::move(out);
	}
	std::vector<condition> conditions(int e, const std::vector<int>& rows) {
		tick();
		if (spent()) return {};
		const expr& x = e_[e];
		if (e == top_) return { {} };
		if (e == bottom_) return {};
		if (x.j == junction::literal) {
			const auto c = static_cast<size_t>(std::find(rows.begin(),
				rows.end(), x.of) - rows.begin());
			return { x.holds ? condition{ { c }, {} }
				: condition{ {}, { c } } };
		}
		std::vector<condition> out;
		if (x.j == junction::any) {
			for (int p : x.parts) for (auto& c : conditions(p, rows))
				out.push_back(std::move(c));
			return absorb(out), out;
		}
		out.push_back({});
		for (int p : x.parts) {
			std::vector<condition> next;
			for (const auto& c : conditions(p, rows))
				for (const auto& o : out) {
					condition n = o;
					n.first.insert(c.first.begin(), c.first.end());
					n.second.insert(c.second.begin(), c.second.end());
					if (minus(n.first, n.second) == n.first)
						next.push_back(std::move(n));
				}
			absorb(next);
			out = std::move(next);
		}
		return out;
	}
	const zielonka& tree_of(int residual) {
		if (auto it = trees_.find(residual); it != trees_.end())
			return it->second;
		zielonka z;
		int e = residual;
		for (int row : rows_of(e, about::event))
			e = decided(e, { about::event, row }, false);
		z.rows = rows_of(e, about::recurrence);
		const auto holds = conditions(e, z.rows);
		const auto fails = conditions(negated(e), z.rows);
		colours full;
		for (size_t c = 0; c < z.rows.size(); ++c) full.insert(c);
		// the largest subsets whose value differs, one level below another
		auto grow = [&](auto&& self, const colours& in, bool value)
			-> tree_node
		{
			tick();
			if (spent()) return { in, {}, 0 };
			std::vector<colours> below;
			for (const auto& [some, none] : value ? fails : holds)
				if (within(some, in)) add_new(below, { minus(in, none) });
			tree_node n{ in, {}, 0 };
			for (const auto& s : below)
				if (std::none_of(below.begin(), below.end(),
					[&](const auto& o) { tick();
						return o != s && within(s, o); }))
						n.sub.push_back(self(self, s, !value));
			return n;
		};
		const bool value = std::any_of(holds.begin(), holds.end(),
			[](const auto& c) { return c.second.empty(); });
		tree_node root = grow(grow, full, value);
		auto depth = [](auto&& self, const tree_node& n) -> int {
			int d = 0;
			for (const auto& s : n.sub) d = std::max(d, 1 + self(self, s));
			return d;
		};
		int top = depth(depth, root);
		if ((top % 2 == 1) != value) ++top;
		using path = std::vector<std::pair<size_t, const tree_node*>>;
		std::vector<path> leaves;
		path at;
		auto walk = [&](auto&& self, tree_node& n, size_t i) -> void {
			tick();
			if (spent()) return;
			n.leaf = leaves.size();
			at.emplace_back(i, &n);
			if (n.sub.empty()) leaves.push_back(at);
			for (size_t k = 0; k < n.sub.size(); ++k)
				self(self, n.sub[k], k);
			at.pop_back();
		};
		walk(walk, root, 0);
		if (spent()) {
			z.moves.assign(1, {});
			return trees_.emplace(residual, std::move(z)).first->second;
		}
		for (size_t i = 0; i < leaves.size(); ++i) {
			tick();
			const path& p = leaves[i];
			auto& row = z.moves.emplace_back();
			for (size_t k = 0; k < p.size(); ++k) {
				const tree_node& n = *p[k].second;
				const bool lowest = k + 1 == p.size();
				typename zielonka::move m{ lowest, {}, minus(full, n.in), i,
					top - static_cast<int>(k) };
				if (!lowest) {
					m.some = minus(n.in, p[k + 1].second->in);
					const size_t next = (p[k + 1].first + 1) % n.sub.size();
					m.leaf = n.sub[next].leaf;
				}
				row.push_back(std::move(m));
			}
		}
		return trees_.emplace(residual, std::move(z)).first->second;
	}

	static reduced_arena sinks() {
		reduced_arena a;
		a.v = { { false, 1, { { 1, reduced_arena::system_wins } } },
			{ false, 0, { { 1, reduced_arena::environment_wins } } } };
		return a;
	}
	// the edges of a vertex, one to each target
	struct edges_to {
		std::map<size_t, int> label;
		void add(L& l, int by, size_t dst) {
			if (by == 0) return;
			int& all = label[dst];
			all = l.disj(all, by);
		}
		std::vector<reduced_arena::edge> all() const {
			std::vector<reduced_arena::edge> out;
			for (const auto& [dst, by] : label) out.push_back({ by, dst });
			return out;
		}
	};

	// The game of each literal alone, all in one arena: an event is won when
	// it happens, a recurrence when it is met for ever, which priority 1 says
	// of the step before. `starts` gets the first vertex of each.
	reduced_arena alone(const std::vector<subject>& ls,
		std::vector<size_t>& starts)
	{
		reduced_arena a = sinks();
		const flags_t no_flag(flags_.size(), false);
		for (const auto& [k, row] : ls) {
			using key = std::pair<int, std::vector<int>>; // the flags that hold
			std::map<key, size_t> system_of;
			std::map<std::pair<size_t, bool>, size_t> environment_of;
			std::vector<key> todo;
			auto vertex = [&](const key& s, bool met) {
				auto [to, unseen] = system_of.try_emplace(s, a.v.size());
				if (unseen) a.v.push_back({ true, 0, {} }), todo.push_back(s);
				auto [it, fresh] = environment_of.try_emplace({ to->second,
					met }, a.v.size());
				if (fresh) a.v.push_back({ false, met, { { 1, to->second } } });
				return it->second;
			};
			starts.push_back(vertex({ 0, {} }, false));
			state s{ 0, no_flag };
			while (!todo.empty() && !spent()) {
				const key at = todo.back();
				todo.pop_back();
				s.step = at.first;
				// with the flags in bits, {} is the first step and {0} later
				s.first = in_bits_ && at.second.empty();
				if (!in_bits_) for (int i : at.second) s.flags[i] = true;
				read_next_state();
				if (in_bits_) {
					auto& bits = a.v[system_of.at(at)].bits;
					for (int f : flags_read(row, repeats(s.step) ? s.step
						: std::min(s.step + 1, last_)))
							bits.emplace_back(f, next_flag(f, s));
				}
				edges_to edges;
				const int v = value_at(rows_[row][s.step], s);
				// the step before one of stretch `next`, where `when` holds
				auto step = [&](int when, int next) {
					if (in_bits_) {
						const int yes = l_.conj(when, v);
						const int no = l_.conj(when, l_.neg(v));
						const bool never = k == about::event && std::all_of(
							rows_[row].begin() + next, rows_[row].end(),
							[&](int x) { return x == false_; });
						edges.add(l_, yes, k == about::event
							? reduced_arena::system_wins
							: vertex({ next, { 0 } }, true));
						return edges.add(l_, no, never
							? reduced_arena::environment_wins
							: vertex({ next, { 0 } }, false));
					}
					// the flags of the next step, those with one letter at once
					std::map<int, std::vector<int>> flags_by;
					for (int f : flags_read(row, next))
						flags_by[next_flag(f, s)].push_back(f);
					const std::vector<std::pair<int, std::vector<int>>> by(
						flags_by.begin(), flags_by.end());
					flags_t flags = no_flag;
					auto with_flags = [&](auto&& self, int label, bool met,
						size_t i) -> void
					{
						tick();
						if (label == 0 || spent()) return;
						if (i < by.size()) {
							const auto& [w, fs] = by[i];
							for (int f : fs) flags[f] = true;
							self(self, l_.conj(label, w), met, i + 1);
							for (int f : fs) flags[f] = false;
							return self(self, l_.conj(label, l_.neg(w)), met,
								i + 1);
						}
						std::vector<int> holds;
						for (int f : flags_read(row, next, flags))
							if (flags[f]) holds.push_back(f);
						edges.add(l_, label, vertex({ next, holds }, met));
					};
					const int yes = l_.conj(when, v);
					const int no = l_.conj(when, l_.neg(v));
					if (k == about::recurrence) {
						with_flags(with_flags, yes, true, 0);
						return with_flags(with_flags, no, false, 0);
					}
					edges.add(l_, yes, reduced_arena::system_wins);
					if (std::all_of(rows_[row].begin() + next,
						rows_[row].end(), [&](int x) { return x == false_; }))
							edges.add(l_, no, reduced_arena::environment_wins);
					else with_flags(with_flags, no, false, 0);
				};
				if (repeats(s.step)) {
					step(l_.neg(l_.clock()), s.step);
					step(l_.clock(), s.step + 1);
				} else step(1, std::min(s.step + 1, last_));
				if (!in_bits_) for (int i : at.second) s.flags[i] = false;
				a.v[system_of.at(at)].edges = edges.all();
			}
		}
		return a;
	}

	// The arena with its clock read off: what a vertex plays while a stretch
	// lasts and what it plays at the last step are vertices of their own.
	reduced_arena in_layers(reduced_arena a) {
		bool clocked = false;
		for (int i = 0; i < last_; ++i) clocked = clocked || repeats(i);
		if (!clocked) return a;
		const size_t n = a.v.size();
		auto reads = [&](int l) {
			return l_.clocked(l, false) != l_.clocked(l, true); };
		auto reads_clock = [&](size_t x) {
			return std::ranges::any_of(a.v[x].edges, [&](const auto& e) {
					return reads(e.label); })
				|| std::ranges::any_of(a.v[x].bits, [&](const auto& b) {
					return reads(b.second); });
		};
		a.steady.assign(n, true);
		for (size_t x = 0; x < n; ++x) if (reads_clock(x)) a.steady[x] = false;
		for (bool changed = true; changed; ) {
			changed = false;
			for (size_t x = 0; x < n; ++x) if (a.steady[x]
				&& std::any_of(a.v[x].edges.begin(), a.v[x].edges.end(),
					[&](const auto& e) { return !a.steady[e.dst]; }))
						a.steady[x] = false, changed = true;
		}
		// the environment vertex x with the edges after it at such a step
		std::array<std::map<size_t, size_t>, 2> made;
		auto played = [&](size_t x, bool last) {
			auto [it, fresh] = made[last].try_emplace(x, 0);
			if (!fresh) return it->second;
			reduced_arena::vertex now = a.v[a.v[x].edges[0].dst];
			std::erase_if(now.edges, [&](auto& e) {
				return (e.label = l_.clocked(e.label, last)) == 0; });
			for (auto& [_, l] : now.bits) l = l_.clocked(l, last);
			const size_t id = a.v.size();
			a.v.push_back({ false, a.v[x].priority, { { 1, id + 1 } } });
			a.v.push_back(std::move(now));
			return it->second = id;
		};
		std::set<size_t> at{ a.init };
		// the layer of `steps` steps; `at` gets the vertices after it
		auto add = [&](int steps, bool last) {
			reduced_arena::layer now{ steps, {} };
			std::set<size_t> next;
			std::vector<size_t> todo(at.begin(), at.end());
			while (!todo.empty()) {
				const size_t x = todo.back();
				todo.pop_back(), tick();
				if (a.steady[x]) { next.insert(x); continue; }
				if (now.plays.contains(x)) continue;
				const size_t y = now.plays[x] = played(x, last);
				for (const auto& e : a.v[y + 1].edges) {
					next.insert(e.dst);
					if (!last) todo.push_back(e.dst);
				}
			}
			if (!last) next.insert(at.begin(), at.end());
			at = std::move(next), a.layers.push_back(std::move(now));
		};
		for (int i = 0; i < last_; ++i) {
			if (repeats(i)) add(from_[i + 1] - from_[i] - 1, false);
			add(1, true);
		}
		a.steady.resize(a.v.size(), false);
		// the vertices that wait for the clock are played as others, and the
		// rest do not read it
		for (size_t x = 0; x < n; ++x) {
			if (!a.steady[x]) a.v[x].edges.clear();
			for (auto& e : a.v[x].edges) e.label = l_.clocked(e.label, true);
			for (auto& [_, l] : a.v[x].bits) l = l_.clocked(l, true);
		}
		if (!std::all_of(at.begin(), at.end(),
			[&](size_t x) { return a.steady[x]; }))
				refuse("a stretch goes on after its last step", 0);
		return a;
	}

	// The game of e: its state is what is left of e, where each literal
	// stands in its own game, and the leaf of the Zielonka tree. A literal
	// that has one winner from there on is decided, and two of a kind at one
	// vertex are one.
	reduced_arena build(int e) {
		const std::vector<subject> all = subjects(e);
		std::vector<size_t> starts;
		reduced_arena each = alone(all, starts);
		if (spent()) return each;
		const reduced_arena one = quotient(std::move(each), starts);
		struct place {
			int left;
			std::vector<size_t> at; // for each of its literals
			size_t leaf;
			auto key() const { return std::tie(left, at, leaf); }
			bool operator<(const place& o) const { return key() < o.key(); }
		};
		reduced_arena a = sinks();
		std::map<place, size_t> system_of;
		std::map<std::pair<size_t, int>, size_t> environment_of;
		std::vector<std::pair<place, size_t>> todo;
		auto vertex = [&](const place& s, int priority) {
			auto [to, unseen] = system_of.try_emplace(s, a.v.size());
			if (unseen) a.v.push_back({ true, 0, {} }),
				todo.emplace_back(s, to->second);
			auto [it, fresh] = environment_of.try_emplace({ to->second,
				priority }, a.v.size());
			if (fresh) a.v.push_back({ false, priority,
				{ { 1, to->second } } });
			return it->second;
		};
		// where a step from the vertex x of a literal's game can lead: a sink
		// or the system vertex after it, on `by`, and `met` where the
		// recurrence is met
		struct step_to { size_t dst; int by, met; };
		std::map<size_t, std::vector<step_to>> steps_from;
		auto after = [&](size_t y) {
			return y <= reduced_arena::environment_wins ? y
				: one.v[y].edges[0].dst;
		};
		auto steps_of = [&](size_t x) -> const std::vector<step_to>& {
			auto [it, fresh] = steps_from.try_emplace(x);
			if (!fresh) return it->second;
			std::map<size_t, size_t> at;
			for (const auto& m : one.v[x].edges) {
				const auto [to, unseen] = at.try_emplace(after(m.dst),
					it->second.size());
				if (unseen) it->second.push_back({ to->first, 0, 0 });
				step_to& y = it->second[to->second];
				y.by = l_.disj(y.by, m.label);
				if (one.v[m.dst].priority % 2)
					y.met = l_.disj(y.met, m.label);
			}
			return it->second;
		};
		// adds the vertices after a step on `label` to where the literals
		// `of` stand then; `met` says where each recurrence is met. The goals
		// met are tested in the order the leaf asks for them, so that a step
		// has no edge for each set of them.
		auto enter = [&](int label, int left, const std::vector<subject>& of,
			const std::vector<size_t>& at, const std::vector<int>& met,
			const place* from, auto&& add) -> void
		{
			std::map<subject, size_t> stands;
			std::map<std::pair<about, size_t>, int> first;
			for (size_t i = 0; i < of.size(); ++i) {
				if (at[i] <= reduced_arena::environment_wins) {
					left = decided(left, of[i],
						at[i] == reduced_arena::system_wins);
					continue;
				}
				stands[of[i]] = at[i];
				const auto [it, fresh] = first.try_emplace({ of[i].first,
					at[i] }, of[i].second);
				if (!fresh) left = renamed(left, of[i], it->second);
			}
			if (left == top_) return add(label, reduced_arena::system_wins);
			if (left == bottom_)
				return add(label, reduced_arena::environment_wins);
			place to{ left, {}, 0 };
			for (const subject& l : subjects(left)) to.at.push_back(stands.at(l));
			if (!from || left != from->left) return add(label, vertex(to, 0));
			// the leaf moves only where nothing else can change again
			const zielonka& z = tree_of(left);
			std::vector<int> met_by;
			for (int row : z.rows) {
				const auto i = std::find(of.begin(), of.end(),
					subject{ about::recurrence, row }) - of.begin();
				met_by.push_back(met[static_cast<size_t>(i)]);
			}
			auto any_met = [&](const colours& cs) {
				int x = 0;
				for (size_t c : cs) x = l_.disj(x, met_by[c]);
				return x;
			};
			for (const auto& m : z.moves[from->leaf]) {
				tick();
				if (label == 0) return;
				const int by = l_.conj(m.lowest ? label
					: l_.conj(label, any_met(m.some)),
					l_.neg(any_met(m.none)));
				if (by == 0) continue;
				to.leaf = m.leaf;
				add(by, vertex(to, m.priority));
				label = l_.conj(label, l_.neg(by));
			}
			if (label != 0) add(label, reduced_arena::environment_wins);
		};
		for (size_t& x : starts) x = after(x);
		enter(1, e, all, starts, {}, nullptr,
			[&](int, size_t x) { a.init = x; });
		while (!todo.empty() && !spent()) {
			const auto [s, id] = todo.back();
			todo.pop_back();
			const std::vector<subject> of = subjects(s.left);
			std::vector<size_t> at(of.size());
			std::vector<int> met(of.size());
			edges_to edges;
			auto add = [&](int by, size_t dst) { edges.add(l_, by, dst); };
			auto with = [&](auto&& self, int label, int left, size_t i) -> void {
				tick();
				if (label == 0 || spent()) return;
				if (left == top_) return add(label,
					reduced_arena::system_wins);
				if (left == bottom_) return add(label,
					reduced_arena::environment_wins);
				if (i == of.size())
					return enter(label, s.left, of, at, met, &s, add);
				for (const step_to& m : steps_of(s.at[i])) {
					at[i] = m.dst, met[i] = m.met;
					self(self, l_.conj(label, m.by), m.dst
						> reduced_arena::environment_wins ? left
						: decided(left, of[i],
							m.dst == reduced_arena::system_wins), i + 1);
				}
			};
			with(with, 1, s.left, 0);
			a.v[id].edges = edges.all();
			std::map<int, int> bits;
			for (size_t x : s.at) bits.insert(one.v[x].bits.begin(),
				one.v[x].bits.end());
			a.v[id].bits.assign(bits.begin(), bits.end());
		}
		return a;
	}

public:
	/// The components of the vertices `in` in the order a search closes them,
	/// so after those they lead to; `cyclic` where a play can stay.
	struct components {
		std::vector<size_t> of;
		std::vector<bool> cyclic;
	};
	static components components_of(const reduced_arena& a,
		const std::vector<bool>& in)
	{
		const size_t n = a.v.size(), none = n;
		components c{ std::vector<size_t>(n, none), {} };
		std::vector<size_t> index(n, none), low(n), open;
		std::vector<std::pair<size_t, size_t>> path; // vertex, next edge
		size_t seen = 0;
		for (size_t root = 0; root < n; ++root) {
			if (!in[root] || index[root] != none) continue;
			path.emplace_back(root, 0);
			while (!path.empty()) {
				const size_t x = path.back().first;
				if (path.back().second == 0 && index[x] == none)
					index[x] = low[x] = seen++, open.push_back(x);
				if (path.back().second < a.v[x].edges.size()) {
					const size_t y = a.v[x].edges[path.back().second++].dst;
					if (!in[y]) continue;
					if (index[y] == none) path.emplace_back(y, 0);
					else if (c.of[y] == none)
						low[x] = std::min(low[x], index[y]);
					continue;
				}
				path.pop_back();
				if (!path.empty()) low[path.back().first] = std::min(
					low[path.back().first], low[x]);
				if (low[x] != index[x]) continue;
				bool cycle = open.back() != x;
				for (const auto& e : a.v[x].edges) cycle = cycle || e.dst == x;
				size_t y;
				do y = open.back(), open.pop_back(),
					c.of[y] = c.cyclic.size();
				while (y != x);
				c.cyclic.push_back(cycle);
			}
		}
		return c;
	}
private:

	// The least priorities that give every play its winner, over the vertices
	// `in` alone; -1 where no play passes twice (Carton and Maceiras,
	// Computing the Rabin index of a parity automaton, 1999).
	static std::vector<int> least_priorities(const reduced_arena& a,
		const std::vector<bool>& in)
	{
		const size_t n = a.v.size();
		const auto c = components_of(a, in);
		std::vector<int> least(n, -1), top(c.cyclic.size(), -1), below = top;
		std::vector<bool> rest(n, false);
		bool more = false;
		for (size_t x = 0; x < n; ++x) if (in[x] && c.cyclic[c.of[x]])
			top[c.of[x]] = std::max(top[c.of[x]], a.v[x].priority);
		for (size_t x = 0; x < n; ++x) if (in[x] && c.cyclic[c.of[x]]
			&& a.v[x].priority < top[c.of[x]]) rest[x] = more = true;
		if (more) least = least_priorities(a, rest);
		for (size_t x = 0; x < n; ++x) if (least[x] >= 0)
			below[c.of[x]] = std::max(below[c.of[x]], least[x]);
		for (size_t x = 0; x < n; ++x)
			if (in[x] && c.cyclic[c.of[x]] && least[x] < 0) {
				const int b = below[c.of[x]], p = top[c.of[x]] % 2;
				least[x] = b < 0 ? p : b + (b % 2 != p);
			}
		return least;
	}
	static std::vector<int> least_priorities(const reduced_arena& a) {
		return least_priorities(a, std::vector<bool>(a.v.size(), true));
	}

	// The vertices that are still reached, in their order, and the sinks.
	static void only_reached(reduced_arena& a, std::vector<size_t>& starts) {
		std::vector<bool> reached(a.v.size(), false);
		std::vector<size_t> todo{ 0, 1 }, id(a.v.size());
		todo.insert(todo.end(), starts.begin(), starts.end());
		for (size_t x : todo) reached[x] = true;
		while (!todo.empty()) {
			const size_t x = todo.back();
			todo.pop_back();
			for (const auto& e : a.v[x].edges) if (!reached[e.dst])
				reached[e.dst] = true, todo.push_back(e.dst);
		}
		size_t n = 0;
		for (size_t x = 0; x < a.v.size(); ++x) if (reached[x])
			id[x] = n, std::swap(a.v[n++], a.v[x]);
		a.v.resize(n);
		for (size_t& x : starts) x = id[x];
		for (auto& v : a.v) for (auto& e : v.edges) e.dst = id[e.dst];
	}

	// A vertex whose plays all have one winner is the sink of that player.
	static void settle(reduced_arena& a, std::vector<size_t>& starts) {
		const size_t n = a.v.size();
		const auto least = least_priorities(a);
		std::vector<std::vector<size_t>> from(n);
		for (size_t x = 0; x < n; ++x) for (const auto& e : a.v[x].edges)
			from[e.dst].push_back(x);
		auto some_play = [&](int parity) {
			std::vector<bool> some(n, false);
			std::vector<size_t> todo;
			auto meet = [&](size_t x) {
				if (!some[x]) some[x] = true, todo.push_back(x);
			};
			for (size_t x = 0; x < n; ++x)
				if (least[x] >= 0 && least[x] % 2 == parity) meet(x);
			while (!todo.empty()) {
				const size_t x = todo.back();
				todo.pop_back();
				for (size_t y : from[x]) meet(y);
			}
			return some;
		};
		const auto won = some_play(1), lost = some_play(0);
		auto settled = [&](size_t x) {
			return !won[x] ? reduced_arena::environment_wins
				: !lost[x] ? reduced_arena::system_wins : x;
		};
		for (auto& v : a.v) for (auto& e : v.edges) e.dst = settled(e.dst);
		for (size_t& x : starts) x = settled(x);
		only_reached(a, starts);
	}

	// one label to each target, by the numbers `of` the targets
	std::vector<std::pair<size_t, int>> moves(const reduced_arena& a, size_t x,
		const std::vector<size_t>& of)
	{
		std::map<size_t, std::vector<int>> to;
		for (const auto& e : a.v[x].edges) to[of[e.dst]].push_back(e.label);
		std::vector<std::pair<size_t, int>> out;
		for (auto& [y, labels] : to) {
			std::sort(labels.begin(), labels.end());
			int label = 0;
			for (int l : labels) label = l_.disj(label, l);
			out.emplace_back(y, label);
		}
		return out;
	}

	// The priorities shifted, so that those of a component are the largest
	// up to those it leads to: what plays alike then has the same (Loeding,
	// Efficient minimization of deterministic weak omega-automata, 2001).
	static std::vector<int> levels(const reduced_arena& a, const components& c,
		const std::vector<int>& least)
	{
		std::vector<std::vector<size_t>> members(c.cyclic.size());
		for (size_t x = 0; x < a.v.size(); ++x) members[c.of[x]].push_back(x);
		std::vector<int> level(a.v.size(), 0);
		for (size_t k = 0; k < members.size(); ++k) {
			int next = 1, top = 0;
			for (size_t x : members[k]) {
				top = std::max(top, least[x]);
				for (const auto& e : a.v[x].edges) if (c.of[e.dst] != k)
					next = std::min(next, level[e.dst]);
			}
			const int room = next - top, shift = room - (room & 1);
			for (size_t x : members[k])
				level[x] = c.cyclic[k] ? least[x] + shift : next;
		}
		const int lowest = *std::min_element(level.begin(), level.end());
		for (int& p : level) p += -lowest + (lowest & 1);
		return level;
	}

	// The game with one vertex for all that play alike: the same player and
	// priority, and the same labels to vertices that play alike.
	reduced_arena quotient(reduced_arena a, std::vector<size_t>& starts) {
		using signature = std::pair<size_t,
			std::vector<std::pair<size_t, int>>>;
		settle(a, starts);
		while (true) {
			const size_t n = a.v.size();
			const auto least = least_priorities(a);
			const auto level = levels(a, components_of(a,
				std::vector<bool>(n, true)), least);
			std::vector<size_t> group(n);
			size_t groups = 0;
			auto split = [&](auto signature_of) {
				std::map<decltype(signature_of(size_t{})), size_t> ids;
				std::vector<size_t> next(n);
				for (size_t x = 0; x < n; ++x)
					next[x] = ids.try_emplace(signature_of(x), ids.size())
						.first->second;
				const bool finer = ids.size() > groups;
				groups = ids.size(), group = std::move(next);
				return finer;
			};
			split([&](size_t x) { return std::tuple(std::min<size_t>(x, 2),
				a.v[x].system, level[x], a.v[x].bits); });
			while (split([&](size_t x) { tick();
				return signature{ group[x], moves(a, x, group) }; }));
			reduced_arena q;
			q.v.resize(groups);
			std::vector<bool> made(groups, false);
			for (size_t x = 0; x < n; ++x) {
				if (made[group[x]]) continue;
				made[group[x]] = true;
				auto& v = q.v[group[x]];
				v.system = a.v[x].system, v.bits = a.v[x].bits;
				v.priority = v.system ? 0 : level[x];
				for (const auto& [y, label] : moves(a, x, group))
					v.edges.push_back({ label, y });
			}
			for (size_t& x : starts) x = group[x];
			if (!joined_to_components(q, starts)) {
				const auto last = least_priorities(q);
				for (size_t x = 0; x < q.v.size(); ++x)
					q.v[x].priority = q.v[x].system ? 0
						: std::max(last[x], 0);
				return q;
			}
			a = std::move(q);
		}
	}
	// The priority of a vertex that a play passes once counts for nothing: it
	// joins one with the same moves.
	bool joined_to_components(reduced_arena& a, std::vector<size_t>& starts) {
		const size_t n = a.v.size();
		const auto c = components_of(a, std::vector<bool>(n, true));
		std::vector<std::vector<size_t>> members(c.cyclic.size());
		for (size_t x = 0; x < n; ++x) members[c.of[x]].push_back(x);
		std::vector<size_t> as(n);
		for (size_t x = 0; x < n; ++x) as[x] = x;
		std::map<std::tuple<bool, std::vector<std::pair<int, int>>,
			std::vector<std::pair<size_t, int>>>, size_t> ids;
		bool joined = false;
		for (size_t k = 0; k < members.size(); ++k) for (size_t x : members[k])
		{
			const auto [it, fresh] = ids.try_emplace({ a.v[x].system,
				a.v[x].bits, moves(a, x, as) }, x);
			if (!fresh && !c.cyclic[k]) as[x] = it->second, joined = true;
		}
		if (!joined) return false;
		for (auto& v : a.v) for (auto& e : v.edges) e.dst = as[e.dst];
		for (size_t& x : starts) x = as[x];
		return only_reached(a, starts), true;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__FIXPOINT_REDUCTION_H__
