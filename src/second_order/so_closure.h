// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_closure.h
 * @brief Functions whose values follow from other values of theirs.
 *
 * "Is there a set of states that holds the first state, is closed under the step
 * and misses the bad ones" is
 *
 *   ex f (f(0) = 1 && f(b) = 0 && all x f(x) <= f(step(x))),
 *
 * and "can the states have two colours" is `ex f all x f(x) = f(step(x))'`. Every x
 * meets others through the step, so a variable that is opened doubles the
 * applications, and f has as many coefficients as there are states. The least
 * functions and the implications below use diagrams over function numbers and
 * arguments. Only the elimination of sums numbers individual coefficients.
 *
 * AT A POINT. An equation is `all V Q E(V, y_1, .., y_n) = 0` with y_i = f_i(u_i)
 * and more quantifiers Q. In every algebra there are functions with such equations iff
 * there are some at each of its points, where all values are bits. Where there are
 * some, a prefixed inequation Q N != 0 asks for a nonzero part on which
 * Q N' = 0. For a Boolean term of one variable both the meet and the join
 * of its cofactors are attained. So applying these operations through Q
 * gives precisely the part on which the inequation can be met. Different
 * parts may overlap, but must then use the same functions on the overlap.
 *
 * ONE HEAD. Let E grow with every y_i but one, the head y_j, and fall with y_j,
 * whose arguments hold nothing that Q binds. With G for the term that is 0 iff
 * `Q E = 0`, there are functions with such equations iff the least ones with
 *
 *   f_j(z) = the join, over V and all equations with a head of f_j, of
 *            G[y_j := 0] & (z = u_j),
 *
 * taken from 0 on until nothing is new, give G[y_j := 1] = 0. Without a head the
 * condition is G = 0.
 *
 * PARTS. Without Q an equation is split: P_j is the largest term below E that falls
 * with y_j and grows with the other values, P_0 the largest one that grows with all.
 * This is one way where E is the join of them: they are the Horn clauses that E says,
 * however it is written. Some functions may be read as their complements.
 *
 * TWO VALUES AT A TIME, without Q. A_ij is the meet of E over all values but y_i and y_j.
 * This is the other way, where E is the join of them: it says which two values do not
 * go together, and "not both y_i = a and y_j = b" is the implication from f_i(u_i) = a
 * to f_j(u_j) = b'. There are functions iff no value implies its opposite and is
 * implied by it (Aspvall, Plass, Tarjan 1979). Squaring the implications doubles the
 * length of the chains, so this is tried before the least functions take long.
 *
 * SUMS OF VALUES, without Q. Where E is c_0 + c_1 & y_1 + .. + c_n & y_n in the Boolean
 * ring, each corner of V gives a linear equation in table entries (Asor, Theories
 * and Applications of Boolean Algebras, Thm. 1.2 and §4.3). A universal in a
 * fixed argument place of every head in its equation, across all calls of
 * each head, indexes disjoint systems. Where it occurs only in such places,
 * solve them together with that variable free and require all of them to be
 * consistent. Gauss' elimination uses a pivot only where its factor holds.
 * The remaining constant must vanish.
 *
 * WHAT ELSE IS FREE stays in the diagrams, constants too: none is asked whether it
 * is 0. Which of the methods fits is seen for each value of it.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_CLOSURE_H__
#define __IDNI__TAU__SECOND_ORDER__SO_CLOSURE_H__

#include <array>
#include <bit>
#include <limits>
#include <numeric>

#include "so_prefix.h"

namespace idni::tau_lang::second_order {

/// A signed permutation of the argument places and a sum of its powers.
struct cyclic_sum {
	using place = std::pair<size_t, bool>;
	using move = std::vector<place>;
	using polynomial = std::set<size_t>;
	move step;
	size_t order = 1;
	polynomial P;

	static move compose(const move& a, const move& b) {
		move out;
		out.reserve(a.size());
		for (auto [i, flip] : a) out.emplace_back(b[i].first, flip != b[i].second);
		return out;
	}
	static move power(move a, size_t n) {
		move out;
		for (size_t i = 0; i < a.size(); ++i) out.emplace_back(i, false);
		while (n) {
			if (n & 1) out = compose(out, a);
			n >>= 1;
			if (n) a = compose(a, a);
		}
		return out;
	}

	/// Order of a, and the exponent of b if supplied. Intersect the
	/// congruences from the cycles, including a second lap for a flip.
	struct powers { size_t period = 1, exponent = 0; };
	static std::optional<powers> locate(const move& a, const move* b = nullptr) {
		powers p;
		std::vector<bool> seen(a.size());
		for (size_t i = 0; i < a.size(); ++i) if (!seen[i]) {
			const place start{ i, false };
			place at = start;
			size_t length = 0;
			std::optional<size_t> offset;
			do {
				if (b && at == (*b)[i]) offset = length;
				seen[at.first] = true;
				const auto [j, flip] = a[at.first];
				at = { j, flip != at.second };
				++length;
			} while (at != start);
			const size_t factor = length / std::gcd(length, p.period);
			if (p.period > std::numeric_limits<size_t>::max() / factor) return {};
			if (b) {
				if (!offset) return {};
				size_t k = 0;
				while (p.exponent % length != *offset) {
					if (++k == factor) return {};
					p.exponent += p.period;
				}
			}
			p.period *= factor;
		}
		if (b && power(a, p.exponent) != *b) return {};
		return p;
	}

