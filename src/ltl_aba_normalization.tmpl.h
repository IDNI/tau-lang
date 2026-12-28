// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_normalization.tmpl.h - Data atoms, guards, fixed steps and past operators

#ifndef __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__
#define __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__

#include "union_find.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// ── guard → ABA formula ───────────────────────────────────────────────────────

/** @internal @copydoc guard_to_aba @endinternal */
template <NodeType node>
result<tref> guard_to_aba(
    const std::string& guard_label,
    const std::vector<std::string>& aps,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	using hoa_label::kind;
	result<tref> r;
	auto e = hoa_label::read(guard_label);
	if (!e) return r.with_error(code::parse_error,
		"a strategy edge label is not a HOA label",
		{{label::value, truncate_for_message(guard_label)}});
	// A proposition that is no data atom is a bookkeeping proposition of
	// the synthesis encoding (a step counter bit, a tester state, ...). The
	// strategy assigns it consistently at runtime, so its literal
	// drops out as T in either polarity: `[d_0 & r_0 & !r_1]` must not read
	// as `d_0 & T & !T = F` (QE-03, QE-09, QE-15).
	const std::vector<tref> atom = ap_atoms(aps, atoms);
	auto atom_of = [&](size_t ap) -> tref {
		return ap < atom.size() ? atom[ap] : nullptr;
	};
	return r.with_value(hoa_label::fold<tref>(*e,
		[&](const hoa_label::node& n, std::vector<tref>& v) -> tref
	{
		switch (n.k) {
		case kind::tt: return tau::_T();
		case kind::ff: return tau::_F();
		case kind::ap: {
			tref a = atom_of(n.ap);
			return a ? a : tau::_T();
		}
		case kind::neg: {
			if (const auto& c = e->nodes[n.lhs]; c.k == kind::ap) {
				tref a = atom_of(c.ap);
				return a ? tau::build_wff_neg(a) : tau::_T();
			}
			const auto& it = tau::get(v[n.lhs]);
			if (it.equals_T()) return tau::_F();
			if (it.equals_F()) return tau::_T();
			return tau::build_wff_neg(v[n.lhs]);
		}
		case kind::conj: return tau::build_wff_and(v[n.lhs], v[n.rhs]);
		case kind::disj: return tau::build_wff_or(v[n.lhs], v[n.rhs]);
		}
		return tau::_T();
	}));
}

// ── ABA feasibility checks ───────────────────────────────────────────────────
//
// An edge's guard is checked with its inputs fixed by the edge. A solver
// that gives no answer can neither rule out an input nor prove that an
// output covers it. The two readings meet in guard_is_aba_feasible.

// A cycle of weak inequalities with a strict edge is impossible in a
// dense order. Closing the graph catches chains such as a < b < c <= a
// that eliminating each variable separately misses. Other literals may
// still make the conjunction empty, so only a contradiction decides it.
template <NodeType node>
static bool qlt_order_conj_unsat(tref fm) {
	using tau = tree<node>;

	// Terms are keyed by structure (`subtree_map`), so a term that occurs in
	// two atoms, `o1[t]:qlt` in `o1 < o2` and in `!(o1 < o3)`, is one node of
	// the graph.
	std::vector<tref> terms;
	subtree_map<node, int> term_idx;
	auto idx_of = [&](tref n) -> int {
		if (auto it = term_idx.find(n); it != term_idx.end()) return it->second;
		int id = (int)terms.size();
		terms.push_back(n);
		term_idx.emplace(n, id);
		return id;
	};

	// rel: 0 = ignore, 1 = a <= b, 2 = a < b, 3 = a == b.
	std::vector<std::tuple<int,int,int>> rels; // (lhs_idx, rhs_idx, rel)

	std::function<void(tref,bool)> walk = [&](tref n, bool neg) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return;
		auto op = t[0].value.nt;
		if (op == tau::wff_neg) { walk(t[0].first(), !neg); return; }
		// Only descend through connectives that are conjunctive under the
		// current polarity; anything else is ignored (see the one-directional
		// note above).  ¬(A ∧ B) is a disjunction and must NOT be split.
		//
		// wff_and / wff_or are n-ary: `A && B && C` is one node with three
		// children, each of them an operand.
		if ((!neg && op == tau::wff_and) || (neg && op == tau::wff_or)) {
			const auto& cop = t[0];
			for (size_t i = 0; i < cop.children_size(); ++i)
				walk(cop.child(i), neg);
			return;
		}
		if (op == tau::wff) { walk(t[0].first(), neg); return; }

		// Order atoms only.  An atom whose BA type is known and is NOT in the
		// omcat/qlt family is skipped; an atom whose type cannot be determined
		// still participates, since operands only ever join the graph when
		// they are the same subtree and a strict-order cycle is a
		// contradiction in any linearly ordered BA.
		{
			size_t atom_ti = find_ba_type<node>(n);
			if (atom_ti != 0 && !pack_type_is_non_aba_omcat<node>(atom_ti)) return;
		}

		tref l = t[0].first();
		tref r = t[0].second();
		if (!l || !r) return;

		// Normalise to (lhs, rhs, rel) with the "n"-prefixed spellings the
		// tau tree uses for already-negated comparisons folded in.
		int rel = 0;
		bool flip = false;
		// A negated comparison is the reversed one only in a total order:
		// between two points. A side of several points (a constant such as
		// {[0,2]}) is compared point by point, so `!(l <= r)` says that
		// some point of l is above some point of r, not that r < l:
		// `o !<= {[0,2]} && {[0,2]} !<= o` holds at o = 1. Such an atom
		// gives no edge, which only hides a contradiction (see above).
		bool negated = neg;
		switch (op) {
		case tau::bf_lt:    rel = 2;              break;  // l <  r
		case tau::bf_lteq:  rel = 1;              break;  // l <= r
		case tau::bf_gt:    rel = 2; flip = true; break;  // r <  l
		case tau::bf_gteq:  rel = 1; flip = true; break;  // r <= l
		case tau::bf_eq:    rel = 3;              break;  // l == r
		case tau::bf_nlt:   rel = 1; flip = true; negated = !neg; break;  // !(l<r)  ≡ r <= l
		case tau::bf_nlteq: rel = 2; flip = true; negated = !neg; break;  // !(l<=r) ≡ r <  l
		case tau::bf_ngt:   rel = 1;              negated = !neg; break;  // !(l>r)  ≡ l <= r
		case tau::bf_ngteq: rel = 2;              negated = !neg; break;  // !(l>=r) ≡ l <  r
		default:            return;                       // incl. bf_neq
		}
		if (negated && !order_is_total<node>(l, r)) return;
		if (neg) {
			// Complement: ¬(a<b) ≡ b<=a, ¬(a<=b) ≡ b<a; a negated equality
			// carries no order content.
			if      (rel == 2) { rel = 1; flip = !flip; }
			else if (rel == 1) { rel = 2; flip = !flip; }
			else               return;
		}
		if (flip) { tref tmp = l; l = r; r = tmp; }
		rels.emplace_back(idx_of(l), idx_of(r), rel);
	};
	walk(fm, false);

	const int n = (int)terms.size();
	if (n == 0 || rels.empty()) return false;

	// best[i][j]: 0 = no known relation, 1 = i <= j, 2 = i < j.
	const size_t n_sz = static_cast<size_t>(n);
	std::vector<int> best(n_sz * n_sz, 0);
	auto at = [&](int i, int j) -> int& {
		// i and j come from idx_of, so both are in [0, n).
		return best[static_cast<size_t>(i) * n_sz + static_cast<size_t>(j)];
	};
	for (auto& [i, j, rel] : rels) {
		if (rel == 3) {                       // i == j: both directions, ≤
			at(i, j) = std::max(at(i, j), 1);
			at(j, i) = std::max(at(j, i), 1);
		} else {
			at(i, j) = std::max(at(i, j), rel);
		}
	}
	// Transitive closure keeping track of whether a strict edge is on the path.
	for (int k = 0; k < n; ++k)
		for (int i = 0; i < n; ++i) {
			if (!at(i, k)) continue;
			for (int j = 0; j < n; ++j) {
				if (!at(k, j)) continue;
				int w = (at(i, k) == 2 || at(k, j) == 2) ? 2 : 1;
				if (w > at(i, j)) at(i, j) = w;
			}
		}
	// A cycle through a strict edge means some x satisfies x < x.
	for (int i = 0; i < n; ++i)
		if (at(i, i) == 2) return true;
	return false;
}

// is_non_temp_nso_satisfiable of `f`, its report appended to `r`; nullopt
// when it gives no answer. A later check may still decide the formula, so
// that report is no part of `r`.
template <NodeType node, typename R>
std::optional<bool> decided_satisfiability(tref f, R& r) {
	auto sat = is_non_temp_nso_satisfiable<node>(f);
	if (sat.has_value()) {
		bool v = sat.value();
		r.append(std::move(sat).report());
		return v;
	}
	report cand = std::move(sat).report();
	cand.demote_errors_to_warnings();
	for (size_t i = 0; i < cand.nodes().size(); ++i)
		if (cand.nodes()[i].tag == code::warning)
			LOG_DEBUG << "Satisfiability check undecided: "
				<< cand.format_message(i);
	return std::nullopt;
}

// Tri-state existential satisfiability of fm, all of its variables existential:
// true / false when decided, nullopt when the solver could not decide. A
// decided answer is cached (under TAU_CACHE) until the verdict budgets or the
// pack's options change.
template <NodeType node>
result<std::optional<bool>> aba_existential_feasibility(tref fm) {
	using tau = tree<node>;
	result<std::optional<bool>> r;
	if (tau::get(fm).equals_T()) return r.with_value(true);
	if (tau::get(fm).equals_F()) return r.with_value(false);
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, bool>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	static uint64_t budget = ltl_verdict_budget_fingerprint(
		ba_options_fingerprint());
	if (const uint64_t fp = ltl_verdict_budget_fingerprint(
			ba_options_fingerprint()); fp != budget)
	{
		cache.clear();
		budget = fp;
	}
	if (auto it = cache.find(fm); it != cache.end())
		return r.with_value(it->second);
#endif // TAU_CACHE
	// Set when the answer rests on the assumption warned about below: such
	// an answer is not cached, or a later query that hits the cache would
	// get the verdict without the warning.
	bool assumed = false;
	auto compute = [&]() -> std::optional<bool> {
		// With at most two free variables the residual after eliminating
		// one is a constraint on a single variable. Larger conjunctions
		// need the joint order check and the general solver.
		if (qlt_order_conj_unsat<node>(fm)) return false;

		const trefs& free_vars = tau::get(fm).get_free_vars();
		constexpr size_t qe_max_vars = 2;
		if (!free_vars.empty() && free_vars.size() <= qe_max_vars) {
			bool all_omcat = true;
			for (tref v : free_vars)
				if (!pack_type_is_non_aba_omcat<node>(
					tree<node>::get(v).get_ba_type()))
						{ all_omcat = false; break; }
			if (all_omcat) {
				// Each variable is asked first about the conjuncts
				// that mention it, and the closed ones: a conjunct of
				// another variable alone is that variable's question,
				// and the owner answers for every value of the other
				// variables. Answers true for every variable mean fm
				// is satisfiable (fix the variables from last to
				// first, each by its own answer: a conjunct holds once
				// its first variable is fixed); one false means it is
				// not. Without an answer there, the variable is asked
				// about the whole of fm, as before: a true or a false
				// for every value of the others decides fm by itself.
				const trefs conjs = get_cnf_wff_clauses<node>(fm);
				bool all_determined = true;
				for (tref v : free_vars) {
					const size_t type = tree<node>::get(v).get_ba_type();
					trefs mine;
					for (tref c : conjs)
						if (contains<node>(c, v)
							|| get_free_vars<node>(c).empty())
								mine.push_back(c);
					auto sat = pack_omcat_qe<node>(type, v,
						tau::build_wff_and(mine));
					if (!sat && mine.size() < conjs.size()) {
						sat = pack_omcat_qe<node>(type, v, fm);
						if (sat) return *sat;
					}
					if (sat)
					{
						if (!*sat) return false;
					} else { all_determined = false; break; }
				}
				if (all_determined) return true;
			}
		}
		// An oracle algebra may declare every output satisfiable. Offline,
		// that assumes nonempty literals. A data subformula can also read
		// another type, which still needs a check.
		const trefs& vars = tau::get(fm).get_free_vars();
		const bool every_var_satisfiable = std::ranges::all_of(vars,
			[](tref v) { return pack_type_output_always_satisfiable<node>(
				tree<node>::get(v).get_ba_type()); });
		for (tref v : vars)
			if (pack_type_output_always_satisfiable<node>(
				tree<node>::get(v).get_ba_type())
				&& (!ltl_subformula_propositions() || every_var_satisfiable))
			{
				// Said once per decision, not once per process: a later
				// query in the same session or API process must carry it
				// too. The flag is cleared by the outermost
				// ltl_verdict_scope; outside any scope nothing clears
				// it, so every call says it.
				if (!ltl_assumption_said || !ltl_verdict_scope_depth) {
					ltl_assumption_said = true;
					auto nm = get_ba_type_name<node>(
						tree<node>::get(v).get_ba_type());
					std::string type_s = nm.has_value()
						? nm.value() : std::string("INVALID");
					append_as_warnings(r, std::move(nm).report());
					TAU_LOG_WARNING << "[ltl_aba] a " << type_s
						<< " output atom is taken as feasible: the "
						"algebra declares its outputs always "
						"satisfiable, so the emptiness of its "
						"literals is assumed, not checked";
				}
				assumed = true;
				return true;
			}
		return decided_satisfiability<node>(fm, r);
	};
	std::optional<bool> result = compute();
	// an undecided check may be decided by a later, larger budget
	if (!result) return r.with_value(std::nullopt);
#ifdef TAU_CACHE
	if (!assumed) cache.emplace(fm, *result);
#endif // TAU_CACHE
	return r.with_value(result);
}

