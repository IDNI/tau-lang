// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file terms.tmpl.h
 * @brief Template implementations for terms.h. Included by terms.h. terms.h
 * says what each function means; the comments here say how it is built.
 *
 * Conventions of the BDD library this file rides on (tau_bdd.h):
 *  - the library's universe map `U`, which links a `BDD_ID` node to its BDD,
 *    is keyed by the id that node carries (`key_of`), the same in every
 *    spelling of the `bf` wrapper. `convert_to_tau_node` interns
 *    (tau_bdd.tmpl.h), so one BDD per type is one Tau node.
 *  - a BDD leaf's variable (`get_var`, or `get_var_term` as a `bf` term) is
 *    the TRIMMED Tau node under `bf`, a `bf_neg` node for an inverted leaf.
 *    `add(leaf)` takes the trimmed node and maps `bf_t` / `bf_f` to the
 *    terminals.
 *  - the memoised BDD walks are the library's own (`visit_nodes`,
 *    `map_leaves`, `bdd_cofactor`): recursive over BDD references with a
 *    per-call memo, the shape of its own workers (`bdd_ex`,
 *    `bdd_compose_impl`). Walks over the TAU tree go through `pre_order`
 *    (dag.h, tree.h) instead.
 *  - `build_bdd` collects a functional-quantifier chain whole, puts it
 *    through the chain constructor and slides it to its subscripts' levels
 *    (§1). Nothing here prepares a term for that, and every caller hands it
 *    the term as written.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_TMPL_H__
#include "terms.h"

// `syntactic_path_simplification` (heuristics/) is the sweep the plain
// regime's normalisers and the node test reuse. The heuristics header must be
// included through normal_forms.h, which declares what its body uses before
// the body.
#include "normal_forms.h"
#include "heuristics/normalize_arith.h"
#include "overflow_mode.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>

