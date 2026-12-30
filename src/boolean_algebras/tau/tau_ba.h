/**
 * @file tau_ba.h
 * @brief `tau_ba<BAs...>` — the Boolean algebra of type tau, whose elements
 * are sets of programs.
 *
 * A value `{ S }:tau` is the set of programs that realize S. A program
 * includes a choice for each constant symbol at S's depth, fixed before
 * the first input. The operands of a set operation share those choices.
 * A symbol in a value that S reads belongs to the next depth.
 *
 * The operations are `|` for union (`|||`), `&` for intersection (`&&&`),
 * `'` for complement (`-`, the programs that do not realize S) and `^`
 * for symmetric difference. Zero is the empty set (S unrealizable),
 * one the set of every program (S valid), and two
 * values are equal when the same programs realize them. The connectives of
 * formulas (`&&`, `||`, `!`, the temporal operators) act inside a
 * specification only. The universe of programs is fixed: a program may read
 * every input stream and write every output stream, also those no value
 * names. Implements the full BA interface plus the `normalize`/`splitter`
 * interface required by the solver.
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"
#include "splitter_types.h"
#include "splitter.h"
#include "ba_reading.h"
#include "tau_brace_body.h"

namespace idni::tau_lang {

/// Reuse decisions across steps of a growing conjunction. Validity
/// distributes over conjuncts. Realizability needs independent components
/// with no absolute time (factored_tau_realizable).
/// Disable with `--ba-component-factoring=false`,
/// `set ba-component-factoring false`, `TAU_BA_COMPONENT_FACTORING` or
/// `api<node>::set_ba_component_factoring(false)`.
inline bool ba_component_factoring = true;

/// Keep this many decided keys across the interpreter's per-step sweep.
/// Lowering the cap releases the oldest immediately. Zero pins none.
/// Set via api<node>::set_ba_decision_pins, --ba-decision-pins, the REPL
/// option `ba-decision-pins` or `TAU_BA_DECISION_PINS`.
inline size_t ba_decision_pins = 4096;

/// Misses of the cached is_zero/is_one predicate (decisions computed rather
/// than found), for tests and diagnostics.
inline size_t tau_ba_predicate_misses = 0;

// Check https://gcc.gnu.org/bugzilla/show_bug.cgi?id=102609 to follow up on
// the implementation of "Deducing this" on gcc.
// See also (https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p0847r7.html)
// and https://devblogs.microsoft.com/cppblog/cpp23-deducing-this/ for how to use
// "Deducing this" on CRTP.

/**
 * @brief A set of programs, the element of type tau: a literal, the set of
 * programs that realize one spec (recurrence relations plus a main formula),
 * or an expression, a term over literals (tau_ba::term).
 *
 * The Boolean operations are those of sets: they keep the term and, beside
 * it, a main that combines the main formulas, which decides the element
 * only where it is exact (a literal; an input-free expression one trace per
 * intersection decides). `is_zero`/`is_one` run the temporal decision
 * procedure on the literal or on the compiled expression (program_set.h).
 * The main alone keys a verdict only without local rules or calls to session
 * definitions (see `ba_component_factoring`, `ba_decision_pins`).
 * @tparam BAs The other base algebras of the pack.
 */
template <typename... BAs>
requires BAsPack<BAs...>
struct tau_ba {
	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	using tau = tau_lang::tree<node>;

	/**
	 * @brief Constructs the element from recurrence relations and a main
	 * formula.
	 *
	 * @param rec_relations Recurrence relations of the spec.
	 * @param main Main formula of the spec.
	 */
	tau_ba(const rewriter::rules& rec_relations, htref main);

	/**
	 * @brief Constructs the element from recurrence relations and a main
	 * formula.
	 *
	 * @param rec_relations Recurrence relations of the spec.
	 * @param main Main formula of the spec.
	 */
	tau_ba(const rewriter::rules& rec_relations, tref main);

	/**
	 * @brief Constructs the element from a main formula, with no recurrence
	 * relations.
	 *
	 * @param main Main formula of the spec.
	 */
	tau_ba(htref main);

