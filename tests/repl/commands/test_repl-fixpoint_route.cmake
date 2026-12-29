#
# Verdicts and runs of the direct fixpoint route (src/fixpoint_route.h), which
# decides them without ltlsynt. Over bv[1] each verdict has one right answer,
# the same as ltlsynt's on the propositional formula (noted beside each case).
#

# a game has no vertex for each set of requests: ten of them, one grant a step
set(_requests "")
foreach(k RANGE 1 10)
	string(APPEND _requests " && G ((i${k}[t]:bv[1] = 1) -> F (o${k}[t]:bv[1] = 1))")
	foreach(j RANGE 1 ${k})
		if(j LESS k)
			string(APPEND _requests " && G (o${k}[t] & o${j}[t] = 0)")
		endif()
	endforeach()
endforeach()
string(SUBSTRING "${_requests}" 4 -1 _requests)
add_repl_test(fixpoint_route-ten_requests
	"realizable ${_requests}" ": T")
# the same input asks for the second grant and forbids it
add_repl_test(fixpoint_route-ten_requests_and_a_ban
	"realizable ${_requests} && G ((i2[t]:bv[1] = 1) -> (o2[t]:bv[1] = 0))"
	": F")
unset(_requests)

# No step depends on another one, and the game is small, so it gives the moves. The
# report says so.
add_repl_test(fixpoint_route-steps_alone_by_a_small_game
	"set benchmarks true. run 2 steps G (o1[t]:bv[2] > {1}:bv[2])."
	"ltl_steps_by_game:[^\n]*1" FAIL_REGEX "ltl_steps_alone")

# the arbiter of the README: the assumption makes it realizable
add_repl_test(fixpoint_route-arbiter
	"realizable (((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t] = 1 -> o1[t] = 0))))"
	": T")

# (GF i1) -> GF(o1 & i1): realizable; GF(o1 & i1) alone is not
add_repl_test(fixpoint_route-gf_assumption
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (always sometimes (o1[t]:bv[1] = 1 && i1[t] = 1))"
	": T")
add_repl_test(fixpoint_route-gf_without_assumption
	"realizable always sometimes (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)"
	": F")

# GF !o1 & GF o1: two goals that no single step meets together
add_repl_test(fixpoint_route-two_recurring_goals
	"realizable (always sometimes o1[t]:bv[1] = 0) && (always sometimes o1[t] = 1)"
	": T")

# G(o1 <-> X o1) & GF o1, and the same with !o1 at the start
add_repl_test(fixpoint_route-recurring_goal_kept_by_safety
	"realizable (always ([t > 0] -> o1[t]:bv[1] = o1[t-1])) && (always sometimes o1[t] = 1)"
	": T")
add_repl_test(fixpoint_route-recurring_goal_blocked_at_start
	"realizable (always ([t > 0] -> o1[t]:bv[1] = o1[t-1])) && (always sometimes o1[t] = 1) && o1[0] = 0"
	": F")

# (G !o1) -> (G o2 & !o2): the system breaks the assumption at step 0, and
# the implication holds on every trace where it does, whichever side broke
# first
add_repl_test(fixpoint_route-implication_not_strict
	"realizable (always ([t > 0] -> o1[t-1]:bv[1] = 0)) -> ((always o2[t]:bv[1] = 1) && o2[0] = 0)"
	": T")

# (F i1) -> F(o1 & i1)
add_repl_test(fixpoint_route-sometimes_assumption
	"realizable (sometimes i1[t]:bv[1] = 1) -> (sometimes (o1[t]:bv[1] = 1 && i1[t] = 1))"
	": T")

# (GF i1) -> GF(i1 & X o1): a goal that reads one step back
add_repl_test(fixpoint_route-recurring_goal_reads_back
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (always sometimes (i1[t-1] = 1 && o1[t]:bv[1] = 1))"
	": T")

# G(o1 -> i1) & F o1 is unrealizable; with the assumption GF i1 the system
# waits for the input
add_repl_test(fixpoint_route-waits_for_assumption
	"realizable (always sometimes i1[t]:bv[1] = 1) -> ((always (o1[t]:bv[1] = 1 -> i1[t] = 1)) && (always sometimes o1[t] = 1))"
	": T")
add_repl_test(fixpoint_route-cannot_wait_without_assumption
	"realizable (always (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)) && (sometimes o1[t] = 1)"
	": F")

# With o1 constant and i1 alternating, both goals hold and the comparison
# at step 0 decides the formula. Guard it to ask the game separately.
add_repl_test(fixpoint_route-sometimes_goals_jointly_unreachable
	"sat (always o1[t]:bv[1] = o1[t-1]) && (sometimes o1[t] = i1[t]:bv[1]) && (sometimes o1[t] != i1[t])"
	"at step 0 is a read before step 0" FAIL_REGEX "%1: [TF]")
add_repl_test(fixpoint_route-sometimes_goals_jointly_unreachable_atomless
	"sat (always o1[t]:sbf = o1[t-1]) && (sometimes o1[t] = i1[t]:sbf) && (sometimes o1[t] != i1[t])"
	"at step 0 is a read before step 0" FAIL_REGEX "%1: [TF]")
foreach(_type "bv[1]" sbf)
	string(MAKE_C_IDENTIFIER "${_type}" _tag)
	add_repl_test(fixpoint_route-guarded_goals_jointly_unreachable_${_tag}
		"sat (always ([t > 0] -> o1[t]:${_type} = o1[t-1])) && (sometimes o1[t] = i1[t]:${_type}) && (sometimes o1[t] != i1[t])"
		": F" FAIL_REGEX "before step 0")
endforeach()
# one goal of two blocked, and a goal that the time meets by itself
add_repl_test(fixpoint_route-sometimes_goal_blocked_beside_another
	"sat (always (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)) && (sometimes o1[t] = 1) && (sometimes o2[t]:bv[1] = 1)"
	": F")
add_repl_test(fixpoint_route-sometimes_goal_met_by_time
	"sat (always (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 1)) && (sometimes (o1[t] = 1 || [t > 3]))"
	": T")

# an early instance: o1[0] = 0, o1[1] = 1, and at step 2 one of them equals i1[2]
add_repl_test(fixpoint_route-sometimes_reads_later_fixed_step
	"sat sometimes (o1[t]:bv[1] = i1[2]:bv[1] && [t < 2])" ": T")
# over more than two values two steps do not cover every input
add_repl_test(fixpoint_route-sometimes_reads_later_fixed_step_wide
	"sat sometimes (o1[t]:bv[2] = i1[2]:bv[2] && [t < 2])"
	": F")
add_repl_test(fixpoint_route-sometimes_goals_read_later_fixed_step
	"sat (sometimes (o1[t]:bv[1] = i1[2]:bv[1] && [t < 2])) && (sometimes (o1[t] != i1[2] && [t < 2]))"
	": T")
add_repl_test(fixpoint_route-sometimes_goals_read_later_fixed_step_held
	"sat (sometimes (o1[t]:bv[1] = i1[2]:bv[1] && [t < 2])) && (sometimes (o1[t] != i1[2] && [t < 2])) && (always o1[t] = o1[t-1])"
	": F")

# a fixed position read at every step: i1[0] is the same input at each of
# them, so an output equal to it is constant
add_repl_test(fixpoint_route-fixed_position_every_step
	"realizable always o1[t]:bv[1] = i1[0]:bv[1]" ": T")
add_repl_test(fixpoint_route-fixed_position_every_step_constant
	"realizable (always o1[t]:bv[1] = i1[0]:bv[1]) && (always ([t > 0] -> o1[t] = o1[t-1]))"
	": T")
add_repl_test(fixpoint_route-fixed_position_every_step_by_cases
	"realizable always ((i1[0]:bv[1] = 0 && o1[t]:bv[1] = 0) || (i1[0] = 1 && o1[t] = 1))"
	": T")
