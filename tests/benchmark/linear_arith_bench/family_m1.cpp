// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family M1, spending caps: k accounts, each with a cap of its own on what
// leaves it, in two variants (knob `vest`). The accounts share nothing, so
// the answer is T iff every account's is.
//
// Window limit (vest 0). Account j: input q_j, its request
// rq_j = min(q_j[t], R); outputs the payment p_j and the backlog b_j:
//   b_j[0] + p_j[0] = rq_j[0] && p_j[0] <= rq_j[0]
//   always b_j[t] + p_j[t] = b_j[t-1] + rq_j[t]
//   always p_j[t] <= b_j[t-1] + rq_j[t]
//   always p_j[t-d+1] + ... + p_j[t] <= L_j                  (window limit)
//   always b_j[t] <= rq_j[t-D+1] + ... + rq_j[t]             (deadline)
// with L_j = L + j - 1, so account 1 decides. For one account with cap L:
//   R  T iff dR <= L, or T < d - 1 (no window), or at every step
//      D - 1 <= t <= T, U(t) >= (t + 1 - D) R with
//      U(t) = floor((t + 1)/d) L + min(L, ((t + 1) mod d) R).
//      With every request R, the requests up to t - D, (t + 1 - D) R, must
//      be paid by t; U(t) is the most the windows let pay by t, splitting
//      steps 0..t into the first (t + 1) mod d and floor((t + 1)/d) whole
//      windows. Paying R per step until each window starting at 0, d,
//      2d, ... holds L reaches U(t) at every t at once.
//   S  every request R: the same.
//   V  the plant and a controller. K pays at once,
//      p_j[t] = b_j[t-1] + rq_j[t] and p_j[0] = rq_j[0]: T iff dR <= L or
//      T < d - 1. K' pays at most c = floor(L/d) per step,
//      p_j[t] = min(b_j[t-1] + rq_j[t], c): T iff R <= c or
//      (T + 1)(R - c) <= DR. By step t it has paid at most (t + 1) c of
//      the requests up to t - D, which every request R makes the largest,
//      and t = T is the tightest step.
// The width keeps every sum below 2^n: (D + d) R < 2^n, since a window's
// payments are at most the backlog before it and its own requests, and
// L + k - 1 < 2^n.
//
// Vesting (vest 1), V only. Account j: input q_j; outputs the withdrawal
// w_j and the sum s_j of the withdrawals:
//   s_j[0] = w_j[0];  always s_j[t] = s_j[t-1] + w_j[t]
//   always w_j[t] <= q_j[t]
//   s_j[t] <= v_j(t) at each step t, a constant per step:
//     v_j(t) = min(rho (t - c + 1), Total_j) from the cliff c on, 0 before
// with rho = 2 and Total_j = 4 + j. K withdraws what is asked as far as it
// is vested, w_j[0] = min(q_j[0], v_j(0)) and
// w_j[t] = min(q_j[t], v_j(t) - s_j[t-1]): T. K' has the cliff a step
// early, c - 1: at step c - 1 it pays up to rho while nothing is vested,
// F iff c - 1 <= T. The width holds Total_k: Total_k < 2^n.
//
// R and S points at the least L the closed form accepts (T) and one less
// (F). V points: K at L = dR and dR - 1; K' at L = d c*, c* the least share
// the closed form accepts, and one less. Vesting: K and K' at each cliff.
//
// Parametric: the window limit's L free, from 0 to 2^n - k, where
// L + k - 1 < 2^n; vesting has no L. The closed form for every account,
// most + DR >= (t + 1) R written as a sum, at the width that keeps its sums
// from wrapping where the first disjunct fails. K' only for d a power of
// two, whose share is the shift L_j >> log2 d.
//
// The reference model plays one account at a time over plain integers. The
// window limit: the backlog, the last d - 1 payments and the last D - 1
// requests, R by backward induction over the requests 0..R, S by search
// with every request R, V by simulating the controller on every request
// sequence. Vesting: the sum withdrawn, simulating the controller on every
// request, a request above Total_j standing for every larger one.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

enum class variant { window, vesting };
enum class controller { sound, faulty };   // K and K'

constexpr unsigned rho = 2;
constexpr unsigned base_total = 4;         // Total_j = base_total + j

struct point {
	reading rd;
	variant v;
	controller c;          // V only
	unsigned k;
	unsigned d, D, R, L;   // the window limit; L unused when open
	unsigned cliff;        // vesting
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
	bool open = false;     // L is the parameter
};

