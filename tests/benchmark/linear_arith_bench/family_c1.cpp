// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family C1, sequence windows (selective repeat): a receiver expecting the
// number e gets k packets per step, packet j numbered s_j, and answers
// acc_j. Numbers are mod 2^n. Whether packet j was new, s_j = e + d_j, or an
// old one sent again, s_j + d_j + 1 = e, at a distance d_j < W, the
// environment reveals one step later through the flag f_j:
//   always acc_j[t] <= 1
//   always (d_j[t] < W && ((f_j[t] = 1 && s_j[t-1] = e[t-1] + d_j[t])
//          || (f_j[t] = 0 && s_j[t-1] + d_j[t] + 1 = e[t-1])))
//          -> acc_j[t-1] = f_j[t]
// f_j and d_j are inputs of the step after acc_j, so the ladder quantifies
// them after it. e is an input, or with `state` the receiver's own output,
// starting at the sender's first number:
//   e[0] = 0
//   always e[t] = e[t-1] + acc_1[t-1] + ... + acc_k[t-1]
// A distance s - e is ambiguous when it lies both in [0, W - 1] and in
// [2^n - W, 2^n - 1]; such a distance exists iff W > 2^(n-1).
//   R  T iff W <= 2^(n-1): e is known when the numbers come, an input of
//      the same step or the receiver's own from its start and its answers,
//      so the environment sends a number at an ambiguous distance.
//   S  the scenario makes every packet ambiguous, through a second distance
//      g_j only S reads: f_j[t] = 1, d_j[t] < W, g_j[t] < W,
//      s_j[t-1] = e[t-1] + d_j[t] and s_j[t-1] + g_j[t] + 1 = e[t-1]:
//      T iff W > 2^(n-1).
//   V  K accepts iff s_j[t] - e[t] < W, which an old packet's
//      2^n - d_j - 1 >= 2^n - W misses iff W <= 2^(n-1): T iff
//      W <= 2^(n-1). K' accepts iff s_j[t] - e[t] <= W, so also the old
//      packet at distance 2^n - W - 1, which is below W once
//      W >= 2^(n-1): T iff W < 2^(n-1).
// The width decides, so it is a knob: W is 2^(n-1) - 1, 2^(n-1) and
// 2^(n-1) + 1 at every width n.
//
// Parametric: W free, over every value of bv[n], as W bounds no sum; the
// closed form compares it with 2^(n-1).
//
// The reference model plays every pair (e, s) over plain integers, the
// rule checked over every flag and distance: R by backward induction, S by
// search, V by simulating the controller on every number sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

enum class controller { below, upto };   // K and K'

struct point {
	reading rd;
	controller c;          // V only
	bool state;
	unsigned k;
	unsigned long long W;  // unused when open
	unsigned T;
	std::string knobs;
	unsigned least;        // the width
	bool own = true;
	bool open = false;     // W is the parameter
};

