#
# A revision reads the run before it. A specification is anchored at step 0,
# and an update floats: it holds from the step it takes effect at, and its
# past operators (`O`, `H`, `S`, `T`) read the steps the run played before
# that step, as its lookbacks do. A past operator of the running
# specification keeps reading the steps since that specification started.
# An update that depends on a comparison that reads a step before step 0, or a
# sample the run does not have, is refused, as a specification is, and the run
# goes on. A time
# constraint reads the clock of its formula, which for an update counts the
# step it takes effect at as 0. Every case below runs a data game, whose
# update is written to `u` at one step and takes effect at the next.
#

include(add_repl_test)

# revision_reads_history(<name> <spec> <steps> <input lines> <pass> [<fail>]):
# `run <steps> steps <spec>` with the input lines <input lines> writes
# <pass>, and never anything that matches <fail> or an error.
function(revision_reads_history name spec steps inputs pass)
	set(fail "Error|not executable")
	if(ARGC GREATER 5)
		set(fail "${ARGV5}|${fail}")
	endif()
	add_multiline_repl_test(revision_reads_history-${name} "${pass}"
		STDIN "run ${steps} steps ${spec}.\\n${inputs}q\\nq\\n"
		FAIL_REGEX "${fail}" REQUIRES ltlsynt bv)
endfunction()

set(_u "(G (u[t] = i1[t]))")
set(_o1 "(G (o1[t]:bv[1] = i2[t]:bv[1]))")
set(_o4 "(G (o4[t]:bv[1] = i3[t]:bv[1]))")
set(_once_i2 "G((o2[t]:bv[1] = 1) <-> O(i2[t]:bv[1] = 1))")

