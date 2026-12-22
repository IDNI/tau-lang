// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reduction of a temporal formula to a parity game, without a synthesis
// tool. A formula asked at its first step is a Boolean expression over three
// kinds of literals, each about one past formula p:
//   event p       p holds at some step,
//   recurrence p  p holds at infinitely many steps,
//   start p       p holds at the first step.
// `always p` is `!event(!p)`, `always sometimes p` is `recurrence p`, and a
// goal that waits, as `p until q`, is an event whose past formula remembers
// the wait: `q && !(before (once !p))`. A past formula reads the letters of
// its step and one flag for each `since` in it.
// The game of the expression walks its residual: an event met, or whose last
// instance has passed, is replaced by its value. The recurrences left in a
// residual are played on the leaves of the Zielonka tree of the residual.
//
// The letters are values of the caller, numbers its class L gives a meaning to:
//   int  neg(int), conj(int, int), disj(int, int)   0 is false, 1 is true
//   int  first_steps(int l)          the steps before l reads alike at each
//   int  last_fixed(int l, int t)    the last fixed step l reads at step t, -1
//                                    for none
//   int  instance(int l, int t, int at)   l of step t as step at >= t reads it
//   int  fixed_step(int l)           the last step a letter over fixed
//                                    steps alone reads
//   int  fixed_instance(int l)       such a letter as that step reads it
//   void tick()                      called in every loop that can be long

#ifndef __IDNI__TAU__FIXPOINT_REDUCTION_H__
#define __IDNI__TAU__FIXPOINT_REDUCTION_H__

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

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
	};
	static constexpr size_t system_wins = 0, environment_wins = 1;
	std::vector<vertex> v;
	size_t init = 0;
};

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
	explicit fixpoint_reduction(L& letters) : l_(letters) {
		false_ = letter(0), true_ = letter(1);
		bottom_ = make_expr({ junction::none, false, about::event, 0, {} });
		top_ = make_expr({ junction::none, true, about::event, 0, {} });
	}

	/// Why the formula was refused, nullptr when it was not.
	const char* refused() const { return refused_; }
	/// Whether it was refused only for a letter that reads a fixed step
	/// beside its own at every step.
	bool refused_for_mixed_letter() const { return mixed_; }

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
		const int n = f.k == op::until ? weak_(q, both) : until_(q, both);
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
		return past_operands(x, y) ? since_(x, y) : false_;
	}
	int trigger(int x, int y) {
		return past_operands(x, y) ? neg(since_(neg(x), neg(y))) : false_;
	}

	// ── clauses ──────────────────────────────────────────────────────────

	/// The formula @p x asked at step @p start, reading nothing before it.
	int clause(int x, int start) {
		const int e = at_start(x);
		first_steps_ = std::max(first_steps_, start);
		starts_.emplace_back(e, start);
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
		if (refused_) return std::nullopt;
		count_first_steps();
		const int e = merged(placed(c));
		if (refused_) return std::nullopt;
		return quotient(build(e));
	}
	size_t steps() const { return static_cast<size_t>(first_steps_); }
	size_t flags() const { return flags_.size(); }

