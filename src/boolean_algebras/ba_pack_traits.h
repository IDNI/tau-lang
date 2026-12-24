// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ba_pack_traits.h
 * @brief Traits about a BA pack as a whole, asked without naming a BA.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_PACK_TRAITS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_PACK_TRAITS_H__

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "boolean_algebras/ba_descriptor.h"
#include "option_codecs.h"
#include "utility/tree_types.h"

namespace idni::tau_lang {

/**
 * @brief `true` for the wrapper BA that embeds a whole Tau spec.
 *
 * The primary sits in core so generic dispatch can ask without including the
 * tau plugin; the tau plugin specializes it for `tau_ba<BAs...>`.
 */
template <typename T>
struct is_tau_ba : std::false_type {};

/** @brief Shorthand for `is_tau_ba<T>::value`. */
template <typename T>
inline constexpr bool is_tau_ba_v = is_tau_ba<T>::value;

/** @brief `true` when some BA of @p Node's pack is the wrapper. */
template <typename Node>
inline constexpr bool pack_has_tau_ba_v =
	[]<std::size_t... Is>(std::index_sequence<Is...>) {
		return (is_tau_ba_v<std::tuple_element_t<Is,
			typename Node::bas_tuple>> || ...);
	}(std::make_index_sequence<std::tuple_size_v<typename Node::bas_tuple>>{});

/**
 * @brief `true` when @p BA brings arithmetic terms and its own decision
 *        procedure: exactly the two capabilities the arithmetic pipeline
 *        (predicate blasting, the arithmetic skip, the theory solver)
 *        dispatches on, so the gate and the dispatch cannot disagree.
 */
template <typename Node, typename BA>
inline constexpr bool ba_has_arithmetic_theory_v =
	ba_arith_ops_v<Node, BA> && ba_has_solve<Node, BA>;

/** @internal @brief Fold of @ref ba_has_arithmetic_theory_v over a pack. */
template <typename Node, std::size_t... Is>
constexpr bool pack_has_arithmetic_theory_impl(std::index_sequence<Is...>) {
	using pack = typename Node::bas_tuple;
	return (ba_has_arithmetic_theory_v<Node, std::tuple_element_t<Is, pack>>
		|| ...);
}

/** @brief `true` when any BA of @p Node's pack has an arithmetic theory. */
template <typename Node>
inline constexpr bool pack_has_arithmetic_theory_v =
	pack_has_arithmetic_theory_impl<Node>(
		std::make_index_sequence<
			std::tuple_size_v<typename Node::bas_tuple>>{});

/** @internal @brief Fold of @ref ba_has_ground_decision over a pack. */
template <typename Node, std::size_t... Is>
constexpr bool pack_has_ground_decision_impl(std::index_sequence<Is...>) {
	using pack = typename Node::bas_tuple;
	return (ba_has_ground_decision<Node, std::tuple_element_t<Is, pack>>
		|| ...);
}

/** @brief `true` when any BA of @p Node's pack declares a ground decision. */
template <typename Node>
inline constexpr bool pack_has_ground_decision_v =
	pack_has_ground_decision_impl<Node>(
		std::make_index_sequence<
			std::tuple_size_v<typename Node::bas_tuple>>{});

/**
 * @brief Result of @p probe on the first BA of @p Node's pack that returns one.
 *
 * @p probe is invoked as `probe.template operator()<BA>()` for each BA in pack
 * order and must return a `std::optional`; the first engaged result wins.
 * @return The first engaged result, or nullopt when no BA's probe answers.
 */
template <typename Node, typename Probe>
auto pack_first_owner(Probe&& probe) {
	using pack = typename Node::bas_tuple;
	return [&]<std::size_t... Is>(std::index_sequence<Is...>) {
		using result_t = decltype(probe.template operator()<
			std::tuple_element_t<0, pack>>());
		result_t out = std::nullopt;
		(void)((out = probe.template operator()<
			std::tuple_element_t<Is, pack>>(), out.has_value())
				|| ...);
		return out;
	}(std::make_index_sequence<std::tuple_size_v<pack>>{});
}

/**
 * @brief Invoke @p visit.template operator()<BA>() for every BA in @p Node's
 *        pack, in pack order.
 *
 * For a fold that must see every BA rather than stop at the first hit --
 * accumulating into a variable @p visit captures by reference, or applying a
 * per-BA side effect. Pack order is also evaluation order: the fold expression
 * sequences left to right, so a visitor threading state from one BA into the
 * next (as @ref pack_preprocess does) sees each step's result in turn.
 */
template <typename Node, typename Visit>
constexpr void pack_visit_all(Visit&& visit) {
	using pack = typename Node::bas_tuple;
	[&]<std::size_t... Is>(std::index_sequence<Is...>) {
		(visit.template operator()<std::tuple_element_t<Is, pack>>(), ...);
	}(std::make_index_sequence<std::tuple_size_v<pack>>{});
}

/**
 * @brief Apply @p f to the first BA of @p Node's pack that owns @p ba_type.
 *
 * @p f is invoked as `f.template operator()<BA>()` and returns a
 * `std::optional`; the fold stops at the owner whether or not its result is
 * engaged, and answers nullopt when no BA owns the type -- the ordinary
 * "type nothing in the pack owns" outcome, which the null id shares. A BA
 * lacking the capability the caller wants is skipped by the caller's own
 * `if constexpr`, so the fold never instantiates a member for a BA without
 * it.
 * @param ba_type Type id to resolve; 0 (the null id) owns nothing.
 * @param f The per-BA callable, invoked for the owner only.
 * @return The owner's result, or nullopt when no BA owns @p ba_type.
 */
template <typename Node, typename F>
auto pack_owner_apply(size_t ba_type, F&& f) {
	using pack = typename Node::bas_tuple;
	using result_t = decltype(f.template operator()<
		std::tuple_element_t<0, pack>>());
	result_t out = std::nullopt;
	if (!ba_type) return out;
	[&]<std::size_t... Is>(std::index_sequence<Is...>) {
		bool done = false;
		// A lambda called inside the fold pattern crashes clang 17 and 19.
		auto step = [&]<std::size_t I>() {
			using BA = std::tuple_element_t<I, pack>;
			if (done) return;
			if constexpr (ba_has_descriptor_v<Node, BA>)
				if (ba_descriptor<BA, Node>::owns_type(ba_type)) {
					done = true;
					out = f.template operator()<BA>();
				}
		};
		(step.template operator()<Is>(), ...);
	}(std::make_index_sequence<std::tuple_size_v<pack>>{});
	return out;
}

/**
 * @brief Position in @p Node's pack of the BA owning @p ba_type, or nullopt
 *        when no BA owns it.
 *
 * Two type ids answer the same position exactly when one BA owns both (every
 * width of a parameterised family), which is how a caller groups the atoms
 * one BA's solver must see together.
 */
template <typename Node>
std::optional<size_t> pack_owner_index(size_t ba_type) {
	using pack = typename Node::bas_tuple;
	std::optional<size_t> out;
	if (!ba_type) return out;
	[&]<std::size_t... Is>(std::index_sequence<Is...>) {
		// A lambda called inside the fold pattern crashes clang 17 and 19.
		auto step = [&]<std::size_t I>() {
			using BA = std::tuple_element_t<I, pack>;
			if (out) return;
			if constexpr (ba_has_descriptor_v<Node, BA>)
				if (ba_descriptor<BA, Node>::owns_type(ba_type)) out = I;
		};
		(step.template operator()<Is>(), ...);
	}(std::make_index_sequence<std::tuple_size_v<pack>>{});
	return out;
}

/**
 * @brief Solve @p form, whose atoms are of the type @p ba_type, with the
 *        solver of the BA owning that type.
 *
 * The value is nullopt when no BA owns @p ba_type, when its owner declares
 * no `solve`, or when the owner's solver finds no solution: the caller
 * treats all three as "not solved here". An error is the owner's report of
 * why it could not try, never "no solution". @p Solution is the caller's
 * solution type, so these traits need no solver header; the value of the
 * owner's answer must convert to `std::optional<Solution>`.
 * @param ba_type Type id of the atoms of @p form.
 * @param form The formula to solve, passed to the owner's `solve`.
 */
template <typename Node, typename Solution, typename Form>
result<std::optional<Solution>> pack_solve(size_t ba_type, Form form) {
	using answer_t = result<std::optional<Solution>>;
	auto out = pack_owner_apply<Node>(ba_type,
		[&]<typename BA>() -> std::optional<answer_t> {
			if constexpr (ba_has_solve<Node, BA>) {
				using owner_t = typename decltype(
					ba_descriptor<BA, Node>::solve(form))::value_type;
				static_assert(std::is_convertible_v<owner_t,
						std::optional<Solution>>,
					"pack_solve: the owner's solve() answer does not "
					"convert to the caller's solution type");
				return ba_descriptor<BA, Node>::solve(form).transform(
					[](owner_t&& v) -> std::optional<Solution> {
						return std::move(v); });
			}
			return std::nullopt;
		});
	if (!out) return answer_t{ std::optional<Solution>{} };
	return std::move(*out);
}

/** @brief `true` when the BA owning @p ba_type has an arithmetic theory
 * (@ref ba_has_arithmetic_theory_v): its terms have arithmetic and its own
 * `solve` decides them, so @ref pack_solve's nullopt is its "no solution". */
template <typename Node>
bool pack_type_has_arithmetic_theory(size_t ba_type) {
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_arithmetic_theory_v<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::owns_type(ba_type);
	});
	return out;
}

