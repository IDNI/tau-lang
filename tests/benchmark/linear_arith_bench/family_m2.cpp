// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Family M2, multisig quorum: signers 0..k-1 with the weights w_j guard two
// conflicting transactions X and Y. A block's inputs are the approval masks A
// and B, signer j approving at bit j; its outputs ex and ey are 1 when X or Y
// executes. The mask Z of the byzantine signers is an input of the next
// step, revealed after the decision:
//   always ex[t] <= 1 && ey[t] <= 1
//   always (A[t-1] & B[t-1] & Z[t]' = 0 && count(Z[t]) <= f)
//          -> (!(ex[t-1] = 1 && ey[t-1] = 1)
//              && (M & Z[t]' & A[t-1]' = 0 -> ex[t-1] = 1)
//              && (M & Z[t]' & B[t-1]' = 0 -> ey[t-1] = 1))
// with count(Z) = (Z & 1) + ((Z >> 1) & 1) + ... + ((Z >> (k-1)) & 1) and
// M = 2^k - 1: when at most f signers are byzantine and every other approves
// at most one of the two, never both execute (safety), and one every honest
// signer approved executes (liveness). Bits from k up belong to no signer;
// only the honesty rule reads them, and 0 there keeps it, so they change no
// answer. The contract K of S and V,
//   always (weight(A) >= q -> ex = 1) && (weight(A) < q -> ex = 0), B alike
// with weight(A) = w_0 (A & 1) + ... + w_(k-1) ((A >> (k-1)) & 1). Let W be
// the sum of the weights, `most` the largest min(weight(A), weight(B)) over
// A and B overlapping within some Z of at most f signers, and `live`
// = W - (the f largest weights), the least weight the honest signers have.
//   R  any contract: T iff k >= 2f + 1. Liveness binds X under some Z the
//      rules allow iff the signers outside A and those in both are at most
//      f, and Y alike.
//      These two sets cover the k signers, so both bind for some A and B iff
//      k <= 2f, and then X and Y must both execute, which breaks safety
//      under either Z. Otherwise executing what binds keeps every rule. The
//      weights play no part.
//   S  K and a double spend at some block, ex = ey = 1 under a Z that keeps
//      the honesty rule: T iff q <= most; with unit weights 2q <= k + f.
//   V  K implies the rules: T iff most < q <= live; with unit weights
//      k + f < 2q <= 2(k - f), so some q works iff k >= 3f + 1.
// `most` comes from a subset-sum table: the triples (|Z|, weight(A),
// weight(B)) some split of the signers into Z, A only, B only and neither
// reaches. The width holds the masks and every sum of weights and q:
// k <= N and 2W < 2^N.
//
// Weights: unit (knob `weights` 0), or drawn from 1..3 by `seed` (1). f
// around k/3 and k/2: floor((k-1)/3), floor((k-1)/2), and one more each. R
// points at each f, unit weights only; S at q = most and most + 1; V at
// most, most + 1, live and live + 1.
//
// Parametric: q free in S and V, over every value of bv[N], as q bounds no
// sum; the closed form in `most` and `live`, which unit weights also take,
// whereas their 2q could wrap. The variant's condition is the same.
//
// Variant `acc`: approvals accumulate over the blocks and execution is
// final. The outputs accA and accB hold the approvals so far, the rules and
// K read them for A and B, and ex and ey latch:
//   accA[0] = A[0] && accB[0] = B[0]
//   always accA[t] = accA[t-1] | A[t] && accB[t] = accB[t-1] | B[t]
//   always ex[t-1] <= ex[t] && ey[t-1] <= ey[t]
// The latch keeps an execution to the end of the run, so safety bans
// executing both over the run. The answers are the base family's:
//   R  liveness binds X at block t iff the signers outside accA[t] and those
//      in both are at most f. The masks only grow, so these signers at one
//      block and Y's at a later one still cover the k signers: one outside
//      X's approved X alone, and later it is in both or outside accB. So X
//      and Y bind over the run iff k <= 2f, at block 0 as in the base game;
//      otherwise executing what bound so far keeps every rule and the latch.
//   S  a double spend at some block is a pair of masks block 0 can show.
//   V  K reads weights of masks that only grow, so it keeps the latch, and
//      the masks of any block are a pair block 0 can show.
//
// The reference model plays every A, B and Z over the k signer bits for one
// block, as every block is the same game: R lets the decision see A and B
// and not Z, S searches, V runs the contract. The variant's plays the
// blocks 0..T over the accumulated masks, a block's approvals adding any
// signers: R by backward induction, S by search, V running K.

