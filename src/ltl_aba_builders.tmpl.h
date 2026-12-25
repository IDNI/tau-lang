// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_builders.tmpl.h - solve, refine, realize, strategy to safety
// formula, explain

#ifndef __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__
#define __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {


// The driver of step_guard_prop(k): !g & X(!g & X(... X(G(g)))), g low at
// steps [0, k) and G-true from k, with k X's in all. It is built from both
// ends in one pass, not by wrapping k times, which copies the text k times;
// k is a user's lookback or position, so it polls the limits.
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
// The constraints appended after it (consistency, shift chains, testers,
// step guards) hold on every step and are not relativised.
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

// Splits @p testers into the system's and the environment's
// (past_tester_by_environment).
inline std::pair<std::vector<past_temporal_tester>,
	std::vector<past_temporal_tester>>
split_past_testers(const std::vector<past_temporal_tester>& testers)
{
	std::pair<std::vector<past_temporal_tester>,
		std::vector<past_temporal_tester>> split;
	for (const auto& t : testers)
		(past_tester_by_environment(t.reads_future)
			? split.second : split.first).push_back(t);
	return split;
}

// The environment's testers @p testers become inputs the system does not
// see, and each skeleton of @p skeletons is read under their definition,
// `definition -> skeleton`. The definition gives each state variable one
// value on a run, its operator's value there, so a strategy wins exactly
// when it wins with that value, which it is not shown.
inline void define_environment_testers(
	const std::vector<past_temporal_tester>& testers,
	std::vector<std::string>& input_props,
	std::initializer_list<std::string*> skeletons)
{
	if (testers.empty()) return;
	std::string definition = "1";
	// exact: a state the environment may set off its operator's value
	// would make a loss no proof
	append_tester_constraints(definition, testers, true);
	for (const auto& t : testers) input_props.push_back(t.state_var);
	for (std::string* s : skeletons)
		if (!s->empty()) *s = "(" + definition + ") -> (" + *s + ")";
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
	TAU_TRY(auto ltlsynt_out, call_ltlsynt(sol.skeleton, sol.input_props,
		sol.output_props, ltlsynt_legend_of<node>(sol.atoms)));
	auto& [realizable, hoa_text] = ltlsynt_out;
	if (!realizable) {
		if (partial_out) *partial_out = std::move(sol);
		return r.with_value(std::nullopt);
	}
	TAU_TRY(sol.aut, parse_hoa(hoa_text));
	TAU_TRY_VOID(gate_counter_props<node>(sol));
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

// @p fm with each negated comparison that can read outside a finite trace
// written as the negation of the atomic one (`a != b` as `!(a = b)`), true
// where the atomic one is false for a missing value: every comparison that can
// read there is then atomic.
template <NodeType node>
static tref atomic_comparisons_outside_trace(tref fm) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> m;
	for (tref c : tau::get(fm).select_all([](tref n) {
		return is_negated_comparison<node>(n)
			&& reads_outside_trace<node>(n); }))
	{
		const auto& op = tau::get(c)[0];
		tref a = op.first(), b = op.second();
		// on a total order `<` is the atomic relation, so `<=` and `>=` are
		// negations of it (is_negated_comparison)
		tref atomic = nullptr;
		switch (op.value.nt) {
		case tau::bf_neq:   atomic = tau::build_bf_eq(a, b); break;
		case tau::bf_nlt:   atomic = tau::build_bf_lt(a, b); break;
		case tau::bf_ngt:   atomic = tau::build_bf_lt(b, a); break;
		case tau::bf_nlteq: atomic = tau::build_bf_lteq(a, b); break;
		case tau::bf_ngteq: atomic = tau::build_bf_lteq(b, a); break;
		case tau::bf_lteq:  atomic = tau::build_bf_lt(b, a); break;
		case tau::bf_gteq:  atomic = tau::build_bf_lt(a, b); break;
		case tau::bf_interval: {
			// a <= b <= c is !(b < a) && !(c < b)
			tref mid = op.second(), hi = op.third();
			m[c] = tau::build_wff_and(
				tau::build_wff_neg(tau::build_bf_lt(mid, a)),
				tau::build_wff_neg(tau::build_bf_lt(hi, mid)));
			continue;
		}
		default: continue;
		}
		m[c] = tau::build_wff_neg(atomic);
	}
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

template <NodeType node>
result<std::optional<ltl_aba_solution<node>>>
solve_ltl_aba(tref fm, ltl_aba_solution<node>* partial_out, bool* deferred)
{
	using tau = tree<node>;
	result<std::optional<ltl_aba_solution<node>>> r;
	shared_comparisons_scope<node> own_comparisons;
	LOG_TRACE << "solve_ltl_aba/fm: " << LOG_FM(fm);
	// Its atoms and skeleton read no data quantifier over time of finitely
	// many values: such a quantifier is its expansion
	// (eliminate_quantifiers_over_time), whoever calls.
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));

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
	if (tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::io_var)
			&& get_var_name<node>(n) == ltl_alive_stream; }))
	{
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		use_hooks_guard<node> hooks_off(false);
		fm = tau::build_wff_and(fm, tau::build_wff_always(tau::build_bf_eq(
			build_out_var_at_t<node>(build_var_name<node>(
				ltl_alive_stream), type),
			build_bf_t_type<node>(type))));
	}
	// every comparison the skeleton and the latches read is atomic, and they
	// read it strongly
	if (ltl_finite_decision) fm = atomic_comparisons_outside_trace<node>(
		guards_over_one<node>(fm));
	TAU_TRY(fm, hold_fixed_steps_beside_relative<node>(fm));
	TAU_TRY(fm, merge_complementary_atoms<node>(fm));
	sol.atoms = extract_data_atoms<node>(fm);

	// Split into maximal top-level conjuncts and pick out the ones whose
	// atoms are all positional (max-position hoisting); the positional
	// atoms of the others get a latch instead (see the function doc).
	trefs latch_atoms;
	std::vector<tref> hoist_conjuncts = collect_hoist_conjuncts<node>(fm,
		sol.atoms, latch_atoms);
	std::vector<int_t> hoist_starts;
	for (tref c : hoist_conjuncts)
		hoist_starts.push_back(clause_start_of<node>(fm, c));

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

	// Past operators (S, T) require the ppLTLTT temporal tester encoding.
	const bool has_past = has_past_operators<node>(fm);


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
		auto [system_testers, environment_testers] =
			split_past_testers(testers);
		append_tester_constraints(sol.skeleton, system_testers);
		for (const auto& t : system_testers)
			sol.output_props.push_back(t.state_var);
		append_step_guard_drivers<node>(sol, skeleton_step_guards<node>(fm));
		define_environment_testers(environment_testers, sol.input_props,
			{ &sol.skeleton });
		// what ltlsynt is given stays with the caller when it gives no
		// verdict (the trace of `ltl` shows it)
		if (partial_out) *partial_out = sol;
		TAU_TRY(auto ltlsynt_out, call_ltlsynt(sol.skeleton,
			sol.input_props, sol.output_props));
		auto& [real, hoa] = ltlsynt_out;
		if (!real) {
			if (partial_out) *partial_out = sol;
			return r.with_value(std::nullopt);
		}
		TAU_TRY(sol.aut, parse_hoa(hoa));
		return r.with_value(std::move(sol));
	}

	LOG_DEBUG << "Data atoms abstracted as propositions: "
		<< LOG_VAL(sol.atoms);

	// Classify atoms as input (only i* vars) or output (has o* var).
	for (auto& [f, name] : sol.atoms) {
		if (is_pure_input_atom<node>(f))
			sol.input_props.push_back(name);
		else
			sol.output_props.push_back(name);
	}

	// Hoist each all-positional conjunct: rewrite it to a lookback formula
	// guarded by the step counter reaching its own k_max, before the
	// skeleton walk -- see apply_step_counter_encoding's doc comment. A
	// no-op (returns "") when the formula has no positional atoms.
	std::vector<std::pair<tref, std::string>> latched;
	TAU_TRY(std::string step_counter_extra, apply_step_counter_encoding<node>(
		hoist_conjuncts, hoist_starts, latch_atoms, latched, sol.atoms,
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
	// The warm-up variants of the data subformulas (guarded_proposition)
	// join the propositions as the walk adds them.
	std::vector<std::pair<tref, std::string>> added;
	std::optional<result<std::pair<std::string,
		std::vector<past_temporal_tester>>>> walked;
	{
		struct added_scope {
			added_scope(std::vector<std::pair<tref, std::string>>* a,
				std::vector<std::pair<tref, std::string>>* l)
			{
				skeleton_added_props<node> = a;
				skeleton_latched_atoms<node> = l;
			}
			~added_scope() {
				skeleton_added_props<node> = nullptr;
				skeleton_latched_atoms<node> = nullptr;
			}
		} scope(&added, &latched);
		walked.emplace(ltl_skeleton_with_testers<node>(fm_for_skeleton,
			sol.atoms));
	}
	TAU_TRY(auto skel_and_testers, std::move(*walked));
	auto& [skel, testers] = skel_and_testers;
	for (auto& [f, name] : added) {
		(is_pure_input_atom<node>(f) ? sol.input_props
			: sol.output_props).push_back(name);
		sol.atoms.emplace_back(f, name);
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
	std::string game_skeleton = sol.skeleton;

	// Cross-step shift-chain constraints: tie shifted instances of the same
	// signal together (e.g. o1[t]=1 and o1[t-1]!=1) before the consistency
	// pass, which folds the resulting input-only assumptions into its own
	// wrap so both sets combine behind a single implication.
	std::string shift_chain_input_assumptions;
	if (ltl_input_twins)
		add_input_twins<node>(sol.atoms, sol.input_props);
	TAU_TRY_VOID(add_shift_chain_constraints<node>(sol.atoms, sol.skeleton,
		shift_chain_input_assumptions, &sol.shift_chain_constraints));

	TAU_TRY_VOID(add_consistency_constraints<node>(sol.atoms, sol.skeleton,
		&sol.consistency_constraints, has_past /*polarity_complete*/,
		std::move(shift_chain_input_assumptions)));
	if (ltl_observed_abstraction)
		add_present_twins<node>(sol.atoms, sol.output_props, sol.skeleton);
	const size_t constraints_end = sol.skeleton.size();

	// Append DFA tester constraints and register state variables as outputs.
	auto [system_testers, environment_testers] = split_past_testers(testers);
	append_tester_constraints(sol.skeleton, system_testers);
	for (const auto& t : system_testers)
		sol.output_props.push_back(t.state_var);
	append_step_guard_drivers<node>(sol, skeleton_step_guards<node>(fm_for_skeleton));
	if (!ltl_observed_abstraction)
		sol.game_skeleton = game_skeleton
			+ sol.skeleton.substr(constraints_end);
	define_environment_testers(environment_testers, sol.input_props,
		{ &sol.skeleton, &sol.game_skeleton });

	LOG_DEBUG << "LTL skeleton (with consistency, shift-chain and "
		<< testers.size() << " past-operator tester constraints): "
		<< sol.skeleton;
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
	TAU_TRY(auto solved, synthesize_ltl_aba<node>(a.built, &a.built));
	a.solved = std::move(solved);
	return r.with_value();
}

// Whether the line that says the abstraction set its attempt aside is shown
// beside the verdicts (`output`). Not once a bitvector question of the
// command has gone unanswered, at its time limit or with its process
// (time_budget_exhausted): the command answers with that (with_budget), and
// keeps the UNKNOWN errors of what the missing answer left undecided out of
// its print, as it cannot keep a line already shown.
//
// The line names a candidate, never UNKNOWN: it is printed as the attempt
// ends, before a later route (the data game played again, another part of
// a conjunction, satisfiability) may decide the formula, and a printed line
// cannot be taken back. The UNKNOWN, when nothing decides, is the error of
// the command, which says why.
inline bool shows_undecided_line(bool output) {
	return output && time_budget_exhausted().empty();
}

// The oracle part of the realizability check, shared with execution: checks
// every edge of sol's strategy against the ABA (and the window oracle for
// relations spanning several steps), blocks an infeasible edge and
// re-synthesizes, until a strategy passes (true, sol holds it) or ltlsynt
// finds none (false). An error is undecided. `lost`, when non-null, is set
// when the strategy loses against the data and no path can be blocked
// (see refine_or_observe).
template <NodeType node>
result<bool> refine_ltl_aba_solution(ltl_aba_solution<node>& sol,
	bool output, bool* lost = nullptr)
{
	result<bool> r;
	// Called where a call gave no verdict: its error, already in r, says
	// why.
	auto backend_failed = [&]() -> result<bool> {
		return pass_on_no_verdict(r);
	};

	// Trivially realizable: no states produced. parse_hoa refuses a
	// strategy with fewer than one state (LA-8), so only a solution built
	// without an automaton reaches this branch.
	if (sol.aut.num_states == 0) {
		if (output) LOG_INFO << "[ltl_aba] REALIZABLE";
		return r.with_value(true);
	}

	// Purely propositional (no data atoms) — ltlsynt verdict is final.
	if (sol.atoms.empty()) {
		if (output) LOG_INFO << "[ltl_aba] REALIZABLE (propositional)";
		return r.with_value(true);
	}

	LOG_DEBUG << "Checking each edge of the " << sol.aut.num_states
		<< "-state strategy against the ABA over " << sol.atoms.size()
		<< " data atoms";

	// ABA oracle: verify each strategy transition guard is ABA-feasible.
	// ABA inconsistency between proposition pairs has already been handled
	// by the consistency constraints added to the skeleton (see solve_ltl_aba).
	// Here we only check individual guards via existential satisfiability.
	//
	// A rejection means only THIS strategy is bad, not that none exists:
	// block the edge's infeasible atom combinations as system-side
	// conjuncts (sound -- the ABA rules them out) and re-synthesize, bounded.
	auto check_edges = [&]() -> std::optional<std::pair<size_t, size_t>> {
		for (size_t s = 0; s < sol.aut.edges.size(); ++s)
			for (size_t ei = 0; ei < sol.aut.edges[s].size(); ++ei) {
				auto& e = sol.aut.edges[s][ei];
				auto feas_r = guard_is_aba_feasible<node>(
				        e.guard_label, sol.aut.aps, sol.atoms);
				bool feasible = feas_r.has_value() && feas_r.value();
				r.append(std::move(feas_r).report());
				if (!feasible) return std::make_pair(s, ei);
			}
		return std::nullopt;
	};

	// r carries an UNKNOWN-branded error, not a value -- undecided must
	// never be read as a false verdict, nor be printed as an empty report.
	auto undecided = [&](const char* why) {
		if (shows_undecided_line(output))
			LOG_INFO << "[ltl_aba] candidate set aside: " << why;
		return r.with_error(code::solver_error, std::string("UNKNOWN: ")
			+ why + "; realizability could not be decided");
	};

	auto realizable_now = [&]() {
		if (output) LOG_INFO << "[ltl_aba] REALIZABLE";
		return r.with_value(true);
	};

	// Each round blocks one infeasible edge and re-runs ltlsynt, a child
	// that stops at the limits of the command; the loop also ends when a
	// round adds no new clause. No count of rounds ends it.
	for (size_t round = 0; ; ++round) {
		std::vector<std::string> clauses;
		if (auto rejected = check_edges()) {
			auto& e = sol.aut.edges[rejected->first][rejected->second];
			LOG_DEBUG << "Refinement round " << round << ": edge "
				<< rejected->first << " -> " << e.dst << " has a guard the "
				"ABA refuses: " << e.guard_label;
			TAU_TRY(auto products, guard_infeasible_products<node>(
					e.guard_label, sol.aut.aps, sol.atoms));
			for (auto& product : products)
				if (!product.empty())
					clauses.push_back("G(!(" + product_clause_text(product) + "))");
		} else {
			// Single edges all pass; a relation spanning >= 3 consecutive
			// steps is invisible to the per-edge check, so ask the window
			// oracle, then play the strategy against the data.
			int_t W = 1 + max_atom_lookback<node>(sol.atoms);
			if (W > 1) {
				LOG_DEBUG << "Refinement round " << round << ": every edge "
					"is feasible, checking windows of " << W << " steps";
				TAU_TRY(auto wres, window_infeasible_paths<node>(sol, W));
				clauses = std::move(wres.blocking_clauses);
			}
			if (clauses.empty()) {
				size_t rounds = 0;
				TAU_TRY(auto dverdict, strategy_wins_on_data<node>(sol,
					rounds));
				LOG_DEBUG << "Strategy played against the data: "
					<< (dverdict == strategy_data_verdict::wins ? "wins"
					: dverdict == strategy_data_verdict::loses ? "loses"
					: "undecided");
				switch (dverdict)
				{
				case strategy_data_verdict::wins:
					return realizable_now();
				case strategy_data_verdict::undecided:
					return undecided("the strategy could not be "
						"checked against the data");
				case strategy_data_verdict::loses:
					break;
				}
				// A losing strategy may take a path no data realizes
				// that is longer than W; such a path is blocked like
				// any other. A path the data realizes only when the
				// system picks what the environment picks gives no
				// clause, and the verdict stays open.
				for (int_t w = W + 1; clauses.empty()
					&& w <= W + (int_t)rounds + 1; ++w)
				{
					TAU_TRY(auto wres, window_infeasible_paths<node>(sol, w));
					clauses = std::move(wres.blocking_clauses);
				}
				if (clauses.empty() && sol.observed) {
					TAU_TRY(auto obs, add_forceability_observations<node>(sol));
					clauses = std::move(obs);
				}
				if (clauses.empty()) {
					// refine_or_observe solves again with observations:
					// this attempt is a candidate, not the verdict
					if (lost) {
						*lost = true;
						if (output) LOG_INFO << "[ltl_aba] the strategy "
							"loses against the data and no blocking clause "
							"was found; solving again with observations";
						return r.with_error(code::solver_error,
							"the strategy loses against the data and no "
							"blocking clause was found");
					}
					return undecided("the strategy loses against the "
						"data and no blocking clause was found");
				}
			}
		}

		// A route that keeps no skeleton cannot synthesize again with the
		// edge blocked: its formula and outputs are gone.
		if (sol.skeleton.empty())
			return undecided("the strategy takes a step the data "
				"refuses, and its route keeps no skeleton to "
				"synthesize again from");
		bool added_new = false;
		for (auto& clause : clauses) {
			if (sol.skeleton.find(clause) != std::string::npos) continue;
			sol.skeleton += " && " + clause;
			sol.consistency_constraints.push_back(clause);
			added_new = true;
		}
		if (!added_new) return undecided("the blocking clauses repeat");
		LOG_DEBUG << "Re-synthesising with the blocking clauses: "
			<< LOG_VAL(clauses);

		auto ltlsynt_opt = r.merge_take(call_ltlsynt(sol.skeleton,
			sol.input_props, sol.output_props,
			ltlsynt_legend_of<node>(sol.atoms)));
		if (!ltlsynt_opt) return backend_failed();
		auto& [ok, hoa] = *ltlsynt_opt;
		if (!ok) {
			if (sol.observation_props.empty()) return r.with_value(false);
			return undecided("no strategy wins once the claims the "
				"data cannot force are observed, but the observations "
				"give the environment choices the data may not allow");
		}
		auto aut_opt = r.merge_take(parse_hoa(hoa));
		if (!aut_opt) return backend_failed();
		sol.aut = std::move(*aut_opt);
		TAU_TRY_VOID(gate_counter_props<node>(sol));
	}
}

// Refines `sol`. When its strategy loses against the data and no path can
// be blocked, the formula is solved again as the observed abstraction and
// that strategy is refined, observations added as it loses; `sol` then
// holds the observed solution. The first attempt is a rejected candidate.
template <NodeType node>
result<bool> refine_or_observe(tref fm, ltl_aba_solution<node>& sol,
	bool output)
{
	using tau = tree<node>;
	result<bool> r;
	bool lost = false;
	auto first = refine_ltl_aba_solution<node>(sol, output, &lost);
	if (first.has_value() || !lost) return first;
	{
		append_rejected_candidate(r, "the strategy loses against the data; the "
			"formula is solved again with observations", tau::get(fm).to_str(),
			std::move(first).report());
	}
	std::optional<std::optional<ltl_aba_solution<node>>> second;
	{
		// restored however the solving ends: a limit of the command may
		// unwind through it
		struct observed_scope {
			bool outer = ltl_observed_abstraction;
			observed_scope() { ltl_observed_abstraction = true; }
			~observed_scope() { ltl_observed_abstraction = outer; }
			observed_scope(const observed_scope&) = delete;
			observed_scope& operator=(const observed_scope&) = delete;
		} observed;
		second = r.merge_take(solve_ltl_aba<node>(fm));
	}
	if (!second) return r;
	if (!*second) {
		if (shows_undecided_line(output))
			LOG_INFO << "[ltl_aba] candidate set aside: the strategy "
				"loses against the data and the observed abstraction has "
				"none";
		return r.with_error(code::solver_error,
			"UNKNOWN: the strategy loses against the data and the observed "
			"abstraction has none; realizability could not be decided");
	}
	auto& observed = **second;
	observed.observed = true;
	auto refined = r.merge_take(
		refine_ltl_aba_solution<node>(observed, output));
	if (!refined) return r;
	if (*refined) sol = std::move(observed);
	return r.with_value(*refined);
}

// Whether every input atom reads a single step. The environment of the
// abstraction sets an input prop at the step that reads it; props of
// different steps are tied only by the shift chains, and one reading a past
// step is tied to the step it reads only through its present-time twin
// (add_input_twins). With single-step atoms and their twins, each step's
// input props are one valuation the data of that step can take.
template <NodeType node>
static bool input_atoms_read_one_step(
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	for (auto& [atom, _] : atoms)
		if (is_pure_input_atom<node>(atom)
			&& (atom_is_positional<node>(atom)
				|| !atom_uniform_shift<node>(atom)))
					return false;
	return true;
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
// false, both proven by the oracle that checks the moves of a strategy
// (aba_existential_feasibility). The stream ranges over the values it can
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
		report rep = std::move(checked).report();
		rep.demote_errors_to_warnings();
		r.append(std::move(rep));
		return yes;
	};
	return proven(atom) && proven(tau::build_wff_neg(atom));
}

// Whether the abstraction of `s` is exact: its atoms are independent
// propositions, each testing a stream of its own (independent_atom_stream)
// and taking both truth values over it (atom_takes_both_values), and its
// skeleton has no consistency, shift, observation, step-guard or counter
// constraint. Every valuation of the props is then the image of some data,
// step by step, so the verdict of ltlsynt on the props, realizable or not,
// is the verdict on the data. The consistency constraints do not stand in
// for the second condition: for an output atom they test only whether it
// can be true, so a strategy may still need a false value of an atom that
// is always true.
template <NodeType node, typename R>
static bool abstraction_is_exact(const ltl_aba_solution<node>& s, R& r) {
	if (s.atoms.empty() || !s.consistency_constraints.empty()
		|| !s.shift_chain_constraints.empty()
		|| !s.observation_props.empty() || !s.step_guard_ks.empty()
		|| !s.counter_bits.empty() || !s.counter_gated_props.empty()
		|| s.observed || s.data_game || s.counter_highest_initial_pos >= 0)
			return false;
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
		TAU_TRY(const fixpoint_verdict fv,
			fixpoint_route_realizable<node>(part, start_time, 0, output));
		if (fv != fixpoint_verdict::not_taken) {
			unrealizable = fv == fixpoint_verdict::unrealizable;
			if (unrealizable) break;
			continue;
		}
		auto v = is_ltl_aba_realizable<node>(part, start_time, output);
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

// Readies @p rep, the report of a data game that could not be built, to be
// kept as a rejected candidate before the abstraction is asked: what it
// found missing is hidden, since the abstraction needs ltlsynt as well and
// says so itself. Returns whether the game fails on formula regions too:
// its ltlsynt games give no arena, ltlsynt printed no game tau reads, or a
// tool it needs is missing.
static inline bool set_aside_unbuilt_data_game(const report& rep) {
	const bool unbuildable = data_game_gave_no_arena(rep)
		|| ltlsynt_gave_no_game(rep)
		|| missing_configuration(rep).has_value();
	hide_replaced_route_configuration(rep);
	return unbuildable;
}

// is_ltl_aba_realizable, with the past testers as they stand; with @p split
// false, of @p fm as one game; with @p fixpoints false, a safety formula by
// the game, not by the Tau fixpoints.
template <NodeType node>
result<bool> decide_ltl_aba_realizable(tref fm, int_t start_time,
	bool output, bool split = true, bool fixpoints = true)
{
	using tau = tree<node>;
	result<bool> r;
	LOG_TRACE << "is_ltl_aba_realizable/fm: " << LOG_FM(fm);
	ltl_semantics_scope semantics;

	// This function is called directly by api::realizable as well as by
	// is_tau_formula_sat. Called where a call gave no verdict: its error,
	// already in r, says why, and goes to every caller as it is.
	auto backend_failed = [&]() -> result<bool> {
		return pass_on_no_verdict(r);
	};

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
	if (split && !ltl_compositional_part && !ltl_finite_decision
		&& realizability_has_game_operators<node>(fm))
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
			const bool verdict = first.value();
			r.merge(std::move(first));
			return r.with_value(verdict);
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
		auto verdict = r.merge_take(std::move(second));
		if (!verdict) return r;
		if (!parts_first) count_ltl_route("parts");
		return r.with_value(*verdict);
	}

	// Safety fast-path: if the formula has no full-LTL operators AND
	// no Boolean combinations of models, it is a pure G/safety formula
	// the safety pipeline can decide on its own.  In that case the
	// entire six-phase LTL pipeline (data-atom extraction →
	// propositional skeleton → ltlsynt subprocess → HOA parse → ABA
	// oracle on every transition) reduces to a single
	// is_tau_formula_sat call.  Skipping ltlsynt (5–50 ms per call) on
	// pure safety specs is the largest single per-call win on the
	// synthesis hot path.
	//
	// The Boolean-combs-of-models guard is what prevents an infinite
	// recursion with is_tau_formula_sat: that function routes formulas
	// like `(G A) || (G B)` here precisely because it can't handle
	// them itself.  Without the guard, this fast-path would route back.
	auto no_bool_combs = [&] {
		auto nbc = has_no_boolean_combs_of_models<node>(fm);
		if (nbc.has_value()) {
			bool v = nbc.value();
			r.merge(std::move(nbc));
			return v;
		}
		// the six-phase pipeline is the fallback: a rejected candidate
		append_rejected_candidate(r, "the formula could not be checked for "
			"Boolean combinations of models", TAU_TO_STR(fm),
			std::move(nbc).report());
		return false;
	};
	// over finite traces a safety formula is a game too: the system may
	// end the trace at any step
	// `ltl-safety-route game`: the game decides a safety formula first, and
	// the Tau fixpoints below only what it leaves open (a part without
	// streams the skeleton has no proposition for). Each decides
	// realizability, so they agree where both decide. A limit that stopped
	// the game is the answer, as it would stop the fixpoints too.
	if (fixpoints && ltl_safety_by_game() && !ltl_finite_decision
		&& !realizability_has_game_operators<node>(fm))
	{
		auto game = decide_ltl_aba_realizable<node>(fm, start_time,
			output, split, false);
		if (game.has_value() || !time_budget_exhausted().empty()) {
			auto verdict = r.merge_take(std::move(game));
			if (!verdict) return r;
			return r.with_value(*verdict);
		}
		append_rejected_candidate(r, "ltl-safety-route game: the game "
			"gave no verdict; the Tau fixpoints decide the safety formula",
			TAU_TO_STR(fm), std::move(game).report());
	}
	if (fixpoints && !ltl_finite_decision
		&& !realizability_has_game_operators<node>(fm) && no_bool_combs()) {
		LOG_DEBUG << "Safety formula (no full-LTL operator, no Boolean "
			"combination of models): decided by the Tau fixpoints";
		// A part of a split conjunction starts at the lookback its
		// anchor reads (ltl_output_groups), a tautology the Tau fixpoints
		// fold before they read the lookback: the part would start at
		// its own lookback, and a time constraint or a fixed step in it
		// be asked too early. Its warm-up is pinned as that of a written
		// formula is.
		auto by_fixpoints = [&]() -> result<bool> {
			result<bool> s;
			tref decided = fm;
			if (ltl_compositional_part) {
				auto pinned = s.merge_take(
					pin_written_warm_ups<node>(fm));
				if (!pinned) return pass_on_no_verdict(s);
				decided = *pinned;
			}
			auto sat = s.merge_take(is_tau_formula_sat<node>(decided,
				start_time, output));
			if (!sat) return pass_on_no_verdict(s);
			return s.with_value(*sat);
		};
		const size_t held = env_counter_strategies_held();
		auto safety = by_fixpoints();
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
			return backend_failed();
		}
		LOG_DEBUG << "The Tau fixpoints gave no verdict: deciding the "
			"safety formula by the game";
		auto game = decide_ltl_aba_realizable<node>(fm, start_time,
			output, split, false);
		// the game answers what the fixpoints left open: their UNKNOWN is
		// no answer beside its verdict
		report tried = std::move(safety).report();
		if (game.has_value()) hide_superseded_unknowns(tried);
		append_rejected_candidate(r, "the Tau fixpoints gave no verdict; "
			"the game decides the safety formula", TAU_TO_STR(fm),
			std::move(tried));
		auto verdict = r.merge_take(std::move(game));
		if (!verdict) return r;
		return r.with_value(*verdict);
	}

	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	auto unrealizable = [&](const char* how) {
		// The abstractions read a comparison of an input with a constant
		// as the environment's proposition, set step by step: their loss
		// is no proof when the system chooses the constant. Only the data
		// game, which keeps the constant one symbol, refutes such a
		// formula (on_data returns its verdict itself).
		if (reads_constant<node>(fm)) {
			if (shows_undecided_line(output))
				LOG_INFO << "[ltl_aba] candidate set aside: no winning "
					"strategy (" << how << "), but the formula reads an "
					"uninterpreted constant the abstraction does not hold "
					"at one value";
			return r.with_error(code::solver_error, std::string(
				"UNKNOWN: the abstraction has no winning strategy, but it "
				"lets the environment set a comparison with an "
				"uninterpreted constant step by step, and the data game "
				"did not decide; realizability could not be decided"));
		}
		if (auto why = ltl_verdict_unknown_cause()) {
			if (ltl_verdict_undecided) take_undecided_checks(r);
			if (shows_undecided_line(output))
				LOG_INFO << "[ltl_aba] candidate set aside: no winning "
					"strategy (" << how << "), but " << *why;
			return r.with_error(code::solver_error,
				ltl_verdict_unknown_message(*why));
		}
		if (output) LOG_INFO << "[ltl_aba] UNREALIZABLE (" << how << ")";
		return r.with_value(false);
	};

	auto abstraction_opt = [&] {
		auto sc = r.open("ltl_abstraction");
		return r.merge_take(abstract_ltl_aba<node>(fm));
	}();
	// a refused shape is an error that names its cause
	if (!abstraction_opt) return backend_failed();
	auto& abstraction = *abstraction_opt;
	// The report of an ltlsynt call of the abstraction that failed before
	// the data game (the exact abstraction below): the game is played, and
	// the abstraction then fails with this report, its call not made again.
	std::optional<report> unsynthesized;
	auto synthesized = [&](bool hold_failure = false) -> bool {
		if (unsynthesized) {
			auto sc = r.open("ltl_abstraction");
			r.append(std::move(*unsynthesized));
			unsynthesized.reset();
			return false;
		}
		auto made = synthesize_abstraction<node>(abstraction);
		if (hold_failure && !made.has_value()) {
			unsynthesized = std::move(made).report();
			return false;
		}
		auto sc = r.open("ltl_abstraction");
		if (!r.merge_ok(std::move(made))) return false;
		LOG_DEBUG << "Abstraction solved, winning strategy found: "
			<< LOG_VAL(abstraction.solved->has_value());
		return true;
	};

	// Over independent propositions the abstraction is exact, and its
	// verdict needs no data game, whose regions grow with every atom: a
	// conjunction of n response properties G(a -> F b) took seconds from
	// n = 6 on, minutes from n = 7, all of it in the data game. Where its
	// ltlsynt call fails, the data game decides as for any other formula.
	if (abstraction_is_exact<node>(abstraction.shape(), r)
		&& synthesized(true))
	{
		count_ltl_route("exact abstraction");
		if (!*abstraction.solved)
			return unrealizable("independent propositions");
		if (output) LOG_INFO << "[ltl_aba] REALIZABLE (independent "
			"propositions)";
		return r.with_value(true);
	}

	// The data game decides exactly, on codes and then on formulas, whose
	// quantifier elimination can be slow. The abstraction decides only
	// what it leaves open. With `codes_only`, the codes alone, built again
	// at once past the bounds of the first codes; without `codes_again`,
	// formula regions that leave the game open leave those codes to a
	// later call, after the abstraction (solve_data_game_once).
	bool unbuilt = false, undecided = false;
	// The nodes of r that hold a data game that could not be built, as
	// on codes when a normalization it asks cannot decide a constant the
	// game cannot read: a later game or the abstraction may still decide,
	// and the UNKNOWN that closed the failed game is then no answer
	// beside that verdict.
	std::vector<std::pair<size_t, size_t>> unbuilt_tries;
	auto hide_unbuilt_tries = [&](const report& rep) {
		for (auto [from, to] : unbuilt_tries)
			hide_superseded_unknowns(rep, from, to);
		unbuilt_tries.clear();
	};
	auto on_data = [&](bool formulas, bool codes_only = false,
		bool codes_again = false) -> std::optional<bool>
	{
		undecided = false;
		const auto& s = abstraction.shape();
		if (s.game_skeleton.empty()) return std::nullopt;
		auto sc = r.open("data_game");
		auto game = solve_data_game<node>(s.game_skeleton, s.atoms,
			s.input_props, s.output_props, formulas, nullptr, nullptr,
			codes_only, codes_again);
		if (!game.has_value()) {
			report tried = std::move(game).report();
			unbuilt = set_aside_unbuilt_data_game(tried);
			const size_t from = r.report().nodes().size();
			append_rejected_candidate(r, "the data game could not be built",
				tau::get(fm).to_str(), std::move(tried));
			unbuilt_tries.emplace_back(from, r.report().nodes().size());
			return std::nullopt;
		}
		if (game.value() == data_game_verdict::undecided) {
			undecided = true;
			r.merge(std::move(game));
			return std::nullopt;
		}
		const bool wins = game.value() == data_game_verdict::realizable;
		hide_unbuilt_tries(r.report());
		r.merge(std::move(game));
		// The game keeps the strategy of the system alone: a loss names
		// no strategy of the environment, and what an ltlsynt call on the
		// abstraction left before it is no counter-strategy on the data.
		if (!wins) report_env_counter_strategy(r.report(), false,
			"the verdict rests on the data game, which builds a strategy "
			"for the system only, none for the environment");
		count_ltl_route(formulas ? "data game on formulas"
			: "data game on codes");
		if (output) LOG_INFO << "[ltl_aba] " << (wins
			? "REALIZABLE" : "UNREALIZABLE") << " (data game)";
		return wins;
	};

	// The default abstraction without a winning strategy proves nothing:
	// its consistency constraints quantify the inputs universally and so
	// can forbid the system a combination the environment's data makes
	// true. The observed abstraction, whose constraints forbid only
	// combinations no data satisfies, over-approximates the system when
	// every input atom reads a single step: a winning strategy on the
	// data, played on data chosen to match the input props, gives the
	// props a play that abstraction allows. Its UNREALIZABLE, refined by
	// clauses that also block only what no data realizes, is a proof.
	auto unrealizable_on_sound_abstraction = [&](const char* how,
		const ltl_aba_solution<node>& s) -> result<bool>
	{
		if (!input_atoms_read_one_step<node>(s.atoms)) {
			if (shows_undecided_line(output))
				LOG_INFO << "[ltl_aba] candidate set aside: no winning "
					"strategy (" << how << "), but an input atom reads "
					"several steps";
			return r.with_error(code::solver_error, std::string(
				"UNKNOWN: the abstraction has no winning strategy, but "
				"an input atom reading several steps lets its "
				"environment choose what the data has fixed; "
				"realizability could not be decided"));
		}
		// the refinement solves again, and its UNREALIZABLE is a proof
		// only on the same abstraction: both flags hold throughout
		struct sound_flags {
			bool observed = ltl_observed_abstraction;
			bool twins = ltl_input_twins;
			sound_flags() { ltl_observed_abstraction = ltl_input_twins = true; }
			~sound_flags() {
				ltl_observed_abstraction = observed;
				ltl_input_twins = twins;
			}
		} flags;
		auto sound = r.merge_take(solve_ltl_aba<node>(fm));
		if (!sound) return backend_failed();
		if (!*sound) return unrealizable(how);
		(*sound)->observed = true;
		auto refined = r.merge_take(
			refine_or_observe<node>(fm, **sound, output));
		if (!refined) return std::move(r);
		if (*refined) return r.with_value(true);
		return unrealizable(how);
	};

	// An atom that reads a constant takes a code of the BDD only as a
	// class code with conditions on the constants (class_code); otherwise
	// such a formula is played on formula regions at once, which decide it
	// for every value of its constants.
	const bool constants = reads_constant<node>(fm);
	// Under a time or memory limit of the command, a game asked before the
	// abstraction plays on half of what is left of each (limits_share), and
	// the abstraction keeps the rest, so a game that outgrows the limits
	// leaves the abstraction room to decide. A game stopped at its share gives
	// no verdict, and is played again, on all that is left, where the
	// abstraction leaves the formula open. So is a game on formulas left
	// undecided under its share, since a cap that reads the memory left
	// (limits_memory_left) gives up there without a stop. A stop at a limit
	// of the command ends the command.
	bool share_stopped = false, replay_decided = false;
	auto on_data_shared = [&](bool formulas) -> std::optional<bool> {
		if (!limits_bound()) return on_data(formulas);
		std::optional<bool> v;
		limits_share share(50);
		try { v = on_data(formulas); } catch (const limit_reached&) {}
		const bool stopped = share.end();
		check_limits();
		if (v || !(stopped || (formulas && undecided))) return v;
		share_stopped = true;
		// what the stopped game computed may sit in any cache
		tau::clear_caches();
		LOG_DEBUG << "The data game stopped at its share of the limits: "
			"the abstraction is asked first";
		return std::nullopt;
	};
	auto by_data = on_data_shared(constants);
	if (!by_data && !constants && !unbuilt && !share_stopped)
		by_data = on_data_shared(true);
	if (by_data) {
		// The game decides on its own: ltlsynt gives it the game arena
		// alone, which tau solves, and the self-check plays the strategy
		// tau builds from it. So with ltl-verify-strategy on, a refusal of
		// the exact abstraction because every strategy of ltlsynt failed
		// the check (call_ltlsynt) is no refusal of the formula, and is
		// kept out of every print: its warning that names the rejected
		// constructions stays.
		if (unsynthesized) {
			ltlsynt_strategy_refusals_hidden(*unsynthesized);
			append_rejected_candidate(r, "the abstraction gave no "
				"verdict", tau::get(fm).to_str(),
				std::move(*unsynthesized));
		}
		hide_unbuilt_tries(r.report());
		return r.with_value(*by_data);
	}

	// Where the abstraction gives no verdict: the game the share stopped,
	// on formulas and then on the codes built again past the bounds of the
	// first codes, or else those codes alone, which can take long and so
	// come last. A game that could not be built is not played again.
	auto replayed = [&]() -> std::optional<bool> {
		std::optional<bool> v;
		if (share_stopped) {
			share_stopped = false;
			v = on_data(true, false, true);
		} else if (!unbuilt) v = on_data(false, true);
		else return std::nullopt;
		replay_decided = v.has_value();
		return v;
	};
	auto by_abstraction = [&]() -> result<bool> {
		if (!synthesized()) return backend_failed();
		if (!*abstraction.solved) {
			// a formula with no data atom has no game skeleton, and
			// ltlsynt decides its skeleton exactly
			if (abstraction.built.game_skeleton.empty())
				return unrealizable("propositional");
			if (auto v = replayed()) return r.with_value(*v);
			return unrealizable_on_sound_abstraction("propositional",
				abstraction.built);
		}
		const ltl_aba_solution<node> before = **abstraction.solved;
		auto refining = refine_or_observe<node>(fm, **abstraction.solved,
			output);
		if (!refining.has_value() || !refining.value())
			if (auto v = replayed()) {
				// the game answers what the refinement left open: the
				// UNKNOWN that closed it is no answer beside its verdict
				report tried = std::move(refining).report();
				hide_superseded_unknowns(tried);
				append_rejected_candidate(r, "the abstraction gave no "
					"verdict the data confirms", tau::get(fm).to_str(),
					std::move(tried));
				return r.with_value(*v);
			}
		auto refined = r.merge_take(std::move(refining));
		if (!refined) return std::move(r);
		if (!*refined)
			return unrealizable_on_sound_abstraction("ABA-refined", before);
		return r.with_value(true);
	};
	// counted where the data game was asked: the abstraction of a formula
	// with no data atom, or of a route with no game, is its own verdict
	const bool after_game = !abstraction.shape().game_skeleton.empty();
	auto verdict = by_abstraction();
	// verdict holds the nodes of r, in their order
	if (verdict.has_value()) hide_unbuilt_tries(verdict.report());
	if (after_game && verdict.has_value() && !replay_decided) {
		count_ltl_route("abstraction");
		verdict.report().count("ltl_abstraction_decided", (size_t) 1);
	}
	return verdict;
}

