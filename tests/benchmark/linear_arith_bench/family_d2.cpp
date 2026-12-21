// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family D2, mixed bitwise and arithmetic expressions over inputs x_1..x_m:
// sums a_1 e_1 + ... + a_r e_r mod 2^n of bitwise expressions e_i, built
// from the inputs with & | ^ ', and constant coefficients a_i, a negative
// one written as a subtraction. Bit j of every e_i reads bit j of the inputs
// alone, so the sum is the sum over j of 2^j F(beta_j), beta_j the inputs'
// bits j and F(beta) = a_1 e_1(beta) + ... + a_r e_r(beta). Hence the sum is
// 0 for every input iff F(beta) = 0 mod 2^n at each of the 2^m inputs beta
// of single bits: if F(0) is not, the input 0 gives -F(0); if F(0) is and
// F(beta) is not, the input with bit 0 beta and every other bit 0 gives
// F(beta).
//
// plain = x_1 + ... + x_m. Its obfuscation obf, built for width c: r random
// bitwise expressions with random coefficients (`coef` 0: 1 to 3, 1: up to
// 2^(c-1)), then each minterm (x_1 or x_1') & ... & (x_m or x_m') with the
// coefficient that moves F to plain's value there, every coefficient mod
// 2^c into (-2^(c-1), 2^(c-1)]. Every bit of the inputs picks one minterm,
// so obf = plain mod 2^c, though not always mod 2^(c+1).
//   V  T = 0: obf(x) = plain(x), at n = c (T), at n = c + 1 (the
//      criterion), and with one coefficient perturbed at n = c, by 1 or for
//      `coef` 1 by 2^(c-1) (F). T >= 1, at n = c: accumulators
//        ao[0] = obf(x[0]) && ap[0] = plain(x[0])
//        always ao[t] = ao[t-1] + obf(x[t]) && ap[t] = ap[t-1] + plain(x[t])
//      imply ao[t] = ap[t] at every step: some step can differ iff one
//      input does, so the identity's answer.
//   S  T = 0: obf(x) != plain(x) for some x, the same three: the negation.
//   R  T = 0, at n = c: a y + obf(x) = f(x) with a = 2^v u, u odd, and
//      f = plain + 2^v h for a random sum h: some y solves it iff 2^v
//      divides f(x) - obf(x), and the low v bits of that depend on the low
//      v bits of the inputs alone. v = 0, 1, 2: T, since f - obf = 2^v h
//      mod 2^c. For v >= 1 also obf perturbed by 1: F, since f - obf is
//      then odd at an input whose bit 0 the perturbed term's expression
//      sets.
// The expected answer is the criterion's, R's by every input's low v bits.
//
// The reference model runs every input at the instance's width over plain
// integers: V and S compare the two sides, the accumulators by simulation
// from every input, R looks for a y at each input.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <random>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

struct bitwise {
	enum class kind : unsigned char { var, neg, op };
	kind k;
	unsigned var;          // var: the input's index
	char op;               // op: '&', '|' or '^'
	std::vector<bitwise> args;
};

bitwise variable(unsigned i) { return { bitwise::kind::var, i, 0, {} }; }

// push_back, since an initializer list would copy the subtrees.
bitwise negation(bitwise a) {
	bitwise out{ bitwise::kind::neg, 0, 0, {} };
	out.args.push_back(std::move(a));
	return out;
}

bitwise combine(char op, bitwise a, bitwise b) {
	bitwise out{ bitwise::kind::op, 0, op, {} };
	out.args.push_back(std::move(a));
	out.args.push_back(std::move(b));
	return out;
}

// The value of e on the words v, of the bits in `mask`. On the words whose
// bit beta is bit i of beta it is e's truth table.
unsigned long long eval(const bitwise& e,
	const std::vector<unsigned long long>& v, unsigned long long mask)
{
	switch (e.k) {
	case bitwise::kind::var: return v[e.var];
	case bitwise::kind::neg: return ~eval(e.args[0], v, mask) & mask;
	case bitwise::kind::op: {
		const unsigned long long a = eval(e.args[0], v, mask);
		const unsigned long long b = eval(e.args[1], v, mask);
		return e.op == '&' ? a & b : e.op == '|' ? a | b : a ^ b;
	}
	}
	return 0;
}

