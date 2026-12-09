// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The strategy of a solved GR(1) game: the rank of a window of the run and
// the region the next window must enter.

#include "gr1.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "gr1_strategy"

namespace idni::tau_lang {

/** @internal @copydoc gr1_region_at @endinternal */
template <NodeType node>
result<tref> gr1_region_at(tref region, const gr1_shape<node>& shape,
	int_t time_point, int_t t, const subtree_map<node, tref>& memory, bool open_now)
{
	using tau = tree<node>;
	result<tref> r;
	const int_t first = time_point - get_max_shift<node>(shape.io_vars);
	tref moved = t == time_point ? region
		: shift_state_io_vars<node>(region, first, t - time_point);
	subtree_map<node, tref> values;
	for (tref v : tau::get(moved).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t at = get_io_time_point<node>(v);
		const bool input = tau::get(v)[0].is_input_variable();
		// a position before step 0, a frozen constant's, is chosen with
		// the first outputs
		if (open_now && ((at == t && !input) || at < 0)) continue;
		const std::string name = get_var_name<node>(v);
		const size_t type = tau::get(v).get_ba_type();
		auto it = memory.find(input ? build_in_var_at_n<node>(name, at, type)
			: build_out_var_at_n<node>(name, at, type));
		if (it == memory.end())
			return r.with_error(code::internal_error, "the GR(1) "
				"strategy reads the unknown value of " + name + " at "
				"step " + std::to_string(at));
		values.emplace(v, tau::trim(it->second));
	}
	return r.with_value(rewriter::replace<node>(moved, values));
}

namespace gr1_detail {

// Whether @p region holds at the window of the run ending at @p t.
template <NodeType node>
result<bool> holds_at(tref region, const gr1_shape<node>& shape, int_t tp,
	int_t t, const subtree_map<node, tref>& memory)
{
	using tau = tree<node>;
	result<bool> r;
	TAU_TRY(tref closed, gr1_region_at<node>(region, shape, tp, t, memory,
		false));
	TAU_TRY(tref n, normalize_non_temp<node>(closed));
	if (tau::get(n).equals_T()) return r.with_value(true);
	if (tau::get(n).equals_F()) return r.with_value(false);
	return r.with_error(code::solver_error, "the GR(1) strategy cannot "
		"read a region at the values of the run",
		{{label::value, truncate_for_message(TAU_TO_STR(n))}});
}

} // namespace gr1_detail

/** @internal @copydoc gr1_rank_of @endinternal */
template <NodeType node>
result<gr1_rank> gr1_rank_of(const gr1_solution<node>& sol,
	const gr1_shape<node>& shape, size_t j, const subtree_map<node, tref>& memory,
	int_t t, subtree_map<node, tref>* pre_cache)
{
	using tau = tree<node>;
	using gr1_detail::holds_at;
	result<gr1_rank> r;
	LOG_TRACE << "gr1_rank_of/j: " << j;
	LOG_TRACE << "gr1_rank_of/t: " << t;
	const int_t tp = sol.time_point;
	auto holds = [&](tref f) { return holds_at<node>(f, shape, tp, t, memory); };
	TAU_TRY(bool in_win, holds(sol.stages.win));
	if (!in_win) return r.with_error(code::internal_error,
		"the run left the winning region of the GR(1) game");
	gr1_rank rank;
	rank.j = j;
	const std::set<std::pair<std::string, int_t>> none;
	// a stage's backward step is the same at every step of a run
	auto pre = [&](tref x) -> result<tref> {
		if (pre_cache)
			if (auto it = pre_cache->find(x); it != pre_cache->end())
				return result<tref>{}.with_value(it->second);
		auto p = controllable_pre<node>(x, shape.io_vars, none, tp);
		if (pre_cache && p.has_value()) pre_cache->emplace(x, p.value());
		return p;
	};
	tref goal = j < shape.guarantees.size() ? shape.guarantees[j]
		: tau::_T();
	TAU_TRY(tref goal_at, fm_at_time_point<node>(goal, shape.io_vars, tp));
	TAU_TRY(bool meets, holds(goal_at));
	if (meets) {
		TAU_TRY(tref pre_win, pre(sol.stages.win));
		TAU_TRY(bool keeps, holds(pre_win));
		if (keeps) {
			rank.at_goal = true;
			LOG_DEBUG << "Window at step " << t << " meets guarantee " << j;
			return r.with_value(rank);
		}
	}
	const auto& ys = sol.stages.y[j];
	for (size_t s = 1; s < ys.size(); ++s) {
		TAU_TRY(bool in, holds(ys[s]));
		if (!in) continue;
		rank.s = s;
		TAU_TRY(tref pre_lower, pre(ys[s - 1]));
		TAU_TRY(bool progress, holds(pre_lower));
		if (progress || sol.stages.x.empty() || sol.stages.x[j][s].empty()) {
			LOG_DEBUG << "Window at step " << t << ": stage " << s
				<< " of guarantee " << j << ", moving down";
			return r.with_value(rank);
		}
		const auto& xs = sol.stages.x[j][s];
		for (size_t i = 0; i < xs.size(); ++i) {
			TAU_TRY(bool waits, holds(xs[i]));
			if (!waits) continue;
			rank.i = i;
			LOG_DEBUG << "Window at step " << t << ": stage " << s
				<< " of guarantee " << j << ", waiting for assumption "
				<< i;
			return r.with_value(rank);
		}
		return r.with_error(code::internal_error, "a window of a GR(1) "
			"stage is in none of its layers");
	}
	return r.with_error(code::internal_error, "a window of the winning "
		"region of a GR(1) game has no stage");
}

/** @internal @copydoc gr1_next_target @endinternal */
template <NodeType node>
result<tref> gr1_next_target(const gr1_solution<node>& sol,
	const gr1_rank& rank)
{
	result<tref> r;
	if (rank.at_goal || rank.s == 0) return r.with_value(sol.stages.win);
	if (rank.i) return r.with_value(sol.stages.x[rank.j][rank.s][*rank.i]);
	return r.with_value(sol.stages.y[rank.j][rank.s - 1]);
}

/** @internal @copydoc gr1_counter_strategy_text @endinternal */
template <NodeType node>
result<std::string> gr1_counter_strategy_text(const gr1_solution<node>& env,
	const gr1_shape<node>& shape)
{
	using tau = tree<node>;
	result<std::string> r;
	const int_t tp = env.time_point;
	const int_t first = tp - get_max_shift<node>(shape.io_vars);
	const std::set<std::pair<std::string, int_t>> none;
	std::stringstream text;
	for (size_t j = 0; j < env.stages.y.size(); ++j)
		for (size_t s = 1; s < env.stages.y[j].size(); ++s) {
			// the next inputs that keep the play in the stage whatever
			// the outputs
			tref next = shift_state_io_vars<node>(env.stages.y[j][s],
				first, 1);
			next = universally_quantify_output_streams<node>(next,
				shape.io_vars, tp + 1, none);
			TAU_TRY(tref cond, normalize_non_temp<node>(next));
			text << "stage " << s << ", guarantee " << j
				<< ": next inputs with " << tau::get(cond) << "\n";
		}
	return r.with_value(text.str());
}

} // namespace idni::tau_lang
