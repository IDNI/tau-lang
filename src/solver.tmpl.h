// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SOLVER_TMPL_H__
#define __IDNI__TAU__SOLVER_TMPL_H__

#include <sstream>

#include "ba_reading.h"
#include "global_limits.h"
#include "splitter.h"
#include "backends/bdds/data_bdd.h"

#include <unordered_map>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "solver"

// In what follows we use the algorithms and notations of TABA book (cf.
// Section 3.2). Check (https://github.com/IDNI/tau-lang/blob/main/docs/taba.pdf)
// for the details.

namespace idni::tau_lang {

/**
 * @internal
 * @brief @p t reduced by bf_reduce_canonical, with each constant that is
 * left marked tau_ba::written_relative and is syntactically 0 or 1 once
 * the mark is set aside written as that 0 or 1, and reduced again.
 *
 * The mark keeps a tau value built from a constant typed with a read at
 * t-k or t+k from folding into 0 or 1, for a decision or a run that takes
 * a term as its specification (tau_ba::written_relative). The solver
 * tests its values for 0 and 1 by their form, once the reduction has
 * decided them: an empty meet such as C & C' of
 * C = {G o1[t-1]:sbf = 1}:tau was a nonzero value to it, so that it built
 * C for a value asked to be below C, and a value of 0 for one asked to be
 * nonzero. Every other value keeps its mark.
 *
 * A tau value that is an expression keeps its term through the reduction,
 * also when it is empty, and holds every operand it was computed from. It
 * is replaced by its shorter form (base_ba_dispatcher::computed_value): 0
 * when it is, for the same reason, and otherwise the expression with fewer
 * literals, as the values of a system are computed from each other and
 * would grow with every step.
 *
 * @param computed False for a value written in the system that a variable
 * takes as it is (solved_value), which is not replaced.
 * @endinternal
 */
template <NodeType node>
result<tref> solver_reduce(tref t, bool computed = true) {
	result<tref> r;
	TAU_TRY(tref reduced, bf_reduce_canonical<node>()(t));
	if constexpr (!pack_has_tau_ba_v<node>) return r.with_value(reduced);
	else {
		using tau = tree<node>;
		if (!reduced) return r.with_value(reduced);
		subtree_map<node, tref> folded;
		for (tref b : tau::get(reduced).select_top(
			is_child<node, tau::ba_constant>))
		{
			if (!tau::get(b).is(tau::bf)) continue;
			const auto& leaf = tau::get(b)[0];
			const size_t type = leaf.get_ba_type();
			const auto constant = leaf.get_ba_constant();
			auto shorter = computed ? node::ba::computed_value(constant)
				: std::nullopt;
			auto value = node::ba::marked_syntactic_value(
				shorter ? *shorter : constant);
			if (value) folded.emplace(b,
				*value ? tau::_1(type) : tau::_0(type));
			else if (shorter) folded.emplace(b, tau::get(tau::bf,
				tau::get_ba_constant(*shorter, type)));
		}
		if (folded.empty()) return r.with_value(reduced);
		TAU_TRY(tref refolded, bf_reduce_canonical<node>()(
			rewriter::replace<node>(reduced, folded)));
		return r.with_value(refolded);
	}
}

// defined below, with the minterms it was written for
template <NodeType node>
result<bool> minterm_is_zero(const tree<node>& product);

/**
 * @internal
 * @brief Whether the reduced term @p t is 0. A term with a variable is 0 when
 * it was reduced to 0, and so is a constant of every algebra that has one form
 * for each value. A constant of type tau is the set of programs of a
 * specification, and whether there is one is decided, not seen in the form:
 * `{i1[0]:bv[1] = 1}:tau` is 0, since no program sets its input. Read off the
 * form, `x | {i1[0]:bv[1] = 1}:tau = 0` had no solution, and an inequality
 * that a value of x had made ground was taken to hold.
 * @return The report of the decision when it fails; never a guess.
 * @endinternal
 */
template <NodeType node>
result<bool> reduced_is_zero(tref t) {
	using tau = tree<node>;
	result<bool> r;
	const auto& term = tau::get(t);
	if (term.equals_0()) return r.with_value(true);
	if (term.equals_1() || !is_spec_type<node>(find_ba_type<node>(t))
		|| term.find_top(is_child<node, tau::variable>))
			return r.with_value(false);
	return minterm_is_zero<node>(term);
}

/**
 * @internal
 * @brief The value @p t reduced (solver_reduce) for a variable to take. A
 * constant of the system alone is taken as written: a stream that copies a
 * tau value holds that value, also one that is 0 or 1 by a law of Boolean
 * algebras or by a decision.
 * @endinternal
 */
template <NodeType node>
result<tref> solved_value(tref t) {
	const auto& v = tree<node>::get(t);
	return solver_reduce<node>(t, !(v.is(tree<node>::bf)
		&& v.child_is(tree<node>::ba_constant)));
}

/**
 * @brief Recursive worker solving one equality f = 0 by successive
 * variable elimination (TABA Theorem 3.1, quoted in the body).
 * find_solution(eq), find_maximal_solution and find_minimal_solution
 * seed @p substitution and call it; lgrs and solve_minterm_system reach
 * it through find_solution(eq).
 *
 * Each level picks the first variable x of f, forms g = f[x:=1] and
 * h = f[x:=0], and recurses on g & h = 0; while unwinding, x is assigned
 * h(Z) (g'(Z) in maximum mode) evaluated under the deeper assignments,
 * so on success @p substitution maps every variable of f to a constant.
 *
 * @param substitution In-out. Callers pre-seed a default value for every
 * variable (1 for maximum, 0 for minimum); entries are overwritten in
 * place and the map is also returned.
 * @param mode maximum assigns g'(Z) per variable, any other mode h(Z).
 * @return nullopt when @p eq has no bf_eq child, when the variable-free
 * residual g & h is non-zero (the equality is unsatisfiable), or when f
 * itself has no variables (callers handle constant equalities upfront);
 * the report of a failed `bf_reduce_canonical` otherwise.
 */
template <NodeType node>
result<std::optional<solution<node>>> find_solution(equality eq,
	solution<node>& substitution, solver_mode mode)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<std::optional<solution<node>>> r;
	// We would use the algorithm subyaccent to the following theorem (of Taba Book):
	//
	// Theorem 3.1. For f (x,X) = xg (X) + x′h (X), let Z be a zero of
	// g (Z) h (Z) (which is guaranteed to exist by Boole’s consistency condition).
	// Then both f (h (Z) ,Z) = 0 and f (g′ (Z) ,Z) = 0.
	// find a variable, say x, in the equality
	LOG_TRACE << "find_solution/eq: " << LOG_FM(eq);
	auto has_no_var = [](tref f) {
		return !tau::get(f).find_top(is_child<node, tau::variable>);
	};

	if (!(tt(eq) | tau::bf_eq).has_value()) {
		LOG_DEBUG << "Not an equation f = 0, no solution: " << LOG_FM(eq);
		return r.with_value(std::nullopt);
	}

	tref f = tt(eq) | tau::bf_eq | tau::bf | tt::ref;

	// FIXME convert vars to a set
	if (trefs vars = tau::get(f)
		.select_top(is_child<node, tau::variable>); vars.size())
	{
		// compute g(X) and h(X) from the equality by substituting x with 0 and 1
		// with x <- h(Z)
		tref g = rewriter::replace<node>(f, vars[0], tau::_1(find_ba_type<node>(vars[0])));
		tref h = rewriter::replace<node>(f, vars[0], tau::_0(find_ba_type<node>(vars[0])));
		TAU_TRY(tref gh, solver_reduce<node>(
			(tau::get(g) & tau::get(h)).get()));
		LOG_DEBUG << "Eliminating " << LOG_FM(vars[0])
			<< " (Theorem 3.1): g = " << LOG_FM(g) << ", h = "
			<< LOG_FM(h) << ", residual g & h = " << LOG_FM(gh);

		if (has_no_var(gh)) {
			TAU_TRY(bool consistent, reduced_is_zero<node>(gh));
			if (!consistent) {
				LOG_DEBUG << "Variable-free residual g & h is not 0, "
					<< "the equation is unsat: " << LOG_FM(gh);
				return r.with_value(std::nullopt);
			}
			else {
				TAU_TRY(substitution[vars[0]],
					solved_value<node>(mode
						== solver_mode::maximum
					? rewriter::replace<node>(
						(~tau::get(g)).get(),
								substitution)
					: rewriter::replace<node>(h,
								substitution)));
				LOG_DEBUG << "Residual g & h = 0, last variable "
					<< LOG_FM(vars[0]) << " assigned: "
					<< LOG_FM(substitution.at(vars[0]));
				LOG_TRACE << "find_solution/substitution: "
					<< LOG_VAL(substitution);
				return r.with_value(substitution);
			}
		}
		TAU_TRY(auto restricted, find_solution<node>(
			build_bf_eq_0<node>(gh), substitution, mode));
		if (restricted) {
			//solution.insert(restricted.value().begin(), restricted.value().end());
			TAU_TRY(substitution[vars[0]],
				solved_value<node>(
				mode == solver_mode::maximum
					? rewriter::replace<node>(
						(~tau::get(g)).get(),
							restricted.value())
					: rewriter::replace<node>(h,
							restricted.value())));
			LOG_DEBUG << "Back-substituted " << LOG_FM(vars[0])
				<< " := " << LOG_FM(substitution.at(vars[0]));
			LOG_TRACE << "find_solution/substitution: "
				<< LOG_VAL(substitution);
			return r.with_value(substitution);
		}
	}

	LOG_DEBUG << "No solution of " << LOG_FM(f);
	return r.with_value(std::nullopt);
}

/**
 * @brief Top-level variables of an equation, in traversal order;
 * duplicates are not removed.
 */
template <NodeType node>
trefs get_variables(equality eq) {
	using tau = tree<node>;
	return tau::get(eq).select_top(is_child<node, tau::variable>);
}

/**
 * @brief Variables of a whole system: those of the equality (if any)
 * followed by those of each inequality; duplicates are not removed.
 */
template <NodeType node>
trefs get_variables(const equation_system<node>& system) {
	trefs vars;
	if (system.first.has_value()) {
		trefs vs = get_variables<node>(system.first.value());
		vars.insert(vars.end(), vs.begin(), vs.end());
	}
	for (inequality t : system.second) {
		trefs vs = get_variables<node>(t);
		vars.insert(vars.end(), vs.begin(), vs.end());
	}
	return vars;
}

// Whether the variable-free equation or inequality eq holds: it is not
// automatically satisfied, so it is reduced and rejected on F (e.g. {c} = 0).
// Reducing leaves a comparison whose sides are constants already as it is,
// so it is rebuilt with the hooks on, which decide it. The report of a failed
// reduction is the error.
template <NodeType node>
result<bool> var_free_holds(tref eq) {
	using tau = tree<node>;
	result<bool> r;
	TAU_TRY(tref v, solver_reduce<node>(eq));
	if (const auto& w = tau::get(v); w.is(tau::wff)
		&& (w.child_is(tau::bf_eq) || w.child_is(tau::bf_neq)))
	{
		use_hooks_guard<node> hooks_on(true);
		const auto& c = w[0];
		v = w.child_is(tau::bf_eq)
			? tau::build_bf_eq(c.first(), c.second())
			: tau::build_bf_neq(c.first(), c.second());
	}
	// A comparison of a tau constant that does not fold to T or F is
	// undecided, and so is the solution: either the constant's emptiness
	// is a condition on an uninterpreted constant that cannot be given
	// (the tau leaf stays), or rebuilding it put that condition in its
	// place (no tau leaf left, an atom over the constant instead). Taking
	// it as holding accepted `A = 0` and `A != 0` together.
	if (tau::get(v).equals_T()) return r.with_value(true);
	if (tau::get(v).equals_F()) return r.with_value(false);
	auto reads_tau_or_constant = [](tref t) {
		return tau::get(t).find_top([](tref n) {
			const auto& x = tau::get(n);
			return (x.is_ba_constant()
					&& is_spec_type<node>(x.get_ba_type()))
				|| is_uconst<node>(n); }) != nullptr;
	};
	if (reads_tau_or_constant(eq) || reads_tau_or_constant(v))
		return r.with_error(code::unsupported_operation,
			"a comparison of a tau constant is undecided",
			{{label::value, tau::get(v).to_str()}});
	// A comparison over free captures that stays holds when some value of
	// the captures makes it true: they are no variables of the answer, and
	// a solution may give them any value. Whether one does is the
	// satisfiability of the comparison with the captures read as
	// variables; left undecided, as a comparison that reads a named point
	// may be, it is undecided. Any other comparison that stays is between
	// constants the hooks did not decide, and taking it as holding
	// accepted a candidate nothing checked: it is undecided, and so is the
	// solution.
	if (tau::get(v).find_top(is<node, tau::capture>))
		return is_non_temp_nso_satisfiable<node>(v);
	return r.with_error(code::solver_error,
		"a comparison of constants stayed undecided",
		{{label::value, truncate_for_message(tau::get(v).to_str())}});
}

/**
 * @brief Extreme solution of the system's equality part: seeds every
 * variable of the system with 1 (maximum mode) or 0 (minimum mode) and
 * runs find_solution in that mode.
 *
 * Inequalities only contribute variables to the seed here; whether the
 * result satisfies them is checked by check_extreme_solution.
 * @return Empty solution for a variable-free system, the seed when there
 * is no equality, nullopt when the equality is unsatisfiable.
 */
template <NodeType node>
result<std::optional<solution<node>>> find_extreme_solution(
	const equation_system<node>& system, solver_mode mode)
{
	using tau = tree<node>;
	DBG(assert(mode == solver_mode::maximum
		|| mode == solver_mode::minimum);)
	result<std::optional<solution<node>>> r;
	trefs vars = get_variables<node>(system);
	if (vars.empty()) {
		if (system.first) {
			TAU_TRY(bool holds, var_free_holds<node>(system.first.value()));
			if (!holds) return r.with_value(std::nullopt);
		}
		for (tref neq : system.second) {
			TAU_TRY(bool holds, var_free_holds<node>(neq));
			if (!holds) return r.with_value(std::nullopt);
		}
		return r.with_value(solution<node>());
	}
	auto substitution = solution<node>();
	for (tref var : vars) {
		const size_t type = find_ba_type<node>(var);
		substitution[var] = mode == solver_mode::maximum
			? tau::_1(type) : tau::_0(type);
	}
	if (!system.first) return r.with_value(std::move(substitution));
	return find_solution<node>(system.first.value(), substitution, mode);
}

/// @brief find_extreme_solution in maximum mode: the all-1 seed.
template <NodeType node>
result<std::optional<solution<node>>> find_maximal_solution(
	const equation_system<node>& system)
{
	return find_extreme_solution<node>(system, solver_mode::maximum);
}

/// @brief find_extreme_solution in minimum mode: the all-0 seed.
template <NodeType node>
result<std::optional<solution<node>>> find_minimal_solution(
	const equation_system<node>& system)
{
	return find_extreme_solution<node>(system, solver_mode::minimum);
}

/** @internal @copydoc find_solution(equality) @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> find_solution(equality eq) {
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	trefs vars = get_variables<node>(eq);
	if (vars.empty()) {
		TAU_TRY(bool holds, var_free_holds<node>(eq));
		return r.with_value(holds
			? std::optional<solution<node>>{ solution<node>() }
			: std::nullopt);
	}
	auto substitution = solution<node>();
	for (tref var : vars) substitution[var] = tau::_1(find_ba_type<node>(var));
	return find_solution<node>(eq, substitution, solver_mode::maximum);
}

/** @internal @copydoc lgrs @endinternal */
template <NodeType node>
result<solution<node>> lgrs(equality eq) {
	// We would use Lowenheim’s General Reproductive Solution (LGRS) as given
	// in the following theorem (of Taba Book):
	//
	// Theorem 1.8. Let f : Bn → B be a BF, and assume f (Z) = 0
	// for some Z ∈ Bn. Then the set {X ∈ Bn| f(X) = 0} equals precisely
	// the image of ϕ : Bn → Bn defined by ϕ (X) = Zf (X) + Xf′ (X). Decyphering
	// the abuse of notation, this reads ϕ_i (X) = z_i f (X)+x_i f′ (X).

	result<solution<node>> r;
	using tau = tree<node>;
	using tt = tau::traverser;
	if (!eq) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	if (tau::get(eq).equals_T()) {
		LOG_DEBUG << "Equation is T, LGRS is the identity";
		return r.with_assert_check_value(solution<node>());
	}

	LOG_TRACE << "lgrs/eq: " << LOG_FM(eq);

	TAU_TRY(auto s, find_solution<node>(eq));
	if (!s.has_value()) {
		LOG_DEBUG << "No particular solution Z, no LGRS";
		return r.with_assert_check_error(code::unsat, messages::no_solution_found);
	}
	LOG_DEBUG << "Particular solution Z for LGRS (Theorem 1.8): "
		<< LOG_VAL(s.value());
	tref f = tt(eq) | tau::bf_eq | tau::bf | tt::ref;
	solution<node> phi;
	for (auto [x_i, z_i] : s.value()) {
		TAU_TRY(phi[x_i], solver_reduce<node>(
			((tau::get(z_i) & tau::get(f))
				+ (tau::get(x_i) & ~tau::get(f))).get()));
	}

	LOG_TRACE << "lgrs/phi: " << LOG_VAL(phi);

	return r.with_assert_check_value(std::move(phi));
}

// Input iterator enumerating the non-zero minterms of a BF f: every
// polarity assignment H over f's variables yields the candidate minterm
// x^H & f(H) (literal product times coefficient), and assignments whose
// coefficient reduces to 0 are skipped. Dereferencing yields the current
// minterm as a BF.
//
// Worst case enumerates all 2^vars polarity combinations with no cutoff.
// Do not cap it: callers treat the enumeration as exhaustive, so a cap
// would turn a hang into a wrong (incomplete) solve result until the
// solver pipeline can report an unknown answer.
template <NodeType node>
struct minterm_iterator {
	// iterator traits
	using difference_type = size_t;
	using value_type = minterm;
	using pointer = const minterm*;
	using reference = const minterm&;
	using iterator_category = std::input_iterator_tag;

	using tau = tree<node>;
	using tt = tau::traverser;

	// sentinel class
	class sentinel {};
	static constexpr sentinel end{};

	// Builds one choice per variable of f, each caching partial_bf (f
	// with the preceding variables already substituted per their
	// polarity) and partial_minterm (the product of the literals up to
	// and including this one), then positions on the first non-zero
	// minterm starting from the all-negative polarity vector. A
	// variable-free f gives an immediately exhausted iterator.
	minterm_iterator(tref f) {
		// FIXME convert vars to a set
		if (trefs vars = tau::get(f)
				.select_top(is_child<node, tau::variable>);
			vars.size())
		{
			// we start with the full bf...
			tref partial_bf = f;
			// ... and the first variable (for computing the first partial minterm)
			tref partial_minterm = tau::_1(find_ba_type<node>(f));
			for (tref v : vars) {
				// we add the current choice to the list of choices...
				partial_minterm = (tau::get(partial_minterm)
					& ~tau::get(v)).get();
				choices.emplace_back(v, false, partial_bf,
							partial_minterm);
				partial_bf = rewriter::replace<node>(partial_bf,
					v, tau::_0(find_ba_type<node>(v)));
				// ... and compute new values for the next one
			}
			// if the current choices correspond to a proper minterm, we update the current
			// minterm, otherwise we compute the next valid choice
			if (tref minterm = make_current_minterm();
				!tau::get(minterm).equals_0())
			{
				current = minterm;
			}
			else make_next_choice();
		// otherwise, i.e. no vars, we return an empty iterator as we have no vars.
		} else exhausted = true;
	}

	/// Advances to the next non-zero minterm; no-op once exhausted.
	minterm_iterator<node>& operator++() {
		if (exhausted) return *this;
		make_next_choice();
		return *this;
	}

	minterm_iterator<node> operator++(int) {
		minterm_iterator tmp = *this;
		++*this;
		return tmp;
	}

	bool operator==(const minterm_iterator<node>& that) const = default;
	bool operator!=(const minterm_iterator<node>& that) const = default;

	bool operator==(const sentinel&) const {
		return exhausted;
	}

	bool operator!=(const sentinel&) const {
		return !exhausted;
	}

	/// The current minterm, nullptr once exhausted.
	minterm operator*() const {
		return exhausted ? nullptr : current;
	}

private:
	struct choice {
		tref var;
		bool value;
		tref partial_bf;
		tref partial_minterm;

		bool operator==(const choice&) const = default;
		bool operator!=(const choice&) const = default;
	};

	std::vector<choice> choices;
	tref current = nullptr;
	bool exhausted = false;

	// Minterm selected by the current polarity vector: the last choice's
	// partial_bf with its variable substituted per its polarity (the
	// coefficient f(H)) conjoined with the full literal product; 0 means
	// the coefficient vanishes and no minterm exists for this vector.
	tref make_current_minterm() {
		tref cte = choices.back().value
			? rewriter::replace<node>(choices.back().partial_bf,
				choices.back().var, tau::_1(
					find_ba_type<node>(choices.back().var)))
			: rewriter::replace<node>(choices.back().partial_bf,
				choices.back().var, tau::_0(
					find_ba_type<node>(choices.back().var)));
		tref current = (tau::get(cte) & tau::get(choices.back()
						.partial_minterm)).get();

		return current;
	}

	// Advances the polarity vector like a binary counter (rightmost bit
	// flips first), refreshes the partials the flip invalidated, and
	// skips vectors whose minterm is 0; sets exhausted once the counter
	// wraps around.
	// Iterative on purpose: one recursion frame per skipped zero minterm
	// overflows the stack for formulas with many variables.
	void make_next_choice() {
		while (!exhausted) {
			// update the choices from right to left
			size_t last_changed_value = choices.size();
			while (last_changed_value > 0) {
				bool& value = choices[--last_changed_value].value;
				value = !value;
				if (value) break;
			}
			// if all choices are exhausted, we are done
			if (last_changed_value == 0
				&& choices[0].value == false) {
				exhausted = true; return;
			}
			// update the choices from the last changed one on
			update_choices_from(last_changed_value);
			// a valid (nonzero) minterm updates current; a zero
			// one loops to try the next choice
			if (tref mt = make_current_minterm();
				!tau::get(mt).equals_0()) {
				current = mt; return;
			}
		}
	}

	// Recomputes partial_minterm and partial_bf from index start on,
	// after a polarity flip. When a partial_bf reduces to 0 every
	// minterm sharing that prefix is 0 as well, so the tail is forced
	// to all-true and the next increment carries straight past it.
	void update_choices_from(size_t start) {
		if (start == 0) {
			choices[0].partial_minterm = choices[0].value
					? choices[0].var
					: (~tau::get(choices[0].var)).get();
			++start;
		}
		for (size_t i = start; i < choices.size(); ++i) {
			choices[i].partial_minterm = ((choices[i].value
					? tau::get(choices[i].var)
					: ~tau::get(choices[i].var))
				& tau::get(choices[i - 1].partial_minterm)).get();
			choices[i].partial_bf = choices[i - 1].value
				? rewriter::replace<node>(choices[i - 1].partial_bf,
					choices[i - 1].var, tau::_1(
						find_ba_type<node>(choices[i - 1].var)))
				: rewriter::replace<node>(choices[i - 1].partial_bf,
					choices[i - 1].var, tau::_0(
						find_ba_type<node>(choices[i - 1].var)));
			// if current partial bf is 0, we can skip the rest of the choices
			// as the corresponding minterms will be 0.
			if (tau::get(choices[i].partial_bf).equals_0()) {
				for (size_t j = i + 1; j < choices.size(); ++j) {
					choices[j].partial_bf = tau::_0(find_ba_type<node>(choices[j].partial_bf));
					choices[j].value = true;
				}
				return;
			}
		}
	}
};

// Range adaptor over minterm_iterator: the non-zero minterms of a BF.
template <NodeType node>
struct minterm_range {
	explicit minterm_range(tref f): f (f) {}

	/// True when f has no non-zero minterm (or no variable).
	bool empty() { return begin() == end(); }

	minterm_iterator<node> begin() {
		minterm_iterator<node> begin(f);
		return begin;
	}

	minterm_iterator<node>::sentinel end() const {
		return minterm_iterator<node>::end;
	}

	bool operator==(const minterm_range<node>&) const = default;
	bool operator!=(const minterm_range<node>&) const = default;

private:
	const tref f;
};

// Input iterator over the candidate minterm systems of an inequality
// system {g_i != 0}: the Cartesian product of the g_i's non-zero
// minterms, one per inequality. Each dereference yields the set
// {m_i != 0}, one candidate for solve_minterm_system; a solution of any
// candidate solves the original system (cf. solve_inequality_system).
template <NodeType node>
struct minterm_inequality_system_iterator {

	using tau = tree<node>;
	using tt = tau::traverser;

	// iterator traits
	using difference_type = size_t;
	using value_type = minterm_system<node>;
	using pointer = const minterm_system<node>*;
	using reference = const minterm_system<node>&;
	using iterator_category = std::input_iterator_tag;

	// sentinel class
	struct sentinel {};
	static constexpr sentinel end{};

	// Builds one minterm range per row g != 0 (over g, so a row must have
	// 0 on its right: solve_inequality_system brings it there) and one
	// iterator per range; exhausted from the start when the system is
	// empty or some row has no non-zero minterm.
	minterm_inequality_system_iterator(const inequality_system<node>& sys) {
		if (sys.empty()) { exhausted = true; return; }
		// for each inequality in the system, we create a minterm range
		for (tref neq : sys) {
			tref f = tt(neq) | tau::bf_neq | tau::bf | tt::ref;
			ranges.push_back(minterm_range<node>(f));
		}
		// we initialize the minterm iterators
		for (auto& range : ranges) {
			minterm_iterators.push_back(range.begin());
			if (minterm_iterators.back() == range.end()) {
				exhausted = true;
				return;
			}
		}
		current = make_current_minterm_system();
	}

