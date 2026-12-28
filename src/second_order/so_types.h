// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_types.h
 * @brief Decides closed sentences `ex h.. ex x.. phi`, phi without
 * quantifiers, where the h are operators between atomless algebras.
 *
 * A TYPE says of each element variable and each value h(t) whether a point
 * lies in it: it is a bitstring, and a term is a Boolean function of its
 * bits. phi is asked about sets of types and not about elements. For each
 * clause of its disjunctive form the decision starts from all types over the
 * nonzero minterms of the constants and removes those that an equation or an
 * operator rules out, until nothing changes. The clause holds iff the
 * inequations and the constants have a type left. With a = the bits of the
 * arguments t_1 .. t_n in a type of the domain, v = the bits of the values
 * h(t_1) .. h(t_n) in a type of the range, an operator allows the v that are
 *
 *   hemi    the union of the a below v,
 *   hom     equal to one of the a,
 *   xhemi   a sum modulo 2 of some of the a.
 *
 * The sets are decision diagrams over the bits. The number of applications
 * therefore does not enter as 2^n, as it does when the values are named and
 * the condition on them is written out (so_operators.h).
 *
 * docs/design/operators.md says why.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TYPES_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TYPES_H__

#include <cassert>
#include <numeric>

#include "../backends/bdds/data_bdd.h"
#include "so_ops.h"

namespace idni::tau_lang::second_order {

/// The algebras that the terms of a formula are over. 0 and 1 belong to all of
/// them, any other constant to one; `constants` combines two constants of one
/// algebra, or one of them with 0 or 1.
struct algebras {
	virtual ~algebras() = default;
	virtual bool is_atomless(sid) = 0;
	/// The number of atoms where it is finite and they can be named, else 0.
	virtual unsigned atoms(sid) = 0;
	virtual cid atom(sid, unsigned) = 0;
	virtual sid of_constant(cid) = 0;
};

/// The values of one operator: value[i] stands for h(at[i]).
struct op_table {
	vid h;
	std::vector<tid> at, value;
};

/// The decision for one sentence. Its variables, other than the operators of
/// the tables, are elements and are bound by `ex` from outside.
struct type_elimination {
	type_elimination(ir& g, algebras& A) : g(g), A(A) {}
	ir& g;
	algebras& A;
	size_t clauses = 0, rounds = 0; ///< for the statistics

	/// How many nonzero minterms of the constants are told apart at most. Past
	/// it, and where a constant cannot be judged, there is no answer here.
	size_t max_minterms = 4096;

	/// Is there a choice of operators and elements that makes @p phi true?
	std::optional<bool> decide(fid phi, const std::vector<op_table>& tables) {
		ts = &tables;
		if (!read(phi)) return std::nullopt;
		for (const op_table& t : tables)
			for (size_t i = 0; i < t.at.size(); ++i)
				if (!read_t(t.at[i]) || !read_t(t.value[i])) return std::nullopt;
		for (const op_table& t : tables)
			for (sid s : { g.vars[t.h].domain, g.vars[t.h].sort }) {
				if (!A.is_atomless(s)) return std::nullopt;
				space(s);
			}
		// beside the bit of each value stands a second one, for the bit of its
		// argument in a type of the domain
		twin.assign(bits, 0);
		std::vector<unsigned> order(bits);
		unsigned next = 0;
		std::vector<bool> is_value(bits, false);
		for (const op_table& t : tables) for (tid y : t.value)
			if (g.t(y).k == tk::var) is_value[bit_of.at(y)] = true;
		for (unsigned b = 0; b < bits; ++b) {
			order[b] = next++;
			if (is_value[b]) twin[b] = next++;
		}
		for (auto& [p, b] : bit_of) b = order[b];
		std::vector<unsigned> twins(next, 0);
		for (unsigned b = 0; b < order.size(); ++b)
			if (is_value[b]) twins[order[b]] = twin[b];
		twin = std::move(twins);
		width = next;
		for (auto& [s, sp] : spaces) {
			sp.is_constant.assign(width, false);
			for (tid c : sp.constants) sp.is_constant[bit_of.at(c)] = true;
			auto d = diagram(sp);
			if (!d) return std::nullopt;
			sp.minterms = *d;
		}
		state st;
		for (auto& [s, sp] : spaces) st.sets[s] = sp.minterms;
		const bool holds = search({ phi }, st);
		if (B.full) return std::nullopt;
		return holds;
	}

private:
	using ref = data_bdd::id;
	/// One algebra: its constants, up to complement, and which of their
	/// minterms are not 0.
	struct algebra_space {
		std::vector<tid> constants{};
		std::vector<bool> is_constant{};
		ref minterms = data_bdd::T;
	};
	struct state {
		std::map<sid, ref> sets{};
		std::vector<std::pair<sid, ref>> nonzero{};
	};

