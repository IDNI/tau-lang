#
# No input ends a run. A row of a file that is no value is refused, and an
# update that is not decided is, and the run goes on: its inputs can come from
# many, and one of them must not stop it for the others.
#

include(add_repl_test)

set(_stopped "Execution stopped|Assertion|Aborted|terminate")

# A command that is no formula, one that gives o9 another type, and a blank
# row count as 0. The rows of i2 stay with their steps, and the command
# at step 3 is applied.
add_raw_repl_test(refused_inputs-a_bad_command_is_no_command
	"printf 'always o3[t]:bv[1] = (.\\nalways o9[t]:sbf = 1.\\n\\nalways o3[t]:bv[1] = 1.\\nF.\\n' > ref_1.in; printf '5\\n6\\n7\\n8\\n9\\n' > ref_2.in; printf 'i1 : tau := in file(\"ref_1.in\").\\ni2 : bv[8] := in file(\"ref_2.in\").\\nalways (u[t] = i1[t] && o9[t]:bv[1] = 0) && always o2[t]:bv[8] = i2[t]:bv[8].\\n' > ref_1.tau; ${TAU_RUN} ref_1.tau; r=$?; rm -f ref_1.in ref_2.in ref_1.tau; echo rc=$r"
	"o2\\[0\\] := 5[^~]*o2\\[1\\] := 6[^~]*o2\\[2\\] := 7[^~]*o2\\[3\\] := 8[^~]*o2\\[4\\] := 9[^~]*o3\\[4\\] := 1[^~]*rc=0"
	FAIL_REGEX "${_stopped}" REQUIRES hostfs bv)
# The same files in the REPL.
add_raw_repl_test(refused_inputs-a_bad_command_in_the_repl
	"printf 'always o3[t]:bv[1] = (.\\nalways o3[t]:bv[1] = 1.\\nF.\\n' > ref_3.in; printf 'i1 : tau := in file(\"ref_3.in\").\\nrun 3 steps always (u[t] = i1[t] && o9[t]:bv[1] = 0)\\nq\\n' | ${TAU_RUN} -X; rm -f ref_3.in"
	"o9\\[0\\] := 0[^~]*o3\\[2\\] := 1" FAIL_REGEX "${_stopped}" REQUIRES hostfs bv)
# A bad number is not read as another one: the rows of its step are skipped in
# both files, so 6 and 16 are not used, nor 6 with 17.
add_raw_repl_test(refused_inputs-a_bad_number_skips_the_rows_of_its_step
	"printf '5\\n6x(\\n7\\n' > ref_4.in; printf '15\\n16\\n17\\n' > ref_5.in; printf 'i1 : bv[8] := in file(\"ref_4.in\").\\ni2 : bv[8] := in file(\"ref_5.in\").\\nalways (o1[t]:bv[8] = i1[t]:bv[8] && o2[t]:bv[8] = i2[t]:bv[8]).\\n' > ref_4.tau; ${TAU_RUN} ref_4.tau; r=$?; rm -f ref_4.in ref_5.in ref_4.tau; echo rc=$r"
	"o1\\[0\\] := 5[^~]*o2\\[0\\] := 15[^~]*o1\\[1\\] := 7[^~]*o2\\[1\\] := 17[^~]*rc=0"
	FAIL_REGEX "${_stopped}|o2\\[[0-9]\\] := 16|o1\\[2\\] := " REQUIRES hostfs bv)
# A console of a run from a file asks again, as the REPL does, and does not
# ask for the value it has.
add_raw_repl_test(refused_inputs-the_console_of_a_file_asks_again
	"printf 'always (o1[t]:bv[8] = i1[t]:bv[8] && o2[t]:bv[8] = i2[t]:bv[8]).\\n' > ref_6.tau; printf '5\\n6x(\\n7\\n' | ${TAU_RUN} ref_6.tau; rm -f ref_6.tau"
	"o1\\[0\\] := 5[^~]*o2\\[0\\] := 7" FAIL_REGEX "${_stopped}" REQUIRES hostfs bv)

