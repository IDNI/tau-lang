#
# One value per uninterpreted constant, found by solving, not by a search
# (as Ohad suggested): `realizable` asks whether some value of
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

# A condition on a constant written beside the G says the same as one in a G of
# its own: a constant has one value. The run was refused as undecided.
function(constant_beside_always _name _spec _value)
	add_repl_test(constant_solve-condition_beside_always_${_name}
		"run 2 steps ${_spec}" "o1\\[1\\] := ${_value}[\r\n]"
		NO_TRACE FAIL_REGEX "UNKNOWN|refused|unsat" ${ARGN})
endfunction()
constant_beside_always(fixed "G(o1[t]:bv[2] = <:c>) && <:c> = {2}:bv[2]"
	"2" REQUIRES bv)
constant_beside_always(fixed_first "<:c> = {2}:bv[2] && G(o1[t]:bv[2] = <:c>)"
	"2" REQUIRES bv)
constant_beside_always(typed "G(o1[t]:bv[2] = <:c>:bv[2]) && <:c>:bv[2] = {2}:bv[2]"
	"2" REQUIRES bv)
constant_beside_always(not_zero "G(o1[t]:bv[2] = <:c>) && <:c> != {0}:bv[2]"
	"{ 1 }" REQUIRES bv)
constant_beside_always(not_zero_sbf "G(o1[t]:sbf = <:c>) && <:c>:sbf != 0"
	"1" REQUIRES sbf)
constant_beside_always(qlt "G(o1[t]:qlt > <:c>) && <:c> = {2}:qlt"
	"3" REQUIRES qlt)

# Two ways to meet the condition that read no value written in the text
# (a|b and a|c are computed from {a}, {b} and {c}): the least in the
# canonical order of sbf values (atoms a, b, c by name, a row of the truth
# table left out before it is taken in) is a|c, which leaves out a' b c'
# where a|b takes it in, in every session (the first build chose by the
# printed form, a|b fresh and a|c after {c}:sbf., and a later one refused
# the run).
foreach(_tag fresh c)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-values_the_text_does_not_fix_take_the_least_${_tag}
		"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\| c \\}:sbf[\r\n].*o\\[0\\] *:= a \\| c[\r\n]"
		STDIN "${_primer}run 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = {a}:sbf | {b}:sbf || <:c> = {a}:sbf | {c}:sbf)).\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|is unsat|Assertion|Segmentation fault|terminate called")
endforeach()
# A history entry keeps the texts of the command that stored it: a later
# command that prints the same entry, with its constants written the other
# way round, does not change the order of the constants a run of the entry
# takes their values in (a first: a = 0, b = 1).
add_multiline_repl_test(constant_solve-history_entry_keeps_its_first_text
	"steps %1[.].*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:b>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
	STDIN "n G(o1[t]:bv[2] = <:a>:bv[2] && o2[t]:bv[2] = <:b>:bv[2] && <:a> != <:b>).\\nn G(o2[t]:bv[2] = <:b>:bv[2] && o1[t]:bv[2] = <:a>:bv[2] && <:a> != <:b>).\\nrun 1 steps \\0451.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:b>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:a>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|Assertion|Segmentation fault|terminate called")
# Two ways of meeting the condition that read the same written values,
# each tying c and d to them the other way round: c, written first, takes
# the least value some d allows, a' b', and d then the least value left,
# a' b' too, in every session (the second build of the solved values gave
# c = a', d = b' in a fresh session and c = b', d = a' after {b}:sbf., and
# a later one refused the run).
set(_w2 "G(o1[t]:sbf = <:c>:sbf && o2[t]:sbf = <:d>:sbf && o3[t]:sbf = {a|b}:sbf && <:c> != 0 && <:d> != 0 && (<:c> & {a}:sbf | <:d> & {b}:sbf = 0 || <:c> & {b}:sbf | <:d> & {a}:sbf = 0))")
foreach(_tag fresh b)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{${_tag}}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-crossed_values_take_the_least_${_tag}
		"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a' b' \\}:sbf[\r\n].*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a' b' \\}:sbf[\r\n]"
		STDIN "${_primer}run 1 steps ${_w2}.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|is unsat|Assertion|Segmentation fault|terminate called")
endforeach()

