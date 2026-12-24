// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ba_descriptor.h
 * @brief Compile-time interface through which core reaches a Boolean algebra.
 *
 * Each BA specializes `ba_descriptor<BA, Node>` with the mandatory surface
 * listed by `ba_descriptor_complete`. Generic code asks a descriptor what a BA
 * can do; it never tests for a BA by name. Capabilities beyond the mandatory
 * surface are optional and probed with `requires`.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_H__

#include <compare>
#include <concepts>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "splitter_types.h"
#include "tau_diagnostics.h"
#include "utility/options.h"
#include "utility/tree.h"
#include "utility/tree_types.h"

namespace idni::tau_lang {

/**
 * @brief Descriptor of Boolean algebra @p BA as seen from node type @p Node.
 *
 * Specialize in the BA's own `<ba>_descriptor.tmpl.h`. The primary template is
 * left undefined so an unspecialized BA fails where it is used.
 */
template <typename BA, typename Node>
struct ba_descriptor;

/**
 * @brief Per-BA hook extensions; specialize in `<ba>_ba_hooks_ext.tmpl.h`.
 *
 * Unlike ba_descriptor these primaries are defined and empty, so a BA that
 * defines no hook of a given kind needs no specialization at all: the folds
 * probe for each member with `requires` and skip a BA that lacks it.
 */
template <typename BA, typename Node>
struct ba_term_hooks {};

/// @brief Per-BA formula hook extensions; see ba_term_hooks.
template <typename BA, typename Node>
struct ba_wff_hooks {};

/** @brief `true` when @p BA has a descriptor for @p Node. */
template <typename Node, typename BA>
constexpr bool ba_has_descriptor_v = requires {
	{ ba_descriptor<BA, Node>::type_name }
		-> std::convertible_to<const char*>;
};

/**
 * @brief `true` when @p BA's descriptor content-hashes its own constants.
 *
 * Optional capability: `node::hashit()` (tau_tree_node.tmpl.h) visits a
 * ba_constant's value and, for whichever alternative it holds, prefers
 * `hash_constant` over `std::hash<BA>` when the owning BA declares it. Most
 * BAs need nothing here because `std::hash<BA>` is already content-derived;
 * bv declares it because the default `std::hash<cvc5::Term>` is the term's
 * creation id, not its content (GitHub #89 -- see hash_bv_constant in
 * backends/cvc5/cvc5.h). Like `print_constant`, this is probed at the point
 * of use rather than folded in ba_pack_traits.h, since a variant visit
 * already names the one BA to ask.
 */
template <typename Node, typename BA>
constexpr bool ba_has_hash_constant_v = requires(const BA& x) {
	ba_descriptor<BA, Node>::hash_constant(x);
};

/**
 * @brief `true` unless @p BA declares a `hash_constant` whose result is not
 * `std::uint64_t`. A `size_t` hash keeps 32 bits on wasm32 and would give
 * another constant order there.
 */
template <typename Node, typename BA>
constexpr bool ba_hash_constant_well_typed_v = [] {
	if constexpr (ba_has_hash_constant_v<Node, BA>)
		return std::is_same_v<decltype(ba_descriptor<BA, Node>::hash_constant(
			std::declval<const BA&>())), std::uint64_t>;
	else return true;
}();

/*
 * One concept per optional capability, all `<Node, BA>`.
 *
 * A fold, a consumer and the conformance test ask the same name, so a
 * capability's spelling lives in exactly one place. A member-function
 * capability is present when the call is well-formed with the argument
 * types core passes; a flag capability is read through its `_v` variable,
 * so a declared `false` is honoured rather than taken as "present".
 * docs/adding_base_bas.md lists each member with its resolution rule.
 */
/// @brief @p BA decides a whole formula of its types with its own `solve(f)`,
/// a `result` whose value is the solution or nullopt when there is none, and
/// whose error is why it could not try.
template <typename Node, typename BA>
concept ba_has_solve = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) { ba_descriptor<BA, Node>::solve(f); };

/// @brief @p BA solves a formula for an extreme model:
/// `solve_extreme(f, maximum)`.
template <typename Node, typename BA>
concept ba_has_solve_extreme = ba_has_descriptor_v<Node, BA>
	&& requires(tref f, bool maximum) {
		ba_descriptor<BA, Node>::solve_extreme(f, maximum); };

/// @brief @p BA tells whether it can decide a formula: `can_solve(f)`.
template <typename Node, typename BA>
concept ba_has_can_solve = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::can_solve(f) }
			-> std::convertible_to<bool>; };

/// A history-independent total order of constants for selecting an atomless
/// witness. A BA whose literal spelling is ambiguous or depends on the session
/// supplies this hook; otherwise its literal text orders its values.
template <typename Node, typename BA>
concept ba_has_witness_order = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x, const BA& y) {
		{ ba_descriptor<BA, Node>::witness_order(x, y) }
			-> std::convertible_to<std::weak_ordering>; };

/// @brief @p BA gives a definite satisfiability answer, nullopt when unknown:
/// `sat_status(f)`.
template <typename Node, typename BA>
concept ba_has_sat_status = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::sat_status(f) }
			-> std::convertible_to<std::optional<bool>>; };

/// @brief @p BA rewrites a formula before solving: `preprocess(f)`, an error
/// naming why it failed.
template <typename Node, typename BA>
concept ba_has_preprocess = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::preprocess(f) }
			-> std::same_as<result<tref>>; };

/// @brief @p BA eliminates its quantified variables tested only against
/// constants by a finite case split: `case_split_quantifiers(f)`.
template <typename Node, typename BA>
concept ba_has_case_split_quantifiers = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::case_split_quantifiers(f) }
			-> std::convertible_to<tref>; };

