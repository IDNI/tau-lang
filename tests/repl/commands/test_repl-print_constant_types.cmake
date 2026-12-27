#
# Printing the type preserves it when the value is read back.
#

include(add_repl_test)

add_repl_test(print_constant_types-in_a_tau_value "{<:c>:sbf = 0}:tau"
	"%1: [{] <:c>:sbf = 0 [}]:tau")
# Solving retains the entire value, including the typed symbol.
add_repl_test(print_constant_types-solve_witness "solve x:tau = {<:c>:sbf = 0}:tau"
	"x := [{] <:c>:sbf = 0 [}]:tau" FAIL_REGEX "<:c>:sbf :=")
# Read the printed solution back at the same depth.
add_raw_repl_test(print_constant_types-solve_witness_reads_back
	"s=$(${TAU_RUN} -e 'solve x:tau = {<:c>:sbf = 0}:tau' 2>&1); x=$(echo \"$s\" | grep 'x := ' | sed 's/.*x := //'); ${TAU_RUN} -e \"valid ($x = {<:c>:sbf = 0}:tau)\" 2>&1 | grep '^%'"
	"%1: T" FAIL_REGEX "%1: F" REQUIRES sbf)
# controls: a constant of tau needs none; a typed constant pasted back
add_repl_test(print_constant_types-tau_needs_none "<:d> = 0" "%1: <:d> = 0")
add_repl_test(print_constant_types-history_reads_it
	"{<:c>:sbf = 0}:tau != 0. valid (%1) <-> ({<:c>:sbf = 0}:tau != 0)" "%2: T")
