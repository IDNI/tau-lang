// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file revision_rules.h
 * @brief What an update costs the running specification, in the outputs whose
 * rules give way.
 *
 * A revision plays the update alone at a step where the running rules of the
 * outputs it touches have no solution with it (README, "Pointwise revision
 * details"). Rules that share outputs give way together, so a rule the update
 * does not contradict can go with one it does: a specification that remembers
 * something in o2 forgets it at a step where an update of o1 wins. The
 * functions here find these steps and the outputs left free there, for the
 * lines printed under "Updated specification".
 */

#ifndef __IDNI__TAU__REVISION_RULES_H__
#define __IDNI__TAU__REVISION_RULES_H__

#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "early_time.h"
#include "pointwise_revision.h"

namespace idni::tau_lang {

// Both defined in interpreter.tmpl.h, after their first use there.
template <NodeType node>
static bool pwr_contains_arith_content(tref f);
template <NodeType node>
static tref pwr_always_part(tref clause);

/// The first step of each stretch of steps, from @p start on, over which every
/// time constraint of @p bodies reads alike.
template <NodeType node>
std::set<int_t> constraint_stretches(const trefs& bodies, const int_t start) {
	namespace et = early_time_detail;
	std::set<int_t> from{ start };
	auto cut = [&](size_t step) {
		if (step < static_cast<size_t>(std::numeric_limits<int_t>::max())
			&& static_cast<int_t>(step) > start)
				from.insert(static_cast<int_t>(step));
	};
	for (tref body : bodies)
		for (tref c : tree<node>::get(body).select_top(
			is<node, tree<node>::constraint>))
				for (const auto& [lo, hi] : et::constraint_steps<node>(c).iv) {
					cut(lo);
					if (hi != early_time_never) cut(hi + 1);
				}
	return from;
}

/// The always body @p body with its time constraints decided at step @p at,
/// without the conjuncts that read nothing but fixed steps before @p start:
/// what they ask was settled when those steps were played.
template <NodeType node>
tref body_in_stretch(tref body, const int_t at, const int_t start) {
	using tau = tree<node>;
	subtree_map<node, tref> decided;
	for (tref c : tau::get(body).select_top(is<node, tau::constraint>))
		decided[c] = tau::get(ctn_holds_at<node>(c, at) ? tau::_T()
			: tau::_F()).first();
	if (!decided.empty())
		body = tau::reget(rewriter::replace<node>(body, decided));
	trefs asked;
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		const trefs reads = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		if (reads.empty() || std::ranges::any_of(reads, [&](tref v) {
			return !is_io_initial<node>(v)
				|| get_io_time_point<node>(v) >= start; }))
					asked.push_back(c);
	}
	return build_wff_and<node>(asked);
}

/// The steps from @p from up to the one before @p next as a condition on the
/// time variable @p tv; all steps from @p from on when @p next is null.
template <NodeType node>
tref steps_condition(tref tv, const int_t from, const int_t* next) {
	using tau = tree<node>;
	auto num = [](int_t k) {
		return tau::get_num(static_cast<uint64_t>(k)); };
	if (!next) return tau::build_wff_ctn_gteq(tv, num(from));
	if (*next == from + 1) return tau::build_wff_ctn_eq(tv, num(from));
	return build_wff_and<node>(tau::build_wff_ctn_gteq(tv, num(from)),
		tau::build_wff_ctn_lt(tv, num(*next)));
}

/// Where rules give way to an update, and what is left there.
struct rules_given_way {
	/// The condition on a step, T when it is every step; null when the
	/// condition is not given (arithmetic, a failed normalization).
	tref where = nullptr;
	/// The outputs whose rules do not hold at such a step.
	std::set<std::string> rules;
	/// Those of them no rule speaks of there.
	std::set<std::string> free;
};

/**
 * @brief The steps from @p start on at which the running alternatives give way
 * to the update as a whole, and the outputs left free there.
 *
 * At a step the part plays its first alternative that solves, and the update
 * alone where that one has no solution with it. So the rules give way where an
 * alternative solves, no earlier one does, and it has no solution with the
 * update. Nothing is asked of a body with arithmetic, whose elimination can
 * take long: `where` is null then.
 * @tparam node Tree node type.
 * @param bodies The always bodies of the alternatives, strongest first.
 * @param update The always body of the update, on the clock of the run.
 * @param start The step the update takes effect at.
 * @return What gives way; `rules` is empty when nothing does.
 */
template <NodeType node>
result<rules_given_way> rules_given_way_to(const trefs& bodies, tref update,
	const int_t start)
{
	using tau = tree<node>;
	result<rules_given_way> r;
	rules_given_way g;
	std::set<std::string> names, bound;
	for (tref b : bodies) for (tref o : pwr_step_outputs<node>(b))
		names.insert(get_var_name<node>(o));
	auto left_free = [&]() {
		g.rules = names;
		std::ranges::set_difference(names, bound,
			std::inserter(g.free, g.free.end()));
	};
	if (pwr_contains_arith_content<node>(update)
		|| std::ranges::any_of(bodies, [](tref b) {
			return pwr_contains_arith_content<node>(b); }))
	{
		for (tref o : pwr_step_outputs<node>(update))
			bound.insert(get_var_name<node>(o));
		left_free();
		return r.with_value(std::move(g));
	}
	trefs all = bodies;
	all.push_back(update);
	const std::set<int_t> stretches = constraint_stretches<node>(all, start);
	tref tv = tau::get(tau::ctnvar, relative_time_var<node>(
		build_wff_and<node>(all)));
	bool everywhere = true, somewhere = false;
	tref where = tau::_F();
	for (auto it = stretches.begin(); it != stretches.end(); ++it) {
		tref psi = body_in_stretch<node>(update, *it, start);
		tref lost = tau::_F(), reached = tau::_T();
		for (tref b : bodies) {
			tref phi = body_in_stretch<node>(b, *it, start);
			TAU_TRY(tref solves, pwr_exists_current_outputs<node>(phi));
			TAU_TRY(tref with, pwr_exists_current_outputs<node>(
				build_wff_and<node>(phi, psi)));
			lost = build_wff_or<node>(lost, build_wff_and<node>(reached,
				build_wff_and<node>(solves,
					build_wff_neg<node>(with))));
			reached = build_wff_and<node>(reached,
				build_wff_neg<node>(solves));
		}
		// where the update has no solution itself it is not played
		TAU_TRY(tref plays, pwr_exists_current_outputs<node>(psi));
		TAU_TRY(lost, normalize_non_temp<node>(
			build_wff_and<node>(lost, plays)));
		if (tau::get(lost).equals_F()) { everywhere = false; continue; }
		somewhere = true;
		TAU_TRY(tref there, normalize_non_temp<node>(
			build_wff_and<node>(lost, psi)));
		for (tref o : pwr_step_outputs<node>(there))
			bound.insert(get_var_name<node>(o));
		if (!tau::get(lost).equals_T()) everywhere = false;
		const auto next = std::next(it);
		where = build_wff_or<node>(where, stretches.size() == 1 ? lost
			: build_wff_and<node>(steps_condition<node>(tv, *it,
				next == stretches.end() ? nullptr : &*next), lost));
	}
	if (!somewhere) return r.with_value(rules_given_way{});
	left_free();
	g.where = everywhere ? tau::_T() : where;
	return r.with_value(std::move(g));
}

/// @p text without the types of its streams and constants, and with a stream
/// equal to 1 said so: `i2[t]:bv[3] = { 3 }:bv[3]` as `i2[t] = { 3 }`,
/// `i3[t]:sbf' = 0` as `i3[t] = 1`. For a line that is read and not typed in
/// again.
inline std::string without_types(const std::string& text) {
	std::string out;
	auto word = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	for (size_t i = 0; i < text.size(); ++i) {
		if (text[i] != ':' || out.empty()
			|| (out.back() != ']' && out.back() != '}')
			|| i + 1 == text.size() || !word(text[i + 1]))
		{
			out += text[i];
			continue;
		}
		size_t j = i + 1;
		while (j < text.size() && word(text[j])) ++j;
		// the width: `bv[3]`
		size_t k = j;
		if (k < text.size() && text[k] == '[') {
			for (++k; k < text.size() && (word(text[k])
				|| text[k] == ','); ++k);
			if (k < text.size() && text[k] == ']') j = k + 1;
		}
		i = j - 1;
	}
	for (const auto& [from, to] : { std::pair<std::string, std::string>
		{ "]' = 0", "] = 1" }, { "]' != 0", "] != 1" } })
			for (size_t at; (at = out.find(from)) != std::string::npos;)
				out.replace(at, from.size(), to);
	return out;
}

/// The names @p names as a list to read: `o1`, `o1 and o2`, `u, o1 and o2`. The
/// update stream comes first: what happens to it matters most.
inline std::string list_of_names(const std::set<std::string>& names) {
	std::vector<std::string> in_order(names.begin(), names.end());
	std::ranges::stable_partition(in_order, [](const std::string& n) {
		return n == "u"; });
	std::string out;
	size_t k = 0;
	for (const std::string& n : in_order) {
		if (k) out += k + 1 == names.size() ? " and " : ", ";
		out += n;
		++k;
	}
	return out;
}

/**
 * @brief The line that tells what an update costs: where the old rules of
 * which outputs give way to it, and the outputs left free there.
 * @param g What gives way.
 * @param where The condition of @p g as text; empty when it is not given.
 * @param every_step Whether that condition is every step.
 * @return The line, empty when nothing gives way.
 */
inline std::string given_way_text(const rules_given_way& g,
	const std::string& where, bool every_step)
{
	if (g.rules.empty()) return {};
	const bool one = g.rules.size() == 1;
	const std::string rules = std::string("the old rule") + (one ? "" : "s")
		+ " of " + list_of_names(g.rules);
	std::string out = every_step
		? "The new rule takes the place of " + rules
		: (where.empty() ? "At a step where they contradict the new rule, "
			: "Where " + where + ", ") + rules
			+ (one ? " gives" : " give") + " way to the new one";
	if (g.free.empty()) out += ".";
	else out += ": " + list_of_names(g.free)
		+ (g.free.size() == 1 ? " is" : " are") + (every_step
			? " left without a rule." : " free there.");
	// a free u is 0
	if (g.free.contains("u")) out += every_step
		? " The run takes no update any more."
		: " An update given at such a step is lost.";
	return out;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_RULES_H__
