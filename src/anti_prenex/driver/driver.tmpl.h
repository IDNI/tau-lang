// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file driver.tmpl.h
 * @brief Template implementations for driver.h. driver.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `binder_kind`, `binder_var`,
 * `binder_body` and `members` (foundations/dag.h) with `trim_right_sibling`
 * (src/tau_tree.h) for the walk down a binder chain, `prepare_terms`
 * (foundations/terms.h) for the conversion at its start,
 * `pre_order::apply_unique_pure` (the parser's tree.h) for the pass itself,
 * `simplified_and_join` / `simplified_or_join` (normalisers/joins.h) for
 * folding a result into the context it stood in, and `process_block`
 * (block.h) for the elimination. §6 `FOLD_SMALL_UNITS`, declared in
 * eliminate/pure_finite.h, is defined here to run this pass on each small
 * unit, with `holds_surviving_binder` (push/expand.h) for its keep test.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
#include "driver.h"
#include "backends/bdds/data_bdd.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <unordered_set>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace driver_detail {

/**
 * @brief §4 `PROCESS_NODE`'s two mutually recursive halves with the state
 * they share: the caller's callback and the memo of run heads.
 *
 * ONE MEMO FOR THE WHOLE PASS, across every walk it starts. Its keys are RUN
 * HEADS, the only costly nodes; a junction re-join is cheap and stays with
 * the walk that made it, whose own per-call memo holds it. A head's entry is
 * exact — the result is a pure function of the head and of `kf` — and the
 * garbage collector is suspended while a traversal runs, so the stored nodes
 * stay alive for the pass.
 *
 * The recursion goes as deep as runs NEST, not as deep as the tree is.
 */
template <NodeType node>
struct pass {
	const keep_functional_fn<node>& kf;
	subtree_unordered_map<node, tref> memo{};

	/// One walk over @p n that stops above every binder, so that a run is
	/// met as ONE unit; the walk rebuilds everything else over its
	/// processed children.
	tref process_node(tref n);
	/// The run from the head @p h, over a matrix a nested walk has made
	/// final first.
	tref process_run(tref h);
};

template <NodeType node>
tref pass<node>::process_node(tref n) {
	using tau = tree<node>;
	// Nothing happens on the way down: the pass is post-order.
	auto down = [](tref m) { return m; };
	// The walk enters ∧, ∨, ¬, references — whose arguments are terms, so
	// there is nothing in one to process — and temporal operators. It
	// stops at a TERM (§4) and at a binder's own `wff_ex` / `wff_all`
	// node, which leaves the head's `wff` wrapper entered and the binder's
	// body untouched.
	//
	// Stopping one level INSIDE the head, rather than at it, is what makes
	// the head's `up` fire: the traversal calls `up` on every node it
	// applied `down` to, and a node this predicate turns away gets
	// neither. Stopping at the head instead would hand it back unlooked
	// at.
	auto guard = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	auto up = [this](tref r) -> tref {
		// The whole run, collected and eliminated as one unit.
		if (is_child_quantifier<node>(r)) return process_run(r);
		// A result folded into its context through the joins
		// (invariant 6): a chain of members it brought with it is
		// flattened and the result comes back canonical, which is what
		// keeps the pass an identity where nothing changed.
		if (is_child<node>(r, tau::wff_and))
			return simplified_and_join<node>(members<node>(r));
		if (is_child<node>(r, tau::wff_or))
			return simplified_or_join<node>(trefs{ r });
		return r;
	};
	return pre_order<node>(n).apply_unique_pure(down, guard, up);
}

template <NodeType node>
tref pass<node>::process_run(tref h) {
	if (const auto it = memo.find(h); it != memo.end()) return it->second;
	run<node> blk = collect_run<node>(h);
	// POST-ORDER: the matrix is final before the run is eliminated over
	// it. A NESTED walk, because it starts below the head — which is also
	// why an intermediate binder of the run is never seen as a head, the
	// walk above having stopped at the head and this one starting under
	// the whole chain.
	blk.matrix = process_node(blk.matrix);
	const tref r = process_block<node>(blk, kf);
	memo.emplace(h, r);
	return r;
}

} // namespace driver_detail

// --- the run ----------------------------------------------------------------------

