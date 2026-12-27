# Within a depth all uses of c have one type. With no type given at
# that depth, c defaults to tau and can lie strictly between 0 and 1.

include(add_repl_test)

add_repl_test(uconst_one_type-untyped_in_brace
	"sat <:c>:bv[1] != 0 && { <:c> != 0 && <:c> != 1 }:tau != 0" "%1: T"
	FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_outside_brace
	"sat { <:c>:bv[1] != 0 }:tau != 0 && <:c> != 0 && <:c> != 1" "%1: T"
	FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_brace_before_typed_brace
	"sat { <:c> != 0 && <:c> != 1 }:tau != 0 && { <:c>:bv[1] = 0 }:tau != 0"
	"%1: F" FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_in_nested_brace
	"sat { { <:c> != 0 && <:c> != 1 }:tau != 0 }:tau != 0 && <:c>:bv[1] = 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
# Blocks that type their constants through one another, in either order.
add_repl_test(uconst_one_type-siblings_in_order
	"sat { <:c> = 0 }:tau != 0 && { <:c> = <:d> }:tau != 0 && { <:d>:bv[1] = 0 }:tau != 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-siblings_reversed
	"sat { <:d>:bv[1] = 0 }:tau != 0 && { <:c> = <:d> }:tau != 0 && { <:c> = 0 }:tau != 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
# The definition is called outside, leaving the inner c untyped.
add_repl_test(uconst_one_type-definition_beside_fresh_brace
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	"%[0-9]+: T" FAIL_REGEX "Incompatible type information|Error")

# Commands on a line are independent. Siblings still have to agree.
add_repl_test(uconst_one_type-same_type_across_brace
	"sat <:c>:sbf = 0 && { <:c>:sbf = 0 }:tau != 0" "%1: T")
add_repl_test(uconst_one_type-untyped_everywhere
	"sat <:c> != 0 && <:c> != 1 && { <:c> != 0 && <:c> != 1 }:tau != 0" "%1: T")
add_repl_test(uconst_one_type-two_commands
	"sat { <:c>:sbf = 0 }:tau != 0. sat { <:c>:bv[1] = 0 }:tau != 0"
	"%1: T.*%1: T")
# A constant named with a prefix, `<foo:c>`, counts in a block too.
add_repl_test(uconst_one_type-two_commands_named
	"sat { <foo:c>:sbf = 0 }:tau != 0. sat { <foo:c>:bv[1] = 0 }:tau != 0"
	"%1: T.*%1: T")
add_repl_test(uconst_one_type-two_commands_named_one_braced
	"sat <foo:c>:sbf = 0. sat { <foo:c>:bv[1] = 0 }:tau != 0" "%1: T.*%1: T")
add_repl_test(uconst_one_type-two_commands_unbraced
	"sat <:c>:sbf = 0. sat <:c>:bv[1] = 0" "%1: T.*%1: T")
add_repl_test(uconst_one_type-two_commands_one_braced
	"sat <:c>:sbf = 0. sat { <:c>:bv[1] = 0 }:tau != 0" "%1: T.*%1: T")
# The mode an `overflow off` command sets holds for the commands after it.
add_repl_test(uconst_one_type-two_commands_overflow_off
	"sat <:c>:sbf = 0. overflow off. sat <:c>:bv[8] + <:d>:bv[8] = {510}:bv[9] && <:c> = {255}:bv[8] && <:d> = {255}:bv[8]"
	"%1: T.*%1: T")
# Each call contributes the type of its own definition at the call depth.
add_repl_test(uconst_one_type-line_definition_per_command
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0. sat <:c>:sbf = 0"
	"%[0-9]+: T.*%[0-9]+: T")
add_repl_test(uconst_one_type-across_brace_distinct_types
	"sat <:c>:sbf = 0 && { <:c>:bv[1] = 1 }:tau != 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-sibling_braces_conflict
	"sat { <:c>:sbf = 1 }:tau != 0 && { <:c>:bv[1] = 1 }:tau != 0"
	"Incompatible type information in <:c>" NO_FAIL_REGEX)

# A call takes its constants' types from the definitions of its own
# signature: `p()` from p() := ..., not from a p(x) := ... beside it, written
# on the line or stored. Before, every definition of the symbol counted, so
# <:c> was sbf there and bv[1] here and the command was refused.
add_repl_test(uconst_one_type-call_reads_its_arity_on_line
	"p(x) := <:c>:sbf = x. p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	"%[0-9]+: T" FAIL_REGEX "Incompatible type information|Error")
add_multiline_repl_test(uconst_one_type-call_reads_its_arity_stored
	"%[0-9]+: T"
	"p(x) := <:c>:sbf = x" "p() := <:c>:bv[1] = 0"
	"sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "Incompatible type information|Error")
# The stored definition still applies beside a line with another arity.
add_multiline_repl_test(uconst_one_type-stored_other_arity_kept
	"%[0-9]+: T"
	"p() := <:c>:bv[1] = 0"
	"p(x) := x = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "%[0-9]+: F|Incompatible type information|Error")
# A definition on the line with the head
# of a stored one replaces it, so the stored sbf type does not count.
add_multiline_repl_test(uconst_one_type-line_definition_replaces_stored_head
	"%[0-9]+: T"
	"p() := <:c>:sbf = 0"
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "Incompatible type information|Error")

# A local definition used only in the inner specification has no use
# of c at the command's depth. Its annotation applies beside its call.
add_repl_test(uconst_one_type-local_used_only_inside
	"sat p() := <:c>:sbf = 0. <:c>:bv[1] = 1 && { p() }:tau != 0."
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
# Both siblings see the local bit type. The stored p contributes nothing.
add_multiline_repl_test(uconst_one_type-local_shadows_stored_inside
	"%[0-9]+: T"
	"p() := <:c>:sbf = 0"
	"sat p() := <:c>:bv[1] = 0. { p() }:tau != 0 && { <:c>:bv[1] = 1 }:tau != 0."
	FAIL_REGEX "Incompatible type information|Error")
add_multiline_repl_test(uconst_one_type-explicit_tau_in_called_rule
	"Incompatible type information in <:c>"
	"p() := <:c>:tau = 0"
	"sat { p() }:tau != 0 && { <:c>:sbf = 0 }:tau != 0"
	NO_FAIL_REGEX)
# The inner function call still types o1 throughout. No bit lies
# strictly between zero and one.
add_repl_test(uconst_one_type-stream_through_local_function
	"sat k() := {1}:bv[1]. o1[0] != 0 && o1[0] != 1 && { o1[0] = k() && <:c>:sbf = 0 }:tau != 0."
	"%1: F" FAIL_REGEX "Incompatible type information|Error")
