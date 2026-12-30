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
 * The rules stand in a table, `eliminator::rules`, for the loop of so_rules.h.
 * After trying Horn clauses, quantifiers are narrowed (`ex F` goes over a
 * disjunction, leaves the conjuncts without F outside, and splits into
 * groups of conjuncts that share a function). The other rules follow,
 * cheapest first, and again after every step:
 *
 *   Horn clauses  tuples of universal names, repeated alike in all calls of
 *                 a function, at most one positive literal per clause (or the
 *                 dual): use the common corner and its neighbours.
 *   own variables functions are applied to bitstrings and to tuples of variables
 *                 that stand nowhere else: few arguments are enough (so_own.h).
 *   dropped       a leading variable fills the same places of each function
 *                 and stands nowhere else: fix it at 0. For an existential
 *                 variable this needs unrestricted coefficients.
 *   constant      every application of f only helps when f grows, or only
 *                 when it shrinks: f is 1, or 0.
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
 *     pinned      l is u everywhere: f is u, written out in all conjuncts. What
 *                 closure leaves is l if the other conjuncts stay true when f
 *                 shrinks, and u if they do when it grows. An odd number of
 *                 calls at x, each moved by an offset, also determines f: the
 *                 sum of these moves undoes itself.
 *     inequations one at a bound tuple of its own takes the better of l and u,
 *                 under its own prefix. Over an atomless algebra several
 *                 inequations are met one by one, over a finite one not:
 *                 f(1) != 0 && f(1)' != 0 needs two atoms.
 *   turned        one equation summing calls at powers of a signed
 *                 permutation. A unit also fixes the function in the rest.
 *   offsets       equations that each sum an even number of calls at x moved by
 *                 complements, as in f(x) ^ f(x') = u(x). If the same calls
 *                 stand there when x moves by c, u has to stay the same, and
 *                 one place of f that c complements is written out.
 *   orbits        f(x) <= f(y) or f(x) = f(y), where each place of y depends on
 *                 one of x, beside values at points. If the places move by the
 *                 powers of one signed permutation, a point leads to another iff
 *                 one power does, place by place. Compare these two values.
 *   closure       equations and masked inequations whose values follow
 *                 from each other, as in f(x) <= f(step(x)).
 *                 Independent pairs, least functions, two values at a time, or
 *                 elimination where the equations are sums of values, on
 *                 decision diagrams (so_closure.h). No variable is opened.
 *   inner calls   open small tables inside arguments and try closure on
 *                 the remaining functions with these coefficients free.
 *   prefix        a formula with one atom under any prefix: each value is
 *                 named right after its last argument (so_prefix.h).
 *   fold          an equation under `all z` (an inequation under `ex z`)
 *                 whose z occur only as whole argument tuples or outside
 *                 arguments becomes one atom over the minterm coefficients.
 *   flatten       f(.. h(t) ..) with f and h of the block and nothing bound
 *                 in t: h(t) gets a name.
 *
 * Before the blocks, a part of the formula with functions of functions, F(g) = h over
 * an atomless algebra, is asked with the arguments left out that all functions have
 * alike (so_inner.h). Finite and crisp tables keep a shorter tuple.
 *
 * Every rule is an equivalence in every Boolean algebra unless it says
 * otherwise.
 *
 * First-order variables leave by the step of so_horn.h, exact in any algebra
 * where at most one inequation meets them: those in no argument of F before
 * the rules are tried, and those left at the end in closed questions or
 * over a finite algebra. In open formulas over an atomless algebra
 * anti-prenexing takes the rest. Over a finite algebra a
 * block with few minterm coefficients is also tried on them, and taken when
 * every quantifier leaves: the sentence was then a Horn one, or one that only
 * did not look it, and no solver is needed.
 *
 * When none applies, open one bound variable v into two cofactors,
 * `f(t(v)) = v f(t(1)) | v' f(t(0))`, and try the rules again.
 * Past the opening budget, or before the first opening where
 * the values to name are many, the hard rest is decided by a solver when it
 * has few free elements and can be asked over {0, 1} (so_pointwise.h), or is
 * closed and can be asked over the bits of a finite algebra
 * (`elimination_options::decide`), and otherwise written over the 2^k minterm
 * coefficients: f(t) = U_a c_a t^a with c_a fresh, which is exact in every
 * algebra.
 *
 * The functions of an `sbf[k]` variable have coefficients in {0, 1} only
 * (`var_info::bool_coeffs`). The rules that build a function out of values of
 * B need a witness with bit coefficients to apply to them. Otherwise
 * they go to their coefficients, each 0 or 1.
 *
 * No rule relies on an undecided zero test. A function variable hidden in an
 * opaque leaf or atom makes the block fail (`nullopt`), and the caller keeps
 * the quantifier.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__
#define __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__

#include <iterator>

#include "so_closure.h"
#include "so_horn.h"
#include "so_inner.h"
#include "so_own.h"
#include "so_rules.h"

namespace idni::tau_lang::second_order {

/// The switches and budgets of the method. The rule switches exist for the
/// tests, which run each rule against the oracle on its own.
struct elimination_options {
	bool own = true, constant = true, dropped = true, colouring = true, naming = true, tuple = true,
		pairs = true, pinned = true, closure = true, inequations = true, prefix = true,
		horn = true, horn_clauses = true, fold = true, open = true, inner = true;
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
	/// nodes of an atom whose variables leave, and those that a bound written at
	/// several places adds
	size_t settle_size = 200;
	size_t closure_nodes = 100000; ///< of the diagrams of the closure rule
	/// coefficients the Horn step is tried on; not measured
	size_t horn_coefficients = 64;
	/// free elements of a block that the solver is asked about; not measured
	size_t decide_free = 4;
	/// `ex F phi` without a quantifier, over its free elements, or gives up.
	std::function<std::optional<fid>(ir&, const vids&, fid)> decide{};
};

/// How often each step was taken.
struct elimination_stats {
	size_t own = 0, constant = 0, dropped = 0, colouring = 0, naming = 0, tuple = 0, pairs = 0,
		pinned = 0, closure = 0, inequations = 0, prefix = 0, horn = 0, horn_clauses = 0,
		inner = 0, fold = 0, opened = 0, flattened = 0, coefficients = 0, decided = 0, failed = 0,
		turned = 0, offsets = 0, orbits = 0;
};

struct eliminator {
	using options = elimination_options;
	eliminator(ir& g, elimination_options o = {}) : g(g), op(g), o(std::move(o)) {}
	ir& g;
	ops op;
	elimination_options o;
	elimination_stats st;

	/// `ex F phi` without F, or nullopt when F cannot be eliminated.
	std::optional<fid> ex_block(const vids& F, fid phi) {
		begin_request(phi, F);
		return block(F, phi, false);
	}
	/// `all F phi` without F.
	std::optional<fid> all_block(const vids& F, fid phi) {
		begin_request(phi, F);
		return block(F, phi, true);
	}
	/// Eliminates every function quantifier of phi, innermost first. One that
	/// cannot be eliminated stays (`elimination_stats::failed` counts them).
	fid eliminate_all(fid phi) {
		begin_request(phi, {});
		fid r = innermost_first(phi);
		// Sums and orbits leave an equation for every two of them. Joined they can
		// have a large diagram, so each is asked by itself.
		const bool pairs = decision && (st.offsets || st.orbits);
		if (pairs) r = narrowed(r);
		// Eliminating the outer functions can introduce fresh element
		// binders after the inner Horn step, also in a closed sentence
		// over an atomless algebra.
		if (o.horn && (decision || !g.C.atomless()) && r != g.T() && r != g.F())
			r = *horn(r, {});
		return r;
	}
	/// `f(t)` written over fresh coefficients for every f in F; the variables
	/// are returned in @p coefficients, one per point reached by the calls.
	std::optional<fid> expand(const vidset& F, fid phi,
		std::map<vid, vids>& coefficients)
	{
		if (op.hidden_in_leaf(phi, F)) return std::nullopt;
		return expand_read(F, phi, coefficients);
	}
	/// A function as a term on its arguments and what remains for
	/// the scalar solver. Only commit to a crisp result when every
	/// coefficient is a bit, even if the derivation used the full base.
	struct definition { vids args; tid term; fid rest; };
	std::optional<definition> solve_for(vid f, fid phi, const vids& params) {
		const vidset F{ f };
		if (g.vars[f].letters || op.hidden_in_leaf(phi, F)) return {};
		definition out{ {}, g.zero(), g.T() };
		const fid parts = narrowed(phi);
		if (const auto interval = from_bounds(f, parts, out)) {
			out.rest = *interval;
			return accepted(f, std::move(out), params);
		}
		if (auto d = written(f, parts)) {
			d->term = shorter(d->term);
			d->rest = *horn(d->rest, {});
			if (auto r = accepted(f, std::move(*d), params)) return r;
		}
		closure_solver solver(g, op, F, o.closure_nodes);
		const auto r = solver.run(phi, &out.term);
		if (!r) return {};
		++st.closure;
		out.args = std::move(solver.arguments);
		out.rest = *r;
		return accepted(f, std::move(out), params);
	}
private:
	/// The definition with its parameters chosen, if it is a term on the arguments.
	std::optional<definition> accepted(vid f, definition out, const vids& params) {
		if (out.args.size() != g.vars[f].arity) return {};
		const auto r = specialize(out.rest, params, out.term);
		if (!r) return {};
		out.rest = *r;
		if (out.rest == g.F()) out.term = g.zero();
		const vidset args(out.args.begin(), out.args.end());
		bool refused = false;
		g.visit(out.term, [&](tid t) {
			const auto& a = g.t(t);
			refused = refused || a.k == tk::app || a.k == tk::leaf
				|| (a.k == tk::cst && g.vars[f].bool_coeffs)
				|| (a.k == tk::var && !args.contains(a.a));
			return !refused;
		});
		if (refused || g.mentions(out.rest, f)) return {};
		return out;
	}
	/// t, or the term of its decision diagram if that is smaller.
	tid shorter(tid t) {
		ops::dd d(g);
		d.cap = 100 * o.settle_size;
		d.constants_are_points = true;
		const auto r = d.build(t);
		if (!r) return t;
		const tid s = d.term(*r);
		const size_t n = size(t, ~size_t(0));
		return size(s, n) < n ? s : t;
	}
	/// The largest N attainable between lo and the complement of nhi,
	/// simultaneously at every point. Choose the least allowed bit
	/// except where one is allowed and makes N true.
	tid attainable(tid lo, tid nhi, tid n0, tid n1, tid* take) {
		const tid win = g.conj(g.neg(nhi), n1);
		if (take) *take = g.disj(lo, win);
		return g.disj(g.conj(g.neg(lo), n0), win);
	}
	/// Record the same choices for the scalar
	/// solver and the function, substituting later choices into earlier ones.
	std::optional<fid> specialize(fid residual, const vids& params, tid& witness) {
		if (params.empty() || residual == g.F()) return residual;
		tid e = g.zero();
		std::optional<tid> n;
		for (fid p : op.members_view(residual, fk::conj)) {
			if (p == g.T()) continue;
			const auto& a = g.f(p);
			if (a.k == fk::eq0) e = g.disj(e, a.a);
			else if (a.k == fk::ne0 && !n) n = a.a;
			else return {};
		}
		std::vector<tid> values;
		for (vid v : params) {
			const auto [low, high] = op.halves(e, g.var(v));
			tid take = low;
			if (n) {
				const auto [n0, n1] = op.halves(*n, g.var(v));
				n = attainable(low, high, n0, n1, &take);
			}
			values.push_back(take);
			e = g.conj(low, high);
		}
		substitution s;
		std::vector<fid> out{ g.eq0(e) };
		if (n) out.push_back(g.ne0(*n));
		for (size_t i = params.size(); i-- > 0; ) {
			const tid t = op.replaced(values[i], s);
			s.vars[params[i]] = t;
			out.push_back(g.eq(g.var(params[i]), t));
		}
		witness = op.replaced(witness, s);
		return g.conj(std::move(out));
	}
	fid expand_read(const vidset& F, fid phi, std::map<vid, vids>& coefficients) {
		std::vector<fid> parts;
		std::map<vid, std::map<std::vector<bool>, vid>> values;
		const fid body = g.over_terms(phi, once<tid>([&](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			if (n.k != tk::app || !F.contains(n.a)) return g.over(t, self);
			const auto at = each(n.ch, self);
			auto& table = values[n.a];
			return g.table_at(at, [&](const auto& p) {
				auto [it, fresh] = table.try_emplace(p);
				if (fresh) {
					const vid c = it->second = g.fresh(g.vars[n.a].name);
					coefficients[n.a].push_back(c);
					if (g.vars[n.a].bool_coeffs) parts.push_back(
						g.disj({ g.eq0(g.var(c)), g.eq0(g.neg(g.var(c))) }));
				}
				return g.var(it->second);
			});
		}));
		parts.push_back(body);
		return g.conj(std::move(parts));
	}

public:
	/// The rules, in the order in which they are tried.
	static std::span<const rule<eliminator>> rules() {
		using E = eliminator;
		using O = elimination_options;
		using S = elimination_stats;
		using B = quantified;
		using enum after;
		static constexpr rule<E> all[] = {
			{ "unread terms", &E::unread },
			// Read the clauses before a decision diagram changes their spelling.
			{ "Horn clauses", &E::horn_clauses, &O::horn_clauses },
			{ "Horn step", &E::on_elements, &O::horn },
			{ "narrowing", &E::narrowing },
			{ "parts", &E::parts },
			// needs the quantifier of its variables, which may be an ex in front
			{ "own variables", &E::gives<&E::own, again>, &O::own },
			{ "dropped", &E::gives<&E::dropped, again>, &O::dropped },
			{ "ex in front", &E::below_ex },
			{ "constant", &E::gives<&E::constant, again>, &O::constant },
			// the rows below give functions any values of the algebra
			{ "coefficients 0 and 1", &E::bits },
			// the rows below need a variable of its own for every quantifier
			{ "lifting", &E::lifting },
			{ "colouring", &E::gives<&E::colouring, done>, &O::colouring },
			{ "bounds", &E::bounds },
			{ "one definition", &E::gives<&E::one_definition, again>, &O::pinned },
			{ "odd sum", &E::writes<&E::odd_sum, &S::pinned>, &O::pinned },
			{ "turned", &E::turned, &O::closure,
				[](E& e, const B& b) { return b.F.size() == 1 && diagrams(e, b); } },
			{ "offsets", &E::writes<&E::even_sums, &S::offsets>, &O::closure, diagrams },
			{ "orbits", &E::writes<&E::orbits, &S::orbits>, &O::closure, diagrams },
			{ "closure", &E::closure, &O::closure, diagrams },
			{ "open inner calls", &E::gives<&E::open_inner, done>, &O::open,
				[](E& e, const B& b) {
					return e.o.closure && b.F.size() > 1 && diagrams(e, b); } },
			// a bound that is written out can stand under quantifiers, which stay
			{ "preferred bound", &E::gives<&E::preferred, again>, &O::pinned },
			{ "inequations", &E::split_inequations, &O::inequations },
			// the plan's size is known before a term is rewritten: a block
			// with a large one and few free elements goes to the solver first
			{ "prefix", &E::short_prefix },
			{ "Horn step on the coefficients", &E::gives<&E::horn_block, done>, &O::horn, early },
			{ "solver", &E::gives<&E::decide, done>, {}, early },
			{ "prefix", &E::prefix<&O::max_named>, &O::prefix },
			{ "flatten", &E::gives<&E::flatten, again> },
			{ "fold", &E::gives<&E::fold, again>, &O::fold },
			{ "Horn step on the coefficients", &E::gives<&E::horn_block, done>, &O::horn, late },
			// the hard core: open one variable, or give the rest away
			{ "opening", &E::opening, &O::open,
				[](E& e, const B& b) { return b.opens < e.o.opens_before_decide; } },
			{ "solver", &E::gives<&E::decide, done>, {}, late_solver },
			{ "opening", &E::opening, &O::open,
				[](E& e, const B& b) { return b.opens >= e.o.opens_before_decide; } },
			{ "coefficients", &E::coefficients }
		};
		return all;
	}

private:
	std::optional<fid> horn(fid phi, const vidset& keep, bool complete = false) {
		horn_eliminator h(g, op, o.horn_clauses);
		const fid r = h.run(phi, keep);
		if (complete && !op.bound_in(r).empty()) return std::nullopt;
		st.horn_clauses += h.clause_blocks;
		st.horn += h.eliminated;
		return r;
	}
	bool tables_fit(const vidset& F, size_t room) const {
		for (vid f : F) {
			const auto k = g.vars[f].arity;
			if (!high_bits(room, k)) return false;
			room -= size_t(1) << k;
		}
		return true;
	}
	/// phi over the coefficients of F, when they are few and every quantifier
	/// leaves by the Horn step; for finite algebras.
	std::optional<fid> horn_block(const vidset& F, fid phi) {
		if (g.C.atomless() || !tables_fit(F, o.horn_coefficients)) return std::nullopt;
		return horn(over_coefficients(F, phi), {}, true);
	}

	// --- helpers ------------------------------------------------------------------

	fid narrowed(fid phi) { return op.narrowed(phi, ops::scopes::shared); }
	// --- the block ---------------------------------------------------------------------

	// Scope both the output choice and the memo to one translation. A
	// subproblem may have lost the free names of a printed formula, or
	// gained parameters by lifting existentials in a sentence.
	bool decision = false;
	using answers = std::map<std::pair<fid, vidset>, std::optional<fid>>;
	answers closures, inner_calls;
	std::map<std::pair<fid, vid>, std::optional<fid>> turns;
	void begin_request(fid phi, const vids& F) {
		closures.clear();
		inner_calls.clear();
		turns.clear();
		decision = g.leaf_fv.empty() && g.opaque_fv.empty()
			&& std::ranges::all_of(g.fv(phi), [&](vid v) {
				return std::ranges::find(F, v) != F.end(); });
	}
	std::optional<fid> block(const vids& F, fid phi, bool all) {
		auto r = by_rules(*this, { { F.begin(), F.end() }, all ? g.neg(phi) : phi });
		if (!all || !r) return r;
		const fid out = g.neg(*r);
		for (vid f : F) if (g.mentions(out, f)) return std::nullopt;
		return out;
	}
	static bool diagrams(eliminator& e, const quantified& b) {
		return e.decision || !b.opens;
	}

	/// phi, whose functions are elements and functions of an algebra bf<B>[k->1], asked
	/// there; nullopt where they are not, or where the answer cannot be written over B.
	std::optional<fid> over_functions(fid phi) {
		const elimination_stats before = st;
		inner_functions in(g, op);
		auto r = in.read(phi);
		if (r && in.capped) {
			++st.inner;
			return innermost_first(*r);
		}
		if (r) r = in.back(*horn(innermost_first(*r), {}));
		if (r) ++st.inner;
		else st = before; // of an answer that is not used
		return r;
	}
	fid innermost_first(fid phi) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			if (o.inner && std::ranges::any_of(n.vars, [&](vid v) { return g.is_fn(v); }))
				if (const auto r = over_functions(x)) return *r;
			fid body = self(n.ch[0]);
			vids fs, xs;
			for (vid v : n.vars) (g.is_fn(v) ? fs : xs).push_back(v);
			if (!fs.empty()) {
				// Like binders merge. Take a private witness while its
				// quantifier is still here (all F all x by duality).
				if (o.dropped && !xs.empty())
					if (auto r = slice({ fs.begin(), fs.end() }, body, xs, false)) body = *r;
				const auto b = block(fs, body, n.k == fk::all);
				st.failed += !b;
				body = b ? *b : g.quant(n.k, fs, body);
			}
			return g.quant(n.k, xs, body);
		})(phi);
	}

	/// The rule R as a row of the table: what follows when it fits, and when not.
	template <auto R, after Fits>
	after gives(quantified& b) {
		const auto r = (this->*R)(b.F, b.phi);
		if (!r) return after::next;
		b.phi = *r;
		return Fits;
	}
	// Every intervening success ends or restarts the round. The two
	// prefix allowances differ, but a second decision would be identical.
	bool separate_plans() const { return o.prefix && o.named_before_decide != o.max_named; }
	after short_prefix(quantified& b) {
		b.early = separate_plans() && decidable(b.F, b.phi);
		return b.early ? prefix<&elimination_options::named_before_decide>(b) : after::next;
	}
	static bool early(eliminator&, const quantified& b) { return b.early; }
	static bool late(eliminator&, const quantified& b) { return !b.early; }
	static bool late_solver(eliminator& e, const quantified& b) {
		// With two allowances short_prefix has already tested eligibility.
		return !e.separate_plans() && e.decidable(b.F, b.phi);
	}

	after unread(quantified& b) {
		return op.hidden_in_leaf(b.phi, b.F) ? after::refused : after::next;
	}
	/**
	 * ex G all X (H = 1), H a conjunction of clauses with at most one
	 * positive literal each among the X_i and the G_j(X_Dj), one fixed
	 * tuple D_j per function. The clauses are solved together at X = 1
	 * and at each X with a single zero, where a function has one value for
	 * one tuple. Forward chaining gives the least values, and the sentence
	 * holds iff the join of the conflicts is 0.
	 *
	 * The G_j have their coefficients in the whole algebra: with 0 and 1
	 * alone, ex g all x (g(x) & x = p & x) would ask for p in {0,1}. The
	 * terms without X and G can be any terms over the algebra. An
	 * existential element in the prefix is a function of the universals
	 * before it. A universal function is not covered:
	 * all f all x (f(1)' | f(x)) = 1 is false. Under one block of
	 * universals, parts that share no function are read each by itself.
	 * The dual has at most one negative literal in a clause, X = 0 and
	 * each X with a single 1, and join in place of meet.
	 *
	 * After E. Grädel, "Capturing complexity classes by fragments of
	 * second-order logic", Theoretical Computer Science 101 (1992), who has
	 * one universal block before the existentials; see also Theorem 3.2.16
	 * in Finite Model Theory and Its Applications, ch. 3.
	 */
	after horn_clauses(quantified& b) {
		if (g.f(b.phi).k != fk::all) return after::next;
		const auto r = horn_matrix(g).run(b.F, b.phi, &op);
		if (!r) return after::next;
		++st.horn_clauses;
		b.phi = *r;
		return op.meets(g.fv(b.phi), b.F) ? after::next : after::done;
	}
	after on_elements(quantified& b) {
		b.phi = *horn(b.phi, op.argument_vars(b.phi, b.F));
		return after::next;
	}
	after narrowing(quantified& b) {
		b.phi = narrowed(settled(b.F, b.phi));
		std::erase_if(b.F, [&](vid f) { return !g.mentions(b.phi, f); });
		return b.F.empty() ? after::done : after::next;
	}
	after parts(quantified& b) { return by_parts(*this, b); }
	/// ex F ex xs body, as ex xs of what the rules make of ex F body.
	after below(vids xs, fid body, quantified& b) {
		const auto r = by_rules(*this, { b.F, body, {}, b.opens });
		if (!r) return after::refused;
		b.phi = narrowed(g.ex(std::move(xs), *r));
		return after::done;
	}
	after below_ex(quantified& b) {
		const fnode& n = g.f(b.phi);
		return n.k == fk::ex ? below(n.vars, n.ch[0], b) : after::next;
	}
	/// An unrestricted decision suffices when its witness itself has
	/// bit coefficients. Use the same check as for a printed function.
	after bits(quantified& b) {
		vidset fs;
		for (vid f : b.F) if (g.vars[f].bool_coeffs) fs.insert(f);
		if (fs.empty()) return after::next;
		if (b.F.size() == 1 && o.closure && !b.opens && !tables_fit(fs, o.max_apps)) {
			const auto before = st;
			binders_apart names(g, op);
			const fid phi = names.run(b.phi);
			if (names.shared.empty()) if (auto d = solve_for(*fs.begin(), phi, {})) {
				b.phi = d->rest;
				return after::done;
			}
			st = before;
		}
		return coefficients_of(b, fs, after::again);
	}
	/// An ex that no all encloses commutes with ex F.
	after lifting(quantified& b) {
		vids front;
		binders_apart names(g, op);
		b.phi = names.run(b.phi);
		if (op.meets(g.fv(b.phi), names.shared))
			return coefficients(b);
		const fid body = names.lifted(b.phi, op.argument_vars(b.phi, b.F), front);
		return front.empty() ? after::next : below(std::move(front), body, b);
	}
	after bounds(quantified& b) {
		if (!o.pinned && !o.naming && !o.inequations) return after::next;
		const auto r = by_bounds(b.F, b.phi);
		if (!r) return after::next;
		b.phi = narrowed(*r);
		return op.meets(g.fv(b.phi), b.F) ? after::again : after::done;
	}
	template <size_t elimination_options::* Most>
	after prefix(quantified& b) {
		const auto r = name_in_prefix(g, op, b.F, b.phi, o.*Most, st.opened, o.any_plan);
		if (!r) return after::next;
		++st.prefix;
		b.phi = *r;
		return after::done;
	}
	after opening(quantified& b) {
		const auto v = choose(b.F, b.phi);
		if (!v) return after::next;
		const fid r = opened(b.F, *v, b.phi);
		if (r == b.phi || op.apps_of(r, b.F).size() > o.max_apps) return after::next;
		b.phi = r;
		++b.opens;
		++st.opened;
		return after::again;
	}

	/// The number of distinct nodes of t, or one past @p cap if larger.
	size_t size(tid t, size_t cap) {
		size_t n = 0;
		bool stop = false;
		g.visit(t, [&](tid) { stop = ++n > cap; return !stop; }, stop);
		return n;
	}
	/// phi without the inner variables that sit in no argument of F and whose
	/// quantifier scopes a single atom: they leave first, which often brings
	/// one equation about.
	fid settled(const vidset& F, fid phi) {
		const vidset in = op.argument_vars(phi, F);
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

	/// Has ex F phi few free elements and no other function, and is there a
	/// solver to ask?
	bool decidable(const vidset& F, fid phi) {
		if (!o.decide) return false;
		size_t free = 0;
		for (vid v : g.fv(phi))
			if (!F.contains(v) && (g.is_fn(v) || ++free > o.decide_free)) return false;
		bool blocked = false;
		g.visit(phi, [&](fid x) {
			blocked = std::ranges::any_of(g.f(x).vars, [&](vid v) { return g.is_fn(v); });
			return !blocked;
		}, blocked);
		return !blocked;
	}
	std::optional<fid> decide(const vidset& F, fid phi) {
		const auto r = o.decide(g, vids(F.begin(), F.end()), phi);
		st.decided += r.has_value();
		return r;
	}
	fid expand_read(const vidset& F, fid phi, vids& all) {
		std::map<vid, vids> cs;
		const fid body = expand_read(F, phi, cs);
		for (const auto& [_, c] : cs) all.insert(all.end(), c.begin(), c.end());
		return body;
	}
	fid over_coefficients(const vidset& F, fid phi) {
		vids all;
		const fid body = expand_read(F, phi, all);
		return g.ex(std::move(all), body);
	}
	after coefficients_of(quantified& b, const vidset& fs, after next) {
		++st.coefficients;
		b.phi = over_coefficients(fs, b.phi);
		return next;
	}
	after coefficients(quantified& b) { return coefficients_of(b, b.F, after::done); }

	// --- constant ------------------------------------------------------------------------

	/// Does phi stay true when a function of F shrinks (low), or when it grows
	/// (high)? An application inside an argument counts as both directions.
	std::map<vid, ops::extremes> directions(const vidset& F, fid phi) {
		std::map<vid, ops::extremes> can;
		for (vid f : F) can[f] = { true, true };
		for (tid a : op.apps(phi))
			for (tid c : g.t(a).ch)
				for (vid f : F) if (g.mentions_t(c, f)) can[f] = { false, false };
		g.visit(phi, [&](fid x) {
			const fnode& n = g.f(x);
			if (n.is_atom()) for (tid p : op.apps_of(n.a, F)) {
				auto& d = can[g.t(p).a];
				if (d.low || d.high) d.restrict_to(op.polarity(n.a, p, ops::prefers(n.k)));
			}
			return true;
		});
		return can;
	}
	/// Replaces the functions a constant can stand for.
	std::optional<fid> constant(const vidset& F, fid phi) {
		auto can = directions(F, phi);
		std::erase_if(can, [](const auto& p) { return !p.second.low && !p.second.high; });
		if (can.empty()) return std::nullopt;
		st.constant += can.size();
		return g.over_terms(phi, once<tid>([&](tid t, auto& self) {
			const tnode& n = g.t(t);
			if (n.k == tk::app) if (auto i = can.find(n.a); i != can.end())
				return i->second.low ? g.zero() : g.one();
			return g.over(t, self);
		}));
	}

	// --- own variables ---------------------------------------------------------------------

	std::optional<fid> own(const vidset& F, fid phi) {
		const auto r = own_variables(g, op).run(F, phi);
		st.own += r.has_value();
		return r;
	}

	// --- dropped ---------------------------------------------------------------------------

	std::optional<fid> slice(const vidset& F, fid body, const vids& vars, bool all) {
		const auto r = own_variables(g, op).slice(F, body, vars, all);
		st.dropped += r.has_value();
		return r;
	}
	std::optional<fid> dropped(const vidset& F, fid phi) {
		const fnode& n = g.f(phi);
		if (!n.binds()) return std::nullopt;
		const auto r = slice(F, n.ch[0], n.vars, n.k == fk::all);
		if (!r) return std::nullopt;
		return g.quant(n.k, n.vars, *r);
	}

	// --- colouring -----------------------------------------------------------------------

	using datum = std::pair<tid, tid>; // application, value

	/// Different variables of V, also complemented when signs are requested.
	template <typename Vars>
	std::optional<vids> tuple_of(tid a, const Vars& V, std::vector<bool>* signs = nullptr) {
		vids out;
		for (tid c : g.t(a).ch) {
			if (signs) {
				signs->push_back(g.t(c).k == tk::neg);
				if (signs->back()) c = g.t(c).ch[0];
			}
			const tnode& n = g.t(c);
			if (n.k != tk::var || std::ranges::find(out, n.a) != out.end()) return std::nullopt;
			if constexpr (std::is_same_v<Vars, vidset>) {
				if (!V.contains(n.a)) return std::nullopt;
			} else if (std::ranges::find(V, n.a) == V.end()) return std::nullopt;
			out.push_back(n.a);
		}
		return out;
	}
	bool full_tuple(tid a, const auto& V) {
		return g.t(a).ch.size() == V.size() && tuple_of(a, V).has_value();
	}
	/// Does an argument of the application a hold a function of F?
	bool nested(tid a, const vidset& F) {
		return std::ranges::any_of(g.t(a).ch,
			[&](tid c) { return op.meets(g.fv_t(c), F); });
	}
	/// t with the variables xs put to @p to.
	tid placed(tid t, const vids& xs, const std::vector<tid>& to) {
		substitution s;
		for (size_t i = 0; i < xs.size(); ++i) s.vars[xs[i]] = to[i];
		return op.replaced(t, s);
	}
	/// Reads `f(a) = b` with closed a, b off an equation t = 0.
	std::optional<datum> as_datum(fid atom, const vidset& F) {
		const fnode& n = g.f(atom);
		if (n.k != fk::eq0) return std::nullopt;
		const auto as = op.apps_of(n.a, F);
		if (as.size() != 1) return std::nullopt;
		// "not identically 0" is "not 0" for constants only: a leaf may be 0
		// or not, whether or not it holds a variable
		if (op.holds_leaf(n.a)) return std::nullopt;
		const tnode& a = g.t(as[0]);
		for (tid c : a.ch) if (!g.fv_t(c).empty()) return std::nullopt;
		const auto [t0, t1] = op.halves(n.a, as[0]);
		if (!g.fv_t(t0).empty()) return std::nullopt;
		if (!op.surely_zero(g.neg(g.xr(t0, t1)))) return std::nullopt;
		return datum{ as[0], t0 };
	}
	std::optional<fid> colouring(const vidset& F, fid phi) {
		if (F.size() < 2) return std::nullopt;
		std::vector<std::vector<datum>> cls;
		for (fid c : op.members_view(phi, fk::conj)) {
			std::vector<datum> ds;
			for (fid a : op.members_view(c, fk::disj)) {
				auto d = as_datum(a, F);
				if (!d) return std::nullopt;
				ds.push_back(std::move(*d));
			}
			cls.push_back(std::move(ds));
		}
		// two data of one function clash where their points agree and their
		// values do not; every test must be decided
		std::set<std::pair<datum, datum>> clash;
		for (size_t i = 0; i < cls.size(); ++i)
			for (size_t j = 0; j < i; ++j)
				for (const auto& a : cls[i]) for (const auto& b : cls[j]) {
					const auto &x = g.t(a.first), &y = g.t(b.first);
					if (x.a != y.a) continue;
					auto z = op.is_zero(g.conj({ g.exponent(x.ch, y.ch),
						g.xr(a.second, b.second) }));
					if (!z) return std::nullopt;
					if (!*z) clash.emplace(a, b);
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
				ok = !clash.contains({ cls[i][pick[i]], cls[j][pick[j]] });
			if (ok) ++i;
			else ++pick[i];
		}
		++st.colouring;
		return g.T();
	}

	// --- bounds ---------------------------------------------------------------------------

	using rows = std::map<vid, std::vector<tid>>;
	/// Fresh values for the functions fs at every point, such that they are
	/// the values of Boolean functions; @p side collects the equation that
	/// says so when the values are not substituted.
	rows name_values(const vidset& fs, size_t n, auto at, vids& fresh, tid& side) {
		rows values;
		if (!n) return values;
		// Retain every edge whose zero test is open. The tuples are
		// distinct and each comes from an application with a 32-bit id.
		const ops::agreements pairs(g, n, at);
		const size_t count = pairs.symbolic.empty() ? 0 : n;
		struct edge { uint32_t to; tid same; };
		std::vector<std::vector<edge>> edges(count);
		for (size_t i = 0; i < count; ++i) pairs.before(i, [&](size_t j) {
			const tid e = g.exponent(at(i), at(j));
			if (op.surely_zero(e)) return;
			edges[i].push_back({ static_cast<uint32_t>(j), e });
			edges[j].push_back({ static_cast<uint32_t>(i), e });
		});
		std::vector<size_t> group(count, 0), in;
		for (size_t s = 0; s < count; ++s) {
			if (group[s] || edges[s].empty()) continue;
			in.assign(1, s);
			group[s] = 1;
			for (size_t q = 0; q < in.size(); ++q)
				for (auto [j, _] : edges[in[q]])
					if (!group[j]) group[j] = 1, in.push_back(j);
			for (size_t i : in) group[i] = in.size();
		}
		for (vid f : fs) {
			auto& val = values[f];
			val.reserve(n);
			for (size_t i = 0; i < n; ++i)
				val.push_back(g.var(fresh.emplace_back(g.fresh(g.vars[f].name))));
			if (!count) continue;
			const auto y = val;
			// Both adjacency lists were filled in increasing neighbour order.
			for (size_t i = 0; i < n; ++i)
				for (auto [j, e] : edges[i]) {
					if (group[i] <= o.substitute_max) val[i] = g.disj(val[i], g.conj(e, y[j]));
					else if (j < i) side = g.disj(side, g.conj(e, g.xr(y[i], y[j])));
				}
		}
		return values;
	}

	/// lo <= app and app & nhi = 0, for all values of V.
	struct bound { vids V; tid app, lo, nhi; };
	/// What the conjuncts of a formula say about one function: the bounds at the
	/// bound tuple (when whole.V is nonempty) and at other arguments, its
	/// inequations, and the conjuncts without and with a bound argument.
	struct bounded {
		bound whole;
		tid E; // at the tuple, E = 0
		std::vector<bound> images{};
		std::vector<prefixed> nes{};
		std::vector<fid> plain{}, open{};
		bool other = false; // a conjunct of no such form
	};

	/// Distinct applications of one function at points independent of the block.
	std::vector<tid> name_points(vid f, const std::vector<tid>& as,
		vids& front, tid& side, substitution& s)
	{
		if (as.empty()) return {};
		auto at = [&](size_t i) -> const auto& { return g.t(as[i]).ch; };
		auto values = name_values({ f }, as.size(), at, front, side);
		auto& row = values[f];
		for (size_t i = 0; i < as.size(); ++i) s.apps[as[i]] = row[i];
		return std::move(row);
	}

	/// phi with names for the values of its calls @p as.
	fid with_names(const std::vector<tid>& as, fid phi) {
		std::map<vid, std::vector<tid>> points;
		for (tid a : as) points[g.t(a).a].push_back(a);
		vids front;
		tid side = g.zero();
		substitution s;
		for (const auto& [f, ps] : points) name_points(f, ps, front, side, s);
		const fid r = op.replaced(phi, s);
		++st.naming;
		return g.ex(front, g.conj(r, g.eq0(side)));
	}

	/// Take functions in decreasing arity, checking each for a forced value first.
	std::optional<fid> by_bounds(const vidset& F, fid phi) {
		vids fs, front;
		if (o.naming && F.size() > 1 && g.f(phi).is_atom()) {
			const auto as = op.apps_of(g.f(phi).a, F);
			if (std::ranges::none_of(as, [&](tid a) { return nested(a, F); }))
				return with_names(as, phi);
		}
		for (vid f : F) if (g.mentions(phi, f)) fs.push_back(f);
		std::ranges::stable_sort(fs, std::greater{},
			[&](vid f) { return g.vars[f].arity; });
		const fid before = phi;
		for (vid f : fs) {
			if (!g.mentions(phi, f)) continue;
			bounded is = bounds_of(f, F, phi);
			auto r = o.pinned && !is.whole.V.empty() ? known(f, is) : std::nullopt;
			if (r) r = settled(F, *r);
			else r = together(f, is, F, front, g.f(phi).k == fk::all);
			if (!r) r = alone(f, F, std::move(is), front);
			if (r) phi = *r;
		}
		return phi == before ? std::nullopt
			: std::optional<fid>(g.ex(std::move(front), phi));
	}
	/// The bounds that phi has for f. An equation with one f(t) in it is a lower and
	/// an upper one: E[f(t) := 0] <= f(t) <= E[f(t) := 1]'. Those at the bound tuple
	/// are left as one equation, all that `together` asks of the others.
	bounded bounds_of(vid f, const vidset& F, fid phi, bool split = true) {
		bounded is{ { {}, {}, g.zero(), g.zero() }, g.zero() };
		auto& [whole, E_X, images, nes, plain, open, other] = is;
		auto bounds_in = [&](const vids& V, tid E) {
			const fid m = g.all(V, g.eq0(E));
			std::optional<tid> a;
			bool another = false;
			for (tid p : op.apps_of(E, F)) {
				if (!op.meets(g.fv_t(p), V)) continue;
				if (g.t(p).a != f) { another = true; continue; }
				if (a) { open.push_back(m); other = true; return; }
				a = p;
			}
			if (!a) { plain.push_back(m); return; }
			if (nested(*a, F)) { open.push_back(m); other = true; return; }
			if (const auto Y = tuple_of(*a, V); Y && (o.pinned || o.tuple || o.inequations)) {
				const vidset y(Y->begin(), Y->end());
				const vidset in = y.size() == V.size() ? vidset{} : op.argument_vars(m, F);
				const auto e = std::ranges::all_of(V, [&](vid v) {
					return y.contains(v) || !in.contains(v); })
					? without(E, V, y) : std::nullopt;
				if (e && !op.hidden_in_leaf(*e, *Y)) {
					if (whole.V.empty()) whole.V = *Y, whole.app = *a;
					E_X = g.disj(E_X, *Y == whole.V ? *e : placed(*e, *Y, g.t(whole.app).ch));
					return;
				}
			}
			open.push_back(m);
			if (another || op.hidden_in_leaf(E, V)) { other = true; return; }
			const auto [lo, nhi] = op.halves(E, *a);
			images.push_back({ V, *a, lo, nhi });
		};
		prefix_reader reader(g, op, F);
		for (fid m : op.members_view(phi, fk::conj)) {
			const fnode& n = g.f(m);
			if (!g.mentions(m, f) || n.is_atom()) { plain.push_back(m); continue; }
			if (n.k == fk::all && g.f(n.ch[0]).k == fk::eq0
				&& std::ranges::none_of(n.vars, [&](vid v) { return g.is_fn(v); })) {
				for (tid e : parts_of(g.f(n.ch[0]).a)) bounds_in(n.vars, e);
				continue;
			}
			const vidset in = op.bound_in(m);
			if (std::ranges::all_of(op.apps_of(m, { f }),
				[&](tid a) { return !op.meets(g.fv_t(a), in); })) {
				plain.push_back(m);
				continue;
			}
			open.push_back(m);
			auto p = o.inequations ? reader.read(m) : std::nullopt;
			if (!p || p->eq) other = true;
			else nes.push_back(std::move(*p));
		}
		if (split && !whole.V.empty())
			std::tie(whole.lo, whole.nhi) = op.halves(E_X, whole.app);
		return is;
	}
	/// `ex G phi` as `ex front r`, for f with the bounds @p is and the functions that
	/// equations at its tuple X lead to, two at least, all of them only at X or at
	/// closed arguments: all X ex Y E(X, Y) = 0, and E = 0 at each point, where the
	/// values have names.
	std::optional<fid> together(vid f, const bounded& is, const vidset& F,
		vids& front, bool single)
	{
		if (!o.tuple || F.size() < 2 || is.whole.V.empty() || !is.open.empty()) return std::nullopt;
		const vids& X = is.whole.V;
		auto joined = [&](tid t) {
			return std::ranges::any_of(op.apps_of(t, F), [&](tid a) {
				return op.meets(g.fv_t(a), X); }); };
		if (!single && (!joined(is.whole.lo) || !joined(is.whole.nhi))) return std::nullopt;
		const vidset in(X.begin(), X.end());
		tid E = is.E;
		fid rest = g.conj(is.plain);
		std::map<vid, tid> at{ { f, is.whole.app } };
		// Only the conjuncts still outside E need to be read for a new partner.
		for (bool more = true; more; ) {
			more = false;
			for (tid a : op.apps_of(E, F)) {
				const vid h = g.t(a).a;
				if (at.contains(h)) continue;
				if (!full_tuple(a, in)) continue;
				at.emplace(h, a);
				if (!g.mentions(rest, h)) continue;
				bounded b = bounds_of(h, F, rest, false);
				if (!b.open.empty()) return std::nullopt;
				if (b.whole.V.empty()) continue;
				rest = g.conj(std::move(b.plain));
				E = g.disj(E, placed(b.E, b.whole.V, g.t(a).ch));
				more = true;
			}
		}
		if (at.size() < 2) return std::nullopt;
		vidset G;
		for (const auto& [h, a] : at) G.insert(h);
		std::vector<tid> as = op.apps_of(rest, G);
		std::unordered_set<tid> seen(as.begin(), as.end());
		for (tid a : op.apps_of(E, G)) {
			if (a == at[g.t(a).a]) continue;
			if (op.meets(g.fv_t(a), in)) return std::nullopt;
			if (seen.insert(a).second) as.push_back(a);
		}
		std::map<std::vector<tid>, size_t> index;
		std::vector<const std::vector<tid>*> points;
		std::vector<size_t> where;
		std::unordered_map<vid, size_t> position;
		for (size_t i = 0; i < X.size(); ++i) position.emplace(X[i], i);
		for (tid a : as) {
			if (nested(a, F)) return std::nullopt;
			std::vector<tid> q(X.size());
			const auto& to = g.t(at[g.t(a).a]).ch;
			for (size_t l = 0; l < q.size(); ++l)
				q[position.at(g.t(to[l]).a)] = g.t(a).ch[l];
			const auto [it, fresh] = index.try_emplace(std::move(q), points.size());
			where.push_back(it->second);
			if (fresh) points.push_back(&it->first);
		}
		tid side = g.zero();
		auto values = name_values(G, points.size(),
			[&](size_t i) -> const auto& { return *points[i]; }, front, side);
		substitution s;
		for (size_t k = 0; k < as.size(); ++k) s.apps[as[k]] = values[g.t(as[k]).a][where[k]];
		E = op.replaced(E, s);
		vids ys;
		substitution top;
		for (const auto& [h, a] : at)
			top.apps[a] = g.var(ys.emplace_back(g.fresh(g.vars[h].name)));
		for (size_t q = 0; q < points.size(); ++q) {
			substitution here;
			for (size_t l = 0; l < X.size(); ++l) here.vars[X[l]] = (*points[q])[l];
			for (const auto& [h, a] : at) here.apps[a] = values[h][q];
			side = g.disj(side, op.replaced(E, here));
		}
		const fid r = op.replaced(rest, s);
		++st.tuple;
		return g.conj({ r, g.eq0(side), g.all(X, g.ex(ys, g.eq0(op.replaced(E, top)))) });
	}
	/// At a full tuple the lower bound is itself a witness. One
	/// inequation can improve that choice independently at each tuple.
	std::optional<fid> from_bounds(vid f, fid phi, definition& out) {
		auto b = bounds_of(f, { f }, phi);
		if (b.whole.V.empty() || !b.images.empty() || b.other || b.nes.size() > 1
			|| g.mentions_t(b.whole.lo, f) || g.mentions_t(b.whole.nhi, f)) return {};
		for (fid p : b.plain) if (g.mentions(p, f)) return {};
		out.args = b.whole.V;
		out.term = b.whole.lo;
		vids front;
		const auto r = alone(f, { f }, std::move(b), front, &out.term);
		if (!r || !front.empty()) return {};
		return horn(*r, {});
	}
	/// The terms that t joins.
	std::vector<tid> parts_of(tid t) {
		if (g.t(t).k != tk::disj) return { t };
		std::vector<tid> r;
		g.visit(t, [&](tid c) {
			if (g.t(c).k == tk::disj) return true;
			r.push_back(c);
			return false;
		});
		std::ranges::reverse(r);
		return r;
	}
	/// Write `ex f` of the conjuncts in @p is as `ex front r`. Where the
	/// arguments agree, each lower bound must lie below or equal to each
	/// upper bound. At a tuple free of bound variables the named value is
	/// both a lower and an upper bound.
	std::optional<fid> alone(vid f, const vidset& F, bounded is, vids& front,
		tid* witness = nullptr)
	{
		auto& [whole, E, images, nes, plain, open, other] = is;
		const vids& X = whole.V;
		auto eq_all = [&](const vids& V, tid t) { return g.all(V, g.eq0(t)); };
		// Collect the parts where either lower bound exceeds the other upper bound.
		auto apart = [&](const bound& a, const bound& b) {
			return g.disj({ g.conj(a.lo, b.nhi), g.conj(b.lo, a.nhi) }); };
		auto whole_at = [&](tid a) { return bound{ {}, a,
			placed(whole.lo, X, g.t(a).ch), placed(whole.nhi, X, g.t(a).ch) }; };
		const bool tuple = !X.empty();

		if (other || (!images.empty() && !o.pairs)
			|| (nes.empty() && !(tuple ? o.tuple || o.pairs : o.naming))) return std::nullopt;

		// the values at closed arguments, wherever they are asked for
		const fid rest = g.conj(std::move(plain));
		std::vector<tid> as = op.apps_of(rest, { f });
		auto collect = [&](const bound& b) {
			for (tid t : { b.lo, b.nhi }) for (tid a : op.apps_of(t, { f }))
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
				const auto some = met(f, n, whole, witness);
				if (!some) return some;
				out.push_back(*some);
			}
			++st.inequations;
		}
		tid side = g.zero();
		substitution s;
		const auto values = name_points(f, as, front, side, s);
		if (!s.empty()) {
			auto replace = [&](bound& b) {
				b.lo = op.replaced(b.lo, s);
				b.nhi = op.replaced(b.nhi, s);
			};
			replace(whole);
			std::ranges::for_each(images, replace);
		}
		if (tuple) out.push_back(eq_all(X, g.conj(whole.lo, whole.nhi)));
		for (size_t p = 0; p < as.size(); ++p) {
			const tid y = values[p];
			const bound at_p{ {}, as[p], y, g.neg(y) };
			if (tuple) side = g.disj(side, apart(whole_at(at_p.app), at_p));
			for (const bound& b : images) out.push_back(eq_all(b.V,
				g.conj({ g.exponent(g.t(b.app).ch, g.t(as[p]).ch), apart(b, at_p) })));
		}
		for (size_t i = 0; i < images.size(); ++i) {
			const bound& a = images[i];
			if (tuple) out.push_back(eq_all(a.V, apart(whole_at(a.app), a)));
			for (size_t j = 0; j <= i; ++j) {
				// the second over its own copy of its variables; one with itself, once
				const bound& b = images[j];
				vids both = a.V;
				substitution copy;
				for (vid v : b.V) {
					both.push_back(g.fresh(g.vars[v].name));
					copy.vars[v] = g.var(both.back());
				}
				auto own = [&](tid t) { return op.replaced(t, copy); };
				const auto at = each(g.t(b.app).ch, own);
				tid clash = g.conj(a.lo, own(b.nhi));
				if (i != j) clash = g.disj(clash, g.conj(own(b.lo), a.nhi));
				out.push_back(eq_all(both, g.conj(g.exponent(g.t(a.app).ch, at), clash)));
			}
		}
		out.push_back(g.eq0(side));
		out.push_back(op.replaced(rest, s));
		if (!images.empty()) ++st.pairs;
		else if (tuple) ++st.tuple;
		else if (!as.empty()) ++st.naming;
		return g.conj(std::move(out));
	}
	/// The inequation n at the bound tuple of its own, met by the better one of the
	/// values that the bounds @p b leave to f.
	std::optional<fid> met(vid f, const prefixed& n, const bound& b, tid* witness) {
		vids Z;
		for (const auto& q : n.blocks) Z.insert(Z.end(), q.vars.begin(), q.vars.end());
		const auto as = op.apps_of(n.term, { f });
		if (as.size() != 1 || op.hidden_in_leaf(n.term, Z)) return std::nullopt;
		if (!full_tuple(as[0], Z)) return std::nullopt;
		const auto& at = g.t(as[0]).ch;
		const auto [n0, n1] = op.halves(n.term, as[0]);
		const tid lo = placed(b.lo, b.V, at), nhi = placed(b.nhi, b.V, at);
		fid some = g.ne0(attainable(lo, nhi, n0, n1, witness));
		if (witness) {
			const auto vars = each(at, [&](tid x) { return g.t(x).a; });
			*witness = placed(*witness, vars, g.t(b.app).ch);
		}
		for (size_t i = n.blocks.size(); i-- > 0; ) some = n.blocks[i].all
			? g.all(n.blocks[i].vars, some) : g.ex(n.blocks[i].vars, some);
		return some;
	}
	/// The other conjuncts with f written out, where the bounds leave no choice, or with
	/// @p prefer where the others stay true at the least one or at the greatest. The
	/// bounds are those at X, and X^s times those of an equation at one closed argument s.
	std::optional<fid> known(vid f, const bounded& is, bool prefer = false) {
		const auto& [at_tuple, E, images, nes, plain, open, other] = is;
		tid lo = at_tuple.lo, nhi = at_tuple.nhi;
		if (open.empty() && plain.empty()) return std::nullopt; // nowhere to write it
		if (g.mentions_t(lo, f) || g.mentions_t(nhi, f)) return std::nullopt;
		auto settled_everywhere = [&] {
			return op.surely_zero(g.neg(g.disj(lo, nhi))); };
		std::vector<fid> rest = open;
		bool one = settled_everywhere();
		if (one) rest.insert(rest.end(), plain.begin(), plain.end());
		else {
			for (fid m : plain) {
				const fnode& n = g.f(m);
				const auto as = n.k == fk::eq0 ? op.apps_of(n.a, { f }) : std::vector<tid>{};
				if (as.size() != 1 || nested(as[0], { f })) { rest.push_back(m); continue; }
				const auto [lower, upper_neg] = op.halves(n.a, as[0]);
				const tid here = g.exponent(g.t(at_tuple.app).ch, g.t(as[0]).ch);
				lo = g.disj(lo, g.conj(here, lower));
				nhi = g.disj(nhi, g.conj(here, upper_neg));
			}
			one = settled_everywhere();
		}
		tid value = g.neg(nhi);
		if (!one && !prefer) return std::nullopt;
		if (!one) {
			const fid others = g.conj(rest);
			const auto can = directions({ f }, others).at(f);
			if (!can.low && !can.high) return std::nullopt;
			if (!can.high) value = lo;
			// with two values of the next function in each bound the places double
			const size_t places = op.apps_of(others, { f }).size();
			if (places > 1 && (places - 1) * size(value, o.settle_size)
				> o.settle_size) return std::nullopt;
		}
		write_value(f, at_tuple.V, value, rest);
		rest.push_back(g.all(at_tuple.V, g.eq0(g.conj(lo, nhi))));
		++st.pinned;
		return g.conj(std::move(rest));
	}
	/// The walk that writes f as its value at X.
	auto writing(vid f, const vids& X, tid value) {
		return once<tid>([this, f, &X, value](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			if (!g.mentions_t(t, f)) return t;
			return n.k == tk::app && n.a == f ? placed(value, X, each(n.ch, self))
				: g.over(t, self);
		});
	}
	void write_value(vid f, const vids& X, tid value, std::vector<fid>& rest) {
		auto written = writing(f, X, value);
		rest = each(rest, [&](fid m) { return g.over_terms(m, written); });
	}

	/// phi without the functions that can be the bound which the rest prefers.
	std::optional<fid> preferred(const vidset& F, fid phi) {
		const fid before = phi;
		for (vid f : F) if (g.mentions(phi, f)) {
			const bounded is = bounds_of(f, F, phi);
			if (is.whole.V.empty()) continue;
			if (const auto r = known(f, is, true)) phi = settled(F, *r);
		}
		return phi == before ? std::nullopt : std::optional<fid>(phi);
	}

	/// A single conjunct may determine f even where the combined bounds mention f.
	std::optional<fid> one_definition(const vidset& F, fid phi) {
		if (g.f(phi).k != fk::conj) return std::nullopt;
		const auto& ms = g.f(phi).ch;
		for (fid m : ms) {
			const fnode& n = g.f(m);
			if (n.k != fk::all || g.f(n.ch[0]).k != fk::eq0) continue;
			for (vid f : F) {
				if (g.vars[f].arity > n.vars.size() || !g.mentions(m, f)) continue;
				bounded b = bounds_of(f, { f }, m);
				if (b.whole.V.empty()) continue;
				for (fid c : ms) if (c != m) b.open.push_back(c);
				if (auto r = known(f, b)) return r;
			}
		}
		return std::nullopt;
	}

	/// E as an XOR: its calls of f and its other terms. Read it in descending node
	/// order so repeated subexpressions cancel before their children.
	struct ring_sum { std::vector<tid> calls, rest; };
	ring_sum sum_of(tid E, vid f) {
		ring_sum out;
		std::set<tid> todo{ E };
		while (!todo.empty()) {
			const tid t = *todo.rbegin();
			todo.erase(t);
			const tnode& a = g.t(t);
			if (a.k == tk::xr || a.k == tk::neg) {
				if (a.k == tk::neg) out.rest.push_back(g.one());
				for (tid c : a.ch) if (!todo.erase(c)) todo.insert(c);
			} else (a.k == tk::app && a.a == f ? out.calls : out.rest).push_back(t);
		}
		return out;
	}

	/// The conjuncts of phi, an equation that joins terms as one for each of them.
	std::vector<fid> equations(fid phi) {
		std::vector<fid> out;
		for (fid m : op.members_view(phi, fk::conj)) {
			const fnode& n = g.f(m);
			const fnode& e = n.k == fk::all ? g.f(n.ch[0]) : n;
			if (e.k != fk::eq0) out.push_back(m);
			else for (tid t : parts_of(e.a)) out.push_back(g.all(n.vars, g.eq0(t)));
		}
		return out;
	}
	/// The places of f that hold the same bit in all calls. An earlier rule fixes the
	/// variables there, and the other rules read the places that are left.
	std::vector<bool> fixed_places(vid f, fid phi) {
		const auto as = op.apps_of(phi, { f });
		std::vector<bool> out(g.vars[f].arity);
		for (size_t l = 0; l < out.size() && !as.empty(); ++l) {
			const tid c = g.t(as[0]).ch[l];
			out[l] = (c == g.zero() || c == g.one())
				&& std::ranges::all_of(as, [&](tid a) { return g.t(a).ch[l] == c; });
		}
		return out;
	}
	/// `all X`: the sum of f at X + s, over the offsets s in `at`, is `is`.
	struct moved_sum { vids X; std::vector<std::vector<tid>> at; tid is; };
	/// Reads m as such a sum. Each place that is not fixed holds one variable of X, the
	/// same one in every call, and beside it nothing that is bound.
	std::optional<moved_sum> moved(vid f, fid m, const std::vector<bool>& fixed) {
		const fnode& n = g.f(m);
		size_t places = n.vars.size();
		for (bool at_rest : fixed) places += at_rest;
		if (n.k != fk::all || g.f(n.ch[0]).k != fk::eq0 || places != fixed.size()) return {};
		const auto [calls, rest] = sum_of(g.f(n.ch[0]).a, f);
		if (calls.empty()) return {};
		moved_sum out{ {}, {}, g.zero() };
		for (tid a : calls) {
			auto& at = out.at.emplace_back();
			for (tid c : g.t(a).ch) {
				const size_t l = at.size();
				if (fixed[l]) {
					if (l == out.X.size()) out.X.push_back(g.fresh("x"));
					at.push_back(g.zero());
					continue;
				}
				std::optional<vid> x;
				for (vid v : n.vars) if (g.mentions_t(c, v)) {
					if (x) return {};
					x = v;
				}
				if (!x || g.mentions_t(c, f) || op.hidden_in_leaf(c, n.vars)) return {};
				if (l < out.X.size() ? out.X[l] != *x
					: std::ranges::find(out.X, *x) != out.X.end()) return {};
				if (l == out.X.size()) out.X.push_back(*x);
				const auto [low, high] = op.halves(c, g.var(*x));
				if (!op.surely_zero(g.neg(g.xr(low, high)))) return {};
				at.push_back(low);
			}
		}
		for (tid t : rest) {
			if (g.mentions_t(t, f) || op.hidden_in_leaf(t, n.vars)) return {};
			out.is = g.xr(out.is, t);
		}
		return out;
	}
	std::vector<tid> variables(const vids& X) {
		return each(X, [&](vid v) { return g.var(v); }); }

	/// An odd number of calls at X, moved by any offsets, defines f: the moves commute
	/// and each undoes itself, so the same sum of the right side is f.
	std::optional<definition> odd_sum(vid f, fid phi) {
		const auto ms = equations(phi);
		const auto fixed = fixed_places(f, phi);
		for (fid m : ms) {
			const auto s = moved(f, m, fixed);
			if (!s || s->at.size() % 2 == 0) continue;
			definition out{ s->X, g.zero(), g.T() };
			for (const auto& at : s->at) {
				auto to = variables(s->X);
				for (size_t l = 0; l < to.size(); ++l) to[l] = g.xr(to[l], at[l]);
				out.term = g.xr(out.term, placed(s->is, s->X, to));
			}
			std::vector<fid> rest;
			for (fid c : ms) if (c != m) rest.push_back(c);
			write_value(f, out.args, out.term, rest);
			out.rest = g.conj(std::move(rest));
			return out;
		}
		return {};
	}

	/// The places that a call complements. The sum of two complements both.
	using flips = std::vector<bool>;
	static flips sum(flips a, const flips& b) {
		for (size_t l = 0; l < a.size(); ++l) a[l] = a[l] != b[l];
		return a;
	}
	static void toggle(std::set<flips>& S, const flips& s) {
		if (!S.erase(s)) S.insert(s);
	}
	/// Some c other than 0 with S + c = S.
	static std::optional<flips> period(const std::set<flips>& S) {
		for (const flips& s : S) {
			const flips c = sum(s, *S.begin());
			if (s != *S.begin() && std::ranges::all_of(S, [&](const flips& t) {
				return S.contains(sum(t, c)); })) return c;
		}
		return {};
	}
	/// phi as sums of f at X moved by complements, beside f at points only.
	struct flipped_sums {
		struct equation { std::set<flips> at; tid is; };
		vids X{};
		std::vector<equation> sums{};
		std::vector<fid> rest{};
		bool points = false;
	};
	std::optional<flipped_sums> flipped(vid f, fid phi) {
		flipped_sums out;
		const auto fixed = fixed_places(f, phi);
		for (fid m : equations(phi)) {
			if (const auto s = moved(f, m, fixed)) {
				if (out.X.empty()) out.X = s->X;
				auto& e = out.sums.emplace_back(flipped_sums::equation{ {},
					placed(s->is, s->X, variables(out.X)) });
				for (const auto& at : s->at) {
					flips to;
					for (tid c : at) {
						if (c != g.zero() && c != g.one()) return {};
						to.push_back(c == g.one());
					}
					toggle(e.at, to);
				}
				continue;
			}
			const vidset in = op.bound_in(m);
			for (tid a : op.apps_of(m, { f })) {
				if (nested(a, { f }) || op.meets(g.fv_t(a), in)) return {};
				out.points = true;
			}
			out.rest.push_back(m);
		}
		return out;
	}
	/// Let S + c = S for the calls S of one sum u, q be a place of c, and
	/// r(x) = x + x_q c, which is 0 at q. Every f is h(r(x)) ^ (x_q & k(r(x))). The sum
	/// asks u(x) = u(x + c), and what is left of it is the sum of k over the calls that
	/// do not complement q. Every other sum gives an equation for k and a sum of h.
	/// In the result f stands for h, and is asked only with 0 at q.
	std::optional<definition> even_sums(vid f, fid phi) {
		auto read = flipped(f, phi);
		if (!read || read->sums.empty()) return {};
		auto& [X, sums, rest, points] = *read;
		definition out{ X, g.zero(), g.T() };
		const auto x = variables(X);
		auto by = [&](const flips& c) {
			auto to = x;
			for (size_t l = 0; l < c.size(); ++l) if (c[l]) to[l] = g.neg(to[l]);
			return to;
		};
		auto ask = [&](tid t) {
			if (!op.surely_zero(t)) rest.push_back(g.all(X, g.eq0(t))); };
		// f(x) is out.term, and where the mask is 1 also what is left of f, at `at`
		auto at = x;
		tid mask = g.one();
		while (true) {
			std::erase_if(sums, [&](const auto& e) {
				if (e.at.empty()) ask(e.is);
				return e.at.empty(); });
			if (sums.empty()) break;
			// Half of the calls again an even number: k is not known yet, and h can be
			// 0 only if nothing else is asked of it.
			const bool alone = sums.size() == 1 && !points;
			std::optional<flips> c;
			const auto one = std::ranges::find_if(sums, [&](const auto& e) {
				if (alone || e.at.size() % 4 == 2) c = period(e.at);
				return c.has_value(); });
			if (!c) return {};
			const auto e = *one;
			sums.erase(one);
			size_t q = 0;
			while (!(*c)[q]) ++q;
			auto low = [&](tid t) { return op.subst_var(t, X[q], g.zero()); };
			auto folded = [&](std::vector<tid> to) {
				const tid y = to[q];
				for (size_t l = 0; l < to.size(); ++l) if ((*c)[l]) to[l] = g.xr(to[l], y);
				return to;
			};
			const tid high = g.conj(mask, at[q]);
			at = folded(at);
			const auto beside = by(*c);
			ask(g.xr(e.is, placed(e.is, X, beside)));
			std::set<flips> half;
			for (const flips& s : e.at) if (!s[q]) half.insert(s);
			if (e.at.size() % 4 == 0) {
				mask = high;
				sums.push_back({ std::move(half), low(e.is) });
				continue;
			}
			tid k = g.zero();
			for (const flips& s : half) k = g.xr(k, placed(low(e.is), X, by(s)));
			out.term = g.xr(out.term, g.conj(high, placed(k, X, at)));
			k = placed(k, X, folded(x));
			for (auto& v : sums) {
				tid here = v.is, there = placed(v.is, X, beside);
				std::set<flips> left;
				for (const flips& s : v.at) {
					const tid part = placed(k, X, by(s));
					there = g.xr(there, part);
					if (s[q]) here = g.xr(here, part);
					toggle(left, s[q] ? sum(s, *c) : s);
				}
				ask(g.xr(v.is, there));
				v = { std::move(left), low(here) };
			}
		}
		if (points) {
			out.term = g.xr(out.term, g.app(f, at));
			write_value(f, X, out.term, rest);
		}
		out.rest = g.conj(std::move(rest));
		return out;
	}

	/// How a clause leads from a tuple s to t: t_i is s_j, turned if the second is set,
	/// for (j, turned) = to[i], or also 1 where `up`, or 0 where `down`.
	struct carry { cyclic_sum::move to; std::vector<bool> up, down; };
	/// Reads it off the arguments, terms of the variables V. Two places may share a
	/// variable only if they belong together, so that the places are independent.
	std::optional<carry> carry_of(const std::vector<tid>& s, const std::vector<tid>& t,
		const vids& V, const std::vector<bool>& fixed)
	{
		std::map<vid, size_t> from;
		for (size_t j = 0; j < s.size(); ++j)
			for (vid v : g.fv_t(s[j])) if (!from.emplace(v, j).second) return {};
		vidset seen;
		std::vector<bool> taken(s.size());
		carry out;
		for (size_t i = 0; i < t.size(); ++i) {
			std::optional<size_t> with;
			for (vid v : g.fv_t(t[i])) {
				if (!seen.insert(v).second) return {};
				const auto it = from.find(v);
				if (it == from.end()) continue;
				if (with && *with != it->second) return {};
				with = it->second;
			}
			const size_t j = with.value_or(i);
			if (taken[j]) return {};
			taken[j] = true;
			bool read = true;
			for (tid a : { s[j], t[i] }) g.visit(a, [&](tid c) {
				const tnode& n = g.t(c);
				read = read && n.k != tk::cst && n.k != tk::leaf && n.k != tk::app
					&& (n.k != tk::var || std::ranges::find(V, n.a) != V.end());
				return read;
			});
			auto meet = [&](bool a, bool b) {
				const auto z = op.is_zero(g.conj({ g.lit(s[j], a), g.lit(t[i], b) }));
				read = read && z;
				return z && !*z;
			};
			const bool same = fixed[i] || (meet(false, false) && meet(true, true));
			const bool turned = !same && meet(false, true) && meet(true, false);
			if (!same && !turned) return {};
			out.to.emplace_back(j, turned);
			out.up.push_back(!fixed[i] && meet(turned, true));
			out.down.push_back(!fixed[i] && meet(!turned, false));
			if (!read) return {}; // undecided
		}
		return out;
	}
	/// The part of the algebra where @p by leads from a to b. The equations are read as
	/// classes of equal literals, so that a contradiction among them shows at once.
	tid reached(const std::vector<tid>& a, const std::vector<tid>& b, const carry& by) {
		std::map<tid, std::pair<tid, bool>> same; // a term, by one made before it
		auto root = [&](tid t) {
			for (bool turned = false; ; ) {
				if (g.t(t).k == tk::one || g.t(t).k == tk::neg) {
					t = g.neg(t);
					turned = !turned;
				}
				const auto it = same.find(t);
				if (it == same.end()) return std::pair(t, turned);
				t = it->second.first;
				turned = turned != it->second.second;
			}
		};
		tid r = g.one();
		for (size_t i = 0; i < b.size(); ++i) {
			const auto [j, turned] = by.to[i];
			const tid x = g.lit(a[j], !turned);
			if (by.up[i] && by.down[i]) continue;
			if (by.up[i]) r = g.conj(r, g.disj(g.neg(x), b[i]));
			else if (by.down[i]) r = g.conj(r, g.disj(x, g.neg(b[i])));
			else {
				auto s = root(x), t = root(b[i]);
				if (s.first > t.first) std::swap(s, t);
				const bool differ = s.second != t.second;
				if (s.first != t.first) same[t.first] = { s.first, differ };
				else if (differ) return g.zero();
			}
		}
		for (const auto& [t, _] : same) {
			const auto [s, turned] = root(t);
			r = g.conj(r, g.xr(t, g.lit(s, turned)));
		}
		return r;
	}
	/// phi as clauses f(s) <= f(t) for all values of their variables, bounds of f at
	/// points, and a rest where f at a point goes by a name.
	struct clauses {
		std::vector<cyclic_sum::move> moves;
		carry by; // the places that grow or fall under one of the moves
		std::vector<bound> points{};
		vids names{};
		std::vector<fid> rest{};
	};
	std::optional<clauses> clauses_of(vid f, fid phi) {
		const size_t n = g.vars[f].arity;
		const auto still = cyclic_sum::power(cyclic_sum::move(n), 0);
		clauses out{ { still }, { still, std::vector<bool>(n), std::vector<bool>(n) } };
		std::vector<tid> named;
		const auto fixed = fixed_places(f, phi);
		for (fid m : equations(phi)) {
			const auto as = op.apps_of(m, { f });
			if (std::ranges::any_of(as, [&](tid a) { return nested(a, { f }); })) return {};
			const fnode& c = g.f(m);
			if (c.k == fk::eq0 && as.size() == 1) {
				const auto [lo, nhi] = op.halves(c.a, as[0]);
				out.points.push_back({ {}, as[0], lo, nhi });
				continue;
			}
			const vidset in = op.bound_in(m);
			if (std::ranges::none_of(as, [&](tid a) { return op.meets(g.fv_t(a), in); })) {
				// a small table does not need the names
				if (!as.empty() && tables_fit({ f }, o.max_apps)) return {};
				named.insert(named.end(), as.begin(), as.end());
				out.rest.push_back(m);
				continue;
			}
			if (c.k != fk::all || g.f(c.ch[0]).k != fk::eq0 || as.size() != 2) return {};
			const auto [low, high] = op.halves(g.f(c.ch[0]).a, as[0]);
			const auto [none, second] = op.halves(low, as[1]);
			const auto [first, both] = op.halves(high, as[1]);
			if (none != g.zero() || both != g.zero()) return {};
			// the first value alone is forbidden, or the second one, or each
			for (const auto& [alone, s, t] : { std::tuple(first, as[0], as[1]),
				std::tuple(second, as[1], as[0]) })
			{
				if (alone == g.zero()) continue;
				if (alone != g.one()) return {};
				const auto to = carry_of(g.t(s).ch, g.t(t).ch, c.vars, fixed);
				if (!to) return {};
				out.moves.push_back(to->to);
				for (size_t i = 0; i < n; ++i) {
					out.by.up[i] = out.by.up[i] || to->up[i];
					out.by.down[i] = out.by.down[i] || to->down[i];
				}
			}
		}
		substitution s;
		for (tid a : named) if (!s.apps.contains(a)) {
			const tid y = g.var(out.names.emplace_back(g.fresh(g.vars[f].name)));
			s.apps[a] = y;
			out.points.push_back({ {}, a, y, g.neg(y) });
		}
		for (fid& m : out.rest) m = op.replaced(m, s);
		return out;
	}
	/// What grows or falls at one place does so wherever @p step takes it.
	static void spread(carry& by, const cyclic_sum::move& step) {
		for (bool more = true; more; ) {
			more = false;
			for (size_t i = 0; i < step.size(); ++i) {
				const auto [j, turned] = step[i];
				const bool up = by.up[i] || (turned ? by.down[j] : by.up[j]);
				const bool down = by.down[i] || (turned ? by.up[j] : by.down[j]);
				more = more || up != by.up[i] || down != by.down[i];
				by.up[i] = up;
				by.down[i] = down;
			}
		}
	}
	/// If the places move by the powers of one signed permutation, a leads to b by
	/// all clauses together iff b is reached from a turned by one power, where a
	/// place may grow or fall if one on its cycle does in some clause. So f exists
	/// iff no value at a point is above one that the point leads to, and the least
	/// f(z) is the join of the values at the points that lead to z, the @p witness.
	std::optional<definition> carried(vid f, fid phi, bool witness) {
		auto read = clauses_of(f, phi);
		cyclic_sum all;
		if (!read || !all.generated_by_one(read->moves) || all.order > o.closure_nodes) return {};
		auto& [moves, by, points, names, rest] = *read;
		spread(by, all.step);
		definition out{ {}, g.zero(), g.T() };
		for (size_t i = 0; i < all.step.size(); ++i) out.args.push_back(g.fresh("x"));
		const auto z = variables(out.args);
		for (size_t k = 0; k < all.order; ++k, by.to = cyclic_sum::compose(by.to, all.step))
			for (const bound& a : points) if (a.lo != g.zero()) {
				const auto& at = g.t(a.app).ch;
				if (witness) out.term = g.disj(out.term, g.conj(a.lo, reached(at, z, by)));
				for (const bound& b : points) if (b.nhi != g.zero() && (&a != &b || !k)) {
					const tid less = g.conj(a.lo, b.nhi);
					const tid t = &a == &b ? less
						: g.conj(less, reached(at, g.t(b.app).ch, by));
					if (!op.surely_zero(t)) rest.push_back(g.eq0(t));
				}
			}
		out.rest = g.ex(names, g.conj(std::move(rest)));
		return out;
	}
	std::optional<definition> orbits(vid f, fid phi) { return carried(f, phi, false); }
	/// f as a term by these rules, where a sum leaves values at points by the next one.
	std::optional<definition> written(vid f, fid phi) {
		auto d = odd_sum(f, phi);
		if (!d) d = even_sums(f, phi);
		if (!d) return carried(f, phi, true);
		if (!g.mentions_t(d->term, f)) return d;
		const auto left = written(f, d->rest);
		if (!left) return {};
		d->term = writing(f, left->args, left->term)(d->term);
		d->rest = left->rest;
		return d;
	}
	/// A rule that writes a function out, as a row of the table. The values that are
	/// left of it at points get names.
	template <auto Rule, size_t elimination_stats::* Count>
	after writes(quantified& b) {
		for (vid f : b.F) if (const auto d = (this->*Rule)(f, b.phi)) {
			// The text of a small projection is that of its diagrams.
			if (!decision && !b.opens && o.closure && tables_fit(b.F, o.max_apps)
				&& on_diagrams(b.F, b.phi)) break;
			const auto as = op.apps_of(d->rest, { f });
			b.phi = as.empty() ? d->rest : with_names(as, d->rest);
			++(st.*Count);
			++st.closure;
			return after::again;
		}
		return after::next;
	}

	/// One XOR of calls at signed tuples.
	std::optional<fid> turn_equation(const vidset& F, fid phi, fid equation) {
		const vid f = *F.begin();
		const fnode& n = g.f(equation);
		if (n.k != fk::all || n.vars.size() != g.vars[f].arity
			|| g.f(n.ch[0]).k != fk::eq0) return {};
		const tid E = g.f(n.ch[0]).a;
		if (g.t(E).k != tk::xr && g.t(E).k != tk::neg) return {};
		if (std::ranges::any_of(n.vars, [&](vid v) {
			return g.is_fn(v) || g.is_op(v) || g.vars[v].sort != g.vars[f].sort; })) return {};
		const vidset bound(n.vars.begin(), n.vars.end());
		const auto [heads, rhs] = sum_of(E, f);
		bool invalid = false;
		for (tid t : rhs) g.visit(t, [&](tid j) {
			const tnode& q = g.t(j);
			invalid = q.k == tk::leaf || q.k == tk::app || (q.k == tk::var
				&& (g.is_fn(q.a) || g.is_op(q.a) || g.vars[q.a].sort != g.vars[f].sort));
			return !invalid;
		}, invalid);
		if (invalid) return {};
		std::vector<cyclic_sum::move> calls;
		vids X;
		std::vector<bool> base;
		std::map<vid, size_t> position;
		for (tid t : heads) {
			if (g.t(t).ch.size() != bound.size()) return {};
			std::vector<bool> signs;
			const auto at = tuple_of(t, bound, &signs);
			if (!at) return {};
			if (calls.empty()) {
				X = *at;
				base = signs;
				for (size_t i = 0; i < X.size(); ++i) position[X[i]] = i;
			}
			auto& move = calls.emplace_back();
			for (size_t i = 0; i < X.size(); ++i)
				move.emplace_back(position.at((*at)[i]), signs[i] != base[i]);
		}
		if (calls.size() < 2) return {};
		for (tid a : op.apps_of(phi, F)) if (nested(a, F)) return {};
		cyclic_sum c;
		if (!c.generated_by_one(calls)) return {};
		// A printable projection belongs to ordinary closure first.
		if (!decision && on_diagrams(F, phi)) return {};
		tid u = g.zero();
		for (tid t : rhs) u = g.xr(u, t);
		closure_solver solver(g, op, F, o.closure_nodes);
		if (phi == equation) return solver.turned(c, X, u);

		// In the first call's coordinates the unknown is f with
		// the base complements on its inputs. Undo them when writing f.
		tid value;
		if (!solver.turned(c, X, u, &value)) return {};
		substitution back;
		for (size_t i = 0; i < X.size(); ++i)
			if (base[i]) back.vars[X[i]] = g.neg(g.var(X[i]));
		std::vector<fid> rest;
		for (fid m : g.f(phi).ch) if (m != equation) rest.push_back(m);
		write_value(f, X, op.replaced(value, back), rest);
		return g.conj(std::move(rest));
	}
	after turned(quantified& b) {
		const vid f = *b.F.begin();
		const auto& head = g.vars[f];
		const fnode& outer = g.f(b.phi);
		if (!head.fn || head.bool_coeffs || head.letters) return after::next;
		if (outer.k == fk::all) {
			if (head.arity != outer.vars.size()) return after::next;
		} else if (!decision || !o.pinned || outer.k != fk::conj) return after::next;
		auto [it, fresh] = turns.try_emplace({ b.phi, f });
		if (fresh) {
			fid equation = b.phi;
			if (outer.k == fk::conj) {
				for (fid m : outer.ch) if (g.f(m).k != fk::eq0) {
					if (g.f(m).k != fk::all || equation != b.phi) return after::next;
					equation = m;
				}
			}
			it->second = turn_equation(b.F, b.phi, equation);
		}
		if (!it->second) return after::next;
		b.phi = *it->second;
		++st.turned;
		++st.closure;
		return after::done;
	}

	std::optional<fid> on_diagrams(const vidset& F, fid phi) {
		auto [it, fresh] = closures.try_emplace({ phi, F });
		if (fresh) it->second = closure_solver(g, op, F, o.closure_nodes).run(phi);
		return it->second;
	}
	after closure(quantified& b) {
		const after a = gives<&eliminator::on_diagrams, after::done>(b);
		st.closure += a == after::done;
		return a;
	}

	/// In h(e(x), ...) open just the inner tables. Their coefficients
	/// are chosen once, outside the scalar prefixes. The x in h(x, ...)
	/// beside them stays a single argument for the closure equations.
	std::optional<fid> open_inner(const vidset& F, fid phi) {
		auto [it, fresh] = inner_calls.try_emplace({ phi, F });
		if (!fresh) return it->second;
		vidset inner;
		for (tid a : op.apps_of(phi, F)) for (tid c : g.t(a).ch)
			for (vid v : g.fv_t(c)) if (F.contains(v)) inner.insert(v);
		if (inner.empty() || inner.size() == F.size() || !tables_fit(inner, o.max_apps))
			return {};
		vidset outer = F;
		for (vid f : inner) outer.erase(f);
		vids vars;
		const fid opened = expand_read(inner, phi, vars);
		// Before building a relation parameterized by all these rows,
		// try its bottom corner. Only an unconditional success proves
		// the existential projection. Otherwise keep every coefficient.
		if (o.constant && !tables_fit(outer, o.max_apps)) {
			substitution bottom;
			for (vid v : vars) bottom.vars[v] = g.zero();
			if (on_diagrams(outer, op.replaced(opened, bottom)) == g.T()) {
				++st.closure;
				++st.constant;
				return it->second = g.T();
			}
		}
		const auto r = on_diagrams(outer, opened);
		if (!r) return {};
		++st.closure;
		st.opened += inner.size();
		const fid result = g.ex(vars, *r);
		return it->second = o.horn ? horn(result, {}) : result;
	}

	/// Several prefixed inequations over an atomless algebra, with common equations.
	after split_inequations(quantified& b) {
		if (g.f(b.phi).k != fk::conj || !g.C.atomless()) return after::next;
		prefix_reader reader(g, op, b.F);
		std::vector<fid> eqs, nes;
		for (fid m : g.f(b.phi).ch) {
			auto p = reader.read(m);
			if (!p) return after::next;
			(p->eq ? eqs : nes).push_back(m);
		}
		if (nes.size() < 2) return after::next;
		const fid common = g.conj(std::move(eqs));
		for (fid& n : nes) {
			const auto r = by_rules(*this, { b.F, g.conj(common, n), {}, b.opens });
			if (!r) return after::next;
			n = *r;
		}
		++st.inequations;
		b.phi = narrowed(g.conj(std::move(nes)));
		return after::done;
	}

	/// E with the variables of V not in @p keep quantified away:
	/// all v E = 0 iff E[v := 0] | E[v := 1] = 0.
	template <typename Keep>
	std::optional<tid> without(tid E, const vids& V, const Keep& keep) {
		size_t n = 0;
		for (vid v : V) {
			if (keep.contains(v) || !g.mentions_t(E, v)) continue;
			if (g.is_fn(v)) return std::nullopt;
			if (++n > o.fold_max || op.hidden_in_leaf(E, { v })) return std::nullopt;
			E = g.disj({ op.subst_var(E, v, g.zero()), op.subst_var(E, v, g.one()) });
		}
		return E;
	}

	/// f(.. h(t) ..) with f, h in F and nothing bound in t: h(t) gets a name z,
	/// ex z (z = h(t) && phi[h(t) := z]).
	std::optional<fid> flatten(const vidset& F, fid phi) {
		const vidset bound = op.bound_in(phi);
		for (tid a : op.apps_of(phi, F))
			for (tid c : g.t(a).ch)
				for (tid h : op.apps_of(c, F)) {
					if (std::ranges::any_of(g.t(h).ch, [&](tid x) {
						const auto& vs = g.fv_t(x);
						return op.meets(vs, F) || op.meets(bound, vs); })) continue;
					const vid z = g.fresh(g.vars[g.t(h).a].name);
					const fid r = op.replaced(phi, { {}, { { h, g.var(z) } } });
					++st.flattened;
					return g.ex({ z }, g.conj(g.eq(g.var(z), h), r));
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
		if (in.size() > o.fold_max || op.hidden_in_leaf(t, in)) return false;
		bool whole = false;
		for (tid a : op.apps(t)) {
			if (!op.meets(g.fv_t(a), in)) continue;
			if (!full_tuple(a, in)) return false;
			if (F.contains(g.t(a).a)) whole = true;
		}
		return whole;
	}

	// --- opening ------------------------------------------------------------------------------

	/// The next variable to open: one bound inside phi that sits in an
	/// argument of F, with the fewest applications doubled. On a tie
	/// prefer a mask on a product of values: one cofactor drops it.
	std::optional<vid> choose(const vidset& F, fid phi) {
		const vidset bound = op.bound_in(phi);
		struct score { size_t apps = 0; bool mask = false; vidset near_by{}; };
		std::map<vid, score> cand;
		for (tid a : op.apps_of(phi, F)) {
			varset vs;
			for (tid c : g.t(a).ch) {
				const varset& s = g.fv_t(c);
				vs.insert(s.begin(), s.end());
			}
			for (vid v : vs) if (bound.contains(v) && !g.is_fn(v) && !g.is_op(v)) {
				++cand[v].apps;
				cand[v].near_by.insert(vs.begin(), vs.end());
			}
		}
		bool tied = false;
		if (decision && o.closure && cand.size() > 1) {
			size_t fewest = ~size_t(0);
			for (const auto& [_, s] : cand) if (s.apps <= fewest) {
				tied = s.apps == fewest;
				fewest = s.apps;
			}
		}
		if (tied) g.visit(phi, [&](fid x) {
			if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
				const tnode& n = g.t(t);
				if (n.k == tk::app) return false;
				if (n.k == tk::conj || n.k == tk::disj)
					for (size_t i : { 0u, 1u }) {
						const tnode& p = g.t(n.ch[i]);
						const auto& v = p.k == tk::neg ? g.t(p.ch[0]) : p;
						if (v.k == tk::var && cand.contains(v.a)
							&& op.meets(g.fv_t(n.ch[1 - i]), F)) cand[v.a].mask = true;
					}
				return true;
			});
			return true;
		});
		auto rank = [](const score& s) { return std::tuple(s.apps, !s.mask, s.near_by.size()); };
		std::optional<vid> best;
		for (auto& [v, s] : cand) {
			if (op.hidden_in_leaf(phi, { v })) continue;
			if (!best || rank(s) < rank(cand[*best])) best = v;
		}
		return best;
	}

	/// phi with v taken out of every argument of F, and quantified away at
	/// once where its quantifier scopes a single atom.
	fid opened(const vidset& F, vid v, fid phi) {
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
				|| op.hidden_in_leaf(b.a, { v })) return g.quant(n.k, n.vars, body);
			const auto [t0, t1] = op.halves(b.a, g.var(v));
			return g.quant(n.k, n.vars, g.atom(b.k,
				(n.k == fk::ex) == (b.k == fk::ne0) ? g.disj(t0, t1) : g.conj(t0, t1)));
		})(phi);
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_ELIMINATE_H__
