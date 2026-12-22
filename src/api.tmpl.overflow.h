// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// api.tmpl.overflow.h - the overflow warnings of a realizability check: the
// operations without an exact value that a run of the specification
// reaches (README, "Overflow warnings").

#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "api.h"
#include "bounded_call.h"
#include "ltl_self_check.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "api"

namespace idni::tau_lang {

template <NodeType node>
void api<node>::add_overflow_warnings(tref spec, result<bool>& r) {
	using tau = tree<node>;
	if (!overflow_warnings_param || !r.has_value() || !spec) return;
	// The questions below are Tau's own, about spec: their reports are kept
	// for the benchmarks and a reprint, and no print shows what they say.
	// The warnings added to r are the answer.
	report checked;
	auto checks_scope = checked.open("overflow checks");
	auto keep_checks = [&] {
		checks_scope.close();
		// the scope alone: nothing was asked
		if (checked.nodes().size() < 2) return;
		report kept;
		append_rejected_candidate(kept, "Tau's own questions about the "
			"operations a run reaches; their answers are the warnings",
			"overflow checks", std::move(checked));
		hide_rejected_candidates(kept, [](const std::string& m) {
			TAU_LOG_DEBUG << "Overflow check: " << m; });
		r.append(std::move(kept));
	};
	// a specification is checked as its main formula, its definitions
	// applied, as the decision read it
	if (tau::get(spec).is(tau::spec)) {
		auto applied = apply_all_defs(spec);
		if (!applied.has_value()) {
			checked.append(std::move(applied).report());
			r.warning("overflow: the operations were not checked, as the "
				"definitions of the specification could not be applied");
			return keep_checks();
		}
		spec = applied.value();
		checked.append(std::move(applied).report());
	}
	// the warnings are about the values of a run: a formula over streams
	if (!spec || !tau::get(spec).is(tau::wff)
		|| !tau::get(spec).find_top(is_child<node, tau::io_var>))
			return keep_checks();
	const bool realizable_verdict = r.value();
	// Under widening a subtraction below 0 and a shift that loses bits are
	// the cases the overflow-free widths do not cover; a division or a
	// remainder by 0 has no exact value in either mode.
	const bool widening = pack_widening_active<node>();
	struct check {
		tref hit;          // the operation's case, conjoined with its atom
		std::string text;  // the operation as written
		std::string what;  // what happens in that case
	};
	std::vector<check> checks;
	std::set<std::pair<std::string, std::string>> seen;
	size_t unchecked = 0;
	auto is_constant = [](tref b) {
		const auto& t = tau::get(b);
		return t.has_child() && (t[0].is_ba_constant()
			|| t[0].is(tau::bf_t) || t[0].is(tau::bf_f));
	};
	// the names of the variables the quantifiers of spec bind
	std::set<tref> bound;
	for (tref q : tau::get(spec).select_all(
		is_logical_or_functional_quant<node>))
			if (tref v = tau::get(q).first(); v && tau::get(v).has_child())
				bound.insert(tau::get(v).first());
	auto reads_bound = [&](tref n) {
		return tau::get(n).find_top([&](tref m) {
			const auto& t = tau::get(m);
			return t.is(tau::variable) && t.has_child()
				&& bound.contains(t.first());
		}) != nullptr;
	};
	auto is_case_op = is<node>({ tau::bf_sub, tau::bf_div, tau::bf_mod,
		tau::bf_shl });
	// a comparison chain `x <= y <= z` (bf_interval) is an atom here too:
	// its operations are reached like those of `x <= y && y <= z`
	auto is_checked_atom = [](tref n) {
		return is_atomic_fm<node>(n) || (tau::get(n).is(tau::wff)
			&& tau::get(n).child_is(tau::bf_interval));
	};
	for (tref atom : tau::get(spec).select_all(is_checked_atom)) {
		// The checks below conjoin the atom with spec outside every
		// binder, where a variable bound above the atom would be free.
		if (!bound.empty() && reads_bound(atom)) continue;
		// A case is tested on the operands the atom computes with, at the
		// width its decision widens it to: widened on its own, a case such
		// as `o3' = 0` is read at the written width and holds where the
		// atom's own operand does not. The widened operations are those of
		// the written ones in the same order; if the pass changed their
		// number or kinds, the written operands stand.
		tref wide = atom;
		if (widening) {
			auto widened = pack_widen_arithmetic<node>(atom);
			if (widened.has_value() && widened.value())
				wide = widened.value();
			checked.append(std::move(widened).report());
		}
		// the operations as they are written: a signed one is computed with
		// unsigned operators, which are none of its cases
		tref written = pack_raise_readings<node>(atom);
		const auto written_ops = tau::get(written).select_all(is_case_op);
		const auto wide_ops = tau::get(wide).select_all(is_case_op);
		bool paired = written_ops.size() == wide_ops.size();
		for (size_t i = 0; paired && i < written_ops.size(); ++i)
			paired = tau::get(written_ops[i]).get_type()
				== tau::get(wide_ops[i]).get_type()
				&& tau::get(wide_ops[i]).children_size() == 2;
		for (size_t i = 0; i < written_ops.size(); ++i) {
			tref op = written_ops[i];
			const auto& o = tau::get(op);
			if (o.children_size() != 2) continue;
			tref a = o.child(0), b = o.child(1);
			tref wa = paired ? tau::get(wide_ops[i]).child(0) : a;
			tref wb = paired ? tau::get(wide_ops[i]).child(1) : b;
			const size_t type = tau::get(b).get_ba_type();
			const bool is_signed = type && !pack_ends_order<node>(type);
			if (is_signed) {
				// its operands, as the engines read them
				auto la = pack_lower_readings<node>(
					tau::trim_right_sibling(a));
				auto lb = pack_lower_readings<node>(b);
				if (!la.has_value() || !lb.has_value()) continue;
				wa = la.value(), wb = lb.value();
			}
			tref cond = nullptr;
			std::string sym, what;
			switch (o.get_type()) {
			case tau::bf_sub:
				if (!widening || (is_constant(a) && is_constant(b))) break;
				cond = tau::build_bf_lt(wa, wb), sym = " - ";
				what = "the subtraction goes below 0, where it has no "
					"exact value";
				break;
			case tau::bf_div:
			case tau::bf_mod:
				cond = tau::build_bf_eq_0(wb);
				// a constant divisor is a case only when it is 0
				if (is_constant(b) && !tau::get(b).equals_0()
					&& !tau::get(cond).equals_T())
				{
					cond = nullptr;
					break;
				}
				sym = o.get_type() == tau::bf_div ? " / " : " % ";
				what = o.get_type() == tau::bf_div
					? is_signed ? "the divisor is 0, where the quotient "
						"is 1 for a negative dividend and -1 for any "
						"other"
					: "the divisor is 0, where the quotient is the "
						"maximum of its type"
					: "the divisor is 0, where the remainder is the "
						"dividend";
				break;
			case tau::bf_shl:
				if (!widening || is_constant(b)) break;
				cond = tau::build_bf_neq(tau::build_bf_shr(
					tau::build_bf_shl(wa, wb), wb), wa);
				sym = " << ";
				what = "the shift by a variable amount pushes bits out, "
					"which are lost";
				break;
			default: break;
			}
			auto add_check = [&](tref when, const std::string& says) {
				const std::string text = TAU_TO_STR(a) + sym
					+ TAU_TO_STR(b);
				if (!seen.emplace(text + ": " + says,
					TAU_TO_STR(atom)).second) return;
				if (checks.size() >= overflow_warnings_max) {
					++unchecked;
					return;
				}
				checks.push_back({ tau::build_wff_and(when, atom), text,
					says });
			};
			if (cond) add_check(cond, what);
			// The least number of a signed type has no opposite in it, so
			// its quotient by -1 wraps, unless it is computed a bit wider
			// (the exact mark, `overflow off`).
			if (!is_signed || o.value.ext || o.get_type() != tau::bf_div)
				continue;
			const size_t n = pack_modular_width<node>(type);
			if (!n) continue;
			tref least = pack_modular_constant<node>(type,
				"1" + std::string(n - 1, '0'));
			tref minus_one = pack_modular_constant<node>(type,
				std::string(n, '1'));
			if (!least || !minus_one) continue;
			tref wraps = tau::build_wff_and(tau::build_bf_eq(wa, least),
				tau::build_bf_eq(wb, minus_one));
			if (tau::get(wraps).equals_F()) continue;
			sym = " / ";
			add_check(wraps, "the least number of its type is divided by "
				"-1, where the quotient wraps to the least number");
		}
	}
	// One step of the specification: the bodies of its always conjuncts,
	// without their always, so an example is a step of a run and not only
	// a solution of the case. Another shape (a conjunct that is not an
	// always) leaves the example out.
	tref step = nullptr;
	for (tref c : get_cnf_wff_clauses<node>(spec)) {
		const auto& t = tau::get(c);
		if (!t.child_is(tau::wff_always)) { step = nullptr; break; }
		tref body = t[0].first();
		step = step ? tau::build_wff_and(step, body) : body;
	}
	// the trace printed is the one of the specification, not its checks
	fixpoint_trace_scope quiet(false);
	// The warnings are optional: a question of theirs that passes a time
	// budget (bv-solve-timeout) has no answer and drops its own warning,
	// but never the verdict in r. The flag the budget leaves would reach
	// the boundary of the unit of work, which turns any exhausted budget
	// into an error without a value, so each question runs in a scope of
	// its own that keeps the flag (time_budget_handled). What the question
	// left in the caches was computed from the missing answer, so they are
	// emptied; no reference into one is held between two questions.
	// A question without an answer leaves in `why` what stopped it: the
	// limit that ran out, named as its own error names it, or the error of
	// the question, whose report no print shows; the warning that reads
	// the missing answer says it.
	std::string why;
	auto ask = [&](auto&& question) {
		using value_t = std::remove_cvref_t<decltype(question().value())>;
		std::optional<value_t> answer;
		why.clear();
		time_budget_handled budget;
		auto a = question();
		if (budget.ran_out()) {
			why = time_budget_exhausted();
			tree<node>::clear_caches();
		} else if (a.has_value()) answer = a.value();
		else {
			why = self_check_detail::failure_text(a.report());
			if (why.empty())
				why = "the check ended without an answer or an error";
			else why = "the check failed: " + why;
		}
		checked.append(std::move(a).report());
		return answer;
	};
	auto because = [&] { return why.empty() ? std::string{} : ": " + why; };
	// A value of the example is written as a `solve` solution writes it:
	// the top and the bottom of the variable's type as its own constant. A
	// bare `1` of a bitvector is all ones, which a reader of `i2[t]:bv[8] =
	// 1` takes for the number one, and the example then seems to miss the
	// case it shows.
	auto value_text = [&](tref var, tref val) -> std::string {
		using tt = typename tau::traverser;
		if (tt(val) | tau::ba_constant) return TAU_TO_STR(val);
		const size_t t = tau_lang::find_ba_type<node>(var);
		if (t == 0) return TAU_TO_STR(val);
		std::stringstream ss;
		auto ser = tau_lang::serialize_constant<node>(ss, val, t);
		const bool written = ser.has_value() && ser.value();
		checked.append(std::move(ser).report());
		if (!written) return TAU_TO_STR(val);
		auto type_name = ba_types<node>::name(t);
		if (!type_name.has_value()) {
			checked.append(std::move(type_name).report());
			return TAU_TO_STR(val);
		}
		return "{ " + ss.str() + " }" + type_name.value();
	};
	for (const auto& c : checks) {
		// reached: some trace of the specification has a step where the
		// operation's case holds and its atom is true there, so the
		// value Tau gives the operation is the one the atom reads. sat
		// reads the inputs universally (a sometimes on an input alone is
		// unsatisfiable), so they are read as outputs here: the divisor
		// i2[t] of i1[t] / i2[t] is 0 on some trace, whatever a
		// controller does.
		const auto hit = ask([&] {
			return sat(inputs_as_outputs<node>(tau::build_wff_and(
				spec, tau::build_wff_sometimes(c.hit)))); });
		// undecided: the operation may be reached
		if (!hit) {
			r.warning("overflow: " + c.what + ", and whether a run of the "
				"specification reaches it could not be decided"
				+ because(),
				{{ label::value, truncate_for_message(c.text) }});
			continue;
		}
		if (!*hit) continue;
		std::string who;
		if (realizable_verdict) {
			// forced: no controller keeps that step away
			const auto avoided = ask([&] {
				return realizable(tau::build_wff_and(spec,
					tau::build_wff_always(tau::build_wff_neg(c.hit)))); });
			who = !avoided
				? "; whether a controller can avoid it could not be "
					"decided" + because()
				: *avoided ? "; a controller can avoid it"
				: "; the inputs can force it on every controller";
		}
		std::string example;
		if (step)
			if (const auto sol = ask([&] {
				return solve(tau::build_wff_and(step, c.hit)); }))
			{
				for (const auto& [var, val] : *sol) {
					example += example.empty() ? " (for example " : ", ";
					example += TAU_TO_STR(var) + " = "
						+ value_text(var, val);
				}
				if (!example.empty()) example += ")";
			}
		r.warning("overflow: " + c.what + ", and a run of the "
			"specification reaches it" + example + who,
			{{ label::value, truncate_for_message(c.text) }});
	}
	if (unchecked)
		r.warning("overflow: " + std::to_string(unchecked) + " further "
			"operations were not checked (at most "
			+ std::to_string(overflow_warnings_max) + " are)");
	keep_checks();
}

/** @internal @copydoc api::add_sometimes_input_hint @endinternal */
template <NodeType node>
void api<node>::add_sometimes_input_hint(tref spec, result<bool>& r) {
	if (!r.has_value() || r.value() || !spec) return;
	auto reads_input_eventually = [](tref n) {
		const auto& t = tau::get(n);
		const bool eventually = t.child_is(tau::wff_sometimes)
			|| (t.child_is(tau::wff_neg)
				&& tau::get(t[0].first()).child_is(tau::wff_always));
		return eventually && atom_has_any_input<node>(n);
	};
	if (!tau::get(spec).find_top(reads_input_eventually)) return;
	r.warning("hint: `sometimes χ` and `!always !χ` ask that every input "
		"sequence reaches χ; the programs for which some input sequence "
		"reaches χ are the complement of a value, `{ always !χ }:tau'`, "
		"decided with `sat { always !χ }:tau' != 0`");
}

/** @internal @copydoc api::add_free_variable_warning @endinternal */
template <NodeType node>
void api<node>::add_free_variable_warning(const free_variable_reading& read,
	result<bool>& r, bool universal)
{
	if (read.empty()) return;
	std::string list, uconsts;
	for (const auto& [name, constant] : read) {
		if (!list.empty()) list += ", ", uconsts += ", ";
		list += name, uconsts += "<" + constant + ">";
	}
	// `bot:qint` without braces is the product of the variables b, o and t
	// (one variable `bot` without charvar), not the least element, which is
	// written `{bot}:qint`: say so when the names spell one of the words
	std::set<std::string> names;
	for (const auto& [name, constant] : read) names.insert(name);
	auto spells = [&](std::string_view w) {
		if (names.contains(std::string(w))) return true;
		for (char c : w)
			if (!names.contains(std::string(1, c))) return false;
		return true;
	};
	std::string hint;
	for (std::string_view w : { "bottom", "bot", "top" })
		if (spells(w)) {
			hint = std::string("; `") + std::string(w) + "` written "
				"without braces is read as variables: the least and "
				"the greatest element are written {bot}:T and {top}:T";
			break;
		}
	r.warning((read.size() == 1
			? "the free variable " + list + " is read as the "
				"uninterpreted constant " + uconsts
			: "the free variables " + list + " are read as the "
				"uninterpreted constants " + uconsts)
		+ ", " + (universal ? "universally" : "existentially")
		+ " quantified from the outside" + hint);
}

} // namespace idni::tau_lang
