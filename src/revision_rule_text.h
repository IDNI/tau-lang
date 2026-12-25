// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The rule of revision_rule.h on the texts of two rules: what the bodies of
// `always` statements ask at each step in, the same of the revised ones out, one
// for each group of outputs that belong together. A run plays it as it is.

#ifndef __IDNI__TAU__REVISION_RULE_TEXT_H__
#define __IDNI__TAU__REVISION_RULE_TEXT_H__

#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ltl_aba.h"
#include "revision_goal.h"
#include "revision_rule.h"
#include "revision_rule_codes.h"
#include "revision_rules.h"

namespace idni::tau_lang {

/// What revision_rule.h asks of regions, on formulas over a step and the steps
/// before it.
template <NodeType node>
struct rule_formulas : formula_regions<node>,
	orders_by_region<rule_formulas<node>, typename formula_regions<node>::region>
{
	using tau = tree<node>;
	using base = formula_regions<node>;
	using region = typename base::region;
	/// A value of an output: how many steps back, 0 for the step itself.
	struct read { size_t output; int_t back; };
	/// the outputs of @p rules by name and type, and the values before the step
	std::vector<std::pair<std::string, size_t>> outputs_named;
	std::vector<read> before;

	rule_formulas(const data_arena<node>& no_game, const trefs& rules)
		: base(no_game)
	{
		std::map<std::pair<std::string, size_t>, int_t> deepest;
		for (tref f : rules) for (tref v : reads(f))
			if (!is_input_stream<node>(v)) {
				int_t& most = deepest[name_of(v)];
				most = std::max(most, get_io_var_shift<node>(v));
			}
		for (const auto& [name, most] : deepest) {
			for (int_t k = 1; k <= most; ++k)
				before.push_back({ outputs_named.size(), k });
			outputs_named.push_back(name);
		}
	}

	// Each read is spelled as `later` spells it: a text can spell the read of a step
	// as another tree, and two trees are two values under a quantifier.
	region said(tref f) {
		const tref n = this->norm(shift_io_vars<node>(f, 0));
		return { n, n };
	}
	tref shown(const region& x) const { return x.shown; }
	report& rep() { return base::rep; }
	void tick() const { check_limits(); }
	region later(const region& x) {
		return on(x, [](tref f) { return shift_io_vars<node>(f, 1); });
	}
	region inputs(const region& x, bool some) {
		return over(x, some, [](tref v) { return is_input_stream<node>(v)
			&& !get_io_var_shift<node>(v); });
	}
	region outputs(const region& x, bool some) {
		return over(x, some, [](tref v) { return !is_input_stream<node>(v)
			&& !get_io_var_shift<node>(v); });
	}
	size_t step_outputs() const { return outputs_named.size(); }
	const std::string& name_of_output(size_t i) const {
		return outputs_named[i].first; }
	region output(const region& x, size_t i, bool some) {
		return at(x, { i, 0 }, some); }
	region other(const region& x, size_t i) {
		return on(x, [&](tref f) {
			tref one = nullptr;
			for (tref v : reads(f)) if (is(v, { i, 0 })) one = v;
			// what f does not read can be anything
			if (!one) return f;
			tref v = tau::build_variable(find_ba_type<node>(one));
			f = rewriter::replace<node>(f, subtree_map<node, tref>{
				{ one, v } });
			return this->norm(tau::build_wff_ex(v, build_wff_and<node>(f,
				tau::build_bf_neq(tau::get(tau::bf, v),
					tau::get(tau::bf, one))), false));
		});
	}
	size_t past_outputs() const { return before.size(); }
	size_t past_of(size_t i) const { return before[i].output; }
	region past(const region& x, size_t i) { return at(x, before[i], true); }
	/// Formulas do not tell which values come first.
	region first_outputs(const region& x) const { return x; }
	region first_met(const region& x) const { return x; }
	/// All values: which of them a step leads to is not worked out.
	region after(const region&) { return this->top(); }

private:
	static trefs reads(tref f) {
		return tau::get(f).select_top(is_child<node, tau::io_var>); }
	static std::pair<std::string, size_t> name_of(tref v) {
		return { get_var_name<node>(v), find_ba_type<node>(v) }; }

	template <typename F>
	region on(const region& x, F&& f) {
		tref asked = f(x.asked);
		return { asked, x.one() ? asked : f(x.shown) };
	}
	template <typename Which>
	region over(const region& x, bool some, Which&& which) {
		return on(x, [&](tref f) {
			trefs vars;
			for (tref v : reads(f)) if (which(v)
				&& std::ranges::none_of(vars, [&](tref w) {
					return tau::subtree_equals(w, v); })) vars.push_back(v);
			for (tref v : vars) f = this->dq.quantify(v, f, some);
			return this->norm(f);
		});
	}
	region at(const region& x, const read& of, bool some) {
		return over(x, some, [&](tref v) { return is(v, of); });
	}
	bool is(tref v, const read& of) const {
		return !is_input_stream<node>(v)
			&& get_io_var_shift<node>(v) == of.back
			&& name_of(v) == outputs_named[of.output];
	}
};

// Defined in interpreter.tmpl.h.
template <NodeType node>
static tref asked_at_step(tref c, const int_t u);

/// What a rule asks at a number of steps in a row; of the last of several, at every
/// step from there on.
struct asked_steps { tref asks; size_t steps = 1; };

/// What the always statement with the body @p body asks from step @p start on.
/// nullopt when a step before @p start is read by its number, or when a number of
/// steps in a row read the same one: the values a rule reads back do not tell what it
/// asks then.
template <NodeType node>
std::optional<std::vector<asked_steps>> asked_from(tref body, const int_t start) {
	using tau = tree<node>;
	auto reads = [](tref f) { return tau::get(f).select_top(
		is_child<node, tau::io_var>); };
	// the steps from which something else can be asked
	std::map<int_t, trefs> asked;
	for (int_t s : constraint_stretches<node>(trefs{ body }, start)) asked[s];
	for (tref v : reads(body)) if (is_io_initial<node>(v)) {
		const int_t at = get_io_time_point<node>(v);
		if (at >= start) asked[at];
		if (at >= start && at < std::numeric_limits<int_t>::max()) asked[at + 1];
	}
	for (auto it = asked.begin(); it != asked.end(); ++it) {
		const int_t s = it->first;
		const auto next = std::next(it);
		trefs conjuncts;
		::idni::tau_lang::gather_top_conjuncts<node>(
			asked_at_step<node>(body, s), conjuncts);
		for (tref c : conjuncts) {
			int_t last = -1;
			bool moves = false;
			for (tref v : reads(c)) if (!is_io_initial<node>(v)) moves = true;
				else last = std::max(last, get_io_time_point<node>(v));
			if (last < 0) {
				it->second.push_back(c);
				continue;
			}
			if (moves && (last > s || next == asked.end()
				|| next->first != s + 1)) return std::nullopt;
			// what reads fixed steps alone is asked at the last of them
			const int_t at = moves ? s : last;
			if (at < start) return std::nullopt;
			subtree_map<node, tref> back;
			for (tref v : reads(c)) if (is_io_initial<node>(v)) {
				const auto k = static_cast<size_t>(
					at - get_io_time_point<node>(v));
				const size_t type = tau::get(v).get_ba_type();
				tref name = get_var_name_node<node>(v);
				const bool in = is_input_stream<node>(v);
				back.emplace(v, tau::trim(!k
					? in ? build_in_var_at_t<node>(name, type)
						: build_out_var_at_t<node>(name, type)
					: in ? build_in_var_at_t_minus<node>(name, k, type)
						: build_out_var_at_t_minus<node>(name, k, type)));
			}
			asked[at].push_back(rewriter::replace<node>(c, back));
		}
	}
	std::vector<asked_steps> out;
	for (auto it = asked.begin(); it != asked.end(); ++it) {
		const auto next = std::next(it);
		out.push_back({ build_wff_and<node>(it->second), next == asked.end() ? 1
			: static_cast<size_t>(next->first - it->first) });
	}
	return out;
}

/// The time variable of the first of @p rules that reads a stream at the step.
template <NodeType node>
tref time_variable_of(const trefs& rules) {
	using tau = tree<node>;
	for (tref f : rules)
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) continue;
			const auto& at = tau::get(io_var_node<node>(v))[1][0];
			return at.is(tau::shift) ? at.first() : at.get();
		}
	return nullptr;
}

