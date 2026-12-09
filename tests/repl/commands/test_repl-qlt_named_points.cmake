include(add_repl_test)

#
# A named point `{c}:qlt` is the constant `<:c>:qlt`: a constant symbol whose
# value belongs to the model, one constant however it is written. solve gives
# it a value with the variables, and sat and valid decide a formula over it as
# over `<:c>:qlt` (sat: some value of c serves; valid: every value does).
# The cases of --min and --max are with the other qlt extremes in
# test_repl-ba_constants_cmd.cmake.
#
# On the tip before, solve answered "UNKNOWN: solve does not solve for named
# points yet", and sat and valid answered "UNKNOWN: normalization could not
# decide" a comparison that holds for some values of c only. Each case below
# but the last fails there.
#
# The cases use at most two names: past qlt-cells-max-params (2 by default)
# a decision can still stop at that cap.
#

set(_named_fail "UNKNOWN|Error|Assertion|Segmentation")

# solve: a solution for every value of c, and the model gives c one.
add_repl_test(qlt_named-solve_above_a_name
	"solve x:qlt > {c}:qlt"
	"solution: \\{[\r\n]+[ \t]*(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 0 \\}:qlt|<:c>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "${_named_fail}|no solution" REQUIRES qlt)
# c below 0, and x = c above 1: no value of c serves.
add_repl_test(qlt_named-solve_no_value
	"solve x:qlt = {c}:qlt && {c}:qlt < {0}:qlt && x > {1}:qlt"
	"no solution[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}|:=" REQUIRES qlt)
# One constant however it is written.
add_repl_test(qlt_named-solve_one_constant_two_spellings
	"solve x:qlt = {c}:qlt && <:c>:qlt = {2}:qlt"
	"solution: \\{[\r\n]+[ \t]*(x := \\{ 2 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 2 \\}:qlt|<:c>:qlt := \\{ 2 \\}:qlt[\r\n]+[ \t]*x := \\{ 2 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "${_named_fail}|no solution" REQUIRES qlt)
add_repl_test(qlt_named-solve_one_constant_no_other_value
	"solve x:qlt = {c}:qlt && x != <:c>:qlt"
	"no solution[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}|:=" REQUIRES qlt)

# sat and valid: sat asks for some value of c, valid for every value.
add_repl_test(qlt_named-sat_some_value
	"sat {c}:qlt < {0}:qlt" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-valid_not_every_value
	"valid {c}:qlt < {0}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-sat_two_names_in_order
	"sat {c}:qlt < {d}:qlt" "%1[^%]*: T[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-valid_two_names_in_order
	"valid {c}:qlt < {d}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)
add_repl_test(qlt_named-sat_one_constant_two_spellings
	"sat {c}:qlt < {0}:qlt && <:c>:qlt > {0}:qlt" "%1[^%]*: F[\r\n]"
	NO_TRACE FAIL_REGEX "${_named_fail}" REQUIRES qlt)

# A name the syntax of `<...>` does not take (`_x`) prints as the named
# point, so a history entry over it reads back as the same constant
# (`<:_x>:qlt` would not read back). The tip before passes it too: there
# `{_x}:qlt` printed as itself.
add_repl_test(qlt_named-history_round_trip_underscore
	"n {_x}:qlt = y:qlt. n %1 && y != {_x}:qlt" "%2: F"
	NO_TRACE REQUIRES qlt)
