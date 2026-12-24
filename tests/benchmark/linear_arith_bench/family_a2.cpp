// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family A2, reservoir chain: tanks 1..k in a row. Input in; outputs the
// releases o1..ok and the levels x1..xk; o0 = min(in[t], W) is the inflow.
//   x_j[0] = a_j
//   always x_j[t] + o_j[t] = x_j[t-1] + o_{j-1}[t]
//   always o_j[t] <= O_j && x_j[t] <= Cap_j
// One weak tank m has O_m < W, every other O_j >= W; m = 0 is none.
//   R  T iff no weak tank, or sum a_j + T (W - O_m) <= sum Cap_j over j <= m:
//      the tanks down to m hold what m cannot pass on, the ones below pass it.
//   S  in[t] = W at every step, the environment's best move in R: the same.
//   V  the plant and a controller imply the specification. K passes the water
//      on, o_j[t] = min(o_{j-1}[t], O_j); K' releases one unit less, never
//      below 0. Under the inflow W at every step, the worst case, tank j gains
//      a fixed d_j per step: T iff a_j + T d_j <= Cap_j for every j.
// The width keeps every sum below 2^n, max Cap + max O + W < 2^n, so the
// equations are the integer ones; a given width below that is skipped.
//
// Every tank starts at 1 and has one unit of room, W = 3, O_m = 1 and every
// other O_j = W. The weak tank's room puts an instance at its reading's
// threshold, T, or one unit short of it, F; K' runs at K's T point. The tanks
// above m share R's threshold with m, so only the first T (W - O_m) - 1 of
// them have room: an F point then still has Cap_m >= a_m.
//
// Parametric: W free, from 0 to 2W = 6, at each reading's T point, every
// other O_j = 6 so the weak tank stays the only one. The closed form over W:
// R and S as sum a_j + T W <= sum Cap_j + T O_m, which W <= O_m also meets;
// V tank by tank, its inflow and release as min and max of W.
//
// The reference model plays the same steps 0..T over plain integers: R by
// backward induction with the inflow over 0..W, S by search with the inflow
// W, V by simulating the controller on every inflow sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <numeric>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

constexpr unsigned W = 3;
constexpr unsigned weak_O = 1;
constexpr unsigned strong_O = W;
constexpr unsigned start = 1;
constexpr unsigned open_top = 2 * W;   // the parametric W's last value

enum class controller { pass, less };   // K and K'

struct reservoir {
	unsigned m;                        // the weak tank, 0 for none
	std::vector<unsigned> O, cap, a;   // tank j at index j - 1
	unsigned inflow = W;               // the bound W of the inflow
};

// One point of the grid, without its width.
struct point {
	reading rd;
	controller c;          // V only
	reservoir r;
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // W is the parameter
};

// What a controlled tank with release limit `limit` releases when it receives
// `in`.
unsigned release(controller c, unsigned in, unsigned limit) {
	const unsigned passed = std::min(in, limit);
	return c == controller::pass ? passed : std::max(passed, 1u) - 1;
}

// k tanks, the weak one m with `room` above its start, every other with one
// unit, except the tanks above m past the first `upstream`, which have none;
// every tank but m has the release limit `strong`.
reservoir chain(unsigned k, unsigned m, unsigned room, unsigned upstream,
	unsigned strong)
{
	reservoir r{ m, {}, {}, {} };
	for (unsigned j = 1; j <= k; ++j) {
		r.O.push_back(j == m ? weak_O : strong);
		r.a.push_back(start);
		r.cap.push_back(start + (j == m ? room
			: j < m && j > upstream ? 0 : 1));
	}
	return r;
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 1, 2, 3 }, { 1, 2, 3, 4 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family A2 needs k >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family A2 needs T >= 1");

	std::vector<point> out;
	size_t skipped = 0;
	for (unsigned k : ks) {
		std::vector<unsigned> every_m(k + 1);
		for (unsigned m = 0; m <= k; ++m) every_m[m] = m;
		for (unsigned m : g.values("m", every_m, every_m)) {
			if (m > k) { ++skipped; continue; }
			for (unsigned T : steps) {
				const unsigned gain = T * (W - weak_O);
				const unsigned upstream = m == 0 ? 0
					: std::min(m - 1, gain - 1);
				auto add = [&](reading rd, controller c, unsigned room) {
					std::string knobs = "k=" + std::to_string(k) + ";m="
						+ std::to_string(m);
					if (m > 0)
						knobs += ";capm=" + std::to_string(start + room);
					if (g.parametric)
						knobs += ";strong=" + std::to_string(open_top);
					if (rd == reading::V) knobs += c == controller::pass
						? ";ctl=K" : ";ctl=K'";
					if (!g.wants(rd)) return;
					reservoir r = chain(k, m, room, upstream,
						g.parametric ? open_top : strong_O);
					const unsigned most = std::ranges::max(r.cap);
					// A parametric point's width also holds its condition's
					// sums, up to T W.
					const unsigned least = g.parametric ? least_width(
						std::max({ most + 2 * open_top,
							k * start + T * open_top,
							std::accumulate(r.cap.begin(), r.cap.end(), 0u)
								+ T * weak_O }))
						: least_width(most + std::ranges::max(r.O) + W);
					out.push_back({ rd, c, std::move(r), T, knobs, least,
						g.parametric });
				};
				// Without a weak tank there is no threshold to sit on; a
				// parametric point keeps the T one, W's threshold.
				const unsigned rs = m == 0 ? 0 : gain - upstream;
				const unsigned v = m == 0 ? 0 : gain;
				const bool below = m > 0 && !g.parametric;
				for (reading rd : { reading::R, reading::S }) {
					add(rd, controller::pass, rs);
					if (below) add(rd, controller::pass, rs - 1);
				}
				add(reading::V, controller::pass, v);
				if (below) add(reading::V, controller::pass, v - 1);
				add(reading::V, controller::less, v);
			}
		}
	}
	if (skipped) std::cerr << "# family A2: skipped " << skipped
		<< " (k, m) points with m > k\n";
	return out;
}