namespace idni::tau_lang::anti_prenexing {

namespace terms_detail {

template <NodeType node> using tbdd  = tau_term_bdd<node>;
template <NodeType node> using bref  = typename tau_term_bdd<node>::ref;
template <NodeType node> using thandle = term_handle<node>;

#ifdef DEBUG
/// Does @p t carry a `BDD_ID` anywhere -- a stored BDD at the top, or one
/// held under an operator, a functional-quantifier chain or inside a leaf?
/// The check that a term meant to be plain holds no stored BDD.
template <NodeType node>
bool holds_bdd_id(tref t) {
	using tau = tree<node>;
	return tau::get(t).find_top([](tref m) {
		return tau::get(m).is(tau::BDD_ID); }) != nullptr;
}

/// Does @p t, not BDD-backed itself, hold a BDD-backed subterm at a Boolean
/// position, a combination the library's operations should have built?
/// The backed regime's entry check of the two normalisers below.
template <NodeType node>
bool mixes_bdd_id(tref t) {
	if (thandle<node>::is_bdd_backed(t)) return false;
	bool found = false;
	auto check = [&found](tref m) {
		if (!thandle<node>::is_bdd_backed(m)) return true;
		return found = true, false;
	};
	auto up = [](tref) {};
	pre_order<node>(t).search_unique(check,
		while_is_boolean_operation<node>, up);
	return found;
}
#endif // DEBUG

/// What the chain step hands back: the body's BDD quantified over the
/// subscripts it took, and the prefix that STAYS over it, outermost first. An
/// empty `kept` is a chain that resolved whole.
template <NodeType node>
struct chain_result {
	bref<node> b;
	typename tbdd<node>::quants kept;
};

/**
 * @brief THE CHAIN STEP: ONE quantification of the body's BDD @p s by those
 * subscripts of the canonical prefix @p q — outermost first — that the stuck
 * rule (terms.h) takes, one same-kind run at a time (`bdd_quant`).
 * `std::nullopt` says nothing was taken, which leaves the chain as it is.
 */
template <NodeType node>
std::optional<chain_result<node>> resolve_chain(
	const typename tbdd<node>::quants& q, bref<node> s)
{
	using tau = tree<node>;
	DBG(assert(!q.empty() && tbdd<node>::is_ordered(s));)
	// The subscripts no quantification reaches, read off the leaves.
	const trefs& lfv = thandle<node>::get_free_leaf_vars(s.b);
	std::vector<bool> hidden(q.size());
	for (size_t i = 0; i < q.size(); ++i)
		hidden[i] = std::binary_search(lfv.begin(), lfv.end(),
			q[i].first, tau::subtree_less);
	// THE STUCK RULE, innermost first: a hidden subscript opens a stuck run
	// of its kind or joins the open one, a subscript of the open run's kind
	// commutes into it and is taken, and one of the other kind ends the walk
	// with everything outward of it left standing.
	std::vector<bool> taken(q.size(), false);
	bool stuck = false;                        // is a stuck run open,
	quantifier<node> run = tbdd<node>::ex;     // and of which kind
	for (size_t i = q.size(); i-- > 0; ) {
		if (stuck && q[i].second != run) break;
		if (hidden[i]) stuck = true, run = q[i].second;
		else taken[i] = true;
	}
	// Both keep the prefix's own order, outermost first.
	typename tbdd<node>::quants e, kept;
	for (size_t i = 0; i < q.size(); ++i)
		(taken[i] ? e : kept).push_back(q[i]);
	if (e.empty()) return std::nullopt;
	return chain_result<node>{ tbdd<node>::bdd_quant(s, e), std::move(kept) };
}

/**
 * @brief `RESOLVE_FUNCTIONAL_PLAIN`'s worker: @p memo is shared with every
 * recursive call, so a body reached from two chains is resolved once per
 * public call.
 */
template <NodeType node>
tref resolve_plain_chains(tref n, const keep_functional_fn<node>& keep,
	subtree_unordered_map<node, tref>& memo)
{
	using tau = tree<node>;
	n = tau::trim_right_sibling(n);
	if (auto it = memo.find(n); it != memo.end()) return it->second;
	// What this pass produced: a chain `keep` accepted, a chain the stuck
	// rule left standing, and a quantified result. All of them are resolved
	// already — the traversal refuses to enter one, so a kept chain's inner
	// binders are never looked at.
	subtree_unordered_set<node> done;
	auto f = [&](tref m) -> tref {
		const tau& tm = tau::get(m);
		if (!tm.is(tau::bf)) return m;
		if (!tm.child_is(tau::bf_fall) && !tm.child_is(tau::bf_fex))
			return m;    // a chain may still sit deeper: descend
		// THE WHOLE NEST at once, its BODY resolved first — what comes
		// before this chain is what is NESTED inside it, never an
		// adjacent binder.
		auto [q0, b0] = strip_chain<node>(m);
		tref c = tbdd<node>::build_functional_quantifiers(q0,
			resolve_plain_chains<node>(b0, keep, memo));
		// Canonical now: a degenerate or shadowed subscript is gone,
		// each run is in content order, an adjoining run of the body is
		// merged in, and a closed plain chain is already folded. `keep`
		// sees that chain NODE, ONCE — prefix and body come off it with
		// `strip_chain` (§3) — and its yes keeps the whole chain.
		auto [q, body] = strip_chain<node>(c);
		if (q.empty()) return done.insert(c), c;
		if (keep(c)) return done.insert(c), c;
		// The body under the global order: nothing is BDD-backed here,
		// so there is nothing to spell out first. A chain of the body
		// that survived is SLID by the build below the outer
		// subscripts' levels, where their quantification crosses it. A
		// build that does not BRANCH has every subscript in a leaf and
		// settles the chain as it is.
		bref<node> b = tbdd<node>::build_bdd(body);
		if (tbdd<node>::leaf(b)) return done.insert(c), c;
		auto r = resolve_chain<node>(q, b);
		if (!r) return done.insert(c), c;
		// PLAIN again before the pass moves on: phase 1 is the plain
		// regime.
		tref e = tbdd<node>::to_tau_term(r->b, find_ba_type<node>(body));
		tref res = tbdd<node>::build_functional_quantifiers(r->kept, e);
		return done.insert(res), res;
	};
	auto visit = [&done](tref m) { return !done.contains(m); };
	tref r = pre_order<node>(n).apply_unique(f, visit);
	memo.emplace(n, r);
	return r;
}

/// A BDD leaf as the node test reads it, its inverter aside: a product or
/// complement of leaves that is no leaf of constants, a BA constant, a LEAF
/// OF CONSTANTS (§3: BA constants alone under product and complement, at any
/// depth), or a single anything else.
enum class leaf_kind : unsigned char { compound, constant, of_constants,
	atomic };

/// The kind of the leaf whose `bf` term, as `get_var_term` spells it, is
/// @p leaf.
template <NodeType node>
leaf_kind kind_of_leaf(tref leaf) {
	using tau = tree<node>;
	const tau& u = tau::get(leaf);
	const tau& own = u.child_is(tau::bf_neg)
		? tau::get(tau::trim2(leaf))[0] : u[0];
	if (own.is_ba_constant()) return leaf_kind::constant;
	if (!own.is(tau::bf_and)) return leaf_kind::atomic;
	auto mixed = [](tref m) {
		const tau& x = tau::get(m);
		return !x.is(tau::bf) && !x.is(tau::bf_and) && !x.is(tau::bf_neg)
			&& !x.is_ba_constant();
	};
	return own.find_top(mixed) == nullptr ? leaf_kind::of_constants
		: leaf_kind::compound;
}

/// A BDD reference as a test reads it: `cls` is `node_question::zero` or
/// `one` for `0` and `1`, `constant` for the one BA constant `value`, else 0.
template <NodeType node>
struct constant_reading {
	unsigned char cls = 0;
	std::optional<typename node::constant> value;
};

/// @p t with `fuse_constants` (§3) applied and each operator over constants
/// alone computed. The engine works after the widening pass, so every node
/// computes at the width of its type and a fold that waits for the pass is
/// exact here (`settled_widths_scope`).
template <NodeType node>
tref evaluated(tref t) {
	const settled_widths_scope settled;
	const bool held = pack_widening_active<node>();
	// A complement above a merge is pushed by the next round.
	for (tref last = nullptr; t != last;)
		last = t, t = fuse_constants<node>(
			held ? tree<node>::reget(t) : t);
	return t;
}

/// @p x read as reached: a terminal as itself, a constant leaf as its
/// constant, complemented under the inverter, and a leaf of constants as its
/// term `evaluated`; the leaf in the BDD stays.
template <NodeType node>
constant_reading<node> read_constant(bref<node> x) {
	using tau = tree<node>;
	using bdd = tbdd<node>;
	constant_reading<node> v;
	if (x == bdd::F || x == bdd::T) {
		v.cls = x == bdd::F ? node_question::zero : node_question::one;
		return v;
	}
	if (!bdd::leaf(x)) return v;
	const tref leaf = bdd::get_var_term(x);
	switch (kind_of_leaf<node>(leaf)) {
	case leaf_kind::constant: {
		const tau& u = tau::get(leaf);
		if (u.child_is(tau::bf_neg)) v.value.emplace(
			~tau::get(tau::trim2(leaf))[0].get_ba_constant());
		else v.value.emplace(u[0].get_ba_constant());
		v.cls = node_question::constant;
		return v;
	}
	case leaf_kind::of_constants: {
		const tau& e = tau::get(evaluated<node>(leaf));
		if (e.equals_0()) v.cls = node_question::zero;
		else if (e.equals_1()) v.cls = node_question::one;
		else if (e.child_is(tau::ba_constant)) {
			v.value.emplace(e[0].get_ba_constant());
			v.cls = node_question::constant;
		}
		return v;
	}
	default: return v;
	}
}

/// The node-test class of the BDD @p r (`node_question`): a terminal, a
/// constant leaf or a leaf of constants as its BA decides the constant read
/// zero or nonzero, or none.
template <NodeType node>
unsigned char class_of(bref<node> r) {
	const constant_reading<node> v = read_constant<node>(r);
	if (v.cls != node_question::constant) return v.cls;
	// A failed decision reads as undecided, as the construction hooks read it.
	const auto z = node::ba::is_zero(*v.value);
	if (!z.has_value()) return 0;
	return z.value() ? node_question::zero : node_question::constant;
}

/// OPEN for @p asked: every leaf compound or one same asked value, terminals
/// and leaves of constants (as `class_of` reads them) included, and one at
/// least compound. `visit_nodes` skips a node met again under the other
/// inverter, which can only open a test needlessly.
template <NodeType node>
bool is_open(bref<node> r, unsigned char asked) {
	using bdd = tbdd<node>;
	bool compound = false;
	std::optional<bref<node>> value;
	auto meet = [&](bref<node> v) {
		if (value && *value != v) return false;
		if ((class_of<node>(v) & asked) == 0) return false;
		return value = v, true;
	};
	auto at_node = [&](bref<node> x, bool is_leaf) {
		if (!is_leaf) {
			for (bref<node> c : { bdd::child(x, true), bdd::child(x, false) })
				if ((c == bdd::T || c == bdd::F) && !meet(c))
					return false;
			return true;
		}
		switch (kind_of_leaf<node>(bdd::get_var_term(x))) {
		case leaf_kind::compound: return compound = true, true;
		case leaf_kind::constant:
		case leaf_kind::of_constants: return meet(x);
		default: return false;
		}
	};
	return bdd::visit_nodes(r, at_node) && compound;
}

/// @p r with its compound leaves alone through the path sweep, which keeps
/// its own root memo, and the BDD rebuilt through the leaf product, so leaves
/// that became equal merge.
template <NodeType node>
bref<node> swept(bref<node> r) {
	auto sweep = [](tref leaf) {
		return kind_of_leaf<node>(leaf) == leaf_kind::compound
			? syntactic_path_simplification<node>(leaf) : leaf;
	};
	const bref<node> s = tbdd<node>::map_leaves(r, sweep);
	DBG(assert(tbdd<node>::is_ordered(s));)
	return s;
}

/// The term @p t's BDD: its own when it is BDD-backed, else built.
template <NodeType node>
bref<node> bdd_of(tref t) {
	return thandle<node>::is_bdd_backed(t)
		? thandle<node>::convert_to_handle(t).get()
		: tbdd<node>::build_bdd(t);
}

/// What the NONZERO pass reads off a BDD (`node_answer`'s class and atom).
struct leaf_bounds {
	bool nonzero = false;
	tref atom = nullptr;
};

/// §3 the NONZERO pass over @p r (terms.h, `node_test`). Each leaf is read
/// by `read_constant`, and the meet and the join are the algebra's own on
/// the constants read; no BDD leaf is built for them.
template <NodeType node>
leaf_bounds nonzero_pass(bref<node> r, size_t type, size_t width) {
	using bdd = tbdd<node>;
	// The points of a type that is no Boolean algebra have no meet.
	if (pack_type_is_non_aba_omcat<node>(type)) return {};
	// The running meet and join, empty while they are the neutral `1` and
	// `0`; emplaced, as a BA constant need not be assignable.
	std::optional<typename node::constant> meet, join;
	bool meet_zero = false;
	// The join's digits while it is asked for and holds at most one atom.
	std::optional<std::string> jbits;
	if (width >= 2) jbits.emplace(width, '0');
	// False ends the pass with no answer.
	auto fold = [&](bref<node> x) {
		const constant_reading<node> v = read_constant<node>(x);
		if (v.cls == node_question::zero) meet_zero = true;
		// `1` makes the join all ones, at least two atoms at width ≥ 2.
		else if (v.cls == node_question::one) jbits.reset();
		else if (v.cls != node_question::constant) return false;
		else {
			if (!meet_zero) {
				if (meet) meet.emplace(*meet & *v.value);
				else meet.emplace(*v.value);
				// Syntactic alone: the semantic test runs once, at the end.
				meet_zero = node::ba::is_syntactic_zero(*meet);
			}
			if (jbits) {
				if (join) join.emplace(*join | *v.value);
				else join.emplace(*v.value);
				jbits = pack_modular_bits<node>(type,
					build_bf_ba_constant<node>(*join, type));
				if (jbits && std::ranges::count(*jbits, '1') > 1)
					jbits.reset();
			}
		}
		return !meet_zero || jbits.has_value();
	};
	// `visit_nodes` visits a node once, under the inverter it is first reached
	// by. A node also reached under the other one has a leaf below met as
	// itself and as its complement, so the meet is 0 and the join 1: stop.
	std::unordered_map<tref, bool> inverted;
	auto at_node = [&](bref<node> x, bool is_leaf) {
		if (is_leaf) return fold(x);
		for (bref<node> c : { bdd::child(x, true), bdd::child(x, false) }) {
			if (c == bdd::T || c == bdd::F) {
				if (!fold(c)) return false;
			} else if (const auto [it, fresh] = inverted.try_emplace(c.b,
				c.inv); !fresh && it->second != c.inv) return false;
		}
		return true;
	};
	if (r == bdd::T || r == bdd::F) fold(r);
	else if (!bdd::visit_nodes(r, at_node)) return {};
	leaf_bounds b;
	// An undecided answer reads as not nonzero, as `class_of` reads it.
	if (!meet_zero && meet) {
		const auto z = node::ba::is_zero(*meet);
		b.nonzero = z.has_value() && !z.value();
	} else b.nonzero = !meet_zero;
	if (jbits && std::ranges::count(*jbits, '1') == 1)
		b.atom = pack_modular_constant<node>(type, *jbits);
	return b;
}

/// Refutes the cofactor check and the strict pin on 64 content-derived
/// assignments at once: the hooks and `SIMPLIFY_TERM` use Boolean identities
/// only. A skeleton node the hooks interpret is refused.
template <NodeType node>
struct cofactor_refuter {
	explicit cofactor_refuter(tref t) {
		index_t at;
		root = walk(t, at);
		if (ok) w0.resize(steps.size()), w1.resize(steps.size());
	}