// v_j(t) with the cliff c and the total `total`.
unsigned vested(unsigned c, unsigned t, unsigned total) {
	return t + 1 > c ? std::min(rho * (t + 1 - c), total) : 0;
}

bool window_holds(unsigned d, unsigned D, unsigned R, unsigned L, unsigned T)
{
	if (d * R <= L || T + 1 < d) return true;
	for (unsigned t = D - 1; t <= T; ++t) {
		const unsigned most = (t + 1) / d * L + std::min(L, (t + 1) % d * R);
		if (most + D * R < (t + 1) * R) return false;
	}
	return true;
}

char closed_form(const point& p) {
	if (p.v == variant::vesting)
		return p.c == controller::sound || p.cliff > p.T + 1 ? 'T' : 'F';
	bool holds = true;
	for (unsigned j = 0; j < p.k; ++j) {
		const unsigned L = p.L + j, c = L / p.d;
		if (p.rd != reading::V)
			holds &= window_holds(p.d, p.D, p.R, L, p.T);
		else if (p.c == controller::sound)
			holds &= p.d * p.R <= L || p.T + 1 < p.d;
		else holds &= p.R <= c || (p.T + 1) * (p.R - c) <= p.D * p.R;
	}
	return holds ? 'T' : 'F';
}

// The closed form over L, the parameter of bv[n], for every account j, whose
// cap is L + j - 1.
open_answer expected_open(const point& p, unsigned n) {
	const unsigned long long d = p.d, D = p.D, R = p.R, T = p.T;
	const param_term L = parameter_term("L", n);
	auto window = [&](const param_term& Lj) {
		std::vector<param_cond> paid;
		for (unsigned long long t = D - 1; t <= T; ++t) {
			const unsigned long long whole = (t + 1) / d;
			const unsigned long long rest = (t + 1) % d * R;
			param_term most = whole == 0 ? minimum(Lj, rest)
				: rest == 0 ? whole * Lj : whole * Lj + minimum(Lj, rest);
			paid.push_back((t + 1) * R <= std::move(most) + D * R);
		}
		return d * R <= Lj || all_of(std::move(paid));
	};
	std::vector<param_cond> accounts;
	for (unsigned j = 0; j < p.k; ++j) {
		const param_term Lj = j == 0 ? L : L + j;
		if (p.c == controller::faulty) {
			const param_term c = Lj >> static_cast<unsigned>(
				std::countr_zero(p.d));
			accounts.push_back(R <= c || (T + 1) * R <= D * R + (T + 1) * c);
		}
		else if (T + 1 < d) accounts.push_back(truth(true));
		else accounts.push_back(p.rd == reading::V ? d * R <= Lj
			: window(Lj));
	}
	return { low_bits(n) - (p.k - 1), all_of(std::move(accounts)), {} };
}