/// @p fm with every stream read at the time variable @p time, in one spelling. A stream
/// is found by its tree: the text of a rule has to read it as the statements beside it
/// do, and as the text of the rule it is compared with does.
template <NodeType node>
tref read_at_time(tref fm, tref time) {
	using tau = tree<node>;
	subtree_map<node, tref> reads;
	fm = shift_io_vars<node>(fm, 0);
	if (time) for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const int_t back = get_io_var_shift<node>(v);
		reads.emplace(v, io_var_read_at<node>(v, !back ? time : tau::get(
			tau::shift, time, tau::get_num(static_cast<uint64_t>(back)))));
	}
	return reads.empty() ? fm : rewriter::replace<node>(fm, reads);
}

/// The body of the always statement that asks @p asks from step @p start on.
template <NodeType node>
tref body_asking(const std::vector<asked_steps>& asks, int_t start) {
	using tau = tree<node>;
	if (asks.size() == 1) return asks[0].asks;
	trefs all;
	for (const auto& x : asks) all.push_back(x.asks);
	const tref t = tau::get(tau::ctnvar, relative_time_var<node>(
		build_wff_and<node>(all)));
	all.clear();
	for (const auto& x : asks) {
		const int_t until = start + static_cast<int_t>(x.steps);
		all.push_back(tau::build_wff_imply(&x != &asks.back()
			? steps_condition<node>(t, start, &until)
			: tau::build_wff_ctn_gt(t, tau::get_num(
				static_cast<uint64_t>(start - 1))), x.asks));
		start = until;
	}
	return build_wff_and<node>(all);
}

