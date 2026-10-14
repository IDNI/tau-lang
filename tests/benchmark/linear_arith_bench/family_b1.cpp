// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family B1, deadline scheduler: k clients share a capacity C per step.
// Client j: input q_j, its request rq_j = min(q_j[t], R); outputs the service
// s_j and the backlog b_j:
//   b_j[0] + s_j[0] = rq_j[0] && s_j[0] <= rq_j[0]
//   always b_j[t] + s_j[t] = b_j[t-1] + rq_j[t]
//   always s_j[t] <= b_j[t-1] + rq_j[t]
//   always s_1[t] + ... + s_k[t] <= C
//   always b_j[t] <= rq_j[t-d+1] + ... + rq_j[t]
// The no-wrap rule s_j[t] <= b_j[t-1] + rq_j[t] also holds at step 0, over
// the backlog the step-0 equation starts from: otherwise a step-0 service
// could wrap the backlog and the sum of the services.
//   R  T iff kR <= C, or (T + 1)(kR - C) <= kRd: every client asks R at every
//      step, and a request may wait d - 1 steps.
//   S  every client asks R: the same.
//   V  the plant and a controller. K gives each client an equal share
//      c = floor(C/k), s_j[t] = min(b_j[t-1] + rq_j[t], c) and
//      s_j[0] = min(rq_j[0], c); K' a share one unit smaller. The closed
//      form with C replaced by k times the share.
// The width keeps every sum below 2^n: k (d + 1) R < 2^n and C < 2^n.
//
// R and S points at the least C the closed form accepts (T) and one less (F).
// V points: K at C = k c* and k c* - 1, c* the least share the closed form
// accepts but at least 1; K' at C = k c*.
//
// Parametric: C free, over every value of bv[n], as C bounds no sum. The
// closed form, (T + 1) (kR - C) <= kRd written as (T + 1) kR <= kRd
// + (T + 1) C, at the width that keeps its sums from wrapping where the
// first disjunct fails. V only for k a power of two, whose share is the shift
// C >> log2 k; K''s share is max(C >> log2 k, 1) - 1, never below 0.
//
// The reference model plays every client's backlog and its last d - 1
// requests, which the next deadlines read: R by backward induction over the
// requests 0..R, S by search with every request R, V by simulating the
// controller on every request sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <bit>
#include <functional>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

enum class controller { share, less };   // K and K'

struct point {
	reading rd;
	controller c;          // V only
	unsigned k, d, R, C;   // C unused when open
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // C is the parameter
};

