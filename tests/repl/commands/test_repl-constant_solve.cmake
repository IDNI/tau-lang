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
