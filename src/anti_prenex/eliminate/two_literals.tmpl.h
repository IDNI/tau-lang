// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/** @file two_literals.tmpl.h
 *  @brief Template implementation for two_literals.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_TMPL_H__
#include "two_literals.h"

namespace idni::tau_lang::anti_prenexing {

namespace element_detail {

/// Explicit literals, 2i for xᵢ and 2i+1 for its complement. Only
/// coefficients and Boolean operations here, no tree or variable names.
template <typename B>
struct implications {
	using ref = typename B::ref;
	std::vector<typename B::refs> R;

	explicit implications(size_t n) : R(2 * n, typename B::refs(2 * n, B::F)) {}

	/// c·u·v = 0 supplies both directions, including the unit u = v.
	void forbid(size_t u, size_t v, ref c) {
		if (c == B::F) return;
		R[u][v ^ 1] = R[v][u ^ 1] = B::bdd_or(R[u][v ^ 1], c);
	}

	model<B> close(ref bad) {
		const size_t m = R.size();
		for (size_t k = 0; k < m; ++k)
			for (size_t i = 0; i < m; ++i) {
				if (i == k || R[i][k] == B::F) continue;
				for (size_t j = 0; j < m; ++j) {
					if (j == k || R[k][j] == B::F || R[i][j] == B::T
						|| R[i][j] == R[i][k] || R[i][j] == R[k][j]) continue;
					R[i][j] = B::bdd_or(R[i][j], B::bdd_and(R[i][k], R[k][j]));
				}
			}
		model<B> s{ bad, {} };
		for (size_t i = 0; i < m; i += 2) {
			ref x = R[i + 1][i];
			s.bad = B::bdd_or(s.bad, B::bdd_and(x, R[i][i + 1]));
			// Earlier choices can force x on different regions.
			for (size_t j = 0; j < i; j += 2) {
				const ref y = s.values[j / 2];
				x = B::bdd_or(x, B::bdd_ite(y, R[j][i], R[j + 1][i]));
			}
			s.values.push_back(x);
		}
		return s;
	}
};

} // namespace element_detail

template <NodeType node>
std::optional<element_solution> solve_two_literals(const trefs& clause, const block& X) {
	using B = tau_term_bdd<node>;
	using ref = typename B::ref;
	auto pairs = [](const element_detail::unknowns<node>& u,
		const typename B::refs& fs) -> std::optional<element_detail::model<B>>
	{
		struct projection { tref x, y; ref p; };
		std::vector<projection> parts;
		ref bad = B::F;
		for (ref f : fs) {
			const block vars = u.support(f);
			if (vars.empty()) { bad = B::bdd_or(bad, f); continue; }
			if (vars.size() <= 2) {
				parts.push_back({ vars.front(), vars.back(), f });
				continue;
			}
			ref rest = f;
			for (size_t i = 1; i < vars.size() && rest != B::F; ++i)
			for (size_t j = 0; j < i && rest != B::F; ++j) {
				const tref x = vars[i], y = vars[j];
				// Greatest part of f on this pair. Take it from f,
				// since parts can overlap.
				const ref p = B::bdd_all(f, without<node>(vars, { x, y }));
				if (p == B::F) continue;
				parts.push_back({ x, y, p });
				rest = B::bdd_and(rest, B::bdd_not(p));
			}
			if (!u.covered(rest)) return {};
		}
		// Allocate the matrix only once the cover is certified.
		element_detail::implications<B> graph(u.X.size());
		for (const auto& [x, y, p] : parts) {
			const size_t i = 2 * u.index.at(x), j = 2 * u.index.at(y);
			for (bool a : { false, true }) {
				const ref q = B::bdd_cofactor(p, x, a);
				if (q == B::F) continue;
				if (i == j) graph.forbid(i + !a, i + !a, q);
				else for (bool b : { false, true })
					graph.forbid(i + !a, j + !b, B::bdd_cofactor(q, y, b));
			}
		}
		return graph.close(bad);
	};
	return element_detail::solve<node>(clause, X, pairs);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_TMPL_H__
