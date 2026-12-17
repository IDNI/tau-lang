#
# ltl-compositional: the parts of a conjunction that share no output are
# decided, and run, each for itself.
#

include(add_repl_test)

set(_comp ENV TAU_LTL_COMPOSITIONAL=on)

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
# conjunction.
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
# Below 8 positions without the setting the whole formula goes first and
# decides it: no parts.
add_repl_test(ltl_compositional-whole_first_below_8_positions
	"realizable ${_flip1} && ${_flip2}"
	"%1: T[\r\n]" FAIL_REGEX "ltl_compositional_parts" "%1: F" "UNKNOWN"
	"Error" REQUIRES ltlsynt bv TIMEOUT 120)
# A node table of 48 nodes (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests) is too small for the codes of the whole formula. Below 8 positions
# the whole still goes first and decides the conjunction, since no data
# fixpoint has a round cap, and the self-check of the T runs its program.
add_repl_test(ltl_compositional-small_node_table_whole_decides
	"realizable ${_flip1} && ${_flip2}"
	"%1: T[\r\n]"
	FAIL_REGEX "%1: F|contradicts itself|UNKNOWN|Error|ltl_compositional_parts"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=48
	REQUIRES ltlsynt bv TIMEOUT 120)

# parts that share a constant are decided together
add_repl_test(ltl_compositional-shared_constant_keeps_parts_together
	"realizable (G (o1[t]:qlt > {a}:qlt)) && (F (o1[t]:qlt < {b}:qlt)) && (G (o2[t]:qlt > {b}:qlt)) && (F (o2[t]:qlt < {a}:qlt))"
	"UNKNOWN|: F" FAIL_REGEX "ltl_compositional_parts|: T"
	${_comp} REQUIRES ltlsynt qlt)

# one part the environment wins decides the conjunction
add_repl_test(ltl_compositional-unrealizable_part
	"realizable (G (F (o1[t]:bv[1] = 1))) && ((o2[t]:bv[1] = 0) U (i1[t]:bv[1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*: F" ${_comp} REQUIRES ltlsynt)

# the always clause starts at its deepest lookback, step 2, in each of its
# parts: o1[0] = 1 does not meet o1[t] = 0
add_repl_test(ltl_compositional-part_keeps_clause_start
	"realizable (always o1[t]:bv[1] = 0 && o2[t]:bv[1] = o2[t-2]:bv[1] && (F (o2[t]:bv[1] = 1))) && (o1[0]:bv[1] = 1) && (G (F (o3[t]:bv[1] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]3[^0-9].*: T" ${_comp} REQUIRES ltlsynt)

# A part starts where its clause starts in the whole formula (README
# "Lookback initialization"): every always statement waits for the deepest
# lookback of any of them, and so does a conjunct with no temporal operator.
# A part asked from an earlier step is stronger than its conjunct, and its F
# was the F of the conjunction. Each case is decided with the setting on and
# off, and both must give the same verdict, that of the whole formula.
# The T cases are T because of the lookback initialization of README
# "Lookback initialization": a clause starts at its deepest lookback. Read
# from step 0 with no lookback initialization, each of them is F, with the
# setting on and off alike; the F cases stay F.
function(_compositional_start name verdict formula)
	if(verdict STREQUAL "T")
		set(_wrong "%1: F")
	else()
		set(_wrong "%1: T")
	endif()
	foreach(_order IN ITEMS on off)
		add_repl_test(ltl_compositional-start_${name}_${_order}
			"realizable ${formula}"
			"%1: ${verdict}[\r\n]" NO_TRACE
			FAIL_REGEX "${_wrong}" "UNKNOWN" "Error"
			ENV TAU_LTL_COMPOSITIONAL=${_order} REQUIRES ltlsynt)
	endforeach()
endfunction()
# The clause reads t-1, so it starts at step 1, where [t >= 1] holds and
# o1 = 1 wins (the piece [t >= 1] has no stream to start it at step 1).
_compositional_start(time_guard_alone T
	"G ([t >= 1] && F (o1[t-1] = 1))")
# the guard with an input, decided by the Tau fixpoints
_compositional_start(time_guard_on_input T
	"G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))")
# the guard with a frozen constant, a stream whose lookback does not count
_compositional_start(time_guard_beside_constant T
	"G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))")
# a fixed step met at step t: o2[0] is not o2[t] from step 1 on
_compositional_start(fixed_step_against_t T
	"G (((o2[t] = 0 && o2[0] = 1) || (o2[t] = 1 && o2[0] = 0)) && F (o1[t-1] = 1))")
