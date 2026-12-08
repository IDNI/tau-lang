#include <iostream>
// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_normalization.tmpl.h - Guard-to-ABA, feasibility, oracle, consistency, S/T compile
// Split from ltl_aba.tmpl.h for readability.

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
	// the skeleton (a bit of the step counter, a tester, ...). The strategy assigns it consistently at runtime, so its literal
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
// aba_synthesis_feasible (before ltlsynt) quantifies inputs universally,
// the rest existentially, since the env picks inputs adversarially.
// aba_existential_feasible (the oracle) quantifies everything existentially,
// since a guard's own inputs already hold when it fires.
//
// Both rest on a tri-state check, where nullopt means the solver could not
// decide. A caller that adds a constraint or drops a product on
// infeasibility reads undecided as feasible (the `_feasible` functions); a
// caller that accepts an edge on feasibility reads it as infeasible
// (`aba_existential_proven_feasible`).

// ── Mechanism 1(a) shadow crosscheck (ocLTL runtime-alignment design) ───────
//
// phi_delta(sigma,rho,D) decides whether some tau EXACTLY EQUALS the given
// sigma/rho (Def. 3's "P_σ(m,x)"), so phi_delta_direct(allfalse,allfalse,D=1)
// disagrees with the solver whenever an atom is a genuine constraint (it
// forces a minterm to zero, contradicting the independent all-false type).
// Wired SHADOW-ONLY: the solver's answer stays authoritative; this only
// measures the agreement rate via ocltl_swap_stats/ocltl_swap_crosscheck.
// Agreement counters of the shadow crosscheck; the eligibility and agreement
// counts move only while the crosscheck is enabled.
struct ocltl_swap_counters {
	std::atomic<size_t> total_calls{0}; // aba_existential_feasible's compute() ran (always counted, cheap)
	std::atomic<size_t> eligible{0};    // fm matched match_ocltl_swap_shape (crosscheck-gated)
	std::atomic<size_t> ineligible{0};  // fm did not match (shape or BA gate; crosscheck-gated)
	std::atomic<size_t> agree{0};       // closed form == solver, among eligible
	std::atomic<size_t> disagree{0};    // closed form != solver, among eligible
};

// The process-wide counters of the shadow crosscheck.
inline ocltl_swap_counters& ocltl_swap_stats() {
	static ocltl_swap_counters c;
	return c;
}

// Gated by phi-delta-crosscheck: on a shape match, compares the
// closed form against the solver's result and logs any disagreement (LOG
// channel, never stdout, see AGENTS.md) -- never changes the returned value.
// A match that could not be decided counts as ineligible; its report is
// returned as warnings, since the shadow check is not the answer.
template <NodeType node>
static report ocltl_swap_crosscheck(tref fm, bool solver_result) {
	if (!phi_delta_crosscheck_param) return {};
	auto matched = match_ocltl_swap_shape<node>(fm);
	if (!matched.has_value() || !matched.value()) {
		ocltl_swap_stats().ineligible.fetch_add(1, std::memory_order_relaxed);
		report undecided = std::move(matched).report();
		undecided.demote_errors_to_warnings();
		return undecided;
	}
	report rep = matched.report();
	const std::optional<ocltl_swap_match>& match = matched.value();
	ocltl_swap_stats().eligible.fetch_add(1, std::memory_order_relaxed);
	size_t k_sigma = match->dims.d_m + match->dims.d_x;
	bool closed_form = ocltl_phi_delta_exists(
		match->dims, match->atoms, match->D);
	if (closed_form == solver_result) {
		ocltl_swap_stats().agree.fetch_add(1, std::memory_order_relaxed);
	} else {
		ocltl_swap_stats().disagree.fetch_add(1, std::memory_order_relaxed);
		LOG_ERROR << "[ocltl_phi_delta swap] DISAGREEMENT: solver="
			<< solver_result << " closed_form=" << closed_form
			<< " k_sigma=" << k_sigma << " k_rho=" << match->dims.d_y
			<< " |atoms|=" << match->atoms.size() << " D=" << match->D
			<< " fm=" << LOG_FM(fm);
	}
	return rep;
}

