// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TABLE_STEP_PROVIDER_TMPL_H__
#define __IDNI__TAU__TABLE_STEP_PROVIDER_TMPL_H__

#include <map>
#include <memory>
#include <set>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "interpreter"

namespace idni::tau_lang {

// True when every atom on an edge's template list is direct-decode shaped --
// the whole edge is then eligible for the atomless decode below instead of
// the general solution_with_max_update path.
template <NodeType node>
static bool ocltl_direct_decode_edge_eligible(const trefs& tmpls) {
	for (tref atom : tmpls)
		if (!atomless_disequality_shaped<node>(atom)) return false;
	return true;
}

// True for an output-direction io_var coordinate -- the only kind this
// decode may pick a value for; an input coordinate is the environment's
// to supply.
template <NodeType node>
static bool ocltl_is_output_coord(tref v) {
	using tau = tree<node>;
	const auto& tv = tau::get(v);
	return io_var_direction<node>(tv.child_is(tau::io_var)
		? tv.first() : v) != 1;
}

// Direct Prop-4/TABA-distinct-representatives decode for an eligible edge:
// grounds every template atom against committed memory/current inputs, then
// decides the step's new output coordinate(s) one at a time via
// solve_inequality_system_atomless, in first-appearance order (a mutual
// constraint naming two undecided coordinates is deferred to the second
// coordinate's turn, e.g. atomless2's o1[t]!=o2[t] forces o1 before o2).
//
// Grounds at time_point, not formula_time_point: during warm-up that keeps
// this the real constraint on the step being decided rather than a future
// position's. Any resulting negative-time (before-stream-start) references
// simply stay free -- only output-direction vars are tracked as `coords`
// below, so they become ordinary extra degrees of freedom for the solver.
// Post warm-up, time_point == formula_time_point, so this is a no-op there.
//
// Returns nullopt if some atom doesn't reduce to <=1 free output
// coordinate, or the system is unsatisfiable for this history; either way
// produce() falls back to the general path. An error means grounding a
// template or the atomless solver failed.
//
// `ledger` is this run's fresh_element_ledger, threaded into every solve so
// its cross-step exclusion fast path can engage; each decided coordinate is
// registered with it only once the whole edge succeeds, so a sibling
// coordinate of the SAME step still sees it as external.
template <NodeType node>
result<std::optional<solution<node>>> ocltl_direct_decode_edge(
	const trefs& tmpls, const assignment<node>& memory,
	int_t time_point, fresh_element_ledger& ledger)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;

	trefs grounded;
	grounded.reserve(tmpls.size());
	for (tref tmpl : tmpls) {
		TAU_TRY(tref updated,
			update_to_time_point<node>(tmpl, time_point));
		// an atom the committed values decide is no disequality left to
		// solve: a false one makes the edge unsat for this history
		tref g = rewriter::replace<node>(updated, memory);
		if (tau::get(g).equals_F()) return r.with_value(std::nullopt);
		if (!tau::get(g).equals_T()) grounded.push_back(g);
	}

	// New output coordinates to decide, in first-appearance order. A free
	// var that isn't one of THIS step's own output coordinates (wrong
	// direction, or a before-stream-start lookback reference only possible
	// during warm-up) is left out of `coords` and simply stays free below.
	trefs coords;
	auto coord_index = [&](tref v) -> size_t {
		for (size_t i = 0; i < coords.size(); ++i)
			if (tau::subtree_equals(coords[i], v)) return i;
		coords.push_back(v);
		return coords.size() - 1;
	};
	for (tref g : grounded)
		for (tref v : get_free_vars<node>(g))
			if (ocltl_is_output_coord<node>(v)
				&& get_io_time_point<node>(v) == time_point)
				coord_index(v);

	return atomless_decode_coordinates<node>(grounded, coords, ledger);
}

