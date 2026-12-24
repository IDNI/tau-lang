// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The rule of revision_rule.h on the texts of two rules: the bodies of `always`
// statements in, the bodies of the revised ones out, one for each group of
// outputs that belong together. A run plays the bodies as they are.

#ifndef __IDNI__TAU__REVISION_RULE_TEXT_H__
#define __IDNI__TAU__REVISION_RULE_TEXT_H__

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "ltl_aba.h"
#include "revision_rule.h"

namespace idni::tau_lang {

/// What revision_rule.h asks of regions, on formulas over a step and the steps
/// before it.
template <NodeType node>
struct rule_formulas : formula_regions<node> {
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

	region said(tref f) { tref n = this->norm(f); return { n, n }; }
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
	region output(const region& x, size_t i, bool some) {
		return at(x, { i, 0 }, some); }
	size_t past_outputs() const { return before.size(); }
	size_t past_of(size_t i) const { return before[i].output; }
	region past(const region& x, size_t i) { return at(x, before[i], true); }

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
		return over(x, some, [&](tref v) { return !is_input_stream<node>(v)
			&& get_io_var_shift<node>(v) == of.back
			&& name_of(v) == outputs_named[of.output]; });
	}
};

/// What stays when a rule is updated by a rule.
template <NodeType node>
struct rules_that_stay {
	/// A rule of one group of outputs: the body of its always statement, and the
	/// values played after which it has a step for every input.
	struct one { tref body, after; };
	std::vector<one> rules;
	/// The bodies that met, the older one and the one of the update.
	std::vector<std::pair<tref, tref>> met;

	/// The rules as one formula.
	tref statement() const {
		trefs all;
		for (const one& x : rules) all.push_back(x.body);
		return tree<node>::build_wff_always(build_wff_and<node>(all));
	}
};

/// What stays when the rule with the body @p by updates the one with the body
/// @p older; the groups of @p by where @p older asks nothing. nullopt when the
/// formulas do not decide it; the report says why. A rule that no program can
/// keep stays alone, with no values to begin at.
template <NodeType node>
result<std::optional<rules_that_stay<node>>> rule_revised(tref older, tref by) {
	result<std::optional<rules_that_stay<node>>> r;
	const data_arena<node> no_game;
	rule_formulas<node> formulas(no_game, { older, by });
	using rule = revision_rule<rule_formulas<node>>;
	rule of(formulas);
	const auto update = formulas.said(by);
	std::optional<rules_that_stay<node>> found(std::in_place);
	if (formulas.empty(of.lasting(update)))
		found->rules.push_back({ by, tree<node>::_F() });
	else {
		std::vector<typename rule::meeting> met;
		for (const auto& p : of.revised(of.parts(formulas.said(older)),
			of.parts(update), &met)) found->rules.push_back(
				{ p.asks.shown, of.answered(p.asks).shown });
		for (const auto& m : met)
			found->met.emplace_back(m.older.shown, m.by.shown);
	}
	if (formulas.failed) found.reset();
	formulas.rep.demote_errors_to_warnings();
	r.append(std::move(formulas.rep));
	return r.with_value(std::move(found));
}

/// The strategy that plays @p rule: at each step any outputs that its body
/// allows.
template <NodeType node>
std::shared_ptr<data_game_strategy<node>> strategy_of_rule(
	const typename rules_that_stay<node>::one& rule)
{
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	data_arena<node> steps;
	steps.v = { { 0, 1, chooser::inputs, { { tau::_T(), 1, false } } },
		{ 1, 1, chooser::outputs, { { rule.body, 0, true } } } };
	auto st = std::make_shared<formula_strategy<node>>();
	describe_strategy<node>(*st, steps, { { rule.body, "" } });
	st->labels = { { tau::geth(tau::_T()) }, { tau::geth(rule.body) } };
	st->moves = { {}, { tau::geth(rule.body) } };
	st->won_init = tau::geth(rule.after);
	return st;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_TEXT_H__
