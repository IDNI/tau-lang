// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file simplify.tmpl.h
 * @brief Template implementations for simplify.h. simplify.h says what each
 * function means; the comments here say how it is built.
 *
 * The propagation pass is ONE `pre_order::apply` — the NON-memoising variant,
 * because a node's result depends on the facts in force on its path (§10),
 * which no memo keyed by the node alone can hold. The pass keeps a store of
 * its own: a result under the node and the facts that can touch it — the
 * pins whose variable is free in it and the constant entries, by content —
 * with the values its computation looked up from outside it, checked again
 * on reuse. A shared subtree is computed once per set of facts it reads, not
 * once per path.
 *
 * Its state — frames with an undo mark, an environment version, a marker
 * stack and the one-shot `no_descend` flag — follows the path sweep
 * (heuristics/syntactic_path_simplification.tmpl.h), which is the same walk
 * one pass later.
 *
 * The pieces come from the foundations: `term_of`, `simplify_term`,
 * `simplify_atom`, `mem_size` and the `cofactor_refuter` that rules a
 * variable out of a strict pin (terms.h); `fv_meets`, `free_in`, `is_literal`,
 * `binder_var` (dag.h); `cof` (cofactors.h) for the backed pin match, and
 * `memoised` over `plain_cof_memo` (ctx.h) for the plain one's cofactor
 * records; `tree::substitute` with the argument hook
 * `resimplify_argument` (subst.h) for every rewrite;
 * `get_leaves` for the member view of an open conjunction, with its spine;
 * `holds_anywhere` (terms.h) for the width guard's arithmetic test.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_TMPL_H__
#include "simplify.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// `SIMPLIFY`'s second pass is
// `syntactic_path_simplification_unchanged_negations` (heuristics/), reached
// through the one header that assembles the heuristics in the right order.
#include "normal_forms.h"

namespace idni::tau_lang::anti_prenexing {

namespace detail {

/// A POSITIVE equation: a `wff` whose child is `bf_eq`. An equation under `¬`
/// is a `wff_neg` wrapper and fails the same test (§3: it pins nothing).
template <NodeType node>
bool is_positive_equation(tref n) {
	return is_child<node>(n, tree<node>::bf_eq);
}

} // namespace detail

// --- the pin match ---------------------------------------------------------------

namespace detail {

/// The term the pin match reads off an atom: `TERM_OF` in the regime @p rg.
/// `nullptr` when the atom cannot pin at all: it is no positive equation, or
/// it touches `X`.
template <NodeType node>
tref pin_term(tref atom, const block& X, regime rg) {
	if (atom == nullptr || !is_positive_equation<node>(atom)) return nullptr;
	// ORIENTATION (§3): only an `X`-free conjunct propagates — pushing a
	// block variable into a leaf would break the child-is-cofactor
	// identity, and `TRY_WITNESS` eliminates such a variable instead. It
	// also makes every free variable below `X`-free, so the scan needs no
	// second guard.
	if (fv_meets<node>(atom, X)) return nullptr;
	return term_of<node>(atom, rg);
}

/**
 * @brief §3 the OBVIOUS pins of the plain ring sum `f`: the operands of its
 * top-level exclusive-or chain, whatever the nesting, and those of them that
 * are a variable `y` or `y′` alone, `y` free in no other operand.
 *
 * Gathered once per term, so a scan over the free variables reads each
 * operand once. An obvious pin is STRICT: its cofactors are the sum `t` of
 * the other operands and `t′`.
 */
template <NodeType node>
struct obvious_pins {
	explicit obvious_pins(tref f) {
		using tau = tree<node>;
		get_leaves<node>(f, tau::bf_xor, ops);
		for (tref& o : ops) o = tau::trim_right_sibling(o);
		for (size_t i = 0; i < ops.size(); ++i) {
			const tau& t = tau::get(ops[i]);
			const bool negated = t.child_is(tau::bf_neg);
			const tau& v = negated ? tau::get(tau::trim2(ops[i])) : t;
			if (v.child_is(tau::variable)) alone.push_back(
				{ tau::trim_right_sibling(v.first()), i, negated });
		}
		if (alone.empty()) return;
		subtree_unordered_map<node, size_t> operands_holding;
		for (tref o : ops)
			for (tref v : get_free_vars<node>(o)) ++operands_holding[v];
		std::erase_if(alone, [&](const entry& a) {
			return operands_holding[a.var] != 1; });
	}

