// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_builders.tmpl.h - LTL skeleton, decision, execution and explanation

#ifndef __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__
#define __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {


// The driver of step_guard_prop(k): !g & X(!g & X(... X(G(g)))), g low at
// steps [0, k) and G-true from k, with k X's in all. It is built from both
// ends in one pass, not by wrapping k times, which copies the text k times;
// k is a user's position, so it polls the limits.
// One nested conjunction is linear in k. Conjoining X^i(!g) for each i < k
// as separate chains is quadratic in k, and the text goes into the skeleton
// and the data game that read it.
inline std::string step_guard_driver(const std::string& g, int_t k) {
	if (k <= 0) return "G(" + g + ")";
	const size_t n = static_cast<size_t>(k);
	const std::string low = "!" + g + " & X(";
	std::string out = "(";
	// Grow the text as the loop runs. Reserving the entire user-supplied
	// distance can exhaust address space before the first limit check.
	for (size_t i = 0; i < n; ++i) {
		poll_limits();
		out += low;
	}
	out += "G(" + g + ")";
	// the k X( parentheses and the one around the whole driver
	out.append(n + 1, ')');
	return out;
}

// Drives each step_guard_prop(k) low for steps [0, k) and G-true from k
// on, as step_guard_driver builds it, registered as an output the way
// apply_step_counter_encoding drives its own bits.
template <NodeType node>
void append_step_guard_drivers(ltl_aba_solution<node>& sol,
	const std::set<int_t>& step_guards)
{
	for (int_t k : step_guards) {
		std::string g = step_guard_prop(k);
		sol.output_props.push_back(g);
		sol.step_guard_ks.push_back(k);
		sol.skeleton += " & " + step_guard_driver(g, k);
		LOG_DEBUG << "Step guard " << g << " driven true from step " << k;
	}
}

// The text of a data atom as a user writes it: the normal form `f' = 0`
// prints as `f = 1` and `f' != 0` as `f != 1`.
// The comparison @p a as atom_text writes it, as a tree; @p a itself when
// it has no `f' = 0` shape.
template <NodeType node>
static tref comparison_as_written(tref a) {
	using tau = tree<node>;
	const tau& t = tau::get(a);
	const bool eq = t.child_is(tau::bf_eq), neq = t.child_is(tau::bf_neq);
	if (!(eq || neq) || !t[0][0].child_is(tau::bf_neg) || !t[0][1].equals_0())
		return a;
	tref f = tau::trim2(t[0].first());
	tref one = tau::_1(find_ba_type<node>(t[0].first()));
	return eq ? tau::build_bf_eq(f, one) : tau::build_bf_neq(f, one);
}

// The text of a proposition as a user writes it: the normal form `f' = 0`
// prints as `f = 1` and `f' != 0` as `f != 1`, also inside a data
// subformula.
template <NodeType node>
static std::string atom_text(tref a) {
	using tau = tree<node>;
	// with hooks on, the built atom folds back to the normal form
	use_hooks_guard<node> hooks_off(false);
	if (is_aba_comparison<node>(a))
		return tau::get(comparison_as_written<node>(a)).to_str();
	subtree_map<node, tref> written;
	for (tref c : tau::get(a).select_top(is_aba_comparison<node>))
		if (tref w = comparison_as_written<node>(c); w != c) written[c] = w;
	if (written.empty()) return tau::get(a).to_str();
	return tau::get(rewriter::replace<node>(a, written)).to_str();
}

// The text of each data atom by its prop, when ltl-witness prints them.
template <NodeType node>
ltlsynt_legend ltlsynt_legend_of(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	ltlsynt_legend legend;
	if (ltl_witness_suppressed
		|| (!ltl_witness_param && !ltl_witness_into_report)) return legend;
	for (const auto& [a, p] : atoms)
		legend.emplace_back(p, atom_text<node>(a));
	return legend;
}

/** @internal @copydoc solve_ltl_aba @endinternal */
// Under a decision over finite traces, reads @p skeleton, the formula part
// of a skeleton, over the finite traces of LTLf: ltlfilt relativises it to
// ltl_alive_prop, an output, so the system chooses where the trace ends.
// Tester definitions and step guards hold at every step.
template <NodeType node>
static result<void> read_over_finite_traces(std::string& skeleton,
	ltl_aba_solution<node>& sol)
{
	result<void> r;
	if (!ltl_finite_decision) return r;
	TAU_TRY(skeleton, from_ltlf(skeleton, ltl_alive_prop, 0));
	sol.output_props.emplace_back(ltl_alive_prop);
	return r;
}

// Hidden testers are inputs under their exact definition.
template <NodeType node>
static void append_skeleton_testers(ltl_aba_solution<node>& sol, tref fm,
	std::vector<past_temporal_tester>& testers)
{
	std::vector<past_temporal_tester> system, hidden;
	for (auto& t : testers)
		(past_tester_by_environment(t.reads_future) ? hidden : system)
			.push_back(std::move(t));
	append_tester_constraints(sol.skeleton, system);
	for (const auto& t : system) sol.output_props.push_back(t.state_var);
	append_step_guard_drivers<node>(sol, collect_time_guards<node>(fm));
	if (hidden.empty()) return;
	std::string definition = "1";
	append_tester_constraints(definition, hidden, true);
	for (const auto& t : hidden) sol.input_props.push_back(t.state_var);
	sol.skeleton = "(" + definition + ") -> (" + sol.skeleton + ")";
}

// The ltlsynt verdict on the abstraction @p sol, built by solve_ltl_aba up
// to that call: its strategy, or nullopt. @p partial_out holds @p sol from
// before the call, so a call that gives no verdict leaves it there too.
template <NodeType node>
result<std::optional<ltl_aba_solution<node>>>
synthesize_ltl_aba(ltl_aba_solution<node> sol,
	ltl_aba_solution<node>* partial_out)
{
	result<std::optional<ltl_aba_solution<node>>> r;
	// what ltlsynt is given stays with the caller when it gives no verdict
	// (the trace of `ltl` shows it)
	if (partial_out) *partial_out = sol;
	TAU_TRY(auto v, call_ltlsynt(sol.skeleton, sol.input_props,
		sol.output_props, ltlsynt_legend_of<node>(sol.atoms)));
	if (!v.first) return r.with_value(std::nullopt);
	TAU_TRY(sol.aut, parse_hoa(v.second));
	TAU_TRY_VOID(gate_counter_props<node>(sol));
	if (!sol.atoms.empty())
		LOG_DEBUG << "Abstract strategy with " << sol.aut.num_states
			<< " states, to check against the data";
	return r.with_value(std::move(sol));
}

