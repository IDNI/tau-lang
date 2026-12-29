// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file any_assignment.h
 * @brief The walk over the values of the free variables of a formula that the
 * second-order and operator tests share. It needs nothing but the oracle it
 * is given, so these suites still build from src/second_order alone.
 */

#ifndef __IDNI__TAU__TESTS__ANY_ASSIGNMENT_H__
#define __IDNI__TAU__TESTS__ANY_ASSIGNMENT_H__

#include <iterator>

namespace idni::tau_lang::second_order::test {

// The oracle supplies the values of one variable and restores its binding.
// Visit assignments in free-variable order until one satisfies the predicate.
template <typename Oracle, typename Formula, typename Predicate>
bool any_assignment(Oracle& judge, Formula phi, Predicate matches) {
	judge.env.resize(judge.g.vars.size());
	const auto& free = judge.g.fv(phi);
	auto walk = [&](auto& self, auto i) -> bool {
		if (i == free.end()) return matches();
		return judge.any_value(*i, [&] { return self(self, std::next(i)); });
	};
	return walk(walk, free.begin());
}

} // namespace idni::tau_lang::second_order::test

#endif // __IDNI__TAU__TESTS__ANY_ASSIGNMENT_H__