	/// The obvious pin of @p y in @p f, the term these were gathered
	/// from, or `nullopt`. Under `y` the witness is the sum of the other
	/// operands, under `y′` its complement pushed inward; `0` or `1` when
	/// there is no other operand.
	std::optional<pin<node>> of(tref f, tref y) const {
		using tau = tree<node>;
		const auto it = std::ranges::find_if(alone, [y](const entry& a) {
			return tau::subtree_equals(a.var, y); });
		if (it == alone.end()) return {};
		tref t = nullptr;
		for (size_t i = 0; i < ops.size(); ++i)
			if (i != it->at) t = t ? build_bf_xor<node>(t, ops[i])
				: ops[i];
		if (t == nullptr) t = _0<node>(find_ba_type<node>(f));
		if (it->negated) t = push_negation_in<node, false>(
			build_bf_neg<node>(t));
		return pin<node>{ y, simplify_term<node>(t), true };
	}

private:
	struct entry { tref var; size_t at; bool negated; };
	trefs ops;
	std::vector<entry> alone;
};

/// The pin a FREE variable `y` has in the term `f` by its cofactors, or
/// `nullopt` (§3): the record of the pins a spelling hides.
///
/// Two recipes by regime. On backed terms it is `COF`'s (cofactors.h):
/// restricts, the record holding the witness and the strictness. In the
/// plain regime the cofactors are taken by SUBSTITUTION outside arithmetic
/// and casts and tested by `pin_from_cofactors`, the record MEMOISED in
/// `plain_cof_memo` (§1) under `(f, y)`. The table is a cache, absent in
/// Debug builds, so nothing here depends on a hit.
template <NodeType node>
std::optional<pin<node>> cofactor_pin(tref f, tref y, regime rg) {
	using tau = tree<node>;
	cof_entry e;
	if (rg == regime::backed) e = cof<node>(f, y);
	else e = memoised<node, table::plain_cof_memo>({ f, y }, [&] {
		const size_t type = find_ba_type<node>(f);
		const tref key = tau::get(tau::bf, y);
		// Never below an arithmetic operator or a cast, where no
		// expansion holds (§7): an occurrence there stays and makes the
		// record unusable.
		auto outside_arithmetic = [](tref n) {
			return !is_non_boolean_term<node>(n); };
		auto at = [&](tref bit) {
			return simplify_term<node>(tau::get(f).substitute(key, bit,
				resimplify_argument<node>(), outside_arithmetic));
		};
		return pin_from_cofactors<node>(at(_0<node>(type)),
			at(_1<node>(type)), y);
	});
	if (!e.pin) return {};
	return pin<node>{ y, e.witness, e.strict };
}

/// The pin a FREE variable `y` has in the term `f`, or `nullopt` (§3): the
/// per-variable half of the ONE match, which `find_pin_for` asks. In the
/// plain regime the obvious pin is taken before any cofactor is formed.
template <NodeType node>
std::optional<pin<node>> pin_of_var(tref f, tref y, regime rg) {
	if (rg == regime::plain)
		if (auto p = obvious_pins<node>(f).of(f, y)) return p;
	return cofactor_pin<node>(f, y, rg);
}

} // namespace detail

// --- the plain pin recipe --------------------------------------------------------

template <NodeType node>
cof_entry pin_from_cofactors(tref f0, tref f1, tref y) {
	using tau = tree<node>;
	cof_entry e{ f0, f1 };
	// `usable`: `y` gone from both cofactors. Where it is not, `y` still
	// hides in a subterm no cofactor reached and the record must not be
	// used (§1, the leaf hazard).
	if (free_in<node>(f0, y) || free_in<node>(f1, y)) return e;
	e.usable = true;
	// Boole's expansion puts the zeros of the term at `f₀ ≤ y ≤ f₁′`, an
	// interval that `f₀ ∪ f₁ = 1` collapses to a point.
	e.pin = tau::get(simplify_term<node>(build_bf_or<node>(f0, f1)))
		.equals_1();
	// `p` is the pin's own residual equation; a non-pin reads none of it.
	if (!e.pin) return e;
	e.p = simplify_term<node>(build_bf_and<node>(f0, f1));
	// The witness is the LOWER end `f₁′`: it carries the residual into
	// every sibling's terms, where `p = 0` then folds syntactically (§3).
	e.witness = simplify_term<node>(build_bf_neg<node>(f1));
	e.strict = tau::get(e.p).equals_0();
	return e;
}

template <NodeType node>
std::optional<pin<node>> find_strict_pin(tref atom, const block& X,
	regime rg)
{
	using tau = tree<node>;
	const tref f = detail::pin_term<node>(atom, X, rg);
	if (f == nullptr) return {};
	// By value: the loop builds nodes, and a reference into
	// `get_free_vars`' table does not survive a collection (dag.h).
	const trefs vars = get_free_vars<node>(f);
	// The plain match: the obvious pin first, then the cofactors. A strict
	// pin makes the cofactors complements, a Boolean identity that holds
	// under every assignment of the leaves: one assignment breaking it rules
	// `y` out before its plain record costs a sweep per cofactor. Built at
	// the first variable with no obvious pin.
	std::optional<detail::obvious_pins<node>> obvious;
	if (rg == regime::plain) obvious.emplace(f);
	std::optional<terms_detail::cofactor_refuter<node>> refuter;
	for (tref y : vars) {
		if (obvious) {
			if (auto p = obvious->of(f, y)) return p;
			if (!refuter) refuter.emplace(f);
			if (!refuter->complementary(tau::get(tau::bf, y)))
				continue;
		}
		std::optional<pin<node>> p = detail::cofactor_pin<node>(f, y, rg);
		if (p && p->strict) return p;
	}
	return {};
}

template <NodeType node>
std::optional<pin<node>> find_weak_pin(tref atom, const block& X, regime rg) {
	const tref f = detail::pin_term<node>(atom, X, rg);
	if (f == nullptr) return {};
	const trefs vars = get_free_vars<node>(f);
	std::optional<pin<node>> best;
	size_t best_size = 0;
	// An obvious pin is strict, so the cofactors alone can give a weak one.
	for (tref y : vars) {
		std::optional<pin<node>> p = detail::cofactor_pin<node>(f, y, rg);
		if (!p || p->strict) continue;
		if (const size_t size = mem_size<node>(p->witness);
			!best || size < best_size) best = p, best_size = size;
	}
	return best;
}

template <NodeType node>
std::optional<pin<node>> find_pin_for(tref atom, tref x, regime rg) {
	// A term built from the atom holds no variable the atom lacks.
	if (!free_in<node>(atom, x)) return {};
	// The block is empty here (simplify.h): phase 2 has none, and a later
	// caller hands in an atom its own guard already found `X`-free.
	const tref f = detail::pin_term<node>(atom, {}, rg);
	if (f == nullptr) return {};
	// `find_strict_pin` asks only about free variables, so the per-variable
	// half may assume it; a variable that does not occur is no pin of the
	// atom.
	if (!free_in<node>(f, x)) return {};
	return detail::pin_of_var<node>(f, x, rg);
}

// --- the width guard -------------------------------------------------------------

inline bool width_admitted(size_t a, size_t rewritten) {
	return rewritten <= std::max(a, pin_width_max);
}

namespace detail {

/// `|(FV(a) ∖ {x}) ∪ FV(t)|`, a merge count over the two cached sorted sets.
template <NodeType node>
size_t rewritten_width(tref a, tref x, tref t) {
	using tau = tree<node>;
	const trefs& fa = get_free_vars<node>(a);
	const trefs& ft = get_free_vars<node>(t);
	size_t n = 0, i = 0, j = 0;
	while (i < fa.size() || j < ft.size()) {
		if (i < fa.size() && tau::subtree_equals(fa[i], x)) {
			++i;
			continue;
		}
		++n;
		if (j == ft.size()
			|| (i < fa.size() && tau::subtree_less(fa[i], ft[j]))) ++i;
		else if (i == fa.size() || tau::subtree_less(ft[j], fa[i])) ++j;
		else ++i, ++j;
	}
	return n;
}

/// Does the term node @p m break the affine shape: a non-ground product, a
/// division, remainder, shift, `min`, `max`, cast, reference or functional
/// quantifier? The bitwise operators keep it, as do the `+`, `−` and `′` of
/// the pins' own spelling.
template <NodeType node>
bool breaks_affine(tref m) {
	using tau = tree<node>;
	const tau& n = tau::get(m);
	switch (n.get_type()) {
	case tau::bf_mul:
		return !get_free_vars<node>(n.first()).empty()
			&& !get_free_vars<node>(n.second()).empty();
	case tau::bf_div: case tau::bf_mod: case tau::bf_shl:
	case tau::bf_shr: case tau::bf_min: case tau::bf_max:
	case tau::bf_cast: case tau::bf_ref: case tau::bf_fall:
	case tau::bf_fex:
		return true;
	default:
		return false;
	}
}

} // namespace detail

template <NodeType node>
width_guard<node>::width_guard(tref x, tref t) : x(x), t(t) {
	bool broken = false;
	// TODO (MEDIUM) nand, nor and xnor count as arithmetic here though they
	// are Boolean; treating them as Boolean needs a review of every site.
	// One walk for both flags, stopped once both hold.
	holds_anywhere<node>(t, [this, &broken](tref m) {
		arithmetic = arithmetic || is_non_boolean_term<node>(m);
		broken = broken || detail::breaks_affine<node>(m);
		return arithmetic && broken;
	});
	const trefs& ft = get_free_vars<node>(t);
	affine = !broken || ft.empty();
}

template <NodeType node>
bool width_guard<node>::admits(const trefs& atoms, tref own) const {
	if (!arithmetic) return true;
	for (tref a : atoms)
		if (free_in<node>(a, x) && !tree<node>::subtree_equals(a, own)
			&& (!affine || !width_admitted(
				get_free_vars<node>(a).size(),
				detail::rewritten_width<node>(a, x, t))))
					return false;
	return true;
}

template <NodeType node>
trefs atoms_mentioning(tref phi, tref x) {
	using tau = tree<node>;
	trefs out;
	// A reference is no atom of the width check: its arguments are rewritten
	// unguarded.
	// Decided at the wrappers: an operator node has no free-variable set of
	// its own (dag.h).
	auto visit = [&out, x](tref m) {
		if (!tau::get(m).is(tau::wff)) return true;
		if (!free_in<node>(m, x)) return false;
		if (!is_atomic_fm<node>(m)) return true;
		out.push_back(m);
		return false;
	};
	auto up = [](tref) {};
	pre_order<node>(tau::trim_right_sibling(phi)).visit_unique(visit,
		while_is_formula<node>, up);
	return out;
}

template <NodeType node>
bool held_at_other_steps(tref phi, tref x) {
	using tau = tree<node>;
	bool held = false;
	// Decided at the wrappers, which have the free-variable sets.
	auto visit = [&held, x](tref m) {
		if (held) return false;
		if (!tau::get(m).is(tau::wff)) return true;
		if (!free_in<node>(m, x) || is_atomic_fm<node>(m)) return false;
		held = may_read_other_steps<node>(tau::get(m).first());
		return !held;
	};
	auto up = [](tref) {};
	pre_order<node>(tau::trim_right_sibling(phi)).visit_unique(visit,
		while_is_formula<node>, up);
	return held;
}

template <NodeType node>
bool witness_depends_on_step(tref t) {
	// A stream or a reference may be hidden in a BDD.
	return depends_on_step<node>(
		term_handle<node>::convert_to_tau_terms(t));
}

namespace detail {

/**
 * @brief §3 `SIMPLIFY`'s first pass: equality propagation, one `pre_order`
 * traversal per call.
 *
 * DEEP, ONE PASS, CHAINED (§3). A conjunction is handled in TWO STAGES before
 * the traversal descends into it: its X-free equation members are MATCHED in
 * dependency order, each under the pins admitted before it, so chained pins
 * propagate within the pass; then every equation member is REWRITTEN under the
 * environment those matches leave behind, minus its own pin. So the order of
 * the matches decides which pins exist, and no member's final form depends on
 * where it sorted. The environment is kept idempotent where it is read — a new
 * witness is rewritten by the pins in force, and the ranges of the pins whose
 * variable occurs in the conjunction are rewritten by the new pin — and each
 * witness is CAPPED by `propagate_growth` against its own equation. It is
 * still not a fixpoint: a pin that only surfaces once the sweep has folded
 * something waits for the next construction site.
 */
template <NodeType node>
struct propagation {
	using tau = tree<node>;

