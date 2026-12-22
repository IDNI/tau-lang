#
# The examples of the help run as they are printed.
#

include(add_repl_test)

# Every line `help examples` prints, given one per line to a session: no
# error, every definition listed, every command answered
# (check_help_examples.cmake). Before, the two function examples began with
# a label, `(Tau term function)`, and were a syntax error.
add_test(NAME test_repl-help_examples-run_as_printed
	COMMAND ${CMAKE_COMMAND} "-DTAU=${TAU_LAUNCHER}"
		"-DTMP=${CMAKE_BINARY_DIR}/test_repl-help_examples.scratch"
		-P "${CMAKE_CURRENT_LIST_DIR}/../check_help_examples.cmake")
set_tests_properties(test_repl-help_examples-run_as_printed PROPERTIES
	PASS_REGULAR_EXPRESSION
		"all [1-9][0-9]* definitions and [1-9][0-9]* commands of help examples ran"
	TIMEOUT 300)

# control (devel passes it): the chain `help select` shows gives what it says
add_repl_test(help_examples-select_chain
	"x = 0 && ex y (y = 0 && x = 1). select 5 %1. qelim %. subst %1 [%2 / %]"
	"%3: x' = 0\n.*%4: x = 0 && x' = 0\n" NO_TRACE)

# control (devel passes it): the commands of help examples give the values
# its comment names, so a wrong documented value fails here
add_repl_test(help_examples-documented_values
	"rr1(x,y,z) := (x & y) | z. rr2(x,y,z) := (x = 0 || y = 0) && z = 0. normalize rr1(a,b,c). sat ex a, b, c (rr2(a,b,c))"
	"%1: ab[|]c\n.*%2: T\n" NO_TRACE)
