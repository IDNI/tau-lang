include(add_repl_test)

#
# The demos of docs/tutorial.md answer what the tutorial says, in its order.
#

# tutorial_demo_test(<demo> <regex>...): plays the demo as test_repl-demos.cmake
# does; the regexes match its output one after the other.
function(tutorial_demo_test demo)
	string(JOIN ".*" _regex ${ARGN})
	add_raw_repl_test(tutorial-${demo}
		"\"${CMAKE_CURRENT_SOURCE_DIR}/../run_demo.sh\" ${TAU_RUN} \"${CMAKE_SOURCE_DIR}/demos/demo_${demo}.tau\" --error-quits"
		"${_regex}.*DEMO-END" TIMEOUT 120 REQUIRES bv hostfs)
endfunction()

set(_T ": T[\r\n]")
set(_F ": F[\r\n]")

# Ana, Ben, both, Ana's second rule with Ben, the two claims, the missing rule,
# the claim that the rules now decide every case; then the run, where only a press with the window closed heats.
tutorial_demo_test(0.1-rules_of_two_people
	"${_T}" "${_T}" "${_F}" "${_T}" "${_T}" "${_F}" "${_T}" "${_T}"
	"heat\\[0\\] *:= 1" "heat\\[1\\] *:= 0" "heat\\[2\\] *:= 0" "heat\\[3\\] *:= 1")

# The press of step 0 waits for two steps with the window open and is answered
# at step 2; the promise needs the window closed again and again.
tutorial_demo_test(0.2-memory_and_promises
	"heat\\[0\\] *:= 0" "wait\\[0\\] *:= 1" "heat\\[1\\] *:= 0" "wait\\[1\\] *:= 1"
	"heat\\[2\\] *:= 1" "wait\\[2\\] *:= 0" "heat\\[3\\] *:= 0" "wait\\[3\\] *:= 0"
	"${_F}" "${_T}")

# The rule said at step 0 heats at step 1 with the window open, the first rule still
# holds at step 2, the rule said at step 2 wins at step 3, and at step 4 all fit together.
tutorial_demo_test(0.3-rules_that_change
	"heat\\[0\\] *:= 0" "heat\\[1\\] *:= 1" "heat\\[2\\] *:= 0" "heat\\[3\\] *:= 0" "heat\\[4\\] *:= 1")

# The first program heats at step 3 with the window open. The second one heats at
# no step with the window open, takes the order of step 3 and then that of step 4.
tutorial_demo_test(0.4-a_rule_nobody_can_remove
	"heat\\[0\\] *:= 0" "heat\\[1\\] *:= 0" "heat\\[2\\] *:= 0" "heat\\[3\\] *:= 1"
	"heat\\[0\\] *:= 0" "heat\\[1\\] *:= 0" "heat\\[2\\] *:= 0" "heat\\[3\\] *:= 0"
	"heat\\[4\\] *:= 1" "heat\\[5\\] *:= 0")

# Two rules that leave 18 to 22 free, and the bare 1 that is 255.
tutorial_demo_test(0.5-numbers "${_T}" "${_F}" "${_F}" "${_T}" "${_F}")

# The finished program as a file: a press heats, a press with the window open does not.
add_raw_repl_test(tutorial-house_file
	"printf '1\\n0\\n1\\n1\\n\\n' | ${TAU_RUN} \"${CMAKE_SOURCE_DIR}/examples/house/house.tau\""
	"heat\\[0\\] *:= 1.*heat\\[1\\] *:= 0" SPEC "${CMAKE_SOURCE_DIR}/examples/house/house.tau"
	TIMEOUT 60 REQUIRES bv hostfs)

# The program with orders as a file: a press heats, and the order to heat always is
# not taken, so with the window open it does not heat, pressed or not.
add_raw_repl_test(tutorial-orders_file
	"printf '1\\nT\\n0\\n1\\nalways heat[t] = 1\\n1\\n0\\nT\\n1\\n\\n' | ${TAU_RUN} \"${CMAKE_SOURCE_DIR}/examples/house/orders.tau\""
	"heat\\[0\\] *:= 1.*heat\\[1\\] *:= 0.*heat\\[2\\] *:= 0" SPEC "${CMAKE_SOURCE_DIR}/examples/house/orders.tau"
	TIMEOUT 60 REQUIRES bv hostfs)