/** @brief `true` when the BA owning @p ba_type declares `solve_extreme`. */
template <typename Node>
bool pack_type_solves_extreme(size_t ba_type) {
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_solve_extreme<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::owns_type(ba_type);
	});
	return out;
}

/// @brief @p BA gives a hint for a decision left open over a formula:
/// `tau_undecided_hint(const BA*, const Node*, tref)`, found by
/// argument-dependent lookup. A named concept, since AGENTS.md keeps a
/// requires-expression out of a per-element lambda (gcc 13 crashes on it).
template <typename Node, typename BA>
concept ba_has_undecided_hint = requires(const BA* ba, const Node* n, tref f) {
	tau_undecided_hint(ba, n, f); };

/**
 * @brief What to try when a decision over @p fm was left open: the hint of
 * the first type of the pack that has one for @p fm, else empty.
 *
 * A type gives its hint with a function `tau_undecided_hint(const BA*,
 * const Node*, tref)`, found by argument-dependent lookup (no type of the pack
 * gives one now).
 */
template <typename Node>
std::string pack_undecided_hint(tref fm) {
	std::string out;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_undecided_hint<Node, BA>)
			if (out.empty()) out = tau_undecided_hint(
				static_cast<const BA*>(nullptr),
				static_cast<const Node*>(nullptr), fm);
	});
	return out;
}

/// @brief @p BA gives the extreme of several variables in an order of
/// tuples: `tau_solve_extreme_in_order(const BA*, const Node*, form,
/// maximum, order)`, found by argument-dependent lookup. A named concept,
/// for the reason of ba_has_undecided_hint.
template <typename Node, typename BA, typename Form>
concept ba_has_solve_extreme_in_order = requires(const BA* ba,
	const Node* n, Form f, bool m, const trefs& o) {
	tau_solve_extreme_in_order(ba, n, f, m, o); };

/**
 * @brief Asks the owner of @p ba_type for a greatest or a least model of
 * @p form, with the answers of @ref pack_solve.
 * @param ba_type Type id of the atoms of @p form.
 * @param form The formula to solve.
 * @param maximum `true` for a greatest model, `false` for a least one.
 * @param order The variables in the order of an order of tuples, for a type
 * whose extreme of several variables is lexicographic (qlt, bv): it gives the
 * extreme with a function `tau_solve_extreme_in_order(const BA*, const
 * Node*, form, maximum, order)`, found by argument-dependent lookup.
 */
template <typename Node, typename Solution, typename Form>
result<std::optional<Solution>> pack_solve_extreme(size_t ba_type, Form form,
	bool maximum, const trefs& order)
{
	using answer_t = result<std::optional<Solution>>;
	auto out = pack_owner_apply<Node>(ba_type,
		[&]<typename BA>() -> std::optional<answer_t> {
			if constexpr (ba_has_solve_extreme_in_order<Node, BA, Form>)
			{
				using owner_t = typename decltype(
					tau_solve_extreme_in_order(
						static_cast<const BA*>(nullptr),
						static_cast<const Node*>(nullptr),
						form, maximum, order))::value_type;
				return tau_solve_extreme_in_order(
					static_cast<const BA*>(nullptr),
					static_cast<const Node*>(nullptr), form,
					maximum, order).transform([](owner_t&& v)
						-> std::optional<Solution> {
							return std::move(v); });
			} else if constexpr (ba_has_solve_extreme<Node, BA>) {
				using owner_t = typename decltype(ba_descriptor<BA,
					Node>::solve_extreme(form, maximum))::value_type;
				return ba_descriptor<BA, Node>::solve_extreme(form,
					maximum).transform([](owner_t&& v)
						-> std::optional<Solution> {
							return std::move(v); });
			}
			return std::nullopt;
		});
	if (!out) return answer_t{ std::optional<Solution>{} };
	return std::move(*out);
}

/**
 * @brief pack_solve_extreme with the owner's default variable order (the
 * overload the instance lists name).
 */
template <typename Node, typename Solution, typename Form>
result<std::optional<Solution>> pack_solve_extreme(size_t ba_type, Form form,
	bool maximum)
{
	return pack_solve_extreme<Node, Solution, Form>(ba_type, form, maximum,
		trefs{});
}

/** @brief How many BAs of @p Node's pack declare `can_solve` and
 * `sat_status`; pack_can_solve and pack_sat_status allow one. */
template <typename Node>
constexpr std::size_t pack_theory_solver_count() {
	return []<std::size_t... Is>(std::index_sequence<Is...>) {
		return (std::size_t{0} + ... + std::size_t{
			ba_has_can_solve<Node,
				std::tuple_element_t<Is, typename Node::bas_tuple>>
			|| ba_has_sat_status<Node,
				std::tuple_element_t<Is, typename Node::bas_tuple>>});
	}(std::make_index_sequence<std::tuple_size_v<typename Node::bas_tuple>>{});
}

/** @brief `true` when some BA in the pack can solve @p form at all. The BA
 * that says so is the one pack_sat_status asks: a second declarer is
 * refused at compile time, so no build answers by pack order. */
template <typename Node, typename Form>
bool pack_can_solve(Form form) {
	static_assert(pack_theory_solver_count<Node>() <= 1,
		"two BAs declare can_solve or sat_status");
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_can_solve<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::can_solve(form);
	});
	return out;
}

/**
 * @brief `true` when some BA in the pack flags @p form as still carrying its
 * own preprocessing residue.
 *
 * Preprocessing (@ref pack_preprocess) can rewrite a formula into a shape
 * that closing its free variables would make expensive to decide again (bv's
 * predicate blasting is the motivating case: closing an already-blasted
 * scope's free variables wraps the auxiliary bit quantifiers it introduced in
 * a universal block, which defeats the solver's usual instantiation strategy
 * and can hang it outright). A BA whose preprocessing has no such trap simply
 * declares nothing, so the fold answers `false` for it -- same "absent means
 * ordinary" convention as every other optional capability here.
 */
template <typename Node, typename Form>
bool pack_has_preprocessing_residue(Form form) {
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_preprocessing_residue<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::has_preprocessing_residue(form);
	});
	return out;
}

/**
 * @brief Definite satisfiability of @p form, or nullopt when undecided.
 *
 * Deliberately distinct from @ref pack_is_sat: a BA that cannot translate the
 * formula, or whose solver gives up, must report "cannot decide" rather than
 * "not satisfiable", so callers never turn an unknown into a false.
 */
template <typename Node, typename Form>
std::optional<bool> pack_sat_status(Form form) {
	static_assert(pack_theory_solver_count<Node>() <= 1,
		"two BAs declare can_solve or sat_status");
	return pack_first_owner<Node>([&]<typename BA>() -> std::optional<bool> {
		if constexpr (ba_has_sat_status<Node, BA>)
			return ba_descriptor<BA, Node>::sat_status(form);
		return std::nullopt;
	});
}

// The BA-naming lambda must live in its own function template: MSVC
// instantiates a lambda inside a discarded `if constexpr` branch anyway and
// errors with C2039. Called only from the true branch, this one is
// instantiated for the declaring BA alone.
/// @internal Runs @p BA's `preprocess` on the value of @p out; an error in
/// @p out is passed through untouched. @endinternal
template <typename Node, typename Form, typename BA>
result<Form> pack_preprocess_one(result<Form>&& out) {
	return std::move(out).and_then([](Form f) -> result<Form> {
		return ba_descriptor<BA, Node>::preprocess(f);
	});
}

/**
 * @brief Run @p form through the preprocessing of every BA that offers it.
 *
 * A BA whose preprocessing is disabled (or that offers none) returns its
 * input unchanged, so callers test the result against the input rather than
 * consulting a flag. The chain stops at the first declaring BA whose
 * preprocess fails, carrying that report forward instead of running the rest
 * on a formula that never got fixed up.
 * @return The preprocessed formula, or the first failing BA's error.
 */
template <typename Node, typename Form>
result<Form> pack_preprocess(Form form) {
	result<Form> out{form};
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_preprocess<Node, BA>)
			out = pack_preprocess_one<Node, Form, BA>(std::move(out));
	});
	return out;
}

/**
 * @brief Run @p form through the case-split quantifier elimination of every
 * BA that offers it.
 *
 * No BA in the pack declaring the capability means nothing case-splits this
 * formula, so this returns @p form unchanged -- the same "absent means
 * ordinary" convention as @ref pack_preprocess.
 */
template <typename Node, typename Form>
Form pack_case_split_quantifiers(Form form) {
	Form out = form;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_case_split_quantifiers<Node, BA>)
			out = ba_descriptor<BA, Node>::case_split_quantifiers(out);
	});
	return out;
}

/**
 * @brief Run @p form through the definitional-existential elimination of
 * every BA that offers it (before the case split); absent means ordinary,
 * as for @ref pack_case_split_quantifiers.
 */
template <typename Node, typename Form>
Form pack_eliminate_definitional_existentials(Form form) {
	Form out = form;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_eliminate_definitional_existentials<Node, BA>)
			out = ba_descriptor<BA, Node>::eliminate_definitional_existentials(out);
	});
	return out;
}

// See pack_preprocess_one for why the BA-naming lambda sits in its own
// function template.
/// @internal Runs @p BA's `widen_arithmetic` on the value of @p out; an error
/// in @p out, and a null formula an earlier BA answered, are passed through
/// untouched. @endinternal
template <typename Node, typename Form, typename BA>
result<Form> pack_widen_arithmetic_one(result<Form>&& out) {
	return std::move(out).and_then([](Form f) -> result<Form> {
		if (!f) return result<Form>{ f };
		return ba_descriptor<BA, Node>::widen_arithmetic(f);
	});
}

