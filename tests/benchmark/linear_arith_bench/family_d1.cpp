// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family D1, signal processing: filters over an input x, each given by its
// defining equations and a property, five sub-families (knob `sub`, 1 to 5
// for a to e). The property is compared from the first step where both of
// its sides are defined.
//   a  moving sum of D samples, direct y and recursive z with lag L = D (K)
//      or D - 1 (K'), z filling its window first:
//        always y[t] = x[t-D+1] + ... + x[t]
//        z[0] = x[0];  z[t] = z[t-1] + x[t] at each step 1 <= t < L
//        always z[t] = z[t-1] + x[t] - x[t-L]
//      y[t] = z[t] from step D - 1. K: T at every width. K' drops x[0]
//      already at step D - 1: F.
//   b  CIC: N integrators, then N combs of lag D, a power of two, over a
//      b-bit input; integrators and combs of width w, the output y narrowed
//      to o = b + N log2 D bits:
//        always i_1[t] = i_1[t-1] + x[t]
//        always i_j[t] = i_j[t-1] + i_{j-1}[t]
//        c_1[t] = i_N[t] - i_N[t-D] from step D
//        c_j[t] = c_{j-1}[t] - c_{j-1}[t-D] from step jD
//        y[t] = c_N[t] from step ND
//      y[t] = sum of c_m x[t-m] from step ND, c_m the coefficients of
//      (1 + z + ... + z^(D-1))^N. The integrators start anywhere: the N
//      combs cancel the start. T iff w >= o: the sum stays below 2^o, while
//      with w < o some input sequence takes it past 2^w.
//   c  smoothing, M = 2^k + 1:
//        y[0] = min(x[0], M)
//        always y[t] = y[t-1] - (y[t-1] >> k) + (min(x[t], M) >> k)
//      y[t] <= M from step 0. K: T at every width, since y - (y >> k) grows
//      with y. K' decays by y >> (k + 1): from y[0] = M,
//      y[1] = M - (M >> (k + 1)) + (M >> k) > M, F once T >= 1.
//   d  Fletcher: a[0] = x[0] && b[0] = a[0]
//        always a[t] = a[t-1] + x[t];  always b[t] = b[t-1] + a[t]
//      b[T] = (T + 1) x[0] + T x[1] + ... + 1 x[T], each coefficient mod
//      2^n. K: T at every width. K' has the coefficient of x[T/2] one
//      higher: F.
//   e  bit growth over b-bit samples, m = 2^b - 1:
//        always y[t] = (x[t-D+1] & m) + ... + (x[t] & m)
//      y[t] >= x[t] & m from step D - 1. T iff D m < 2^n: below that no sum
//      wraps; from there the other samples can sum to 2^n - m beside a last
//      one of m, and y wraps to 0.
// Readings, from V's answer:
//   R  the definitions and the property: the outputs follow the inputs and
//      b's integrator starts precede every input b reads, so V's answer.
//   S  the definitions and a mismatch at some compared step: V's negation.
//   V  the definitions imply the property.
// a, c and d sit at their least width and 8. b and e decide on the width:
// b at w = o - 1, o and o + 1, e at the least n with D m < 2^n and one less.
//
// The reference model runs every input sequence, and in b every start of
// the integrators, over plain integers mod 2^n at the point's width, and
// checks the property at each compared step. e's inputs run over x & m,
// which is all the program reads of them.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

enum class sub { a = 1, b, c, d, e };

struct point {
	reading rd;
	sub s;
	bool faulty;           // K' of a, c and d
	unsigned D, N, b, k;
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width; with `own` the width, in b w
	bool own;
};

unsigned log2_of(unsigned D) {
	unsigned l = 0;
	while ((1u << l) < D) ++l;
	return l;
}

unsigned output_width(const point& p) {
	return p.b + p.N * log2_of(p.D);
}

// The coefficients of (1 + z + ... + z^(D-1))^N, lowest power first.
std::vector<unsigned long long> cic_coefficients(unsigned N, unsigned D) {
	std::vector<unsigned long long> c{ 1 };
	for (unsigned i = 0; i < N; ++i) {
		std::vector<unsigned long long> next(c.size() + D - 1, 0);
		for (size_t j = 0; j < c.size(); ++j)
			for (unsigned m = 0; m < D; ++m) next[j + m] += c[j];
		c = std::move(next);
	}
	return c;
}

