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

#include <algorithm>
#include <set>
#include <string>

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

/**
 * @brief The fresh atom a splitter conjoins to @p elem: the variable named
 * `x<k>` for the least k >= 1 that names no atom of @p elem.
 *
 * A function of the names in @p elem only, so a split that adds an atom is
 * the same whatever the session did before. The engine's former choice,
 * the variable one past elem's highest id, followed the order in which
 * the session first saw names:
 * `G (o1[t] != 0 && o1[t] < {a}:sbf)` gave `a x2'` alone, `a x3'` after
 * `n {b}:sbf`, and `a b'` after `n {a}:sbf. n {b}:sbf`. The atom is fresh
 * for @p elem, as before; it is not checked against the rest of the formula.
 */
inline sbf_ba sbf_fresh_split(const sbf_ba& elem) {
	std::set<std::string> names;
	for (int_t v : elem->get_vars())
		if (auto n = var_dict(v); n.has_value()) names.insert(n.value());
		else note_pending_failure(std::move(n));
	for (size_t k = 1;; ++k) {
		const std::string name = "x" + std::to_string(k);
		if (!names.contains(name))
			return elem & bdd_handle<Bool>::bit(true,
				lit_var(var_dict(name)));
	}
}

/**
 * @brief Return the BDD splitter of @p elem using strategy @p st.
 *
 * The lower, middle and upper splitters keep a part of elem's clauses; when
 * that part degenerates the engine conjoins a new atom instead, as the bad
 * splitter always does. That atom is sbf_fresh_split's, named by elem's
 * names rather than by the engine's ids. The part they keep is chosen the
 * same way, in the order of the variable names (bdd_handle::splitter), so
 * it does not depend on the order in which the session first saw the names.
 */
inline sbf_ba sbf_splitter(const sbf_ba& elem, splitter_type st) {
	if (st != splitter_type::bad) {
		const sbf_ba s = elem->splitter(st);
		const std::set<int_t> own = elem->get_vars();
		const std::set<int_t> used = s->get_vars();
		if (std::includes(own.begin(), own.end(), used.begin(), used.end()))
			return s;
	}
	return sbf_fresh_split(elem);
}

/** @brief Return the splitter-one element: the bad splitter of 1, `x1`
 * (sbf_one sets the engine up first). */
inline sbf_ba sbf_splitter_one() { return sbf_fresh_split(sbf_one()); }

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
 * than 12 atoms whose covers have more than 256 clauses, or when the node
 * table ran full: those print the engine's own text instead.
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

/// Hash of an sbf constant: the hash of its BDD handle, by the names of its
/// variables (bdd_handle::hash).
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
