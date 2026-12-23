// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_letters.h
 * @brief A variable of type sbf applied to arguments.
 *
 * An sbf f has any number of letters. Applied to k arguments, its letters
 * x1 .. xk are the arguments and the others stay in the value:
 * f(t) = f[x1 := t1, .., xk := tk]. So f is a k-ary Boolean function whose
 * minterm coefficients are sbfs WITHOUT the letters x1 .. xk, a proper
 * subalgebra A of the base algebra B: `ex f:sbf f(0) = {x1}:sbf` is false.
 *
 * SPREADING. An element b of B is U_a b_a X^a over the bitstrings a of the
 * letters X = x1 .. xK, with parts b_a in A, and the operations act on each
 * part alone. So an element variable is replaced by its 2^K parts, and `t = 0`
 * says that all parts are 0. In the part a the letters are the bits of a, and
 * f(t)_a is f(t_a) for one and the same f with coefficients in A. What comes
 * out is decided in B itself.
 *
 *   function               its values in the part a
 *   f:sbf, k arguments     one function for all a that agree past the first k
 *                          bits (all of them when K = k)
 *   f:sbf[n]               one function: its coefficients are 0 or 1
 *   f:bf[n]<sbf>           a function of its own for each a
 *
 * WHEN NOTHING SPREADS. Let every atom that speaks of B be read, no constant
 * hold a letter x1 .. xk, all such f have k arguments, and none be bound inside
 * the scope of an element or of a bf over B. Then f may range over all of B, as
 * a bf[k]<sbf>, and nothing is split.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct letter_spread {
	explicit letter_spread(ir& g) : g(g) {}
	ir& g;
	bool may_keep = true; ///< use the case where nothing spreads
	unsigned split = 0;   ///< by how many letters the sentence was split

	/// The closed sentence @p phi without functions whose coefficients leave
	/// letters out, or nullopt when it holds what cannot be split into parts:
	/// a leaf or an atom that is not read and speaks of what is split.
	///
	/// With @p asked, phi is a formula whose free variables of this algebra are
	/// these, and it is read below `ex asked`. What comes back is satisfied by
	/// the parts (see `parts_for`) of exactly the values that satisfy phi.
	std::optional<fid> run(fid phi, const std::vector<vid>& asked = {}) {
		std::set<fid> seen;
		collect(phi, seen);
		for (vid v : asked) if (g.vars[v].letters) own.insert(v);
		if (own.empty()) return phi;
		for (vid f : own) K = std::max(K, g.vars[f].arity);
		// one block binds what is asked for: those of type sbf come first
		const bool below = std::ranges::any_of(asked, [&](vid v) {
			return !g.vars[v].letters && !g.vars[v].bool_coeffs; });
		const bool same = std::ranges::all_of(asked, [&](vid v) {
			return !g.vars[v].letters || g.vars[v].arity == K; });
		if (may_keep && same && g.C.atomless() && keeps(phi, below)) {
			for (vid f : own) g.vars[f].letters = false;
			return phi;
		}
		auto r = formula(phi);
		if (failed) return std::nullopt;
		split = K;
		return r;
	}

	/// What stands for @p v after `run`: itself, one for each bitstring of the
	/// letters x1 .. xK, or for an f:sbf with k arguments one function for each
	/// bitstring of the letters past x1 .. xk.
	std::vector<vid> parts_for(vid v) {
		if (!split) return { v };
		if (own.contains(v)) return own_parts_of(v);
		const var_info& i = g.vars[v];
		if (i.bool_coeffs || (!i.fn && !in_terms.contains(v))) return { v };
		return parts_of(v);
	}
	unsigned letters() const { return K; }

private:
	std::set<vid> own;            // the functions of type sbf
	unsigned K = 0;
	bool failed = false;
	std::map<vid, std::vector<vid>> parts;    // an element or a bf<sbf>
	std::map<vid, std::vector<vid>> own_parts;// by the bits past its letters
	std::map<tid, std::vector<tid>> tmemo;
	std::map<fid, fid> fmemo;
	std::set<vid> in_terms;       // variables that are elements of B

	size_t width() const { return size_t(1) << K; }

	void collect(fid x, std::set<fid>& seen) {
		if (!seen.insert(x).second) return;
		const fnode& n = g.f(x);
		for (vid v : n.vars) if (g.vars[v].letters) own.insert(v);
		if (n.k == fk::eq0 || n.k == fk::ne0) {
			std::set<tid> ts;
			std::vector<tid> todo{ n.a };
			while (!todo.empty()) {
				const tid t = todo.back();
				todo.pop_back();
				if (!ts.insert(t).second) continue;
				const tnode& m = g.t(t);
				if (m.k == tk::var) in_terms.insert(m.a);
				todo.insert(todo.end(), m.ch.begin(), m.ch.end());
			}
		}
		for (fid c : n.ch) collect(c, seen);
	}
	/// The conditions of the case where nothing spreads; @p inside: below a
	/// quantifier over B.
	bool keeps(fid x, bool inside) {
		const fnode& n = g.f(x);
		if (n.k == fk::eq0 || n.k == fk::ne0) return no_letters(n.a);
		if (n.k == fk::opaque) return !splits(n.a);
		// one block may bind both kinds: they commute, those of type sbf first
		for (vid v : n.vars)
			if (g.vars[v].letters && (inside || g.vars[v].arity != K))
				return false;
		for (vid v : n.vars)
			if (!g.vars[v].letters && !g.vars[v].bool_coeffs) inside = true;
		return std::ranges::all_of(n.ch, [&](fid c) { return keeps(c, inside); });
	}
	/// Does the opaque atom @p o, which is not read, speak of what is split:
	/// a function or an element?
	bool splits(uint32_t o) const {
		return std::ranges::any_of(g.opaque_fv[o], [&](vid v) {
			return g.vars[v].fn || in_terms.contains(v); });
	}
	bool no_letters(tid t) {
		std::set<tid> ts;
		std::vector<tid> todo{ t };
		while (!todo.empty()) {
			const tid x = todo.back();
			todo.pop_back();
			if (!ts.insert(x).second) continue;
			const tnode& m = g.t(x);
			if (m.k == tk::leaf) return false;
			if (m.k == tk::cst) for (size_t a = 0; a < width(); ++a)
				if (g.C.at_letters(m.a, bits(a)) != m.a) return false;
			todo.insert(todo.end(), m.ch.begin(), m.ch.end());
		}
		return true;
	}
	std::vector<bool> bits(size_t a) const {
		std::vector<bool> b;
		for (unsigned i = 0; i < K; ++i) b.push_back((a >> i) & 1);
		return b;
	}

	const std::vector<vid>& parts_of(vid v) {
		auto [it, fresh] = parts.try_emplace(v);
		if (fresh) {
			const var_info info = g.vars[v];
			for (size_t a = 0; a < width(); ++a)
				it->second.push_back(info.fn ? g.new_fn(info.name + "_"
					+ std::to_string(a), info.arity) : g.fresh(info.name));
		}
		return it->second;
	}
	const std::vector<vid>& own_parts_of(vid f) {
		auto [it, fresh] = own_parts.try_emplace(f);
		if (fresh) {
			const var_info info = g.vars[f];
			for (size_t a = 0; a < (width() >> info.arity); ++a)
				it->second.push_back(g.new_fn(info.name + "_"
					+ std::to_string(a), info.arity));
		}
		return it->second;
	}

	const std::vector<tid>& term(tid t) {
		if (auto it = tmemo.find(t); it != tmemo.end()) return it->second;
		const tnode n = g.t(t);
		std::vector<std::vector<tid>> ch;
		for (tid c : n.ch) ch.push_back(term(c));
		std::vector<tid> r;
		for (size_t a = 0; a < width(); ++a) switch (n.k) {
		case tk::zero: case tk::one: r.push_back(t); break;
		case tk::var: r.push_back(g.var(parts_of(n.a)[a])); break;
		case tk::cst: r.push_back(g.cst(g.C.at_letters(n.a, bits(a)))); break;
		case tk::leaf: failed = true; r.push_back(t); break;
		case tk::neg: r.push_back(g.neg(ch[0][a])); break;
		case tk::conj: r.push_back(g.conj(ch[0][a], ch[1][a])); break;
		case tk::disj: r.push_back(g.disj(ch[0][a], ch[1][a])); break;
		case tk::xr: r.push_back(g.xr(ch[0][a], ch[1][a])); break;
		case tk::app: {
			std::vector<tid> args;
			for (const auto& c : ch) args.push_back(c[a]);
			// a copy: the parts are new variables
			const var_info f = g.vars[n.a];
			const vid h = f.letters ? own_parts_of(n.a)[a >> f.arity]
				: f.bool_coeffs ? n.a : parts_of(n.a)[a];
			r.push_back(g.app(h, std::move(args)));
			break;
		}
		}
		return tmemo.emplace(t, std::move(r)).first->second;
	}
	fid formula(fid x) {
		if (auto it = fmemo.find(x); it != fmemo.end()) return it->second;
		const fnode n = g.f(x);
		fid r = x;
		switch (n.k) {
		case fk::eq0: case fk::ne0: {
			std::vector<fid> m;
			for (tid t : std::vector<tid>(term(n.a)))
				m.push_back(n.k == fk::eq0 ? g.eq0(t) : g.ne0(t));
			r = n.k == fk::eq0 ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::opaque:
			if (splits(n.a)) failed = true;
			break;
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(formula(c));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: case fk::all: {
			std::vector<vid> vs;
			for (vid v : n.vars) {
				const var_info info = g.vars[v];
				if (info.letters) {
					const auto& p = own_parts_of(v);
					vs.insert(vs.end(), p.begin(), p.end());
				} else if (info.bool_coeffs || (!info.fn && !in_terms.contains(v)))
					vs.push_back(v);
				else {
					const auto& p = parts_of(v);
					vs.insert(vs.end(), p.begin(), p.end());
				}
			}
			const fid b = formula(n.ch[0]);
			r = n.k == fk::ex ? g.ex(std::move(vs), b) : g.all(std::move(vs), b);
			break;
		}
		default: break;
		}
		fmemo.emplace(x, r);
		return r;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__