template <NodeType node>
run<node> collect_run(tref h) {
	using tau = tree<node>;
	DBG(assert(is_child_quantifier<node>(h));)
	run<node> blk;
	blk.kind = binder_kind<node>(h);
	tref n = h;
	// Down the chain while the kind holds; whatever stops the loop is the
	// matrix. A binder's variable and body carry their right siblings, so
	// both are trimmed on the way out.
	while (is_child_quantifier<node>(n)
		&& binder_kind<node>(n) == blk.kind)
	{
		blk.vars.push_back(
			tau::trim_right_sibling(binder_var<node>(n)));
		n = tau::trim_right_sibling(binder_body<node>(n));
	}
	blk.matrix = n;
	return blk;
}

namespace driver_detail {

/// §7 SQUEEZE and DISCHARGE on a closed prefix of Boolean equations.
/// A root is the complement of the difference of the sides. The equation
/// holds iff its root is 1. No diagram or decision order escapes this call.
struct equation_projection {
	using id = data_bdd::id;
	data_bdd bdd{ size_t{1} << 16, size_t{1} << 18 };
	std::vector<bool> existential;
	std::vector<id> roots;

	/// Boole's expansion (§7). For g = 1, ∃x asks g₀ ∪ g₁ = 1,
	/// ∀x asks both g₀ = 1 and g₁ = 1. Only ∃ needs the product of
	/// the factors reading x. In elimination order these are exactly
	/// the remaining roots with x at the top.
	bool conjunction() {
		std::vector<std::vector<id>> at(existential.size());
		std::unordered_set<id> seen;
		auto require = [&](id r) {
			if (r > data_bdd::T && seen.insert(r).second)
				at[bdd.nodes[r].var].push_back(r);
			return r != data_bdd::F;
		};
		for (id r : roots) if (!require(r)) return false;
		for (size_t i = 0; i < at.size(); ++i) {
			if (at[i].empty()) continue;
			if (!existential[i]) {
				for (id r : at[i]) {
					const auto x = bdd.nodes[r];
					if (!require(x.lo) || !require(x.hi)) return false;
				}
				continue;
			}
			id r = data_bdd::T;
			for (id f : at[i]) r = bdd.conj(r, f);
			// A product can already have lost this variable.
			const auto x = bdd.nodes[r];
			if (!require(x.var == i ? bdd.disj(x.lo, x.hi) : r))
				return false;
		}
		return true;
	}

	/// From §7 ELIMINATE_ATOMLESS_CLAUSE.
	/// For fixed coefficients, ∃X ⊕ᵢ [gᵢ = 1] holds iff a solvable
	/// function of X occurs an odd number of times. Count the constant
	/// truth as one more equation. For ∀X seek a counterexample.
	std::optional<bool> parity(bool odd, bool some, size_t inner) {
		if (!some) odd = !odd;
		if (odd) roots.push_back(data_bdd::T);
		std::unordered_set<id> unpaired;
		auto count = [&](id r) {
			if (r != data_bdd::F && !unpaired.insert(r).second)
				unpaired.erase(r);
		};
		if (inner == existential.size()) {
			// No parameters. Every nonzero Boolean function attains 1.
			for (id r : roots) count(r);
			return unpaired.empty() ? !some : some;
		}
		// With parameters the classes can coalesce. An odd total
		// of solvable equations still forces an odd class. Equal
		// projections contribute in pairs for *every* valuation.
		// The same test with ∀ counts just the constant-1 class.
		const std::vector<bool> mask(inner, true);
		for (bool exists : { true, false }) {
			const auto op = bdd.quantify_op(mask, exists);
			unpaired.clear();
			for (id r : roots) count(bdd.quantify_kept(r, mask, exists, op));
			if (bdd.full) return {};
			if (unpaired.size() == 1 && unpaired.contains(data_bdd::T))
				return some;
		}
		// The opposite outer run needs only one counterexample.
		// At a corner the restricted diagrams name the exact classes.
		std::vector<int> known(existential.size(), 0);
		std::fill_n(known.begin(), inner, -1);
		unpaired.clear();
		for (id r : roots) count(bdd.quantify(r, {}, true, &known));
		if (unpaired.empty()) return !some;
		return {};
	}
};

/// §5. Walk from each equation to those sharing a variable, visiting
/// each incidence list once. Keep the runs innermost first. Within the
/// inner run eliminate neighbours together. Read the other runs in
/// reverse encounter order so that new coefficients go above the diagram
/// of the part already projected and its nodes can be shared.
template <NodeType node>
struct equation_reader {
	using tau = tree<node>;
	using id = data_bdd::id;
	ba_type_id type;
	equation_projection p;
	subtree_unordered_map<node, id> rank, terms;

