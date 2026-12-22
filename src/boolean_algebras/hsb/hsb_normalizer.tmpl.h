// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_NORMALIZER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_NORMALIZER_TMPL_H__

#include "boolean_algebras/hsb/hsb.h"

#include <algorithm>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <tuple>
#include <unordered_set>

namespace idni::tau_lang {

// =============================================================================
// Normal form helpers: leaf normalization and the cell decomposition
// — shared LRA infrastructure (linear_constraint, lra_session, …) comes from
//   hsb_splitter.tmpl.h which is included before this header.
// =============================================================================

namespace detail {

/// Returns @p root with every halfspace leaf replaced by its normalize()d form
/// (highest-indexed coefficient ±1); unchanged leaves keep their node.
inline tref normalize_all_leaves(tref root) {
	auto f = [](tref n) -> tref {
		auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
		if (k != hsb::kind::halfspace) return n;
		size_t idx = hsb_tree::get(n).value.data;
		const auto& h = hsb_halfspace_pool::get(idx);
		auto hn = h.normalize();
		if (hn == h) return n;
		return hsb::mk_hs(hn);
	};
	return post_order<hsb_node>(root).apply_unique(f);
}

/// Boundary expression for x[var_idx] derived from a normalized halfspace.
struct boundary {
	std::vector<hsb_rational> bw; ///< coefficients for x[0]..x[var_idx-1]
	hsb_rational bb;              ///< constant term
	bool upper = true;      ///< true = upper bound (h.w[i]>0), false = lower bound
};

/// Build the boundary for halfspace @p h at variable @p i, solving h for x[i].
/// @pre h is normalized with |h.w[i]| = 1 and no non-zero coefficient above i.
inline boundary make_boundary(const hsb_halfspace& h, size_t i) {
	boundary bd;
	bd.bw.assign(i, hsb_rational{});
	if (h.w[i].sign() > 0) { // upper: x[i] ≤ B  →  B = -Σ_{k<i} h.w[k]*x[k] - h.b
		bd.upper = true;
		for (size_t k = 0; k < i; ++k) bd.bw[k] = -h.w[k];
		bd.bb = -h.b;
	} else {             // lower: x[i] ≥ B  →  B = +Σ_{k<i} h.w[k]*x[k] + h.b
		bd.upper = false;
		for (size_t k = 0; k < i; ++k) bd.bw[k] = h.w[k];
		bd.bb = h.b;
	}
	return bd;
}

/// Lexicographic less-than on boundary (bw, bb) — ignores upper/lower flag.
/// Missing components read as 0.
inline bool boundary_lt(const boundary& a, const boundary& b_) {
	static const hsb_rational zero;
	size_t n = std::max(a.bw.size(), b_.bw.size());
	for (size_t k = 0; k < n; ++k) {
		const auto& lv = k < a.bw.size()  ? a.bw[k]  : zero;
		const auto& rv = k < b_.bw.size() ? b_.bw[k] : zero;
		if (auto c = lv <=> rv; c != 0) return c < 0;
	}
	return a.bb < b_.bb;
}

/// Two boundaries represent the same hyperplane iff (bw, bb) are equal,
/// missing components reading as 0.
inline bool boundary_eq(const boundary& a, const boundary& b_) {
	return !boundary_lt(a, b_) && !boundary_lt(b_, a);
}

/// Build the linear_constraint encoding a bound of x[i] by @p bd in @p dim
/// dimensions: x[i] <= B when @p upper, else the strict x[i] > B. The flag
/// @p upper overrides bd.upper.
inline linear_constraint make_interval_constraint(
	const boundary& bd, size_t i, size_t dim, bool upper)
{
	linear_constraint lc;
	lc.w.assign(dim, hsb_rational{});
	lc.strict = !upper;
	if (upper) {
		lc.w[i] = 1;
		for (size_t k = 0; k < i && k < bd.bw.size(); ++k) lc.w[k] = -bd.bw[k];
		lc.b = -bd.bb;
	} else {
		lc.w[i] = -1;
		for (size_t k = 0; k < i && k < bd.bw.size(); ++k) lc.w[k] = bd.bw[k];
		lc.b = bd.bb;
	}
	return lc;
}

/// The kind of the root of @p n.
inline hsb::kind kind_of(tref n) {
	return static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
}

/// Whether @p h mentions x[@p i].
inline bool mentions(const hsb_halfspace& h, size_t i) {
	return i < h.w.size() && !h.w[i].is_zero();
}

/// Whether halfspace @p h, which mentions x[@p i], holds on side @p s of its
/// boundary: +1 for x[i] <= B, -1 for x[i] > B.
inline bool holds(const hsb_halfspace& h, size_t i, int s) {
	return (h.w[i].sign() > 0) == (s > 0);
}

/// The truth of a halfspace leaf where it is decided, nullopt elsewhere.
using leaf_decision = std::function<std::optional<bool>(const hsb_halfspace&)>;

/// @p n, an and/or tree over halfspace leaves, with every leaf @p decide
/// decides replaced by top or bottom and the tree simplified, so a decided
/// formula is top or bottom itself.
inline tref residual(tref n, const leaf_decision& decide,
	std::unordered_map<tref, tref>& memo)
{
	if (auto it = memo.find(n); it != memo.end()) return it->second;
	tref out = n;
	switch (kind_of(n)) {
	case hsb::kind::halfspace:
		if (auto d = decide(hsb_halfspace_pool::get(
				hsb_tree::get(n).value.data)))
			out = *d ? hsb::mk_top() : hsb::mk_bot();
		break;
	case hsb::kind::and_:
	case hsb::kind::or_: {
		const bool conj = kind_of(n) == hsb::kind::and_;
		const auto absorbing = conj ? hsb::kind::bot : hsb::kind::top;
		const auto neutral = conj ? hsb::kind::top : hsb::kind::bot;
		tref a = hsb_tree::get(n).first(), b = hsb_tree::get(n).second();
		tref l = residual(a, decide, memo);
		if (kind_of(l) == absorbing) { out = l; break; }
		tref r = residual(b, decide, memo);
		if (kind_of(r) == absorbing) out = r;
		else if (kind_of(l) == neutral) out = r;
		else if (kind_of(r) == neutral) out = l;
		else if (l != a || r != b)
			out = conj ? hsb::mk_and(l, r) : hsb::mk_or(l, r);
		break;
	}
	default: break;
	}
	memo.emplace(n, out);
	return out;
}

/// @p n with every leaf decided by @p decide replaced (see @ref residual).
inline tref residual(tref n, const leaf_decision& decide) {
	std::unordered_map<tref, tref> memo;
	return residual(n, decide, memo);
}

/// The least boundary (by boundary_lt) of x[@p i] among the leaves of @p n,
/// nullopt when no leaf mentions x[i].
inline std::optional<boundary> least_boundary(tref n, size_t i) {
	std::optional<boundary> least;
	std::unordered_set<tref> seen;
	std::vector<tref> todo{ n };
	while (!todo.empty()) {
		tref m = todo.back();
		todo.pop_back();
		if (!seen.insert(m).second) continue;
		switch (kind_of(m)) {
		case hsb::kind::halfspace: {
			const auto& h = hsb_halfspace_pool::get(
				hsb_tree::get(m).value.data);
			if (!mentions(h, i)) break;
			auto bd = make_boundary(h, i);
			if (!least || boundary_lt(bd, *least)) least = std::move(bd);
			break;
		}
		case hsb::kind::and_:
		case hsb::kind::or_:
			todo.push_back(hsb_tree::get(m).first());
			todo.push_back(hsb_tree::get(m).second());
			break;
		default: break;
		}
	}
	return least;
}

/// The cells of a formula: x[i] is split, from the highest variable down, on
/// the side of each boundary the formula still reads, until the formula is
/// decided. Only LRA-feasible sides are kept, so the cells partition the
/// space even where two boundaries cross; a side the path already forces
/// adds no constraint.
struct cell_decomposition {
	size_t dim;
	/// The interval constraints chosen so far, LRA-feasible.
	std::vector<linear_constraint> path;
	/// Holds the constraints of @ref path.
	lra_session lra;
	/// One clause per cell of the formula.
	std::vector<std::vector<linear_constraint>> cells;

