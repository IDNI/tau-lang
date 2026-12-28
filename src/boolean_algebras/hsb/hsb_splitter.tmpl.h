// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_SPLITTER_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_SPLITTER_TMPL_H__

#include "boolean_algebras/hsb/hsb.h"
#include "global_limits.h"
#include "product_walk.h"

#include <unordered_map>
#include <unordered_set>

namespace idni::tau_lang {

// =============================================================================
// detail — LP feasibility helpers (QF_LRA via cvc5)
// =============================================================================

// The hsb values live in a tree store of their own, which does not poll the
// limits of the command, and the solver runs in this process. So every
// solver call checks the limits first, and every loop of the normalization
// polls them (poll_limits, global_limits.h): a normal form can take
// thousands of solver calls and minutes.

namespace detail {

/// How many QF_LRA questions this thread saw cvc5 leave undecided, or answer
/// with a model value that does not parse. QF_LRA is decidable and these
/// solvers set no limit of their own (the command's limits stop the work at
/// check_limits, before cvc5 is asked), so either is a broken contract, not
/// a give-up. The helpers below have no error channel and read such an
/// answer conservatively (no point, not known to be empty); they count it
/// here, and the hsb descriptor turns a count that grew during its work
/// into an internal error, so the conservative reading never stands in for
/// an answer.
inline thread_local size_t lra_contract_breaks = 0;

/// One linear constraint `⟨w,x⟩ + b < 0` (or `<= 0`) handed to the LRA solver.
struct linear_constraint {
	/// Coefficients; entries past the dimension are ignored.
	std::vector<hsb_rational> w;
	/// Constant term.
	hsb_rational b;
	bool strict; ///< true => strict (<), false => non-strict (<=)
};

/// Collect all halfspace constraints from an AND-tree into @p out.
/// Returns false iff the node is null or structurally unsatisfiable (contains
/// bot).
/// @pre Must only be called on individual DNF clauses (pure conjunctions of
///      halfspaces); an or_/not_ node contributes no constraint, so the
///      clause is over-approximated.
inline bool collect_conjunction(tref n,
                                std::vector<linear_constraint>& out) {
	if (!n) return false;
	auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
	switch (k) {
	case hsb::kind::bot:  return false;
	case hsb::kind::top:  return true;
	case hsb::kind::halfspace: {
		const auto& hs = hsb_halfspace_pool::get(hsb_tree::get(n).value.data);
		out.push_back({hs.w, hs.b, hs.is_strict()});
		return true;
	}
	case hsb::kind::and_:
		return collect_conjunction(hsb_tree::get(n).first(), out)
		    && collect_conjunction(hsb_tree::get(n).second(), out);
	default:
		// or_/not_ should not appear in a DNF clause; treat conservatively.
		return true;
	}
}

/// The real variables x0…x_{dim-1} of a QF_LRA query.
inline std::vector<cvc5::Term> lra_vars(size_t dim,
		cvc5::TermManager& tm = cvc5_term_manager) {
	std::vector<cvc5::Term> vars(dim);
	const auto real = tm.getRealSort();
	for (size_t i = 0; i < dim; ++i)
		vars[i] = tm.mkConst(real, "x" + std::to_string(i));
	return vars;
}

/// The cvc5 term of @p c over @p vars. Every value enters cvc5 as its exact
/// fraction.
inline cvc5::Term lra_constraint_term(const linear_constraint& c,
		const std::vector<cvc5::Term>& vars,
		cvc5::TermManager& tm = cvc5_term_manager) {
	auto mk_rational = [&](const hsb_rational& v) {
		return tm.mkReal(v.to_fraction_string());
	};
	cvc5::Term sum = mk_rational(c.b);
	for (size_t i = 0; i < std::min(c.w.size(), vars.size()); ++i) {
		if (c.w[i].is_zero()) continue;
		auto prod = tm.mkTerm(cvc5::Kind::MULT, {mk_rational(c.w[i]), vars[i]});
		sum = tm.mkTerm(cvc5::Kind::ADD, {sum, prod});
	}
	return tm.mkTerm(c.strict ? cvc5::Kind::LT : cvc5::Kind::LEQ,
		{sum, tm.mkReal(0)});
}

/// Set up a cvc5 QF_LRA solver, create the variables, assert all constraints
/// in @p cs, and return the variable terms.
inline std::vector<cvc5::Term> setup_lra_solver(
		cvc5::Solver& solver,
		const std::vector<linear_constraint>& cs,
		size_t dim, cvc5::TermManager& tm = cvc5_term_manager) {
	solver.setOption("produce-models", "true");
	solver.setLogic("QF_LRA");
	auto vars = lra_vars(dim, tm);
	for (const auto& c : cs) solver.assertFormula(lra_constraint_term(c, vars, tm));
	return vars;
}

/// The cvc5 term of the formula @p n over @p vars, of size linear in the
/// shared nodes of @p n.
inline cvc5::Term lra_formula_term(tref n, const std::vector<cvc5::Term>& vars,
		std::unordered_map<tref, cvc5::Term>& memo) {
	if (!n) return cvc5_term_manager.mkBoolean(false);
	if (auto it = memo.find(n); it != memo.end()) return it->second;
	auto sub = [&](tref c) { return lra_formula_term(c, vars, memo); };
	const auto& t = hsb_tree::get(n);
	cvc5::Term out;
	switch (static_cast<hsb::kind>(t.value.nt)) {
	case hsb::kind::bot: out = cvc5_term_manager.mkBoolean(false); break;
	case hsb::kind::top: out = cvc5_term_manager.mkBoolean(true); break;
	case hsb::kind::halfspace: {
		const auto& hs = hsb_halfspace_pool::get(t.value.data);
		out = lra_constraint_term({hs.w, hs.b, hs.is_strict()}, vars);
		break;
	}
	case hsb::kind::and_:
		out = cvc5_term_manager.mkTerm(cvc5::Kind::AND,
			{sub(t.first()), sub(t.second())});
		break;
	case hsb::kind::or_:
		out = cvc5_term_manager.mkTerm(cvc5::Kind::OR,
			{sub(t.first()), sub(t.second())});
		break;
	case hsb::kind::not_:
		out = cvc5_term_manager.mkTerm(cvc5::Kind::NOT, {sub(t.first())});
		break;
	}
	memo.emplace(n, out);
	return out;
}

/// Whether the formula @p n has a point in R^@p dim, by one QF_LRA query;
/// nullopt when the solver does not decide.
inline std::optional<bool> lra_formula_feasible(tref n, size_t dim) {
	cvc5_solver solver;
	solver.setLogic("QF_LRA");
	auto vars = lra_vars(dim);
	std::unordered_map<tref, cvc5::Term> memo;
	solver.assertFormula(lra_formula_term(n, vars, memo));
	check_limits();
	const auto r = solver.checkSat();
	if (r.isUnknown()) { ++lra_contract_breaks; return std::nullopt; }
	return r.isSat();
}

/// One QF_LRA solver over R^@p dim for a run of related feasibility checks:
/// constraints stack with push and pop, so a check shares the solver of the
/// one before it and only the constraints that differ are asserted again.
class lra_session {
public:
	explicit lra_session(size_t dim) {
		solver.setLogic("QF_LRA");
		vars = lra_vars(dim);
	}
	/// Open a level holding @p c.
	void push(const linear_constraint& c) {
		solver.push();
		solver.assertFormula(lra_constraint_term(c, vars));
	}
	/// Open a level holding the DNF clause @p conj.
	void push(const std::vector<tref>& conj) {
		solver.push();
		std::vector<linear_constraint> cs;
		for (tref nd : conj) if (!collect_conjunction(nd, cs)) {
			solver.assertFormula(cvc5_term_manager.mkBoolean(false));
			return;
		}
		for (const auto& c : cs)
			solver.assertFormula(lra_constraint_term(c, vars));
	}
	/// Close the last level.
	void pop() { solver.pop(); }
	/// Whether the open levels may have a point: only a proof of
	/// infeasibility answers false, so a caller drops nothing on an
	/// undecided question.
	bool feasible() {
		check_limits();
		const auto r = solver.checkSat();
		if (r.isUnknown()) ++lra_contract_breaks;
		return !r.isUnsat();
	}
private:
	cvc5_solver solver;
	std::vector<cvc5::Term> vars;
};

/// Find a feasible point for @p cs via cvc5 model extraction; the origin for
/// an empty @p cs, `std::nullopt` when @p cs is infeasible. The point is the
/// exact rational model.
inline std::optional<std::vector<hsb_rational>>
find_feasible_point(const std::vector<linear_constraint>& cs, size_t dim) {
	if (cs.empty())
		return std::vector<hsb_rational>(dim);

	// A point chooses the split. Earlier queries and memo hits can change
	// the term IDs cvc5 uses to break ties even with a fresh solver.
	// Build this search from scratch and return only exact rationals.
	cvc5::TermManager tm;
	cvc5_solver solver(tm);
	auto vars = setup_lra_solver(solver, cs, dim, tm);

	check_limits();
	const auto r = solver.checkSat();
	// an unknown answer is no proof of infeasibility (lra_contract_breaks)
	if (r.isUnknown()) ++lra_contract_breaks;
	if (!r.isSat())
		return std::nullopt;

	std::vector<hsb_rational> pt(dim);
	for (size_t i = 0; i < dim; ++i) {
		auto v = hsb_rational::parse(
			solver.getValue(vars[i]).getRealValue());
		// cvc5 prints a real model value as `[-]p/q` or `[-]p`: one that
		// does not parse is no proof of infeasibility either
		DBG(assert(v.has_value()));
		if (!v) { ++lra_contract_breaks; return std::nullopt; }
		pt[i] = std::move(*v);
	}
	return pt;
}

/// Find a feasible point of @p cs additionally satisfying `x[axis] > val`
/// (@p greater_than) or `x[axis] < val`; `std::nullopt` when there is none.
/// @pre `axis < dim`.
inline std::optional<std::vector<hsb_rational>>
find_second_feasible_point(const std::vector<linear_constraint>& cs,
                           size_t dim, size_t axis, const hsb_rational& val,
                           bool greater_than) {
	auto ext = cs;
	linear_constraint extra;
	extra.w.assign(dim, hsb_rational{});
	if (greater_than) { extra.w[axis] = -1; extra.b =  val; extra.strict = true; }
	else              { extra.w[axis] =  1; extra.b = -val; extra.strict = true; }
	ext.push_back(extra);
	return find_feasible_point(ext, dim);
}

/// The normalized half-space node of the complement of @p hs.
inline tref complement_literal(tref hs) {
	const auto& h = hsb_halfspace_pool::get(hsb_tree::get(hs).value.data);
	hsb_halfspace neg = h;
	for (auto& c : neg.w) c = -c;
	neg.b = -neg.b;
	return hsb::mk_hs(neg.normalize());
}

// Forward declarations needed by to_dnf.
inline tref push_neg(tref n);
inline size_t infer_dim(tref n);

/// Append the DNF of @p n to @p dnf (each clause a conjunction of halfspace
/// nodes; an empty clause is true, no clause is false). A not_ node is
/// expanded through @ref push_neg; a null @p n is bottom and adds nothing.
/// The clause count can grow exponentially; the walk polls the limits of the
/// command, which are the only bound on it.
inline void to_dnf(tref n, std::vector<std::vector<tref>>& dnf) {
	poll_limits();
	if (!n) return;
	auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
	switch (k) {
	case hsb::kind::bot:
		break; // contributes nothing
	case hsb::kind::top:
		dnf.push_back({}); // empty conjunction = tautology
		break;
	case hsb::kind::halfspace:
		dnf.push_back({n});
		break;
	case hsb::kind::and_: {
		std::vector<std::vector<tref>> left, right;
		to_dnf(hsb_tree::get(n).first(), left);
		to_dnf(hsb_tree::get(n).second(), right);
		// The negation of a normalized element is a product of its cells,
		// disjoint, so nearly all of a large product is empty.
		const bool prune = left.size() * right.size() > 64;
		std::unordered_map<tref, tref> complements;
		auto complement = [&](tref hs) {
			auto [it, added] = complements.try_emplace(hs, nullptr);
			if (added) it->second = complement_literal(hs);
			return it->second;
		};
		std::optional<lra_session> lra;
		if (prune) lra.emplace(infer_dim(n));
		for (auto& l : left) {
			poll_limits();
			if (prune) {
				lra->push(l);
				if (!lra->feasible()) { lra->pop(); continue; }
			}
			for (auto& r : right) {
				poll_limits();
				if (prune && std::any_of(r.begin(), r.end(), [&](tref hs) {
					return std::find(l.begin(), l.end(), complement(hs))
						!= l.end(); })) continue;
				auto conj = l;
				std::vector<tref> added;
				for (tref hs : r)
					if (std::find(l.begin(), l.end(), hs) == l.end())
						added.push_back(hs);
				conj.insert(conj.end(), added.begin(), added.end());
				if (prune) {
					lra->push(added);
					const bool feasible = lra->feasible();
					lra->pop();
					if (!feasible) continue;
				}
				dnf.push_back(std::move(conj));
			}
			if (prune) lra->pop();
		}
		break;
	}
	case hsb::kind::or_:
		to_dnf(hsb_tree::get(n).first(), dnf);
		to_dnf(hsb_tree::get(n).second(), dnf);
		break;
	case hsb::kind::not_:
		to_dnf(push_neg(hsb_tree::get(n).first()), dnf);
		break;
	}
}

/// Returns `¬n` with the negation pushed down to the halfspace leaves, each
/// replaced by its complement halfspace (`¬¬A` gives `A` as is); a null @p n
/// gives bottom. @p memo holds the result of every node done, so a node
/// shared by many parents (a chain of `^` nodes reuses one child twice per
/// level) is walked once, not once per path to it.
inline tref push_neg(tref n, std::unordered_map<tref, tref>& memo) {
	if (!n) return hsb::mk_bot();
	if (auto it = memo.find(n); it != memo.end()) return it->second;
	auto sub = [&](tref c) { return push_neg(c, memo); };
	auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
	tref out = nullptr;
	switch (k) {
	case hsb::kind::bot:       out = hsb::mk_top(); break;
	case hsb::kind::top:       out = hsb::mk_bot(); break;
	case hsb::kind::halfspace: {
		size_t idx = hsb_tree::get(n).value.data;
		out = hsb::mk_hs_by_index(hsb_halfspace_pool::complement_index(idx));
		break;
	}
	case hsb::kind::not_:      out = hsb_tree::get(n).first(); break; // ~~A = A
	case hsb::kind::and_:
		out = hsb::mk_or(sub(hsb_tree::get(n).first()),
		                 sub(hsb_tree::get(n).second()));
		break;
	case hsb::kind::or_:
		out = hsb::mk_and(sub(hsb_tree::get(n).first()),
		                  sub(hsb_tree::get(n).second()));
		break;
	}
	if (!out) out = hsb::mk_bot();
	memo.emplace(n, out);
	return out;
}

/// @copydoc push_neg(tref, std::unordered_map<tref, tref>&)
inline tref push_neg(tref n) {
	std::unordered_map<tref, tref> memo;
	return push_neg(n, memo);
}

/// Convert to NNF using post_order — each not_ node has its child push_neg'd.
inline tref to_nnf(tref root) {
	// one memo for the whole walk: the children of different not_ nodes
	// share their subtrees
	std::unordered_map<tref, tref> memo;
	auto f = [&memo](tref n) -> tref {
		auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
		if (k != hsb::kind::not_) return n;
		return push_neg(hsb_tree::get(n).first(), memo);
	};
	return post_order<hsb_node>(root).apply_unique(f);
}

/// The largest halfspace dimension below @p n; each node is read once, so a
/// formula that shares subtrees (a DAG) costs its node count, not its number
/// of paths. @p seen holds the nodes already read: the maximum does not
/// depend on the order or the number of times a node is visited.
inline size_t infer_dim_seen(tref n, std::unordered_set<tref>& seen) {
	if (!n || !seen.insert(n).second) return 0;
	auto k = static_cast<hsb::kind>(hsb_tree::get(n).value.nt);
	switch (k) {
	case hsb::kind::halfspace:
		return hsb_halfspace_pool::get(hsb_tree::get(n).value.data).dimension();
	case hsb::kind::and_:
	case hsb::kind::or_: {
		const size_t l = infer_dim_seen(hsb_tree::get(n).first(), seen);
		return std::max(l, infer_dim_seen(hsb_tree::get(n).second(), seen));
	}
	case hsb::kind::not_:
		return infer_dim_seen(hsb_tree::get(n).first(), seen);
	default: return 0;
	}
}

/// Infer ambient dimension from the formula tree: the largest dimension of a
/// halfspace in it, 0 when it has none.
inline size_t infer_dim(tref n) {
	std::unordered_set<tref> seen;
	return infer_dim_seen(n, seen);
}

/// Calls @p found on each product of half-spaces of @p n that has a point,
/// with its constraints and a point of it in R^@p dim, until it answers
/// false. The products come one at a time in the order written, and no list
/// of them is made (product_walk.h). Once a product had no point, each
/// half-space that joins the next ones is asked about, so a product that is
/// empty already is read no further.
/// @return false when @p found ended the walk
template <typename F>
bool for_each_product_with_point(tref n, size_t dim, F&& found) {
	struct half_spaces {
		size_t dim;
		F& found;
		/// The half-spaces held, each with the number of choices that
		/// brought it, and their constraints.
		std::vector<std::pair<tref, size_t>> held = {};
		std::vector<linear_constraint> constraints = {};
		bool refuted = false;
		/// One level for each half-space held, from the first product
		/// without a point on.
		std::optional<lra_session> lra = {};

		product_step read(tref at, size_t& by, tref& first, tref& second) {
			const auto& t = hsb_tree::get(at);
			const auto k = static_cast<hsb::kind>(t.value.nt);
			if (k == hsb::kind::and_ || k == hsb::kind::or_) {
				first = t.first(), second = t.second();
				return k == hsb::kind::and_ ? product_step::both
					: product_step::either;
			}
			// to_nnf leaves no not_ node
			if (k != hsb::kind::halfspace) return k == hsb::kind::top
				? product_step::taken : product_step::refused;
			const auto& h = hsb_halfspace_pool::get(t.value.data);
			const hsb_halfspace complement = h.negate();
			for (const auto& [other, brought] : held) {
				if (other == at) return product_step::taken;
				if (hsb_halfspace_pool::get(
					hsb_tree::get(other).value.data) != complement)
						continue;
				by = std::max(by, brought);
				return product_step::refused;
			}
			if (refuted && !lra) {
				lra.emplace(dim);
				for (const auto& c : constraints) lra->push(c);
			}
			held.emplace_back(at, by);
			constraints.push_back({ h.w, h.b, h.is_strict() });
			if (!lra) return product_step::taken;
			lra->push(constraints.back());
			if (lra->feasible()) return product_step::taken;
			by = SIZE_MAX;
			return product_step::refused;
		}
		size_t size() const { return held.size(); }
		void keep(size_t n) {
			for (; held.size() > n; held.pop_back()) {
				constraints.pop_back();
				if (lra) lra->pop();
			}
		}
		bool whole() {
			if (const auto point = find_feasible_point(constraints, dim))
				return found(constraints, *point);
			refuted = true;
			return true;
		}
	};
	half_spaces product{ dim, found };
	return for_each_product(to_nnf(n), product);
}

} // namespace detail

// =============================================================================
// Free function implementations
// =============================================================================

/**
 * @brief Whether @p x is empty; nullopt when the LRA solver does not decide.
 *
 * Asks cvc5 once, with the Boolean structure of @p x as it stands: a DNF of
 * the negation of a normalized element grows exponentially.
 */
inline std::optional<bool> try_is_hsb_zero(const hsb& x) {
	auto k = x.root_kind();
	if (k == hsb::kind::bot) return true;
	if (k == hsb::kind::top) return false;
#ifdef TAU_CACHE
	// a run asks this of few elements, of each many times
	using cache_t = std::unordered_map<tref, bool>;
	static cache_t& cache = hsb_tree::create_cache<cache_t>();
	if (auto it = cache.find(x.root_ref()); it != cache.end())
		return it->second;
#endif // TAU_CACHE
	auto feasible = detail::lra_formula_feasible(x.root_ref(),
		detail::infer_dim(x.root_ref()));
	if (!feasible) return std::nullopt;
#ifdef TAU_CACHE
	cache.emplace(x.root_ref(), !*feasible);
#endif // TAU_CACHE
	return !*feasible;
}

/**
 * @brief Returns true iff @p x is known to be empty: an undecided question
 * answers false, and is counted in detail::lra_contract_breaks, which the
 * hsb descriptor reports as an internal error.
 */
inline bool is_hsb_zero(const hsb& x) {
	return try_is_hsb_zero(x).value_or(false);
}

/**
 * @brief Returns true iff @p x is known to be the whole space R^d: an
 * undecided question answers false.
 */
inline bool is_hsb_one(const hsb& x) {
	return is_hsb_zero(~x);
}

/**
 * @brief Returns a sub-element y with `bot < y < x` when one is found.
 *
 * Contract note: @p st is ignored. Bottom splits to bottom, top to
 * `{x[0] < 0}`; otherwise the split cuts the first feasible DNF clause in
 * half along an axis between two of its points. Such a clause always has
 * two: strictness follows the sign of the leading coefficient, so no
 * combination of a clause's half-spaces forces an equality, and a
 * nonempty clause has interior points. Only when no clause has a point,
 * which is an empty @p x (or a solver that answered nothing), is the input
 * @p x returned UNCHANGED.
 * @param x Element to split.
 * @return The sub-element, or @p x itself when @p x has no feasible clause.
 */
inline hsb hsb_splitter(const hsb& x, splitter_type /*st*/) {
	auto k = x.root_kind();
	if (k == hsb::kind::bot) return hsb::bottom();
	if (k == hsb::kind::top) {
		hsb_halfspace h; h.w = {1};
		return hsb::from_halfspace(h);
	}

	// one question instead of a walk over all products of an empty x
	if (is_hsb_zero(x)) return x;

	size_t dim = detail::infer_dim(x.root_ref());
	if (dim == 0) dim = 1;

	hsb half = x;
	auto split = [&](const std::vector<detail::linear_constraint>& cs,
		const std::vector<hsb_rational>& pt_a)
	{
		for (size_t axis = dim; axis-- > 0; ) {
			auto pt_b = detail::find_second_feasible_point(
				cs, dim, axis, pt_a[axis], true);
			if (!pt_b)
				pt_b = detail::find_second_feasible_point(
					cs, dim, axis, pt_a[axis], false);
			if (!pt_b) continue;

			hsb_rational c = (pt_a[axis] + (*pt_b)[axis]) / 2;
			hsb_halfspace h;
			h.w.assign(dim, hsb_rational{}); h.w[axis] = 1; h.b = -c;
			hsb hs   = hsb::from_halfspace(h);
			hsb lower = x & hs;
			hsb upper = x & ~hs;
			if (is_hsb_zero(lower) || is_hsb_zero(upper)) continue;
			half = lower;
			return false;
		}
		return true;
	};
	detail::for_each_product_with_point(x.root_ref(), dim, split);
	return half;
}

/**
 * @brief Returns a fixed non-trivial seed element `{x[0] < 0}`.
 */
inline hsb hsb_splitter_one() {
	hsb_halfspace h; h.w = {1};
	return hsb::from_halfspace(h);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_SPLITTER_TMPL_H__
