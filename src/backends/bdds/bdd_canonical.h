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
#include <type_traits>
#include <set>
#include <string>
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

/// The variables @p f depends on, in the canonical order of atoms.
template <typename H>
std::vector<int_t> canonical_vars(const H& f) {
	std::set<int_t> s = f->get_vars();
	std::vector<int_t> v(s.begin(), s.end());
	std::sort(v.begin(), v.end(), canonical_var_less);
	return v;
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
	for (int_t v : U->get_vars()) vs.insert(v);
	if (vs.empty()) return std::nullopt;
	return *std::min_element(vs.begin(), vs.end(), canonical_var_less);
}

using cover_t = std::vector<std::vector<int_t>>;

// --- the cover of a function of few atoms, on its truth table ---------------
// A function of the atoms 0..n-1 (the support of the value, in canonical
// order) is its truth table: bit r is the value at row r, whose bit i is the
// value of atom i. Nothing here builds a decision-diagram node.

// Supports up to this many atoms are covered on truth tables (4096 rows).
inline constexpr size_t table_max_atoms = 12;

struct table {
	std::vector<uint64_t> w;
	auto operator<=>(const table&) const = default;
};

// The table operations work on whole 64-bit words; below 6 atoms the one
// word holds 2^n rows, and the bits above them stay 0.
inline size_t t_rows(size_t n) { return size_t(1) << n; }
inline uint64_t t_last_mask(size_t n) {
	return n >= 6 ? ~uint64_t(0) : (uint64_t(1) << t_rows(n)) - 1;
}
// the rows whose bit i (i < 6) is 0, within a word
inline constexpr uint64_t t_low_rows[6] = {
	0x5555555555555555ULL, 0x3333333333333333ULL, 0x0F0F0F0F0F0F0F0FULL,
	0x00FF00FF00FF00FFULL, 0x0000FFFF0000FFFFULL, 0x00000000FFFFFFFFULL };
inline void t_set(table& t, size_t r) { t.w[r >> 6] |= uint64_t(1) << (r & 63); }
inline table t_empty(size_t n) {
	return table{ std::vector<uint64_t>((t_rows(n) + 63) / 64, 0) };
}
inline table t_full(size_t n) {
	table t{ std::vector<uint64_t>((t_rows(n) + 63) / 64, ~uint64_t(0)) };
	t.w.back() &= t_last_mask(n);
	return t;
}
inline bool t_is_zero(const table& t) {
	return std::all_of(t.w.begin(), t.w.end(), [](uint64_t x) { return x == 0; });
}
inline table t_and(const table& a, const table& b) {
	table r = a;
	for (size_t i = 0; i < r.w.size(); ++i) r.w[i] &= b.w[i];
	return r;
}
inline table t_or(const table& a, const table& b) {
	table r = a;
	for (size_t i = 0; i < r.w.size(); ++i) r.w[i] |= b.w[i];
	return r;
}
inline table t_not(const table& a, size_t n) {
	table r = a;
	for (auto& x : r.w) x = ~x;
	r.w.back() &= t_last_mask(n);
	return r;
}
// the cofactor at atom i := b, as a table over the same atoms: every row
// takes the value of the row with bit i set to b
inline table t_cofactor(const table& t, size_t n, size_t i, bool b) {
	table r = t;
	if (i < 6) {
		const uint64_t lo = t_low_rows[i], hi = ~lo;
		const unsigned s = 1u << i;
		for (auto& x : r.w)
			x = b ? (x & hi) | ((x & hi) >> s) : (x & lo) | ((x & lo) << s);
		r.w.back() &= t_last_mask(n);
	} else {
		const size_t m = size_t(1) << (i - 6);
		for (size_t k = 0; k < r.w.size(); ++k)
			r.w[k] = t.w[b ? (k | m) : (k & ~m)];
	}
	return r;
}
inline table t_literal(size_t n, size_t i) {
	table r = t_empty(n);
	for (size_t k = 0; k < r.w.size(); ++k)
		r.w[k] = i < 6 ? ~t_low_rows[i]
			: ((k >> (i - 6)) & 1) != 0 ? ~uint64_t(0) : 0;
	r.w.back() &= t_last_mask(n);
	return r;
}

