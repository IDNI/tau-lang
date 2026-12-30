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
//   int  changes(int l, std::set<int>& at, bool fixed)
//                                    marks named steps and their successors,
//                                    returns the first step of the steady tail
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
//   void grow_at_most(size_t n)      lets the table grow by n nodes: past that it
//                                    is full, and the letters returned are not used
//   bool full()
//   void grow_freely()               no longer, and it is not full

#ifndef __IDNI__TAU__FIXPOINT_REDUCTION_H__
#define __IDNI__TAU__FIXPOINT_REDUCTION_H__

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "partition_refinement.h"
#include "scoped_value.h"

namespace idni::tau_lang {

// A request for a program collects the choices of its reduction. The
// verdicts asked while making the game have no program of their own.
struct reduction_choices {
	size_t rules = 0, tracked = 0;
	const char* arena = nullptr;
	size_t required = 0, compared = 0; // reduction steps before the arena
	inline static thread_local reduction_choices* current = nullptr;
};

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
		for (int value : { false_, true_ }) statement(f_[letter(value)]);
	}

	/// The first work for a verdict, and for a program: the game of a stronger
	/// formula gives one that does more than was asked, so few should need it.
	static constexpr size_t verdict_work = size_t{1} << 13,
		program_work = size_t{1} << 19;
	/// A game of at most so many vertices is played before any other question.
	static constexpr size_t small_game = 64, no_limit = SIZE_MAX;

	/// Why there is no game, nullptr when there is one: a letter that is read
	/// at every step, or at each of a stretch, reads a fixed step beside its
	/// own, or more than most_waiting steps ask something of one fixed step.
	const char* refused() const { return refused_; }
	/// How many steps of a statement without an operator over time may wait for one
	/// fixed step. What they ask is one label at that step, which can double with each
	/// of them. A caller that has another way to say it sets a small number.
	size_t most_waiting = no_limit;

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
		if (f.k == op::conj || f.k == op::disj) {
			const int a = neg(f.a), b = neg(f.b);
			return f.k == op::conj ? disj(a, b) : conj(a, b);
		}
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
	/// make the game of the expression, beside(rest) is called once, with
	/// @p follow only after the first round of the other games, so that a
	/// program comes from there as long as one of them is quick.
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
		auto* const choices = follow ? reduction_choices::current : nullptr;
		const scoped_value recording(reduction_choices::current, choices);
		if (choices) *choices = {};
		std::vector<int> written;
		written.reserve(starts_.size());
		for (const auto& s : starts_) written.push_back(s.x);
		// making a game costs far less a step than playing one, and
		// without @p near its own game is the only other answer
		auto own = [&](size_t work) {
			auto a = game_within(c, near_by ? work : 64 * work);
			if (a && choices) choices->arena = "ltl_game_own";
			return a;
		};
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
			if (wins && choices) choices->arena = "ltl_game_bits";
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
			return nearby(c, written, won, work, other, std::move(large));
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
		size_t work = first_work_;
		// the other games of a round take at most a few times its work
		auto round = [&] {
			a = instead(work, std::move(a));
			through = a.has_value();
			if (through || other_ended_) return;
			a = own(work *= 4);
			through = refused_ || (a && a->v.size() <= small);
		};
		auto rest = [&](const std::function<bool()>& ended) {
			ended_ = ended, other_ended_ = false;
			while (!through && !other_ended_) round();
			ended_ = nullptr;
			return through;
		};
		if (follow) round();
		if (!through && beside(rest)) return std::nullopt;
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
	/// Those of them that follow what the formula still asks, where no rule applies.
	size_t following_flags() const {
		return size_t(std::count_if(flag_ids_.begin(), flag_ids_.end(),
			[&](const auto& f) { return own_flags_.contains(f.first.first); }));
	}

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
	// A description may be abandoned in the middle of a product of guards.
	// Unwind to its own trial before a partial product can enter a memo.
	struct trial_ended {};
	size_t stop_ = no_limit, extra_ = 0;
	bool comparing_ = false;
	void charge() {
		if (work_ == stop_) throw trial_ended{};
		++work_;
	}
	void tick() {
		charge(), l_.tick();
		if (ended_ && !other_ended_ && ++asked_ % 64 == 0)
			other_ended_ = ended_();
	}
	// So many nodes in the table count as a step: with five `since` and a value of the
	// step before, few steps write labels that fill the memory, and with the flags in
	// bits (game_with_bits) there is one label.
	static constexpr size_t nodes_a_step = 8;
	size_t worked() const { return work_ + (l_.size() - size_) / nodes_a_step; }
	bool spent() const {
		return other_ended_ || worked() > most_work_ || l_.full(); }
	// Without a limit on the nodes, one connective of two labels could take more than
	// all the work.
	void bound_labels() {
		if (most_work_ == no_limit) return;
		const size_t left = most_work_ - std::min(worked(), most_work_);
		l_.grow_at_most(nodes_a_step * std::min(left, no_limit / nodes_a_step));
	}

	int refuse(const char* why, int value) {
		if (!refused_) refused_ = why;
		return value;
	}

	// ── formulas ─────────────────────────────────────────────────────────

	// since_ahead and trigger_ahead read the future until followed();
	// now and before are a since of a clause and its value one step back,
	// by the number of its flag
	enum class op : uint8_t { letter, fixed, neg, conj, disj, since, prev, now, before,
		until, weak, since_ahead, trigger_ahead, event, recurrence, start };
	struct formula {
		op k;
		bool past, fixed, flag;
		int a, b;
		formula(op kind, int x, int y) : k(kind), past(k < op::until),
			fixed(k == op::fixed), flag(k == op::since || k == op::prev),
			a(x), b(y) {}
		auto key() const { return std::tie(k, a, b); }
		auto operator<=>(const formula& o) const { return key() <=> o.key(); }
		bool operator==(const formula& o) const { return key() == o.key(); }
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
	std::unordered_map<formula, int, formula_hash> formula_ids_;
	std::map<int, int> neg_; // of the untils
	static constexpr int false_ = 0, true_ = 1;

	bool is_past(int x) const { return f_[x].past; }
	int make(formula f) {
		charge();
		auto [it, fresh] = formula_ids_.try_emplace(f, (int) f_.size());
		if (!fresh) return it->second;
		// A past formula reads a flag through a since or a previous step.
		if (f.k == op::neg || f.k == op::conj || f.k == op::disj) {
			const auto& a = f_[f.a];
			const auto& b = f.b < 0 ? a : f_[f.b];
			f.past = a.past && b.past;
			f.fixed = a.fixed && b.fixed;
			f.flag = a.flag || b.flag;
		}
		f_.push_back(f);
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
		const int unit = k == op::conj, zero = !unit;
		if (x == zero || y == zero) return zero;
		if (x == unit || x == y) return y;
		if (y == unit) return x;
		std::set<int> xs, ys;
		operands(k, x, xs), operands(k, y, ys);
		if (xs.size() < ys.size()) std::swap(xs, ys);
		ys.insert(xs.begin(), xs.end());
		return join(k, ys, xs);
	}
	// The same of the operands @p all. Those that were operands of one formula,
	// @p apart, imply none of each other, and only the rest is asked about.
	int join(op k, const std::set<int>& all, const std::set<int>& apart = {}) {
		const int unit = k == op::conj, zero = !unit;
		const op other = k == op::conj ? op::disj : op::conj;
		std::set<int> xs;
		int value = unit;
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
		std::vector<int> future, fresh;
		for (int o : xs) if (!is_past(o)) {
			future.push_back(o);
			if (!apart.contains(o)) fresh.push_back(o);
		}
		for (int o : each) {
			std::set<int> parts;
			if (f_[o].k == other) operands(other, o, parts);
			const auto& beside = apart.contains(o) ? fresh : future;
			if (std::any_of(parts.begin(), parts.end(),
				[&](int p) { return xs.contains(p); })
				|| (!is_past(o) && std::any_of(beside.begin(), beside.end(),
					[&](int p) { return p != o && xs.contains(p)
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
	// the operands of x that are such, joined, and the others
	std::pair<int, int> parted(op k, int x, auto such) {
		std::set<int> all, in, out;
		operands(k, x, all);
		for (int o : all) (such(o) ? in : out).insert(o);
		if (in.empty()) return { k == op::conj ? true_ : false_, x };
		return { join(k, in, in), join(k, out, out) };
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
		const auto [once, goal] = parted(op::disj, q,
			[this](int g) { return is_sometimes(g); });
		const auto [ever, hold] = parted(op::conj, p,
			[this](int h) { return is_always(h); });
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

	// Statements use the same formulas, numbered separately so a row never
	// counts as work on a past formula. Keep all operands of a connective
	// together: deciding one event should not build every prefix again.
	struct flat : formula {
		std::vector<int> parts;
		auto operator<=>(const flat&) const = default;
	};
	int_vector<flat> e_;
	std::map<flat, int> statements_;
	int statement(formula f, std::vector<int> parts = {}) {
		auto [it, fresh] = statements_.try_emplace(flat{ f, std::move(parts) },
			(int) e_.size());
		if (fresh) e_.push_back(it->first);
		return it->second;
	}
	// a is the past formula (once placed, the row), b its required truth
	int literal(op k, int of) { return statement({ k, of, true }); }
	int past_literal(op k, int p) {
		return p == false_ || p == true_ ? p : literal(k, p);
	}
	std::map<int, int> negated_;
	int negated(int e) {
		const formula x = e_[e];
		if (x.k == op::letter) return !e;
		if (x.k >= op::event) return statement({ x.k, x.a, !x.b });
		if (auto it = negated_.find(e); it != negated_.end()) return it->second;
		return negated_[e] = join_each(x.k == op::conj ? op::disj : op::conj,
			e_[e].parts, [&](int p) { return negated(p); });
	}
	int join(op k, const std::vector<int>& xs) {
		const int unit = k == op::conj, zero = !unit;
		std::set<int> out;
		for (int x : xs) {
			if (x == zero) return zero;
			if (x == unit) continue;
			if (e_[x].k == k) out.insert(e_[x].parts.begin(), e_[x].parts.end());
			else out.insert(x);
		}
		for (int x : out) if (e_[x].k >= op::event && e_[x].b
			&& out.contains(negated(x))) return zero;
		if (out.empty()) return unit;
		if (out.size() == 1) return *out.begin();
		return statement({ k, -1, -1 }, { out.begin(), out.end() });
	}
	int join_each(op k, std::vector<int> parts, auto change) {
		for (int& p : parts) p = change(p);
		return join(k, parts);
	}
	int all(const std::vector<int>& xs) { return join(op::conj, xs); }
	int any(const std::vector<int>& xs) { return join(op::disj, xs); }
	void literals(int e, std::vector<int>& out) const {
		std::set<int> seen;
		auto visit = [&](auto&& self, int x) -> void {
			if (x != e && !seen.insert(x).second) return;
			if (e_[x].k >= op::event) out.push_back(x);
			for (int p : e_[x].parts) self(self, p);
		};
		visit(visit, e);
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
		std::map<int, size_t> too_long, too_many_waits;
	};
	template <typename F>
	int once(found& of, int x, F describe, bool tracking = false) {
		charge();
		if (stopped()) return false_;
		if (auto it = of.known.find(x); it != of.known.end())
			return it->second;
		// A completed description answers both callers. Failure to
		// follow the whole within a flag bound says nothing about a rule.
		auto& failed = tracking ? of.too_many_waits : of.too_long;
		const bool alone = rules_only_ && !tracking;
		if (alone ? of.no_rule.contains(x)
			: failed.contains(x) && failed.at(x) >= most_)
				return no_rule(false_);
		const int e = describe();
		if (!no_rule_) return of.known[x] = e;
		if (spent()) return false_;
		if (alone) of.no_rule.insert(x);
		else failed[x] = most_;
		return false_;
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
		return join(k, after, before);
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
	// Split on one truth for the whole trace. A fixed comparison can
	// stand inside the past, a future constant cannot.
	int by_value(int x, int c, auto value) {
		if (c < 0) return no_rule(false_);
		const bool fixed = is_past(c);
		const int v = fixed ? past_literal(op::start, c) : constant_value(c);
		if (stopped()) return false_;
		// The opposite statement has the opposite value in the same case.
		const int other = fixed ? -1 : neg(c);
		auto with = [&](int b) {
			return value(fixed ? with_fixed(x, c, b) : rebuilt(x, [&](int y) {
				return y == c ? b : y == other ? 1 - b : is_past(y) ? y : -1;
			}));
		};
		if (v == true_ || v == false_) return with(v);
		const int yes = with(true_);
		if (stopped()) return false_;
		const int no = with(false_);
		return yes == no ? yes : any({ all({ v, yes }), all({ negated(v), no }) });
	}
	int by_constant(int x, auto value) {
		return by_value(x, constant_in(x), value);
	}

	// a way in which a formula holds: a past formula, bodies of always, and untils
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
	// Last to first, so that of equivalent alternatives the first stays.
	template <typename T>
	void absorb(std::vector<T>& xs, auto redundant) {
		for (size_t i = xs.size(); i-- > 0;) {
			tick();
			for (size_t j = 0; j < xs.size(); ++j)
				if (charge(), i != j && redundant(xs[i], xs[j])) {
					xs.erase(xs.begin() + static_cast<std::ptrdiff_t>(i));
					break;
				}
		}
	}
	// whether x is a connective with an operator over the future below it
	bool is_joined(int x) const {
		return !is_past(x) && (f_[x].k == op::conj || f_[x].k == op::disj);
	}
	// the last of the operators that x joins by connectives which `is` picks, else -1
	int operator_of(int x, auto is) const {
		std::set<int> seen;
		auto in = [&](auto&& self, int y) -> int {
			if (is_past(y) || !seen.insert(y).second) return -1;
			if (!is_joined(y)) return is(y) ? y : -1;
			const int b = self(self, f_[y].b);
			return b >= 0 ? b : self(self, f_[y].a);
		};
		return in(in, x);
	}
	// x with @p value in place of the operator @p c
	int decided(int x, int c, int value) {
		return rebuilt(x, [&](int y) {
			return y == c ? value : is_joined(y) ? -1 : y; });
	}
	// What x asks where its operator @p c is needed: x is x without c, or c and this.
	int needing(int x, int c) {
		std::map<int, int> done;
		auto in = [&](auto&& self, int y) -> int {
			if (!is_joined(y)) return y == c ? true_ : false_;
			if (auto it = done.find(y); it != done.end()) return it->second;
			const formula f = f_[y];
			int a = self(self, f.a), b = self(self, f.b);
			if (f.k == op::conj) {
				if (a != false_) a = conj(a, decided(f.b, c, true_));
				if (b != false_) b = conj(b, decided(f.a, c, true_));
			}
			return done[y] = disj(a, b);
		};
		return in(in, x);
	}
	// a weak until that waits for something is an until or an always
	int weak_apart(int x) {
		return disj(until_(f_[x].a, f_[x].b), always_(f_[x].a)); }
	bool is_waiting(int x) const {
		return f_[x].k == op::weak && !is_always(x); }

	// Calls @p met with each way in which x holds at a step: the operators of @p held
	// and what the past says where all of them are needed. The operators of x are decided
	// one after another, so a way is asked as it is met, and none after @p met has returned
	// false. What holds without an operator is not asked with it: of n operators in a
	// disjunction there are n ways, not one for each set of them.
	// @p fewer says what x is with one of @p held left out: a way that implies this is
	// among those met without it.
	bool each_way(int x, cube held, std::vector<int> fewer, const auto& met) {
		auto decide = [&](int c, int value) {
			x = decided(x, c, value);
			for (int& y : fewer) y = decided(y, c, value);
		};
		auto hold = [&](int c) {
			if (f_[c].k == op::until) held.until.emplace_back(f_[c].a, f_[c].b);
			else held.always.push_back(f_[c].a);
		};
		for (;;) {
			tick();
			if (stopped()) return false;
			if (x == false_ || std::ranges::any_of(fewer,
				[&](int y) { return implies(x, y); })) return true;
			if (const int w = operator_of(x, [&](int y) { return is_waiting(y); });
				w >= 0) { decide(w, weak_apart(w)); continue; }
			// an operand of a conjunction holds in every way
			std::set<int> all, open;
			operands(op::conj, x, all);
			for (int o : all) if (is_past(o) || is_joined(o)) open.insert(o);
			else {
				hold(o);
				for (int& y : fewer) y = decided(y, o, true_);
			}
			if (open.size() < all.size()) { x = join(op::conj, open, open); continue; }
			const int c = operator_of(x, [](int) { return true; });
			if (c < 0) break;
			const int less = decided(x, c, false_);
			if (less != false_) {
				auto left = fewer;
				for (int& y : left) y = decided(y, c, false_);
				if (!each_way(less, held, std::move(left), met)) return false;
			}
			x = needing(x, c);
			decide(c, true_);
			if (less != false_) fewer.push_back(less);
			hold(c);
		}
		// what it asks of the past at its step has to agree
		int now = x;
		for (int y : held.always) if (is_past(y)) now = conj(now, y);
		if (now == false_) return true;
		held.past = x;
		return met(held);
	}
	int formula_of(int past, const std::vector<int>& bodies,
		const std::vector<until_t>& untils)
	{
		int x = past;
		for (int b : bodies) x = conj(x, always_(b));
		for (const auto& [p, q] : untils) x = conj(x, until_(p, q));
		return x;
	}
	// The next clause of the conjunction of @p todo, which keeps the others: `(a && b) || c`
	// is `(a || c) && (b || c)`, and what stands beside c is not taken apart before it is
	// asked for. A past formula stays whole.
	int next_clause(std::vector<int>& todo) {
		int x = todo.back();
		todo.pop_back();
		for (;;) {
			tick();
			if (stopped() || is_past(x)) return x;
			std::set<int> parts;
			operands(op::disj, x, parts);
			const auto both = std::ranges::find_if(parts, [this](int o) {
				return is_joined(o); });
			if (both == parts.end()) return x;
			const int a = f_[*both].a, b = f_[*both].b;
			parts.erase(both);
			const int beside = join(op::disj, parts, parts);
			todo.push_back(disj(a, beside));
			x = disj(b, beside);
		}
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

	// An event or a recurrence of a finite disjunction is one of its
	// disjuncts happening once or recurring, respectively.
	template <bool Recurs>
	int describe_ways(int x) {
		found& of = Recurs ? recurrences_ : events_;
		return once(of, x, [&] {
			std::vector<int> es;
			each_way(x, { true_, {}, {} }, {}, [&](const cube& c) {
				// The same event can be a way of several disjunctions
				// and a question of its own.
				const int y = formula_of(c.past, c.always, c.until);
				auto describe = [&] {
					return or_tracked([&] {
						return Recurs ? recurrence_by_rule(c) : event_by_rule(c);
					}, [&] {
						return Recurs ? tracked(op::recurrence, y)
							: tracked(op::start, until_(true_, y));
					});
				};
				es.push_back(y == x ? describe() : once(of, y, describe));
				return !no_rule_ && es.back() != true_;
			});
			return any(es);
		});
	}
	int event_of(int x) { return describe_ways<false>(x); }
	int recurrence_of(int x) { return describe_ways<true>(x); }
	int event_by_rule(const cube& c) {
		tick();
		if (c.past == false_) return false_;
		// invariant: the past formula held from the event on; todo: the
		// clauses held from there on that are not read yet
		int invariant = true_;
		std::vector<int> todo = c.always;
		auto with = [&](int extra) {
			std::vector<int> bodies{ invariant };
			bodies.insert(bodies.end(), todo.begin(), todo.end());
			return event_of(conj(formula_of(c.past, bodies, c.until),
				extra));
		};
		while (!todo.empty()) {
			const int x = next_clause(todo);
			if (stopped()) return false_;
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
				todo.push_back(f_[x].a);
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
			if (waits) return no_rule(false_);
			return with(disj(always_(past), until_(past, always)));
		}
		if (invariant == false_) return false_;
		if (c.until.empty()) {
			if (invariant == true_)
				return past_literal(op::event, c.past);
			// some event has the invariant from it on: from some step
			// on, the last event is served without a break
			return negated(past_literal(op::recurrence, neg(since_(
				invariant, conj(invariant, c.past)))));
		}
		const int held = always_(invariant);
		if (c.until.size() > 1 && std::any_of(c.until.begin(),
			c.until.end(), [&](const auto& u) { return u.first != true_; }))
		{
			auto one = first_two_untils(c.until);
			if (no_rule_) return false_;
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
	// `p until q` as `r until (q || (always y && (s until q)))`, where p is r without
	// `always y` and s with it: once `always y` holds it stays
	std::optional<until_t> split_left(int p, int q) {
		for (int w; (w = operator_of(p, [&](int y) { return is_waiting(y); })) >= 0;)
			p = decided(p, w, weak_apart(w));
		const int g = operator_of(p, [&](int y) {
			return is_always(y) && constant_in(y) < 0; });
		if (g < 0) return std::nullopt;
		return until_t{ decided(p, g, false_),
			disj(q, conj(g, until_(decided(p, g, true_), q))) };
	}
	// p has held from the last step with `from` up to the step before this
	// one, or this step has `from`; the untils of p still open there are
	// asked from here on. No start is taken from before the last step with
	// `stop`.
	int served(int from, int p, int stop) {
		const int go = neg(stop), keep = conj(neg(from), go);
		const int open_start = since_(go, conj(go, from));
		int out = true_;
		std::vector<int> todo{ p };
		while (!todo.empty()) {
			const int c = next_clause(todo);
			if (stopped()) return false_;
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
	int recurrence_by_rule(const cube& c) {
		tick();
		if (c.past == false_) return false_;
		std::vector<int> out;
		for (int b : c.always)
			out.push_back(negated(recurrence_of(neg(b))));
		std::vector<until_t> us;
		for (const auto& u : c.until)
			if (u.first == true_) out.push_back(recurrence_of(u.second));
			else us.push_back(u);
		if (us.empty()) {
			out.push_back(past_literal(op::recurrence, c.past));
			return all(out);
		}
		if (us.size() > 1) {
			const auto one = first_two_untils(us);
			if (no_rule_) return false_;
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
				out.push_back(past_literal(op::recurrence, conj(q,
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
		const formula f = f_[x];
		if (is_past(x)) return past_literal(op::start, x);
		if (f.k == op::conj || f.k == op::disj)
			return join(f.k, std::vector{ at_start(f.a), at_start(f.b) });
		if (is_always(x)) return negated(event_of(neg(f.a)));
		return or_tracked([&] { return at_start_by_rule(x); }, [&] {
			// A fixed step outside takes fewer flags than following both values.
			const int c = fixed_in(x);
			return c < 0 ? tracked(op::start, x) : by_value(x, c,
				[&](int y) { return at_start(y); });
		});
	}
	int at_start_by_rule(int x) {
		const formula f = f_[x];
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
		if (const int c = constant_in(f.a); c >= 0)
			return by_value(x, c, [&](int y) { return at_start(y); });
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

	// What the rules make of a formula, or the formula followed as a whole,
	// whichever reads fewer flags. The rules can write out many cases of what a
	// few flags follow. Where none applies to a part of it, that part is followed.
	// One of the two can be far larger than the other: both are made with few
	// flags at first, then with twice as many, until there is one. Each is left
	// where it takes far more work than the other took.
	template <typename R, typename F>
	int or_tracked(R by_rule, F whole_formula) {
		if (stopped()) return false_;
		if (rules_only_) return by_rule();
		// First give the rules alone a turn. If they need more they
		// get it below, with the option of following individual parts.
		const size_t before = work_ - extra_;
		const auto parts = within([&] {
			const scoped_value alone(rules_only_, true);
			return by_rule();
		}, most_, some_work);
		if (parts) {
			const size_t flags = flags_of(*parts);
			const auto whole = flags ? beside(whole_formula,
				std::min(most_, flags - 1), before) : std::nullopt;
			const bool fewer = whole && flags_of(*whole) < flags;
			if (auto* p = reduction_choices::current)
				++(fewer ? p->tracked : p->rules);
			return fewer ? *whole : *parts;
		}
		if (stopped()) return false_;
		if (most_ != no_limit) return shorter(by_rule, whole_formula, most_);
		for (size_t most = 16;; most = most > no_limit / 2 ? no_limit : most * 2) {
			const int e = shorter(by_rule, whole_formula, most);
			if (spent()) return no_rule(false_);
			if (!std::exchange(no_rule_, false)) return e;
		}
	}
	// What @p make describes, if so many flags for one formula and so much work do.
	template <typename F>
	std::optional<int> within(F make, size_t flags, size_t work = no_limit) {
		const scoped_value bound(most_, flags);
		const scoped_value failed(no_rule_, false);
		const scoped_value end(stop_, work_ + std::min(work, stop_ - work_));
		try {
			const int e = make();
			if (!stopped()) return e;
		} catch (trial_ended&) {
			if (work_ == end.outer) throw;
		}
		return std::nullopt;
	}
	// Only after a success. Count ticks and formula constructions, including
	// those of all subcalls. Work spent comparing descriptions never buys
	// another comparison, either inside this one or in a caller.
	template <typename F>
	std::optional<int> beside(F make, size_t flags, size_t before) {
		if (comparing_) return std::nullopt;
		const scoped_value comparing(comparing_, true);
		const size_t start = work_, required = start - extra_;
		constexpr size_t factor = 8;
		// Nested successes can share required steps. Spend their credit
		// only once across the reduction as well as respecting each bound.
		const size_t left = factor * std::min(required, no_limit / factor) - extra_;
		const size_t cost = std::min(required - before, no_limit / factor);
		const auto other = within(make, flags, std::min(left, factor * cost));
		extra_ += work_ - start;
		return other;
	}
	template <typename R, typename F>
	int shorter(R by_rule, F whole_formula, size_t most) {
		const size_t before = work_ - extra_;
		auto whole = within(whole_formula, most);
		const size_t after = work_ - extra_;
		// The turn of the rules alone doubles with the flags, so that rules that
		// write out many cases do not keep the whole from its next try.
		const auto parts = whole
			? beside(by_rule, std::min(most, flags_of(*whole)), before)
			: within(by_rule, most, most > no_limit / some_work ? no_limit
				: most * (some_work / 16));
		if (!parts && !whole) return no_rule(false_);
		if (parts) {
			const size_t flags = flags_of(*parts);
			if (!whole && flags > most) whole = beside(whole_formula, flags, after);
			if (!whole || flags_of(*whole) > flags) {
				if (auto* p = reduction_choices::current) ++p->rules;
				return *parts;
			}
		}
		if (auto* p = reduction_choices::current) ++p->tracked;
		return *whole;
	}
	static constexpr size_t some_work = size_t{1} << 14;
	bool rules_only_ = false;
	// More flags than this for one formula, and what follows it counts as a
	// rule that does not apply.
	size_t most_ = no_limit;
	size_t flags_of(int e) const {
		std::vector<int> todo;
		literals(e, todo);
		for (int& x : todo) x = e_[x].a;
		return flags_in(std::move(todo));
	}
	size_t flags_in(int x) const { return flags_in(std::vector<int>{ x }); }
	size_t flags_in(std::vector<int> todo) const {
		std::set<int> met;
		size_t flags = 0;
		while (!todo.empty()) {
			const int x = todo.back();
			todo.pop_back();
			if (x < 0 || !f_[x].flag || !met.insert(x).second) continue;
			const formula f = f_[x];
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
	// One flag per open disjunction. Start once, or start a new search
	// after each success. On a finite trace stop at the first end.
	using guarded = std::map<std::set<int>, int>;
	guarded open_waits(int x, bool repeat, int runs = -1) {
		const auto asked = after_step(repeat ? until_(true_, x) : x);
		auto open = disjunctions(asked);
		if (no_rule_) return {};
		int before = repeat ? false_ : prev(true_);
		if (repeat) for (const auto& [d, flag] : open)
			before = disj(before, prev(flag));
		if (runs < 0) follow(open, asked, neg(before), true_);
		else follow(open, asked, conj(runs, neg(before)), runs);
		return open;
	}
	std::map<std::array<int, 3>, int> at_ends_;
	int tracked(op k, int x, int over = -1, int runs = -1) {
		if (over >= 0) {
			if (is_past(x)) return past_literal(k, x);
			const std::array<int, 3> key{ x, over, runs };
			if (auto it = at_ends_.find(key); it != at_ends_.end())
				return it->second;
			const int e = by_cases(k, x, over, runs);
			return stopped() ? false_ : at_ends_[key] = e;
		}
		return once(k == op::start ? at_starts_ : recurrences_,
			x, [&] { return by_cases(k, x, over, runs); }, true);
	}
	int by_cases(op k, int x, int over, int runs) {
		tick();
		if (is_past(x)) return past_literal(k, x);
		auto ask = [&](int y) { return tracked(k, y, over, runs); };
		auto at_end = [&](int value) { return past_literal(op::event,
			conj(conj(over, runs), value)); };
		const op o = f_[x].k;
		if (o == op::disj || (o == op::conj && k == op::start)) {
			std::set<int> parts;
			operands(o, x, parts);
			std::vector<int> es;
			// What is read at the same end is one event.
			int value = o == op::conj;
			for (int y : parts) {
				if (over >= 0 && read_at_end(y))
					value = join(o, value, end_value(y, runs));
				else es.push_back(ask(y));
			}
			if (es.size() < parts.size()) es.push_back(at_end(value));
			return join(o, es);
		}
		if (over < 0)
			if (const int c = constant_in(x); c >= 0) return by_value(x, c, ask);
		if (const int c = fixed_in(x); c >= 0) return by_value(x, c, ask);
		if (over >= 0) return at_end(end_value(x, runs));
		const bool repeat = k == op::recurrence;
		if (repeat) {
			if (const int w = find(x, op::weak); w >= 0) {
				const formula f = f_[w];
				return any({ ask(replaced(x, w, until_(f.a, f.b))),
					all({ negated(ask(neg(f.a))), ask(replaced(x, w, true_)) }) });
			}
		} else {
			if (find(x, op::until) < 0) return negated(ask(neg(x)));
			if (const int w = weak_over_until(x); w >= 0) {
				const formula f = f_[w];
				int u = -1;
				each_of(f.a, [&](int y) {
					if (f_[y].k == op::until && (u < 0 || y < u)) u = y; });
				if (u < 0) return ask(replaced(x, w,
					disj(until_(f.a, f.b), always_(f.a))));
				// the goal of u recurs, or u is false from some step on
				return any({ all({ recurrence_of(f_[u].b), ask(replaced(x, u,
						weak_(f_[u].a, f_[u].b))) }),
					ask(replaced(x, w, until_(f.a, disj(f.b,
						always_(replaced(f.a, u, false_)))))) });
			}
		}
		const auto open = open_waits(x, repeat);
		if (no_rule_) return false_;
		if (repeat || find(x, op::weak) < 0) {
			int met = true_;
			for (const auto& [d, flag] : open) met = conj(met, neg(flag));
			return past_literal(repeat ? k : op::event, met);
		}
		return weak_only(open);
	}
	// Largest weak until over an until, then smallest until on its left.
	// An operand has a smaller number. Another choice can repeat a case.
	int weak_over_until(int x) const {
		int w = -1;
		each_of(x, [&](int y) {
			if (y > w && f_[y].k == op::weak && find(y, op::until) >= 0) w = y; });
		return w;
	}
	int weak_only(const guarded& open) {
		// from some step on the weak untils alone hold: `run` while those
		// asked at one step do, else those of the next step are tried
		guarded tried;
		for (const auto& [d, flag] : open) {
			std::set<int> weak;
			for (int y : d) if (f_[y].k == op::weak) weak.insert(y);
			add(tried, weak, flag);
		}
		auto held = disjunctions(tried);
		if (no_rule_) return false_;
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
		return negated(past_literal(op::recurrence, neg(run)));
	}
	// whether the value of x is that of its untils alone
	bool read_at_end(int x) const {
		const formula f = f_[x];
		if (is_past(x)) return false;
		return f.k == op::conj || f.k == op::disj
			? read_at_end(f.a) && read_at_end(f.b) : fixed_in(x) < 0;
	}
	// At the end an open disjunction holds iff it has a weak until.
	// Follow x or its negation, whichever takes fewer flags.
	int end_value(int x, int runs) {
		if (f_[x].k == op::conj || f_[x].k == op::disj)
			return join_each(f_[x].k, x,
				[&](int y) { return end_value(y, runs); });
		auto value = [&](int y) {
			const auto open = open_waits(y, false, runs);
			if (no_rule_) return false_;
			int broken = false_;
			for (const auto& [d, flag] : open)
				if (std::none_of(d.begin(), d.end(), [&](int z) {
					return f_[z].k == op::weak; }))
						broken = disj(broken, flag);
			return y == x ? neg(broken) : broken;
		};
		for (size_t most = 16;; most = most > no_limit / 2 ? no_limit : most * 2) {
			const size_t before = work_ - extra_;
			const auto one = within([&] { return value(x); }, most);
			auto opposite = [&] { return value(neg(x)); };
			const auto other = one ? beside(opposite, std::min(most, flags_in(*one)),
				before) : within(opposite, most);
			if (spent()) return no_rule(false_);
			if (one && (!other || flags_in(*one) <= flags_in(*other)))
				return *one;
			if (other) return *other;
		}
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
		const auto both = guards_.conj(n.lo, n.hi);
		const int yes = both == n.hi ? hi : conj(x, hi);
		const int no = both == n.lo ? lo : conj(neg(x), lo);
		const int g = disj(yes, no);
		return diagrams_.emplace(g, d), guard_of_[d] = g;
	}

	// a conjunction of disjunctions asked from the next step on, each where
	// a past formula holds at this one
	std::map<int, guarded> after_step_;
	void add(guarded& to, const std::set<int>& d, int where) {
		if (where == false_) return;
		auto [it, fresh] = to.try_emplace(d, where);
		if (!fresh) {
			const auto old = diagram(it->second), now = diagram(where);
			it->second = guard(guards_.disj(old, now));
		}
	}
	// disjunctions as sets of bits, one for each disjunct in them
	using bits = std::vector<uint64_t>;
	struct numbering {
		std::vector<int> each; // sorted
		explicit numbering(std::initializer_list<const guarded*> xs) {
			for (const guarded* x : xs) for (const auto& [d, _] : *x)
				each.insert(each.end(), d.begin(), d.end());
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
	// One row per disjunct. For absorption, what implies it. Within a
	// disjunction, what it implies, keeping weak untils for the end.
	template <bool InDisjunction = false>
	std::vector<bits> implying(const numbering& n) {
		std::vector<bits> rows(n.each.size(), n.none());
		for (size_t i = 0; i < n.each.size(); ++i) {
			charge();
			for (size_t j = 0; j < n.each.size(); ++j) {
				const int x = n.each[i], y = n.each[j];
				if constexpr (InDisjunction) {
					if (i != j && (f_[x].k == op::until || f_[y].k == op::weak)
						&& implies(x, y)) set(rows[i], j);
				} else if (implies(y, x)) set(rows[i], j);
			}
		}
		return rows;
	}
	static void include(bits& a, const bits& b) {
		for (size_t w = 0; w < a.size(); ++w) a[w] |= b[w];
	}
	// the disjuncts that imply one of d
	static bits implying(const std::set<int>& d, const numbering& n,
		const std::vector<bits>& below)
	{
		bits all = n.none();
		for (int y : d) include(all, below[n.at(y)]);
		return all;
	}
	guarded either(const guarded& a, const guarded& b) {
		const numbering n{ &a, &b };
		const auto spares = implying<true>(n);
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
				include(both, e);
				for (size_t i = n.each.size(); i-- > 0;)
					if (has(both, i))
						for (size_t w = 0; w < both.size(); ++w)
							if (both[w] & spares[i][w]) {
								both[i / 64] &= ~bit(i);
								break;
							}
				data_bdd::id& all = guards[std::move(both)];
				all = guards_.disj(all, where);
			}
		}
		guarded out;
		for (const auto& [both, g] : guards) {
			std::set<int> d;
			for (size_t i = 0; i < n.each.size(); ++i)
				if (has(both, i)) d.insert(n.each[i]);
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
		absorb(kept, [&](const entry& e, const entry& o) {
			return within(o.in, e.below) && guards_.conj(e.guard, o.guard) == e.guard;
		});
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
		if (f.k == op::conj) a = both(std::move(a), b);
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
		const auto& a = after_step(rest);
		return after_steps_[d] = either(a, after_step(*d.rbegin()));
	}
	// what x asks at this step, of this step on
	guarded at_step(int x) {
		if (is_past(x)) return after_step(x);
		const formula f = f_[x];
		if (f.k != op::conj && f.k != op::disj) return { { { x }, true_ } };
		auto a = at_step(f.a), b = at_step(f.b);
		return f.k == op::conj ? both(std::move(a), b) : either(a, b);
	}
	guarded both(guarded a, const guarded& b) {
		for (const auto& [d, g] : b) add(a, d, g);
		return absorbed(a);
	}
	// whether x holds at every later step once it holds, or at every earlier one
	bool stays(int x, bool earlier = false) const {
		const formula f = f_[x];
		auto both = [&] { return stays(f.a, earlier) && stays(f.b, earlier); };
		switch (f.k) {
		case op::letter: return x == true_ || x == false_;
		case op::fixed: return true;
		case op::neg: return f_[f.a].fixed;
		case op::conj:
		case op::disj: return both();
		case op::until: return earlier ? f.a == true_ || stays(f.b, true)
			: f.a == true_ && stays(f.b);
		case op::weak: return (!earlier && f.b == false_) || both();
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
	// x as the first step of its clause asks it. Nothing was before that step, so
	// a since or a trigger that stands under no other operator over time says there
	// what its right side says. Followed at every step, one over many goals would
	// take a flag for each set of them.
	std::map<int, int> at_first_;
	int at_first(int x) {
		const formula f = f_[x];
		const bool joins = f.k == op::conj || f.k == op::disj;
		if (!joins && f.k != op::neg && f.k != op::since
			&& f.k != op::since_ahead && f.k != op::trigger_ahead) return x;
		if (auto it = at_first_.find(x); it != at_first_.end()) return it->second;
		const int out = joins ? join_each(f.k, x, [&](int o) { return at_first(o); })
			: f.k == op::neg ? neg(at_first(f.a)) : at_first(f.b);
		return at_first_[x] = out;
	}
	int since_followed(int p, int q) {
		if (is_past(p) && is_past(q)) return since_(p, q);
		if (stays(q)) return q;
		// Parts that hold at every earlier step too, as `F x`, are asked in
		// a since of their own each: the earliest of these begins where all
		// of them hold. Together they would take a flag for each subset.
		std::set<int> parts, early, out;
		operands(op::conj, q, parts);
		for (int x : parts) if (stays(x, true)) early.insert(x);
		if (early.size() < 2) return since_ahead(p, q);
		for (int x : early) parts.erase(x);
		const int rest = join(op::conj, parts);
		for (int x : early) out.insert(since_followed(p, conj(rest, x)));
		return join(op::conj, out);
	}
	// `p since q` where these read the future: q, or p and the same one step
	// before. What that step asked is a conjunction of disjunctions from
	// this one on, each asked where its flag says so.
	int since_ahead(int p, int q) {
		if (const int c = std::max(fixed_in(p), fixed_in(q)); c >= 0) {
			auto with = [&](int value) { return since_followed(
				with_fixed(p, c, value), with_fixed(q, c, value)); };
			const int yes = conj(c, with(true_));
			const int no = with(false_);
			return disj(yes, conj(neg(c), no));
		}
		guarded flags;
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
			auto now = at_step(q);
			asked = either(now, both(at_step(p), before));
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
	guarded disjunctions(const guarded& asked) {
		guarded out;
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
	void follow(const guarded& flags, const guarded& asked,
		int from, int keep, int run = -1)
	{
		guarded stays, comes;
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
		const numbering n{ &flags };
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
		for (size_t m = 0; m < by.size(); ++m) {
			charge();
			for (bits& es : by) if (has(es, m)) include(es, by[m]);
		}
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
	// Up to the steady tail the steps are counted in stretches, one of a single step or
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
		int steady = 0;
		std::set<int> nodes, at;
		for (int i = 0; i < static_cast<int>(starts_.size()); ++i) {
			const int start = starts_[i].start;
			steady = std::max(steady, start);
			std::vector<int> ls;
			literals(exprs_[i], ls);
			at.insert({ start, start + 1 });
			for (int l : ls) {
				if (e_[l].k == op::start)
					steady = std::max(steady, start + 1);
				each_node(e_[l].a, nodes, [&](int x) {
					const formula f = f_[x];
					if (f.k == op::letter || f.k == op::fixed)
						steady = std::max(steady, l_.changes(f.a, at, f.k == op::fixed));
				});
			}
		}
		at.insert({ 0, steady });
		for (auto it = at.lower_bound(0); *it < steady; ++it) {
			const int next = *std::next(it);
			from_.push_back(*it);
			if (next - *it <= longest_)
				for (int t = *it + 1; t < next; ++t) from_.push_back(t);
		}
		last_ = static_cast<int>(from_.size());
		from_.push_back(steady);
	}

	// the instances of a literal, one for each stretch
	int_vector<int_vector<int>> rows_;
	std::map<int_vector<int>, int> row_ids_;
	// the operands of a since of a clause there
	struct flag { int_vector<int> a, b; };
	int_vector<flag> flags_;
	std::map<std::pair<int, int>, int> flag_ids_; // since, first step

	int row_literal(op k, const int_vector<int>& row) {
		if (k == op::recurrence) {
			if (row.back() == false_ || row.back() == true_) return row.back();
		} else {
			if (std::find(row.begin(), row.end(), true_) != row.end())
				return true_;
			if (std::all_of(row.begin(), row.end(),
				[&](int x) { return x == false_; })) return false_;
		}
		auto [it, fresh] = row_ids_.try_emplace(row, (int) rows_.size());
		if (fresh) rows_.push_back(row);
		return literal(k, it->second);
	}
	// a part of x over fixed steps alone, as large as x has one among the
	// operands of its connectives; -1 for none
	int fixed_in(int x) const {
		std::set<int> seen;
		auto in = [&](auto&& self, int y) -> int {
			const formula f = f_[y];
			if (f.fixed) return f.k == op::neg ? f.a : y;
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
	bool is_read(int x) const {
		const op k = f_[x].k;
		return k == op::letter || k == op::fixed || k == op::now
			|| own_flags_.contains(x);
	}
	int with_fixed(int x, int c, int value) {
		return rebuilt(x, [&](int y) {
			return y == c ? value : is_read(y) ? y : -1; });
	}
	// the last fixed step x reads at step t, outside its flags
	std::map<std::pair<int, int>, int> last_fixed_;
	int last_fixed(int x, int t) {
		const formula f = f_[x];
		if (f.k == op::since || f.k == op::prev || f.k == op::now) return -1;
		if (auto it = last_fixed_.find({ x, t }); it != last_fixed_.end())
			return it->second;
		int last = f.k == op::letter ? l_.last_fixed(f.a, t) : last_fixed(f.a, t);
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
	// the stretch where x of stretch i is read, once its fixed steps are known; it is
	// refused where that has no end
	int read_in(int x, int i) {
		const int t = from_[i], last = last_fixed(x, t);
		if (last >= 0 && (i == last_ || repeats(i) || (last > t && f_[x].flag)))
			return refuse("a statement read at every step compares a fixed "
				"step with it", i);
		return last > t ? number_of(last) : i;
	}
	// the instance of x at the steps of stretch i, and the one that reads it
	std::pair<int, int> read_at(int x, int i, int start) {
		const int at = read_in(x, i);
		return { refused_ ? false_ : instance(x, from_[i], from_[at], start), at };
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
	int_vector<int> fixed_row(int l) {
		int_vector<int> row(from_.size(), false_);
		row[number_of(l_.fixed_step(l))] = letter(l_.fixed_instance(l));
		return row;
	}
	// A formula over fixed steps alone is placed by its connectives, each
	// comparison at its step.
	std::map<int, int> placed_fixed_;
	int placed_fixed(int x) {
		// comparisons of one step, joined, can hold always or never
		if (x == true_ || x == false_) return x;
		if (auto it = placed_fixed_.find(x); it != placed_fixed_.end())
			return it->second;
		tick();
		const formula f = f_[x];
		int e;
		if (f.k == op::fixed) e = row_literal(op::event, fixed_row(f.a));
		else if (f.k == op::neg) e = negated(placed_fixed(f.a));
		else {
			const int a = placed_fixed(f.a), b = placed_fixed(f.b);
			e = join(f.k, std::vector{ a, b });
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
	int placed(op k, int p, int start) {
		if (refused_ || p == false_) return false_;
		if (p == true_) return true_;
		if (f_[p].fixed) return placed_fixed(p);
		const std::array<int, 3> key{ static_cast<int>(k), p, start };
		if (auto it = placed_.find(key); it != placed_.end())
			return it->second;
		tick();
		const int c = fixed_in(p);
		const int e = c < 0 ? placed_moving(k, p, start)
			: placed_beside_fixed(k, p, start, c);
		return placed_[key] = e;
	}
	// What the time constraints alone tell of x at step t: 1, 0, or -1 for nothing.
	std::map<std::pair<int, int>, int> told_;
	int told_by_time(int x, int t) {
		if (x == true_ || x == false_) return x == true_;
		const formula f = f_[x];
		if (f.k != op::letter && f.k != op::neg && f.k != op::conj
			&& f.k != op::disj) return -1;
		if (auto it = told_.find({ x, t }); it != told_.end()) return it->second;
		int v = -1;
		if (f.k == op::letter) {
			std::set<int> at;
			if (l_.changes(f.a, at, false); !at.empty())
				v = l_.instance(f.a, t, t);
			if (v > 1) v = -1;
		} else {
			v = told_by_time(f.a, t);
			if (f.k == op::neg) v = v < 0 ? v : 1 - v;
			else if (const int ends = f.k == op::disj; v != ends)
				if (const int w = told_by_time(f.b, t); w == ends || v < 0
					|| w < 0) v = w == ends ? w : -1;
		}
		return told_[{ x, t }] = v;
	}
	// The comparisons of a fixed step that x, asked from step @p start on, depends on
	// before that step, as `i1[2] = 1` does and `[t >= 2] && i1[2] = 1` does not. What
	// a past operator says depends on its operands at each step, but for the left one
	// of a since at the first.
	std::map<std::pair<int, int>, std::set<int>> early_;
	const std::set<int>& early(int x, int start) {
		const auto [it, fresh] = early_.try_emplace({ x, start });
		std::set<int>& out = it->second;
		if (!fresh) return out;
		int last = 0;
		std::set<std::pair<int, int>> asked{ { x, start } };
		std::set<int> nodes;
		each_node(x, nodes, [&](int y) {
			const formula f = f_[y];
			if (f.k == op::fixed) last = std::max(last, l_.fixed_step(f.a));
			else if (f.k == op::prev) asked.insert({ f.a, start });
			else if (f.k == op::since)
				asked.insert({ f.a, start + 1 }), asked.insert({ f.b, start });
		});
		for (const auto& [y, from] : asked)
			for (int i = number_of(from); i <= last_ && from_[i] < last; ++i) {
				tick();
				std::set<int> seen;
				auto open = [&](auto&& self, int z) -> void {
					if (told_by_time(z, from_[i]) >= 0
						|| !seen.insert(z).second) return;
					const formula f = f_[z];
					if (f.k == op::fixed && l_.fixed_step(f.a) > from_[i])
						out.insert(z);
					if (f.k == op::neg || f.k == op::conj || f.k == op::disj)
						self(self, f.a);
					if (f.k == op::conj || f.k == op::disj) self(self, f.b);
				};
				open(open, y);
			}
		return out;
	}
	// What the comparison @p x of a fixed step said, from that step on: a flag. No
	// formula reads a step before the first one of the game (see `letters`).
	int recalled(int x) {
		const auto [it, fresh] = flag_ids_.try_emplace({ x, 0 },
			static_cast<int>(flags_.size()));
		if (fresh) flags_.push_back(
			{ int_vector<int>(from_.size(), true_), fixed_row(f_[x].a) });
		return make({ op::now, it->second, -1 });
	}
	// The parts over fixed steps have one value for the whole trace: they
	// stand outside where they are operands. Of the others each is recalled by one
	// flag, but for those that an earlier step depends on: they are told by cases.
	int placed_beside_fixed(op k, int p, int start, int c) {
		const auto [o, xs] = opened(p);
		if (o == op::conj || o == op::disj) {
			std::vector<int> es;
			std::set<int> rest;
			for (int x : xs) {
				if (f_[x].fixed) es.push_back(placed_fixed(x));
				else if (o == op::disj && fixed_in(x) >= 0)
					es.push_back(placed(k, x, start));
				else rest.insert(x);
			}
			if (!es.empty()) {
				if (!rest.empty())
					es.push_back(placed(k, join(o, rest), start));
				return join(o, es);
			}
		}
		const std::set<int>& by_cases = early(p, start);
		const int q = rebuilt(p, [&](int y) { return !is_read(y) ? -1
			: f_[y].k == op::fixed && !by_cases.contains(y) ? recalled(y) : y; });
		if (by_cases.empty()) return placed_moving(k, q, start);
		if (q != p) return placed(k, q, start);
		if (o == op::conj || o == op::disj) {
			for (int x : xs) {
				const auto [q, ys] = opened(x);
				if (q != op::disj) continue;
				std::set<int> fixed, moving, others = xs;
				for (int y : ys) (f_[y].fixed ? fixed : moving).insert(y);
				if (fixed.empty()) continue;
				others.erase(x);
				const int v = placed_fixed(join(op::disj, fixed));
				const int beside = join(op::conj, others);
				return any({ all({ v, placed(k, beside, start) }),
					all({ negated(v), placed(k, conj(beside,
						join(op::disj, moving)), start) }) });
			}
		}
		const int v = placed_fixed(c);
		return any({ all({ v, placed(k, with_fixed(p, c, true_), start) }),
			all({ negated(v),
				placed(k, with_fixed(p, c, false_), start) }) });
	}
	int placed_moving(op k, int p, int start) {
		int_vector<int> row(from_.size(), false_);
		const int first = number_of(start);
		const int from = k == op::recurrence ? last_ : first;
		const int to = k == op::start ? first : last_;
		// All the steps that wait for a fixed one are one label there, which can double
		// with each. So before one is written it is known that none is refused.
		std::map<int, size_t> waiting; // the steps, by the one they wait for
		for (int i = from; i <= to && !refused_; ++i) {
			tick();
			if (const int at = read_in(p, i); at != i && f_[p].k == op::letter
				&& ++waiting[at] > most_waiting)
					refuse("many steps wait for one fixed step", 0);
		}
		for (int i = from; i <= to && !refused_; ++i) {
			tick();
			const auto [v, at] = read_at(p, i, start);
			row[at] = disj(row[at], v);
		}
		return row_literal(k == op::recurrence ? k : op::event, row);
	}
	std::map<std::pair<int, int>, int> placed_expressions_;
	int placed(int e, int start) {
		const formula x = e_[e];
		if (x.k == op::letter) return e;
		if (x.k < op::event) {
			const auto key = std::pair{ e, start };
			if (auto it = placed_expressions_.find(key); it != placed_expressions_.end())
				return it->second;
			return placed_expressions_[key] = join_each(x.k, e_[e].parts,
				[&](int p) { return placed(p, start); });
		}
		const int v = placed(x.k, x.a, start);
		return x.b ? v : negated(v);
	}
	// @p c with the clauses of a connective that start and end together as one
	// clause: the end is one step, so what they say of it is one event. So is what
	// clauses over fixed steps alone say of each step. As events of their own the game
	// would remember which of them came, a vertex for each set.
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
			if (y.k == kind::clause && (starts_[y.clause].over >= 0
				|| f_[starts_[y.clause].x].fixed))
			{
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
		return out.of.size() == 1 ? out.of[0] : out;
	}
	void clauses_in(const clause_expr& c, std::set<int>& out) const {
		if (c.k == clause_expr::kind::clause) out.insert(c.clause);
		for (const auto& x : c.of) clauses_in(x, out);
	}
	// A top-level G p supplies p at every step of its clause, including
	// the steps that a since will remember. Keep the premise itself.
	// A delayed rule can settle a recurrence even where the prefix can
	// still meet a single goal. If only the first step is outside the
	// rule, F q (respectively G q) reduces to q when all later q are
	// false (respectively true).
	int under_invariants(int x, int start, const std::set<int>& holds) {
		if (holds.empty() || is_past(x)
			|| (is_always(x) && holds.contains(f_[x].a))) return x;
		std::map<int, int> known;
		each_of(x, [&](int y) {
			const bool forever = is_always(y);
			if (!forever && !is_sometimes(y)) return;
			const bool constant = is_constant(y);
			const int body = forever ? f_[y].a : f_[y].b;
			const int p = !constant ? body : forever ? f_[body].b : f_[body].a;
			if (f_[p].k != op::letter) return;
			// A counterexample to the value supplied by the rule.
			const int opposite = forever != constant ? neg(p) : p;
			for (int h : holds) {
				tick();
				const int bad = conj(h, opposite);
				if (bad == false_) {
					known[y] = forever != constant;
					break;
				}
				std::set<int> changes;
				const int l = f_[bad].a;
				const int tail = l_.changes(l, changes, false);
				if (changes.empty()) continue;
				// With the clocks settled, a moving letter is the same
				// test at each step. A fixed read can coincide with it
				// at just one step, which proves nothing about the next.
				auto impossible = [&](int t) {
					return l_.last_fixed(l, t) < 0 && l_.instance(l, t, t) == 0;
				};
				if (!impossible(std::max(start, tail))) continue;
				if (constant) {
					known[y] = !forever;
					break;
				}
				changes.insert(start);
				if (start < tail) changes.insert(start + 1);
				int last = -1;
				for (int t : changes)
					if (t >= start && t < tail && !impossible(t)) last = t;
				if (last <= start) known[y] = last < 0 ? int(forever) : p;
			}
		});
		if (known.empty()) return x;
		auto change = [&](int y) {
			// A rule used as a premise is still asked in full.
			if (is_always(y) && holds.contains(f_[y].a)) return y;
			return rebuilt(y, [&](int z) {
				if (auto it = known.find(z); it != known.end()) return it->second;
				return is_past(z) ? z : -1;
			});
		};
		return f_[x].k == op::conj ? join_each(op::conj, x, change) : change(x);
	}
	int placed(const clause_expr& c) {
		if (c.k == clause_expr::kind::clause)
			return placed(exprs_[c.clause], starts_[c.clause].start);
		std::vector<int> parts;
		for (const auto& p : c.of) parts.push_back(placed(p));
		return join(c.k == clause_expr::kind::all ? op::conj
			: op::disj, parts);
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
		const op k = e_[e].k;
		if (e_[e].parts.empty()) return e;
		const int j = join_each(k, e_[e].parts, [&](int p) { return merged(p); });
		if (e_[j].k != k) return j;
		const bool holds = k == op::disj;
		std::map<op, int_vector<int>> rows;
		std::vector<int> out;
		for (int p : e_[j].parts) {
			const formula y = e_[p];
			if (y.k < op::event || y.b != holds) {
				out.push_back(p);
				continue;
			}
			auto [it, fresh] = rows.try_emplace(y.k, rows_[y.a]);
			if (!fresh) for (size_t t = 0; t < it->second.size(); ++t)
				it->second[t] = disj(it->second[t], rows_[y.a][t]);
		}
		for (const auto& [kind, row] : rows) {
			const int v = row_literal(kind, row);
			out.push_back(holds ? v : negated(v));
		}
		return join(k, out);
	}

	// An expression that many events decide one after the other has a vertex for
	// each set of those that came, as `ex x always o1 != x` for each set of values
	// that o1 took. With the flags in bits it is one recurrence, of what it says when
	// no event but those so far comes: that stays as it is once the last one has come.
	int events_in_flags(int e) {
		const flat x = e_[e];
		if (x.parts.empty()) return e;
		std::vector<int> events, rest;
		size_t many = 0;
		for (int p : x.parts) {
			std::vector<int> ls;
			literals(p, ls);
			if (std::all_of(ls.begin(), ls.end(), [&](int l) {
				return e_[l].k == op::event; }))
					events.push_back(p), many += ls.size();
			else rest.push_back(events_in_flags(p));
		}
		if (std::cmp_less(many, std::bit_width(small_game)))
			rest.insert(rest.end(), events.begin(), events.end());
		else {
			int_vector<int> row(from_.size(), false_);
			row.back() = so_far(join(x.k, events));
			rest.push_back(row_literal(op::recurrence, row));
		}
		return join(x.k, rest);
	}
	// What an expression over events says when none but those so far comes.
	int so_far(int e) {
		const flat& x = e_[e];
		if (x.k == op::letter) return e;
		if (x.k >= op::event) {
			auto [it, fresh] = came_.try_emplace(x.a, (int) flags_.size());
			if (fresh) flags_.push_back(
				{ int_vector<int>(from_.size(), true_), rows_[x.a] });
			const int came = make({ op::now, it->second, -1 });
			return x.b ? came : neg(came);
		}
		int out = x.k == op::conj ? true_ : false_;
		for (int p : x.parts) out = x.k == op::conj
			? conj(out, so_far(p)) : disj(out, so_far(p));
		return out;
	}
	std::map<int, int> came_; // the flag of an event, by its row

	// ── the game ─────────────────────────────────────────────────────────

	// The game of the clauses as they are; nullopt when it is refused or takes
	// more than the most work.
	std::optional<reduced_arena> made(const clause_expr& written) {
		work_ = extra_ = 0, size_ = l_.size(), no_rule_ = false;
		const size_t clauses = starts_.size();
		auto a = made_of(ends_joined(written));
		starts_.resize(clauses);
		return a;
	}
	std::optional<reduced_arena> made_of(const clause_expr& c) {
		exprs_.assign(starts_.size(), false_);
		std::set<int> used;
		clauses_in(c, used);
		// Only compulsory clauses at the same start can supply a rule.
		// In particular no side of a disjunction can speak for another.
		std::map<int, std::set<int>> holds;
		auto gather = [&](const clause_expr& p) {
			if (p.k != clause_expr::kind::clause) return;
			const auto& s = starts_[p.clause];
			if (s.over >= 0) return;
			std::set<int> parts, bodies;
			operands(op::conj, s.x, parts);
			for (int o : parts) if (is_always(o))
				operands(op::conj, f_[o].a, bodies);
			for (int b : bodies) if (f_[b].k == op::letter)
				holds[s.start].insert(b);
		};
		if (c.k == clause_expr::kind::all) for (const auto& p : c.of) gather(p);
		else gather(c);
		for (int i : used) {
			const auto [over, runs, asked, start] = starts_[i];
			if (refused_) break;
			const int x = at_first(asked);
			const int y = followed(over < 0 ? under_invariants(x, start, holds[start]) : x);
			exprs_[i] = over < 0 ? at_start(y)
				: tracked(op::start, y, over, conj(runs, neg(prev(since_(true_,
					disj(over, neg(runs)))))));
			if (std::exchange(no_rule_, false)) return std::nullopt;
		}
		if (refused_) return std::nullopt;
		// what is numbered by the steps of the game made before
		from_.clear(), flags_.clear(), flag_ids_.clear();
		rows_.clear(), row_ids_.clear(), instances_.clear();
		placed_.clear(), placed_fixed_.clear(), placed_expressions_.clear(), merged_.clear();
		told_.clear(), early_.clear();
		row_reads_.clear(), flag_reads_.clear(), all_read_.clear();
		subjects_.clear(), came_.clear();
		decided_.clear(), renamed_.clear(), trees_.clear();
		count_first_steps();
		int e = merged(placed(c));
		if (refused_) return std::nullopt;
		if (settled_ && !settle(e, *settled_)) return std::nullopt;
		if (in_bits_) e = events_in_flags(e);
		if (auto* p = reduction_choices::current) {
			p->required = work_ - extra_;
			p->compared = extra_;
		}
		bound_labels();
		reduced_arena a = build(e);
		const bool over = spent();
		l_.grow_freely();
		// a bit first met in a full table has no letter
		if (over) return bits_.clear(), std::nullopt;
		std::vector<size_t> starts{ a.init };
		a = quotient(std::move(a), starts);
		a.init = starts[0];
		a = in_layers(std::move(a));
		if (refused_) return std::nullopt;
		return a;
	}

	// Which recurrences, or with `once` which events, are settled in the game made
	// next, see settle.
	struct settling { bool stronger, recur, once; };
	std::optional<settling> settled_;
	// Stronger: every recurrence that helps e recurs, and e holds then. Weaker: one
	// that hurts e does not recur, or e holds when all do. Without `recur` the same
	// with "ends" for "recurs". So the game of n goals `always sometimes a_k -> always
	// sometimes b_k` has n turns instead of a vertex for each order of them. An event
	// that recurs happens, so this is asked of the events too: n goals `sometimes a_k`
	// have n turns then, and not a vertex for each set of those met. False where e has
	// none of that sign alone.
	bool settle(int& e, const settling& to) {
		const op kind = to.once ? op::event : op::recurrence;
		std::set<int> with, against; // the rows, by the sign in e
		std::vector<int> all_of;
		literals(e, all_of);
		for (int l : all_of) if (e_[l].k == kind)
			((e_[l].b != 0) == (to.stronger == to.recur) ? with : against)
				.insert(e_[l].a);
		std::vector<int> each;
		int then = e;
		for (int row : with) {
			// an event of the first steps alone does not recur
			if (against.contains(row) || rows_[row].back() == false_) continue;
			const int l = literal(op::recurrence, row);
			each.push_back(to.recur == to.stronger ? l : negated(l));
			then = replaced(then, { kind, row }, to.recur);
		}
		if (each.empty()) return false;
		each.push_back(then);
		e = to.stronger ? all(each) : any(each);
		return true;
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
	// First change every wait, then settle what recurs, even beside a large
	// game. If neither these nor other settles it and there is no game yet,
	// spend 4 times the work on single changes, nearest and shortest first.
	std::optional<reduced_arena> nearby(const clause_expr& c,
		const std::vector<int>& written, auto& won, size_t work,
		auto& other, std::optional<reduced_arena> large)
	{
		using clauses = std::vector<int>;
		auto use = [&](const clauses& xs) {
			for (size_t i = 0; i < xs.size(); ++i) starts_[i].x = xs[i];
		};
		auto settles = [&](auto& a, bool stronger) {
			const auto wins = a.init > reduced_arena::environment_wins
				? won(a) : a.init == reduced_arena::system_wins;
			if (wins != stronger) return false;
			if (auto* p = reduction_choices::current)
				p->arena = stronger ? "ltl_game_stronger" : "ltl_game_weaker";
			return true;
		};
		auto at_once = [&](bool stronger) -> std::optional<reduced_arena> {
			auto a = game_within(c, work);
			const bool take = !std::exchange(refused_, nullptr) && a
				&& (!large || a->v.size() <= large->v.size() / 2)
				&& settles(*a, stronger);
			return take ? std::move(a) : std::nullopt;
		};
		for (bool stronger : { true, false }) {
			std::map<int, int> done;
			bool changed = false;
			for (auto& s : starts_) {
				const int x = without_waits(s.x, stronger, done);
				if (std::exchange(s.x, x) != x) changed = true;
			}
			if (!changed) continue;
			auto a = at_once(stronger);
			use(written);
			if (a) return a;
		}
		for (bool once : { false, true }) for (bool stronger : { true, false })
			for (bool recur : { true, false })
		{
			// an event that does not recur can still happen
			if (once && !recur) continue;
			settled_ = { stronger, recur, once };
			auto a = at_once(stronger);
			settled_.reset();
			if (a) return a;
		}
		if (auto a = other(work)) {
			if (auto* p = reduction_choices::current)
				p->arena = "ltl_game_worst_inputs";
			return a;
		}
		if (large || other_ended_) return large;
		most_work_ = work / 16;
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
		for (bool stronger : { true, false }) open_from(written, stronger, 0);
		for (size_t done = 0;
			done < 4 * work && !open.empty() && !other_ended_;
			done += worked())
		{
			const candidate at = *open.begin();
			open.erase(open.begin());
			use(at.xs);
			auto a = made(c);
			if (std::exchange(refused_, nullptr)) continue;
			// A stronger version of a lost game is lost too, and dually.
			if (!a) open_from(at.xs, at.stronger, at.cost);
			else if (settles(*a, at.stronger)) { use(written); return a; }
		}
		use(written);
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
	using subject = std::pair<op, int>;
	// Replace a subject by its verdict or by the first row at its vertex.
	std::map<std::tuple<int, subject, int>, int> decided_, renamed_;
	int replaced(int e, const subject& l, auto value) {
		constexpr bool verdict = std::is_same_v<decltype(value), bool>;
		const formula x = e_[e];
		if (x.k == op::letter) return e;
		if (x.k >= op::event) {
			if (subject{ x.k, x.a } != l) return e;
			const int v = verdict ? value : literal(x.k, value);
			return x.b ? v : negated(v);
		}
		auto& memo = verdict ? decided_ : renamed_;
		auto [it, fresh] = memo.try_emplace({ e, l, value }, e);
		if (fresh) it->second = join_each(x.k, e_[e].parts,
			[&](int p) { return replaced(p, l, value); });
		return it->second;
	}
	// the literals of e, each once, its events first
	std::map<int, std::vector<subject>> subjects_;
	const std::vector<subject>& subjects(int e) {
		auto [it, fresh] = subjects_.try_emplace(e);
		if (!fresh) return it->second;
		for (op k : { op::event, op::recurrence })
			for (int row : rows_of(e, k)) it->second.emplace_back(k, row);
		return it->second;
	}
	// the rows of e of one kind, each once, in the order they stand
	std::vector<int> rows_of(int e, op k) const {
		std::vector<int> ls, out;
		literals(e, ls);
		for (int l : ls) if (e_[l].k == k) add_new(out, { e_[l].a });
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
		const flat& x = e_[e];
		if (e == true_) return { {} };
		if (e == false_) return {};
		if (x.k >= op::event) {
			const auto c = static_cast<size_t>(std::find(rows.begin(),
				rows.end(), x.a) - rows.begin());
			return { x.b ? condition{ { c }, {} }
				: condition{ {}, { c } } };
		}
		std::vector<condition> out;
		if (x.k == op::disj) {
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
					if (std::none_of(n.first.begin(), n.first.end(),
						[&](size_t i) { return n.second.contains(i); }))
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
		for (int row : rows_of(e, op::event))
			e = replaced(e, { op::event, row }, false);
		z.rows = rows_of(e, op::recurrence);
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

	// One system vertex per state, one environment vertex per incoming
	// priority. The map owns the states throughout the search.
	template <typename State>
	struct vertices {
		reduced_arena& a;
		std::map<State, size_t> system;
		std::map<std::pair<size_t, int>, size_t> environment;
		std::vector<const std::pair<const State, size_t>*> todo;

		explicit vertices(reduced_arena& arena) : a(arena) {}
		size_t operator()(const State& s, int priority) {
			auto [to, unseen] = system.try_emplace(s, a.v.size());
			if (unseen) a.v.push_back({ true, 0, {} }), todo.push_back(&*to);
			auto [it, fresh] = environment.try_emplace({ to->second, priority },
				a.v.size());
			if (fresh) a.v.push_back({ false, priority, { { 1, to->second } } });
			return it->second;
		}
		const auto& next() {
			const auto* s = todo.back();
			todo.pop_back();
			return *s;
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
			vertices<key> vertex(a);
			starts.push_back(vertex({ 0, {} }, false));
			state s{ 0, no_flag };
			while (!vertex.todo.empty() && !spent()) {
				const auto& [at, id] = vertex.next();
				s.step = at.first;
				// with the flags in bits, {} is the first step and {0} later
				s.first = in_bits_ && at.second.empty();
				if (!in_bits_) for (int i : at.second) s.flags[i] = true;
				read_next_state();
				if (in_bits_) {
					auto& bits = a.v[id].bits;
					for (int f : flags_read(row, repeats(s.step) ? s.step
						: std::min(s.step + 1, last_)))
							bits.emplace_back(f, next_flag(f, s));
				}
				edges_to edges;
				const int v = value_at(rows_[row][s.step], s);
				// the step before one of stretch `next`, where `when` holds
				auto step = [&](int when, int next) {
					auto outcomes = [&](auto onward) {
						const int yes = l_.conj(when, v);
						const int no = l_.conj(when, l_.neg(v));
						if (k == op::event)
							edges.add(l_, yes, reduced_arena::system_wins);
						else onward(yes, true);
						if (k == op::event && std::all_of(rows_[row].begin() + next,
							rows_[row].end(), [](int x) { return x == false_; }))
								edges.add(l_, no, reduced_arena::environment_wins);
						else onward(no, false);
					};
					if (in_bits_) return outcomes([&](int by, bool met) {
						edges.add(l_, by, vertex({ next, { 0 } }, met)); });
					// the flags of the next step, those with one letter at once
					std::map<int, std::vector<int>> flags_by;
					for (int f : flags_read(row, next))
						flags_by[next_flag(f, s)].push_back(f);
					flags_t flags = no_flag;
					auto with_flags = [&](auto&& self, int label, bool met,
						auto it) -> void
					{
						tick();
						if (label == 0 || spent()) return;
						if (it != flags_by.end()) {
							const auto& [w, fs] = *it++;
							for (int f : fs) flags[f] = true;
							self(self, l_.conj(label, w), met, it);
							for (int f : fs) flags[f] = false;
							return self(self, l_.conj(label, l_.neg(w)), met, it);
						}
						std::vector<int> holds;
						for (int f : flags_read(row, next, flags))
							if (flags[f]) holds.push_back(f);
						edges.add(l_, label, vertex({ next, std::move(holds) }, met));
					};
					outcomes([&](int by, bool met) {
						with_flags(with_flags, by, met, flags_by.begin()); });
				};
				if (repeats(s.step)) {
					step(l_.neg(l_.clock()), s.step);
					step(l_.clock(), s.step + 1);
				} else step(1, std::min(s.step + 1, last_));
				if (!in_bits_) for (int i : at.second) s.flags[i] = false;
				a.v[id].edges = edges.all();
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
		const auto& all = subjects(e);
		std::vector<size_t> starts;
		reduced_arena each = alone(all, starts);
		if (spent()) return each;
		const reduced_arena one = quotient(std::move(each), starts);
		struct place {
			int left;
			std::vector<size_t> at; // for each of its literals
			size_t leaf;
			auto operator<=>(const place&) const = default;
		};
		reduced_arena a = sinks();
		vertices<place> vertex(a);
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
			std::map<std::pair<op, size_t>, int> first;
			for (size_t i = 0; i < of.size(); ++i) {
				if (at[i] <= reduced_arena::environment_wins) {
					left = replaced(left, of[i],
						at[i] == reduced_arena::system_wins);
					continue;
				}
				stands[of[i]] = at[i];
				const auto [it, fresh] = first.try_emplace({ of[i].first,
					at[i] }, of[i].second);
				if (!fresh) left = replaced(left, of[i], it->second);
			}
			if (left == true_) return add(label, reduced_arena::system_wins);
			if (left == false_)
				return add(label, reduced_arena::environment_wins);
			place to{ left, {}, 0 };
			for (const subject& l : subjects(left)) to.at.push_back(stands.at(l));
			if (!from || left != from->left) return add(label, vertex(to, 0));
			// the leaf moves only where nothing else can change again
			const zielonka& z = tree_of(left);
			std::vector<int> met_by;
			for (int row : z.rows) {
				const auto i = std::find(of.begin(), of.end(),
					subject{ op::recurrence, row }) - of.begin();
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
		while (!vertex.todo.empty() && !spent()) {
			const auto& [s, id] = vertex.next();
			const auto& of = subjects(s.left);
			std::vector<size_t> at(of.size());
			std::vector<int> met(of.size());
			edges_to edges;
			auto add = [&](int by, size_t dst) { edges.add(l_, by, dst); };
			auto with = [&](auto&& self, int label, int left, size_t i) -> void {
				tick();
				if (label == 0 || spent()) return;
				if (left == true_) return add(label,
					reduced_arena::system_wins);
				if (left == false_) return add(label,
					reduced_arena::environment_wins);
				if (i == of.size())
					return enter(label, s.left, of, at, met, &s, add);
				for (const step_to& m : steps_of(s.at[i])) {
					at[i] = m.dst, met[i] = m.met;
					self(self, l_.conj(label, m.by), m.dst
						> reduced_arena::environment_wins ? left
						: replaced(left, of[i],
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
		bool on_cycle(size_t x) const {
			return of[x] < cyclic.size() && cyclic[of[x]];
		}
		// On the whole arena. Preserve vertex order inside each component.
		void each(auto visit) const {
			std::vector<size_t> start(cyclic.size() + 1), xs(of.size());
			for (size_t k : of) ++start[k];
			for (size_t k = 1; k < start.size(); ++k) start[k] += start[k - 1];
			for (size_t x = of.size(); x-- > 0;) xs[--start[of[x]]] = x;
			for (size_t k = 0; k < cyclic.size(); ++k)
				visit(k, std::span(xs).subspan(start[k], start[k + 1] - start[k]));
		}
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
	static components components_of(const reduced_arena& a) {
		return components_of(a, std::vector<bool>(a.v.size(), true));
	}
	// The least priorities that give every play its winner, over the vertices
	// of the given components; -1 where no play passes twice (Carton and Maceiras,
	// Computing the Rabin index of a parity automaton, 1999).
	static std::vector<int> least_priorities(const reduced_arena& a,
		const components& c)
	{
		const size_t n = a.v.size();
		std::vector<int> top(c.cyclic.size(), -1), below = top;
		std::vector<bool> rest(n, false);
		bool more = false;
		for (size_t x = 0; x < n; ++x) if (c.on_cycle(x))
			top[c.of[x]] = std::max(top[c.of[x]], a.v[x].priority);
		for (size_t x = 0; x < n; ++x) if (c.on_cycle(x)
			&& a.v[x].priority < top[c.of[x]]) rest[x] = more = true;
		auto least = more ? least_priorities(a, components_of(a, rest))
			: std::vector<int>(n, -1);
		for (size_t x = 0; x < n; ++x) if (least[x] >= 0)
			below[c.of[x]] = std::max(below[c.of[x]], least[x]);
		for (size_t x = 0; x < n; ++x)
			if (c.on_cycle(x) && least[x] < 0) {
				const int b = below[c.of[x]], p = top[c.of[x]] % 2;
				least[x] = b < 0 ? p : b + (b % 2 != p);
			}
		return least;
	}
	// Redirect the starts and edges, keeping the reachable vertices in order
	// and both sinks.
	static void only_reached(reduced_arena& a, std::vector<size_t>& starts,
		auto target)
	{
		std::vector<size_t> todo{ 0, 1 }, id(a.v.size(), 0);
		id[0] = id[1] = 1;
		auto redirect = [&](size_t& x) {
			x = target(x);
			if (!id[x]) id[x] = 1, todo.push_back(x);
		};
		for (size_t& x : starts) redirect(x);
		while (!todo.empty()) {
			const size_t x = todo.back();
			todo.pop_back();
			for (auto& e : a.v[x].edges) redirect(e.dst);
		}
		size_t n = 0;
		for (size_t x = 0; x < a.v.size(); ++x) if (id[x])
			id[x] = n, std::swap(a.v[n++], a.v[x]);
		a.v.resize(n);
		for (size_t& x : starts) x = id[x];
		for (auto& v : a.v) for (auto& e : v.edges) e.dst = id[e.dst];
	}

	// Every vertex of a component reaches the same parities, its own
	// and those of the components it leads to, already closed.
	static void settle(reduced_arena& a, std::vector<size_t>& starts) {
		const auto c = components_of(a);
		const auto least = least_priorities(a, c);
		constexpr int even = 1, odd = 2;
		std::vector<int> winners(c.cyclic.size());
		c.each([&](size_t k, auto xs) {
			for (size_t x : xs) {
				if (least[x] >= 0) winners[k] |= least[x] % 2 ? odd : even;
				for (const auto& e : a.v[x].edges) winners[k] |= winners[c.of[e.dst]];
			}
		});
		only_reached(a, starts, [&](size_t x) {
			const int w = winners[c.of[x]];
			return !(w & odd) ? reduced_arena::environment_wins
				: !(w & even) ? reduced_arena::system_wins : x;
		});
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
	static std::vector<int> levels(const reduced_arena& a, const components& c) {
		auto level = least_priorities(a, c);
		c.each([&](size_t k, auto xs) {
			int next = 1, top = 0;
			for (size_t x : xs) {
				top = std::max(top, level[x]);
				for (const auto& e : a.v[x].edges) if (c.of[e.dst] != k)
					next = std::min(next, level[e.dst]);
			}
			const int room = next - top, shift = room - (room & 1);
			for (size_t x : xs)
				level[x] = c.cyclic[k] ? level[x] + shift : next;
		});
		const int lowest = *std::min_element(level.begin(), level.end());
		for (int& p : level) p += -lowest + (lowest & 1);
		return level;
	}

	// The game with one vertex for all that play alike: the same player and
	// priority, and the same labels to vertices that play alike.
	reduced_arena quotient(reduced_arena a, std::vector<size_t>& starts) {
		settle(a, starts);
		while (true) {
			const size_t n = a.v.size();
			const auto level = levels(a, components_of(a));
			std::vector<size_t> group(n);
			const size_t initial = initial_blocks(group, [&](size_t x) {
				return std::tuple(std::min<size_t>(x, 2), a.v[x].system, level[x], a.v[x].bits);
			});
			const size_t groups = refine_by_targets(group, initial, [&](size_t x) {
				tick();
				return moves(a, x, group);
			}, [&](size_t x) {
				return a.v[x].edges | std::views::transform(&reduced_arena::edge::dst); });
			reduced_arena q;
			q.v.reserve(groups);
			for (size_t x = 0; x < n; ++x) {
				if (group[x] < q.v.size()) continue;
				auto& v = q.v.emplace_back();
				v.system = a.v[x].system, v.bits = std::move(a.v[x].bits);
				v.priority = v.system ? 0 : level[x];
				for (const auto& [y, label] : moves(a, x, group))
					v.edges.push_back({ label, y });
			}
			for (size_t& x : starts) x = group[x];
			const auto c = components_of(q);
			if (!joined_to_components(q, starts, c)) {
				const auto last = least_priorities(q, c);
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
	bool joined_to_components(reduced_arena& a, std::vector<size_t>& starts,
		const components& c)
	{
		const size_t n = a.v.size();
		std::vector<size_t> as(n);
		for (size_t x = 0; x < n; ++x) as[x] = x;
		std::map<std::tuple<bool, std::vector<std::pair<int, int>>,
			std::vector<std::pair<size_t, int>>>, size_t> ids;
		bool joined = false;
		c.each([&](size_t k, auto xs) {
			for (size_t x : xs) {
				const auto [it, fresh] = ids.try_emplace({ a.v[x].system,
					a.v[x].bits, moves(a, x, as) }, x);
				if (!fresh && !c.cyclic[k]) as[x] = it->second, joined = true;
			}
		});
		if (joined) only_reached(a, starts, [&](size_t x) { return as[x]; });
		return joined;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__FIXPOINT_REDUCTION_H__
