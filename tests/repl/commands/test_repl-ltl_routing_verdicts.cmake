#
# Which procedure decides a formula, and what the commands say about it: a
# Boolean combination of temporal clauses over inputs, the trace of `ltl`,
# the warning on a prefix operator that takes a
# connective, and the counter-strategy of `ltl-witness`. Every case up to the
# qlt section is over bv[1], where each verdict has one right answer.
#

# A strategy may wait for the inputs before it picks the disjunct to fulfil:
# the assumption of `(G A) -> (G B)` over an input is one disjunct, and
# neither is realizable alone.
add_repl_test(ltl_routing-implication_over_input_sat
	"sat (always i1[t]:bv[1] = 1) -> (always (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_routing-two_input_assumption_realizable
	"realizable (always !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1)) -> ((always (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (always (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)))"
	": T" REQUIRES ltlsynt)
# `F(o1 = 1)` is equivalent, so `sat` agrees with `realizable`
add_repl_test(ltl_routing-sometimes_disjunction_sat
	"sat (F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1)) || (F (i1[t]:bv[1] != 1 && o1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
add_repl_test(ltl_routing-sometimes_or_always_sat
	"sat (sometimes i1[t]:bv[1] = 0) || (always (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))"
	": T" REQUIRES ltlsynt)
# valid implies sat
add_repl_test(ltl_routing-valid_disjunction_sat
	"sat (F (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1)) || (F (i1[t]:bv[1] = 1 && o1[t]:bv[1] != 1)) || (G (i1[t]:bv[1] != 1))"
	": T" REQUIRES ltlsynt)
# each disjunct needs the input to stay put, and the environment moves it
add_repl_test(ltl_routing-always_disjunction_over_input_unrealizable
	"realizable (G (o1[t]:bv[1] = 0 && i1[t]:bv[1] = 0)) || (G (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))"
	": F" REQUIRES ltlsynt)
# the run of the implication waits for the inputs: o1 follows the
# assumption while it holds
add_multiline_repl_test(ltl_routing-run_implication_over_input
	"o1\\[0\\] := 1"
	STDIN "run (always i1[t]:bv[1] = 1) -> (always (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)).\\n1\\n0\\n1\\n1\\nq\\nq\\n"
	FAIL_REGEX "unsat|Error" REQUIRES ltlsynt)

# The trace of `ltl` ends with the verdict `realizable` gives
add_repl_test(ltl_routing-ltl_trace_implication_realizable
	"ltl (always i1[t]:bv[1] = 1) -> (always (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1))"
	"Strategy: .*\nREALIZABLE" REQUIRES ltlsynt)


# Temporal operators bind as in Spot: a prefix operator binds tighter than
# a binary temporal one, which binds tighter than every connective; the
# binary temporal operators group to the right
add_repl_test(ltl_routing-prefix_operator_binds_tighter_than_and
	"G o1[t] = 0 && F o2[t] = 1"
	": .*always o1\\[t\\] = 0" FAIL_REGEX "always \\(" NO_TRACE)
add_repl_test(ltl_routing-prefix_operator_binds_tighter_than_until
	"G o1[t] = 0 U o2[t] = 1"
	": always o1\\[t\\] = 0 U o2\\[t\\] = 1" NO_TRACE)
add_repl_test(ltl_routing-parenthesized_prefix_operand
	"G(o1[t] = 0 U o2[t] = 1)"
	": always \\(o1\\[t\\] = 0 U o2\\[t\\] = 1\\)" NO_TRACE)
add_repl_test(ltl_routing-until_binds_tighter_than_and
	"o1[t] = 0 U o2[t] = 1 && o3[t] = 0"
	": .*o1\\[t\\] = 0 U o2\\[t\\] = 1" FAIL_REGEX "U \\(" NO_TRACE)
add_repl_test(ltl_routing-mixed_binary_temporal_groups_right
	"o1[t] = 0 R o2[t] = 1 U o3[t] = 0"
	": o1\\[t\\] = 0 R \\(o2\\[t\\] = 1 U o3\\[t\\] = 0\\)" NO_TRACE)
# `!a U a` is `(!a) U a`, that is `F a`, which `G !a` contradicts
add_repl_test(ltl_routing-negation_binds_tighter_than_until
	"sat !o1[t]:bv[1] = 1 U o1[t]:bv[1] = 1 && G o1[t]:bv[1] = 0"
	": F" REQUIRES ltlsynt)

# The counter-strategy of an unrealizable spec is the environment's, and
# names the atom each prop stands for. The environment picks an input before
# it sees the output of that step, so it reads the outputs one step back.
add_repl_test(ltl_routing-witness_names_atoms
	"set ltl-witness on. realizable (G (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 0)) && (F (o1[t]:bv[1] = 1))"
	"ENV COUNTER-STRATEGY.*\n  p[0-9]+ := i1\\[t\\]:bv\\[1\\] = [01]\n.*HOA: v1\n.*--END--"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|:= [^\n]*o1\\[t\\]|%1: T")

# The `ltl` trace prints each atom as written, not in its normal form
# `o1[t]:bv[1]' = 0`
add_repl_test(ltl_routing-ltl_atoms_as_written
	"ltl G(F(o1[t]:bv[1] = 1 && i1[t]:bv[1] = 0))"
	"p[0-9]  :=  [^\n]*o1\\[t\\]:bv\\[1\\] = 1[^\n]*\n"
	FAIL_REGEX "Error|:=  [^\n]*'" NO_TRACE REQUIRES ltlsynt)
# The witness legend prints each atom as the normalizer spells it, here the
# implication's `o1 != 1` as `o1 = 0`, never in the complement form
add_repl_test(ltl_routing-witness_atoms_without_complement
	"set ltl-witness on. realizable (G (o1[t]:bv[1] = 1 -> i1[t]:bv[1] = 0)) && (F (o1[t]:bv[1] = 1))"
	"p[0-9] := o1\\[t\\]:bv\\[1\\] = 0\n"
	FAIL_REGEX "Error|p[0-9] := [^\n]*'" NO_TRACE
	ENV TAU_LTL_FIXPOINT_ROUTE=off REQUIRES ltlsynt)
# The counter-strategy shows only with an UNREALIZABLE verdict: ltlsynt
# finds one on the abstraction of F i[t+1] <= i[t] (the byte rising for
# ever, which no byte can do), and the data game answers T. Every statement
# starts at step 0, so the read is written forward.
add_repl_test(ltl_routing-witness_none_for_a_realizable_verdict
	"set ltl-witness on. realizable F i[t+1]:bv[8] <= i[t]"
	"(^|\n)%1: T(\r?\n|$)"
	FAIL_REGEX "Error|UNKNOWN|ENV COUNTER-STRATEGY|HOA: v1|Segmentation|core dumped|Assertion"
	NO_TRACE REQUIRES bv)
# CONTROL: an unrealizable formula still prints its counter-strategy.
add_repl_test(ltl_routing-witness_printed_for_an_unrealizable_verdict
	"set ltl-witness on. realizable F(i1[t]:bv[1] = 0 && o1[t]:bv[1] = 1)"
	"ENV COUNTER-STRATEGY \\(UNREAL witness\\) ===\n.*%1: F|%1: F.*ENV COUNTER-STRATEGY \\(UNREAL witness\\) ===\n"
	FAIL_REGEX "Error|UNKNOWN|%1: T|Segmentation|core dumped|Assertion"
	NO_TRACE REQUIRES bv)

# Over finite traces a negated conjunction of temporal clauses stays whole,
# and its value past the end of the trace is read through the conjunction.
# The system never sets o2 to 0, so the F fails and the negation holds.
add_repl_test(ltl_routing-finite_negated_conjunction_realizable
	"realizable !((G(F(o1[t]:bv[1] = 1))) && (F(o2[t]:bv[1] = 0)))"
	": T" ENV TAU_LTL_SEMANTICS=finite REQUIRES ltlsynt)

#
# qlt: the procedures of the dense order, the data game over its order
# types and the revision with the retired pwr-semantic on.
#

# Ten output propositions and one over the input: a constant output above 10
# wins, and the default path, whose data game decides qlt, finds a strategy.
set(_qlt_constant_output "")
foreach(_k RANGE 1 9)
	string(APPEND _qlt_constant_output "(F(o1[t]:qlt != {${_k}}:qlt)) && ")
endforeach()
string(APPEND _qlt_constant_output
	"((G(o1[t]:qlt > {10}:qlt)) || (F(o1[t]:qlt > i1[t]:qlt)))")
add_repl_test(ltl_routing-qlt_constant_output_beside_ten_propositions
	"ltl ${_qlt_constant_output}"
	"p10  :=  i1\\[t\\]:qlt < o1\\[t\\]:qlt\n.*[\r\n]REALIZABLE"
	FAIL_REGEX "UNREALIZABLE|Error" NO_TRACE ENV TAU_LTL_FIXPOINT_ROUTE=off
	REQUIRES ltlsynt qlt)

# pwr-semantic is deprecated and has no effect: with it on, a clause the
# update contradicts is revised by the default fast-mode revision, and the
# update replaces it: a clause over the previous output, covered by a time
# constraint as every statement starts at step 0 (the inputs are read from
# step 0, so the update arrives there and the kept u = i1 may print guarded),
add_multiline_repl_test(ltl_routing-qlt_semantic_revision_over_the_previous_output
	"Updated specification \\([0-9]+ chars\\): always \\((u\\[t\\]:tau = i1\\[t\\]:tau|\\(u\\[t\\]:tau = i1\\[t\\]:tau \\|\\| \\[t <= 0\\]\\)) && o1\\[t-1\\]:qlt < o1\\[t\\]:qlt\\)\n.*Execution step: 2\n"
	STDIN "disable benchmarks\\nset pwr-semantic on\\nset revision-by-rules off\\nrun 3 steps (always u[t] = i1[t]) && (G ([t > 0] -> o1[t]:qlt < o1[t-1]:qlt)).\\nG (o1[t]:qlt > o1[t-1]:qlt).\\nF.\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt qlt)
# one over the output two steps back, which no slot holds, written at step 1,
# so that it reads o1[0] at step 2,
add_multiline_repl_test(ltl_routing-qlt_semantic_revision_two_steps_back
	"Updated specification \\([0-9]+ chars\\): always \\([^\n]*o1\\[t-2\\]:qlt < o1\\[t\\]:qlt\\)\n.*Execution step: 3\n"
	STDIN "disable benchmarks\\nset pwr-semantic on\\nset revision-by-rules off\\nrun 4 steps (always u[t] = i1[t]) && (G ([t > 1] -> o1[t]:qlt < o1[t-2]:qlt)).\\nF.\\nG (o1[t]:qlt > o1[t-2]:qlt).\\nF.\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt qlt)
# and a data subformula whose comparisons read the current and the previous
# output, so that it holds a warm-up of its own. After the update o1 stays
# above 6, from step 1, the step the update takes effect at: the update reads
# no step before its own (README, pointwise revision details). The kept
# u = i1 is covered by a time constraint, as every statement starts at step
# 0.
add_multiline_repl_test(ltl_routing-qlt_semantic_revision_of_mixed_lookbacks
	"Updated specification \\([0-9]+ chars\\): always \\((u\\[t\\]:tau = i1\\[t\\]:tau|\\(u\\[t\\]:tau = i1\\[t\\]:tau \\|\\| \\[t <= 0\\]\\)) && \\{ 6 \\}:qlt < o1\\[t\\]:qlt\\)\n.*o1\\[1\\] := 7\n.*o1\\[2\\] := 7\n"
	STDIN "disable benchmarks\\nset pwr-semantic on\\nset revision-by-rules off\\nrun 3 steps (always u[t] = i1[t]) && (G ([t > 0] -> ((o1[t]:qlt > {5}:qlt && o1[t-1]:qlt < {0}:qlt) || (o1[t]:qlt < {0}:qlt && o1[t-1]:qlt > {5}:qlt)))).\\nG (o1[t]:qlt > {6}:qlt).\\nF.\\nF.\\nq\\nq\\n"
	REQUIRES ltlsynt qlt)

# An ltlsynt that fails, or prints a strategy that is no HOA automaton
# (tests/repl/stubs), gives the default path no verdict, and the data game
# no game; each error stays in the report. A formula that reads no input is
# then decided by its satisfiability (T), whose program `run` cannot build
# with no strategy: the self-check does not run, and the verdict stands with
# a warning that says so, not as Tau contradicting itself (ebf48f83b). One
# that reads an input gets the error of the default path.
set(_qlt_stub_env "TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home")
set(_qlt_stub_fail "%[0-9]+: [TF]|UNKNOWN|synthesis backend failed|Aborted|core dumped")
set(_qlt_stub_sat_fail "%[0-9]+: F|contradicts itself|UNKNOWN|synthesis backend failed|Aborted|core dumped")
set(_qlt_stub_sat_unchecked "the self-check did not run, so the verdict is not checked: [^\n]*reads no input[^\n]*\n.*%1: T")
add_raw_repl_test(ltl_routing-qlt_failing_ltlsynt
	"${_qlt_stub_env} PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"realizable F(o1[t]:qlt > {0}:qlt)\""
	"internal error: ltlsynt exited without a verdict\n.*${_qlt_stub_sat_unchecked}"
	FAIL_REGEX "${_qlt_stub_sat_fail}" REQUIRES qlt shstub)
add_raw_repl_test(ltl_routing-qlt_garbled_strategy
	"${_qlt_stub_env} PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbled:$PATH ${TAU_RUN} -e \"realizable F(o1[t]:qlt > {0}:qlt)\""
	"the HOA strategy is not a HOA automaton[^\n]*\ninternal error: the strategy ltlsynt printed is not one tau reads\n.*${_qlt_stub_sat_unchecked}"
	FAIL_REGEX "${_qlt_stub_sat_fail}" REQUIRES qlt shstub)
add_raw_repl_test(ltl_routing-qlt_input_garbled_strategy
	"${_qlt_stub_env} PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbled:$PATH ${TAU_RUN} -e \"realizable G(F(o1[t]:qlt > i1[t]:qlt))\""
	"internal error: the strategy ltlsynt printed is not one tau reads"
	FAIL_REGEX "${_qlt_stub_fail}" REQUIRES qlt shstub)
