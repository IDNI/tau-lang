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
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "revision_rule_text.h"

namespace idni::tau_lang {

// Defined in interpreter.tmpl.h.
template <NodeType node>
tref shift_time_constraints(tref f, const int_t by, const bool update = false);
template <NodeType node>
static tref constraints_decided_from(tref body, const int_t from);

/// The past operators of rules that begin at step @p start, before which no step
/// counts for them (fold_run_history): two that say the same from there on are one.
template <NodeType node>
struct past_as_outputs {
	using tau = tree<node>;
	explicit past_as_outputs(int_t start) : start(start) {}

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
				constraints_decided_from<node>(f, start)); };
			const tref a = from_start(op.first()), b = from_start(op.second());
			bits.emplace(n, op.is(tau::wff_since) ? bit_of(a, b)
				: tau::build_wff_neg(bit_of(tau::build_wff_neg(a),
					tau::build_wff_neg(b))));
		}
		return bits.empty() ? fm : rewriter::replace<node>(fm, bits);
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
	std::vector<one> all;

	tref bit_of(tref a, tref b) {
		for (const one& x : all) if (tau::subtree_equals(x.a, a)
			&& tau::subtree_equals(x.b, b)) return x.is(0);
		all.push_back({ "_w_was" + std::to_string(all.size()), a, b });
		return all.back().is(0);
	}

	// What the bit of `x` is `back` steps before: nothing held before the first step.
	tref said_by_operator(const one& x, int_t back) const {
		if (!back) return tau::build_wff_since(x.a, x.b);
		auto before = [&](tref f) { return shift_time_constraints<node>(
			shift_io_vars<node>(f, -back), back); };
		const tref t = tau::get(tau::ctnvar, relative_time_var<node>(x.is(0)));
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
/// rules of the others.
template <NodeType node, typename R>
std::vector<std::vector<asked_steps>> said_beside_bits(R& r,
	const std::vector<typename revision_rule<R>::part>& parts,
	const std::vector<asked_steps>& older, const std::vector<asked_steps>& by,
	const bits_of_memory& memory)
{
	using tau = tree<node>;
	using region = typename R::region;
	auto same = [&](const region& x, const region& y) {
		return r.empty(r.minus(x, y)) && r.empty(r.minus(y, x)); };
	auto without = [&](region x, auto&& which) {
		for (size_t k = 0; k < r.step_outputs(); ++k)
			if (which(k)) x = r.output(x, k, true);
		return x;
	};
	auto is_bit = [&](size_t k) {
		return memory.names.contains(r.name_of_output(k)); };
	typename revision_rule<R>::steps of_bits;
	for (const auto& x : memory.asks) of_bits.emplace_back(r.said(x.asks), x.steps);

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
				if (!std::ranges::all_of(tau::get(c).select_top(
					is_child<node, tau::io_var>), about_these)) continue;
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
	auto asked_at = [](const auto& asks, size_t step) {
		auto it = asks.begin();
		while (std::next(it) != asks.end() && step >= it->times)
			step -= it->times, ++it;
		return it->asks;
	};
	// a part of bits alone comes first: the others tell all of it
	std::vector<size_t> order(parts.size());
	std::iota(order.begin(), order.end(), size_t{ 0 });
	std::ranges::stable_partition(order, [&](size_t i) {
		return std::ranges::all_of(parts[i].outputs, is_bit); });
	std::vector<std::array<trefs, 3>> statements;
	for (const auto& p : parts) statements.push_back(statements_about(p.outputs));

	std::vector<std::vector<asked_steps>> out(parts.size());
	for (auto start = starts.rbegin(); start != starts.rend(); ++start) {
		const region bits = asked_at(of_bits, *start);
		std::vector<region> asks;
		region all = bits;
		for (const auto& p : parts) {
			asks.push_back(asked_at(p.asks, *start));
			all = r.conj(all, asks.back());
		}
		for (size_t i : order) {
			region beside = bits;
			for (size_t j = 0; j < parts.size(); ++j)
				if (j != i) beside = r.conj(beside, asks[j]);
			auto fits = [&](const region& x) {
				return same(r.conj(x, beside), all); };
			std::optional<std::pair<size_t, tref>> best;
			auto offer = [&](const region& x) {
				if (!fits(x)) return;
				const tref f = r.shown(x);
				const size_t size = tau::get(f).select_all(
					is_aba_comparison<node>).size();
				if (!best || size < best->first) best.emplace(size, f);
			};
			// the text of the steps after these, where it says it here too
			if (!out[i].empty() && fits(r.said(out[i].front().asks)))
				best.emplace(0, out[i].front().asks);
			else {
				auto of_others = [&](size_t k) {
					return !parts[i].outputs.contains(k); };
				for (const trefs& clauses : statements[i]) {
					const region was = r.said(build_wff_and<node>(clauses)),
						now = r.conj(was, beside), there = r.outputs(r.disj(
							r.minus(now, all), r.minus(all, now)), true);
					for (const region& x : { without(all, [&](size_t k) {
						return of_others(k) || is_bit(k); }), asks[i] })
							offer(r.disj(r.minus(was, there), r.conj(x, there)));
				}
				region x = without(all, [&](size_t k) {
					return of_others(k) && !is_bit(k); });
				for (size_t k = 0; k < r.past_outputs(); ++k)
					if (region y = r.past(x, k); fits(y)) x = y;
				for (size_t k = 0; k < r.step_outputs(); ++k) if (is_bit(k))
					if (region y = r.output(x, k, true); fits(y)) x = y;
				if (region y = r.inputs(x, true); fits(y)) x = y;
				offer(x), offer(asks[i]);
			}
			asks[i] = r.said(best->second);
			if (!out[i].empty() && tau::subtree_equals(best->second,
				out[i].front().asks))
					out[i].front().steps += *std::prev(start) - *start;
			else out[i].insert(out[i].begin(), { best->second,
				start == starts.rbegin() ? 1 : *std::prev(start) - *start });
		}
	}
	return out;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REVISION_MEMORY_H__
