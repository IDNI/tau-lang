include(add_repl_test)

#
# The operators past G and F, the negative decisions, a run and a revision over
# each algebra, with the verdicts of the bv[1] table in
# test_repl-ltl_operator_matrix.cmake: an output atom the system can always
# meet and an input atom it cannot.
#

# ba_operators(<ba> <output atom> <input atom>)
function(ba_operators ba o i)
	# the self-check compares the values of the run, which nlang asks its
	# oracle, and no oracle is set up here
	set(_env)
	if(ba STREQUAL "nlang")
		set(_env ENV TAU_LTL_SELF_CHECK_STEPS=0)
	endif()
	foreach(_case
			"once|G(O(${o}))|G(O(${i}))"
			"historically|G(H(${o}))|G(H(${i}))"
			"trigger|G((${i}) T (${o}))|G((${o}) T (${i}))"
			"since|G((${i}) S (${o}))|G((${o}) S (${i}))"
			"release|(${i}) R (${o})|(${o}) R (${i})"
			"weak_until|(${o}) W (${i})|(${i}) W (G(!(${i})))")
		string(REPLACE "|" ";" _parts "${_case}")
		list(GET _parts 0 _op)
		list(GET _parts 1 _real)
		list(GET _parts 2 _unreal)
		add_repl_test(ba_operators-${ba}-${_op}-realizable
			"realizable ${_real}" ": T\n" NO_TRACE ${_env} REQUIRES ltlsynt ${ba})
		add_repl_test(ba_operators-${ba}-${_op}-unrealizable
			"realizable ${_unreal}" ": F\n" NO_TRACE REQUIRES ltlsynt ${ba})
	endforeach()
	set(_clash "(G (${o})) && (F (!(${o})))")
	add_repl_test(ba_operators-${ba}-unsat
		"unsat ${_clash}" ": T\n" NO_TRACE REQUIRES ltlsynt ${ba})
	add_repl_test(ba_operators-${ba}-unrealizable
		"unrealizable ${_clash}" ": T\n" NO_TRACE REQUIRES ltlsynt ${ba})
	add_repl_test(ba_operators-${ba}-valid_tautology
		"valid G((${o}) || !(${o}))" ": T\n" NO_TRACE REQUIRES ltlsynt ${ba})
	add_repl_test(ba_operators-${ba}-valid_not_tautology
		"valid G(${o})" ": F\n" NO_TRACE REQUIRES ltlsynt ${ba})
endfunction()

foreach(_ba tau sbf qint hsb nlang)
	ba_operators(${_ba} "o1[t]:${_ba} = 1" "i1[t]:${_ba} = 1")
endforeach()
# A qlt stream holds points, so its typed 1 is no value of a stream.
ba_operators(qlt "o1[t]:qlt > {0}:qlt" "i1[t]:qlt > {0}:qlt")

# ba_run(<ba> <bottom printed> <top printed>): the run takes the typed 0, and a
# revision on stdin moves it to the typed 1 from the next step.
function(ba_run ba bottom top)
	add_repl_test(ba_run-${ba}-always
		"run 2 steps G (o1[t]:${ba} = 0)" "o1\\[1\\] := ${bottom}"
		NO_TRACE REQUIRES ${ba})
	add_multiline_repl_test(ba_run-${ba}-revision
		"o1\\[0\\] := ${bottom}.*Updated specification.*o1\\[1\\] := ${top}"
		STDIN "disable benchmarks\\nrun 2 steps G(u[t] = i1[t] && o1[t]:${ba} = 0).\\nalways o1[t]:${ba} = 1.\\nF.\\nq\\nq\\n"
		REQUIRES ${ba})
endfunction()

ba_run(qint bot top)
ba_run(hsb bot top)
ba_run(nlang nothing everything)

# The program of each algebra with no emitter of its own prints what run prints.
include(add_compile_test)
add_compile_run_test(ba_compile-hsb 2 "G (o1[t]:hsb = {top}:hsb).")
add_compile_run_test(ba_compile-qint 2 "G (o1[t]:qint = { [1,2) }:qint).")
# every byte of a string reaches the program, a quote and a zero byte among them
add_compile_run_test(ba_compile-str 2 "G (o1[t]:str = { \"a \"\"b\"\" }\" }:str && o2[t]:str = { #x00ff22 }:str).")
add_compile_run_test(ba_compile-str_invented 4 "G ([t > 0] -> (o1[t]:str != o1[t-1]:str && o1[t]:str != { \"\" }:str)).")
add_compile_run_test(ba_compile-str_strategy 5 "(G ([t > 0] -> o1[t]:str != o1[t-1]:str)) && (F (o1[t]:str = { \"a\" }:str))")
# strings made up and copied by one rule (docs/design/strings.md, "Which string a
# program gives"), without a game and, for a goal, with one
add_compile_run_test(ba_compile-str_choice 4 "G (([t = 0] -> (o1[t]:str != { \"\" }:str && o2[t]:str = o1[t]:str)) && ([t > 0] -> ((o1[t]:str = o1[t-1]:str || o1[t]:str = o2[t-1]:str) && o2[t]:str != o1[t-1]:str && o2[t]:str != o2[t-1]:str))).")
add_compile_run_test(ba_compile-str_choice_for_a_goal 4 "(always (([t = 0] -> (o1[t]:str != { \"\" }:str && o2[t]:str = o1[t]:str)) && ([t > 0] -> ((o1[t]:str = o1[t-1]:str || o1[t]:str = o2[t-1]:str) && o2[t]:str != o1[t-1]:str && o2[t]:str != o2[t-1]:str)))) && (always sometimes o9[t]:bv[1] = 1:bv[1])")
# The specification leaves a choice, and the program takes the value that run takes
# (README, "Execution"): the first number that is allowed, -1 before -2, the output with
# the first name at 0, and one of two sets.
add_compile_run_test(ba_compile-choice_of_a_number 3 "G (o1[t]:bv[8] > {2}:bv[8]).")
add_compile_run_test(ba_compile-choice_of_a_negative_number 3 "G (o1[t]:int[8] < {0}:int[8]).")
add_compile_run_test(ba_compile-choice_between_two_outputs 3 "G (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1).")
add_compile_run_test(ba_compile-choice_that_remembers 5 "G ([t > 0] -> (o1[t]:bv[4] != o1[t-1]:bv[4] && o1[t]:bv[4] > {1}:bv[4])).")
add_compile_run_test(ba_compile-choice_of_a_set 3 "G (o1[t]:sbf = {a}:sbf || o1[t]:sbf = {b}:sbf).")
# The string is chosen before the number, though o1 is the first name.
add_compile_run_test(ba_compile-choice_of_a_string_first 3 "G ((o2[t]:str = { \"b\" }:str && o1[t]:bv[2] = 0) || (o2[t]:str = { \"a\" }:str && o1[t]:bv[2] = {1}:bv[2])).")
# a constant the structure decides: the oracle is not asked
add_compile_run_test(ba_compile-nlang 2 "G (o1[t]:nlang = {(it rains) or (not (it rains))}:nlang).")
