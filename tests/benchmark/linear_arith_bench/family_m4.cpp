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
// Variant `carry`: each of the 2k slots holds one limit order, buyer j's
// with the outputs pb_j (its price), qb_j (its quantity) and ob_j (what stays
// open after the block), seller i's with ps_i, qs_i and os_i. An empty slot,
// at step 0 or with nothing left open, takes the environment's new order;
// an open one ignores it:
//   pb_j[0] = bp_j[0] && qb_j[0] = min(bq_j[0], Q)
//   always (ob_j[t-1] = 0 -> pb_j[t] = bp_j[t] && qb_j[t] = min(bq_j[t], Q))
//          && (ob_j[t-1] > 0 -> pb_j[t] = pb_j[t-1] && qb_j[t] = ob_j[t-1])
//   always ob_j[t] + bf_j[t] = qb_j[t]
// and sellers alike; the block clears the slots' orders by the rules above.
// As bf_j <= qb_j, ob_j does not wrap and stays <= Q. The answers are the
// base family's:
//   R  every book clears by rationing, whatever stays open; with `whole` and
//      Q >= 2 the book without a price comes at step 0, every slot empty.
//   S  step 0 shows the base family's pinned book. With `whole` the
//      balanced one fills every order at the price k, so every block shows
//      it again; rationing clears every book.
//
// The reference model plays one block, as every block is the same game, and
// tries every price and every fill: R on every book with prices 0..2k - 1
// and quantities 0..Q, the prices it tries in the same range; S on the
// pinned book, trying the prices 0..2k + 1, each position against it. The
// variant's plays the blocks 0..T over what each slot holds open, with the
// same prices, the environment's orders confined to them as in the base:
// R by backward induction, S by search.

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
	bool carry = false;    // a slot keeps its order while it is open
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
	const auto carries = g.values("carry", { 0, 1 }, { 0, 1 });
	if (std::ranges::count(ks, 0u))
		throw std::invalid_argument("family M4 needs k >= 1");
	if (std::ranges::count(Qs, 0u))
		throw std::invalid_argument("family M4 needs Q >= 1");
	if (std::ranges::count_if(carries, [](unsigned c) { return c > 1; }))
		throw std::invalid_argument("family M4's carry is 0 or 1");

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
	// The carry variant has the base family's points, after them, so a base
	// instance keeps its index.
	const size_t base = out.size();
	if (std::ranges::count(carries, 1u)) {
		out.reserve(2 * base);
		for (size_t i = 0; i < base; ++i) {
			point p = out[i];
			p.carry = true;
			p.knobs = "carry=1;" + p.knobs;
			out.push_back(std::move(p));
		}
	}
	if (!std::ranges::count(carries, 0u))
		out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(base));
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

// Calls found(fill) for the fills that clear the book at some price below
// `prices`, until it returns true; says whether it did. At a price c every
// order but those at c has one fill clears() can accept, full or none.
template <typename Found>
bool clearings(const point& p, const book& b, unsigned prices, Found found) {
	const unsigned orders = 2 * p.k;
	std::vector<unsigned> sizes(orders), at(orders), fill(orders);
	for (unsigned c = 0; c < prices; ++c) {
		for (unsigned o = 0; o < orders; ++o)
			sizes[o] = b[2 * o] == c ? b[2 * o + 1] + 1 : 1;
		const mixed_radix choices(sizes);
		std::ranges::fill(at, 0);
		do {
			for (unsigned o = 0; o < orders; ++o) {
				const unsigned price = b[2 * o];
				const bool inside = o < p.k ? price > c : price < c;
				fill[o] = price == c ? at[o] : inside ? b[2 * o + 1] : 0;
			}
			if (clears(p, b, c, fill) && found(fill)) return true;
		} while (choices.next(at));
	}
	return false;
}

bool any_fill(const std::vector<unsigned>&) { return true; }

// The pinned book of S.
book pinned(const point& p) {
	const unsigned k = p.k;
	book b;
	for (unsigned j = 1; j <= k; ++j) b.insert(b.end(), { k + j, p.Q });
	for (unsigned i = 1; i <= k; ++i) b.insert(b.end(),
		{ i, p.unbalanced && i == k ? p.Q - 1 : p.Q });
	return b;
}

