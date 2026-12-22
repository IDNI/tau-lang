// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The formula the direct fixpoint route reduces, over infinite traces and with
// the start of each clause written out where the reduction would read it
// otherwise.
//
// A clause starts at its deepest lookback L. The reduction asks it there and
// reads no earlier step, which is all of the clause unless it has a past
// operator: that one sees the steps before L too. Such a clause is asked at
// the first step, its outermost temporal operators skip the steps before L,
// and a literal that reads k steps back is made true before step k where it is
// asked for and false where it is a witness.
//
// A finite trace is an infinite one with an output `alive` that holds at its
// steps and never again. The temporal operators read the steps where it
// holds, and a comparison is false where it reads a later one (a starred read:
// true). One that reads d steps ahead is known d steps later, so its clause is
// read D steps late, D the furthest it reads ahead. D steps after the end
// every until is false and every weak until true, so that nothing is asked
// of the steps from there on.
//
// The formulas are nodes of the caller, whose class F gives them a meaning:
//   using node                       ordered, copied freely
//   reading_op op(node)              and node operand(node, int)
//   node neg(node), conj(node, node), disj(node, node)
//   node temporal(reading_op, node, node)   the second one for binary ones
//   int  start(node)                 the lookback a clause starts at
//   int  back(node)                  the deepest lookback, -1 when the node
//                                    reads no step but fixed ones
//   int  ahead(node)                 the furthest step ahead the literal reads
//   reading_reach reach(node)        what of that has to be in the trace
//   node later(node, int d)          the literal read d steps later: x[t] is
//                                    x[t-d] and [t > n] is [t > n+d], each
//                                    read plain
//   bool constant(node)              one value for the whole trace: fixed
//                                    steps alone, or no step at all
//   node before(int k), at(int k)    the steps before k, and step k alone
//   node alive(int d), alive_at(int k)   alive d steps back, and at step k

#ifndef __IDNI__TAU__FIXPOINT_READING_H__
#define __IDNI__TAU__FIXPOINT_READING_H__

#include <algorithm>
#include <map>
#include <optional>
#include <tuple>
#include <vector>

namespace idni::tau_lang {

enum class reading_op { literal, neg, conj, disj, imply, equiv, choice,
	always, sometimes, until, weak_until, release, since, trigger };

/// The furthest steps a literal reads ahead, 0 for none: of its plain and its
/// starred reads, steps ahead and fixed steps.
struct reading_reach { int ahead = 0, ahead_starred = 0, fixed = 0,
	fixed_starred = 0; };

template <typename F>
class fixpoint_reading {
	using node = typename F::node;
	using op = reading_op;
public:
	/// Over finite traces: from the step where `over` holds on nothing more is
	/// asked, and `runs` holds while no step follows the end
	/// (fixpoint_reduction::clause_until).
	struct clause {
		node formula;
		int start;
		struct end { node over, runs; };
		std::optional<end> until = {};
	};

	fixpoint_reading(F& f, bool finite) : f_(f), finite_(finite) {}

	/// The clause @p n, which starts at @p from at the earliest, as clauses
	/// that all hold.
	std::vector<clause> clauses(node n, int from = 0) {
		const int start = std::max(f_.start(n), from);
		std::vector<clause> out;
		if (!finite_ && (start == 0 || !has_past(n))) return { { n, start } };
		if (finite_ && start > 0 && f_.op(n) == op::always) {
			// what has one value on the whole trace is asked on every one,
			// the shortest too
			std::optional<node> held, rest;
			split(f_.operand(n, 0), held, rest);
			if (held) out.push_back(read_clause(
				f_.temporal(op::always, *held, *held), 0));
			if (held && !rest) return out;
			if (held) n = f_.temporal(op::always, *rest, *rest);
		}
		out.push_back(read_clause(n, start));
		return out;
	}
	/// The steps of a finite trace: the first one and those up to its end.
	clause trace() {
		const node on = f_.alive(0), off = f_.neg(on);
		return { f_.conj(f_.alive_at(0), f_.temporal(op::until, on,
			f_.temporal(op::always, off, off))), 0 };
	}

private:
	F& f_;
	const bool finite_;
	int late_ = 0;         // the steps the clause is read late
	bool written_ = false; // the start is in the formula
	std::map<std::tuple<node, bool, bool>, node> read_;
	std::map<node, bool> past_;

	// Where a subformula stands: `asked` when it has to hold at every step
	// of the operator around it, not at one of them, under `positive`, an
	// even number of negations.
	struct place {
		bool positive = true, asked = true;
		place neg() const { return { !positive, asked }; }
		place of(bool every) const { return { positive, positive == every }; }
	};