# a clause that starts at step 2
_compositional_start(time_guard_two_steps T
	"G (([t >= 2] || i1[t] = 0) && F (o1[t-2] = 1))")
# The guard in an always statement of its own waits for the lookback of the
# other one.
_compositional_start(own_statement_on_input T
	"(G ([t >= 1] || i1[t] = 0)) && (G (F (o1[t-1] = 1)))")
_compositional_start(own_statement_alone T
	"(G [t >= 1]) && (G (F (o1[t-1] = 1)))")
# a conjunct with no temporal operator is an always statement too
_compositional_start(bare_time_guard T
	"[t >= 1] && G (F (o1[t-1] = 1))")
# The same clauses starting at step 1 where the guard asks for step 2: the
# environment wins at step 1.
_compositional_start(guard_past_the_start F
	"G ([t >= 2] && F (o1[t-1] = 1))")
_compositional_start(guard_on_input_past_the_start F
	"G (([t >= 2] || i1[t] = 0) && F (o1[t-1] = 1))")
_compositional_start(own_statement_past_the_start F
	"(G ([t >= 2] || i1[t] = 0)) && (G (F (o1[t-1] = 1)))")
# An always statement inside another clause starts with that clause, at
# step 0: the environment wins there.
_compositional_start(nested_always_starts_with_its_clause F
	"(G (F (o1[t-1] = 1))) && (F ([t < 1] && G ([t >= 1] || i1[t] = 0)))")

