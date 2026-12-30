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
 * SPREADING. K is the greatest arity connected through bound elements
 * or unrestricted functions. An element b of B is U_a b_a X^a over the bitstrings a of the
 * letters X = x1 .. xK, with parts b_a in A, and the operations act on each
 * part alone. A free element or stream read has its given parts at the
 * points of 0 and 1. A bound element has 2^K new variables, and `t = 0`
 * says that all parts are 0. In the part a the letters are the bits of a, and
 * f(t)_a is f(t_a) for one and the same f with coefficients in A. What comes
 * out is decided in B itself.
 *
 *   function               its values in the part a
 *   f:sbf, k arguments     one function for all a that agree past the first k
 *                          bits (all of them when K = k)
 *   f:sbf[n]               one function: its coefficients are 0 or 1
 *   f:bf<sbf>[n->1]        a function of its own for each a
 *
 * WHEN NOTHING SPREADS. Let every atom that speaks of B be read, no constant
 * hold a letter x1 .. xk, all such f have k arguments, and none be bound inside
 * the scope of an element or of a bf over B. Then f may range over all of B, as
 * a bf<sbf>[k->1], and nothing is split.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__

#include "so_ops.h"
#include <tuple>

namespace idni::tau_lang::second_order {

struct letter_spread {
	explicit letter_spread(ir& g) : g(g) {}
	ir& g;
	bool may_keep = true; ///< use the case where nothing spreads
	unsigned split = 0;   ///< by how many letters the sentence was split
	/// Exact support, when the algebra exposes the letters of constants.
	std::function<std::optional<std::set<std::string>>(cid)> letters;

	/// A part of a parameter is read back at the same point of its letters.
	struct projection { tid term; std::vector<bool> bits; };
	std::map<tid, projection> projections;

	/// The formula @p phi without bound functions whose coefficients leave
	/// letters out. A binder in an unread term stays for the tree expansion.
	///
	/// With @p asked, phi is a formula whose free variables of this algebra are
	/// these, and it is read below `ex asked`. What comes back is satisfied by
	/// the parts (see `parts_for`) of exactly the values that satisfy phi.
	std::optional<fid> run(fid phi, const std::vector<vid>& asked = {}) {
		collect(phi);
		for (vid v : asked) if (g.vars[v].letters) own.insert(v);
		if (own.empty()) return phi;
		outside = g.fv(phi);
		for (vid v : asked) outside.erase(v);
		for (vid f : own) K = std::max(K, g.vars[f].arity);
		// A finite product has one residual algebra of a fixed width.
		// A solution reserves its argument letters across all unknowns.
		// In a closed block the old split also checks opaque occurrences
		// outside the affected atoms. Keep that refusal boundary.
		const bool local = asked.empty() && g.C.atomless() && !(outside.empty() && unread);
		if (local || !outside.empty()) components(phi, local);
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
		if (!divides(v)) return { v };
		return parts_of(v);
	}

private:
	varset outside;              // parameters, including reads of streams
	std::map<vid, unsigned> widths;
	std::map<fid, unsigned> affected;
	std::set<vid> own;            // the functions of type sbf
	unsigned K = 0;
	bool failed = false, unread = false;
	std::map<vid, std::vector<vid>> parts;    // an element or a bf<sbf>
	using positions = std::optional<std::vector<unsigned>>;
	std::map<std::tuple<tid, unsigned, positions>, std::vector<tid>> tmemo;
	std::map<std::pair<tid, std::vector<bool>>, tid> projected;
	std::set<vid> in_terms;       // variables that are elements of B

