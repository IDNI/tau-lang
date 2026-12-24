// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Rules that give their outputs values.
//
// An always body such as `i1[t] = 1 -> o1[t] = i2[t]` says of an output, under
// a condition on the inputs and on earlier steps, which value it has. Such a
// body has an answer after every past and for every input, so an update made
// of such rules revises it with no look ahead: where a rule of the update
// speaks, it gives the output its value, and where none speaks, the rules
// before it do. docs/design/revision.md says why this is the revision of the
// two.

#ifndef __IDNI__TAU__OUTPUT_RULES_H__
#define __IDNI__TAU__OUTPUT_RULES_H__

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "ltl_aba.h"
#include "tau_diagnostics.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "interpreter"

namespace idni::tau_lang {

/// @brief Where `when` holds, the output has the value of the equation `says`.
/// @tparam node Tree node type.
template <NodeType node>
struct output_rule {
	/// The condition: it reads the inputs, and the outputs of earlier steps.
	htref when;
	/// The equation of the output at the step with a term that reads what a
	/// condition reads.
	htref says;
	/// The term of `says`.
	htref value;
	/// The number of the update that said it last, 0 for the first
	/// specification: the age of a rule where it meets those of other outputs.
	int_t said_at = 0;

	/// @brief The rule as a clause: `says` where `when` holds.
	tref clause() const {
		using tau = tree<node>;
		return tau::get(when->get()).equals_T() ? says->get()
			: tau::build_wff_or(tau::build_wff_neg(when->get()),
				says->get());
	}

	/// @brief Whether @p other says the same, as it is written.
	bool same_as(const output_rule& other) const {
		return tree<node>::subtree_equals(when->get(), other.when->get())
			&& tree<node>::subtree_equals(says->get(),
				other.says->get());
	}
};

/// @brief The rules of one output, oldest first: the newest that speaks at a step
/// gives the output its value there, and where none speaks the output is free.
/// @tparam node Tree node type.
template <NodeType node>
struct output_rules {
	/// The name of the output, as the partition of a specification holds it.
	htref stream;
	std::vector<output_rule<node>> rules;
	/// Whether at every step some rule speaks, as far as is known: the output
	/// is then never free. Rules that are added keep it so.
	bool never_free = false;
	/// The outputs whose earlier steps the rules read.
	std::set<std::string> outputs_read;
	/// The inputs named by the rules that hold no time constraint.
	std::set<std::string> inputs_read;
	/// Whether a rule holds a time constraint.
	bool timed = false;
	/// Whether no two rules ever give different values where both speak, as far
	/// as is known: all of them are then kept at every step.
	bool agree = false;

	/// @brief Puts @p rule after the ones before it, and drops those that
	/// speak only where it does, as far as their conditions tell by themselves.
	void add(const output_rule<node>& rule) {
		using tau = tree<node>;
		const tref w = rule.when->get();
		const size_t before = rules.size();
		if (tau::get(w).equals_T()) {
			rules.clear();
			never_free = true;
		} else std::erase_if(rules, [&](const output_rule<node>& r) {
			return tau::subtree_equals(r.when->get(), w); });
		if (rules.size() != before) {
			outputs_read.clear();
			inputs_read.clear();
			timed = false;
			for (const auto& r : rules) note(r);
		}
		rules.push_back(rule);
		note(rule);
	}

	/// @brief Takes what @p rule reads into the names kept beside the rules.
	void note(const output_rule<node>& rule) {
		using tau = tree<node>;
		const bool clock = tau::get(rule.when->get()).find_top(
			is<node, tau::constraint>) != nullptr;
		timed = timed || clock;
		for (tref fm : { rule.when->get(), rule.value->get() })
			for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
			{
				if (io_var_direction<node>(tau::trim(v)) == 2)
					outputs_read.insert(get_var_name<node>(v));
				else if (!clock)
					inputs_read.insert(get_var_name<node>(v));
			}
	}