// The step the property is first compared at.
unsigned first_step(const point& p) {
	switch (p.s) {
	case sub::a: case sub::e: return p.D - 1;
	case sub::b: return p.N * p.D;
	case sub::c: return 0;
	case sub::d: return p.T;
	}
	return 0;
}

std::vector<point> points(const grid& g) {
	const auto subs = g.values("sub", { 1, 2, 3, 4, 5 }, { 1, 2, 3, 4, 5 });
	const auto steps = g.values("steps", { 1, 2, 3 }, { 1, 2, 3, 4, 5, 6 });
	for (unsigned s : subs) if (s < 1 || s > 5) throw std::invalid_argument(
		"family D1's sub is 1 to 5, for a to e");

	std::vector<point> out;
	size_t skipped = 0;
	auto add = [&](sub s, bool faulty, unsigned D, unsigned N, unsigned b,
		unsigned k, unsigned T, unsigned least, bool own)
	{
		for (reading rd : { reading::R, reading::S, reading::V }) {
			if (!g.wants(rd)) continue;
			point p{ rd, s, faulty, D, N, b, k, T, "", least, own };
			if (T < first_step(p)) { ++skipped; continue; }
			std::string knobs = "sub=";
			knobs += static_cast<char>('a' + static_cast<int>(s) - 1);
			switch (s) {
			case sub::a: knobs += ";D=" + std::to_string(D); break;
			case sub::b: knobs += ";N=" + std::to_string(N) + ";D="
				+ std::to_string(D) + ";b=" + std::to_string(b) + ";w="
				+ std::to_string(least); break;
			case sub::c: knobs += ";k=" + std::to_string(k) + ";M="
				+ std::to_string((1u << k) + 1); break;
			case sub::d: break;
			case sub::e: knobs += ";D=" + std::to_string(D) + ";b="
				+ std::to_string(b) + ";n=" + std::to_string(least); break;
			}
			if (s == sub::a || s == sub::c || s == sub::d)
				knobs += faulty ? ";filter=K'" : ";filter=K";
			p.knobs = std::move(knobs);
			out.push_back(std::move(p));
		}
	};
	for (unsigned si : subs) {
		const sub s = static_cast<sub>(si);
		if (s == sub::a || s == sub::e) {
			const auto Ds = g.values("D", { 2, 3 }, { 2, 3, 4 });
			if (std::ranges::count_if(Ds, [](unsigned D) { return D < 2; }))
				throw std::invalid_argument("family D1 needs D >= 2");
			for (unsigned D : Ds) {
				if (s == sub::a) {
					for (unsigned T : steps) for (bool faulty : { false, true })
						add(s, faulty, D, 0, 0, 0, T, 2, false);
					continue;
				}
				for (unsigned b : g.values("b", { 1, 2 }, { 1, 2 })) {
					if (b == 0 || b > 63) throw std::invalid_argument(
						"family D1 needs 1 <= b <= 63");
					const unsigned n = least_width(D * low_bits(b));
					for (unsigned w : g.values("width", { n - 1, n },
						{ n - 1, n }))
					{
						if (w < b) { ++skipped; continue; }
						for (unsigned T : steps)
							add(s, false, D, 0, b, 0, T, w, true);
					}
				}
			}
		}
		if (s == sub::b) for (unsigned N : g.values("N", { 1, 2 }, { 1, 2 }))
			for (unsigned D : g.values("D", { 2 }, { 2, 4 }))
				for (unsigned b : g.values("b", { 1, 2 }, { 1, 2 }))
		{
			if (N == 0) throw std::invalid_argument("family D1 needs N >= 1");
			if (D < 2 || (D & (D - 1)) != 0) throw std::invalid_argument(
				"family D1's CIC needs D a power of two");
			if (b == 0) throw std::invalid_argument("family D1 needs b >= 1");
			const unsigned first = N * D;
			// A CIC is first compared at step ND, so its horizons start there.
			const auto Ts = g.values("steps", { first }, first <= 6
				? values_from(first, 6) : std::vector<unsigned>{});
			const unsigned o = b + N * log2_of(D);
			for (unsigned w : g.values("width", { o - 1, o, o + 1 },
				{ o - 1, o, o + 1 }))
			{
				if (w == 0) { ++skipped; continue; }
				for (unsigned T : Ts) add(s, false, D, N, b, 0, T, w, true);
			}
		}
		if (s == sub::c) for (unsigned k : g.values("k", { 1, 2 }, { 1, 2 })) {
			if (k == 0 || k > 30) throw std::invalid_argument(
				"family D1 needs 1 <= k <= 30");
			const unsigned M = (1u << k) + 1;
			for (unsigned T : steps) for (bool faulty : { false, true })
				add(s, faulty, 0, 0, 0, k, T, least_width(M + (M >> k)),
					false);
		}
		if (s == sub::d) for (unsigned T : steps)
			for (bool faulty : { false, true })
				add(s, faulty, 0, 0, 0, 0, T, 2, false);
	}
	if (skipped) std::cerr << "# family D1: skipped " << skipped
		<< " points with T before the first compared step or n < b\n";
	return out;
}

