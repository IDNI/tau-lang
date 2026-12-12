include(add_repl_test)
include(tau_repl_pack)
include(gr1_specs)

add_repl_test(gr1-route_option "set gr1-route native. get gr1-route" "native")
add_repl_test(gr1-implication_option "set gr1-implication strict. get gr1-implication" "strict")
add_repl_test(gr1-route_option_refuses_a_word "set gr1-route maybe" "gr1-route" NO_FAIL_REGEX)

# the native route: a verdict line of its own, and no ltlsynt
gr1_arbiter(_arb3 3)
set(_no_spot "\\[ltl_aba\\]|ltlsynt_calls")
add_repl_test(gr1-recurrence_without_assumption
	"realizable (G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F (o1[t]:bv[1] = 1)))"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
add_repl_test(gr1-arbiter3 "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
# the monitor of F reads only the past: the system predicts no input
add_repl_test(gr1-lookback_two "realizable G (F (i1[t]:bv[1] <= i1[t-2]:bv[1]))"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native FAIL_REGEX "${_no_spot}" REQUIRES bv)
add_repl_test(gr1-route_off_keeps_spot "realizable ${_arb3}"
	"\\[ltl_aba\\] REALIZABLE" FLAGS --gr1-route off FAIL_REGEX "\\[gr1\\]" REQUIRES ltlsynt bv)

# A -> G
add_repl_test(gr1-section_2_4_sample
	"realizable ((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native REQUIRES bv)
# the system must not start _gh at 0
add_repl_test(gr1-environment_safety_monitor_is_pinned
	"realizable (G (i1[t]:bv[1] = 0)) -> ((G (F (o1[t]:bv[1] = 1))) && (G (o1[t]:bv[1] = 0)))"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" FLAGS --gr1-route native REQUIRES bv)
# the always part reads no past, so it holds at step 0
add_repl_test(gr1-always_part_keeps_its_start
	"realizable (G (F (i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = i1[t]:bv[1] && o1[0]:bv[1] = 0)) && (G (F (o2[t]:bv[1] = 1))))"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" FLAGS --gr1-route native REQUIRES bv)
# the two meanings differ: the environment's safety starts at step 1, the
# system's at 0, where the environment can break it
set(_meanings "realizable (G (i1[t]:bv[1] != o1[t]:bv[1] && i1[t-1]:bv[1] = i1[t-1]:bv[1])) -> (G (i1[t]:bv[1] = 0))")
add_repl_test(gr1-plain_implication "${_meanings}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native REQUIRES bv)
add_repl_test(gr1-strict_implication "${_meanings}"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" FLAGS --gr1-route native --gr1-implication strict REQUIRES bv)
# two Streett pairs are not GR(1)
add_repl_test(gr1-two_streett_pairs_keep_spot
	"realizable ((G (F (i1[t]:bv[1] = 1))) -> (G (F (o1[t]:bv[1] = 1)))) && ((G (F (i2[t]:bv[1] = 1))) -> (G (F (o2[t]:bv[1] = 1))))"
	"\\[ltl_aba\\] REALIZABLE" FLAGS --gr1-route auto FAIL_REGEX "\\[gr1\\]" REQUIRES ltlsynt bv)

# the sat route, the default auto, and the fallback
add_repl_test(gr1-sat_section_2_4_sample
	"sat ((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FAIL_REGEX "${_no_spot}" REQUIRES bv)
add_repl_test(gr1-auto_is_the_default "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FAIL_REGEX "ltlsynt_calls" REQUIRES bv)
# A budget of one backward step makes the fixpoints give up under auto,
# which falls back to ltlsynt; native has no step budget.
add_repl_test(gr1-auto_falls_back_past_its_steps "realizable ${_arb3}"
	"\\[ltl_aba\\] REALIZABLE" FLAGS --gr1-auto-max-steps 1 REQUIRES ltlsynt bv)
add_repl_test(gr1-native_has_no_step_budget "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" FLAGS --gr1-route native --gr1-auto-max-steps 1
	FAIL_REGEX "ltlsynt_calls" REQUIRES bv)
add_repl_test(gr1-ltl_prints_the_decomposition
	"ltl ((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))"
	"assumptions:.*guarantees:.*\\[gr1\\] REALIZABLE" REQUIRES bv)

# An uninterpreted constant is one value for the whole play, chosen before
# the first input: the engine keeps it as a parameter of the game and wins
# when some value of it wins. Here no value does, since the environment,
# which moves after the choice, avoids -c; with the constant set apart from
# the inputs, the one value 4 wins.
add_repl_test(gr1-uninterpreted_constant_chosen_before_the_play_loses
	"realizable (G (F (o1[t]:bv[8] = i1[t]:bv[8] + <:c>:bv[8]))) && (G (o1[t]:bv[8] = {0}:bv[8]))"
	"\\[gr1\\] UNREALIZABLE.*%[0-9]+: F" REQUIRES bv)
add_repl_test(gr1-uninterpreted_constant_chosen_before_the_play_wins
	"realizable (G (o1[t]:bv[8] = <:c>:bv[8] + {1}:bv[8])) && (G (F (o1[t]:bv[8] = {5}:bv[8])))"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T" REQUIRES bv)
# A -> G splits G by output groups, each part keeping A
set(_split_a "(G (F i1[t]:bv[1] = 1))")
set(_split_g1 "(G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1))")
add_repl_test(gr1-compositional_parts
	"realizable ${_split_a} -> (${_split_g1} && (G (o2[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o2[t]:bv[1] = 1)))"
	"\\[gr1\\] REALIZABLE.*gr1_compositional_parts:[^\n]*[^0-9]2[^0-9].*%[0-9]+: T"
	ENV TAU_LTL_COMPOSITIONAL=on FLAGS --gr1-route native REQUIRES bv)
# one part owes a grant on a request the environment never has to send
add_repl_test(gr1-compositional_unrealizable_part
	"realizable ${_split_a} -> (${_split_g1} && (G (o2[t]:bv[1] = 1 -> i2[t-1]:bv[1] = 1)) && (G (F o2[t]:bv[1] = 1)))"
	"\\[gr1\\] UNREALIZABLE.*gr1_compositional_parts:[^\n]*[^0-9]2[^0-9].*%[0-9]+: F"
	ENV TAU_LTL_COMPOSITIONAL=on FLAGS --gr1-route native REQUIRES bv)
# TLSF: import, then decide the imported formula with its declarations
function(add_gr1_tlsf_test name verdict word)
	add_raw_repl_test(gr1-tlsf_${name}
		"d=$(mktemp -d) && ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/${name}.tlsf -o $d/s.tau && { head -n -1 $d/s.tau; echo \"realizable $(tail -1 $d/s.tau)\"; echo q; } | ${TAU_RUN} --benchmarks false; r=$?; rm -rf $d; exit $r"
		"\\[gr1\\] ${word}.*%[0-9]+: ${verdict}" REQUIRES hostfs bv)
endfunction()
add_gr1_tlsf_test(response_assumed T REALIZABLE)
add_gr1_tlsf_test(response_unfair F UNREALIZABLE)
add_gr1_tlsf_test(arbiter2_assumed T REALIZABLE)
# no Spot at all: an empty TAU_SPOT_BIN and a PATH without it
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/no-spot)
add_repl_test(gr1-without_spot "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*%[0-9]+: T"
	ENV "TAU_SPOT_BIN=${CMAKE_CURRENT_BINARY_DIR}/no-spot" "PATH=/usr/bin:/bin" REQUIRES bv)
# sbf: the WebAssembly pack has no bitvectors and no ltlsynt
add_repl_test(gr1-sbf_realizable
	"realizable (G (F (i1[t]:sbf = 1))) -> (G (F (o1[t]:sbf = 1)))" "\\[gr1\\] REALIZABLE.*%[0-9]+: T")
add_repl_test(gr1-sbf_unrealizable
	"realizable (G (o1[t]:sbf = 0)) && (G (F (o1[t]:sbf = 1)))" "\\[gr1\\] UNREALIZABLE.*%[0-9]+: F")

# run: the strategy of the game
add_raw_repl_test(gr1-run_grants_after_requests
	"d=$(mktemp -d) && printf '0\\n1\\n0\\n0\\n1\\n1\\n0\\n1\\n' > $d/req.txt && printf 'i1:bv[1] := in file(\"%s\").\\no1:bv[1] := out console.\\nrun 8 steps ((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))\\nquit\\n' $d/req.txt | ${TAU_RUN} --benchmarks false --gr1-route native; r=$?; rm -rf $d; exit $r"
	"o1\\[1\\] := 0.*o1\\[2\\] := 1.*o1\\[3\\] := 0" REQUIRES hostfs bv)
# run chooses the value of the constant before its first step, then plays
# the game with it
add_raw_repl_test(gr1-run_chooses_the_constant_before_the_play
	"printf 'o1:bv[8] := out console.\\nrun 3 steps (G (o1[t]:bv[8] = <:c>:bv[8] + {1}:bv[8])) && (G (F (o1[t]:bv[8] = {5}:bv[8])))\\nquit\\n' | ${TAU_RUN} --benchmarks false --gr1-route native"
	"o1\\[0\\] := 5.*o1\\[1\\] := 5.*o1\\[2\\] := 5" REQUIRES bv)
# a preference for no grant is soft: the strategy's grants stay
add_raw_repl_test(gr1-run_output_prefer_is_soft
	"d=$(mktemp -d) && printf '0\\n1\\n0\\n0\\n1\\n1\\n0\\n1\\n' > $d/req.txt && printf 'i1:bv[1] := in file(\"%s\").\\no1:bv[1] := out console.\\nrun 8 steps ((G (F i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F o1[t]:bv[1] = 1)))\\nquit\\n' $d/req.txt | ${TAU_RUN} --benchmarks false --gr1-route native --output-prefer o1=0; r=$?; rm -rf $d; exit $r"
	"o1\\[2\\] := 1" REQUIRES hostfs bv)
# the 3-client arbiter, every client requesting at every step: never two grants at one step
add_raw_repl_test(gr1-run_arbiter_mutual_exclusion
	"d=$(mktemp -d) && for j in 1 2 3; do printf '1\\n1\\n1\\n1\\n1\\n1\\n' > $d/i$j.txt; done && { for j in 1 2 3; do printf 'i%s:bv[1] := in file(\"%s/i%s.txt\").\\n' $j $d $j; done; for j in 1 2 3; do printf 'o%s:bv[1] := out console.\\n' $j; done; printf 'run 6 steps %s\\nquit\\n' \"${_arb3}\"; } | ${TAU_RUN} --benchmarks false --gr1-route native | awk '/Execution step/{s++} /:=/ && $NF==1 {c[s]++} END{for(k in c) if(c[k]>1){print \"two grants\"; exit 1} print \"ok\"}'; r=$?; rm -rf $d; exit $r"
	"ok" REQUIRES hostfs bv)
# under native, a verdict is self-checked on the GR(1) strategy, without ltlsynt
add_repl_test(gr1-self_check_plays_the_native_strategy "realizable ${_arb3}"
	"\\[gr1\\] REALIZABLE.*self-check:" FLAGS --gr1-route native
	FAIL_REGEX "ltlsynt_calls" REQUIRES bv)

# gen: the compiled program plays the same strategy, without Spot
include(add_compile_test)
set(_gr1_closed "(G (o1[t]:bv[1] = 1 -> o2[t-1]:bv[1] = 1)) && (G (F (o1[t]:bv[1] = 1))) && (G (F (o2[t]:bv[1] = 0)))")
add_compile_run_test(gr1-compile_matches_run 6 "${_gr1_closed}.")
add_raw_repl_test(gr1-compiled_program_without_spot
	"d=$(mktemp -d) && echo '${_gr1_closed}' > $d/s.tau && ${TAU_RUN} compile $d/s.tau -o $d/prog > /dev/null && mkdir $d/no-spot && printf '\\n\\n\\n\\n\\n\\n' | env PATH=/usr/bin:/bin TAU_SPOT_BIN=$d/no-spot TAU_GR1_ROUTE=native $d/prog; r=$?; rm -rf $d; exit $r"
	"Execution step: 5" REQUIRES hostfs bv subprocess)
if(TEST test_repl-gr1-compiled_program_without_spot)
	set_tests_properties(test_repl-gr1-compiled_program_without_spot PROPERTIES
		TIMEOUT 900)
	tau_test_mark_compile(test_repl-gr1-compiled_program_without_spot)
endif()

# explain: the environment's counter-strategy from its own fixpoint
add_repl_test(gr1-explain_has_a_counter_strategy
	"explain (G (o1[t]:bv[1] = 1 -> i1[t-1]:bv[1] = 1)) && (G (F (o1[t]:bv[1] = 1)))"
	"environment counter-strategy:\n.*stage" FAIL_REGEX "no counter-strategy" REQUIRES bv)
# valid: one player's win of the dual game
add_repl_test(gr1-valid_recurrence_implies_itself
	"valid (G (F (i1[t]:bv[1] = 1))) -> (G (F (i1[t]:bv[1] = 1)))" "%[0-9]+: T" REQUIRES bv)
add_repl_test(gr1-valid_needs_the_guarantee
	"valid (G (F (i1[t]:bv[1] = 1))) -> (G (F (o1[t]:bv[1] = 1)))"
	"\\[gr1\\].*%[0-9]+: F" FAIL_REGEX "\\[ltl_aba\\]" REQUIRES bv)
# the core of A -> G keeps A and the guarantees that make it unrealizable
add_repl_test(gr1-core_keeps_the_assumptions
	"unrealizable_core (G (F (i1[t]:bv[1] = 1))) -> ((G (o1[t]:bv[1] = 0)) && (G (F (o1[t]:bv[1] = 1))) && (G (F (o2[t]:bv[1] = 1))))"
	"always o1\\[t\\]:bv\\[1\\] = 0" FAIL_REGEX "o2\\[t\\]" REQUIRES bv)