/// @brief @p BA substitutes its existential variables a total definition
/// determines: `eliminate_definitional_existentials(f)`.
template <typename Node, typename BA>
concept ba_has_eliminate_definitional_existentials = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::eliminate_definitional_existentials(f) }
			-> std::convertible_to<tref>; };

/// @brief @p BA elaborates its arithmetic atoms to an overflow-free width:
/// `widen_arithmetic(f)`, an error naming why it failed.
template <typename Node, typename BA>
concept ba_has_widen_arithmetic = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::widen_arithmetic(f) }
			-> std::same_as<result<tref>>; };

/// @brief @p BA caps the parameter of its types: `max_width()`, the largest
/// width `overflow off` may give a term of a type of @p BA.
template <typename Node, typename BA>
concept ba_has_max_width = ba_has_descriptor_v<Node, BA>
	&& requires() {
		{ ba_descriptor<BA, Node>::max_width() }
			-> std::convertible_to<size_t>; };

/// @brief @p BA reports whether its widening is on: `widening_state()`.
template <typename Node, typename BA>
concept ba_has_widening_state = ba_has_descriptor_v<Node, BA>
	&& requires() {
		{ ba_descriptor<BA, Node>::widening_state() }
			-> std::convertible_to<bool>; };

/// @brief @p BA holds the construction-time folds its widening pass would
/// read differently until that pass runs: `widening_holds_folds()` for the
/// folds whose value depends on the width (a complement, the top element),
/// and `widening_exceeds_type(t)` for those exact only when the term `t`
/// fits its type.
template <typename Node, typename BA>
concept ba_has_widening_fold_gate = ba_has_descriptor_v<Node, BA>
	&& requires(tref t) {
		{ ba_descriptor<BA, Node>::widening_holds_folds() }
			-> std::convertible_to<bool>;
		{ ba_descriptor<BA, Node>::widening_exceeds_type(t) }
			-> std::convertible_to<bool>; };

/// @brief @p BA computes every formula at the width of its types while an
/// object of `own_width_scope` lives: the folds that wait for its widening
/// pass are made, and the pass changes nothing.
template <typename Node, typename BA>
concept ba_has_own_width_scope = ba_has_descriptor_v<Node, BA>
	&& requires() { typename ba_descriptor<BA, Node>::own_width_scope; };

/// @brief @p BA computes formulas as if no `own_width_scope` lived while an
/// object of `outside_own_width_scope` does.
template <typename Node, typename BA>
concept ba_has_outside_own_width_scope = ba_has_descriptor_v<Node, BA>
	&& requires() {
		typename ba_descriptor<BA, Node>::outside_own_width_scope; };

/// @brief @p BA gives atoms computed at the width of their types a shape that
/// its widening leaves as it is: `pin_atom_widths(f)`.
template <typename Node, typename BA>
concept ba_has_pin_atom_widths = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::pin_atom_widths(f) }
			-> std::same_as<result<tref>>; };

/// @brief @p BA has a switch for its preprocessing pass: `set_preprocessing(b)`.
template <typename Node, typename BA>
concept ba_has_set_preprocessing = ba_has_descriptor_v<Node, BA>
	&& requires(bool b) { ba_descriptor<BA, Node>::set_preprocessing(b); };

/// @brief @p BA tells whether its pass can still make progress on a formula:
/// `formula_is_preprocessable(f)`.
template <typename Node, typename BA>
concept ba_has_formula_is_preprocessable = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::formula_is_preprocessable(f) }
			-> std::convertible_to<bool>; };

/// @brief @p BA tells whether its pass left a shape that closing would make
/// expensive: `has_preprocessing_residue(f)`.
template <typename Node, typename BA>
concept ba_has_preprocessing_residue = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::has_preprocessing_residue(f) }
			-> std::convertible_to<bool>; };

/// @brief @p BA tells whether a term with an arithmetic operator can be
/// blasted: `term_is_blasteable(t)`.
template <typename Node, typename BA>
concept ba_has_term_is_blasteable = ba_has_descriptor_v<Node, BA>
	&& requires(tref t) {
		{ ba_descriptor<BA, Node>::term_is_blasteable(t) }
			-> std::convertible_to<bool>; };

/// @brief @p BA keeps its grammar in step with core's var/charvar mode:
/// `set_charvar(b)`.
template <typename Node, typename BA>
concept ba_has_set_charvar = ba_has_descriptor_v<Node, BA>
	&& requires(bool b) { ba_descriptor<BA, Node>::set_charvar(b); };

/// @brief @p BA has its own component-factoring switch:
/// `set_ba_component_factoring(b)` and `ba_component_factoring_enabled()`.
template <typename Node, typename BA>
concept ba_has_component_factoring = ba_has_descriptor_v<Node, BA>
	&& requires(bool b) {
		ba_descriptor<BA, Node>::set_ba_component_factoring(b);
		{ ba_descriptor<BA, Node>::ba_component_factoring_enabled() }
			-> std::convertible_to<bool>; };

/// @brief @p BA caps the decided rows it keeps pinned:
/// `set_ba_decision_pins(n)` sets the cap and `ba_decision_pins()` reads
/// its effective value.
template <typename Node, typename BA>
concept ba_has_decision_pins = ba_has_descriptor_v<Node, BA>
	&& requires(size_t n) {
		ba_descriptor<BA, Node>::set_ba_decision_pins(n);
		{ ba_descriptor<BA, Node>::ba_decision_pins() }
			-> std::convertible_to<size_t>; };