std::vector<point> points(const grid& g) {
	const auto vests = g.values("vest", { 0, 1 }, { 0, 1 });
	const auto ks = g.values("k", { 1, 2 }, { 1, 2 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count_if(vests, [](unsigned v) { return v > 1; }))
		throw std::invalid_argument("family M1's vest is 0 or 1");
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family M1 needs k >= 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family M1 needs T >= 1");

	std::vector<point> out;
	for (unsigned vest : vests) for (unsigned k : ks) {
		if (vest == 1 && g.parametric) continue;
		if (vest == 1) {
			const auto cliffs = g.values("cliff", { 1, 3 }, { 1, 2, 3, 4 });
			if (std::ranges::count(cliffs, 0u))
				throw std::invalid_argument("family M1 needs cliff >= 1");
			if (!g.wants(reading::V)) continue;
			for (unsigned cliff : cliffs) for (unsigned T : steps)
				for (controller c : { controller::sound, controller::faulty })
					out.push_back({ reading::V, variant::vesting, c, k, 0, 0,
						0, 0, cliff, T, "vest=1;k=" + std::to_string(k)
						+ ";cliff=" + std::to_string(cliff)
						+ (c == controller::sound ? ";ctl=K" : ";ctl=K'"),
						least_width(base_total + k) });
			continue;
		}
		const auto ds = g.values("d", { 1, 2 }, { 1, 2, 3 });
		const auto Ds = g.values("D", { 1, 2 }, { 1, 2, 3 });
		const auto Rs = g.values("R", { 2 }, { 1, 2 });
		if (std::ranges::count(ds, 0u) || std::ranges::count(Ds, 0u)
			|| std::ranges::count(Rs, 0u)) throw std::invalid_argument(
			"family M1 needs d, D and R >= 1");
		for (unsigned d : ds) for (unsigned D : Ds) for (unsigned R : Rs)
			for (unsigned T : steps)
		{
			if (g.parametric) {
				const std::string knobs = "vest=0;k=" + std::to_string(k)
					+ ";d=" + std::to_string(d) + ";D=" + std::to_string(D)
					+ ";R=" + std::to_string(R);
				const unsigned least = least_width((T + 1 + d + D) * R);
				auto add = [&](reading rd, controller c) {
					if (!g.wants(rd)) return;
					out.push_back({ rd, variant::window, c, k, d, D, R, 0, 0,
						T, rd != reading::V ? knobs : knobs
							+ (c == controller::sound ? ";ctl=K" : ";ctl=K'"),
						least, true });
				};
				add(reading::R, controller::sound);
				add(reading::S, controller::sound);
				add(reading::V, controller::sound);
				if (std::has_single_bit(d)) add(reading::V, controller::faulty);
				continue;
			}
			auto make = [&](reading rd, controller c, unsigned L) {
				std::string knobs = "vest=0;k=" + std::to_string(k) + ";d="
					+ std::to_string(d) + ";D=" + std::to_string(D) + ";R="
					+ std::to_string(R) + ";L=" + std::to_string(L);
				if (rd == reading::V) knobs += c == controller::sound
					? ";ctl=K" : ";ctl=K'";
				return point{ rd, variant::window, c, k, d, D, R, L, 0, T,
					knobs, least_width(std::max((D + d) * R, L + k - 1)) };
			};
			auto accepts = [](const point& p) { return closed_form(p) == 'T'; };
			for (reading rd : { reading::R, reading::S })
				if (g.wants(rd)) threshold(out, values_from(0, d * R),
					[&](unsigned L) { return make(rd, controller::sound, L); },
					accepts);
			if (!g.wants(reading::V)) continue;
			out.push_back(make(reading::V, controller::sound, d * R));
			out.push_back(make(reading::V, controller::sound, d * R - 1));
			unsigned share = 0;
			while (!accepts(make(reading::V, controller::faulty, d * share)))
				++share;
			out.push_back(make(reading::V, controller::faulty, d * share));
			if (share > 0) out.push_back(
				make(reading::V, controller::faulty, d * share - 1));
		}
	}
	return out;
}

// One account under the window limit L: its backlog, then its last d - 1
// payments and its last D - 1 requests, oldest first. The backlog stays
// within DR and a payment within (D + 1) R.
class window_account {
public:
	window_account(const point& p, unsigned L) : p(p), L(L), radix(sizes(p))
	{}
	size_t count() const { return radix.count(); }
	size_t index(const std::vector<unsigned>& x) const {
		return radix.index(x);
	}
	std::vector<unsigned> at(size_t i) const { return radix.at(i); }
	/// The state after step t from x with the request rq and the payment
	/// pay, or false when a rule breaks.
	bool step(const std::vector<unsigned>& x, unsigned t, unsigned rq,
		unsigned pay, std::vector<unsigned>& y) const
	{
		const unsigned owed = x[0] + rq;
		if (pay > owed) return false;
		unsigned paid = pay, asked = rq;
		for (unsigned i = 1; i < p.d; ++i) paid += x[i];
		for (unsigned i = 0; i + 1 < p.D; ++i) asked += x[p.d + i];
		if ((t + 1 >= p.d && paid > L) || (t + 1 >= p.D && owed - pay > asked))
			return false;
		y.assign(x.size(), 0);
		y[0] = owed - pay;
		for (unsigned i = 1; i + 1 < p.d; ++i) y[i] = x[i + 1];
		if (p.d > 1) y[p.d - 1] = pay;
		for (unsigned i = 0; i + 2 < p.D; ++i) y[p.d + i] = x[p.d + i + 1];
		if (p.D > 1) y[p.d + p.D - 2] = rq;
		return true;
	}
	/// The state before step 0: no backlog, and payments and requests no
	/// checked window reads.
	std::vector<unsigned> start() const {
		return std::vector<unsigned>(p.d + p.D - 1, 0);
	}
private:
	static mixed_radix sizes(const point& p) {
		std::vector<unsigned> out{ p.D * p.R + 1 };
		for (unsigned i = 1; i < p.d; ++i) out.push_back((p.D + 1) * p.R + 1);
		for (unsigned i = 1; i < p.D; ++i) out.push_back(p.R + 1);
		return mixed_radix(std::move(out));
	}
	const point& p;
	const unsigned L;
	const mixed_radix radix;
};

bool window_r(const point& p, unsigned L) {
	const window_account A(p, L);
	std::vector<char> wins(A.count(), 1), before(A.count());
	std::vector<unsigned> y;
	// wins[x]: from the state x before step t the payments can keep every
	// rule up to T, whatever the requests.
	for (unsigned t = p.T + 1; t-- > 0;) {
		for (size_t s = 0; s < A.count(); ++s) {
			const std::vector<unsigned> x = A.at(s);
			bool every = true;
			for (unsigned rq = 0; rq <= p.R && every; ++rq) {
				every = false;
				for (unsigned pay = 0; pay <= x[0] + rq && !every; ++pay)
					every = A.step(x, t, rq, pay, y) && wins[A.index(y)];
			}
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[A.index(A.start())] != 0;
}

bool window_s(const point& p, unsigned L) {
	const window_account A(p, L);
	std::vector<char> reached(A.count(), 0), next(A.count());
	reached[A.index(A.start())] = 1;
	std::vector<unsigned> y;
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool any = false;
		for (size_t s = 0; s < A.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = A.at(s);
			for (unsigned pay = 0; pay <= x[0] + p.R; ++pay)
				if (A.step(x, t, p.R, pay, y)) {
					next[A.index(y)] = 1;
					any = true;
				}
		}
		if (!any) return false;
		std::swap(reached, next);
	}
	return true;
}

bool window_v(const point& p, unsigned L) {
	const window_account A(p, L);
	const unsigned share = L / p.d;
	std::vector<char> reached(A.count(), 0), next(A.count());
	reached[A.index(A.start())] = 1;
	std::vector<unsigned> y;
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < A.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = A.at(s);
			for (unsigned rq = 0; rq <= p.R; ++rq) {
				const unsigned owed = x[0] + rq;
				const unsigned pay = p.c == controller::sound ? owed
					: std::min(owed, share);
				if (!A.step(x, t, rq, pay, y)) return false;
				next[A.index(y)] = 1;
			}
		}
		std::swap(reached, next);
	}
	return true;
}

