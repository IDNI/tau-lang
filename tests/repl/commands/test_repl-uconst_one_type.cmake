#
# An uninterpreted constant <:c> is a symbol of the signature: one name is one
# constant with one type in a whole command or program, inside its tau
# constants { ... }:tau at any depth and in the definitions it calls too. An
# untyped use takes the type the same name has elsewhere. Before, a tau
# constant typed its constants on its own, so an untyped use in a block took
# the default type tau and the command was refused as a type conflict
# ("expected :bv[1], found :tau"). As bv[1], c != 0 && c != 1 has no model.
#

include(add_repl_test)

add_repl_test(uconst_one_type-untyped_in_brace
	"sat <:c>:bv[1] != 0 && { <:c> != 0 && <:c> != 1 }:tau != 0" "%1: F"
	FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_outside_brace
	"sat { <:c>:bv[1] != 0 }:tau != 0 && <:c> != 0 && <:c> != 1" "%1: F"
	FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_brace_before_typed_brace
	"sat { <:c> != 0 && <:c> != 1 }:tau != 0 && { <:c>:bv[1] = 0 }:tau != 0"
	"%1: F" FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-untyped_in_nested_brace
	"sat { { <:c> != 0 && <:c> != 1 }:tau != 0 }:tau != 0 && <:c>:bv[1] = 0"
	"%1: F" FAIL_REGEX "Incompatible type information|Error")
# Blocks that type their constants through one another, in either order.
add_repl_test(uconst_one_type-siblings_in_order
	"sat { <:c> = 0 }:tau != 0 && { <:c> = <:d> }:tau != 0 && { <:d>:bv[1] = 0 }:tau != 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
add_repl_test(uconst_one_type-siblings_reversed
	"sat { <:d>:bv[1] = 0 }:tau != 0 && { <:c> = <:d> }:tau != 0 && { <:c> = 0 }:tau != 0"
	"%1: T" FAIL_REGEX "Incompatible type information|Error")
# A definition given before: a fresh untyped block takes the type its body
# gives the constant.
add_repl_test(uconst_one_type-definition_types_fresh_brace
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	"%[0-9]+: F" FAIL_REGEX "Incompatible type information|Error")

# Controls, the same before and after: one type everywhere, or none written;
# the commands of one line each have their own constants; and two types for
# one name are a type error, across blocks too.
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
# A definition of the line gives its constant's type to a block of a later
# command that calls it, and not to a command that does not.
add_repl_test(uconst_one_type-line_definition_per_command
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0. sat <:c>:sbf = 0"
	"%[0-9]+: F.*%[0-9]+: T")
add_repl_test(uconst_one_type-across_brace_conflict
	"sat <:c>:sbf = 0 && { <:c>:bv[1] = 1 }:tau != 0"
	"Incompatible type information in <:c>" NO_FAIL_REGEX)
add_repl_test(uconst_one_type-sibling_braces_conflict
	"sat { <:c>:sbf = 1 }:tau != 0 && { <:c>:bv[1] = 1 }:tau != 0"
	"Incompatible type information in <:c>" NO_FAIL_REGEX)

# A call takes its constants' types from the definitions of its own
# signature: `p()` from p() := ..., not from a p(x) := ... beside it, written
# on the line or stored. Before, every definition of the symbol counted, so
# <:c> was sbf there and bv[1] here and the command was refused.
add_repl_test(uconst_one_type-call_reads_its_arity_on_line
	"p(x) := <:c>:sbf = x. p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	"%[0-9]+: F" FAIL_REGEX "Incompatible type information|Error")
add_multiline_repl_test(uconst_one_type-call_reads_its_arity_stored
	"%[0-9]+: F"
	"p(x) := <:c>:sbf = x" "p() := <:c>:bv[1] = 0"
	"sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "Incompatible type information|Error")
# A definition of the line replaces the stored one of its head only: the
# stored p() stays in force beside p(x) and gives <:c> its type. Before, the
# line's p(x) hid every stored p, and the block took the type tau.
add_multiline_repl_test(uconst_one_type-stored_other_arity_kept
	"%[0-9]+: F"
	"p() := <:c>:bv[1] = 0"
	"p(x) := x = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "%[0-9]+: T|Incompatible type information|Error")
# Control, the same before and after: a definition of the line with the head
# of a stored one replaces it, so the stored sbf type does not count.
add_multiline_repl_test(uconst_one_type-line_definition_replaces_stored_head
	"%[0-9]+: F"
	"p() := <:c>:sbf = 0"
	"p() := <:c>:bv[1] = 0. sat p() && { <:c> != 0 && <:c> != 1 }:tau != 0"
	FAIL_REGEX "Incompatible type information|Error")
