#
# A definition head holds parameters, but it may also hold a constant
# (`p(0) := F`), a stream read at a fixed step (`p(o1[0]) := T`), a
# compound term (`p(x') := T`) or a repeated parameter (`h(x, x) := T`). Such a head is matched by the text of the call's
# arguments: `p(z)` matched only the catch-all `p(k)`, so `valid p(z)`
# answered T although `p(0)` is F. A call whose arguments at such a position
# are not constants (a variable, bound or free, or a stream read) is now
# refused, whatever the order of the rules, and so is a call of another
# definition that passes such an argument on. Calls with constant arguments
# are matched as before.
#

include(add_repl_test)

set(_pattern_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted")
set(_refused "depends on the[\r\n ]+values of its arguments")

# symbolic_call_test(<name> <session> <verdict>): the verdict of the last
# command of the session.
function(symbolic_call_test name session verdict)
	add_repl_test(definition_symbolic_call-${name} "${session}"
		"%1: ${verdict}[\r\n]" NO_TRACE FLAGS -c false -B false
		FAIL_REGEX "${_pattern_fail}")
endfunction()

# symbolic_call_refused(<name> <session>): the last command is refused.
function(symbolic_call_refused name session)
	add_repl_test(definition_symbolic_call-${name} "${session}"
		"${_refused}" NO_FAIL_REGEX NO_TRACE FLAGS -c false -B false)
endfunction()

set(_zero_first "p(0:sbf) := F. p(k:sbf) := T.")
set(_zero_last "p(k:sbf) := T. p(0:sbf) := F.")

# Answered T before, for a free, a bound and a stream argument.
symbolic_call_refused(constant_first_valid "${_zero_first} valid p(z:sbf)")
symbolic_call_refused(constant_last_valid "${_zero_last} valid p(z:sbf)")
symbolic_call_refused(constant_first_sat_negation "${_zero_first} sat !p(z:sbf)")
symbolic_call_refused(constant_first_normalize "${_zero_first} n p(z:sbf)")
symbolic_call_refused(bound_all_valid "${_zero_first} valid all z:sbf p(z:sbf)")
symbolic_call_refused(bound_ex_sat "${_zero_first} sat ex z:sbf !p(z:sbf)")
symbolic_call_refused(bound_all_normalize "${_zero_first} n all z:sbf p(z:sbf)")
symbolic_call_refused(stream_argument "${_zero_first} valid G p(i1[t]:sbf)")
symbolic_call_refused(repeated_parameter
	"h(x:sbf, x:sbf) := T. h(x:sbf, y:sbf) := F. valid h(a:sbf, b:sbf)")
symbolic_call_refused(through_definition
	"${_zero_first} q(x:sbf) := p(x). valid q(z:sbf)")
symbolic_call_refused(through_definition_bound
	"${_zero_first} q(x:sbf) := p(x). valid all z:sbf q(z:sbf)")
symbolic_call_refused(function_call
	"f(0:sbf):sbf := 1. f(k:sbf):sbf := k. n f(z:sbf) = 0")
symbolic_call_refused(mutual_recursion
	"p(0:sbf) := T. p(x:sbf) := q(x). q(x:sbf) := p(x'). n p(z:sbf)")
symbolic_call_refused(compound_head "p(x') := T. p(y) := F. valid p(z')")
# The refusal prints once: the folded reading, which decides when the
# reading as written fails, refuses the call too.
add_raw_repl_test(definition_symbolic_call-refusal_printed_once
	"${TAU_RUN} -c false -B false -e 'p(x) := T. p(0) := F. valid p(z)' 2>&1 | grep -c 'which definition rule applies'; echo end"
	"^1\nend" NO_FAIL_REGEX)
symbolic_call_refused(tau_constant_head
	"p({F}:tau) := F. p(k:tau) := T. valid p(z:tau)")
symbolic_call_refused(uninterpreted_constant_head
	"p(<:c>') := T. p(x) := F. valid !p(z)")
# A stream read at a fixed step in a head matches only itself, not every
# argument: `p(o1[1])` answered T under `p(o1[0]) := T`.
symbolic_call_refused(stream_read_head
	"p(o1[0]:sbf) := T. p(x:sbf) := F. sat p(o1[1]:sbf)")

# A fixpoint call of a recurrence that passes its argument to such a head,
# and a recurrence whose own head holds a constant.
symbolic_call_refused(fixpoint_call_through_definition
	"${_zero_first} h[0](x:sbf) := p(x). h[n](x:sbf) := h[n-1](x). valid h(z:sbf)")
symbolic_call_refused(fixpoint_call_normalize
	"${_zero_first} h[0](x:sbf) := p(x). h[n](x:sbf) := h[n-1](x). n h(z:sbf)")
symbolic_call_refused(fixpoint_call_constant_head
	"h[0](0:sbf) := F. h[0](k:sbf) := T. h[n](x:sbf) := h[n-1](x). valid h(z:sbf)")
# Controls: constant arguments choose as before, and so does an argument
# that reaches only parameter positions.
symbolic_call_test(constant_first_at_zero "${_zero_first} valid p(0:sbf)" F)
symbolic_call_test(constant_first_at_one "${_zero_first} valid p(1:sbf)" T)
symbolic_call_test(constant_last_at_one "${_zero_last} valid p(1:sbf)" T)
symbolic_call_test(through_definition_constant
	"${_zero_first} q(x:sbf) := p(x). valid !q(0:sbf)" T)
symbolic_call_test(through_definition_constant_position
	"${_zero_first} q(x:sbf) := p(0:sbf) || x = 0. valid q(z:sbf) <-> z:sbf = 0" T)
symbolic_call_test(repeated_parameter_same_argument
	"h(x:sbf, x:sbf) := T. h(x:sbf, y:sbf) := F. valid h(a:sbf, a:sbf)" T)
symbolic_call_test(stream_read_head_constant_argument
	"p(o1[0]:sbf) := T. p(x:sbf) := F. sat p(0:sbf)" F)
# An argument that is closed but holds a term binder may have the value of a
# head's constant under another text: refused, as are variables of the
# argument, by scope, beside such a binder. Other closed arguments (literals,
# function calls, constants) are matched by their text as on the base.
symbolic_call_refused(argument_closed_with_binder
	"${_zero_first} valid p(fex x:sbf x:sbf)")
symbolic_call_refused(argument_closed_with_binder_equal_to_head
	"${_zero_first} valid p(fall x:sbf x:sbf)")
symbolic_call_refused(argument_shadowed_binder
	"${_zero_first} valid p(fex z:sbf (z:sbf & (fall z:sbf z:sbf)))")
symbolic_call_refused(argument_free_beside_inner_fex
	"${_zero_first} valid p(z:sbf & (fex z:sbf z:sbf))")
symbolic_call_refused(argument_free_beside_inner_fall
	"${_zero_first} valid p(z:sbf | (fall z:sbf z:sbf))")
symbolic_call_test(bitvector_literal_other_than_head
	"p({0}:bv[8]) := F. p(k:bv[8]) := T. valid p({5}:bv[8])" T)
# A definition whose body calls such a head with a variable of the body is
# refused whatever its arguments: one round of the rewriting, or a fixpoint,
# reaches the inner call without a check between. In both orders.
symbolic_call_refused(body_binder_definition_first
	"q(x:sbf) := all y:sbf p(y). ${_zero_first} valid q(0:sbf)")
symbolic_call_refused(body_binder_definition_last
	"${_zero_first} q(x:sbf) := all y:sbf p(y). valid q(0:sbf)")
symbolic_call_refused(body_binder_through_another_definition
	"q(x:sbf) := all y:sbf r(y). r(x:sbf) := p(x). ${_zero_first} valid q(0:sbf)")
symbolic_call_refused(body_binder_in_recurrence
	"${_zero_first} h[0](x:sbf) := all y:sbf p(y). h[n](x:sbf) := h[n-1](x). valid h(0:sbf)")
symbolic_call_test(catch_all_only "q(k:sbf) := k = 0. valid q(z:sbf) <-> z:sbf = 0" T)
symbolic_call_test(constant_head_same_constant
	"p(<:c>') := T. p(x) := F. valid p(<:c>')" T)
