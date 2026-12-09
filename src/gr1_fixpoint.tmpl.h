// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// solve_gr1, run_regions and decide_gr1: the GR(1) game over windows of the
// streams, its first steps, and the verdict.

#include "gr1.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "gr1_fixpoint"

namespace idni::tau_lang {

namespace gr1_detail {

// The end of the time gr1-timeout gives one game, from now.
inline std::optional<std::chrono::steady_clock::time_point> gr1_deadline() {
	if (!gr1_timeout_param) return std::nullopt;
	return std::chrono::steady_clock::now()
		+ std::chrono::seconds(gr1_timeout_param);
}

inline bool gr1_over_cap(size_t steps) {
	return max_fixpoint_steps && steps > (size_t)max_fixpoint_steps;
}

// The closed formula of @p fm read at step @p t and before: every step from
// @p t down to 0 quantified as a step is, all inputs then some outputs, the
// earliest step outermost, and the positions before step 0 outside them.
template <NodeType node>
tref close_steps(tref fm, const trefs& io_vars, int_t t) {
	const std::set<std::pair<std::string, int_t>> none;
	for (; t >= 0; --t) {
		fm = existentially_quantify_output_streams<node>(fm, io_vars, t,
			none);
		fm = universally_quantify_input_streams<node>(fm, io_vars, t,
			none);
	}
	// the positions before step 0, a frozen constant's, were chosen
	// before the first input
	subtree_set<node> before;
	for (tref v : io_vars_in<node>(fm))
		if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0
			&& before.insert(v).second)
				fm = tree<node>::build_wff_ex(v, fm, false);
	return fm;
}

// The literals of @p initial, by the last step each reads.
template <NodeType node>
std::map<int_t, trefs> literals_by_step(tref initial) {
	std::map<int_t, trefs> by;
	if (!initial || tree<node>::get(initial).equals_T()) return by;
	for (tref c : get_cnf_wff_clauses<node>(initial))
		by[get_max_initial<node>(io_vars_in<node>(c))].push_back(c);
	return by;
}

} // namespace gr1_detail