private:
	L& l_;
	const char* refused_ = nullptr;
	bool mixed_ = false;

	int refuse(const char* why, int value) {
		if (!refused_) refused_ = why;
		return value;
	}

	// ── formulas ─────────────────────────────────────────────────────────

	// now and before are a since of a clause and its value one step back,
	// by the number of its flag
	enum class op { letter, fixed, neg, conj, disj, since, prev, now, before,
		until, weak };
	struct formula {
		op k;
		int a, b;
		auto key() const { return std::tie(k, a, b); }
		bool operator<(const formula& o) const { return key() < o.key(); }
	};
	int_vector<formula> f_;
	int_vector<bool> past_;
	std::map<formula, int> formula_ids_;
	std::map<int, int> neg_; // of the untils
	int false_ = 0, true_ = 0;

	bool is_past(int x) const { return past_[x]; }
	int make(const formula& f) {
		auto [it, fresh] = formula_ids_.try_emplace(f, (int) f_.size());
		if (!fresh) return it->second;
		bool past = f.k != op::until && f.k != op::weak;
		if (f.k == op::neg || f.k == op::conj || f.k == op::disj)
			past = past_[f.a] && (f.b < 0 || past_[f.b]);
		f_.push_back(f), past_.push_back(past);
		return it->second;
	}
	void operands(op k, int x, std::set<int>& out) const {
		if (f_[x].k == k) operands(k, f_[x].a, out), operands(k, f_[x].b, out);
		else out.insert(x);
	}
	// flat and sorted, its letters one, no operand another one implies
	int join(op k, int x, int y) {
		const int unit = k == op::conj ? true_ : false_;
		const int zero = k == op::conj ? false_ : true_;
		const op other = k == op::conj ? op::disj : op::conj;
		if (x == zero || y == zero) return zero;
		if (x == unit || x == y) return y;
		if (y == unit) return x;
		std::set<int> all, xs;
		operands(k, x, all), operands(k, y, all);
		int value = k == op::conj ? 1 : 0;
		for (int o : all) {
			if (f_[o].k != op::letter) xs.insert(o);
			else value = k == op::conj ? l_.conj(value, f_[o].a)
				: l_.disj(value, f_[o].a);
		}
		const int l = letter(value);
		if (l == zero) return zero;
		if (l != unit) xs.insert(l);
		for (int o : xs)
			if (f_[o].k == op::neg && xs.contains(f_[o].a)) return zero;
		int out = unit;
		for (int o : xs) {
			std::set<int> parts;
			if (f_[o].k == other) operands(other, o, parts);
			if (std::any_of(parts.begin(), parts.end(),
				[&](int p) { return xs.contains(p); })) continue;
			out = out == unit ? o : make({ k, out, o });
		}
		return out;
	}
	int until_(int p, int q) {
		if (q == true_ || q == false_ || p == false_ || p == q) return q;
		// p until (p until q), sometimes (p until q)
		if (f_[q].k == op::until && (f_[q].a == p || p == true_))
			return until_(p, f_[q].b);
		return make({ op::until, p, q });
	}
	// p until q, or p at every step
	int weak_(int p, int q) {
		if (p == true_ || q == true_) return true_;
		if (p == false_ || p == q) return q;
		// p at every step: `r weak q` says `r || q` there
		if (q == false_ && f_[p].k == op::weak)
			return f_[p].b == false_ ? p
				: weak_(disj(f_[p].a, f_[p].b), false_);
		return make({ op::weak, p, q });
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
	bool past_operands(int x, int y) {
		if (is_past(x) && is_past(y)) return true;
		return refuse("a past operator over a future one", false);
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
	int negated(int e) {
		if (e == top_) return bottom_;
		if (e == bottom_) return top_;
		expr x = e_[e];
		if (x.j == junction::literal)
			return x.holds = !x.holds, make_expr(x);
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(negated(p));
		return joined(x.j == junction::all ? junction::any
			: junction::all, parts);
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
	// event_of(x) is `sometimes x`, recurrence_of(x) `always sometimes x`,
	// at_start(x) x itself, each asked at the first step.

	std::map<int, int> events_, recurrences_;

	// `always sometimes x` and `sometimes always x` have one value for the
	// whole trace, wherever they stand
	bool is_constant(int x) const {
		return (is_always(x) && is_sometimes(f_[x].a))
			|| (is_sometimes(x) && is_always(f_[x].b));
	}
	int constant_in(int x) const {
		if (is_past(x)) return -1;
		if (is_constant(x)) return x;
		const int c = constant_in(f_[x].a);
		return c >= 0 || f_[x].b < 0 ? c : constant_in(f_[x].b);
	}
	int constant_value(int x) {
		return is_always(x) ? recurrence_of(f_[f_[x].a].b)
			: negated(recurrence_of(neg(f_[f_[x].b].a)));
	}
	int replaced(int x, int c, int value) {
		if (x == c) return value;
		const formula f = f_[x];
		if (is_past(x)) return x;
		const int a = replaced(f.a, c, value);
		const int b = replaced(f.b, c, value);
		return f.k == op::until ? until_(a, b) : f.k == op::weak ? weak_(a, b)
			: join(f.k, a, b);
	}
	// value(x) by the two values of a constant in it
	template <typename V>
	int by_constant(int x, V value) {
		const int c = constant_in(x);
		if (c < 0) return refuse("two untils on the left of an until", bottom_);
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
		l_.tick();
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
		std::vector<cube> out;
		for (size_t i = 0; i < cs.size(); ++i) {
			l_.tick();
			bool kept = true;
			for (size_t j = 0; kept && j < cs.size(); ++j)
				kept = i == j || !implies(cs[i], cs[j])
					|| (i < j && implies(cs[j], cs[i]));
			if (kept) out.push_back(cs[i]);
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
		const formula f = f_[x];
		if (!is_past(x) && f.k == op::conj) {
			auto out = clauses_of(f.a);
			for (int c : clauses_of(f.b)) out.push_back(c);
			return out;
		}
		if (!is_past(x) && f.k == op::disj) {
			std::vector<int> out;
			const auto bs = clauses_of(f.b);
			for (int a : clauses_of(f.a)) for (int b : bs)
				out.push_back(disj(a, b));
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
		if (refused_) return bottom_;
		if (auto it = events_.find(x); it != events_.end())
			return it->second;
		std::vector<int> es;
		for (const cube& c : cubes(x)) es.push_back(event_of(c));
		return events_[x] = any(es);
	}
	int event_of(const cube& c) {
		l_.tick();
		if (refused_ || c.past == false_) return bottom_;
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
			if (waits) return refuse("an until under an always under a "
				"sometimes", bottom_);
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
			if (refused_) return bottom_;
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
			return refuse("an until on the left of an until beside another",
				0), until_t{ true_, true_ };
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
					return refuse("two untils on the left of an until",
						false_);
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
		if (refused_) return bottom_;
		if (auto it = recurrences_.find(x); it != recurrences_.end())
			return it->second;
		std::vector<int> es;
		for (const cube& c : cubes(x)) es.push_back(recurrence_of(c));
		return recurrences_[x] = any(es);
	}
	int recurrence_of(const cube& c) {
		l_.tick();
		if (refused_ || c.past == false_) return bottom_;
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
			if (refused_) return bottom_;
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
		if (refused_) return bottom_;
		const formula f = f_[x];
		if (is_past(x)) return past_literal(about::start, x);
		if (f.k == op::conj)
			return all({ at_start(f.a), at_start(f.b) });
		if (f.k == op::disj)
			return any({ at_start(f.a), at_start(f.b) });
		if (is_always(x)) return negated(event_of(neg(f.a)));
		if (f.k == op::weak) return is_past(f.b)
			? negated(at_start(neg(x)))
			: any({ at_start(until_(f.a, f.b)), at_start(always_(f.a)) });
		if (f.a == true_) return event_of(f.b);
		if (is_past(f.a)) return event_of(conj(f.b,
			neg(prev(since_(true_, neg(f.a))))));
		if (is_past(f.b)) {
			// an end, and none of `!q until (!p && !q)`
			const formula g = f_[neg(x)];
			if (g.k == op::weak) return all({ event_of(f.b),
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

	// ── the clauses at their steps ───────────────────────────────────────

	int_vector<std::pair<int, int>> starts_; // expression, first step
	int first_steps_ = 0; // from this step on every step reads alike

	template <typename F>
	void each_node(int x, std::set<int>& seen, F f) const {
		if (!seen.insert(x).second) return;
		f(x);
		const formula n = f_[x];
		if (n.k == op::letter || n.k == op::fixed) return;
		each_node(n.a, seen, f);
		if (n.b >= 0) each_node(n.b, seen, f);
	}
	void count_first_steps() {
		std::set<int> nodes;
		for (const auto& [e, start] : starts_) {
			std::vector<int> ls;
			literals(e, ls);
			for (int l : ls) {
				if (e_[l].k == about::start)
					first_steps_ = std::max(first_steps_, start + 1);
				each_node(e_[l].of, nodes, [&](int x) {
					if (f_[x].k == op::letter) first_steps_ = std::max(
						first_steps_, l_.first_steps(f_[x].a));
					if (f_[x].k == op::fixed) first_steps_ = std::max(
						first_steps_, l_.fixed_step(f_[x].a) + 1);
				});
			}
		}
	}

	// the instances of a literal at the steps 0 .. first_steps_
	int_vector<int_vector<int>> rows_;
	std::map<int_vector<int>, int> row_ids_;
	// the operands of a since of a clause at those steps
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
	int fixed_in(int x) const {
		int found = -1;
		std::set<int> seen;
		each_node(x, seen, [&](int y) {
			if (found < 0 && f_[y].k == op::fixed) found = y; });
		return found;
	}
	int with_fixed(int x, int c, int value) {
		if (x == c) return value;
		const formula f = f_[x];
		if (f.k == op::letter || f.k == op::fixed) return x;
		const int a = with_fixed(f.a, c, value);
		if (f.k == op::neg) return neg(a);
		if (f.k == op::prev) return prev(a);
		const int b = with_fixed(f.b, c, value);
		return f.k == op::since ? since_(a, b) : join(f.k, a, b);
	}
	bool has_flag(int x) const {
		bool found = false;
		std::set<int> seen;
		each_node(x, seen, [&](int y) {
			found = found || f_[y].k == op::since; });
		return found;
	}
	// the last fixed step x reads at step t, outside its flags
	int last_fixed(int x, int t) {
		const formula f = f_[x];
		if (f.k == op::letter) return l_.last_fixed(f.a, t);
		if (f.k == op::since || f.k == op::prev) return -1;
		const int a = last_fixed(f.a, t);
		return f.b < 0 ? a : std::max(a, last_fixed(f.b, t));
	}
	int instance(int x, int t, int at, int start) {
		const formula f = f_[x];
		switch (f.k) {
		case op::letter: return letter(l_.instance(f.a, t, at));
		case op::since: return make({ op::now, flag_of(x, start), -1 });
		case op::prev: return make({ op::before, flag_of(f.a, start), -1 });
		case op::neg: return neg(instance(f.a, t, at, start));
		default: return join(f.k, instance(f.a, t, at, start),
				instance(f.b, t, at, start));
		}
	}
	// the instance of x at step t and the step that reads it
	std::pair<int, int> read_at(int x, int t, int start) {
		const int last = last_fixed(x, t);
		if (last >= 0 && (t >= first_steps_ || (last > t && has_flag(x)))) {
			mixed_ = !refused_ || mixed_;
			return refuse("a statement read at every step compares a fixed "
				"step with it", 0), std::make_pair(false_, t);
		}
		const int at = std::max(t, last);
		return { instance(x, t, at, start), at };
	}
	int flag_of(int x, int start) {
		if (auto it = flag_ids_.find({ x, start }); it != flag_ids_.end())
			return it->second;
		const int id = static_cast<int>(flags_.size());
		flag_ids_[{ x, start }] = id;
		flags_.emplace_back();
		flag s;
		for (int t = 0; t <= first_steps_; ++t) {
			auto operand = [&](int y) {
				if (t < start) return false_;
				const auto [v, at] = read_at(y, t, start);
				if (at != t) mixed_ = !refused_ || mixed_,
					refuse("a past operator reads a later fixed step", 0);
				return v;
			};
			s.a.push_back(operand(f_[x].a));
			s.b.push_back(operand(f_[x].b));
		}
		flags_[id] = std::move(s);
		return id;
	}
	int placed(about k, int p, int start) {
		if (refused_ || p == false_) return bottom_;
		if (p == true_) return top_;
		const formula f = f_[p];
		if (f.k == op::fixed) {
			int_vector<int> row(size_t(first_steps_) + 1, false_);
			row[l_.fixed_step(f.a)] = letter(l_.fixed_instance(f.a));
			return row_literal(about::event, row);
		}
		if (const int c = fixed_in(p); c >= 0) {
			if (f.k == op::disj) return any({ placed(k, f.a, start),
				placed(k, f.b, start) });
			// one value for the whole trace, by cases
			const int v = placed(about::start, c, start);
			return any({
				all({ v, placed(k, with_fixed(p, c, true_), start) }),
				all({ negated(v),
					placed(k, with_fixed(p, c, false_), start) }) });
		}
		int_vector<int> row(size_t(first_steps_) + 1, false_);
		const int from = k == about::recurrence ? first_steps_ : start;
		const int to = k == about::start ? start : first_steps_;
		for (int t = from; t <= to; ++t) {
			l_.tick();
			const auto [v, at] = read_at(p, t, start);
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
	int placed(const clause_expr& c) {
		if (c.k == clause_expr::kind::clause)
			return placed(starts_[c.clause].first, starts_[c.clause].second);
		std::vector<int> parts;
		for (const auto& p : c.of) parts.push_back(placed(p));
		return joined(c.k == clause_expr::kind::all ? junction::all
			: junction::any, parts);
	}
	// events of a disjunction as one event, the same of recurrences, and of
	// their negations in a conjunction
	int merged(int e) {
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

	// ── the game ─────────────────────────────────────────────────────────

	using flags_t = int_vector<bool>;
	// a system vertex: the step (first_steps_ for every later one), the
	// residual, the flags it reads and the leaf of its Zielonka tree
	struct state {
		int step, residual;
		flags_t flags;
		size_t leaf;
		auto key() const { return std::tie(step, residual, flags, leaf); }
		bool operator<(const state& o) const { return key() < o.key(); }
	};

	// the letter x says at step t, the flags given
	int value_at(int x, int t, const flags_t& flags) {
		const formula f = f_[x];
		switch (f.k) {
		case op::letter: return f.a;
		case op::before: return flags[f.a] ? 1 : 0;
		case op::now: {
			const int b = value_at(flags_[f.a].b[t], t, flags);
			return !flags[f.a] ? b
				: l_.disj(b, value_at(flags_[f.a].a[t], t, flags));
		}
		case op::neg: return l_.neg(value_at(f.a, t, flags));
		case op::conj: return l_.conj(value_at(f.a, t, flags),
				value_at(f.b, t, flags));
		default: return l_.disj(value_at(f.a, t, flags),
				value_at(f.b, t, flags));
		}
	}
	void flags_in(int x, std::vector<int>& out) const {
		const formula f = f_[x];
		if (f.k == op::now || f.k == op::before) out.push_back(f.a);
		else if (f.k != op::letter) {
			flags_in(f.a, out);
			if (f.b >= 0) flags_in(f.b, out);
		}
	}
	// the flags residual e can read from step t on
	std::set<int> flags_read(int e, int t, const flags_t& flags) const {
		std::vector<int> todo, ls;
		literals(e, ls);
		for (int l : ls) {
			const auto& row = rows_[e_[l].of];
			for (size_t u = size_t(t); u < row.size(); ++u) flags_in(row[u], todo);
		}
		std::set<int> out;
		while (!todo.empty()) {
			const int i = todo.back();
			todo.pop_back();
			if (!out.insert(i).second) continue;
			const flag& s = flags_[i];
			// a flag that stays reads nothing more
			if (flags[i] && std::all_of(s.a.begin() + t, s.a.end(),
				[&](int x) { return x == true_; })) continue;
			for (size_t u = size_t(t); u < s.a.size(); ++u)
				flags_in(s.a[u], todo), flags_in(s.b[u], todo);
		}
		return out;
	}
	int decided(int e, about k, int row, bool value) {
		const expr x = e_[e];
		if (x.j == junction::none) return e;
		if (x.j == junction::literal) return x.k != k || x.of != row ? e
			: value == x.holds ? top_ : bottom_;
		std::vector<int> parts;
		for (int p : x.parts) parts.push_back(decided(p, k, row, value));
		return joined(x.j, parts);
	}
	// the literals of e of one kind, each row once, in the order they stand
	std::vector<int> rows_of(int e, about k) const {
		std::vector<int> ls, out;
		literals(e, ls);
		for (int l : ls) if (e_[l].k == k) add_new(out, { e_[l].of });
		return out;
	}
	// e where an event without an instance from step t on has not happened
	int residual_from(int e, int t) {
		for (int row : rows_of(e, about::event))
			if (std::all_of(rows_[row].begin() + t, rows_[row].end(),
				[&](int x) { return x == false_; }))
				e = decided(e, about::event, row, false);
		return e;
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
	struct tree_node { colours in; std::vector<tree_node> sub; };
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
	static void absorb(std::vector<condition>& cs) {
		std::vector<condition> out;
		for (size_t i = 0; i < cs.size(); ++i) {
			bool kept = true;
			for (size_t j = 0; kept && j < cs.size(); ++j)
				if (i != j && within(cs[j].first, cs[i].first)
					&& within(cs[j].second, cs[i].second)
					&& (cs[i] != cs[j] || j < i)) kept = false;
			if (kept) out.push_back(cs[i]);
		}
		cs = std::move(out);
	}
	std::vector<condition> conditions(int e, const std::vector<int>& rows) {
		l_.tick();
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
			e = decided(e, about::event, row, false);
		z.rows = rows_of(e, about::recurrence);
		const auto holds = conditions(e, z.rows);
		const auto fails = conditions(negated(e), z.rows);
		colours full;
		for (size_t c = 0; c < z.rows.size(); ++c) full.insert(c);
		// the largest subsets whose value differs, one level below another
		auto grow = [&](auto&& self, const colours& in, bool value)
			-> tree_node
		{
			l_.tick();
			std::vector<colours> below;
			for (const auto& [some, none] : value ? fails : holds)
				if (within(some, in)) add_new(below, { minus(in, none) });
			tree_node n{ in, {} };
			for (const auto& s : below)
				if (std::none_of(below.begin(), below.end(),
					[&](const auto& o) { return o != s && within(s, o); }))
						n.sub.push_back(self(self, s, !value));
			return n;
		};
		const bool value = std::any_of(holds.begin(), holds.end(),
			[](const auto& c) { return c.second.empty(); });
		const tree_node root = grow(grow, full, value);
		auto depth = [](auto&& self, const tree_node& n) -> int {
			int d = 0;
			for (const auto& s : n.sub) d = std::max(d, 1 + self(self, s));
			return d;
		};
		int top = depth(depth, root);
		if ((top % 2 == 1) != value) ++top;
		using path = std::vector<std::pair<size_t, const tree_node*>>;
		std::vector<path> leaves;
		auto walk = [&](auto&& self, path p) -> void {
			const tree_node* n = p.back().second;
			if (n->sub.empty()) { leaves.push_back(p); return; }
			for (size_t i = 0; i < n->sub.size(); ++i) {
				path q = p;
				q.emplace_back(i, &n->sub[i]);
				self(self, q);
			}
		};
		walk(walk, { { 0, &root } });
		auto first_leaf = [&](path p) {
			while (!p.back().second->sub.empty())
				p.emplace_back(0, &p.back().second->sub[0]);
			return static_cast<size_t>(std::find(leaves.begin(),
				leaves.end(), p) - leaves.begin());
		};
		for (size_t i = 0; i < leaves.size(); ++i) {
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
					path q(p.begin(), p.begin() + (std::ptrdiff_t) k + 1);
					q.emplace_back(next, &n.sub[next]);
					m.leaf = first_leaf(q);
				}
				row.push_back(std::move(m));
			}
		}
		return trees_.emplace(residual, std::move(z)).first->second;
	}

	reduced_arena build(int e) {
		reduced_arena a;
		a.v = { { false, 1, { { 1, reduced_arena::system_wins } } },
			{ false, 0, { { 1, reduced_arena::environment_wins } } } };
		std::map<state, size_t> system_of;
		std::map<std::pair<state, int>, size_t> environment_of;
		std::vector<state> todo;
		auto vertex = [&](const state& s, int priority) {
			auto [it, fresh] = environment_of.try_emplace({ s, priority },
				a.v.size());
			if (!fresh) return it->second;
			const size_t id = it->second;
			a.v.push_back({ false, priority, {} });
			auto [to, unseen] = system_of.try_emplace(s, a.v.size());
			if (unseen) a.v.push_back({ true, 0, {} }), todo.push_back(s);
			a.v[id].edges.push_back({ 1, to->second });
			return id;
		};
		const flags_t no_flag(flags_.size(), false);
		a.init = vertex({ 0, residual_from(e, 0), no_flag, 0 }, 0);
		while (!todo.empty()) {
			const state s = todo.back();
			todo.pop_back();
			const size_t id = system_of.at(s);
			const int next = std::min(s.step + 1, first_steps_);
			std::vector<reduced_arena::edge> edges;
			int lost = 0; // the letters that end the play for the system
			auto edge = [&](int label, const state& to, int priority) {
				if (label == 0) return;
				const size_t dst = vertex(to, priority);
				for (auto& o : edges) if (o.dst == dst) {
					o.label = l_.disj(o.label, label);
					return;
				}
				edges.push_back({ label, dst });
			};
			// the leaf moves only where nothing else of the state can
			// change again
			auto moved = [&](int label, int now, flags_t flags) {
				const auto kept = flags_read(now, next, flags);
				for (size_t i = 0; i < flags.size(); ++i)
					if (!kept.contains((int) i)) flags[i] = false;
				if ((s.step) < first_steps_ || now != s.residual)
					return edge(label, { next, now, flags, 0 }, 0);
				const zielonka& z = tree_of(now);
				std::vector<int> met;
				for (int row : z.rows) met.push_back(value_at(
					rows_[row].back(), s.step, s.flags));
				for (const auto& m : z.moves[s.leaf]) {
					int l = label;
					for (size_t c : m.none) l = l_.conj(l, l_.neg(met[c]));
					if (!m.lowest) {
						int some = 0;
						for (size_t c : m.some) some = l_.disj(some, met[c]);
						l = l_.conj(l, some);
					}
					edge(l, { next, now, flags, m.leaf }, m.priority);
				}
			};
			// the flags of the next step, one by one
			auto with_flags = [&](auto&& self, int label, int now,
				const std::vector<int>& read, size_t i, flags_t& flags)
				-> void
			{
				l_.tick();
				if (label == 0) return;
				if (i == read.size()) return moved(label, now, flags);
				const int f = read[i];
				int v = value_at(flags_[f].b[s.step], s.step, s.flags);
				if (s.flags[f]) v = l_.disj(v, value_at(
					flags_[f].a[s.step], s.step, s.flags));
				flags[f] = true;
				self(self, l_.conj(label, v), now, read, i + 1, flags);
				flags[f] = false;
				self(self, l_.conj(label, l_.neg(v)), now, read, i + 1,
					flags);
			};
			// the events of the step, one by one
			auto with_events = [&](auto&& self, int label, int now,
				std::set<int> asked) -> void
			{
				if (label == 0) return;
				if (now == bottom_) {
					lost = l_.disj(lost, label);
					return;
				}
				for (int row : rows_of(now, about::event)) {
					if (!asked.insert(row).second) continue;
					const int x = value_at(rows_[row][s.step], s.step,
						s.flags);
					self(self, l_.conj(label, x), decided(now,
						about::event, row, true), asked);
					return self(self, l_.conj(label, l_.neg(x)), now, asked);
				}
				now = residual_from(now, next);
				if (now == bottom_) {
					lost = l_.disj(lost, label);
					return;
				}
				flags_t flags = no_flag;
				if (now == top_)
					return edge(label, { next, now, flags, 0 }, 1);
				const auto read = flags_read(now, next, no_flag);
				with_flags(with_flags, label, now,
					{ read.begin(), read.end() }, 0, flags);
			};
			with_events(with_events, 1, s.residual, {});
			if (lost != 0)
				edges.push_back({ lost, reduced_arena::environment_wins });
			a.v[id].edges = std::move(edges);
		}
		return a;
	}

	// The components of the arena in the order a search closes them; `cyclic`
	// where a play can stay.
	struct components {
		std::vector<size_t> of;
		std::vector<bool> cyclic;
	};
	static components components_of(const reduced_arena& a) {
		const size_t n = a.v.size(), none = n;
		components c{ std::vector<size_t>(n, none), {} };
		std::vector<size_t> index(n, none), low(n), open;
		std::vector<std::pair<size_t, size_t>> path; // vertex, next edge
		size_t seen = 0;
		for (size_t root = 0; root < n; ++root) {
			if (index[root] != none) continue;
			path.emplace_back(root, 0);
			while (!path.empty()) {
				const size_t x = path.back().first;
				if (path.back().second == 0 && index[x] == none)
					index[x] = low[x] = seen++, open.push_back(x);
				if (path.back().second < a.v[x].edges.size()) {
					const size_t y = a.v[x].edges[path.back().second++].dst;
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

	// The game with one vertex for all that play alike: the same player and
	// priority, and the same labels to vertices that play alike. A priority
	// met once at most by a play counts for nothing and is 0.
	reduced_arena quotient(reduced_arena a) {
		const auto c = components_of(a);
		for (size_t x = 2; x < a.v.size(); ++x)
			if (!c.cyclic[c.of[x]]) a.v[x].priority = 0;
		using signature = std::tuple<size_t, std::vector<std::pair<size_t, int>>>;
		std::vector<size_t> group(a.v.size());
		size_t groups = 0;
		auto split = [&](auto signature_of) {
			std::map<decltype(signature_of(size_t{})), size_t> ids;
			std::vector<size_t> next(a.v.size());
			for (size_t x = 0; x < a.v.size(); ++x)
				next[x] = ids.try_emplace(signature_of(x), ids.size())
					.first->second;
			const bool finer = ids.size() > groups;
			groups = ids.size(), group = std::move(next);
			return finer;
		};
		auto moves = [&](size_t x) {
			std::map<size_t, std::vector<int>> to;
			for (const auto& e : a.v[x].edges)
				to[group[e.dst]].push_back(e.label);
			std::vector<std::pair<size_t, int>> out;
			for (auto& [g, labels] : to) {
				std::sort(labels.begin(), labels.end());
				int label = 0;
				for (int l : labels) label = l_.disj(label, l);
				out.emplace_back(g, label);
			}
			return out;
		};
		split([&](size_t x) { return std::tuple(std::min<size_t>(x, 2),
			a.v[x].system, a.v[x].priority); });
		while (split([&](size_t x) { l_.tick();
			return signature{ group[x], moves(x) }; }));
		reduced_arena q;
		q.v.resize(groups);
		std::vector<bool> made(groups, false);
		for (size_t x = 0; x < a.v.size(); ++x) {
			if (made[group[x]]) continue;
			made[group[x]] = true;
			auto& v = q.v[group[x]];
			v.system = a.v[x].system, v.priority = a.v[x].priority;
			for (const auto& [g, label] : moves(x))
				v.edges.push_back({ label, g });
		}
		q.init = group[a.init];
		return q;
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__FIXPOINT_REDUCTION_H__