add_repl_test(fixpoint_route-fixed_position_against_read_back
	"realizable always (([t > 0] -> o1[t-1]:bv[1] = 0) && o1[0] = 1)" ": F")
# i1[3] is known from step 3 on
add_repl_test(fixpoint_route-fixed_input_known
	"sat always (o1[t]:bv[1] = i1[3]:bv[1] || [t < 3])"
	": T")
add_repl_test(fixpoint_route-fixed_input_not_known_yet
	"sat always (o1[t]:bv[1] = i1[3]:bv[1] || [t < 2])"
	": F")
add_repl_test(fixpoint_route-fixed_input_known_read_back
	"sat always (o1[t-1]:bv[1] = i1[3]:bv[1] || [t < 4])"
	": T")
add_repl_test(fixpoint_route-fixed_input_not_known_yet_read_back
	"sat always (o1[t-1]:bv[1] = i1[3]:bv[1] || [t < 3])"
	": F")

# fixed positions alone
add_repl_test(fixpoint_route-fixed_output_follows_input
	"realizable (i1[0]:bv[1] = 0 && o1[0]:bv[1] = 0) || (i1[0] = 1 && o1[0] = 1)"
	": T")
add_repl_test(fixpoint_route-fixed_input "realizable i1[0]:bv[1] = 0" ": F")

# the merge of the always statements holds the recurring goals too
add_repl_test(fixpoint_route-always_beside_recurring_goals
	"realizable (always o1[t]:bv[1] = i1[t]:bv[1]) && (always sometimes o2[t]:bv[1] = 0) && (always sometimes o2[t] = 1)"
	": T")

# an assumption at a fixed position, spelled with !=
add_repl_test(fixpoint_route-fixed_assumption
	"realizable i1[0]:bv[1] != 0 -> (i1[0] = 1 && (always sometimes o1[t]:bv[1] = 1))"
	": T")

# FG(o1 <-> i1), FG i1, and (FG i1) -> FG(o1 & i1)
add_repl_test(fixpoint_route-sometimes_always
	"realizable sometimes always o1[t]:bv[1] = i1[t]:bv[1]" ": T")
add_repl_test(fixpoint_route-sometimes_always_input
	"realizable sometimes always i1[t]:bv[1] = 1" ": F")
add_repl_test(fixpoint_route-sometimes_always_assumption
	"realizable (sometimes always i1[t]:bv[1] = 1) -> (sometimes always (o1[t]:bv[1] = 1 && i1[t] = 1))"
	": T")

# (GF i1) -> FG i1: the input alternates
add_repl_test(fixpoint_route-recurring_is_not_persistent
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (sometimes always i1[t] = 1)"
	": F")

# G(i1 -> F o1), and G(i1 -> F(o1 & i2)) without and with GF i2
add_repl_test(fixpoint_route-response
	"realizable always (i1[t]:bv[1] = 1 -> (sometimes o1[t]:bv[1] = 1))" ": T")
add_repl_test(fixpoint_route-response_without_assumption
	"realizable always (i1[t]:bv[1] = 1 -> (sometimes (o1[t]:bv[1] = 1 && i2[t]:bv[1] = 1)))"
	": F")
add_repl_test(fixpoint_route-response_with_assumption
	"realizable (always sometimes i2[t]:bv[1] = 1) -> (always (i1[t]:bv[1] = 1 -> (sometimes (o1[t]:bv[1] = 1 && i2[t] = 1))))"
	": T")

# !o1 U o1, !o1 U i1, !o1 W i1, o1 R i1
add_repl_test(fixpoint_route-until
	"realizable (o1[t]:bv[1] = 0) until (o1[t] = 1)" ": T")
add_repl_test(fixpoint_route-until_input
	"realizable (o1[t]:bv[1] = 0) until (i1[t]:bv[1] = 1)" ": F")
add_repl_test(fixpoint_route-weak_until
	"realizable (o1[t]:bv[1] = 0) weak_until (i1[t]:bv[1] = 1)" ": T")
add_repl_test(fixpoint_route-release
	"realizable (o1[t]:bv[1] = 1) release (i1[t]:bv[1] = 1)" ": F")
# F G(!o1 U i1), without and with G F i1
add_repl_test(fixpoint_route-until_from_some_step
	"realizable sometimes always ((o1[t]:bv[1] = 0) until (i1[t]:bv[1] = 1))"
	": F")
add_repl_test(fixpoint_route-until_from_some_step_with_assumption
	"realizable (always sometimes i1[t]:bv[1] = 1) -> (sometimes always ((o1[t]:bv[1] = 0) until (i1[t] = 1 && o1[t] = 1)))"
	": T")

# G(o1 <-> O i1), and G(o1 -> O i1) & F o1 without and with F i1
add_repl_test(fixpoint_route-once
	"realizable always (o1[t]:bv[1] = 1 <-> (once i1[t]:bv[1] = 1))" ": T")
add_repl_test(fixpoint_route-once_blocks_goal
	"realizable (always (o1[t]:bv[1] = 1 -> (once i1[t]:bv[1] = 1))) && (sometimes o1[t] = 1)"
	": F")
add_repl_test(fixpoint_route-once_with_assumption
	"realizable (sometimes i1[t]:bv[1] = 1) -> ((always (o1[t]:bv[1] = 1 -> (once i1[t] = 1))) && (sometimes o1[t] = 1))"
	": T")

# (G(!i1 & !o1)) | F(i1 & o1): neither side is realizable alone
add_repl_test(fixpoint_route-disjunction
	"realizable (always (i1[t]:bv[1] = 0 && o1[t]:bv[1] = 0)) || (sometimes (i1[t] = 1 && o1[t] = 1))"
	": T")

# a statement beside the implication, and two implications
add_repl_test(fixpoint_route-statement_beside_implication
	"realizable (always ([t > 0] -> o2[t]:bv[1] = i1[t-1]:bv[1])) && ((always sometimes i1[t] = 1) -> (always sometimes o2[t] = 0))"
	": F")
add_repl_test(fixpoint_route-two_implications
	"realizable ((always sometimes i1[t]:bv[1] = 1) -> (always sometimes (o1[t]:bv[1] = 1 && i1[t] = 1))) && ((always sometimes i2[t]:bv[1] = 1) -> (always sometimes (o2[t]:bv[1] = 1 && i2[t] = 1)))"
	": T")

# a run plays the strategy of the route: each recurring goal in turn
add_repl_test(fixpoint_route-run_two_recurring_goals
	"run 6 steps (always sometimes o1[t]:bv[1] = 0) && (always sometimes o1[t] = 1)."
	"o1\\[[0-5]\\] := 0.*o1\\[[0-5]\\] := 1.*o1\\[[0-5]\\] := 0"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_two_sometimes_goals
	"run 6 steps (sometimes o1[t]:bv[1] = 0) && (sometimes o1[t] = 1)."
	"o1\\[[0-5]\\] := (0.*o1\\[[0-5]\\] := 1|1.*o1\\[[0-5]\\] := 0)"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_goal_not_put_off
	"run 6 steps sometimes o1[t]:bv[1] = 1." "o1\\[[0-5]\\] := 1"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_alternation
	"run 4 steps (always ([t > 0] -> o1[t]:bv[1] != o1[t-1])) && (always sometimes o1[t] = 1)."
	"o1\\[0\\] := (0.*:= 1.*:= 0.*:= 1|1.*:= 0.*:= 1.*:= 0)"
	FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_until
	"run 6 steps (o1[t]:bv[1] = 0) until (o1[t] = 1)."
	"o1\\[[0-5]\\] := 1" FAIL_REGEX "unsat|Error")
add_repl_test(fixpoint_route-run_sometimes_always
	"run 8 steps (sometimes always o1[t]:bv[1] = 1) && o1[0] = 0."
	"o1\\[0\\] := 0.*o1\\[6\\] := 1.*o1\\[7\\] := 1"
	FAIL_REGEX "unsat|Error")