// The carry variant's state: per slot, buyers then sellers, 0 when it is
// empty, else 1 + (open - 1) * prices + price for the order it holds open.
std::vector<unsigned> left_open(const book& b,
	const std::vector<unsigned>& fill, unsigned prices)
{
	std::vector<unsigned> state(fill.size());
	for (size_t o = 0; o < fill.size(); ++o) {
		const unsigned open = b[2 * o + 1] - fill[o];
		state[o] = open == 0 ? 0 : 1 + (open - 1) * prices + b[2 * o];
	}
	return state;
}

// The book a block shows: each slot's open order, else the one in `fresh`.
book shown(const std::vector<unsigned>& state, book fresh, unsigned prices) {
	for (size_t o = 0; o < state.size(); ++o) if (state[o] != 0) {
		fresh[2 * o] = (state[o] - 1) % prices;
		fresh[2 * o + 1] = (state[o] - 1) / prices + 1;
	}
	return fresh;
}

bool carry_r(const point& p) {
	const unsigned orders = 2 * p.k, prices = 2 * p.k;
	std::vector<unsigned> sizes;
	for (unsigned o = 0; o < orders; ++o)
		sizes.insert(sizes.end(), { prices, p.Q + 1 });
	const mixed_radix books(sizes);
	const mixed_radix states(std::vector<unsigned>(orders,
		1 + p.Q * prices));
	// after[i]: the states the clearings of book i leave.
	std::vector<std::vector<size_t>> after(books.count());
	for (size_t i = 0; i < books.count(); ++i) {
		const book b = books.at(i);
		clearings(p, b, prices, [&](const std::vector<unsigned>& fill) {
			after[i].push_back(states.index(left_open(b, fill, prices)));
			return false;
		});
		std::ranges::sort(after[i]);
		after[i].erase(std::ranges::unique(after[i]).begin(), after[i].end());
	}
	// holds[s]: from the state s at block t, every book the environment
	// completes clears so that the run goes on to T.
	std::vector<char> holds(states.count()), goes_on(books.count());
	std::vector<unsigned> choices(2 * orders);
	for (unsigned t = p.T + 1; t-- > 0;) {
		for (size_t i = 0; i < books.count(); ++i)
			goes_on[i] = std::ranges::any_of(after[i], [&](size_t s) {
				return t == p.T || holds[s] != 0; });
		for (size_t s = 0; s < states.count(); ++s) {
			const std::vector<unsigned> state = states.at(s);
			// The environment's orders for the empty slots alone.
			for (unsigned o = 0; o < orders; ++o) {
				choices[2 * o] = state[o] == 0 ? prices : 1;
				choices[2 * o + 1] = state[o] == 0 ? p.Q + 1 : 1;
			}
			const mixed_radix fresh(choices);
			book x(2 * orders, 0);
			bool every = true;
			do every = goes_on[books.index(shown(state, x, prices))] != 0;
			while (every && fresh.next(x));
			holds[s] = every;
		}
	}
	return holds[0] != 0;
}

bool carry_s(const point& p) {
	const unsigned prices = 2 * p.k + 2;
	const book fresh = pinned(p);
	const mixed_radix states(std::vector<unsigned>(2 * p.k,
		1 + p.Q * prices));
	std::vector<char> reached(states.count(), 0), next(states.count());
	reached[0] = 1;
	for (unsigned t = 0; t <= p.T; ++t) {
		std::ranges::fill(next, 0);
		bool cleared = false;
		for (size_t s = 0; s < states.count(); ++s) {
			if (!reached[s]) continue;
			const book b = shown(states.at(s), fresh, prices);
			clearings(p, b, prices, [&](const std::vector<unsigned>& fill) {
				next[states.index(left_open(b, fill, prices))] = 1;
				cleared = true;
				return false;
			});
		}
		if (!cleared) return false;
		std::swap(reached, next);
	}
	return true;
}

