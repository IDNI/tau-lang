#
# The data game: the synthesis game of the LTL skeleton played on the data,
# and the runs of its strategy. The cases pick the code each stream takes
# (the values of a type with few elements, the classes of a type read only
# against constants, the bits of a modular type, the order of a dense one,
# the cells of sets, or formula regions when no code fits), the caps that move a game off its
# codes or its Mealy view, and the revisions that start a new game from the
# values already played, and the games of an ltlsynt stub the data game
# cannot read. Every case needs ltlsynt on PATH.
#

include(add_repl_test)
include(tau_repl_pack)

# These cases are about the LTL pipeline.
tau_repl_file_env(TAU_LTL_FIXPOINT_ROUTE=off)

function(add_data_game_run_test name input pass fail)
	# The input carries printf escapes, so the helper pipes the exact bytes.
	add_multiline_repl_test(ltl_data_game-${name} "${pass}"
		STDIN "${input}" FAIL_REGEX "${fail}" REQUIRES ltlsynt ${ARGN})
endfunction()

set(DG_WIDENED_SPEC "(sometimes o1[t]:bv[2] >= i1[t]:bv[2]) && (always (o2[t]:bv[2] > i2[t]:bv[2] || i2[t]:bv[2] = {3}:bv[2]))")
set(DG_CLASS_SPEC "(sometimes (o1[t]:sbf < {X}:sbf && o1[t]:sbf != 0)) && (always ([t > 0] -> (i1[t-1]:sbf = {X}:sbf -> o2[t]:sbf = {Y}:sbf)))")
set(DG_FORMULA_SPEC "(always ([t > 0] -> (o2[t]:sbf < i1[t-1]:sbf || i1[t-1]:sbf = 0))) && (sometimes (o1[t]:sbf < i1[t]:sbf && o1[t]:sbf != 0 || i1[t]:sbf = 0))")

# With widening a bv[2] stream is no modular type: a comparison other than
# an equality gives its streams the four values of the type as codes, and o2
# stays above i2 unless i2 is 3: the first value above it.
add_data_game_run_test(widened_bv_values_run
	"set bv-widening on\\nrun 5 steps ${DG_WIDENED_SPEC}.\\n{1}\\n2\\n0\\n{1}\\n0\\n2\\nq\\n"
	"o2\\[0\\] := 3\n.*o2\\[1\\] := \\{ 1 \\}\n.*o2\\[2\\] := 2\n.*o2\\[3\\] := \\{ 1 \\}\n.*o2\\[4\\] := 3"
	"unrealizable|no strategy|not executable")

# the retired ltl-mealy-max-states has no effect on a run: the same game, played
# through its Mealy view, gives the same plays as the first three steps of
# widened_bv_values_run. i1 is read at step 0 only, where the sometimes
# statement is met, so the three steps read four values.
add_data_game_run_test(widened_bv_values_without_mealy_view
	"set bv-widening on\\nset ltl-mealy-max-states 0\\nrun 3 steps ${DG_WIDENED_SPEC}.\\n{1}\\n2\\n0\\n{1}\\nq\\n"
	"o2\\[0\\] := 3\n.*o2\\[1\\] := \\{ 1 \\}\n.*o2\\[2\\] := 2"
	"unrealizable|no strategy|not executable")

# The elements of a type are counted once per type and solver budget: the
# second check reads them back, and a reset drops them, so the third counts
# them again; every check decides the same way.
add_multiline_repl_test(ltl_data_game-widened_values_cache_and_reset
	"REALIZABLE \\(data game\\).*REALIZABLE \\(data game\\).*Session reset.*REALIZABLE \\(data game\\)"
	"set bv-widening on"
	"realizable ${DG_WIDENED_SPEC}"
	"realizable ${DG_WIDENED_SPEC}"
	"reset"
	"realizable ${DG_WIDENED_SPEC}"
	FAIL_REGEX "UNREALIZABLE|UNKNOWN" REQUIRES ltlsynt)

# With only equalities and too few values for the slots of a window, a
# widened bv[2] takes its values as codes: o1 alternates and o2 meets its
# goal at step 0 with a value other than 0 and i1.
add_data_game_run_test(widened_equalities_take_values
	"set bv-widening on\\nrun 3 steps (always ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2])) && (sometimes (o2[t]:bv[2] != i1[t]:bv[2] && o2[t]:bv[2] != {0}:bv[2])).\\n2\\nq\\n"
	"o1\\[0\\] := 0\n.*o2\\[0\\] := \\{ 1 \\}\n.*o1\\[1\\] := \\{ 1 \\}\n.*o1\\[2\\] := 0"
	"unrealizable|no strategy|not executable")

# a widened bv[5] has more elements than a value code holds: its streams,
# each read alone against constants, take class codes
add_data_game_run_test(widened_bv5_class_codes
	"set bv-widening on\\nrun 4 steps (sometimes o1[t]:bv[5] > {20}:bv[5]) && (always (i1[t]:bv[5] < {3}:bv[5] -> o2[t]:bv[5] > {7}:bv[5])).\\n{1}\\n9\\n2\\n30\\nq\\n"
	"o1\\[0\\] := (21|28)\n.*o2\\[0\\] := (8|24)\n.*o2\\[2\\] := (8|24)"
	"unrealizable|no strategy|not executable")

# A shift by a variable amount keeps the width of its atom when the game
# replaces the input by a value. At one bit i1 << i1 is 0 whatever i1 is, so
# the input 1 for ever falsifies both disjuncts. Widened again after the
# replacement, 1 << 1 was 2 at two bits, and the specification realizable.
add_repl_test(ltl_data_game-widened_variable_shift_keeps_its_width
	"realizable F(i1[t]:bv[1] << i1[t]:bv[1] != 0 || i1[t]:bv[1] = 0)"
	"UNREALIZABLE \\([a-z ]+\\)\n.*%1: F\n" NO_TRACE
	FLAGS --bv-widening
	FAIL_REGEX "\\] REALIZABLE|UNKNOWN|Error|%[0-9]+: T" REQUIRES ltlsynt)

# The bits of a modular type: shifts, min and max are circuits too.
add_data_game_run_test(bv_shift_min_max
	"run 2 steps (sometimes ((o1[t]:bv[4] << {1}:bv[4]) = {8}:bv[4] && (o2[t]:bv[4] >> {1}:bv[4]) = {1}:bv[4] && min(o3[t]:bv[4], i1[t]:bv[4]) = {0}:bv[4] && max(o4[t]:bv[4], i1[t]:bv[4]) = {15}:bv[4])) && (always ([t > 0] -> o5[t]:bv[4] = o5[t-1]:bv[4])).\\n{1}\\nq\\n"
	"o1\\[0\\] := (4|12)\n.*o2\\[0\\] := [23]\n.*o3\\[0\\] := 0\n.*o4\\[0\\] := 15"
	"unrealizable|no strategy|not executable")

# The data game decides before the abstraction: the verdicts it gives are
# its own, realizable and unrealizable, and the abstraction decides none
# (ltl_abstraction_decided).
add_repl_test(ltl_data_game-decides_before_the_abstraction_realizable
	"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)"
	"\\[ltl_aba\\] REALIZABLE \\(data game\\)\n.*%1: T\n"
	FAIL_REGEX "ltl_abstraction_decided|UNKNOWN|%1: F|Error"
	REQUIRES ltlsynt)