	bool order(const std::vector<run<node>>& prefix, const trefs& eqs) {
		struct occurrence { size_t level; std::vector<size_t> equations; };
		subtree_unordered_map<node, occurrence> index;
		for (size_t i = 0; i < prefix.size(); ++i)
			for (tref v : prefix[i].vars)
				if (!tau::get(v).child_is(tau::var_name)
					|| tau::get(v).get_ba_type() != type
					|| !index.emplace(v, occurrence{ i, {} }).second)
					return false;
		for (size_t i = 0; i < eqs.size(); ++i)
			for (tref v : get_free_vars<node>(eqs[i])) {
				auto it = index.find(v);
				if (it == index.end()) return false;
				it->second.equations.push_back(i);
			}
		std::vector<block> groups(prefix.size());
		std::vector<bool> seen(eqs.size());
		std::vector<size_t> todo;
		for (size_t i = 0; i < eqs.size(); ++i) {
			if (seen[i]) continue;
			todo.push_back(i);
			while (!todo.empty()) {
				const size_t j = todo.back();
				todo.pop_back();
				if (seen[j]) continue;
				seen[j] = true;
				for (tref v : get_free_vars<node>(eqs[j])) {
					auto& [level, next] = index.at(v);
					if (next.empty()) continue;
					groups[level].push_back(v);
					for (size_t k : next) if (!seen[k]) todo.push_back(k);
					next.clear();
				}
			}
		}
		for (size_t i = groups.size(); i-- > 0; ) {
			if (i + 1 < groups.size()) std::ranges::reverse(groups[i]);
			for (tref v : groups[i]) {
				rank.emplace(v, static_cast<id>(rank.size()));
				p.existential.push_back(prefix[i].kind == tau_term_bdd<node>::ex);
			}
		}
		return true;
	}

	/// Only the Boolean operations, 0, 1 and the actual bound variables.
	/// An unread leaf could depend on a variable being projected (§1).
	bool read(tref eq) {
		auto& d = p.bdd;
		bool ok = true;
		auto get = [&](tref x) {
			const auto it = terms.find(x);
			if (it != terms.end()) return it->second;
			ok = false;
			return data_bdd::F;
		};
		auto enter = [&](tref n) { return ok && !d.full && !terms.contains(n); };
		auto up = [&](tref n) {
			const auto& t = tau::get(n);
			if (!ok || d.full || (!t.is(tau::bf) && !t.is(tau::wff))) return;
			if (!t.has_child() || (t.is(tau::bf) && t.get_ba_type() != type)) {
				ok = false;
				return;
			}
			const auto& op = t[0];
			data_bdd::id r;
			switch (op.get_type()) {
			case tau::bf_t: r = data_bdd::T; break;
			case tau::bf_f: r = data_bdd::F; break;
			case tau::variable: {
				const auto it = rank.find(t.first());
				if (it == rank.end()) { ok = false; return; }
				r = d.var(it->second);
				break;
			}
			case tau::bf_parenthesis: case tau::wff_parenthesis:
				r = get(op.first()); break;
			case tau::bf_neg: r = d.neg(get(op.first())); break;
			case tau::bf_eq: case tau::bf_neq: r = d.iff(get(op.first()), get(op.second())); break;
			case tau::bf_and: case tau::bf_or: case tau::bf_xor:
				r = get(op.first());
				for (size_t i = 1; i < op.children_size(); ++i) {
					const auto a = get(op.child(i));
					r = op.is(tau::bf_or) ? d.disj(r, a)
						: op.is(tau::bf_xor) ? d.exor(r, a) : d.conj(r, a);
				}
				break;
			default: ok = false; return;
			}
			terms.emplace(n, r);
		};
		pre_order<node>(eq).visit_unique(all, enter, up);
		if (!ok || d.full) return false;
		p.roots.push_back(get(eq));
		return ok;
	}
};

/// Collect each run once, even through redundant parentheses.
template <NodeType node>
tref collect_prefix(tref m, std::vector<run<node>>& prefix) {
	using tau = tree<node>;
	for (;;) {
		while (is_child<node>(m, tau::wff_parenthesis)) m = tau::trim2(m);
		if (!is_child_quantifier<node>(m)) return m;
		m = prefix.emplace_back(collect_run<node>(m)).matrix;
	}
}

/// §3. Read the factors before a plain witness can combine them into
/// one term. A failed speculative projection leaves the question intact.
template <NodeType node>
std::optional<bool> project_equations(const std::vector<run<node>>& prefix, tref m) {
	using tau = tree<node>;
	if (prefix.empty() || (prefix.size() == 1 && prefix.front().vars.size() < 4))
		return {};
	const auto type = tau::get(prefix.front().vars.front()).get_ba_type();
	if (!type || !pack_type_is_atomless<node>(type) || call_should_stop<node>()) return {};
	// Read the construction hooks' expansion before NNF distributes
	// its negations. A conjunction needs no parity work below its root.
	hooks_detail::parity_chain chain;
	hooks_detail::collect_parity<node>(m, chain);
	if (chain.nested && (prefix.size() > 2 || (prefix.size() == 2
		&& prefix.front().kind == prefix.back().kind))) return {};
	trefs eqs = chain.nested ? std::move(chain.atoms)
		: get_cnf_wff_clauses<node>(m);
	for (tref& eq : eqs) {
		while (is_child<node>(eq, tau::wff_parenthesis)) eq = tau::trim2(eq);
		if (chain.nested && is_child<node>(eq, tau::bf_neq)) {
			chain.odd = !chain.odd;
			continue;
		}
		if (!is_child<node>(eq, tau::bf_eq)) return {};
	}
	if (call_should_stop<node>()) return {};
	equation_reader<node> reader{ type, {}, {}, {} };
	auto& p = reader.p;
	if (auto b = ask_bound()) p.bdd.stop_at(b->deadline);
	if (!reader.order(prefix, eqs)) return {};
	for (tref eq : eqs)
		if (call_should_stop<node>() || !reader.read(eq)) {
			if (p.bdd.late) call_should_stop<node>();
			return {};
		}
	std::optional<bool> answer;
	if (chain.nested) {
		const auto& inner = prefix.back();
		size_t n = 0;
		for (tref v : inner.vars) n += reader.rank.contains(v);
		answer = p.parity(chain.odd, inner.kind == tau_term_bdd<node>::ex, n);
	} else answer = p.conjunction();
	if (call_should_stop<node>() || p.bdd.full) return {};
	return answer;
}

// Inspect the parity while the construction hooks' expansion is intact.
// The ordinary leaf decision can also project a conjunction exposed by NNF.
template <NodeType node>
std::optional<bool> closed_equations(tref q) {
	std::vector<run<node>> prefix;
	tref m = collect_prefix<node>(q, prefix);
	return project_equations<node>(prefix, m);
}

} // namespace driver_detail

