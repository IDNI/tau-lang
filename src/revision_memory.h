// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file revision_memory.h
 * @brief Rules with a past operator as rules about a step and the ones before it.
 *
 * What `a S b` remembers is one bit: it is 1 where b holds, or where a holds and the
 * bit was 1 a step before. As an output of its own the bit is told by a step and the
 * one before, so `src/revision_rule.h` can say what an update leaves of a rule that
 * reads it. The rule of the bit is no rule a person wrote. It is asked of the older
 * rules and of the update alike, so it never gives way, a change of the bit is not
 * counted, and what the rules leave says `a S b` again.
 */

#ifndef __IDNI__TAU__REVISION_MEMORY_H__
#define __IDNI__TAU__REVISION_MEMORY_H__

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "pointwise_revision.h"
#include "revision_rule_text.h"

namespace idni::tau_lang {

/// The past operators of rules that begin at step @p start, before which no step
/// counts for them (fold_run_history): two that say the same from there on are one.
template <NodeType node>
struct past_as_outputs {
	using tau = tree<node>;
	explicit past_as_outputs(int_t start, std::string name = "_w_was")
		: start(start), name(std::move(name)) {}

	/// @p fm with the bit of each past operator in its place, but as it is where one
	/// stands under a quantifier: it can read what that one binds.
	tref told_by_bits(tref fm) {
		if (tau::get(fm).find_top([](tref n) {
			return is_quantifier<node>(n) && holds_past_operator<node>(n); }))
				return fm;
		auto is_one = [](tref n) { return tau::get(n).child_is(tau::wff_since)
			|| tau::get(n).child_is(tau::wff_trigger); };
		subtree_map<node, tref> bits;
		for (tref n : tau::get(fm).select_top(is_one)) {
			const auto& op = tau::get(n)[0];
			auto from_start = [&](tref f) { return told_by_bits(
				pwr_asked_from<node>(f, start, false)); };
			const tref a = from_start(op.first()), b = from_start(op.second());
			bits.emplace(n, op.is(tau::wff_since) ? bit_of(a, b)
				: tau::build_wff_neg(bit_of(tau::build_wff_neg(a),
					tau::build_wff_neg(b))));
		}
		return bits.empty() ? fm : rewriter::replace<node>(fm, bits);
	}

	/// @p fm with each choice between rules as one rule, where the inputs of the first
	/// step settle it: `i1[start] = 1 || G b` is `G (i1[start] = 1 || b)`, since what was
	/// read at one step is true or false for good. A bit tells it at the steps after.
	tref choices_as_rules(tref fm) {
		trefs statements;
		gather_top_conjuncts<node>(fm, statements);
		bool changed = false;
		for (tref& s : statements) {
			if (!tau::get(s).child_is(tau::wff_or)
				|| !tau::get(s).find_top(is_temporal_quantifier<node>)) continue;
			const tref rule = side_of(s).asks;
			if (rule) s = build_wff_always<node>(rule), changed = true;
		}
		return changed ? build_wff_and<node>(statements) : fm;
	}

	bool empty() const { return all.empty(); }
	std::set<std::string> names() const {
		std::set<std::string> out;
		for (const one& x : all) out.insert(x.name);
		return out;
	}

	/// The rules of the bits as the body of one always statement: what they ask at
	/// the first step, and at those after it.
	tref rules() const {
		trefs first, later;
		for (const one& x : all) {
			first.push_back(tau::build_wff_equiv(x.is(0), x.b));
			later.push_back(tau::build_wff_equiv(x.is(0), tau::build_wff_or(x.b,
				tau::build_wff_and(x.a, x.is(1)))));
		}
		return body_asking<node>({ { build_wff_and<node>(first), 1 },
			{ build_wff_and<node>(later) } }, start);
	}