	/// Advances to the next candidate system; no-op once exhausted.
	minterm_inequality_system_iterator<node> &operator++() {
		if (exhausted) return *this;
		make_next_choice();
		return *this;
	}

	minterm_inequality_system_iterator<node> operator++(int) {
		minterm_inequality_system_iterator tmp = *this;
		++*this;
		return tmp;
	}

	bool operator==(const minterm_inequality_system_iterator<node>& that) const = default;
	bool operator!=(const minterm_inequality_system_iterator<node>& that) const = default;

	bool operator==(const sentinel&) const {
		return exhausted;
	}

	bool operator!=(const sentinel&) const {
		return !exhausted;
	}

	const minterm_system<node>& operator*() const {
		return current;
	}

private:
	std::vector<minterm_range<node>> ranges;
	std::vector<minterm_iterator<node>> minterm_iterators;
	minterm_system<node> current;
	bool exhausted = false;

	// Current candidate: each per-inequality iterator's minterm m,
	// collected as an m != 0 atom.
	minterm_system<node> make_current_minterm_system() {
		minterm_system<node> minterms;
		for (auto& it : minterm_iterators)
			minterms.insert(build_bf_neq_0<node>(*it));

		return minterms;
	}

	// Odometer step over the per-inequality iterators: the rightmost
	// advances, wrapping back to begin() and carrying leftwards;
	// exhausted once every position has wrapped.
	void make_next_choice() {
		if (exhausted) return;
		size_t last_changed_value = minterm_iterators.size();
		while (last_changed_value > 0) {
			--last_changed_value;
			if (++minterm_iterators[last_changed_value]
				== ranges[last_changed_value].end())
					minterm_iterators[last_changed_value]
					   = ranges[last_changed_value].begin();
			else break;
		}
		if (last_changed_value == 0
			&& minterm_iterators[0] == ranges[0].begin())
		{
			exhausted = true; return;
		}
		current = make_current_minterm_system();
	}
};

// Range adaptor over minterm_inequality_system_iterator for one
// inequality system.
template <NodeType node>
class minterm_inequality_system_range {
public:

	explicit minterm_inequality_system_range(
		const inequality_system<node>& sys): sys(sys) {};

	/// True when the system has no inequality; a non-empty system may
	/// still yield no candidate.
	bool empty() { return sys.empty(); }

	minterm_inequality_system_iterator<node> begin() {
		minterm_inequality_system_iterator<node> begin(sys);
		return begin;
	}

	minterm_inequality_system_iterator<node>::sentinel end() {
		return minterm_inequality_system_iterator<node>::end;
	}

private:
	inequality_system<node> sys;
};

// A factor of the exponent, as opposed to a ground factor.
template <NodeType node>
bool is_minterm_literal(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	return (tt(n) | tau::variable).has_value()
		|| (tt(n) | tau::bf_neg | tau::bf | tau::variable).has_value();
}

/**
 * @brief Coefficient of a minterm m, given as a term or as m != 0, typed
 * @p type_id: the product without its variable literals, its constants
 * merged into one (fuse_constants). A ground factor can retain its
 * operations, in particular a complement of a Tau constant. Taking the
 * constant leaves of that factor would lose the complement.
 */
template <NodeType node>
tref get_constant(minterm m, size_t type_id) {
	using tau = tree<node>;
	using tt = tau::traverser;
	if (tref term = tt(m) | tau::bf_neq | tau::bf | tt::ref) m = term;
	trefs factors = get_cnf_bf_clauses<node>(m);
	std::erase_if(factors, is_minterm_literal<node>);
	return fuse_constants<node>(build_bf_and<node>(factors, type_id));
}

/**
 * @brief Exponent of a minterm (TABA notation X^H): the set of its
 * top-level literals, i.e. plain and negated variables.
 */
template <NodeType node>
subtree_set<node> get_exponent(tref n) {
	using tau = tree<node>;
	trefs all_vs = tau::get(n).select_top(is_minterm_literal<node>);
	return subtree_set<node>(all_vs.begin(), all_vs.end());
}

/**
 * @brief Constant-free part of a minterm: the conjunction, typed
 * @p type_id, of its exponent's literals (see get_exponent).
 */
template <NodeType node>
tref get_minterm(minterm m, size_t type_id) {
	return build_bf_and<node>(get_exponent<node>(m), type_id);
}

/**
 * @brief `true` when the exponents @p a and @p b (sets of literals, see
 * get_exponent) contradict each other in no variable: none is plain in one
 * and negated in the other, so the two minterms hold at one point together.
 */
template <NodeType node>
bool exponents_agree(const subtree_set<node>& a, const subtree_set<node>& b) {
	using tau = tree<node>;
	using tt = tau::traverser;
	// the variable of a literal, as a bf, and whether it is negated
	auto literal = [](tref lit) -> std::pair<tref, bool> {
		if (tref v = tt(lit) | tau::bf_neg | tau::bf | tt::ref)
			return { v, true };
		return { lit, false };
	};
	for (tref la : a) {
		auto [va, na] = literal(la);
		for (tref lb : b) {
			auto [vb, nb] = literal(lb);
			if (na != nb && tau::subtree_equals(va, vb)) return false;
		}
	}
	return true;
}

// A ground product may retain a complement or another operation. In
// that case decide_zero's syntactic fallback cannot tell whether the
// product vanishes. Require a value before comparing or splitting it.
template <NodeType node>
result<tref> minterm_coefficient_value(tref cte) {
	using tau = tree<node>;
	result<tref> r;
	auto is_value = [](tref n) {
		const auto& t = tau::get(n);
		return t.equals_0() || t.equals_1() || t.child_is(tau::ba_constant);
	};
	if (!is_value(cte)) {
		use_hooks_guard<node> hooks_on(true);
		cte = tau::reget(cte);
		if (!is_value(cte)) {
			TAU_TRY(cte, solver_reduce<node>(cte));
			if (!is_value(cte))
				return r.with_error(code::unsupported_operation,
					"the minterm coefficient did not reduce to a constant");
		}
	}
	// The tree operators on two BA constants can wrap a closed expression
	// directly, bypassing the constant-folding hook. An algebra whose zero
	// test reads a literal needs that expression evaluated first.
	if (tau::get(cte).child_is(tau::ba_constant)) {
		TAU_TRY(cte, normalize_ba<node>(cte));
	}
	return r.with_value(cte);
}

template <NodeType node>
result<bool> minterm_is_zero(const tree<node>& product) {
	result<bool> r;
	TAU_TRY(tref value, minterm_coefficient_value<node>(product.get()));
	TAU_TRY(bool zero, decide_zero(tree<node>::get(value)));
	return r.with_value(zero);
}

/**
 * @brief One step of minterm-system disjointing: rewrites @p m and the
 * members of @p disjoint so that any two minterms whose exponents
 * contradict each other end up with disjoint, still non-zero coefficients
 * (the five cases in the body; case 4, equal coefficients, needs a
 * splitter). Minterms whose exponents agree (exponents_agree) are left as
 * they are: they hold at one point together, so the equation
 * solve_minterm_system squeezes them into has a zero however their
 * coefficients overlap.
 *
 * Precondition: @p disjoint is already pairwise disjoint in this sense.
 * @param options type_id selects the algebra of the coefficients;
 * splitter_one must be set for splitting a coefficient equal to 1.
 * @return The enlarged system, or nullopt when the coefficient of @p m is
 * zero once its constants are merged, or when a required splitter is
 * missing or degenerates to 0: solve_minterm_system then decides by
 * solve_minterms_on_parts, so nullopt here is no answer of its own.
 */
template <NodeType node>
result<std::optional<minterm_system<node>>> add_minterm_to_disjoint(
	const minterm_system<node>& disjoint, minterm m,
	const solver_options& options)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<std::optional<minterm_system<node>>> r;

	LOG_TRACE << "add_minterm_to_disjoint/disjoint: " << LOG_VAL(disjoint);
	LOG_TRACE << "add_minterm_to_disjoint/m: " << LOG_FM(m);
	tref new_m = fuse_constants<node>(m);
	if (tau::get(new_m).equals_F()) {
		LOG_DEBUG << "Coefficient is zero once merged, no solution: "
			<< LOG_FM(m);
		return r.with_value(std::nullopt);
	}
	minterm_system<node> new_disjoint;

	for (tref d : disjoint) {
		auto new_m_exp = get_exponent<node>(new_m);

		// case 1: exponents that contradict each other in no variable
		// (the same exponent, or xy' and y'z) need no disjoint
		// coefficients. A split here would ask a two-element algebra,
		// which has none, for a split it cannot make, and lose the
		// solution that sets every variable the way both exponents say.
		if (exponents_agree<node>(get_exponent<node>(d), new_m_exp)) {
			LOG_DEBUG << "Case 1, exponent agreeing with that of "
				<< LOG_FM(new_m) << ", kept: " << LOG_FM(d);
			new_disjoint.insert(d);
			continue;
		}
		TAU_TRY(tref a, minterm_coefficient_value<node>(
			get_constant<node>(d, options.type_id)));
		TAU_TRY(tref b, minterm_coefficient_value<node>(
			get_constant<node>(new_m, options.type_id)));
		const auto& d_cte = tau::get(a);
		const auto& new_m_cte = tau::get(b);
		// Each comparison is decided only where the cases below read it.
		TAU_TRY(bool disjoint_ctes, minterm_is_zero<node>(d_cte & new_m_cte));
		bool d_within_m = false, m_within_d = false;
		if (!disjoint_ctes) {
			TAU_TRY(bool within, minterm_is_zero<node>(d_cte & ~new_m_cte));
			d_within_m = within;
		}
		if (d_within_m) {
			TAU_TRY(bool within, minterm_is_zero<node>(~d_cte & new_m_cte));
			m_within_d = within;
		}
		if (!disjoint_ctes) {
			// case 2
			if (!d_within_m) {
				const auto& x = ~new_m_cte & tau::get(d);
				new_disjoint.insert(x.get());
				LOG_DEBUG << "Case 2, coefficients overlap and "
					<< LOG_FM(d) << " is not within the coefficient of "
					<< LOG_FM(new_m) << ", restricted to: "
					<< LOG_FM(x.get());

			// case 3
			} else if (!m_within_d) {
				new_disjoint.insert(d);
				TAU_TRY(new_m, solver_reduce<node>(
					(~d_cte & tau::get(new_m)).get()));
				LOG_DEBUG << "Case 3, coefficient of " << LOG_FM(d)
					<< " is strictly within that of the new minterm, "
					<< "which is restricted to: " << LOG_FM(new_m);

			// case 4
			} else {
				tref s = options.splitter_one;
				if (!d_cte.equals_1()) {
					tref value = tt(d_cte) | tau::ba_constant | tt::ref;
					if (!value) return r.with_error(code::unsupported_operation,
						"the common coefficient has no value to split");
					TAU_TRY(s, tau_splitter(tau::get(value)));
				}

				// no splitter available (e.g. options.splitter_one
				// unset for a coefficient of one), or one that is not strictly
				// between 0 and the coefficient (an algebra that cannot
				// split an atom gives the coefficient back): leave the
				// system to the search over parts instead of dereferencing
				// a null tref or inserting a 0 minterm, which drops its
				// inequality.
				bool degenerate = !s || tau::get(s).equals_0();
				if (!degenerate) {
					TAU_TRY(bool covers, minterm_is_zero<node>(
						d_cte & ~tau::get(s)));
					TAU_TRY(bool misses, minterm_is_zero<node>(
						d_cte & tau::get(s)));
					degenerate = covers || misses;
				}
				if (degenerate) {
					LOG_DEBUG << "Case 4, no usable splitter of the "
						<< "common coefficient, left to the search over "
						<< "parts: "
						<< LOG_FM(d_cte.get());
					return r.with_value(std::nullopt);
				}
				const auto& st = tau::get(s);
				new_disjoint.insert((st & tau::get(d)).get());
				TAU_TRY(new_m, solver_reduce<node>(
					(~st & tau::get(new_m)).get()));
				LOG_DEBUG << "Case 4, equal coefficients "
					<< LOG_FM(d_cte.get()) << " split by " << LOG_FM(s)
					<< ": " << LOG_FM((st & tau::get(d)).get())
					<< " and " << LOG_FM(new_m);
			}
		// case 5
		} else {
			new_disjoint.insert(d);
			LOG_DEBUG << "Case 5, coefficients already disjoint, kept: "
				<< LOG_FM(d);
		}
	}
	new_disjoint.insert(new_m);
	LOG_TRACE << "add_minterm_to_disjoint/new_disjoint: "
		<< LOG_VAL(new_disjoint);
	return r.with_value(std::move(new_disjoint));
}

/**
 * @brief Rewrites @p sys so that minterms whose exponents contradict each
 * other have pairwise disjoint coefficients, by folding add_minterm_to_disjoint
 * over its elements (preparing Corollary 3.2's construction in
 * solve_minterm_system).
 * @return nullopt when a coefficient is zero once merged or a required
 * splitter is missing or degenerate (propagated from
 * add_minterm_to_disjoint), which asks solve_minterm_system for the search
 * over parts.
 */
template <NodeType node>
result<std::optional<minterm_system<node>>> make_minterm_system_disjoint(
	const minterm_system<node>& sys, const solver_options& options)
{
	result<std::optional<minterm_system<node>>> r;
	LOG_TRACE << "make_minterm_system_disjoint/sys: " << LOG_VAL(sys);

	minterm_system<node> disjoints;
	for (auto it = sys.begin(); it != sys.end(); ++it) {
		TAU_TRY(auto new_disjoints, add_minterm_to_disjoint<node>(disjoints, *it, options));
		if (new_disjoints) disjoints = std::move(new_disjoints).value();
		else {
			LOG_DEBUG << "Minterm system cannot be made disjoint: "
				<< LOG_VAL(sys);
			return r.with_value(std::nullopt);
		}
	}
	LOG_DEBUG << "Minterm system made disjoint: " << LOG_VAL(disjoints);
	LOG_TRACE << "make_minterm_system_disjoint/disjoints: "
		<< LOG_VAL(disjoints);

	return r.with_value(std::move(disjoints));
}

// An earlier split may have reserved for x' the very atom that a later
// row requires of x. Try the original rows on the two parts of one, with
// each variable constant on each part. This is complete for two atoms
// when the splitter separates them. In a larger algebra it only finds
// additional witnesses: failure here says nothing about finer splits.
//
// A row can use a part iff its coefficient meets that part. Two rows
// requiring opposite literals must use opposite parts. In each connected
// component the first row fixes all the others, so try both orientations.
template <NodeType node>
result<std::optional<solution<node>>> solve_minterms_on_two_parts(
	const minterm_system<node>& system, const solver_options& options)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<std::optional<solution<node>>> r;
	if (!options.splitter_one) return r.with_value(std::nullopt);
	const tref part[] = { options.splitter_one,
		(~tau::get(options.splitter_one)).get() };
	struct occurrences { std::vector<size_t> pos, neg; };
	subtree_map<node, occurrences> uses;
	std::vector<unsigned> allowed;
	for (tref row : system) {
		poll_limits();
		const size_t i = allowed.size();
		TAU_TRY(tref c, minterm_coefficient_value<node>(
			get_constant<node>(row, options.type_id)));
		unsigned mask = 0;
		for (unsigned j : { 0u, 1u }) {
			TAU_TRY(bool empty, minterm_is_zero<node>(
				tau::get(c) & tau::get(part[j])));
			if (!empty) mask |= 1u << j;
		}
		if (!mask) return r.with_value(std::nullopt);
		allowed.push_back(mask);
		for (tref lit : get_exponent<node>(row)) {
			poll_limits();
			if (tref v = tt(lit) | tau::bf_neg | tau::bf | tt::ref)
				uses[v].neg.push_back(i);
			else uses[lit].pos.push_back(i);
		}
	}

	// A variable occurring both ways forces all its positive rows onto
	// one side and all its negative rows onto the other. Two stars give
	// the same constraints as every positive-negative pair.
	std::vector<std::vector<size_t>> edges(system.size());
	auto opposite = [&](size_t i, size_t j) {
		poll_limits();
		edges[i].push_back(j);
		edges[j].push_back(i);
	};
	for (const auto& [v, rows] : uses) {
		if (rows.pos.empty() || rows.neg.empty()) continue;
		for (size_t i : rows.pos) opposite(i, rows.neg.front());
		for (size_t j : rows.neg)
			if (j != rows.neg.front()) opposite(rows.pos.front(), j);
	}
	std::vector<int> side(system.size(), -1);
	for (size_t root = 0; root < side.size(); ++root) {
		if (side[root] != -1) continue;
		std::vector<size_t> component{ root };
		side[root] = 0;
		bool keep = true, flip = true;
		for (size_t k = 0; k < component.size(); ++k) {
			poll_limits();
			const size_t i = component[k];
			keep = keep && (allowed[i] & (1u << side[i]));
			flip = flip && (allowed[i] & (1u << (1 - side[i])));
			if (!keep && !flip) return r.with_value(std::nullopt);
			for (size_t j : edges[i]) {
				if (side[j] == side[i]) return r.with_value(std::nullopt);
				if (side[j] != -1) continue;
				side[j] = 1 - side[i];
				component.push_back(j);
			}
		}
		if (!keep) for (size_t i : component) side[i] = 1 - side[i];
	}

	// Include exactly the parts on which a positive row requires v.
	// Every negative occurrence therefore has v false on its chosen part.
	solution<node> answer;
	for (const auto& [v, rows] : uses) {
		unsigned mask = 0;
		for (size_t i : rows.pos) mask |= 1u << side[i];
		answer.emplace(v, !mask ? tau::_0(options.type_id)
			: mask == 3 ? tau::_1(options.type_id) : part[mask - 1]);
	}
	return r.with_value(std::move(answer));
}

// Each of n rows needs one piece meeting its coefficient. With n choices
// there is always a free piece, even if the other rows all need different
// pieces. A row with fewer choices must see every atom of its coefficient.
// This last guarantee requires a splitter that splits every non-atom.
// A piece a row needs split that no such splitter splits, and that is not
// known to be an atom, goes to @p unsplit (the first one): a search over
// these parts that fails then proves nothing.
template <NodeType node>
result<trefs> minterm_parts(const trefs& coefficients,
	const solver_options& options, tref* unsplit = nullptr)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<trefs> r;
	trefs parts{ tau::_1(options.type_id) };
	const size_t n = coefficients.size();
	// In a two-element algebra every piece is 1, the one atom. A splitter
	// the algebra declares gives back only an atom (ba_has_splitter); the
	// dispatcher's stand-in for a missing one gives back everything.
	const bool two_element = pack_type_is_two_element<node>(options.type_id);
	const bool declared = pack_type_has_splitter<node>(options.type_id);
	auto not_split = [&](tref p, bool proper_splitter) {
		if (!unsplit || *unsplit || two_element
			|| (proper_splitter && declared)) return;
		*unsplit = p;
	};

	// Use the cuts already named by the input, even without a splitter.
	// A later cut never reduces the number of pieces a coefficient meets.
	for (tref c : coefficients) {
		size_t hits = 0;
		const size_t end = parts.size();
		for (size_t j = 0; j < end && hits < n; ++j) {
			poll_limits();
			const auto& p = tau::get(parts[j]);
			const auto& inside = p & tau::get(c);
			TAU_TRY(bool empty, minterm_is_zero<node>(inside));
			if (empty) continue;
			++hits;
			const auto& outside = p & ~tau::get(c);
			TAU_TRY(bool contained, minterm_is_zero<node>(outside));
			if (contained) continue;
			TAU_TRY(parts[j], minterm_coefficient_value<node>(inside.get()));
			TAU_TRY(tref other, minterm_coefficient_value<node>(outside.get()));
			parts.push_back(other);
		}
	}

	// Each cut above costs one hit of c. Each extra split below adds one
	// hit. The final partition therefore has at most 1 + n*n pieces.
	for (tref c : coefficients) {
		std::vector<size_t> hits;
		for (size_t j = 0; j < parts.size() && hits.size() < n; ++j) {
			poll_limits();
			TAU_TRY(bool empty, minterm_is_zero<node>(
				tau::get(parts[j]) & tau::get(c)));
			if (!empty) hits.push_back(j);
		}
		// With fewer than n hits, all are contained in c. Revisit the
		// left child after a split and queue the right child.
		for (size_t k = 0; k < hits.size() && hits.size() < n;) {
			poll_limits();
			const size_t j = hits[k];
			const auto& p = tau::get(parts[j]);
			tref s = options.splitter_one;
			if (!p.equals_1()) {
				tref value = tt(p) | tau::ba_constant | tt::ref;
				if (!value) return r.with_error(code::unsupported_operation,
					"the minterm part has no value to split");
				TAU_TRY(s, tau_splitter(tau::get(value)));
			}
			if (!s) { not_split(parts[j], false); ++k; continue; }
			const auto& a = p & tau::get(s);
			const auto& b = p & ~tau::get(s);
			TAU_TRY(bool left_empty, minterm_is_zero<node>(a));
			TAU_TRY(bool right_empty, minterm_is_zero<node>(b));
			if (left_empty || right_empty) {
				not_split(parts[j], true);
				++k;
				continue;
			}
			TAU_TRY(parts[j], minterm_coefficient_value<node>(a.get()));
			TAU_TRY(tref other, minterm_coefficient_value<node>(b.get()));
			hits.push_back(parts.size());
			parts.push_back(other);
		}
	}
	return r.with_value(std::move(parts));
}

// The answer of a search over parts that found no solution: none, when
// every part a row needed split was split or is an atom; otherwise an
// error naming the part, since a finer split may still hold a solution.
template <NodeType node>
result<std::optional<solution<node>>> minterm_parts_exhausted(tref unsplit) {
	result<std::optional<solution<node>>> r;
	if (!unsplit) return r.with_value(std::nullopt);
	return r.with_error(code::unsupported_operation,
		"cannot decide the inequality system: its algebra, neither "
		"atomless nor two-element, gives no splitter for this element, "
		"which may not be an atom",
		{{label::value, truncate_for_message(TAU_TO_STR(unsplit))}});
}

// Rows may share a piece exactly when they agree on all common variables.
// Try the shortest lists first. A row with n choices always has a free
// piece, so limiting its list to n cannot exclude the last solution.
template <NodeType node>
result<std::optional<solution<node>>> solve_minterms_on_parts(
	const minterm_system<node>& system, const solver_options& options)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<std::optional<solution<node>>> r;
	trefs coefficients;
	for (tref m : system) {
		TAU_TRY(tref c, minterm_coefficient_value<node>(
			get_constant<node>(m, options.type_id)));
		coefficients.push_back(c);
	}
	tref unsplit = nullptr;
	TAU_TRY(auto parts, minterm_parts<node>(coefficients, options, &unsplit));
	if (parts.size() == 2) {
		auto two = options;
		two.splitter_one = parts.front();
		TAU_TRY(auto answer, solve_minterms_on_two_parts<node>(system, two));
		if (!answer) return minterm_parts_exhausted<node>(unsplit);
		return r.with_value(std::move(answer));
	}

	struct row {
		subtree_set<node> literals;
		std::vector<size_t> choices;
		size_t next = 0;
	};
	std::vector<row> rows;
	for (tref m : system) {
		const auto& c = tau::get(coefficients[rows.size()]);
		row entry{ get_exponent<node>(m), {} };
		for (size_t j = 0; j < parts.size() && entry.choices.size() < system.size(); ++j) {
			poll_limits();
			TAU_TRY(bool empty, minterm_is_zero<node>(c & tau::get(parts[j])));
			if (!empty) entry.choices.push_back(j);
		}
		if (entry.choices.empty()) return r.with_value(std::nullopt);
		rows.push_back(std::move(entry));
	}
	std::stable_sort(rows.begin(), rows.end(), [](const row& a, const row& b) {
		return a.choices.size() < b.choices.size();
	});
	std::vector<std::vector<size_t>> occupants(parts.size());
	std::vector<size_t> chosen(rows.size());
	for (size_t i = 0; i < rows.size();) {
		poll_limits();
		auto& current = rows[i];
		if (current.next == current.choices.size()) {
			if (!i) return minterm_parts_exhausted<node>(unsplit);
			current.next = 0;
			--i;
			occupants[chosen[i]].pop_back();
			continue;
		}
		const size_t j = current.choices[current.next++];
		if (std::ranges::any_of(occupants[j], [&](size_t prior) {
			return !exponents_agree<node>(current.literals, rows[prior].literals);
		})) continue;
		occupants[j].push_back(i);
		chosen[i++] = j;
	}

	solution<node> answer;
	for (size_t i = 0; i < rows.size(); ++i) {
		for (tref lit : rows[i].literals) {
			poll_limits();
			tref neg = tt(lit) | tau::bf_neg | tau::bf | tt::ref;
			auto& value = answer[neg ? neg : lit];
			if (!value) value = tau::_0(options.type_id);
			if (!neg) {
				TAU_TRY(value, minterm_coefficient_value<node>(
					(tau::get(value) | tau::get(parts[chosen[i]])).get()));
			}
		}
	}
	return r.with_value(std::move(answer));
}