	/// @brief The always body the rules stand for. Each rule is in it once.
	tref body() const {
		using tau = tree<node>;
		tref older = nullptr;
		for (const auto& r : rules) {
			const tref w = r.when->get(), s = r.says->get();
			if (tau::get(w).equals_T()) older = s;
			else if (!older) older = tau::build_wff_or(
				tau::build_wff_neg(w), s);
			else older = tau::build_wff_or(tau::build_wff_and(w, s),
				tau::build_wff_and(tau::build_wff_neg(w), older));
		}
		return older ? older : tau::_T();
	}
};

/**
 * @brief Reads an always body as rules that give their outputs values.
 *
 * A conjunction is read clause by clause. In a disjunction the operands that name
 * no output of the step are the cases in which the others are not asked. A
 * disjunction of several operands that name one is a choice between them: it is
 * read where no two that say different things hold together and no case is left
 * out. A clause that reads an output of the step beside the one it is about, such
 * as `o3[t] = 3 -> o5[t] = 0`, is read with the value the other clauses give that
 * output at every step in its place. Outputs with two values that
 * several clauses bind together are read by what the clauses mean
 * (two_valued_group).
 * @tparam node Tree node type.
 */
template <NodeType node>
struct output_rules_reader {
	using tau = tree<node>;
	/// Whether a formula of a step is satisfiable at a step the rules are asked
	/// at, after some past. It can hold time constraints.
	using question = std::function<result<bool>(tref)>;

	/// The rules read, by the name of their output, each output's in the order
	/// they were read. No two of one output give it different values at a step.
	std::map<std::string, output_rules<node>> read;
	/// The clauses that leave outputs a choice (with_choices), by the outputs
	/// of the step they name: two entries share none, nor one with `read`.
	std::vector<std::pair<std::set<std::string>, trefs>> choices;

	/// @param satisfiable The question about two conditions.
	/// @param reserved Whether a stream of this name is Tau's own: a body that
	/// names one is no rule.
	/// @param from The first step the rules are asked at.
	output_rules_reader(question satisfiable,
		std::function<bool(const std::string&)> reserved, int_t from)
		: satisfiable_(std::move(satisfiable)),
		  reserved_(std::move(reserved)), from_(from) {}

	/// @brief Reads @p body.
	/// @return Whether all of @p body is such rules; when not, `read` is of no
	/// use.
	result<bool> operator()(tref body) {
		result<bool> r;
		if (!plain(body)) return r.with_value(false);
		return all_as_rules(conjuncts(body));
	}

	/// @brief Reads @p body as rules, and its clauses that are none as choices,
	/// for outputs that no rule speaks of.
	/// @return Whether all of it was read: every clause that asks something
	/// names an output of the step, and the clauses of each choice have an
	/// answer for every input after every past.
	result<bool> with_choices(tref body) {
		result<bool> r;
		TAU_TRY(const bool all_rules, (*this)(body));
		if (all_rules) return r.with_value(true);
		read.clear();
		if (!plain(body)) return r.with_value(false);
		std::vector<std::pair<std::set<std::string>, trefs>> groups;
		for (tref c : conjuncts(body)) {
			auto names = outputs_of_step(c);
			if (names.empty()) {
				TAU_TRY(const bool asks, together(tau::_T(),
					tau::build_wff_neg(c)));
				if (asks) return r.with_value(false);
				continue;
			}
			trefs cs{ c };
			std::erase_if(groups, [&](auto& g) {
				if (std::ranges::none_of(g.first, [&](const auto& n) {
					return names.contains(n); })) return false;
				names.insert(g.first.begin(), g.first.end());
				cs.insert(cs.begin(), g.second.begin(), g.second.end());
				return true;
			});
			groups.emplace_back(std::move(names), std::move(cs));
		}
		for (auto& [names, cs] : groups) {
			const tref fm = cs.size() == 1 ? cs.front()
				: tau::build_wff_and(cs);
			output_rules_reader of(satisfiable_, reserved_, from_);
			TAU_TRY(bool rules, of(fm));
			if (!rules) {
				TAU_TRY(rules, of.two_valued_group(names, cs));
			}
			if (rules) {
				read.merge(of.read);
				continue;
			}
			tref answered = fm;
			for (const std::string& name : names)
				for (tref v : tau::get(answered).select_top(
					is_child<node, tau::io_var>))
						if (names_output(v)
							&& get_var_name<node>(v) == name) {
								answered = tau::build_wff_ex(v,
									answered);
								break;
							}
			TAU_TRY(const bool stuck, together(tau::_T(),
				tau::build_wff_neg(answered)));
			if (stuck) return r.with_value(false);
			choices.emplace_back(std::move(names), std::move(cs));
		}
		return r.with_value(true);
	}

	/// @brief Whether @p name is an output the specification read speaks of.
	bool speaks_of(const std::string& name) const {
		return read.contains(name) || std::ranges::any_of(choices,
			[&](const auto& c) { return c.first.contains(name); });
	}

