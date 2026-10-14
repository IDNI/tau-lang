// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family M0, ledger core: accounts 0..k-1 with the balances bal_j, and m
// transactions per block, applied in order. Transaction i: inputs the sender
// fr_i, the receiver to_i and the request r_i; output the amount a_i.
// b_j^i is account j's balance after transaction i: bal_j[t-1] for i = 0,
// bal_j[t] for i = m, an output of its own in between:
//   bal_j[0] = init_j = j + 1
//   always (fr_i = j && to_i != j) -> b_j^i + a_i = b_j^(i-1)
//   always (to_i = j && fr_i != j) -> b_j^i = b_j^(i-1) + a_i
//   always ((fr_i = j && to_i = j) || (fr_i != j && to_i != j))
//          -> b_j^i = b_j^(i-1)
//   always ((fr_i >= k || to_i >= k) -> a_i = 0) && a_i <= r_i
//   always fr_i = j -> a_i <= b_j^(i-1)                       (no overdraft)
// Blocks run at steps 1..T. No overdraft keeps every balance within the
// supply S = k (k + 1) / 2, so no sum wraps.
//   R  with a policy. "In full when covered, else nothing",
//        (fr_i = j && to_i < k) -> ((r_i <= b_j^(i-1) -> a_i = r_i)
//                                   && (r_i > b_j^(i-1) -> a_i = 0)),
//      keeps every rule: T. "Always in full",
//      (fr_i < k && to_i < k) -> a_i = r_i, overdraws on a request above
//      the sender's balance: F.
//   S  bal_j[T] = init_(j+1 mod k), the balances shifted: T iff T m >= k - 1.
//      Accounts 0..k-2 gain 1 and account k-1 loses k - 1, so no proper
//      subset of the accounts keeps its sum: the transfers of a nonzero
//      amount connect all k accounts, k - 1 of them at least, and account
//      k-1 can make them one by one.
//   V  the transitions and K, "in full when covered, else nothing" and
//      a_i = 0 at an index from k up, imply the rules and the conservation
//      bal_0[t] + ... + bal_(k-1)[t] = S: T. K' credits the receiver r_i
//      instead of a_i, so a refused request still credits: F.
// The width holds a request above the supply: S + 1 < 2^n.
//
// The reference model plays the balances over plain integers, an index k
// standing for every index from k up and a request S + 1 for every request
// above the supply: R by backward induction, S by search, V by simulating
// the controller on every request sequence.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <functional>
#include <numeric>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

enum class policy { covered, full };      // R
enum class controller { debit, credit };  // K and K'

struct point {
	reading rd;
	policy pol;            // R only
	controller c;          // V only
	unsigned k, m;
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
};

unsigned supply(unsigned k) { return k * (k + 1) / 2; }

std::vector<unsigned> initial(unsigned k) {
	std::vector<unsigned> x(k);
	std::iota(x.begin(), x.end(), 1u);
	return x;
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 2, 3 }, { 2, 3, 4 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	if (std::ranges::count_if(ks, [](unsigned k) { return k < 2; }))
		throw std::invalid_argument("family M0 needs k >= 2");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family M0 needs T >= 1");

	std::vector<point> out;
	for (unsigned k : ks) {
		// More accounts keep fewer transactions per block, where the
		// reference model stays small.
		const auto ms = g.values("m", { 1, 2 }, k < 3
			? std::vector<unsigned>{ 1, 2, 3 } : k < 4
			? std::vector<unsigned>{ 1, 2 } : std::vector<unsigned>{ 1 });
		if (std::ranges::count(ms, 0u))
			throw std::invalid_argument("family M0 needs m >= 1");
		for (unsigned m : ms) for (unsigned T : steps) {
			auto add = [&](reading rd, policy pol, controller c) {
				if (!g.wants(rd)) return;
				std::string knobs = "k=" + std::to_string(k) + ";m="
					+ std::to_string(m);
				if (rd == reading::R) knobs += pol == policy::covered
					? ";policy=covered" : ";policy=full";
				if (rd == reading::V) knobs += c == controller::debit
					? ";ctl=K" : ";ctl=K'";
				out.push_back({ rd, pol, c, k, m, T, knobs,
					least_width(supply(k) + 1) });
			};
			add(reading::R, policy::covered, controller::debit);
			add(reading::R, policy::full, controller::debit);
			add(reading::S, policy::covered, controller::debit);
			add(reading::V, policy::covered, controller::debit);
			add(reading::V, policy::covered, controller::credit);
		}
	}
	return out;
}