/** @internal @copydoc solve_minterm_system @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_minterm_system(
	const minterm_system<node>& system, const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	// To solve the minterm system, we use the Corollary 3.2 (of Taba Book),
	// the splitters to compute proper c_i's, and finally, use find_solution
	// to compute one solution of the resulting system of equalities (squeezed).

	using tau = tree<node>;
	using tt = tau::traverser;

	LOG_TRACE << "solve_minterm_system/system: " << LOG_VAL(system);

	equality eq = tau::_0(options.type_id);
	TAU_TRY(auto disjoint_minterms, make_minterm_system_disjoint<node>(system, options));
	if (!disjoint_minterms) {
		TAU_TRY(auto answer, solve_minterms_on_parts<node>(system, options));
		return r.with_value(std::move(answer));
	}

	for (tref neq : disjoint_minterms.value()) {
		TAU_TRY(tref nf, solver_reduce<node>(
			tt(neq) | tau::bf_neq | tau::bf | tt::ref));
		if (tau::get(nf).equals_0()) continue;

		TAU_TRY(tref cte, minterm_coefficient_value<node>(
			get_constant<node>(nf, options.type_id)));
		minterm t = get_minterm<node>(nf, options.type_id);
		eq = (tau::get(eq) | (tau::get(cte) & ~tau::get(t))).get();
	}
	LOG_DEBUG << "Equation to solve (Corollary 3.2), the sum of c_i & ~X^H_i: "
		<< LOG_FM(eq) << " = 0";

	eq = build_bf_eq_0<node>(eq);
	return find_solution<node>(eq);
}

// Splitter for a ba_constant coefficient, matching add_minterm_to_disjoint's
// case-4 call: options.splitter_one for the top element, tau_splitter
// otherwise. Re-normalizes first since red_and's AND of two DNF operands
// isn't itself in DNF, which tau_splitter requires.
template <NodeType node>
result<tref> atomless_coefficient_splitter(tref cte, const solver_options& options) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<tref> r;
	TAU_TRY(cte, solver_reduce<node>(cte));
	if (tau::get(cte).equals_1()) return r.with_value(options.splitter_one);
	tref value = tt(cte) | tau::ba_constant | tt::ref;
	if (!value) return r.with_value(nullptr);
	TAU_TRY(tref sr, tau_splitter(tau::get(value)));
	return r.with_value(sr);
}

// Bad-splitter fallback for a ba_constant coefficient: conjoins a test of
// an output stream the constant does not read into cte (tau_splitter with
// splitter_type::bad). A tau constant is closed, so the stream needs to be
// fresh for that constant only. The caller (atomless_choose_value) still
// verifies properness itself.
template <NodeType node>
result<tref> atomless_bad_splitter(tref cte) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<tref> r;
	TAU_TRY(cte, solver_reduce<node>(cte));
	tref value = tt(cte) | tau::ba_constant | tt::ref;
	if (!value) return r.with_value(nullptr);
	TAU_TRY(tref sr, tau_splitter(tau::get(value), splitter_type::bad));
	return r.with_value(sr);
}

// Ledger-backed fast path for a per-coordinate exclusion system:
// a single variable `var`, every row a plain exclusion `var != v_j`. A
// ledger-tracked v_j needs zero solver decisions: freeness (TABA,
// Homomorphisms and Hemimorphisms) licenses treating any value disjoint
// from the ledger's fresh region as independent of everything committed so
// far; only external v_j (not ledger-tracked) get a real disjointness check.
// Row shape (`var != v_j` has complementary cofactors) is checked
// structurally via hash-consed compare, no solver call.
// Returns nullopt on any doubt at all, so the general path
// (atomless_witness/atomless_choose_value) always has the final word.
template <NodeType node>
result<std::optional<tref>> atomless_choose_value_ledger(
	const std::vector<std::pair<tref, tref>>& cofactors, size_t type,
	const solver_options& options)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	if (!options.ledger || cofactors.empty())
		return r.with_value(std::nullopt);

	auto red_and = [&](tref a, tref b) {
		return solver_reduce<node>(
			(tau::get(a) & tau::get(b)).get());
	};
	auto red_not = [&](tref a) {
		return solver_reduce<node>((~tau::get(a)).get());
	};

	trefs external; // category (b): non-ledger, nonzero, non-one targets
	for (const auto& [c0, c1] : cofactors) {
		TAU_TRY(tref not_c0, red_not(c0));
		if (!tau::subtree_equals(not_c0, c1))
			return r.with_value(std::nullopt); // not exclusion-shaped
		if (tau::get(c0).equals_0() || tau::get(c0).equals_1())
			continue; // var!=0 / var!=1 are free (nonzero+proper mint below)
		if (options.ledger->is_committed(c0)) {
			// Monotone-scope check: structural only, no solver call --
			// append-only committed history makes this trivially true.
			DBG(if (auto gi = options.ledger->committed_generator(c0)) {
				trefs current;
				current.reserve(options.ledger->committed_index.size());
				for (auto& [k, idx] : options.ledger->committed_index)
					current.push_back(
						options.ledger->generators.at(idx).value);
				options.ledger->consult(*gi, current);
			})
			continue; // category (a): free by freeness
		}
		external.push_back(c0);
	}

	auto fresh = options.ledger->fresh_regions.find(type);
	tref region = fresh != options.ledger->fresh_regions.end()
		? fresh->second->get() : nullptr;
	if (!region) region = tau::_1(type);
	for (tref v : external) {
		TAU_TRY(tref not_v, red_not(v));
		TAU_TRY(region, red_and(region, not_v));
	}
	// (an empty expression over tau constants keeps its form, decide_zero)
	TAU_TRY(bool no_region, decide_zero(tau::get(region)));
	if (no_region) return r.with_value(std::nullopt); // real check

	// atomless_bad_splitter needs a ba_constant child, which the literal-1
	// sentinel (region on this run's very first mint) lacks; use
	// options.splitter_one directly for that case, same as
	// atomless_coefficient_splitter's own precedent.
	tref x = nullptr;
	if (tau::get(region).equals_1()) x = options.splitter_one;
	else { TAU_TRY(x, atomless_bad_splitter<node>(region)); }
	if (!x) return r.with_value(std::nullopt);
	TAU_TRY(bool no_value, decide_zero(tau::get(x)));
	if (no_value) return r.with_value(std::nullopt); // real check
	TAU_TRY(tref not_x, red_not(x));
	TAU_TRY(tref rest, red_and(region, not_x));
	TAU_TRY(bool no_rest, decide_zero(tau::get(rest)));
	if (no_rest)
		return r.with_value(std::nullopt); // not a proper split (see atomless_bad_splitter)

	for (tref v : external) { // real checks, category (b) only
		TAU_TRY(tref common, red_and(x, v));
		TAU_TRY(bool apart, decide_zero(tau::get(common)));
		if (!apart)
			return r.with_value(std::nullopt);
	}

	return r.with_value(x);
}

// Whole-system entry point for the fast path above: `gs` (already XOR-
// folded, per solve_inequality_system_atomless) constrains exactly one
// variable `var` -- the shape ocltl_direct_decode_edge always hands in.
// Cofactor computation mirrors atomless_witness's own (rewriter::replace +
// bf_reduce_canonical, syntactic, no solver call); atomless_witness's own
// recursion is not needed since there is nothing left to eliminate after
// `var`.
template <NodeType node>
result<std::optional<solution<node>>> atomless_exclusion_system_ledger(
	const trefs& gs, tref var, const solver_options& options)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	size_t type = find_ba_type<node>(var);

	auto cofactor = [&](tref g, bool value) {
		tref v = value ? tau::_1(type) : tau::_0(type);
		return solver_reduce<node>(
			rewriter::replace<node>(g, var, v));
	};

	std::vector<std::pair<tref, tref>> cofactors;
	cofactors.reserve(gs.size());
	for (tref g : gs) {
		TAU_TRY(tref c0, cofactor(g, false));
		TAU_TRY(tref c1, cofactor(g, true));
		cofactors.emplace_back(c0, c1);
	}

	TAU_TRY(auto x, atomless_choose_value_ledger<node>(cofactors, type, options));
	if (!x) {
		LOG_DEBUG << "Ledger fast path declined for " << LOG_FM(var);
		return r.with_value(std::nullopt);
	}

	solution<node> sol;
	sol[var] = *x;
	LOG_DEBUG << "Ledger fast path: fresh value for " << LOG_FM(var)
		<< " := " << LOG_FM(*x);
	return r.with_value(std::move(sol));
}

// Registers a committed witness with the ledger and shrinks its fresh
// region to exclude it: every later mint must stay disjoint from everything
// ever committed, regardless of which solver sub-path produced the value.
// Reducing the region decides the Tau constants in it; the time and memory
// limits bound what that costs, and no size drops the region.
//
// Roots the new region as an htref (solver_types.h) so it survives GC
// across interpreter steps -- the ledger is invisible to
// interpreter::collect_live_refs's `keep` set, so a plain tref would
// dangle once a sweep runs.
//
// Pins the committed value itself for the rest of the run as well. The
// ledger knows it by its address (committed_index), and nothing else roots
// it: the region holds the folded complement, not the value, and a caller
// such as atomless_decode_coordinates keeps only raw trefs. A sweep would
// free the node, and the tree store would hand its slot to the next node it
// builds, which would then read as committed -- its own commit skipped, so
// the region keeps it and the next mint returns it again.
template <NodeType node>
result<void> ledger_commit_witness(fresh_element_ledger& ledger, tref value,
	size_t type)
{
	using tau = tree<node>;
	result<void> r;
	// the region already excludes a value committed before
	if (ledger.is_committed(value)) return r.with_value();
	ledger.pin(tau::geth(value));
	ledger.register_committed(value);
	auto fresh = ledger.fresh_regions.find(type);
	tref region = fresh != ledger.fresh_regions.end()
		? fresh->second->get() : nullptr;
	if (!region) region = tau::_1(type);
	TAU_TRY(tref next, solver_reduce<node>(
		(tau::get(region) & ~tau::get(value)).get()));
	ledger.fresh_regions[type] = tau::geth(next);
	return r.with_value();
}

// Whether two elements of the tau algebra meet, decided without building
// their intersection, for elements that are 0, 1, or a constant whose
// formula is a Boolean combination of atoms `c = 0` and `c != 0` over
// uninterpreted constants or fresh output splitters at the current step.
// A non-nested G or F may enclose a propositional formula. One step
// for the initial valuation and one per temporal subformula suffice.
// From a model keep the initial step, a witness for each true F and a
// counterexample for each false G. This preserves every temporal truth
// value. Conversely repeat the last step forever (or stop there for a
// finite trace). Only the splitters vary between steps. Other formulas,
// inconsistent types or an exhausted table use the ordinary intersection.
template <NodeType node>
struct overlap_bdd {
	using tau = tree<node>;
	using id = data_bdd::id;
	data_bdd bdd{ size_t{1} << 16 };
	bool off = false;
	using memo = std::unordered_map<tref, std::optional<id>>;
	struct step {
		memo formulas;
		std::unordered_map<tref, uint32_t> atoms;
	};
	std::vector<step> steps{1};
	memo outer;
	std::unordered_map<tref, size_t> counts;
	std::unordered_map<tref, tref> typed;
	uint32_t next_var = 0;

	std::optional<id> atom(tref c, size_t at) {
		c = tau::trim_right_sibling(c);
		const auto& n = tau::get(c);
		if (!n.is(tau::bf) || !n.child_is(tau::variable)) return std::nullopt;
		tref name = n[0].first();
		if (n[0].child_is(tau::uconst_name)) at = 0;
		else {
			if (!n.is_output_variable() || !is_tau_type<node>(n[0].get_ba_type()))
				return std::nullopt;
			const auto& io = tau::get(name);
			if (io.children_size() != 2 || !io[1].child_is(tau::variable)
				|| get_var_name<node>(io[1].first()) != "t") return std::nullopt;
			const auto& stream = get_var_name<node>(name);
			if (!stream.starts_with("o__split") || stream.size() == 8
				|| stream.find_first_not_of("0123456789", 8) != std::string::npos)
				return std::nullopt;
		}
		// The bf wrapper can be untyped while the variable is typed.
		c = tau::trim_right_sibling(n.first());
		if (auto [it, added] = typed.try_emplace(name, c);
			!added && it->second != c) return std::nullopt;
		auto [it, added] = steps[at].atoms.try_emplace(c, next_var);
		if (added) ++next_var;
		return bdd.var(it->second);
	}

	std::optional<id> formula(tref w, size_t at = 0, bool inside = false) {
		auto& formulas = inside ? steps[at].formulas : outer;
		if (auto it = formulas.find(w); it != formulas.end())
			return it->second;
		std::optional<id> r;
		const auto& n = tau::get(w);
		auto sub = [&](size_t i) {
			return formula(i ? n[0].second() : n[0].first(), at, inside); };
		if (!n.is(tau::wff) || !n.has_child()) r = std::nullopt;
		else if (n.child_is(tau::wff_t)) r = data_bdd::T;
		else if (n.child_is(tau::wff_f)) r = data_bdd::F;
		else if (!inside && (n.child_is(tau::wff_always)
			|| n.child_is(tau::wff_sometimes)))
		{
			const bool all = n.child_is(tau::wff_always);
			r = all ? data_bdd::T : data_bdd::F;
			for (size_t i = 0; i < steps.size(); ++i) {
				auto x = formula(n[0].first(), i, true);
				if (!x || bdd.full) return std::nullopt;
				r = all ? bdd.conj(*r, *x) : bdd.disj(*r, *x);
			}
		} else if (n.child_is(tau::wff_neg)) {
			if (auto x = sub(0)) r = bdd.neg(*x);
		} else if (n.child_is(tau::wff_and) || n.child_is(tau::wff_or)
			|| n.child_is(tau::wff_xor) || n.child_is(tau::wff_imply)
			|| n.child_is(tau::wff_equiv))
		{
			auto x = sub(0), y = sub(1);
			if (x && y) {
				if (n.child_is(tau::wff_and)) r = bdd.conj(*x, *y);
				else if (n.child_is(tau::wff_or)) r = bdd.disj(*x, *y);
				else if (n.child_is(tau::wff_xor)) r = bdd.exor(*x, *y);
				else if (n.child_is(tau::wff_imply))
					r = bdd.disj(bdd.neg(*x), *y);
				else r = bdd.iff(*x, *y);
			}
		} else if (n.child_is(tau::bf_eq) || n.child_is(tau::bf_neq)) {
			tref lhs = n[0].first(), rhs = n[0].second();
			if (tau::get(lhs).equals_0()) std::swap(lhs, rhs);
			if (tau::get(rhs).equals_0())
				if (auto x = atom(lhs, at))
					r = n.child_is(tau::bf_eq) ? bdd.neg(*x) : *x;
		}
		formulas.emplace(w, r);
		return r;
	}

	tref main_of(tref t) {
		const auto& n = tau::get(t);
		if (n.equals_0()) return tau::_F();
		if (n.equals_1()) return tau::_T();
		if (n.is(tau::bf) && n.has_child() && n[0].is_ba_constant()
			&& is_tau_type<node>(n[0].get_ba_type()))
		{
			tref main = nullptr;
			std::visit([&](const auto& c) {
				using C = std::decay_t<decltype(c)>;
				if constexpr (is_tau_ba_v<C>)
					if (c.nso_rr.rec_relations.empty() && c.nso_rr.main
						&& !(c.term && c.term->get()))
						main = c.nso_rr.main->get();
			}, n[0].get_ba_constant());
			return main;
		}
		return nullptr;
	}

	size_t temporal_count(tref w) {
		auto [it, added] = counts.try_emplace(w, 0);
		if (added) it->second = tau::get(w).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff_always) || t.is(tau::wff_sometimes);
		}).size();
		return it->second;
	}

	// Whether a & b is 0, or nullopt when not decided here.
	std::optional<bool> meet_is_zero(tref a, tref b) {
		if (off) return std::nullopt;
		tref left = main_of(a), right = main_of(b);
		if (!left || !right) return std::nullopt;
		const size_t needed = 1 + temporal_count(left) + temporal_count(right);
		// Bound the fast path's work even on a large shared formula.
		if (needed > 64) return std::nullopt;
		if (steps.size() < needed) {
			steps.resize(needed);
			outer.clear();
		}
		auto x = formula(left);
		if (!x) return std::nullopt;
		auto y = formula(right);
		if (!y) return std::nullopt;
		const id z = bdd.conj(*x, *y);
		if (bdd.full) return off = true, std::nullopt;
		return z == data_bdd::F;
	}
};

// Choose a value for `var` making every g_i(var, s') != 0, given ground
// cofactor pairs (c0_i, c1_i), none of which is (0,0) (TABA cor.
// Multivariate-BFs-over). Disjoint-representatives construction: build
// pairwise disjoint nonzero r_i <= b_i (b_i = c1_i if nonzero else c0_i)
// one row at a time, reusing or splitting existing representatives to keep
// them disjoint; x is the union of the c1-side representatives.
template <NodeType node>
result<std::optional<tref>> atomless_choose_value(
	const std::vector<std::pair<tref, tref>>& cofactors, tref var,
	const solver_options& options)
{
	using tau = tree<node>;
	result<std::optional<tref>> r;
	size_t type = find_ba_type<node>(var);

	// A failed reduction is not built on: its report goes into `r`,
	// `failed` is set, the operand stands in for the result, and the call
	// returns `r` at the next check, so a stand-in never reaches the
	// caller.
	bool failed = false;
	auto reduce = [&](tref t) -> tref {
		if (failed) return t;
		auto reduced = r.merge_take(solver_reduce<node>(t));
		if (!reduced) return failed = true, t;
		return *reduced;
	};
	auto red_and = [&](tref a, tref b) {
		return reduce((tau::get(a) & tau::get(b)).get());
	};
	auto red_or = [&](tref a, tref b) {
		return reduce((tau::get(a) | tau::get(b)).get());
	};
	auto red_not = [&](tref a) {
		return reduce((~tau::get(a)).get());
	};
	// Whether a ground value is 0. An expression over tau constants keeps
	// its form when it is empty (`A & A'`, tau_ba::term), so the form of
	// the reduced value does not say it is nonzero: its own zero test does.
	auto is_zero = [&](tref t) -> bool {
		if (failed) return false;
		auto z = r.merge_take(decide_zero(tau::get(t)));
		if (!z) return failed = true, false;
		return *z;
	};

	// Per-call memo for red_and(a,b)==0 (containment/overlap): is_zero is
	// a fresh Tau-SAT call unless already in the global cache, and
	// logically-related pairs here reduce to distinct trefs so that cache
	// misses for them. Keyed on the unordered tref pair, scoped to this
	// call only.
	std::map<std::pair<uintptr_t, uintptr_t>, bool> and_zero_memo;
	// Over tau, inside a run's step or update, a test whose operands
	// overlap_bdd reads is decided on its BDD, unless the call already
	// failed (then red_and is called as before, for its effect on
	// `failed`).
	// Outside a run a constant an element reads is not free (tau_ba
	// is_zero gives a condition on its value, or unknown), so there every
	// test goes through red_and.
	overlap_bdd<node> overlaps;
	const bool overlaps_on = is_tau_type<node>(type)
		&& run_values_depth > 0;
	auto meet_is_zero = [&](tref a, tref b) -> std::optional<bool> {
		if (!overlaps_on || failed) return std::nullopt;
		return overlaps.meet_is_zero(a, b);
	};
	auto is_and_zero = [&](tref a, tref b) -> bool {
		// Keyed on the tref bit pattern, not the pointers themselves:
		// comparing unrelated pointers with < is undefined behavior. This
		// key only affects cache lookup speed, not any decision.
		auto ua = reinterpret_cast<uintptr_t>(a);
		auto ub = reinterpret_cast<uintptr_t>(b);
		auto key = ua <= ub ? std::pair(ua, ub) : std::pair(ub, ua);
		if (auto it = and_zero_memo.find(key); it != and_zero_memo.end())
			return it->second;
		bool z;
		if (auto d = meet_is_zero(a, b)) {
			++overlap_bdd_decisions;
			z = *d;
			if (check_overlap_bdd) {
				++overlap_intersections_built;
				if (is_zero(red_and(a, b)) != z)
					++overlap_bdd_disagreements;
			}
		} else {
			++overlap_intersections_built;
			z = is_zero(red_and(a, b));
		}
		and_zero_memo.emplace(key, z);
		return z;
	};

	std::vector<tref> reps;
	std::vector<bool> is_c1_side;
	reps.reserve(cofactors.size());
	is_c1_side.reserve(cofactors.size());
	tref reps_union = tau::_0(type);

	// Debug-only: unmutated rep -> ledger generator index, for consult().
	[[maybe_unused]] std::map<uintptr_t, size_t> ledger_gen_of;
	// Debug-only: every rep ever pushed, append-only, for consult().
	[[maybe_unused]] trefs exclusion_log;

	// A second globally-fresh splitter, independent of options.splitter_one,
	// computed lazily once and reused across every row of this call: covers
	// the case where a row's coefficient sits entirely on one side of
	// options.splitter_one, making it useless as a splitter for that row.
	tref splitter_two = nullptr;
	bool splitter_two_tried = false;
	auto get_splitter_two = [&]() -> result<tref> {
		result<tref> r;
		if (!splitter_two_tried) {
			splitter_two_tried = true;
			if (options.splitter_one) {
				TAU_TRY(splitter_two, atomless_bad_splitter<node>(options.splitter_one));
			}
		}
		return r.with_value(splitter_two);
	};

	for (const auto& [c0, c1] : cofactors) {
		if (failed) return r;
		bool c1_side = !is_zero(c1);
		tref b = c1_side ? c1 : c0;
		if (!c1_side && is_zero(b)) {
			LOG_DEBUG << "Cofactor pair (0, 0), no value of " << LOG_FM(var)
				<< " satisfies the row";
			return r.with_value(std::nullopt); // (0,0) row: not satisfiable
		}

		// Reuse an existing same-side representative already inside b: no
		// new disjoint slice, no splitter call, and rows sharing a trivial
		// cofactor (common once other variables' elimination collapses a
		// clause to a constant) collapse to a single split instead of one
		// per row.
		bool reused = false;
		tref not_b = red_not(b);
		for (size_t j = 0; j < reps.size() && !reused; ++j) {
			if (is_c1_side[j] != c1_side) continue;
			if (is_and_zero(reps[j], not_b)) {
				reused = true;
				// Monotone-scope check: reusing a ledger generator here
				// must see an exclusion set superset of its mint-time one.
				DBG(if (auto it = ledger_gen_of.find(
						reinterpret_cast<uintptr_t>(reps[j]));
						it != ledger_gen_of.end())
					options.ledger->consult(it->second, exclusion_log);)
			}
		}
		if (reused) continue;

		tref not_reps_union = red_not(reps_union);
		if (!is_and_zero(b, not_reps_union)) {
			tref outside = red_and(b, not_reps_union);
			// Record: reps (pre-push) is outside's mint-time exclusion set.
			if (options.ledger) {
				// This ledger entry outlives the call (per-run scope), so
				// root it against a later GC sweep (fresh_element_ledger::pin).
				options.ledger->pin(tau::geth(outside));
				[[maybe_unused]] size_t gi
					= options.ledger->mint(outside, reps);
				DBG(ledger_gen_of[reinterpret_cast<uintptr_t>(outside)] = gi;)
			}
			DBG(exclusion_log.push_back(outside);)
			reps.push_back(outside);
			is_c1_side.push_back(c1_side);
			reps_union = red_or(reps_union, outside);
			continue;
		}

		// b is fully covered by the reps chosen so far, so it overlaps one of
		// them: try tau_splitter, options.splitter_one, splitter_two, then
		// the bad splitter, on each overlapping rep in turn, verifying every
		// candidate (nonzero, proper subset of c) before trusting it.
		bool split_done = false;
		for (size_t j = 0; j < reps.size() && !split_done; ++j) {
			if (is_and_zero(b, reps[j])) continue;
			tref c = red_and(b, reps[j]);

			auto try_split = [&](tref s) {
				if (!s || is_zero(s)) return false;
				if (is_and_zero(c, red_not(s))) return false;
				// s <= c <= reps[j], so reps_union is unchanged.
				DBG(ledger_gen_of.erase(reinterpret_cast<uintptr_t>(reps[j]));)
				reps[j] = red_and(reps[j], red_not(s));
				// The narrowed reps[j] is itself a rep any later mint must
				// be scoped disjoint from, same as any other pushed rep.
				DBG(exclusion_log.push_back(reps[j]);)
				reps.push_back(s);
				is_c1_side.push_back(c1_side);
				DBG(exclusion_log.push_back(s);)
				return split_done = true;
			};

			TAU_TRY(tref s_coeff, atomless_coefficient_splitter<node>(c, options));
			if (try_split(s_coeff)) break;
			if (options.splitter_one) {
				tref one = options.splitter_one;
				if (try_split(red_and(c, one))) break;
				if (try_split(red_and(c, red_not(one)))) break;
			}
			TAU_TRY(tref two, get_splitter_two());
			if (two) {
				if (try_split(red_and(c, two))) break;
				if (try_split(red_and(c, red_not(two)))) break;
			}
			TAU_TRY(tref s_bad, atomless_bad_splitter<node>(c));
			if (try_split(s_bad)) break;
		}
		if (failed) return r;
		if (!split_done) {
			LOG_DEBUG << "No splitter separates the representatives of "
				<< LOG_FM(b);
			// An atomless type has a nonempty proper part of every nonzero
			// element, and its splitter must return one: a value exists, so
			// failing to build it is a defect of the type, not an answer.
			return r.with_error(code::internal_error, "internal error: the "
				"splitter of an atomless type returned no proper part of "
				"a nonzero element", {{label::value,
					truncate_for_message(TAU_TO_STR(b))}});
		}
	}

	if (failed) return r;
	tref x = tau::_0(type);
	for (size_t i = 0; i < reps.size(); ++i)
		if (is_c1_side[i]) x = red_or(x, reps[i]);
	if (failed) return r;

	// Defensive re-check: every row must be satisfied by construction above.
	for (const auto& [c0, c1] : cofactors) {
		if (!is_and_zero(x, c1)) continue;
		if (is_and_zero(red_not(x), c0)) {
			if (failed) return r;
			// No row is identically 0, so over an atomless algebra a
			// value exists (TABA cor. Multivariate-BFs-over); this one
			// was built wrong, by an operation on the representatives
			// that broke a Boolean law. Tau values combine as sets of
			// programs (`&`, `|`, `'` of tau_ba, each literal keeping
			// the start of its always parts), which keep every law, and
			// their split is a proper part by construction (tau_ba.tmpl.h
			// splitter()), so a hit is a defect of an operation or of a
			// zero test, never an answer. The caller sees a rejected
			// candidate, as before; `solve` reads the count and reports
			// an internal error.
			LOG_DEBUG << "The value built for " << LOG_FM(var)
				<< " fails a row it was built for: " << LOG_FM(x);
			++unbuilt_value_hits;
			return r.with_value(std::nullopt);
		}
	}
	if (failed) return r;
	LOG_DEBUG << "Value for " << LOG_FM(var)
		<< ", the join of the c1-side representatives: " << LOG_FM(x);
	LOG_TRACE << "atomless_choose_value/x: " << LOG_FM(x);
	return r.with_value(x);
}

// Per-variable elimination witness for a pure atomless inequality system:
// eliminate `var` via g_i(0,.)|g_i(1,.), recurse for a solution s', then
// pick var's value from the ground cofactors. Boole's expansion guarantees
// g_i not identically zero implies the eliminated form isn't either, so no
// per-step re-check is needed.
template <NodeType node>
result<std::optional<solution<node>>> atomless_witness(const trefs& gs,
	const trefs& vars, const solver_options& options)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;

	if (vars.empty()) return r.with_value(solution<node>{});

	LOG_TRACE << "atomless_witness/gs: " << LOG_VAL(gs);
	tref var = vars.front();
	trefs rest_vars(vars.begin() + 1, vars.end());
	size_t type = find_ba_type<node>(var);

	auto cofactor = [&](tref g, bool value) {
		tref v = value ? tau::_1(type) : tau::_0(type);
		return solver_reduce<node>(
			rewriter::replace<node>(g, var, v));
	};

	trefs c0s, c1s, gs_elim;
	c0s.reserve(gs.size()); c1s.reserve(gs.size()); gs_elim.reserve(gs.size());
	for (tref g : gs) {
		TAU_TRY(tref c0, cofactor(g, false));
		TAU_TRY(tref c1, cofactor(g, true));
		c0s.push_back(c0); c1s.push_back(c1);
		TAU_TRY(tref elim, solver_reduce<node>(
			(tau::get(c0) | tau::get(c1)).get()));
		gs_elim.push_back(elim);
	}
	LOG_DEBUG << "Eliminated " << LOG_FM(var) << ", rows g(0) | g(1): "
		<< LOG_VAL(gs_elim);

	TAU_TRY(auto rest, atomless_witness<node>(gs_elim, rest_vars, options));
	if (!rest) return r.with_value(std::nullopt);

	std::vector<std::pair<tref, tref>> cofactors;
	cofactors.reserve(gs.size());
	for (size_t i = 0; i < gs.size(); ++i) {
		TAU_TRY(tref c0, solver_reduce<node>(
			rewriter::replace<node>(c0s[i], rest.value())));
		TAU_TRY(tref c1, solver_reduce<node>(
			rewriter::replace<node>(c1s[i], rest.value())));
		cofactors.emplace_back(c0, c1);
	}

	TAU_TRY(auto value, atomless_choose_value<node>(cofactors, var, options));
	if (!value) return r.with_value(std::nullopt);

	solution<node> sol = std::move(rest).value();
	sol[var] = value.value();
	LOG_TRACE << "atomless_witness/sol: " << LOG_VAL(sol);
	return r.with_value(std::move(sol));
}

// A structural order of trees that reads no position in a pool: the
// node kinds, types (by name), flags and payloads (a string by its text, a
// constant by atomless_value_order), then the children left to right. A
// tref's right child is its sibling, read only as the next of a list of
// children. Identical trefs are identical subtrees and are skipped.
template <NodeType node>
std::weak_ordering atomless_tree_order(tref a, tref b);

// The order of two constants: by the name of their algebra, then a tau
// value by its rules, main formula and term, an algebra with a
// witness_order hook by that hook, and any other by its literal spelling.
template <NodeType node>
std::weak_ordering atomless_value_order(const typename node::constant& a,
	const typename node::constant& b)
{
	return std::visit([&](const auto& x) -> std::weak_ordering {
		using BA = std::decay_t<decltype(x)>;
		const BA* p = std::get_if<BA>(&b);
		if (!p) {
			auto name = [](const auto& v) -> std::string_view {
				return ba_descriptor<std::decay_t<decltype(v)>, node>::type_name;
			};
			return name(x) <=> std::visit(name, b);
		}
		if constexpr (is_tau_ba_v<BA>) {
			auto compare = [](const htref& l, const htref& r) {
				return atomless_tree_order<typename BA::node>(
					l ? l->get() : nullptr, r ? r->get() : nullptr);
			};
			const auto& l = x.nso_rr.rec_relations;
			const auto& r = p->nso_rr.rec_relations;
			if (l.size() != r.size()) return l.size() <=> r.size();
			for (size_t i = 0; i < l.size(); ++i) {
				if (auto c = compare(l[i].first, r[i].first); c != 0) return c;
				if (auto c = compare(l[i].second, r[i].second); c != 0) return c;
			}
			if (auto c = compare(x.nso_rr.main, p->nso_rr.main); c != 0) return c;
			return compare(x.term, p->term);
		} else if constexpr (ba_has_witness_order<node, BA>) {
			return ba_descriptor<BA, node>::witness_order(x, *p);
		} else {
			// A pack without an order hook uses its literal spelling.
			std::ostringstream l, r;
			l << x;
			r << *p;
			return l.view() <=> r.view();
		}
	}, a);
}

template <NodeType node>
std::weak_ordering atomless_tree_order(tref a, tref b) {
	using tau = tree<node>;
	std::vector<std::pair<tref, tref>> tails;
	bool siblings = false;
	for (;;) {
		if (a != b) {
			if (!a || !b) return bool(a) <=> bool(b);
			const auto& l = tau::get(a);
			const auto& r = tau::get(b);
			if (l.value.nt != r.value.nt)
				return l.get_type_name() <=> r.get_type_name();
			// Two type ids of one name compare equal here, so that the
			// order stays a weak order (the next fields decide).
			if (l.value.ba_type != r.value.ba_type)
				if (auto c = ba_types<node>::name_or_invalid(
					l.value.ba_type) <=> ba_types<node>::
					name_or_invalid(r.value.ba_type); c != 0)
					return c;
			if (l.value.term != r.value.term) return bool(l.value.term) <=> bool(r.value.term);
			if (l.value.ext != r.value.ext) return bool(l.value.ext) <=> bool(r.value.ext);
			if (l.value.data != r.value.data) {
				if (l.is_string()) return l.get_string() <=> r.get_string();
				if (l.is_ba_constant()) {
					auto c = atomless_value_order<node>(l.get_ba_constant(), r.get_ba_constant());
					if (c != 0) return c;
				} else return l.data() <=> r.data();
			}
			if (siblings && l.r != r.r) tails.emplace_back(l.r, r.r);
			if (l.l != r.l) {
				a = l.l;
				b = r.l;
				siblings = true;
				continue;
			}
		}
		if (tails.empty()) return std::weak_ordering::equivalent;
		std::tie(a, b) = tails.back();
		tails.pop_back();
		siblings = true;
	}
}

// Deterministic order for the atomless path: subtree_set's own hash-first
// order folds in a ba_constant's storage-table index, an allocation-order
// artifact that differs run to run for the same logical value, so re-sort
// by the pretty-printed form instead. Distinct terms can print alike (a
// type the printout leaves out, an nlang atom spelled like a compound):
// atomless_tree_order decides between those, so the result does not
// depend on the order of xs. Scoped to the atomless entry point only.
template <NodeType node>
trefs atomless_stable_sort(trefs xs) {
	using tau = tree<node>;
	if (xs.size() < 2) return xs;
	std::vector<std::pair<std::string, tref>> keyed;
	keyed.reserve(xs.size());
	for (tref x : xs) keyed.emplace_back(tau::get(x).to_str(), x);
	std::ranges::sort(keyed, [](const auto& a, const auto& b) {
		if (auto c = a.first <=> b.first; c != 0) return c < 0;
		return atomless_tree_order<node>(a.second, b.second) < 0;
	});
	trefs sorted;
	sorted.reserve(xs.size());
	for (auto& [key, x] : keyed) sorted.push_back(x);
	return sorted;
}

// The functions g_i of an inequality system {g_i != 0}, as both solvers read
// its rows: a row decided already asks nothing when T and leaves no solution
// (nullopt) when F, and a row `l != r` is g = l + r (XOR) unless r is 0.
template <NodeType node>
result<std::optional<trefs>> inequality_rows(
	const inequality_system<node>& system)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	result<std::optional<trefs>> r;
	trefs gs;
	gs.reserve(system.size());
	for (tref neq : system) {
		if (tau::get(neq).equals_T()) continue;
		if (tau::get(neq).equals_F()) return r.with_value(std::nullopt);
		tref bf_neq_node = tt(neq) | tau::bf_neq | tt::ref;
		if (!bf_neq_node)
			return r.with_error(code::invalid_argument,
				"a row of an inequality system is not a "
				"disequality", {{label::value, truncate_for_message(
					tau::get(neq).to_str())}});
		tref l = tau::get(bf_neq_node).first();
		tref rhs = tau::get(bf_neq_node).second();
		if (tau::get(rhs).equals_0()) { gs.push_back(l); continue; }
		TAU_TRY(tref g, solver_reduce<node>(
			(tau::get(l) + tau::get(rhs)).get()));
		gs.push_back(g);
	}
	return r.with_value(std::move(gs));
}

/** @internal @copydoc solve_inequality_system_atomless @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_inequality_system_atomless(
	const inequality_system<node>& system, const solver_options& options)
{
	// TABA cor. Multivariate-BFs-over: over an atomless BA, {g_i != 0} has a
	// common nonzero iff no g_i is identically zero -- no product-of-choices
	// witness search, unlike the general minterm-odometer path below.
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;

	if (system.empty()) return r.with_value(solution<node>{});
	LOG_TRACE << "solve_inequality_system_atomless/system: " << LOG_VAL(system);

	TAU_TRY(auto rows, inequality_rows<node>(system));
	if (!rows) return r.with_value(std::nullopt);
	// Row order feeds atomless_witness's cofactor order and hence
	// atomless_choose_value's greedy assignment order: re-sort to a
	// print-stable order, not system's run-dependent hash order.
	trefs gs = atomless_stable_sort<node>(std::move(rows).value());

	// subtree_set is used only to dedup by structural equality; elimination
	// order always comes from the print-stable re-sort below, not this
	// set's run-dependent iteration order. Computed before the zero
	// pre-check so the ledger fast path (needs vars.size()==1) can run ahead.
	trefs vars;
	{
		subtree_set<node> vs;
		for (tref g : gs) {
			trefs found = tau::get(g)
				.select_top(is_child<node, tau::variable>);
			vs.insert(found.begin(), found.end());
		}
		vars.assign(vs.begin(), vs.end());
	}
	// Elimination order (atomless_witness always peels vars.front()) feeds
	// intermediate-expression size directly: fix it to the same print-stable
	// order as the rows, for the same reason.
	vars = atomless_stable_sort<node>(std::move(vars));
	LOG_DEBUG << "Atomless inequality system g_i != 0 with rows "
		<< LOG_VAL(gs) << ", eliminating in order " << LOG_VAL(vars);

	// Ledger fast path: only for the single-variable exclusion
	// shape ocltl_direct_decode_edge hands in; runs ahead of the per-row
	// zero pre-check below, which is provably redundant for that row shape
	// (atomless_choose_value_ledger's own doc). Falls through unchanged on
	// any other shape.
	if (options.ledger && vars.size() == 1) {
		TAU_TRY(auto fast, atomless_exclusion_system_ledger<node>(gs, vars.front(), options));
		if (fast) return r.with_value(std::move(fast));
	}

	for (tref g : gs) {
		TAU_TRY(auto g_dnf, bf_reduced_dnf<node>(g));
		TAU_TRY(bool zero, reduced_is_zero<node>(g_dnf));
		if (zero) {
			LOG_DEBUG << "Row is identically 0, the system is unsat: "
				<< LOG_FM(g);
			return r.with_value(std::nullopt);
		}
	}

	TAU_TRY(auto sol, atomless_witness<node>(gs, vars, options));
	LOG_TRACE << "solve_inequality_system_atomless/sol: " << LOG_VAL(sol);

	return r.with_value(std::move(sol));
}

/** @internal @copydoc solve_inequality_system @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_inequality_system(
	const inequality_system<node>& system, const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	if (pack_type_is_atomless<node>(options.type_id))
		return solve_inequality_system_atomless<node>(system, options);

	// Following Taba book:
	//
	// To solve  {h_i (T) ̸= 0}i∈I (and hence the original system whose solution
	// is then given by ϕ (T). To this end, for each h_i we find a
	// bitstring H_i s.t. h_i (H_i) ̸= 0. This is the same as writing h_i in minterm
	// normal form (alternatively DNF), choosing one minterm (which corresponds
	// to H_i), and h_i (H_i) will yield the coefficient of that minterm.
	// We now get a system of the form
	// 		X^H_i h_i (H_i) ̸= 0
	// (the “minterm system” hereby) which clearly depends on the choice of
	// H_i but any such single choice, if has a solution, will yield a solution to
	// the original system, and vice versa: if a solution to the original system
	// exists, then such a choice exists.
	// for each possible choice of H_i's, we try to solve the minterm system
	// using tthe above solve method.

	LOG_TRACE << "solve_inequality_system/system: " << LOG_VAL(system);
	using tau = tree<node>;
	TAU_TRY(auto gs, inequality_rows<node>(system));
	if (!gs) return r.with_value(std::nullopt);
	// The loop below chooses a minterm of each row. A row without a
	// variable has none: it is 0, which leaves no solution, or it asks
	// nothing.
	inequality_system<node> rows;
	for (tref g : gs.value()) {
		if (tau::get(g).find_top(is_child<node, tau::variable>)) {
			rows.insert(build_bf_neq_0<node>(g));
			continue;
		}
		TAU_TRY(auto g_dnf, bf_reduced_dnf<node>(g));
		TAU_TRY(bool zero, reduced_is_zero<node>(g_dnf));
		if (zero) {
			LOG_DEBUG << "Row is identically 0, the system is unsat: "
				<< LOG_FM(g);
			return r.with_value(std::nullopt);
		}
	}
	// If no inequality is left, return an empty solution
	if (rows.empty()) return r.with_value(solution<node>{});
	// A coefficient one choice cannot evaluate says nothing about
	// another choice. Keep its error unless a later choice succeeds.
	std::vector<std::pair<size_t, report>> undecided;
	auto include_failures = [&](bool solved) {
		for (auto& [index, failure] : undecided)
			append_rejected_candidate(r, "could not decide minterm choice",
				std::to_string(index), std::move(failure), solved);
	};
	size_t index = 0;
	for (auto it = minterm_inequality_system_iterator<node>(rows);
		it != minterm_inequality_system_iterator<node>::end; ++it)
	{
		LOG_DEBUG << "Trying the minterm system (one minterm per inequality): "
			<< LOG_VAL(*it);
		++index;
		auto candidate = solve_minterm_system<node>(*it, options);
		if (!candidate.has_value()) {
			if (report_fails_only_with(candidate.report(),
				code::unsupported_operation)) {
				undecided.emplace_back(index, std::move(candidate).report());
				continue;
			}
			include_failures(false);
		}
		TAU_TRY(auto solution, std::move(candidate));
		if (solution) {
			include_failures(true);
			LOG_TRACE << "solve_inequality_system/solution: "
				<< LOG_VAL(solution);
			return r.with_value(std::move(solution));
		}
	}
	if (!undecided.empty()) {
		include_failures(false);
		return r;
	}
	LOG_DEBUG << "No choice of minterms is solvable, the inequality system "
		<< "has no solution";

	return r.with_value(std::nullopt);
}

/**
 * @brief Core LGRS composition for a mixed system f = 0, {g_i != 0}:
 * computes the LGRS phi of the equality, rewrites every inequality to
 * h_i = g_i(phi(X)), solves {h_i != 0} for some T, and returns phi(T) —
 * reproductivity of the LGRS guarantees f(phi(T)) = 0 (see the body).
 *
 * Degenerate systems are delegated: with no equality to
 * solve_inequality_system, with no inequalities to find_solution.
 * Variables of phi that T leaves free are set to 0 before evaluation.
 * @return nullopt when the equality has no zero, when some rewritten
 * inequality is identically F, or when {h_i != 0} has no solution.
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_general_system(
	const equation_system<node>& system, const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	// As in the Taba book, we consider
	// 		f (X) = 0
	//		{g_i (X) ̸= 0}i∈I
	// and let ϕ be the LGRS of f (wrt some arbitrarily chosen single zero of
	// f), and assume that a solution to the whole system, exists. Set h_i (X) =
	// g_i (ϕ (X)) and suppose T satisfies {h_i (T) ̸= 0}i∈I , then f (ϕ (T)) = 0 because
	// the LGRS is reproductive (cf. remark 1.2). So to solve the
	// original system we only need to solve {h_i (T) ̸= 0}i∈I and the solution
	// to the original system is then ϕ (T).

	// TODO (HIGH) check for constant equalities/inequalities and remove them if
	// they are true, return empty solution otherwise

	using tau = tree<node>;

	LOG_TRACE << "solve_general_system/system.first: "
		<< LOG_VAL(system.first);
	LOG_TRACE << "solve_general_system/system.second: "
		<< LOG_VAL(system.second);

	if (!system.first)
		return solve_inequality_system<node>(system.second, options);
	if (system.second.empty())
		return find_solution<node>(system.first.value());

	auto phi_r = lgrs<node>(system.first.value());
	if (!phi_r.has_value()
		&& report_has_code(phi_r.report(), code::unsat))
			return r.with_value(std::nullopt);
	TAU_TRY(auto phi, std::move(phi_r));

	LOG_DEBUG << "LGRS phi of the equation, applied to the inequalities: "
		<< LOG_VAL(phi);

	inequality_system<node> inequalities;
	// for each inequality g_i we apply the transformation given by lgrs solution
	// of the equality
	for (tref g_i : system.second) {
		auto nphi = phi;
		TAU_TRY(tref ng_i, solver_reduce<node>(
			rewriter::replace<node>(g_i, nphi)));
		if (tau::get(ng_i).equals_F()) {
			LOG_DEBUG << "Inequality " << LOG_FM(g_i)
				<< " is F under phi, the system is unsat";
			return r.with_value(std::nullopt);
		}
		else if (tau::get(ng_i).equals_T()) continue;
		inequalities.insert(ng_i);
	}

	LOG_DEBUG << "Inequalities h_i = g_i(phi(X)) to solve for T: "
		<< LOG_VAL(inequalities);

	// solve the given system  of inequalities
	TAU_TRY(auto inequality_solution, solve_inequality_system<node>(inequalities, options));
	if (!inequality_solution) {
		LOG_DEBUG << "No T solves the rewritten inequalities";
		return r.with_value(std::nullopt);
	}
	LOG_DEBUG << "Solution T of the rewritten inequalities: "
		<< LOG_VAL(inequality_solution.value());

	// and finally, apply the solution to lgrs solution to get the final one (ϕ (T)).
	// Solutions coming from inequality_solution for variables appearing also
	// in the equality part will be replaced in the next step
	solution<node> solution = inequality_solution.value();

	// Now we need to add solutions for variables in the lgrs
	for (auto [var, func]: phi) {
		tref func_with_neq_assgm = rewriter::replace<node>(func,
						inequality_solution.value());
		// Now assign the remaining variables to 0 and compute
		// resulting value for var
		TAU_TRY(solution[var], solver_reduce<node>(
			replace_free_vars_by<node>(func_with_neq_assgm,
				tau::_0_trimmed(
					find_ba_type<node>(func_with_neq_assgm)))));
	}

	LOG_DEBUG << "Solution phi(T), free variables set to 0: "
		<< LOG_VAL(solution);
	LOG_TRACE << "solve_general_system/solution: " << LOG_VAL(solution);

	return r.with_value(std::move(solution));
}

// Apply a formula transformation inside a constant of an algebra whose
// values can read parameters. The algebra keeps the value's interpretation.
template <NodeType node, typename Transform>
static tref map_solve_block(tref b, const Transform& transform) {
	using tau = tree<node>;
	const auto& leaf = tau::get(b)[0];
	if (!leaf.is_ba_constant() || leaf.get_ba_constant_id() == 0) return b;
	return std::visit([&](const auto& x) -> tref {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (ba_has_parameter_formulas<node, BA>) {
			auto y = ba_descriptor<BA, node>::map_parameter_formulas(x, transform);
			if (y) return build_bf_ba_constant<node>(
				typename node::constant(*y), tau::get(b).get_ba_type());
		}
		return b;
	}, leaf.get_ba_constant());
}

// Read a named constant once across the outer formula and all its blocks.
// Only an occurrence inside a BA value makes the constant a parameter of
// that value. Ordinary variables inside a block are local to it.
template <NodeType node>
tref bind_solve_parameters(tref fm, const solution<node>& values,
	subtree_set<node>* parameters = nullptr, bool in_block = false)
{
	using tau = tree<node>;
	subtree_map<node, tref> changes;
	for (tref b : tau::get(fm).select_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::ba_constant) || (t.child_is(tau::variable)
			&& tau::get(tau::trim(n)).child_is(tau::uconst_name)); }))
	{
		const auto& leaf = tau::get(b)[0];
		if (leaf.is(tau::variable)) {
			tref var = tau::trim(b);
			if (in_block && parameters)
				parameters->insert(tau::get(tau::bf, var));
			// Keys built separately can have a different bf wrapper.
			if (auto it = values.find(b); it != values.end())
				changes.emplace(b, it->second);
			else for (const auto& [key, value] : values)
				if (tau::subtree_equals(tau::trim(key), var)) {
					changes.emplace(b, value);
					break;
				}
			continue;
		}
		tref mapped = map_solve_block<node>(b, [&](tref inner) {
			return bind_solve_parameters<node>(inner, values, parameters, true);
		});
		if (mapped != b) changes.emplace(b, mapped);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

// With no truth value, find a rigid predicate on the parameters inside a
// coefficient. With a truth value, specialize every such occurrence while
// keeping its original temporal and quantifier scopes.
template <NodeType node>
tref solve_parameter_guard(tref fm, tref& guard, tref truth,
	bool inside = false) {
	using tau = tree<node>;
	if (inside && !truth && !guard) {
		guard = tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			if (!is_atomic_fm<node>(n) || t.find_top([](tref m) {
				return is_io_var<node>(m) || is_temporal_quantifier<node>(m)
					|| tau::get(m).is(tau::constraint);
			})) return false;
			const auto& vars = get_free_vars<node>(n);
			return !vars.empty() && std::ranges::all_of(vars, [](tref v) {
				return tau::get(v).child_is(tau::uconst_name); });
		});
	}
	if (!truth && guard) return fm;
	if (inside && truth) fm = rewriter::replace<node>(fm, guard, truth);
	subtree_map<node, tref> changes;
	for (tref b : tau::get(fm).select_top(is_child<node, tau::ba_constant>)) {
		tref mapped = map_solve_block<node>(b, [&](tref inner) {
			return solve_parameter_guard<node>(inner, guard, truth, true);
		});
		if (!truth && guard) break;
		if (mapped != b) changes.emplace(b, mapped);
	}
	return changes.empty() ? fm : rewriter::replace<node>(fm, changes);
}

template <NodeType node>
result<solution<node>> solve_plain_form(tref form, solver_options options);

// A parameter can constrain the very block it appears in, as in c=A(c).
// Each branch removes its chosen predicate from all coefficient bodies.
// @p held is the conjunction of the guards chosen above (nullptr for none):
// a branch whose guard contradicts them is F, and is not built. The
// guards are conditions on the parameters alone, so n guards on one
// parameter leave at most as many branches as the regions they cut, not
// 2^n. A contradiction that stays undecided keeps its branch.
template <NodeType node>
static tref expose_solve_guards(tref fm, const solver_options& options,
	tref held = nullptr)
{
	using tau = tree<node>;
	tref guard = nullptr;
	solve_parameter_guard<node>(fm, guard, nullptr);
	if (!guard) return fm;
	solver_options any = options;
	any.mode = solver_mode::general;
	any.asked_points.clear();
	auto branch = [&](tref chosen, tref truth) -> tref {
		tref now = held ? tau::build_wff_and(held, chosen) : chosen;
		// guards that read no parameter inside a block go to the plain
		// solver, whose no solution is then a proof
		subtree_set<node> inner;
		bind_solve_parameters<node>(now, {}, &inner);
		if (held && inner.empty()) {
			auto s = solve_plain_form<node>(now, any);
			if (!s.has_value()
				&& report_fails_only_with(s.report(), code::unsat))
				return tau::_F();
		}
		return tau::build_wff_and(chosen, expose_solve_guards<node>(
			solve_parameter_guard<node>(fm, guard, truth), options, now));
	};
	return tau::build_wff_or(branch(guard, tau::_T()),
		branch(tau::build_wff_neg(guard), tau::_F()));
}

// A block can read a parameter beside streams, with no rigid guard to split
// on, as in `{always (o1[t] = <:c>)}`. On a path of the disjunctive form an
// equation c = k between the parameter and a constant, written as a
// conjunct of the path, holds wherever the path does, and c is rigid: the
// blocks of that path read k for c. The equation stays on the path, so the
// formula keeps its solutions and the plain solver orders c among the other
// variables as written. The disjunction of the specialized paths is the
// formula. An equation below a negation or a quantifier is no conjunct of a
// path. If any path still reads a parameter inside a block, the formula is
// declined (nullptr), and the caller keeps its other route.
template <NodeType node>
static tref specialize_fixed_block_parameters(tref fm,
	const subtree_set<node>& parameters)
{
	using tau = tree<node>;
	auto is_parameter = [&](tref t) {
		return tau::get(t).child_is(tau::variable)
			&& parameters.contains(tau::get(tau::bf, tau::trim(t)));
	};
	trefs alternatives;
	for (tref path : expression_paths<node>(fm)) {
		poll_limits();
		solution<node> fixed;
		for (tref clause : get_cnf_wff_clauses<node>(path)) {
			const auto& w = tau::get(clause);
			if (!w.is(tau::wff) || !w.child_is(tau::bf_eq)) continue;
			tref var = w[0].first(), val = w[0].second();
			if (!is_parameter(var)) std::swap(var, val);
			if (!is_parameter(var)) continue;
			const auto& value = tau::get(val);
			const size_t type = find_ba_type<node>(var);
			if (!value.is(tau::bf) || find_ba_type<node>(val) != type)
				continue;
			if (!value.child_is(tau::bf_t) && !value.child_is(tau::bf_f)
				&& !(value.has_child() && value[0].is_ba_constant()))
				continue;
			// a qlt constant that is no single point (an interval) does
			// not fix the parameter
			if (pack_type_is_non_aba_omcat<node>(type)
				&& !is_point_term<node>(type, val)) continue;
			fixed.emplace(var, val);
		}
		subtree_map<node, tref> changes;
		if (!fixed.empty())
			for (tref b : tau::get(path).select_top(
				is_child<node, tau::ba_constant>))
			{
				tref mapped = map_solve_block<node>(b, [&](tref inner) {
					return bind_solve_parameters<node>(inner, fixed);
				});
				if (mapped != b) changes.emplace(b, mapped);
			}
		if (!changes.empty()) path = rewriter::replace<node>(path, changes);
		subtree_set<node> left;
		bind_solve_parameters<node>(path, {}, &left);
		if (!left.empty()) return nullptr;
		alternatives.push_back(path);
	}
	return alternatives.empty() ? nullptr : tau::build_wff_or(alternatives);
}

// The formula @p form whose blocks read the uninterpreted constants
// @p parameters, which solve_form found.
template <NodeType node>
result<solution<node>> solve_parameter_form(tref form,
	solver_options options, const subtree_set<node>& parameters)
{
	using tau = tree<node>;
	result<solution<node>> r;
	trefs ordinary;
	for (tref v : get_free_vars<node>(form)) {
		// A free capture is no variable of the answer (beyond_solution):
		// it stays free in the projection and in the fiber, whose plain
		// solves give it no value.
		if (tau::get(v).is(tau::capture)) continue;
		if (!tau::get(v).is(tau::variable))
			return solve_plain_form<node>(form, options);
		if (!parameters.contains(tau::get(tau::bf, v)))
			ordinary.push_back(v);
	}
	const size_t type = find_ba_type<node>(*parameters.begin());
	auto other_type = [type](tref v) { return find_ba_type<node>(v) != type; };
	const bool one_type = std::ranges::none_of(parameters, other_type)
		&& std::ranges::none_of(ordinary, other_type)
		&& std::ranges::none_of(options.asked_points, other_type);
	// The extreme over one type is in the order of that type, which for
	// several points takes the variables as written and for bitvectors
	// the variable order of the bitvector solver; the parameters first
	// (below) is another order. A rigid condition on the
	// parameters inside a block (a guard) makes the block 1 or 0. When
	// every parameter a block reads is read in such guards, the formula
	// split on them reads its parameters only outside blocks, where each
	// is a variable like any other, and the plain solver answers it in the
	// order of its type.
	if (options.mode != solver_mode::general && one_type) {
		tref exposed = expose_solve_guards<node>(form, options);
		subtree_set<node> left;
		bind_solve_parameters<node>(exposed, {}, &left);
		if (left.empty()) return solve_plain_form<node>(exposed, options);
		// Solving the parameters first, then the fiber, is another order
		// than the written one of a lexicographic type; a path that fixes
		// each parameter a block reads keeps the written order.
		if (pack_type_is_non_aba_omcat<node>(type)
			|| pack_type_has_arith_ops<node>(type))
		{
			if (tref fixed = specialize_fixed_block_parameters<node>(
				exposed, left)) return solve_plain_form<node>(fixed, options);
		}
	}
	// Eliminate the ordinary variables with the algebra coefficients held
	// fixed. A comparison of coefficients that depends on a parameter
	// exposes its condition through the comparison hook of its algebra.
	tref projection = ordinary.empty() ? form
		: tau::build_wff_ex_many(ordinary, form);
	TAU_TRY(projection, normalize_non_temp<node>(projection));
	projection = expose_solve_guards<node>(projection, options);

	solver_options po{ .splitter_one = options.splitter_one,
		.mode = options.mode, .type_id = options.type_id, .ledger = options.ledger };
	const bool maximum = options.mode == solver_mode::maximum;
	// The points asked for order the lexicographic extreme of a point
	// type: first those the caller asks for, in its order (the order in
	// which they are written), then any other. The set of parameters
	// iterates in an order of its hashes, so the others are ordered by
	// their printed form, which no session changes.
	for (tref v : options.asked_points)
		if (parameters.contains(tau::get(tau::bf, v)))
			po.asked_points.push_back(v);
	trefs unasked;
	for (tref p : parameters)
		if (pack_type_is_non_aba_omcat<node>(find_ba_type<node>(p))
			&& std::ranges::none_of(po.asked_points, [&](tref v) {
				return tau::subtree_equals(v, tau::trim(p)); }))
			unasked.push_back(tau::trim(p));
	std::ranges::stable_sort(unasked, [](tref a, tref b) {
		return tau::get(a).to_str() < tau::get(b).to_str(); });
	po.asked_points.insert(po.asked_points.end(), unasked.begin(),
		unasked.end());
	TAU_TRY(auto assigned, solve_plain_form<node>(projection, po));
	solution<node> values;
	for (const auto& [key, value] : assigned) {
		tref p = tau::get(tau::bf, tau::trim(key));
		if (!parameters.contains(p)) continue;
		subtree_set<node> unbound;
		bind_solve_parameters<node>(value, {}, &unbound);
		// A block that reads the constant it gives a value to, as in
		// `<:c>:tau = {always (o1[t]:tau = <:c>:tau)}:tau`, asks for a
		// fixed point of a parameterized set of programs; the projection
		// gives the block itself as the value, which reads <:c>.
		if (!unbound.empty() || !get_free_vars<node>(value).empty())
			return r.with_error(code::unsupported_operation,
				"the value found for an uninterpreted constant reads an "
				"uninterpreted constant or a variable (a block that reads "
				"the constant it defines asks for a fixed point), which "
				"the solver does not decide yet",
				{{label::value, truncate_for_message(
					tau::get(tau::trim(key)).to_str() + " = "
					+ tau::get(value).to_str())}});
		values.emplace(p, value);
	}
	for (tref p : parameters) {
		if (values.contains(p)) continue;
		const size_t type = find_ba_type<node>(p);
		tref value = options.mode != solver_mode::general
				&& !pack_ends_order<node>(type)
			? pack_order_end<node>(type, maximum)
			: maximum ? tau::_1(type) : pack_zero_constant<node>(type);
		values.emplace(p, value ? value : tau::_0(type));
	}

	tref fixed = bind_solve_parameters<node>(form, values);
	solver_options fiber = options;
	std::erase_if(fiber.asked_points, [&](tref v) {
		return parameters.contains(tau::get(tau::bf, v)); });
	const size_t failed = unbuilt_value_hits;
	auto found = solve_plain_form<node>(fixed, fiber);
	// A genuine model of the projection has a nonempty fiber. A witness
	// dropped for its failed check has its own diagnostic at the solve
	// boundary.
	if (!found.has_value() && failed == unbuilt_value_hits
		&& report_fails_only_with(found.report(), code::unsat))
		return r.with_error(code::internal_error,
			messages::solution_failed_its_check);
	TAU_TRY(auto model, std::move(found));
	for (const auto& [var, value] : values) model.insert_or_assign(var, value);
	if (options.mode == solver_mode::general)
		return r.with_value(std::move(model));
	// Several values of a point type are ordered lexicographically, in
	// the order they are written, and several bitvectors in the variable
	// order of the bitvector solver; the model puts the parameters first,
	// which is neither in general.
	const bool lexicographic = pack_type_is_non_aba_omcat<node>(type)
		|| pack_type_has_arith_ops<node>(type);
	if (one_type && (!lexicographic || ordinary.empty())) {
		// A dominator would improve the parameter projection or, at
		// the same parameters, improve the fiber model. Each is extreme.
		return r.with_value(std::move(model));
	}

	// A product extreme must attain both the extreme parameter tuple and
	// the extreme of its fiber. Decide whether a model in another fiber
	// violates even one coordinate of that sole possible candidate.
	for (tref v : ordinary) {
		tref b = tau::get(tau::bf, v);
		if (model.contains(b)) continue;
		size_t type = find_ba_type<node>(b);
		model.emplace(b, pack_order_end<node>(type, maximum));
	}
	trefs bounds;
	for (const auto& [v, value] : model)
		bounds.push_back(maximum ? tau::build_bf_lteq(v, value)
			: tau::build_bf_lteq(value, v));
	tref rival = tau::build_wff_and(form,
		tau::build_wff_neg(tau::build_wff_and(bounds)));
	solver_options any = options;
	any.mode = solver_mode::general;
	any.asked_points.clear();
	auto other = solve<node>(rival, any);
	// Bounding every solution, the model is the product extreme, and so
	// also the lexicographic one.
	if (report_fails_only_with(other.report(), code::unsat))
		return r.with_value(std::move(model));
	if (!other.has_value()) return other;
	if (one_type)
		return r.with_error(code::solver_error, std::string(maximum
			? messages::no_maximum_found : messages::no_minimum_found)
			+ ": the solver of the type orders the variables, and a "
			"constant read inside a block is solved before them");
	return r.with_error(code::solver_error, std::string(maximum
		? messages::no_greatest_solution : messages::no_least_solution)
		+ (maximum ? ": a solution is not below the only candidate"
			: ": a solution is not above the only candidate"));
}

template <NodeType node>
result<solution<node>> solve_form(tref form, solver_options options) {
	subtree_set<node> parameters;
	if (form) bind_solve_parameters<node>(form, {}, &parameters);
	if (parameters.empty()) return solve_plain_form<node>(form, options);
	// Normalizing a formula whose blocks still read a parameter beside
	// streams, the comparison hooks note that the block's emptiness has
	// no condition on the parameter they can give, and leave the atom
	// (pending_report). The route binds the parameters, and splits on
	// their conditions, before it answers: an answer decided every atom
	// it rests on, and those notes are about formulas it went past. They
	// stay only with a failure other than no solution, which they may
	// explain. A definite no solution decided every path as well: an atom
	// left undecided fails with its own error, not unsat. A value that
	// failed its own check turns an unsat into another answer (solve), so
	// the notes then stay.
	report before = take_pending_report();
	const size_t unbuilt = unbuilt_value_hits;
	auto out = solve_parameter_form<node>(form, options, parameters);
	report during = take_pending_report();
	note_pending_report(std::move(before));
	const bool decided = out.has_value()
		|| (report_fails_only_with(out.report(), code::unsat)
			&& unbuilt == unbuilt_value_hits);
	if (!decided) note_pending_report(std::move(during));
	return out;
}

/**
 * @brief Accepts or rejects a candidate extreme solution: substitutes
 * it into each inequality and checks that the resulting comparison holds.
 * The equality part is not rechecked — the candidate solves it by
 * construction.
 */