	/// @brief Whether the rules of @p of from @p first on, each where it speaks,
	/// give the value that the ones before them give there: that of the newest
	/// that speaks. Told by the rules as they are written where that is enough,
	/// and else by one question for all of them: whether a step can be played as
	/// the list says and break one of them or what the first ones say together.
	/// @param first With one, whether no two rules of @p of ever give different
	/// values where both speak.
	result<bool> all_agree(const output_rules<node>& of, size_t first = 1) {
		result<bool> r;
		auto told = [&](const output_rule<node>& a,
			const output_rule<node>& b)
		{
			if (tau::subtree_equals(a.value->get(), b.value->get()))
				return true;
			const trefs cs = conjuncts(a.when->get());
			return std::ranges::any_of(conjuncts(b.when->get()),
				[&](tref d) { return std::ranges::any_of(cs,
					[&](tref c) { return exclude(c, d); }); });
		};
		bool ask = false;
		for (size_t j = std::max(first, size_t{ 1 });
			!ask && j < of.rules.size(); ++j)
				for (size_t i = 0; !ask && i < j; ++i)
					ask = !told(of.rules[i], of.rules[j]);
		if (!ask) return r.with_value(true);
		const auto from = of.rules.begin() + static_cast<std::ptrdiff_t>(
			std::max(first, size_t{ 1 }));
		output_rules<node> before;
		before.stream = of.stream;
		before.rules.assign(of.rules.begin(), from);
		tref kept = before.body();
		for (auto it = from; it != of.rules.end(); ++it) kept = both(kept,
			tau::get(it->when->get()).equals_T() ? it->says->get()
				: tau::build_wff_or(tau::build_wff_neg(
					it->when->get()), it->says->get()));
		TAU_TRY(const bool clash, together(of.body(),
			tau::build_wff_neg(kept)));
		return r.with_value(!clash);
	}

	/// @brief Whether at every step some rule of @p of speaks.
	result<bool> speaks_always(const output_rules<node>& of) {
		result<bool> r;
		if (of.never_free) return r.with_value(true);
		tref none = tau::_T();
		for (const auto& rule : of.rules)
			none = both(none, tau::build_wff_neg(rule.when->get()));
		TAU_TRY(const bool is_free, together(none, tau::_T()));
		return r.with_value(!is_free);
	}

	/// @brief Whether @p n names an output of the step itself.
	static bool names_output(tref n) {
		return tau::get(n).find_top([](tref m) {
			return is_child<node, tau::io_var>(m)
				&& io_var_direction<node>(tau::trim(m)) == 2
				&& get_io_var_shift<node>(m) == 0; }) != nullptr;
	}

private:
	question satisfiable_;
	std::function<bool(const std::string&)> reserved_;
	int_t from_;
	/// How many times the rules of an output read here take in the cases of
	/// another output of the step, one after the other (with_values_put_in).
	std::map<std::string, size_t> cases_taken_in_;

	// Whether @p body reads streams of the program at its step and before it,
	// and nothing else: no fixed or later step, no constant without a value,
	// no quantifier, no temporal operator, and no stream of type tau, whose
	// comparisons are questions about specifications.
	bool plain(tref body) const {
		const size_t tau_type_of = get_ba_type_id<node>(tau_type<node>());
		return tau::get(body).find_top([&](tref n) {
			const auto& t = tau::get(n);
			if (is_child<node, tau::io_var>(n)) {
				const std::string& name = get_var_name<node>(n);
				return is_io_initial<node>(n)
					|| get_io_var_shift<node>(n) < 0
					|| reserved_(name) || name == "u"
					|| name == "this" || t.get_ba_type() == 0
					|| t.get_ba_type() == tau_type_of;
			}
			if (is_quantifier<node>(n) || is_uconst<node>(n)
				|| t.is(tau::ref) || t.is(tau::bf_fall)
				|| t.is(tau::bf_fex) || t.is(tau::fwd_shift)
				|| is_child_temporal_quantifier<node>(n)) return true;
			return t.is(tau::wff) && t.has_child()
				&& sat_needs_ltl_pipeline(t[0].value.nt);
		}) == nullptr;
	}