/**
 * @brief Elaborate @p form's arithmetic atoms through the exact-width
 * widening of every BA that offers it.
 *
 * No BA in the pack declaring the capability means no BA widens this
 * formula, so this returns @p form unchanged -- the same "absent means
 * ordinary" convention as @ref pack_preprocess. Stops the chain and carries
 * the failing report forward the same way, too.
 * @return The widened formula, which a BA may answer as nullptr when an atom
 * exceeds its width cap; or the first failing BA's error.
 */
template <typename Node, typename Form>
result<Form> pack_widen_arithmetic(Form form) {
	result<Form> out{form};
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_widen_arithmetic<Node, BA>)
			out = pack_widen_arithmetic_one<Node, Form, BA>(
				std::move(out));
	});
	return out;
}

/// @internal The scope `own_width_scope` of @p BA, or nothing. @endinternal
template <typename Node, typename BA>
struct pack_own_width_scope_of { using type = std::monostate; };
/// @copydoc pack_own_width_scope_of
template <typename Node, typename BA>
requires ba_has_own_width_scope<Node, BA>
struct pack_own_width_scope_of<Node, BA> {
	using type = typename ba_descriptor<BA, Node>::own_width_scope;
};
/// @internal The scopes of the BAs of a tuple. @endinternal
template <typename Node, typename BAs> struct pack_own_width_scopes_of;
/// @copydoc pack_own_width_scopes_of
template <typename Node, typename... BAs>
struct pack_own_width_scopes_of<Node, std::tuple<BAs...>> {
	/// one scope for each BA
	std::tuple<typename pack_own_width_scope_of<Node, BAs>::type...> scopes;
};
/**
 * @brief While one lives, every formula is computed at the width of its
 * types: no BA widens it, and the folds that wait for a widening are made.
 *
 * For work on atoms that were widened before, such as the elimination of
 * quantifiers and the solvers it asks. What it writes has the width of its
 * types; @ref pack_pin_atom_widths keeps it so for the passes after it.
 */
template <typename Node>
using pack_own_width_scopes
	= pack_own_width_scopes_of<Node, typename Node::bas_tuple>;

/// @internal The scope `outside_own_width_scope` of @p BA, or nothing.
/// @endinternal
template <typename Node, typename BA>
struct pack_outside_own_width_scope_of { using type = std::monostate; };
/// @copydoc pack_outside_own_width_scope_of
template <typename Node, typename BA>
requires ba_has_outside_own_width_scope<Node, BA>
struct pack_outside_own_width_scope_of<Node, BA> {
	using type = typename ba_descriptor<BA, Node>::outside_own_width_scope;
};
/// @internal The scopes of the BAs of a tuple. @endinternal
template <typename Node, typename BAs>
struct pack_outside_own_width_scopes_of;
/// @copydoc pack_outside_own_width_scopes_of
template <typename Node, typename... BAs>
struct pack_outside_own_width_scopes_of<Node, std::tuple<BAs...>> {
	/// one scope for each BA
	std::tuple<typename pack_outside_own_width_scope_of<Node, BAs>::type...>
		scopes;
};
/**
 * @brief While one lives, formulas are computed as if no
 * @ref pack_own_width_scopes did.
 *
 * For a formula that is a question of its own and not a part of the one whose
 * atoms were widened, such as the specification in a constant of type tau
 * that the elimination of quantifiers compares with 0: nothing has widened
 * its atoms yet.
 */
template <typename Node>
using pack_outside_own_width_scopes
	= pack_outside_own_width_scopes_of<Node, typename Node::bas_tuple>;

// See pack_preprocess_one for why the BA-naming lambda sits in its own
// function template.
/// @internal Runs @p BA's `pin_atom_widths` on the value of @p out; an error in
/// @p out is passed through untouched. @endinternal
template <typename Node, typename BA>
result<tref> pack_pin_atom_widths_one(result<tref>&& out) {
	return std::move(out).and_then([](tref f) -> result<tref> {
		return ba_descriptor<BA, Node>::pin_atom_widths(f); });
}

/**
 * @brief @p form, a formula computed at the width of its types, in a shape
 * that @ref pack_widen_arithmetic leaves as it is, through every BA that
 * offers it; an error of the first BA that fails.
 */
template <typename Node>
result<tref> pack_pin_atom_widths(tref form) {
	result<tref> out{form};
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_pin_atom_widths<Node, BA>)
			out = pack_pin_atom_widths_one<Node, BA>(std::move(out));
	});
	return out;
}

/**
 * @brief Whether any BA's arithmetic widening is currently active.
 *
 * A cache whose entries are built by ordinary node construction (which runs
 * a widening-capable BA's own fit-gated folding hooks, not just @ref
 * pack_widen_arithmetic) must key on this, or a stale entry built under one
 * setting is replayed after the setting flips. False when no BA in the pack
 * declares the capability.
 */
template <typename Node>
bool pack_widening_active() {
	bool active = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_widening_state<Node, BA>)
			active = active || ba_descriptor<BA, Node>::widening_state();
	});
	return active;
}

/**
 * @brief Whether the owner of @p ba_type holds a fold whose value depends on
 * the width its widening computes at (a complement, the top element) until
 * its widening pass runs.
 *
 * Read by the generic construction hooks; false when the owner declares no
 * such gate.
 */
template <typename Node>
bool pack_widening_holds_folds(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_widening_fold_gate<Node, BA>)
				return ba_descriptor<BA, Node>::widening_holds_folds();
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief The result of @p f, run with the folds of the type @p ba_type made
 * at the width of the type, also those that wait for the widening pass of
 * its owner.
 *
 * For a computation inside the algebra of @p ba_type, whose elements have
 * that width: the cofactors of a Boolean term put 0 and 1 in the place of a
 * variable, and `0'` is the 1 of the algebra there. Run as it is when the
 * owner declares no `own_width_scope`.
 */
template <typename Node, typename F>
auto pack_at_own_width(size_t ba_type, F&& f) -> decltype(f()) {
	std::optional<decltype(f())> out;
	pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_own_width_scope<Node, BA>) {
				typename ba_descriptor<BA, Node>::own_width_scope scope;
				out.emplace(f());
				return true;
			}
			return std::nullopt;
		});
	if (!out) out.emplace(f());
	return std::move(*out);
}

/**
 * @brief Whether the owner of @p ba_type holds a fold that is exact only when
 * the term @p term fits its type, because @p term needs more bits than its
 * type until the widening pass runs.
 *
 * @p ba_type is the type of @p term, taken separately so this header need
 * not depend on `tree<Node>`. False when the owner declares no such gate.
 */
template <typename Node>
bool pack_widening_exceeds_type(size_t ba_type, tref term) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_widening_fold_gate<Node, BA>)
				return ba_descriptor<BA, Node>::widening_exceeds_type(term);
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief `true` when some BA in the pack says its own preprocessing
 * (@ref pack_preprocess) can still make progress on @p form.
 *
 * Formula-level sibling of @ref pack_term_is_blasteable: a BA that offers
 * preprocessing may also classify which formulas it can actually rewrite, so
 * a caller can skip the attempt instead of running preprocessing only to get
 * @p form back unchanged (or, worse, transformed into a shape a later gate
 * cannot make progress on either). No BA in the pack offering the
 * classification means nothing can preprocess this formula, so this answers
 * `false` -- which is the conservative-and-correct choice at the one call
 * site that reads it: a BA that never offered preprocessing in the first
 * place could not have made progress there regardless, so skipping the call
 * skips no step that would otherwise have done something.
 */
template <typename Node, typename Form>
bool pack_formula_is_preprocessable(Form form) {
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_formula_is_preprocessable<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::formula_is_preprocessable(form);
	});
	return out;
}

/**
 * @brief Switch every BA with a grammar of its own between var and charvar.
 *
 * A BA that parses its own literals has its own grammar to keep in step with
 * core's; one that does not simply declares nothing.
 */
template <typename Node>
void pack_set_charvar(bool charvar) {
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_set_charvar<Node, BA>)
			ba_descriptor<BA, Node>::set_charvar(charvar);
	});
}

/**
 * @brief Enable or disable every BA's OWN preprocessing switch (bv's
 * `bv_blasting`, addressed as `bv-blasting`).
 *
 * Distinct from the core master `preprocessing` (heuristics/
 * preprocess_placement.h, set by `api::set_preprocessing`): a BA whose
 * descriptor declares `preprocess` still needs the master on as well --
 * see `ba_descriptor<bv,...>::preprocess` (bv_descriptor.tmpl.h).
 */
template <typename Node>
void pack_set_preprocessing(bool enabled) {
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_set_preprocessing<Node, BA>)
			ba_descriptor<BA, Node>::set_preprocessing(enabled);
	});
}

/**
 * @brief Set tau's OWN component-factoring switch, owned by tau_ba.h.
 *
 * Optional: a pack without tau leaves this a silent no-op, same shape
 * as @ref pack_set_preprocessing.
 */
template <typename Node>
void pack_set_ba_component_factoring(bool state) {
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_component_factoring<Node, BA>)
			ba_descriptor<BA, Node>::set_ba_component_factoring(state);
	});
}

/**
 * @brief Set the cap on pinned decided rows, owned by tau_ba.h.
 *
 * Optional: a pack without tau leaves this a silent no-op, same shape
 * as @ref pack_set_ba_component_factoring.
 */