std::vector<point> points(const grid& g) {
	const auto widths = g.values("width", { 2, 3, 4 }, { 2, 3, 4, 5, 6 });
	const auto ks = g.values("k", { 1, 2 }, { 1, 2 });
	const auto states = g.values("state", { 0, 1 }, { 0, 1 });
	const auto steps = g.values("steps", { 1, 2 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count_if(widths, [](unsigned n) {
		return n < 2 || n > 64; }))
		throw std::invalid_argument("family C1 needs 2 <= n <= 64");
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family C1 needs k >= 1");
	if (std::ranges::count_if(states, [](unsigned s) { return s > 1; }))
		throw std::invalid_argument("family C1's state is 0 or 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family C1 needs T >= 1");

	std::vector<point> out;
	for (unsigned n : widths) for (unsigned k : ks) for (unsigned s : states)
		for (unsigned T : steps)
	{
		if (g.parametric) {
			const std::string knobs = "n=" + std::to_string(n) + ";k="
				+ std::to_string(k) + ";state=" + std::to_string(s);
			auto add = [&](reading rd, controller c) {
				if (!g.wants(rd)) return;
				out.push_back({ rd, c, s == 1, k, 0, T, rd != reading::V
					? knobs : knobs + (c == controller::below ? ";ctl=K"
						: ";ctl=K'"), n, true, true });
			};
			add(reading::R, controller::below);
			add(reading::S, controller::below);
			add(reading::V, controller::below);
			add(reading::V, controller::upto);
			continue;
		}
		const unsigned long long half = 1ull << (n - 1);
		for (unsigned long long W : { half - 1, half, half + 1 }) {
			auto add = [&](reading rd, controller c) {
				if (!g.wants(rd)) return;
				std::string knobs = "n=" + std::to_string(n) + ";k="
					+ std::to_string(k) + ";state=" + std::to_string(s)
					+ ";W=" + std::to_string(W);
				if (rd == reading::V) knobs += c == controller::below
					? ";ctl=K" : ";ctl=K'";
				out.push_back({ rd, c, s == 1, k, W, T, knobs, n });
			};
			add(reading::R, controller::below);
			add(reading::S, controller::below);
			add(reading::V, controller::below);
			add(reading::V, controller::upto);
		}
	}
	return out;
}

char closed_form(const point& p) {
	const unsigned long long half = 1ull << (p.least - 1);
	bool holds = false;
	switch (p.rd) {
	case reading::R: holds = p.W <= half; break;
	case reading::S: holds = p.W > half; break;
	case reading::V:
		holds = p.c == controller::below ? p.W <= half : p.W < half;
		break;
	}
	return holds ? 'T' : 'F';
}

// The closed form over W, the parameter of bv[n].
open_answer expected_open(const point& p, unsigned n) {
	const unsigned long long half = 1ull << (n - 1);
	const param_term W = parameter_term("W", n);
	param_cond holds = W <= half;
	if (p.rd == reading::S) holds = half < W;
	if (p.rd == reading::V && p.c == controller::upto) holds = W < half;
	return { low_bits(n), std::move(holds), {} };
}

// The rule and the scenario of one packet over every flag and distance, per
// pair (e, s). A flag other than 0 and 1 meets neither case of the rule.
class tables {
public:
	explicit tables(const point& p) : N(1u << p.least),
		ok(2 * N * N), feasible(2 * N * N)
	{
		for (unsigned e = 0; e < N; ++e) for (unsigned s = 0; s < N; ++s) {
			// Some distance below W makes s new, or old.
			bool fresh = false, stale = false;
			for (unsigned d = 0; d < N; ++d) {
				fresh |= d < p.W && s == (e + d) % N;
				stale |= d < p.W && (s + d + 1) % N == e;
			}
			for (unsigned a = 0; a < 2; ++a) {
				ok[at(e, s, a)] = (!fresh || a == 1) && (!stale || a == 0);
				feasible[at(e, s, a)] = fresh && stale && a == 1;
			}
		}
	}
	const unsigned N;
	/// Answer a to s against e keeps the rule whatever the next step
	/// reveals.
	bool keeps(unsigned e, unsigned s, unsigned a) const {
		return ok[at(e, s, a)];
	}
	/// s is new at one distance below W and old at another, and the answer
	/// a keeps the rule when the scenario reveals it new.
	bool ambiguous(unsigned e, unsigned s, unsigned a) const {
		return feasible[at(e, s, a)];
	}
private:
	size_t at(unsigned e, unsigned s, unsigned a) const {
		return (static_cast<size_t>(e) * N + s) * 2 + a;
	}
	std::vector<char> ok, feasible;
};

// Whether the answers, packet j's at bit j of `answers`, keep every rule
// against e; adds them to `sum`.
bool all_keep(const tables& tb, unsigned e, const std::vector<unsigned>& s,
	unsigned answers, unsigned& sum)
{
	sum = 0;
	for (size_t j = 0; j < s.size(); ++j) {
		const unsigned a = (answers >> j) & 1;
		if (!tb.keeps(e, s[j], a)) return false;
		sum += a;
	}
	return true;
}

bool reference_r(const point& p) {
	const tables tb(p);
	const unsigned N = tb.N;
	const mixed_radix numbers(std::vector<unsigned>(p.k, N));
	// wins[e]: at step t with e[t] = e the answers can keep every rule up to
	// T, whatever the numbers; nothing reads the answers of step T. The
	// stateless receiver's next e is an input: every e must win.
	std::vector<char> wins(N, 1), before(N);
	bool every_wins = true;
	auto some_answer = [&](unsigned e, const std::vector<unsigned>& s) {
		unsigned sum;
		for (unsigned a = 0; a < 1u << p.k; ++a)
			if (all_keep(tb, e, s, a, sum)
				&& (p.state ? wins[(e + sum) % N] != 0 : every_wins))
				return true;
		return false;
	};
	for (unsigned t = p.T; t-- > 0;) {
		for (unsigned e = 0; e < N; ++e) {
			bool every = true;
			for (size_t i = 0; i < numbers.count() && every; ++i)
				every = some_answer(e, numbers.at(i));
			before[e] = every;
		}
		std::swap(wins, before);
		every_wins = std::ranges::all_of(wins, [](char w) { return w != 0; });
	}
	return p.state ? wins[0] != 0 : every_wins;
}

// The e of step 0: the receiver's 0, or any input.
std::vector<char> first_numbers(const point& p, unsigned N) {
	std::vector<char> e(N, p.state ? 0 : 1);
	e[0] = 1;
	return e;
}

bool reference_s(const point& p) {
	const tables tb(p);
	const unsigned N = tb.N;
	std::vector<char> reached = first_numbers(p, N), next(N);
	// Steps 0..T-1 each answer packets the next step's scenario reveals.
	for (unsigned t = 0; t < p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (unsigned e = 0; e < N; ++e) {
			if (!reached[e]) continue;
			for (unsigned a = 0; a < 1u << p.k; ++a) {
				bool every = true;
				unsigned sum = 0;
				for (unsigned j = 0; j < p.k && every; ++j) {
					const unsigned own = (a >> j) & 1;
					bool some = false;
					for (unsigned s = 0; s < N && !some; ++s)
						some = tb.ambiguous(e, s, own);
					every = some;
					sum += own;
				}
				if (!every) continue;
				any = true;
				if (p.state) next[(e + sum) % N] = 1;
				else std::ranges::fill(next, 1);
			}
		}
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const point& p) {
	const tables tb(p);
	const unsigned N = tb.N;
	const mixed_radix numbers(std::vector<unsigned>(p.k, N));
	auto accepts = [&](unsigned e, unsigned s) {
		const unsigned long long distance = (s + N - e) % N;
		return p.c == controller::below ? distance < p.W : distance <= p.W;
	};
	std::vector<char> reached = first_numbers(p, N), next(N);
	for (unsigned t = 0; t < p.T; ++t) {
		std::ranges::fill(next, p.state ? 0 : 1);
		for (unsigned e = 0; e < N; ++e) {
			if (!reached[e]) continue;
			for (size_t i = 0; i < numbers.count(); ++i) {
				const std::vector<unsigned> s = numbers.at(i);
				unsigned a = 0, sum;
				for (unsigned j = 0; j < p.k; ++j)
					if (accepts(e, s[j])) a |= 1u << j;
				if (!all_keep(tb, e, s, a, sum)) return false;
				if (p.state) next[(e + sum) % N] = 1;
			}
		}
		std::swap(reached, next);
	}
	return true;
}

char reference(const point& p) {
	const bool holds = p.rd == reading::R ? reference_r(p)
		: p.rd == reading::S ? reference_s(p) : reference_v(p);
	return holds ? 'T' : 'F';
}

program build(const point& p, unsigned n) {
	const unsigned k = p.k;
	program prog(n);
	const stream_id e = p.state ? prog.output("e") : prog.input("e");
	std::vector<stream_id> s, acc, f, d, gap;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		s.push_back(prog.input("s" + id));
		acc.push_back(prog.output("acc" + id));
		f.push_back(prog.input("f" + id));
		d.push_back(prog.input("d" + id));
		gap.push_back(prog.input("g" + id));
	}
	const stream_id window = p.open ? prog.free_parameter("W") : 0;
	auto W = [=](instance_writer& w) {
		return p.open ? w.at(window, 0) : w.constant(p.W); };
	// Packet j of step t - 1 is new at the distance `dist`, or old at it.
	auto ahead = [=](instance_writer& w, unsigned j, stream_id dist) {
		return "(" + w.at(s[j - 1], 1) + " = " + w.at(e, 1) + " + "
			+ w.at(dist, 0) + ")";
	};
	auto behind = [=](instance_writer& w, unsigned j, stream_id dist) {
		return "(" + w.at(s[j - 1], 1) + " + " + w.at(dist, 0) + " + "
			+ w.constant(1) + " = " + w.at(e, 1) + ")";
	};
	auto within = [=](instance_writer& w, stream_id dist) {
		return "(" + w.at(dist, 0) + " < " + W(w) + ")";
	};
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(acc[j - 1], 0) + " <= " + w.constant(1) + ")";
		});
	});
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			const std::string flag = w.at(f[j - 1], 0);
			return "((" + within(w, d[j - 1]) + " && (((" + flag + " = "
				+ w.constant(1) + ") && " + ahead(w, j, d[j - 1]) + ") || (("
				+ flag + " = " + w.constant(0) + ") && "
				+ behind(w, j, d[j - 1]) + "))) -> (" + w.at(acc[j - 1], 1)
				+ " = " + flag + "))";
		});
	});
	if (p.state) for (part_of where : { part_of::spec, part_of::controller }) {
		prog.at_step(0, [=](instance_writer& w) {
			return w.at(e, 0) + " = " + w.constant(0); }, where);
		prog.always(1, [=](instance_writer& w) {
			return w.at(e, 0) + " = " + w.at(e, 1) + " + "
				+ join(k, " + ", [&](unsigned j) {
					return w.at(acc[j - 1], 1); });
		}, where);
	}
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(f[j - 1], 0) + " = " + w.constant(1) + ") && "
				+ within(w, d[j - 1]) + " && " + ahead(w, j, d[j - 1])
				+ " && " + within(w, gap[j - 1]) + " && "
				+ behind(w, j, gap[j - 1]);
		});
	}, part_of::scenario);
	const bool below = p.c == controller::below;
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			const std::string distance = "(" + w.at(s[j - 1], 0) + " - "
				+ w.at(e, 0) + ")";
			const std::string answer = w.at(acc[j - 1], 0);
			return "(" + distance + (below ? " < " : " <= ") + W(w)
				+ " -> " + answer + " = " + w.constant(1) + ") && ("
				+ distance + (below ? " >= " : " > ") + W(w) + " -> "
				+ answer + " = " + w.constant(0) + ")";
		});
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_c1(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "C1", "W", points(g), expected_open, build);
	return at_widths(g, "C1", points(g), closed_form, build);
}

std::vector<validation> validate_c1(const grid& g) {
	if (g.parametric) return validate_open(g, "W", points(g), expected_open,
		[](point p, unsigned long long W) {
			p.W = W;
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
