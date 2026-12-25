#
# sat command
#

include(add_repl_test)

# a refusal of a read before step 0, never a verdict
set(_sat_zero_verdict ": [TF](\r|\n|$)|Assertion|Segmentation fault|terminate called")

# the sat command checks if a Tau formula is satisfiable and prints T or F
add_repl_test(sat_cmd-t "sat T" ": T")
add_repl_test(sat_cmd-f "sat F" ": F")
add_repl_test(sat_cmd-formula "sat ex x (x = 0)" ": T")

# satisfiable formulas
add_repl_test(sat_cmd-wff_sat   "sat ex X (X = 0)"        ": T")
add_repl_test(sat_cmd-wff_sat2  "sat ex X (X != 0)"       ": T")
add_repl_test(sat_cmd-disjunct  "sat ex X, Y (X = 0 || Y = 0)" ": T")

# unsatisfiable formulas
add_repl_test(sat_cmd-contradiction "sat ex X (X = 0 && X != 0)" ": F")

# with rec-relation defs
add_repl_test(sat_cmd-rr_pred "p(X) := X = 0. sat ex t (p(t))" ": T")

# history references
add_repl_test(sat_cmd-mem_rel  "T.   sat %-0"  "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(sat_cmd-mem_abs  "T.   sat %1"   "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(sat_cmd-mem_last "T.   sat %"    "%1[^:]*: T.*%[0-9]+[^:]*: T")
add_repl_test(sat_cmd-mem_F    "F.   sat %"    "%1[^:]*: F.*%[0-9]+[^:]*: F")

# temporal_connectives
add_repl_test(sat_cmd-tc-g_a_and_g_b_disjoint_outputs "sat (G (o1[t] != 0)) && (G (o2[t] != 0))." ": T")
add_repl_test(sat_cmd-tc-g_a_and_g_b_disjoint_outputs_equivalent_form "sat G ((o1[t] != 0) && (o2[t] != 0))." ": T")
add_repl_test(sat_cmd-tc-each_conjunct_in_isolation_is_sat_o1 "sat G (o1[t] != 0)." ": T")
add_repl_test(sat_cmd-tc-each_conjunct_in_isolation_is_sat_o2 "sat G (o2[t] != 0)." ": T")
add_repl_test(sat_cmd-tc-g_a_eq_0_and_g_b_eq_0_is_sat "sat (G (o1[t] = 0)) && (G (o2[t] = 0))." ": T")
add_repl_test(sat_cmd-tc-g_a_neq_0_and_g_a_eq_0_is_unsat_contradiction "sat (G (o1[t] != 0)) && (G (o1[t] = 0))." ": F")
add_repl_test(sat_cmd-tc-g_and_g_disjoint_variables_sat "sat (G (o1[t] = 0)) && (G (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-g_and_g_shared_variable_consistent_sat "sat (G (o1[t] != 0)) && (G (o1[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-g_and_g_shared_variable_contradictory_unsat "sat (G (o1[t] = 0)) && (G (o1[t] = 1))." ": F")
add_repl_test(sat_cmd-tc-g_or_g_sat_either_witness "sat (G (o1[t] = 0)) || (G (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-g_or_g_same_variable_exclusive_choice_sat "sat (G (o1[t] = 0)) || (G (o1[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-g_contradiction_or_g_satisfiable_sat_via_right_disjunct "sat ((G (o1[t] = 0)) && (G (o1[t] = 1))) || (G (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-not_g_contradiction_sat_negation_of_unsat "sat ! ((G (o1[t] = 0)) && (G (o1[t] = 1)))." ": T")
add_repl_test(sat_cmd-tc-not_g_or_g_sat_negation_of_sat_disjunction "sat ! ((G (o1[t] = 0)) || (G (o1[t] = 1)))." ": T")
add_repl_test(sat_cmd-tc-g_implies_g_implication_sat "sat (G (o1[t] = 0)) -> (G (o2[t] = 0))." ": T")
add_repl_test(sat_cmd-tc-g_a_iff_g_a_biconditional_same_arg_sat "sat (G (o1[t] = 1)) <-> (G (o1[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-g_a_iff_f_a_same_a_hold_forever "sat (G (o1[t] = 1)) <-> (F (o1[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-f_and_f_disjoint_variables_sat "sat (F (o1[t] = 1)) && (F (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-f_and_g_sat "sat (F (o1[t] = 1)) && (G (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-f_or_f_sat "sat (F (o1[t] = 1)) || (F (o2[t] = 1))." ": T")
add_repl_test(sat_cmd-tc-f_implies_g_sat "sat (F (o1[t] = 1)) -> (G (o2[t] = 0))." ": T")
add_repl_test(sat_cmd-tc-triple_g_and_g_and_g_disjoint_variables "sat (G (o1[t] = 0)) && (G (o2[t] = 1)) && (G (o3[t] = 0))." ": T")
add_repl_test(sat_cmd-tc-triple_g_and_g_and_g_one_contradictory_pair "sat (G (o1[t] = 0)) && (G (o1[t] = 1)) && (G (o3[t] = 0))." ": F")
add_repl_test(sat_cmd-tc-quadruple_g_with_non_g_conjunct "sat (G (o1[t] = 0)) && (G (o2[t] = 1)) && (G (o3[t] = 0)) && (G (o4[t] = 1))." ": T")
# XOR: the C++ case now carries a real CHECK; the "no XOR support" note was stale.
add_repl_test(sat_cmd-tc-g_xor_g_negated_arg_sat "sat (G (o1[t] = 0)) ^^ (G (o1[t] = 1))." ": T")

# AP1-1: a definition set whose expansion oscillates (`f(x) := f(x)'`, the
# same shape as the normalize_cmd regressions above) fails to normalize.
# `sat` reports the structured normalization error instead of deciding a
# verdict, so no ": T"/": F" line is printed.
# The diagnostic contains "Error", so the case needs NO_FAIL_REGEX.
add_repl_test(sat_cmd-oscillating_definition
	"f(x) := f(x)'. sat f(1) = 0" "comes back to itself with the same arguments" NO_FAIL_REGEX)
# A definition given with the formula that negates its own call is the same
# oscillation. The time check of the specification expands it as written,
# with the double negations unfolded, and is refused the same way, at once,
# not after the time limit. The term spelling `'` too. The control, a double
# negation that two definitions build, still expands and is decided.
add_repl_test(sat_cmd-self_negating_definition_in_the_spec
	"sat f136(x) := !f136(x). ex y f136(y)."
	"comes back to itself with the same arguments" FAIL_REGEX "%[0-9]+: |time limit"
	FLAGS --time-limit 30 TIMEOUT 60)
add_repl_test(sat_cmd-self_complementing_definition_in_the_spec
	"sat f137(x) := f137(x)'. ex y f137(y) = 0."
	"comes back to itself with the same arguments" FAIL_REGEX "%[0-9]+: |time limit"
	FLAGS --time-limit 30 TIMEOUT 60)
add_repl_test(sat_cmd-double_negation_through_two_definitions_control
	"sat g136(x) := !h136(x). h136(x) := !(x = 0). g136(0)." ": T")
# GitHub #72: a conjunction of N clauses with pairwise disjoint variable
# support used to be decided by a single Boole decomposition over the whole
# formula -- a 2^N Shannon expansion, since no branch ever simplified a
# sibling clause. N=15 took ~15 s and N=18 timed out before the per-component
# block split; each component is now decided on its own, so N=20 is instant.
add_repl_test(sat_cmd-issue72_disjoint_support_ladder
	"sat always ((o0[t]=1 -> o1[t]=1) && (o10[t]=1 -> o11[t]=1) && (o20[t]=1 -> o21[t]=1) && (o30[t]=1 -> o31[t]=1) && (o40[t]=1 -> o41[t]=1) && (o50[t]=1 -> o51[t]=1) && (o60[t]=1 -> o61[t]=1) && (o70[t]=1 -> o71[t]=1) && (o80[t]=1 -> o81[t]=1) && (o90[t]=1 -> o91[t]=1) && (o100[t]=1 -> o101[t]=1) && (o110[t]=1 -> o111[t]=1) && (o120[t]=1 -> o121[t]=1) && (o130[t]=1 -> o131[t]=1) && (o140[t]=1 -> o141[t]=1) && (o150[t]=1 -> o151[t]=1) && (o160[t]=1 -> o161[t]=1) && (o170[t]=1 -> o171[t]=1) && (o180[t]=1 -> o181[t]=1) && (o190[t]=1 -> o191[t]=1))"
	": T" NO_TRACE TIMEOUT 60)
# A bounded stream cannot keep increasing or decreasing forever.
# The environment controls i1 and can always choose its maximum.
# Equality and non-strict comparison have solutions.
add_repl_test(sat_cmd-issue137_invariant_increase "sat G ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_always_increase "sat always ([t > 0] -> o1[t]:bv[2] > o1[t-1]:bv[2])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_decrease "sat G ([t > 0] -> o1[t]:bv[3] < o1[t-1]:bv[3])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_input "sat G (o1[t]:bv[2] > i1[t]:bv[2])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_input_lookback "sat G ([t > 0] -> o1[t]:bv[2] > i1[t-1]:bv[2])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_const_position "sat G (o1[t]:bv[2] = {1}:bv[2] && o1[1]:bv[2] = {2}:bv[2])." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_equal "sat G ([t > 0] -> o1[t]:bv[2] = o1[t-1]:bv[2])." ": T" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_input_geq "sat G (o1[t]:bv[2] >= i1[t]:bv[2])." ": T" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_invariant_unsat_fast "sat G (o1[t]:bv[2] > {3}:bv[2])." ": F" TIMEOUT 60)

# issue #130: equality substitution looped forever on a representative that
# contained its own class member and ended in std::bad_alloc
add_repl_test(sat_cmd-issue130_self_absorbing_x "sat ex x, y (x = x & y' && x' != 0)" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_self_absorbing_a "sat ex a, b (a = a & b && a' != 0)" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_negated_alias "sat ex x, y, z (x = x & y' && z = x')" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_sbf "sat ex x, y (x:sbf = x:sbf & y:sbf' && x:sbf' != 0)" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_normalize "n x = x & y' && x' != 0" ": .*x' != 0" TIMEOUT 30)

# The Boole decomposition of x1 ^ ... ^ xn is a DAG with two distinct
# cofactors per level but 2^n paths. The decomposition, the BDD build of its
# result, the equality substitution over it and the quantifier renaming must
# each process a shared subterm once, or n=32 never finishes.
add_repl_test(sat_cmd-xor_ladder_sat
	"sat ex x1, x10, x11, x12, x13, x14, x15, x16, x17, x18, x19, x2, x20, x21, x22, x23, x24, x25, x26, x27, x28, x29, x3, x30, x31, x32, x4, x5, x6, x7, x8, x9 (x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0)"
	": T" NO_TRACE TIMEOUT 60)
add_repl_test(sat_cmd-xor_ladder_valid
	"valid all x1, x10, x11, x12, x13, x14, x15, x16, x17, x18, x19, x2, x20, x21, x22, x23, x24, x25, x26, x27, x28, x29, x3, x30, x31, x32, x4, x5, x6, x7, x8, x9 (x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0)"
	": F" NO_TRACE TIMEOUT 60)
add_repl_test(sat_cmd-xor_ladder_quantified
	"valid all x10, x11, x12, x13, x14, x15, x16, x17, x18, x19, x20, x21, x22, x23, x24, x25, x26, x27, x28, x29, x3, x30, x31, x32, x4, x5, x6, x7, x8, x9 (all x1 ex x2 (x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0))"
	": T" NO_TRACE TIMEOUT 60)

# Both branches of the selector y hold the same parity, so the side is
# independent of y and is cleared of it. Reducing the cleared side to DNF
# built the 2^27 clauses of the parity, so the case never finished. The
# control is the same shape, small enough to be reduced, and stays F.
set(_parity "x1")
set(_parity_vars "y, x1")
foreach(_i RANGE 2 28)
	string(APPEND _parity " ^ x${_i}")
	string(APPEND _parity_vars ", x${_i}")
endforeach()
add_repl_test(sat_cmd-xor_independent_selector
	"sat ex ${_parity_vars} (y & (${_parity}) | y' & (${_parity})) = 0"
	": T" NO_TRACE TIMEOUT 60
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: F")
unset(_parity)
unset(_parity_vars)
add_repl_test(sat_cmd-xor_independent_selector_control
	"sat ex x1, x2, y ((y & (x1 ^ x2) | y' & (x1 ^ x2)) != 0 && x1 ^ x2 = 0)"
	": F" FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|: T")

# a top-level sometimes, alone or next to an always, is decided, not
# rejected as a Boolean combination of models
add_repl_test(sat_cmd-issue144_sometimes_tautology "sat sometimes (o1[t] = 0 || o1[t] != 0)" ": T")
add_repl_test(sat_cmd-issue144_sometimes_atom "sat sometimes o1[t] = 1" ": T")
add_repl_test(sat_cmd-issue144_sometimes_contradiction "sat sometimes (o1[t] = 1 && o1[t] = 0)" ": F")
add_repl_test(sat_cmd-issue144_always_and_sometimes "sat (always o1[t] = 1) && (sometimes o1[t] = 1)" ": T")
add_repl_test(sat_cmd-issue144_always_and_sometimes_conflict "sat (always o1[t] = 1) && (sometimes o1[t] = 0)" ": F")
add_repl_test(sat_cmd-issue144_sometimes_and_sometimes "sat (sometimes o1[t] = 1) && (sometimes o1[t] = 0)" ": T")
add_repl_test(sat_cmd-issue144_not_sometimes "sat !(sometimes o1[t] = 1)" ": T")
add_repl_test(sat_cmd-issue144_sometimes_lookback "sat sometimes ([t > 0] && o1[t] = 1 && o1[t-1] = 0)" ": T")
add_repl_test(sat_cmd-issue144_unsat_sometimes_atom "unsat sometimes o1[t] = 1" ": F")

# The verdict of an unsatisfiable temporal bv spec must not depend
# on its stream names (the bv definitional elimination keeps the readers of a
# definition it reuses from an earlier round)
add_repl_test(sat_cmd-issue143_o1_o2 "sat always ([t > 1] -> (!(((o2[t-1]:bv[2] = o2[t]) -> (o2[t-2] = o1[t-2]:bv[2]))) && ((o1[t] = o2[t-2]) <-> (o1[t-2] != o2[t]))))" ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue143_o2_o1 "sat always ([t > 1] -> (!(((o1[t-1]:bv[2] = o1[t]) -> (o1[t-2] = o2[t-2]:bv[2]))) && ((o2[t] = o1[t-2]) <-> (o2[t-2] != o1[t]))))" ": F" TIMEOUT 60)

# A sometimes target behind a delay chain of three or more stages is reached
# only after the initial segment the flag search covers directly, so the
# verdict rests on the reachability fixpoint of the flag
set(_chain3 "o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o4[0] = 0 && ([t > 0] -> (o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1]))")
set(_chain5 "o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o4[0] = 0 && o5[0] = 0 && o6[0] = 0 && ([t > 0] -> (o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1] && o5[t] = o4[t-1] && o6[t] = o5[t-1]))")
add_repl_test(sat_cmd-delay_chain3_sometimes_eq "sat (always (${_chain3})) && (sometimes o4[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain3_sometimes_neq "sat (always (${_chain3})) && (sometimes o4[t] != 0)" ": T")
add_repl_test(sat_cmd-delay_chain3_unsat "unsat (always (${_chain3})) && (sometimes o4[t] = 1)" ": F")
add_repl_test(sat_cmd-delay_chain3_valid_negation "valid !((always (${_chain3})) && (sometimes o4[t] = 1))" ": F")
add_repl_test(sat_cmd-delay_chain3_blocked "sat (always (${_chain3} && o1[t] = 0)) && (sometimes o4[t] = 1)" ": F")
add_repl_test(sat_cmd-delay_chain5_sometimes_mid "sat (always (${_chain5})) && (sometimes o4[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain5_sometimes_last "sat (always (${_chain5})) && (sometimes o6[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain3_bv "sat (always (o1[0]:bv[8] = 0 && o2[0]:bv[8] = 0 && o3[0]:bv[8] = 0 && o4[0]:bv[8] = 0 && ([t > 0] -> (o2[t]:bv[8] = o1[t-1]:bv[8] && o3[t]:bv[8] = o2[t-1]:bv[8] && o4[t]:bv[8] = o3[t-1]:bv[8])))) && (sometimes o4[t]:bv[8] = 1)" ": T")

# The inputs inside a sometimes are quantified universally, like every other
# input: the specification must reach the sometimes whatever the inputs do
add_repl_test(sat_cmd-sometimes_input_atom "sat sometimes i1[t] = 1" ": F")
add_repl_test(sat_cmd-sometimes_input_atom_unsat "unsat sometimes i1[t] = 1" ": T")
add_repl_test(sat_cmd-sometimes_input_lookback "sat sometimes ([t > 0] && i1[t-1] = 1)" ": F")
add_repl_test(sat_cmd-always_output_sometimes_input "sat (always o1[t] = 1) && (sometimes i1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_output_and_input "sat (sometimes o1[t] = 1) && (sometimes i1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_output_copies_input "sat sometimes o1[t] = i1[t]" ": T")
add_repl_test(sat_cmd-sometimes_output_differs_from_input "sat sometimes o1[t] != i1[t]" ": T")
add_repl_test(sat_cmd-sometimes_output_reacts "sat (always o1[t] = i1[t]) && (sometimes (i1[t] = 1 -> o2[t] = 1))" ": T")
add_repl_test(sat_cmd-sometimes_constant_output_vs_input "sat (always o1[t] = 0) && (sometimes o1[t] = i1[t])" ": F")
# adding a conjunct never makes a specification satisfiable
add_repl_test(sat_cmd-sometimes_follower_output "sat (always o1[t] = i1[t]) && (sometimes o1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_follower_stronger "sat (always o1[t] = i1[t]) && (sometimes (i1[t] = 1 && o1[t] = 1))" ": F")
add_repl_test(sat_cmd-negated_always_over_input "sat !(always i1[t] != 1)" ": F")
add_repl_test(sat_cmd-sometimes_follower_input "sat (always o1[t] = i1[t]) && (sometimes i1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_follower_other_input "sat (always o1[t] = i1[t]) && (sometimes i2[t] = o1[t])" ": F")
add_repl_test(sat_cmd-sometimes_follower_contradiction "sat (always o1[t] = i1[t]) && (sometimes o1[t] != i1[t])" ": F")
# a false verdict over an input points to the complement spelling
add_repl_test(sat_cmd-sometimes_input_hint "sat sometimes i1[t] = 1" "hint: `sometimes")
add_repl_test(sat_cmd-negated_always_input_hint "sat !(always i1[t] != 1)" "hint: `sometimes")
# sat agrees with realizable and with the full-LTL spelling
add_repl_test(sat_cmd-sometimes_input_realizable "realizable sometimes i1[t] = 1" ": F" REQUIRES ltlsynt)
add_repl_test(sat_cmd-sometimes_input_until "sat T U (i1[t] = 1)" ": F" REQUIRES ltlsynt)
# the step at which the sometimes holds may depend on the inputs: no single
# step forces it, but every input sequence reaches it
add_repl_test(sat_cmd-sometimes_input_dependent_step "sat sometimes ([t > 0] && (i1[t]:bv[1] = 1 || i1[t-1]:bv[1] = 0))" ": T" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_input_dependent_step2 "sat sometimes ([t > 1] && (i1[t-1]:bv[1] = 1 || i1[t-2]:bv[1] = 0))" ": T" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_input_constant_avoids "sat sometimes ([t > 0] && i1[t]:bv[1] != i1[t-1]:bv[1])" ": F" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_inputs_two_goals "sat (always ([t > 0] -> (o2[t-1]:bv[1] = 1 -> o1[t-1]:bv[1] = 1))) && (sometimes (o1[t]:bv[1] != i2[t]:bv[1])) && (sometimes ([t > 0] && i2[t]:bv[1] = 0 && o1[t]:bv[1] = o1[t-1]:bv[1]'))" ": F" TIMEOUT 60)

# Every clause starts at step 0, where each comparison that reads before
# step 0 has a truth value of its own. In the first case below the sometimes
# can hold only at step 0, where o2[t] = o1[t-1] and o1[t-1] = 1 read before
# step 0: their values decide it, so it is refused
add_repl_test(sat_cmd-warm_up_sometimes_first_step "sat (always (o1[t-1] = 1 && !(o2[t] = o1[t-1]))) && (sometimes o2[t] = 1)" "o1\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_sometimes_output "sat (always (o2[t] = 0 && o1[t-1] = 1)) && (sometimes o2[t] = 1)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_realizable "realizable (always (o2[t] = 0 && o1[t-1] = 1)) && (sometimes o2[t] = 1)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_continuation "sat (always ((i2[t] = o1[t-2] || o1[t-1] = 0) && o1[t-1] = o1[t])) && (sometimes i1[t] != o1[t])" "%1: F(\r|\n|$)" FAIL_REGEX "%1: T|Assertion|Segmentation fault|terminate called")
add_repl_test(sat_cmd-warm_up_same_lookback "sat (always (o2[t] = 0 && o1[t-1] = 1)) && (sometimes (o2[t] = 1 && o1[t-1] = 1))" ": F")
add_repl_test(sat_cmd-warm_up_none "sat (always o2[t] = 0) && (sometimes o2[t] = 1)" ": F")
# A comparison that normalization would drop as a tautology, such as
# o1[t-2] = o1[t-2], still has a truth value of its own at the steps where
# it reads before step 0, and fails there when that value is F. Where the
# values chosen there change the verdict on some trace, the case is refused
add_repl_test(sat_cmd-warm_up_tautology "sat (always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_unsat "unsat (always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_complement "sat (always (o2[t] = 1 && (o1[t-2] | o1[t-2]') = 1)) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_disjunction "sat (always (o2[t] = 1 && (o1[t-2] = 0 || o1[t-2] != 0))) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_own_always "sat (always o2[t] = 1) && (always o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_absorbed "sat (always o2[t] = 1) && (always (o2[t] = 1 || o1[t-2] = 0)) && (sometimes o2[t-1] = 0)" "reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_input "sat (always (o2[t] = 1 && i1[t-1] = i1[t-1])) && (sometimes o2[t] = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_tautology_bv "sat (always (o2[t]:bv[1] = 1 && o1[t-2]:bv[1] = o1[t-2]:bv[1])) && (sometimes o2[t-1]:bv[1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_realizable "realizable (always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes o2[t-1] = 0)" "o1\\[t-2\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_tautology_until "sat (G (o2[t] = 1 && o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))" "reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
# beside o2 = 1 at every step no value chosen for it changes the verdict F
add_repl_test(sat_cmd-warm_up_tautology_sometimes "sat (always (o2[t] = 1 && o3[t-1] = 0)) && (sometimes (o2[t] = 0 && o1[t-1] = o1[t-1]))" ": F")
# a sometimes part implied by another one is still asked from its own warm-up
add_repl_test(sat_cmd-warm_up_implied_sometimes "sat (always (o1[0] = 0 && o1[t] = 0 && o2[t] = 1 && o3[t-1] = 0)) && (sometimes o2[t] = 0) && (sometimes (o2[t] = 0 || o1[t-1] = 1))" ": F")
# valid !φ refuses as sat φ does: on the trace with o2 = 1 at every step the
# value chosen for o2[t-1] at step 0 decides the sometimes. A comparison that
# reads before step 0, o1[t-2] = o1[t-2] included, has a truth value of its
# own at steps 0 and 1: on the trace with o2 = 1 at every step the
# consequent below fails when that value is F, so the implication is refused
add_repl_test(sat_cmd-warm_up_tautology_valid_negation "valid !((always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes o2[t-1] = 0))" "o2\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_absorbed_valid_negation "valid !((always o2[t] = 1) && (always (o2[t] = 1 || o1[t-2] = 0)) && (sometimes o2[t-1] = 0))" "o2\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_valid_implied "valid (always o2[t] = 1) -> (always (o2[t] = 1 && o1[t-2] = o1[t-2]))" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_tautology_valid_not_implied "valid (always (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (always o2[t] = 1)" "not supported|reads? before step 0|%1: T(\r|\n)" FAIL_REGEX "%1: F|Assertion|Segmentation fault")
# o2[t-1] at step 0 decides the sometimes on the trace with o2 = 1 at every
# step: refused
add_repl_test(sat_cmd-warm_up_merged_always_valid_negation "valid !((always o2[t] = 1) && (always o2[t-1] != o1[t-1]) && (sometimes (o2[t-1] = o2[t]')))" "o2\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
# o1[t-1] = o1[t-1] has a truth value of its own at step 0: on the trace
# with o2 = 0 at step 0 alone, the formula holds when that value is F and
# fails when it is T, so it is refused
add_repl_test(sat_cmd-warm_up_tautology_sat_negation "sat !(sometimes (o2[t] = 0 && o1[t-1] = o1[t-1])) && (sometimes o2[t] = 0)" "o1\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
# F for every choice, but realizable takes no truth value of its own for a
# missing sample: o3[t-1] at step 0 is refused
add_repl_test(sat_cmd-warm_up_tautology_sometimes_realizable "realizable (always (o2[t] = 1 && o3[t-1] = 0)) && (sometimes (o2[t] = 0 && o1[t-1] = o1[t-1]))" "o3\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}")

# An 8-bit output that falls every step and stays above four times its last
# value runs out of values only after a long unrolling, whose fixpoint checks
# nest one quantifier per step: the bits of the values decide them.
add_repl_test(sat_cmd-bv_falling_output "sat always ([t > 0] -> (o1[t]:bv[8] < o1[t-1]:bv[8] && {4}:bv[8] * o1[t-1]:bv[8] < o1[t]:bv[8]))" ": F" TIMEOUT 120)
# A product under alternating quantifiers: whatever r is, s = -r leaves no u
# with s - u < s + r = 0.
add_repl_test(sat_cmd-bv_alternating_product "sat all p:bv[8] ex q:bv[8] ex r:bv[8] all s:bv[8] ex u:bv[8] (r * q != p && s - u < s + r)" ": F" TIMEOUT 120)
# The factors of the prime 2^127 - 1 below 2^64, asked for under an until: a
# question no solver decides in a reasonable time, which stops on its time
# budget, not hang.
set(_factors "= {170141183460469231731687303715884105727}:bv[128]")
set(_step_factors "o1[t]:bv[128] * o2[t]:bv[128] ${_factors} && o1[t]:bv[128] >> {64}:bv[128] = 0 && o2[t]:bv[128] >> {64}:bv[128] = 0")
add_repl_budget_test(sat_cmd-bv_budget_wide_product
	"sat (i1[t+1]:bv[128] != o2[t]) U (${_step_factors})")
# The products under an until that were such a question are decided: o1[1] = 1
# and o2[1] = 0 meet the target at step 0.
add_repl_test(sat_cmd-bv_wide_product_decided
	"sat (((i1[t+1]:bv[16] = (o2[t]:bv[16] + o1[t+1]:bv[16])) && (o2[t+1]:bv[16] != i1[t+1]:bv[16])) U ((i1[t+1]:bv[16] = o2[t]:bv[16]) || ((o2[t+1]:bv[16] * o1[t+1]:bv[16]) < (o1[t+1]:bv[16] + o1[t+1]:bv[16]))))"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|UNKNOWN|limit reached" REQUIRES bv)
set(_bv_product_of_steps "sat (always ([t > 0] -> (((o1[t-1]:bv[8] - i1[t-1]:bv[8]) <= (o1[t]:bv[8] + i1[t-1]:bv[8])) || (i1[t-1]:bv[8] = o1[t]:bv[8])))) && (sometimes ([t > 0] && ((o1[t-1]:bv[8] - o1[t-1]:bv[8]) <= (o1[t-1]:bv[8] * {0}:bv[8])) && (o1[t-1]:bv[8] <= (i1[t]:bv[8] * i1[t-1]:bv[8])))) && (sometimes ([t > 0] && (i1[t-1]:bv[8] - i1[t-1]:bv[8]) < o1[t-1]:bv[8]))")
# The normalization that eliminates the quantifiers over the factors stops on
# its time budget, not hang.
add_repl_test(sat_cmd-bv_budget_product_of_steps "sat F (${_step_factors})"
	"UNKNOWN: a normalization passed its time budget [(]normalize-timeout, 1 s"
	FLAGS --normalize-timeout 1 NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]" TIMEOUT 120)
# Products of two values of different steps, which are decided: o1[0] = 0,
# o1[1] = 1 where i1[0] = 0, and o1[t] = i1[t-1] at every other step meet the
# three parts whatever i1 is.
add_repl_test(sat_cmd-bv_product_of_steps_decided "${_bv_product_of_steps}"
	"%1: T" NO_TRACE FAIL_REGEX "%1: F|UNKNOWN|limit reached" TIMEOUT 60
	REQUIRES bv)
# Over 16 bits it takes a long sequence of short questions, which may outlive
# one solver budget. The command deadline must still interrupt it, without a
# partial verdict.
string(REPLACE "bv[8]" "bv[16]" _bv_product_of_steps "${_bv_product_of_steps}")
add_repl_test(sat_cmd-bv_product_command_limit "${_bv_product_of_steps}"
	"time limit reached" NO_TRACE
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|bitvector time limit reached" TIMEOUT 30
	FLAGS --time-limit 2 --bv-solve-timeout 6 REQUIRES bv)
unset(_bv_product_of_steps)
add_repl_test(sat_cmd-bv_history_win
	"sat G ([t > 0] -> (((o1[t]:bv[1] & i1[t]:bv[1]) = o1[t-1]:bv[1]) || ((i1[t]:bv[1] * o1[t]:bv[1]) != i1[t-1]:bv[1]))) && F ([t > 0] && ((o1[t-1]:bv[1] ^ i1[t-1]:bv[1]) < {1}:bv[1])) && F ([t > 0] && ((o1[t-1]:bv[1] ^ o1[t]:bv[1]) = {0}:bv[1]))"
	"%1: T" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-bv_history_loss
	"sat G ([t > 0] -> (((o1[t-1]:bv[1] ^ o1[t]:bv[1]) <= {1}:bv[1]) && ((o1[t-1]:bv[1] ^ o1[t]:bv[1]) = i1[t-1]:bv[1]))) && F ([t > 0] && ((o1[t-1]:bv[1] | i1[t]:bv[1]) = {1}:bv[1])) && F ([t > 0] && ((i1[t-1]:bv[1] ^ o1[t]:bv[1]) <= {0}:bv[1]))"
	"%1: F" NO_TRACE
	FAIL_REGEX "%[0-9]+: T|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
# Both spellings of the clock guard must survive normalization.
add_repl_test(sat_cmd-bv_history_vacuous_safety
	"sat G ([t = 0] || ((o1[t]:bv[1] + i1[t-1]:bv[1]) < {0}:bv[1]) || ((i1[t]:bv[1] ^ o1[t]:bv[1]) <= {1}:bv[1])) && F ([t != 0] && ((o1[t]:bv[1] ^ i1[t-1]:bv[1]) <= i1[t]:bv[1])) && F ([0 < t] && ((i1[t]:bv[1] + o1[t]:bv[1]) != i1[t-1]:bv[1])) && F ([t > 0] && ((o1[t]:bv[1] + o1[t-1]:bv[1]) <= {0}:bv[1])) && F ([t != 0] && ((i1[t-1]:bv[1] | i1[t]:bv[1]) = o1[t-1]:bv[1]))"
	"%1: T" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-bv_history_split_guard
	"sat G ([0 >= t] || ((o1[t-1]:bv[1] - o1[t]:bv[1]) = {0}:bv[1]) || ((i1[t-1]:bv[1] & i1[t]:bv[1]) <= o1[t-1]:bv[1])) && F ([0 < t] && ((i1[t-1]:bv[1] + o1[t]:bv[1]) <= i1[t]:bv[1])) && F ([t > 0] && ((i1[t-1]:bv[1] | o1[t]:bv[1]) <= o1[t-1]:bv[1])) && F ([t != 0] && ((i1[t]:bv[1] | o1[t]:bv[1]) != {0}:bv[1]))"
	"%1: T" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
# A tautological goal can retain the marker of its written lookback.
add_repl_test(sat_cmd-bv_history_pinned_goal
	"sat G ([t <= 0] || ((o1[t]:bv[1] & i1[t]:bv[1]) < o1[t-1]:bv[1]) || ((o1[t-1]:bv[1] | o1[t]:bv[1]) != i1[t]:bv[1])) && F ([t > 0] && ((o1[t]:bv[1] - i1[t]:bv[1]) = i1[t-1]:bv[1])) && F ([t != 0] && ((i1[t-1]:bv[1] - o1[t-1]:bv[1]) <= {1}:bv[1])) && F ([0 < t] && ((i1[t-1]:bv[1] ^ o1[t-1]:bv[1]) <= {0}:bv[1]))"
	"%1: T" NO_TRACE
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
# The marker cannot make a different goal true against constant zero input.
add_repl_test(sat_cmd-bv_history_pinned_loss
	"sat G ([t = 0] || ((o1[t-1]:bv[1] ^ i1[t]:bv[1]) <= {1}:bv[1])) && F ([t > 0] && i1[t-1]:bv[1] = 1) && F ([t > 0] && o1[t-1]:bv[1] = i1[t]:bv[1])"
	"%1: F" NO_TRACE
	FAIL_REGEX "%[0-9]+: T|UNKNOWN|limit reached" TIMEOUT 40
	FLAGS --time-limit 15 REQUIRES ltlsynt bv)
# asked twice, the question stops on its budget twice: nothing the first
# command computed from the missing answer serves the second
add_repl_budget_test(sat_cmd-bv_budget_asked_twice
	"sat F (${_step_factors}). sat F (${_step_factors})")
unset(_factors)
unset(_step_factors)
if(TEST "test_repl-sat_cmd-bv_budget_asked_twice")
	set_tests_properties("test_repl-sat_cmd-bv_budget_asked_twice" PROPERTIES
		PASS_REGULAR_EXPRESSION "bitvector time limit reached.*bitvector time limit reached")
endif()

# A ground qlt formula over named endpoints that holds wherever they lie.
add_repl_test(sat_cmd-qlt_named_ground_tautology
	"sat {c}:qlt < {d}:qlt || {d}:qlt <= {c}:qlt" "%1[^%]*: T")

# A time constraint that no step satisfies is reported (GitHub #204). Every
# statement is asked from step 0 on, so [t = 0] beside a read of the step
# before is not reported: it fixes o1[0], and o1 keeps that value.
add_repl_test(sat_cmd-dead_time_constraint_warns
	"sat always (([t < 0] -> o1[t] = 1) && o1[t] = 0)"
	"never holds.*\\[t < 0\\].*%1[^%]*: T")
add_repl_test(sat_cmd-first_step_beside_a_lookback_quiet
	"sat (always (([t = 0] -> o1[t]:sbf = 0) && ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf))) && (sometimes o1[t]:sbf != 0)"
	"%1[^%]*: F" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-first_steps_beside_a_deeper_lookback_quiet
	"sat (always (([t < 2] -> o1[t]:sbf = 1) && ([t > 1] -> o1[t]:sbf = o1[t-2]:sbf))) && (sometimes o1[t]:sbf = 0)"
	"%1[^%]*: F" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-first_step_beside_a_forward_read_quiet
	"sat (always (([t = 0] -> o1[t]:sbf = 0) && o1[t+1]:sbf = o1[t]:sbf)) && (sometimes o1[t]:sbf != 0)"
	"%1[^%]*: F" FAIL_REGEX "never holds")
# The hooks write [t != 0] as [t < 0] || [t > 0].
add_repl_test(sat_cmd-time_constraint_not_first_step_quiet
	"sat always (([t != 0] -> o1[t]:sbf = 0) && ([t = 0] -> o1[t]:sbf = 1))"
	"%1[^%]*: T" FAIL_REGEX "never holds")
# Over finite traces a statement that reads one step back is asked at step 0
# too, where [t = 0] holds.
add_repl_test(sat_cmd-first_step_beside_a_lookback_finite_quiet
	"sat always (([t = 0] -> o1[t]:sbf = 0) && ([t >= 1] -> o1[t]:sbf = o1[t-1]:sbf)) && o1[0]:sbf = 1"
	"%1[^%]*: F" FAIL_REGEX "never holds" ENV TAU_LTL_SEMANTICS=finite)
# An operand of a semantic operator is checked as it is typed, and starts at
# step 0 as well.
add_repl_test(sat_cmd-dead_time_constraint_operand_warns
	"sat (always ([t < 0] -> o1[t]:sbf = 0)) &&& (o1[0]:sbf = 1)"
	"never holds.*\\[t < 0\\].*%1[^%]*: T")
add_repl_test(sat_cmd-first_step_in_an_operand_quiet
	"sat (always (([t = 0] -> o1[t]:sbf = 0) && ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf))) &&& (o1[0]:sbf = 1)"
	"%1[^%]*: F" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-first_step_beside_an_operand_with_lookback_quiet
	"sat (always ([t = 0] -> o1[t]:sbf = 0)) &&& (always ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf)) &&& (o1[0]:sbf = 1)"
	"%1[^%]*: F" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-live_time_constraint_quiet
	"sat always (([t < 3] -> o1[t] = 1) && ([t > 1] -> o1[t] = o1[t-2]))"
	"%1[^%]*: T" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-time_constraint_at_lookback_quiet
	"sat always ([t >= 2] -> o1[t] = o1[t-2])"
	"%1[^%]*: T" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-time_constraint_without_lookback_quiet
	"sat always (([t = 0] -> o1[t] = 1) && ([t = 1] -> o1[t] = 1))"
	"%1[^%]*: T" FAIL_REGEX "never holds")

# A time constraint means the same with the numeral on either side: o1 is 0
# wherever C holds, so no step where C holds has o1 = 1.
add_repl_test(sat_cmd-time_constraint_lt_numeral_right
	"sat (G([t < 2] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t <= 1]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_lt_numeral_left
	"sat (G([2 > t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t <= 1]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_lteq_numeral_right
	"sat (G([t <= 1] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t < 2]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_lteq_numeral_left
	"sat (G([1 >= t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t < 2]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_gt_numeral_right
	"sat (G([t > 1] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t >= 3]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_gt_numeral_left
	"sat (G([1 < t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t >= 3]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_gteq_numeral_right
	"sat (G([t >= 2] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t > 4]))"
	"%1[^%]*: F")
add_repl_test(sat_cmd-time_constraint_gteq_numeral_left
	"sat (G([2 <= t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t > 4]))"
	"%1[^%]*: F")
# the negation of a numeral-left constraint: !(2 <= t) is t < 2
add_repl_test(sat_cmd-time_constraint_negated_numeral_left
	"sat (G(!([2 <= t]) -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t <= 1]))"
	"%1[^%]*: F")
# where C does not hold, o1 = 1 is allowed
add_repl_test(sat_cmd-time_constraint_lt_numeral_left_after
	"sat (G([2 > t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t >= 2]))"
	"%1[^%]*: T")
add_repl_test(sat_cmd-time_constraint_gt_numeral_left_before
	"sat (G([1 < t] -> o1[t]:bv[1] = 0)) && (F(o1[t]:bv[1] = 1 && [t <= 1]))"
	"%1[^%]*: T")

# GitHub #148: a qlt disequality removes one point of a dense order, which
# empties the set only when the other constraints pin the variable to that point
add_repl_test(sat_cmd-qlt_neq-fixed_other_singleton "sat ex a (a:qlt = {2}:qlt && (ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt)))" ": T")
add_repl_test(sat_cmd-qlt_neq-constant_excluded_singleton "sat ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != {1}:qlt)" ": F")
add_repl_test(sat_cmd-qlt_neq-constant_other_singleton "sat ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != {2}:qlt)" ": T")
add_repl_test(sat_cmd-qlt_neq-symbolic_excluded_singleton "sat ex a, b (a:qlt = b:qlt && (ex x (a:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt)))" ": F")
add_repl_test(sat_cmd-qlt_neq-symbolic_open_interval "sat ex a, b, c (ex x (a:qlt < x:qlt && x:qlt < b:qlt && x:qlt != c:qlt))" ": T")
add_repl_test(sat_cmd-qlt_neq-strict_empty_interval "sat ex a (ex x ({1}:qlt < x:qlt && x:qlt < {1}:qlt && x:qlt != a:qlt))" ": F")
add_repl_test(sat_cmd-qlt_neq-half_open_empty_interval "sat ex a, b (ex x (a:qlt < x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt))" ": F")
add_repl_test(sat_cmd-qlt_neq-inconsistent_constant_bounds "sat ex a (ex x ({2}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt))" ": F")
add_repl_test(sat_cmd-qlt_neq-inconsistent_symbolic_bounds "sat ex a, b, c (a:qlt < b:qlt && (ex x (b:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != c:qlt)))" ": F")

# GitHub #150: a lookback-free sometimes can hold at step 0, while an always
# part that reads o2[t-k] asks nothing before step k
set(_hold "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-1]:sbf")
set(_hold2 "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-2]:sbf")
set(_hold3 "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-3]:sbf")
add_repl_test(sat_cmd-warm_up_goal_lookback1 "sat (always (${_hold})) && (sometimes o1[t]:sbf = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_lookback1_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_lookback2 "sat (always (${_hold2})) && (sometimes o1[t]:sbf = 0)" "not supported|reads? before step 0|%1: F(\r|\n)" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_lookback2_realizable "realizable (always (${_hold2})) && (sometimes o1[t]:sbf = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_lookback3 "sat (always (${_hold3})) && (sometimes o1[t]:sbf = 0)" "not supported|reads? before step 0|%1: F(\r|\n)" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_lookback3_realizable "realizable (always (${_hold3})) && (sometimes o1[t]:sbf = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
# the goal that holds during the warm-up and the one that holds after it
add_repl_test(sat_cmd-warm_up_goal_both "sat (always (${_hold})) && (sometimes o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_both_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
# a goal reading the past itself: o1[0] is still free
add_repl_test(sat_cmd-warm_up_goal_past "sat (always (${_hold})) && (sometimes o1[t-1]:sbf = 0)" "o2\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_goal_past2 "sat (always (${_hold2})) && (sometimes o1[t-1]:sbf = 0)" "o2\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}")
add_repl_test(sat_cmd-warm_up_goal_past2_realizable "realizable (always (${_hold2})) && (sometimes o1[t-1]:sbf = 0)" "o2\\[t-2\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
# a goal with the lookback of the always part starts with it; sat gives the F
# every choice gives, and realizable, which takes no truth value of its own
# for a missing sample, refuses the read at step 0
add_repl_test(sat_cmd-warm_up_goal_same_lookback "sat (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" ": F")
add_repl_test(sat_cmd-warm_up_goal_same_lookback_realizable "realizable (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_impossible "sat (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o1[t]:sbf = 1))" ": F")
add_repl_test(sat_cmd-warm_up_goal_impossible_realizable "realizable (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o1[t]:sbf = 1))" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_no_lookback "sat (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0)" ": F")
# inputs
add_repl_test(sat_cmd-warm_up_goal_input_always "sat (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes o1[t]:sbf = 0)" "%1: F(\r|\n|$)" FAIL_REGEX "%1: T|Assertion|Segmentation fault|terminate called")
add_repl_test(sat_cmd-warm_up_goal_input_always_realizable "realizable (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes o1[t]:sbf = 0)" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_input_sometimes "sat (always (${_hold})) && (sometimes o1[t]:sbf = i1[t]:sbf')" "%1: F(\r|\n|$)" FAIL_REGEX "%1: T|Assertion|Segmentation fault|terminate called")
add_repl_test(sat_cmd-warm_up_goal_input_sometimes_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = i1[t]:sbf')" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_input_no_lookback "sat (always o1[t]:sbf = i1[t]:sbf) && (sometimes o1[t]:sbf = 0)" ": F")
add_repl_test(sat_cmd-warm_up_goal_input_same_lookback_realizable "realizable (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
# other algebras
add_repl_test(sat_cmd-warm_up_goal_bv "sat (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes o1[t]:bv[8] = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_bv_realizable "realizable (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes o1[t]:bv[8] = 0)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_bv_same_lookback "realizable (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes (o1[t]:bv[8] = 0 && o2[t-1]:bv[8] = 0))" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_bv_no_lookback "sat (always o1[t]:bv[8] = 1) && (sometimes o1[t]:bv[8] = 0)" ": F")
add_repl_test(sat_cmd-warm_up_goal_qint "sat (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes o1[t]:qint = {[1, 2)}:qint)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_goal_qint_realizable "realizable (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes o1[t]:qint = {[1, 2)}:qint)" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_qint_same_lookback "sat (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes (o1[t]:qint = {[1, 2)}:qint && o2[t-1]:qint = 0))" ": F")
add_repl_test(sat_cmd-warm_up_goal_qint_no_lookback "sat (always o1[t]:qint = {[0, 1)}:qint) && (sometimes o1[t]:qint = {[1, 2)}:qint)" ": F")
# The always statements of a clause form one always part, however they are
# written, so the split spelling must answer as the joint one.
set(_joint "(G(o1[t] = 0 && F(o2[t-1] = 1))) && (F(o1[t] != 0))")
set(_split "(G(o1[t] = 0)) && (G(F(o2[t-1] = 1))) && (F(o1[t] != 0))")
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_joint "sat ${_joint}" "%1: F[\r\n]" FAIL_REGEX "before step 0|not supported|%1: T|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body "sat ${_split}" "%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_realizable "realizable ${_split}" "%1: F[\r\n]" FAIL_REGEX "%1: T|not supported|Assertion|Segmentation fault" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_normalize "normalize ${_split}" "F o1\\[t\\]:tau != 0")
# The next two specifications are T only when their merged always part
# starts one step in, at its deepest lookback, as the decision starts it.
# The program of that T, as `run` makes it, keeps each clause from that
# step, and the self-check reads each clause of the decided formula from it.
# The start-at-zero cutover starts every clause at step 0 and answers F
# for both.
add_repl_test(sat_cmd-warm_up_split_always_under_or "sat (G(o1[t] = 0)) && ((G(o2[t-1] = 1)) || (G(o3[t] = 1 && o1[t] = 1))) && (F(o1[t] != 0))"
	"not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault"
	REQUIRES ltlsynt)
set(_absorbed "((G(o1[t] = 0)) || ((G(o1[t] = 0)) && (G(o2[t-1] = 1)))) && (G(o3[t] = 1 && o1[0] = 1))")
add_repl_test(sat_cmd-warm_up_split_always_not_absorbed "sat ${_absorbed}"
	"not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault"
	REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_not_absorbed_normalize "normalize ${_absorbed}" "o2\\[t-1\\]")
# A clause is complete only where the temporal layer ends: an always statement
# conjoined further out joins its always part. In each pair one conjunction
# is associated in two ways. Every statement starts at step 0 now, the
# always statements that read o2[t-1] too: there the always statement beside
# the sometimes of its complement contradicts it, and G(o2[t] = 1) contradicts
# G(o2[t-1] = 0) at step 1, whatever o2[t-1] reads at step 0, so the
# conjunctions are F and their negations valid (before, the always part
# started at step 1 and they were T). sat and valid bound the read before
# step 0 and give the verdict; realizable names it, never answering T.
set(_dual_in "((G(o1[t] = 0) || G(o2[t] = 1)) && F(o1[t] != 0)) && G(o2[t-1] = 0)")
set(_dual_out "(G(o1[t] = 0) || G(o2[t] = 1)) && (F(o1[t] != 0) && G(o2[t-1] = 0))")
add_repl_test(sat_cmd-warm_up_partial_clause_dual "sat ${_dual_in}" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_outer "sat ${_dual_out}" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_mirrored "sat G(o2[t-1] = 0) && (F(o1[t] != 0) && (G(o2[t] = 1) || G(o1[t] = 0)))" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_mirrored_outer "sat (G(o2[t-1] = 0) && F(o1[t] != 0)) && (G(o2[t] = 1) || G(o1[t] = 0))" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_valid "valid !(${_dual_in})" ": T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_valid_outer "valid !(${_dual_out})" ": T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_negated "sat !(!((G(o1[t] = 0) || G(o2[t] = 1)) && F(o1[t] != 0)) || !G(o2[t-1] = 0))" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
# Without the self-check, which reads `G(o1[t] = 0) || G(o2[t] = 1)` on the
# strategy's run from step 0 and answered UNKNOWN.
add_repl_test(sat_cmd-warm_up_partial_clause_dual_realizable "realizable ${_dual_in}" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0|: F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault" FLAGS --ltl-self-check-steps 0 REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_partial_clause_dual_realizable_outer "realizable ${_dual_out}" "o2\\[t-1\\][^ ]* at step 0 is a read before step 0|: F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault" FLAGS --ltl-self-check-steps 0 REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_partial_clause_dual_same_lookback "sat ((G(o1[t] = 0) || G(o1[t] = 0 && o3[t] = 1)) && F(o1[t] != 0)) && G(o2[t] = 0)" ": F")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_same_lookback_outer "sat (G(o1[t] = 0) || G(o1[t] = 0 && o3[t] = 1)) && (F(o1[t] != 0) && G(o2[t] = 0))" ": F")
set(_dual_or "((G(o1[t-1] = 0) || F(o1[t-1] != 0)) && F(o4[t] = 1)) && G(o2[t] = 0)")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_alternatives "sat (${_dual_or}) && o2[0] = 1" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_alternatives_one "sat ((G(o1[t-1] = 0) && F(o4[t] = 1)) && G(o2[t] = 0)) && o2[0] = 1" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_dual_alternatives_same_lookback "sat (((G(o1[t] = 0) || F(o1[t] != 0)) && F(o4[t] = 1)) && G(o2[t] = 0)) && o2[0] = 1" ": F")
set(_kept "((F(o3[t] = 1) || (F(o3[t] = 1) && G(o2[t-1] = 0))) && F(o4[t] = 1)) && G(o1[t] = 0)")
add_repl_test(sat_cmd-warm_up_partial_clause_always_kept "sat (${_kept}) && o1[0] = 1" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_partial_clause_always_kept_one "sat ((F(o3[t] = 1) && G(o2[t-1] = 0)) && F(o4[t] = 1)) && G(o1[t] = 0) && o1[0] = 1" ": F(\r|\n|$)" FAIL_REGEX ": T(\r|\n|$)|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_split_always_valid_joint "valid (G(o1[t] = 0 && o2[t-1] = 1)) -> (G(o1[t] = 0))" "not supported|is a read before step 0|%1: T[\r\n]" FAIL_REGEX "%1: F|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_split_always_valid "valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))" "not supported|is a read before step 0|%1: T[\r\n]" FAIL_REGEX "%1: F|Assertion|Segmentation fault")
# the consequent reads o2[t-1] before step 0: T for every choice, which the
# interpreter may refuse
add_repl_test(sat_cmd-warm_up_split_always_valid_same_lookback "valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o2[t-1] = 1))" "o2\\[t-1\\][^ ]* at step 0.*reads? before step 0|: T(\r|\n|$)" FAIL_REGEX ": F(\r|\n|$)|Assertion|Segmentation fault|terminate called")
add_repl_test(sat_cmd-warm_up_split_always_negated_valid "sat !(((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0)))" "not supported|is a read before step 0|%1: F[\r\n]" FAIL_REGEX "%1: T|Assertion|Segmentation fault")
add_repl_test(sat_cmd-warm_up_split_always_valid_temporal_lookback "valid ((G(o1[t] = 0)) && (G(F(o1[t-2] = o1[t-2])))) -> (G(o1[t] = 0))" "not supported|reads? before step 0|%1: T(\r|\n)" FAIL_REGEX "%1: F|Assertion|Segmentation fault")

# Two sometimes clauses with time constraints and no always: each clause owns
# its flag streams.
add_repl_test(sat_cmd-two_constrained_sometimes "sat (sometimes [t = 3]) && (sometimes [t = 1])" ": T")
add_repl_test(sat_cmd-two_constrained_sometimes_bound "sat (sometimes [t > 2]) && (sometimes ([t = 1] && o1[t]:bv[1] = 0))" ": T" REQUIRES bv)
add_repl_test(sat_cmd-two_constrained_sometimes_valid "valid !((sometimes [t = 3]) && (sometimes [t = 1]))" ": F")
add_repl_test(sat_cmd-three_constrained_sometimes "sat (sometimes [t = 3]) && (sometimes [t = 1]) && (sometimes [t = 2])" ": T")
add_repl_test(sat_cmd-two_constrained_sometimes_empty "sat (sometimes ([t < 1] && [t > 1])) && (sometimes [t = 1])" ": F")
add_repl_test(sat_cmd-constrained_sometimes_with_always "sat (always o2[t]:bv[1] = 0) && (sometimes [t = 3]) && (sometimes [t = 1])" ": T" REQUIRES bv)

# A sometimes clause reading back past an expired time constraint: the flag at
# the clause's own step is fixed for every lookback.
add_repl_test(sat_cmd-expired_constraint_lookback1 "sat sometimes ([t < 1] && o1[t-1]:bv[1] = 0)" "o1\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_lookback2 "sat sometimes ([t < 1] && o1[t-2]:bv[1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_lookback3 "sat sometimes ([t < 2] && o1[t-3]:bv[1] = 0)" "o1\\[t-3\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_past_pins "sat sometimes ([t < 1] && o1[t-3]:bv[1] = 0)" "o1\\[t-3\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_empty "sat sometimes ([t < 0] && [t > 2] && o2[t-2]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-live_constraint_lookback2 "sat sometimes ([t < 3] && o1[t-2]:bv[1] = 0)" "o1\\[t-2\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-later_constraint_lookback2 "sat sometimes ([t > 3] && o1[t-2]:bv[1] = 0)" ": T" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_deeper_clause "sat (sometimes ([t < 1] && o1[t-1]:bv[1] = 0)) && (sometimes o2[t-3]:bv[1] = 0)" "o1\\[t-1\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_deep_always "sat (always o2[t-3]:bv[1] = 0) && (sometimes ([t < 1] && o1[t]:bv[1] = 0))" "o2\\[t-3\\][^ ]* at step 0.*reads? before step 0" FAIL_REGEX "${_sat_zero_verdict}" REQUIRES bv)

# Every G statement joins one always part, which starts at its deepest
# lookback: beside a rule reading o7[t-2], the recurrence of o3 is not asked
# at step 1, so o3[1] = 61 is allowed; a conjunct outside G constrains it.
set(_sat_acc "(G(o3[t]:bv[8] = o3[t-1]:bv[8] + o1[t]:bv[8]) && o3[0]:bv[8] = o1[0]:bv[8])")
set(_sat_acc_t2 "G((o7[t-2]:bv[1] = {1}:bv[1]) -> o1[t]:bv[8] = {0}:bv[8])")
set(_sat_acc_pin "o1[0]:bv[8] = {30}:bv[8] && o1[1]:bv[8] = {30}:bv[8] && o3[1]:bv[8] = {61}:bv[8]")
add_repl_test(sat_cmd-accumulator_alone_is_constrained_at_step_1
	"sat ${_sat_acc} && ${_sat_acc_pin}" "%1: F" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-accumulator_beside_a_t2_rule_starts_at_step_2
	"sat ${_sat_acc} && ${_sat_acc_t2} && ${_sat_acc_pin}" "not supported|reads? before step 0|%1: F(\r|\n)" FAIL_REGEX "%1: T|Assertion|Segmentation fault" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-accumulator_warm_up_step_stated_outside_g
	"sat ${_sat_acc} && ${_sat_acc_t2} && o3[1]:bv[8] = o3[0]:bv[8] + o1[1]:bv[8] && ${_sat_acc_pin}"
	"%1: F" FLAGS -c false NO_TRACE REQUIRES bv)

# X and Y are no operators: beside a stream they read as variables, and the
# refusal says so.
add_repl_test(sat_cmd-x_beside_a_stream_warns
	"sat G(X o1[t]:bv[8] = 1)" "X is not an operator: .*o1\\[t\\+1\\]" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-y_beside_a_stream_warns
	"sat G(Y o1[t]:bv[8] = 1)" "Y is not an operator: .*o1\\[t-1\\]" FLAGS -c false NO_TRACE REQUIRES bv)
# A command that refuses the free variable X says the same.
add_repl_test(sat_cmd-x_free_variable_refusal_names_the_operator
	"realizable G (X o1[t]:sbf = 1)"
	"X is a free variable\\.[^\n]*X is not an operator: [^\n]*o1\\[t\\+1\\]"
	NO_TRACE)
# X with parentheses reads as a call and is a syntax error: the hint says
# that X is no operator.
add_repl_test(sat_cmd-x_with_parentheses_hint
	"realizable G (i1[t]:sbf = 1 -> X (o1[t]:sbf = 1))"
	"Syntax Error.*hint: X is not an operator: [^\n]*o1\\[t\\+1\\]"
	NO_FAIL_REGEX NO_TRACE)
add_repl_test(sat_cmd-x_without_streams_does_not_warn
	"sat ex X (X = 0)" "%1: T" FLAGS -c false NO_TRACE FAIL_REGEX "not an operator")

# A fex over bitvector arithmetic is decided bit by bit: bit i of fex x f is
# 1 when some value of x makes bit i of f 1. x + o1[t] takes every value as
# x does, so its join has every bit set and is never 0, at every width; the
# fixpoint implication of the temporal search is decided too. Both used to
# be left undecided (UNKNOWN).
add_repl_test(sat_cmd-fex_bv_arith_stream_at_t
	"sat G ((fex x (x:bv[2] + o1[t]:bv[2])) = 0)"
	"%1: F" FAIL_REGEX "UNKNOWN|undecided|Error" TIMEOUT 60 REQUIRES bv)
add_repl_test(sat_cmd-fex_bv_arith_always_stream_at_t
	"sat G((fex x (x:bv[8] + o1[t]:bv[8])) = 0)"
	"%1: F" FAIL_REGEX "UNKNOWN|undecided|Error" TIMEOUT 60 REQUIRES bv)
# A rational between two named points is decided: sat reads some value of
# each point, and c < d leaves room for o1.
add_repl_test(sat_cmd-stream_between_named_points_is_sat
	"sat G ((o1[t]:qlt > {c}:qlt && o1[t]:qlt < {d}:qlt))"
	"%1: T" FAIL_REGEX "UNKNOWN|undecided|Error" TIMEOUT 60 REQUIRES qlt)
# Closed formulas over fex and fall, under ex and all, at several widths.
foreach(_case
		"fex_add_ex_bv4|normalize ex b (fex x (x + b:bv[4])) = 0|%1: F"
		"fex_add_all_bv4|normalize all b (fex x (x + b:bv[4])) != 0|%1: T"
		"fex_mul_ex_bv8|normalize ex b (fex x (x * b:bv[8])) = 0|%1: T"
		"fex_mul_all_bv8|normalize all b (fex x (x * b:bv[8])) = 0|%1: F"
		"fex_mul_ex_bv32|normalize ex b (fex x (x * b:bv[32])) = 0|%1: T"
		"fex_mul_zero_iff_bv4|normalize all b ((fex x (x * b:bv[4])) = 0 -> b = 0)|%1: T"
		"fall_add_ex_bv8|normalize ex b (fall x (x + b:bv[8])) != 0|%1: F"
		"fall_add_all_bv2|normalize all b (fall x (x + b:bv[2])) = 0|%1: T"
		"fex_even_bv16|normalize (fex x (x * { 2 }:bv[16])) = { 65534 }:bv[16]|%1: T"
		"fex_even_bv32|normalize (fex x (x * { 2 }:bv[32])) = { 4294967294 }:bv[32]|%1: T"
		"fall_add_bv32|normalize (fall x (x + { 1 }:bv[32])) = 0|%1: T"
		"fex_min_bv4|normalize (fex x min(x:bv[4], { 5 }:bv[4])) = { 7 }:bv[4]|%1: T"
		"fex_nested_bv4|normalize (fex x (fex y (x * y:bv[4]))) = 1|%1: T"
		"fall_of_fex_bv4|normalize (fall y (fex x (x * y:bv[4]))) = 0|%1: T"
		"sat_fex_mul_bv8|sat ex y (fex x (x * y:bv[8])) = 0|%1: T"
		"valid_fall_add_bv8|valid all y (fall x (x + y:bv[8])) = 0|%1: T")
	string(REPLACE "|" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _cmd)
	list(GET _parts 2 _expect)
	add_repl_test(sat_cmd-closed_${_name} "${_cmd}" "${_expect}"
		FAIL_REGEX "UNKNOWN|undecided|Error" NO_TRACE TIMEOUT 60 REQUIRES bv)
endforeach()

# The join of x + x has bit 0 clear. Above 16 bits cvc5 cannot show that
# no value of x sets it, and passes its time budget (10 s here); the bits
# decide it at once.
foreach(_w_join "17|131070" "32|4294967294")
	string(REPLACE "|" ";" _parts "${_w_join}")
	list(GET _parts 0 _w)
	list(GET _parts 1 _join)
	add_repl_test(sat_cmd-closed_fex_double_bv${_w}
		"normalize (fex x (x + x:bv[${_w}])) = { ${_join} }:bv[${_w}]" "%1: T"
		FLAGS --bv-solve-timeout 10
		FAIL_REGEX "UNKNOWN|undecided|Error" NO_TRACE TIMEOUT 60 REQUIRES bv)
endforeach()

# A bv-solve-timeout of more seconds than the clock counts in nanoseconds is
# no bound: the bitvector questions are asked, and the answer is the one of
# no limit.
add_repl_test(sat_cmd-bv_solve_timeout_beyond_the_clock
	"sat G (all x:bv[8] ex y:bv[8] (y = x + {1}:bv[8] && o1[t]:bv[8] = y))"
	"%1: F" FLAGS --bv-solve-timeout 10000000000
	FAIL_REGEX "limit reached|UNKNOWN|%1: T" NO_TRACE TIMEOUT 60 REQUIRES bv)

# A fixed step under F is checked against the always part at that step, even
# when the flag of the F drops before it.
foreach(_fm "F(o1[1]:sbf = 1) && G(o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = i1[t]:sbf)"
		"F(o1[3]:sbf = 1) && G([t > 0] -> o1[t-1]:sbf = 0)"
		"F(o1[0]:sbf = 1) && G(o1[t]:sbf = 0)"
		"o1[2]:sbf = 1 && G(o1[t]:sbf = 0)"
		"F(o1[t]:sbf = 1) && G(o1[t]:sbf = i1[t]:sbf)")
	string(MAKE_C_IDENTIFIER "${_fm}" _id)
	add_repl_test(sat_cmd-fixed_step_under_f_unsat-${_id} "sat ${_fm}" ": F")
endforeach()
foreach(_fm "F(o1[2]:sbf = 1 && o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = 1)"
		"F(o1[2]:sbf = 1) && G([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)")
	string(MAKE_C_IDENTIFIER "${_fm}" _id)
	add_repl_test(sat_cmd-fixed_step_under_f_sat-${_id} "sat ${_fm}" ": T")
endforeach()
add_repl_test(sat_cmd-fixed_step_under_f_unsat-bv
	"sat F(o1[1]:bv[8] = 1) && G(o1[t]:bv[8] = 0)" ": F" REQUIRES bv)

# A sum wraps at its declared width unless bv-widening computes it exactly:
# x = 15 is the only witness of the first and the only counterexample of the
# second.
add_repl_test(sat_cmd-bv_overflow_wraps
	"sat ex x x + { 1 } < { 1 }:bv[4]" ": T" REQUIRES bv)
add_repl_test(sat_cmd-bv_overflow_widened
	"sat ex x x + { 1 } < { 1 }:bv[4]" ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_successor_wraps
	"sat all x x + { 1 } > x:bv[4]" ": F" REQUIRES bv)
add_repl_test(sat_cmd-bv_successor_widened
	"sat all x x + { 1 } > x:bv[4]" ": T" FLAGS --bv-widening REQUIRES bv)

# An interval is one atom: with widening on its three sides are computed at
# one width, the widest any of them needs. 3 + 3 needs three bits, where
# 0 - 3 wraps to 5, and 2 <= 5 <= 6 holds. The interval used to be split
# into its two comparisons first and each widened on its own: the lower one
# stayed at two bits, where 0 - 3 is 1.
set(_interval "{2}:bv[2] <= (0:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + {3}:bv[2])")
add_repl_test(sat_cmd-bv_widened_interval_has_one_width
	"sat ${_interval}" ": T" FAIL_REGEX ": F|exceeds"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_interval_has_one_width_negated
	"sat !(${_interval})" ": F" FAIL_REGEX ": T|exceeds"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_interval_of_variables_has_one_width
	"sat <:x>:bv[2] = 0 && <:y>:bv[2] = {3}:bv[2] && {2}:bv[2] <= (<:x> - {3}:bv[2]) <= ({3}:bv[2] + <:y>)"
	": T" FAIL_REGEX ": F|exceeds" FLAGS --bv-widening REQUIRES bv)
# modular: 0 - 3 is 1 and 3 + 3 is 2 at two bits, and 2 <= 1 fails
add_repl_test(sat_cmd-bv_modular_interval
	"sat ${_interval}" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening=false REQUIRES bv)
# An endpoint that calls a definition keeps the interval whole until the call
# is expanded: split before, each comparison was widened on its own, and the
# lower one read 0 - 3 at two bits.
add_multiline_repl_test(sat_cmd-bv_widened_interval_with_a_call
	": T"
	"g(x:bv[2]) := x:bv[2]."
	"sat g({2}:bv[2]) <= (0:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + {3}:bv[2])"
	FLAGS --bv-widening FAIL_REGEX ": F|exceeds" REQUIRES bv)
add_multiline_repl_test(sat_cmd-bv_modular_interval_with_a_call
	": F"
	"g(x:bv[2]) := x:bv[2]."
	"sat g({2}:bv[2]) <= (0:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + {3}:bv[2])"
	FLAGS --bv-widening=false FAIL_REGEX ": T" REQUIRES bv)
# an interval that needs no more bits is the two comparisons it always was
add_repl_test(sat_cmd-bv_widened_plain_interval
	"sat {1}:bv[4] <= <:x>:bv[4] <= {3}:bv[4] && <:x> = {2}:bv[4]" ": T"
	FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)

# An uninterpreted constant inside a tau constant is the constant outside it:
# once its value is fixed the block is empty or not, and that is a condition
# on the value, which the formula around the block reads.
add_repl_test(sat_cmd-block_condition_reaches_the_formula
	"sat <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0" ": F" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_empty_block
	"sat { <:c>:sbf != 0 }:tau = 0" ": T" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_nested_block
	"sat <:c>:sbf = 0 && {{ <:c>:sbf != 0 }:tau != 0 }:tau != 0" ": F" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_complement
	"sat <:c>:sbf = 0 && { <:c>:sbf = 0 }:tau' != 0" ": F" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_two_blocks
	"sat { <:c>:sbf != 0 }:tau != 0 && { <:c>:sbf = 0 }:tau != 0" ": F" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_two_blocks_meet
	"sat {<:c>:sbf = 1}:tau | {<:c>:sbf = 0}:tau = 0" ": T" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_definition_body
	"sat <:d>:sbf != 0 && { g(x:sbf) := x = <:d>. g(0:sbf) }:tau != 0" ": F" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_bv
	"sat <:c>:bv[2] = {1}:bv[2] && { <:c>:bv[2] > {2}:bv[2] }:tau != 0" ": F" REQUIRES bv)
add_repl_test(sat_cmd-block_condition_qlt
	"sat <:c>:qlt = {1}:qlt && { <:c>:qlt > {2}:qlt }:tau != 0" ": F" REQUIRES qlt)
add_repl_test(sat_cmd-block_condition_tau
	"sat <:c>:tau = 0 && { <:c>:tau != 0 }:tau != 0" ": F")
add_repl_test(sat_cmd-block_condition_valid
	"valid { <:c>:sbf != 0 }:tau != 0 || <:c>:sbf = 0" ": T" REQUIRES sbf)
# A block that reads only the constant is nonempty exactly for the values
# at which it holds, so it is not nonempty for every value: F, where devel
# and the named-values branch answer T (item I's case, written as the
# design lead wrote it). Its mirror, sat {<:c>:sbf != 0} = 0, is
# block_condition_empty_block above.
add_repl_test(sat_cmd-block_condition_valid_nonempty_block
	"valid {<:c>:sbf = 0} != 0" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|Error|Assert|Abort|Segmentation" REQUIRES sbf)
# control, T on devel too: the block is nonempty, or c is not 0
add_repl_test(sat_cmd-block_condition_valid_nonempty_block_or_other_value_control
	"valid { <:c>:sbf = 0 }:tau != 0 || <:c>:sbf != 0" "%1: T[\r\n]"
	FAIL_REGEX "%1: F|Error|Assert|Abort|Segmentation" REQUIRES sbf)
# A block without streams is 1 or 0 by its formula at the constant's value,
# so a comparison that reads it is the case split on that formula: at c = 0
# the block below is 1, at c != 0 it is 0, so it never equals c.
add_repl_test(sat_cmd-block_condition_constant_equals_its_block
	"sat <:c>:tau = { <:c>:tau = 0 }:tau" ": F")
add_repl_test(sat_cmd-block_condition_tau_one
	"sat (<:c>:tau = 1) && ({ <:c>:tau = 0 }:tau != 0)" ": F")
add_repl_test(sat_cmd-block_condition_constant_differs_from_its_block
	"sat <:c>:tau != { <:c>:tau = 0 }:tau" ": T")
add_repl_test(sat_cmd-block_condition_inside_a_term
	"sat <:c>:sbf = 0 && ({ <:c>:sbf != 0 }:tau | <:d>:tau) = 1 && <:d>:tau = 0" ": F"
	REQUIRES sbf)
# Eliminating x exposes the block's condition on c. Any occurrence of c
# outside the block still denotes that same value.
add_repl_test(sat_cmd-block_condition_with_free_tau_variable
	"sat ex x (x:tau & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau != 0)"
	"%1: T" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_with_free_tau_variable_shared_constant
	"sat ex x (x:tau & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau != 0 && <:c>:sbf = 0)"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort" REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_with_free_tau_variable_validity
	"valid all x (x:tau & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau = 0)"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort" REQUIRES sbf)
# A fixpoint implication over a block that reads a constant holds for every
# value of the constant or not at all: d = 1 serves, so the search reaches
# its fixpoint instead of leaving the condition on d undecided.
add_repl_test(sat_cmd-fixpoint_implication_rigid_constant_in_block
	"sat G(o1[t]:tau != 0 && o1[t]:tau <= { G(o2[t]:sbf & <:d>:sbf != 0) }:tau)"
	"%1: T" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort" REQUIRES sbf ltlsynt)
# The constant read outside the block is the one read inside: at d = 0 the
# block is empty.
add_repl_test(sat_cmd-fixpoint_implication_rigid_constant_shared_with_block
	"sat G(o1[t]:tau != 0 && o1[t]:tau <= { G(o2[t]:sbf & <:d>:sbf != 0) }:tau) && <:d>:sbf = 0"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort" REQUIRES sbf ltlsynt)
add_repl_test(sat_cmd-fixpoint_implication_rigid_constant_validity
	"valid G(o1[t]:tau != 0 && o1[t]:tau <= { G(i1[t]:sbf & <:d>:sbf = 0) }:tau) -> F"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort" REQUIRES sbf ltlsynt)
add_repl_test(sat_cmd-fixpoint_implication_block_without_constant
	"sat G(o1[t]:tau != 0 && o1[t]:tau <= { G(o2[t]:sbf != 0) }:tau)"
	"%1: T" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort" REQUIRES sbf)
# Over finite traces too the block has a program at d = 0. Where the game on
# codes cannot class it, the game on formulas decides: the codes' UNKNOWN is
# no answer beside that verdict.
add_repl_test(sat_cmd-finite_rigid_constant_in_block_no_superseded_unknown
	"sat G ((o1[t]:tau != 0 && o1[t]:tau <= { G(i1[t]:sbf & <:d>:sbf = 0) }:tau))"
	"%1: T" FLAGS --ltl-semantics finite
	FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort" REQUIRES sbf ltlsynt)
# Every finite trace has a first step, where i1 can be 1: the block has no
# program unless d = 0, as over infinite traces.
add_repl_test(sat_cmd-block_condition_validity_finite
	"valid { G(i1[t]:sbf & <:d>:sbf = 0) }:tau != 0"
	"%1: F" FLAGS --ltl-semantics finite
	FAIL_REGEX "%1: T|UNKNOWN|not supported yet|Error|Assert|Abort" REQUIRES sbf ltlsynt)
add_repl_test(sat_cmd-block_condition_validity_infinite
	"valid { G(i1[t]:sbf & <:d>:sbf = 0) }:tau != 0"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort" REQUIRES sbf ltlsynt)
# A stream equated to a block that reads only a constant takes the block's
# value at the constant's one value: at x != 0 the block is 0, so o1[2] is 0
# and not nonzero. Devel decides the block apart from x and answers T. The
# interpreter's negative_rel_pos reads o1[2] = { <:x> = 0 } the same way.
add_repl_test(sat_cmd-block_condition_stream_equals_a_block
	"sat o1[2] = {<:x> = 0} && <:x> != 0 && o1[2] != 0" "%1: F[\r\n]"
	FAIL_REGEX "%1: T|Error|Assert|Abort|Segmentation")
# A block whose streams are nonempty for every value leaves the condition of
# its other part.
add_repl_test(sat_cmd-block_condition_beside_streams
	"sat { always o1[t]:sbf = <:c> && <:c>:sbf = 0 }:tau != 0 && <:c>:sbf = 1" ": F"
	REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-block_condition_beside_streams_met
	"sat { always o1[t]:sbf = <:c> && <:c>:sbf = 0 }:tau != 0 && <:c>:sbf = 0" ": T"
	REQUIRES ltlsynt sbf)
# A block that reads the constant together with an input is nonempty for some
# values only (here c = 0). sbf has infinitely many values, so the data game
# of the block, which holds the constant rigid, gives the values it has a
# program for: F at c = 1 (it was UNKNOWN), never the T a value chosen for
# the block alone would give. Control: T at c = 0.
add_repl_test(sat_cmd-block_condition_with_streams_by_the_data_game
	"sat { always (i1[t]:sbf & <:c> = 0) }:tau != 0 && <:c>:sbf = 1"
	"%1: F[\r\n]"
	FAIL_REGEX "%1: T|UNKNOWN|not supported yet|Assert|Abort|Segmentation"
	REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-block_condition_with_streams_by_the_data_game_met
	"sat { always (i1[t]:sbf & <:c> = 0) }:tau != 0 && <:c>:sbf = 0"
	"%1: T[\r\n]"
	FAIL_REGEX "%1: F|UNKNOWN|not supported yet|Assert|Abort|Segmentation"
	REQUIRES ltlsynt sbf)
# Whether such a block is nonempty for every value of the constant is asked
# from outside the logic (nonempty_for_every_value): the constant is stood in
# for by an input read at the current step, then at step 0, and T when either
# is realizable. Over bv[2], `o1 = c` has a program for every c, so the block
# places no condition. `o1 > c` has none for c = 3, and the block is read
# at each value of c: F (at c = 3 the block is empty).
add_repl_test(sat_cmd-block_condition_bv_nonempty_for_every_value
	"sat { always (o1[t]:bv[2] = <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-block_condition_bv_nonempty_for_some_values_unknown
	"sat { always (o1[t]:bv[2] > <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
# a sometimes that needs c != 0 has no program for c = 0
add_repl_test(sat_cmd-block_condition_sometimes_nonempty_for_some_values_unknown
	"sat { sometimes (o1[t]:sbf = <:c>:sbf && o1[t]:sbf != 0) }:tau != 0 && <:c>:sbf = 0"
	"%1: F|UNKNOWN" FAIL_REGEX "%1: T|Assert|Abort|Segmentation"
	REQUIRES ltlsynt sbf)
# Blocks that need the value fixed over time: a read at the current step
# cannot show them nonempty for every value, the read at step 0 does (T on
# e17aff8af too; 3c75b011c, with the current step only, gave UNKNOWN).
add_repl_test(sat_cmd-block_condition_fixed_step_nonempty_for_every_value
	"sat { o1[0]:bv[2] = <:c>:bv[2] }:tau != 0 && <:c>:bv[2] = {3}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-block_condition_lag_nonempty_for_every_value
	"sat { always (o1[t-1]:bv[2] = <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {2}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
# A user's stream whose name begins like the stand-ins keeps its own
# declaration (3c75b011c hid every session name `i__every...`, and the
# output became an input: UNKNOWN; e17aff8af: T).
add_multiline_repl_test(sat_cmd-block_condition_user_stream_named_like_a_stand_in
	"%1: T[\r\n]"
	STDIN "i__everything:bv[2] := out console.\nsat { always (i__everything[t]:bv[2] = <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]\nq\n"
	FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort|Segmentation" REQUIRES ltlsynt bv)
# The stand-in is hidden from a session declaration of its name: declared an
# output, i__every0 would be the system's, and `o1 > i__every0` realizable
# (T), where c = 3 has no program.
add_multiline_repl_test(sat_cmd-block_condition_session_output_named_as_the_stand_in
	"%1: F[\r\n]"
	STDIN "i__every0:bv[2] := out console.\nsat { always (o1[t]:bv[2] > <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]\nq\n"
	FAIL_REGEX "%1: T|UNKNOWN|Assert|Abort|Segmentation" REQUIRES ltlsynt bv)
# The stand-in avoids a stream the block reads: named i__every0 too, it would
# make `i__every0 = c` hold at every step (T), where c = 3 has no program.
add_repl_test(sat_cmd-block_condition_stand_in_avoids_a_read_stream
	"sat { always (o1[t]:bv[2] > <:c>:bv[2] || i__every0[t]:bv[2] = <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
# The data game gives that block the condition c = 0, which solve meets.
add_repl_test(solver_cmd-block_condition_with_streams_is_no_unsat
	"solve { always (i1[t]:sbf & <:c> = 0) }:tau != 0"
	"<:c>(:[a-z]+(\\[[0-9]+\\])?)? := "
	FAIL_REGEX "no solution|not supported yet|UNKNOWN|rror" REQUIRES ltlsynt sbf)
add_repl_test(normalize_cmd-block_condition
	"normalize <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0" ": F" REQUIRES sbf)
add_repl_test(solver_cmd-block_condition_no_solution
	"solve <:c>:sbf = 0 && { <:c>:sbf != 0 }:tau != 0" "no solution"
	NO_FAIL_REGEX REQUIRES sbf)
add_repl_test(solver_cmd-block_condition_chooses_the_constant
	"solve { <:c>:sbf != 0 }:tau != 0" "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := "
	FAIL_REGEX "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := \\{ 0 \\}|rror" REQUIRES sbf)
add_repl_test(run_cmd-block_condition_refuses_the_run
	"run 2 steps G(o1[t]:sbf = <:c>:sbf && <:c> = 1 && {<:c>:sbf = 0}:tau != 0)"
	"unsat" NO_FAIL_REGEX REQUIRES sbf)

# A constant read in the body of a session definition is read by the block
# that calls it, and a changed definition gives the block its new condition.
add_multiline_repl_test(sat_cmd-block_condition_through_a_definition
	"%1: F"
	STDIN "p(x:sbf) := x = <:c>:sbf.\\nsat {p(0:sbf)}:tau != 0 && {<:c>:sbf = 0}:tau = 0\\nq\\n"
	FAIL_REGEX "%1: T|rror" REQUIRES sbf)
add_multiline_repl_test(sat_cmd-block_condition_after_a_redefinition
	"%[0-9]+: T.*%[0-9]+: T"
	STDIN "p(x:sbf) := x != 0.\\nsat <:c>:sbf = 1 && {p(<:c>:sbf)}:tau != 0\\np(x:sbf) := x = 0.\\nsat <:c>:sbf = 0 && {p(<:c>:sbf)}:tau != 0\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|rror" REQUIRES sbf)
# Over finite traces every trace has step 0, where `o1[t-1] != o1[t]` is true
# and c != 0 is asked: the block is empty exactly at c = 0.
add_repl_test(sat_cmd-block_condition_finite_asked_at_step_0
	"sat { G (o1[t-1]:sbf != o1[t]:sbf && <:c>:sbf != 0) }:tau = 0" ": T"
	FLAGS --ltl-semantics finite REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-block_condition_finite_away_from_it
	"sat { G (o1[t-1]:sbf != o1[t]:sbf && <:c>:sbf != 0) }:tau = 0 && <:c>:sbf = 1" ": F"
	FLAGS --ltl-semantics finite REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-block_condition_qlt_game_unknown
	"sat <:c>:qlt = {2}:qlt && { T U (<:c>:qlt = {2}:qlt) }:tau = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|rror|Assert|Abort" REQUIRES qlt)
# A qlt constant has infinitely many values but finitely many order types
# over the ends of the block's constants and 0: the block is read at one
# value of each. `o1 > c && o1 < 2` has a program exactly for c < 2, so the
# block is empty for c = 2 and above: F at c > 2, T at c < 2, never the
# refusal.
add_repl_test(sat_cmd-block_condition_qlt_cells_empty_above
	"sat <:c>:qlt > {2}:qlt && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt)
add_repl_test(sat_cmd-block_condition_qlt_cells_empty_at_the_end
	"sat <:c>:qlt = {2}:qlt && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt)
add_repl_test(sat_cmd-block_condition_qlt_cells_nonempty_below
	"sat <:c>:qlt < {2}:qlt && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau != 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt)
# the condition is c >= 2, whatever value c takes
add_repl_test(sat_cmd-block_condition_qlt_cells_valid
	"valid { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt) }:tau = 0 || <:c>:qlt < {2}:qlt"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt)
# a sometimes beside the constant: a program exists exactly when c > 1
add_repl_test(sat_cmd-block_condition_qlt_cells_sometimes
	"sat <:c>:qlt > {1}:qlt && { sometimes (o1[t]:qlt < <:c>:qlt && o1[t]:qlt > {1}:qlt) }:tau = 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt)
# A qlt constant beside an sbf constant: the qlt one is read at one value of
# each order type, and at each the sbf one gets the condition its own routes
# give. `o2 = d` has a program for every d, and `o1 > c && o1 < 2` exactly
# for c < 2: the block is empty exactly for c >= 2, whatever d is. F at
# c > 2, T at c < 2, never the refusal.
set(_qlt_sbf_block "{ always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt && o2[t]:sbf = <:d>:sbf) }:tau")
add_repl_test(sat_cmd-block_condition_qlt_beside_sbf_empty_above
	"sat <:c>:qlt > {2}:qlt && ${_qlt_sbf_block} != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt sbf)
add_repl_test(sat_cmd-block_condition_qlt_beside_sbf_nonempty_below
	"sat <:c>:qlt < {2}:qlt && <:d>:sbf = 0 && ${_qlt_sbf_block} != 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt sbf)
add_repl_test(sat_cmd-block_condition_qlt_beside_sbf_valid
	"valid ${_qlt_sbf_block} = 0 || <:c>:qlt < {2}:qlt"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt sbf)
# `i3 & d = 0` beside it is kept by no program at d != 0, so the block is
# empty unless d = 0 and c < 2: F at d = 1, whatever c is, or the refusal
# where the data game gives no exact condition on d; never T.
add_repl_test(sat_cmd-block_condition_qlt_beside_sbf_input
	"sat <:c>:qlt < {2}:qlt && <:d>:sbf = 1 && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt && i3[t]:sbf & <:d>:sbf = 0) }:tau != 0"
	"%1: F[\r\n]|depends on the value of an uninterpreted constant"
	FAIL_REGEX "%1: T|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt sbf)
# control: with the sbf constant replaced by a value, every constant is
# read value by value, as before: F at c > 2.
add_repl_test(sat_cmd-block_condition_qlt_beside_sbf_control_value
	"sat <:c>:qlt > {2}:qlt && { always (o1[t]:qlt > <:c>:qlt && o1[t]:qlt < {2}:qlt && o2[t]:sbf = 0) }:tau != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|not supported|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt qlt sbf)
# control: no stream, no temporal operator, so no game; F as before
add_repl_test(sat_cmd-block_condition_qlt_cells_control_no_time
	"sat <:c>:qlt < {2}:qlt && { <:c>:qlt > {2}:qlt }:tau != 0"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|rror|Assert|Abort|Segmentation"
	REQUIRES qlt)
# A constant of a finite type has finitely many values, so the block is read
# at each of them: over bv[2], four. `o1 > c` has a program for c = 0, 1, 2
# and none for c = 3, so the block is empty exactly at c = 3: F there and T
# at c = 2, never the refusal.
add_repl_test(sat_cmd-block_condition_bv_values_empty_at_the_last
	"sat { always (o1[t]:bv[2] > <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {3}:bv[2]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|UNKNOWN|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-block_condition_bv_values_nonempty_at_another
	"sat { always (o1[t]:bv[2] > <:c>:bv[2]) }:tau != 0 && <:c>:bv[2] = {2}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt bv)
# A rigid operand of a temporal operator is the same at every step: T U P
# is P, so lifting the block's condition leaves no game to decide it.
add_repl_test(sat_cmd-block_condition_qlt_until_lifted
	"sat T U ({ <:c>:qlt = {2}:qlt }:tau != 0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|rror|Assert|Abort" REQUIRES qlt)
add_repl_test(sat_cmd-rigid_until_is_its_right_operand
	"sat T U (<:c>:qlt = {2}:qlt)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|UNKNOWN|rror|Assert|Abort" REQUIRES qlt)
# Determinism: the second query of the redefinition case, alone in a fresh
# session, answers as it does after the history above.
add_multiline_repl_test(sat_cmd-block_condition_definition_fresh_session
	"%1: T"
	STDIN "p(x:sbf) := x = 0.\\nsat <:c>:sbf = 0 && {p(<:c>:sbf)}:tau != 0\\nq\\n"
	FAIL_REGEX "%1: F|rror" REQUIRES sbf)
# A definition that reads an input inside a block makes the block's
# complement a set of programs over inputs. No program forces G(i1 = c), for
# any c: the complement is nonempty at every value, shown with the constant
# an input fixed at step 0 in the compiled term. T, never the F of the
# negation of the formula, nor the refusal.
add_repl_test(sat_cmd-block_condition_definition_reads_an_input
	"sat <:c>:sbf = 0 && { p(x:sbf) := G(i1[t]:sbf = x). p(<:c>:sbf) }:tau' != 0"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|depends on the value|not supported yet|Assert|Abort|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt sbf)
# The same complement written without a definition.
add_repl_test(sat_cmd-block_condition_complement_over_inputs_every_value
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf = <:c>:sbf) }:tau' != 0"
	"%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|UNKNOWN|depends on the value|not supported yet|Assert|Abort|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt sbf)
# control: a complement over inputs that is empty at c = 0 only (there
# G(i1 & c = 0) holds on every trace) has no condition over sbf: F or the
# refusal, never T.
add_repl_test(sat_cmd-block_condition_complement_over_inputs_some_values
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf & <:c>:sbf = 0) }:tau' != 0"
	"%[0-9]+: F[\r\n]|UNKNOWN|depends on the value|not supported yet"
	FAIL_REGEX "%[0-9]+: T|Assert|Abort" REQUIRES ltlsynt sbf)
# These blocks held the old semantic negation `-` (a negated realizability
# verdict) inside a constant of type tau. `-` is now the complement of a
# set of programs (`{ S }:tau'`), allowed only at the top level of a
# specification or of a constant's body, never under `&&` as here (see
# test_repl-semantic_operators), so each is still refused.
add_repl_test(sat_cmd-block_condition_semantic_negation_true_at_every_value_refused
	"sat { G(o1[t]:sbf = <:c>:sbf) && -(G(i1[t]:sbf & <:c>:sbf = 1)) }:tau != 0 && <:c>:sbf = 1"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_semantic_negation_false_at_every_value_refused
	"sat { G(o1[t]:sbf = <:c>:sbf) && -(G(o2[t]:sbf = <:c>:sbf)) }:tau != 0 && <:c>:sbf = 1"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_semantic_negation_depends_on_the_value_refused
	"sat { G(o1[t]:sbf = <:c>:sbf) && -(G(i1[t]:sbf & <:c>:sbf = 0)) }:tau != 0 && <:c>:sbf = 1"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_semantic_negation_depends_on_the_value_false_refused
	"sat { G(o1[t]:sbf = <:c>:sbf) && -(G(i1[t]:sbf & <:c>:sbf = 0)) }:tau != 0 && <:c>:sbf = 0"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_semantic_negation_finite_named_refused
	"sat { G(o1[t]:sbf = <:c>:sbf) && -(G(i1[t]:sbf & <:c>:sbf = 0)) }:tau != 0 && <:c>:sbf = 1"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
add_repl_test(sat_cmd-block_condition_term_literal_branches_named_refused
	"sat <:c>:sbf = 0 && { G(i1[t]:sbf & <:c>:sbf = 0) && -(G(o2[t]:sbf = <:c>:sbf)) }:tau' != 0"
	"allowed only at the top level of a specification" NO_FAIL_REGEX
	REQUIRES sbf)
# control: the same block with the operand itself in place of its negation
# is nonempty at c = 0 only, so at c = 1 it is empty: F.
add_repl_test(sat_cmd-block_condition_semantic_negation_operand_control
	"sat { G(o1[t]:sbf = <:c>:sbf) && G(i1[t]:sbf & <:c>:sbf = 0) }:tau != 0 && <:c>:sbf = 1"
	"%[0-9]+: F[\r\n]"
	FAIL_REGEX "%[0-9]+: T|UNKNOWN|not supported yet|Assert|Abort|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt sbf)
# Determinism: a block that calls a definition is decided with the
# definition as it is now, after a redefinition as in a fresh session.
add_multiline_repl_test(sat_cmd-block_emptiness_after_a_redefinition
	"%[0-9]+: F[\r\n].*%[0-9]+: T[\r\n]"
	STDIN "p(x:sbf) := x = 0.\\nsat {p(0:sbf)}:tau = 0\\np(x:sbf) := F.\\nsat {p(0:sbf)}:tau = 0\\nq\\n"
	FAIL_REGEX "rror|Assert|Abort" REQUIRES sbf)
add_multiline_repl_test(sat_cmd-block_emptiness_definition_fresh_session
	"%[0-9]+: T[\r\n]"
	STDIN "p(x:sbf) := F.\\nsat {p(0:sbf)}:tau = 0\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|rror|Assert|Abort" REQUIRES sbf)
# An ordinary variable is not rigid: a substitution can put a stream in its
# place, and the eventuality must still be there.
add_repl_test(sat_cmd-rigid_fold_keeps_a_variable_operand
	"i (T U (x:sbf=1)) [x:sbf/o1[t]:sbf]"
	"%1: T U o1\\[t\\]:sbf = 1[\r\n]"
	FAIL_REGEX "%1: o1\\[t\\]:sbf = 1|rror|Assert|Abort" REQUIRES sbf)
# Nor is a capture, which a rule's match puts a formula in place of.
add_multiline_repl_test(sat_cmd-rigid_fold_keeps_a_capture_operand
	"%1: T U [$]X[\r\n]"
	STDIN "n T U $X\\nq\\n"
	FAIL_REGEX "%1: [$]X[\r\n]|rror|Assert|Abort")
# Two blocks whose streams meet the constant: their answers are T and F
# (specializing at the shared value decides them), not given yet. Each test
# accepts the right verdict or the refusal that names the dependency, and
# fails on the wrong verdict at any history number and on an error.
add_repl_test(sat_cmd-block_condition_streams_meet_the_constant_refused
	"sat {G(i1[t]:sbf & <:c> = 0)}:tau != 0"
	"%[0-9]+: T[\r\n]|depends on the value of an uninterpreted constant"
	FAIL_REGEX "%[0-9]+: F|Assert|Abort|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-block_condition_equal_blocks_at_a_value_refused
	"sat <:c>:sbf = 0 && {G o1[t]:sbf = <:c>}:tau = {G o1[t]:sbf = 1}:tau"
	"%[0-9]+: F[\r\n]|depends on the value of an uninterpreted constant"
	FAIL_REGEX "%[0-9]+: T|Assert|Abort|${TAU_REPL_DEFAULT_FAIL_REGEX}"
	REQUIRES ltlsynt sbf)
# A run reads its inputs at the values it chose (the named values,
# realizable_cmd-run_input_reads_the_chosen_constant), also a constant read
# only in the body of a rule of the value: at c = 0 the value p(0) is
# `0 != 0`, F, and o1[0] is 1; then F gives 1 and T gives 0. (The block
# branch alone refused the value and asked again: no o1[0] from it.)
add_multiline_repl_test(run_cmd-input_reads_the_run_constant_in_a_rule
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 0[\r\n]"
	STDIN "run 3 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(x:sbf) := <:c>:sbf != x. p(0:sbf).\\nF.\\nT.\\nq\\nq\\n"
	FAIL_REGEX "which this run has chosen|o1\\[0\\] := 0|Assert|Abort" REQUIRES sbf bv)
# A constant passed only to an argument the rule ignores is not read: the
# value is T, a nonempty set, and o1[0] is 0.
add_multiline_repl_test(run_cmd-input_passes_the_run_constant_to_an_unused_argument
	"o1\\[0\\] := 0[\r\n]"
	STDIN "run 4 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\np(x:sbf) := T. p(<:c>:sbf).\\nq\\nq\\n"
	FAIL_REGEX "which this run has chosen|o1\\[0\\] := 1|Assert|Abort" REQUIRES sbf bv)
# The every-value proof's held inputs are its own: a session declaration of
# one of its names (`w_ps0_p_c`) does not reach the proof. At c = 1 no
# program keeps i1 & c at 0: the answer is F or the refusal, never T.
add_multiline_repl_test(sat_cmd-every_value_proof_ignores_a_session_stream
	"%[0-9]+: F[\r\n]|depends on the value of an uninterpreted constant"
	STDIN "w_ps0_p_c:sbf := out console.\\nsat {G(i1[t]:sbf & <:c>:sbf = 0)}:tau != 0 && <:c>:sbf = 1\\nq\\n"
	FAIL_REGEX "%[0-9]+: T|Assert|Abort" REQUIRES ltlsynt sbf)
# A session cannot declare a stream of the proof's names (`w_` is
# reserved), and a verdict refuses one as run does
# (test_repl-refuses_like_run.cmake), so no command after the proof reads
# one: the realizable command is refused by the name and gives no F. The
# query before is T or the refusal; the pattern reads what follows the
# last command.
add_multiline_repl_test(sat_cmd-every_value_proof_keeps_the_session_stream
	"realizable G[(]w_ps0_p_c[[]t[]]:sbf = 0[)][^%]*Stream name uses a reserved internal prefix [(]name=w_ps0_p_c[)]"
	STDIN "w_ps0_p_c:sbf := out console.\\nsat {G(i1[t]:sbf & <:c>:sbf = 0)}:tau != 0\\nrealizable G(w_ps0_p_c[t]:sbf = 0)\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|Assert|Abort" REQUIRES ltlsynt sbf)
# A run's input is read as what it denotes: this value is F for every value
# of c, reads no constant, and gives o1[0] = 1 without a refusal.
add_multiline_repl_test(run_cmd-input_that_denotes_no_constant_is_read
	"o1\\[0\\] := 1[\r\n]"
	STDIN "run 1 step G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n(ex x:sbf (x = 0)) ? F : (<:c>:sbf != 0).\\nq\\nq\\n"
	FAIL_REGEX "which this run has chosen|o1\\[0\\] := 0|Assert|Abort" REQUIRES sbf bv)
# A history reference typed as a run's tau input is the formula it holds:
# %1 is F and gives 1; T gives 0. Read raw, %1 was a formula no
# normalization could decide (the named values alone: UNKNOWN, no o1[0]).
# (An entry that names the run's constant prints it without its type, so
# the expanded value names a constant of type tau, which the run refuses.)
add_multiline_repl_test(run_cmd-input_history_reference_is_expanded
	"o1\\[0\\] := 1[\r\n][^~]*o1\\[1\\] := 0[\r\n]"
	STDIN "{a}:sbf = {b}:sbf\\nrun 2 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n\\0451\\nT.\\nq\\nq\\n"
	FAIL_REGEX "could not decide %1|which this run has chosen|o1\\[0\\] := 0|Assert|Abort" REQUIRES sbf bv)
# The same under `overflow off` (#324), where a reference in a command stays
# for make_cli to splice as the stored tree: a run's tau input never goes
# through make_cli, so %1 is refused there and the value asked again; it
# must not reach the run raw.
add_multiline_repl_test(run_cmd-input_history_reference_under_overflow_off_is_refused
	"is not read under `overflow off`[^~]*o1\\[0\\] := 1[\r\n][^~]*o1\\[1\\] := 0[\r\n]"
	STDIN "{a}:sbf = {b}:sbf\\noverflow off\\nrun 2 steps G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n\\0451\\nF.\\nT.\\nq\\nq\\n"
	FAIL_REGEX "could not decide %1|which this run has chosen|o1\\[0\\] := 0|Assert|Abort" REQUIRES sbf bv)
# The entries a run's input names are the input's, not the next command's.
# %1 typed at the prompt was kept as a text of the next command, and its
# order (b before a) decided the next run's constants: b = 0, a = 1, and
# o2[0] = 1. Typed as T, or with no run before, a = 0 and o2[0] = 0.
add_multiline_repl_test(run_cmd-input_history_reference_stays_with_the_input
	"o1\\[0\\] := 0[\r\n][^~]*<:a>(:bv\\[2\\])? := 0[\r\n][^~]*o2\\[0\\] := 0[\r\n]"
	STDIN "<:b>:bv[2] = <:b>:bv[2] && <:a>:bv[2] = <:a>:bv[2]\\nrun 1 step G (<:c>:sbf = 0 && ((i1[t]:tau = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n\\0451\\nrun 1 step G (o2[t]:bv[2] = <:a>:bv[2]) && <:a>:bv[2] != <:b>:bv[2]\\nq\\n"
	FAIL_REGEX "o2\\[0\\] := [{] 1|<:b>(:bv\\[2\\])? := 0|Assert|Abort" REQUIRES sbf bv)
# A refused member refuses its whole tuple row: the corrected row is read
# for every member, and o1[0] is 1. The member names the run's constant with
# another type (tau, the default), which the run refuses; the named values
# alone repeated the refusal for the corrected row (its cached row).
add_multiline_repl_test(run_cmd-input_tuple_row_refused_then_corrected
	"with another type than the run's[^~]*o1\\[0\\] := 1[\r\n]"
	STDIN "type Pair = {a:tau, b:sbf}.\\ni:Pair := in console.\\nrun 1 step G(<:c>:sbf = 0 && ((i[t].a = 0) ? (o1[t]:bv[1] = 1) : (o1[t]:bv[1] = 0)))\\n{a:\"<:c>:tau != 0.\", b:\"1\"}\\n{a:\"F.\", b:\"0\"}\\nq\\nq\\n"
	FAIL_REGEX "o1\\[0\\] := 0|Assert|Abort" REQUIRES sbf bv)

# Two tau constants that define the same name differently keep their
# definitions apart: each reads its own. Their rules were merged into one
# list, which gives every call to the first matching rule, so the second
# constant read the first one's definition: G(o1 = 0) met G(o1 = 0) and the
# conjunction of two disjoint constants was not empty.
set(_own_defs_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|ssertion|terminate called|Segmentation|Aborted|UNKNOWN")
set(_own_defs_zero "{ f(x:sbf) := x = 0. G f(o1[t]:sbf) }:tau")
set(_own_defs_one "{ f(x:sbf) := x = 1. G f(o1[t]:sbf) }:tau")
add_repl_test(sat_cmd-constants_keep_their_own_definitions_meet
	"sat ${_own_defs_zero} & ${_own_defs_one} != 0" ": F[\r\n]" NO_TRACE
	FAIL_REGEX "${_own_defs_fail}|: T[\r\n]" REQUIRES ltlsynt sbf)
# the symmetric difference of the two is their union, not empty; it is
# written ^, as + is the arithmetic sum, which tau does not have
add_repl_test(sat_cmd-constants_keep_their_own_definitions_difference
	"sat ${_own_defs_zero} ^ ${_own_defs_one} != 0" ": T[\r\n]" NO_TRACE
	FAIL_REGEX "${_own_defs_fail}|: F[\r\n]" REQUIRES ltlsynt sbf)
# control: the same name defined the same way by both is one definition
add_repl_test(sat_cmd-constants_keep_their_own_definitions_same_rules
	"sat ${_own_defs_zero} & ${_own_defs_zero} != 0" ": T[\r\n]" NO_TRACE
	FAIL_REGEX "${_own_defs_fail}|: F[\r\n]" REQUIRES ltlsynt sbf)
# control: two names, nothing to keep apart
add_repl_test(sat_cmd-constants_keep_their_own_definitions_two_names
	"sat ${_own_defs_zero} & { g(x:sbf) := x = 1. G g(o1[t]:sbf) }:tau != 0"
	": F[\r\n]" NO_TRACE
	FAIL_REGEX "${_own_defs_fail}|: T[\r\n]" REQUIRES ltlsynt sbf)
# the same with two input-free constants of no argument: f() is T in the
# first and F in the second, so their meet is 0, not T & T
add_repl_test(sat_cmd-constants_keep_their_own_definitions_input_free
	"n {f() := T. f()}:tau & {f() := F. f()}:tau" "%1[^\r\n]*: 0[\r\n]" NO_TRACE
	FAIL_REGEX "${_own_defs_fail}|: 1[\r\n]" TIMEOUT 60)
# Both constants rename: a defines f and g, b defines f and reads the
# session's g. The two mains are the same tree, so a rename of the first
# must not be handed to the second: b keeps its f (o1 = 1) and the session's
# g (o2 = 1), a keeps its own (o1 = 0, o2 = 0), and they have nothing in
# common. With one memo for both, b read a's f and a's renamed g.
add_multiline_repl_test(sat_cmd-constants_keep_their_own_definitions_both_renamed
	"%[0-9]+: F[\r\n]"
	STDIN "g(x:sbf) := x = 1.\\nsat { f(x:sbf) := x = 0. g(x:sbf) := x = 0. G(f(o1[t]:sbf) && g(o2[t]:sbf)) }:tau & { f(x:sbf) := x = 1. G(f(o1[t]:sbf) && g(o2[t]:sbf)) }:tau != 0\\nq\\n"
	FAIL_REGEX "%[0-9]+: T|rror|Assert|Abort|terminate called|Segmentation" REQUIRES ltlsynt sbf)

# A comment takes any text to the end of its line. A character outside ASCII
# in it (the bytes of UTF-8 are not printable) was a syntax error at its
# first byte. The payload writes the bytes of "café" and of an em dash.
add_multiline_repl_test(sat_cmd-comment_with_non_ascii
	"%1: T[\r\n]"
	STDIN "sat T # caf\\xc3\\xa9 \\xe2\\x80\\x94 na\\xc3\\xafve\\nq\\n"
	FAIL_REGEX "%1: F|rror|Assert|Abort|Segmentation")
# The comment still ends with its line: the command on the next line runs.
add_multiline_repl_test(sat_cmd-comment_with_non_ascii_ends_at_newline
	"%1: T[\r\n].*%2: F[\r\n]"
	STDIN "sat T # caf\\xc3\\xa9\\nsat F # \\xe2\\x80\\x94\\nq\\n"
	FAIL_REGEX "rror|Assert|Abort|Segmentation")
# A character outside ASCII is still no part of a formula.
add_multiline_repl_test(sat_cmd-non_ascii_outside_comment_is_refused
	"Syntax Error"
	STDIN "sat \\xc3\\xa9 = 0\\nq\\n"
	NO_FAIL_REGEX)
# A line that ends in a comment inside an open bracket waits for its next
# line, as without the comment, and the comment ends there.
add_multiline_repl_test(sat_cmd-comment_inside_open_bracket_continues
	"%1: F[\r\n]"
	"sat (T # c" "&& F)."
	FAIL_REGEX "%1: T|rror|Assert|Abort|Segmentation")
add_multiline_repl_test(sat_cmd-comment_inside_open_offset_continues
	"%1: F[\r\n]"
	"sat always (o1[t # c" "- 1] = 0 && o1[t-1] != 0)."
	FAIL_REGEX "%1: T|rror|Assert|Abort|Segmentation")

# A meet of independent joins equated to 1 is decided join by join: Boole
# decomposing the whole side costs a path per cofactor, 2^n for n joins (14
# took seconds, 15 half a minute, so 18 is minutes). The same conjunction
# written as one equation per join was always fast.
function(sat_cmd_meet_of_joins _out _joins _extra)
	set(_meet "")
	foreach(_i RANGE 1 ${_joins})
		math(EXPR _a "2 * ${_i} - 1")
		math(EXPR _b "2 * ${_i}")
		if(_meet STREQUAL "")
			set(_meet "(o${_a}[t] | o${_b}[t])")
		else()
			set(_meet "${_meet} & (o${_a}[t] | o${_b}[t])")
		endif()
	endforeach()
	set(${_out} "sat G (((${_meet})${_extra}) = 1)" PARENT_SCOPE)
endfunction()
# Decided without the self-check: a step of the run solves the meet whole, in
# time that doubles with each join. Six joins are decided with it.
sat_cmd_meet_of_joins(_big_sat 18 "")
add_repl_test(sat_cmd-meet_of_independent_joins_equals_1 "${_big_sat}"
	"%1: T" FAIL_REGEX "%1: F|Error" NO_TRACE TIMEOUT 120
	ENV TAU_LTL_SELF_CHECK_STEPS=0)
sat_cmd_meet_of_joins(_six_sat 6 "")
add_repl_test(sat_cmd-meet_of_six_independent_joins_equals_1 "${_six_sat}"
	"%1: T" FAIL_REGEX "%1: F|Error" NO_TRACE)
# One operand, over variables of its own, is contradictory: the split must not
# lose it (the variables o41 and o42 appear last).
sat_cmd_meet_of_joins(_big_unsat 18
	" & ((o41[t] | o42[t]) & o41[t]' & o42[t]')")
add_repl_test(sat_cmd-meet_of_independent_joins_equals_1_unsat "${_big_unsat}"
	"%1: F" FAIL_REGEX "%1: T|Error" NO_TRACE TIMEOUT 120)
# Few variables: decomposed whole, answers as before. The contradicting
# operands share a variable with a join.
sat_cmd_meet_of_joins(_small_sat 3 "")
add_repl_test(sat_cmd-meet_of_joins_equals_1_small "${_small_sat}"
	"%1: T" FAIL_REGEX "%1: F|Error" NO_TRACE TIMEOUT 60)
sat_cmd_meet_of_joins(_small_unsat 3 " & o1[t]' & o2[t]'")
add_repl_test(sat_cmd-meet_of_joins_equals_1_small_unsat "${_small_unsat}"
	"%1: F" FAIL_REGEX "%1: T|Error" NO_TRACE TIMEOUT 60)
add_multiline_repl_test(sat_cmd-comment_ending_in_tab_inside_open_bracket_continues
	"%1: F[\r\n]"
	"sat (T # c	" "&& F)."
	FAIL_REGEX "%1: T|rror|Assert|Abort|Segmentation")

# `ltl-safety-route game`: the game decides a safety formula. This one (fuzz,
# gamefuzz seed 63; oracle F) the Tau fixpoints do not decide within their
# time limit, and ran past it; the game decides it at once.
add_repl_test(sat_cmd-safety_route_game_decides
	"sat (o4230[0]:bv[2] = {1}:bv[2]) && (always ((({3}:bv[2] ^ (o4230[t]:bv[2])') <= {0}:bv[2]) || ((({1}:bv[2] * o4230[t]:bv[2]))' >= ((i4230[t]:bv[2] - o4230[t]:bv[2]) ^ o4230[t]:bv[2])))) && (always ([t > 0] -> ((!((o4230[t-1]:bv[2] * o4230[t]:bv[2]) != ((i4230[t-1]:bv[2] - o4230[t-1]:bv[2]) ^ (i4230[t-1]:bv[2])'))) <-> (((({3}:bv[2] | i4230[t]:bv[2]) ^ {3}:bv[2]) > {3}:bv[2]) <-> (((o4230[t-1]:bv[2] ^ i4230[t-1]:bv[2]) & (o4230[t]:bv[2] & o4230[t]:bv[2])) != ((o4230[t]:bv[2] ^ i4230[t-1]:bv[2]) - o4230[t]:bv[2]))))))"
	"%1: F" FAIL_REGEX "%[0-9]+: T|time limit"
	FLAGS --ltl-safety-route game --time-limit 30 TIMEOUT 60
	REQUIRES ltlsynt bv)
# the same verdict on a safety formula both routes decide at once
add_repl_test(sat_cmd-safety_route_game_agrees
	"sat (o4230[0]:bv[2] = {1}:bv[2]) && (always ((({3}:bv[2] ^ (o4230[t]:bv[2])') <= {0}:bv[2]) || ((({1}:bv[2] * o4230[t]:bv[2]))' >= ((i4230[t]:bv[2] - o4230[t]:bv[2]) ^ o4230[t]:bv[2]))))"
	"%1: F" FAIL_REGEX "%[0-9]+: T"
	FLAGS --ltl-safety-route game REQUIRES ltlsynt bv)
add_repl_test(sat_cmd-safety_route_option
	"set ltl-safety-route game. get ltl-safety-route. set ltl-safety-route fixpoints. get ltl-safety-route"
	"ltl-safety-route: *game.*ltl-safety-route: *fixpoints")
# `ltl-safety-route game` keeps every verdict of the Tau fixpoints: a formula
# without streams (the skeleton has no proposition for it) and one the game
# leaves open (a free tau variable beside a block) are decided as before.
add_repl_test(sat_cmd-safety_route_game_no_streams "sat ex x (x = 0)" ": T"
	FLAGS --ltl-safety-route game)
add_repl_test(sat_cmd-safety_route_game_falls_back
	"sat ex x (x:tau & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau != 0)"
	"%1: T" FAIL_REGEX "%1: F|UNKNOWN|Error|Assert|Abort"
	FLAGS --ltl-safety-route game REQUIRES ltlsynt sbf)
add_repl_test(sat_cmd-safety_route_game_falls_back_shared_constant
	"sat ex x (x:tau & { <:c>:sbf != 0 && always o1[t]:sbf = 0 }:tau != 0 && <:c>:sbf = 0)"
	"%1: F" FAIL_REGEX "%1: T|UNKNOWN|Error|Assert|Abort"
	FLAGS --ltl-safety-route game REQUIRES ltlsynt sbf)

# At d=0 the block is nonempty, and elsewhere it is empty. Requiring
# c=d makes the equality impossible even with two different names.
foreach(_route on off)
	add_repl_test(sat_cmd-one_parameter_through_equality_${_route}
		"set ltl-fixpoint-route ${_route}. sat <:c>:tau = { G (o1[t]:bv[1] = 0 && <:d>:tau = 0) }:tau && <:c>:tau = <:d>:tau"
		"%1: F[\r\n]" FLAGS --benchmarks=false NO_TRACE REQUIRES bv)
endforeach()
# Without the equality choose d=0 and c the set of constant-zero outputs.
add_repl_test(sat_cmd-independent_parameter_in_coefficient
	"sat <:c>:tau = { G (o1[t]:bv[1] = 0 && <:d>:tau = 0) }:tau && <:d>:tau = 0"
	"%1: T[\r\n]" FLAGS --benchmarks=false NO_TRACE REQUIRES bv)