// @p fm with each comparison of the hidden stream of the guards of reads past
// the end (guard_reads_outside_trace) written over `= 1`. Over a one-bit carrier the
// normalizer writes the guard `!(o__ltl_alive[t+1] = 1)` as
// `o__ltl_alive[t+1] = 0`, an atomic comparison, which the skeleton reads as
// false past the end of the trace, where the guard holds.
template <NodeType node>
tref guards_over_one(tref fm) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> m;
	for (tref c : tau::get(fm).select_all(is_atomic_fm<node>)) {
		const auto& op = tau::get(c)[0];
		if (!op.is(tau::bf_eq) && !op.is(tau::bf_neq)) continue;
		tref guard = nullptr;
		std::optional<bool> value;
		// the comparison is `guard = 1` when positive, else `guard = 0`
		bool positive = op.is(tau::bf_eq);
		for (tref side : { op.first(), op.second() }) {
			while (tau::get(side).child_is(tau::bf_neg)) {
				side = tau::get(side)[0].first();
				positive = !positive;
			}
			const auto& s = tau::get(side);
			if (s.equals_1()) value = true;
			else if (s.equals_0()) value = false;
			else if (s.child_is(tau::variable)
				&& s[0].child_is(tau::io_var)
				&& is_ltl_guard_stream(get_var_name<node>(s.first())))
					guard = side;
		}
		if (!guard || !value) continue;
		tref holds = tau::build_bf_eq(guard, build_bf_t_type<node>(
			tau::get(guard).get_ba_type()));
		m[c] = *value == positive ? holds : tau::build_wff_neg(holds);
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

template <NodeType node>
result<std::optional<ltl_aba_solution<node>>>
solve_ltl_aba(tref fm, ltl_aba_solution<node>* partial_out, bool* deferred)
{
	using tau = tree<node>;
	result<std::optional<ltl_aba_solution<node>>> r;
	// Finding the comparisons that several propositions share, and the walk, can
	// ask the algebra whether two values of type tau differ, a decision with a
	// skeleton of its own: those of the outer decision are back when it ends.
	const scoped_value<subtree_set<node>> own_comparisons{
		shared_comparisons<node>(), {} };
	LOG_TRACE << "solve_ltl_aba/fm: " << LOG_FM(fm);
	// The caller may have already moved the origin of time.
	TAU_TRY(auto binders, temporal_binders<node>::prepare(fm, false));
	fm = binders.fm;

	// A past tester reads its operands at the current step. Over infinite
	// traces the clause is delayed (shift_forward_references); the direct
	// fixpoint route decides it over finite ones.
	if (ltl_finite_decision)
		if (tref p = past_reads_ahead<node>(fm)) {
			p = without_ltl_guards_for_message<node>(p);
			use_hooks_guard<node> hooks_on(true);
			return r.with_error(code::unsupported_operation,
				"a forward reference [t+k] in a clause with since or "
				"trigger is not supported over finite traces by the LTL "
				"pipeline", {{label::value, truncate_for_message(
					TAU_TO_STR(tau::reget(p)))}});
		}

	// Past operators (S, T) are handled at skeleton level via DFA temporal
	// testers (ppLTLTT approach), not by AST-level compile-away.  The
	// formula is passed to extract_data_atoms unchanged — S/T nodes are
	// transparent to atom extraction (they are temporal operators, not
	// data atoms).  The skeleton generation intercepts S/T and emits
	// DFA state variables + constraints instead.
	ltl_aba_solution<node> sol;
	// The guards of reads past the end of a finite trace read the hidden
	// stream that is 1 at every step of the trace (guard_reads_outside_trace).
	// Its definition is conjoined here, past any negation of the formula
	// a decision made, and the LTLf reading relativises it to the trace.
	// A formula read under finite semantics and decided over infinite
	// traces loses its guards when it is inferred again; a path that does
	// not infer it gets the definition too (every step exists there).
	if (reads_ltl_guard_stream<node>(fm)) {
		use_hooks_guard<node> hooks_off(false);
		fm = tau::build_wff_and(fm, tau::build_wff_always(
			trace_alive_at<node>(build_io_time_offset<node>("t"))));
	}
	if (ltl_finite_decision) fm = guards_over_one<node>(fm);
	TAU_TRY(fm, hold_fixed_steps_beside_relative<node>(fm));
	TAU_TRY(fm, merge_complementary_atoms<node>(fm));
	// The steps above may have removed or changed the quantifier over time
	// that prepare left (remaining): prepare again.
	if (binders.remaining && fm != binders.fm) {
		TAU_TRY(binders, temporal_binders<node>::prepare(fm, false));
		fm = binders.fm;
	}
	// The skeleton can still ask the algebra about a closed formula.
	if (binders.remaining && has_io_var<node>(binders.remaining))
		return binders.refuse(r);
	sol.atoms = extract_data_atoms<node>(fm);

	// Split into maximal top-level conjuncts and pick out the ones whose
	// atoms are all positional (max-position hoisting); the positional
	// atoms of the others get a latch instead (see the function doc).
	trefs latch_atoms;
	std::vector<tref> hoist_conjuncts = collect_hoist_conjuncts<node>(fm,
		sol.atoms, latch_atoms);

	// Keep occurrence times in the skeleton. Intern each data proposition
	// at the step when all its operands exist, sharing it with any ordinary
	// comparison that reads the same data there.
	if (observation_delay<node>(fm) > 0) {
		auto occurrences = std::move(sol.atoms);
		sol.atoms.clear();
		for (const auto& [a, name] : occurrences) {
			const int_t d = observation_delay<node>(a);
			record_proposition<node>(d ? delay_part<node>(a, d) : a,
				sol.atoms);
		}
	}
	if (partial_out) partial_out->atoms = sol.atoms;

	if (sol.atoms.empty()) {
		// Purely propositional: no io_var atoms.
		LOG_DEBUG << "No data atom: ltlsynt decides the propositional "
			"skeleton alone";
		// past testers and the step guards of time constraints are
		// driven as on the data path
		std::vector<past_temporal_tester> testers;
		TAU_TRY(sol.skeleton, skeleton_str_with_testers<node>(fm,
			sol.atoms, testers));
		TAU_TRY_VOID(read_over_finite_traces<node>(sol.skeleton, sol));
		append_skeleton_testers<node>(sol, fm, testers);
		TAU_TRY(auto solved, synthesize_ltl_aba<node>(std::move(sol),
			partial_out));
		return r.with_value(std::move(solved));
	}

	LOG_DEBUG << "Data atoms abstracted as propositions: "
		<< LOG_VAL(sol.atoms);

	// Classify atoms as input (only i* vars) or output (has o* var).
	auto classify = [&](tref f, const std::string& name) {
		(is_pure_input_atom<node>(f) ? sol.input_props : sol.output_props)
			.push_back(name);
	};
	for (const auto& [f, name] : sol.atoms) classify(f, name);

	// Hoist each all-positional conjunct: rewrite it to a formula that looks back,
	// guarded by the step counter reaching its own k_max, before the
	// skeleton walk -- see apply_step_counter_encoding's doc comment. A
	// no-op (returns "") when the formula has no positional atoms.
	std::vector<std::pair<tref, std::string>> latched;
	TAU_TRY(std::string step_counter_extra, apply_step_counter_encoding<node>(
		hoist_conjuncts, latch_atoms, latched, sol.atoms,
		sol.input_props, sol.output_props,
		sol.counter_highest_initial_pos, sol.counter_relativized_props,
		sol.counter_gated_props, sol.counter_bits));

	// Erase each hoisted conjunct's own occurrence site to a literal T.
	// before the main skeleton walk, rather than relying on an individual
	// atom missing from `sol.atoms` (apply_step_counter_encoding already
	// dropped them): erasing only the leaf atoms is correct under a
	// top-level conjunction (1 && x == x) but wrong under any negative-
	// polarity shape reaching the conjunct -- e.g. a bare negation
	// `!(o[0]=1)` would erase its atom to "1" and leave "!1" ("0") behind,
	// turning a vacuous conjunct into a hard-coded falsehood. Replacing the
	// WHOLE conjunct (whatever its own Boolean shape) is correct regardless
	// of polarity.
	tref fm_for_skeleton = fm;
	if (!hoist_conjuncts.empty()) {
		subtree_map<node, tref> erase_map;
		for (tref c : hoist_conjuncts) erase_map[c] = tau::_T();
		fm_for_skeleton = rewriter::replace<node>(fm, erase_map);
	}

	// Build skeleton with DFA temporal testers for past operators (S, T).
	// The ppLTLTT approach (Azzopardi et al., ATVA'23) replaces each S/T
	// subformula with a fresh propositional state variable and encodes
	// the DFA transition + initial condition as pure future-LTL constraints
	// (G, X, propositional) that ltlsynt handles natively.
	// A group of data operands without a proposition of its own
	// (proposition_for) joins the propositions as the walk adds it.
	std::vector<std::pair<tref, std::string>> added;
	std::optional<result<std::pair<std::string,
		std::vector<past_temporal_tester>>>> walked;
	{
		const scoped_value props{ skeleton_added_props<node>, &added };
		const scoped_value held{ skeleton_latched_atoms<node>, &latched };
		walked.emplace(ltl_skeleton_with_testers<node>(fm_for_skeleton,
			sol.atoms));
	}
	TAU_TRY(auto skel_and_testers, std::move(*walked));
	auto& [skel, testers] = skel_and_testers;
	for (auto& [f, name] : added) {
		classify(f, name);
		sol.atoms.emplace_back(f, std::move(name));
	}
	if (partial_out) partial_out->atoms = sol.atoms;
	TAU_TRY_VOID(read_over_finite_traces<node>(skel, sol));
	// A comparison of constants, or another proposition that reads
	// constants and no stream, has one truth value for the whole play: the
	// constants are chosen once, before step 0. The data game reads it as
	// written, a condition on the constants, which every step shares.
	std::string rigid;
	for (const auto& [f, name] : sol.atoms)
		if (is_constant_proposition<node>(f))
			rigid += " & (G(" + name + ") | G(!" + name + "))";
	sol.skeleton = std::move(skel) + step_counter_extra + rigid;
	append_skeleton_testers<node>(sol, fm_for_skeleton, testers);
	sol.game_skeleton = sol.skeleton;

	LOG_DEBUG << "LTL skeleton: " << sol.skeleton;
	LOG_DEBUG << "Skeleton inputs: " << LOG_VAL(sol.input_props)
		<< ", outputs: " << LOG_VAL(sol.output_props);
	if (deferred && partial_out) {
		*deferred = true;
		*partial_out = std::move(sol);
		return r.with_value(std::nullopt);
	}
	TAU_TRY(auto solved, synthesize_ltl_aba<node>(std::move(sol),
		partial_out));
	return r.with_value(std::move(solved));
}

// The abstraction of a formula, whose ltlsynt call waits until a caller
// needs its verdict: the data game reads the skeleton, atoms and props
// alone.
template <NodeType node>
struct ltl_abstraction {
	// built up to the ltlsynt call, or, without a strategy, after it
	ltl_aba_solution<node> built;
	// the verdict of that call, once made: the strategy, or nullopt
	std::optional<std::optional<ltl_aba_solution<node>>> solved;
	// the report of a call made at once for an output asked of it
	// (ltlsynt_outputs_asked) that gave no verdict: the error of the
	// verdict where a caller needs it (synthesize_abstraction), so the data
	// game, which decides without it, is still played, and the call is not
	// made again
	std::optional<report> failed;
	// what the data game and abstraction_is_exact read
	const ltl_aba_solution<node>& shape() const {
		return solved && *solved ? **solved : built;
	}
};

template <NodeType node>
result<void> synthesize_abstraction(ltl_abstraction<node>& a);

// The abstraction of @p fm, its ltlsynt call made at once only when an
// output of that call is asked for (ltlsynt_outputs_asked). A call made
// at once that gives no verdict fails the callers that need its verdict
// (ltl_abstraction::failed), not this one: the data game still decides.
template <NodeType node>
result<ltl_abstraction<node>> abstract_ltl_aba(tref fm) {
	result<ltl_abstraction<node>> r;
	ltl_abstraction<node> a;
	bool deferred = false;
	TAU_TRY(auto solved, solve_ltl_aba<node>(fm, &a.built, &deferred));
	if (!deferred) a.solved = std::move(solved);
	else if (ltlsynt_outputs_asked()) {
		auto made = synthesize_abstraction<node>(a);
		// the notes of a call that gave a verdict (a strategy kept above
		// ltl-strategy-max-states) are the decision's
		if (made.has_value()) (void) r.merge_ok(std::move(made));
		else a.failed = std::move(made).report();
	}
	return r.with_value(std::move(a));
}

// Makes the ltlsynt call of @p a, when it is not made yet; the error of a
// call made at once that failed (ltl_abstraction::failed) once more.
template <NodeType node>
result<void> synthesize_abstraction(ltl_abstraction<node>& a) {
	result<void> r;
	if (a.solved) return r.with_value();
	if (a.failed) {
		r.append(report(*a.failed));
		return r;
	}
	TAU_TRY(auto solved, synthesize_ltl_aba<node>(a.built, nullptr));
	a.solved = std::move(solved);
	return r.with_value();
}

// The stream an atom tests on its own, or nullptr: the atom reads one
// stream at step t and nothing else, by an equation or inequation of the
// stream, or of its complement, with a constant. The shape alone does not
// say that the atom holds for some value of its stream and fails for
// another (atom_takes_both_values).
template <NodeType node>
static tref independent_atom_stream(tref atom) {
	using tau = tree<node>;
	auto strip = [](tref b) {
		while (tau::get(b).child_is(tau::bf_parenthesis))
			b = tau::get(b)[0].first();
		return b;
	};
	auto is_constant = [&](tref b) {
		const auto& t = tau::get(strip(b));
		return t.has_child() && (t[0].is_ba_constant()
			|| t[0].is(tau::bf_t) || t[0].is(tau::bf_f));
	};
	auto stream = [&](tref b) -> tref {
		tref x = strip(b);
		if (tau::get(x).child_is(tau::bf_neg))
			x = strip(tau::get(x)[0].first());
		const auto& t = tau::get(x);
		if (!t.child_is(tau::variable)) return nullptr;
		tref v = t.first();
		return is_child<node, tau::io_var>(v) ? v : nullptr;
	};
	tref eq = tau::get(atom).is(tau::wff) ? tau::get(atom).first() : atom;
	const auto& e = tau::get(eq);
	if (!e.is(tau::bf_eq) && !e.is(tau::bf_neq)) return nullptr;
	tref v = is_constant(e.second()) ? stream(e.first())
		: is_constant(e.first()) ? stream(e.second()) : nullptr;
	if (!v || is_io_initial<node>(v) || get_io_var_shift<node>(v) != 0)
		return nullptr;
	return v;
}

// Whether some value of its stream makes `atom` true and another makes it
// false. The stream ranges over the values it can
// take, which need not be the whole algebra: a qlt stream is one point of
// the order, so o1[t] != {[0,1]}:qlt, o1[t] != 1 and, for the complemented
// stream, o1[t]' != {1}:qlt hold for every value of o1, and their prop has
// no false move. A check that fails or stays undecided proves nothing, and
// neither does an algebra whose feasibility is assumed instead of checked
// (pack_type_output_always_satisfiable); the report of a check goes to `r`,
// its errors as warnings.
template <NodeType node, typename R>
static bool atom_takes_both_values(tref atom, R& r) {
	using tau = tree<node>;
	if (pack_type_output_always_satisfiable<node>(find_ba_type<node>(atom)))
		return false;
	auto proven = [&r](tref f) {
		auto checked = aba_existential_feasibility<node>(f);
		const bool yes = checked.has_value() && checked.value().has_value()
			&& *checked.value();
		append_as_warnings(r, std::move(checked).report());
		return yes;
	};
	return proven(atom) && proven(tau::build_wff_neg(atom));
}

// Every valuation of independent propositions must be possible on the
// data at every step. Check both truth values, even for an output.
template <NodeType node, typename R>
static bool abstraction_is_exact(const ltl_aba_solution<node>& s, R& r) {
	if (s.atoms.empty() || !s.step_guard_ks.empty() || !s.counter_bits.empty()
		|| !s.counter_gated_props.empty() || s.data_game
		|| s.counter_highest_initial_pos >= 0) return false;
	std::set<std::string> streams;
	for (const auto& [atom, _] : s.atoms) {
		tref v = independent_atom_stream<node>(atom);
		if (!v || !streams.insert(get_var_name<node>(v)).second)
			return false;
	}
	// the solver is asked only once the shapes have passed
	for (const auto& [atom, _] : s.atoms)
		if (!atom_takes_both_values<node>(atom, r)) return false;
	return true;
}

// ── is_ltl_aba_realizable ─────────────────────────────────────────────────────

// The formula is_ltl_aba_realizable decides in place of a formula, and the
// carrier of the hidden 0/1 streams of that decision while this lives: the
// formula as written, read at step 0 (no implicit always: a formula whose
// only temporal operators are past ones holds at its start, not at every
// step), with the past operators over future operands that an identity
// removes rewritten away. Its uninterpreted constants stay in it, free
// symbols. ltl_explain solves the same formula for its trace.
template <NodeType node>
struct ltl_decided_formula {
	tref fm;
	bool_carrier_scope<node> carrier;
	ltl_decided_formula(tref formula, int_t start_time)
		: fm(formula), carrier(fm)
	{
		if (ltl_past_over_future_rewrite) {
			tref exact = rewrite_past_over_future<node>(fm,
				start_time == 0 || ltl_past_from_start_time);
			if (exact != fm) {
				LOG_DEBUG << "Past operators over future operands "
					"rewritten away: " << LOG_FM(exact);
				fm = exact;
			}
		}
	}
};

/** @internal @copydoc formula_for_pipeline @endinternal */
template <NodeType node>
tref formula_for_pipeline(tref fm) {
	using tau = tree<node>;
	auto quantified = [](tref n) {
		return tau::get(n).find_top(is_logical_or_functional_quant<node>) != nullptr; };
	if (!quantified(fm) || tau::get(fm).find_top([](tref n) {
		return is<node, tau::ba_constant>(n)
			&& is_tau_type<node>(tau::get(n).get_ba_type()); })) return fm;
	const auto normal = normalizer_keeping_parts<node>(fm);
	return normal.has_value() && !quantified(normal.value()) ? normal.value() : fm;
}

/** @internal @copydoc decide_realizability @endinternal */
template <NodeType node>
result<bool> decide_realizability(tref fm, int_t start_time, bool output) {
	result<bool> r;
	TAU_TRY(const fixpoint_verdict fv,
		fixpoint_route_realizable<node>(fm, start_time, output));
	if (fv != fixpoint_verdict::not_taken)
		return r.with_value(fv == fixpoint_verdict::realizable);
	TAU_TRY(const bool v,
		is_ltl_aba_realizable<node>(fm, start_time, output));
	return r.with_value(v);
}

// The conjunction of @p parts, which share no output, decided part by part:
// each strategy reads the same inputs and writes its own outputs, so the
// conjunction is realizable exactly when every part is. Undecided when a part
// is and no other part is unrealizable.
template <NodeType node>
result<bool> decide_ltl_aba_parts(const trefs& parts,
	int_t start_time, bool output)
{
	result<bool> r;
	const ltl_part_scope part_scope;
	LOG_DEBUG << "Conjunction split into " << parts.size()
		<< " parts sharing no output, decided one by one: "
		<< LOG_VAL(parts);
	auto sc = r.open("compositional");
	r.report().count("ltl_compositional_parts", parts.size());
	std::vector<report> undecided;
	bool unrealizable = false;
	for (tref part : parts) {
		// a part may have a direct fixpoint reduction where the whole has none
		auto v = decide_realizability<node>(part, start_time, output);
		if (!v.has_value()) {
			undecided.push_back(std::move(v).report());
			continue;
		}
		unrealizable = !v.value();
		r.merge(std::move(v));
		if (unrealizable) break;
	}
	// one unrealizable part decides the conjunction
	for (report& u : undecided) {
		if (unrealizable) u.demote_errors_to_warnings();
		r.append(std::move(u));
	}
	sc.close();
	if (unrealizable) return r.with_value(false);
	if (undecided.empty()) return r.with_value(true);
	return r;
}

enum class data_game_pass { codes, formulas, rebuilt };

template <NodeType node>
static result<data_game_verdict> play_data_game(const ltl_aba_solution<node>& s,
	data_game_pass pass, std::shared_ptr<data_game_strategy<node>>* moves,
	htref* condition = nullptr)
{
	using enum data_game_pass;
	return solve_data_game<node>(s.game_skeleton, s.atoms, s.input_props,
		s.output_props, pass == formulas, moves, nullptr, pass == rebuilt,
		false, nullptr, condition);
}

// The same games decide a formula and give a run its moves. A run can
// also play the game on a single machine when the formula gave no moves.
template <NodeType node, typename T>
struct data_game_attempts {
	static constexpr bool verdict = std::same_as<T, bool>;
	result<T>& r;
	tref fm;
	ltl_abstraction<node>& abstraction;
	bool output;
	std::shared_ptr<data_game_strategy<node>>* moves = nullptr;
	bool* unrealizable = nullptr;
	const ltl_aba_solution<node>& source = abstraction.shape();
	bool exact = false, by_data = false, lost = false, unbuilt = false;
	std::vector<report> failures{};

	void reject(std::string_view why, report tried) {
		append_rejected_candidate(r, why, TAU_TO_STR(fm), std::move(tried));
	}

	bool play(data_game_pass pass) {
		if (unbuilt) return false;
		auto game = play_data_game<node>(source, pass, moves);
		if (!game.has_value()) {
			const auto& rep = game.report();
			unbuilt = data_game_gave_no_arena(rep) || ltlsynt_gave_no_game(rep)
				|| missing_configuration(rep).has_value();
			failures.push_back(std::move(game).report());
			return false;
		}
		const auto v = game.value();
		r.merge(std::move(game));
		if (v == data_game_verdict::undecided) return false;
		lost = v == data_game_verdict::unrealizable;
		if (lost && unrealizable) *unrealizable = true;
		if constexpr (!verdict) {
			if (!lost && !(moves && *moves)) return false;
			LOG_DEBUG << (lost ? "The data game shows no strategy exists"
				: "The data game gives the strategy to execute");
			return true;
		}
		if (lost) report_env_counter_strategy(r.report(), false,
			"the verdict rests on the data game, which builds a strategy "
			"for the system only, none for the environment");
		count_ltl_route(pass == data_game_pass::formulas
			? "data game on formulas" : "data game on codes");
		if (output) LOG_INFO << "[ltl_aba] " << (lost
			? "UNREALIZABLE" : "REALIZABLE") << " (data game)";
		return true;
	}

	bool play_formula() {
		if (!verdict && !moves) return false;
		auto sc = r.open("data_game");
		// A run has chosen its constants. A verdict over constants needs
		// the regions that can give a condition on them.
		by_data = (!(verdict && reads_constant<node>(fm))
				&& play(data_game_pass::codes))
			|| play(data_game_pass::formulas)
			|| play(data_game_pass::rebuilt);
		for (auto& tried : failures) {
			if (by_data) hide_superseded_unknowns(tried);
			if (verdict && !by_data && !exact) {
				r.append(std::move(tried));
				continue;
			}
			// the synthesis over the abstraction names a tool that is
			// missing for both, where nothing answers without it
			hide_replaced_route_configuration(tried);
			reject("the data game could not be built", std::move(tried));
		}
		return by_data;
	}

	bool select() {
		// Without a data atom the abstraction is the formula, solved with it.
		if (source.game_skeleton.empty()) return exact = true;
		// A revision needs the plan of the game even for independent atoms.
		exact = (verdict || !moves || !ltl_revision_planned)
			&& abstraction_is_exact<node>(source, r);
		if (!exact) {
			if (play_formula()) return true;
			if constexpr (verdict) return false;
		}
		auto made = synthesize_abstraction<node>(abstraction);
		if (exact && !made.has_value() && play_formula()) {
			report tried = std::move(made).report();
			hide_superseded_unknowns(tried);
			hide_replaced_route_configuration(tried);
			ltlsynt_strategy_refusals_hidden(tried);
			reject(verdict ? "the abstraction gave no verdict"
				: "ltlsynt gave no strategy to play over the exact abstraction",
				std::move(tried));
			return true;
		}
		if (!r.merge_ok(std::move(made))) return false;
		if constexpr (verdict)
			LOG_DEBUG << "Abstraction solved, winning strategy found: "
				<< LOG_VAL(abstraction.solved->has_value());
		if (exact) count_ltl_route("exact abstraction");
		return true;
	}
};

// is_ltl_aba_realizable, with the past testers as they stand; with @p split
// false, of @p fm as one game; with @p fixpoints false, a safety formula by
// the game, not by the Tau fixpoints.
template <NodeType node>
result<bool> decide_ltl_aba_realizable(tref fm, int_t start_time,
	bool output, bool split = true, bool fixpoints = true)
{
	result<bool> r;
	LOG_TRACE << "is_ltl_aba_realizable/fm: " << LOG_FM(fm);
	ltl_semantics_scope semantics;

	// ltl-compositional: the parts sharing no output are realizable each
	// for itself exactly when the conjunction is (decide_ltl_aba_parts).
	// Over finite traces the parts share the end of the trace, which the
	// system chooses once, so the conjunction is decided whole.
	// The parts and the whole formula are two ways to the same verdict, so
	// when the first leaves it undecided the other is tried. The parts go
	// first with the option, and without it once the formula reads many
	// stream positions: one game over all of them grows exponentially with
	// the parts. The option and the number of positions thus change the
	// order and the time, not the verdict.
	// `run` takes the same route (make_interpreter): it plays the parts,
	// when each has a data-game strategy, first where they go first here,
	// and second where the whole formula gives it no strategy. The check
	// of a verdict runs that program.
	const bool parts_allowed = split && !ltl_compositional_part;
	const bool game_ops = !ltl_finite_decision && (parts_allowed || fixpoints)
		&& realizability_has_game_operators<node>(fm);
	if (parts_allowed && game_ops)
		if (trefs parts = ltl_output_groups<node>(fm); !parts.empty())
	{
		const bool parts_first = ltl_parts_first<node>(fm);
		auto decide = [&](bool by_parts) -> result<bool> {
			if (!by_parts)
				return decide_ltl_aba_realizable<node>(fm, start_time,
					output, false);
			return decide_ltl_aba_parts<node>(parts, start_time, output);
		};
		auto first = decide(parts_first);
		if (first.has_value()) {
			if (parts_first) count_ltl_route("parts");
			return first;
		}
		LOG_DEBUG << (parts_first ? "Undecided part by part: deciding the "
			"conjunction as one game" : "Undecided as one game: deciding "
			"the conjunction part by part");
		auto second = decide(!parts_first);
		// A tool or setting the first route lacked is said by the second
		// when it lacks it too, and is not the word of an answer that did
		// not need it.
		report tried = std::move(first).report();
		if (second.has_value() || missing_configuration(second.report()))
			hide_replaced_route_configuration(tried);
		append_rejected_candidate(r, parts_first ? "the conjunction part by "
			"part" : "the conjunction as one game", TAU_TO_STR(fm),
			std::move(tried));
		TAU_TRY(bool verdict, std::move(second));
		if (!parts_first) count_ltl_route("parts");
		return r.with_value(verdict);
	}

	// The fixpoints send Boolean combinations of models back here, so
	// only a plain safety formula can go to them. Over finite traces
	// the system can choose to end the trace and needs the game too.
	const bool safety_route = fixpoints && !ltl_finite_decision && !game_ops;
	auto game_only = [&] {
		return decide_ltl_aba_realizable<node>(fm, start_time, output, false, false);
	};
	auto no_bool_combs = [&] {
		auto nbc = has_no_boolean_combs_of_models<node>(fm);
		if (nbc.has_value()) return *r.merge_take(std::move(nbc));
		append_rejected_candidate(r, "the formula could not be checked for "
			"Boolean combinations of models", TAU_TO_STR(fm),
			std::move(nbc).report());
		return false;
	};
	// A limit that stopped the game stops the fixpoints too.
	if (safety_route && ltl_safety_by_game()) {
		auto game = game_only();
		if (game.has_value() || !time_budget_exhausted().empty()) return game;
		append_rejected_candidate(r, "ltl-safety-route game: the game "
			"gave no verdict; the Tau fixpoints decide the safety formula",
			TAU_TO_STR(fm), std::move(game).report());
	}
	if (safety_route && no_bool_combs()) {
		LOG_DEBUG << "Safety formula (no full-LTL operator, no Boolean "
			"combination of models): decided by the Tau fixpoints";
		const size_t held = env_counter_strategies_held();
		auto safety = is_tau_formula_sat<node>(fm, start_time, output);
		if (safety.has_value()) {
			count_ltl_route("fixpoints");
			const bool verdict = safety.value();
			// the fixpoints compute where the system can stay, not a
			// strategy of the environment; a game they asked on the way
			// reported its own, in their report or in the hold of this
			// decision (ltl_witness_attempt)
			const bool shown = reports_env_counter_strategy(
				safety.report()) || env_counter_strategies_held() != held;
			r.merge(std::move(safety));
			if (!verdict && !shown) report_env_counter_strategy(
				r.report(), false, "the verdict rests on the Tau "
				"fixpoints of the safety formula, which compute where "
				"the system can stay, not a strategy of the environment");
			return r.with_value(verdict);
		}
		// No verdict here is no "not realizable": the Tau fixpoints are a
		// shortcut, and the game below decides the formula as it decides
		// every formula the shortcut does not take. A time limit the user
		// set that stopped them is the answer, as it stops the game too.
		if (!time_budget_exhausted().empty()) {
			r.merge(std::move(safety));
			return pass_on_no_verdict(r);
		}
		LOG_DEBUG << "The Tau fixpoints gave no verdict: deciding the "
			"safety formula by the game";
		auto game = game_only();
		// the game answers what the fixpoints left open: their UNKNOWN is
		// no answer beside its verdict
		report tried = std::move(safety).report();
		if (game.has_value()) hide_superseded_unknowns(tried);
		append_rejected_candidate(r, "the Tau fixpoints gave no verdict; "
			"the game decides the safety formula", TAU_TO_STR(fm),
			std::move(tried));
		TAU_TRY(bool verdict, std::move(game));
		return r.with_value(verdict);
	}

	ltl_verdict_scope verdict_scope;
	auto abstraction_opt = [&] {
		auto sc = r.open("ltl_abstraction");
		return r.merge_take(abstract_ltl_aba<node>(fm));
	}();
	// a refused shape is an error that names its cause
	if (!abstraction_opt) return pass_on_no_verdict(r);
	auto& abstraction = *abstraction_opt;
	data_game_attempts<node, bool> attempts{ r, fm, abstraction, output };
	if (!attempts.select()) {
		if (r.has_error()) return r;
		return r.with_error(code::solver_error,
			"UNKNOWN: the data game could not decide realizability");
	}
	if (attempts.by_data) return r.with_value(!attempts.lost);
	// Every proposition, if there is one, is independent and known to take
	// both truth values, so their game is the game of the formula.
	const bool won = abstraction.solved->has_value();
	if (output) LOG_INFO << "[ltl_aba] " << (won ? "REALIZABLE" : "UNREALIZABLE")
		<< " (independent propositions)";
	return r.with_value(won);
}

// Only finite traces also make a delayed comparison read ahead. The
// identities before synthesis concern future operators alone.
template <NodeType node>
static bool past_reads_future(tref fm, bool finite) {
	using tau = tree<node>;
	return tau::get(fm).find_top([finite](tref n) {
		const auto& t = tau::get(n);
		return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
			&& (finite ? past_operands_read_ahead<node>(t[0])
				: past_operands_read_future<node>(t[0])); });
}

template <NodeType node>
bool past_testers_predict_inputs(tref fm, bool finite = ltl_finite_reading()) {
	return past_reads_future<node>(fm, finite) && tree<node>::get(fm).find_top(
		[](tref n) { return io_var_direction<node>(n) == 1; });
}

// The system's testers must predict inputs. Only a win counts, and only
// the game with hidden testers can show a counter-strategy. A run needs
// the moves of the win too, either as a safety formula or a data strategy.
template <NodeType node, typename T, typename Ask>
static result<T> play_with_past_testers(tref fm, result<T>& r, Ask ask,
	bool output, std::shared_ptr<data_game_strategy<node>>* moves = nullptr)
{
	if (ltl_past_testers_by_environment || !past_testers_predict_inputs<node>(fm))
		return ask(false, output);
	auto owned = [&] {
		ltl_witness_suppressed_scope quiet(true);
		return ask(true, false);
	}();
	if constexpr (std::same_as<T, bool>) {
		if (owned.has_value() && owned.value()) {
			if (output) LOG_INFO << "[ltl_aba] REALIZABLE (past over future, "
				"testers of the system)";
			return owned;
		}
	} else {
		if (owned.has_value() && (owned.value().first || (moves && *moves)))
			return owned;
		if (moves) moves->reset();
	}
	const scoped_value hidden{ ltl_past_testers_by_environment, true };
	auto exact = r.merge_take(ask(false, false));
	append_rejected_candidate(r, "the testers as the system's, which must "
		"predict the inputs", TAU_TO_STR(fm), std::move(owned).report());
	if (!exact) return std::move(r);
	if constexpr (std::same_as<T, bool>) {
		if (output) LOG_INFO << "[ltl_aba] " << (*exact ? "REALIZABLE"
			: "UNREALIZABLE") << " (past over future, testers hidden from the "
			"system)";
	} else LOG_DEBUG << "Past over future: the strategy of the testers hidden "
		"from the system";
	return r.with_value(std::move(*exact));
}

// Only a Tau constant can name o1[-1]. After constant_at_step_zero all
// such reads are fixed. The game can choose a constant before play, but
// its counter and held copies cannot name a negative step ([t = -1]).
template <NodeType node>
tref output_reads_before_start_as_constants(tref fm, trefs* introduced) {
	tref out = name_past_reads<node>(fm, past_values::constants, introduced);
	if (out != fm) LOG_DEBUG << "Outputs read before step 0 as uninterpreted constants: "
		<< LOG_FM(out);
	return out;
}

// For each choice of the written constants, some past must win. Bind
// only its names. Any quantifier left after elimination is still exact.
template <NodeType node>
static result<tref> some_values_before_start(tref w, const trefs& before) {
	using tau = tree<node>;
	result<tref> r;
	if (!w || tau::get(w).equals_T() || tau::get(w).equals_F())
		return r.with_value(w);
	data_quantifier<node> dq;
	const fresh_name_scope<node> names({ w });
	tref q = w;
	for (tref c : before) {
		if (!tau::get(q).find_top([&](tref n) {
			return tau::subtree_equals(n, c); })) continue;
		tref v = tau::build_variable(find_ba_type<node>(c));
		subtree_map<node, tref> m{ { c, v } };
		q = dq.quantify(v, rewriter::replace<node>(q, m), true);
	}
	if (tau::get(q).find_top(is_quantifier<node>))
		if (tref eliminated = dq.eliminate(q)) q = eliminated;
	const bool failed = dq.rep.has_error();
	r.append(std::move(dq.rep));
	if (failed) return r;
	LOG_DEBUG << "The values of the constants the game is won for, with "
		"some values before step 0: " << LOG_FM(q);
	return r.with_value(q);
}

// is_ltl_aba_realizable, before the strategy of its verdict is exported.
// A past tester whose operands read the future has a value at a step that
// depends on inputs not given yet. The system owns it first: it must then
// predict those inputs, so its win is a win, and with no input it is exact.
// Otherwise the environment owns it under `definition -> formula`, and the
// system does not see it (ltlsynt's unobservable inputs): the definition
// gives it the operator's value on each run, so the system wins exactly
// when it meets the formula, and no prediction leaks to it. The operators
// an identity removes first (rewrite_past_over_future) never reach the
// testers.
// Where the formula reads the operator in one polarity only, the system's
// state bounds it only from the side that polarity needs
// (append_tester_constraints), and predicts nothing the formula does not
// need; the environment's definition stays exact.
template <NodeType node>
static result<bool> decide_ltl_aba_realizable_by_cases(tref fm,
	int_t start_time, bool output, temporal_binders<node>* prepared = nullptr)
{
	result<bool> r;
	TAU_TRY(const auto b, temporal_binders<node>::prepare(fm, start_time == 0));
	if (prepared) *prepared = b;
	fm = output_reads_before_start_as_constants<node>(
		inputs_before_start_as_outputs<node>(b.fm));
	// Each constant is one free symbol in the game's regions. Its value
	// is chosen once before the play.
	ltl_decided_formula<node> decided(fm, start_time);
	return play_with_past_testers<node>(decided.fm, r, [&](bool, bool show) {
		return decide_ltl_aba_realizable<node>(decided.fm, start_time, show);
	}, output);
}

// The different comparisons of the formula @p n that read the value of a quantifier
// across a temporal operator (with_undecided_parts_as), added to @p found. @p across
// are the variables whose quantifier stands above a temporal operator above @p n,
// @p here the others bound around it.
template <NodeType node>
static void gather_undecided_parts(tref n, trefs across, trefs here,
	subtree_map<node, bool>& found)
{
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	poll_limits();
	const auto& t = tau::get(n);
	if (std::ranges::none_of(across, [n](tref v) {
			return occurs_free<node>(v, n); })
		&& !t.find_top(is_temporal_quantifier<node>)) return;
	if (is_atomic_fm<node>(n)) {
		found.emplace(n, true);
		return;
	}
	if (is_child_quantifier<node>(n)) {
		const tref var = t[0].first();
		for (trefs* vars : { &across, &here })
			std::erase_if(*vars, [var](tref v) {
				return tau::subtree_equals(v, var); });
		here.push_back(var);
	} else if (is_child_temporal_quantifier<node>(n)) {
		across.insert(across.end(), here.begin(), here.end());
		here.clear();
	}
	for (tref c : t[0].get_children()) if (tau::get(c).is(tau::wff))
		gather_undecided_parts<node>(c, across, here, found);
}
template <NodeType node>
static size_t undecided_parts(const temporal_binders<node>& b) {
	if (!b.remaining) return 0;
	subtree_map<node, bool> found;
	gather_undecided_parts<node>(b.fm, {}, {}, found);
	return found.size();
}

template <NodeType node>
static bool reads_updates_or_itself(tref fm) {
	return any_read<node>(fm, [](tref v) {
		return get_var_name<node>(v) == "u" || get_var_name<node>(v) == "this";
	}) != nullptr;
}

// @p fm with each part that no decision procedure decides replaced by @p value, in the
// normal form a run makes its program from: with true a formula that @p fm implies,
// with false one that implies @p fm. nullptr when there is no such part, when one stands where it
// cannot be replaced, and when there are no fewer than in the question this one is
// asked for (undecided_parts_below): a quantifier alone is no part, as in
// `ex x ((o1[t] = x) <-> F (o3[t] = 0))`, where nothing would be replaced and the
// same formula be asked again without an end.
//
// A part is a comparison that reads the value of a quantifier across a temporal
// operator, as `o1[t] = x` in `all x F (o1[t] = x)`: one value for the whole trace,
// of a type with too many to write out, which no proposition stands for. That is
// read off the form of @p fm, never off a limit that was met. What does not read the
// value leaves the quantifier before (eliminate_quantifiers_over_time), and a
// quantifier whose parts are replaced reads its value at one step, where it is
// eliminated as any other.
//
// Try two bounds on undecided parts. A loss with the part true or a win
// with it false settles the question. Without inputs the solver can share
// a value between a part and its negation.
//
// With @p moves, also test a quantified value as a move at step 0. With
// @p value true the moves are the environment's, for quantifiers that are
// universal once negations are pushed in, and the system's only for an
// outer existential outside temporal operators when there are no inputs;
// with @p value false they are the system's, for existential ones. A
// quantifier without a type gets none. For a
// universal and @p moves above 1, try several inputs, one more than the
// number of comparisons with x. A value that nothing reads, as where each
// comparison with x reads another undecided value too, brings no such copies.
// For an outer existential outside temporal operators the first-move test is
// exact without inputs.
//
// Keep @p fm intact for programs that read the update stream or their own text.
//
// With @p asked skip a question already tried in this direction.
template <NodeType node>
static tref with_undecided_parts_as(tref fm, size_t parts, bool value,
	size_t moves, subtree_set<node>* asked = nullptr)
{
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	auto over_time = [](tref n) { return is_quantifier_over_time<node>(n); };
	if (!parts || parts >= undecided_parts_below
		|| tau::get(fm).find_top(is<node, tau::ref>)) return nullptr;
	if (!value && reads_updates_or_itself<node>(fm)) return nullptr;
	const bool finite = ltl_finite_routing();
	const bool one_trace = value && !atom_has_any_input<node>(fm);
	const bool_carrier_scope<node> carrier(fm);
	const size_t carrier_type =
		get_ba_type_id<node>(bool_carrier_type<node>());
	// The value of the quantifier @p q, or of its negation, as an output: at
	// the step it is asked at, or at step 0 outside every temporal operator.
	// `ex x a` is `!(all x !a)`, so both have one output, and so have two texts
	// of one comparison: `a != b` is read as `!(a = b)`, `a > b` as `b < a`,
	// and `b = a` as `a = b`.
	auto sides_in_order = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.child_is(tau::bf_eq)) return n;
		const tref a = t[0].first(), b = t[0].second();
		return tau::subtree_less(b, a) ? tau::build_bf_eq(b, a) : n;
	};
	subtree_map<node, size_t> asked_later, asked_once;
	auto as_output = [&](tref q, bool neg, bool timed) {
		const auto& op = tau::get(q)[0];
		const bool ex = op.is(tau::wff_ex);
		const tref scope = pre_order<node>(order_atoms_to_literals<node>(
				unequal_to_not_equal<node>(op.second())))
			.apply_unique(sides_in_order, while_is_formula<node>);
		tref key = tau::build_wff_all(op.first(),
			zero_nnf<node>(scope, ex), false);
		{
			use_hooks_guard<node> hooks_on(true);
			key = tau::reget(key);
		}
		auto& known = timed ? asked_later : asked_once;
		const size_t i = known.emplace(key, known.size()).first->second;
		const std::string name = (timed ? "o__ltl_spart_" : "o__ltl_spart_0_")
			+ std::to_string(i);
		const tref v = timed ? build_out_var_at_t<node>(
				build_var_name<node>(name), carrier_type,
				relative_time_variable<node>(q))
			: build_out_var_at_n<node>(name, 0, carrier_type);
		const tref holds = tau::build_bf_eq_0(v);
		return neg != ex ? tau::build_wff_neg(holds) : holds;
	};
	// The value a player gives the quantifier @p q at step 0: the system when
	// @p ours, otherwise the environment its input number @p i.
	subtree_map<node, size_t> given_ours, given_theirs;
	auto first_move = [&](tref q, bool ours, size_t i) {
		const auto& op = tau::get(q)[0];
		auto& known = ours ? given_ours : given_theirs;
		const std::string name = (ours ? "o__ltl_svalue_" : "i__ltl_svalue_")
			+ std::to_string(known.emplace(q, known.size())
				.first->second) + "_" + std::to_string(i);
		const size_t type = tau::get(op.first()).get_ba_type();
		return tau::trim(stream_at_step<node>(name, type, !ours, 0));
	};
	bool possible = true, several = false;
	auto reads_any = [](tref n, const trefs& vars) {
		return std::ranges::any_of(vars, [n](tref v) {
			return occurs_free<node>(v, n); });
	};
	// @p n, or its negation with @p neg, with its parts replaced. @p across are
	// the variables whose quantifier stands above a temporal operator above
	// @p n, @p here the others bound around it.
	std::function<tref(tref, bool, const trefs&, const trefs&, bool)> put =
		[&](tref n, bool neg, const trefs& across, const trefs& here,
			bool timed) -> tref
	{
		poll_limits();
		const auto& t = tau::get(n);
		if (!reads_any(n, across) && !t.find_top(over_time)
			&& (here.empty()
				|| !t.find_top(is_temporal_quantifier<node>)))
			return !neg ? n : finite ? tau::build_wff_neg(n)
				: negated_nnf<node>(n);
		const auto& op = t[0];
		auto at = [&](size_t i, bool no) {
			return put(op.child(i), no, across, here, timed); };
		auto later = [&](size_t i, bool no) {
			trefs all = across;
			all.insert(all.end(), here.begin(), here.end());
			return put(op.child(i), no, all, {}, true);
		};
		switch (op.get_type()) {
		case tau::wff_parenthesis: return at(0, neg);
		case tau::wff_neg: return at(0, !neg);
		case tau::wff_and:
		case tau::wff_or: {
			trefs ch;
			for (size_t i = 0; i < op.children_size(); ++i)
				ch.push_back(at(i, neg));
			return op.is(tau::wff_or) != neg ? tau::build_wff_or(ch)
				: tau::build_wff_and(ch);
		}
		case tau::wff_imply: {
			const tref a = at(0, !neg), b = at(1, neg);
			return neg ? tau::build_wff_and(a, b)
				: tau::build_wff_or(a, b);
		}
		case tau::wff_rimply: {
			const tref a = at(0, neg), b = at(1, !neg);
			return neg ? tau::build_wff_and(a, b)
				: tau::build_wff_or(a, b);
		}
		case tau::wff_equiv:
		case tau::wff_xor: {
			// (a && b) || (!a && !b), or (a && !b) || (!a && b)
			const bool apart = neg != op.is(tau::wff_xor);
			return tau::build_wff_or(
				tau::build_wff_and(at(0, false), at(1, apart)),
				tau::build_wff_and(at(0, true), at(1, !apart)));
		}
		case tau::wff_conditional:
			return tau::build_wff_or(
				tau::build_wff_and(at(0, false), at(1, neg)),
				tau::build_wff_and(at(0, true), at(2, neg)));
		case tau::wff_always:
		case tau::wff_sometimes: {
			const tref a = later(0, neg);
			return op.is(tau::wff_always) != neg
				? tau::build_wff_always(a) : tau::build_wff_sometimes(a);
		}
		case tau::wff_until:
		case tau::wff_release:
		case tau::wff_weak_until: {
			// The duals hold on every trace. Over a finite one a
			// comparison and its negation are complements only as a
			// whole, which the leaves keep (above).
			const tref a = later(0, neg), b = later(1, neg);
			if (op.is(tau::wff_weak_until)) return neg
				? tau::build_wff_until(b, tau::build_wff_and(a, b))
				: tau::build_wff_weak_until(a, b);
			return op.is(tau::wff_until) != neg
				? tau::build_wff_until(a, b)
				: tau::build_wff_release(a, b);
		}
		case tau::wff_since:
		case tau::wff_trigger: {
			const tref a = later(0, neg), b = later(1, neg);
			return op.is(tau::wff_since) != neg
				? tau::build_wff_since(a, b)
				: tau::build_wff_trigger(a, b);
		}
		case tau::wff_all:
		case tau::wff_ex: {
			const tref var = op.first();
			trefs further = across, bound = here;
			std::erase_if(further, [var](tref v) {
				return tau::subtree_equals(v, var); });
			bound.push_back(var);
			const tref in = put(op.second(), neg, further, bound, timed);
			const tref q = op.is(tau::wff_all) != neg
				? tau::build_wff_all(var, in, false)
				: tau::build_wff_ex(var, in, false);
			if (!over_time(n)) return q;
			const bool outermost = across.empty() && here.empty();
			const tref known = one_trace && outermost
				? tau::build_wff_and(as_output(n, neg, timed), q) : q;
			const bool some = op.is(tau::wff_ex) != neg;
			if (!moves || !tau::get(var).get_ba_type() || (value
				? some && !(one_trace && outermost && !timed)
				: !some)) return known;
			size_t inputs = 1;
			if (!some && moves > 1)
				inputs += tau::get(op.second()).select_top([&](tref c) {
					return is_atomic_fm<node>(c)
						&& occurs_free<node>(var, c); }).size();
			trefs all{ known };
			for (size_t i = 0; i < inputs; ++i) {
				const tref given = first_move(n, some, i);
				const tref told = put(put_value<node>(op.second(), var,
					given), neg, further, here, timed);
				const bool read = occurs_free<node>(given, told);
				// A copy that does not read the given value says what
				// `known` says. It is kept only when it is T or F, or when
				// @p value is true, the question has no inputs and this
				// quantifier is outermost. No further copy is made then: it
				// would read no value either.
				if (read || (one_trace && outermost)
					|| tau::get(told).equals_T() || tau::get(told).equals_F())
						all.push_back(told);
				if (!read) break;
				several |= i > 0;
			}
			return value ? tau::build_wff_and(all) : tau::build_wff_or(all);
		}
		default: break;
		}
		if (is_atomic_fm<node>(n)) return value ? tau::_T() : tau::_F();
		possible = false;
		return n;
	};
	tref out = put(fm, false, {}, {}, false);
	LOG_DEBUG << "Undecided parts before normalization, value " << LOG_VAL(value)
		<< ", moves " << moves << ", input binders " << given_theirs.size()
		<< ", output binders " << given_ours.size() << ": " << LOG_FM(out);
	// with one input each this is the question before
	if (!possible || (moves > 1 && !several)) return nullptr;
	out = tau::reget(out);
	// If no comparison reads a move the same question can come back.
	if (asked && !asked->insert(out).second) return nullptr;
	if (tau::get(out).equals_T() || tau::get(out).equals_F()) return out;
	auto normal = normalizer_keeping_parts<node>(out);
	if (!normal.has_value()) return nullptr;
	LOG_DEBUG << "With the undecided parts " << LOG_VAL(value) << ": "
		<< LOG_FM(normal.value());
	return normal.value();
}

