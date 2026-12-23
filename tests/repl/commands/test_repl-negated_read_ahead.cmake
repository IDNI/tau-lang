#
# A rule that reads ahead under a negation. `!(always o1[t+1] = 0)` asks for a
# step from 1 on at which o1 is not 0: o1[0] = 1 does not pay it. The rule is
# read one step later, and a run lost the sign that it starts at step 1 where
# its body folds, or where two bodies joined do, and took o1[0] = 1 for that step.
#

include(add_repl_test)

set(_folds "(always (o1[t+1]:bv[1] ^ o1[t]:bv[1]) = o1[t]:bv[1])")
set(_cases "((always (o3[t]:bv[1] = 1 -> o1[t+1]:bv[1] = 0)) && (always (o3[t]:bv[1] != 1 -> o1[t+1]:bv[1] = 0)))")
set(_wrong "unsat|unrealizable|UNKNOWN|rror|ssert|Segmentation|Aborted")

# the run plays a 1 at a step from 1 on
function(negated_read_ahead_run name spec)
	add_repl_test(negated_read_ahead-${name} "run 8 steps ${spec}"
		"o1\\[0\\] := 1.*o1\\[[1-7]\\] := 1" NO_TRACE
		FAIL_REGEX "${_wrong}" REQUIRES ltlsynt bv)
endfunction()
negated_read_ahead_run(run_one_rule "!${_folds} && o1[0]:bv[1] = 1")
negated_read_ahead_run(run_two_rules "!${_cases} && o1[0]:bv[1] = 1")
negated_read_ahead_run(run_left_of_implication
	"(${_folds} -> o2[0]:bv[1] = 1) && o1[0]:bv[1] = 1 && o2[0]:bv[1] = 0")
negated_read_ahead_run(run_right_of_implication
	"(o2[0]:bv[1] = 1 -> !${_folds}) && o1[0]:bv[1] = 1 && o2[0]:bv[1] = 1")
negated_read_ahead_run(run_plain_rule
	"!(always o1[t+1]:bv[1] = 0) && o1[0]:bv[1] = 1")

function(negated_read_ahead name verdict cmd)
	set(_other T)
	if(verdict STREQUAL "T")
		set(_other F)
	endif()
	add_repl_test(negated_read_ahead-${name} "${cmd}" "%1: ${verdict}[\r\n]"
		NO_TRACE FAIL_REGEX "%1: ${_other}[\r\n]|UNKNOWN|rror|ssert|Segmentation|Aborted"
		REQUIRES ltlsynt bv)
endfunction()
# A negated sometimes is an always statement, also over a temporal body: it says
# nothing of o1[0].
negated_read_ahead(sometimes_over_goal T
	"realizable !(sometimes (o1[t+1]:bv[1] = 1 && (always (sometimes o2[t+1]:bv[1] = 1)))) && o1[0]:bv[1] = 1 && (always (sometimes o2[t]:bv[1] = 1))")
negated_read_ahead(sometimes_over_always T
	"realizable !(sometimes (o1[t+1]:bv[1] = 1 && (always o3[t+1]:bv[1] = 1))) && o1[0]:bv[1] = 1 && (always o3[t]:bv[1] = 1)")
negated_read_ahead(always_left_of_implication F
	"realizable ((always (o1[t+1]:bv[1] = 1 || (sometimes o3[t+1]:bv[1] = 1))) -> o2[0]:bv[1] = 1) && o2[0]:bv[1] = 0 && o1[0]:bv[1] = 0 && (always o1[t+1]:bv[1] = 1) && (always o3[t]:bv[1] = 0)")
negated_read_ahead(not_paid_later F
	"realizable !${_folds} && o1[0]:bv[1] = 1 && (always ([t > 0] -> o1[t]:bv[1] = 0))")
negated_read_ahead(two_rules_not_paid_later F
	"realizable !${_cases} && o1[0]:bv[1] = 1 && (always ([t > 0] -> o1[t]:bv[1] = 0))")
# The same with until, release and weak until, which are read later as a whole:
# `!((o3[t+1] = 1) until (o2[t+1] = 1))` says nothing of o2[0] and o3[0].
negated_read_ahead(until_alone T
	"realizable !((o3[t+1]:bv[1] = 1) until (o2[t+1]:bv[1] = 1)) && o2[0]:bv[1] = 1")
negated_read_ahead(until_left_of_implication T
	"realizable (((o3[t+1]:bv[1] = 1) until (o2[t+1]:bv[1] = 1)) -> (o1[0]:bv[1] = 1)) && o2[0]:bv[1] = 1 && o1[0]:bv[1] = 0")
negated_read_ahead(until_under_and F
	"realizable !(((o3[t+1]:bv[1] = 1) until (o2[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0) && o1[0]:bv[1] = 0 && o2[1]:bv[1] = 1 && o2[0]:bv[1] = 0 && o3[0]:bv[1] = 0")
negated_read_ahead(until_under_or T
	"sat !(((o1[t+1]:bv[1] = 0) until (o1[t+1]:bv[1] = 1)) || o2[0]:bv[1] = 1) && o1[0]:bv[1] = 1")
negated_read_ahead(two_untils_under_and T
	"realizable !(((o3[t+1]:bv[1] = 1) until (o2[t+1]:bv[1] = 1)) && ((o3[t+1]:bv[1] = 1) until (o1[t+1]:bv[1] = 1))) && o2[0]:bv[1] = 1 && o1[0]:bv[1] = 1")
negated_read_ahead(release_under_and T
	"realizable !(((o3[t+1]:bv[1] = 1) release (o2[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0) && o1[0]:bv[1] = 0 && o2[0]:bv[1] = 1 && o2[1]:bv[1] = 0")
negated_read_ahead(weak_until_under_and T
	"realizable !(((o3[t+1]:bv[1] = 1) weak_until (o2[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0) && o1[0]:bv[1] = 0 && o2[0]:bv[1] = 1 && o3[0]:bv[1] = 1")
negated_read_ahead(weak_until_not_refuted_early F
	"realizable !(((o3[t+1]:bv[1] = 1) weak_until (o2[t+1]:bv[1] = 1)) && o1[0]:bv[1] = 0) && o1[0]:bv[1] = 0 && o2[1]:bv[1] = 1 && o2[0]:bv[1] = 0 && o3[0]:bv[1] = 0")
# The same through a definition, which is put in place after the line is read.
add_repl_test(negated_read_ahead-run_of_a_definition
	"r() := ${_folds}. run 8 steps !r() && o1[0]:bv[1] = 1"
	"o1\\[0\\] := 1.*o1\\[[1-7]\\] := 1" NO_TRACE
	FAIL_REGEX "${_wrong}" REQUIRES ltlsynt bv)