/** @internal @copydoc solve_gr1 @endinternal */
template <NodeType node>
result<gr1_solution<node>> solve_gr1(const gr1_shape<node>& shape,
	const auto& initials, int_t time_point, gr1_pattern pattern,
	pre_mode mode)
{
	using tau = tree<node>;
	using namespace gr1_detail;
	result<gr1_solution<node>> r;
	LOG_TRACE << "solve_gr1/safety: " << LOG_FM(shape.safety);
	LOG_TRACE << "solve_gr1/time_point: " << time_point;
	auto at = [&](tref f) {
		return fm_at_time_point<node>(f, shape.io_vars, time_point);
	};
	TAU_TRY(tref safety_at, at(shape.safety));
	TAU_TRY(tref safety, normalize_non_temp<node>(safety_at));
	trefs goals;
	for (tref g : shape.guarantees) {
		TAU_TRY(tref g_at, at(g));
		goals.push_back(g_at);
	}
	if (goals.empty()) goals.push_back(tau::_T());
	trefs waits;
	for (tref a : shape.assumptions) {
		TAU_TRY(tref a_at, at(a));
		waits.push_back(tau::build_wff_neg(a_at));
	}
	auto pre = [&](tref x) {
		return controllable_pre<node>(x, shape.io_vars, initials,
			time_point, mode);
	};
	bool undecided = false;
	auto impl = [&](tref a, tref b) {
		return fixpoint_implies<node>(r, a, b, &undecided);
	};
	const auto deadline = gr1_deadline();
	auto stopped = [&]() -> std::optional<std::string> {
		if (deadline && std::chrono::steady_clock::now() > *deadline)
			return "solve_gr1: the GR(1) fixpoints passed gr1-timeout ("
				+ std::to_string(gr1_timeout_param) + " s)";
		if (!time_budget_exhausted().empty())
			return "the search stopped once a solver question went "
				"unanswered";
		if (undecided)
			return "the search stopped once a fixpoint implication "
				"went undecided";
		return std::nullopt;
	};

	// the cap of max-fixpoint-steps, worded as find_fixpoint_chi words it
	auto cap = [&](const char* loop) -> result<gr1_solution<node>> {
		return r.with_error(code::solver_error, std::string(
			"solve_gr1: the ") + loop + " fixpoint exceeded "
			+ std::to_string(max_fixpoint_steps)
			+ " steps without reaching a fixpoint, giving up; raise "
			"--max-fixpoint-steps (`set max-fixpoint-steps`, "
			"0 = unlimited) to decide this specification",
			{{label::limit, max_fixpoint_steps}});
	};
	gr1_solution<node> sol;
	sol.time_point = time_point;
	size_t stages = 0;
	if (pattern == gr1_pattern::mu_nu_mu) {
		// The complement, by De Morgan: the windows from which the mover
		// breaks the safety, or keeps some guarantee from recurring while
		// every assumption recurs.
		// One player moves every stream: the safety, the monitors'
		// definitions, is then no move of theirs to break but holds at
		// every window.
		const bool one_player = mode == pre_mode::single_player;
		tref broken = tau::_F();
		if (!one_player) {
			TAU_TRY(broken, normalize_non_temp<node>(
				tau::build_wff_neg(safety)));
		}
		tref within = one_player ? safety : tau::_T();
		trefs owed;
		for (tref w : waits) owed.push_back(tau::build_wff_neg(w));
		if (owed.empty()) owed.push_back(tau::_T());
		// y[j][s] and x[j][s]: the middle fixpoint for guarantee j and
		// its layers in outer round s, the environment's progress measure
		std::vector<std::vector<tref>> ys(goals.size(), { tau::_F() });
		std::vector<std::vector<std::vector<tref>>> xs(goals.size(),
			std::vector<std::vector<tref>>{ {} });
		tref z = tau::_F();
		for (;;) {
			if (gr1_over_cap((size_t)sol.rounds + 1)) return cap("outer");
			TAU_TRY(tref pre_z, pre(z));
			trefs zs;
			for (size_t j = 0; j < goals.size(); ++j) {
				TAU_TRY(tref away, normalize_non_temp<node>(
					tau::build_wff_or(tau::build_wff_neg(goals[j]),
						pre_z)));
				tref y = tau::_T();
				std::vector<tref> layers;
				for (size_t steps = 1;; ++steps) {
					if (auto why = stopped())
						return r.with_error(code::solver_error, *why);
					if (gr1_over_cap(steps)) return cap("middle");
					TAU_TRY(tref pre_y, pre(y));
					tref stay = tau::build_wff_and(away, pre_y);
					tref next = tau::_T();
					std::vector<tref> layer;
					for (size_t i = 0; i < owed.size(); ++i) {
						tref x = tau::_F();
						for (size_t k = 1;; ++k) {
							if (auto why = stopped())
								return r.with_error(
									code::solver_error, *why);
							if (gr1_over_cap(k)) return cap("inner");
							TAU_TRY(tref pre_x, pre(x));
							TAU_TRY(tref nx, normalize_non_temp<
								node>(tau::build_wff_or(broken,
								tau::build_wff_and(within,
								tau::build_wff_and(stay,
								tau::build_wff_or(owed[i],
									pre_x))))));
							// the innermost fixpoint only grows
							const bool fixed = impl(nx, x);
							x = nx;
							if (fixed || undecided) break;
						}
						layer.push_back(x);
						next = tau::build_wff_and(next, x);
					}
					TAU_TRY(next, normalize_non_temp<node>(next));
					layers = std::move(layer);
					// the middle fixpoint only shrinks
					if (impl(y, next)) break;
					if (undecided) continue;
					y = next;
				}
				++stages;
				zs.push_back(y);
				ys[j].push_back(y);
				xs[j].push_back(std::move(layers));
			}
			tref next_z = tau::_F();
			for (tref y : zs) next_z = tau::build_wff_or(next_z, y);
			TAU_TRY(next_z, normalize_non_temp<node>(next_z));
			++sol.rounds;
			// the outer fixpoint only grows
			const bool fixed = impl(next_z, z);
			if (auto why = stopped())
				return r.with_error(code::solver_error, *why);
			z = next_z;
			if (fixed) {
				sol.stages.y = std::move(ys);
				sol.stages.x = std::move(xs);
				break;
			}
		}
		sol.stages.win = z;
		r.report().count("gr1_rounds", (size_t)sol.rounds);
		r.report().count("gr1_stages", stages);
		LOG_DEBUG << "The environment's region after " << sol.rounds
			<< " rounds: " << LOG_FM(z);
		return r.with_value(std::move(sol));
	}
	tref z = safety;
	for (;;) {
		if (gr1_over_cap((size_t)sol.rounds + 1))
			return cap("outer");
		TAU_TRY(tref pre_z, pre(z));
		std::vector<std::vector<tref>> ys;
		std::vector<std::vector<std::vector<tref>>> xs;
		trefs zs;
		for (size_t j = 0; j < goals.size(); ++j) {
			TAU_TRY(tref goal, normalize_non_temp<node>(
				tau::build_wff_and(goals[j], pre_z)));
			tref y = tau::_F();
			std::vector<tref> yj{ y };
			std::vector<std::vector<tref>> xj{ {} };
			for (;;) {
				if (auto why = stopped())
					return r.with_error(code::solver_error, *why);
				if (gr1_over_cap(yj.size()))
					return cap("middle");
				TAU_TRY(tref pre_y, pre(y));
				tref reach = tau::build_wff_or(goal, pre_y);
				tref next;
				std::vector<tref> layer;
				if (waits.empty()) {
					TAU_TRY(next, normalize_non_temp<node>(
						tau::build_wff_and(safety, reach)));
				} else {
					// the innermost fixpoint: wait in safety while
					// assumption i is withheld
					next = tau::_F();
					for (size_t i = 0; i < waits.size(); ++i) {
						tref x = safety;
						for (size_t k = 1;; ++k) {
							if (auto why = stopped())
								return r.with_error(
									code::solver_error,
									*why);
							if (gr1_over_cap(k))
								return cap("inner");
							TAU_TRY(tref pre_x, pre(x));
							TAU_TRY(tref nx, normalize_non_temp<
								node>(tau::build_wff_and(
								safety, tau::build_wff_or(
								reach, tau::build_wff_and(
								waits[i], pre_x)))));
							// the innermost fixpoint only
							// shrinks
							const bool fixed = impl(x, nx);
							x = nx;
							if (fixed || undecided) break;
						}
						layer.push_back(x);
						next = tau::build_wff_or(next, x);
					}
					TAU_TRY(next, normalize_non_temp<node>(next));
				}
				// the middle fixpoint only grows
				if (impl(next, y)) break;
				if (undecided) continue;
				y = next, yj.push_back(y);
				xj.push_back(std::move(layer));
				LOG_DEBUG << "Guarantee " << j << ", stage "
					<< yj.size() - 1 << ": " << LOG_FM(y);
			}
			stages += yj.size();
			zs.push_back(y);
			ys.push_back(std::move(yj));
			xs.push_back(std::move(xj));
		}
		TAU_TRY(tref next_z, normalize_non_temp<node>(
			gr1_detail::conj<node>(zs)));
		++sol.rounds;
		LOG_DEBUG << "Outer round " << sol.rounds << ": " << LOG_FM(next_z);
		// the outer fixpoint only shrinks
		const bool fixed = impl(z, next_z);
		if (auto why = stopped())
			return r.with_error(code::solver_error, *why);
		z = next_z;
		if (fixed) {
			sol.stages.y = std::move(ys);
			sol.stages.x = std::move(xs);
			break;
		}
	}
	sol.stages.win = z;
	r.report().count("gr1_rounds", (size_t)sol.rounds);
	r.report().count("gr1_stages", stages);
	LOG_DEBUG << "Winning region after " << sol.rounds << " rounds: "
		<< LOG_FM(z);
	LOG_TRACE << "solve_gr1/win: " << LOG_FM(z);
	return r.with_value(std::move(sol));
}