template <typename Node>
void pack_set_ba_decision_pins(size_t n) {
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_decision_pins<Node, BA>)
			ba_descriptor<BA, Node>::set_ba_decision_pins(n);
	});
}

/**
 * @brief Read the cap on pinned decided rows, owned by tau_ba.h.
 *
 * Optional: a pack without tau pins nothing, so 0 is the answer.
 * @return The cap of the last pack member declaring one (4096 by default
 * for tau), or 0 when none declares it.
 */
template <typename Node>
size_t pack_ba_decision_pins() {
	size_t n = 0;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_decision_pins<Node, BA>)
			n = ba_descriptor<BA, Node>::ba_decision_pins();
	});
	return n;
}

/**
 * @brief Read tau's OWN component-factoring switch, owned by tau_ba.h.
 *
 * Optional: a pack without tau factors nothing, so false is the answer.
 * @return The switch of the last pack member declaring one, or false when
 * none declares it.
 */
template <typename Node>
bool pack_ba_component_factoring() {
	bool on = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_component_factoring<Node, BA>)
			on = ba_descriptor<BA, Node>::ba_component_factoring_enabled();
	});
	return on;
}

/// The prefix of every option name of @p BA: its `type_name`, except `ba`
/// for the tau algebra, whose `tau-*` names give `TAU_TAU_*` variables.
template <typename Node, typename BA>
std::string ba_option_prefix() {
	if constexpr (is_tau_ba_v<BA>) return "ba";
	else return ba_descriptor<BA, Node>::type_name;
}

/**
 * @brief Declare the options of every BA that has some and bind them, in
 * pack order.
 *
 * Each option must be named `<prefix>-<name>` (@ref ba_option_prefix), so
 * one algebra cannot take a name of another or of core.
 * Stops at the first BA that fails and carries its report.
 */
template <typename Node>
result<void> pack_bind_options(options_repository& repo) {
	result<void> r;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_options<Node, BA>) {
			using desc = ba_descriptor<BA, Node>;
			if (!r.has_value()) return;
			const std::string type = desc::type_name;
			const std::string prefix = ba_option_prefix<Node, BA>();
			const option_set& set = desc::declared_options();
			for (const auto& spec : set.options)
				if (!spec.name.starts_with(prefix + "-")) {
					r.error(code::invalid_argument,
						messages::ba_option_without_type_prefix,
						{ { label::name, spec.name },
							{ label::type_name, type },
							{ label::expected,
								prefix + "-" + spec.name } });
					return;
				}
			if (r.merge_ok(repo.declare(set)))
				r.merge(desc::bind_options(repo));
		}
	});
	return r;
}

/**
 * @brief Read tau's OWN component-factoring switch, owned by tau_ba.h.
 *
 * Optional: a pack without tau declares nothing, so `false` is the answer --
 * same "absent means no" convention as @ref pack_has_preprocessing_residue.
 */
template <typename Node>
bool pack_ba_component_factoring_enabled() {
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_component_factoring<Node, BA>)
			if (!out) out = ba_descriptor<BA, Node>::ba_component_factoring_enabled();
	});
	return out;
}

/** @internal @brief Shared body of the two @ref pack_type_has_arith_ops. */
template <typename Node, typename Type>
bool pack_type_has_arith_ops_impl(Type type) {
	if constexpr (std::is_same_v<Type, size_t>) if (!type) return false;
	bool out = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_arith_ops_v<Node, BA>) {
			if (out) return;
			if constexpr (std::is_same_v<Type, size_t>)
				out = ba_descriptor<BA, Node>::owns_type(type);
			else out = ba_descriptor<BA, Node>::matches_type(type);
		}
	});
	return out;
}

/** @brief `true` when the BA owning type id @p ba_type declares arith_ops. */
template <typename Node>
bool pack_type_has_arith_ops(size_t ba_type) {
	return pack_type_has_arith_ops_impl<Node>(ba_type);
}

/** @brief `true` when the BA owning type tree @p type declares arith_ops. */
template <typename Node>
bool pack_type_has_arith_ops(tref type) {
	return pack_type_has_arith_ops_impl<Node>(type);
}

/**
 * @brief `true` when the BA owning type id @p ba_type can predicate-blast
 * @p term.
 *
 * A term with an arithmetic operator (`+`, `-`, `*`, `/`, `%`, a shift, a
 * cast) is not automatically blasteable: an operator like `*` needs a
 * constant argument to turn into a per-bit predicate. This asks the term's
 * *owning* BA -- the one `pack_preprocess` would actually route it to --
 * whether it can, for a BA that declares `arith_ops` and offers the
 * classification; a BA with none of either simply cannot blast anything, so
 * this answers `false`. @p ba_type is taken separately from @p term (rather
 * than read off it internally) so this header need not depend on `tree<Node>`
 * -- the caller already has it from classifying the same term.
 */
template <typename Node>
bool pack_term_is_blasteable(size_t ba_type, tref term) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_term_is_blasteable<Node, BA>)
				return ba_descriptor<BA, Node>::term_is_blasteable(term);
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief `true` when the BA owning type id @p ba_type declares atomless.
 *
 * Gates the atomless-only inequality-system shortcut in `solve_inequality_
 * system` (solver.tmpl.h): `atomless` is a mandatory descriptor member, so an
 * owner that answers at all always has an opinion -- the empty case (no owner)
 * is the ordinary "ask about a type nothing in the pack owns" outcome.
 */
template <typename Node>
bool pack_type_is_atomless(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_descriptor<BA, Node>::atomless;
		}).value_or(false);
}

/**
 * @brief `true` when the BA owning type id @p ba_type declares every type of
 * it two-element (`two_element`); `false` for a type no BA owns.
 */
template <typename Node>
bool pack_type_is_two_element(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_two_element_v<Node, BA>;
		}).value_or(false);
}

/**
 * @brief `true` when the BA owning type id @p ba_type declares a splitter
 * (`ba_has_splitter`); `false` for a type no BA owns.
 */
template <typename Node>
bool pack_type_has_splitter(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_splitter<Node, BA>) return true;
			else return false;
		}).value_or(false);
}

/**
 * @brief `true` when a BA of the pack owns type id @p ba_type and does not
 * declare it atomless.
 *
 * Not the negation of @ref pack_type_is_atomless: a type no BA owns is
 * neither. Guards the laws that hold only in an atomless Boolean algebra.
 */
template <typename Node>
bool pack_type_is_atomic(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return !ba_descriptor<BA, Node>::atomless;
		}).value_or(false);
}

/**
 * @brief `false` when the BA holding constant @p c reports it inexact (see
 * ba_has_exact_constant); a BA without the capability answers `true`.
 */
template <typename Node>
bool folds_exactly(const auto& c) {
	return std::visit([](const auto& a) {
		using BA = std::decay_t<decltype(a)>;
		if constexpr (ba_has_exact_constant<Node, BA>)
			return static_cast<bool>(
				ba_descriptor<BA, Node>::exact_constant(a));
		else return true;
	}, c);
}

/**
 * @brief Canonical zero constant for @p ba_type, from the BA that owns it.
 *
 * Returns nullptr when no BA in the pack owns the type or offers the
 * capability, so callers branch on the result rather than on a BA name.
 */
template <typename Node>
tref pack_zero_constant(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_zero_constant<Node, BA>)
				return ba_descriptor<BA, Node>::zero_constant(ba_type);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief Constant of @p ba_type holding @p value, from the BA that owns it.
 *
 * Returns nullptr when no BA owns the type or offers the capability. Lets core
 * ask for "the constant 1 of this type" without knowing how wide it is or how
 * the BA represents it.
 */
template <typename Node>
tref pack_value_constant(size_t ba_type, size_t value) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_value_constant<Node, BA>)
				return ba_descriptor<BA, Node>::value_constant(
					ba_type, value);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief The first value of @p ba_type, as a bf constant, when the BA that
 * owns it lists the values of the type (ba_has_value_enumeration); nullptr
 * otherwise: the type has infinitely many values, or none are listed.
 */
template <typename Node>
tref pack_first_value(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_value_enumeration<Node, BA>)
				return ba_descriptor<BA, Node>::first_value(ba_type);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief The value of @p ba_type after @p c, a value pack_first_value or
 * this function gave: nullptr after the last one; nullopt when @p c is not
 * a value the owner of the type lists.
 */
template <typename Node>
std::optional<tref> pack_next_value(size_t ba_type, tref c) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::optional<tref>> {
			if constexpr (ba_has_value_enumeration<Node, BA>)
				return ba_descriptor<BA, Node>::next_value(ba_type, c);
			return std::nullopt;
		}).value_or(std::nullopt);
}

/**
 * @brief The width n when @p ba_type is a finite Boolean algebra of n atoms,
 * its values the integers 0 .. 2^n - 1 (see ba_has_modular_bits), from the BA
 * that owns it.
 *
 * 0 when no BA owns the type, its owner does not declare the capability, or
 * the owner answers that the type is not read that way. The answer does not
 * depend on widening; its arithmetic, if any, is that of ba_arith_ops_v.
 */
template <typename Node>
size_t pack_modular_width(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<size_t> {
			if constexpr (ba_has_modular_bits<Node, BA>)
				return ba_descriptor<BA, Node>::modular_width(ba_type);
			return std::nullopt;
		}).value_or(0);
}

/**
 * @brief Whether the BA owning @p ba_type decides closed formulas over it
 * whatever their quantifier prefix (see ba_has_closed_decision).
 */