/** @internal @copydoc table_step_provider::table_step_provider @endinternal */
template <NodeType node>
table_step_provider<node>::table_step_provider(
	codegen::strategy strat,
	std::vector<std::pair<std::string, tref>> input_atoms,
	std::vector<std::string> flag_outputs,
	std::vector<std::vector<std::vector<std::pair<std::string, tref>>>> edge_witnesses,
	std::vector<std::vector<trefs>> edge_witness_templates,
	std::vector<std::vector<std::vector<bool>>> edge_witness_template_is_counter,
	std::vector<int_t> step_guard_ks,
	std::optional<from_start> start)
	: state_(0)
{
	using tau = tree<node>;
	auto made = std::make_shared<baked>();
	baked& b = *made;
	b.strat_ = std::move(strat);
	b.flag_outputs_ = std::move(flag_outputs);
	b.carrier_tid_ = get_ba_type_id<node>(bool_carrier_type<node>());
	b.edge_witness_template_is_counter_
		= std::move(edge_witness_template_is_counter);
	b.step_guard_ks_ = std::move(step_guard_ks);
	if (start) {
		b.from_start_ = true;
		for (tref h : start->history) b.history_.push_back(tau::geth(h));
		b.lookback_ = start->lookback;
	}
	for (auto& [name, atom_ref] : input_atoms)
		b.input_atoms_.emplace_back(std::move(name), tau::geth(atom_ref));
	b.edge_witnesses_.reserve(edge_witnesses.size());
	for (auto& state_edges : edge_witnesses) {
		auto& out_state = b.edge_witnesses_.emplace_back();
		out_state.reserve(state_edges.size());
		for (auto& edge : state_edges) {
			auto& out_edge = out_state.emplace_back();
			out_edge.reserve(edge.size());
			for (auto& [name, val] : edge)
				out_edge.emplace_back(std::move(name), tau::geth(val));
		}
	}
	b.edge_witness_templates_.reserve(edge_witness_templates.size());
	b.edge_direct_decode_eligible_.reserve(edge_witness_templates.size());
	for (auto& state_edges : edge_witness_templates) {
		auto& out_state = b.edge_witness_templates_.emplace_back();
		out_state.reserve(state_edges.size());
		auto& elig_state = b.edge_direct_decode_eligible_.emplace_back();
		elig_state.reserve(state_edges.size());
		for (auto& edge : state_edges) {
			auto& out_edge = out_state.emplace_back();
			out_edge.reserve(edge.size());
			for (tref tmpl : edge) out_edge.push_back(tau::geth(tmpl));
			bool eligible = !edge.empty()
				&& ocltl_direct_decode_edge_eligible<node>(edge);
#ifdef LOG_DEBUG
			// LOG_* is only defined when linked against the interpreter;
			// an emitted artifact includes this file standalone.
			if (!edge.empty() && !eligible)
				LOG_DEBUG << "Edge falls back to solution_with_max_update, "
					"its template atoms are not a pure atomless "
					"inequality web";
#endif
			elig_state.push_back(eligible);
		}
	}
	state_ = b.strat_.initial_state;
	baked_ = std::move(made);
}

/** @internal @copydoc table_step_provider::live_probe_atoms @endinternal */
template <NodeType node>
trefs table_step_provider<node>::live_probe_atoms() const {
	trefs atoms;
	atoms.reserve(baked_->input_atoms_.size());
	for (auto& [name, a] : baked_->input_atoms_) atoms.push_back(a->get());
	for (auto& state_edges : baked_->edge_witness_templates_)
		for (auto& edge_tmpls : state_edges)
			for (auto& h : edge_tmpls) atoms.push_back(h->get());
	return atoms;
}

namespace table_step_detail {

// program::run_table stops each list at its last nonempty edge. A
// provider built directly can omit the whole list, including its states.
template <typename T>
const std::vector<T>& edge_items(
	const std::vector<std::vector<std::vector<T>>>& rows, size_t state, size_t edge)
{
	static const std::vector<T> empty;
	if (state >= rows.size() || edge >= rows[state].size()) return empty;
	return rows[state][edge];
}

// The same guard slots determine which inputs to ask for and which
// atoms to evaluate. Step guards and flag outputs follow the input atoms.
inline void for_each_compared_input(const codegen::edge& e, size_t n, auto visit) {
	for (size_t k = 0; k < n && k < e.guard.size(); ++k)
		if (e.guard[k]) visit(k);
}

} // namespace table_step_detail