	/// A generating call need not occur. Keep the primary factors
	/// whose orders do not grow and take the others from the new call.
	bool generated_by_one(const std::vector<move>& calls) {
		step = calls.front();
		for (const move& a : calls) {
			const auto info = locate(a);
			if (!info) return false;
			const size_t gain = info->period / std::gcd(order, info->period);
			if (gain == 1) continue;
			if (order > std::numeric_limits<size_t>::max() / gain) return false;
			size_t keep = order;
			for (size_t h = std::gcd(keep, gain); h > 1; h = std::gcd(keep, gain)) keep /= h;
			step = compose(power(step, order / keep), power(a, keep));
			order *= gain;
		}
		for (const move& a : calls) {
			const auto p = locate(step, &a);
			if (!p || p->period != order) return false;
			P.insert(p->exponent);
		}
		return true;
	}

	/// The two multipliers of P left by extended Euclid modulo t^m+1.
	struct factors { polynomial quotient, bezout; bool unit; };
	factors reduce(size_t m) const {
		polynomial a{ 0, m }, b, x, y{ 0 };
		for (size_t j : P) if (!b.erase(j % m)) b.insert(j % m);
		while (!b.empty()) {
			if (a.empty() || *a.rbegin() < *b.rbegin()) {
				a.swap(b);
				x.swap(y);
				continue;
			}
			const size_t shift = *a.rbegin() - *b.rbegin();
			auto add = [shift](polynomial& to, const polynomial& from) {
				for (size_t j : from) if (!to.erase(j + shift)) to.insert(j + shift);
			};
			add(a, b);
			add(x, y);
		}
		return { std::move(y), std::move(x), *a.rbegin() == 0 };
	}
};

struct closure_solver {
	closure_solver(ir& g, ops& op, const vidset& F, size_t max_nodes)
		: g(g), op(op), F(F), d(g)
	{
		d.cap = max_nodes;
		d.constants_are_points = true;
	}

	/// `ex F phi` without F, or nullopt where phi has another form, some value of
	/// what is free fits no method, or the diagrams grow past their limit.
	std::optional<fid> run(fid phi, tid* witness = nullptr) {
		if (witness && F.size() != 1) return std::nullopt;
		writing = witness != nullptr;
		// A bit-coefficient candidate has to go back to solve_for,
		// which checks the term after specializing its parameters.
		for (vid f : F) if (!g.is_fn(f) || g.vars[f].letters
			|| (g.vars[f].bool_coeffs && !writing)) return {};
		if (op.hidden_in_leaf(phi, F)) return {};
		std::vector<prefixed> read;
		vids masks;
		prefix_reader reader(g, op, F);
		for (fid m : op.members_view(phi, fk::conj)) {
			auto p = reader.read(m);
			if (!p || !in_reach(*p)) return std::nullopt;
			if (!p->eq) {
				// On an atomless base several witnesses can be
				// chosen separately by split_inequations.
				if (!masks.empty() && (g.C.atomless() || writing)) return std::nullopt;
				const vid v = masks.emplace_back(g.fresh("s"));
				p->term = g.conj(g.var(v), g.neg(p->term));
			}
			read.push_back(std::move(*p));
		}
		no = chosen = d.leaf(g.C.zero());
		yes = d.leaf(g.C.one());
		place(read);
		std::vector<equation> es;
		for (const prefixed& p : read) es.push_back(on_diagrams(p));
		const auto bad = broken(es);
		if (!bad) return std::nullopt;
		const tid conflict = d.term(*bad);
		if (witness) *witness = d.term(chosen);
		if (masks.size() == 1) {
			// Failure grows with the mask. It must be avoidable
			// everywhere with the mask off and somewhere with it on.
			const auto [off, on] = op.halves(conflict, g.var(masks.front()));
			if (witness) *witness = op.subst_var(*witness, masks.front(), g.neg(on));
			return g.conj(g.eq0(off), g.ne0(g.neg(on)));
		}
		std::vector<fid> out{ g.eq0(conflict) };
		for (vid v : masks) out.push_back(g.ne0(g.var(v)));
		return g.ex(masks, g.conj(std::move(out)));
	}
	/// Formal arguments of the one function requested by run.
	vids arguments;