add_repl_test(ltl_data_game-decides_before_the_abstraction_unrealizable
	"realizable (G (o1[t]:bv[2] = i1[t]:bv[2])) && (G (F (o1[t]:bv[2] != {0}:bv[2])))"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%1: F\n"
	FAIL_REGEX "ltl_abstraction_decided|UNKNOWN|%1: T|Error"
	REQUIRES ltlsynt)
# A :tau constant that reads an uninterpreted constant gives the class code
# of o1 a condition on the constant: the block is nonempty for <:c> = 0 only,
# so the class where o1 meets it exists under that condition, and the game on
# codes alone (TAU_TEST_DATA_GAME_NO_FORMULAS, a hook of the tests) is won
# for <:c> = 0. Nothing asks the normalizer whether some value satisfies a
# class whose block hides the constant, which it leaves undecided. The
# self-check runs the program `run` plays with <:c> := 0 put into the block
# (it did not run while `run` refused such a block).
add_repl_test(ltl_data_game-tau_constant_reading_a_constant_gives_a_class_condition
	"realizable F(o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0)"
	"\\[ltl_aba\\] REALIZABLE \\(data game\\)\n.*%1: T\n"
	FAIL_REGEX "ltl_abstraction_decided|UNKNOWN|%1: F|contradicts|self-check did not run|Error"
	REQUIRES ltlsynt sbf
	ENV TAU_TEST_DATA_GAME_NO_FORMULAS=1)
# A :tau constant that reads an uninterpreted constant beside a loss: the
# game is lost whatever the constant, and no UNKNOWN of a game left unbuilt
# prints beside that verdict. Beside it, the same constant over a stream
# alone keeps its answer.
add_repl_test(ltl_data_game-unbuilt_game_unknown_is_superseded
	"realizable F(o1[t]:tau & { always (i1[t]:sbf & <:c>:sbf = 0) }:tau != 0 && o2[t]:bv[1] = 1) && G(o2[t]:bv[1] = i2[t]:bv[1] && o2[t]:bv[1] != i3[t]:bv[1])"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)\n.*%1: F\n"
	FAIL_REGEX "UNKNOWN|\\] REALIZABLE|%1: T|Error"
	REQUIRES ltlsynt bv)
add_repl_test(ltl_data_game-tau_constant_over_a_stream_control
	"realizable F(o1[t]:tau & { always (i1[t]:sbf & i1[t-1]:sbf = 0) }:tau != 0 && o2[t]:bv[1] = 1) && G(o2[t]:bv[1] = i2[t]:bv[1] && o2[t]:bv[1] != i3[t]:bv[1])"
	"%1: F\n"
	FAIL_REGEX "UNKNOWN|\\] REALIZABLE|%1: T|Error"
	REQUIRES ltlsynt bv)
# A data game its codes leave undecided, with no formula regions to go on
# (TAU_TEST_DATA_GAME_NO_FORMULAS, a hook of the tests), still reaches the
# abstraction, which gives the same verdict and counts it.
add_repl_test(ltl_data_game-undecided_game_reaches_the_abstraction
	"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)"
	"\\[ltl_aba\\] REALIZABLE\n.*ltl_abstraction_decided:.*%1: T\n"
	FAIL_REGEX "\\(data game\\)|UNKNOWN|%1: F"
	REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1 TAU_TEST_DATA_GAME_NO_FORMULAS=1)
# `run` plays the strategy of the abstraction there, and its setup report,
# printed when the run stops, counts it (ltl_abstraction_strategy), as
# `realizable` counts the verdict. The control: with the data game left to
# decide, the run plays the game's strategy and counts none.
add_data_game_run_test(undecided_game_reaches_the_abstraction_run
	"run 2 steps (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1).\\n1\\n0\\nstop\\nq\\n"
	"o1\\[0\\] := 1\n.*ltl_abstraction_strategy: +[1-9][\r\n].*run stopped"
	"UNKNOWN|not executable|no strategy|rror"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1 TAU_TEST_DATA_GAME_NO_FORMULAS=1)
add_data_game_run_test(decides_before_the_abstraction_run
	"run 2 steps (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1).\\n1\\n0\\nstop\\nq\\n"
	"o1\\[0\\] := 1\n.*run stopped"
	"ltl_abstraction_strategy|UNKNOWN|not executable|no strategy|rror")

# circuits that outgrow the node cap leave the game on codes undecided, and
# with no formula regions (TAU_TEST_DATA_GAME_NO_FORMULAS, a hook of the
# tests) the abstraction gives the verdict
add_repl_test(ltl_data_game-node_cap_leaves_the_code_game
	"realizable (sometimes ((o1[t]:bv[4] << {1}:bv[4]) = {8}:bv[4] && max(o4[t]:bv[4], i1[t]:bv[4]) = {15}:bv[4])) && (always ([t > 0] -> o5[t]:bv[4] = o5[t-1]:bv[4]))."
	"\\[ltl_aba\\] REALIZABLE\n" NO_TRACE
	FAIL_REGEX "REALIZABLE \\(data game\\)|UNREALIZABLE|UNKNOWN" REQUIRES ltlsynt
	ENV TAU_TEST_DATA_GAME_MAX_NODES=16 TAU_TEST_DATA_GAME_NO_FORMULAS=1)
