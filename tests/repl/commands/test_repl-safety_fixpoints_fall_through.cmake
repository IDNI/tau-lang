#
# A safety formula, whose only temporal operators are un-nested always, is
# decided by the Tau fixpoints, a shortcut taken before the game. When the
# fixpoints give no verdict, the game decides the formula, as it decides
# every formula the shortcut does not take. The decision used to end with
# the UNKNOWN of the fixpoints, and the game was never tried.
#
# The fixpoints give no verdict on a `:tau` block that reads an
# uninterpreted constant together with a stream, nonempty for <:c> = 0
# only: the implication the fixpoints test stays undecided. The game reads
# the condition the block places on the constant as the condition of the
# classes of o1 and gives the verdict; each case fails on the wrong verdict
# and on any UNKNOWN. The self-check of the T runs the program `run` plays
# with <:c> := 0 put into the block.
#

include(add_repl_test)

set(_fall_through_block "{ always (i1[t]:sbf & <:c>:sbf = 0) }:tau")
set(_fall_through_fail
	"Tau contradicts itself|ssertion|terminate called|Segmentation|Aborted")

# T: <:c> = 0 makes the block nonempty, and o1 takes the block.
add_repl_test(safety_fixpoints_fall_through-undecided_block_tries_the_game
	"realizable always (o1[t]:tau != 0 && o1[t]:tau <= ${_fall_through_block})"
	"%1: T[\r\n]"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|self-check did not run|${_fall_through_fail}" REQUIRES ltlsynt sbf)
# F whatever the block: o2 cannot equal i2 and differ from i3 when the
# environment makes them equal.
add_repl_test(safety_fixpoints_fall_through-undecided_block_beside_a_loss_tries_the_game
	"realizable always (o1[t]:tau != 0 && o1[t]:tau <= ${_fall_through_block}) && always (o2[t]:bv[1] = i2[t]:bv[1] && o2[t]:bv[1] != i3[t]:bv[1])"
	"%1: F[\r\n]"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: T|UNKNOWN|${_fall_through_fail}" REQUIRES ltlsynt sbf bv)
# Control: a safety formula the fixpoints decide keeps their verdict.
add_repl_test(safety_fixpoints_fall_through-decided_formula_keeps_its_verdict
	"realizable always (o1[t]:bv[2] = i1[t]:bv[2] + 1)"
	"%1: T[\r\n]"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|${_fall_through_fail}" REQUIRES bv)