	propagation(regime rg, const block& X, bool ref_args,
		pin_admission admit)
		: rg(rg), X(X), ref_args(ref_args), admit(admit) {}

	tref run(tref phi) {
		root = phi;
		auto f = [this](tref n) { return down(n); };
		auto visit = [this](tref n) {
			// The sweep's one-shot flag: `down` sets it for a node
			// it finished, and the traversal asks right after, so
			// it is always consumed by the node that set it.
			if (no_descend) return no_descend = false, false;
			return while_is_formula<node>(n);
		};
		auto u = [this](tref r) { return up(r); };
		// `apply`, not `apply_unique`: the file header says why.
		tref res = pre_order<node>(phi).apply(f, visit, u);
		DBG(assert(markers.empty() && frames.empty());)
		return res;
	}

private:
	// --- the environment ---------------------------------------------------
	/// One admitted pin. `witness` is its range, rewritten whenever a
	/// later pin joins in a conjunction its variable occurs in; `active`
	/// is false while a binder over its variable or over a variable of its
	/// witness is open.
	struct pin_state {
		tref var = nullptr;         ///< the bare `variable` node
		tref key = nullptr;         ///< its `bf` term, the substitution key
		tref witness = nullptr;
		bool active = true;
		/// `‖TERM_OF(pinning conjunct)‖`, what the cap measures this
		/// range against whenever a later pin rewrites it
		size_t own = 0;
		bool arithmetic = false;    ///< the width guard's, of the entry
		bool affine = true;
	};
	/// A CONSTANT ENTRY `from ← to` (§3). `stored`, in the backed regime,
	/// is the complement constant the term BDD files `from` under (§1),
	/// when it does, which takes `to′`: so the complement follows.
	struct constant_state {
		tref from = nullptr;
		tref to = nullptr;
		tref stored = nullptr;
	};
	/// Undoing one admission: either the pin added last (`added`) or the
	/// previous range of the pin at `index`; with `constant`, the same for
	/// a constant entry, `witness` its previous `to`.
	struct undo_record {
		size_t index = 0;
		bool added = false;
		tref witness = nullptr;
		bool arithmetic = false;
		bool affine = true;
		bool constant = false;
	};
	/// A LOOKUP of the value in force for `term`, made in a node's extent
	/// and answered from outside it: the raw constant found, or null.
	struct lookup {
		tref term = nullptr;
		tref constant = nullptr;
	};
	static constexpr size_t unstored = std::numeric_limits<size_t>::max();
	enum kind_t : std::uint8_t { plain, spine, leaf_, binder_, frame_top };
	struct marker {
		tref orig = nullptr;
		kind_t kind = plain;
		size_t version = 0;
		/// The fact set the result is stored under; `unstored` for an
		/// operator node and a result taken from the store or the frame.
		size_t facts = unstored;
		/// The result read the open frame's members by position, so it
		/// holds only in that frame, whose own node absorbs the flag.
		bool reads_frame = false;
		/// The lookups of the extent that nothing inside it settles.
		std::vector<lookup> noted{};
	};
	/// What one admission did: the index of the pin it added, and whether
	/// it also REWROTE a range in force. An admission that did changes the
	/// environment for the leaves before it too, so its own leaf's first
	/// form was computed under an environment that no longer exists —
	/// which is what stage 2's shortcut has to watch for.
	struct admission {
		size_t index = 0;
		bool rewrote_ranges = false;
	};
	/// What stage 1 of a frame learned about one equation leaf: the form
	/// it was matched in, the admission it produced (if any), the size
	/// of the pin list right after its own step and that of the constant
	/// entries when its form was taken, which tell stage 2 whether
	/// anything joined the environment after that form.
	struct matched_leaf {
		tref first = nullptr;
		std::optional<admission> own;
		size_t pins_after = 0;
		size_t constants_at = 0;
	};
	/// One open conjunction. `pending` holds the rewritten form of every
	/// equation member, by POSITION (a member carries its right sibling,
	/// so the key is the node as it occurs), and `spine` the inner chain
	/// wrappers, which must not open a frame of their own.
	///
	/// BY POSITION, NOT BY CONTENT, in both. The input is not
	/// deduplicated, so one equation may stand at two positions of the
	/// chain, and each is matched and rewritten on its own — the second
	/// under the pin the first admits. And a node content-equal to a
	/// member but standing somewhere else below the frame, inside a
	/// disjunct say, is no member of it: the traversal rewrites that one
	/// under the environment in force where it stands.
	struct frame {
		size_t undo_mark = 0;
		size_t version_before = 0;
		size_t values_mark = 0;
		/// How many of the frame node's noted lookups are its own, made
		/// in stage 1; the members' follow them.
		size_t own_noted = 0;
		std::unordered_set<tref> spine;
		std::unordered_map<tref, tref> pending;
	};
	/// One fact of an interned FACT SET: a pin `(variable, witness, own)`
	/// or a constant entry `(from, to, 0)`. `own` is in it because the cap
	/// of a range read below depends on it.
	struct fact {
		tref from = nullptr;
		tref to = nullptr;
		size_t own = 0;
		bool operator==(const fact& o) const {
			return own == o.own && tau::subtree_equals(from, o.from)
				&& tau::subtree_equals(to, o.to);
		}
	};
	struct fact_hash {
		size_t operator()(const fact& f) const {
			std::uint64_t seed = 0;
			hash_combine(seed, hash_lcrs_tref<node>{}(f.from),
				hash_lcrs_tref<node>{}(f.to), f.own);
			return static_cast<size_t>(seed);
		}
	};
	/// A stored result with the lookups it rests on.
	struct variant {
		tref result = nullptr;
		std::vector<lookup> noted;
	};

	const regime rg;
	const block& X;
	const bool ref_args;
	const pin_admission admit;

	/// THE PIN ENVIRONMENT: the admitted pins, the active ones in
	/// `substitute`'s own parameter form (§3). A value type, because the
	/// pass holds one LIVE environment, `env`, while stage 2 re-derives a
	/// SCRATCH copy of it per pinning leaf (`open_frame`).
	struct environment {
		std::vector<pin_state> pins;
		subtree_map<node, tref> changes;
		/// The index of each ACTIVE pin by its variable, what the width
		/// guard looks an atom's free variables up in.
		subtree_unordered_map<node, size_t> entry;
		/// The constant entries, in `changes` as well. A fact of the
		/// algebra: never suspended, outside the cap and the width guard.
		std::vector<constant_state> constants;
		/// A fresh number at every change of the pins or the constant
		/// entries, live or scratch, so one version is one content: the
		/// name of a prepared substitution and the store's fast key.
		size_t version = 0;
	};

	/// A VALUE (§3): the constant a value equation gives its term, in
	/// force in its conjunction and below it. `shadowed` is the value of
	/// the same term it hides, restored when its frame closes.
	struct value_state {
		tref term = nullptr;
		tref constant = nullptr;
		std::optional<size_t> shadowed;
	};