# The environment keeps i1 at 0, so o2 < i1 never holds. With the game over
# codes left undecided, the regions that keep the quantifier of o2 < i1
# decide that the environment wins. `run`, which asks the game for a
# strategy, answers with that win as `realizable` does.
set(_closed_until "G((o3[t]:bv[1] = 0) U (o2[t]:bv[2] < i1[t]:bv[2]))")
add_repl_test(ltl_data_game-closed_regions_unrealizable
	"realizable ${_closed_until}"
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\).*%1: F" NO_TRACE
	FAIL_REGEX "UNKNOWN" REQUIRES ltlsynt bv
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
add_repl_test(ltl_data_game-closed_regions_unrealizable_run
	"run ${_closed_until}"
	"Tau specification is not executable: it is unrealizable" NO_TRACE
	FAIL_REGEX "UNKNOWN|no strategy was synthesised" REQUIRES ltlsynt bv
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# The same until, or i1 = 0 infinitely often: the system wins on the same
# closed regions, and `run` plays their strategy online, each step's
# outputs a model of the closed question of its move. With i1 never 0 the
# until must hold, so each step keeps o2 < i1 or o3 = 0. The control above
# keeps its unrealizable answer.
add_data_game_run_test(closed_regions_realizable_run
	"run 4 steps ${_closed_until} || G(F(i1[t]:bv[2] = {0}:bv[2])).\\n3\\n2\\n3\\n{1}\\nq\\n"
	"o2\\[0\\] := .*o3\\[0\\] := .*o2\\[3\\] := .*o3\\[3\\] := "
	"unrealizable|no strategy|not executable|nternal error|UNKNOWN"
	bv ENV TAU_TEST_DATA_GAME_MAX_NODES=1)
# Past its node bound the game over codes is left to the formula regions, a
# choice of route and never an end: the formula regions decide the same F,
# with no UNKNOWN and no limit (a node table of one node, a hook of the
# tests, stands for the bound of 2^23 nodes, or the smaller one a memory
# limit leaves)
add_repl_test(ltl_data_game-node_bound_falls_back_to_formulas
	"realizable (always ([t > 1] -> (o2[t]:bv[1] = o1[t-2]:bv[1] && o3[t]:bv[1] = o2[t-2]:bv[1] && !(o1[t]:bv[1] = o3[t]:bv[1]) && o3[t-2]:bv[1] = o1[t]:bv[1]))) && (sometimes ([t > 0] && o1[t-1]:bv[1] = 1))"
	"UNREALIZABLE \\(data game\\).*%[0-9]+: F" NO_TRACE
	FAIL_REGEX "UNKNOWN|limit reached" REQUIRES ltlsynt bv
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1)

# An sbf stream read only against constants takes the classes of the
# comparisons as codes: o1 meets its goal below X at step 0, and o2 is Y
# after each step whose i1 was X. Any nonzero value below X is right for
# o1 (`X Y'`, or `X x1'` with the splitter's fresh variable).
add_data_game_run_test(class_codes_run
	"run 4 steps ${DG_CLASS_SPEC}.\\n{X}\\n{Y}\\n{X}\\n{X}\\nq\\n"
	"o1\\[0\\] := X x1'\n.*o2\\[1\\] := Y\n.*o2\\[3\\] := Y"
	"unrealizable|no strategy|not executable")
# the same moves with the retired bound set, which changes nothing
add_data_game_run_test(class_codes_without_mealy_view
	"set ltl-mealy-max-states 0\\nrun 4 steps ${DG_CLASS_SPEC}.\\n{X}\\n{Y}\\n{X}\\n{X}\\nq\\n"
	"o1\\[0\\] := X x1'\n.*o2\\[1\\] := Y\n.*o2\\[3\\] := Y"
	"unrealizable|no strategy|not executable")
# the retired ltl-mealy-max-edges has no effect on a run either
add_data_game_run_test(mealy_edge_cap_plays_moves_directly
	"set ltl-mealy-max-edges 1\\nrun 4 steps ${DG_CLASS_SPEC}.\\n{X}\\n{Y}\\n{X}\\n{X}\\nq\\n"
	"o1\\[0\\] := X x1'\n.*o2\\[1\\] := Y\n.*o2\\[3\\] := Y"
	"unrealizable|no strategy|not executable")

# A dense order with two inputs read at one step: o1 is placed between them.
add_data_game_run_test(two_order_inputs
	"run 2 steps (sometimes (o1[t]:qlt > i1[t]:qlt && o1[t]:qlt < i2[t]:qlt || i2[t]:qlt <= i1[t]:qlt)).\\n{1}\\n{3}\\nq\\n"
	"i2\\[0\\][^\n]*\n.*o1\\[0\\] := 2\n"
	"unrealizable|no strategy|not executable|:= bot|:= top")

# Comparisons between two sbf streams read them as sets, whose cells are
# played, and the moves are read on formula regions. Over atoms: with a subformula per proposition the
# abstraction decides it without the game.
add_repl_test(ltl_data_game-formula_regions_decide
	"realizable ${DG_FORMULA_SPEC}."
	"REALIZABLE \\(data game\\)" NO_TRACE
	FAIL_REGEX "UNREALIZABLE|UNKNOWN" REQUIRES ltlsynt
	ENV "TAU_LTL_PROPOSITIONS=atoms")

# A revision whose game is won from the values already played starts from
# them: from the revision step on o1 keeps alternating, never 0. The widened
# bv[2] streams carry value codes. The goal o2 > 1 is met at step 0, so the
# revision drops it (record_fulfilled_goals): any nonzero value is right
# from the revision step on, not only 1, 2, 1.
add_data_game_run_test(revision_starts_from_value_codes
	"set bv-widening on\\nrun 8 steps (always (u[t] = i1[t] && ([t > 0] -> o1[t]:bv[2] != o1[t-1]:bv[2]))) && (sometimes o2[t]:bv[2] > {1}:bv[2]).\\nF.\\nF.\\nF.\\nalways o1[t]:bv[2] > {0}:bv[2].\\nF.\\nF.\\nF.\\nq\\n"
	"o1\\[3\\] := (\\{ )?[0-3]( \\})?\n.*Updated specification[^\n]*\n.*o1\\[4\\] (:= [123]\n|:= \\{ [123] \\}\n).*o1\\[5\\] (:= [123]\n|:= \\{ [123] \\}\n).*o1\\[6\\] (:= [123]\n|:= \\{ [123] \\}\n)"
	"does not keep|is not won from|o1\\[[4-7]\\] := 0|o1\\[[4-7]\\] := \\{ 0 \\}|no strategy|unsat")
# the same over formula regions: the game of the revision is won from the
# values played, and o2 stays strictly below the last i1, X or Y, and is not Z
# (0, or a part of i1 the splitter gives). Over
# atoms: with a subformula per proposition the abstraction decides the spec,
# and a safety run restarts at a revision instead of playing on from the
# values played. The goal is met at step 0 (o1[0] = X x2'), so the revision
# drops it, and o2[3] may be 0.
add_data_game_run_test(revision_starts_from_formula_regions
	"run 7 steps (always (u[t] = i2[t] && ([t > 0] -> (o2[t]:sbf < i1[t-1]:sbf || i1[t-1]:sbf = 0)))) && (sometimes (o1[t]:sbf < i1[t]:sbf && o1[t]:sbf != 0 || i1[t]:sbf = 0)).\\n{X}\\nF.\\n{Y}\\nF.\\n{X}\\nalways o2[t]:sbf != {Z}:sbf.\\n{Y}\\nF.\\n{X}\\nF.\\n{Y}\\nF.\\n{X}\\nF.\\nq\\n"
	"Updated specification[^\n]*\n.*o2\\[3\\] := (0|X Z'|X Y' \\| X Z'|X Y x1 \\| X Y' Z')\n.*o2\\[4\\] := (0|Y Z'|X' Y \\| Y Z')\n.*o2\\[5\\] := (0|X Z'|X Y' \\| X Z')\n.*o2\\[6\\] := (0|Y Z'|X' Y \\| Y Z')"
	"does not keep|is not won from|no strategy|unsat"
	ENV "TAU_LTL_PROPOSITIONS=atoms")
# the same over class codes: from step 3 on o2 is not 0. It is Y after an i1 of X, and
# 1 after another one: of the values that are not 0 none is the least
add_data_game_run_test(revision_starts_from_class_codes
	"run 7 steps (always (u[t] = i2[t] && ([t > 0] -> (i1[t-1]:sbf = {X}:sbf -> o2[t]:sbf = {Y}:sbf)))) && (sometimes (o1[t]:sbf < {X}:sbf && o1[t]:sbf != 0)).\\n{X}\\nF.\\n{Y}\\nF.\\n{X}\\nalways (o2[t]:sbf != 0).\\n{X}\\nF.\\n{Y}\\nF.\\n{X}\\nF.\\n{X}\\nF.\\nq\\n"
	"o2\\[2\\] := 0\n.*Updated specification[^\n]*\n.*o2\\[3\\] := Y\n.*o2\\[4\\] := Y\n.*o2\\[5\\] := 1\n.*o2\\[6\\] := Y\n"
	"does not keep|is not won from|o2\\[[3-6]\\] := 0|no strategy|unsat")

# The revision of a safety run reads the always part and the goals of an
# update clause from its conjuncts: an operator nested in another stays in
# that operator's body, and the revised specification, which nests one, is
# played by the data game. The update goes to the data game before the
# clause loop, which has no continuation for it: neither refusal of that
# loop is printed. G (o3 = 1 -> F (o1 = 0)) holds with o3 = 0, so the
# running o1 = 1 stays.
set(DG_CLAUSE_LOOP_REFUSALS "nested in an always or sometimes clause cannot be executed|no alternative of the specification part has an executable continuation")
add_data_game_run_test(revision_keeps_the_spec_beside_a_nested_goal
	"run 5 steps always (u[t] = i1[t] && o1[t]:bv[1] = 1).\\nG (o3[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 0)).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	"Updated specification[^\n]*\n.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 1.*o1\\[4\\] := 1"
	"o1\\[[1-4]\\] := 0|no update was performed|No solution found|UNKNOWN|${DG_CLAUSE_LOOP_REFUSALS}")
# the F below the implication is no goal of the revised specification.
# G (i2 = 1 -> F (o1 = 1)) alone is 1 in the algebra of tau values (its
# complement is unrealizable: the environment keeps i2 at 0), and a value
# equal to 1 is committed as T, which revises nothing; G (o3 = 0) beside it
# makes the update a constraint. A goal read out of the implication would
# stand as a conjunct `F o1[t]:bv[1] = 1` after a closing parenthesis,
# wherever the printer puts it.
add_data_game_run_test(revision_adds_no_nested_goal
	"run 3 steps always (u[t] = i1[t] && o2[t]:bv[1] = o1[t]:bv[1]).\\nG (i2[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1)) && G (o3[t]:bv[1] = 0).\\nF.\\n0\\nF.\\n0\\nq\\nq\\n"
	"Updated specification[^\n]*i2\\[t\\][^\n]*\\|\\| F o1\\[t\\]:bv\\[1\\] = 1"
	"Updated specification[^\n]*\\) && F o1\\[t\\]:bv\\[1\\] = 1|no update was performed|${DG_CLAUSE_LOOP_REFUSALS}")
# F G (o1 = 1) has no always part: o2 = o1 and o1[2] = 0 stay, and o1 is 1
# for ever after some step
add_data_game_run_test(revision_keeps_the_spec_beside_an_eventual_always
	"run 5 steps always (u[t] = i1[t] && o2[t]:bv[1] = o1[t]:bv[1] && o1[2]:bv[1] = 0).\\nF G (o1[t]:bv[1] = 1).\\nF.\\nF.\\nF.\\nF.\\nq\\nq\\n"
	"Updated specification[^\n]*\n.*(o1\\[2\\] := 0[\r\n].*o2\\[2\\] := 0|o2\\[2\\] := 0[\r\n].*o1\\[2\\] := 0).*o2\\[4\\] :="
	"o1\\[2\\] := 1|no update was performed|No solution found|UNKNOWN|${DG_CLAUSE_LOOP_REFUSALS}")

# A state may hold how the last values compare and not the values themselves,
# so an input a later move reads one step back is read at its own step.
add_raw_repl_test(ltl_data_game-input_read_later_through_lookback
	"printf '{1}:qlt\\n{1}:qlt\\n{1}:qlt\\n{1}:qlt\\n{1}:qlt\\n{1}:qlt\\n{1}:qlt\\n' > ltl_dg_in.txt; printf 'i1 : qlt := in file(\"ltl_dg_in.txt\").\\nrun 6 steps G(F(o1[t]:qlt = i1[t-1]:qlt))\\nquit\\n' | ${TAU_RUN}; rm -f ltl_dg_in.txt"
	"o1\\[5\\] :=" FAIL_REGEX "reads the unknown value" REQUIRES ltlsynt hostfs)

# An output a move leaves free is given a point of its type: the moves of
# steps 0 and 2 do not name o1, and the typed 0 it was filled with is the
# empty set, which prints `bot` and is no value of qlt (qlt has no bottom).
add_multiline_repl_test(ltl_data_game-qlt_free_output_is_a_point
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 2\n.*o1\\[2\\] := 0\n"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=1
	FAIL_REGEX ":= bot|:= top|not executable"
	STDIN "run 3 steps F(o1[t]:qlt = i1[1]:qlt).\\n{2}:qlt\\nq\\n"
	REQUIRES ltlsynt)
add_multiline_repl_test(ltl_data_game-qlt_free_output_is_a_point_in_the_view
	"o1\\[0\\] := [-0-9/]+\n.*o1\\[1\\] := [-0-9/]+\n.*o1\\[2\\] := [-0-9/]+\n"
	FAIL_REGEX ":= bot|:= top|not executable"
	STDIN "run 3 steps F(o1[t]:qlt = i1[1]:qlt).\\n{2}:qlt\\nq\\n"
	REQUIRES ltlsynt)

# An output the move leaves free (o2 while i1 is at most 4) takes a value the
# specification keeps: the 20 steps the run prints, with the input renamed to
# an output, satisfy the specification (sat of the printed trace).
add_multiline_repl_test(ltl_data_game-bv_free_output_keeps_the_spec
	"o1\\[0\\] := \\{ 1 \\}\n.*o2\\[0\\] := 0\n.*o1\\[1\\] := 5\n.*o2\\[1\\] := 6\n.*o1\\[2\\] := 2\n.*o2\\[2\\] := 0\n.*o1\\[3\\] := 6\n.*o2\\[3\\] := 7\n.*o1\\[4\\] := 3\n.*o2\\[4\\] := 0\n.*o1\\[5\\] := 7\n.*o2\\[5\\] := 0\n.*o1\\[6\\] := 0\n.*o2\\[6\\] := 0\n.*o1\\[7\\] := 5\n.*o2\\[7\\] := 6\n.*o1\\[8\\] := 4\n.*o2\\[8\\] := 0\n.*o1\\[9\\] := 6\n.*o2\\[9\\] := 7\n.*o1\\[10\\] := \\{ 1 \\}\n.*o2\\[10\\] := 0\n.*o1\\[11\\] := 7\n.*o2\\[11\\] := 0\n.*o1\\[12\\] := 2\n.*o2\\[12\\] := 0\n.*o1\\[13\\] := 5\n.*o2\\[13\\] := 6\n.*o1\\[14\\] := 0\n.*o2\\[14\\] := 0\n.*o1\\[15\\] := 6\n.*o2\\[15\\] := 7\n.*o1\\[16\\] := 3\n.*o2\\[16\\] := 0\n.*o1\\[17\\] := 7\n.*o2\\[17\\] := 0\n.*o1\\[18\\] := 4\n.*o2\\[18\\] := 0\n.*o1\\[19\\] := 5\n.*o2\\[19\\] := 6\n.*%1: T\n"
	FAIL_REGEX "%1: F|has no edge|has no outputs|no solvable|No valid witness|not executable|:= bot"
	STDIN "run 20 steps G(F(o1[t]:bv[3] = i1[t]:bv[3])) && G(i1[t]:bv[3] > {4}:bv[3] -> o2[t]:bv[3] = i1[t]:bv[3] + {1}:bv[3]).\\n{1}\\n5\\n2\\n6\\n3\\n7\\n0\\n5\\n4\\n6\\n{1}\\n7\\n2\\n5\\n0\\n6\\n3\\n7\\n4\\n5\\nsat G(F(o1[t]:bv[3] = o9[t]:bv[3])) && G(o9[t]:bv[3] > {4}:bv[3] -> o2[t]:bv[3] = o9[t]:bv[3] + {1}:bv[3]) && o9[0]:bv[3] = {1}:bv[3] && o1[0]:bv[3] = {1}:bv[3] && o2[0]:bv[3] = {0}:bv[3] && o9[1]:bv[3] = {5}:bv[3] && o1[1]:bv[3] = {5}:bv[3] && o2[1]:bv[3] = {6}:bv[3] && o9[2]:bv[3] = {2}:bv[3] && o1[2]:bv[3] = {2}:bv[3] && o2[2]:bv[3] = {0}:bv[3] && o9[3]:bv[3] = {6}:bv[3] && o1[3]:bv[3] = {6}:bv[3] && o2[3]:bv[3] = {7}:bv[3] && o9[4]:bv[3] = {3}:bv[3] && o1[4]:bv[3] = {3}:bv[3] && o2[4]:bv[3] = {0}:bv[3] && o9[5]:bv[3] = {7}:bv[3] && o1[5]:bv[3] = {7}:bv[3] && o2[5]:bv[3] = {0}:bv[3] && o9[6]:bv[3] = {0}:bv[3] && o1[6]:bv[3] = {0}:bv[3] && o2[6]:bv[3] = {0}:bv[3] && o9[7]:bv[3] = {5}:bv[3] && o1[7]:bv[3] = {5}:bv[3] && o2[7]:bv[3] = {6}:bv[3] && o9[8]:bv[3] = {4}:bv[3] && o1[8]:bv[3] = {4}:bv[3] && o2[8]:bv[3] = {0}:bv[3] && o9[9]:bv[3] = {6}:bv[3] && o1[9]:bv[3] = {6}:bv[3] && o2[9]:bv[3] = {7}:bv[3] && o9[10]:bv[3] = {1}:bv[3] && o1[10]:bv[3] = {1}:bv[3] && o2[10]:bv[3] = {0}:bv[3] && o9[11]:bv[3] = {7}:bv[3] && o1[11]:bv[3] = {7}:bv[3] && o2[11]:bv[3] = {0}:bv[3] && o9[12]:bv[3] = {2}:bv[3] && o1[12]:bv[3] = {2}:bv[3] && o2[12]:bv[3] = {0}:bv[3] && o9[13]:bv[3] = {5}:bv[3] && o1[13]:bv[3] = {5}:bv[3] && o2[13]:bv[3] = {6}:bv[3] && o9[14]:bv[3] = {0}:bv[3] && o1[14]:bv[3] = {0}:bv[3] && o2[14]:bv[3] = {0}:bv[3] && o9[15]:bv[3] = {6}:bv[3] && o1[15]:bv[3] = {6}:bv[3] && o2[15]:bv[3] = {7}:bv[3] && o9[16]:bv[3] = {3}:bv[3] && o1[16]:bv[3] = {3}:bv[3] && o2[16]:bv[3] = {0}:bv[3] && o9[17]:bv[3] = {7}:bv[3] && o1[17]:bv[3] = {7}:bv[3] && o2[17]:bv[3] = {0}:bv[3] && o9[18]:bv[3] = {4}:bv[3] && o1[18]:bv[3] = {4}:bv[3] && o2[18]:bv[3] = {0}:bv[3] && o9[19]:bv[3] = {5}:bv[3] && o1[19]:bv[3] = {5}:bv[3] && o2[19]:bv[3] = {6}:bv[3].\\nq\\n"
	REQUIRES ltlsynt)

# Two distinct atoms of one stream stay two letters of the game: the game is
# exported with the exact language of the skeleton (no polarity, decomposition,
# global-equivalence or bypass preprocessing), so the data game sees that
# o1 = i1 and o1 = i1' never hold together and that their equivalence forbids
# the goal; the equivalence with the negated atom is met by o1 = i1.
add_repl_test(ltl_data_game-distinct_atoms_stay_distinct_letters
	"realizable G((o1[t]:sbf = i1[t]:sbf) <-> (o1[t]:sbf = i1[t]:sbf')) && G(F(o1[t]:sbf = i1[t]:sbf))"
	"UNREALIZABLE \\(data game\\)\n.*: F" NO_TRACE
	FAIL_REGEX "\\] REALIZABLE|UNKNOWN" REQUIRES ltlsynt)
add_repl_test(ltl_data_game-complementary_atoms_meet_the_goal
	"realizable G((o1[t]:sbf = i1[t]:sbf) <-> (o1[t]:sbf != i1[t]:sbf')) && G(F(o1[t]:sbf = i1[t]:sbf))"
	"\\] REALIZABLE \\(data game\\)\n.*: T" NO_TRACE
	FAIL_REGEX "UNREALIZABLE|UNKNOWN" REQUIRES ltlsynt)

# A game the data game cannot read leaves it undecided, and the abstraction
# decides: an acceptance that is no parity condition, a state with two
# colours of which the condition has one, a start state the system owns, an
# environment label over an output, a label over a prop outside the AP
# table, and one that does not parse (tests/repl/stubs/odd_ltlsynt).
if(NOT WIN32)
	foreach(_game no_parity multi env_start foreign ap_index bad_label)
		add_raw_repl_test(ltl_data_game-unreadable_game_${_game}
			"TAU_STUB_LTLSYNT=${_game} TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
			"\\[ltl_aba\\] REALIZABLE\n.*: T"
			FAIL_REGEX "REALIZABLE \\(data game\\)|Error|Aborted|core dumped" REQUIRES ltlsynt)
	endforeach()
	# A construction that gives no game leaves the data game to the next
	# one, and its error stays as a warning: the stub's acd gives up as a
	# construction that needs too many acceptance sets does, ltlsynt is
	# asked the game of ps instead (synthesize_game), and the warning names
	# both.
	add_raw_repl_test(ltl_data_game-failed_construction_asks_the_next
		"TAU_STUB_LTLSYNT=acd_fails TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
		"REALIZABLE \\(data game\\)\n.*gave up on this formula with the construction --algo=acd [^\n]*so the game is that of --algo=ps.*: T"
		FAIL_REGEX "UNKNOWN|Error|Aborted|core dumped" REQUIRES ltlsynt)
	add_raw_repl_test(ltl_data_game-failed_construction_streett_game_decides
		"TAU_STUB_LTLSYNT=acd_fails TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable G(F(o1[t]:bv[2] > i1[t]:bv[2]))\""
		"UNREALIZABLE \\(data game\\)\n.*gave up on this formula with the construction --algo=acd [^\n]*so the game is that of --algo=ps.*: F"
		FAIL_REGEX "UNKNOWN|Error|Aborted|core dumped" REQUIRES ltlsynt)
	# A strategy call of ltlsynt that gives no verdict leaves the decision
	# to the data game, also where an output of that call is asked
	# (ltl-witness: the environment's counter-strategy), which makes the
	# call before the game is played: it failed the command.
	set(_no_strategy "TAU_STUB_LTLSYNT=strategy_fails TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e")
	add_raw_repl_test(ltl_data_game-failed_strategy_call_leaves_the_data_game
		"${_no_strategy} \"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
		"REALIZABLE \\(data game\\)\n.*%1: T"
		FAIL_REGEX "internal error|UNKNOWN|Error|Aborted|core dumped" REQUIRES ltlsynt)
	add_raw_repl_test(ltl_data_game-failed_strategy_call_asked_for_a_witness_leaves_the_data_game
		"${_no_strategy} \"set ltl-witness on. realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
		"REALIZABLE \\(data game\\)\n.*%1: T"
		FAIL_REGEX "internal error|UNKNOWN|Error|Aborted|core dumped" REQUIRES ltlsynt)
	# When no construction gives a game, the error of each is told.
	add_raw_repl_test(ltl_data_game-every_failed_construction_is_told
		"TAU_STUB_LTLSYNT=game_fails TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/odd_ltlsynt PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} -e \"realizable (G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)\""
		"\\[ltl_aba\\] REALIZABLE\n.*gave no game with this construction[^\n]*--algo=acd.*gave up on the game of this formula.*gave no game with this construction[^\n]*--algo=ps.*gave no game with this construction[^\n]*--algo=ds.*: T"
		FAIL_REGEX "REALIZABLE \\(data game\\)|UNKNOWN|Error|Aborted|core dumped" REQUIRES ltlsynt)
endif()

# A label is read into all its cubes, however many there are: a label over
# many propositions has thousands. The stub tests/repl/stubs/wide_labels
# prints each label of ltlsynt's answer as 600 copies of itself, the same
# label with 600 times its products. The data game reads the game so
# written, `realizable` checks its verdict on a program of the strategy so
# written, and `run` plays it (past 512 cubes a label left the game
# undecided, and the strategy with no program).
if(NOT WIN32)
	set(_wide "TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/wide_labels PATH=${TAU_STORE_SPOT_PATH}$PATH")
	set(_wide_spec "(G(i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && F(o2[t]:bv[1] = 1)")
	add_raw_repl_test(ltl_data_game-wide_game_labels_are_read
		"TAU_STUB_WIDE=game ${_wide} ${TAU_RUN} -e \"realizable ${_wide_spec}\""
		"\\[ltl_aba\\] REALIZABLE \\(data game\\)\n.*%1: T\n"
		FAIL_REGEX "UNKNOWN|Error|contradicts|Aborted|core dumped" REQUIRES ltlsynt)
	add_raw_repl_test(ltl_data_game-wide_labels_are_realizable
		"TAU_STUB_WIDE=both ${_wide} ${TAU_RUN} -e \"realizable ${_wide_spec}\""
		"\\] REALIZABLE[^\n]*\n.*%1: T\n"
		FAIL_REGEX "UNKNOWN|Error|contradicts|cubes|Aborted|core dumped" REQUIRES ltlsynt)
	add_raw_repl_test(ltl_data_game-wide_labels_run
		"printf 'run 3 steps ${_wide_spec}.\\n1\\n0\\n1\\nq\\n' | TAU_STUB_WIDE=both ${_wide} ${TAU_RUN} -X"
		"o1\\[0\\] := 1\n.*o1\\[2\\] := 1\n"
		FAIL_REGEX "not executable|no strategy|contradicts|cubes|Error|Aborted|core dumped" REQUIRES ltlsynt)
endif()

# An output that keeps moving towards a bound takes the simplest rational of
# the gap left. With midpoints its denominator doubled at every step.
add_repl_test(ltl_data_game-qlt_run_towards_a_bound_keeps_going
	"run 200 steps G (F ((o1[t]:qlt != o1[t-1]:qlt) && (o1[t]:qlt < {5}:qlt)))"
	"o1\\[199\\] := "
	FAIL_REGEX "no outputs in its move" REQUIRES ltlsynt TIMEOUT 120)
# Quotients and remainders are circuits too, with the semantics of the
# bitvector algebra: by 0 every bit of the quotient is set and the remainder
# is the dividend.
# (a second game, UNREALIZABLE, tells the warning whether a run can keep the divisor from 0)
add_repl_test(ltl_data_game-bv_quotient_remainder_circuits
	"realizable (sometimes (o1[t]:bv[8] % {10}:bv[8] = {7}:bv[8] && o1[t]:bv[8] / {10}:bv[8] = {12}:bv[8] && o2[t]:bv[8] / {0}:bv[8] = {255}:bv[8] && o3[t]:bv[8] % {0}:bv[8] = {200}:bv[8])) && (always ([t > 0] -> o5[t]:bv[8] = o5[t-1]:bv[8]))."
	"\\[ltl_aba\\] REALIZABLE \\(data game\\).*%1: T" NO_TRACE
	FAIL_REGEX "%1: F|UNKNOWN" REQUIRES ltlsynt)
# (an argument, not stdin: the stdin of a case is a printf format, where a
# % starts a conversion)
add_repl_test(ltl_data_game-bv_quotient_remainder_values
	"run 1 step (sometimes (o1[t]:bv[8] % {10}:bv[8] = {7}:bv[8] && o1[t]:bv[8] / {10}:bv[8] = {12}:bv[8] && o2[t]:bv[8] / {0}:bv[8] = {255}:bv[8] && o3[t]:bv[8] % {0}:bv[8] = {200}:bv[8])) && (always ([t > 0] -> o5[t]:bv[8] = o5[t-1]:bv[8]))."
	"o1\\[0\\] := 127\n.*o3\\[0\\] := 200" NO_TRACE
	FAIL_REGEX "unrealizable|no strategy|not executable|UNKNOWN|Error" REQUIRES ltlsynt)
# No bv[8] stream increases forever: these were UNKNOWN once the formula
# regions, whose quantifiers stay, ran out of time, since a remainder or a
# quotient had no circuit and a bv[8] stream has too many values to tabulate.
add_repl_test(ltl_data_game-bv_remainder_chain_unrealizable
	"realizable G([t > 0] -> (o1[t]:bv[8] % { 7 }:bv[8] = { 3 }:bv[8] && o1[t]:bv[8] > o1[t-1]:bv[8])) && G F(o1[t] != 0)."
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)" NO_TRACE
	FAIL_REGEX "UNKNOWN|\\] REALIZABLE" REQUIRES ltlsynt)
