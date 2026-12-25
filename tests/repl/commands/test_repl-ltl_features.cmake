#
# LTL features of the 2026-10-16 review: the past duals of sometimes and
# always (once, historically) and forward references (`[t+k]`). Every case
# is over bv[1].
#

# `once φ` is `T S φ`: φ held at some step up to now; `historically φ` is
# `!once !φ`. A grant can follow a request only if one came.
add_repl_test(ltl_features-once_needs_an_earlier_request_unsat
	"sat (G(o1[t]:bv[1] = 0)) && (F(o2[t]:bv[1] = 1)) && (G(o2[t]:bv[1] = 1 -> once o1[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_features-once_after_a_request_sat
	"sat (F(o1[t]:bv[1] = 1)) && (F(o2[t]:bv[1] = 1)) && (G(o2[t]:bv[1] = 1 -> once o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_features-O_is_once
	"sat (G(o1[t]:bv[1] = 0)) && (F(o2[t]:bv[1] = 1)) && (G(o2[t]:bv[1] = 1 -> O o1[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_features-historically_unsat
	"sat (G(o1[t]:bv[1] = 0)) && (F(historically o1[t]:bv[1] != 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_features-H_is_historically
	"sat (G(o1[t]:bv[1] = 1)) && (F(H o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
# `O A && B` is `(O A) && B`
add_repl_test(ltl_features-once_binds_tighter_than_and
	"O(o2[t]:bv[1] = 0) && G(o1[t]:bv[1] = 1)"
	": .*T S o2\\[t\\]:bv\\[1\\] = 0" FAIL_REGEX "S \\(" NO_TRACE)

# A forward reference reads a later step: `G(o1[t+1] = i1[t])` copies each
# input into the next output and leaves o1[0] free.
add_multiline_repl_test(ltl_features-forward_reference_run
	"o1\\[1\\] := 1\n.*o1\\[2\\] := 0"
	STDIN "run 3 steps G(o1[t+1]:bv[1] = i1[t]:bv[1]).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error")
add_repl_test(ltl_features-forward_reference_leaves_step_zero_free_sat
	"sat (G(o1[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0 && [t = 0]))"
	": T")
add_repl_test(ltl_features-forward_reference_constrains_step_one_unsat
	"sat (G(o1[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0 && [t = 1]))"
	": F")
# the always clauses share one start, so a forward reference in one does not
# delay another
add_repl_test(ltl_features-forward_reference_keeps_other_always_at_step_zero_unsat
	"sat (G(o1[t+1]:bv[1] = 1)) && (G(o2[t]:bv[1] = 1)) && (F(o2[t]:bv[1] = 0 && [t = 0]))"
	": F")
# An always statement under `||`, `!` or `->` joins the always clauses in a
# clause of the disjunctive normal form, where they share one start. A
# forward reference in it moves them all together: delayed alone, it read
# one step back, and `G(o1[t] = 0)` started at step 1 with it.
add_repl_test(ltl_features-forward_reference_under_or_keeps_always_at_step_zero_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_under_or_keeps_always_at_step_zero_unrealizable
	"realizable (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_under_or_keeps_always_at_step_zero_compositional
	"set ltl-compositional on. realizable (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_multiline_repl_test(ltl_features-forward_reference_under_or_keeps_always_at_step_zero_run
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 1"
	STDIN "run 2 steps (G(o1[t]:bv[1] = 1)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 0|unsat|Error")
# the controls: the statements of the disjunction keep their own start, so
# step 0 is free for o2 and o3, and step 1 is not
add_repl_test(ltl_features-forward_reference_under_or_leaves_step_zero_free_sat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o2[0]:bv[1] = 0) && (o3[0]:bv[1] = 0)"
	"%[0-9]+: T" FAIL_REGEX "%[0-9]+: F|Error")
