#
# A definition head takes only variables as its arguments (README, "Functions
# and predicates"), but a variable may be repeated (`h(x, x) := T`). Such a
# head takes a call whose arguments there are equal. `h(a, b)` took the
# catch-all `h(x, y)` by its text, so `valid !h(a, b)` answered T although
# `h(a, a)` is T. A call whose arguments there are equal for some values and
# not for others is refused, whatever the order of the rules, and so is a call
# of another definition that hands such arguments on. Arguments that are equal
# for every value, or for none, choose their rule.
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

set(_diagonal "h(x:sbf, x:sbf) := T. h(x:sbf, y:sbf) := F.")

symbolic_call_refused(repeated_parameter "${_diagonal} valid all a, b h(a:sbf, b:sbf)")
symbolic_call_refused(repeated_parameter_bound
	"${_diagonal} valid all a:sbf h(a:sbf, 0:sbf)")
symbolic_call_refused(repeated_parameter_stream_argument
	"${_diagonal} valid G h(i1[t]:sbf, 0:sbf)")
symbolic_call_refused(through_definition
	"${_diagonal} q(x:sbf) := h(x, 0:sbf). valid all z q(z:sbf)")
# The refusal prints once: the folded reading, which decides when the
# reading as written fails, refuses the call too.
add_raw_repl_test(definition_symbolic_call-refusal_printed_once
	"${TAU_RUN} -c false -B false -e 'h(x, x) := T. h(x, y) := F. valid all a, b h(a, b)' 2>&1 | grep -c 'which definition rule applies'; echo end"
	"^1\nend" NO_FAIL_REGEX)
# A definition whose body calls such a head with a variable of the body is
# refused whatever its arguments: one round of the rewriting, or a fixpoint,
# reaches the inner call without a check between. In both orders.
symbolic_call_refused(body_binder_definition_first
	"q(x:sbf) := all y:sbf h(y, x). ${_diagonal} valid q(0:sbf)")
symbolic_call_refused(body_binder_definition_last
	"${_diagonal} q(x:sbf) := all y:sbf h(y, x). valid q(0:sbf)")
# Controls: arguments that are equal for every value or for none choose, and so
# does an argument that reaches only parameter positions.
symbolic_call_test(repeated_parameter_same_argument
	"${_diagonal} valid all a h(a:sbf, a:sbf)" T)
symbolic_call_test(repeated_parameter_constants_equal
	"${_diagonal} valid h(0:sbf, 0:sbf)" T)
symbolic_call_test(repeated_parameter_constants_differ
	"${_diagonal} valid h(0:sbf, 1:sbf)" F)
symbolic_call_test(repeated_parameter_one_value_in_two_texts
	"${_diagonal} valid all a, b h(a:sbf & b:sbf, b & a)" T)
symbolic_call_test(repeated_parameter_never_equal
	"${_diagonal} valid all a h(a:sbf, a')" F)
symbolic_call_test(repeated_parameter_through_a_definition
	"${_diagonal} q(x:sbf) := h(x, x). valid all z q(z:sbf)" T)
symbolic_call_test(repeated_parameter_through_two_parameters
	"${_diagonal} q(x:sbf, y:sbf) := h(x, y). valid all z q(z:sbf, z)" T)
symbolic_call_test(catch_all_only "q(k:sbf) := k = 0. valid all z (q(z:sbf) <-> z:sbf = 0)" T)

# A head holding a constant is refused where it is defined, with the
# condition form to write instead: such a head would define the predicate
# case by case, and the cases can conflict when they are used. The refusal
# stops only its own command: p(0) := F is not stored, so the catch-all
# alone answers the call after it, which is valid.
add_repl_test(definition_symbolic_call-constant_head_refused
	"p(0:sbf) := F. p(k:sbf) := T. valid all z p(z:sbf)"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments.*%1: T[\r\n]"
	NO_TRACE FLAGS -c false -B false FAIL_REGEX "%[0-9]+: F|depends on the|%2: ")