template <NodeType node>
result<bool> check_extreme_solution(const equation_system<node>& system,
	const solution<node>& substitution)
{
	result<bool> r;
	LOG_TRACE << "check_extreme_solution/system.second: "
		<< LOG_VAL(system.second);
	LOG_TRACE << "check_extreme_solution/substitution: "
		<< LOG_VAL(substitution);
	// We check if the solution satisfies the inequalities of the system
	for (inequality t : system.second) {
		tref fixed = bind_solve_parameters<node>(t, substitution);
		TAU_TRY(bool holds, var_free_holds<node>(
			rewriter::replace<node>(fixed, substitution)));
		if (!holds) {
			LOG_DEBUG << "Extreme solution rejected, it falsifies "
				<< LOG_FM(t);
			return r.with_value(false);
		}
	}
	LOG_DEBUG << "Extreme solution satisfies every inequality: "
		<< LOG_VAL(substitution);
	return r.with_value(true);
}

/**
 * @brief Tries the maximal solution of the equality part and keeps it
 * only if it also satisfies the inequalities; nullopt otherwise,
 * letting solve_system fall back to other strategies.
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_maximum_system(
	const equation_system<node>& system)
{
	result<std::optional<solution<node>>> r;
	TAU_TRY(auto s, find_maximal_solution<node>(system));
	if (!s) return r.with_value(std::nullopt);
	TAU_TRY(bool ok, check_extreme_solution<node>(system, *s));
	return r.with_value(ok ? std::move(s)
		: std::optional<solution<node>>());
}

/**
 * @brief Tries the minimal solution of the equality part and keeps it
 * only if it also satisfies the inequalities; nullopt otherwise,
 * letting solve_system fall back to other strategies.
 */
