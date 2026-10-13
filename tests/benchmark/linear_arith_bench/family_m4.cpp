// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family M4, batch auction: per block, k buy orders, buyer j with the price
// bp_j and the quantity qb_j = min(bq_j[t], Q), and k sell orders, seller i
// with sp_i and qs_i = min(sq_i[t], Q), all inputs; outputs the clearing
// price c and the fills bf_j and sf_i:
//   always bf_j <= qb_j && sf_i <= qs_i
//   always (bp_j > c -> bf_j = qb_j) && (bp_j < c -> bf_j = 0)
//   always (sp_i < c -> sf_i = qs_i) && (sp_i > c -> sf_i = 0)
//   always bf_1 + ... + bf_k = sf_1 + ... + sf_k
//   always bp_j >= sp_i -> (bf_j = qb_j || sf_i = qs_i)       (every pair)
// The rule `whole` also forbids rationing at the price:
//   always (bp_j = c -> (bf_j = 0 || bf_j = qb_j))
//          && (sp_i = c -> (sf_i = 0 || sf_i = qs_i))
// Blocks share nothing. Let D(x) be the quantity bought at prices >= x,
// S(x) the quantity sold at prices <= x, and D above the largest price 0.
//   R  T for every book. Take c the least price with S(c) >= D(c + 1), the
//      orders strictly inside in full and the volume min(D(c), S(c)) on
//      either side, the orders at c sharing what the others leave. As
//      D(c + 1) <= S(c) and S(c - 1) < D(c), the volume covers the orders
//      strictly inside on both sides; an unfilled buyer and seller that
//      cross both sit at c, where the volume fills one side in full. With
//      `whole`: T iff Q <= 1. From Q = 2 a
//      buyer of 2 and a seller of 1 at one price, every other quantity 0,
//      have no price; with Q = 1 every fill is 0 or full anyway.
//   S  the book pinned: buyer j at the price k + j with Q, seller i at the
//      price i with Q, all crossing; the unbalanced book gives seller k
//      Q - 1. T, but with `whole` on the unbalanced book F iff Q >= 2: a
//      price up to k leaves the buyers' kQ against at most kQ - 1 sold, a
//      price above it sells kQ - 1, no multiple of Q.
// The width keeps every sum below 2^n, kQ < 2^n, and holds every order of
// the 2k prices and the pinned books, 2k < 2^n.
//
// The reference model plays one block, as every block is the same game, and
// tries every price and every fill: R on every book with prices 0..2k - 1
// and quantities 0..Q, the prices it tries in the same range; S on the
// pinned book, trying the prices 0..2k + 1, each position against it.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

struct point {
	reading rd;
	bool whole;            // no rationing at the price
	bool unbalanced;       // S only
	unsigned k, Q;
	unsigned T;
	std::string knobs;
	unsigned least;        // the least width
};

