// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Questions to Tau with their right answers. Each formula is normalized as the
// command `n` of the prompt does it, and has to become the answer beside it, T
// or F. A formula with free variables is asked closed, `all y ((ex x ...) <->
// ...)`, so that the answer does not depend on how the result is written.

#ifndef __IDNI__TAU__TESTS__TEST_ANSWERS_H__
#define __IDNI__TAU__TESTS__TEST_ANSWERS_H__

#include <string>
#include <vector>

#include "test_init.h"
#include "test_tau_helpers.h"

namespace idni::tau_lang {

struct question {
	std::string right;
	std::string formula;
};

inline void check_answers(const std::vector<question>& questions) {
	for (const question& q : questions) {
		INFO(q.formula);
		auto normal = api<node_t>::normalize_formula(q.formula);
		CHECK( normal.has_value() );
		if (normal.has_value()) CHECK( normal.value() == q.right );
	}
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TESTS__TEST_ANSWERS_H__