/// @brief @p BA has options. `declared_options()` gives the set, each name
/// `<prefix>-<name>` (see @ref ba_option_prefix). `bind_options(repo)` binds
/// each option to its field after the pack declares the set.
template <typename Node, typename BA>
concept ba_has_options = ba_has_descriptor_v<Node, BA>
	&& requires(options_repository& repo) {
		{ ba_descriptor<BA, Node>::declared_options() }
			-> std::same_as<const option_set&>;
		{ ba_descriptor<BA, Node>::bind_options(repo) }
			-> std::same_as<result<void>>; };

/// @brief @p BA gives the default zero of its type @p t when it is not `bf_f`:
/// `zero_constant(t)`.
template <typename Node, typename BA>
concept ba_has_zero_constant = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t) {
		{ ba_descriptor<BA, Node>::zero_constant(t) }
			-> std::convertible_to<tref>; };

/// @brief @p BA builds a constant of type @p t holding the integer @p v:
/// `value_constant(t, v)`, nullptr when @p v is not a value of @p t.
template <typename Node, typename BA>
concept ba_has_value_constant = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, size_t v) {
		{ ba_descriptor<BA, Node>::value_constant(t, v) }
			-> std::convertible_to<tref>; };

/// A finite Boolean algebra of n = modular_width atoms (0 for a type that is
/// not), atom i of weight 2^i: its values are the integers 0 .. 2^n - 1, the
/// Boolean operators acting bitwise. Its arithmetic, where it has any, is
/// documented at ba_arith_ops_v.
/// modular_bits reads the value of a constant as n binary digits, most
/// significant first, so digit n-1-i tells whether atom i lies below it
/// (nullopt when it holds none); modular_constant builds the constant of such
/// digits (nullptr when they are not n binary digits).
template <typename Node, typename BA>
concept ba_has_modular_bits = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, tref c, std::string_view bits) {
		{ ba_descriptor<BA, Node>::modular_width(t) }
			-> std::convertible_to<size_t>;
		{ ba_descriptor<BA, Node>::modular_bits(t, c) }
			-> std::convertible_to<std::optional<std::string>>;
		{ ba_descriptor<BA, Node>::modular_constant(t, bits) }
			-> std::convertible_to<tref>; };

/// The type @p t has finitely many values, which @p BA lists in a fixed
/// order: `first_value(t)` is the first, as a bf constant, and
/// `next_value(t, c)` the one after the value @p c it listed, nullptr after
/// the last; nullopt when @p c is no value it lists. A type whose algebra
/// lacks the capability, or for which first_value is nullptr, is not listed.
template <typename Node, typename BA>
concept ba_has_value_enumeration = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, tref c) {
		{ ba_descriptor<BA, Node>::first_value(t) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::next_value(t, c) }
			-> std::convertible_to<std::optional<tref>>; };

/// decide_closed decides a closed formula over the type whatever its
/// quantifier prefix, with no quantifier eliminated first: true when it
/// holds, false when not, nullopt when undecided (the formula not the
/// owner's, the decision out of budget). A failure that has a cause (a
/// refusal, a translation error) is the result's error, so the caller can
/// report it rather than an undecided answer.
template <typename Node, typename BA>
concept ba_has_closed_decision = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::decide_closed(f) }
			-> std::same_as<result<std::optional<bool>>>; };

/// decides_closed_across_types (a static constexpr bool, true): decide_closed
/// also decides a closed formula whose variables and streams are of several
/// types of the owner at once, as bv decides one over several widths. An
/// owner without it is asked only formulas over one of its types.
template <typename Node, typename BA>
concept ba_has_closed_decision_across_types = ba_has_closed_decision<Node, BA>
	&& requires { requires ba_descriptor<BA, Node>::decides_closed_across_types; };

/// decide_closed_linear decides a closed formula over the type whose
/// arithmetic is linear, by a decision suited to that content: true when it
/// holds, false when not, nullopt when undecided. As for decide_closed, a
/// failure that has a cause is the result's error.
template <typename Node, typename BA>
concept ba_has_closed_linear_decision = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::decide_closed_linear(f) }
			-> std::same_as<result<std::optional<bool>>>; };

/// decide_closed_quick decides as decide_closed does, within a small amount of
/// work that is counted and not timed: nullopt when that is not enough.
template <typename Node, typename BA>
concept ba_has_closed_quick_decision = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::decide_closed_quick(f) }
			-> std::same_as<result<std::optional<bool>>>; };

/// Which decision of a closed formula a caller poses: the owner's closed
/// decision, its decision for content whose arithmetic is linear, or the one
/// that gives up after a little work.
enum class closed_decision { plain, linear, quick };

/// decide_ground decides a formula without variables, streams or temporal
/// operators whose constants are all of the type, which simplification leaves
/// standing when the type cannot decide its comparisons one at a time: true
/// when it holds, false when not, nullopt when undecided.
template <typename Node, typename BA>
concept ba_has_ground_decision = ba_has_descriptor_v<Node, BA>
	&& requires(tref f) {
		{ ba_descriptor<BA, Node>::decide_ground(f) }
			-> std::convertible_to<std::optional<bool>>; };

/// The type's values, read by = and the order comparisons, form a dense
/// linear order without endpoints; dense_order_compare orders two constants
/// (-1, 0, 1), nullopt when either is not a point of the order, and
/// dense_order_between gives a point above `lo` and below `hi` (either
/// nullptr for no bound), nullptr when a bound is not a point.
template <typename Node, typename BA>
concept ba_has_dense_order = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, tref a, tref b) {
		{ ba_descriptor<BA, Node>::dense_order_compare(t, a, b) }
			-> std::convertible_to<std::optional<int>>;
		{ ba_descriptor<BA, Node>::dense_order_between(t, a, b) }
			-> std::convertible_to<tref>; };

