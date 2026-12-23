# The alternatives of a revised part are each played through their
# executable form. An alternative that holds only for some input sequences
# (the transform refutes it) is kept as a preference, and it plays only a
# move that keeps one of the executable alternatives after it able to
# answer every input. Before, such an alternative, and every middle one,
# was played by its always body alone: at a step where it solved it could
# choose an output from which no alternative goes on, and the run stopped
# at the next step although the revised specification is realizable.
# Updates that are rules or choices are kept as such (revision-by-rules). The option
# is off where the alternatives themselves are the subject.
include(add_repl_test)

# Two alternatives: copy i2 while it is not 0, else any nonzero value; the
# second update forbids 3 from then on and 2 at the step before. With i2 at
# 3 the running specification plays the copy, which has no solution with the
# second update, so that update alone is played (README, Pointwise revision
# details). Its always body allows o1 = 2 at step 3, which nothing answers at
# step 4; its executable form keeps o1 at 0 or 1. Before, step 3 played 2 and
# step 4 found no solvable alternative.
add_multiline_repl_test(revision_alternatives-preference_keeps_the_update_answerable
	"Execution step: 3\n.*o1\\[3\\] *:= (\\{ 1 \\}|0|1)\n.*Execution step: 5\n.*o1\\[5\\] *:= "
	STDIN "set revision-by-rules off\\nrun 6 steps G (u[t] = i1[t] && o1[t]:bv[2] = i2[t]:bv[2]) .\\nG (o1[t]:bv[2] != {0}:bv[2])\\n{3}:bv[2]\\nG (o1[t]:bv[2] != {3}:bv[2] && o1[t-1]:bv[2] != {2}:bv[2])\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nq\\nq\\n"
	FAIL_REGEX "no solvable alternative|o1\\[3\\] *:= 2|Error|Assertion|Aborted"
	REQUIRES bv)

# Three alternatives: the copy and o1 != 2, each with the second update,
# and the second update alone, which forbids 0 and 3 from then on, 3 at the
# step before, and 1 unless i2 is 1. The first two hold for some input
# sequences only. At step 3 the first one's always body allows o1 = 3,
# which none answers at step 4. Before, step 3 played 3 and step 4 found
# no solvable alternative.
add_multiline_repl_test(revision_alternatives-three_alternatives_keep_running
	"Updated specification[^\n]*\\|\\| always[^\n]*\\|\\| always[^\n]*\n.*Execution step: 5\n.*o1\\[5\\] *:= "
	STDIN "set revision-by-rules off\\nrun 6 steps G (u[t] = i1[t] && o1[t]:bv[2] = i2[t]:bv[2]) .\\nG (o1[t]:bv[2] != {2}:bv[2])\\n{1}:bv[2]\\nG (o1[t-1]:bv[2] != {3}:bv[2] && o1[t]:bv[2] != {0}:bv[2] && (o1[t]:bv[2] != {1}:bv[2] || i2[t]:bv[2] = {1}:bv[2]))\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nq\\nq\\n"
	FAIL_REGEX "no solvable alternative|o1\\[[345]\\] *:= 3|Error|Assertion|Aborted"
	REQUIRES bv)

# An alternative that tests an input, `i2[t] = 7 || i2[t] = 5` of the first one
# here, reads that input: the input is no definition the step may substitute
# away. Before, the step did not read i2 at step 2, the solver returned
# a value of i2[2] to write, and the run stopped with "failed to find
# the output stream". The step reads i2 = 9 there, and the second
# alternative writes 5 or 7. At step 3 the first one copies i2 = 5. (With the
# update o1 = 7 alone the first alternative would add nothing, and leave.)
add_multiline_repl_test(revision_alternatives-input_test_reads_the_input
	"Updated specification[^\n]*\\|\\| always[^\n]*\n.*o1\\[2\\] *:= [57]\n.*Execution step: 3\n.*o1\\[3\\] *:= 5"
	STDIN "set revision-by-rules off\\nrun 4 steps always (u[t] = i1[t] && o1[t]:bv[4] = i2[t]:bv[4])\\nF\\n{5}\\nalways (o1[t]:bv[4] = {7} || o1[t]:bv[4] = {5})\\n{5}\\nF\\n{9}\\nF\\n{5}\\nq\\nq\\n"
	FAIL_REGEX "failed to find the output stream|internal error|no solvable alternative|Assertion|Aborted|core dumped"
	REQUIRES bv)