add_repl_test(ltl_data_game-bv_quotient_chain_unrealizable
	"realizable G([t > 0] -> o1[t]:bv[8] / { 3 }:bv[8] > o1[t-1]:bv[8] / { 3 }:bv[8]) && G F(o1[t] != 0)."
	"\\[ltl_aba\\] UNREALIZABLE \\(data game\\)" NO_TRACE
	FAIL_REGEX "UNKNOWN|\\] REALIZABLE" REQUIRES ltlsynt)

# Outputs over qlt that have nothing to do with each other, beside a goal: a
# step is not to ask how all its values and those of the window are ordered,
# whose number grows like a factorial. o1 and o2 repeat i1 and i2 two steps
# later.
add_multiline_repl_test(ltl_data_game-qlt_copies_two_steps_later_beside_a_goal
	"o1\\[2\\] := 1[\r\n].*o2\\[2\\] := 2[\r\n].*o1\\[3\\] := 3[\r\n].*o2\\[3\\] := 4[\r\n]"
	FAIL_REGEX ":= bot|:= top|no strategy|not executable|UNKNOWN"
	STDIN "run 4 steps G ([t > 1] -> (o1[t]:qlt = i1[t-2]:qlt && o2[t]:qlt = i2[t-2]:qlt)) && G F (o3[t]:qlt > i1[t-1]:qlt).\\n1\\n2\\n3\\n4\\n5\\n6\\n7\\n8\\nq\\nq\\n"
	REQUIRES ltlsynt qlt TIMEOUT 60)