// The decided answer of a feasibility check, or `undecided` when the check
// gave no answer or failed. A failed check is a rejected candidate.
template <NodeType node>
result<bool> feasibility_or(tref fm,
	result<std::optional<bool>>&& checked, bool undecided)
{
	result<bool> r;
	if (checked.has_value()) {
		auto v = r.merge_take(std::move(checked));
		if (*v) return r.with_value(**v);
	} else {
		append_rejected_candidate(r, "the feasibility check failed",
			TAU_TO_STR(fm), std::move(checked).report());
	}
	return r.with_value(undecided);
}

// aba_existential_feasibility, reading undecided as feasible.
template <NodeType node>
static result<bool> aba_existential_feasible(tref fm) {
	return feasibility_or<node>(fm,
		aba_existential_feasibility<node>(fm), true);
}

// aba_existential_feasibility, reading undecided as infeasible.
template <NodeType node>
static result<bool> aba_existential_proven_feasible(tref fm) {
	return feasibility_or<node>(fm,
		aba_existential_feasibility<node>(fm), false);
}

// Per-product literal record.  `atom` is the underlying comparison, so
// that the BA type and the pure-input classification are read off the atom
// rather than off its negation.
template <NodeType node>
struct guard_lit {
	tref lit, atom;
	bool pure_input;
	size_t ap = 0; // index in the machine for a literal read from an edge
};

// One live product of a guard: its literals, the pure-input ones among them,
// and whether the whole product is (provably) feasible.
template <NodeType node>
struct guard_product {
	std::vector<guard_lit<node>> lits;
	trefs input_lits;     // pure-input literals, in content order
	bool feasible = false;
};

// ── independence of propositions ─────────────────────────────────────────────

// Partition comparisons by algebra. For data subformulas, join those
// sharing a stream, variable or constant, transitively.
template <NodeType node>
std::vector<size_t> independence_classes(const trefs& fs) {
	std::vector<size_t> cls(fs.size());
	if (!ltl_subformula_propositions()) {
		for (size_t i = 0; i < fs.size(); ++i)
			cls[i] = find_ba_type<node>(fs[i]);
		return cls;
	}
	index_groups joined(fs.size());
	std::map<std::string, size_t> first_with;
	for (size_t i = 0; i < fs.size(); ++i)
		for (const auto& n : formula_value_names<node>(fs[i]))
			joined.join_by(first_with, n, i);
	for (size_t i = 0; i < fs.size(); ++i) cls[i] = joined.root(i);
	return cls;
}

// Conjunction of literals, partitioned by BA type unless the whole atom
// set is single-typed.  `pick` selects which literals participate.
template <NodeType node, typename Pick>
static result<bool> guard_conj_feasible(const std::vector<guard_lit<node>>& lits,
    Pick&& pick, bool single_type, bool proven = false)
{
	using tau = tree<node>;
	result<bool> r;
	auto feasible = [proven](tref f) {
		return proven ? aba_existential_proven_feasible<node>(f)
			: aba_existential_feasible<node>(f);
	};
	if (single_type) {
		tref conj = tau::_T();
		for (auto& gl : lits)
			if (pick(gl)) conj = tau::build_wff_and(conj, gl.lit);
		return feasible(conj);
	}
	std::map<size_t, tref> per_type;
	trefs picked_atoms, picked_lits;
	for (auto& gl : lits) {
		if (!pick(gl)) continue;
		picked_atoms.push_back(gl.atom);
		picked_lits.push_back(gl.lit);
	}
	const auto cls = independence_classes<node>(picked_atoms);
	for (size_t i = 0; i < picked_lits.size(); ++i) {
		auto [it, ins] = per_type.try_emplace(cls[i], tau::_T());
		it->second = tau::build_wff_and(it->second, picked_lits[i]);
	}
	for (auto& [tid, conj] : per_type) {
		TAU_TRY(bool ok, feasible(conj));
		if (!ok) return r.with_value(false);
	}
	return r.with_value(true);
}

// The products are the cubes of the label's DNF (`hoa_label::to_dnf`), so a
// label of any shape (`!(0|1)`, `(0|1)&2`) splits into true literals, and
// each literal reads its atom through `ap_atoms`, like `guard_to_aba`;
// callers decide how the products combine.
//
// Splits `guard_label` into its live products and marks each one's
// full-literal feasibility. `dead_guard`, when given, reports a guard with
// no satisfiable cube -- a vacuously feasible edge, not a product. A label
// that does not read is an error; every cube of one that does is a product.
template <NodeType node>
result<std::vector<guard_product<node>>> build_guard_live_products(
    const std::string& guard_label,
    const std::vector<std::string>& aps,
    const std::vector<std::pair<tref, std::string>>& atoms,
    bool single_type,
    bool* dead_guard = nullptr)
{
	using tau = tree<node>;
	result<std::vector<guard_product<node>>> r;
	auto lab = hoa_label::read(guard_label);
	if (!lab) return r.with_error(code::parse_error,
		"a strategy edge label is not a HOA label",
		{{label::value, truncate_for_message(guard_label)}});
	const hoa_label::dnf cubes = hoa_label::to_dnf(*lab);
	if (dead_guard) *dead_guard = cubes.empty();
	const std::vector<tref> atom_of = ap_atoms(aps, atoms);

	std::vector<guard_product<node>> live;
	for (const auto& cube : cubes) {
		guard_product<node> p;
		for (const auto& l : cube) {
			tref atom = l.ap < atom_of.size() ? atom_of[l.ap] : nullptr;
			if (!atom) continue;                // bookkeeping AP
			tref lit = l.pos ? atom : tau::build_wff_neg(atom);
			const bool pure_input = is_pure_input_atom<node>(atom);
			p.lits.push_back({lit, atom, pure_input, l.ap});
			if (pure_input) p.input_lits.push_back(lit);
		}

		// Input-dead product: the environment can never trigger it.
		if (!p.input_lits.empty()) {
			TAU_TRY(bool input_feasible, guard_conj_feasible<node>(
				p.lits, [](const guard_lit<node>& gl) {
					return gl.pure_input; }, single_type));
			if (!input_feasible) continue;
		}

		// a feasible product covers input classes, so it must be proven
		TAU_TRY(bool feasible, guard_conj_feasible<node>(
			p.lits, [](const guard_lit<node>&) {
				return true; }, single_type, /*proven=*/true));
		p.feasible = feasible;
		// conjunctions are built in this order, and the subset test needs it
		std::sort(p.input_lits.begin(), p.input_lits.end(),
			tau::subtree_less);
		live.push_back(std::move(p));
	}
	return r.with_value(std::move(live));
}

// The ABA oracle for one strategy edge: true when every input class the
// label `guard_label` admits is covered by a feasible product (see the rule
// below); a dead label or one whose products are all input-dead is vacuously
// feasible.
template <NodeType node>
static result<bool> guard_is_aba_feasible(
    const std::string& guard_label,
    const std::vector<std::string>& aps,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	result<bool> r;

	auto types_seen = formula_type_set<node>::from_atoms(atoms);
	const bool single_type = types_seen.single_type();

	// LA-R1 / LA-R2 / LA-N5: per-input-class semantics.
	//
	// The edge fires under EVERY input class its label admits — the
	// environment picks the inputs, the system only picks the output part.
	// "Some product feasible" (the LT-3 rule) is therefore exact only when
	// all products share one input class; with different pure-input parts
	// the environment can choose the class whose only product has an
	// infeasible output part (LA-R2).  And a product whose input part is
	// infeasible is a DEAD product, not a licence to accept the whole edge
	// (a dead product proves nothing about the other products).
	//
	// Rule: split each product P_k into its pure-input part I_k and the
	// rest; drop input-dead products; P_k is feasible iff its full literal
	// set is feasible (per BA type: different types are independent
	// variables — LA-N5 applies that partition to the input check too);
	// the edge is feasible iff every live product's input class is COVERED
	// — by itself, by a feasible product whose input literals are a subset
	// of its own (syntactic entailment; this is how Spot's ISOP printing
	// produces overlapping cubes), or, when all atoms share one BA type,
	// semantically: I_k ∧ ¬(∨_{j feasible} I_j) is infeasible.  No live
	// product at all (every product input-dead) is a vacuous edge.
	bool dead_guard = false;
	TAU_TRY(auto live, build_guard_live_products<node>(
		guard_label, aps, atoms, single_type, &dead_guard));

	// A label that parses to FALSE ('f', or a product containing both an atom
	// and its negation after bookkeeping APs drop out) is a DEAD edge: the
	// environment can never trigger it, so it is not evidence of
	// infeasibility.  Same convention as the input-dead-product check.
	if (dead_guard) return r.with_value(true);

	// Every product input-dead (or the label was `f`): vacuous edge.
	if (live.empty()) return r.with_value(true);

	// Coverage.  A feasible product with NO input literals covers every
	// class; otherwise try syntactic subset, then the semantic check.
	tref feasible_inputs_disj = nullptr;   // ∨_{j feasible} I_j (single type)
	for (auto& pj : live) {
		if (!pj.feasible) continue;
		if (pj.input_lits.empty()) return r.with_value(true);
		if (single_type) {
			tref ij = tau::_T();
			for (tref l : pj.input_lits) ij = tau::build_wff_and(ij, l);
			feasible_inputs_disj = feasible_inputs_disj
				? tau::build_wff_or(feasible_inputs_disj, ij) : ij;
		}
	}
	for (auto& pk : live) {
		if (pk.feasible) continue;
		bool covered = false;
		for (auto& pj : live) {
			if (!pj.feasible) continue;
			if (std::includes(pk.input_lits.begin(), pk.input_lits.end(),
			                  pj.input_lits.begin(), pj.input_lits.end(),
			                  tau::subtree_less)) {
				covered = true;
				break;
			}
		}
		if (!covered && single_type && feasible_inputs_disj) {
			tref ik = tau::_T();
			for (tref l : pk.input_lits) ik = tau::build_wff_and(ik, l);
			tref uncovered = tau::build_wff_and(ik,
				tau::build_wff_neg(feasible_inputs_disj));
			TAU_TRY(bool feas, aba_existential_feasible<node>(uncovered));
			covered = !feas;
		}
		if (!covered && !single_type) {
			// Exact coverage for MIXED-type guards.
			// The single-type semantic check above cannot run (one
			// existential query cannot span independent BA types),
			// and the syntactic subset test misses input classes
			// that only jointly cover I_k.  Expand
			// I_k ∧ ⋀_{j feasible} ¬I_j into products of literals
			// (¬I_j = ∨_{l ∈ I_j} ¬l distributed); a product is
			// feasible iff each BA type's sub-conjunction is
			// (independent variables), and I_k is COVERED iff no
			// product is feasible.  The expansion is a finite
			// distribution and has no cap of its own: it polls the
			// limits of the command, which is what stops it.
			auto negate_lit = [&](tref l) -> tref {
				const auto& lt = tau::get(l);
				if (lt.has_child()
					&& lt[0].value.nt == tau::wff_neg)
					return lt[0].first();
				return tau::build_wff_neg(l);
			};
			std::vector<trefs> products{ pk.input_lits };
			for (auto& pj : live) {
				if (!pj.feasible) continue;
				// A feasible product with no input literals
				// covers everything and already returned above.
				std::vector<trefs> next;
				for (auto& prod : products) {
					for (tref l : pj.input_lits) {
						poll_limits();
						trefs np = prod;
						np.push_back(negate_lit(l));
						next.push_back(std::move(np));
					}
				}
				products = std::move(next);
			}
			bool some_feasible = false;
			for (auto& prod : products) {
				std::vector<guard_lit<node>> lits;
				lits.reserve(prod.size());
				for (tref l : prod) {
					tref atom = l;
					const auto& lt = tau::get(l);
					if (lt.has_child()
						&& lt[0].value.nt ==
							tau::wff_neg)
						atom = lt[0].first();
					lits.push_back({l, atom, true});
				}
				TAU_TRY(bool feas, guard_conj_feasible<node>(lits,
					[](const guard_lit<node>&) {
						return true; }, single_type));
				if (feas) {
					some_feasible = true;
					break;
				}
			}
			covered = !some_feasible;
		}
		if (!covered) return r.with_value(false);
	}
	return r.with_value(true);
}

