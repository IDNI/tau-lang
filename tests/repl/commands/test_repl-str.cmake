#
# The type str: strings compared with = and != only. The verdicts of formulas
# and programs are in the generated parts (test_repl-string_independent_*);
# here are the literals as they are typed, what is refused and with which
# words, and the strings that solve and a program give where the formula leaves
# them open (docs/design/strings.md, "Which string a program gives").
#

include(add_repl_test)

set(_str_fail "UNKNOWN|Error|Assertion|Segmentation|terminate called")
set(_crash "Assertion|Segmentation|terminate called")

# ---- literals ----------------------------------------------------------------

add_repl_test(str-text_and_bytes_name_one_string
	"n { \\\"a\\\" }:str = { #x61 }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-a_closing_brace_inside_quotes
	"n { \\\"}\\\" }:str = { #x7d }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-an_opening_brace_inside_quotes
	"n { \\\"{\\\" }:str = { #x7b }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-a_comment_sign_inside_quotes
	"n { \\\"a # b\\\" }:str = { #x6120232062 }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-a_quote_is_written_twice
	"n { \\\"\\\"\\\"\\\" }:str = { #x22 }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-the_empty_string
	"n { \\\"\\\" }:str = { #x }:str" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
add_repl_test(str-blanks_belong_to_the_text
	"n { \\\" a\\\" }:str = { \\\"a\\\" }:str" "%1: F[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
# Two constants of a formula, each with a brace the other one lacks.
add_repl_test(str-braces_in_two_literals
	"sat { \\\"}{\\\" }:str != { \\\"{}\\\" }:str && { \\\"}\\\" }:str != { \\\"{\\\" }:str"
	"%1: T[\r\n]" FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)

# ---- refusals ----------------------------------------------------------------

add_repl_test(str-a_word_without_quotes
	"n x:str = { abc }:str" "write { \"abc\" }:str for the text, or <:abc>:str"
	FAIL_REGEX "%1: |${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-order_is_refused
	"n x:str < y:str" "The values of the type :str have no order"
	FAIL_REGEX "%1: |${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-negated_order_is_refused
	"n x:str !>= y:str" "The values of the type :str have no order"
	FAIL_REGEX "%1: |${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-a_boolean_operation_is_refused
	"n x:str & y:str = { \\\"a\\\" }:str" "not a Boolean algebra"
	FAIL_REGEX "%1: |${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-a_bare_zero_is_refused
	"n x:str = 0" "[Ss]yntax|not a Boolean algebra|[Tt]ype"
	FAIL_REGEX "%1: |${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-no_least_solution
	"solve --min (x:str != { \\\"a\\\" }:str)" "have no order"
	FAIL_REGEX ":=|${_crash}" NO_TRACE REQUIRES str)
add_repl_test(str-no_greatest_solution
	"solve --max (x:str != { \\\"a\\\" }:str)" "have no order"
	FAIL_REGEX ":=|${_crash}" NO_TRACE REQUIRES str)

# ---- solve -------------------------------------------------------------------

add_repl_test(str-solve_two_different_strings
	"solve x:str != y:str" "y[^\r\n]*:= [{] #x00 [}]:str[\r\n].*x[^\r\n]*:= [{] \"\" [}]:str"
	FAIL_REGEX "${_str_fail}|no solution" NO_TRACE REQUIRES str)
add_repl_test(str-solve_avoids_a_literal
	"solve x:str = y:str && y != { \\\"\\\" }:str"
	"[xy][^\r\n]*:= [{] #x00 [}]:str[\r\n].*[xy][^\r\n]*:= [{] #x00 [}]:str"
	FAIL_REGEX "${_str_fail}|no solution" NO_TRACE REQUIRES str)
add_repl_test(str-solve_two_literals
	"solve x:str = { \\\"a\\\" }:str && x = { \\\"b\\\" }:str" "no solution"
	FAIL_REGEX ":=|${_str_fail}" NO_TRACE REQUIRES str)

# A hundred independent facts: that a type with infinitely many strings lets a
# hundred outputs differ is known and not asked with a comparison for every two.
set(_str_facts "")
foreach(_i RANGE 1 100)
	list(APPEND _str_facts "o${_i}[0]:str = { \\\"a\\\" }:str")
endforeach()
list(JOIN _str_facts " && " _str_facts)
add_repl_test(str-hundred_outputs
	"sat ${_str_facts}" "%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F[\r\n]|limit reached|out of memory|UNKNOWN|Error"
	FLAGS --memory-limit 1500 --time-limit 60 --ltl-self-check-steps 0
	REQUIRES str)

# ---- runs --------------------------------------------------------------------

# A line of an input is a literal without its braces; what stands inside the
# quotes is not read, whatever it looks like.
add_multiline_repl_test(str-run_copies_an_input
	"o1\\[0\\] := \"a\"[\r\n].*o1\\[1\\] := \"q[)] [}] always F #\"[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:str = i1[t]:str).\\n\"a\"\\n\"q) } always F #\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_differs_from_an_input
	"o1\\[0\\] := \"\"[\r\n].*o1\\[1\\] := #x00[\r\n].*o1\\[2\\] := \"\"[\r\n]"
	STDIN "disable benchmarks\\nrun 3 steps G (o1[t]:str != i1[t]:str).\\n\"a\"\\n\"\"\\n#x00\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_differs_from_an_input_and_a_literal
	"o1\\[0\\] := #x00[\r\n].*o1\\[1\\] := #x01[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:str != i1[t]:str && o1[t]:str != { \"\" }:str).\\n\"a\"\\n#x00\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_differs_from_the_step_before
	"o1\\[0\\] := \"\"[\r\n].*o1\\[1\\] := #x00[\r\n].*o1\\[2\\] := \"\"[\r\n].*o1\\[3\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 4 steps G ([t > 0] -> o1[t]:str != o1[t-1]:str).\\n\\n\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_two_different_outputs
	"o1\\[0\\] := \"\"[\r\n].*o2\\[0\\] := #x00[\r\n].*o1\\[1\\] := \"\"[\r\n].*o2\\[1\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:str != o2[t]:str).\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# A string of an input is taken only where nothing can be made up, and then by
# the place of the input, not by its text: neither the shorter nor the empty
# one gets itself chosen.
add_multiline_repl_test(str-run_copies_the_first_of_two
	"o1\\[0\\] := \"bb\"[\r\n].*o1\\[1\\] := \"x\"[\r\n].*o1\\[2\\] := \"\"[\r\n]"
	STDIN "disable benchmarks\\nrun 3 steps G (o1[t]:str = i1[t]:str || o1[t]:str = i2[t]:str).\\n\"bb\"\\n\"a\"\\n\"x\"\\n\"\"\\n\"\"\\n\"x\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_copies_the_first_of_three
	"o1\\[0\\] := \"z\"[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:str = i1[t]:str || o1[t]:str = i2[t]:str || o1[t]:str = i3[t]:str).\\n\"z\"\\n\"y\"\\n\"x\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# The string made up is the first that does not stand beside the output, and a
# copy is given beside it.
add_multiline_repl_test(str-run_makes_up_the_first_string_beside_a_copy
	"o1\\[0\\] := #x00[\r\n].*o2\\[0\\] := \"a\"[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:str != { \"\" }:str && o1[t]:str != o2[t]:str && (o2[t]:str = i1[t]:str || o2[t]:str = i2[t]:str)).\\n\"a\"\\n\"b\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# The same where a game decides, for a goal.
add_multiline_repl_test(str-run_makes_up_the_first_string_for_a_goal
	"o1\\[0\\] := #x00[\r\n].*o1\\[1\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps (always o1[t]:str != { \"\" }:str) && (always sometimes o1[t]:str != o2[t]:str).\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_leaves_the_literals_of_another_output
	"o1\\[0\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps (always (o1[t]:str != { \"\" }:str && o2[t]:str != { \"a\" }:str && o2[t]:str != { \"b\" }:str && o2[t]:str != { \"c\" }:str)) && (always sometimes o1[t]:str != o2[t]:str).\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}|\"[abc]\"[\r\n]" REQUIRES str)
# The empty string and #x00 are passed over like any other string that stands
# beside the output, also where a game decides: o2 tells that o1 is no copy.
add_multiline_repl_test(str-run_makes_up_no_string_beside_the_output_for_a_goal
	"o1\\[0\\] := \"\"[\r\n]+o2\\[0\\] := 0[\r\n].*o1\\[1\\] := #x00[\r\n]+o2\\[1\\] := 0[\r\n].*o1\\[2\\] := \"\"[\r\n]+o2\\[2\\] := 0[\r\n]"
	STDIN "disable benchmarks\\nrun 3 steps (always (o2[t]:bv[1] = 1:bv[1] <-> o1[t]:str = i1[t]:str)) && (always sometimes o1[t]:str != { \"a\" }:str).\\n\"b\"\\n\"\"\\n#x00\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str bv)
add_multiline_repl_test(str-run_makes_up_no_string_beside_the_output
	"o1\\[0\\] := #x00[\r\n]+o2\\[0\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:str != i1[t]:str && o2[t]:str = i2[t]:str).\\n\"\"\\n#x00\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# Two outputs that nothing compares with each other may be the same string.
add_multiline_repl_test(str-run_two_outputs_that_differ_from_an_input
	"o1\\[0\\] := \"\"[\r\n]+o2\\[0\\] := \"\"[\r\n].*o1\\[1\\] := #x00[\r\n]+o2\\[1\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:str != i1[t]:str && o2[t]:str != i1[t]:str).\\n\"a\"\\n\"\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# What a stream held at a step stands beside the output as long as the
# specification reads it, also for a step it names: a condition on the first
# step alone is over with it, a comparison with the first step is not.
add_multiline_repl_test(str-run_leaves_the_first_step_behind
	"o1\\[0\\] := \"\"[\r\n].*o1\\[1\\] := #x00[\r\n].*o1\\[2\\] := \"\"[\r\n].*o1\\[3\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 4 steps G (([t = 0] -> o1[t]:str != { \"a\" }:str) && ([t > 0] -> o1[t]:str != o1[t-1]:str)).\\n\\n\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
add_multiline_repl_test(str-run_differs_from_the_first_step
	"o1\\[0\\] := \"\"[\r\n].*o1\\[1\\] := #x00[\r\n].*o1\\[2\\] := #x01[\r\n].*o1\\[3\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 4 steps G ([t > 0] -> (o1[t]:str != o1[0]:str && o1[t]:str != o1[t-1]:str)).\\n\\n\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# A text on a stream that the output has nothing to do with never gets into it,
# not as "some other string" either.
add_multiline_repl_test(str-run_makes_up_no_text_of_another_stream
	"o1\\[0\\] := #x01[\r\n].*o1\\[1\\] := #x0[12][\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps always (o1[t]:str != { \"\" }:str && o1[t]:str != { #x00 }:str && (o2[t]:bv[1] = 1:bv[1] <-> i2[t]:str = { \"a\" }:str) && (o3[t]:bv[1] = 1:bv[1] <-> i3[t]:str = { \"b\" }:str) && ([t > 0] -> (o5[t]:bv[1] = 1:bv[1] <-> i3[t-1]:str = { \"b\" }:str))).\\n\"secret\"\\n\"x\"\\n\"secret\"\\n\"x\"\\nq\\n"
	FAIL_REGEX "${_str_fail}|o1\\[.\\] := \"" REQUIRES str bv)
add_multiline_repl_test(str-run_makes_up_no_text_of_another_stream_for_a_goal
	"o1\\[0\\] := #x01[\r\n].*o1\\[1\\] := #x0[12][\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps (always (o1[t]:str != { \"\" }:str && o1[t]:str != { #x00 }:str && (o2[t]:bv[1] = 1:bv[1] <-> i2[t]:str = { \"a\" }:str) && (o3[t]:bv[1] = 1:bv[1] <-> i3[t]:str = { \"b\" }:str) && ([t > 0] -> (o5[t]:bv[1] = 1:bv[1] <-> i3[t-1]:str = { \"b\" }:str)))) && (always sometimes o4[t]:bv[1] = 1:bv[1]).\\n\"secret\"\\n\"x\"\\n\"secret\"\\n\"x\"\\nq\\n"
	FAIL_REGEX "${_str_fail}|o1\\[.\\] := \"" REQUIRES str bv)
# A hundred steps before a rule begins are too many for a table of the moves, so
# the game is played step by step, with every value of the window at hand.
add_multiline_repl_test(str-run_makes_up_no_text_of_another_stream_for_a_goal_without_a_table
	"o1\\[0\\] := #x01[\r\n].*o1\\[1\\] := #x0[12][\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps (always (o1[t]:str != { \"\" }:str && o1[t]:str != { #x00 }:str && (o2[t]:bv[1] = 1:bv[1] <-> i2[t]:str = { \"a\" }:str) && (o3[t]:bv[1] = 1:bv[1] <-> i3[t]:str = { \"b\" }:str) && ([t > 100] -> o6[t]:bv[1] = 1:bv[1]) && ([t > 0] -> (o5[t]:bv[1] = 1:bv[1] <-> i3[t-1]:str = { \"b\" }:str)))) && (always sometimes o4[t]:bv[1] = 1:bv[1]).\\n\"secret\"\\n\"x\"\\n\"secret\"\\n\"x\"\\nq\\n"
	FAIL_REGEX "${_str_fail}|o1\\[.\\] := \"" REQUIRES str bv)
# An input that the rules of two outputs read ties neither to the other: the literal
# in the rule of o1 is no string that o2 has to stay clear of.
add_multiline_repl_test(str-run_an_input_ties_no_two_outputs
	"o1\\[0\\] := \"\"[\r\n]+o2\\[0\\] := \"\"[\r\n].*o1\\[1\\] := \"\"[\r\n]+o2\\[1\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G ((o1[t]:str = { \"\" }:str || o1[t]:str = i1[t]:str) && o2[t]:str != i1[t]:str).\\n\"a\"\\n\"\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# With a rule that names both outputs it is one.
add_multiline_repl_test(str-run_a_rule_ties_two_outputs
	"o1\\[0\\] := \"\"[\r\n]+o2\\[0\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G ((o1[t]:str = { \"\" }:str || o1[t]:str = i1[t]:str) && o2[t]:str != i1[t]:str && (o1[t]:str = i1[t]:str -> o2[t]:str != { \"b\" }:str)).\\n\"a\"\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# An output that nothing constrains is the empty string.
add_multiline_repl_test(str-run_leaves_an_output_free
	"o1\\[0\\] := \"\"[\r\n]"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:str = o1[t]:str && o2[t]:str = i1[t]:str).\\n\"a\"\\nq\\n"
	FAIL_REGEX "${_str_fail}|o1\\[0\\] := 0" REQUIRES str)
# A constant chosen before the first input: the condition leaves every string
# but one.
add_multiline_repl_test(str-run_chooses_a_constant
	"o1\\[0\\] := #x00[\r\n].*o1\\[1\\] := #x00[\r\n]"
	STDIN "disable benchmarks\\nrun 2 steps G (o1[t]:str = <:c>:str && <:c>:str != { \"\" }:str).\\n\\n\\nq\\n"
	FAIL_REGEX "${_str_fail}" REQUIRES str)
# A line that is no literal is refused with the way to write it, and asked for
# again.
add_multiline_repl_test(str-run_refuses_a_bare_word
	"write { \"abc\" }:str for the text"
	STDIN "disable benchmarks\\nrun 1 steps G (o1[t]:str = i1[t]:str).\\nabc\\n\"abc\"\\nq\\n"
	FAIL_REGEX "${_crash}|o1\\[0\\] := abc" REQUIRES str)

# ---- sets of programs --------------------------------------------------------

# A program gives the constant at every step and never "a": there is one unless
# the constant is "a", so the set is empty at that one string.
add_repl_test(str-a_program_set_over_a_constant
	"n { always (o1[t]:str = <:c>:str && o1[t]:str != { \\\"a\\\" }:str) }:tau = 0"
	"<:c>:str = { \"a\" }:str" FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)

# ---- text around a string ----------------------------------------------------

# A backslash before the closing quote is a character of the string, so the
# comma after it separates two preferences.
add_repl_test(str-preferred_values
	"o1:str := out console. o2:str := out console. run 1 steps G (o1[t] != { \\\"\\\" }:str && o2[t] != { \\\"\\\" }:str)."
	"o1\\[0\\] := \"c:\\\\\"[\r\n]+(.*[\r\n])?o2\\[0\\] := \"d\""
	NO_TRACE FAIL_REGEX "${_str_fail}" REQUIRES str
	ENV "TAU_OUTPUT_PREFER=o1=\"c:\\\",o2=\"d\"")
# A quote that a constant does not begin with is a character, so two constants
# of one line with a quote each stay two.
add_repl_test(str-one_quote_each_in_two_constants_of_another_type
	"o1[t]:nlang = { 5\\\" pipe }:nlang && o2[t]:nlang = { 6\\\" pipe }:nlang"
	"%1: o1\\[t\\]:nlang = [{] ?5\" pipe ?[}]:nlang && o2\\[t\\]:nlang = [{] ?6\" pipe ?[}]:nlang"
	NO_TRACE FAIL_REGEX "${_crash}" REQUIRES nlang)
add_repl_test(str-quotes_over_two_lines_in_a_constant_of_another_type
	"o1[t]:nlang = { say \\\"yes\nplease\\\" }:nlang" "%1: o1\\[t\\]:nlang = "
	NO_TRACE FAIL_REGEX "${_crash}" REQUIRES nlang)
# A string inside a program inside a formula.
add_repl_test(str-a_closing_brace_in_a_string_of_a_program
	"sat { always o1[t]:str = { \\\"a}b\\\" }:str }:tau != 0" "%1: T[\r\n]"
	FAIL_REGEX "${_str_fail}" NO_TRACE REQUIRES str)
# The dot and the # of the first line are text of the string, so the statement
# has no end and the second line is no statement of its own.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/str_statement_without_end.tau"
	"always o1[t]:str = { \"a. # b\" }:str\nalways o2[t]:str = { \"c\" }:str.\n")
add_raw_repl_test(str-a_dot_in_a_string_ends_no_statement
	"${TAU_RUN} '${CMAKE_CURRENT_BINARY_DIR}/str_statement_without_end.tau' < /dev/null 2>&1"
	"a statement ends with a '.' before the next one"
	FAIL_REGEX "${_crash}|o2\\[0\\]" REQUIRES str)

# Check the value as printed. Both the solution and its complement in
# the original set must contain a program.
if(tau IN_LIST TAU_PACK_BA_IDS AND str IN_LIST TAU_PACK_BA_IDS)
	add_test(NAME test_repl-str-split_value_round_trip
		COMMAND ${CMAKE_COMMAND} "-DTAU=${TAU_LAUNCHER}"
			-P "${CMAKE_CURRENT_LIST_DIR}/../check_string_split.cmake")
endif()
