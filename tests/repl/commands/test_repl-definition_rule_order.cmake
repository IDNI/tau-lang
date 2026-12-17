#
# Of two definitions whose heads match a call, the more specific one applies,
# whatever the order in which they were defined (README, "Functions and
# predicates").
#

include(add_repl_test)

# A constant head defined after a catch-all: devel gave the catch-all's T.
add_repl_test(def_rule_order-constant_head_after_catch_all
	"p(x) := T. p(0) := F. n p(0)" "%1: F[\r\n]")
# Control (passes on devel too): the constant head defined first.
add_repl_test(def_rule_order-control_constant_head_first
	"p(0) := F. p(x) := T. n p(0)" "%1: F[\r\n]")
# Control: the catch-all still takes the calls the constant head does not.
add_repl_test(def_rule_order-control_catch_all_takes_the_rest
	"p(x) := T. p(0) := F. n p(1)" "%1: T[\r\n]")

# An initial condition defined after its recurrence: devel rewrote f[1] by the
# recurrence, f[1] = !f[0] = F, against the initial condition f[1] = T.
add_repl_test(def_rule_order-initial_condition_after_recurrence
	"f[n](x) := !f[n-1](x). f[0](x) := T. f[1](x) := T. n f[1](x)"
	"%1: T[\r\n]")

# A call that a rule brings in during a round belongs to the most specific
# head: f[n](0) brings in f[8](0), which devel's f[n](x) took in the same
# round (1) instead of f[n](0) down to f[0](0) = 0.
add_repl_test(def_rule_order-call_brought_in_goes_to_its_own_head
	"f[0](0) := 0. f[n](0) := f[n-1](0). f[n](x) := 1. n f[9](0)"
	"%1: 0[\r\n]")

# A call whose argument a rule rewrites in the same pass: f(1) = 0 by the
# catch-all, and then f(0) = 1 by the constant head, not 0 by the catch-all.
add_repl_test(def_rule_order-rewritten_argument_goes_to_its_own_head
	"f(0) := 1. f(x) := 0. n f(f(1))" "%1: 1[\r\n]")

# A chain of constant heads before a catch-all: p(1,0) = p(0,1) = p(0,0) = T;
# devel's catch-all took p(0,1) in the round that brought it in (F).
add_repl_test(def_rule_order-chain_of_constant_heads
	"p(0,0) := T. p(0,1) := p(0,0). p(1,0) := p(0,1). p(x,y) := F. n p(1,0)"
	"%1: T[\r\n]")

# A repeated parameter is more specific than two distinct ones.
add_repl_test(def_rule_order-repeated_parameter_after_distinct
	"h(x, y) := F. h(x, x) := T. n h(0, 0)" "%1: T[\r\n]")
# Control: the distinct parameters still take the other calls.
add_repl_test(def_rule_order-control_distinct_parameters_take_the_rest
	"h(x, y) := F. h(x, x) := T. n h(0, 1)" "%1: F[\r\n]")

# A variable under a compound argument of a head is a pattern hole, bound in
# the body: f(x') matches { c }' with x the constant.
add_repl_test(def_rule_order-compound_head_binds_its_variable
	"f(x') := x. f(x) := 0. n f({ always o2[t] = 0 }')"
	"%1: \\{ always o2\\[t\\]:tau = 0 \\}:tau")
add_repl_test(def_rule_order-compound_head_of_a_predicate_binds_its_variable
	"p(y') := y = 1. p(y) := T. n p({ always o3[t] = 0 }')" "%1: F")

# A self-call is still a match. The less specific rule cannot supply
# a truth value for a call whose selected definition never resolves.
add_repl_test(def_rule_order-self_call_before_catch_all
	"sat p(0) := p(0). p(x) := T. p(0)."
	"unresolved function or predicate symbol|oscillates without reaching"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|[Aa]ssertion|terminate called")
add_repl_test(def_rule_order-self_call_at_fixed_index
	"valid p[n]() := F. p[0]() := p[0](). p[0]()."
	"unresolved function or predicate symbol|oscillates without reaching"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|[Aa]ssertion|terminate called")

# The rewrite of a call that has an earlier rule of its head is memoized on
# the rule, the earlier rules and the formula. A deep nest meets the same
# rule list on many intermediate formulas, and a memo that ignored the
# earlier rules or the formula would give 0 or 1 for the wrong parity. The
# generous TIMEOUT only bounds a blow-up; the answers are what is checked.
# f(f(f(f(f(f(1)))))) = 1 and f(f(f(f(f(f(0)))))) = 0 by f(0) = 1, f(1) = 0.
add_repl_test(def_rule_order-deep_nest_of_calls_with_an_earlier_rule
	"f(0) := 1. f(x) := 0. n f(f(f(f(f(f(1))))))" "%1: 1[\r\n]"
	FAIL_REGEX "%1: 0")
# Control: the same rules on the other parity keep their answer.
add_repl_test(def_rule_order-control_deep_nest_of_calls_other_parity
	"f(0) := 1. f(x) := 0. n f(f(f(f(f(f(0))))))" "%1: 0[\r\n]"
	FAIL_REGEX "%1: 1")
foreach(_case deep_nest_of_calls_with_an_earlier_rule
		control_deep_nest_of_calls_other_parity)
	if(TEST "test_repl-def_rule_order-${_case}")
		set_tests_properties("test_repl-def_rule_order-${_case}"
			PROPERTIES TIMEOUT 120)
	endif()
endforeach()