// Whether @p fm has a past operator whose operands read the future
// (past_operands_read_ahead), in a formula that reads an input: owned by
// the system, its tester must predict that input, so a loss of that game
// proves nothing, and is_ltl_aba_realizable decides it with the tester
// hidden from the system.
template <NodeType node>
bool past_testers_predict_inputs(tref fm) {
	using tau = tree<node>;
	const auto& f = tau::get(fm);
	return f.find_top([](tref n) {
			const auto& t = tau::get(n);
			return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
				&& past_operands_read_ahead<node>(t[0]); })
		&& f.find_top([](tref n) { return io_var_direction<node>(n) == 1; });
}

/** @internal @copydoc ltlsynt_verdict_beside @endinternal */
template <NodeType node>
std::optional<bool> ltlsynt_verdict_beside(tref fm,
	const std::function<bool(const std::function<bool()>&)>& meanwhile)
{
	using tau = tree<node>;
	if (ltl_finite_decision) return std::nullopt;
	// what no exact abstraction reads (independent_atom_stream), before
	// one is built
	const trefs streams = tau::get(fm).select_top(
		is_child<node, tau::io_var>);
	if (streams.empty() || !std::ranges::all_of(streams, [](tref v) {
		return !is_io_initial<node>(v) && get_io_var_shift<node>(v) == 0; }))
			return std::nullopt;
	if (!ltlsynt_available()) return std::nullopt;
	// The settings of the abstraction end here: the work beside ltlsynt has
	// its own.
	const auto exact = [&]() -> std::optional<ltl_aba_solution<node>> {
		ltl_verdict_scope verdict_scope;
		ltl_undecided_checks_scope undecided_checks;
		const ltl_decided_formula<node> decided(fm, 0);
		if (past_testers_predict_inputs<node>(decided.fm))
			return std::nullopt;
		// what fails here says nothing about the formula: the caller goes
		// on without ltlsynt
		auto abstraction = abstract_ltl_aba<node>(decided.fm);
		if (!abstraction.has_value() || abstraction.value().solved)
			return std::nullopt;
		result<bool> checks;
		if (!abstraction_is_exact<node>(abstraction.value().shape(), checks)
			// a loss would then be no proof
			|| ltl_verdict_unknown_cause()) return std::nullopt;
		return abstraction.value().shape();
	}();
	if (!exact) return std::nullopt;
	LOG_DEBUG << "The propositions are independent: ltlsynt is asked for the "
		"verdict beside the direct fixpoint route";
	const auto verdict = realizability(exact->skeleton, exact->input_props,
		exact->output_props, ltlsynt_options(exact->input_props), meanwhile);
	if (!verdict.has_value()) return std::nullopt;
	return verdict.value();
}