	data_bdd B{ data_bdd::max_ids };
	const uint32_t above_op = B.caller_op();
	const std::vector<op_table>* ts = nullptr;
	std::map<sid, algebra_space> spaces;
	std::map<tid, unsigned> bit_of; // variables and constants
	std::vector<unsigned> twin;
	unsigned bits = 0, width = 0;
	std::set<tid> seen_t;
	std::set<fid> seen_f;
	std::unordered_map<tid, ref> sets_of;

	algebra_space& space(sid s) { return spaces[s]; }

	bool read(fid f) {
		if (!seen_f.insert(f).second) return true;
		const fnode& n = g.f(f);
		switch (n.k) {
		case fk::t: case fk::f: return true;
		case fk::eq0: case fk::ne0: return read_t(n.a);
		case fk::conj: case fk::disj:
			for (fid c : n.ch) if (!read(c)) return false;
			return true;
		default: return false;
		}
	}
	bool read_t(tid t) {
		if (!seen_t.insert(t).second) return true;
		const tnode n = g.t(t);
		switch (n.k) {
		case tk::zero: case tk::one: return true;
		case tk::var:
			if (g.is_op(n.a) || g.is_fn(n.a)) return false;
			space(g.vars[n.a].sort);
			if (!A.is_atomless(g.vars[n.a].sort)) return false;
			bit_of.emplace(t, bits++);
			return true;
		case tk::cst: {
			const sid s = A.of_constant(n.a);
			if (!A.is_atomless(s)) return false;
			// a constant and its complement share a bit
			if (const tid o = g.neg(t); bit_of.contains(o)) return true;
			bit_of.emplace(t, bits++);
			space(s).constants.push_back(t);
			return true;
		}
		case tk::leaf: case tk::app: return false;
		default:
			for (tid c : n.ch) if (!read_t(c)) return false;
			return true;
		}
	}
	/// The sort of a term that is neither 0 nor 1.
	sid sort_of(tid t) {
		const tnode& n = g.t(t);
		switch (n.k) {
		case tk::var: return g.vars[n.a].sort;
		case tk::cst: return A.of_constant(n.a);
		default: return sort_of(n.ch[0]);
		}
	}
	ref set_of(tid t) {
		if (auto it = sets_of.find(t); it != sets_of.end()) return it->second;
		const tnode n = g.t(t);
		ref r = data_bdd::F;
		switch (n.k) {
		case tk::zero: break;
		case tk::one: r = data_bdd::T; break;
		case tk::var: r = B.var(bit_of.at(t)); break;
		case tk::cst: {
			auto it = bit_of.find(t);
			r = it != bit_of.end() ? B.var(it->second)
				: B.neg(B.var(bit_of.at(g.neg(t))));
			break;
		}
		case tk::neg: r = B.neg(set_of(n.ch[0])); break;
		case tk::conj: r = B.conj(set_of(n.ch[0]), set_of(n.ch[1])); break;
		case tk::disj: r = B.disj(set_of(n.ch[0]), set_of(n.ch[1])); break;
		default: r = B.exor(set_of(n.ch[0]), set_of(n.ch[1])); break;
		}
		sets_of.emplace(t, r);
		return r;
	}
	/// The nonzero minterms of the constants of an algebra.
	std::optional<ref> diagram(const algebra_space& sp) {
		std::vector<std::pair<tid, ref>> cells{ { g.one(), data_bdd::T } };
		for (tid c : sp.constants) {
			const ref b = B.var(bit_of.at(c));
			std::vector<std::pair<tid, ref>> next;
			for (auto [m, r] : cells) for (bool in : { false, true }) {
				const tid x = g.conj(m, g.lit(c, in));
				if (x == g.zero()) continue;
				if (g.t(x).k == tk::cst && !g.C.is_zero(g.t(x).a))
					return std::nullopt;
				next.push_back({ x, B.conj(r, in ? b : B.neg(b)) });
			}
			if (next.size() > max_minterms) return std::nullopt;
			cells = std::move(next);
		}
		ref all = data_bdd::F;
		for (auto [_, r] : cells) all = B.disj(all, r);
		return all;
	}

	/// Is there a clause of the conjunction of @p todo that holds?
	bool search(std::vector<fid> todo, state st) {
		std::vector<fid> later;
		while (!todo.empty()) {
			const fid f = todo.back();
			todo.pop_back();
			const fnode n = g.f(f);
			switch (n.k) {
			case fk::t: break;
			case fk::f: return false;
			case fk::eq0: {
				auto& s = st.sets[sort_of(n.a)];
				s = B.conj(s, B.neg(set_of(n.a)));
				break;
			}
			case fk::ne0: st.nonzero.push_back({ sort_of(n.a), set_of(n.a) }); break;
			case fk::conj: todo.insert(todo.end(), n.ch.begin(), n.ch.end()); break;
			default: later.push_back(f);
			}
		}
		if (!settle(st) || B.full) return false;
		if (later.empty()) { ++clauses; return true; }
		// members that hold already, or no longer can, leave without a split
		std::vector<fid> rest;
		size_t best = 0, least = ~size_t(0);
		for (fid f : later) {
			std::vector<fid> live;
			bool holds = false;
			for (fid c : g.f(f).ch) {
				const fnode& m = g.f(c);
				if (m.k == fk::eq0 || m.k == fk::ne0) {
					const auto in = B.conj(st.sets.at(sort_of(m.a)), set_of(m.a));
					if (in == data_bdd::F) {
						if (m.k == fk::eq0) holds = true;
						if (m.k == fk::ne0) continue;
					}
				}
				live.push_back(c);
			}
			if (holds) continue;
			if (live.empty()) return false;
			if (live.size() < least) { least = live.size(); best = rest.size(); }
			rest.push_back(g.disj(live));
		}
		if (rest.empty()) { ++clauses; return true; }
		std::swap(rest[best], rest.back());
		const fid split = rest.back();
		rest.pop_back();
		const fnode n = g.f(split);
		for (fid c : n.k == fk::disj ? n.ch : std::vector<fid>{ split }) {
			std::vector<fid> next = rest;
			next.push_back(c);
			if (search(std::move(next), st)) return true;
		}
		return false;
	}