char closed_form(const point& p) {
	bool holds = false;
	switch (p.rd) {
	case reading::R: holds = p.pol == policy::covered; break;
	case reading::S: holds = p.T * p.m + 1 >= p.k; break;
	case reading::V: holds = p.c == controller::debit; break;
	}
	return holds ? 'T' : 'F';
}

struct request { unsigned fr, to, r; };

// Whether the amount a keeps the rules for q against the balances x, in R
// also the policy.
bool keeps(const point& p, const std::vector<unsigned>& x, const request& q,
	unsigned a)
{
	const bool valid = q.fr < p.k && q.to < p.k;
	if (a > q.r || (!valid && a != 0) || (q.fr < p.k && a > x[q.fr]))
		return false;
	if (p.rd != reading::R || !valid) return true;
	if (p.pol == policy::full) return a == q.r;
	return a == (q.r <= x[q.fr] ? q.r : 0);
}

// The balances after q takes a from its sender and gives `credit` to its
// receiver; the sender holds a at least.
std::vector<unsigned> moved(const point& p, std::vector<unsigned> x,
	const request& q, unsigned a, unsigned credit)
{
	if (q.fr < p.k && q.to != q.fr) x[q.fr] -= a;
	if (q.to < p.k && q.fr != q.to) x[q.to] += credit;
	return x;
}

mixed_radix balance_space(const point& p) {
	return mixed_radix(std::vector<unsigned>(p.k, supply(p.k) + 1));
}

// A block's requests, transaction i at the digits 3i..3i+2.
mixed_radix block_space(const point& p) {
	std::vector<unsigned> sizes;
	for (unsigned i = 0; i < p.m; ++i)
		sizes.insert(sizes.end(), { p.k + 1, p.k + 1, supply(p.k) + 2 });
	return mixed_radix(std::move(sizes));
}

request request_at(const std::vector<unsigned>& digits, unsigned i) {
	return { digits[3 * i], digits[3 * i + 1], digits[3 * i + 2] };
}

unsigned total(const std::vector<unsigned>& x) {
	return std::accumulate(x.begin(), x.end(), 0u);
}

bool reference_r(const point& p) {
	const unsigned S = supply(p.k);
	const mixed_radix X = balance_space(p);
	const mixed_radix block = block_space(p);
	std::vector<char> wins(X.count(), 1), before(X.count());
	std::vector<unsigned> digits(3 * p.m, 0);
	// Some amounts for the block's requests from transaction i on, against
	// the balances x, end in a winning state.
	std::function<bool(unsigned, const std::vector<unsigned>&)> amounts =
		[&](unsigned i, const std::vector<unsigned>& x)
	{
		if (i == p.m) return wins[X.index(x)] != 0;
		const request q = request_at(digits, i);
		for (unsigned a = 0; a <= std::min(q.r, S); ++a)
			if (keeps(p, x, q, a) && amounts(i + 1, moved(p, x, q, a, a)))
				return true;
		return false;
	};
	// wins[x]: from the balances x after block t, the amounts can keep every
	// rule up to T, whatever the requests. Only the balances summing to S
	// are ever reached.
	for (unsigned t = p.T; t > 0; --t) {
		for (size_t s = 0; s < X.count(); ++s) {
			const std::vector<unsigned> x = X.at(s);
			bool every = total(x) == S;
			std::ranges::fill(digits, 0);
			if (every) do every = amounts(0, x);
				while (every && block.next(digits));
			before[s] = every;
		}
		std::swap(wins, before);
	}
	return wins[X.index(initial(p.k))] != 0;
}

