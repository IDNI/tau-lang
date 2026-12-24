cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# A comparison that reads the value of a quantifier across a temporal operator, as
# `o1[t] = x` in `all x:sbf sometimes o1[t] = x`, is decided by no road when the type
# has infinitely many values. The formula around it is answered where the answer
# does not hang on it: F when the formula has no program with the comparison true, T
# when it has one with it false. Between the two it is refused.
# Each question stands in many writings: the answer may not hang on the writing.

include(add_repl_test)

set(_undecided "all x:sbf always (o2[t]:sbf = 0 || sometimes o1[t]:sbf = x)")
set(_refused "not decided yet|no rule decides|could not be decided|must be scoped|Error")

# a question of each entry "name#text" of the list, answered by each command
function(undecided_part_tests group commands answer)
	set(_other F)
	if(answer STREQUAL F)
		set(_other T)
	endif()
	foreach(_case IN LISTS ARGN)
		string(REGEX REPLACE "#.*" "" _name "${_case}")
		string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
		foreach(_command IN LISTS commands)
			add_repl_test(undecided_part-${group}_${_name}_${_command}
				"${_command} ${_text}" "%1: ${answer}[\r\n]"
				FAIL_REGEX "%1: ${_other}|${_refused}" TIMEOUT 60
				${_verdict_alone})
		endforeach()
	endforeach()
endfunction()

# ── F: two rules that no step can meet, however their starts are written ────


set(_writings
	"no_start#(always @A[t]) && (always @B[t])"
	"ahead#(always @A[t+1]) && (always @B[t+1])"
	"one_always#(always (@A[t+1] && @B[t+1]))"
	"swapped#(always @B[t+1]) && (always @A[t+1])"
	"negated#!(sometimes !(@A[t+1])) && !(sometimes !(@B[t+1]))"
	"before#(always ([t < 1] || @A[t])) && (always ([t < 1] || @B[t]))"
	"after#(always ([t > 0] -> @A[t])) && (always ([t > 0] -> @B[t]))"
	"one_guard#(always ([t >= 1] -> (@A[t] && @B[t])))"
	"unequal#(always ([t != 0] -> @A[t])) && (always ([t = 0] || @B[t]))"
	"two_starts#(always ([t > 0] -> @A[t])) && (always ([t > 3] -> @B[t]))"
	"two_ahead#(always @A[t+1]) && (always @B[t+2])"
	"one_ahead#(always @A[t+1]) && (always @B[t])"
	"mixed#(always @A[t+1]) && (always ([t > 0] -> @B[t]))"
	# the numbers larger
	"ahead_2#(always @A[t+2]) && (always @B[t+2])"
	"ahead_96#(always @A[t+96]) && (always @B[t+96])"
	"after_96#(always ([t > 96] -> @A[t])) && (always ([t > 96] -> @B[t]))"
	"starts_96_192#(always ([t > 96] -> @A[t])) && (always ([t > 192] -> @B[t]))")
set(_rules)
foreach(_writing IN LISTS _writings)
	string(REGEX REPLACE "@A(\\[[^]]*\\])" "o1\\1:sbf = 0" _writing "${_writing}")
	string(REGEX REPLACE "@B(\\[[^]]*\\])" "o1\\1:sbf = 1" _writing "${_writing}")
	string(REGEX REPLACE "#" "#(${_undecided}) && " _writing "${_writing}")
	list(APPEND _rules "${_writing}")
endforeach()
undecided_part_tests(rules "sat" F ${_rules})