// A formula that implies @p fm and has no such quantifier, nullptr when there is none:
// each condition that stands beside the value of one has the truth @p value at every
// step. `(all x F (i1[t] = x || o1[t] = 0)) <-> (all x F (i1[t] = x))` compares a formula
// with itself where `o1[t] = 0` never holds. A program has to keep the conditions so,
// thus one on inputs alone stays as it is, and one that negates another has the other
// truth.
template <NodeType node>
static tref with_steady_conditions(tref fm, bool value) {
	using tau = tree<node>;
	if (ltl_finite_reading() || ltl_played_from_later_step
		|| tau::get(fm).find_top(is<node, tau::ref>)
		|| reads_updates_or_itself<node>(fm)) return nullptr;
	// It reads no variable, whose value belongs to a quantifier.
	auto is_condition = [](tref n) {
		if (!tau::get(n).is(tau::wff) || has_temporal<node>(n)) return false;
		bool chosen = false;
		for (tref v : tau::get(n).select_top(is<node, tau::variable>)) {
			const auto& t = tau::get(v);
			const bool constant = t.child_is(tau::uconst_name);
			if (!constant && !t.child_is(tau::io_var)) return false;
			chosen |= constant || t.is_output_variable();
		}
		return chosen;
	};
	trefs statements;
	append_leaves<node>(fm, statements, [](tref n) -> tref {
		const tref op = op_of<node>(n);
		return op && (tau::get(op).is(tau::wff_and)
			|| tau::get(op).is(tau::wff_always)) ? op : nullptr;
	});
	const use_hooks_guard<node> hooks_on(true);
	subtree_set<node> steady;
	subtree_map<node, tref> truths;
	for (tref s : statements) {
		if (!keeps_quantifier_over_time<node>(s)) continue;
		for (tref c : tau::get(s).select_top(is_condition)) {
			const tref yes = to_nnf<node>(c),
				no = to_nnf<node>(tau::build_wff_neg(c));
			const bool holds = steady.contains(yes)
				|| (value && !steady.contains(no));
			steady.insert(holds ? yes : no);
			truths.emplace(c, holds ? tau::_T() : tau::_F());
		}
	}
	if (truths.empty()) return nullptr;
	const tref rest = tau::reget(rewriter::replace<node>(fm, truths));
	if (keeps_quantifier_over_time<node>(rest)) return nullptr;
	const tref out = tau::build_wff_and(
		tau::build_wff_always(tau::build_wff_and(steady)), rest);
	LOG_DEBUG << "With the conditions beside a quantifier around a temporal operator "
		<< LOG_VAL(value) << " at every step: " << LOG_FM(out);
	return out;
}