// The reads of @p fm of an output at a fixed step before step 0, each as an
// uninterpreted constant of its type, one per stream and step. A formula
// command refuses such a read; it is in the text of a Tau constant, as in an
// update, which reads the steps before the one it takes effect at. Whether
// such a constant is 0 is decided over a play that starts at step 0. The
// safety pipeline (transform_to_execution) reads o1[-1] as a value the
// system chooses before step 0, so before every input of step 0, and once:
// a lookback read is first asked at the step from which it reaches step 0
// (README "Lookback initialization"), so no other read of the formula
// reaches that step. The game reads an uninterpreted constant the same way
// (some_constants_satisfy), while its step counter and the held copies of a
// fixed step (hold_fixed_steps_beside_relative) encode steps from step 0
// on only: the held copy of o1[-1] needs the time constraint [t = -1], which
// does not parse. An input read before step 0 is read as such an output
// first (inputs_before_start_as_outputs): the past of a Tau constant is the
// system's, so the values before step 0 are all chosen once, before the play.
// With @p introduced, the constants put in are added to it, each as the
// variable of its bf.
template <NodeType node>
tref output_reads_before_start_as_constants(tref fm,
	trefs* introduced = nullptr)
{
	using tau = tree<node>;
	trefs before;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v) || get_io_time_point<node>(v) >= 0)
			continue;
		if (io_var_direction<node>(tau::get(v).first()) != 2) return fm;
		before.push_back(v);
	}
	if (before.empty()) return fm;
	// a name no constant of fm has, at any depth of its Tau constants
	const std::string text = TAU_TO_STR(fm);
	std::set<std::string> taken;
	subtree_map<node, tref> constants;
	for (tref v : before) {
		if (constants.contains(v)) continue;
		std::string name = "before_start_" + get_var_name<node>(v) + "_"
			+ std::to_string(-int64_t{ get_io_time_point<node>(v) });
		while (taken.contains(name)
			|| text.find(":" + name + ">") != std::string::npos)
				name += "_";
		taken.insert(name);
		// the variable of the constant takes the place of the variable
		// of the stream, inside the bf around it
		tref c = tau::get(tau::build_bf_uconst("", name,
			tau::get(v).get_ba_type())).first();
		constants.emplace(v, c);
		if (introduced) introduced->push_back(c);
	}
	tref out = rewriter::replace<node>(fm, constants);
	LOG_DEBUG << "Outputs read before step 0 as uninterpreted constants: "
		<< LOG_FM(out);
	return out;
}