char reference(const point& p) {
	const unsigned k = p.k;
	if (p.carry) return (p.rd == reading::S ? carry_s(p) : carry_r(p))
		? 'T' : 'F';
	if (p.rd == reading::S)
		return clearings(p, pinned(p), 2 * k + 2, any_fill) ? 'T' : 'F';
	std::vector<unsigned> sizes;
	for (unsigned o = 0; o < 2 * k; ++o)
		sizes.insert(sizes.end(), { 2 * k, p.Q + 1 });
	const mixed_radix books(std::move(sizes));
	book b(4 * k, 0);
	do if (!clearings(p, b, 2 * k, any_fill)) return 'F';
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
	// The orders the block clears: the environment's, or the slots'.
	std::vector<stream_id> pb = bp, qb = bq, ps = sp, qs = sq, ob, os;
	if (p.carry) {
		for (unsigned j = 1; j <= k; ++j) {
			const std::string id = std::to_string(j);
			pb[j - 1] = prog.output("pb" + id);
			qb[j - 1] = prog.output("qb" + id);
			ob.push_back(prog.output("ob" + id));
		}
		for (unsigned i = 1; i <= k; ++i) {
			const std::string id = std::to_string(i);
			ps[i - 1] = prog.output("ps" + id);
			qs[i - 1] = prog.output("qs" + id);
			os.push_back(prog.output("os" + id));
		}
	}
	auto clamped = [=](instance_writer& w, stream_id s) {
		return "min(" + w.at(s, 0) + ", " + w.constant(Q) + ")"; };
	// A slot's quantity is clamped when it takes its order.
	auto amount = [=](instance_writer& w, stream_id s) {
		return p.carry ? w.at(s, 0) : clamped(w, s); };
	// One side's orders: `above` is the comparison of an order's price with
	// c that fills it in full, `below` the one that leaves it empty.
	auto side = [=](instance_writer& w, const std::vector<stream_id>& price,
		const std::vector<stream_id>& quantity,
		const std::vector<stream_id>& fill, const char* above,
		const char* below)
	{
		return join(k, " && ", [&](unsigned o) {
			const std::string x = w.at(fill[o - 1], 0);
			const std::string q = amount(w, quantity[o - 1]);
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
		return side(w, pb, qb, bf, ">", "<") + " && "
			+ side(w, ps, qs, sf, "<", ">");
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " + ", [&](unsigned j) { return w.at(bf[j - 1], 0); })
			+ " = " + join(k, " + ", [&](unsigned i) {
				return w.at(sf[i - 1], 0); });
	});
	prog.always(0, [=](instance_writer& w) {
		return join(k, " && ", [&](unsigned j) {
			return join(k, " && ", [&](unsigned i) {
				return "(" + w.at(pb[j - 1], 0) + " >= " + w.at(ps[i - 1], 0)
					+ " -> (" + w.at(bf[j - 1], 0) + " = "
					+ amount(w, qb[j - 1]) + " || " + w.at(sf[i - 1], 0)
					+ " = " + amount(w, qs[i - 1]) + "))";
			});
		});
	});
	if (p.carry) {
		// Buyers' slots, then sellers': the environment's order, the slot's,
		// what it leaves open and its fill.
		struct slot {
			stream_id price, quantity, held_price, held, open, fill;
		};
		std::vector<slot> slots;
		for (unsigned j = 0; j < k; ++j)
			slots.push_back({ bp[j], bq[j], pb[j], qb[j], ob[j], bf[j] });
		for (unsigned i = 0; i < k; ++i)
			slots.push_back({ sp[i], sq[i], ps[i], qs[i], os[i], sf[i] });
		auto each_slot = [=](auto rule) {
			return join(2 * k, " && ", [&](unsigned o) {
				return "(" + rule(slots[o - 1]) + ")"; });
		};
		auto takes = [=](instance_writer& w, const slot& s) {
			return "(" + w.at(s.held_price, 0) + " = " + w.at(s.price, 0)
				+ ") && (" + w.at(s.held, 0) + " = " + clamped(w, s.quantity)
				+ ")";
		};
		prog.at_step(0, [=](instance_writer& w) {
			return each_slot([&](const slot& s) { return takes(w, s); });
		});
		prog.always(1, [=](instance_writer& w) {
			return each_slot([&](const slot& s) {
				const std::string left = w.at(s.open, 1);
				return "(" + left + " = " + w.constant(0) + " -> ("
					+ takes(w, s) + ")) && (" + left + " > " + w.constant(0)
					+ " -> (" + w.at(s.held_price, 0) + " = "
					+ w.at(s.held_price, 1) + " && " + w.at(s.held, 0) + " = "
					+ left + "))";
			});
		});
		prog.always(0, [=](instance_writer& w) {
			return each_slot([&](const slot& s) {
				return w.at(s.open, 0) + " + " + w.at(s.fill, 0) + " = "
					+ w.at(s.held, 0); });
		});
	}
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