// What tells two expressions apart, written with input indices.
std::string key(const bitwise& e) {
	switch (e.k) {
	case bitwise::kind::var: return "x" + std::to_string(e.var);
	case bitwise::kind::neg: return key(e.args[0]) + "'";
	case bitwise::kind::op: return "(" + key(e.args[0]) + e.op
		+ key(e.args[1]) + ")";
	}
	return "";
}

std::string text(const bitwise& e, instance_writer& w,
	const std::vector<stream_id>& x, unsigned back)
{
	switch (e.k) {
	case bitwise::kind::var: return w.at(x[e.var], back);
	case bitwise::kind::neg: return text(e.args[0], w, x, back) + "'";
	case bitwise::kind::op: return "(" + text(e.args[0], w, x, back) + " "
		+ e.op + " " + text(e.args[1], w, x, back) + ")";
	}
	return "";
}

struct term {
	long long coef;
	bitwise e;
	std::string key;       // key(e)
};

using sum = std::vector<term>;

// The words whose bit beta is bit i of beta, for the m inputs.
std::vector<unsigned long long> truth_inputs(unsigned m) {
	std::vector<unsigned long long> v(m, 0);
	for (unsigned beta = 0; beta < 1u << m; ++beta)
		for (unsigned i = 0; i < m; ++i)
			if ((beta >> i) & 1) v[i] |= 1ull << beta;
	return v;
}

// coef mod 2^c, into (-2^(c-1), 2^(c-1)].
long long reduced(long long coef, unsigned c) {
	const long long mod = 1ll << c;
	long long r = ((coef % mod) + mod) % mod;
	return r > mod / 2 ? r - mod : r;
}

// s + coef e, an equal expression's coefficient merged, mod 2^c.
void add(sum& s, long long coef, const bitwise& e, unsigned c) {
	std::string k = key(e);
	for (auto it = s.begin(); it != s.end(); ++it) {
		if (it->key != k) continue;
		it->coef = reduced(it->coef + coef, c);
		if (it->coef == 0) s.erase(it);
		return;
	}
	if (const long long r = reduced(coef, c); r != 0)
		s.push_back({ r, e, std::move(k) });
}

// F(beta) of `lhs` minus `rhs` at every single-bit input beta, mod 2^64.
std::vector<unsigned long long> per_bit(const sum& lhs, const sum& rhs,
	unsigned m)
{
	const auto v = truth_inputs(m);
	const unsigned long long mask = low_bits(1u << m);
	std::vector<unsigned long long> F(1u << m, 0);
	auto count = [&](const sum& s, bool minus) {
		for (const term& t : s) {
			const unsigned long long tt = eval(t.e, v, mask);
			const auto coef = static_cast<unsigned long long>(t.coef);
			for (unsigned beta = 0; beta < 1u << m; ++beta)
				if ((tt >> beta) & 1) F[beta] += minus ? 0 - coef : coef;
		}
	};
	count(lhs, false);
	count(rhs, true);
	return F;
}

// The value of s at the inputs x, mod 2^n.
unsigned long long value(const sum& s,
	const std::vector<unsigned long long>& x, unsigned n)
{
	const unsigned long long mask = low_bits(n);
	unsigned long long out = 0;
	for (const term& t : s)
		out += static_cast<unsigned long long>(t.coef) * eval(t.e, x, mask);
	return out & mask;
}

bitwise random_bitwise(std::mt19937_64& rng, unsigned m, unsigned depth) {
	if (depth == 0 || rng() % 3 == 0) {
		bitwise leaf = variable(static_cast<unsigned>(rng() % m));
		return rng() % 3 == 0 ? negation(std::move(leaf)) : leaf;
	}
	const char op = "&|^"[rng() % 3];
	bitwise a = random_bitwise(rng, m, depth - 1);
	bitwise b = random_bitwise(rng, m, depth - 1);
	bitwise out = combine(op, std::move(a), std::move(b));
	return rng() % 4 == 0 ? negation(std::move(out)) : out;
}

