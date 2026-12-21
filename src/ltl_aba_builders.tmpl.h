// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// ltl_aba_builders.tmpl.h - solve, refine, realize, strategy to safety
// formula, explain, CTL* reduction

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
static void append_step_guard_drivers(ltl_aba_solution<node>& sol,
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
static ltlsynt_legend ltlsynt_legend_of(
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
static result<std::optional<ltl_aba_solution<node>>>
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

template <NodeType node>
static result<std::optional<ltl_aba_solution<node>>>
solve_ltl_aba(tref fm, ltl_aba_solution<node>* partial_out, bool* deferred)
{
	using tau = tree<node>;
	result<std::optional<ltl_aba_solution<node>>> r;
	LOG_TRACE << "solve_ltl_aba/fm: " << LOG_FM(fm);
	// Its atoms and skeleton read no data quantifier over time of finitely
	// many values: such a quantifier is its expansion
	// (eliminate_quantifiers_over_time), whoever calls.
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));

	// Past operators (S, T) are handled at skeleton level via DFA temporal
	// testers (ppLTLTT approach), not by AST-level compile-away.  The
	// formula is passed to extract_data_atoms unchanged — S/T nodes are
	// transparent to atom extraction (they are temporal operators, not
	// data atoms).  The skeleton generation intercepts S/T and emits
	// DFA state variables + constraints instead.
	ltl_aba_solution<node> sol;
	// The guards of reads past the end of a finite trace read the hidden
	// stream that is 1 at every step of the trace (guard_reads_past_end).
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
	// A negated comparison that can read outside the trace is the negation
	// of the atomic one (`a != b` is `!(a = b)`), true where the atomic one
	// is false for a missing value. Written so, every comparison the
	// skeleton and the latches read is atomic, and they read it strongly.
	if (ltl_finite_decision) {
		use_hooks_guard<node> hooks_off(false);
		subtree_map<node, tref> m;
		for (tref c : tau::get(fm).select_all([](tref n) {
			return is_negated_comparison<node>(n)
				&& reads_outside_trace<node>(n); }))
		{
			const auto& op = tau::get(c)[0];
			tref a = op.first(), b = op.second();
			// on a total order `<` is the atomic relation, so `<=` and
			// `>=` are negations of it (is_negated_comparison)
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
		if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	}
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
	// what the data game and abstraction_is_exact read
	const ltl_aba_solution<node>& shape() const {
		return solved && *solved ? **solved : built;
	}
};

// The abstraction of @p fm, its ltlsynt call made only when an output of
// that call is asked for (ltlsynt_outputs_asked).
template <NodeType node>
static result<ltl_abstraction<node>> abstract_ltl_aba(tref fm) {
	result<ltl_abstraction<node>> r;
	ltl_abstraction<node> a;
	bool deferred = false;
	TAU_TRY(auto solved, solve_ltl_aba<node>(fm, &a.built,
		ltlsynt_outputs_asked() ? nullptr : &deferred));
	if (!deferred) a.solved = std::move(solved);
	return r.with_value(std::move(a));
}

// Makes the ltlsynt call of @p a, when it is not made yet.
template <NodeType node>
static result<void> synthesize_abstraction(ltl_abstraction<node>& a) {
	result<void> r;
	if (a.solved) return r.with_value();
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
static result<bool> refine_ltl_aba_solution(ltl_aba_solution<node>& sol,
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
static result<bool> refine_or_observe(tref fm, ltl_aba_solution<node>& sol,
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
// carrier of the hidden 0/1 streams of that decision while this lives: a
// formula whose only temporal operators are past ones held at every step,
// then the past operators over future operands that an identity removes
// rewritten away. Its uninterpreted constants stay in it, free symbols.
// ltl_explain solves the same formula for its trace.
template <NodeType node>
struct ltl_decided_formula {
	tref fm;
	bool_carrier_scope<node> carrier;
	ltl_decided_formula(tref formula, int_t start_time)
		: fm(formula), carrier(fm)
	{
		// The scope of a past-only formula is decided on the formula as
		// written (ltl_to_safety_formula_full): a formula with a future
		// operator holds at step 0, also when the rewrite below removes
		// that operator and leaves a past-only remainder. A part of a split
		// conjunction keeps the scope of the whole, which was decided
		// before the split.
		if (!ltl_compositional_part && has_past_operators<node>(fm)
			&& !tree<node>::get(fm)
				.find_top(is_future_temporal_quantifier<node>))
		{
			fm = always_of_bare_conjuncts<node>(fm);
			LOG_DEBUG << "Past-only formula held at every step: "
				<< LOG_FM(fm);
		}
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

// How many stream positions @p fm reads: streams at steps.
template <NodeType node>
static size_t stream_positions(tref fm) {
	using tau = tree<node>;
	std::set<std::string> seen;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		seen.insert(tau::get(v).to_str());
	return seen.size();
}

// The conjunction of @p parts, which share no output, decided part by part:
// each strategy reads the same inputs and writes its own outputs, so the
// conjunction is realizable exactly when every part is. Undecided when a part
// is and no other part is unrealizable.
template <NodeType node>
static result<bool> decide_ltl_aba_parts(const trefs& parts,
	int_t start_time, bool output)
{
	result<bool> r;
	struct part_scope {
		~part_scope() { ltl_compositional_part = false; }
	} restore;
	ltl_compositional_part = true;
	LOG_DEBUG << "Conjunction split into " << parts.size()
		<< " parts sharing no output, decided one by one: "
		<< LOG_VAL(parts);
	auto sc = r.open("compositional");
	r.report().count("ltl_compositional_parts", parts.size());
	std::vector<report> undecided;
	bool unrealizable = false;
	for (tref part : parts) {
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
static result<bool> decide_ltl_aba_realizable(tref fm, int_t start_time,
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

	// Backstop: a `wff_semantic_neg`, `A` or `E` that reaches
	// here was not handled by reduce_ctl_star_to_ltl (direct callers such
	// as preferences.h skip the reduction entirely). None has a
	// propositional encoding -- the skeleton would flatten it to "1" --
	// and A/E left in place could bounce back into is_tau_formula_sat's
	// CTL* branch forever. Refuse rather than answer wrongly.
	if (has_ctl_star_operators<node>(fm)) {
		return r.with_error(code::solver_error,
		    "CTL* operators (A / E / semantic negation) reached the LTL "
		    "realizability check without a CTL* reduction; route the "
		    "formula through is_tau_formula_sat");
	}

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
		const bool parts_first = ltl_compositional_param
			|| stream_positions<node>(fm) > ltl_split_verdict_above;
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
static bool past_testers_predict_inputs(tref fm) {
	using tau = tree<node>;
	const auto& f = tau::get(fm);
	return f.find_top([](tref n) {
			const auto& t = tau::get(n);
			return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
				&& past_operands_read_ahead<node>(t[0]); })
		&& f.find_top([](tref n) { return io_var_direction<node>(n) == 1; });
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
static tref output_reads_before_start_as_constants(tref fm,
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
static result<tref> strategy_constants_condition(tref fm,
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
static result<tref> game_constants_condition(tref fm, bool exact,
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
	// as is_ltl_aba_realizable reads it (ltl_decided_formula): a formula
	// of past operators only holds at every step
	if (has_past_operators<node>(fm)
		&& !tau::get(fm).find_top(is_future_temporal_quantifier<node>))
		fm = always_of_bare_conjuncts<node>(fm);
	// the identities is_ltl_aba_realizable applies first
	bool_carrier_scope<node> carrier(fm);
	if (ltl_past_over_future_rewrite)
		fm = rewrite_past_over_future<node>(fm, true);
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
	// won over BDD codes that read no constant: the game is won for every
	// value of the constants
	const auto* st = dynamic_cast<formula_strategy<node>*>(won.get());
	if (!st) return r.with_value(exact ? nullptr : tau::_T());
	// won on regions that keep their quantifiers and give moves, which
	// they do only over atoms that read no constant: won for every value
	if (dynamic_cast<const closed_formula_strategy<node>*>(st))
		return r.with_value(tau::_T());
	if (!st->won_init) return r.with_value(nullptr);
	data_quantifier<node> dq;
	tref q = dq.before_start(st->won_init->get());
	tref condition = q ? dq.eliminate(q) : nullptr;
	r.append(std::move(dq.rep));
	if (condition) LOG_DEBUG << "The values of the constants the game is "
		"won for: " << LOG_FM(condition);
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
	report kept;
	append_rejected_candidate(kept, "the strategy of the abstraction is not "
		"shown to win on the data for some values of the constants",
		TAU_TO_STR(fm), std::move(*abstraction_tried));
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
static tref build_balanced(std::vector<tref> fms, bool conj) {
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
static bool strategy_formula_refused(tref fm, size_t states,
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
static result<tref> encode_mealy_warmup(const ltl_aba_solution<node>& sol,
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
static result<tref> mealy_as_safety_formula(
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
// ltl_past_testers_by_environment, hidden from it. @p future_as_written
// tells whether the formula as given, before those identities, had a future
// operator: its scope is decided on it (ltl_decided_formula).
template <NodeType node>
static result<std::tuple<tref, std::optional<ltl_aba_solution<node>>,
                  std::vector<std::string>>>
ltl_strategy_as_safety_formula(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy, bool synthesize,
	bool* unrealizable, bool predicts, bool future_as_written)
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
			// The compiled formula carries the Boolean structure around
			// each S. A tau spec must hold at every step, so the obligation
			// is G(compiled).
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

	// A pure-past spec rerouted here (no lookback of its own) is an
	// invariant, as on the fast path: every step, not only step 0. A past
	// operator over a future one, as in `H (F a)`, compiles to a tree
	// without game operators but is not pure past: it is asked at its
	// start, as the decision reads it (decide_ltl_aba_realizable). The
	// scope is that of the formula as written, as in the decision
	// (ltl_decided_formula): an identity that removes the only future
	// operator, as `O (G χ)` = `G χ` does in `H ([t = 0] && (O (G χ) <->
	// G χ))`, leaves a remainder that still holds at step 0 alone, and
	// held at every step it would be unrealizable where the decision
	// found it realizable.
	if (!future_as_written
		&& !realizability_has_game_operators<node>(std::get<0>(since_trigger))
		&& !tau::get(fm).find_top(is_future_temporal_quantifier<node>))
		fm = wrap_always(fm);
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
	bool* unrealizable)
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
	// decision does. Whether the formula holds at every step is read
	// before them, on the formula as written (ltl_decided_formula).
	const bool future_as_written = tau::get(fm).find_top(
		is_future_temporal_quantifier<node>) != nullptr;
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
		data_strategy, synthesize, unrealizable, false, future_as_written);
	auto owned = ltl_strategy_as_safety_formula<node>(fm, data_strategy,
		synthesize, unrealizable, true, future_as_written);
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
		data_strategy, synthesize, unrealizable, false, future_as_written));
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
	bool exact_reduction = true;

	// Same input contract as api::realizable: a formula, or a spec whose
	// main part is one; a term is no formula to decide.
	if (!fm || !(tau::get(fm).is(tau::wff) || (tau::get(fm).is(tau::spec)
		&& (tt(fm) | tau::main | tau::wff | tt::ref))))
	{
		return r.with_error(code::invalid_argument, "Invalid formula");
	}

	// A/E/- have no skeleton of their own (the tester variant would flatten
	// them to "1"): reduce like is_tau_formula_sat does (or refuse, via a
	// result<T> error, where no sound encoding exists) before explaining
	// anything.
	// TODO: unlike is_ltl_aba_realizable's fast path, this does not also require has_no_boolean_combs_of_models
	//
	// A refusal here is undecided, not a decided verdict.  Nothing is
	// printed to `out` for it; the detail text is merged into `r`'s report alongside a fresh
	// UNKNOWN-branded summary (same shape as is_tau_formula_sat's CTL*
	// branch, satisfiability.tmpl.h), and the caller (ltl_cmd) prints the
	// whole report exactly once.
	// The verdict below comes from the same procedure `realizable` runs,
	// which decides the normalized formula and reduces after it: do both in
	// that order here, or the two commands answer from different atoms.
	// The always statements form one always part with one warm-up, as in
	// every other decision procedure.
	fm = flatten_always_conjuncts<node>(fm);
	// the explanation goes on with the unnormalized formula when this
	// fails
	fm = normalize_or_keep<node>(r, fm, "the formula could not be normalized");
	if (has_ctl_star_operators<node>(fm)) {
		auto reduction_r = reduce_ctl_star_deciding<node>(fm);
		if (!reduction_r.has_value()) {
			// the error of the reduction says why it has none
			r.merge(std::move(reduction_r));
			return pass_on_no_verdict(r);
		}
		auto& reduction = *reduction_r;
		out << "CTL* reduced to LTL: "
			<< tau::get(reduction.ltl_formula).to_str() << "\n";
		fm = reduction.ltl_formula;
		exact_reduction = reduction.exact;
	}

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
		if (!decide && !realizable && !exact_reduction) {
			return r.with_error(code::solver_error,
				messages::unknown_ctl_star_e_witness);
		}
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
				tref safety = std::get<0>(full.value());
				r.merge(std::move(full));
				if (data) out << "\nExecution plays the strategy of the "
					"data game\n";
				else if (safety) out << "\nSafety formula: "
					<< tau::get(safety).to_str() << "\n";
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

// ── CTL* operators detection ─────────────────────────────────────────────────

/** @internal @copydoc has_ctl_star_operators @endinternal */
template <NodeType node>
bool has_ctl_star_operators(tref fm) {
	using tau = tree<node>;
	return cached_find_top<node>(fm, [](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tau::wff_A || nt == tau::wff_E
		    || nt == tau::wff_semantic_neg;
	});
}

// ── CTL* → LTL reduction ────────────────────────────────────────────────────
//
// A restricted form of the Bloem/Schewe/Khalimov reduction
// (arXiv:1711.10636), kept SOUND for synthesis at the price of completeness:
//
//   1. Bottom-up traversal of the CTL* formula tree, tracking the polarity
//      of each node and whether it is reachable from the root only through
//      universal contexts (∧, G/always, A).
//   2. `E χ` in POSITIVE polarity: fresh witness output w_i replaces E χ.
//      With input streams, one direction output per input names the value
//      w_i's branch takes next, and G(w_i[t-1] → (G follow → N(χ'))) pins
//      χ' to that branch (shift_one_step). Without inputs, or when χ' has
//      no one-step unfolding (a past operator inside), G(w_i → χ') is added
//      instead: it ranges over ALL paths, so w_i asserts `A χ'`, which
//      implies `E χ` on a non-empty tree; with inputs that is stricter than
//      E, the reduction is not exact, and an UNREALIZABLE verdict is
//      undecided. An E with inputs that may be opened at more than one step
//      (under G, ...) has witness paths that meet; with one set of
//      directions they follow the same one from there, which CTL* does not
//      ask, so that reduction is exact for a realizable verdict only, and
//      `by_tableau` keeps one set per state of a tableau of χ instead
//      (encode_e_by_tableau), which is exact.
//   3. `A χ` in positive polarity inside a universal context: at the root
//      state (and at every state reachable only through ∧/G from it)
//      "all paths satisfy χ" IS the synthesis semantics of χ itself, so
//      A χ reduces to χ'. `G(A φ) ≡ G φ` over a strategy tree because every
//      path from an inner node is a suffix of a root path.
//   4. Everything else -- A or E in negative polarity (under ¬, on the left
//      of →, either side of ↔/⊕, in a conditional's guard), A under an
//      existential/eventual context (∨, F, sometimes, U, ...), and a `-φ`
//      under a data quantifier -- has no sound encoding here and is
//      REFUSED with a result<T> error. The caller (reduce_ctl_star_to_ltl)
//      first folds every other `-φ` to a constant and, on a refusal,
//      retries on the NNF form, where ¬A χ = E ¬χ and ¬E χ = A ¬χ turn
//      negative quantifiers positive. `A χ` is not rewritten as `¬E¬χ`:
//      that gives `¬w ∧ G(w → ¬χ)`, which every strategy satisfies by
//      holding w false.
//   5. The final LTL formula is: translated_root ∧ ⋀_i G(w_i → χ_i')

namespace ctl_star_detail {

// Counter for generating unique witness variable names. One per
// thread -- it is reset at the start of every reduction, and two
// concurrent reductions on a shared counter would hand out duplicate or
// skipped witness names.
static thread_local int witness_counter = 0;

// A fresh witness output name, `w_<n>`.
inline std::string fresh_witness_name() {
	return "w_" + std::to_string(witness_counter++);
}

// Reset counter for each new reduction
inline void reset_witness_counter(int first = 0) {
	witness_counter = first;
}

} // namespace ctl_star_detail

// One-step unfolding: `shift_one_step(χ)` read at t+1 says what χ says at t.
// Each temporal case is the expansion law of its operator (`G φ = φ ∧ X G φ`,
// `φ U ψ = ψ ∨ (φ ∧ X(φ U ψ))`, ...) with the now-part shifted one step into
// the past and the future part left where it is, so no next-step operator is
// needed. Atoms shift their lookback by one, and a time constraint its
// numeral (`[t op k]` at t is `[t op k+1]` at t+1); a fixed-time atom names
// the same step whatever the position, so it stays. Past operators have no
// lookback form here and are refused.
template <NodeType node>
static result<tref> shift_one_step(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(fm);
	if (!t.has_child()) return r.with_value(fm);
	const auto& op = t[0];
	const auto nt = op.value.nt;
	auto N = [&](tref x) { return shift_one_step<node>(x); };
	switch (nt) {
	case tau::wff_t: case tau::wff_f: return r.with_value(fm);
	case tau::wff_neg: {
		TAU_TRY(tref a, N(op.child(0)));
		return r.with_value(tau::build_wff_neg(a));
	}
	case tau::wff_and: case tau::wff_or: {
		// N-ary: every child, not only the first two
		TAU_TRY(tref acc, N(op.child(0)));
		for (size_t i = 1; i < op.children_size(); ++i) {
			TAU_TRY(tref b, N(op.child(i)));
			acc = nt == tau::wff_and ? tau::build_wff_and(acc, b)
				: tau::build_wff_or(acc, b);
		}
		return r.with_value(acc);
	}
	case tau::wff_imply:
	case tau::wff_rimply: case tau::wff_equiv: case tau::wff_xor: {
		TAU_TRY(tref a, N(op.child(0)));
		TAU_TRY(tref b, N(op.child(1)));
		switch (nt) {
		case tau::wff_imply:  return r.with_value(tau::build_wff_imply(a, b));
		case tau::wff_rimply: return r.with_value(tau::build_wff_rimply(a, b));
		case tau::wff_equiv:  return r.with_value(tau::build_wff_equiv(a, b));
		default:              return r.with_value(tau::build_wff_xor(a, b));
		}
	}
	case tau::wff_conditional: {
		TAU_TRY(tref c, N(op.child(0)));
		TAU_TRY(tref a, N(op.child(1)));
		TAU_TRY(tref b, N(op.child(2)));
		return r.with_value(tau::build_wff_conditional(c, a, b));
	}
	case tau::wff_always: {     // G φ = φ ∧ X G φ
		TAU_TRY(tref a, N(op.child(0)));
		return r.with_value(tau::build_wff_and(a, fm));
	}
	case tau::wff_sometimes: {  // F φ = φ ∨ X F φ
		TAU_TRY(tref a, N(op.child(0)));
		return r.with_value(tau::build_wff_or(a, fm));
	}
	case tau::wff_until: {      // φ U ψ = ψ ∨ (φ ∧ X(φ U ψ))
		TAU_TRY(tref a, N(op.child(0)));
		TAU_TRY(tref b, N(op.child(1)));
		return r.with_value(tau::build_wff_or(b,
			tau::build_wff_and(a, fm)));
	}
	case tau::wff_weak_until: { // φ W ψ = ψ ∨ (φ ∧ X(φ W ψ))
		TAU_TRY(tref a, N(op.child(0)));
		TAU_TRY(tref b, N(op.child(1)));
		return r.with_value(tau::build_wff_or(b,
			tau::build_wff_and(a, fm)));
	}
	case tau::wff_release: {    // φ R ψ = ψ ∧ (φ ∨ X(φ R ψ))
		TAU_TRY(tref a, N(op.child(0)));
		TAU_TRY(tref b, N(op.child(1)));
		return r.with_value(tau::build_wff_and(b,
			tau::build_wff_or(a, fm)));
	}
	case tau::wff_since: case tau::wff_trigger:
		return r.with_error(code::unsupported_operation,
			"a past operator (S / T) under E has no one-step unfolding: "
			"the witness path cannot be pinned by directions");
	case tau::wff_ex: case tau::wff_all:
		return r.with_error(code::unsupported_operation,
			"a data quantifier under E has no one-step unfolding");
	case tau::constraint: {
		const auto& c = op[0];
		trefs ch;
		for (tref x : c.get_children()) ch.push_back(tau::get(x).is(tau::num)
			? tau::get_num(tau::get(x).get_num() + 1) : x);
		return r.with_value(tau::get(tau::wff,
			tau::get(tau::constraint, tau::get(c.value, ch))));
	}
	default: {
		auto io = tau::get(fm).select_top(is_child<node, tau::io_var>);
		return r.with_value(shift_io_vars_in_fm<node>(fm, io, 1));
	}
	}
}

// ── tableau of an E's path formula ──────────────────────────────────────────
//
// An E asked at several steps of a path has a witness path from each, and
// two of them meet wherever one passes the other's start. They can follow
// the same directions from a meeting node exactly when they owe the same
// obligations there, so the directions are kept per obligation set, the
// states of a GPVW tableau of χ (Gerth/Peled/Vardi/Wolper): a chain of
// witness paths in one state merges, chains in two states do not.

namespace ctl_star_detail {

// One way to meet a set of obligations at a node: the literals it asks
// there, and the obligations it leaves from the next node on.
struct tableau_cover {
	trefs lits;
	trefs next;
	trefs expanded; // formulas already unfolded on the way to this cover
};

// How translate_ctl_star encodes an E asked at several steps: through the
// tableau of its path formula, or, cheaper, with one set of directions,
// which `shared` records -- exact for a realizable verdict only.
struct mode {
	bool by_tableau = false;
	bool shared = false;
};

// The tableau of a path formula χ: its obligation sets other than the
// empty one, the covers of {χ} and of each set, and its eventualities.
struct tableau {
	std::vector<trefs> states;
	std::vector<tableau_cover> root_covers;
	std::vector<std::vector<tableau_cover>> covers;
	trefs eventualities;
};

} // namespace ctl_star_detail

template <NodeType node>
static bool contains_tree(const trefs& v, tref f) {
	return std::ranges::any_of(v, [&](tref g) {
		return tree<node>::subtree_equals(g, f); });
}

template <NodeType node>
static void push_unique_tree(trefs& v, tref f) {
	if (!contains_tree<node>(v, f)) v.push_back(f);
}

// The covers of the obligations `todo` on top of `cur`, appended to `out`:
// a formula without a temporal operator is a literal of the node, and each
// temporal operator unfolds by its expansion law. F and U are the
// eventualities: their postponing cover keeps them in `next`. False for a
// formula the tableau does not read (a past operator, or a quantifier over a
// temporal one), or past `cap` covers (0 = unlimited).
template <NodeType node>
static bool tableau_covers(trefs todo, ctl_star_detail::tableau_cover cur,
	std::vector<ctl_star_detail::tableau_cover>& out, size_t cap)
{
	using tau = tree<node>;
	while (!todo.empty()) {
		tref f = todo.back();
		todo.pop_back();
		const auto& t = tau::get(f);
		if (t.equals_T()) continue;
		if (t.equals_F()) return true; // this branch has no cover
		if (contains_tree<node>(cur.expanded, f)) continue;
		cur.expanded.push_back(f);
		if (!t.find_top(is_temporal_quantifier<node>)) {
			push_unique_tree<node>(cur.lits, f);
			continue;
		}
		if (!t.has_child()) return false;
		const auto& op = t[0];
		auto branch = [&](trefs now, trefs later) {
			trefs td = todo;
			td.insert(td.end(), now.begin(), now.end());
			auto c = cur;
			for (tref x : later) push_unique_tree<node>(c.next, x);
			return tableau_covers<node>(std::move(td), std::move(c),
				out, cap);
		};
		switch (op.value.nt) {
		case tau::wff_and:
			for (size_t i = 0; i < op.children_size(); ++i)
				todo.push_back(op.child(i));
			continue;
		case tau::wff_or:
			for (size_t i = 0; i < op.children_size(); ++i)
				if (!branch({ op.child(i) }, {})) return false;
			return true;
		case tau::wff_always:       // G φ = φ ∧ X G φ
			todo.push_back(op.child(0));
			push_unique_tree<node>(cur.next, f);
			continue;
		case tau::wff_sometimes:    // F φ = φ ∨ X F φ
			return branch({ op.child(0) }, {}) && branch({}, { f });
		case tau::wff_until:        // φ U ψ = ψ ∨ (φ ∧ X(φ U ψ))
		case tau::wff_weak_until:
			return branch({ op.child(1) }, {})
				&& branch({ op.child(0) }, { f });
		case tau::wff_release:      // φ R ψ = ψ ∧ (φ ∨ X(φ R ψ))
			return branch({ op.child(1), op.child(0) }, {})
				&& branch({ op.child(1) }, { f });
		default:
			return false;
		}
	}
	if (cap && out.size() >= cap) return false;
	out.push_back(std::move(cur));
	return true;
}

// Index of the obligation set `s` in `states`; -1 for the empty set, which
// owes nothing, and for a set not there.
template <NodeType node>
static int tableau_index(const std::vector<trefs>& states, const trefs& s) {
	if (s.empty()) return -1;
	for (size_t i = 0; i < states.size(); ++i)
		if (states[i].size() == s.size() && std::ranges::all_of(s,
			[&](tref f) { return contains_tree<node>(states[i], f); }))
				return (int)i;
	return -1;
}

// tableau_index, adding a new non-empty set.
template <NodeType node>
static int tableau_state(std::vector<trefs>& states, const trefs& s) {
	if (s.empty()) return -1;
	if (int i = tableau_index<node>(states, s); i >= 0) return i;
	states.push_back(s);
	return (int)states.size() - 1;
}

// The tableau of the NNF path formula `chi`, or nullopt when a formula of it
// is one the tableau does not read or the states or the covers of a set
// pass `cap` (0 = unlimited).
template <NodeType node>
static std::optional<ctl_star_detail::tableau> build_tableau(tref chi,
	size_t cap)
{
	using tau = tree<node>;
	ctl_star_detail::tableau tab;
	if (!tableau_covers<node>({ chi }, {}, tab.root_covers, cap))
		return std::nullopt;
	for (const auto& c : tab.root_covers)
		tableau_state<node>(tab.states, c.next);
	for (size_t i = 0; i < tab.states.size(); ++i) {
		if (cap && tab.states.size() > cap) return std::nullopt;
		std::vector<ctl_star_detail::tableau_cover> cs;
		if (!tableau_covers<node>(tab.states[i], {}, cs, cap))
			return std::nullopt;
		for (const auto& c : cs) tableau_state<node>(tab.states, c.next);
		tab.covers.push_back(std::move(cs));
	}
	if (cap && tab.states.size() > cap) return std::nullopt;
	for (tref e : tau::get(chi).select_all([](tref n) {
		const auto& t = tree<node>::get(n);
		return t.child_is(tau::wff_sometimes)
			|| t.child_is(tau::wff_until); }))
		push_unique_tree<node>(tab.eventualities, e);
	return tab;
}

// The constraints of `E χ`, witnessed by `witness` (w at t-lb), through the
// tableau of χ. A chain is the set of witness paths in one state at a node:
//   r_i      a chain in state i is here and owes states[i] from the child
//            it reaches by its directions d_i,<input> on;
//   start    w → some cover of {χ}: its literals now, its state recorded;
//   step     a chain in i reaching the child its directions name meets some
//            cover of states[i] there;
// and, when χ has eventualities, a Miyano-Hayashi breakpoint over the
// chains: z_i marks a chain still owing the eventuality of the round (the
// one-hot k_j), a round starts with every chain when none is left, and
// G F (none is left) rejects a chain postponing an eventuality forever.
template <NodeType node>
static void encode_e_by_tableau(const ctl_star_detail::tableau& tab,
	const std::string& wname, tref witness, size_t carrier_tid,
	const std::vector<std::pair<std::string, size_t>>& inputs,
	std::vector<std::pair<std::string, tref>>& constraints,
	std::vector<std::string>& witnesses, std::vector<size_t>& witness_types)
{
	using tau = tree<node>;
	const size_t n = tab.states.size(), m = tab.eventualities.size();
	tref one = build_bf_t_type<node>(carrier_tid);
	auto bit = [&](const std::string& name, int_t back) {
		return tau::build_bf_eq(back == 0
			? build_out_var_at_t<node>(build_var_name<node>(name),
				carrier_tid, "t")
			: build_out_var_at_t_minus<node>(name, (size_t)back,
				carrier_tid), one);
	};
	auto output = [&](std::string name, size_t type) {
		witnesses.push_back(name);
		witness_types.push_back(type);
		return name;
	};
	std::vector<std::string> r(n), z(n), k(m > 1 ? m : 0);
	for (size_t i = 0; i < n; ++i) {
		r[i] = output(wname + "_r" + std::to_string(i), carrier_tid);
		if (m) z[i] = output(wname + "_z" + std::to_string(i),
			carrier_tid);
	}
	for (size_t j = 0; j < k.size(); ++j)
		k[j] = output(wname + "_k" + std::to_string(j), carrier_tid);
	std::vector<tref> follow(n, tau::_T());
	for (size_t i = 0; i < n; ++i)
		for (const auto& [iname, itype] : inputs) {
			std::string d = output(wname + "_d" + std::to_string(i)
				+ "_" + iname, itype);
			follow[i] = tau::build_wff_and(follow[i], tau::build_bf_eq(
				build_in_var_at_t<node>(build_var_name<node>(iname),
					itype, "t"),
				build_out_var_at_t_minus<node>(d, 1, itype)));
		}
	auto r_at = [&](int i, int_t back) {
		return i < 0 ? tau::_T() : bit(r[(size_t)i], back);
	};
	auto z_at = [&](int i, int_t back) {
		return i < 0 ? tau::_T() : bit(z[(size_t)i], back);
	};
	// the cover meets the eventuality of the round, read at t-1
	auto meets_round = [&](const ctl_star_detail::tableau_cover& c) {
		tref any = tau::_F();
		for (size_t j = 0; j < m; ++j)
			if (!contains_tree<node>(c.next, tab.eventualities[j]))
				any = tau::build_wff_or(any,
					m == 1 ? tau::_T() : bit(k[j], 1));
		return any;
	};
	// some cover of `cs` met here; `from` the state the chain comes from
	auto some_cover = [&](const std::vector<ctl_star_detail::tableau_cover>&
		cs, int from)
	{
		tref any = tau::_F();
		for (const auto& c : cs) {
			const int to = tableau_index<node>(tab.states, c.next);
			tref e = r_at(to, 0);
			for (tref l : c.lits) e = tau::build_wff_and(e, l);
			if (m && from >= 0) e = tau::build_wff_and(e,
				tau::build_wff_imply(z_at(from, 1), tau::build_wff_or(
					z_at(to, 0), meets_round(c))));
			any = tau::build_wff_or(any, e);
		}
		return any;
	};
	auto always = [&](tref f) {
		constraints.emplace_back(wname, tau::build_wff_always(f));
	};
	always(tau::build_wff_imply(witness, some_cover(tab.root_covers, -1)));
	for (size_t i = 0; i < n; ++i)
		always(tau::build_wff_imply(
			tau::build_wff_and(r_at((int)i, 1), follow[i]),
			some_cover(tab.covers[i], (int)i)));
	if (!m || !n) return;
	auto none_left = [&](int_t back) {
		tref all = tau::_T();
		for (size_t i = 0; i < n; ++i)
			all = tau::build_wff_and(all,
				tau::build_wff_neg(z_at((int)i, back)));
		return all;
	};
	tref every_chain = tau::_T();
	for (size_t i = 0; i < n; ++i)
		every_chain = tau::build_wff_and(every_chain,
			tau::build_wff_imply(r_at((int)i, 0), z_at((int)i, 0)));
	always(tau::build_wff_imply(none_left(1), every_chain));
	if (k.size()) {
		tref one_hot = tau::_F(), at_most_one = tau::_T();
		tref advance = tau::_T(), hold = tau::_T();
		for (size_t j = 0; j < k.size(); ++j) {
			one_hot = tau::build_wff_or(one_hot, bit(k[j], 0));
			for (size_t l = j + 1; l < k.size(); ++l)
				at_most_one = tau::build_wff_and(at_most_one,
					tau::build_wff_neg(tau::build_wff_and(
						bit(k[j], 0), bit(k[l], 0))));
			advance = tau::build_wff_and(advance, tau::build_wff_equiv(
				bit(k[j], 0), bit(k[(j + k.size() - 1) % k.size()], 1)));
			hold = tau::build_wff_and(hold, tau::build_wff_equiv(
				bit(k[j], 0), bit(k[j], 1)));
		}
		always(tau::build_wff_and(one_hot, at_most_one));
		always(tau::build_wff_imply(none_left(1), advance));
		always(tau::build_wff_imply(tau::build_wff_neg(none_left(1)), hold));
	}
	always(tau::build_wff_sometimes(none_left(0)));
}

// Recursive bottom-up translation of a CTL* state/path formula to LTL.
// Witness constraints are accumulated in `constraints` (each is a G(w → χ) pair).
// New witness output names are accumulated in `witnesses`, their types in
// `witness_types`. `inputs` are the input streams (name, type) a direction
// output pins an E witness through; `exact` is cleared when an E witness is
// encoded over all paths, or may be opened at more than one step, so an
// UNREALIZABLE verdict is undecided.
// `positive`: polarity of `fm` in the root formula; `universal`: `fm` is
// reachable from the root only through ∧ / always / A (see the header
// comment above for why both matter); `recurring`: `fm` may have to hold
// at more than one step of a path.
template <NodeType node>
static result<tref> translate_ctl_star(tref fm,
		std::vector<std::pair<std::string, tref>>& constraints,
		std::vector<std::string>& witnesses,
		std::vector<size_t>& witness_types,
		const std::vector<std::pair<std::string, size_t>>& inputs,
		bool& exact, ctl_star_detail::mode& mode,
		bool positive = true, bool universal = true,
		bool recurring = false) {
	using tau = tree<node>;
	result<tref> r;
	const auto& t = tau::get(fm);
	if (!t.has_child()) { return r.with_value(fm); }

	size_t nt = t[0].value.get_nt();

	// Handle E χ: introduce witness output
	if (nt == tau::wff_E) {
		if (!positive) {
			return r.with_error(code::solver_error,
				"E in negative polarity has no sound LTL encoding "
				"here, because the witness constraint G(w -> chi) "
				"only bounds w from above, so a negated witness "
				"would be vacuous");
		}
		tref inner = t[0].child(0);
		// Recursively translate the inner path formula (positive,
		// but no longer a universal context: w marks SOME state).
		TAU_TRY(auto translated_inner, translate_ctl_star<node>(
			inner, constraints, witnesses, witness_types, inputs,
			exact, mode, true, false, recurring));
		// Create fresh witness variable
		std::string wname = ctl_star_detail::fresh_witness_name();
		// Build witness as a wff: (o_w_i[t] = 1) serves as the
		// propositional witness for the E-subformula.
		// We use the Boolean carrier's type for the witness output.
		size_t carrier_tid = get_ba_type_id<node>(
			bool_carrier_type<node>());
		witnesses.push_back(wname);
		witness_types.push_back(carrier_tid);
		tref bf_one = build_bf_t_type<node>(carrier_tid);
		// χ reading lookback L is first enforced at step L, as the clause
		// `E χ` would be, so `E χ` at t is stored at w[t-L]: the witness
		// literal then carries the lookback, which keeps it from firing
		// (or being asked) before the constraint below can reach it.
		const int_t lb = body_max_lookback<node>(translated_inner);
		auto w_at = [&](int_t back) {
			return tau::build_bf_eq(back == 0
				? build_out_var_at_t<node>(build_var_name<node>(wname),
					carrier_tid, "t")
				: build_out_var_at_t_minus<node>(wname, (size_t)back,
					carrier_tid), bf_one);
		};
		tref witness_wff = w_at(lb);

		// Asked at several steps, with inputs to steer: the directions are
		// kept per tableau state (see build_tableau), or shared.
		if (recurring && !inputs.empty() && !mode.by_tableau)
			mode.shared = true;
		else if (recurring && !inputs.empty()) {
			auto tab = build_tableau<node>(to_nnf<node>(translated_inner),
				ltl_ctl_star_tableau_max_states());
			if (tab) {
				encode_e_by_tableau<node>(*tab, wname, witness_wff,
					carrier_tid, inputs, constraints, witnesses,
					witness_types);
				return r.with_value(witness_wff);
			}
			append_rejected_candidate(r, "the path formula of an E asked "
				"at several steps has no tableau within "
				"--ltl-ctl-star-tableau-max-states; its witness paths "
				"share one set of directions",
				TAU_TO_STR(translated_inner), report{});
			mode.shared = true;
		}

		// With inputs, the witness path has to be pinned, or the
		// constraint would range over every input branch and the
		// witness would certify A χ. One direction output per input
		// stream names the value the witness path takes next, and the
		// constraint moves one step later (shift_one_step), where
		// "the path follows the directions from here on" is a plain
		// always: G(w[t-1] -> (G follow -> N(χ))).
		auto next_r = inputs.empty() ? result<tref>{}
			: shift_one_step<node>(translated_inner);
		if (!inputs.empty() && next_r.has_value()) {
			tref next = next_r.value();
			r.merge(std::move(next_r));
			// One direction set per E: the witness paths of two steps
			// meet at the later one and follow the same directions from
			// there, which CTL* does not ask, so only a realizable
			// verdict is exact then.
			if (recurring) exact = false;
			tref follow = tau::_T();
			for (const auto& [iname, itype] : inputs) {
				std::string dname = wname + "_d_" + iname;
				witnesses.push_back(dname);
				witness_types.push_back(itype);
				follow = tau::build_wff_and(follow,
					tau::build_bf_eq(
						build_in_var_at_t<node>(
							build_var_name<node>(iname),
							itype, "t"),
						build_out_var_at_t_minus<node>(
							dname, 1, itype)));
			}
			tref w_prev = w_at(lb + 1);
			constraints.emplace_back(wname, tau::build_wff_always(
				tau::build_wff_imply(w_prev,
					tau::build_wff_imply(
						tau::build_wff_always(follow),
						next))));
			return r.with_value(witness_wff);
		}
		if (!inputs.empty()) {
			// the witness path has no one-step unfolding: the
			// all-paths encoding below is the fallback
			append_rejected_candidate(r, "the witness path has no "
				"one-step unfolding", TAU_TO_STR(translated_inner),
				std::move(next_r).report());
		}
		// No input to steer (the tree is a single path, so A χ and
		// E χ agree), or χ has no one-step unfolding (a past operator
		// inside): the all-paths encoding, exact in the first case and
		// stricter than E in the second.
		if (!inputs.empty()) exact = false;
		constraints.emplace_back(wname, tau::build_wff_always(
			tau::build_wff_imply(witness_wff, translated_inner)));
		return r.with_value(witness_wff);
	}

	// Handle A χ: only where "all paths from here" coincides with the
	// all-paths synthesis semantics of the enclosing formula.
	if (nt == tau::wff_A) {
		if (!positive) {
			return r.with_error(code::solver_error,
				"A in negative polarity has no sound LTL encoding here");
		}
		if (!universal) {
			return r.with_error(code::solver_error,
				"A under an existential or eventual context (||, F, "
				"sometimes, U, R, W, S, T, E, conditional) is not "
				"soundly encodable without CTL* direction outputs; "
				"refusing rather than answering vacuously");
		}
		return translate_ctl_star<node>(t[0].child(0), constraints,
			witnesses, witness_types, inputs, exact, mode, true, true,
			recurring);
	}

	// A `-φ` still here sits under a data quantifier, which
	// resolve_semantic_negations does not fold through: the quantified
	// variable is free in φ.
	if (nt == tau::wff_semantic_neg) {
		return r.with_error(code::solver_error,
		    "semantic negation (-) under a data quantifier is not "
		    "implemented");
	}

	// For all other nodes, recursively translate children
	// Reconstruct the node with translated children
	auto& op = t[0];
	size_t nch = op.children_size();
	if (nch == 0) { return r.with_value(fm); }

	// Check if any child has CTL* operators
	bool has_ctl = false;
	for (size_t i = 0; i < nch; ++i) {
		if (has_ctl_star_operators<node>(op.child(i))) {
			has_ctl = true;
			break;
		}
	}
	if (!has_ctl) { return r.with_value(fm); }

	// Polarity / context of each child. Both-polarity connectives (↔, ⊕,
	// a conditional's guard) cannot host A/E soundly at all.
	std::vector<std::pair<bool,bool>> ctx(nch, {positive, false});
	// The operands that must hold at every step of a stretch: a G body,
	// the left of U/W, the right of R, the left of S, the right of T.
	std::vector<bool> rec(nch, recurring);
	switch (nt) {
	case tau::wff_always: rec[0] = true; break;
	case tau::wff_until: case tau::wff_weak_until: case tau::wff_since:
		rec[0] = true; break;
	case tau::wff_release: case tau::wff_trigger:
		if (nch == 2) rec[1] = true;
		break;
	default: break;
	}
	switch (nt) {
	case tau::wff_and:
	case tau::wff_always:
		for (auto& c : ctx) c = {positive, universal};
		break;
	case tau::wff_neg:
	case tau::wff_imply:
		ctx[0] = {!positive, false};
		break;
	case tau::wff_rimply:
		if (nch == 2) ctx[1] = {!positive, false};
		break;
	case tau::wff_equiv:
	case tau::wff_xor:
		for (size_t i = 0; i < nch; ++i) {
			if (has_ctl_star_operators<node>(op.child(i))) {
				return r.with_error(code::solver_error, messages::a_e_both_polarity_unsound);
			}
		}
		break;
	case tau::wff_conditional:
		if (has_ctl_star_operators<node>(op.child(0))) {
			return r.with_error(code::solver_error, messages::a_e_both_polarity_unsound);
		}
		break;
	default: // or, sometimes, F, U, R, W, S, T: positive, not universal
		break;
	}

	// Translate children and rebuild
	std::vector<tref> new_children;
	new_children.reserve(nch);
	for (size_t i = 0; i < nch; ++i) {
		TAU_TRY(auto child, translate_ctl_star<node>(op.child(i),
			constraints, witnesses, witness_types, inputs, exact,
			mode, ctx[i].first, ctx[i].second, rec[i]));
		new_children.push_back(child);
	}

	// Rebuild node with same operator but new children
	if (nch == 1) {
		// Unary operators: neg, sometimes, always
		switch (nt) {
		case tau::wff_neg:       return r.with_value(tau::build_wff_neg(new_children[0]));
		case tau::wff_sometimes: return r.with_value(tau::build_wff_sometimes(new_children[0]));
		case tau::wff_always:    return r.with_value(tau::build_wff_always(new_children[0]));
		default:                 break; // falls to the error below
		}
	} else if (nch == 2) {
		// Binary operators
		switch (nt) {
		case tau::wff_and:   return r.with_value(tau::build_wff_and(new_children[0], new_children[1]));
		case tau::wff_or:    return r.with_value(tau::build_wff_or(new_children[0], new_children[1]));
		case tau::wff_imply: return r.with_value(tau::build_wff_imply(new_children[0], new_children[1]));
		case tau::wff_equiv: return r.with_value(tau::build_wff_equiv(new_children[0], new_children[1]));
		case tau::wff_xor:   return r.with_value(tau::build_wff_xor(new_children[0], new_children[1]));
		case tau::wff_until:      return r.with_value(tau::build_wff_until(new_children[0], new_children[1]));
		case tau::wff_release:    return r.with_value(tau::build_wff_release(new_children[0], new_children[1]));
		case tau::wff_weak_until: return r.with_value(tau::build_wff_weak_until(new_children[0], new_children[1]));
		case tau::wff_since:      return r.with_value(tau::build_wff_since(new_children[0], new_children[1]));
		case tau::wff_trigger:    return r.with_value(tau::build_wff_trigger(new_children[0], new_children[1]));
		// rimply too: `phi <- E psi` must not keep its E untranslated,
		// which would collapse to "1" in the skeleton
		case tau::wff_rimply: return r.with_value(tau::build_wff_rimply(
					new_children[0], new_children[1]));
		default:             break;
		}
	} else if (nch == 3 && nt == tau::wff_conditional) {
		return r.with_value(tau::build_wff_conditional(
			new_children[0], new_children[1], new_children[2]));
	}
	// A silent identity here would leave embedded A/E/- untranslated in
	// any connective missing from the switches above; the survivor would
	// reach the skeleton (constant "1") or bounce between
	// is_tau_formula_sat and is_ltl_aba_realizable. Refuse instead.
	return r.with_error(code::solver_error,
		"translate_ctl_star found an unhandled connective with CTL* "
		"content in its subtree; the formula cannot be reduced to LTL",
		{{label::name, node::name(nt)}});
}

/** @internal @copydoc has_semantic_negation @endinternal */
// True iff the formula contains a `wff_semantic_neg` node.
template <NodeType node>
bool has_semantic_negation(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		return t[0].value.nt == tau::wff_semantic_neg;
	}) != nullptr;
}

// The check of a realizable verdict on the program `run` makes
// (ltl_self_check.h).
template <NodeType node>
result<bool> checked_realizable_verdict(tref program, tref fm,
	result<bool>&& verdict,
	const std::function<result<bool>()>& by_satisfiability = {});

// The most combinations of values of the variables a `-` over bound
// variables is decided for one by one (resolve_bound_semantic_negation):
// each is a game of its own.
inline constexpr size_t bound_semantic_negation_max_values = 256;

// The formula `-ψ` folds to when ψ reads `vars`, variables that data
// quantifiers around the `-` bind, and no other variable or constant. ψ's
// verdict may then depend on their values. A data quantifier reads as if it
// were eliminated, and over a type of finitely many values its expansion is
// the reference: each value is a parameter of ψ's game, and `-ψ` holds
// exactly at the values ψ is unrealizable for. So `-ψ` is T when ψ is
// realizable for no value and F when it is for every value, whatever the
// type; otherwise, when every variable has a type of finitely many values,
// it is the formula over the variables that names the values ψ loses for:
// the negation of the exact set of values the data game of ψ is won for
// (ltl_data_game_constants_condition), else the values ψ is decided
// unrealizable for one by one. Over a type of infinitely many values no
// expansion is the reference, and the mixed case is an error, as it is
// past bound_semantic_negation_max_values combinations. Each variable is an
// uninterpreted constant in ψ for the first questions: realizable asks
// whether some value wins, and ltl_constants_condition gives values that
// win (all of them when it gives every value). nullptr when ψ holds a node
// this fold leaves in place.
template <NodeType node>
static result<tref> resolve_bound_semantic_negation(tref psi,
	const trefs& vars)
{
	using tau = tree<node>;
	result<tref> r;
	auto binds_one = [&](tref n) {
		const auto& x = tau::get(n);
		if (!x.child_is(tau::wff_ex) && !x.child_is(tau::wff_all))
			return false;
		return std::ranges::any_of(vars, [&](tref v) {
			return tau::subtree_equals(x[0].first(), v); });
	};
	if (has_ctl_star_operators<node>(psi)
		|| tau::get(psi).find_top(is_uconst<node>)
		|| tau::get(psi).find_top(binds_one))
		return r.with_value(nullptr);
	subtree_map<node, tref> to_constants, to_vars;
	// the constant of each variable, as a term
	trefs constants;
	for (size_t i = 0; i < vars.size(); ++i) {
		constants.push_back(tau::build_bf_uconst("",
			"_sn" + std::to_string(i), find_ba_type<node>(vars[i])));
		to_constants.emplace(vars[i], tau::get(constants.back()).first());
		to_vars.emplace(tau::get(constants.back()).first(), vars[i]);
	}
	tref game = rewriter::replace<node>(psi, to_constants);
	LOG_DEBUG << "Semantic negation over bound variables, its operand "
		"with a constant per variable: " << LOG_FM(game);
	// A realizable verdict is checked on a run of the operand's program,
	// as for a `-` over a closed operand.
	{
		std::optional<data_game_reuse_scope<node>> reuse;
		if (ltl_self_check_steps() && !ltl_finite_semantics())
			reuse.emplace();
		TAU_TRY(bool some, checked_realizable_verdict<node>(game, game,
			is_ctl_star_realizable<node>(game, 0, false)));
		if (!some) {
			LOG_DEBUG << "The operand is realizable for no value: T";
			return r.with_value(tau::_T());
		}
	}
	auto cond = ltl_constants_condition<node>(game);
	tref won = cond.has_value() ? cond.value() : nullptr;
	report why = std::move(cond).report();
	std::optional<bool> every;
	if (won && tau::get(won).equals_T()) every = true;
	else if (won && !tau::get(won).equals_F()) {
		report closed;
		every = decide_closed_formula<node>(
			close_over_constants<node>(won, false), closed);
		if (closed.has_error()) every.reset();
		why.append(std::move(closed));
	}
	LOG_DEBUG << "Values the operand is realizable for: " << LOG_FM(won)
		<< ", every value: " << LOG_VAL(every);
	r.append(std::move(why));
	if (every && *every) return r.with_value(tau::_F());
	// ψ wins for some values. Where every variable has finitely many
	// values (is_finite_quantifier_over_time), `-ψ` is the set of values ψ
	// loses for, over the variables.
	const bool finite = std::ranges::all_of(vars, [](tref v) {
		const size_t type = find_ba_type<node>(v);
		return type && pack_first_value<node>(type) != nullptr; });
	// The set over the constants, read back over the variables; nullptr
	// when a constant is left in it.
	auto over_vars = [&](tref lost) -> tref {
		tref out = rewriter::replace<node>(lost, to_vars);
		return tau::get(out).find_top(is_uconst<node>) ? nullptr : out;
	};
	if (finite) {
		// The data game gives the exact set of values it is won for, a
		// formula over the constants, when it decides them at once.
		auto exact = ltl_data_game_constants_condition<node>(game);
		if (exact.has_value() && exact.value()
			&& !tau::get(exact.value()).find_top(is_quantifier<node>))
		{
			tref w = exact.value();
			tref lost = over_vars(tau::get(w).equals_T() ? tau::_F()
				: tau::get(w).equals_F() ? tau::_T()
				: tau::build_wff_neg(w));
			if (lost) {
				r.append(std::move(exact).report());
				LOG_DEBUG << "The values the operand is unrealizable "
					"for: " << LOG_FM(lost);
				return r.with_value(lost);
			}
		}
		append_rejected_candidate(r, "the data game gives no exact "
			"condition on the values", TAU_TO_STR(game),
			std::move(exact).report());
	}
	// The values of each variable, listed while their combinations are
	// at most bound_semantic_negation_max_values; empty past that.
	std::vector<trefs> values;
	size_t combinations = 1;
	for (size_t i = 0; finite && i < vars.size(); ++i) {
		const size_t type = find_ba_type<node>(vars[i]);
		trefs vs;
		for (tref c = pack_first_value<node>(type); c; ) {
			if (combinations * (vs.size() + 1)
				> bound_semantic_negation_max_values)
			{
				vs.clear();
				break;
			}
			vs.push_back(c);
			auto next = pack_next_value<node>(type, c);
			if (!next) { vs.clear(); break; }
			c = *next;
		}
		if (vs.empty()) { values.clear(); break; }
		combinations *= vs.size();
		values.push_back(std::move(vs));
	}
	if (finite && values.size() == vars.size()) {
		// One game per combination of values, the expansion itself: the
		// values ψ is unrealizable for, each as equalities of the
		// constants, which over_vars reads over the variables.
		trefs lost;
		std::vector<size_t> at(vars.size(), 0);
		for (size_t n = 0; n < combinations; ++n) {
			subtree_map<node, tref> to_values;
			trefs eqs;
			for (size_t i = 0; i < vars.size(); ++i) {
				tref c = values[i][at[i]];
				// the constant takes the place of the variable inside
				// the bf around it
				to_values.emplace(vars[i], tau::trim(c));
				eqs.push_back(tau::build_bf_eq(constants[i], c));
			}
			tref instance = rewriter::replace<node>(psi, to_values);
			std::optional<data_game_reuse_scope<node>> reuse;
			if (ltl_self_check_steps() && !ltl_finite_semantics())
				reuse.emplace();
			TAU_TRY(bool real, checked_realizable_verdict<node>(instance,
				instance, is_ctl_star_realizable<node>(instance, 0,
					false)));
			if (!real) lost.push_back(tau::build_wff_and(eqs));
			for (size_t i = vars.size(); i-- > 0; ) {
				if (++at[i] < values[i].size()) break;
				at[i] = 0;
			}
		}
		if (tref out = over_vars(build_balanced<node>(lost, false))) {
			LOG_DEBUG << "The values the operand is unrealizable for, "
				"one by one: " << LOG_FM(out);
			return r.with_value(out);
		}
	}
	if (finite) return r.with_error(code::solver_error, "UNKNOWN: the "
		"operand of a semantic negation `-` reads variables that data "
		"quantifiers around it bind, and is realizable for some of their "
		"values; the data game gives no exact set of those values, and "
		"they are not decided one by one within " + std::to_string(
			bound_semantic_negation_max_values) + " combinations",
		{ { label::value, truncate_for_message(TAU_TO_STR(psi)) } });
	return r.with_error(code::solver_error, "UNKNOWN: the operand of a "
		"semantic negation `-` reads a variable that a data quantifier "
		"around it binds, and is realizable for some value of it but not "
		"shown realizable for every value; over a type of infinitely many "
		"values `-` is decided over such a variable only when its operand "
		"is realizable for every value or for none", { { label::value,
		truncate_for_message(TAU_TO_STR(psi)) } });
}

// Folds every `-ψ` to a constant, or, over variables that data quantifiers
// around it bind, to a formula over them. `-ψ` is a closed statement about ψ's own
// game ("ψ has no winning system strategy"), decided by determinacy from ψ's
// realizability verdict. Under a temporal operator or a path quantifier it
// reads as "ψ, started fresh here, is unrealizable" -- the same game at every
// point, as a specification that starts later (a revision) reads its own
// lookback: what precedes its start is warm-up. `bound` holds the variables
// that data quantifiers around `fm` bind: a `-ψ` that reads some of them is
// folded by resolve_bound_semantic_negation. A `-` whose operand reads them
// and another free variable, one that fold leaves, and one under a node with
// a non-wff child are left in place; an error deciding some ψ is returned.
template <NodeType node>
static result<tref> resolve_semantic_negations(tref fm,
	const trefs& bound = {})
{
	using tau = tree<node>;
	result<tref> r;
	if (!has_semantic_negation<node>(fm)) return r.with_value(fm);
	const auto& t = tau::get(fm);
	if (!t.has_child()) return r.with_value(fm);
	const auto& op = t[0];
	auto nt = op.value.nt;
	if (nt == tau::wff_semantic_neg) {
		trefs reads;
		bool other = false;
		for (tref v : tau::get(op.child(0)).get_free_vars()) {
			if (tau::get(v).child_is(tau::io_var)) continue;
			auto b = std::ranges::find_if(bound, [&](tref x) {
				return tau::subtree_equals(x, v); });
			if (b == bound.end()) other = true;
			else if (std::ranges::none_of(reads, [&](tref x) {
				return tau::subtree_equals(x, *b); }))
				reads.push_back(*b);
		}
		if (!reads.empty()) {
			if (other) return r.with_value(fm);
			TAU_TRY(tref psi, resolve_semantic_negations<node>(
				op.child(0), bound));
			TAU_TRY(tref folded,
				resolve_bound_semantic_negation<node>(psi, reads));
			return r.with_value(folded ? folded : fm);
		}
		// A realizable ψ makes `-ψ` false: that T is checked as
		// `realizable` checks its own, on a run of ψ's program, which
		// plays the strategy of the verdict's data game.
		std::optional<data_game_reuse_scope<node>> reuse;
		if (ltl_self_check_steps() && !ltl_finite_semantics())
			reuse.emplace();
		TAU_TRY(bool real, checked_realizable_verdict<node>(op.child(0),
			op.child(0), is_ctl_star_realizable<node>(
				op.child(0), 0, false)));
		return r.with_value(real ? tau::_F() : tau::_T());
	}
	if (nt == tau::wff_ex || nt == tau::wff_all) {
		trefs inner = bound;
		inner.push_back(op.first());
		TAU_TRY(tref body, resolve_semantic_negations<node>(op.second(),
			inner));
		if (body == op.second()) return r.with_value(fm);
		// a body the fold left without the variable needs no quantifier
		if (tau::get(op.first()).is(tau::variable)
			&& std::ranges::none_of(tau::get(body).get_free_vars(),
			[&](tref v) { return tau::subtree_equals(v, op.first()); }))
			return r.with_value(body);
		return r.with_value(tau::get(t.value,
			tau::get(op.value, op.first(), body)));
	}
	trefs ch;
	bool changed = false;
	for (size_t i = 0; i < op.children_size(); ++i) {
		tref c = op.child(i);
		if (!tau::get(c).is(tau::wff)) return r.with_value(fm);
		TAU_TRY(tref f, resolve_semantic_negations<node>(c, bound));
		changed |= f != c;
		ch.push_back(f);
	}
	if (!changed) return r.with_value(fm);
	return r.with_value(tau::get(t.value, tau::get(op.value, ch)));
}

/** @internal @copydoc reduce_ctl_star_deciding @endinternal */
template <NodeType node>
result<ctl_star_reduction<node>> reduce_ctl_star_deciding(tref fm,
	int first_witness, int_t start_time, bool output,
	std::optional<bool>* decided)
{
	using tau = tree<node>;
	result<ctl_star_reduction<node>> r;
	LOG_TRACE << "reduce_ctl_star_deciding/fm: " << LOG_FM(fm);
	if (decided) decided->reset();
	TAU_TRY(auto reduction, reduce_ctl_star_to_ltl<node>(fm, false,
		first_witness));
	if (!reduction.shared_directions) return r.with_value(
		std::move(reduction));
	auto real = is_ltl_aba_realizable<node>(reduction.ltl_formula,
		start_time, output);
	if (!real.has_value()) {
		// a caller that asks for the verdict gets the failure; any other
		// keeps the reduction with shared directions
		if (decided) {
			r.merge(std::move(real));
			return r;
		}
		append_rejected_candidate(r, "the reduction with one set of "
			"directions per E is undecided", tau::get(fm).to_str(),
			std::move(real).report());
		return r.with_value(std::move(reduction));
	}
	if (real.value()) {
		r.merge(std::move(real));
		if (decided) *decided = true;
		return r.with_value(std::move(reduction));
	}
	// shared directions only lose: reduce again with the tableau
	LOG_DEBUG << "Reduction with shared E directions is unrealizable: "
		"reducing again by tableau";
	append_rejected_candidate(r, "one set of directions per E loses",
		tau::get(fm).to_str(), std::move(real).report());
	TAU_TRY(reduction, reduce_ctl_star_to_ltl<node>(fm, true,
		first_witness));
	return r.with_value(std::move(reduction));
}

/** @internal @copydoc is_ctl_star_realizable @endinternal */
template <NodeType node>
result<bool> is_ctl_star_realizable(tref fm, int_t start_time, bool output) {
	result<bool> r;
	if (!has_ctl_star_operators<node>(fm))
		return is_ltl_aba_realizable<node>(fm, start_time, output);
	// The reduction's witness constraints are decided over the atoms the
	// formula has: a contradiction the atoms still spell out separately
	// (`o1 = i1`, `o1 = 0`, `i1 = 1`) is one the oracle need not catch, so
	// normalize first, as api::realizable does before calling here.
	// the reduction runs on the unnormalized formula when this fails
	fm = normalize_or_keep<node>(r, fm, "the formula could not be normalized");
	std::optional<bool> decided;
	TAU_TRY(auto reduction, reduce_ctl_star_deciding<node>(fm, 0,
		start_time, output, &decided));
	bool real = decided.value_or(false);
	if (!decided) {
		TAU_TRY(real, is_ltl_aba_realizable<node>(
			reduction.ltl_formula, start_time, output));
	}
	// An E witness encoded without directions forces χ on every path from
	// its state, which is stricter than E; an unrealizable reduction then
	// says nothing about fm.
	if (!real && !reduction.exact) {
		return r.with_error(code::solver_error,
			messages::unknown_ctl_star_e_witness);
	}
	return r.with_value(real);
}

/** @internal @copydoc reduce_ctl_star_to_ltl @endinternal */
template <NodeType node>
result<ctl_star_reduction<node>> reduce_ctl_star_to_ltl(tref fm,
	bool by_tableau, int first_witness)
{
	using tau = tree<node>;
	result<ctl_star_reduction<node>> r;
	LOG_TRACE << "reduce_ctl_star_to_ltl/fm: " << LOG_FM(fm);
	if (ltl_finite_routing())
		return r.with_error(code::invalid_argument, "ltl-semantics finite "
			"reads LTLf, which has no path quantifiers A and E and no "
			"semantic negation -");

	// Resolved before the counter reset: deciding a `-ψ` runs a reduction
	// of its own.
	TAU_TRY(fm, resolve_semantic_negations<node>(fm));
	ctl_star_detail::reset_witness_counter(first_witness);

	// One direction output per input stream is what pins an E witness to
	// one branch; the streams are collected once, by name, so every E
	// steers the same tree.
	std::vector<std::pair<std::string, size_t>> inputs;
	for (tref v : tau::get(fm).select_all(is_child<node, tau::io_var>)) {
		tref iov = tau::trim(v);
		if (io_var_direction<node>(iov) != 1) continue;
		std::string name = get_var_name<node>(iov);
		if (std::ranges::none_of(inputs, [&](const auto& p) {
			return p.first == name; }))
			inputs.emplace_back(name, tau::get(v).get_ba_type());
	}

	std::vector<std::pair<std::string, tref>> constraints;
	std::vector<std::string> witnesses;
	std::vector<size_t> witness_types;
	bool exact = true;
	ctl_star_detail::mode mode{ by_tableau };

	auto translated_r = translate_ctl_star<node>(fm, constraints, witnesses,
		witness_types, inputs, exact, mode);
	if (!translated_r.has_value()) {
		// A or E in negative polarity has a positive dual (¬A χ = E ¬χ,
		// ¬E χ = A ¬χ); the NNF form is equivalent, so a successful
		// translation of it is as sound as one of fm.
		tref nnf = to_nnf<node>(fm);
		if (nnf && nnf != fm) {
			LOG_DEBUG << "No direct translation: translating the NNF "
				"form instead " << LOG_FM(nnf);
			constraints.clear();
			witnesses.clear();
			witness_types.clear();
			exact = true;
			mode = { by_tableau };
			ctl_star_detail::reset_witness_counter(first_witness);
			auto nnf_r = translate_ctl_star<node>(nnf, constraints,
				witnesses, witness_types, inputs, exact, mode);
			if (nnf_r.has_value()) {
				// the direct translation lost to the NNF form
				append_rejected_candidate(r, "the formula has no direct "
					"translation", TAU_TO_STR(fm),
					std::move(translated_r).report());
				translated_r = std::move(nnf_r);
			} else {
				// the NNF form failed too: a rejected candidate
				append_rejected_candidate(r, "the NNF form has no sound "
					"reduction either", TAU_TO_STR(nnf),
					std::move(nnf_r).report());
			}
		}
	}
	if (!translated_r.has_value()) {
		r.merge(std::move(translated_r));
		return r.with_error(code::solver_error,
			"the CTL* formula has no sound reduction to LTL");
	}
	tref translated = translated_r.value();
	r.merge(std::move(translated_r));

	// Build the conjunction: translated_root ∧ constraint_1 ∧ ... ∧ constraint_n
	tref result = translated;
	for (auto& [name, constraint] : constraints) {
		result = tau::build_wff_and(result, constraint);
	}

	LOG_DEBUG << "CTL* reduced to LTL with " << witnesses.size()
		<< " E witnesses (exact: " << LOG_VAL(exact) << ", "
		<< (by_tableau ? "by tableau" : "by shared directions") << ")";
	LOG_TRACE << "reduce_ctl_star_to_ltl/result: " << LOG_FM(result);
	return r.with_value(ctl_star_reduction<node>{result, witnesses,
		std::move(witness_types), exact, mode.shared});
}

} // namespace idni::tau_lang
