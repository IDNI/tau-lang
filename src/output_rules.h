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
 * read where their conditions exclude each other and leave no case out.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct output_rules_reader {
	using tau = tree<node>;
	/// Whether a formula of the step is satisfiable; it holds no time
	/// constraint.
	using question = std::function<result<bool>(tref)>;

	/// The rules read, by the name of their output, each output's in the order
	/// they were read. No two of one output give it different values at a step.
	std::map<std::string, output_rules<node>> read;

	/// @param satisfiable The question about two conditions.
	/// @param reserved Whether a stream of this name is Tau's own: a body that
	/// names one is no rule.
	output_rules_reader(question satisfiable,
		std::function<bool(const std::string&)> reserved)
		: satisfiable_(std::move(satisfiable)),
		  reserved_(std::move(reserved)) {}

	/// @brief Reads @p body.
	/// @return Whether all of @p body is such rules; when not, `read` is of no
	/// use.
	result<bool> operator()(tref body) {
		result<bool> r;
		if (!plain(body)) return r.with_value(false);
		TAU_TRY(const bool rules, clauses(body, tau::_T()));
		if (!rules) return r.with_value(false);
		for (const auto& [_, of] : read)
			for (size_t i = 0; i < of.rules.size(); ++i)
				for (size_t j = i + 1; j < of.rules.size(); ++j) {
					TAU_TRY(const bool agree, agree_(of.rules[i],
						of.rules[j]));
					if (!agree) return r.with_value(false);
				}
		return r.with_value(true);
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

	static bool timed(tref n) {
		return tau::get(n).find_top(is<node, tau::constraint>) != nullptr;
	}

	static tref both(tref a, tref b) {
		if (tau::get(a).equals_T()) return b;
		if (tau::get(b).equals_T()) return a;
		return tau::build_wff_and(a, b);
	}

	static trefs conjuncts(tref n) { return get_cnf_wff_clauses<node>(n); }

	// Whether @p a and @p b can hold together, as far as Tau can tell: a time
	// constraint is left out, and a question that fails is answered by yes.
	result<bool> together(tref a, tref b) {
		result<bool> r;
		trefs cs;
		for (tref side : { a, b }) for (tref c : conjuncts(side)) {
			if (timed(c)) continue;
			const tref not_c = tau::build_wff_neg(c);
			for (tref d : cs) if (tau::subtree_equals(d, not_c))
				return r.with_value(false);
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

	result<bool> agree_(const output_rule<node>& a,
		const output_rule<node>& b)
	{
		result<bool> r;
		const tref v = a.value->get(), w = b.value->get();
		if (tau::subtree_equals(v, w)) return r.with_value(true);
		TAU_TRY(const bool clash, together(both(a.when->get(),
			b.when->get()), tau::build_bf_neq(v, w)));
		return r.with_value(!clash);
	}

	// An equation of an output of the step with a term that names none.
	bool equation(tref fm, tref when) {
		const auto& f = tau::get(fm);
		if (!f.child_is(tau::bf_eq)) return false;
		for (size_t side : { size_t{ 0 }, size_t{ 1 } }) {
			const tref o = f[0].child(side), v = f[0].child(1 - side);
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
			// a statement about the inputs is no rule for an output
			if (!names_output(c)) return r.with_value(false);
			if (!tau::get(c).child_is(tau::wff_or)) {
				if (!equation(c, when)) return r.with_value(false);
				continue;
			}
			TAU_TRY(const bool rules, choice(c, when));
			if (!rules) return r.with_value(false);
		}
		return r.with_value(true);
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
			for (const auto& [other, _] : cases) {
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
