cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# A stream keeps the value of a quantifier in `ex x G (o1[t] = x)`: a decision
# reads it as `G (o1[t+1] = o1[t])`. A command that changes the text of a formula,
# or stores it, read that formula too, so `subst` put another stream in the place
# of one read of o1 and left the other: `always o2[t] = o1[t-1]`. The quantifier
# stays as written there.

include(add_repl_test)

set(_kept "ex x:sbf (G(o1[t]:sbf = x))")
set(_o2 "[o1[t]:sbf / o2[t]:sbf]")
set(_kept_o2 "ex b1 always o2\\[t\\]:sbf = b1")
# the read nobody wrote
set(_left "o1\\[t[-+]1\\]|did not match|not decided|must be scoped|not reused|Error")
function(kept_value_test name command answer)
	add_repl_test(subst_quantified_value-${name} "${command}" "${answer}"
		FAIL_REGEX "${_left}" TIMEOUT 60 ${ARGN})
endfunction()

kept_value_test(under_sometimes "subst F(${_kept}) ${_o2}"
	"%1: F \\(${_kept_o2}\\)[\r\n]")
kept_value_test(alone "subst (${_kept}) ${_o2}" "%1: ${_kept_o2}[\r\n]")
kept_value_test(all "subst (all x:sbf (F(o1[t]:sbf != x))) ${_o2}"
	"%1: all b1 F o2\\[t\\]:sbf != b1[\r\n]")
kept_value_test(beside_a_rule "subst ((${_kept}) && (G(o3[t]:sbf = 0))) ${_o2}"
	"%1: \\(${_kept_o2}\\) && always o3\\[t\\]:sbf = 0[\r\n]")
kept_value_test(beside_the_value
	"subst F(ex x:sbf (x != 0 && G(o1[t]:sbf = x))) ${_o2}"
	"%1: F \\(ex b1 b1 != 0 && always o2\\[t\\]:sbf = b1\\)[\r\n]")
kept_value_test(under_always
	"subst (G(ex x:sbf (x = i1[t]:sbf && G(o1[t]:sbf = x)))) ${_o2}"
	"%1: always \\(ex b1 b1 = i1\\[t\\]:sbf && always o2\\[t\\]:sbf = b1\\)[\r\n]")
kept_value_test(finitely_many_values
	"subst (ex x:bv[2] (G(o1[t]:bv[2] = x))) [o1[t]:bv[2] / o2[t]:bv[2]]"
	"%1: ex b1 always o2\\[t\\]:bv\\[2\\] = b1[\r\n]" REQUIRES bv)
kept_value_test(finite_traces "subst F(${_kept}) ${_o2}"
	"%1: F \\(${_kept_o2}\\)[\r\n]" FLAGS --ltl-semantics finite)

# With 0 in the place of o1 the formula holds for x = 0: it is valid.
kept_value_test(by_a_constant_under_sometimes
	"subst F(ex x:tau (G(o1[t] = x))) [o1[t] / 0]. valid %1"
	"%1: F \\(ex b1 always b1 = 0\\)[\r\n].*%2: T[\r\n]")
kept_value_test(by_a_constant
	"subst (ex x:tau (G(o1[t] = x))) [o1[t] / 0]. valid %1"
	"%1: ex b1 always b1 = 0[\r\n].*%2: T[\r\n]")
# The result is decided as the formula typed is: an input is not constant, an
# output can be.
kept_value_test(result_is_decided
	"subst (ex x:sbf (G(i1[t]:sbf = x))) [i1[t]:sbf / o2[t]:sbf]. realizable %1"
	"%2: T[\r\n]")

kept_value_test(inst "inst F(${_kept}) ${_o2}" "%1: F \\(${_kept_o2}\\)[\r\n]")
kept_value_test(inst_alone "inst (${_kept}) ${_o2}" "%1: ${_kept_o2}[\r\n]")

# A line that is stored, alone and inside a formula, and the call of a definition.
kept_value_test(stored "F(${_kept}). subst %1 ${_o2}"
	"%1: F \\(ex b1 always o1\\[t\\]:sbf = b1\\)[\r\n].*%2: F \\(${_kept_o2}\\)[\r\n]")
kept_value_test(stored_alone "${_kept}. subst %1 ${_o2}"
	"%1: ex b1 always o1\\[t\\]:sbf = b1[\r\n].*%2: ${_kept_o2}[\r\n]")
add_multiline_repl_test(subst_quantified_value-stored_inside
	"%2: F \\(${_kept_o2}\\) && o3\\[0\\]:sbf = 0[\r\n]"
	"F(${_kept})" "subst (%1 && o3[0]:sbf = 0) ${_o2}"
	FAIL_REGEX "${_left}")
add_multiline_repl_test(subst_quantified_value-stored_then_finite_traces
	"%2: F \\(${_kept_o2}\\)[\r\n]"
	"F(${_kept})" "set ltl-semantics finite" "subst %1 ${_o2}"
	FAIL_REGEX "${_left}")
add_multiline_repl_test(subst_quantified_value-call
	"%1: F \\(${_kept_o2}\\)[\r\n]" "p() := F(${_kept})" "subst p() ${_o2}"
	FAIL_REGEX "${_left}")
kept_value_test(whatis "whatis F(${_kept})"
	"%1: F \\(ex b1 always o1\\[t\\]:sbf = b1\\)[\r\n]")
kept_value_test(whatis_then_subst "whatis F(${_kept}). subst %1 ${_o2}"
	"%1: F \\(ex b1 always o1\\[t\\]:sbf = b1\\)[\r\n].*%2: F \\(${_kept_o2}\\)[\r\n]")