bool closed_form_holds(unsigned k, unsigned d, unsigned R, unsigned C,
	unsigned T)
{
	return k * R <= C || (T + 1) * (k * R - C) <= k * R * d;
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 1, 2 }, { 1, 2, 3 });
	const auto ds = g.values("d", { 1, 2 }, { 1, 2, 3 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family B1 needs k >= 1");
	if (std::ranges::count(ds, 0u))
		throw std::invalid_argument("family B1 needs d >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family B1 needs T >= 1");

	std::vector<point> out;
	for (unsigned k : ks) {
		// Three clients keep R = 1, where the reference model stays small.
		const auto Rs = g.values("R", { 2 }, k < 3
			? std::vector<unsigned>{ 1, 2 } : std::vector<unsigned>{ 1 });
		if (std::ranges::count(Rs, 0u))
			throw std::invalid_argument("family B1 needs R >= 1");
		for (unsigned R : Rs) for (unsigned d : ds) for (unsigned T : steps) {
			if (g.parametric) {
				const std::string knobs = "k=" + std::to_string(k) + ";d="
					+ std::to_string(d) + ";R=" + std::to_string(R);
				const unsigned least = least_width(std::max(k * (d + 1) * R,
					(T + 1) * k * R + k * R * d));
				auto add = [&](reading rd, controller c) {
					if (!g.wants(rd)) return;
					out.push_back({ rd, c, k, d, R, 0, T, rd != reading::V
						? knobs : knobs + (c == controller::share ? ";ctl=K"
							: ";ctl=K'"), least, true });
				};
				add(reading::R, controller::share);
				add(reading::S, controller::share);
				if (!std::has_single_bit(k)) continue;
				add(reading::V, controller::share);
				add(reading::V, controller::less);
				continue;
			}
			auto add = [&](reading rd, controller c, unsigned C) {
				if (!g.wants(rd)) return;
				std::string knobs = "k=" + std::to_string(k) + ";d="
					+ std::to_string(d) + ";R=" + std::to_string(R) + ";C="
					+ std::to_string(C);
				if (rd == reading::V) knobs += c == controller::share
					? ";ctl=K" : ";ctl=K'";
				const unsigned least = least_width(
					std::max(k * (d + 1) * R, C));
				out.push_back({ rd, c, k, d, R, C, T, knobs, least });
			};
			const unsigned slack = k * R * d / (T + 1);
			const unsigned least_C = k * R > slack ? k * R - slack : 0;
			for (reading rd : { reading::R, reading::S }) {
				add(rd, controller::share, least_C);
				if (least_C > 0) add(rd, controller::share, least_C - 1);
			}
			const unsigned share = std::max(1u, R > R * d / (T + 1)
				? R - R * d / (T + 1) : 0u);
			add(reading::V, controller::share, k * share);
			add(reading::V, controller::share, k * share - 1);
			add(reading::V, controller::less, k * share);
		}
	}
	return out;
}

char closed_form(const point& p) {
	unsigned C = p.C;
	if (p.rd == reading::V)
		C = p.k * (p.C / p.k - (p.c == controller::less ? 1 : 0));
	return closed_form_holds(p.k, p.d, p.R, C, p.T) ? 'T' : 'F';
}

// The closed form over C, the parameter of bv[n]; V over k times the share.
open_answer expected_open(const point& p, unsigned n) {
	const unsigned long long k = p.k, R = p.R, d = p.d, T = p.T;
	auto holds = [&](const param_term& C) {
		return k * R <= C || (T + 1) * k * R <= k * R * d + (T + 1) * C; };
	const param_term C = parameter_term("C", n);
	if (p.rd != reading::V) return { low_bits(n), holds(C), {} };
	param_term share = C >> static_cast<unsigned>(std::countr_zero(p.k));
	if (p.c == controller::less) share = maximum(share, 1) - 1;
	return { low_bits(n), holds(k * share), {} };
}

// Every client's backlog in [0, dR] and its last d - 1 requests; client j's
// digits from j (d) on, backlog first.
class states {
public:
	explicit states(const point& p) : p(p), radix(sizes(p)) {}
	size_t count() const { return radix.count(); }
	size_t index(const std::vector<unsigned>& x) const {
		return radix.index(x);
	}
	std::vector<unsigned> at(size_t i) const { return radix.at(i); }
	unsigned& backlog(std::vector<unsigned>& x, unsigned j) const {
		return x[j * p.d];
	}
	unsigned backlog(const std::vector<unsigned>& x, unsigned j) const {
		return x[j * p.d];
	}
	// The state after one step that adds the requests rq and the services
	// s to x, or false when a backlog leaves its range or misses its
	// deadline; `checked` says whether the step has a deadline instance.
	bool step(const std::vector<unsigned>& x, const std::vector<unsigned>& rq,
		const std::vector<unsigned>& s, bool checked,
		std::vector<unsigned>& y) const
	{
		y.assign(x.size(), 0);
		for (unsigned j = 0; j < p.k; ++j) {
			const unsigned base = j * p.d;
			if (s[j] > x[base] + rq[j]) return false;
			const unsigned b = x[base] + rq[j] - s[j];
			unsigned window = rq[j];
			for (unsigned i = 1; i < p.d; ++i) window += x[base + i];
			if (b > p.d * p.R || (checked && b > window)) return false;
			y[base] = b;
			for (unsigned i = 1; i + 1 < p.d; ++i)
				y[base + i] = x[base + i + 1];
			if (p.d > 1) y[base + p.d - 1] = rq[j];
		}
		return true;
	}
private:
	static mixed_radix sizes(const point& p) {
		std::vector<unsigned> out;
		for (unsigned j = 0; j < p.k; ++j) {
			out.push_back(p.d * p.R + 1);
			for (unsigned i = 1; i < p.d; ++i) out.push_back(p.R + 1);
		}
		return mixed_radix(std::move(out));
	}
	const point& p;
	const mixed_radix radix;
};

// Calls `next` on each service vector within the capacity that serves at
// most what each client holds, until it returns true; says whether it did.
bool some_service(const point& p, const states& S,
	const std::vector<unsigned>& x, const std::vector<unsigned>& rq,
	const std::function<bool(const std::vector<unsigned>&)>& next)
{
	std::vector<unsigned> s(p.k);
	std::function<bool(unsigned, unsigned)> client = [&](unsigned j,
		unsigned left)
	{
		if (j == p.k) return next(s);
		const unsigned most = std::min(left, S.backlog(x, j) + rq[j]);
		for (s[j] = 0; s[j] <= most; ++s[j])
			if (client(j + 1, left - s[j])) return true;
		return false;
	};
	return client(0, p.C);
}

// The step before step 0: no backlog, and requests no checked deadline reads.
std::vector<unsigned> empty_state(const point& p) {
	return std::vector<unsigned>(p.k * p.d, 0);
}

bool reference_r(const point& p) {
	const states S(p);
	const mixed_radix requests(std::vector<unsigned>(p.k, p.R + 1));
	std::vector<char> wins(S.count(), 1), before(S.count());
	std::vector<unsigned> y;
	// wins[x]: from the state x after step t, the services can keep every
	// deadline up to T, whatever the requests.
	for (unsigned t = p.T + 1; t-- > 0;) {
		const bool checked = t + 1 >= p.d;
		for (size_t s = 0; s < S.count(); ++s) {
			const std::vector<unsigned> x = S.at(s);
			bool every = true;
			for (size_t a = 0; a < requests.count() && every; ++a)
				every = some_service(p, S, x, requests.at(a),
					[&](const std::vector<unsigned>& sv) {
						return S.step(x, requests.at(a), sv, checked, y)
							&& wins[S.index(y)];
					});
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[S.index(empty_state(p))] != 0;
}

bool reference_s(const point& p) {
	const states S(p);
	const std::vector<unsigned> rq(p.k, p.R);
	std::vector<char> reached(S.count(), 0), next(S.count());
	reached[S.index(empty_state(p))] = 1;
	std::vector<unsigned> y;
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = S.at(s);
			some_service(p, S, x, rq, [&](const std::vector<unsigned>& sv) {
				if (S.step(x, rq, sv, t + 1 >= p.d, y)) {
					next[S.index(y)] = 1;
					any = true;
				}
				return false;
			});
		}
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool reference_v(const point& p) {
	const states S(p);
	const mixed_radix requests(std::vector<unsigned>(p.k, p.R + 1));
	// K' never shares less than 0, which only a parametric C below k asks.
	const unsigned share = p.c == controller::less
		? std::max(p.C / p.k, 1u) - 1 : p.C / p.k;
	std::vector<char> reached(S.count(), 0), next(S.count());
	reached[S.index(empty_state(p))] = 1;
	std::vector<unsigned> y, sv(p.k);
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < S.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = S.at(s);
			for (size_t a = 0; a < requests.count(); ++a) {
				const std::vector<unsigned> rq = requests.at(a);
				unsigned total = 0;
				for (unsigned j = 0; j < p.k; ++j) {
					sv[j] = std::min(S.backlog(x, j) + rq[j], share);
					total += sv[j];
				}
				if (total > p.C || !S.step(x, rq, sv, t + 1 >= p.d, y))
					return false;
				next[S.index(y)] = 1;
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
	const unsigned k = p.k, d = p.d, R = p.R, C = p.C;
	const bool less = p.c == controller::less;
	program prog(n);
	std::vector<stream_id> q, s, b;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		q.push_back(prog.input("q" + id));
		s.push_back(prog.output("s" + id));
		b.push_back(prog.output("b" + id));
	}
	const stream_id cap = p.open ? prog.free_parameter("C") : 0;
	auto capacity = [=](instance_writer& w) {
		return p.open ? w.at(cap, 0) : w.constant(C); };
	// The controller's share of the capacity.
	auto share = [=](instance_writer& w) {
		if (!p.open) return w.constant(C / k - (less ? 1 : 0));
		std::string x = w.at(cap, 0);
		if (k > 1) x = "(" + x + " >> " + w.constant(static_cast<unsigned>(
			std::countr_zero(k))) + ")";
		return less ? "(max(" + x + ", " + w.constant(1) + ") - "
			+ w.constant(1) + ")" : x;
	};
	auto request = [=](instance_writer& w, unsigned j, unsigned back) {
		return "min(" + w.at(q[j - 1], back) + ", " + w.constant(R) + ")";
	};
	const rule_body start = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " + " + w.at(s[j - 1], 0)
				+ " = " + request(w, j, 0) + ")"; });
	};
	const rule_body flow = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " + " + w.at(s[j - 1], 0)
				+ " = " + w.at(b[j - 1], 1) + " + " + request(w, j, 0)
				+ ")"; });
	};
	prog.at_step(0, start);
	prog.at_step(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(s[j - 1], 0) + " <= " + request(w, j, 0)
				+ ")"; });
	});
	prog.always(1, flow);
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(s[j - 1], 0) + " <= " + w.at(b[j - 1], 1)
				+ " + " + request(w, j, 0) + ")"; });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " + ", [&](unsigned j) {
			return w.at(s[j - 1], 0); }) + " <= " + capacity(w);
	});
	prog.always(d - 1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " <= " + join(d, " + ",
				[&](unsigned i) { return request(w, j, d - i); }) + ")"; });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(q[j - 1], 0) + " = " + w.constant(R) + ")"; });
	}, part_of::scenario);
	prog.at_step(0, start, part_of::controller);
	prog.always(1, flow, part_of::controller);
	prog.at_step(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(s[j - 1], 0) + " = min(" + request(w, j, 0)
				+ ", " + share(w) + "))"; });
	}, part_of::controller);
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(s[j - 1], 0) + " = min(" + w.at(b[j - 1], 1)
				+ " + " + request(w, j, 0) + ", " + share(w) + "))"; });
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_b1(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "B1", "C", points(g), expected_open, build);
	return at_widths(g, "B1", points(g), closed_form, build);
}

std::vector<validation> validate_b1(const grid& g) {
	if (g.parametric) return validate_open(g, "C", points(g), expected_open,
		[](point p, unsigned long long C) {
			p.C = static_cast<unsigned>(C);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
