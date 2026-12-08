// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

// The `variable` nodes whose child is an io_var, exactly as every helper in
// satisfiability.tmpl.h collects them.
inline trefs io_vars_of(tref fm) {
	return tau::get(fm).select_top(is_child<node_t, tau::io_var>);
}

// The matrix of `always <wff>.`, spec-parsed so its io_vars carry the in/out
// data bit. Any test that hands a whole formula to a helper which classifies
// io_vars must build it this way, not with wff_of.
inline tref spec_always_body(const char* spec) {
	tref fm = spec_or_fail(spec);
	REQUIRE(fm != nullptr);
	// The wff *wrapping* the wff_always, so trim2 yields the scoped formula.
	tref aw = tau::get(fm).find_top(is_child<node_t, tau::wff_always>);
	REQUIRE(aw != nullptr);
	return tau::trim2(aw);
}