# The same shape over tau keeps its answer: the step reads i2 at every
# step and the run goes on.
add_multiline_repl_test(revision_alternatives-input_test_reads_the_input_tau
	"Updated specification[^\n]*\n.*Execution step: 3\n.*o1\\[3\\] *:= "
	STDIN "set revision-by-rules off\\nrun 4 steps always (u[t] = i1[t] && o1[t] = i2[t])\\nF\\nF\\nalways o1[t] = 1\\nF\\nF\\nF\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "failed to find the output stream|internal error|no solvable alternative|Assertion|Aborted|core dumped")

# A rule that says what o5 is for every value of i12, replaced again and again:
# the last one alone is the specification. Each revision kept the rules before
# it, and the specification grew by a factor of 1.84: the sixth had 5239
# characters.
set(_replaced "")
foreach(_k RANGE 1 6)
	string(APPEND _replaced "always (i12[t]:bv[16] = {${_k}}:bv[16] ? o5[t]:bv[24] = {${_k}}:bv[24] : o5[t]:bv[24] = {0}:bv[24])\\n")
	if(_k GREATER 1)
		math(EXPR _before "${_k} - 1")
		string(APPEND _replaced "${_before}\\n")
	endif()
endforeach()
foreach(_way IN ITEMS on off)
add_multiline_repl_test(revision_alternatives-a_replaced_rule_leaves_${_way}
	"o5\\[2\\] := 2.*Updated specification \\([12][0-9][0-9] chars\\).*o5\\[6\\] := 6"
	STDIN "set revision-by-rules ${_way}\\nrun 7 steps always u[t] = i1[t]\\n${_replaced}F\\n6\\nq\\nq\\n"
	FAIL_REGEX "Updated specification \\(([3-9][0-9][0-9]|[0-9][0-9][0-9][0-9]+) chars\\)|Error|Assertion|Aborted"
	REQUIRES bv)
endforeach()
# Two rules about different inputs both stay in force: at step 3 the first one
# gives way to the second, and at step 4 it holds again.
add_multiline_repl_test(revision_alternatives-a_rule_in_force_stays
	"o5\\[3\\] := 3.*o5\\[4\\] := 2"
	STDIN "run 5 steps always u[t] = i1[t]\\nalways (i12[t]:bv[16] = {5}:bv[16] -> o5[t]:bv[24] = {2}:bv[24])\\nalways (i13[t]:bv[16] = {5}:bv[16] -> o5[t]:bv[24] = {3}:bv[24])\\n0\\nF\\n0\\n0\\nF\\n5\\n5\\nF\\n5\\n0\\nq\\nq\\n"
	FAIL_REGEX "Error|Assertion|Aborted" REQUIRES bv)

# A rule for the next step only, sent at every step. Once its step is over it says
# nothing, and o1 = i2 is the rule again: i2 is 1 at each even step and 0 at each odd
# one, the updates ask the opposite at steps 1 to 6, and step 7 follows i2.
foreach(_way IN ITEMS on off)
add_multiline_repl_test(revision_alternatives-a_rule_for_one_step_leaves_${_way}
	"o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 0.*o1\\[5\\] := 1.*o1\\[6\\] := 0.*o1\\[7\\] := 0"
	STDIN "set revision-by-rules ${_way}\\nrun 8 steps always (u[t] = i1[t] && o1[t]:bv[1] = i2[t]:bv[1])\\nalways ([t = 0] -> o1[t]:bv[1] = 1)\\n1\\nalways ([t = 0] -> o1[t]:bv[1] = 0)\\n0\\nalways ([t = 0] -> o1[t]:bv[1] = 1)\\n1\\nalways ([t = 0] -> o1[t]:bv[1] = 0)\\n0\\nalways ([t = 0] -> o1[t]:bv[1] = 1)\\n1\\nalways ([t = 0] -> o1[t]:bv[1] = 0)\\n0\\nF\\n1\\nF\\n0\\nq\\nq\\n"
	FAIL_REGEX "Updated specification \\(([4-9][0-9][0-9]|[0-9][0-9][0-9][0-9]+) chars\\)|Error|Assertion|Aborted"
	REQUIRES bv)
endforeach()
# No rule of an update speaks at every step, but the two together do: nothing older can
# speak again, so the text stays as long as after the first of them.
add_multiline_repl_test(revision_alternatives-cases_that_cover_every_step_end_the_older_rules
	"o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 0.*o1\\[5\\] := 1"
	STDIN "run 6 steps always (u[t] = i1[t] && o1[t]:bv[1] = i2[t]:bv[1])\\nalways ((i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0) && (i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 1))\\n1\\nalways ((i2[t]:bv[1] = 1 -> o1[t]:bv[1] = i3[t]:bv[1]) && (i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 0))\\n0\\nalways ((i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0) && (i2[t]:bv[1] = 0 -> o1[t]:bv[1] = 1))\\n0\\n0\\nF\\n0\\n0\\nF\\n1\\n0\\nF\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "Updated specification \\(([3-9][0-9][0-9]|[0-9][0-9][0-9][0-9]+) chars\\)|Error|Assertion|Aborted"
	REQUIRES bv)
