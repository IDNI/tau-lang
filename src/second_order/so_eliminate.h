// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_eliminate.h
 * @brief Elimination of quantifiers over Boolean functions.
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
 *                 application of f and stands nowhere else: v is 0. The
 *                 function that ignores v is as good, whatever psi is.
 *   colouring     a conjunction of disjunctions of data f_k(a) = b with
 *                 closed a, b: choose one datum per disjunction so that the
 *                 data chosen for each function agree pairwise.
 *   naming        no variable bound inside phi sits in an argument: each
 *                 value f(t_i) becomes U_j t_i^{t_j} y_j, y_j fresh. The
 *                 vectors K y with K_ij = t_i^{t_j} are exactly the value
 *                 vectors Boolean functions reach.
 *   tuple         conjuncts `all x E(x, f(x), g(x), ...) = 0`, the functions
 *                 applied to the bound tuple itself, beside conjuncts whose
 *                 applications can be named: solvable iff
 *                 all x ex y E(x, y) = 0, and the named values y_i at each
 *                 point t_i satisfy E(t_i, y_i) = 0.
 *   pairs         conjuncts `all x E(x, f(g(x))) = 0` with ONE application
 *                 each, its arguments any terms, beside conjuncts that can
 *                 be named. Each asks l(x) <= f(g(x)) <= u(x) with
 *                 l = E[f := 0], u = E[f := 1]'; solvable iff for every two
 *                 of them g_i(x)^{g_j(z)} l_i(x) u_j(z)' = 0 for all x, z.
 *   pinned        a conjunct `all x E(x, f(x)) = 0` that leaves f(x) no choice
 *                 (E[f := 0] | E[f := 1] is 1): f is E[f := 1]' everywhere.
 *   inequations   beside equations at the bound tuple, one inequation at its
 *                 own bound tuple: some y with E(z, y) = 0 makes it nonzero,
 *                 under its own prefix. Over an atomless algebra several
 *                 inequations are met one by one, over a finite one not:
 *                 f(1) != 0 && f(1)' != 0 needs two atoms.
 *   prefix        a formula with one atom under any prefix: each value is
 *                 named right after its last argument (so_prefix.h).
 *   fold          an equation under `all z` (an inequation under `ex z`)
 *                 whose z occur only as whole argument tuples or outside
 *                 arguments becomes one atom over the minterm coefficients.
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
 * B do not hold for them, so after the constant rule they go to their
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
	size_t max_apps = 256;         ///< applications of F an opening may leave
	size_t max_named = 64;         ///< values named inside a prefix
	/// values named inside a prefix before `decide` is asked; not measured
	size_t named_before_decide = 16;
	size_t opens_before_decide = 2;///< openings before `decide` is asked
	size_t colour_steps = 1000000; ///< search steps of the colouring rule
	/// for the tests: any plan of openings inside a prefix, by this number
	std::optional<uint32_t> any_plan{};
	size_t settle_size = 200;      ///< nodes of an atom whose variables leave
	size_t horn_coefficients = 64; ///< coefficients the Horn step is tried on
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
		std::map<fid, fid> memo;
		fid r = all_rec(phi, memo);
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
					g.disj(g.eq0(g.var(c)), g.eq0(g.neg(g.var(c)))));
			}
			coefficients[f] = std::move(cs);
		}
		std::map<tid, tid> memo;
		parts.push_back(map_terms(phi, [&](tid t) {
			return expand_t(t, coefficients, memo); }));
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

	static bool meets(const varset& a, const vidset& b) {
		for (vid v : b) if (a.contains(v)) return true;
		return false;
	}
	std::vector<fid> members(fid phi, fk k) {
		if (g.f(phi).k == k) return g.f(phi).ch;
		return { phi };
	}
	/// phi with every term rewritten by @p fn.
	template <typename Fn>
	fid map_terms(fid phi, Fn&& fn) {
		std::map<fid, fid> memo;
		return map_terms_rec(phi, fn, memo);
	}
	template <typename Fn>
	fid map_terms_rec(fid phi, Fn& fn, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		switch (n.k) {
		case fk::eq0: r = g.eq0(fn(n.a)); break;
		case fk::ne0: r = g.ne0(fn(n.a)); break;
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(map_terms_rec(c, fn, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: r = g.ex(n.vars, map_terms_rec(n.ch[0], fn, memo)); break;
		case fk::all: r = g.all(n.vars, map_terms_rec(n.ch[0], fn, memo)); break;
		default: break;
		}
		memo.emplace(phi, r);
		return r;
	}
	tid rebuild(const tnode& n, std::vector<tid> ch) {
		switch (n.k) {
		case tk::neg: return g.neg(ch[0]);
		case tk::conj: return g.conj(ch[0], ch[1]);
		case tk::disj: return g.disj(ch[0], ch[1]);
		case tk::xr: return g.xr(ch[0], ch[1]);
		default: return g.app(n.a, std::move(ch));
		}
	}
	tid expand_t(tid t, const std::map<vid, vids>& cs, std::map<tid, tid>& memo) {
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const tnode n = g.t(t);
		tid r = t;
		// a function without arguments is an application as well
		if (!n.ch.empty() || n.k == tk::app) {
			std::vector<tid> ch;
			for (tid c : n.ch) ch.push_back(expand_t(c, cs, memo));
			auto it = n.k == tk::app ? cs.find(n.a) : cs.end();
			if (it == cs.end()) r = rebuild(n, std::move(ch));
			else {
				r = g.zero();
				for (uint64_t a = 0; a < it->second.size(); ++a)
					r = g.disj(r, g.conj(g.var(it->second[a]), g.minterm(ch, a)));
			}
		}
		memo.emplace(t, r);
		return r;
	}
	tid subst(tid t, const substitution& s) {
		auto r = op.subst(t, s);
		return r ? *r : t; // callers have excluded variables in leaves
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
	/// The variables in the arguments of the applications of F in phi.
	vidset argument_vars(fid phi, const vidset& F) {
		vidset out;
		for (tid a : op.apps_of(phi, F))
			for (tid c : std::vector<tid>(g.t(a).ch))
				for (vid v : g.fv_t(c)) out.insert(v);
		return out;
	}
	/// The applications of F in the single term t.
	std::vector<tid> apps_in(tid t, const vidset& F) {
		std::vector<tid> all, out;
		std::set<tid> seen;
		op.apps_t(t, all, seen);
		for (tid a : all) if (F.contains(g.t(a).a)) out.push_back(a);
		return out;
	}

	// --- narrowing the quantifiers of phi --------------------------------------------

	/// all over &&, ex over ||, and what does not mention the block goes out
	/// of its scope. Never duplicates a conjunct or disjunct.
	fid narrow(fid phi, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		switch (n.k) {
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(narrow(c, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: case fk::all: r = push(n.k, n.vars, narrow(n.ch[0], memo)); break;
		default: break;
		}
		memo.emplace(phi, r);
		return r;
	}
	fid push(fk k, const vids& vs, fid body) {
		auto quant = [&](fid b) { return k == fk::ex ? g.ex(vs, b) : g.all(vs, b); };
		const fnode n = g.f(body);
		const fk through = k == fk::ex ? fk::disj : fk::conj;
		const fk beside = k == fk::ex ? fk::conj : fk::disj;
		if (n.k == through) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(push(k, vs, c));
			return through == fk::disj ? g.disj(std::move(m)) : g.conj(std::move(m));
		}
		if (n.k == beside) {
			const vidset V(vs.begin(), vs.end());
			std::vector<fid> out, in;
			for (fid c : n.ch) (meets(g.fv(c), V) ? in : out).push_back(c);
			if (out.empty()) return quant(body);
			if (in.empty()) return body;
			fid kept = beside == fk::conj ? g.conj(in) : g.disj(in);
			out.push_back(in.size() == 1 ? push(k, vs, kept) : quant(kept));
			return beside == fk::conj ? g.conj(std::move(out)) : g.disj(std::move(out));
		}
		return quant(body);
	}
	fid narrowed(fid phi) {
		std::map<fid, fid> memo;
		return narrow(phi, memo);
	}

	/// What `lift` made of the formulas below one ex. A formula that reads a
	/// variable of an ex around it is another one below another ex: in
	/// `ex y (p(y) && ex x n(x,y)) && ex y (q(y) && ex x n(x,y))` the two y may
	/// need two different x, though `ex x n(x,y)` is one node. One that reads
	/// no such variable has one truth, and one witness serves all its places.
	/// So each result is kept with the innermost ex whose variables it reads.
	struct lift_scope {
		const vids* bound = nullptr; ///< of this ex; none outside all of them
		lift_scope* up = nullptr;
		std::map<fid, fid> memo;
	};
	/// The existential quantifiers of phi that no `all` encloses and that bind
	/// a variable in @p V, pulled to the front with fresh names.
	fid lift(fid phi, const vidset& V, vids& front, lift_scope& at) {
		lift_scope* home = &at;
		while (home->up && std::ranges::none_of(*home->bound,
			[&](vid v) { return g.mentions(phi, v); })) home = home->up;
		auto& memo = home->memo;
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(lift(c, V, front, at));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex) {
			lift_scope below{ &n.vars, &at, {} };
			const fid body = lift(n.ch[0], V, front, below);
			vids stay;
			substitution s;
			for (vid v : n.vars) {
				if (!V.contains(v) || g.is_fn(v)) { stay.push_back(v); continue; }
				const vid w = g.fresh(g.vars[v].name);
				front.push_back(w);
				s.vars[v] = g.var(w);
			}
			auto b = s.empty() ? std::optional<fid>(body) : op.subst(body, s);
			// a variable of V hidden in a leaf stays bound where it is
			if (b) r = g.ex(stay, *b);
			else {
				front.resize(front.size() - s.vars.size());
				r = g.ex(n.vars, body);
			}
		}
		memo.emplace(phi, r);
		return r;
	}

	// --- the block ---------------------------------------------------------------------

	fid all_rec(fid phi, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(all_rec(c, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			fid body = all_rec(n.ch[0], memo);
			vids fs, xs;
			for (vid v : n.vars) (g.is_fn(v) ? fs : xs).push_back(v);
			if (!fs.empty()) {
				auto b = n.k == fk::ex ? ex_block(fs, body) : all_block(fs, body);
				if (b) body = *b;
				else {
					++st.failed;
					body = n.k == fk::ex ? g.ex(fs, body) : g.all(fs, body);
				}
			}
			r = n.k == fk::ex ? g.ex(xs, body) : g.all(xs, body);
		}
		memo.emplace(phi, r);
		return r;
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
			lift_scope outside;
			const fid body = lift(phi, argument_vars(phi, F), front, outside);
			if (!front.empty()) {
				auto r = block(F, body, opens);
				if (!r) return r;
				return narrowed(g.ex(std::move(front), *r));
			}
			if (o.colouring)
				if (auto r = colouring(F, phi)) return r;
			if (o.pinned)
				if (auto r = pinned(F, phi)) { phi = *r; continue; }
			if (auto r = by_values(F, phi)) return narrowed(*r);
			if (o.inequations)
				if (auto r = inequations(F, phi, opens)) return narrowed(*r);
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
		std::set<tid> seen;
		std::vector<tid> todo{ t };
		while (!todo.empty() && seen.size() <= cap) {
			const tid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			todo.insert(todo.end(), g.t(x).ch.begin(), g.t(x).ch.end());
		}
		return seen.size();
	}
	/// phi without the inner variables that sit in no argument of F and whose
	/// quantifier scopes a single atom: they leave first, which often brings
	/// one equation about.
	fid settled(const vidset& F, fid phi) {
		const vidset in = argument_vars(phi, F);
		std::set<fid> seen;
		std::vector<fid> todo{ phi };
		vids out;
		while (!todo.empty()) {
			const fid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			const fnode& n = g.f(x);
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
			if (n.vars.empty()) continue;
			const fnode& b = g.f(n.ch[0]);
			if (b.k != fk::eq0 && b.k != fk::ne0) continue;
			for (vid v : n.vars) if (!in.contains(v) && !g.is_fn(v)
				&& std::ranges::find(out, v) == out.end()
				&& size(b.a, o.settle_size) <= o.settle_size) out.push_back(v);
		}
		for (vid v : out) {
			std::map<fid, fid> memo;
			phi = settle(v, phi, memo);
		}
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
			for (tid c : std::vector<tid>(g.t(a).ch))
				for (vid f : F) if (g.mentions_t(c, f)) can[f] = { false, false };
		std::set<fid> seen;
		std::vector<fid> todo{ phi };
		while (!todo.empty()) {
			const fid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			const fnode n = g.f(x);
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
			if (n.k != fk::eq0 && n.k != fk::ne0) continue;
			for (tid p : apps_in(n.a, F)) {
				auto& [zero, one] = can[g.t(p).a];
				if (!zero && !one) continue;
				int d = op.polarity(n.a, p);
				if (n.k == fk::ne0 && d != 2) d = -d;
				// an equation holds longer when a monotone term shrinks
				if (d != 2 && d != 1) zero = false;
				if (d != 2 && d != -1) one = false;
			}
		}
		std::map<vid, tid> by;
		for (auto& [f, c] : can)
			if (c.first) by[f] = g.zero();
			else if (c.second) by[f] = g.one();
		if (by.empty()) return std::nullopt;
		st.constant += by.size();
		std::map<tid, tid> memo;
		return map_terms(phi, [&](tid t) { return constant_t(t, by, memo); });
	}
	tid constant_t(tid t, const std::map<vid, tid>& by, std::map<tid, tid>& memo) {
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const tnode n = g.t(t);
		tid r = t;
		if (n.k == tk::app && by.contains(n.a)) r = by.at(n.a);
		else if (!n.ch.empty()) {
			std::vector<tid> ch;
			for (tid c : n.ch) ch.push_back(constant_t(c, by, memo));
			r = rebuild(n, std::move(ch));
		}
		memo.emplace(t, r);
		return r;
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
		std::set<fid> fs;
		std::set<tid> ts;
		std::vector<fid> todo{ phi };
		std::vector<tid> terms;
		while (!todo.empty()) {
			const fid x = todo.back();
			todo.pop_back();
			if (!fs.insert(x).second) continue;
			const fnode& n = g.f(x);
			if (n.k == fk::eq0 || n.k == fk::ne0) terms.push_back(n.a);
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
		while (!terms.empty()) {
			const tid x = terms.back();
			terms.pop_back();
			if (!ts.insert(x).second) continue;
			if (x == g.var(v)) return true;
			const tnode& t = g.t(x);
			if (t.k != tk::app) terms.insert(terms.end(), t.ch.begin(), t.ch.end());
		}
		return false;
	}

	// --- colouring -----------------------------------------------------------------------

	struct datum { vid f; std::vector<tid> at; tid value; };


	/// Reads `f(a) = b` with closed a, b off an equation t = 0.
	std::optional<datum> as_datum(fid atom, const vidset& F) {
		const fnode n = g.f(atom);
		if (n.k != fk::eq0) return std::nullopt;
		const auto as = apps_in(n.a, F);
		if (as.size() != 1) return std::nullopt;
		// "not identically 0" is "not 0" for constants only: a leaf may be 0
		// or not, whether or not it holds a variable
		if (op.holds_leaf(n.a)) return std::nullopt;
		const tnode a = g.t(as[0]);
		for (tid c : a.ch) if (!g.fv_t(c).empty()) return std::nullopt;
		substitution s0, s1;
		s0.apps[as[0]] = g.zero();
		s1.apps[as[0]] = g.one();
		const tid t0 = subst(n.a, s0), t1 = subst(n.a, s1);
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
						auto z = op.is_zero(g.conj(g.exponent(a.at, b.at),
							g.xr(a.value, b.value)));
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

	// --- naming, tuple, pairs -------------------------------------------------------------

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
		u.apps = apps_in(u.E, F);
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

	std::optional<fid> by_values(const vidset& F, fid phi) {
		if (!o.naming) return std::nullopt;
		const vidset bound = bound_in(phi);
		std::vector<fid> rest;
		std::vector<universal> us;
		for (fid m : members(phi, fk::conj)) {
			bool blocked = false;
			for (vid v : argument_vars(m, F)) if (bound.contains(v)) blocked = true;
			if (!blocked) { rest.push_back(m); continue; }
			auto u = as_universal(m, F);
			if (!u) return std::nullopt;
			us.push_back(std::move(*u));
		}
		const fid R = g.conj(rest);
		// a function inside an argument of another application of F is no
		// point yet (see flatten)
		for (tid a : op.apps_of(R, F))
			for (tid c : std::vector<tid>(g.t(a).ch))
				if (meets(g.fv_t(c), F)) return std::nullopt;
		if (us.empty()) return named(F, R);
		if (o.tuple) if (auto r = tuple(F, us, R)) return r;
		if (o.pairs) if (auto r = pairs(F, us, R)) return r;
		return std::nullopt;
	}

	std::optional<fid> named(const vidset& F, fid R) {
		vids front;
		substitution s;
		tid side = g.zero();
		for (vid f : F) name_function(f, R, front, side, s);
		auto r = op.subst(R, s);
		if (!r) return r;
		++st.naming;
		return g.ex(std::move(front), g.conj(*r, g.eq0(side)));
	}
	table name_function(vid f, fid R, vids& fresh, tid& side, substitution& s) {
		table tb;
		const auto as = op.apps_of(R, { f });
		for (tid a : as) point_index(tb, g.t(a).ch);
		name_values(tb, { f }, fresh, side);
		for (tid a : as) s.apps[a] = tb.values[f][point_index(tb, g.t(a).ch)];
		return tb;
	}

	/// Equations under one tuple X: all X E = 0, a function f of it applied
	/// only as f(X[at[0]], X[at[1]], ...), which is the application app_at.
	struct one_tuple {
		vids X;
		std::map<vid, std::vector<size_t>> at;
		tid E = 0;
		std::map<vid, tid> app_at;
	};
	/// The conjuncts @p us over one tuple, when every function in them is
	/// applied to the bound tuple itself.
	std::optional<one_tuple> merged(const std::vector<universal>& us) {
		one_tuple m;
		vids& X = m.X;
		auto& at = m.at;
		tid& E = m.E;
		E = g.zero();
		std::vector<bool> done(us.size(), false);
		for (size_t left = us.size(); left; --left) {
			// a conjunct sharing a function already placed; the first is free
			size_t i = us.size();
			tid known = 0;
			for (size_t j = 0; j < us.size() && i == us.size(); ++j) {
				if (done[j]) continue;
				for (tid a : us[j].apps)
					if (X.empty() || at.contains(g.t(a).a)) { i = j; known = a; break; }
			}
			if (i == us.size()) return std::nullopt;
			done[i] = true;
			const universal& u = us[i];
			const vidset V(u.V.begin(), u.V.end());
			// the tuple of an application as distinct bound variables
			auto as_vars = [&](tid a) -> std::optional<vids> {
				vids vs;
				for (tid c : g.t(a).ch) {
					const tnode& n = g.t(c);
					if (n.k != tk::var || !V.contains(n.a)
						|| std::ranges::find(vs, n.a) != vs.end())
						return std::nullopt;
					vs.push_back(n.a);
				}
				return vs;
			};
			auto k = as_vars(known);
			if (!k) return std::nullopt;
			if (X.empty()) {
				for (vid v : *k) X.push_back(g.fresh(g.vars[v].name));
				std::vector<size_t> id(X.size());
				std::iota(id.begin(), id.end(), size_t(0));
				at[g.t(known).a] = std::move(id);
			}
			if (k->size() != X.size()) return std::nullopt;
			std::map<vid, size_t> place;
			const auto& kat = at[g.t(known).a];
			for (size_t l = 0; l < k->size(); ++l) place[(*k)[l]] = kat[l];
			for (tid a : u.apps) {
				auto vs = as_vars(a);
				if (!vs || vs->size() != X.size()) return std::nullopt;
				std::vector<size_t> p;
				for (vid v : *vs) {
					auto it = place.find(v);
					if (it == place.end()) return std::nullopt;
					p.push_back(it->second);
				}
				auto [it, fresh] = at.try_emplace(g.t(a).a, p);
				if (!fresh && it->second != p) return std::nullopt;
			}
			// the bound variables outside the tuple leave by their cofactors
			auto e = without(u.E, u.V, place);
			if (!e) return std::nullopt;
			substitution s;
			for (auto [v, l] : place) s.vars[v] = g.var(X[l]);
			auto placed = op.subst(*e, s);
			if (!placed) return std::nullopt;
			E = g.disj(E, *placed);
		}
		for (auto& [f, p] : at) {
			std::vector<tid> args;
			for (size_t l : p) args.push_back(g.var(X[l]));
			m.app_at[f] = g.app(f, std::move(args));
		}
		return m;
	}
	/// Solvable at every tuple: all X ex y E(X, y) = 0.
	fid solvable(const one_tuple& m) {
		substitution s;
		vids ys;
		for (auto [f, a] : m.app_at) {
			ys.push_back(g.fresh(g.vars[f].name));
			s.apps[a] = g.var(ys.back());
		}
		return g.all(m.X, g.ex(ys, g.eq0(subst(m.E, s))));
	}

	/// Functions applied to the bound tuple itself.
	std::optional<fid> tuple(const vidset& F, const std::vector<universal>& us,
		fid R)
	{
		auto m = merged(us);
		if (!m) return std::nullopt;
		const auto& [X, at, E, app_at] = *m;
		vidset G;
		for (auto& [f, _] : at) G.insert(f);
		const fid everywhere = solvable(*m);
		vids front;
		// the values asked for by R, at points in the order of X
		tid side = g.zero();
		substitution s;
		table tb;
		std::map<tid, size_t> where;
		for (tid a : op.apps_of(R, G)) {
			const tnode n = g.t(a);
			std::vector<tid> p(X.size());
			for (size_t l = 0; l < p.size(); ++l) p[at.at(n.a)[l]] = n.ch[l];
			where[a] = point_index(tb, p);
		}
		if (!tb.points.empty()) name_values(tb, G, front, side);
		for (auto [a, i] : where) s.apps[a] = tb.values[g.t(a).a][i];
		for (size_t i = 0; i < tb.points.size(); ++i) {
			substitution si;
			for (size_t l = 0; l < X.size(); ++l) si.vars[X[l]] = tb.points[i][l];
			for (auto [f, a] : app_at) si.apps[a] = tb.values[f][i];
			auto e = op.subst(E, si);
			if (!e) return std::nullopt;
			side = g.disj(side, *e);
		}
		for (vid f : F) if (!G.contains(f)) name_function(f, R, front, side, s);
		auto r = op.subst(R, s);
		if (!r) return r;
		++st.tuple;
		return g.conj(everywhere, g.ex(std::move(front), g.conj(*r, g.eq0(side))));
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
			E = g.disj(op.subst_var(E, v, g.zero()), op.subst_var(E, v, g.one()));
		}
		return E;
	}

	/// Universal equations with one application each.
	std::optional<fid> pairs(const vidset& F, const std::vector<universal>& us,
		fid R)
	{
		vids front;
		struct bounds { vids V; std::vector<tid> at; tid lo, nhi; };
		std::map<vid, std::vector<bounds>> by;
		for (const auto& u : us) {
			if (u.apps.size() != 1) return std::nullopt;
			for (vid v : u.V) if (op.hidden_in_leaf_t(u.E, { v })) return std::nullopt;
			const tnode a = g.t(u.apps[0]);
			substitution s0, s1;
			s0.apps[u.apps[0]] = g.zero();
			s1.apps[u.apps[0]] = g.one();
			by[a.a].push_back({ u.V, a.ch, subst(u.E, s0), subst(u.E, s1) });
		}
		tid side = g.zero();
		substitution s;
		std::vector<fid> out, inner;
		for (vid f : F) {
			const table tb = name_function(f, R, front, side, s);
			auto& bs = by[f];
			for (size_t i = 0; i < bs.size(); ++i) {
				const bounds& a = bs[i];
				for (size_t j = 0; j <= i; ++j) {
					// the second conjunct over its own copy of its variables
					bounds b = bs[j];
					substitution r;
					for (vid& v : b.V) {
						const vid w = g.fresh(g.vars[v].name);
						r.vars[v] = g.var(w);
						v = w;
					}
					for (tid& t : b.at) t = subst(t, r);
					b.lo = subst(b.lo, r);
					b.nhi = subst(b.nhi, r);
					tid c = g.conj(a.lo, b.nhi);
					if (i != j) c = g.disj(c, g.conj(b.lo, a.nhi));
					vids V = a.V;
					V.insert(V.end(), b.V.begin(), b.V.end());
					out.push_back(g.all(std::move(V),
						g.eq0(g.conj(g.exponent(a.at, b.at), c))));
				}
				for (size_t p = 0; p < tb.points.size(); ++p) {
					const tid y = tb.values.at(f)[p];
					inner.push_back(g.all(a.V, g.eq0(g.conj(
						g.exponent(a.at, tb.points[p]),
						g.disj(g.conj(a.lo, g.neg(y)), g.conj(a.nhi, y))))));
				}
			}
		}
		auto r = op.subst(R, s);
		if (!r) return r;
		inner.push_back(*r);
		inner.push_back(g.eq0(side));
		++st.pairs;
		out.push_back(g.ex(std::move(front), g.conj(std::move(inner))));
		return g.conj(std::move(out));
	}

	/// A conjunct that determines one of its functions: the function is
	/// written out in the other conjuncts.
	std::optional<fid> pinned(const vidset& F, fid phi) {
		const auto ms = members(phi, fk::conj);
		if (ms.size() < 2) return std::nullopt;
		for (size_t i = 0; i < ms.size(); ++i) {
			auto u = as_universal(ms[i], F);
			if (!u || u->V.empty()) continue;
			for (tid a : u->apps) {
				const vid f = g.t(a).a;
				vidset X;
				bool ok = std::ranges::none_of(u->apps, [&](tid b) {
					return b != a && (g.t(b).a == f || g.fv_t(b).contains(f)); });
				for (tid c : std::vector<tid>(g.t(a).ch)) {
					const tnode& n = g.t(c);
					ok = ok && n.k == tk::var && X.insert(n.a).second
						&& std::ranges::find(u->V, n.a) != u->V.end();
				}
				if (!ok) continue;
				auto e = without(u->E, u->V, X);
				if (!e) continue;
				bool leaf = false;
				for (vid x : X) if (op.hidden_in_leaf_t(*e, { x })) leaf = true;
				if (leaf) continue;
				substitution s0, s1;
				s0.apps[a] = g.zero();
				s1.apps[a] = g.one();
				const tid e0 = subst(*e, s0), e1 = subst(*e, s1);
				if (!op.surely_zero(g.neg(g.disj(e0, e1)))) continue;
				const std::vector<tid> at = g.t(a).ch;
				std::vector<fid> out{ g.all(u->V, g.eq0(g.conj(e0, e1))) };
				std::map<tid, tid> memo;
				for (size_t j = 0; j < ms.size(); ++j) if (j != i)
					out.push_back(map_terms(ms[j], [&](tid t) {
						return define_t(t, f, at, g.neg(e1), memo); }));
				++st.pinned;
				return g.conj(std::move(out));
			}
		}
		return std::nullopt;
	}
	/// t with f(s) written as @p value at the variables @p at := s.
	tid define_t(tid t, vid f, const std::vector<tid>& at, tid value,
		std::map<tid, tid>& memo)
	{
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const tnode n = g.t(t);
		tid r = t;
		if (g.mentions_t(t, f)) {
			std::vector<tid> ch;
			for (tid c : n.ch) ch.push_back(define_t(c, f, at, value, memo));
			if (n.k == tk::app && n.a == f) {
				substitution s;
				for (size_t i = 0; i < ch.size(); ++i) s.vars[g.t(at[i]).a] = ch[i];
				r = subst(value, s);
			} else r = rebuild(n, std::move(ch));
		}
		memo.emplace(t, r);
		return r;
	}

	/// Equations and inequations, each one atom under its prefix.
	std::optional<fid> inequations(const vidset& F, fid phi, size_t opens) {
		std::vector<fid> eqs, nes;
		prefix_reader reader(g, op, F);
		std::vector<prefixed> ns;
		for (fid m : members(phi, fk::conj)) {
			auto p = reader.read(m);
			if (!p) return std::nullopt;
			if (p->eq) eqs.push_back(m);
			else { nes.push_back(m); ns.push_back(std::move(*p)); }
		}
		if (nes.empty() || (nes.size() > 1 && !g.C.atomless()))
			return std::nullopt;
		if (nes.size() > 1) {
			// each inequation is met on a part of the algebra of its own
			for (const prefixed& n : ns) for (const auto& b : n.blocks)
				for (vid v : b.vars)
					if (op.hidden_in_leaf_t(n.term, { v })) return std::nullopt;
			std::vector<fid> out;
			for (fid n : nes) {
				std::vector<fid> one = eqs;
				one.push_back(n);
				auto r = block(F, g.conj(std::move(one)), opens);
				if (!r) return r;
				out.push_back(*r);
			}
			++st.inequations;
			return g.conj(std::move(out));
		}
		if (eqs.empty()) return std::nullopt; // one atom: see so_prefix.h
		std::vector<universal> us;
		for (fid e : eqs) {
			auto u = as_universal(e, F);
			if (!u || u->V.empty()) return std::nullopt;
			us.push_back(std::move(*u));
		}
		auto m = merged(us);
		if (!m) return std::nullopt;
		// the inequation at its own bound tuple, in the order of X
		const prefixed& n = ns[0];
		vidset bound;
		for (const auto& b : n.blocks) bound.insert(b.vars.begin(), b.vars.end());
		if (bound.size() != m->X.size()) return std::nullopt;
		for (vid v : bound) if (op.hidden_in_leaf_t(n.term, { v })) return std::nullopt;
		for (vid v : m->X) if (op.hidden_in_leaf_t(m->E, { v })) return std::nullopt;
		std::vector<std::optional<vid>> Z(m->X.size());
		std::map<vid, vid> y_of;
		substitution sn, se;
		vids ys;
		auto y = [&](vid f) {
			auto [it, fresh] = y_of.try_emplace(f, 0);
			if (fresh) ys.push_back(it->second = g.fresh(g.vars[f].name));
			return g.var(it->second);
		};
		for (tid a : apps_in(n.term, F)) {
			const tnode& t = g.t(a);
			auto it = m->at.find(t.a);
			if (it == m->at.end() || t.ch.size() != Z.size()) return std::nullopt;
			for (size_t l = 0; l < t.ch.size(); ++l) {
				const tnode& c = g.t(t.ch[l]);
				if (c.k != tk::var || !bound.contains(c.a)) return std::nullopt;
				auto& z = Z[it->second[l]];
				if (z && *z != c.a) return std::nullopt;
				z = c.a;
			}
			sn.apps[a] = y(g.t(a).a);
		}
		vidset distinct;
		for (const auto& z : Z) if (!z || !distinct.insert(*z).second)
			return std::nullopt;
		for (size_t l = 0; l < Z.size(); ++l) se.vars[m->X[l]] = g.var(*Z[l]);
		for (auto [f, a] : m->app_at) se.apps[a] = y(f);
		fid some = g.conj(g.eq0(subst(m->E, se)), g.ne0(subst(n.term, sn)));
		some = g.ex(ys, some);
		for (size_t i = n.blocks.size(); i-- > 0; )
			some = n.blocks[i].all ? g.all(n.blocks[i].vars, some)
				: g.ex(n.blocks[i].vars, some);
		++st.inequations;
		return g.conj(solvable(*m), some);
	}

	/// f(.. h(t) ..) with f, h in F and nothing bound in t: h(t) gets a name z,
	/// ex z (z = h(t) && phi[h(t) := z]).
	std::optional<fid> flatten(const vidset& F, fid phi) {
		const vidset bound = bound_in(phi);
		for (tid a : op.apps_of(phi, F))
			for (tid c : std::vector<tid>(g.t(a).ch))
				for (tid h : apps_in(c, F)) {
					bool free = true;
					for (tid x : std::vector<tid>(g.t(h).ch)) {
						if (meets(g.fv_t(x), F)) free = false;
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
		std::map<fid, fid> memo;
		const fid r = fold_rec(F, phi, memo, any);
		if (!any) return std::nullopt;
		return r;
	}
	fid fold_rec(const vidset& F, fid phi, std::map<fid, fid>& memo, bool& any) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(fold_rec(F, c, memo, any));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			const fk atom = n.k == fk::ex ? fk::ne0 : fk::eq0;
			const fnode b = g.f(n.ch[0]);
			if (b.k == atom && foldable(F, b.a, n.vars)) {
				auto e = without(b.a, n.vars, vidset{});
				if (e) {
					any = true;
					++st.fold;
					r = atom == fk::eq0 ? g.eq0(*e) : g.ne0(*e);
				}
			} else {
				const fid c = fold_rec(F, n.ch[0], memo, any);
				r = n.k == fk::ex ? g.ex(n.vars, c) : g.all(n.vars, c);
			}
		}
		memo.emplace(phi, r);
		return r;
	}
	bool foldable(const vidset& F, tid t, const vids& Z) {
		vidset in;
		for (vid z : Z) if (g.mentions_t(t, z)) in.insert(z);
		if (in.size() > o.fold_max || op.hidden_in_leaf_t(t, in)) return false;
		bool whole = false;
		std::vector<tid> as;
		std::set<tid> seen;
		op.apps_t(t, as, seen);
		for (tid a : as) {
			const tnode n = g.t(a);
			if (!meets(g.fv_t(a), in)) continue;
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
		struct score { size_t apps = 0; vidset near{}; };
		std::map<vid, score> cand;
		for (tid a : op.apps_of(phi, F)) {
			varset vs;
			for (tid c : std::vector<tid>(g.t(a).ch)) {
				const varset& s = g.fv_t(c);
				vs.insert(s.begin(), s.end());
			}
			for (vid v : vs) if (bound.contains(v) && !g.is_fn(v)) {
				++cand[v].apps;
				cand[v].near.insert(vs.begin(), vs.end());
			}
		}
		std::optional<vid> best;
		for (auto& [v, s] : cand) {
			if (op.hidden_in_leaf(phi, { v })) continue;
			if (!best || std::make_pair(s.apps, s.near.size())
				< std::make_pair(cand[*best].apps, cand[*best].near.size()))
				best = v;
		}
		return best;
	}

	/// phi with v taken out of every argument of F, and quantified away at
	/// once where its quantifier scopes a single atom.
	std::optional<fid> opened(const vidset& F, vid v, fid phi) {
		std::map<tid, tid> memo;
		const fid r = map_terms(phi, [&](tid t) { return open_t(F, v, t, memo); });
		std::map<fid, fid> fmemo;
		return settle(v, r, fmemo);
	}
	tid open_t(const vidset& F, vid v, tid t, std::map<tid, tid>& memo) {
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const tnode n = g.t(t);
		tid r = t;
		if (!n.ch.empty() && g.mentions_t(t, v)) {
			std::vector<tid> ch;
			for (tid c : n.ch) ch.push_back(open_t(F, v, c, memo));
			r = rebuild(n, ch);
			if (n.k == tk::app && F.contains(n.a)) {
				std::vector<tid> c0, c1;
				for (tid c : ch) {
					c0.push_back(op.subst_var(c, v, g.zero()));
					c1.push_back(op.subst_var(c, v, g.one()));
				}
				r = g.disj(g.conj(g.var(v), g.app(n.a, std::move(c1))),
					g.conj(g.neg(g.var(v)), g.app(n.a, std::move(c0))));
			}
		}
		memo.emplace(t, r);
		return r;
	}
	/// Qv over one atom, in any algebra: all v t = 0 and ex v t != 0 take the
	/// join of the two cofactors, ex v t = 0 and all v t != 0 their meet.
	fid settle(vid v, fid phi, std::map<fid, fid>& memo) {
		if (auto it = memo.find(phi); it != memo.end()) return it->second;
		const fnode n = g.f(phi);
		fid r = phi;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(settle(v, c, memo));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
		} else if (n.k == fk::ex || n.k == fk::all) {
			const bool ex = n.k == fk::ex;
			fid body = settle(v, n.ch[0], memo);
			vids vs = n.vars;
			const fnode b = g.f(body);
			if (std::ranges::find(vs, v) != vs.end()
				&& (b.k == fk::eq0 || b.k == fk::ne0)
				&& size(b.a, 100 * o.settle_size) <= 100 * o.settle_size
				&& !op.hidden_in_leaf_t(b.a, { v }))
			{
				const tid t0 = op.subst_var(b.a, v, g.zero());
				const tid t1 = op.subst_var(b.a, v, g.one());
				const tid t = ex == (b.k == fk::ne0) ? g.disj(t0, t1) : g.conj(t0, t1);
				body = b.k == fk::eq0 ? g.eq0(t) : g.ne0(t);
				std::erase(vs, v);
			}
			r = ex ? g.ex(vs, body) : g.all(vs, body);
		}
		memo.emplace(phi, r);
		return r;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__