	/// Do `t[key←0]` and `t[key←1]` differ under one of the 64 assignments?
	/// `false` decides nothing.
	bool differ(tref key) {
		if (!ok) return false;
		evaluate(key);
		return w0[root] != w1[root];
	}

	/// Are `t[key←0]` and `t[key←1]` complements under all 64 assignments?
	/// `true` decides nothing.
	bool complementary(tref key) {
		if (!ok) return true;
		evaluate(key);
		return w0[root] == ~w1[root];
	}

private:
	enum class op : unsigned char { leaf, conj, disj, sum, neg };
	// A leaf's `n` is set on a variable alone, the only leaf a key can be.
	struct step { op o; uint32_t a, b; uint64_t w; tref n; };
	// The step of each `bf` node met so far.
	using index_t = subtree_unordered_map<node, uint32_t>;
	std::vector<step> steps;
	std::vector<uint64_t> w0, w1;
	uint32_t root = 0;
	bool ok = true;

	/// Fills `w0` and `w1` with every step's words under `key ← 0` and
	/// `key ← 1`.
	void evaluate(tref key) {
		using tau = tree<node>;
		const tau& k = tau::get(key);
		for (size_t i = 0; i < steps.size(); ++i) {
			const step& s = steps[i];
			switch (s.o) {
			case op::leaf:
				// The substitution's own occurrence test.
				if (s.n != nullptr && tau::get(s.n) == k)
					w0[i] = 0, w1[i] = ~uint64_t{0};
				else w0[i] = w1[i] = s.w;
				break;
			case op::conj: w0[i] = w0[s.a] & w0[s.b],
				w1[i] = w1[s.a] & w1[s.b]; break;
			case op::disj: w0[i] = w0[s.a] | w0[s.b],
				w1[i] = w1[s.a] | w1[s.b]; break;
			case op::sum: w0[i] = w0[s.a] ^ w0[s.b],
				w1[i] = w1[s.a] ^ w1[s.b]; break;
			case op::neg: w0[i] = ~w0[s.a], w1[i] = ~w1[s.a]; break;
			}
		}
	}

	// splitmix64's finaliser: the node hash alone spreads too few of its bits
	// to make 64 independent assignments. Taken from the atom under its `bf`.
	static uint64_t word(tref atom) {
		uint64_t z = hash_lcrs_tref<node>{}(atom);
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
		return z ^ (z >> 31);
	}

