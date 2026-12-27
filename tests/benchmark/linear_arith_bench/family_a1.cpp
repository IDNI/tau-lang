// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family A1, thermostat: k rooms. Room j: input w_j, the disturbance
// min(w_j[t], W); outputs the heating level u_j and the temperature x_j:
//   x_j[0] = x0
//   always x_j[t] + L = x_j[t-1] + H u_j[t] + min(w_j[t], W)
//   always u_j[t] <= U && lo <= x_j[t] && x_j[t] <= hi
//   always u_1[t] + ... + u_k[t] <= P                           (k >= 2)
// S pins w_j[t] = W. V: the plant and a bang-bang controller K, u_j[0] = 0,
// then (x_j[t-1] < θ -> u_j[t] = U) && (x_j[t-1] >= θ -> u_j[t] = 0); K'
// with θ + 1. The expected answer is the reference model's. The closed form
// decides only part of the one-room points:
//   T  if W <= L <= U H and H <= hi - lo + 1: from anywhere in the band some
//      level lands in it again;
//   F  if W > L and x0 + T (W - L) > hi, or, in R, L > U H and
//      x0 - T (L - U H) < lo: the drift leaves the band.
// k rooms with P >= kU are k independent rooms: the one-room answer.
// The width keeps every sum below 2^n: hi + H U + W + L < 2^n and kU < 2^n.
//
// H = 3, U = 2, L = 4, W = 4, the band [1, 10] and x0 = θ = 5: the band is
// just wide enough for K, θ = 5 is the only threshold that keeps it there,
// and K' heats at x0 and leaves it. One room's R and S points sit at the
// threshold the reference model finds on one knob, T and one unit past it
// (F): hi with the band from 4 and x0 = 5, hi under a heating drift
// (W = L + 1, band from 1, x0 = 5), lo under a cooling drift (L = U H + 1,
// band up to 10, x0 = 10). k rooms sit at the base point with P = kU, and at
// the least P below kU the reference model accepts and one less.
//
// Parametric: hi free in one room, from 0 to x0 + T + 2H. R and S in each
// edge's room: the base room with the band from 4, the heating drift, and
// the cooling drift with lo = x0 - T, the lowest the drift reaches; V in the
// base room, K and K'. The condition is the closed form's answer at each
// value, a start outside the band F, else the reference model's, as runs of
// values.
//
// The reference model plays every room's temperature: R by backward
// induction over the disturbances 0..W, S by search with W, V by simulating
// the controller on every disturbance sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <functional>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

constexpr unsigned H = 3, U = 2;

enum class controller { bang, late };   // K and K' (θ + 1)

struct room {
	unsigned L, W, lo, hi, x0;
};

constexpr room base{ 4, 4, 1, 10, 5 };
constexpr unsigned theta = 5;

struct point {
	reading rd;
	controller c;          // V only
	unsigned k;
	room r;                // r.hi unused when open
	unsigned P;
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // hi is the parameter
};

// The parametric hi's last value.
unsigned open_top(const point& p) {
	return p.r.x0 + p.T + 2 * H;
}

// Temperatures of k rooms as digits x_j - lo.
mixed_radix temperatures(const point& p) {
	return mixed_radix(std::vector<unsigned>(p.k, p.r.hi - p.r.lo + 1));
}

// The temperature after a step from x with the level u and the disturbance
// v, or false when it leaves the band.
bool next_temperature(const room& r, unsigned x, unsigned u, unsigned v,
	unsigned& y)
{
	const unsigned raised = x + H * u + v;
	if (raised < r.L + r.lo || raised - r.L > r.hi) return false;
	y = raised - r.L;
	return true;
}