	static bool is_past(op k) { return k == op::since || k == op::trigger; }
	static int operands(op k) {
		return k == op::literal ? 0 : k == op::choice ? 3
			: k == op::neg || k == op::always || k == op::sometimes ? 1 : 2;
	}
	bool has_past(node n) {
		if (auto it = past_.find(n); it != past_.end()) return it->second;
		const op k = f_.op(n);
		bool is = is_past(k);
		for (int i = 0; i < operands(k) && !is; ++i)
			is = has_past(f_.operand(n, i));
		return past_[n] = is;
	}
	int furthest(node n, std::map<node, int>& done) {
		if (auto it = done.find(n); it != done.end()) return it->second;
		const op k = f_.op(n);
		int d = 0;
		if (k == op::literal) d = f_.ahead(n);
		for (int i = 0; i < operands(k); ++i)
			d = std::max(d, furthest(f_.operand(n, i), done));
		return done[n] = d;
	}
	void split(node n, std::optional<node>& held, std::optional<node>& rest) {
		if (f_.op(n) == op::conj) {
			split(f_.operand(n, 0), held, rest);
			return split(f_.operand(n, 1), held, rest);
		}
		auto& to = one_value(n) ? held : rest;
		to = to ? f_.conj(*to, n) : n;
	}
	bool one_value(node n) {
		const op k = f_.op(n);
		if (k == op::literal) return f_.constant(n);
		if (k >= op::always) return false;
		for (int i = 0; i < operands(k); ++i)
			if (!one_value(f_.operand(n, i))) return false;
		return true;
	}

	clause read_clause(node n, int start) {
		std::map<node, int> done;
		late_ = finite_ ? furthest(n, done) : 0;
		written_ = has_past(n) && start + late_ > 0;
		read_.clear();
		node x = read(n, {});
		if (written_) x = from(x, start + late_);
		const int first = written_ ? 0 : start + late_;
		if (!finite_) return { x, first };
		// on a trace that ends before the start nothing is asked of a clause
		// that needs no step
		if (start > 0) x = past_end(n).value_or(true)
			? f_.disj(f_.neg(f_.alive_at(start)), x)
			: f_.conj(f_.alive_at(start), x);
		const node off = f_.neg(f_.alive(0));
		typename clause::end end{ off, f_.disj(off, f_.alive(0)) };
		for (int d = 1; d <= late_; ++d) {
			const node now = f_.alive(d);
			const node runs = f_.disj(now, f_.neg(f_.alive(d - 1)));
			end.over = f_.conj(end.over, f_.neg(now));
			end.runs = f_.conj(end.runs, written_
				? f_.disj(f_.before(d), runs) : runs);
		}
		if (late_ > 0 && written_)
			end.over = f_.conj(f_.neg(f_.before(late_)), end.over);
		return { x, first, end };
	}
	// The value of @p n after the end of the trace.
	std::optional<bool> past_end(node n) {
		using value = std::optional<bool>;
		auto no = [](value a) { return a ? value(!*a) : a; };
		auto both = [](value a, value b) {
			if ((a && !*a) || (b && !*b)) return value(false);
			return a && b ? value(true) : value();
		};
		auto of = [&](int i) { return past_end(f_.operand(n, i)); };
		switch (f_.op(n)) {
		case op::always: case op::weak_until: case op::release: return true;
		case op::sometimes: case op::until: return false;
		case op::neg: return no(of(0));
		case op::conj: return both(of(0), of(1));
		case op::disj: return no(both(no(of(0)), no(of(1))));
		case op::imply: return no(both(of(0), no(of(1))));
		case op::equiv: {
			const value a = of(0), b = of(1);
			return a && b ? value(*a == *b) : value();
		}
		default: return std::nullopt;
		}
	}

