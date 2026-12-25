// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_eliminate.h
 * @brief Elimination of quantifiers over Boolean functions. Why this method
 * and not another: docs/design/function_quantifiers.md.
 *
 * `eliminator::ex_block(F, phi)` returns a formula without the function
 * variables F, equivalent to `ex F phi`. What is left is first order: the
 * inner quantifiers of phi, and new existential element variables that name
 * values or minterm coefficients. `all F phi` is `!ex F !phi`.
 *
 * THE LOOP. Quantifiers are narrowed first (`ex F` goes over a disjunction,
 * leaves the conjuncts without F outside, and splits into groups of
 * conjuncts that share a function). Then the rules below are tried, cheapest
 * first, and again after every step:
 *
 *   constant      every application of f only helps when f grows, or only
 *                 when it shrinks: f is 1, or 0.
 *   dropped       phi is all v psi, and v fills the same places of every
 *                 application of f and stands nowhere else: v is 0, whatever
 *                 psi is.
 *   colouring     a conjunction of disjunctions of data f_k(a) = b with
 *                 closed a, b: choose one datum per disjunction so that the
 *                 data chosen for each function agree pairwise.
 *   bounds        an equation with one f(t) in it says that f(t) lies between
 *                 l = E[f(t) := 0] and u = E[f(t) := 1]', for all values of its
 *                 bound variables. Such an f exists iff no l is more than a u
 *                 where the arguments agree: t^s l u' = 0 for every two of
 *                 them, t^s being the part of the algebra where t is s. The
 *                 arguments, each with a switch of its own:
 *     naming      nothing bound stands in t. The value there has a name y, and
 *                 y is both bounds: f(t_i) is U_j t_i^{t_j} y_j. The vectors K y
 *                 with K_ij = t_i^{t_j} are exactly the value vectors Boolean
 *                 functions reach.
 *     tuple       t is the bound tuple x itself. All these are one pair l, u,
 *                 and at any other argument s they are l(s), u(s). Functions
 *                 that stand in each other's bounds leave together:
 *                 all x ex y E(x, y) = 0.
 *     pairs       t holds bound variables in another way.
 *     pinned      l is u everywhere: f is u, written out in all conjuncts.
 *     inequations one at a bound tuple of its own takes the better of l and u,
 *                 under its own prefix. Over an atomless algebra several
 *                 inequations are met one by one, over a finite one not:
 *                 f(1) != 0 && f(1)' != 0 needs two atoms.
 *   prefix        a formula with one atom under any prefix: each value is
 *                 named right after its last argument (so_prefix.h).
 *   fold          an equation under `all z` (an inequation under `ex z`)
 *                 whose z occur only as whole argument tuples or outside
 *                 arguments becomes one atom over the minterm coefficients.
 *   flatten       f(.. h(t) ..) with f and h of the block and nothing bound
 *                 in t: h(t) gets a name.
 *
 * Every rule is an equivalence in every Boolean algebra unless it says
 * otherwise.
 *
 * First-order variables leave by the step of so_horn.h, exact in any algebra
 * where at most one inequation meets them: those in no argument of F before
 * the rules are tried, and all that is left at the end over a finite algebra
 * (over an atomless one anti-prenexing takes them). Over a finite algebra a
 * block with few minterm coefficients is also tried on them, and taken when
 * every quantifier leaves: the sentence was then a Horn one, or one that only
 * did not look it, and no solver is needed.
 *
 * When none applies, one bound variable v is OPENED: f(t(v)) is
 * v f(t(1)) | v' f(t(0)) for every Boolean function f, so v leaves all
 * arguments. Finitely many variables are bound, and once none sits in an
 * argument naming applies, so the loop ends. Past the opening budget the
 * hard rest is decided by a solver when the sentence is closed and the
 * algebra finite (`elimination_options::decide`), and otherwise written over the 2^k
 * minterm coefficients: f(t) = U_a c_a t^a with c_a fresh, which is exact in
 * every algebra.
 *
 * The functions of an `sbf[k]` variable have coefficients in {0, 1} only
 * (`var_info::bool_coeffs`). The rules that build a function out of values of
 * B do not hold for them, so after `constant` and `dropped` they go to their
 * coefficients, each 0 or 1.
 *
 * No rule relies on an undecided zero test. A function variable hidden in an
 * opaque leaf or atom makes the block fail (`nullopt`), and the caller keeps
 * the quantifier.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__
#define __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__

#include <array>
#include <numeric>

#include "so_horn.h"
#include "so_prefix.h"

namespace idni::tau_lang::second_order {

using vids = std::vector<vid>;
using vidset = std::set<vid>;

/// The switches and budgets of the method. The rule switches exist for the
/// tests, which run each rule against the oracle on its own.
struct elimination_options {
	bool constant = true, dropped = true, colouring = true, naming = true, tuple = true,
		pairs = true, pinned = true, inequations = true, prefix = true,
		horn = true, fold = true, open = true;
	/// up to how many points that can meet a value is U_j t_i^{t_j} y_j; past
	/// it a value is y_i, beside the equation U t_i^{t_j} (y_i + y_j) = 0
	size_t substitute_max = 3;
	unsigned fold_max = 8;         ///< at most 2^fold_max cofactors at once
	/// applications of F an opening may leave; not measured
	size_t max_apps = 256;
	size_t max_named = 64;         ///< values named inside a prefix
	/// values named inside a prefix before `decide` is asked; not measured
	size_t named_before_decide = 16;
	/// openings before `decide` is asked; not measured
	size_t opens_before_decide = 2;
	size_t colour_steps = 1000000; ///< search steps of the colouring rule
	/// for the tests: any plan of openings inside a prefix, by this number
	std::optional<uint32_t> any_plan{};
	size_t settle_size = 200;      ///< nodes of an atom whose variables leave
	/// coefficients the Horn step is tried on; not measured
	size_t horn_coefficients = 64;
	size_t max_rounds = 1000;
	/// Decides the closed sentence `ex F phi`, or gives up.
	std::function<std::optional<bool>(ir&, const vids&, fid)> decide{};
};

/// How often each step was taken.
struct elimination_stats {
	size_t constant = 0, dropped = 0, colouring = 0, naming = 0, tuple = 0, pairs = 0,
		pinned = 0, inequations = 0, prefix = 0, horn = 0, fold = 0, opened = 0, flattened = 0, coefficients = 0, decided = 0,
		failed = 0;
};

/// The most arguments a function may have. Whether a formula is accepted
/// depends on this and never on how hard it is.
inline constexpr unsigned max_arity = 16;

struct eliminator {
	eliminator(ir& g, elimination_options o = {}) : g(g), op(g), o(std::move(o)) {}
	ir& g;
	ops op;
	elimination_options o;
	elimination_stats st;