// The condition @p w on the constants of a formula whose reads before step
// 0 are the constants @p before (output_reads_before_start_as_constants),
// read over the other constants alone: the system chooses the values
// before step 0 once, before the play, where the other constants are held
// at theirs, so the formula is won for the values of the others at which
// some values of @p before satisfy @p w. They are bound existentially, and
// the normalizer eliminates what it can; a quantifier left standing keeps
// the condition exact, as one of a game won over rigid regions can be.
// nullptr, T and F are as they are.
template <NodeType node>
static result<tref> some_values_before_start(tref w, const trefs& before) {
	using tau = tree<node>;
	result<tref> r;
	if (!w || tau::get(w).equals_T() || tau::get(w).equals_F())
		return r.with_value(w);
	data_quantifier<node> dq;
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
	int_t start_time, bool output)
{
	// A data quantifier over time of finitely many values is its expansion
	// (eliminate_quantifiers_over_time), on every route: a formula normalize
	// did not see reaches the pipeline here as written.
	{
		result<bool> refused;
		auto expanded = refused.merge_take(
			eliminate_quantifiers_over_time<node>(fm));
		if (!expanded) return refused;
		fm = *expanded;
	}
	fm = output_reads_before_start_as_constants<node>(
		inputs_before_start_as_outputs<node>(fm));
	// An uninterpreted constant stays in the formula, a free symbol of it:
	// the data game and the strategy check read their regions as functions
	// of the constants (data_game_solver, strategy_wins_on_data), so each
	// has one value for the whole play, chosen before it, and the skeleton
	// reads a comparison of constants as one rigid proposition. The
	// identities remove the past operators over future operands they cover.
	ltl_decided_formula<node> decided(fm, start_time);
	fm = decided.fm;
	const bool predicts = !ltl_past_testers_by_environment
		&& past_testers_predict_inputs<node>(fm);
	if (!predicts)
		return decide_ltl_aba_realizable<node>(fm, start_time, output);
	// its loss decides nothing, so it shows no counter-strategy: the one
	// shown, on stderr or to `explain`, is the exact decision's
	auto owned = [&] {
		ltl_witness_suppressed_scope quiet(true);
		return decide_ltl_aba_realizable<node>(fm, start_time, false);
	}();
	if (owned.has_value() && owned.value()) {
		if (output) LOG_INFO << "[ltl_aba] REALIZABLE (past over future, "
			"testers of the system)";
		return owned;
	}
	struct environment_scope {
		environment_scope() { ltl_past_testers_by_environment = true; }
		~environment_scope() { ltl_past_testers_by_environment = false; }
	} scope;
	result<bool> r;
	auto exact = r.merge_take(
		decide_ltl_aba_realizable<node>(fm, start_time, false));
	// a loss or no verdict of the system's testers proves nothing; after
	// the exact decision, whose counter-strategy is the only one shown
	append_rejected_candidate(r, "the testers as the system's, which must "
		"predict the inputs", TAU_TO_STR(fm), std::move(owned).report());
	if (!exact) return r;
	if (output) LOG_INFO << "[ltl_aba] " << (*exact ? "REALIZABLE"
		: "UNREALIZABLE") << " (past over future, testers hidden from the "
		"system)";
	return r.with_value(*exact);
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
static size_t undecided_parts(tref fm) {
	auto apart = eliminate_quantifiers_over_time<node>(fm);
	subtree_map<node, bool> found;
	if (apart.has_value()) gather_undecided_parts<node>(apart.value(), {}, {},
		found);
	return found.size();
}

// @p fm with each part that no road decides replaced by @p value, in the normal form
// a run makes its program from: with true a formula that @p fm implies, with false
// one that implies @p fm. nullptr when there is no such part, when one stands where it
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
// With the negations moved to the comparisons, @p fm is monotone in each part, at
// every step and for every value of the variables around it: the temporal operators
// and the quantifiers are. So F of the first formula is F of @p fm, T of the second
// is T, and a program of the second is one of @p fm.
//
// The two lose that a part and its negation do not hold together. Where there is no
// input the question is whether some trace meets @p fm, and on that trace the
// quantifier has a value at each step: an output of its own with this value stands
// beside the first formula, one for the quantifier and its negation. Never with an
// input: the value can depend on inputs still to come, so a program would have to
// foretell it as an output, and would know them too early from an input.
//
// With @p moves the value of a quantifier is a player's first move too: a stream of
// its own at step 0, which leaves the scope without the quantifier. Wherever it stands,
// `ex x S(x)` holds where S(o[0]) does, so the second formula says S(o[0]) or the scope
// with its parts false; and where `all x S(x)` holds so does S(i[0]), for an input that
// can be any value, so the first formula says that as well. A program that sees the
// input can follow it, as in `all x ((G (o[t] = x)) ^^ G (p[t] = x))`, which holds for the
// values that o and p keep and for no third one. So with @p moves above 1 it says S for
// several inputs, one more than there are comparisons with x. Without inputs a program
// plays one trace, and knows the x that this trace has for an `ex x S(x)` outside every
// temporal operator. There the first formula says S(o[0]) as well, and the quantifier is
// decided whole. With an input it is not: x may depend on inputs still to come, so where
// S(o[0]) has no program, `ex x S(x)` can have one.
//
// A replaced comparison leaves `x = x`, or its negation, on its deepest read, so that
// each statement keeps the step it is asked from (pin_written_warm_ups). A past
// operator is monotone in its operands as well. Over infinite traces an operand that
// reads back starts for itself, so a part below one that does is not replaced. A
// program that reads the update stream or its own text plays @p fm, not a formula
// that implies it: an update revises what was written.
//
// undecided_question_work: what a question of these two is worth to the direct route
// (fixpoint_route_verdict_within)
inline constexpr size_t undecided_question_work = size_t{ 1 } << 17;
template <NodeType node>
static tref with_undecided_parts_as(tref fm, bool value, size_t moves) {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	auto over_time = [](tref n) { return is_quantifier_over_time<node>(n); };
	{
		auto apart = eliminate_quantifiers_over_time<node>(fm);
		if (!apart.has_value()) return nullptr;
		fm = apart.value();
	}
	// what one value stands for is no part, and has a program of its own
	if (moves) fm = without_dominated_numbers<node>(fm);
	if (!tau::get(fm).find_top(over_time)
		|| tau::get(fm).find_top(is<node, tau::ref>)) return nullptr;
	if (const size_t parts = undecided_parts<node>(fm);
		!parts || parts >= undecided_parts_below) return nullptr;
	if (!value && tau::get(fm).find_top([](tref n) {
		return is_child<node, tau::io_var>(n)
			&& (get_var_name<node>(n) == "u"
				|| get_var_name<node>(n) == "this"); })) return nullptr;
	const bool finite = ltl_finite_routing();
	const bool one_trace = value && !atom_has_any_input<node>(fm);
	const bool_carrier_scope<node> carrier(fm);
	const size_t carrier_type =
		get_ba_type_id<node>(bool_carrier_type<node>());
	auto comparison = [&](tref n) -> tref {
		tref deepest = nullptr;
		// over finite traces every statement is asked from step 0
		if (!finite) for (tref v : tau::get(n).select_top(
			is_child<node, tau::io_var>))
				if (!is_io_initial<node>(v) && (!deepest
					|| get_io_var_shift<node>(v)
						> get_io_var_shift<node>(deepest))) deepest = v;
		if (!deepest) return value ? tau::_T() : tau::_F();
		const tref x = tau::get(tau::bf, deepest);
		const tref same = tau::build_bf_eq(x, x);
		return value ? same : tau::build_wff_neg(same);
	};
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
	// The scope of the quantifier @p q for the value a player gives it at step 0:
	// the system when @p ours, otherwise the environment its input number @p i.
	subtree_map<node, size_t> given_ours, given_theirs;
	auto for_first_move = [&](tref q, bool ours, size_t i) {
		const auto& op = tau::get(q)[0];
		auto& known = ours ? given_ours : given_theirs;
		const std::string name = (ours ? "o__ltl_svalue_" : "i__ltl_svalue_")
			+ std::to_string(known.emplace(q, known.size())
				.first->second) + "_" + std::to_string(i);
		const size_t type = tau::get(op.first()).get_ba_type();
		return put_value<node>(op.second(), op.first(), tau::trim(ours
			? build_out_var_at_n<node>(name, 0, type)
			: build_in_var_at_n<node>(name, 0, type)));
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
			// Over infinite traces an operand that reads back starts for
			// itself, at its own lookback, which the part may be all of.
			if (!finite && body_max_lookback<node>(n) > 0) break;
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
			if (!some && moves > 1) {
				inputs += tau::get(op.second()).select_top([&](tref c) {
					return is_atomic_fm<node>(c)
						&& occurs_free<node>(var, c); }).size();
				several = true;
			}
			trefs all{ known };
			for (size_t i = 0; i < inputs; ++i) all.push_back(put(
				for_first_move(n, some, i), neg, further, here, timed));
			return value ? tau::build_wff_and(all) : tau::build_wff_or(all);
		}
		default: break;
		}
		if (is_atomic_fm<node>(n)) return comparison(n);
		possible = false;
		return n;
	};
	tref out = nullptr;
	{
		// a hook would fold what keeps the start of a statement
		use_hooks_guard<node> hooks_off(false);
		out = put(fm, false, {}, {}, false);
	}
	// with one input each this is the question before
	if (!possible || (moves > 1 && !several)) return nullptr;
	auto pinned = pin_written_warm_ups<node>(out);
	if (!pinned.has_value()) return nullptr;
	auto normal = normalizer_keeping_parts<node>(
		tau::reget(pinned.value()), true);
	if (!normal.has_value()) return nullptr;
	LOG_DEBUG << "With the undecided parts " << LOG_VAL(value) << ": "
		<< LOG_FM(normal.value());
	return normal.value();
}