kept_value_test(whatis_alone_then_subst "whatis ${_kept}. subst %1 ${_o2}"
	"%1: ex b1 always o1\\[t\\]:sbf = b1[\r\n].*%2: ${_kept_o2}[\r\n]")
kept_value_test(whatis_is_decided "whatis ${_kept}. sat %1" "%2: T[\r\n]")
# whatis takes a specification: with a definition the formula calls, and one that a
# constant in it calls.
add_multiline_repl_test(subst_quantified_value-whatis_with_a_definition
	"%1: always o3\\[t\\]:sbf = 0 && \\(ex b1 always o1\\[t\\]:sbf = b1\\)[\r\n].*%2: always o3\\[t\\]:sbf = 0 && \\(${_kept_o2}\\)[\r\n]"
	"whatis z() := G(o3[t]:sbf = 0). z() && (${_kept})" "subst %1 ${_o2}"
	FAIL_REGEX "${_left}")
kept_value_test(whatis_with_a_definition_in_a_constant
	"whatis z() := G(o3[t]:sbf = 0). F(${_kept}) && o2[0] = { z() }:tau"
	"%1: F \\(ex b1 always o1\\[t\\]:sbf = b1\\) && o2\\[0\\]:tau = { always o3\\[t\\]:sbf = 0 }:tau[\r\n]")
# The part that select gives is a part of the formula subst reads.
kept_value_test(select "select 2 F(${_kept})"
	"%1: ex b1 always o1\\[t\\]:sbf = b1[\r\n]")
kept_value_test(select_and_put_back
	"F(${_kept}). select 2 %1. subst %1 [%2 / o3[0]:sbf = 0]"
	"%3: F o3\\[0\\]:sbf = 0[\r\n]")
kept_value_test(select_and_put_back_undecided
	"F(ex x:sbf (G(o1[t]:sbf & x = 0))). select 2 %1. subst %1 [%2 / o3[0]:sbf = 0]"
	"%3: F o3\\[0\\]:sbf = 0[\r\n]")
kept_value_test(subformulas "subformulas F(${_kept})"
	"4: o1\\[t\\]:sbf = b1[\r\n]")
# The same formula under a decision on the same line.
kept_value_test(beside_a_decision "sat (${_kept}). subst (${_kept}) ${_o2}"
	"%1: T[\r\n].*%2: ${_kept_o2}[\r\n]")

# Controls, right before: decisions and normal forms read the stored line as they
# read it typed, and a quantifier no stream answers is refused as it was.
set(_control_fails "did not match|not decided|must be scoped|not reused|Error")
function(kept_value_control name command answer)
	add_repl_test(subst_quantified_value-control_${name} "${command}" "${answer}"
		FAIL_REGEX "${_control_fails}" TIMEOUT 60 ${ARGN})
endfunction()
kept_value_control(sat "${_kept}. sat %1" "%2: T[\r\n]")
kept_value_control(valid "${_kept}. valid %1" "%2: F[\r\n]")
kept_value_control(realizable_input "ex x:sbf (G(i1[t]:sbf = x)). realizable %1"
	"%2: F[\r\n]")
kept_value_control(two_values
	"(${_kept}) && o1[0]:sbf = 0 && o1[5]:sbf = 1. sat %1" "%2: F[\r\n]")
kept_value_control(beside_a_rule_that_reads_ahead
	"(${_kept}) && (G(o3[t+2]:sbf = 0)) && o1[0]:sbf = 0 && o3[1]:sbf = 1. sat %1"
	"%2: T[\r\n]")
kept_value_control(two_values_beside_a_rule_that_reads_ahead
	"(${_kept}) && (G(o3[t+2]:sbf = 0)) && o1[0]:sbf = 0 && o1[1]:sbf = 1. sat %1"
	"%2: F[\r\n]")
kept_value_control(normal_form_beside_a_read_ahead
	"ex x:sbf (G(o1[t]:sbf = x && o3[t+1]:sbf = 1)). n %1"
	"%[12]: always \\(\\(o1\\[t\\]:sbf = o1\\[t-1\\]:sbf \\|\\| \\[t < 1\\]\\) && \\(o3\\[t\\]:sbf = 1 \\|\\| \\[t < 1\\]\\)\\)[\r\n]")
kept_value_control(normal_form "${_kept}. n %1"
	"always \\(o1\\[t\\]:sbf = o1\\[t-1\\]:sbf \\|\\| \\[t < 1\\]\\)[\r\n]")
add_multiline_repl_test(subst_quantified_value-control_beside_a_call
	"%2: T[\r\n].*%3: F[\r\n]"
	"q() := G(o2[t]:sbf = 0)" "q() && (${_kept})" "sat %1" "valid %1"
	FAIL_REGEX "${_control_fails}")
# no value is named here: the formula stays as it is typed
kept_value_control(no_value_named_alone
	"ex x:sbf (G(o1[t]:sbf & x = 0))"
	"%1: ex b1 always o1\\[t\\]:sbf b1 = 0[\r\n]")
kept_value_control(no_value_named_in_subst
	"subst (ex x:sbf (G(o1[t]:sbf & x = 0))) ${_o2}"
	"%1: ex b1 always o2\\[t\\]:sbf b1 = 0[\r\n]")
kept_value_control(undecided_under_sometimes
	"subst F(ex x:sbf (G(o1[t]:sbf & x = 0))) ${_o2}"
	"%1: F \\(ex b1 always o2\\[t\\]:sbf b1 = 0\\)[\r\n]")