# the guarantees hold while the inputs keep the assumption
add_multiline_repl_test(fixpoint_route-run_arbiter
	"o1\\[0\\] := 1.*o1\\[1\\] := 0"
	STDIN "run ((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t] = 1 -> o1[t] = 0))).\\n1\\n0\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error")

# no ltlsynt to find: the verdict and the run come from the route alone, and
# with the route off the same formula ends in the error of the pipeline
set(_no_spot "TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=/nonexistent-dir-without-spot")
if(NOT CMAKE_CROSSCOMPILING_EMULATOR)
	add_raw_repl_test(fixpoint_route-realizable_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"realizable F (o1[t]:bv[1] = i1[t]:bv[1])\""
		": T")
	add_raw_repl_test(fixpoint_route-unrealizable_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"realizable (o1[t]:bv[1] = 0) U (i1[t]:bv[1] = 1)\""
		": F")
	add_raw_repl_test(fixpoint_route-run_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"run 6 steps (o1[t]:bv[1] = 0) until (o1[t] = 1).\""
		"o1\\[[0-5]\\] := 1" FAIL_REGEX "unsat|Error")
	add_raw_repl_test(fixpoint_route-nested_untils_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"realizable G F G ((o1[t]:bv[1] = 0) U (i1[t]:bv[1] = 1))\""
		": F")
	add_raw_repl_test(fixpoint_route-past_over_future_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"realizable G (o1[t]:bv[1] = 1 <-> O (i1[t]:bv[1] = 1 && F (i2[t]:bv[1] = 1)))\""
		": F")
	add_raw_repl_test(fixpoint_route-run_past_over_future_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"run 6 steps G ((o2[t]:bv[1] = 1) S (F (o1[t]:bv[1] = 1))).\""
		"o1\\[5\\] := " FAIL_REGEX "unsat|rror")
	# the values of the constant that win the game are read off it too
	add_raw_repl_test(fixpoint_route-run_constant_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"run 3 steps (always o1[t]:bv[1] = <:c>:bv[1]) && (sometimes o1[t] = 1).\""
		"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1"
		FAIL_REGEX "unsat|rror")
	add_raw_repl_test(fixpoint_route-option_off_asks_ltlsynt
		"${_no_spot} ${TAU_RUN} --ltl-fixpoint-route off -e \"realizable F (o1[t]:bv[1] = i1[t]:bv[1])\""
		"configuration error: (ltlsynt is neither in spot-bin|this build of tau \\(WebAssembly\\) cannot start other programs)"
		FAIL_REGEX "%[0-9]+: [TF]")
	# Without ltlsynt a disjunct that holds alone, whatever the inputs, decides.
	# One that reads fixed steps only was asked for some value of its inputs.
	set(_lost "(G (o1[t]:sbf = 1) && o1[0]:sbf = 0)")
	foreach(_case IN ITEMS
		"an_input#i1[0]:sbf = 1"
		"a_later_input#o2[0]:sbf = i1[1]:sbf"
		"an_input_beside_an_output#o2[0]:sbf = 0 && i1[2]:sbf != 0")
		string(REGEX REPLACE "#.*" "" _name "${_case}")
		string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
		add_raw_repl_test(fixpoint_route-disjunct_of_${_name}_without_ltlsynt
			"${_no_spot} ${TAU_RUN} --ltl-fixpoint-route off -e \"sat ${_lost} || ${_text}\""
			"configuration error: ltlsynt is neither in spot-bin|: F"
			FAIL_REGEX "%[0-9]+: T")
	endforeach()
	foreach(_case IN ITEMS
		"an_answer#o2[0]:sbf = i1[0]:sbf"
		"a_later_answer#o2[1]:sbf = i1[0]:sbf"
		"outputs#o2[0]:sbf = 0 && o2[1]:sbf != 0")
		string(REGEX REPLACE "#.*" "" _name "${_case}")
		string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
		add_raw_repl_test(fixpoint_route-disjunct_of_${_name}_without_ltlsynt
			"${_no_spot} ${TAU_RUN} --ltl-fixpoint-route off -e \"sat ${_lost} || ${_text}\""
			"%[0-9]+: T" FAIL_REGEX "%[0-9]+: F")
	endforeach()
	# with the default options: i2 = 0 and i1 = 0 defeat both disjuncts
	add_raw_repl_test(fixpoint_route-disjunct_beside_a_constant_in_a_value_without_ltlsynt
		"${_no_spot} ${TAU_RUN} -e \"sat (G i2[t]:tau & { G (i9[t]:sbf & <:c>:sbf = 0) }:tau = o1[t]:tau) && (G o1[t] != 0) || i1[0]:sbf = 1\""
		": F"
		FAIL_REGEX "%[0-9]+: T|configuration error")
endif()
# the steps between the named ones are read alike: one step that repeats
add_repl_test(fixpoint_route-far_step
	"realizable (G ([t = 1000000] <-> o1[t]:bv[1] = 1)) && (F (o1[t]:bv[1] = 1))"
	": T" TIMEOUT 60)
add_repl_test(fixpoint_route-far_step_blocked
	"realizable (G ([t < 1000000] -> o1[t]:bv[1] = 0)) && (F ([t <= 999999] && o1[t]:bv[1] = 1))"
	": F" TIMEOUT 60)

# Over finite traces, whose end the system chooses. The verdicts by meaning
# are in the ltl_finite suites, which decide each case with the route and
# without it; here no ltlsynt is found.
if(NOT CMAKE_CROSSCOMPILING_EMULATOR)
	function(finite_without_ltlsynt name formula verdict)
		add_raw_repl_test(fixpoint_route-finite_${name}_without_ltlsynt
			"${_no_spot} ${TAU_RUN} --ltl-semantics finite -e \"realizable ${formula}\""
			": ${verdict}" FAIL_REGEX "rror|UNKNOWN" REQUIRES bv)
	endfunction()
	# both values would recur up to the last step
	finite_without_ltlsynt(recurrence
		"(G F (o1[t]:bv[1] = 0)) && (G F (o1[t]:bv[1] = 1))" F)
	# the trace ends before an input has to be predicted
	finite_without_ltlsynt(weak_prediction
		"G (o1[t]:bv[1] = i1[t+1*]:bv[1])" T)
	finite_without_ltlsynt(response
		"G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))" T)
	finite_without_ltlsynt(past_over_future
		"(F (O (F (o2[t]:bv[1] = 1)))) && (G (o2[t]:bv[1] = 0))" F)
	# with the time constraint the second goal has a step after the first
	finite_without_ltlsynt(two_goals_in_order
		"(F ([t = 1] && o1[t]:bv[1] = 0)) && (F ([t = 2] && o1[t]:bv[1] = 1)) && (G [t <= 2])" T)
endif()

# A clause starts at its deepest lookback, and a past operator in it sees the
# steps before: at step 1 the first clause reads o2[0] = 1, and o1 = 1 has to
# hold at step 0 or 1.
set(_seen_before "(always (o2[t-1]:bv[1] = 0 || (once o1[t]:bv[1] = 1))) && o2[0]:bv[1] = 1")
add_repl_test(fixpoint_route-past_before_the_start
	"realizable {${_seen_before} && o1[0]:bv[1] = 1 && o1[1]:bv[1] = 0}:tau != 0"
	": T" REQUIRES tau bv)
add_repl_test(fixpoint_route-past_before_the_start_never
	"realizable {${_seen_before} && o1[0]:bv[1] = 0 && o1[1]:bv[1] = 0}:tau != 0"
	": F" REQUIRES tau bv)

