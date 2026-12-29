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
 * quantifiers are first narrowed as far as they go. Then the rules for the
 * operators of one block, a table for the loop of so_rules.h:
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
 *   places         A is atomless, C is finite and h a hom: h reads its argument
 *                  at as many places of A as C has atoms, whatever quantifiers
 *                  phi has.
 *
 * What is left is refused, and that is the shape `ex h .. all x .. h(..x..)`
 * over an A that is not finite, but for these homs: with two operators over an
 * atomless algebra it is undecidable (docs/design/operators.md).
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

#include "so_rules.h"
#include "so_types.h"

namespace idni::tau_lang::second_order {

/// Tests can disable direction, types or columns. With values off, finite
/// columns always take precedence. Values remain the general fallback.
struct operator_options {
	bool direction = true, values = true, types = true, columns = true;
	/// Candidate clauses before folding. Beyond this use selectors.
	size_t written = 512;
	/// Prefer naming values below this estimate of the number of clauses.
	size_t before_columns = 32;
};

struct operator_stats {
	size_t direction = 0, values = 0, types = 0, columns = 0, places = 0, selectors = 0;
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
	using options = operator_options;
	operator_eliminator(ir& g, algebras& A, operator_options o = {})
		: g(g), op(g), A(A), o(o) {}
	ir& g;
	ops op;
	algebras& A;
	operator_options o;
	operator_stats st;
	std::optional<operator_refusal> refused{};

	/// @p phi without its quantifiers over operators, or nullopt, and then
	/// `refused` tells about one of them.
	std::optional<fid> run(fid phi) {
		refused.reset();
		const fid r = innermost_first(defined(binders_apart(g, op).run(phi)));
		return refused ? std::nullopt : std::optional<fid>(r);
	}
	/// The rules, in the order in which they are tried.
	static std::span<const rule<operator_eliminator>> rules() {
		using E = operator_eliminator;
		static constexpr rule<E> all[] = {
			{ "narrowing", &E::narrowing },
			{ "parts", &E::parts },
			{ "ex in front", &E::below_ex },
			// before the next row, which replaces only the applications that are read
			{ "unread terms", &E::unread },
			{ "one direction", &E::direction, &operator_options::direction },
			{ "lifting", &E::lifting },
			{ "columns", &E::columns },
			{ "values", &E::by_values }
		};
		return all;
	}
	/// The condition that some operator has the values of @p t.
	fid condition(const op_table& t) {
		if (g.vars[t.h].op == opkind::xhemi) {
			if (o.written && std::ranges::all_of(t.at, [&](tid a) { return constant(a); }))
				if (auto r = dependencies(t)) return *r;
			if (!high_bits(o.written, t.at.size()) && !t.at.empty()) {
				++st.selectors;
				return by_selectors(t);
			}
		}
		std::vector<fid> out;
		op_table s = distinct(t, out);
		size_t left = o.written;
		std::vector<fid> cs;
		if (clauses(s, cs, left)) out.insert(out.end(), cs.begin(), cs.end());
		else {
			++st.selectors;
			out.push_back(by_selectors(s));
		}
		return g.conj(std::move(out));
	}

private:
	// --- the walk ----------------------------------------------------------------

