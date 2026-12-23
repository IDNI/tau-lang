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
 * lines printed under "Updated specification", and revise a specification that
 * defines its outputs one after the other rule by rule instead
 * (`revision-by-rule`).
 */

#ifndef __IDNI__TAU__REVISION_RULES_H__
#define __IDNI__TAU__REVISION_RULES_H__

#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>
#include <map>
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

/// The rule of one output of a step: the conjuncts that say what it is, given
/// the outputs before it.
struct rule_of_output {
	tref out = nullptr;
	trefs clauses;
};

/**
 * @brief Where @p x can be solved for @p out, given the others: `ex out x`,
 * T when it can everywhere.
 *
 * The normal form alone does not always show the T: from `role != 2 ||
 * role != 0`, a clause that rules written as separate restrictions leave
 * behind, it takes nothing, as it does not compare one stream with two
 * constants. Whether the others can be such that there is no solution is
 * therefore asked of the solver. A miss would be silent: the part would be
 * revised as a whole, and lose the rules the update does not speak of.
 */
template <NodeType node>
result<tref> solvable_for(tref x, tref out) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref where, normalize_non_temp<node>(
		tau::build_wff_ex_many(trefs{ out }, x)));
	if (tau::get(where).equals_T() || tau::get(where).equals_F())
		return r.with_value(where);
	TAU_TRY(bool misses, is_non_temp_nso_satisfiable<node>(
		build_wff_neg<node>(where)));
	return r.with_value(misses ? where : tau::_T());
}

/// Whether @p x leaves @p out one value at most, given the others.
template <NodeType node>
result<bool> fixes_value(tref x, tref out) {
	using tau = tree<node>;
	result<bool> r;
	tref other = tau::trim(build_out_var_at_t<node>(
		tau::build_var_name("_rule_other"), tau::get(out).get_ba_type()));
	subtree_map<node, tref> to_other;
	to_other.emplace(out, other);
	tref a = tau::get(tau::bf, out), b = tau::get(tau::bf, other);
	// a type that is no Boolean algebra (str, qlt) has no xor
	tref differ = pack_type_is_non_aba_omcat<node>(tau::get(out).get_ba_type())
		? tau::build_bf_neq(a, b)
		: tau::build_wff_neg(tau::build_bf_eq_0(tau::build_bf_xor(a, b)));
	TAU_TRY(bool two, is_non_temp_nso_satisfiable<node>(
		build_wff_and<node>(build_wff_and<node>(x,
			rewriter::replace<node>(x, to_other)), differ)));
	return r.with_value(!two);
}

/**
 * @brief The always body @p body read as definitions of its outputs, each
 * given the ones before it.
 *
 * The last output of an order is one whose conjuncts have a solution for it
 * whatever the others are; without them, the rest is read the same way. So
 * `o1 = i1 && o2 = o1 | i2` gives o1 its rule and then o2 the one that reads
 * it, and no rule can keep another one from holding. Where more than one
 * output can come last, one does for which what the update says of it has a
 * solution whatever the others are too, and of these one the update does not
 * name. So with `o1 = i1 && o2 = i2`, the update `o1 = i1 & o2'` gives o2 its
 * rule first, and is about o1: read the other way round, it would bind o1
 * through o2.
 * @tparam node Tree node type.
 * @param body An always body with no time constraint.
 * @param update The always body of the update, with no time constraint.
 * @param named The outputs the update names.
 * @return The rules, each output after those its rule reads; none when the
 * body is not of this form: a conjunct that reads no output of its step, or
 * outputs that are only bound to each other.
 */