	// Whether the clauses @p open are rules too, beside those read. A clause that
	// needs the value of another output waits for its rules.
	result<bool> all_as_rules(trefs open) {
		result<bool> r;
		trefs later;
		for (bool put_in = false; !open.empty(); put_in = true) {
			for (tref c : open) {
				auto before = read;
				TAU_TRY(bool rules, clauses(c, tau::_T()));
				if (!rules && put_in) {
					read = before;
					TAU_TRY(rules, with_values_put_in(c));
				}
				if (rules) continue;
				read = std::move(before);
				later.push_back(c);
			}
			if (put_in && later.size() == open.size())
				return r.with_value(false);
			open = std::move(later);
			later.clear();
		}
		for (auto& [_, of] : read) {
			TAU_TRY(of.agree, all_agree(of));
			if (!of.agree) return r.with_value(false);
		}
		return r.with_value(true);
	}

	// Whether the type @p id has the values 0 and 1 only.
	static bool two_valued(size_t id) {
		return pack_type_is_two_element<node>(id)
			|| pack_modular_width<node>(id) == 1;
	}

	// Reads the clauses @p cs, whose outputs @p names are one group, by what they
	// mean where an output has two values only: with C1 where some values of the
	// others go with o = 1, and C0 where some go with o = 0, the clauses ask o = 1
	// where C1 holds without C0, and o = 0 where C0 holds without C1. These are all
	// they ask unless they bind two outputs together that are both free. The clauses
	// that name an output with more values are read beside these rules.
	result<bool> two_valued_group(const std::set<std::string>& names,
		const trefs& cs)
	{
		result<bool> r;
		std::map<std::string, tref> outs;
		for (tref c : cs)
			for (tref v : tau::get(c).select_top(
				is_child<node, tau::io_var>))
					if (names_output(v)
						&& names.contains(get_var_name<node>(v))
						&& two_valued(tau::get(v).get_ba_type()))
							outs.emplace(get_var_name<node>(v), v);
		if (outs.empty()) return r.with_value(false);
		trefs about, others;
		for (tref c : cs)
			(std::ranges::all_of(outputs_of_step(c), [&](const auto& n) {
				return outs.contains(n); }) ? about : others)
					.push_back(c);
		if (about.empty()) return r.with_value(false);
		// A clause that reads a step before 0 asks nothing there. A rule made
		// of several clauses would be silent where one of them still speaks.
		std::set<int_t> back;
		for (tref c : about) back.insert(get_max_shift<node>(
			tau::get(c).select_top(is_child<node, tau::io_var>)));
		if (back.size() > 1 && *back.rbegin() > from_)
			return r.with_value(false);
		const tref all = about.size() == 1 ? about.front()
			: tau::build_wff_and(about);
		tref asked = tau::_T();
		read.clear();
		for (const auto& [name, v] : outs) {
			const size_t type = tau::get(v).get_ba_type();
			// where o has each value for some values of the others, each of
			// which is taken out of the clauses that name it alone
			tref with[2];
			for (size_t bit : { size_t{ 0 }, size_t{ 1 } }) {
				trefs left;
				for (tref c : about) left.push_back(put_in(c, name,
					bit ? tau::_1(type) : tau::_0(type)));
				for (const auto& [other, w] : outs) {
					tref names_it = tau::_T();
					trefs rest;
					for (tref c : left)
						if (outputs_of_step(c).contains(other))
							names_it = both(names_it, c);
						else rest.push_back(c);
					if (rest.size() == left.size()) continue;
					const size_t of = tau::get(w).get_ba_type();
					rest.push_back(tau::build_wff_or(
						put_in(names_it, other, tau::_0(of)),
						put_in(names_it, other, tau::_1(of))));
					left = std::move(rest);
				}
				with[bit] = tau::_T();
				for (tref c : left) with[bit] = both(with[bit], c);
			}
			TAU_TRY(const bool free, together(with[0], with[1]));
			for (size_t bit : { size_t{ 0 }, size_t{ 1 } }) {
				const tref when = !free ? with[bit] : both(with[bit],
					tau::build_wff_neg(with[1 - bit]));
				TAU_TRY(const bool ever, together(when, tau::_T()));
				if (!ever) continue;
				const tref says = tau::build_bf_eq(tau::get(tau::bf, v),
					bit ? tau::_1(type) : tau::_0(type));
				if (!equation(says, when)) return r.with_value(false);
				asked = both(asked, tau::build_wff_or(
					tau::build_wff_neg(when), says));
			}
		}
		TAU_TRY(const bool more, together(asked, tau::build_wff_neg(all)));
		if (more) return r.with_value(false);
		for (auto& [_, of] : read) of.agree = true;
		return all_as_rules(std::move(others));
	}

