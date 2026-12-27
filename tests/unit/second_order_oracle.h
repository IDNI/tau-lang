// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file second_order_oracle.h
 * @brief The brute-force oracle of the second-order tests: B = 2^W with
 * elements as bitmasks, formulas of src/second_order/so_ir.h evaluated by
 * enumeration, function variables included (all their coefficient vectors).
 * An algebra without atoms has a judge of the same kind: see oracle::cuts.
 *
 * It shares nothing with the method under test but the IR itself.
 */

#ifndef __IDNI__TAU__TESTS__SECOND_ORDER_ORACLE_H__
#define __IDNI__TAU__TESTS__SECOND_ORDER_ORACLE_H__

#include <random>

#include "second_order/so_ir.h"

// Inside the namespace under test: every name is then found here or there
// before one of the many that the test headers bring into the global scope.
namespace idni::tau_lang::second_order::test {

/// B = 2^W; a constant is its bitmask. With `coy` set, a constant that is
/// neither 0 nor 1 is never judged, as a backend may answer.
struct mask_constants : constants {
	explicit mask_constants(unsigned w, bool coy = false, bool no_atoms = false)
		: w(w), full((1u << w) - 1), coy(coy), no_atoms(no_atoms) {}
	unsigned w;
	uint32_t full;
	bool coy;
	bool no_atoms; // claims to have none: for sentences that cannot tell,
		// or that an oracle with `cuts` judges
	cid zero() override { return 0; }
	cid one() override { return full; }
	cid meet(cid a, cid b) override { return a & b; }
	cid join(cid a, cid b) override { return a | b; }
	cid complement(cid a) override { return full ^ a; }
	std::optional<bool> is_zero(cid a) override {
		if (coy && a != 0 && a != full) return std::nullopt;
		return a == 0;
	}
	bool atomless() override { return no_atoms; }
	unsigned bits() override { return w; }
	bool bit(cid a, unsigned j) override { return (a >> j) & 1; }
	std::optional<cid> from_bits(const std::vector<bool>& b) override {
		cid r = 0;
		for (size_t j = 0; j < b.size(); ++j) if (b[j]) r |= 1u << j;
		return r;
	}
	/// B = A (x) 2^(2^L), A of w / 2^L atoms, one group of atoms for each value
	/// of the letters, x1 the highest bit of its number. An element without
	/// x1 .. xk is then given by its lowest w / 2^k atoms.
	unsigned letters = 0;
	unsigned group() const { return w >> letters; }
	cid at_letters(cid a, const std::vector<bool>& bits) override {
		if (!letters) return a;
		uint32_t r = 0;
		for (uint32_t p = 0; p < (1u << letters); ++p) {
			uint32_t q = p; // the part read: the bits given, then p's own
			for (unsigned i = 0; i < letters && i < bits.size(); ++i) {
				const uint32_t x = 1u << (letters - 1 - i);
				q = bits[i] ? q | x : q & ~x;
			}
			r |= ((a >> (q * group())) & ((1u << group()) - 1)) << (p * group());
		}
		return r;
	}
	/// The element x_i, i from 1.
	uint32_t letter(unsigned i) const {
		uint32_t r = 0;
		for (uint32_t p = 0; p < (1u << letters); ++p)
			if ((p >> (letters - i)) & 1)
				r |= ((1u << group()) - 1) << (p * group());
		return r;
	}
	/// Does a hold none of the letters x1 .. xk?
	bool lacks(uint32_t a, unsigned k) {
		return at_letters(a, std::vector<bool>(k, false)) == a; }
	std::string to_string(cid a) override { return std::to_string(a); }
};

/// Evaluates formulas; a value is an element or a coefficient vector.
struct oracle {
	oracle(ir& g, unsigned w, size_t limit = 200000000, bool cuts = false)
		: g(g), full((1u << w) - 1), limit(limit), cuts(cuts)
	{
		for (unsigned j = 0; j < w; ++j) part_of.push_back(j);
	}
	ir& g;
	uint32_t full;
	size_t limit, steps = 0;
	/// B has no atoms. A bit is then a part of 1 that is not 0, and a value holds the
	/// part, misses it, or cuts it in two. Which of the parts that variables and
	/// constants make are 0 is all that a formula can tell, so these are all values.
	bool cuts;
	std::vector<unsigned> part_of; ///< for each bit, the one of a constant it lies in
	bool gave_up = false;
	/// Of the opaque leaves, by number. A leaf that holds variables has this
	/// value plus x + 1 for each variable x in it.
	std::vector<uint32_t> leaf_values{};
	std::vector<std::vector<uint32_t>> env;
	mask_constants* with_letters = nullptr; ///< for var_info::letters