add_repl_test(ltl_features-forward_reference_under_or_constrains_step_one_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o2[1]:bv[1] = 0) && (o3[1]:bv[1] = 0)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
# the forward reference in an always clause, the disjunction reading `t`
add_repl_test(ltl_features-forward_reference_beside_or_keeps_it_at_step_zero_unsat
	"sat (G(o1[t+1]:bv[1] = 0)) && ((G(o2[t]:bv[1] = 1)) || (G(o3[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0) && (o3[0]:bv[1] = 0)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
# `!F` and the right side of `->` are always statements, `<->` reads both
# sides both ways
add_repl_test(ltl_features-forward_reference_under_negation_keeps_always_at_step_zero_unsat
	"sat (G(o1[t]:bv[1] = 0)) && !(F(o2[t+1]:bv[1] = 0) && F(o3[t+1]:bv[1] = 0)) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_under_implication_keeps_always_at_step_zero_unsat
	"sat (G(o1[t]:bv[1] = 0)) && (F(o2[t+1]:bv[1] = 0) -> G(o3[t+1]:bv[1] = 1)) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_under_equivalence_keeps_always_at_step_zero_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) <-> (G(o3[t]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
# beside a sometimes statement, two levels down, and two steps ahead
add_repl_test(ltl_features-forward_reference_under_or_beside_sometimes_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || (F(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_under_nested_or_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+1]:bv[1] = 1)) || ((G(o3[t+1]:bv[1] = 1)) && ((G(o4[t+2]:bv[1] = 1)) || (G(o5[t]:bv[1] = 1))))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_two_steps_under_or_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((G(o2[t+2]:bv[1] = 1)) || (G(o3[t+1]:bv[1] = 1))) && (o1[1]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
# with an input: o1 copies i1 at step 0 too, so the program cannot fix o1[0]
add_repl_test(ltl_features-forward_reference_under_or_keeps_always_at_step_zero_input
	"realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && ((G(o2[t+1]:bv[1] = i1[t]:bv[1])) || (G(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
# a sometimes statement is a clause of its own and is delayed alone
add_repl_test(ltl_features-forward_reference_under_or_of_sometimes_unsat
	"sat (G(o1[t]:bv[1] = 0)) && ((F(o2[t+1]:bv[1] = 1)) || (F(o3[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 1)"
	"%[0-9]+: F" FAIL_REGEX "%[0-9]+: T|Error")
# a time constraint moves with its clause
add_repl_test(ltl_features-forward_reference_time_constraint_unsat
	"sat (G([t >= 2] -> o1[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0 && [t = 3]))"
	": F")
add_repl_test(ltl_features-forward_reference_time_constraint_sat
	"sat (G([t >= 2] -> o1[t+1]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0 && [t = 2]))"
	": T")
# The order of the conjuncts does not matter: an always clause that reads
# fixed steps only, written first, took the anchor of the shared start and
# the forward reference then held at step 0 too.
add_repl_test(ltl_features-forward_reference_after_fixed_step_sat
	"sat (o1[0]:bv[1] = 0) && (G(o1[t+1]:bv[1] = 1))"
	": T" FAIL_REGEX ": F")
add_repl_test(ltl_features-forward_reference_before_fixed_step_sat
	"sat (G(o1[t+1]:bv[1] = 1)) && (o1[0]:bv[1] = 0)"
	": T" FAIL_REGEX ": F")
add_repl_test(ltl_features-forward_reference_after_fixed_step_unsat
	"sat (o1[1]:bv[1] = 0) && (G(o1[t+1]:bv[1] = 1))"
	": F" FAIL_REGEX ": T")
add_repl_test(ltl_features-forward_reference_after_fixed_step_realizable
	"realizable (o1[0]:bv[1] = 0) && (G(o1[t+1]:bv[1] = 1))"
	": T" FAIL_REGEX ": F")
add_multiline_repl_test(ltl_features-forward_reference_after_fixed_step_run
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 1"
	STDIN "run 2 steps (o1[0]:bv[1] = 0) && (G(o1[t+1]:bv[1] = 1)).\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error")
# A statement that reads no stream is read as late as the rest of its
# clause. In `(F [t<0]) || (F ([t<0] && o1[t+1] = 0))` the clause is read
# one step later, so `F [t<0]` becomes `F [t<1]`, which must not be asked at
# step 0: neither alternative holds. Each verdict is the one of the formula
# read from step 0.
add_repl_test(ltl_features-forward_reference_beside_unread_sometimes_unsat
	"sat (F [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_beside_unread_sometimes_unrealizable
	"realizable (F [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_beside_unread_sometimes_valid_negation
	"valid !((F [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0)))"
	": T" FAIL_REGEX "%[0-9]+: F|Error")
# run plays the negation; the clause it plays constrains no output, and o1,
# which the user wrote, is an output of the run that its clause leaves free:
# it takes 0 at every step (run_written_output)
add_multiline_repl_test(ltl_features-forward_reference_beside_unread_sometimes_negation_run
	"Execution step: 0[\r\n]+o1\\[0\\] := 0[\r\n].*Execution step: 2[\r\n]+o1\\[2\\] := 0[\r\n]"
	STDIN "run 3 steps !((F [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))).\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|Error")
add_repl_test(ltl_features-forward_reference_always_beside_unread_sometimes_unsat
	"sat (F [t<0]) || (G ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
# `G [t>=0]` holds from step 0, and so does `G [t>=1]` from step 1
add_repl_test(ltl_features-forward_reference_beside_unread_always_sat
	"sat (G [t>=0]) || (G ([t<5] && o1[t+1]:bv[1] = 0))"
	": T" FAIL_REGEX "%[0-9]+: F|Error")
add_repl_test(ltl_features-forward_reference_two_steps_beside_unread_always_sat
	"sat (G [t>=0]) || (G ([t<5] && o1[t+2]:bv[1] = 0))"
	": T" FAIL_REGEX "%[0-9]+: F|Error")
# run plays them: the first alternative asks nothing of o1, which is 0
add_multiline_repl_test(ltl_features-forward_reference_beside_unread_always_run
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n]"
	STDIN "run 3 steps (G [t>=0]) || (G ([t<5] && o1[t+1]:bv[1] = 0)).\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|Error")
add_multiline_repl_test(ltl_features-forward_reference_two_steps_beside_unread_always_run
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n]"
	STDIN "run 3 steps (G [t>=0]) || (G ([t<5] && o1[t+2]:bv[1] = 0)).\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|Error")
add_repl_test(ltl_features-forward_reference_two_steps_beside_unread_sometimes_unsat
	"sat (F [t<0]) || (F ([t<0] && o1[t+2]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
# the control: `F [t<1]` holds at step 0, so read two steps later it holds
# at step 2
add_repl_test(ltl_features-forward_reference_two_steps_beside_unread_sometimes_sat
	"sat (F [t<1]) || (F ([t<0] && o1[t+2]:bv[1] = 0))"
	": T" FAIL_REGEX "%[0-9]+: F|Error")
add_repl_test(ltl_features-forward_reference_beside_unread_until_unsat
	"sat ([t<0] U [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_beside_unread_until_sat
	"sat ([t>=0] U [t=0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": T" FAIL_REGEX "%[0-9]+: F|Error" REQUIRES ltlsynt)
add_multiline_repl_test(ltl_features-forward_reference_beside_unread_until_run
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := 0"
	STDIN "run 3 steps ([t>=0] U [t=0]) || (F ([t<0] && o1[t+1]:bv[1] = 0)).\\nq\\nq\\n"
	FAIL_REGEX "unsat|not executable|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_beside_unread_weak_until_unsat
	"sat ([t<1] W [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_beside_unread_release_unsat
	"sat ([t<0] R [t<0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error" REQUIRES ltlsynt)
add_repl_test(ltl_features-forward_reference_beside_unread_negated_always_unsat
	"sat !(G [t>=0]) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
# beside an alternative that reads a stream at t and one ahead, and with a
# fixed position as the only read
add_repl_test(ltl_features-forward_reference_unread_beside_read_now_unsat
	"sat (F [t<0]) || (F ([t<0] && o2[t]:bv[1] = 0 && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_beside_fixed_position_unsat
	"sat (F ([t<0] && o2[0]:bv[1] = 0)) || (F ([t<0] && o1[t+1]:bv[1] = 0))"
	": F" FAIL_REGEX "%[0-9]+: T|Error")
add_repl_test(ltl_features-forward_reference_under_until_realizable
	"realizable (o1[t]:bv[1] = 0) U (o1[t+1]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
# A clause with S or T is delayed like any other, and each past operator
# keeps to the steps it read: the steps the delay adds before them stand
# for steps before 0, where S finds no witness and T asks nothing.
add_repl_test(ltl_features-forward_reference_with_since_sat
	"sat G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))"
	": T" FAIL_REGEX "forward reference|UNKNOWN")
# at step 0 the since needs its witness at step 0: no step before it
# lends one
add_repl_test(ltl_features-forward_reference_with_since_witness_at_zero_unsat
	"sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0)"
	": F" FAIL_REGEX "forward reference|UNKNOWN")
# the witness at step 0 holds the since while o1 is 1 from step 2 on: the
# left operand at step 1 reads o1[2]
add_repl_test(ltl_features-forward_reference_with_since_left_operand_sat
	"sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 1) && (G([t > 0] -> o2[t]:bv[1] = 0))"
	": T" FAIL_REGEX "forward reference|UNKNOWN")
add_repl_test(ltl_features-forward_reference_with_since_left_operand_unsat
	"sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 1) && (G([t > 0] -> o2[t]:bv[1] = 0)) && (F([t = 2] && o1[t]:bv[1] = 0))"
	": F" FAIL_REGEX "forward reference|UNKNOWN")
# a trigger asks its right operand at every step up to now, so at step 0
# it reads o1[1]
add_repl_test(ltl_features-forward_reference_with_trigger_unsat
	"sat (G((o2[t]:bv[1] = 1) T (o1[t+1]:bv[1] = 1))) && (o1[1]:bv[1] = 0)"
	": F" FAIL_REGEX "forward reference|UNKNOWN")
add_repl_test(ltl_features-forward_reference_with_trigger_sat
	"sat (G((o2[t]:bv[1] = 1) T (o1[t+1]:bv[1] = 1))) && (o1[0]:bv[1] = 0)"
	": T" FAIL_REGEX "forward reference|UNKNOWN")
# Over finite traces no clause is delayed: a read past the end is false (a
# starred one true) inside since and trigger as outside. The direct fixpoint
# route decides it, and the LTL pipeline refuses it.
function(past_reads_ahead_finite name formula verdict)
	set(_other "F")
	if(verdict STREQUAL "F")
		set(_other "T")
	endif()
	add_repl_test(ltl_features-forward_reference_with_past_finite_${name}
		"${formula}" "%1: ${verdict}[\r\n]" NO_TRACE
		FAIL_REGEX "%1: ${_other}|not supported|ltlsynt|UNKNOWN|rror|ssert"
		ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
	add_repl_test(ltl_features-forward_reference_with_past_finite_${name}-pipeline
		"${formula}" "not supported over finite traces" NO_TRACE
		FAIL_REGEX "%1: [TF]|UNKNOWN|o__ltl_alive|ssert"
		ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off
		REQUIRES bv ltlsynt)
endfunction()
# the since needs its witness at step 0
past_reads_ahead_finite(since_witness_at_zero
	"sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0)" F)
past_reads_ahead_finite(since
	"sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 1)" T)
# with the witness at step 0 alone the left operand holds at step 1, and at
# the last step it reads past the end: false plain, true starred
past_reads_ahead_finite(left_operand_at_the_end
	"sat (G((o1[t+1]:bv[1] = 1) S ([t = 0]))) && (F([t = 1] && o2[t]:bv[1] = 1))" F)
past_reads_ahead_finite(starred_left_operand_at_the_end
	"sat (G((o1[t+1*]:bv[1] = 1) S ([t = 0]))) && (F([t = 1] && o2[t]:bv[1] = 1))" T)
# a trigger asks its right operand at every step up to now, the last one too
past_reads_ahead_finite(trigger_at_the_end
	"sat G((o2[t]:bv[1] = 1) T (o1[t+1]:bv[1] = 1))" F)
past_reads_ahead_finite(starred_trigger_at_the_end
	"sat G((o2[t]:bv[1] = 1) T (o1[t+1*]:bv[1] = 1))" T)
# the output says a step early whether the input is ever 1: met by a trace
# that ends at step 0, and lost where the trace has to go on
past_reads_ahead_finite(input_ahead_ends_at_once
	"realizable G(o1[t]:bv[1] = 1 <-> (once i1[t+1]:bv[1] = 1))" T)
past_reads_ahead_finite(input_ahead
	"realizable (G(o1[t]:bv[1] = 1 <-> (once i1[t+1]:bv[1] = 1))) && (F [t = 1])" F)
past_reads_ahead_finite(input_met_at_the_step_ahead
	"realizable F(once i1[t+1]:bv[1] = o1[t+1]:bv[1])" T)
# The semantics are those of the command that decides the formula, not
# those of the line it was read on: a set earlier on the same line, and a
# set after the formula was stored in the history or in a definition, apply.
add_repl_test(ltl_features-forward_reference_with_since_finite_same_line
	"set ltl-semantics finite. sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T")
add_repl_test(ltl_features-forward_reference_with_since_finite_stored
	"(G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0). set ltl-semantics finite. sat %1"
	"%2[^:]*: F" FAIL_REGEX "not supported|: T")
add_repl_test(ltl_features-forward_reference_with_since_finite_defined
	"g() := G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1)). set ltl-semantics finite. sat g() && (o2[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T")
# the other way round: read over finite traces, decided over infinite ones
add_repl_test(ltl_features-forward_reference_with_since_stored_finite
	"(G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0). set ltl-semantics infinite. sat %1"
	"%2[^:]*: F" FAIL_REGEX "not supported|: T|UNKNOWN|rror"
	ENV TAU_LTL_SEMANTICS=finite)
add_repl_test(ltl_features-forward_reference_with_since_defined_finite
	"g() := G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1)). set ltl-semantics infinite. sat g() && (o2[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T|UNKNOWN|rror"
	ENV TAU_LTL_SEMANTICS=finite)
# A specification read whole, such as a file run by `tau <file>`, whose
# definition reads ahead reads each formula with its calls expanded, as a
# command does: the clause and the definition it calls move together.
# A function whose body reads ahead is delayed with the clause that calls
# it: o1 copies the input of the step before, as the same formula written
# without the function does (the call was read as if it read o1[t]).
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_function_definition
	"d=$(mktemp -d) && printf 'f(x) := o1[t+1]:bv[1] & x.\\nalways (f({1}:bv[1]) = i1[t]:bv[1]).\\n' > $d/s.tau && out=$(printf '1\\n0\\n1\\n1\\n0\\n' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=0 .*o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 1"
	FAIL_REGEX "not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs)
# So is a predicate whose body reads ahead without a temporal operator: the
# clause that calls it is delayed with it (the body was delayed alone, so
# the call read o1 at the current step).
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_predicate_definition
	"d=$(mktemp -d) && printf 'q(x) := o1[t+1]:bv[1] = x.\\nalways (q(i1[t]:bv[1]) || o2[t]:bv[1] = 1) && always (o2[t]:bv[1] = 0).\\n' > $d/s.tau && out=$(printf '1\\n0\\n1\\n1\\n0\\n' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=0 .*o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 1"
	FAIL_REGEX "not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs)
# A forward-reading definition called inside a since or a trigger makes,
# expanded, a clause with since or trigger beside a forward reference. It is
# delayed as a clause of its own, as in the formula written in place, so
# `always o1[t] = 0` keeps step 0 and meets `o1[0] = 1`: unsat, never run
# with o1[0] := 1, nor refused.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_definition_called_in_since
	"d=$(mktemp -d) && printf 'q(x) := o2[t+1]:bv[1] = x.\\n(always o1[t]:bv[1] = 0) && (q({1}:bv[1]) S (o3[t]:bv[1] = 1)) && (o1[0]:bv[1] = 1).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=1 .*(unsat|nrealizable)"
	FAIL_REGEX "o1\\[0\\] := |not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_definition_called_in_trigger
	"d=$(mktemp -d) && printf 'q(x) := o2[t+1]:bv[1] = x.\\n(always o1[t]:bv[1] = 0) && (q({1}:bv[1]) T (o3[t]:bv[1] = 1)) && (o1[0]:bv[1] = 1).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=1 .*(unsat|nrealizable)"
	FAIL_REGEX "o1\\[0\\] := |not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# Without the clash the same specification runs: o1 stays 0 from step 0.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_definition_called_in_since_runs
	"d=$(mktemp -d) && printf 'q(x) := o2[t+1]:bv[1] = x.\\n(always o1[t]:bv[1] = 0) && (q({1}:bv[1]) S (o3[t]:bv[1] = 1)).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=0 .*o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|not supported|unsat|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# A definition that reads ahead under since, called in an always statement
# beside another one, is read with the whole always part, as written in
# place: sat, and unsat once step 0 of the other statement is contradicted.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_since_definition_beside_always
	"d=$(mktemp -d) && printf 'p(x) := (o1[t+1]:bv[1] = x) S (o3[t]:bv[1] = 1).\\n(always o2[t]:bv[1] = 0) && (always p({1}:bv[1])).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=0 .*o2\\[0\\] := 0"
	FAIL_REGEX "not supported|unsat|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_since_definition_beside_always_unsat
	"d=$(mktemp -d) && printf 'p(x) := (o1[t+1]:bv[1] = x) S (o3[t]:bv[1] = 1).\\n(always o2[t]:bv[1] = 0) && (always p({1}:bv[1])) && (o2[0]:bv[1] = 1).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=1 .*(unsat|nrealizable)"
	FAIL_REGEX "o2\\[0\\] := |not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# The same definition called in a formula without a future operator (the read
# back is under `historically`: a bare o2[t-1] is refused as too open): the
# since it brings in asks o3[0] = 1, as every statement starts at step 0:
# unsat by the rule, whatever o2[t-1] reads at step 0. The formula with the
# body in place of the call is refused for that read, and so is this one.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_since_definition_bare_past_unsat
	"d=$(mktemp -d) && printf 'q(x) := (o1[t+1]:bv[1] = x) S (o3[t]:bv[1] = 1).\\n(historically o2[t-1]:bv[1] = 0) && q({1}:bv[1]) && (o3[0]:bv[1] = 0).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=[1-9][0-9]* .*(unsat|nrealizable|o2\\[t-1\\]:bv\\[1\\] at step 0 is a read before step 0)"
	FAIL_REGEX "not supported|o3\\[0\\] := |UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# The future operator comes in by a call too: expanded, the formula has one,
# and every statement starts at step 0, where the since asks o3[0] = 1: unsat
# by the rule, whatever the always statement o2[t-1] reads at step 0 (before,
# the always part started at step 1 with o2[t-1], where o3[1] = 1 witnessed
# the since; the read back is written under `always` as a bare one is refused
# as too open). The refusal of that read is accepted too; never sat.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_since_and_future_definitions
	"d=$(mktemp -d) && printf 'p(x) := (o1[t+1]:bv[1] = x) S (o3[t]:bv[1] = 1).\\nr(x) := sometimes (o4[t]:bv[1] = x).\\n(always o2[t-1]:bv[1] = 0) && p({1}:bv[1]) && r({1}:bv[1]) && (o3[0]:bv[1] = 0).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=[1-9][0-9]* .*(unsat|nrealizable|o2\\[t-1\\]:bv\\[1\\] at step 0 is a read before step 0)"
	FAIL_REGEX "not supported|o3\\[0\\] := |UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# A definition that does not read ahead, whose F is the only future operator,
# called beside a since that reads ahead: expanded, the call is the
# `sometimes` it brings in, not `always sometimes`. o5 records that o4 was
# 1, and o4 is 1 only while o5 was 0, so o4 is 1 at most once. Every
# statement starts at step 0, where o5[t-1] reads a missing sample, once as
# o5[t-1] = 0 and once as o5[t-1] = 1: with the first false and the second
# true there, o5 is 1 from step 0 on and o4 is never 1, so the rule decides
# nothing here, and the formula is refused (before, the conjuncts, then bare,
# started at step 1, and the formula was sat; now they are written under
# `always`, as a bare one is refused as too open).
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_future_definition_beside_since
	"d=$(mktemp -d) && printf 'r(x) := sometimes (o4[t]:bv[1] = x).\\n((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && r({1}:bv[1]) && (always (o4[t]:bv[1] = 1 -> o5[t-1]:bv[1] = 0)) && (always (o5[t-1]:bv[1] = 1 -> o5[t]:bv[1] = 1)) && (always (o4[t]:bv[1] = 1 -> o5[t]:bv[1] = 1)).\\n' > $d/s.tau && out=$(printf '' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=[1-9][0-9]* .*o5\\[t-1\\]:bv\\[1\\] at step 0 is a read before step 0"
	FAIL_REGEX "not supported|o4\\[0\\] := |unsat|nrealizable|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs TIMEOUT 120)
# A definition whose body reads ahead in one conjunct and has a since in
# another, called in the one always statement of the formula, is read as the
# formula written in place: o1 copies the input of the step before.
add_raw_repl_test(ltl_features-forward_reference_in_spec_file_definition_with_since_apart
	"d=$(mktemp -d) && printf 'q(x) := (o1[t+1]:bv[1] = x) && ((o3[t]:bv[1] = 0) S (o2[t]:bv[1] = 0)).\\nalways q(i1[t]:bv[1]).\\n' > $d/s.tau && out=$(printf '1\\n0\\n1\\n1\\n0\\n' | ${TAU_RUN} --color=false $d/s.tau -q 2>&1); r=$?; rm -rf $d; echo \"exit=$r $out\""
	"exit=0 .*o1\\[1\\] := 1.*o1\\[2\\] := 0.*o1\\[3\\] := 1.*o1\\[4\\] := 1"
	FAIL_REGEX "not supported|UNKNOWN|ssert|Segmentation" REQUIRES ltlsynt hostfs)
add_repl_test(ltl_features-forward_reference_with_since_infinite_same_line
	"set ltl-semantics infinite. sat (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T|UNKNOWN|rror"
	ENV TAU_LTL_SEMANTICS=finite)
# an entry stored under infinite traces is not read again over finite ones when
# it reads ahead: such a read can miss its step there
add_repl_test(ltl_features-forward_reference_with_since_finite_whatis
	"whatis (G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))) && (o2[0]:bv[1] = 0). set ltl-semantics finite. sat %"
	"is not reused over finite traces, .*type the formula again" FAIL_REGEX "not supported|: T|: F")
# it is substituted as any other formula, and a run follows infinite traces
add_repl_test(ltl_features-forward_reference_with_since_finite_subst
	"set ltl-semantics finite. s G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1)) [o1[t+1]:bv[1] / o3[t+1]:bv[1]]"
	"o3\\[t\\+1\\]" FAIL_REGEX "not supported|substituted as parsed")
add_repl_test(ltl_features-forward_reference_with_since_finite_run
	"set ltl-semantics finite. run 2 steps G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))"
	"over finite traces only" FAIL_REGEX "no run to continue")
# the refusal names the clause as written
add_repl_test(ltl_features-refusal_prints_the_forward_index
	"sat G((o1[t+1]:bv[1] = 1) S (o2[t]:bv[1] = 1))"
	"value=.*o1\\[t\\+1\\]" NO_FAIL_REGEX
	ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt)
# A formula that calls a definition is shifted with the call expanded: the
# clause and the definition move together, once, and the since keeps its
# witness at step 0, whether it is in the definition or beside the forward
# reference.
add_repl_test(ltl_features-forward_reference_with_since_called
	"h() := (o2[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1). sat (G(o1[t]:bv[1] = o4[t+1]:bv[1] && h())) && (o3[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T|UNKNOWN|rror")
add_repl_test(ltl_features-forward_reference_beside_a_called_since
	"h() := (o2[t]:bv[1] = 1) S (o3[t]:bv[1] = 1). sat (G(o1[t]:bv[1] = o4[t+1]:bv[1] && h())) && (o3[0]:bv[1] = 0)"
	": F" FAIL_REGEX "not supported|: T|UNKNOWN|rror")
add_repl_test(ltl_features-forward_reference_beside_a_called_since_finite
	"h() := (o2[t]:bv[1] = 1) S (o3[t]:bv[1] = 1). sat (G(o1[t]:bv[1] = o4[t+1]:bv[1] && h())) && (o3[0]:bv[1] = 0)"
	"not supported|: F" FAIL_REGEX ": T"
	ENV TAU_LTL_SEMANTICS=finite)
# the [t < 1] that excuses the steps the delay adds is read by the trigger
# at earlier steps: no warning that it never holds
add_repl_test(ltl_features-forward_reference_with_trigger_no_dead_constraint
	"sat G((o2[t]:bv[1] = 1) T (o1[t+1]:bv[1] = 1))"
	": T" FAIL_REGEX "never holds|forward reference|UNKNOWN")
# a since written bare holds at step 0, where it is its right operand,
# o2[1] = 1; delayed, it is read at step 1
add_repl_test(ltl_features-forward_reference_bare_since_sat
	"sat (o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)"
	": T" FAIL_REGEX "forward reference|UNKNOWN")
add_repl_test(ltl_features-forward_reference_bare_since_unsat
	"sat ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && (o2[1]:bv[1] = 0)"
	": F" FAIL_REGEX "forward reference|UNKNOWN")
# The current-step conjunct has its own explicit scope.
add_repl_test(ltl_features-forward_reference_bare_since_beside_now_sat
	"sat ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && G (o3[t]:bv[1] = 1)"
	"%1: T" FAIL_REGEX "%1: F|forward reference|UNKNOWN|rror")
add_repl_test(ltl_features-forward_reference_bare_since_beside_now_unsat
	"sat ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && G (o3[t]:bv[1] = 1) && (o2[1]:bv[1] = 0)"
	"%1: F" FAIL_REGEX "%1: T|forward reference|UNKNOWN|rror")
# no implicit always: the bare since asks o2[1] = 1 at step 0 only, so steps
# 2 on are free (read at every step, as `always`, o2[2] = 0 and o1[2] = 1
# break it at step 1)
add_repl_test(ltl_features-forward_reference_bare_since_step_0_only
	"sat ((o1[t+1]:bv[1] = 0) S (o2[t+1]:bv[1] = 1)) && (o1[2]:bv[1] = 1) && (o2[2]:bv[1] = 0)"
	": T" FAIL_REGEX ": F|forward reference|UNKNOWN|rror")
add_repl_test(ltl_features-forward_reference_always_since_every_step
	"sat (G ((o1[t+1]:bv[1] = 0) S (o2[t+1]:bv[1] = 1))) && (o1[2]:bv[1] = 1) && (o2[2]:bv[1] = 0)"
	": F" FAIL_REGEX ": T|forward reference|UNKNOWN|rror" REQUIRES ltlsynt)
# Every always statement joins the always part, also one with since or a
# future operator in its body: the delay moves them together, so
# `always o2[t] = 0` keeps step 0 (a statement delayed alone moved the start
# of the always part to step 1, and o2[0] = 1 was sat).
add_repl_test(ltl_features-forward_reference_always_since_keeps_always_part_start
	"sat (always o2[t]:bv[1] = 0) && (always ((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1))) && (o2[0]:bv[1] = 1)"
	"%1: F" FAIL_REGEX "%1: T|not supported|UNKNOWN|rror" REQUIRES ltlsynt TIMEOUT 60)
add_repl_test(ltl_features-forward_reference_always_since_beside_always_sat
	"sat (always o2[t]:bv[1] = 0) && (always ((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)))"
	"%1: T" FAIL_REGEX "%1: F|not supported|UNKNOWN|rror" REQUIRES ltlsynt TIMEOUT 60)
add_repl_test(ltl_features-forward_reference_always_sometimes_keeps_always_part_start
	"sat (always o2[t]:bv[1] = 0) && (always (F o1[t+1]:bv[1] = 1)) && (o2[0]:bv[1] = 1)"
	"%1: F" FAIL_REGEX "%1: T|not supported|UNKNOWN|rror" REQUIRES ltlsynt TIMEOUT 60)
# Every statement starts at step 0, where the since asks o3[0] = 1: F by the
# rule, whatever o2[t-1] reads at step 0 (before, with the other conjuncts
# the since started at their deepest lookback, step 1, and was sat). The read
# back is under `historically`, a bare one being refused as too open.
add_repl_test(ltl_features-forward_reference_bare_since_keeps_own_start
	"sat (historically o2[t-1]:bv[1] = 0) && ((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (o3[0]:bv[1] = 0)"
	": F(\r|\n|$)" FAIL_REGEX "before step 0|not supported|: T|UNKNOWN|Assertion|Segmentation fault" TIMEOUT 60)
add_repl_test(ltl_features-forward_reference_bare_since_keeps_own_start_unshifted
	"sat (historically o2[t-1]:bv[1] = 0) && ((o1[t]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (o3[0]:bv[1] = 0)"
	": F(\r|\n|$)" FAIL_REGEX "before step 0|not supported|: T|UNKNOWN|Assertion|Segmentation fault" TIMEOUT 60)
# With a future operator the since conjunct is read at step 0 (no implicit
# always), as every statement starts there, and asks o3[0] = 1: F by the rule,
# whatever the always statement o2[t-1] reads at step 0 (written under
# `always`: a bare one is refused as too open), in place and with the since
# and the future operator brought in by definitions (before, the always part
# started at step 1 with o2[t-1], where o3[1] = 1 witnessed the since).
add_repl_test(ltl_features-forward_reference_since_beside_future_in_place
	"sat (always o2[t-1]:bv[1] = 0) && ((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (sometimes o4[t]:bv[1] = 1) && (o3[0]:bv[1] = 0)"
	"%1: F(\r|\n|$)" FAIL_REGEX "before step 0|not supported|%1: T|UNKNOWN|Assertion|Segmentation fault" REQUIRES ltlsynt TIMEOUT 60)
add_repl_test(ltl_features-forward_reference_since_beside_future_defined
	"p(x) := (o1[t+1]:bv[1] = x) S (o3[t]:bv[1] = 1). r(x) := sometimes (o4[t]:bv[1] = x). sat (always o2[t-1]:bv[1] = 0) && p({1}:bv[1]) && r({1}:bv[1]) && (o3[0]:bv[1] = 0)"
	"%1: F(\r|\n|$)" FAIL_REGEX "before step 0|not supported|%1: T|UNKNOWN|Assertion|Segmentation fault" REQUIRES ltlsynt TIMEOUT 60)
# o4 is 1 at most once (o5 records it): sometimes, not always sometimes.
# Written in place it reads o5[t-1] at step 0 as in the spec file above: the
# rule decides nothing, refused (before, sat from step 1; the conjuncts that
# were bare are written under `always`, as a bare one is refused as too open).
add_repl_test(ltl_features-forward_reference_sometimes_once_beside_since
	"sat ((o1[t+1]:bv[1] = 1) S (o3[t]:bv[1] = 1)) && (sometimes o4[t]:bv[1] = 1) && (always (o4[t]:bv[1] = 1 -> o5[t-1]:bv[1] = 0)) && (always (o5[t-1]:bv[1] = 1 -> o5[t]:bv[1] = 1)) && (always (o4[t]:bv[1] = 1 -> o5[t]:bv[1] = 1))"
	"reads? before step 0" FAIL_REGEX "%1: [TF]|UNKNOWN|Assertion|Segmentation fault" REQUIRES ltlsynt TIMEOUT 60)
# over finite traces it is asked at step 0 too, and a trace of two steps with
# o2[1] = 1 has it. Under G it is asked at the last step, where both reads are
# past the end. The refusal of the LTL pipeline names that conjunct as written
add_repl_test(ltl_features-forward_reference_bare_since_beside_now_finite_direct
	"sat ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && G (o3[t]:bv[1] = 1)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|not supported|rror"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
add_repl_test(ltl_features-forward_reference_since_under_always_finite_direct
	"sat G ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && G (o3[t]:bv[1] = 1)"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|rror"
	ENV TAU_LTL_SEMANTICS=finite REQUIRES bv)
add_repl_test(ltl_features-forward_reference_bare_since_beside_now_finite
	"sat ((o1[t+1]:bv[1] = 1) S (o2[t+1]:bv[1] = 1)) && G (o3[t]:bv[1] = 1)"
	"not supported over finite traces by the LTL pipeline [(]value=.*o1\\[t\\+1\\].* S .*o2\\[t\\+1\\]"
	FAIL_REGEX "%[0-9]+: [TF]|value=always|o__ltl_alive"
	ENV TAU_LTL_SEMANTICS=finite TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt)

# The unrealizable core keeps only what conflicts, and explain adds the
# environment's counter-strategy for it, with the atom each prop stands for.
add_repl_test(ltl_features-unrealizable_core
	"unrealizable_core (G(o2[t]:bv[1] = 1)) && (G(o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1))"
	"o1\\[t\\]:bv\\[1\\] = 1 -> i1\\[t\\]:bv\\[1\\] = 0.*\n.*F o1" FAIL_REGEX "o2\\[t\\]" REQUIRES ltlsynt)
# Every statement starts at step 0 (README "Lookback initialization"), so
# these specifications read ahead where they once read back: the always
# statements start at step 0 and their t+1 reads cover steps 1 onward, as
# the always part of the old spelling with o2[t-1] did from step 1. Every subset the core checks
# keeps that start, so o1[t+1] = 1 never meets o1[0] = 0, while
# o3[t+1] = 1 meets o3[1] = 0. The spelling with o2[t-1] reads before step
# 0 and is refused (temporal_commands-unrealizable_core_read_before_step_0).
# A rule that reads ahead is printed with the step it starts at, since the rule alone
# would say more than was written (README "Grammar": `G(o1[t+1] = i1[t])` is
# `G([t < 1] || o1[t] = i1[t-1])`).
add_repl_test(ltl_features-unrealizable_core_keeps_always_part_start
	"unrealizable_core (always (o2[t]:bv[1] = 0 && o3[t+1]:bv[1] = 1 && o1[t+1]:bv[1] = 1)) && (o3[1]:bv[1] = 0) && (o1[0]:bv[1] = 0)"
	"always \\(\\[t < 1\\] \\|\\| o3\\[t\\]:bv\\[1\\] = 1\\)\n.*o3\\[1\\]:bv\\[1\\] = 0" FAIL_REGEX "[\r\n] *always[^\r\n]*o1\\[")
add_repl_test(ltl_features-unrealizable_core_keeps_always_part_start_across_statements
	"unrealizable_core (always (o2[t]:bv[1] = 0)) && (o3[0]:bv[1] = 1) && (o3[0]:bv[1] = 0) && (always (o1[t+1]:bv[1] = 1)) && (o1[0]:bv[1] = 0)"
	"o3\\[0\\]:bv\\[1\\] = 1\n.*o3\\[0\\]:bv\\[1\\] = 0" FAIL_REGEX "[\r\n]always[^\r\n]*o1\\[")
# A lookback under always sometimes starts nothing: such a statement
# depends on no finitely many steps, and every statement starts at step 0,
# so always o1[t] = 1 meets o1[0] = 0 as o3[0] = 1 meets o3[0] = 0. Either
# pair is a core, and always o1[t] = 1 enters one as its instance at
# step 0.
add_repl_test(ltl_features-unrealizable_core_keeps_always_part_start_of_temporal_body
	"unrealizable_core (always (sometimes o2[t-2]:bv[1] = 0)) && (o3[0]:bv[1] = 1) && (o3[0]:bv[1] = 0) && (always (o1[t]:bv[1] = 1)) && (o1[0]:bv[1] = 0)"
	"o3\\[0\\]:bv\\[1\\] = 1\n.*o3\\[0\\]:bv\\[1\\] = 0|o1\\[0\\]:bv\\[1\\] = 1\n.*o1\\[0\\]:bv\\[1\\] = 0" REQUIRES ltlsynt)
# an always conjunct with no stream at a relative step starts at step 0 like
# every statement: `always [t >= 1]` fails there, so it is a core of its own
# beside the two fixed positions (G F reads no step that matters, so it is
# written without the read back, which the start at step 0 would rewrite)
add_repl_test(ltl_features-unrealizable_core_keeps_always_part_start_of_time_guard
	"unrealizable_core (G (F (o2[t] = 0))) && (o3[0] = 1) && (o3[0] = 0) && (G [t >= 1])"
	"o3\\[0\\][^\n]* = 1\n.*o3\\[0\\][^\n]* = 0|always \\[t >= 1\\]" REQUIRES ltlsynt)
# the control: `always [t >= 2]` fails at step 0, and is the whole core
add_repl_test(ltl_features-unrealizable_core_time_guard_past_always_part_start
	"unrealizable_core (G (F (o2[t] = 0))) && (o3[0] = 1) && (G [t >= 2])"
	"always \\[t >= 2\\]" REQUIRES ltlsynt)
# as unrealizable_core_keeps_always_part_start
add_repl_test(ltl_features-explain_keeps_always_part_start
	"explain (always (o2[t]:bv[1] = 0 && o3[t+1]:bv[1] = 1 && o1[t+1]:bv[1] = 1)) && (o3[1]:bv[1] = 0) && (o1[0]:bv[1] = 0)"
	"unrealizable core:\n  always \\(\\[t < 1\\] \\|\\| o3\\[t\\]:bv\\[1\\] = 1\\)\n.*o3\\[1\\]:bv\\[1\\] = 0" FAIL_REGEX "[\r\n] *always[^\r\n]*o1\\[" REQUIRES ltlsynt)
add_repl_test(ltl_features-unrealizable_core_of_realizable
	"unrealizable_core (G(o1[t]:bv[1] = i1[t]:bv[1]))"
	"realizable" REQUIRES ltlsynt)
add_repl_test(ltl_features-explain
	"explain (G(o2[t]:bv[1] = 1)) && (G(o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1))"
	"unrealizable core:.*environment counter-strategy:\n.*p[0-9] := " REQUIRES ltlsynt)
add_repl_test(ltl_features-explain_realizable
	"explain G(o1[t]:bv[1] = i1[t]:bv[1])" "realizable"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|unrealizable|UNKNOWN" REQUIRES ltlsynt)
# A core with no model loses for the system whatever the inputs: its
# counter-strategy is any inputs, whichever route decides it, the data game
# included when the core reads no input.
add_repl_test(ltl_features-explain_unsatisfiable_core
	"explain always (o1[t]:bv[1] = 1 && o1[t]:bv[1] = 0)"
	"unrealizable core:.*environment counter-strategy:\nany inputs: the specification is unsatisfiable"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no counter-strategy|UNKNOWN"
	REQUIRES bv TIMEOUT 30)
add_repl_test(ltl_features-explain_unsatisfiable_core_of_the_game
	"explain F (G (o1[t]:bv[3] > o1[t-1]:bv[3]))"
	"unrealizable core:.*environment counter-strategy:\nany inputs: the specification is unsatisfiable"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no counter-strategy|p[0-9]+ := |UNKNOWN"
	REQUIRES ltlsynt bv TIMEOUT 60)
# A core over data has the counter-strategy of the environment on the data:
# to win `G F o1 > i1` or `G o1 > i1` it keeps i1 at 7, and `G o1 < i1` at 0.
# Its machine names the comparisons it reads, and each input it picks.
function(explain_data_core name spec picks)
	add_repl_test(ltl_features-explain_${name} "explain ${spec}"
		"unrealizable core:.*\nenvironment counter-strategy:\n.*p[0-9]+ := ${picks}\n.*HOA: v1\n.*--END--"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no counter-strategy|any inputs|UNKNOWN"
		REQUIRES bv TIMEOUT 60)
endfunction()
explain_data_core(data_game_core "G (F (o1[t]:bv[3] > i1[t]:bv[3]))"
	"[^\n]*i1\\[t[^\n]*")
explain_data_core(safety_core "G (o1[t]:bv[3] > i1[t]:bv[3])"
	"[^\n]*i1\\[t[^\n]*")
# Tau sat reads inputs universally, so its F on a spec over an input is no
# unsatisfiability: i1 = 0 defeats the system, i1 = 1 does not
explain_data_core(safety_core_not_unsatisfiable
	"always (o1[t]:bv[3] < i1[t]:bv[3])" "[^\n]*i1\\[t[^\n]*")
# A lookahead over an algebra: the formula of the environment's game reads the
# output where the specification reads a fixed step beside a moving one
add_repl_test(ltl_features-explain_core_reads_a_later_input
	"explain always o1[t]:sbf = i1[1]:sbf"
	"unrealizable core:\n *always o1\\[t\\](:sbf)? = i1\\[1\\](:sbf)?.*\n(environment counter-strategy:|no counter-strategy: )"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|internal error|UNKNOWN"
	REQUIRES ltlsynt bv TIMEOUT 60)
# Over finite traces the environment sees whether the trace goes on. It keeps
# i1 at 7 there too: at the last step no o1 is above it.
add_repl_test(ltl_features-explain_data_core_over_finite_traces
	"set ltl-semantics finite. explain G (F (o1[t]:bv[3] > i1[t]:bv[3]))"
	"unrealizable core:.*\nenvironment counter-strategy:\n.*p[0-9]+ := [^\n]*i1\\[t[^\n]*\n.*HOA: v1\n.*--END--"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no counter-strategy|any inputs|UNKNOWN"
	NO_TRACE REQUIRES bv TIMEOUT 60)
# A read past the last step makes its comparison false: no o1 makes i1 follow it.
add_repl_test(ltl_features-explain_read_ahead_over_finite_traces
	"set ltl-semantics finite. explain F (o1[t]:bv[1] = i1[t+1]:bv[1])"
	"unrealizable core:.*\nenvironment counter-strategy:\n.*HOA: v1\n.*--END--"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no counter-strategy|any inputs|UNKNOWN"
	NO_TRACE REQUIRES bv TIMEOUT 60)
# A program over finite traces says where the trace ends, with its hidden
# output o__ltl_alive.
add_repl_test(ltl_features-export_strategy_over_finite_traces
	"set ltl-semantics finite. set ltl-export-strategy hoa. realizable F (o1[t]:bv[1] = i1[t]:bv[1])"
	"=== STRATEGY HOA ===\nHOA: v1\n.*tau-atom: [^\n]*o__ltl_alive\\[t\\]"
	NO_FAIL_REGEX NO_TRACE REQUIRES bv TIMEOUT 60)
# With the direct fixpoint route off, the data game and the safety pipeline
# build no strategy of the environment, and each says so.
add_repl_test(ltl_features-explain_data_game_core_of_the_pipeline
	"explain G (F (o1[t]:bv[3] > i1[t]:bv[3]))"
	"unrealizable core:.*no counter-strategy: the verdict rests on the data game"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|\nenvironment counter-strategy:|UNKNOWN"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv TIMEOUT 60)
add_repl_test(ltl_features-explain_safety_core_of_the_pipeline
	"explain G (o1[t]:bv[3] > i1[t]:bv[3])"
	"unrealizable core:.*no counter-strategy: the verdict rests on the Tau fixpoints"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|\nenvironment counter-strategy:|UNKNOWN"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES bv TIMEOUT 60)

# a bound that one decision's strategy exceeds keeps that verdict, and the
# next one's
add_multiline_repl_test(ltl_features-cap_does_not_reach_next_decision
	"above ltl-strategy-max-states \\(1\\).*: T.*: F"
	"set ltl-strategy-max-states 1"
	"realizable (G(o1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 0))) && (G(o1[t]:bv[1] = 0 -> F(o1[t]:bv[1] = 1)))"
	"set ltl-strategy-max-states 0"
	"realizable F(i1[t]:bv[1] = 1)"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt NO_FAIL_REGEX)

# a recurrence relation only looks back
add_repl_test(ltl_features-forward_offset_in_recurrence_refused
	"f[n](x) := f[n+1](x)"
	"a forward offset \\[n\\+k\\] is not allowed in a recurrence relation" NO_FAIL_REGEX)

# The run that checks a realizable verdict keeps a right one
add_repl_test(ltl_features-self_check_keeps_realizable
	"set ltl-self-check-steps 64. realizable (always i1[t]:bv[1] = 1) -> (always (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
# The trace holds no marker of a written warm-up, so the right side of this
# until is open at the step that meets it. A later false left side refutes
# nothing.
add_repl_test(ltl_features-self_check_open_right_side
	"set ltl-self-check-steps 64. realizable (o1[t+1]:bv[1] = 1) U (o1[t+1]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_features-self_check_open_right_side_weak
	"set ltl-self-check-steps 64. realizable (o1[t+1]:bv[1] = 1) W (o2[t+1]:bv[1] = 1 && o1[t+1]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
# The check reads nested past operators in time linear in its steps: this one
# took minutes at 64 steps when each `since` read its whole past again.
add_repl_test(ltl_features-self_check_nested_since_is_fast
	"set ltl-self-check-steps 64. realizable always ((O (((i1[t]:bv[1] = 0) S (i1[t]:bv[1] = 1)) S (i1[t]:bv[1] = 1))) T ((((i1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)) T ((o2[t]:bv[1] = 1) S (i1[t]:bv[1] = 1))) S (((i1[t]:bv[1] = 1) S (o2[t]:bv[1] = 1)) S (!(o1[t]:bv[1] = 0)))))"
	": T" REQUIRES ltlsynt TIMEOUT 30)
add_repl_test(ltl_features-self_check_prints_no_step_line
	"realizable F([t >= 3])"
	": T" FAIL_REGEX "currently no output" REQUIRES ltlsynt)
add_repl_test(ltl_features-self_check_off
	"set ltl-self-check-steps 0. realizable (o1[t]:bv[1] = 0) U (o1[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt)
# The check holds its trees and cannot sweep them, so the store only grows
# while it runs; it counts under the memory limit of the command, as any
# memory. Under a limit the check stays within, it runs on to its verdict.
add_repl_test(ltl_features-self_check_runs_under_a_memory_limit
	"set memory-limit 4096. realizable G(o1[t]:bv[1] = i1[t]:bv[1]) && F(o2[t]:bv[1] = 1)"
	"%1: T" FAIL_REGEX "self-check stopped|contradicts itself|memory limit reached|Aborted|core dumped"
	REQUIRES ltlsynt TIMEOUT 60)

# Assume-guarantee: the README's arbiter and response specifications are
# realizable with their assumptions and unrealizable without them
add_repl_test(ltl_features-assume_guarantee_arbiter_realizable
	"realizable ((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_features-assume_guarantee_arbiter_without_assumption_unrealizable
	"realizable (G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0))"
	": F" REQUIRES ltlsynt)
add_repl_test(ltl_features-assume_guarantee_response_realizable
	"realizable ((G (F i1[t]:bv[1] = 1))) -> ((G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1)))"
	": T" REQUIRES ltlsynt)

# The arbiter of five clients, each request served under the assumption that
# each client lets go infinitely often. One proposition stands for both
# values of each bv[1] stream, so ltlsynt sees five inputs and five outputs
# and the verdict takes seconds, well within the timeout. Its strategy has
# about 145 states. Their one-hot encoding, a left fold of 10,440
# exclusions, overflowed the stack after the verdict was printed; in binary
# they take 8 state bits and the encoding fits the bounds that guard the
# stack (ltl_executable_max_depth, ltl_executable_max_width), so the
# self-check runs the program of the verdict and finds nothing: no warning
# that it did not run or stopped, no finding, no crash.
set(_tau_arbiter_self_check_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|self-check did not run|self-check stopped at step|contradicts itself|Segmentation fault|core dumped|Aborted")
add_repl_test(ltl_features-assume_guarantee_arbiter_of_five_clients
	"realizable ((G(F(i1[t]:bv[1] = 0))) && (G(F(i2[t]:bv[1] = 0))) && (G(F(i3[t]:bv[1] = 0))) && (G(F(i4[t]:bv[1] = 0))) && (G(F(i5[t]:bv[1] = 0)))) -> ((G(!(o1[t]:bv[1] = 1 && o2[t]:bv[1] = 1) && !(o1[t]:bv[1] = 1 && o3[t]:bv[1] = 1) && !(o1[t]:bv[1] = 1 && o4[t]:bv[1] = 1) && !(o1[t]:bv[1] = 1 && o5[t]:bv[1] = 1) && !(o2[t]:bv[1] = 1 && o3[t]:bv[1] = 1) && !(o2[t]:bv[1] = 1 && o4[t]:bv[1] = 1) && !(o2[t]:bv[1] = 1 && o5[t]:bv[1] = 1) && !(o3[t]:bv[1] = 1 && o4[t]:bv[1] = 1) && !(o3[t]:bv[1] = 1 && o5[t]:bv[1] = 1) && !(o4[t]:bv[1] = 1 && o5[t]:bv[1] = 1))) && (G(i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1))) && (G(i2[t]:bv[1] = 1 -> F(o2[t]:bv[1] = 1))) && (G(i3[t]:bv[1] = 1 -> F(o3[t]:bv[1] = 1))) && (G(i4[t]:bv[1] = 1 -> F(o4[t]:bv[1] = 1))) && (G(i5[t]:bv[1] = 1 -> F(o5[t]:bv[1] = 1))))"
	": T" REQUIRES ltlsynt TIMEOUT 30
	FAIL_REGEX "${_tau_arbiter_self_check_fail}")
# The same arbiter with its exclusion written o_a = 0 || o_b = 0: over bv[1]
# o_a = 0 is the negation of the grants' o_a = 1, and the hybrid split takes
# it apart as it does !(o_a = 1 && o_b = 1). Kept whole, it took 86 s. Its
# self-check runs and finds nothing, as above.
add_repl_test(ltl_features-assume_guarantee_arbiter_of_five_clients_zero_spelling
	"realizable ((G(F(i1[t]:bv[1] = 0))) && (G(F(i2[t]:bv[1] = 0))) && (G(F(i3[t]:bv[1] = 0))) && (G(F(i4[t]:bv[1] = 0))) && (G(F(i5[t]:bv[1] = 0)))) -> ((G((o1[t]:bv[1] = 0 || o2[t]:bv[1] = 0) && (o1[t]:bv[1] = 0 || o3[t]:bv[1] = 0) && (o1[t]:bv[1] = 0 || o4[t]:bv[1] = 0) && (o1[t]:bv[1] = 0 || o5[t]:bv[1] = 0) && (o2[t]:bv[1] = 0 || o3[t]:bv[1] = 0) && (o2[t]:bv[1] = 0 || o4[t]:bv[1] = 0) && (o2[t]:bv[1] = 0 || o5[t]:bv[1] = 0) && (o3[t]:bv[1] = 0 || o4[t]:bv[1] = 0) && (o3[t]:bv[1] = 0 || o5[t]:bv[1] = 0) && (o4[t]:bv[1] = 0 || o5[t]:bv[1] = 0))) && (G(i1[t]:bv[1] = 1 -> F(o1[t]:bv[1] = 1))) && (G(i2[t]:bv[1] = 1 -> F(o2[t]:bv[1] = 1))) && (G(i3[t]:bv[1] = 1 -> F(o3[t]:bv[1] = 1))) && (G(i4[t]:bv[1] = 1 -> F(o4[t]:bv[1] = 1))) && (G(i5[t]:bv[1] = 1 -> F(o5[t]:bv[1] = 1))))"
	": T" REQUIRES ltlsynt TIMEOUT 30
	FAIL_REGEX "${_tau_arbiter_self_check_fail}")
# Only the comparison another proposition holds leaves its subformula: of a
# hundred one-bit streams one is a goal too, and the other 99 comparisons
# stay one proposition. The goal o1 = 1 is the negation of o1 = 0 (the
# comparisons of one bv[1] stream form one class), so it reads as !p1 and
# there are two data subformulas. Split whole, the exclusion gave 52 data
# subformulas and took seven times as long.
add_repl_test(ltl_features-hybrid_takes_only_the_shared_comparison_out
	"ltl G(o1[t]:bv[1] = 0 || o2[t]:bv[1] = 0 || o3[t]:bv[1] = 0 || o4[t]:bv[1] = 0 || o5[t]:bv[1] = 0 || o6[t]:bv[1] = 0 || o7[t]:bv[1] = 0 || o8[t]:bv[1] = 0 || o9[t]:bv[1] = 0 || o10[t]:bv[1] = 0 || o11[t]:bv[1] = 0 || o12[t]:bv[1] = 0 || o13[t]:bv[1] = 0 || o14[t]:bv[1] = 0 || o15[t]:bv[1] = 0 || o16[t]:bv[1] = 0 || o17[t]:bv[1] = 0 || o18[t]:bv[1] = 0 || o19[t]:bv[1] = 0 || o20[t]:bv[1] = 0 || o21[t]:bv[1] = 0 || o22[t]:bv[1] = 0 || o23[t]:bv[1] = 0 || o24[t]:bv[1] = 0 || o25[t]:bv[1] = 0 || o26[t]:bv[1] = 0 || o27[t]:bv[1] = 0 || o28[t]:bv[1] = 0 || o29[t]:bv[1] = 0 || o30[t]:bv[1] = 0 || o31[t]:bv[1] = 0 || o32[t]:bv[1] = 0 || o33[t]:bv[1] = 0 || o34[t]:bv[1] = 0 || o35[t]:bv[1] = 0 || o36[t]:bv[1] = 0 || o37[t]:bv[1] = 0 || o38[t]:bv[1] = 0 || o39[t]:bv[1] = 0 || o40[t]:bv[1] = 0 || o41[t]:bv[1] = 0 || o42[t]:bv[1] = 0 || o43[t]:bv[1] = 0 || o44[t]:bv[1] = 0 || o45[t]:bv[1] = 0 || o46[t]:bv[1] = 0 || o47[t]:bv[1] = 0 || o48[t]:bv[1] = 0 || o49[t]:bv[1] = 0 || o50[t]:bv[1] = 0 || o51[t]:bv[1] = 0 || o52[t]:bv[1] = 0 || o53[t]:bv[1] = 0 || o54[t]:bv[1] = 0 || o55[t]:bv[1] = 0 || o56[t]:bv[1] = 0 || o57[t]:bv[1] = 0 || o58[t]:bv[1] = 0 || o59[t]:bv[1] = 0 || o60[t]:bv[1] = 0 || o61[t]:bv[1] = 0 || o62[t]:bv[1] = 0 || o63[t]:bv[1] = 0 || o64[t]:bv[1] = 0 || o65[t]:bv[1] = 0 || o66[t]:bv[1] = 0 || o67[t]:bv[1] = 0 || o68[t]:bv[1] = 0 || o69[t]:bv[1] = 0 || o70[t]:bv[1] = 0 || o71[t]:bv[1] = 0 || o72[t]:bv[1] = 0 || o73[t]:bv[1] = 0 || o74[t]:bv[1] = 0 || o75[t]:bv[1] = 0 || o76[t]:bv[1] = 0 || o77[t]:bv[1] = 0 || o78[t]:bv[1] = 0 || o79[t]:bv[1] = 0 || o80[t]:bv[1] = 0 || o81[t]:bv[1] = 0 || o82[t]:bv[1] = 0 || o83[t]:bv[1] = 0 || o84[t]:bv[1] = 0 || o85[t]:bv[1] = 0 || o86[t]:bv[1] = 0 || o87[t]:bv[1] = 0 || o88[t]:bv[1] = 0 || o89[t]:bv[1] = 0 || o90[t]:bv[1] = 0 || o91[t]:bv[1] = 0 || o92[t]:bv[1] = 0 || o93[t]:bv[1] = 0 || o94[t]:bv[1] = 0 || o95[t]:bv[1] = 0 || o96[t]:bv[1] = 0 || o97[t]:bv[1] = 0 || o98[t]:bv[1] = 0 || o99[t]:bv[1] = 0 || o100[t]:bv[1] = 0) && G(F(o1[t]:bv[1] = 1))"
	"Data subformulas [(]2[)]:[^~]*REALIZABLE" FAIL_REGEX "UNREALIZABLE|UNKNOWN|Error"
	ENV TAU_LTL_FIXPOINT_ROUTE=off FLAGS --bv-widening false REQUIRES ltlsynt TIMEOUT 60)

# `x = 0`, `x != 1` and `x = 1` of one bv[1] stream form one class, which one
# proposition stands for: the skeleton has one proposition per stream and
# its first strategy meets the data. A proposition per member, tied only by
# the consistency constraints, gave a first strategy no data meets.
set(_o1 "o1[t]:bv[1]")
set(_o2 "o2[t]:bv[1]")
set(_i1 "i1[t]:bv[1]")
set(_both_values "G(${_o1} = 1 -> F(${_o1} = 0)) && G(${_o1} = 0 -> F(${_o1} = 1)) && G(${_o2} = 1 -> F(${_o2} = 0)) && G(${_o2} = 0 -> F(${_o2} = 1))")
add_repl_test(ltl_features-one_proposition_per_class_of_atoms
	"ltl G(${_o1} = 1 -> F(${_o1} = 0)) && G(${_o1} = 0 -> F(${_o1} = 1))"
	"Data (atoms|subformulas) \\(1\\)" FAIL_REGEX "ABA-infeasible"
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt bv)
add_raw_repl_test(ltl_features-one_proposition_per_class_runs_both_values
	"printf 'run 8 steps ${_both_values}.\\nq\\n' | ${TAU_RUN} --color=false -S error | awk '/ := /{ v[substr($1, 1, index($1, \"[\") - 1) $3] = 1 } END { if (v[\"o10\"] && v[\"o11\"] && v[\"o20\"] && v[\"o21\"]) print \"both values of each output\" }'"
	"both values of each output" NO_FAIL_REGEX REQUIRES ltlsynt bv)
# the verdicts over the members of a class are those of the atoms themselves
add_repl_test(ltl_features-class_of_atoms_sat_always_against_eventually
	"sat G(${_o1} = 1) && F(${_o1} != 1)" ": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-class_of_atoms_sat_equal_members
	"sat (G(${_o1} = 0 -> ${_o1} != 1)) && (F(${_o1} = 0)) && (G(${_o1} != 0))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-class_of_atoms_realizable_alternation
	"realizable G(${_o1} != 1 -> F(${_o1} = 1)) && G(${_o1} = 1 -> F(${_o1} != 1))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-class_of_atoms_unrealizable_by_equal_inputs
	"realizable G(${_i1} = 1 -> F(${_o1} != 1)) && G(${_i1} != 0 -> G(${_o1} = 1))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-class_of_atoms_realizable_by_complement_inputs
	"realizable G(${_i1} != 0 -> F(${_o1} = 0)) && G(${_i1} = 0 -> F(${_o1} != 0))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-class_of_atoms_valid
	"valid (G(${_o1} = 0)) -> (G(${_o1} != 1))" ": T" REQUIRES ltlsynt bv)

# once and historically outside sat: a game, an execution and a validity
add_repl_test(ltl_features-once_tracks_an_input_realizable
	"realizable G(${_o1} = 1 <-> once i1[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-historically_tracks_an_input_realizable
	"realizable G(${_o1} = 1 <-> historically i1[t]:bv[1] = 1)"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-historically_of_input_unrealizable
	"realizable F(historically i1[t]:bv[1] = 1)"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-historically_against_always_unrealizable
	"unrealizable (G(${_o1} = 1)) && (F(historically ${_o1} = 0))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-always_gives_once_valid
	"valid (G(${_o1} = 1)) -> (G(once ${_o1} = 1))"
	": T" REQUIRES ltlsynt bv)
add_repl_test(ltl_features-historically_never_recurs_after_a_one_unsat
	"sat (G(F(${_o1} = 1))) && (G(F(historically ${_o1} = 0)))"
	": F" REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_features-once_run
	"o1\\[0\\] := 0\n.*o1\\[1\\] := 1\n.*o1\\[2\\] := 1\n.*o1\\[3\\] := 1"
	STDIN "run 4 steps G(o1[t]:bv[1] = 1 <-> once i1[t]:bv[1] = 1).\\n0\\n1\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt bv)
add_multiline_repl_test(ltl_features-historically_run
	"o1\\[0\\] := 1\n.*o1\\[1\\] := 0\n.*o1\\[2\\] := 0"
	STDIN "run 3 steps G(o1[t]:bv[1] = 1 <-> historically i1[t]:bv[1] = 1).\\n1\\n0\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt bv)

# the binary and past operators over qint and hsb, whose other LTL cases are
# G and F only
set(_q "{[0,1)}:qint")
set(_h "{top}:hsb")
foreach(_ba qint hsb)
	if(_ba STREQUAL "qint")
		set(_v "${_q}")
	else()
		set(_v "${_h}")
	endif()
	add_repl_test(ltl_features-${_ba}-until_of_input_unrealizable
		"realizable (o1[t]:${_ba} = ${_v}) U (i1[t]:${_ba} = ${_v})"
		": F" REQUIRES ltlsynt)
	add_repl_test(ltl_features-${_ba}-release_of_input_unrealizable
		"realizable (o1[t]:${_ba} = ${_v}) R (i1[t]:${_ba} = ${_v})"
		": F" REQUIRES ltlsynt)
	add_repl_test(ltl_features-${_ba}-weak_until_of_input_realizable
		"realizable (o1[t]:${_ba} = ${_v}) W (i1[t]:${_ba} = ${_v})"
		": T" REQUIRES ltlsynt)
	add_repl_test(ltl_features-${_ba}-since_of_output_realizable
		"realizable G((i1[t]:${_ba} = ${_v}) S (o1[t]:${_ba} = ${_v}))"
		": T" REQUIRES ltlsynt)
	add_repl_test(ltl_features-${_ba}-trigger_of_input_unrealizable
		"realizable G((o1[t]:${_ba} = ${_v}) T (i1[t]:${_ba} = ${_v}))"
		": F" REQUIRES ltlsynt)
endforeach()
add_repl_test(ltl_features-hsb-until_of_output_realizable
	"realizable (i1[t]:hsb = ${_h}) U (o1[t]:hsb = ${_h})"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_features-qint-once_tracks_an_input_realizable
	"realizable G(o1[t]:qint = ${_q} <-> once i1[t]:qint = ${_q})"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_features-qint-historically_against_always_unsat
	"sat (G(o1[t]:qint = ${_q})) && (F(historically o1[t]:qint != ${_q}))"
	": F" REQUIRES ltlsynt)
# i1 stays 0, so o1 is kept in the interval
add_multiline_repl_test(ltl_features-qint-weak_until_run
	"o1\\[0\\] := \\[0, 1\\)\n.*o1\\[1\\] := \\[0, 1\\)\n.*o1\\[2\\] := \\[0, 1\\)\n"
	STDIN "run 3 steps (o1[t]:qint = ${_q}) W (i1[t]:qint = ${_q}).\\n0\\n0\\n0\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt)

# The time limit bounds the game tau solves as it bounds the ltlsynt child.
# Every statement starts at step 0: the time constraint covers the read.
add_repl_test(ltl_features-data_game_within_time_limit
	"set time-limit 1. realizable F([t > 799] && o1[t-800]:bv[1] = 1)"
	"time limit reached" REQUIRES ltlsynt bv NO_FAIL_REGEX
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# The run of the check also returns the uninterpreted constants a step
# solved; read as stream values they crashed the check.
add_repl_test(ltl_features-self_check_skips_solved_constants
	"realizable F (o1[t]:sbf = <:c>)"
	": T" FAIL_REGEX "Segmentation|Aborted|core dumped" REQUIRES ltlsynt)