// Calls `next` on the digit vectors one step reaches from the temperatures
// x, the room j disturbed by v[j], under levels within U and the budget,
// until it returns true; says whether it did.
bool some_levels(const point& p, const std::vector<unsigned>& x,
	const std::vector<unsigned>& v,
	const std::function<bool(const std::vector<unsigned>&)>& next)
{
	std::vector<unsigned> y(p.k);
	std::function<bool(unsigned, unsigned)> heat = [&](unsigned j,
		unsigned left)
	{
		if (j == p.k) return next(y);
		for (unsigned u = 0; u <= std::min(U, left); ++u) {
			unsigned t;
			if (!next_temperature(p.r, x[j] + p.r.lo, u, v[j], t)) continue;
			y[j] = t - p.r.lo;
			if (heat(j + 1, left - u)) return true;
		}
		return false;
	};
	return heat(0, p.P);
}

bool starts_in_band(const room& r) {
	return r.lo <= r.x0 && r.x0 <= r.hi;
}

bool reference_r(const point& p) {
	if (!starts_in_band(p.r)) return false;
	const mixed_radix X = temperatures(p);
	const mixed_radix disturbances(std::vector<unsigned>(p.k, p.r.W + 1));
	std::vector<char> wins(X.count(), 1), before(X.count());
	for (unsigned t = p.T; t > 0; --t) {
		for (size_t s = 0; s < X.count(); ++s) {
			const std::vector<unsigned> x = X.at(s);
			bool every = true;
			for (size_t a = 0; a < disturbances.count() && every; ++a)
				every = some_levels(p, x, disturbances.at(a),
					[&](const std::vector<unsigned>& y) {
						return wins[X.index(y)] != 0; });
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[X.index(std::vector<unsigned>(p.k, p.r.x0 - p.r.lo))] != 0;
}

bool reference_s(const point& p) {
	if (!starts_in_band(p.r)) return false;
	const mixed_radix X = temperatures(p);
	const std::vector<unsigned> v(p.k, p.r.W);
	std::vector<char> reached(X.count(), 0), next(X.count());
	reached[X.index(std::vector<unsigned>(p.k, p.r.x0 - p.r.lo))] = 1;
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < X.count(); ++s)
			if (reached[s]) some_levels(p, X.at(s), v,
				[&](const std::vector<unsigned>& y) {
					next[X.index(y)] = 1;
					any = true;
					return false;
				});
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const point& p) {
	if (!starts_in_band(p.r)) return false;
	const unsigned th = theta + (p.c == controller::late ? 1 : 0);
	const mixed_radix X = temperatures(p);
	const mixed_radix disturbances(std::vector<unsigned>(p.k, p.r.W + 1));
	std::vector<char> reached(X.count(), 0), next(X.count());
	reached[X.index(std::vector<unsigned>(p.k, p.r.x0 - p.r.lo))] = 1;
	std::vector<unsigned> y(p.k);
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < X.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = X.at(s);
			unsigned total = 0;
			for (unsigned j = 0; j < p.k; ++j)
				total += x[j] + p.r.lo < th ? U : 0;
			if (total > p.P) return false;
			for (size_t a = 0; a < disturbances.count(); ++a) {
				const std::vector<unsigned> v = disturbances.at(a);
				for (unsigned j = 0; j < p.k; ++j) {
					const unsigned u = x[j] + p.r.lo < th ? U : 0;
					unsigned temp;
					if (!next_temperature(p.r, x[j] + p.r.lo, u, v[j], temp))
						return false;
					y[j] = temp - p.r.lo;
				}
				next[X.index(y)] = 1;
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

// The closed form on one room, `?` where it decides nothing; a start
// outside the band breaks the band at step 0.
char closed_form(const point& p) {
	const room& r = p.r;
	if (!starts_in_band(r)) return 'F';
	if (p.k > 1 || p.rd == reading::V) return '?';
	if (r.W <= r.L && r.L <= U * H && H <= r.hi - r.lo + 1) return 'T';
	if (r.W > r.L && r.x0 + p.T * (r.W - r.L) > r.hi) return 'F';
	if (p.rd == reading::R && r.L > U * H
		&& r.x0 < r.lo + p.T * (r.L - U * H)) return 'F';
	return '?';
}

// The closed form's answer at every hi of the range, the reference model's
// where it decides nothing, as a condition over hi, the parameter of bv[n].
open_answer expected_open(const point& p, unsigned n) {
	const unsigned top = open_top(p);
	std::vector<char> holds(top + 1), looked_up(top + 1);
	for (unsigned v = 0; v <= top; ++v) {
		point at = p;
		at.r.hi = v;
		char answer = closed_form(at);
		looked_up[v] = answer == '?';
		if (answer == '?') answer = reference(at);
		holds[v] = answer == 'T';
	}
	return { top, tabulated(parameter_term("hi", n), holds),
		std::move(looked_up) };
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 1, 2 }, { 1, 2, 3 });
	const auto edges = g.values("edge", { 0, 1, 2 }, { 0, 1, 2 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family A1 needs k >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family A1 needs T >= 1");
	for (unsigned e : edges) if (e > 2) throw std::invalid_argument(
		"family A1's edge is 0 (band), 1 (heating) or 2 (cooling)");

	std::vector<point> out;
	auto accepts = [](const point& p) { return reference(p) == 'T'; };
	for (unsigned k : ks) for (unsigned T : steps) {
		if (g.parametric) {
			if (k > 1) continue;
			auto add = [&](reading rd, controller c, const room& r) {
				if (!g.wants(rd)) return;
				std::string knobs = "k=1;L=" + std::to_string(r.L) + ";W="
					+ std::to_string(r.W) + ";lo=" + std::to_string(r.lo)
					+ ";x0=" + std::to_string(r.x0);
				if (rd == reading::V) knobs += c == controller::bang
					? ";ctl=K" : ";ctl=K'";
				point p{ rd, c, 1, r, U, T, knobs, 0, true };
				p.least = least_width(open_top(p) + H * U + r.W + r.L);
				out.push_back(std::move(p));
			};
			for (unsigned e : edges) for (reading rd : { reading::R,
				reading::S })
			{
				if (e == 0) add(rd, controller::bang,
					{ base.L, base.W, 4, 0, base.x0 });
				if (e == 1) add(rd, controller::bang,
					{ base.L, base.L + 1, base.lo, 0, base.x0 });
				if (e == 2) add(rd, controller::bang,
					{ U * H + 1, base.W, 10 - std::min(T, 10u), 0, 10 });
			}
			add(reading::V, controller::bang, base);
			add(reading::V, controller::late, base);
			continue;
		}
		auto make = [&](reading rd, controller c, const room& r, unsigned P) {
			std::string knobs = "k=" + std::to_string(k) + ";L="
				+ std::to_string(r.L) + ";W=" + std::to_string(r.W)
				+ ";band=" + std::to_string(r.lo) + ".."
				+ std::to_string(r.hi) + ";x0=" + std::to_string(r.x0);
			if (k > 1) knobs += ";P=" + std::to_string(P);
			if (rd == reading::V) knobs += c == controller::bang
				? ";ctl=K" : ";ctl=K'";
			const unsigned least = least_width(std::max(
				r.hi + H * U + r.W + r.L, k * U));
			return point{ rd, c, k, r, P, T, knobs, least };
		};
		std::vector<reading> rs;
		for (reading rd : { reading::R, reading::S })
			if (g.wants(rd)) rs.push_back(rd);
		if (k == 1) {
			for (unsigned e : edges) for (reading rd : rs) {
				if (e == 0) threshold(out, values_from(base.x0, base.x0 + H),
					[&](unsigned hi) { return make(rd, controller::bang,
						{ base.L, base.W, 4, hi, base.x0 }, U); }, accepts);
				if (e == 1) threshold(out,
					values_from(base.x0, base.x0 + T + H), [&](unsigned hi) {
						return make(rd, controller::bang, { base.L,
							base.L + 1, base.lo, hi, base.x0 }, U); },
					accepts);
				if (e == 2) threshold(out, values_from(10, 1),
					[&](unsigned lo) { return make(rd, controller::bang,
						{ U * H + 1, base.W, lo, 10, 10 }, U); }, accepts);
			}
			if (g.wants(reading::V)) {
				out.push_back(make(reading::V, controller::bang, base, U));
				out.push_back(make(reading::V, controller::late, base, U));
			}
			continue;
		}
		const unsigned slack = k * U;
		for (reading rd : rs) out.push_back(
			make(rd, controller::bang, base, slack));
		if (g.wants(reading::V)) {
			out.push_back(make(reading::V, controller::bang, base, slack));
			out.push_back(make(reading::V, controller::late, base, slack));
			rs.push_back(reading::V);
		}
		for (reading rd : rs) threshold(out, values_from(0, slack - 1),
			[&](unsigned P) { return make(rd, controller::bang, base, P); },
			accepts);
	}
	return out;
}

program build(const point& p, unsigned n) {
	const unsigned k = p.k;
	const room r = p.r;
	const unsigned th = theta + (p.c == controller::late ? 1 : 0);
	program prog(n);
	std::vector<stream_id> w, u, x;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		w.push_back(prog.input("w" + id));
		u.push_back(prog.output("u" + id));
		x.push_back(prog.output("x" + id));
	}
	const stream_id upper = p.open ? prog.free_parameter("hi") : 0;
	const rule_body start = [=](instance_writer& iw) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + iw.at(x[j - 1], 0) + " = " + iw.constant(r.x0)
				+ ")"; });
	};
	const rule_body plant = [=](instance_writer& iw) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + iw.at(x[j - 1], 0) + " + " + iw.constant(r.L)
				+ " = " + iw.at(x[j - 1], 1) + " + (" + iw.constant(H)
				+ " * " + iw.at(u[j - 1], 0) + ") + min(" + iw.at(w[j - 1], 0)
				+ ", " + iw.constant(r.W) + "))"; });
	};
	prog.at_step(0, start);
	prog.always(1, plant);
	prog.always(0, [=](instance_writer& iw) {
		std::string body = join(k, " && ", [&](unsigned j) {
			return "(" + iw.at(u[j - 1], 0) + " <= " + iw.constant(U)
				+ " && " + iw.constant(r.lo) + " <= " + iw.at(x[j - 1], 0)
				+ " && " + iw.at(x[j - 1], 0) + " <= " + (p.open
					? iw.at(upper, 0) : iw.constant(r.hi)) + ")"; });
		if (k > 1) body += " && (" + join(k, " + ", [&](unsigned j) {
			return iw.at(u[j - 1], 0); }) + " <= " + iw.constant(p.P) + ")";
		return body;
	});
	prog.always(0, [=](instance_writer& iw) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + iw.at(w[j - 1], 0) + " = " + iw.constant(r.W)
				+ ")"; });
	}, part_of::scenario);
	prog.at_step(0, start, part_of::controller);
	prog.always(1, plant, part_of::controller);
	prog.at_step(0, [=](instance_writer& iw) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + iw.at(u[j - 1], 0) + " = " + iw.constant(0)
				+ ")"; });
	}, part_of::controller);
	prog.always(1, [=](instance_writer& iw) {
		return join(k, " && ", [&](unsigned j) {
			const std::string before = iw.at(x[j - 1], 1);
			const std::string level = iw.at(u[j - 1], 0);
			return "(" + before + " < " + iw.constant(th) + " -> " + level
				+ " = " + iw.constant(U) + ") && (" + before + " >= "
				+ iw.constant(th) + " -> " + level + " = " + iw.constant(0)
				+ ")"; });
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_a1(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "A1", "hi", points(g), expected_open, build);
	return at_widths(g, "A1", points(g), reference, build);
}

std::vector<validation> validate_a1(const grid& g) {
	if (g.parametric) return validate_open(g, "hi", points(g), expected_open,
		[](point p, unsigned long long hi) {
			p.r.hi = static_cast<unsigned>(hi);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g)) {
		char claim = closed_form(p);
		// k rooms with room for everyone's U are the one-room point.
		if (p.k > 1 && p.P >= p.k * U) {
			point one = p;
			one.k = 1;
			claim = reference(one);
		}
		out.push_back({ p.rd, p.knobs, p.T, claim, reference(p) });
	}
	return out;
}

} // namespace la_bench
