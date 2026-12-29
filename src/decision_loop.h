// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file decision_loop.h
 * @brief One loop that takes the quantifiers out of a formula without time.
 *
 * Every step makes a measure smaller, so the loop ends without a bound on
 * its rounds. A shortcut that does not fit costs time and never an answer.
 * docs/design/decision_loop.md has the steps, their order and the reasons.
 */

#ifndef __IDNI__TAU__DECISION_LOOP_H__
#define __IDNI__TAU__DECISION_LOOP_H__

#include <array>
#include <optional>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "normalizer.h"
#include "scoped_value.h"
#include "anti_prenex/anti_prenex.h"
#include "anti_prenex/eliminate/competing.h"
#include "anti_prenex/eliminate/horn.h"
#include "anti_prenex/eliminate/two_literals.h"
#include "anti_prenex/push/expand.h"
#include "anti_prenex/push/junctions.h"
#include "second_order/so_tau.h"

namespace idni::tau_lang::decision_loop {

namespace ap = anti_prenexing;
namespace so = second_order;

/// A way to take a whole block out of a conjunction at once. It gives a
/// formula equivalent to `ex X` of the clause, or nothing where it does not
/// fit. The clause is a list of literals, negative trees and quantified
/// parts, and every variable of X is of a type with a method.
template <NodeType node>
struct certificate {
	const char* name;
	std::optional<tref> (*ask)(const trefs& clause, const ap::block& X,
		ap::ctx<node>& c);
	bool counts = false;   ///< its answer counts atoms, which is arithmetic
};

/// All of them, the cheapest first.
template <NodeType node>
std::span<const certificate<node>> certificates();

/**
 * @brief The quantifiers over elements.
 *
 * Works on what `prepare_terms` leaves, in negation normal form and with no
 * bound variable inside a call (`calls_at_corners`). What it remembers is
 * about one question and ends with it.
 */
template <NodeType node>
struct projector {
	using tau = tree<node>;

	/// The certificates to ask. The answers mean the same with any of them
	/// left out.
	std::span<const certificate<node>> asked = certificates<node>();

	/// Set where somebody reads the formula, and not T or F alone. A clause is
	/// then left as `eliminate_block` leaves it, with a quantifier where the
	/// other answer is a list of values or a count of atoms. It says, as for
	/// that pass, which functional quantifiers stay written.
	const ap::keep_functional_fn<node>* written = nullptr;

	/// @p phi without its quantifiers. One stays only where its variable
	/// stands in a term that nothing here reads.
	tref operator()(tref phi);

	/// `ex X b`. Unless @p costly, nothing where a clause is left that only a
	/// count of atoms or a case for each value takes further.
	std::optional<tref> project(ap::block X, tref b, bool costly = true);

private:
	/// What each step makes smaller; the first number that changes decides.
	/// The variables bound one inside another, the disjunctions that hold a
	/// variable of X, and the size.
	using measure = std::array<size_t, 3>;

	tref process(tref head);
	std::optional<tref> step(const ap::block& X, tref b, bool costly);
	/// The parts one by one, joined by "and" or by "or".
	template <bool conj>
	std::optional<tref> each(std::vector<ap::part<node>> ps, bool costly);
	tref values(const ap::block& X, tref b, tref x);
	ap::ctx<node> context(const ap::block& X, tref b) const;

	static size_t cases(tref x, const trefs& ms);
	static ap::block in_order(const ap::block& X, const trefs& ms);
	static size_t depth(tref n);
	static size_t disjunctions(tref n, const ap::block& X);
	static measure measured(const ap::block& X, tref b);