	uint32_t term(tid t) {
		++steps;
		const tnode& n = g.terms[t];
		switch (n.k) {
		case tk::zero: return 0;
		case tk::one: return full;
		case tk::var: return env[n.a][0];
		case tk::cst: {
			uint32_t r = 0;
			for (size_t p = 0; p < part_of.size(); ++p) r |= ((n.a >> part_of[p]) & 1) << p;
			return r;
		}
		case tk::neg: return full ^ term(n.ch[0]);
		case tk::conj: return term(n.ch[0]) & term(n.ch[1]);
		case tk::disj: return term(n.ch[0]) | term(n.ch[1]);
		case tk::xr: return term(n.ch[0]) ^ term(n.ch[1]);
		case tk::app: {
			uint32_t args[8], r = 0;
			const size_t k = n.ch.size();
			for (size_t i = 0; i < k; ++i) args[i] = term(n.ch[i]);
			for (size_t a = 0; a < (size_t(1) << k); ++a) {
				uint32_t m = env[n.a][a];
				for (size_t i = 0; i < k; ++i)
					m &= (a >> i) & 1 ? args[i] : full ^ args[i];
				r |= m;
			}
			return r;
		}
		case tk::leaf:
			if (n.a < leaf_values.size()) {
				uint32_t r = leaf_values[n.a];
				for (vid v : g.leaf_fv[n.a]) r += env[v][0] + 1;
				return r & full;
			}
			[[fallthrough]];
		default: gave_up = true; return 0;
		}
	}
	bool eval(fid f, bool neg = false) {
		if (steps > limit) gave_up = true;
		if (gave_up) return false;
		const fnode& n = g.formulas[f.v];
		switch (n.k) {
		case fk::t: return !neg;
		case fk::f: return neg;
		case fk::eq0: return (term(n.a) == 0) != neg;
		case fk::ne0: return (term(n.a) != 0) != neg;
		case fk::conj: case fk::disj: {
			const bool every = (n.k == fk::conj) != neg;
			for (fid c : n.ch) if (eval(c, neg) != every) return !every;
			return every;
		}
		case fk::ex: case fk::all: {
			// all V b is !ex V !b
			const bool flip = (n.k == fk::all) != neg;
			std::vector<vid> vs = n.vars;
			const fid body = n.ch[0];
			const bool inner = n.k == fk::all; // search a value making b false
			std::vector<fid> ms{ body };
			const fk split = inner ? fk::disj : fk::conj;
			if (g.formulas[body.v].k == split) ms = g.formulas[body.v].ch;
			// member i is tested as soon as its last variable is set
			std::vector<std::vector<fid>> at(vs.size() + 1);
			for (fid m : ms) {
				size_t last = 0;
				for (size_t i = 0; i < vs.size(); ++i)
					if (g.fv(m).contains(vs[i])) last = i + 1;
				at[last].push_back(m);
			}
			return search(vs, at, 0, inner) != flip;
		}
		default: gave_up = true; return false;
		}
	}
	/// Calls fn for every value of v, until it returns true. The value that v
	/// had comes back: it may be bound once more inside its own scope.
	template <typename Fn>
	bool any_value(vid v, Fn&& fn) {
		if (env.size() <= v) env.resize(v + 1);
		const std::vector<uint32_t> outer = env[v];
		const bool found = try_values(v, fn);
		env[v] = outer;
		return found;
	}
private:
	template <typename Fn>
	bool try_values(vid v, Fn&& fn) {
		const var_info info = g.vars[v];
		if (cuts) {
			if (info.letters) return gave_up = true, false;
			env[v].assign(size_t(1) << info.arity, 0);
			return try_cuts(v, 0, 0, part_of.size(), fn);
		}
		if (!info.fn) {
			for (uint32_t x = 0; x <= full; ++x) {
				env[v].assign(1, x);
				if (fn()) return true;
			}
			return false;
		}
		const size_t n = size_t(1) << info.arity;
		std::vector<uint32_t> c(n, 0);
		if (info.letters) {
			std::vector<uint32_t> xs;
			for (uint32_t x = 0; x <= full; ++x)
				if (with_letters->lacks(x, info.arity)) xs.push_back(x);
			std::vector<size_t> at(n, 0);
			while (true) {
				for (size_t i = 0; i < n; ++i) c[i] = xs[at[i]];
				env[v] = c;
				if (fn()) return true;
				size_t i = 0;
				while (i < n && ++at[i] == xs.size()) at[i++] = 0;
				if (i == n) return false;
			}
		}
		while (true) {
			env[v] = c;
			if (fn()) return true;
			size_t i = 0;
			for (; i < n; ++i) {
				if (c[i] < full) {
					c[i] = info.bool_coeffs ? full : c[i] + 1;
					break;
				}
				c[i] = 0;
			}
			if (i == n) return false;
		}
	}
	/// The coefficients of v from the i-th on, whose first p bits of @p parts are set.
	template <typename Fn>
	bool try_cuts(vid v, size_t i, size_t p, size_t parts, Fn& fn) {
		if (gave_up) return false;
		if (i == env[v].size()) return fn();
		if (p == parts) return try_cuts(v, i + 1, 0, part_of.size(), fn);
		if (g.vars[v].bool_coeffs) {
			for (uint32_t x : { 0u, full }) {
				env[v][i] = x;
				if (try_cuts(v, i, parts, parts, fn)) return true;
			}
			return false;
		}
		const uint32_t bit = 1u << p;
		env[v][i] &= ~bit;
		if (try_cuts(v, i, p + 1, parts, fn)) return true;
		env[v][i] |= bit;
		if (try_cuts(v, i, p + 1, parts, fn)) return true;
		// the part that the value misses is a new last bit, equal to p elsewhere
		const size_t q = part_of.size();
		if (q == 32) return gave_up = true, false;
		for (auto& c : env) for (uint32_t& x : c) x |= ((x >> p) & 1) << q;
		env[v][i] &= ~(1u << q);
		part_of.push_back(part_of[p]);
		full |= 1u << q;
		const bool found = try_cuts(v, i, p + 1, parts, fn);
		full &= ~(1u << q);
		part_of.pop_back();
		for (auto& c : env) for (uint32_t& x : c) x &= full;
		return found;
	}
	bool search(const std::vector<vid>& vs, const std::vector<std::vector<fid>>& at,
		size_t i, bool inner)
	{
		if (gave_up) return false;
		for (fid m : at[i]) if (!eval(m, inner)) return false;
		if (i == vs.size()) return true;
		return any_value(vs[i], [&] { return search(vs, at, i + 1, inner); });
	}
};

/// Random formulas over element and function variables.
struct generator {
	generator(ir& g, uint32_t full, uint32_t seed) : g(g), full(full), rng(seed) {}
	ir& g;
	uint32_t full;
	std::mt19937 rng;
	int next = 0;