// The constant of a ground equality `v = c` or `c = v`, where v is a bare
// io_var with a uniform shift and c is 0, 1 or a BA constant; nullptr for
// any other shape (an operator on either side, a second variable, ...).
template <NodeType node>
static tref ground_eq_constant(tref atom) {
	using tau = tree<node>;
	const auto& t = tau::get(atom);
	if (!t.has_child() || t[0].value.nt != tau::bf_eq
		|| t[0].children_size() != 2) return nullptr;
	auto is_var = [](tref side) {
		const auto& sd = tau::get(side);
		return sd.child_is(tau::variable) && sd[0].child_is(tau::io_var);
	};
	auto is_const = [](tref side) {
		const auto& sd = tau::get(side);
		return sd.child_is(tau::bf_t) || sd.child_is(tau::bf_f)
			|| sd.child_is(tau::ba_constant);
	};
	tref l = t[0].child(0), r = t[0].child(1);
	tref c = is_var(l) && is_const(r) ? r
		: is_const(l) && is_var(r) ? l : nullptr;
	if (!c || !atom_uniform_shift<node>(atom).has_value()) return nullptr;
	return c;
}

// Two ground equalities over the same io_var and shift are infeasible
// together iff their constants differ. Only two constants of one kind
// (both 0/1, or both BA constants) are compared, since 1 and a BA constant
// may denote the same element. Returns false (fall through to the solver)
// whenever the shape doesn't provably match.
template <NodeType node>
static bool ground_eq_pair_syntactically_infeasible(tref a, tref b) {
	using tau = tree<node>;
	tref ca = ground_eq_constant<node>(a);
	tref cb = ground_eq_constant<node>(b);
	if (!ca || !cb) return false;
	if (atom_io_var_names<node>(a) != atom_io_var_names<node>(b)) return false;
	if (*atom_uniform_shift<node>(a) != *atom_uniform_shift<node>(b)) return false;
	const auto& x = tau::get(ca);
	const auto& y = tau::get(cb);
	if (x.child_is(tau::ba_constant) != y.child_is(tau::ba_constant))
		return false;
	// 0 and 1 by kind, since a type annotation is part of their tree
	if (!x.child_is(tau::ba_constant))
		return x.child_is(tau::bf_t) != y.child_is(tau::bf_t);
	return !tau::subtree_equals(x.first(), y.first());
}

// Rewrites `fm` so that the atoms of one type over the same streams that
// equal or complement one another read as one atom or its negation: each
// such class keeps one atom, an equality where it has one, which reads
// better where the atoms are shown. Over bv[1], `x = 0`, `x != 1` and
// `x = 1` form one class. Each atom maps straight to the kept one. Build
// the negation with hooks off so it stays a negation in the skeleton.
template <NodeType node>
result<tref> merge_complementary_atoms(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	const auto atoms = extract_data_atoms<node>(fm);
	auto streams = [](tref atom) {
		return tau::get(atom).select_top(is_child<node, tau::io_var>);
	};
	auto same_streams = [](const trefs& a, const trefs& b) {
		if (a.size() != b.size()) return false;
		for (tref x : a) {
			bool found = false;
			for (tref y : b)
				if (tau::subtree_equals(x, y)) { found = true; break; }
			if (!found) return false;
		}
		return true;
	};
	// no data meets both, then no data meets neither
	auto partition = [](tref x, tref y, bool skip_first)
		-> result<bool>
	{
		result<bool> r;
		// The caller matched the indexed streams, so both predicates
		// can be tested on the same history at their observation step.
		if (const int_t d = observation_delay<node>(x)) {
			x = delay_part<node>(x, d);
			y = delay_part<node>(y, d);
		}
		if (!skip_first) {
			TAU_TRY(bool first, aba_existential_feasible<node>(
				tau::build_wff_and(x, y)));
			if (first) return r.with_value(false);
		}
		TAU_TRY(bool second, aba_existential_feasible<node>(
			tau::build_wff_and(tau::build_wff_neg(x),
				tau::build_wff_neg(y))));
		return r.with_value(!second);
	};
	// the members of a class, each with whether it agrees with the first
	struct atom_class {
		size_t type;
		trefs streams;
		std::vector<std::pair<tref, bool>> members;
	};
	std::vector<atom_class> classes;
	for (const auto& [a, _] : atoms) {
		const size_t type = find_ba_type<node>(a);
		const trefs sa = streams(a);
		bool placed = false;
		for (auto& c : classes) {
			if (c.type != type || !same_streams(sa, c.streams)) continue;
			tref f = c.members.front().first;
			TAU_TRY(bool complement, partition(a, f,
				ground_eq_pair_syntactically_infeasible<node>(a, f)));
			bool equal = false;
			if (!complement) {
				TAU_TRY(equal, partition(a, tau::build_wff_neg(f), false));
			}
			if (!complement && !equal) continue;
			// Over finite traces two atomic comparisons that read
			// outside the trace are both false there: complements on the
			// data (`x < y` and `x >= y`, `x = 0` and `x = 1` over bv[1])
			// are not each other's negation, so only equal ones merge.
			if (!equal && ltl_finite_decision
				&& (reads_outside_trace<node>(a)
					|| reads_outside_trace<node>(f))) continue;
			c.members.emplace_back(a, equal);
			placed = true;
			break;
		}
		if (!placed) classes.push_back({ type, sa, { { a, true } } });
	}
	subtree_map<node, tref> read_as;
	use_hooks_guard<node> hooks_off(false);
	for (const auto& c : classes) {
		if (c.members.size() < 2) continue;
		auto kept = c.members.front();
		for (const auto& m : c.members)
			if (!tau::get(m.first)[0].is(tau::bf_neq)) { kept = m; break; }
		for (const auto& [m, agrees] : c.members) {
			if (m == kept.first) continue;
			read_as[m] = agrees == kept.second ? kept.first
				: tau::build_wff_neg(kept.first);
		}
	}
	if (read_as.empty()) return r.with_value(fm);
	return r.with_value(rewriter::replace<node>(fm, read_as));
}

// Reads a text that the decision built itself (a held copy of a fixed step,
// the auxiliary of a since or trigger) from @p start. Every stream in such a
// text carries its type annotation, so inference runs without the default
// type: the default would read a stream left untyped as tau, and the
// decision would go on with a formula over another algebra than the one
// written. A text that does not parse, or a stream it leaves untyped, is a
// broken text and so an internal error.
template <NodeType node>
result<tref> get_built_text(const std::string& txt, size_t start) {
	using tau = tree<node>;
	result<tref> r;
	typename tau::get_options opts;
	opts.parse.start = start;
	opts.use_default_types = false;
	// the decision's own text, which may name the streams Tau makes for
	// itself (o__ltl_alive, w_ps..., o__split<n>: engine_streams.h)
	engine_stream_names_scope own_names;
	auto parsed = r.merge_take(tau::get(txt, std::move(opts)));
	if (!parsed) return r;
	if (!*parsed) return r.with_error(code::internal_error,
		"a text built for the decision does not parse",
		{{label::value, truncate_for_message(txt)}});
	for (tref v : tau::get(*parsed).select_all(is_child<node, tau::io_var>)) {
		const size_t type = tau::get(v).get_ba_type();
		if (type != 0 && !is_untyped<node>(type)) continue;
		return r.with_error(code::internal_error,
			"a stream in a text built for the decision has no type",
			{{label::value, truncate_for_message(txt)}});
	}
	return r.with_value(*parsed);
}

// What the steps before a fixed one ask of the values y there, held in hidden streams: what
// a step adds, what stays from the step before, and what the y have to meet.
struct held_demands { tref adds, stays, met; };

// The values of the hidden stream @p name of the type written as @p type at steps t and t-1,
// each the term that @p term gives of a text.
static result<std::pair<tref, tref>> now_and_before(const std::string& name,
	const std::string& type, const auto& term)
{
	result<std::pair<tref, tref>> r;
	TAU_TRY(tref now, term(name + "__[t]" + type));
	TAU_TRY(tref before, term(name + "__[t-1]" + type));
	return r.with_value(std::pair{ now, before });
}

// The demands of equations l = r, @p difference being l ^ r, on the values @p ys of a Boolean
// algebra. What the steps so far ask is held in a stream a_c for each choice c of 0 and 1
// for y. With E_c the value of l ^ r at y = c, and y^c the meet of each y or its complement
// that is 1 at y = c:
//   adds   the join of all E_c & a_c[t]' is 0
//   stays  the join of all a_c[t-1] & a_c[t]' is 0
//   met    the join of all a_c[t] & y^c is 0
// So for one y the value lies between a_0 and a_1'.
template <NodeType node>
static result<held_demands> demands_as_bounds(tref difference, const trefs& ys,
	const std::string& name, const auto& term)
{
	using tau = tree<node>;
	result<held_demands> r;
	const size_t type = tau::get(ys[0]).get_ba_type();
	trefs adds, stays, met;
	for (size_t c = 0; c < size_t{1} << ys.size(); ++c) {
		subtree_map<node, tref> at_c;
		trefs is_c;
		for (size_t i = 0; i < ys.size(); ++i) {
			const bool one = (c >> i) & 1;
			const tref y = tau::get(tau::bf, ys[i]);
			at_c[ys[i]] = one ? tau::_1_trimmed(type) : tau::_0_trimmed(type);
			is_c.push_back(one ? y : tau::build_bf_neg(y));
		}
		const tref value = tau::reget(rewriter::replace<node>(difference, at_c));
		if (tau::get(value).equals_0()) continue;
		TAU_TRY(auto a, now_and_before(name + std::to_string(c),
			written_type<node>(ys[0]), term));
		const tref outside = tau::build_bf_neg(a.first);
		adds.push_back(tau::build_bf_and(value, outside));
		stays.push_back(tau::build_bf_and(a.second, outside));
		met.push_back(tau::build_bf_and(a.first, tau::build_bf_and(is_c, type)));
	}
	auto is_0 = [&](const trefs& joined) {
		return tau::build_bf_eq_0(tau::build_bf_or(joined, type)); };
	return r.with_value({ is_0(adds), is_0(stays), is_0(met) });
}

