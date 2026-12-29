// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// cvc5 wrapper layer: makes cvc5::Term usable as a Boolean algebra element
// (alias `bv`, content-based hashing, overloaded BA operators) and provides
// the make_term_*/make_bitvector_* builders and cvc5_terms, which make its terms.
// Terms retained by Tau live in the global `cvc5_term_manager`.

#ifndef __IDNI__TAU__BACKENDS__CVC5_H__
#define __IDNI__TAU__BACKENDS__CVC5_H__

#include <cvc5/cvc5.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "defs.h"
#include "global_limits.h"
#include "utility/hashing.h"
#include "tau_string_hash.h"

namespace idni::tau_lang {

/// Element of the bv Boolean algebra: a cvc5 term of bitvector sort.
using bv = cvc5::Term;

/// Creates the term manager below, after checking that the loaded cvc5
/// library is the release Tau was built against; on a mismatch it prints
/// both versions and ends the process (cvc5_version.cpp).
cvc5::TermManager& make_cvc5_term_manager();

/// The manager of stored terms. A model search has its own manager and
/// copies the values back here, where they stay valid until process exit.
inline cvc5::TermManager& cvc5_term_manager = make_cvc5_term_manager();
/// How many cvc5 solvers this process has created.
inline std::atomic<size_t> cvc5_solvers_created{ 0 };

/// A cvc5 solver that counts itself in
/// cvc5_solvers_created. Tau creates every solver as one, so a test can
/// tell whether a decision brought up the solver.
struct cvc5_solver : cvc5::Solver {
	cvc5_solver() : cvc5_solver(cvc5_term_manager) {}
	explicit cvc5_solver(cvc5::TermManager& tm) : cvc5::Solver(tm) {
		++cvc5_solvers_created;
	}
};

/// Width of the type `bv` written without an explicit width.
inline size_t default_bv_size = 16;

// Terms change at every step of a run. Bound both the hash and
// normalization memos so they cannot grow for the life of the run.
inline constexpr size_t bv_memo_limit = size_t{1} << 16;

/// The memo of hash_bv_constant: term id to hash.
inline std::unordered_map<uint64_t, std::uint64_t>& bv_hash_memo() {
	static std::unordered_map<uint64_t, std::uint64_t> memo;
	return memo;
}

// Hash the spelling. Ordering clauses by cvc5's creation id would make
// the first model depend on earlier questions.
inline std::uint64_t hash_bv_constant(const cvc5::Term& t) {
	if (t.isNull()) return 0;
	auto& memo = bv_hash_memo();
	const uint64_t id = t.getId();
	if (auto it = memo.find(id); it != memo.end()) return it->second;
	if (memo.size() >= bv_memo_limit) memo.clear();
	return memo.emplace(id,
		tau_string_hash(t.toString())).first->second;
}

/**
 * @brief Simplify a bv term with cvc5; defined in bv_ba.h.
 *
 * Declared here so templates that use it in lambdas find it under two-phase
 * name lookup.
 */
inline cvc5::Term normalize_bv(const cvc5::Term& fm);

} // namespace idni::tau_lang

// Inline definitions also declare the builders and cvc5::Term operators.
#include "backends/cvc5/cvc5_builders.tmpl.h"

#endif // __IDNI__TAU__BACKENDS__CVC5_H__