/** @internal @copydoc is_ltl_aba_realizable @endinternal */
// The strategies the decision gets from ltlsynt are exported once its
// verdict is REALIZABLE (strategy_export_scope): on an UNREALIZABLE or
// undecided end the abstract strategies it tried were refuted or are none
// of the verdict's. Likewise the counter-strategy of ltl-witness and
// `explain` is shown only with an UNREALIZABLE verdict
// (ltl_witness_attempt): ltlsynt finds it on the abstraction, which the
// data may refute.
template <NodeType node>
result<bool> is_ltl_aba_realizable(tref fm, int_t start_time, bool output) {
	strategy_export_scope exports;
	ltl_witness_attempt witness;
	auto verdict = decide_ltl_aba_realizable_by_cases<node>(fm, start_time,
		output);
	// Refused for a part that no road decides, the formula is answered where the
	// answer does not hang on that part: F when it has no program with the part
	// true, T when it has one with the part false (with_undecided_parts_as).
	// Between the two the refusal stands. A step after the first is asked of a
	// run, which plays a formula and not one that implies it.
	if (!verdict.has_value() && start_time == 0
		&& report_has_code(verdict.report(), code::unsupported_operation)
		&& time_budget_exhausted().empty())
	{
		auto asked = [&](bool value, size_t moves)
			-> std::optional<result<bool>>
		{
			const tref bound = with_undecided_parts_as<node>(fm, value,
				moves);
			if (!bound) return std::nullopt;
			// Without these questions the refusal is given at once, so they
			// get a bounded work, counted and not timed: the answer is the
			// same on every machine. The direct route is asked first, which
			// reads a quantifier over one step too.
			auto direct = fixpoint_route_verdict_within<node>(bound,
				undecided_question_work);
			if (direct.has_value()
				&& direct.value() != fixpoint_verdict::not_taken)
			{
				result<bool> v = result<bool>{}.with_value(direct.value()
					== fixpoint_verdict::realizable);
				return std::optional<result<bool>>(std::move(v));
			}
			// ltlsynt counts no work and can take exponential time, so it
			// is asked the shorter question alone
			if (moves) return std::nullopt;
			const ltlsynt_question_scope small(ltlsynt_side_question);
			const data_game_work_scope quick(size_t{1} << 20);
			const undecided_parts_scope fewer(undecided_parts<node>(fm));
			ltl_witness_suppressed_scope quiet(true);
			return decide_ltl_aba_realizable_by_cases<node>(bound,
				start_time, false);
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
		auto won = [&](size_t moves) {
			auto stronger = asked(false, moves);
			if (!stronger || !stronger->has_value() || !stronger->value())
				return false;
			verdict = std::move(*stronger);
			return true;
		};
		// the shorter questions first
		(void) (lost(0) || won(0) || lost(1) || won(1) || lost(2));
	}
	// An attempt that met such a part and lost to the one that gives the verdict
	// (append_rejected_candidate) is no word on the verdict: it is not printed.
	if (verdict.has_value()) {
		const report& rep = verdict.report();
		for (const auto& n : rep.nodes())
			if (rep.str(n.key) == messages::quantifier_around_time)
				n.printed = true;
	}
	if (verdict.has_value() && verdict.value()) exports.commit(verdict.report());
	witness.close(verdict.report(), verdict.has_value() && !verdict.value(),
		!verdict.has_value(), output);
	return verdict;
}

// The values of the constants of @p fm for which the strategy of its
// abstraction @p sol, refined as realizable refines it (refine_or_observe),
// wins on the data: the condition the steps before step 0 put on the
// histories that strategy wins from (strategy_wins_on_data). nullptr when
// the strategy is not shown to win. A refinement that ends undecided is a
// check of this one candidate, no verdict of the formula: its UNKNOWN lines
// stay out of the print, and the error names the strategy it could not
// check.
template <NodeType node>
result<tref> strategy_constants_condition(tref fm,
	ltl_aba_solution<node> sol)
{
	result<tref> r;
	auto refining = refine_or_observe<node>(fm, sol, false);
	if (!refining.has_value()) {
		report tried = std::move(refining).report();
		hide_superseded_unknowns(tried);
		r.append(std::move(tried));
		return r.with_error(code::solver_error, "the strategy of the "
			"abstraction could not be checked against the data, so it "
			"gives no values of the uninterpreted constants");
	}
	const bool refined = refining.value();
	r.merge(std::move(refining));
	if (!refined) return r.with_value(nullptr);
	size_t rounds = 0;
	tref won_init = nullptr;
	auto verdict = r.merge_take(strategy_wins_on_data<node>(sol, rounds,
		&won_init));
	if (!verdict) return r;
	if (*verdict != strategy_data_verdict::wins || !won_init)
		return r.with_value(nullptr);
	data_quantifier<node> dq;
	tref q = dq.before_start(won_init);
	tref condition = q ? dq.eliminate(q) : nullptr;
	r.append(std::move(dq.rep));
	if (condition) {
		LOG_DEBUG << "The values of the constants the strategy of the "
			"abstraction wins for: " << LOG_FM(condition);
		// The run takes the constants from the abstraction alone, which
		// the benchmarks show, as ltl_abstraction_decided shows a verdict
		// of realizable.
		count_ltl_route("abstraction strategy");
		r.report().count("ltl_abstraction_strategy", (size_t) 1);
	}
	return r.with_value(condition);
}

// ltl_constants_condition; with `exact`, only a condition that is exactly
// the set of values the data game is won for, else nullptr: the condition
// of the strategy of the abstraction, the game whose past testers over the
// future of an input are the system's, and a game won with no condition
// and no strategy to read one from give none.
//
// A strategy of the abstraction that gives no condition before the data
// game has decided goes to @p abstraction_tried, not to the report: the
// caller hides its messages when the game then gives the answer
// (ltl_constants_condition). Without it, it joins the report at once.
template <NodeType node>
result<tref> game_constants_condition(tref fm, bool exact,
	std::optional<report>* abstraction_tried = nullptr)
{
	using tau = tree<node>;
	result<tref> r;
	ltl_verdict_scope verdict_scope;
	// as is_ltl_aba_realizable reads it: a data quantifier over time of
	// finitely many values is its expansion
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	// as is_ltl_aba_realizable reads it (decide_ltl_aba_realizable_by_
	// cases): a read of a stream at a fixed step before step 0, which the
	// zero test of a constant of type tau keeps, is a value the system
	// chooses before the play, an uninterpreted constant. The game would
	// otherwise build a held copy of that step (hold_fixed_steps_beside_
	// relative), whose step constraint [t = -1] does not parse. The
	// condition is on the constants of the formula as given, so those
	// values are bound in it (some_values_before_start).
	{
		trefs before;
		tref as_constants = output_reads_before_start_as_constants<node>(
			inputs_before_start_as_outputs<node>(fm), &before);
		if (!before.empty()) {
			TAU_TRY(tref w, game_constants_condition<node>(as_constants,
				exact, abstraction_tried));
			TAU_TRY(tref condition,
				some_values_before_start<node>(w, before));
			return r.with_value(condition);
		}
	}
	// the identities is_ltl_aba_realizable applies first (as it reads the
	// formula, ltl_decided_formula: at step 0, no implicit always)
	bool_carrier_scope<node> carrier(fm);
	// The exact set of values over finite traces, asked for a constant of
	// type tau, is that of the direct route, which reads the end of the
	// trace. The identities hold over infinite traces, and the games below
	// play those. Without @p exact a run asks, which follows infinite traces.
	const bool finite = exact && ltl_finite_routing();
	if (ltl_past_over_future_rewrite && !finite)
		fm = rewrite_past_over_future<node>(fm, true);
	// The game of the verdict, where the direct fixpoint route decides it:
	// exact, and read without ltlsynt.
	if (exact || !ltl_finite_routing()) {
		TAU_TRY(auto direct, fixpoint_route_constants<node>(
			flatten_always_conjuncts<node>(fm), exact));
		if (direct) return r.with_value(*direct);
	}
	if (finite) return r.with_value(nullptr);
	// A past tester over a future operand that reads an input, given to
	// the system, must predict the inputs: its game is won only for some
	// of the values the exact game is won for, and its loss proves
	// nothing. As in is_ltl_aba_realizable, the exact game hides the
	// testers from the system (ltl_past_testers_by_environment).
	const auto& f = tau::get(fm);
	const bool bounded = !ltl_past_testers_by_environment
		&& f.find_top([](tref n) {
			const auto& t = tau::get(n);
			return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
				&& past_operands_read_future<node>(t[0]); })
		&& f.find_top([](tref n) { return io_var_direction<node>(n) == 1; });
	// the verdict, the strategy of a game won over formulas, the
	// condition of a game decided over class codes that read the
	// constants, and the abstraction, its ltlsynt call made when read
	using played = std::tuple<data_game_verdict,
		std::shared_ptr<data_game_strategy<node>>, htref,
		ltl_abstraction<node>>;
	// The report of a data game whose ltlsynt games gave no arena. That is
	// the old undecided result: the abstraction below can still give the
	// condition, and the report stays as warnings then; it is the error of
	// the decision only when nothing else gives one.
	std::optional<report> no_arena;
	// The game on the formula regions, or, `again`, on the codes alone
	// built again at once past the bounds of the first codes, which can
	// take long and so come last (solve_data_game_once).
	auto play = [&](bool again) -> std::optional<played> {
		auto solved = r.merge_take(abstract_ltl_aba<node>(fm));
		if (!solved) return std::nullopt;
		const ltl_aba_solution<node>& s = solved->shape();
		if (s.game_skeleton.empty()) return played{
			data_game_verdict::undecided,
			std::shared_ptr<data_game_strategy<node>>{}, htref{},
			std::move(*solved) };
		// atoms without a constant: any value wins where the game is won
		std::shared_ptr<data_game_strategy<node>> won;
		htref condition;
		auto once = again
			? solve_data_game_once<node>(s.game_skeleton, s.atoms,
				s.input_props, s.output_props, false, &won, &condition,
				nullptr, true)
			: solve_data_game_once<node>(s.game_skeleton, s.atoms,
				s.input_props, s.output_props, true, &won, &condition,
				nullptr, false, true, false);
		if (!once.has_value() && data_game_gave_no_arena(once.report())) {
			no_arena = std::move(once).report();
			return played{ data_game_verdict::undecided,
				std::shared_ptr<data_game_strategy<node>>{}, htref{},
				std::move(*solved) };
		}
		auto game = r.merge_take(std::move(once));
		if (!game) return std::nullopt;
		return played{ *game, std::move(won), condition,
			std::move(*solved) };
	};
	auto lower = play(false);
	if (!lower) return r;
	// the strategy of the abstraction of `p`, its ltlsynt call made now,
	// or nullopt without one; nullopt when that call fails
	auto abstraction_strategy = [&r](played& p)
		-> std::optional<std::optional<ltl_aba_solution<node>>>
	{
		auto& a = std::get<3>(p);
		if (!r.merge_ok(synthesize_abstraction<node>(a)))
			return std::nullopt;
		return *a.solved;
	};
	// A region of the formula game keeps a quantifier the normalizer
	// cannot eliminate (the system's outputs, which the environment's
	// attractor quantifies universally, beside a constant): realizable
	// then plays the strategy of the abstraction against the data, which
	// quantifies the outputs existentially, and the values of the
	// constants that strategy wins for keep the formula. The codes built
	// again come last.
	if (std::get<0>(*lower) == data_game_verdict::undecided) {
		std::optional<std::optional<ltl_aba_solution<node>>> abstraction;
		if (!exact) {
			abstraction = abstraction_strategy(*lower);
			if (!abstraction) return r;
		}
		if (abstraction && *abstraction) {
			auto by_strategy = strategy_constants_condition<node>(fm,
				std::move(**abstraction));
			if (by_strategy.has_value() && by_strategy.value()) {
				tref condition = by_strategy.value();
				r.append(std::move(by_strategy).report());
				if (no_arena) append_rejected_candidate(r, "the data game "
					"builds no arena", TAU_TO_STR(fm),
					std::move(*no_arena));
				return r.with_value(condition);
			}
			if (abstraction_tried)
				*abstraction_tried = std::move(by_strategy).report();
			else append_rejected_candidate(r, "the strategy of the "
				"abstraction is not shown to win on the data for some "
				"values of the constants", TAU_TO_STR(fm),
				std::move(by_strategy).report());
		}
		if (!no_arena) {
			lower = play(true);
			if (!lower) return r;
		}
	}
	if (std::get<0>(*lower) == data_game_verdict::unrealizable && !bounded)
		return r.with_value(tau::_F());
	// The exact game is played when the system's testers lose, decide
	// nothing, or win where only the exact set of values will do; a win
	// of theirs stands against its loss, as in is_ltl_aba_realizable. Its
	// condition and strategy are read with the testers still hidden.
	struct environment_scope {
		environment_scope() { ltl_past_testers_by_environment = true; }
		~environment_scope() { ltl_past_testers_by_environment = false; }
	};
	std::optional<environment_scope> hidden;
	if (bounded && (exact
		|| std::get<0>(*lower) != data_game_verdict::realizable))
	{
		// the report of the system's game that gave no arena, kept apart
		// from the exact game's own
		std::optional<report> lower_no_arena =
			std::exchange(no_arena, std::nullopt);
		auto keep_lower_no_arena = [&] {
			if (lower_no_arena) append_rejected_candidate(r, "the data game "
				"builds no arena", TAU_TO_STR(fm),
				std::move(*lower_no_arena));
			lower_no_arena.reset();
		};
		hidden.emplace();
		auto upper = play(false);
		if (upper && std::get<0>(*upper) == data_game_verdict::undecided
			&& !no_arena) upper = play(true);
		if (!upper) {
			keep_lower_no_arena();
			return r;
		}
		if (std::get<0>(*upper) == data_game_verdict::unrealizable
			&& std::get<0>(*lower) != data_game_verdict::realizable)
		{
			keep_lower_no_arena();
			return r.with_value(tau::_F());
		}
		if (std::get<0>(*upper) == data_game_verdict::realizable) {
			keep_lower_no_arena();
			lower = std::move(upper);
		} else if (std::get<0>(*lower) != data_game_verdict::undecided) {
			keep_lower_no_arena();
			if (no_arena) append_rejected_candidate(r, "the data game "
				"builds no arena", TAU_TO_STR(fm), std::move(*no_arena));
			return r.with_value(nullptr);
		} else if (!no_arena) no_arena = std::move(lower_no_arena);
		else keep_lower_no_arena();
	}
	// the abstraction, the fourth, is read through abstraction_strategy
	[[maybe_unused]] auto& [verdict, won, by_codes, abstracted] = *lower;
	if (verdict != data_game_verdict::realizable) {
		if (no_arena) {
			r.append(std::move(*no_arena));
			return r;
		}
		return r.with_value(nullptr);
	}
	// won over class codes whose comparisons read the constants, or on
	// regions that keep their quantifiers and hold the constants rigid:
	// the game is won exactly for the values that satisfy the condition
	// it gives (code_regions::condition_formula, formula_regions::won_for)
	if (by_codes) {
		tref cond = by_codes->get();
		// A quantifier the normalizer leaves standing in it, as the steps
		// before step 0 of the rigid regions can: a run chooses its values
		// first from the strategy of the abstraction, whose condition
		// keeps none (strategy_constants_condition), as for an undecided
		// game.
		const bool quantified = tau::get(cond).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.child_is(tau::wff_ex) || t.child_is(tau::wff_all);
		}) != nullptr;
		std::optional<std::optional<ltl_aba_solution<node>>> abstraction;
		if (!exact && quantified) {
			abstraction = abstraction_strategy(*lower);
			if (!abstraction) return r;
		}
		if (abstraction && *abstraction) {
			auto by_strategy = strategy_constants_condition<node>(fm,
				std::move(**abstraction));
			if (by_strategy.has_value() && by_strategy.value()) {
				tref condition = by_strategy.value();
				r.append(std::move(by_strategy).report());
				return r.with_value(condition);
			}
			// The game has decided, and its condition is the answer: the
			// check of the abstraction's strategy that gave none, as one
			// left undecided, is no message of it.
			report kept;
			append_rejected_candidate(kept, "the strategy of the "
				"abstraction is not shown to win on the data for some "
				"values of the constants; the condition of the data game "
				"stands", TAU_TO_STR(fm), std::move(by_strategy).report());
			hide_rejected_candidates(kept, [](const std::string& m) {
				LOG_DEBUG << "The strategy of the abstraction gave no "
					"condition: " << m; });
			r.append(std::move(kept));
		}
		LOG_DEBUG << "The values of the constants the game is won for, "
			"from its class codes or rigid regions: " << LOG_FM(cond);
		return r.with_value(cond);
	}
	TAU_TRY(tref condition, won_game_condition<node>(won.get(), exact));
	return r.with_value(condition);
}