	/// Condition for a sum of turns. With a requested value use only
	/// a unit, since the value must be forced at every argument.
	std::optional<fid> turned(const cyclic_sum& c, const vids& X, tid u,
		tid* forced = nullptr)
	{
		if (!forced && u == g.zero()) return g.T();
		const auto at_order = c.reduce(c.order);
		if (at_order.unit && !forced) return g.T();
		if (!at_order.unit && forced) return {};
		no = d.leaf(g.C.zero());
		yes = d.leaf(g.C.one());
		const auto vars = each(X, [&](vid v) { return g.var(v); });
		d.place(vars);
		levels V;
		std::vector<ref> x;
		for (tid t : vars) {
			const int level = d.level_of.at(t);
			V.insert(level);
			x.push_back(point(level));
		}
		const ref rhs = taken(d.build(u));
		auto sum_of = [&](const cyclic_sum::polynomial& p, const std::vector<ref>& at) {
			ref r = no;
			for (size_t j : p) {
				if (full) break;
				const auto to = cyclic_sum::power(c.step, j);
				std::map<int, ref> by;
				for (size_t i = 0; i < X.size(); ++i) {
					const auto [k, flip] = to[i];
					by[d.level_of.at(vars[i])] = flip ? neg(at[k]) : at[k];
				}
				r = plus(r, put(rhs, by));
			}
			return r;
		};
		if (forced) {
			const ref value = sum_of(at_order.bezout, x);
			if (full) return {};
			*forced = d.term(value);
			return g.T();
		}
		ref bad = no;
		for (size_t m = c.order; ; m /= 2) {
			const auto fixed = cyclic_sum::power(c.step, m);
			// Identify the letters on a cycle before building the sum.
			// An odd number of complements leaves no fixed corner.
			auto at = x;
			std::vector<bool> seen(X.size());
			bool empty = false;
			for (size_t i = 0; i < X.size() && !empty; ++i) if (!seen[i]) {
				size_t j = i;
				bool sign = false;
				do {
					seen[j] = true;
					at[j] = sign ? neg(x[i]) : x[i];
					sign = sign != fixed[j].second;
					j = fixed[j].first;
				} while (j != i);
				empty = sign;
			}
			if (!empty) {
				const ref sum = m == c.order ? sum_of(at_order.quotient, at)
					: sum_of(c.reduce(m).quotient, at);
				bad = disj(bad, some(sum, V));
			}
			if (full) return {};
			if (bad == yes || (m & 1)) return g.eq0(d.term(bad));
		}
	}

private:
	using ref = uint32_t;
	using levels = std::set<int>;
	using row = std::vector<int>;

	/// A value f(at) in an equation; @p inside: its arguments hold a variable that
	/// is bound below the first block.
	struct application { size_t f; int level; std::vector<ref> at; bool inside; };
	struct block { bool all; levels vars; };
	/// `all V inner E = 0`.
	struct equation {
		ref E;
		std::vector<application> apps{};
		levels V{};
		std::vector<block> inner{};
	};
	/// A term P that is 0 with the equation e, falls with the value of its head and
	/// grows with the others.
	struct part { const equation* e; ref P; const application* head; };
	/// Where, on what is free, a method fits, and where there no function will do.
	struct answer { ref fits, bad; };

	/// Steps of the least functions before two values at a time are tried.
	static constexpr size_t first_rounds = 64;
	/// Corners of the universal variables enumerated by sums, before argument splits.
	static constexpr size_t most_points = size_t(1) << 20;

	ir& g;
	ops& op;
	const vidset& F;
	ops::dd d;
	ref no = 0, yes = 0;
	bool writing = false;
	ref chosen = no;
	bool full = false; ///< the limit was met, and every result since is void
	/// Three rows for a value: the value, the digits of the number of its function,
	/// the arguments.
	std::array<row, 3> rows;
	const size_t digits = static_cast<size_t>(std::bit_width(F.size() - 1));

	// --- diagrams -----------------------------------------------------------------

	ref taken(std::optional<ref> r) {
		full = full || !r;
		return r.value_or(no);
	}
	ref conj(ref a, ref b) { return taken(d.apply(0, a, b)); }
	ref disj(ref a, ref b) { return taken(d.apply(1, a, b)); }
	ref same(ref a, ref b) { return neg(taken(d.apply(2, a, b))); }
	ref neg(ref a) { return taken(d.apply(3, a, 0)); }
	ref point(int level) { return d.branch(level, no, yes); }

