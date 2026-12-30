#
# error-quits: a line whose command fails ends tau with exit code 1
#

include(add_repl_test)

# add_error_quits_test(<name> <cmd> <error regex>)
#
# Runs `tau --error-quits -e "<cmd>"` and passes when tau exits with 1 after
# printing the error. POSIX only.
function(add_error_quits_test test_name test_cmd error_regex)
	add_raw_repl_test(error_quits-${test_name}
		"out=$(${TAU_RUN} --error-quits -e \"${test_cmd}\" 2>&1); echo \"exit=$? $out\""
		"^exit=1 .*${error_regex}" NO_FAIL_REGEX ${ARGN})
endfunction()

# A definition that never reaches a normal form fails each verdict command.
set(_osc "f(x) := f(x)'.")
set(_osc_error "comes back to itself with the same arguments")
add_error_quits_test(sat "${_osc} sat f(1) = 0" "${_osc_error}")
add_error_quits_test(valid "${_osc} valid f(1) = 0" "${_osc_error}")
add_error_quits_test(unsat "${_osc} unsat f(1) = 0" "${_osc_error}")
add_error_quits_test(realizable "${_osc} realizable f(1) = 0" "${_osc_error}")
add_error_quits_test(unrealizable "${_osc} unrealizable f(1) = 0" "${_osc_error}")
add_error_quits_test(normalize "${_osc} n f(1) = 0" "${_osc_error}")
# A core is looked for only in a specification that sat and realizable
# accept, so these fail with the same error.
add_error_quits_test(unrealizable_core "${_osc} unrealizable_core f(1) = 0"
	"${_osc_error}")
add_error_quits_test(explain "${_osc} explain f(1) = 0" "${_osc_error}")
add_error_quits_test(run_setup "${_osc} run f(1) = 0" "${_osc_error}")
add_error_quits_test(run_no_session "run" "no run to continue")

# Under --error-quits a refused command ends the line and tau: a history
# entry that does not exist inside a formula, and a definition that does not
# type on an `overflow off` line. No command after it runs (no `%` after the
# error).
add_error_quits_test(missing_history_entry "x = 0. sat (%3) && T. y = 0"
	"does not exist[^%]*$")
add_error_quits_test(overflow_off_refused_definition
	"overflow off. f(x):bv[8] := x + x. n f({255}:bv[8])"
	"has width 9, but its position needs width 8[^%]*$" REQUIRES bv)

# A normal form command that fails, here onf of a term.
add_error_quits_test(onf "onf x x" "Invalid formula")

add_error_quits_test(qelim "qelim x" "Invalid formula")
add_error_quits_test(solve "solve x" "solve needs a formula")
add_error_quits_test(lgrs "lgrs x" "lgrs needs a formula")
add_error_quits_test(subst_duplicate "s x | y [x / a, x / b]" "Duplicate match")
add_error_quits_test(subst_ill_typed "s x:sbf & y:sbf = 0 [x:sbf / z:bv[16]]"
	"not well-typed")
add_error_quits_test(history_missing "sat %5" "History location does not exist")
# printing a history location that does not exist fails as well
add_error_quits_test(history_print_missing "history %5"
	"History location does not exist")

# A line that succeeds exits with 0, and without error-quits a failing line
# does too.
add_raw_repl_test(error_quits-success
	"out=$(${TAU_RUN} --error-quits -e \"sat T\" 2>&1); echo \"exit=$? $out\""
	"^exit=0 " NO_FAIL_REGEX)
add_raw_repl_test(error_quits-off
	"out=$(${TAU_RUN} -e \"qelim x\" 2>&1); echo \"exit=$? $out\""
	"^exit=0 .*Invalid formula" NO_FAIL_REGEX)

# In a session, the failing line ends the REPL before the next one runs.
add_multiline_repl_test(error_quits-session "Invalid formula"
	"set error-quits true" "qelim x" "sat T"
	FAIL_REGEX "%1[^:]*: T")

# a piped REPL ends with the exit code of `-e`
add_raw_repl_test(error_quits-piped
	"printf 'sat foo bar baz\\nsat T.\\nquit\\n' | ${TAU_RUN} -X --error-quits; echo exit=$?"
	"exit=1" NO_FAIL_REGEX)
add_raw_repl_test(error_quits-piped_clean_end
	"printf 'sat T.\\nquit\\n' | ${TAU_RUN} -X --error-quits; echo exit=$?"
	"exit=0" NO_FAIL_REGEX)

# a clean quit is not a failed line
add_raw_repl_test(error_quits-e_quit_exits_0
	"${TAU_RUN} -e quit; echo exit=$?" "exit=0" NO_FAIL_REGEX)

# -e is the whole input, and gives no value of a console input: a run that
# waits for one is an error.
add_raw_repl_test(error_quits-e_run_waiting_for_a_console_value
	"out=$(printf '{a}:sbf\\n' | ${TAU_RUN} --error-quits -e \"run G (o1[t]:sbf = i1[t]:sbf)\" 2>&1); echo \"exit=$? $out\""
	"^exit=1 .*the run waits for the value of a console input.*value=i1\\[0\\]"
	NO_FAIL_REGEX)

# A command spans several lines under --error-quits too, in both frontends.
add_raw_repl_test(error_quits-multi_line_command
	"printf 'sat ex x, y (x = 0 &&\\n y = 0).\\n' | ${TAU_RUN} --error-quits 2>&1; echo exit=$?"
	"%1: T.*exit=0" FAIL_REGEX "Syntax Error")
add_raw_repl_test(error_quits-multi_line_command_legacy
	"printf 'sat ex x, y (x = 0 &&\\n y = 0).\\n' | ${TAU_RUN} -X --error-quits 2>&1; echo exit=$?"
	"%1: T.*exit=0" FAIL_REGEX "Syntax Error")

# A command that a piped input leaves incomplete at its end is a syntax
# error like any other. A WebAssembly build reads a piped input with the
# line REPL (-X), which does not read a last line without its newline.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(error_quits-incomplete_command_at_the_end
		"printf 'sat x = ' | ${TAU_RUN} --error-quits 2>&1; echo exit=$?"
		"Syntax Error: Unexpected end.*exit=1" NO_FAIL_REGEX)
endif()
add_raw_repl_test(error_quits-incomplete_command_at_the_end_legacy
	"printf 'sat x = \\n' | ${TAU_RUN} -X --error-quits 2>&1; echo exit=$?"
	"Syntax Error: Unexpected end.*exit=1" NO_FAIL_REGEX)

# a step resumed from an input prompt fails like any other line. The node
# mount of a wasm build does not pass the refusal of /dev/full on, and a
# native Windows tau cannot open the /dev/full of its shell.
if(NOT EMSCRIPTEN AND NOT WIN32)
	add_raw_repl_test(error_quits-resumed_step
		"[ -w /dev/full ] || exit 77; printf 'o1 : bv[8] := out file(\"/dev/full\")\\nrun always o1[t]:bv[8] = i1[t]:bv[8]\\n1\\nsat T.\\nquit\\n' | ${TAU_RUN} -X --error-quits 2>&1; echo exit=$?"
		"failed to write to the output stream.*exit=1" NO_FAIL_REGEX REQUIRES hostfs bv)
	if(TEST test_repl-error_quits-resumed_step)
		set_tests_properties(test_repl-error_quits-resumed_step PROPERTIES SKIP_RETURN_CODE 77)
	endif()
endif()
