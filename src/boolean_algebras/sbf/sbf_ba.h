/**
 * @file sbf_ba.h
 * @brief Simple Boolean Function (SBF) Boolean algebra backed by BDDs.
 *
 * `sbf_ba` is an alias for `hbdd<Bool>` — a hash-consed BDD over classical
 * `Bool` coefficients.  Inline helpers provide the `nso_factory` interface
 * (splitter, normalise, one/zero predicates) and a string parser.
 */

// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_H__

#include "backends/bdds/bdd_handle.h"
#include "tau_tree.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/** @brief Type tree of the sbf type. */
template <NodeType node> tref sbf_type();
/** @brief Type id of the sbf type. */
template <NodeType node> size_t sbf_type_id();


/**
 * @brief Simple Boolean function Boolean algebra represented by bdd
 */
using sbf_ba = hbdd<Bool>;

/**
 * @brief The sbf one, BDD `true`.
 *
 * bdd_handle's htrue and hfalse are null until bdd_init has run, so this runs
 * it first; it is idempotent.
 */
inline sbf_ba sbf_one() { bdd_init<Bool>(); return bdd_handle<Bool>::htrue; }

/** @brief The sbf zero, BDD `false`; see sbf_one. */
inline sbf_ba sbf_zero() { bdd_init<Bool>(); return bdd_handle<Bool>::hfalse; }

/**
 * @brief The BDD of each sbf variable, keyed by its `var_dict` id.
 *
 * Filled by the sbf parser; a variable whose BDD was built on an exhausted
 * node table is not kept. One map serves the whole program, and api::reset
 * empties it.
 */
inline std::map<int_t, sbf_ba>& sbf_var_cache();

/**
 * @brief Whether the sbf grammar reads in charvar mode (`xy` is `x & y`)
 * rather than var mode (`xy` is one variable); set with the grammar by the
 * descriptor's `set_charvar`, and part of the key of the constant cache.
 */
inline bool sbf_charvar = true;


/** @brief Symbol simplification (no-op for SBF — returns @p sym unchanged). */
inline tref simplify_sbf_symbol(tref sym) { return sym; }

/** @brief Term simplification (no-op for SBF — returns @p term unchanged). */
inline tref simplify_sbf_term(tref term) { return term; }

/** @brief Return the BDD splitter of @p elem using strategy @p st. */
inline sbf_ba sbf_splitter(const sbf_ba& elem, splitter_type st) { return elem->splitter(st); }

/** @brief Return the splitter-one element (bad-splitter of the BDD `true`). */
inline sbf_ba sbf_splitter_one() { return sbf_one()->splitter(splitter_type::bad); }

/** @brief Normalise an SBF element (identity — BDDs are already canonical). */
inline sbf_ba normalize_sbf(const sbf_ba& elem) { return elem; }

/**
 * @brief The constants parse_sbf has built, by source text and charvar mode.
 *
 * Each entry holds the bdd handle of its constant. Every tree sweep,
 * tree::clear_caches and api::reset empty the cache, so it keeps no bdd node
 * alive past them; a source parsed again gives the same constant.
 */
template <typename... BAs>
requires BAsPack<BAs...>
std::map<std::pair<std::string, bool>, std::variant<BAs...>>& sbf_parse_cache();

/**
 * @brief Parse @p src as an SBF constant.
 *
 * Results are kept in sbf_parse_cache, except one built on an exhausted BDD
 * node table. Initializes the BDD library if needed.
 * @param src Source text of the constant.
 * @return The constant with the sbf type, or a `parse_error` (also for a
 * parse without an sbf expression, or an internal error for an unknown
 * operator) in the report.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_sbf(const std::string& src);
/**
 * @brief The atoms (variables) @p x depends on, in the canonical order of
 * sbf atoms: by name (canonical_var_less in bdd_canonical.h).
 */
inline std::vector<int_t> sbf_canonical_atoms(const sbf_ba& x) {
	return canonical_vars(x);
}

/**
 * @brief The clauses of @p x in canonical form: its irredundant cover
 * computed with the atoms in canonical order, each clause a list of signed
 * variable ids (canonical_cover). The printed form of an sbf value is these
 * clauses, literals and clauses sorted as text. nullopt for a value of more
 * than 12 atoms, which prints the engine's own clauses instead.
 */
inline std::optional<std::vector<std::vector<int_t>>> sbf_canonical_clauses(
	const sbf_ba& x)
{
	return canonical_cover(x);
}

/**
 * @brief The canonical total order of sbf values: -1, 0 or 1 as @p x comes
 * before, equals or comes after @p y (canonical_compare). It extends the
 * Boolean order (x <= y implies a result <= 0) and depends only on the
 * values and the variable names, never on the session's history. It builds
 * cofactors in the shared node table, with no memo (see canonical_compare).
 */
inline int sbf_canonical_compare(const sbf_ba& x, const sbf_ba& y) {
	return canonical_compare(x, y);
}

/** @brief Return `true` if @p x is the SBF one (BDD `true`). */
inline bool is_sbf_one(const sbf_ba& x) { return x->is_one(); }

/** @brief Return `true` if @p x is the SBF zero (BDD `false`). */
inline bool is_sbf_zero(const sbf_ba& x) { return x->is_zero(); }

} // namespace idni::tau_lang

/// Hash of an sbf constant: the hash of its BDD handle.
template<>
struct std::hash<idni::tau_lang::hbdd<idni::tau_lang::Bool>> {
	size_t operator()(const idni::tau_lang::hbdd<idni::tau_lang::Bool>& h)
		const noexcept
	{
		return static_cast<size_t>(h->hash());
	}
};

#include "boolean_algebras/sbf/sbf_ba.tmpl.h"
#include "boolean_algebras/sbf/sbf_descriptor.tmpl.h"
namespace idni::tau_lang {
/** @internal @copydoc sbf_type @endinternal */
template <NodeType node> tref sbf_type() { return ba_type_tree<sbf_ba, node>(); }
/** @internal @copydoc sbf_type_id @endinternal */
template <NodeType node> size_t sbf_type_id() { return ba_type_id<sbf_ba, node>(); }
} // namespace idni::tau_lang
#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_BA_H__
