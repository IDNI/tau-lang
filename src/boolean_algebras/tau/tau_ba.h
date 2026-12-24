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
/// (`refers_to_absolute_time`) is realizable exactly when every component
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

/// Misses of the cached is_zero/is_one predicate (decisions computed rather
/// than found), for tests and diagnostics.
inline size_t tau_ba_predicate_misses = 0;

/**
 * @brief Which of the two types over specifications an element belongs to
 * (program_set_type.h). A `formula` is typed `tau`; a `program_set` is a set
 * of programs, typed program_set_type_name, written as braces around a
 * closed term of type tau. The operators of a formula are those of
 * formulas, and those of a program set the operations of sets.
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
	 * @brief Constructs a formula with recurrence relations
	 * @p rec_relations and main @p main, written as the term @p term over
	 * tau constants (is_term_form).
	 *
	 * @param rec_relations Recurrence relations of the operands, merged.
	 * @param main The Boolean combination of the specifications, as the
	 * operators fold it.
	 * @param term The term over tau constants the element was written as.
	 */
	tau_ba(const rewriter::rules& rec_relations, tref main, tref term);

	/**
	 * @brief Constructs the element @p x, of its kind, with the mark
	 * @p run_update (tau_ba::run_update).
	 *
	 * @param x The element.
	 * @param run_update Whether the element is an update the run carries.
	 */
	tau_ba(const tau_ba<BAs...>& x, bool run_update);

	/**
	 * @brief Constructs the element @p x, of its kind, with the mark
	 * @p run_update (tau_ba::run_update) and the mark @p written_relative
	 * (tau_ba::written_relative).
	 *
	 * @param x The element.
	 * @param run_update Whether the element is an update the run carries.
	 * @param written_relative Whether the formula was written with a read
	 * at a relative step other than t.
	 */
	tau_ba(const tau_ba<BAs...>& x, bool run_update,
		bool written_relative);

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
	 * input: the element `{ {f} }`, of kind program_set; the term @p f
	 * was written as is not kept. A set @p f is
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
	 * @brief Complement. Of a formula, `¬main`, with the implicit `always`
	 * of `main` made explicit; the recurrence relations are kept, and each
	 * always statement of the complement starts at the step of the
	 * statement it negates. Of a set of programs, the set expression `x'`
	 * (program_set.h), since a program is outside a specification when one
	 * input path breaks it; the expression is compiled when the element is
	 * decided, where the inputs of the whole expression are known.
	 *
	 * Total: a failed placement falls back to the unplaced main.
	 * @return The complement element.
	 */
	tau_ba<BAs...> operator~() const;

	/**
	 * @brief Conjunction of the main formulas (implicit `always` explicit), with
	 * the recurrence relations of both operands merged. Of two sets of
	 * programs, their intersection, the set expression `a & b` beside that
	 * conjunction. Two operands with the same recurrence relations whose
	 * mains are each other's negation give the zero element, two sets when
	 * neither holds an expression.
	 *
	 * @param other The right operand.
	 * @return The meet of the two elements.
	 */
	tau_ba<BAs...> operator&(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Disjunction of the main formulas (implicit `always` explicit), with
	 * the recurrence relations of both operands merged; two formulas with
	 * the same recurrence relations whose mains are each other's negation
	 * give the one element. Of two sets of programs, their union, the set
	 * expression `a | b` (program_set.h): a program is in the union when it
	 * is in one operand for every input, which the disjunction does not say.
	 *
	 * @param other The right operand.
	 * @return The join of the two elements.
	 */
	tau_ba<BAs...> operator|(const tau_ba<BAs...>& other) const;

	/**
	 * @brief Exclusive or: like `operator|`, the exclusive or of the main
	 * formulas (implicit `always` explicit), with the recurrence relations
	 * merged, or the one element for two formulas that are each other's
	 * negation; of two sets of programs, their symmetric difference `a ^ b`.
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
	 * unrealizable: no program meets it on every input, the inputs chosen
	 * by the environment (is_tau_formula_sat decides it: despite its name,
	 * this realizability, not the existence of a trace). For
	 * a set of programs, the set is empty (its compiled expression is
	 * unrealizable, api::program_set_realizable). The result reports why
	 * on a decision failure.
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
	 * term over tau constants (a stream value `{a}:tau | {b}:tau'`, `1`,
	 * `0`) and carries that term, rather than as a formula. A value of type tau is one or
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
	 * @brief Of a set of programs, the set expression it came from
	 * (`{ {a}:tau } & { {b}:tau }'`), set by `~`, `|`, `+` and by `&` with
	 * such an operand; null for the set of one formula, its main. When
	 * the expression reads an input stream, `main` is only the Boolean
	 * combination of its formulas and the decisions compile the expression
	 * (program_set.h); otherwise the two agree. Of a formula, the term over
	 * tau constants it was written as (is_term_form): syntax only, which no
	 * decision reads.
	 */
	const htref term;

	/**
	 * @brief Whether the element is an update the run carries: the value,
	 * read at a step of a run, of a stream whose values flow into the
	 * update stream `u`, with a formula that reads the steps before the
	 * one it is read at through a past operator (interpreter::step).
	 * Whether such an update has a program depends on those steps, which
	 * the element does not know, and the revision decides it with them
	 * (interpreter::read_history). So inside a run (run_update_scope)
	 * it is read by its normalization alone: none of its paths is
	 * decided, it is 0 or 1 only when that normalization is F or T, and
	 * its complement keeps the negation in place. The Boolean operations
	 * keep the mark. Every other element, a tau value of a run that flows
	 * into no update among them, is decided as a specification is, from
	 * step 0.
	 */
	const bool run_update = false;
	/// The type of the element (tau_ba_kind).
	const tau_ba_kind kind = tau_ba_kind::formula;
	/**
	 * @brief Whether the formula, as it was typed in its constant, read a
	 * stream at a relative step other than t (`x[t-k]`, `x[t+k]`), or
	 * called a definition at one. Its main has its reads ahead moved back
	 * and may have folded away the read that kept their start, so the main
	 * no longer shows it; a decision or a run over infinite traces refuses
	 * such a constant as its specification. The
	 * Boolean operations on formulas and the normalization keep the mark;
	 * a set of programs has none. A marked element is not syntactically
	 * zero or one (is_tau_syntactic_zero), so that no hook folds it into
	 * the `F` or `T` that has no constant to carry the mark. It is part of
	 * the equality, not of the hash.
	 */
	const bool written_relative = false;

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
 * @brief Syntactic equality of two tau_ba objects: same main tree, same
 * recurrence relations, same term and same marks (tau_ba::run_update,
 * tau_ba::written_relative); no decision procedure runs.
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
 * formula it gives. Without, @p src is a formula: braces around a term of
 * type tau make a set of programs, not a tau, and are refused, as is a
 * body that is such a term beside a stream, a variable or an
 * uninterpreted constant. With @p as_value, @p src is a stream value:
 * one written as a term over tau constants is the formula the operators
 * of formulas give, in term form (is_term_form).
 * @tparam BAs BA pack.
 * @param src Source string.
 * @param as_program_set Whether the constant is a set of programs.
 * @param as_value Whether @p src is a stream value, not a constant body.
 * @return The constant, typed `tau` or as a set of programs, or the parse
 * errors.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<tau_ba<BAs...>, BAs...>::constant_with_type>
	parse_tau(const std::string& src, bool as_program_set = false,
		bool as_value = false);

/**
 * @brief Print the NSO recurrence-relation of a `tau_ba` to @p os.
 * @return @p os.
 */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const tau_ba<BAs...>& rs);

} // namespace idni::tau_lang

/// Hash for tau_ba: the hash of its `nso_rr`, of its term, of its mark
/// (tau_ba::run_update) and of its kind.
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
	if (f.run_update) idni::hash_combine(seed, f.run_update);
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