	/// Appends the steps of the term @p t and returns the step of `t`.
	uint32_t walk(tref t, index_t& at) {
		using tau = tree<node>;
		auto index = [&at](tref n) { return at.find(n)->second; };
		auto admit = [](tref n) {
			const tau& tn = tau::get(n);
			return tn.is(tau::bf) || tn.is(tau::bf_and)
				|| tn.is(tau::bf_or) || tn.is(tau::bf_xor)
				|| tn.is(tau::bf_neg);
		};
		auto visit = [this](tref n) {
			if (!ok) return false;
			const tau& tn = tau::get(n);
			if (!tn.is(tau::bf)) return true;
			switch (tau::get(tn.first()).get_type()) {
			case tau::bf_and: case tau::bf_or: case tau::bf_xor:
			case tau::bf_neg: case tau::variable: case tau::bf_ref:
			case tau::bf_t: case tau::bf_f:
				return true;
			default: return ok = false;
			}
		};
		auto up = [&](tref n) {
			const tau& tn = tau::get(n);
			if (!ok || !tn.is(tau::bf)) return;
			const tref ch = tn.first();
			const tau& c = tau::get(ch);
			step s{ op::leaf, 0, 0, 0, nullptr };
			switch (c.get_type()) {
			case tau::bf_and: s = { op::conj, index(c.first()),
				index(c.second()), 0, nullptr }; break;
			case tau::bf_or: s = { op::disj, index(c.first()),
				index(c.second()), 0, nullptr }; break;
			case tau::bf_xor: s = { op::sum, index(c.first()),
				index(c.second()), 0, nullptr }; break;
			case tau::bf_neg: s = { op::neg, index(c.first()), 0, 0,
				nullptr }; break;
			case tau::bf_t: s.w = ~uint64_t{0}; break;
			case tau::bf_f: break;
			case tau::variable: s.n = n, s.w = word(ch); break;
			default: s.w = word(ch);                  // a reference
			}
			if (at.try_emplace(n, static_cast<uint32_t>(
				steps.size())).second) steps.push_back(s);
		};
		pre_order<node>(t).search_unique(visit, admit, up);
		return ok ? index(t) : 0;
	}
};

/// §3 `SIMPLIFY_TERM`'s fourth law, the COFACTOR CHECK of the plain regime
/// (terms.h says what it means). The variables are read off the term handed
/// in and then tried ON THE RUNNING term, so the ones after a replacement are
/// tried on the smaller term. Equal cofactors, a constant included, make
/// `t ← f₀`, which covers being `0` under both bits, being `1` under both,
/// and not depending on `y` at all.
template <NodeType node>
tref cofactor_check(tref t) {
	using tau = tree<node>;
	// Copied rather than held: the walks below write to the cache this
	// list comes from.
	const trefs vars = get_free_vars<node>(t);
	// Built for the running term at its first candidate variable.
	std::optional<cofactor_refuter<node>> refuter;
	for (tref y : vars) {
		const tref key = tau::get(tau::bf, y);
		if (!refuter) refuter.emplace(t);
		if (refuter->differ(key)) continue;
		const size_t ba = find_ba_type<node>(y);
		const tref f0 = tau::get(t).substitute(key, _0<node>(ba),
			identity, while_is_boolean_operation<node>);
		const tref f1 = tau::get(t).substitute(key, _1<node>(ba),
			identity, while_is_boolean_operation<node>);
		if (f0 != f1) continue;
		if (f0 != t) refuter.reset();
		t = f0;
		if (tau::get(t).equals_0() || tau::get(t).equals_1()) break;
	}
	return t;
}

/// The atom under one optional `¬`, and whether there was one.
template <NodeType node>
std::pair<tref, bool> unwrap_neg(tref a) {
	using tau = tree<node>;
	if (tau::get(a).child_is(tau::wff_neg))
		return { tau::trim_right_sibling(tau::get(a)[0].first()), true };
	return { a, false };
}

/// `simplify_term` in the plain regime, the Boolean simplifier of the
/// arithmetic spelling.
template <NodeType node>
tref simplify_plain(tref t) { return simplify_term<node>(t, regime::plain); }

/// The `normalize_arith_memo` lookup in the shape `normalize_arith` asks.
template <NodeType node>
struct normalize_arith_table {
	tref operator()(tref t, const auto& compute) const {
		return memoised<node, table::normalize_arith_memo>(t, compute);
	}
};

/// The lone-term spelling of @p t, read fused on an arithmetic type (§3);
/// `simplify_term` alone on exact arithmetic of width at least 2, while the
/// operators of width 1 are Boolean ones in every mode.
/// The memo is keyed by @p t as written, so a hit skips the fuse too.
template <NodeType node>
tref spelled(tref t) {
	using tau = tree<node>;
	t = tau::trim_right_sibling(t);
	const size_t type = tau::get(t).get_ba_type();
	if (!pack_type_has_arith_ops<node>(type))
		return memoised<node, table::normalize_arith_memo>(t, [t] {
			return normalize_arith<node>(t, simplify_plain<node>); });
	const bool exact = is_exact_arithmetic<node>(t);
	// Not through the memo: it holds the modular form of an exact term,
	// which the decision of an equation reads (`normalize_arith_table`).
	if (exact && pack_modular_width<node>(type) >= 2)
		return simplify_plain<node>(evaluated<node>(t));
	return memoised<node, table::normalize_arith_memo>(t, [t, exact] {
		return normalize_arith<node>(exact ? evaluated<node>(t)
			: fused<node>(t), simplify_plain<node>);
	});
}

/// The `bf` term of the BDD leaf @p leaf, its inverter aside, when its
/// operator is arithmetic or a cast; nullptr otherwise.
template <NodeType node>
tref arithmetic_leaf(tref leaf) {
	using tau = tree<node>;
	const tau& u = tau::get(leaf);
	const tref own = u.child_is(tau::bf_neg) ? u[0].first() : leaf;
	const tref o = tau::get(own).first();
	const tau& op = tau::get(o);
	// The bitwise negated operators are Boolean to the spelling.
	if (!is_non_boolean_term<node>(o) || op.is(tau::bf_nand)
		|| op.is(tau::bf_nor) || op.is(tau::bf_xnor)) return nullptr;
	return own;
}

#ifdef DEBUG
/// Does the side @p t hold a leaf whose operator is arithmetic, a cast
/// aside?
template <NodeType node>
bool has_arithmetic_operator_leaf(tref t) {
	const bref<node> b = bdd_of<node>(t);
	if (b == tbdd<node>::T || b == tbdd<node>::F) return false;
	auto at_node = [](bref<node> x, bool leaf) {
		if (!leaf) return true;
		const tref own = arithmetic_leaf<node>(tbdd<node>::get_var_term(x));
		return own == nullptr
			|| tree<node>::get(own).child_is(tree<node>::bf_cast);
	};
	return !tbdd<node>::visit_nodes(b, at_node);
}
#endif // DEBUG

/// The side @p t of the backed regime with each arithmetic leaf spelled and
/// the BDD rebuilt over the spelled leaves, as an open node test rebuilds;
/// stored whenever that BDD branches.
template <NodeType node>
tref spell_arithmetic_leaves(tref t, size_t type) {
	const bref<node> b = bdd_of<node>(t);
	auto spell = [](tref leaf) {
		const tref own = arithmetic_leaf<node>(leaf);
		if (own == nullptr) return leaf;
		const tref s = spelled<node>(own);
		if (s == own) return leaf;
		// An inverted leaf keeps its inverter: the complement bridge would
		// spell it apart from the leaf it inverts.
		return own == leaf ? s : build_bf_neg<node>(s);
	};
	const bref<node> m = tbdd<node>::map_leaves(b, spell);
	DBG(assert(tbdd<node>::is_ordered(m));)
	// A plain side a rewrite folded to a branching term is stored here.
	if (m == b && (thandle<node>::is_bdd_backed(t) || tbdd<node>::leaf(m)))
		return t;
	return thandle<node>::convert_to_tau_node_or_term(thandle<node>(m), type);
}

/// §3 SIMPLIFY_ATOM's ARITHMETIC SPELLING of @p atom, with the sides @p l
/// and @p r, of a type of modular width @p width at least 2: the atom it
/// becomes, `T` or `F`, possibly under one `¬`.
template <NodeType node>
tref arithmetic_spelling(tref atom, tref l, tref r, size_t type,
	size_t width, regime rg)
{
	using tau = tree<node>;
	const tau& t = tau::get(atom);
	auto rebuilt = [&](tref lhs, tref rhs) {
		if (lhs == l && rhs == r) return atom;
		return tau::get(tau::wff, tau::get(t[0].value.nt, lhs, rhs));
	};
	auto equation_sides = [&](tref lhs, tref rhs) -> arith_equation {
		if (rg == regime::backed)
			return { spell_arithmetic_leaves<node>(lhs, type),
				spell_arithmetic_leaves<node>(rhs, type),
				std::nullopt };
		// No memo spans an equation, so its sides are fused here (§3).
		arith_equation e = normalize_arith_equation<node>(
			fused<node>(lhs), fused<node>(rhs),
			simplify_plain<node>, normalize_arith_table<node>{});
		if (!is_exact_arithmetic<node>(lhs)
			&& !is_exact_arithmetic<node>(rhs)) return e;
		// The form of an exact equation decides it and spells nothing: a
		// pinned variable goes left only when no arithmetic is left.
		e.lhs = spelled<node>(lhs), e.rhs = spelled<node>(rhs);
		const auto p = pinned_side_first<node>(e.lhs, e.rhs);
		if (p && !holds_arithmetic<node>(e.lhs)
			&& !holds_arithmetic<node>(e.rhs))
				std::tie(e.lhs, e.rhs) = *p;
		return e;
	};
	const bool eq = t.child_is(tau::bf_eq);
	if (eq || t.child_is(tau::bf_neq)) {
		const arith_equation e = equation_sides(l, r);
		if (e.holds) return *e.holds == eq ? tau::_T() : tau::_F();
		return rebuilt(e.lhs, e.rhs);
	}
	if (!t.child_is(tau::bf_lt))
		return rebuilt(spelled<node>(l), spelled<node>(r));
	auto value = [type](tref s) -> std::optional<modular_word> {
		const auto bits = pack_modular_bits<node>(type, s);
		if (!bits) return std::nullopt;
		return modular_word::from_bits(*bits);
	};
	auto constant = [type](const modular_word& c) {
		return pack_modular_constant<node>(type, c.to_bits()); };
	const modular_word one(width, 1), top = -one;
	// An equation made here is spelled from the side as written, so that
	// `t < 1` and `t = 0` spell alike; the backed regime backs it first.
	auto equation = [&](tref s, tref c) -> tref {
		const arith_equation e = equation_sides(rg == regime::backed
			? thandle<node>::convert_to_tau_node_or_term(s) : s, c);
		if (e.holds) return *e.holds ? tau::_T() : tau::_F();
		return build_bf_eq<node>(e.lhs, e.rhs);
	};
	// The range `[k, k ⊞ b ⊟ 1]` of the spelled side @p s2 when it is
	// `u % b`, `(u % b) ⊞ k` or `(u % b) ⊟ (2ⁿ − k)`, `b` a nonzero
	// constant, and the range does not wrap; nullopt otherwise.
	auto remainder_range = [&](tref s2)
		-> std::optional<std::pair<modular_word, modular_word>>
	{
		const tau& v = tau::get(s2);
		const bool plus = v.child_is(tau::bf_add);
		tref a = s2;
		modular_word lo(width);
		if (plus || v.child_is(tau::bf_sub)) {
			const auto o = value(v[0].second());
			if (!o) return std::nullopt;
			a = v[0].first();
			lo = plus ? *o : -*o;
		}
		const tau& m = tau::get(a);
		if (!m.child_is(tau::bf_mod)) return std::nullopt;
		const auto b = value(m[0].second());
		if (!b || b->is_zero()) return std::nullopt;
		modular_word hi = lo + *b - one;
		if (hi < lo) return std::nullopt;
		return std::pair{ std::move(lo), std::move(hi) };
	};
	// REMAINDER RANGE, then BOUNDARY, on `s < c`, @p s2 the spelling of @p s
	// and @p k that of the nonzero constant `c`; nullptr when neither
	// decides or respells.
	auto bounded = [&](tref s, tref s2, const modular_word& c, tref k)
		-> tref
	{
		// Values are unsigned and `u % b ≤ b − 1`. The range goes before
		// BOUNDARY, whose equations near the ends it could no longer read.
		if (const auto range = remainder_range(s2)) {
			if (range->second < c) return tau::_T();
			if (c <= range->first) return tau::_F();
		}
		if (c == one) return equation(s, constant(modular_word(width)));
		if (c == top) return build_wff_neg<node>(equation(s, k));
		return nullptr;
	};
	const tref r2 = spelled<node>(r);
	if (const auto cr = value(r2)) {
		// BOUNDARY: `s < 0` is `F`, before any spelling.
		if (cr->is_zero()) return tau::_F();
		const tref l2 = spelled<node>(l);
		const tref b = bounded(l, l2, *cr, r2);
		return b ? b : rebuilt(l2, r2);
	}
	const tref l2 = spelled<node>(l);
	// CONSTANT RIGHT: `c < s` is `¬(s < c ⊞ 1)`, `c ⊞ 1` nonzero.
	if (const auto cl = value(l2)) {
		if (*cl == top) return tau::_F();
		const modular_word c = *cl + one;
		const tref k = constant(c);
		const tref b = bounded(r, r2, c, k);
		return build_wff_neg<node>(b ? b : build_bf_lt<node>(r2, k));
	}
	return rebuilt(l2, r2);
}

} // namespace terms_detail

// --- exact arithmetic --------------------------------------------------------------

template <NodeType node>
bool is_exact_mode() {
	return arith_overflow_off || pack_widening_active<node>();
}

template <NodeType node>
bool holds_arithmetic(tref t) {
	return cached_find_top<node>(t, [](tref n) {
		return tree<node>::get(n).is_term()
			&& is_non_boolean_term<node>(n); });
}

template <NodeType node>
tref fused(tref t) {
	using tau = tree<node>;
	auto is_reference = [](tref n) {
		return tree<node>::get(n).child_is(tau::wff_ref); };
	auto settled = [](tref n) {
		const settled_widths_scope widths;
		return fuse_constants<node>(n);
	};
	if (!pack_widening_active<node>()
		|| !cached_find_top<node>(t, is_reference)) return settled(t);
	auto apart = [&](tref n) {
		if (is_reference(n)) return fuse_constants<node>(n);
		return tau::get(n).is(tau::bf) || is_atomic_fm<node>(n)
			? settled(n) : n;
	};
	// A term, a comparison and a reference are finished at their roots.
	auto outside = [&](tref, tref parent) {
		return parent == nullptr || (!tau::get(parent).is(tau::bf)
			&& !is_atomic_fm<node>(parent) && !is_reference(parent));
	};
	return pre_order<node>(t).apply_unique(apart, outside);
}

template <NodeType node>
bool is_exact_arithmetic(tref t) {
	return is_exact_mode<node>() || cached_find_top<node>(t,
		[](tref n) { return is_exact_node<node>(n); });
}

// --- the representation boundary (PREPARE_TERMS) ---------------------------------

template <NodeType node>
tref prepare_terms(tref phi) {
	using tau = tree<node>;
	using namespace terms_detail;
	// Memoised per term: one side may sit in several equations.
	subtree_unordered_map<node, tref> term_memo;
	auto prep = [&](tref t) -> tref {
		if (thandle<node>::is_bdd_backed(t)) { // already prepared: idempotent
			DBG(assert(tbdd<node>::is_ordered(
				thandle<node>::convert_to_handle(t).get()));)
			return t;
		}
		if (get_free_vars<node>(t).empty()) return t;
		if (auto it = term_memo.find(t); it != term_memo.end())
			return it->second;
		return term_memo.emplace(t,
			thandle<node>::convert_to_tau_node_or_term(t)).first->second;
	};
	// Equations only: an order atom is never cofactored and is consumed
	// plain by the solver path or the finite sweep, so it is left as
	// written.
	auto f = [&](tref n) -> tref {
		const tau& tn = tau::get(n);
		if (!tn.is(tau::wff) || !tn.child_is(tau::bf_eq)) return n;
		tref l = tn[0].first();
		tref r = tn[0].second();
		tref l2 = prep(l), r2 = prep(r);
		if (l2 == l && r2 == r) return n;
		return build_bf_eq<node>(l2, r2);
	};
	// Converted atoms sort differently, so every chain TOP is re-joined.
	// `up` fires per occurrence with the parent, which tells a spine node
	// from a top; the memo keeps one join per node.
	subtree_unordered_map<node, tref> chain_memo;
	auto up = [&chain_memo](tref n, tref parent) -> tref {
		const tau& tn = tau::get(n);
		const bool conj = tn.child_is(tau::wff_and);
		if ((!conj && !tn.child_is(tau::wff_or))
			|| is_spine<node>(n, parent)) return n;
		if (auto it = chain_memo.find(n); it != chain_memo.end())
			return it->second;
		const tref r = conj ? canonical_and<node>(members<node>(n))
			: canonical_or<node>(members<node>(n));
		return chain_memo.emplace(n, r).first->second;
	};
	// `while_is_formula` enters binders and temporal operators and stops at
	// a term, which leaves reference arguments plain.
	const tref res = pre_order<node>(phi).apply_unique(f,
		while_is_formula<node>, up);
	// Every equation, wherever it sits, has each side backed or not
	// branching.
	DBG(assert(tau::get(res).find_top([](tref n) {
		const tau& tn = tau::get(n);
		if (!tn.is(tau::bf_eq)) return false;
		auto settled = [](tref s) {
			return thandle<node>::is_bdd_backed(s)
				|| tbdd<node>::leaf(tbdd<node>::build_bdd(s));
		};
		return !settled(tn.first()) || !settled(tn.second());
	}) == nullptr);)
	return res;
}

// --- cofactors and quantification -----------------------------------------------

template <NodeType node>
tref cofactor(tref f, tref x, bool bit) {
	using namespace terms_detail;
	if (!thandle<node>::is_bdd_backed(f)) return f; // no decision variables
	DBG(assert(tree<node>::get(x).is(tree<node>::variable));)
	bref<node> r = thandle<node>::convert_to_handle(f).get();
	DBG(assert(tbdd<node>::is_ordered(r));)
	return thandle<node>::convert_to_tau_node_or_term(
		thandle<node>(tbdd<node>::bdd_cofactor(r, x, bit)),
		find_ba_type<node>(f));
}

template <NodeType node>
tref quantify_over(quantifier<node> kind, tref f, const block& X) {
	using namespace terms_detail;
	if (!thandle<node>::is_bdd_backed(f) || X.empty()) return f;
	bref<node> r = thandle<node>::convert_to_handle(f).get();
	DBG(assert(tbdd<node>::is_ordered(r));)
	trefs v(X.begin(), X.end());
	bref<node> q = kind == tbdd<node>::all
		? tbdd<node>::bdd_all(r, std::move(v))
		: tbdd<node>::bdd_ex(r, v);
	return thandle<node>::convert_to_tau_node_or_term(thandle<node>(q),
		find_ba_type<node>(f));
}

template <NodeType node>
bool carries_functional_quantifier(tref f) {
	using tau = tree<node>;
	using namespace terms_detail;
	auto has_fq = [](tref t) {
		return tau::get(t).find_top(
			(bool(*)(tref)) is_functional_quantifier<node>) != nullptr;
	};
	if (!thandle<node>::is_bdd_backed(f)) return has_fq(f);
	auto at_node = [&](bref<node> x, bool leaf) {
		return !(leaf && has_fq(tbdd<node>::get_var_term(x)));
	};
	return !tbdd<node>::visit_nodes(
		thandle<node>::convert_to_handle(f).get(), at_node);
}

// Down the `bf_fall` / `bf_fex` spine, one binder per step: its subscript and
// its kind onto the prefix, then on into the body, until what hangs below is
// no binder any more. Nothing else in the tree is entered.
template <NodeType node>
std::pair<typename tau_term_bdd<node>::quants, tref> strip_chain(tref n) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	typename tbdd::quants q;
	for (;;) {
		const tau& tn = tau::get(n);
		if (!tn.child_is(tau::bf_fall) && !tn.child_is(tau::bf_fex))
			break;
		const tau& c = tau::get(tn.first());
		// The subscript keys the cross-call memo of `bdd_ex`, which
		// orders its key vectors by tref, so it is trimmed to the
		// spelling that table already holds.
		q.emplace_back(tau::trim_right_sibling(c.first()),
			c.is(tau::bf_fall) ? tbdd::all : tbdd::ex);
		n = c.second();
	}
	return { std::move(q), n };
}