/** @internal @copydoc table_step_provider::produce @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> table_step_provider<node>::produce(
	const trefs&, const assignment<node>& memory,
	int_t time_point, int_t formula_time_point)
{
	using tau = tree<node>;
	using namespace table_step_detail;
	result<std::optional<solution<node>>> r;

	// Guard bits: one per baked input atom, evaluated fresh against the
	// memory the interpreter just committed this step's raw inputs into,
	// followed by one per step guard -- a deterministic time_point >= k
	// check, not a free choice, but matched the same way since the strategy
	// never gets to pick it (see step_guard_ks_'s doc comment).
	// In the from_start mode the values before step 0 come first, and
	// every atom is read at the step played.
	if (baked_->from_start_ && !before_ready_) {
		if (!baked_->history_.empty()) {
			trefs parts;
			for (const auto& h : baked_->history_) parts.push_back(h->get());
			TAU_TRY(auto sol, nearest_step_outputs<node>(
				tau::build_wff_and(parts), 0));
			if (!sol) return r.with_assert_check_error(
				code::internal_error, "the values before step 0 of the "
				"strategy have no solution");
			for (const auto& [k, v] : *sol)
				before_.emplace_back(tau::geth(k), tau::geth(v));
		}
		before_ready_ = true;
	}
	assignment<node> merged;
	const assignment<node>* mem = &memory;
	if (!before_.empty()) {
		merged = memory;
		for (const auto& [k, v] : before_) merged.emplace(k->get(), v->get());
		mem = &merged;
	}
	const int_t at = baked_->from_start_ ? time_point : formula_time_point;
	const size_t n = baked_->input_atoms_.size();
	const size_t m = baked_->step_guard_ks_.size();
	// Initially mark the atoms the state's guards compare; the others are not read.
	auto ap = std::make_unique<bool[]>(n + m);
	if (baked_->from_start_ && state_ < baked_->strat_.edges.size())
		for (const auto& e : baked_->strat_.edges[state_])
			for_each_compared_input(e, n, [&](size_t k) { ap[k] = true; });
	for (size_t k = 0; k < n; ++k) {
		if (baked_->from_start_ && !ap[k]) continue;
		auto ev = r.merge_take(evaluate_atom<node>(
			baked_->input_atoms_[k].second->get(), *mem, at));
		// An undecided guard atom cannot be defaulted to false: the
		// table strategy would then pick an edge on a guess instead
		// of the atom's actual truth.
		if (!ev) {
			// the atom's own error says why: a give-up keeps its code,
			// and a nested unsat is no refutation of the step
			demote_errors_with_code(r.report(), code::unsat);
			const code failed = last_error_code(r.report())
				.value_or(code::internal_error);
			return r.with_error(failed,
				"a table-strategy guard atom could not be decided");
		}
		ap[k] = *ev;
	}
	for (size_t k = 0; k < m; ++k)
		ap[n + k] = time_point >= baked_->step_guard_ks_[k];
	const codegen::edge* e = codegen::strategy_step(baked_->strat_, state_, ap.get());
	if (!e) return r.with_assert_check_value(std::nullopt);

	solution<node> result;
	// Flag outputs: read straight off the matched edge's guard, materialized
	// the same way the interpreter's own solve path fills a state bit.
	for (size_t k = 0; k < baked_->flag_outputs_.size(); ++k) {
		std::int8_t g = e->guard[n + m + k];
		if (g == 0) continue;  // don't-care: interpreter default-zeros it
		tref val = pack_value_constant<node>(baked_->carrier_tid_, g == 1 ? 1 : 0);
		tref key = build_out_var_at_n<node>(
			baked_->flag_outputs_[k], time_point, baked_->carrier_tid_);
		result.emplace(key, val);
	}

	const auto& state_edges = baked_->strat_.edges[state_];
	const size_t edge_idx = (size_t)(e - state_edges.data());

	// Witness/data outputs baked for this specific edge.
	for (const auto& [name, val] : edge_items(baked_->edge_witnesses_, state_, edge_idx)) {
		tref v = val->get();
		size_t vt = tau::get(v).get_ba_type();
		result.emplace(build_out_var_at_n<node>(name, time_point, vt), v);
	}

	// Input-dependent witness outputs: no bakeable constant exists, so
	// ground the edge's atom conjunction and solve for what remains, the
	// same way the solve provider does; step()'s shared commit block
	// decides what reaches memory/output.
	const auto& tmpls = edge_items(baked_->edge_witness_templates_, state_, edge_idx);
	if (!tmpls.empty()) {
		std::optional<solution<node>> ws;
		if (baked_->from_start_) {
			trefs grounded;
			grounded.reserve(tmpls.size());
			for (const auto& h : tmpls) {
				TAU_TRY(tref grounded_t,
					update_to_time_point<node>(h->get(), time_point));
				grounded.push_back(rewriter::replace<node>(
					grounded_t, *mem));
			}
			// a preference for the value before (`prev`) has none at step 0
			TAU_TRY(ws, solve_step_outputs<node>(tau::build_wff_and(grounded),
				time_point, memory, 0));
			if (!ws) return r.with_assert_check_error(code::internal_error,
				"no values satisfy the outputs of the strategy edge");
		} else if (baked_->edge_direct_decode_eligible_[state_][edge_idx]) {
			// The constructor records one eligibility bit per template list.
			trefs atoms;
			atoms.reserve(tmpls.size());
			for (const auto& h : tmpls) atoms.push_back(h->get());
			TAU_TRY(ws, ocltl_direct_decode_edge<node>(atoms, memory,
				time_point, ledger_));
		}
		if (!ws) {
			// Ineligible edge, or (defensively) an eligible one whose direct
			// decode failed at runtime -- the general path. Each template
			// atom grounds its own "t": a hoisted positional atom's
			// relativization means the counter's own absolute step
			// (time_point), everything else means formula_time_point --
			// they only diverge during lookback warmup (time_point <
			// formula_time_point), so this is a no-op split otherwise.
			const auto& is_counter = edge_items(
				baked_->edge_witness_template_is_counter_, state_, edge_idx);
			tref conj = nullptr;
			for (size_t k = 0; k < tmpls.size(); ++k) {
				bool is_ctr = k < is_counter.size() && is_counter[k];
				TAU_TRY(tref grounded, update_to_time_point<node>(tmpls[k]->get(),
					is_ctr ? time_point : formula_time_point));
				conj = conj ? tau::build_wff_and(conj, grounded) : grounded;
			}
			tref current = rewriter::replace<node>(conj, memory);
			auto normalized = normalize_non_temp<node>(current);
			if (normalized.has_value()) current = normalized.value();
			else {
				// Folded through the rejected-candidate pattern, so an
				// unnormalized fallback formula never turns this edge's
				// witness solve into a hard failure.
				append_rejected_candidate(r, "the witness conjunction did "
					"not normalize", tau::get(current).to_str(),
					std::move(normalized).report());
			}
			auto ws_r = solution_with_max_update<node>(current, time_point);
			if (!ws_r.has_value()) {
				// No fallback is left once this solve fails --
				// unlike the normalization above, this is the
				// edge's only attempt at a witness, so the
				// report stays an error.
				append_rejected_candidate(r, "the witness conjunction "
					"did not solve", tau::get(current).to_str(),
					std::move(ws_r).report(), false);
				// Reached only when the general path above ran and its solve
				// failed (the eligible direct-decode-succeeded path skips this
				// block entirely): a genuine failure to find a witness, kept
				// as the error already appended above.
				return r.with_assert_check_error(code::internal_error,
					"no witness could be computed for the strategy edge");
			}
			ws = std::move(ws_r).value();
		}
		for (const auto& [var, value] : *ws)
			result.emplace(var, value);
	}

	state_ = e->dst;
	return r.with_assert_check_value(std::move(result));
}

/** @internal @copydoc table_step_provider::read_set @endinternal */
template <NodeType node>
std::optional<trefs> table_step_provider<node>::read_set(const trefs& vars,
	const assignment<node>&, int_t) const
{
	using tau = tree<node>;
	if (!baked_->from_start_) return std::nullopt;
	std::set<std::string> names;
	auto add = [&](tref atom) {
		for (tref v : tau::get(atom).select_top(is_child<node, tau::io_var>))
			if (io_var_direction<node>(tau::trim(v)) == 1
				&& !is_io_initial<node>(v)
				&& get_io_var_shift<node>(v) == 0)
					names.insert(get_var_name<node>(v));
	};
	// the inputs the state's guards compare and its outputs are solved with
	if (state_ < baked_->strat_.edges.size())
		for (size_t j = 0; j < baked_->strat_.edges[state_].size(); ++j) {
			const auto& e = baked_->strat_.edges[state_][j];
			table_step_detail::for_each_compared_input(e, baked_->input_atoms_.size(),
				[&](size_t k) { add(baked_->input_atoms_[k].second->get()); });
			for (const auto& h : table_step_detail::edge_items(
				baked_->edge_witness_templates_, state_, j))
					add(h->get());
		}
	trefs out;
	for (tref v : vars)
		if (names.contains(get_var_name<node>(v))) out.push_back(v);
	return out;
}