// V's answer by the closed form.
bool closed_holds(const point& p) {
	switch (p.s) {
	case sub::a: case sub::d: return !p.faulty;
	case sub::b: return p.least >= output_width(p);
	case sub::c: return !p.faulty || p.T == 0;
	case sub::e: return p.D * low_bits(p.b) <= low_bits(p.least);
	}
	return false;
}

char from_v(const point& p, bool holds) {
	return (p.rd == reading::S ? !holds : holds) ? 'T' : 'F';
}

char closed_form(const point& p) {
	return from_v(p, closed_holds(p));
}

// The coefficient of x[j] in Fletcher's b[u] as the formula writes it.
unsigned long long fletcher(const point& p, unsigned u, unsigned j,
	unsigned n)
{
	return (u - j + 1 + (p.faulty && j == u / 2 ? 1 : 0)) & low_bits(n);
}

// Whether the property holds at every compared step of the run on the
// inputs x, in b from the integrator starts `start`, mod 2^n. b keeps its
// integrators and combs in `work`, N (T + 1) values each.
bool run_holds(const point& p, const std::vector<unsigned>& x,
	const std::vector<unsigned>& start, std::vector<unsigned long long>& work)
{
	const unsigned n = p.least, T = p.T;
	const unsigned long long mask = low_bits(n);
	switch (p.s) {
	case sub::a: {
		const unsigned L = p.faulty ? p.D - 1 : p.D;
		unsigned long long z = x[0];
		for (unsigned t = 0; t <= T; ++t) {
			if (t > 0) z = (z + x[t] - (t >= L ? x[t - L] : 0)) & mask;
			if (t + 1 < p.D) continue;
			unsigned long long y = 0;
			for (unsigned i = 0; i < p.D; ++i) y += x[t - i];
			if ((y & mask) != z) return false;
		}
		return true;
	}
	case sub::b: {
		const unsigned N = p.N, D = p.D;
		const unsigned long long out = low_bits(output_width(p));
		const auto c = cic_coefficients(N, D);
		// Integrator j at in(j, t), comb j at comb(j, t).
		auto in = [&](unsigned j, unsigned t) -> unsigned long long& {
			return work[j * (T + 1) + t]; };
		auto comb = [&](unsigned j, unsigned t) -> unsigned long long& {
			return work[(N + j) * (T + 1) + t]; };
		for (unsigned j = 0; j < N; ++j) in(j, 0) = start[j];
		for (unsigned t = 1; t <= T; ++t)
			for (unsigned j = 0; j < N; ++j)
				in(j, t) = (in(j, t - 1) + (j == 0 ? x[t] : in(j - 1, t)))
					& mask;
		for (unsigned j = 0; j < N; ++j)
			for (unsigned t = (j + 1) * D; t <= T; ++t) {
				const auto prev = [&](unsigned u) {
					return j == 0 ? in(N - 1, u) : comb(j - 1, u); };
				comb(j, t) = (prev(t) - prev(t - D)) & mask;
			}
		for (unsigned t = N * D; t <= T; ++t) {
			unsigned long long sum = 0;
			for (size_t m = 0; m < c.size(); ++m) sum += c[m] * x[t - m];
			if ((comb(N - 1, t) & out) != (sum & out)) return false;
		}
		return true;
	}
	case sub::c: {
		const unsigned long long M = (1u << p.k) + 1;
		const unsigned decay = p.faulty ? p.k + 1 : p.k;
		unsigned long long y = std::min<unsigned long long>(x[0], M);
		for (unsigned t = 0; t <= T; ++t) {
			if (t > 0) y = (y - (y >> decay)
				+ (std::min<unsigned long long>(x[t], M) >> p.k)) & mask;
			if (y > M) return false;
		}
		return true;
	}
	case sub::d: {
		unsigned long long a = x[0], b = x[0], sum = 0;
		for (unsigned t = 1; t <= T; ++t) {
			a = (a + x[t]) & mask;
			b = (b + a) & mask;
		}
		for (unsigned j = 0; j <= T; ++j) sum += fletcher(p, T, j, n) * x[j];
		return b == (sum & mask);
	}
	case sub::e:
		for (unsigned t = p.D - 1; t <= T; ++t) {
			unsigned long long y = 0;
			for (unsigned i = 0; i < p.D; ++i) y += x[t - i];
			if ((y & mask) < x[t]) return false;
		}
		return true;
	}
	return false;
}