bool reference_s(const point& p) {
	const unsigned k = p.k, S = supply(k);
	const mixed_radix X = balance_space(p);
	std::vector<char> reached(X.count(), 0), next(X.count());
	reached[X.index(initial(k))] = 1;
	// The request is free in S, and r = a meets a <= r.
	for (unsigned i = 0; i < p.T * p.m; ++i) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < X.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = X.at(s);
			for (unsigned fr = 0; fr <= k; ++fr)
				for (unsigned to = 0; to <= k; ++to)
					for (unsigned a = 0; a <= S; ++a) {
						const request q{ fr, to, a };
						if (keeps(p, x, q, a))
							next[X.index(moved(p, x, q, a, a))] = 1;
					}
		}
		std::swap(reached, next);
	}
	std::vector<unsigned> target = initial(k);
	std::ranges::rotate(target, target.begin() + 1);
	return reached[X.index(target)] != 0;
}

bool reference_v(const point& p) {
	const mixed_radix X = balance_space(p);
	const mixed_radix block = block_space(p);
	std::vector<char> reached(X.count(), 0), next(X.count());
	reached[X.index(initial(p.k))] = 1;
	std::vector<unsigned> digits(3 * p.m, 0);
	for (unsigned t = 1; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		for (size_t s = 0; s < X.count(); ++s) {
			if (!reached[s]) continue;
			const std::vector<unsigned> x = X.at(s);
			do {
				std::vector<unsigned> y = x;
				for (unsigned i = 0; i < p.m; ++i) {
					const request q = request_at(digits, i);
					const unsigned a = q.fr < p.k && q.to < p.k
						&& q.r <= y[q.fr] ? q.r : 0;
					if (!keeps(p, y, q, a)) return false;
					std::vector<unsigned> debited = moved(p, y, q, a, a);
					// Transitions that agree with the specification's keep
					// the supply, so the conservation holds once they do.
					if (p.c == controller::credit
						&& moved(p, y, q, a, q.r) != debited) return false;
					y = std::move(debited);
				}
				next[X.index(y)] = 1;
			} while (block.next(digits));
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
	const unsigned k = p.k, m = p.m, S = supply(k);
	program prog(n);
	std::vector<stream_id> fr, to, r, a;
	for (unsigned i = 1; i <= m; ++i) {
		const std::string id = std::to_string(i);
		fr.push_back(prog.input("fr" + id));
		to.push_back(prog.input("to" + id));
		r.push_back(prog.input("r" + id));
		a.push_back(prog.output("a" + id));
	}
	// bal[j] at the block's end; mid[j][i - 1] after transaction i < m.
	std::vector<stream_id> bal;
	std::vector<std::vector<stream_id>> mid(k);
	for (unsigned j = 0; j < k; ++j) {
		const std::string id = std::to_string(j);
		bal.push_back(prog.output("bal" + id));
		for (unsigned i = 1; i < m; ++i)
			mid[j].push_back(prog.output("bal" + id + "x" + std::to_string(i)));
	}
	// Account j's balance before and after transaction i.
	auto before = [=](instance_writer& w, unsigned j, unsigned i) {
		return i == 1 ? w.at(bal[j], 1) : w.at(mid[j][i - 2], 0); };
	auto after = [=](instance_writer& w, unsigned j, unsigned i) {
		return i == m ? w.at(bal[j], 0) : w.at(mid[j][i - 1], 0); };
	// `per(i, j)` over every transaction i and account j.
	auto each = [=](const std::function<std::string(unsigned, unsigned)>& per) {
		return join(m, " && ", [&](unsigned i) {
			return join(k, " && ", [&](unsigned j) { return per(i, j - 1); });
		});
	};
	const rule_body init = [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(bal[j - 1], 0) + " = " + w.constant(j) + ")"; });
	};
	auto transitions = [=](bool credit_request) -> rule_body {
		return [=](instance_writer& w) {
			return each([&](unsigned i, unsigned j) {
				const std::string F = w.at(fr[i - 1], 0);
				const std::string G = w.at(to[i - 1], 0);
				const std::string J = w.constant(j);
				const std::string b0 = before(w, j, i), b1 = after(w, j, i);
				const std::string credit = w.at(
					credit_request ? r[i - 1] : a[i - 1], 0);
				auto is = [&](const std::string& x, const char* op) {
					return x + " " + op + " " + J; };
				return "((" + is(F, "=") + " && " + is(G, "!=") + ") -> " + b1
					+ " + " + w.at(a[i - 1], 0) + " = " + b0 + ") && (("
					+ is(G, "=") + " && " + is(F, "!=") + ") -> " + b1 + " = "
					+ b0 + " + " + credit + ") && (((" + is(F, "=") + " && "
					+ is(G, "=") + ") || (" + is(F, "!=") + " && "
					+ is(G, "!=") + ")) -> " + b1 + " = " + b0 + ")";
			});
		};
	};
	auto invalid_index = [=](instance_writer& w, unsigned i) {
		return "((" + w.at(fr[i - 1], 0) + " >= " + w.constant(k) + " || "
			+ w.at(to[i - 1], 0) + " >= " + w.constant(k) + ") -> "
			+ w.at(a[i - 1], 0) + " = " + w.constant(0) + ")";
	};
	auto covered = [=](instance_writer& w) {
		return each([&](unsigned i, unsigned j) {
			const std::string R = w.at(r[i - 1], 0), b0 = before(w, j, i);
			const std::string A = w.at(a[i - 1], 0);
			return "((" + w.at(fr[i - 1], 0) + " = " + w.constant(j) + " && "
				+ w.at(to[i - 1], 0) + " < " + w.constant(k) + ") -> ((" + R
				+ " <= " + b0 + " -> " + A + " = " + R + ") && (" + R + " > "
				+ b0 + " -> " + A + " = " + w.constant(0) + ")))";
		});
	};
	auto in_full = [=](instance_writer& w) {
		return join(m, " && ", [&](unsigned i) {
			return "((" + w.at(fr[i - 1], 0) + " < " + w.constant(k) + " && "
				+ w.at(to[i - 1], 0) + " < " + w.constant(k) + ") -> "
				+ w.at(a[i - 1], 0) + " = " + w.at(r[i - 1], 0) + ")";
		});
	};
	prog.at_step(0, init);
	prog.always(1, transitions(false));
	// R's policy shares this part, which reads the step before.
	prog.always(1, [=](instance_writer& w) {
		std::string rules = join(m, " && ", [&](unsigned i) {
			return invalid_index(w, i) + " && (" + w.at(a[i - 1], 0) + " <= "
				+ w.at(r[i - 1], 0) + ")";
		}) + " && " + each([&](unsigned i, unsigned j) {
			return "(" + w.at(fr[i - 1], 0) + " = " + w.constant(j) + " -> "
				+ w.at(a[i - 1], 0) + " <= " + before(w, j, i) + ")";
		});
		if (p.rd == reading::R) rules += " && "
			+ (p.pol == policy::covered ? covered(w) : in_full(w));
		return rules;
	});
	if (p.rd == reading::V) prog.always(0, [=](instance_writer& w) {
		return join(k, " + ", [&](unsigned j) { return w.at(bal[j - 1], 0); })
			+ " = " + w.constant(S);
	});
	prog.at_step(p.T, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(bal[j - 1], 0) + " = "
				+ w.constant(j % k + 1) + ")"; });
	}, part_of::scenario);
	prog.at_step(0, init, part_of::controller);
	prog.always(1, transitions(p.c == controller::credit),
		part_of::controller);
	prog.always(1, [=](instance_writer& w) {
		return join(m, " && ", [&](unsigned i) {
			return invalid_index(w, i); }) + " && " + covered(w);
	}, part_of::controller);
	return prog;
}

} // namespace

std::vector<instance> family_m0(const grid& g) {
	return at_widths(g, "M0", points(g), closed_form, build);
}

std::vector<validation> validate_m0(const grid& g) {
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