# i1 is compared with nothing at its own step and with o1 two steps later, so
# it is still to be read when it comes.
add_multiline_repl_test(ltl_data_game-qlt_input_read_two_steps_later_only
	"o1\\[2\\] := 7[\r\n].*o1\\[3\\] := 9[\r\n]"
	FAIL_REGEX "reads the unknown value|:= bot|:= top|no strategy|UNKNOWN"
	STDIN "run 4 steps G ([t > 1] -> o1[t]:qlt = i1[t-2]:qlt) && G F (o2[t]:qlt > o2[t-1]:qlt).\\n7\\n9\\n3\\n4\\nq\\nq\\n"
	REQUIRES ltlsynt qlt TIMEOUT 120)
# Each output can always go above its earlier value, and o4 can take the last
# value of o1.
add_repl_test(ltl_data_game-qlt_rising_outputs_beside_a_goal_realizable
	"realizable G ([t > 1] -> (o1[t]:qlt > o1[t-2]:qlt && o2[t]:qlt > o2[t-2]:qlt && o3[t]:qlt > o3[t-2]:qlt)) && G F (o4[t]:qlt = o1[t-1]:qlt)."
	"%1: T"
	FAIL_REGEX "UNREALIZABLE|UNKNOWN|%1: F" REQUIRES ltlsynt qlt TIMEOUT 60)