// The demands of equations @p l = y on the value @p y of a type without meets (str, qlt).
// The steps so far ask for no value or for one: a stream d is not 0 once a step has asked,
// and a stream v holds what it asked for.
//   adds   d[t] != 0 && v[t] = l
//   stays  d[t-1] = 0 || d[t] != 0 && v[t] = v[t-1]
//   met    d[t] = 0 || v[t] = y
template <NodeType node>
static result<held_demands> demands_as_one_value(tref l, tref y, const std::string& name,
	const auto& term)
{
	using tau = tree<node>;
	result<held_demands> r;
	TAU_TRY(auto d, now_and_before(name + "asked", ba_types<node>::name_or_invalid(
		get_ba_type_id<node>(bool_carrier_type<node>())), term));
	TAU_TRY(auto v, now_and_before(name + "value",
		written_type<node>(tau::get(y).first()), term));
	const tref asked = tau::build_bf_neq_0(d.first);
	return r.with_value({ tau::build_wff_and(asked, tau::build_bf_eq(v.first, l)),
		tau::build_wff_or(tau::build_bf_eq_0(d.second),
			tau::build_wff_and(asked, tau::build_bf_eq(v.first, v.second))),
		tau::build_wff_or(tau::build_bf_eq_0(d.first), tau::build_bf_eq(v.first, y)) });
}

// What the part @p p of an always says of the steps before @p k, the last fixed step that
// it reads, in three statements however far k is. p is `C || l = r`, where only the
// equation, the one of @p comparisons, reads fixed steps, and only joins, meets and
// complements stand above these reads y, or, in a type without meets, nothing:
//   always ([t >= k] || C || adds)
//   always ([t = 0] || [t > k] || stays)
//   always ([t != k] || met)
// with the demands of the steps before k on the y (held_demands). A step where C holds asks
// nothing. @p at_step gives p with its time constraints decided at a step, @p read_at y as
// read at step k, and @p term the term of a text. Null where p has another form, or where it
// asks something at no more steps before k than there are choices of 0 and 1 for the y.
template <NodeType node>
static result<tref> demands_before_a_fixed_step(tref p, const trefs& comparisons, int_t k,
	tref time, const auto& at_step, const auto& read_at, const auto& term)
{
	using tau = tree<node>;
	result<tref> r;
	auto fixed = [](tref n) {
		return is_child<node, tau::io_var>(n) && is_io_initial<node>(n); };
	std::function<bool(tref)> boolean_above_fixed = [&](tref n) {
		const auto& t = tau::get(n);
		return fixed(n) || !t.find_top(fixed) || (while_is_boolean_operation<node>(n)
			&& !t.is(tau::bf_fex) && !t.is(tau::bf_fall)
			&& std::ranges::all_of(t.get_children(), boolean_above_fixed));
	};
	const tref equation = comparisons[0];
	const auto& eq = tau::get(equation)[0];
	if (comparisons.size() != 1 || !eq.is(tau::bf_eq)
		|| !boolean_above_fixed(eq.first()) || !boolean_above_fixed(eq.second())
		|| max_forward_offset<node>(p) != 0) return r.with_value(nullptr);
	trefs asks_nothing;
	bool found = false;
	for (tref side : get_leaves<node>(p, tau::wff_or)) {
		if (tau::subtree_equals(side, equation)) found = true;
		else if (tau::get(side).find_top(fixed)) return r.with_value(nullptr);
		else asks_nothing.push_back(side);
	}
	subtree_set<node> reads;
	for (tref y : eq.select_top(fixed)) reads.insert(y);
	const trefs ys(reads.begin(), reads.end());
	const bool meets = !pack_type_is_non_aba_omcat<node>(tau::get(ys[0]).get_ba_type());
	const bool first = fixed(tau::get(eq.first()).first());
	if (!found || ys.size() > (meets ? size_t{ 30 } : size_t{ 1 })
		|| (!meets && first == fixed(tau::get(eq.second()).first())))
			return r.with_value(nullptr);
	const size_t choices = size_t{1} << ys.size();
	size_t steps = 0;
	for (int_t j = 0; j < k && steps <= choices; ++j) {
		poll_limits();
		if (!tau::get(at_step(j)).equals_T()) ++steps;
	}
	if (steps <= choices) return r.with_value(nullptr);

	// Named after the part that asks, as a held copy after what it copies
	const std::string name = "o__ltl_ctr_bound_" + std::to_string(
		tau::get(tau::trim_right_sibling(p)).hash) + "_";
	const tref y = tau::trim_right_sibling(first ? eq.first() : eq.second());
	const tref l = tau::trim_right_sibling(first ? eq.second() : eq.first());
	TAU_TRY(const held_demands of_y, meets
		? demands_as_bounds<node>(tau::build_bf_xor(l, y), ys, name, term)
		: demands_as_one_value<node>(l, y, name, term));
	const tref num = tau::get_num(static_cast<size_t>(k));
	TAU_TRY(tref met, read_at(of_y.met, trefs{ of_y.met }, k));
	asks_nothing.push_back(tau::build_wff_ctn_gteq(time, num));
	asks_nothing.push_back(of_y.adds);
	return r.with_value(tau::build_wff_and(trefs{
		tau::build_wff_always(tau::build_wff_or(asks_nothing)),
		tau::build_wff_always(tau::build_wff_or(trefs{
			tau::build_wff_ctn_eq(time, tau::get_num(size_t{ 0 })),
			tau::build_wff_ctn_gt(time, num), of_y.stays })),
		tau::build_wff_always(tau::build_wff_or(
			tau::build_wff_ctn_neq(time, num), met)) }));
}

// The statement @p s over an infinite trace with each comparison in it that is @p mixed,
// of step t with a fixed step, asked without a delay. A part p of `always b`, whose last
// such fixed step is k, is said of the steps before k by what they
// ask of it (demands_before_a_fixed_step, where @p own_streams lets the text of @p s name
// streams of its own), else of each by itself, over fixed steps, and from k on as q, which @p read_at
// gives; `sometimes b` alike, b as its one part:
//   always p     as  p(0) && .. && p(k-1) && always ([t < k] || q)
//   sometimes p  as  p(0) || .. || p(k-1) || sometimes ([t >= k] && q)
// A statement delayed until k is known asks the steps after k late too, and its game
// keeps the last k values of each stream for ever. @p s itself where b has a temporal
// operator, and a part as it is where a step before k reads one before step 0.
template <NodeType node>
static result<tref> steps_before_a_fixed_one_apart(tref s, const auto& mixed,
	const auto& read_at, const auto& term, bool own_streams)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(s);
	const bool all = t.child_is(tau::wff_always);
	if (!all && !t.child_is(tau::wff_sometimes)) return r.with_value(s);
	const tref body = t[0].first();
	if (has_temporal<node>(body)) return r.with_value(s);
	const tref time = tau::get(tau::ctnvar, relative_time_variable<node>(s));
	trefs apart, rest;
	for (tref p : all ? get_cnf_wff_clauses<node>(body) : trefs{ body }) {
		rest.push_back(p);
		const trefs comparisons = tau::get(p).select_top(mixed);
		int_t k = 0;
		for (tref c : comparisons) k = std::max(k, last_fixed_step<node>(c));
		auto at_step = [&](int_t j) {
			return tau::reget(constraints_at<node>(p, j)); };
		const int_t back = std::min(k, get_deepest_lookback<node>(p));
		bool as_it_is = !k;
		for (int_t j = 0; j < back && !as_it_is; ++j)
			as_it_is = get_deepest_lookback<node>(at_step(j)) > j;
		if (as_it_is) continue;
		tref demands = nullptr;
		if (all && own_streams) {
			TAU_TRY(demands, demands_before_a_fixed_step<node>(p, comparisons,
				k, time, at_step, read_at, term));
		}
		if (demands) apart.push_back(demands);
		else for (int_t j = 0; j < k; ++j) {
			poll_limits();
			apart.push_back(with_reads<node>(at_step(j), [j](tref v) {
				return is_io_initial<node>(v) ? nullptr
					: read_at_step<node>(v, j + steps_ahead<node>(v)); }));
		}
		TAU_TRY(tref from_k, read_at(p, comparisons, k));
		const tref num = tau::get_num(static_cast<size_t>(k));
		rest.back() = all
			? tau::build_wff_or(tau::build_wff_ctn_lt(time, num), from_k)
			: tau::build_wff_and(tau::build_wff_ctn_gteq(time, num), from_k);
	}
	if (apart.empty()) return r.with_value(s);
	return r.with_value(all
		? tau::build_wff_and(tau::build_wff_and(apart),
			tau::build_wff_always(tau::build_wff_and(rest)))
		: tau::build_wff_or(tau::build_wff_or(apart),
			tau::build_wff_sometimes(rest[0])));
}

