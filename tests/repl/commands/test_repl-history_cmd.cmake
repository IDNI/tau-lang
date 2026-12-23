#
# history commands
#

include(add_repl_test)

# history list command
add_repl_test(history_list_cmd-empty "history" "history is empty")
add_repl_test(history_list_cmd-non_empty "1. history" "%1[^:]*/[^:]*%[^:]*: 1")

# history store command
add_repl_test(history_store_cmd-bf "1" ": 1")
add_repl_test(history_store_cmd-wff "T" ": T")
add_repl_test(history_store_cmd-tau "{T.}" "%1: \\{ *T\\. *\\}")

# The BA constant parser rejects `x`/`x = 0` for their declared type, which
# type inference reports as "Unable to parse ... with type ...".
add_repl_test(history_store_cmd-tau_fail "always o1[t]' = {x}:tau i1[t]"
	"Unable to parse { x } as a constant of type tau, which is" NO_FAIL_REGEX)
add_repl_test(history_store_cmd-sbf_fail "always o1[t]' = {x = 0}:sbf i1[t]" "Unable to parse" NO_FAIL_REGEX)

# history print command
add_repl_test(history_print_cmd-empty_absolute "history %1" "history is empty")
add_repl_test(history_print_cmd-empty_relative "history %-1" "history is empty")
add_repl_test(history_print_cmd-non_empty_absolute "1. history %1" "%1[^:]*/[^:]*%[^:]*: 1")
add_repl_test(history_print_cmd-non_empty_relative "1. history %" "%1[^:]*/[^:]*%[^:]*: 1")
add_repl_test(history_print_cmd-non_empty_last "1. T. history %-1" "%1[^:]*/[^:]*%-1[^:]*: 1")

# referencing a history location beyond the stored entries, absolute and
# relative (the "%N does not exist" message, printed to out, and the
# "History location does not exist" report)
add_repl_test(history_ref-absolute_missing "1. mnf %5" "does not exist" NO_FAIL_REGEX)
add_repl_test(history_ref-relative_missing "1. dnf %-5" "does not exist" NO_FAIL_REGEX)
# a missing location is reported once, also by a command that can read its
# argument two ways: a decision reads it as written and then folded, subst
# tries a term and then a formula
add_repl_test(history_ref-missing_reported_once "sat %3"
	"History location does not exist" NO_TRACE
	FAIL_REGEX "History location does not exist.*History location does not exist")
add_repl_test(history_ref-missing_reported_once_by_subst "s %3 [x / y]"
	"History location does not exist" NO_TRACE
	FAIL_REGEX "History location does not exist.*History location does not exist|wrong type")

# bare-statement pretty-printer coverage, migrated from test_tau_tree_printers.cpp

# "pretty print identical to input" (test_tau_tree_printers.cpp:24-35)
add_repl_test(history_store_cmd-printers-identical_01_x_eq_1          "x = 1."       ": x = 1")
add_repl_test(history_store_cmd-printers-identical_02_ab_eq_0         "ab = 0."      ": ab = 0")
add_repl_test(history_store_cmd-printers-identical_03_x_or_ba_ne_1    "x|ba != 1."   ": x\\|ba != 1")
add_repl_test(history_store_cmd-printers-identical_04_x_xor_ba_ne_0   "x^ba != 0."   ": x\\^ba != 0")
add_repl_test(history_store_cmd-printers-identical_05_paren_a_or_b_x_eq_0 "(a|b)x = 0." ": \\(a\\|b\\)x = 0")

# "pretty print different from input" (test_tau_tree_printers.cpp:37-45)
add_repl_test(history_store_cmd-printers-different_01_paren_x_eq_1       "(x) = 1."            ": x = 1")
add_repl_test(history_store_cmd-printers-different_02_all_x_all_y_xy_eq_0 "all x all y xy = 0." ": all b2, b1 b2 b1 = 0")