/// term_is_domain_element: the term `t` denotes a value of the type's
/// variables for every assignment of its free variables, so `x = t` has a
/// witness. Every term of a Boolean algebra does; a type whose variables
/// range over less than its terms denote declares it.
template <typename Node, typename BA>
concept ba_has_term_is_domain_element = ba_has_descriptor_v<Node, BA>
	&& requires(size_t ty, tref t) {
		{ ba_descriptor<BA, Node>::term_is_domain_element(ty, t) }
			-> std::convertible_to<bool>; };

/// order_is_total: the type's `<` is a total order between the terms `a`
/// and `b`, so `a <= b` is `!(b < a)`. A lattice order is not: over the
/// powerset of {1,2}, `!({1} <= {2})` holds and `{2} < {1}` does not.
template <typename Node, typename BA>
concept ba_has_order_is_total = ba_has_descriptor_v<Node, BA>
	&& requires(size_t ty, tref a, tref b) {
		{ ba_descriptor<BA, Node>::order_is_total(ty, a, b) }
			-> std::convertible_to<bool>; };

/// The type's constants can name values the specification leaves open, as
/// a dense order's named endpoints (`{c}`, `{[a, +inf)}`): constant_names
/// gives those names, nullopt for a node that is no constant of the type.
template <typename Node, typename BA>
concept ba_has_constant_names = ba_has_descriptor_v<Node, BA>
	&& requires(tref c) {
		{ ba_descriptor<BA, Node>::constant_names(c) }
			-> std::convertible_to<std::optional<std::vector<std::string>>>; };

/// The type's constants are Boolean functions of named atoms, as sbf's of
/// its variables: constant_atoms gives the atoms of a constant, each as a
/// constant of the type, in the type's canonical order of atoms; nullopt
/// for a node that is no constant of the type. The least value of an
/// uninterpreted constant of such a type is read over these atoms
/// (choose_constant_values).
template <typename Node, typename BA>
concept ba_has_constant_atoms = ba_has_descriptor_v<Node, BA>
	&& requires(tref c) {
		{ ba_descriptor<BA, Node>::constant_atoms(c) }
			-> std::convertible_to<std::optional<std::vector<tref>>>; };

/// The type's constants are Boolean functions of named letters, as sbf's of
/// its variables: constant_letters gives the names a constant depends on,
/// letter_constant the constant that is one letter, constant_at_letters a
/// constant with its letters x1 .. xk at 0 or 1, and constant_with_letters
/// one with its letters renamed.
template <typename Node, typename BA>
concept ba_has_letters = ba_has_descriptor_v<Node, BA>
	&& requires(tref c, const std::vector<bool>& bits,
		const std::string& name,
		const std::map<std::string, std::string>& to)
	{
		{ ba_descriptor<BA, Node>::constant_letters(c) }
			-> std::convertible_to<std::set<std::string>>;
		{ ba_descriptor<BA, Node>::letter_constant(name) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::constant_at_letters(c, bits) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::constant_with_letters(c, to) }
			-> std::convertible_to<tref>;
	};

/// A constant of the type can be a constant symbol rather than a value, as
/// a qlt named point `{c}`: constant_symbol gives the name of the
/// uninterpreted constant it is (`<:c>` of the type), nullopt for a value or
/// a node that is no constant of the type.
template <typename Node, typename BA>
concept ba_has_constant_symbol = ba_has_descriptor_v<Node, BA>
	&& requires(tref c) {
		{ ba_descriptor<BA, Node>::constant_symbol(c) }
			-> std::convertible_to<std::optional<std::string>>; };

/// @brief @p BA names which of its types carries a plain 0/1 when that is
/// not its `type_tree()`: `bool_carrier_type()`.
template <typename Node, typename BA>
concept ba_has_bool_carrier_type = ba_has_descriptor_v<Node, BA>
	&& requires {
		{ ba_descriptor<BA, Node>::bool_carrier_type() }
			-> std::convertible_to<tref>; };

/// The points of a dense order that stand for all of its points in a
/// formula over its constants: dense_order_candidates gives one point of
/// each cell the endpoints of the constants of the formula cut the order
/// into, simplest first; nullopt when it cannot list them.
template <typename Node, typename BA>
concept ba_has_dense_order_candidates = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, tref f) {
		{ ba_descriptor<BA, Node>::dense_order_candidates(t, f) }
			-> std::convertible_to<std::optional<std::vector<tref>>>; };

/// @brief The values of @p BA are infinitely many points that only `=` and
/// `!=` compare (str): `fresh_point(ba_type, used)` is the least one, in an
/// order of the owner's choice, that differs from each constant of @p used,
/// nullptr when one of them is no constant of the type. Its typed 0 is the
/// point given for no constant, its typed 1 the one given for that. A type
/// that is no Boolean algebra declares this or an order (ba_has_dense_order),
/// so core takes a type with it for one whose points have no order.
template <typename Node, typename BA>
concept ba_has_fresh_point = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, const std::vector<tref>& u) {
		{ ba_descriptor<BA, Node>::fresh_point(t, u) }
			-> std::convertible_to<tref>; };

/// @brief @p BA decides a quantifier over its own theory for every value of
/// the other variables, nullopt when that depends on them:
/// `omcat_qe(var, body)`, body a conjunction under `ex var` or a
/// wff_ex/wff_all node binding var itself. A binder of another variable at
/// the top of body is one of its conjuncts, never the quantifier asked about.
template <typename Node, typename BA>
concept ba_has_omcat_qe = ba_has_descriptor_v<Node, BA>
	&& requires(tref v, tref b) {
		{ ba_descriptor<BA, Node>::omcat_qe(v, b) }
			-> std::convertible_to<std::optional<bool>>; };

/// A quantifier-free formula equivalent to `ex var. body` over the other
/// variables, or nullptr when the theory cannot eliminate var that way.
template <typename Node, typename BA>
concept ba_has_omcat_qe_residual = ba_has_descriptor_v<Node, BA>
	&& requires(tref v, tref b) {
		{ ba_descriptor<BA, Node>::omcat_qe_residual(v, b) }
			-> std::convertible_to<tref>; };