// ── held copies of fixed steps read beside step t ─────────────────────────
// A comparison reading a fixed step x[k] and step t together, such as
// o3[t] = i1[0], compares data of two steps, so no bit can stand for x[k].
// Neither can one where a quantifier reads both in comparisons of their own, as
// in ex x (o1[t] * x = 3 && i1[0] * x = 1): its variable ties them, and the
// whole of it is one letter (is_data_letter), read as such a comparison is.
// Each such x[k] gets a hidden output stream h of its type that copies it at
// step k and keeps it: G([t = k] -> h[t] = x[t]) && G([t > k] -> h[t] =
// h[t-1]). From step k on the comparison reads h[t]; at a step j before k it
// reads the value k-j steps later. Over infinite traces, where @p fm reads no
// input, the system can choose the value at step 0, as nothing it learns later
// changes it: then h keeps one value from step 0 on, and each step reads h[t].
// With an input an outermost statement without a temporal operator in it says
// those steps apart, by what they ask of the value or over fixed steps
// (steps_before_a_fixed_one_apart). In any
// other the comparison reads
// x[t+(k-j)], and shift_forward_references delays its clause as it does one
// written so. So a strategy never commits to an input before the environment gives it; on
// a finite trace the skeleton delays that observation until its last
// operand arrives, and its clause is still evaluated at j. The name starts
// with o__ltl_ctr, so execution keeps the stream internal. Over infinite
// traces every such comparison reads its held copy, and its clause is
// delayed with each past operator kept to the steps it read
// (keep_past_ranges), so each past operand reads only values given by the
// step it is asked at. Over finite traces no clause is delayed, inside
// since or trigger too: the comparison alone is read ahead, and in a past
// operand that read is also its tester's transition, which is not
// relativised to the trace, so each step ahead reads the alive proposition
// itself (skeleton_wff_with_testers). Such a tester reads the future, so
// the decision hides it from the system when the formula reads an input
// (past_operands_read_ahead). A comparison inside since or trigger reading
// a later fixed step of a bitvector of at most
// ltl-fixed-step-split-max-bits bits is split into the values of the fixed
// step instead, c(x[k]) = OR_v (x[k] = v && c(v)), whose x[k] = v the step
// counter latches, and its tester reads no future. The split is kept to
// finite traces: it repeats the latches and the past testers for each
// value, and ltlsynt did not finish such a game for a 2-bit fixed step
// under trigger, where the held copy takes a second.
// Returns @p fm unchanged when it has no such comparison.
template <NodeType node>
result<tref> hold_fixed_steps_beside_relative(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	auto mixed = [](tref n) {
		if (!is_data_letter<node>(n)) return false;
		bool fixed = false, relative = false;
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
			(is_io_initial<node>(v) ? fixed : relative) = true;
		return fixed && relative;
	};
	// the outermost ones: a comparison in the scope of a letter is part of it
	trefs comparisons = tau::get(fm).select_top(mixed);
	if (comparisons.empty()) return r.with_value(fm);

	auto parse = [&](const std::string& txt, size_t start) -> result<tref> {
		result<tref> rr;
		auto parsed = rr.merge_take(get_built_text<node>(txt, start));
		if (!parsed) return rr;
		return rr.with_value(resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), *parsed));
	};
	// x with each read of the stream of @p v on the side @p v has: the name
	// of a stream gives its side in a text, and in the specification of the
	// environment an input of the system is an output
	auto on_side_of = [](tref v, tref x) {
		return with_reads<node>(x, [v](tref w) {
			return get_var_name<node>(w) != get_var_name<node>(v) ? nullptr
				: io_var_read_at<node>(v, step_of_read<node>(w)); });
	};
	// the variable node of a term holding one stream variable, read as
	// written: a term is not shifted, a formula is
	auto variable = [&](const std::string& txt) -> result<tref> {
		result<tref> rr;
		auto t = rr.merge_take(parse(txt, tau::bf));
		if (!t) return rr;
		trefs vs = tau::get(*t).select_top(is_child<node, tau::io_var>);
		if (vs.size() != 1) return rr.with_error(code::internal_error,
			"a held copy of a fixed step reads no single variable",
			{{label::value, truncate_for_message(txt)}});
		return rr.with_value(vs[0]);
	};
	// the read of a stream at @p step, as the parser reads it: a member of a
	// tuple is a stream named "o.b", and its read is o[1].b, not o.b[1]
	auto read_at = [](const std::string& name, const std::string& step) {
		const size_t path = std::min(name.find('.'), name.size());
		return name.substr(0, path) + "[" + step + "]" + name.substr(path);
	};

	// the name of the copy of x[k]. A name holds no '.', so for a member of a
	// tuple the places of its dots stand before the name: the copies of o.b
	// and of a stream o_b are two streams
	auto hold_name = [](std::string name, int_t k) {
		std::string dots;
		for (size_t at = name.find('.'); at != std::string::npos;
				at = name.find('.', at)) {
			dots += "m" + std::to_string(at);
			name[at] = '_';
		}
		return "o__ltl_ctr_hold" + dots + "_" + name + "_"
			+ std::to_string(k) + "__";
	};

	// the width of a bitvector type ":bv[w]", 0 for any other type
	auto bv_width = [](const std::string& type) -> int_t {
		if (!type.starts_with(":bv[") || type.back() != ']') return 0;
		return (int_t) std::stoi(type.substr(4, type.size() - 5));
	};
	auto is_past = [](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger);
	};
	const auto past = tau::get(fm).select_top(is_past);
	// c with each of its fixed steps replaced by each value it can take
	auto split_values = [&](tref c) -> result<tref> {
		result<tref> rr;
		trefs fixed;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) fixed.push_back(v);
		trefs cases{ c };
		for (tref v : fixed) {
			const std::string type = written_type<node>(v);
			const std::string at = read_at(get_var_name<node>(v),
				std::to_string(get_io_time_point<node>(v))) + type;
			trefs next;
			for (int_t value = 0; value < (int_t(1) << bv_width(type));
				++value)
			{
				const std::string constant = "{" + std::to_string(value)
					+ "}" + type;
				auto is_value = rr.merge_take(parse(at + " = " + constant,
					tau::wff));
				if (!is_value) return rr;
				*is_value = on_side_of(v, *is_value);
				auto term = rr.merge_take(parse(constant, tau::bf));
				if (!term) return rr;
				// v is the stream's variable, whose parent is a bf: the
				// value takes its place, not the bf around the value,
				// which would leave a bf inside a bf
				const tref value_node = tau::get(*term).first();
				for (tref cs : cases) {
					subtree_map<node, tref> m{ { v, value_node } };
					next.push_back(tau::build_wff_and(*is_value,
						rewriter::replace<node>(cs, m)));
				}
			}
			cases = std::move(next);
		}
		tref out = cases[0];
		for (size_t i = 1; i < cases.size(); ++i)
			out = tau::build_wff_or(out, cases[i]);
		return rr.with_value(out);
	};

	// a held copy: the read x[k] it copies, and its own read at step t
	struct held { std::string name, type, hold; int_t k; tref of, var; };
	const bool from_step_0 = !ltl_finite_decision && !atom_has_any_input<node>(fm);
	std::map<std::string, held> holds; // by "name[k]"
	subtree_map<node, tref> rewritten;
	// Over finite traces only the occurrences inside a since or trigger
	// are split: an occurrence of the same comparison outside them reads
	// its held copy, as it would without the past operator, so that a
	// value past the end of the trace reads alike whatever the past
	// operator holds.
	subtree_map<node, tref> split_in_past;
	// whether @p c occurs in @p n outside every since and trigger: a walk,
	// not a rewrite, which hooks could fold (G(c || T) to T)
	std::function<bool(tref, tref)> outside_past = [&](tref n, tref c) {
		if (tau::subtree_equals(n, c)) return true;
		if (is_past(n)) return false;
		const auto& t = tau::get(n);
		for (size_t i = 0; i < t.children_size(); ++i)
			if (outside_past(t.child(i), c)) return true;
		return false;
	};
	// @p p with its comparisons @p cs as they read at step @p j: a fixed step reached
	// through its copy, a later one as the value it will have
	auto read_at_j = [&](tref p, const trefs& cs, int_t j) -> result<tref> {
		result<tref> r;
		subtree_map<node, tref> read;
		for (tref c : cs) {
			subtree_map<node, tref> m;
			for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
				if (!is_io_initial<node>(v)) continue;
				const std::string& name = get_var_name<node>(v);
				const int_t k = get_io_time_point<node>(v);
				const std::string key = name + "[" + std::to_string(k) + "]";
				auto it = holds.find(key);
				if (it == holds.end()) {
					// Named after what it copies: parts that share no output
					// are games of their own, played side by side on one memory
					// (composite_step_provider), so two copies of one name have
					// to hold one value.
					held h{ name, written_type<node>(v), hold_name(name, k),
						k, v, nullptr };
					TAU_TRY(h.var, variable(h.hold + "[t]" + h.type));
					it = holds.emplace(key, std::move(h)).first;
				}
				const held& h = it->second;
				if (from_step_0 || k <= j) { m[v] = h.var; continue; }
				TAU_TRY(tref ahead, variable(read_at(name, "t+"
					+ std::to_string(k - j)) + h.type));
				m[v] = on_side_of(h.of, ahead);
			}
			read[c] = rewriter::replace<node>(c, m);
		}
		return r.with_value(rewriter::replace<node>(p, read));
	};
	if (!ltl_finite_decision && !from_step_0) {
		subtree_map<node, tref> statements;
		auto term = [&](const std::string& txt) { return parse(txt, tau::bf); };
		// below && and || alone a statement may name streams of its own
		const bool own_streams = temporal_layer_is_positive<node>(fm);
		for (tref s : tau::get(fm).select_top(
			is_child_temporal_quantifier<node>))
		{
			TAU_TRY(tref x, steps_before_a_fixed_one_apart<node>(s,
				mixed, read_at_j, term, own_streams));
			if (x != s) statements.emplace(s, x);
		}
		if (!statements.empty()) {
			fm = rewriter::replace<node>(fm, statements);
			comparisons = tau::get(fm).select_top(mixed);
		}
	}
	for (tref c : comparisons) {
		// Over infinite traces no comparison is split: its held copy
		// decides alike (above), and the split repeated the latches and
		// the past testers for each value, which ltlsynt did not finish
		// for a 2-bit fixed step under trigger.
		// Over finite traces a bitvector of at most
		// ltl-fixed-step-split-max-bits bits is split inside a since or
		// trigger; any other type reads its held copy there too, and
		// before its step the value ahead, which the tester reads with
		// the alive proposition (observation_delay).
		if (ltl_finite_decision
			&& reads_later_fixed_step_beside_relative<node>(c)
			&& fixed_steps_split_into_values<node>(c)
			&& std::ranges::any_of(past, [&](tref p) {
				return contains<node>(p, c); }))
		{
			TAU_TRY(tref split, split_values(c));
			LOG_DEBUG << "Comparison of a fixed step and step t split "
				"into the values of the fixed step: " << LOG_FM(split);
			split_in_past[c] = split;
			if (!outside_past(fm, c)) continue;
		}
		const int_t K = from_step_0 ? 0 : last_fixed_step<node>(c);
		TAU_TRY(tref read, read_at_j(c, { c }, K));
		if (K > 0) {
			TAU_TRY(tref from_k, parse("[t >= " + std::to_string(K) + "]",
				tau::wff));
			read = tau::build_wff_and(from_k, read);
			for (int_t j = 0; j < K; ++j) {
				TAU_TRY(tref at_j, parse("[t = " + std::to_string(j) + "]",
					tau::wff));
				TAU_TRY(tref cj, read_at_j(c, { c }, j));
				read = tau::build_wff_or(read, tau::build_wff_and(at_j, cj));
			}
		}
		rewritten[c] = read;
		LOG_DEBUG << "Comparison of a fixed step and step t read through "
			"held copies: " << LOG_FM(read);
	}
	tref out = fm;
	if (!split_in_past.empty()) {
		subtree_map<node, tref> in_past;
		for (tref p : past)
			in_past[p] = rewriter::replace<node>(p, split_in_past);
		out = rewriter::replace<node>(out, in_past);
	}
	out = rewriter::replace<node>(out, rewritten);
	for (auto& [key, h] : holds) {
		const std::string k = std::to_string(h.k);
		const std::string kept_from = from_step_0 ? "0" : k;
		const std::string hold_t = h.hold + "[t]" + h.type;
		TAU_TRY(tref def, parse("G([t = " + k + "] -> " + hold_t + " = "
			+ read_at(h.name, "t") + h.type + ") && G([t > " + kept_from
			+ "] -> " + hold_t + " = " + h.hold + "[t-1]" + h.type + ")",
			tau::wff));
		out = tau::build_wff_and(out, on_side_of(h.of, def));
	}
	// An infinite trace has the entire delayed suffix. Execution uses that
	// reindexing to schedule its lookbacks. A finite trace may end within
	// the delay, so only the prefix comparison gets a next operator.
	if (ltl_finite_decision) return r.with_value(out);
	return shift_forward_references<node>(out);
}

// Number of counter bits that count 0..clamp. `<= clamp` states that bound
// directly: in the form `< clamp + 1` gcc must assume that the + 1 does not
// overflow. The shift is 64 bits wide: from a clamp of 2^30 on, the int_t
// `1 << 31` overflowed, and `1 << 32` wrapped the shift count, so the loop
// did not end. clamp < 2^32, hence w <= 32 and no shift overflows.
static inline size_t step_counter_width(int64_t clamp) {
	size_t w = 1;
	while ((int64_t(1) << w) <= clamp) ++w;
	return w;
}

// The conjunction of the counter bits fixing the counter to @p value.
// value is 64 bits wide: `clamp` may not fit in int_t, and `value >> b`
// must stay defined for every counter bit b (up to 31).
static inline std::string step_counter_minterm(
	const std::vector<std::string>& bits, int64_t value)
{
	std::string body;
	for (size_t b = 0; b < bits.size(); ++b) {
		if (!body.empty()) body += " & ";
		body += ((value >> b) & 1) ? bits[b] : ("!" + bits[b]);
	}
	return body;
}

// The step `t` (@p back == 0) or `t - back` of an io variable spelled as
// the parser reads it: the time variable `t` untyped, as type inference
// leaves the index variable of every offset. build_io_time_offset types it
// nat instead, and a moved atom spelled that way would no longer share
// its variable with the formula's own atom over the same read.
template <NodeType node>
static tref time_step_as_read(int_t back) {
	return step_after<node>(
		build_variable<node>("t", untyped_type_id<node>()), -back);
}