/// Write a one-step stage as `[t = k] -> ...` for display. The hooks
/// expand both the equality and the implication in the running rule.
template <NodeType node>
tref written_step_guards(tref fm) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	auto written = [](tref n) {
		const auto& f = tau::get(n);
		if (!f.child_is(tau::wff_or)) return n;
		for (size_t i = 0; i < 2; ++i) {
			const auto& g = f[0][i];
			if (!g.child_is(tau::wff_neg)) continue;
			const auto& condition = g[0][0];
			if (!condition.child_is(tau::wff_and)) continue;
			const auto& bounds = condition[0];
			if (!bounds[0].child_is(tau::constraint)
				|| !bounds[1].child_is(tau::constraint)) continue;
			const auto& a = bounds[0][0][0];
			const auto& b = bounds[1][0][0];
			if (!((a.is(tau::ctn_lteq) && b.is(tau::ctn_gteq))
				|| (a.is(tau::ctn_gteq) && b.is(tau::ctn_lteq)))
				|| !tau::subtree_equals(a.first(), b.first())
				|| !tau::subtree_equals(a.second(), b.second())) continue;
			return tau::get(tau::wff, tau::get(tau::wff_imply, {
				tau::build_wff_ctn_eq(a.first(), a.second()),
				f[0].child(1 - i) }));
		}
		return n;
	};
	return post_order<node>(fm).apply_unique(written, while_is_formula<node>);
}

/// What stays when a rule is updated by a rule.
template <NodeType node>
struct rules_that_stay {
	/// A rule of one group of outputs: what it asks at its steps, the body of its
	/// always statement, and the values played after which it has a step for every
	/// input.
	struct one {
		std::vector<asked_steps> asks;
		tref body, after;
	};
	std::vector<one> rules;
	/// The older bodies that give way.
	std::vector<rules_met> met;
	/// Whether they ask what the older rule asked already.
	bool as_before = false;

	/// The rules as one formula.
	tref statement() const {
		trefs all;
		for (const one& x : rules) all.push_back(x.body);
		return tree<node>::build_wff_always(build_wff_and<node>(all));
	}
};

/// Outputs that remember what a past operator reads (revision_memory.h), and what
/// their rules ask, which both rules ask as well, with the body of their statement.
struct bits_of_memory {
	std::set<std::string> names = {};
	std::vector<asked_steps> asks = {};
	tref rules = nullptr;
	bool empty() const { return names.empty(); }

	/// The outputs of @p r that are such bits.
	std::set<size_t> among(const auto& r) const {
		std::set<size_t> out;
		for (size_t k = 0; !empty() && k < r.step_outputs(); ++k)
			if (names.contains(r.name_of_output(k))) out.insert(k);
		return out;
	}
};