	/**
	 * @brief Constructs the element from a main formula, with no recurrence
	 * relations.
	 *
	 * @param main Main formula of the spec.
	 */
	tau_ba(tref main);

	/**
	 * @brief Constructs the expression @p term over literals, with the
	 * recurrence relations @p rec_relations and the main @p main beside it
	 * (a literal when @p term is null).
	 *
	 * @param rec_relations Recurrence relations of the operands, merged.
	 * @param main The Boolean combination of the specifications, as the
	 * operators fold it.
	 * @param term The term over tau constants the element is, or null.
	 */
	tau_ba(const rewriter::rules& rec_relations, tref main, tref term);

	/**
	 * @brief Constructs the element @p x with the mark
	 * @p run_update (tau_ba::run_update).
	 *
	 * @param x The element.
	 * @param run_update Whether the element is an update the run carries.
	 */
	tau_ba(const tau_ba<BAs...>& x, bool run_update);

	/**
	 * @brief Constructs the element @p x with the mark
	 * @p run_update (tau_ba::run_update) and the mark @p written_relative
	 * (tau_ba::written_relative).
	 *
	 * @param x The element.
	 * @param run_update Whether the element is an update the run carries.
	 * @param written_relative Whether the formula was written with a read
	 * at a relative step other than t.
	 * @param before_folding Typed source to retain, defaulting to the source of @p x.
	 * @param compared Whether this is a difference formed while comparing carried values.
	 */
	tau_ba(const tau_ba<BAs...>& x, bool run_update,
		bool written_relative, htref before_folding = {}, bool compared = false);

	/// Constructs the empty element, with a default `nso_rr` and no main
	/// formula. `is_zero` and `is_one` read it as zero.
	tau_ba();

	/**
	 * @brief Three-way comparison, memberwise over `nso_rr`.
	 *
	 * @return Result of the comparison.
	 */
	auto operator<=>(const tau_ba<BAs...>&) const;

	/**
	 * @brief Complement: the programs that do not realize the element, the
	 * set expression `x'` (program_set.h). A program is outside a
	 * specification when one input path breaks it, so this is not the
	 * negation of the specification; the expression is compiled when the
	 * element is decided. The main beside it is the NNF of `¬main`, each
	 * always statement keeping its start; the recurrence relations are
	 * kept. A double complement is the element.
	 *
	 * Total: a failed normalization falls back to the unnormalized main.
	 * @return The complement element.
	 */
	tau_ba<BAs...> operator~() const;