// ── step-counter encoding of positional atoms (max-position hoisting) ──
// A binary step counter guards each hoisted conjunct C (collect_hoist_
// conjuncts) at its own max position k_max: io_var x[j] in C becomes x[t]
// (j==k_max) or x[t-(k_max-j)] on the tree, giving C', guarded by
// G(minterm(k_max) -> C'). C' holds the instances of C at every step.
// A relativized atom identical to an existing one, natural or produced by
// an earlier conjunct, merges into it: one prop per relativized atom, free
// outside the steps whose guards name it.
// Each atom of @p latch_atoms (the positional atoms of the conjuncts
// collect_hoist_conjuncts cannot hoist), of max position k, instead gets a
// latch bit h, an output: G(minterm(k) -> (h <-> a')) gives h the
// value of a at step k, and G(ctr >= k -> (h <-> X h)) keeps it. A
// positional atom reads one value of the trace, so at every step a is
// F(ctr >= k & h), which is h itself when k == 0; the walker writes that
// text for each occurrence (@p latched, skeleton_latched_atoms). h is set
// at step k, when every value a reads is known, so the strategy never
// commits to an input before the environment gives it.
// Returns the extra skeleton conjuncts; output_props gains the counter bits.
// counter_relativized_props gains every prop this pass resolves a hoisted
// conjunct's atom to -- its "t" means the counter's own absolute step, not
// formula_time_point's lookback-shifted one (table_step_provider::produce
// grounds it accordingly).
template <NodeType node>
result<std::string> apply_step_counter_encoding(
    const std::vector<tref>& hoist_conjuncts,
    const trefs& latch_atoms,
    std::vector<std::pair<tref, std::string>>& latched,
    std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<std::string>& input_props,
    std::vector<std::string>& output_props,
    int_t& out_max_pos,
    std::set<std::string>& counter_relativized_props,
    std::map<std::string, std::set<int_t>>& counter_gated_props,
    std::vector<std::string>& counter_bits)
{
	using tau = tree<node>;
	result<std::string> r;

	if (hoist_conjuncts.empty() && latch_atoms.empty())
		return r.with_value("");

	// Per-conjunct k_max (its own maximum position), and the global maximum
	// across every hoisted conjunct, or every latched atom, which sizes the
	// counter.
	std::vector<int_t> k_max(hoist_conjuncts.size(), -1);
	int_t max_pos = -1;
	for (size_t c = 0; c < hoist_conjuncts.size(); ++c) {
		for (auto& [a, name] : atoms)
			if (atom_is_positional<node>(a) && contains<node>(hoist_conjuncts[c], a))
				k_max[c] = std::max(k_max[c], last_fixed_step<node>(a));
		max_pos = std::max(max_pos, k_max[c]);
	}
	for (tref a : latch_atoms)
		max_pos = std::max(max_pos, last_fixed_step<node>(a));
	out_max_pos = max_pos;

	// Parked state, held forever past the trace. Computed in 64 bits: with
	// a position of 2147483647, max_pos + 1 does not fit in int_t.
	const int64_t clamp = int64_t(max_pos) + 1;
	const size_t w = step_counter_width(clamp);

	std::vector<std::string> bits(w);
	for (size_t b = 0; b < w; ++b)
		bits[b] = "o__ltl_ctr" + std::to_string(b) + "__";
	for (auto& b : bits) output_props.push_back(b);
	counter_bits = bits;

	auto minterm = [&](int64_t value) {
		return step_counter_minterm(bits, value);
	};

	std::string extra;
	// Initial condition: counter = 0 at t=0 (bare, un-G'd -- the S/T init convention).
	extra += " & " + minterm(0);

	// Ripple-carry +1, frozen once the counter reaches `clamp`.
	std::string is_clamped = minterm(clamp);
	for (size_t b = 0; b < w; ++b) {
		std::string carry = "1";
		for (size_t k = 0; k < b; ++k) carry += " & " + bits[k];
		std::string incr_bit = "(" + bits[b] + " ^ (" + carry + "))";
		std::string next_bit = "((" + is_clamped + " & " + bits[b] + ") | "
		                        "(!(" + is_clamped + ") & " + incr_bit + "))";
		extra += " & G(X(" + bits[b] + ") <-> " + next_bit + ")";
	}

	// Snapshot of the original positional atoms, taken before any mutation.
	// An atom relativizes against the k_max of the conjunct that reads it,
	// so a prop is shared only by conjuncts of the same k_max: elsewhere the
	// same relative text stands for another step's data.
	std::vector<tref> orig_pos_atoms;
	for (auto& [a, name] : atoms)
		if (atom_is_positional<node>(a)) orig_pos_atoms.push_back(a);
	std::map<std::pair<size_t, int_t>, std::string> resolved_prop;
	// The props of the conjunct being guarded, read by build_guard_skel.
	std::vector<std::string> orig_prop(orig_pos_atoms.size());

	// Fresh prop names come from a monotonic counter, not atoms.size(): a
	// later conjunct's addition could land at a size vacated by an earlier
	// drop and repeat a name.
	size_t next_prop_idx = atoms.size();

	// Rewrites name[j] to name[t] (j==km) or name[t-(km-j)] on the tree,
	// over every positional io_var found directly on `n` (not via `atoms`,
	// which may already have dropped it for an earlier conjunct). Only the
	// step of each such variable changes, to the step as the parser reads
	// it (time_step_as_read), so that the moved atom is spelled as every
	// atom of the formula is: its stream, its side, its type and a member
	// path stay as they are, and so does every other node of the atom,
	// typed constants included, with no printing and reading back that a
	// constant's printed form could fail. A weak mark (x[j*]) is dropped:
	// the guard reads the atom only at step km, where x[t-(km-j)] is x[j],
	// inside the trace, so the mark changes nothing there, and the parser
	// spells the read at t without one.
	auto relativize = [&](tref n, int_t km) -> tref {
		subtree_map<node, tref> m;
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)) continue;
			const int_t j = get_io_time_point<node>(v);
			DBG(assert(j <= km);)
			// variable > io_var > (var_name, offset > (step, [weak mark]))
			const auto& var = tau::get(v);
			const auto& io = tau::get(var.first());
			const auto& off = tau::get(io.child(1));
			trefs io_ch = io.get_children();
			io_ch[1] = tau::get(off.value, time_step_as_read<node>(km - j));
			trefs var_ch = var.get_children();
			var_ch[0] = tau::get(io.value, io_ch);
			m[v] = tau::get(var.value, var_ch);
		}
		tref rel = m.empty() ? n : rewriter::replace<node>(n, m);
		// Each io_var classified by its registered stream or its name
		// prefix, as every atom it is compared with below is.
		return resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), rel);
	};

	auto drop_prop = [](std::vector<std::string>& props, const std::string& name) {
		auto it = std::find(props.begin(), props.end(), name);
		if (it != props.end()) props.erase(it);
	};

	// Renders C's Boolean shape into skeleton text, matching each atom leaf
	// against `orig_pos_atoms` at its ORIGINAL, pre-rewrite level. A time
	// constraint reads `ctn_step`; any other leaf sets `bad_leaf`.
	int_t ctn_step = 0;
	tref bad_leaf = nullptr;
	// Over finite traces the instances are folded where a constant decides
	// them, so that an instance that always holds is left out (guard_skel):
	// a time constraint with a large numeral would otherwise ask whether
	// the trace reaches that step. Infinite traces keep the text as it was.
	const bool fold = ltl_finite_decision;
	struct texts {
		const bool fold;
		bool is(const std::string& x, bool holds) const {
			return fold && x == (holds ? "1" : "0");
		}
		std::string neg(const std::string& x) const {
			return is(x, true) ? "0" : is(x, false) ? "1" : "!" + x;
		}
		std::string conj(const std::string& x, const std::string& y) const {
			return is(x, false) || is(y, true) ? x
				: is(y, false) || is(x, true) ? y
				: "(" + x + " & " + y + ")";
		}
		std::string disj(const std::string& x, const std::string& y) const {
			return is(x, true) || is(y, false) ? x
				: is(y, true) || is(x, false) ? y
				: "(" + x + " | " + y + ")";
		}
		std::string iff(const std::string& x, const std::string& y) const {
			return is(x, true) ? y : is(x, false) ? neg(y)
				: is(y, true) ? x : is(y, false) ? neg(x)
				: "(" + x + " <-> " + y + ")";
		}
	};
	const texts text{ fold };
	std::function<std::string(tref)> build_guard_skel = [&](tref n) -> std::string {
		for (size_t oi = 0; oi < orig_pos_atoms.size(); ++oi)
			if (tau::subtree_equals(orig_pos_atoms[oi], n)) return orig_prop[oi];
		const auto& t = tau::get(n);
		if (!t.has_child()) return "t";
		auto nt = t[0].value.nt;
		const auto& inner = t[0];
		switch (nt) {
		case tau::wff_t: return "1";
		case tau::wff_f: return "0";
		case tau::wff_and:
		case tau::wff_or: {
			// N-ary: every child, not only the first two
			std::string out = build_guard_skel(inner.first());
			for (size_t i = 1; i < inner.children_size(); ++i) {
				const std::string x = build_guard_skel(inner.child(i));
				out = nt == tau::wff_and ? text.conj(out, x)
					: text.disj(out, x);
			}
			return out;
		}
		case tau::constraint:
			return ctn_holds_at<node>(t.first(), ctn_step) ? "1" : "0";
		default:
			// operands in written order: the first leaf with no constant
			// is the one the refusal names
			if (is_connective(nt)) return connective_value(nt, text,
				[&](size_t i) { return build_guard_skel(inner.child(i)); });
			// a quantifier or a stream-free residue: no constant stands
			// for it in either polarity
			if (!bad_leaf) bad_leaf = n;
			return "1";
		}
	};
	// C holds at every step (it sits under G, or is a bare clause), and
	// its positional atoms are fixed, so only its time constraints vary:
	// each kind is constant past its numeral, so the steps up to the
	// largest numeral and the one after it cover every step.
	// The guard is asked at step km, where the counter equals km and the
	// positional atoms are read. Over finite traces the instance of step s
	// binds exactly the traces that have step s: the guard is appended to
	// the skeleton after its LTLf translation (read_over_finite_traces),
	// so it reads the alive proposition itself. An instance of a step s
	// below km is asked at step s and reads the atoms km - s steps later
	// (@p before); one of a step s from km on is asked at km and reads
	// whether the trace has step s. Without that, `G([t = 0] || i1[0] = 1)`
	// asked its step-1 instance of a trace the system ends at step 0. A
	// value of a step past the end is read as on every trace.
	auto guard_skel = [&](tref C, int_t km, std::string& before)
		-> result<std::string>
	{
		result<std::string> rr;
		const int_t last = last_constraint_numeral<node>(C);
		// The loops below run for as many steps as a numeral of the
		// formula says and build only text, no tree node, so nothing of
		// the tree store polls the limits for them: they poll themselves.
		auto next = [](const std::string& x, int_t n) {
			poll_limits();
			return nested_next(x, n);
		};
		std::string out;
		// over finite traces an instance binds from its earliest step: a
		// trace that has a later step has the earlier one, so a repeated
		// instance is left out (`[t > 1000]` would nest a quadratic number
		// of X otherwise)
		std::set<std::string> seen;
		for (ctn_step = 0; ctn_step <= last + 1; ++ctn_step) {
			poll_limits();
			std::string s = build_guard_skel(C);
			if (ltl_finite_decision) {
				// an instance that always holds binds nothing
				if (s == "1" || !seen.insert(s).second) continue;
				const int_t at = ctn_step;
				if (at < km) {
					before += " & G((" + minterm(at) + ") -> ("
						+ std::string(ltl_alive_prop) + " -> "
						+ next(s, km - at) + "))";
					continue;
				}
				s = "(" + next(ltl_alive_prop, at - km) + " -> " + s + ")";
			}
			if (last < 0) { out = std::move(s); break; }
			out += (out.empty() ? "" : " & ") + s;
		}
		if (out.empty()) out = "1";
		if (bad_leaf) return rr.with_error(code::unsupported_operation,
			"step-counter encoding: a conjunct with a fixed-position atom "
			"holds a subformula that is no atom of it; realizability could "
			"not be decided",
			{{label::value, truncate_for_message(TAU_TO_STR(bad_leaf))}});
		return rr.with_value("(" + out + ")");
	};

	// Resolves the original positional atom oi, relativized at km, to a
	// prop: reuses the prop an earlier conjunct of the same km resolved it
	// to, merges into an equal relativized atom, or adds a fresh one.
	auto resolve = [&](size_t oi, int_t km) -> result<std::string> {
		result<std::string> rr;
		if (auto done = resolved_prop.find({ oi, km });
			done != resolved_prop.end()) return rr.with_value(done->second);
		tref rel = relativize(orig_pos_atoms[oi], km);

		// Compare against a resolved COPY, not the stored tref:
		// mutating atoms[k].first would break its match against this
		// atom's other, unrelativized occurrences elsewhere in the formula.
		size_t existing = atoms.size();
		for (size_t k = 0; k < atoms.size(); ++k) {
			if (atom_is_positional<node>(atoms[k].first)) continue;
			tref resolved = resolve_io_vars<node>(
				*definitions<node>::instance().get_io_context(),
				atoms[k].first);
			if (tau::subtree_equals(resolved, rel)) {
				existing = k; break;
			}
		}
		std::string pname;
		if (existing != atoms.size()) {
			pname = atoms[existing].second;
			if (auto g = counter_gated_props.find(pname);
				g != counter_gated_props.end()) g->second.insert(km);
		} else {
			pname = "p" + std::to_string(next_prop_idx++);
			atoms.emplace_back(rel, pname);
			// Only the step-km guard below reads the prop, so it is
			// gated to that step (gate_counter_props): elsewhere a
			// strategy's value for it claims nothing about the data.
			if (is_pure_input_atom<node>(rel)) input_props.push_back(pname);
			else output_props.push_back(pname);
			counter_gated_props[pname] = { km };
		}
		resolved_prop[{ oi, km }] = pname;
		counter_relativized_props.insert(pname);
		return rr.with_value(pname);
	};

	// Drops the original positional atoms contained in @p C (every one
	// when C is null) from `atoms`; a shared one may already be gone.
	auto drop_positional = [&](tref C) {
		for (size_t i = 0; i < atoms.size(); ) {
			if (atom_is_positional<node>(atoms[i].first)
			    && (!C || contains<node>(C, atoms[i].first))) {
				drop_prop(input_props, atoms[i].second);
				drop_prop(output_props, atoms[i].second);
				atoms.erase(atoms.begin() + (long)i);
			} else ++i;
		}
	};

	for (size_t c = 0; c < hoist_conjuncts.size(); ++c) {
		tref C = hoist_conjuncts[c];
		int_t km = k_max[c];

		for (size_t oi = 0; oi < orig_pos_atoms.size(); ++oi) {
			if (!contains<node>(C, orig_pos_atoms[oi])) continue;
			TAU_TRY(orig_prop[oi], resolve(oi, km));
		}

		// Drop C's own original positional atoms still present in `atoms`:
		// their occurrence site then resolves to "1" when the outer
		// skeleton walk revisits it.
		drop_positional(C);

		// Guard the whole conjunct (its Boolean shape, atoms substituted
		// with their resolved props) at k_max.
		std::string before;
		TAU_TRY(std::string guarded, guard_skel(C, km, before));
		extra += " & G((" + minterm(km) + ") -> " + guarded + ")" + before;
	}

	if (!latch_atoms.empty()) {
		// counter value >= k: no minterm of a value below k
		auto at_least = [&](int_t k) {
			std::string below;
			for (int_t v = 0; v < k; ++v) {
				// k is a position of the formula: text of size k * w
				poll_limits();
				below += (below.empty() ? "" : " | ") + ("(" + minterm(v) + ")");
			}
			return below.empty() ? std::string("1") : "!(" + below + ")";
		};
		for (size_t oi = 0; oi < orig_pos_atoms.size(); ++oi) {
			if (std::none_of(latch_atoms.begin(), latch_atoms.end(),
				[&](tref a) { return tau::subtree_equals(a,
					orig_pos_atoms[oi]); })) continue;
			const int_t k = last_fixed_step<node>(orig_pos_atoms[oi]);
			TAU_TRY(std::string prop, resolve(oi, k));
			const std::string h = "o__ltl_ctr_latch" + std::to_string(oi)
				+ "__";
			output_props.push_back(h);
			extra += " & G((" + minterm(k) + ") -> (" + h + " <-> " + prop
				+ "))";
			extra += " & G((" + at_least(k) + ") -> (" + h + " <-> X(" + h
				+ ")))";
			// h is constant from step k on, so only a step before it
			// reads the value ahead
			const std::string from_k = "(" + at_least(k) + ")";
			latched.emplace_back(orig_pos_atoms[oi], k == 0 ? h
				: "((" + from_k + " & " + h + ") | (!" + from_k + " & F("
					+ from_k + " & " + h + ")))");
			LOG_DEBUG << "Positional atom latched at step " << k << " by "
				<< h << ": " << LOG_FM(orig_pos_atoms[oi]);
		}
		drop_positional(nullptr);
	}

	return r.with_value(std::move(extra));
}