// Work for the interpreter's trial of a program (interpreter::play).
inline constexpr size_t undecided_question_work = size_t{ 1 } << 17;

// @p fm with each quantifier that no decision procedure decides (with_undecided_parts_as)
// read step by step where the clocks end every temporal operator in it:
// `all z F ([t < 2] && o1[t] = z)` is `all z (o1[0] = z || o1[1] = z)`. That is the same formula, and a quantifier in it is
// one over fixed steps. nullptr when there is no such quantifier, when one stays, over
// finite traces (a trace can end before the clocks do), for a formula played from a later
// step or whose past is read from the start time, and when normalization fails.
template <NodeType node>
tref temporal_binders<node>::clocked() const {
	using tau = tree<node>;
	// A finite trace can end before the clocks do.
	if (!remaining || ltl_finite_reading() || ltl_played_from_later_step
		|| ltl_past_from_start_time) return nullptr;
	auto over_time = [](tref n) { return is_quantifier_over_time<node>(n); };
	auto write_out = [&](tref n) -> tref {
		if (!over_time(n)) return n;
		if (!tau::get(n).find_top(is<node, tau::constraint>)) return n;
		const int_t last = std::max(last_constraint_change<node>(n), 0);
		if (last == last_time_point) return n;
		// after the last of them each clock is T or F
		zero_unroll<node> steps(n, last + 1, false);
		const zero_value x = steps.at(n, 0, 0);
		return x.kind == zero_value::open_v ? n : x.as_formula<node>();
	};
	const tref out = pre_order<node>(fm).apply_unique(write_out, at_step_zero);
	if (tau::get(out).find_top(over_time)) return nullptr;
	auto normal = normalizer_keeping_parts<node>(tau::reget(out));
	return normal.has_value() ? normal.value() : nullptr;
}

