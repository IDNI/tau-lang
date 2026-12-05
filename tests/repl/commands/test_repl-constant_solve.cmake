#
# One value per uninterpreted constant, found by solving, not by a search
# (the owner's design, 3 December): `realizable` asks whether some value of
# the constants wins the game, and a run takes the values the solver gives
# for the condition the game is won for, once, before its first step.
#
# The cases are the first three of the design's five realizable
# regressions. The other two (a bitvector constant only one value of which
# wins, and the same beside four more outputs) answer UNKNOWN here, as on
# devel: the data game's class codes do not yet carry the condition on the
# constant that a class needs. Each case matches the numbered answer at the
# end of its line. All three are controls: devel, which held the constant
# in a hidden stream, gives the same answers; they pin that the named
# value keeps them.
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

# The block-condition branch on named values: a `{ }` block that reads a
# constant is the condition it places on the constant, and the run chooses
# the constant's value from it with the rest (block_left_reading_constant
# refuses only a block that is left in the specification).
# sat: the block is c != 0, which contradicts c = 0 (the named values alone
# folded the block with c free and answered T).
add_repl_test(constant_solve-block_condition_meets_the_constant
	"sat <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|UNKNOWN|rror|Assert|Abort" REQUIRES sbf)
# run: the run takes a value of c other than 0 and writes it at every step
# (the named values alone refused the run at setup).
add_multiline_repl_test(constant_solve-run_takes_the_value_a_block_requires
	"<:c> := [^\r\n]+[\r\n].*o\\[0\\] *:= [^\r\n]+[\r\n].*o\\[1\\] *:= [^\r\n]+[\r\n].*o\\[2\\] *:= [^\r\n]+[\r\n]"
	STDIN "run 3 steps G(o[t]:sbf = <:c>:sbf && { <:c>:sbf != 0 }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c> := 0[\r\n]|o\\[[0-9]\\] *:= 0[\r\n]|o\\[[3-9]\\] *:=|<:c> := .*<:c> := |rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)
# A block with streams that is nonempty for every value of c places no
# condition on c: it is gone from the specification, and the run goes on
# with c's default, 0 (the named values alone refused the run).
add_multiline_repl_test(constant_solve-run_with_a_block_nonempty_for_every_value
	"<:c> := 0[\r\n].*o\\[0\\] *:= 0[\r\n].*o\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G(o[t]:sbf = <:c>:sbf && { always (o2[t]:sbf = <:c>:sbf) }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c> := .*<:c> := |o\\[[0-9]\\] *:= [^0]|o\\[[2-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf)
# CONTROL (the named values alone refuse it too): a block with streams that
# is nonempty for some values of c only (here c = 0) has no condition yet;
# it is left in the specification, and a run would choose c without it, so
# the run is refused (or the decision is UNKNOWN), never run with a value.
add_multiline_repl_test(constant_solve-control_run_refuses_a_block_whose_condition_is_not_given
	"block of the specification reads an uninterpreted constant|UNKNOWN"
	STDIN "run 2 steps G(o[t]:sbf = <:c>:sbf && { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0).\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "<:c> := |o\\[[0-9]\\] *:= |Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf)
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
