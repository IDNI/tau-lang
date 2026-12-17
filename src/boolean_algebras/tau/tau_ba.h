/**
 * @file tau_ba.h
 * @brief `tau_ba<BAs...>` — a Boolean algebra whose elements are Tau specs.
 *
 * Embeds Tau recurrence-relation formulas as first-class BA elements, enabling
 * the Tau BA to be used as a component type inside other BAs (e.g. `variant_ba`).
 * Implements the full BA interface (AND, OR, XOR, NOT, comparisons) plus the
 * `normalize`/`splitter` interface required by the solver.
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"
#include "splitter_types.h"
#include "splitter.h"
#include "ba_reading.h"
#include "program_set_type.h"

// TODO (MEDIUM) fix proper types (alias) at this level of abstraction
//
// We should talk about statement, nso_rr (nso_with_rr?), library, rule, builder,
// bindings, etc... instead of tau,...

namespace idni::tau_lang {

/// Support-component factoring of the Tau-BA constant/valid tests
/// (`is_zero`/`is_one`; see the note in tau_ba.tmpl.h): a conjunction whose
/// conjuncts share no variables and refer to no absolute time
/// (`refers_to_absolute_time`) is satisfiable exactly when every component
/// is, and validity distributes over conjunction, so the whole-constant
/// decision of an accumulating spec is replaced by one decision per
/// component, each remembered across steps. On by default (GitHub #92: the
/// accumulating run of #90 goes from 42 s to 5 s with identical output);
/// disabled via the option `ba-component-factoring`
/// (`--ba-component-factoring=false`, `set ba-component-factoring false`,
/// `TAU_BA_COMPONENT_FACTORING`) or
/// `api<node>::set_ba_component_factoring(false)`.
inline bool ba_component_factoring = true;

/// How many decided rows of the Tau-BA decision caches (`is_zero`/`is_one`
/// and the per-component factoring) keep their key tree pinned across the
/// interpreter's per-step sweep, oldest released first. Rows whose key tree
/// nothing else holds were dropped at every sweep and their constant
/// re-decided at the next step (GitHub #92). Default 4096; 0 disables the
/// pinning, and setting the cap releases the pins above it at once; set via
/// api<node>::set_ba_decision_pins, --ba-decision-pins, the REPL option
/// `ba-decision-pins` (`TAU_BA_DECISION_PINS`).
inline size_t ba_decision_pins = 4096;

/**
 * @brief Whether the program-set reading of `'`, `|` and `^` is on.
 * A constant of type tau is a set of programs, so its operations follow
 * its type: `'` is the complement within all causal programs, `|` the
 * union and `^` the symmetric difference, decided by the realizability of
 * the compiled expression (program_set.h). No option switches this, as no
 * option switches it for `realizable` or `ltl` of a term, which compile
 * the term as written. Only an interpreter activity in progress reads the
 * operations as the negation, disjunction and exclusive or of the
 * specifications (tau_ba_trace_depth): the reading of the pointwise
 * revision checks. The two agree on constants that read no input stream.
 */
inline bool ba_complement_program() {
	return tau_ba_trace_depth == 0;
}

/// Misses of the cached is_zero/is_one predicate (decisions computed rather
/// than found), for tests and diagnostics.
inline size_t tau_ba_predicate_misses = 0;

/**
 * @brief Which of the two types over specifications an element belongs to
 * (program_set_type.h). A `formula` is typed `tau`; a `program_set` is a set
 * of programs, typed program_set_type_name, written as braces around a
 * closed term of type tau. A program set always has the program-set reading
 * of its operators (ba_complement_program), also inside an interpreter
 * activity.
 */
enum class tau_ba_kind : unsigned char { formula, program_set };

// Check https://gcc.gnu.org/bugzilla/show_bug.cgi?id=102609 to follow up on
// the implementation of "Deducing this" on gcc.
// See also (https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2021/p0847r7.html)
// and https://devblogs.microsoft.com/cppblog/cpp23-deducing-this/ for how to use
// "Deducing this" on CRTP.