char closed_form(const point& p) {
	const reservoir& r = p.r;
	if (p.rd != reading::V) {
		if (r.m == 0) return 'T';
		unsigned held = 0, room = 0;
		for (unsigned j = 0; j < r.m; ++j) {
			held += r.a[j];
			room += r.cap[j];
		}
		return held + p.T * r.inflow <= room + p.T * r.O[r.m - 1]
			? 'T' : 'F';
	}
	unsigned in = r.inflow;
	for (size_t j = 0; j < r.O.size(); ++j) {
		const unsigned out = release(p.c, in, r.O[j]);
		if (r.a[j] + p.T * (in - out) > r.cap[j]) return 'F';
		in = out;
	}
	return 'T';
}

// The closed form over W, the parameter of bv[n], up to open_top.
open_answer expected_open(const point& p, unsigned n) {
	const reservoir& r = p.r;
	const unsigned long long T = p.T;
	const param_term W = parameter_term("W", n);
	if (p.rd != reading::V) {
		if (r.m == 0) return { open_top, truth(true), {} };
		unsigned long long held = 0, room = 0;
		for (unsigned j = 0; j < r.m; ++j) {
			held += r.a[j];
			room += r.cap[j];
		}
		return { open_top, held + T * W <= room + T * r.O[r.m - 1], {} };
	}
	std::vector<param_cond> tanks;
	param_term in = W;
	for (size_t j = 0; j < r.O.size(); ++j) {
		param_term out = minimum(in, r.O[j]);
		if (p.c == controller::less) out = maximum(std::move(out), 1) - 1;
		tanks.push_back(r.a[j] + T * (in - out) <= r.cap[j]);
		in = std::move(out);
	}
	return { open_top, all_of(std::move(tanks)), {} };
}

// Level vectors, digit j in [0, Cap_j].
mixed_radix levels(const reservoir& r) {
	std::vector<unsigned> sizes;
	for (unsigned c : r.cap) sizes.push_back(c + 1);
	return mixed_radix(std::move(sizes));
}

// Calls `next` on each level vector one step of free releases reaches from
// `x` with the inflow `in`, until it returns true; says whether it did.
bool some_step(const reservoir& r, const std::vector<unsigned>& x, unsigned in,
	const std::function<bool(const std::vector<unsigned>&)>& next)
{
	std::vector<unsigned> y(x.size());
	std::function<bool(size_t, unsigned)> tank = [&](size_t j,
		unsigned received)
	{
		if (j == x.size()) return next(y);
		const unsigned held = x[j] + received;
		const unsigned lo = held > r.cap[j] ? held - r.cap[j] : 0;
		const unsigned hi = std::min(r.O[j], held);
		for (unsigned o = lo; o <= hi; ++o) {
			y[j] = held - o;
			if (tank(j + 1, o)) return true;
		}
		return false;
	};
	return tank(0, in);
}

