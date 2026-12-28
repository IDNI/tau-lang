#
# The turns of the two ways to solve a data game, codes and formula regions
# (solve_data_game): codes in a small table, then formulas with a small
# budget of work, then both with more. The benchmarks count the turns that
# ended without a verdict and the one that decided, in table nodes and in
# formula sizes, so a case reads which way answered, whatever the time it took.
#

# The direct fixpoint route decides these formulas before a data game starts, and
# the run of the self-check plays a game of its own, whose turns would be counted too.
tau_repl_file_env(TAU_LTL_FIXPOINT_ROUTE=off TAU_LTL_SELF_CHECK_STEPS=0)

function(turns_test name formula regex)
	add_repl_test(data_game_turns-${name} "realizable ${formula}" "${regex}"
		${ARGN})
endfunction()

# n inputs in order and an output between each two that rises for ever: 3n - 2
# values, whose orders are too many for a table. No step asks for the order of
# all of them, so the codes decide on the first table. With a first table of 16
# nodes the codes give up and the formulas decide.
# The inputs may fall, so the environment wins; when they may not, it loses.
set(_between_4 "(always (i1[t]:qlt < i2[t]:qlt && i2[t] < i3[t]:qlt && i3[t] < i4[t]:qlt)) -> ((always (i1[t] < o1[t]:qlt && o1[t] < i2[t] && i2[t] < o2[t]:qlt && o2[t] < i3[t] && i3[t] < o3[t]:qlt && o3[t] < i4[t])) && (always sometimes o1[t] > o1[t-1]) && (always sometimes o2[t] > o2[t-1]) && (always sometimes o3[t] > o3[t-1]))")
set(_between_3_rising "((always (i1[t+1]:qlt < i2[t+1]:qlt && i2[t+1] < i3[t+1]:qlt)) && (always (i1[t+1] >= i1[t] && i2[t+1] >= i2[t] && i3[t+1] >= i3[t]))) -> ((always (i1[t+1] < o1[t+1]:qlt && o1[t+1] < i2[t+1] && i2[t+1] < o2[t+1]:qlt && o2[t+1] < i3[t+1])) && (always sometimes o1[t+1] > o1[t]) && (always sometimes o2[t+1] > o2[t]))")
turns_test(orders_on_the_first_table "${_between_4}"
	": F" FAIL_REGEX "rror|data_game_")
turns_test(orders_won_on_the_first_table "${_between_3_rising}"
	": T" FAIL_REGEX "rror|data_game_")
set(_small_first_table "TAU_TEST_DATA_GAME_TURNS=16,262144,4")
set(_gave_up_first "data_game_codes_gave_up:[^\n]*16")
turns_test(orders_on_formulas "${_between_4}"
	"${_gave_up_first}.*data_game_formulas_decided:.*: F"
	ENV ${_small_first_table})
turns_test(orders_won_on_formulas "${_between_3_rising}"
	"${_gave_up_first}.*data_game_formulas_decided:.*: T"
	ENV ${_small_first_table})

# A game its first small table decides has no turn after it.
turns_test(sbf_on_the_first_table
	"(always ([t > 0] -> o1[t]:sbf = i1[t-1]:sbf)) && (always sometimes o2[t]:sbf = 0)"
	": T" FAIL_REGEX "rror|data_game_")
# A formula of bitvector arithmetic can take a solver for ever, so it is asked a few
# questions with little work each, once, and the codes have all of their table then.
# These questions cost more than a table of the second turn, so that one comes first.
# The pipeline asks the codes for themselves before any turn, and they decide this
# game, so its turns are those of the direct fixpoint route.
turns_test(arithmetic_has_one
	"(always (o1[t+1]:bv[8] > o1[t]:bv[8])) && (always sometimes (o2[t]:bv[8] = {0}:bv[8]))"
	"data_game_codes_gave_up:[^\n]*32.*data_game_formulas_gave_up:.*data_game_codes_decided:.*: F"
	ENV TAU_LTL_FIXPOINT_ROUTE=on TAU_TEST_DATA_GAME_TURNS=16,16,2)

# The first codes give up a product of two wide streams, and the formulas are asked
# next, without turns. One of 8 bits fits.
turns_test(wide_product_on_formulas
	"(always (i1[t]:bv[16] != o1[t]:bv[16] * o2[t]:bv[16])) && (always sometimes (o1[t] <= i1[t] * o1[t]))"
	"data_game_codes_gave_up:.*data_game_formulas_decided:.*: F")