/// @brief @p BA finds a constant that satisfies a condition on a variable, for
/// a generated program to hold; nullopt when it cannot:
/// `codegen_witness(var, conj)`.
template <typename Node, typename BA>
concept ba_has_codegen_witness = ba_has_descriptor_v<Node, BA>
	&& requires(tref v, tref c) {
		{ ba_descriptor<BA, Node>::codegen_witness(v, c) }
			-> std::convertible_to<std::optional<tref>>; };

/// @brief @p BA writes a constant into a generated program and reads it back
/// there: `codegen_constant_text(x)`, nullopt when it has no text for @p x and
/// an error when writing one failed, and `codegen_constant(type_tree, text)`,
/// nullopt for a text it did not write.
template <typename Node, typename BA>
concept ba_has_codegen_constant = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x, tref t, const std::string& s) {
		{ ba_descriptor<BA, Node>::codegen_constant_text(x) }
			-> std::convertible_to<
				result<std::optional<std::string>>>;
		{ ba_descriptor<BA, Node>::codegen_constant(t, s) }
			-> std::convertible_to<std::optional<BA>>; };

/// @brief @p BA tells whether a partly typed literal is truncated rather
/// than malformed, so the REPL keeps reading: `literal_incomplete(src)`.
template <typename Node, typename BA>
concept ba_has_literal_incomplete = ba_has_descriptor_v<Node, BA>
	&& requires(const std::string& s) {
		{ ba_descriptor<BA, Node>::literal_incomplete(s) }
			-> std::convertible_to<bool>; };

/// @brief @p BA says what a constant of a type of its is, for the message
/// that refuses a text as one: `constant_form(type)`, a phrase such as
/// "a number from 0 to 15".
template <typename Node, typename BA>
concept ba_has_constant_form = ba_has_descriptor_v<Node, BA>
	&& requires(tref t) {
		{ ba_descriptor<BA, Node>::constant_form(t) }
			-> std::convertible_to<std::string>; };

/**
 * @brief `true` when the value of a constant of @p BA can depend on the
 * uninterpreted constants it reads: `zero_condition(x)` gives the formula
 * over them under which @p x is zero, nullopt when @p x reads none, or the
 * error of a condition it cannot give.
 *
 * Optional capability: an uninterpreted constant is one symbol of the
 * signature, so a constant reading it is zero or not according to its value,
 * and core puts that condition in place of `{x} = 0` instead of deciding the
 * constant with the value chosen afresh. Probed at the point of use; absent
 * means no constant of @p BA reads one.
 */
template <typename Node, typename BA>
concept ba_has_zero_condition = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x) {
		{ ba_descriptor<BA, Node>::zero_condition(x) }
			-> std::same_as<result<std::optional<tref>>>; };

/**
 * @brief `true` when a constant of @p BA can be 0 or 1 according to the
 * values of the uninterpreted constants it reads: `one_condition(x)` gives
 * the formula over them under which @p x is 1 when @p x is 0 otherwise,
 * nullopt for any other constant.
 *
 * Optional capability: core rewrites a comparison that reads such a
 * constant into the case split on that condition, which the formula around
 * the comparison then reads. Probed at the point of use.
 */
template <typename Node, typename BA>
concept ba_has_one_condition = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x) {
		{ ba_descriptor<BA, Node>::one_condition(x) }
			-> std::same_as<result<std::optional<tref>>>; };

/// A BA whose constants can contain parameterized formulas applies a tree
/// transformation to their contents, returning a new value only on change.
template <typename Node, typename BA>
concept ba_has_parameter_formulas = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x) {
		{ ba_descriptor<BA, Node>::map_parameter_formulas(x, std::identity{}) }
			-> std::same_as<std::optional<BA>>; };

/**
 * @brief `true` when @p BA can tell whether a constant is exact.
 *
 * Optional capability: a constant whose value depends on an unknown part (qlt's
 * named endpoints) may be an over-approximation, and folding two constants
 * into such a value would decide comparisons the operands do not decide. Core
 * keeps the operation as a term when `exact_constant` answers false, and leaves
 * the comparison of such a constant with 0 or 1 to the owner's `=`/`!=` hooks,
 * keeping it when they decline. Probed at
 * the point of use, like `print_constant`; absent means every constant is
 * exact.
 */
template <typename Node, typename BA>
concept ba_has_exact_constant = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x) {
		{ ba_descriptor<BA, Node>::exact_constant(x) }
			-> std::convertible_to<bool>; };

/// @brief @p BA renders a constant for Tau when its own `operator<<` does not:
/// `print_constant(os, x)`; probed at the point of use.
template <typename Node, typename BA>
concept ba_has_print_constant = ba_has_descriptor_v<Node, BA>
	&& requires(std::ostream& os, const BA& x) {
		{ ba_descriptor<BA, Node>::print_constant(os, x) }
			-> std::same_as<std::ostream&>; };

/**
 * @brief @p BA reads a bare stream value (an input written without braces)
 * otherwise than the inside of a braced constant: `parse_value(src, t)`.
 *
 * Optional capability, probed at the point of use: absent means a bare
 * value is read with `parse`. tau declares it, to read a bare term over tau
 * constants as the element it denotes. bv does not: a bare decimal given
 * to an input is the number, so `1` is the number one (in a formula a
 * bare `1` is the top, all ones).
 */
template <typename Node, typename BA>
concept ba_has_parse_value = ba_has_descriptor_v<Node, BA>
	&& requires(const std::string& src, tref t) {
		{ ba_descriptor<BA, Node>::parse_value(src, t) }
			-> std::same_as<result<typename Node::constant_with_type>>; };