/// The texts of @p parts, the rules left of @p older and @p by, beside the rules of the
/// bits of @p memory (revision_memory.h).
template <NodeType node, typename R>
std::vector<std::vector<asked_steps>> said_beside_bits(R& r,
	const std::vector<typename revision_rule<R>::part>& parts,
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const bits_of_memory& memory);

/// What stays when a rule that asks @p by from step @p start on updates one that
/// asks @p older, by the regions @p r; the groups of @p by where @p older asks
/// nothing. nullopt when the regions do not decide it. A rule that no program can
/// keep stays alone, with no values to begin at.
/// The update meets each of @p goals too, at the first step at which it can
/// (rule_meeting_goal); nullopt where there is none. @p begins tells whether the
/// values played meet a formula. A change of a bit of @p memory is not counted, and
/// what its rules ask stays unsaid.
template <NodeType node, typename R>
std::optional<rules_that_stay<node>> rule_revised_on(R& r,
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const int_t start, const std::vector<std::vector<asked_steps>>& goals,
	const std::function<bool(tref)>& begins, const bits_of_memory& memory = {},
	size_t elapsed = 0)
{
	using rule = revision_rule<R>;
	const typename rule::group bits = memory.among(r);
	rule of(r, {}, bits);
	auto said = [&](const std::vector<asked_steps>& asks) {
		typename rule::steps out;
		for (const auto& x : asks) out.emplace_back(r.said(x.asks), x.steps);
		return out;
	};
	trefs given;
	for (const auto* rules : { &older, &by })
		for (const auto& x : *rules) given.push_back(x.asks);
	const tref time = time_variable_of<node>(given);
	std::map<typename rule::region, tref> texts;
	auto shown = [&](const auto& x) {
		auto [it, fresh] = texts.try_emplace(x);
		if (fresh) it->second = read_at_time<node>(r.shown(x), time);
		return it->second;
	};
	auto text = [&](const typename rule::steps& asks, size_t pos = 0, size_t used = 0) {
		std::vector<asked_steps> out;
		out.reserve(asks.size() - pos);
		for (; pos < asks.size(); ++pos)
			out.push_back({ shown(asks[pos].asks), asks[pos].times });
		if (out.size() > 1) out.front().steps -= used;
		return out;
	};
	auto body = [&](const std::vector<asked_steps>& asks) {
		return body_asking<node>(asks, start); };
	// The text names stages on the run's clock. The strategy enters
	// the stage containing the next step, with its remaining duration.
	auto at_step = [](const typename rule::steps& stages, size_t offset) {
		size_t pos = 0;
		while (pos + 1 < stages.size() && offset >= stages[pos].times)
			offset -= stages[pos++].times;
		return std::pair{ pos, offset };
	};
	auto update = said(by);
	// A goal can first be met at the step the strategy enters.
	typename rule::steps prefix;
	if (elapsed && !goals.empty()) {
		const auto [pos, offset] = at_step(update, elapsed);
		const auto at = std::next(update.begin(), static_cast<std::ptrdiff_t>(pos));
		prefix.assign(update.begin(), at);
		if (offset) prefix.emplace_back(at->asks, offset);
		update.erase(update.begin(), at);
		if (update.size() > 1) update.front().times -= offset;
	}
	rules_that_stay<node> found;
	for (const auto& goal : goals) {
		if (r.failed) return std::nullopt;
		auto met = rule_meeting_goal(r, update, said(goal), [&](const auto& x) {
			return begins(shown(x)); });
		if (!met) return std::nullopt;
		update = std::move(*met);
	}
	update.insert(update.begin(), prefix.begin(), prefix.end());
	const auto asked = of.lasting(update), ran = said(older),
		running = of.lasting(ran);
	// The body of the statement that asks @p asks: as it was given where that asks the
	// same in fewer stages. `o[t] != o[t-1]` over two values up to a step at which o is
	// 1 is one stage as given, and what can be kept of it changes at every step.
	auto written = [&](const typename rule::steps& asks) {
		using said_as = std::pair<const typename rule::steps*,
			const typename rule::steps*>;
		for (const auto& [all, given_as] : { said_as(&asked, &update),
			said_as(&running, &ran) })
				if (given_as->size() < asks.size() && std::ranges::equal(asks, *all,
					[&](const auto& x, const auto& y) { return x.asks == y.asks
						&& (x.times == y.times || &x == &asks.back()); }))
							return body(text(*given_as));
		return body(text(asks));
	};
	auto bodies = [&](const std::vector<typename rule::part>& parts) {
		trefs out;
		if (memory.empty())
			for (const auto& p : parts) out.push_back(written(p.asks));
		else for (auto& asks : said_beside_bits<node>(r, parts, older, by, memory)) {
			for (auto& x : asks) x.asks = read_at_time<node>(x.asks, time);
			out.push_back(body(asks));
		}
		return out;
	};
	if (r.empty(asked[at_step(asked, elapsed).first].asks))
		found.rules.push_back({ by, body(by), tree<node>::_F() });
	else {
		std::vector<typename rule::meeting> met;
		const auto parts = of.parts(running);
		const auto after = of.revised(parts, of.parts(asked), &met);
		if (r.failed) return std::nullopt;
		found.as_before = of.same_after_all(parts, after);
		// A choice made to satisfy a later step cannot supply a rule
		// for a step already played where neither operand asked for one.
		std::map<std::string, size_t> first;
		if (elapsed) for (const auto* side : { &older, &by }) {
			size_t n = 0;
			for (const auto& stage : *side) {
				for (tref v : pwr_step_outputs<node>(stage.asks)) {
					auto [it, fresh] = first.try_emplace(get_var_name<node>(v), n);
					if (!fresh) it->second = std::min(it->second, n);
				}
				n += stage.steps;
				if (n >= elapsed) break;
			}
		}
		trefs said_as = bodies(after);
		for (size_t i = 0; i < after.size(); ++i)
			// a part of bits alone, or one that the others tell, says nothing
			if (memory.empty() || !tree<node>::get(said_as[i]).equals_T()) {
				const auto& stages = after[i].asks;
				const auto [pos, offset] = at_step(stages, elapsed);
				size_t from = elapsed;
				if (elapsed) for (size_t k : after[i].outputs)
					if (auto it = first.find(r.name_of_output(k)); it != first.end())
						from = std::min(from, it->second);
				if (from && ((stages.size() > 1 && stages.front().times < from)
					|| !of.same(stages.front().asks, r.top()))) {
					const auto [j, used] = at_step(stages, from);
					auto asks = text(stages, j, used);
					asks.insert(asks.begin(), asked_steps{ tree<node>::_T(), from });
					said_as[i] = body(asks);
				}
				found.rules.push_back({ text(stages, pos, offset), said_as[i],
					shown(of.answered(stages[pos].asks)) });
			}
		auto names = [&](const auto& outputs) {
			std::set<std::string> out;
			for (size_t k : outputs) if (!bits.contains(k))
				out.insert(r.name_of_output(k));
			return out;
		};
		for (const auto& m : met) if (auto changed = names(m.changed);
			!changed.empty()) found.met.push_back({
				bodies({ { m.outputs, m.older } }).front(),
				bodies({ { m.outputs, m.by } }).front(),
				std::move(changed), names(m.free) });
	}
	return r.failed ? std::nullopt : std::optional(std::move(found));
}