char reference(const point& p) {
	const bool cic = p.s == sub::b;
	std::vector<unsigned> sizes(p.T + 1, cic || p.s == sub::e ? 1u << p.b
		: 1u << p.least);
	// The integrators add x from step 1 on.
	if (cic) sizes[0] = 1;
	const mixed_radix inputs(std::move(sizes));
	const mixed_radix starts(std::vector<unsigned>(cic ? p.N : 0,
		1u << p.least));
	std::vector<unsigned> x(p.T + 1), start(cic ? p.N : 0, 0);
	std::vector<unsigned long long> work(cic ? 2 * p.N * (p.T + 1) : 0);
	// every: the property holds from every start; some: from some start,
	// whatever the inputs, which R's ladder lets the outputs pick.
	bool every = true, some = false;
	do {
		std::ranges::fill(x, 0);
		bool all = true;
		do all = run_holds(p, x, start, work);
		while (all && inputs.next(x));
		every &= all;
		some |= all;
	} while (!(some && !every) && starts.next(start));
	return p.rd == reading::R ? (some ? 'T' : 'F') : from_v(p, every);
}

// `lhs op rhs`, or its negation when `fails`; op is `=`, `<=` or `>=`.
std::string compare(const std::string& lhs, const std::string& op,
	const std::string& rhs, bool fails)
{
	const char* negation = op == "=" ? "!=" : op == "<=" ? ">" : "<";
	return "(" + lhs + " " + (fails ? negation : op) + " " + rhs + ")";
}

// `body` at each of the steps first..last.
void each_step(program& prog, unsigned first, unsigned last,
	const rule_body& body, part_of where)
{
	for (unsigned t = first; t <= last; ++t) prog.at_step(t, body, where);
}

