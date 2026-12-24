#
# ltl-compositional: the parts of a conjunction that share no output are
# decided, and run, each for itself.
#

include(add_repl_test)

set(_comp ENV TAU_LTL_COMPOSITIONAL=on)
# the same by the LTL pipeline alone
set(_comp_pipeline ENV TAU_LTL_COMPOSITIONAL=on TAU_LTL_FIXPOINT_ROUTE=off)

# two parts, both realizable: the conjunction is
add_repl_test(ltl_compositional-realizable_parts
	"realizable (G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1)) && (G (F (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 0)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*: T" ${_comp} REQUIRES ltlsynt)

# A verdict over many stream positions is decided part by part without the
# setting: as one game this specification took longer than a minute.
set(_responses "(G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1))")
foreach(_k RANGE 2 10)
	string(APPEND _responses
		" && (G (i${_k}[t]:bv[1] = 1 -> F o${_k}[t]:bv[1] = 1))")
endforeach()
add_repl_test(ltl_compositional-many_responses_without_setting
	"realizable ${_responses}"
	"ltl_compositional_parts:[^\n]*10.*: T" FAIL_REGEX "UNKNOWN"
	REQUIRES ltlsynt bv TIMEOUT 60)

# The parts and the whole formula reach the same verdict, with or without
# the setting and below or above 8 stream positions. With the setting, and
# above 8 positions without it, the parts go first and decide the
# conjunction; on the direct fixpoint route they always do.
set(_flip1 "(G (F (o1[t]:bv[1] = i1[t-1]:bv[1] && o1[t-1]:bv[1] != i1[t-2]:bv[1])))")
set(_flip2 "(G (F (o2[t]:bv[1] = i2[t-1]:bv[1] && o2[t-1]:bv[1] != i2[t-2]:bv[1])))")
set(_flip3 "(G (F (o3[t]:bv[1] = i3[t-1]:bv[1])))")
add_repl_test(ltl_compositional-parts_first_with_setting
	"set ltl-compositional on. realizable ${_flip1} && ${_flip2}"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%[0-9]+: T"
	FAIL_REGEX "%[0-9]+: F|Error" REQUIRES ltlsynt bv TIMEOUT 120)
add_repl_test(ltl_compositional-parts_first_above_8_positions
	"realizable ${_flip1} && ${_flip2} && ${_flip3}"
	"ltl_compositional_parts:[^\n]*[^0-9]3[^0-9].*%[0-9]+: T"
	FAIL_REGEX "%[0-9]+: F|Error" REQUIRES ltlsynt bv TIMEOUT 120)
# Below 8 positions without the setting the whole formula goes first in the
# LTL pipeline and decides it: no parts.
add_repl_test(ltl_compositional-whole_first_below_8_positions
	"realizable ${_flip1} && ${_flip2}"
	"%1: T[\r\n]" FAIL_REGEX "ltl_compositional_parts" "%1: F" "UNKNOWN"
	"Error" ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv TIMEOUT 120)
# A node table of 48 nodes (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests) is too small for the codes of the whole formula. Below 8 positions
# the whole still goes first and decides the conjunction, since no data
# fixpoint has a round cap, and the self-check of the T runs its program.
add_repl_test(ltl_compositional-small_node_table_whole_decides
	"realizable ${_flip1} && ${_flip2}"
	"%1: T[\r\n]"
	FAIL_REGEX "%1: F|contradicts itself|UNKNOWN|Error|ltl_compositional_parts"
	ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_TEST_DATA_GAME_MAX_NODES=48
	REQUIRES ltlsynt bv TIMEOUT 120)

# parts that share a constant are decided together
add_repl_test(ltl_compositional-shared_constant_keeps_parts_together
	"realizable (G (o1[t]:qlt > {a}:qlt)) && (F (o1[t]:qlt < {b}:qlt)) && (G (o2[t]:qlt > {b}:qlt)) && (F (o2[t]:qlt < {a}:qlt))"
	"UNKNOWN|: F" FAIL_REGEX "ltl_compositional_parts|: T"
	${_comp} REQUIRES ltlsynt qlt)