template <typename Node>
bool pack_type_decides_closed(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_closed_decision<Node, BA>)
				return true;
			return std::nullopt;
		}).value_or(false);
}

/// Whether the owner of @p ba_type declares decide_closed_quick.
template <typename Node>
bool pack_type_decides_closed_quickly(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_closed_quick_decision<Node, BA>)
				return true;
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief Whether the BA owning @p ba_type decides closed formulas over
 * several of its types at once (ba_has_closed_decision_across_types), not
 * only over one.
 */
template <typename Node>
bool pack_type_decides_closed_across_types(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_closed_decision_across_types<Node, BA>)
				return true;
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief The truth of the closed formula @p form over @p ba_type, decided by
 * the BA owning the type with no quantifier eliminated first; nullopt when
 * undecided or when the owner does not decide closed formulas. The owner's
 * error (a refusal, a translation error) is the result's error: the caller
 * reports it as the cause, never as an undecided answer.
 * @param decision `linear` poses the owner's decide_closed_linear where it
 * declares one (see ba_has_closed_linear_decision), else its decide_closed;
 * `quick` its decide_closed_quick, and is undecided where it declares none.
 */
template <typename Node>
result<std::optional<bool>> pack_decide_closed(size_t ba_type, tref form,
	closed_decision decision = closed_decision::plain)
{
	using answer_t = result<std::optional<bool>>;
	auto out = pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<answer_t> {
			if constexpr (ba_has_closed_linear_decision<Node, BA>) {
				if (decision == closed_decision::linear)
					return ba_descriptor<BA, Node>::decide_closed_linear(
						form);
			}
			if (decision == closed_decision::quick) {
				if constexpr (ba_has_closed_quick_decision<Node, BA>)
					return ba_descriptor<BA, Node>::decide_closed_quick(
						form);
				return std::nullopt;
			}
			if constexpr (ba_has_closed_decision<Node, BA>)
				return ba_descriptor<BA, Node>::decide_closed(form);
			return std::nullopt;
		});
	if (!out) return answer_t{}.with_value(std::optional<bool>{});
	return std::move(*out);
}

/**
 * @brief The truth of the formula @p form without variables, streams or
 * temporal operators, all of whose constants are of @p ba_type, decided by
 * the BA owning the type; nullopt when undecided or when the owner does not
 * decide such formulas (see ba_has_ground_decision).
 */
template <typename Node>
std::optional<bool> pack_decide_ground(size_t ba_type, tref form) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_ground_decision<Node, BA>)
				return ba_descriptor<BA, Node>::decide_ground(form);
			return std::nullopt;
		});
}

/**
 * @brief The value of the constant @p c of @p ba_type as its n binary digits,
 * most significant first, when the type has a modular width (see
 * pack_modular_width); nullopt otherwise.
 */
template <typename Node>
std::optional<std::string> pack_modular_bits(size_t ba_type, tref c) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::string> {
			if constexpr (ba_has_modular_bits<Node, BA>)
				return ba_descriptor<BA, Node>::modular_bits(ba_type, c);
			return std::nullopt;
		});
}

/**
 * @brief The constant of @p ba_type whose n binary digits, most significant
 * first, are @p bits; nullptr when the type has no modular width or @p bits
 * are not n binary digits.
 */
template <typename Node>
tref pack_modular_constant(size_t ba_type, std::string_view bits) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_modular_bits<Node, BA>)
				return ba_descriptor<BA, Node>::modular_constant(
					ba_type, bits);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief The constant @p c of @p ba_type, read as a Boolean function of its
 * letters x1, x2, ..., with x1 .. xk replaced by the k values @p bits;
 * nullptr when the values of the type have no letters.
 */
template <typename Node>
tref pack_constant_at_letters(size_t ba_type, tref c,
	const std::vector<bool>& bits)
{
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_letters<Node, BA>)
				return ba_descriptor<BA, Node>::constant_at_letters(c, bits);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief The names of the letters that the constant @p c of @p ba_type depends
 * on, or no value when the values of the type have no letters.
 */
template <typename Node>
std::optional<std::set<std::string>> pack_constant_letters(size_t ba_type,
	tref c)
{
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::set<std::string>> {
			if constexpr (ba_has_letters<Node, BA>)
				return ba_descriptor<BA, Node>::constant_letters(c);
			return std::nullopt;
		});
}

/// The constant of @p ba_type that is the letter @p name; nullptr when the
/// values of the type have no letters.
template <typename Node>
tref pack_letter_constant(size_t ba_type, const std::string& name) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_letters<Node, BA>)
				return ba_descriptor<BA, Node>::letter_constant(name);
			return std::nullopt;
		}).value_or(nullptr);
}

/// The constant @p c of @p ba_type with its letters renamed as @p to says;
/// @p c itself when the values of the type have no letters.
template <typename Node>
tref pack_constant_with_letters(size_t ba_type, tref c,
	const std::map<std::string, std::string>& to)
{
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_letters<Node, BA>)
				return ba_descriptor<BA, Node>::constant_with_letters(c, to);
			return std::nullopt;
		}).value_or(c);
}

/**
 * @brief `true` when the values of @p ba_type form a dense linear order
 * without endpoints, read by = and the order comparisons.
 */
template <typename Node>
bool pack_type_is_dense_order(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_has_dense_order<Node, BA>;
		}).value_or(false);
}

/**
 * @brief The order of the constants @p a and @p b of a dense-order type:
 * -1, 0 or 1; nullopt when either is not a point of the order or the type
 * is not one.
 */
template <typename Node>
std::optional<int> pack_dense_order_compare(size_t ba_type, tref a, tref b) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<int> {
			if constexpr (ba_has_dense_order<Node, BA>)
				return ba_descriptor<BA, Node>::dense_order_compare(
					ba_type, a, b);
			return std::nullopt;
		});
}

/**
 * @brief The points of the dense-order type @p ba_type that stand for all
 * of its points in @p fm: one point of each cell the endpoints of the
 * constants of @p fm cut the order into, simplest first. nullopt when the
 * type does not list them or its owner cannot.
 */
template <typename Node>
std::optional<std::vector<tref>> pack_dense_order_candidates(size_t ba_type,
	tref fm)
{
	using list = std::optional<std::vector<tref>>;
	auto out = pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<list> {
			if constexpr (ba_has_dense_order_candidates<Node, BA>)
				return std::optional<list>(std::in_place,
					ba_descriptor<BA, Node>::dense_order_candidates(
						ba_type, fm));
			return std::nullopt;
		});
	return out ? *out : list{};
}

/**
 * @brief The names the constant @p c of @p ba_type leaves open (the named
 * endpoints of a dense order), read from its value: empty for a type whose
 * constants name none, nullopt when @p c is not a constant its owner reads.
 */
template <typename Node>
std::optional<std::vector<std::string>> pack_constant_names(size_t ba_type,
	tref c)
{
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::vector<std::string>> {
			if constexpr (ba_has_constant_names<Node, BA>)
				return ba_descriptor<BA, Node>::constant_names(c);
			return std::vector<std::string>{};
		});
}

/**
 * @brief The atoms of the constant @p c of @p ba_type, each a constant of
 * the type, in the type's canonical order of atoms (sbf: its variables, by
 * name); nullopt for a type whose constants have no atoms, or when @p c is
 * not a constant its owner reads.
 */
template <typename Node>
std::optional<std::vector<tref>> pack_constant_atoms(size_t ba_type, tref c) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::vector<tref>> {
			if constexpr (ba_has_constant_atoms<Node, BA>)
				return ba_descriptor<BA, Node>::constant_atoms(c);
			return std::nullopt;
		});
}

/**
 * @brief The name of the uninterpreted constant that the constant @p c of
 * @p ba_type stands for, when its type reads it as a constant symbol rather
 * than a value (a qlt named point `{c}` is `<:c>`); nullopt otherwise.
 */
template <typename Node>
std::optional<std::string> pack_constant_symbol(size_t ba_type, tref c) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::string> {
			if constexpr (ba_has_constant_symbol<Node, BA>)
				return ba_descriptor<BA, Node>::constant_symbol(c);
			return std::nullopt;
		});
}

/**
 * @brief A point of the dense-order type @p ba_type above @p lo and below
 * @p hi (nullptr for no bound); nullptr when a bound is not a point or the
 * type is not a dense order.
 */
template <typename Node>
tref pack_dense_order_between(size_t ba_type, tref lo, tref hi) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_dense_order<Node, BA>)
				return ba_descriptor<BA, Node>::dense_order_between(
					ba_type, lo, hi);
			return std::nullopt;
		}).value_or(nullptr);
}


/**
 * @brief The order of the constants @p a and @p b of @p ba_type: -1, 0 or 1
 * (the ORDER COMPARISON of anti_prenex.md §1).
 *
 * On a finite type with arith_ops, or of width 1, the unsigned order of
 * their binary digits (see pack_modular_bits), at any width; nullopt when
 * either has none. Else, on a dense-order type, the owner's
 * dense_order_compare. Else nullopt: no BA orders the type. A finite type
 * of width 2 or more without arith_ops is not compared, since its order is
 * that of its lattice, under which two constants may be incomparable.
 */