/**
 * @brief A Tau spec (recurrence relations plus a main formula) used as a
 * Boolean-algebra element.
 *
 * The Boolean operations combine the main formulas and merge the
 * recurrence relations; `is_zero`/`is_one` run the temporal decision
 * procedure and are memoized (see `ba_component_factoring`,
 * `ba_decision_pins`).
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
	 * @brief Constructs an element that stands for the program-set term
	 * @p term (program_set.h), whose trace-level reading is @p main under
	 * the recurrence relations @p rec_relations.
	 *
	 * @param rec_relations Recurrence relations of the operands, merged.
	 * @param main The Boolean combination of the specifications, as the
	 * operators fold it.
	 * @param term The term over tau constants the element came from.
	 */
	tau_ba(const rewriter::rules& rec_relations, tref main, tref term);

	/// Constructs the empty element, with a default `nso_rr` and no main
	/// formula. `is_zero` and `is_one` read it as zero.
	tau_ba();

	/**
	 * @brief Constructs an element of kind @p kind; the other arguments are
	 * those of the constructor with a term (@p term may be null).
	 */
	tau_ba(tau_ba_kind kind, const rewriter::rules& rec_relations,
		tref main, tref term);

	/**
	 * @brief The set of programs that satisfy the formula @p f on every
	 * input: the element `{ {f} }`, of kind program_set. A set @p f is
	 * returned as it is, with a type error noted (an operand of the wrong
	 * type, which type inference refuses before any operation runs).
	 */
	static tau_ba<BAs...> lift(const tau_ba<BAs...>& f);

	/// Whether the element is a set of programs (tau_ba_kind).
	bool is_program_set() const {
		return kind == tau_ba_kind::program_set;
	}

	/**
	 * @brief Three-way comparison, memberwise over `nso_rr`.
	 *
	 * @return Result of the comparison.
	 */
	auto operator<=>(const tau_ba<BAs...>&) const;

	/**
	 * @brief Complement. The program-set complement: an expression element
	 * whose main is the term `{main}:tau'` (program_set.h), since a program
	 * is outside a specification when one input path breaks it; the term is
	 * compiled when the element is decided, where the inputs of the whole
	 * expression are known. Inside an interpreter activity (the trace
	 * reading, ba_complement_program), the NNF of
	 * `¬main`, with the temporal quantifiers of `main` normalized; the
	 * recurrence relations are kept.
	 *
	 * Total: a failed normalization falls back to the unnormalized main.
	 * @return The complement element.
	 */
	tau_ba<BAs...> operator~() const;

	/**
	 * @brief Conjunction of the (temporally normalized) main formulas, with
	 * the recurrence relations of both operands merged: the intersection
	 * of the two sets of programs. When an operand is an expression
	 * element, the expression element of the term `a & b`.
	 *
	 * @param other The right operand.
	 * @return The meet of the two elements.
	 */
	tau_ba<BAs...> operator&(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Union. The expression element of the term `a | b`
	 * (program_set.h): a program is in the union when it is in one operand
	 * for every input, which the disjunction does not say. In the trace
	 * reading (ba_complement_program), the disjunction of the (temporally
	 * normalized) main formulas, with the recurrence relations of both
	 * operands merged.
	 *
	 * @param other The right operand.
	 * @return The join of the two elements.
	 */
	tau_ba<BAs...> operator|(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Symmetric difference (exclusive or): like `operator|`, the
	 * exclusive or of the (temporally normalized) main formulas, with the
	 * recurrence relations merged, or the expression element of `a ^ b`.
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
	 * @brief Checks if the tau_ba is zero, i.e. its normalized spec is
	 * unsatisfiable, or, for an expression element, the set of programs
	 * of its term is empty (the compiled expression is unrealizable,
	 * api::program_set_realizable); the result reports why on a decision
	 * failure.
	 *
	 * Memoized by main tree when the element has no recurrence relations;
	 * obeys `ba_component_factoring`.
	 */
	result<bool> is_zero() const;

	/**
	 * @brief Checks if the tau_ba is one, i.e. its normalized spec is valid;
	 * the result reports why on a decision failure.
	 *
	 * Memoized by main tree when the element has no recurrence relations;
	 * obeys `ba_component_factoring`.
	 */
	result<bool> is_one() const;

	/**
	 * @brief Whether the element is in term form: it was written as a
	 * term over tau constants (`{a}:tau | {b}:tau'`, `1`, `0`) and carries
	 * that term, rather than as a formula. A value of type tau is one or
	 * the other (decision 12): the form a run commits its canonical 1 or
	 * 0 in, `1` or `0` for a term, `T` or `F` for a formula.
	 */
	bool is_term_form() const;

	/**
	 * @brief The canonical one (@p one) or zero of the term form: main `T`
	 * or `F`, term the constant `1` or `0` of type tau, which it prints
	 * as. It is decided by its main, like the formula `T` or `F`, but is
	 * not syntactically one or zero, so the tree does not fold it into the
	 * `bf_t` or `bf_f` that prints as the formula `T` or `F`.
	 */
	static tau_ba<BAs...> term_constant(bool one);

	/**
	 * @brief The spec this element stands for: its recurrence relations and
	 * main formula, the Boolean combination of the specifications it was
	 * built from.
	 */
	const rr<node> nso_rr;

	/**
	 * @brief The program-set term the element came from (`{a}:tau & {b}:tau'`),
	 * set by `~`, `|`, `+` and by `&` with such an operand on a program set
	 * and, outside the trace reading (ba_complement_program), on a
	 * formula; null for a plain constant. When the term
	 * reads an input stream, `main` is only its trace-level reading and the
	 * decisions compile the term (program_set.h); otherwise the two agree.
	 */
	const htref term;

	/// The type of the element (tau_ba_kind). A program set holds a set
	/// expression in `term`, or none when it is the set of one formula,
	/// its main; its main is the trace-level reading, as for a formula.
	const tau_ba_kind kind = tau_ba_kind::formula;

private:
};

/**
 * @brief Compares a tau_ba with the bottom (`false`) or top (`true`) element.
 *
 * @tparam BAs Variadic template parameters.
 * @param other Reference to tau_ba.
 * @param b `true` asks `is_one()`, `false` asks `is_zero()`.
 * @return True only when the decision says so: an undecided element equals
 * neither truth value. `is_one()` and `is_zero()` carry the report.
 */
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& other, const bool& b);