# What is chosen once for all joins the parts that name it: a constant, an operator,
# the hidden bit of a union, and an input where one sequence of inputs is asked for,
# as `valid` asks whether one breaks the formula. Each part is met alone, and both
# only by two values of what they share. An input is shared by nobody where a program
# is asked for, which sees all of it. The direct fixpoint route, the LTL pipeline part
# by part and the LTL pipeline with the whole formula first give one answer.
function(_compositional_shares name verdict cmd)
	set(_wrong T)
	if(verdict STREQUAL "T")
		set(_wrong F)
	endif()
	set(_env_route "")
	set(_env_parts ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_LTL_COMPOSITIONAL=on)
	set(_env_whole ENV TAU_LTL_FIXPOINT_ROUTE=off TAU_LTL_COMPOSITIONAL=off)
	foreach(_road IN ITEMS route parts whole)
		add_repl_test(ltl_compositional-shares_${name}_${_road} "${cmd}"
			"%1: ${verdict}[\r\n]" NO_TRACE
			FAIL_REGEX "%1: ${_wrong}[\r\n]" "UNKNOWN" "Error"
			${_env_${_road}} REQUIRES ltlsynt bv)
	endforeach()
endfunction()
_compositional_shares(an_input_one_part F
	"valid !(always (i1[t]:bv[1] = 0 && (sometimes o1[t]:bv[1] = 1)))")
_compositional_shares(an_input T
	"valid !((always (i1[t]:bv[1] = 0 && (sometimes o1[t]:bv[1] = 1))) && (always (i1[t]:bv[1] = 1 && (sometimes o2[t]:bv[1] = 1))))")
_compositional_shares(an_input_of_a_program T
	"realizable (always (i1[t]:bv[1] = 0 -> (sometimes o1[t]:bv[1] = 1))) && (always (i1[t]:bv[1] = 1 -> (sometimes o2[t]:bv[1] = 1)))")
_compositional_shares(a_constant_one_part T
	"realizable always (<:c>:bv[1] = 0 && (sometimes o1[t]:bv[1] = 1))")
_compositional_shares(a_constant F
	"realizable (always (<:c>:bv[1] = 0 && (sometimes o1[t]:bv[1] = 1))) && (always (<:c>:bv[1] = 1 && (sometimes o2[t]:bv[1] = 1)))")
_compositional_shares(a_constant_under_one_always F
	"realizable always (([t > 0] -> o1[t]:bv[1] = o1[t-1]:bv[1]) && o1[0]:bv[1] = 1 && (o1[t]:bv[1] = 1 -> <:c>:bv[1] = 0) && ([t > 0] -> o2[t]:bv[1] = o2[t-1]:bv[1]) && o2[0]:bv[1] = 1 && (o2[t]:bv[1] = 1 -> <:c>:bv[1] = 1))")
_compositional_shares(an_operator_one_part T
	"realizable always (<:r>:hemi<bv[2],bv[2]>({1}:bv[2]) = {1}:bv[2] && (sometimes o1[t]:bv[1] = 1))")
_compositional_shares(an_operator F
	"realizable (always (<:r>:hemi<bv[2],bv[2]>({1}:bv[2]) = {1}:bv[2] && (sometimes o1[t]:bv[1] = 1))) && (always (<:r>:hemi<bv[2],bv[2]>({1}:bv[2]) = {2}:bv[2] && (sometimes o2[t]:bv[1] = 1)))")
_compositional_shares(a_hidden_bit T
	"valid ({(always o1[t]:bv[1] = 0) && (always o2[t]:bv[1] = 0)}:tau | {(always o1[t]:bv[1] = 1) && (always o2[t]:bv[1] = 1)}:tau) & {(always o1[t]:bv[1] = 0) && (always o2[t]:bv[1] = 1)}:tau = 0")
_compositional_shares(a_hidden_bit_one_side F
	"valid ({(always o1[t]:bv[1] = 0) && (always o2[t]:bv[1] = 0)}:tau | {(always o1[t]:bv[1] = 1) && (always o2[t]:bv[1] = 1)}:tau) & {(always o1[t]:bv[1] = 0) && (always o2[t]:bv[1] = 0)}:tau = 0")
# A lost part is F, also beside one that nobody decides.
_compositional_shares(nothing_with_an_undecided_part F
	"realizable (always ((sometimes o1[t]:bv[1] = 1) && o1[t]:bv[1] = i1[t]:bv[1])) && (all x:sbf always (o2[t]:sbf = 0 || sometimes o2[t]:sbf = x))")