/** @internal @copydoc run_regions @endinternal */
template <NodeType node>
result<std::optional<std::vector<tref>>> run_regions(tref region,
	const gr1_shape<node>& shape, int_t anchor, int_t start_time)
{
	using tau = tree<node>;
	using namespace gr1_detail;
	result<std::optional<std::vector<tref>>> r;
	LOG_TRACE << "run_regions/region: " << LOG_FM(region);
	LOG_TRACE << "run_regions/anchor: " << anchor;
	const std::set<std::pair<std::string, int_t>> none;
	auto literals = literals_by_step<node>(shape.initial);
	std::vector<tref> regions((size_t)std::max<int_t>(0, anchor - start_time));
	tref next = region;
	for (int_t t = anchor - 1; t >= start_time; --t) {
		// every input of step t + 1 admits outputs that keep the run
		tref q = existentially_quantify_output_streams<node>(next,
			shape.io_vars, t + 1, none);
		q = universally_quantify_input_streams<node>(q, shape.io_vars,
			t + 1, none);
		trefs parts{ q };
		for (const auto& c : shape.clauses)
			if (c.start <= t) {
				TAU_TRY(tref b, fm_at_time_point<node>(c.body,
					shape.io_vars, t));
				parts.push_back(b);
			}
		if (auto it = literals.find(t); it != literals.end())
			parts.insert(parts.end(), it->second.begin(),
				it->second.end());
		TAU_TRY(tref rt, normalize_non_temp<node>(conj<node>(parts)));
		LOG_DEBUG << "Region of step " << t << ": " << LOG_FM(rt);
		regions[(size_t)(t - start_time)] = rt;
		next = rt;
	}
	// the literals of the steps before the start hold there too
	trefs parts{ next };
	for (const auto& [t, ls] : literals)
		if (t < start_time) parts.insert(parts.end(), ls.begin(), ls.end());
	const int_t last = anchor > start_time ? start_time : anchor;
	TAU_TRY(tref closed, normalize_non_temp<node>(close_steps<node>(
		conj<node>(parts), shape.io_vars, last)));
	LOG_DEBUG << "The start of the run: " << LOG_FM(closed);
	if (tau::get(closed).equals_F()) return r.with_value(std::nullopt);
	if (!tau::get(closed).equals_T())
		return r.with_error(code::internal_error,
			"the start of a GR(1) run did not close to T or F",
			{{label::value, truncate_for_message(TAU_TO_STR(closed))}});
	return r.with_value(std::move(regions));
}