	/// `ex F phi` without F, or nullopt when F cannot be eliminated.
	std::optional<fid> ex_block(const vids& F, fid phi) {
		return block({ F.begin(), F.end() }, phi, 0);
	}
	/// `all F phi` without F.
	std::optional<fid> all_block(const vids& F, fid phi) {
		auto r = ex_block(F, g.neg(phi));
		if (!r) return r;
		const fid out = g.neg(*r);
		for (vid f : F) if (g.mentions(out, f)) return std::nullopt;
		return out;
	}
	/// Eliminates every function quantifier of phi, innermost first. One that
	/// cannot be eliminated stays (`elimination_stats::failed` counts them).
	fid eliminate_all(fid phi) {
		fid r = innermost_first(phi);
		if (o.horn && !g.C.atomless()) r = horn(r, {});
		return r;
	}
	/// `f(t)` written over fresh coefficients for every f in F; the variables
	/// are returned in @p coefficients, indexed by the bitstring of the point.
	/// It has no limit of its own: a formula is not refused for its size, and
	/// max_arity bounds the coefficients of one function where it is written.
	std::optional<fid> expand(const vidset& F, fid phi,
		std::map<vid, vids>& coefficients)
	{
		for (vid f : F) if (g.vars[f].arity > max_arity) return std::nullopt;
		std::vector<fid> parts;
		for (vid f : F) {
			vids cs;
			const auto info = g.vars[f];
			for (uint64_t a = 0; a < (uint64_t(1) << info.arity); ++a) {
				const vid c = g.fresh(info.name);
				cs.push_back(c);
				if (info.bool_coeffs) parts.push_back(
					g.disj({ g.eq0(g.var(c)), g.eq0(g.neg(g.var(c))) }));
			}
			coefficients[f] = std::move(cs);
		}
		parts.push_back(g.over_terms(phi, once<tid>([&](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			// a function without arguments is an application as well
			auto it = n.k == tk::app ? coefficients.find(n.a) : coefficients.end();
			if (it == coefficients.end()) return g.over(t, self);
			const std::vector<tid> at = each(n.ch, self);
			tid r = g.zero();
			for (uint64_t a = 0; a < it->second.size(); ++a)
				r = g.disj(r, g.conj({ g.var(it->second[a]), g.minterm(at, a) }));
			return r;
		})));
		return g.conj(std::move(parts));
	}

private:
	fid horn(fid phi, const vidset& keep) {
		horn_eliminator h(g, op);
		const fid r = h.run(phi, keep);
		st.horn += h.eliminated;
		return r;
	}
	/// phi over the coefficients of F, when they are few and every quantifier
	/// leaves by the Horn step; for finite algebras.
	std::optional<fid> horn_block(const vidset& F, fid phi) {
		size_t n = 0;
		for (vid f : F) {
			if (g.vars[f].arity > 16) return std::nullopt;
			n += size_t(1) << g.vars[f].arity;
		}
		if (n > o.horn_coefficients) return std::nullopt;
		std::map<vid, vids> cs;
		auto e = expand(F, phi, cs);
		if (!e) return e;
		vids all;
		for (auto& [_, c] : cs) all.insert(all.end(), c.begin(), c.end());
		horn_eliminator h(g, op);
		const fid r = h.run(g.ex(std::move(all), *e));
		if (!bound_in(r).empty()) return std::nullopt;
		st.horn += h.eliminated;
		return r;
	}

	// --- helpers ------------------------------------------------------------------

	std::vector<fid> members(fid phi, fk k) {
		if (g.f(phi).k == k) return g.f(phi).ch;
		return { phi };
	}
	tid subst(tid t, const substitution& s) {
		auto r = op.subst(t, s);
		return r ? *r : t; // callers have excluded variables in leaves
	}
	vidset bound_in(fid phi) {
		vidset out;
		g.visit(phi, [&](fid x) {
			out.insert(g.f(x).vars.begin(), g.f(x).vars.end());
			return true;
		});
		return out;
	}
	/// The variables in the arguments of the applications of F in phi.
	vidset argument_vars(fid phi, const vidset& F) {
		vidset out;
		for (tid a : op.apps_of(phi, F))
			for (tid c : g.t(a).ch)
				for (vid v : g.fv_t(c)) out.insert(v);
		return out;
	}
	// --- narrowing the quantifiers of phi --------------------------------------------

	/// all over &&, ex over ||, and what does not mention the block goes out
	/// of its scope. Never duplicates a conjunct or disjunct.
	fid narrowed(fid phi) {
		return once<fid>([&](fid x, auto& self) {
			const fnode& n = g.f(x);
			return n.binds() ? push(n.k, n.vars, self(n.ch[0])) : g.over(x, self);
		})(phi);
	}
	fid push(fk k, const vids& vs, fid body) {
		const fnode& n = g.f(body);
		if (!n.joins()) return g.quant(k, vs, body);
		if (n.k == (k == fk::ex ? fk::disj : fk::conj))
			return g.over(body, [&](fid c) { return push(k, vs, c); });
		const vidset V(vs.begin(), vs.end());
		std::vector<fid> out, in;
		for (fid c : n.ch) (op.meets(g.fv(c), V) ? in : out).push_back(c);
		if (out.empty()) return g.quant(k, vs, body);
		if (in.empty()) return body;
		const fid kept = g.junction(n.k, in);
		out.push_back(in.size() == 1 ? push(k, vs, kept) : g.quant(k, vs, kept));
		return g.junction(n.k, std::move(out));
	}