using table_memo = std::map<std::pair<table, table>, std::pair<table, cover_t>>;

// Minato-Morreale on truth tables, splitting on the first atom (in the
// canonical order) that L or U depends on; `one` is t_full(n).
inline table isop_table(const table& L, const table& U, size_t n,
	const table& one, cover_t& out, table_memo& memo)
{
	if (t_is_zero(L)) return L;
	if (U == one) { out.emplace_back(); return U; }
	if (auto it = memo.find({ L, U }); it != memo.end()) {
		out.insert(out.end(), it->second.second.begin(),
			it->second.second.end());
		return it->second.first;
	}
	size_t x = n;
	table L0, L1, U0, U1;
	for (size_t i = 0; i < n; ++i) {
		L0 = t_cofactor(L, n, i, false);
		L1 = t_cofactor(L, n, i, true);
		U0 = t_cofactor(U, n, i, false);
		U1 = t_cofactor(U, n, i, true);
		if (L0 != L1 || U0 != U1) { x = i; break; }
	}
	// L <= U, L != 0 and U != 1 leave an atom one of them depends on
	if (x == n) return L;
	cover_t c0, c1, cd;
	const table R0 = isop_table(t_and(L0, t_not(U1, n)), U0, n, one, c0, memo);
	const table R1 = isop_table(t_and(L1, t_not(U0, n)), U1, n, one, c1, memo);
	const table Rd = isop_table(t_or(t_and(L0, t_not(R0, n)),
		t_and(L1, t_not(R1, n))), t_and(U0, U1), n, one, cd, memo);
	const table xv = t_literal(n, x);
	const table R = t_or(t_or(t_and(t_not(xv, n), R0), t_and(xv, R1)), Rd);
	cover_t cover;
	// atoms are numbered here; atom x becomes -(x+1) / x+1 and is mapped to
	// its variable by the caller
	const int_t lit = (int_t) x + 1;
	for (auto& c : c0) { c.insert(c.begin(), -lit); cover.push_back(std::move(c)); }
	for (auto& c : c1) { c.insert(c.begin(), lit); cover.push_back(std::move(c)); }
	for (auto& c : cd) cover.push_back(std::move(c));
	out.insert(out.end(), cover.begin(), cover.end());
	memo.emplace(std::make_pair(L, U), std::make_pair(R, std::move(cover)));
	return R;
}