/// Asks @p ask of the regions of @p rules: by the bits of the values where each stream
/// holds two values, numbers of at most 64 bits or values of an atomless algebra, else,
/// or where the table gets too large, by formulas. All hold the same steps, so the
/// answer is the same; only the time differs. @p rep says why none decides it.
template <NodeType node>
void on_regions(const trefs& rules, report& rep, auto&& ask) {
	const data_arena<node> no_game;
	auto on = [&](auto&& regions) {
		ask(regions);
		regions.rep().demote_errors_to_warnings();
		rep.append(std::move(regions.rep()));
		return !regions.failed;
	};
	// values that are only compared are numbered first, which an order of choice
	// among them does not go by
	for (bool numbers : { true, false }) {
		size_t depth = 0;
		report constants;
		const auto w = window_of_rules<node>(rules, depth, constants, numbers);
		constants.demote_errors_to_warnings();
		rep.append(std::move(constants));
		if (!w) continue;
		if (w->sets.empty() ? on(rule_codes<node, bit_regions>(no_game, *w, depth))
			: on(rule_codes<node, cell_regions>(no_game, *w, depth))) return;
		if (w->named.empty()) break;
	}
	on(rule_formulas<node>(no_game, rules));
}

/// The same on the regions of the rules (on_regions).
template <NodeType node>
result<std::optional<rules_that_stay<node>>> rule_revised_whole(
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const int_t start, const std::vector<std::vector<asked_steps>>& goals = {},
	const std::function<bool(tref)>& begins = {}, const bits_of_memory& memory = {},
	size_t elapsed = 0)
{
	result<std::optional<rules_that_stay<node>>> r;
	trefs all;
	auto names = [&](const std::vector<asked_steps>& asks) {
		for (const auto& x : asks) all.push_back(x.asks); };
	names(older), names(by);
	for (const auto& goal : goals) names(goal);
	std::optional<rules_that_stay<node>> found;
	on_regions<node>(all, r.report(), [&](auto& regions) {
		found = rule_revised_on<node>(regions, older, by, start, goals, begins,
			memory, elapsed); });
	return r.with_value(std::move(found));
}