# quantifiers -- raw (unnormalized) printed form, assertion 1
add_repl_test(history_store_cmd-quantifiers-ex_01_ex_x_x_eq_0        "ex x x=0."             ": ex b1 b1 = 0")
add_repl_test(history_store_cmd-quantifiers-ex_02_ex_x_y_xy_eq_0     "ex x,y xy=0."          ": ex b2, b1 b2 b1 = 0")
add_repl_test(history_store_cmd-quantifiers-ex_03_ex_x_ex_y_xy_eq_0  "ex x ex y xy=0."       ": ex b2, b1 b2 b1 = 0")
# "all" TEST_CASE, all_cases (test_integration-quantifiers.cpp:18-22, 67)
add_repl_test(history_store_cmd-quantifiers-all_01_all_x_x_ne_0        "all x x!=0."           ": all b1 b1 != 0")
add_repl_test(history_store_cmd-quantifiers-all_02_all_x_y_xy_ne_0     "all x,y xy!=0."        ": all b2, b1 b2 b1 != 0")
add_repl_test(history_store_cmd-quantifiers-all_03_all_x_all_y_xy_ne_0 "all x all y xy!=0."    ": all b2, b1 b2 b1 != 0")
# "ex all" TEST_CASE, ex_all_cases (test_integration-quantifiers.cpp:24-28, 68)
add_repl_test(history_store_cmd-quantifiers-ex_all_01_ex_x_all_y_x_eq_y "ex x all y x=y."                ": ex b2 all b1 b2 = b1")
add_repl_test(history_store_cmd-quantifiers-ex_all_02_ex_xy_all_wz_x_eq_w_and_y_eq_z "ex x,y all w,z x=w&&y=z." ": ex b4, b3 all b2, b1 b4 = b2 && b3 = b1")
# "all ex" TEST_CASE, all_ex_cases (test_integration-quantifiers.cpp:30-34, 69)
add_repl_test(history_store_cmd-quantifiers-all_ex_01_all_x_ex_y_x_eq_y "all x ex y x=y."                ": all b2 ex b1 b2 = b1")
add_repl_test(history_store_cmd-quantifiers-all_ex_02_all_xy_ex_wz_x_eq_w_and_y_eq_z "all x,y ex w,z x=w && y=z." ": all b4, b3 ex b2, b1 b4 = b2 && b3 = b1")

# A history reference stands for the formula it holds inside a formula too,
# not only as a whole command argument; it may name what an earlier command
# of the same line stored. `x % 3` stays the remainder.
# At step zero both outputs can be 1. Later o1 must be 0. An implicit
# always around the first comparison would make this unsatisfiable.
add_repl_test(history_ref_in_formula-eventually_direct
	"sat (F ((o1[t]:sbf = 1) && F(o2[t]:sbf = 1))) && G([t > 0] -> o1[t]:sbf = 0)"
	"%1: T" FAIL_REGEX "%1: F|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(history_ref_in_formula-eventually_stored
	"(o1[t]:sbf = 1) && F(o2[t]:sbf = 1). sat (F (%1)) && G([t > 0] -> o1[t]:sbf = 0)"
	"%2: T" FAIL_REGEX "%2: F|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(history_ref_in_formula-eventually_explicit_always
	"G(o1[t]:sbf = 1) && F(o2[t]:sbf = 1). sat (F (%1)) && G([t > 0] -> o1[t]:sbf = 0)"
	"%2: F" FAIL_REGEX "%2: T|UNKNOWN|Error" REQUIRES ltlsynt)
add_repl_test(history_ref_in_formula-stored_forward_offset
	"o1[t+1]:bv[1] = o2[t]:bv[1]. history %1"
	"o1\\[t[+]1\\]:bv\\[1\\] = o2\\[t\\]:bv\\[1\\]" FAIL_REGEX "o2\\[t-1\\]|Error")
add_repl_test(history_ref_in_formula-conjunction
	"G (o1[t]:sbf = 1). sat (%1) && (F (o2[t]:sbf = 0))." "%2: T")
add_repl_test(history_ref_in_formula-equivalence
	"G (o1[t]:sbf = 1). valid (%1) <-> (G (o1[t]:sbf = 1))." "%2: T")
add_repl_test(history_ref_in_formula-relative
	"G (o1[t]:sbf = 1). F (o1[t]:sbf = 0). sat (%-1) && (%)." "%3: F")
add_repl_test(history_ref_in_formula-missing "T. sat (%5) && T."
	"%5[^ ]* does not exist" NO_FAIL_REGEX)
# A missing entry refuses its command alone: the commands after it run.
add_repl_test(history_ref_in_formula-missing_does_not_stop_the_line
	"x = 0. sat (%3) && T. y = 0" "does not exist.*%2: y = 0" NO_FAIL_REGEX)
# A term entry cannot stand as a formula, whatever the overflow mode: it is
# refused as a command argument of the wrong type is, never pasted into the
# formula.
add_repl_test(history_ref_in_formula-term_entry "x & y. sat (%1) && x = 0."
	"Argument has a wrong type" NO_FAIL_REGEX)
add_repl_test(history_ref_in_formula-term_entry_overflow_off
	"overflow off. x & y. sat (%1) && x = 0."
	"Argument has a wrong type" NO_FAIL_REGEX REQUIRES bv)
