#
# `valid` of a formula with rules that read ahead. `always o1[t+1] = 0` says
# nothing of o1[0]. Two rules that give it in both cases of what they read at `t`
# say the same together: joined, no read at `t` is left in them, and `valid`
# asked them one step too early.
#

include(add_repl_test)

function(valid_read_ahead name verdict formula)
	set(_other T)
	if(verdict STREQUAL "T")
		set(_other F)
	endif()
	add_repl_test(valid_read_ahead-${name} "valid ${formula}"
		"%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "%1: ${_other}[\r\n]|UNKNOWN|rror|ssert|Segmentation|Aborted"
		REQUIRES ltlsynt ${ARGN})
endfunction()

# the same with the whole line given
function(valid_read_ahead_line name verdict line)
	set(_other T)
	if(verdict STREQUAL "T")
		set(_other F)
	endif()
	add_repl_test(valid_read_ahead-${name} "${line}" "%1: ${verdict}[\r\n]"
		NO_TRACE FAIL_REGEX "%1: ${_other}[\r\n]|UNKNOWN|rror|ssert|Segmentation|Aborted"
		REQUIRES ltlsynt bv)
endfunction()

foreach(_t bv sbf)
	set(_y ":${_t}")
	if(_t STREQUAL "bv")
		set(_y ":bv[1]")
	endif()
	set(_all "(always o1[t+1]${_y} = 0)")
	set(_on "(always (i1[t]${_y} = 1 -> o1[t+1]${_y} = 0))")
	set(_off "(always (i1[t]${_y} != 1 -> o1[t+1]${_y} = 0))")
	set(_first "(o1[0]${_y} = 0)")

	# What the two rules do not say.
	valid_read_ahead(both_cases_first_step-${_t} F
		"${_on} && ${_off} -> ${_first}" ${_t})
	valid_read_ahead(both_cases_every_step-${_t} F
		"${_on} && ${_off} -> (always o1[t]${_y} = 0)" ${_t})
	valid_read_ahead(both_cases_in_one_always-${_t} F
		"(always ((i1[t]${_y} = 1 -> o1[t+1]${_y} = 0) && (i1[t]${_y} != 1 -> o1[t+1]${_y} = 0))) -> ${_first}" ${_t})
	valid_read_ahead(both_cases_refuted-${_t} F
		"!(${_on} && ${_off} && o1[0]${_y} = 1)" ${_t})
	valid_read_ahead(both_cases_of_an_output-${_t} F
		"(always (o2[t]${_y} = 1 -> o1[t+1]${_y} = 0)) && (always (o2[t]${_y} != 1 -> o1[t+1]${_y} = 0)) -> ${_first}" ${_t})
	valid_read_ahead(two_steps_ahead-${_t} F
		"(always (i1[t]${_y} = 1 -> o1[t+2]${_y} = 0)) && (always (i1[t]${_y} != 1 -> o1[t+2]${_y} = 0)) -> (o1[1]${_y} = 0)" ${_t})
	valid_read_ahead(three_rules-${_t} F
		"${_on} && (always (i1[t]${_y} != 1 && i2[t]${_y} = 1 -> o1[t+1]${_y} = 0)) && (always (i1[t]${_y} != 1 && i2[t]${_y} != 1 -> o1[t+1]${_y} = 0)) -> ${_first}" ${_t})
	valid_read_ahead(beside_a_rule_that_looks_back-${_t} F
		"${_on} && ${_off} && (always ([t > 0] -> o3[t]${_y} = o3[t-1]${_y})) -> ${_first}" ${_t})
	valid_read_ahead(cases_that_leave_one_out-${_t} F
		"${_on} && (always (i2[t]${_y} = 0 -> o1[t+1]${_y} = 0)) -> (o1[1]${_y} = 0)" ${_t})
	# One rule whose read at `t` goes when it is simplified: it says o1[t+1] = 0.
	valid_read_ahead(one_rule_that_folds-${_t} F
		"(o1[0]${_y} = 1) -> !(always (o1[t+1]${_y} ^ o1[t]${_y}) = o1[t]${_y})" ${_t})
	valid_read_ahead(one_goal_that_folds-${_t} F
		"(o1[0]${_y} = 1) -> (sometimes (o1[t+1]${_y} ^ o1[t]${_y}) != o1[t]${_y})" ${_t})

	# What they say.
	valid_read_ahead(both_cases_second_step-${_t} T
		"${_on} && ${_off} -> (o1[1]${_y} = 0)" ${_t})
	valid_read_ahead(both_cases_imply_the_rule-${_t} T
		"${_on} && ${_off} -> ${_all}" ${_t})
	valid_read_ahead(rule_implies_both_cases-${_t} T
		"${_all} -> (${_on} && ${_off})" ${_t})
	valid_read_ahead(rule_equals_both_cases-${_t} T
		"${_all} <-> (${_on} && ${_off})" ${_t})
	valid_read_ahead(no_implication_written-${_t} T
		"(sometimes o1[t+1]${_y} != 0) || (${_on} && ${_off})" ${_t})
	valid_read_ahead(two_steps_ahead_implied-${_t} T
		"(always o1[t+2]${_y} = 0) -> ((always (i1[t]${_y} = 1 -> o1[t+2]${_y} = 0)) && (always (i1[t]${_y} != 1 -> o1[t+2]${_y} = 0)))" ${_t})
	valid_read_ahead(three_rules_implied-${_t} T
		"${_all} -> (${_on} && (always (i1[t]${_y} != 1 && i2[t]${_y} = 1 -> o1[t+1]${_y} = 0)) && (always (i1[t]${_y} != 1 && i2[t]${_y} != 1 -> o1[t+1]${_y} = 0)))" ${_t})