/// The most comparisons of an older rule that every update revises as a whole.
inline constexpr size_t most_revised_whole = 8;

/// The same for a long older rule where the update asks something only for some inputs, as
/// `i1[t] = 3 -> o1[t] = 5` does, and neither reads a step before. Every step is by itself
/// then, and for the other inputs nothing changes. So the older rule is revised for these
/// inputs alone, simplified as it is for them, and an update costs what it touches.
/// nullopt where it is not so.
template <NodeType node>
result<std::optional<rules_that_stay<node>>> rule_revised_where_asked(tref older, tref by,
	const int_t start)
{
	using tau = tree<node>;
	result<std::optional<rules_that_stay<node>>> r;
	auto comparisons = [](tref f) {
		return tau::get(f).select_top(is_aba_comparison<node>); };
	auto reads = [](tref f) {
		return tau::get(f).select_top(is_child<node, tau::io_var>); };
	if (comparisons(older).size() <= most_revised_whole) return r.with_value(std::nullopt);
	for (tref f : { older, by }) for (tref v : reads(f))
		if (is_io_initial<node>(v) || get_io_var_shift<node>(v))
			return r.with_value(std::nullopt);
	// what is said of outputs that have to do with each other: by the older rule, by
	// the update, and what is left where the update asks
	struct item {
		std::set<std::string> outputs;
		std::array<trefs, 3> said = {};
	};
	enum said_by : size_t { was, asked, now };
	std::vector<item> items;
	auto put = [&](tref f, said_by who) {
		item x;
		for (tref v : reads(f))
			if (!is_input_stream<node>(v)) x.outputs.insert(get_var_name<node>(v));
		std::erase_if(items, [&](item& y) {
			if (std::ranges::none_of(y.outputs, [&](const auto& name) {
				return x.outputs.contains(name); })) return false;
			x.outputs.merge(y.outputs);
			for (size_t i = 0; i < x.said.size(); ++i)
				x.said[i].insert(x.said[i].end(), y.said[i].begin(), y.said[i].end());
			return true;
		});
		x.said[who].push_back(f);
		items.push_back(std::move(x));
	};
	for (tref c : get_cnf_wff_clauses<node>(older)) put(c, was);
	for (tref c : get_cnf_wff_clauses<node>(by)) put(c, asked);
	trefs touched, seen{ by };
	for (const item& x : items) {
		if (x.outputs.empty()) return r.with_value(std::nullopt);
		if (!x.said[asked].empty()) touched.insert(touched.end(),
			x.said[was].begin(), x.said[was].end());
	}
	const tref old = build_wff_and<node>(touched);
	for (tref c : comparisons(old)) if (std::ranges::all_of(reads(c), [](tref v) {
		return is_input_stream<node>(v); })) seen.push_back(c);
	const auto before = items;
	const tref time = time_variable_of<node>(trefs{ older, by });
	std::optional<rules_that_stay<node>> found;
	on_regions<node>(seen, r.report(), [&](auto& regions) {
		found.reset(), items = before;
		if constexpr (requires { regions.simplified(by, regions.top()); }) {
			const auto there = regions.outputs(regions.minus(regions.top(),
					regions.said(by)), true),
				elsewhere = regions.minus(regions.top(), there);
			if (regions.failed || regions.empty(there) || regions.empty(elsewhere))
				return;
			const tref where = read_at_time<node>(regions.shown(there), time),
				not_there = tau::build_wff_neg(where);
			if (regions.failed || comparisons(where).size() > most_revised_whole)
				return;
			auto left = rule_revised_whole<node>(std::vector<asked_steps>{ {
				tau::build_wff_or(not_there, regions.simplified(old, there)) } },
				std::vector<asked_steps>{ { by } }, start);
			if (!left.has_value() || !left.value()) return;
			auto& rules = *left.value();
			for (const auto& x : rules.rules) {
				if (tau::get(x.after).equals_F()) return;
				put(regions.simplified(x.body, there), now);
			}
			std::ranges::sort(items, {}, &item::outputs);
			found.emplace();
			found->met = std::move(rules.met), found->as_before = rules.as_before;
			for (const item& x : items) {
				tref body = build_wff_and<node>(x.said[was]);
				// an item that the update does not touch asks what it did
				if (const bool alone = x.said[was].empty(); !rules.as_before
					&& (alone || found->met.empty()))
						body = tau::build_wff_and(body,
							build_wff_and<node>(x.said[asked]));
				else if (!rules.as_before && !x.said[asked].empty())
					body = tau::build_wff_or(tau::build_wff_and(
							regions.simplified(body, elsewhere, true),
							not_there),
						tau::build_wff_and(where,
							build_wff_and<node>(x.said[now])));
				// in one spelling, as the whole way gives it
				body = read_at_time<node>(body, time);
				found->rules.push_back({ { { body } }, body, tau::_T() });
			}
		}
	});
	return r.with_value(std::move(found));
}