// The translation of a formula and, after synthesis, its Mealy machine.
template <NodeType node>
struct ltl_aba_solution {
	std::vector<std::pair<tref, std::string>> atoms;
	std::vector<std::string> input_props;
	std::vector<std::string> output_props;
	std::vector<int_t> step_guard_ks; // thresholds append_step_guard_drivers drove, ascending k
	std::string skeleton;         // skeleton sent to ltlsynt
	// Retained for the data game, table generation and AIGER export.
	// Empty for a purely propositional solution or one built elsewhere.
	std::string game_skeleton;
	hoa_automaton aut;
	// Set only when apply_step_counter_encoding rewrote positional atoms
	// away (atom_is_positional can no longer find them); -1 means
	// build_program_desc derives highest_initial_pos from `atoms` as usual.
	int_t counter_highest_initial_pos = -1;
	// Props apply_step_counter_encoding resolved a hoisted conjunct's atom
	// to: table_step_provider::produce grounds these at the counter's own
	// absolute step (time_point) instead of the lookback-shifted
	// formula_time_point every other template atom uses.
	std::set<std::string> counter_relativized_props;
	// Props apply_step_counter_encoding created for a hoisted atom and no
	// other occurrence, with the counter steps whose guard reads each, and
	// the counter's bits (gate_counter_props).
	std::map<std::string, std::set<int_t>> counter_gated_props;
	std::vector<std::string> counter_bits;
	// Set for the Mealy view of a strategy of the data game
	// (code_strategy::build_mealy): its atoms are read at the absolute step
	// played, from step 0 on, and `history`, a conjunction of atoms over
	// the steps before 0, gives the values the strategy starts from.
	// `lookback` is the strategy's depth, the steps before 0 it reads: a
	// play of the view starts that many steps in, as a run of the strategy
	// does, though its own atoms all read the step played.
	bool data_game = false;
	std::vector<tref> history;
	int_t lookback = 0;
};

// A gated prop (counter_gated_props) is read by the skeleton only at its own
// counter steps, so a strategy's value for it elsewhere is a free choice
// that claims nothing about the data. Each edge label is rewritten so that,
// in every cube whose counter bits rule out all of the prop's steps, the
// prop's literal goes unless the rest of the cube forces it. A label
// outside this form or a cube leaving the step open keeps its literals.
template <NodeType node>
result<void> gate_counter_props(ltl_aba_solution<node>& sol) {
	result<void> r;
	if (sol.counter_gated_props.empty() || sol.counter_bits.empty())
		return r;
	const auto& aps = sol.aut.aps;
	std::map<size_t, size_t> bit_of; // ap index -> counter bit
	std::map<size_t, const std::set<int_t>*> gated; // ap index -> its steps
	for (size_t i = 0; i < aps.size(); ++i) {
		for (size_t b = 0; b < sol.counter_bits.size(); ++b)
			if (aps[i] == sol.counter_bits[b]) bit_of[i] = b;
		if (auto g = sol.counter_gated_props.find(aps[i]);
			g != sol.counter_gated_props.end()) gated[i] = &g->second;
	}
	if (gated.empty()) return r;
	for (auto& edges : sol.aut.edges)
		for (auto& e : edges) {
			auto lab = hoa_label::read(e.guard_label);
			if (!lab) return r.with_error(code::parse_error,
				"a strategy edge label is not a HOA label",
				{{label::value, truncate_for_message(e.guard_label)}});
			auto products = hoa_label::sum_of_products(*lab);
			if (!products) continue;
			std::string out;
			for (const auto& product : *products) {
				std::vector<std::pair<size_t, bool>> lits;
				std::vector<std::string> keep;
				for (const auto& l : product) {
					lits.emplace_back(l.k == hoa_label::kind::ap
						? l.ap : SIZE_MAX, l.pos);
					keep.push_back(l.str());
				}
				// whether the cube allows counter value v. Asked of the
				// steps of a gated prop only: listing every value of the
				// w counter bits takes 2^w, and w reaches 32 for a time
				// index near the end of int_t.
				auto allows = [&](int_t v) {
					for (auto& [idx, pos] : lits)
						if (auto b = bit_of.find(idx); b != bit_of.end()
							&& (bool)(int64_t(v) >> b->second & 1) != pos)
								return false;
					return true;
				};
				std::vector<bool> free_here(lits.size(), false);
				std::string rest;
				for (size_t i = 0; i < lits.size(); ++i) {
					auto g = gated.find(lits[i].first);
					free_here[i] = g != gated.end()
						&& std::none_of(g->second->begin(), g->second->end(),
							allows);
					if (!free_here[i])
						rest += (rest.empty() ? "" : "&") + keep[i];
				}
				tref rest_fm = tree<node>::_T();
				if (!rest.empty()) {
					TAU_TRY(rest_fm, guard_to_aba<node>(
						rest, aps, sol.atoms));
				}
				std::string cube;
				for (size_t i = 0; i < lits.size(); ++i) {
					if (free_here[i]) {
						tref a = nullptr;
						for (auto& [fm, name] : sol.atoms)
							if (name == aps[lits[i].first])
							{ a = fm; break; }
						if (!a) continue;
						tref other = lits[i].second
							? tree<node>::build_wff_neg(a) : a;
						// kept only when the rest of the cube forces it
						auto fr = aba_existential_feasible<node>(
							tree<node>::build_wff_and(rest_fm, other));
						bool feasible = fr.has_value() && fr.value();
						r.append(std::move(fr).report());
						if (feasible) continue;
					}
					cube += (cube.empty() ? "" : "&") + keep[i];
				}
				if (cube.empty()) cube = "t";
				out += (out.empty() ? "" : " | ") + cube;
			}
			if (!out.empty()) e.guard_label = out;
		}
	return r;
}

// Quantifies the io_vars of one step for the data checks below. A variable
// of a two-element type is expanded into its two values, which leaves the
// normalizer nothing to eliminate; any other quantifier is left to the
// normalizer, and one it leaves standing is not decided (nullptr).
template <NodeType node>
struct data_quantifier {
	using tau = tree<node>;
	std::map<size_t, bool> two_element;
	// Reports of the checks that answer through a value; a caller merges it.
	report rep;

	// Whether v's type provably has only the values 0 and 1, cached per
	// type.
	bool is_two_element(tref v) {
		size_t tid = find_ba_type<node>(v);
		auto it = two_element.find(tid);
		if (it != two_element.end()) return it->second;
		tref x = tau::get(tau::bf, v);
		// Only a decided "no third value" makes a type two-element: an
		// undecided check, or an algebra that assumes its elements
		// non-empty without checking, keeps its quantifiers.
		auto third = is_non_temp_nso_satisfiable<node>(tau::build_wff_and(
			tau::build_wff_neg(tau::build_bf_eq(x,
				build_bf_f_type<node>(tid))),
			tau::build_wff_neg(tau::build_bf_eq(x,
				build_bf_t_type<node>(tid)))));
		bool two = third.has_value() && !third.value()
			&& !pack_type_output_always_satisfiable<node>(tid);
		rep.append(std::move(third).report());
		two_element.emplace(tid, two);
		return two;
	}

	// `ex v fm` or `all v fm`, as a disjunction or conjunction over the two
	// values when v's type is two-element.
	tref quantify(tref v, tref fm, bool exists) {
		if (!is_two_element(v))
			return exists ? tau::build_wff_ex(v, fm, false)
				: tau::build_wff_all(v, fm, false);
		size_t tid = find_ba_type<node>(v);
		auto at = [&](tref c) {
			subtree_map<node, tref> m{ { v, tau::trim(c) } };
			return rewriter::replace<node>(fm, m);
		};
		tref lo = at(build_bf_f_type<node>(tid));
		tref hi = at(build_bf_t_type<node>(tid));
		return exists ? tau::build_wff_or(lo, hi)
			: tau::build_wff_and(lo, hi);
	}

	// fm with its quantifiers eliminated by the normalizer; nullptr when
	// that fails or leaves a quantifier standing.
	tref eliminate(tref fm) {
		auto n = normalize_non_temp<node>(fm);
		if (!n.has_value() || !n.value()
			|| tau::get(n.value()).find_top(is_quantifier<node>))
		{
			rep.append(std::move(n).report());
			return nullptr;
		}
		tref out = n.value();
		rep.append(std::move(n).report());
		return out;
	}