template <NodeType node>
tref resolve_functional_quantifiers_plain(tref n,
	const keep_functional_fn<node>& keep)
{
	using namespace terms_detail;
	// The contract: no term of `n` is BDD-backed.
	DBG(assert(!holds_bdd_id<node>(n));)
	// One memo for the whole call, shared with every recursive resolution:
	// a body reached from two chains is resolved once.
	subtree_unordered_map<node, tref> memo;
	return resolve_plain_chains<node>(n, keep, memo);
}

// --- the node test ---------------------------------------------------------------

template <NodeType node>
node_answer node_test(tref t, unsigned char asked, size_t width) {
	using tau = tree<node>;
	using namespace terms_detail;
	t = tau::trim_right_sibling(t);
	const bref<node> r = bdd_of<node>(t);
	// A plain term in the backed regime holds no variable at a Boolean
	// position: it is a single leaf or a constant.
	DBG(assert(thandle<node>::is_bdd_backed(t) || tbdd<node>::leaf(r));)
	DBG(assert(tbdd<node>::is_ordered(r));)
	// The NONZERO pass reads the term handed back, @p u with the BDD @p b.
	auto answer = [&](tref u, bref<node> b) {
		node_answer a{ u, class_of<node>(b) };
		if (a.cls == node_question::zero && !tau::get(u).equals_0())
			a.term = tau::_0(find_ba_type<node>(t));
		else if (a.cls == node_question::one && !tau::get(u).equals_1())
			a.term = tau::_1(find_ba_type<node>(t));
		if (a.cls != 0 || !(asked & node_question::meet_nonzero)) return a;
		const leaf_bounds lb = nonzero_pass<node>(b, find_ba_type<node>(t),
			width);
		if (lb.nonzero) a.cls = node_question::meet_nonzero;
		a.atom = lb.atom;
		return a;
	};
	if (!is_open<node>(r, asked)) return answer(t, r);
	const bref<node> s = swept<node>(r);
	if (s == r) return answer(t, r);
	const node_answer a = answer(thandle<node>::convert_to_tau_node_or_term(
		thandle<node>(s), find_ba_type<node>(t)), s);
	DBG(assert(!a.is(node_question::zero) || tau::get(a.term).equals_0());)
	DBG(assert(!a.is(node_question::one) || tau::get(a.term).equals_1());)
	return a;
}