/// What stays of @p older when @p by updates it from step @p start on (rule_revised_on).
template <NodeType node>
result<std::optional<rules_that_stay<node>>> rule_revised(
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const int_t start, const std::vector<std::vector<asked_steps>>& goals = {},
	const std::function<bool(tref)>& begins = {}, const bits_of_memory& memory = {})
{
	if (goals.empty() && memory.empty() && older.size() == 1 && by.size() == 1) {
		auto part = rule_revised_where_asked<node>(older[0].asks, by[0].asks, start);
		if (part.has_value() && part.value()) return part;
	}
	return rule_revised_whole<node>(older, by, start, goals, begins, memory);
}

/// The strategy that plays @p rule: at each step any outputs that its body
/// allows. A step starts at vertex 0; the first steps are played in layers.
template <NodeType node>
std::shared_ptr<data_game_strategy<node>> strategy_of_rule(
	const typename rules_that_stay<node>::one& rule)
{
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	data_arena<node> steps;
	auto st = std::make_shared<formula_strategy<node>>();
	std::vector<std::pair<tref, std::string>> atoms;
	std::vector<typename data_game_strategy<node>::layer> layers;
	std::unordered_map<tref, size_t> vertex_of;
	for (size_t i = rule.asks.size(); i--; ) {
		const auto& [asks, times] = rule.asks[i];
		const auto [vertex, fresh] = vertex_of.try_emplace(asks, steps.v.size());
		const size_t at = vertex->second;
		if (i + 1 < rule.asks.size())
			layers.push_back({ times, 0, 1, { { { 0, at } } } });
		if (!fresh) continue;
		steps.v.push_back({ 0, 1, chooser::inputs, { { tau::_T(), at + 1, false } } });
		steps.v.push_back({ 1, 1, chooser::outputs, { { asks, 0, true } } });
		atoms.emplace_back(asks, "");
		std::ranges::copy(get_cnf_wff_clauses<node>(asks),
			std::back_inserter(steps.rules));
		st->labels.push_back({ tau::geth(tau::_T()) });
		st->labels.push_back({ tau::geth(asks) });
		st->moves.push_back({});
		st->moves.push_back({ tau::geth(asks) });
	}
	std::ranges::reverse(layers);
	describe_strategy<node>(*st, steps, atoms);
	st->layers = std::move(layers);
	st->won_init = tau::geth(rule.after);
	return st;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_TEXT_H__