add_repl_test(fixpoint_route-option
	"set ltl-fixpoint-route off. get ltl-fixpoint-route. set ltl-fixpoint-route on. get ltl-fixpoint-route"
	"ltl-fixpoint-route: *(off|false).*ltl-fixpoint-route: *(on|true)")

# the parts that share no output are games of their own
add_repl_test(fixpoint_route-parts_with_setting
	"realizable (always sometimes o1[t]:bv[1] = i1[t]:bv[1]) && (always (i2[t]:bv[1] = 1 -> (sometimes o2[t]:bv[1] = 1)))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*: T"
	ENV TAU_LTL_COMPOSITIONAL=on)
add_repl_test(fixpoint_route-unrealizable_part
	"realizable (always sometimes o1[t]:bv[1] = 1) && ((o2[t]:bv[1] = 0) until (i1[t]:bv[1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]2[^0-9].*: F"
	ENV TAU_LTL_COMPOSITIONAL=on)
set(_ten_responses "(always (i1[t]:bv[1] = 1 -> (sometimes o1[t]:bv[1] = 1)))")
foreach(_k RANGE 2 10)
	string(APPEND _ten_responses
		" && (always (i${_k}[t]:bv[1] = 1 -> (sometimes o${_k}[t]:bv[1] = 1)))")
endforeach()
add_repl_test(fixpoint_route-ten_responses
	"realizable ${_ten_responses}"
	"ltl_compositional_parts:[^\n]*10.*: T" TIMEOUT 60)
# In a verdict they are at any size: these read exactly 8 stream positions, and
# as one game the first took longer than ten responses do. In the second the
# environment wins the last part: it plays i4 = 1 once after each o4 = 0.
# No self-check: its run plays a formula of 8 positions as one game.
set(_three_pairs "((always sometimes i1[t]:bv[1] = 1) <-> (always sometimes o1[t]:bv[1] = 1))")
foreach(_k 2 3)
	string(APPEND _three_pairs
		" && ((always sometimes i${_k}[t]:bv[1] = 1) <-> (always sometimes o${_k}[t]:bv[1] = 1))")
endforeach()
add_repl_test(fixpoint_route-four_pairs_of_goals
	"realizable ${_three_pairs} && ((always sometimes i4[t]:bv[1] = 1) <-> (always sometimes o4[t]:bv[1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]4[^0-9].*: T"
	ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT 60)
add_repl_test(fixpoint_route-pairs_of_goals_beside_a_lost_part
	"realizable ${_three_pairs} && ((always sometimes i4[t]:bv[1] = 1) <-> (sometimes always o4[t]:bv[1] = 1))"
	"ltl_compositional_parts:[^\n]*[^0-9]4[^0-9].*: F" TIMEOUT 60)

# The direct route can serve all eight outputs in turn. If one must stop,
# the environment wins by asking for all of them at every step. Ask only
# for the verdict here, since the self-check also builds a program.
set(_eight_pairs "((always sometimes i1[t]:tau = 1) -> (always sometimes o1[t]:bv[1] = 1))")
set(_one_stops "(sometimes always !(o1[t]:bv[1] = 1))")
foreach(_k RANGE 2 8)
	set(_alone "")
	math(EXPR _below "${_k} - 1")
	foreach(_m RANGE 1 ${_below})
		string(APPEND _alone " && (always !(o${_k}[t]:bv[1] = 1 && o${_m}[t]:bv[1] = 1))")
	endforeach()
	string(APPEND _eight_pairs " && ((always sometimes i${_k}[t]:tau = 1) -> (always sometimes o${_k}[t]:bv[1] = 1))${_alone}")
	string(APPEND _one_stops " || (sometimes always !(o${_k}[t]:bv[1] = 1))")
endforeach()
add_repl_test(fixpoint_route-eight_recurring_grants
	"realizable ${_eight_pairs}"
	": T" FAIL_REGEX "ltlsynt_calls|UNKNOWN|Error"
	ENV TAU_LTL_SELF_CHECK_STEPS=0 REQUIRES bv tau TIMEOUT 60)
add_repl_test(fixpoint_route-one_grant_must_stop
	"realizable ${_eight_pairs} && (${_one_stops})"
	": F" FAIL_REGEX "ltlsynt_calls|UNKNOWN|Error"
	ENV TAU_LTL_SELF_CHECK_STEPS=0 REQUIRES bv tau TIMEOUT 60)

# The program of a formula nested deep meets a stronger formula. It is the same
# one twice in a session, with other work between, and in another process.
set(_deep "((i1[t]:bv[1] = 1) S ((((o2[t]:bv[1] = 1 && o1[t]:bv[1] = 1) R (historically o2[t]:bv[1] = 1)) S ((i1[t]:bv[1] = 1) W (historically o2[t]:bv[1] = 1))) S (((o2[t]:bv[1] = 1 -> i1[t]:bv[1] = 1) R ((i1[t]:bv[1] = 1) W (o2[t]:bv[1] = 1))) U (historically ((o2[t]:bv[1] = 1) W (o1[t]:bv[1] = 1)))))) W (historically ((!(sometimes (!(i1[t]:bv[1] = 1)))) W (sometimes (historically o2[t]:bv[1] = 1))))")
set(_deep_streams "i1 : bv[1] := in file(\\\"in\\\").\\n")
foreach(_run 1 2 3)
	set(_deep_run_${_run} "${_deep_streams}o1 : bv[1] := out file(\\\"a${_run}\\\").\\no2 : bv[1] := out file(\\\"b${_run}\\\").\\nrun 12 steps ${_deep}\\n")
endforeach()
add_raw_repl_test(fixpoint_route-same_program_each_time
	"d=$(mktemp -d) && cd \"$d\" && printf '0\\n1\\n1\\n0\\n0\\n0\\n1\\n0\\n0\\n1\\n0\\n0\\n' > in && printf '${_deep_run_1}realizable (always o3[t]:bv[8] = i3[t]:bv[8]) && (always sometimes o4[t]:sbf = i4[t]:sbf)\\n${_deep_run_2}q\\n' | ${TAU_RUN} -X && printf '${_deep_run_3}q\\n' | ${TAU_RUN} -X; echo steps=$(cat a1 b1 | wc -l); cmp a1 a2 && cmp b1 b2 && cmp a1 a3 && cmp b1 b3 && echo same; cd / && rm -rf \"$d\""
	"steps=24[\r\n]+same" REQUIRES hostfs bv sbf)
add_raw_repl_test(fixpoint_route-same_artifact_each_time
	"d=$(mktemp -d) && mkdir \"$d/a\" \"$d/b\" && for k in a b; do cd \"$d/$k\" && printf '${_deep}.\\n' > s.tau && ${TAU_RUN} gen s.tau -o g; done; cd \"$d\" && ls a/g && diff -r a b && echo same; cd / && rm -rf \"$d\""
	"main.cpp.*same" REQUIRES hostfs bv)

# Forty outputs that each keep their value, a bank of registers: the game relates
# each output to itself one step back, forty small conditions. A relation that
# doubled with each output would not end within the limit. With o0 = 0 each keeps
# its value, else each is free, so the conjunction has a program; with o7 = 0
# at step 0 and 1 at step 3, and o0 = 0 between, it has none.
set(_registers "")
foreach(_i RANGE 1 40)
	string(APPEND _registers
		" && (G ([t > 0] && o0[t]:bv[1] = 0 -> o${_i}[t]:TYPE = o${_i}[t-1]:TYPE))")
endforeach()
foreach(_type "bv[1]" "bv[8]" "sbf" "tau")
	string(REPLACE "TYPE" "${_type}" _bank "${_registers}")
	string(REGEX REPLACE "[][]" "" _name "${_type}")
	add_repl_test(fixpoint_route-forty_registers_${_name}
		"sat (G (o0[t]:bv[1] = 0))${_bank}" ": T[\r\n]"
		ENV TAU_TIME_LIMIT=60 REQUIRES bv)
	add_repl_test(fixpoint_route-forty_registers_${_name}_one_changes
		"sat (G (o0[t]:bv[1] = 0))${_bank} && o7[0]:${_type} = 0 && o7[3]:${_type} = 1"
		": F[\r\n]" ENV TAU_TIME_LIMIT=60 REQUIRES bv)