# ── F: what stands beside the part has no program, over several steps ───────
undecided_part_tests(beside "sat;realizable" F
	"later_step#(${_undecided}) && (always o1[t+1]:sbf = 0) && o1[3]:sbf = 1"
	"some_step#(${_undecided}) && (always o1[t+1]:sbf = 0) && (sometimes o1[t+2]:sbf = 1)"
	"some_step_no_start#(${_undecided}) && (always o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)"
	"again_and_again#(${_undecided}) && (always o1[t+1]:sbf = 0) && (always sometimes o1[t]:sbf = 1)"
	"until#(${_undecided}) && (always o1[t]:sbf = 0) && ((o3[t]:sbf = 0) until (o1[t]:sbf = 1))"
	"chain#(${_undecided}) && (always o1[t+1]:sbf = o1[t]:sbf) && o1[0]:sbf = 0 && o1[5]:sbf = 1"
	"at_one_step#(${_undecided}) && (always ([t = 3] -> (o1[t]:sbf = 0 && o1[t]:sbf = 1)))"
	"the_input#(${_undecided}) && (always o1[t+1]:sbf = i1[t+1]:sbf) && (always o1[t+1]:sbf = 0)"
	"a_shared_output#(${_undecided}) && (always o1[t]:sbf = 0) && (always (o2[t]:sbf = 0 || o1[t]:sbf = 1)) && o2[4]:sbf = 1"
	"under_a_negation#!((sometimes (ex x:sbf (o2[t]:sbf != 0 && always o1[t]:sbf != x))) || (sometimes o1[t]:sbf != 0)) && o1[2]:sbf = 1"
	"with_sometimes_ex#(sometimes (ex x:sbf (x != 0 && always (o1[t]:sbf & x = 0)))) && (always o1[t+1]:sbf = 0) && (always o1[t+1]:sbf = 1)"
	"in_one_always#(always ((all x:sbf (sometimes o1[t]:sbf = x)) && o3[t]:sbf = 0)) && (always o3[t+1]:sbf = 1)"
	"over_tau#(all x:tau always (o2[t] = 0 || sometimes o1[t] = x)) && (always o1[t] = 0) && (sometimes o1[t] = 1)"
	# a part of it can be decided, and is false
	"decided_apart#(always (o2[t]:sbf = 0)) && (all x:sbf ((always ((o2[t]:sbf != 0) -> (sometimes (o1[t]:sbf = x)))) && (ex y:sbf (always (o1[t+1]:sbf = x))))) && (o1[0]:sbf = 0) && (o1[2]:sbf = 1)"
	"never_equal#(all x:sbf (always ((o2[t+1]:sbf = o2[t]:sbf) || (sometimes (o1[t]:sbf = x))))) && (always ((o1[t+2]:sbf != o1[t+2]:sbf) && (sometimes (o2[t+2]:sbf = 1)))) && (o1[0]:sbf = 0)")