# The least model: each constant in
# the order it first appears in the text takes the least value of its type
# that keeps the condition satisfiable; sbf and tau take their zero, else
# the least value in the canonical order of their values (below).
set(_least_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|Assertion|Segmentation fault|terminate called")
# 0 or 1 over sbf: 0 (the third review found this refused)
add_multiline_repl_test(constant_solve-least_sbf_zero_or_one
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o\\[0\\] *:= 0[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = 0 || <:c> = 1)).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[0\\] *:= 1")
# below or above 3 over bv[8]: 0
add_multiline_repl_test(constant_solve-least_bv_below_or_above
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o\\[0\\] *:= 0[\r\n]"
	STDIN "run 1 steps G(o[t]:bv[8] = <:x>:bv[8] && (<:x> < {3}:bv[8] || <:x> > {3}:bv[8])).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[0\\] *:= [1-9{]")
# above 3 over bv[8]: the least number, 4 (CONTROL: devel gives 4 too)
add_multiline_repl_test(constant_solve-control_least_bv_above
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 4 \\}:bv\\[8\\][\r\n].*o\\[0\\] *:= 4[\r\n]"
	STDIN "run 1 steps G(o[t]:bv[8] = <:x>:bv[8] && <:x> > {3}:bv[8]).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# below or above 2 over qlt: the simplest point, 0 (the solver's model gave
# 2 on devel and in the first round of the rule)
add_multiline_repl_test(constant_solve-least_qlt_below_or_above
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := (0|\\{ 0 \\}:qlt)[\r\n].*o\\[0\\] *:= 0[\r\n]"
	STDIN "run 1 steps G(o[t]:qlt = <:x>:qlt && (<:x> < {2}:qlt || <:x> > {2}:qlt)).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# The simplest rational of an interval: between 1/3 and 1/2 the least
# denominator is 5, and 2/5 its least numerator (devel and the first round:
# 5/12, the midpoint).
add_multiline_repl_test(constant_solve-least_qlt_simplest_of_an_interval
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 2/5 \\}:qlt[\r\n].*o\\[0\\] *:= 2/5[\r\n]"
	STDIN "run 1 steps G(o[t]:qlt = <:x>:qlt && <:x> > {1/3}:qlt && <:x> < {1/2}:qlt).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# The simplest rational of an interval whose ends share some 400 partial
# quotients of their continued fractions (neighbouring Fibonacci ratios): the
# next Fibonacci ratio. The descent that finds it had a depth cap of 256
# rounds, and an interval it did not reach was refused with "could not be
# listed", though the constant has a value there. CONTROL: the interval above
# stays as it is.
add_multiline_repl_test(constant_solve-least_qlt_simplest_of_a_deep_interval
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 460835978753503578226215883073872246385764472086797082873203188542544616448248343576/745648276861993189984204820755333242001144560869101973859680384188513887852280667477 \\}:qlt[\r\n].*o\\[0\\] *:= 460835978753503578226215883073872246385764472086797082873203188542544616448248343576/745648276861993189984204820755333242001144560869101973859680384188513887852280667477[\r\n]"
	STDIN "run 1 steps G(o[t]:qlt = <:x>:qlt && <:x> > {176023680645013966468226945392411250770384383304492191886725992896575345044216019675/284812298108489611757988937681460995615380088782304890986477195645969271404032323901}:qlt && <:x> < {284812298108489611757988937681460995615380088782304890986477195645969271404032323901/460835978753503578226215883073872246385764472086797082873203188542544616448248343576}:qlt).\\nq\\n"
	FAIL_REGEX "${_least_fail}|could not be listed|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# Lexicographic over qlt: c is written first and takes the simplest value
# some d allows, 6; d then takes the simplest value between 5 and 6, 11/2
# (devel and the first round: c = 7, d = 6).
add_multiline_repl_test(constant_solve-least_qlt_is_lexicographic
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 6 \\}:qlt[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 11/2 \\}:qlt[\r\n]"
	STDIN "run 1 steps G(o1[t]:qlt = <:c>:qlt && o2[t]:qlt = <:d>:qlt && <:c> > <:d> && <:d> > {5}:qlt).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# The order of the disjuncts decides nothing: q takes 0, the simplest value
# either disjunct allows, and s the one value left with it, {a} (devel and
# the first round took q = 1 when its disjunct came first; with q = 0
# first they took it too, so that case is a control).
foreach(_tag first control_second)
	if(_tag STREQUAL "first")
		set(_d "(<:q> = {1}:qlt && <:s> = 0) || (<:q> = {0}:qlt && <:s> = {a}:sbf)")
		set(_name "least_qlt_whatever_the_order_of_the_disjuncts_first")
	else()
		set(_d "(<:q> = {0}:qlt && <:s> = {a}:sbf) || (<:q> = {1}:qlt && <:s> = 0)")
		set(_name "control_least_qlt_whatever_the_order_of_the_disjuncts_second")
	endif()
	add_multiline_repl_test(constant_solve-${_name}
		"<:q>(:[a-z]+(\\[[0-9]+\\])?)? := (0|\\{ 0 \\}:qlt)[\r\n]+<:s>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}:sbf[\r\n]"
		STDIN "run 1 steps G(o1[t]:qlt = <:q>:qlt && o2[t]:sbf = <:s>:sbf && (${_d})).\\nq\\n"
		FAIL_REGEX "${_least_fail}|<:q>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}|<:q>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:q>(:[a-z]+(\\[[0-9]+\\])?)? := "
		REQUIRES sbf)
endforeach()
# The least number above 2^63, at 64 bits (CONTROL: the first round of the
# rule and devel give it too) and past what a 64-bit count holds, at 128
# bits, found bit by bit (CONTROL of devel, which gives it too; the first
# round of the rule refused it, "out of range").
add_multiline_repl_test(constant_solve-control_least_bv_above_two_to_the_63
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 9223372036854775809 \\}:bv\\[64\\][\r\n]"
	STDIN "run 1 steps G(o[t]:bv[64] = <:x>:bv[64] && <:x> > {9223372036854775808}:bv[64]).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
add_multiline_repl_test(constant_solve-control_least_bv_wider_than_64_bits
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 36893488147419103231 \\}:bv\\[128\\][\r\n]"
	STDIN "run 1 steps G(o[t]:bv[128] = <:x>:bv[128] && <:x> > {18446744073709551615}:bv[128] * {2}:bv[128]).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# The constants in the order they first appear in the text, not by name:
# the first written takes 0, the other the least value left, 1.
add_multiline_repl_test(constant_solve-least_in_the_order_of_the_text
	"<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:a>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
	STDIN "run 1 steps G(o1[t]:bv[2] = <:z>:bv[2] && o2[t]:bv[2] = <:a>:bv[2] && <:z> != <:a>).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:z>(:[a-z]+(\\[[0-9]+\\])?)? := \\{")
add_multiline_repl_test(constant_solve-least_in_the_order_of_the_text_swapped
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:z>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
	STDIN "run 1 steps G(o2[t]:bv[2] = <:a>:bv[2] && o1[t]:bv[2] = <:z>:bv[2] && <:z> != <:a>).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := \\{")
# sbf values have no order of their own: a value other than 0 that the
# condition does not force is the least in the canonical order of sbf
# values over the atoms of the condition (the first atom by name most
# significant, a row of the truth table left out before it is taken in),
# else over those atoms and one more, x1, the splitter of each row. These
# were refused (UNKNOWN), against the rule that a supported request gets a
# verdict. Strictly between 0 and 1, no atom is written: x1'.
add_multiline_repl_test(constant_solve-least_sbf_strictly_inside
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ x1' \\}:sbf[\r\n].*o\\[0\\] *:= x1'[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && <:c> != 0 && <:c> != 1).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# a or b: b, which leaves out the row a b' that a takes in
add_multiline_repl_test(constant_solve-least_sbf_one_of_two
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ b \\}:sbf[\r\n].*o\\[0\\] *:= b[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && (<:c> = {a}:sbf || <:c> = {b}:sbf)).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# Neither 0 nor a: a', the same in a fresh session and after the session
# met other names first (the order in which a session meets names is no
# order of the values).
foreach(_tag fresh met_names)
	set(_primer "")
	if(NOT _tag STREQUAL "fresh")
		set(_primer "{z}:sbf.\\n{b}:sbf.\\n{a}:sbf.\\n")
	endif()
	add_multiline_repl_test(constant_solve-least_sbf_other_than_0_and_a_${_tag}
		"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a' \\}:sbf[\r\n].*o\\[0\\] *:= a'[\r\n]"
		STDIN "${_primer}run 1 steps G(o[t]:sbf = <:c>:sbf && <:c> != 0 && <:c> != {a}:sbf).\\nq\\n"
		FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
endforeach()
# CONTROL: where the condition lets the constant be 0, it is 0.
add_multiline_repl_test(constant_solve-control_least_sbf_zero_when_allowed
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o\\[0\\] *:= 0[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && <:c> != {a}:sbf).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[0\\] *:= [^0]")
# A tau constant other than 0 is not refused either: its least value over
# no written tau constant is 1.
add_multiline_repl_test(constant_solve-least_tau_other_than_0
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := [^\r\n]+[\r\n].*o\\[0\\] *:= [^\r\n]+[\r\n]"
	STDIN "run 1 steps G(o[t]:tau = <:c>:tau && <:c> != 0).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := (0|F)[\r\n]|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# a value the condition forces is taken, though not 0 (CONTROL: devel takes
# it too)
add_multiline_repl_test(constant_solve-control_least_sbf_forced_value
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}:sbf[\r\n].*o\\[0\\] *:= a[\r\n]"
	STDIN "run 1 steps G(o[t]:sbf = <:c>:sbf && <:c> = {a}:sbf).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := ")
# Lexicographic: a takes 0 first, and b is then left values strictly
# between 0 and 1, the least of which is x1' (a = 1, b = 0 would run too).
add_multiline_repl_test(constant_solve-least_is_lexicographic
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:b>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ x1' \\}:sbf[\r\n]"
	STDIN "run 1 steps G(o1[t]:sbf = <:a>:sbf && o2[t]:sbf = <:b>:sbf && (<:a> != 0 || (<:b> != 0 && <:b> != 1))).\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:a>(:[a-z]+(\\[[0-9]+\\])?)? := [^0]")

# The update's constant is neither 0 nor one of seven atoms: 1 is allowed (it was
# refused, UNKNOWN, and the update stopped).
add_multiline_repl_test(constant_solve-many_atoms_update_is_made
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 1[\r\n].*o2\\[[0-9]\\] := 1[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:c>:sbf && <:c>:sbf != 0 && <:c> != {a}:sbf && <:c> != {b}:sbf && <:c> != {c}:sbf && <:c> != {d}:sbf && <:c> != {e}:sbf && <:c> != {f}:sbf && <:c> != {g}:sbf).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${_least_fail}|no update was performed|updated specification is unsat|could not be decided")

# It meets none of the seven, so its value needs all of their names: the last row
# of their truth table alone, a' b' c' d' e' f' g'. There is no cap on the atoms.
add_multiline_repl_test(constant_solve-value_that_needs_many_atoms
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a' b' c' d' e' f' g' \\}:sbf[\r\n].*o2\\[[0-9]\\] := a' b' c' d' e' f' g'[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = <:c>:sbf && <:c>:sbf != 0 && <:c> & {a}:sbf = 0 && <:c> & {b}:sbf = 0 && <:c> & {c}:sbf = 0 && <:c> & {d}:sbf = 0 && <:c> & {e}:sbf = 0 && <:c> & {f}:sbf = 0 && <:c> & {g}:sbf = 0).\\nF.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "${_least_fail}|no update was performed|updated specification is unsat|could not be decided")

# A constant an update brings takes its value from the update's own text as
# written: e is written first, so e takes 0 and d 1 (by name, or from the
# run's text, which holds neither, d would be first).
set(_upd "G(o2[t]:bv[2] = <:e>:bv[2] && o3[t]:bv[2] = <:d>:bv[2] && <:e> != <:d>)")
# printed in the order of the update's text, e first
set(_upd_vals "<:e>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]")
add_multiline_repl_test(constant_solve-update_constant_from_its_text
	"${_upd_vals}"
	STDIN "run 2 steps G(u[t] = i1[t]) && G(o1[t]:sbf = 0)\\n${_upd}.\\nF.\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:e>(:[a-z]+(\\[[0-9]+\\])?)? := \\{|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|Assertion|Segmentation fault|terminate called")
# The same for an update that takes effect a step after its input came:
# its text is kept for the run, not only for the step it was read at. Every
# statement starts at step 0: the time constraint covers the read of i1, and
# the always binds t, as in the cases above.
add_multiline_repl_test(constant_solve-later_update_constant_from_its_text
	"${_upd_vals}"
	STDIN "run 4 steps G([t > 0] -> u[t] = i1[t-1]) && G(o1[t]:sbf = 0)\\n${_upd}.\\nF.\\nF.\\nF.\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:e>(:[a-z]+(\\[[0-9]+\\])?)? := \\{|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:d>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|Assertion|Segmentation fault|terminate called")
# An update takes the streams of its own text, not those of another input
# of its step that names a constant: o9, which only i2's value names, is
# not written (a build of the second round wrote o9 at steps 1 and 2, and
# emptied a file it was declared to).
add_multiline_repl_test(constant_solve-update_takes_no_stream_of_another_input
	"Execution step: 2[\r\n].*o1\\[2\\] *:= 0[\r\n]"
	STDIN "run 3 steps G(u[t] = i1[t] && o5[t]:tau = i2[t]:tau) && G(o1[t]:sbf = 0)\\nG(o2[t]:sbf = {a}:sbf).\\nG(o9[t]:sbf = <:x>:sbf).\\nF.\\nF.\\nF.\\nF.\\nq\\n"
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
# run: the block is c != 0, and the run takes the least such value of the
# bitvector, 1, and writes it at every step (the named values alone refused
# the run at setup).
add_multiline_repl_test(constant_solve-run_takes_the_value_a_block_requires
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[8\\][\r\n].*o\\[0\\] *:= \\{ 1 \\}[\r\n].*o\\[1\\] *:= \\{ 1 \\}[\r\n].*o\\[2\\] *:= \\{ 1 \\}[\r\n]"
	STDIN "run 3 steps G(o[t]:bv[8] = <:c>:bv[8] && { <:c>:bv[8] != {0}:bv[8] }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[3-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES bv)
# The same block over sbf: c != 0, and the least such sbf value over no
# written atom is 1, which the run writes at every step (the least-model
# rule refused the run, and the named values alone refused it for the
# block).
add_multiline_repl_test(constant_solve-run_with_a_block_requiring_a_nonzero_sbf_value
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := (1|\\{ 1 \\}:sbf)[\r\n].*o\\[0\\] *:= 1[\r\n].*o\\[1\\] *:= 1[\r\n].*o\\[2\\] *:= 1[\r\n]"
	STDIN "run 3 steps G(o[t]:sbf = <:c>:sbf && { <:c>:sbf != 0 }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[3-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)
# A block with streams that is nonempty for every value of c places no
# condition on c: it is gone from the specification, and the run goes on
# with c's default, 0 (the named values alone refused the run).
add_multiline_repl_test(constant_solve-run_with_a_block_nonempty_for_every_value
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o\\[0\\] *:= 0[\r\n].*o\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G(o[t]:sbf = <:c>:sbf && { always (o2[t]:sbf = <:c>:sbf) }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o\\[[0-9]\\] *:= [^0]|o\\[[2-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf)
# A block with streams that is nonempty for some values of c only (here
# c = 0, over sbf, which has infinitely many values) places the condition
# the data game of the block gives, c = 0: the run takes that value and
# writes it at every step (the block was left, and the run refused).
add_multiline_repl_test(constant_solve-run_with_a_block_whose_condition_the_data_game_gives
	"o\\[0\\] *:= 0[\r\n].*o\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G(o[t]:sbf = <:c>:sbf && { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|o\\[[0-9]\\] *:= [^0]|o\\[[2-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf)
# The same block beside an output, `o1 & {...} != 0`, is left in the
# specification: no condition of the block alone is given. The run plays the
# game, as `realizable` decides it: the game reads the condition the block
# places on c, c = 0, as the condition of the classes of o1, the run takes
# c := 0, puts it into the block and plays (the run was refused while
# `realizable` answered T). Under `always`, o1 is never 0 (F).
set(_block_beside_output "o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0")
set(_block_beside_output_fail "block of the specification|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:c>(:[a-z]+(\\[[0-9]+\\])?)? := |o1\\[[2-9]\\] *:=|rror|UNKNOWN|unsat|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(constant_solve-run_with_a_block_beside_an_output_eventually
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] *:= [^\r\n]+[\r\n].*o1\\[1\\] *:= "
	STDIN "run 2 steps F(${_block_beside_output}).\\nq\\nq\\n"
	FAIL_REGEX "${_block_beside_output_fail}"
	REQUIRES ltlsynt sbf)
# Only c = 1 keeps the block nonempty (i1 & c' = 0 for every i1 asks
# c' = 0), so the value comes from the condition, not from a default.
add_multiline_repl_test(constant_solve-run_with_a_block_beside_an_output_takes_one
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := (\\{ )?1( \\})?[\r\n].*o1\\[0\\] *:= [^\r\n]+[\r\n].*o1\\[1\\] *:= "
	STDIN "run 2 steps F(o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf' = 0) }:tau != 0).\\nq\\nq\\n"
	FAIL_REGEX "${_block_beside_output_fail}|<:c>(:[a-z]+(\\[[0-9]+\\])?)? := (\\{ )?0"
	REQUIRES ltlsynt sbf)
add_multiline_repl_test(constant_solve-run_with_a_block_beside_an_output_always
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] *:= [^\r\n]+[\r\n].*o1\\[1\\] *:= "
	STDIN "run 2 steps G(${_block_beside_output}).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]\\] *:= F[\r\n]|${_block_beside_output_fail}"
	REQUIRES ltlsynt sbf)
# Control: beside <:c> != 0 no value of c keeps the block nonempty, and the
# run answers that the specification is unrealizable, with no step.
add_multiline_repl_test(constant_solve-run_with_a_block_beside_an_output_no_value_works
	"unrealizable"
	STDIN "run 2 steps G(${_block_beside_output} && <:c>:sbf != 0).\\nq\\nq\\n"
	FAIL_REGEX "block of the specification|o1\\[[0-9]\\] *:=|UNKNOWN|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf)
# An update takes the order of its values from its own input, not from
# another input of its step that names the same constants in the other
# order (review 4: d first, from i2, and so d = 0, e = 1), nor from one that
# names only d. e is written first in the update: e takes 0, d 1, and they
# print in that order.
foreach(_case "both@G(o9[t]:bv[2] = <:d>:bv[2] && o8[t]:bv[2] = <:e>:bv[2] && <:e> != <:d>)" "d_only@G(o9[t]:bv[2] = <:d>:bv[2])")
	string(REPLACE "@" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _other)
	add_multiline_repl_test(constant_solve-update_takes_its_order_from_its_own_input_${_name}
		"<:e>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:d>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
		STDIN "run 3 steps G(u[t] = i1[t] && o5[t]:tau = i2[t]:tau) && G(o1[t]:sbf = 0)\\n${_upd}.\\n${_other}.\\nF.\\nF.\\nF.\\nF.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:d>(:[a-z]+(\\[[0-9]+\\])?)? := 0|<:e>(:[a-z]+(\\[[0-9]+\\])?)? := \\{|UNKNOWN|Assertion|Segmentation fault|terminate called")
endforeach()
# A run's input with a local definition called with the run's constant is
# read at the run's value with its definition kept: at c = 0 the value
# p(c) is `0 != 0`, F, and gives 1; T gives 0. Read at the value from its
# main formula alone, the call `p(0)` had lost its rule and the step found
# no solution (no o1[0]).
add_multiline_repl_test(constant_solve-run_input_keeps_its_definitions_at_the_values
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "run 2 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(x:sbf) := x != 0. p(<:c>:sbf).\\nT.\\nq\\nq\\n"
	FAIL_REGEX "no definition applies|o1\\[0\\] *:= 0|o1\\[1\\] *:= 1|rror|UNKNOWN|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf bv)

# The design's cases 4 and 5 and the modular runs: decided by the class
# conditions of the data game.
set(_v1 "o1[t]:bv[32]")
# 4. Only x = 3 wins: 1 < o1 < x at some step and o1 >= x at another, with
#    o1 < 4 always.
set(_only3 "G(${_v1} < {4}:bv[32]) && F(i2[t]:bv[1] = o2[t]:bv[1] && ${_v1} < <:x>:bv[32] && ${_v1} > {1}:bv[32]) && F(${_v1} >= <:x>:bv[32])")
add_repl_test(constant_solve-only_one_value_wins
	"realizable ${_only3}" "%1: T\n" NO_TRACE REQUIRES ltlsynt bv)
add_multiline_repl_test(constant_solve-run_takes_the_one_winning_value
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 3 \\}:bv\\[32\\][\r\n]"
	STDIN "run 2 steps ${_only3}.\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|not executable|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt bv)
# The data game gives the condition x = 3. The strategy of the abstraction,
# tried for a condition too, could not be checked against the data: that
# check is no message beside the game's answer, neither the UNKNOWN of the
# refinement nor the refusal that names the strategy.
add_multiline_repl_test(constant_solve-run_keeps_the_abstraction_check_out_of_the_game_answer
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 3 \\}:bv\\[32\\][\r\n].*o1\\[0\\] := 3[\r\n]"
	STDIN "run 2 steps ${_only3}.\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|could not be checked against the data|UNKNOWN|not executable|Assertion|Segmentation fault|terminate called"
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
		"<:x>[:a-z]*\\[?[0-9]*\\]? := \\{ b \\}:sbf[\r\n].*<:x2>[:a-z]*\\[?[0-9]*\\]? := 0[\r\n].*<:x3>[:a-z]*\\[?[0-9]*\\]? := 0[\r\n].*<:x4>[:a-z]*\\[?[0-9]*\\]? := 0[\r\n].*<:x5>[:a-z]*\\[?[0-9]*\\]? := 0[\r\n].*%5: T[\r\n]"
		STDIN "${_primer}set ltl-propositions atoms\\nrealizable ${_five}.\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%5: F|UNKNOWN|Assertion|Segmentation fault|terminate called"
		REQUIRES ltlsynt sbf bv)
endforeach()

# 6. A constant read by a comparison over a modular type (bv[2], bv[8]):
#    its bits are conditions of the code game, so the run takes its value
#    from the condition the game is won for. o1 > x always and o1 = 1 (5)
#    once: over bv[2] only x = 0 wins, over bv[8] any x below 5, of which
#    the run takes the least, 0 (choose_constant_values); no output is
#    then 0.
foreach(_w 2 8)
	if(_w EQUAL 2)
		set(_goal "{1}:bv[2]")
	else()
		set(_goal "{5}:bv[8]")
	endif()
	add_multiline_repl_test(constant_solve-run_takes_the_modular_value_bv${_w}
		"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n].*o1\\[0\\] := ([1-9][0-9]*|\\{ 1 \\})[\r\n].*o1\\[1\\] := ([1-9][0-9]*|\\{ 1 \\})[\r\n]"
		STDIN "run 2 steps G(o1[t]:bv[${_w}] > <:x>:bv[${_w}]) && F(o1[t]:bv[${_w}] = ${_goal}).\\nq\\nq\\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := |o1\\[[01]\\] := 0[\r\n]|UNKNOWN|not executable|Assertion|Segmentation fault|terminate called"
		REQUIRES ltlsynt bv)
endforeach()
# CONTROL: a constant of a modular type wider than 8 bits is not read bit by
# bit. The formula regions leave the game undecided, and the abstraction's
# strategy, played against the data, decides it (run_wide_modular_constants
# below). The case pins the answer only: bit conditions over bv[16] gave T
# too, in some 60 s, and no time limit is tested.
add_repl_test(constant_solve-control_wide_modular_constant
	"realizable G(o1[t]:bv[16] > <:x>:bv[16]) && G(o2[t]:bv[16] < <:y>:bv[16]) && F(o1[t]:bv[16] = {5}:bv[16]) && F(o2[t]:bv[16] = {300}:bv[16])"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt bv)
# A history reference: the texts its entry came from come first, then the
# command as typed (a reference inside a formula is expanded to the printed
# entry, whose order follows the session). Here a, written first in the
# entry, takes 0 and z takes 1, although the command writes z before the
# reference. (This test pins that rule.)
add_multiline_repl_test(constant_solve-least_history_entry_texts_come_first
	"<:a>(:[a-z]+(\\[[0-9]+\\])?)? := 0[\r\n]+<:z>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 1 \\}:bv\\[2\\][\r\n]"
	STDIN "n G(o2[t]:bv[2] = <:a>:bv[2] && <:z>:bv[2] != <:a>).\\nrun 1 steps G(o1[t]:bv[2] = <:z>:bv[2]) && \\0451.\\nq\\nq\\n"
	FAIL_REGEX "${_least_fail}|<:z>(:[a-z]+(\\[[0-9]+\\])?)? := 0")

# A game with a dense order (o1 over qlt, its relations in the BDD) beside a
# condition on a constant: the step's quantifier read the condition's
# variable as a relation past the last one, and the class branch's
# 21d224109 crashed (segmentation fault); the named values alone answer.
set(_qc "G(o1[t]:qlt > {1}:qlt) && G(o2[t]:sbf = <:x>:sbf) && F(o2[t]:sbf = {a}:sbf)")
add_repl_test(constant_solve-order_stream_beside_a_constant_condition
	"realizable ${_qc}" "<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}:sbf[\r\n].*%1: T[\r\n]"
	FAIL_REGEX "%1: F|UNKNOWN|Assertion|Segmentation fault|terminate called"
	NO_TRACE REQUIRES ltlsynt sbf qlt)
add_multiline_repl_test(constant_solve-run_order_stream_beside_a_constant_condition
	"<:x>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ a \\}:sbf[\r\n].*o1\\[1\\] *:= [^\r\n]+[\r\n]"
	STDIN "run 2 steps ${_qc}.\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|<:x>(:[a-z]+(\\[[0-9]+\\])?)? := .*<:x>(:[a-z]+(\\[[0-9]+\\])?)? := |UNKNOWN|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt sbf qlt)
# CONTROL: two bv[8] constants, or one read by several streams, are more
# bits than the code game takes (max_constant_bits in all, one stream). The
# formula regions leave the game undecided, and the abstraction's strategy,
# played against the data, decides it (with the bits, 30 to 90 s; the answer
# is pinned, not the time).
add_repl_test(constant_solve-control_two_byte_constants
	"realizable G(o1[t]:bv[8] = <:x>:bv[8]) && G(o2[t]:bv[8] = <:y>:bv[8]) && F(o1[t]:bv[8] = o2[t]:bv[8] + {1}:bv[8])"
	"%1: T\n" NO_TRACE REQUIRES ltlsynt bv)
# A run takes its values from the condition realizable decided T on. For
# control_two_byte_constants, control_wide_modular_constant and the shape
# with an input below, the data game over formula regions leaves the game
# undecided: a region keeps a bitvector quantifier beside a constant that
# the normalizer does not eliminate. realizable then plays the abstraction's
# strategy against the data, and the run takes the least values that
# strategy wins for, in the order of the text: x = 0 and y + 1 = x make y
# the all-ones value, printed 1 (o2 is 255); x = 0 and 300 < y give
# y = 301; x = 0, x = y + 1 and 3 < y give the all-ones y again.
set(_cs_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|not executable|Assertion|Segmentation fault|terminate called")
add_multiline_repl_test(constant_solve-run_two_byte_constants
	"<:x>:bv\\[8\\] := 0[\r\n]+<:y>:bv\\[8\\] := 1[\r\n].*o1\\[0\\] := 0[\r\n]+o2\\[0\\] := 255[\r\n].*o1\\[1\\] := 0[\r\n]+o2\\[1\\] := 255[\r\n]"
	STDIN "run 2 steps G(o1[t]:bv[8] = <:x>:bv[8]) && G(o2[t]:bv[8] = <:y>:bv[8]) && F(o1[t]:bv[8] = o2[t]:bv[8] + {1}:bv[8]).\\nq\\nq\\n"
	FAIL_REGEX "${_cs_fail}" REQUIRES ltlsynt bv)
add_multiline_repl_test(constant_solve-run_wide_modular_constants
	"<:x>:bv\\[16\\] := 0[\r\n]+<:y>:bv\\[16\\] := \\{ 301 \\}:bv\\[16\\][\r\n].*o1\\[0\\] := 5[\r\n]+o2\\[0\\] := 300[\r\n].*o1\\[1\\] := ([1-9][0-9]*|\\{ 1 \\})[\r\n]+o2\\[1\\] := (300|[12]?[0-9]?[0-9]|\\{ 1 \\})[\r\n]"
	STDIN "run 2 steps G(o1[t]:bv[16] > <:x>:bv[16]) && G(o2[t]:bv[16] < <:y>:bv[16]) && F(o1[t]:bv[16] = {5}:bv[16]) && F(o2[t]:bv[16] = {300}:bv[16]).\\nq\\nq\\n"
	FAIL_REGEX "${_cs_fail}" REQUIRES ltlsynt bv)
set(_cs_input "G(o1[t]:bv[8] = <:x>:bv[8] && o2[t]:bv[8] = i1[t]:bv[8]) && F(o1[t]:bv[8] = <:y>:bv[8] + {1}:bv[8]) && G(<:y>:bv[8] > {3}:bv[8])")
add_repl_test(constant_solve-control_constants_beside_an_input
	"realizable ${_cs_input}" "%1: T\n" NO_TRACE REQUIRES ltlsynt bv)
add_multiline_repl_test(constant_solve-run_constants_beside_an_input
	"<:x>:bv\\[8\\] := 0[\r\n]+<:y>:bv\\[8\\] := 1[\r\n].*o1\\[0\\] := 0[\r\n]+o2\\[0\\] := 5[\r\n].*o1\\[1\\] := 0[\r\n]+o2\\[1\\] := 6[\r\n]"
	STDIN "run 2 steps ${_cs_input}.\\n{5}:bv[8]\\n{6}:bv[8]\\nq\\nq\\n"
	FAIL_REGEX "${_cs_fail}" REQUIRES ltlsynt bv)
# An input that reaches a constant of the run only through a definition of
# the session is read with the definition's body at the run's value. Read
# free, p(1) became `1 = c` only after the run's values were put in the
# input, and was read as T (o1[0] := 0); later it was refused. At c = 0,
# p(1) is F and gives 1, and p(0) is T and gives 0.
add_multiline_repl_test(constant_solve-run_input_reaching_the_constant_through_a_session_definition
	"o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "p(x:sbf) := x = <:c>:sbf.\\nrun 2 steps G(o2[t]:sbf = <:c>:sbf && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(1:sbf).\\np(0:sbf).\\nq\\nq\\n"
	FAIL_REGEX "refused|o1\\[0\\] *:= 0|Assertion|Segmentation fault|terminate called")

# The same for an input that names the constant too: p(1) && c = c is F at
# c = 0, and it was read as T (o1[0] := 0 on 80333cd41), later refused.
add_multiline_repl_test(constant_solve-run_input_naming_the_constant_and_reaching_it_through_a_session_definition
	"o1\\[0\\] *:= 1[\r\n]"
	STDIN "p(x:sbf) := x = <:c>:sbf.\\nrun 1 steps G(o2[t]:sbf = <:c>:sbf && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(1:sbf) && <:c>:sbf = <:c>:sbf.\\nq\\nq\\n"
	FAIL_REGEX "refused|o1\\[0\\] *:= 0|Assertion|Segmentation fault|terminate called")

# A `{ }` block inside an input that reads a constant of the run is decided
# at the run's value, also below a stream of the input (it was refused): the
# input reads as if the value were written in place. At c = {a} the block
# keeps its formula with {a} in it; at c = 0 it is 1.
set(_block_input "always (o7[t]:tau = { always (o9[t]:sbf & <:c>:sbf = 0) }:tau)")
set(_block_a "always o7\\[t\\]:tau = \\{ always \\{ a \\}:sbf o9\\[t\\]:sbf = 0 \\}:tau")
set(_block_one "always o7\\[t\\]:tau(' = 0| = 1)")
add_multiline_repl_test(constant_solve-run_input_block_below_a_stream_reads_the_value_a
	"o2\\[0\\] *:= ${_block_a}[\r\n]"
	STDIN "run 1 steps always (o1[t]:sbf = <:c>:sbf && <:c>:sbf = {a}:sbf && o2[t]:tau = i1[t]:tau).\\n${_block_input}.\\nq\\nq\\n"
	FAIL_REGEX "refused|rror|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)
add_multiline_repl_test(constant_solve-run_input_block_below_a_stream_reads_the_value_zero
	"o2\\[0\\] *:= ${_block_one}[\r\n]"
	STDIN "run 1 steps always (o1[t]:sbf = <:c>:sbf && <:c>:sbf = 0:sbf && o2[t]:tau = i1[t]:tau).\\n${_block_input}.\\nq\\nq\\n"
	FAIL_REGEX "refused|rror|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)

# A constant that no part of the specification reads any more (its only
# mention folds away) still has its value, its type's default, and an input
# that names it reads it there: `<:c> = 0` is T and gives o2 = T. The input
# was refused, since the run chose no value for it.
add_multiline_repl_test(constant_solve-run_constant_folded_away_has_its_default
	"<:c>(:sbf)? := 0[\r\n].*o2\\[0\\] *:= T[\r\n]"
	STDIN "run 1 steps always (o2[t]:tau = i1[t]:tau && (o1[t]:sbf = <:c>:sbf || o1[t]:sbf != <:c>:sbf)).\\n<:c>:sbf = 0.\\nq\\nq\\n"
	FAIL_REGEX "refused|rror|Assertion|Segmentation fault|terminate called"
	REQUIRES sbf)

# Control: an input that calls a definition of the session reading no
# constant of the run is read as before: p(1) is F and gives 1, p(0) is T
# and gives 0.
add_multiline_repl_test(constant_solve-control_run_input_calling_a_session_definition_without_the_constant
	"o1\\[0\\] *:= 1[\r\n].*o1\\[1\\] *:= 0[\r\n]"
	STDIN "p(x:sbf) := x = 0.\\nrun 2 steps G(o2[t]:sbf = <:c>:sbf && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(1:sbf).\\np(0:sbf).\\nq\\nq\\n"
	FAIL_REGEX "refused|Assertion|Segmentation fault|terminate called")

# A part of a full-LTL specification that reads a constant and no stream,
# and that the normalizer leaves as a quantifier over it, has one value for
# the whole play, as a comparison of constants has: the skeleton holds it
# as a rigid proposition. Here the system chooses a square for c (0 is one), so T.
add_repl_test(constant_solve-quantifier_over_a_constant_is_a_rigid_proposition
	"realizable G F(o1[t]:bv[8] = 0) && (ex x:bv[8] (x * x = <:c>:bv[8]))"
	"%1: T\n"
	FAIL_REGEX "%1: F|rror|not decided yet|no rule decides|could not be decided|UNKNOWN|Assertion|Segmentation fault|terminate called"
	NO_TRACE REQUIRES ltlsynt bv)
# The same part without the constant is closed: the decision of its type
# answers where the normalizer leaves it. No square is 2 modulo 256, so F.
add_repl_test(constant_solve-closed_quantifier_beside_a_temporal_part_is_decided
	"realizable G F(o1[t]:bv[8] = 0) && (ex x:bv[8] (x * x = {2}:bv[8]))"
	"%1: F\n"
	FAIL_REGEX "%1: T|rror|not decided yet|no rule decides|could not be decided|UNKNOWN|Assertion|Segmentation fault|terminate called"
	NO_TRACE REQUIRES ltlsynt bv)
# CONTROL: a comparison of the constant alone was a rigid proposition
# before and keeps its answer.
add_repl_test(constant_solve-control_comparison_of_a_constant_beside_a_temporal_part
	"realizable G F(o1[t]:bv[8] = 0) && <:c>:bv[8] = {3}:bv[8]"
	"%1: T\n"
	FAIL_REGEX "%1: F|rror|could not be decided|UNKNOWN|Assertion|Segmentation fault|terminate called"
	NO_TRACE REQUIRES ltlsynt bv)

# A condition on a constant written beside the always statement, as the
# normal form keeps it: `(always A) && <:c> = {2}`. The step formula of that
# clause kept the always inside, its condition on c was one no elimination
# decides, and a run realizable answers T for was refused (UNKNOWN).
set(_undecided "UNKNOWN|rror|could not be decided|Assertion|Segmentation fault|terminate called")
add_repl_test(constant_solve-condition_beside_always_runs
	"run 2 steps (always o1[t]:bv[2] = <:c>:bv[2]) && <:c>:bv[2] = {2}:bv[2]"
	"o1\\[0\\] := 2.*o1\\[1\\] := 2" FAIL_REGEX "${_undecided}" REQUIRES bv)
# the least value that meets the condition, whatever the input
add_raw_repl_test(constant_solve-condition_beside_always_with_an_input
	"printf 'run 2 steps (always (i1[t]:bv[1] = 1 -> o1[t]:bv[2] = <:c>:bv[2])) && <:c>:bv[2] > {1}:bv[2]\\n1\\n1\\n' | ${TAU_RUN}"
	"<:c>:bv\\[2\\] := { 2 }.*o1\\[0\\] := 2.*o1\\[1\\] := 2"
	FAIL_REGEX "${_undecided}" REQUIRES bv)
# a type with no order of its values: some value other than 0
add_repl_test(constant_solve-condition_beside_always_sbf
	"run 2 steps (always o1[t]:sbf = <:c>:sbf) && <:c>:sbf != 0"
	"o1\\[0\\] := .*o1\\[1\\] := " FAIL_REGEX "${_undecided}|o1\\[[01]\\] := 0" REQUIRES sbf)
# beside a fixed step it ran, after the same UNKNOWN lines
add_repl_test(constant_solve-condition_beside_always_and_a_fixed_step
	"run 2 steps (always o1[t]:bv[2] = <:c>:bv[2]) && o2[1]:bv[1] = 1 && <:c>:bv[2] = {2}:bv[2]"
	"o1\\[0\\] := 2.*o1\\[1\\] := 2" FAIL_REGEX "${_undecided}" REQUIRES bv)
# In an update it ended the running program, whose streams the update does
# not name. The program goes on, and o2 takes the constant's value.
add_raw_repl_test(constant_solve-condition_beside_always_in_an_update
	"printf 'run 3 steps (always u[t]:tau = i0[t]:tau) && (always o1[t]:bv[2] = {3}:bv[2])\\n(always o2[t]:bv[2] = <:d>:bv[2]) && <:d>:bv[2] > {1}:bv[2]\\nF\\nF\\n' | ${TAU_RUN}"
	"o1\\[2\\] := 3.*o2\\[2\\] := 2"
	FAIL_REGEX "${_undecided}" REQUIRES bv tau)
# CONTROL: no value of c meets both.
add_repl_test(constant_solve-control_condition_beside_always_contradicts
	"realizable (always (o1[t]:bv[2] = <:c>:bv[2] && o1[t]:bv[2] != {2}:bv[2])) && <:c>:bv[2] = {2}:bv[2]"
	"%1: F\n" FAIL_REGEX "%1: T|${_undecided}" NO_TRACE REQUIRES bv)
