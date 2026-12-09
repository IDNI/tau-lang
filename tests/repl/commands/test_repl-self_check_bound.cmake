include(add_repl_test)
include(tau_repl_pack)
include(gr1_specs)
gr1_arbiter(_arb7 7)
gr1_arbiter(_arb3 3)
# the ltlsynt route: 7 clients need no data game for the verdict; the game
# the check would build has 2,249 states
add_repl_test(self_check_bound-skips_a_large_game "realizable ${_arb7}"
	"self_check_skipped: +1.*%[0-9]+: T"
	FLAGS --gr1-route off --ltl-self-check-max-game-states 1000 REQUIRES ltlsynt bv)
add_repl_test(self_check_bound-unlimited_still_checks "realizable ${_arb3}"
	"self-check:.*%[0-9]+: T"
	FLAGS --gr1-route off --ltl-self-check-max-game-states 0 FAIL_REGEX "self_check_skipped" REQUIRES ltlsynt bv)