// r random terms of the size `coef` asks for, with expressions that are not
// 0 everywhere.
sum random_sum(std::mt19937_64& rng, unsigned m, unsigned r, unsigned coef,
	unsigned c)
{
	const auto v = truth_inputs(m);
	const unsigned long long mask = low_bits(1u << m);
	const unsigned long long most = coef == 0 ? 3 : 1ull << (c - 1);
	sum s;
	for (unsigned i = 0; i < r; ++i) {
		bitwise e = random_bitwise(rng, m, 2);
		while (eval(e, v, mask) == 0) e = random_bitwise(rng, m, 2);
		const auto a = static_cast<long long>(1 + rng() % most);
		add(s, rng() % 2 ? -a : a, e, c);
	}
	return s;
}

sum plain_sum(unsigned m) {
	sum s;
	for (unsigned i = 0; i < m; ++i) {
		bitwise e = variable(i);
		std::string k = key(e);
		s.push_back({ 1, std::move(e), std::move(k) });
	}
	return s;
}

// Random terms, then each minterm with the coefficient that brings the
// sum to plain's value there, mod 2^c.
sum obfuscated(std::mt19937_64& rng, unsigned m, unsigned r, unsigned coef,
	unsigned c)
{
	sum s = random_sum(rng, m, r, coef, c);
	const auto F = per_bit(s, plain_sum(m), m);
	for (unsigned beta = 0; beta < 1u << m; ++beta) {
		bitwise minterm = variable(0);
		if (!(beta & 1)) minterm = negation(std::move(minterm));
		for (unsigned i = 1; i < m; ++i) {
			bitwise lit = variable(i);
			if (!((beta >> i) & 1)) lit = negation(std::move(lit));
			minterm = combine('&', std::move(minterm), std::move(lit));
		}
		add(s, -static_cast<long long>(F[beta]), minterm, c);
	}
	return s;
}

// s with `by` added to the coefficient of term `victim`, mod 2^c.
sum perturbed(sum s, size_t victim, long long by, unsigned c) {
	const bitwise e = s[victim].e;
	add(s, by, e, c);
	return s;
}

struct point {
	reading rd;
	unsigned m;
	sum lhs, rhs;              // V and S: obf and plain; R: obf and f
	unsigned long long a;      // R: the coefficient of y, 2^v times odd
	unsigned v;
	unsigned T;
	std::string knobs;
	unsigned least;            // the width
	bool own = true;
};