	/// The pass's input. Every atom the pass rewrites is a node of it, so
	/// its largest id bounds theirs: the environment is prepared against it.
	tref root = nullptr;
	environment env;
	std::vector<undo_record> undo;
	std::vector<std::vector<size_t>> suspensions;
	/// The values recorded by the open frames, in the order recorded, and
	/// the index of each value in force by its term.
	std::vector<value_state> values;
	subtree_unordered_map<node, size_t> value_of;
	/// Per open binder, the values it suspended: those over its variable.
	std::vector<std::vector<size_t>> value_suspensions;
	std::vector<marker> markers;
	std::vector<frame> frames;
	/// THE STORE (§3): (node, fact set) → the variants computed for it,
	/// each used where every lookup it noted comes out the same.
	std::vector<variant> variants;
	by_node<node, std::vector<size_t>> store;
	/// (node, version) → the variant that applied there last: a repeat
	/// visit under the same pins and entries skips forming the fact set.
	by_node<node, size_t> fast;
	fact_sets<fact, fact_hash> sets;
	/// Scratch of `facts_of`, kept to spare an allocation per node.
	std::vector<size_t> relevant;
	subtree_unordered_map<node, std::optional<pin<node>>> pin_memo;
	/// Environment version → its changes prepared as one substitution,
	/// whose spellings, compose list and argument memo every atom
	/// rewritten at that version shares.
	std::unordered_map<size_t, typename tau::substitution> prepared;
#ifdef DEBUG
	/// The changes each version was prepared from.
	std::unordered_map<size_t, subtree_map<node, tref>> prepared_from;
#endif
	size_t next_version = 0;
	bool no_descend = false;

	// --- rewriting ---------------------------------------------------------

	/// §3: an atom rewritten by the environment `e` and re-emitted through
	/// `SIMPLIFY_ATOM` — which unwraps one `¬` itself — whenever the
	/// environment changed it, or always in `ref_args` mode. A pin reaches
	/// a reference argument like any other occurrence, and the substitution
	/// re-simplifies an argument it changed (`resimplify_argument`). In
	/// `ref_args` mode EVERY reference argument inside the atom's terms
	/// goes through `SIMPLIFY_TERM` besides: a reference is a leaf to the
	/// atom simplifier, so nothing else reaches them.
	tref rewrite_under(const environment& e, tref a,
		bool* refused = nullptr)
	{
		const tref bare = tau::trim_right_sibling(a);
		// §3 the width guard: a refused atom keeps its spelling, sound
		// since the pinning conjuncts stay and constrain their variables.
		const bool admitted = e.changes.empty() || width_admits(e, bare);
		if (refused) *refused = !admitted;
		tref res = bare;
		if (admitted && !e.changes.empty())
			res = tau::substitute(bare, prepared_for(e),
				resimplify_argument<node>());
		// A constant entry meets no width guard (§3).
		else if (!admitted && !e.constants.empty()) {
			subtree_map<node, tref> only;
			for (const constant_state& c : e.constants) put(only, c);
			res = tau::get(bare).substitute(only,
				resimplify_argument<node>());
		}
		if (ref_args) res = simplify_reference_arguments(res);
		if (res != bare || ref_args)
			return simplify_atom<node>(res, rg);
		return bare;
	}

	/// The same under the LIVE environment, which is what every caller
	/// outside stage 2's exclusion wants.
	tref rewrite_atom(tref a) { return rewrite_under(env, a); }

	/// §3 the width guard on the rewrite of the atom `a` by `e`; no guard
	/// unless an entry whose variable `a` mentions is arithmetic.
	bool width_admits(const environment& e, tref a) const {
		const trefs& fa = get_free_vars<node>(a);
		bool arithmetic = false;
		for (tref v : fa)
			if (const auto it = e.entry.find(v); it != e.entry.end()) {
				const pin_state& ps = e.pins[it->second];
				if (ps.arithmetic && !ps.affine) return false;
				arithmetic |= ps.arithmetic;
			}
		if (!arithmetic) return true;
		trefs rewritten;
		for (tref v : fa) {
			const auto it = e.entry.find(v);
			if (it == e.entry.end()) {
				rewritten.push_back(v);
				continue;
			}
			const trefs& ft = get_free_vars<node>(
				e.pins[it->second].witness);
			rewritten.insert(rewritten.end(), ft.begin(), ft.end());
		}
		std::ranges::sort(rewritten, tau::subtree_less);
		const auto dup = std::ranges::unique(rewritten,
			[](tref l, tref r) { return !tau::subtree_less(l, r); });
		return width_admitted(fa.size(), rewritten.size() - dup.size());
	}

	/**
	 * @brief §3: a PINNING conjunct rewritten by every pin but its OWN.
	 * Its own would erase it — `f[y ← f₁′]` IS the residual `p = 0`, which
	 * a strict pin folds to `T`, taking the constraint on `y` with it.
	 *
	 * The exclusion is a RE-DERIVATION, not a mask: stage 1 runs again
	 * over `candidates`, in the same order and from the same
	 * starting environment `before`, with `leaf` LEFT OUT and its own
	 * VARIABLE barred from being pinned at all, and the ORIGINAL leaf is
	 * rewritten under what that leaves. Masking the leaf's own index in
	 * the final environment is not enough: admitting a pin NORMALISES the
	 * ranges in force, so a later admission can fold this leaf's own pin
	 * INTO another pin's range, where a mask does not reach it, and the
	 * conjunct is then rewritten by its own equation and folds to `T`.
	 *
	 * BARRING THE KEY is the other half. Without the leaf, a sibling may
	 * pin the SAME variable with a different witness, and rewriting the
	 * leaf by that pin erases the leaf's own constraint just as its own
	 * pin would — in `y = a·b ∧ y = c·d` it would leave neither conjunct
	 * mentioning `y`. In the live environment a variable is pinned once,
	 * so "every pin but its own" is exactly "every pin on another
	 * variable", which is what the bar reproduces.
	 *
	 * Cost: one re-derivation per pinning leaf the shortcut does not
	 * cover. `find_strict_pin` is memoised per atom for the whole call, so
	 * a candidate whose rewritten form is unchanged is a lookup.
	 */
	tref rewrite_atom_excluding(const environment& before, tref conj,
		const trefs& candidates, tref leaf, tref own_key)
	{
		const size_t scratch_from = next_version;
		environment e = before;
		// The frame's constant entries are in every environment of the
		// conjunction (§3), the re-derived one included.
		for (size_t i = before.constants.size(); i < env.constants.size();
			++i) admit_constant(e, env.constants[i].from,
				env.constants[i].to, nullptr);
		for (tref c : candidates) {
			// One conjunct is left out, not every copy of it: a
			// content-equal candidate at another position is still
			// a conjunct of the frame.
			if (c == leaf) continue;
			bool refused = false;
			const tref r = rewrite_under(e, c, &refused);
			if (!refused) admit_into(e, conj, r, nullptr, own_key);
		}
		const tref res = rewrite_under(e, leaf);
		// The scratch versions are never met again.
		for (size_t v = scratch_from + 1; v <= next_version; ++v) {
			prepared.erase(v);
			DBG(prepared_from.erase(v);)
		}
		return res;
	}

	/// The environment `e` prepared as one substitution, once per version
	/// (§3), against the pass's root.
	const typename tau::substitution& prepared_for(const environment& e) {
		auto it = prepared.find(e.version);
		if (it == prepared.end()) {
			it = prepared.emplace(e.version,
				tau::prepare(root, e.changes)).first;
			DBG(prepared_from.emplace(e.version, e.changes);)
		}
		// A prepared environment serves the version it was prepared at.
		DBG(assert(prepared_from.at(e.version) == e.changes);)
		return it->second;
	}