endforeach()

# An input that only the next step reads: the machine a run plays has to remember
# each bit of it, although no rule reads it at its own step.
add_raw_repl_test(fixpoint_route-run_remembers_an_input_for_the_next_step
	"printf '200\\n7\\n129\\n0\\n86\\n1\\n' > kept_input_i1.txt; printf 'i1 : bv[8] := in file(\"kept_input_i1.txt\")\\nrun 6 steps G ([t > 0] -> o1[t]:bv[8] = i1[t-1]:bv[8]) && G (F (o1[t]:bv[8] = {1}:bv[8] || o2[t]:bv[8] = {2}:bv[8]))\\nq\\n' | ${TAU_RUN}; r=$?; rm -f kept_input_i1.txt; exit $r"
	"o1\\[1\\] := [{]? ?200 ?[}]?\n.*o1\\[2\\] := [{]? ?7 ?[}]?\n.*o1\\[3\\] := [{]? ?129 ?[}]?\n.*o1\\[4\\] := [{]? ?0 ?[}]?\n.*o1\\[5\\] := [{]? ?86 ?[}]?\n"
	FAIL_REGEX "Error|Assertion|Aborted"
	REQUIRES bv hostfs)

# A revision asks its formulas at the step of the update, step 1 here, and the
# time constraints and the fixed steps of the run stay where they are: a step
# already played is no step where a goal can still be met.
# From step 1 on o1 is 0, so the clause that says so gives way to the update.
# The other one admits the update, o2 being 1 while o1 is, and stays.
add_multiline_repl_test(fixpoint_route-update_after_a_time_constraint
	"Updated specification[^\n]*o2\\[t\\]"
	STDIN "run 4 steps (always u[t] = i1[t]) && (always ([t >= 1] -> o1[t]:bv[1] = 0)) && (always (o1[t]:bv[1] = 1 -> ((o2[t]:bv[1] = 1) U (o1[t]:bv[1] = 0)))).\\nsometimes o1[t]:bv[1] = 1.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o1\\[1\\] := 1[\r\n]+o2\\[1\\] := 0|o1\\[2\\] := 1[\r\n]+o2\\[2\\] := 0|o1\\[3\\] := 1[\r\n]+o2\\[3\\] := 0"
	REQUIRES tau bv)
# The update asks o1 = 1 or o2 = 1 at step 1, where the run has both at 0: one
# of the two gives way, and the clause of o3 stays.
add_multiline_repl_test(fixpoint_route-update_at_a_fixed_step
	"Updated specification[^\n]*o3\\[t\\]"
	STDIN "run 4 steps (always u[t] = i1[t]) && o1[1]:bv[1] = 0 && o2[1]:bv[1] = 0 && (always (o1[t]:bv[1] = 1 -> ((o3[t]:bv[1] = 1) U (o1[t]:bv[1] = 0)))).\\n(o1[t]:bv[1] = 1) U (o2[t]:bv[1] = 1).\\nF.\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "o1\\[1\\] := 0[\r\n]+o2\\[1\\] := 0"
	REQUIRES tau bv)

# Values read only through equalities get codes when the type has enough of
# them for all streams of a window to differ. A hundred outputs are a hundred
# independent facts: the verdict takes no longer than reading them.
foreach(_case "sbf|sbf" "bv8|bv[8]" "tau|tau")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _type)
	set(_facts "")
	foreach(_i RANGE 1 100)
		list(APPEND _facts "o${_i}[0]:${_type} = 0")
	endforeach()
	list(JOIN _facts " && " _facts)
	set(_requires "")
	if(_type MATCHES "^bv")
		set(_requires REQUIRES bv)
	endif()
	add_repl_test(fixpoint_route-hundred_outputs_${_name}
		"sat ${_facts}" ": T(\r|\n|$)" NO_TRACE
		FAIL_REGEX ": F(\r|\n|$)|limit reached|out of memory|UNKNOWN|Error"
		FLAGS --memory-limit 1500 --time-limit 60 --ltl-self-check-steps 0
		${_requires})
endforeach()
# The count at its bound: `n` outputs that differ from 0, from 1 and from one
# another need n + 2 values; when they differ from each other's complements
# too, 2 n + 2, since a value and its complement are two. bv[3] has 8. (The
# self-check is off: these cases ask for the verdict, not for a run.)
function(fixpoint_route_different_outputs name type n complements answer other)
	set(_parts "")
	foreach(_i RANGE 1 ${n})
		list(APPEND _parts "o${_i}[t]:${type} != 0" "o${_i}[t] != 1")
		foreach(_j RANGE 1 ${_i})
			if(_j LESS _i)
				list(APPEND _parts "o${_i}[t] != o${_j}[t]")
				if(complements)
					list(APPEND _parts "o${_i}[t] != o${_j}[t]'")
				endif()
			endif()
		endforeach()
	endforeach()
	list(JOIN _parts " && " _parts)
	set(_requires "")
	if(type MATCHES "^bv")
		set(_requires REQUIRES bv)
	endif()
	add_repl_test(fixpoint_route-different_outputs_${name}
		"sat G (${_parts})" ": ${answer}(\r|\n|$)" NO_TRACE
		FAIL_REGEX ": ${other}(\r|\n|$)|UNKNOWN|Error"
		FLAGS --ltl-self-check-steps 0 ${_requires})
endfunction()
fixpoint_route_different_outputs(bv3_six bv[3] 6 OFF T F)
fixpoint_route_different_outputs(bv3_seven bv[3] 7 OFF F T)
fixpoint_route_different_outputs(bv3_three_and_complements bv[3] 3 ON T F)
fixpoint_route_different_outputs(bv3_four_and_complements bv[3] 4 ON F T)
fixpoint_route_different_outputs(bv2_three bv[2] 3 OFF F T)
fixpoint_route_different_outputs(sbf_five_and_complements sbf 5 ON T F)
fixpoint_route_different_outputs(tau_five_and_complements tau 5 ON T F)

# products, quotients and remainders of two streams, wider than the bits that
# the game takes as codes when their diagram stays small
foreach(_w 9 12 16)
	foreach(_op "*" "/" "%")
		string(REPLACE "*" "product" _name "${_op}")
		string(REPLACE "/" "quotient" _name "${_name}")
		string(REPLACE "%" "remainder" _name "${_name}")
		add_repl_test(fixpoint_route-${_name}_of_two_streams_bv${_w}
			"realizable G o1[t]:bv[${_w}] = i1[t] ${_op} i2[t]" ": T[\r\n]"
			ENV TAU_TIME_LIMIT=60 REQUIRES bv)
	endforeach()
endforeach()
# i1 = 0 has no inverse
add_repl_test(fixpoint_route-no_inverse_of_zero
	"realizable G o1[t]:bv[16] * i1[t] = {1}:bv[16]" ": F[\r\n]"
	ENV TAU_TIME_LIMIT=60 REQUIRES bv)
# 0 % 1 is 0
add_repl_test(fixpoint_route-remainder_differs_from_the_value
	"realizable G (o1[t]:bv[16] = i1[t] % i2[t] && o1[t] != i1[t])" ": F[\r\n]"
	ENV TAU_TIME_LIMIT=60 REQUIRES bv)