/** @internal @copydoc is_ltl_aba_realizable @endinternal */
// Only a win commits the requested exports. Only a loss can show the
// counter-strategy of ltl-witness or `explain`.
template <NodeType node>
result<bool> is_ltl_aba_realizable(tref fm, int_t start_time, bool output) {
	// Realizability can retry a closed question here after the safety
	// decision. A constant compared with zero has no move a game can
	// choose. Keep its own failure, before trying to make a proposition
	// of it. A larger formula may still decide without that comparison.
	if (const tref op = op_of<node>(fm)) {
		using tau = tree<node>;
		const auto& cmp = tau::get(op);
		if ((cmp.is(tau::bf_eq) || cmp.is(tau::bf_neq))
			&& cmp[1].equals_0() && cmp[0].has_child()
			&& is_program_constant<node>(cmp[0].first())) {
			result<bool> r;
			if (merge_constant_failure<node>(fm, r)) return pass_on_no_verdict(r);
		}
	}
	strategy_export_scope exports;
	ltl_witness_attempt witness;
	temporal_binders<node> binders{};
	auto verdict = decide_ltl_aba_realizable_by_cases<node>(fm, start_time,
		output, &binders);
	// Refused for a part that no decision procedure decides, the formula is answered
	// where the answer does not hang on that part: F when it has no program with the
	// part true, T when it has one with the part false (with_undecided_parts_as), or one
	// after which no such part is left (with_steady_conditions).
	// When none of these settles it, the formula is asked with the steps written out
	// that its clocks leave (temporal_binders::clocked), else the refusal stands. A step
	// after the first is asked of a run, which plays a formula and not one that
	// implies it.
	if (!verdict.has_value() && start_time == 0 && binders.remaining
		&& report_has_code(verdict.report(), code::unsupported_operation)
		&& time_budget_exhausted().empty())
	{
		const size_t parts = undecided_parts(binders);
		subtree_set<node> upper, lower;
		auto decided = [&](tref bound, size_t moves)
			-> std::optional<result<bool>>
		{
			if (!bound) return std::nullopt;
			const auto& t = tree<node>::get(bound);
			if (t.equals_T() || t.equals_F())
				return result<bool>(t.equals_T());
			// Removing comparisons can separate outputs even in one part
			// of a larger question. Give this formula its own decision,
			// with the same limits and trace semantics as the original.
			const scoped_value<bool> split{ ltl_compositional_part, false };
			if (ltl_fixpoint_route_param) {
				const inner_question_scope quiet;
				auto direct = fixpoint_route_realizable<node>(bound, 0, false);
				if ((!direct.has_value() || direct.value() == fixpoint_verdict::not_taken)
					&& time_budget_exhausted().empty() && !ltl_finite_routing()
					&& !ltl_output_groups<node>(bound).empty())
				{
					// A game of the whole may exist where one part has none.
					const ltl_part_scope whole;
					direct = fixpoint_route_realizable<node>(bound, 0, false);
				}
				if (direct.has_value() && direct.value() != fixpoint_verdict::not_taken)
					return result<bool>(direct.value() == fixpoint_verdict::realizable);
			}
			if (moves || !time_budget_exhausted().empty()) return std::nullopt;
			const undecided_parts_scope fewer(parts);
			ltl_witness_suppressed_scope quiet(true);
			return decide_ltl_aba_realizable_by_cases<node>(bound,
				start_time, false);
		};
		auto asked = [&](bool value, size_t moves)
			-> std::optional<result<bool>>
		{
			// Only the direct route tries first moves.
			if ((moves && !ltl_fixpoint_route_param)
				|| !time_budget_exhausted().empty()) return std::nullopt;
			return decided(with_undecided_parts_as<node>(binders.fm, parts,
				value, moves, value ? &upper : &lower), moves);
		};
		auto lost = [&](size_t moves) {
			// a strategy found with the parts true is none of fm
			strategy_export_scope apart;
			auto weaker = asked(true, moves);
			if (!weaker || !weaker->has_value() || weaker->value())
				return false;
			verdict = std::move(*weaker);
			report_env_counter_strategy(verdict.report(), false,
				"the verdict rests on what the formula asks beside "
				"a quantifier around a temporal operator");
			return true;
		};
		auto won = [&](std::optional<result<bool>> stronger) {
			if (!stronger || !stronger->has_value() || !stronger->value())
				return false;
			verdict = std::move(*stronger);
			return true;
		};
		auto won_steadily = [&](bool value) {
			return time_budget_exhausted().empty() && won(decided(
				with_steady_conditions<node>(binders.fm, value), 0));
		};
		// the shorter questions first
		if (!(won_steadily(false) || won_steadily(true) || lost(0)
				|| won(asked(false, 0)) || lost(1) || won(asked(false, 1))
				|| lost(2))
			&& time_budget_exhausted().empty())
			if (const tref written = binders.clocked())
				if (auto exact = decide_ltl_aba_realizable_by_cases<node>(
					written, start_time, output); exact.has_value())
						verdict = std::move(exact);
	}
	// An attempt that met such a part and lost to the one that gives the verdict
	// (append_rejected_candidate) is no word on the verdict: it is not printed.
	if (verdict.has_value()) {
		const report& rep = verdict.report();
		for (const auto& n : rep.nodes())
			if (is_temporal_binder_refusal(n))
				n.printed = true;
	}
	if (verdict.has_value() && verdict.value()) exports.commit(verdict.report());
	witness.close(verdict.report(), verdict.has_value() && !verdict.value(),
		!verdict.has_value(), output);
	return verdict;
}

