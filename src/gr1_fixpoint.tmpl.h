// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// solve_gr1, run_regions and decide_gr1: the GR(1) game over windows of the
// streams, its first steps, and the verdict.

#include "gr1.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "gr1_fixpoint"

namespace idni::tau_lang {

namespace gr1_detail {

inline bool gr1_over_cap(size_t steps) {
	return max_fixpoint_steps && steps > (size_t)max_fixpoint_steps;
}

// The closed formula of @p fm read at step @p t and before: every step from
// @p t down to 0 quantified as a step is, all inputs then some outputs, the
// earliest step outermost.
template <NodeType node>
tref close_steps(tref fm, const trefs& io_vars, int_t t) {
	const std::set<std::pair<std::string, int_t>> none;
	for (; t >= 0; --t) {
		fm = existentially_quantify_output_streams<node>(fm, io_vars, t,
			none);
		fm = universally_quantify_input_streams<node>(fm, io_vars, t,
			none);
	}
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
	if (pattern != gr1_pattern::nu_mu_nu)
		return r.with_error(code::unsupported_operation,
			"the environment's GR(1) fixpoint is not available");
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
	auto pre = [&](tref x) {
		return controllable_pre<node>(x, shape.io_vars, initials,
			time_point, mode);
	};
	bool undecided = false;
	auto impl = [&](tref a, tref b) {
		return fixpoint_implies<node>(r, a, b, &undecided);
	};
	auto stopped = [&]() -> std::optional<std::string> {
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
	tref z = safety;
	for (;;) {
		if (gr1_over_cap((size_t)sol.rounds + 1))
			return cap("outer");
		TAU_TRY(tref pre_z, pre(z));
		std::vector<std::vector<tref>> ys;
		trefs zs;
		for (size_t j = 0; j < goals.size(); ++j) {
			TAU_TRY(tref goal, normalize_non_temp<node>(
				tau::build_wff_and(goals[j], pre_z)));
			tref y = tau::_F();
			std::vector<tref> yj{ y };
			for (;;) {
				if (auto why = stopped())
					return r.with_error(code::solver_error, *why);
				if (gr1_over_cap(yj.size()))
					return cap("middle");
				TAU_TRY(tref pre_y, pre(y));
				TAU_TRY(tref next, normalize_non_temp<node>(
					tau::build_wff_and(safety,
						tau::build_wff_or(goal, pre_y))));
				// the middle fixpoint only grows
				if (impl(next, y)) break;
				if (undecided) continue;
				y = next, yj.push_back(y);
				LOG_DEBUG << "Guarantee " << j << ", stage "
					<< yj.size() - 1 << ": " << LOG_FM(y);
			}
			stages += yj.size();
			zs.push_back(y);
			ys.push_back(std::move(yj));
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

/** @internal @copydoc decide_gr1 @endinternal */
template <NodeType node>
result<std::optional<bool>> decide_gr1(tref fm, int_t start_time, bool output)
{
	using namespace gr1_detail;
	result<std::optional<bool>> r;
	if (gr1_route_param == "off") return r.with_value(std::nullopt);
	LOG_TRACE << "decide_gr1/fm: " << LOG_FM(fm);
	TAU_TRY(auto shape, recognize_gr1<node>(fm));
	if (!shape) return r.with_value(std::nullopt);
	// the window enters the fixpoint once every clause applies and every
	// literal at a fixed step is behind
	int_t anchor = std::max(get_max_shift<node>(shape->io_vars),
		get_max_initial<node>(io_vars_in<node>(shape->initial)) + 1);
	for (const auto& c : shape->clauses) anchor = std::max(anchor, c.start);
	anchor = std::max(anchor, start_time);
	const std::set<std::pair<std::string, int_t>> none;
	TAU_TRY(auto sol, solve_gr1<node>(*shape, none, anchor));
	sol.anchor = anchor;
	TAU_TRY(auto regions, run_regions<node>(sol.stages.win, *shape, anchor,
		start_time));
	sol.wins = regions.has_value();
	if (regions) sol.prefix = std::move(*regions);
	LOG_DEBUG << "GR(1) verdict: " << (sol.wins ? "realizable"
		: "unrealizable");
	if (output) LOG_INFO << (sol.wins ? "[gr1] REALIZABLE"
		: "[gr1] UNREALIZABLE");
	LOG_TRACE << "decide_gr1/result: " << LOG_VAL(sol.wins);
	return r.with_value(sol.wins);
}

} // namespace idni::tau_lang