	int roll(int lo, int hi) {
		return lo + static_cast<int>(rng() % static_cast<uint32_t>(hi - lo + 1));
	}
	bool chance(int percent) { return roll(1, 100) <= percent; }
	template <typename T> T pick(const std::vector<T>& v) {
		return v[static_cast<size_t>(roll(0, static_cast<int>(v.size()) - 1))];
	}
	vid element() { return g.new_var("x" + std::to_string(next++)); }
	vid function(unsigned k, bool bits = false) {
		return g.new_fn("f" + std::to_string(next++), k, bits);
	}
	std::vector<cid> often{}; ///< constants to take more often than others
	tid constant() {
		if (!often.empty() && chance(65)) return g.cst(pick(often));
		return g.cst(static_cast<uint32_t>(roll(0, static_cast<int>(full))));
	}
	std::vector<tid> unread{}; ///< closed opaque leaves to take now and then
	tid leaf(const std::vector<vid>& xs) {
		if (!unread.empty() && chance(18)) return pick(unread);
		if (xs.empty() || chance(12)) return constant();
		tid t = g.var(pick(xs));
		return chance(25) ? g.neg(t) : t;
	}
	tid application(const std::vector<vid>& xs, const std::vector<vid>& fs, int depth) {
		const vid f = pick(fs);
		std::vector<tid> args;
		for (unsigned i = 0; i < g.vars[f].arity; ++i)
			args.push_back(chance(70) || depth <= 0 ? leaf(xs) : term(xs, fs, depth - 1));
		return g.app(f, std::move(args));
	}
	tid term(const std::vector<vid>& xs, const std::vector<vid>& fs, int depth) {
		if (depth <= 0) return chance(55) && !fs.empty()
			? application(xs, fs, 0) : leaf(xs);
		const tid a = term(xs, fs, depth - 1), b = term(xs, fs, depth - 1);
		switch (roll(0, 3)) {
		case 0: return g.conj(a, b);
		case 1: return g.disj(a, b);
		case 2: return g.xr(a, b);
		default: return g.neg(a);
		}
	}
	fid formula(std::vector<vid> xs, const std::vector<vid>& fs, int depth, int quants) {
		if (quants > 0 && chance(60)) {
			std::vector<vid> vs;
			for (int i = roll(1, std::min(2, quants)); i > 0; --i) vs.push_back(element());
			xs.insert(xs.end(), vs.begin(), vs.end());
			const fid b = formula(xs, fs, depth, quants - static_cast<int>(vs.size()));
			return chance(65) ? g.all(vs, b) : g.ex(vs, b);
		}
		if (depth <= 0 || chance(25)) {
			const tid t = term(xs, fs, roll(1, 2));
			return chance(65) ? g.eq0(t) : g.ne0(t);
		}
		const fid a = formula(xs, fs, depth - 1, quants / 2);
		const fid b = formula(xs, fs, depth - 1, quants - quants / 2);
		return chance(60) ? g.conj(a, b) : g.disj(a, b);
	}
};

} // namespace idni::tau_lang::second_order::test

#endif // __IDNI__TAU__TESTS__SECOND_ORDER_ORACLE_H__
