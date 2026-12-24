include(add_repl_test)

# Every statement starts at step 0 (README "Lookback initialization"). In
#	always ((RULE[t+1] || o4[t] = 1) && o5[t+2] = 0 && LAW[t+1])
# that is step 0 for o4, so nothing is asked of o1[0] and o3[0]. LAW makes the rule
# superfluous, and when a run eliminates the later steps the rule can go, and o4[t]
# with it. The run still has to start where the text says: asked one step earlier,
# LAW would forbid the values that are given for step 0.
#
# FIRST is given for step 0 and against LAW, LATER is what LAW leaves for step 2.
function(run_start_case name rule law first later)
	foreach(_part rule law)
		string(REGEX REPLACE "o([0-9])" "o\\1[t+1]:sbf" ${_part} "${${_part}}")
	endforeach()
	add_repl_test(run_keeps_its_start-${name}
		"run 3 steps (always ((${rule} || o4[t]:sbf = 1) && o5[t+2]:sbf = 0 && ${law})) && ${first}"
		"${later}" FAIL_REGEX "No solution|rror" TIMEOUT 20)
endfunction()

# LAW is an equation of independent parts, which the elimination takes apart
run_start_case(union "o1 = 0" "(o1 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(union_as_one "o1 = 0" "(o1 | o3)' = 1"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(union_of_three "o1 = 0" "(o1 | o2 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(rule_is_a_union "(o1 | o3) = 0" "(o1 | o2 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(rule_is_two "o1 = 0 && o3 = 0" "(o1 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(rule_is_a_choice "(o1 = 0 || o3 = 0)" "(o1 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(rule_is_a_product "(o1 & o3) = 0" "(o1 | o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(product "o1 = 1" "(o1 & o3) = 1"
	"o1[0]:sbf = 0" "o1\\[2\\] := 1")
run_start_case(rule_is_unequal "o1 != 0" "(o1 & o3) = 1"
	"o1[0]:sbf = 0" "o1\\[2\\] := 1")
