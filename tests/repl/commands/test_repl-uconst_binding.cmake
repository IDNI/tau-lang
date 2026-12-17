#
# An uninterpreted constant <:c> is a symbol of the signature: one name is one
# object everywhere, so no quantifier and no definition parameter can bind it.
# Before the refusal, a binder made a second object of the same name and the
# first three cases answered T.
#

include(add_repl_test)

# uconst_bound(<name> <command> <binder description>)
function(uconst_bound name command where)
	add_repl_test(uconst_bound-${name} "${command}"
		"The constant <:c> cannot be bound ${where}: a constant is a symbol of the signature"
		NO_FAIL_REGEX NO_TRACE FLAGS --color false)
endfunction()

set(_q "by a quantifier")
set(_d "as a parameter of a definition")
uconst_bound(ex "sat (ex <:c>:sbf <:c>:sbf != 0) && <:c>:sbf = 0" "${_q}")
uconst_bound(fall "sat (fall <:c>:sbf <:c>:sbf) = 0 && <:c>:sbf = 1" "${_q}")
uconst_bound(predicate_parameter
	"p(<:c>:sbf) := <:c>:sbf = 0. sat p(0:sbf) && <:c>:sbf != 0" "${_d}")
uconst_bound(all "sat all <:c>:sbf <:c> = 0" "${_q}")
uconst_bound(fex "sat (fex <:c>:sbf <:c>:sbf) = 1" "${_q}")
uconst_bound(second_of_two "sat ex x:sbf, <:c>:sbf x = <:c>" "${_q}")
uconst_bound(function_parameter "f(<:c>:sbf) := <:c>'." "${_d}")
uconst_bound(definition_untyped "p(<:c>) := <:c> = 0." "${_d}")
uconst_bound(in_tau_constant "sat { ex <:c>:sbf <:c> != 0 }:tau != 0" "${_q}")
uconst_bound(definition_in_tau_constant
	"sat { p(<:c>:sbf) := <:c> = 0. p(0:sbf) }:tau != 0" "${_d}")

# A bound variable beside the constant, a variable called c and a parameter
# compared with the constant keep their meaning.
add_repl_test(uconst_bound-variable_beside
	"sat (ex x:sbf x != <:c>) && <:c>:sbf = 0" ": T")
add_repl_test(uconst_bound-variable_named_c
	"sat (ex c:sbf c != 0) && <:c>:sbf = 0" ": T")
add_repl_test(uconst_bound-parameter_compared
	"p(x:sbf) := x = <:c>. sat p(0:sbf) && <:c>:sbf != 0" ": F")
add_repl_test(uconst_bound-all_variable
	"sat all x:sbf x & <:c> = 0" ": T")

# A substitution that would put the constant where a variable is bound is
# refused: before, `s` printed `fex <:c> <:c> = 1 && <:c> = 0` and `sat %`
# said T. A pattern that a fall or fex binds and that occurs nowhere free is
# refused first, as a bound variable cannot be replaced at all.
set(_bound "Substitution refused: the variable is bound in the input")
add_repl_test(uconst_bound-subst_makes_binder
	"s ((fex x:sbf x) = 1:sbf && <:c>:sbf = 0) [x:sbf / <:c>:sbf]" "${_bound}"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)
add_repl_test(uconst_bound-inst_makes_binder
	"i (fall x:sbf x) [x:sbf / <:c>:sbf]" "${_bound}"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)
# inst replaces variables only
add_repl_test(uconst_bound-inst_constant_slot
	"inst <:c>:sbf = 0 [<:c>:sbf / 1:sbf]"
	"inst replaces a variable; <:c> is a constant"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)

# A constant elsewhere in a head, in a bound stream's index, as an actual
# argument or as a structural match of subst binds nothing.
add_repl_test(uconst_bound-head_pattern
	"p(0:sbf & <:c>:sbf) := T. sat p(0:sbf)" ": T")