/** @internal @copydoc solve_gr1_spec @endinternal */
template <NodeType node>
result<std::optional<gr1_game<node>>> solve_gr1_spec(tref fm, int_t start_time,
	bool negations)
{
	using namespace gr1_detail;
	result<std::optional<gr1_game<node>>> r;
	LOG_TRACE << "solve_gr1_spec/fm: " << LOG_FM(fm);
	// the game reads infinite traces; LTLf keeps the ltlsynt route
	if (ltl_finite_semantics() || ltl_finite_decision)
		return r.with_value(std::nullopt);
	TAU_TRY(auto shape, recognize_gr1<node>(fm));
	// A formula with no input is realizable when some trace satisfies
	// it: when its negation is a GR(1) shape, that is the one player's
	// win of the negation's dual game. The plain implication keeps every
	// safety in a monitor, so each clause left holds on every trace.
	if (!shape && negations && !atom_has_any_input<node>(fm))
		if (tref neg = negate_temporal<node>(fm)) {
			struct plain_scope {
				std::string saved = gr1_implication_param;
				~plain_scope() { gr1_implication_param = saved; }
			} plain;
			gr1_implication_param = "plain";
			TAU_TRY(shape, recognize_gr1<node>(neg));
			// a safety clause or a literal of the negation that no
			// monitor holds would be hard where its violation is a win
			if (shape && shape->user_safety) shape.reset();
			if (shape) shape->negated = true;
		}
	if (!shape) return r.with_value(std::nullopt);
	// the window enters the fixpoint once every clause applies and every
	// literal at a fixed step is behind
	int_t anchor = std::max(get_max_shift<node>(shape->io_vars),
		get_max_initial<node>(io_vars_in<node>(shape->initial)) + 1);
	for (const auto& c : shape->clauses) anchor = std::max(anchor, c.start);
	anchor = std::max(anchor, start_time);
	const std::set<std::pair<std::string, int_t>> none;
	TAU_TRY(auto sol, shape->negated
		? solve_gr1<node>(*shape, none, anchor, gr1_pattern::mu_nu_mu,
			pre_mode::single_player)
		: solve_gr1<node>(*shape, none, anchor));
	sol.anchor = anchor;
	TAU_TRY(auto regions, run_regions<node>(sol.stages.win, *shape, anchor,
		start_time));
	sol.wins = regions.has_value();
	if (regions) sol.prefix = std::move(*regions);
	LOG_DEBUG << "GR(1) verdict: " << (sol.wins ? "realizable"
		: "unrealizable");
	gr1_game<node> game{ std::make_shared<const gr1_solution<node>>(
		std::move(sol)), std::move(*shape), start_time };
	return r.with_value(std::move(game));
}

