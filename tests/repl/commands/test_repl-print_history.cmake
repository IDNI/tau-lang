#
# A history reference that stands as a formula inside a command is the
# entry it names: the stored tree, with the names, types and constants it
# has, and with its free variables free.
#

include(add_repl_test)

# the types of its variables: x:bv[1] stays a one-bit variable
add_repl_test(print_history-free_variable_keeps_its_type
	"x:bv[1] != y:bv[1] && x:bv[1] != z:bv[1] && y:bv[1] != z:bv[1]. sat (%1)"
	"%2: F" REQUIRES bv)
add_repl_test(print_history-free_variable_in_an_equivalence
	"x:bv[1] != 1 && x:bv[1] != 0. valid (%1) <-> F" "%2: T" REQUIRES bv)
add_repl_test(print_history-one_bit_variable
	"x:bv[1] != 0 && x != 1. sat (%1)" "%2: F" REQUIRES bv)
add_repl_test(print_history-sbf_variable
	"x:sbf = { a }:sbf && x:sbf != { a }:sbf. sat (%1)" "%2: F")
# control: a variable of tau means the same in the entry and the command
add_repl_test(print_history-tau_variable_unchanged
	"x = 0. valid (%1) <-> (x = 0)" "%2: T")

# The display options do not change what a reference stands for: with
# colours and highlighting both on, the escape codes of the printed entry
# were read as part of the command (Syntax Error: Unexpected '\x1b').
add_repl_test(print_history-plain "x=0. sat !%" ": T")
add_repl_test(print_history-colour "x=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --color true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-highlighting "x=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --highlighting true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-colour_and_highlighting "x=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --color true --highlighting true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-indenting "x=0 && y=0. sat !%" ": T"
	FLAGS --indenting true)

# A free variable of the entry is not captured by a binder around the
# reference: x of the entry is free, so the formula is not
# ex x (x = 0 && x = 1)
add_repl_test(print_history-free_variable_not_captured
	"x:sbf = 1. sat ex x:sbf (x = 0 && %1)" "%2: T"
	FAIL_REGEX "%2: F|%3:|rror")
# control: the binder still binds its own occurrences
add_repl_test(print_history-binder_still_binds
	"x:sbf = 1. sat ex x:sbf (x = 0 && x = 1)" "%2: F"
	FAIL_REGEX "%2: T|%3:|rror")
# a name read under charvar off keeps its meaning under charvar on: aa is
# one variable, not a & a
add_repl_test(print_history-name_of_charvar_off
	"set charvar off. aa != a. set charvar on. sat (%1)" "%2: T"
	FAIL_REGEX "%2: F|%3:|rror")