	/// `ref_args` mode: every `bf` argument of a reference below `n`
	/// through `SIMPLIFY_TERM`, changed by a pin or not (§3). `n` is a
	/// `wff_ref` node, or an atom whose terms may hold a `bf_ref`
	/// (`rewrite_under`). Post-order, so a reference nested inside an
	/// argument is finished first.
	tref simplify_reference_arguments(tref n) {
		auto f = [this](tref m) {
			const tau& t = tau::get(m);
			if (!t.is(tau::ref_arg)) return m;
			const tref a = t.first();
			if (!tau::get(a).is(tau::bf)) return m;
			const tref s = simplify_term<node>(a, rg);
			return s == a ? m : tau::get(t.value, s);
		};
		return post_order<node>(n).apply_unique(f);
	}

	// --- the environment ---------------------------------------------------

	const std::optional<pin<node>>& matched(tref atom) {
		if (auto it = pin_memo.find(atom); it != pin_memo.end())
			return it->second;
		std::optional<pin<node>> p = find_strict_pin<node>(atom, X, rg);
		if (!p && admit == pin_admission::weak_too)
			p = find_weak_pin<node>(atom, X, rg);
		return pin_memo.emplace(atom, std::move(p)).first->second;
	}

	/**
	 * @brief §3: admit the pin of `atom`, a member of the conjunction
	 * `conj`, into the environment `e`, if it has one and the cap allows it.
	 *
	 * The environment is EXPLICIT because stage 2's exclusion re-derives
	 * one from scratch: `e` is the live `env` when `rec` is the pass's
	 * `undo` list, and a copy when `rec` is null — a scratch
	 * run records nothing, since nothing has to be undone. `blocked`, when
	 * given, is a substitution key no pin may take: the variable of the
	 * leaf an exclusion is re-deriving without (`rewrite_atom_excluding`
	 * says why).
	 *
	 * @return what the admission did — the pin's index, and whether it
	 *         also REWROTE a range in force — or `nullopt` when nothing
	 *         was admitted.
	 */
	std::optional<admission> admit_into(environment& e, tref conj,
		tref atom, std::vector<undo_record>* rec, tref blocked = nullptr)
	{
		const std::optional<pin<node>> p = matched(atom);
		if (!p) return {};
		const tref key = tau::get(tau::bf, p->var);
		if (blocked && tau::subtree_equals(key, blocked)) return {};
		// A variable already pinned IN FORCE cannot be pinned again:
		// its occurrences are rewritten before they are ever matched.
		// (One only SUSPENDED may be, and the two undo in order.)
		if (e.changes.contains(key)) return {};
		// The new range under the environment in force, so that the
		// environment stays idempotent.
		tref w = p->witness;
		if (!e.changes.empty()) w = simplify_term<node>(
			tau::substitute(w, prepared_for(e),
				resimplify_argument<node>()), rg);
		// THE CAP (§3), per pin: a witness past the factor times its own
		// equation, as it joins or as a later pin rewrites it, refuses
		// the pin, and the match goes on. Precision, never soundness.
		const size_t own = mem_size<node>(term_of<node>(atom, rg));
		if (mem_size<node>(w) > propagate_growth * own) return {};
		const width_guard<node> guard(p->var, w);
		// and the ranges in force rewritten by the new pin, prepared
		// once for all of them.
		subtree_map<node, tref> one;
		one.emplace(key, w);
		std::optional<typename tau::substitution> by_new;
		std::vector<std::pair<size_t, tref>> rewritten;
		for (size_t i = 0; i < e.pins.size(); ++i) {
			const pin_state& ps = e.pins[i];
			// A range whose variable does not occur in the conjunction
			// is never read below it (§3): it stays, and refuses nothing.
			if (!ps.active || !free_in<node>(conj, ps.var)) continue;
			tref r = ps.witness;
			// §3 the width guard, the entry `y ← r` read as an atom: a
			// range it may not rewrite refuses the pin, so that the
			// environment stays idempotent where it is read.
			if (guard.arithmetic && free_in<node>(r, p->var)
				&& (!guard.affine || !width_admitted(
					get_free_vars<node>(r).size()
						+ !free_in<node>(r, ps.var),
					detail::rewritten_width<node>(r, p->var, w)
					+ !free_in<node>(w, ps.var))))
				return {};
			if (!by_new) by_new = tau::prepare(root, one);
			r = tau::substitute(r, *by_new, resimplify_argument<node>());
			if (r == ps.witness) continue;
			r = simplify_term<node>(r, rg);
			if (r == ps.witness) continue;
			if (mem_size<node>(r) > propagate_growth * ps.own) return {};
			rewritten.emplace_back(i, r);
		}
		for (const auto& [i, r] : rewritten) {
			pin_state& ps = e.pins[i];
			if (rec) rec->push_back({ i, false, ps.witness,
				ps.arithmetic, ps.affine });
			const width_guard<node> now(ps.var, r);
			ps.witness = r;
			ps.arithmetic = now.arithmetic;
			ps.affine = now.affine;
			e.changes[ps.key] = r;
		}
		if (rec) rec->push_back({ e.pins.size(), true });
		e.entry[p->var] = e.pins.size();
		e.pins.push_back(pin_state{ p->var, key, w, true, own,
			guard.arithmetic, guard.affine });
		e.changes[key] = w;
		e.version = ++next_version;
		return admission{ e.pins.size() - 1, !rewritten.empty() };
	}

	/// The keys of the constant entry @p c in @p changes, with their values.
	static void put(subtree_map<node, tref>& changes,
		const constant_state& c)
	{
		changes[c.from] = c.to;
		if (c.stored) changes[c.stored] = build_bf_neg<node>(c.to);
	}

	/// The complement constant the term BDD files the constant @p c under
	/// (§1), as a `bf` term, or nullptr when it files @p c as itself.
	static tref stored_complement(tref c) {
		using tbdd = tau_term_bdd<node>;
		if (!tau::get(c).child_is(tau::ba_constant)) return nullptr;
		const typename tbdd::ref r = tbdd::add(tau::trim(c));
		if (!r.inv) return nullptr;
		return tau::get(tau::bf, tbdd::get_var(
			typename tbdd::ref(r.b, false)));
	}

	/**
	 * @brief §3: admit the CONSTANT ENTRY `c2 ← c1` into `e`.
	 *
	 * Every active range and every earlier constant entry's value is
	 * rewritten by it, so the environment stays idempotent where it is
	 * read; a range not read below is rewritten too, which is harmless.
	 * Neither `c1` nor `c2` is a key already: both are read under the
	 * entries in force. `rec` as in `admit_into`.
	 */
	void admit_constant(environment& e, tref c2, tref c1,
		std::vector<undo_record>* rec)
	{
		const constant_state c{ c2, c1, rg == regime::backed
			? stored_complement(c2) : nullptr };
		subtree_map<node, tref> one;
		put(one, c);
		const typename tau::substitution by_new = tau::prepare(root, one);
		for (size_t i = 0; i < e.pins.size(); ++i) {
			pin_state& ps = e.pins[i];
			if (!ps.active) continue;
			tref r = tau::substitute(ps.witness, by_new,
				resimplify_argument<node>());
			if (r == ps.witness) continue;
			r = simplify_term<node>(r, rg);
			if (rec) rec->push_back({ i, false, ps.witness,
				ps.arithmetic, ps.affine });
			const width_guard<node> now(ps.var, r);
			ps.witness = r;
			ps.arithmetic = now.arithmetic;
			ps.affine = now.affine;
			e.changes[ps.key] = r;
		}
		for (size_t i = 0; i < e.constants.size(); ++i) {
			constant_state& k = e.constants[i];
			if (!tau::subtree_equals(k.to, c2)) continue;
			if (rec) rec->push_back({ i, false, k.to, false, true,
				true });
			k.to = c1;
			put(e.changes, k);
		}
		if (rec) rec->push_back({ e.constants.size(), true, nullptr,
			false, true, true });
		e.constants.push_back(c);
		put(e.changes, c);
		e.version = ++next_version;
	}

