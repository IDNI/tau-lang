// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file gr1_step_provider.h
 * @brief Plays the strategy of a solved GR(1) game, one step at a time.
 */

#ifndef __IDNI__TAU__GR1_STEP_PROVIDER_H__
#define __IDNI__TAU__GR1_STEP_PROVIDER_H__

#include <memory>

#include "gr1.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "gr1_step_provider"

namespace idni::tau_lang {

/**
 * @brief Plays a GR(1) strategy: before the fixpoint's window each step's
 * outputs keep the run in the region of its step; from there on they move
 * the window toward the guarantee pursued, by the stages of the game, and
 * on to the next guarantee once it is met.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct gr1_step_provider : step_provider<node> {
	std::shared_ptr<const gr1_solution<node>> sol;
	gr1_shape<node> shape;
	/// The step the run starts at.
	int_t start = 0;
	/// The guarantee pursued.
	size_t j = 0;

	gr1_step_provider(std::shared_ptr<const gr1_solution<node>> s,
		gr1_shape<node> g, int_t from = 0)
		: sol(std::move(s)), shape(std::move(g)), start(from) {}

	result<std::optional<solution<node>>> produce(const trefs&,
		const assignment<node>& memory, int_t time_point, int_t) override
	{
		result<std::optional<solution<node>>> r;
		const int_t t = time_point;
		// the run's memory holds the streams of the spec only: the values
		// of the monitors come from what this provider chose
		assignment<node> values = memory;
		for (const auto& [var, value] : hidden) values.emplace(var, value);
		tref region;
		if (t < sol->anchor) {
			if (t < start || (size_t)(t - start) >= sol->prefix.size())
				return r.with_error(code::internal_error, "the GR(1) "
					"strategy has no region for step "
					+ std::to_string(t));
			TAU_TRY(region, gr1_region_at<node>(
				sol->prefix[(size_t)(t - start)], shape, t, t, values,
				true));
			LOG_DEBUG << "Step " << t << " before the fixpoint's window: "
				<< "its region";
		} else {
			tref target = sol->stages.win;
			if (t > sol->anchor) {
				TAU_TRY(auto rank, gr1_rank_of<node>(*sol, shape, j,
					values, t - 1, &pre_cache));
				TAU_TRY(target, gr1_next_target<node>(*sol, rank));
				if (rank.at_goal) j = (j + 1) % guarantees();
			}
			TAU_TRY(region, gr1_region_at<node>(target, shape,
				sol->time_point, t, values, true));
			LOG_DEBUG << "Step " << t << ": pursuing guarantee " << j;
		}
		TAU_TRY(auto out, solve_step_outputs<node>(region, t, found,
			ledger, memory, 0));
		if (!out) return r.with_error(code::internal_error, "no outputs "
			"keep the run in the winning region of the GR(1) game at "
			"step " + std::to_string(t));
		fill_free_hidden(*out, t);
		keep_hidden(*out, t);
		return r.with_value(std::move(out));
	}

	/// Every input of a step: the regions read the whole window.
	std::optional<trefs> read_set(const trefs& vars) const override {
		return vars;
	}
	size_t guarantees() const {
		return std::max<size_t>(1, shape.guarantees.size());
	}
	std::optional<size_t> strategy_state() const override { return j; }
	/// The window of the step before, which ranks the next move.
	int_t lookback() const override {
		return get_max_shift<node>(shape.io_vars) + 1;
	}
	int_t highest_fixed_step() const override {
		return std::max<int_t>(0, get_max_initial<node>(tree<node>::get(
			shape.initial).select_top(is_child<node,
				tree<node>::io_var>)));
	}
	// Gives a hidden output of step @p t that the region leaves free, such
	// as the warm-up marker of pin_written_warm_ups, its type's zero: a
	// later window reads it, and any value keeps the step in the region.
	void fill_free_hidden(solution<node>& out, int_t t) const {
		using tau = tree<node>;
		std::set<std::string> given;
		for (const auto& [var, value] : out)
			if (tref v = tau::trim(var); is_child<node>(v, tau::io_var))
				given.insert(get_var_name<node>(v));
		for (tref v : shape.io_vars) {
			if (tau::get(v)[0].is_input_variable()) continue;
			const std::string name = get_var_name<node>(v);
			if (given.contains(name) || !(is_reserved_stream_name(name)
				|| name.starts_with("w_ps"))) continue;
			const size_t type = tau::get(v).get_ba_type();
			out.emplace(build_out_var_at_n<node>(name, t, type),
				typed_default_constant<node>(type));
			given.insert(name);
		}
	}
	// Keeps the values of the hidden streams @p out gives, those of the
	// steps the window still reads.
	void keep_hidden(const solution<node>& out, int_t t) {
		using tau = tree<node>;
		const int_t oldest = t - lookback();
		for (auto it = hidden.begin(); it != hidden.end();)
			if (get_io_time_point<node>(tau::trim(it->first)) < oldest)
				it = hidden.erase(it);
			else ++it;
		for (const auto& [var, value] : out) {
			tref v = tau::trim(var);
			if (!is_child<node>(v, tau::io_var)) continue;
			const std::string name = get_var_name<node>(v);
			if (is_reserved_stream_name(name) || name.starts_with("w_ps"))
				hidden[var] = value;
		}
	}
	// the values of the hidden streams, by their keys in memory
	assignment<node> hidden;
	// the backward steps of the stages, by stage
	subtree_map<node, tref> pre_cache;

	void reset() override {
		hidden.clear();
		j = 0;
		found.clear();
		ledger = fresh_element_ledger{};
	}
	/// A revision would need the game solved again from the current window.
	bool revisable() const override { return false; }
	void collect_live_refs(std::unordered_set<tref>& keep) const override {
		auto add = [&](tref f) { if (f) keep.insert(f); };
		add(sol->stages.win);
		for (const auto& yj : sol->stages.y) for (tref y : yj) add(y);
		for (const auto& xj : sol->stages.x)
			for (const auto& xs : xj) for (tref x : xs) add(x);
		for (tref p : sol->prefix) add(p);
		add(shape.safety);
		add(shape.initial);
		for (const auto& c : shape.clauses) add(c.body);
		for (tref f : shape.guarantees) add(f);
		for (tref f : shape.assumptions) add(f);
		for (tref f : shape.monitors) add(f);
		for (tref f : shape.io_vars) add(f);
		for (const auto& [var, value] : hidden) add(var), add(value);
		for (const auto& [x, p] : pre_cache) add(x), add(p);
	}

	// values chosen at earlier steps, the latest last
	std::vector<htref> found;
	// keeps the fresh values of successive steps from growing
	fresh_element_ledger ledger;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__GR1_STEP_PROVIDER_H__
