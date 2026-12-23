// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file operators_oracle.h
 * @brief The brute-force oracle of the operator tests. The algebras are
 * 2^W[0], 2^W[1], .., an element is a bitmask, and an operator is the list of
 * its values at the atoms of its domain: every map that keeps 0 and the union
 * (the ring sum) is given by them, and every such list gives a map. The maps
 * that keep all operations are the lists that cut 1 into disjoint parts.
 *
 * It shares nothing with the method under test but the formulas themselves.
 */

#ifndef __IDNI__TAU__TESTS__OPERATORS_ORACLE_H__
#define __IDNI__TAU__TESTS__OPERATORS_ORACLE_H__

#include <random>

#include "second_order/so_operators.h"

namespace idni::tau_lang::second_order::test {

/// Several algebras behind one set of constants: a constant is 0, 1, or
/// 2 + the pair (algebra, bitmask), a bitmask that is neither empty nor full.
struct sorted_masks : constants, algebras {
	/// With @p none, the algebras claim to have no atoms: for sentences that
	/// are the same there.
	explicit sorted_masks(std::vector<unsigned> w, bool none = false)
		: w(std::move(w)), none(none) {}
	std::vector<unsigned> w;
	bool none;
	uint32_t full(sid s) const { return (1u << w[s]) - 1; }
	cid make(sid s, uint32_t m) const {
		return m == 0 ? 0 : m == full(s) ? 1 : 2 + ((s << 8) | m); }
	uint32_t mask(cid c, sid s) const {
		return c == 0 ? 0 : c == 1 ? full(s) : (c - 2) & 255; }
	sid of_constant(cid c) override { return c < 2 ? 0 : (c - 2) >> 8; }
	sid common(cid a, cid b) { return a < 2 ? of_constant(b) : of_constant(a); }

	cid zero() override { return 0; }
	cid one() override { return 1; }
	cid meet(cid a, cid b) override {
		const sid s = common(a, b); return make(s, mask(a, s) & mask(b, s)); }
	cid join(cid a, cid b) override {
		const sid s = common(a, b); return make(s, mask(a, s) | mask(b, s)); }
	cid complement(cid a) override {
		return a < 2 ? 1 - a : make(of_constant(a), full(of_constant(a))
			^ mask(a, of_constant(a))); }
	std::optional<bool> is_zero(cid a) override { return a == 0; }
	std::string to_string(cid a) override {
		return std::to_string(of_constant(a)) + ":" + std::to_string((a - 2) & 255); }

	bool is_atomless(sid) override { return none; }
	unsigned atoms(sid s) override { return none ? 0 : w[s]; }
	cid atom(sid s, unsigned p) override { return make(s, 1u << p); }
	/// A leaf stands for x + 1, of the one variable x recorded in it.
	std::vector<sid> leaf_sorts{};
	sid of_leaf(uint32_t l) override { return leaf_sorts[l]; }
};

struct operator_oracle {
	operator_oracle(ir& g, const sorted_masks& A, size_t limit = 20000000)
		: g(g), A(A), limit(limit) {}
	ir& g;
	const sorted_masks& A;
	size_t limit, steps = 0;
	bool gave_up = false;
	std::vector<std::vector<uint32_t>> env{};

	/// The algebra of a term, where it has one.
	std::optional<sid> sort(tid t) const {
		const tnode& n = g.terms[t];
		switch (n.k) {
		case tk::var: case tk::app: return g.vars[n.a].sort;
		case tk::cst: return (n.a - 2) >> 8;
		case tk::leaf: return A.leaf_sorts[n.a];
		default:
			for (tid c : n.ch) if (auto s = sort(c)) return s;
			return std::nullopt;
		}
	}
	uint32_t term(tid t, sid s) {
		++steps;
		const tnode& n = g.terms[t];
		switch (n.k) {
		case tk::zero: return 0;
		case tk::one: return A.full(s);
		case tk::var: return env[n.a][0];
		case tk::cst: return A.mask(n.a, s);
		case tk::neg: return A.full(s) ^ term(n.ch[0], s);
		case tk::conj: return term(n.ch[0], s) & term(n.ch[1], s);
		case tk::disj: return term(n.ch[0], s) | term(n.ch[1], s);
		case tk::xr: return term(n.ch[0], s) ^ term(n.ch[1], s);
		case tk::app: {
			const var_info& h = g.vars[n.a];
			const uint32_t x = term(n.ch[0], h.domain);
			uint32_t r = 0;
			for (unsigned p = 0; p < A.w[h.domain]; ++p) if ((x >> p) & 1)
				r = h.op == opkind::xhemi ? r ^ env[n.a][p] : r | env[n.a][p];
			return r;
		}
		case tk::leaf:
			return (env[*g.leaf_fv[n.a].begin()][0] + 1) & A.full(s);
		}
		return 0;
	}
	bool eval(fid f) {
		if (steps > limit) gave_up = true;
		if (gave_up) return false;
		const fnode n = g.formulas[f.v];
		switch (n.k) {
		case fk::t: return true;
		case fk::f: return false;
		case fk::eq0: return term(n.a, *sort(n.a)) == 0;
		case fk::ne0: return term(n.a, *sort(n.a)) != 0;
		case fk::conj:
			for (fid c : n.ch) if (!eval(c)) return false;
			return true;
		case fk::disj:
			for (fid c : n.ch) if (eval(c)) return true;
			return false;
		case fk::ex: return some(n.vars, 0, n.ch[0], true);
		case fk::all: return !some(n.vars, 0, n.ch[0], false);
		default: gave_up = true; return false;
		}
	}
	/// Is the body @p want at some values of vs[i..]? A member of the body is
	/// looked at as soon as its variables are set.
	bool some(const std::vector<vid>& vs, size_t i, fid body, bool want) {
		if (i == vs.size()) return eval(body) == want && !gave_up;
		const fnode n = g.formulas[body.v];
		if (i && n.k == (want ? fk::conj : fk::disj)) {
			for (fid c : n.ch) {
				bool set = true;
				for (size_t j = i; j < vs.size(); ++j)
					if (g.fv(c).contains(vs[j])) set = false;
				if (set && eval(c) != want) return false;
			}
		}
		return any_value(vs[i], [&] {
			return gave_up || some(vs, i + 1, body, want); }) && !gave_up;
	}
	/// Calls fn for every value of v, until it returns true. Outside, v keeps
	/// the value it had.
	bool any_value(vid v, const std::function<bool()>& fn) {
		if (env.size() <= v) env.resize(g.vars.size());
		const auto before = env[v];
		const bool r = first_value(v, fn);
		env[v] = before;
		return r;
	}
	bool first_value(vid v, const std::function<bool()>& fn) {
		const var_info info = g.vars[v];
		const uint32_t full = A.full(info.sort);
		const size_t n = info.op == opkind::none ? 1 : A.w[info.domain];
		std::vector<uint32_t> c(n, 0);
		while (true) {
			bool ok = true;
			if (info.op == opkind::hom) {
				uint32_t all = 0;
				for (uint32_t x : c) { if (all & x) ok = false; all |= x; }
				ok = ok && all == full;
			}
			if (ok) {
				env[v] = c;
				if (fn()) return true;
			}
			size_t i = 0;
			while (i < n && c[i] == full) c[i++] = 0;
			if (i == n) return false;
			++c[i];
		}
	}
};

} // namespace idni::tau_lang::second_order::test

#endif // __IDNI__TAU__TESTS__OPERATORS_ORACLE_H__