inline void count_abstraction_strategy(report& rep) {
	count_ltl_route("abstraction strategy");
	rep.count("ltl_abstraction_strategy", (size_t) 1);
}

enum class constants_needed { one_win, full_region };

template <NodeType node>
static result<tref> winning_constants(tref fm, constants_needed need)
{
	using tau = tree<node>;
	result<tref> r;
	ltl_verdict_scope verdict_scope;
	TAU_TRY(const auto binders, temporal_binders<node>::prepare(fm, true));
	fm = binders.fm;
	// Return a condition on the written constants alone.
	{
		trefs before;
		tref as_constants = output_reads_before_start_as_constants<node>(
			inputs_before_start_as_outputs<node>(fm), &before);
		if (!before.empty()) {
			TAU_TRY(tref w, winning_constants<node>(as_constants, need));
			TAU_TRY(tref condition,
				some_values_before_start<node>(w, before));
			return r.with_value(condition);
		}
	}
	// the identities is_ltl_aba_realizable applies first (as it reads the
	// formula, ltl_decided_formula: at step 0, no implicit always)
	bool_carrier_scope<node> carrier(fm);
	if (ltl_past_over_future_rewrite)
		fm = rewrite_past_over_future<node>(fm, true);
	// The game of the verdict, where the direct fixpoint route decides it:
	// exact, and read without ltlsynt.
	if (!ltl_finite_routing()) {
		TAU_TRY(auto direct, fixpoint_route_constants<node>(
			flatten_always_conjuncts<node>(fm)));
		if (direct) return r.with_value(*direct);
	}
	// A past tester over a future operand that reads an input, given to
	// the system, must predict the inputs: its game is won only for some
	// of the values the exact game is won for, and its loss proves
	// nothing. As in is_ltl_aba_realizable, the exact game hides the
	// testers from the system (ltl_past_testers_by_environment).
	const bool sufficient_only = !ltl_past_testers_by_environment
		&& past_testers_predict_inputs<node>(fm, false);
	using enum data_game_verdict;
	struct played {
		data_game_verdict verdict = undecided;
		std::shared_ptr<data_game_strategy<node>> won{};
		htref condition{};
		std::optional<report> no_arena{};
	};
	// Reuse the same skeleton when the formula regions need wider codes.
	auto play = [&]() -> std::optional<played> {
		auto a = r.merge_take(abstract_ltl_aba<node>(fm));
		if (!a) return std::nullopt;
		played g;
		const auto& s = a->shape();
		if (s.game_skeleton.empty()) return g;
		for (auto pass : { data_game_pass::formulas, data_game_pass::rebuilt }) {
			auto once = play_data_game<node>(s, pass, &g.won, &g.condition);
			if (!once.has_value() && data_game_gave_no_arena(once.report())) {
				g.no_arena = std::move(once).report();
				break;
			}
			auto verdict = r.merge_take(std::move(once));
			if (!verdict) return std::nullopt;
			g.verdict = *verdict;
			if (*verdict != undecided) break;
		}
		return g;
	};
	auto set_aside = [&](played& g) {
		if (g.no_arena) append_rejected_candidate(r, "the data game "
			"builds no arena", TAU_TO_STR(fm), std::move(*g.no_arena));
	};
	auto winning = [](const played& g) -> result<tref> {
		if (!g.condition) return won_game_condition<node>(g.won.get());
		LOG_DEBUG << "The values of the constants the game is won for, "
			"from its class codes or rigid regions: " << LOG_FM(g.condition->get());
		return result<tref>{}.with_value(g.condition->get());
	};
	auto game = play();
	if (!game) return r;
	// Even a single choice has to prefer the least winning values.
	// Keep a proper subset only as a witness if the exact game
	// gives no region. It can never answer a full-region question.
	htref fallback;
	if (sufficient_only && game->verdict == realizable) {
		auto covered = winning(*game);
		if (covered.has_value() && covered.value()
			&& tau::get(covered.value()).equals_T()) {
			const tref region = covered.value();
			r.append(std::move(covered).report());
			return r.with_value(region);
		}
		if (need == constants_needed::one_win && covered.has_value()
			&& covered.value() && !tau::get(covered.value()).equals_F())
			fallback = tau::geth(covered.value());
	}
	// Keep the hidden game in scope while reading its strategy.
	std::optional<scoped_value<bool>> hidden;
	if (sufficient_only) {
		hidden.emplace(ltl_past_testers_by_environment, true);
		auto upper = play();
		// With two undecided games, report the hidden game's missing
		// arena if any, otherwise the first game's.
		if (upper && upper->verdict == undecided && game->verdict == undecided
			&& !upper->no_arena) upper->no_arena.swap(game->no_arena);
		set_aside(*game);
		if (!upper) return r;
		if (upper->verdict == unrealizable) return r.with_value(tau::_F());
		if (upper->verdict != realizable && game->verdict != undecided) {
			set_aside(*upper);
			if (fallback) return r.with_value(fallback->get());
			return r.with_value(nullptr);
		}
		game = std::move(upper);
	}
	if (game->verdict == unrealizable) return r.with_value(tau::_F());
	if (game->verdict == undecided) {
		if (!game->no_arena) return r.with_value(nullptr);
		r.append(std::move(*game->no_arena));
		return r;
	}
	TAU_TRY(tref condition, winning(*game));
	if (!condition && fallback) condition = fallback->get();
	return r.with_value(condition);
}

template <NodeType node>
result<tref> ltl_constants_condition(tref fm) {
	return winning_constants<node>(fm, constants_needed::full_region);
}

template <NodeType node>
result<tref> ltl_constant_witness(tref fm) {
	return winning_constants<node>(fm, constants_needed::one_win);
}

// ── Multi-state Mealy → safety formula ───────────────────────────────────────
//
// For a k-state Mealy machine, encodes the strategy as
// an always(phi) formula with lookback 1.
//
// Approach: introduce m = ceil(log2 k) auxiliary outputs of the Boolean
// carrier type, o__ltl_ms0__, ..., o__ltl_ms{m-1}__ (mealy_state_bits), that
// hold the automaton state in binary: state s holds at a step when each bit
// i is the carrier's one exactly where bit i of s is 1 (mealy_state_is). A
// bit that is not the one reads as 0, whatever other value of the carrier
// it holds, so every step names exactly one code, and distinct states have
// distinct codes: at most one state holds by construction. The
// always-formula encodes:
//   (a) a valid code: the code is below k (mealy_valid_state), so exactly
//       one state holds at every step,
//   (b) transition relation: if the code at t-1 is s and the edge guard
//       holds, then the code at t is dst and the data atoms satisfy the
//       guard's output conditions.
// A reader of the bits knows them by their prefix.

// The conjunction (@p conj) or disjunction of @p fms as a balanced tree, T or
// F when there are none: its depth grows with the logarithm of their number.
// A left fold of the k(k-1)/2 exclusions of a one-hot constraint was that
// many levels deep, and the recursive walks of the normalizer overflowed a
// stack of 8 MiB on it.
template <NodeType node>
tref build_balanced(std::vector<tref> fms, bool conj) {
	using tau = tree<node>;
	if (fms.empty()) return conj ? tau::_T() : tau::_F();
	// Each round writes behind the unread pairs.
	while (fms.size() > 1) {
		size_t next = 0;
		for (size_t i = 0; i + 1 < fms.size(); i += 2)
			fms[next++] = conj ? tau::build_wff_and(fms[i], fms[i + 1])
				: tau::build_wff_or(fms[i], fms[i + 1]);
		if (fms.size() % 2) fms[next++] = fms.back();
		fms.resize(next);
	}
	return fms.front();
}

// The number of state bits of a strategy of @p k states: the least m with
// 2^m >= k, and at least one.
inline size_t mealy_state_bit_count(size_t k) {
	return k <= 2 ? 1 : static_cast<size_t>(std::bit_width(k - 1));
}

// The names of the state bits of a strategy of @p k states, bit 0 first.
// Prefixed "ms" (Mealy state), apart from the compile-away S-operator
// variables (o__ltl_sN__).
inline std::vector<std::string> mealy_state_bits(size_t k) {
	std::vector<std::string> sv;
	const size_t m = mealy_state_bit_count(k);
	sv.reserve(m);
	for (size_t i = 0; i < m; ++i)
		sv.push_back("o__ltl_ms" + std::to_string(i) + "__");
	return sv;
}

// Bit i of the code at @p shift is @p one: the bit is the carrier's one, or
// it is not. Not `= 0`: in a carrier of more than two elements a value can
// be neither, and the code must name a state for every value of the bits.
template <NodeType node>
static tref mealy_state_literal(const std::string& name, int shift, bool one)
{
	using tau = tree<node>;
	DBG(assert(shift <= 0 && "build_state_bit_eq: shift must be <= 0");)
	const size_t tid = get_ba_type_id<node>(bool_carrier_type<node>());
	tref var = shift == 0
		? build_out_var_at_t<node>(build_var_name<node>(name), tid)
		: build_out_var_at_t_minus<node>(name, static_cast<size_t>(-shift), tid);
	tref is_one = tau::build_bf_eq(var, build_bf_t_type<node>(tid));
	return one ? is_one : tau::build_wff_neg(is_one);
}

// The code of the state bits @p sv at @p shift is @p s (which has no bit at
// or above sv.size()): a balanced conjunction of one literal per bit.
template <NodeType node>
static tref mealy_state_is(const std::vector<std::string>& sv, size_t s,
	int shift)
{
	std::vector<tref> lits;
	lits.reserve(sv.size());
	for (size_t i = 0; i < sv.size(); ++i)
		lits.push_back(mealy_state_literal<node>(sv[i], shift, (s >> i) & 1));
	return build_balanced<node>(std::move(lits), true);
}

// The code of the state bits @p sv at the current step is below @p k, so it
// names one of the k states; T when every code does (k = 2^sv.size()). From
// the lowest bit up, lt_i says that bits 0..i of the code are below bits
// 0..i of k: where bit i of k is 1, lt_i = (bit i is 0) || lt_{i-1}; where
// it is 0, lt_i = (bit i is 0) && lt_{i-1}; lt_{-1} = F. The formula is
// linear in the number of bits, which is the logarithm of k.
template <NodeType node>
static tref mealy_valid_state(const std::vector<std::string>& sv, size_t k) {
	using tau = tree<node>;
	const size_t m = sv.size();
	if (m >= std::numeric_limits<size_t>::digits || k >= (size_t{1} << m))
		return tau::_T();
	tref lt = nullptr;   // F
	for (size_t i = 0; i < m; ++i) {
		tref zero = mealy_state_literal<node>(sv[i], 0, false);
		if ((k >> i) & 1) lt = lt ? tau::build_wff_or(zero, lt) : zero;
		else if (lt) lt = tau::build_wff_and(zero, lt);
	}
	return lt ? lt : tau::_F();
}