	/**
	 * @brief Intersection. Of two literals, the literal of the conjunction
	 * of their (temporally normalized) main formulas, each keeping the
	 * starts of its always parts, with the recurrence relations merged: a
	 * program realizes both specifications exactly when it realizes their
	 * conjunction. Otherwise the set expression `a & b`, beside that
	 * conjunction.
	 *
	 * @param other The right operand.
	 * @return The meet of the two elements.
	 */
	tau_ba<BAs...> operator&(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Union, the set expression `a | b` (program_set.h), beside the
	 * disjunction of the main formulas, with the recurrence relations
	 * merged: a program is in the union when it is in one operand for
	 * every input, which the disjunction does not say (`{A}:tau | {B}:tau`
	 * is `{A ||| B}`, not `{A || B}`).
	 *
	 * @param other The right operand.
	 * @return The join of the two elements.
	 */
	tau_ba<BAs...> operator|(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Symmetric difference, the set expression `a ^ b`, beside the
	 * exclusive or of the main formulas (written with each start kept),
	 * with the recurrence relations merged.
	 *
	 * @param other The right operand.
	 * @return The symmetric difference of the two elements.
	 */
	tau_ba<BAs...> operator+(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Same as `operator+`.
	 *
	 * @param other The right operand.
	 * @return The symmetric difference of the two elements.
	 */
	tau_ba<BAs...> operator^(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Checks if the set is empty. For a literal, is_tau_formula_sat
	 * asks whether some choice of constants and a strategy meet the
	 * specification on every input. An expression can require a decision
	 * on its compilation (api::program_set_realizable). The set is empty
	 * when no such program exists. A failed decision reports why.
	 */
	result<bool> is_zero() const { return decide(false); }

	/**
	 * @brief Checks if the set holds every program, i.e. its complement is
	 * empty. A literal must be valid on every trace for every choice of
	 * its constants, since a program can produce any one trace. For an
	 * expression the compiled complement must be unrealizable. A failed
	 * decision reports why.
	 */
	result<bool> is_one() const { return decide(true); }

	/**
	 * @brief Whether the element carries a term: an expression over
	 * literals (a stream value `{a}:tau | {b}:tau'`), or the constant `1`
	 * or `0` written as such, which prints back as written.
	 */
	bool is_term_form() const { return term && term->get(); }

	/**
	 * @brief The one (@p one) or zero written as a term (is_term_form): main `T`
	 * or `F`, term the constant `1` or `0` of type tau, which it prints
	 * as. It is decided by its main, like the formula `T` or `F`, but is
	 * not syntactically one or zero, so the tree does not fold it into the
	 * `bf_t` or `bf_f` that prints as the formula `T` or `F`.
	 */
	static tau_ba<BAs...> term_constant(bool one);

	/**
	 * @brief Of a literal, the spec whose programs it is: its recurrence
	 * relations and main formula. Of an expression, the Boolean combination
	 * of the specifications of its literals, which decides it only where
	 * the term reads no input and one trace per intersection decides it.
	 */
	const rr<node> nso_rr;

	/**
	 * @brief The set expression the element is (`{a}:tau & {b}:tau'`), set
	 * by `~`, `|`, `+`, by `&` with such an operand or an operand that
	 * reads an input, and by a value written as a term; null for a literal.
	 * When the expression reads an input stream, or one trace per
	 * intersection does not decide it, `main` is only the Boolean
	 * combination of its formulas and the decisions compile the expression
	 * (program_set.h).
	 */
	const htref term;

	/**
	 * @brief Whether the element is an update the run carries: the value,
	 * read at a step of a run, of a stream whose values flow into the
	 * update stream `u`, with a formula that reads the steps before the
	 * one it takes effect at through a lookback, a past operator or
	 * the run clock (interpreter::step).
	 * Whether such an update has a program depends on those steps, which
	 * the element does not know, and the revision decides it with them
	 * (interpreter::read_history). The step supplies those values
	 * (update_at_step), with parameters for the outputs the player
	 * is choosing (move_tests). Before a step is known it is 0 or 1 only
	 * where it is so whatever the run played before
	 * (tau_ba::decide): its normalization removes no part as decided from
	 * step 0, and its complement keeps the negation in place. The Boolean
	 * operations keep the mark. Every other element, a tau value of a run
	 * that flows into no update, is decided as a specification is, from
	 * step 0.
	 */
	const bool run_update = false;
	/// An operation on carried values can build the counterexamples to
	/// a comparison. The same term received as a single offer asks for
	/// one program across readings. Keep that boundary through folding.
	const bool compared = false;
	/**
	 * @brief Whether the formula, as it was typed in its constant, read a
	 * stream at a relative step other than t (`x[t-k]`, `x[t+k]`), or
	 * called a definition at one. Its main has its reads ahead moved back
	 * and may have folded away the read that kept their start, so the main
	 * no longer shows it; a decision or a run over infinite traces refuses
	 * such a constant as its specification. The
	 * Boolean operations and the normalization keep the mark. A marked element is not syntactically
	 * zero or one (is_tau_syntactic_zero), so that no hook folds it into
	 * the `F` or `T` that has no constant to carry the mark. It is part of
	 * the equality, not of the hash.
	 */
	const bool written_relative = false;

	/// Typed source of a literal that can read a step nobody played.
	/// Expressions keep it on their leaves. Two equal normal forms can
	/// ask different questions of the same missing step.
	const htref before_folding{};

private:
	result<bool> decide(bool one) const;
};

/// Compare with the top (true) or bottom (false). An undecided element
/// equals neither. Use is_one() or is_zero() for the report.
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& x, const bool& one) {
	return (one ? x.is_one() : x.is_zero()).value_or(false);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const bool& one, const tau_ba<BAs...>& x) {
	return x == one;
}

/// Inequality negates equality even when the decision failed.
template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const tau_ba<BAs...>& x, const bool& one) {
	return !(x == one);
}

template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const bool& one, const tau_ba<BAs...>& x) {
	return !(x == one);
}

/// Syntactic equality compares the main, rules, term and reading marks.
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& lhs, const tau_ba<BAs...>& rhs);