std::vector<point> points(const grid& g) {
	const auto ms = g.values("m", { 2, 3 }, { 2, 3 });
	const auto rs = g.values("terms", { 5 }, { 5, 10 });
	const auto coefs = g.values("coef", { 0, 1 }, { 0, 1 });
	const auto cs = g.values("width", { 3, 7 }, { 3, 4, 5 });
	const auto seeds = g.values("seed", { 1 }, { 1, 2 });
	const auto steps = g.values("steps", { 0, 1, 2 }, { 0, 1, 2, 3 });
	for (unsigned m : ms) if (m < 1 || m > 6) throw std::invalid_argument(
		"family D2 needs 1 <= m <= 6");
	if (std::ranges::count(rs, 0u))
		throw std::invalid_argument("family D2 needs terms >= 1");
	for (unsigned c : coefs) if (c > 1) throw std::invalid_argument(
		"family D2's coef is 0 (small) or 1 (up to 2^(n-1))");
	for (unsigned c : cs) if (c < 2 || c > 62) throw std::invalid_argument(
		"family D2 needs 2 <= n <= 62");
	const bool single = std::ranges::count(steps, 0u) > 0;

	std::vector<point> out;
	for (unsigned m : ms) for (unsigned r : rs) for (unsigned coef : coefs)
		for (unsigned c : cs) for (unsigned seed : seeds)
	{
		std::seed_seq seq{ m, r, coef, c, seed };
		std::mt19937_64 rng(seq);
		const sum obf = obfuscated(rng, m, r, coef, c);
		const sum plain = plain_sum(m);
		const size_t victim = rng() % obf.size();
		const sum off = perturbed(obf, victim,
			coef == 0 ? 1 : 1ll << (c - 1), c);
		const std::string base = "m=" + std::to_string(m) + ";terms="
			+ std::to_string(r) + ";coef=" + std::to_string(coef) + ";seed="
			+ std::to_string(seed) + ";built=" + std::to_string(c);
		auto push = [&](reading rd, const sum& lhs, const sum& rhs,
			unsigned long long a, unsigned v, unsigned T, unsigned n,
			std::string more)
		{
			if (!g.wants(rd)) return;
			out.push_back({ rd, m, lhs, rhs, a, v, T, base + ";n="
				+ std::to_string(n) + more, n });
		};
		for (unsigned T : steps) {
			push(reading::V, obf, plain, 0, 0, T, c, "");
			if (T == 0) push(reading::V, obf, plain, 0, 0, T, c + 1, "");
			push(reading::V, off, plain, 0, 0, T, c, ";perturbed");
		}
		if (!single) continue;
		push(reading::S, obf, plain, 0, 0, 0, c, "");
		push(reading::S, obf, plain, 0, 0, 0, c + 1, "");
		push(reading::S, off, plain, 0, 0, 0, c, ";perturbed");
		for (unsigned v = 0; v <= 2 && v < c; ++v) {
			sum f = plain;
			for (const term& t : random_sum(rng, m, std::max(2u, r / 2), coef,
				c)) add(f, t.coef * (1ll << v), t.e, c);
			const unsigned long long u = 1 + 2 * (rng() % (coef == 0 ? 2
				: 1ull << (c - v - 1)));
			const unsigned long long a = (u << v) & low_bits(c);
			const std::string with_a = ";a=" + std::to_string(a);
			push(reading::R, obf, f, a, v, 0, c, with_a);
			if (v > 0) push(reading::R, perturbed(obf, victim, 1, c), f, a, v,
				0, c, with_a + ";perturbed");
		}
	}
	return out;
}

// Whether lhs = rhs at every input, mod 2^n, by the single-bit criterion.
bool identical(const point& p, unsigned n) {
	return std::ranges::all_of(per_bit(p.lhs, p.rhs, p.m),
		[&](unsigned long long F) { return (F & low_bits(n)) == 0; });
}

char closed_form(const point& p) {
	bool holds = false;
	switch (p.rd) {
	case reading::V: holds = identical(p, p.least); break;
	case reading::S: holds = !identical(p, p.least); break;
	case reading::R: {
		const unsigned v = p.v;
		const mixed_radix low(std::vector<unsigned>(p.m, 1u << v));
		std::vector<unsigned> x(p.m, 0);
		std::vector<unsigned long long> words(p.m);
		holds = true;
		do {
			for (unsigned i = 0; i < p.m; ++i) words[i] = x[i];
			holds = ((value(p.rhs, words, v) - value(p.lhs, words, v))
				& low_bits(v)) == 0;
		} while (holds && low.next(x));
		break;
	}
	}
	return holds ? 'T' : 'F';
}

