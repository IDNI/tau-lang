#
# An uninterpreted constant prints its type when it is not tau: the name and
# the type together name the constant.
#

include(add_repl_test)

add_repl_test(print_constant_types-in_a_tau_value "{<:c>:sbf = 0}:tau"
	"%1: [{] <:c>:sbf = 0 [}]:tau")
# solve gives the constant a value too, also one inside a tau constant
# (this branch, with #326 and #327), and names it with its type
add_repl_test(print_constant_types-solve_witness "solve x:tau = {<:c>:sbf = 0}:tau"
	"(<:c>:sbf := [{] 0 [}]:sbf[^~]*x := [{] T [}]:tau|x := [{] T [}]:tau[^~]*<:c>:sbf := [{] 0 [}]:sbf)")
# the printed solution, pasted back, names the same constant: the equation
# holds where the constant has its printed value. With <:d> in its place
# it does not (%1: F).
add_raw_repl_test(print_constant_types-solve_witness_reads_back
	"s=$(${TAU_RUN} -e 'solve x:tau = {<:c>:sbf = 0}:tau' 2>&1); c=$(echo \"$s\" | grep -E '^[[:space:]]*<:c>[^ ]* := ' | sed 's/^[[:space:]]*//; s/ := / = /'); x=$(echo \"$s\" | grep 'x := ' | sed 's/.*x := //'); echo \"constant=$c value=$x\"; ${TAU_RUN} -e \"valid ($c) -> ($x = {<:c>:sbf = 0}:tau)\" 2>&1 | grep '^%'"
	"constant=<:c>:sbf = [^~]*%1: T" FAIL_REGEX "%1: F" REQUIRES sbf)
# controls: a constant of tau needs none; a typed constant pasted back
add_repl_test(print_constant_types-tau_needs_none "<:d> = 0" "%1: <:d> = 0")
add_repl_test(print_constant_types-history_reads_it
	"{<:c>:sbf = 0}:tau != 0. valid (%1) <-> ({<:c>:sbf = 0}:tau != 0)" "%2: T")
