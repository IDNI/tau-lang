// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family B2, inventory with lead time L. Input dm, the demand
// dd = min(dm[t], D); outputs the order q, the arrival a and the stock s:
//   s[0] = S0
//   a[t] = 0 at each step 1 <= t < L: the pipeline starts empty
//   always a[t] = q[t-L]
//   always s[t] + dd[t] = s[t-1] + a[t]
//   always dd[t] <= s[t-1] + a[t]                     (no stock-out)
//   always q[t] <= Q && s[t] <= Cap
// S pins dm[t] = D. V: the plant and a controller; K orders what was asked,
// q[t] = dd[t]; K' orders it one step late, q[0] = 0 and q[t] = dd[t-1].
// The expected answer is the reference model's. The expected shape, for long
// horizons: R is T iff Cap >= L D and Q >= D.
// The width keeps every sum below 2^n: Cap + Q + D < 2^n.
//
// D = 2. R points: Q = D and S0 = (L - 1) D, what the empty pipeline asks
// for, at the least Cap the reference model accepts (T) and one less (F),
// and Q = D - 1 at that Cap. S points:
// Cap = (L + 1) D, at the least S0 accepted and one less. V points: likewise
// for K, and K' at K's least S0.
//
// Parametric: Cap free, from 0 to 2 (L + 1) D, with Q = D and
// S0 = (L - 1) D, R also with Q = D - 1. No closed form: the condition is
// the reference model's answer at each value, as runs of values.
//
// The reference model plays the stock and the last L orders: R by backward
// induction over the demands 0..D, S by search with the demand D, V by
// simulating the controller on every demand sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

constexpr unsigned D = 2;

enum class controller { order, late };   // K and K'

struct point {
	reading rd;
	controller c;          // V only
	unsigned L, Q, S0, Cap;   // Cap unused when open
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // Cap is the parameter
};

// The parametric Cap's last value at the lead time L.
unsigned open_top(unsigned L) {
	return 2 * (L + 1) * D;
}

// The stock, then the orders of the last L steps, oldest first; K' also
// keeps the last demand.
class states {
public:
	explicit states(const point& p) : p(p), radix(sizes(p)) {}
	size_t count() const { return radix.count(); }
	size_t index(const std::vector<unsigned>& x) const {
		return radix.index(x);
	}
	std::vector<unsigned> at(size_t i) const { return radix.at(i); }
	/// The state before step 1: the stock S0, no order but q[0], and K''s
	/// demand of step 0, none of the others read as an arrival.
	std::vector<unsigned> start(unsigned q0, unsigned d0 = 0) const {
		std::vector<unsigned> x(radix_size(p), 0);
		x[0] = p.S0;
		x[p.L] = q0;
		if (keeps_demand(p)) x[p.L + 1] = d0;
		return x;
	}
	/// Step t from x with the demand dd and the order q, or nullopt when the
	/// stock runs out or overflows.
	std::optional<std::vector<unsigned>> step(const std::vector<unsigned>& x,
		unsigned t, unsigned dd, unsigned q) const
	{
		const unsigned arrival = t >= p.L ? x[1] : 0;
		if (dd > x[0] + arrival || x[0] + arrival - dd > p.Cap)
			return std::nullopt;
		std::vector<unsigned> y = x;
		y[0] = x[0] + arrival - dd;
		for (unsigned i = 1; i < p.L; ++i) y[i] = x[i + 1];
		y[p.L] = q;
		if (keeps_demand(p)) y[p.L + 1] = dd;
		return y;
	}
private:
	static bool keeps_demand(const point& p) {
		return p.rd == reading::V && p.c == controller::late;
	}
	static size_t radix_size(const point& p) {
		return 1 + p.L + (keeps_demand(p) ? 1 : 0);
	}
	static mixed_radix sizes(const point& p) {
		std::vector<unsigned> out{ p.Cap + 1 };
		for (unsigned i = 0; i < p.L; ++i) out.push_back(p.Q + 1);
		if (keeps_demand(p)) out.push_back(D + 1);
		return mixed_radix(std::move(out));
	}
	const point& p;
	const mixed_radix radix;
};