/**
 * @brief Compares a tau_ba with the bottom or top element; same as
 * `other == b`.
 *
 * @tparam BAs Variadic template parameters.
 * @param b `true` for top, `false` for bottom.
 * @param other Reference to tau_ba.
 * @return The result of `other == b`.
 */
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const bool& b, const tau_ba<BAs...>& other);

/**
 * @brief Syntactic equality of two tau_ba objects: same main tree and same
 * recurrence relations; no decision procedure runs.
 *
 * @tparam BAs Variadic template parameters.
 * @param lhs Reference to first tau_ba.
 * @param rhs Reference to second tau_ba.
 * @return True if equal, otherwise false.
 */
template <typename... BAs>
requires BAsPack<BAs...>
bool operator==(const tau_ba<BAs...>& lhs, const tau_ba<BAs...>& rhs);

/**
 * @brief Negation of `other == b`.
 *
 * @tparam BAs Variadic template parameters.
 * @param other Reference to tau_ba.
 * @param b `true` for top, `false` for bottom.
 * @return True if not equal, otherwise false.
 */
template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const tau_ba<BAs...>& other, const bool& b);

/**
 * @brief Negation of `other == b`.
 *
 * @tparam BAs Variadic template parameters.
 * @param b `true` for top, `false` for bottom.
 * @param other Reference to tau_ba.
 * @return True if not equal, otherwise false.
 */
template <typename... BAs>
requires BAsPack<BAs...>
bool operator!=(const bool& b, const tau_ba<BAs...>& other);

/**
 * @brief Splits the given tau_ba based on splitter type.
 *
 * Normalizes the spec (memoized when it has no recurrence relations) and
 * runs `tau_splitter` on the result.
 * @tparam BAs Variadic template parameters.
 * @param fm Reference to tau_ba.
 * @param st Splitter type.
 * @return Split tau_ba, with no recurrence relations, or the report of a
 * failed normalization or split.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<tau_ba<BAs...>> splitter(const tau_ba<BAs...>& fm, splitter_type st);

/**
 * @brief Returns a splitter of the top element: `tau_bad_splitter` of `T`.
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
 * @brief Parse @p src as a Tau spec constant; the result reports why on failure.
 *
 * With @p as_program_set, @p src is the body of braces around a closed term
 * of type tau (program_set_type.h): the term is evaluated with the
 * operators of formulas, and the constant is the set of programs of the
 * formula it gives. Without, a body that is such a term beside a stream, a
 * variable or an uninterpreted constant is refused.
 * @tparam BAs BA pack.
 * @param src Source string.
 * @param as_program_set Whether the constant is a set of programs.
 * @return The constant, typed `tau` or as a set of programs, or the parse
 * errors.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	parse_tau(const std::string& src, bool as_program_set = false);

/**
 * @brief Print the NSO recurrence-relation of a `tau_ba` to @p os.
 * @return @p os.
 */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const tau_ba<BAs...>& rs);

} // namespace idni::tau_lang

/// Hash for tau_ba: the hash of its `nso_rr`, of its term and of its kind.
template <typename... BAs>
requires idni::tau_lang::BAsPack<BAs...>
struct std::hash<idni::tau_lang::tau_ba<BAs...>> {
	size_t operator()(const idni::tau_lang::tau_ba<BAs...>& f) const
								noexcept;
};

template<typename ... BAs> requires idni::tau_lang::BAsPack<BAs...>
std::size_t std::hash<idni::tau_lang::tau_ba<BAs...>>::operator()(
	const idni::tau_lang::tau_ba<BAs...>& f) const noexcept {
	using namespace idni::tau_lang;
	using n = node<tau_ba<BAs...>, BAs...>;
	std::uint64_t seed = rr_hash(f.nso_rr);
	if (f.term && f.term->get())
		idni::hash_combine(seed, tree<n>::get(f.term->get()).hash);
	// A formula's hash stays as before the sets existed: it orders normal
	// forms and picks run witnesses.
	if (f.kind != tau_ba_kind::formula)
		idni::hash_combine(seed,
			static_cast<std::uint64_t>(f.kind));
	return static_cast<size_t>(seed);
}

#include "boolean_algebras/tau/tau_ba.tmpl.h"
#include "boolean_algebras/tau/tau_descriptor.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__TAU__TAU_BA_H__