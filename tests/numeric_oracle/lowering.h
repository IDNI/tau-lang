// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TESTS__NUMERIC_ORACLE__LOWERING_H__
#define __IDNI__TAU__TESTS__NUMERIC_ORACLE__LOWERING_H__

#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/bv/bv_ba.h"

namespace {

using terms = bv_lowering_detail::terms<node_t>;

struct operands {
	size_t type;
	tref x = tau::build_bf_variable("x", type);
	tref y = tau::build_bf_variable("y", type);

	tref at(tref t, tref a, tref b) const {
		subtree_map<node_t, tref> values{ { x, a }, { y, b } };
		return tau::reget(rewriter::replace<node_t>(t, values));
	}
};

void check_reading(const char* text, bool accepted) {
	CAPTURE(text);
	auto r = tau::get(std::string(text), parse_wff());
	INFO(r.report());
	const bool read = r.has_value() && r.value() != nullptr;
	CHECK( read == accepted );
}

} // namespace

#endif // __IDNI__TAU__TESTS__NUMERIC_ORACLE__LOWERING_H__