	void collect(fid phi) {
		std::unordered_set<tid> seen;
		g.visit(phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (n.k == fk::opaque && !g.opaque_fv[n.a].empty()) unread = true;
			for (vid v : n.vars) if (g.vars[v].letters) own.insert(v);
			if (n.is_atom()) g.visit(n.a, [&](tid t) {
				if (!seen.insert(t).second) return false;
				if (g.t(t).k == tk::var) in_terms.insert(g.t(t).a);
				if (g.t(t).k == tk::leaf && !g.leaf_fv[g.t(t).a].empty()) unread = true;
				return true;
			});
			return true;
		});
	}
	/// Only bound elements and functions carry a split from one atom to
	/// another. A parameter keeps its value in every other atom.
	void components(fid phi, bool local) {
		union_find_by_less<vid> groups;
		std::map<fid, vid> head;
		g.visit(phi, [&](fid x) {
			if (!g.f(x).is_atom()) return true;
			const auto h = ops::connect(groups, g.fv(x), [&](vid v) {
				return !outside.contains(v) && !g.vars[v].bool_coeffs; });
			if (h) head.emplace(x, *h);
			return true;
		});
		std::map<vid, unsigned> greatest;
		for (vid v : own) {
			auto& width = greatest[groups.root(v)];
			width = local ? std::max(width, g.vars[v].arity) : K;
		}
		for (const auto& [x, v] : head)
			if (auto i = greatest.find(groups.root(v)); i != greatest.end())
				affected.emplace(x, i->second);
		for (const auto& [v, _] : groups)
			if (auto i = greatest.find(groups.root(v)); i != greatest.end())
				widths.emplace(v, i->second);
	}
	bool divides(vid v) const {
		if (!widths.empty() && !widths.contains(v)) return false;
		return !g.vars[v].bool_coeffs && (g.vars[v].fn || in_terms.contains(v));
	}
	bool independent(fid x) const {
		return !widths.empty() && !affected.contains(x);
	}

	// These are universal checks. The first failure ends the whole
	// check, so a second visit can only follow a successful one.
	std::unordered_set<fid, id_hash> checked[2];
	std::unordered_set<tid> checked_terms;
	/// The conditions of the case where nothing spreads; @p inside: below a
	/// quantifier over B.
	bool keeps(fid x, bool inside) {
		if (!checked[inside].insert(x).second) return true;
		const fnode& n = g.f(x);
		if (n.is_atom()) return independent(x) || no_letters(n.a);
		if (n.k == fk::opaque) return !splits(n.a);
		// one block may bind both kinds: they commute, those of type sbf first
		for (vid v : n.vars)
			if (g.vars[v].letters && (inside || g.vars[v].arity != K))
				return false;
		for (vid v : n.vars)
			if (!g.vars[v].letters && divides(v)) inside = true;
		return std::ranges::all_of(n.ch, [&](fid c) { return keeps(c, inside); });
	}
	/// Does the opaque atom @p o, which is not read, speak of what is split:
	/// a function or an element?
	bool splits(uint32_t o) const {
		return std::ranges::any_of(g.opaque_fv[o], [&](vid v) {
			return divides(v); });
	}
	bool no_letters(tid t) {
		bool found = false;
		g.visit(t, [&](tid x) {
			if (!checked_terms.insert(x).second) return false;
			const tnode& m = g.t(x);
			found = m.k == tk::leaf || ((m.k == tk::var || m.k == tk::app)
				&& outside.contains(m.a) && !g.vars[m.a].bool_coeffs)
				|| (m.k == tk::cst && g.C.at_letters(m.a, std::vector<bool>(K)) != m.a);
			return !found;
		}, found);
		return !found;
	}
	const std::vector<vid>& parts_of(vid v) {
		auto [it, fresh] = parts.try_emplace(v);
		if (fresh) {
			const var_info info = g.vars[v];
			const unsigned kept = info.letters ? info.arity : 0;
			const unsigned k = widths.empty() ? K : widths.at(v);
			for (point p(k - kept); p; ++p)
				it->second.push_back(info.fn ? g.new_fn(info.name + "_"
					+ std::to_string(p.index), info.arity) : g.fresh(info.name));
		}
		return it->second;
	}

	/// An element whose value comes from outside this block. Its projection
	/// is fixed, including when the element is the value of a free function.
	tid project(tid t, const point& p) {
		auto [it, fresh] = projected.try_emplace(std::pair{ t, p.bits });
		if (fresh) {
			it->second = g.var(g.fresh("part"));
			projections.emplace(it->second, projection{ t, p.bits });
		}
		return it->second;
	}

	tid application(vid v, std::vector<tid> args, const point& p) {
		const auto& f = g.vars[v];
		if (f.bool_coeffs) return g.app(v, std::move(args));
		if (!outside.contains(v)) {
			const auto i = f.letters ? p.tail(f.arity) : p.index;
			const vid h = parts_of(v)[i];
			return g.app(h, std::move(args));
		}
		if (f.letters) {
			for (size_t i = args.size(); i < p.bits.size(); ++i)
				args.push_back(p.bits[i] ? g.one() : g.zero());
			return g.app(v, std::move(args));
		}
		return g.table_at(args, [&](const auto& bits) {
			std::vector<tid> at;
			for (bool b : bits) at.push_back(b ? g.one() : g.zero());
			return project(g.app(v, std::move(at)), p);
		});
	}