	void undo_to(size_t mark) {
		while (undo.size() > mark) {
			const undo_record u = undo.back();
			undo.pop_back();
			if (u.constant) {
				if (u.added) {
					const constant_state& c =
						env.constants.back();
					env.changes.erase(c.from);
					if (c.stored) env.changes.erase(c.stored);
					env.constants.pop_back();
					continue;
				}
				env.constants[u.index].to = u.witness;
				put(env.changes, env.constants[u.index]);
				continue;
			}
			if (u.added) {
				if (env.pins.back().active) {
					env.changes.erase(env.pins.back().key);
					env.entry.erase(env.pins.back().var);
				}
				env.pins.pop_back();
				continue;
			}
			env.pins[u.index].witness = u.witness;
			env.pins[u.index].arithmetic = u.arithmetic;
			env.pins[u.index].affine = u.affine;
			if (env.pins[u.index].active)
				env.changes[env.pins[u.index].key] = u.witness;
		}
	}

	// --- the traversal ------------------------------------------------------

	/// The FACT SET the result of @p n rests on besides its lookups (§3):
	/// the active pins whose variable is free in @p n, by variable, then
	/// the constant entries in order. Content, not place, so the same
	/// facts met anywhere give the same number.
	size_t facts_of(tref n) {
		size_t id = 0;
		auto add = [&](tref from, tref to, size_t own) {
			id = sets.add(id, fact{ from, to, own });
		};
		// Whichever is shorter is walked: the free variables of the
		// node, sorted already, or the pins in force.
		const trefs& fv = get_free_vars<node>(n);
		relevant.clear();
		if (fv.size() <= env.entry.size()) {
			for (tref v : fv)
				if (const auto it = env.entry.find(v);
					it != env.entry.end()) relevant.push_back(it->second);
		} else {
			for (const auto& [v, i] : env.entry)
				if (free_in<node>(n, v)) relevant.push_back(i);
			std::ranges::sort(relevant, [this](size_t i, size_t j) {
				return tau::subtree_less(env.pins[i].var,
					env.pins[j].var); });
		}
		for (size_t i : relevant) {
			const pin_state& ps = env.pins[i];
			add(ps.var, ps.witness, ps.own);
		}
		for (const constant_state& c : env.constants) add(c.from, c.to, 0);
		return id;
	}

	/// Does every lookup @p v noted come out the same here?
	bool applies(const variant& v) const {
		for (const lookup& l : v.noted) {
			const auto it = value_of.find(l.term);
			const tref now = it == value_of.end() ? nullptr
				: values[it->second].constant;
			if (!tau::subtree_equals(now, l.constant)) return false;
		}
		return true;
	}

	/// The stored variant of @p m's node that applies here, or null. On a
	/// miss @p m takes the fact set its result is to be stored under.
	const variant* stored(marker& m) {
		const std::pair<tref, size_t> at{ m.orig, m.version };
		if (const auto it = fast.find(at);
			it != fast.end() && applies(variants[it->second]))
				return &variants[it->second];
		const size_t facts = facts_of(m.orig);
		if (const auto it = store.find({ m.orig, facts }); it != store.end())
			for (size_t i : it->second)
				if (applies(variants[i])) {
					fast.insert_or_assign(at, i);
					return &variants[i];
				}
		m.facts = facts;
		return nullptr;
	}

	/// A node whose subtree is not entered: its result is final here.
	tref finish(marker m, tref res) {
		m.kind = leaf_;
		markers.push_back(std::move(m));
		no_descend = true;
		return res;
	}

	tref down(tref n) {
		DBG(assert(!no_descend);)
		const tau& t = tau::get(n);
		marker m{ n, plain, env.version };
		// An operator node (`wff_and`, `wff_neg`, …) carries no state
		// of its own; the traversal rebuilds it from its children.
		if (!t.is(tau::wff)) return markers.push_back(std::move(m)), n;
		if (!frames.empty()) {
			const frame& fr = frames.back();
			if (const auto it = fr.pending.find(n);
				it != fr.pending.end())
			{
				m.reads_frame = true;
				return finish(std::move(m), it->second);
			}
			if (fr.spine.contains(n)) {
				m.kind = spine;
				m.reads_frame = true;
				return markers.push_back(std::move(m)), n;
			}
		}
		if (const variant* hit = stored(m)) {
			// What the stored result looked up from outside, the
			// parent's extent looked up too.
			if (!markers.empty()) markers.back().noted.insert(
				markers.back().noted.end(), hit->noted.begin(),
				hit->noted.end());
			return finish(std::move(m), hit->result);
		}
		if (is_child<node>(n, tau::wff_and)) return open_frame(n, m);
		if (is_child_quantifier<node>(n)) return enter_binder(n, m);
		// Opaque to both passes (§3, §4): a temporal operator and a
		// reference are never entered — the latter except for its
		// arguments in `ref_args` mode.
		if (is_child_temporal_quantifier<node>(n)) return finish(m, n);
		if (is_child<node>(n, tau::wff_ref)) return finish(m,
			ref_args ? simplify_reference_arguments(n) : n);
		if (t.equals_T() || t.equals_F()) return finish(m, n);
		if (is_literal<node>(n)) return finish(m, rewrite_atom(n));
		// `wff_or`, `wff_neg` over a non-atom, a sugar connective: the
		// environment holds throughout, so the traversal descends.
		return markers.push_back(m), n;
	}

	/// The variable the equation side @p s is alone, or nullptr: a bare
	/// variable, or a BDD-backed side that is one decision variable.
	static tref lone_variable(tref s) {
		using th = tau_term_bdd_handle<node>;
		using tbdd = tau_term_bdd<node>;
		const tau& t = tau::get(s);
		if (t.child_is(tau::variable))
			return tau::trim_right_sibling(t.first());
		if (!th::is_bdd_backed(s)) return nullptr;
		const typename tbdd::ref r = th::convert_to_handle(s).get();
		if (tbdd::child(r, true) != tbdd::T
			|| tbdd::child(r, false) != tbdd::F) return nullptr;
		return tbdd::get_var(r);
	}