# A semantic expression typed alone is stored as the set of programs it is,
# a term: a semantic operator on its reference is refused with the reason,
# and the entry is decided alone. A program that outputs an input neither
# operand names is in both complements, so the set is not empty.
add_repl_test(history_ref_in_formula-stored_set_under_a_semantic_operator
	"-(o1[0]:sbf = 1) &&& -(o1[0]:sbf != 1). realizable -%1"
	"the entry is a term.*give the entry alone" NO_FAIL_REGEX REQUIRES sbf)
add_repl_test(history_ref_in_formula-stored_set_alone
	"-(o1[0]:sbf = 1) &&& -(o1[0]:sbf != 1). realizable %1"
	"%2: T\n" NO_TRACE REQUIRES ltlsynt sbf)
# A command word before `%1` is read with the reference as a remainder
# (`sat %1 = 0` is `s a t % 1 = 0`): the line is stored, and said so.
add_repl_test(history_ref_in_formula-command_word_before_a_reference
	"x = 0. sat %1 = 0"
	"not run as the command `sat`" NO_FAIL_REGEX)
add_repl_test(history_ref_in_formula-remainder_kept
	"solve x:bv[8] % {3}:bv[8] = {1}:bv[8] && x:bv[8] < {5}:bv[8]."
	"x := \\{ [14] \\}:bv\\[8\\]")
# A history reference on a piped line of the interactive REPL reaches tau as
# written.
add_multiline_repl_test(history_ref_in_formula-piped_lines "%2: T[\r\n]"
	"G (o1[t]:sbf = 1)." "valid (%1) <-> (G (o1[t]:sbf = 1)).")
add_repl_test(history_ref_in_formula-whole_argument_term "ab cd. n %1."
	"%2: [abcd]+")

# The commands of one input run one by one, each read and typed as if it
# stood on a line of its own. A definition, a stream or a history entry of an
# earlier command is known to a later one. The type of a variable of another
# command is not, in either direction.
add_repl_test(line_commands_apart-free_variable_widths
	"normalize x:bv[3] = 1. normalize x:bv[8] * y:bv[8] = 1"
	"%2: y:bv\\[8\\]\\*x = 1[\r\n]"
	FAIL_REGEX "Incompatible type information|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(line_commands_apart-earlier_type_not_taken
	"sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1)"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(line_commands_apart-later_type_not_taken
	"valid all x (x = 0 || x = 1). sat <:x>:bv[1] = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(line_commands_apart-later_stream_type_not_taken
	"valid o1[0] = 0 || o1[0] = 1. sat o1[0]:bv[1] = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T")
add_repl_test(line_commands_apart-definition_known_later
	"f(x:bv[8]) := x + 1. valid all y (f(y) = y + 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(line_commands_apart-stream_type_known_later
	"sat o1[0]:bv[1] = 0. valid o1[0] = 0 || o1[0] = 1"
	"%1: T[\r\n]" FAIL_REGEX "%[0-9]+: F|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(line_commands_apart-stream_keeps_its_type
	"sat o1[0]:bv[3] = 1. sat o1[0]:bv[8] = 1"
	"Incompatible type information in o1" NO_FAIL_REGEX)

# A history reference inside a tau constant stands for the formula stored
# there, as it does outside one: the constant's text is read apart from the
# line, so the reference is pasted into it (it answered UNKNOWN before).
add_repl_test(history_in_tau_constant-read_as_its_formula
	"o1[0]:sbf = 1. sat { %1 }:tau = 0"
	"%2: F[\r\n]" FAIL_REGEX "UNKNOWN|%2: T|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(history_in_tau_constant-nonzero
	"o1[0]:sbf = 1. sat ({ %1 }:tau) != 0"
	"%2: T[\r\n]" FAIL_REGEX "UNKNOWN|%2: F|${TAU_REPL_DEFAULT_FAIL_REGEX}")
add_repl_test(history_in_tau_constant-last_entry
	"o1[0]:sbf = 1. sat { % }:tau = 0"
	"%2: F[\r\n]" FAIL_REGEX "UNKNOWN|%2: T|${TAU_REPL_DEFAULT_FAIL_REGEX}")
# Under `overflow off` an entry stays a reference that make_cli splices; it
# cannot be spliced into a constant's text, so it is refused with the reason.
add_repl_test(history_in_tau_constant-overflow_off_refused
	"overflow off. o1[0]:sbf = 1. sat { %1 }:tau = 0"
	"history reference inside a tau constant is not read under"
	FAIL_REGEX "UNKNOWN|%2: [TF]")