# A conjunct that reads the step in a time constraint and no stream at a
# relative step has no stream to carry the start of its clause, so the
# conjunction is decided whole. As a part of its own, `always [t >= 1]` was
# asked from step 0 although its clause starts at step 1, and these were
# answered F.
add_repl_test(ltl_compositional-time_guard_keeps_clause_start
	"realizable G ([t >= 1] && F (o1[t-1] = 1))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_keeps_clause_start_for_sat
	"sat G ([t >= 1] && F (o1[t-1] = 1))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_beside_nine_positions
	"realizable G ([t >= 1] && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
# a formula that reads more than 8 stream positions is split without the
# setting, so these two were answered F by default
add_repl_test(ltl_compositional-time_guard_beside_nine_positions_by_default
	"realizable G ([t >= 1] && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	REQUIRES ltlsynt)
add_repl_test(ltl_compositional-safety_part_beside_nine_positions_by_default
	"realizable G (([t >= 1] || i1[t] = 0) && F ((o1[t-1] | o2[t] | o3[t] | o4[t] | o5[t] | o6[t] | o7[t] | o8[t] | o9[t]) = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" REQUIRES ltlsynt)
# the start is the one of the whole always part, also when the lookback
# sits in another always statement or in a tautology
add_repl_test(ltl_compositional-time_guard_in_another_always_statement
	"realizable (G (F (o1[t-1] = 1))) && (G [t >= 1])"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-time_guard_beside_a_written_tautology
	"realizable (G ([t >= 1] && o1[t-1] = o1[t-1])) && (F (o2[t] = 1)) && (F (o3[t] = 1))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|ltl_compositional_parts"
	${_comp} REQUIRES ltlsynt)
# a guard that fails where its clause starts is unrealizable, split or not
add_repl_test(ltl_compositional-time_guard_past_the_clause_start
	"realizable G ([t >= 2] && F (o1[t-1] = 1))"
	"%1: F" NO_TRACE FAIL_REGEX "%1: T" ${_comp} REQUIRES ltlsynt)

# A part with a stream keeps the start of its clause in the anchor
# `x[t-k] = x[t-k]`. The Tau fixpoints, which decide a part without a game
# operator, folded the anchor, so the part started at its own lookback: at
# step 0 the environment picks i1 != 0, and a fixed step meets step t one
# step early. These were answered F.
add_repl_test(ltl_compositional-safety_part_keeps_clause_start
	"realizable G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-safety_part_keeps_clause_start_for_sat
	"sat G (([t >= 1] || i1[t] = 0) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp} REQUIRES ltlsynt)
add_repl_test(ltl_compositional-safety_part_with_a_fixed_step_keeps_clause_start
	"realizable G (((o2[t] = 0 && o2[0] = 1) || (o2[t] = 1 && o2[0] = 0)) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp} REQUIRES ltlsynt)
# the part is still asked from the start of its clause on: at step 1 the
# guard [t >= 2] fails and the environment picks i1 != 0
add_repl_test(ltl_compositional-safety_part_is_asked_from_clause_start
	"realizable G (([t >= 2] || i1[t] = 0) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: F" NO_TRACE
	FAIL_REGEX "%1: T" ${_comp} REQUIRES ltlsynt)
# a guard in a clause without a lookback has no start to keep: split as before
add_repl_test(ltl_compositional-time_guard_without_lookback_is_split
	"realizable (G ([t < 1] -> o1[t] = 0)) && (G (F (o2[t] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp} REQUIRES ltlsynt)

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

# off by default: the conjunction is decided whole
add_repl_test(ltl_compositional-off_by_default
	"realizable (G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1)) && (G (F (o2[t]:bv[1] = 1 && o3[t]:bv[1] = 0)))"
	": T" FAIL_REGEX "ltl_compositional_parts" REQUIRES ltlsynt)

add_multiline_repl_test(ltl_compositional-set_and_get
	"ltl-compositional: true\n.*ltl-compositional: false"
	"set ltl-compositional on" "set ltl-compositional off"
	"get ltl-compositional")

# each part plays its own strategy on the same input: o2 meets its goal
# with o2[t-1] = 0, o4 releases o3
add_multiline_repl_test(ltl_compositional-run_parts
	"o2\\[1\\] := [01]\n.*o3\\[1\\] := [01]\n.*o4\\[1\\] := [01]\n.*o2\\[4\\] := [01]\n.*o3\\[4\\] := [01]\n.*o4\\[4\\] := [01]"
	STDIN "run 5 steps (G (F (o2[t]:bv[1] = 1 && o2[t-1]:bv[1] = 0))) && ((o3[t]:bv[1] = 0) U (o3[t]:bv[1] = 1 && i1[t-1]:bv[1] = 1 || o4[t]:bv[1] = 1)).\\n1\\n0\\n1\\n1\\n0\\nq\\n"
	FAIL_REGEX "not executable|no values|Segmentation|core dumped"
	${_comp} REQUIRES ltlsynt)

# an update revises the part of o2 only: o2 follows it from step 4, and the
# part of o3 keeps its strategy, whose spec the updated one keeps
add_multiline_repl_test(ltl_compositional-update_revises_one_part
	"Updated specification[^\n]*o3\\[t-1\\][^\n]*\n.*o2\\[4\\] := 0\n.*o2\\[5\\] := 1\n.*o2\\[6\\] := 0"
	STDIN "run (always u[t] = i1[t]) && (G (F (o2[t]:bv[1] = 1))) && (G (F (o3[t]:bv[1] = 1 && o3[t-1]:bv[1] = 0))).\\nF.\\nF.\\nalways (o2[t]:bv[1] = 0 || o2[t-1]:bv[1] = 0).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "not accepted|cannot follow|unsat|not executable"
	${_comp} REQUIRES ltlsynt)

# A constant cannot anchor the start of a piece: the part stays whole, and
# no split is reported (review of #281, where the anchor on the constant's
# frozen stream split it). The constant is chosen once, before step 0
# (#326), and the environment can give an i1[0] that differs from it; but
# the clause reads o1[t-1], so it starts at step 1, where [t >= 1] holds, and
# the verdict is T. The guard "ltl_compositional_parts" keeps the case about
# the anchor.
add_repl_test(ltl_compositional-frozen_constant_is_no_anchor
	"realizable G (([t >= 1] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F" "UNKNOWN" "Error" "ltl_compositional_parts"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)
# The control: with a stream in place of the frozen constant the same shape
# is split in two, so the case above is decided with splitting on and keeps
# its part whole (fifth review: it also passed with splitting off).
add_repl_test(ltl_compositional-stream_is_an_anchor
	"realizable G (([t >= 1] || o2[t-1]:sbf = i1[0]:sbf) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F" "UNKNOWN" "Error"
	ENV TAU_LTL_COMPOSITIONAL=on REQUIRES ltlsynt)
# at step 1, the start of the clause, the guard fails and the environment
# picks i1[0] != c
add_repl_test(ltl_compositional-frozen_constant_guard_past_the_clause_start
	"realizable G (([t >= 2] || <:c>:sbf = i1[0]:sbf) && F (o1[t-1] = 1))"
	"%1: F" NO_TRACE FAIL_REGEX "%1: T" ${_comp} REQUIRES ltlsynt)
# a conjunct with the constant and a stream of its own is still split
add_repl_test(ltl_compositional-frozen_constant_beside_a_stream_is_split
	"realizable G (([t >= 1] || <:c>:sbf = o2[t]:sbf) && F (o1[t-1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*%1: T" NO_TRACE
	FAIL_REGEX "%1: F" ${_comp} REQUIRES ltlsynt)