# An update that is a union and reads the step before it: the values the run
# played, as in an update that is one specification. It stopped the run.
add_multiline_repl_test(refused_inputs-a_union_reads_the_steps_before_it
	"Updated specification.*(o2|o3)\\[2\\] := 1.*o1\\[3\\] := 1"
	STDIN "run 4 steps G(u[t] = (i1[t] | i2[t])) && G(o1[t]:bv[1] = 1)\\nF\\nF\\nalways o2[t]:bv[1] = o1[-1]:bv[1]\\nalways o3[t]:bv[1] = o1[-1]:bv[1]\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "before step 0|Error|${_stopped}" REQUIRES ltlsynt bv)
# One that reads a step the run does not have is refused.
add_multiline_repl_test(refused_inputs-a_union_that_reads_no_step_is_refused
	"no update was performed.*o1\\[3\\] := 1"
	STDIN "run 4 steps G(u[t] = (i1[t] | i2[t])) && G(o1[t]:bv[1] = 1)\\nalways o2[t]:bv[1] = o1[-7]:bv[1]\\nalways o3[t]:bv[1] = o1[-7]:bv[1]\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Updated specification|${_stopped}" REQUIRES ltlsynt bv)
# An update that does not compile, a union of statements that read a step
# before the first one of each, is refused, and the run goes on.
add_multiline_repl_test(refused_inputs-an_update_that_does_not_compile
	"u\\[0\\].*o1\\[3\\] := 1"
	STDIN "run 4 steps G(u[t] = (i1[t] | i2[t])) && G(o1[t]:bv[1] = 1)\\nalways o2[t]:bv[1] = o2[t-1]:bv[1]\\nalways o3[t]:bv[1] = o3[t-1]:bv[1]\\nF\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "${_stopped}" REQUIRES ltlsynt bv)

# Nobody ends a run for the others with an update that Tau cannot decide. This
# union beside a rule that looks back was not decided and stopped the run at
# the step it came with. Refused, with the reason, or decided, the run goes on,
# and o1 is 1 at every step: i2 is, and both operands ask nothing else.
add_multiline_repl_test(refused_inputs-an_undecided_union_ends_no_run
	"o1\\[1\\] := 1\n.*Execution step: 5.*o1\\[5\\] := 1"
	STDIN "run 6 steps G(u[t] = i1[t]) && G([t > 0] -> o1[t]:bv[1] = i2[t-1]:bv[1])\\nF\\n1\\n{ G(o1[t]:bv[1] = 1) }:tau | { G([t = 0] -> o1[t]:bv[1] = 1) }:tau\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nF\\n1\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[1-5]\\] := 0|Assertion|Aborted"
	REQUIRES ltlsynt bv)

# An update that takes too long holds nobody up: a product of two streams of 40
# bits that is to equal a square and 7 more for every input. With
# update-time-limit it is refused after that time, and under a time-limit when
# half of what is left of it is gone; the run goes on and takes the next
# update. The first stood still for ever, and the second ended the run.
set(_hard "always (o2[t]:bv[40] * o3[t]:bv[40] = i3[t]:bv[40] * i3[t]:bv[40] + {7}:bv[40] && o2[t]:bv[40] > {1}:bv[40] && o3[t]:bv[40] > {1}:bv[40])")
foreach(_limit "update-time-limit 2" "time-limit 30")
	string(REGEX REPLACE " .*" "" _name "${_limit}")
	string(REPLACE "-" "_" _name "${_name}")
	add_multiline_repl_test(refused_inputs-a_hard_update_under_${_name}
		"the update was not decided and is refused.*Execution step: 3.*o4\\[4\\] := 1"
		STDIN "set ${_limit}\\nrun 5 steps G(u[t] = i1[t]) && G(o1[t]:bv[1] = 1)\\nF\\n${_hard}\\nF\\nG(o4[t]:bv[1] = 1)\\nF\\nq\\nq\\n"
		FAIL_REGEX "o1\\[[0-9]\\] := 0|${_stopped}" TIMEOUT 120 REQUIRES bv)
endforeach()
