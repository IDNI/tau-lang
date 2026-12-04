#
# A full bdd node table (default ids are 18 bits wide, 2^18 nodes) must end
# the command in an error, never in a verdict. The formula is satisfiable:
# 17 equal pairs x_i = y_i whose variables the tautology prefix orders
# grouped (all x before all y), so its bdd needs ~2^17 nodes plus
# intermediates.
#

set(TAU_BDD_FULL_SAT "sat {((((((x0|x0')&(x1|x1'))&((x2|x2')&(x3|x3')))&(((x4|x4')&(x5|x5'))&((x6|x6')&(x7|x7'))))&((((x8|x8')&(x9|x9'))&((x10|x10')&(x11|x11')))&(((x12|x12')&(x13|x13'))&((x14|x14')&((x15|x15')&(x16|x16'))))))&(((((y0|y0')&(y1|y1'))&((y2|y2')&(y3|y3')))&(((y4|y4')&(y5|y5'))&((y6|y6')&(y7|y7'))))&((((y8|y8')&(y9|y9'))&((y10|y10')&(y11|y11')))&(((y12|y12')&(y13|y13'))&((y14|y14')&((y15|y15')&(y16|y16')))))))&(((((x0^y0)'&(x1^y1)')&((x2^y2)'&(x3^y3)'))&(((x4^y4)'&(x5^y5)')&((x6^y6)'&(x7^y7)')))&((((x8^y8)'&(x9^y9)')&((x10^y10)'&(x11^y11)'))&(((x12^y12)'&(x13^y13)')&((x14^y14)'&((x15^y15)'&(x16^y16)')))))}:sbf != 0")

add_repl_test(bdd_capacity-overflow_is_no_verdict
	"${TAU_BDD_FULL_SAT}" "bdd node table exhausted" FAIL_REGEX ": T|: F")

# The session goes on after an overflow and nothing computed on the full
# table is reused: the same query fails again the same way instead of being
# answered from a cache. The nodes nothing holds any more are freed, so the
# later queries are answered: a constant already interned, a constant that
# needs new nodes, and no sbf at all. (The overflow happens while its line
# is parsed, when sbf constants are built, so the queries go on lines of
# their own. An answer met before keeps its history number.)
set(_bdd_novel "sat {(r1 & r4') | (r2 & r7 & r3') | (r3 ^ r8) | (r5 & r6 & r1')}:sbf != 0")
set(_bdd_session "${CMAKE_CURRENT_BINARY_DIR}/bdd_capacity_session.tau")
file(WRITE "${_bdd_session}" "${TAU_BDD_FULL_SAT}\n${TAU_BDD_FULL_SAT}\nsat {x0}:sbf != 0\n${_bdd_novel}\nsat x = 0 && x != 0\nquit\n")
add_raw_repl_test(bdd_capacity-session_continues
	"${TAU_RUN} -S error < \"${_bdd_session}\" 2>&1"
	"bdd node table exhausted.*bdd node table exhausted.*%1[^:]*: T.*%1[^:]*: T.*%2[^:]*: F"
	FAIL_REGEX "%1[^:]*: F|exhausted.*exhausted.*exhausted")

