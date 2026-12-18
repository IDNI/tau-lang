#
# A safety formula, whose only temporal operators are un-nested always, is
# decided by the Tau fixpoints, a shortcut taken before the game. When the
# fixpoints give no verdict, the game decides the formula, as it decides
# every formula the shortcut does not take. The decision used to end with
# the UNKNOWN of the fixpoints, and the game was never tried.
#
# The fixpoints give no verdict on a `:tau` block that reads an
# uninterpreted constant together with a stream, nonempty for <:c> = 0
# only: no decision computes the condition such a block places on its
# constant yet, so the implication the fixpoints test stays undecided. The
# game cannot compute that condition either and closes with its own UNKNOWN
# for now. Once the condition is computed, the verdicts take its place:
# each case accepts the right verdict or the closing line of the game, and
# fails on the wrong verdict.
#

include(add_repl_test)

set(_fall_through_block "{ always (i1[t]:sbf & <:c>:sbf = 0) }:tau")
set(_fall_through_fail
	"Tau contradicts itself|ssertion|terminate called|Segmentation|Aborted")

# T: <:c> = 0 makes the block nonempty, and o1 takes the block.
add_repl_test(safety_fixpoints_fall_through-undecided_block_tries_the_game
	"realizable always (o1[t]:tau != 0 && o1[t]:tau <= ${_fall_through_block})"
	"%1: T[\r\n]|unrealizable only because a feasibility check gave no answer"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: F|${_fall_through_fail}" REQUIRES ltlsynt sbf)
# F whatever the block: o2 cannot equal i2 and differ from i3 when the
# environment makes them equal.
add_repl_test(safety_fixpoints_fall_through-undecided_block_beside_a_loss_tries_the_game
	"realizable always (o1[t]:tau != 0 && o1[t]:tau <= ${_fall_through_block}) && always (o2[t]:bv[1] = i2[t]:bv[1] && o2[t]:bv[1] != i3[t]:bv[1])"
	"%1: F[\r\n]|unrealizable only because a feasibility check gave no answer"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: T|${_fall_through_fail}" REQUIRES ltlsynt sbf bv)
# Control: a safety formula the fixpoints decide keeps their verdict.
add_repl_test(safety_fixpoints_fall_through-decided_formula_keeps_its_verdict
	"realizable always (o1[t]:bv[2] = i1[t]:bv[2] + 1)"
	"%1: T[\r\n]"
	FLAGS -c false NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN|${_fall_through_fail}" REQUIRES bv)