# What a state keeps of the order of the last values. No rule compares i1 with
# i2, but the least value above both depends on which is higher: o1[2] lies
# above 1 and 100, o1[3] above 300 and 2.
add_multiline_repl_test(ltl_data_game-qlt_output_above_two_earlier_inputs
	"o1\\[2\\] := (10[1-9]|1[1-9][0-9]|[2-9][0-9][0-9])[\r\n].*o1\\[3\\] := (30[1-9]|3[1-9][0-9]|[4-9][0-9][0-9])[\r\n]"
	FAIL_REGEX ":= bot|:= top|no strategy|not executable|UNKNOWN"
	STDIN "run 4 steps G ([t > 1] -> (o1[t]:qlt > i1[t-2]:qlt && o1[t]:qlt > i2[t-2]:qlt)) && G F (o2[t]:qlt = i1[t-1]:qlt).\\n1\\n100\\n300\\n2\\n3\\n4\\n5\\n6\\nq\\nq\\n"
	REQUIRES ltlsynt qlt TIMEOUT 120)
# o1 is the higher one of the last two values of i1: of 5 and 3, of 3 and 4.
add_multiline_repl_test(ltl_data_game-qlt_higher_of_the_last_two_inputs
	"o1\\[2\\] := 5[\r\n].*o1\\[3\\] := 4[\r\n]"
	FAIL_REGEX ":= bot|:= top|no strategy|not executable|UNKNOWN"
	STDIN "run 4 steps G ([t > 1] -> ((i1[t-1]:qlt < i1[t-2]:qlt -> o1[t]:qlt = i1[t-2]:qlt) && (i1[t-1]:qlt >= i1[t-2]:qlt -> o1[t]:qlt = i1[t-1]:qlt))) && G F (o2[t]:qlt > i1[t-1]:qlt).\\n5\\n3\\n4\\n9\\nq\\nq\\n"
	REQUIRES ltlsynt qlt TIMEOUT 120)