char reference(const point& p) {
	const unsigned n = p.least;
	const unsigned long long mask = low_bits(n);
	const mixed_radix inputs(std::vector<unsigned>(p.m, 1u << n));
	std::vector<unsigned long long> lhs(inputs.count()), rhs(inputs.count());
	{
		std::vector<unsigned> x(p.m, 0);
		std::vector<unsigned long long> words(p.m);
		size_t i = 0;
		do {
			for (unsigned j = 0; j < p.m; ++j) words[j] = x[j];
			lhs[i] = value(p.lhs, words, n);
			rhs[i] = value(p.rhs, words, n);
			++i;
		} while (inputs.next(x));
	}
	bool holds = true;
	if (p.rd == reading::R) {
		std::vector<char> image(1ull << n, 0);
		for (unsigned long long y = 0; y <= mask; ++y)
			image[(p.a * y) & mask] = 1;
		for (size_t i = 0; i < lhs.size() && holds; ++i)
			holds = image[(rhs[i] - lhs[i]) & mask] != 0;
		return holds ? 'T' : 'F';
	}
	// The accumulators from every input: a pair that differs breaks the
	// property at once, so only equal pairs are ever reached.
	std::vector<char> reached(1ull << n, 0), next(1ull << n);
	for (size_t i = 0; i < lhs.size() && holds; ++i) {
		holds = lhs[i] == rhs[i];
		reached[lhs[i]] = 1;
	}
	for (unsigned t = 1; t <= p.T && holds; ++t) {
		std::ranges::fill(next, 0);
		for (unsigned long long acc = 0; acc <= mask && holds; ++acc) {
			if (!reached[acc]) continue;
			for (size_t i = 0; i < lhs.size() && holds; ++i) {
				holds = ((acc + lhs[i]) & mask) == ((acc + rhs[i]) & mask);
				next[(acc + lhs[i]) & mask] = 1;
			}
		}
		std::swap(reached, next);
	}
	return (p.rd == reading::S ? !holds : holds) ? 'T' : 'F';
}

std::string written(const sum& s, instance_writer& w,
	const std::vector<stream_id>& x, unsigned back)
{
	std::string out;
	for (bool positive : { true, false })
		for (const term& t : s) {
			if ((t.coef > 0) != positive) continue;
			const auto size = static_cast<unsigned long long>(
				positive ? t.coef : -t.coef);
			const std::string e = text(t.e, w, x, back);
			const std::string part = size == 1 ? e
				: "(" + w.constant(size) + " * " + e + ")";
			out += out.empty() ? (positive ? part : w.constant(0) + " - "
				+ part) : (positive ? " + " : " - ") + part;
		}
	return "(" + (out.empty() ? w.constant(0) : out) + ")";
}

program build(const point& p, unsigned n) {
	program prog(n);
	std::vector<stream_id> x;
	for (unsigned i = 1; i <= p.m; ++i)
		x.push_back(prog.input("x" + std::to_string(i)));
	if (p.rd == reading::R) {
		const stream_id y = prog.output("y");
		prog.always(0, [=](instance_writer& w) {
			const std::string ay = p.a == 1 ? w.at(y, 0)
				: "(" + w.constant(p.a) + " * " + w.at(y, 0) + ")";
			return ay + " + " + written(p.lhs, w, x, 0) + " = "
				+ written(p.rhs, w, x, 0);
		});
		return prog;
	}
	if (p.T == 0) {
		prog.always(0, [=](instance_writer& w) {
			return written(p.lhs, w, x, 0) + (p.rd == reading::S ? " != "
				: " = ") + written(p.rhs, w, x, 0);
		});
		return prog;
	}
	const stream_id ao = prog.output("ao");
	const stream_id ap = prog.output("ap");
	prog.at_step(0, [=](instance_writer& w) {
		return "(" + w.at(ao, 0) + " = " + written(p.lhs, w, x, 0) + ") && ("
			+ w.at(ap, 0) + " = " + written(p.rhs, w, x, 0) + ")";
	}, part_of::controller);
	prog.always(1, [=](instance_writer& w) {
		return "(" + w.at(ao, 0) + " = " + w.at(ao, 1) + " + "
			+ written(p.lhs, w, x, 0) + ") && (" + w.at(ap, 0) + " = "
			+ w.at(ap, 1) + " + " + written(p.rhs, w, x, 0) + ")";
	}, part_of::controller);
	prog.always(0, [=](instance_writer& w) {
		return w.at(ao, 0) + " = " + w.at(ap, 0); });
	return prog;
}

} // namespace

std::vector<instance> family_d2(const grid& g) {
	return at_widths(g, "D2", points(g), closed_form, build);
}

std::vector<validation> validate_d2(const grid& g) {
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