run_start_case(negated "o1 = 0" "!((o1 | o3) != 0)"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(unequal "(o1 != 0 || o3 != 0)" "(o1 | o3) != 0"
	"o1[0]:sbf = 0 && o3[0]:sbf = 0" "o[13]\\[2\\] := 1")
run_start_case(unequal_and_wider "(o1 | o3) != 0" "o1 != 0"
	"o1[0]:sbf = 0 && o3[0]:sbf = 0" "o1\\[2\\] := 1")

# a union that is not written as one
run_start_case(sum_and_product "o1 = 0" "(o1 ^ o3 ^ (o1 & o3)) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(by_cases "o1 = 0" "(o1 & o3 | o1 & o3' | o1' & o3) = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")

# two equations that are a union together
run_start_case(two_equations "o1 = 0" "(o1 | o3) = (o1 & o2 & o3) && o2 = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")

# here the rule goes in the normal form of the text, before the run
run_start_case(apart "o1 = 0" "o1 = 0 && o3 = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")
run_start_case(equal "o1 = 0" "o1 = o3 && o3 = 0"
	"o1[0]:sbf = 1" "o1\\[2\\] := 0")

# Two steps back, and the rule that reads back alone in what it says of o4: the
# first two steps are free.
add_repl_test(run_keeps_its_start-two_steps
	"run 5 steps (always ((o1[t+2]:sbf = 0 || o4[t]:sbf = 1) && o5[t+3]:sbf = 0 && (o1[t+2]:sbf | o3[t+2]:sbf) = 0)) && o1[0]:sbf = 1 && o1[1]:sbf = 1"
	"o1\\[1\\] := 1.*o1\\[2\\] := 0" FAIL_REGEX "No solution|rror" TIMEOUT 20)
# What LAW asks from step 1 on is still asked there.
add_repl_test(run_keeps_its_start-not_later
	"run 3 steps (always ((o1[t+1]:sbf = 0 || o4[t]:sbf = 1) && o5[t+2]:sbf = 0 && (o1[t+1]:sbf | o3[t+1]:sbf) = 0)) && o1[1]:sbf = 1"
	"No solution|unsat" FAIL_REGEX "o1\\[2\\]" TIMEOUT 20)
# Where a time constraint covers the read back, LAW is asked from step 0 on.
add_repl_test(run_keeps_its_start-behind_a_time_constraint
	"run 3 steps always (([t > 1] -> (o1[t]:sbf = 1 || o4[t-2]:sbf = 1)) && (o1[t]:sbf & o3[t]:sbf) = 1)"
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1"
	FAIL_REGEX "No solution|rror" TIMEOUT 20)

# Beside a rule whose fixed step lies far ahead, which a run walks to: with a value
# against LAW at step 0, and with one of that rule alone.
set(_far "always ((o1[t+1]:sbf = 0 || o4[t]:sbf = 1) && o5[t+2]:sbf = 0 && (o1[t+1]:sbf | o3[t+1]:sbf) = 0 && o7[t+2]:bv[1] = o7[t+1]:bv[1])")
add_repl_test(run_keeps_its_start-far_step
	"run 3 steps (${_far}) && o7[20]:bv[1] = 1 && o1[0]:sbf = 1"
	"o7\\[1\\] := 1.*o1\\[2\\] := 0.*o7\\[2\\] := 1"
	FAIL_REGEX "No solution|rror" TIMEOUT 20)
add_repl_test(run_keeps_its_start-far_step_alone
	"run 3 steps (${_far}) && o7[20]:bv[1] = 1 && o7[0]:bv[1] = 0"
	"o7\\[0\\] := 0.*o7\\[1\\] := 1.*o7\\[2\\] := 1"
	FAIL_REGEX "No solution|rror" TIMEOUT 20)

# With an input from a file, whose first row is the value of step 0. LAW copies i1 from
# step 1 on, so the second row, 1, is o1[1].
set(_rows "${CMAKE_CURRENT_BINARY_DIR}/run_keeps_its_start.in")
file(WRITE "${_rows}" "0\n1\n0\n1\n1\n")
function(run_start_rows name rule law)
	foreach(_part rule law)
		string(REGEX REPLACE "([io][0-9])" "\\1[t+1]:sbf" ${_part} "${${_part}}")
	endforeach()
	add_repl_test(run_keeps_its_start-rows_${name}
		"i1 : sbf := in file(\\\"${_rows}\\\"). run 4 steps always ((${rule} || o4[t]:sbf = 1) && o5[t+2]:sbf = 0 && ${law})"
		"o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1"
		FAIL_REGEX "No solution|rror" TIMEOUT 20 REQUIRES hostfs)
endfunction()
run_start_rows(union "o3 = 0" "(o3 | (o1 ^ i1)) = 0")
run_start_rows(union_as_one "o3 = 0" "(o3 | (o1 ^ i1))' = 1")
run_start_rows(union_of_three "o3 = 0" "(o3 | (o1 ^ i1) | o2) = 0")
run_start_rows(rule_is_the_copy "o1 = i1" "(o3 | (o1 ^ i1)) = 0")
run_start_rows(product "o3 = 1" "(o3 & (o1 ^ i1)') = 1")
run_start_rows(rule_is_unequal "o3 != 0" "(o3 & (o1 ^ i1)') = 1")
run_start_rows(negated "o3 = 0" "!((o3 | (o1 ^ i1)) != 0)")
run_start_rows(sum_and_product "o3 = 0" "(o3 ^ (o1 ^ i1) ^ (o3 & (o1 ^ i1))) = 0")
run_start_rows(two_equations "o3 = 0" "(o3 | (o1 ^ i1)) = (o3 & o2) && o2 = 0")
run_start_rows(apart "o3 = 0" "o3 = 0 && o1 = i1")

# A run that takes updates has its first steps written out and starts at step 0. An
# update at once is taken beside rules that hold already, so the next one, which
# says nothing of o4, leaves o4 its rule.
add_multiline_repl_test(run_keeps_its_start-updates
	"o1\\[3\\] := 1.*o4\\[3\\] := 1.*o1\\[5\\] := 1.*o4\\[5\\] := 1"
	STDIN "run 6 steps G(u[t] = i1[t]) && (always (([t > 1] -> (o1[t]:sbf = 0 || o4[t-2]:sbf = 1)) && (o1[t]:sbf | o3[t]:sbf) = 0)).\\nG(o4[t]:sbf = 1).\\nF.\\nG(o1[t]:sbf = 1).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "No solution|without a rule" TIMEOUT 20)
