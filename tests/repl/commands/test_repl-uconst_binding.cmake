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
uconst_bound(ex_untyped "sat (ex <:c> <:c> != 0) && <:c> = 0" "${_q}")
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
