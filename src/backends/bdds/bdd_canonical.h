// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The canonical form and order of Boolean functions over Bool (sbf).
//
// The engine orders variables by their numeric ids, and var_dict hands the
// ids out in the order the process first saw the names. So the decision
// diagram of a function, and every clause list read off it, depends on the
// commands that ran before. The functions here depend only on the function
// and the variable names: atoms are ordered by name, a function's printed
// clauses are its irredundant cover computed in that order, and functions
// are ordered by their truth tables in that order.
//
// Included by bdd_handle.h, before the handle is defined: the functions take
// the handle type as a template parameter H (an hbdd), so they need nothing
// of it until they are used, and they do not name bdd_options.

#ifndef __IDNI__TAU__BACKENDS__BDDS__BDD_CANONICAL_H__
#define __IDNI__TAU__BACKENDS__BDDS__BDD_CANONICAL_H__

#include <algorithm>
#include <compare>
#include <cstdint>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "backends/bdds/babdd.h"
#include "backends/bdds/var_dict.h"

namespace idni::tau_lang {

/// The name of variable @p v (a variable or a literal), as the printer shows
/// it; empty when var_dict cannot name it (its report waits for the next
/// boundary, as the printer's).
inline std::string canonical_var_name(int_t v) {
	auto name = var_dict(v < 0 ? -v : v);
	if (name.has_value()) return name.value();
	note_pending_failure(std::move(name));
	return std::string();
}

/// The canonical order of atoms: by name, in byte order; two ids of one name
/// (which var_dict does not make) by id.
inline bool canonical_var_less(int_t a, int_t b) {
	const std::string na = canonical_var_name(a), nb = canonical_var_name(b);
	if (na != nb) return na < nb;
	return a < b;
}

/// The support in the canonical order of atoms.
inline std::vector<int_t> canonical_vars(const std::set<int_t>& s) {
	std::vector<int_t> v(s.begin(), s.end());
	std::sort(v.begin(), v.end(), canonical_var_less);
	return v;
}

/// The variables @p f depends on, in the canonical order of atoms.
template <typename H>
std::vector<int_t> canonical_vars(const H& f) {
	return canonical_vars(f->get_vars());
}

/// Whether H is a handle of a function over Bool (the leaf algebra of sbf).
template <typename H>
inline constexpr bool canonical_is_bool = std::is_same_v<std::remove_cvref_t<
	decltype(std::declval<const H&>()->get_uelim())>, Bool>;

namespace bdd_canonical_detail {

// The first atom, in the canonical order, that L or U depends on; nullopt
// when neither depends on any (both constant).
template <typename H>
std::optional<int_t> top_atom(const H& L, const H& U) {
	std::set<int_t> vs = L->get_vars();
	if (&L != &U) for (int_t v : U->get_vars()) vs.insert(v);
	if (vs.empty()) return std::nullopt;
	return *std::min_element(vs.begin(), vs.end(), canonical_var_less);
}

using cover_t = std::vector<std::vector<int_t>>;

// Up to 12 atoms the truth table fits in 64 words and printing needs no
// shared BDD nodes. Bit i of a row selects atom i+1 in name order. Repeat
// short tables to fill a word so that complement needs no padding mask.
inline constexpr size_t table_max_atoms = 12;

struct table {
	std::vector<uint64_t> w;
	bool operator==(const table&) const = default;
	auto operator<=>(const table&) const = default;

	friend bool operator==(const table& t, bool b) {
		const uint64_t word = b ? ~uint64_t(0) : 0;
		return std::all_of(t.w.begin(), t.w.end(),
			[word](uint64_t x) { return x == word; });
	}
	friend table operator~(table t) {
		for (auto& x : t.w) x = ~x;
		return t;
	}
	friend table operator&(table a, const table& b) {
		for (size_t i = 0; i < a.w.size(); ++i) a.w[i] &= b.w[i];
		return a;
	}
	friend table operator|(table a, const table& b) {
		for (size_t i = 0; i < a.w.size(); ++i) a.w[i] |= b.w[i];
		return a;
	}

	// Rows with bit i clear within a word. Higher bits select whole words.
	static constexpr uint64_t low[] = {
		0x5555555555555555ULL, 0x3333333333333333ULL, 0x0F0F0F0F0F0F0F0FULL,
		0x00FF00FF00FF00FFULL, 0x0000FFFF0000FFFFULL, 0x00000000FFFFFFFFULL };

