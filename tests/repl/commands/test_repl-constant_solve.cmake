#
# One value per uninterpreted constant, found by solving, not by a search
# (the owner's design, 3 December): `realizable` asks whether some value of
# the constants wins the game, and a run takes the values the solver gives
# for the condition the game is won for, once, before its first step.
#
# The cases are the design's five realizable regressions. Each case matches
# the numbered answer at the end of its line. The first three are controls:
# devel, which held the constant in a hidden stream, gives the same
# answers; they pin that the named value keeps them. The last two (a
# bitvector constant only one value of which wins, and a constant beside
# four more outputs) answer UNKNOWN on devel: they need the data game's
# class codes to carry, per class, the condition on the constants under
# which the class exists, and the run to take its value from the
# condition the game is won for.
#

include(add_repl_test)

set(_s "o1[t]:sbf")

# 1. One value cannot meet two eventualities that ask for two values.
add_repl_test(constant_solve-control_one_value_cannot_meet_two_eventualities
	"realizable G(${_s} = <:x>:sbf) && F(${_s} = 0) && F(${_s} = 1)"
	"%1: F\n" NO_TRACE REQUIRES ltlsynt sbf)
# 2. Every value wins.
add_repl_test(constant_solve-control_every_value_wins
	"realizable G(${_s} = <:x>:sbf) && F(${_s} = <:x>:sbf)"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt sbf)
# 3. The environment repeats the chosen value forever.
add_repl_test(constant_solve-control_input_repeats_the_value
	"realizable F(i1[t]:tau != <:x>:tau)"
	"%1: F\n" NO_TRACE REQUIRES ltlsynt)

set(_v1 "o1[t]:bv[32]")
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
	# one command per name: the names are a list, not one word
	string(REPLACE " " ";" _names "${_order}")
	foreach(_n IN LISTS _names)
		string(APPEND _primer "n {${_n}}:sbf.\\n")
	endforeach()
	add_multiline_repl_test(constant_solve-same_answer_after_names_${_tag}
		"%5: T[\r\n]"
		STDIN "${_primer}set ltl-propositions atoms\\nrealizable ${_five}.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%5: F|UNKNOWN|Assertion|Segmentation fault|terminate called"
		REQUIRES ltlsynt sbf bv)
endforeach()

# 6. A constant read by a comparison over a modular type (bv[2], bv[8]):
#    its bits are conditions of the code game, so the run takes its value
#    from the condition the game is won for. o1 > x always and o1 = 1 (5)
#    once: over bv[2] only x = 0 wins, over bv[8] any x below 5; no output
#    is then 0.
foreach(_w 2 8)
	if(_w EQUAL 2)
		set(_goal "{1}:bv[2]")
		set(_x "0")
	else()
		set(_goal "{5}:bv[8]")
		set(_x "(0|\\{ [1-4] \\}:bv\\[8\\])")
	endif()
	add_multiline_repl_test(constant_solve-run_takes_the_modular_value_bv${_w}
		"<:x> := ${_x}[\r\n].*o1\\[0\\] := [1-9][0-9]*[\r\n].*o1\\[1\\] := [1-9][0-9]*[\r\n]"
		STDIN "run 2 steps G(o1[t]:bv[${_w}] > <:x>:bv[${_w}]) && F(o1[t]:bv[${_w}] = ${_goal}).\\nq\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:x> := .*<:x> := |o1\\[[01]\\] := 0[\r\n]|<:x> := \\{ 1 \\}.*o1\\[[01]\\] := 1[\r\n]|<:x> := \\{ 2 \\}.*o1\\[[01]\\] := [12][\r\n]|<:x> := \\{ 3 \\}.*o1\\[[01]\\] := [1-3][\r\n]|<:x> := \\{ 4 \\}.*o1\\[[01]\\] := [1-4][\r\n]|UNKNOWN|not executable|Assertion|Segmentation fault|terminate called"
		REQUIRES ltlsynt bv)
endforeach()
# A constant of a modular type wider than 8 bits is not read bit by bit:
# the formula regions decide the game, as without class conditions, and do
# so as before (bit conditions over bv[16] took some 60 s; no time limit is
# tested).
add_repl_test(constant_solve-wide_modular_constant_is_quick
	"realizable G(o1[t]:bv[16] > <:x>:bv[16]) && G(o2[t]:bv[16] < <:y>:bv[16]) && F(o1[t]:bv[16] = {5}:bv[16]) && F(o2[t]:bv[16] = {300}:bv[16])"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt bv)

# The paths of the condition are solved in the order of the text, never of
# a printed form (an sbf value of several variables prints in the order the
# session met its atoms). o3 and o4 are 0 exactly when c = a|b and d = a|c,
# the first disjunct written, after any primer (the first build of the
# solved values gave c = a|c in a fresh session and a|b after {b}:sbf.).
# CONTROLS: devel gives the same values in these three sessions.
set(_two "G(o1[t]:sbf = <:c>:sbf && o2[t]:sbf = <:d>:sbf && o3[t]:sbf = <:c> ^ {a|b}:sbf && o4[t]:sbf = <:d> ^ {a|c}:sbf && ((<:c> = {a|b}:sbf && <:d> = {a|c}:sbf) || (<:c> = {a|c}:sbf && <:d> = {a|b}:sbf)))")
foreach(_tag fresh b c)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-control_paths_in_the_order_of_the_text_${_tag}
		"o3\\[0\\] *:= 0[\r\n]+o4\\[0\\] *:= 0[\r\n]"
		STDIN "${_primer}run 1 steps ${_two}.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:c> := .*<:c> := |<:d> := .*<:d> := |o[34]\\[0\\] *:= [^0]|UNKNOWN|Assertion|Segmentation fault|terminate called")