/** @internal @copydoc ltl_constants_condition @endinternal */
template <NodeType node>
result<tref> ltl_constants_condition(tref fm) {
	std::optional<report> abstraction_tried;
	auto condition = game_constants_condition<node>(fm, false,
		&abstraction_tried);
	if (!abstraction_tried) return condition;
	// The strategy of the abstraction gave no condition while the data
	// game was undecided. When the game played after it gives the
	// condition, or shows that no value wins, that answer stands and the
	// check of the strategy is no message of it; otherwise the check tells
	// why none was found.
	const bool answered = condition.has_value() && condition.value();
	// A specification compiled from a union or complement value reads
	// hidden streams and choice constants, whose names only decide
	// realizability and are never shown: it is described instead.
	using tau = tree<node>;
	const bool hidden = tau::get(fm).find_top([](tref n) {
		if (is_uconst<node>(n)) {
			const std::string& c = tau::get(n).get_string();
			return c.starts_with(":_w_ps") || c.starts_with("_w_ps");
		}
		return tau::get(n).is(tau::variable)
			&& tau::get(n).child_is(tau::io_var)
			&& is_program_set_stream(get_var_name<node>(n));
	}) != nullptr;
	report kept;
	append_rejected_candidate(kept, "the strategy of the abstraction is not "
		"shown to win on the data for some values of the constants",
		hidden ? std::string("(a specification over the streams Tau adds "
			"to decide a union or complement value, not shown)")
			: TAU_TO_STR(fm), std::move(*abstraction_tried));
	if (answered) hide_rejected_candidates(kept,
		[](const std::string& m) {
			LOG_DEBUG << "The strategy of the abstraction gave no "
				"condition: " << m; });
	condition.append(std::move(kept));
	return condition;
}

/** @internal @copydoc ltl_data_game_constants_condition @endinternal */
template <NodeType node>
result<tref> ltl_data_game_constants_condition(tref fm) {
	return game_constants_condition<node>(fm, true);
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
// Readers of the bits: current_state() of the interpreter decodes them, and
// the interpreter's warm-up (encode_mealy_warmup) names them through
// mealy_state_bits; every other reader only knows them by their prefix.
//
// encode_mealy_warmup pins the steps before the G body applies to the
// initial state.

// A state bit is set to the carrier type's one, not to the numeric constant 1:
// at a one-bit carrier those coincide and `= { 1 }` normalizes to `x' = 0`,
// which the atom's consumers no longer recognize.
template <NodeType node>
static tref build_state_bit_eq(const std::string& name, int shift, bool set)
{
	using tau = tree<node>;
	DBG(assert(shift <= 0 && "build_state_bit_eq: shift must be <= 0");)
	const size_t tid = get_ba_type_id<node>(bool_carrier_type<node>());
	tref var = shift == 0
		? build_out_var_at_t<node>(build_var_name<node>(name), tid)
		: build_out_var_at_t_minus<node>(name,
			static_cast<size_t>(-shift), tid);
	return tau::build_bf_eq(var, set ? build_bf_t_type<node>(tid)
					 : build_bf_f_type<node>(tid));
}

// The conjunction (@p conj) or disjunction of @p fms as a balanced tree, T or
// F when there are none: its depth grows with the logarithm of their number.
// A left fold of the k(k-1)/2 exclusions of a one-hot constraint was that
// many levels deep, and the recursive walks of the normalizer overflowed the
// stack on it (the self-check of a 145-state strategy ended with SIGSEGV).
template <NodeType node>
tref build_balanced(std::vector<tref> fms, bool conj) {
	using tau = tree<node>;
	if (fms.empty()) return conj ? tau::_T() : tau::_F();
	while (fms.size() > 1) {
		std::vector<tref> next;
		next.reserve((fms.size() + 1) / 2);
		for (size_t i = 0; i + 1 < fms.size(); i += 2)
			next.push_back(conj ? tau::build_wff_and(fms[i], fms[i + 1])
				: tau::build_wff_or(fms[i], fms[i + 1]));
		if (fms.size() % 2) next.push_back(fms.back());
		fms = std::move(next);
	}
	return fms.front();
}

// The depth of @p fm in levels of the tree, or cap + 1 when it is deeper.
// Each distinct node is measured once, bottom up, with an explicit stack: a
// deep formula costs no recursion.
template <NodeType node>
static size_t formula_depth_upto(tref fm, size_t cap) {
	using tau = tree<node>;
	std::unordered_map<tref, size_t> height;
	std::vector<std::pair<tref, bool>> todo{ { fm, false } };
	while (!todo.empty()) {
		auto [n, expanded] = todo.back();
		todo.pop_back();
		if (height.contains(n)) continue;
		const auto& t = tau::get(n);
		if (!expanded) {
			todo.emplace_back(n, true);
			for (tref c : t.children())
				if (!height.contains(c)) todo.emplace_back(c, false);
			continue;
		}
		size_t h = 0;
		for (tref c : t.children()) h = std::max(h, height[c]);
		if (h + 1 > cap) return cap + 1;
		height.emplace(n, h + 1);
	}
	return height[fm];
}

// The most operands of one conjunction or disjunction of @p fm, counted
// through nested ones of the same kind (`a && (b && c)` has three), or
// cap + 1 when one has more. The normalizer folds the operands of one into a
// chain as deep as their number. Each distinct node is measured once,
// bottom up, with an explicit stack.
template <NodeType node>
static size_t widest_junction_upto(tref fm, size_t cap) {
	using tau = tree<node>;
	// 1 for a conjunction, 2 for a disjunction, 0 for anything else
	auto kind = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return 0;
		return t.child_is(tau::wff_and) ? 1
			: t.child_is(tau::wff_or) ? 2 : 0;
	};
	std::unordered_map<tref, size_t> width;
	std::vector<std::pair<tref, bool>> todo{ { fm, false } };
	size_t widest = 0;
	while (!todo.empty()) {
		auto [n, expanded] = todo.back();
		todo.pop_back();
		if (width.contains(n)) continue;
		const auto& t = tau::get(n);
		if (!expanded) {
			todo.emplace_back(n, true);
			for (tref c : t.children())
				if (!width.contains(c)) todo.emplace_back(c, false);
			continue;
		}
		size_t w = 1;
		if (const int k = kind(n)) {
			w = 0;
			for (tref c : t[0].children())
				w += kind(c) == k ? width[c] : 1;
		}
		if (w > cap) return cap + 1;
		width.emplace(n, w);
		widest = std::max(widest, w);
	}
	return widest;
}

// Whether @p fm, a part @p what of the encoding of a strategy of @p states
// states, is refused for execution: deeper than @p max_depth nodes, or with
// a conjunction or disjunction of more than @p max_width operands
// (ltl_executable_max_depth, ltl_executable_max_width). Measured without
// recursion, before anything that recurses walks it: the normalizer's
// intermediates cannot be measured from here, so the width of its input is
// bounded too. A refusal leaves its reason in ltl_strategy_not_executable.
template <NodeType node>
bool strategy_formula_refused(tref fm, size_t states,
	size_t max_depth, size_t max_width, const char* what)
{
	const size_t d = formula_depth_upto<node>(fm, max_depth);
	const size_t w = d > max_depth ? 0
		: widest_junction_upto<node>(fm, max_width);
	if (d <= max_depth && w <= max_width) return false;
	ltl_strategy_not_executable = "the strategy of "
		+ std::to_string(states) + (states == 1 ? " state" : " states")
		+ " encodes into a formula "
		+ (d > max_depth ? "more than " + std::to_string(max_depth)
				+ " nodes deep "
			: "with a conjunction or disjunction of more than "
				+ std::to_string(max_width) + " operands ") + what;
	LOG_DEBUG << "Strategy not executed: " << ltl_strategy_not_executable;
	return true;
}

// What ends the message of every refusal of strategy_formula_refused, by
// which strategy_refusal_in finds one in a report.
inline constexpr std::string_view strategy_too_large_marker
	= "; it is too large to execute";

// The message of a strategy encoding refused by strategy_formula_refused.
inline std::string strategy_too_large_message() {
	return ltl_strategy_not_executable
		+ std::string(strategy_too_large_marker);
}

// Why a strategy encoding of the build or step that @p rep reports was
// refused for its size: the text of the latest error of code out_of_range
// that ends with strategy_too_large_marker, from "the strategy of" up to the
// marker; empty when there is none. Read from the report itself, so the
// refusal of an encoding that a later one replaced, or of another build,
// is never taken for this one.
inline std::string strategy_refusal_in(const report& rep) {
	const auto& ns = rep.nodes();
	for (size_t k = ns.size(); k-- > 0; ) {
		if (ns[k].tag != code::out_of_range) continue;
		std::string text = rep.format_message(k);
		const size_t end = text.find(strategy_too_large_marker);
		if (end == std::string::npos) continue;
		text.resize(end);
		if (const size_t from = text.find("the strategy of ");
			from != std::string::npos) text.erase(0, from);
		return text;
	}
	return {};
}