template <NodeType node>
result<std::optional<solution<node>>> solve_minimum_system(
	const equation_system<node>& system)
{
	result<std::optional<solution<node>>> r;
	TAU_TRY(auto s, find_minimal_solution<node>(system));
	if (!s) return r.with_value(std::nullopt);
	TAU_TRY(bool ok, check_extreme_solution<node>(system, *s));
	return r.with_value(ok ? std::move(s)
		: std::optional<solution<node>>());
}

/** @internal @copydoc solve_system @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve_system(const equation_system<node>& system,
					const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	LOG_TRACE << "solve_system/system.first: " << LOG_VAL(system.first);
	LOG_TRACE << "solve_system/system.second: " << LOG_VAL(system.second);
	// An extreme candidate whose check is left undecided (a comparison of
	// constants the hooks do not decide) is not taken. In its own mode it
	// is the answer, so its error is; otherwise the other strategies are
	// tried, and when none finds a solution the error is the answer, not
	// "no solution": the candidate may have been one.
	std::optional<result<std::optional<solution<node>>>> undecided;
	auto extreme = [&](result<std::optional<solution<node>>>&& sr,
		solver_mode own, const char* found, const char* none)
		-> std::optional<result<std::optional<solution<node>>>>
	{
		if (!sr.has_value()) {
			if (options.mode == own) return std::move(sr);
			if (!undecided) undecided.emplace(std::move(sr));
			return std::nullopt;
		}
		auto solution = r.merge_take(std::move(sr)).value();
		if (solution) {
			LOG_DEBUG << found << LOG_VAL(solution);
			return std::move(r.with_value(std::move(solution)));
		}
		if (options.mode == own) {
			LOG_DEBUG << none;
			return std::move(r.with_value(std::nullopt));
		}
		return std::nullopt;
	};
	// we try to find a maximal solution
	if (options.mode != solver_mode::minimum)
		if (auto done = extreme(solve_maximum_system<node>(system),
			solver_mode::maximum, "Maximal solution found: ",
			"No maximal solution in maximum mode")) return std::move(*done);
	// if it fails, we try a minimum solution
	if (auto done = extreme(solve_minimum_system<node>(system),
		solver_mode::minimum, "Minimal solution found: ",
		"No minimal solution in minimum mode")) return std::move(*done);
	auto rest = [&]() -> result<std::optional<solution<node>>> {
		// if we have no equality we try to solve the inequalities
		if (!system.first.has_value()) {
			LOG_DEBUG << "No extreme solution, solving the inequalities "
				<< "through minterm systems";
			return solve_inequality_system<node>(system.second, options);
		}
		// otherwise we try a general solution
		LOG_DEBUG << "No extreme solution, solving the general system "
			<< "with the LGRS of the equation";
		return solve_general_system<node>(system, options);
	}();
	if (undecided && rest.has_value() && !rest.value()) {
		LOG_DEBUG << "No solution found, and an extreme candidate was "
			<< "left undecided";
		r.merge(std::move(*undecided));
		return r;
	}
	auto found = r.merge_take(std::move(rest));
	if (!found) return r;
	return r.with_value(std::move(*found));
}

// Returns true if n is an ordering atom: wff with bf_lt/bf_gt/bf_lteq/bf_gteq
// child, including their negated forms (bf_nlt/bf_ngt/bf_nlteq/bf_ngteq),
// which is how normalization typically renders these comparisons.
template <NodeType node>
bool is_ordering_atom(tref n) {
	using tau = tree<node>;
	const auto& fm = tau::get(n);
	if (!fm.is(tau::wff) || !fm.has_child()) return false;
	auto op = fm[0].value.nt;
	return op == tau::bf_lt || op == tau::bf_gt
	    || op == tau::bf_lteq || op == tau::bf_gteq
	    || op == tau::bf_nlt || op == tau::bf_ngt
	    || op == tau::bf_nlteq || op == tau::bf_ngteq;
}

/// @brief @p BA finds a model of a system over its own theory:
/// `omcat_solve_inequality_system(sys, opts)`. Beside its fold, since it
/// names the solver's types.
template <typename Node, typename BA>
concept ba_has_omcat_solve_inequality_system = ba_has_descriptor_v<Node, BA>
	&& requires(const inequality_system<Node>& sys,
		const solver_options& opts) {
		ba_descriptor<BA, Node>::omcat_solve_inequality_system(sys, opts); };

// omcat_solve_inequality_system dispatcher: asks the BA owning ba_type_id for
// a model of sys. nullopt says no model exists; an owner without the
// capability cannot decide, which is an error.
template <typename Node>
static result<std::optional<solution<Node>>> pack_omcat_solve(
	size_t ba_type_id, const inequality_system<Node>& sys,
	const solver_options& opts)
{
	using res_t = result<std::optional<solution<Node>>>;
	auto s = pack_owner_apply<Node>(ba_type_id, [&]<typename BA>()
		-> std::optional<res_t> {
			if constexpr (ba_has_omcat_solve_inequality_system<Node, BA>)
				return ba_descriptor<BA, Node>
					::omcat_solve_inequality_system(sys, opts);
			else {
				// checked for every BA of the pack as the solver compiles
				static_assert(!ba_descriptor<BA, Node>::non_aba_omcat,
					"a BA whose variables are points (non_aba_omcat) "
					"must declare omcat_solve_inequality_system");
				return std::nullopt;
			}
		});
	if (s) return std::move(*s);
	// Every BA whose variables are points has a point solver (the
	// static_assert above), so an owner without one means a caller handed
	// over a system whose variables are not points.
	res_t r;
	return r.with_error(code::internal_error, "internal error: the point "
		"solver was asked about a type whose variables are not points");
}

/**
 * @brief Checks a point solver's model of @p sys against every atom.
 *
 * The point solver checks its model itself, so an atom it fails here is a
 * defect of that solver, not a system the solver cannot decide.
 * @return Nothing when every atom reduces to T under @p model; a
 * `code::internal_error` naming the first atom that does not, or the report
 * of a failed reduction.
 */
template <NodeType node>
static result<void> check_point_model(const inequality_system<node>& sys,
	const solution<node>& model)
{
	using tau = tree<node>;
	result<void> r;
	for (tref atom : sys) {
		TAU_TRY(tref value, solver_reduce<node>(
			rewriter::replace<node>(atom, model)));
		if (!tau::get(value).equals_T())
			return r.with_error(code::internal_error,
				"internal error: the point solver's model does "
				"not satisfy an atom",
				{{label::value, truncate_for_message(
					TAU_TO_STR(atom))}});
	}
	return r.with_value();
}

// The owning BA's model of sys, checked against every atom. The point solver
// answers a model of sys, so a model that misses an atom is a fault of Tau's,
// in the solver or in the reduction that checks it, and no UNKNOWN.
template <NodeType node>
result<std::optional<solution<node>>> omcat_solve_verified(
	const inequality_system<node>& sys, const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	TAU_TRY(auto s, pack_omcat_solve<node>(options.type_id, sys, options));
	if (!s) return r.with_value(std::nullopt);
	TAU_TRY_VOID(check_point_model<node>(sys, s.value()));
	return r.with_value(std::move(s));
}

// Whether every ordering atom is T under the solution: substitution folds a
// ground comparison to T or F at construction (the owning BA's wff_lt
// hooks), so an atom that is violated, undecided or not ground is not T.
template <NodeType node>
result<bool> ordering_atoms_hold(const inequality_system<node>& ords,
	const solution<node>& sol)
{
	using tau = tree<node>;
	result<bool> r;
	for (tref ord : ords) {
		TAU_TRY(tref value, solver_reduce<node>(
			rewriter::replace<node>(ord, sol)));
		if (!tau::get(value).equals_T()) {
			LOG_DEBUG << "Ordering atom not T on the solution: "
				<< LOG_FM(ord);
			return r.with_value(false);
		}
	}
	return r.with_value(true);
}

/** @internal @copydoc solve(const equations<node>&, const solver_options&) @endinternal */
template <NodeType node>
result<std::optional<solution<node>>> solve(const equations<node>& eqs,
					const solver_options& options)
{
	result<std::optional<solution<node>>> r;
	using tau = tree<node>;
	using tt = tau::traverser;
	LOG_TRACE << "solve/eqs: " << LOG_VAL(eqs);
	// A variable of a non-ABA omega-categorical type is a point, so the
	// owning BA's point solver answers the whole system, in every mode:
	// the Boolean-algebra solve below would answer with elements of the
	// constants' algebra, which are no points.
	if (pack_type_is_non_aba_omcat<node>(options.type_id)) {
		inequality_system<node> all(eqs);
		LOG_DEBUG << "Non-ABA omega-categorical type, the owning BA's "
			<< "point solver answers: " << LOG_VAL(all);
		return omcat_solve_verified<node>(all, options);
	}
	// The squeeze below, find_solution and the minterm path read an atom
	// as `f = 0` or `f != 0`, so an equation of a type without arithmetic
	// is brought to that shape first, as solve_paths does.
	const bool normalize_atoms
		= !pack_type_has_arith_ops<node>(options.type_id);
	// split among equalities and inequalities
	equation_system<node> system;
	for (tref eq : eqs) {
		if (normalize_atoms && !is_ordering_atom<node>(eq))
			eq = apply_all_xor_def<node>(norm_equation<node>(eq));
		if (tau::get(eq).child_is(tau::bf_eq)) {
			if (!system.first.has_value())
				system.first = std::optional<equality>(eq);
			else {
				// squeeze the equalities
				tref l = tt(system.first.value())
					| tau::bf_eq | tau::bf | tt::ref;
				tref r = tt(eq)
					| tau::bf_eq | tau::bf | tt::ref;
				system.first = build_bf_eq_0<node>(
					(tau::get(l) | tau::get(r)).get());
			}
			// Two that contradict each other, as `x = 0` and `x' = 0`,
			// join to F: no solution, and no left side for the next
			// equation.
			if (tau::get(system.first.value()).equals_F())
				return r.with_value(std::nullopt);
		}
		else system.second.insert(eq);
	}
	bool has_ordering = false;
	for (tref neq : system.second)
		if (is_ordering_atom<node>(neq)) { has_ordering = true; break; }
	// solve_inequality_system takes disequalities only. Solve the
	// system without its ordering atoms, then
	// verify them against the solution (ordering_atoms_hold). When it fails
	// one, a solution of the rest that meets them gives some variable of
	// the ordering atoms another value: each such variable in turn is kept
	// off its value and the rest solved again, once. These tries are no
	// search of all solutions, so when none of them meets the ordering
	// atoms the system is undecided: an error, never nullopt, which
	// solve_paths reads as no solution. Only a rest without solutions
	// refutes the system, since every solution of the system solves it.
	//
	// The ordering atoms that reach this point are those of a type whose
	// algebra defines its order itself (the wff_<op> hooks; every other
	// type's comparison is built as its Boolean-lattice equation). Of the
	// types with an arithmetic theory that order is the order of the
	// numbers, which the theory solver of the type decides: it answers the
	// whole system, as solve_paths asks it, and its nullopt is its proof
	// that there is no solution. A type with arithmetic whose owner
	// declares no solve, or no extreme solve in an extreme mode, is
	// answered by the tries below.
	if (has_ordering) {
		if constexpr (pack_has_arithmetic_theory_v<node>) {
			if (pack_type_has_arithmetic_theory<node>(
				options.type_id))
			{
				tref whole = tau::build_wff_and(
					trefs(eqs.begin(), eqs.end()));
				LOG_DEBUG << "Ordering atoms of a type with arithmetic, "
					<< "solved by the theory solver of the type: "
					<< LOG_FM(whole);
				if (options.mode == solver_mode::general)
					return pack_solve<node, solution<node>>(
						options.type_id, whole);
				if (pack_type_solves_extreme<node>(options.type_id))
					return pack_solve_extreme<node, solution<node>>(
						options.type_id, whole,
						options.mode == solver_mode::maximum);
			}
		}
		equation_system<node> rest;
		rest.first = system.first;
		inequality_system<node> ords;
		for (tref neq : system.second)
			if (is_ordering_atom<node>(neq)) ords.insert(neq);
			else rest.second.insert(neq);
		LOG_DEBUG << "Ordering atoms set aside, checked on the solution "
			<< "of the rest: " << LOG_VAL(ords);
		TAU_TRY(auto sol, solve_system<node>(rest, options));
		if (!sol) return r.with_value(std::nullopt);
		TAU_TRY(bool holds, ordering_atoms_hold<node>(ords, sol.value()));
		if (holds) {
			LOG_TRACE << "solve/sol: " << LOG_VAL(sol);
			return r.with_value(std::move(sol));
		}
		subtree_set<node> vars;
		for (tref ord : ords) {
			trefs found = tau::get(ord)
				.select_top(is_child<node, tau::variable>);
			vars.insert(found.begin(), found.end());
		}
		for (tref v : vars) {
			auto value = sol.value().find(v);
			if (value == sol.value().end()) continue;
			tref off = build_bf_neq<node>(v, value->second);
			if (normalize_atoms)
				off = apply_all_xor_def<node>(norm_equation<node>(off));
			equation_system<node> other = rest;
			other.second.insert(off);
			LOG_DEBUG << "Solving the rest again with " << LOG_FM(off);
			TAU_TRY(auto alt, solve_system<node>(other, options));
			if (!alt) continue;
			TAU_TRY(bool alt_holds,
				ordering_atoms_hold<node>(ords, alt.value()));
			if (!alt_holds) continue;
			LOG_TRACE << "solve/sol: " << LOG_VAL(alt);
			return r.with_value(std::move(alt));
		}
		LOG_DEBUG << "No solution of the rest tried meets the ordering "
			<< "atoms, the system is undecided";
		return r.with_error(code::solver_error,
			"no solution the solver tried of the other atoms meets the "
			"order comparisons, whose order the algebra of their type "
			"defines; whether the system has a solution is not decided",
			{{label::value, truncate_for_message(TAU_TO_STR(
				tau::build_wff_and(trefs(ords.begin(), ords.end()))))}});
	}
	return solve_system<node>(system, options);
}