# i2 is 1 at step 0, so `O (i2 = 1)` holds at every later step, and the
# update asks o2 = 1 from step 2 on. Read from step 2 alone, it held o2 at 0.
revision_reads_history(once_reads_step_before
	"${_u} && ${_o1}" 4 "F.\\n1\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# Control: i2 is 0 before the update, which reads nothing more from those
# steps than a run started at step 2 would. o2 follows i2 from step 3.
revision_reads_history(once_with_nothing_before
	"${_u} && ${_o1}" 4 "F.\\n0\\n${_once_i2}.\\n0\\nF.\\n0\\nF.\\n1\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 1"
	"no update was performed")

# The running clause `G (o2 = 1 || !O (F (o3 = 1)))` is kept by the update.
# o3 is 1 at step 0, so `F (o3 = 1)` held there, `O (F (o3 = 1))` holds at
# every later step, and o2 stays 1 after the revision. Started afresh at
# step 2, the clause let o2 be 0 once o3 stayed 0.
revision_reads_history(running_once_eventually_kept
	"${_u} && (o3[0]:bv[1] = 1) && G((o2[t]:bv[1] = 1) || !O(F(o3[t]:bv[1] = 1)))"
	4 "F.\\nG(o5[t]:bv[1] = 0).\\nF.\\nF.\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# the same with a past operator over the present: o3 is i2, 1 at step 0
revision_reads_history(running_once_kept
	"${_u} && (G (o3[t]:bv[1] = i2[t]:bv[1])) && G((o2[t]:bv[1] = 1) || !O(o3[t]:bv[1] = 1))"
	4 "F.\\n1\\nG(o5[t]:bv[1] = 0).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# psi is `(i2 = 1) && G (i3 = 0)`
set(_once_until_quiet
	"G((o2[t]:bv[1] = 1) || !O((i2[t]:bv[1] = 1) && G(i3[t]:bv[1] = 0)))")

# i2 is 1 at step 0 and i3 is 0 at steps 0 and 1: `O psi` holds from step 2
# on exactly when i3 stays 0 from then on, which no step knows, so o2 is 1
# while i3 is 0. Started at step 2 the update reads psi only from there on;
# the game then refused it.
revision_reads_history(once_left_open_by_steps_before
	"${_u} && ${_o1} && ${_o4}" 4
	"F.\\n1\\n0\\n${_once_until_quiet}.\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# i3 is 1 at step 0, so psi held at no step before the update, which then
# starts as a specification at step 0 does: `G (psi -> G (o2 = 1))`, which
# leaves o2 free while i2 stays 0, and the revision is made. Started at
# step 2 with the past operator played as written, the game refused it.
revision_reads_history(once_settled_by_steps_before
	"${_u} && ${_o1} && ${_o4}" 4
	"F.\\n1\\n1\\n${_once_until_quiet}.\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"Updated specification.*Execution step: 3"
	"no update was performed")

# A specification that a revision installed reads the steps since the
# revision. The first update, at step 2, reads `(i3 = 1) S (i2 = 1)` with
# i2 = 1 at step 0 and i3 = 1 at step 1, so it holds while i3 stays 1. The
# second update, at step 4, keeps it, and it holds at step 4 too, since i3
# has been 1 at every step since 1; it fails at step 5, when i3 is 0.
revision_reads_history(second_revision_reads_since_first
	"${_u} && ${_o1} && ${_o4}" 6
	"F.\\n1\\n0\\nG((o2[t]:bv[1] = 1) <-> ((i3[t]:bv[1] = 1) S (i2[t]:bv[1] = 1))).\\n0\\n1\\nF.\\n0\\n1\\nG(o5[t]:bv[1] = 0).\\n0\\n1\\nF.\\n0\\n1\\nF.\\n0\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o2\\[4\\] := 1\n.*o2\\[5\\] := 0"
	"no update was performed")

# A value the steps before leave open is read at its own step. The first
# update, at step 2, finds psi held open at step 0 by i3 = 0 at steps 0 and
# 1, and asks o2 = 1 while i3 stays 0. i3 is 1 at step 3, which settles psi
# false at step 0. The second update, at step 5, keeps the clause, which
# leaves o2 free then. Read at step 5, `G (i3 = 0)` held again, and the
# clause asked o2 = 1.
revision_reads_history(open_value_read_at_its_step
	"${_u} && ${_o1} && ${_o4}" 7
	"F.\\n1\\n0\\n${_once_until_quiet}.\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n1\\nG(o5[t]:bv[1] = 0).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[5\\] := 0\n.*o2\\[6\\] := 0"
	"o2\\[[56]\\] := 1|no update was performed")

# A lookback in the update: `O ((i2[t-1] = 1) && G (i3 = 0))` holds from
# step 2 on while i3 stays 0, since i2 is 1 at step 0, so the update is
# accepted and o2 is 1 at steps 2 to 4. A formula with a lookback keeps its
# root always from the identities of rewrite_past_over_future, so the past
# tester decides it. The formula reads that operator negated, so the system
# bounds the tester from one side and needs no prediction of i3: the two
# bounds agree.
revision_reads_history(lookback_beside_past_over_future
	"${_u} && ${_o1} && ${_o4}" 5
	"F.\\n1\\n0\\nG((o2[t]:bv[1] = 1) || !O((i2[t-1]:bv[1] = 1) && G(i3[t]:bv[1] = 0))).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1\n.*o2\\[4\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed|its two bounds differ|no solvable alternative")

# `O (i2[t-1] != 1)` reads i2 at step -1 at step 0, where no step exists, and
# i2 is 1 at every step, so whether it holds depends on that read alone: the
# update is refused, the warning names the read, and the run goes on without
# it. It was applied, with a value for that read which nobody had given.
set(_no_step "a past operator of the update depends on i2 at step -1, which does not exist: guard the read [^\n]*star it, as in i2\\[t-1\\*\\][^\n]*\n.*no update was performed.*Execution step: 3")
set(_no_o2 "o2\\[[0-9]+\\] :=|Updated specification")
revision_reads_history(not_equal_before_step_0
	"${_u} && ${_o1}" 4
	"F.\\n1\\nG((o2[t]:bv[1] = 1) <-> O(i2[t-1]:bv[1] != 1)).\\n1\\nF.\\n1\\nF.\\n1\\n"
	"${_no_step}" "${_no_o2}")

# the same condition written otherwise is refused as well
foreach(_c "i2[t-1]:bv[1] = 0" "!(i2[t-1]:bv[1] = 1)" "i2[t-1]:bv[1] < 1")
	string(MAKE_C_IDENTIFIER "${_c}" _n)
	revision_reads_history(spelled_${_n} "${_u} && ${_o1}" 4
		"F.\\n1\\nG((o2[t]:bv[1] = 1) <-> O(${_c})).\\n1\\nF.\\n1\\nF.\\n1\\n"
		"${_no_step}" "${_no_o2}")
endforeach()

# the same for an order, `i2[t-1] >= 2` with i2 = 0 at every step
revision_reads_history(order_before_step_0
	"${_u} && (G (o1[t]:bv[8] = i2[t]:bv[8]))" 4
	"F.\\n0\\nG((o2[t]:bv[1] = 1) <-> O(i2[t-1]:bv[8] >= { 2 }:bv[8])).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"${_no_step}" "${_no_o2}")

# Two spellings of one condition over bv[2] get one answer.
set(_o1_bv2 "(G (o1[t]:bv[2] = i2[t]:bv[2]))")
foreach(_case
	"negated;i2[t-1]:bv[2] != { 1 }:bv[2]"
	"spelled_out;i2[t-1]:bv[2] = 0 || i2[t-1]:bv[2] = { 2 }:bv[2] || i2[t-1]:bv[2] = { 3 }:bv[2]")
	list(GET _case 0 _name)
	list(GET _case 1 _read)
	revision_reads_history(before_step_0_${_name}
		"${_u} && ${_o1_bv2}" 4
		"F.\\n{1}\\nG((o2[t]:bv[1] = 1) <-> O(${_read})).\\n{1}\\nF.\\n{1}\\nF.\\n{1}\\n"
		"${_no_step}" "${_no_o2}")
endforeach()

# Such a read that decides nothing refuses nothing: i2 is 1 at step 0, which
# `O (i2[t-1] = 1)` reads at step 1, so it holds from there on whatever stood
# before step 0.
revision_reads_history(before_step_0_settled
	"${_u} && ${_o1}" 4
	"F.\\n1\\nG((o2[t]:bv[1] = 1) <-> O(i2[t-1]:bv[1] = 1)).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# What the warning advises. `[t >= 0]` inside the operator keeps it to the
# steps of the update: i2 is 1 at every step, so `i2 != 1` holds at none.
revision_reads_history(before_step_0_guarded
	"${_u} && ${_o1}" 4
	"F.\\n1\\nG((o2[t]:bv[1] = 1) <-> O([t >= 0] && i2[t-1]:bv[1] != 1)).\\n1\\nF.\\n1\\nF.\\n1\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 0"
	"o2\\[[0-9]+\\] := 1|no update was performed")
# The star makes the comparison true at step 0, which is a step before the
# update: a witness of `O (i2[t-1*] = 1)`, though i2 is 0 at every step. Its
# negation is false there: i2 is 1 at every step, and `!(i2[t-1*] = 1)` holds
# at none. Both were read as without the star.
revision_reads_history(before_step_0_starred
	"${_u} && ${_o1}" 4
	"F.\\n0\\nG((o2[t]:bv[1] = 1) <-> O(i2[t-1*]:bv[1] = 1)).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")
revision_reads_history(before_step_0_starred_and_negated
	"${_u} && ${_o1_bv2}" 4
	"F.\\n{1}\\nG((o2[t]:bv[1] = 1) <-> O(!(i2[t-1*]:bv[2] = { 1 }:bv[2]))).\\n{1}\\nF.\\n{1}\\nF.\\n{1}\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 0"
	"o2\\[[0-9]+\\] := 1|no update was performed")

# A time constraint in the update reads its clock, which counts step 2 as 0:
# step 0 of the run is -2 on it, where `t < 1` holds and i2 is 1, so
# `O ([t < 1] && (i2 = 1))` holds from step 2 on. Read from step 2 alone, it
# held o2 at 0.
revision_reads_history(time_constraint_on_update_clock
	"${_u} && ${_o1}" 4
	"F.\\n1\\nG((o2[t]:bv[1] = 1) <-> O([t < 1] && (i2[t]:bv[1] = 1))).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[2\\] := 1\n.*o2\\[3\\] := 1"
	"o2\\[[0-9]+\\] := 0|no update was performed")

# i9 is new to the run, which has no value of it before step 2. It can have
# had any there, so while i9 is 0 from then on, `O (i9 != 0)` is T for one of
# them and F for another. No o2 fits both, and the update is refused.
# Kept to the steps of the update it is accepted: i9 is 0 at step 2 and 1 at
# step 3.
revision_reads_history(stream_new_to_run
	"${_u} && ${_o1}" 4
	"F.\\n0\\nG(((o2[t]:bv[1] = 1) <-> O(i9[t]:bv[1] != 0)) && (o3[t]:bv[1] = i9[t]:bv[1])).\\n0\\nF.\\n0\\nF.\\n0\\n"
	"reads an input at a step at which the run did not read it, and no output fits every value it may have had there: guard the read inside the past operator, as in O\\(\\[t >= 0\\] && [^\n]*no update was performed \\(value=i9\\[[01]\\][^\n]*\n.*Execution step: 3"
	"${_no_o2}")
revision_reads_history(stream_new_to_run_guarded
	"${_u} && ${_o1}" 4
	"F.\\n0\\nG(((o2[t]:bv[1] = 1) <-> O([t >= 0] && i9[t]:bv[1] != 0)) && (o3[t]:bv[1] = i9[t]:bv[1])).\\n0\\nF.\\n0\\n0\\nF.\\n0\\n1\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 1"
	"no update was performed")

# Read two steps back, the first two steps of the update reach steps that do not exist; the message ('depends on i9 at step -2') names the guard `[t >= 2]`, which stands inside the past operator., which stands inside the past operator. With it,
# written `[t > 1]`, o2 follows i9[2] = 1 from step 4 on.
revision_reads_history(stream_new_to_run_two_steps_back
	"${_u} && ${_o1}" 5
	"F.\\n0\\nG(((o2[t]:bv[1] = 1) <-> O(i9[t-2]:bv[1] != 0)) && (o3[t]:bv[1] = i9[t]:bv[1])).\\n0\\nF.\\n0\\nF.\\n0\\nF.\\n0\\n"
	"depends on i9 at step -2, which does not exist: guard the read inside the past operator, as in O\\(\\[t >= 2\\] && [^\n]*\n[^\n]*no update was performed.*Execution step: 4"
	"${_no_o2}")
revision_reads_history(stream_new_to_run_two_steps_back_guarded
	"${_u} && ${_o1}" 5
	"F.\\n0\\nG(((o2[t]:bv[1] = 1) <-> O([t > 1] && i9[t-2]:bv[1] != 0)) && (o3[t]:bv[1] = i9[t]:bv[1])).\\n0\\nF.\\n0\\n1\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 0\n.*o2\\[4\\] := 1"
	"no update was performed")

# A fixed position in an update counts from the step it takes effect at:
# at step 4, i2[-3] is i2 at step 1, which is 1. The running specification
# reads no step before the current one, so the interpreter's memory no longer
# holds that row; the run's history does, and O (i2[-3] = 1) holds.
revision_reads_history(once_reads_fixed_step_left_memory
	"${_u} && ${_o1}" 5
	"F.\\n0\\nF.\\n1\\nF.\\n0\\nG((o2[t]:bv[1] = 1) <-> O(i2[-3]:bv[1] = 1)).\\n0\\nF.\\n0\\n"
	"Updated specification[^\n]*\n.*o2\\[4\\] := 1[\r\n]"
	"no update was performed|UNKNOWN|o2\\[[0-3]\\] :=")

# The same operators in an update that reads ahead, written at step 1 and holding
# from step 2: `o2[t+1] = 1` exactly when i2 was 1 at a step up to t. i2[0] = 1,
# so o2 is 1 at steps 3 and 4.
revision_reads_history(read_ahead_once_reads_step_before
	"${_u} && ${_o1}" 5
	"F.\\n1\\nG((o2[t+1]:bv[1] = 1) <-> O(i2[t]:bv[1] = 1)).\\n0\\nF.\\n0\\nF.\\n0\\nF.\\n0\\n"
	"o2\\[3\\] := 1\n.*o2\\[4\\] := 1"
	"o2\\[[34]\\] := 0|no update was performed")
# i2[0] = 0, so i2 was not 1 at every step.
revision_reads_history(read_ahead_historically_reads_step_before
	"${_u} && ${_o1}" 5
	"F.\\n0\\nG((o2[t+1]:bv[1] = 1) <-> H(i2[t]:bv[1] = 1)).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\n"
	"o2\\[3\\] := 0\n.*o2\\[4\\] := 0"
	"o2\\[[34]\\] := 1|no update was performed")
# i2 is 1 at every step. Written at step 0 and at step 2, the update reads no
# step before 0: the shifted `i2[t-1] != 1` is true at step 0, and is no witness.
revision_reads_history(read_ahead_once_reads_no_step_before_0
	"${_u} && ${_o1}" 4
	"G((o2[t+1]:bv[1] = 1) <-> O(i2[t]:bv[1] != 1)).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\n"
	"o2\\[2\\] := 0\n.*o2\\[3\\] := 0"
	"o2\\[[23]\\] := 1|no update was performed")
revision_reads_history(read_ahead_once_reads_no_step_before_0_later
	"${_u} && ${_o1}" 6
	"F.\\n1\\nF.\\n1\\nG((o2[t+1]:bv[1] = 1) <-> O(i2[t]:bv[1] != 1)).\\n1\\nF.\\n1\\nF.\\n1\\nF.\\n1\\n"
	"o2\\[4\\] := 0\n.*o2\\[5\\] := 0"
	"o2\\[[45]\\] := 1|no update was performed")
# The left side of a since: i3 is 0 at step 1, after the i2[0] = 1, so only the
# i2[2] = 1 counts, for t = 2, and i3[3] = 0 ends it.
revision_reads_history(read_ahead_since_reads_steps_before
	"${_u} && ${_o1} && ${_o4}" 5
	"F.\\n1\\n1\\nG((o2[t+1]:bv[1] = 1) <-> ((i3[t]:bv[1] = 1) S (i2[t]:bv[1] = 1))).\\n0\\n0\\nF.\\n1\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"o2\\[3\\] := 1\n.*o2\\[4\\] := 0"
	"no update was performed")

# Control: a specification run from step 0 reads no step before it.
add_multiline_repl_test(revision_reads_history-anchored_run_unchanged
	"o2\\[0\\] := 0\n.*o2\\[1\\] := 1\n.*o2\\[2\\] := 1"
	STDIN "run 3 steps ${_once_i2}.\\n0\\n1\\n0\\nq\\n"
	FAIL_REGEX "Error|not executable" REQUIRES ltlsynt bv)

# The step that writes an update to `u` does not decide it. A value of `u`
# with a past operator has a program or not only with the steps before the
# step it takes effect at, which the revision reads; decided from step 0,
# as a specification is, it was refused (u solved to 0) or, for a past
# operator over a future operand, UNKNOWN. Each update below is written at
# step 2 and takes effect at step 3. psi is `(i2 = 1) && F (i3 = 1)`.
set(_u24 "${_u} && ${_o1} && ${_o4}")
set(_psi "(i2[t]:bv[1] = 1) && F(i3[t]:bv[1] = 1)")
set(_not_1 "o2\\[[0-9]+\\] := 0|no update was performed|UNKNOWN")
set(_not_unsat "o2\\[[0-9]+\\] :=|Updated specification|UNKNOWN")

# _steps(<var> <o1> <o4> <o2>): what steps 0 to 4 print, in order, when the
# update written at step 2 is played from step 3 (<o2> the value of o2 at
# steps 3 and 4) or refused as unsat (<o2> "-", and no o2 at any step).
# <o1> and <o4> are the values at steps 0 to 4, separated by ",". Each step
# prints o1, then o2 once the update holds, then o4 and u, which is F but at
# step 2.
function(_steps var o1 o4 o2)
	string(REPLACE "," ";" o1 "${o1}")
	string(REPLACE "," ";" o4 "${o4}")
	set(re "")
	foreach(s RANGE 4)
		list(GET o1 ${s} a)
		list(GET o4 ${s} b)
		string(APPEND re "o1\\[${s}\\] := ${a}\n")
		if(s GREATER 2 AND NOT o2 STREQUAL "-")
			string(APPEND re "o2\\[${s}\\] := ${o2}\n")
		endif()
		string(APPEND re "o4\\[${s}\\] := ${b}\nu\\[${s}\\]  := ")
		if(s EQUAL 2)
			# the update, then the verdict of the revision
			string(APPEND re "[^F\n][^\n]*\n.*")
			if(o2 STREQUAL "-")
				string(APPEND re "the updated specification is unsat. "
					"no update was performed[^\n]*\n")
			else()
				string(APPEND re "Updated specification")
			endif()
			string(APPEND re ".*Execution step: 3\n.*")
		elseif(s LESS 4)
			string(APPEND re "F\n.*")
		else()
			string(APPEND re "F\n")
		endif()
	endforeach()
	set(${var} "${re}" PARENT_SCOPE)
endfunction()

# i2 is 1 at step 0 and i3 at step 1, so psi held at step 0, and `O psi`
# holds at every later step: o2 is 1.
_steps(_settled_o2_is_1 "1,0,0,0,0" "0,1,0,0,0" 1)
revision_reads_history(once_over_future_settled
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n1\\nG((o2[t]:bv[1] = 1) <-> O(${_psi})).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_settled_o2_is_1}" "${_not_1}")

# the same on bv[2]; the number one is given and printed as { 1 }, as a
# bare 1 given to a bv[2] input is all ones, 3
_steps(_settled_o2_is_2 "3,0,0,0,0" "0,\\{ 1 \\},0,0,0" 2)
revision_reads_history(once_over_future_settled_bv2
	"${_u} && (G (o1[t]:bv[2] = i2[t]:bv[2])) && (G (o4[t]:bv[2] = i3[t]:bv[2]))" 5
	"F.\\n3\\n0\\nF.\\n0\\n{1}\\nG((o2[t]:bv[2] = { 2 }:bv[2]) <-> O((i2[t]:bv[2] = { 3 }:bv[2]) && F(i3[t]:bv[2] = { 1 }:bv[2]))).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_settled_o2_is_2}"
	"o2\\[[0-9]+\\] := [013]|no update was performed|UNKNOWN")

# i2 is 0 at step 1, so psi did not hold there, and `H psi` holds at no
# later step: `!H psi` asks o2 = 1.
revision_reads_history(historically_over_future_settled
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n1\\nG((o2[t]:bv[1] = 1) <-> !H(${_psi})).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_settled_o2_is_1}" "${_not_1}")

# `(i3 = 1) S psi` held at step 2: psi at step 0, i3 = 1 at steps 1 and 2.
# From step 3 it holds while i3 stays 1, and when i3 is 0 it holds exactly
# when psi does, which reads the inputs to come: no program meets the
# update, and the run goes on without it.
_steps(_since_unsat "1,0,0,0,0" "0,1,1,0,0" -)
revision_reads_history(since_over_future_settled
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n1\\nG((o2[t]:bv[1] = 1) <-> ((i3[t]:bv[1] = 1) S (${_psi}))).\\n0\\n1\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_since_unsat}" "${_not_unsat}")

# i3 is 0 at steps 0 to 2, so whether psi held at step 0 waits for the
# inputs to come. The revision is split on it; o2 = 1 meets both cases.
# `O (i2 = 1)` is settled by step 0 and asks nothing more; from step 0
# alone it could not hold, and the update was refused.
_steps(_open_o2_is_1 "1,0,0,0,0" "0,0,0,0,0" 1)
revision_reads_history(once_over_future_left_open
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n0\\nG(((o2[t]:bv[1] = 1) || !O(${_psi})) && O(i2[t]:bv[1] = 1)).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_open_o2_is_1}" "${_not_1}")

# The same history with `<->`: o2 at step 3 would have to tell whether i3
# is ever 1, so no program meets the update.
_steps(_open_unsat "1,0,0,0,0" "0,0,0,0,0" -)
revision_reads_history(once_over_future_left_open_unrealizable
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n0\\nG((o2[t]:bv[1] = 1) <-> O(${_psi})).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_open_unsat}" "${_not_unsat}")

# A past operator over the present: `G ((o2 = 1) && O (i2 = 1))` has no
# program from step 0, and after i2[0] = 1 it asks o2 = 1.
revision_reads_history(once_settled_unrealizable_from_step_0
	"${_u24}" 5
	"F.\\n1\\n0\\nF.\\n0\\n0\\nG((o2[t]:bv[1] = 1) && O(i2[t]:bv[1] = 1)).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_open_o2_is_1}" "${_not_1}")

# The first case with `u` between i1 and i1, `u <= i1 && u >= i1`: solving
# it asks whether `x & x'` is 0 for the update x, which the normalization of
# x shows.
revision_reads_history(once_over_future_settled_as_bounds
	"(G (u[t] <= i1[t] && u[t] >= i1[t])) && ${_o1} && ${_o4}" 5
	"F.\\n1\\n0\\nF.\\n0\\n1\\nG((o2[t]:bv[1] = 1) <-> O(${_psi})).\\n0\\n0\\nF.\\n0\\n0\\nF.\\n0\\n0\\n"
	"${_settled_o2_is_1}" "${_not_1}")

# A tau value that flows into no update is data: an element of the tau algebra,
# compared inside a run as outside it, after any past. After a step with i2 = 1
# `G ((o2 = 1) && O (i2 = 1))` has a program, so it is not 0, and o1 is 0. The run
# has no stream o2 or i2 and installs no update.
add_multiline_repl_test(revision_reads_history-data_value_decided_from_step_0
	"o1\\[0\\] := 0\n"
	STDIN "run 1 step G((i1[t]:tau = 0) <-> (o1[t]:bv[1] = 1)).\\nG((o2[t]:bv[1] = 1) && O(i2[t]:bv[1] = 1)).\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 1|Error|UNKNOWN" REQUIRES bv)
tau_repl_open(revision_reads_history-data_value_decided_from_step_0)

# Two data values written differently with the same programs are equal:
# `O a || O b` and `O (a || b)` hold at the same steps, so o1 is 1.
add_multiline_repl_test(revision_reads_history-data_values_equal_as_written_apart
	"o1\\[0\\] := 1\n"
	STDIN "run 1 step G((i1[t]:tau = i3[t]:tau) <-> (o1[t]:bv[1] = 1)).\\nG((o2[t]:bv[1] = 1) || O(i2[t]:bv[1] = 1) || O(i4[t]:bv[1] = 1)).\\nG((o2[t]:bv[1] = 1) || O((i2[t]:bv[1] = 1) || (i4[t]:bv[1] = 1))).\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 0|Error|UNKNOWN" REQUIRES bv)

# A run with an update stream: i7 shares no equation with u, so its value is
# data, decided as above, while i1 carries the updates.
add_multiline_repl_test(revision_reads_history-data_value_beside_update_stream
	"o1\\[0\\] := 0\n"
	STDIN "run 1 step (G (u[t] = i1[t])) && G((i7[t]:tau = 0) <-> (o1[t]:bv[1] = 1)).\\nF.\\nG((o2[t]:bv[1] = 1) && O(i2[t]:bv[1] = 1)).\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 1|Error|UNKNOWN" REQUIRES bv)
tau_repl_open(revision_reads_history-data_value_beside_update_stream)

# An update with a past operator that reads the step before, in a run with an output
# the rules leave open (o1 from step 1 on). At the step that takes the update, `u[t] =
# i1[t]` compares the text as it was typed with the value written to u, its normal
# form: they are one update, and the open output gets its value.
set(_o1_open "run 4 steps (always u[t]:tau = i1[t]:tau) && (o1[0]:bv[1] = 0)")
add_multiline_repl_test(revision_reads_history-typed_update_beside_open_output_once
	"o1\\[1\\] := 0\n.*o1\\[2\\] := 0\no9\\[2\\] := 1\n.*o1\\[3\\] := 0\n"
	STDIN "${_o1_open}\\nF\\nalways ((o9[t]:bv[1] = 0) -> (once ([t >= 1] && o9[t-1]:bv[1] = 1)))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness|no update was performed" REQUIRES bv)
# The run had no o8 before the update, so the read of it has a guard.
add_multiline_repl_test(revision_reads_history-typed_update_beside_open_output_since
	"o1\\[2\\] := 0\no8\\[2\\] := 1\n.*o1\\[3\\] := 0\n"
	STDIN "${_o1_open}\\nF\\nalways (([t < 1] || o9[t-1]:bv[1] = 1) S ([t >= 0] && o8[t]:bv[1] = 1))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness|no update was performed" REQUIRES bv)
add_multiline_repl_test(revision_reads_history-typed_update_beside_open_output_sbf
	"o1\\[0\\] := .*o9\\[1\\] := 1\n.*o1\\[2\\] := "
	STDIN "run 3 steps (always u[t]:tau = i1[t]:tau) && (always (o1[t]:sbf = 0 || o2[t]:sbf = 0))\\nalways (o9[t]:sbf = 1 || once ([t >= 1] && o9[t-1]:sbf = 1))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness|no update was performed")
# the same with a rule that is kept against every update (an expression)
add_multiline_repl_test(revision_reads_history-typed_update_beside_open_output_kept_rule
	"o1\\[2\\] := 0\no3\\[2\\] := 0\no9\\[2\\] := 1\n.*o1\\[3\\] := 0\no3\\[3\\] := 0\n"
	STDIN "run 4 steps (always u[t]:tau = i1[t]:tau & { always o3[t]:bv[1] = 0 }:tau) && (o1[0]:bv[1] = 0)\\nF\\nalways ((o9[t]:bv[1] = 0) -> (once ([t >= 1] && o9[t-1]:bv[1] = 1)))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness|no update was performed" REQUIRES bv)
# asked by a rule: o7 is 1 where the update of the step before is the one typed now
add_multiline_repl_test(revision_reads_history-typed_update_equals_the_one_before
	"o7\\[1\\] := 1\n.*o7\\[2\\] := 0\n"
	STDIN "run 3 steps always (u[t]:tau = i1[t]:tau && ([t < 1] && o7[t]:bv[1] = 0 || [t >= 1] && (o7[t]:bv[1] = 1 <-> u[t-1]:tau = i2[t]:tau)))\\nalways (o9[t]:bv[1] = 1 || once ([t >= 1] && o9[t-1]:bv[1] = 1))\\nF\\nalways (o9[t]:bv[1] = 1 || once ([t >= 1] && o9[t-1]:bv[1] = 1))\\nF\\nalways o9[t]:bv[1] = 1\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness" REQUIRES bv)
# and 0 where they are two different ones: o9 = 1 may be met later, or o9 = 0
add_multiline_repl_test(revision_reads_history-typed_update_is_another_than_the_one_before
	"o7\\[1\\] := 0\n.*o7\\[2\\] := 1\n"
	STDIN "run 3 steps always (u[t]:tau = i1[t]:tau && ([t < 1] && o7[t]:bv[1] = 0 || [t >= 1] && (o7[t]:bv[1] = 1 <-> u[t-1]:tau = i2[t]:tau)))\\nalways (o9[t]:bv[1] = 1 || once ([t >= 1] && o9[t-1]:bv[1] = 1))\\nF\\nalways (o9[t]:bv[1] = 0 || once ([t >= 1] && o9[t-1]:bv[1] = 1))\\nF\\nF\\nq\\nq\\n"
	FAIL_REGEX "Error|No valid witness" REQUIRES bv)