endforeach()
# Two ways to meet the condition that read no value written in the text
# (a|b and a|c are computed from {a}, {b} and {c}) and give different
# values: the text does not fix the value, and the run is refused (the
# first build chose by the printed form, a|b fresh and a|c after {c}:sbf.).
foreach(_tag fresh c)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-values_the_text_does_not_fix_are_refused_${_tag}
		"the text of the run does not fix the values of the uninterpreted constants"
		STDIN "${_primer}run 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = {a}:sbf | {b}:sbf || <:c> = {a}:sbf | {c}:sbf)).\\nq\\n"
		FAIL_REGEX "<:c> := |o\\[0\\] *:= |is unsat|Assertion|Segmentation fault|terminate called")
endforeach()
# A history entry keeps the texts of the command that stored it: a later
# command that prints the same entry, from its disjuncts written the other
# way round, does not change the value a run of the entry takes (it gave b
# after the second command, a before).
add_multiline_repl_test(constant_solve-history_entry_keeps_its_first_text
	"steps %1[.].*<:c> := \\{ a \\}:sbf[\r\n].*o\\[0\\] *:= a[\r\n]"
	STDIN "n G(o[t]:sbf = <:c>:sbf && (<:c> = {a} || <:c> = {b})).\\nn G(o[t]:sbf = <:c>:sbf && (<:c> = {b} || <:c> = {a})).\\nrun 1 steps \\0451.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:c> := \\{ b|o\\[0\\] *:= b|<:c> := .*<:c> := |UNKNOWN|Assertion|Segmentation fault|terminate called")
# A constant an update brings is chosen from the update as written: the
# folded update holds its disjuncts in the order the session met {a} and
# {b} (the first build chose b in a fresh session and a after {b}:sbf.).
# (After {b} devel gives a too: that case is a control.)
foreach(_tag fresh b)
	set(_primer "")
	set(_ctl "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
		set(_ctl "control_")
	endif()
	add_multiline_repl_test(constant_solve-${_ctl}update_constant_from_its_text_${_tag}
		"<:d> := \\{ a \\}:sbf[\r\n].*o2\\[1\\] *:= a[\r\n]"
		STDIN "${_primer}run 2 steps u[t] = i1[t] && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:d>:sbf && (<:d> = {a}:sbf || <:d> = {b}:sbf)).\\nF.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:d> := \\{ b|o2\\[[0-9]\\] *:= b|<:d> := .*<:d> := |UNKNOWN|Assertion|Segmentation fault|terminate called")
endforeach()
# Two ways of meeting the condition that read the same written values,
# each tying c and d to them the other way round: the key of a path does
# not tell them apart, so both are solved, and their different values
# refuse the run in every session (the second build of the solved values
# gave c = a', d = b' in a fresh session and c = b', d = a' after {b}:sbf.).
set(_w2 "G(o1[t]:sbf = <:c>:sbf && o2[t]:sbf = <:d>:sbf && o3[t]:sbf = {a|b}:sbf && <:c> != 0 && <:d> != 0 && (<:c> & {a}:sbf | <:d> & {b}:sbf = 0 || <:c> & {b}:sbf | <:d> & {a}:sbf = 0))")
foreach(_tag fresh b)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-crossed_values_are_refused_${_tag}
		"the text of the run does not fix the values of the uninterpreted constants"
		STDIN "${_primer}run 1 steps ${_w2}.\\nq\\n"
		FAIL_REGEX "<:c> := |<:d> := |o[123]\\[0\\] *:= |is unsat|Assertion|Segmentation fault|terminate called")
endforeach()
# The same for an update that takes effect steps after its input came:
# its text is kept for the run, not only for the step it was read at (the
# second build chose b fresh and after {a}:sbf., a after {b}:sbf.).
foreach(_tag fresh a b)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-later_update_constant_from_its_text_${_tag}
		"<:d> := \\{ a \\}:sbf[\r\n]"
		STDIN "${_primer}run 4 steps u[t] = i1[t-1] && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:d>:sbf && (<:d> = {a}:sbf || <:d> = {b}:sbf)).\\nF.\\nF.\\nF.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:d> := \\{ b|<:d> := .*<:d> := |UNKNOWN|Assertion|Segmentation fault|terminate called")
endforeach()
# An update takes the streams of its own text, not those of another input
# of its step that names a constant: o9, which only i2's value names, is
# not written (the second build wrote o9 at steps 1 and 2, and emptied a
# file it was declared to).
add_multiline_repl_test(constant_solve-update_takes_no_stream_of_another_input
	"Execution step: 2[\r\n].*o1\\[2\\] *:= 0[\r\n]"
	STDIN "run 3 steps u[t] = i1[t] && o5[t]:tau = i2[t]:tau && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = {a}:sbf).\\nG(o9[t]:sbf = <:x>:sbf).\\nF.\\nF.\\nF.\\nF.\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[[0-9]+\\] *:=|UNKNOWN|Assertion|Segmentation fault|terminate called")

# A run's input with a local definition called with the run's constant is
# read at the run's value with its definition kept: at c = 0 the value
# p(c) is `0 != 0`, F, and gives 1; T gives 0. Read at the value from its
# main formula alone, the call `p(0)` had lost its rule and the step found
# no solution (the named values alone: no o1[0]).
add_multiline_repl_test(constant_solve-run_input_keeps_its_definitions_at_the_values
	"<:c> := 0[\r\n].*o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(x:sbf) := x != 0. p(<:c>:sbf).\\nT.\\nq\\nq\\n"
	FAIL_REGEX "no definition applies|o1\\[0\\] *:= 0|o1\\[1\\] *:= 1|rror|UNKNOWN|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf bv)
