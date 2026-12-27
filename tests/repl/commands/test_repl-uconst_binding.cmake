#
# An uninterpreted constant <:c> is a symbol of the signature: one name is one
# object at its depth, so no quantifier and no definition parameter can bind it.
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
# without a type as well: `all <:c>` is no product of the letters a, l, l and <:c>
uconst_bound(all_untyped "sat all <:c> <:c> = 0" "${_q}")
uconst_bound(ex_untyped "sat ex <:c> <:c> = 0" "${_q}")
uconst_bound(fex_untyped "n fex <:c> <:c>" "${_q}")
uconst_bound(second_of_two_untyped "sat ex x, <:c> x = <:c>" "${_q}")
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

# A substitution does not put the constant where a variable is bound: before,
# `s` printed `fex <:c> <:c> = 1 && <:c> = 0` and `sat %` said T. A pattern
# that a fall or fex binds and that occurs nowhere free names no variable of
# the input, which stays as it is.
set(_bound "Substitution pattern did not match anything in the input [(]value=x[)].*%1: ")
add_repl_test(uconst_bound-subst_makes_binder
	"s ((fex x:sbf x) = 1:sbf && <:c>:sbf = 0) [x:sbf / <:c>:sbf]"
	"${_bound}fex b1:sbf b1 = 1 && <:c>:sbf = 0[\r\n]"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)
add_repl_test(uconst_bound-inst_makes_binder
	"i (fall x:sbf x) [x:sbf / <:c>:sbf]" "${_bound}fall b1:sbf b1[\r\n]"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)
# inst replaces variables only
add_repl_test(uconst_bound-inst_constant_slot
	"inst <:c>:sbf = 0 [<:c>:sbf / 1:sbf]"
	"inst replaces a variable; <:c> is a constant"
	NO_FAIL_REGEX NO_TRACE FLAGS --color false)

# A constant elsewhere in a head, in a bound stream's index, as an actual
# argument or as a structural match of subst binds nothing. A head argument
# that holds it beside other symbols is no variable, and a definition takes
# only variables as its arguments.
set(_head_refused "only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments")
add_repl_test(uconst_bound-head_pattern_refused
	"p(0:sbf & <:c>:sbf) := T. sat p(0:sbf)" "${_head_refused}"
	FAIL_REGEX "%[0-9]+: T|cannot be bound")
add_repl_test(uconst_bound-head_fallback
	"p(x:sbf) fallback (<:c>:sbf = 0) := T. sat p(0:sbf) fallback (<:c>:sbf = 0)"
	"%1: T[\r\n]" FAIL_REGEX "cannot be bound|Error")
add_repl_test(uconst_bound-head_fallback_of_a_function
	"f(x:sbf):sbf fallback <:c>:sbf := x. n f(1:sbf) fallback <:c>:sbf"
	"%1: 1:sbf[\r\n]" FAIL_REGEX "cannot be bound|Error")
# A fallback has the type of its relation: <:c>:sbf is a value and p a formula.
add_repl_test(uconst_bound-head_fallback_of_another_type
	"p(x:sbf) fallback <:c>:sbf := T. sat p(0:sbf) fallback <:c>:sbf"
	"its definition is a formula, true or false, and the call stands where a value is expected"
	NO_TRACE FAIL_REGEX "%1: |cannot be bound")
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
# Also where a word is a name of its own (charvar off): `all <:c> x` is no
# product of `all`, <:c> and x.
add_repl_test(uconst_bound-untyped_is_no_product
	"nnf all <:c> x = 0" "${_q}" NO_FAIL_REGEX FLAGS --charvar false)

# A constant under a compound argument of a head is refused with it: the
# head p(<:c>') matched only the calls p(<:c>'), case by case. The refusal
# stops only its own command: the call after it takes the catch-all p(x) :=
# F, so it is F and not the T of the refused head.
add_repl_test(uconst_bound-head_compound_constant_refused
	"p(<:c>') := T. p(x) := F. sat p(<:d>')" "${_head_refused}.*%1: F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|cannot be bound|%2: ")
# The constant written with its type is the same constant: the later rule
# replaces the earlier one. The typed head kept its type as a child, the
# heads compared as different, and `defs` listed the stale rule beside it.
add_repl_test(uconst_bound-head_typed_constant_replaces
	"z[<:c>:tau]() := T. z[<:c>]() := F. defs"
	"Definitions:[\r\n] +\\[1\\] z\\[<:c>\\]\\(\\) := F\\.[\r\n]"
	FAIL_REGEX "\\[2\\] z|Error|Assertion|Segmentation|Aborted")