template <typename Node>
std::optional<int> pack_order_compare(size_t ba_type, tref a, tref b) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<int> {
			using descriptor = ba_descriptor<BA, Node>;
			if constexpr (ba_has_modular_bits<Node, BA>) {
				if (ba_arith_ops_v<Node, BA>
					|| descriptor::modular_width(ba_type) == 1)
				{
					const auto x = descriptor::modular_bits(ba_type, a);
					if (!x) return std::nullopt;
					const auto y = descriptor::modular_bits(ba_type, b);
					if (!y) return std::nullopt;
					// Equally many digits, most significant first.
					const int c = x->compare(*y);
					return (c > 0) - (c < 0);
				}
			}
			if constexpr (ba_has_dense_order<Node, BA>)
				return descriptor::dense_order_compare(ba_type, a, b);
			return std::nullopt;
		});
}

/**
 * @brief `true` when @p ba_type is a finite Boolean algebra whose constants
 * its owner reads bit by bit (see ba_has_modular_bits).
 */
template <typename Node>
bool pack_type_is_finite(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_has_modular_bits<Node, BA>;
		}).value_or(false);
}

/**
 * @brief `true` when the term @p t denotes a value of @p ba_type's variables
 * for every assignment of its free variables, so that `x = t` has a witness
 * (see ba_has_term_is_domain_element).
 *
 * `true` when the owner does not declare the capability or no BA owns the
 * type: every term of a Boolean algebra denotes one of its elements.
 */
template <typename Node>
bool pack_term_is_domain_element(size_t ba_type, tref t) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_term_is_domain_element<Node, BA>)
				return ba_descriptor<BA, Node>
					::term_is_domain_element(ba_type, t);
			return std::nullopt;
		}).value_or(true);
}

/**
 * @brief `true` when the `<` of @p ba_type is a total order between the
 * terms @p a and @p b (see ba_has_order_is_total).
 *
 * `false` when the owner does not declare the capability or no BA owns the
 * type: a Boolean algebra's order is a lattice order.
 */
template <typename Node>
bool pack_order_is_total(size_t ba_type, tref a, tref b) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_order_is_total<Node, BA>)
				return ba_descriptor<BA, Node>
					::order_is_total(ba_type, a, b);
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief `true` when the BA owning @p ba_type is a non-aba omega-categorical BA.
 *
 * Reads the descriptor flag rather than asking whether the pack contains a
 * particular BA, so core states the property it depends on instead of the name
 * of the algebra that happens to have it.
 */
template <typename Node>
bool pack_type_is_non_aba_omcat(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_descriptor<BA, Node>::non_aba_omcat;
		}).value_or(false);
}

/**
 * @brief `true` when the values of @p ba_type are points that only `=` and
 * `!=` compare: no Boolean operation, no order (see ba_has_fresh_point).
 */
template <typename Node>
bool pack_type_is_equality_only(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_has_fresh_point<Node, BA>;
		}).value_or(false);
}

/**
 * @brief The least point of the equality-only type @p ba_type that differs
 * from each constant of @p used; nullptr when one of them is no constant of
 * the type or the type is not such a type (see ba_has_fresh_point).
 */
template <typename Node>
tref pack_fresh_point(size_t ba_type, const std::vector<tref>& used) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_fresh_point<Node, BA>)
				return ba_descriptor<BA, Node>::fresh_point(ba_type, used);
			return std::nullopt;
		}).value_or(nullptr);
}

/// @brief @p BA's descriptor reads a bare `0` or `1` of one of its types as
/// one of its points: `bare_end_point(ba_type, one)`. A named concept, for
/// the reason of ba_has_undecided_hint.
template <typename Node, typename BA>
concept ba_has_bare_end_point = requires(size_t t, bool b) {
	{ ba_descriptor<BA, Node>::bare_end_point(t, b) }
		-> std::convertible_to<tref>; };

/**
 * @brief The point a bare `0` (@p one false) or `1` written in a term of
 * @p ba_type stands for, when the type's descriptor reads it as one of its
 * points (`bare_end_point`); nullptr when the type refuses it or has no
 * such member.
 */
template <typename Node>
tref pack_bare_end_point(size_t ba_type, bool one) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_bare_end_point<Node, BA>)
				return ba_descriptor<BA, Node>::bare_end_point(
					ba_type, one);
			else return std::optional<tref>{ nullptr };
		}).value_or(nullptr);
}

/**
 * @brief Prints the constant @p x of the type @p ba_type, with the owner's
 * `print_typed_constant` when it has one; false when it has none, and
 * nothing is printed.
 */
template <typename Node, typename Constant>
bool pack_print_typed_constant(std::ostream& os, const Constant& x,
	size_t ba_type)
{
	return std::visit([&](const auto& a) {
		using BA = std::decay_t<decltype(a)>;
		if constexpr (ba_has_print_typed_constant<Node, BA>) {
			ba_descriptor<BA, Node>::print_typed_constant(os, a, ba_type);
			return true;
		} else return false;
	}, x);
}

/**
 * @brief The message that refuses a bare `1` written at the type @p ba_type
 * (ba_has_bare_one_refusal), empty where a bare `1` is the top.
 */
template <typename Node>
std::string pack_bare_one_refusal(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::string> {
			if constexpr (ba_has_bare_one_refusal<Node, BA>)
				return ba_descriptor<BA, Node>::bare_one_refusal(
					ba_type);
			else return std::nullopt;
		}).value_or(std::string());
}

/**
 * @brief The warning for a bare `1` written at the type @p ba_type where a
 * number is meant (ba_has_bare_one_note), empty where there is none.
 */
template <typename Node>
std::string pack_bare_one_note(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<std::string> {
			if constexpr (ba_has_bare_one_note<Node, BA>)
				return ba_descriptor<BA, Node>::bare_one_note(ba_type);
			else return std::nullopt;
		}).value_or(std::string());
}

/**
 * @brief Whether the bottom and the top of the type @p ba_type are the ends
 * of its order `<` (ba_has_ends_order), as they are unless its owner says
 * otherwise.
 */
template <typename Node>
bool pack_ends_order(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_ends_order<Node, BA>)
				return ba_descriptor<BA, Node>::ends_order(ba_type);
			else return std::nullopt;
		}).value_or(true);
}

/**
 * @brief The least value of the type @p ba_type in its order, or the
 * @p greatest: 0 and 1, unless its owner says that these are not the ends
 * of the order and gives them (ba_has_order_end).
 */
template <typename Node>
tref pack_order_end(size_t ba_type, bool greatest) {
	tref end = pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_order_end<Node, BA>)
				return ba_descriptor<BA, Node>::order_end(ba_type,
					greatest);
			else return std::nullopt;
		}).value_or(nullptr);
	if (end) return end;
	return greatest ? tree<Node>::_1(ba_type) : tree<Node>::_0(ba_type);
}

/**
 * @brief Whether arithmetic over the type @p ba_type gives a value of that
 * type in both modes of `overflow` (ba_has_keeps_type).
 */
template <typename Node>
bool pack_keeps_type(size_t ba_type) {
	return ba_type && pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_keeps_type<Node, BA>)
				return ba_descriptor<BA, Node>::keeps_type(ba_type);
			else return std::nullopt;
		}).value_or(false);
}

/**
 * @brief The formula that the typed term @p t has a value of the type
 * @p target when it is cast to it under `overflow off`; nullptr when it
 * always has.
 */
template <typename Node>
tref pack_cast_guard(tref t, size_t target) {
	return pack_owner_apply<Node>(target, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_keeps_type<Node, BA>)
				return ba_descriptor<BA, Node>::cast_guard(t, target);
			else return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief The typed tree @p fm with the operators whose meaning depends on how
 * a type reads its bits written over the types the engines know
 * (ba_has_lower_readings), by each BA of the pack that has any. Without
 * @p all those of its terms alone that read a mode in force.
 */
template <typename Node>
result<tref> pack_lower_readings(tref fm, bool all = true) {
	result<tref> r{ fm };
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			if (r.has_value())
				r = ba_descriptor<BA, Node>::lower_readings(r.value(),
					all);
	});
	return r;
}

/// @brief Whether pack_lower_readings rewrites the operator, comparison or test
/// @p x (ba_has_lower_readings).
template <typename Node>
bool pack_lowers(tref x) {
	bool lowers = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			lowers = lowers
				|| ba_descriptor<BA, Node>::lowers(x);
	});
	return lowers;
}

/// @brief Whether the comparison @p x can be one of several that
/// pack_lower_readings wrote for one (ba_has_lower_readings).
template <typename Node>
bool pack_is_lowered_comparison(tref x) {
	bool lowered = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			lowered = lowered
				|| ba_descriptor<BA, Node>::is_lowered_comparison(x);
	});
	return lowered;
}

/**
 * @brief The answer of the engine @p ask, a function from a formula to a
 * `result<tref>`, about the formula @p fm: asked over the types the engines
 * know, and given in the variables of @p fm (ba_has_lower_readings).
 */
template <typename Node, typename Ask>
result<tref> pack_ask_over_carriers(tref fm, Ask&& ask) {
	subtree_map<Node, tref> written;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			fm = ba_descriptor<BA, Node>::carrier_view(fm, written);
	});
	result<tref> r = ask(fm);
	if (written.empty() || !r.has_value() || !r.value()) return r;
	tref answer = r.value();
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			answer = ba_descriptor<BA, Node>::written_view(answer,
				written);
	});
	return r.with_value(answer);
}

/**
 * @brief The tree to print for the typed tree @p fm: the operators
 * pack_lower_readings writes over other types, as the user writes them. Its
 * text reads back to @p fm.
 */
template <typename Node>
tref pack_raise_readings(tref fm) {
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_lower_readings<Node, BA>)
			fm = ba_descriptor<BA, Node>::raise_readings(fm);
	});
	return fm;
}