	// @p x, true before step @p k where it is asked for and false where it is
	// a witness
	node guarded(node x, int k, bool asked) {
		if (k <= 0) return x;
		const node early = f_.before(k);
		return asked ? f_.disj(early, x) : f_.conj(f_.neg(early), x);
	}
	node literal(node x, int back, const place& at) {
		return written_ ? guarded(x, back, at.positive == at.asked) : x;
	}
	node alive(const place& at) {
		return literal(f_.alive(late_), late_, at);
	}
	node read_literal(node n, const place& at) {
		const reading_reach r = finite_ ? f_.reach(n) : reading_reach{};
		node x = late_ > 0 || finite_ ? f_.later(n, late_) : n;
		auto inside = [&](int ahead, int fixed) {
			std::optional<node> e;
			if (ahead > 0) e = f_.alive(late_ - ahead);
			if (fixed > 0) e = e ? f_.conj(*e, f_.alive_at(fixed))
				: f_.alive_at(fixed);
			return e;
		};
		if (const auto e = inside(r.ahead_starred > r.ahead
			? r.ahead_starred : 0, r.fixed_starred > r.fixed
			? r.fixed_starred : 0)) x = f_.disj(f_.neg(*e), x);
		if (const auto e = inside(r.ahead, r.fixed)) x = f_.conj(*e, x);
		const int back = f_.back(n);
		return back < 0 ? x : literal(x, back + late_, at);
	}
	// an operand of a past operator: it reads the steps of the trace from the
	// first one on, and where it holds a past operator, from its own start on
	node past_operand(node n, const place& at, bool every) {
		const node x = read(n, at.of(every));
		if (!written_) return x;
		return guarded(x, late_ + (has_past(n)
			? std::max(f_.back(n), 0) : 0), every);
	}
	bool reads_back(node n) {
		return written_ && (late_ > 0 || f_.back(n) > 0);
	}
	node read(node n, const place& at) {
		const std::tuple key{ n, at.positive, at.asked };
		if (auto it = read_.find(key); it != read_.end()) return it->second;
		const node x = read_new(n, at);
		return read_.emplace(key, x), x;
	}
	node read_new(node n, const place& at) {
		const op k = f_.op(n);
		if (k == op::literal) return read_literal(n, at);
		const node a = f_.operand(n, 0);
		const node b = operands(k) > 1 ? f_.operand(n, 1) : a;
		auto pair = [&](node x, node y) {
			return f_.disj(f_.conj(x, y), f_.conj(f_.neg(x), f_.neg(y)));
		};
		auto in = [&](node x, bool every) { return read(x, at.of(every)); };
		// the steps an operator reads are those of the trace
		auto goal = [&](node x) {
			const node y = in(x, false);
			return finite_ ? f_.conj(alive(at.of(false)), y) : y;
		};
		auto asked = [&](node x, bool every) {
			const node y = in(x, every);
			return finite_ ? f_.disj(f_.neg(alive(at.of(every).neg())), y) : y;
		};
		switch (k) {
		case op::neg: return f_.neg(read(a, at.neg()));
		case op::conj: return f_.conj(read(a, at), read(b, at));
		case op::disj: return f_.disj(read(a, at), read(b, at));
		case op::imply: return f_.disj(f_.neg(read(a, at.neg())), read(b, at));
		case op::equiv:
			if (!reads_back(a) && !reads_back(b))
				return pair(read(a, at), read(b, at));
			return f_.disj(f_.conj(read(a, at), read(b, at)), f_.conj(
				f_.neg(read(a, at.neg())), f_.neg(read(b, at.neg()))));
		case op::choice: return f_.disj(f_.conj(read(a, at), read(b, at)),
			f_.conj(f_.neg(read(a, at.neg())), read(f_.operand(n, 2), at)));
		case op::always: {
			const node x = asked(a, true);
			return f_.temporal(k, x, x);
		}
		case op::sometimes: {
			const node x = goal(a);
			return f_.temporal(k, x, x);
		}
		case op::until: return f_.temporal(k, in(a, true), goal(b));
		case op::weak_until: return f_.temporal(k, in(a, true), asked(b, false));
		case op::release: return f_.temporal(k, in(a, false), asked(b, true));
		case op::since: return f_.temporal(k, past_operand(a, at, true),
			past_operand(b, at, false));
		default: return f_.temporal(k, past_operand(a, at, false),
			past_operand(b, at, true));
		}
	}
	// The value of @p x at step @p k, as a formula asked at the first step: its
	// outermost temporal operators skip the steps before.
	node from(node x, int k) {
		const op o = f_.op(x);
		if (o == op::literal && f_.constant(x)) return x;
		auto part = [&](int i) { return f_.operand(x, i); };
		auto skip = [&](int i) { return guarded(part(i), k, true); };
		auto wait = [&](int i) { return guarded(part(i), k, false); };
		switch (o) {
		case op::neg: return f_.neg(from(part(0), k));
		case op::conj: return f_.conj(from(part(0), k), from(part(1), k));
		case op::disj: return f_.disj(from(part(0), k), from(part(1), k));
		case op::always: { const node y = skip(0); return f_.temporal(o, y, y); }
		case op::sometimes: {
			const node y = wait(0);
			return f_.temporal(o, y, y);
		}
		case op::until: case op::weak_until:
			return f_.temporal(o, skip(0), wait(1));
		case op::release: return f_.temporal(o, wait(0), skip(1));
		default: {
			const node y = f_.disj(f_.neg(f_.at(k)), x);
			return f_.temporal(op::always, y, y);
		}
		}
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__FIXPOINT_READING_H__