// The data atoms over an output that every edge of `sol` implies, with the
// polarity each edge gives them; none when a label does not read.
template <NodeType node>
static result<std::vector<std::pair<tref, bool>>>
	mealy_common_output_literals(const ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<std::vector<std::pair<tref, bool>>> r;
	const auto& aut = sol.aut;
	// Intersect across all cubes of all edges. An unsatisfiable label has
	// no cube and therefore contributes no restriction.
	std::optional<hoa_label::cube> common;
	auto intersect = [&common](const hoa_label::cube& c) {
		if (!common) common = c;
		else std::erase_if(*common, [&c](const auto& kv) {
			auto it = c.find(kv.first);
			return it == c.end() || it->second != kv.second; });
		return !common->empty();
	};
	for (const auto& edges : aut.edges) for (const auto& e : edges) {
		const auto label = hoa_label::read(e.guard_label);
		if (!label || !hoa_label::for_each_cube(*label, intersect))
			return r.with_value({});
	}
	std::vector<std::pair<tref, bool>> out;
	if (!common) return r.with_value(std::move(out));
	const std::vector<tref> atom = ap_atoms(aut.aps, sol.atoms);
	for (const auto& [ap, pos] : *common) {
		if (ap >= atom.size() || !atom[ap]) continue;
		const bool reads_output = std::ranges::any_of(
			tau::get(atom[ap]).select_top(is_child<node, tau::io_var>),
			[](tref v) {
				return io_var_direction<node>(tau::trim(v)) != 1; });
		if (reads_output) out.emplace_back(atom[ap], pos);
	}
	return r.with_value(std::move(out));
}

/** @internal @copydoc encode_mealy_as_safety @endinternal */
template <NodeType node>
static result<tref> encode_mealy_as_safety(const ltl_aba_solution<node>& sol) {
	using tau = tree<node>;
	result<tref> r;
	const auto& aut = sol.aut;
	const size_t k = aut.num_states;
	auto finish = [&](tref encoded) -> result<tref> {
		result<tref> r;
		TAU_TRY(tref body, normalize_non_temp<node>(encoded));
		LOG_DEBUG << "Strategy of " << k << " states, always body: "
			<< LOG_FM(body);
		return r.with_value(tau::build_wff_always(body));
	};

	// With one state the self-loop guards alone give the always body.
	// An edgeless machine is degraded and cannot be played.
	if (k == 1) {
		if (aut.edges.empty() || aut.edges[0].empty())
			return r.with_error(code::invalid_state,
				"the single-state strategy has no outgoing edge; the "
				"automaton is degraded and cannot be executed");
		std::vector<tref> guards;
		guards.reserve(aut.edges[0].size());
		for (const auto& e : aut.edges[0]) {
			TAU_TRY(tref guard, guard_to_aba<node>(e.guard_label, aut.aps, sol.atoms));
			TAU_TRY(tref normal, normalize_non_temp<node>(guard));
			guards.push_back(normal);
		}
		return finish(build_balanced<node>(std::move(guards), false));
	}

	// The state bits, which hold the state in binary
	const std::vector<std::string> sv = mealy_state_bits(k);

	// ── (a) A valid state code at the current step ────────────────────────
	tref valid = mealy_valid_state<node>(sv, k);

	// An output atom every edge asserts with one polarity is a conjunct of
	// its own: G(c ∧ E') ≡ E, since one rule fires at every step. Left in
	// the edges, its streams would join the machine's spec part, and a
	// revision dropping the machine would drop them too (the definition of
	// the update stream u, say).
	TAU_TRY(auto common, mealy_common_output_literals<node>(sol));
	subtree_map<node, tref> hoisted;
	tref kept = tau::_T();
	for (const auto& [atom, pos] : common) {
		hoisted.emplace(atom, pos ? tau::_T() : tau::_F());
		kept = tau::build_wff_and(kept,
			pos ? atom : tau::build_wff_neg(atom));
	}
	if (!common.empty())
		LOG_DEBUG << "Output atoms every edge asserts, kept out of the "
			"transitions: " << LOG_FM(kept);

	// ── (b) Transition rules with lookback-1 ──────────────────────────────
	// For each source state s:
	//   code[t-1] = s  →  ∨_edges_from_s (guard_formula ∧ code[t] = dst)
	// The edges of a state and the rules of the states are joined as
	// balanced trees. A state without an entry in the edges has no edges;
	// entries past the k states name no state and are never reached (every
	// edge and the initial state are below k), so they are not encoded.
	static const std::vector<hoa_edge> no_edges;
	std::vector<tref> rules;
	rules.reserve(k);
	for (size_t s = 0; s < k; ++s) {
		const auto& edges = s < aut.edges.size() ? aut.edges[s] : no_edges;
		tref prev_s = mealy_state_is<node>(sv, s, -1);
		std::vector<tref> edge_fms;
		for (const auto& e : edges) {
			if (e.dst >= k)
				return r.with_error(code::out_of_range, std::string(
					"the strategy automaton has an edge to state ")
					+ std::to_string(e.dst) + ", outside [0, "
					+ std::to_string(k) + ")",
					{{label::actual, e.dst}, {label::limit, k}});
			TAU_TRY(tref guard_fm, guard_to_aba<node>(
			    e.guard_label, aut.aps, sol.atoms));
			if (!hoisted.empty())
				guard_fm = rewriter::replace<node>(guard_fm, hoisted);
			tref next_d = mealy_state_is<node>(sv, e.dst, 0);
			edge_fms.push_back(tau::build_wff_and(guard_fm, next_d));
		}
		if (!edges.empty()) {
			rules.push_back(tau::build_wff_or(tau::build_wff_neg(prev_s),
				build_balanced<node>(std::move(edge_fms), false)));
		} else {
			// A state without outgoing edges (possible only
			// from a truncated HOA -- ltlsynt Mealy machines are
			// input-complete) must be forbidden as a predecessor,
			// not left unconstrained.
			rules.push_back(tau::build_wff_neg(prev_s));
		}
	}
	tref trans = build_balanced<node>(std::move(rules), true);

	return finish(tau::build_wff_and(kept, tau::build_wff_and(valid, trans)));
}

// The strategy of @p fm, the formula ltl_to_safety_formula_full plays
// after its identities, as that function returns it, from the game whose
// past testers over future operands are the system's (@p predicts: they
// read an input, so they must predict it, and a loss proves nothing: it
// neither sets @p unrealizable nor shows a counter-strategy) or, under
// ltl_past_testers_by_environment, hidden from it. The formula is played
// from its start, as the decision reads it (ltl_decided_formula).
template <NodeType node>
result<std::pair<tref, std::optional<ltl_aba_solution<node>>>>
ltl_strategy_as_safety_formula(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy, bool synthesize,
	bool* unrealizable, bool predicts)
{
	using tau = tree<node>;
	using full_t = std::pair<tref, std::optional<ltl_aba_solution<node>>>;
	result<full_t> r;
	auto nothing = [&r]() { return r.with_value(full_t{}); };
	// each pass decides on its own: a check the other pass left
	// undecided does not keep this one's loss from refuting
	ltl_verdict_scope verdict_scope;
	if (predicts) unrealizable = nullptr;

	if (!synthesize && !realizability_has_game_operators<node>(fm)
		&& !has_past_operators<node>(fm) && body_max_lookback<node>(fm) > 0)
	{
		LOG_DEBUG << "Plain safety, no synthesis needed";
		// A conjunct of a formula without such operators that is no always
		// statement reads streams at fixed steps only (a time t outside every
		// temporal operator is refused before), and says the same at every step,
		// so the obligation is G of it.
		auto wrap = [](auto& self, tref n) -> tref {
			const auto& t = tau::get(n);
			if (t.equals_T() || t.child_is(tau::wff_always)) return n;
			if (!t.child_is(tau::wff_and)) return tau::build_wff_always(n);
			// Copy the children before building anything in the tree.
			tref acc = nullptr;
			for (tref part : t[0].get_children()) {
				tref w = self(self, part);
				acc = acc ? tau::build_wff_and(acc, w) : w;
			}
			return acc ? acc : tau::build_wff_always(n);
		};
		return r.with_value(full_t{ wrap(wrap, fm), std::nullopt });
	}

	// A pure-past spec rerouted here is asked at its start, as the
	// decision reads it (ltl_decided_formula): no implicit always.
	if (data_strategy) data_strategy->reset();
	TAU_TRY(auto abstraction, abstract_ltl_aba<node>(fm));
	data_game_attempts<node, full_t> attempts{ r, fm, abstraction, false,
		data_strategy, unrealizable };
	if (!attempts.select()) return r;
	if (attempts.by_data) return nothing();
	// Without a place for the strategy of the data game, a loss over
	// dependent atoms decides nothing.
	auto no_strategy = [&]() -> result<full_t> {
		if (data_strategy || attempts.exact) return nothing();
		return r.with_error(code::unsupported_operation, "only the data "
			"game can decide this formula, and the caller gives no place "
			"for its strategy");
	};
	if (!*abstraction.solved) {
		LOG_DEBUG << "The abstraction has no winning strategy";
		if (unrealizable && attempts.exact) *unrealizable = true;
		return no_strategy();
	}

	auto& sol = **abstraction.solved;
	// With independent propositions the abstraction decides the formula. The
	// particular machine still has to answer every input, now and later.
	// Its loss says nothing about other machines for the same formula.
	std::shared_ptr<data_game_strategy<node>> checked;
	auto play_machine = [&]() -> result<data_game_verdict> {
		result<data_game_verdict> r;
		// Test limits apply to the game of the formula.
		const scoped_value nodes{ data_game_test_max_nodes, 0 };
		const scoped_value codes{ data_game_test_no_formulas, false };
		data_arena<node> arena;
		TAU_TRY_VOID(game_of_machine<node>(sol, arena));
		TAU_TRY(auto v, solve_data_game<node>(std::string{}, sol.atoms, {}, {},
			true, data_strategy ? &checked : nullptr, nullptr, false, true, &arena));
		return r.with_value(v);
	};
	TAU_TRY(auto v, play_machine());
	if (v != data_game_verdict::realizable || (data_strategy && !checked)) {
		// another strategy of the formula can win where this machine does not
		if (attempts.exact && attempts.play_formula()) return nothing();
		return no_strategy();
	}
	if (data_strategy) {
		*data_strategy = std::move(checked);
		count_abstraction_strategy(r.report());
		// Prefer the view of the winning moves. A table can still need
		// the checked machine when those moves have no view.
		if ((*data_strategy)->view) return nothing();
		return r.with_value(full_t{ nullptr, std::move(sol) });
	}
	tref safety = tau::_T();
	if (!sol.atoms.empty()) {
		TAU_TRY(safety, encode_mealy_as_safety<node>(sol));
	}
	return r.with_value(full_t{ safety, std::move(sol) });
}

// Whether @p rep tells of a tool that did not start or that a signal ended
// (spawn_capture), which says nothing about its question.
inline bool tool_ended_by_accident(const report& rep) {
	return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
		return n.tag == code::io_error || (n.tag == code::runtime_error
			&& rep.str(n.key) == "the command was killed by a signal"); });
}