	static tref both(tref a, tref b) {
		if (tau::get(a).equals_T()) return b;
		if (tau::get(b).equals_T()) return a;
		return tau::build_wff_and(a, b);
	}

	static trefs conjuncts(tref n) { return get_cnf_wff_clauses<node>(n); }

	// Whether @p c and @p d give one term two values, as i2[t] = 1 and i2[t] = 2 do:
	// the conditions of most rules differ in this way, and need no solver.
	static bool two_values(tref c, tref d) {
		if (!tau::get(c).child_is(tau::bf_eq)
			|| !tau::get(d).child_is(tau::bf_eq)) return false;
		auto fixed = [](tref n) {
			return !tau::get(n).find_top(is<node, tau::variable>); };
		for (size_t i : { size_t{ 0 }, size_t{ 1 } })
			for (size_t j : { size_t{ 0 }, size_t{ 1 } }) {
				const tref v = tau::get(c)[0].child(1 - i),
					w = tau::get(d)[0].child(1 - j);
				if (!fixed(v) || !fixed(w) || !tau::subtree_equals(
					tau::get(c)[0].child(i), tau::get(d)[0].child(j)))
						continue;
				use_hooks_guard<node> hooks_on(true);
				return tau::get(tau::build_bf_eq(v, w)).equals_F();
			}
		return false;
	}

	// Whether @p c and @p d exclude each other as they are written.
	static bool exclude(tref c, tref d) {
		return two_values(c, d)
			|| tau::subtree_equals(d, tau::build_wff_neg(c));
	}

	// Whether @p a and @p b can hold together, as far as Tau can tell: a question
	// that fails is answered by yes.
	result<bool> together(tref a, tref b) {
		result<bool> r;
		trefs cs;
		for (tref side : { a, b }) for (tref c : conjuncts(side)) {
			if (tau::get(c).equals_T()) continue;
			if (tau::get(c).equals_F()) return r.with_value(false);
			const tref not_c = tau::build_wff_neg(c);
			for (tref d : cs) if (tau::subtree_equals(d, not_c)
				|| two_values(c, d)) return r.with_value(false);
			cs.push_back(c);
		}
		if (cs.empty()) return r.with_value(true);
		auto asked = satisfiable_(cs.size() == 1 ? cs.front()
			: tau::build_wff_and(cs));
		if (!asked.has_value()) {
			append_rejected_candidate(r, "whether two conditions of an "
				"update exclude each other could not be decided",
				TAU_TO_STR(tau::build_wff_and(cs)),
				std::move(asked).report());
			return r.with_value(true);
		}
		const bool yes = asked.value();
		r.merge(std::move(asked));
		return r.with_value(yes);
	}

	// An equation of an output of the step, or of its complement, with a term that
	// names none.
	bool equation(tref fm, tref when) {
		const auto& f = tau::get(fm);
		if (!f.child_is(tau::bf_eq)) return false;
		for (size_t side : { size_t{ 0 }, size_t{ 1 } }) {
			tref o = f[0].child(side), v = f[0].child(1 - side);
			// the complement of an output has the value the output is
			// the complement of
			if (tau::get(o).child_is(tau::bf_neg)) {
				o = tau::get(o)[0].first();
				v = tau::build_bf_neg(v);
			}
			const auto& ot = tau::get(o);
			if (!ot.child_is(tau::variable)
				|| !ot[0].child_is(tau::io_var)
				|| !names_output(o) || names_output(v)) continue;
			const tref var = ot.first();
			auto& of = read[get_var_name<node>(var)];
			if (!of.stream) of.stream = tau::geth(tau::trim2(var));
			of.rules.push_back({ tau::geth(when), tau::geth(fm),
				tau::geth(v) });
			of.note(of.rules.back());
			if (tau::get(when).equals_T()) of.never_free = true;
			return true;
		}
		return false;
	}

	result<bool> clauses(tref fm, tref when) {
		result<bool> r;
		// a rule that never speaks stands for no body of its own
		if (tau::get(when).equals_F()) return r.with_value(false);
		for (tref c : conjuncts(fm)) {
			if (tau::get(c).equals_T()) continue;
			// A statement about the inputs is no rule for an output, unless it
			// asks nothing any more, as one about steps that are over.
			if (!names_output(c)) {
				TAU_TRY(const bool asks, together(when,
					tau::build_wff_neg(c)));
				if (asks) return r.with_value(false);
				continue;
			}
			if (!tau::get(c).child_is(tau::wff_or)) {
				if (!equation(c, when)) return r.with_value(false);
				continue;
			}
			TAU_TRY(const bool rules, choice(c, when));
			if (!rules) return r.with_value(false);
		}
		return r.with_value(true);
	}