# Eight requests, one granted at a time and none before it was asked: the run
# remembers what is asked in bits it keeps to itself. Only request 5 is made.
add_multiline_repl_test(fixpoint_route-run_many_requests
	"o5\\[[0-9]\\] := 1"
	STDIN "run 10 steps (G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))) && (G (i2[t]:bv[1] = 1 -> F (o2[t]:bv[1] = 1))) && (G (i3[t]:bv[1] = 1 -> F (o3[t]:bv[1] = 1))) && (G (i4[t]:bv[1] = 1 -> F (o4[t]:bv[1] = 1))) && (G (i5[t]:bv[1] = 1 -> F (o5[t]:bv[1] = 1))) && (G (i6[t]:bv[1] = 1 -> F (o6[t]:bv[1] = 1))) && (G (i7[t]:bv[1] = 1 -> F (o7[t]:bv[1] = 1))) && (G (i8[t]:bv[1] = 1 -> F (o8[t]:bv[1] = 1))) && (G !(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o3[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o4[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o4[t]:bv[1] = 1)) && (G !(o3[t]:bv[1] = 1 && o4[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o5[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o5[t]:bv[1] = 1)) && (G !(o3[t]:bv[1] = 1 && o5[t]:bv[1] = 1)) && (G !(o4[t]:bv[1] = 1 && o5[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o6[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o6[t]:bv[1] = 1)) && (G !(o3[t]:bv[1] = 1 && o6[t]:bv[1] = 1)) && (G !(o4[t]:bv[1] = 1 && o6[t]:bv[1] = 1)) && (G !(o5[t]:bv[1] = 1 && o6[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o3[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o4[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o5[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o6[t]:bv[1] = 1 && o7[t]:bv[1] = 1)) && (G !(o1[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o2[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o3[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o4[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o5[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o6[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && (G !(o7[t]:bv[1] = 1 && o8[t]:bv[1] = 1)) && ((o1[t]:bv[1] = 0) W (i1[t]:bv[1] = 1)) && ((o2[t]:bv[1] = 0) W (i2[t]:bv[1] = 1)) && ((o3[t]:bv[1] = 0) W (i3[t]:bv[1] = 1)) && ((o4[t]:bv[1] = 0) W (i4[t]:bv[1] = 1)) && ((o5[t]:bv[1] = 0) W (i5[t]:bv[1] = 1)) && ((o6[t]:bv[1] = 0) W (i6[t]:bv[1] = 1)) && ((o7[t]:bv[1] = 0) W (i7[t]:bv[1] = 1)) && ((o8[t]:bv[1] = 0) W (i8[t]:bv[1] = 1))\n0\n0\n0\n0\n1\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\n0\nq\n"
	FAIL_REGEX "o[1-46-8]\\[[0-9]\\] := 1|o__bit|rror|nrealizable" REQUIRES bv)

# Outputs that share nothing are games of their own over points of an order:
# twelve points that are never compared can stand in 28 billion orders.
set(_copies "")
set(_points "")
foreach(_i RANGE 1 6)
	list(APPEND _copies "o${_i}[t]:qlt = i${_i}[t]:qlt")
	list(APPEND _points "o${_i}[t]:qlt = {${_i}}:qlt")
endforeach()
list(JOIN _copies " && " _copies)
list(JOIN _points " && " _points)
foreach(_cmd realizable sat)
	add_repl_test(fixpoint_route-points_copied-${_cmd}
		"${_cmd} always (${_copies})" "%1: T" REQUIRES qlt)
	add_repl_test(fixpoint_route-points_fixed-${_cmd}
		"${_cmd} always (${_points} && o7[t]:qlt = i7[t]:qlt)" "%1: T"
		REQUIRES qlt)
	# one of them would have to know the next input
	add_repl_test(fixpoint_route-points_copied_one_ahead-${_cmd}
		"${_cmd} always (${_copies} && o7[t]:qlt = i7[t+1]:qlt)" "%1: F"
		REQUIRES qlt)
	# a goal beside them
	add_repl_test(fixpoint_route-points_copied_and_a_goal-${_cmd}
		"${_cmd} (always (${_copies})) && (G (F (o7[t]:qlt > i7[t]:qlt)))"
		"%1: T" REQUIRES qlt)
endforeach()

# The points of one game are related only where they are compared: a value above
# six copies joins them, and a step held from the start stands beside the inputs
# of three steps.
set(_above "")
foreach(_i RANGE 1 6)
	string(APPEND _above " && o7[t]:qlt > o${_i}[t]:qlt")
endforeach()
add_repl_test(fixpoint_route-points_joined_by_one
	"realizable always (${_copies}${_above})" "%1: T" REQUIRES qlt)
add_repl_test(fixpoint_route-points_joined_by_one_fixed
	"realizable always (${_copies}${_above} && o7[t]:qlt = {1}:qlt)" "%1: F"
	REQUIRES qlt)
# and a program plays them, each copy its input: two steps whose inputs are
# ordered differently, with equal ones among them
string(REPLACE "\\n" "" _above "${_above}")
add_multiline_repl_test(fixpoint_route-points_joined_by_one_run
	"o1\\[0\\] := 3\n(.*\n)?o2\\[0\\] := 1\n(.*\n)?o6\\[0\\] := 2\n(.*\n)?o1\\[1\\] := 0\n(.*\n)?o4\\[1\\] := 7\n(.*\n)?o6\\[1\\] := 5\n"
	STDIN "run 2 steps (always (${_copies}${_above})) && (G (F (o7[t]:qlt > i7[t]:qlt)))\\n3\\n1\\n2\\n1\\n3\\n2\\n9\\n0\\n4\\n5\\n7\\n6\\n5\\n1\\nq\\n"
	FAIL_REGEX "Error|error:|Assertion|Aborted"
	REQUIRES qlt)
# from step 2 on o1 repeats the inputs, and it stays what it was at step 1
add_repl_test(fixpoint_route-points_beside_a_held_step
	"realizable G ((i2[2]:qlt = o1[t]:qlt) || ({0}:qlt < o1[t]:qlt)) && G (o1[t+1]:qlt = o1[1]:qlt) && G ([t >= 2] -> (o1[t]:qlt = i2[t-2]:qlt))"
	"%1: F" REQUIRES qlt)
# without the copy it may stay at any value above 0
add_repl_test(fixpoint_route-points_beside_a_held_step_free
	"realizable G ((i2[2]:qlt = o1[t]:qlt) || ({0}:qlt < o1[t]:qlt)) && G (o1[t+1]:qlt = o1[1]:qlt) && G ([t >= 2] -> (i2[t-2]:qlt = i2[t-2]:qlt || o1[t]:qlt = i2[t-1]:qlt))"
	"%1: T" REQUIRES qlt)

# Over finite traces what is asked at the end is asked of one step, and the
# requests are bits as over infinite ones. At a last step with every request
# all grants are due at once.
set(_answered "(G (o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1))")
set(_one_at_a_time "${_answered}")
foreach(_i RANGE 1 8)
	string(APPEND _answered " && (G (i${_i}[t]:bv[1] = 1 -> F (o${_i}[t]:bv[1] = 1)))")
	foreach(_j RANGE 1 8)
		if(_j GREATER _i)
			string(APPEND _one_at_a_time
				" && (G !(o${_i}[t]:bv[1] = 1 && o${_j}[t]:bv[1] = 1))")
		endif()
	endforeach()