	/// The join over the levels @p out of a & b, in one pass.
	ref some(ref a, ref b, const levels& out) {
		std::map<std::pair<ref, ref>, ref> memo;
		const int last = out.empty() ? -1 : *out.rbegin();
		auto rec = [&](auto& self, ref x, ref y) -> ref {
			full = full || d.nodes.size() > d.cap;
			if (full || x == no || y == no) return no;
			if (x > y) std::swap(x, y);
			const auto [it, fresh] = memo.try_emplace({ x, y });
			ref& r = it->second;
			if (!fresh) return r;
			const auto m = d.nodes[x], n = d.nodes[y];
			if (m.level < 0 && n.level < 0) return r = yes;
			const int l = m.level < 0 ? n.level : n.level < 0 ? m.level
				: std::min(m.level, n.level);
			if (l > last) return r = conj(x, y);
			const ref lo = self(self, m.level == l ? m.lo : x, n.level == l ? n.lo : y);
			if (lo == yes && out.contains(l)) return r = yes;
			const ref hi = self(self, m.level == l ? m.hi : x, n.level == l ? n.hi : y);
			return r = out.contains(l) ? disj(lo, hi) : d.branch(l, lo, hi);
		};
		return rec(rec, a, b);
	}
	ref some(ref a, const levels& out) { return some(a, yes, out); }
	/// The term that is 0 iff `inner a = 0`.
	ref under(ref a, const std::vector<block>& inner) {
		for (size_t i = inner.size(); i-- > 0; ) a = inner[i].all
			? some(a, inner[i].vars) : neg(some(neg(a), inner[i].vars));
		return a;
	}
	/// a with the diagrams @p by for its levels, all at once.
	ref put(ref a, const std::map<int, ref>& by) {
		std::unordered_map<ref, ref> memo;
		auto rec = [&](auto& self, ref x) -> ref {
			const auto n = d.nodes[x];
			if (full || n.level < 0) return x;
			if (auto it = memo.find(x); it != memo.end()) return it->second;
			const ref lo = self(self, n.lo), hi = self(self, n.hi);
			const auto to = by.find(n.level);
			const ref p = to == by.end() ? point(n.level) : to->second;
			const ref r = disj(conj(p, hi), conj(neg(p), lo));
			memo.emplace(x, r);
			return r;
		};
		return rec(rec, a);
	}
	/// The points of the row @p from as those of @p to.
	std::map<int, ref> moved(const row& from, const row& to) {
		std::map<int, ref> by;
		for (size_t i = 0; i < from.size(); ++i) by[from[i]] = point(to[i]);
		return by;
	}
	ref digit(const application& a, size_t i) { return (a.f >> i) & 1 ? yes : no; }
	/// "The row @p r is that function at those arguments."
	ref here(const application& a, const row& r) {
		ref out = yes;
		for (size_t l = a.at.size(); l-- > 0; )
			out = conj(out, same(point(r[1 + digits + l]), a.at[l]));
		for (size_t i = digits; i-- > 0; )
			out = conj(out, same(point(r[1 + i]), digit(a, i)));
		return out;
	}
	/// The value of a where the functions are @p f, a diagram over the first row.
	ref value(ref f, const application& a) {
		std::map<int, ref> by;
		for (size_t i = 0; i < digits; ++i) by[rows[0][1 + i]] = digit(a, i);
		for (size_t l = 0; l < a.at.size(); ++l) by[rows[0][1 + digits + l]] = a.at[l];
		return put(f, by);
	}

	// --- the equations --------------------------------------------------------------

	/// Can the diagrams read p: no function of F in an argument, and nothing bound in
	/// a term that is taken as a whole?
	bool in_reach(const prefixed& p) {
		vidset bound;
		for (const prefix_block& b : p.blocks) bound.insert(b.vars.begin(), b.vars.end());
		return !op.hidden_in_leaf(p.term, bound)
			&& std::ranges::all_of(op.apps(p.term), [&](tid a) {
				return (F.contains(g.t(a).a) || !op.meets(g.fv_t(a), bound))
					&& std::ranges::none_of(g.t(a).ch, [&](tid c) {
						return op.meets(g.fv_t(c), F); }); });
	}
	/// The order of the points. At each place of an argument the three rows and what
	/// stands there, so that "one tuple is the other" is small; values last. A
	/// point that is met takes its place behind the one met before it, as a_i beside
	/// x_i in "the tuple x is a".
	void place(const std::vector<prefixed>& read) {
		std::array<std::vector<tid>, 3> row_points;
		std::vector<tid> order, values;
		size_t places = 0;
		for (const prefixed& p : read) for (tid a : op.apps_of(p.term, F)) {
			places = std::max(places, g.t(a).ch.size());
			if (std::ranges::find(values, a) == values.end()) values.push_back(a);
		}
		std::set<tid> met;
		std::ptrdiff_t behind = 0;
		auto meet = [&](auto& self, tid t) -> void {
			const tnode& n = g.t(t);
			if (n.k != tk::app && !n.ch.empty()) {
				if (met.insert(t).second) for (tid c : n.ch) self(self, c);
			} else if (n.k != tk::zero && n.k != tk::one
				&& !(n.k == tk::app && F.contains(n.a))) {
				auto it = std::ranges::find(order, t);
				if (it == order.end()) it = order.insert(order.begin() + behind, t);
				behind = it - order.begin() + 1;
			}
		};
		for (size_t i = 0; i < 1 + digits + places; ++i) {
			for (auto& r : row_points) {
				const vid v = g.fresh("z");
				order.push_back(r.emplace_back(g.var(v)));
				if (writing && i > digits && &r == &row_points[0]) arguments.push_back(v);
			}
			behind = std::ssize(order);
			if (i > digits) for (tid a : values) if (i - digits <= g.t(a).ch.size())
				meet(meet, g.t(a).ch[i - digits - 1]);
		}
		for (const prefixed& p : read) meet(meet, p.term);
		d.place(order);
		d.place(values);
		for (size_t r = 0; r < rows.size(); ++r)
			for (tid p : row_points[r]) rows[r].push_back(d.level_of.at(p));
	}
	equation on_diagrams(const prefixed& p) {
		equation e{ taken(d.build(p.term)) };
		vidset inside;
		for (const prefix_block& b : p.blocks) {
			levels at;
			for (vid v : b.vars) if (auto it = d.level_of.find(g.var(v));
				it != d.level_of.end()) at.insert(it->second);
			if (b.all && &b == &p.blocks.front()) { e.V = std::move(at); continue; }
			e.inner.push_back({ b.all, std::move(at) });
			inside.insert(b.vars.begin(), b.vars.end());
		}
		for (tid a : op.apps_of(p.term, F)) {
			const auto f = std::distance(F.begin(), F.find(g.t(a).a));
			application x{ static_cast<size_t>(f), d.level_of.at(a), {}, false };
			for (tid c : g.t(a).ch) {
				x.at.push_back(taken(d.build(c)));
				x.inside = x.inside || op.meets(g.fv_t(c), inside);
			}
			e.apps.push_back(std::move(x));
		}
		return e;
	}
	static levels values_of(const equation& e) {
		levels out;
		for (const application& a : e.apps) out.insert(a.level);
		return out;
	}