/** @internal @copydoc ltl_to_safety_formula_full @endinternal */
// The game of the strategy is the game of the verdict
// (is_ltl_aba_realizable): where a past tester over a future operand reads
// an input, the system's testers are tried first, and when they give no
// strategy, the testers are hidden from the system, the environment's
// under their definitions. The strategy of that game reads no tester, so
// the run plays it on the streams alone, and every formula realizable
// answers T for on that route has a strategy here.
template <NodeType node>
result<std::pair<tref, std::optional<ltl_aba_solution<node>>>>
ltl_to_safety_formula_full(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy, bool synthesize,
	bool* unrealizable, bool needs_machine)
{
	using full_t = std::pair<tref, std::optional<ltl_aba_solution<node>>>;
	result<full_t> r;
	LOG_TRACE << "ltl_to_safety_formula_full/fm: " << LOG_FM(fm);
	if (ltl_finite_routing())
		return r.with_error(code::invalid_argument, "ltl-semantics finite "
			"decides a specification over finite traces only; a run or "
			"a program follows it over infinite traces, so it needs "
			"ltl-semantics infinite");
	// The direct fixpoint route reads the formula as its verdict does
	// (decide_realizable), before anything below changes its shape. An
	// invariant that needs no synthesis runs as its own safety formula.
	if (data_strategy
		&& (synthesize || realizability_has_game_operators<node>(fm)))
	{
		reduction_choices choices;
		const scoped_value recording(reduction_choices::current, &choices);
		const tref asked = inputs_before_start_as_outputs<node>(
			flatten_always_conjuncts<node>(fm));
		// Neither way has a program soon for every formula. A verdict takes the answer
		// that comes first (by_game_or_pipeline). A program has to be the same in every
		// run, so here one way follows the other. The first turn ends with the first
		// round of games, whose bounds read no clock. Nor do those of the pipeline's
		// turn, as the later rounds wait for its end.
		const bool two_ways = ltl_fixpoint_route_param
			&& realizability_has_game_operators<node>(fm);
		bool unfinished = false;
		auto by_route = fixpoint_route_strategy<node>(asked, *data_strategy,
			needs_machine, two_ways ? &unfinished : nullptr);
		if (unfinished) {
			bool failed = !ltlsynt_available();
			if (!failed) {
				const scoped_value off{ ltl_fixpoint_route_param, false };
				const ltlsynt_question_scope small(ltlsynt_side_question);
				const data_game_work_scope quick(size_t{1} << 25);
				bool lost = false;
				auto other = ltl_to_safety_formula_full<node>(
					formula_for_pipeline<node>(fm), data_strategy,
					synthesize, &lost, needs_machine);
				if (other.has_value() && (lost || (*data_strategy && (!needs_machine
					|| (*data_strategy)->view || other.value().second))))
				{
					TAU_LOG_METHOD << "The LTL pipeline answers after the "
						"first round of the direct fixpoints";
					count_ltl_route("the pipeline after the direct fixpoints");
					if (unrealizable) *unrealizable = lost;
					return other;
				}
				failed = tool_ended_by_accident(other.report());
			}
			// the text alone does not tell then which program is played
			if (failed) r.warning("ltlsynt did not start or was ended from outside, so the "
				"program comes from the direct fixpoints alone; with ltlsynt it can be "
				"another one");
			by_route = fixpoint_route_strategy<node>(asked, *data_strategy,
				needs_machine);
		}
		TAU_TRY(const fixpoint_verdict fv, std::move(by_route));
		if (unrealizable && fv == fixpoint_verdict::unrealizable)
			*unrealizable = true;
		if (fv != fixpoint_verdict::not_taken) {
			LOG_DEBUG << "The direct fixpoint route "
				<< (fv == fixpoint_verdict::realizable
					? "gives the strategy to execute"
					: "shows no strategy exists");
			return r.with_value(full_t{});
		}
	}
	TAU_TRY(const auto binders, temporal_binders<node>::prepare(fm, true));
	fm = binders.fm;
	ltl_verdict_scope verdict_scope;
	// The decision rewrites away the past operators over future operands
	// that an identity removes (is_ltl_aba_realizable). Compiled, such an
	// operator is a tester the system owns, which would have to predict
	// the inputs: `(o1 = 1) W (O (G (i1 = 1)))` is realizable, as
	// `(o1 = 1) W (G (i1 = 1))`, while its tester loses. The run plays the
	// formula the decision decides. The identities that hold at every
	// step, such as `O (G χ)` = `G χ`, apply wherever a clause starts.
	// Those that hold at step 0 alone apply when the formula is played
	// from step 0 and its always part starts there: a lookback there
	// starts that part later, while a past operator in it still sees the
	// steps before, and a top-level one is asked where it starts
	// (rewrite_past_over_future). A revision made later
	// (ltl_played_from_later_step) gets only the every-step ones, as its
	// decision does.
	if (ltl_past_over_future_rewrite && past_reads_future<node>(fm, false)) {
		tref exact = rewrite_past_over_future<node>(fm,
			!ltl_played_from_later_step);
		if (exact != fm) {
			LOG_DEBUG << "Past operators over future operands rewritten "
				"away before synthesis: " << LOG_FM(exact);
			fm = exact;
		}
	}
	return play_with_past_testers<node>(fm, r, [&](bool predicts, bool) {
		return ltl_strategy_as_safety_formula<node>(fm, data_strategy,
			synthesize, unrealizable, predicts);
	}, false, data_strategy);
}

// ── ltl_explain ───────────────────────────────────────────────────────────────

// Whether the data can make the move of an edge of a strategy; nullopt when
// undecided. It is one question about the steps the label reads, played in
// turn: the named constants are chosen first, and at each step the outputs
// answer the inputs. The label must then hold wherever the edge fires. An
// edge fires where the comparisons over inputs alone in one of the cubes of
// its label hold, so a label without a cube never does. A comparison that
// reads an output as well is for the system to meet.
template <NodeType node>
static result<std::optional<bool>> guard_is_aba_feasible(
	const std::string& guard_label, const std::vector<std::string>& aps,
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	using tau = tree<node>;
	result<std::optional<bool>> r;
	TAU_TRY(const tref holds, guard_to_aba<node>(guard_label, aps, atoms));
	const std::vector<tref> atom = ap_atoms(aps, atoms);
	tref fires = tau::_F();
	hoa_label::for_each_cube(*hoa_label::read(guard_label),
		[&](const hoa_label::cube& cube) {
			tref inputs = tau::_T();
			for (const auto& [ap, pos] : cube) {
				tref a = ap < atom.size() ? atom[ap] : nullptr;
				if (a && is_pure_input_atom<node>(a))
					inputs = tau::build_wff_and(inputs,
						pos ? a : tau::build_wff_neg(a));
			}
			fires = tau::build_wff_or(fires, inputs);
			return true;
		});
	data_quantifier<node> dq;
	const tref played = dq.before_start(
		tau::build_wff_imply(fires, holds), true);
	std::optional<bool> met;
	if (played) met = some_constants_satisfy<node>(played, dq.rep);
	append_as_warnings(r, std::move(dq.rep));
	return r.with_value(met);
}

/** @internal @copydoc ltl_explain @endinternal */
template <NodeType node>
result<bool> ltl_explain(tref fm, std::ostream& out,
	const std::function<result<bool>()>& decide)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<bool> r;

	// Same input contract as api::realizable: a formula, or a spec whose
	// main part is one; a term is no formula to decide.
	if (!fm || !(tau::get(fm).is(tau::wff) || (tau::get(fm).is(tau::spec)
		&& (tt(fm) | tau::main | tau::wff | tt::ref))))
	{
		return r.with_error(code::invalid_argument,
			no_formula_message<node>(fm));
	}

	// TODO: unlike is_ltl_aba_realizable's fast path, this does not also require has_no_boolean_combs_of_models
	//
	// A refusal here is undecided, not a decided verdict.  Nothing is
	// printed to `out` for it; the detail text is merged into `r`'s report,
	// and the caller (ltl_cmd) prints the whole report exactly once.
	// The verdict below comes from the same procedure `realizable` runs,
	// which decides the normalized formula: do the same here, or the two commands answer from different atoms.
	// The always statements are read as one, as in every other decision
	// procedure.
	fm = flatten_always_conjuncts<node>(fm);
	const tref written = fm;
	// the explanation goes on with the unnormalized formula when this
	// fails
	fm = normalize_or_keep<node>(r, fm, "the formula could not be normalized");

	// a disjunction the game decides is traced like full LTL
	bool by_game = realizability_has_game_operators<node>(fm);
	if (!by_game) {
		auto nf = normalize_with_temp_simp<node>(fm);
		if (nf.has_value()) {
			by_game = disjunction_needs_game<node>(fm, nf.value());
			r.merge(std::move(nf));
		} else {
			// the formula is traced as an invariant
			append_rejected_candidate(r, "the formula could not be normalized",
				TAU_TO_STR(fm), std::move(nf).report());
		}
	}
	if (!by_game) {
		// G is an LTL operator too: what the normalized formula lacks is
		// one that needs the game. It said "Formula has no LTL operators"
		// for `G(...)`.
		out << "After normalization this is a safety question. The verdict follows.\n";
		// Pass on any error without assigning a verdict.
		auto sat_r = decide ? decide()
			: is_tau_formula_sat<node>(fm, 0, false);
		if (!sat_r.has_value()) {
			// its error says why
			r.merge(std::move(sat_r));
			return pass_on_no_verdict(r);
		}
		bool sat = sat_r.value();
		r.merge(std::move(sat_r));
		out << (sat ? "REALIZABLE" : "UNREALIZABLE") << "\n";
		return r.with_value(sat);
	}

	// The skeleton and its edge checks illustrate the translation. Only
	// the decision of the formula gives the verdict.
	auto verdict = [&]() -> result<bool> {
		auto real = decide ? decide()
			: is_ltl_aba_realizable<node>(fm, 0, false);
		if (!real.has_value()) {
			// its error says why
			r.merge(std::move(real));
			return pass_on_no_verdict(r);
		}
		bool realizable = real.value();
		r.merge(std::move(real));
		// what `run` executes
		if (realizable) {
			std::shared_ptr<data_game_strategy<node>> data;
			auto full =
				ltl_to_safety_formula_full<node>(fm, &data);
			if (!full.has_value()) {
				// The verdict is already decided; the safety formula
				// only describes how `run` executes it, so a formula the
				// encoding does not cover cannot turn it into an error.
				auto sc = r.open("execution strategy not built");
				append_as_warnings(r, std::move(full).report());
				out << "\nThe strategy is not executable\n";
			} else {
				auto& [safety, machine] = full.value();
				// a machine of the abstraction is shown as the formula
				// that says its steps
				if (data && machine && !machine->atoms.empty()
					&& machine->aut.num_states)
				{
					auto said = encode_mealy_as_safety<node>(*machine);
					if (said.has_value())
						safety = said.value(), data = nullptr;
				}
				const tref shown = safety;
				r.merge(std::move(full));
				if (data) out << "\nExecution plays the strategy of the "
					"data game\n";
				else if (shown) out << "\nSafety formula: "
					<< tau::get(shown).to_str() << "\n";
				else out << "\nThe strategy is not executable\n";
			}
		}
		out << "\n" << (realizable ? "REALIZABLE" : "UNREALIZABLE")
			<< "\n";
		return r.with_value(realizable);
	};

	// the route reads the formula before normalization, as the decision does
	TAU_TRY(const bool traced, fixpoint_route_trace<node>(
		inputs_before_start_as_outputs<node>(written), out));
	if (traced) return verdict();

	// sol stays populated even when solve_ltl_aba returns std::nullopt.
	ltl_aba_solution<node> sol;
	std::optional<ltl_aba_solution<node>> maybe;
	// the trace solves the formula is_ltl_aba_realizable decides, over the
	// traces its decision reads
	auto maybe_r = [&] {
		ltl_decided_formula<node> decided(fm, 0);
		ltl_semantics_scope semantics;
		return solve_ltl_aba<node>(decided.fm, &sol);
	}();
	// Show only the parts of the translation that were built.
	auto print_head = [&](bool built) {
		if (!built && sol.atoms.empty()) return;
		out << (ltl_subformula_propositions() ? "\nData subformulas ("
			: "\nData atoms (") << sol.atoms.size() << "):\n";
		for (auto& [f, name] : sol.atoms)
			out << "  " << name << "  :=  " << atom_text<node>(f) << "\n";
		if (!built) return;
		auto props = [&](const char* heading,
			const std::vector<std::string>& ps)
		{
			out << heading;
			for (size_t i = 0; i < ps.size(); ++i)
				out << (i ? ", " : "") << ps[i];
			if (ps.empty()) out << "(none)";
			out << "\n";
		};
		out << "\n";
		props("Input propositions:  ", sol.input_props);
		props("Output propositions: ", sol.output_props);
		out << "\nLTL skeleton: " << sol.skeleton << "\n";
	};
	if (!maybe_r.has_value()) {
		const bool built = !sol.skeleton.empty();
		print_head(built);
		// a refusal of the solving path (unsupported_operation): the
		// trace ends at it, and the verdict is still the one every other
		// path prints
		if (report_has_code(maybe_r.report(), code::unsupported_operation)) {
			for (auto& n : maybe_r.report().nodes())
				if (n.tag == code::unsupported_operation)
					out << "REFUSED: " << maybe_r.report().str(n.key)
					    << "\n";
			return verdict();
		}
		out << (built ? "\nThe synthesis backend gave no verdict"
			: "\nThe synthesis round stopped before a verdict")
			<< ": the trace ends here\n";
		// its error says why
		r.merge(std::move(maybe_r));
		return pass_on_no_verdict(r);
	}
	maybe = std::move(maybe_r.value());
	r.merge(std::move(maybe_r));
	if (maybe) sol = std::move(*maybe);

	print_head(true);

	if (!maybe) return verdict();

	const hoa_automaton& aut = sol.aut;

	out << "\nStrategy: " << aut.num_states << " state(s), initial state "
	    << aut.initial_state << "\n";
	out << "Atomic propositions: ";
	for (size_t i = 0; i < aut.aps.size(); ++i) {
		if (i) out << ", ";
		out << aut.aps[i] << " (AP" << i << ")";
	}
	if (aut.aps.empty()) out << "(none)";
	out << "\n";

	for (size_t s = 0; s < aut.edges.size(); ++s) {
		out << "  state " << s;
		if (aut.state_accepting[s]) out << " [accepting]";
		out << ":\n";
		for (auto& e : aut.edges[s]) {
			out << "    --[" << e.guard_label << "]--> " << e.dst;
			if (e.accepting) out << " [accepting]";
			out << "\n";
		}
		if (aut.edges[s].empty())
			out << "    (no outgoing edges)\n";
	}

	// ── ABA oracle checks ────────────────────────────────────────────────
	if (!sol.atoms.empty()) {
		out << "\nABA oracle checks:\n";
		for (size_t s = 0; s < aut.edges.size(); ++s) {
			for (auto& e : aut.edges[s]) {
				TAU_TRY(const auto feasible, guard_is_aba_feasible<node>(
					e.guard_label, aut.aps, sol.atoms));
				out << "  state " << s << " --[" << e.guard_label
				    << "]--> " << e.dst << " : " << (!feasible
					? "undecided" : *feasible ? "feasible"
					: "INFEASIBLE") << "\n";
				if (feasible == false) {
					TAU_TRY(tref guard_fm, guard_to_aba<node>(
						e.guard_label, aut.aps, sol.atoms));
					out << "    (formula: " << tau::get(guard_fm).to_str() << ")\n";
				}
			}
		}
	}

	return verdict();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__