/**
 * @brief @p BA writes a stream value (an output of a run) otherwise than
 * `print_constant`: `print_value(os, x)`, so that an input reads the text
 * back as @p x. Optional, probed at the point of use. bv declares it and
 * writes the number one of a width above 1 as `{ 1 }`, the number one in a
 * formula too.
 */
template <typename Node, typename BA>
concept ba_has_print_value = ba_has_descriptor_v<Node, BA>
	&& requires(std::ostream& os, const BA& x) {
		{ ba_descriptor<BA, Node>::print_value(os, x) }
			-> std::same_as<std::ostream&>; };

/// @brief @p BA splits its own constants: `splitter(x, kind)`. A BA that is
/// not atomless declares it only when it gives a proper part of every
/// element that is not an atom (and the element itself for an atom): the
/// minterm solver refutes a system by that promise.
template <typename Node, typename BA>
concept ba_has_splitter = ba_has_descriptor_v<Node, BA>
	&& requires(const BA& x, splitter_type st) {
		ba_descriptor<BA, Node>::splitter(x, st); };

/// @brief @p BA's family is parameterised (`bv[8]`): `type_param(t)`,
/// `type_id_for(p)` and `type_tree_for(p)`, all three or none.
template <typename Node, typename BA>
concept ba_has_type_tree_for = ba_has_descriptor_v<Node, BA>
	&& requires(unsigned short p, tref t) {
		{ ba_descriptor<BA, Node>::type_tree_for(p) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::type_id_for(p) }
			-> std::convertible_to<size_t>;
		{ ba_descriptor<BA, Node>::type_param(t) }
			-> std::convertible_to<std::optional<unsigned short>>; };

/**
 * @brief @p BA answers to more family names than `type_name`, its values
 * read differently under each: `other_type_names`, an array of names,
 * `family_name(t)`, the name the type tree @p t is written with,
 * `family_type_tree(name, p)`, the type tree of a name and a parameter (also
 * of a name with numbers inside, `float[8,8]`, that the array cannot list),
 * `type_id_like(ba_type, p)`, the type of parameter @p p in the family of
 * @p ba_type, and `signed_type_id(p)` and `unsigned_type_id(p)`, the types
 * of parameter @p p that read their bits as signed and as unsigned numbers.
 * Optional; all or none. bv declares it: `int[n]` is the n bits of `bv[n]`
 * read in two's complement.
 */
template <typename Node, typename BA>
concept ba_has_other_families = ba_has_type_tree_for<Node, BA>
	&& requires(unsigned short p, tref t, size_t id, const std::string& s) {
		ba_descriptor<BA, Node>::other_type_names.size();
		{ ba_descriptor<BA, Node>::family_name(t) }
			-> std::convertible_to<std::string>;
		{ ba_descriptor<BA, Node>::family_type_tree(s, p) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::type_id_like(id, p) }
			-> std::convertible_to<size_t>;
		{ ba_descriptor<BA, Node>::signed_type_id(p) }
			-> std::convertible_to<size_t>;
		{ ba_descriptor<BA, Node>::unsigned_type_id(p) }
			-> std::convertible_to<size_t>; };

/// @brief How @p BA prints a constant when it depends on the type it has:
/// `print_typed_constant(os, x, ba_type)`; probed at the point of use.
template <typename Node, typename BA>
concept ba_has_print_typed_constant = ba_has_descriptor_v<Node, BA>
	&& requires(std::ostream& os, const BA& x, size_t t) {
		{ ba_descriptor<BA, Node>::print_typed_constant(os, x, t) }
			-> std::same_as<std::ostream&>; };

/**
 * @brief A type of @p BA in which the top element, all ones, is not to be
 * written as a bare `1`: `bare_one_refusal(ba_type)` gives the message that
 * refuses it, empty where a bare `1` is the top. Optional. In `int[n]` all
 * ones is the number -1.
 */
template <typename Node, typename BA>
concept ba_has_bare_one_refusal = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t) {
		{ ba_descriptor<BA, Node>::bare_one_refusal(t) }
			-> std::convertible_to<std::string>; };

/**
 * @brief A type of @p BA whose values are read as numbers and whose top, a
 * bare `1`, is not the number one: `bare_one_note(ba_type)` gives the warning
 * for a `1` written where a number is meant, empty where the two are one
 * value. Optional. In `bv[n]` the top is 2^n - 1.
 */
template <typename Node, typename BA>
concept ba_has_bare_one_note = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t) {
		{ ba_descriptor<BA, Node>::bare_one_note(t) }
			-> std::convertible_to<std::string>; };

/**
 * @brief Whether the bottom and the top of a type of @p BA are the ends of
 * its order `<`: `ends_order(ba_type)`. Optional; absent means they are. In
 * `int[n]` the bottom is 0 and the top is -1, and neither is an end.
 */
template <typename Node, typename BA>
concept ba_has_ends_order = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t) {
		{ ba_descriptor<BA, Node>::ends_order(t) }
			-> std::convertible_to<bool>; };

/**
 * @brief The least or the greatest value of a type whose bottom and top are
 * not the ends of its order (ba_has_ends_order): `order_end(ba_type,
 * greatest)`, nullptr when it has none. Optional.
 */
template <typename Node, typename BA>
concept ba_has_order_end = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t, bool greatest) {
		{ ba_descriptor<BA, Node>::order_end(t, greatest) }
			-> std::convertible_to<tref>; };

/**
 * @brief Whether arithmetic over a type of @p BA gives a value of that type
 * under `overflow off` too: `keeps_type(ba_type)`. Optional; absent means it
 * does not, and the width rule gives the result its type. A floating-point
 * result is rounded to the type of its operands.
 */