// The number of state bits of a strategy of @p k states: the least m with
// 2^m >= k, and at least one.
inline size_t mealy_state_bit_count(size_t k) {
	size_t m = 1;
	while (m < 64 && (size_t{1} << m) < k) ++m;
	return m;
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
	tref is_one = build_state_bit_eq<node>(name, shift, true);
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
		lits.push_back(mealy_state_literal<node>(sv[i], shift,
			i < 64 && ((s >> i) & 1)));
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
	if (m >= 64 || k >= (size_t{1} << m)) return tau::_T();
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
	std::optional<std::map<size_t, bool>> common;
	for (const auto& edges : aut.edges) for (const auto& e : edges) {
		auto cubes = hoa_label::to_dnf(e.guard_label);
		if (!cubes) return r.with_value({});
		// the literals of this label: those in every cube of it
		std::optional<std::map<size_t, bool>> label;
		for (const auto& c : *cubes) {
			std::map<size_t, bool> lits;
			for (const auto& l : c) lits.emplace(l.ap, l.pos);
			if (!label) { label = std::move(lits); continue; }
			std::erase_if(*label, [&](const auto& kv) {
				auto it = lits.find(kv.first);
				return it == lits.end() || it->second != kv.second; });
		}
		if (!label) continue;   // an unsatisfiable label constrains nothing
		if (!common) { common = std::move(label); continue; }
		std::erase_if(*common, [&](const auto& kv) {
			auto it = label->find(kv.first);
			return it == label->end() || it->second != kv.second; });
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
static result<tref> encode_mealy_as_safety(const ltl_aba_solution<node>& sol,
	size_t max_depth, size_t max_width)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& aut = sol.aut;
	const size_t k = aut.num_states;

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
	ltl_strategy_not_executable.clear();
	auto refused = [&](tref fm, const char* what) {
		return strategy_formula_refused<node>(fm, k, max_depth, max_width,
			what);
	};
	auto too_large = [&] {
		// the message names the bound that was met
		return r.with_error(code::out_of_range,
			strategy_too_large_message());
	};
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
			// measured before the replacement walks it
			if (refused(guard_fm, "in the guard of an edge"))
				return too_large();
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

	// The normalizer and the interpreter walk the encoding recursively:
	// one too large for them (ltl_executable_max_depth,
	// ltl_executable_max_width) is refused with
	// its size, before the normalizer runs and after it.
	tref encoded = tau::build_wff_and(kept, tau::build_wff_and(valid,
		trans));
	if (refused(encoded, "before its normalization")) return too_large();
	TAU_TRY(tref body, normalize_non_temp<node>(encoded));
	if (refused(body, "after its normalization")) return too_large();
	LOG_DEBUG << "Strategy of " << k << " states encoded with "
		<< sv.size() << " binary state bits, always body: " << LOG_FM(body);
	return r.with_value(tau::build_wff_always(body));
}

// Fixed-time constraints for the steps 0 .. warmup-1, which run before the
// interpreter enforces the G body of encode_mealy_as_safety: the machine is
// in its initial state before step 0 and takes exactly one transition per
// step, so the code of sv at t is the state after step t, as in the G body.
// sv names the state bits of the strategy (mealy_state_bits). A guard
// literal over an atom that would read a negative time is dropped (the
// strategy's choice cannot depend on it at that step): for the cube and DNF
// labels ltlsynt emits that is the existential projection of the guard.
/** @internal @copydoc encode_mealy_warmup @endinternal */
template <NodeType node>
result<tref> encode_mealy_warmup(const ltl_aba_solution<node>& sol,
                                const std::vector<std::string>& sv,
                                int_t warmup)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& aut = sol.aut;
	const size_t k = aut.num_states;
	const size_t init_s = aut.initial_state;
	if (init_s >= k) return r.with_value(nullptr);
	// the code of k states needs mealy_state_bit_count(k) bits: fewer
	// would name two states by one code, which no run may rely on
	if (sv.size() != mealy_state_bit_count(k))
		return r.with_error(code::invalid_argument, "the warm-up of a "
			"strategy of " + std::to_string(k) + " states needs "
			+ std::to_string(mealy_state_bit_count(k))
			+ " state bits, and is given " + std::to_string(sv.size()));
	auto at = [](tref fm, int_t t) -> result<tref> {
		auto io = tau::get(fm).select_top(is_child<node, tau::io_var>);
		return fm_at_time_point<node>(fm, io, t);
	};
	// Measured as the encoding is (strategy_formula_refused): a guard as
	// it is decoded, and each step before the shift to its time walks it.
	ltl_strategy_not_executable.clear();
	auto refused = [&](tref fm, const char* what) {
		return strategy_formula_refused<node>(fm, k,
			ltl_executable_max_depth, ltl_executable_max_width, what);
	};
	auto too_large = [&] {
		return r.with_error(code::out_of_range,
			strategy_too_large_message());
	};
	const tref valid = mealy_valid_state<node>(sv, k);
	static const std::vector<hoa_edge> no_edges;
	std::vector<tref> steps;
	for (int_t t = 0; t < std::max<int_t>(warmup, 1); ++t) {
		std::vector<std::pair<tref, std::string>> atoms_t;
		for (const auto& a : sol.atoms)
			if (max_atom_lookback<node>({a}) <= t) atoms_t.push_back(a);
		// the edges from s, joined as a balanced tree; null for a guard
		// too large (its reason is in ltl_strategy_not_executable)
		auto edges_from = [&](size_t s) -> result<tref> {
			result<tref> r;
			std::vector<tref> d;
			for (const auto& e : s < aut.edges.size() ? aut.edges[s]
				: no_edges)
			{
				if (e.dst >= k) continue;
				TAU_TRY(tref g, guard_to_aba<node>(
					e.guard_label, aut.aps, atoms_t));
				if (refused(g, "in the guard of an edge of a "
					"warm-up step")) return r.with_value(nullptr);
				// e.dst was range-checked against k just above.
				d.push_back(tau::build_wff_and(g,
					mealy_state_is<node>(sv, e.dst, 0)));
			}
			return r.with_value(build_balanced<node>(std::move(d),
				false));
		};
		tref step = tau::_T();
		// init_s was range-checked against k before the loop.
		if (t == 0) {
			TAU_TRY(step, edges_from(init_s));
			if (!step) return too_large();
		} else {
			std::vector<tref> rules;
			rules.reserve(k);
			for (size_t s = 0; s < k; ++s) {
				TAU_TRY(tref from_s, edges_from(s));
				if (!from_s) return too_large();
				rules.push_back(tau::build_wff_or(
					tau::build_wff_neg(mealy_state_is<node>(
						sv, s, -1)),
					from_s));
			}
			step = build_balanced<node>(std::move(rules), true);
		}
		tref step_fm = tau::build_wff_and(step, valid);
		if (refused(step_fm, "in a warm-up step")) return too_large();
		TAU_TRY(tref at_t, at(step_fm, t));
		steps.push_back(at_t);
	}
	tref all = build_balanced<node>(std::move(steps), true);
	if (refused(all, "in its warm-up steps")) return too_large();
	return r.with_value(all);
}

// ── ltl_to_safety_formula_full ────────────────────────────────────────────────

// The always formula that executes the Mealy strategy of @p sol, which
// has a state at least; an error when it is too large to execute
// (strategy_formula_refused) or the automaton is degraded.
template <NodeType node>
result<tref> mealy_as_safety_formula(
	const ltl_aba_solution<node>& sol)
{
	using tau = tree<node>;
	result<tref> r;
	const auto& aut = sol.aut;
	if (aut.num_states > 1) {
		LOG_DEBUG << "Multi-state strategy (" << aut.num_states
			<< " states): encoding it with auxiliary binary state bits";
		return encode_mealy_as_safety<node>(sol);
	}

	// Single-state strategy: the self-loop guard is the perpetual output
	// constraint. LA-R6: ltlsynt Mealy machines are input-complete, so a
	// state with no outgoing edge only arises from a degraded automaton;
	// executing it as `always T` would drop every obligation (the 1-state
	// analogue of the edgeless-state check of encode_mealy_as_safety). Not
	// executable.
	if (aut.edges.empty() || aut.edges[0].empty())
		return r.with_error(code::invalid_state,
			"the single-state strategy has no outgoing edge; the "
			"automaton is degraded and cannot be executed");

	// Build the disjunction of ABA guard formulas over all edges from state 0.
	// The same bound as for a multi-state strategy
	// (strategy_formula_refused): a guard, the disjunction of the guards
	// (joined as a balanced tree) and its normal form are measured before
	// anything walks them.
	ltl_strategy_not_executable.clear();
	auto refused = [&](tref f, const char* what) {
		return strategy_formula_refused<node>(f, 1,
			ltl_executable_max_depth, ltl_executable_max_width, what);
	};
	auto too_large = [&] {
		return r.with_error(code::out_of_range,
			strategy_too_large_message());
	};
	std::vector<tref> guards;
	guards.reserve(aut.edges[0].size());
	for (const auto& e : aut.edges[0]) {
		TAU_TRY(tref guard_fm, guard_to_aba<node>(
			e.guard_label, aut.aps, sol.atoms));
		if (refused(guard_fm, "in the guard of an edge"))
			return too_large();
		TAU_TRY(tref norm_guard, normalize_non_temp<node>(guard_fm));
		guards.push_back(norm_guard);
	}
	tref combined = build_balanced<node>(std::move(guards), false);
	if (refused(combined, "before its normalization")) return too_large();
	TAU_TRY(tref simplified, normalize_non_temp<node>(combined));
	if (refused(simplified, "after its normalization")) return too_large();
	LOG_DEBUG << "Single-state strategy: its self-loop guards give the "
		"always body " << LOG_FM(simplified);
	return r.with_value(tau::build_wff_always(simplified));
}

// The strategy of @p fm, the formula ltl_to_safety_formula_full plays
// after its identities, as that function returns it, from the game whose
// past testers over future operands are the system's (@p predicts: they
// read an input, so they must predict it, and a loss proves nothing: it
// neither sets @p unrealizable nor shows a counter-strategy) or, under
// ltl_past_testers_by_environment, hidden from it. The formula is played
// from its start, as the decision reads it (ltl_decided_formula).
template <NodeType node>
result<std::tuple<tref, std::optional<ltl_aba_solution<node>>,
                  std::vector<std::string>>>
