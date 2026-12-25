// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The rule of revision_rule.h on the texts of two rules: what the bodies of
// `always` statements ask at each step in, the same of the revised ones out, one
// for each group of outputs that belong together. A run plays it as it is.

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
#include "revision_rules.h"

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

	// Each read is spelled as `later` spells it: a text can spell the read of a step
	// as another tree, and two trees are two values under a quantifier.
	region said(tref f) {
		const tref n = this->norm(shift_io_vars<node>(f, 0));
		return { n, n };
	}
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

/// What the always statement with the body @p body asks at step @p start, at the
/// next, and so on; the last holds at every step from there on. nullopt when a
/// fixed step is read at every step after it, or one before @p start is read: the
/// values a rule reads back then do not tell what it asks. Also when it asks
/// something else at more than 1000 first steps, each of which would be listed.
template <NodeType node>
std::optional<trefs> asked_from(tref body, const int_t start) {
	using tau = tree<node>;
	auto reads = [](tref f) { return tau::get(f).select_top(
		is_child<node, tau::io_var>); };
	int_t last = start;
	bool late = false;
	auto until = [&](size_t step) {
		if (step >= static_cast<size_t>(start) + 1000) late = true;
		else last = std::max(last, static_cast<int_t>(step) + 1);
	};
	for (tref c : tau::get(body).select_top(is<node, tau::constraint>))
		for (tref n : tau::get(c).select_top(is<node, tau::num>))
			until(tau::get(n).get_num());
	for (tref v : reads(body)) if (is_io_initial<node>(v))
		until(static_cast<size_t>(get_io_time_point<node>(v)));
	if (late) return std::nullopt;
	std::vector<trefs> asked(static_cast<size_t>(last - start) + 1);
	for (int_t s = start; s <= last; ++s) {
		trefs conjuncts;
		::idni::tau_lang::gather_top_conjuncts<node>(
			asked_at_step<node>(body, s), conjuncts);
		for (tref c : conjuncts) {
			// what reads fixed steps alone is asked at the last of them
			int_t at = -1;
			for (tref v : reads(c)) at = std::max(at, is_io_initial<node>(v)
				? get_io_time_point<node>(v) : s);
			if (at < 0) at = s;
			if (at < start) return std::nullopt;
			subtree_map<node, tref> back;
			for (tref v : reads(c)) if (is_io_initial<node>(v)) {
				if (at == last || get_io_time_point<node>(v) > at)
					return std::nullopt;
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
			asked[static_cast<size_t>(at - start)].push_back(rewriter::replace<node>(c, back));
		}
	}
	trefs out;
	for (const trefs& x : asked) out.push_back(build_wff_and<node>(x));
	return out;
}

/// The body of the always statement that asks @p asks from step @p start on.
template <NodeType node>
tref body_asking(const trefs& asks, const int_t start) {
	using tau = tree<node>;
	if (asks.size() == 1) return asks[0];
	const tref t = tau::get(tau::ctnvar, relative_time_var<node>(
		build_wff_and<node>(asks)));
	trefs all;
	for (size_t i = 0, next; i < asks.size(); i = next) {
		for (next = i + 1; next < asks.size()
			&& tau::subtree_equals(asks[next], asks[i]); ) ++next;
		const int_t until = start + (int_t)next;
		all.push_back(tau::build_wff_imply(steps_condition<node>(t,
			start + (int_t)i, next == asks.size() ? nullptr : &until),
			asks[i]));
	}
	return build_wff_and<node>(all);
}

/// What stays when a rule is updated by a rule.
template <NodeType node>
struct rules_that_stay {
	/// A rule of one group of outputs: what it asks at each step, the body of its
	/// always statement, and the values played after which it has a step for every
	/// input.
	struct one { trefs asks; tref body, after; };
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

/// What stays when a rule that asks @p by from step @p start on updates one that
/// asks @p older; the groups of @p by where @p older asks nothing. nullopt when the
/// formulas do not decide it; the report says why. A rule that no program can
/// keep stays alone, with no values to begin at.
template <NodeType node>
result<std::optional<rules_that_stay<node>>> rule_revised(const trefs& older,
	const trefs& by, const int_t start)
{
	result<std::optional<rules_that_stay<node>>> r;
	const data_arena<node> no_game;
	trefs both = older;
	both.insert(both.end(), by.begin(), by.end());
	rule_formulas<node> formulas(no_game, both);
	using rule = revision_rule<rule_formulas<node>>;
	rule of(formulas);
	auto said = [&](const trefs& asks) {
		typename rule::steps out;
		for (tref f : asks) out.push_back(formulas.said(f));
		return out;
	};
	auto text = [&](const typename rule::steps& asks) {
		trefs out;
		for (const auto& x : asks) out.push_back(x.shown);
		return out;
	};
	auto body = [&](const trefs& asks) {
		return body_asking<node>(asks, start); };
	const auto update = said(by);
	std::optional<rules_that_stay<node>> found(std::in_place);
	if (formulas.empty(of.lasting(update).front()))
		found->rules.push_back({ by, body(by), tree<node>::_F() });
	else {
		std::vector<typename rule::meeting> met;
		for (const auto& p : of.revised(of.parts(said(older)), of.parts(update),
			&met))
		{
			trefs asks = text(p.asks);
			const tref all = body(asks);
			found->rules.push_back({ std::move(asks), all,
				of.answered(p.asks.front()).shown });
		}
		for (const auto& m : met)
			found->met.emplace_back(body(text(m.older)), body(text(m.by)));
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
	auto st = std::make_shared<formula_strategy<node>>();
	std::vector<std::pair<tref, std::string>> atoms;
	for (size_t i = 0; i < rule.asks.size(); ++i) {
		const tref asks = rule.asks[i];
		const size_t next = 2 * std::min(i + 1, rule.asks.size() - 1);
		steps.v.push_back({ 0, 1, chooser::inputs,
			{ { tau::_T(), 2 * i + 1, false } } });
		steps.v.push_back({ 1, 1, chooser::outputs, { { asks, next, true } } });
		atoms.emplace_back(asks, "");
		st->labels.push_back({ tau::geth(tau::_T()) });
		st->labels.push_back({ tau::geth(asks) });
		st->moves.push_back({});
		st->moves.push_back({ tau::geth(asks) });
	}
	describe_strategy<node>(*st, steps, atoms);
	st->won_init = tau::geth(rule.after);
	return st;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULE_TEXT_H__
