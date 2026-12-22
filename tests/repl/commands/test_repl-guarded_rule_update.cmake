# A rule taken from an input stream of type tau and written to u is in force
# from the next step on, also when it only binds an output under a condition
# on an input: always (i12[t] = k -> o5[t] = v). The specification that takes
# the rules is the router of IDNI/tau-testnet. On the build of 21 Dec 2026
# the guarded rule gave u[1] := T, nothing was revised, and no message said
# so; the same rule written with `?:` was applied.
include(add_repl_test)

set(_router "always ((!(i0[t] = 0)) ? (u[t] = i0[t] && o0[t] = 0) : o0[t] = 1)")
set(_dropped "u\\[1\\] *:= (T|F|0|1)[\r\n]|no solvable alternative|No solution found|Error|Assertion|Aborted")

# The rule arrives at step 1. Steps 2 and 3 read i12 = 3, where the guard
# holds, so o5 is 7.
add_multiline_repl_test(guarded_rule_update-implication_is_in_force
	"Updated specification.*o5\\[2\\] *:= (\\{ 7 \\}|7)[\r\n].*o5\\[3\\] *:= (\\{ 7 \\}|7)[\r\n]"
	STDIN "run 4 steps ${_router}\\nF\\nalways ((i12[t]:bv[16] = {3}:bv[16]) -> (o5[t]:bv[24] = {7}:bv[24]))\\nF\\n{3}\\nF\\n{3}\\nq\\nq\\n"
	FAIL_REGEX "${_dropped}|o5\\[[23]\\] *:= (\\{ )?([0-689]|7[0-9])"
	REQUIRES bv)

# The control: the same rule with its other branch written out.
add_multiline_repl_test(guarded_rule_update-if_then_else_is_in_force
	"Updated specification.*o5\\[2\\] *:= (\\{ 7 \\}|7)[\r\n].*o5\\[3\\] *:= (\\{ 9 \\}|9)[\r\n]"
	STDIN "run 4 steps ${_router}\\nF\\nalways ((i12[t]:bv[16] = {3}:bv[16]) ? o5[t]:bv[24] = {7}:bv[24] : o5[t]:bv[24] = {9}:bv[24])\\nF\\n{3}\\nF\\n{4}\\nq\\nq\\n"
	FAIL_REGEX "${_dropped}"
	REQUIRES bv)