// --- FOLD_SMALL_UNITS -------------------------------------------------------------

template <NodeType node>
tref fold_small_units(tref phi, const ctx<node>& c) {
	using tau = tree<node>;
	bool folded = false;
	auto down = [](tref m) { return m; };
	// ∧, ∨ and ¬ alone. A unit's head `wff` is entered and its binder
	// node turned away, so the head's `up` fires and its body is never
	// walked (`process_node`'s convention).
	auto skeleton = [](tref m) {
		const tau& t = tau::get(m);
		return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or)
			|| t.is(tau::wff_neg);
	};
	auto up = [&](tref r) -> tref {
		if (is_child_quantifier<node>(r)) {
			if (formula_size<node>(r) > guard_size_max) return r;
#ifdef TAU_LOOP_ELIMINATES
			decision_loop::projector<node> unit;
			unit.written = &c.kf.get();
			const tref p = unit(r);
#else
			// `PROCESS_NODE` on a run head is `process_run`, here with
			// a memo of its own.
			driver_detail::pass<node> unit{ c.kf.get() };
			const tref p = unit.process_run(r);
#endif // TAU_LOOP_ELIMINATES
			// A re-push that keeps a binder of the leading run would
			// only re-wrap it.
			if (holds_surviving_binder<node>(p,
				collect_run<node>(r).vars)) return r;
			folded = true;
			return p;
		}
		// Post-order: a junction above a folded unit comes after it, and
		// before the first fold nothing has changed to re-join.
		if (!folded) return r;
		if (is_child<node>(r, tau::wff_and))
			return simplified_and_join<node>(members<node>(r));
		if (is_child<node>(r, tau::wff_or))
			return simplified_or_join<node>(trefs{ r });
		return r;
	};
	return pre_order<node>(phi).apply_unique_pure(down, skeleton, up);
}

// --- the pass ---------------------------------------------------------------------

template <NodeType node>
tref process_all_blocks(tref phi, const keep_functional_fn<node>& kf) {
	DBG(assert(phi != nullptr);)
	driver_detail::pass<node> p{ kf };
	// Canonical ids undo phase 2's renames apart, so every block's and
	// chain's variables are the lowest levels below their scope (§1).
	return p.process_node(prepare_terms<node>(
		canonicalise_binder_ids<node>(phi)));
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