	explicit cell_decomposition(size_t dim_) : dim(dim_), lra(dim_) {}

	/// Adds the cells of @p f within the path.
	/// @pre @p f is an and/or tree over leaves that mention no variable
	/// above x[@p i], and the path is LRA-feasible
	void run(tref f, std::ptrdiff_t i) {
		poll_limits();
		switch (kind_of(f)) {
		case hsb::kind::bot: return;
		case hsb::kind::top:
			cells.push_back(path);
			return;
		default: break;
		}
		DBG(assert(i >= 0);)
		if (i < 0) return;
		// Skip the indices f does not mention in a loop: one recursion per
		// index overflowed the stack for a high index with no cap.
		std::optional<boundary> bd = least_boundary(f, static_cast<size_t>(i));
		while (!bd) {
			if (--i < 0) return;
			poll_limits();
			bd = least_boundary(f, static_cast<size_t>(i));
		}
		const size_t v = static_cast<size_t>(i);
		const auto le = make_interval_constraint(*bd, v, dim, true);
		const auto gt = make_interval_constraint(*bd, v, dim, false);
		auto feasible = [this](const linear_constraint& c) {
			lra.push(c);
			const bool ok = lra.feasible();
			lra.pop();
			return ok;
		};
		const bool le_ok = feasible(le), gt_ok = feasible(gt);
		const bool both = le_ok && gt_ok;
		for (int s : { 1, -1 }) {
			if (!(s > 0 ? le_ok : gt_ok)) continue;
			if (both) {
				path.push_back(s > 0 ? le : gt);
				lra.push(path.back());
			}
			const boundary& b = *bd;
			run(residual(f, [&](const hsb_halfspace& h)
				-> std::optional<bool>
			{
				if (mentions(h, v) && boundary_eq(make_boundary(h, v), b))
					return holds(h, v, s);
				return std::nullopt;
			}), i);
			if (both) { lra.pop(); path.pop_back(); }
		}
	}
};

/// One cell: a conjunction of normalized halfspaces, sorted, no repeats.
using hsb_cell = std::vector<hsb_halfspace>;

/// The LRA constraint of @p h, with the strictness its leading sign gives.
inline linear_constraint constraint_of(const hsb_halfspace& h) {
	return { h.w, h.b, h.is_strict() };
}

/// The cell of a decomposition clause, padded to @p dim dimensions.
inline hsb_cell to_cell(const std::vector<linear_constraint>& clause,
	size_t dim)
{
	hsb_cell c;
	for (const auto& lc : clause) {
		hsb_halfspace h;
		h.w = lc.w;
		if (h.w.size() < dim) h.w.resize(dim);
		h.b = lc.b;
		c.push_back(h.normalize());
	}
	std::sort(c.begin(), c.end());
	c.erase(std::unique(c.begin(), c.end()), c.end());
	return c;
}

/// Drops from @p c every halfspace the others imply. One solver serves the
/// whole pass: the halfspaces kept so far stay asserted, and only those after
/// the one tried (and its complement) are pushed and popped for each try.
/// What is asked at each step is what asking afresh would ask, about the
/// halfspaces left at that step.
inline void drop_redundant(hsb_cell& c, size_t dim) {
	lra_session lra(dim);
	for (size_t k = 0; k < c.size(); ) {
		for (size_t j = k + 1; j < c.size(); ++j)
			lra.push(constraint_of(c[j]));
		lra.push(constraint_of(c[k].negate()));
		const bool redundant = !lra.feasible();
		for (size_t j = k + 1; j < c.size(); ++j) lra.pop();
		lra.pop();
		if (redundant) c.erase(c.begin() + static_cast<std::ptrdiff_t>(k));
		else lra.push(constraint_of(c[k++]));
	}
}

/// Whether every point of one cell lies in a halfspace, asked of many
/// halfspaces: the solver holds the cell once, and each question pushes and
/// pops only the complement of its halfspace.
class cell_implier {
public:
	cell_implier(const hsb_cell& c, size_t dim) : cell(c), dim(dim) {}
	/// Whether every point of the cell lies in @p h.
	bool implies(const hsb_halfspace& h) {
		if (std::binary_search(cell.begin(), cell.end(), h)) return true;
		if (!lra) {
			lra.emplace(dim);
			for (const auto& g : cell) lra->push(constraint_of(g));
		}
		lra->push(constraint_of(h.negate()));
		const bool r = !lra->feasible();
		lra->pop();
		return r;
	}
private:
	const hsb_cell& cell;
	size_t dim;
	std::optional<lra_session> lra;
};

/// The convex union of @p p, which holds @p h, and @p q, which holds its
/// complement @p nh, when there is one. The union of two cells split by h is
/// convex exactly when each other halfspace of either cell holds on the
/// other cell; it is then their conjunction.
inline std::optional<hsb_cell> convex_union(const hsb_cell& p,
	const hsb_cell& q, const hsb_halfspace& h, const hsb_halfspace& nh,
	size_t dim)
{
	cell_implier in_q(q, dim), in_p(p, dim);
	for (const auto& g : p)
		if (g != h && !in_q.implies(g)) return std::nullopt;
	for (const auto& g : q)
		if (g != nh && !in_p.implies(g)) return std::nullopt;
	hsb_cell u;
	for (const auto& g : p) if (g != h) u.push_back(g);
	for (const auto& g : q) if (g != nh) u.push_back(g);
	std::sort(u.begin(), u.end());
	u.erase(std::unique(u.begin(), u.end()), u.end());
	drop_redundant(u, dim);
	return u;
}

/// Merges two cells of @p cells while their union is convex.
///
/// The scan restarts after each merge, as the merge order fixes the cells that
/// result. What a restart does not repeat is the work: `holders` is updated for
/// the one merge instead of rebuilt, and a pair of unchanged cells that has no
/// convex union (the answer depends on the two cells and the splitting
/// halfspace alone) is not asked about again.
inline void merge_cells(std::vector<hsb_cell>& cells, size_t dim) {
	// holders[h]: the indices, ascending, of the cells that hold h
	std::map<hsb_halfspace, std::vector<size_t>> holders;
	for (size_t c = 0; c < cells.size(); ++c)
		for (const auto& h : cells[c]) holders[h].push_back(c);
	// a cell is named by an id that a merge replaces, so a pair of ids names
	// a pair of cell contents
	std::vector<size_t> ids(cells.size());
	std::iota(ids.begin(), ids.end(), size_t{0});
	size_t next_id = cells.size();
	std::set<std::tuple<size_t, size_t, hsb_halfspace>> none;
	for (bool merged = true; merged; ) {
		merged = false;
		for (size_t p = 0; p < cells.size() && !merged; ++p)
			for (const auto& h : cells[p]) {
				auto it = holders.find(h.negate().normalize());
				if (it == holders.end()) continue;
				const auto nh = it->first;
				for (size_t q : it->second) {
					if (q == p) continue;
					const auto key = std::make_tuple(ids[p], ids[q], h);
					if (none.count(key)) continue;
					auto u = convex_union(cells[p], cells[q], h, nh, dim);
					if (!u) { none.insert(key); continue; }
					cells[p] = std::move(*u);
					cells.erase(cells.begin()
						+ static_cast<std::ptrdiff_t>(q));
					ids[p] = next_id++;
					ids.erase(ids.begin() + static_cast<std::ptrdiff_t>(q));
					// the merge removed cell q and changed cell p
					const size_t np = p > q ? p - 1 : p;
					for (auto hi = holders.begin(); hi != holders.end(); ) {
						auto& v = hi->second;
						v.erase(std::remove_if(v.begin(), v.end(),
							[&](size_t i) { return i == p || i == q; }),
							v.end());
						for (auto& i : v) if (i > q) --i;
						if (v.empty()) hi = holders.erase(hi);
						else ++hi;
					}
					for (const auto& g : cells[np]) {
						auto& v = holders[g];
						v.insert(std::lower_bound(v.begin(), v.end(), np), np);
					}
					merged = true;
					break;
				}
				if (merged) break;
			}
	}
}

/// The hsb value of @p cells, in sorted order: no cell gives bottom, an empty
/// cell gives top.
inline hsb reconstruct_hsb(std::vector<hsb_cell> cells) {
	std::sort(cells.begin(), cells.end());
	hsb result = hsb::bottom();
	for (const auto& cell : cells) {
		if (cell.empty()) return hsb::top();
		hsb conj = hsb::top();
		for (const auto& h : cell) conj = conj & hsb::from_halfspace(h);
		result = result | conj;
	}
	return result;
}

} // namespace detail

// =============================================================================
// Public API — normalize_hsb
// =============================================================================

/**
 * @brief The normal form of @p x: a disjunction of disjoint convex cells.
 *
 * The cells come from splitting each variable, from the highest down, on the
 * boundaries the formula reads, without expanding it to a DNF. Each cell then
 * keeps no halfspace the others imply, two cells whose union is convex are
 * merged, and the cells and their halfspaces are sorted. Two equal sets over
 * one variable get the same tree.
 * @param x the value to normalize
 * @return bottom or top when @p x is empty or full, @p x itself when it
 * mentions no variable, else the cells. The splitting ends by itself, on
 * the finitely many boundaries @p x reads, and polls the limits of the
 * command as it goes: no count of cells ends it.
 */
inline hsb normalize_hsb(const hsb& x) {
	auto k = x.root_kind();
	if (k == hsb::kind::bot || k == hsb::kind::top) return x;
	if (is_hsb_zero(x)) return hsb::bottom();
	if (is_hsb_one(x))  return hsb::top();

	auto nnf_root  = detail::to_nnf(x.root_ref());
	auto norm_root = detail::normalize_all_leaves(nnf_root);

	size_t dim = detail::infer_dim(norm_root);
	if (dim == 0) return x;

	// A leaf that mentions no variable is a constant.
	norm_root = detail::residual(norm_root, [dim](const hsb_halfspace& h)
		-> std::optional<bool>
	{
		for (size_t i = 0; i < dim; ++i)
			if (detail::mentions(h, i)) return std::nullopt;
		return h.contains({});
	});

	detail::cell_decomposition dec(dim);
	dec.run(norm_root, static_cast<std::ptrdiff_t>(dim) - 1);
	if (dec.cells.empty()) return hsb::bottom();

	std::vector<detail::hsb_cell> cells;
	cells.reserve(dec.cells.size());
	for (const auto& clause : dec.cells) {
		poll_limits();
		cells.push_back(detail::to_cell(clause, dim));
		detail::drop_redundant(cells.back(), dim);
	}
	detail::merge_cells(cells, dim);
	return detail::reconstruct_hsb(std::move(cells));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_NORMALIZER_TMPL_H__