#include "common/program.h"
#include "families.h"
#include "support.h"

#include <algorithm>
#include <bit>
#include <numeric>
#include <random>
#include <stdexcept>

namespace la_bench {

using namespace bench;

namespace {

struct point {
	reading rd;
	unsigned k, f;
	std::vector<unsigned> w;   // signer j's weight at j
	unsigned q;                // S and V, unused when open
	unsigned T;
	std::string knobs;
	unsigned least;            // the least width
	bool open = false;         // q is the parameter
	bool acc = false;          // approvals accumulate, execution is final
};

unsigned sum_of(const std::vector<unsigned>& w) {
	return std::accumulate(w.begin(), w.end(), 0u);
}

bool unit(const std::vector<unsigned>& w) {
	return std::ranges::all_of(w, [](unsigned x) { return x == 1; });
}

// The largest min(weight(A), weight(B)) over the splits of the signers into
// Z of at most f signers, which approves both, A only, B only and neither.
unsigned most_double(const std::vector<unsigned>& w, unsigned f) {
	const unsigned W = sum_of(w), side = W + 1;
	auto at = [&](unsigned z, unsigned a, unsigned b) {
		return (static_cast<size_t>(z) * side + a) * side + b; };
	std::vector<char> seen((f + 1) * side * side, 0), next(seen.size());
	seen[at(0, 0, 0)] = 1;
	for (unsigned x : w) {
		next = seen;
		for (unsigned z = 0; z <= f; ++z)
			for (unsigned a = 0; a < side; ++a)
				for (unsigned b = 0; b < side; ++b) {
					if (!seen[at(z, a, b)]) continue;
					if (a + x < side) next[at(z, a + x, b)] = 1;
					if (b + x < side) next[at(z, a, b + x)] = 1;
					if (z < f && a + x < side && b + x < side)
						next[at(z + 1, a + x, b + x)] = 1;
				}
		std::swap(seen, next);
	}
	unsigned most = 0;
	for (unsigned z = 0; z <= f; ++z)
		for (unsigned a = 0; a < side; ++a)
			for (unsigned b = 0; b < side; ++b)
				if (seen[at(z, a, b)]) most = std::max(most, std::min(a, b));
	return most;
}

// The weight left once the f heaviest signers are byzantine.
unsigned live_weight(std::vector<unsigned> w, unsigned f) {
	std::ranges::sort(w, std::greater<>());
	const auto heavy = static_cast<std::ptrdiff_t>(std::min<size_t>(f,
		w.size()));
	return std::accumulate(w.begin() + heavy, w.end(), 0u);
}

char closed_form(const point& p) {
	bool holds = false;
	const bool u = unit(p.w);
	switch (p.rd) {
	case reading::R: holds = p.k >= 2 * p.f + 1; break;
	case reading::S:
		holds = u ? 2 * p.q <= p.k + p.f : p.q <= most_double(p.w, p.f);
		break;
	case reading::V:
		holds = u ? p.k + p.f < 2 * p.q && p.q <= p.k - p.f
			: most_double(p.w, p.f) < p.q && p.q <= live_weight(p.w, p.f);
		break;
	}
	return holds ? 'T' : 'F';
}

// The closed form over q, the parameter of bv[n].
open_answer expected_open(const point& p, unsigned n) {
	const param_term q = parameter_term("q", n);
	const unsigned most = most_double(p.w, p.f);
	if (p.rd == reading::S) return { low_bits(n), q <= most, {} };
	return { low_bits(n), most < q && q <= live_weight(p.w, p.f), {} };
}

std::vector<point> points(const grid& g) {
	const auto ks = g.values("k", { 3, 4 }, { 3, 4, 5, 6 });
	const auto kinds = g.values("weights", { 0, 1 }, { 0, 1 });
	const auto seeds = g.values("seed", { 1 }, { 1, 2 });
	const auto steps = g.values("steps", { 1, 2 }, { 1, 2, 3 });
	const auto accs = g.values("acc", { 0, 1 }, { 0, 1 });
	if (std::ranges::count_if(ks, [](unsigned k) { return k < 1 || k > 64; }))
		throw std::invalid_argument("family M2 needs 1 <= k <= 64");
	if (std::ranges::count_if(kinds, [](unsigned x) { return x > 1; }))
		throw std::invalid_argument(
			"family M2's weights are 0 (unit) or 1 (random)");
	if (std::ranges::count_if(accs, [](unsigned a) { return a > 1; }))
		throw std::invalid_argument("family M2's acc is 0 or 1");
	if (std::ranges::count(steps, 0u))
		throw std::invalid_argument("family M2 needs T >= 1");

	std::vector<point> out;
	for (unsigned k : ks) {
		std::vector<unsigned> around;
		for (unsigned f : { (k - 1) / 3, (k - 1) / 3 + 1, (k - 1) / 2,
			(k - 1) / 2 + 1 }) if (!std::ranges::count(around, f))
				around.push_back(f);
		const auto fs = g.values("f", around, around);
		if (std::ranges::count_if(fs, [&](unsigned f) { return f > k; }))
			throw std::invalid_argument("family M2 needs f <= k");
		for (unsigned f : fs) for (unsigned kind : kinds) {
			// Unit weights draw nothing, so one seed covers them.
			const std::vector<unsigned> draws = kind == 0
				? std::vector<unsigned>{ 0 } : seeds;
			for (unsigned seed : draws) {
				std::vector<unsigned> w(k, 1);
				std::string weights = "unit";
				if (kind == 1) {
					std::seed_seq seq{ k, seed };
					std::mt19937_64 rng(seq);
					weights.clear();
					for (unsigned& x : w) {
						x = 1 + static_cast<unsigned>(rng() % 3);
						weights += (weights.empty() ? "" : "/")
							+ std::to_string(x);
					}
					weights += ";seed=" + std::to_string(seed);
				}
				const unsigned W = sum_of(w);
				const unsigned least = std::max(k, least_width(2ull * W));
				const std::string base = "k=" + std::to_string(k) + ";f="
					+ std::to_string(f) + ";w=" + weights;
				const unsigned most = most_double(w, f);
				const unsigned live = live_weight(w, f);
				std::vector<unsigned> vq;
				for (unsigned q : { most, most + 1, live, live + 1 })
					if (!std::ranges::count(vq, q)) vq.push_back(q);
				for (unsigned T : steps) {
					if (g.parametric) {
						for (reading rd : { reading::S, reading::V })
							if (g.wants(rd)) out.push_back({ rd, k, f, w, 0,
								T, base, least, true });
						continue;
					}
					auto add = [&](reading rd, unsigned q) {
						if (!g.wants(rd)) return;
						out.push_back({ rd, k, f, w, q, T, rd == reading::R
							? base : base + ";q=" + std::to_string(q), least });
					};
					if (kind == 0) add(reading::R, 0);
					add(reading::S, most);
					add(reading::S, most + 1);
					for (unsigned q : vq) add(reading::V, q);
				}
			}
		}
	}
	// The accumulating variant has the base family's points, open or closed,
	// after them, so a base instance keeps its index.
	const size_t base = out.size();
	if (std::ranges::count(accs, 1u)) {
		out.reserve(2 * base);
		for (size_t i = 0; i < base; ++i) {
			point p = out[i];
			p.acc = true;
			p.knobs = "acc=1;" + p.knobs;
			out.push_back(std::move(p));
		}
	}
	if (!std::ranges::count(accs, 0u))
		out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(base));
	return out;
}

// The rules of one block over the k signer bits, by the pair of masks A and
// B at A * 2^k + B; a decision d holds ex at bit 0 and ey at bit 1.
class block_rules {
public:
	explicit block_rules(const point& p)
		: masks(1ull << p.k), weight(masks, 0), safe_(masks * masks, 0),
		  allowed_(masks * masks, 0)
	{
		const unsigned long long M = masks - 1;
		for (unsigned long long x = 0; x < masks; ++x)
			for (unsigned j = 0; j < p.k; ++j)
				if ((x >> j) & 1) weight[x] += p.w[j];
		for (unsigned long long A = 0; A < masks; ++A)
			for (unsigned long long B = 0; B < masks; ++B) {
				unsigned keeps = 0xF;
				for (unsigned long long Z = 0; Z < masks; ++Z) {
					if ((A & B & ~Z & M) != 0
						|| static_cast<unsigned>(std::popcount(Z)) > p.f)
						continue;
					allowed_[pair(A, B)] = 1;
					for (unsigned d = 0; d < 4; ++d) {
						const bool ex = (d & 1) != 0, ey = (d & 2) != 0;
						if ((ex && ey) || ((~Z & ~A & M) == 0 && !ex)
							|| ((~Z & ~B & M) == 0 && !ey))
							keeps &= ~(1u << d);
					}
				}
				safe_[pair(A, B)] = static_cast<unsigned char>(keeps);
			}
	}
	const unsigned long long masks;
	std::vector<unsigned> weight;   // by mask
	size_t pair(unsigned long long A, unsigned long long B) const {
		return static_cast<size_t>(A * masks + B);
	}
	/// d keeps safety and liveness under every Z the honesty rule allows.
	bool safe(size_t ab, unsigned d) const { return (safe_[ab] >> d) & 1; }
	/// Some Z the honesty rule allows: at most f signers, holding every
	/// signer that approves both.
	bool allowed(size_t ab) const { return allowed_[ab] != 0; }
private:
	std::vector<unsigned char> safe_;
	std::vector<char> allowed_;
};

// The contract K's decision on the masks A and B.
unsigned contract(const point& p, const block_rules& r, unsigned long long A,
	unsigned long long B)
{
	return (r.weight[A] >= p.q ? 1u : 0u) | (r.weight[B] >= p.q ? 2u : 0u);
}

// Whether visit(x) holds for every x with a <= x <= M bitwise.
template <typename Visit>
bool every_superset(unsigned long long a, unsigned long long M, Visit visit) {
	for (unsigned long long x = a;; x = (x + 1) | a) {
		if (!visit(x)) return false;
		if (x == M) return true;
	}
}

// The accumulating variant: a state is the pair of masks accumulated up to
// a block, and the next block's pair any pair of supersets.
bool accumulated(const point& p, const block_rules& r) {
	const unsigned long long masks = r.masks, M = masks - 1;
	const size_t pairs = r.pair(M, M) + 1;
	auto every_next = [&](unsigned long long A, unsigned long long B,
		auto test)
	{
		return every_superset(A, M, [&](unsigned long long x) {
			return every_superset(B, M, [&](unsigned long long y) {
				return test(x, y); }); });
	};
	if (p.rd == reading::R) {
		// good[ab * 4 + d]: having decided d on the pair ab at block t, the
		// controller keeps every rule up to T. Nothing reads block T's.
		std::vector<char> good(pairs * 4, 1), later(pairs * 4);
		for (unsigned t = p.T; t-- > 0;) {
			// later[ab * 4 + d]: some decision on ab latched from d is good.
			for (size_t ab = 0; ab < pairs; ++ab)
				for (unsigned d = 0; d < 4; ++d) {
					bool some = false;
					for (unsigned e = d; e < 4; ++e)
						some |= (e & d) == d && good[ab * 4 + e];
					later[ab * 4 + d] = some;
				}
			for (unsigned long long A = 0; A < masks; ++A)
				for (unsigned long long B = 0; B < masks; ++B)
					for (unsigned d = 0; d < 4; ++d)
						good[r.pair(A, B) * 4 + d] = r.safe(r.pair(A, B), d)
							&& every_next(A, B, [&](unsigned long long x,
								unsigned long long y) {
								return later[r.pair(x, y) * 4 + d] != 0; });
		}
		for (size_t ab = 0; ab < pairs; ++ab)
			if (!good[ab * 4] && !good[ab * 4 + 1] && !good[ab * 4 + 2]
				&& !good[ab * 4 + 3]) return false;
		return true;
	}
	if (p.rd == reading::S) {
		// on[ab * 2 + spent]: from the pair ab at block t, with a double
		// spend before t or not, K runs on to T, the latch kept, with one.
		std::vector<char> on(pairs * 2), before(pairs * 2);
		for (size_t ab = 0; ab < pairs; ++ab) on[ab * 2 + 1] = 1;
		for (unsigned t = p.T; t-- > 0;) {
			for (unsigned long long A = 0; A < masks; ++A)
				for (unsigned long long B = 0; B < masks; ++B) {
					const unsigned d = contract(p, r, A, B);
					const bool spends = d == 3 && r.allowed(r.pair(A, B));
					for (unsigned spent = 0; spent < 2; ++spent)
						before[r.pair(A, B) * 2 + spent] = !every_next(A, B,
							[&](unsigned long long x, unsigned long long y) {
								return (d & ~contract(p, r, x, y)) != 0
									|| !on[r.pair(x, y) * 2
										+ (spent || spends)]; });
				}
			std::swap(on, before);
		}
		for (size_t ab = 0; ab < pairs; ++ab) if (on[ab * 2]) return true;
		return false;
	}
	// V: block 0 shows every pair.
	std::vector<char> reached(pairs, 1), next(pairs);
	for (unsigned t = 0; t < p.T; ++t) {
		std::ranges::fill(next, 0);
		for (unsigned long long A = 0; A < masks; ++A)
			for (unsigned long long B = 0; B < masks; ++B) {
				if (!reached[r.pair(A, B)]) continue;
				const unsigned d = contract(p, r, A, B);
				if (!r.safe(r.pair(A, B), d) || !every_next(A, B,
					[&](unsigned long long x, unsigned long long y) {
						next[r.pair(x, y)] = 1;
						return (d & ~contract(p, r, x, y)) == 0; }))
					return false;
			}
		std::swap(reached, next);
	}
	return true;
}

char reference(const point& p) {
	const block_rules r(p);
	if (p.acc) return accumulated(p, r) ? 'T' : 'F';
	for (unsigned long long A = 0; A < r.masks; ++A)
		for (unsigned long long B = 0; B < r.masks; ++B) {
			const size_t ab = r.pair(A, B);
			switch (p.rd) {
			case reading::R:
				if (!r.safe(ab, 0) && !r.safe(ab, 1) && !r.safe(ab, 2)
					&& !r.safe(ab, 3)) return 'F';
				break;
			case reading::S:
				if (contract(p, r, A, B) == 3 && r.allowed(ab)) return 'T';
				break;
			case reading::V:
				if (!r.safe(ab, contract(p, r, A, B))) return 'F';
				break;
			}
		}
	return p.rd == reading::S ? 'F' : 'T';
}

program build(const point& p, unsigned n) {
	const unsigned k = p.k, T = p.T;
	program prog(n);
	const stream_id A = prog.input("A");
	const stream_id B = prog.input("B");
	const stream_id Z = prog.input("Z");
	const stream_id ex = prog.output("ex");
	const stream_id ey = prog.output("ey");
	const stream_id quorum = p.open ? prog.free_parameter("q") : 0;
	// The masks the rules and K read: the block's approvals, or those so far,
	// in lower case: `A`, `E` or `G` before a letter reads as an operator.
	const stream_id mask_a = p.acc ? prog.output("accA") : A;
	const stream_id mask_b = p.acc ? prog.output("accB") : B;
	// Bit j of x, as 0 or 1.
	auto bit = [=](instance_writer& w, const std::string& x, unsigned j) {
		return "(" + (j == 0 ? x : "(" + x + " >> " + w.constant(j) + ")")
			+ " & " + w.constant(1) + ")";
	};
	auto weight = [=](instance_writer& w, stream_id s) {
		const std::string x = w.at(s, 0);
		return "(" + join(k, " + ", [&](unsigned j) {
			return p.w[j - 1] == 1 ? bit(w, x, j - 1) : "(" + w.constant(
				p.w[j - 1]) + " * " + bit(w, x, j - 1) + ")";
		}) + ")";
	};
	auto is_one = [=](instance_writer& w, stream_id s, unsigned back) {
		return "(" + w.at(s, back) + " = " + w.constant(1) + ")"; };
	// The block of step t - back - 1 against the Z of step t - back.
	auto consistent = [=](instance_writer& w, unsigned back) {
		const std::string z = w.at(Z, back);
		return "(" + included("(" + w.at(mask_a, back + 1) + " & "
			+ w.at(mask_b, back + 1) + ")", z, w) + " && (" + join(k, " + ",
				[&](unsigned j) { return bit(w, z, j - 1); }) + " <= "
			+ w.constant(p.f) + "))";
	};
	prog.always(0, [=](instance_writer& w) {
		return "(" + w.at(ex, 0) + " <= " + w.constant(1) + ") && ("
			+ w.at(ey, 0) + " <= " + w.constant(1) + ")";
	});
	if (p.acc) {
		// In V an output the controller leaves undefined takes every value.
		for (part_of where : { part_of::spec, part_of::controller }) {
			prog.at_step(0, [=](instance_writer& w) {
				return "(" + w.at(mask_a, 0) + " = " + w.at(A, 0) + ") && ("
					+ w.at(mask_b, 0) + " = " + w.at(B, 0) + ")";
			}, where);
			prog.always(1, [=](instance_writer& w) {
				return "(" + w.at(mask_a, 0) + " = (" + w.at(mask_a, 1)
					+ " | " + w.at(A, 0) + ")) && (" + w.at(mask_b, 0)
					+ " = (" + w.at(mask_b, 1) + " | " + w.at(B, 0) + "))";
			}, where);
		}
		prog.always(1, [=](instance_writer& w) {
			return "(" + w.at(ex, 1) + " <= " + w.at(ex, 0) + ") && ("
				+ w.at(ey, 1) + " <= " + w.at(ey, 0) + ")";
		});
	}
	if (p.rd != reading::S) prog.always(1, [=](instance_writer& w) {
		const std::string honest = "(" + w.constant(low_bits(k)) + " & "
			+ w.at(Z, 0) + "')";
		return consistent(w, 0) + " -> (!(" + is_one(w, ex, 1) + " && "
			+ is_one(w, ey, 1) + ") && (" + included(honest,
				w.at(mask_a, 1), w) + " -> " + is_one(w, ex, 1) + ") && ("
			+ included(honest, w.at(mask_b, 1), w) + " -> "
			+ is_one(w, ey, 1) + "))";
	});
	if (p.rd == reading::R) return prog;
	prog.always(0, [=](instance_writer& w) {
		auto decides = [&](stream_id s, stream_id e) {
			const std::string x = weight(w, s);
			const std::string q = p.open ? w.at(quorum, 0) : w.constant(p.q);
			return "(" + x + " >= " + q + " -> " + w.at(e, 0) + " = "
				+ w.constant(1) + ") && (" + x + " < " + q + " -> "
				+ w.at(e, 0) + " = " + w.constant(0) + ")";
		};
		return decides(mask_a, ex) + " && " + decides(mask_b, ey);
	}, p.rd == reading::V ? part_of::controller : part_of::spec);
	if (p.rd == reading::S) prog.at_step(T, [=](instance_writer& w) {
		return join(T, " || ", [&](unsigned i) {
			return "(" + consistent(w, i - 1) + " && " + is_one(w, ex, i)
				+ " && " + is_one(w, ey, i) + ")"; });
	}, part_of::scenario);
	return prog;
}

} // namespace

std::vector<instance> family_m2(const grid& g) {
	if (g.parametric)
		return open_at_widths(g, "M2", "q", points(g), expected_open, build);
	return at_widths(g, "M2", points(g), closed_form, build);
}

std::vector<validation> validate_m2(const grid& g) {
	if (g.parametric) return validate_open(g, "q", points(g), expected_open,
		[](point p, unsigned long long q) {
			p.q = static_cast<unsigned>(q);
			return reference(p);
		});
	std::vector<validation> out;
	for (const point& p : points(g))
		out.push_back({ p.rd, p.knobs, p.T, closed_form(p), reference(p) });
	return out;
}

} // namespace la_bench