template <NodeType node>
result<std::vector<rule_of_output>> rules_of_outputs(tref body, tref update,
	const std::set<std::string>& named)
{
	using tau = tree<node>;
	result<std::vector<rule_of_output>> r;
	std::vector<rule_of_output> rules;
	trefs rest, asked, outs = pwr_step_outputs<node>(body);
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		if (tau::get(c).equals_T()) continue;
		if (pwr_step_outputs<node>(c).empty())
			return r.with_value(std::vector<rule_of_output>{});
		rest.push_back(c);
	}
	// what the update says of an output the body has none of is about that one
	for (tref c : get_cnf_wff_clauses<node>(update))
		if (std::ranges::all_of(pwr_step_outputs<node>(c), [&](tref o) {
			return std::ranges::find(outs, o) != outs.end(); }))
				asked.push_back(c);
	auto is_named = [&](tref o) {
		return named.contains(get_var_name<node>(o)); };
	std::ranges::sort(outs, [&](tref a, tref b) {
		return is_named(a) != is_named(b) ? !is_named(a)
			: get_var_name<node>(a) > get_var_name<node>(b); });
	auto of = [](const trefs& cs, tref out) {
		trefs found;
		for (tref c : cs) if (contains<node>(c, out)) found.push_back(c);
		return found;
	};
	while (!outs.empty()) {
		size_t last = outs.size();
		for (size_t k = 0; k < outs.size(); ++k) {
			TAU_TRY(tref solved, solvable_for<node>(
				build_wff_and<node>(of(rest, outs[k])), outs[k]));
			if (!tau::get(solved).equals_T()) continue;
			if (last == outs.size()) last = k;
			TAU_TRY(solved, solvable_for<node>(
				build_wff_and<node>(of(asked, outs[k])), outs[k]));
			if (!tau::get(solved).equals_T()) continue;
			last = k;
			break;
		}
		if (last == outs.size())
			return r.with_value(std::vector<rule_of_output>{});
		tref out = outs[last];
		rules.push_back({ out, of(rest, out) });
		auto reads_out = [&](tref c) { return contains<node>(c, out); };
		std::erase_if(rest, reads_out);
		std::erase_if(asked, reads_out);
		outs.erase(outs.begin() + static_cast<std::ptrdiff_t>(last));
	}
	std::ranges::reverse(rules);
	return r.with_value(std::move(rules));
}

/**
 * @brief @p body with each conjunct that reads fixed steps alone, one of them
 * still to come, stated at the last step it reads on the clock of the run.
 *
 * `o1[7] = 0` asks nothing but of step 7, so it is `[t = 7] -> o1[t] = 0`, and
 * `o1[7] = o2[6]` is `[t = 7] -> o1[t] = o2[t-1]`. The revision rule by rule
 * reads what a rule says of the outputs of its own step (@ref
 * rules_of_outputs), and an exception for one step is as often written the
 * first way as the second: `open[0] = 0`, "closed tomorrow". Left as it is, it
 * would send the part to the revision as a whole, which gives up every rule
 * the exception is connected with at that step, a counter among them, and
 * leaves two alternatives behind, so that no later update could be made rule
 * by rule either.
 * @tparam node Tree node type.
 * @param body An always body.
 * @param start The first step to come. A conjunct that reads steps before it
 * alone is settled, and kept as it is (body_in_stretch leaves it out).
 * @param t The name of the time variable.
 * @return The body; a conjunct that reads `t` or holds a time constraint is
 * kept as it is.
 */
template <NodeType node>
tref fixed_steps_on_clock(tref body, const int_t start, const std::string& t) {
	using tau = tree<node>;
	trefs stated;
	bool changed = false;
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		stated.push_back(c);
		const trefs reads = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		if (!std::ranges::all_of(reads, is_io_initial<node>)
			|| tau::get(c).find_top(is<node, tau::constraint>)) continue;
		int_t last = -1;
		for (tref v : reads)
			last = std::max(last, get_io_time_point<node>(v));
		if (last < start) continue;
		subtree_map<node, tref> on_clock;
		for (tref v : reads) {
			const size_t back = static_cast<size_t>(
				last - get_io_time_point<node>(v));
			const size_t type = tau::get(v).get_ba_type();
			tref name = get_var_name_node<node>(v);
			const bool input = tau::get(v).is_input_variable();
			on_clock.emplace(v, tau::trim(back == 0
				? input ? build_in_var_at_t<node>(name, type, t)
					: build_out_var_at_t<node>(name, type, t)
				: input ? build_in_var_at_t_minus<node>(name, back, type, t)
					: build_out_var_at_t_minus<node>(name, back, type, t)));
		}
		tref at_last = tau::build_wff_ctn_eq(
			tau::get(tau::ctnvar, t),
			tau::get_num(static_cast<uint64_t>(last)));
		stated.back() = build_wff_or<node>(build_wff_neg<node>(at_last),
			rewriter::replace<node>(c, on_clock));
		changed = true;
	}
	return changed ? build_wff_and<node>(stated) : body;
}