template <typename Node, typename BA>
concept ba_has_keeps_type = ba_has_descriptor_v<Node, BA>
	&& requires(size_t t) {
		{ ba_descriptor<BA, Node>::keeps_type(t) }
			-> std::convertible_to<bool>;
		{ ba_descriptor<BA, Node>::cast_guard(tref{}, t) }
			-> std::convertible_to<tref>; };

/**
 * @brief @p BA writes the operators of a typed tree whose meaning depends on
 * how a type reads its bits over the types its engines know:
 * `lower_readings(fm, all)`. Optional. The result says the same as @p fm, and
 * lowering it again changes nothing. Without @p all only the operators of its
 * terms that read a mode in force, as the rounding mode, are written: the others
 * can fold there, and stay as typed. `raise_readings(fm)` gives a tree to
 * print for a lowered one, with the operators as they are written.
 * `carrier_view(fm, m)` gives the formula an engine is asked in place of
 * @p fm, over those types alone, with the variables it renames in @p m, and
 * `written_view(fm, m)` the answer in the variables of @p fm.
 * `lowers(x)` holds of an operator, comparison or test that `lower_readings`
 * rewrites, and `is_lowered_comparison(x)` of an order that can be one of
 * several it wrote for one comparison.
 */
template <typename Node, typename BA>
concept ba_has_lower_readings = ba_has_descriptor_v<Node, BA>
	&& requires(tref t, subtree_map<Node, tref>& m) {
		{ ba_descriptor<BA, Node>::carrier_view(t, m) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::written_view(t, m) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::lower_readings(t, true) }
			-> std::same_as<result<tref>>;
		{ ba_descriptor<BA, Node>::raise_readings(t) }
			-> std::convertible_to<tref>;
		{ ba_descriptor<BA, Node>::lowers(t) }
			-> std::convertible_to<bool>;
		{ ba_descriptor<BA, Node>::is_lowered_comparison(t) }
			-> std::convertible_to<bool>; };

/*
 * The flag capabilities, read as values: `false` when absent.
 *
 * Variables rather than `requires` written inline at the point of use:
 * gcc 13.3 ICEs (cp/pt.cc:1747) on a requires-expression nested in a fold's
 * per-element lambda, and a name is what the conformance test enumerates.
 */
/// @brief The grammar's arithmetic term operators apply to @p BA's type.
/// On a type of modular_width n > 0 they compute unsigned modulo 2^n:
/// + - * modulo 2^n, / % unsigned, shifts logical, the comparisons unsigned,
/// and a cast to it keeps the value mod 2^n. They compute at the type's width
/// once an atom is elaborated by widening; a caller reading raw unelaborated
/// atoms asks pack_widening_active itself.
template <typename Node, typename BA>
constexpr bool ba_arith_ops_v = [] {
	if constexpr (ba_has_descriptor_v<Node, BA> && requires {
		{ ba_descriptor<BA, Node>::arith_ops } -> std::convertible_to<bool>; })
		return static_cast<bool>(ba_descriptor<BA, Node>::arith_ops);
	else return false;
}();

/// @brief One of @p BA's types can hold a plain 0/1 (a Boolean carrier).
template <typename Node, typename BA>
constexpr bool ba_can_host_bool_v = [] {
	if constexpr (ba_has_descriptor_v<Node, BA> && requires {
		{ ba_descriptor<BA, Node>::can_host_bool }
			-> std::convertible_to<bool>; })
		return static_cast<bool>(ba_descriptor<BA, Node>::can_host_bool);
	else return false;
}();

/// @brief Deciding a question over @p BA leaves the process, so
/// comparison-based conformance checks skip it.
template <typename Node, typename BA>
constexpr bool ba_uses_oracle_v = [] {
	if constexpr (ba_has_descriptor_v<Node, BA> && requires {
		{ ba_descriptor<BA, Node>::uses_oracle }
			-> std::convertible_to<bool>; })
		return static_cast<bool>(ba_descriptor<BA, Node>::uses_oracle);
	else return false;
}();

/// @brief A system can always meet an output constraint of @p BA's type by
/// choosing its output (`output_always_satisfiable_by_system`).
template <typename Node, typename BA>
constexpr bool ba_output_always_satisfiable_v = [] {
	if constexpr (ba_has_descriptor_v<Node, BA> && requires {
		{ ba_descriptor<BA, Node>::output_always_satisfiable_by_system }
			-> std::convertible_to<bool>; })
		return static_cast<bool>(
			ba_descriptor<BA, Node>::output_always_satisfiable_by_system);
	else return false;
}();

/// @brief Every type of @p BA is the two-element algebra, so 1 is its one
/// atom and needs no splitter.
template <typename Node, typename BA>
constexpr bool ba_two_element_v = [] {
	if constexpr (ba_has_descriptor_v<Node, BA> && requires {
		{ ba_descriptor<BA, Node>::two_element }
			-> std::convertible_to<bool>; })
		return static_cast<bool>(ba_descriptor<BA, Node>::two_element);
	else return false;
}();

/**
 * @brief The surface every descriptor must provide.
 *
 * Each requirement sits on its own line so an omitted member is reported
 * against the line naming it. Optional capabilities (own solver, arithmetic,
 * quantifier elimination, hosting the Boolean carrier, ...) are deliberately
 * absent here and are probed where they are used.
 */