	/// Where, on what is free, @p rest is 0: what the parts of e do not say of it.
	ref says_no_more(const equation& e, ref rest) {
		levels bound = values_of(e);
		bound.insert(e.V.begin(), e.V.end());
		for (const block& b : e.inner) bound.insert(b.vars.begin(), b.vars.end());
		return neg(some(rest, bound));
	}

	/// The term over what is free that is 0 iff there are functions with the
	/// equations @p all.
	std::optional<ref> broken(std::span<const equation> all) {
		std::vector<const equation*> es;
		ref bad = no;
		for (const equation& e : all) {
			if (!e.apps.empty()) es.push_back(&e);
			else bad = disj(bad, some(under(e.E, e.inner), e.V));
		}
		if (full) return {};
		if (F.size() == 1) {
			const size_t before = d.nodes.size();
			if (auto conflict = pairs(es)) {
				const ref result = disj(bad, *conflict);
				if (!full) return result;
			}
			// A substitution that failed to show an involution must
			// leave the full allowance for the usual closure. No term
			// was built during the trial, only diagram operations.
			if (d.nodes.size() > before) {
				d.apply_memo.clear();
				while (d.nodes.size() > before) {
					d.uniq.erase(d.nodes.back());
					d.nodes.pop_back();
				}
			}
			chosen = no;
			full = false;
		}
		ref left = neg(bad);
		auto take = [&](answer a) {
			bad = disj(bad, conj(a.fits, a.bad));
			left = conj(left, neg(a.fits));
		};
		// which functions are read as their complements: none, all, any few
		std::vector<uint64_t> turns{ 0, ~uint64_t(0) };
		if (F.size() <= 4) for (uint64_t t = 1; t + 1 < uint64_t(1) << F.size(); ++t)
			turns.push_back(t);
		for (const size_t rounds : { first_rounds, ~size_t(0) }) {
			for (uint64_t t : turns) if (left != no) take(least(es, t, rounds, left));
			if (rounds == first_rounds && left != no) take(two_at_a_time(es, left));
			if (full) return std::nullopt;
			if (left == no) return bad;
		}
		if (writing) return std::nullopt;
		take(sums(es, left));
		return full || left != no ? std::nullopt : std::optional<ref>(bad);
	}

	// --- one or two rows per orbit --------------------------------------------------

	/// Bind the leading variables so that a reads at x. Each argument
	/// must be a different variable of V, possibly complemented.
	bool align(const application& a, const levels& V, const std::vector<ref>& x,
		std::map<int, ref>& by)
	{
		by.clear();
		if (V.size() != x.size()) return false;
		for (size_t i = 0; i < x.size(); ++i) {
			const auto n = d.nodes[a.at[i]];
			if (!V.contains(n.level) || !((n.lo == no && n.hi == yes)
				|| (n.lo == yes && n.hi == no))) return false;
			by.emplace(n.level, n.lo == no ? x[i] : neg(x[i]));
		}
		return by.size() == x.size();
	}