/// An always body revised rule by rule (revise_rule_by_rule).
struct rule_revision {
	/// The revised body; null when the revision is not made this way.
	tref body = nullptr;
	/// Whether the update with the whole body is to be tried first at a step:
	/// an output that a rule in conflict reads has more than one value there,
	/// and one of them can leave no conflict.
	bool whole_first = false;
	/// Each output whose rule gives way, with the steps it does at.
	std::vector<rules_given_way> given;
};

/**
 * @brief Revises an always body that defines its outputs one after the other
 * (rules_of_outputs), each rule by what the update says of its output.
 *
 * A rule D and the part B of the update about the same output x become
 * `B && ((ex x. B && D) -> D)`: the rule holds wherever it has a solution with
 * the update, and gives way elsewhere. The rules of the other outputs stay as
 * they are, read the new value of x, and hold at every step, since each has a
 * solution whatever the outputs before it are. With `o2` defined from `o1`,
 * an update that says `o1 = 0` changes o1, and what o2 then is follows from its
 * own rule: neither is o2 left free, nor does it keep the value it would have
 * had without the update.
 * @tparam node Tree node type.
 * @param body The running always body, in its normal form.
 * @param update The always body of the update, on the clock of the run.
 * @param start The step the update takes effect at.
 * @param written The running rules as written, maybe with those of other
 * outputs. Which output is defined from which is read there: a normal form
 * can define one by another one than the author did.
 * @return The revision; its body is null when the written rules or the update
 * are not of this form, the written rules are not shown to say what @p body
 * does, or a rule or the update reads a later step. A statement about fixed
 * steps to come is read on the clock of the run (fixed_steps_on_clock).
 */