# Sets that a specification keeps and changes with `|`, `&` and `'` are read
# through the cells of their Venn diagram.
macro(_data_game_sets name spec want other)
	add_repl_test(ltl_data_game-sets_${name} "realizable ${spec}"
		"%1: ${want}[\r\n]" FAIL_REGEX "%1: ${other}|UNKNOWN|rror" REQUIRES sbf)
endmacro()
# what the inputs add is never taken out again
_data_game_sets(only_added
	"o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf | i1[t]:sbf)) && (always sometimes o1[t]:sbf = 0)" F T)
# and is taken out when i2 names all of it at a step that adds nothing
_data_game_sets(added_and_removed
	"o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | i1[t]:sbf) & i2[t]:sbf')) && ((always sometimes (i1[t]:sbf = 0 && i2[t]:sbf = 1)) -> (always sometimes o1[t]:sbf = 0))" T F)
_data_game_sets(added_and_seldom_removed
	"o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | i1[t]:sbf) & i2[t]:sbf')) && ((always sometimes i2[t]:sbf = 1) -> (always sometimes o1[t]:sbf = 0))" T F)
_data_game_sets(added_and_partly_removed
	"o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | i1[t]:sbf) & i2[t]:sbf')) && ((always sometimes i2[t]:sbf != 0) -> (always sometimes o1[t]:sbf = 0))" F T)
# a nonempty set has a part that is neither empty nor all of it, for ever
_data_game_sets(split
	"always (i1[t]:sbf != 0 -> o1[t]:sbf & i1[t]:sbf != 0 && o1[t]:sbf' & i1[t]:sbf != 0)" T F)
_data_game_sets(ever_smaller
	"(always ([t > 0] -> o1[t]:sbf != 0 && o1[t]:sbf & o1[t-1]:sbf' = 0 && o1[t]:sbf != o1[t-1]:sbf)) && o1[0]:sbf = 1" T F)
_data_game_sets(ever_larger_and_all
	"(always ([t > 0] -> o1[t]:sbf != o1[t-1]:sbf && o1[t]:sbf & o1[t-1]:sbf = o1[t-1]:sbf)) && (always sometimes o1[t]:sbf = 1)" F T)
# sets beside a named one
_data_game_sets(name_kept_out
	"always (o1[t]:sbf & i1[t]:sbf = 0 && (i1[t]:sbf & {a}:sbf = 0 -> o1[t]:sbf & {a}:sbf = {a}:sbf))" T F)
_data_game_sets(name_taken
	"always (o1[t]:sbf & i1[t]:sbf = 0 && o1[t]:sbf & {a}:sbf = {a}:sbf)" F T)
_data_game_sets(names_without_a_common_part
	"always (o1[t]:sbf & {a}:sbf != 0 && o1[t]:sbf & {a'}:sbf != 0 && o1[t]:sbf & i1[t]:sbf = 0 || i1[t]:sbf | {a}:sbf = 1 || i1[t]:sbf | {a'}:sbf = 1)" T F)
_data_game_sets(name_collected
	"(always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | {a}:sbf & i1[t]:sbf))) && o1[0]:sbf = 0 && ((sometimes ([t > 0] && i1[t]:sbf = 1)) -> (sometimes o1[t]:sbf = {a}:sbf))" T F)
_data_game_sets(name_not_collected
	"(always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | {a}:sbf & i1[t]:sbf))) && o1[0]:sbf = 0 && (sometimes o1[t]:sbf = {a}:sbf)" F T)
# A run changes its sets as the formula says: a, then a | b, then without b,
# then all but b (o3 says whether b is in).
add_multiline_repl_test(ltl_data_game-sets_run_added_and_removed
	"o1\\[1\\] := a[\r\n].*o3\\[1\\] := 0.*o3\\[2\\] := 1.*o1\\[3\\] := a b'[\r\n].*o3\\[3\\] := 0.*o1\\[4\\] := b'[\r\n].*o3\\[4\\] := 0"
	STDIN "run 5 steps o1[0]:sbf = 0 && (always ([t > 0] -> o1[t]:sbf = (o1[t-1]:sbf | i1[t]:sbf) & i2[t]:sbf')) && (always (o3[t]:bv[1] = 1 <-> o1[t]:sbf & {b}:sbf = {b}:sbf)) && (always sometimes o4[t]:bv[1] = 1)\na\\n0\\nb\\n0\\n0\\nb\\n1\\nb\\nq\\n"
	FAIL_REGEX "no strategy|unrealizable|rror" REQUIRES sbf bv)
# and splits whatever the input gives into two parts, not as the step before
add_multiline_repl_test(ltl_data_game-sets_run_split
	"o3\\[0\\] := 1.*o3\\[1\\] := 1.*o3\\[2\\] := 1.*o3\\[3\\] := 0"
	STDIN "run 4 steps (always (o3[t]:bv[1] = 1 <-> (o1[t]:sbf & i1[t]:sbf != 0 && o1[t]:sbf' & i1[t]:sbf != 0 && ([t > 0] -> o1[t]:sbf != o1[t-1]:sbf)))) && (always (i1[t]:sbf != 0 -> o3[t]:bv[1] = 1)) && (always sometimes o4[t]:bv[1] = 1)\\na\\nb\\n1\\n0\\nq\\n"
	FAIL_REGEX "no strategy|unrealizable|rror" REQUIRES sbf bv)