/**
 * @brief Defines `pack_ba_type_has_<mem>_hook<Node>(ba_type)` for one operator.
 *
 * Answers "does the BA owning this type define this comparison at all", which
 * is what a hook needs in order to stop rather than fall through to another
 * type family's handling when the owner declines to fold. Distinct from asking
 * whether the fold produced a result -- an owner that returns nothing still
 * owns the operator. It resolves the owner through `owns_type(size_t)` rather
 * than a type-tree round-trip, keeping these traits free of ba_types. Also
 * defines the probe `ba_has_<mem>_hook_v<Node, BA>`.
 */
#define TAU_PACK_TRAITS_WFF_HOOK(mem) \
	template <typename Node, typename BA> \
	constexpr bool ba_has_##mem##_hook_v = requires( \
		const tref* ch, tref r) { \
		ba_wff_hooks<BA, Node>::mem(ch, r); \
	}; \
	template <typename Node> \
	bool pack_ba_type_has_##mem##_hook(size_t ba_type) { \
		return pack_owner_apply<Node>(ba_type, []<typename BA>() \
			-> std::optional<bool> { \
				return ba_has_##mem##_hook_v<Node, BA>; \
			}).value_or(false); \
	}

TAU_PACK_TRAITS_WFF_HOOK(wff_lt)
TAU_PACK_TRAITS_WFF_HOOK(wff_nlt)
TAU_PACK_TRAITS_WFF_HOOK(wff_lteq)
TAU_PACK_TRAITS_WFF_HOOK(wff_nlteq)
TAU_PACK_TRAITS_WFF_HOOK(wff_gt)
TAU_PACK_TRAITS_WFF_HOOK(wff_ngt)
TAU_PACK_TRAITS_WFF_HOOK(wff_gteq)
TAU_PACK_TRAITS_WFF_HOOK(wff_ngteq)
TAU_PACK_TRAITS_WFF_HOOK(wff_eq)
TAU_PACK_TRAITS_WFF_HOOK(wff_neq)

#undef TAU_PACK_TRAITS_WFF_HOOK

/**
 * @brief Position of @p name in the comma-separated @p order, or -1.
 *
 * The Boolean-carrier preference order arrives as one string from
 * `-DTAU_BOOL_CARRIERS` (as the macro `TAU_PACK_BOOL_CARRIERS`), so ranking a
 * name means scanning it. Blanks are not skipped; the resolver strips them at
 * configure time.
 * @param order Comma-separated BA type names, most preferred first.
 * @param name The type name to rank.
 * @return The zero-based position of @p name, or -1 when it is absent.
 */
constexpr int ba_carrier_rank(const char* order, const char* name) {
	int rank = 0;
	for (const char* p = order; ; ++rank) {
		const char* q = name;
		while (*p && *p != ',' && *q && *p == *q) ++p, ++q;
		if (!*q && (!*p || *p == ',')) return rank;
		while (*p && *p != ',') ++p;
		if (!*p) return -1;
		++p;
	}
}

/** @brief @p BA's carrier type, defaulting to its type_tree(). */
template <typename Node, typename BA>
tref ba_bool_carrier_type() {
	if constexpr (ba_has_bool_carrier_type<Node, BA>)
		return ba_descriptor<BA, Node>::bool_carrier_type();
	else return ba_descriptor<BA, Node>::type_tree();
}

/** @brief `true` when some BA in @p Node's pack can host a Boolean. */
template <typename Node>
constexpr bool pack_can_host_bool() {
	return []<std::size_t... Is>(std::index_sequence<Is...>) {
		return (ba_can_host_bool_v<Node,
			std::tuple_element_t<Is, typename Node::bas_tuple>>
				|| ...);
	}(std::make_index_sequence<
		std::tuple_size_v<typename Node::bas_tuple>>{});
}

/**
 * @brief The carrier type of the BA of @p Node's pack that declares
 * `can_host_bool`, that @p keep accepts (`keep.template operator()<BA>()`)
 * and that ranks earliest in `TAU_PACK_BOOL_CARRIERS`; pack order decides
 * among the BAs the configured order does not rank. Null when @p keep
 * accepts none.
 *
 * `pack_bool_carrier_type` keeps every candidate; a decision keeps the BAs
 * whose types its formula holds (`formula_bool_carrier_type`).
 */
template <typename Node, typename Keep>
tref pack_bool_carrier_type_among(Keep&& keep) {
	tref out = nullptr;
	int best = -1;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_can_host_bool_v<Node, BA>) {
			static_assert(ba_has_value_constant<Node, BA>,
				"a BA declaring can_host_bool must also build a plain "
				"value with value_constant: core writes carrier bits "
				"with it");
#ifdef TAU_PACK_BOOL_CARRIERS
			constexpr int rank = ba_carrier_rank(
				TAU_PACK_BOOL_CARRIERS,
				ba_descriptor<BA, Node>::type_name);
#else
			constexpr int rank = -1;
#endif
			if (!keep.template operator()<BA>()) return;
			if (rank >= 0 && (best < 0 || rank < best))
				best = rank, out = ba_bool_carrier_type<Node, BA>();
			else if (rank < 0 && best < 0 && !out)
				out = ba_bool_carrier_type<Node, BA>();
		}
	});
	return out;
}

/**
 * @brief The type core builds a plain 0/1 in — an LTL state bit, a program-set selector.
 *
 * Resolution is per pack, not per build: of the BAs declaring `can_host_bool`,
 * the one ranking earliest in `TAU_PACK_BOOL_CARRIERS` wins, and pack order
 * decides when the configured order ranks none of them. So one configured
 * order serves the generated pack and every hand-written one, each resolving
 * to what it actually holds. The names live in the configuration, never here.
 * A decision narrows the choice to the carriers its formula holds
 * (`bool_carrier_type`, `formula_bool_carrier_type`).
 *
 * Never null: a pack with nothing to carry a bit fails the static_assert.
 */
template <typename Node>
tref pack_bool_carrier_type() {
	static_assert(pack_can_host_bool<Node>(),
		"no BA in this pack declares can_host_bool, so core has no type "
		"to build a plain 0 or 1 in");
	return pack_bool_carrier_type_among<Node>(
		[]<typename BA>() { return true; });
}

/**
 * @brief Ask the BA owning @p ba_type_id to eliminate a quantifier over @p var.
 *
 * `true`/`false` answer satisfiability of the quantified @p body; `nullopt` says
 * the theory could not decide it, which is also the answer when no BA owns the
 * type or its owner has no theory-specific elimination -- all three fall through
 * to the atomless-BA path, so core needs no third state.
 */
template <typename Node>
std::optional<bool> pack_omcat_qe(size_t ba_type_id, tref var, tref body) {
	return pack_owner_apply<Node>(ba_type_id, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_omcat_qe<Node, BA>)
				return ba_descriptor<BA, Node>::omcat_qe(var, body);
			return std::nullopt;
		});
}

/**
 * @brief Ask the BA owning @p ba_type_id for a quantifier-free formula
 * equivalent to `ex var. body`.
 *
 * The complement of @ref pack_omcat_qe for a body whose truth depends on the
 * other variables (`ex x (a < x && x < b)` is `a < b`), which that capability
 * can only answer "undetermined". nullptr when no BA owns the type, its owner
 * has no residual elimination, or the body is outside what it eliminates.
 */
template <typename Node>
tref pack_omcat_qe_residual(size_t ba_type_id, tref var, tref body) {
	return pack_owner_apply<Node>(ba_type_id, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_omcat_qe_residual<Node, BA>)
				return ba_descriptor<BA, Node>
					::omcat_qe_residual(var, body);
			return nullptr;
		}).value_or(nullptr);
}

/**
 * @brief A constant satisfying @p conj as the value of @p var, from the BA
 * owning @p ba_type_id; nullopt when no owner gives one.
 */
template <typename Node>
std::optional<tref> pack_codegen_witness(size_t ba_type_id, tref var,
	tref conj)
{
	return pack_owner_apply<Node>(ba_type_id, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_codegen_witness<Node, BA>)
				return ba_descriptor<BA, Node>
					::codegen_witness(var, conj);
			return std::nullopt;
		});
}

/**
 * @brief `true` when the BA owning @p ba_type_id declares a codegen witness.
 *
 * A capability-existence probe, the same shape as @c pack_type_is_non_aba_omcat:
 * codegen consumers that must decide *ahead of calling* @c pack_codegen_witness
 * whether an owner can answer at all (rather than discovering it per-edge as a
 * `nullopt`) ask this instead of naming the BA that happens to implement it.
 */
template <typename Node>
bool pack_type_has_codegen_witness(size_t ba_type_id) {
	return pack_owner_apply<Node>(ba_type_id, []<typename BA>()
		-> std::optional<bool> {
			return ba_has_codegen_witness<Node, BA>;
		}).value_or(false);
}

/**
 * @brief The constant @p c as the text a generated program holds, from the BA
 * it belongs to; nullopt when that BA writes none for it, and its error when
 * writing one failed. @ref pack_codegen_constant reads it back.
 */
template <typename Node>
result<std::optional<std::string>> pack_codegen_constant_text(
	const typename Node::constant& c)
{
	return std::visit([](const auto& x) -> result<std::optional<std::string>> {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (ba_has_codegen_constant<Node, BA>)
			return ba_descriptor<BA, Node>::codegen_constant_text(x);
		else return result<std::optional<std::string>>(
			std::optional<std::string>{});
	}, c);
}

