// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family A3, pursuit: a target and a robot on k coordinates. Positions start
// at B = 2^(n-1), moves are biased by their bound. Coordinate c: input e_c,
// the target's move min(e_c[t], 2E) - E; outputs the robot's move m_c, read
// m_c - P, and the positions z_c (target) and r_c (robot):
//   z_c[0] = B && r_c[0] = B
//   always z_c[t] + E = z_c[t-1] + min(e_c[t], 2E)
//   always r_c[t] + P = r_c[t-1] + m_c[t]
//   always m_c[t] <= 2P && r_c[t] <= z_c[t] + D && z_c[t] <= r_c[t] + D
// The L1 variant (k = 2) bounds |z_1 - r_1| + |z_2 - r_2| by D instead and
// the robot's |m_1 - P| + |m_2 - P| by P, with |a - b| written as
// max(a, b) - min(a, b); m_c <= 2P stays, so that sum cannot wrap. The
// target's second move is clamped into what its first leaves of E.
//   R  T iff P >= E or T (E - P) <= D: the target runs away at E - P a step.
//   S  the target moves +E at every step (L1: on coordinate 1): the same.
//   V  the plant and a controller. K copies the target,
//      m_c[t] = min(e_c[t], 2E) - E + P: T iff P >= E, since a copy beyond P
//      wraps past 2P. K' stands still, m_c[t] = P: T iff T E <= D.
// The width keeps the positions from wrapping: T max(E, P) + D < 2^(n-1).
//
// E = 2 and P is E or E - 1. R and S points: P = E with D = T - 1 (T), and
// P = E - 1 with D = T (T) and D = T - 1 (F). V points: K at P = E and at
// P = E - 1, both with D = T - 1; K' at P = E with D = T E (T) and T E - 1.
//
// Parametric: D free, from 0 to 2 T E, past every threshold above; the width
// keeps the positions from wrapping up to there. R, S and K at P = E and
// P = E - 1, K' at P = E.
//
// The reference model plays the difference z - r of one coordinate, or of
// both under L1. The coordinates share no stream, so k of them have the
// verdict of one.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

constexpr int E = 2;

enum class controller { copy, still };   // K and K'
enum class metric { each, l1 };