/** @internal @copydoc check_var_assignment @endinternal */
template <NodeType node>
bool check_var_assignment(auto& var_assignments, tref var, tref term) {
	using tau = tree<node>;
	// If the variable is already assigned, we cannot add it
	if (var_assignments.contains(var)) return false;
	trefs term_vars = get_free_vars<node>(term);
	// Add bf node in order to align with var and term structure
	for (tref& tv : term_vars) tv = tau::get(tau::bf, tv);
	// Make sure that term does not contain var
	for (tref tv : term_vars) if (tau::get(tv) == tau::get(var))
		return false;
	// Close the new assignment's reach set transitively first: existing
	// entries' sets are already closed (this function's invariant), so one
	// merge pass suffices, and cycle detection does not depend on map
	// order.
	subtree_set<node> term_cv(term_vars.begin(), term_vars.end());
	for (const auto& [v, cv] : var_assignments)
		if (term_cv.contains(v))
			for (tref el : cv) term_cv.insert(el);
	// var reachable from its own term through any chain -> cycle
	if (term_cv.contains(var)) return false;
	// A cycle also arises iff some assigned v reaches var while the term
	// (transitively) reaches v
	for (const auto& [v, cv] : var_assignments)
		if (cv.contains(var) && term_cv.contains(v)) return false;
	// Propagate the CLOSED reach set into every predecessor of var
	for (auto& [v, cv] : var_assignments)
		if (cv.contains(var))
			for (tref el : term_cv) cv.insert(el);
	// Finally add variable assignment
	var_assignments.emplace(var, std::move(term_cv));
	return true;
}

/** @internal @copydoc normalize_and_add_assignment @endinternal */
template <NodeType node>
void normalize_and_add_assignment(subtree_map<node, tref>& var_assignments, tref var, tref term) {
	using tau = tree<node>;
	// For each variable in term, get replacement from var_assignment
	const trefs& term_vars = get_free_vars<node>(term);
	for (tref tv : term_vars) {
		tv = tau::get(tau::bf, tv);
		if (auto it = var_assignments.find(tv); it != var_assignments.end())
			term = rewriter::replace<node>(term, tv, it->second);
	}
	// Now term is replaced by assignments from var_assignment
	// Update current variable assignments with new term
	for (auto& [_, t] : var_assignments)
		t = rewriter::replace<node>(t, var, term);
	// Add assignment
	var_assignments.emplace(var, term);
}

/**
 * @brief Whether @p f contains a bitvector arithmetic operator or a
 * width cast — constructs the algebraic (lgrs) route cannot handle, so
 * such clauses go to the cvc5-based solve_bv instead.
 */
template <NodeType node>
bool has_compound_term_ops(tref f) {
	using tau = tree<node>;
	return tau::get(f).find_top([](tref n) -> bool {
		return is<node, tau::bf_add>(n) || is<node, tau::bf_sub>(n)
			|| is<node, tau::bf_mul>(n) || is<node, tau::bf_div>(n)
			|| is<node, tau::bf_mod>(n) || is<node, tau::bf_shl>(n)
			|| is<node, tau::bf_shr>(n) || is<node, tau::bf_nand>(n)
			|| is<node, tau::bf_nor>(n)  || is<node, tau::bf_xnor>(n)
			|| is<node, tau::bf_min>(n)  || is<node, tau::bf_max>(n)
			// A BA's own simplification may turn arithmetic into bitwise or
			// logical ops or casts; those count as compound too, so
			// conjs_only_pure_equality routes them to the pack solver, not LGRS.
			|| is<node, tau::bf_and>(n) || is<node, tau::bf_or>(n)
			|| is<node, tau::bf_neg>(n) || is<node, tau::bf_xor>(n)
			// a width cast crosses algebras; lgrs cannot see across it
			|| is<node, tau::bf_cast>(n);
	}) != nullptr;
}

/**
 * @brief True iff @p f is `NOT(x) = 0` for a single variable x: the shape
 * a rewrite hook produces from `x = 1` where a BA's 1 and 0 coincide with
 * the generic bf_t/bf_f (bv[1]). Still a single-variable equality despite
 * the bf_neg has_compound_term_ops otherwise flags as compound.
 */
template <NodeType node>
bool is_negated_var_eq_zero(tref f) {
	using tau = tree<node>;
	const tau& t = tau::get(f);
	if (!t.child_is(tau::bf_eq)) return false;
	const tau& eq = t[0];
	auto is_neg_of_lone_var = [](const tau& operand) {
		return operand.child_is(tau::bf_neg)
			&& operand[0][0].child_is(tau::variable);
	};
	return (is_neg_of_lone_var(eq[0]) && eq[1].equals_0())
		|| (is_neg_of_lone_var(eq[1]) && eq[0].equals_0());
}

/**
 * @brief True iff @p conjs is non-empty and every conjunct is a bf_eq
 * with no bv arithmetic or casts, so the bv partition can be squeezed
 * and solved algebraically per width instead of via cvc5.
 */
template <NodeType node>
bool conjs_only_pure_equality(const subtree_set<node>& conjs) {
	using tau = tree<node>;
	for (tref conj : conjs) {
		if (!tau::get(conj).child_is(tau::bf_eq)) return false;
		if (has_compound_term_ops<node>(conj)
			&& !is_negated_var_eq_zero<node>(conj)) return false;
	}
	return !conjs.empty();
}

/**
 * @brief True iff the pure-equality partition @p conjs mentions more
 * distinct variables than `lgrs_max_vars` allows on the algebraic route.
 */
template <NodeType node>
bool lgrs_route_too_wide(const subtree_set<node>& conjs) {
	using tau = tree<node>;
	if (lgrs_max_vars == std::numeric_limits<size_t>::max()) return false;
	subtree_set<node> vars;
	for (tref conj : conjs)
		for (tref v : tau::get(conj).select_all(is<node, tau::variable>))
			vars.insert(v);
	return vars.size() > lgrs_max_vars;
}

template <NodeType node>
static tref solution_coordinate(const solution<node>& s, tref var,
	solver_mode mode)
{
	if (auto it = s.find(var); it != s.end()) return it->second;
	const size_t type = find_ba_type<node>(var);
	return pack_order_end<node>(type, mode != solver_mode::minimum);
}

/**
 * @brief `true` if @p a lies below @p b, variable by variable: `a[v] <= b[v]`
 * in the order of the variable's type (the Boolean order of an algebra, the
 * numeric order of a bitvector) for every `v` either assigns.
 *
 * A variable one of the two leaves unassigned is unconstrained there, so it
 * takes the value the mode gives such a variable: the least of its type in
 * minimum mode, the greatest in maximum mode (0 and 1 in a Boolean algebra).
 * A comparison the canonical reduction does not settle to T counts as not
 * below; a failed reduction is the error.
 */
template <NodeType node>
result<bool> solution_below(const solution<node>& a, const solution<node>& b,
	solver_mode mode)
{
	using tau = tree<node>;
	result<bool> r;
	auto below = [&](tref var) -> result<bool> {
		result<bool> r;
		// the owner of the type folds the comparison of two of its values
		use_hooks_guard<node> hooks_on(true);
		tref le = tau::build_bf_lteq(solution_coordinate<node>(a, var, mode),
			solution_coordinate<node>(b, var, mode));
		TAU_TRY(tref reduced, solver_reduce<node>(le));
		return r.with_value(tau::get(reduced).equals_T());
	};
	for (const auto& [var, _] : a) {
		TAU_TRY(bool is_below, below(var));
		if (!is_below) return r.with_value(false);
	}
	for (const auto& [var, _] : b) {
		if (a.contains(var)) continue;
		TAU_TRY(bool is_below, below(var));
		if (!is_below) return r.with_value(false);
	}
	return r.with_value(true);
}

// The free coordinates of a solve command in order of first appearance.
template <NodeType node>
static trefs solve_variables(tref fm) {
	using tau = tree<node>;
	if (!fm) return {};
	// In the order of their first appearance in the text, which orders the
	// tuples of --min and --max (lexicographic): a pre-order walk that, unlike
	// get_free_vars_appearance_order, enters the arguments of a call
	// (`f(y) = {0}:qlt && x = {1}:qlt` asks y first); a variable bound by a
	// quantifier in scope is not free. Any other free variable after them.
	trefs all;
	std::multiset<tref, subtree_less<node>> scoped;
	auto down = [&](tref n) {
		if (tau::get(n).is(tau::variable)) {
			if (!scoped.contains(n)
				&& !subtree_vec_contains<node>(all, n))
				all.push_back(n);
			return false;
		}
		if (is_quantifier<node>(n) || is_functional_quantifier<node>(n))
			scoped.insert(tau::trim(n));
		return true;
	};
	auto up = [&](tref n) {
		if (is_quantifier<node>(n) || is_functional_quantifier<node>(n))
			if (auto it = scoped.find(tau::trim(n)); it != scoped.end())
				scoped.erase(it);
	};
	auto every = [](tref) { return true; };
	// Not visit_unique: it skips a node equal to one seen before, so the
	// binder `x` of `ex x ...` would hide a later free `x` (the same node),
	// which would then only be appended below, behind all other variables.
	pre_order<node>(fm).visit(down, every, up);
	for (tref v : get_free_vars<node>(fm))
		if (!subtree_vec_contains<node>(all, v)) all.push_back(v);
	return all;
}

/** @internal @copydoc point_variables @endinternal */
template <NodeType node>
trefs point_variables(tref fm, size_t untyped_as) {
	trefs out;
	for (tref v : solve_variables<node>(fm)) {
		size_t type = tree<node>::get(v).get_ba_type();
		if (!type || type == untyped_type_id<node>()) type = untyped_as;
		if (type && pack_type_is_non_aba_omcat<node>(type))
			out.push_back(v);
	}
	return out;
}

// The name a variable is known by whatever type its node carries, to tell
// whether a variable the user wrote is still in a formula.
template <NodeType node>
static std::string variable_key(tref var) {
	return tree<node>::get(untype<node>(var)).to_str();
}

// A group of a mixed product supplies a candidate for the product order,
// even if its solver is bv.
template <NodeType node>
static trefs arithmetic_extreme_order(tref form, const solver_options& options) {
	using tau = tree<node>;
	if (!form || options.mode == solver_mode::general || options.one_group
		|| options.asked_points.empty()) return {};
	const size_t type = find_ba_type<node>(options.asked_points.front());
	if (!type || !pack_type_has_arith_ops<node>(type)
		|| !pack_type_solves_extreme<node>(type)) return {};
	auto other_type = [type](tref v) { return find_ba_type<node>(v) != type; };
	if (std::ranges::any_of(options.asked_points, other_type)) return {};
	subtree_set<node> vars;
	subtree_map<node, tref> unlisted;
	for (tref v : get_free_vars<node>(form)) {
		if (!tau::get(v).is(tau::variable)) continue;
		if (other_type(v)) return {};
		vars.insert(v);
		unlisted.emplace(untype<node>(v), v);
	}
	trefs ordered;
	for (tref v : options.asked_points)
		if (auto it = unlisted.find(untype<node>(v)); it != unlisted.end()) {
			ordered.push_back(it->second);
			unlisted.erase(it);
		}
	// The theory solver's fallback is the subtree order of its free variables.
	for (tref v : vars)
		if (unlisted.contains(untype<node>(v))) ordered.push_back(v);
	return ordered;
}

// The entry point (below): solve_paths, and in minimum and maximum mode the
// check of the extreme against the whole formula.
template <NodeType node>
result<solution<node>> solve_form(tref form, solver_options options);

// Whether every failure in @p rep, one no_extreme_reason reads, proves
// that there is no least or greatest solution (no_least_solution,
// no_greatest_solution), and is no give-up of a search that found none
// (no_minimum_found, no_maximum_found).
inline bool no_extreme_proven(const report& rep) {
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		const std::string text(rep.str(n.key));
		if (!text.starts_with(messages::no_least_solution)
			&& !text.starts_with(messages::no_greatest_solution))
				return false;
	}
	return true;
}

// Whether the failure @p rep says only that solutions exist with no
// least or greatest one, or that none was found, and if so the reason it
// gives after the message (no_extreme_proven tells the two apart).
inline std::optional<std::string> no_extreme_reason(const report& rep) {
	std::optional<std::string> reason;
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		if (n.tag != code::solver_error) return std::nullopt;
		const std::string text(rep.str(n.key));
		std::optional<std::string> rest;
		for (std::string_view m : { messages::no_minimum_found,
			messages::no_maximum_found, messages::no_least_solution,
			messages::no_greatest_solution })
			if (text.starts_with(m)) rest = text.substr(m.size());
		if (!rest) return std::nullopt;
		if (auto v = node_attr_text(rep, n, label::value))
			*rest += " (" + *v + ")";
		if (!reason) reason = std::move(rest);
	}
	return reason;
}

// The answer of solve_paths when no path gave a solution, in general mode,
// or an extreme candidate, in minimum and maximum mode. @p r is the report
// of the search, @p undecided the failure of the first path left undecided.
// @p found, given in minimum and maximum mode only, is the general solve of
// the same formula.
//
// A general solve that fails answers: its unsat is a proof that there is no
// solution at all. Otherwise a path left undecided answers before the
// "not found" of the mode: that path may hold the extreme, so the search
// gave up because of it, and its error names the cause. Only a search where
// every path was decided says that no extreme was found.
template <NodeType node>
result<solution<node>> answer_without_candidate(
	result<solution<node>>& r, solver_mode mode,
	std::optional<result<solution<node>>> found,
	std::optional<result<std::optional<solution<node>>>> undecided)
{
	if (found && !found->has_value()) return std::move(*found);
	if (undecided) {
		LOG_DEBUG << "No path has a solution or an extreme, and one was "
			<< "undecided";
		r.merge(std::move(*undecided));
		// a path is recorded as undecided only with a failed report
		if (!r.has_error()) r.error(code::internal_error,
			"internal error: a path the solver left undecided "
			"carries no error");
		return std::move(r);
	}
	if (found) return r.with_assert_check_error(code::solver_error,
		mode == solver_mode::minimum ? messages::no_minimum_found
			: messages::no_maximum_found);
	LOG_DEBUG << "No path has a solution, the formula is unsat";
	return r.with_assert_check_error(code::unsat, messages::no_solution_found);
}