bool vesting_v(const point& p, unsigned total) {
	const unsigned paid_from = p.c == controller::sound ? p.cliff
		: p.cliff - 1;
	std::vector<char> reached(total + 1, 0), next(total + 1);
	// The sum before step 0: nothing withdrawn, which s_j[0] = w_j[0] says.
	reached[0] = 1;
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (unsigned sum = 0; sum <= total; ++sum) {
			if (!reached[sum]) continue;
			for (unsigned q = 0; q <= total + 1; ++q) {
				const unsigned w = std::min(q,
					vested(paid_from, t, total) - sum);
				if (sum + w > vested(p.cliff, t, total)) return false;
				next[sum + w] = 1;
			}
		}
		std::swap(reached, next);
	}
	return true;
}

char reference(const point& p) {
	bool holds = true;
	for (unsigned j = 0; j < p.k && holds; ++j) {
		if (p.v == variant::vesting) holds = vesting_v(p, base_total + j + 1);
		else holds = p.rd == reading::R ? window_r(p, p.L + j)
			: p.rd == reading::S ? window_s(p, p.L + j)
			: window_v(p, p.L + j);
	}
	return holds ? 'T' : 'F';
}

program build_window(const point& p, unsigned n) {
	const unsigned k = p.k, d = p.d, D = p.D, R = p.R;
	program prog(n);
	std::vector<stream_id> q, pay, b;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		q.push_back(prog.input("q" + id));
		pay.push_back(prog.output("p" + id));
		b.push_back(prog.output("b" + id));
	}
	const stream_id limit = p.open ? prog.free_parameter("L") : 0;
	// Account j's cap L + j - 1.
	auto cap = [=](instance_writer& w, unsigned j) {
		if (!p.open) return w.constant(p.L + j - 1);
		return j == 1 ? w.at(limit, 0)
			: "(" + w.at(limit, 0) + " + " + w.constant(j - 1) + ")";
	};
	auto request = [=](instance_writer& w, unsigned j, unsigned back) {
		return "min(" + w.at(q[j - 1], back) + ", " + w.constant(R) + ")";
	};
	auto owed = [=](instance_writer& w, unsigned j) {
		return w.at(b[j - 1], 1) + " + " + request(w, j, 0); };
	const rule_body start = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " + " + w.at(pay[j - 1], 0)
				+ " = " + request(w, j, 0) + ")"; });
	};
	const rule_body flow = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " + " + w.at(pay[j - 1], 0)
				+ " = " + owed(w, j) + ")"; });
	};
	prog.at_step(0, start);
	prog.at_step(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(pay[j - 1], 0) + " <= " + request(w, j, 0)
				+ ")"; });
	});
	prog.always(1, flow);
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(pay[j - 1], 0) + " <= " + owed(w, j) + ")"; });
	});
	prog.always(d - 1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + join(d, " + ", [&](unsigned i) {
				return w.at(pay[j - 1], d - i); }) + " <= " + cap(w, j)
				+ ")"; });
	});
	prog.always(D - 1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(b[j - 1], 0) + " <= " + join(D, " + ",
				[&](unsigned i) { return request(w, j, D - i); }) + ")"; });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(q[j - 1], 0) + " = " + w.constant(R) + ")"; });
	}, part_of::scenario);
	const bool at_once = p.c == controller::sound;
	auto capped = [=](instance_writer& w, unsigned j, const std::string& x) {
		if (at_once) return x;
		if (!p.open) return "min(" + x + ", " + w.constant((p.L + j - 1) / d)
			+ ")";
		return "min(" + x + ", " + (d == 1 ? cap(w, j) : "(" + cap(w, j)
			+ " >> " + w.constant(static_cast<unsigned>(std::countr_zero(d)))
			+ ")") + ")";
	};
	prog.at_step(0, start, part_of::controller);
	prog.always(1, flow, part_of::controller);
	prog.at_step(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(pay[j - 1], 0) + " = "
				+ capped(w, j, request(w, j, 0)) + ")"; });
	}, part_of::controller);
	prog.always(1, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(pay[j - 1], 0) + " = "
				+ capped(w, j, owed(w, j)) + ")"; });
	}, part_of::controller);
	return prog;
}