# A rule of time constraints alone belongs to no part, and must not get lost: the
# first statement fails at step 4.
_compositional_shares(nothing_beside_a_rule_of_time F
	"realizable (G ([t <= 3] && ([t >= 1] -> o1[t-1]:bv[1] = o1[t-1]:bv[1]))) && (F (o2[t]:bv[1] = 1)) && (F (o3[t]:bv[1] = 1))")

# one part the environment wins decides the conjunction
add_repl_test(ltl_compositional-unrealizable_part
	"realizable (G (F (o1[t]:bv[1] = 1))) && ((o2[t]:bv[1] = 0) U (i1[t]:bv[1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*: F" ${_comp} REQUIRES ltlsynt)

# Every statement starts at step 0: o1[t] = 0 meets o1[0] = 1 there, so the
# rule gives F whatever o2[t-2] reads at step 0. A missing sample that only
# another conjunct makes irrelevant is refused for now, naming the read. The
# always clause started at its deepest lookback, step 2, before (T).
add_repl_test(ltl_compositional-part_keeps_clause_start
	"realizable (always (o1[t]:bv[1] = 0 && o2[t]:bv[1] = o2[t-2]:bv[1]) && (F (o2[t]:bv[1] = 1))) && (o1[0]:bv[1] = 1) && (G (F (o3[t]:bv[1] = 1)))"
	"o2\\[t-2\\][^ ]* at step 0 is a read before step 0"
	FAIL_REGEX "%[0-9]+: [TF]|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)

# A part starts where its clause starts in the whole formula (README
# "Lookback initialization"): every always statement waits for the deepest
# lookback of any of them, and so does a conjunct with no temporal operator.
# A part asked from an earlier step is stronger than its conjunct, and its F
# was the F of the conjunction. Each case is decided with the setting on and
# off, and both must give the same verdict, that of the whole formula.
# The T cases were T because a clause started at its deepest lookback. Every
# statement now starts at step 0, and each of them is F, with the setting on
# and off alike; the F cases stay F. Verdict R: F whatever the read before
# step 0 is, but no constraint covers it, and it is refused today. F is right:
# the open questions `guard_*_beside_a_goal_back_*` of ../regressions/time.txt.
function(_compositional_start name verdict formula)
	set(_expect "%1: ${verdict}[\r\n]")
	set(_fails "UNKNOWN" "Error")
	if(verdict STREQUAL "T")
		set(_wrong "%1: F")
	elseif(verdict STREQUAL "R")
		set(_expect "reads? before step 0")
		set(_wrong "%[0-9]+: [TF]")
		set(_fails "UNKNOWN" "Assertion" "Segmentation fault")
	else()
		set(_wrong "%1: T")
	endif()
	foreach(_order IN ITEMS on off)
		add_repl_test(ltl_compositional-start_${name}_${_order}
			"realizable ${formula}"
			"${_expect}" NO_TRACE
			FAIL_REGEX "${_wrong}" ${_fails}
			ENV TAU_LTL_COMPOSITIONAL=${_order} REQUIRES ltlsynt)
	endforeach()
endfunction()
# At step 0 [t >= 1] fails, whatever o1[t-1] reads there.
_compositional_start(time_guard_alone F
	"G ([t >= 1] && F (o1[t-1] = 1))")
# the guard with an input, decided by the Tau fixpoints
_compositional_start(time_guard_on_input R
	"G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))")
# the guard with a frozen constant, a stream whose lookback does not count
_compositional_start(time_guard_beside_constant R
	"G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))")
# a fixed step met at step t: at step 0 o2[0] is o2[t]
_compositional_start(fixed_step_against_t R
	"G (((o2[t] = 0 && o2[0] = 1) || (o2[t] = 1 && o2[0] = 0)) && F (o1[t-1] = 1))")
# a clause that read from step 2 before
_compositional_start(time_guard_two_steps R
	"G (([t >= 2] || i1[t] = 0) && F (o1[t-2] = 1))")
# The guard in an always statement of its own is asked at step 0 too: the
# environment picks i1[0] != 0, and [t >= 1] fails there.
_compositional_start(own_statement_on_input F
	"(G ([t >= 1] || i1[t] = 0)) && (G (F (o1[t-1] = 1)))")
_compositional_start(own_statement_alone F
	"(G [t >= 1]) && (G (F (o1[t-1] = 1)))")
# A conjunct with no temporal operator is not an always statement: it is
# refused as too open, with the setting on and off alike, and never decided
# (its always form is own_statement_alone above).
foreach(_order IN ITEMS on off)
	add_repl_test(ltl_compositional-start_bare_time_guard_${_order}
		"realizable [t >= 1] && G (F (o1[t-1] = 1))"
		"too open" NO_TRACE
		FAIL_REGEX "%1: [TF]" "UNKNOWN" "Assertion" "Segmentation fault"
		ENV TAU_LTL_COMPOSITIONAL=${_order} REQUIRES ltlsynt)
endforeach()
# The same clauses where the guard asks for step 2: the environment wins at
# step 0 (it won at step 1, where the clause started before).
_compositional_start(guard_past_the_start F
	"G ([t >= 2] && F (o1[t-1] = 1))")
_compositional_start(guard_on_input_past_the_start R
	"G (([t >= 2] || i1[t] = 0) && F (o1[t-1] = 1))")
_compositional_start(own_statement_past_the_start F
	"(G ([t >= 2] || i1[t] = 0)) && (G (F (o1[t-1] = 1)))")
# An always statement inside another clause starts with that clause, at
# step 0: the environment wins there.
_compositional_start(nested_always_starts_with_its_clause F
	"(G (F (o1[t-1] = 1))) && (F ([t < 1] && G ([t >= 1] || i1[t] = 0)))")

# Every statement starts at step 0, where [t >= 1] fails: the rule gives F
# whatever o1[t-1] reads there. These were T while the clause started at its
# deepest lookback, step 1.
add_repl_test(ltl_compositional-time_guard_keeps_clause_start
	"realizable G ([t >= 1] && F (o1[t-1] = 1))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "before step 0|not supported|%1: T|ltl_compositional_parts|Assertion|Segmentation fault"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_keeps_clause_start_for_sat
	"sat G ([t >= 1] && F (o1[t-1] = 1))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "before step 0|not supported|%1: T|ltl_compositional_parts|Assertion|Segmentation fault"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_beside_nine_positions
	"realizable G ([t >= 1] && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "before step 0|not supported|%1: T|ltl_compositional_parts|Assertion|Segmentation fault"
	${_comp} REQUIRES ltlsynt)
# the same without the setting: at step 0 [t >= 1] fails, and in the second
# the environment picks i1[0] != 0
add_repl_test(ltl_compositional-time_guard_beside_nine_positions_by_default
	"realizable G ([t >= 1] && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"%1: F[\r\n]" NO_TRACE FAIL_REGEX "before step 0|not supported|%1: T|ltl_compositional_parts|Assertion|Segmentation fault"
	REQUIRES ltlsynt)
add_repl_test(ltl_compositional-safety_part_beside_nine_positions_by_default
	"realizable G (([t >= 1] || i1[t] = 0) && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Assertion|Segmentation fault" REQUIRES ltlsynt)
# a guard in an always statement of its own, or beside a written tautology,
# is asked at step 0 too, where it fails
add_repl_test(ltl_compositional-time_guard_in_another_always_statement
	"realizable (G (F (o1[t-1] = 1))) && (G [t >= 1])"
	"%1: F" NO_TRACE FAIL_REGEX "%1: T|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_beside_a_written_tautology
	"realizable (G ([t >= 1] && o1[t-1] = o1[t-1])) && (F (o2[t] = 1)) && (F (o3[t] = 1))"
	"%1: F" NO_TRACE FAIL_REGEX "%1: T|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
# a guard that fails where its clause starts, step 0, is unrealizable, split
# or not
add_repl_test(ltl_compositional-time_guard_past_the_clause_start
	"realizable G ([t >= 2] && F (o1[t-1] = 1))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "before step 0|not supported|%1: T|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)

# Every statement starts at step 0: the environment picks i1 != 0 there, and
# a fixed step meets step t at step 0. The rule gives F whatever o1[t-1]
# reads at step 0; no constraint covers that read, and it is refused today. F is
# right: the open questions `guard_*_beside_a_goal_back_*` of
# ../regressions/time.txt. These were T while the clause started at step 1.
add_repl_test(ltl_compositional-safety_part_keeps_clause_start
	"realizable G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)
# sat reads the inputs universally: i1[0] = 1 breaks it at step 0
add_repl_test(ltl_compositional-safety_part_keeps_clause_start_for_sat
	"sat G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-safety_part_with_a_fixed_step_keeps_clause_start
	"realizable G (((o2[t] = 0 && o2[0] = 1) || (o2[t] = 1 && o2[0] = 0)) && F (o1[t-1] = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)
# the part is asked from step 0 on: there the guard [t >= 2] fails and the
# environment picks i1 != 0. The read back is refused today; F is right, see above.
add_repl_test(ltl_compositional-safety_part_is_asked_from_clause_start
	"realizable G (([t >= 2] || i1[t] = 0) && F (o1[t-1] = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|Assertion|Segmentation fault" ${_comp} REQUIRES ltlsynt)
# a guard in a clause without a lookback has no start to keep: split as before
add_repl_test(ltl_compositional-time_guard_without_lookback_is_split
	"realizable (G ([t < 1] -> o1[t] = 0)) && (G (F (o2[t] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp_pipeline} REQUIRES ltlsynt)

# Over finite traces the parts share the end of the trace, which the system
# chooses once: the conjunction is decided whole. The trace ends at step 0
# before o1 must predict i1, which it reads weakly (true past the end), and
# o2 = 1 there.
add_repl_test(ltl_compositional-finite_decided_whole
	"realizable (G(o1[t]:bv[1] = i1[t+1*]:bv[1])) && (F(o2[t]:bv[1] = 1))"
	": T" FAIL_REGEX "ltl_compositional_parts|Error"
	ENV TAU_LTL_COMPOSITIONAL=on TAU_LTL_SEMANTICS=finite
	REQUIRES ltlsynt bv)
# each part is realizable over finite traces, the first only on a trace
# that ends at step 0, the second only on a longer one
add_repl_test(ltl_compositional-finite_parts_share_the_end
	"realizable (G(o1[t]:bv[1] = i1[t+1]:bv[1])) && (o2[0]:bv[1] = 0) && (F(o2[t]:bv[1] = 1))"
	": F" FAIL_REGEX "ltl_compositional_parts|Error"
	ENV TAU_LTL_COMPOSITIONAL=on TAU_LTL_SEMANTICS=finite
	REQUIRES ltlsynt bv)

# off by default: the LTL pipeline decides the conjunction whole
add_repl_test(ltl_compositional-off_by_default
	"realizable (G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1)) && (G (F (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 0)))"
	": T" FAIL_REGEX "ltl_compositional_parts"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt)

add_multiline_repl_test(ltl_compositional-set_and_get
	"ltl-compositional: true\n.*ltl-compositional: false"
	"set ltl-compositional on" "set ltl-compositional off"
	"get ltl-compositional")

# each part plays its own strategy on the same input: o2 meets its goal
# with o2[t-1] = 0, o4 releases o3. The until is written in its forward form,
# read from step 1 as before: an until that reads a step back is not started
# at step 0 yet.
add_multiline_repl_test(ltl_compositional-run_parts
	"o2\\[1\\] := [01]\n.*o3\\[1\\] := [01]\n.*o4\\[1\\] := [01]\n.*o2\\[4\\] := [01]\n.*o3\\[4\\] := [01]\n.*o4\\[4\\] := [01]"
	STDIN "run 5 steps (G (F (o2[t]:bv[1] = 1 && o2[t-1]:bv[1] = 0))) && ((o3[t+1]:bv[1] = 0) U (o3[t+1]:bv[1] = 1 && i1[t]:bv[1] = 1 || o4[t+1]:bv[1] = 1)).\\n1\\n0\\n1\\n1\\n0\\nq\\n"
	FAIL_REGEX "not executable|no values|Segmentation|core dumped"
	${_comp} REQUIRES ltlsynt)

# an update revises the part of o2 only: o2 follows it from step 4, and the
# part of o3 keeps its strategy, whose spec the updated one keeps. The
# update stream is read from step 1, where the always part started before:
# every statement starts at step 0 now, and the time constraint keeps step 0
# out of it
add_multiline_repl_test(ltl_compositional-update_revises_one_part
	"Updated specification[^\n]*o3\\[t-1\\][^\n]*\n.*o2\\[4\\] := 0\n.*o2\\[5\\] := 1\n.*o2\\[6\\] := 0"
	STDIN "run (always ([t > 0] -> u[t] = i1[t])) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))).\\nF.\\nF.\\nalways (o2[t]:bv[1] = 0 || o2[t-1]:bv[1] = 0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "not accepted|cannot follow|unsat|not executable"
	${_comp} REQUIRES ltlsynt)

# A constant cannot anchor the start of a piece: the part stays whole, and
# no split is reported (review of #281, where the anchor on the constant's
# frozen stream split it). The constant is chosen once, before step 0
# (#326), and the environment can give an i1[0] that differs from it; but
# the clause reads o1[t-1], so it starts at step 1, where [t >= 1] holds, and
# the verdict is T. The guard "ltl_compositional_parts" keeps the case about
# the anchor.
# Every statement starts at step 0 now, where the guard fails and the
# environment picks i1[0] != c: F whatever o1[t-1] reads before step 0. No
# constraint covers that read, and it is refused today: no verdict and no
# split. F is right: the open question `guard_on_a_constant_beside_a_goal_back`
# of ../regressions/time.txt.
add_repl_test(ltl_compositional-frozen_constant_is_no_anchor
	"realizable G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]" "UNKNOWN" "Error" "ltl_compositional_parts"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)
# The control: with a stream in place of the frozen constant the same shape
# is split in two, so the case above is decided with splitting on and keeps
# its part whole (fifth review: it also passed with splitting off).
# Every statement starts at step 0 now, where o2[t-1] reads before step 0
# and decides the verdict: it is refused, with no verdict.
add_repl_test(ltl_compositional-stream_is_an_anchor
	"realizable G (([t >= 1] || o2[t-1]:sbf = i1[0]:sbf) && F (o1[t-1] = 1))"
	"reads? before step 0" NO_TRACE
	FAIL_REGEX "%1: [TF]" "UNKNOWN" "Error"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)
# at step 0, the start of the clause, the guard fails and the environment
# picks i1[0] != c (every statement starts at step 0: the clause that read
# o1[t-1] and started at step 1 is written one step earlier)
add_repl_test(ltl_compositional-frozen_constant_guard_past_the_clause_start
	"realizable G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t] = 1))"
	"%1: F" NO_TRACE FAIL_REGEX "%1: T" ${_comp} REQUIRES ltlsynt)
# a conjunct with the constant and a stream of its own is still split
add_repl_test(ltl_compositional-frozen_constant_beside_a_stream_is_split
	"realizable G (([t >= 1] || <:c>:sbf = o2[t]:sbf) && F (o1[t] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp_pipeline} REQUIRES ltlsynt)

# Two parts that each compare a stream with a fixed step hold a copy each: o2
# keeps i2[0] and does not take i1[0], the copy of the other part. The second
# case has no option on: it reads more than 8 stream positions, so its parts
# play side by side by themselves.
set(_two_fixed_steps "G(o1[t]:bv[4] = i1[0]:bv[4]) && G(o2[t]:bv[4] = i2[0]:bv[4]) && (G F o3[t]:bv[1] = 1) && (G F o4[t]:bv[1] = 1) && G(o3[t] = 1 -> o1[t] = i1[0]) && G(o4[t] = 1 -> o2[t] = i2[0])")
add_multiline_repl_test(ltl_compositional-each_part_holds_its_fixed_step
	"o1\\[1\\] := 5\n.*o2\\[1\\] := 9\n.*o1\\[2\\] := 5\n.*o2\\[2\\] := 9"
	STDIN "run 3 steps ${_two_fixed_steps}\\n5\\n9\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] := 5" "not executable" ${_comp})
add_multiline_repl_test(ltl_compositional-each_part_holds_its_fixed_step_unasked
	"o1\\[1\\] := 5\n.*o2\\[1\\] := 9\n.*o1\\[2\\] := 5\n.*o2\\[2\\] := 9"
	STDIN "run 3 steps ${_two_fixed_steps} && G([t > 0] -> o5[t]:bv[1] = o5[t-1]) && (G F o6[t]:bv[1] = 1) && G([t > 0] -> o7[t]:bv[1] = o7[t-1])\\n5\\n9\\nq\\n"
	FAIL_REGEX "o2\\[[0-9]\\] := 5" "not executable")