turns_test(narrow_product_takes_codes
	"(always (i1[t]:bv[8] != o1[t]:bv[8] * o2[t]:bv[8])) && (always sometimes (o1[t] <= i1[t] * o1[t]))"
	": F" FAIL_REGEX "rror|data_game_")

# First turns so small that both ways give up at least once, over an order, an
# atomless algebra and two-element types, won and lost.
function(small_turns_test name formula verdict)
	turns_test(small_${name} "${formula}"
		"data_game_codes_gave_up:.*data_game_formulas_gave_up:.*data_game_(codes|formulas)_decided:.*: ${verdict}"
		ENV TAU_TEST_DATA_GAME_TURNS=4,4,2)
endfunction()
small_turns_test(order_won
	"(always o1[t+1]:qlt > o1[t]:qlt) && (always sometimes o1[t] > i1[t]:qlt)" T)
small_turns_test(order_lost
	"(always o1[t+1]:qlt > o1[t]:qlt) && (always sometimes o1[t] < {0}:qlt) && o1[0] = {1}:qlt"
	F)
small_turns_test(sbf_won
	"(always o1[t+1]:sbf = i1[t]:sbf) && (always sometimes o2[t]:sbf != i2[t]:sbf)" T)
small_turns_test(sbf_lost
	"(always o1[t+1]:sbf = o1[t]) && (always sometimes o1[t] = i1[t]:sbf)" F)
small_turns_test(bits_won
	"(always o1[t+1]:bv[1] = i1[t]:bv[1]) && (always sometimes o2[t]:bv[1] != i2[t]:bv[1])" T)

# The turns are the same each time, also later in a session, whatever its memos
# hold by then.
add_raw_repl_test(data_game_turns-same_each_time
	"f() { grep data_game_ | tr -s ' \\t' ' '; }; one=$(${_small_first_table} ${TAU_RUN} -e \"realizable ${_between_4}\" 2>&1 | f); three=$(printf 'realizable %s\\nrealizable %s\\nrealizable %s\\nq\\n' '${_between_4}' '${_between_3_rising}' '${_between_4}' | ${_small_first_table} ${TAU_RUN} -X 2>&1 | f); n=$(echo \"\$one\" | wc -l); [ \"\$(echo \"\$three\" | head -n \$n)\" = \"\$one\" ] && [ \"\$(echo \"\$three\" | tail -n \$n)\" = \"\$one\" ] && [ -n \"\$one\" ] && echo same turns"
	"same turns" REQUIRES qlt)

# Without turns the verdict is the same.
turns_test(none "${_between_3_rising}" ": T"
	FAIL_REGEX "rror|data_game_" ENV TAU_TEST_DATA_GAME_TURNS=0)
if(NOT CMAKE_HOST_WIN32)
	foreach(_bad "many" "16,16" "16,16,1" "16,,2" "0,16,2" "16,16,2,2")
		string(REPLACE "," "_" _name "${_bad}")
		add_raw_repl_test(data_game_turns-refuses_${_name}
			"TAU_TEST_DATA_GAME_TURNS=${_bad} ${TAU_RUN} -e 'sat x = 0'; echo exit=$?"
			"TAU_TEST_DATA_GAME_TURNS=${_bad} is neither.*exit=1"
			NO_FAIL_REGEX)
	endforeach()
endif()

# An output that is set to a constant once beside one that copies an input: won.
# In a table of 16 nodes the codes hold none of them, and the formula regions
# answer. (An elimination that reads w = x over qlt as w + x = 0 answers F.)
foreach(_case
	"constant_beside_copy|(sometimes o2[t]:qlt = {1}:qlt) && (always o3[t]:qlt = i1[t]:qlt)"
	"constants_release_copy|((o1[t]:qlt = {3}:qlt) until (o2[t]:qlt = {1}:qlt)) release (o1[t] = i1[t]:qlt)"
	"always_releases_copy|(always o1[t]:qlt = {3}:qlt) release (o3[t]:qlt = i1[t]:qlt)")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _formula)
	turns_test(${_name} "${_formula}" ": T"
		ENV TAU_TEST_DATA_GAME_MAX_NODES=16)
endforeach()
