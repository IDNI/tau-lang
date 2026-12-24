// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_normalization.tmpl.h - Guard-to-ABA, feasibility, oracle, consistency, S/T compile
// Split from ltl_aba.tmpl.h for readability.

#ifndef __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__
#define __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// The value of a run of decimal digits; nullopt when `s` is not one or the
// value does not fit.
inline std::optional<size_t> parse_decimal_index(std::string_view s) {
	size_t v = 0;
	if (s.empty()) return std::nullopt;
	auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
	if (ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
	return v;
}

// One past the largest k of the `p<k>` proposition names in `atoms`.
inline size_t next_prop_index(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	size_t next = 0;
	for (auto& [_, name] : atoms)
		if (name.size() > 1 && name[0] == 'p')
			if (auto k = parse_decimal_index(
				std::string_view(name).substr(1)); k && *k < SIZE_MAX)
					next = std::max(next, *k + 1);
	return next;
}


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
// aba_synthesis_feasible (before ltlsynt) quantifies inputs universally,
// the rest existentially, since the env picks inputs adversarially.
// aba_existential_feasible (the oracle) quantifies everything existentially,
// since a guard's own inputs already hold when it fires.
//
// Both rest on a tri-state check, where nullopt means the solver could not
// decide. A caller that adds a constraint or drops a product on
// infeasibility reads undecided as feasible (the `_feasible` functions); a
// caller that accepts an edge on feasibility reads it as infeasible
// (`aba_existential_proven_feasible`). An UNREALIZABLE verdict may rest on
// either reading, so it sets ltl_verdict_undecided. It may not where the
// infeasible answer would only add a guarantee of the system or merge two
// propositions of the system: read as feasible, the check leaves the
// system a move the data may refuse, and a system that loses with that
// move loses without it. Such a caller passes `marks` false.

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

#ifdef TAU_CACHE
// The decided answers of one feasibility check, named by `Tag`. The verdict
// depends on how the algebras decide the atoms, so a change of the verdict
// budgets or of the pack's options clears it.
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

// The reports, as warnings, of the satisfiability checks that gave no answer
// in the current ltl_undecided_checks_scope. They explain only an UNKNOWN
// that rests on such a check (ltl_verdict_undecided), which takes them with
// take_undecided_checks; a decision that reaches a verdict drops them.
inline thread_local report ltl_undecided_checks;
inline thread_local size_t ltl_undecided_checks_depth = 0;

// Holds ltl_undecided_checks for one decision, beside its ltl_verdict_scope:
// a nested scope passes its reports on to the enclosing one, the outermost
// drops them.
struct ltl_undecided_checks_scope {
	report outer = std::exchange(ltl_undecided_checks, report{});
	ltl_undecided_checks_scope() { ++ltl_undecided_checks_depth; }
	~ltl_undecided_checks_scope() {
		if (--ltl_undecided_checks_depth) {
			outer.append(std::move(ltl_undecided_checks));
			ltl_undecided_checks = std::move(outer);
		} else ltl_undecided_checks = report{};
	}
	ltl_undecided_checks_scope(const ltl_undecided_checks_scope&) = delete;
	ltl_undecided_checks_scope& operator=(
		const ltl_undecided_checks_scope&) = delete;
};

// Moves the reports of the undecided checks of the current scope to @p r.
template <typename R>
static void take_undecided_checks(R& r) {
	r.append(std::exchange(ltl_undecided_checks, report{}));
}

// is_non_temp_nso_satisfiable of `f`, its report appended to `r`; nullopt
// when it gives no answer. A later check may still decide the formula, so
// that report is no part of `r`: its errors, as warnings, wait in
// ltl_undecided_checks for an UNKNOWN that rests on them.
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
	if (ltl_undecided_checks_depth)
		ltl_undecided_checks.append(std::move(cand));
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
	struct existential;
	auto& cache = feasibility_cache<node, existential>();
	if (auto it = cache.find(fm); it != cache.end())
		return r.with_value(it->second);
#endif // TAU_CACHE
	// Set when the answer rests on the assumption warned about below: such
	// an answer is not cached, or a later query that hits the cache would
	// get the verdict without the warning.
	bool assumed = false;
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
		// The cap is fixed at 2, the default of the option that set it
		// before (ltl-qe-max-vars), so no setting changes which path
		// answers.

		// Joint check first: it is the only thing that catches a
		// transitivity chain, and it is exact when it fires.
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
		// A free variable whose algebra can always satisfy its own outputs
		// makes the formula feasible without asking the solver. Joint
		// constraints on such a variable are not what this shortcut
		// decides: the normalizer collapses `o = p && o = q` (and the
		// input-bearing shapes take the solver path, see
		// aba_feasible_dispatch). What it does assume is that every
		// literal of an oracle algebra (nlang) denotes a non-empty
		// element; offline, nothing checks emptiness. Say so once per decision.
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
					report cand = std::move(nm).report();
					cand.demote_errors_to_warnings();
					r.append(std::move(cand));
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
// gave no answer or failed, which then sets ltl_verdict_undecided unless
// @p marks is false. A failed check is a rejected candidate: the verdict
// it leaves incomplete is reported as UNKNOWN.
template <NodeType node>
result<bool> feasibility_or(tref fm,
	result<std::optional<bool>>&& checked, bool undecided, bool marks = true)
{
	result<bool> r;
	if (checked.has_value()) {
		auto v = r.merge_take(std::move(checked));
		if (*v) return r.with_value(**v);
	} else {
		append_rejected_candidate(r, "the feasibility check failed",
			TAU_TO_STR(fm), std::move(checked).report());
	}
	if (marks) ltl_verdict_undecided = true;
	return r.with_value(undecided);
}

// aba_existential_feasibility, reading undecided as feasible; @p marks as
// for feasibility_or.
template <NodeType node>
static result<bool> aba_existential_feasible(tref fm, bool marks = true) {
	return feasibility_or<node>(fm,
		aba_existential_feasibility<node>(fm), true, marks);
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

// Per-step feasibility under an adversarial input: each free stream/time
// instance is quantified in chronological order (earliest shift outermost),
// input instances universally, everything else existentially -- a later
// instance may depend on an earlier one, never the reverse. Under
// ltl_observed_abstraction every instance is existential.
template <NodeType node>
result<std::optional<bool>> aba_synthesis_feasibility(tref fm) {
	using tau = tree<node>;
	result<std::optional<bool>> r;
	if (tau::get(fm).equals_T()) return r.with_value(true);
	if (tau::get(fm).equals_F()) return r.with_value(false);
	const bool observed = ltl_observed_abstraction;
#ifdef TAU_CACHE
	struct strict;
	struct observed_inputs;
	auto& cache = observed ? feasibility_cache<node, observed_inputs>()
		: feasibility_cache<node, strict>();
	if (auto it = cache.find(fm); it != cache.end())
		return r.with_value(it->second);
#endif // TAU_CACHE
	// As in aba_existential_feasibility, the joint order check is the only
	// one that catches a transitivity chain; no input saves a conjunction
	// that no values satisfy.
	if (qlt_order_conj_unsat<node>(fm)) {
#ifdef TAU_CACHE
		cache.emplace(fm, false);
#endif // TAU_CACHE
		return r.with_value(false);
	}
	auto is_input = [](tref v) {
		return tau::get(v).child_is(tau::io_var) && is_input_stream<node>(v);
	};
	// get_io_var_shift returns the lookback magnitude (t-k -> k, t -> 0),
	// so a larger shift means an earlier point in time.
	auto shift = [](tref v) {
		return tau::get(v).child_is(tau::io_var)
			? get_io_var_shift<node>(v) : std::numeric_limits<int_t>::max();
	};
	trefs vars = tau::get(fm).get_free_vars();
	std::sort(vars.begin(), vars.end(), [&](tref a, tref b) {
		if (shift(a) != shift(b)) return shift(a) > shift(b);
		if (is_input(a) != is_input(b)) return is_input(a);
		return get_var_name<node>(a) < get_var_name<node>(b);
	});
	tref q_fm = fm;
	for (auto it = vars.rbegin(); it != vars.rend(); ++it)
		q_fm = is_input(*it) && !observed
			? tau::build_wff_all(*it, q_fm, false)
		                      : tau::build_wff_ex(*it, q_fm, false);
	// q_fm is closed by construction, so a solving BA can decide it directly
	// through its own quantifier support instead of DNF/Shannon case-split.
	// A nullopt (cvc5 unknown or translation failure) is not a "no": fall
	// through to the general solver rather than reading it as infeasible.
	std::optional<bool> result;
	if (pack_can_solve<node>(q_fm)) result = pack_sat_status<node>(q_fm);
	if (!result) result = decided_satisfiability<node>(q_fm, r);
	if (!result) return r.with_value(std::nullopt);
#ifdef TAU_CACHE
	cache.emplace(fm, *result);
#endif // TAU_CACHE
	return r.with_value(result);
}

// aba_synthesis_feasibility, reading undecided as feasible; @p marks as
// for feasibility_or.
template <NodeType node>
static result<bool> aba_synthesis_feasible(tref fm, bool marks = true) {
	return feasibility_or<node>(fm,
		aba_synthesis_feasibility<node>(fm), true, marks);
}

// Unified feasibility dispatch.
//
// Picks between existential (∃(i,o). fm) and adversarial-input (∀i.∃o. fm)
// feasibility:
//
//   - Pure-input formulas → EXISTENTIAL: pure-input constraints are env
//     assumptions, not system obligations; ∃i captures env freedom.
//   - Non-aba omcat output-only formulas, and output-only formulas of an
//     algebra whose outputs are always satisfiable → EXISTENTIAL: no input
//     to be adversarial about.
//   - Input-bearing or non-omcat formulas → aba_synthesis_feasible: env
//     picks inputs adversarially; system needs ∀i.∃o guarantees.
//
// Callers still compute `pure_input` and `has_input` themselves (each has a
// different fast path: single-atom uses is_pure_input_atom; pair uses both),
// so this helper takes them as parameters; `marks` as for feasibility_or.
template <NodeType node>
static result<bool> aba_feasible_dispatch(tref fm, bool pure_input,
	bool has_input, bool marks = true) {
	if (pure_input) return aba_existential_feasible<node>(fm, marks);
	size_t ti = find_ba_type<node>(fm);
	if (pack_type_is_non_aba_omcat<node>(ti) && !has_input)
		return aba_existential_feasible<node>(fm, marks);
	if (pack_type_output_always_satisfiable<node>(ti) && !has_input)
		return aba_existential_feasible<node>(fm, marks);
	return aba_synthesis_feasible<node>(fm, marks);
}

// ── ABA oracle: check if a strategy guard is ABA-feasible ────────────────────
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

// Whether the propositions @p a and @p b can constrain each other. Under
// `ltl-propositions atoms` the comparisons of one type are taken to; under
// `subformulas` two formulas that share no stream, variable or
// uninterpreted constant are independent, whatever their types.
template <NodeType node>
static bool propositions_interact(tref a, tref b) {
	if (!ltl_subformula_propositions())
		return find_ba_type<node>(a) == find_ba_type<node>(b);
	const auto na = formula_value_names<node>(a);
	for (const auto& n : formula_value_names<node>(b))
		if (na.contains(n)) return true;
	return false;
}

// One class per formula of @p fs: formulas of different classes are
// independent (propositions_interact, closed transitively). Under
// `ltl-propositions atoms` the class is the BA type id.
template <NodeType node>
std::vector<size_t> independence_classes(const trefs& fs) {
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
// independent, so each gets its own solver call. Used directly where the
// caller already has bare position formulas (window_infeasible_paths); the
// guard_lit overload below handles the pick-and-classify-by-atom shape most
// other callers have. `proven` reads an undecided check as infeasible, for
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
// Shared by guard_infeasible_products and the window oracle's check_path.
template <NodeType node>
std::optional<std::pair<std::string, bool>> name_literal(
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

// ltlsynt text of one product, e.g. `(p1 && !p3)`; "" for an empty product.
inline std::string product_clause_text(
    const std::vector<std::pair<std::string, bool>>& product)
{
	std::string ptxt;
	for (size_t i = 0; i < product.size(); ++i) {
		if (i) ptxt += " && ";
		if (!product[i].second) ptxt += "!";
		ptxt += product[i].first;
	}
	return product.size() > 1 ? "(" + ptxt + ")" : ptxt;
}

// Each entry is one live, infeasible product of `guard_label`: its data-atom
// literals as (proposition name, positive?) pairs. Empty means the edge passes.
template <NodeType node>
static result<std::vector<std::vector<std::pair<std::string, bool>>>>
guard_infeasible_products(const std::string& guard_label,
    const std::vector<std::string>& aps,
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	result<std::vector<std::vector<std::pair<std::string, bool>>>> r;
	auto types_seen = formula_type_set<node>::from_atoms(atoms);
	const bool single_type = types_seen.single_type();

	TAU_TRY(auto live, build_guard_live_products<node>(
		guard_label, aps, atoms, single_type));

	std::vector<std::vector<std::pair<std::string, bool>>> out;
	for (auto& p : live) {
		if (p.feasible) continue;
		std::vector<std::pair<std::string, bool>> lits;
		for (auto& gl : p.lits)
			if (auto named = name_literal<node>(gl, atoms))
				lits.push_back(std::move(*named));
		out.push_back(std::move(lits));
	}
	return r.with_value(std::move(out));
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
			                  pj.input_lits.begin(), pj.input_lits.end())) {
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


// True if the formula contains any io_var with a non-zero shift (lookback).
// Such atoms represent past-time values and must NOT be fed into the safety
// synthesis pipeline for individual feasibility — the safety pipeline's
// initial-value convention makes lookback atoms appear unconditionally
// infeasible from t=0, which is incorrect in the LTL context.
//
// That "initial lookback values are 0" convention is one of the two t=0
// conventions in the codebase; the other is the LA-N3 anchor of the inner-S
// auxiliary, S(-1) = false.
template <NodeType node>
static bool atom_has_lookback(tref atom) {
	return cached_find_top<node>(atom, [](tref n) {
		return tree<node>::get(n).is(node::type::shift); });
}

// The window oracle needs one edge per step the deepest lookback among
// `atoms` reaches into the past, plus the step it is read at.
template <NodeType node>
static int_t max_atom_lookback(
    const std::vector<std::pair<tref, std::string>>& atoms)
{
	int_t m = 0;
	for (auto& [a, _] : atoms) m = std::max(m, get_deepest_lookback<node>(a));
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

// ── ABA consistency constraints ──────────────────────────────────────────────
//
// For each atom and each pair of atoms, check ABA feasibility.  Append
// G(!atom) / G(!(pi && pj)) suffixes to `skeleton` for infeasible ones and
// (optionally) record the constraint strings in `out_constraints`.
//
// Individual atoms: use synthesis-feasibility (∀i.∃o).  This catches mixed
// output+input atoms (e.g. o1 & i1 = T.) that the env can always block.
//
// Pairs: use synthesis-feasibility when BOTH atoms involve output variables.
// This catches pairs like (o1=i1[t-1], o1=c) or (o1=i1, o1=i2) where the
// env can choose inputs to make both simultaneously satisfiable or not.
// When at least one atom is pure-input, use existential ABA consistency only
// (an input atom represents an env-given condition, not a system obligation).

// Surgical completeness extension of the pairwise + oracle pipeline.
//
// The pairwise constraints with the oracle are sound (the oracle checks each
// edge) but incomplete: ltlsynt, given only pairwise constraints, may return a
// strategy that uses a positive triple (or larger) whose conjunction is
// ∀∃-infeasible; the oracle then rejects it and the answer is UNREAL — even
// though a different propositional strategy with only feasible edges may
// exist for the same formula.
//
// `extend_consistency_positive_k_ary` closes this gap for POSITIVE polarities
// (the ones ltlsynt would actually use in a guard of an edge that *forces*
// several atoms to hold simultaneously).  It walks positive subsets of atoms
// in DPLL order: when a positive k-subset is ∀∃-infeasible (and none of its
// proper subsets already forbade it), emit `G(!(⋀ k-subset))` and prune.
//
// Why positive-only: negative-polarity infeasibility (e.g. ∀∃ ¬δ_1 ∧ ¬δ_2
// infeasible) is real but represents a *tautology* the system outputs cannot
// violate — adding a forbid on negative literals doesn't help ltlsynt choose
// a better strategy and can over-constrain mixed atoms (where ltlsynt cannot
// independently choose D_i polarities).  Positive forbids are the ones that
// actually matter for soundness of edge guards.
//
// Emission is conservative: we emit only if the k-subset is NOT already
// subsumed by a shorter forbid already in out_constraints.  This keeps the
// constraint set minimal.

// Exhaustive DPLL walk over positive subsets of size >= 3: cost scales with
// the number of FEASIBLE subsets visited, not just infeasible ones. Fallback
// for groups too large for the mus enumeration's explored bitset.
template <NodeType node>
result<void> extend_consistency_positive_k_ary_walk(
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::string& skeleton,
    std::vector<std::string>* out_constraints,
    std::vector<std::vector<int>>& existing_forbid_sets,
    const std::function<bool(const std::vector<int>&)>& is_subsumed)
{
	using tau = tree<node>;
	result<void> r;
	const int n = static_cast<int>(atoms.size());
	// An atom index is always in [0, atoms.size()); this is the one place
	// it becomes unsigned.
	auto atom_at = [&](int i) -> const std::pair<tref, std::string>& {
		return atoms[static_cast<size_t>(i)];
	};

	// The walk performs Θ(2^n) synthesis checks when the atoms are
	// mostly jointly feasible (supersets of an infeasible set are pruned,
	// but feasible sets prune nothing). No count of checks ends it: each
	// check polls the limits of the command (aba_synthesis_feasible), and
	// the walk polls at every step, so the time or memory limit is the only
	// bound.

	// DPLL walk over positive subsets of size ≥ 3.
	std::function<void(int, tref, std::vector<int>&)> walk =
	    [&](int idx, tref prefix_body, std::vector<int>& sel) {
		poll_limits();
		const int size = static_cast<int>(sel.size());
		if (size >= 3) {
			if (is_subsumed(sel)) return;
			// Skip if ANY atom is pure-output-lookback: the safety pipeline's
			// t=0 convention treats uninitialized lookback values as F, which
			// makes lookback atoms spuriously infeasible under G-wrap.  This
			// matches the pairwise check's skip condition.
			bool any_pure_out_lb = false;
			for (int i : sel) {
				bool is_mixed = atom_has_any_input<node>(atom_at(i).first);
				bool pure_out_lb = atom_has_lookback<node>(atom_at(i).first) && !is_mixed;
				if (pure_out_lb) { any_pure_out_lb = true; break; }
			}
			if (any_pure_out_lb) return;
			auto feas_r = aba_synthesis_feasible<node>(prefix_body,
				/*marks=*/false);
			bool feasible = feas_r.has_value() && feas_r.value();
			r.append(std::move(feas_r).report());
			if (!feasible) {
				std::string pat;
				for (int i : sel) {
					if (!pat.empty()) pat += " && ";
					pat += atom_at(i).second;
				}
				std::string c = "G(!(" + pat + "))";
				skeleton += " && " + c;
				if (out_constraints) {
					out_constraints->push_back(c);
					existing_forbid_sets.push_back(sel);
				}
				return;  // prune: supersets already implied.
			}
		}
		if (idx == n) return;
		// Skip atom idx.
		walk(idx + 1, prefix_body, sel);
		// Include atom idx (positive only).
		tref new_prefix = tau::build_wff_and(prefix_body, atom_at(idx).first);
		sel.push_back(idx);
		walk(idx + 1, new_prefix, sel);
		sel.pop_back();
	};
	std::vector<int> sel;
	walk(0, tau::_T(), sel);
	return r;
}

// MARCO-style enumeration of minimal infeasible k-subsets (k>=3): cost
// scales with the number of infeasible subsets found (grows to a maximal
// feasible witness instead of exhaustive descent). Requires n <= 22.
template <NodeType node>
result<void> extend_consistency_positive_k_ary_mus(
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::string& skeleton,
    std::vector<std::string>* out_constraints,
    std::vector<std::vector<int>>& existing_forbid_sets,
    const std::function<bool(const std::vector<int>&)>& is_subsumed)
{
	using tau = tree<node>;
	result<void> r;
	const int n = static_cast<int>(atoms.size());
	const uint32_t universe = (1u << n) - 1;
	// An atom index is always in [0, atoms.size()); this is the one place
	// it becomes unsigned.
	auto atom_at = [&](int i) -> const std::pair<tref, std::string>& {
		return atoms[static_cast<size_t>(i)];
	};

	auto build_conj = [&](uint32_t mask) {
		tref body = tau::_T();
		for (int i = 0; i < n; ++i)
			if (mask & (1u << i)) body = tau::build_wff_and(body, atom_at(i).first);
		return body;
	};
	// The masks are plain integers, so these loops build no node and the
	// polls of the tree store do not reach them: with 22 atoms they take
	// millions of steps, and each polls the limits of the command itself.
	auto for_each_submask = [](uint32_t mask, auto&& f) {
		uint32_t sub = mask;
		while (true) {
			poll_limits();
			f(sub);
			if (sub == 0) break;
			sub = (sub - 1) & mask;
		}
	};

	std::vector<bool> explored(std::size_t(1) << n, false);
	std::vector<uint32_t> mus_masks;
	// A set holding a forbid already in the skeleton needs no check: every
	// MUS it could yield is subsumed, and a MUS free of forbids is a seed of
	// its own. Many exclusive comparisons over one stream (o = 1, o = 2, ...)
	// otherwise spend a solver check on every one of their k-subsets.
	for (const auto& f : existing_forbid_sets) {
		uint32_t fmask = 0;
		for (int i : f) fmask |= (1u << i);
		for_each_submask(universe & ~fmask,
			[&](uint32_t s) { explored[fmask | s] = true; });
	}

	// One synthesis check per seed, each polling the limits of the command
	// (aba_synthesis_feasible); no count of checks ends the enumeration.
	auto feasible_checked = [&](tref t) {
		auto fr = aba_synthesis_feasible<node>(t, /*marks=*/false);
		bool v = fr.has_value() && fr.value();
		r.append(std::move(fr).report());
		return v;
	};

	auto process_seed = [&](uint32_t seed) {
		tref conj = build_conj(seed);
		if (feasible_checked(conj)) {
			// Grow to a maximal feasible set; every subset of it is feasible too.
			uint32_t max_set = seed;
			tref max_conj = conj;
			for (int i = 0; i < n; ++i) {
				if (max_set & (1u << i)) continue;
				tref grown = tau::build_wff_and(max_conj, atom_at(i).first);
				if (feasible_checked(grown)) {
					max_set |= (1u << i);
					max_conj = grown;
				}
			}
			for_each_submask(max_set, [&](uint32_t s) { explored[s] = true; });
		} else {
			// Shrink by deletion, never below size 3 (the oracle floor).
			uint32_t cur = seed;
			for (int i = 0; i < n; ++i) {
				if (!(cur & (1u << i))) continue;
				if (std::popcount(cur) <= 3) break;
				uint32_t candidate = cur & ~(1u << i);
				if (!feasible_checked(build_conj(candidate)))
					cur = candidate;
			}
			uint32_t complement = universe & ~cur;
			for_each_submask(complement, [&](uint32_t s) { explored[cur | s] = true; });
			mus_masks.push_back(cur);
		}
	};

	for (int k = n; k >= 3; --k) {
		uint32_t mask = (1u << k) - 1;
		const uint32_t last = mask << (n - k);
		while (true) {
			poll_limits();
			if (!explored[mask]) process_seed(mask);
			if (mask == last) break;
			uint32_t c = mask & (~mask + 1u);
			uint32_t r = mask + c;
			mask = (((r ^ mask) >> 2) / c) | r;
		}
	}

	// Sorting by the walk's own emission-order key (atom 0 most significant)
	// keeps every subset ahead of its supersets, so is_subsumed correctly
	// drops any mask here that turns out to be a superset of an earlier one.
	auto walk_order_key = [&](uint32_t mask) {
		uint32_t key = 0;
		for (int i = 0; i < n; ++i)
			if (mask & (1u << i)) key |= (1u << (n - 1 - i));
		return key;
	};
	std::sort(mus_masks.begin(), mus_masks.end(),
	    [&](uint32_t a, uint32_t b) { return walk_order_key(a) < walk_order_key(b); });
	for (uint32_t m : mus_masks) {
		std::vector<int> sel;
		for (int i = 0; i < n; ++i) if (m & (1u << i)) sel.push_back(i);
		if (is_subsumed(sel)) continue;
		// Skip if any atom is pure-output-lookback: uninitialized lookback
		// is F at t=0, which makes such atoms spuriously infeasible under G-wrap.
		bool any_pure_out_lb = false;
		for (int i : sel) {
			bool is_mixed = atom_has_any_input<node>(atom_at(i).first);
			bool pure_out_lb = atom_has_lookback<node>(atom_at(i).first) && !is_mixed;
			if (pure_out_lb) { any_pure_out_lb = true; break; }
		}
		if (any_pure_out_lb) continue;
		std::string pat;
		for (int i : sel) {
			if (!pat.empty()) pat += " && ";
			pat += atom_at(i).second;
		}
		std::string c = "G(!(" + pat + "))";
		skeleton += " && " + c;
		if (out_constraints) {
			out_constraints->push_back(c);
			existing_forbid_sets.push_back(sel);
		}
	}
	return r;
}

// Appends to `skeleton` (and `out_constraints`) a G(!(...)) forbid for each
// minimal infeasible positive subset of `group` of size >= 3 that no shorter
// positive forbid already in `out_constraints` subsumes; the MUS enumeration
// for groups up to 22 atoms, the exhaustive walk above that.
template <NodeType node>
static result<void> extend_consistency_positive_k_ary(
    const std::vector<std::pair<tref, std::string>>& group,
    std::string& skeleton,
    std::vector<std::string>* out_constraints)
{
	using tau = tree<node>;
	result<void> r;
	const std::vector<std::pair<tref, std::string>>& atoms = group;
	const int n = static_cast<int>(atoms.size());
	if (n < 3) return r;  // pairwise already handled by caller

	// Collect existing forbid patterns (as sets of atom indices) so we can
	// skip subsumed k-subsets.
	std::vector<std::vector<int>> existing_forbid_sets;
	if (out_constraints) {
		// Only a positive forbid "G(!(name1 && name2 && ...))" subsumes:
		// an implication or a forbid with a negated atom rules out other
		// combinations. Names are matched whole (`p1` is not in
		// `p10`).
		std::map<std::string, int> index_of;
		for (int i = 0; i < n; ++i)
			index_of.emplace(atoms[static_cast<size_t>(i)].second, i);
		const std::string open = "G(!(", close = "))", sep = " && ";
		for (const auto& c : *out_constraints) {
			if (c.size() <= open.size() + close.size()
				|| c.compare(0, open.size(), open) != 0
				|| c.compare(c.size() - close.size(), close.size(),
					close) != 0) continue;
			const std::string body = c.substr(open.size(),
				c.size() - open.size() - close.size());
			std::vector<int> idxs;
			bool positive = true;
			for (size_t at = 0; positive; ) {
				size_t next = body.find(sep, at);
				auto it = index_of.find(body.substr(at,
					next == std::string::npos ? next : next - at));
				if (it == index_of.end()) positive = false;
				else idxs.push_back(it->second);
				if (next == std::string::npos) break;
				at = next + sep.size();
			}
			if (positive && idxs.size() >= 2)
				existing_forbid_sets.push_back(std::move(idxs));
		}
	}
	std::function<bool(const std::vector<int>&)> is_subsumed =
	    [&](const std::vector<int>& cand) {
		for (const auto& f : existing_forbid_sets) {
			// cand is subsumed iff f ⊆ cand.
			if (f.size() > cand.size()) continue;
			bool all_in = true;
			for (int fi : f) {
				bool found = false;
				for (int ci : cand) if (ci == fi) { found = true; break; }
				if (!found) { all_in = false; break; }
			}
			if (all_in) return true;
		}
		return false;
	};

	// The mus enumeration's explored bitset is 2^n entries, unallocatable
	// much past n=22, so groups above that bound fall back to the walk.
	const bool use_walk = n > 22;
	if (use_walk) {
		// Feasibility is downward-closed: check the whole group up front,
		// since the walk has no cheap way to notice a feasible group
		// before paying for the Theta(2^n) descent.
		tref all = tau::_T();
		for (const auto& a : atoms)
			all = tau::build_wff_and(all, a.first);
		auto feas_r = aba_synthesis_feasible<node>(all, /*marks=*/false);
		bool feasible = feas_r.has_value() && feas_r.value();
		r.append(std::move(feas_r).report());
		if (feasible) return r;
		if (!r.merge_ok(extend_consistency_positive_k_ary_walk<node>(
		    atoms, skeleton, out_constraints, existing_forbid_sets,
		    is_subsumed))) return r;
	} else {
		if (!r.merge_ok(extend_consistency_positive_k_ary_mus<node>(
		    atoms, skeleton, out_constraints, existing_forbid_sets,
		    is_subsumed))) return r;
	}
	return r;
}

// Ties shifted instances of one signal together (group_shift_families).
// hi (deeper lookback) is advanced by X^delta to lo's instant; pp/pn/np/nn =
// SAT(lo&hi/lo&!hi/!lo&hi/!lo&!hi) pick equivalent/complementary/lo=>hi/
// hi=>lo/exclusion. Input-only pairs go to input_assumptions, else skeleton.
template <NodeType node>
result<void> add_shift_chain_constraints(
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::string& skeleton,
    std::string& input_assumptions,
    std::vector<std::string>* out_constraints = nullptr)
{
	using tau = tree<node>;
	result<void> r;
	int solver_calls = 0, emitted = 0;
	auto feas = [&](tref f, bool marks) {
		auto fr = aba_existential_feasible<node>(f, marks);
		bool v = fr.has_value() && fr.value();
		r.append(std::move(fr).report());
		return v;
	};

	auto families = group_shift_families<node>(atoms);
	for (auto& [key, idxs] : families) {
		for (size_t p = 0; p < idxs.size(); ++p) {
			for (size_t q = p + 1; q < idxs.size(); ++q) {
				size_t ia = idxs[p], ib = idxs[q];
				tref a_fm = atoms[ia].first, b_fm = atoms[ib].first;
				int_t sa = *atom_uniform_shift<node>(a_fm);
				int_t sb = *atom_uniform_shift<node>(b_fm);
				if (sa == sb) continue; // same reference frame -- not a chain pair

				bool a_is_lo = sa < sb;
				tref lo = a_is_lo ? a_fm : b_fm;
				tref hi = a_is_lo ? b_fm : a_fm;
				const std::string& lo_prop = a_is_lo ? atoms[ia].second : atoms[ib].second;
				const std::string& hi_prop = a_is_lo ? atoms[ib].second : atoms[ia].second;
				int_t delta = a_is_lo ? sb - sa : sa - sb;

				// Align lo to hi's reference step by substituting each of lo's
				// io_vars with hi's identically-named io_var subtree (the family
				// key guarantees the same name set) rather than rebuilding an
				// offset from scratch, so the aligned tree matches hi's own
				// io_var representation exactly.
				auto lo_io_vars = tau::get(lo).select_top(is_child<node, tau::io_var>);
				auto hi_io_vars = tau::get(hi).select_top(is_child<node, tau::io_var>);
				subtree_map<node, tref> align;
				for (tref lv : lo_io_vars) {
					const std::string& name = get_var_name<node>(lv);
					for (tref hv : hi_io_vars)
						if (get_var_name<node>(hv) == name) { align[lv] = hv; break; }
				}
				tref lo_aligned = rewriter::replace<node>(lo, align);
				tref not_lo = tau::build_wff_neg(lo_aligned);
				tref not_hi = tau::build_wff_neg(hi);
				// each constraint below forbids exactly the
				// combinations read infeasible
				const bool assumption = is_pure_input_atom<node>(lo)
					&& is_pure_input_atom<node>(hi);

				bool pp = feas(tau::build_wff_and(lo_aligned, hi),
					assumption);
				bool pn = feas(tau::build_wff_and(lo_aligned, not_hi),
					assumption);
				bool np = feas(tau::build_wff_and(not_lo, hi),
					assumption);
				bool nn = feas(tau::build_wff_and(not_lo, not_hi),
					assumption);
				solver_calls += 4;

				const std::string x_hi = nested_next(hi_prop, delta);

				std::string constraint;
				if (pp && nn && !pn && !np)
					constraint = "G(" + lo_prop + " <-> " + x_hi + ")";
				else if (!pp && !nn && pn && np)
					constraint = "G(" + lo_prop + " <-> !" + x_hi + ")";
				else if (pp && np && nn && !pn)
					constraint = "G(" + lo_prop + " -> " + x_hi + ")";
				else if (pp && pn && nn && !np)
					constraint = "G(" + x_hi + " -> " + lo_prop + ")";
				else if (!pp && pn && np && nn)
					constraint = "G(" + lo_prop + " -> !" + x_hi + ")";
				else
					continue; // e.g. all four satisfiable -- instances stay independent

				if (assumption) {
					if (!input_assumptions.empty()) input_assumptions += " && ";
					input_assumptions += constraint;
				} else {
					skeleton += " && " + constraint;
				}
				if (out_constraints) out_constraints->push_back(constraint);
				++emitted;
			}
		}
	}
	LOG_DEBUG << "Shift-chain constraints tying shifted atoms together: "
		<< emitted << " emitted, " << solver_calls << " solver calls";
	return r;
}

// Rewrites `fm` so that the atoms of one type over the same streams that
// equal or complement one another read as one atom or its negation: each
// such class keeps one atom, an equality where it has one, which reads
// better where the atoms are shown. Over bv[1], `x = 0`, `x != 1` and
// `x = 1` form one class. One proposition then stands for the class: a
// proposition of each, tied only by the consistency constraints, multiplies
// the propositions of the skeleton, which ltlsynt pays for exponentially,
// and leaves combinations no data meets to the refinement. Each atom maps
// straight to the kept one, never through another member. The negation is
// built and placed with hooks off: they would fold it back into an atom.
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
		// x and y read the same streams: two input atoms kept apart
		// leave the environment a move
		const bool marks = is_pure_input_atom<node>(x);
		// The caller matched the indexed streams, so both predicates
		// can be tested on the same history at their observation step.
		if (const int_t d = observation_delay<node>(x)) {
			x = delay_part<node>(x, d);
			y = delay_part<node>(y, d);
		}
		if (!skip_first) {
			TAU_TRY(bool first, aba_existential_feasible<node>(
				tau::build_wff_and(x, y), marks));
			if (first) return r.with_value(false);
		}
		TAU_TRY(bool second, aba_existential_feasible<node>(
			tau::build_wff_and(tau::build_wff_neg(x),
				tau::build_wff_neg(y)), marks));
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

// Whether `clause` is one of the conjuncts of `skeleton`, read as the text
// the skeleton walk writes: every binary operator sits inside its own
// parentheses, and conjuncts are joined by " & " or " && ". A clause that
// only occurs under a disjunction, behind an implication, inside a temporal
// operator or as one branch of another formula is not a conjunct: the
// skeleton does not assert it.
static inline bool skeleton_has_conjunct(std::string_view skeleton,
	std::string_view clause)
{
	std::string_view s = skeleton;
	// Drop parentheses that enclose the whole text.
	while (s.size() >= 2 && s.front() == '(' && s.back() == ')') {
		size_t depth = 0, i = 0;
		for (; i < s.size(); ++i) {
			if (s[i] == '(') ++depth;
			else if (s[i] == ')' && --depth == 0) break;
		}
		if (i + 1 != s.size()) break;
		s = s.substr(1, s.size() - 2);
	}
	// Split at the conjunctions outside every parenthesis.
	std::vector<std::string_view> parts;
	size_t depth = 0, from = 0;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '(') ++depth;
		else if (s[i] == ')') --depth;
		else if (depth == 0 && s.compare(i, 3, " & ") == 0) {
			parts.push_back(s.substr(from, i - from));
			from = i + 3;
		} else if (depth == 0 && s.compare(i, 4, " && ") == 0) {
			parts.push_back(s.substr(from, i - from));
			from = i + 4;
		}
	}
	if (parts.empty()) return s == clause;
	parts.push_back(s.substr(from));
	for (auto part : parts)
		if (skeleton_has_conjunct(part, clause)) return true;
	return false;
}

// Appends the ABA consistency constraints described above for `atoms` to
// `skeleton`, recording each in `out_constraints` when given.
// `polarity_complete` also checks the mixed-polarity combinations of the
// same-type system pairs. Input-only infeasibilities, seeded with
// `seed_input_assumptions`, become an assumption the whole skeleton is
// wrapped under.
template <NodeType node>
result<void> add_consistency_constraints(
    const std::vector<std::pair<tref, std::string>>& atoms,
    std::string& skeleton,
    std::vector<std::string>* out_constraints = nullptr,
    bool polarity_complete = false,
    std::string seed_input_assumptions = "")
{
	using tau = tree<node>;
	result<void> r;
	auto feas = [&](tref f, bool marks = true) {
		auto fr = aba_existential_feasible<node>(f, marks);
		bool v = fr.has_value() && fr.value();
		r.append(std::move(fr).report());
		return v;
	};

	// Snapshot original skeleton to detect G(!atom) constraints from the
	// actual formula (not from constraints we are about to add).
	const std::string original_skeleton = skeleton;

	// Input-only infeasibility constraints are env assumptions, not requirements.
	// Collect them separately and wrap the skeleton with (assumptions) -> (...)
	// so ltlsynt treats them as environment guarantees, not system obligations.
	// Seeded from the caller's own input-only constraints (e.g. shift-chain)
	// so the whole set is combined behind a single implication wrap below.
	std::string input_assumptions = std::move(seed_input_assumptions);
	int fast_path_pairs = 0;

	for (size_t i = 0; i < atoms.size(); ++i) {
		if (!is_pure_input_atom<node>(atoms[i].first)) {
			// Skip individual check for atoms with lookback shifts: the safety
			// synthesis pipeline treats initial lookback values as 0, which
			// makes lookback atoms appear unconditionally infeasible even though
			// they become true through temporal feedback.
			{
				// Skip feasibility only for pure-output lookback atoms: the safety
				// pipeline's t=0 convention makes them appear infeasible.
				// Mixed atoms (containing input vars) must use synthesis (∀i.∃o).
				bool is_mixed = atom_has_any_input<node>(atoms[i].first);
				bool pure_out_lookback = atom_has_lookback<node>(atoms[i].first)
				    && !is_mixed;
				// This block is only entered when the atom is NOT
				// pure-input, so pass false directly.
				bool feasible = pure_out_lookback;
				if (!feasible) {
					auto fr = aba_feasible_dispatch<node>(
						atoms[i].first,
						/*pure_input=*/false, is_mixed,
						/*marks=*/false);
					feasible = fr.has_value() && fr.value();
					r.append(std::move(fr).report());
				}
				if (!feasible) {
					std::string c = "G(!" + atoms[i].second + ")";
					skeleton += " && " + c;
					if (out_constraints) out_constraints->push_back(c);
				}
			}
		}
		for (size_t j = i + 1; j < atoms.size(); ++j) {
			// Skip cross-type pairs: atoms from different type families are
			// jointly feasible by design (independent variables, independent solvers).
			if (!propositions_interact<node>(atoms[i].first, atoms[j].first))
				continue;
			// Syntactic fast path (ground_eq_pair_syntactically_infeasible):
			// two distinct ground equalities over the same stream/shift are
			// provably infeasible without a solver call.
			const bool both_pure_input =
				is_pure_input_atom<node>(atoms[i].first)
				&& is_pure_input_atom<node>(atoms[j].first);
			bool infeasible;
			if (ground_eq_pair_syntactically_infeasible<node>(
			        atoms[i].first, atoms[j].first)) {
				infeasible = true;
				++fast_path_pairs;
			} else {
				tref conj = tau::build_wff_and(atoms[i].first, atoms[j].first);
				bool pure_input =
				    is_pure_input_atom<node>(atoms[i].first) ||
				    is_pure_input_atom<node>(atoms[j].first);
				bool has_input = atom_has_any_input<node>(atoms[i].first)
				              || atom_has_any_input<node>(atoms[j].first);
				auto fr = aba_feasible_dispatch<node>(conj, pure_input,
					has_input, /*marks=*/both_pure_input);
				bool feasible = fr.has_value() && fr.value();
				r.append(std::move(fr).report());
				infeasible = !feasible;
			}
			if (infeasible) {
				std::string c = "G(!(" + atoms[i].second
				              + " && " + atoms[j].second + "))";
				if (both_pure_input) {
					// Input-only constraint: env assumption, not system requirement.
					if (!input_assumptions.empty()) input_assumptions += " && ";
					input_assumptions += c;
				} else {
					skeleton += " && " + c;
				}
				if (out_constraints) out_constraints->push_back(c);
			}
		}
	}

	// Polarity-complete pairwise constraints.
	// Extends the positive pairwise check above with the 3 mixed-polarity
	// combinations (¬p_i ∧ p_j), (p_i ∧ ¬p_j), (¬p_i ∧ ¬p_j) for each pair.
	// Uses existential feasibility (∃m,x,y. combo) — same standard as the
	// oracle — so we emit exactly the constraints the oracle would later reject.
	// Gated on `polarity_complete` for the system pairs.
	//
	// Pure-input pairs are ALWAYS checked, with the infeasible combinations
	// added as environment assumptions: over a finite algebra such as
	// bv[1] the environment can never make both `i = 0` and `i = 1` false,
	// and without the assumption `G(!(!(i=0) && !(i=1)))` ltlsynt lets it,
	// so a tautology like `F ((i=0) || (i=1))` came back UNREALIZABLE
	// (found by the CROSS-bv1 fuzz suite). The system side does not need
	// this for soundness (the per-edge oracle refuses infeasible system
	// moves), hence the gate above stays for it.
	{
		const bool sys_pairs = polarity_complete;
		for (size_t i = 0; i < atoms.size(); ++i) {
			const bool in_i = is_pure_input_atom<node>(atoms[i].first);
			if (!in_i && !sys_pairs) continue;
			tref neg_i = tau::build_wff_neg(atoms[i].first);
			for (size_t j = i + 1; j < atoms.size(); ++j) {
				const bool in_j = is_pure_input_atom<node>(atoms[j].first);
				// Same-role pairs only: both inputs (assumptions) or, when
				// enabled, both non-inputs (requirements).
				if (in_i != in_j) continue;
				if (!in_i && !sys_pairs) continue;
				if (!propositions_interact<node>(atoms[i].first,
					atoms[j].first)) continue;
				tref neg_j = tau::build_wff_neg(atoms[j].first);
				const auto& ni = atoms[i].second;
				const auto& nj = atoms[j].second;
				auto emit = [&](tref combo, const std::string& c) {
					if (skeleton.find(c) != std::string::npos
					    || input_assumptions.find(c) != std::string::npos)
						return;
					if (feas(combo, /*marks=*/in_i)) return;
					if (in_i) {
						if (!input_assumptions.empty())
							input_assumptions += " && ";
						input_assumptions += c;
					} else skeleton += " && " + c;
					if (out_constraints) out_constraints->push_back(c);
				};
				// (¬p_i ∧ p_j)
				emit(tau::build_wff_and(neg_i, atoms[j].first),
				     "G(!(!(" + ni + ") && " + nj + "))");
				// (p_i ∧ ¬p_j)
				emit(tau::build_wff_and(atoms[i].first, neg_j),
				     "G(!(" + ni + " && !(" + nj + ")))");
				// (¬p_i ∧ ¬p_j)
				emit(tau::build_wff_and(neg_i, neg_j),
				     "G(!(!(" + ni + ") && !(" + nj + ")))");
			}
		}
	}

	// Phase 3: global-negative constraint propagation.
	// If G(!pj) appears in the original formula skeleton, atom pj is globally
	// false.  Any other non-pure-input atom pi that cannot hold simultaneously
	// with !pj must therefore also be globally false (add G(!pi)).
	// This catches cases like F(o=i) && G(!(o=0)): o=i cannot hold while o!=0
	// when the adversarial environment sends i=0.
	// Only a top-level conjunct counts. The observed abstraction skips it:
	// that abstraction forbids only what no data satisfies.
	for (size_t j = 0; !ltl_observed_abstraction && j < atoms.size(); ++j) {
		std::string g_not_pj = "G(!" + atoms[j].second + ")";
		// A conjunct of the skeleton only: the text also occurs in the
		// rigid ` & (G(p) | G(!p))` of a constant comparison and under a
		// disjunction or an implication, where pj is not globally false.
		if (!skeleton_has_conjunct(original_skeleton, g_not_pj)) continue;

		tref neg_pj = tau::build_wff_neg(atoms[j].first);
		for (size_t i = 0; i < atoms.size(); ++i) {
			if (i == j) continue;
			if (is_pure_input_atom<node>(atoms[i].first)) continue;
			// Skip cross-type: different-type atoms are independent.
			if (!propositions_interact<node>(atoms[i].first, atoms[j].first))
				continue;
			tref conj = tau::build_wff_and(atoms[i].first, neg_pj);
			auto feas_r = aba_synthesis_feasible<node>(conj,
				/*marks=*/false);
			bool feasible = feas_r.has_value() && feas_r.value();
			r.append(std::move(feas_r).report());
			if (!feasible) {
				std::string c = "G(!" + atoms[i].second + ")";
				if (skeleton.find(c) == std::string::npos) {
					skeleton += " && " + c;
					if (out_constraints) out_constraints->push_back(c);
				}
			}
		}
	}

	// Input facts beyond pairs: a single input atom that is valid or
	// unsatisfiable, and an infeasible valuation of three or more input
	// atoms of one type, are also impossible environment moves. Without
	// them ltlsynt lets the environment play them, and a tautology over
	// inputs comes back UNREALIZABLE.
	{
		auto assume = [&](const std::string& c) {
			if (input_assumptions.find(c) != std::string::npos) return;
			if (!input_assumptions.empty()) input_assumptions += " && ";
			input_assumptions += c;
			if (out_constraints) out_constraints->push_back(c);
		};
		std::map<size_t, std::vector<size_t>> groups;
		std::vector<size_t> inputs;
		trefs input_fs;
		for (size_t i = 0; i < atoms.size(); ++i) {
			if (!is_pure_input_atom<node>(atoms[i].first)) continue;
			const auto& p = atoms[i].second;
			if (!feas(atoms[i].first))
				assume("G(!" + p + ")");
			else if (!feas(tau::build_wff_neg(atoms[i].first)))
				assume("G(" + p + ")");
			inputs.push_back(i);
			input_fs.push_back(atoms[i].first);
		}
		const auto input_cls = independence_classes<node>(input_fs);
		for (size_t k = 0; k < inputs.size(); ++k)
			groups[input_cls[k]].push_back(inputs[k]);
		// 2^n valuations per group, every group admitted: only the limits
		// of the command stop the search.
		for (auto& [type, g] : groups) {
			if (g.size() < 3) continue;
			const size_t n = g.size();
			// Depth first over the valuations, one polarity per atom:
			// atom n-1 is set first, false before true, so the
			// valuations come in the order of their bits read as a
			// number, atom 0 the lowest. A literal infeasible alone or
			// with one set before it cuts its branch: that single or
			// pair has its assumption above, and it excludes every
			// valuation below. These checks read undecided as feasible
			// and mark nothing, since all they do is send a valuation on
			// to its joint check, which marks for itself.
			std::vector<bool> positive(n, false);
			trefs literals(n);
			size_t i = n - 1;
			while (i < n) {
				poll_limits();
				tref atom = atoms[g[i]].first;
				literals[i] = positive[i] ? atom
					: tau::build_wff_neg(atom);
				bool covered = !feas(literals[i], /*marks=*/false);
				for (size_t j = i + 1; j < n && !covered; ++j)
					covered = !feas(tau::build_wff_and(literals[i],
						literals[j]), /*marks=*/false);
				if (!covered && i > 0) {
					positive[--i] = false;
					continue;
				}
				if (!covered && !feas(tau::build_wff_and(literals))) {
					std::string text;
					for (size_t k = 0; k < n; ++k) {
						const auto& p = atoms[g[k]].second;
						if (k) text += " && ";
						text += positive[k] ? p : "!(" + p + ")";
					}
					assume("G(!(" + text + "))");
				}
				// the next valuation: the lowest atom from i up that is
				// still false turns true, and the atoms below it start
				// again from false; when every one is true, all are done
				while (i < n && positive[i]) ++i;
				if (i < n) positive[i] = true;
			}
		}
	}

	// Wrap skeleton with input-only assumptions as env guarantees.
	// G(!(pi && pj)) constraints on pure-input atoms are env behavior the system
	// cannot guarantee — they must appear as assumptions, not requirements.
	if (!input_assumptions.empty())
		skeleton = "(" + input_assumptions + ") -> (" + skeleton + ")";

	// Completeness extension: positive k-ary (k≥3) infeasibility constraints.
	// Pairwise-only leaves a soundness-incompleteness gap where ltlsynt may
	// pick a strategy using a triple-infeasible guard (pairs all feasible, but
	// triple not); oracle rejection would then yield a false UNREAL while a
	// different strategy might be REAL.  Positive k-ary forbids strictly
	// extend pairwise: they never block a strategy compatible with the real
	// ABA feasibility, only strategies that rely on k-wise-infeasible guards.
	// Partition by BA to keep independence (atoms in different BAs cannot
	// jointly constrain each other).
	{
		std::map<size_t, std::vector<std::pair<tref, std::string>>> by_type;
		std::vector<std::pair<tref, std::string>> system;
		trefs system_fs;
		for (const auto& a : atoms) {
			if (is_pure_input_atom<node>(a.first)) continue;  // env assumptions only
			system.push_back(a);
			system_fs.push_back(a.first);
		}
		const auto system_cls = independence_classes<node>(system_fs);
		for (size_t k = 0; k < system.size(); ++k)
			by_type[system_cls[k]].push_back(system[k]);
		for (auto& [ti, grp] : by_type) {
			if (grp.size() >= 3)
				if (!r.merge_ok(extend_consistency_positive_k_ary<node>(
					grp, skeleton, out_constraints))) return r;
		}
	}
	LOG_DEBUG << "Pairwise consistency constraints added, " << fast_path_pairs
		<< " pairs decided by ground equality without a solver call";
	return r;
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

// ── held copies of fixed steps read beside step t ─────────────────────────
// A comparison reading a fixed step x[k] and step t together, such as
// o3[t] = i1[0], compares data of two steps, so no bit can stand for x[k].
// Neither can one where a quantifier reads both in comparisons of their own, as
// in ex x (o1[t] * x = 3 && i1[0] * x = 1): its variable ties them, and the
// whole of it is one letter (is_data_letter), read as such a comparison is.
// Each such x[k] gets a hidden output stream h of its type that copies it at
// step k and keeps it: G([t = k] -> h[t] = x[t]) && G([t > k] -> h[t] =
// h[t-1]). From step k on the comparison reads h[t]; at a step j before k it
// reads x[t+(k-j)], the value k-j steps later. Over infinite traces
// shift_forward_references delays its clause as it does one written so, so
// a strategy never commits to an input before the environment gives it; on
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
		const std::string& name = get_var_name<node>(v);
		subtree_map<node, tref> m;
		for (tref w : tau::get(x).select_top(is_child<node, tau::io_var>))
			if (get_var_name<node>(w) == name)
				m[w] = io_var_read_at<node>(v,
					tau::get(io_var_node<node>(w))[1].first());
		return m.empty() ? x : rewriter::replace<node>(x, m);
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
			const std::string type = type_of(v);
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
		std::vector<std::pair<tref, std::string>> fixed; // node, key
		int_t K = 0;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)) continue;
			const std::string& name = get_var_name<node>(v);
			const int_t k = get_io_time_point<node>(v);
			const std::string key = name + "[" + std::to_string(k) + "]";
			if (!holds.count(key)) {
				// Named after what it copies: parts that share no output
				// are games of their own, played side by side on one memory
				// (composite_step_provider), so two copies of one name have
				// to hold one value.
				held h{ name, type_of(v), hold_name(name, k), k, v,
					nullptr };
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
				auto ahead = rr.merge_take(variable(read_at(h.name, "t+"
					+ std::to_string(h.k - j)) + h.type));
				if (!ahead) return rr;
				m[v] = on_side_of(h.of, *ahead);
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
		const std::string hold_t = h.hold + "[t]" + h.type;
		TAU_TRY(tref def, parse("G([t = " + k + "] -> " + hold_t + " = "
			+ read_at(h.name, "t") + h.type + ") && G([t > " + k + "] -> "
			+ hold_t + " = " + h.hold + "[t-1]" + h.type + ")", tau::wff));
		out = tau::build_wff_and(out, on_side_of(h.of, def));
	}
	// An infinite trace has the entire delayed suffix. Execution uses that
	// reindexing to schedule its lookbacks. A finite trace may end within
	// the delay, so only the prefix comparison gets a next operator.
	if (ltl_finite_decision) return r.with_value(out);
	// A game played from the values of a run asks each clause from its first
	// step on, also one that looks back (ltl_skeleton_without_warm_up). A
	// clause delayed here speaks at that step of one before the game, where a
	// comparison read through the held copies is false. So it carries its
	// start, `always ([t < k] || ...)`.
	if (ltl_skeleton_without_warm_up)
		out = delay_plain_always_alone<node>(out);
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
// nat instead, and a moved atom spelled that way would neither equal the
// formula's own atom over the same reads nor share its variables with the
// formula's atoms when the pairs of atoms are checked for consistency,
// which compare io variables as whole trees, type included.
template <NodeType node>
static tref time_step_as_read(int_t back) {
	using tau = tree<node>;
	tref tv = build_variable<node>("t", untyped_type_id<node>());
	return back == 0 ? tv
		: tau::get(tau::shift, tv, tau::get_num((size_t)back));
}

// ── step-counter encoding of positional atoms (max-position hoisting) ──
// A binary step counter guards each hoisted conjunct C (collect_hoist_
// conjuncts) at its own max position k_max: io_var x[j] in C becomes x[t]
// (j==k_max) or x[t-(k_max-j)] on the tree, giving C', guarded by
// G(minterm(k_max) -> C'). C' holds the instances of C at the steps its
// clause asks, from @p hoist_starts (clause_start_of) on: a time constraint
// has no effect before its clause starts.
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
    const std::vector<int_t>& hoist_starts,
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
	auto is_const = [&](const std::string& x) {
		return fold && (x == "1" || x == "0");
	};
	auto negated = [&](const std::string& x) -> std::string {
		if (is_const(x)) return x == "1" ? "0" : "1";
		return "!" + x;
	};
	// a -> b, folded
	auto implied = [&](const std::string& a, const std::string& b)
		-> std::string
	{
		if (is_const(a)) return a == "1" ? b : "1";
		if (is_const(b)) return b == "1" ? "1" : negated(a);
		return "(" + a + " -> " + b + ")";
	};
	// a <-> b (or a ^ b when differ), folded
	auto same = [&](const std::string& a, const std::string& b, bool differ)
		-> std::string
	{
		if (is_const(a) && is_const(b))
			return (a == b) != differ ? "1" : "0";
		if (is_const(a)) return (a == "1") != differ ? b : negated(b);
		if (is_const(b)) return (b == "1") != differ ? a : negated(a);
		return "(" + a + (differ ? " ^ " : " <-> ") + b + ")";
	};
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
			return negated(build_guard_skel(inner.first()));
		case tau::wff_and:
		case tau::wff_or: {
			// N-ary: every child, not only the first two
			const bool conj = nt == tau::wff_and;
			const std::string op = conj ? " & " : " | ";
			std::vector<std::string> cs;
			for (size_t i = 0; i < inner.children_size(); ++i)
				cs.push_back(build_guard_skel(inner.child(i)));
			if (fold) {
				const std::string unit = conj ? "1" : "0";
				if (std::ranges::find(cs, conj ? "0" : "1") != cs.end())
					return conj ? "0" : "1";
				std::erase(cs, unit);
				if (cs.empty()) return unit;
				if (cs.size() == 1) return cs[0];
			}
			std::string out;
			for (size_t i = 0; i < cs.size(); ++i)
				out += (i ? op : "") + cs[i];
			return "(" + out + ")";
		}
		case tau::wff_xor:
		case tau::wff_imply:
		case tau::wff_equiv:
		case tau::wff_rimply: {
			// operands in written order: the first leaf with no constant
			// is the one the refusal names
			const std::string a = build_guard_skel(inner.first());
			const std::string b = build_guard_skel(inner.second());
			if (nt == tau::wff_xor) return same(a, b, true);
			if (nt == tau::wff_equiv) return same(a, b, false);
			return nt == tau::wff_imply ? implied(a, b) : implied(b, a);
		}
		case tau::wff_conditional: {
			const std::string c = build_guard_skel(inner.first());
			const std::string a = build_guard_skel(inner.second());
			const std::string b = build_guard_skel(inner.third());
			if (is_const(c)) return c == "1" ? a : b;
			return "((" + c + " -> " + a + ") & (!" + c + " -> " + b + "))";
		}
		case tau::constraint:
			return ctn_holds_at<node>(t.first(), ctn_step) ? "1" : "0";
		default:
			// a quantifier or a stream-free residue: no constant stands
			// for it in either polarity
			if (!bad_leaf) bad_leaf = n;
			return "1";
		}
	};
	// C holds at every step its clause asks, from @p start on (it sits
	// under G, or is a bare clause), and its positional atoms are fixed, so
	// only its time constraints vary: each kind is constant past its
	// numeral, so the steps from start up to the largest numeral and the
	// one after it cover every step.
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
	auto guard_skel = [&](tref C, int_t km, int_t start,
		std::string& before) -> result<std::string>
	{
		result<std::string> rr;
		int_t last = -1;
		for (tref ctn : tau::get(C).select_top(is<node, tau::constraint>)) {
			const auto& ct = tau::get(ctn);
			last = std::max(last, get_payload_int<node>(
				ct[0][0].is(tau::num) ? ct[0][0] : ct[0][1]));
		}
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
		for (ctn_step = std::min(start, last + 1); ctn_step <= last + 1;
			++ctn_step)
		{
			poll_limits();
			std::string s = build_guard_skel(C);
			if (ltl_finite_decision) {
				// an instance that always holds binds nothing
				if (s == "1" || !seen.insert(s).second) continue;
				// with no time constraint the one instance is step 0's;
				// the one past the numerals is first asked at start
				const int_t at = last < 0 ? 0 : std::max(ctn_step, start);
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
		TAU_TRY(std::string guarded, guard_skel(C, km, hoist_starts[c],
			before));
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
// every shift >= 0. The variables are built with the hooks on whatever the
// caller has: only then does the node of the offset take the type of what is
// in it, and a read with that type is another tree than one without. The rest
// of the formula is rebuilt as the caller has it.
template <NodeType node>
tref shift_io_vars(tref fm, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	std::optional<use_hooks_guard<node>> one_spelling(std::in_place, true);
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
	one_spelling.reset();
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// ── present-time twins of past-reading atoms ────────────────────────────────
// A system atom whose io_vars all read t-k (k >= 1) is decided k steps before
// the step that reads it, but ltlsynt sees its prop as a free choice at that
// later step. For the observed abstraction, its present-time twin (the same
// atom read at t) gets a prop of its own tied by G(twin <-> X^k(prop)), so
// a strategy sets the value while it is still open. The twins come after
// the consistency constraints and so are not constrained by them.
template <NodeType node>
void add_present_twins(
    std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<std::string>& output_props,
    std::string& skeleton)
{
	using tau = tree<node>;
	size_t next = next_prop_index(atoms);
	const size_t n = atoms.size();
	for (size_t i = 0; i < n; ++i) {
		tref a = atoms[i].first;
		if (atom_is_positional<node>(a) || is_pure_input_atom<node>(a))
			continue;
		auto k = atom_uniform_shift<node>(a);
		if (!k || *k < 1) continue;
		tref twin = shift_io_vars<node>(a, *k);
		std::string pname;
		for (auto& [b, bname] : atoms)
			if (!atom_is_positional<node>(b)
				&& tau::subtree_equals(shift_io_vars<node>(b, 0), twin))
					{ pname = bname; break; }
		if (pname.empty()) {
			pname = "p" + std::to_string(next++);
			atoms.emplace_back(twin, pname);
			output_props.push_back(pname);
		}
		const std::string later = nested_next(atoms[i].second, *k);
		std::string c = "G(" + pname + " <-> " + later + ")";
		if (skeleton.find(c) == std::string::npos) skeleton += " && " + c;
	}
}

// An input atom whose io_vars all read t-k (k >= 1) is decided by the
// environment k steps before the step that reads it, but ltlsynt lets the
// environment choose its prop at that later step, after the system's
// outputs in between. Under ltl_input_twins, its present-time twin joins
// the atoms as an input, so the shift chains tie the two by an
// assumption and the consistency constraints cover the twin.
template <NodeType node>
void add_input_twins(
    std::vector<std::pair<tref, std::string>>& atoms,
    std::vector<std::string>& input_props)
{
	using tau = tree<node>;
	size_t next = next_prop_index(atoms);
	const size_t n = atoms.size();
	for (size_t i = 0; i < n; ++i) {
		tref a = atoms[i].first;
		if (atom_is_positional<node>(a) || !is_pure_input_atom<node>(a))
			continue;
		auto k = atom_uniform_shift<node>(a);
		if (!k || *k < 1) continue;
		tref twin = shift_io_vars<node>(a, *k);
		if (std::none_of(atoms.begin(), atoms.end(), [&](auto& b) {
			return !atom_is_positional<node>(b.first)
				&& tau::subtree_equals(
					shift_io_vars<node>(b.first, 0), twin); }))
		{
			std::string pname = "p" + std::to_string(next++);
			atoms.emplace_back(twin, pname);
			input_props.push_back(pname);
		}
	}
}

// ── Internal: solve LTL(ABA) problem ─────────────────────────────────────────
//
// Bundles the common steps shared by is_ltl_aba_realizable and
// ltl_to_safety_formula_full: atom extraction, classification, skeleton + ABA
// consistency constraints, ltlsynt call, HOA parse.
//
// Its result, declared in ltl_aba.h: the atoms, the input and output props
// and the strategy automaton, with what the later passes need. The caller
// must perform the ABA oracle check if desired.
template <NodeType node>
struct ltl_aba_solution {
	std::vector<std::pair<tref, std::string>> atoms;
	std::vector<std::string> input_props;
	std::vector<std::string> output_props;
	std::vector<int_t> step_guard_ks; // thresholds append_step_guard_drivers drove, ascending k
	std::string skeleton;         // skeleton sent to ltlsynt
	// The skeleton without the consistency constraints and the shift
	// chains, which the data game reads off the data itself; empty when
	// the solution came from another route.
	std::string game_skeleton;
	std::vector<std::string> shift_chain_constraints;
	std::vector<std::string> consistency_constraints;
	hoa_automaton aut;
	// Set only when apply_step_counter_encoding rewrote positional atoms
	// away (atom_is_positional can no longer find them); -1 means
	// build_program_desc derives highest_initial_pos from `atoms` as usual.
	int_t counter_highest_initial_pos = -1;
	// Built under ltl_observed_abstraction: a losing strategy gets
	// observations (add_forceability_observations) instead of a verdict.
	bool observed = false;
	// Input props add_forceability_observations introduced. They give the
	// environment choices the data may not allow, so once one exists an
	// UNREALIZABLE answer from ltlsynt is not a verdict.
	std::vector<std::string> observation_props;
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
// prop's literal goes unless the rest of the cube forces it; the oracles
// and the executed strategy then read the labels alike. A label that is
// not a sum of products, or a cube leaving the step open, keeps its
// literals.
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

// ── Window oracle (cross-step ABA feasibility) ───────────────────────────────
//
// guard_is_aba_feasible checks one strategy edge in isolation, so a relation
// spanning three or more consecutive steps -- an atom whose own io_vars
// already mix two shifts, related to a second atom at a third -- is
// invisible to it. This walks every window of W consecutive strategy edges
// and asks the ABA oracle about the whole window's joint guard instead.

// Re-indexes every relative io_var of `fm` to the window's shared
// reference frame, anchored at the window's LAST position: an io_var
// `x[t-j]` at window position `s` denotes instant `s-j`, which becomes
// `x[t-((W-1-s)+j)]` once every position's "t" is the window's final
// instant. Positional io_vars (x[N]) are absolute and untouched.
template <NodeType node>
static tref reindex_to_window_frame(tref fm, int_t shift_add) {
	return shift_io_vars<node>(fm, -shift_add);
}

/// The strategy paths window_infeasible_paths checked, and the guards it
/// prepared for them, for tests.
inline size_t window_oracle_paths_checked = 0;
inline size_t window_oracle_guards_prepared = 0;

// The blocking clauses window_infeasible_paths found.
struct window_oracle_result {
	std::vector<std::string> blocking_clauses;
};

// Walks every path of W consecutive edges in sol.aut (from every state) and
// checks whether its joint guard -- literals re-indexed to a shared window
// frame -- is ABA-feasible. A jointly infeasible path the environment can
// still reach (its pure-input part alone stays feasible) is reported as a
// `G(!(...))` blocking clause for the caller to add and re-synthesize with.
// The walk is over the paths of a finite automaton to a fixed depth, so it
// ends by itself; no count of paths ends it, only the limits of the command,
// which it polls at every step.
template <NodeType node>
result<window_oracle_result> window_infeasible_paths(
    const ltl_aba_solution<node>& sol, int_t W)
{
	using tau = tree<node>;
	result<window_oracle_result> r;
	window_oracle_result wor;
	if (W <= 1) return r.with_value(std::move(wor));

	auto types_seen = formula_type_set<node>::from_atoms(sol.atoms);
	const bool single_type = types_seen.single_type();

	// Conjoin a set of position formulas, partitioned per BA type unless
	// every atom shares one type (see guard_conj_feasible's trefs overload).
	auto conj_feasible = [&](const trefs& fs, bool proven = false)
		-> result<bool>
	{
		return guard_conj_feasible<node>(fs, single_type, proven);
	};

	// One product = a conjunction of kept literals; an empty product means
	// that branch is unconstrained, which absorbs the whole disjunction.
	auto build_or = [&](const std::vector<trefs>& prods) -> tref {
		for (auto& p : prods) if (p.empty()) return tau::_T();
		if (prods.empty()) return tau::_F();
		tref res = nullptr;
		for (auto& p : prods) {
			tref conj = tau::_T();
			for (tref l : p) conj = tau::build_wff_and(conj, l);
			res = res ? tau::build_wff_or(res, conj) : conj;
		}
		return res;
	};

	std::vector<const hoa_edge*> path;

	// The live products of each guard label, and whether it is dead: a
	// pure function of the label, the propositions and the atoms, which
	// are fixed for this call. A strategy has few guard labels and many
	// paths, so each label is prepared once.
	std::map<std::string, std::pair<std::vector<guard_product<node>>, bool>>
		prepared;
	auto check_path = [&](const std::vector<const hoa_edge*>& edges)
		-> result<void> {
		result<void> cr;
		trefs feasibility_terms, input_only_terms;
		std::vector<std::string> label_terms(edges.size());
		bool any_data = false;

		for (size_t s = 0; s < edges.size(); ++s) {
			auto it = prepared.find(edges[s]->guard_label);
			if (it == prepared.end()) {
				bool dead_guard = false;
				auto built = cr.merge_take(
					build_guard_live_products<node>(
						edges[s]->guard_label, sol.aut.aps,
						sol.atoms, single_type, &dead_guard));
				if (!built) return cr;
				++window_oracle_guards_prepared;
				it = prepared.emplace(edges[s]->guard_label,
					std::make_pair(std::move(*built), dead_guard)).first;
			}
			// guard parses to F -- path is dead
			if (it->second.second) return cr;
			const std::vector<guard_product<node>>* live = &it->second.first;

			std::vector<trefs> kept, kept_input;
			std::vector<std::string> product_strs;
			bool position_vacuous = live->empty();
			for (auto& p : *live) {
				trefs lits, input_lits;
				std::vector<std::pair<std::string, bool>> named;
				for (auto& gl : p.lits) {
					// A literal over a not-yet-existing instant re-indexes
					// below to a free variable -- harmless, not a conflict.
					lits.push_back(gl.lit);
					if (gl.pure_input) input_lits.push_back(gl.lit);
					if (auto nl = name_literal<node>(gl, sol.atoms))
						named.push_back(std::move(*nl));
				}
				if (lits.empty()) position_vacuous = true;
				kept.push_back(std::move(lits));
				kept_input.push_back(std::move(input_lits));
				if (!named.empty())
					product_strs.push_back(product_clause_text(named));
			}
			if (position_vacuous) continue; // guard is T here -- no constraint

			any_data = true;
			int_t shift_add = (int_t)edges.size() - 1 - (int_t)s;
			feasibility_terms.push_back(
				reindex_to_window_frame<node>(build_or(kept), shift_add));
			input_only_terms.push_back(
				reindex_to_window_frame<node>(build_or(kept_input), shift_add));

			if (product_strs.empty()) continue; // no user-facing name here
			if (product_strs.size() == 1) label_terms[s] = product_strs[0];
			else {
				std::string joined = product_strs[0];
				for (size_t i = 1; i < product_strs.size(); ++i)
					joined += " || " + product_strs[i];
				label_terms[s] = "(" + joined + ")";
			}
		}

		if (!any_data) return cr; // no data constraint in this window
		{
			auto fine = cr.merge_take(conj_feasible(feasibility_terms,
				/*proven=*/true));
			if (!fine) return cr;
			if (*fine) return cr; // window is fine
		}

		// Jointly infeasible; but if the environment itself can never
		// drive the path (its pure-input part is already infeasible),
		// the path is dead, not evidence against the strategy.
		{
			auto input_ok = cr.merge_take(
				conj_feasible(input_only_terms));
			if (!input_ok) return cr;
			if (!*input_ok) return cr;
		}

		std::string body;
		for (size_t s = 0; s < label_terms.size(); ++s) {
			if (label_terms[s].empty()) continue;
			const std::string term = nested_next(label_terms[s],
				static_cast<int_t>(s));
			body += body.empty() ? term : " && " + term;
		}
		if (body.empty()) return cr;
		wor.blocking_clauses.push_back("G(!(" + body + "))");
		return cr;
	};

	std::function<result<void>(size_t, size_t)> dfs =
		[&](size_t state, size_t depth) -> result<void> {
		result<void> dr;
		poll_limits();
		if (depth == (size_t)W) {
			++window_oracle_paths_checked;
			return check_path(path);
		}
		for (auto& e : sol.aut.edges[state]) {
			path.push_back(&e);
			auto sub = dr.merge_ok(dfs(e.dst, depth + 1));
			path.pop_back();
			if (!sub) return dr;
		}
		return dr;
	};
	for (size_t s0 = 0; s0 < sol.aut.num_states; ++s0)
		if (!r.merge_ok(dfs(s0, 0))) return r;

	return r.with_value(std::move(wor));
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

// ── Strategy check against the data (exact oracle) ──────────────────────────
//
// The edge and window oracles ask whether a guard, or a window of guards, has
// SOME satisfying data. That existential reading lets the system pick past
// values and inputs, so a strategy can pass them without winning: the
// environment picks each input after the history is fixed, and a chain of
// relations longer than the window never gets checked as a whole.
//
// This check plays the strategy against the data. The state of the game is
// the strategy state and the last L values of every stream (L = the deepest
// lookback of the atoms). For each strategy state s, R_s is a formula over
// those L past values: the histories from which the strategy wins from s.
// It is the greatest fixpoint of
//   R_s = all I[t] ex O[t] ( OR_{edge s -> d} guard(edge) && R_d(shifted) )
// where I[t] and O[t] are the current input and output values, guard is the
// edge's label over the data atoms, and the shift makes R_d read the history
// one step later. Starting from R_s = T, each round eliminates the
// quantifiers. The strategy wins when the steps before step 0, each played
// like any other step (reached_before_start), can reach R_init.
//
// The rounds have no cap: only the limits of the command end them early.
// A round never adds a history to an R_s, and it counts as a change only
// when a check finds a history it removes, so the rounds that do not end
// the fixpoint shrink an R_s as a set. The R_s are sets of histories the
// formula's constants define, of which there are finitely many (see the
// top of ltl_aba_data_game.tmpl.h), so the fixpoint ends.

// The answer of strategy_wins_on_data.
enum class strategy_data_verdict { wins, loses, undecided };

// `rounds` receives the number of fixpoint rounds run. `won_init`, when
// given, receives R_init of a strategy that wins.
template <NodeType node>
result<strategy_data_verdict> strategy_wins_on_data(
    const ltl_aba_solution<node>& sol, size_t& rounds,
    tref* won_init = nullptr)
{
	using tau = tree<node>;
	result<strategy_data_verdict> r;
	rounds = 0;
	const auto& aut = sol.aut;
	const size_t k = aut.num_states;
	if (k == 0 || aut.initial_state >= k)
		return r.with_value(strategy_data_verdict::undecided);

	auto io_vars_of = [](tref fm) {
		return tau::get(fm).select_top(is_child<node, tau::io_var>);
	};
	// A positional io_var has no place in the history window.
	for (auto& [a, _] : sol.atoms)
		for (tref v : io_vars_of(a))
			if (is_io_initial<node>(v))
				return r.with_value(
					strategy_data_verdict::undecided);

	auto shift_vars = [](tref fm, int_t delta) {
		return shift_io_vars<node>(fm, delta);
	};

	// The edge guards over the atoms, in the same io_var spelling as the
	// shifted invariants.
	std::vector<std::vector<std::pair<tref, size_t>>> guards(k);
	for (size_t s = 0; s < k; ++s)
		for (const auto& e : aut.edges[s]) {
			if (e.dst >= k)
				return r.with_value(
					strategy_data_verdict::undecided);
			TAU_TRY(tref g, guard_to_aba<node>(
				e.guard_label, aut.aps, sol.atoms));
			guards[s].emplace_back(shift_vars(g, 0), e.dst);
		}

	data_quantifier<node> dq;
	auto drain = [&]() { r.append(std::move(dq.rep)); dq.rep.clear(); };

	std::vector<tref> R(k, tau::_T());
	for (rounds = 0; ; ) {
		check_limits();
		++rounds;
		std::vector<tref> next(k);
		bool changed = false;
		for (size_t s = 0; s < k; ++s) {
			tref body = tau::_F();
			for (auto& [g, d] : guards[s])
				body = tau::build_wff_or(body,
					tau::build_wff_and(g, shift_vars(R[d], 1)));
			// Inputs of step t outermost, then its outputs: the system
			// answers the inputs it sees.
			auto [ins, outs] = data_quantifier<node>::current_vars(body);
			tref q = body;
			for (tref v : outs) q = dq.quantify(v, q, true);
			for (tref v : ins) q = dq.quantify(v, q, false);
			tref n = dq.eliminate(q);
			drain();
			if (!n) return r.with_value(
				strategy_data_verdict::undecided);
			next[s] = n;
			// next[s] implies R[s], so they differ only if R[s] admits a
			// history next[s] rules out.
			if (!tau::subtree_equals(n, R[s])) {
				auto fr = aba_existential_feasible<node>(
					tau::build_wff_and(R[s],
						tau::build_wff_neg(n)));
				bool feasible = fr.has_value() && fr.value();
				r.append(std::move(fr).report());
				if (feasible) changed = true;
			}
		}
		R = std::move(next);
		auto reached = dq.reached_before_start(R[aut.initial_state]);
		drain();
		if (!reached) return r.with_value(
			strategy_data_verdict::undecided);
		if (!*reached) return r.with_value(
			strategy_data_verdict::loses);
		if (!changed) {
			if (won_init) *won_init = R[aut.initial_state];
			return r.with_value(strategy_data_verdict::wins);
		}
	}
}

// The observations are functions of the data, so a combination of their
// values no data produces is not a move of the environment: it is assumed
// away, as the minimal infeasible partial valuations G(!(...)) wrapped
// around the skeleton. However many props there are: the walk over the
// partial valuations is finite and polls the limits of the command, and
// leaving some combination unassumed would only leave the environment more
// choices than the data gives it.
template <NodeType node>
result<void> assume_observation_consistency(
	ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<void> r;
	const auto& obs = sol.observation_props;
	const size_t n = obs.size();
	if (n == 0) return r;
	std::vector<tref> fm(n);
	for (size_t i = 0; i < n; ++i)
		for (auto& [a, name] : sol.atoms)
			if (name == obs[i]) { fm[i] = a; break; }
	// A partial valuation: the (index, value) pairs of the props it sets, by
	// increasing index. The sets are as many as the props, so they are
	// vectors and not bit masks of a machine word.
	using literals = std::vector<std::pair<size_t, bool>>;
	std::vector<literals> infeasible;
	auto covered = [&](const literals& lits) {
		for (const auto& m : infeasible)
			if (std::includes(lits.begin(), lits.end(),
				m.begin(), m.end())) return true;
		return false;
	};
	std::string assumptions;
	auto check = [&](const literals& lits) {
		poll_limits();
		if (covered(lits)) return;
		tref conj = tau::_T();
		std::vector<std::pair<std::string, bool>> named;
		for (const auto& [i, pos] : lits) {
			conj = tau::build_wff_and(conj,
				pos ? fm[i] : tau::build_wff_neg(fm[i]));
			named.emplace_back(obs[i], pos);
		}
		auto fr = aba_existential_feasible<node>(conj);
		bool feasible = fr.has_value() && fr.value();
		r.append(std::move(fr).report());
		if (feasible) return;
		infeasible.push_back(lits);
		std::string c = "G(!(" + product_clause_text(named) + "))";
		if (sol.skeleton.find(c) != std::string::npos) return;
		assumptions += (assumptions.empty() ? "" : " && ") + c;
	};
	// The values of the props at `chosen` (indices, highest first), the
	// highest prop varying slowest and 0 before 1.
	std::vector<size_t> chosen;
	literals lits;
	auto values = [&](auto& self, size_t at) -> void {
		if (at == chosen.size()) {
			check(literals(lits.rbegin(), lits.rend()));
			return;
		}
		for (bool pos : { false, true }) {
			lits.emplace_back(chosen[at], pos);
			self(self, at + 1);
			lits.pop_back();
		}
	};
	// The sets of `left` props below index `below`, as chosen (highest
	// first), the set with the lower highest prop first. Called by
	// increasing size, so that a smaller infeasible valuation is known
	// before a set it covers is reached.
	auto subsets = [&](auto& self, size_t left, size_t below) -> void {
		if (left == 0) { values(values, 0); return; }
		for (size_t top = left - 1; top < below; ++top) {
			chosen.push_back(top);
			self(self, left - 1, top);
			chosen.pop_back();
		}
	};
	for (size_t k = 1; k <= n; ++k) subsets(subsets, k, n);
	if (!assumptions.empty())
		sol.skeleton = "(" + assumptions + ") -> (" + sol.skeleton + ")";
	return r;
}

// A product of a strategy edge claims values for the atoms of one step; its
// pure-input literals are what lets the edge fire. A claim the system cannot
// force every time the edge fires -- the environment picks the current
// inputs, and the history has already decided part of it -- is what makes a
// strategy lose against the data while every guard has some data. Such a
// claim gets an input prop observing whether the data lets the system force
// it now (the claim with the current outputs quantified away), and the
// constraint G(claim -> observation), so the next strategy makes the claim
// only when it can be kept. A single literal that cannot be forced is
// observed on its own, which serves every product making it; a product is
// observed whole only when each of its literals can be forced alone.
// Returns the constraints, none when every claim can be forced.
template <NodeType node>
result<std::vector<std::string>> add_forceability_observations(
    ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<std::vector<std::string>> r;
	std::vector<std::string> clauses;
	const bool single_type =
		formula_type_set<node>::from_atoms(sol.atoms).single_type();
	size_t next = next_prop_index(sol.atoms);
	data_quantifier<node> dq;
	std::set<std::string> seen;
	auto is_observation = [&](const std::string& name) {
		return std::find(sol.observation_props.begin(),
			sol.observation_props.end(), name)
				!= sol.observation_props.end();
	};
	// Observes `claim` (named `text`) unless it can be forced whenever
	// `trigger` holds; true when it can.
	auto observe = [&](tref claim, tref trigger, const std::string& text) {
		auto [ins, outs] = data_quantifier<node>::current_vars(claim);
		tref forceable = claim;
		for (tref v : outs) forceable = dq.quantify(v, forceable, true);
		forceable = dq.eliminate(forceable);
		r.append(std::move(dq.rep));
		dq.rep.clear();
		if (!forceable) return true;
		auto fr = aba_existential_feasible<node>(tau::build_wff_and(
			trigger, tau::build_wff_neg(forceable)));
		// an undecided check counts as a claim that cannot be forced
		const bool forced = fr.has_value() && !fr.value();
		r.append(std::move(fr).report());
		if (forced) return true;
		if (!seen.insert(text).second) return false;
		if (sol.skeleton.find("G(" + text + " -> ") != std::string::npos)
			return false;
		std::string obs = "p" + std::to_string(next++);
		sol.atoms.emplace_back(forceable, obs);
		sol.input_props.push_back(obs);
		sol.observation_props.push_back(obs);
		clauses.push_back("G(" + text + " -> " + obs + ")");
		return false;
	};
	const std::vector<std::pair<tref, std::string>> atoms = sol.atoms;
	for (size_t s = 0; s < sol.aut.num_states; ++s)
		for (const auto& e : sol.aut.edges[s])
		{
		TAU_TRY(auto live, build_guard_live_products<node>(
			e.guard_label, sol.aut.aps, atoms, single_type));
		for (auto& p : live)
		{
			tref claim = tau::_T(), trigger = tau::_T();
			std::vector<std::pair<tref, std::pair<std::string, bool>>> own;
			std::vector<std::pair<std::string, bool>> named;
			bool all_named = true;
			for (auto& gl : p.lits) {
				claim = tau::build_wff_and(claim, gl.lit);
				auto nl = name_literal<node>(gl, atoms);
				if (!nl) { all_named = false; continue; }
				// an earlier observation is the environment's, like an
				// input literal
				if (gl.pure_input || is_observation(nl->first))
					trigger = tau::build_wff_and(trigger, gl.lit);
				else own.emplace_back(gl.lit, *nl);
				named.push_back(std::move(*nl));
			}
			if (!all_named || own.empty()) continue;
			bool each_forceable = true;
			for (auto& [lit, nl] : own)
				if (!observe(lit, trigger, product_clause_text({ nl })))
					each_forceable = false;
			if (each_forceable)
				observe(claim, trigger, product_clause_text(named));
		}
		}
	if (!clauses.empty())
		if (!r.merge_ok(assume_observation_consistency<node>(sol)))
			return r;
	return r.with_value(std::move(clauses));
}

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
// whose value depends on the inputs to come, so is_ltl_aba_realizable hides
// it from the system when the formula reads an input. The identities below
// remove such an operator and keep the language of the formula, so it needs
// no tester. The positions are the steps of a trace, which starts at step
// 0: there is no step before it, and `φ S ψ`, `φ T ψ`, `O ψ` and `H ψ` are
// ψ at step 0.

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
// 0 alone. @p always_at_start holds when an `always` there is asked from
// step 0 too (rewrite_past_over_future); like @p at_start it is dropped
// below a temporal operator.
template <NodeType node>
tref rewrite_past_over_future_rec(tref fm, bool at_start,
	bool always_at_start)
{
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
			? rewrite_past_over_future_rec<node>(c, at_start && boolean,
				always_at_start && boolean)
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
		// The identities below drop φ. A clause starts at the deepest
		// lookback it reads (README "Lookback initialization"), so a φ
		// that reads further back than ψ keeps its operator.
		if (body_max_lookback<node>(oop.first())
			> body_max_lookback<node>(psi)) return out;
		// φ S ψ ≡ ψ for persistent ψ: j = t witnesses ψ@t, and a witness
		// j <= t gives ψ@t. φ T ψ ≡ ψ for antipersistent ψ: j = t demands
		// ψ@t, and ψ@t gives ψ at every j <= t. O and H are the cases
		// φ = T.
		if (nt == tau::wff_since ? is_persistent<node>(psi)
			: is_antipersistent<node>(psi)) return psi;
		// at step 0 both are ψ@0: there is no step before it. A bare `O ψ`
		// of the always part is asked first at the deepest lookback k, where
		// it still sees ψ at the steps before k, so with k > 0 it is no
		// clause `ψ` read at step 0 (`O(a U b)` with `o2[0] = 0` pinned and
		// `i1[t-1]` read: realizable, the clause `a U b` at 0 is not).
		if (at_start && always_at_start && is_read_at_one_step<node>(psi))
			return psi;
		return out;
	}
	if (nt == tau::wff_always && at_start && always_at_start) {
		tref body = oop.first();
		if (tref sep = separate_once_under_always<node>(body)) return sep;
		// G(c1 && c2) is G c1 && G c2
		const auto& bt = tau::get(body);
		if (!bt.child_is(tau::wff_and)) return out;
		trefs parts;
		bool any = false;
		for (size_t i = 0; i < bt[0].children_size(); ++i) {
			tref g = tau::build_wff_always(bt[0].child(i));
			tref s = rewrite_past_over_future_rec<node>(g, true,
				always_at_start);
			if (s != g) any = true;
			parts.push_back(s);
		}
		if (any) return tau::build_wff_and(parts);
	}
	return out;
}

// The step the always part of @p fm starts at: the deepest lookback of its
// top-level conjuncts but the sometimes, until, release and weak until
// ones, each of which is a clause of its own (README "Lookback
// initialization"). The identities of rewrite_past_over_future that hold
// at step 0 alone apply where no temporal operator stands above them,
// that is, in this part.
template <NodeType node>
static int_t always_part_start(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return always_part_start<node>(t[0].first());
	if (t.child_is(tau::wff_and)) {
		int_t k = 0;
		for (size_t i = 0; i < t[0].children_size(); ++i)
			k = std::max(k, always_part_start<node>(t[0].child(i)));
		return k;
	}
	if (t.child_is(tau::wff_sometimes) || t.child_is(tau::wff_until)
		|| t.child_is(tau::wff_release)
		|| t.child_is(tau::wff_weak_until)) return 0;
	return body_max_lookback<node>(fm);
}

// @p fm with each top-level conjunct `φ S ψ` or `φ T ψ` whose operands read
// the future, negated or not, asked at step @p k: `G([t = k] -> c)`. Such a
// conjunct belongs to the always part (always_part_start), which starts at
// its deepest lookback k, and sees the steps before k there. Left at the
// root, the skeleton reads it as a clause of its own, at step 0:
// `always o1[t] = i1[t-1] && o2[0] = 0 && o3[0] = 0 && O(o3 U o2)` was
// unrealizable, though `O(o3 U o2)` asked at step 1 is met by o2[1] = 1.
template <NodeType node>
tref ask_root_past_at_step(tref fm, int_t k) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis)) {
		tref in = t[0].first();
		tref out = ask_root_past_at_step<node>(in, k);
		return out == in ? fm : out;
	}
	if (t.child_is(tau::wff_and)) {
		trefs kids;
		bool changed = false;
		for (size_t i = 0; i < t[0].children_size(); ++i) {
			tref c = t[0].child(i);
			kids.push_back(ask_root_past_at_step<node>(c, k));
			if (kids.back() != c) changed = true;
		}
		return changed ? tau::get(tau::wff,
			tau::get(tau::wff_and, kids.data(), kids.size())) : fm;
	}
	tref p = fm;
	while (tau::get(p).child_is(tau::wff_neg)
		|| tau::get(p).child_is(tau::wff_parenthesis))
			p = tau::get(p)[0].first();
	const auto& pt = tau::get(p);
	if (!(pt.child_is(tau::wff_since) || pt.child_is(tau::wff_trigger))
		|| !past_operands_read_future<node>(pt[0])) return fm;
	tref at_k = tau::build_wff_ctn_eq(tau::get(tau::ctnvar, "t"),
		tau::get_num(static_cast<uint64_t>(k)));
	return tau::build_wff_always(tau::build_wff_imply(at_k, fm));
}

/** @internal @copydoc root_past_over_future_at_always_start @endinternal */
template <NodeType node>
tref root_past_over_future_at_always_start(tref fm) {
	if (!has_past_operators<node>(fm)) return fm;
	const int_t k = always_part_start<node>(fm);
	return k > 0 ? ask_root_past_at_step<node>(fm, k) : fm;
}

/** @internal @copydoc rewrite_past_over_future @endinternal */
template <NodeType node>
tref rewrite_past_over_future(tref fm, bool at_start) {
	if (!has_past_operators<node>(fm)) return fm;
	// The identities for `always` at the root read it from step 0: a past
	// operator under it sees every step from 0 on, and so does the `W` or
	// the `G` that replaces it only when asked at 0. The always statements
	// of a formula, with its bare conjuncts, start together at the deepest
	// lookback k they read (README "Lookback initialization"), while `O ψ`
	// there still sees the steps before k, so `G(β || O ψ)` asked from k is
	// no `β W ψ` asked at k: `realizable G(([t >= 1] && i1[t-1] = 1) ||
	// O(F [t = 0]))` became F. Such a formula keeps its `always`, for the
	// past testers. A top-level sometimes, until, release or weak until is
	// a clause of its own, whose lookback does not move that start. The
	// written lookback decides, before an identity drops one.
	const int_t k = at_start ? always_part_start<node>(fm) : 0;
	// A revision reads its lookbacks from the steps the run played, so its
	// always part starts at its own step.
	if (k > 0 && !ltl_past_from_start_time)
		fm = ask_root_past_at_step<node>(fm, k);
	const bool always_at_start = at_start && k == 0;
	// every identity removes a past operator and adds none
	for (;;) {
		tref next = rewrite_past_over_future_rec<node>(fm, at_start,
			always_at_start);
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
result<tref> build_carrier_eq_aux(const std::string& name, int shift, int value) {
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
	TAU_TRY(tref fm, get_built_text<node>(expr, tau::wff));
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
result<tref> compile_since_trigger_rec(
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
		// (`seed_since_aux_bits`), as it pre-populates the Mealy state
		// bits. A seed and no formula: it stays in one BA type and reads no
		// negative time index.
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

#endif // __IDNI__TAU__LTL_ABA_NORMALIZATION_TMPL_H__