	/// If the second address y(x) is an involution, its orbits are
	/// independent. Test all four assignments to the two values against
	/// both directions and require equal bits at fixed points. Stay in
	/// the variable order of the input, without a relation on two tuples.
	std::optional<ref> pairs(const std::vector<const equation*>& es) {
		const equation* edge = nullptr;
		for (const equation* e : es) {
			if (!e->inner.empty() || e->apps.size() > 2) return {};
			if (e->apps.size() == 2 && !edge) edge = e;
		}
		if (!edge || edge->V.empty()) return {};
		const application *a = &edge->apps[0], *b = &edge->apps[1];
		std::map<int, ref> step, by;
		if (!align(*a, edge->V, b->at, step)) {
			std::swap(a, b);
			if (!align(*a, edge->V, b->at, step)) return {};
		}
		const auto& x = a->at;
		const auto& y = b->at;
		for (size_t i = 0; i < x.size(); ++i)
			if (put(y[i], step) != x[i] || full) return {};

		// Other clauses can name the same edge with fresh variables
		// in a different order. A different matching needs reachability.
		ref E = edge->E;
		for (const equation* e : es) if (e != edge) {
			const application* c = &e->apps.front();
			ref at = yes;
			by.clear();
			if (e->apps.size() == 2) {
				const application* other = &e->apps.back();
				if (!align(*c, e->V, x, by)) {
					std::swap(c, other);
					if (!align(*c, e->V, x, by)) return {};
				}
				for (size_t i = 0; i < x.size(); ++i)
					if (put(other->at[i], by) != y[i] || full) return {};
				by[other->level] = point(b->level);
			} else if (e->V.empty()) {
				for (size_t i = 0; i < x.size(); ++i)
					at = conj(at, same(x[i], c->at[i]));
			} else if (!align(*c, e->V, x, by)) return {};
			by[c->level] = point(a->level);
			E = disj(E, conj(at, put(e->E, by)));
		}
		ref fixed = yes, greater = no;
		for (size_t i = x.size(); i-- > 0; ) {
			const ref eq = same(x[i], y[i]);
			fixed = conj(fixed, eq);
			if (writing) greater = disj(conj(x[i], neg(y[i])), conj(eq, greater));
		}
		step[a->level] = point(b->level);
		step[b->level] = point(a->level);
		E = disj(E, put(E, step));
		auto fails = [&](ref i, ref j) {
			const ref r = put(E, { { a->level, i }, { b->level, j } });
			return i == j ? r : disj(fixed, r);
		};
		const ref f00 = fails(no, no), f11 = fails(yes, yes),
			f01 = fails(no, yes), f10 = fails(yes, no);
		if (writing) {
			// Prefer 00, then 11. Break a tie between 01 and 10
			// by assigning one to the larger address.
			const ref one = conj(f00, disj(neg(f11), disj(f01, conj(neg(f10), greater))));
			std::vector<ref> z;
			for (size_t i = 1; i < rows[0].size(); ++i) z.push_back(point(rows[0][i]));
			if (!align(*a, edge->V, z, by)) return {};
			chosen = put(one, by);
		}
		return some(conj(conj(f00, f11), conj(f01, f10)), edge->V);
	}

	// --- least functions -------------------------------------------------------------

	/// The largest term below a that grows with the value at @p level, or falls.
	ref monotone(ref a, int level, bool grows) {
		const ref lo = put(a, { { level, no } }), hi = put(a, { { level, yes } }),
			y = point(level);
		return grows ? conj(hi, disj(lo, y)) : conj(lo, disj(hi, neg(y)));
	}
	/// The parts of e with the functions of @p turned read as their complements, and
	/// in @p rest what they do not say of it.
	std::vector<part> parts_of(const equation& e, uint64_t turned, ref& rest) {
		std::map<int, ref> by;
		for (const application& a : e.apps)
			if ((turned >> std::min<size_t>(a.f, 63)) & 1)
				by[a.level] = neg(point(a.level));
		const ref E = rest = put(e.E, by);
		std::vector<part> out;
		for (size_t j = 0; j <= e.apps.size() && rest != no; ++j) {
			const application* head = j ? &e.apps[j - 1] : nullptr;
			if (head && head->inside) continue;
			ref P = E;
			for (const application& a : e.apps) P = monotone(P, a.level, &a != head);
			// `ex` does not go over the join of two parts
			if (!e.inner.empty() && P != E) continue;
			out.push_back({ &e, P, head });
			rest = conj(rest, neg(P));
		}
		return out;
	}
	answer least(const std::vector<const equation*>& es, uint64_t turned, size_t rounds,
		ref left)
	{
		std::vector<part> parts;
		for (const equation* e : es) {
			ref rest = no;
			std::ranges::move(parts_of(*e, turned, rest), std::back_inserter(parts));
			left = conj(left, says_no_more(*e, rest));
		}
		ref f = no;
		for (size_t i = 0; i <= rounds && left != no && !full; ++i) {
			ref next = f, bad = no;
			for (const auto& [e, P, head] : parts) {
				std::map<int, ref> by;
				for (const application& a : e->apps)
					if (&a != head) by[a.level] = value(f, a);
				ref G = put(P, by);
				if (head) {
					const ref least_value = put(G, { { head->level, no } });
					next = disj(next, some(conj(left, under(least_value, e->inner)),
						here(*head, rows[0]), e->V));
					G = put(G, { { head->level, yes } });
				}
				bad = disj(bad, some(under(G, e->inner), e->V));
			}
			// what is broken stays so
			if (next == f || conj(left, neg(bad)) == no) {
				if (writing && next == f)
					chosen = disj(chosen, conj(left, turned & 1 ? neg(f) : f));
				return { left, bad };
			}
			f = next;
		}
		return { no, no };
	}

