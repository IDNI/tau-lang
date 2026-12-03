// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// api.tmpl.overflow.h - the overflow warnings of a realizability check: the
// operations without an exact value that a run of the specification
// reaches (README, "Overflow warnings").

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "api.h"

namespace idni::tau_lang {

template <NodeType node>
void api<node>::add_overflow_warnings(tref spec, result<bool>& r) {
	using tau = tree<node>;
	if (!overflow_warnings_param || !r.has_value()) return;
	if (!spec || !tau::get(spec).is(tau::wff)) return;
	// the warnings are about the values of a run: a formula over streams
	if (!tau::get(spec).find_top(is_child<node, tau::io_var>)) return;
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
	for (tref atom : tau::get(spec).select_all(is_atomic_fm<node>)) {
		for (tref op : tau::get(atom).select_all(is<node>({ tau::bf_sub,
			tau::bf_div, tau::bf_mod, tau::bf_shl })))
		{
			const auto& o = tau::get(op);
			if (o.children_size() != 2) continue;
			tref a = o.child(0), b = o.child(1);
			tref cond = nullptr;
			std::string sym, what;
			switch (o.get_type()) {
			case tau::bf_sub:
				if (!widening || (is_constant(a) && is_constant(b))) break;
				cond = tau::build_bf_lt(a, b), sym = " - ";
				what = "the subtraction goes below 0, where it has no "
					"exact value";
				break;
			case tau::bf_div:
			case tau::bf_mod:
				if (is_constant(b)) break;
				cond = tau::build_bf_eq_0(b);
				sym = o.get_type() == tau::bf_div ? " / " : " % ";
				what = o.get_type() == tau::bf_div
					? "the divisor is 0, where the quotient is the "
						"maximum of its type"
					: "the divisor is 0, where the remainder is the "
						"dividend";
				break;
			case tau::bf_shl:
				if (!widening || is_constant(b)) break;
				cond = tau::build_bf_neq(tau::build_bf_shr(
					tau::build_bf_shl(a, b), b), a);
				sym = " << ";
				what = "the shift by a variable amount pushes bits out, "
					"which are lost";
				break;
			default: break;
			}
			if (!cond) continue;
			std::string text = TAU_TO_STR(a) + sym + TAU_TO_STR(b);
			if (!seen.emplace(text, TAU_TO_STR(atom)).second) continue;
			if (checks.size() >= overflow_warnings_max) {
				++unchecked;
				continue;
			}
			checks.push_back({ tau::build_wff_and(cond, atom),
				std::move(text), std::move(what) });
		}
	}
	for (const auto& c : checks) {
		// reached: some trace of the specification has a step where the
		// operation's case holds and its atom is true there, so the
		// value Tau gives the operation is the one the atom reads. sat
		// reads the inputs universally (a sometimes on an input alone is
		// unsatisfiable), so they are read as outputs here: the divisor
		// i2[t] of i1[t] / i2[t] is 0 on some trace, whatever a
		// controller does.
		auto reached = sat(inputs_as_outputs<node>(tau::build_wff_and(
			spec, tau::build_wff_sometimes(c.hit))));
		if (!reached.has_value() || !reached.value()) continue;
		std::string who;
		if (realizable_verdict) {
			// forced: no controller keeps that step away
			auto avoided = realizable(tau::build_wff_and(spec,
				tau::build_wff_always(tau::build_wff_neg(c.hit))));
			if (avoided.has_value()) who = avoided.value()
				? "; a controller can avoid it"
				: "; the inputs can force it on every controller";
		}
		std::string example;
		if (auto sol = solve(c.hit); sol.has_value()) {
			for (const auto& [var, val] : sol.value()) {
				example += example.empty() ? " (for example " : ", ";
				example += TAU_TO_STR(var) + " = " + TAU_TO_STR(val);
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
		"reaches χ are `{ always !χ }:tau'`, decided with "
		"`sat { always !χ }:tau' != 0`");
}

/** @internal @copydoc api::add_free_variable_warning @endinternal */
template <NodeType node>
void api<node>::add_free_variable_warning(tref spec, tref decided,
	result<bool>& r, bool universal)
{
	const auto names = spec_free_variables<node>(spec);
	if (names.empty()) return;
	const auto consts = free_variable_constants<node>({ decided }, names);
	std::string list, uconsts;
	for (size_t i = 0; i < names.size(); ++i) {
		if (!list.empty()) list += ", ", uconsts += ", ";
		list += names[i], uconsts += "<" + consts[i] + ">";
	}
	r.warning((names.size() == 1
			? "the free variable " + list + " is read as the "
				"uninterpreted constant " + uconsts
			: "the free variables " + list + " are read as the "
				"uninterpreted constants " + uconsts)
		+ ", " + (universal ? "universally" : "existentially")
		+ " quantified from the outside");
}

} // namespace idni::tau_lang