	/// Takes the greatest sets below those of @p st that operators can have;
	/// false when an inequation or a constant is left without a type.
	bool settle(state& st) {
		for (bool again = true; again; ) {
			++rounds;
			again = false;
			for (const auto& [s, sp] : spaces) {
				std::vector<bool> other(width);
				for (unsigned b = 0; b < width; ++b) other[b] = !sp.is_constant[b];
				if (B.quantify(st.sets[s], other, true) != sp.minterms) return false;
			}
			for (auto [s, r] : st.nonzero)
				if (B.conj(st.sets[s], r) == data_bdd::F) return false;
			for (const op_table& t : *ts) {
				auto& range = st.sets[g.vars[t.h].sort];
				const auto r = B.conj(range,
					reached(t, st.sets[g.vars[t.h].domain]));
				if (r != range) { range = r; again = true; }
			}
		}
		return true;
	}

	/// All strings above some member of a, bit by bit.
	ref above(ref a) {
		if (a <= data_bdd::T || B.full) return a;
		if (const ref* r = B.recall(above_op, a, data_bdd::F)) return *r;
		const auto n = B.nodes[a];
		const ref lo = above(n.lo), hi = above(n.hi);
		const ref r = B.mk(n.var, lo, B.disj(lo, hi));
		if (!B.full) B.remember(above_op, a, data_bdd::F, r);
		return r;
	}
	/// The set bits of one member of a nonempty set.
	std::set<unsigned> member(ref a) const {
		std::set<unsigned> r;
		while (a > data_bdd::T) {
			const auto& n = B.nodes[a];
			if (n.lo != data_bdd::F) a = n.lo;
			else { r.insert(n.var); a = n.hi; }
		}
		return r;
	}

	/// The types of the range whose values the types @p S of the domain allow.
	ref reached(const op_table& t, ref S) {
		const size_t n = t.at.size();
		ref a = S;
		std::vector<uint32_t> back(width);
		std::iota(back.begin(), back.end(), 0u);
		std::vector<bool> own(width, true);
		std::vector<unsigned> y(n);
		for (size_t i = 0; i < n; ++i) {
			y[i] = bit_of.at(t.value[i]);
			a = B.conj(a, B.iff(B.var(twin[y[i]]), set_of(t.at[i])));
			back[twin[y[i]]] = y[i];
			own[twin[y[i]]] = false;
		}
		// Only twins remain, each with its value bit immediately before it.
		bool ok = true;
		a = B.rename(B.quantify(a, own, true), back, ok);
		assert(ok);
		switch (g.vars[t.h].op) {
		case opkind::hom: return a;
		case opkind::xhemi: return span(a, y);
		default: {
			ref r = data_bdd::T;
			for (unsigned b : y)
				r = B.conj(r, B.disj(B.neg(B.var(b)),
					above(B.conj(a, B.var(b)))));
			return r;
		}
		}
	}
	/// The sums modulo 2 of the strings @p a over the bits @p y.
	ref span(ref a, const std::vector<unsigned>& y) {
		// a basis with its leading bits: v is in the span iff removing the
		// basis vector of each leading bit that v has leaves nothing
		std::vector<std::pair<unsigned, std::set<unsigned>>> basis;
		auto add = [](std::set<unsigned>& v, const std::set<unsigned>& w) {
			for (unsigned b : w) if (!v.erase(b)) v.insert(b);
		};
		while (true) {
			std::map<unsigned, ref> rest;
			for (unsigned b : y) rest[b] = B.var(b);
			for (const auto& [lead, w] : basis) {
				const ref has = rest[lead];
				for (unsigned b : w) rest[b] = B.exor(rest[b], has);
			}
			ref in = data_bdd::T;
			for (const auto& [_, r] : rest) in = B.conj(in, B.neg(r));
			const ref left = B.conj(a, B.neg(in));
			if (left == data_bdd::F || B.full) return in;
			std::set<unsigned> v = member(left);
			for (const auto& [lead, w] : basis) if (v.contains(lead)) add(v, w);
			basis.push_back({ *v.begin(), v });
		}
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_TYPES_H__