	uint64_t restricted_word(size_t k, size_t i, bool high) const {
		if (i >= 6) {
			const size_t m = size_t(1) << (i - 6);
			return w[high ? (k | m) : (k & ~m)];
		}
		const uint64_t x = w[k] & (high ? ~low[i] : low[i]);
		return x | (high ? x >> (1u << i) : x << (1u << i));
	}
};

// An atom is absent exactly when fixing it to zero leaves every row alone.
inline std::optional<int_t> top_atom(const table& L, const table& U,
	size_t first = 0)
{
	for (size_t i = first; (size_t(1) << i) < L.w.size() * 64; ++i)
		for (size_t k = 0; k < L.w.size(); ++k)
			if (L.restricted_word(k, i, false) != L.w[k]
				|| (&L != &U && U.restricted_word(k, i, false) != U.w[k]))
				return static_cast<int_t>(i + 1);
	return std::nullopt;
}

inline table cofactor(const table& f, int_t x, bool high) {
	table r = f;
	for (size_t k = 0; k < r.w.size(); ++k)
		r.w[k] = f.restricted_word(k, static_cast<size_t>(x - 1), high);
	return r;
}

template <typename H>
H cofactor(const H& f, int_t x, bool high) {
	const size_t v = static_cast<size_t>(x);
	return high ? f->sub1(v) : f->sub0(v);
}

inline table literal(const table& f, int_t x) {
	const size_t i = static_cast<size_t>(x - 1);
	table r = f;
	for (size_t k = 0; k < r.w.size(); ++k)
		r.w[k] = i < 6 ? ~table::low[i]
			: ((k >> (i - 6)) & 1) != 0 ? ~uint64_t(0) : 0;
	return r;
}

template <typename H>
H literal(const H&, int_t x) {
	return H::element_type::bit(true, static_cast<uint_t>(x));
}

inline size_t literal_count(const cover_t& c) {
	size_t k = 0;
	for (const auto& x : c) k += x.size();
	return k;
}

// Whether the paths are to be printed in place of the irredundant cover:
// fewer clauses, or as many and fewer literals.
inline bool smaller(const cover_t& paths, const cover_t& cover) {
	return paths.size() < cover.size() || (paths.size() == cover.size()
		&& literal_count(paths) < literal_count(cover));
}

inline constexpr size_t diagram_max_clauses = 256;

template <typename H>
struct diagram_state {
	// Keep the handles alive and compare their identities. Comparing
	// handles by value could itself split on names.
	using bounds = std::pair<H, H>;
	struct less {
		bool operator()(const bounds& a, const bounds& b) const {
			if constexpr (std::is_same_v<H, table>) return a < b;
			else return std::pair{ a.first.get(), a.second.get() }
				< std::pair{ b.first.get(), b.second.get() };
		}
	};
	std::map<bounds, std::pair<H, cover_t>, less> memo;
	// Each clause emitted at a leaf or from the memo reaches the final cover.
	size_t clauses = 0;
	bool add_clauses(size_t count) {
		if constexpr (std::is_same_v<H, table>) return true;
		return (clauses += count) <= diagram_max_clauses;
	}
};

// Minato-Morreale in name order. R is the function the cover denotes.
// False if the cover exceeds the budget.
template <typename H>
bool isop_diagram(const H& L, const H& U, H& R, cover_t& out,
	diagram_state<H>& s)
{
	if constexpr (!std::is_same_v<H, table>) poll_limits();
	if (L == false) { R = L; return true; }
	if (U == true) {
		if (!s.add_clauses(1)) return false;
		out.emplace_back();
		R = U;
		return true;
	}
	auto key = std::pair{ L, U };
	if (auto it = s.memo.find(key); it != s.memo.end()) {
		const auto& [value, cover] = it->second;
		if (!s.add_clauses(cover.size())) return false;
		out = cover;
		R = value;
		return true;
	}
	const auto top = top_atom(L, U);
	if (!top) { R = L; return true; }
	const int_t x = *top;
	const H L0 = cofactor(L, x, false), L1 = cofactor(L, x, true);
	const H U0 = cofactor(U, x, false), U1 = cofactor(U, x, true);
	cover_t c0, c1, cd;
	H R0, R1, Rd;
	if (!isop_diagram(L0 & ~U1, U0, R0, c0, s)) return false;
	if (!isop_diagram(L1 & ~U0, U1, R1, c1, s)) return false;
	if (!isop_diagram((L0 & ~R0) | (L1 & ~R1), U0 & U1, Rd, cd, s))
		return false;
	const H xv = literal(L, x);
	R = (~xv & R0) | (xv & R1) | Rd;
	out.reserve(c0.size() + c1.size() + cd.size());
	for (auto& c : c0) { c.insert(c.begin(), -x); out.push_back(std::move(c)); }
	for (auto& c : c1) { c.insert(c.begin(), x); out.push_back(std::move(c)); }
	for (auto& c : cd) out.push_back(std::move(c));
	s.memo.emplace(std::move(key), std::make_pair(R, out));
	return true;
}

// The paths to 1 in name order, high branch first.
template <typename H>
bool diagram_paths(const H& f, std::vector<int_t>& cur, cover_t& out,
	size_t budget)
{
	if constexpr (!std::is_same_v<H, table>) poll_limits();
	if (f == false) return true;
	if (f == true) {
		if (out.size() >= budget) return false;
		out.push_back(cur);
		return true;
	}
	std::optional<int_t> top;
	if constexpr (std::is_same_v<H, table>)
		top = top_atom(f, f, cur.empty() ? 0 : lit_var(cur.back()));
	else top = top_atom(f, f);
	if (!top) return true;
	const int_t x = *top;
	cur.push_back(x);
	if (!diagram_paths(cofactor(f, x, true), cur, out, budget)) return false;
	cur.back() = -x;
	if (!diagram_paths(cofactor(f, x, false), cur, out, budget)) return false;
	cur.pop_back();
	return true;
}

template <typename H>
std::optional<cover_t> diagram_cover(const H& f) {
	diagram_state<H> s;
	cover_t out, paths;
	H R;
	const bool fits = isop_diagram(f, f, R, out, s);
	std::vector<int_t> cur;
	const bool paths_fit = diagram_paths(f, cur, paths,
		fits ? out.size() : diagram_max_clauses);
	if (!std::is_same_v<H, table> && bdd_node_table_exhausted)
		return std::nullopt;
	if (paths_fit && (!fits || smaller(paths, out))) return paths;
	if (fits) return out;
	return std::nullopt;
}

template <typename H>
cover_t table_cover(const H& f, const std::vector<int_t>& atoms) {
	const size_t rows = size_t(1) << atoms.size();
	table t{ std::vector<uint64_t>((rows + 63) / 64) };
	using leaf = std::remove_cvref_t<decltype(f->get_uelim())>;
	std::map<int_t, leaf> m;
	for (size_t x = 0; x < rows; ++x) {
		for (size_t i = 0; i < atoms.size(); ++i)
			m[atoms[i]] = leaf(((x >> i) & 1) != 0);
		if (f->eval(m) == true) t.w[x >> 6] |= uint64_t(1) << (x & 63);
	}
	for (size_t n = rows; n < 64; n *= 2) t.w[0] |= t.w[0] << n;
	auto out = *diagram_cover(t);
	for (auto& c : out)
		for (int_t& l : c) {
			const int_t v = atoms[lit_var(l) - 1];
			l = l > 0 ? v : -v;
		}
	return out;
}

// Both covers need every leading literal in every clause. Take them in
// one walk so a long conjunction needs no support scan per literal.
template <typename H>
std::optional<cover_t> diagram_cover_split(const H& f) {
	auto [cube, g] = f->leading_cube();
	if (cube.empty()) return diagram_cover(f);
	std::optional<cover_t> cover = g->is_one()
		? std::optional<cover_t>(cover_t{ {} }) : diagram_cover(g);
	if (!cover) return cover;
	// the canonical rank of every atom of the cover, each name read once
	std::vector<std::pair<std::string, int_t>> named;
	std::set<int_t> atoms;
	for (int_t l : cube) atoms.insert(l < 0 ? -l : l);
	for (const auto& c : *cover)
		for (int_t l : c) atoms.insert(l < 0 ? -l : l);
	named.reserve(atoms.size());
	for (int_t v : atoms) named.emplace_back(canonical_var_name(v), v);
	std::sort(named.begin(), named.end());
	std::map<int_t, size_t> rank;
	for (size_t i = 0; i < named.size(); ++i) rank.emplace(named[i].second, i);
	auto before = [&rank](int_t a, int_t b) {
		return rank.at(a < 0 ? -a : a) < rank.at(b < 0 ? -b : b);
	};
	std::sort(cube.begin(), cube.end(), before);
	for (auto& c : *cover) {
		std::vector<int_t> merged;
		merged.reserve(c.size() + cube.size());
		std::merge(c.begin(), c.end(), cube.begin(), cube.end(),
			std::back_inserter(merged), before);
		c = std::move(merged);
	}
	return cover;
}

} // namespace bdd_canonical_detail

/**
 * @brief The canonical cover of @p f (a function over Bool): a sum of
 * products whose disjunction is @p f and from which no clause can be dropped,
 * computed with the atoms in the canonical order (canonical_var_less).
 *
 * Two covers are computed: the irredundant cover of the Minato-Morreale
 * procedure, and the paths to 1 of the decision diagram in that order. The
 * paths are taken when they have fewer clauses, or as many and fewer
 * literals; the first cover otherwise. Neither alone is safe: the paths of a
 * multiplexer whose data atoms are named before its selectors are many where
 * its cover is a handful of clauses, and a cyclic function has 6 cover
 * clauses where its paths have 4.
 *
 * Each clause is a list of literals (+var for the variable, -var for its
 * complement) in canonical order. The result depends only on the function
 * and the names of its variables, never on the order in which they were
 * first seen. Empty for 0, one empty clause for 1.
 *
 * A function of at most bdd_canonical_detail::table_max_atoms (12) atoms is
 * covered on its truth table, which builds no node of the decision-diagram
 * table, whatever the number of clauses. A function of more atoms is covered
 * by the same procedure on the engine's diagram (diagram_cover): it splits on
 * the atoms in canonical order but takes every cofactor on the shared
 * diagram in the engine's order and polls the limits of the command.
 * nullopt for such a function when both covers have more than
 * bdd_canonical_detail::diagram_max_clauses (256) clauses, or when the node
 * table ran full. The printer then tries the dual or Shannon form.
 */
template <typename H>
std::optional<std::vector<std::vector<int_t>>> canonical_cover(const H& f) {
	static_assert(canonical_is_bool<H>, "canonical_cover: a function over Bool");
	if (f->is_zero()) return std::vector<std::vector<int_t>>{};
	if (f->is_one()) return std::vector<std::vector<int_t>>{ {} };
	// the support is sorted only for the truth table: a value of more
	// atoms may have as many as the node table holds
	const std::set<int_t> support = f->get_vars();
	if (support.size() > bdd_canonical_detail::table_max_atoms)
		return bdd_canonical_detail::diagram_cover_split(f);
	return bdd_canonical_detail::table_cover(f, canonical_vars(support));
}

/**
 * @brief The canonical total order of functions over Bool: -1, 0 or 1 as
 * @p f comes before, equals or comes after @p g.
 *
 * With x the first atom (canonical_var_less) either depends on, compare the
 * cofactors at x = 1 first and at x = 0 second; 0 comes before 1. This is
 * the order of the truth tables over the atoms in canonical order, read as
 * binary numbers with the first atom most significant. So it extends the
 * Boolean order: f <= g as functions implies a result <= 0, and a least
 * element of a set of functions is also its first in this order. It is
 * independent of the order in which the variables were first seen.
 *
 * It builds cofactors in the shared node table and has no memo, so its cost
 * can grow exponentially with the number of atoms, and on a full table its
 * result is unreliable.
 */
template <typename H>
int canonical_compare(const H& f, const H& g) {
	static_assert(canonical_is_bool<H>, "canonical_compare: functions over Bool");
	if (f == g) return 0;
	if (f->is_zero() || g->is_one()) return -1;
	if (f->is_one() || g->is_zero()) return 1;
	// f and g are not constant here, so they depend on some atom
	const int_t x = *bdd_canonical_detail::top_atom(f, g);
	if (int c = canonical_compare(f->sub1((size_t) x),
		g->sub1((size_t) x)); c != 0) return c;
	return canonical_compare(f->sub0((size_t) x), g->sub0((size_t) x));
}

/**
 * @brief One canonical cover in the shape of dnf(), or nullopt
 * when the printer needs another representation.
 */
template <typename H>
auto printed_clauses(const H& f) -> std::optional<decltype(f->dnf())> {
	if constexpr (canonical_is_bool<H>) {
		if (auto cover = canonical_cover(f)) {
			decltype(f->dnf()) r;
			const auto one = H::element_type::one()->get_uelim();
			for (auto& c : *cover) r.emplace(one, std::move(c));
			return r;
		}
	}
	return std::nullopt;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__BDDS__BDD_CANONICAL_H__
