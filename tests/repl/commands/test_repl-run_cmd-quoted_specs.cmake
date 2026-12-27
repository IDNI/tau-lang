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
# under a minute, and the case fails when they take more than three. It also
# reads every answer. Each step puts the values played so far into its
# constraint, and the equation u[t] = this[t] then compares two
# specifications. Only the step where i1 is 2 needs it decided; at the
# other steps the disjunct i1[t] != {2} is true, and comparing the two
# specifications there is wasted work. At step 2 the equation is decided
# and the update is taken. o3 is 1 only at step 5, where the
# specification holds o1[5] = 1 and o2[5] = 1, which G(o1[t] & o2[t] = 0)
# excludes.
set(_quoted_spec "G((i1[t]:bv[2] = {1}:bv[2] -> u[t] = { o1[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = {2}:bv[2] -> u[t] = this[t]) && (i1[t]:bv[2] = 1 -> u[t] = { o2[0]:bv[1] = 1 }:tau) && (i1[t]:bv[2] = 0 -> u[t] = 0) && ((o3[t]:bv[1] = 1) <-> (this[t] & { G(o1[t]:bv[1] & o2[t]:bv[1] = 0) }:tau = 0)))")
add_multiline_repl_test(run_cmd-quoted_spec_compared_each_step
	"o3\\[0\\] := 0[\r\n].*o3\\[1\\] := 0[\r\n].*o3\\[2\\] := 0[\r\n].*o3\\[3\\] := 0[\r\n].*o3\\[4\\] := 0[\r\n].*o3\\[5\\] := 1[\r\n]"
	STDIN "run 6 steps ${_quoted_spec}.\\n0\\n{1}\\n2\\n0\\n3\\n0\\nq\\n"
	TIMEOUT 180 REQUIRES ltlsynt bv)

# A stream that only a quoted update reads, at a fixed step (`i2[-1]`, the
# step before the one the update takes effect at), is asked at every step and
# recorded, so the update finds its value. The specification itself never
# names i2, and the update used to be refused with an invalid memory access.
# Step 0 gives both inputs 1, so i1 fires the update whichever input is asked
# first; the later steps give 0 to both.
add_multiline_repl_test(run_cmd-quoted_update_reads_input_before_its_step
	"Updated specification"
	STDIN "run 3 steps G((i1[t]:bv[1] = 1 -> u[t] = { F(o2[t]:bv[1] = i2[-1]:bv[1]) }:tau) && (i1[t]:bv[1] = 0 -> u[t] = 0)).\\n1\\n1\\n0\\n0\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|invalid memory access|no update was performed"
	REQUIRES ltlsynt bv)

# A run whose update quotes the running specification: o2 is 0 until the
# update at step 0 makes it 1 at step 1, and the update of step 1 (the
# specification of step 0, through o1[-1]) makes it 0 again. Checking the
# update asks whether a disjunction of two always statements, one of which
# reads the input `this`, is satisfiable. Without Spot the game that
# decides such a disjunction cannot run, and the check found no verdict:
# every update was dropped and o2 stayed 0. A disjunct satisfiable alone
# decides it without the game, so the run is the same with and without
# Spot.
set(_quoted_update_spec "G( o1[t]:tau = this[t]:tau && o2[t]:bv[1] = 0 && u[t] = { always (o2[t]:bv[1] = 1 && u[t] = o1[-1]:tau) }:tau )")
set(_quoted_update_outputs "o2\\[0\\] := 0[\r\n].*o2\\[1\\] := 1[\r\n].*o2\\[2\\] := 0[\r\n]")
set(_quoted_update_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|no update was performed")
add_repl_test(run_cmd-quoted_update_of_the_running_spec
	"run 3 steps ${_quoted_update_spec}."
	"${_quoted_update_outputs}"
	FAIL_REGEX "${_quoted_update_fail}"
	TIMEOUT 240 REQUIRES ltlsynt bv)
# The same run with no Spot to find (as test_repl-api_path_cmd.cmake hides it).
set(_quoted_no_spot_path /nonexistent-dir-without-spot)
if(CMAKE_CROSSCOMPILING_EMULATOR AND WIN32 AND NOT CMAKE_HOST_WIN32)
	list(GET CMAKE_CROSSCOMPILING_EMULATOR 0 _emulator)
	find_program(_emulator_path "${_emulator}" NO_CACHE)
	if(_emulator_path)
		cmake_path(GET _emulator_path PARENT_PATH _emulator_dir)
		string(APPEND _quoted_no_spot_path ":${_emulator_dir}")
	endif()
endif()
add_raw_repl_test(run_cmd-quoted_update_of_the_running_spec_without_spot
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_quoted_no_spot_path} ${TAU_RUN} -e \"run 3 steps ${_quoted_update_spec}.\""
	"${_quoted_update_outputs}"
	FAIL_REGEX "${_quoted_update_fail}"
	TIMEOUT 240 REQUIRES bv)
# The question of that check alone: the first disjunct is satisfiable, so
# the disjunction is, with no game to ask.
add_raw_repl_test(sat-always_disjunction_over_input_without_spot
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_quoted_no_spot_path} ${TAU_RUN} -e \"sat (always (o1[t]:tau = this[t]:tau && o2[t]:bv[1] = 0)) || (always (o2[t]:bv[1] = 1))\""
	": T"
	FAIL_REGEX "no verdict is given|UNKNOWN|Aborted|core dumped"
	REQUIRES bv)
