# The alternatives of a revised part are each played through their
# executable form. An alternative that holds only for some input sequences
# (the transform refutes it) is kept as a preference, and it plays only a
# move that keeps one of the executable alternatives after it able to
# answer every input. Before, such an alternative, and every middle one,
# was played by its always body alone: at a step where it solved it could
# choose an output from which no alternative goes on, and the run stopped
# at the next step although the revised specification is realizable.
include(add_repl_test)

# Two alternatives: copy i2 while it is not 0, else any nonzero value; the
# second update forbids 3 from then on and 2 at the step before. Copying
# is played as a preference, and at step 3 its always body allows o1 = 2,
# which no alternative answers at step 4. The executable form of the
# update keeps o1 at 1. Before, step 3 played 2 and step 4 found no
# solvable alternative.
add_multiline_repl_test(revision_alternatives-preference_keeps_the_update_answerable
	"Execution step: 3\n.*o1\\[3\\] *:= (\\{ 1 \\}|1)\n.*Execution step: 5\n.*o1\\[5\\] *:= "
	STDIN "run 6 steps G (u[t] = i1[t] && o1[t]:bv[2] = i2[t]:bv[2]) .\\nG (o1[t]:bv[2] != {0}:bv[2])\\n{3}:bv[2]\\nG (o1[t]:bv[2] != {3}:bv[2] && o1[t-1]:bv[2] != {2}:bv[2])\\n{3}:bv[2]\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nF\\n{3}:bv[2]\\nq\\nq\\n"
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
	STDIN "run 6 steps G (u[t] = i1[t] && o1[t]:bv[2] = i2[t]:bv[2]) .\\nG (o1[t]:bv[2] != {2}:bv[2])\\n{1}:bv[2]\\nG (o1[t-1]:bv[2] != {3}:bv[2] && o1[t]:bv[2] != {0}:bv[2] && (o1[t]:bv[2] != {1}:bv[2] || i2[t]:bv[2] = {1}:bv[2]))\\n{1}:bv[2]\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nF\\n{1}:bv[2]\\nq\\nq\\n"
	FAIL_REGEX "no solvable alternative|o1\\[[345]\\] *:= 3|Error|Assertion|Aborted"
	REQUIRES bv)