bool reference_r(const reservoir& r, unsigned T) {
	const mixed_radix L = levels(r);
	if (!L.fits(r.a)) return false;
	// wins[s]: from the levels s at the current step the releases can keep
	// every level in range up to T, whatever the inflow.
	std::vector<char> wins(L.count(), 1), before(L.count());
	for (unsigned t = T; t > 0; --t) {
		for (size_t s = 0; s < L.count(); ++s) {
			const std::vector<unsigned> x = L.at(s);
			bool every = true;
			for (unsigned in = 0; in <= r.inflow && every; ++in)
				every = some_step(r, x, in,
					[&](const std::vector<unsigned>& y) {
						return wins[L.index(y)] != 0; });
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[L.index(r.a)] != 0;
}

bool reference_s(const reservoir& r, unsigned T) {
	const mixed_radix L = levels(r);
	if (!L.fits(r.a)) return false;
	std::vector<char> reached(L.count(), 0), next(L.count());
	reached[L.index(r.a)] = 1;
	for (unsigned t = 1; t <= T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < L.count(); ++s)
			if (reached[s]) some_step(r, L.at(s), r.inflow,
				[&](const std::vector<unsigned>& y) {
					next[L.index(y)] = 1;
					any = true;
					return false;
				});
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const reservoir& r, controller c, unsigned T) {
	const mixed_radix L = levels(r);
	if (!L.fits(r.a)) return false;
	const size_t k = r.O.size();
	std::vector<unsigned> o(k);
	// The controller's releases for the inflow `in` into o; false when one
	// breaks its limit.
	auto releases = [&](unsigned in) {
		for (size_t j = 0; j < k; ++j) {
			o[j] = release(c, j == 0 ? in : o[j - 1], r.O[j]);
			if (o[j] > r.O[j]) return false;
		}
		return true;
	};
	// Step 0 has releases but no flow yet.
	for (unsigned in = 0; in <= r.inflow; ++in)
		if (!releases(in)) return false;
	std::vector<char> reached(L.count(), 0), next(L.count());
	reached[L.index(r.a)] = 1;
	std::vector<unsigned> y(k);
	for (unsigned t = 1; t <= T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < L.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = L.at(s);
			for (unsigned in = 0; in <= r.inflow; ++in) {
				if (!releases(in)) return false;
				for (size_t j = 0; j < k; ++j) {
					const unsigned received = j == 0 ? in : o[j - 1];
					// Releasing more than it holds wraps a level past Cap_j.
					if (o[j] > x[j] + received) return false;
					y[j] = x[j] + received - o[j];
				}
				if (!L.fits(y)) return false;
				next[L.index(y)] = 1;
			}
		}
		std::swap(reached, next);
	}
	return true;
}

char reference(const point& p) {
	const bool holds = p.rd == reading::R ? reference_r(p.r, p.T)
		: p.rd == reading::S ? reference_s(p.r, p.T)
		: reference_v(p.r, p.c, p.T);
	return holds ? 'T' : 'F';
}

program build(const point& p, unsigned n) {
	const reservoir r = p.r;
	const unsigned k = static_cast<unsigned>(r.O.size());
	program prog(n);
	const stream_id in = prog.input("in");
	std::vector<stream_id> o, x;
	for (unsigned j = 1; j <= k; ++j) {
		o.push_back(prog.output("o" + std::to_string(j)));
		x.push_back(prog.output("x" + std::to_string(j)));
	}
	const stream_id bound = p.open ? prog.free_parameter("W") : 0;
	auto inflow = [=](instance_writer& w) {
		return p.open ? w.at(bound, 0) : w.constant(r.inflow); };
	auto received = [=](instance_writer& w, unsigned j) {
		return j == 1 ? "min(" + w.at(in, 0) + ", " + inflow(w) + ")"
			: w.at(o[j - 2], 0);
	};
	const rule_body init = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(x[j - 1], 0) + " = "
				+ w.constant(r.a[j - 1]) + ")"; });
	};
	const rule_body flow = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(x[j - 1], 0) + " + " + w.at(o[j - 1], 0)
				+ " = " + w.at(x[j - 1], 1) + " + " + received(w, j) + ")"; });
	};
	prog.at_step(0, init);
	prog.always(1, flow);
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(o[j - 1], 0) + " <= " + w.constant(r.O[j - 1])
				+ " && " + w.at(x[j - 1], 0) + " <= "
				+ w.constant(r.cap[j - 1]) + ")"; });
	});
	prog.always(0, [=](instance_writer& w) {
		return w.at(in, 0) + " = " + inflow(w); }, part_of::scenario);
	prog.at_step(0, init, part_of::controller);
	prog.always(1, flow, part_of::controller);
	prog.always(0, [=, c = p.c](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			const std::string passed = "min(" + received(w, j) + ", "
				+ w.constant(r.O[j - 1]) + ")";
			return "(" + w.at(o[j - 1], 0) + " = " + (c == controller::pass
				? passed : "max(" + passed + ", " + w.constant(1) + ") - "
					+ w.constant(1)) + ")";
		});
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_a2(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "A2", "W", points(g), expected_open, build);
	return at_widths(g, "A2", points(g), closed_form, build);
}

std::vector<validation> validate_a2(const grid& g) {
	if (g.parametric) return validate_open(g, "W", points(g), expected_open,
		[](point p, unsigned long long v) {
			p.r.inflow = static_cast<unsigned>(v);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