# A quantity that only falls or only grows ends its game in one step of the
# attractor, not in one for each of its values (ltl-falling-quantity). A safety
# formula is played as a game only with ltl-safety-route game, and one that
# reads no input is decided by its satisfiability, a value at a time. The case
# checks the verdict: without the option the game gives it too.
add_repl_test(ltl_data_game-falling_grows_for_ever
	"realizable o1[0]:bv[32] = i1[0]:bv[32] && (always ([t > 0] -> o1[t]:bv[32] > o1[t-1]:bv[32]))"
	"%1: F[\r\n]" REQUIRES bv
	ENV TAU_LTL_FALLING_QUANTITY=on TAU_LTL_SAFETY_ROUTE=game)
add_repl_test(ltl_data_game-falling_may_rest
	"realizable always ([t > 0] -> o1[t]:bv[32] >= o1[t-1]:bv[32])" "%1: T[\r\n]" REQUIRES bv
	ENV TAU_LTL_FALLING_QUANTITY=on)
add_repl_test(ltl_data_game-falling_reaches_goal
	"realizable o1[0]:bv[32] = i1[0]:bv[32] && (always ([t > 0] -> o1[t]:bv[32] < o1[t-1]:bv[32] || o1[t]:bv[32] = {0}:bv[32])) && (sometimes o1[t]:bv[32] = {0}:bv[32])"
	"%1: T[\r\n]" REQUIRES bv
	ENV TAU_LTL_FALLING_QUANTITY=on)
# A step that breaks the rule loses, however many values are still to come: from
# 10 in steps of 2 there is no way to 5, from 10 in steps of 3 there is.
foreach(_step IN ITEMS "2 F" "3 T")
	string(REPLACE " " ";" _step "${_step}")
	list(GET _step 0 _by)
	list(GET _step 1 _answer)
	foreach(_way IN ITEMS on off)
	add_repl_test(ltl_data_game-counter_in_steps_of_${_by}_${_way}
		"realizable o1[0]:bv[8] = {10}:bv[8] && (always ([t > 0] -> o1[t]:bv[8] = o1[t-1]:bv[8] + {${_by}}:bv[8])) && (sometimes o1[t]:bv[8] = {5}:bv[8])"
		"%1: ${_answer}[\r\n]" REQUIRES bv
	ENV TAU_LTL_FALLING_QUANTITY=${_way})
	endforeach()
endforeach()
# the input decides when it falls, and need not
add_repl_test(ltl_data_game-falling_when_the_input_lets
	"realizable o1[0]:bv[32] = {9}:bv[32] && (always ([t > 0] -> (i1[t]:bv[1] = 1 && o1[t]:bv[32] < o1[t-1]:bv[32]) || (i1[t]:bv[1] = 0 && o1[t]:bv[32] = o1[t-1]:bv[32]))) && (sometimes o1[t]:bv[32] = {0}:bv[32])"
	"%1: F[\r\n]" REQUIRES bv
	ENV TAU_LTL_FALLING_QUANTITY=on)

# A run that is given two specifications one after the other, and a goal beside
# them that looks back two steps. The game compares none of the values it is
# given, so it must not ask whether the two are equal: these take minutes and
# gigabytes to compare.
set(_first "always ([t >= 2] -> ((((i1[t-1]:bv[1] + i2[t-1]:bv[1]) + ((i1[t-2]:bv[1] + i2[t]:bv[1]) !& (i3[t-2]:bv[1] - {1}:bv[1]))) >= {1}:bv[1] && o1[t] = {1}:bv[1]) || (((i1[t-2]:bv[1] + i2[t-2]:bv[1]) + ((i1[t-1]:bv[1] + i2[t-1]:bv[1]) !& (i3[t-2]:bv[1] - {1}:bv[1]))) < {1}:bv[1] && o1[t] = {0}:bv[1])))")
set(_second "always ([t >= 2] -> ((((i5[t-1]:bv[1] + {1}:bv[1]) > (i5[t-1]:bv[1] + {1}:bv[1]) && o1[t] = {1}:bv[1]) || ((i5[t-2]:bv[1] + {1}:bv[1]) <= (i5[t-1]:bv[1] + {1}:bv[1]) && o1[t] = {0}:bv[1])) && (o5[t]:bv[1] = ((i14[t-2]:bv[1] << {1}:bv[1]) + ((i9[t-2]:bv[1] + (i10[t]:bv[1] << {1}:bv[1])) >> {1}:bv[1])))))")
add_multiline_repl_test(ltl_data_game-values_that_are_not_compared
	"Execution step: 5.*o9\\[5\\] := "
	STDIN "i7:tau := in console\\nrun 6 steps (G (o9[t]:tau = i7[t]:tau)) && (G F (o1[t]:bv[1] = 1)) && (G ([t >= 2] -> (o1[t]:bv[1] = 1 -> o1[t-2]:bv[1] = 0)))\\n${_first}\\n${_second}\\nT\\nT\\nT\\nT\\nq\\nq\\n"
	REQUIRES bv TIMEOUT 10)

# An output that depends on two inputs reads both. The bits of i2 are read only
# where the output depends on them, so not where i1 is 0: without i1, a step
# with i1 = 1 took the edge of i1 = 0, and o1 was 0 at every step. i1 is 1 1 0
# and i2 is 3 4 3, then 1 200 1 beside a comparison that reads one bit.
function(ltl_data_game_reads_both_inputs name type test values)
	add_multiline_repl_test(ltl_data_game-output_reads_both_inputs_${name}
		"i1\\[0\\].*o1\\[0\\] := 1\n.*i1\\[1\\].*o1\\[1\\] := 0\n.*i1\\[2\\].*o1\\[2\\] := 0\n"
		STDIN "run 3 steps (always ((i1[t]:${type} = 1 && ${test}) <-> o1[t]:${type} = 1)) && (always sometimes o2[t]:sbf = 1)\\n${values}q\\nq\\n"
		FAIL_REGEX "o1\\[0\\] := 0|Error|Assertion|Aborted"
		REQUIRES bv ltlsynt)
endfunction()
ltl_data_game_reads_both_inputs(a_value sbf "i2[t]:bv[8] = {3}:bv[8]" "1\\n3\\n1\\n4\\n0\\n3\\n")
ltl_data_game_reads_both_inputs(a_value_bit "bv[1]" "i2[t]:bv[8] = {3}:bv[8]" "1\\n3\\n1\\n4\\n0\\n3\\n")
ltl_data_game_reads_both_inputs(one_bit sbf "i2[t]:bv[8] < {128}:bv[8]" "1\\n{ 1 }\\n1\\n200\\n0\\n{ 1 }\\n")
# The goal reads o5 at one step only, and the look-backs of the other streams keep steps of it
# further back, which no comparison names. Such a slot is related to nothing; asking for its
# relations read past the points of the window, and the run ended with a crash at step 0.
add_multiline_repl_test(ltl_data_game-qlt_goal_beside_look_backs_of_other_streams
	"o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*o1\\[4\\] := 1\n"
	STDIN "run 5 steps (G (i2[t]:sbf != 1:sbf -> F o5[t]:qlt = {3}:qlt)) && (G ([t > 1] -> ((i2[t-2]:sbf <= 0:sbf -> o1[t]:sbf = (o1[t-1]:sbf' | i2[t-1]:sbf)) && (!(i2[t-2]:sbf <= 0:sbf) -> o1[t]:sbf = i2[t]:sbf))))\\n1\\n0\\n0\\n1\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted"
	REQUIRES ltlsynt qlt)