	// The names of the outputs of the step in @p fm.
	static std::set<std::string> outputs_of_step(tref fm) {
		std::set<std::string> names;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
			if (names_output(v)) names.insert(get_var_name<node>(v));
		return names;
	}

	// Reads the clause @p c about one output with the values of the others it
	// names put in: `o3[t] = 3 -> o5[t] = 0` beside `o3[t] = o3[t-1] + 1` is a rule of o5
	// that reads o3[t-1]. An update of o3 that comes later changes the values o3 has
	// and not this rule, as when the two had been written with o3[t-1].
	//
	// Each output put in multiplies the rules by its own. So one clause takes in
	// the cases of others twice at most, those they took in themselves counted: a
	// chain of outputs, each with two cases by the one before it, would have a
	// rule for each way through it.
	result<bool> with_values_put_in(tref c) {
		result<bool> r;
		const auto names = outputs_of_step(c);
		for (const std::string& about : names) {
			// the clause with its conditions so far, one for each choice
			// of a rule for every other output
			std::vector<std::pair<tref, tref>> cases{ { tau::_T(), c } };
			bool known = names.size() > 1;
			size_t taken_in = 0;
			for (const std::string& name : names) {
				if (name == about) continue;
				auto of = read.find(name);
				if (of != read.end()) taken_in += cases_taken_in_[name]
					+ (of->second.rules.size() > 1 ? 1 : 0);
				if (of == read.end() || taken_in > 2) known = false;
				else { TAU_TRY(known, speaks_always(of->second)); }
				if (!known) break;
				std::vector<std::pair<tref, tref>> next;
				for (const auto& [when, fm] : cases)
					for (const auto& rule : of->second.rules)
						next.emplace_back(both(when, rule.when->get()),
							put_in(fm, name, rule.value->get()));
				cases = std::move(next);
			}
			if (!known) continue;
			const auto before = read;
			bool rules = true;
			for (const auto& [when, fm] : cases) {
				if (tau::get(when).equals_F()) continue;
				TAU_TRY(rules, clauses(fm, when));
				if (!rules) break;
			}
			if (rules) {
				size_t& most = cases_taken_in_[about];
				most = std::max(most, taken_in);
				return r.with_value(true);
			}
			read = before;
		}
		return r.with_value(false);
	}

	// @p fm with @p value for the output @p name at the step.
	static tref put_in(tref fm, const std::string& name, tref value) {
		use_hooks_guard<node> hooks_on(true);
		subtree_map<node, tref> values;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
			if (names_output(v) && get_var_name<node>(v) == name)
				values.emplace(tau::get(tau::bf, v), value);
		return tau::reget(rewriter::replace<node>(fm, values));
	}

	result<bool> choice(tref fm, tref when) {
		result<bool> r;
		trefs speak;
		for (tref d : get_dnf_wff_clauses<node>(fm))
			if (names_output(d)) speak.push_back(d);
			else when = both(when, tau::build_wff_neg(d));
		if (speak.size() == 1 && std::ranges::all_of(
			conjuncts(speak.front()), names_output))
				return clauses(speak.front(), when);
		// each operand as its condition and what it says there
		std::vector<std::pair<tref, tref>> cases;
		tref none = when;
		for (tref d : speak) {
			tref on = tau::_T(), says = tau::_T();
			for (tref c : conjuncts(d))
				(names_output(c) ? says : on) =
					both(names_output(c) ? says : on, c);
			if (tau::get(on).equals_T()) return r.with_value(false);
			for (const auto& [other, says_there] : cases) {
				if (tau::subtree_equals(says, says_there)) continue;
				TAU_TRY(const bool overlap, together(both(when, on),
					other));
				if (overlap) return r.with_value(false);
			}
			none = both(none, tau::build_wff_neg(on));
			cases.emplace_back(on, says);
		}
		// where none of the cases holds the body has no answer
		TAU_TRY(const bool left_out, together(none, tau::_T()));
		if (left_out) return r.with_value(false);
		for (const auto& [on, says] : cases) {
			TAU_TRY(const bool rules, clauses(says, both(when, on)));
			if (!rules) return r.with_value(false);
		}
		return r.with_value(true);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__OUTPUT_RULES_H__