template <NodeType node>
result<rule_revision> revise_rule_by_rule(tref body, tref update,
	const int_t start, tref written)
{
	using tau = tree<node>;
	result<rule_revision> r;
	const rule_revision none;
	if (!written) return r.with_value(none);
	rule_revision done;
	{
		const std::string t = relative_time_var<node>(
			build_wff_and<node>(body, update));
		body = fixed_steps_on_clock<node>(body, start, t);
		update = fixed_steps_on_clock<node>(update, start, t);
		written = fixed_steps_on_clock<node>(written, start, t);
	}
	const std::set<int_t> stretches = constraint_stretches<node>(
		trefs{ body, update, written }, start);
	auto implies = [](tref a, tref b) {
		auto i = is_nso_impl<node>(a, b);
		return i.has_value() && i.value(); };
	tref tv = tau::get(tau::ctnvar, relative_time_var<node>(
		build_wff_and<node>(body, update)));
	auto reads_ahead = [&](tref fm) {
		return std::ranges::any_of(tau::get(fm).select_top(
			is_child<node, tau::io_var>), [&](tref v) {
				if (is_io_initial<node>(v))
					return get_io_time_point<node>(v) >= start;
				return tau::get(tau::get(v).child(0))[1][0]
					.is(tau::fwd_shift); });
	};
	std::map<std::string, rules_given_way> given;
	tref revised = tau::_T();
	for (auto it = stretches.begin(); it != stretches.end(); ++it) {
		const auto next = std::next(it);
		tref in_stretch = stretches.size() == 1 ? tau::_T()
			: steps_condition<node>(tv, *it,
				next == stretches.end() ? nullptr : &*next);
		tref played = body_in_stretch<node>(body, *it, start);
		std::set<std::string> of_part;
		for (tref o : pwr_step_outputs<node>(played))
			of_part.insert(get_var_name<node>(o));
		trefs as_written;
		for (tref c : get_cnf_wff_clauses<node>(
			body_in_stretch<node>(written, *it, start)))
				if (std::ranges::any_of(pwr_step_outputs<node>(c),
					[&](tref o) { return of_part.contains(
						get_var_name<node>(o)); }))
							as_written.push_back(c);
		tref phi = build_wff_and<node>(as_written);
		if (!implies(phi, played) || !implies(played, phi))
			return r.with_value(none);
		tref psi = body_in_stretch<node>(update, *it, start);
		if (reads_ahead(phi) || reads_ahead(psi)) return r.with_value(none);
		if (tau::get(psi).equals_F()) return r.with_value(none);
		tref piece = phi;
		if (!tau::get(psi).equals_T()) {
			std::set<std::string> named;
			for (tref o : pwr_step_outputs<node>(psi))
				named.insert(get_var_name<node>(o));
			TAU_TRY(auto rules, rules_of_outputs<node>(phi, psi, named));
			if (rules.empty() && !tau::get(phi).equals_T())
				return r.with_value(none);
			// the outputs only the update speaks of come after them
			for (tref o : pwr_step_outputs<node>(psi))
				if (std::ranges::none_of(rules, [&](const auto& x) {
					return x.out == o; })) rules.push_back({ o, {} });
			// what the update says of each: a conjunct is about the last
			// output it reads
			std::vector<trefs> says(rules.size());
			for (tref c : get_cnf_wff_clauses<node>(psi)) {
				size_t last = rules.size();
				for (size_t k = 0; k < rules.size(); ++k)
					if (contains<node>(c, rules[k].out)) last = k;
				if (last == rules.size()) return r.with_value(none);
				says[last].push_back(c);
			}
			trefs parts;
			// whether an output has one value given those before it, and
			// they do
			std::vector<bool> fixed(rules.size(), false);
			for (size_t k = 0; k < rules.size(); ++k) {
				tref own = build_wff_and<node>(rules[k].clauses);
				tref by = build_wff_and<node>(says[k]);
				tref out = rules[k].out;
				TAU_TRY(tref by_solved, solvable_for<node>(by, out));
				// it would bind the outputs before it
				if (!tau::get(by_solved).equals_T())
					return r.with_value(none);
				tref both = build_wff_and<node>(own, by);
				bool reads_fixed = true;
				for (size_t j = 0; j < k; ++j)
					if (contains<node>(both, rules[j].out))
						reads_fixed = reads_fixed && fixed[j];
				if (says[k].empty()) {
					TAU_TRY(bool one, fixes_value<node>(own, out));
					fixed[k] = one && reads_fixed;
					for (tref c : rules[k].clauses) parts.push_back(c);
					continue;
				}
				TAU_TRY(tref with, solvable_for<node>(both, out));
				tref gives_way = tau::_F();
				if (!tau::get(with).equals_T()) {
					TAU_TRY(gives_way, normalize_non_temp<node>(
						build_wff_neg<node>(with)));
				}
				parts.push_back(by);
				if (tau::get(gives_way).equals_F()) {
					for (tref c : rules[k].clauses) parts.push_back(c);
					TAU_TRY(bool one, fixes_value<node>(both, out));
					fixed[k] = one && reads_fixed;
					continue;
				}
				if (!tau::get(gives_way).equals_T())
					for (tref c : rules[k].clauses)
						parts.push_back(build_wff_or<node>(gives_way, c));
				tref now = tau::get(gives_way).equals_T() ? by
					: build_wff_and<node>(by,
						build_wff_or<node>(gives_way, own));
				TAU_TRY(bool one, fixes_value<node>(now, out));
				fixed[k] = one && reads_fixed;
				if (!reads_fixed) done.whole_first = true;
				auto& g = given[get_var_name<node>(out)];
				g.rules = { get_var_name<node>(out) };
				// "never 2" says what o1 is not, and nothing says what
				// it is where its rule would have it be 2
				TAU_TRY(bool settled, fixes_value<node>(
					build_wff_and<node>(by, gives_way), out));
				if (!settled) g.free = g.rules;
				tref here = build_wff_and<node>(in_stretch, gives_way);
				g.where = g.where ? build_wff_or<node>(g.where, here) : here;
			}
			piece = build_wff_and<node>(parts);
		}
		revised = build_wff_and<node>(revised, stretches.size() == 1 ? piece
			: build_wff_or<node>(build_wff_neg<node>(in_stretch), piece));
	}
	done.body = revised;
	for (auto& [_, g] : given) done.given.push_back(std::move(g));
	return r.with_value(std::move(done));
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

/// The line for a rule that alone gives way, the others holding at every step.
/// The output is in `free` when the update leaves it more than one value there.
inline std::string rule_replaced_text(const rules_given_way& g,
	const std::string& where, bool every_step)
{
	const std::string rule = "the new rule takes the place of the rule of "
		+ list_of_names(g.rules) + (g.free.empty() ? "."
			: ", and leaves it more than one value.");
	return every_step ? "T" + rule.substr(1)
		: (where.empty() ? "At a step where they contradict each other, "
			: "Where " + where + ", ") + rule;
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
