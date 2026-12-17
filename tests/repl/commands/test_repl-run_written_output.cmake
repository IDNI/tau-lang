# run: an output written in the specification gets a value
include(add_repl_test)

# A stream the user wrote is an output of the run, also when its constraint
# holds for every value and the normalization drops it: `o1[t] <= 1` of a
# bv[1] o1. It gets a value at every step by the rule of any output its
# clause leaves free: 0. Without it the run printed "currently no output is
# specified" at every step and no o1, while sat and realizable answer T.
add_repl_test(run_written_output-typed_tautology_keeps_the_output
	"run 2 steps G (o1[t]:bv[1] <= 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv)
# the same with the type given by a declaration of the stream
add_repl_test(run_written_output-declared_tautology_keeps_the_output
	"o1:bv[1] := out console. run 2 steps G (o1[t] <= 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	FAIL_REGEX "currently no output is specified|Error" REQUIRES bv)
# beside a constrained output: o1 gets 0 ...
add_repl_test(run_written_output-tautology_beside_a_constraint
	"run 2 steps G (o1[t]:bv[1] <= 1 && o2[t]:bv[1] = 1)."
	"o1\\[0\\] := 0.*o1\\[1\\] := 0"
	REQUIRES bv)
# ... and the constrained o2 keeps its value 1
add_repl_test(run_written_output-constraint_beside_a_tautology
	"run 2 steps G (o1[t]:bv[1] <= 1 && o2[t]:bv[1] = 1)."
	"o2\\[0\\] := 1.*o2\\[1\\] := 1"
	REQUIRES bv)
