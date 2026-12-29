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

namespace idni::tau_lang::decision_loop {

namespace ap = anti_prenexing;

/// A way to take a whole block out of a conjunction at once. It gives a
/// formula equivalent to `ex X` of the clause, or nothing where it does not
/// fit. The clause is a list of literals, negative trees and quantified
/// parts, and every variable of X is of a type with a method.
template <NodeType node>
struct certificate {
	const char* name;
	std::optional<tref> (*ask)(const trefs& clause, const ap::block& X,
		ap::ctx<node>& c);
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
 * @brief @p fm by the loop alone: T, F, or an equivalent formula where a
 * quantifier has to stay. A formula with time or with a call that is no
 * application comes back as it is.
 * @param fm its arithmetic already at the width of its types, as
 *        `normalize_non_temp` leaves it
 */
template <NodeType node>
result<tref> normalize(tref fm);

} // namespace idni::tau_lang::decision_loop

#include "decision_loop.tmpl.h"

#endif // __IDNI__TAU__DECISION_LOOP_H__