// The solutions of the formula, path by path (solve_form checks an extreme
// one against the whole formula).
// Reports why solve failed: a null form is code::invalid_argument, a
// full-LTL operator or an unsupported clause is code::unsupported_operation,
// a failed normalization is code::internal_error, a point solver that cannot
// decide is code::solver_error, no solution is code::unsat.
//
// In general mode the first expression path with a solution answers. In
// minimum and maximum mode each path only yields the extreme solution of
// that path, so every path is solved and the answer is one no other path's
// extreme lies strictly below (minimum) or above (maximum). A formula with a
// solution but no extreme one found is code::solver_error, never no solution.
// @p whole_extreme, when given, is set when the answer is the extreme of the
// whole formula, which solve_form need not check again.
// @p order, when given, orders the variables of one arithmetic type.
template <NodeType node>
result<solution<node>> solve_paths(tref form, solver_options options,
	bool* whole_extreme = nullptr, const trefs& order = {})
{
	result<solution<node>> r;
	using tau = tree<node>;
	using tt = tau::traverser;
	if (!form) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// The minimum and maximum modes answer for the variables the user
	// wrote. One of a point type that the formula no longer has was removed
	// by simplification (`x <= x`, `ex y (x < y)`): nothing bounds it, every
	// point is a value of it, and a satisfiable formula has no least and no
	// greatest solution. An empty solution would say that one was found.
	auto point_coordinate = [](tref v) {
		const size_t type = find_ba_type<node>(v);
		// A caller may supply a point read before type inference.
		return !type || type == untyped_type_id<node>()
			|| pack_type_is_non_aba_omcat<node>(type);
	};
	auto unbounded_point = [&](tref f) -> tref {
		if (options.mode == solver_mode::general
			|| options.asked_points.empty()) return nullptr;
		std::set<std::string> present;
		for (tref v : get_free_vars<node>(f))
			present.insert(variable_key<node>(v));
		for (tref v : options.asked_points)
			if (point_coordinate(v) && !present.contains(variable_key<node>(v)))
				return v;
		return nullptr;
	};
	// A proof, not a give-up: a point that nothing bounds takes every
	// value of a dense order without ends, so no solution is least or
	// greatest, and the answer says that there is none.
	auto no_extreme_of = [&](tref var) {
		const bool maximum = options.mode == solver_mode::maximum;
		std::string said = std::string(maximum
			? messages::no_greatest_solution : messages::no_least_solution)
			+ ": nothing bounds the variable";
		if (std::ranges::all_of(options.asked_points, point_coordinate)
			&& std::ranges::all_of(get_free_vars<node>(form), point_coordinate))
			said += std::string(", so the solutions have no ")
				+ (maximum ? "greatest" : "least") + " point";
		return r.with_error(code::solver_error, said,
			{{label::value, variable_key<node>(var)}});
	};
	if (tau::get(form).equals_T()
		&& (options.mode == solver_mode::general || options.asked_points.empty()))
		return r.with_assert_check_value(solution<node>());
	if (tau::get(form).equals_F()) {
		return r.with_assert_check_error(code::unsat, messages::no_solution_found);
	}

	LOG_TRACE << "solve_form/form: " << LOG_FM(form);
	// Temporal quantifiers (always/sometimes) may wrap atomic equations
	// and are unwrapped per-conjunct after path splitting below.
	// The full-LTL operators (U, R, W, S, T) have no representation in a
	// solution: refuse them in every build, or a release build would solve
	// a formula it misread.
	{
		auto is_unsupported_temporal = [](tref n) {
			const auto& t = tree<node>::get(n);
			return t.is(tau::wff_until)
				|| t.is(tau::wff_release) || t.is(tau::wff_weak_until)
				|| t.is(tau::wff_since) || t.is(tau::wff_trigger);
		};
		if (tau::get(form).find_top(is_unsupported_temporal)) {
			return r.with_assert_check_error(code::unsupported_operation,
				"solve: the formula contains a full-LTL operator "
				"(U, R, W, S or T) the solver cannot represent");
		}
	}
	const trefs before_normalization = options.mode == solver_mode::general
		? trefs{} : get_free_vars<node>(form);
	TAU_TRY_OR(form, normalize_non_temp<node>(form),
		code::internal_error, "Normalization failed");
	LOG_DEBUG << "Solving in "
		<< (options.mode == solver_mode::maximum ? "maximum"
			: options.mode == solver_mode::minimum ? "minimum"
			: "general")
		<< " mode, path by path, the normalized formula: " << LOG_FM(form);
	if (tref var = unbounded_point(form)) {
		// no extreme, unless there is no solution at all
		solver_options any = options;
		any.mode = solver_mode::general;
		any.asked_points.clear();
		auto found = solve_form<node>(form, any);
		if (!found.has_value()) return found;
		return no_extreme_of(var);
	}
	// A coordinate of a Boolean algebra or a bitvector type that the
	// normalized formula no longer has is bounded by nothing: in minimum
	// (maximum) mode it takes the least (greatest) value of its type, as a
	// value left out of a solution compares (solution_below), and as the
	// product order below gives it.
	trefs folded;
	auto with_folded = [&](solution<node> s) {
		for (tref v : folded) {
			const size_t t = find_ba_type<node>(v);
			s.emplace(tau::get(tau::bf, v), pack_order_end<node>(t,
				options.mode == solver_mode::maximum));
		}
		return s;
	};
	if (options.mode != solver_mode::general) {
		const bool maximum = options.mode == solver_mode::maximum;
		const trefs free_vars = get_free_vars<node>(form);
		// A free coordinate can disappear when an atom folds to T.
		trefs coords = free_vars;
		std::set<std::string> present;
		for (tref v : coords) present.insert(variable_key<node>(v));
		auto include_missing = [&](const trefs& vars) {
			for (tref v : vars)
				if (present.insert(variable_key<node>(v)).second)
					coords.push_back(v);
		};
		include_missing(before_normalization);
		include_missing(options.asked_points);
		// A free capture is no variable of the answer (as in
		// beyond_solution) and has no type of its own: no coordinate.
		std::erase_if(coords, [](tref v) {
			return !tau::get(v).is(tau::variable); });
		{
			std::set<std::string> kept;
			for (tref v : free_vars) kept.insert(variable_key<node>(v));
			for (tref v : coords)
				if (find_ba_type<node>(v) && !point_coordinate(v)
					&& !kept.contains(variable_key<node>(v)))
					folded.push_back(v);
		}
		const size_t type = coords.empty() ? 0
			: find_ba_type<node>(coords.front());
		const bool several_types = std::ranges::any_of(coords,
			[type](tref v) { return find_ba_type<node>(v) != type; });
		if (several_types && !options.one_group) {
			// The product order. A greatest solution g bounds every
			// solution in every coordinate, so it is also the greatest
			// solution of the path it lies on.
			//
			// The groups: the types that an atom relates (a cast relates
			// two widths of bitvectors), directly or through other atoms,
			// are one group, and so are the types a free capture is
			// compared with. No atom relates two groups, so the solutions
			// of a path are the product of the solutions of its part in
			// each group, and g is made of the greatest solutions of
			// those parts. The solver of a group answers a solution of
			// the part that no other one lies strictly beyond, in the
			// product order (a lexicographic extreme, or the search
			// beyond the candidate), so it answers the greatest one when
			// there is one.
			//
			// The candidate is a path extreme that no other one lies
			// beyond, and g, when it exists, is that candidate. It is g
			// exactly when it bounds every solution. On a path with no
			// part empty, the part of each group is asked for a solution
			// the candidate does not bound in that group, unless the
			// candidate bounds the extreme of the path and the part is
			// its own only solution (each variable set to a constant) or
			// the group has no atom on the path; a path left undecided is
			// asked whole. Each question is asked once for each distinct
			// part, and none has a quantifier, so the cost grows with the
			// number of paths and groups, never exponentially. A solution
			// the candidate does not bound shows that no g exists, unless
			// a path left undecided might hold it.
			solver_options any = options;
			any.mode = solver_mode::general;
			any.asked_points.clear();
			any.one_group = false;
			// A formula normalized to F has no solution, and no path.
			if (tau::get(form).equals_F())
				return r.with_assert_check_error(code::unsat,
					messages::no_solution_found);
			trefs paths;
			if (tau::get(form).equals_T()) paths.push_back(form);
			else for (tref path : expression_paths<node>(form))
				paths.push_back(path);
			// union-find over the keys of types ("t" and the type id)
			// and of free captures ("c" and the name); the smaller key
			// is the root, so the groups do not depend on the order
			std::map<std::string, std::string> parent;
			std::map<std::string, size_t> type_of_key;
			auto root = [&](std::string k) {
				parent.try_emplace(k, k);
				while (parent.at(k) != k) {
					parent[k] = parent.at(parent.at(k));
					k = parent.at(k);
				}
				return k;
			};
			auto unite = [&](const std::string& a, const std::string& b) {
				const std::string ra = root(a), rb = root(b);
				if (ra < rb) parent[rb] = ra;
				else if (rb < ra) parent[ra] = rb;
			};
			auto type_key = [&](size_t t) {
				std::string k = "t" + std::to_string(t);
				type_of_key.emplace(k, t);
				root(k);
				return k;
			};
			// the types of the atoms that read each free capture
			std::map<std::string, std::set<size_t>> capture_types;
			auto clause_keys = [&](tref clause) {
				std::vector<std::string> keys;
				const size_t ct = find_ba_type<node>(clause);
				for (tref v : get_free_vars<node>(clause)) {
					if (!tau::get(v).is(tau::variable)) {
						keys.push_back("c" + variable_key<node>(v));
						if (ct && ct != untyped_type_id<node>())
							capture_types[keys.back()].insert(ct);
					}
					else if (const size_t t = find_ba_type<node>(v); t)
						keys.push_back(type_key(t));
				}
				if (ct) keys.push_back(type_key(ct));
				return keys;
			};
			struct path_clauses {
				tref path;
				// the clauses with the key of one of their types or
				// captures; a clause with none has no group
				std::vector<std::pair<tref, std::string>> clauses;
				bool untyped = false;
			};
			std::vector<path_clauses> split_paths;
			for (tref path : paths) {
				path_clauses pc{ path, {}, false };
				bool path_false = false;
				for (tref clause : get_cnf_wff_clauses<node>(path)) {
					if (tau::get(clause).equals_T()) continue;
					if (tau::get(clause).equals_F()) {
						path_false = true;
						break;
					}
					const auto keys = clause_keys(clause);
					if (keys.empty()) { pc.untyped = true; continue; }
					for (const auto& k : keys) unite(keys.front(), k);
					pc.clauses.emplace_back(clause, keys.front());
				}
				if (!path_false) split_paths.push_back(std::move(pc));
			}
			// the groups, in the order of their first coordinate
			struct group {
				std::string key;
				trefs coords;
				trefs asked;
			};
			std::vector<group> groups;
			auto group_of = [&](const std::string& k) -> group& {
				const std::string g = root(k);
				for (auto& gr : groups) if (gr.key == g) return gr;
				return groups.emplace_back(group{ g, {}, {} });
			};
			for (tref v : coords)
				group_of(type_key(find_ba_type<node>(v))).coords.push_back(v);
			for (const auto& pc : split_paths)
				for (const auto& [clause, k] : pc.clauses) group_of(k);
			// A point type is ordered by its own solver only: one that an
			// atom relates to another type has no order to answer in.
			{
				std::map<std::string, std::set<size_t>> group_types;
				for (const auto& [k, t] : type_of_key)
					group_types[root(k)].insert(t);
				for (const auto& [g, ts] : group_types)
					if (ts.size() > 1 && std::ranges::any_of(ts,
						[](size_t t) { return t && t != untyped_type_id<node>()
							&& pack_type_is_non_aba_omcat<node>(t); }))
					{
						// A free capture of the group that atoms of two types
						// read has no one type: the formula is ill-typed,
						// which the error says.
						std::string capture;
						for (const auto& [k, cts] : capture_types)
							if (cts.size() > 1 && root(k) == g) {
								capture = k.substr(1);
								break;
							}
						if (!capture.empty())
							return r.with_error(code::type_error,
								"a free capture is compared with values of "
								"two types, so it has no one type",
								{{label::value, capture}});
						return r.with_error(code::unsupported_operation,
							"--min and --max do not order a value of a "
							"point type that an atom relates to a value "
							"of another type",
							{{label::value, truncate_for_message(
								tau::get(form).to_str())}});
					}
			}
			for (auto& gr : groups) {
				std::set<std::string> asked;
				auto ask = [&](tref v) {
					if (root(type_key(find_ba_type<node>(v))) == gr.key
						&& asked.insert(variable_key<node>(v)).second)
						gr.asked.push_back(v);
				};
				for (tref v : options.asked_points) ask(v);
				for (tref v : coords) if (point_coordinate(v)) ask(v);
			}
			using failure = std::shared_ptr<result<solution<node>>>;
			enum class kind { value, empty, lacking, open };
			struct answer {
				kind k;
				solution<node> sol;
				failure why;
				// the part sets each of its variables to a constant
				bool fixed = false;
			};
			// A part that sets each of its variables to a constant, one
			// equation each, has that assignment as its only solution,
			// which is its extreme; with every point the group asks for
			// among them, it needs no solver.
			auto fixed_part = [&](const trefs& clauses, const trefs& asked)
				-> std::optional<solution<node>>
			{
				solution<node> a;
				std::set<std::string> seen;
				for (tref c : clauses) {
					const auto& w = tau::get(c);
					if (!w.is(tau::wff) || !w.child_is(tau::bf_eq))
						return std::nullopt;
					tref var = w[0].first(), val = w[0].second();
					if (!tau::get(var).child_is(tau::variable))
						std::swap(var, val);
					const auto& vt = tau::get(var);
					const auto& ct = tau::get(val);
					if (!vt.child_is(tau::variable) || !ct.is(tau::bf))
						return std::nullopt;
					const size_t t = find_ba_type<node>(var);
					if (!t || t == untyped_type_id<node>()
						|| is_tau_type<node>(t)) return std::nullopt;
					if (!ct.child_is(tau::bf_t) && !ct.child_is(tau::bf_f)
						&& !(ct.has_child() && ct[0].is_ba_constant()))
						return std::nullopt;
					if (pack_type_is_non_aba_omcat<node>(t)
						&& !is_point_term<node>(t, val)) return std::nullopt;
					if (!seen.insert(variable_key<node>(vt.first())).second)
						return std::nullopt;
					a.emplace(var, val);
				}
				for (tref v : asked)
					if (!seen.contains(variable_key<node>(v)))
						return std::nullopt;
				return a;
			};
			// the answer of each distinct part of a group
			std::map<std::pair<std::string, tref>, answer> part_answers;
			struct live_path {
				tref path;
				// the part of each group with atoms or points on it
				std::map<std::string, tref> parts;
				kind k;
				solution<node> cand;
				failure why;
			};
			std::vector<live_path> live;
			// the first path left undecided, and the first path whose
			// solutions have no extreme
			failure open, lacking;
			// a part of a path with solutions only gave up looking for
			// its extreme: then no answer below proves there is none
			bool gave_up = false;
			std::optional<solution<node>> best;
			auto keep = [&](const solution<node>& cand) -> result<void> {
				result<void> r;
				if (!best) { best = cand; return r.with_value(); }
				const solution<node>* lo = maximum ? &best.value() : &cand;
				const solution<node>* hi = maximum ? &cand : &best.value();
				TAU_TRY(bool lo_below, solution_below<node>(*lo, *hi,
					options.mode));
				if (!lo_below) return r.with_value();
				TAU_TRY(bool hi_below, solution_below<node>(*hi, *lo,
					options.mode));
				if (!hi_below) best = cand;
				return r.with_value();
			};
			for (auto& pc : split_paths) {
				live_path lp{ pc.path, {}, kind::value, {}, nullptr };
				if (pc.untyped) {
					// a clause with no type and no variable: the path is
					// asked whole below
					lp.k = kind::open;
					result<solution<node>> u;
					lp.why = std::make_shared<result<solution<node>>>(
						u.with_error(code::solver_error,
							"a clause of the path has no type, so its "
							"path is not decided",
							{{label::value, truncate_for_message(
								tau::get(pc.path).to_str())}}));
					if (!open) open = lp.why;
					live.push_back(std::move(lp));
					continue;
				}
				std::map<std::string, trefs> atoms;
				for (const auto& [clause, k] : pc.clauses)
					atoms[root(k)].push_back(clause);
				// A part with no solution empties the path, whatever
				// another part left undecided or without an extreme,
				// so every part is asked before the path counts as one
				// of those.
				bool empty = false;
				bool path_gave_up = false;
				failure path_open, path_lacking;
				for (const auto& gr : groups) {
					auto it = atoms.find(gr.key);
					// A group with no atom on this path: a value that is
					// no point takes the default of the mode (below),
					// and a point is unbounded.
					if (it == atoms.end() && gr.asked.empty()) continue;
					tref part = it == atoms.end() ? tau::_T()
						: tau::build_wff_and(it->second);
					lp.parts.emplace(gr.key, part);
					auto found = part_answers.find({ gr.key, part });
					if (found == part_answers.end()) {
						answer a{ kind::value, {}, nullptr, false };
						auto f = it == atoms.end()
							? std::optional<solution<node>>{}
							: fixed_part(it->second, gr.asked);
						if (f) a.sol = std::move(*f), a.fixed = true;
						else {
							solver_options one = options;
							one.asked_points = gr.asked;
							one.one_group = true;
							auto e = solve<node>(part, one);
							if (e.has_value()) a.sol = std::move(e).value();
							else if (report_fails_only_with(e.report(),
								code::unsat)) a.k = kind::empty;
							else {
								a.k = no_extreme_reason(e.report())
									? kind::lacking : kind::open;
								a.why = std::make_shared<
									result<solution<node>>>(std::move(e));
							}
						}
						found = part_answers.emplace(std::pair{ gr.key,
							part }, std::move(a)).first;
					}
					const answer& a = found->second;
					if (a.k == kind::empty) { empty = true; break; }
					if (a.k == kind::open && !path_open) path_open = a.why;
					if (a.k == kind::lacking && !path_lacking)
						path_lacking = a.why;
					if (a.k == kind::lacking
						&& !no_extreme_proven(a.why->report()))
							path_gave_up = true;
					if (a.k == kind::value)
						for (const auto& [var, value] : a.sol)
							lp.cand.insert_or_assign(var, value);
				}
				if (empty) continue;
				if (path_gave_up) gave_up = true;
				if (path_open) {
					lp.k = kind::open, lp.why = path_open;
					if (!open) open = path_open;
				} else if (path_lacking) {
					lp.k = kind::lacking, lp.why = path_lacking;
					if (!lacking) lacking = path_lacking;
				} else {
					TAU_TRY_VOID(keep(lp.cand));
				}
				live.push_back(std::move(lp));
			}
			// A proof that there is no extreme solution, worded as one
			// only when no part of a path with solutions gave up: a
			// part that gave up may hold the extreme.
			auto no_extreme = [&](const std::string& why) {
				return r.with_error(code::solver_error, std::string(maximum
					? (gave_up ? messages::no_maximum_found
						: messages::no_greatest_solution)
					: (gave_up ? messages::no_minimum_found
						: messages::no_least_solution)) + why);
			};
			if (!best) {
				if (open) return std::move(*open);
				if (lacking)
					return no_extreme(*no_extreme_reason(lacking->report()));
				return r.with_assert_check_error(code::unsat,
					messages::no_solution_found);
			}
			// A value the candidate leaves out takes the default of the
			// mode, as solution_below compares it.
			for (tref v : coords) {
				tref b = tau::get(tau::bf, v);
				if (best->contains(b) || point_coordinate(v)) continue;
				const size_t t = find_ba_type<node>(v);
				best->emplace(b, pack_order_end<node>(t, maximum));
			}
			// the bounds the candidate sets, by group and in all
			std::map<std::string, trefs> bounds;
			trefs all_bounds;
			for (const auto& [v, value] : *best) {
				tref bound = maximum ? tau::build_bf_lteq(v, value)
					: tau::build_bf_lteq(value, v);
				bounds[root(type_key(find_ba_type<node>(v)))]
					.push_back(bound);
				all_bounds.push_back(bound);
			}
			// whether a solution of f lies outside the bounds b:
			// 1 there is one, 0 there is none, -1 undecided (with why)
			std::map<tref, std::pair<int, failure>> rival_answers;
			auto rival = [&](tref f, const trefs& b)
				-> const std::pair<int, failure>&
			{
				tref q = tau::build_wff_and(f,
					tau::build_wff_neg(tau::build_wff_and(b)));
				if (auto it = rival_answers.find(q);
					it != rival_answers.end()) return it->second;
				auto s = solve<node>(q, any);
				std::pair<int, failure> a{ 1, nullptr };
				if (!s.has_value()) {
					if (report_fails_only_with(s.report(), code::unsat))
						a.first = 0;
					else a = { -1, std::make_shared<
						result<solution<node>>>(std::move(s)) };
				}
				return rival_answers.emplace(q, std::move(a))
					.first->second;
			};
			bool beyond = false;
			// the first question about a path known to have solutions
			// that was left undecided
			failure uncertain;
			for (const auto& lp : live) {
				if (beyond) break;
				if (lp.k == kind::open) continue;
				// When the candidate bounds the extreme of the path, a
				// value it leaves out taken at the default of the mode, it
				// bounds every solution of a part that is its own only
				// solution and of a group with no atom on the path. A
				// comparison that is not settled counts as not bounded,
				// and then every part is asked.
				bool bounded = false;
				if (lp.k == kind::value) {
					const solution<node>* lo = maximum ? &lp.cand
						: &best.value();
					const solution<node>* hi = maximum ? &best.value()
						: &lp.cand;
					TAU_TRY(bool below, solution_below<node>(*lo, *hi,
						options.mode));
					bounded = below;
				}
				for (const auto& gr : groups) {
					auto b = bounds.find(gr.key);
					if (b == bounds.end()) continue;
					auto p = lp.parts.find(gr.key);
					if (bounded && (p == lp.parts.end() || part_answers.at(
						{ gr.key, p->second }).fixed)) continue;
					const auto& [k, why] = rival(p == lp.parts.end()
						? tau::_T() : p->second, b->second);
					if (k == 1) { beyond = true; break; }
					if (k == -1 && !uncertain) uncertain = why;
				}
			}
			// A path left undecided is asked whole; one with no solution
			// beyond the candidate cannot hold another greatest one.
			failure still_open;
			for (const auto& lp : live) {
				if (lp.k != kind::open) continue;
				// one with a solution beyond might hold a greatest one
				// beyond that solution
				const auto& [k, why] = rival(lp.path, all_bounds);
				if (k == 1) beyond = true;
				if (k != 0 && !still_open) still_open = lp.why;
			}
			if (still_open) return std::move(*still_open);
			if (beyond) return no_extreme(maximum
				? ": a solution is not below the only candidate"
				: ": a solution is not above the only candidate");
			if (uncertain) return std::move(*uncertain);
			if (whole_extreme) *whole_extreme = true;
			return r.with_assert_check_value(std::move(*best));
		}
		// Over one type (or one group), the formula without the variables
		// it no longer has is solved, and they take the extreme value of
		// their type.
		if (!folded.empty()) {
			solver_options inner = options;
			std::set<std::string> gone;
			for (tref v : folded) gone.insert(variable_key<node>(v));
			std::erase_if(inner.asked_points, [&](tref v) {
				return gone.contains(variable_key<node>(v)); });
			TAU_TRY(auto sol, solve_paths<node>(form, inner, whole_extreme, order));
			return r.with_assert_check_value(with_folded(std::move(sol)));
		}
		if (type && !several_types && !free_vars.empty()
			&& pack_type_is_non_aba_omcat<node>(type)
			&& pack_type_solves_extreme<node>(type)) {
			TAU_TRY(auto whole, (pack_solve_extreme<node,
				solution<node>>(type, form, maximum, options.asked_points)));
			if (!whole) return r.with_assert_check_error(code::unsat,
				messages::no_solution_found);
			if (whole_extreme) *whole_extreme = true;
			return r.with_assert_check_value(std::move(*whole));
		}
	}
	if (tau::get(form).equals_T()) return r.with_value(solution<node>());

	// The extreme of one owner's whole formula holds over every path, which
	// comparing the extremes of its paths cannot give: they can be
	// incomparable while a solution of one path lies below that of another.
	if constexpr (pack_has_arithmetic_theory_v<node>) {
		const trefs free_vars = get_free_vars<node>(form);
		if (options.mode != solver_mode::general && !free_vars.empty()
			&& pack_can_solve<node>(form)
			&& std::ranges::all_of(free_vars, [](tref var) {
				return pack_type_solves_extreme<node>(
					find_ba_type<node>(var)); }))
		{
			auto whole = pack_solve_extreme<node, solution<node>>(
				find_ba_type<node>(free_vars[0]), form,
				options.mode == solver_mode::maximum, order);
			// A whole formula the theory solver does not decide (one it
			// does not read, a question it leaves open) leaves the path
			// search below, which certifies its own answer.
			if (whole.has_value()) {
				auto best = std::move(whole).value();
				if (best) return r.with_assert_check_value(std::move(*best));
			}
			LOG_DEBUG << "Owner has no extreme of the whole formula";
		}
	}
	std::optional<solution<node>> extreme;
	// `cand` replaces `extreme` only when strictly better, so the kept
	// solution has no strictly better one among those seen: any that was
	// better than it would also have been better than every solution it
	// replaced.
	auto keep_extreme = [&](solution<node>&& cand) -> result<void> {
		result<void> r;
		if (!extreme) { extreme = std::move(cand); return r.with_value(); }
		if (!order.empty()) {
			use_hooks_guard<node> hooks_on(true);
			for (tref v : order) {
				tref var = tau::get(tau::bf, v);
				tref a = solution_coordinate<node>(cand, var, options.mode);
				tref b = solution_coordinate<node>(*extreme, var, options.mode);
				if (tau::subtree_equals(a, b)) continue;
				TAU_TRY(tref equal, normalize_non_temp<node>(tau::build_bf_eq(a, b)));
				if (tau::get(equal).equals_T()) continue;
				tref comparison = options.mode == solver_mode::minimum
					? tau::build_bf_lt(a, b) : tau::build_bf_gt(a, b);
				TAU_TRY(tref better, normalize_non_temp<node>(comparison));
				if (tau::get(better).equals_T()) extreme = std::move(cand);
				else if (!tau::get(equal).equals_F() || !tau::get(better).equals_F())
					return r.with_error(code::solver_error, messages::bv_extreme_undecided);
				break;
			}
			return r.with_value();
		}
		const auto& [lo, hi] = options.mode == solver_mode::minimum
			? std::pair{ &cand, &extreme.value() }
			: std::pair{ &extreme.value(), &cand };
		TAU_TRY(bool lo_below, solution_below<node>(*lo, *hi, options.mode));
		if (!lo_below) return r.with_value();
		TAU_TRY(bool hi_below, solution_below<node>(*hi, *lo, options.mode));
		if (!hi_below) extreme = std::move(cand);
		return r.with_value();
	};
	// A path the point solver of a non-aba type cannot decide (a named
	// point) does not stop the search: another path may have a model.
	// Its error is the answer only when no path has one.
	std::optional<result<std::optional<solution<node>>>> undecided;
	auto _s = r.open("expression_paths");
	for (tref path : expression_paths<node>(form)) {
		// collect assignments, i.e. variable = expression
		// early to simplify solving

		// Find equations amounting to single variable assignments
		subtree_map<node, tref> var_assignments;
		subtree_map<node, subtree_set<node>> assignment_check;
		auto find_assigment = [&](tref n) {
			if (!is<node, tau::bf_eq>(n)) return true;
			// Do not extract variable assignments from an
			// arithmetic type due to possible quantification
			if (pack_type_has_arith_ops<node>(
					tau::get(n).get_ba_type()))
				return false;
			const tau& n_t = tau::get(n);
			// A variable of a non-ABA omega-categorical type is a
			// point: it takes another variable or a constant that
			// is one point, never a set. Any other equation stays
			// for the owner's point solver.
			const size_t type = find_ba_type<node>(n);
			auto assignable = [&](tref term) {
				return !pack_type_is_non_aba_omcat<node>(type)
					|| is_point_term<node>(type, term);
			};
			if (n_t[0].child_is(tau::variable)
				&& assignable(n_t.second()))
			{
				// First child is a single variable
				tref var = n_t.first();
				tref term = n_t.second();
				if (check_var_assignment<node>(
					assignment_check, var, term))
					normalize_and_add_assignment<node>(
						var_assignments, var, term);
			} else if (n_t[1].child_is(tau::variable)
				&& assignable(n_t.first()))
			{
				// Second child is a single variable
				tref var = n_t.second();
				tref term = n_t.first();
				if (check_var_assignment<node>(
					assignment_check, var, term))
					normalize_and_add_assignment<node>(
						var_assignments, var, term);
			}
			return false;
		};
		// Do not look into the scope of a quantifier: an equation there
		// holds only for the values of its bound variable, so reading it
		// off as an unconditional assignment is unsound, and substituting
		// a bound variable for a free one would capture it. The guard in
		// find_assigment cannot do this, since the type of the equation
		// node itself is never set.
		auto outside_quantifier = [](tref n) {
			return while_is_formula<node>(n)
				&& !is_child_quantifier<node>(n);
		};
		pre_order<node>(path).visit_unique(
			find_assigment, outside_quantifier, identity);
		// Replace found variables with chosen terms
		LOG_DEBUG << "Expression path: " << LOG_FM(path)
			<< ", variable assignments read off: "
			<< LOG_VAL(var_assignments);
		path = rewriter::replace(path, var_assignments);
		if (tau::get(path).equals_F()) {
			LOG_DEBUG << "Path is F under its assignments, skipped";
			continue;
		}

		// Partition all found atomic equations according to their type
		std::map<size_t, subtree_set<node>> type_partition;
		// the atoms of an ordered type as the path states them, before
		// the Boolean-algebra rewriting below
		std::map<size_t, subtree_set<node>> order_atoms;
		// per owning BA (pack position), the key of its arithmetic partition
		std::map<size_t, size_t> arith_partition_key;
		// Partition types
		bool path_false = false;
		for (tref conj : get_cnf_wff_clauses<node>(path)) {
			// If path is T, we skip in order to have empty type_partition
			if (tau::get(conj).equals_T()) continue;
			// Unwrap temporal quantifiers (always/sometimes) to reach the atomic equation
			{
				const auto& t = tau::get(conj);
				if (t.is(tau::wff) && t[0].is(tau::wff_always))
					conj = t[0].first();
				else if (t.is(tau::wff) && t[0].is(tau::wff_sometimes))
					conj = t[0].first();
			}
			if (tau::get(conj).equals_T()) continue;
			if (tau::get(conj).equals_F()) { path_false = true; break; }
			size_t type = find_ba_type<node>(conj);
			if (!is_atomic_fm<node>(conj) && !(pack_type_has_arith_ops<node>(type) && is_child_quantifier<node>(conj))) {
				// A ref surviving to this point matched no definition
				// (calls that COULD match were expanded upstream, and a
				// mismatched call is rejected by validate_rr_call_types)
				// -- an uninterpreted predicate is fine to normalize but
				// has no solutions to enumerate. Name it so the user
				// looks at the definition rather than at the solver.
				if (tref uref = tau::get(conj).find_top(
						is<node, tau::ref>); uref)
					return r.with_error(code::unsupported_operation,
						"cannot solve a clause containing an "
						"unresolved reference with no matching "
						"definition",
						{{label::value, truncate_for_message(TAU_TO_STR(uref))}});
				return r.with_error(code::unsupported_operation,
					"found a clause containing a non-equation "
					"term the solver cannot handle",
					{{label::value, truncate_for_message(TAU_TO_STR(path))}});
			}
			if (pack_type_is_non_aba_omcat<node>(type))
				order_atoms[type].insert(conj);
			if (!pack_type_has_arith_ops<node>(type)) {
				conj = norm_equation<node>(conj);
				conj = apply_all_xor_def<node>(conj);
			} else {
				// Every type of one BA goes into ONE partition: a cast
				// lets the same variable occur in atoms of two widths
				// (`((bv[16]) d:bv[8]) ... && d:bv[8] != 0`), and solving
				// those atoms separately assigned d twice, the second
				// value silently overwriting the first. The arithmetic
				// branch below regroups by type where it still matters
				// (lgrs), and hands the partition to its key's owner.
				// pack_type_has_arith_ops found the owner
				const auto owner = pack_owner_index<node>(type);
				DBG(assert(owner.has_value());)
				type = arith_partition_key.try_emplace(
					owner.value_or(0), type).first->second;
			}
			if (auto it = type_partition.find(type); it != type_partition.end()) {
				it->second.insert(conj);
			} else type_partition.emplace(type, subtree_set<node>{conj});
		}
		if (path_false) {
			LOG_DEBUG << "Path has a false conjunct, next path";
			continue;
		}
		bool skip = false;
		solution<node> clause_solution;
		for (auto& [type, conjs] : type_partition) {
			LOG_DEBUG << "Solving the atoms of type " << LOG_BA_TYPE(type)
				<< ": " << LOG_VAL(conjs);
			// The options for the solver depend on the equation type.
			// The variables asked for are the whole formula's: the atoms
			// of one type do not hold them all.
			solver_options op = options;
			op.asked_points.clear();
			TAU_TRY(tref type_tree, ba_types<node>::type_tree(type));
			op.type_id = get_ba_type_id<node>(type_tree);
			if (pack_type_has_arith_ops<node>(type_tree)) {
				// Read off every `var = constant` conjunct before choosing a
				// route, substituting it into the rest until nothing new is
				// read off: a normalized step formula is one such equation
				// per output, and the Boole expansion of the algebraic
				// route below is exponential in the variables it is handed
				// (GitHub #121). A conjunct that folds to F under the
				// substitution refutes the clause; one folding to T is done.
				subtree_map<node, tref> read_off;
				subtree_set<node> remaining;
				bool conflict = false;
				{
					subtree_set<node> pending = conjs;
					for (bool changed = true; changed && !conflict;) {
						changed = false;
						subtree_set<node> next;
						for (tref conj : pending) {
							tref c = read_off.empty() ? conj
								: rewriter::replace<node>(conj, read_off);
							const tau& tc = tau::get(c);
							if (tc.equals_T()) { changed = true; continue; }
							if (tc.equals_F()) { conflict = true; break; }
							if (tc.child_is(tau::bf_eq)) {
								const tau& eq = tc[0];
								tref l = eq[0].get(), r = eq[1].get();
								const bool lv = tau::get(l).child_is(tau::variable);
								const bool rv = tau::get(r).child_is(tau::variable);
								const bool lc = tau::get(l).first()
									&& tau::get(l)[0].is_ba_constant();
								const bool rc = tau::get(r).first()
									&& tau::get(r)[0].is_ba_constant();
								if ((lv && rc) || (rv && lc)) {
									read_off[lv ? l : r] = lv ? r : l;
									changed = true;
									continue;
								}
							}
							next.insert(c);
						}
						pending = std::move(next);
					}
					remaining = std::move(pending);
				}
				LOG_DEBUG << "Constants read off: " << LOG_VAL(read_off)
					<< ", atoms left: " << LOG_VAL(remaining);
				const bool theory_extreme =
					options.mode != solver_mode::general
					&& pack_type_solves_extreme<node>(type);
				if (conflict) {
					LOG_DEBUG << "An atom is F under the constants read "
						<< "off, the clause is refuted";
					skip = true;
				}
				else if (remaining.empty()) {
					for (const auto& [var, value] : read_off)
						clause_solution[var] = value;
				} else if (!theory_extreme
					&& conjs_only_pure_equality<node>(remaining)
					&& !lgrs_route_too_wide<node>(remaining)) {
					LOG_DEBUG << "Pure equalities, a ground zero per width";
					for (const auto& [var, value] : read_off)
						clause_solution[var] = value;
					// Without arithmetic (a cast counts as arithmetic) no variable
					// spans two widths, so each width is an independent Boolean
					// algebra: squeeze per width and find a ground zero.
					std::map<size_t, std::optional<equality>> squeezed_by_width;
					for (tref raw_eq : remaining) {
						tref conj = norm_equation<node>(raw_eq);
						conj = apply_all_xor_def<node>(conj);
						auto& squeezed = squeezed_by_width[find_ba_type<node>(raw_eq)];
						if (!squeezed.has_value()) {
							squeezed = conj;
						} else if (tau::get(squeezed.value()).equals_F()) {
							// two that contradict each other have
							// joined to F, which has no zero below
							continue;
						} else {
							tref l = tt(squeezed.value()) | tau::bf_eq | tau::bf | tt::ref;
							tref r_bf = tt(conj)           | tau::bf_eq | tau::bf | tt::ref;
							squeezed = build_bf_eq_0<node>((tau::get(l) | tau::get(r_bf)).get());
						}
					}
					DBG(assert(!squeezed_by_width.empty());)
					// A ground zero of each squeezed equality: lgrs'
					// reproductive solution still mentions the variables
					// it solves, so a caller could not commit it as a
					// model. solve_system answers the same way when a
					// system has no inequalities.
					// The route serves general mode only: a type that
					// solves extremes takes min and max to its theory.
					for (const auto& [_, squeezed] : squeezed_by_width) {
						DBG(assert(squeezed.has_value());)
						TAU_TRY(auto zero,
							find_solution<node>(squeezed.value()));
						if (zero.has_value()) {
							for (const auto& [var, value] : zero.value())
								clause_solution[var] = value;
						} else { // no zero; advisory, a later route may solve
							LOG_DEBUG << "Squeezed equality has no zero: "
								<< LOG_FM(squeezed.value());
							skip = true; break; }
					}
				} else if constexpr (pack_has_arithmetic_theory_v<node>) {
					LOG_DEBUG << "Arithmetic atoms, solved by the theory "
						<< "solver of the type";
					tref theory_form = tau::build_wff_and(remaining);
					auto theory_r = theory_extreme
						? (pack_solve_extreme<node, solution<node>>(type,
							theory_form,
							options.mode == solver_mode::maximum, order))
						: (pack_solve<node, solution<node>>(type,
							theory_form));
					// A path the theory solver could not decide (a
					// formula it does not read, a question it left
					// open) is no proof that the path has no model.
					// Another path may still have one, and the error is
					// the answer only when none has. In minimum and
					// maximum mode the candidate of the other paths is
					// no extreme yet: solve_form asks the whole formula,
					// this path included, for a solution beyond it, and
					// answers this error while that stays undecided.
					if (!theory_r.has_value()) {
						// The atoms it does read, alone, may already
						// have no model: dropping an atom only adds
						// models, so the path then has none.
						if (report_has_code(theory_r.report(),
							code::unsupported_operation)
							&& remaining.size() > 1)
						{
							trefs readable;
							for (tref atom : remaining)
								if (pack_solve<node, solution<node>>(
									type, atom).has_value())
									readable.push_back(atom);
							if (!readable.empty()
								&& readable.size() < remaining.size())
							{
								auto relaxed = pack_solve<node,
									solution<node>>(type,
									tau::build_wff_and(readable));
								if (relaxed.has_value()
									&& !relaxed.value())
								{
									LOG_DEBUG << "The atoms the theory "
										<< "solver reads have no model, "
										<< "the clause is refuted";
									skip = true; break;
								}
							}
						}
						if (!undecided)
							undecided.emplace(std::move(theory_r));
						skip = true; break;
					}
					auto theory_solution = std::move(theory_r).value();
					if (theory_solution.has_value()) {
						for (const auto& [var, value] : read_off)
							clause_solution[var] = value;
						for (const auto& [var, value]: theory_solution.value()) {
							clause_solution[var] = value;
						}
					} else {
						LOG_DEBUG << "Theory solver found no solution";
						skip = true; // theory part unsolved, skip this clause
					}
				} else skip = true;
			} else {
				op.splitter_one = node::ba::splitter_one(type_tree);
				// A variable of an ordered type that is no Boolean
				// algebra stands for one point of the order, so its
				// model comes from the owner's point solver, in every
				// mode: points have no least or greatest model. The
				// Boolean-algebra solve below answers with elements
				// (top, bot, intervals) that are no points, so it is
				// never asked.
				// A path the point solver cannot decide makes the
				// whole answer unknown.
				if (pack_type_is_non_aba_omcat<node>(type)) {
					auto points_r = omcat_solve_verified<node>(
						order_atoms[type], op);
					if (!points_r.has_value()) {
						if (!undecided)
							undecided.emplace(std::move(points_r));
						skip = true; break;
					}
					auto points = std::move(points_r).value();
					if (!points) {
						LOG_DEBUG << "Point solver found no model";
						skip = true; break;
					}
					for (const auto& [var, value]: points.value())
						clause_solution[var] = value;
				} else {
					// An order comparison no try of solve met
					// leaves this path undecided, as the point
					// solver may: another path can still answer.
					auto solution_r = solve<node>(conjs, op);
					if (!solution_r.has_value()) {
						if (!undecided)
							undecided.emplace(
								std::move(solution_r));
						skip = true; break;
					}
					auto solution = r.merge_take(
						std::move(solution_r)).value();
					if (solution) {
						for (const auto& [var, value]: solution.value()) {
							clause_solution[var] = value;
						}
					}
					else {
						LOG_DEBUG << "No solution for the atoms of type "
							<< LOG_BA_TYPE(type);
						skip = true; // if we cannot solve, skip this clause
					}
				}
			}
			if (skip) break;
		}
		if (skip) {
			LOG_DEBUG << "Path has no solution, next path";
			continue;
		}
		// Every type partition of the path is solved here: one whose
		// atoms hold without a variable has the empty solution.
		// Add variables defined by assignments to solution
		for (auto& [v, a] : var_assignments) {
			// Apply the found solutions
			const trefs fv_a = get_free_vars<node>(a);
			for (tref fv : fv_a) {
				fv = tau::get(tau::bf, fv);
				// Skip already solved variables
				if (clause_solution.contains(fv)) continue;
				const size_t fv_type = find_ba_type<node>(fv);
				if (pack_type_is_non_aba_omcat<node>(fv_type))
					if (tref pt = pack_zero_constant<node>(
						fv_type); pt)
					{
						clause_solution.emplace(fv, pt);
						continue;
					}
				if (options.mode != solver_mode::general)
					clause_solution.emplace(fv,
						pack_order_end<node>(fv_type,
							options.mode == maximum));
				else clause_solution.emplace(fv, tau::_1(
					find_ba_type<node>(fv)));
			}
			a = rewriter::replace<node>(a, clause_solution);
			TAU_TRY(a, bf_reduced_dnf<node>(a));
			clause_solution.emplace(v, a);
		}
		LOG_DEBUG << "Path solution, assigned variables added: "
			<< LOG_VAL(clause_solution);
		if (options.mode == solver_mode::general)
			return r.with_assert_check_value(
				std::move(clause_solution));
		TAU_TRY_VOID(keep_extreme(std::move(clause_solution)));
	}
	if (extreme) {
		LOG_DEBUG << "Extreme solution over all paths: "
			<< LOG_VAL(extreme.value());
		LOG_TRACE << "solve_form/extreme: " << LOG_VAL(extreme);
		return r.with_assert_check_value(std::move(extreme.value()));
	}
	std::optional<result<solution<node>>> found;
	if (options.mode != solver_mode::general) {
		LOG_DEBUG << "No extreme solution, is there any solution at all";
		solver_options any = options;
		any.mode = solver_mode::general;
		found.emplace(solve_paths<node>(form, any));
	}
	return answer_without_candidate<node>(r, options.mode, std::move(found),
		std::move(undecided));
}