endforeach()
add_repl_test(fixpoint_route-finite_many_requests
	"realizable ${_answered}" "%1: T"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
# Steps that never meet in a comparison are games of their own: a look back over
# 48 steps, read at 24 and 48 alone, is one over 2, for each of 24 remainders.
# Each writing says the same; as one game with a window of 48 bits it had no
# answer in 90 seconds. The program that a checked verdict needs is that game.
function(add_copies_tests name far near before)
	set(_now "o1[t]:bv[1]")
	set(_far "o1[t-${far}]:bv[1]")
	set(_near "o1[t-${near}]:bv[1]")
	set(_late "[t > ${before}]")
	set(_i 0)
	foreach(_case IN ITEMS
		"valid F (${_late} && !(${_now} = ${_far} && (${_near} & ${_now}) = 0))|F"
		"sat G (${_late} -> (${_now} = ${_far} && (${_near} & ${_now}) = 0))|T"
		"sat (G (${_late} -> ${_now} = ${_far})) && (G (${_late} -> (${_near} & ${_now}) = 0))|T"
		"sat (G (${_late} -> (${_now} & ${_near}) = 0)) && (G (${_late} -> ${_far} = ${_now}))|T"
		"sat G ([t >= ${far}] -> (${_now} = ${_far} && !(${_near} = 1 && ${_now} = 1)))|T"
		"sat G (!${_late} OR !(${_now} != ${_far}) && (${_near} & ${_now}) = 0)|T"
		"sat !(F (${_late} && (${_now} != ${_far} OR (${_near} & ${_now}) != 0)))|T"
		"valid (F (${_late} && ${_now} != ${_far})) OR (F (${_late} && (${_near} & ${_now}) != 0))|F"
		"sat G (o1[t+${far}]:bv[1] = ${_now} && (o1[t+${near}]:bv[1] & o1[t+${far}]:bv[1]) = 0)|T"
		"sat (G (${_late} -> (${_now} = ${_far} && (${_near} & ${_now}) = 0))) && o1[${far}]:bv[1] = 1 && o1[${near}]:bv[1] = 1|F"
		"sat (G (${_late} -> (${_now} = ${_far} && (${_near} & ${_now}) = 0))) && o1[${far}]:bv[1] = 1 && o1[0]:bv[1] = 1|T"
		"sat G (${_late} -> (${_now} = ${_far} && (${_near} & ${_now}) = 0 && o1[${far}]:bv[1] = 1 && o1[${near}]:bv[1] = 1))|F"
		"sat G (${_late} -> (${_now} = ${_far} && (${_near} & ${_now}) = 0 && o1[${far}]:bv[1] = 1 && o1[0]:bv[1] = 1))|T"
		"realizable G (${_late} -> (${_now} = i1[t]:bv[1] && ${_now} = ${_far}))|F"
		"realizable G (${_late} -> (${_now} = i1[t-${near}]:bv[1]))|T")
		math(EXPR _i "${_i} + 1")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _question)
		list(GET _case 1 _is)
		string(REPLACE " OR " " || " _question "${_question}")
		add_repl_test(fixpoint_route-${name}_${_i}
			"${_question}" "%[0-9]+: ${_is}[\r\n]" NO_TRACE
			FAIL_REGEX "could not be decided|UNKNOWN|Error"
			TIMEOUT 60 FLAGS --ltl-self-check-steps 0 REQUIRES bv)
	endforeach()
endfunction()
add_copies_tests(steps_24_apart 48 24 47)
# twice as far is the same game
add_copies_tests(steps_48_apart 96 48 95)
# one always or two: the distances count that are read together
add_repl_test(fixpoint_route-steps_apart_beside_an_earlier_one
	"sat G ([t > 47] -> (o1[t]:bv[1] = o1[t-48]:bv[1] && o1[t-1]:bv[1] = 1))" ": T"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_apart_beside_an_earlier_one_in_two
	"sat (G ([t > 47] -> o1[t]:bv[1] = o1[t-48]:bv[1])) && (G ([t > 47] -> o1[t-1]:bv[1] = 1))" ": T"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
# As many kinds of steps as the constraints and the fixed steps tell apart, however
# far apart the steps are that read each other.
add_repl_test(fixpoint_route-steps_very_far_apart
	"sat always o1[t+1073741823]:bv[1] = o1[t]:bv[1]" ": T"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_fixed_ones
	"sat (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = 0 && o1[2]:bv[1] = 1"
	": F" REQUIRES bv)
# What two kinds of steps share is one for both: a constant chosen once, an input, a
# past operator, which remembers every step. A function chosen once is refused.
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_constant_1
	"sat (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = <:c>:bv[1] && o1[1]:bv[1] != <:c>:bv[1] && o1[2]:bv[1] = 0 && o1[3]:bv[1] = 0"
	": F" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_constant_2
	"sat (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = <:c>:bv[1] && o1[1]:bv[1] != <:c>:bv[1] && o1[2]:bv[1] = 0 && o1[3]:bv[1] = 1"
	": T" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_input_1
	"realizable (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = i1[0]:bv[1] && o1[1]:bv[1] = i1[0]:bv[1]"
	": T" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_input_2
	"realizable (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = i1[1]:bv[1] && o1[1]:bv[1] = i1[1]:bv[1]"
	": F" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_past_1
	"sat (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = 0 && (sometimes !((o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1) S (o1[t]:bv[1] = 0)))"
	": F" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_past_2
	"sat (G ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[1]:bv[1] = 0 && (sometimes !((o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1) S (o1[t]:bv[1] = 0)))"
	": T" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_function
	"realizable ex f:bf<bv[1]>[1->1] ((always ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = f(0) && o1[1]:bv[1] = f(0))"
	"%1: T" REQUIRES bv)
add_repl_test(fixpoint_route-steps_2_apart_with_a_shared_function_lost
	"realizable ex f:bf<bv[1]>[1->1] ((always ([t > 1] -> o1[t]:bv[1] = o1[t-2]:bv[1])) && o1[0]:bv[1] = f(0) && o1[1]:bv[1] = f(0) && o1[2]:bv[1] != o1[3]:bv[1])"
	"%1: F" REQUIRES bv)
# Lost where one kind of steps is, also beside one that nobody decides: the even steps
# ask for two factors below 2^64 of the prime 2^127 - 1.
add_repl_test(fixpoint_route-steps_2_apart_beside_an_undecided_one
	"sat (G ([t > 1] -> o1[t]:bv[128] = o1[t-2]:bv[128])) && (o1[0]:bv[128] * o1[2]:bv[128] = {170141183460469231731687303715884105727}:bv[128] && (o1[0]:bv[128] >> {64}:bv[128]) = 0 && (o1[2]:bv[128] >> {64}:bv[128]) = 0) && o1[1]:bv[128] = 0 && o1[3]:bv[128] = {1}:bv[128]"
	": F" FLAGS --bv-solve-timeout 1 --ltl-self-check-steps 0
	TIMEOUT 120 REQUIRES bv)
# 7 and 5 steps are read together: one game
add_repl_test(fixpoint_route-steps_that_all_meet
	"sat (G ([t > 6] -> (o1[t]:bv[1] = o1[t-7]:bv[1] && o1[t]:bv[1] != o1[t-5]:bv[1])))"
	": F" REQUIRES bv)

# A statement over far fixed steps is read comparison by comparison, wherever it
# stands: two of them in one letter were read at the later step, through a
# window as long as the steps between them.
function(add_fixed_steps_tests first second)
	set(_a "o1[0]:sbf = 0")
	set(_b "o1[${first}]:sbf = 0")
	set(_c "o1[${second}]:sbf = 1")
	set(_step "([t > 0] -> o1[t]:sbf = o1[t-1]:sbf')")
	set(_i 0)
	foreach(_case IN ITEMS
		"realizable G(${_a} && ${_step} && ${_b} && ${_c})|T"
		"realizable ${_a} && (G ${_step}) && ${_b} && ${_c}|T"
		"realizable (G(${_a} && ${_step})) && ${_b} && ${_c}|T"
		"realizable G(${_a} && (G ${_step}) && ${_b} && ${_c})|T"
		"realizable (G(${_a} && ${_b} && ${_c})) && (G ${_step})|T"
		"realizable ${_a} && (G ([t > 0] -> (o1[t]:sbf = o1[t-1]:sbf' && ${_b} && ${_c})))|T"
		"realizable G((${_c} && ${_a}) && (${_b} && ${_step}))|T"
		"realizable !(F(o1[0]:sbf != 0 OR !${_step} OR o1[${first}]:sbf != 0 OR o1[${second}]:sbf != 1))|T"
		"sat G(${_a} && ${_step} && ${_b} && ${_c})|T"
		"sat G(o1[t]:sbf = o2[t]:sbf && ${_b} && ${_c})|T"
		"realizable G(${_a} && ${_step} && ${_b} && o1[${second}]:sbf = 0)|F")
		math(EXPR _i "${_i} + 1")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _question)
		list(GET _case 1 _is)
		string(REPLACE " OR " " || " _question "${_question}")
		add_repl_test(fixpoint_route-fixed_steps_${first}_${second}_${_i}
			"${_question}" "%[0-9]+: ${_is}[\r\n]" NO_TRACE
			FAIL_REGEX "could not be decided|UNKNOWN|Error"
			TIMEOUT 60 FLAGS --ltl-self-check-steps 0)
	endforeach()
