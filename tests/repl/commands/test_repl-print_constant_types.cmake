#
# An uninterpreted constant prints its type when it is not tau: the name and
# the type together name the constant.
#

include(add_repl_test)

add_repl_test(print_constant_types-in_a_tau_value "{<:c>:sbf = 0}:tau"
	"%1: [{] <:c>:sbf = 0 [}]:tau")
add_repl_test(print_constant_types-solve_witness "solve x:tau = {<:c>:sbf = 0}:tau"
	"x := [{] <:c>:sbf = 0 [}]:tau")
# the printed solution, pasted back, names the same constant
add_raw_repl_test(print_constant_types-solve_witness_reads_back
	"c=$(${TAU_RUN} -e 'solve x:tau = {<:c>:sbf = 0}:tau' 2>&1 | grep 'x := ' | sed 's/.*x := //'); echo \"value=$c\"; ${TAU_RUN} -e \"valid $c = {<:c>:sbf = 0}:tau\" 2>&1 | grep '^%'"
	"value=[^~]*%1: T" FAIL_REGEX "%1: F" REQUIRES sbf)
# controls: a constant of tau needs none; a typed constant pasted back
add_repl_test(print_constant_types-tau_needs_none "<:d> = 0" "%1: <:d> = 0")
add_repl_test(print_constant_types-history_reads_it
	"{<:c>:sbf = 0}:tau != 0. valid (%1) <-> ({<:c>:sbf = 0}:tau != 0)" "%2: T")
