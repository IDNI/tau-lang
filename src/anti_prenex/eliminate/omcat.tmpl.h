// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file omcat.tmpl.h
 * @brief Template implementations for omcat.h. omcat.h says what the method
 * means; the comments here say how it is built.
 *
 * The theory is reached through `pack_omcat_qe` and `pack_omcat_qe_residual`
 * (ba_pack_traits.h), a variable's conjuncts are found with `free_in`
 * (dag.h), and the result is assembled by the joins (joins.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_TMPL_H__
#include "omcat.h"

#include <optional>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
tref eliminate_omcat_clause(const trefs& conjuncts, const block& X,
	ctx<node>&)
{
	using tau = tree<node>;
	trefs rem = conjuncts;
	block vars = X;
	// The conjuncts of `rem` that mention `x`, and the rest.
	auto split = [&rem](tref x) {
		std::pair<trefs, trefs> r;
		for (tref m : rem)
			(free_in<node>(m, x) ? r.first : r.second).push_back(m);
		return r;
	};
	auto spelled = [](tref phi) {
		return fuse_constants<node>(
			term_handle<node>::convert_to_tau_terms(phi));
	};
	// 1. Every variable the theory decides outright, until none is left:
	// existentials commute, and a variable two-sided between others is
	// one-sided once they are gone.
	for (bool progress = true; progress && !vars.empty();) {
		progress = false;
		for (size_t i = vars.size(); i-- > 0;) {
			auto [mine, rest] = split(vars[i]);
			if (!mine.empty()) {
				const tref joined = simplified_and_join<node>(mine);
				if (tau::get(joined).equals_F()) return _F<node>();
				const ba_type_id type =
					tau::get(vars[i]).get_ba_type();
				const std::optional<bool> sat = pack_omcat_qe<node>(
					type, vars[i], spelled(joined));
				if (!sat) continue;
				if (!*sat) return _F<node>();
				rem = std::move(rest);
			}
			erase_at(vars, i);
			progress = true;
		}
	}
	// 2. The rest, innermost first: decided, eliminated into a residual,
	// or kept around its own conjuncts, which an outer variable then
	// meets as a conjunct the theory does not read.
	while (!vars.empty()) {
		const tref x = vars.back();
		vars.pop_back();
		auto [mine, rest] = split(x);
		if (mine.empty()) continue;
		const tref joined = simplified_and_join<node>(mine);
		if (tau::get(joined).equals_F()) return _F<node>();
		const tref body = spelled(joined);
		const ba_type_id type = tau::get(x).get_ba_type();
		if (const std::optional<bool> sat =
			pack_omcat_qe<node>(type, x, body))
		{
			if (!*sat) return _F<node>();
		} else if (const tref r =
			pack_omcat_qe_residual<node>(type, x, body))
			// The theory spells `≠` and negations as it likes.
			rest.push_back(normalize_operators<node>(
				to_canonically_factored_nnf<node>(r)));
		else rest.push_back(rewrap<node>(joined, block{ x }));
		rem = std::move(rest);
	}
	return simplified_and_join<node>(rem);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_TMPL_H__