endfunction()
add_fixed_steps_tests(1000 2001)
add_fixed_steps_tests(100000 200001)
add_fixed_steps_tests(10000000 20000001)
# Many statements over fixed steps that brackets hold together, beside one that
# moves: each is taken out by its connectives, not by cases of its comparisons.
set(_pairs "")
set(_apart "o1[0]:bv[1] = 0")
foreach(_i RANGE 0 38 2)
	math(EXPR _j "${_i} + 1")
	string(APPEND _pairs "(o1[${_i}]:bv[1] = 0 || o1[${_j}]:bv[1] = 1) && ")
endforeach()
foreach(_i RANGE 1 19)
	set(_apart "(${_apart} ^^ o1[${_i}]:bv[1] = 0)")
endforeach()
add_repl_test(fixpoint_route-twenty_pairs_of_fixed_steps
	"realizable G (${_pairs}o2[t]:bv[1] = i1[t]:bv[1])" ": T"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-twenty_fixed_steps_told_apart
	"realizable G (${_apart} && o2[t]:bv[1] = i1[t]:bv[1])" ": T"
	FLAGS --ltl-self-check-steps 0 REQUIRES bv)
# two statements over one step that together hold always, below one that moves
add_repl_test(fixpoint_route-fixed_steps_that_hold_together
	"realizable G (o2[t]:bv[1] = i1[t]:bv[1] || (!(<:c>:bv[1] = 0 || o1[0]:bv[1] = 0) && !(!(<:c>:bv[1] = 0) || o1[0]:bv[1] = 1) && o2[t]:bv[1] = 0))"
	": T" FLAGS --ltl-self-check-steps 0 REQUIRES bv)
add_repl_test(fixpoint_route-finite_many_requests_one_grant
	"realizable ${_answered} && ${_one_at_a_time}" "%1: F"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)

# A program that defines each output once by its equivalence, twenty requests
# with three outputs each: whether one is asked, whether it is new, and the bit
# that remembers it. Each output has one definition, by the inputs and the step
# before, so it is realizable. How the rules are ordered and grouped says nothing,
# so it may cost nothing either: as one game ten requests took five times as long
# sorted by kind as one after the other. No self-check, whose program is one game.
function(defined_outputs name rules verdict)
	set(_other T)
	if(verdict STREQUAL "T")
		set(_other F)
	endif()
	add_multiline_repl_test(fixpoint_route-${_outputs}_outputs_${name}
		": ${verdict}[\r\n]" FAIL_REGEX ": ${_other}[\r\n]|UNKNOWN|Error"
		STDIN "${_streams}realizable ${rules}\\nq\\n"
		ENV TAU_LTL_SELF_CHECK_STEPS=0 TIMEOUT ${_limit} REQUIRES bv)
endfunction()
# @p rules, each under its own `always`, and all under one
function(defined_outputs_by name rules)
	list(JOIN rules ")) && (always (" _each)
	defined_outputs(${name} "(always (${_each}))" T)
	list(JOIN rules ") && (" _one)
	defined_outputs(${name}_under_one_always "always ((${_one}))" T)
endfunction()
foreach(_n 20 40)
	set(_streams "")
	set(_asked "")
	set(_new "")
	set(_kept "")
	set(_written "")
	set(_swapped "")
	foreach(_i RANGE 1 ${_n})
		string(APPEND _streams "q${_i} : bv[1] := in console\\nd${_i} : bv[1] := out console\\nn${_i} : bv[1] := out console\\nk${_i} : bv[1] := out console\\n")
		set(_d "d${_i}[t] = 1 <-> q${_i}[t] = 1")
		set(_e "n${_i}[t] = 1 <-> (d${_i}[t] = 1 && k${_i}[t] = 0)")
		set(_k "k${_i}[t] = 1 <-> ([t > 0] && d${_i}[t-1] = 1)")
		list(APPEND _asked "${_d}")
		list(APPEND _new "${_e}")
		list(APPEND _kept "${_k}")
		list(APPEND _written "${_d}" "${_e}" "${_k}")
		list(APPEND _swapped "q${_i}[t] = 1 <-> d${_i}[t] = 1"
			"(k${_i}[t] = 0 && d${_i}[t] = 1) <-> n${_i}[t] = 1"
			"(d${_i}[t-1] = 1 && [t > 0]) <-> k${_i}[t] = 1")
	endforeach()
	math(EXPR _outputs "3 * ${_n}")
	math(EXPR _limit "${_n} + 10")
	defined_outputs_by(as_written "${_written}")
	defined_outputs_by(sides_swapped "${_swapped}")
	defined_outputs_by(by_kind "${_asked};${_new};${_kept}")
	set(_backwards "${_written}")
	list(REVERSE _backwards)
	defined_outputs_by(backwards "${_backwards}")
	# every seventh rule, round and round: 7 divides neither number of rules
	set(_mixed "")
	foreach(_i RANGE 1 ${_outputs})
		math(EXPR _at "(7 * ${_i}) % ${_outputs}")
		list(GET _written ${_at} _rule)
		list(APPEND _mixed "${_rule}")
	endforeach()
	defined_outputs_by(mixed "${_mixed}")
	list(JOIN _mixed ")) && (always (" _rules)
	# against the first definition at step 0, and only where a request came before
	defined_outputs(one_defined_twice
		"(always (${_rules})) && (always (n1[t] = 1 <-> q1[t] = 0))" F)
	defined_outputs(one_never_kept
		"(always (${_rules})) && (always ([t > 0] -> k1[t] = 0))" F)
endforeach()

# A time constraint stands beside what it is read with. Before all comparisons, 30 of
# them would be remembered together: a table of 2^30 nodes.
set(_cases "")
foreach(_i RANGE 0 29)
	math(EXPR _in "${_i} + 1")
	list(APPEND _cases "([t = ${_i}] -> o1[t]:sbf = i${_in}[t]:sbf)")
endforeach()
list(JOIN _cases " && " _cases)
add_repl_test(fixpoint_route-a_case_for_each_of_30_steps "sat always (${_cases})" ": T")
# The same with one stream, read at a fixed step in each case: these comparisons are
# copies of one, and each constraint stands beside its own copy.
set(_cases "")
foreach(_i RANGE 0 29)
	list(APPEND _cases "([t = ${_i}] -> o1[t]:sbf = i1[${_i}]:sbf)")
endforeach()
list(JOIN _cases " && " _cases)
add_repl_test(fixpoint_route-a_case_for_each_of_30_fixed_steps "sat always (${_cases})" ": T")
unset(_cases)
# a value at every step beside one 50 steps on, which has a case for each step before it
add_repl_test(fixpoint_route-every_step_beside_step_50
	"sat always (o1[t]:sbf = o1[50]:sbf')" ": F")
add_repl_test(fixpoint_route-every_step_beside_step_50_kept
	"sat always (([t > 0] -> o1[t]:sbf = o1[t-1]:sbf) && o1[t]:sbf = o1[50]:sbf)" ": T")