	// The closed formula saying that some play of the steps before step 0
	// reaches `fm` (see reached_before_start); nullptr when `fm` reads a
	// stream at a fixed step. `plain` binds every variable with a
	// quantifier, expanding none.
	tref before_start(tref fm, bool plain = false) {
		auto bind = [&](tref v, tref f, bool exists) {
			if (!plain) return quantify(v, f, exists);
			return exists ? tau::build_wff_ex(v, f, false)
				: tau::build_wff_all(v, f, false);
		};
		std::map<int_t, std::pair<trefs, trefs>> steps;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) return nullptr;
			auto& [ins, outs] = steps[get_io_var_shift<node>(v)];
			auto& bucket = is_input_stream<node>(v) ? ins : outs;
			if (std::none_of(bucket.begin(), bucket.end(),
				[&](tref w) { return tau::subtree_equals(w, v); }))
					bucket.push_back(v);
		}
		tref q = fm;
		for (auto& [_, step] : steps) {
			for (tref v : step.second) q = bind(v, q, true);
			for (tref v : step.first) q = bind(v, q, false);
		}
		return q;
	}

	// Whether some play of the steps before step 0 reaches `fm`, a formula
	// over the history: each such step is played like any other, its
	// inputs by the environment and then its outputs, the earliest step
	// outermost. nullopt when a quantifier is left standing.
	std::optional<bool> reached_before_start(tref fm) {
		tref q = before_start(fm);
		if (!q) return std::nullopt;
		tref n = eliminate(q);
		if (!n) return std::nullopt;
		if (tau::get(n).equals_T()) return true;
		if (tau::get(n).equals_F()) return false;
		auto sat = is_non_temp_nso_satisfiable<node>(n);
		bool decided = sat.has_value();
		bool value = decided && sat.value();
		rep.append(std::move(sat).report());
		if (!decided) return std::nullopt;
		return value;
	}

	// The io_vars of `fm` read at the current step, inputs and outputs.
	static std::pair<trefs, trefs> current_vars(tref fm) {
		trefs ins, outs;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v) || get_io_var_shift<node>(v) != 0)
				continue;
			auto& bucket = is_input_stream<node>(v) ? ins : outs;
			if (std::none_of(bucket.begin(), bucket.end(),
				[&](tref w) { return tau::subtree_equals(w, v); }))
					bucket.push_back(v);
		}
		return { ins, outs };
	}
};

// The first claim of `sol`'s strategy that the system cannot force every
// time its edge fires, nullopt when it can force each one. A claim is the
// conjunction of a product's literals over the output props; the literals
// over the input props, which the data decides, are what fires the edge.
// It is forced when, whatever the inputs of the step and the earlier values
// that fire it, some current outputs satisfy it. A claim whose quantifiers
// are not eliminated counts as not forced.
template <NodeType node>
static result<std::optional<tref>> first_unforced_claim(
    const ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	const bool single_type =
		formula_type_set<node>::from_atoms(sol.atoms).single_type();
	const std::set<std::string> inputs(sol.input_props.begin(),
		sol.input_props.end());
	// with no atom over the outputs, no edge claims anything
	if (std::ranges::all_of(sol.atoms, [&](const auto& a) {
		return inputs.contains(a.second); }))
			return r.with_value(std::optional<tref>{});
	data_quantifier<node> dq;
	for (size_t s = 0; s < sol.aut.num_states
		&& s < sol.aut.edges.size(); ++s)
		for (const auto& e : sol.aut.edges[s])
		{
			TAU_TRY(auto live, build_guard_live_products<node>(
				e.guard_label, sol.aut.aps, sol.atoms, single_type));
			for (auto& p : live)
			{
				tref claim = tau::_T(), trigger = tau::_T();
				bool claims = false;
				for (auto& gl : p.lits) {
					if (gl.pure_input || inputs.contains(sol.aut.aps[gl.ap]))
						trigger = tau::build_wff_and(trigger, gl.lit);
					else {
						claim = tau::build_wff_and(claim, gl.lit);
						claims = true;
					}
				}
				if (!claims) continue;
				auto [_, outs] = data_quantifier<node>::current_vars(claim);
				tref forced = claim;
				for (tref v : outs) forced = dq.quantify(v, forced, true);
				forced = dq.eliminate(forced);
				// not eliminated: the claim counts as not forced
				if (!forced)
					return r.with_value(
						std::optional<tref>{ claim });
				TAU_TRY(bool feasible, aba_existential_feasible<node>(
					tau::build_wff_and(trigger,
						tau::build_wff_neg(forced))));
				if (feasible)
					return r.with_value(
						std::optional<tref>{ claim });
			}
		}
	return r.with_value(std::optional<tref>{});
}

// ── Past over future: exact rewrites ─────────────────────────────────────────
//
// A past operator whose operand reads the future is compiled into a tester
// whose value depends on the inputs to come, so is_ltl_aba_realizable hides
// it from the system when the formula reads an input. The identities below
// remove such an operator and keep the language of the formula, so it needs
// no tester. The positions are the steps of a trace, which starts at step
// 0: there is no step before it, and `φ S ψ`, `φ T ψ`, `O ψ` and `H ψ` are
// ψ at step 0.

// Recognize whether @p fm, once it takes @p value, keeps it at every
// later step. Use each operand’s polarity (operand_way).
template <NodeType node>
static bool keeps_value(tref fm, bool value) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return true;
	if (!t.has_child()) return false;
	const auto& op = t[0];
	if (op.is(value ? tau::wff_always : tau::wff_sometimes)) return true;
	if (op.is(value ? tau::wff_sometimes : tau::wff_always))
		return keeps_value<node>(op.first(), value);
	const auto nt = op.value.nt;
	if (!is_connective(nt) || operand_way(nt, 0) == 0) return false;
	for (size_t i = 0; i < op.children_size(); ++i)
		if (!keeps_value<node>(op.child(i),
			value == (operand_way(nt, i) > 0))) return false;
	return true;
}

// Whether @p fm, put at the root of a formula, is read at step 0 alone: a
// future operator at its root, a constant, or a Boolean combination of such
// formulas. A bare atom at the root is read as an invariant instead.
template <NodeType node>
static bool is_read_at_one_step(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return true;
	if (!t.has_child()) return false;
	const auto& op = t[0];
	switch (op.get_type()) {
	case tau::wff_always: case tau::wff_sometimes: case tau::wff_until:
	case tau::wff_release: case tau::wff_weak_until:
		return true;
	case tau::wff_neg: case tau::wff_and: case tau::wff_or:
	case tau::wff_imply: case tau::wff_rimply: case tau::wff_equiv:
	case tau::wff_xor:
		for (size_t i = 0; i < op.children_size(); ++i)
			if (!is_read_at_one_step<node>(op.child(i))) return false;
		return true;
	default: return false;
	}
}

// The disjuncts of @p fm, an implication read as its disjunction.
template <NodeType node>
void collect_disjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.has_child()) {
		const auto& op = t[0];
		switch (op.get_type()) {
		case tau::wff_or:
			for (size_t i = 0; i < op.children_size(); ++i)
				collect_disjuncts<node>(op.child(i), out);
			return;
		case tau::wff_imply:
			out.push_back(tau::build_wff_neg(op.first()));
			collect_disjuncts<node>(op.second(), out);
			return;
		case tau::wff_rimply:
			collect_disjuncts<node>(op.first(), out);
			out.push_back(tau::build_wff_neg(op.second()));
			return;
		default: break;
		}
	}
	out.push_back(fm);
}

// `always body` at step 0, with one `O ψ` or `H ψ` whose operand reads the
// future among the disjuncts of @p body and the other disjuncts β past-free;
// nullptr when @p body has no such shape. `H ψ` is `!O !ψ`, so the two
// shapes are `G(β || O ψ)` and `G(β || !O ψ)`:
//   G(β || O ψ)   ≡  β W ψ        a step with !β needs a ψ at or before it,
//                                 so β holds before the first ψ, and
//                                 forever when ψ never holds;
//   G(β || !O ψ)  ≡  G(ψ -> G β)  a step with !β needs no ψ at or before
//                                 it, so β holds from the first ψ on.
template <NodeType node>
static tref separate_once_under_always(tref body) {
	using tau = tree<node>;
	trefs disjuncts;
	collect_disjuncts<node>(body, disjuncts);
	tref past = nullptr;
	bool negated = false;
	trefs rest;
	for (tref d : disjuncts) {
		tref p = d;
		bool neg = false;
		while (tau::get(p).child_is(tau::wff_neg))
			p = tau::get(p)[0].first(), neg = !neg;
		const auto& pt = tau::get(p);
		if ((pt.child_is(tau::wff_since) || pt.child_is(tau::wff_trigger))
			&& past_operands_read_future<node>(pt[0]))
		{
			if (past) return nullptr;
			past = p, negated = neg;
			continue;
		}
		if (has_past_operators<node>(d)) return nullptr;
		rest.push_back(d);
	}
	if (!past) return nullptr;
	const auto& op = tau::get(past)[0];
	const bool since = tau::get(past).child_is(tau::wff_since);
	// `O ψ` is `T S ψ`, and `F T ψ` is `H ψ`, which is `!O !ψ`
	if (since ? !tau::get(op.first()).equals_T()
		: !tau::get(op.first()).equals_F()) return nullptr;
	tref psi = op.second();
	if (!since) psi = tau::build_wff_neg(psi), negated = !negated;
	tref beta = rest.empty() ? nullptr : tau::build_wff_or(rest);
	if (!negated) {
		if (beta) return tau::build_wff_weak_until(beta, psi);
		// G(O ψ) is ψ at step 0
		return is_read_at_one_step<node>(psi) ? psi
			: tau::build_wff_weak_until(tau::_F(), psi);
	}
	if (beta) return tau::build_wff_always(
		tau::build_wff_imply(psi, tau::build_wff_always(beta)));
	// G(!O ψ) is G !ψ
	return tau::build_wff_always(tau::build_wff_neg(psi));
}

// One bottom-up pass of the identities over @p fm. @p at_start holds while
// no temporal operator stands above @p fm, where a formula is read at step
// 0 alone.
template <NodeType node>
tref rewrite_past_over_future_rec(tref fm, bool at_start) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return fm;
	const auto& op = t[0];
	const auto nt = op.get_type();
	const bool boolean = is_connective(nt);
	trefs kids;
	kids.reserve(op.children_size());
	bool changed = false;
	for (size_t i = 0; i < op.children_size(); ++i) {
		tref c = op.child(i);
		tref nc = tau::get(c).is(tau::wff)
			? rewrite_past_over_future_rec<node>(c, at_start && boolean)
			: c;
		if (nc != c) changed = true;
		kids.push_back(nc);
	}
	tref out = fm;
	if (changed) out = nt == tau::wff_conditional
		? tau::build_wff_conditional(kids[0], kids[1], kids[2])
		: tau::get(tau::wff, tau::get(nt, kids.data(), kids.size()));
	const auto& oop = tau::get(out)[0];
	// The new operands can fold the operator away: G((O G a) -> G a) is
	// G(G a -> G a), which is built as T.
	if (!oop.is(nt)) return out;
	if (nt == tau::wff_since || nt == tau::wff_trigger) {
		if (!past_operands_read_future<node>(oop)) return out;
		tref psi = oop.second();
		// Replace φ S ψ by ψ when truth persists for ψ, and φ T ψ by ψ
		// when falsity persists for ψ.
		if (keeps_value<node>(psi, nt == tau::wff_since)) return psi;
		// At step 0 both reduce to ψ@0.
		if (at_start && is_read_at_one_step<node>(psi)) return psi;
		return out;
	}
	if (nt == tau::wff_always && at_start) {
		tref body = oop.first();
		if (tref sep = separate_once_under_always<node>(body)) return sep;
		// G(c1 && c2) is G c1 && G c2
		const auto& bt = tau::get(body);
		if (!bt.child_is(tau::wff_and)) return out;
		trefs parts;
		bool any = false;
		for (size_t i = 0; i < bt[0].children_size(); ++i) {
			tref g = tau::build_wff_always(bt[0].child(i));
			tref s = rewrite_past_over_future_rec<node>(g, true);
			if (s != g) any = true;
			parts.push_back(s);
		}
		if (any) return tau::build_wff_and(parts);
	}
	return out;
}

/** @internal @copydoc rewrite_past_over_future @endinternal */
template <NodeType node>
tref rewrite_past_over_future(tref fm, bool at_start) {
	if (!has_past_operators<node>(fm)) return fm;
	// every identity removes a past operator and adds none
	for (;;) {
		tref next = rewrite_past_over_future_rec<node>(fm, at_start);
		if (next == fm || !has_past_operators<node>(next)) return next;
		fm = next;
	}
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__