	/**
	 * @brief §3 the DEPENDENCY ORDER of the equations @p eqs, given in
	 * content order.
	 *
	 * A graph over the equations and the variables the candidates
	 * define: an edge from each definer to its variable, and from the
	 * variable to each equation reading it. Its strongly connected
	 * components are placed once every component with an edge into them
	 * is, the free ones by their content-first equation; the equations of
	 * one component, a cycle no order satisfies, in content order. Linear
	 * in the equations and their reads, but for the heap's logarithm.
	 */
	trefs dependency_order(const trefs& eqs) const {
		const size_t n = eqs.size();
		// Graph node `i < n` is `eqs[i]`; every later one a variable.
		std::vector<std::vector<size_t>> out(n);
		subtree_unordered_map<node, size_t> var_node;
		// The variable each equation defines, when it defines one alone.
		std::vector<tref> sole(n, nullptr);
		auto define = [&](size_t i, tref v) {
			const auto [it, fresh] = var_node.try_emplace(v, out.size());
			if (fresh) out.emplace_back();
			out[i].push_back(it->second);
		};
		for (size_t i = 0; i < n; ++i) {
			if (fv_meets<node>(eqs[i], X)) continue;
			const tau& eq = tau::get(eqs[i])[0];
			const tref l = tau::trim_right_sibling(eq.first());
			const tref r = tau::trim_right_sibling(eq.second());
			tref lv = lone_variable(l), rv = lone_variable(r);
			if (lv && free_in<node>(r, lv)) lv = nullptr;
			if (rv && free_in<node>(l, rv)) rv = nullptr;
			if (lv) define(i, lv);
			if (rv) define(i, rv);
			// Between two lone variables it reads both as well.
			if (!lv != !rv) sole[i] = lv ? lv : rv;
		}
		if (var_node.empty()) return eqs;
		for (size_t i = 0; i < n; ++i)
			for (tref v : get_free_vars<node>(eqs[i])) {
				if (sole[i] && tau::subtree_equals(v, sole[i]))
					continue;
				if (const auto it = var_node.find(v);
					it != var_node.end()) out[it->second].push_back(i);
			}
		// Tarjan's components, iteratively.
		constexpr size_t none = std::numeric_limits<size_t>::max();
		const size_t size = out.size();
		std::vector<size_t> index(size, none), low(size), comp(size);
		std::vector<bool> on_stack(size, false);
		std::vector<size_t> stack;
		std::vector<std::pair<size_t, size_t>> calls;
		size_t counter = 0, comps = 0;
		auto open = [&](size_t v) {
			index[v] = low[v] = counter++;
			stack.push_back(v);
			on_stack[v] = true;
			calls.emplace_back(v, 0);
		};
		for (size_t s = 0; s < size; ++s) {
			if (index[s] != none) continue;
			open(s);
			while (!calls.empty()) {
				const size_t v = calls.back().first;
				if (const size_t k = calls.back().second++;
					k < out[v].size())
				{
					const size_t w = out[v][k];
					if (index[w] == none) open(w);
					else if (on_stack[w])
						low[v] = std::min(low[v], index[w]);
					continue;
				}
				calls.pop_back();
				if (!calls.empty()) {
					const size_t u = calls.back().first;
					low[u] = std::min(low[u], low[v]);
				}
				if (low[v] != index[v]) continue;
				size_t w;
				do {
					w = stack.back();
					stack.pop_back();
					on_stack[w] = false;
					comp[w] = comps;
				} while (w != v);
				++comps;
			}
		}
		std::vector<std::vector<size_t>> members(comps), next(comps);
		std::vector<size_t> pending(comps, 0);
		for (size_t i = 0; i < n; ++i) members[comp[i]].push_back(i);
		for (size_t v = 0; v < size; ++v)
			for (size_t w : out[v])
				if (comp[v] != comp[w]) {
					next[comp[v]].push_back(comp[w]);
					++pending[comp[w]];
				}
		// A component of variables alone places nothing and goes first.
		auto key = [&](size_t c) {
			return members[c].empty() ? 0 : members[c].front() + 1; };
		using entry = std::pair<size_t, size_t>;
		std::priority_queue<entry, std::vector<entry>, std::greater<>> ready;
		for (size_t c = 0; c < comps; ++c)
			if (pending[c] == 0) ready.emplace(key(c), c);
		trefs order;
		order.reserve(n);
		while (!ready.empty()) {
			const size_t c = ready.top().second;
			ready.pop();
			for (size_t i : members[c]) order.push_back(eqs[i]);
			for (size_t d : next[c])
				if (--pending[d] == 0) ready.emplace(key(d), d);
		}
		return order;
	}

	/**
	 * @brief §3: the conjunction is where pins are matched and admitted,
	 * in TWO STAGES, both here, before the traversal descends.
	 *
	 * STAGE 1, MATCH: the X-FREE positive equations, in DEPENDENCY ORDER
	 * (`dependency_order`) —
	 * an X-touching one can never pin (§3's orientation rule), since a
	 * witness is X-free and a substitution cannot remove a block variable.
	 * Each is rewritten by the environment in force so far and admitted
	 * into the live one, so a chained pin joins for the leaves after it
	 * and the environment stays normalised on insert. That first form
	 * exists for the pin test and the COMPARISONS, for which the
	 * X-touching equations are read too, in the same order: a value
	 * equation meets the value in force for its term, from this frame or
	 * an enclosing one, and two constants decide the conjunction `F` or
	 * admit a constant entry here.
	 *
	 * STAGE 2, REWRITE: EVERY positive equation of the frame, X-touching
	 * ones included, rewritten from the ORIGINAL leaf — one substitution
	 * and one `SIMPLIFY_ATOM` per equation — with the leaf's OWN pin left
	 * out. Every OTHER pin applies, so `z = y` under a later `y ↦ a`
	 * becomes `z = a`, which is what the normalised environment already
	 * says. A leaf that admitted nothing takes the final environment as it
	 * stands; one that admitted a pin takes the environment RE-DERIVED
	 * without it (`rewrite_atom_excluding`), the environment that would
	 * exist had that leaf never been a candidate. It keeps its stage-1
	 * form, and needs no re-derivation at all, when nothing joined after
	 * its own step AND its own admission rewrote no range — exactly when
	 * the environment minus its own pin is still the one that form was
	 * computed under.
	 *
	 * The non-equation members are untouched here; the traversal rewrites
	 * them under the environment this leaves behind.
	 */
	tref open_frame(tref n, marker m) {
		frame fr;
		fr.undo_mark = undo.size();
		fr.version_before = env.version;
		fr.values_mark = values.size();
		trefs leaves, inner;
		get_leaves<node>(n, tau::wff_and, leaves, &inner);
		// The inner chain wrappers: `down` must not open a second frame
		// on one, and must not answer it from the store either.
		for (tref s : inner)
			if (tau::get(s).is(tau::wff)) fr.spine.insert(s);
		frames.push_back(std::move(fr));
		m.kind = frame_top;
		markers.push_back(m);
		trefs eqs, candidates;
		for (tref l : leaves)
			if (is_positive_equation<node>(l)) eqs.push_back(l);
		// --- stage 1 -----------------------------------------------
		std::sort(eqs.begin(), eqs.end(), tau::subtree_less);
		eqs = dependency_order(eqs);
		for (tref l : eqs)
			if (!fv_meets<node>(l, X)) candidates.push_back(l);
		// The environment stage 1 starts from: what an exclusion has to
		// re-derive from (the outer pins, this frame's admissions not
		// yet among them). Copied only when there is a candidate.
		const environment before = candidates.empty() ? environment{}
							     : env;
		// What each equation learns, by POSITION like `pending`: an
		// equation spelled at two positions is matched twice, the
		// second time under the pin the first admitted.
		std::unordered_map<tref, matched_leaf> stage1;
		// The constant the side @p s becomes under the entries in force,
		// or nullptr.
		auto becomes = [this](tref s) -> tref {
			const tref r = simplify_term<node>(tau::substitute(s,
				prepared_for(env), resimplify_argument<node>()), rg);
			return literal_key_detail::is_constant_side<node>(r) ? r
				: nullptr;
		};
		for (tref e : eqs) {
			const bool candidate = !fv_meets<node>(e, X);
			bool refused = false;
			const size_t constants_at = env.constants.size();
			const tref first = rewrite_under(env, e, &refused);
			// A leaf that only BECOMES a pin once rewritten joins
			// the environment like any other (§3); one the width
			// guard keeps as it stands is no candidate.
			const std::optional<admission> own = !candidate || refused
				? std::nullopt : admit_into(env, n, first, &undo);
			stage1.emplace(e, matched_leaf{ first, own,
				env.pins.size(), constants_at });
			const tau& ft = tau::get(first);
			// A candidate the pins in force rewrote into an equation
			// of two different constants: its rewrite is the
			// comparison.
			if (candidate && !refused && !env.changes.empty()
				&& (ft.equals_T() || ft.equals_F()))
			{
				const tau& eq = tau::get(e)[0];
				const tref a = becomes(tau::trim_right_sibling(
					eq.first()));
				const tref b = a ? becomes(tau::trim_right_sibling(
					eq.second())) : nullptr;
				if (b && !tau::subtree_equals(a, b)) {
					if (ft.equals_F()) return decided_false(m);
					const bool a_stays = survives(a, b);
					admit_constant(env, a_stays ? b : a,
						a_stays ? a : b, &undo);
				}
				continue;
			}
			// A VALUE EQUATION: a second constant for its term is a
			// comparison with the value in force.
			const auto va = literal_key_detail::constant_atom_of<node>(
				first);
			if (!va || va->shape != literal_key_detail::constant_atom::equal)
				continue;
			const tref t = tau::trim_right_sibling(va->term);
			const tref k = tau::trim_right_sibling(va->constant);
			const auto in_force = value_of.find(t);
			// The one read of a value: noted when answered from
			// outside the conjunction, with what it found.
			if (in_force == value_of.end()
				|| in_force->second < frames.back().values_mark)
					markers.back().noted.push_back({ t,
						in_force == value_of.end() ? nullptr
						: values[in_force->second].constant });
			if (in_force == value_of.end()) {
				set_value(t, k);
				continue;
			}
			// A value an entry admitted since then has replaced.
			tref v = values[in_force->second].constant;
			for (const constant_state& c : env.constants)
				if (tau::subtree_equals(c.from, v)) v = c.to;
			if (tau::subtree_equals(v, k)) continue;
			const bool k_stays = survives(k, v);
			const tref c1 = k_stays ? k : v, c2 = k_stays ? v : k;
			const tref outcome = simplify_atom<node>(
				build_bf_eq<node>(c1, c2), rg);
			if (tau::get(outcome).equals_F()) return decided_false(m);
			if (!tau::get(outcome).equals_T()) continue;
			admit_constant(env, c2, c1, &undo);
			set_value(t, c1);
		}
		// --- stage 2 -----------------------------------------------
		for (tref e : eqs) {
			const auto it = stage1.find(e);
			const std::optional<admission> own =
				it == stage1.end() ? std::nullopt
						   : it->second.own;
			// The shortcut: nothing joined the environment after
			// this leaf's own step, and its own admission left
			// every range in force alone, so the environment minus
			// its own pin IS the one its first form was computed
			// under.
			if (it != stage1.end()
				&& it->second.pins_after == env.pins.size()
				&& it->second.constants_at == env.constants.size()
				&& !(own && own->rewrote_ranges)) {
				frames.back().pending.emplace(e,
					it->second.first);
				continue;
			}
			frames.back().pending.emplace(e, own
				? rewrite_atom_excluding(before, n, candidates, e,
					env.pins[own->index].key)
				: rewrite_atom(e));
		}
		frames.back().own_noted = markers.back().noted.size();
		return n;
	}