// The paths to 1 of the diagram of t with the atoms in canonical order, the
// high branch first, appended to `out`; false when there are more than
// `budget` (out is then incomplete).
inline bool table_paths(const table& t, size_t n, size_t k, const table& one,
	std::vector<int_t>& cur, cover_t& out, size_t budget)
{
	if (t_is_zero(t)) return true;
	if (t == one) {
		if (out.size() >= budget) return false;
		out.push_back(cur);
		return true;
	}
	for (size_t i = k; i < n; ++i) {
		const table h = t_cofactor(t, n, i, true);
		const table l = t_cofactor(t, n, i, false);
		if (h == l) continue;
		const int_t lit = (int_t) i + 1;
		cur.push_back(lit);
		if (!table_paths(h, n, i + 1, one, cur, out, budget)) return false;
		cur.back() = -lit;
		if (!table_paths(l, n, i + 1, one, cur, out, budget)) return false;
		cur.pop_back();
		return true;
	}
	return true;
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

// The cover of f over its atoms in canonical order, on f's truth table
// (read with eval, which builds no node).
template <typename H>
cover_t table_cover(const H& f, const std::vector<int_t>& atoms) {
	const size_t n = atoms.size();
	table t = t_empty(n);
	using leaf = std::remove_cvref_t<decltype(f->get_uelim())>;
	std::map<int_t, leaf> m;
	for (size_t x = 0; x < t_rows(n); ++x) {
		for (size_t i = 0; i < n; ++i) m[atoms[i]] = leaf(((x >> i) & 1) != 0);
		if (f->eval(m) == true) t_set(t, x);
	}
	const table one = t_full(n);
	cover_t out;
	table_memo memo;
	isop_table(t, t, n, one, out, memo);
	cover_t paths;
	std::vector<int_t> cur;
	if (table_paths(t, n, 0, one, cur, paths, out.size())
		&& smaller(paths, out)) out = std::move(paths);
	for (auto& c : out)
		for (int_t& l : c)
			l = l > 0 ? atoms[(size_t) l - 1] : -atoms[(size_t) (-l) - 1];
	return out;
}

// --- the cover of a function of more atoms, on the engine's diagram ---------
// Above table_max_atoms the truth table is too large. The same two covers
// are then computed on the handles: the atom to split on is still the first
// in the canonical order that the functions depend on, but every cofactor,
// conjunction and complement is taken on the engine's own diagram (in the
// order of ids), so no diagram in name order is built and the clauses depend
// only on the function and the names of its atoms. The steps build nodes in
// the shared table, which the next collection frees once no handle holds
// them; each step polls the limits of the command (global_limits.h), so a
// large print ends at the time or memory limit like any other work.

// The most clauses a cover of more than table_max_atoms atoms may have; the
// value of a larger one prints the engine's own text. The same
// bound as the printer's on the engine's clauses (bdd_print_dnf_clauses): a
// value whose clauses are more prints in Shannon form, which is far shorter
// than the clauses of, say, a parity.
inline constexpr size_t diagram_max_clauses = 256;

template <typename H>
struct diagram_entry {
	// L and U keep their handles, and so the keys' addresses, alive
	H L, U, R;
	cover_t cover;
};

template <typename H>
struct diagram_state {
	// by the addresses of the interned handles of L and U: one function has
	// one handle, and comparing hbdd by value would split on names
	std::map<std::pair<const void*, const void*>, diagram_entry<H>> memo;
	// the clauses of the final cover so far: every clause a step emits,
	// at a leaf or from the memo, ends up in it
	size_t clauses = 0;
	size_t budget = diagram_max_clauses;
};

// Minato-Morreale on the engine's diagram, as isop_table, with the literals
// the variables themselves; R gets the function the cover denotes. False
// when the cover has more than s.budget clauses (out is then incomplete).
template <typename H>
bool isop_diagram(const H& L, const H& U, H& R, cover_t& out,
	diagram_state<H>& s)
{
	poll_limits();
	if (L->is_zero()) { R = L; return true; }
	if (U->is_one()) {
		if (++s.clauses > s.budget) return false;
		out.emplace_back();
		R = U;
		return true;
	}
	if (auto it = s.memo.find({ L.get(), U.get() }); it != s.memo.end()) {
		const cover_t& c = it->second.cover;
		if ((s.clauses += c.size()) > s.budget) return false;
		out.insert(out.end(), c.begin(), c.end());
		R = it->second.R;
		return true;
	}
	// L <= U, L != 0 and U != 1 leave an atom one of them depends on
	const std::optional<int_t> top = top_atom(L, U);
	if (!top) { R = L; return true; }
	const int_t x = *top;
	const size_t v = (size_t) x;
	const H L0 = L->sub0(v), L1 = L->sub1(v);
	const H U0 = U->sub0(v), U1 = U->sub1(v);
	cover_t c0, c1, cd;
	H R0, R1, Rd;
	if (!isop_diagram(L0 & ~U1, U0, R0, c0, s)) return false;
	if (!isop_diagram(L1 & ~U0, U1, R1, c1, s)) return false;
	if (!isop_diagram((L0 & ~R0) | (L1 & ~R1), U0 & U1, Rd, cd, s))
		return false;
	const H xv = H::element_type::bit(true, (uint_t) x);
	R = (~xv & R0) | (xv & R1) | Rd;
	cover_t cover;
	for (auto& c : c0) { c.insert(c.begin(), -x); cover.push_back(std::move(c)); }
	for (auto& c : c1) { c.insert(c.begin(), x); cover.push_back(std::move(c)); }
	for (auto& c : cd) cover.push_back(std::move(c));
	out.insert(out.end(), cover.begin(), cover.end());
	s.memo.emplace(std::make_pair(L.get(), U.get()),
		diagram_entry<H>{ L, U, R, std::move(cover) });
	return true;
}

// The paths to 1 of the diagram of f with the atoms in canonical order, the
// high branch first, appended to `out`, as table_paths: each branch is a
// cofactor on the engine's diagram. False when there are more than `budget`
// (out is then incomplete).
template <typename H>
bool diagram_paths(const H& f, std::vector<int_t>& cur, cover_t& out,
	size_t budget)
{
	poll_limits();
	if (f->is_zero()) return true;
	if (f->is_one()) {
		if (out.size() >= budget) return false;
		out.push_back(cur);
		return true;
	}
	const std::optional<int_t> top = top_atom(f, f);
	if (!top) return true;
	const int_t x = *top;
	cur.push_back(x);
	if (!diagram_paths(f->sub1((size_t) x), cur, out, budget)) return false;
	cur.back() = -x;
	if (!diagram_paths(f->sub0((size_t) x), cur, out, budget)) return false;
	cur.pop_back();
	return true;
}

// The cover of f (not constant) on the engine's diagram, chosen between the
// irredundant cover and the paths as table_cover chooses; nullopt when both
// have more than diagram_max_clauses clauses, or when the node table ran
// full meanwhile (bdd_node_table_exhausted: the steps answered F, and the
// flag stays up for the boundary to report).
template <typename H>
std::optional<cover_t> diagram_cover(const H& f) {
	diagram_state<H> s;
	cover_t out;
	H R;
	const bool fits = isop_diagram(f, f, R, out, s);
	cover_t paths;
	std::vector<int_t> cur;
	const bool paths_fit = diagram_paths(f, cur, paths,
		fits ? out.size() : diagram_max_clauses);
	if (bdd_node_table_exhausted) return std::nullopt;
	if (paths_fit && (!fits || smaller(paths, out))) return paths;
	if (fits) return out;
	return std::nullopt;
}

// diagram_cover(f) for f (not constant) as the cube of its leading literals
// (leading_cube: each a literal every implicant of f holds) and the function
// g below them, which depends on none of their atoms. On f, every step of
// both procedures does what it does on g, and a split on one of these atoms
// has a side that is 0 and adds the literal to the clauses of the other: the
// covers of f are those of g with the literals added, as many clauses and
// each in the canonical order. So g is covered and the literals are merged
// into its clauses; a conjunction of many atoms is not split atom by atom,
// each split reading the support of what is left.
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
 * the atoms in canonical order but takes every cofactor on the diagram the
 * engine already has, so it builds nodes in the shared table (in the engine's
 * order, never a diagram in name order) and polls the limits of the command.
 * nullopt for such a function when both covers have more than
 * bdd_canonical_detail::diagram_max_clauses (256) clauses, or when the node
 * table ran full: those are left to the engine's own text (see
 * printed_clauses).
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
	std::vector<int_t> atoms(support.begin(), support.end());
	std::sort(atoms.begin(), atoms.end(), canonical_var_less);
	return bdd_canonical_detail::table_cover(f, atoms);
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
 * result is unreliable. Nothing calls it yet.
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
 * @brief The clauses the printer shows for @p f, in the shape of dnf();
 * nullopt where the printer shows the engine's own text.
 *
 * Over Bool (sbf), the canonical cover, so the printed text does not depend
 * on the session's history. nullopt over any other leaf algebra, and for a
 * function over Bool that canonical_cover leaves to the engine (more than 12
 * atoms and more than 256 clauses either way): its text, the engine's clauses
 * or their Shannon form, follows the order in which the session first saw
 * the names.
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