	subtree_unordered_map<node, tref> heads{};
	std::unordered_map<std::pair<tref, bool>, std::optional<tref>,
		ap::tref_bool_hash<node>, subtree_pair_equal<node, bool>> rows{};
	/// The measure of the step that this one is a part of.
	std::optional<measure> above{};
};

/**
 * @brief @p phi without its quantifiers over elements, for a reader of the
 * formula: `process_all_blocks` (anti_prenex/driver/driver.h) by this loop.
 *
 * A clause is what that pass makes of it. The ways differ where a disjunction
 * stands under a quantifier: this one takes the cases of the least disjunction,
 * or the values of a variable where they are fewer. A run of quantifiers with a
 * variable inside a node that nothing here reads goes to that pass.
 * @param kf as there
 */
template <NodeType node>
tref project_elements(tref phi, const ap::keep_functional_fn<node>& kf);

/**
 * @brief The quantifiers over functions.
 *
 * Asks the rows of `eliminator::rules` as they stand and in their order. Where
 * one of them goes on with a part of the question, that part comes back to this
 * loop, but for the row `inequations`, which asks the table for its parts. The
 * last row writes a function over its values at 0 and 1 and always fits, so the
 * answers mean the same with any other row left out.
 */
struct function_loop : so::eliminator {
	using eliminator::eliminator;

	/// @p phi without functions. A quantifier stays where its function stands
	/// in a term that is not read.
	so::fid operator()(so::fid phi);

	/// `ex F phi` without F, or nothing where F stands in such a term.
	std::optional<so::fid> project(so::quantified b);

private:
	/// What is smaller each time that the table is begun again and in each part
	/// that comes back, and what no row makes larger. The first number that
	/// changes decides, and a list has its largest entry first:
	/// - the functions that are left;
	/// - for each call in each part that an atom joins by `|`: the quantifiers
	///   around it whose variable stands in an argument, the other ones, and the
	///   calls in its arguments;
	/// - for each such part the quantifiers around it.
	using measure = std::tuple<size_t, std::vector<std::array<size_t, 3>>,
		std::vector<size_t>>;

	so::after round(so::quantified& b, so::vids& front);
	so::after lifting(so::quantified& b, so::vids& front);
	bool to_front(so::quantified& b, so::vids& front);
	measure measured(const so::quantified& b);

	/// The measure of the question that this one is a part of.
	std::optional<measure> above{};
};

/// What `by_parts` asks for each part.
inline std::optional<so::fid> by_rules(function_loop& e, so::quantified b) {
	return e.project(std::move(b));
}

/// @p phi, a formula without time, without its quantifiers over functions. The
/// switches of @p o choose the rows that are asked.
template <NodeType node>
result<tref> project_functions(tref phi, const so::elimination_options& o = {});

/**
 * @brief @p fm by the loop alone: T, F, or an equivalent formula where a
 * quantifier has to stay. A formula with time or with a call of a definition
 * comes back as it is. A question about an operator that no rule takes is an
 * error, as everywhere.
 * @param fm its arithmetic already at the width of its types, as
 *        `normalize_non_temp` leaves it; in the result that width is not pinned
 *        (`pack_pin_atom_widths`)
 */
template <NodeType node>
result<tref> normalize(tref fm);

/**
 * @brief T or F where the loop decides @p left, a formula that
 * `normalize_non_temp` left with a quantifier; an error that names the limit where a time
 * ran out before the loop had an answer; else @p left itself, with nothing printed that was
 * not printed without the loop.
 *
 * The limit is the error of this one question. It is not noted as the time of the command
 * (`note_time_budget_exhausted`), since the caller can still have an answer another way.
 */
template <NodeType node>
result<tref> decide_rest(tref left);

/**
 * @brief What `normalize_non_temp` makes of @p fm, and T or F where only the
 * loop gets there.
 *
 * That pass is asked first and runs to its end: its answers, its errors and its
 * refusals stay what they are, and only it knows the warnings beside them. So a
 * decider calls this in its place, and a caller that wants a formula does not.
 * The scope `decision_loop` in the report marks the questions that went on.
 */
template <NodeType node>
result<tref> verdict(tref fm);

/**
 * @brief The answer of the one of two ways that ends first, where both give the
 * same one.
 *
 * They take turns, and a turn is a number of checks of the limits. A way that
 * is stopped begins again in its next turn. Each turn is twice as long as the
 * one before it, so the work is below five times that of the shorter way, or at
 * most the first turn more than it where it is shorter than that turn.
 * What a way remembers must not hold anything of a turn that was stopped.
 * @param turn the length of the first turn
 */
template <typename First, typename Second>
auto in_turns(First&& first, Second&& second, size_t turn = 1024);

} // namespace idni::tau_lang::decision_loop

#include "decision_loop.tmpl.h"

#endif // __IDNI__TAU__DECISION_LOOP_H__