/**
 * @brief The formula that holds of the solutions of @p form strictly beyond
 * @p cand: every variable at least (maximum) or at most (minimum) its value
 * in @p cand, in the order of its type, and one of them different. A
 * variable @p cand leaves out takes the value of the mode: the greatest of
 * its type in maximum mode, the least in minimum mode. Null when @p form has no free variable.
 *
 * A free capture is no variable of the answer, and is left free: bounding
 * it by a value of the candidate (the default of the mode) would hide a
 * solution beyond the candidate in its variables that needs another value
 * of the capture, as x = 11 with $a = 12 in
 * `(x:bv[4] > {10}:bv[4] && x < $a) || x = {12}:bv[4]`, below x = 12.
 */
template <NodeType node>
tref beyond_solution(tref form, const solution<node>& cand, solver_mode mode) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (const auto& [v, m] : cand)
		if (tau::get(v).child_is(tau::variable)) values.emplace(v, m);
	for (tref fv : get_free_vars<node>(form)) {
		if (!tau::get(fv).is(tau::variable)) continue;
		tref v = tau::get(tau::bf, fv);
		if (values.contains(v)) continue;
		const size_t type = find_ba_type<node>(v);
		values.emplace(v, pack_order_end<node>(type,
			mode == solver_mode::maximum));
	}
	if (values.empty()) return nullptr;
	trefs bounds, differs;
	for (const auto& [v, m] : values) {
		bounds.push_back(mode == solver_mode::maximum
			? tau::build_bf_gteq(v, m) : tau::build_bf_lteq(v, m));
		differs.push_back(tau::build_bf_neq(v, m));
	}
	return tau::build_wff_and(tau::build_wff_and(bounds),
		tau::build_wff_or(differs));
}

// entry point for the solver: the solutions path by path (solve_paths),
// and in minimum and maximum mode a check of the candidate against the
// whole formula. Comparing the paths' own extremes misses a path whose
// solutions have no extreme, and the other extremes of a path, so while
// the formula has a solution strictly beyond the candidate, the candidate
// moves to the extreme of those solutions. A formula whose solutions beyond
// the candidate have no extreme has no extreme found (code::solver_error).
//
// The search has no round cap: it ends because the candidates are drawn
// from a finite set and each one lies strictly beyond the one before, in
// the relevant order, so none repeats. A candidate takes its
// values from the extreme mode of solve_paths only. A Boolean-algebra
// value comes from find_extreme_solution, a constant an atom reads off, a
// path assignment or the 0 or 1 of a variable left free: 0, 1 and Boolean
// operations over the constants of the formula, even in an infinite
// algebra, so a value of the finite subalgebra those constants generate.
// The general-mode check beyond the candidate may split a value, but its
// witness never becomes a candidate. A bitvector has finitely many values.
// The extreme of a point type (qlt) is a constant of the formula. Narrowing
// by `beyond` adds only constants of the candidate, which are in that set
// already, so the set stays the one of the formula given.
//
// An extreme solve_paths took of the whole formula over a point type (qlt)
// is not checked. It is least or greatest in the order of tuples of the
// variables, so no solution lies strictly beyond it in the order of each
// variable either, which is all the check asks; and the check is a question
// the point solver may leave undecided (an atom it does not read). A named point is one of the variables by then (type
// inference, constants_as_symbols): `solve --min ({c}:qlt <= x:qlt)` has no
// minimum, since c has no least value.
//
// A check beyond the candidate that gave up on a value for its size, or
// built one that failed its own check, leaves open whether a solution lies
// beyond it: its code::unsat goes back, and solve answers it with the
// budget message or the internal error of that value.
template <NodeType node>
result<solution<node>> solve_plain_form(tref form, solver_options options) {
	using tau = tree<node>;
	bool whole_extreme = false;
	const trefs order = arithmetic_extreme_order<node>(form, options);
	auto first = solve_paths<node>(form, options, &whole_extreme, order);
	if (options.mode == solver_mode::general || !first.has_value()
		|| whole_extreme)
		return first;
	result<solution<node>> r;
	solution<node> cand = first.value();
	r.merge(std::move(first));
	solver_options any = options;
	any.mode = solver_mode::general;
	auto beyond_in_order = [&](const solution<node>& s) {
		tref beyond = tau::_F();
		for (auto it = order.rbegin(); it != order.rend(); ++it) {
			tref var = tau::get(tau::bf, *it);
			tref value = solution_coordinate<node>(s, var, options.mode);
			tref better = options.mode == solver_mode::minimum
				? tau::build_bf_lt(var, value) : tau::build_bf_gt(var, value);
			beyond = tau::build_wff_or(better, tau::build_wff_and(
				tau::build_bf_eq(var, value), beyond));
		}
		return beyond;
	};
	for (;;) {
		tref beyond = order.empty() ? beyond_solution<node>(form, cand, options.mode)
			: beyond_in_order(cand);
		if (!beyond) return r.with_value(std::move(cand));
		tref narrowed = tau::build_wff_and(form, beyond);
		const size_t unbuilt = unbuilt_value_hits;
		auto above = solve_paths<node>(narrowed, any);
		if (!above.has_value()) {
			// a value beyond built that failed its own check leaves a
			// solution beyond possible
			const bool gave_up = unbuilt_value_hits != unbuilt;
			if (gave_up) LOG_DEBUG << "A value beyond the candidate "
				"failed its own check, the candidate is not known to be "
				"extreme: " << LOG_VAL(cand);
			if (gave_up || !report_has_code(above.report(), code::unsat)) {
				r.merge(std::move(above));
				return r;
			}
			LOG_DEBUG << "No solution beyond the candidate, it is extreme: "
				<< LOG_VAL(cand);
			return r.with_value(std::move(cand));
		}
		LOG_DEBUG << "A solution lies beyond the candidate: "
			<< LOG_VAL(above.value());
		auto next = solve_paths<node>(narrowed, options, nullptr, order);
		if (!next.has_value()) {
			r.merge(std::move(next));
			return r;
		}
		cand = std::move(next.value());
	}
}

// ------------------------------------------------------------
// result-based API
// ------------------------------------------------------------

// A free capture in a comparison stands for one value throughout the
// formula. It is existentially quantified, never a coordinate of a solution.
// Give each such name a variable that cannot be written as a variable in
// the source. Type inference then connects even an untyped equality such
// as `$a = $b` to the typed comparisons on either side of it.
template <NodeType node>
result<tref> type_solve_captures(tref form, trefs& vars,
	std::optional<size_t> default_type = {})
{
	using tau = tree<node>;
	result<tref> r;
	if (!form) return r.with_value(form);
	std::map<std::string, tref> free;
	for (tref v : get_free_vars<node>(form))
		if (tau::get(v).is(tau::capture))
			free.emplace(tau::get(v).to_str(), v);
	if (free.empty()) return r.with_value(form);
	// Rename bound occurrences before replacing free ones. A capture
	// may occur in both roles, even in the same conjunction.
	use_hooks_guard<node> hooks_off(false);
	form = canonize_quantifier_ids<node>(form);

	// Bitvector terms can contain casts between widths. Only a capture
	// that is a whole side of a comparison inherits its width. Keep the
	// existing path solver for a capture inside such a term or compared
	// at several widths, where an independent path can still succeed.
	std::map<std::string, std::set<size_t>> types;
	std::set<std::string> nested_bv;
	for (tref atom : tau::get(form).select_all([](tref n) {
		return is_atomic_fm<node>(n); }))
	{
		const size_t t = find_ba_type<node>(atom);
		const auto& cmp = tau::get(atom)[0];
		for (tref side : { cmp.first(), cmp.second() }) {
			const auto& s = tau::get(side);
			for (tref c : s.select_all(is<node, tau::capture>)) {
				const auto name = tau::get(c).to_str();
				if (!free.contains(name)) continue;
				auto& ts = types[name];
				if (!t || t == untyped_type_id<node>()) continue;
				ts.insert(t);
				if (pack_type_has_arith_ops<node>(t)
					&& !s.child_is(tau::capture))
					nested_bv.insert(name);
			}
		}
	}
	subtree_map<node, tref> changes;
	std::set<std::string> names;
	for (const auto& [name, ts] : types) {
		if (ts.size() > 1) {
			if (std::ranges::all_of(ts, [](size_t t) {
				return pack_type_has_arith_ops<node>(t); })) continue;
			return r.with_error(code::type_error,
				"a free capture is compared with values of two types, "
				"so it has no one type", {{label::value, name}});
		}
		if (nested_bv.contains(name)) continue;
		names.insert(name);
		changes.emplace(free.at(name), build_variable<node>(
			name, ts.empty() ? untyped_type_id<node>() : *ts.begin()));
	}
	if (changes.empty()) return r.with_value(form);
	auto& defs = definitions<node>::instance();
	tref typed = rewriter::replace<node>(form, changes);
	// First propagate constraints in both directions. In `$a = 0 &&
	// $a = $b && x:sbf = $b`, defaulting the first 0 before reaching
	// the last equality would give it type tau.
	for (bool defaults : { false, true }) {
		typed = infer_ba_types<node>(typed, defs.get_global_scope(),
			defs.get_definition_heads(), { .use_defaults = defaults,
				.default_type = default_type, .diagnostics = &r.report() }).first;
		if (!typed) return r.with_error(code::type_error,
			"the free captures have no consistent type");
	}
	for (tref v : get_free_vars<node>(typed))
		if (tau::get(v).is(tau::variable)
			&& names.contains(variable_key<node>(v)))
			vars.push_back(v);
	return r.with_value(typed);
}

template <NodeType node>
result<tref> bind_solve_captures(tref form) {
	using tau = tree<node>;
	result<tref> r;
	trefs vars;
	TAU_TRY(tref replaced, type_solve_captures<node>(form, vars));
	if (vars.empty()) return r.with_value(form);
	// ex v (A && B) is A && ex v B when A does not read v: only
	// the conjuncts that read a bound capture are quantified, in
	// groups that share one, so the conjuncts that read none stay
	// conjuncts of the formula (the solver splits a conjunction
	// into parts that share no variable).
	const trefs conjs = get_cnf_wff_clauses<node>(replaced);
	std::vector<size_t> parent(vars.size());
	for (size_t i = 0; i < parent.size(); ++i) parent[i] = i;
	auto root = [&](size_t i) {
		while (parent[i] != i) i = parent[i] = parent[parent[i]];
		return i;
	};
	std::vector<std::vector<size_t>> reads(conjs.size());
	for (size_t c = 0; c < conjs.size(); ++c) {
		for (size_t i = 0; i < vars.size(); ++i)
			if (tau::get(conjs[c]).find_top([&](tref n) {
				return n == vars[i]; }))
				reads[c].push_back(i);
		for (size_t i : reads[c]) {
			const size_t a = root(reads[c].front()), b = root(i);
			if (a < b) parent[b] = a; else parent[a] = b;
		}
	}
	// each group in the place of its first conjunct
	std::map<size_t, trefs> body;
	for (size_t c = 0; c < conjs.size(); ++c)
		if (!reads[c].empty())
			body[root(reads[c].front())].push_back(conjs[c]);
	trefs out;
	std::set<size_t> placed;
	for (size_t c = 0; c < conjs.size(); ++c) {
		if (reads[c].empty()) { out.push_back(conjs[c]); continue; }
		const size_t g = root(reads[c].front());
		if (!placed.insert(g).second) continue;
		trefs group_vars;
		for (size_t i = 0; i < vars.size(); ++i)
			if (root(i) == g) group_vars.push_back(vars[i]);
		out.push_back(build_wff_ex_many<node>(group_vars,
			tau::build_wff_and(body.at(g))));
	}
	return r.with_value(tau::build_wff_and(out));
}

/** @internal @copydoc solve(tref, solver_options) @endinternal */
// The conjuncts of @p form in groups that share no variable, in the order
// of their first conjunct; empty when there are fewer than two groups or
// when a conjunct may relate to another beyond its free variables: a
// stream or a temporal operator (the steps link them), a constant of type
// tau (an uninterpreted constant inside it is one value everywhere), or a
// constant of a point type (a named point is one value everywhere).
// @p form with each free capture bound by an ex, as a variable named as the
// capture (a name no variable written can have) of the type of the
// comparisons that read it, tau when they leave it untyped. A free capture
// is no variable of the answer (beyond_solution): a solution holds of
// @p form when some values of its free captures make it hold. A capture
// read by comparisons of two types stays free.
template <NodeType node>
tref close_free_captures(tref form) {
	using tau = tree<node>;
	if (!form) return form;
	std::map<std::string, std::set<size_t>> types;
	for (tref atom : tau::get(form).select_all([](tref n) {
		return is_atomic_fm<node>(n); }))
	{
		size_t t = find_ba_type<node>(atom);
		if (!t || t == untyped_type_id<node>())
			t = tau_type_id<node>();
		for (tref c : tau::get(atom).select_all(is<node, tau::capture>))
			types[tau::get(c).to_str()].insert(t);
	}
	subtree_map<node, tref> changes;
	trefs vars;
	for (tref v : get_free_vars<node>(form)) {
		if (!tau::get(v).is(tau::capture)) continue;
		auto it = types.find(tau::get(v).to_str());
		if (it == types.end() || it->second.size() != 1) continue;
		tref var = build_variable<node>(it->first, *it->second.begin());
		vars.push_back(var);
		changes.emplace(v, var);
	}
	if (vars.empty()) return form;
	return tau::build_wff_ex_many(vars,
		rewriter::replace<node>(form, changes));
}

template <NodeType node>
static std::vector<trefs> independent_conjuncts(tref form) {
	using tau = tree<node>;
	trefs conjs = get_cnf_wff_clauses<node>(form);
	if (conjs.size() < 2) return {};
	auto links_otherwise = [](tref n) {
		const auto& t = tau::get(n);
		return is_io_var<node>(n) || is_temporal_quantifier<node>(n)
			|| (t.is_ba_constant() && (is_spec_type<node>(t.get_ba_type())
				|| pack_type_is_non_aba_omcat<node>(t.get_ba_type())));
	};
	std::vector<size_t> parent(conjs.size());
	for (size_t i = 0; i < parent.size(); ++i) parent[i] = i;
	auto root = [&](size_t i) {
		while (parent[i] != i) i = parent[i] = parent[parent[i]];
		return i;
	};
	std::map<std::string, size_t> first_of;
	for (size_t i = 0; i < conjs.size(); ++i) {
		if (tau::get(conjs[i]).find_top(links_otherwise)) return {};
		for (tref v : get_free_vars<node>(conjs[i])) {
			auto [it, fresh] = first_of.emplace(variable_key<node>(v), i);
			if (fresh) continue;
			const size_t a = root(i), b = root(it->second);
			// the smaller index stays the root: groups keep the order
			// of their first conjunct
			if (a < b) parent[b] = a; else parent[a] = b;
		}
	}
	std::vector<trefs> groups;
	std::map<size_t, size_t> group_of;
	for (size_t i = 0; i < conjs.size(); ++i) {
		auto [it, fresh] = group_of.emplace(root(i), groups.size());
		if (fresh) groups.emplace_back();
		groups[it->second].push_back(conjs[i]);
	}
	if (groups.size() < 2) return {};
	return groups;
}

// solve_form of @p form, in general mode a group of independent conjuncts
// at a time. The solutions of a conjunction of formulas that share no
// variable are the unions of a solution of each, so a model is a model of
// each group. Solving the groups apart keeps the cost of each group to its
// own alternatives, where the paths of the whole are the product of
// theirs. Minimum and maximum mode keep the formula whole: they answer for
// the variables as written, which a group may have lost to a fold.
//
// @p decided is set when a group has no solution without having given up on
// a value for its size or built one that failed its check: then the answer
// is no solution, whatever another group gave up on.
template <NodeType node>
static result<solution<node>> solve_groups(tref form,
	const solver_options& options, bool& decided)
{
	if (options.mode != solver_mode::general)
		return solve_form<node>(form, options);
	const auto groups = independent_conjuncts<node>(form);
	if (groups.empty()) return solve_form<node>(form, options);
	std::vector<std::set<std::string>> keys(groups.size());
	for (size_t g = 0; g < groups.size(); ++g)
		for (tref c : groups[g])
			for (tref v : get_free_vars<node>(c))
				keys[g].insert(variable_key<node>(v));
	std::vector<trefs> asked(groups.size());
	for (tref v : options.asked_points) {
		const std::string k = variable_key<node>(v);
		size_t g = 0;
		while (g < groups.size() && !keys[g].contains(k)) ++g;
		if (g == groups.size()) return solve_form<node>(form, options);
		asked[g].push_back(v);
	}
	LOG_DEBUG << "Solving " << groups.size() << " groups of conjuncts that "
		<< "share no variable, one at a time";
	// Every group is solved: one with no solution answers for the whole,
	// whichever group left another undecided.
	solution<node> all;
	std::optional<result<solution<node>>> failed;
	for (size_t g = 0; g < groups.size(); ++g) {
		solver_options part = options;
		part.asked_points = asked[g];
		const size_t unbuilt = unbuilt_value_hits;
		auto r = solve_form<node>(
			tree<node>::build_wff_and(groups[g]), part);
		if (r.has_value()) {
			for (auto& [var, value] : r.value()) all[var] = value;
			continue;
		}
		// A group that built a value that failed its check does not know
		// that it has no solution: solve answers it with the internal
		// error, unless another group has no solution.
		if (report_fails_only_with(r.report(), code::unsat)
			&& unbuilt_value_hits == unbuilt)
		{
			decided = true;
			return r;
		}
		if (!failed) failed.emplace(std::move(r));
	}
	if (failed) return std::move(*failed);
	result<solution<node>> r;
	return r.with_value(std::move(all));
}

template <NodeType node>
result<solution<node>> solve(tref form, solver_options options) {
	if (options.mode != solver_mode::general && form) {
		trefs asked = get_free_vars<node>(form);
		asked.insert(asked.end(), options.asked_points.begin(),
			options.asked_points.end());
		for (tref v : asked) {
			const size_t type = find_ba_type<node>(v);
			if (!pack_type_is_equality_only<node>(type)) continue;
			result<solution<node>> refused;
			return refused.with_error(code::unsupported_operation,
				messages::no_order_no_extreme, {
				{ label::value, truncate_for_message(TAU_TO_STR(v)) },
				{ label::type_name, ba_types<node>::name_or_invalid(type) }});
		}
	}
	const size_t unbuilt = unbuilt_value_hits;
	bool decided = false;
	auto r = solve_groups<node>(form, options, decided);
	if (r.has_value() || decided || !report_has_code(r.report(), code::unsat))
		return r;
	if (unbuilt_value_hits == unbuilt) return r;
	// a value the solver built failed its check: a defect of the solver,
	// not an undecided system. The unsat verdict of r is left out, or a
	// caller would still read it as no solution.
	result<solution<node>> out;
	return out.with_error(code::internal_error,
		messages::built_value_failed_its_check);
}

/** @internal @copydoc solve(const trefs&, solver_options) @endinternal */
template <NodeType node>
result<solution<node>> solve(const trefs& forms, solver_options options) {
	result<solution<node>> r;
	using tau = tree<node>;
	if (forms.empty()) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	return solve<node>(tau::build_wff_and(forms), options);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SOLVER_TMPL_H__
