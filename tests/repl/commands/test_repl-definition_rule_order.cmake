#
# Of two definitions whose heads match a call, the more specific one applies,
# whatever the order in which they were defined (README, "Functions and
# predicates"). A head takes only variables as its arguments, so the cases
# are told apart by an index (`f[0](x)`, `f[n](x)`) or a repeated parameter.
#

include(add_repl_test)

# A head holding a constant is refused where it is defined, whatever the
# order of the rules: it was taken as a case of the predicate, F at 0.
set(_head_refused "only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments")
add_repl_test(def_rule_order-constant_head_after_catch_all_refused
	"p(x) := T. p(0) := F. n p(0)" "${_head_refused}"
	FAIL_REGEX "%[0-9]+: F")
add_repl_test(def_rule_order-constant_head_first_refused
	"p(0) := F. p(x) := T. n p(0)" "${_head_refused}"
	FAIL_REGEX "%[0-9]+: F")
# Control: the case split written in the body as a condition.
add_repl_test(def_rule_order-control_condition_in_the_body_at_zero
	"p(x) := x != 0. n p(0)" "%1: F[\r\n]")
add_repl_test(def_rule_order-control_condition_in_the_body_at_one
	"p(x) := x != 0. n p(1)" "%1: T[\r\n]")

# An initial condition defined after its recurrence: devel rewrote f[1] by the
# recurrence, f[1] = !f[0] = F, against the initial condition f[1] = T.
add_repl_test(def_rule_order-initial_condition_after_recurrence
	"f[n](x) := !f[n-1](x). f[0](x) := T. f[1](x) := T. n f[1](x)"
	"%1: T[\r\n]")

# A repeated parameter is more specific than two distinct ones.
add_repl_test(def_rule_order-repeated_parameter_after_distinct
	"h(x, y) := F. h(x, x) := T. n h(0, 0)" "%1: T[\r\n]")
# Control: the distinct parameters still take the other calls.
add_repl_test(def_rule_order-control_distinct_parameters_take_the_rest
	"h(x, y) := F. h(x, x) := T. n h(0, 1)" "%1: F[\r\n]")

# A compound term in a head is refused as a constant is. The refusal stops
# only its own command: the call after it takes the catch-all, so it is 0
# and not the argument the refused head would give.
add_repl_test(def_rule_order-compound_head_refused
	"f(x') := x. f(x) := 0. n f({ always o2[t] = 0 }')"
	"${_head_refused}.*%1: 0[\r\n]"
	FAIL_REGEX "%1: [^0]|%2: ")

# A self-call is still a match. The less specific rule cannot supply
# a truth value for a call whose selected definition never resolves.
add_repl_test(def_rule_order-self_call_at_fixed_index
	"valid p[n]() := F. p[0]() := p[0](). p[0]()."
	"unresolved function or predicate symbol|comes back to itself with the same arguments"
	NO_TRACE FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|[Aa]ssertion|terminate called")

# Registering a definition looked for its head among all the registered ones,
# untyping each of them again: the cost of n definitions grew with n squared,
# in the registry, in the REPL's own list and in the check of the new
# definition. The heads are found by a hash now. 600 predicates took many
# seconds before; the answers are the ones of a short session.
set(_many_definitions "")
foreach(i RANGE 1 600)
	string(APPEND _many_definitions "d${i}(x) := T. ")
endforeach()
add_repl_test(def_rule_order-many_definitions_register_in_linear_time
	"${_many_definitions}n d1(0) && d600(0)" "%1: T[\r\n]"
	NO_TRACE TIMEOUT 120 FAIL_REGEX "%1: F|UNKNOWN|[Aa]ssertion|terminate called")
# Control: a definition of one of those heads, up to its parameter's name,
# still replaces it in place, and the others keep their rule.
add_repl_test(def_rule_order-control_many_definitions_redefine_one_head
	"${_many_definitions}d300(y) := F. n d300(0) || d299(0)" "%1: T[\r\n]"
	NO_TRACE TIMEOUT 120 FAIL_REGEX "UNKNOWN|[Aa]ssertion|terminate called")
add_repl_test(def_rule_order-control_many_definitions_redefined_head_is_false
	"${_many_definitions}d300(y) := F. n d300(0)" "%1: F[\r\n]"
	NO_TRACE TIMEOUT 120 FAIL_REGEX "%1: T|UNKNOWN|[Aa]ssertion|terminate called")

# A recurrence called on a bound variable: the quantifier of its body never
# takes that variable for its own. The body says that some a is x and is 1, so
# p(x) is x = 1, which holds for one x and not for all; p[1](x) says the same.
set(_is_one "p[0](x:sbf) := x = x. p[n](x:sbf) := p[n-1](x) && ex a:sbf (a = x && a = 1).")
add_repl_test(def_recurrence_bound_argument-not_every_element_is_one
	"${_is_one} valid all x:sbf p(x)" "%1: F[\r\n]")
add_repl_test(def_recurrence_bound_argument-zero_is_not_one
	"${_is_one} sat ex x:sbf (x = 0 && p(x))" "%1: F[\r\n]")
add_repl_test(def_recurrence_bound_argument-one_is_one
	"${_is_one} sat ex x:sbf (x = 1 && p(x))" "%1: T[\r\n]")
add_repl_test(def_recurrence_bound_argument-two_quantifiers
	"p[0](x:sbf) := x = x. p[n](x:sbf) := p[n-1](x) && ex a:sbf ex b:sbf (a = x && (b a) = 1). valid all x:sbf p(x)"
	"%1: F[\r\n]")
# every x has an element other than itself
add_repl_test(def_recurrence_bound_argument-another_element
	"p[0](x:sbf) := x = 0. p[n](x:sbf) := p[n-1](x) || ex a:sbf (a != x). valid all x:sbf p(x)"
	"%1: T[\r\n]")
add_repl_test(def_recurrence_bound_argument-bv
	"p[0](x:bv[2]) := x = x. p[n](x:bv[2]) := p[n-1](x) && ex a:bv[2] (a = x && a = {1}:bv[2]). valid all x:bv[2] p(x)"
	"%1: F[\r\n]")