template <typename BA, typename Node>
concept ba_descriptor_complete =
	// node<BAs...> keeps constants in a std::variant<BAs...> that generic
	// code compares directly, so every BA value type must compare equal.
	std::equality_comparable<BA>
	// the tree printer streams whichever alternative a constant holds
 && requires(std::ostream& os, const BA& x) {
        { os << x } -> std::same_as<std::ostream&>;                  }
	// constants live in a hashed variant, so the value type must hash
 && requires(const BA& x) {
        { std::hash<BA>{}(x) } -> std::convertible_to<size_t>;       }
	// an optional hash_constant is the 64-bit, platform-independent hash
 && ba_hash_constant_well_typed_v<Node, BA>
	// core compares constants against plain truth values; `x == b` is true
	// only when it is decided, and is_one / is_zero carry the report
 && requires(const BA& x, bool b) {
        { x == b } -> std::convertible_to<bool>;                     }
	// binary/unary operators core dispatches directly on a BA's value type
 && requires(const BA& x, const BA& y) {
        { x & y } -> std::convertible_to<BA>;                        }
 && requires(const BA& x, const BA& y) {
        { x | y } -> std::convertible_to<BA>;                        }
 && requires(const BA& x, const BA& y) {
        { x ^ y } -> std::convertible_to<BA>;                        }
 && requires(const BA& x) {
        { ~x } -> std::convertible_to<BA>;                           }
	// identity and classification
 && requires { { ba_descriptor<BA, Node>::type_name }
                   -> std::convertible_to<const char*>;              }
 && requires { { ba_descriptor<BA, Node>::default_type_priority }
                   -> std::convertible_to<int>;                      }
 && requires { { ba_descriptor<BA, Node>::atomless }
                   -> std::convertible_to<bool>;                     }
 && requires { { ba_descriptor<BA, Node>::non_aba_omcat }
                   -> std::convertible_to<bool>;                     }
	// anti-prenexing eliminates a block by its type's row, so every BA takes
	// exactly one: atomless, finite (modular_bits) or non_aba_omcat
 && (ba_descriptor<BA, Node>::atomless + ba_descriptor<BA, Node>::non_aba_omcat
        + ba_has_modular_bits<Node, BA>) == 1
	// type system
 && requires(tref t) {
        { ba_descriptor<BA, Node>::matches_type(t) }
            -> std::convertible_to<bool>;                            }
 && requires { ba_descriptor<BA, Node>::type_tree();                 }
 && requires(size_t n) {
        { ba_descriptor<BA, Node>::owns_type(n) }
            -> std::convertible_to<bool>;                            }
	// constants and closedness -- is_syntactic_one/zero stay plain bool
	// (purely syntactic, cannot fail); is_one/is_zero/is_closed can run a
	// full decision procedure, so each returns a result carrying why a
	// failed decision could not be made
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::is_syntactic_one(x) }
            -> std::convertible_to<bool>;                            }
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::is_syntactic_zero(x) }
            -> std::convertible_to<bool>;                            }
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::is_one(x) }
            -> std::same_as<result<bool>>;                           }
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::is_zero(x) }
            -> std::same_as<result<bool>>;                           }
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::is_closed(x) }
            -> std::same_as<result<bool>>;                           }
	// literals
 && requires(tref t) {
        { ba_descriptor<BA, Node>::literal_one(t) }
            -> std::convertible_to<std::string>;                     }
 && requires(tref t) {
        { ba_descriptor<BA, Node>::literal_zero(t) }
            -> std::convertible_to<std::string>;                     }
	// normalization and splitting; both can run a full normalization, so
	// each returns a result carrying why a failed one could not be made
 && requires(const BA& x) {
        { ba_descriptor<BA, Node>::normalize(x) }
            -> std::same_as<result<BA>>;                             }
	// the minterm solver refutes a system only by splitting coefficients
	// down to atoms, so every BA splits, unless it is two-element (1 is
	// its one atom) or not atomless with a solve of its own (bv), which
	// the solver asks instead
 && !(ba_descriptor<BA, Node>::atomless && ba_two_element_v<Node, BA>)
 && ((!ba_descriptor<BA, Node>::atomless
		&& (ba_two_element_v<Node, BA> || ba_has_solve<Node, BA>))
	|| requires(const BA& x, splitter_type st) {
        { ba_descriptor<BA, Node>::splitter(x, st) }
            -> std::same_as<result<BA>>;                             })
 && ((!ba_descriptor<BA, Node>::atomless
		&& (ba_two_element_v<Node, BA> || ba_has_solve<Node, BA>))
	|| requires(tref t) {
        ba_descriptor<BA, Node>::splitter_one(t);                    })
	// symbol and term simplification -- simplify_term returns a result, so
	// a BA whose simplification can fail says why
 && requires(tref t) {
        ba_descriptor<BA, Node>::simplify_symbol(t);                 }
 && requires(tref t) {
        { ba_descriptor<BA, Node>::simplify_term(t) }
            -> std::same_as<result<tref>>;                           }
	// parsing: a `result` carries the parsed constant, or, on refusal, a
	// report explaining why -- never a bare empty optional
 && requires(const std::string& src, tref t) {
        { ba_descriptor<BA, Node>::parse(src, t) }
            -> std::same_as<result<typename Node::constant_with_type>>;  };

/** @internal @brief Fold of `ba_descriptor_complete` over the pack. */
template <typename Node, std::size_t... Is>
constexpr bool assert_pack_complete_impl(std::index_sequence<Is...>) {
	using pack = typename Node::bas_tuple;
	return (ba_descriptor_complete<std::tuple_element_t<Is, pack>, Node>
		&& ...);
}

/**
 * @brief `true` when every BA in @p Node's pack has a complete descriptor.
 *
 * Static-assert this at a pack's first instantiation site; a BA missing a
 * member fails the concept with that member named.
 */
template <typename Node>
constexpr bool assert_pack_descriptors_complete() {
	return assert_pack_complete_impl<Node>(
		std::make_index_sequence<
			std::tuple_size_v<typename Node::bas_tuple>>{});
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BA_DESCRIPTOR_H__