namespace gr1_detail {

// A -> G with G split by output groups, each part keeping all of A, under
// ltl-compositional or above ltl_split_verdict_above stream positions. A
// reads no output, so the strategies of the parts, each writing its own
// outputs, together win A -> G exactly when each wins its part. nullopt
// when @p fm does not split or a part is undecided.
template <NodeType node>
result<std::optional<bool>> decide_by_parts(tref fm, int_t start_time) {
	using tau = tree<node>;
	result<std::optional<bool>> r;
	if (ltl_compositional_part) return r.with_value(std::nullopt);
	if (!ltl_compositional_param) {
		std::set<std::string> positions;
		for (tref v : io_vars_in<node>(fm))
			positions.insert(tau::get(v).to_str());
		if (positions.size() <= ltl_split_verdict_above)
			return r.with_value(std::nullopt);
	}
	for (const auto& [a, g] : implications_of<node>(fm)) {
		if (temporal_free<node>(a)) continue;
		bool reads_output = false;
		for (tref v : io_vars_in<node>(a))
			if (!tau::get(v).is_input_variable()) reads_output = true;
		if (reads_output) continue;
		const trefs parts = ltl_output_groups<node>(g);
		if (parts.size() < 2) continue;
		struct part_scope {
			~part_scope() { ltl_compositional_part = false; }
		} restore;
		ltl_compositional_part = true;
		LOG_DEBUG << "A -> G split into " << parts.size()
			<< " parts sharing no output: " << LOG_VAL(parts);
		auto sc = r.open("gr1_compositional");
		r.report().count("gr1_compositional_parts", parts.size());
		for (tref part : parts) {
			TAU_TRY(auto v, decide_gr1<node>(
				tau::build_wff_imply(a, part), start_time, false));
			if (!v) return r.with_value(std::nullopt);
			// one unrealizable part decides the implication
			if (!*v) return r.with_value(false);
		}
		return r.with_value(true);
	}
	return r.with_value(std::nullopt);
}

} // namespace gr1_detail

/** @internal @copydoc decide_gr1 @endinternal */
template <NodeType node>
result<std::optional<bool>> decide_gr1(tref fm, int_t start_time, bool output)
{
	result<std::optional<bool>> r;
	if (gr1_route_param == "off") return r.with_value(std::nullopt);
	LOG_TRACE << "decide_gr1/fm: " << LOG_FM(fm);
	TAU_TRY(auto split, gr1_detail::decide_by_parts<node>(fm, start_time));
	if (split) {
		if (output) LOG_INFO << (*split ? "[gr1] REALIZABLE"
			: "[gr1] UNREALIZABLE");
		LOG_TRACE << "decide_gr1/result: " << LOG_VAL(*split);
		return r.with_value(*split);
	}
	TAU_TRY(auto game, solve_gr1_spec<node>(fm, start_time, true));
	if (!game) return r.with_value(std::nullopt);
	const bool wins = game->solution->wins;
	if (output) LOG_INFO << (wins ? "[gr1] REALIZABLE"
		: "[gr1] UNREALIZABLE");
	// explain reads the environment's counter-strategy from the report
	if (!wins && ltl_witness_into_report && !game->shape.negated) {
		const std::set<std::pair<std::string, int_t>> none;
		auto env = solve_gr1<node>(game->shape, none,
			game->solution->time_point, gr1_pattern::mu_nu_mu,
			pre_mode::environment);
		auto text = env.has_value()
			? gr1_counter_strategy_text<node>(env.value(), game->shape)
			: result<std::string>{};
		if (env.has_value() && text.has_value())
			r.report().info("environment counter-strategy",
				{{label::value, text.value()}});
		else append_rejected_candidate(r, "no environment "
			"counter-strategy", "the GR(1) engine did not solve the "
			"environment's game", env.has_value()
				? std::move(text).report() : std::move(env).report());
	}
	LOG_TRACE << "decide_gr1/result: " << LOG_VAL(wins);
	return r.with_value(wins);
}

} // namespace idni::tau_lang