template <NodeType node>
bool is_zero_itself(const typename tau_term_bdd<node>::ref& r) {
	using namespace terms_detail;
	const auto v = read_constant<node>(
		is_open<node>(r, node_question::zero) ? swept<node>(r) : r);
	return v.cls == node_question::zero || (v.cls == node_question::constant
		&& node::ba::is_syntactic_zero(*v.value));
}

// --- the two aggressive normalisers of invariant 6 --------------------------------

template <NodeType node>
tref simplify_term(tref t, regime rg) {
	using tau = tree<node>;
	using namespace terms_detail;
	t = tau::trim_right_sibling(t);
	// The backed regime is the IDENTITY: the reduced BDD decides every
	// variable, and a leaf is re-spelled by an open node test alone. Its
	// input is therefore its own canonical form: a stored BDD, a single leaf
	// or a constant.
	if (rg == regime::backed) {
		DBG(assert(!mixes_bdd_id<node>(t));)
		DBG(assert(thandle<node>::is_bdd_backed(t)
			? tbdd<node>::is_ordered(
				thandle<node>::convert_to_handle(t).get())
			: tbdd<node>::leaf(tbdd<node>::build_bdd(t)));)
		return t;
	}
	if (tau::get(t).equals_0() || tau::get(t).equals_1()) return t;
	DBG(assert(!holds_bdd_id<node>(t));)
	return memoised<node, table::simplify_term_memo>(t, [t] {
		return cofactor_check<node>(syntactic_path_simplification<node>(t));
	});
}

template <NodeType node>
tref simplify_atom(tref a, regime rg, bool convert) {
	using tau = tree<node>;
	using namespace terms_detail;
	auto [atom, negated] = unwrap_neg<node>(a);
	if (tau::get(atom).equals_T() || tau::get(atom).equals_F())
		return negated ? build_wff_neg<node>(atom) : a;
	DBG(assert(is_atomic_fm<node>(atom));)
	auto sides = [](tref at) {
		const tau& x = tau::get(at)[0];
		return std::pair{ tau::trim_right_sibling(x.first()),
			tau::trim_right_sibling(x.second()) };
	};
	auto [l, r] = sides(atom);
	// No side holds a stored BDD in the plain regime, and in the backed one
	// no side is a raw tree combining stored BDDs.
	DBG(assert(rg == regime::backed
		|| (!holds_bdd_id<node>(l) && !holds_bdd_id<node>(r)));)
	DBG(assert(rg == regime::plain
		|| (!mixes_bdd_id<node>(l) && !mixes_bdd_id<node>(r)));)
	const size_t type = find_ba_type<node>(atom);
	// Nonzero for a type of the finite row alone (§7).
	const size_t width = pack_modular_width<node>(type);
	auto rebuilt = [](tref at, tref lhs, tref rhs) {
		return tau::get(tau::wff,
			tau::get(tau::get(at)[0].value.nt, lhs, rhs));
	};
	// The sides spelled, the atom rebuilt through the construction hooks,
	// which fold a constant-only atom, equal sides and a side against its
	// complement. In the backed regime `simplify_term` is the identity.
	tref res = atom;
	if (width >= 2 && pack_type_has_arith_ops<node>(type)) {
		res = arithmetic_spelling<node>(atom, l, r, type, width, rg);
		if (auto [s, flip] = unwrap_neg<node>(res); flip)
			res = s, negated = !negated;
	} else if (rg == regime::plain) {
		auto side = [width](tref s) {
			return width == 1 ? spelled<node>(s)
				: simplify_term<node>(s, regime::plain);
		};
		const tref l2 = side(l), r2 = side(r);
		DBG(assert(tau::get(l2).is(tau::bf) && tau::get(r2).is(tau::bf));)
		if (l2 != l || r2 != r) res = rebuilt(atom, l2, r2);
	}
	const tau& t = tau::get(res);
	const bool eq = t.child_is(tau::bf_eq), neq = t.child_is(tau::bf_neq);
	if (!eq && !neq) return negated ? build_wff_neg<node>(res) : res;
	std::tie(l, r) = sides(res);
	const bool diseq = eq == negated;
	// `0` decides `=` as `T` and a nonzero constant as `F`, dually for `≠`.
	auto decided = [eq](bool zero) {
		return zero == eq ? tau::_T() : tau::_F(); };
	// The conversion's width, `0` when none is asked.
	const size_t cw = diseq && convert ? width : 0;
	const bool l0 = tau::get(l).equals_0(), r0 = tau::get(r).equals_0();
	if (rg == regime::backed) {
		DBG(assert(width != 1 || (!has_arithmetic_operator_leaf<node>(l)
			&& !has_arithmetic_operator_leaf<node>(r)));)
		// The sides stand. A `0` side makes the decision the node test
		// "zero" and NONZERO on the other side, whose rebuild the atom
		// CARRIES; otherwise it is the node test on the canonical sum,
		// whose sweep is dropped.
		node_answer d;
		if (l0 || r0) {
			tref& s = l0 ? r : l;
			d = node_test<node>(s, node_question::zero
				| node_question::meet_nonzero, cw);
			if (d.term != s && !d.is(node_question::zero
				| node_question::nonzero))
				s = d.term, res = rebuilt(res, l, r);
		} else d = node_test<node>(term_of<node>(res, rg),
			node_question::zero | node_question::nonzero, cw);
		if (d.is(node_question::zero)) res = decided(true);
		else if (d.is(node_question::nonzero)) res = decided(false);
		// The one atom of a single-atom type is `1`, and `r + 1` is `r′`.
		else if (cw == 1) return single_atom_complement<node>(res);
		else if (d.atom) {
			if (l0) l = d.atom;
			else if (r0) r = d.atom;
			else r = thandle<node>::convert_to_tau_node_or_term(
				thandle<node>(tbdd<node>::bdd_xor(bdd_of<node>(r),
					tbdd<node>::add(tau::trim(d.atom)))), type);
			return tau::get(tau::wff, tau::get(tau::bf_eq, l, r));
		}
		return negated ? build_wff_neg<node>(res) : res;
	}
	// The joint `l + r` then DECIDES a (¬)equation and does nothing else.
	// A side of `0` makes `term_of` the other side, simplified or spelled
	// above already, its own constant (if any) folded by the hooks.
	if (!l0 && !r0) {
		tref f = simplify_term<node>(term_of<node>(res, rg), rg);
		const tau& z = tau::get(build_bf_eq_0<node>(f));
		if (z.equals_T()) res = decided(true);
		else if (z.equals_F()) res = decided(false);
	}
	if (const tau& rt = tau::get(res);
		diseq && !rt.equals_T() && !rt.equals_F())
	{
		// A single-atom type converts with `q = 1` and builds no BDD.
		if (cw == 1) return simplify_atom<node>(
			single_atom_complement<node>(build_bf_eq<node>(l, r)), rg);
		// Otherwise the sum is a test alone, never spelled: when nothing
		// fires, the atom stays as the decision left it.
		const leaf_bounds b = nonzero_pass<node>(tbdd<node>::bdd_xor(
			tbdd<node>::build_bdd(l), tbdd<node>::build_bdd(r)),
			type, cw);
		if (b.nonzero) res = decided(false);
		else if (b.atom) {
			const tref nr = l0 ? r : r0 ? b.atom
				: build_bf_xor<node>(r, b.atom);
			return simplify_atom<node>(build_bf_eq<node>(
				l0 ? b.atom : l, nr), rg);
		}
	}
	return negated ? build_wff_neg<node>(res) : res;
}