/**
 * @brief The constant of the type @p type_tree that @ref
 * pack_codegen_constant_text wrote as @p text; nullopt when the plugin of the type
 * writes none, or not this text.
 */
template <typename Node>
std::optional<typename Node::constant> pack_codegen_constant(tref type_tree,
	const std::string& text)
{
	std::optional<typename Node::constant> out;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_codegen_constant<Node, BA>) {
			if (out || !ba_descriptor<BA, Node>::matches_type(type_tree))
				return;
			if (auto x = ba_descriptor<BA, Node>
				::codegen_constant(type_tree, text))
					out.emplace(std::move(*x));
		}
	});
	return out;
}

/**
 * @brief The type tree of the pack BA named @p family: its default tree, or
 *        `type_tree_for(*param)` when @p param names a parameterized
 *        instance. nullptr when no pack member answers to the name, or when
 *        a parameter is given for a family that declares none.
 *
 * An emitted artifact's main resolves its baked ba-type table through this,
 * so a reduced pack works as long as it contains the families the spec uses.
 */
template <typename Node>
tref pack_type_tree(const std::string& family,
	std::optional<unsigned short> param = std::nullopt)
{
	tref out = nullptr;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_descriptor_v<Node, BA>) {
			if (out) return;
			if constexpr (ba_has_other_families<Node, BA>)
				if (param && family != ba_descriptor<BA, Node>::type_name)
			{
				// Asked by writing the type back, since a name may
				// hold numbers (`float[8,8]`) and no list has them all.
				tref t = ba_descriptor<BA, Node>
					::family_type_tree(family, *param);
				if (ba_descriptor<BA, Node>::family_name(t) == family)
					out = t;
				return;
			}
			if (family != ba_descriptor<BA, Node>::type_name) return;
			if constexpr (ba_has_type_tree_for<Node, BA>)
				out = param
					? ba_descriptor<BA, Node>::type_tree_for(*param)
					: ba_descriptor<BA, Node>::type_tree();
			else if (!param) out = ba_descriptor<BA, Node>::type_tree();
		}
	});
	return out;
}

/**
 * @brief `true` when the BA owning @p ba_type names a parameterized family
 *        but @p type_tree carries no parameter of its own.
 *
 * pack_type_family_param answers `{name, nullopt}` alike for an
 * unparameterized owner and a bare parameterized one; this tells the two
 * apart. @p type_tree is taken separately from @p ba_type for the same
 * reason as pack_term_is_blasteable's @p term: this header must not depend
 * on tree<Node>.
 */
template <typename Node>
bool pack_type_family_incomplete(size_t ba_type, tref type_tree) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<bool> {
			if constexpr (ba_has_type_tree_for<Node, BA>)
				return !ba_descriptor<BA, Node>::type_param(type_tree)
					.has_value();
			return std::nullopt;
		}).value_or(false);
}

/**
 * @brief The parameter (width) of the type @p ba_type whose tree is
 * @p type_tree: nullopt when the owner has no parameterized family or the
 * type is its bare family.
 */
template <typename Node>
std::optional<unsigned short> pack_type_width(size_t ba_type, tref type_tree) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<unsigned short> {
			if constexpr (ba_has_type_tree_for<Node, BA>)
				return ba_descriptor<BA, Node>::type_param(type_tree);
			return std::nullopt;
		});
}

/**
 * @brief The type id of the member of width @p width of the family of
 * @p ba_type; nullopt when the owner has no parameterized family.
 */
template <typename Node>
std::optional<size_t> pack_type_with_width(size_t ba_type, unsigned short width) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<size_t> {
			if constexpr (ba_has_other_families<Node, BA>)
				return ba_descriptor<BA, Node>::type_id_like(
					ba_type, width);
			else if constexpr (ba_has_type_tree_for<Node, BA>)
				return ba_descriptor<BA, Node>::type_id_for(width);
			return std::nullopt;
		});
}

/**
 * @brief The type of width @p width of the algebra of @p ba_type that reads
 * its bits as signed numbers, or as unsigned ones when not @p is_signed; the
 * width of the family of @p ba_type when its owner has only that one.
 */
template <typename Node>
std::optional<size_t> pack_type_of_reading(size_t ba_type, bool is_signed,
	unsigned short width)
{
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<size_t> {
			if constexpr (ba_has_other_families<Node, BA>)
				return is_signed
					? ba_descriptor<BA, Node>::signed_type_id(width)
					: ba_descriptor<BA, Node>::unsigned_type_id(width);
			else if constexpr (ba_has_type_tree_for<Node, BA>)
				return ba_descriptor<BA, Node>::type_id_for(width);
			return std::nullopt;
		});
}

/**
 * @brief The largest width the owner of @p ba_type allows a term under
 * `overflow off` (ba_has_max_width), 0xffff when it sets none.
 */
template <typename Node>
size_t pack_type_max_width(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, [&]<typename BA>()
		-> std::optional<size_t> {
			if constexpr (ba_has_max_width<Node, BA>)
				return ba_descriptor<BA, Node>::max_width();
			return std::nullopt;
		}).value_or(0xffff);
}

/**
 * @brief The pack family name and parameter of @p type_tree, from its owner.
 *
 * The inverse of @c pack_type_tree, used at emission time to spell a
 * registry entry the artifact can replay. nullopt when no pack member owns
 * the tree (a reserved core type, or a syntactic type no BA answers to).
 */
template <typename Node>
std::optional<std::pair<std::string, std::optional<unsigned short>>>
pack_type_family_param(tref type_tree) {
	std::optional<std::pair<std::string, std::optional<unsigned short>>> out;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_descriptor_v<Node, BA>) {
			if (out || !ba_descriptor<BA, Node>::matches_type(type_tree))
				return;
			std::optional<unsigned short> param;
			if constexpr (ba_has_type_tree_for<Node, BA>)
				param = ba_descriptor<BA, Node>::type_param(type_tree);
			if constexpr (ba_has_other_families<Node, BA>)
				out = {{ba_descriptor<BA, Node>::family_name(type_tree),
					param}};
			else out = {{ba_descriptor<BA, Node>::type_name, param}};
		}
	});
	return out;
}

/**
 * @brief Whether @p src is a truncated literal of the BA owning @p type_tree.
 *
 * nullopt when no BA owns the type or the owner does not classify
 * truncation; a definite `false` means the owner looked and found the
 * literal complete, which is not the same answer. By tree, not id: the REPL
 * asks while a literal is still being typed, before any id exists.
 */
template <typename Node>
std::optional<bool> pack_literal_incomplete(tref type_tree,
	const std::string& src)
{
	if (!type_tree) return std::nullopt;
	std::optional<bool> out;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_literal_incomplete<Node, BA>)
			if (!out && ba_descriptor<BA, Node>::matches_type(type_tree))
				out = ba_descriptor<BA, Node>::literal_incomplete(src);
	});
	return out;
}

/**
 * @brief What a constant of the type @p type_tree is, in the words of the BA
 * that owns it, or "" when no BA has the type or that BA does not say.
 */
template <typename Node>
std::string pack_constant_form(tref type_tree) {
	std::string out;
	if (!type_tree) return out;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_constant_form<Node, BA>)
			if (out.empty()
				&& ba_descriptor<BA, Node>::matches_type(type_tree))
				out = ba_descriptor<BA, Node>::constant_form(type_tree);
	});
	return out;
}

/**
 * @brief `true` when the BA owning @p ba_type is one whose outputs a system
 *        can always satisfy on its own.
 *
 * A claim about the algebra, not about a formula -- "the system can meet
 * `o = p` by setting its output to `p`" -- which is why the capability is a
 * flag. It lets a pure-output formula take existential feasibility instead of
 * the safety fixpoint.
 */
template <typename Node>
bool pack_type_output_always_satisfiable(size_t ba_type) {
	return pack_owner_apply<Node>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_output_always_satisfiable_v<Node, BA>;
		}).value_or(false);
}

/**
 * @brief The spec of every option the BAs of @p Node's pack declare, in pack
 * order.
 *
 * Several widths of one parameterized type declare one set, so each name
 * appears once.
 */
template <typename Node>
const std::vector<option_spec>& pack_ba_option_specs() {
	static const std::vector<option_spec> specs = [] {
		std::vector<option_spec> out;
		pack_visit_all<Node>([&]<typename BA>() {
			if constexpr (ba_has_options<Node, BA>) {
				const option_set& set =
					ba_descriptor<BA, Node>::declared_options();
				for (const option_spec& spec : set.options) {
					bool seen = false;
					for (const option_spec& o : out)
						if (o.name == spec.name) {
							seen = true;
							break;
						}
					if (!seen) out.push_back(spec);
				}
			}
		});
		return out;
	}();
	return specs;
}

/// The spec of the BA option @p name of @p Node's pack, or null.
template <typename Node>
const option_spec* pack_find_ba_option(std::string_view name) {
	for (const option_spec& spec : pack_ba_option_specs<Node>())
		if (spec.name == name) return &spec;
	return nullptr;
}

/// `true` when a BA of @p Node's pack names its options `<prefix>-<name>`.
template <typename Node>
bool pack_has_option_prefix(const std::string& prefix) {
	bool found = false;
	pack_visit_all<Node>([&]<typename BA>() {
		if constexpr (ba_has_descriptor_v<Node, BA>)
			if (ba_option_prefix<Node, BA>() == prefix) found = true;
	});
	return found;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_PACK_TRAITS_H__
