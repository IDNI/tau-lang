// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_operators.h
 * @brief Elimination of quantifiers over operators: maps from one Boolean
 * algebra A to another one, C, or to A itself, that keep
 *
 *   hemi    0 and the union: h(0) = 0, h(x | y) = h(x) | h(y),
 *   hom     every Boolean operation, 0 and 1,
 *   xhemi   0 and the ring sum: h(x ^ y) = h(x) ^ h(y).
 *
 * `operator_eliminator::run(phi)` returns a formula without the quantifiers
 * `ex h`, `all h` of phi, equivalent to it in every pair of algebras, or says
 * which operator it cannot remove and why. `all h phi` is `!ex h !phi`. The
 * quantifiers are first narrowed as far as they go. Then, for the operators
 * of one block:
 *
 *   one direction  every application of a hemi only helps when it shrinks, or
 *                  only when it grows: h is 0, or the greatest hemimorphism,
 *                  1 at every nonzero argument.
 *   values         no variable bound by an inner quantifier sits in an
 *                  argument: h(t_1), .., h(t_n) get names y_1, .., y_n and the
 *                  condition that some operator has these values. It is
 *                    hemi   t_j <= U_I t_i   ->  y_j <= U_I y_i, all j and I
 *                    hom    t^a = 0          ->  y^a = 0, all minterms a
 *                    xhemi  S_I t_i = 0      ->  S_I y_i = 0, all I
 *                  and holds in every Boolean algebra.
 *   types          the same, for a closed sentence over atomless algebras:
 *                  decided without writing the condition (so_types.h).
 *   columns        A is finite with the atoms e_1, .., e_N: h is given by the
 *                  N elements h(e_p) of C, whatever quantifiers phi has.
 *
 * What is left is refused, and that is the shape `ex h .. all x .. h(..x..)`
 * over an A that is not finite: with two operators over an atomless algebra it
 * is undecidable (docs/design/operators.md).
 * Whether a formula is accepted never depends on its size: past
 * `operator_options::written` clauses the condition is stated with
 * quantifiers over selectors in place of the 2^n index sets.
 *
 * This runs before the elimination of functions (so_eliminate.h), so that no
 * rule for functions, for which f(t) = t f(1) | t' f(0), ever meets an
 * operator, for which this is false. A function of the formula is here an
 * unknown like any other.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_OPERATORS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_OPERATORS_H__

#include "so_types.h"

namespace idni::tau_lang::second_order {

/// The switches exist for the tests, which run each rule on its own.
struct operator_options {
	bool direction = true, values = true, types = true, columns = true;
	/// Clauses of one condition that are written out; beyond, it is stated
	/// with selectors. Not measured.
	size_t written = 512;
	/// Clauses of the conditions up to which naming the values is preferred to
	/// the columns of a finite domain. Not measured.
	size_t before_columns = 32;
};

struct operator_stats {
	size_t direction = 0, values = 0, types = 0, columns = 0, selectors = 0;
};

/// Why an operator stays.
struct operator_refusal {
	enum class reason {
		argument, ///< a variable bound inside sits in an argument
		unread    ///< the operator is applied in a term that is not read
	} why = reason::argument;
	/// The operator, and what stands in the argument: `the variable x`, or
	/// `a value of the operator g`.
	std::string op, var{};
};

struct operator_eliminator {
	using vids = std::vector<vid>;
	using vidset = std::set<vid>;

	operator_eliminator(ir& g, algebras& A, operator_options o = {})
		: g(g), op(g), A(A), o(o) {}
	ir& g;
	ops op;
	algebras& A;
	operator_options o;
	operator_stats st;
	std::optional<operator_refusal> refused{};
	/// What the variables made here stand for, in the words of a refusal.
	std::map<vid, std::string> stands_for{};

	/// @p phi without its quantifiers over operators, or nullopt, and then
	/// `refused` tells about one of them.
	std::optional<fid> run(fid phi) {
		std::map<fid, std::optional<fid>> memo;
		vidset shared;
		return all_rec(defined(apart(phi, shared)), memo);
	}
	/// The condition that some operator has the values of @p t.
	fid condition(const op_table& t) {
		std::vector<fid> out;
		op_table s = distinct(t, out);
		size_t left = o.written;
		std::vector<fid> cs;
		if (clauses(s, cs, left)) {
			out.insert(out.end(), cs.begin(), cs.end());
			return g.conj(std::move(out));
		}
		++st.selectors;
		out.push_back(by_selectors(s));
		return g.conj(std::move(out));
	}

private:
	// --- the walk ----------------------------------------------------------------