// ── LT-4: joint satisfiability of a conjunction of qlt order atoms ───────────
//
// `aba_existential_feasible`'s qlt fast path eliminates each free variable
// SEPARATELY against the original formula, and `qlt_dlo_qe` only detects a
// contradiction when the same subtree bounds the eliminated variable from both
// sides.  A transitivity chain over three or more variables —
// `o1 < o2 ∧ o2 < o3 ∧ ¬(o1 < o3)` — therefore survives every single
// elimination while being jointly UNSAT, so the oracle passes an infeasible
// strategy edge and the specification comes back falsely REALIZABLE.
//
// `qlt_dlo_qe`'s API returns an interval, not a residual formula, so the
// "eliminate sequentially, substituting the residual" variant of the fix is not
// available.  Instead: qlt's comparisons are a dense linear order, and a
// conjunction of order literals over one is unsatisfiable exactly when the
// implied ≤-graph contains a cycle carrying at least one strict edge.  Build
// that graph over the atoms' operand subtrees — structurally equal operands are
// interned to the same tref, so identity is the right key — and close it.
//
// The check is ONE-DIRECTIONAL by construction: `true` means "provably UNSAT",
// `false` means only "not proven UNSAT".  Disjunctions, `≠` literals and order
// facts between distinct constants are ignored, which can only ever hide a
// contradiction (making the caller fall through to the general solver), never
// invent one.  That is the safe direction: a spurious "infeasible" would turn
// into a spurious UNREALIZABLE verdict.
template <NodeType node>
static bool qlt_order_conj_unsat(tref fm) {
	using tau = tree<node>;

	// Term identity MUST be structural, not tref identity.  `o1[t]:qlt`
	// occurring in `o1 < o2` and again in `!(o1 < o3)` is the same term but not
	// necessarily the same tref — that is exactly why the codebase carries
	// `subtree_map` / `subtree_set` (see extract_data_atoms' "structural
	// equality (subtree_equals)" note, and `qlt_dlo_qe`, which only detects
	// `fv < var && var < fv` across two atoms because its endpoint sets are
	// `subtree_set`).  Keying by raw tref turned the three chain variables into
	// six disconnected graph nodes, so no cycle could ever close.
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
		// wff_and / wff_or are N-ARY: `A && B && C` is ONE node with three
		// children, not a nested pair.  Reading only first()/second() silently
		// dropped every conjunct past the second, which is precisely long
		// enough to hide a three-variable transitivity chain.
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
		switch (op) {
		case tau::bf_lt:    rel = 2;              break;  // l <  r
		case tau::bf_lteq:  rel = 1;              break;  // l <= r
		case tau::bf_gt:    rel = 2; flip = true; break;  // r <  l
		case tau::bf_gteq:  rel = 1; flip = true; break;  // r <= l
		case tau::bf_eq:    rel = 3;              break;  // l == r
		case tau::bf_nlt:   rel = 1; flip = true; break;  // !(l<r)  ≡ r <= l
		case tau::bf_nlteq: rel = 2; flip = true; break;  // !(l<=r) ≡ r <  l
		case tau::bf_ngt:   rel = 1;              break;  // !(l>r)  ≡ l <= r
		case tau::bf_ngteq: rel = 2;              break;  // !(l>=r) ≡ l <  r
		default:            return;                       // incl. bf_neq
		}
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

#ifdef TAU_CACHE
// The decided answers of one feasibility check, named by `Tag`. The verdict
// depends on the QE free-variable cap and on how the algebras decide the
// atoms, so a change of the verdict budgets or of the pack's options
// clears it.
template <NodeType node, typename Tag>
static subtree_unordered_map<node, bool>& feasibility_cache() {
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
	return cache;
}
#endif // TAU_CACHE

// is_non_temp_nso_satisfiable of `f`, its report appended to `r`; nullopt
// when it gives no answer, whose errors are then warnings: a later, larger
// budget may decide it.
template <NodeType node, typename R>
static std::optional<bool> decided_satisfiability(tref f, R& r) {
	auto sat = is_non_temp_nso_satisfiable<node>(f);
	if (sat.has_value()) {
		bool v = sat.value();
		r.append(std::move(sat).report());
		return v;
	}
	report cand = std::move(sat).report();
	cand.demote_errors_to_warnings();
	r.append(std::move(cand));
	return std::nullopt;
}

// Tri-state existential satisfiability of fm, all of its variables existential:
// true / false when decided, nullopt when the solver could not decide. A
// decided answer is cached (under TAU_CACHE) until the verdict budgets or the
// pack's options change.
template <NodeType node>
static result<std::optional<bool>> aba_existential_feasibility(tref fm) {
	using tau = tree<node>;
	result<std::optional<bool>> r;
	if (tau::get(fm).equals_T()) return r.with_value(true);
	if (tau::get(fm).equals_F()) return r.with_value(false);
#ifdef TAU_CACHE
	struct existential;
	auto& cache = feasibility_cache<node, existential>();
	if (auto it = cache.find(fm); it != cache.end())
		return r.with_value(it->second);
#endif // TAU_CACHE
	auto compute = [&]() -> std::optional<bool> {
		// Over a non-aba omcat theory, ask that theory per free variable
		// rather than the general satisfiability path below.
		//
		// LT-4: a per-variable check alone is not enough -- "every variable
		// is individually non-empty" is NOT joint satisfiability.  The
		// per-variable elimination only detects a contradiction when the
		// same subtree appears as both a lower and an upper bound of the
		// variable being eliminated, so a transitivity chain over three or
		// more omcat variables — `o1<o2 ∧ o2<o3 ∧ ¬(o1<o3)` — survives every
		// single elimination while being jointly UNSAT.  The oracle would
		// then pass an infeasible strategy edge and report a false
		// REALIZABLE.
		//
		// Two complementary guards are applied:
		//   * `qlt_order_conj_unsat` proves joint UNSAT for order chains --
		//     it is what actually catches the transitivity case, since
		//     neither the per-variable QE nor `is_non_temp_nso_satisfiable`
		//     does; despite its name it is pack-generic (any dense-order
		//     omcat family), not qlt-specific;
		//   * the free-variable cap below keeps the per-variable path from
		//     claiming SAT in the ≥3-variable cases it cannot decide.
		// With at most two free variables the residual after eliminating one
		// is a constraint on a single remaining variable, so per-variable
		// emptiness and joint emptiness coincide and the fast path is exact.
		// Above that we fall through to the general solver.
		//
		// The cap is a runtime parameter, not a compile-time constant:
		// `--ltl-qe-max-vars` / `set ltl-qe-max-vars` /
		// `api::set_ltl_qe_max_vars` / TAU_LTL_QE_MAX_VARS (default 2;
		// see ltl_qe_max_vars() in ltl_aba_limits.h).

		// Joint check first: it is the only thing that catches a
		// transitivity chain, and it is exact when it fires.
		if (qlt_order_conj_unsat<node>(fm)) return false;

		const trefs& free_vars = tau::get(fm).get_free_vars();
		const size_t qe_max_vars = ltl_qe_max_vars();
		if (!free_vars.empty() && free_vars.size() <= qe_max_vars) {
			bool all_omcat = true;
			for (tref v : free_vars)
				if (!pack_type_is_non_aba_omcat<node>(
					tree<node>::get(v).get_ba_type()))
						{ all_omcat = false; break; }
			if (all_omcat) {
				bool all_determined = true;
				for (tref v : free_vars) {
					if (auto sat = pack_omcat_qe<node>(
						tree<node>::get(v).get_ba_type(), v, fm);
						sat)
					{
						if (!*sat) return false;
					} else { all_determined = false; break; }
				}
				if (all_determined) return true;
			}
		}
		// A free variable whose algebra can always satisfy its own outputs
		// makes the formula feasible without asking the solver. Joint
		// constraints on such a variable are not what this shortcut
		// decides: the normalizer collapses `o = p && o = q` (and the
		// input-bearing shapes take the solver path). What it does assume is that every
		// literal of an oracle algebra (nlang) denotes a non-empty
		// element; offline, nothing checks emptiness. Say so once.
		// a data subformula may also read a type that is not always
		// satisfiable, which then decides
		const trefs& vars = tau::get(fm).get_free_vars();
		const bool every_var_satisfiable = std::ranges::all_of(vars,
			[](tref v) { return pack_type_output_always_satisfiable<node>(
				tree<node>::get(v).get_ba_type()); });
		for (tref v : vars)
			if (pack_type_output_always_satisfiable<node>(
				tree<node>::get(v).get_ba_type())
				&& (!ltl_subformula_propositions() || every_var_satisfiable))
			{
				static bool warned = false;
				if (!warned) {
					warned = true;
					auto nm = get_ba_type_name<node>(
						tree<node>::get(v).get_ba_type());
					std::string type_s = nm.has_value()
						? nm.value() : std::string("INVALID");
					report cand = std::move(nm).report();
					cand.demote_errors_to_warnings();
					r.append(std::move(cand));
					TAU_LOG_WARNING << "[ltl_aba] a " << type_s
						<< " output atom is taken as feasible: the "
						"algebra declares its outputs always "
						"satisfiable, so the emptiness of its "
						"literals is assumed, not checked";
				}
				return true;
			}
		return decided_satisfiability<node>(fm, r);
	};
	ocltl_swap_stats().total_calls.fetch_add(1, std::memory_order_relaxed);
	std::optional<bool> result = compute();
	// an undecided check may be decided by a later, larger budget
	if (!result) return r.with_value(std::nullopt);
	// shadow-only, see the note above
	r.append(ocltl_swap_crosscheck<node>(fm, *result));
#ifdef TAU_CACHE
	cache.emplace(fm, *result);
#endif // TAU_CACHE
	return r.with_value(result);
}

// The decided answer of a feasibility check, or `undecided` when the check
// gave no answer or failed; a failed check is logged as a rejected
// candidate.
template <NodeType node>
static result<bool> feasibility_or(tref fm,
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

// An io_var of an input stream: marked as one, or, where no direction was
// set (a bare formula), named like one, as is_pure_input_atom reads it.
template <NodeType node>
static bool is_input_stream(tref v) {
	return io_var_direction<node>(tree<node>::trim(v)) == 1;
}

// ── Guard feasibility: whether a strategy guard is ABA-feasible ──────────────
//
// A guard g(i, o) is feasible if there exists some concrete (i, o) satisfying
// it — i.e., existential satisfiability.  Each edge in a Mealy strategy fires
// CONDITIONALLY (for specific input values), so the oracle's job is only to
// verify ABA consistency at that edge, not to prove global synthesis-feasibility.

// Per-product literal record.  `atom` is the underlying comparison, so
// that the BA type and the pure-input classification are read off the atom
// rather than off its negation.
template <NodeType node>
struct guard_lit { tref lit; tref atom; bool pure_input; };

// One live product of a guard: its literals, the pure-input ones among them,
// and whether the whole product is (provably) feasible.
template <NodeType node>
struct guard_product {
	std::vector<guard_lit<node>> lits;
	trefs input_lits;     // pure-input literals (sorted for subset tests)
	bool feasible = false;
};

// ── independence of propositions ─────────────────────────────────────────────

// One class per formula of @p fs: formulas of different classes are
// independent (they share no stream, closed transitively). Under
// `ltl-propositions atoms` the class is the BA type id.
template <NodeType node>
static std::vector<size_t> independence_classes(const trefs& fs) {
	std::vector<size_t> cls(fs.size());
	if (!ltl_subformula_propositions()) {
		for (size_t i = 0; i < fs.size(); ++i)
			cls[i] = find_ba_type<node>(fs[i]);
		return cls;
	}
	std::vector<size_t> up(fs.size());
	for (size_t i = 0; i < fs.size(); ++i) up[i] = i;
	auto find = [&](size_t i) {
		while (up[i] != i) i = up[i] = up[up[i]];
		return i;
	};
	std::map<std::string, size_t> owner;
	for (size_t i = 0; i < fs.size(); ++i)
		for (const auto& n : formula_value_names<node>(fs[i])) {
			auto [it, fresh] = owner.try_emplace(n, i);
			if (!fresh) up[find(i)] = find(it->second);
		}
	for (size_t i = 0; i < fs.size(); ++i) cls[i] = find(i);
	return cls;
}

// Conjunction of plain formulas (no guard_lit/pick indirection), partitioned
// by BA type unless every formula shares one type -- different types are
// independent, so each gets its own solver call. The guard_lit overload
// below handles the pick-and-classify-by-atom shape the guard walks have.
// `proven` reads an undecided check as infeasible, for
// a caller that accepts an edge on a feasible answer.
template <NodeType node>
static result<bool> guard_conj_feasible(const trefs& fs, bool single_type,
	bool proven = false)
{
	using tau = tree<node>;
	result<bool> r;
	auto feasible = [proven](tref f) {
		return proven ? aba_existential_proven_feasible<node>(f)
			: aba_existential_feasible<node>(f);
	};
	if (single_type) {
		tref conj = tau::_T();
		for (tref f : fs) conj = tau::build_wff_and(conj, f);
		return feasible(conj);
	}
	std::map<size_t, tref> per_type;
	const auto cls = independence_classes<node>(fs);
	for (size_t i = 0; i < fs.size(); ++i) {
		auto [it, ins] = per_type.try_emplace(cls[i], tau::_T());
		it->second = tau::build_wff_and(it->second, fs[i]);
	}
	for (auto& [tid, conj] : per_type) {
		TAU_TRY(bool ok, feasible(conj));
		if (!ok) return r.with_value(false);
	}
	return r.with_value(true);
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
// that does not read, or expands past `ltl_guard_max_cubes`, is an error.
template <NodeType node>
static result<std::vector<guard_product<node>>> build_guard_live_products(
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
	auto cubes = hoa_label::to_dnf(*lab);
	if (!cubes) return r.with_error(code::parse_error,
		"a strategy edge label does not expand within "
		"ltl-guard-max-cubes cubes",
		{{label::value, truncate_for_message(guard_label)},
		 {label::limit, ltl_guard_max_cubes()}});
	if (dead_guard) *dead_guard = cubes->empty();
	const std::vector<tref> atom_of = ap_atoms(aps, atoms);

	std::vector<guard_product<node>> live;
	for (const auto& cube : *cubes) {
		guard_product<node> p;
		for (const auto& l : cube) {
			tref atom = l.ap < atom_of.size() ? atom_of[l.ap] : nullptr;
			if (!atom) continue;                // bookkeeping AP
			tref lit = l.pos ? atom : tau::build_wff_neg(atom);
			const bool pure_input = is_pure_input_atom<node>(atom);
			p.lits.push_back({lit, atom, pure_input});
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
		std::sort(p.input_lits.begin(), p.input_lits.end());
		live.push_back(std::move(p));
	}
	return r.with_value(std::move(live));
}

// Maps a guard literal to its user-facing (proposition name, positive?) pair,
// looked up by its underlying atom; nullopt if the atom has no such name.
template <NodeType node>
static std::optional<std::pair<std::string, bool>> name_literal(
    const guard_lit<node>& gl,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	const auto& lt = tau::get(gl.lit);
	const bool positive = !(lt.has_child() && lt[0].value.nt == tau::wff_neg);
	auto it = std::find_if(atoms.begin(), atoms.end(),
		[&](const std::pair<tref, std::string>& a) {
			return tau::subtree_equals(a.first, gl.atom);
		});
	if (it == atoms.end()) return std::nullopt; // no user-facing name
	return std::make_pair(it->second, positive);
}


// The deepest lookback among `atoms`: how many steps into the past an atom
// reads, counted from the step it is read at.
template <NodeType node>
static int_t max_atom_lookback(
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	int_t m = 0;
	for (auto& [a, _] : atoms) m = std::max(m, body_max_shift<node>(a));
	return m;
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
// `x = 1` form one class. One proposition then stands for the class: a
// proposition of each multiplies the propositions of the skeleton, which
// the game of the skeleton pays for exponentially. Each atom maps
// straight to the kept one, never through another member. The negation is
// built and placed with hooks off: they would fold it back into an atom.
template <NodeType node>
static result<tref> merge_complementary_atoms(tref fm) {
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

// ── held copies of fixed steps read beside step t ─────────────────────────
// A comparison reading a fixed step x[k] and step t together, such as
// o3[t] = i1[0], compares data of two steps, so no bit can stand for x[k].
// Each such x[k] gets a hidden output stream h of its type that copies it at
// step k and keeps it: G([t = k] -> h[t] = x[t]) && G([t > k] -> h[t] =
// h[t-1]). From step k on the comparison reads h[t]; at a step j before k it
// reads x[t+(k-j)], the value k-j steps later, and shift_forward_references
// delays its clause as it does one written so. A strategy thus never commits
// to an input before the environment gives it. The name starts with
// o__ltl_ctr, so the run and the generated program keep the stream internal.
// A forward reference is refused in a clause with since or trigger, so in
// a formula with one, a comparison reading a later fixed step of a
// bitvector of at most ltl-fixed-step-split-max-bits bits is split into the
// values of the fixed step instead, c(x[k]) = OR_v (x[k] = v && c(v)), whose
// x[k] = v the step counter latches.
// Returns @p fm unchanged when it has no such comparison.
template <NodeType node>
static result<tref> hold_fixed_steps_beside_relative(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	auto mixed = [](tref n) {
		if (!is_aba_comparison<node>(n)) return false;
		bool fixed = false, relative = false;
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
			(is_io_initial<node>(v) ? fixed : relative) = true;
		return fixed && relative;
	};
	trefs comparisons = tau::get(fm).select_all(mixed);
	if (comparisons.empty()) return r.with_value(fm);

	auto parse = [&](const std::string& txt, size_t start) -> result<tref> {
		result<tref> rr;
		typename tau::get_options opts;
		opts.parse.start = start;
		auto parsed = rr.merge_take(tau::get(txt, std::move(opts)));
		if (!parsed) return rr;
		if (!*parsed) return rr.with_error(code::internal_error,
			"a held copy of a fixed step does not parse",
			{{label::value, truncate_for_message(txt)}});
		return rr.with_value(resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), *parsed));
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
	// the type annotation printed after a variable, ":bv[2]"
	auto type_of = [](tref v) {
		const std::string txt = tau::get(v).to_str();
		const size_t at = txt.find(':');
		return at == std::string::npos ? std::string() : txt.substr(at);
	};

	// the width of a bitvector type ":bv[w]", 0 for any other type
	auto bv_width = [](const std::string& type) -> int_t {
		if (!type.starts_with(":bv[") || type.back() != ']') return 0;
		return (int_t) std::stoi(type.substr(4, type.size() - 5));
	};
	const bool has_past = tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger);
	}) != nullptr;
	// c with each of its fixed steps replaced by each value it can take
	auto split_values = [&](tref c) -> result<tref> {
		result<tref> rr;
		trefs fixed;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) fixed.push_back(v);
		trefs cases{ c };
		for (tref v : fixed) {
			const std::string type = type_of(v);
			const std::string at = get_var_name<node>(v) + "["
				+ std::to_string(get_io_time_point<node>(v)) + "]" + type;
			trefs next;
			for (int_t value = 0; value < (int_t(1) << bv_width(type));
				++value)
			{
				const std::string constant = "{" + std::to_string(value)
					+ "}" + type;
				auto is_value = rr.merge_take(parse(at + " = " + constant,
					tau::wff));
				if (!is_value) return rr;
				auto term = rr.merge_take(parse(constant, tau::bf));
				if (!term) return rr;
				for (tref cs : cases) {
					subtree_map<node, tref> m{ { v, *term } };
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

	struct held { std::string name, type, hold; int_t k; tref var; };
	std::map<std::string, held> holds; // by "name[k]"
	subtree_map<node, tref> rewritten;
	for (tref c : comparisons) {
		if (has_past) {
			bool later = false, small = true;
			for (tref v : tau::get(c).select_top(
				is_child<node, tau::io_var>))
			{
				if (!is_io_initial<node>(v)) continue;
				later = later || get_io_time_point<node>(v) > 0;
				const int_t w = bv_width(type_of(v));
				small = small && w > 0
					&& (size_t) w <= ltl_fixed_step_split_max_bits();
			}
			if (later && small) {
				TAU_TRY(rewritten[c], split_values(c));
				LOG_DEBUG << "Comparison of a fixed step and step t split "
					"into the values of the fixed step: "
					<< LOG_FM(rewritten[c]);
				continue;
			}
		}
		std::vector<std::pair<tref, std::string>> fixed; // node, key
		int_t K = 0;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)) continue;
			const std::string& name = get_var_name<node>(v);
			const int_t k = get_io_time_point<node>(v);
			const std::string key = name + "[" + std::to_string(k) + "]";
			if (!holds.count(key)) {
				held h{ name, type_of(v), "o__ltl_ctr_hold"
					+ std::to_string(holds.size()) + "__", k, nullptr };
				TAU_TRY(h.var, variable(h.hold + "[t]" + h.type));
				holds.emplace(key, std::move(h));
			}
			fixed.emplace_back(v, key);
			K = std::max(K, k);
		}
		// the comparison as read at step j: a step reached reads its hold,
		// a later one the value it will have
		auto at_step = [&](int_t j) -> result<tref> {
			result<tref> rr;
			subtree_map<node, tref> m;
			for (auto& [v, key] : fixed) {
				const held& h = holds.at(key);
				if (h.k <= j) { m[v] = h.var; continue; }
				auto ahead = rr.merge_take(variable(h.name + "[t+"
					+ std::to_string(h.k - j) + "]" + h.type));
				if (!ahead) return rr;
				m[v] = *ahead;
			}
			return rr.with_value(rewriter::replace<node>(c, m));
		};
		TAU_TRY(tref read, at_step(K));
		if (K > 0) {
			TAU_TRY(tref from_k, parse("[t >= " + std::to_string(K) + "]",
				tau::wff));
			read = tau::build_wff_and(from_k, read);
			for (int_t j = 0; j < K; ++j) {
				TAU_TRY(tref at_j, parse("[t = " + std::to_string(j) + "]",
					tau::wff));
				TAU_TRY(tref cj, at_step(j));
				read = tau::build_wff_or(read, tau::build_wff_and(at_j, cj));
			}
		}
		rewritten[c] = read;
		LOG_DEBUG << "Comparison of a fixed step and step t read through "
			"held copies: " << LOG_FM(read);
	}
	tref out = rewriter::replace<node>(fm, rewritten);
	for (auto& [key, h] : holds) {
		const std::string k = std::to_string(h.k);
		const std::string hold_t = h.hold + "[t]" + h.type;
		TAU_TRY(tref def, parse("G([t = " + k + "] -> " + hold_t + " = "
			+ h.name + "[t]" + h.type + ") && G([t > " + k + "] -> "
			+ hold_t + " = " + h.hold + "[t-1]" + h.type + ")", tau::wff));
		out = tau::build_wff_and(out, def);
	}
	return shift_forward_references<node>(out);
}

// ── step-counter encoding of positional atoms (max-position hoisting) ──
// A binary step counter guards each hoisted conjunct C (collect_hoist_
// conjuncts) at its own max position k_max: io_var x[j] in C becomes x[t]
// (j==k_max) or x[t-(k_max-j)], reparsed as C', guarded by
// G(minterm(k_max) -> C').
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
static result<std::string> apply_step_counter_encoding(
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
				k_max[c] = std::max(k_max[c], atom_max_position<node>(a));
		max_pos = std::max(max_pos, k_max[c]);
	}
	for (tref a : latch_atoms)
		max_pos = std::max(max_pos, atom_max_position<node>(a));
	out_max_pos = max_pos;

	const int_t clamp = max_pos + 1; // parked state, held forever past the trace
	// w bits count 0..clamp. `<= clamp` states that bound directly: in the
	// form `< clamp + 1` gcc must assume that the + 1 does not overflow.
	size_t w = 1;
	while ((int_t(1) << w) <= clamp) ++w;

	std::vector<std::string> bits(w);
	for (size_t b = 0; b < w; ++b)
		bits[b] = "o__ltl_ctr" + std::to_string(b) + "__";
	for (auto& b : bits) output_props.push_back(b);
	counter_bits = bits;

	auto minterm = [&](int_t value) {
		std::string body;
		for (size_t b = 0; b < w; ++b) {
			if (!body.empty()) body += " & ";
			body += ((value >> b) & 1) ? bits[b] : ("!" + bits[b]);
		}
		return body;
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

	// Rewrites name[j] to name[t] (j==km) or name[t-(km-j)] textually, over
	// every positional io_var found directly on `n` (not via `atoms`, which
	// may already have dropped it for an earlier conjunct). A match must
	// start a name: `o1[2]` inside `xo1[2]` is another stream.
	auto relativize_text = [&](tref n, int_t km) -> result<tref> {
		result<tref> rr;
		std::string txt = tau::get(n).to_str();
		auto name_char = [](char c) {
			return std::isalnum((unsigned char)c) || c == '_';
		};
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)) continue;
			const std::string& vname = get_var_name<node>(v);
			int_t j = get_io_time_point<node>(v);
			std::string from = vname + "[" + std::to_string(j) + "]";
			std::string to = (j == km) ? (vname + "[t]")
			    : (vname + "[t-" + std::to_string(km - j) + "]");
			size_t at = 0;
			while ((at = txt.find(from, at)) != std::string::npos) {
				if (at > 0 && name_char(txt[at - 1])) {
					at += from.size();
					continue;
				}
				txt.replace(at, from.size(), to);
				at += to.size();
			}
		}
		typename tau::get_options opts;
		opts.parse.start = tau::wff;
		auto rel = rr.merge_take(tau::get(txt, std::move(opts)));
		if (!rel) return rr;
		if (!*rel) return rr.with_error(code::internal_error,
			"step-counter encoding: the relativized atom does not parse",
			{{label::value, truncate_for_message(txt)}});
		// A bare wff parse leaves io_vars unclassified (transform_io_var
		// later rejects that); resolve them here by name-prefix
		// direction, the way build_carrier_eq_aux does.
		return rr.with_value(resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), *rel));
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
		case tau::wff_neg:
			return "!" + build_guard_skel(inner.first());
		case tau::wff_and:
		case tau::wff_or: {
			// N-ary: every child, not only the first two
			const std::string op = nt == tau::wff_and ? " & " : " | ";
			std::string out;
			for (size_t i = 0; i < inner.children_size(); ++i)
				out += (i ? op : "") + build_guard_skel(inner.child(i));
			return "(" + out + ")";
		}
		case tau::wff_xor:
			return "(" + build_guard_skel(inner.first())
			     + " ^ " + build_guard_skel(inner.second()) + ")";
		case tau::wff_imply:
			return "(" + build_guard_skel(inner.first())
			     + " -> " + build_guard_skel(inner.second()) + ")";
		case tau::wff_equiv:
			return "(" + build_guard_skel(inner.first())
			     + " <-> " + build_guard_skel(inner.second()) + ")";
		case tau::wff_rimply:
			return "(" + build_guard_skel(inner.second())
			     + " -> " + build_guard_skel(inner.first()) + ")";
		case tau::wff_conditional:
			return "((" + build_guard_skel(inner.first())
			     + " -> " + build_guard_skel(inner.second())
			     + ") & (!" + build_guard_skel(inner.first())
			     + " -> " + build_guard_skel(inner.third()) + "))";
		case tau::constraint:
			return ctn_holds_at<node>(t.first(), ctn_step) ? "1" : "0";
		default:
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
	auto guard_skel = [&](tref C) -> result<std::string> {
		result<std::string> rr;
		int_t last = -1;
		for (tref ctn : tau::get(C).select_top(is<node, tau::constraint>)) {
			const auto& ct = tau::get(ctn);
			last = std::max(last, get_payload_int<node>(
				ct[0][0].is(tau::num) ? ct[0][0] : ct[0][1]));
		}
		std::string out;
		for (ctn_step = 0; ctn_step <= last + 1; ++ctn_step) {
			std::string s = build_guard_skel(C);
			if (last < 0) { out = std::move(s); break; }
			out += (out.empty() ? "" : " & ") + s;
		}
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
		auto rel_o = rr.merge_take(relativize_text(orig_pos_atoms[oi], km));
		if (!rel_o) return rr;
		tref rel = *rel_o;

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
			// gated to that step: elsewhere a strategy's value for it
			// claims nothing about the data.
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
		TAU_TRY(std::string guarded, guard_skel(C));
		extra += " & G((" + minterm(km) + ") -> " + guarded + ")";
	}

	if (!latch_atoms.empty()) {
		// counter value >= k: no minterm of a value below k
		auto at_least = [&](int_t k) {
			std::string below;
			for (int_t v = 0; v < k; ++v)
				below += (below.empty() ? "" : " | ") + ("(" + minterm(v) + ")");
			return below.empty() ? std::string("1") : "!(" + below + ")";
		};
		for (size_t oi = 0; oi < orig_pos_atoms.size(); ++oi) {
			if (std::none_of(latch_atoms.begin(), latch_atoms.end(),
				[&](tref a) { return tau::subtree_equals(a,
					orig_pos_atoms[oi]); })) continue;
			const int_t k = atom_max_position<node>(orig_pos_atoms[oi]);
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

// Every relative io_var of `fm` moved `delta` steps later (x[t-j] becomes
// x[t-j+delta]), rebuilt in one spelling so that equal formulas compare
// equal; each variable keeps its input or output side. The caller keeps
// every shift >= 0.
template <NodeType node>
static tref shift_io_vars(tref fm, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		int_t sh = get_io_var_shift<node>(v) - delta;
		DBG(assert(sh >= 0);)
		size_t tid = find_ba_type<node>(v);
		const std::string& name = get_var_name<node>(v);
		m[v] = sh == 0
			? tau::trim(is_input_stream<node>(v)
				? tau::build_in_var_at_t(build_var_name<node>(name), tid)
				: tau::build_out_var_at_t(build_var_name<node>(name), tid))
			: tau::trim(is_input_stream<node>(v)
				? tau::build_in_var_at_t_minus(name, (size_t)sh, tid)
				: tau::build_out_var_at_t_minus(name, (size_t)sh, tid));
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// ── The skeleton and its strategy ────────────────────────────────────────────
//
// What build_ltl_skeleton gives, declared in ltl_aba.h: the atoms, the input
// and output props and the skeleton over them; with a strategy automaton
// once solve_ltl_aba has one.
template <NodeType node>
struct ltl_aba_solution {
	std::vector<std::pair<tref, std::string>> atoms;
	std::vector<std::string> input_props;
	std::vector<std::string> output_props;
	std::vector<int_t> step_guard_ks; // thresholds append_step_guard_drivers drove, ascending k
	std::string skeleton;         // the skeleton the game is built on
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
	// the counter's bits.
	std::map<std::string, std::set<int_t>> counter_gated_props;
	std::vector<std::string> counter_bits;
	// Set for the Mealy view of a strategy of the data game
	// (code_strategy::build_mealy): its atoms are read at the absolute step
	// played, from step 0 on, and `history`, a conjunction of atoms over
	// the steps before 0, gives the values the strategy starts from.
	bool data_game = false;
	std::vector<tref> history;
};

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
			std::cerr << "[dgtrace] eliminate FAILED (" << (!n.has_value() ? "error" : !n.value() ? "null" : "quantifier left") << ") on: " << tau::get(fm).to_str() << "\n";
			if (n.has_value() && n.value()) std::cerr << "[dgtrace]   left: " << tau::get(n.value()).to_str() << "\n";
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
					auto nl = name_literal<node>(gl, sol.atoms);
					if (gl.pure_input || (nl && inputs.contains(nl->first)))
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
// the system sets without knowing the inputs to come, so is_ltl_aba_realizable
// reads it through two bounds. The identities below remove such an operator
// and keep the language of the formula, so the verdict stays exact. The
// positions are the steps of a trace, which starts at step 0: there is no
// step before it, and `φ S ψ`, `φ T ψ`, `O ψ` and `H ψ` are ψ at step 0.

template <NodeType node>
static bool is_antipersistent(tref fm);

// Whether @p fm stays true once true: fm@j implies fm@t for every t >= j.
// `G χ` is persistent for any χ, since a suffix of a suffix is a suffix.
// `F χ` is persistent when χ is: a witness k >= t stands at t, and a
// witness k < t gives χ@t. Conjunction, disjunction, the constants and
// `a -> b` with a antipersistent and b persistent keep it.
template <NodeType node>
static bool is_persistent(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return true;
	if (!t.has_child()) return false;
	const auto& op = t[0];
	switch (op.get_type()) {
	case tau::wff_always: return true;
	case tau::wff_sometimes: return is_persistent<node>(op.first());
	case tau::wff_neg: return is_antipersistent<node>(op.first());
	case tau::wff_and: case tau::wff_or:
		for (size_t i = 0; i < op.children_size(); ++i)
			if (!is_persistent<node>(op.child(i))) return false;
		return true;
	case tau::wff_imply: return is_antipersistent<node>(op.first())
		&& is_persistent<node>(op.second());
	case tau::wff_rimply: return is_persistent<node>(op.first())
		&& is_antipersistent<node>(op.second());
	default: return false;
	}
}

// Whether @p fm was true before whenever it is true: fm@t implies fm@j for
// every j <= t, that is, !fm is persistent. `F χ` is antipersistent for any
// χ, since a witness of t is a witness of every j <= t. `G χ` is
// antipersistent when χ is: χ@t gives χ at every k in [j, t). Conjunction,
// disjunction, the constants and `a -> b` with a persistent and b
// antipersistent keep it.
template <NodeType node>
static bool is_antipersistent(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return true;
	if (!t.has_child()) return false;
	const auto& op = t[0];
	switch (op.get_type()) {
	case tau::wff_sometimes: return true;
	case tau::wff_always: return is_antipersistent<node>(op.first());
	case tau::wff_neg: return is_persistent<node>(op.first());
	case tau::wff_and: case tau::wff_or:
		for (size_t i = 0; i < op.children_size(); ++i)
			if (!is_antipersistent<node>(op.child(i))) return false;
		return true;
	case tau::wff_imply: return is_persistent<node>(op.first())
		&& is_antipersistent<node>(op.second());
	case tau::wff_rimply: return is_antipersistent<node>(op.first())
		&& is_persistent<node>(op.second());
	default: return false;
	}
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
static void collect_disjuncts(tref fm, trefs& out) {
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
static tref rewrite_past_over_future_rec(tref fm, bool at_start) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || !t.has_child()) return fm;
	const auto& op = t[0];
	const auto nt = op.get_type();
	bool boolean = false;
	switch (nt) {
	case tau::wff_neg: case tau::wff_and: case tau::wff_or:
	case tau::wff_imply: case tau::wff_rimply: case tau::wff_equiv:
	case tau::wff_xor: case tau::wff_conditional:
		boolean = true;
		break;
	default: break;
	}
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
	if (nt == tau::wff_since || nt == tau::wff_trigger) {
		if (!past_operands_read_future<node>(oop)) return out;
		tref psi = oop.second();
		// φ S ψ ≡ ψ for persistent ψ: j = t witnesses ψ@t, and a witness
		// j <= t gives ψ@t. φ T ψ ≡ ψ for antipersistent ψ: j = t demands
		// ψ@t, and ψ@t gives ψ at every j <= t. O and H are the cases
		// φ = T.
		if (nt == tau::wff_since ? is_persistent<node>(psi)
			: is_antipersistent<node>(psi)) return psi;
		// at step 0 both are ψ@0: there is no step before it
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

// ── S/T compile-away pass ─────────────────────────────────────────────────────
//
// φ S ψ  ("φ Since ψ"): introduce auxiliary output o__ltl_s{k}__ with:
//   G(o__ltl_s{k}__[t]:C = {1}  ↔  (ψ[t]  ∨  (φ[t]  ∧  o__ltl_s{k}__[t-1]:C = {1})))
// and replace wff_since(φ,ψ) with the atom  o__ltl_s{k}__[t]:C = {1}, where C
// is the decision's Boolean carrier type (bool_carrier_type).
//
// φ T ψ  ("φ Trigger ψ") = ¬(¬φ S ¬ψ): rewrite and apply S.
//
// After the pass the formula no longer contains wff_since or wff_trigger, so it can
// be sent to ltlsynt.

// Build   name[t+shift]:<carrier> = {value}   (shift ≤ 0: -1 → t-1, 0 → t).
template <NodeType node>
static result<tref> build_carrier_eq_aux(const std::string& name, int shift, int value) {
	using tau = tree<node>;
	result<tref> r;
	assert(shift <= 0 && "build_carrier_eq_aux: shift must be <= 0 (past or current)");
	std::string t_str = (shift == 0) ? "t" : ("t-" + std::to_string(-shift));
	// The Boolean carrier's type, spelled in full — a bare name without its
	// parameter is rejected by the grammar. ONE width source — this
	// is the same carrier type seed_aux_lookback_bits builds its seed
	// values in, so the two never desynchronise.
	TAU_TRY(std::string type_str, get_ba_type_name<node>(
		get_ba_type_id<node>(bool_carrier_type<node>())));
	std::string expr = name + "[" + t_str + "]" + type_str + " = { "
	                 + std::to_string(value) + " }";
	typename tau::get_options opts;
	opts.parse.start = tau::wff;
	TAU_TRY(tref fm, tau::get(expr, std::move(opts)));
	// A bare wff parse never sets
	// the io_var input/output bit (that happens during spec parsing), leaving
	// these aux variables classified as neither, which transform_io_var and
	// existentially_quantify_output_streams both reject. Resolve them the way
	// get_nso_rr resolves a bare formula -- the "o" prefix marks them outputs.
	return r.with_value(resolve_io_vars<node>(
		*definitions<node>::instance().get_io_context(), fm));
}

// Recursively rewrite all wff_since / wff_trigger nodes; returns fm with each
// replaced by its auxiliary atom. Uses `counter` for fresh auxiliary names.
// `safety_invs` collects the tracking invariant G(curr ↔ rhs) of every S, and
// `unanchored_aux` its auxiliary, which the interpreter seeds to 0 at the
// first enforced step (S(-1) = false). The Boolean context of each S,
// including the obligation of a top-level one, is carried by the compiled
// formula that `ltl_to_safety_formula_full` wraps in G: a top-level S gives
// G(curr), so ψ holds at the first enforced step of its clause and ψ ∨ φ
// afterwards, with no condition on an absolute step its lookback may not
// reach.
template <NodeType node>
static result<tref> compile_since_trigger_rec(
    tref fm,
    int& counter,
    std::vector<tref>& safety_invs,
    std::vector<std::string>& unanchored_aux)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(fm);
	if (!t.has_child()) return r.with_value(fm);

	size_t nt = t[0].value.get_nt();
	auto rec = [&](tref n) {
		return compile_since_trigger_rec<node>(n, counter, safety_invs,
			unanchored_aux);
	};

	// wff_trigger: φ T ψ = ¬(¬φ S ¬ψ)
	//
	// Trigger semantics (past dual of Release):
	//   π,i ⊨ φ T ψ  iff  ∀ j ≤ i : ψ@j  ∨  ∃ k ∈ (j,i] : φ@k
	// j = i is in range and its excuse window (i,i] is empty, so φ T ψ at i
	// requires ψ at i unconditionally. S(-1) = false is exactly T(-1) = true.
	if (nt == tau::wff_trigger) {
		TAU_TRY(tref s_rewr, rec(tau::build_wff_since(
			tau::build_wff_neg(t[0].first()),
			tau::build_wff_neg(t[0].second()))));
		return r.with_value(tau::build_wff_neg(s_rewr));
	}

	// wff_since: φ S ψ
	if (nt == tau::wff_since) {
		tref phi = t[0].first();
		tref psi = t[0].second();
		TAU_TRY(phi, rec(phi));
		TAU_TRY(psi, rec(psi));

		// Fresh auxiliary output variable name (o-prefix → controllable output).
		std::string aux_name = "o__ltl_s" + std::to_string(counter++) + "__";

		// Atoms: aux[t]=1  and  aux[t-1]=1
		TAU_TRY(tref curr, build_carrier_eq_aux<node>(aux_name, 0, 1));
		TAU_TRY(tref prev, build_carrier_eq_aux<node>(aux_name, -1, 1));

		// Tracking relation: G(curr ↔ (ψ ∨ (φ ∧ prev))).
		tref rhs = tau::build_wff_or(psi, tau::build_wff_and(phi, prev));
		safety_invs.push_back(tau::build_wff_always(
			tau::build_wff_equiv(curr, rhs)));

		// LA-N3 — the anchor. `rhs` mentions aux[t-1], which nothing in
		// the formula constrains at the first enforced step: without an
		// anchor the system sets it to 1 and claims `φ S ψ` through the
		// `φ ∧ prev` arm although ψ never held. The interpreter seeds the
		// auxiliary to bv-0 at t = formula_time_point - 1
		// (`seed_since_aux_bits`) — the same memory pre-population the
		// Mealy state bits use: single-BA-type, no negative time index.
		//
		// Two other anchors do not work:
		//  - `curr@0 ↔ ψ@0` outside any `always` at absolute time 0 is a
		//    CROSS-BA-TYPE biconditional (`curr` is in the Boolean
		//    carrier, ψ in the user's BA); it made the interpreter reject a
		//    satisfiable spec in Debug and crash in Release.
		//  - `¬prev` as a non-G initial condition references the negative
		//    time index `aux[-1]`, which the interpreter's fixpoint
		//    pipeline mis-treats as a G-unrolled seed.
		unanchored_aux.push_back(aux_name);

		// Replace φ S ψ with curr ("since holds now").
		return r.with_value(curr);
	}

	// Recurse into operator children (covers wff_and, wff_or, wff_neg,
	// wff_sometimes, wff_until, wff_release, wff_weak_until, wff_always, etc.)
	const auto& op = t[0];
	size_t nc = op.children_size();
	if (nc == 0) return r.with_value(fm);
	trefs kids;
	kids.reserve(nc);
	for (size_t i = 0; i < nc; ++i) kids.push_back(op.child(i));
	trefs new_kids;
	new_kids.reserve(nc);
	bool changed = false;
	for (tref c : kids) {
		TAU_TRY(tref nc_, rec(c));
		if (nc_ != c) changed = true;
		new_kids.push_back(nc_);
	}
	if (!changed) return r.with_value(fm);
	if (nt == tau::wff_conditional)
		return r.with_value(tau::build_wff_conditional(
			new_kids[0], new_kids[1], new_kids[2]));
	return r.with_value(tau::get(tau::wff,
		tau::get(nt, new_kids.data(), new_kids.size())));
}

// Top-level S/T compilation pass.
// Returns {compiled_formula, safety_formula, unanchored_aux}.
//
// compiled_formula is fm with every S/T node replaced by its auxiliary atom,
// and fm unchanged when there are no S/T nodes.  It carries the spec's Boolean
// structure and nothing else; the per-operator relations travel in
// safety_formula, G(aux ↔ rhs) for every S (a T is ¬S).  Callers wrap the
// compiled formula themselves — `ltl_to_safety_formula_full` conjoins
// `G(compiled_formula)`.
// unanchored_aux: the auxiliary name of every S, which the interpreter seeds
//   to bv-0 at t = formula_time_point - 1 (seed_since_aux_bits), encoding
//   S(-1) = false / T(-1) = true.
template <NodeType node>
static result<std::tuple<tref, tref, std::vector<std::string>>>
compile_since_trigger(tref fm) {
	using tau = tree<node>;
	result<std::tuple<tref, tref, std::vector<std::string>>> r;
	if (!has_past_operators<node>(fm))
		return r.with_value(std::tuple{ fm, tau::_T(),
			std::vector<std::string>{} });

	std::vector<tref> safety_invs;
	std::vector<std::string> unanchored_aux;
	int counter = 0;
	TAU_TRY(tref compiled, compile_since_trigger_rec<node>(fm, counter,
		safety_invs, unanchored_aux));

	tref safety_fm = tau::_T();
	for (tref si : safety_invs)
		safety_fm = tau::build_wff_and(safety_fm, si);

	LOG_DEBUG << "Past operators S/T compiled away with " << counter
		<< " auxiliary variables: " << LOG_FM(compiled);
	return r.with_value(std::tuple{ compiled, safety_fm,
		std::move(unanchored_aux) });
}

} // namespace idni::tau_lang