	/// The texts of @p left, which read the bits, with the past operators again.
	void say_as_operators(rules_that_stay<node>& left) const {
		for (auto& x : left.rules) x.body = as_operators(x.body);
		for (rules_met& x : left.met)
			x.older = as_operators(x.older), x.by = as_operators(x.by);
	}

private:
	tref as_operators(tref fm) const {
		// a bit can read those of the operators inside it
		for (size_t i = all.size(); i--; ) for (int_t back : { 1, 0 })
			fm = without_bit(fm, all[i].name, back, said_by_operator(all[i], back));
		return fm;
	}

	struct one {
		std::string name;
		tref a, b;
		tref read(int_t back) const {
			const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
			return back ? tau::build_out_var_at_t_minus(name,
					static_cast<size_t>(back), type)
				: tau::build_out_var_at_t(build_var_name<node>(name), type);
		}
		tref is(int_t back) const {
			return tau::build_bf_eq(read(back), build_bf_t_type<node>(
				get_ba_type_id<node>(bool_carrier_type<node>())));
		}
	};
	const int_t start;
	const std::string name; // the beginning of the name of each bit
	std::vector<one> all;

	/// What a side of a choice says: `when`, about inputs of the first step alone, and
	/// `asks` at every step. Nothing where it is not made of the two.
	struct side { tref when = nullptr, asks = nullptr; };

	side side_of(tref fm) {
		const auto& t = tau::get(fm);
		if (t.child_is(tau::wff_and)) {
			const side l = side_of(t[0].first()), r = side_of(t[0].second());
			if (!l.asks || !r.asks) return {};
			return { tau::build_wff_and(l.when, r.when),
				tau::build_wff_and(l.asks, r.asks) };
		}
		auto temporal = [](tref f) {
			return tau::get(f).find_top(is_temporal_quantifier<node>) != nullptr; };
		if (t.child_is(tau::wff_always)) {
			const tref body = told_by_bits(tau::trim2(fm));
			return temporal(body) ? side{} : side_of(body);
		}
		if (temporal(fm)) return t.child_is(tau::wff_or) ? side_of_choice(fm) : side{};
		const fixed_step_clause<node> fact(fm);
		const bool settled = !fact.moves && !fact.reads.empty()
			&& !t.find_top(is_uconst<node>) && !t.find_top(is<node, tau::constraint>)
			&& std::ranges::all_of(fact.reads, [&](tref v) {
				return is_input_stream<node>(v)
					&& get_io_time_point<node>(v) == start; });
		return settled ? side{ fm, tau::_T() } : side{ tau::_T(), fm };
	}

	// The inputs leave some of the sides open. Those are one rule where of any two of them
	// one asks all that the other does: `G b || G (b && c)` is `G (b || b && c)`. Two sides
	// that no input leaves open together can ask anything.
	side side_of_choice(tref fm) {
		std::vector<side> sides;
		for (tref f : get_leaves<node>(fm, tau::wff_or)) {
			const side s = side_of(f);
			if (!s.asks || !std::ranges::all_of(sides, [&](const side& x) {
				return asks_all_of(s.asks, x.asks) || asks_all_of(x.asks, s.asks)
					|| pwr_has_no_solution<node>(
						tau::build_wff_and(s.when, x.when)); })) return {};
			sides.push_back(s);
		}
		side both{ tau::_F(), tau::_F() };
		for (const side& s : sides) {
			both.when = tau::build_wff_or(both.when, s.when);
			both.asks = tau::build_wff_or(both.asks,
				tau::build_wff_and(held_at_start(s.when), s.asks));
		}
		return both;
	}

	static bool asks_all_of(tref more, tref less) {
		if (tau::get(more).equals_F()) return true;
		trefs of_more, of_less;
		gather_top_conjuncts<node>(more, of_more);
		gather_top_conjuncts<node>(less, of_less);
		return std::ranges::all_of(of_less, [&](tref x) {
			return tau::get(x).equals_T() || std::ranges::any_of(of_more,
				[&](tref y) { return tau::subtree_equals(x, y); }); });
	}

	// The bit of `T S ([t = start] && when)`, with what `when` reads at step t.
	tref held_at_start(tref when) {
		if (tau::get(when).equals_T()) return when;
		const tref now = fixed_step_clause<node>(when).read_from_step(start,
			read_steps_back<node>);
		return bit_of(tau::_T(), tau::build_wff_and(tau::build_wff_ctn_eq(
			tau::get(tau::ctnvar, relative_time_variable<node>(now)),
			tau::get_num(static_cast<uint64_t>(start))), now));
	}