/** @internal @copydoc table_step_provider::strategy_state @endinternal */
template <NodeType node>
std::optional<size_t> table_step_provider<node>::strategy_state() const {
	if (!baked_->from_start_) return std::nullopt;
	return state_;
}

/** @internal @copydoc table_step_provider::lookback @endinternal */
template <NodeType node>
int_t table_step_provider<node>::lookback() const {
	return baked_->from_start_ ? baked_->lookback_ : 0;
}

/** @internal @copydoc table_step_provider::place @endinternal */
template <NodeType node>
std::function<void()> table_step_provider<node>::place() {
	return [this, state = state_, before = before_, ready = before_ready_,
		reach = ledger_.reach()]() mutable
	{
		state_ = state;
		before_ = std::move(before);
		before_ready_ = ready;
		ledger_.forget_since(std::move(reach));
	};
}

/** @internal @copydoc table_step_provider::reset @endinternal */
template <NodeType node>
void table_step_provider<node>::reset() {
	state_ = baked_->strat_.initial_state;
	before_.clear();
	before_ready_ = false;
	ledger_ = fresh_element_ledger{};
}

/** @internal @copydoc make_table_provider @endinternal */
template <NodeType node>
result<std::pair<std::shared_ptr<table_step_provider<node>>,
	std::pair<int, int>>>