add_repl_test(undecided_part-beside_over_bv
	"sat (all x:sbf always (o2[t]:bv[2] = {0}:bv[2] || sometimes o1[t]:sbf = x)) && (always o2[t+1]:bv[2] = o2[t]:bv[2] + {1}:bv[2]) && (always o2[t]:bv[2] != {3}:bv[2])"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|${_refused}" TIMEOUT 60 REQUIRES bv)

add_repl_test(undecided_part-beside_decided_apart_over_bv
	"sat (always (o2[t]:bv[1] = 0)) && (all x:sbf ((always ((o2[t]:bv[1] != 0) -> (sometimes (o1[t]:sbf = x)))) && (ex y:sbf (always (o1[t+1]:sbf = x))))) && (o1[0]:sbf = 0) && (o1[2]:sbf = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|${_refused}" TIMEOUT 60 REQUIRES bv)
add_repl_test(undecided_part-beside_never_equal_over_bv
	"sat (all x:sbf (always ((o2[t+1]:bv[1] = o2[t]:bv[1]) || (sometimes (o1[t]:sbf = x))))) && (always ((o1[t+2]:sbf != o1[t+2]:sbf) && (sometimes (o2[t+2]:bv[1] = 1)))) && (o1[0]:sbf = 0)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|${_refused}" TIMEOUT 60 REQUIRES bv)

# ── T: a program without the part's help ────────────────────────────────────
set(_after "sometimes o1[t]:sbf = x")
undecided_part_tests(from_step_1 "sat;realizable" T
	"ahead#(${_undecided}) && (always o2[t+1]:sbf = 0)"
	"swapped#(always o2[t+1]:sbf = 0) && (${_undecided})"
	"before#(${_undecided}) && (always ([t < 1] || o2[t]:sbf = 0))"
	"after#(${_undecided}) && (always ([t > 0] -> o2[t]:sbf = 0))"
	"quantifier_inside#(always (all x:sbf (o2[t]:sbf = 0 || ${_after}))) && (always o2[t+1]:sbf = 0)"
	"quantifier_last#(always (o2[t]:sbf = 0 || (all x:sbf (${_after})))) && (always o2[t+1]:sbf = 0)"
	"implies#(all x:sbf always (o2[t]:sbf != 0 -> ${_after})) && (always o2[t+1]:sbf = 0)"
	"negated#!(sometimes (ex x:sbf (o2[t]:sbf != 0 && always o1[t]:sbf != x))) && (always o2[t+1]:sbf = 0)"
	"one_always#(always ((o2[t]:sbf = 0 || (all x:sbf (${_after}))) && o2[t+1]:sbf = 0))"
	"ahead_twice#(${_undecided}) && (always o2[t+2]:sbf = 0) && o2[1]:sbf = 0"
	"step_0_written#(${_undecided}) && (always o2[t+1]:sbf = 0) && o2[0]:sbf = 0")
undecided_part_tests(in_one_always "sat;realizable" T
	"part_first#always ((o2[t]:sbf = 0 || (all x:sbf (${_after}))) && o2[t]:sbf = 0)"
	"part_last#always (o2[t]:sbf = 0 && (o2[t]:sbf = 0 || (all x:sbf (${_after}))))"
	"two_always#(always (o2[t]:sbf = 0 || (all x:sbf (${_after})))) && (always o2[t]:sbf = 0)"
	"quantifier_outside#(all x:sbf always ((o2[t]:sbf = 0 || ${_after}) && o2[t]:sbf = 0))"
	"quantifier_apart#(${_undecided}) && (always o2[t]:sbf = 0)"
	"implies#always ((o2[t]:sbf != 0 -> (all x:sbf (${_after}))) && o2[t]:sbf = 0)"
	"negated#!(sometimes ((o2[t]:sbf != 0 && (ex x:sbf (always o1[t]:sbf != x))) || o2[t]:sbf != 0))"
	"never_nonzero#(always (o2[t]:sbf = 0 || (all x:sbf (${_after})))) && !(sometimes o2[t]:sbf != 0)"
	"three_times#always ((o2[t]:sbf = 0 || (all x:sbf (${_after}))) && o2[t]:sbf = 0 && (o2[t]:sbf = 0 || o3[t]:sbf = 0))"
	"no_part_needed#always (o2[t]:sbf = 0 || (o2[t]:sbf = 0 && (all x:sbf (${_after}))))")
# beside rules that can be met, and starts that do not overlap
undecided_part_tests(can_be_met "realizable" T
	"alone#(${_undecided}) && o3[0]:sbf = 0"
	"rule#(${_undecided}) && (always o1[t+1]:sbf = 0)"
	"some_step#(${_undecided}) && (always o3[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)"
	"input#(${_undecided}) && (always o3[t]:sbf = i1[t]:sbf)"
	"before_and_after#(${_undecided}) && (always ([t < 1] || o1[t]:sbf = 0)) && (always ([t >= 1] || o1[t]:sbf = 1))"
	"step_0_is_free#(${_undecided}) && (always o1[t+1]:sbf = 0) && o1[0]:sbf = 1"
	"fixed_step_in_an_always#(${_undecided}) && (always ([t > 0] -> o1[t]:sbf = 0)) && (always o1[0]:sbf = 1)"
	"another_side#(${_undecided}) && ((always ([t > 0] -> (o1[t]:sbf = 0 && o1[t]:sbf = 1))) || o3[0]:sbf = 0)")

# The program of the T runs, and every output of the text is one of the run.
add_repl_test(undecided_part-run
	"run 3 steps (${_undecided}) && (always o2[t+1]:sbf = 0) && o3[0]:sbf = 1"
	"o2\\[1\\] := 0.*o2\\[2\\] := 0" FAIL_REGEX "o2\\[[12]\\] := 1|o3\\[0\\] := 0|${_refused}"
	TIMEOUT 60)
add_repl_test(undecided_part-run_names_every_output
	"run 2 steps (${_undecided}) && (always o2[t]:sbf = 0)"
	"o1\\[0\\] := " FAIL_REGEX "${_refused}" TIMEOUT 60)

# ── valid, the negation ─────────────────────────────────────────────────────
undecided_part_tests(of_the_negation "valid" T
	"disjunction#(sometimes (ex x:sbf (i2[t]:sbf != 0 && always i1[t]:sbf != x))) || (sometimes i1[t]:sbf != 0) || i1[3]:sbf = 0"
	"contradiction#!((${_undecided}) && (always o1[t]:sbf = 0) && (always o1[t]:sbf = 1))")
undecided_part_tests(of_the_negation "valid" F
	"met#!((${_undecided}) && (always o2[t+1]:sbf = 0))")

# ── a part and its negation: one letter where nothing is asked of an input ──
set(_all "(all x:sbf sometimes o1[t]:sbf = x)")
undecided_part_tests(both_ways "sat;realizable" F
	"same#always (${_all} && !${_all})"
	"some_step#sometimes (${_all} && !${_all})"
	"always#(always ${_all}) && (sometimes !${_all})"
	"xor#always (${_all} ^^ ${_all})"
	"dual#always (${_all} && (ex x:sbf (always o1[t]:sbf != x)))"
	"dual_negated#always (${_all} && (ex x:sbf (always !(o1[t]:sbf = x))))"
	"other_name#always (${_all} && !(all y:sbf sometimes o1[t]:sbf = y))"
	"other_sides#always (${_all} && !(all x:sbf sometimes x = o1[t]:sbf))"
	"dual_other_sides#always (${_all} && (ex x:sbf (always x != o1[t]:sbf)))")
# With inputs a program would have to foretell the part: here it equals a
# formula about the inputs, so the formula is true, and no F may come.
set(_seen "all x:sbf (sometimes (i1[t]:sbf != 0 && (o3[t]:sbf & x = 0 || o3[t]:sbf & x != 0)))")
add_repl_test(undecided_part-with_an_input_no_letter
	"realizable (${_seen}) <-> (sometimes i1[t]:sbf != 0)" "%1: T|not decided yet|no rule decides"
	FAIL_REGEX "%1: F|must be scoped" TIMEOUT 60)
add_repl_test(undecided_part-with_an_input_no_letter_sat
	"sat (${_seen}) <-> (sometimes i1[t]:sbf != 0)" "%1: T|not decided yet|no rule decides"
	FAIL_REGEX "%1: F|must be scoped" TIMEOUT 60)

# ── still refused: the answer hangs on the part ─────────────────────────────
foreach(_case IN ITEMS
	"one_of_two#all x:sbf ((always o1[t]:sbf = x) || (sometimes o2[t]:sbf = x))"
	"under_always#always (all x:sbf (sometimes (o1[t]:sbf = x)))"
	"a_value_still_to_come#ex x:sbf ((sometimes ([t > 0] && i1[t]:sbf = x)) && (always (o1[t]:sbf = x || i1[t]:sbf != x)))")
	string(REGEX REPLACE "#.*" "" _name "${_case}")
	string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
	add_repl_test(undecided_part-refused_${_name} "realizable ${_text}"
		"not decided yet|no rule decides" FAIL_REGEX "%1: |must be scoped" TIMEOUT 60)
endforeach()
# ── the value of the quantifier as the first move of a player ───────────────
# F: the inputs name an x at step 0 that no program meets
undecided_part_tests(first_move_of_the_inputs "sat;realizable" F
	"in_the_quantifier#(${_undecided}) && (always o1[t]:sbf = 0) && (always o2[t]:sbf = 1)"
	"of_the_input#(always (o3[t]:sbf = 0)) && (always (all x:sbf (sometimes i1[t]:sbf = x)))"
	"alone#all x:sbf (sometimes i1[t]:sbf = x)"
	"negated#!(ex x:sbf (always i1[t]:sbf != x))")
# T: the values of a type can be counted, so a program can write them all in turn. It needs
# a memory without an end, so there is none to run, and the verdict is asked without the
# check that plays it.
set(_verdict_alone ENV TAU_LTL_SELF_CHECK_STEPS=0)
undecided_part_tests(every_value_in_turn "sat;realizable" T
	"alone#all x:sbf (sometimes o1[t]:sbf = x)")
unset(_verdict_alone)
# T: a program names the x at step 0
undecided_part_tests(first_move_of_the_program "sat;realizable" T
	"beside_an_input#ex x:sbf always (o1[t]:sbf = x | i1[t]:sbf)"
	"negated#!(all x:sbf (sometimes o1[t]:sbf != x | i1[t]:sbf))"
	"between_two_outputs#ex x:sbf always (o1[t]:sbf <= x && o2[t]:sbf >= x && o2[t]:sbf != 1)")
# One x serves every step. Under the `always` it may be another one at each: then step 3
# does not bind step 0.
set(_between "o1[t]:sbf <= x && x <= o2[t]:sbf")
set(_apart "o1[0]:sbf = 1 && o2[3]:sbf = 0 && (always ([t = 0] || o1[t]:sbf = 0)) && (always ([t = 3] || o2[t]:sbf = 1))")
undecided_part_tests(one_value_for_all_steps "sat;realizable" F
	"between#(ex x:sbf always (${_between})) && ${_apart}"
	"one_that_serves_all#(ex x:sbf always (o1[t]:sbf | x) = 1) && (ex x:sbf always (o1[t]:sbf & x) != 0) && o1[2]:sbf = 0")
undecided_part_tests(a_value_for_each_step "sat;realizable" T
	"between#(always (ex x:sbf (${_between}))) && ${_apart}")
# The x may hang on an input after step 0, which no program names there.
undecided_part_tests(a_value_named_later "realizable" T
	"by_an_input#ex x:sbf (i1[2]:sbf = x && (always ([t >= 3] -> o1[t]:sbf = x)))")
# A quantifier outside every temporal operator is asked at step 0: as it is typed, or
# in the instance at step 0 that a read back writes out. The answer of each is F.
foreach(_case IN ITEMS
	"same#${_all} && !${_all}"
	"dual#${_all} && (ex x:sbf (always o1[t]:sbf != x))"
	"xor#${_all} ^^ ${_all}"
	"beside_rules#${_all} && (always o1[t]:sbf = 0)"
	"back#(${_undecided}) && (always ([t > 0] -> o1[t-1]:sbf = 0)) && (always ([t > 0] -> o1[t-1]:sbf = 1))"
	"starred#(${_undecided}) && (always o1[t-1*]:sbf = 0) && (always o1[t-1*]:sbf = 1)")
	string(REGEX REPLACE "#.*" "" _name "${_case}")
	string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
	foreach(_command IN ITEMS sat realizable)
		add_repl_test(undecided_part-outside_${_name}_${_command}
			"${_command} ${_text}" "%1: F[\r\n]"
			FAIL_REGEX "%1: T|${_refused}" TIMEOUT 60)
	endforeach()
endforeach()
# In a file a constant is read while p is still a call, so the check of the text does
# not see the quantifier. The decision of the constant took `sometimes o1[t] = x` for a
# statement of its own, and each of these had the answer of the other type turned
# round. It is refused, or it has the right answer, which the decision by independent
# parts can give. With one bit x is written out: these say what is right.
# file_test(<name> <the specification, @T the type> <the answer with bv[1]>)
function(file_test name spec right)
	set(_spec "p(x:@T) := sometimes o1[t]:@T = x.\\n${spec}\\n")
	set(_runs "Execution step: 0")
	set(_unsat "Tau specification is unsat")
	set(_wrong "${_unsat}")
	if(right STREQUAL "unsat")
		set(_wrong "${_runs}")
	endif()
	string(REPLACE "@T" "sbf" _sbf "${_spec}")
	string(REPLACE "@T" "bv[1]" _bit "${_spec}")
	add_raw_repl_test(undecided_part-file_${name}
		"printf '${_sbf}' > undecided_${name}.tau && printf '\\n\\nq\\n' | ${TAU_RUN} undecided_${name}.tau; r=$?; rm -f undecided_${name}.tau; echo rc=$r"
		"not decided yet|no rule decides|could not be decided|${_${right}}"
		FAIL_REGEX "${_wrong}|Updated specification|Assertion|Aborted"
		TIMEOUT 60 REQUIRES hostfs)
	add_raw_repl_test(undecided_part-file_${name}_bit
		"printf '${_bit}' > undecided_${name}_bit.tau && printf '\\n\\nq\\n' | ${TAU_RUN} undecided_${name}_bit.tau; r=$?; rm -f undecided_${name}_bit.tau; echo rc=$r"
		"${_${right}}" FAIL_REGEX "could not be decided|Assertion|Aborted"
		TIMEOUT 60 REQUIRES hostfs bv)
endfunction()
# A call that brings the quantifier in: the value that a stream keeps is not read off the
# stream there yet, so the file is refused, or it runs. It is never called unsatisfiable.
foreach(_case IN ITEMS "alone#o5[t] != 0"
	"changes#o5[t] & {o1[0]:sbf = 0 && o1[1]:sbf = 1} = 0"
	"meets#o5[t] & {o1[0]:sbf = 0} != 0")
	string(REGEX REPLACE "#.*" "" _name "${_case}")
	string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
	add_raw_repl_test(undecided_part-file_kept_value_${_name}
		"printf 'p(x:sbf) := always o1[t]:sbf = x.\\nalways (o5[t] = {ex x:sbf p(x)} && ${_text}).\\n' > undecided_kept_${_name}.tau && printf '\\n\\nq\\n' | ${TAU_RUN} undecided_kept_${_name}.tau; r=$?; rm -f undecided_kept_${_name}.tau; echo rc=$r"
		"Execution step: 0|not decided yet|no rule decides|could not be decided" FAIL_REGEX "unsat|Assertion|Aborted"
		TIMEOUT 60 REQUIRES hostfs)
endforeach()
# The other statements of such a constant keep their first step: step 0 breaks the `always`
add_repl_test(undecided_part-call_beside_a_first_step
	"p(x:sbf) := x = 0. c():tau := { (ex x:sbf p(x)) && (always (o1[t]:sbf | o2[t]:sbf = 1)) && o1[0]:sbf = 0 && o2[0]:sbf = 0 }. p(x:sbf) := always o1[t]:sbf = x. sat c() = 0"
	"%1: T[\r\n]|not decided yet|no rule decides|could not be decided" FAIL_REGEX "%1: F" TIMEOUT 60)
set(_zero "{always o1[t]:@T = 0}")
file_test(meet "always (o5[t] = {all x:@T p(x)} && o5[t] & ${_zero} = 0)." runs)
file_test(both "(always o5[t] = {all x:@T p(x)}) && (always o6[t] = ${_zero}) && (always o5[t] & o6[t] != 0)."
	unsat)
file_test(below "always (o5[t] = {all x:@T p(x)} && o5[t] <= ${_zero}\\x27)." runs)
file_test(join "always (o5[t] = {all x:@T p(x)} && (o5[t] | ${_zero}\\x27) = ${_zero}\\x27)."
	runs)
file_test(complement "always (o5[t] = {all x:@T p(x)}\\x27 && o5[t] & ${_zero} = ${_zero})."
	runs)
file_test(update "(always ([t = 0] -> u[t] = {all x:@T p(x)})) && (always ([t > 0] -> u[t] = 0)) && (always o1[t]:@T = 0)."
	runs)
# at the prompt: with o1 = 0 at every step the program is not in the first set
add_repl_test(undecided_part-prompt_constant
	"p(x:sbf) := sometimes o1[t]:sbf = x. sat (always o5[t] = {all x:sbf p(x)}) && (always o5[t] & {always o1[t]:sbf = 0} != 0)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|${_refused}" TIMEOUT 60)

# No comparison reads x across an operator here, so there is nothing to replace: the
# run asked for the same formula again without an end. It is refused, or it runs.
foreach(_case IN ITEMS
	"iff#(o1[t]:sbf = x) <-> (sometimes o3[t]:sbf = 0)"
	"cases#(o1[t]:sbf = x || (sometimes o3[t]:sbf = 0)) && (o1[t]:sbf != x || (always o4[t]:sbf = 0))")
	string(REGEX REPLACE "#.*" "" _name "${_case}")
	string(REGEX REPLACE "^[^#]*#" "" _text "${_case}")
	add_repl_test(undecided_part-nothing_to_replace_${_name}
		"run 2 steps always (ex x:sbf (${_text}))"
		"not decided yet|no rule decides|o1\\[1\\] := " FAIL_REGEX "unsat|unrealizable" TIMEOUT 60)
endforeach()

# The two questions have a bounded work: these were refused at once before there were
# any, and may not run on now. The answers are F and T.
add_repl_test(undecided_part-bounded_many_propositions
	"valid !(((ex x:sbf (sometimes (always (((o1[t+2]:sbf != x) && (([t >= 2]) && (o1[t-2]:sbf = x))) || ((o2[t+1]:bv[1] = 0) && (o1[t+1]:sbf = x)))))) || (always ((o1[t]:sbf = o1[t]:sbf) && (o2[t]:bv[1] = 1)))) && (always (sometimes (o1[t+2]:sbf = o1[t]:sbf))) && (o1[0]:sbf = 1) && (o1[1]:sbf = 1))"
	"not decided yet|no rule decides|%1: F" FAIL_REGEX "%1: T" TIMEOUT 60 REQUIRES bv)
add_repl_test(undecided_part-bounded_long_formula
	"realizable (sometimes ((o1[t+2]:sbf = o1[t+1]:sbf) || (all x:sbf ((always (sometimes (((o1[t+1]:sbf = x) && (o2[t+2]:bv[1] != o2[t]:bv[1])) <- (([t >= 2]) && (o1[t-2]:sbf != x))))) && (always (sometimes (x != o1[t]:sbf))))))) && (always (o1[t]:sbf = 0)) && (always ((o2[t]:bv[1] = 0) || (sometimes (o2[t+2]:bv[1] != 1)))) && (o1[1]:sbf = 0) && (o1[2]:sbf = 0)"
	"not decided yet|no rule decides|%1: T" FAIL_REGEX "%1: F" TIMEOUT 60 REQUIRES bv)
# Another reason for a refusal stays the answer.
add_repl_test(undecided_part-a_type_error_stays
	"sat (${_undecided}) && (always o1[t]:bv[2] = {1}:bv[2])"
	"[Tt]ype|[Cc]onflict" FAIL_REGEX "%1: [TF][\r\n]" TIMEOUT 60 REQUIRES bv)
# Two equal reads of which one normal form picks the earlier: it ends.
add_repl_test(undecided_part-normal_form_ends
	"n always ((all x:sbf (sometimes o1[t]:sbf = x)) && o3[t]:sbf = o3[t-1]:sbf && o3[t]:sbf != 0)"
	"%1: always" FAIL_REGEX "${_refused}" TIMEOUT 60)
# A finite trace can end before the start of the two rules.
add_repl_test(undecided_part-finite_trace_ends_before
	"sat (${_undecided}) && (always ([t > 0] -> (o1[t]:sbf = 0 && o1[t]:sbf = 1)))"
	"%1: T[\r\n]" FLAGS --ltl-semantics finite FAIL_REGEX "%1: F|${_refused}"
	TIMEOUT 60)