// --- reading and rewriting equations ---------------------------------------------

template <NodeType node>
tref term_of(tref atom, regime rg) {
	using namespace terms_detail;
	using tau = tree<node>;
	using bdd = tbdd<node>;
	auto [eq, _] = unwrap_neg<node>(atom);
	const tau& t = tau::get(eq);
	if (!t.is(tau::wff)
		|| (!t.child_is(tau::bf_eq) && !t.child_is(tau::bf_neq))) {
		DBG(assert(false && "term_of: not an equation");)
		return nullptr;
	}
	tref l = t[0].first();
	tref r = t[0].second();
	if (rg == regime::plain && !thandle<node>::is_bdd_backed(l)
		&& !thandle<node>::is_bdd_backed(r))
		return build_bf_xor<node>(l, r);
	// The ring sum is a BDD operation in the backed regime, where a side
	// with no decision variable — a constant or a single leaf — is built
	// alongside: atoms whose sides are leaves alone exist there too.
	auto ring_sum = [&] {
		bref<node> a = tbdd<node>::build_bdd(l), b = tbdd<node>::build_bdd(r);
		DBG(assert(bdd::is_ordered(a) && bdd::is_ordered(b));)
		return thandle<node>::convert_to_tau_node_or_term(
			thandle<node>(bdd::bdd_xor(a, b)),
			find_ba_type<node>(thandle<node>::is_bdd_backed(l) ? l : r));
	};
	const tref sum = memoised<node, table::term_of_memo>(eq, ring_sum);
	// A cached sum is the fresh one; without the table this checks that the
	// sum is a function of the atom alone.
	DBG(assert(sum == ring_sum());)
	return sum;
}

template <NodeType node>
tref norm_equation(tref atom, regime rg) {
	using tau = tree<node>;
	using namespace terms_detail;
	auto [eq, negated] = unwrap_neg<node>(atom);
	if (!tau::get(eq).child_is(tau::bf_eq)) return atom;
	tref res = build_bf_eq_0<node>(term_of<node>(eq, rg));
	return negated ? build_wff_neg<node>(res) : res;
}

template <NodeType node>
const arith_form* arith_form_of(tref t) {
	using tau = tree<node>;
	using namespace terms_detail;
	t = tau::trim_right_sibling(t);
	const tau& x = tau::get(t);
	const size_t type = x.get_ba_type();
	if (!x.is(tau::bf) || type == 0 || pack_modular_width<node>(type) < 2
		|| !pack_type_has_arith_ops<node>(type)
		|| is_exact_arithmetic<node>(t))
		return nullptr;
	return &memoised<node, table::arith_form_memo>(t, [t] {
		return normalize_arith_form<node>(t, simplify_plain<node>); });
}

// --- in-memory size and the leaf hazard -------------------------------------------

template <NodeType node>
size_t mem_size(tref t) {
	using namespace terms_detail;
	using tau = tree<node>;
	return memoised<node, table::mem_size_memo>(t, [t]() -> size_t {
		if (thandle<node>::is_bdd_backed(t))
			return tbdd<node>::node_count(
				thandle<node>::convert_to_handle(t).get());
		// Term-structure nodes only, each distinct one once: every child of
		// a `bf` wrapper — an operator, a functional quantifier, a leaf
		// (variable, constant or reference) — counts 1; the wrappers are not
		// counted, and the walk does not enter a leaf's own nodes (a
		// variable's name, a reference's arguments) or a quantifier's
		// subscript. The traversal's `visit_subtree` predicate gates a node's
		// own visit, so a leaf is admitted by its parent and its children are
		// not.
		size_t n = 0;
		auto count = [&n](tref m) {
			if (!tau::get(m).is(tau::bf)) ++n;
			return true;
		};
		// The traversal asks about the root with a null parent.
		auto admit = [](tref m, tref parent) {
			return while_is_boolean_operation<node>(m)
				|| (parent && tau::get(parent).is(tau::bf));
		};
		auto up = [](tref) {};
		pre_order<node>(t).visit_unique(count, admit, up);
		return n;
	});
}

template <NodeType node>
const trefs& leaf_fv(tref f) {
	using namespace terms_detail;
	if (!thandle<node>::is_bdd_backed(f)) return get_free_vars<node>(f);
	return thandle<node>::get_free_leaf_vars(
		thandle<node>::convert_to_handle(f).get().b);
}

template <NodeType node, typename Hit>
bool holds_anywhere(tref n, const Hit& hit) {
	using tau = tree<node>;
	using namespace terms_detail;
	auto in_leaf = [&hit](bref<node> x, bool leaf) {
		return !leaf || tau::get(tbdd<node>::get_var_term(x)).find_top(hit)
			== nullptr;
	};
	auto at = [&hit, &in_leaf](tref m) {
		return hit(m) || (thandle<node>::is_bdd_backed(m)
			&& !tbdd<node>::visit_nodes(
				thandle<node>::convert_to_handle(m).get(), in_leaf));
	};
	return tau::get(n).find_top(at) != nullptr;
}

// --- the PURE and LINEAR shapes -------------------------------------------------

namespace terms_detail {
template <NodeType node>
struct linear_reader;
} // namespace terms_detail

template <NodeType node>
bool is_pure_term(tref t, ba_type_id type, const block* X) {
	using tau = tree<node>;
	using namespace terms_detail;
	auto arithmetic = [](tref m) {
		const tau& b = tau::get(m);
		return b.is(tau::bf) && is_non_boolean_term<node>(b.first());
	};
	// One reader for every leaf of the term: it reads each `bf` node once.
	std::optional<linear_reader<node>> reader;
	auto relative_leaf = [&](tref m) {
		if (!X || fv_meets<node>(m, *X)) return false;
		if (!reader) reader.emplace();
		const std::optional<ba_type_id> v = reader->plain(m);
		return v && (*v == 0 || *v == type) && !reader->cast;
	};
	// ONE scan per plain term, stopping at the first node that breaks the
	// shape: a term-level reference, a node carrying a BA type of its own
	// that is not `type` — a foreign-typed subterm —, or an arithmetic
	// operator or a width cast (`is_non_boolean_term`) outside a relative
	// leaf, whose nodes the scan never enters. The untyped id `0` is no
	// claim of its own and passes.
	auto plain_pure = [&](tref n) {
		bool pure = true;
		auto visit = [&](tref m) {
			const tau& tm = tau::get(m);
			const ba_type_id bt = tm.get_ba_type();
			if (tm.is(tau::bf_ref) || (bt != 0 && bt != type)
				|| is_non_boolean_term<node>(m))
				return pure = false;
			return !arithmetic(m) || (pure = relative_leaf(m));
		};
		auto admit = [&arithmetic](tref, tref parent) {
			return !parent || !arithmetic(parent);
		};
		auto up = [](tref) {};
		pre_order<node>(n).search_unique(visit, admit, up);
		return pure;
	};
	if (!thandle<node>::is_bdd_backed(t)) return plain_pure(t);
	// A stored BDD branches on variables alone, so the same scan on every
	// leaf answers for the whole term. The walk stops at the first impure
	// leaf and then reports that it was stopped.
	auto at_node = [&plain_pure](bref<node> x, bool leaf) {
		return !leaf || plain_pure(tbdd<node>::get_var_term(x));
	};
	return tbdd<node>::visit_nodes(
		thandle<node>::convert_to_handle(t).get(), at_node);
}

template <NodeType node>
bool is_pure_equation(tref literal, const block* X) {
	using tau = tree<node>;
	const tref a = is_negated_equation<node>(literal)
		? atom_of<node>(literal) : literal;
	if (!is_child<node>(a, tau::bf_eq)) return false;
	const ba_type_id type = find_ba_type<node>(a);
	// Points have no union: no squeeze may join this equation to another.
	if (pack_type_is_non_aba_omcat<node>(type)) return false;
	// The sides are read off the atom as `TERM_OF` reads them, each trimmed
	// of the sibling chain it carries inside the atom.
	const tau& eq = tau::get(a)[0];
	return is_pure_term<node>(tau::trim_right_sibling(eq.first()), type, X)
		&& is_pure_term<node>(tau::trim_right_sibling(eq.second()), type,
			X);
}