make_table_provider(const ltl_aba_solution<node>& given)
{
	using namespace codegen_detail;
	result<std::pair<std::shared_ptr<table_step_provider<node>>,
		std::pair<int, int>>> r;
	table_source<node> source(given);
	TAU_TRY_VOID(source.select(given));
	const auto& sol = source.refined ? *source.refined : given;

	table_layout table(sol.aut);
	TAU_TRY_VOID(prepare_table(sol, table));

	codegen::strategy strat;
	strat.num_states = sol.aut.num_states;
	strat.initial_state = sol.aut.initial_state;
	strat.num_inputs = table.inputs.size() + sol.step_guard_ks.size();
	std::vector<std::vector<trefs>> templates(strat.num_states);
	std::vector<std::vector<std::vector<bool>>> counters(strat.num_states);
	TAU_TRY_VOID(table.build_edges(strat.edges,
		[&](size_t s, codegen::edge&, const auto& lits) {
			auto& atoms = templates[s].emplace_back();
			auto& flags = counters[s].emplace_back();
			for (const auto& [name, p, positive] : lits) {
				atoms.push_back(positive ? p.atom : tree<node>::build_wff_neg(p.atom));
				flags.push_back(p.counter);
			}
			result<void> done;
			return done.with_value();
		}));

	std::optional<typename table_step_provider<node>::from_start> start;
	if (sol.data_game) start = { sol.history, source.bounds.first };
	auto provider = std::make_shared<table_step_provider<node>>(
		std::move(strat), std::move(table.inputs), std::move(table.flags),
		std::vector<std::vector<std::vector<std::pair<std::string, tref>>>>{},
		std::move(templates), std::move(counters),
		sol.step_guard_ks, std::move(start));
	return r.with_value(std::pair{ std::move(provider), source.bounds });
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TABLE_STEP_PROVIDER_TMPL_H__