	fid innermost_first(fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (refused || !n.binds()) return refused ? x : g.over(x, self);
			const bool ex = n.k == fk::ex;
			if (auto d = closed(ex ? x : g.neg(x))) return (*d == g.T()) == ex ? g.T() : g.F();
			const fid body = self(n.ch[0]);
			if (refused) return x;
			vidset H;
			vids xs;
			for (vid v : n.vars) if (g.is_op(v)) H.insert(v); else xs.push_back(v);
			if (H.empty()) return g.quant(n.k, xs, body);
			const auto r = by_rules(*this, { H,
				narrowed(ex ? body : defined(g.neg(body))), { xs.begin(), xs.end() } });
			return !r ? x : ex ? *r : g.neg(*r);
		})(phi);
	}

	/// The truth of a sentence whose quantifiers are all `ex`, those of the
	/// operators included, where the sets of types can tell it. A block inside
	/// it sees the elements bound further out as given ones, and names values.
	std::optional<fid> closed(fid phi) {
		if (!o.types || !g.fv(phi).empty()) return std::nullopt;
		vidset H;
		binders_apart apart(g, op);
		// Open just the existentials outside every universal.
		const fid body = once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (n.k != fk::ex) return n.joins() ? g.over(x, self) : x;
			for (vid v : n.vars) if (g.is_op(v)) H.insert(v);
			return self(n.ch[0]);
		})(apart.run(defined(phi)));
		if (!apart.shared.empty() || H.empty() || !op.bound_in(body).empty()
			|| op.hidden_in_leaf(body, H)) return std::nullopt;
		return values(H, body, nullptr);
	}

	// --- definitions ---------------------------------------------------------------

	/// phi with h(t) in place of a y that is quantified only to name it, as in
	/// `ex y (y = h(t) && psi)` or `all y (y != h(t) || psi)`. Where y stands in
	/// a term that is not read the name stays, bound by `ex`, which says the
	/// same as `all` here.
	fid defined(fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			const bool ex = n.k == fk::ex;
			fid r = self(n.ch[0]);
			vids left = n.vars;
			for (bool again = true; again; ) {
				again = false;
				for (size_t i = left.size(); i-- > 0; ) {
					const auto t = definition(left[i], r, ex);
					if (!t) continue;
					const auto y = op.subst(r, { { { left[i], *t } }, {} });
					if (!y) continue;
					r = *y;
					left.erase(left.begin() + static_cast<std::ptrdiff_t>(i));
					again = true;
				}
			}
			r = names_kept(left, r, ex);
			return g.quant(n.k, left, endpoints(left, r, ex));
		})(phi);
	}
	// The inclusion axioms represent a hemi by a union of hemis at
	// the same argument, possibly including the identity.
	std::optional<vid> argument(tid t) {
		const auto& n = g.t(t);
		if (n.k == tk::app && g.vars[n.a].op == opkind::hemi) {
			const auto& x = g.t(n.ch[0]);
			if (x.k == tk::var) return x.a;
		}
		if (n.k != tk::disj) return {};
		if (auto it = arguments.find(t); it != arguments.end()) return it->second;
		auto part = [&](tid a) -> std::optional<vid> {
			if (g.t(a).k == tk::var) return g.t(a).a;
			return argument(a);
		};
		const auto x = part(n.ch[0]);
		return arguments[t] = x && part(n.ch[1]) == x ? x : std::nullopt;
	}
	std::unordered_map<tid, std::optional<vid>> arguments;

	/// A hemi preserves inclusion. For all x the largest violation of
	/// h(x) <= b is at 1, of b <= h(x) at 0. Dually an existential
	/// violation has a witness there. Numeric orders stay opaque.
	fid endpoints(const vids& vs, fid phi, bool ex) {
		if (vs.empty()) return phi;
		const fk join = ex ? fk::disj : fk::conj;
		auto reduce = [&](fid c) {
			const auto& n = g.f(c);
			if (n.k != (ex ? fk::ne0 : fk::eq0)) return c;
			const auto& t = g.t(n.a);
			const bool meet = t.k == tk::conj;
			substitution s;
			for (size_t i = 0; i < (meet ? 2u : 1u); ++i) {
				const tid a = meet ? t.ch[i] : n.a;
				const bool lower = g.t(a).k == tk::neg;
				const auto x = argument(lower ? g.t(a).ch[0] : a);
				if (!x || std::ranges::find(vs, *x) == vs.end()
					|| (meet && g.mentions_t(t.ch[1 - i], *x))) continue;
				s.vars[*x] = lower ? g.zero() : g.one();
			}
			return s.empty() ? c : g.atom(n.k, op.replaced(n.a, s));
		};
		const auto& f = g.f(phi);
		return f.k == join ? g.junction(join, each(f.ch, reduce)) : reduce(phi);
	}
	/// @p phi, in the scope of the quantifier over @p vs, with each v of them
	/// that has a definition bound right around its use, by `ex`; it leaves vs.
	/// A name that another definition uses is bound outside that one.
	fid names_kept(vids& vs, fid phi, bool ex) {
		std::map<vid, tid> defs;
		for (vid v : vs) if (auto t = definition(v, phi, ex)) defs.emplace(v, *t);
		std::vector<fid> rest, eqs;
		vids inner; // from the inside out
		while (true) {
			auto it = std::ranges::find_if(defs, [&](const auto& d) {
				return std::ranges::none_of(defs, [&](const auto& e) {
					return e.first != d.first && g.mentions_t(e.second, d.first); });
			});
			if (it == defs.end()) break;
			inner.push_back(it->first);
			eqs.push_back(g.eq({ g.var(it->first), it->second }));
			defs.erase(it);
		}
		if (inner.empty()) return phi;
		for (fid c : op.members_view(phi, ex ? fk::conj : fk::disj))
			if (std::ranges::find(eqs, ex ? c : g.neg(c)) == eqs.end())
				rest.push_back(c);
		fid r = g.junction(ex ? fk::conj : fk::disj, std::move(rest));
		for (size_t i = 0; i < inner.size(); ++i) {
			r = g.ex({ inner[i] }, g.conj(eqs[i], r));
			std::erase(vs, inner[i]);
		}
		return r;
	}
	/// The h(t) that v is defined as in `ex v phi` (`all v phi`).
	std::optional<tid> definition(vid v, fid phi, bool ex) {
		const tid x = g.var(v);
		for (fid c : op.members_view(phi, ex ? fk::conj : fk::disj)) {
			const fnode& n = g.f(c);
			if (n.k != (ex ? fk::eq0 : fk::ne0)) continue;
			const tnode& t = g.t(n.a);
			if (t.k != tk::xr) continue;
			for (size_t i = 0; i < 2; ++i) {
				const tid a = t.ch[1 - i];
				if (t.ch[i] == x && g.t(a).k == tk::app && g.is_op(g.t(a).a)
					&& !g.mentions_t(a, v)) return a;
			}
		}
		return std::nullopt;
	}

	fid narrowed(fid phi) { return op.narrowed(phi, ops::scopes::own); }

	// --- the block -------------------------------------------------------------------

	after narrowing(quantified& b) {
		std::erase_if(b.F, [&](vid h) { return !g.mentions(b.phi, h); });
		std::erase_if(b.M, [&](vid v) { return !g.mentions(b.phi, v); });
		if (!b.F.empty()) return after::next;
		b.phi = ex(b.M, b.phi);
		return after::done;
	}
	after parts(quantified& b) { return by_parts(*this, b); }
	after below_ex(quantified& b) {
		const fnode& n = g.f(b.phi);
		if (n.k != fk::ex) return after::next;
		b.M.insert(n.vars.begin(), n.vars.end());
		b.phi = n.ch[0];
		return after::again;
	}
	after unread(quantified& b) {
		for (vid h : b.F) if (op.hidden_in_leaf(b.phi, { h })) {
			refused = { operator_refusal::reason::unread, text_name(h) };
			return after::refused;
		}
		return after::next;
	}
	after lifting(quantified& b) {
		vids front;
		binders_apart names(g, op);
		b.phi = names.run(b.phi);
		b.phi = names.lifted(b.phi, op.argument_vars(b.phi, b.F), front);
		b.M.insert(front.begin(), front.end());
		return front.empty() ? after::next : after::again;
	}
	/// The operators of a finite domain leave by its columns, unless few values
	/// are simpler. Of the others, the homs into a finite algebra leave by their
	/// places, and the rest need arguments without a variable bound inside.
	after columns(quantified& b) {
		const vidset bound = op.bound_in(b.phi);
		struct use {
			size_t count = 0;
			bool ground = true;
			std::optional<vid> blocked;
		};
		std::map<vid, use> uses;
		for (tid a : op.apps_of(b.phi, b.F)) {
			const auto& t = g.t(a);
			auto& u = uses[t.a];
			++u.count;
			u.ground &= constant(t.ch[0]);
			if (bound.empty()) continue;
			for (vid v : g.fv_t(t.ch[0]))
				if (bound.contains(v) && (!u.blocked || v < *u.blocked)) u.blocked = v;
		}
		auto refuse = [&](vid h) {
			refused = { operator_refusal::reason::argument,
				text_name(h), said(*uses[h].blocked) };
			return after::refused;
		};
		vidset cols, homs; // of one domain
		for (vid h : b.F) {
			const auto& u = uses[h];
			const auto& v = g.vars[h];
			const size_t m = o.columns ? A.atoms(v.domain) : 0;
			if (m && (!o.values || u.blocked || by_columns(v.op, u.count, m, u.ground)))
				cols.insert(h);
			else if (u.blocked) {
				if (v.op != opkind::hom || !A.is_atomless(v.domain) || !A.atoms(v.sort))
					return refuse(h);
				if (homs.empty() || g.vars[*homs.begin()].domain == v.domain)
					homs.insert(h);
			}
		}
		for (vid h : cols) b.phi = columns_of(h, b.phi, b.M);
		if (!cols.empty()) return after::again;
		if (homs.empty()) return after::next;
		const auto names = names_read(homs, b.phi);
		if (!names) return refuse(*homs.begin());
		b.phi = by_places(homs, *names, b.phi, b.M);
		return after::again;
	}
	fid ex(const vidset& M, fid phi) {
		return narrowed(g.ex({ M.begin(), M.end() }, phi));
	}
	/// The name that the text has for @p v, or for what v was made for.
	const std::string& text_name(vid v) const { return g.vars[g.origin(v)].name; }
	std::string said(vid v) const {
		return (g.is_op(g.origin(v)) ? "a value of the operator "
			: "the variable ") + text_name(v);
	}
	/// A name for a value of the operator @p h.
	vid value_name(vid h) {
		const vid y = g.fresh(g.vars[h].name, g.vars[h].sort);
		g.vars[y].from = h;
		return y;
	}
	// --- terms ------------------------------------------------------------------------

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
		const vidset bound = op.bound_in(phi);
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
					defs.push_back(g.disj({ g.conj(yes, g.eq(z, image[p])),
						g.conj(no, g.eq0(z)) }));
				}
				r = sum ? g.xr(r, z) : g.disj(r, z);
			}
			return r;
		};
		phi = g.over_atoms(phi, [&](fid atom) {
			substitution s;
			vids names;
			vidset inner = bound;
			std::vector<fid> defs;
			for (tid a : op.apps_of(atom, { h })) { // innermost first
				const tid t = op.replaced(g.t(a).ch[0], s);
				if (op.meets(g.fv_t(t), inner)) {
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
			defs.push_back(op.replaced(atom, s));
			return g.ex(std::move(names), g.conj(std::move(defs)));
		});
		front.push_back(phi);
		return g.conj(std::move(front));
	}

	// --- one direction -------------------------------------------------------------------

	/// Replaces a hemi that may be 0 everywhere, or as large as can be.
	after direction(quantified& b) {
		using extremes = ops::extremes;
		std::map<vid, extremes> may;
		for (vid h : b.F) if (g.vars[h].op == opkind::hemi) may[h] = { true, true };
		if (may.empty()) return after::next;
		std::set<std::tuple<tid, bool, bool>> seen;
		std::function<void(tid, extremes)> read = [&](tid t, extremes wanted) {
			if (!seen.insert({ t, wanted.low, wanted.high }).second) return;
			// Give each outer application a point of its own. In P' & g(P)
			// the first P and g(P) then have independent polarities.
			substitution s;
			std::vector<tid> outer;
			g.visit(t, [&](tid a) {
				if (g.t(a).k != tk::app) return true;
				outer.push_back(a);
				s.apps[a] = g.var(g.fresh("p", g.vars[g.t(a).a].sort));
				return false;
			});
			const tid opened = op.replaced(t, s);
			for (tid a : outer) {
				auto d = op.polarity(opened, s.apps.at(a), wanted);
				if (d.low && d.high) continue;
				const tnode& n = g.t(a);
				if (auto it = may.find(n.a); it != may.end()) it->second.restrict_to(d);
				const opkind k = g.vars[n.a].op;
				if (k != opkind::hemi && k != opkind::hom) d = { false, false };
				for (tid c : n.ch) read(c, d);
			}
		};
		g.visit(b.phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (n.is_atom()) read(n.a, ops::prefers(n.k));
			return true;
		});
		for (const auto& [h, c] : may) if (c.low || c.high) {
			++st.direction;
			std::vector<tid> all;
			if (!c.low) all.push_back(g.one());
			b.phi = by_pairs(h, b.phi, all, all, b.M);
			return after::again;
		}
		return after::next;
	}

	// --- columns ---------------------------------------------------------------------------

	bool constant(tid a) const {
		return a == g.zero() || a == g.one() || g.t(a).k == tk::cst;
	}
	// Count the index sets without constructing any of their terms.
	// Beyond the direct form, compare the column count with two selectors
	// per observation. Constant XOR inputs need no selectors.
	bool by_columns(opkind kind, size_t n, size_t m, bool ground) const {
		if (!n || (kind == opkind::xhemi && ground && o.written)) return false;
		const bool small = kind == opkind::hemi
			? high_bits(o.before_columns, n - 1) >= n
			: high_bits(o.before_columns, n) != 0;
		return !small && (m - 1) / 2 < n;
	}
	fid columns_of(vid h, fid phi, vidset& M) {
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
		partition(image, parts);
		return g.conj(std::move(parts));
	}
	/// To @p out: the elements @p image are apart, and their union is 1.
	void partition(const std::vector<tid>& image, std::vector<fid>& out) {
		tid all = g.zero();
		for (tid c : image) {
			out.push_back(g.eq0(g.conj(all, c)));
			all = g.disj(all, c);
		}
		out.push_back(g.eq0(g.neg(all)));
	}

	// --- places ----------------------------------------------------------------------------

	/// Is @p t a variable, a constant, an application or a term that is not read?
	bool single(tid t) const {
		const tnode& n = g.t(t);
		return n.k == tk::app
			|| (n.ch.empty() && n.k != tk::zero && n.k != tk::one);
	}
	/// fn of each of these that the operations of the algebra join in @p t.
	void joined(tid t, auto&& fn) const {
		g.visit(t, [&](tid x) {
			if (single(x)) fn(x);
			return !single(x);
		});
	}
	/// Is one of them a variable of @p V?
	bool joins_one(tid t, const vidset& V) const {
		bool found = false;
		joined(t, [&](tid x) {
			found |= g.t(x).k == tk::var && V.contains(g.t(x).a); });
		return found;
	}
	/// The variables bound in @p phi that the operators @p H of one domain have in
	/// their arguments, and those that a chain of equations and inequations
	/// compares with one of these. nullopt where one of them stands in a term
	/// that is not read, or under another operator or a function, or where
	/// something else bound in phi stands beside one.
	std::optional<vidset> names_read(const vidset& H, fid phi) {
		const vidset bound = op.bound_in(phi);
		const sid domain = g.vars[*H.begin()].domain;
		vidset elements, read;
		for (vid v : bound)
			if (!g.is_fn(v) && !g.is_op(v) && g.vars[v].sort == domain)
				elements.insert(v);
		for (tid a : op.apps_of(phi, H)) {
			const varset& s = g.fv_t(g.t(a).ch[0]);
			read.insert(s.begin(), s.end());
		}
		std::vector<tid> atoms;
		g.visit(phi, [&](fid x) {
			if (g.f(x).is_atom()) atoms.push_back(g.f(x).a);
			return true;
		});
		auto inside = [&](vid v) { return bound.contains(v); };
		union_find_by_less<vid> chains;
		const vid head = *ops::connect(chains, read, inside);
		for (tid t : atoms) if (joins_one(t, elements))
			ops::connect(chains, g.fv_t(t), inside);
		vidset names;
		for (vid v : bound) if (chains.connected(v, head)) names.insert(v);
		// arguments, and terms with a name, hold nothing else that is bound
		auto fits = [&](auto& self, tid t, const vidset& out) -> bool {
			bool ok = true;
			joined(t, [&](tid x) {
				const tnode& n = g.t(x);
				if (!ok || n.k == tk::var) return;
				ok = n.k == tk::app && H.contains(n.a)
					? self(self, n.ch[0], bound) : !op.meets(g.fv_t(x), out);
			});
			return ok;
		};
		if (op.hidden_in_leaf(phi, names) || !std::ranges::all_of(atoms, [&](tid t) {
			return fits(fits, t, joins_one(t, names) ? bound : names); }))
				return std::nullopt;
		return names;
	}
	/// phi without the homs @p H from an atomless algebra A into finite ones,
	/// @p names as `names_read` has them.
	///
	/// H reads A at some PLACES, for each h at most as many as its range has atoms:
	/// h(t) is the union of the images of the places where t is 1. What stands
	/// for a place is a part of A around it, an element that is not 0 and
	/// on which each name met so far is 0 or 1. A quantifier over a name
	/// takes a smaller part for each place. Where no quantifier of the other
	/// kind follows, no part is needed: what is not 0 is not 0 away from the
	/// places either, so the name is free at them, and an equation of A has to
	/// hold there as well.
	fid by_places(const vidset& H, const vidset& names, fid phi, vidset& M) {
		using elements = std::vector<tid>; // one for each place
		st.places += H.size();
		const sid domain = g.vars[*H.begin()].domain;
		size_t count = 0;
		for (vid h : H) count += A.atoms(g.vars[h].sort);
		std::map<vid, elements> image;
		for (vid h : H) for (size_t j = 0; j < count; ++j) {
			// a single place has the image 1
			const vid c = value_name(h);
			M.insert(c);
			image[h].push_back(count == 1 ? g.one() : g.var(c));
		}
		std::map<std::pair<tid, vid>, tid> known;
		std::set<tid> given; // what stands beside the names
		auto value = [&](tid x, vid h) {
			const auto [it, fresh] = known.try_emplace(std::pair(x, h));
			if (fresh) {
				const vid y = value_name(h);
				it->second = g.var(y);
				if (!joins_one(x, names)) {
					M.insert(y);
					given.insert(x);
				}
			}
			return it->second;
		};
		// h(t), from the values of what t joins
		auto applied = [&](vid h, tid t) {
			return once<tid>([&](tid x, auto& self) -> tid {
				return single(x) ? value(x, h) : g.over(x, self); })(t);
		};
		substitution s;
		for (tid a : op.apps_of(phi, H)) {
			const tid y = applied(g.t(a).a, g.t(a).ch[0]);
			s.apps[a] = y;
		}
		// x is 0 on the part p of the place j, or 1, and its values are so at j
		auto constant_on = [&](tid p, size_t j, tid x) {
			const tid t = op.replaced(x, s);
			std::vector<fid> off{ g.eq0(g.conj(p, t)) },
				on{ g.eq0(g.conj(p, g.neg(t))) };
			for (vid h : H) {
				const tid y = value(x, h), c = image[h][j];
				off.push_back(g.eq0(g.conj(y, c)));
				on.push_back(g.eq0(g.conj(g.neg(y), c)));
			}
			return g.disj({ g.conj(std::move(off)), g.conj(std::move(on)) });
		};
		vidset last; // the names without a part
		auto asked = [&](fid x) {
			const fnode& n = g.f(x);
			std::vector<fid> all{ g.atom(n.k, op.replaced(n.a, s)) };
			// the values also say what is given beside the names
			if (joins_one(n.a, names)) for (vid h : H) {
				const tid y = applied(h, n.a);
				if (joins_one(n.a, last)) all.push_back(g.atom(n.k, y));
			}
			return g.junction(n.k == fk::eq0 ? fk::conj : fk::disj, std::move(all));
		};
		std::function<fid(fid, const elements&)> rewritten =
			[&](fid body, const elements& P) { return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (n.is_atom()) return asked(x);
			vids xs;
			for (vid v : n.vars) if (names.contains(v)) xs.push_back(v);
			if (xs.empty()) return g.over(x, self);
			bool turns = false;
			g.visit(n.ch[0], [&](fid y) {
				const fnode& m = g.f(y);
				turns = m.binds() && m.k != n.k && op.meets(names, m.vars);
				return !turns;
			}, turns);
			elements Q(count, g.zero());
			vids vs = n.vars, ys;
			std::vector<fid> says;
			if (turns) for (size_t j = 0; j < count; ++j) {
				vs.push_back(g.fresh("p", domain));
				Q[j] = g.var(vs.back());
				says.push_back(g.ne0(Q[j]));
				says.push_back(g.eq0(g.conj(Q[j], g.neg(P[j]))));
			}
			else last.insert(xs.begin(), xs.end());
			for (vid v : xs) {
				for (vid h : H) ys.push_back(g.t(value(g.var(v), h)).a);
				if (turns || count > 1) for (size_t j = 0; j < count; ++j)
					says.push_back(constant_on(Q[j], j, g.var(v)));
			}
			const bool ex = n.k == fk::ex;
			const fid now = turns ? rewritten(n.ch[0], Q) : self(n.ch[0]),
				where = g.conj(std::move(says));
			fid r = ex ? g.conj(where, now) : g.disj(g.neg(where), now);
			for (vid y : ys) if (const auto t = pinned(y, r, ex))
				r = op.replaced(r, { { { y, *t } }, {} });
			vs.insert(vs.end(), ys.begin(), ys.end());
			return g.quant(n.k, vs, r);
		})(body); };
		elements P;
		for (size_t j = 0; j < count; ++j) P.push_back(g.var(g.fresh("p", domain)));
		std::vector<fid> all{ rewritten(phi, P) };
		for (size_t j = 0; j < count; ++j) {
			const vid p = g.t(P[j]).a;
			if (given.empty() && !g.mentions(all[0], p)) continue;
			M.insert(p);
			all.push_back(g.ne0(P[j]));
			for (tid x : given) all.push_back(constant_on(P[j], j, x));
		}
		const fid r = g.conj(all);
		for (vid h : H) if (std::ranges::any_of(image[h], [&](tid c) {
			return joins_one(c, g.fv(r)); })) partition(image[h], all);
		return g.conj(std::move(all));
	}
	/// What v has to be in `ex v phi` (`all v phi`) where a member of phi says it.
	/// Over the algebra of 0 and 1 an inequation says it, too.
	std::optional<tid> pinned(vid v, fid phi, bool ex) {
		const tid x = g.var(v);
		for (fid c : op.members_view(phi, ex ? fk::conj : fk::disj)) {
			const fnode& n = g.f(c);
			const bool equal = (n.k == fk::eq0) == ex;
			if (!n.is_atom() || (!equal && A.atoms(g.vars[v].sort) != 1)) continue;
			if (n.a == x) return equal ? g.zero() : g.one();
			if (n.a == g.neg(x)) return equal ? g.one() : g.zero();
			const tnode& t = g.t(n.a);
			if (t.k == tk::xr) for (size_t i = 0; i < 2; ++i)
				if (t.ch[i] == x && !g.mentions_t(t.ch[1 - i], v))
					return g.lit(t.ch[1 - i], equal);
		}
		return std::nullopt;
	}

	// --- values -----------------------------------------------------------------------------

	/// Try the sets of types on the named values. With a block M, write
	/// the conditions on those values if the types do not decide it.
	std::optional<fid> values(const vidset& H, fid phi, vidset* M) {
		const bool types = o.types && (!M || std::ranges::all_of(g.fv(phi),
			[&](vid v) { return H.contains(v) || (M->contains(v) && !g.is_fn(v)); }));
		std::vector<op_table> tables;
		substitution s;
		std::map<vid, size_t> index;
		for (tid a : op.apps_of(phi, H)) { // innermost first
			const vid h = g.t(a).a;
			const auto [it, fresh] = index.try_emplace(h, tables.size());
			if (fresh) tables.push_back({ h, {}, {} });
			auto& table = tables[it->second];
			const vid y = value_name(h);
			if (M) M->insert(y);
			table.at.push_back(op.replaced(g.t(a).ch[0], s));
			table.value.push_back(s.apps[a] = g.var(y));
		}
		const fid named = op.replaced(phi, s);
		s.apps.clear();
		if (types) if (auto r = type_elimination(g, A).decide(named, tables)) {
			++st.types;
			return *r ? g.T() : g.F();
		}
		if (!M) return std::nullopt;
		++st.values;
		std::vector<fid> parts{ named };
		for (const op_table& t : tables) parts.push_back(condition(t));
		return ex(*M, g.conj(std::move(parts)));
	}
	after by_values(quantified& b) {
		b.phi = *values(b.F, b.phi, &b.M);
		return after::done;
	}

	/// Row reduction over the two-element field. Inside a nonzero pivot
	/// choose a nonempty region on which every later row has a fixed bit.
	/// XOR the pivot into the rows with bit one, on both sides. All later
	/// rows now vanish there, so no relation can use this pivot. A zero
	/// row, conversely, requires exactly that its image vanish.
	std::optional<fid> dependencies(op_table t) {
		std::vector<fid> out;
		for (size_t i = 0; i < t.at.size(); ++i) {
			tid region = t.at[i];
			const fid zero = g.eq0(region);
			if (zero == g.T()) {
				out.push_back(g.eq0(t.value[i]));
				continue;
			}
			if (zero != g.F()) return std::nullopt;
			for (size_t j = i + 1; j < t.at.size(); ++j) {
				const tid hit = g.conj(region, t.at[j]);
				const fid empty = g.eq0(hit);
				if (empty == g.T()) continue;
				if (empty != g.F()) return std::nullopt;
				region = hit;
				t.at[j] = g.xr(t.at[j], t.at[i]);
				t.value[j] = g.xr(t.value[j], t.value[i]);
			}
		}
		return g.conj(std::move(out));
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
	fid clause(tid when, tid then) { return g.disj({ g.ne0(when), g.eq0(then) }); }

	/// The clauses of the condition, except those that others imply; false when
	/// more than @p left would be needed.
	bool clauses(const op_table& t, std::vector<fid>& out, size_t& left) {
		auto add = [&](tid when, tid then) {
			if (!left) return false;
			--left;
			const fid c = clause(when, then);
			if (c != g.T()) out.push_back(c);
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
				const tid m1 = g.conj(m, t.at[i]), v1 = g.conj(v, t.value[i]);
				if (!signs(i + 1, m1, v1)) return false;
				const tid m0 = g.conj(m, g.neg(t.at[i])),
					v0 = g.conj(v, g.neg(t.value[i]));
				return signs(i + 1, m0, v0);
			};
			return signs(0, g.one(), g.one());
		}
		case opkind::xhemi: {
			std::function<bool(size_t, tid, tid)> sums = [&](size_t i, tid m, tid v) {
				if (i == n) return add(m, v);
				if (!sums(i + 1, m, v)) return false;
				const tid m1 = g.xr(m, t.at[i]), v1 = g.xr(v, t.value[i]);
				return sums(i + 1, m1, v1);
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
					if (below(t, j, i)) {
						if (!add(g.zero(), g.conj(t.value[j], g.neg(t.value[i]))))
							return false;
					}
					else if (!op.surely_zero(g.conj(t.at[j], t.at[i])))
						with.push_back(i);
				}
				std::vector<size_t> in;
				if (!unions(t, with, 0, in, t.at[j], t.value[j], add))
					return false;
			}
			return true;
		}
	}
	/// The clauses t_j <= U_I t_i -> y_j <= U_I y_i for the I that extend @p in
	/// by members of with[k..], none of them below another: a member below
	/// another one adds nothing to the first union and weakens the second.
	bool unions(const op_table& t, const std::vector<size_t>& with,
		size_t k, std::vector<size_t>& in, tid when, tid then, auto& add)
	{
		if (k == with.size()) return add(when, then);
		if (!unions(t, with, k + 1, in, when, then, add)) return false;
		const size_t i = with[k];
		for (size_t l : in) if (below(t, i, l) || below(t, l, i)) return true;
		in.push_back(i);
		when = g.conj(when, g.neg(t.at[i]));
		then = g.conj(then, g.neg(t.value[i]));
		const bool ok = unions(t, with, k + 1, in, when, then, add);
		in.pop_back();
		return ok;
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
			out.push_back(g.neg(g.disj({
				g.conj({ g.eq0(s[i]), g.eq0(r[i]) }),
				g.conj({ g.eq0(g.neg(s[i])), g.eq0(g.neg(r[i])) }) })));
		}
		// Form the selected minterm, sum or union on the two sides in lockstep.
		tid when = info.op == opkind::hom ? g.one() : g.zero(), then = when;
		auto fold = [&](auto step) {
			for (size_t i = 0; i < s.size(); ++i) {
				when = step(when, s[i], t.at[i]);
				then = step(then, r[i], t.value[i]);
			}
		};
		if (info.op == opkind::hom)
			fold([&](tid a, tid b, tid x) { return g.conj(a, g.neg(g.xr(b, x))); });
		else if (info.op == opkind::xhemi)
			fold([&](tid a, tid b, tid x) { return g.xr(a, g.conj(b, x)); });
		else fold([&](tid a, tid b, tid x) { return g.disj(a, g.conj(b, x)); });
		if (info.op != opkind::hom && info.op != opkind::xhemi) {
			std::vector<fid> each;
			for (size_t j = 0; j < s.size(); ++j) {
				const tid m = g.conj(t.at[j], g.neg(when)),
					v = g.conj(t.value[j], g.neg(then));
				each.push_back(clause(m, v));
			}
			out.push_back(g.conj(std::move(each)));
		} else out.push_back(clause(when, then));
		return g.all(std::move(all), g.disj(std::move(out)));
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_OPERATORS_H__
