#
# A history reference that stands as a formula inside a command is the
# entry it names: the stored tree, with the names, types and constants it
# has, and with its free variables free.
#

include(add_repl_test)

# the types of its variables: x:bv[1] stays a one-bit variable
add_repl_test(print_history-free_variable_keeps_its_type
	"<:x>:bv[1] != <:y>:bv[1] && <:x>:bv[1] != <:z>:bv[1] && <:y>:bv[1] != <:z>:bv[1]. sat (%1)"
	"%2: F" REQUIRES bv)
add_repl_test(print_history-free_variable_in_an_equivalence
	"<:x>:bv[1] != 1 && <:x>:bv[1] != 0. valid (%1) <-> F" "%2: T" REQUIRES bv)
add_repl_test(print_history-one_bit_variable
	"<:x>:bv[1] != 0 && <:x> != 1. sat (%1)" "%2: F" REQUIRES bv)
add_repl_test(print_history-sbf_variable
	"<:x>:sbf = { a }:sbf && <:x>:sbf != { a }:sbf. sat (%1)" "%2: F")
# control: a variable of tau means the same in the entry and the command
add_repl_test(print_history-tau_variable_unchanged
	"x = 0. n (%1) <-> (x = 0)" "%2: T")

# The display options do not change what a reference stands for: with
# colours and highlighting both on, the escape codes of the printed entry
# were read as part of the command (Syntax Error: Unexpected '\x1b').
add_repl_test(print_history-plain "<:x>=0. sat !%" ": T")
add_repl_test(print_history-colour "<:x>=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --color true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-highlighting "<:x>=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --highlighting true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-colour_and_highlighting "<:x>=0. sat !%"
	"2[^\r\n]*: [^\r\nF]*T" FLAGS --color true --highlighting true
	FAIL_REGEX "Syntax|Unexpected|rror|%3")
add_repl_test(print_history-indenting "<:x>=0 && <:y>=0. sat !%" ": T"
	FLAGS --indenting true)

# A free variable of the entry is not captured by a binder around the
# reference: x of the entry is free, so the formula is not
# ex x (x = 0 && x = 1)
add_repl_test(print_history-free_variable_not_captured
	"x:sbf = 1. n ex x:sbf (x = 0 && %1)" "%1: x:sbf = 1[\r\n].*%1: x:sbf = 1[\r\n]"
	FAIL_REGEX "%2: F|%3:|rror")
# Wherever the reference stands: at the left of a connective, in the middle,
# or as the whole body of the quantifier. The binder took the variable of
# the entry there, though not at the right of a connective, so that the
# answer changed with the order of the operands.
add_repl_test(print_history-not_captured_at_the_left
	"x:sbf = 1. n ex x:sbf (%1 && x = 0)"
	": x:sbf = 1[\r\n].*: x:sbf = 1[\r\n]")
add_repl_test(print_history-not_captured_in_the_middle
	"x:sbf = 1. n ex x:sbf (y:sbf = 0 && %1 && x = 0)"
	"%2: (x:sbf = 1 && y:sbf = 0|y:sbf = 0 && x:sbf = 1)[\r\n]")
add_repl_test(print_history-not_captured_as_the_whole_body
	"x:sbf = 1. n all x:sbf (%1)"
	": x:sbf = 1[\r\n].*: x:sbf = 1[\r\n]")
# all x all y (%1) and all y all x (%1) both leave x and y free: only the
# inner of the two quantifiers bound its variable
add_repl_test(print_history-not_captured_by_nested_quantifiers
	"x:sbf = 0 || y:sbf != 0. n (all x:sbf all y:sbf (%1)) <-> (%1)"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:|rror")
add_repl_test(print_history-not_captured_by_a_quantifier_of_two
	"x:sbf = 0 || y:sbf != 0. n (all x:sbf, y:sbf (%1)) <-> (%1)"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:|rror")
# The command writes the same formula as the entry: the binder binds the
# written one and leaves the entry free.
add_repl_test(print_history-binder_beside_an_equal_formula
	"x = 0. n ex x (x = 0 && !%1)" "%2: x != 0[\r\n]")
# the entry's own quantifier over the same name is its own
add_repl_test(print_history-entry_with_a_quantifier
	"(ex x:sbf x = y:sbf) && x:sbf = 1. n ex x:sbf (%1 && x = 0)"
	"%2: x:sbf = 1[\r\n]")
# control: the binder still binds its own occurrences
add_repl_test(print_history-binder_still_binds
	"x:sbf = 1. sat ex x:sbf (x = 0 && x = 1)" "%2: F"
	FAIL_REGEX "%2: T|%3:|rror")
# a name read under charvar off keeps its meaning under charvar on: aa is
# one variable, not a & a
add_repl_test(print_history-name_of_charvar_off
	"set charvar off. <:aa> != <:a>. set charvar on. sat (%1)" "%2: T"
	FAIL_REGEX "%2: F|%3:|rror")

# A typed 0 or 1 printed as the whole entry keeps its type: `1` read back
# alone is tau, `1:bv[2]` is the value that was stored.
add_repl_test(print_history-typed_one_alone_prints_its_type
	"n {#b11}:bv[2]" "%1: 1:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(print_history-typed_zero_alone_prints_its_type
	"n x:sbf & 0" "%1: 0:sbf[\r\n]")
# control: a 0 or 1 of tau needs no type
add_repl_test(print_history-tau_one_alone_untyped
	"n x | 1" "%1: 1[\r\n]")
# A variable printed alone whose name is a command without argument is
# printed in parentheses: `q` read back would quit, `(q)` is the variable.
add_repl_test(print_history-command_name_variable_in_parentheses
	"n q | 0" "%1: \\(q\\)[\r\n]")
# `(q)` as printed reads back as the variable q, not the command `q`. (A
# history reference stands inside a formula, or alone as a term: `n %1 & 1`
# reads as the bare term `(n % 1) & 1`.)
add_repl_test(print_history-command_name_variable_reads_back
	"n q | 0. n (q) | y" "%1: \\(q\\)[\r\n].*%2: q\\|y[\r\n]"
	FAIL_REGEX "Quit|quit")