endforeach()

# valid decides the negation of its formula, where an until that is not negated
# stands under one: it says nothing of o1[0], and a trace with 1, 1 breaks it.
valid_read_ahead(until_right_of_implication F
	"(o1[0]:bv[1] = 1) -> (((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)) || o2[0]:bv[1] = 1)" bv)
valid_read_ahead(until_that_is_no_release F
	"((o1[t+1]:bv[1] = 0) until (o2[t+1]:bv[1] = 1)) || (o2[0]:bv[1] = 0)" bv)
# The same formula under another command of the line, or alone on it, is read as
# that command reads it, and valid as alone.
function(valid_read_ahead_twice name regex wrong line)
	add_repl_test(valid_read_ahead-${name} "${line}" "${regex}" NO_TRACE
		FAIL_REGEX "${wrong}|UNKNOWN|rror|ssert|Segmentation|Aborted"
		REQUIRES ltlsynt bv)
endfunction()
set(_until_x "(o1[0]:bv[1] = 1) -> (((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)) || o2[0]:bv[1] = 1)")
set(_release_x "((o1[t+1]:bv[1] != 0) release (o1[t+1]:bv[1] != 1)) && o1[0]:bv[1] = 1")
valid_read_ahead_twice(before_sat "%1: F[\r\n].*%2: T[\r\n]" "%1: T|%2: F"
	"valid ${_until_x}. sat ${_until_x}")
valid_read_ahead_twice(after_sat "%1: T[\r\n].*%2: F[\r\n]" "%1: F|%2: T"
	"sat ${_until_x}. valid ${_until_x}")
valid_read_ahead_twice(after_the_formula "%2: F[\r\n]" "%2: T"
	"${_until_x}. valid ${_until_x}")
valid_read_ahead_twice(before_sat_of_a_release "%1: F[\r\n].*%2: T[\r\n]" "%1: T|%2: F"
	"valid ${_release_x}. sat ${_release_x}")
valid_read_ahead(until_or_its_negation T
	"((o1[t+1]:bv[1] = 0) until (o2[t+1]:bv[1] = 1)) || ((o1[t+1]:bv[1] != 0) release (o2[t+1]:bv[1] != 1))" bv)
valid_read_ahead(until_reaches_its_goal T
	"((o1[t+1]:bv[1] = 0) until (o2[t+1]:bv[1] = 1)) -> (sometimes o2[t+1]:bv[1] = 1)" bv)

# The same through a definition, and for a formula the history holds.
valid_read_ahead_line(until_in_a_definition F
	"p() := ((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)). valid (o1[0]:bv[1] = 1) -> (p() || o2[0]:bv[1] = 1)")
valid_read_ahead_line(negated_until_in_a_definition T
	"p() := ((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)). sat !(p() || o2[0]:bv[1] = 1) && o1[0]:bv[1] = 1")
valid_read_ahead_line(rule_that_folds_in_a_definition F
	"r() := always (o1[t+1]:bv[1] ^ o1[t]:bv[1]) = o1[t]:bv[1]. valid (o1[0]:bv[1] = 1) -> !r()")
valid_read_ahead_line(rule_in_a_definition_reaches_step_one T
	"r() := always (o1[t+1]:bv[1] ^ o1[t]:bv[1]) = o1[t]:bv[1]. valid r() -> (o1[1]:bv[1] = 0)")
add_multiline_repl_test(valid_read_ahead-of_the_history "%2: F[\r\n]"
	STDIN "(o1[0]:bv[1] = 1) -> (((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)) || o2[0]:bv[1] = 1)\nvalid %1\nq\n"
	FAIL_REGEX "%2: T|UNKNOWN|rror|ssert|Segmentation|Aborted" REQUIRES ltlsynt bv)
