// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TESTS__TEST_ANTIPRENEXING_HELPERS_H__
#define __IDNI__TAU__TESTS__TEST_ANTIPRENEXING_HELPERS_H__

// Anti-prenex block helpers shared by the suites on different packs; include
// after the pack helper (test_Bool_helpers.h or test_tau_helpers.h).
#include <utility>

#include "normal_forms.h"
#include "normalizer.h"

namespace idni::tau_lang {

// Helper: peel the leading ex-quantifier prefix into a block,
// outermost variable first
inline std::pair<tref, trefs> peel_block(tref fm) {
	trefs block;
	while (tau::get(fm)[0].is(tau::wff_ex)) {
		block.push_back(tau::get(fm)[0].first());
		fm = tau::get(fm)[0].second();
	}
	return {fm, block};
}

// Helper: run anti_prenex_block on a parsed "ex ... (...)" sample
inline std::pair<tref, size_t> run_apb(const char* sample) {
	tref fm = get_nso_rr(sample).value().main->get();
	auto [body, block] = peel_block(fm);
	subtree_unordered_set<node_t> used_atms;
	subtree_unordered_map<node_t, int_t> quant_pattern;
	for (size_t i = 0; i < block.size(); ++i) {
		REQUIRE(std::in_range<int_t>(i + 1));
		quant_pattern.emplace(block[i], static_cast<int_t>(i + 1));
	}
	tref res = anti_prenex_block<node_t>(body, block,
		used_atms, quant_pattern, eliminability<node_t>::arith_only()).value();
	return {res, used_atms.size()};
}

// Helper: like run_apb, but normalizes the matrix first, so negative
// atoms reach the core as !(f = 0) rather than bf_neq -- the form the
// production pipeline always produces (resolve_ex_block calls
// normalize_atomic_formula_operators before the core).
inline std::pair<tref, size_t> run_apb_norm(const char* sample) {
	tref fm = normalize_atomic_formula_operators<node_t>(
		get_nso_rr(sample).value().main->get());
	auto [body, block] = peel_block(fm);
	subtree_unordered_set<node_t> used_atms;
	subtree_unordered_map<node_t, int_t> quant_pattern;
	for (size_t i = 0; i < block.size(); ++i) {
		REQUIRE(std::in_range<int_t>(i + 1));
		quant_pattern.emplace(block[i], static_cast<int_t>(i + 1));
	}
	tref res = anti_prenex_block<node_t>(body, block,
		used_atms, quant_pattern,
		eliminability<node_t>::arith_only()).value();
	return {res, used_atms.size()};
}

inline block_atom_profile<node_t> profile(const char* sample) {
	tref fm = get_nso_rr(sample).value().main->get();
	// peel any quantifier prefix; we profile the matrix
	while (is_child_quantifier<node_t>(fm))
		fm = tau::get(fm)[0].second();
	fm = normalize_atomic_formula_operators<node_t>(fm);
	return profile_block_atoms<node_t>(fm,
		eliminability<node_t>::arith_only());
}

inline block_atom_profile<node_t> profile_skipping_nothing(const char* sample) {
	tref fm = get_nso_rr(sample).value().main->get();
	while (is_child_quantifier<node_t>(fm))
		fm = tau::get(fm)[0].second();
	fm = normalize_atomic_formula_operators<node_t>(fm);
	return profile_block_atoms<node_t>(fm,
		eliminability<node_t>::none());
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TESTS__TEST_ANTIPRENEXING_HELPERS_H__