bool reference_r(const point& p) {
	if (p.S0 > p.Cap) return false;
	const states S(p);
	std::vector<char> wins(S.count(), 1), before(S.count());
	for (unsigned t = p.T; t > 0; --t) {
		for (size_t s = 0; s < S.count(); ++s) {
			const std::vector<unsigned> x = S.at(s);
			bool every = true;
			for (unsigned dd = 0; dd <= D && every; ++dd) {
				every = false;
				for (unsigned q = 0; q <= p.Q && !every; ++q)
					if (const auto y = S.step(x, t, dd, q))
						every = wins[S.index(*y)] != 0;
			}
			before[s] = every;
		}
		std::swap(wins, before);
	}
	for (unsigned q0 = 0; q0 <= p.Q; ++q0)
		if (wins[S.index(S.start(q0))]) return true;
	return false;
}

bool reference_s(const point& p) {
	if (p.S0 > p.Cap) return false;
	const states S(p);
	std::vector<char> reached(S.count(), 0), next(S.count());
	for (unsigned q0 = 0; q0 <= p.Q; ++q0) reached[S.index(S.start(q0))] = 1;
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = S.at(s);
			for (unsigned q = 0; q <= p.Q; ++q)
				if (const auto y = S.step(x, t, D, q)) {
					next[S.index(*y)] = 1;
					any = true;
				}
		}
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const point& p) {
	if (p.S0 > p.Cap) return false;
	const bool late = p.c == controller::late;
	const states S(p);
	std::vector<char> reached(S.count(), 0), next(S.count());
	for (unsigned d0 = 0; d0 <= D; ++d0) {
		const unsigned q0 = late ? 0 : d0;
		if (q0 > p.Q) return false;
		reached[S.index(S.start(q0, d0))] = 1;
	}
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = S.at(s);
			for (unsigned dd = 0; dd <= D; ++dd) {
				const unsigned q = late ? x[p.L + 1] : dd;
				const auto y = S.step(x, t, dd, q);
				if (q > p.Q || !y) return false;
				next[S.index(*y)] = 1;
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

// The reference model's answer at every Cap of the range, as a condition
// over Cap, the parameter of bv[n].
open_answer expected_open(const point& p, unsigned n) {
	const unsigned top = open_top(p.L);
	std::vector<char> holds(top + 1);
	for (unsigned v = 0; v <= top; ++v) {
		point at = p;
		at.Cap = v;
		holds[v] = reference(at) == 'T';
	}
	return { top, tabulated(parameter_term("Cap", n), holds),
		std::vector<char>(top + 1, 1) };
}

std::vector<point> points(const grid& g) {
	const auto Ls = g.values("L", { 1, 2 }, { 1, 2, 3 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count(Ls, 0u))
		throw std::invalid_argument("family B2 needs L >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family B2 needs T >= 1");

	std::vector<point> out;
	for (unsigned L : Ls) for (unsigned T : steps) {
		if (g.parametric) {
			auto add = [&](reading rd, controller c, unsigned Q) {
				if (!g.wants(rd)) return;
				std::string knobs = "L=" + std::to_string(L) + ";Q="
					+ std::to_string(Q) + ";S0=" + std::to_string((L - 1) * D);
				if (rd == reading::V) knobs += c == controller::order
					? ";ctl=K" : ";ctl=K'";
				out.push_back({ rd, c, L, Q, (L - 1) * D, 0, T, knobs,
					least_width(open_top(L) + Q + D), true });
			};
			add(reading::R, controller::order, D);
			add(reading::R, controller::order, D - 1);
			add(reading::S, controller::order, D);
			add(reading::V, controller::order, D);
			add(reading::V, controller::late, D);
			continue;
		}
		auto make = [&](reading rd, controller c, unsigned Q, unsigned S0,
			unsigned Cap)
		{
			std::string knobs = "L=" + std::to_string(L) + ";Q="
				+ std::to_string(Q) + ";S0=" + std::to_string(S0) + ";Cap="
				+ std::to_string(Cap);
			if (rd == reading::V) knobs += c == controller::order
				? ";ctl=K" : ";ctl=K'";
			return point{ rd, c, L, Q, S0, Cap, T, knobs,
				least_width(Cap + Q + D) };
		};
		auto accepts = [](const point& p) { return reference(p) == 'T'; };
		const unsigned roomy = (L + 1) * D;
		if (g.wants(reading::R)) {
			const auto cap = threshold(out, values_from(0, 2 * roomy),
				[&](unsigned v) { return make(reading::R, controller::order,
					D, (L - 1) * D, v); }, accepts);
			if (cap) out.push_back(make(reading::R, controller::order, D - 1,
				(L - 1) * D, *cap));
		}
		if (g.wants(reading::S)) threshold(out, values_from(0, roomy),
			[&](unsigned v) { return make(reading::S, controller::order, D,
				v, roomy); }, accepts);
		if (g.wants(reading::V)) {
			const auto stock = threshold(out, values_from(0, roomy),
				[&](unsigned v) { return make(reading::V, controller::order,
					D, v, roomy); }, accepts);
			out.push_back(make(reading::V, controller::late, D,
				stock.value_or(roomy), roomy));
		}
	}
	return out;
}

program build(const point& p, unsigned n) {
	const unsigned L = p.L, Q = p.Q, S0 = p.S0, Cap = p.Cap;
	const bool late = p.c == controller::late;
	program prog(n);
	const stream_id dm = prog.input("dm");
	const stream_id q = prog.output("q");
	const stream_id a = prog.output("a");
	const stream_id s = prog.output("s");
	const stream_id room = p.open ? prog.free_parameter("Cap") : 0;
	auto demand = [=](instance_writer& w, unsigned back) {
		return "min(" + w.at(dm, back) + ", " + w.constant(D) + ")";
	};
	for (part_of where : { part_of::spec, part_of::controller }) {
		prog.at_step(0, [=](instance_writer& w) {
			return w.at(s, 0) + " = " + w.constant(S0); }, where);
		for (unsigned t = 1; t < L && t <= p.T; ++t)
			prog.at_step(t, [=](instance_writer& w) {
				return w.at(a, 0) + " = " + w.constant(0); }, where);
		prog.always(L, [=](instance_writer& w) {
			return w.at(a, 0) + " = " + w.at(q, L); }, where);
		prog.always(1, [=](instance_writer& w) {
			return w.at(s, 0) + " + " + demand(w, 0) + " = " + w.at(s, 1)
				+ " + " + w.at(a, 0); }, where);
	}
	prog.always(1, [=](instance_writer& w) {
		return demand(w, 0) + " <= " + w.at(s, 1) + " + " + w.at(a, 0); });
	prog.always(0, [=](instance_writer& w) {
		return w.at(q, 0) + " <= " + w.constant(Q) + " && " + w.at(s, 0)
			+ " <= " + (p.open ? w.at(room, 0) : w.constant(Cap)); });
	prog.always(0, [=](instance_writer& w) {
		return w.at(dm, 0) + " = " + w.constant(D); }, part_of::scenario);
	if (late) {
		prog.at_step(0, [=](instance_writer& w) {
			return w.at(q, 0) + " = " + w.constant(0); },
			part_of::controller);
		prog.always(1, [=](instance_writer& w) {
			return w.at(q, 0) + " = " + demand(w, 1); }, part_of::controller);
	} else prog.always(0, [=](instance_writer& w) {
		return w.at(q, 0) + " = " + demand(w, 0); }, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_b2(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "B2", "Cap", points(g), expected_open, build);
	return at_widths(g, "B2", points(g), reference, build);
}

std::vector<validation> validate_b2(const grid& g) {
	if (g.parametric) return validate_open(g, "Cap", points(g),
		expected_open, [](point p, unsigned long long Cap) {
			p.Cap = static_cast<unsigned>(Cap);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g)) {
		const char shape = p.Cap >= p.L * D && p.Q >= D ? 'T' : 'F';
		out.push_back({ p.rd, p.knobs, p.T, p.rd == reading::R ? shape : '?',
			reference(p), true });
	}
	return out;
}

} // namespace la_bench
