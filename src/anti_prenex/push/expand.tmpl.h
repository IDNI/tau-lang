// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file expand.tmpl.h
 * @brief Template implementations for expand.h. expand.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members`, `formula_size`,
 * `fv_intersect`, `concat` and the shape predicates (foundations/dag.h) for
 * the lists and the keys, `prio_of` and `innermost` (foundations/ctx.h) for
 * the probe variable and the disjunct key, `term_of` and `node_test`
 * (foundations/terms.h) with `cof` (shared/cofactors.h) for the probe,
 * `atoms` and `subst_atom` (foundations/subst.h) for a tree's literal-wise
 * fold, the result joins (normalisers/joins.h) for every assembly, `simplify`
 * (normalisers/simplify.h) at the case edge, `method` over `types_of`
 * (eliminate/eliminate_block.h, foundations/dag.h) for the finite gate and
 * the binder accessors (foundations/dag.h) for the surviving-binder test,
 * `call_should_stop` per case and `case_budget_scope` per live finite case
 * (foundations/ctx.h) with `rewrap` (foundations/prims.h) for the three
 * exits, `fold_small_units` (eliminate/pure_finite.h) and
 * `decide_closed_finite_unit` (eliminate/finite.h) at the two finite ones,
 * and `push_block` — the hub,
 * `push/push_block.h` — for every case. The case order reads each literal
 * through the isolation's `arith_reading`, `add_end` and `visit_candidates`
 * (eliminate/isolate.h), and its pins through `cof_pin` (witness/witness.h)
 * and the width guard's `affine` (normalisers/simplify.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace expand_detail {

/// §6 `FOLD_DECIDED`'s probe: is the equation `atom` `F`? Its term's
/// cofactors on the innermost block variable have a product that is never
/// `0`, by the node test's NONZERO on it. `COF` memoises the product.
template <NodeType node>
bool probe(tref atom, const block& X, ctx<node>& c) {
	// `TERM_OF(atom)` holds no variable the atom lacks.
	if (!fv_meets<node>(atom, X)) return false;
	const tref f = term_of<node>(atom, regime::backed);
	const block vs = fv_intersect<node>(f, X);
	if (vs.empty()) return false;
	const cof_entry e = cof<node>(f, innermost<node>(vs, c));
	return e.usable && node_test<node>(e.p, node_question::nonzero)
		.is(node_question::nonzero);
}

/// `FOLD_DECIDED` on a negative tree, literal-wise: an atom the probe proves
/// `F` is set to `F`, so its literal `¬a` is `T` and folds up through the
/// hooks.
template <NodeType node>
tref fold_tree(tref t, const block& X, ctx<node>& c) {
	t = tree<node>::trim_right_sibling(t);
	// A copy: `atoms` hands out a table row, which a sweep during the
	// rewrites below may rebuild.
	const trefs as = atoms<node>(t);
	for (tref a : as)
		if (probe<node>(a, X, c)) t = subst_atom<node>(t, a, false);
	return t;
}

// --- the case order ----------------------------------------------------------------

/// What the conjuncts of a case say of one block variable: an equation that
/// takes it, an affine COF pin or an odd ring-linear one for SOLVE, and the
/// interval its constant bounds leave when it is a bare side.
struct case_var {
	bool solved = false;
	bool upper = false;
	std::optional<isolate_detail::end_group> bounds;
};

/// One live member of `D`: its folded conjuncts and its key.
struct ranked_case {
	tref d;
	trefs dc;
	size_t size = 0;
	uint64_t weight = 0;
	bool binder = false, guarded = false, pin = false, multiplies = false;
	/// 0 for a sure binder pushed first, 2 for one pushed last.
	unsigned char rank = 1;

	auto key() const {
		return std::tuple(rank, guarded, !pin, multiplies, weight, size);
	}
};

/// The place of the block variable @p x in the sorted block @p xs.
template <NodeType node>
size_t place(const block& xs, tref x) {
	return static_cast<size_t>(std::ranges::lower_bound(xs, x,
		subtree_less<node>{}) - xs.begin());
}

/// The positive equation @p l, read by @p r, into @p vs: its bits, and
/// @p pins set when it pins a block variable with an affine witness.
template <NodeType node>
size_t read_equation(tref l, const arith_reading<node>& r, const block& X,
	const block& xs, std::vector<case_var>& vs, bool& pins)
{
	using tau = tree<node>;
	auto at = [&](tref x) -> case_var& { return vs[place<node>(xs, x)]; };
	size_t bits = case_literal_bits_max;
	if (const tref f = term_of<node>(l, regime::backed))
		for (tref x : fv_intersect<node>(f, X)) {
			const cof_entry e = cof<node>(f, x);
			if (!e.usable) continue;
			if (e.pin) {
				const std::optional<pin<node>> p = cof_pin<node>(l, x);
				if (p && width_guard<node>(x, p->witness).affine) {
					pins = at(x).solved = true;
					bits = std::min<size_t>(bits, p->strict ? 0 : 1);
				}
			}
			if (tau::get(e.p).equals_0()) bits = 0;
		}
	for (const occurrence& o : r.occurrences())
		if (o.kind == occurrence_kind::ring_linear
			&& r.coefficient(o).valuation() == 0)
		{
			at(o.x).solved = true;
			bits = std::min<size_t>(bits, 1);
		}
	return bits;
}

/// The order atom read by @p r into @p vs: its bits, `0` for a bound of a
/// bare block variable against a constant, which its variable's group pays.
template <NodeType node>
size_t read_order_atom(const arith_reading<node>& r, const block& xs,
	std::vector<case_var>& vs)
{
	const std::span<const occurrence> os = r.occurrences();
	if (r.vars().size() != 1 || os.size() != 1
		|| os[0].kind != occurrence_kind::affine) return 1;
	const occurrence& o = os[0];
	const modular_word& a = r.coefficient(o);
	const form_rest rest = r.rest(o);
	if (a != modular_word(a.width(), 1) || rest.size() != 0
		|| !rest.constant().is_zero()
		|| !r.form(1 - o.side).terms.empty()) return 1;
	case_var& v = vs[place<node>(xs, o.x)];
	if (!v.bounds) v.bounds.emplace(isolate_detail::end_group{ std::nullopt,
		true, 0, modular_word(a.width()), -modular_word(a.width(), 1) });
	const bool lower = (o.side == 0) == r.negated();
	isolate_detail::add_end(*v.bounds, lower, !r.negated(),
		r.form(1 - o.side));
	v.upper = v.upper || !lower;
	return 0;
}

/// The bits of one variable's constant bounds, `n − ⌊log₂ k⌋` for the `k`
/// values they leave, capped; an empty interval takes the cap, since the
/// estimate decides nothing.
inline size_t bound_bits(const isolate_detail::end_group& g) {
	const size_t cap = case_literal_bits_max;
	if (g.dead || g.hi < g.lo) return cap;
	const modular_word d = g.hi - g.lo;
	const size_t n = d.width();
	const modular_word one(n, 1);
	size_t b = 0;
	// `k = d + 1` reaches `2ⁿ⁻ᵇ` at `b = n` at the latest.
	for (; b < cap; ++b)
		if (!(d < (b == 0 ? -one : one.shl(n - b) - one))) break;
	return b;
}

/// Do the constant bounds of @p a and @p b together leave an interval that
/// `ENUMERATE` (§7) takes: an upper bound, and at most `enum_max` values?
inline bool enumerable(const case_var& a, const case_var& b) {
	if (!enum_max || !(a.upper || b.upper)) return false;
	const isolate_detail::end_group* ga = a.bounds ? &*a.bounds : nullptr;
	const isolate_detail::end_group* gb = b.bounds ? &*b.bounds : nullptr;
	if (!ga) std::swap(ga, gb);
	const modular_word& lo = gb && ga->lo < gb->lo ? gb->lo : ga->lo;
	const modular_word& hi = gb && gb->hi < ga->hi ? gb->hi : ga->hi;
	if (ga->dead || (gb && gb->dead) || hi < lo) return true;
	const size_t n = hi.width();
	return (n < 64 && (uint64_t{1} << n) <= enum_max)
		|| hi - lo < modular_word(n, enum_max);
}

/// Appends to @p out every variable of the sorted block @p xs that occurs in
/// @p n outside every `min`, `max`, shift, division and remainder, the terms
/// RANGE RENAME (§7) can take it out of; one may come more than once.
template <NodeType node>
void outside_range_terms(tref n, const block& xs, trefs& out) {
	using tau = tree<node>;
	using th = term_handle<node>;
	using bdd = tau_term_bdd<node>;
	auto in_block = [&xs](tref v) {
		return std::ranges::binary_search(xs, v, subtree_less<node>{}); };
	// A stored term holds a variable as a decision variable, which is bare,
	// or in its leaves, each walked the same way.
	auto in_bdd = [&](typename bdd::ref r, bool leaf) {
		if (leaf) outside_range_terms<node>(bdd::get_var_term(r), xs, out);
		else if (const tref v = bdd::get_var(r); in_block(v))
			out.push_back(v);
		return true;
	};
	auto visit = [&](tref m) {
		const tau& t = tau::get(m);
		if (t.is(tau::variable)) {
			if (in_block(m)) out.push_back(m);
			return false;
		}
		if (!t.is(tau::bf) && !t.is(tau::wff)) return true;
		if (!fv_meets<node>(m, xs)) return false;
		if (!t.is(tau::bf)) return true;
		const tau& op = t[0];
		if (op.is(tau::bf_min) || op.is(tau::bf_max) || op.is(tau::bf_shr)
			|| op.is(tau::bf_div) || op.is(tau::bf_mod)) return false;
		if (!th::is_bdd_backed(m)) return true;
		bdd::visit_nodes(th::convert_to_handle(m).get(), in_bdd);
		return false;
	};
	pre_order<node>(n).visit_unique(visit);
}

/// §6 THE CASE ORDER of one `EXPAND`: the live members of `D`, each keyed
/// once, from `ψ` and `X` alone.
template <NodeType node>
class case_order {
public:
	case_order(tref psi, const block& X, const trefs& E, bool finite);
	/// Keys @p cases and puts them in the order their cases are pushed.
	void sort(std::vector<ranked_case>& cases);

private:
	void key(ranked_case& k);
	/// Does the block variable @p x, stuck in the member read into @p vs,
	/// stay so: no equation of `E` or the member takes it, nor `ENUMERATE`?
	bool stays(tref x, const std::vector<case_var>& vs);

	const block& X;
	block xs;  ///< `X` in content order
	const trefs& E;
	/// `E` read for the sure-binder test, at its first use.
	std::optional<std::vector<case_var>> ev;
	/// `ψ` has a free variable outside `X`.
	bool open = false;
	/// The block is finite and open: the sure-binder test applies.
	bool binders = false;
};

template <NodeType node>
case_order<node>::case_order(tref psi, const block& X, const trefs& E,
	bool finite) : X(X), xs(X), E(E)
{
	std::ranges::sort(xs, subtree_less<node>{});
	open = std::ranges::any_of(get_free_vars<node>(psi), [this](tref v) {
		return !std::ranges::binary_search(xs, v, subtree_less<node>{}); });
	binders = open && finite;
}

template <NodeType node>
void case_order<node>::key(ranked_case& k) {
	using tau = tree<node>;
	using enum occurrence_kind;
	k.size = formula_size<node>(k.d);
	std::vector<case_var> vs(xs.size());
	trefs stuck;
	size_t c = 0, h = 0;
	for (tref l : k.dc) {
		if (!fv_meets<node>(l, X)) {
			k.guarded = open;
			continue;
		}
		c += formula_size<node>(l);
		std::optional<arith_reading<node>> r;
		auto reading = [&]() -> const arith_reading<node>& {
			if (!r) r.emplace(l, X);
			return *r;
		};
		const bool literal = is_literal<node>(l);
		if (is_child<node>(l, tau::wff_or))
			k.multiplies = k.multiplies || !is_negative_tree<node>(l);
		else if (is_child<node>(l, tau::bf_eq))
			h += read_equation<node>(l, reading(), X, xs, vs, k.pin);
		else if (literal && is_order_atom<node>(atom_of<node>(l)))
			h += read_order_atom<node>(reading(), xs, vs);
		else if (!is_negated_equation<node>(l)) h += case_literal_bits_max;
		if (!binders || k.binder) continue;
		const tref o = is_child<node>(l, tau::wff_neg) ? tau::trim2(l) : l;
		if (is_child<node>(o, tau::wff_ref)
			|| is_child_temporal_quantifier<node>(o))
		{
			k.binder = true;
			continue;
		}
		std::optional<trefs> outside;
		auto out_of_range = [&](tref v) {
			if (!outside) {
				outside.emplace();
				outside_range_terms<node>(l, xs, *outside);
				std::ranges::sort(*outside, subtree_less<node>{});
			}
			return std::ranges::binary_search(*outside, v,
				subtree_less<node>{});
		};
		isolate_detail::visit_candidates<node>(l, xs, [&](tref v, bool) {
			if (!literal || std::ranges::any_of(reading().of(v),
				[&](const occurrence& oc) {
					return oc.kind == unread || (oc.kind == unreadable
						&& out_of_range(v));
				})) stuck.push_back(v);
			return true;
		});
	}
	for (const case_var& v : vs) if (v.bounds) h += bound_bits(*v.bounds);
	h = std::min(h, case_bits_max);
	k.weight = h < 64 && c <= (UINT64_MAX >> h) ? uint64_t(c) << h
		: UINT64_MAX;
	for (tref x : stuck)
		if (!k.binder && stays(x, vs)) k.binder = true;
}

template <NodeType node>
bool case_order<node>::stays(tref x, const std::vector<case_var>& vs) {
	if (!ev) {
		ev.emplace(xs.size());
		bool pins = false;
		for (tref l : E) {
			if (!fv_meets<node>(l, X)) continue;
			if (is_child<node>(l, tree<node>::bf_eq))
				read_equation<node>(l, arith_reading<node>(l, X), X, xs,
					*ev, pins);
			else if (is_literal<node>(l)
				&& is_order_atom<node>(atom_of<node>(l)))
					read_order_atom<node>(arith_reading<node>(l, X), xs,
						*ev);
		}
	}
	const size_t i = place<node>(xs, x);
	const case_var& a = (*ev)[i];
	const case_var& b = vs[i];
	return !a.solved && !b.solved && !enumerable(a, b);
}

template <NodeType node>
void case_order<node>::sort(std::vector<ranked_case>& cases) {
	for (ranked_case& k : cases) key(k);
	// A sure binder ends the expansion unless a `T` comes first, and only an
	// unguarded member can be `T` alone.
	const size_t loose = static_cast<size_t>(std::ranges::count_if(cases,
		[](const ranked_case& k) { return !k.guarded; }));
	for (ranked_case& k : cases)
		if (k.binder) k.rank = loose > size_t(!k.guarded) ? 2 : 0;
	std::ranges::stable_sort(cases, {}, &ranked_case::key);
}

} // namespace expand_detail

// --- the surviving-binder test ----------------------------------------------------

template <NodeType node>
bool holds_surviving_binder(tref r, const block& X) {
	bool hit = false;
	auto visit = [&hit, &X](tref m) {
		for (tref u = m; !hit && is_child_quantifier<node>(u);
			u = binder_body<node>(u))
				hit = subtree_vec_contains<node>(X,
					binder_var<node>(u));
		return !hit;
	};
	auto up = [](tref) {};
	pre_order<node>(r).search_unique(visit, unit_skeleton<node>, up);
	return hit;
}

// --- FOLD_DECIDED -----------------------------------------------------------------

template <NodeType node>
std::optional<trefs> fold_decided(const trefs& C, const block& X,
	ctx<node>& c)
{
	using namespace expand_detail;
	using tau = tree<node>;
	trefs out;
	out.reserve(C.size());
	// `term_of` is reached through the (¬)equation and tree branches alone:
	// it Debug-asserts on anything else. A unit, a reference, an order atom
	// and an ∨-node that is no tree are kept as they are.
	for (tref m : C) {
		if (is_child<node>(m, tau::bf_eq)) {
			if (probe<node>(m, X, c)) return std::nullopt;
		} else if (is_negated_equation<node>(m)) {
			if (probe<node>(atom_of<node>(m), X, c)) continue;
		} else if (is_negative_tree<node>(m)) {
			m = fold_tree<node>(m, X, c);
			if (tau::get(m).equals_T()) continue;
		}
		out.push_back(m);
	}
	return out;
}

// --- EXPAND -----------------------------------------------------------------------

template <NodeType node>
tref expand(tref psi, const block& X, ctx<node>& c) {
	using namespace expand_detail;
	using tau = tree<node>;
	DBG(assert(psi != nullptr && !X.empty());)
	DBG(assert(is_child<node>(psi, tau::wff_and));)
	trefs plain, S;
	for (tref m : members<node>(psi))
		(is_child<node>(m, tau::wff_or) ? S : plain).push_back(m);
	const std::optional<trefs> E = fold_decided<node>(plain, X, c);
	if (!E) return _F<node>();
	// The settle move pushes a clause without a disjunctive conjunct home,
	// so the floor never sees one.
	DBG(assert(!S.empty());)
	const bool finite =
		method<node>(types_of<node>(X)) == method_kind::finite;
	std::optional<case_budget_scope> budget;
	if (finite) budget.emplace();
	// A closed re-wrap is decided here, so a stop leaves no closed unit
	// behind; a decided one is the same under any budget and does not
	// taint.
	auto rewrapped = [&](bool past_budget) {
		const tref folded = fold_small_units<node>(psi, c);
		// A fold can drop a block variable's last use: `∃X ψ = ψ` is exact.
		const block Xf = fv_intersect<node>(folded, X);
		if (Xf.empty()) return folded;
		const tref u = rewrap<node>(folded, Xf);
		if (tau::get(u).equals_T() || tau::get(u).equals_F()) return u;
		if (Xf.size() == get_free_vars<node>(folded).size())
			if (const tref d = decide_closed_finite_unit<node>(u, c);
				tau::get(d).equals_T() || tau::get(d).equals_F())
					return d;
		if (past_budget) taint<node>();
		return u;
	};

	// THE DISJUNCT whose innermost variable is outermost, then the fewest
	// members, then content order.
	auto key = [&](tref d) {
		const block vs = fv_intersect<node>(d, X);
		// The wrapper strips X-free conjuncts: every `d` meets `X`.
		DBG(assert(!vs.empty());)
		return std::pair<int_t, size_t>{
			prio_of<node>(innermost<node>(vs, c), c),
			members<node>(d).size() };
	};
	size_t at = 0;
	std::pair<int_t, size_t> best = key(S[0]);
	for (size_t i = 1; i < S.size(); ++i)
		if (const auto k = key(S[i]); k < best
			|| (k == best && tau::subtree_less(S[i], S[at])))
				at = i, best = k;
	trefs rest;
	for (size_t i = 0; i < S.size(); ++i) if (i != at) rest.push_back(S[i]);

	std::vector<ranked_case> live;
	for (tref d : members<node>(S[at])) {
		std::optional<trefs> dc = fold_decided<node>(members<node>(d), X, c);
		// A dead case: no copy.
		if (!dc) continue;
		// A member proven `T` makes `D` `T`, which subsumes every case.
		if (dc->empty())
			return push_block<node>(
				simplified_and_join<node>(concat(*E, rest)), X, c);
		live.push_back({ d, std::move(*dc) });
	}
	// One live case leaves no order to choose.
	if (live.size() > 1) case_order<node>(psi, X, *E, finite).sort(live);
	join_builder<node, false> acc;
	for (const ranked_case& k : live) {
		// Work multiplies per case, so the check point is here (§3).
		if (call_should_stop<node>()) return rewrap<node>(psi, X);
		// DEEP over `E` and the member alone: the other disjunctive
		// conjuncts are simplified at their own expansion.
		const tref cc = simplify<node>(
			simplified_and_join<node>(concat(*E, k.dc)),
			regime::backed, c.P);
		if (tau::get(cc).equals_F()) continue;
		// Only a live case spends: the dead ones above push nothing.
		if (budget && !budget->spend()) return rewrapped(true);
		// The wrapper narrows `X` and strips what the case decided about
		// free variables.
		const tref r = push_block<node>(
			simplified_and_join<node>(concat(trefs{ cc }, rest)), X, c);
		// A case that left a block variable bound has stopped eliminating:
		// the compact input waits whole for the closed query of §7.
		if (finite && holds_surviving_binder<node>(r, X))
			return rewrapped(false);
		// `T` decides the ∨-join (∃'s short-circuit).
		if (acc.insert(r)) break;
	}
	// Every case dead is the empty join, `F`.
	return acc.result();
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__
