#
# Runs that keep specifications as tau values. The step of such a run
# decides the values it compares, and that decision brings large formulas
# to normal form; a run of a few steps must still finish.
#

include(add_repl_test)

# The running specification is stored by an update and compared at every
# step with a specification of its own (o3 tells whether the two exclude
# each other). After the inputs 0 1 2 0 3 the step decides a disjunctive
# normal form of more than a hundred thousand paths; reducing it took
# minutes, and the run did not reach its last step.
#
# The case is a speed test: an optimized build runs the six steps in well
# under a minute, and the case fails when they take more than three. It
# does not read the value of o3[5]; the unit tests of the path reductions
# (test_normal_forms) check that they keep every answer.
set(_quoted_spec "G((i1[t]:bv[2] = {1}:bv[2] -> u[t] = { o1[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = {2}:bv[2] -> u[t] = this[t]) && (i1[t]:bv[2] = 1 -> u[t] = { o2[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = 0 -> u[t] = 0) && ((o3[t]:bv[1] = 1) <-> (this[t] & { G(o1[t]:bv[1] & o2[t]:bv[1] = 0) }:tau = 0)))")
add_multiline_repl_test(run_cmd-quoted_spec_compared_each_step
	"o3\\[5\\] := [01][\r\n]"
	STDIN "run 6 steps ${_quoted_spec}.\\n0\\n1\\n2\\n0\\n3\\n0\\nq\\n"
	TIMEOUT 180 REQUIRES ltlsynt bv)