char closed_form(const point& p) {
	const bool holds = !p.whole || p.Q <= 1
		|| (p.rd == reading::S && !p.unbalanced);
	return holds ? 'T' : 'F';
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 1, 2 }, { 1, 2 });
	const auto Qs = g.values("Q", { 1, 2 }, { 1, 2, 3 });
	const auto steps = g.values("steps", { 0, 1 }, { 0, 1, 2 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family M4 needs k >= 1");
	if (std::ranges::count(Qs, 0u))
		throw std::invalid_argument("family M4 needs Q >= 1");

	std::vector<point> out;
	for (unsigned k : ks) for (unsigned Q : Qs) for (unsigned T : steps) {
		auto add = [&](reading rd, bool whole, bool unbalanced) {
			if (!g.wants(rd)) return;
			std::string knobs = "k=" + std::to_string(k) + ";Q="
				+ std::to_string(Q) + (whole ? ";rule=whole" : ";rule=ration");
			if (rd == reading::S) knobs += unbalanced ? ";book=unbalanced"
				: ";book=balanced";
			out.push_back({ rd, whole, unbalanced, k, Q, T, knobs,
				least_width(std::max(k * Q, 2 * k)) });
		};
		for (bool whole : { false, true }) {
			add(reading::R, whole, false);
			for (bool unbalanced : { false, true })
				add(reading::S, whole, unbalanced);
		}
	}
	return out;
}

// Buyer j's price and quantity at 2j and 2j + 1, then seller i's at
// 2(k + i) and 2(k + i) + 1, quantities after the clamp.
using book = std::vector<unsigned>;

// Whether the price c and the fills, buyers then sellers, keep every rule.
bool clears(const point& p, const book& b, unsigned c,
	const std::vector<unsigned>& fill)
{
	const unsigned k = p.k;
	unsigned bought = 0, sold = 0;
	for (unsigned o = 0; o < 2 * k; ++o) {
		const unsigned price = b[2 * o], quantity = b[2 * o + 1];
		const bool buys = o < k;
		// Inside the price: a buyer above it, a seller below it.
		const bool inside = buys ? price > c : price < c;
		const bool outside = buys ? price < c : price > c;
		const unsigned x = fill[o];
		if (x > quantity || (inside && x != quantity) || (outside && x != 0)
			|| (p.whole && price == c && x != 0 && x != quantity))
			return false;
		(buys ? bought : sold) += x;
	}
	if (bought != sold) return false;
	for (unsigned j = 0; j < k; ++j)
		for (unsigned i = k; i < 2 * k; ++i)
			if (b[2 * j] >= b[2 * i] && fill[j] != b[2 * j + 1]
				&& fill[i] != b[2 * i + 1]) return false;
	return true;
}

// Whether some price below `prices` and some fills clear the book.
bool some_clearing(const point& p, const book& b, unsigned prices) {
	std::vector<unsigned> sizes;
	for (unsigned o = 0; o < 2 * p.k; ++o) sizes.push_back(b[2 * o + 1] + 1);
	const mixed_radix fills(std::move(sizes));
	std::vector<unsigned> fill(2 * p.k, 0);
	for (unsigned c = 0; c < prices; ++c)
		do if (clears(p, b, c, fill)) return true;
		while (fills.next(fill));
	return false;
}

char reference(const point& p) {
	const unsigned k = p.k;
	if (p.rd == reading::S) {
		book b;
		for (unsigned j = 1; j <= k; ++j) b.insert(b.end(), { k + j, p.Q });
		for (unsigned i = 1; i <= k; ++i) b.insert(b.end(),
			{ i, p.unbalanced && i == k ? p.Q - 1 : p.Q });
		return some_clearing(p, b, 2 * k + 2) ? 'T' : 'F';
	}
	std::vector<unsigned> sizes;
	for (unsigned o = 0; o < 2 * k; ++o)
		sizes.insert(sizes.end(), { 2 * k, p.Q + 1 });
	const mixed_radix books(std::move(sizes));
	book b(4 * k, 0);
	do if (!some_clearing(p, b, 2 * k)) return 'F';
	while (books.next(b));
	return 'T';
}

program build(const point& p, unsigned n) {
	const unsigned k = p.k, Q = p.Q;
	program prog(n);
	std::vector<stream_id> bp, bq, sp, sq, bf, sf;
	for (unsigned j = 1; j <= k; ++j) {
		const std::string id = std::to_string(j);
		bp.push_back(prog.input("bp" + id));
		bq.push_back(prog.input("bq" + id));
	}
	for (unsigned i = 1; i <= k; ++i) {
		const std::string id = std::to_string(i);
		sp.push_back(prog.input("sp" + id));
		sq.push_back(prog.input("sq" + id));
	}
	const stream_id c = prog.output("c");
	for (unsigned j = 1; j <= k; ++j) bf.push_back(
		prog.output("bf" + std::to_string(j)));
	for (unsigned i = 1; i <= k; ++i) sf.push_back(
		prog.output("sf" + std::to_string(i)));
	auto clamped = [=](instance_writer& w, stream_id s) {
		return "min(" + w.at(s, 0) + ", " + w.constant(Q) + ")"; };
	// One side's orders: `above` is the comparison of an order's price with
	// c that fills it in full, `below` the one that leaves it empty.
	auto side = [=](instance_writer& w, const std::vector<stream_id>& price,
		const std::vector<stream_id>& quantity,
		const std::vector<stream_id>& fill, const char* above,
		const char* below)
	{
		return join(k, " && ", [&](unsigned o) {
			const std::string x = w.at(fill[o - 1], 0);
			const std::string q = clamped(w, quantity[o - 1]);
			const std::string at = w.at(price[o - 1], 0) + " ";
			std::string rules = "(" + x + " <= " + q + ") && (" + at + above
				+ " " + w.at(c, 0) + " -> " + x + " = " + q + ") && (" + at
				+ below + " " + w.at(c, 0) + " -> " + x + " = "
				+ w.constant(0) + ")";
			if (p.whole) rules += " && (" + at + "= " + w.at(c, 0) + " -> ("
				+ x + " = " + w.constant(0) + " || " + x + " = " + q + "))";
			return rules;
		});
	};
	prog.always(0, [=](instance_writer& w) {
		return side(w, bp, bq, bf, ">", "<") + " && "
			+ side(w, sp, sq, sf, "<", ">");
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " + ", [&](unsigned j) { return w.at(bf[j - 1], 0); })
			+ " = " + join(k, " + ", [&](unsigned i) {
				return w.at(sf[i - 1], 0); });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return join(k, " && ", [&](unsigned i) {
				return "(" + w.at(bp[j - 1], 0) + " >= " + w.at(sp[i - 1], 0)
					+ " -> (" + w.at(bf[j - 1], 0) + " = "
					+ clamped(w, bq[j - 1]) + " || " + w.at(sf[i - 1], 0)
					+ " = " + clamped(w, sq[i - 1]) + "))";
			});
		});
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return "(" + w.at(bp[j - 1], 0) + " = " + w.constant(k + j)
				+ ") && (" + w.at(bq[j - 1], 0) + " = " + w.constant(Q) + ")";
		}) + " && " + join(k, " && ", [&](unsigned i) {
			return "(" + w.at(sp[i - 1], 0) + " = " + w.constant(i) + ") && ("
				+ w.at(sq[i - 1], 0) + " = " + w.constant(p.unbalanced
					&& i == k ? Q - 1 : Q) + ")";
		});
	}, part_of::scenario);
	return prog;
}

} // namespace

std::vector<instance> family_m4(const grid& g) {
	return at_widths(g, "M4", points(g), closed_form, build);
}

std::vector<validation> validate_m4(const grid& g) {
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
