/**
 * @file preprocess_placement.h
 * @brief The parameters of an elimination of quantifiers that is gone.
 *
 * Quantifiers are eliminated by `src/anti_prenex/`. The elimination before it
 * had limits of its own, and could rewrite the arithmetic of an algebra into
 * Boolean predicates first. Nothing reads these parameters any more. They stay
 * because options of the command line and of the REPL, setters of the api and
 * variables of the environment name them: each can be set, and gives back what
 * was set.
 *
 * They stand in a header of their own that needs no tau tree, so that
 * `tests/test_main.cpp`, which defines every test binary's `main()` and
 * includes no engine header, can apply the `TAU_*` environment overrides.
 *
 * `solver_site`/`solver_placement` live in `backends/cvc5/cvc5_options.h`,
 * next to the cvc5 option-set selection, and are included below so a user of
 * this header sees them too.
 *
 * NOT thread-safe: the tau library assumes single-threaded access. Do not set
 * them concurrently from multiple threads.
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPROCESS_PLACEMENT_H__
#define __IDNI__TAU__PREPROCESS_PLACEMENT_H__

#include <cstddef>
#include <limits>

// `solver_site`/`solver_placement`, visible to every user of this header.
#include "backends/cvc5/cvc5_options.h"

namespace idni::tau_lang {

/// Whether the arithmetic of an algebra was rewritten into predicates.
inline bool preprocessing = false;

/**
 * @brief Where that rewriting ran.
 */
enum class preprocess_site {
	/// On every clause the elimination of a block reached.
	per_leaf = 0,
	/// Once per fully-processed quantifier block.
	per_block = 1,
	/// No site: the rewriting never ran.
	per_formula = 2,
};

inline preprocess_site preprocess_placement = preprocess_site::per_leaf;

/**
 * @brief What was done with a formula it rewrote.
 */
enum class preprocess_mode {
	/// The introduced quantifiers were eliminated right away.
	anti_prenex_result = 0,
	/// They were left for whatever came next.
	defer = 1,
};

inline preprocess_mode preprocess_method = preprocess_mode::anti_prenex_result;

/// How deep the rewriting could nest; 0 = unlimited. The option
/// `bv-blastdepth`.
inline size_t max_blast_reentry_depth = 0;

/// The Boole splits one elimination of a block could make; the greatest value
/// = unlimited. The option `block-max-splits`.
inline size_t block_boole_max_splits = std::numeric_limits<size_t>::max();

/// The rounds over the blocks of a formula; the greatest value = unlimited.
/// The option `block-max-rounds`.
inline size_t block_max_rounds = std::numeric_limits<size_t>::max();

/// The clauses one scope could be distributed into; the greatest value =
/// unlimited. The option `cqe-max-clauses`.
inline size_t cqe_max_clauses = std::numeric_limits<size_t>::max();

/// The disjuncts a conjunction of disjunctions could be multiplied into; 0 =
/// unlimited. The option `block-squeeze-cap`.
inline size_t block_squeeze_cap = 64;

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PREPROCESS_PLACEMENT_H__