program build(const point& p, unsigned n) {
	const unsigned T = p.T;
	program prog(n);
	const part_of defs = p.rd == reading::V ? part_of::controller
		: part_of::spec;
	// The property at step T - back, or its negation.
	std::function<std::string(instance_writer&, unsigned, bool)> property;
	switch (p.s) {
	case sub::a: {
		const unsigned D = p.D, L = p.faulty ? D - 1 : D;
		const stream_id x = prog.input("x");
		const stream_id y = prog.output("y");
		const stream_id z = prog.output("z");
		prog.always(D - 1, [=](instance_writer& w) {
			return w.at(y, 0) + " = " + join(D, " + ", [&](unsigned i) {
				return w.at(x, D - i); });
		}, defs);
		prog.at_step(0, [=](instance_writer& w) {
			return w.at(z, 0) + " = " + w.at(x, 0); }, defs);
		each_step(prog, 1, std::min(L - 1, T), [=](instance_writer& w) {
			return w.at(z, 0) + " = " + w.at(z, 1) + " + " + w.at(x, 0); },
			defs);
		prog.always(L, [=](instance_writer& w) {
			return w.at(z, 0) + " = " + w.at(z, 1) + " + " + w.at(x, 0)
				+ " - " + w.at(x, L); }, defs);
		property = [=](instance_writer& w, unsigned back, bool fails) {
			return compare(w.at(y, back), "=", w.at(z, back), fails); };
		break;
	}
	case sub::b: {
		const unsigned N = p.N, D = p.D;
		const stream_id x = prog.input("x", p.b);
		std::vector<stream_id> in, comb;
		for (unsigned j = 1; j <= N; ++j)
			in.push_back(prog.output("i" + std::to_string(j)));
		for (unsigned j = 1; j <= N; ++j)
			comb.push_back(prog.output("c" + std::to_string(j)));
		const stream_id y = prog.output("y", output_width(p));
		prog.always(1, [=](instance_writer& w) {
			return join(N, " && ", [&](unsigned j) {
				return "(" + w.at(in[j - 1], 0) + " = " + w.at(in[j - 1], 1)
					+ " + " + (j == 1 ? w.at(x, 0, in[0])
						: w.at(in[j - 2], 0)) + ")"; });
		}, defs);
		for (unsigned j = 1; j <= N; ++j) {
			const stream_id before = j == 1 ? in[N - 1] : comb[j - 2];
			each_step(prog, j * D, T, [=](instance_writer& w) {
				return w.at(comb[j - 1], 0) + " = " + w.at(before, 0) + " - "
					+ w.at(before, D); }, defs);
		}
		each_step(prog, N * D, T, [=](instance_writer& w) {
			return w.at(y, 0) + " = " + w.at(comb[N - 1], 0, y); }, defs);
		const auto c = cic_coefficients(N, D);
		property = [=](instance_writer& w, unsigned back, bool fails) {
			std::string sum;
			for (unsigned m = 0; m < c.size(); ++m) {
				const std::string sample = w.at(x, back + m, y);
				if (m > 0) sum += " + ";
				sum += c[m] == 1 ? sample
					: "(" + w.constant(c[m], y) + " * " + sample + ")";
			}
			return compare(w.at(y, back), "=", sum, fails);
		};
		break;
	}
	case sub::c: {
		const unsigned k = p.k, M = (1u << k) + 1;
		const unsigned decay = p.faulty ? k + 1 : k;
		const stream_id x = prog.input("x");
		const stream_id y = prog.output("y");
		auto clamped = [=](instance_writer& w) {
			return "min(" + w.at(x, 0) + ", " + w.constant(M) + ")"; };
		prog.at_step(0, [=](instance_writer& w) {
			return w.at(y, 0) + " = " + clamped(w); }, defs);
		prog.always(1, [=](instance_writer& w) {
			return w.at(y, 0) + " = " + w.at(y, 1) + " - (" + w.at(y, 1)
				+ " >> " + w.constant(decay) + ") + (" + clamped(w) + " >> "
				+ w.constant(k) + ")"; }, defs);
		property = [=](instance_writer& w, unsigned back, bool fails) {
			return compare(w.at(y, back), "<=", w.constant(M), fails); };
		break;
	}
	case sub::d: {
		const stream_id x = prog.input("x");
		const stream_id a = prog.output("a");
		const stream_id b = prog.output("b");
		prog.at_step(0, [=](instance_writer& w) {
			return "(" + w.at(a, 0) + " = " + w.at(x, 0) + ") && ("
				+ w.at(b, 0) + " = " + w.at(a, 0) + ")"; }, defs);
		prog.always(1, [=](instance_writer& w) {
			return "(" + w.at(a, 0) + " = " + w.at(a, 1) + " + " + w.at(x, 0)
				+ ") && (" + w.at(b, 0) + " = " + w.at(b, 1) + " + "
				+ w.at(a, 0) + ")"; }, defs);
		property = [=](instance_writer& w, unsigned back, bool fails) {
			const unsigned u = T - back;
			std::string sum;
			for (unsigned j = 0; j <= u; ++j) {
				const unsigned long long c = fletcher(p, u, j, n);
				if (c == 0) continue;
				const std::string sample = w.at(x, u - j);
				if (!sum.empty()) sum += " + ";
				sum += c == 1 ? sample
					: "(" + w.constant(c) + " * " + sample + ")";
			}
			return compare(w.at(b, back), "=",
				sum.empty() ? w.constant(0) : sum, fails);
		};
		break;
	}
	case sub::e: {
		const unsigned D = p.D;
		const unsigned long long m = low_bits(p.b);
		const stream_id x = prog.input("x");
		const stream_id y = prog.output("y");
		auto masked = [=](instance_writer& w, unsigned back) {
			return "(" + w.at(x, back) + " & " + w.constant(m) + ")"; };
		prog.always(D - 1, [=](instance_writer& w) {
			return w.at(y, 0) + " = " + join(D, " + ", [&](unsigned i) {
				return masked(w, D - i); });
		}, defs);
		property = [=](instance_writer& w, unsigned back, bool fails) {
			return compare(w.at(y, back), ">=", masked(w, back), fails); };
		break;
	}
	}
	const unsigned first = first_step(p);
	if (p.rd == reading::S) prog.at_step(T, [=](instance_writer& w) {
		return join(T - first + 1, " || ", [&](unsigned i) {
			return property(w, i - 1, true); });
	}, part_of::scenario);
	else each_step(prog, first, T, [=](instance_writer& w) {
		return property(w, 0, false); }, part_of::spec);
	return prog;
}

} // namespace

std::vector<instance> family_d1(const grid& g) {
	return at_widths(g, "D1", points(g), closed_form, build);
}

std::vector<validation> validate_d1(const grid& g) {
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