ltl_strategy_as_safety_formula(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy, bool synthesize,
	bool* unrealizable, bool predicts)
{
	using tau = tree<node>;
	using full_t = std::tuple<tref, std::optional<ltl_aba_solution<node>>,
		std::vector<std::string>>;
	result<full_t> r;
	auto nothing = [&r]() { return r.with_value(full_t{}); };
	// A losing candidate whose report folds into the answer another route
	// gives.
	auto rejected = [&](std::string_view why, report rep) {
		append_rejected_candidate(r, why, tau::get(fm).to_str(),
			std::move(rep));
	};
	// each pass decides on its own: a check the other pass left
	// undecided does not keep this one's loss from refuting
	ltl_verdict_scope verdict_scope;
	if (predicts) unrealizable = nullptr;
	ltl_witness_suppressed_scope quiet(predicts);

	// Fast path: if all LTL operators are past (S/T), compile them away and
	// return the G(curr <-> rhs) tracking invariant of each S operator.
	// No Mealy synthesis is needed on this path; the returned solution is empty.
	// Wraps each top-level conjunct in G unless it already is one.
	std::function<tref(tref)> wrap_always = [&](tref n) -> tref {
		trefs kids;
		{
			// Read the children out BEFORE recursing: the
			// recursive calls build nodes, and nothing here
			// should depend on a reference into the tree
			// store surviving that.
			const auto& nt_ = tau::get(n);
			if (nt_.equals_T()) return n;
			if (!nt_.has_child())
				return tau::build_wff_always(n);
			auto k = nt_[0].value.nt;
			if (k == tau::wff_always) return n;
			if (k != tau::wff_and)
				return tau::build_wff_always(n);
			const auto& op = nt_[0];
			for (size_t i = 0; i < op.children_size(); ++i)
				kids.push_back(op.child(i));
		}
		if (kids.empty()) return tau::build_wff_always(n);
		tref acc = nullptr;
		for (tref k : kids) {
			tref w = wrap_always(k);
			acc = acc ? tau::build_wff_and(acc, w) : w;
		}
		return acc;
	};

	TAU_TRY(auto since_trigger, compile_since_trigger<node>(fm));
	{
		auto& [compiled_fast, safety_fm, unanchored_aux] =
			since_trigger;
		// The compiled invariants read their auxiliaries at t-1, and the
		// interpreter seeds each one to 0 at the step before the first
		// enforced one. The testers of the decision start at step 0 and
		// read the warm-up steps a lookback leaves, so a spec with past
		// operators runs on the Mealy route, which plays the strategy the
		// decision found. Without past operators this is plain safety.
		if (!synthesize
			&& !realizability_has_game_operators<node>(compiled_fast)
			&& !has_past_operators<node>(fm)
			&& body_max_lookback<node>(fm) > 0)
		{
			LOG_DEBUG << "Pure past LTL: S/T compiled away into a "
				"safety formula, no synthesis needed";
			// The compiled formula has no past operator and no game
			// operator: a conjunct of it that is no always statement reads
			// streams at fixed steps only (a time t outside every temporal
			// operator is refused before), and says the same at every step,
			// so the obligation is G(compiled).
			//
			// The wrap is distributed over top-level conjuncts and skips a
			// conjunct that is already an `always`, so `(φ S ψ) && G(χ)` gives
			// `G(curr) && G(χ)` rather than the nested `G(curr && G(χ))` that
			// the normalizer would then have to unpick. `wff_and` is N-ary,
			// so wrap_always reads every child.
			tref obligation = wrap_always(compiled_fast);
			tref out = tau::build_wff_and(obligation, safety_fm);
			// hand the inner-S auxiliaries to the caller so the
			// interpreter can seed their t=0 anchor (S(-1) = false)
			return r.with_value(full_t{ out, std::nullopt,
				std::move(unanchored_aux) });
		}
	}

	// A pure-past spec rerouted here is asked at its start, as the
	// decision reads it (ltl_decided_formula): no implicit always.
	// Without `data_strategy` no data game is played, and the abstraction
	// makes its ltlsynt call at once.
	ltl_abstraction<node> abstraction;
	if (data_strategy) {
		TAU_TRY(abstraction, abstract_ltl_aba<node>(fm));
	} else {
		TAU_TRY(abstraction.solved, solve_ltl_aba<node>(fm,
			&abstraction.built));
	}
	// A game the system loses shows `fm` unrealizable only when the system
	// predicts no input: a past tester over the future of an input is the
	// system's here, so its loss is a lower bound (is_ltl_aba_realizable,
	// and @p predicts, which leaves `unrealizable` null).
	const bool loss_refutes = !predicts;
	// With `data_strategy`, execution plays the strategy of the data game
	// whenever that game gives one, on codes and then on formulas, before
	// the abstraction is asked for its strategy.
	const ltl_aba_solution<node>& game_source = abstraction.shape();
	bool data_decided = false, data_unrealizable = false, unbuilt = false,
		data_undecided = false;
	// The nodes of r that hold a data game that could not be built: a
	// later game that gives the strategy, or shows that none exists,
	// answers what it left open, as in the realizability check
	// (decide_ltl_aba_realizable).
	std::vector<std::pair<size_t, size_t>> unbuilt_tries;
	// With `codes_only`, the codes alone, built again past the bounds of
	// the first codes; without `codes_again`, formula regions that leave
	// the game open leave those codes to a later call, after the
	// abstraction, as in the realizability check.
	auto on_data = [&](bool formulas, bool codes_only = false,
		bool codes_again = false)
	{
		data_undecided = false;
		if (!data_strategy || data_decided || unbuilt
			|| game_source.game_skeleton.empty()) return false;
		auto game = solve_data_game<node>(game_source.game_skeleton,
			game_source.atoms, game_source.input_props,
			game_source.output_props, formulas, data_strategy, nullptr,
			codes_only, codes_again);
		if (!game.has_value()) {
			report tried = std::move(game).report();
			unbuilt = set_aside_unbuilt_data_game(tried);
			const size_t from = r.report().nodes().size();
			rejected("the data game could not be built", std::move(tried));
			unbuilt_tries.emplace_back(from, r.report().nodes().size());
			return false;
		}
		data_unrealizable = game.value() == data_game_verdict::unrealizable;
		data_undecided = game.value() == data_game_verdict::undecided;
		// a game won on the codes whose strategy did not fit them leaves
		// the game on formulas to build one
		data_decided = game.value() != data_game_verdict::undecided
			&& (formulas || data_unrealizable || *data_strategy);
		if (unrealizable && data_unrealizable && loss_refutes)
			*unrealizable = true;
		if (data_decided || *data_strategy) {
			for (auto [from, to] : unbuilt_tries)
				hide_superseded_unknowns(r.report(), from, to);
			unbuilt_tries.clear();
		}
		r.merge(std::move(game));
		return *data_strategy != nullptr;
	};
	// Under a time or memory limit of the command, a game asked before the
	// abstraction plays on half of what is left of each, as in the
	// realizability check (decide_ltl_aba_realizable), and a game stopped
	// at its share, or played on formulas and left undecided under it, is
	// played again, on all that is left, where the abstraction gives no
	// strategy.
	bool share_stopped = false;
	auto on_data_shared = [&](bool formulas) {
		if (!limits_bound()) return on_data(formulas);
		bool v = false;
		limits_share share(50);
		try { v = on_data(formulas); } catch (const limit_reached&) {}
		const bool stopped = share.end();
		check_limits();
		if (v || !(stopped || (formulas && data_undecided))) return v;
		share_stopped = true;
		// what the stopped game computed may sit in any cache
		tau::clear_caches();
		LOG_DEBUG << "The data game stopped at its share of the limits: "
			"the abstraction is asked first";
		return false;
	};
	// Where the abstraction gives no strategy to play: the game the share
	// stopped, on formulas and then on the codes built again, or else
	// those codes alone, which can take long and so come last; whether
	// the game then gives the strategy or shows that none exists.
	auto replayed = [&] {
		if (share_stopped) {
			share_stopped = false;
			on_data(true, false, true);
		} else on_data(false, true);
		return data_strategy && (*data_strategy || data_unrealizable);
	};
	// Over independent propositions the abstraction is exact
	// (abstraction_is_exact), as the realizability check reads it: its
	// strategy plays on the data as it is, and the data game, whose regions
	// grow with every atom, is not asked first. A disjunction of five
	// `a_k && G b_k` under G took no time to decide and minutes to run.
	// Where ltlsynt gives no strategy, the game is played as below. The
	// candidate of a revision (ltl_revision_planned) asks the data game
	// first: its plan is printed, and revised later, as the specification
	// that game plays, not as one ltlsynt strategy.
	const bool exact = data_strategy && !ltl_revision_planned
		&& abstraction_is_exact<node>(game_source, r);
	if (!exact && (on_data_shared(false)
		|| (!share_stopped && on_data_shared(true))))
	{
		LOG_DEBUG << "The data game gives the strategy to execute";
		return nothing();
	}
	// The data game decides exactly: no strategy of the abstraction is
	// executed once it has shown that none exists, and refining one can
	// take minutes.
	if (data_unrealizable) {
		LOG_DEBUG << "The data game shows no strategy exists";
		return nothing();
	}
	if (exact) {
		// ltlsynt gives no strategy (none that ltl-verify-strategy
		// accepts, say): the data game is played before the error is the
		// answer
		auto synthesized = synthesize_abstraction<node>(abstraction);
		if (!synthesized.has_value()) {
			// the game stopped at its share of a limit plays again on all
			// that is left, as where the abstraction gives no strategy
			const bool game_plays = on_data_shared(false)
				|| (!share_stopped && on_data_shared(true))
				|| (!data_unrealizable && replayed());
			if (game_plays || data_unrealizable) {
				report tried = std::move(synthesized).report();
				hide_superseded_unknowns(tried);
				// a refusal for want of a strategy that passes
				// ltl-verify-strategy is no refusal of the formula once
				// the data game plays it; the warning that names the
				// rejected constructions stays
				ltlsynt_strategy_refusals_hidden(tried);
				rejected("ltlsynt gave no strategy to play over the "
					"exact abstraction", std::move(tried));
				return nothing();
			}
			TAU_TRY_VOID(std::move(synthesized));
		}
		// counted where ltlsynt's strategy is the one to play
		count_ltl_route("exact abstraction");
	} else TAU_TRY_VOID(synthesize_abstraction<node>(abstraction));
	if (!*abstraction.solved) {
		LOG_DEBUG << "The abstraction has no winning strategy";
		// with no game skeleton the abstraction's loss is the verdict,
		// as the realizability check takes it
		if (unrealizable && abstraction.built.game_skeleton.empty()
			&& !ltl_verdict_undecided
			&& loss_refutes)
				*unrealizable = true;
		replayed();
		return nothing();
	}

	auto& sol = **abstraction.solved;
	// The run plays the strategy of the abstraction where the data game
	// was asked and gave none: counted, and shown in the benchmarks, as
	// ltl_abstraction_decided shows a verdict of realizable. A formula
	// with no game skeleton, or a call that asks for no data game, has the
	// abstraction as its only route.
	const bool after_game = data_strategy && !exact
		&& !game_source.game_skeleton.empty();
	auto plays_abstraction = [&]() {
		if (!after_game) return;
		count_ltl_route("abstraction strategy");
		r.report().count("ltl_abstraction_strategy", (size_t) 1);
	};
	// Execute the strategy the realizability check accepts, not ltlsynt's
	// first one, which may take an edge the ABA rules out.
	auto refined = refine_or_observe<node>(fm, sol, false);
	if (!refined.has_value() || !refined.value()) if (replayed()) {
		// the game gives the strategy to play, or shows that none
		// exists: the UNKNOWN that closed the refinement is no answer
		report tried = std::move(refined).report();
		hide_superseded_unknowns(tried);
		rejected("the ABA refinement of the strategy gave none to play",
			std::move(tried));
		return nothing();
	}
	if (!refined.has_value()) {
		r.merge(std::move(refined));
		return std::move(r);
	}
	if (!refined.value()) {
		LOG_DEBUG << "No strategy survives the ABA refinement";
		r.merge(std::move(refined));
		return nothing();
	}
	r.merge(std::move(refined));

	// The machine is played by the game on it, whose moves are its edges: the values
	// chosen at a step leave an edge at every later one. The switches of the tests that
	// leave a game undecided are about the game of the formula.
	auto played_by_game = [&]() -> result<void> {
		result<void> r;
		struct test_switches {
			size_t nodes = std::exchange(data_game_test_max_nodes, 0);
			bool codes = std::exchange(data_game_test_no_formulas, false);
			~test_switches() {
				data_game_test_max_nodes = nodes;
				data_game_test_no_formulas = codes;
			}
		} switches;
		TAU_TRY(const auto arena, arena_of_machine<node>(sol));
		auto game = solve_data_game<node>(std::string{}, sol.atoms, {}, {},
			true, data_strategy, nullptr, false, true, &arena);
		if (*data_strategy) r.merge(std::move(game));
		else rejected("the game on the machine of the abstraction gives no "
			"strategy to play", std::move(game).report());
		return r;
	};
	// Over independent propositions the machine is the strategy. It chooses an
	// edge by the data alone, so every proposition of the environment has to
	// be one of the data, which a past tester of it is not.
	if (data_strategy
		&& (exact || sol.atoms.empty() || !sol.aut.num_states)
		&& std::ranges::all_of(sol.input_props, [&](const auto& p) {
			return std::ranges::contains(sol.atoms, p,
				&std::pair<tref, std::string>::second); }))
	{
		TAU_TRY(*data_strategy, strategy_of_machine<node>(sol));
		plays_abstraction();
		return nothing();
	}

	if (data_strategy) {
		TAU_TRY_VOID(played_by_game());
		if (*data_strategy) {
			plays_abstraction();
			return r.with_value(full_t{ nullptr, std::move(sol), {} });
		}
	}

	// Purely propositional: realizable but no data constraints to encode.
	if (sol.atoms.empty()) {
		plays_abstraction();
		return r.with_value(full_t{ tau::_T(), std::move(sol), {} });
	}

	// Trivially realizable: empty automaton.
	if (sol.aut.num_states == 0) {
		plays_abstraction();
		return r.with_value(full_t{ tau::_T(), std::move(sol), {} });
	}

	auto encoded = mealy_as_safety_formula<node>(sol);
	if (!encoded.has_value()) {
		// A strategy that cannot run as a safety formula (one too large
		// to execute, or a degraded automaton) is no answer while the
		// data game gives the strategy to play or shows that none exists.
		if (replayed()) {
			rejected("the strategy of the abstraction cannot run as a "
				"safety formula", std::move(encoded).report());
			return nothing();
		}
		r.merge(std::move(encoded));
		return std::move(r);
	}
	const tref safety = encoded.value();
	r.merge(std::move(encoded));
	plays_abstraction();
	return r.with_value(full_t{ safety, std::move(sol), {} });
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
result<std::tuple<tref, std::optional<ltl_aba_solution<node>>,
                  std::vector<std::string>>>
ltl_to_safety_formula_full(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy, bool synthesize,
	bool* unrealizable, bool needs_machine)
{
	using tau = tree<node>;
	using full_t = std::tuple<tref, std::optional<ltl_aba_solution<node>>,
		std::vector<std::string>>;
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
		TAU_TRY(const fixpoint_verdict fv, fixpoint_route_strategy<node>(
			inputs_before_start_as_outputs<node>(
				flatten_always_conjuncts<node>(fm)),
			*data_strategy, needs_machine));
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
	// The run plays the formula the decision decides: a data quantifier
	// over time of finitely many values is its expansion there too
	// (is_ltl_aba_realizable).
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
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
	if (ltl_past_over_future_rewrite && tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
			&& past_operands_read_future<node>(t[0]); }))
	{
		tref exact = rewrite_past_over_future<node>(fm,
			!ltl_played_from_later_step);
		if (exact != fm) {
			LOG_DEBUG << "Past operators over future operands rewritten "
				"away before synthesis: " << LOG_FM(exact);
			fm = exact;
		}
	}
	const bool predicts = !ltl_past_testers_by_environment
		&& past_testers_predict_inputs<node>(fm);
	if (!predicts) return ltl_strategy_as_safety_formula<node>(fm,
		data_strategy, synthesize, unrealizable, false);
	auto owned = ltl_strategy_as_safety_formula<node>(fm, data_strategy,
		synthesize, unrealizable, true);
	if (owned.has_value() && (std::get<0>(owned.value())
		|| (data_strategy && *data_strategy))) return owned;
	if (data_strategy) *data_strategy = nullptr;
	// The checks the system's testers left undecided belong to their game:
	// they go with its report, under the rejected candidate below, and
	// neither they nor the flag they set reach an UNKNOWN of the exact game.
	report owned_report = std::move(owned).report();
	take_undecided_checks(owned_report);
	ltl_verdict_undecided = false;
	struct environment_scope {
		environment_scope() { ltl_past_testers_by_environment = true; }
		~environment_scope() { ltl_past_testers_by_environment = false; }
	} scope;
	auto exact = r.merge_take(ltl_strategy_as_safety_formula<node>(fm,
		data_strategy, synthesize, unrealizable, false));
	// a loss or a failure of the system's testers proves nothing; after
	// the exact game, which decides
	append_rejected_candidate(r, "the testers as the system's, which must "
		"predict the inputs", TAU_TO_STR(fm), std::move(owned_report));
	if (!exact) return r;
	LOG_DEBUG << "Past over future: the strategy of the testers hidden "
		"from the system";
	return r.with_value(std::move(*exact));
}

// ── ltl_explain ───────────────────────────────────────────────────────────────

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
	// The always statements form one always part with one warm-up, as in
	// every other decision procedure.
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
		out << "After normalization the formula has no temporal operator "
			"other than G (always): it goes to the safety pipeline, "
			"without a game\n";
		// Fall through to the existing safety pipeline. An error here
		// (e.g. transform_to_execution's multiple-sometimes refusal) is
		// undecided, not a decided UNREALIZABLE.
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

	// The trace below is the first ltlsynt round and its per-edge oracle
	// checks, or the round's refusal; the verdict comes from `decide` when
	// given, otherwise from is_ltl_aba_realizable, the procedure
	// `realizable` runs (window oracle, refinement rounds). `round_wins`
	// tells whether that round alone found a strategy every edge of which
	// is feasible, when the trace shows it.
	auto verdict = [&](std::optional<bool> round_wins = std::nullopt)
		-> result<bool>
	{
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
				report cand = std::move(full).report();
				cand.demote_errors_to_warnings();
				r.append(std::move(cand));
				out << "\nThe strategy is not executable\n";
			} else {
				auto& [safety, machine, _] = full.value();
				// a machine of the abstraction is shown as the formula
				// that says its steps
				if (data && machine && !machine->atoms.empty()
					&& machine->aut.num_states)
				{
					auto said = mealy_as_safety_formula<node>(*machine);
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
		if (round_wins && *round_wins != realizable)
			out << "\nThe verdict is not the first round's: "
				<< (realizable ? "refinement rounds, the data game "
					"or the window oracle found a strategy"
				: "the strategy loses against the data, or the "
					"data game or the safety pipeline decided")
				<< "\n";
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
	// The head of the trace: what the formula was reduced to for ltlsynt.
	// With @p built false (a round that ended before a verdict, whose
	// skeleton was not built) only the data atoms solve_ltl_aba extracted
	// are shown, if any: the lists it had not built yet are left out
	// rather than shown as "(none)". A round that reached ltlsynt has its
	// skeleton, and with it everything ltlsynt was given.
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
		auto constraints = [&](const char* heading,
			const std::vector<std::string>& cs)
		{
			out << "\n" << heading << " (" << cs.size() << "):\n";
			for (auto& c : cs) out << "  " << c << "\n";
			if (cs.empty()) out << "  (none)\n";
		};
		constraints("Shift-chain constraints added",
			sol.shift_chain_constraints);
		constraints("ABA consistency constraints added",
			sol.consistency_constraints);
		out << "\nLTL skeleton: " << sol.skeleton << "\n";
	};
	if (!maybe_r.has_value()) {
		// what the round built before it stopped is still the trace of
		// the formula (solve_ltl_aba fills sol as it goes)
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

	if (!maybe) {
		out << "\nFirst round: ltlsynt found no strategy\n";
		return verdict(false);
	}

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
		bool all_feasible = true;
		for (size_t s = 0; s < aut.edges.size(); ++s) {
			for (auto& e : aut.edges[s]) {
				// Use the SAME oracle as the real
				// pipeline (dead-edge pure-input check +
				// per-BA-type partition) -- the plain
				// existential check printed the opposite
				// verdict on dead catch-all edges.
				auto feas_r = guard_is_aba_feasible<node>(
					e.guard_label, aut.aps, sol.atoms);
				bool feasible = feas_r.has_value() && feas_r.value();
				r.append(std::move(feas_r).report());
				out << "  state " << s << " --[" << e.guard_label
				    << "]--> " << e.dst << " : ";
				if (feasible) {
					out << "feasible\n";
				} else {
					TAU_TRY(tref guard_fm, guard_to_aba<node>(
						e.guard_label, aut.aps, sol.atoms));
					out << "INFEASIBLE\n";
					out << "    (formula: " << tau::get(guard_fm).to_str() << ")\n";
					all_feasible = false;
				}
			}
		}
		if (!all_feasible) {
			out << "\nFirst round: ABA-infeasible transition\n";
			return verdict(false);
		}
	}

	return verdict(true);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_BUILDERS_TMPL_H__