template <NodeType node>
bool is_pure_formula(tref n, type_set* types, const block* X) {
	using tau = tree<node>;
	bool pure = true;
	auto note = [types](ba_type_id t) {
		if (types && std::ranges::find(*types, t) == types->end())
			types->push_back(t);
	};
	// A unit is read whole by the sweep, LINEAR atoms included (§7).
	const bool unit = is_child_quantifier<node>(n);
	const block* relative = unit ? nullptr : X;
	// Decided at every wrapper: a connective, a `¬` or a binder is
	// entered, a `¬` over an atom by way of the atom, and anything else
	// must be an accepted atom or ends the walk.
	auto check = [&pure, &note, unit, relative](tref m) {
		const tau& t = tau::get(m);
		if (!t.is(tau::wff) || t.equals_T() || t.equals_F()
			|| t.child_is(tau::wff_and) || t.child_is(tau::wff_or)
			|| t.child_is(tau::wff_neg)) return true;
		if (is_child_quantifier<node>(m)) {
			note(tau::get(binder_var<node>(m)).get_ba_type());
			return true;
		}
		if (!(pure = is_pure_equation<node>(m, relative)
			|| (unit && is_linear_arithmetic<node>(m))))
			return false;
		// A pure atom's nodes are all of its value type (§1).
		note(find_ba_type<node>(m));
		return true;
	};
	auto up = [](tref) {};
	pre_order<node>(n).search_unique(check, is_formula_skeleton<node>, up);
	return pure;
}

template <NodeType node>
bool is_formula_skeleton(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or)
		|| t.is(tau::wff_neg) || t.is(tau::wff_ex) || t.is(tau::wff_all);
}

template <NodeType node>
bool finite_types<node>::admits(ba_type_id t) {
	if (t == 0 || t == last) return true;
	if (!pack_type_is_finite<node>(t)) return false;
	const std::optional<size_t> o = pack_owner_index<node>(t);
	if (!owner) owner = o;
	if (o != owner) return false;
	last = t;
	return true;
}

namespace terms_detail {

/// `IS_LINEAR_ARITHMETIC`'s reading of one conjunct's terms: every type met
/// of one finite algebra, and whether a LINEAR operator was met.
template <NodeType node>
struct linear_reader {
	finite_types<node> types;
	bool linear = false;
	bool cast = false;
	/// The value type of each `bf` node read, `0` for one untyped.
	subtree_unordered_map<node, ba_type_id> value;

	ba_type_id value_of(tref m) const {
		const auto it = value.find(m);
		return it == value.end() ? 0 : it->second;
	}

	std::optional<ba_type_id> plain(tref t);
	bool term(tref t, ba_type_id type);
	bool atom(tref a);
};

/// The value type of the plain term @p t, or nothing when it breaks the
/// LINEAR shape.
template <NodeType node>
std::optional<ba_type_id> linear_reader<node>::plain(tref t) {
	using tau = tree<node>;
	bool ok = true;
	// Two value types agree when they are equal or one is untyped.
	auto meet = [](ba_type_id& v, ba_type_id u) {
		if (u == 0 || u == v) return true;
		if (v != 0) return false;
		return v = u, true;
	};
	// The term structure: a `bf` node no other term of the conjunct has
	// read, and the operator or leaf under it.
	auto admit = [this](tref m, tref parent) {
		if (tau::get(m).is(tau::bf)) return !value.contains(m);
		return parent && tau::get(parent).is(tau::bf);
	};
	auto visit = [&ok](tref m) {
		if (!ok) return false;
		switch (tau::get(m).get_type()) {
		case tau::bf: case tau::variable: case tau::ba_constant:
		case tau::bf_t: case tau::bf_f: case tau::bf_neg:
		case tau::bf_and: case tau::bf_or: case tau::bf_xor:
		case tau::bf_add: case tau::bf_sub: case tau::bf_mul:
		case tau::bf_div: case tau::bf_mod: case tau::bf_shl:
		case tau::bf_shr: case tau::bf_min: case tau::bf_max:
		case tau::bf_cast:
			return true;
		default: return ok = false;
		}
	};
	// Each `bf` node once its operands are read: a value type is a pure
	// function of the node, so the walk reads every node once.
	auto up = [&](tref m) {
		const tau& b = tau::get(m);
		if (!ok || !b.is(tau::bf)) return;
		const tau& op = b[0];
		ba_type_id v = 0;
		ok = meet(v, b.get_ba_type()) && meet(v, op.get_ba_type());
		auto constant = [&v](tref c) {
			return pack_modular_bits<node>(v, c); };
		switch (op.get_type()) {
		case tau::bf_cast: {
			const ba_type_id u = value_of(op.first());
			ok = ok && v != 0 && u != 0 && types.admits(v)
				&& types.admits(u);
			linear = cast = true;
			break;
		}
		case tau::variable: case tau::ba_constant: case tau::bf_t:
		case tau::bf_f:
			break;
		default:
			for (tref c : op.children())
				ok = ok && meet(v, value_of(c));
			if (!ok) break;
			switch (op.get_type()) {
			case tau::bf_add: case tau::bf_sub: case tau::bf_min:
			case tau::bf_max:
				linear = true;
				break;
			case tau::bf_mul:
				ok = constant(op.first())
					|| constant(op.second());
				linear = true;
				break;
			case tau::bf_div: case tau::bf_mod: {
				const auto c = constant(op.second());
				ok = c && c->find('1') != std::string::npos;
				linear = true;
				break;
			}
			case tau::bf_shl: case tau::bf_shr:
				ok = constant(op.second()).has_value();
				linear = true;
				break;
			default: break;
			}
		}
		value.emplace(m, v);
	};
	pre_order<node>(t).search_unique(visit, admit, up);
	if (!ok) return std::nullopt;
	return value_of(t);
}

/// Is the term @p t, plain or BDD-backed, LINEAR-shaped of value type
/// @p type?
template <NodeType node>
bool linear_reader<node>::term(tref t, ba_type_id type) {
	auto of_type = [type](std::optional<ba_type_id> v) {
		return v && (*v == 0 || *v == type);
	};
	if (!thandle<node>::is_bdd_backed(t)) return of_type(plain(t));
	if (!of_type(find_ba_type<node>(t))) return false;
	// A stored BDD branches on variables alone, so its leaves decide.
	auto at_node = [this, &of_type](bref<node> x, bool leaf) {
		return !leaf || of_type(plain(tbdd<node>::get_var_term(x)));
	};
	return tbdd<node>::visit_nodes(
		thandle<node>::convert_to_handle(t).get(), at_node);
}

/// Are both sides of the atom @p a LINEAR-shaped of its finite value type?
template <NodeType node>
bool linear_reader<node>::atom(tref a) {
	using tau = tree<node>;
	const ba_type_id type = find_ba_type<node>(a);
	if (type == 0 || !types.admits(type)) return false;
	const tau& rel = tau::get(a)[0];
	return term(tau::trim_right_sibling(rel.first()), type)
		&& term(tau::trim_right_sibling(rel.second()), type);
}

/// §1 LINEAR conjunct, unmemoised.
template <NodeType node>
bool linear_conjunct(tref c) {
	using tau = tree<node>;
	linear_reader<node> r;
	if (is_negative_tree<node>(c)) {
		bool ok = true;
		// Down to the negated equations, each of them once.
		auto check = [&ok, &r](tref m) {
			if (!ok) return false;
			if (!is_negated_equation<node>(m)) return true;
			ok = r.atom(atom_of<node>(m));
			return false;
		};
		auto up = [](tref) {};
		pre_order<node>(c).visit_unique(check, while_is_formula<node>,
			up);
		return ok && r.linear;
	}
	const tref a = atom_of<node>(c);
	const bool order = is_order_atom<node>(a);
	if (!order && !is_child<node>(a, tau::bf_eq)) return false;
	return r.atom(a) && (order || r.linear);
}

} // namespace terms_detail

template <NodeType node>
bool is_linear_arithmetic(tref c) {
	if (const bool* cached = find<node, table::linear_memo>(c))
		return *cached;
	const bool r = terms_detail::linear_conjunct<node>(c);
	store<node, table::linear_memo>(c, r);
	return r;
}

template <NodeType node>
bool is_accepted_linear(tref c, const block& X) {
	return is_linear_arithmetic<node>(c)
		&& !is_pure_formula<node>(c, nullptr, &X);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__TERMS_TMPL_H__