	/// §3: of two constants compared equal, does @p a stay? `0` and `1`
	/// always do; between two others the content-first does.
	static bool survives(tref a, tref b) {
		const tau& ta = tau::get(a);
		if (ta.equals_0() || ta.equals_1()) return true;
		const tau& tb = tau::get(b);
		if (tb.equals_0() || tb.equals_1()) return false;
		return tau::subtree_less(a, b);
	}

	/// @p k becomes the value of @p t in the open frame, hiding the one in
	/// force until the frame closes.
	void set_value(tref t, tref k) {
		std::optional<size_t> shadowed;
		if (const auto it = value_of.find(t); it != value_of.end())
			shadowed = it->second;
		value_of[t] = values.size();
		values.push_back({ t, k, shadowed });
	}

	/// The values recorded since @p mark dropped, each restoring the one
	/// it hid.
	void close_values(size_t mark) {
		while (values.size() > mark) {
			const value_state& v = values.back();
			if (v.shadowed) value_of[v.term] = *v.shadowed;
			else value_of.erase(v.term);
			values.pop_back();
		}
	}

	/// §3: a comparison decided the open frame's conjunction `F` before the
	/// traversal descended: the frame closes with `F` as its result.
	tref decided_false(marker m) {
		const frame& fr = frames.back();
		undo_to(fr.undo_mark);
		env.version = fr.version_before;
		close_values(fr.values_mark);
		frames.pop_back();
		// `F` rests on the conjunction's own lookups made so far.
		m.noted = std::move(markers.back().noted);
		markers.pop_back();
		return finish(std::move(m), tau::_F());
	}

	/// §4: `SIMPLIFY` descends into a unit's body, with a pin SUSPENDED
	/// under a binder over its variable or over a variable of its witness,
	/// and a value under a binder over a variable of its term (§3).
	/// `substitute` is applied per atom below this node and cannot see the
	/// binder, so the pass is what keeps the capture out.
	tref enter_binder(tref n, marker m) {
		const tref v = binder_var<node>(n);
		std::vector<size_t> suspended;
		for (size_t i = 0; i < env.pins.size(); ++i) {
			if (!env.pins[i].active) continue;
			if (!tau::subtree_equals(env.pins[i].var, v)
				&& !free_in<node>(env.pins[i].witness, v)) continue;
			env.pins[i].active = false;
			env.changes.erase(env.pins[i].key);
			env.entry.erase(env.pins[i].var);
			suspended.push_back(i);
		}
		std::vector<size_t> held;
		for (const auto& [t, i] : value_of)
			if (free_in<node>(t, v)) held.push_back(i);
		for (size_t i : held) value_of.erase(values[i].term);
		if (!suspended.empty()) env.version = ++next_version;
		suspensions.push_back(std::move(suspended));
		value_suspensions.push_back(std::move(held));
		m.kind = binder_;
		return markers.push_back(std::move(m)), n;
	}

	tref up(tref r) {
		marker m = std::move(markers.back());
		markers.pop_back();
		switch (m.kind) {
		case binder_: {
			for (size_t i : suspensions.back()) {
				env.pins[i].active = true;
				env.changes[env.pins[i].key] = env.pins[i].witness;
				env.entry[env.pins[i].var] = i;
			}
			suspensions.pop_back();
			for (size_t i : value_suspensions.back())
				value_of[values[i].term] = i;
			value_suspensions.pop_back();
			env.version = m.version;
			// Below the binder a value on a term over its variable is
			// out of force, whatever holds outside.
			const tref v = binder_var<node>(m.orig);
			std::erase_if(m.noted, [v](const lookup& l) {
				return free_in<node>(l.term, v); });
			break;
		}
		case frame_top: {
			const frame fr = std::move(frames.back());
			frames.pop_back();
			// What the members found for a term this conjunction gave
			// a value came from it; its own lookups stay.
			m.noted.erase(std::remove_if(m.noted.begin()
				+ static_cast<std::ptrdiff_t>(fr.own_noted),
				m.noted.end(), [&](const lookup& l) {
					const auto it = value_of.find(l.term);
					return it != value_of.end()
						&& it->second >= fr.values_mark;
				}), m.noted.end());
			m.reads_frame = false;
			undo_to(fr.undo_mark);
			env.version = fr.version_before;
			close_values(fr.values_mark);
			break;
		}
		case spine:
		case plain:
		case leaf_: break;
		}
		// One term is noted once: the lists of shared nodes meet again
		// further up, and would otherwise grow with the paths.
		if (m.noted.size() > 1) {
			std::ranges::sort(m.noted, tau::subtree_less, &lookup::term);
			const auto dup = std::ranges::unique(m.noted,
				tau::subtree_equals, &lookup::term);
			m.noted.erase(dup.begin(), dup.end());
		}
		// `r` is stored as `apply` rebuilt it, through the hooks and
		// keeping its nesting: no sorting, no canonical rebuild (§10).
		if (m.facts != unstored && !m.reads_frame) {
			// `up` has restored whatever the node's own descent
			// changed, so the environment is the one `down` saw.
			DBG(assert(m.version == env.version);)
			fast.insert_or_assign({ m.orig, m.version }, variants.size());
			store[{ m.orig, m.facts }].push_back(variants.size());
			variants.push_back({ r, m.noted });
		}
		if (!markers.empty()) {
			marker& parent = markers.back();
			parent.reads_frame = parent.reads_frame || m.reads_frame;
			parent.noted.insert(parent.noted.end(), m.noted.begin(),
				m.noted.end());
		}
		return r;
	}
};

} // namespace detail

template <NodeType node>
tref simplify(tref phi, regime rg, const block& X, bool ref_args,
	pin_admission admit)
{
	DBG(assert(phi != nullptr);)
	// A term input has nothing to propagate — the traversal's continuation
	// predicate stops on it and hands it back — and goes straight to the
	// sweep.
	const tref propagated = detail::propagation<node>(rg, X, ref_args,
		admit).run(phi);
	// A compound guard is a sweep key with its `neg`, like a literal.
	return syntactic_path_simplification_unchanged_negations<node>(
		propagated, [](tref m) { return guard_neg<node>(m); },
		guard_size_max, rg == regime::backed);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_TMPL_H__