	tref bit_of(tref a, tref b) {
		for (const one& x : all) if (tau::subtree_equals(x.a, a)
			&& tau::subtree_equals(x.b, b)) return x.is(0);
		all.push_back({ name + std::to_string(all.size()), a, b });
		return all.back().is(0);
	}

	// What the bit of `x` is `back` steps before: nothing held before the first step.
	tref said_by_operator(const one& x, int_t back) const {
		if (!back) return tau::build_wff_since(x.a, x.b);
		auto before = [&](tref f) { return shift_time_constraints<node>(
			shift_io_vars<node>(f, -back), back); };
		const tref t = tau::get(tau::ctnvar, relative_time_variable<node>(x.is(0)));
		return tau::build_wff_since(before(x.a), build_wff_and<node>(
			tau::build_wff_ctn_gt(t, tau::get_num(static_cast<uint64_t>(start))),
			before(x.b)));
	}

	// `fm` with `holds` where the bit `name` is 1, `back` steps before. The text of a
	// rule can spell the read otherwise than the bit was made, and compare it with
	// another value: `o1[t] = bit` is `o1[t] = 1` where it holds, and `o1[t] = 0`
	// elsewhere.
	static tref without_bit(tref fm, const std::string& name, int_t back, tref holds) {
		auto is_bit = [&](tref v) { return is_child<node, tau::io_var>(v)
			&& get_var_name<node>(v) == name && get_io_var_shift<node>(v) == back; };
		auto reads = [&](tref n) { return tau::get(n).is(tau::wff)
			&& tau::get(n).find_top(is_bit); };
		auto with = [&](tref n, tref value) {
			subtree_map<node, tref> values;
			for (tref v : tau::get(n).select_top(is_bit))
				values.emplace(v, tau::trim(value));
			return rewriter::replace<node>(n, values);
		};
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		subtree_map<node, tref> changes;
		for (tref n : tau::get(fm).select_all(reads)) {
			if (std::ranges::any_of(tau::get(n)[0].get_children(), reads)) continue;
			const tref one = with(n, build_bf_t_type<node>(type)),
				none = with(n, build_bf_f_type<node>(type));
			changes.emplace(n, build_wff_or<node>(build_wff_and<node>(holds, one),
				build_wff_and<node>(tau::build_wff_neg(holds), none)));
		}
		return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
	}
};

/// Each part is said in the shortest of these texts: what the older statements, the
/// update or both ask of its outputs, but for the values before and inputs where
/// something else is left; and what the bits alone tell of it, by the fewest of them.
/// What the rules of the bits and the other parts tell already need not be said. So the
/// parts take their texts one after the other, each beside those that have one and the
/// rules of the others. A text that reads a bit a step back comes last: the operator that
/// says it counts from the first step of this run, and `this[t]` can start at another.
template <NodeType node, typename R>
std::vector<std::vector<asked_steps>> said_beside_bits(R& r,
	const std::vector<typename revision_rule<R>::part>& parts,
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const bits_of_memory& memory)
{
	using tau = tree<node>;
	using region = typename R::region;
	step_choices choices{ r };
	const auto hidden = memory.among(r);
	const auto of_bits = said_steps(r, memory.asks);

	// the statements about the outputs of a part, those of the update apart
	auto statements_about = [&](const auto& outputs) {
		std::array<trefs, 3> out;
		auto about_these = [&](tref v) {
			if (is_input_stream<node>(v)) return true;
			const std::string& name = get_var_name<node>(v);
			return memory.names.contains(name) || std::ranges::any_of(outputs,
				[&](size_t k) { return r.name_of_output(k) == name; });
		};
		auto add = [](trefs& to, tref c) {
			if (std::ranges::none_of(to, [&](tref d) {
				return tau::subtree_equals(c, d); })) to.push_back(c); };
		for (const auto* rule : { &older, &by }) for (const auto& x : *rule)
			for (tref c : get_cnf_wff_clauses<node>(x.asks)) {
				if (!std::ranges::all_of(rule_reads<node>(c), about_these)) continue;
				const region said = r.said(c);
				if (std::ranges::all_of(of_bits, [&](const auto& x) {
					return r.empty(r.minus(x.asks, said)); })) continue;
				add(out[rule == &by], c), add(out[2], c);
			}
		return out;
	};
	// the first steps of the stages
	std::set<size_t> starts{ 0 };
	auto add_starts = [&](const auto& asks) {
		for (size_t i = 0, at = 0; i + 1 < asks.size(); ++i)
			starts.insert(at += asks[i].times);
	};
	add_starts(of_bits);
	for (const auto& p : parts) add_starts(p.asks);
	// a part of bits alone comes first: the others tell all of it
	std::vector<size_t> order(parts.size());
	std::iota(order.begin(), order.end(), size_t{ 0 });
	std::ranges::stable_partition(order, [&](size_t i) {
		return std::ranges::includes(hidden, parts[i].outputs); });
	std::vector<std::array<trefs, 3>> statements;
	for (const auto& p : parts) statements.push_back(statements_about(p.outputs));

	std::vector<std::vector<asked_steps>> out(parts.size());
	for (auto start = starts.rbegin(); start != starts.rend(); ++start) {
		const size_t times = start == starts.rbegin() ? 1 : *std::prev(start) - *start;
		const region bits = rule_cursor(of_bits, *start).at->asks;
		std::vector<region> asks;
		region all = bits;
		for (const auto& p : parts) {
			asks.push_back(rule_cursor(p.asks, *start).at->asks);
			all = r.conj(all, asks.back());
		}
		for (size_t i : order) {
			region beside = bits;
			for (size_t j = 0; j < parts.size(); ++j)
				if (j != i) beside = r.conj(beside, asks[j]);
			auto fits = [&](const region& x) {
				return choices.same(r.conj(x, beside), all); };
			rule_text<node> best;
			auto offer = [&](const region& x) {
				if (!fits(x)) return;
				const tref f = r.shown(x);
				const bool back = tau::get(f).find_top([&](tref v) {
					return is_child<node, tau::io_var>(v) && get_io_var_shift<node>(v)
						&& memory.names.contains(get_var_name<node>(v)); });
				best.offer({ f, rule_text<node>::compared_in(f)
					+ (back ? std::numeric_limits<double>::max() / 2 : 0) });
			};
			// the text of the steps after these, where it says it here too
			if (!out[i].empty() && fits(r.said(out[i].back().asks)))
				best.fm = out[i].back().asks;
			else {
				std::set<size_t> others, omit = hidden;
				for (size_t k = 0; k < r.step_outputs(); ++k)
					if (!parts[i].outputs.contains(k) && !hidden.contains(k))
						others.insert(k), omit.insert(k);
				for (const trefs& clauses : statements[i]) {
					const region was = r.said(build_wff_and<node>(clauses)),
						now = r.conj(was, beside), there = r.outputs(r.disj(
							r.minus(now, all), r.minus(all, now)), true);
					for (const region& x : { choices.for_some(all, omit), asks[i] })
							offer(r.disj(r.minus(was, there), r.conj(x, there)));
				}
				region x = choices.for_some(all, others);
				for (size_t k = 0; k < r.past_outputs(); ++k)
					if (region y = r.past(x, k); fits(y)) x = y;
				for (size_t k : hidden)
					if (region y = r.output(x, k, true); fits(y)) x = y;
				if (region y = r.inputs(x, true); fits(y)) x = y;
				offer(x), offer(asks[i]);
			}
			asks[i] = r.said(best.fm);
			if (!out[i].empty() && tau::subtree_equals(best.fm, out[i].back().asks))
				out[i].back().steps += times;
			else out[i].push_back({ best.fm, times });
		}
	}
	for (auto& stages : out) std::ranges::reverse(stages);
	return out;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_MEMORY_H__
