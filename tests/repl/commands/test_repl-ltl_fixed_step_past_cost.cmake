#
# Over infinite traces a later fixed step of a 2-bit stream compared with
# step t under since or trigger reads its held copy, as a wider one does:
# the clause is delayed and each past operator keeps to the steps it read.
# Split into its four values, with one latch per value and the testers of
# the past operator repeated for each, ltlsynt took a minute or more on
# these games, or did not finish them. ltl-fixed-step-split-max-bits splits
# over finite traces only. TIMEOUT guards the time of an optimized build.
#

include(add_repl_test)

# at step 0 the trigger needs o1[0] != i1[2], and the environment then sets
# i1[2] = o1[0]
add_repl_test(ltl_fixed_step_past_cost-trigger_two_bits
	"realizable G((o2[t]:bv[2] = {1}:bv[2]) T (o1[t]:bv[2] != i1[2]:bv[2]))"
	": F" FAIL_REGEX "UNKNOWN|rror" TIMEOUT 30 REQUIRES ltlsynt)
# the option at its default, set explicitly, splits nothing here
add_repl_test(ltl_fixed_step_past_cost-trigger_two_bits_option_set
	"set ltl-fixed-step-split-max-bits 2. realizable G((o2[t]:bv[2] = {1}:bv[2]) T (o1[t]:bv[2] != i1[2]:bv[2]))"
	": F" FAIL_REGEX "UNKNOWN|rror" TIMEOUT 30 REQUIRES ltlsynt)
add_repl_test(ltl_fixed_step_past_cost-trigger_two_bits_beside_a_liveness
	"realizable G F(o1[t]:bv[2] = i1[1]:bv[2]) && G((o2[t]:bv[2] = {1}:bv[2]) T (o1[t]:bv[2] != i1[2]:bv[2]))"
	": F" FAIL_REGEX "UNKNOWN|rror" TIMEOUT 30 REQUIRES ltlsynt)
# the system keeps o2 equal to the input from the start
add_repl_test(ltl_fixed_step_past_cost-since_two_bits_or_liveness
	"realizable G(((o1[t]:bv[2] = i1[1]:bv[2]) S (i1[t]:bv[2] = {3}:bv[2])) || G F(o2[t]:bv[2] = i1[t]:bv[2]))"
	": T" FAIL_REGEX "UNKNOWN|rror" TIMEOUT 30 REQUIRES ltlsynt)
# the steps before 2 are excused, and from step 2 on the system knows i1[2]
add_repl_test(ltl_fixed_step_past_cost-trigger_two_bits_excused
	"realizable G((o2[t]:bv[2] = {1}:bv[2]) T (o1[t]:bv[2] != i1[2]:bv[2] || [t < 2]))"
	": T" FAIL_REGEX "UNKNOWN|rror" TIMEOUT 30 REQUIRES ltlsynt)
# run plays it: from step 2 on o1 is i1[2], read when given. The PowerShell
# that pipes the input takes up to 25 s to start on a Windows arm64 runner.
add_multiline_repl_test(ltl_fixed_step_past_cost-trigger_two_bits_run
	"o1\\[2\\] := 3.*o1\\[3\\] := 3"
	STDIN "i1:bv[2] := in console.\\no1:bv[2] := out console.\\no2:bv[2] := out console.\\nrun 4 steps G((o2[t]:bv[2] = {1}:bv[2]) T (o1[t]:bv[2] = i1[2]:bv[2] || [t < 2])).\\n3\\nq\\nq\\n"
	FAIL_REGEX "UNKNOWN|not executable|Syntax Error|rror" TIMEOUT 60 REQUIRES ltlsynt)