/**
 * @brief The element the closed term @p term over tau constants denotes, its
 * operators read as the operations of type tau, with the marks of @p x
 * (tau_ba::run_update, tau_ba::compared, tau_ba::written_relative).
 *
 * @tparam BAs Variadic template parameters.
 * @param x The element whose marks the result keeps.
 * @param term The term.
 * @return The element, or the report of a term that is none over constants of
 * type tau.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> tau_with_term(const tau_ba<BAs...>& x, tref term);

/**
 * @brief A proper nonzero part of the nonzero value @p fm, as a set of
 * programs: @p fm intersected with a test of an output it reads when one gives
 * such a part, else with a test of an output no literal of it reads.
 * @tparam BAs Variadic template parameters.
 * @param fm Reference to tau_ba.
 * @param st Splitter type; every one gives the same part.
 * @return The part; of a zero @p fm, zero.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> splitter(const tau_ba<BAs...>& fm, splitter_type st);

/**
 * @brief Returns a splitter of the top element: the test of `o__split1` alone.
 *
 * @tparam BAs Variadic template parameters.
 * @return A tau_ba strictly between bottom and top.
 */
template <typename... BAs>
requires BAsPack<BAs...>
tau_ba<BAs...> tau_splitter_one();

/**
 * @brief Checks if the tau_ba is closed: once its recurrence relations and
 * definitions are applied, no reference remains and every free variable is
 * a stream or an uninterpreted constant.
 *
 * @tparam BAs Variadic template parameters.
 * @param fm Reference to tau_ba.
 * @return Whether @p fm is closed, or the report of a failed application.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<bool> is_tau_closed(const tau_ba<BAs...>& fm);

/**
 * @brief Parse @p src as the body of a tau constant; the result reports
 * why on failure.
 *
 * The body is a specification, and the constant the set of programs that
 * realize it. At its top level it may combine specifications with `-`,
 * `&&&` and `|||`: `{ A ||| B }:tau` is the value `{A}:tau | {B}:tau`.
 * Braces around a term of type tau (`{ {A}:tau | {B}:tau }`) are a syntax
 * error with tau_term_in_braces_hint (tau_brace_body.h). With @p as_value,
 * @p src is a stream value: one written as a term over tau constants is the
 * set expression the operations of type tau give.
 * @tparam BAs BA pack.
 * @param src Source string.
 * @param as_value Whether @p src is a stream value, not a constant body.
 * @return The constant, typed `tau`, or the parse errors.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	parse_tau(const std::string& src, bool as_value = false);

/**
 * @brief Print the NSO recurrence-relation of a `tau_ba` to @p os.
 * @return @p os.
 */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const tau_ba<BAs...>& rs);

// Keep all 64 bits for the descriptor, even where size_t is narrower.
template <NodeType node, typename... BAs>
std::uint64_t tau_value_hash(const tau_ba<BAs...>& x) noexcept {
	std::uint64_t seed = rr_hash(x.nso_rr);
	if (x.is_term_form())
		idni::hash_combine(seed, tree<node>::get(x.term->get()).hash);
	if (x.run_update) idni::hash_combine(seed, x.run_update);
	return seed;
}

} // namespace idni::tau_lang

template <typename... BAs>
requires idni::tau_lang::BAsPack<BAs...>
struct std::hash<idni::tau_lang::tau_ba<BAs...>> {
	using value = idni::tau_lang::tau_ba<BAs...>;
	size_t operator()(const value& x) const noexcept {
		return static_cast<size_t>(
			idni::tau_lang::tau_value_hash<typename value::node>(x));
	}
};

#include "boolean_algebras/tau/tau_ba.tmpl.h"
#include "boolean_algebras/tau/tau_descriptor.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__
