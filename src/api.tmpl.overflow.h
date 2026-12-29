// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// api.tmpl.overflow.h - the overflow warnings of a realizability check: the
// operations without an exact value that a run of the specification
// reaches (README, "Overflow warnings").

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "api.h"
#include "bounded_call.h"
#include "ltl_self_check.h"
#include "print_syntax.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "api"

namespace idni::tau_lang {

namespace api_detail {

struct overflow_case {
	tref hit;          // the condition and the atom that reads the operation
	std::string text;  // the operation as written
	const char* what;
};

template <NodeType node>
std::vector<overflow_case> overflow_cases(tref spec, report& checked) {
	using tau = tree<node>;
	const bool widening = pack_widening_active<node>();
	std::vector<overflow_case> checks;
	std::map<std::string, std::set<std::string>> seen;
	auto is_constant = [](tref b) {
		const auto& t = tau::get(b);
		return t.has_child() && is<node>(t.first(), { tau::ba_constant, tau::bf_t, tau::bf_f });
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
		// Match the operation as written to the width used by the
		// decision. Widening its operands independently can give a
		// different value (for example, the complement of a narrow word).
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
		if (written_ops.empty()) continue;
		// An atom can hold many operations. Print and store the atom
		// just once, and only if one of them has a case to check.
		std::set<std::string>* operations = nullptr;
		// Only a different tree can supply different operands.
		const auto wide_ops = wide == written ? trefs{} : tau::get(wide).select_all(is_case_op);
		const bool paired = std::ranges::equal(written_ops, wide_ops, [](tref a, tref b) {
			return tau::get(a).get_type() == tau::get(b).get_type()
				&& tau::get(b).children_size() == 2;
		});
		for (size_t i = 0; i < written_ops.size(); ++i) {
			const auto& o = tau::get(written_ops[i]);
			if (o.children_size() != 2) continue;
			// The decision itself already covers an exact division. Only
			// under widening, a subtraction below 0 and a shift that loses
			// bits fall outside the overflow-free widths.
			const bool division = o.is(tau::bf_div) || o.is(tau::bf_mod);
			if (division ? o.value.ext : !widening) continue;
			const tref a = o.first(), b = o.second();
			tref wa = a, wb = b;
			const size_t type = tau::get(b).get_ba_type();
			const bool is_signed = type && !pack_ends_order<node>(type);
			if (is_signed) {
				// its operands, as the engines read them
				auto lowered = [](tref x) {
					return pack_lower_readings<node>(
						with_linked_operations<node>(x));
				};
				auto la = lowered(tau::trim_right_sibling(a)), lb = lowered(b);
				if (!la.has_value() || !lb.has_value()) continue;
				wa = la.value(), wb = lb.value();
			} else if (paired) {
				const auto& calc = tau::get(wide_ops[i]);
				wa = calc.first(), wb = calc.second();
			}
			auto add = [&](tref when, const char* says) {
				if (!when) return;
				if (!operations) operations = &seen[TAU_TO_STR(atom)];
				auto text = TAU_TO_STR(a);
				text.append(" ").append(print_syntax::of(o.get_type()).sign).append(" ");
				text += TAU_TO_STR(b);
				if (operations->insert(text + ": " + says).second)
					checks.push_back({ tau::build_wff_and(when, atom),
						std::move(text), says });
			};
			if (o.is(tau::bf_sub)) {
				if (!(is_constant(a) && is_constant(b)))
					add(tau::build_bf_lt(wa, wb),
						"the subtraction goes below 0, where it has no exact value");
				continue;
			}
			if (o.is(tau::bf_shl)) {
				if (!is_constant(b))
					add(tau::build_bf_neq(tau::build_bf_shr(
						tau::build_bf_shl(wa, wb), wb), wa),
						"the shift by a variable amount pushes bits out, which are lost");
				continue;
			}
			tref zero = tau::build_bf_eq_0(wb);
			if (!is_constant(b) || tau::get(b).equals_0() || tau::get(zero).equals_T()) {
				if (o.is(tau::bf_mod)) add(zero,
					"the divisor is 0, where the remainder is the dividend");
				else add(zero, is_signed
					? "the divisor is 0, where the quotient is 1 for a negative "
						"dividend and -1 for any other"
					: "the divisor is 0, where the quotient is the maximum of its type");
			}
			// Even a nonzero constant divisor can overflow: the least
			// signed number has no opposite at the written width.
			if (!is_signed || !o.is(tau::bf_div)) continue;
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
			add(wraps, "the least number of its type is divided by "
				"-1, where the quotient wraps to the least number");
		}
	}
	return checks;
}

} // namespace api_detail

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
	const auto checks = api_detail::overflow_cases<node>(spec, checked);
	if (checks.empty()) return keep_checks();
	const bool realizable_verdict = r.value();
	const bool has_input = realizable_verdict && atom_has_any_input<node>(spec);
	// Only a conjunction of always clauses gives a single step on
	// which to solve for an example.
	tref step = nullptr;
	for (tref c : get_cnf_wff_clauses<node>(spec)) {
		const auto& t = tau::get(c);
		if (!t.child_is(tau::wff_always)) { step = nullptr; break; }
		tref body = t[0].first();
		step = step ? tau::build_wff_and(step, body) : body;
	}
	// what prints is the decision of the specification, not of its checks
	const inner_question_scope quiet;
	// An inner timeout leaves the outer verdict intact. Discard the
	// caches that saw a missing answer and give its reason in the warning.
	tref previous = nullptr;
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
		if (!answer) previous = nullptr; // never reuse an unfinished check
		checked.append(std::move(a).report());
		return answer;
	};
	auto because = [&] { return why.empty() ? std::string{} : ": " + why; };
	// @p s asked at the steps whose reads exist, as the atoms of spec are
	auto from_first_read = [](tref s) {
		const int_t k = get_deepest_lookback<node>(s);
		return k ? statement_from<node>(s, k, [](tref x) { return x; }) : s;
	};
	auto describe = [&](tref condition) -> std::string {
		// Reachability needs one input trace, while sat quantifies
		// over every input. Ask about the inputs as outputs.
		const auto hit = ask([&] {
			return sat(inputs_as_outputs<node>(tau::build_wff_and(spec,
				from_first_read(tau::build_wff_sometimes(condition)))),
				true); });
		// undecided: the operation may be reached
		if (!hit) return "whether a run of the specification reaches it "
			"could not be decided" + because();
		if (!*hit) return {};
		std::string who;
		if (realizable_verdict) {
			// forced: no controller keeps that step away
			const auto avoided = ask([&] {
				return realizable(tau::build_wff_and(spec,
					from_first_read(tau::build_wff_always(
						tau::build_wff_neg(condition)))), true); });
			if (!avoided) who = "; whether a controller can avoid it could not be "
				"decided" + because();
			else if (*avoided) who = "; a controller can avoid it";
			else who = has_input ? "; the inputs can force it on every controller"
				: "; every run reaches it";
		}
		std::string example;
		if (step) {
			const auto sol = ask([&] {
				return solve(tau::build_wff_and(step, condition)); });
			if (sol) {
				for (const auto& [var, val] : *sol) {
					example += example.empty() ? " (for example " : ", ";
					example += TAU_TO_STR(var) + " = "
						+ *literal_of_solution<node>(var, val, 0, nullptr, &checked);
				}
				if (!example.empty()) example += ")";
			}
		}
		return "a run of the specification reaches it" + example + who;
	};
	// Consecutive operations such as a/d and b%d in one atom ask the
	// same three questions. Keep just the last answer, in warning order.
	std::string description;
	for (const auto& c : checks) {
		check_limits();
		if (c.hit != previous) {
			previous = c.hit;
			description = describe(c.hit);
		}
		if (!description.empty())
			r.warning(std::string("overflow: ") + c.what + ", and " + description,
				{{ label::value, truncate_for_message(c.text) }});
	}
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

} // namespace idni::tau_lang