	// --- two values at a time ----------------------------------------------------------

	answer two_at_a_time(const std::vector<const equation*>& es, ref left) {
		const row &z = rows[0], &w = rows[1], &v = rows[2];
		ref to = no; // from the value in the row z to the one in the row w
		for (const equation* e : es) {
			if (!e->inner.empty()) return { no, no };
			const levels values = values_of(*e);
			ref rest = e->E;
			for (const application& a : e->apps) for (const application& b : e->apps) {
				levels others = values;
				others.erase(a.level);
				others.erase(b.level);
				const ref A = neg(some(neg(e->E), others));
				if (A == no) continue;
				rest = conj(rest, neg(A));
				for (const ref x : { no, yes }) for (const ref y : { no, yes }) {
					if (&a == &b && x != y) continue;
					const ref from = conj(here(a, z), same(point(z[0]), x)),
						then = conj(here(b, w), same(point(w[0]), neg(y)));
					to = disj(to, some(conj(from,
						put(A, { { a.level, x }, { b.level, y } })), then, e->V));
				}
			}
			left = conj(left, says_no_more(*e, rest));
		}
		to = conj(to, left);
		const levels one(z.begin(), z.end()), middle(v.begin(), v.end());
		// from a value to its opposite at the same arguments
		auto opposite = [&](ref bit) {
			auto by = moved(w, z);
			by[z[0]] = bit;
			by[w[0]] = neg(bit);
			return put(to, by);
		};
		while (left != no && !full) {
			const ref bad = some(opposite(no), opposite(yes), one);
			const ref longer = disj(to, some(put(to, moved(w, v)), put(to, moved(z, v)),
				middle));
			if (longer == to || conj(left, neg(bad)) == no) {
				if (writing && longer == to)
					chosen = disj(chosen, conj(left, assignment(to)));
				return { left, bad };
			}
			to = longer;
		}
		return { no, no };
	}

	/// D(l) is the set reachable from literal l, including l. Choose l
	/// when D(l) is lexicographically smaller than D(!l). Equality would
	/// mean a conflict. An implication l -> m gives D(m) contained in
	/// D(l) and D(!l) contained in D(!m), so the choice respects it.
	ref assignment(ref to) {
		const row &z = rows[0], &w = rows[1], &v = rows[2];
		ref equal = yes, less = no;
		for (size_t i = z.size(); i-- > 0; ) {
			equal = conj(equal, same(point(z[i]), point(w[i])));
			const ref x = point(v[i]), y = point(w[i]);
			less = disj(conj(neg(x), y), conj(same(x, y), less));
		}
		to = disj(to, equal);
		const ref low = put(to, { { z[0], no } }), high = put(to, { { z[0], yes } });
		const ref diff = plus(low, high);
		const ref earlier = some(less, put(diff, moved(w, v)), levels(v.begin(), v.end()));
		return some(conj(low, diff), neg(earlier), levels(w.begin(), w.end()));
	}

	// --- sums of values ----------------------------------------------------------------

	/// A sum in the Boolean ring: what each coefficient of the functions, by its number,
	/// is met with. Number 0 is the constant 1.
	using sum = std::map<size_t, ref>;
	/// Where @p at holds, a coefficient equals @p is, a sum of lower columns.
	/// Elsewhere the sum is zero.
	struct known_sum { ref at; sum is; };