program build_vesting(const point& p, unsigned n) {
	const unsigned k = p.k, T = p.T;
	const unsigned paid_from = p.c == controller::sound ? p.cliff
		: p.cliff - 1;
	program prog(n);
	std::vector<stream_id> q, w_out, s;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		q.push_back(prog.input("q" + id));
		w_out.push_back(prog.output("w" + id));
		s.push_back(prog.output("s" + id));
	}
	for (part_of where : { part_of::spec, part_of::controller }) {
		prog.at_step(0, [=](instance_writer& w) {
			return join(k, " && ", [&](unsigned j) {
				return "(" + w.at(s[j - 1], 0) + " = " + w.at(w_out[j - 1], 0)
					+ ")"; });
		}, where);
		prog.always(1, [=](instance_writer& w) {
			return join(k, " && ", [&](unsigned j) {
				return "(" + w.at(s[j - 1], 0) + " = " + w.at(s[j - 1], 1)
					+ " + " + w.at(w_out[j - 1], 0) + ")"; });
		}, where);
	}
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(w_out[j - 1], 0) + " <= " + w.at(q[j - 1], 0)
				+ ")"; });
	});
	for (unsigned t = 0; t <= T; ++t) {
		prog.at_step(t, [=](instance_writer& w) {
			return join(k, " && ", [&](unsigned j) {
				return "(" + w.at(s[j - 1], 0) + " <= " + w.constant(
					vested(p.cliff, t, base_total + j)) + ")"; });
		});
		prog.at_step(t, [=](instance_writer& w) {
			return join(k, " && ", [&](unsigned j) {
				const std::string vest = w.constant(
					vested(paid_from, t, base_total + j));
				return "(" + w.at(w_out[j - 1], 0) + " = min("
					+ w.at(q[j - 1], 0) + ", " + (t == 0 ? vest
						: vest + " - " + w.at(s[j - 1], 1)) + "))"; });
		}, part_of::controller);
	}
	return prog;
}

program build(const point& p, unsigned n) {
	return p.v == variant::window ? build_window(p, n) : build_vesting(p, n);
}

} // namespace

std::vector<instance> family_m1(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "M1", "L", points(g), expected_open, build);
	return at_widths(g, "M1", points(g), closed_form, build);
}

std::vector<validation> validate_m1(const grid& g) {
	if (g.parametric) return validate_open(g, "L", points(g), expected_open,
		[](point p, unsigned long long L) {
			p.L = static_cast<unsigned>(L);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