add_repl_test(uconst_bound-head_fallback
	"p(x) fallback <:c>:sbf := T. sat p(0:sbf) fallback <:c>:sbf" ": T")
# A constant offset in a head matches only the same constant: p[0]() takes
# the rule written for it.
add_repl_test(uconst_bound-recurrence_offset
	"p[<:c>]() := T. p[0]() := F. sat p[0]()" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|%2|Error|Assertion|Segmentation|Aborted")
add_repl_test(uconst_bound-recurrence_offset_same_constant
	"p[<:c>]() := T. p[0]() := F. sat p[<:c>]()" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|%2|Error|Assertion|Segmentation|Aborted")
add_repl_test(uconst_bound-stream_index
	"normalize ex i1[<:c>]:sbf i1[<:c>] = 0" ": T")
add_repl_test(uconst_bound-actual_argument
	"p(x:sbf) := x = 0. sat p(<:c>:sbf) && <:c>:sbf != 0" ": F")
add_repl_test(uconst_bound-subst_structural
	"subst <:c>:sbf = 0 [<:c>:sbf / 1:sbf]" ": F")
# An untyped <:c> after a quantifier keyword is no binder: the grammar keeps
# constants out of quantified variables, so this is a product of variables.
add_repl_test(uconst_bound-untyped_is_a_product
	"nnf all <:c> x = 0" "all&<:c>&x = 0" FLAGS --charvar false)

# A constant in a head argument matches only itself (one constant per name,
# never bound): the head p(<:c>') does not match the call p(<:d>'), and
# p(f(<:c>)) does not match p(f(0)).
add_repl_test(uconst_bound-head_constant_other_name
	"p(<:c>') := T. p(x) := F. sat p(<:d>')" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|%2|Error|Assertion|Segmentation|Aborted")
add_repl_test(uconst_bound-head_constant_same_name
	"p(<:c>') := T. p(x) := F. sat p(<:c>')" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|%2|Error|Assertion|Segmentation|Aborted")
# Two heads that differ only in a constant are two definitions: p(<:d>')
# replaced p(<:c>') as if the constants were parameter names, and the call
# p(<:c>') then fell to the catch-all p(x) and gave F.
add_repl_test(uconst_bound-head_constants_are_two_heads
	"p(<:c>') := T. p(<:d>') := T. p(x) := F. sat p(<:c>')"
	"\\[2\\] p\\(<:d>'\\) := T\\.[\r\n].*%1: T[\r\n]"
	FAIL_REGEX "%1: F|%2|Error|Assertion|Segmentation|Aborted")
# a control: one constant twice is one head, and the later rule replaces it
# in place, at [1]; a second entry fails
add_repl_test(uconst_bound-head_same_constant_replaces
	"p(<:c>') := T. p(<:c>') := F. sat p(<:c>')"
	"\\[1\\] p\\(<:c>'\\) := F\\.[\r\n].*%1: F[\r\n]"
	FAIL_REGEX "%1: T|%2|\\[2\\] p|Error|Assertion|Segmentation|Aborted")
# The constant written with its type is the same constant: the later rule
# replaces the earlier one. The typed head kept its type as a child, the
# heads compared as different, and `defs` listed the stale rule beside it.
add_repl_test(uconst_bound-head_typed_constant_replaces
	"z[<:c>:tau]() := T. z[<:c>]() := F. defs"
	"Definitions:[\r\n] +\\[1\\] z\\[<:c>\\]\\(\\) := F\\.[\r\n]"
	FAIL_REGEX "\\[2\\] z|Error|Assertion|Segmentation|Aborted")
add_repl_test(uconst_bound-head_constant_whole_argument
	"p(f(<:c>)) := T. p(f(0)) := F. n p(f(0))" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|%2|Error|Assertion|Segmentation|Aborted")
# A shift from a constant is the same fixed reference in head and call.
add_repl_test(uconst_bound-head_constant_shift
	"p(f[<:c>-1]()) := T. n p(f[<:c>-1]())" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|%2|relative offset|Error|Assertion|Segmentation|Aborted")