	std::optional<fid> all_rec(fid phi, std::map<fid, std::optional<fid>>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		if (n.k == fk::ex || n.k == fk::all)
			if (auto d = closed(n.k == fk::ex ? phi : g.neg(phi)))
				return memo[phi] = *d == (n.k == fk::ex) ? g.T() : g.F();
		std::optional<fid> r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) {
				auto x = all_rec(c, memo);
				if (!x) return memo[phi] = std::nullopt;
				m.push_back(*x);
			}
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			auto body = all_rec(n.ch[0], memo);
			if (!body) return memo[phi] = std::nullopt;
			vidset H;
			vids xs;
			for (vid v : n.vars) if (g.is_op(v)) H.insert(v); else xs.push_back(v);
			const bool ex = n.k == fk::ex;
			if (H.empty()) r = ex ? g.ex(xs, *body) : g.all(xs, *body);
			else {
				r = block(H, { xs.begin(), xs.end() },
					narrowed(ex ? *body : defined(g.neg(*body))));
				if (r && !ex) r = g.neg(*r);
			}
		}
		return memo[phi] = r;
	}

	/// The truth of a sentence whose quantifiers are all `ex`, those of the
	/// operators included, where the sets of types can tell it. A block inside
	/// it sees the elements bound further out as given ones, and names values.
	std::optional<bool> closed(fid phi) {
		if (!o.types || !g.fv(phi).empty()) return std::nullopt;
		vidset H, M, shared;
		std::map<fid, fid> memo;
		const fid body = opened(apart(defined(phi), shared), H, M, memo);
		if (!shared.empty()) return std::nullopt;
		if (H.empty() || !bound_in(body).empty() || op.hidden_in_leaf(body, H))
			return std::nullopt;
		std::vector<op_table> tables;
		vidset names;
		const fid named = with_names(H, body, tables, names);
		type_elimination e(g, A);
		const auto r = e.decide(named, tables);
		if (r) ++st.types;
		return r;
	}
	/// phi without its quantifiers `ex` that no `all` encloses; phi is apart.
	fid opened(fid phi, vidset& H, vidset& M, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(opened(c, H, M, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex) {
			for (vid v : n.vars) (g.is_op(v) ? H : M).insert(v);
			r = opened(n.ch[0], H, M, memo);
		}
		memo.emplace(phi, r);
		return r;
	}

	// --- definitions ---------------------------------------------------------------

	/// phi with h(t) in place of a y that is quantified only to name it, as in
	/// `ex y (y = h(t) && psi)` or `all y (y != h(t) || psi)`. Where y stands in
	/// a term that is not read the name stays, bound by `ex`, which says the
	/// same as `all` here.
	fid defined(fid phi) {
		std::map<fid, fid> memo;
		return defined(phi, memo);
	}
	fid defined(fid phi, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(defined(c, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			const bool ex = n.k == fk::ex;
			r = defined(n.ch[0], memo);
			vids left = n.vars;
			for (bool again = true; again; ) {
				again = false;
				for (size_t i = left.size(); i-- > 0; ) {
					const auto t = definition(left[i], r, ex);
					if (!t) continue;
					substitution s;
					s.vars[left[i]] = *t;
					auto x = op.subst(r, s);
					if (!x) continue;
					r = *x;
					left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
					again = true;
				}
			}
			r = names_kept(left, r, ex);
			r = ex ? g.ex(left, r) : g.all(left, r);
		}
		memo.emplace(phi, r);
		return r;
	}
	/// @p phi, in the scope of the quantifier over @p vs, with each v of them
	/// that has a definition bound right around its use, by `ex`; it leaves vs.
	/// A name that another definition uses is bound outside that one.
	fid names_kept(vids& vs, fid phi, bool ex) {
		std::map<vid, tid> defs;
		for (vid v : vs) if (auto t = definition(v, phi, ex)) defs.emplace(v, *t);
		std::vector<fid> rest;
		vids inner; // from the inside out
		while (true) {
			auto it = std::ranges::find_if(defs, [&](const auto& d) {
				return std::ranges::none_of(defs, [&](const auto& e) {
					return e.first != d.first && g.mentions_t(e.second, d.first); });
			});
			if (it == defs.end()) break;
			inner.push_back(it->first);
			defs.erase(it);
		}
		if (inner.empty()) return phi;
		std::vector<fid> eqs;
		for (vid v : inner) eqs.push_back(g.eq(g.var(v), *definition(v, phi, ex)));
		for (fid c : members(phi, ex ? fk::conj : fk::disj))
			if (std::ranges::find(eqs, ex ? c : g.neg(c)) == eqs.end())
				rest.push_back(c);
		fid r = ex ? g.conj(std::move(rest)) : g.disj(std::move(rest));
		for (size_t i = 0; i < inner.size(); ++i) {
			r = g.ex({ inner[i] }, g.conj(eqs[i], r));
			std::erase(vs, inner[i]);
		}
		return r;
	}
	std::vector<fid> members(fid phi, fk k) {
		return g.f(phi).k == k ? g.f(phi).ch : std::vector<fid>{ phi };
	}
	/// The h(t) that v is defined as in `ex v phi` (`all v phi`).
	std::optional<tid> definition(vid v, fid phi, bool ex) {
		const tid x = g.var(v);
		for (fid c : members(phi, ex ? fk::conj : fk::disj)) {
			const fnode n = g.f(c);
			if (n.k != (ex ? fk::eq0 : fk::ne0)) continue;
			const tnode t = g.t(n.a);
			if (t.k != tk::xr) continue;
			for (size_t i = 0; i < 2; ++i) {
				const tid a = t.ch[1 - i];
				if (t.ch[i] == x && g.t(a).k == tk::app && g.is_op(g.t(a).a)
					&& !g.mentions_t(a, v)) return a;
			}
		}
		return std::nullopt;
	}

	// --- narrowing -----------------------------------------------------------------

	static bool meets(const varset& a, const vidset& b) {
		return std::ranges::any_of(b, [&](vid v) { return a.contains(v); });
	}
	/// Every quantifier over as little as it can be without copying a member.
	fid narrowed(fid phi) {
		std::map<fid, fid> memo;
		return narrow(phi, memo);
	}
	fid narrow(fid phi, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(narrow(c, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			r = narrow(n.ch[0], memo);
			// one variable after the other: each has a scope of its own
			for (size_t i = n.vars.size(); i-- > 0; ) r = push(n.k, n.vars[i], r);
		}
		memo.emplace(phi, r);
		return r;
	}
	fid quant(fk k, vid v, fid body) {
		return k == fk::ex ? g.ex({ v }, body) : g.all({ v }, body);
	}
	fid push(fk k, vid v, fid body) {
		if (!g.mentions(body, v)) return body;
		const fnode n = g.f(body);
		if (n.k == (k == fk::ex ? fk::disj : fk::conj)) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(push(k, v, c));
			return n.k == fk::disj ? g.disj(std::move(m)) : g.conj(std::move(m));
		}
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> out, in;
			for (fid c : n.ch) (g.mentions(c, v) ? in : out).push_back(c);
			auto all = [&](std::vector<fid> m) {
				return n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			};
			const fid kept = in.size() == 1 ? push(k, v, in[0])
				: quant(k, v, all(in));
			if (out.empty()) return kept;
			out.push_back(kept);
			return all(std::move(out));
		}
		// ex x ex y: x may go on where y does not hold it
		if (n.k == k) {
			const fid inner = push(k, v, n.ch[0]);
			fid r = inner;
			for (size_t i = n.vars.size(); i-- > 0; ) r = quant(k, n.vars[i], r);
			return r;
		}
		return quant(k, v, body);
	}

	// --- the block -------------------------------------------------------------------

	/// `ex M ex H phi` without H; phi has no quantifier over operators.
	std::optional<fid> block(vidset H, vidset M, fid phi) {
		while (true) {
			std::erase_if(H, [&](vid h) { return !g.mentions(phi, h); });
			std::erase_if(M, [&](vid v) { return !g.mentions(phi, v); });
			if (H.empty()) return ex(M, phi);
			const fnode n = g.f(phi);
			if (n.k == fk::disj) {
				std::vector<fid> m;
				for (fid c : n.ch) {
					auto r = block(H, M, c);
					if (!r) return r;
					m.push_back(*r);
				}
				return g.disj(std::move(m));
			}
			if (n.k == fk::ex) {
				M.insert(n.vars.begin(), n.vars.end());
				phi = n.ch[0];
				continue;
			}
			if (n.k == fk::conj) {
				vidset HM = H;
				HM.insert(M.begin(), M.end());
				const auto groups = grouped(n.ch, HM);
				if (groups.size() > 1) {
					std::vector<fid> m;
					for (const auto& s : groups) {
						auto r = block(H, M, g.conj(s));
						if (!r) return r;
						m.push_back(*r);
					}
					return g.conj(std::move(m));
				}
			}
			for (vid h : H) if (op.hidden_in_leaf(phi, { h })) {
				refused = { operator_refusal::reason::unread, g.vars[h].name };
				return std::nullopt;
			}
			if (o.direction)
				if (auto r = direction(H, M, phi)) { phi = *r; continue; }
			vids front;
			std::map<fid, fid> lifted;
			vidset shared;
			phi = apart(phi, shared);
			phi = lift(phi, argument_vars(phi, H), front, lifted, shared);
			if (!front.empty()) { M.insert(front.begin(), front.end()); continue; }
			// a finite domain: its columns, unless few values are simpler
			vidset named, cols;
			for (vid h : H) (by_columns(h, phi) ? cols : named).insert(h);
			for (vid h : named)
				if (auto v = blocked(h, phi)) {
					refused = { operator_refusal::reason::argument,
						g.vars[h].name, said(*v) };
					return std::nullopt;
				}
			for (vid h : cols) phi = columns(h, phi, M);
			if (named.empty()) return ex(M, phi);
			if (!cols.empty()) { H = named; continue; }
			return by_values(H, M, phi);
		}
	}
	fid ex(const vidset& M, fid phi) {
		return narrowed(g.ex({ M.begin(), M.end() }, phi));
	}
	/// The members grouped by the variables of V they share.
	std::vector<std::vector<fid>> grouped(const std::vector<fid>& ms, const vidset& V) {
		std::vector<size_t> root(ms.size());
		std::iota(root.begin(), root.end(), size_t(0));
		std::function<size_t(size_t)> find = [&](size_t i) {
			return root[i] == i ? i : root[i] = find(root[i]); };
		std::map<vid, size_t> first;
		for (size_t i = 0; i < ms.size(); ++i)
			for (vid v : varset(g.fv(ms[i]))) if (V.contains(v)) {
				auto [it, fresh] = first.try_emplace(v, i);
				if (!fresh) root[find(i)] = find(it->second);
			}
		std::map<size_t, std::vector<fid>> by;
		for (size_t i = 0; i < ms.size(); ++i) by[find(i)].push_back(ms[i]);
		std::vector<std::vector<fid>> out;
		for (auto& [_, m] : by) out.push_back(std::move(m));
		return out;
	}
	vidset argument_vars(fid phi, const vidset& H) {
		vidset out;
		for (tid a : op.apps_of(phi, H)) {
			const varset& s = g.fv_t(g.t(a).ch[0]);
			out.insert(s.begin(), s.end());
		}
		return out;
	}
	vidset bound_in(fid phi) {
		vidset out;
		std::set<fid> seen;
		std::vector<fid> todo{ phi };
		while (!todo.empty()) {
			const fid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			const fnode& n = g.f(x);
			out.insert(n.vars.begin(), n.vars.end());
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
		return out;
	}
	/// phi with a variable of its own for every quantifier, see binders_apart.
	fid apart(fid phi, vidset& shared) {
		binders_apart b(g, op);
		phi = b.run(phi);
		for (auto [now, before] : b.renamed) stands_for[now] = said(before);
		shared = std::move(b.shared);
		return phi;
	}
	/// Another variable like @p v.
	vid again(vid v) {
		const vid w = g.again(v);
		stands_for[w] = said(v);
		return w;
	}
	std::string said(vid v) const {
		auto it = stands_for.find(v);
		return it != stands_for.end() ? it->second
			: "the variable " + g.vars[v].name;
	}
	/// A name for a value of the operator @p h.
	vid value_name(vid h) {
		const vid y = g.fresh(g.vars[h].name, g.vars[h].sort);
		stands_for[y] = "a value of the operator " + g.vars[h].name;
		return y;
	}
	/// A variable bound in phi that sits in an argument of h.
	std::optional<vid> blocked(vid h, fid phi) {
		const vidset bound = bound_in(phi);
		for (vid v : argument_vars(phi, { h })) if (bound.contains(v)) return v;
		return std::nullopt;
	}
	/// The quantifiers `ex v`, v in V, that no `all` encloses go to the front,
	/// under fresh names. phi is apart, and a name in a term that is not read
	/// is kept, unless it is in @p shared.
	fid lift(fid phi, const vidset& V, vids& front, std::map<fid, fid>& memo,
		const vidset& shared)
	{
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(lift(c, V, front, memo, shared));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex) {
			r = lift(n.ch[0], V, front, memo, shared);
			vids stay;
			for (vid v : n.vars) {
				substitution s;
				vid w = v;
				if (V.contains(v) && !g.is_fn(v)) {
					w = again(v);
					s.vars[v] = g.var(w);
				}
				auto b = s.empty() ? std::nullopt : op.subst(r, s);
				if (b) { r = *b; front.push_back(w); }
				else if (!s.empty() && op.hidden_in_leaf(r, { v })
					&& !shared.contains(v)) front.push_back(v);
				else stay.push_back(v);
			}
			r = g.ex(stay, r);
		}
		memo.emplace(phi, r);
		return r;
	}

	// --- terms ------------------------------------------------------------------------

	/// phi with every atom rewritten by @p fn.
	template <typename Fn>
	fid map_atoms(fid phi, Fn&& fn) {
		std::map<fid, fid> memo;
		return map_atoms_rec(phi, fn, memo);
	}
	template <typename Fn>
	fid map_atoms_rec(fid phi, Fn& fn, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		switch (n.k) {
		case fk::eq0: case fk::ne0: r = fn(phi); break;
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(map_atoms_rec(c, fn, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: r = g.ex(n.vars, map_atoms_rec(n.ch[0], fn, memo)); break;
		case fk::all: r = g.all(n.vars, map_atoms_rec(n.ch[0], fn, memo)); break;
		default: break;
		}
		memo.emplace(phi, r);
		return r;
	}
	std::vector<tid> apps_in(fid atom, vid h) { return op.apps_of(atom, { h }); }

	/// The atoms of phi with each h(t) replaced by its value, where h is given
	/// by pairs: h(t) joins, by union or by ring sum, the image[p] of the p
	/// whose block[p] meets t. Where that is not known, the part of p gets a
	/// name; the name has one value for each t, so this is exact under any
	/// quantifier and in both polarities. The names for a t that holds no
	/// variable bound in phi go to @p M and are defined once, the others are
	/// bound at the atom.
	fid by_pairs(vid h, fid phi, const std::vector<tid>& block,
		const std::vector<tid>& image, vidset& M)
	{
		const bool sum = g.vars[h].op == opkind::xhemi;
		const vidset bound = bound_in(phi);
		std::map<tid, tid> known; // the values at the t of the front
		std::vector<fid> front;
		auto value = [&](tid t, vids& names, std::vector<fid>& defs) {
			tid r = g.zero();
			for (size_t p = 0; p < block.size(); ++p) {
				const tid m = g.conj(block[p], t);
				const fid no = g.eq0(m), yes = g.ne0(m);
				tid z = image[p];
				if (no == g.T() || z == g.zero()) continue;
				if (yes != g.T()) {
					names.push_back(value_name(h));
					z = g.var(names.back());
					defs.push_back(g.disj(g.conj(yes, g.eq(z, image[p])),
						g.conj(no, g.eq0(z))));
				}
				r = sum ? g.xr(r, z) : g.disj(r, z);
			}
			return r;
		};
		phi = map_atoms(phi, [&](fid atom) {
			substitution s;
			vids names;
			vidset inner = bound;
			std::vector<fid> defs;
			for (tid a : apps_in(atom, h)) { // innermost first
				const tid t = subst(g.t(a).ch[0], s);
				if (meets(g.fv_t(t), inner)) {
					s.apps[a] = value(t, names, defs);
					inner.insert(names.begin(), names.end());
					continue;
				}
				auto it = known.find(t);
				if (it == known.end()) {
					vids ns;
					it = known.emplace(t, value(t, ns, front)).first;
					M.insert(ns.begin(), ns.end());
				}
				s.apps[a] = it->second;
			}
			if (s.empty()) return atom;
			defs.push_back(*op.subst(atom, s));
			return g.ex(std::move(names), g.conj(std::move(defs)));
		});
		front.push_back(phi);
		return g.conj(std::move(front));
	}
	tid subst(tid t, const substitution& s) {
		auto r = op.subst(t, s);
		return r ? *r : t; // only applications are replaced: it cannot fail
	}

	// --- one direction -------------------------------------------------------------------

	/// Replaces a hemi that may be 0 everywhere, or as large as can be.
	std::optional<fid> direction(const vidset& H, vidset& M, fid phi) {
		struct can { bool shrink = true, grow = true; };
		std::map<vid, can> may;
		for (vid h : H) may[h] = { g.vars[h].op == opkind::hemi,
			g.vars[h].op == opkind::hemi };
		// up: the place likes a larger value; down: a smaller one
		std::set<std::tuple<tid, bool, bool>> seen;
		std::function<void(tid, bool, bool)> read = [&](tid t, bool up, bool down) {
			if (!seen.insert({ t, up, down }).second) return;
			const std::vector<tid> outer = outer_apps(t);
			const auto opened = op.open_applications(t, outer);
			for (tid a : outer) {
				// nothing is known of a term that is not opened
				const int d = opened ? op.polarity(opened->t,
					opened->element.at(a)) : 0;
				if (d == 2) continue;
				const bool u = d == 1 ? up : d == -1 ? down : true;
				const bool w = d == 1 ? down : d == -1 ? up : true;
				const tnode n = g.t(a);
				if (H.contains(n.a)) {
					if (u) may[n.a].shrink = false;
					if (w) may[n.a].grow = false;
				}
				const opkind k = g.vars[n.a].op;
				const bool monotone = k == opkind::hemi || k == opkind::hom;
				for (tid c : n.ch) read(c, monotone ? u : true, monotone ? w : true);
			}
		};
		std::set<fid> met;
		std::vector<fid> todo{ phi };
		while (!todo.empty()) {
			const fid x = todo.back();
			todo.pop_back();
			if (!met.insert(x).second) continue;
			const fnode n = g.f(x);
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
			if (n.k == fk::eq0) read(n.a, false, true);
			else if (n.k == fk::ne0) read(n.a, true, false);
		}
		for (const auto& [h, c] : may) if (c.shrink || c.grow) {
			++st.direction;
			if (c.shrink) return by_pairs(h, phi, {}, {}, M);
			return by_pairs(h, phi, { g.one() }, { g.one() }, M);
		}
		return std::nullopt;
	}
	/// The applications in t that are in no argument of another one.
	std::vector<tid> outer_apps(tid t) {
		std::vector<tid> out, todo{ t };
		std::set<tid> seen;
		while (!todo.empty()) {
			const tid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			const tnode& n = g.t(x);
			if (n.k == tk::app) out.push_back(x);
			else todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
		return out;
	}

	// --- columns ---------------------------------------------------------------------------

	bool by_columns(vid h, fid phi) {
		if (!o.columns || !A.atoms(g.vars[h].domain)) return false;
		if (!o.values || blocked(h, phi)) return true;
		op_table t{ h, {}, {} };
		for (tid a : op.apps_of(phi, { h })) {
			t.at.push_back(g.t(a).ch[0]);
			t.value.push_back(a);
		}
		std::vector<fid> cs;
		size_t left = o.before_columns;
		t = distinct(t, cs);
		return !clauses(t, cs, left);
	}
	fid columns(vid h, fid phi, vidset& M) {
		++st.columns;
		const auto info = g.vars[h];
		std::vector<tid> block, image;
		for (unsigned p = 0; p < A.atoms(info.domain); ++p) {
			const vid c = value_name(h);
			M.insert(c);
			block.push_back(g.cst(A.atom(info.domain, p)));
			image.push_back(g.var(c));
		}
		phi = by_pairs(h, phi, block, image, M);
		if (info.op != opkind::hom) return phi;
		std::vector<fid> parts{ phi };
		tid all = g.zero();
		for (size_t p = 0; p < image.size(); ++p) {
			parts.push_back(g.eq0(g.conj(all, image[p])));
			all = g.disj(all, image[p]);
		}
		parts.push_back(g.eq0(g.neg(all)));
		return g.conj(std::move(parts));
	}

	// --- values -----------------------------------------------------------------------------

	/// phi with names for the values of the operators H, by operator.
	fid with_names(const vidset& H, fid phi, std::vector<op_table>& tables,
		vidset& names)
	{
		substitution s;
		for (tid a : op.apps_of(phi, H)) { // innermost first
			const vid h = g.t(a).a;
			auto it = std::ranges::find(tables, h, &op_table::h);
			if (it == tables.end())
				it = tables.insert(tables.end(), op_table{ h, {}, {} });
			const vid y = value_name(h);
			names.insert(y);
			it->at.push_back(subst(g.t(a).ch[0], s));
			it->value.push_back(s.apps[a] = g.var(y));
		}
		return *op.subst(phi, s);
	}
	std::optional<fid> by_values(const vidset& H, const vidset& M, fid phi) {
		std::vector<op_table> tables;
		vidset names;
		const fid named = with_names(H, phi, tables, names);
		const bool closed = std::ranges::all_of(g.fv(phi), [&](vid v) {
			return H.contains(v) || (M.contains(v) && !g.is_fn(v)); });
		if (o.types && closed) {
			type_elimination e(g, A);
			if (auto r = e.decide(named, tables)) {
				++st.types;
				return *r ? g.T() : g.F();
			}
		}
		++st.values;
		std::vector<fid> parts{ named };
		for (const op_table& t : tables) parts.push_back(condition(t));
		names.insert(M.begin(), M.end());
		return ex(names, g.conj(std::move(parts)));
	}

	/// @p t without the arguments that are 0 or equal to another one for
	/// certain; what this says of their values goes to @p out.
	op_table distinct(const op_table& t, std::vector<fid>& out) {
		op_table r{ t.h, {}, {} };
		const bool unital = g.vars[t.h].op == opkind::hom;
		for (size_t i = 0; i < t.at.size(); ++i) {
			if (op.surely_zero(t.at[i])) {
				out.push_back(g.eq0(t.value[i]));
				continue;
			}
			if (unital && op.surely_zero(g.neg(t.at[i]))) {
				out.push_back(g.eq0(g.neg(t.value[i])));
				continue;
			}
			size_t j = 0;
			while (j < r.at.size() && !op.surely_zero(g.xr(r.at[j], t.at[i]))) ++j;
			if (j < r.at.size()) out.push_back(g.eq(r.value[j], t.value[i]));
			else {
				r.at.push_back(t.at[i]);
				r.value.push_back(t.value[i]);
			}
		}
		return r;
	}
	/// The clauses of the condition, except those that others imply; false when
	/// more than @p left would be needed.
	bool clauses(const op_table& t, std::vector<fid>& out, size_t& left) {
		auto add = [&](tid when, tid then) {
			const fid c = g.disj(g.ne0(when), g.eq0(then));
			if (c == g.T()) return true;
			if (!left) return false;
			--left;
			out.push_back(c);
			return true;
		};
		const size_t n = t.at.size();
		switch (g.vars[t.h].op) {
		case opkind::hom: {
			// the signs one after the other: below a minterm that is 0 for
			// certain there is nothing more to say
			std::function<bool(size_t, tid, tid)> signs = [&](size_t i, tid m, tid v) {
				if (v == g.zero()) return true;
				if (i == n || op.surely_zero(m)) return add(op.surely_zero(m)
					? g.zero() : m, v);
				return signs(i + 1, g.conj(m, t.at[i]), g.conj(v, t.value[i]))
					&& signs(i + 1, g.conj(m, g.neg(t.at[i])),
						g.conj(v, g.neg(t.value[i])));
			};
			return signs(0, g.one(), g.one());
		}
		case opkind::xhemi: {
			std::function<bool(size_t, tid, tid)> sums = [&](size_t i, tid m, tid v) {
				if (i == n) return add(m, v);
				return sums(i + 1, m, v) && sums(i + 1, g.xr(m, t.at[i]),
					g.xr(v, t.value[i]));
			};
			return sums(0, g.zero(), g.zero());
		}
		default:
			for (size_t j = 0; j < n; ++j) {
				std::vector<size_t> with;
				for (size_t i = 0; i < n; ++i) {
					if (i == j) continue;
					// a larger argument has a larger value, and this alone
					// covers every union that holds it
					if (op.surely_zero(g.conj(t.at[j], g.neg(t.at[i])))) {
						if (!add(g.zero(), g.conj(t.value[j], g.neg(t.value[i]))))
							return false;
					}
					else if (!op.surely_zero(g.conj(t.at[j], t.at[i])))
						with.push_back(i);
				}
				if (!unions(t, j, with, 0, {}, t.at[j], t.value[j], add))
					return false;
			}
			return true;
		}
	}
	/// The clauses t_j <= U_I t_i -> y_j <= U_I y_i for the I that extend @p in
	/// by members of with[k..], none of them below another: a member below
	/// another one adds nothing to the first union and weakens the second.
	bool unions(const op_table& t, size_t j, const std::vector<size_t>& with,
		size_t k, std::vector<size_t> in, tid when, tid then, auto& add)
	{
		if (k == with.size()) return add(when, then);
		if (!unions(t, j, with, k + 1, in, when, then, add)) return false;
		const size_t i = with[k];
		for (size_t l : in) if (below(t, i, l) || below(t, l, i)) return true;
		in.push_back(i);
		return unions(t, j, with, k + 1, std::move(in),
			g.conj(when, g.neg(t.at[i])), g.conj(then, g.neg(t.value[i])), add);
	}
	bool below(const op_table& t, size_t i, size_t l) {
		return op.surely_zero(g.conj(t.at[i], g.neg(t.at[l])));
	}

	/// The condition with, in place of the index sets I, a pair s_i, r_i for
	/// each i, both 0 or both 1, in the domain and in the range. Its size grows
	/// with n and not with 2^n.
	fid by_selectors(const op_table& t) {
		const auto info = g.vars[t.h];
		vids all;
		std::vector<fid> out;
		std::vector<tid> s, r;
		for (size_t i = 0; i < t.at.size(); ++i) {
			all.push_back(g.fresh("s", info.domain));
			s.push_back(g.var(all.back()));
			all.push_back(g.fresh("r", info.sort));
			r.push_back(g.var(all.back()));
			// not a pair of selectors
			out.push_back(g.neg(g.disj(
				g.conj(g.eq0(s[i]), g.eq0(r[i])),
				g.conj(g.eq0(g.neg(s[i])), g.eq0(g.neg(r[i]))))));
		}
		auto clause = [&](tid when, tid then) {
			return g.disj(g.ne0(when), g.eq0(then)); };
		tid when = g.zero(), then = g.zero();
		switch (info.op) {
		case opkind::hom:
			when = then = g.one();
			for (size_t i = 0; i < s.size(); ++i) {
				when = g.conj(when, g.neg(g.xr(s[i], t.at[i])));
				then = g.conj(then, g.neg(g.xr(r[i], t.value[i])));
			}
			out.push_back(clause(when, then));
			break;
		case opkind::xhemi:
			for (size_t i = 0; i < s.size(); ++i) {
				when = g.xr(when, g.conj(s[i], t.at[i]));
				then = g.xr(then, g.conj(r[i], t.value[i]));
			}
			out.push_back(clause(when, then));
			break;
		default: {
			for (size_t i = 0; i < s.size(); ++i) {
				when = g.disj(when, g.conj(s[i], t.at[i]));
				then = g.disj(then, g.conj(r[i], t.value[i]));
			}
			std::vector<fid> each;
			for (size_t j = 0; j < s.size(); ++j)
				each.push_back(clause(g.conj(t.at[j], g.neg(when)),
					g.conj(t.value[j], g.neg(then))));
			out.push_back(g.conj(std::move(each)));
		}
		}
		return g.all(std::move(all), g.disj(std::move(out)));
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_OPERATORS_H__
