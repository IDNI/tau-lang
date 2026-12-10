#
# Functions eliminated into formulas (src/ba_types_inference_elim.tmpl.h).
# Under `overflow off` a function (a definition whose body is a term) is not
# a rewrite rule of one type: its body gives the formula `r = body`, and a
# call is replaced at the atom that holds it, so the width rule types the
# arithmetic in place. The type of a call is the type of r in r = body(a).
#

include(add_repl_test)

# add_elim_test(<name> <cmd> <regex> [FLAGS ...] [FAIL_REGEX <re>]
#     [REQUIRES ...]): add_repl_test, with stricter checks.
# - A verdict case (<regex> starts with `%N:`): the result it matches is the
#   N-th of the run (exactly N-1 results before it, so a repeated `%1: T`
#   fails), no error is printed anywhere in the run, and (POSIX) nothing
#   but trace follows it before the exit status 0, which the line prints
#   last (`tau-exit=$?`): a later result, a crash or an abort fails.
# - A refusal case (FAIL_REGEX "%[0-9]+:", the ${_err} of these files): no
#   result, and (POSIX) the message is followed by the end of the command,
#   "type inference produced no tree", and the exit status 0.
# - Any other case: (POSIX) <regex> is followed by no result and status 0.
# Windows runs the case without bash, so there the exit status and what
# follows the match are not checked; the counts of results and the error
# words are, through the fail pattern.
if(NOT COMMAND add_elim_test)
function(add_elim_test test_name test_cmd test_regex)
	cmake_parse_arguments(PARSE_ARGV 3 _elim "" "" "FAIL_REGEX")
	set(_errors "produced no tree|type inference failed|Syntax Error|Unable to parse|Invalid formula")
	set(_kind other)
	if("${test_regex}" MATCHES "^%([0-9]+):")
		set(_kind verdict)
		set(_n ${CMAKE_MATCH_1})
	elseif("${_elim_FAIL_REGEX}" STREQUAL "%[0-9]+:")
		set(_kind refusal)
	endif()
	if(CMAKE_HOST_WIN32)
		if(_kind STREQUAL verdict AND _n EQUAL 1)
			add_repl_test("${test_name}" "${test_cmd}" "${test_regex}"
				${_elim_UNPARSED_ARGUMENTS} FAIL_REGEX
				"${TAU_REPL_DEFAULT_FAIL_REGEX}|${_errors}|%[0-9]+:[^%]*%[0-9]+:")
		else()
			add_repl_test("${test_name}" "${test_cmd}" "${test_regex}" ${ARGN})
		endif()
		return()
	endif()
	cmake_parse_arguments(PARSE_ARGV 3 _tau "${TAU_REPL_CHECK_OPTIONS}"
		"${TAU_REPL_CHECK_ONE_VALUE}" "FLAGS;${TAU_REPL_CHECK_MULTI_VALUE}")
	tau_repl_gate_case("test_repl-${test_name}" test_cmd)
	string(JOIN " " _line "${TAU_RUN}" ${_tau_FLAGS} -e "\"${test_cmd}\"" -S trace)
	add_test(NAME "test_repl-${test_name}"
		COMMAND bash -c "${_line}; echo tau-exit=$?")
	# text with no result in it: lines that do not start with `%N:` (a
	# `%` inside a line, a remainder, is not a result)
	set(_l "([^%\n][^\n]*)?(\n+[^%\n][^\n]*)*\n*")
	if(_kind STREQUAL verdict)
		# exactly N-1 results before the one the pattern matches
		set(_before "^${_l}")
		set(_i 1)
		while(_i LESS _n)
			string(APPEND _before "%[0-9]+:[^\n]*\n+${_l}")
			math(EXPR _i "${_i} + 1")
		endwhile()
		if(NOT _tau_FAIL_REGEX)
			set(_tau_FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|${_errors}")
		endif()
		set(_pass "${_before}(${test_regex})${_l}tau-exit=0[\r\n]")
	elseif(_kind STREQUAL refusal)
		set(_pass "(${test_regex})${_l}type inference produced no tree${_l}tau-exit=0[\r\n]")
	else()
		set(_pass "(${test_regex})${_l}tau-exit=0[\r\n]")
	endif()
	tau_repl_check_case("test_repl-${test_name}" "${_pass}")
endfunction()
endif()

set(_err FAIL_REGEX "%[0-9]+:")

# The atom that holds a call is typed with the body in place
# the type of a call is the type of r in r = body(a): here bv[9]
add_elim_test(function_elimination-sum_at_the_atom
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. sat f(a:bv[8]) = {256}:bv[9]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-sum_wider_than_its_comparison
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. sat f(a:bv[8]) = b:bv[8]"
	"(^|\n)the sides of `a:bv\\[8\\][+][{] 1 [}]:bv\\[8\\] = b:bv\\[8\\]` have widths 9 and 8[.][\r\n]" ${_err} REQUIRES bv)
# the definition is typed once, as r = body
add_elim_test(function_elimination-result_type_listed
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. defs"
	"Definitions:[\r\n]+ +\\[1\\] f[(]x:bv\\[8\\][)] := [^\r\n]*  # eliminated at its calls. result type bv\\[9\\]" REQUIRES bv)
add_elim_test(function_elimination-result_type_per_call
	"overflow off. f(x) := x + x. defs"
	"Definitions:[\r\n]+ +\\[1\\] f[(]x[)] := [^\r\n]*  # eliminated at its calls. its result type is decided at each call" REQUIRES bv)
add_elim_test(function_elimination-untyped_parameter_typed_at_the_call
	"overflow off. f(x) := x + x. sat f(a:bv[4]) = {16}:bv[5]"
	"%1: T[\r\n]" REQUIRES bv)
# A division by 0 makes its atom false and the negation true
add_elim_test(function_elimination-division_by_zero_false
	"overflow off. f(x:bv[8]) := {5}:bv[8] / x. sat f({0}:bv[8]) = {0}:bv[8]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-division_by_zero_negation_true
	"overflow off. f(x:bv[8]) := {5}:bv[8] / x. valid !(f({0}:bv[8]) = {0}:bv[8])"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-nested_definition
	"overflow off. g(x:bv[8]) := x * x. f(x:bv[8]) := g(x) + {1}:bv[16]. sat f({15}:bv[8]) = {226}:bv[17]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-argument_is_a_call
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. g(y:bv[9]) := y + y. sat g(f({255}:bv[8])) = {512}:bv[10]"
	"%1: T[\r\n]" REQUIRES bv)
# a typed parameter types its argument
add_elim_test(function_elimination-argument_of_the_wrong_width
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. sat f(a:bv[16]) = b"
	"(^|\n)Incompatible type information in 0, expected :bv\\[16\\], found :bv\\[8\\][\r\n]" ${_err} REQUIRES bv)
# a compound argument of a parameter used twice is named once: ex p (p = a + b && ...)
add_elim_test(function_elimination-graph_form_names_the_argument
	"overflow off. f(x) := x * x. sat ex a:bv[4] ex b:bv[4] (f(a + b) = {900}:bv[10])"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-graph_form_negation
	"overflow off. f(x) := x * x. valid all a:bv[4] all b:bv[4] !(f(a + b) = {901}:bv[10])"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-cast_of_a_call
	"overflow off. f(x:bv[8]) := x + x. sat (bv[8]) f({200}:bv[8]) = {144}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
# a shift amount must still be a written constant
add_elim_test(function_elimination-call_as_shift_amount_refused
	"overflow off. f(x:bv[2]) := x + {1}:bv[2]. sat {1}:bv[8] << f({1}:bv[2]) = {4}:bv[10]"
	"(^|\n)`f[(][{] 1 [}]:bv\\[2\\][)]` is a shift amount: under overflow off only a constant amount is supported for now[.] Write the amount as one number, as in `x << [{]2[}]`[\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-call_in_a_predicate_body
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. p(y:bv[8], z:bv[9]) := f(y) = z. sat p({255}:bv[8], {256}:bv[9])"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-call_in_a_tau_constant
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. sat { ex a:bv[8] f(a) = {256}:bv[9] }:tau = 1"
	"%1: T[\r\n]" REQUIRES bv)
# A function keeps the mode of its definition
add_elim_test(function_elimination-off_function_called_under_on
	"overflow off. f(x:bv[2]) := x*x. overflow on. sat f({3}:bv[2])={9}:bv[4]"
	"%1: T[\r\n]" REQUIRES bv)
# Q4, open with the owner: what the elimination gives (the zero divisor makes the atom false)
add_elim_test(function_elimination-off_division_called_under_on
	"overflow off. f(y:bv[2]) := {2}:bv[2] % y. overflow on. sat f({0}:bv[2]) = {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-on_function_called_under_off
	"g(x):bv[2] := x+x. overflow off. valid g({3}:bv[2]) = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-history_entry
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. n f(a:bv[8]) = b:bv[9]. sat %1 && b = {0}:bv[9]"
	"%2: F[\r\n]" REQUIRES bv)
# Recurrences: unrolled at a numeral offset, one result type per family
add_elim_test(function_elimination-recurrence_unrolled
	"overflow off. f[0](x:bv[4]) := x. f[n](x:bv[4]):bv[4] := (bv[4]) (f[n-1](x) + {1}:bv[4]). sat f[3]({3}:bv[4]) = {6}:bv[4]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-recurrence_index_not_a_number
	"overflow off. f[0](x:bv[4]) := x. f[n](x:bv[4]):bv[4] := (bv[4]) (f[n-1](x) + {1}:bv[4]). sat f[k]({3}:bv[4]) = {6}:bv[4]"
	"(^|\n)the call `f\\[k\\][(][{] 3 [}]:bv\\[4\\][)]` cannot be unrolled: its offset is not a number[\r\n]" ${_err} REQUIRES bv)
# The design's answer is F: the steps 3, 4, 5, ... cycle with no fixpoint,
# and a function without a fallback then gives 0 (README, fixpoints). A
# fixpoint of a family eliminated into formulas is refused until it is
# implemented.
add_elim_test(function_elimination-recurrence_fixed_point_refused
	"overflow off. f[0](x:bv[4]) := x. f[n](x:bv[4]):bv[4] := (bv[4]) (f[n-1](x) + {1}:bv[4]). sat f({3}:bv[4]) = {6}:bv[4]"
	"(^|\n)`f[(][{] 3 [}]:bv\\[4\\][)]` calls the indexed function `f` without an offset [(]a fixed point[)]: not supported for a function eliminated into formulas[\r\n]" ${_err} REQUIRES bv)
# review: 3 = 3 + 1 has no solution, an error at the definition
add_elim_test(function_elimination-recurrence_declared_width_impossible
	"overflow off. f[n](a:bv[2]):bv[3] := f[n-1](a) << {1}"
	"(^|\n)the sides of `result_1 = v_3<<[{] 1 [}]` have widths 3 and 4[.][\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-recurrence_adds_a_bit_refused
	"overflow off. f[0](x:bv[2]) := x. f[n](x:bv[2]) := f[n-1](x) + {1}:bv[2]"
	"(^|\n)the sides of `result_1 = v_3[+][{] 1 [}]:bv\\[2\\]` have widths 2 and 3[.][\r\n]" ${_err} REQUIRES bv)
# review: clause 0 is the identity, the division of clause 1 does not guard it
add_elim_test(function_elimination-indexed_clause_without_division
	"overflow off. f[0](y:bv[2]) := y. f[1](y:bv[2]) := {2}:bv[2] % y. sat f[0]({0}:bv[2]) = 0:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
# review: a definition inside a tau constant does not erase the outer function
add_elim_test(function_elimination-nested_constant_keeps_the_function
	"overflow off. f(x:bv[2]) := {2}:bv[2] % x. n { f(x:bv[2]) := x. T }:tau. sat f({0}:bv[2])={2}:bv[2]"
	"%2: F[\r\n]" REQUIRES bv)
# review: a type written on a call is checked against the result
add_elim_test(function_elimination-call_annotation_conflict
	"overflow off. f(x:bv[2]) := x. sat f({3}:bv[2]):bv[4] = {3}:bv[2]"
	"(^|\n)Incompatible type information in 0, expected :bv\\[2\\], found :bv\\[4\\][\r\n]" ${_err} REQUIRES bv)
# The same answer for both spellings of a bound variable (review)
add_elim_test(function_elimination-fex_guard_same_for_renamed
	"overflow off. f(y:bv[2]) := 0:bv[2] % y. sat x:bv[2]=0 && (fex x:bv[2] f(x))=0:bv[2]"
	"(^|\n)`0:bv\\[2\\]%x` divides by a term that depends on the variable of a term quantifier [(]fall/fex[)][.] Under overflow off a division by 0 has no value, and what that means inside a term quantifier is not decided yet[\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-fex_guard_same_for_renamed_z
	"overflow off. f(y:bv[2]) := 0:bv[2] % y. sat x:bv[2]=0 && (fex z:bv[2] f(z))=0:bv[2]"
	"(^|\n)`0:bv\\[2\\]%z` divides by a term that depends on the variable of a term quantifier [(]fall/fex[)][.] Under overflow off a division by 0 has no value, and what that means inside a term quantifier is not decided yet[\r\n]" ${_err} REQUIRES bv)
# Name capture: bound variables of the body are renamed apart
add_elim_test(function_elimination-capture_parameter_bound_in_body
	"overflow off. f(x:bv[2]) := fex x (x & y:bv[2]). sat f({1}:bv[2]) = y && y = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-capture_bound_at_call_site
	"overflow off. f(x:bv[2]) := fex y:bv[2] (x & y). sat ex y:bv[2] (y = {1}:bv[2] && f(y) = {1}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-capture_argument_names_bound_var
	"overflow off. f(x:bv[2]) := fex y:bv[2] (x & y). valid all y:bv[2] (f(y) = y)"
	"%1: T[\r\n]" REQUIRES bv)
# Second review: a body is typed as the formula r = body
add_elim_test(function_elimination-max_cast_value
	"overflow off. f(x):bv[8] := (bv[8]) max((bv[2]) 1:bv[8], x). valid f({4}:bv[8]) = {3}:bv[8]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-one_type_cast_accepted
	"overflow off. f(x):bv[2] := x & (bv[2]) {7}:bv[3]. sat f({3}:bv[2]) = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-max_of_widths_accepted
	"overflow off. f(x):bv[8] := max(x, {3}:bv[2]). sat f({200}:bv[8]) = {200}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-narrow_result_refused
	"overflow off. f(x:bv[8]):bv[8] := (bv[4]) x"
	"(^|\n)Incompatible type information in [(]bv\\[4\\][)] x:bv\\[8\\], expected :bv\\[8\\], found :bv\\[4\\][\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-bare_call_with_shift
	"overflow off. g(x):bv[2] := x. f(x:bv[2]) := g(x >> {1}). valid f({3}:bv[2]) = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-predicate_as_function_body
	"overflow off. p(x:bv[2]) := x = 0. f(x):bv[2] := p(x)"
	"(^|\n)`f` is a function, but its body `p[(]x[)]` calls the predicate `p`: a predicate is a formula, not a value[\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-head_pattern_still_refused
	"overflow off. f({255}:bv[8]+{1}:bv[8]) := {1}:bv[8]"
	"(^|\n)under overflow off a function cannot do arithmetic [(]a present limitation[)]: `[{] 255 [}]:bv\\[8\\][+][{] 1 [}]:bv\\[8\\]` in the definition of `f[(][{] 255 [}]:bv\\[8\\][+][{] 1 [}]:bv\\[8\\][)]`[.] Write a predicate, or the expression in place[\r\n]" ${_err} REQUIRES bv)
add_elim_test(function_elimination-on_mode_unchanged
	"f(x:bv[8]) := x + {1}:bv[8]. sat f({255}:bv[8]) = {0}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-max_term_command
	"overflow off. f(x:bv[8], y:bv[8]) := max(x, y). n f({3}:bv[8], {5}:bv[8])"
	"%1: [{] 5 [}]:bv\\[8\\][\r\n]" REQUIRES bv)

# ---- review of e2f07c5b4 (runs/codex/review-functions-eliminated.md) ----
# a call is not a shift amount, even when its body is a constant
add_elim_test(function_elimination-call_of_a_constant_as_shift_amount
	"overflow off. f(a:bv[8]) := a. n (bv[8]) (x:bv[8] << f({1}:bv[8])) = x"
	"(^|\n)`f[(][{] 1 [}]:bv\\[8\\][)]` is a shift amount: under overflow off only a constant amount is supported for now[.] Write the amount as one number, as in `x << [{]2[}]`[\r\n]" ${_err} REQUIRES bv)
# strict actual arguments: an argument without a value leaves the call
# without one, used or not (its own commit; the design notes' reading)
add_elim_test(function_elimination-unused_argument_without_a_value
	"overflow off. k(x:bv[1]) := 0:bv[1]. sat k(0:bv[1]/0) = 0:bv[1]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-unused_argument_without_a_value_negated
	"overflow off. k(x:bv[1]) := 0:bv[1]. valid !(k(0:bv[1]/0) = 0:bv[1])"
	"%1: T[\r\n]" REQUIRES bv)
# defined under off, called under on: the caller's sum wraps before the call
add_elim_test(function_elimination-argument_typed_in_the_caller
	"overflow off. f(x:bv[2]) := (bv[2]) (x >> {1}). overflow on. sat f({3}:bv[2]+{1}:bv[2]) = {2}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-argument_typed_in_the_caller_t
	"overflow off. f(x:bv[2]) := (bv[2]) (x >> {1}). overflow on. sat f({3}:bv[2]+{1}:bv[2]) = 0"
	"%1: T[\r\n]" REQUIRES bv)
# a predecessor before the first index has no value: the atom is false
add_elim_test(function_elimination-negative_predecessor_has_no_value
	"overflow off. f[n](x:bv[2]):bv[2] := (bv[2]) (f[n-1](x) + {1}:bv[2]). sat f[0]({1}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-negative_predecessor_negated
	"overflow off. f[n](x:bv[2]):bv[2] := (bv[2]) (f[n-1](x) + {1}:bv[2]). valid !(f[0]({1}:bv[2]) = {1}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
# a generated name does not meet a name of the definition (charvar off)
add_elim_test(function_elimination-fresh_name_avoids_the_body
	"overflow off. f(x:bv[2]) := fex r_1:bv[2] (x & r_1). sat f({1}:bv[2]) = {1}:bv[2]"
	"%1: T[\r\n]" FLAGS --charvar off REQUIRES bv)
# a local definition of the same head inside a tau constant is its own
add_elim_test(function_elimination-local_definition_of_the_same_head
	"overflow off. f(x:bv[2]) := x + x. n { f(x:bv[2]) := x. f({1}:bv[2]) = {1}:bv[2] }:tau"
	"%1: 1[\r\n]" REQUIRES bv)
# defs writes its note as a comment, so that the line reads back
add_elim_test(function_elimination-defs_note_is_a_comment
	"overflow off. f(x:bv[8]) := x + {1}:bv[8]. defs"
	"Definitions:[\r\n]+ +\\[1\\] f[(]x:bv\\[8\\][)] := [^\r\n]*  # eliminated at its calls. result type bv\\[9\\][\r\n]" REQUIRES bv)
# Second review, 1: a tie of types is marked by a node no written formula
# holds. A written `T && (a = b || a != b)` is the user's formula, in a
# query, a condition, a stored predicate and a history entry alike, and a
# warning prints a condition without the ties its calls brought in.
add_elim_test(function_elimination-written_tie_is_a_formula
	"sat T && (0=1 || 0!=0)"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-written_tie_in_a_condition
	"f(x:bv[2]) := (T && (x = {1}:bv[2] || x != x)) ? {1}:bv[2] : {2}:bv[2]. sat f({2}:bv[2]) = {1}:bv[2]"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-written_tie_in_a_predicate
	"p(x:bv[2]) := T && (x = {1}:bv[2] || x != x). sat p({2}:bv[2])"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-written_tie_in_history
	"n T && (x:bv[2] = {1}:bv[2] || x != x). sat %1 && x = {2}:bv[2]"
	"%2: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-warning_without_ties
	"overflow off. g(x:bv[2]) := x + {1}:bv[2]. f(x:bv[2]) := (g(x) = {1}:bv[3] && x)"
	"f has no value when !\\(\\(bv\\[3\\]\\) x[+]\\(bv\\[3\\]\\) [{] 1 [}]:bv\\[2\\] = [{] 1 [}]:bv\\[3\\]\\)[^%]*\\[[0-9]\\] f[(]" REQUIRES bv)
# Second review, 4: the rule that a shift amount is a written constant is
# a rule of `overflow off`; under `on` a call is an amount like any term
add_elim_test(function_elimination-shift_by_a_call_under_on
	"k() := 0:bv[1] || 1:bv[1]. sat 1:bv[1] << k() = 1:bv[1]"
	"%1: T[\r\n]" REQUIRES bv)
# Second review, 2: definedness looks through the rules a term calls, and a
# read before its step makes every atom over it false, the first value's
# too: the eliminated formula says so itself (`[t >= k] && ...`)
add_elim_test(function_elimination-rule_hides_a_read
	"g[0]() := i1[t-1]:sbf. f() := (g[0]() = 0 && 0:sbf) || (g[0]() != 0 && 0:sbf). n f() = 0"
	"%1: always [(]i1\\[t-1\\]:sbf = 0 && \\[t >= 1\\] [|][|] i1\\[t-1\\]:sbf != 0 && \\[t >= 1\\][)][\r\n]" REQUIRES bv)
add_elim_test(function_elimination-first_value_read_before_its_step
	"f() := i1[t-1]:bv[2] || {2}:bv[2]. n f() = 0"
	"%1: always [(]i1\\[t-1\\]:bv\\[2\\] = 0 && \\[t >= 1\\][)][\r\n]" REQUIRES bv)
# The answers the design requires for the two (F): the base still starts a
# clause at its deepest lookback ("this time constraint never holds"), so
# step 0 is never asked and both answer T. Enable them with the base's
# clocks per atom (DESIGN_EXPLICIT.md, time, T2).
add_elim_test(function_elimination-rule_hides_a_read_answer
	"g[0]() := i1[t-1]:sbf. f() := (g[0]() = 0 && 0:sbf) || (g[0]() != 0 && 0:sbf). valid f() = 0"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-row_84_first_value_has_no_value
	"f() := i1[t-1]:bv[2] || {2}:bv[2]. sat G ([t = 0] -> f() = 0)"
	"%1: F[\r\n]" REQUIRES bv)
if(TEST test_repl-function_elimination-row_84_first_value_has_no_value)
	set_tests_properties(test_repl-function_elimination-rule_hides_a_read_answer
		test_repl-function_elimination-row_84_first_value_has_no_value
		PROPERTIES DISABLED TRUE)
endif()
# Second review, 3: under a term quantifier the definedness of an argument
# stays inside the binder (every value of x must give one), and a term on
# its own cannot say where it has a value
add_elim_test(function_elimination-strict_actual_under_fex
	"overflow off. k(x:bv[1]) := 0:bv[1]. sat (fex x:bv[1] k(0:bv[1]/x)) = 0"
	"%1: F[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-strict_actual_under_fex_free_divisor
	"overflow off. k(x:bv[1]) := 0:bv[1]. n (fex x:bv[1] k(x:bv[1]/y:bv[1])) = 0"
	"%1: y != 0[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-strict_actual_bare_term
	"overflow off. k(x:bv[1]) := 0:bv[1]. n k(0:bv[1]/0)"
	"(^|\n)`k[(]0:bv\\[1\\]/0[)]` has a value only where its arguments have one: write it in an atom, as in `k[(]0:bv\\[1\\]/0[)] = x`[\r\n]" ${_err} REQUIRES bv)
# Second review, 4: a term on its own substitutes its arguments (no graph
# form), typed as their parameters; a call typed in its definition's mode
# takes an untyped parameter's type from the argument; a declared result
# type types the value
add_elim_test(function_elimination-square_of_a_sum_bare_term
	"overflow off. f(x) := x*x. n f({1}:bv[1]+{1}:bv[1])"
	"%1: [{] 4 [}]:bv\\[4\\][\r\n]" REQUIRES bv)
add_elim_test(function_elimination-square_of_a_sum_cross_mode
	"overflow off. f(x) := x*x. overflow on. sat f(1:bv[1]+1:bv[1]) = 0:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-head_type_types_a_bare_argument
	"overflow off. f(x):bv[8] := x'. n f({1})"
	"%1: [{] 254 [}]:bv\\[8\\][\r\n]" REQUIRES bv)
add_elim_test(function_elimination-parameter_type_types_a_bare_argument
	"overflow off. f(x:bv[8]) := x'. n f({1})"
	"%1: [{] 254 [}]:bv\\[8\\][\r\n]" REQUIRES bv)
# a generated name depends on the text, not on other stored names, and a
# warning shows a recursive call as written (charvar off: v_3 is a name)
add_elim_test(function_elimination-recursive_call_shown_as_written
	"g(v_3:bv[1]) := v_3. f[n]():bv[1] := (T && (bv[1]) f[n-1]()) || 1:bv[1]"
	"f has two values [(]bv\\[1\\][)] f\\[n-1\\][(][)] and 1 when T. the first written, [(]bv\\[1\\][)] f\\[n-1\\][(][)], is used[^%]*\\[[0-9]\\] f\\[n\\][(]" FLAGS --charvar off REQUIRES bv)
# the value of the caller-mode pair: a function that answered 0 for every
# call passed the pair; (3 + 3) wraps to 2 under on, and f(2) = 1
add_elim_test(function_elimination-argument_typed_in_the_caller_value
	"overflow off. f(x:bv[2]) := (bv[2]) (x >> {1}). overflow on. sat f({3}:bv[2]+{3}:bv[2]) = {1}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
# Second review, 5: a local definition in a tau constant is eliminated at
# its local calls, and a stored definition of another name does not touch
# it. (A stored definition of the SAME name and another width clashes with
# the local one, as on devel and the base: a stored definition is global.
# The earlier form of this case, `overflow off. f(x:bv[1]) := x. n {...}`,
# passed only while a line was typed as a whole.)
add_elim_test(function_elimination-local_definition_of_another_width
	"overflow off. n { f(x:bv[2]) := x. f({2}:bv[2]) = {2}:bv[2] }:tau"
	"%1: 1[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-local_definition_beside_a_stored_one
	"overflow off. g(x:bv[1]) := x. n { f(x:bv[2]) := x. f({2}:bv[2]) = {2}:bv[2] }:tau"
	"%1: 1[\r\n]" REQUIRES bv)
# a case whose value does not exist (f[-1]) folds away: the other value is
# taken
add_elim_test(function_elimination-case_without_a_value_folds
	"overflow off. f[n]():bv[1] := (T && (bv[1]) f[n-1]()) || 1:bv[1]. sat f[0]() = 1"
	"%1: T[\r\n]" REQUIRES bv)
# Third review, 1: definedness follows the definition a call reaches: g[0]
# reads nothing, so the lookback of g[1] does not guard f, whose first value
# then has a value at step 0
add_elim_test(function_elimination-unused_clause_lends_no_lookback
	"g[0]() := 0:bv[2]. g[1]() := i1[t-1]:bv[2]. f() := (bv[2]) g[0]() || {2}:bv[2]. sat G ([t = 0] -> f() = 0)"
	"%1: T[\r\n]" REQUIRES bv)
# the clause that reads back still guards the value that calls it
add_elim_test(function_elimination-reached_clause_lends_its_lookback
	"g[0]() := 0:bv[2]. g[1]() := i1[t-1]:bv[2]. f() := (bv[2]) g[1]() || {2}:bv[2]. n f() = 0"
	"%1: always [(]i1\\[t-1\\]:bv\\[2\\] = 0 && \\[t >= 1\\][)][\r\n]" REQUIRES bv)
# Third review, 2: a constant divisor other than 0 always gives a value
add_elim_test(function_elimination-nonzero_constant_divisor
	"overflow off. k(x) := 0:bv[1]. n k(0:bv[1]/{1}:bv[1])"
	"%1: 0[\r\n]" FAIL_REGEX "Error|is invalid|produced no tree|type inference failed" REQUIRES bv)
# a constant divisor 0 still has no value: the call is false in an atom
add_elim_test(function_elimination-zero_constant_divisor
	"overflow off. k(x) := 0:bv[1]. sat k(0:bv[1]/{0}:bv[1]) = 0:bv[1]"
	"%1: F[\r\n]" FAIL_REGEX "Error|is invalid|produced no tree|type inference failed" REQUIRES bv)
# Third review, 3: a generated name avoids the names of the definitions the
# text reaches, of its name and arity: f(v_3, y) is not reached by f[n-1](a)
add_elim_test(function_elimination-names_ignore_another_arity
	"overflow off. f(v_3:bv[1], y:bv[1]) := v_3. f[n](a:bv[2]):bv[3] := f[n-1](a) << {1}"
	"(^|\n)the sides of `result_1 = v_3<<[{] 1 [}]` have widths 3 and 4[.][\r\n]" ${_err} FLAGS --charvar off REQUIRES bv)
# Third review, 5: the warnings say what to write
add_elim_test(function_elimination-gap_warning_says_what_to_write
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2])"
	"to give it one there, add a case to the body: `[(]!\\(x = [{] 0 [}]:bv\\[2\\]\\) && v[)]` with the value v[^%]*\\[1\\] f[(]" REQUIRES bv)
add_elim_test(function_elimination-overlap_warning_says_what_to_write
	"f(x:bv[2]) := (x = {0}:bv[2] && {1}:bv[2]) || (x < {2}:bv[2] && {2}:bv[2]) || (x >= {2}:bv[2] && x)"
	"is used[\r\n]  to use another value there, write its case first, or add `!\\(\\.\\.\\.\\)` of the other case's condition to one of the two cases[^%]*\\[1\\] f[(]" REQUIRES bv)

# Recursion bounds (found in the fifth round): a forward offset never
# reaches a first index, and every nested call is a level of the C++ stack.
# Both crashed (a stack overflow): a forward offset at once, a backward
# recursion past about 300 calls in a Devel build.
add_elim_test(function_elimination-forward_offset_refused
	"overflow off. g[n](x:bv[2]) := (bv[2]) g[n+1](x)"
	"a forward offset \\[n\\+k\\] is not allowed in a recurrence relation: `\\[n\\+1\\]` in the definition of `g`" ${_err} REQUIRES bv)
add_elim_test(function_elimination-forward_offset_in_a_conditional_refused
	"g[n](x:bv[2]) := (x = 0 ? g[n+1](x) : x)"
	"a forward offset \\[n\\+k\\] is not allowed in a recurrence relation: `\\[n\\+1\\]` in the definition of `g`" ${_err} REQUIRES bv)
# 61 calls deep: g[n](1) = 1 + n modulo 4, so g[61](1) = 2 (not the 1 of
# g[0], which a wrong depth could give)
add_elim_test(function_elimination-recursion_sixty_deep
	"overflow off. g[0](x:bv[2]) := x. g[n](x:bv[2]) := (bv[2]) (g[n-1](x) + {1}:bv[2]). sat g[61]({1}:bv[2]) = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_elim_test(function_elimination-recursion_too_deep_refused
	"overflow off. g[0](x:bv[2]) := x. g[n](x:bv[2]) := (bv[2]) (g[n-1](x) + {1}:bv[2]). sat g[1000]({1}:bv[2]) = {1}:bv[2]"
	"the calls of `g` nest more than 64 deep: a function eliminated into formulas is unrolled at most that deep" ${_err} REQUIRES bv)
# a call of a function with no definition yet is not a fixed point
add_elim_test(function_elimination-call_of_a_later_definition
	"overflow off. f(x:bv[2]) := (bv[2]) (g(x) + {1}:bv[2]). g(x:bv[2]) := (bv[2]) (f(x) + {1}:bv[2])"
	"`g[(]x:bv\\[2\\][)]`: no definition of `g` can be used here" ${_err} REQUIRES bv)

# Fifth round (independent review of 3469d82d8)
# B2. A definition written again under the other mode is a new definition:
# a function keeps the mode of its own definition (under `on` 3 + 1 wraps
# to 0 in bv[2])
add_elim_test(function_elimination-same_text_under_the_other_mode
	"overflow off. f(x) := x + {1}:bv[2]. overflow on. f(x) := x + {1}:bv[2]. n f({3}:bv[2])"
	"%1: 0[\r\n]" REQUIRES bv)
# B3. A call reaches the latest definition written before it, also when
# the definitions share a line: the call of f, after both definitions of g,
# reaches the second g
# (a plain case: with trace on its output has over 100,000 lines, on which
# the strict pattern of add_elim_test backtracks for ever)
add_repl_test(function_elimination-later_definition_on_one_line
	"g(x:bv[2]) := x. f(x:bv[2]) := (x = {0}:bv[2] ? g(x) : x). g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x). sat f({0}:bv[2]) = {3}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|%2:|rror|produced no tree" REQUIRES bv)
# a bare 1 (all ones) is a divisor other than 0
add_elim_test(function_elimination-bare_one_divisor
	"overflow off. k(x) := 0:bv[2]. n k({1}:bv[2]/1)"
	"%1: 0[\r\n]" REQUIRES bv)

# Design answer (5 December): a call reaches the definition in force at its
# place in the session text, the latest written before it, in every mode;
# a run typed as a whole keeps that order (the comment of
# later_definition_on_one_line above: the later g is the one in force at the
# call). Each sat answers T.
# - inside one run (under `overflow off`, functions with no arithmetic):
add_repl_test(function_elimination-redefinition_inside_one_run
	"overflow off. g(x:bv[2]) := x | {0}:bv[2]. sat g({1}:bv[2]) = {1}:bv[2]. g(x:bv[2]) := x | {2}:bv[2]. sat g({1}:bv[2]) = {3}:bv[2]"
	"%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|produced no tree" REQUIRES bv)
# - inside one line with no directive, a function by cases:
add_repl_test(function_elimination-redefinition_by_cases_inside_one_line
	"g(x:bv[2]) := x. sat g({0}:bv[2]) = {0}:bv[2]. g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x). sat g({0}:bv[2]) = {3}:bv[2]"
	"%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|produced no tree" REQUIRES bv)
# - across two runs (the first definition stored by an earlier line):
add_multiline_repl_test(function_elimination-redefinition_across_two_runs
	"%1: T[\r\n].*%1: T[\r\n]"
	"overflow off"
	"g(x:bv[2]) := x | {0}:bv[2]"
	"sat g({1}:bv[2]) = {1}:bv[2]. g(x:bv[2]) := x | {2}:bv[2]. sat g({1}:bv[2]) = {3}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|rror|produced no tree" REQUIRES bv)
# - across a mode change, on separate lines: the definition written under
#   `on` is in force (3 + 1 wraps to 0)
add_multiline_repl_test(function_elimination-redefinition_across_a_mode_change
	"%1: 0[\r\n]"
	"overflow off"
	"f(x) := x + {1}:bv[2]"
	"overflow on"
	"f(x) := x + {1}:bv[2]"
	"n f({3}:bv[2])"
	FAIL_REGEX "%1: [{]|rror|produced no tree" REQUIRES bv)

# Third review of this round: the same text written again is a definition
# again (one tree, written at two places), on one line and on two
add_repl_test(function_elimination-same_text_written_again
	"g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x). sat g({0}:bv[2]) = {3}:bv[2]. g(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x). sat g({0}:bv[2]) = {1}:bv[2]. g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x). sat g({0}:bv[2]) = {3}:bv[2]"
	"%1: T[\r\n].*%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|rror|produced no tree" REQUIRES bv)
add_multiline_repl_test(function_elimination-same_text_written_again_on_a_later_line
	"%1: T[\r\n]"
	"g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x)"
	"g(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x)"
	"g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x)"
	"sat g({0}:bv[2]) = {3}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|rror|produced no tree|two values" REQUIRES bv)
# a rule replaced by a function by cases is one definition in `defs`
add_multiline_repl_test(function_elimination-defs_lists_a_replaced_rule_once
	"\\[1\\] g[(]x:bv\\[2\\][)] := [(]x = [{] 0 [}]:bv\\[2\\] [?]"
	"g(x:bv[2]) := x | {1}:bv[2]"
	"g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x)"
	"defs"
	FAIL_REGEX "\\[2\\] g|rror" REQUIRES bv)

# Design answer (6 December, late), for X2 to X4 of the third review: each
# call is placed at its use, as a call of a rewrite rule is, also inside a
# predicate and a tau constant, and a call before any definition is left
# unresolved, as devel leaves it. Each case on one line and on separate
# lines: the two must answer alike. With G0 and G1 two definitions of g by
# cases (g at 0 is 3, then 1):
set(_g0 "g(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x)")
set(_g1 "g(x:bv[2]) := (x = {0}:bv[2] ? {1}:bv[2] : x)")
set(_noerr "rror|produced no tree|not supported|no definition of")
# X2. A tau constant sees the definitions written before its command, as a
# plain call does (G1, written after it, is not in force there)
add_repl_test(function_elimination-constant_sees_the_definitions_before_it
	"${_g0}. sat { g({0}:bv[2]) = {3}:bv[2] }:tau = 1. ${_g1}"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-constant_sees_the_definitions_before_it_lines
	"%[0-9]+: T[\r\n]"
	"${_g0}"
	"sat { g({0}:bv[2]) = {3}:bv[2] }:tau = 1"
	"${_g1}"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-constant_and_plain_call_agree
	"${_g0}. sat g({0}:bv[2]) = {3}:bv[2]. sat { g({0}:bv[2]) = {3}:bv[2] }:tau = 1. ${_g1}. sat g({0}:bv[2]) = {1}:bv[2]"
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-constant_under_off_sees_the_definitions_before_it
	"overflow off. f(x:bv[2]) := x + {1}:bv[2]. sat { f({1}:bv[2]) = {2}:bv[3] }:tau = 1. f(x:bv[2]) := x + {2}:bv[2]. sat { f({1}:bv[2]) = {3}:bv[3] }:tau = 1"
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-constant_under_off_sees_the_definitions_before_it_lines
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	"overflow off"
	"f(x:bv[2]) := x + {1}:bv[2]"
	"sat { f({1}:bv[2]) = {2}:bv[3] }:tau = 1"
	"f(x:bv[2]) := x + {2}:bv[2]"
	"sat { f({1}:bv[2]) = {3}:bv[3] }:tau = 1"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# a definition local to the constant comes before every definition outside
# it (control: right before this change too)
add_repl_test(function_elimination-constant_local_definition_wins
	"${_g0}. sat { ${_g1}. g({0}:bv[2]) = {1}:bv[2] }:tau = 1"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# X3. A predicate is stored as written, and its calls are eliminated where
# it is used: a callee written after it on its line is reached, and so is a
# later definition of the callee
add_repl_test(function_elimination-predicate_before_its_callee
	"overflow off. p(x:bv[2]) := g(x) = {3}:bv[2]. g(x:bv[2]) := x | {3}:bv[2]. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_before_its_callee_lines
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"p(x:bv[2]) := g(x) = {3}:bv[2]"
	"g(x:bv[2]) := x | {3}:bv[2]"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-predicate_before_its_callee_by_cases
	"p(x:bv[2]) := g(x) = {3}:bv[2]. ${_g0}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_before_its_callee_by_cases_lines
	"%[0-9]+: T[\r\n]"
	"p(x:bv[2]) := g(x) = {3}:bv[2]"
	"${_g0}"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-predicate_sees_a_redefined_callee
	"overflow off. g(x:bv[2]) := x | {3}:bv[2]. p(x:bv[2]) := g(x) = {3}:bv[2]. sat p({0}:bv[2]). g(x:bv[2]) := x | {1}:bv[2]. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_sees_a_redefined_callee_lines
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]"
	"overflow off"
	"g(x:bv[2]) := x | {3}:bv[2]"
	"p(x:bv[2]) := g(x) = {3}:bv[2]"
	"sat p({0}:bv[2])"
	"g(x:bv[2]) := x | {1}:bv[2]"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-predicate_sees_a_redefined_callee_by_cases
	"${_g0}. p(x:bv[2]) := g(x) = {3}:bv[2]. sat p({0}:bv[2]). ${_g1}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_sees_a_redefined_callee_by_cases_lines
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]"
	"${_g0}"
	"p(x:bv[2]) := g(x) = {3}:bv[2]"
	"sat p({0}:bv[2])"
	"${_g1}"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
# through a predicate that calls the predicate
add_repl_test(function_elimination-predicate_of_a_predicate_sees_a_redefined_callee
	"${_g0}. p(x:bv[2]) := g(x) = {3}:bv[2]. q(x:bv[2]) := p(x) && x = {0}:bv[2]. sat q({0}:bv[2]). ${_g1}. sat q({0}:bv[2])"
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
# controls (right before this change too): a function that calls g sees
# its redefinition; a predicate keeps the mode of its definition
add_repl_test(function_elimination-function_sees_a_redefined_callee
	"g(x:bv[2]) := x. f(x:bv[2]) := (x = {0}:bv[2] ? g(x) : x). sat f({0}:bv[2]) = {0}:bv[2]. ${_g0}. sat f({0}:bv[2]) = {3}:bv[2]"
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_keeps_the_mode_of_its_callee
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"f(x:bv[2]) := x + {1}:bv[2]"
	"p(x:bv[2]) := f(x) = {4}:bv[3]"
	"overflow on"
	"sat p({3}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# X4. A call before any definition of its function is left unresolved: the
# command reports it when it runs, and the rest of the line runs
add_repl_test(function_elimination-call_before_any_definition
	"overflow off. sat g({1}:bv[2]) = {1}:bv[2]. g(x:bv[2]) := x | {0}:bv[2]. sat g({1}:bv[2]) = {1}:bv[2]"
	"\\[1\\] g[(]x:bv\\[2\\][)] := .*%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|produced no tree|no definition of" REQUIRES bv)
add_multiline_repl_test(function_elimination-call_before_any_definition_lines
	"\\[1\\] g[(]x:bv\\[2\\][)] := .*%[0-9]+: T[\r\n]"
	"overflow off"
	"sat g({1}:bv[2]) = {1}:bv[2]"
	"g(x:bv[2]) := x | {0}:bv[2]"
	"sat g({1}:bv[2]) = {1}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|produced no tree|no definition of" REQUIRES bv)
add_repl_test(function_elimination-call_by_cases_before_any_definition
	"sat g({0}:bv[2]) = {3}:bv[2]. ${_g0}. sat g({0}:bv[2]) = {3}:bv[2]"
	"\\[1\\] g[(]x:bv\\[2\\][)] := .*%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|produced no tree|no definition of" REQUIRES bv)
add_multiline_repl_test(function_elimination-call_by_cases_before_any_definition_lines
	"\\[1\\] g[(]x:bv\\[2\\][)] := .*%[0-9]+: T[\r\n]"
	"sat g({0}:bv[2]) = {3}:bv[2]"
	"${_g0}"
	"sat g({0}:bv[2]) = {3}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|produced no tree|no definition of" REQUIRES bv)
# a predicate is typed with the types its head gives its parameters: a call
# in it of a function defined under `overflow off` types its argument (it
# was refused: "the call `f(x)` is typed under `overflow off` ...")
add_multiline_repl_test(function_elimination-predicate_calls_a_function_of_the_other_mode
	"%[0-9]+: T[\r\n]"
	"overflow off. f(x:bv[2]) := x + {1}:bv[2]"
	"overflow on. p(x:bv[2]) := f(x) = {4}:bv[3]. sat p({3}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# a predicate whose parameter has no written type
add_repl_test(function_elimination-predicate_with_an_untyped_parameter_sees_a_redefined_callee
	"${_g0}. p(x) := g(x) = {3}:bv[2]. sat p({0}:bv[2]). ${_g1}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
# controls: a predicate with a conditional term and no call; a predicate
# that does arithmetic of its own keeps the mode of its definition
add_repl_test(function_elimination-predicate_with_a_conditional_term
	"p(x:bv[2]) := (x = {0}:bv[2] ? {3}:bv[2] : x) = {3}:bv[2]. sat p({0}:bv[2]). sat p({1}:bv[2])"
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_does_its_arithmetic_in_its_mode
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"g(x:bv[2]) := x | {0}:bv[2]"
	"p(x:bv[2]) := g(x) + {1}:bv[2] = {4}:bv[3]"
	"overflow on"
	"sat p({3}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_with_an_untyped_parameter_sees_a_redefined_callee_lines
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n]"
	"${_g0}"
	"p(x) := g(x) = {3}:bv[2]"
	"sat p({0}:bv[2])"
	"${_g1}"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: T[\r\n][^%]*%[0-9]+: T|${_noerr}" REQUIRES bv)

# Fourth review of this round
# B1. The text of a stored function written again on a later line, after
# another definition of its head there, is the definition in force again
add_multiline_repl_test(function_elimination-stored_text_written_again_after_another_definition
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"g(x:bv[2]) := x | {0}:bv[2]"
	"g(x:bv[2]) := x | {2}:bv[2]. g(x:bv[2]) := x | {0}:bv[2]. sat g({1}:bv[2]) = {1}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-stored_text_written_again_after_another_definition_by_cases
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	"${_g0}"
	"${_g1}. sat g({0}:bv[2]) = {1}:bv[2]. ${_g0}. sat g({0}:bv[2]) = {3}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-stored_text_written_again_after_another_definition_arith
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	"overflow off"
	"f(x:bv[2]) := x + {1}:bv[2]"
	"f(x:bv[2]) := x + {2}:bv[2]. sat f({1}:bv[2]) = {3}:bv[3]. f(x:bv[2]) := x + {1}:bv[2]. sat f({1}:bv[2]) = {2}:bv[3]"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# B2. A tau constant in a predicate is typed at the command that writes it,
# with the definitions written before that command, on one line as on lines
add_repl_test(function_elimination-constant_in_a_predicate_typed_at_its_command
	"${_g0}. p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {3}:bv[2] }:tau = 1. ${_g1}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-constant_in_a_predicate_typed_at_its_command_lines
	"%[0-9]+: T[\r\n]"
	"${_g0}"
	"p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {3}:bv[2] }:tau = 1"
	"${_g1}"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# before any definition of g the constant is not closed, on one line too
add_repl_test(function_elimination-constant_in_a_predicate_before_its_callee
	"p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {3}:bv[2] }:tau = 1. ${_g0}. sat p({0}:bv[2])"
	"must be closed" FAIL_REGEX "%[0-9]+: T" REQUIRES bv)
# B3. A line refused after its predicates were checked changes nothing: the
# stored predicate keeps the mode of its definition (`on`: 3 + 1 wraps to 0)
add_multiline_repl_test(function_elimination-refused_line_keeps_the_mode_of_a_predicate
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	"p(x:bv[2]) := (x = {3}:bv[2] ? x : {0}:bv[2]) + {1}:bv[2] = {0}:bv[2] + {0}:bv[2]"
	"sat p({3}:bv[2])"
	"overflow off"
	"p(x:bv[2]) := (x = {3}:bv[2] ? x : {0}:bv[2]) + {1}:bv[2] = {0}:bv[2] + {0}:bv[2]. sat {1}:bv[2] + {1}:bv[2] = {2}:bv[2]"
	"overflow on"
	"sat p({3}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|typed under" REQUIRES bv)
# B4. `reset` keeps what typing found about the definitions after it on
# its line
add_repl_test(function_elimination-reset_then_a_function_by_cases
	"reset. f(x:bv[2]) := (x = {3}:bv[2] ? x + {1}:bv[2] : x). overflow off. sat f({3}:bv[2]) = {0}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-reset_then_defs
	"reset. ${_g0}. defs"
	"    \\[1\\] g[(]x:bv\\[2\\][)] := [^\n]*# eliminated at its calls" FAIL_REGEX "${_noerr}" REQUIRES bv)
# B5. `defs` lists a definition one way, whatever the split: a predicate
# written before the rules it calls (stored as written, without the casts
# typing adds under `overflow off`), and a rule member written before the
# definition that makes its family eliminated (a rule)
add_repl_test(function_elimination-predicate_before_a_rule_family_lists_as_written
	"overflow off. p(x:bv[2]) := h[1](x) + {1}:bv[2] = {4}:bv[3]. h[0](x:bv[2]) := x. h[n](x:bv[2]) := h[n-1](x) | {1}:bv[2]. sat p({3}:bv[2]). defs"
	"%[0-9]+: T[\r\n].*    \\[1\\] p[(]x[)] := [(]h\\[1\\][(]x[)][+]" FAIL_REGEX "    \\[1\\] p[^\n]*bv\\[3\\][)] h|%[0-9]+: F|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_before_a_rule_family_lists_as_written_lines
	"%[0-9]+: T[\r\n].*    \\[1\\] p[(]x[)] := [(]h\\[1\\][(]x[)][+]"
	"overflow off"
	"p(x:bv[2]) := h[1](x) + {1}:bv[2] = {4}:bv[3]"
	"h[0](x:bv[2]) := x"
	"h[n](x:bv[2]) := h[n-1](x) | {1}:bv[2]"
	"sat p({3}:bv[2])"
	"defs"
	FAIL_REGEX "    \\[1\\] p[^\n]*bv\\[3\\][)] h|%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-rule_member_before_its_family_is_eliminated
	"g[0](x:bv[2]) := x. g[n](x:bv[2]) := (g[n-1](x) = {0}:bv[2] ? {3}:bv[2] : {0}:bv[2]). sat g[1]({0}:bv[2]) = {3}:bv[2]. defs"
	"%[0-9]+: T[\r\n].*    \\[1\\] g\\[0\\][(]x[)] := x[.][\r\n]" FAIL_REGEX "\\[1\\] g\\[0\\][^\n]*eliminated|%[0-9]+: F|${_noerr}" REQUIRES bv)
# a definition echoes one way too: a rule followed by a function by cases
# of the same head
add_repl_test(function_elimination-rule_then_function_by_cases_echo
	"g(x:bv[2]) := x | {1}:bv[2]. ${_g0}"
	"\\[1\\] g[(]x[)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.][\r\n]" FAIL_REGEX "\\[1\\] g[(]x:bv\\[2\\][)] := [(]x[|]|${_noerr}" REQUIRES bv)

# Fifth review of this round
# N1. A predicate written before the rule it calls keeps the mode of its
# definition (under `on` 3 + 1 wraps to 0), on one line and on lines,
# with no function eliminated into formulas in the session
add_multiline_repl_test(function_elimination-predicate_before_its_rule_callee_keeps_its_mode
	"%[0-9]+: T[\r\n]"
	"p(x:bv[2]) := h(x) + {1}:bv[2] = {0}:bv[2]"
	"h(x:bv[2]) := x | {3}:bv[2]"
	"overflow off"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|widths|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-predicate_before_its_rule_callee_keeps_its_mode_one_line
	"%[0-9]+: T[\r\n]"
	"p(x:bv[2]) := h(x) + {1}:bv[2] = {0}:bv[2]. h(x:bv[2]) := x | {3}:bv[2]"
	"overflow off"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|widths|${_noerr}" REQUIRES bv)
# N2. A member of an eliminated family written as a rule takes a constant
# argument (it reached the rule's typed body unparsed)
add_multiline_repl_test(function_elimination-rule_member_takes_a_constant_argument
	"%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]"
	"h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2])"
	"sat h[1]({0}:bv[2]) = {2}:bv[2]"
	"sat h[0]({0}:bv[2]) = {1}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|constant id is invalid|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-rule_member_takes_a_constant_argument_one_line
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2])"
	"sat h[1]({0}:bv[2]) = {2}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|constant id is invalid|${_noerr}" REQUIRES bv)
# N3. After `reset` on a line no definition written before it is in force
add_repl_test(function_elimination-call_after_reset_on_its_line
	"${_g0}. reset. sat g({0}:bv[2]) = {3}:bv[2]"
	"unresolved function or predicate symbol" FAIL_REGEX "%[0-9]+: T|produced no tree" REQUIRES bv)
add_multiline_repl_test(function_elimination-call_after_reset_on_its_line_lines
	"unresolved function or predicate symbol"
	"${_g0}"
	"reset. sat g({0}:bv[2]) = {3}:bv[2]"
	FAIL_REGEX "%[0-9]+: T|produced no tree" REQUIRES bv)
add_repl_test(function_elimination-definition_after_reset_on_its_line
	"${_g0}. reset. ${_g1}. sat g({0}:bv[2]) = {1}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# N4. A constant written without a type that calls an eliminated function is
# a tau constant, typed at its command when it is closed there
add_multiline_repl_test(function_elimination-untyped_constant_in_a_predicate_typed_at_its_command
	"%[0-9]+: T[\r\n]"
	"${_g1}"
	"p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {1}:bv[2] } = 1"
	"${_g0}"
	"sat p({0}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-untyped_constant_in_a_predicate_typed_at_its_command_one_line
	"${_g1}. p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {1}:bv[2] } = 1. ${_g0}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# N5. A rule text written before and after its family's eliminated
# definition is a rule at the first place and eliminated at the second, as
# on lines (its first echo, the answers and the listing alike)
add_repl_test(function_elimination-rule_text_before_and_after_its_family
	"g(x:bv[2]) := x | {1}:bv[2]. sat g({0}:bv[2]) = {1}:bv[2]. ${_g0}. sat g({0}:bv[2]) = {3}:bv[2]. g(x:bv[2]) := x | {1}:bv[2]. sat g({0}:bv[2]) = {1}:bv[2]. defs"
	"\\[1\\] g[(]x[)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.][\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n].*%[0-9]+: T[\r\n].*    \\[1\\] g[(]x:bv\\[2\\][)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.]  # eliminated"
	FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)

# Sixth review of this round
# An untyped constant whose callee is written later on its line is typed at
# its use, as on lines (it was refused on one line)
add_repl_test(function_elimination-untyped_constant_before_its_callee_on_its_line
	"p(x:bv[2]) := x = {0}:bv[2] && { g({0}:bv[2]) = {3}:bv[2] } = 1. ${_g0}. sat p({0}:bv[2])"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|closed|${_noerr}" REQUIRES bv)
# after `reset` on a line a tau constant sees nothing written before it
add_repl_test(function_elimination-constant_after_reset_on_its_line
	"${_g0}. reset. sat { g({0}:bv[2]) = {3}:bv[2] }:tau = 1"
	"must be closed" FAIL_REGEX "%[0-9]+: T" REQUIRES bv)
add_repl_test(function_elimination-untyped_constant_after_reset_on_its_line
	"${_g0}. reset. sat { g({0}:bv[2]) = {3}:bv[2] } = 1"
	"must be closed" FAIL_REGEX "%[0-9]+: T" REQUIRES bv)
# a definition after `reset` on its line is classified by what follows the
# reset only (a rule here, as on lines)
add_repl_test(function_elimination-definition_after_reset_is_classified_alone
	"${_g0}. reset. g(x:bv[2]) := x | {1}:bv[2]. sat g({0}:bv[2]) = {1}:bv[2]. defs"
	"\\[1\\] g[(]x[)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.][\r\n].*%[0-9]+: T[\r\n].*    \\[1\\] g[(]x[)] := [(]x[|]" FAIL_REGEX "\\[1\\] g[(]x:bv\\[2\\][)] := [(]x[|]|%[0-9]+: F" REQUIRES bv)
# a member written as a rule takes a constant argument through a predicate
# and through a constant
add_multiline_repl_test(function_elimination-rule_member_through_a_predicate
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]"
	"h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2])"
	"p(y:bv[2]) := h[1]({0}:bv[2]) = y"
	"sat p({2}:bv[2])"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|constant id is invalid|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-rule_member_through_a_constant
	"%[0-9]+: T[\r\n]"
	"overflow off. h[0](x:bv[2]) := x | {1}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2]). sat { h[1]({0}:bv[2]) = {2}:bv[2] }:tau = 1"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|constant id is invalid|${_noerr}" REQUIRES bv)
# the places of a text eliminated at only some of them belong to its line
add_multiline_repl_test(function_elimination-places_of_one_line_end_there
	"%[0-9]+: T[\r\n]"
	"g(x:bv[2]) := x + {1}:bv[2]. ${_g0}. g(x:bv[2]) := x + {1}:bv[2]"
	"overflow off"
	"g(x:bv[2]) := x + {1}:bv[2]"
	"sat g({3}:bv[2]) = {4}:bv[3]"
	FAIL_REGEX "%[0-9]+: F|Incompatible|cannot do arithmetic|${_noerr}" REQUIRES bv)
# a call whose definition in force is a rule keeps its text in a history
# entry, on one line as on lines
add_repl_test(function_elimination-call_of_a_rule_member_keeps_its_text
	"g(x:bv[2]) := x | {1}:bv[2]. g({0}:bv[2]) = {1}:bv[2]. ${_g0}"
	"%1: g[(][{] 0 [}]:bv\\[2\\][)] = [{] 1 [}]:bv\\[2\\]" FAIL_REGEX "%1: [{] 0|${_noerr}" REQUIRES bv)
# a predicate that holds a tau constant keeps its mode, and lists without
# the untyped mark
add_multiline_repl_test(function_elimination-predicate_with_a_constant_keeps_its_mode
	"%[0-9]+: T[\r\n].*    \\[2\\] p[(]x[)] := [(]g[(]x[)][+][{] 1 [}]:bv\\[2\\] = [{] 4 [}]:bv\\[3\\] && [{] T [}]:tau = 1[)][.]"
	"overflow off"
	"g(x:bv[2]) := x | {0}:bv[2]"
	"p(x:bv[2]) := g(x) + {1}:bv[2] = {4}:bv[3] && { T }:tau = 1"
	"overflow on"
	"sat p({3}:bv[2])"
	"defs"
	FAIL_REGEX "%[0-9]+: F|untyped:|widths|${_noerr}" REQUIRES bv)
# and so does one with a quantifier (its stored text numbers the quantifier)
add_multiline_repl_test(function_elimination-predicate_with_a_quantifier_lists_as_written
	"%[0-9]+: T[\r\n].*%[0-9]+: F[\r\n].*    \\[2\\] p[(]x[)] := [(]ex "
	"${_g0}"
	"p(x:bv[2]) := ex y:bv[2] (y = {0}:bv[2] && g(y) = x)"
	"sat p({3}:bv[2])"
	"${_g1}"
	"sat p({3}:bv[2])"
	"defs"
	FAIL_REGEX "untyped:|${_noerr}" REQUIRES bv)

# Seventh review of this round
# A. A rule member's call as the argument of a call that is eliminated is
# replaced with it (h[0](0) = 1, h[1](1) = 2)
add_multiline_repl_test(function_elimination-rule_member_call_as_an_argument
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]"
	"h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2])"
	"sat h[1](h[0]({0}:bv[2])) = {2}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|not supported|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-rule_member_call_as_an_argument_one_line
	"%[0-9]+: T[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2]). sat h[1](h[0]({0}:bv[2])) = {2}:bv[2]"
	FAIL_REGEX "%[0-9]+: F|not supported|${_noerr}" REQUIRES bv)
# B. One text written before and after a `reset` on its line: after the
# reset it is a rule again (the family's eliminated definition came before)
add_repl_test(function_elimination-text_before_and_after_reset
	"g(x:bv[2]) := x | {1}:bv[2]. ${_g0}. reset. g(x:bv[2]) := x | {1}:bv[2]. sat g({0}:bv[2]) = {1}:bv[2]. defs"
	"Session reset.*\\[1\\] g[(]x[)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.][\r\n].*%[0-9]+: T[\r\n].*    \\[1\\] g[(]x[)] := [(]x[|]"
	FAIL_REGEX "\\[1\\] g[(]x:bv\\[2\\][)] := [(]x[|]|%[0-9]+: F" REQUIRES bv)

# Eighth review of this round: a call is a call of a function eliminated
# into formulas only where an eliminated definition of its function is in
# force, as on separate lines
# 1. a rule member's call as the argument of a function defined later on
# the line is kept, and so the history entry is the same (\\0451 is %1)
add_multiline_repl_test(function_elimination-argument_of_a_later_function_is_kept
	"%[0-9]+: k[(]h\\[0\\][(][{] 0 [}]:bv\\[2\\][)][)] = [{] 2 [}]:bv\\[3\\].*%[0-9]+: F[\r\n]"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2]). k(h[0]({0}:bv[2])) = {2}:bv[3]. k(x:bv[2]) := x + {1}:bv[2]. h[0](x:bv[2]) := x | {2}:bv[2]. sat \\0451"
	FAIL_REGEX "%[0-9]+: T|: k[(][{]|${_noerr}" REQUIRES bv)
# 2. one text after a reset, then the definition that eliminates its family,
# then the text again: a rule, then eliminated, as on lines
add_repl_test(function_elimination-text_after_reset_then_its_family
	"${_g0}. reset. g(x:bv[2]) := x | {1}:bv[2]. ${_g0}. g(x:bv[2]) := x | {1}:bv[2]. sat g({0}:bv[2]) = {1}:bv[2]"
	"Session reset[^%]*\\[1\\] g[(]x[)] := [(]x[|][{] 1 [}]:bv\\[2\\][)][.][\r\n]" FAIL_REGEX "%[0-9]+: F|${_noerr}" REQUIRES bv)
# 3. a call of a function whose family is eliminated only later on the line
# is kept in a history entry (\\0451 is %1; g at 0 is 3 at the sat: F)
add_multiline_repl_test(function_elimination-call_before_its_family_is_eliminated_is_kept
	"%[0-9]+: F[\r\n]"
	"k(x:bv[2]) := (x = {1}:bv[2] ? {2}:bv[2] : {0}:bv[2]). g(x:bv[2]) := x | {1}:bv[2]. k(g({0}:bv[2])) = {2}:bv[2]. ${_g0}. sat \\0451"
	FAIL_REGEX "%[0-9]+: T|${_noerr}" REQUIRES bv)
# 4. a call of an indexed family before its eliminated definition on the
# line is unresolved, and the rest of the line runs
# (the message is on stderr, the answer on stdout: either may come first)
add_multiline_repl_test(function_elimination-indexed_call_before_its_family_is_eliminated
	"unresolved function or predicate symbol.*%[0-9]+: T[\r\n]|%[0-9]+: T[\r\n].*unresolved function or predicate symbol"
	"overflow off"
	"h[0](x:bv[2]) := x | {1}:bv[2]. sat h[1]({0}:bv[2]) = {2}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2]). sat h[1]({0}:bv[2]) = {2}:bv[2]"
	FAIL_REGEX "cannot be unrolled|produced no tree|%[0-9]+: F" REQUIRES bv)

# Ninth review of this round
# 1. A member of an eliminated family written as a rule is checked with the
# definitions in force where it is eliminated, not with one written later
# on its line or before a `reset` (as on lines: T)
add_repl_test(function_elimination-member_checked_with_what_is_in_force
	"${_g0}. g(x:bv[2]) := f(x) | {1}:bv[2]. f(x:bv[3]) := (x = {1}:bv[3] ? {2}:bv[3] : x). sat {1}:bv[2] = {1}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "has no type|Incompatible|${_noerr}" REQUIRES bv)
add_multiline_repl_test(function_elimination-member_checked_after_a_reset
	"%[0-9]+: T[\r\n]"
	"f(x:bv[3]) := (x = {1}:bv[3] ? {2}:bv[3] : x)"
	"reset. ${_g0}. g(x:bv[2]) := f(x) | {1}:bv[2]. sat {1}:bv[2] = {1}:bv[2]"
	FAIL_REGEX "has no type|Incompatible|${_noerr}" REQUIRES bv)
add_repl_test(function_elimination-member_warned_with_what_is_in_force
	"${_g0}. g(x:bv[2]) := f(x) | {1}:bv[2]. f(x:bv[2]) := (x = {1}:bv[2] && {2}:bv[2]). sat {1}:bv[2] = {1}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "g has no value|${_noerr}" REQUIRES bv)
# a rule member's check for its result type prints nothing
add_repl_test(function_elimination-rule_member_checked_quietly
	"f(x:bv[3]) := (x = {1}:bv[3] ? {2}:bv[3] : x). reset. g(x:bv[2]) := f(x) | {1}:bv[2]. ${_g0}. sat g({1}:bv[2]) = {1}:bv[2]"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "rror|produced no tree" REQUIRES bv)
# 2. a call of an eliminated family at an offset no definition written
# before it covers is unresolved, and the rest of the line runs
add_repl_test(function_elimination-offset_before_its_definition
	"overflow off. h[0](x:bv[2]) := (bv[2]) (x + {1}:bv[2]). sat h[1]({0}:bv[2]) = {2}:bv[2]. h[n](x:bv[2]) := (bv[2]) (h[n-1](x) + {1}:bv[2]). sat h[1]({0}:bv[2]) = {2}:bv[2]"
	"unresolved function or predicate symbol.*%[0-9]+: T[\r\n]|%[0-9]+: T[\r\n].*unresolved function or predicate symbol"
	FAIL_REGEX "cannot be unrolled|produced no tree|%[0-9]+: F" REQUIRES bv)