	// If every application uses one table in all parts, only constants
	// can distinguish parts. Pick one representative for each assignment
	// of their letters. An ordinary element, a parameter or a table with
	// separate coefficients in different parts still needs the full split.
	positions support(tid t, unsigned k) const {
		if (!letters) return {};
		std::set<std::string> names;
		bool dense = false;
		g.visit(t, [&](tid x) {
			const auto& n = g.t(x);
			if (n.k == tk::var || n.k == tk::leaf) dense = true;
			if (n.k == tk::app) {
				const auto& f = g.vars[n.a];
				dense = !f.bool_coeffs && (!f.letters || f.arity != k || outside.contains(n.a));
			}
			if (n.k == tk::cst) {
				if (auto l = letters(n.a)) names.insert(l->begin(), l->end());
				else dense = true;
			}
			return !dense;
		}, dense);
		if (dense) return {};
		std::vector<unsigned> active;
		for (unsigned i = 0; i < k; ++i)
			if (names.contains("x" + std::to_string(i + 1))) active.push_back(i);
		if (active.size() == k) return {};
		return active;
	}

	const std::vector<tid>& term(tid t, unsigned k, const positions& active) {
		const auto key = std::tuple{ t, k, active };
		if (auto it = tmemo.find(key); it != tmemo.end()) return it->second;
		const tnode& n = g.t(t);
		std::vector<const std::vector<tid>*> ch;
		for (tid c : n.ch) ch.push_back(&term(c, k, active));
		std::vector<tid> r;
		point p(active ? active->size() : k);
		auto at = [&](size_t i) { return (*ch[i])[p.index]; };
		for (; p; ++p) switch (n.k) {
		case tk::zero: case tk::one: r.push_back(t); break;
		case tk::var:
			r.push_back(outside.contains(n.a) ? project(t, p)
				: g.var(parts_of(n.a)[p.index]));
			break;
		case tk::cst: {
			if (!active) r.push_back(g.cst(g.C.at_letters(n.a, p.bits)));
			else {
				std::vector<bool> bits(k);
				for (size_t i = 0; i < active->size(); ++i) bits[(*active)[i]] = p.bits[i];
				r.push_back(g.cst(g.C.at_letters(n.a, bits)));
			}
			break;
		}
		case tk::leaf:
			if (std::ranges::any_of(g.leaf_fv[n.a], [&](vid v) {
				return !outside.contains(v); })) failed = true;
			r.push_back(project(t, p));
			break;
		case tk::neg: r.push_back(g.neg(at(0))); break;
		case tk::conj: r.push_back(g.conj(at(0), at(1))); break;
		case tk::disj: r.push_back(g.disj(at(0), at(1))); break;
		case tk::xr: r.push_back(g.xr(at(0), at(1))); break;
		case tk::app: {
			std::vector<tid> args;
			for (const auto* c : ch) args.push_back((*c)[p.index]);
			r.push_back(application(n.a, std::move(args), p));
			break;
		}
		}
		return tmemo.emplace(key, std::move(r)).first->second;
	}
	fid formula(fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (n.is_atom() && independent(x)) return x;
			if (n.is_atom()) return g.junction(n.k == fk::eq0 ? fk::conj : fk::disj,
				[&] { std::vector<fid> m;
					const unsigned k = widths.empty() ? K : affected.at(x);
					for (tid t : term(n.a, k, support(n.a, k))) m.push_back(g.atom(n.k, t));
					return m; }());
			if (n.k == fk::opaque && splits(n.a)) failed = true;
			if (!n.binds()) return g.over(x, self);
			std::vector<vid> vs;
			for (vid v : n.vars) {
				if (!divides(v)) { vs.push_back(v); continue; }
				const auto& p = parts_of(v);
				vs.insert(vs.end(), p.begin(), p.end());
			}
			return g.quant(n.k, vs, self(n.ch[0]));
		})(phi);
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LETTERS_H__
