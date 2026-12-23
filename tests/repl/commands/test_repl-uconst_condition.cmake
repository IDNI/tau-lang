#
# A program that reads uninterpreted constants is 0 or not with their values,
# so comparing it with 0 is a condition on them, and the condition may have
# several parts: { always (o2[t] = <:c> && <:c> = { 5 }) } != 0 is <:c> = 5,
# over qlt spelled with < on both sides. A variable or stream replaced by such a
# program makes the condition of a comparison that was one atom. The program
# ended with a segmentation fault there.
#

include(add_repl_test)

# uconst_condition(<name> <verdict> <command> <types>)
function(uconst_condition name verdict command)
	add_repl_test(uconst_condition-${name} "${command}" ": ${verdict}"
		TIMEOUT 60 REQUIRES ${ARGN})
endfunction()

set(_point "{ always (o2[t]:qlt = <:c>:qlt && <:c>:qlt = { 5 }:qlt) }:tau")
set(_two "{ always (o2[t]:sbf = <:c>:sbf && (<:c>:sbf = 0 || <:d>:sbf = 0)) }:tau")
set(_bits "{ always (o2[t]:bv[2] = <:c>:bv[2] && (<:c>:bv[2] = { 1 }:bv[2] || <:d>:bv[2] = 0)) }:tau")

# A stream said to equal the program.
uconst_condition(stream_nonzero T
	"sat always (o1[t]:tau = ${_point} && o1[t]:tau != 0)" qlt)
uconst_condition(stream_zero_at_the_point F
	"sat always (o1[t]:tau = ${_point} && o1[t]:tau = 0) && <:c>:qlt = { 5 }:qlt" qlt)
uconst_condition(stream_above T
	"sat always (o1[t]:tau = { always (o2[t]:qlt = o3[t]:qlt && <:c>:qlt > { 5 }:qlt) }:tau && o1[t]:tau != 0)" qlt)
uconst_condition(stream_two_constants T
	"sat always (o1[t]:tau = { always (o2[t]:qlt = <:c>:qlt && <:c>:qlt = <:d>:qlt && <:d>:qlt = { 5 }:qlt) }:tau && o1[t]:tau != 0)" qlt)
uconst_condition(stream_disjunction T
	"sat always (o1[t]:tau = ${_two} && o1[t]:tau != 0)" sbf)
uconst_condition(without_braces T
	"sat o2[0]:qlt = <:c>:qlt && <:c>:qlt = <:d>:qlt && <:d>:qlt = { 5 }:qlt" qlt)

# A variable replaced by it: propagated, or eliminated.
uconst_condition(propagated T
	"valid all x:tau ((x = ${_point} && x != 0) <-> (x = ${_point} && <:c>:qlt = { 5 }:qlt))" qlt)
uconst_condition(eliminated T
	"valid (ex x:tau (x = ${_two} && x != 0)) <-> (<:c>:sbf = 0 || <:d>:sbf = 0)" sbf)
uconst_condition(eliminated_universal T
	"valid (all x:tau (x = ${_two} -> x = 0)) <-> (<:c>:sbf != 0 && <:d>:sbf != 0)" sbf)
uconst_condition(eliminated_beside_a_variable T
	"valid (ex y:tau (y = 0 && (ex x:tau ((x | y) = ${_two} && !(x = 0))))) <-> (<:c>:sbf = 0 || <:d>:sbf = 0)" sbf)

# The comparison below a disjunction and below a negation.
uconst_condition(in_a_disjunction T
	"valid all y:sbf ((ex x:tau (x = ${_two} && (x = 0 || y = 0))) <-> (<:c>:sbf != 0 && <:d>:sbf != 0 || y = 0))" sbf)
uconst_condition(under_a_negation T
	"valid all y:sbf ((ex x:tau (x = ${_bits} && !(y = 0 && x = 0))) <-> (<:c>:bv[2] = { 1 }:bv[2] || <:d>:bv[2] = 0 || y != 0))" bv sbf)