# Questions asked after an overflow, whose constants take the ids it freed,
# get the answers a process that never filled the table gives.
set(_bdd_questions "${_bdd_novel}
sat {(a & b) | (a' & c)}:sbf & {b' & c'}:sbf != 0
valid {(a & b) | (a' & c) | (b & c)}:sbf = {(a & b) | (a' & c)}:sbf
solve x:sbf = {(p & q) | s'}:sbf
normalize {(a & b) | (a & b')}:sbf != 0
sat {d ^ e ^ f ^ g ^ h}:sbf & {d ^ e ^ f ^ g ^ h}:sbf' != 0
quit
")
set(_bdd_answers "%1[^:]*: T[\r\n].*%2[^:]*: F[\r\n].*%3[^:]*: T[\r\n].*x := { p q \\| p q' s' \\| p' s' }:sbf.*%3[^:]*: T[\r\n].*%4[^:]*: F[\r\n]")
set(_bdd_fresh "${CMAKE_CURRENT_BINARY_DIR}/bdd_capacity_questions.tau")
file(WRITE "${_bdd_fresh}" "${_bdd_questions}")
add_raw_repl_test(bdd_capacity-questions_in_a_fresh_process
	"${TAU_RUN} -S error < \"${_bdd_fresh}\" 2>&1" "${_bdd_answers}")
set(_bdd_after "${CMAKE_CURRENT_BINARY_DIR}/bdd_capacity_questions_after_overflow.tau")
file(WRITE "${_bdd_after}" "${TAU_BDD_FULL_SAT}\n${_bdd_questions}")
add_raw_repl_test(bdd_capacity-questions_after_an_overflow
	"${TAU_RUN} -S error < \"${_bdd_after}\" 2>&1"
	"bdd node table exhausted.*${_bdd_answers}"
	FAIL_REGEX "exhausted.*exhausted")

# The same 17 grouped pairs split in two: the tautology fixing the variable
# order with pairs 0-8, and pairs 9-16. Each half fits in the node table on
# its own; their conjunction does not.
set(_bdd_order "(((((x0|x0')&(x1|x1'))&((x2|x2')&(x3|x3')))&(((x4|x4')&(x5|x5'))&((x6|x6')&(x7|x7'))))&((((x8|x8')&(x9|x9'))&((x10|x10')&(x11|x11')))&(((x12|x12')&(x13|x13'))&((x14|x14')&((x15|x15')&(x16|x16'))))))&(((((y0|y0')&(y1|y1'))&((y2|y2')&(y3|y3')))&(((y4|y4')&(y5|y5'))&((y6|y6')&(y7|y7'))))&((((y8|y8')&(y9|y9'))&((y10|y10')&(y11|y11')))&(((y12|y12')&(y13|y13'))&((y14|y14')&((y15|y15')&(y16|y16'))))))")
set(_bdd_low "${_bdd_order}&(x0^y0)'&(x1^y1)'&(x2^y2)'&(x3^y3)'&(x4^y4)'&(x5^y5)'&(x6^y6)'&(x7^y7)'&(x8^y8)'")
set(_bdd_high "(x9^y9)'&(x10^y10)'&(x11^y11)'&(x12^y12)'&(x13^y13)'&(x14^y14)'&(x15^y15)'&(x16^y16)'")

# A variable met for the first time after the table filled, while the same
# constant is still being built, is not cached: the constant is dropped
# with the error and no verdict is given.
add_repl_test(bdd_capacity-fresh_variable_after_overflow_is_no_verdict
	"sat {(${_bdd_low}&${_bdd_high})&z}:sbf != 0" "bdd node table exhausted"
	FAIL_REGEX ": T|: F")

# The ltl command prints its own verdict: when the table fills while the
# two constants are conjoined, it must print the error and no verdict, for
# either polarity (the verdict computed on the full table is wrong in both).
foreach(_rel "!=" "=")
	string(REPLACE "!=" "neq" _rel_name "${_rel}")
	string(REPLACE "=" "eq" _rel_name "${_rel_name}")
	add_repl_test(bdd_capacity-ltl_overflow_is_no_verdict_${_rel_name}
		"ltl G ({${_bdd_low}}:sbf & {${_bdd_high}}:sbf ${_rel} 0)"
		"bdd node table exhausted" FAIL_REGEX "REALIZABLE" REQUIRES ltlsynt)
endforeach()

# whatis calls no api function: a table filled while its argument is
# prepared is caught after the command, which then ends in the error.
add_repl_test(bdd_capacity-whatis_overflow_ends_in_error
	"whatis {${_bdd_low}}:sbf & {${_bdd_high}}:sbf" "bdd node table exhausted"
	NO_FAIL_REGEX)

# A run whose step fills the table while it conjoins an input value with a
# constant of the spec writes no output for that step and ends in the
# error.
set(_bdd_run_input "${CMAKE_CURRENT_BINARY_DIR}/bdd_capacity_run.in")
file(WRITE "${_bdd_run_input}" "${_bdd_high}\n${_bdd_high}\n")
add_repl_test(bdd_capacity-run_step_overflow_writes_no_output
	"i1:sbf := in file(\\\"${_bdd_run_input}\\\"). o1:sbf := out console. run 2 steps G (o1[t]:sbf = i1[t]:sbf & {${_bdd_low}}:sbf)."
	"bdd node table exhausted" FAIL_REGEX "o1\\[0\\]" REQUIRES hostfs)