	ref plus(ref a, ref b) { return taken(d.apply(2, a, b)); }
	void add(sum& to, size_t y, ref c) {
		if (c == no) return;
		const auto [it, fresh] = to.try_emplace(y, c);
		if (!fresh && (it->second = plus(it->second, c)) == no) to.erase(it);
	}
	void add(sum& to, const sum& s, ref c) {
		if (c == no) return;
		for (const auto& [y, k] : s) add(to, y, conj(k, c));
	}
	/// Reduce `open = 0` from the highest column down. On the part of its
	/// factor still free, the row itself supplies the substitution.
	ref learn(std::vector<known_sum>& known, sum& open) {
		while (!open.empty() && open.rbegin()->first != 0) {
			const auto [y, c] = *open.rbegin();
			open.erase(y);
			known_sum& k = known[y];
			add(k.is, open, conj(c, neg(k.at)));
			k.at = disj(k.at, c);
			add(open, k.is, c);
		}
		return open.empty() ? no : open.begin()->second;
	}
	/// Visit the corners until fn has enough or the diagrams fill up.
	template <typename Fn>
	bool each_point(const std::vector<ref>& at, levels::const_iterator v,
		levels::const_iterator end, Fn&& fn)
	{
		if (full) return false;
		if (v == end) return fn(at);
		const int level = *v++;
		for (const bool bit : { false, true }) if (!each_point(each(at, [&](ref x) {
			const auto n = d.nodes[x];
			return n.level < 0 || n.level > level ? x : n.level == level
				? (bit ? n.hi : n.lo) : put(x, { { level, bit ? yes : no } });
		}), v, end, fn)) return false;
		return true;
	}
	/// The c_0 of e, the factor c_i of each value and the arguments of all of them; takes
	/// out of @p left where e is no such sum.
	std::vector<ref> as_sum(const equation& e, ref& left) {
		std::map<int, ref> none;
		for (const application& a : e.apps) none[a.level] = no;
		std::vector<ref> out{ put(e.E, none) };
		ref rest = plus(e.E, out[0]);
		for (const application& a : e.apps) {
			auto one = none;
			one[a.level] = yes;
			out.push_back(plus(put(e.E, one), out[0]));
			rest = plus(rest, conj(out.back(), point(a.level)));
		}
		left = conj(left, says_no_more(e, rest));
		for (const application& a : e.apps) out.insert(out.end(), a.at.begin(), a.at.end());
		return out;
	}
	/// An argument common to all calls of a function indexes one slice of its
	/// table. Compare across equations too, including calls with no prefix.
	struct slices {
		std::vector<ref> common;
		levels vars;
	};
	/// Find the common places and mark variables that would cause argument
	/// splits if left symbolic, conservatively including those in compound terms.
	std::vector<slices> table_slices(const std::vector<const equation*>& es, levels& split) {
		std::vector<slices> tables(F.size());
		for (const equation* e : es) for (const application& a : e->apps) {
			auto& cols = tables[a.f].common;
			if (cols.empty()) cols = a.at;
			else for (size_t i = 0; i < cols.size(); ++i)
				if (cols[i] != a.at[i]) cols[i] = no;
		}
		std::set<ref> seen;
		auto mark = [&](auto& self, ref x) -> void {
			const auto& n = d.nodes[x];
			if (n.level < 0 || !seen.insert(x).second) return;
			split.insert(n.level);
			self(self, n.lo);
			self(self, n.hi);
		};
		for (const equation* e : es) for (const application& a : e->apps)
			for (size_t i = 0; i < a.at.size(); ++i) {
				const ref x = a.at[i];
				const auto& n = d.nodes[x];
				if (n.level < 0) continue;
				if (x == tables[a.f].common[i] && n.lo == no && n.hi == yes)
					tables[a.f].vars.insert(n.level);
				else mark(mark, x);
			}
		return tables;
	}
	answer sums(const std::vector<const equation*>& es, ref left) {
		for (const equation* e : es) if (!e->inner.empty()) return { no, no };
		levels split, symbolic;
		const auto tables = table_slices(es, split);
		std::vector<levels> ground;
		size_t points = 0;
		for (const equation* e : es) {
			// Prefix variables are fresh per equation. Each head must see v
			// at a fixed place or different v could constrain the same row.
			levels& corners = ground.emplace_back();
			for (int v : e->V)
				if (!split.contains(v) && std::ranges::all_of(e->apps, [&](const application& a) {
					return tables[a.f].vars.contains(v);
				})) symbolic.insert(v);
				else corners.insert(v);
			if (!high_bits(most_points - points, corners.size()))
				return { no, no };
			points += size_t(1) << corners.size();
		}
		std::vector<std::vector<ref>> read;
		for (const equation* e : es) {
			read.push_back(as_sum(*e, left));
			if (full || left == no) return { no, no };
		}

		std::map<std::pair<size_t, std::vector<ref>>, size_t> number;
		std::vector<known_sum> known{ { no, {} } };
		// Add where & f(to) to s. Split only on arguments that can
		// distinguish entries within this slice.
		auto put_in = [&](auto& self, sum& s, size_t f, std::vector<ref> to, size_t l,
			ref where) -> void
		{
			if (full || where == no) return;
			// Compare after grounding. A common x & p can change with x.
			while (l < to.size() && (to[l] == no || to[l] == yes
				|| to[l] == tables[f].common[l])) ++l;
			if (l == to.size()) {
				const auto [it, fresh] = number.try_emplace({ f, std::move(to) }, known.size());
				if (fresh) known.push_back({ no, {} });
				return add(s, it->second, where);
			}
			const ref x = to[l];
			to[l] = no;
			self(self, s, f, to, l + 1, conj(where, neg(x)));
			to[l] = yes;
			self(self, s, f, std::move(to), l + 1, conj(where, x));
		};
		ref bad = no;
		for (size_t i = 0; i < es.size(); ++i) if (!each_point(read[i], ground[i].begin(),
			ground[i].end(), [&](const std::vector<ref>& at)
		{
			sum s;
			add(s, 0, at[0]);
			auto from = at.begin() + std::ssize(es[i]->apps) + 1;
			for (size_t j = 0; j < es[i]->apps.size(); ++j) {
				const application& a = es[i]->apps[j];
				const auto to = from + std::ssize(a.at);
				put_in(put_in, s, a.f, { from, to }, 0, at[j + 1]);
				from = to;
			}
			bad = disj(bad, learn(known, s));
			return !full && conj(left, neg(bad)) != no;
		})) break;
		return { left, some(bad, symbolic) };
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_CLOSURE_H__
