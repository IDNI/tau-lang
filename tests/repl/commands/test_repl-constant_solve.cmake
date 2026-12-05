#
# One value per uninterpreted constant, found by solving, not by a search
# (the owner's design, 3 December): `realizable` asks whether some value of
# the constants wins the game, and a run takes the values the solver gives
# for the condition the game is won for, once, before its first step.
#
# The cases are the design's five realizable regressions and the run that
# has exactly one winning value. Each matches the numbered answer of the
# last command at the end of its line.
#

include(add_repl_test)

set(_s "o1[t]:sbf")
set(_v1 "o1[t]:bv[32]")

# 1. One value cannot meet two eventualities that ask for two values.
add_repl_test(constant_solve-one_value_cannot_meet_two_eventualities
	"realizable G(${_s} = <:x>:sbf) && F(${_s} = 0) && F(${_s} = 1)"
	"%1: F\n" NO_TRACE REQUIRES ltlsynt sbf)
# 2. Every value wins.
add_repl_test(constant_solve-every_value_wins
	"realizable G(${_s} = <:x>:sbf) && F(${_s} = <:x>:sbf)"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt sbf)
# 3. The environment repeats the chosen value forever.
add_repl_test(constant_solve-input_repeats_the_value
	"realizable F(i1[t]:tau != <:x>:tau)"
	"%1: F\n" NO_TRACE REQUIRES ltlsynt)
# 4. Only x = 3 wins: 1 < o1 < x at some step and o1 >= x at another, with
#    o1 < 4 always.
set(_only3 "G(${_v1} < {4}:bv[32]) && F(i2[t]:bv[1] = o2[t]:bv[1] && ${_v1} < <:x>:bv[32] && ${_v1} > {1}:bv[32]) && F(${_v1} >= <:x>:bv[32])")
add_repl_test(constant_solve-only_one_value_wins
	"realizable ${_only3}" "%1: T\n" NO_TRACE REQUIRES ltlsynt bv)
add_multiline_repl_test(constant_solve-run_takes_the_one_winning_value
	"<:x> := \\{ 3 \\}:bv\\[32\\][\r\n]"
	STDIN "run 2 steps ${_only3}.\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:x> := .*<:x> := |UNKNOWN|not executable|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt bv)
# 5. A constant beside data atoms of four other outputs, after the session
#    met the sbf names in two orders and with propositions read as atoms:
#    the same answer, T, in both sessions.
set(_rows "(o2[t]:bv[32] < <:x2>:bv[32] || o2[t]:bv[32] > {1}:bv[32]) && (o3[t]:bv[32] < <:x3>:bv[32] || o3[t]:bv[32] > {1}:bv[32]) && (o4[t]:bv[32] < <:x4>:bv[32] || o4[t]:bv[32] > {1}:bv[32]) && (o5[t]:bv[32] < <:x5>:bv[32] || o5[t]:bv[32] > {1}:bv[32])")
set(_five "G(${_s} = <:x>:sbf && (${_s} = {a}:sbf || ${_s} = {b}:sbf || ${_s} = {c}:sbf)) && F(${_s} = {b}:sbf && i9[t]:bv[1] = o9[t]:bv[1] && ${_rows})")
foreach(_order "a b c d" "b a c d")
	string(REPLACE " " "" _tag "${_order}")
	set(_primer "")
	foreach(_n ${_order})
		string(APPEND _primer "n {${_n}}:sbf.\\n")
	endforeach()
	add_multiline_repl_test(constant_solve-same_answer_after_names_${_tag}
		"%5: T[\r\n]"
		STDIN "${_primer}set ltl-propositions atoms\\nrealizable ${_five}.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%5: F|UNKNOWN|Assertion|Segmentation fault|terminate called"
		REQUIRES ltlsynt sbf bv)
endforeach()