	/// The existential quantifiers of phi that no `all` encloses and that bind
	/// a variable in @p V, pulled to the front with fresh names. phi has a
	/// variable for each quantifier (binders_apart).
	fid lift(fid phi, const vidset& V, vids& front) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			// what stands below an `all` stays
			if (n.k != fk::ex) return n.joins() ? g.over(x, self) : x;
			const fid body = self(n.ch[0]);
			vids stay;
			substitution s;
			for (vid v : n.vars) {
				if (!V.contains(v) || g.is_fn(v)) { stay.push_back(v); continue; }
				const vid w = g.fresh(g.vars[v].name);
				front.push_back(w);
				s.vars[v] = g.var(w);
			}
			const auto b = s.empty() ? std::optional<fid>(body) : op.subst(body, s);
			if (b) return g.ex(stay, *b);
			// a variable of V hidden in a leaf stays bound where it is
			front.resize(front.size() - s.vars.size());
			return g.ex(n.vars, body);
		})(phi);
	}

	// --- the block ---------------------------------------------------------------------

	fid innermost_first(fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			fid body = self(n.ch[0]);
			vids fs, xs;
			for (vid v : n.vars) (g.is_fn(v) ? fs : xs).push_back(v);
			if (!fs.empty()) {
				const auto b = n.k == fk::ex ? ex_block(fs, body) : all_block(fs, body);
				st.failed += !b;
				body = b ? *b : g.quant(n.k, fs, body);
			}
			return g.quant(n.k, xs, body);
		})(phi);
	}

	std::optional<fid> block(vidset F, fid phi, size_t opens) {
		if (op.hidden_in_leaf(phi, F)) return std::nullopt;
		for (size_t round = 0; round < o.max_rounds; ++round) {
			if (o.horn) phi = horn(phi, argument_vars(phi, F));
			phi = narrowed(settled(F, phi));
			std::erase_if(F, [&](vid f) { return !g.mentions(phi, f); });
			if (F.empty()) return phi;
			const fnode n = g.f(phi);
			// ex F goes over || and past ex x
			if (n.k == fk::disj) {
				std::vector<fid> m;
				for (fid c : n.ch) {
					auto r = block(F, c, opens);
					if (!r) return r;
					m.push_back(*r);
				}
				return g.disj(std::move(m));
			}
			if (n.k == fk::ex) {
				auto r = block(F, n.ch[0], opens);
				if (!r) return r;
				return narrowed(g.ex(n.vars, *r));
			}
			if (n.k == fk::conj) {
				const auto groups = grouped(n.ch, F);
				if (groups.size() > 1) {
					std::vector<fid> m;
					for (const auto& grp : groups) {
						auto r = block(F, g.conj(grp), opens);
						if (!r) return r;
						m.push_back(*r);
					}
					return g.conj(std::move(m));
				}
			}
			if (o.constant)
				if (auto r = constant(F, phi)) { phi = *r; continue; }
			if (o.dropped)
				if (auto r = dropped(F, phi)) { phi = *r; continue; }
			vidset bits;
			for (vid f : F) if (g.vars[f].bool_coeffs) bits.insert(f);
			if (!bits.empty()) {
				auto r = coefficients(bits, phi);
				if (!r) return r;
				phi = *r;
				continue;
			}
			// an ex that no all encloses commutes with ex F
			vids front;
			{
				binders_apart names(g, op);
				phi = names.run(phi);
				if (op.meets(g.fv(phi), names.shared)) return coefficients(F, phi);
			}
			const fid body = lift(phi, argument_vars(phi, F), front);
			if (!front.empty()) {
				auto r = block(F, body, opens);
				if (!r) return r;
				return narrowed(g.ex(std::move(front), *r));
			}
			if (o.colouring)
				if (auto r = colouring(F, phi)) return r;
			if (o.pinned || o.naming || o.inequations)
				if (auto r = by_bounds(F, phi)) {
					phi = narrowed(*r);
					if (!op.meets(g.fv(phi), F)) return phi;
					continue;
				}
			if (g.f(phi).k == fk::conj) {
				if (o.pinned)
					if (auto r = one_definition(F, phi)) { phi = *r; continue; }
				if (o.inequations && g.C.atomless())
					if (auto r = split_inequations(F, phi, opens)) return narrowed(*r);
			}
			if (o.prefix) {
				// the plan's size is known before a term is rewritten: a
				// closed sentence with a large one goes to the solver first
				const bool closed = decidable(F, phi);
				for (size_t most : { closed ? o.named_before_decide : o.max_named,
					o.max_named })
				{
					if (auto r = name_in_prefix(g, op, F, phi, most,
						st.opened, o.any_plan)) { ++st.prefix; return *r; }
					if (!closed || most == o.max_named) break;
					if (o.horn && !g.C.atomless())
						if (auto r = horn_block(F, phi)) return r;
					if (auto d = decide(F, phi)) return *d ? g.T() : g.F();
				}
			}
			if (auto r = flatten(F, phi)) { phi = *r; continue; }
			if (o.fold)
				if (auto r = fold(F, phi)) { phi = *r; continue; }
			if (o.horn && !g.C.atomless())
				if (auto r = horn_block(F, phi)) return r;
			// the hard core: open one variable, or give the rest away
			const auto v = o.open ? choose(F, phi) : std::nullopt;
			std::optional<fid> next;
			if (v) next = opened(F, *v, phi);
			const bool fits = next && op.apps_of(*next, F).size() <= o.max_apps;
			if (!fits || opens >= o.opens_before_decide)
				if (auto d = decide(F, phi)) return *d ? g.T() : g.F();
			if (!fits) return coefficients(F, phi);
			phi = *next;
			++opens;
			++st.opened;
		}
		return coefficients(F, phi);
	}

	/// The number of distinct nodes of t, counted up to @p cap.
	size_t size(tid t, size_t cap) {
		size_t n = 0;
		g.visit(t, [&](tid) { return ++n <= cap; });
		return n;
	}
	/// phi without the inner variables that sit in no argument of F and whose
	/// quantifier scopes a single atom: they leave first, which often brings
	/// one equation about.
	fid settled(const vidset& F, fid phi) {
		const vidset in = argument_vars(phi, F);
		vids out;
		g.visit(phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (!n.binds() || !g.f(n.ch[0]).is_atom()) return true;
			for (vid v : n.vars) if (!in.contains(v) && !g.is_fn(v)
				&& std::ranges::find(out, v) == out.end()
				&& size(g.f(n.ch[0]).a, o.settle_size) <= o.settle_size)
					out.push_back(v);
			return true;
		});
		for (vid v : out) phi = settle(v, phi);
		return phi;
	}

	/// The conjuncts grouped by the functions of F they share; one without
	/// any is a group of its own.
	std::vector<std::vector<fid>> grouped(const std::vector<fid>& ms, const vidset& F) {
		std::vector<size_t> root(ms.size());
		std::iota(root.begin(), root.end(), size_t(0));
		std::function<size_t(size_t)> find = [&](size_t i) {
			return root[i] == i ? i : root[i] = find(root[i]); };
		std::map<vid, size_t> first;
		for (size_t i = 0; i < ms.size(); ++i)
			for (vid f : F) if (g.mentions(ms[i], f)) {
				auto [it, fresh] = first.try_emplace(f, i);
				if (!fresh) root[find(i)] = find(it->second);
			}
		std::map<size_t, std::vector<fid>> by;
		for (size_t i = 0; i < ms.size(); ++i) by[find(i)].push_back(ms[i]);
		std::vector<std::vector<fid>> out;
		for (auto& [_, m] : by) out.push_back(std::move(m));
		return out;
	}

	/// Is ex F phi a closed sentence, and is there a solver to ask?
	bool decidable(const vidset& F, fid phi) {
		return o.decide
			&& std::ranges::all_of(g.fv(phi), [&](vid v) { return F.contains(v); })
			&& std::ranges::none_of(bound_in(phi), [&](vid v) { return g.is_fn(v); });
	}
	std::optional<bool> decide(const vidset& F, fid phi) {
		if (!decidable(F, phi)) return std::nullopt;
		auto r = o.decide(g, vids(F.begin(), F.end()), phi);
		if (r) ++st.decided;
		return r;
	}
	std::optional<fid> coefficients(const vidset& F, fid phi) {
		std::map<vid, vids> cs;
		auto r = expand(F, phi, cs);
		if (!r) return r;
		++st.coefficients;
		vids all;
		for (auto& [_, c] : cs) all.insert(all.end(), c.begin(), c.end());
		return g.ex(std::move(all), *r);
	}

	// --- constant ------------------------------------------------------------------------

	/// Replaces the functions a constant can stand for. An application inside
	/// an argument counts as both directions.
	std::optional<fid> constant(const vidset& F, fid phi) {
		std::map<vid, std::pair<bool, bool>> can; // may be 0, may be 1
		for (vid f : F) can[f] = { true, true };
		for (tid a : op.apps(phi))
			for (tid c : g.t(a).ch)
				for (vid f : F) if (g.mentions_t(c, f)) can[f] = { false, false };
		g.visit(phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (n.is_atom()) for (tid p : op.apps_in(n.a, F)) {
				auto& [zero, one] = can[g.t(p).a];
				if (!zero && !one) continue;
				int d = op.polarity(n.a, p);
				if (n.k == fk::ne0 && d != 2) d = -d;
				// an equation holds longer when a monotone term shrinks
				if (d != 2 && d != 1) zero = false;
				if (d != 2 && d != -1) one = false;
			}
			return true;
		});
		std::map<vid, tid> by;
		for (auto& [f, c] : can)
			if (c.first) by[f] = g.zero();
			else if (c.second) by[f] = g.one();
		if (by.empty()) return std::nullopt;
		st.constant += by.size();
		return g.over_terms(phi, once<tid>([&](tid t, auto& self) {
			const tnode& n = g.t(t);
			auto it = n.k == tk::app ? by.find(n.a) : by.end();
			return it == by.end() ? g.over(t, self) : it->second;
		}));
	}

	// --- dropped ---------------------------------------------------------------------------

	std::optional<fid> dropped(const vidset& F, fid phi) {
		const fnode n = g.f(phi);
		if (n.k != fk::all) return std::nullopt;
		const auto as = op.apps(n.ch[0]);
		for (vid v : n.vars) {
			if (g.is_fn(v) || op.hidden_in_leaf(phi, { v })) continue;
			// where v stands in the applications of each function
			std::map<vid, std::vector<size_t>> at;
			bool ok = true, any = false;
			for (tid a : as) {
				const tnode& t = g.t(a);
				std::vector<size_t> places;
				for (size_t i = 0; i < t.ch.size(); ++i) {
					const tid c = t.ch[i];
					if (c == g.var(v)) places.push_back(i);
					else if (g.mentions_t(c, v)) ok = false;
				}
				if (!places.empty() && !F.contains(t.a)) ok = false;
				any = any || !places.empty();
				auto [it, fresh] = at.try_emplace(t.a, places);
				if (!fresh && it->second != places) ok = false;
			}
			if (!ok || !any || outside_arguments(n.ch[0], v)) continue;
			substitution s;
			s.vars[v] = g.zero();
			auto r = op.subst(n.ch[0], s);
			if (!r) continue;
			++st.dropped;
			vids left = n.vars;
			std::erase(left, v);
			return g.all(left, *r);
		}
		return std::nullopt;
	}
	/// Does v stand in phi outside all arguments?
	bool outside_arguments(fid phi, vid v) {
		bool found = false;
		g.visit(phi, [&](fid x) {
			if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
				found = found || t == g.var(v);
				return !found && g.t(t).k != tk::app;
			});
			return !found;
		});
		return found;
	}

	// --- colouring -----------------------------------------------------------------------

	struct datum { vid f; std::vector<tid> at; tid value; };

	/// t[a := 0] and t[a := 1] for the application a.
	std::array<tid, 2> halves(tid t, tid a) {
		std::array<tid, 2> r{};
		for (size_t bit : { 0u, 1u }) {
			substitution s;
			s.apps[a] = bit ? g.one() : g.zero();
			r[bit] = subst(t, s);
		}
		return r;
	}
	/// The arguments of the application a, where they are different variables of V.
	template <typename Vars>
	std::optional<vids> tuple_of(tid a, const Vars& V) {
		vids out;
		for (tid c : g.t(a).ch) {
			const tnode& n = g.t(c);
			if (n.k != tk::var || std::ranges::find(V, n.a) == std::ranges::end(V)
				|| std::ranges::find(out, n.a) != out.end()) return std::nullopt;
			out.push_back(n.a);
		}
		return out;
	}
	/// Does an argument of the application a hold a function of F?
	bool nested(tid a, const vidset& F) {
		return std::ranges::any_of(g.t(a).ch,
			[&](tid c) { return op.meets(g.fv_t(c), F); });
	}
	/// Does a term that is not read hold a variable of V in t?
	template <typename Vars>
	bool hides(tid t, const Vars& V) {
		return op.hidden_in_leaf_t(t, vidset(V.begin(), V.end())); }
	/// t with the variables xs put to @p to.
	tid placed(tid t, const vids& xs, const std::vector<tid>& to) {
		substitution s;
		for (size_t i = 0; i < xs.size(); ++i) s.vars[xs[i]] = to[i];
		return subst(t, s);
	}
	/// Reads `f(a) = b` with closed a, b off an equation t = 0.
	std::optional<datum> as_datum(fid atom, const vidset& F) {
		const fnode n = g.f(atom);
		if (n.k != fk::eq0) return std::nullopt;
		const auto as = op.apps_in(n.a, F);
		if (as.size() != 1) return std::nullopt;
		// "not identically 0" is "not 0" for constants only: a leaf may be 0
		// or not, whether or not it holds a variable
		if (op.holds_leaf(n.a)) return std::nullopt;
		const tnode a = g.t(as[0]);
		for (tid c : a.ch) if (!g.fv_t(c).empty()) return std::nullopt;
		const auto [t0, t1] = halves(n.a, as[0]);
		if (!g.fv_t(t0).empty()) return std::nullopt;
		if (!op.surely_zero(g.neg(g.xr(t0, t1)))) return std::nullopt;
		return datum{ a.a, a.ch, t0 };
	}
	std::optional<fid> colouring(const vidset& F, fid phi) {
		if (F.size() < 2) return std::nullopt;
		std::vector<std::vector<datum>> cls;
		for (fid c : members(phi, fk::conj)) {
			std::vector<datum> ds;
			for (fid a : members(c, fk::disj)) {
				auto d = as_datum(a, F);
				if (!d) return std::nullopt;
				ds.push_back(std::move(*d));
			}
			cls.push_back(std::move(ds));
		}
		// two data of one function clash where their points agree and their
		// values do not; every test must be decided
		std::map<std::array<size_t, 4>, bool> clash;
		for (size_t i = 0; i < cls.size(); ++i)
			for (size_t j = 0; j < i; ++j)
				for (size_t p = 0; p < cls[i].size(); ++p)
					for (size_t q = 0; q < cls[j].size(); ++q) {
						const datum &a = cls[i][p], &b = cls[j][q];
						if (a.f != b.f) continue;
						auto z = op.is_zero(g.conj({ g.exponent(a.at, b.at),
							g.xr(a.value, b.value) }));
						if (!z) return std::nullopt;
						clash[{ i, p, j, q }] = !*z;
					}
		std::vector<size_t> pick(cls.size(), 0);
		size_t steps = 0, i = 0;
		while (i < cls.size()) {
			if (++steps > o.colour_steps) return std::nullopt;
			if (pick[i] == cls[i].size()) {
				if (i == 0) { ++st.colouring; return g.F(); }
				pick[i--] = 0;
				++pick[i];
				continue;
			}
			bool ok = true;
			for (size_t j = 0; j < i && ok; ++j)
				if (auto it = clash.find({ i, pick[i], j, pick[j] });
					it != clash.end() && it->second) ok = false;
			if (ok) ++i;
			else ++pick[i];
		}
		++st.colouring;
		return g.T();
	}

	// --- bounds ---------------------------------------------------------------------------

	/// A conjunct `all V E = 0` (V may be empty).
	struct universal { vids V; tid E; std::vector<tid> apps; };

	std::optional<universal> as_universal(fid m, const vidset& F) {
		const fnode n = g.f(m);
		universal u;
		fid b = m;
		if (n.k == fk::all) { u.V = n.vars; b = n.ch[0]; }
		const fnode e = g.f(b);
		if (e.k != fk::eq0) return std::nullopt;
		// a function that is still quantified in phi is no element of B
		for (vid v : u.V) if (g.is_fn(v)) return std::nullopt;
		u.E = e.a;
		u.apps = op.apps_in(u.E, F);
		return u;
	}

	/// The points at which one function, or several functions applied to one
	/// tuple, are asked for their values, and the values as terms.
	struct table {
		std::vector<std::vector<tid>> points;
		std::map<vid, std::vector<tid>> values; // function -> value per point
	};
	size_t point_index(table& tb, const std::vector<tid>& p) {
		for (size_t i = 0; i < tb.points.size(); ++i)
			if (tb.points[i] == p) return i;
		tb.points.push_back(p);
		return tb.points.size() - 1;
	}
	/// Fresh values for the functions fs at every point, such that they are
	/// the values of Boolean functions; @p side collects the equation that
	/// says so when the values are not substituted.
	void name_values(table& tb, const vidset& fs, vids& fresh, tid& side) {
		const size_t n = tb.points.size();
		std::vector<std::vector<tid>> K(n, std::vector<tid>(n, g.zero()));
		for (size_t i = 0; i < n; ++i) {
			K[i][i] = g.one();
			for (size_t j = 0; j < i; ++j) {
				const tid e = g.exponent(tb.points[i], tb.points[j]);
				K[i][j] = K[j][i] = op.surely_zero(e) ? g.zero() : e;
			}
		}
		// the size of the group of points each point can meet, step by step
		std::vector<size_t> group(n, 0);
		for (size_t s = 0; s < n; ++s) {
			if (group[s]) continue;
			std::vector<size_t> in{ s };
			for (size_t q = 0; q < in.size(); ++q)
				for (size_t j = 0; j < n; ++j)
					if (K[in[q]][j] != g.zero()
						&& std::ranges::find(in, j) == in.end()) in.push_back(j);
			for (size_t i : in) group[i] = in.size();
		}
		for (vid f : fs) {
			std::vector<tid> y;
			for (size_t i = 0; i < n; ++i) {
				fresh.push_back(g.fresh(g.vars[f].name));
				y.push_back(g.var(fresh.back()));
			}
			std::vector<tid> val = y;
			for (size_t i = 0; i < n; ++i)
				for (size_t j = 0; j < n; ++j) {
					if (i == j) continue;
					if (group[i] <= o.substitute_max) val[i] = g.disj(val[i], g.conj(K[i][j], y[j]));
					else if (j < i) side = g.disj(side,
						g.conj(K[i][j], g.xr(y[i], y[j])));
				}
			tb.values[f] = std::move(val);
		}
	}

	/// lo <= f(at) and f(at) & nhi = 0, for all values of V.
	struct bound { vids V; std::vector<tid> at; tid lo, nhi; };
	/// What the conjuncts of a formula say about one function: the bounds at the
	/// bound tuple (@p everywhere: there are some) and at other arguments, its
	/// inequations, and the conjuncts without and with a bound argument.
	struct bounded {
		bound whole;
		tid E; // at the tuple, E = 0
		std::vector<bound> images{};
		std::vector<prefixed> nes{};
		std::vector<fid> plain{}, open{};
		bool everywhere = false, other = false; // other: a conjunct of no such form
	};

	/// ex F phi without the functions that leave by the bounds on their values, one
	/// after the other; to the others it is a formula with parameters. First those
	/// that their bounds leave no choice, written out. Then the one with the most
	/// arguments first: its bounds can hold the values of others. Those that stand
	/// together at one tuple leave together.
	std::optional<fid> by_bounds(const vidset& F, fid phi) {
		vids fs, front;
		for (vid f : F) if (g.mentions(phi, f)) fs.push_back(f);
		std::ranges::stable_sort(fs, std::greater{},
			[&](vid f) { return g.vars[f].arity; });
		const fid before = phi;
		for (vid f : fs) {
			if (!g.mentions(phi, f)) continue;
			bounded is = bounds_of(f, F, phi);
			if (is.everywhere) {
				const auto [lo, nhi] = halves(is.E, g.app(f, is.whole.at));
				is.whole.lo = lo, is.whole.nhi = nhi;
			}
			auto r = o.pinned && is.everywhere ? known(f, is) : std::nullopt;
			if (r) r = settled(F, *r);
			else r = together(f, is, F, phi, front);
			if (!r) r = alone(f, F, is, front);
			if (r) phi = *r;
		}
		return phi == before ? std::nullopt
			: std::optional<fid>(g.ex(std::move(front), phi));
	}
	/// The bounds that phi has for f. An equation with one f(t) in it is a lower and
	/// an upper one: E[f(t) := 0] <= f(t) <= E[f(t) := 1]'. Those at the bound tuple
	/// are left as one equation, all that `together` asks of the others.
	bounded bounds_of(vid f, const vidset& F, fid phi) {
		bounded is{ { {}, {}, g.zero(), g.zero() }, g.zero() };
		auto& [whole, E_X, images, nes, plain, open, everywhere, other] = is;
		auto closed = [&](tid a, const auto& V) {
			return std::ranges::none_of(V, [&](vid v) { return g.mentions_t(a, v); }); };
		auto bounds_in = [&](const vids& V, tid E) {
			const fid m = g.all(V, g.eq0(E));
			std::vector<tid> as = op.apps_in(E, { f });
			std::erase_if(as, [&](tid a) { return closed(a, V); });
			if (as.empty()) { plain.push_back(m); return; }
			if (as.size() > 1 || nested(as[0], F)) { open.push_back(m); other = true; return; }
			if (const auto Y = tuple_of(as[0], V); Y && (o.pinned || o.tuple || o.inequations)) {
				const vidset in = argument_vars(m, F);
				const vidset y(Y->begin(), Y->end());
				const auto e = std::ranges::all_of(V, [&](vid v) {
					return y.contains(v) || !in.contains(v); })
					? without(E, V, y) : std::nullopt;
				if (e && !hides(*e, *Y)) {
					if (!everywhere) whole.V = *Y, whole.at = each(*Y, [&](vid v) { return g.var(v); });
					E_X = g.disj(E_X, placed(*e, *Y, whole.at));
					everywhere = true;
					return;
				}
			}
			open.push_back(m);
			const auto all = op.apps_in(E, F);
			if (hides(E, V) || std::ranges::any_of(all, [&](tid a) {
				return a != as[0] && !closed(a, V); })) { other = true; return; }
			const auto [lo, nhi] = halves(E, as[0]);
			images.push_back({ V, g.t(as[0]).ch, lo, nhi });
		};
		prefix_reader reader(g, op, F);
		for (fid m : members(phi, fk::conj)) {
			if (!g.mentions(m, f)) { plain.push_back(m); continue; }
			const vidset in = bound_in(m);
			const auto as = op.apps_of(m, { f });
			if (std::ranges::all_of(as, [&](tid a) { return closed(a, in); })) {
				plain.push_back(m);
				continue;
			}
			if (const auto u = as_universal(m, { f })) {
				for (tid e : parts_of(u->E)) bounds_in(u->V, e);
				continue;
			}
			open.push_back(m);
			auto p = o.inequations ? reader.read(m) : std::nullopt;
			if (!p || p->eq) other = true;
			else nes.push_back(std::move(*p));
		}
		return is;
	}
	/// `ex G phi` as `ex front r`, for f with the bounds @p is and the functions that
	/// equations at its tuple X lead to, two at least, all of them only at X or at
	/// closed arguments: all X ex Y E(X, Y) = 0, and E = 0 at each point, where the
	/// values have names.
	std::optional<fid> together(vid f, const bounded& is, const vidset& F, fid phi,
		vids& front)
	{
		auto elsewhere = [](const bounded& b) {
			return !b.everywhere || b.other || !b.images.empty() || !b.nes.empty(); };
		if (!o.tuple || elsewhere(is)) return std::nullopt;
		const vids& X = is.whole.V;
		// where one bound alone holds others, `alone` writes nothing twice
		auto joined = [&](tid t) {
			return std::ranges::any_of(op.apps_in(t, F), [&](tid a) {
				return std::ranges::any_of(X, [&](vid v) { return g.mentions_t(a, v); }); }); };
		if (!joined(is.whole.lo) || !joined(is.whole.nhi)) return std::nullopt;
		const vidset in(X.begin(), X.end());
		tid E = is.E;
		std::map<vid, tid> at{ { f, g.app(f, is.whole.at) } };
		for (bool more = true; more; ) {
			more = false;
			for (tid a : op.apps_in(E, F)) {
				const vid h = g.t(a).a;
				const auto Y = tuple_of(a, in);
				if (Y && Y->size() == X.size() && at.try_emplace(h, a).second) {
					const bounded b = bounds_of(h, F, phi);
					if (elsewhere(b)) return std::nullopt;
					E = g.disj(E, placed(b.E, b.whole.V, g.t(a).ch));
					more = true;
				} else if (at.contains(h) && at[h] != a && std::ranges::any_of(X,
					[&](vid v) { return g.mentions_t(a, v); })) return std::nullopt;
			}
		}
		if (at.size() < 2) return std::nullopt;
		vidset G;
		for (const auto& [h, a] : at) G.insert(h);
		// the conjuncts, or parts of them, that hold G at closed arguments only
		std::vector<fid> plain;
		for (fid m : members(phi, fk::conj)) {
			auto closed = [&](const auto& as, const auto& V) {
				return std::ranges::none_of(as, [&](tid a) { return std::ranges::any_of(V,
					[&](vid v) { return g.mentions_t(a, v); }); }); };
			if (!op.meets(g.fv(m), G) || closed(op.apps_of(m, G), bound_in(m))) {
				plain.push_back(m);
				continue;
			}
			const auto u = as_universal(m, G);
			if (!u) return std::nullopt;
			for (tid e : parts_of(u->E)) if (closed(op.apps_in(e, G), u->V))
				plain.push_back(g.all(u->V, g.eq0(e)));
		}
		// the points in the order of X
		std::vector<tid> as = op.apps_of(g.conj(plain), G);
		for (tid a : op.apps_in(E, G)) if (a != at[g.t(a).a]
			&& std::ranges::find(as, a) == as.end()) as.push_back(a);
		table tb;
		std::vector<size_t> where;
		for (tid a : as) {
			if (nested(a, F)) return std::nullopt;
			std::vector<tid> q(X.size());
			const auto& to = g.t(at[g.t(a).a]).ch;
			for (size_t l = 0; l < q.size(); ++l)
				q[std::ranges::find(X, g.t(to[l]).a) - X.begin()] = g.t(a).ch[l];
			where.push_back(point_index(tb, q));
		}
		tid side = g.zero();
		name_values(tb, G, front, side);
		substitution s;
		for (size_t k = 0; k < as.size(); ++k) s.apps[as[k]] = tb.values[g.t(as[k]).a][where[k]];
		E = subst(E, s);
		vids ys;
		substitution top;
		for (const auto& [h, a] : at)
			top.apps[a] = g.var(ys.emplace_back(g.fresh(g.vars[h].name)));
		for (size_t q = 0; q < tb.points.size(); ++q) {
			substitution here;
			for (size_t l = 0; l < X.size(); ++l) here.vars[X[l]] = tb.points[q][l];
			for (const auto& [h, a] : at) here.apps[a] = tb.values[h][q];
			side = g.disj(side, subst(E, here));
		}
		auto r = op.subst(g.conj(plain), s);
		if (!r) return r;
		++st.tuple;
		return g.conj({ *r, g.eq0(side), g.all(X, g.ex(ys, g.eq0(subst(E, top)))) });
	}
	/// The terms that t joins.
	std::vector<tid> parts_of(tid t) {
		const tnode& n = g.t(t);
		if (n.k != tk::disj) return { t };
		std::vector<tid> r;
		for (tid c : std::vector<tid>(n.ch)) std::ranges::copy(parts_of(c), std::back_inserter(r));
		return r;
	}
	/// `ex f` of the conjuncts that @p is was read from, as `ex front r`. There is
	/// such an f iff no lower bound meets an upper one where two arguments agree. At
	/// arguments in which nothing bound stands the value has a name, and is a bound
	/// from both sides there.
	std::optional<fid> alone(vid f, const vidset& F, bounded is, vids& front) {
		auto& [whole, E, images, nes, plain, open, everywhere, other] = is;
		const vids& X = whole.V;
		auto eq_all = [&](const vids& V, tid t) { return g.all(V, g.eq0(t)); };
		// no lower bound of a meets an upper one of b, nor the other way round
		auto apart = [&](const bound& a, const bound& b) {
			return g.disj({ g.conj(a.lo, b.nhi), g.conj(b.lo, a.nhi) }); };
		auto whole_at = [&](const std::vector<tid>& t) { return bound{ {}, t,
			placed(whole.lo, X, t), placed(whole.nhi, X, t) }; };

		if (other || (!images.empty() && !o.pairs)
			|| (nes.empty() && !(everywhere ? o.tuple || o.pairs : o.naming))) return std::nullopt;

		// the values at closed arguments, wherever they are asked for
		std::vector<tid> as = op.apps_of(g.conj(plain), { f });
		auto collect = [&](const bound& b) {
			for (tid t : { b.lo, b.nhi }) for (tid a : op.apps_in(t, { f }))
				if (std::ranges::find(as, a) == as.end()) as.push_back(a); };
		collect(whole);
		std::ranges::for_each(images, collect);
		if (std::ranges::any_of(as, [&](tid a) { return nested(a, F); }))
			return std::nullopt;
		std::vector<fid> out;
		if (!nes.empty()) {
			// each inequation is met on a part of the algebra of its own
			if (!as.empty() || !images.empty() || (nes.size() > 1 && !g.C.atomless()))
				return std::nullopt;
			for (const prefixed& n : nes) {
				const auto some = met(f, n, whole);
				if (!some) return some;
				out.push_back(*some);
			}
			++st.inequations;
		}
		table tb;
		for (tid a : as) point_index(tb, g.t(a).ch);
		tid side = g.zero();
		substitution s;
		name_values(tb, { f }, front, side);
		for (tid a : as) s.apps[a] = tb.values[f][point_index(tb, g.t(a).ch)];
		for (bound* b : [&] { std::vector<bound*> r{ &whole };
			for (bound& i : images) r.push_back(&i);
			return r; }()) b->lo = subst(b->lo, s), b->nhi = subst(b->nhi, s);
		if (everywhere) out.push_back(eq_all(X, g.conj(whole.lo, whole.nhi)));
		for (size_t p = 0; p < tb.points.size(); ++p) {
			const tid y = tb.values[f][p];
			const bound at_p{ {}, tb.points[p], y, g.neg(y) };
			side = g.disj(side, apart(whole_at(at_p.at), at_p));
			for (const bound& b : images) out.push_back(eq_all(b.V,
				g.conj({ g.exponent(b.at, at_p.at), apart(b, at_p) })));
		}
		for (size_t i = 0; i < images.size(); ++i) {
			const bound& a = images[i];
			if (everywhere) out.push_back(eq_all(a.V, apart(whole_at(a.at), a)));
			for (size_t j = 0; j <= i; ++j) {
				// the second over its own copy of its variables; one with itself, once
				const vids V = each(images[j].V, [&](vid v) { return g.fresh(g.vars[v].name); });
				const auto to = each(V, [&](vid v) { return g.var(v); });
				auto own = [&](tid t) { return placed(t, images[j].V, to); };
				const bound b{ V, each(images[j].at, own), own(images[j].lo), own(images[j].nhi) };
				vids both = a.V;
				both.insert(both.end(), V.begin(), V.end());
				out.push_back(eq_all(both, g.conj({ g.exponent(a.at, b.at),
					i == j ? g.conj(a.lo, b.nhi) : apart(a, b) })));
			}
		}
		out.push_back(g.eq0(side));
		auto r = op.subst(g.conj(plain), s);
		if (!r) return r;
		out.push_back(*r);
		++(!images.empty() ? st.pairs : everywhere ? st.tuple : st.naming);
		return g.conj(std::move(out));
	}
	/// The inequation n at the bound tuple of its own, met by the better one of the
	/// values that the bounds @p b leave to f.
	std::optional<fid> met(vid f, const prefixed& n, const bound& b) {
		vids Z;
		for (const auto& q : n.blocks) Z.insert(Z.end(), q.vars.begin(), q.vars.end());
		const auto as = op.apps_in(n.term, { f });
		if (as.size() != 1 || hides(n.term, Z)) return std::nullopt;
		const auto z = tuple_of(as[0], Z);
		if (!z || z->size() != Z.size()) return std::nullopt;
		const auto at = g.t(as[0]).ch;
		const auto [n0, n1] = halves(n.term, as[0]);
		const tid lo = placed(b.lo, b.V, at), nhi = placed(b.nhi, b.V, at);
		fid some = g.ne0(g.disj({ g.conj(g.neg(lo), n0), g.conj(g.neg(nhi), n1) }));
		for (size_t i = n.blocks.size(); i-- > 0; ) some = n.blocks[i].all
			? g.all(n.blocks[i].vars, some) : g.ex(n.blocks[i].vars, some);
		return some;
	}
	/// The other conjuncts with f written out, where the bounds at X leave no choice,
	/// by themselves or with equations at one closed argument each: X^s times those.
	std::optional<fid> known(vid f, const bounded& is) {
		const auto& [at_tuple, E, images, nes, plain, open, everywhere, other] = is;
		bound whole = at_tuple;
		if (open.empty() && plain.empty()) return std::nullopt; // nowhere to write it
		if (g.mentions_t(whole.lo, f) || g.mentions_t(whole.nhi, f)) return std::nullopt;
		auto settled_everywhere = [&] {
			return op.surely_zero(g.neg(g.disj(whole.lo, whole.nhi))); };
		std::vector<fid> rest = open;
		if (!settled_everywhere()) {
			bool data = false;
			for (fid m : plain) {
				const fnode& n = g.f(m);
				const auto as = n.k == fk::eq0 ? op.apps_in(n.a, { f }) : std::vector<tid>{};
				if (as.size() != 1 || nested(as[0], { f })) { rest.push_back(m); continue; }
				const auto [lo, nhi] = halves(n.a, as[0]);
				const tid here = g.exponent(whole.at, g.t(as[0]).ch);
				whole.lo = g.disj(whole.lo, g.conj(here, lo));
				whole.nhi = g.disj(whole.nhi, g.conj(here, nhi));
				data = true;
			}
			if (!data || !settled_everywhere()) return std::nullopt;
		} else rest.insert(rest.end(), plain.begin(), plain.end());
		const tid value = g.neg(whole.nhi);
		auto written = once<tid>([&](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			if (!g.mentions_t(t, f)) return t;
			return n.k == tk::app && n.a == f ? placed(value, whole.V, each(n.ch, self))
				: g.over(t, self);
		});
		rest = each(rest, [&](fid m) { return g.over_terms(m, written); });
		rest.push_back(g.all(whole.V, g.eq0(g.conj(whole.lo, whole.nhi))));
		++st.pinned;
		return g.conj(std::move(rest));
	}

	/// A single conjunct may determine f even where the combined bounds mention f.
	std::optional<fid> one_definition(const vidset& F, fid phi) {
		const auto& ms = g.f(phi).ch;
		for (fid m : ms) {
			const fnode& n = g.f(m);
			if (n.k != fk::all || g.f(n.ch[0]).k != fk::eq0) continue;
			for (vid f : F) {
				if (g.vars[f].arity > n.vars.size() || !g.mentions(m, f)) continue;
				bounded b = bounds_of(f, { f }, m);
				if (!b.everywhere) continue;
				const auto [lo, nhi] = halves(b.E, g.app(f, b.whole.at));
				b.whole.lo = lo;
				b.whole.nhi = nhi;
				for (fid c : ms) if (c != m) b.open.push_back(c);
				if (auto r = known(f, b)) return r;
			}
		}
		return std::nullopt;
	}

	/// Several prefixed inequations over an atomless algebra, with common equations.
	std::optional<fid> split_inequations(const vidset& F, fid phi, size_t opens) {
		prefix_reader reader(g, op, F);
		std::vector<fid> eqs, nes;
		for (fid m : g.f(phi).ch) {
			auto p = reader.read(m);
			if (!p) return std::nullopt;
			(p->eq ? eqs : nes).push_back(m);
		}
		if (nes.size() < 2) return std::nullopt;
		const fid common = g.conj(std::move(eqs));
		for (fid& n : nes) {
			auto r = block(F, g.conj(common, n), opens);
			if (!r) return r;
			n = *r;
		}
		++st.inequations;
		return g.conj(std::move(nes));
	}

	/// E with the variables of V not in @p keep quantified away:
	/// all v E = 0 iff E[v := 0] | E[v := 1] = 0.
	template <typename Keep>
	std::optional<tid> without(tid E, const vids& V, const Keep& keep) {
		size_t n = 0;
		for (vid v : V) {
			if (keep.contains(v) || !g.mentions_t(E, v)) continue;
			if (g.is_fn(v)) return std::nullopt;
			if (++n > o.fold_max || op.hidden_in_leaf_t(E, { v })) return std::nullopt;
			E = g.disj({ op.subst_var(E, v, g.zero()), op.subst_var(E, v, g.one()) });
		}
		return E;
	}

	/// f(.. h(t) ..) with f, h in F and nothing bound in t: h(t) gets a name z,
	/// ex z (z = h(t) && phi[h(t) := z]).
	std::optional<fid> flatten(const vidset& F, fid phi) {
		const vidset bound = bound_in(phi);
		for (tid a : op.apps_of(phi, F))
			for (tid c : g.t(a).ch)
				for (tid h : op.apps_in(c, F)) {
					bool free = true;
					for (tid x : g.t(h).ch) {
						if (op.meets(g.fv_t(x), F)) free = false;
						for (vid v : g.fv_t(x)) if (bound.contains(v)) free = false;
					}
					if (!free) continue;
					const vid z = g.fresh(g.vars[g.t(h).a].name);
					substitution s;
					s.apps[h] = g.var(z);
					auto r = op.subst(phi, s);
					if (!r) return r;
					++st.flattened;
					return g.ex({ z }, g.conj(g.eq0(g.xr(g.var(z), h)), *r));
				}
		return std::nullopt;
	}

	// --- fold --------------------------------------------------------------------------------

	std::optional<fid> fold(const vidset& F, fid phi) {
		bool any = false;
		const fid r = once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			const fk atom = n.k == fk::ex ? fk::ne0 : fk::eq0;
			if (!n.binds() || g.f(n.ch[0]).k != atom
				|| !foldable(F, g.f(n.ch[0]).a, n.vars)) return g.over(x, self);
			const auto e = without(g.f(n.ch[0]).a, n.vars, vidset{});
			if (!e) return x;
			any = true;
			++st.fold;
			return g.atom(atom, *e);
		})(phi);
		return any ? std::optional<fid>(r) : std::nullopt;
	}
	bool foldable(const vidset& F, tid t, const vids& Z) {
		vidset in;
		for (vid z : Z) if (g.mentions_t(t, z)) in.insert(z);
		if (in.size() > o.fold_max || op.hidden_in_leaf_t(t, in)) return false;
		bool whole = false;
		for (tid a : op.apps_t(t)) {
			const tnode& n = g.t(a);
			if (!op.meets(g.fv_t(a), in)) continue;
			vidset got;
			for (tid c : n.ch) {
				const tnode& x = g.t(c);
				if (x.k != tk::var || !in.contains(x.a) || !got.insert(x.a).second)
					return false;
			}
			if (got != in) return false;
			if (F.contains(n.a)) whole = true;
		}
		return whole;
	}

	// --- opening ------------------------------------------------------------------------------

	/// The next variable to open: one bound inside phi that sits in an
	/// argument of F. First one that leaves no such variable behind, then the
	/// fewest applications doubled, then the fewest neighbours in arguments,
	/// then the oldest.
	std::optional<vid> choose(const vidset& F, fid phi) {
		const vidset bound = bound_in(phi);
		struct score { size_t apps = 0; vidset near_by{}; };
		std::map<vid, score> cand;
		for (tid a : op.apps_of(phi, F)) {
			varset vs;
			for (tid c : g.t(a).ch) {
				const varset& s = g.fv_t(c);
				vs.insert(s.begin(), s.end());
			}
			for (vid v : vs) if (bound.contains(v) && !g.is_fn(v)) {
				++cand[v].apps;
				cand[v].near_by.insert(vs.begin(), vs.end());
			}
		}
		std::optional<vid> best;
		for (auto& [v, s] : cand) {
			if (op.hidden_in_leaf(phi, { v })) continue;
			if (!best || std::make_pair(s.apps, s.near_by.size())
				< std::make_pair(cand[*best].apps, cand[*best].near_by.size()))
				best = v;
		}
		return best;
	}

	/// phi with v taken out of every argument of F, and quantified away at
	/// once where its quantifier scopes a single atom.
	std::optional<fid> opened(const vidset& F, vid v, fid phi) {
		return settle(v, g.over_terms(phi, once<tid>([&](tid t, auto& self) -> tid {
			if (!g.mentions_t(t, v)) return t;
			const tid r = g.over(t, self);
			if (g.t(t).k != tk::app || !F.contains(g.t(t).a)) return r;
			auto at = [&](tid by) { return g.app(g.t(r).a, each(g.t(r).ch,
				[&](tid c) { return op.subst_var(c, v, by); })); };
			const tid a0 = at(g.zero()), a1 = at(g.one());
			const tid high = g.conj(g.var(v), a1), low = g.conj(g.neg(g.var(v)), a0);
			return g.disj(high, low);
		})));
	}
	/// Qv over one atom, in any algebra: all v t = 0 and ex v t != 0 take the
	/// join of the two cofactors, ex v t = 0 and all v t != 0 their meet.
	fid settle(vid v, fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			const fid body = self(n.ch[0]);
			const fnode& b = g.f(body);
			if (std::ranges::find(n.vars, v) == n.vars.end() || !b.is_atom()
				|| size(b.a, 100 * o.settle_size) > 100 * o.settle_size
				|| op.hidden_in_leaf_t(b.a, { v })) return g.quant(n.k, n.vars, body);
			const tid t0 = op.subst_var(b.a, v, g.zero());
			const tid t1 = op.subst_var(b.a, v, g.one());
			vids left = n.vars;
			std::erase(left, v);
			return g.quant(n.k, left, g.atom(b.k,
				(n.k == fk::ex) == (b.k == fk::ne0) ? g.disj(t0, t1) : g.conj(t0, t1)));
		})(phi);
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__