struct point {
	reading rd;
	controller c;          // V only
	unsigned k;
	metric mt;
	int P;
	int D;                 // unused when open
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // D is the parameter
};

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 1, 2 }, { 1, 2, 3, 4 });
	const auto metrics = g.values("metric", { 0, 1 }, { 0, 1 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family A3 needs k >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family A3 needs T >= 1");
	for (unsigned m : metrics) if (m > 1) throw std::invalid_argument(
		"family A3's metric is 0 (per coordinate) or 1 (L1)");

	std::vector<point> out;
	for (unsigned mi : metrics) for (unsigned k : ks) {
		const metric mt = static_cast<metric>(mi);
		if (mt == metric::l1 && k != 2) continue;
		for (unsigned T : steps) {
			if (g.parametric) {
				const int top = 2 * static_cast<int>(T) * E;
				auto add = [&](reading rd, controller c, int P) {
					if (!g.wants(rd)) return;
					std::string knobs = "k=" + std::to_string(k) + ";P="
						+ std::to_string(P);
					if (mt == metric::l1) knobs += ";L1";
					if (rd == reading::V) knobs += c == controller::copy
						? ";ctl=K" : ";ctl=K'";
					const unsigned least = least_width(
						static_cast<unsigned long long>(
							static_cast<int>(T) * std::max(E, P) + top)) + 1;
					out.push_back({ rd, c, k, mt, P, 0, T, knobs, least,
						true });
				};
				for (reading rd : { reading::R, reading::S, reading::V }) {
					add(rd, controller::copy, E);
					add(rd, controller::copy, E - 1);
				}
				add(reading::V, controller::still, E);
				continue;
			}
			auto add = [&](reading rd, controller c, int P, int D) {
				if (!g.wants(rd)) return;
				std::string knobs = "k=" + std::to_string(k) + ";P="
					+ std::to_string(P) + ";D=" + std::to_string(D);
				if (mt == metric::l1) knobs += ";L1";
				if (rd == reading::V) knobs += c == controller::copy
					? ";ctl=K" : ";ctl=K'";
				const unsigned least = least_width(
					static_cast<unsigned long long>(
						static_cast<int>(T) * std::max(E, P) + D)) + 1;
				out.push_back({ rd, c, k, mt, P, D, T, knobs, least });
			};
			const int t = static_cast<int>(T);
			for (reading rd : { reading::R, reading::S }) {
				add(rd, controller::copy, E, t - 1);
				add(rd, controller::copy, E - 1, t);
				add(rd, controller::copy, E - 1, t - 1);
			}
			add(reading::V, controller::copy, E, t - 1);
			add(reading::V, controller::copy, E - 1, t - 1);
			add(reading::V, controller::still, E, t * E);
			add(reading::V, controller::still, E, t * E - 1);
		}
	}
	return out;
}

char closed_form(const point& p) {
	const int T = static_cast<int>(p.T);
	if (p.rd != reading::V)
		return p.P >= E || T * (E - p.P) <= p.D ? 'T' : 'F';
	if (p.c == controller::copy) return p.P >= E ? 'T' : 'F';
	return T * E <= p.D ? 'T' : 'F';
}

// The closed form over D, the parameter of bv[n], up to 2 T E.
open_answer expected_open(const point& p, unsigned n) {
	const unsigned long long T = p.T, top = 2 * T * E;
	const param_term D = parameter_term("D", n);
	if (p.rd != reading::V) return { top, p.P >= E ? truth(true)
		: T * static_cast<unsigned long long>(E - p.P) <= D, {} };
	if (p.c == controller::copy) return { top, truth(p.P >= E), {} };
	return { top, T * E <= D, {} };
}

// The moves of a ball of radius r: one coordinate, or two under L1.
std::vector<std::vector<int>> ball(metric mt, int r) {
	std::vector<std::vector<int>> out;
	for (int a = -r; a <= r; ++a) {
		if (mt == metric::each) { out.push_back({ a }); continue; }
		for (int b = -r; b <= r; ++b)
			if (std::abs(a) + std::abs(b) <= r) out.push_back({ a, b });
	}
	return out;
}

// Differences z - r within distance D, as mixed-radix digits shifted by D.
class differences {
public:
	differences(metric mt, int D) : mt(mt), D(D),
		radix(std::vector<unsigned>(mt == metric::each ? 1 : 2,
			static_cast<unsigned>(2 * D + 1))) {}
	size_t count() const { return radix.count(); }
	bool within(const std::vector<int>& d) const {
		int sum = 0, most = 0;
		for (int v : d) {
			sum += std::abs(v);
			most = std::max(most, std::abs(v));
		}
		return (mt == metric::each ? most : sum) <= D;
	}
	size_t index(const std::vector<int>& d) const {
		std::vector<unsigned> x;
		for (int v : d) x.push_back(static_cast<unsigned>(v + D));
		return radix.index(x);
	}
	std::vector<int> at(size_t i) const {
		std::vector<int> d;
		for (unsigned v : radix.at(i)) d.push_back(static_cast<int>(v) - D);
		return d;
	}
private:
	const metric mt;
	const int D;
	const mixed_radix radix;
};

std::vector<int> moved(const std::vector<int>& d, const std::vector<int>& v,
	const std::vector<int>& m)
{
	std::vector<int> out(d.size());
	for (size_t c = 0; c < d.size(); ++c) out[c] = d[c] + v[c] - m[c];
	return out;
}

bool reference_r(const point& p) {
	const differences S(p.mt, p.D);
	const auto target = ball(p.mt, E), robot = ball(p.mt, p.P);
	std::vector<char> wins(S.count(), 1), before(S.count());
	for (unsigned t = p.T; t > 0; --t) {
		for (size_t s = 0; s < S.count(); ++s) {
			const std::vector<int> d = S.at(s);
			bool every = S.within(d);
			for (size_t a = 0; a < target.size() && every; ++a) {
				every = false;
				for (const std::vector<int>& m : robot) {
					const std::vector<int> next = moved(d, target[a], m);
					if (S.within(next) && wins[S.index(next)]) {
						every = true;
						break;
					}
				}
			}
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[S.index(std::vector<int>(p.mt == metric::each ? 1 : 2, 0))];
}

bool reference_s(const point& p) {
	const differences S(p.mt, p.D);
	const auto robot = ball(p.mt, p.P);
	std::vector<int> run(p.mt == metric::each ? 1 : 2, 0);
	run[0] = E;
	std::vector<char> reached(S.count(), 0), next(S.count());
	reached[S.index(std::vector<int>(run.size(), 0))] = 1;
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			for (const std::vector<int>& m : robot) {
				const std::vector<int> d = moved(S.at(s), run, m);
				if (!S.within(d)) continue;
				next[S.index(d)] = 1;
				any = true;
			}
		}
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const point& p) {
	const differences S(p.mt, p.D);
	const auto target = ball(p.mt, E), robot = ball(p.mt, p.P);
	// The controller's move for the target's move v; empty when it leaves
	// the robot's ball, which the biased m_c reads as a wrap past 2P.
	auto respond = [&](const std::vector<int>& v) {
		std::vector<int> m = p.c == controller::copy ? v
			: std::vector<int>(v.size(), 0);
		return std::ranges::count(robot, m) ? m : std::vector<int>{};
	};
	for (const std::vector<int>& v : target)
		if (respond(v).empty()) return false;
	std::vector<char> reached(S.count(), 0), next(S.count());
	reached[S.index(std::vector<int>(target[0].size(), 0))] = 1;
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			for (const std::vector<int>& v : target) {
				const std::vector<int> d = moved(S.at(s), v, respond(v));
				if (!S.within(d)) return false;
				next[S.index(d)] = 1;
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
	const auto P = static_cast<unsigned long long>(p.P);
	const unsigned long long B = 1ull << (n - 1);
	const bool l1 = p.mt == metric::l1;
	program prog(n);
	std::vector<stream_id> e, m, z, r;
	for (unsigned c = 1; c <= k; ++c) {
		const std::string id = std::to_string(c);
		e.push_back(prog.input("e" + id));
		m.push_back(prog.output("m" + id));
		z.push_back(prog.output("z" + id));
		r.push_back(prog.output("r" + id));
	}
	const stream_id distance_bound = p.open ? prog.free_parameter("D") : 0;
	auto D = [=](instance_writer& w) {
		return p.open ? w.at(distance_bound, 0)
			: w.constant(static_cast<unsigned long long>(p.D));
	};
	// The target's biased move on coordinate c at step t.
	auto target = [=](instance_writer& w, unsigned c) {
		const std::string own = "min(" + w.at(e[c - 1], 0) + ", "
			+ w.constant(2 * E) + ")";
		if (!l1 || c == 1) return own;
		const std::string first = "min(" + w.at(e[0], 0) + ", "
			+ w.constant(2 * E) + ")";
		const std::string used = "(max(" + first + ", " + w.constant(E)
			+ ") - min(" + first + ", " + w.constant(E) + "))";
		return "max(min(" + w.at(e[c - 1], 0) + ", " + w.constant(2 * E)
			+ " - " + used + "), " + used + ")";
	};
	auto distance = [](const std::string& a, const std::string& b) {
		return "(max(" + a + ", " + b + ") - min(" + a + ", " + b + "))";
	};
	const rule_body start = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned c) {
			return "(" + w.at(z[c - 1], 0) + " = " + w.constant(B) + ") && ("
				+ w.at(r[c - 1], 0) + " = " + w.constant(B) + ")"; });
	};
	const rule_body moves = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned c) {
			return "(" + w.at(z[c - 1], 0) + " + " + w.constant(E) + " = "
				+ w.at(z[c - 1], 1) + " + " + target(w, c) + ") && ("
				+ w.at(r[c - 1], 0) + " + " + w.constant(P) + " = "
				+ w.at(r[c - 1], 1) + " + " + w.at(m[c - 1], 0) + ")"; });
	};
	prog.at_step(0, start);
	prog.always(1, moves);
	prog.always(0, [=](instance_writer& w) {
		const std::string limits = join(k, " && ", [&](unsigned c) {
			return "(" + w.at(m[c - 1], 0) + " <= " + w.constant(2 * P)
				+ ")"; });
		if (l1) return limits + " && ("
			+ distance(w.at(z[0], 0), w.at(r[0], 0)) + " + "
			+ distance(w.at(z[1], 0), w.at(r[1], 0)) + " <= "
			+ D(w) + ") && ("
			+ distance(w.at(m[0], 0), w.constant(P)) + " + "
			+ distance(w.at(m[1], 0), w.constant(P)) + " <= "
			+ w.constant(P) + ")";
		return limits + " && " + join(k, " && ", [&](unsigned c) {
			return "(" + w.at(r[c - 1], 0) + " <= " + w.at(z[c - 1], 0)
				+ " + " + D(w) + " && " + w.at(z[c - 1], 0)
				+ " <= " + w.at(r[c - 1], 0) + " + " + D(w)
				+ ")"; });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned c) {
			return "(" + w.at(e[c - 1], 0) + " = "
				+ w.constant(l1 && c == 2 ? E : 2 * E) + ")"; });
	}, part_of::scenario);
	prog.at_step(0, start, part_of::controller);
	prog.always(1, moves, part_of::controller);
	prog.always(0, [=, c = p.c](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(m[j - 1], 0) + " = " + (c == controller::copy
				? target(w, j) + " - " + w.constant(E) + " + "
					+ w.constant(P) : w.constant(P)) + ")"; });
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_a3(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "A3", "D", points(g), expected_open, build);
	return at_widths(g, "A3", points(g), closed_form, build);
}

std::vector<validation> validate_a3(const grid& g) {
	if (g.parametric) return validate_open(g, "D", points(g), expected_open,
		[](point p, unsigned long long D) {
			p.D = static_cast<int>(D);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
