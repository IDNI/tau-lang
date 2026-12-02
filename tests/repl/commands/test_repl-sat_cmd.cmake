#
# sat command
#

include(add_repl_test)

# the sat command checks if a Tau formula is satisfiable and prints T or F
add_repl_test(sat_cmd-t "sat T" ": T")
add_repl_test(sat_cmd-f "sat F" ": F")
add_repl_test(sat_cmd-formula "sat x = 0" ": T")

# satisfiable formulas
add_repl_test(sat_cmd-wff_sat   "sat X = 0"        ": T")
add_repl_test(sat_cmd-wff_sat2  "sat X != 0"       ": T")
add_repl_test(sat_cmd-disjunct  "sat X = 0 || Y = 0" ": T")

# unsatisfiable formulas
add_repl_test(sat_cmd-contradiction "sat X = 0 && X != 0" ": F")

# with rec-relation defs
add_repl_test(sat_cmd-rr_pred "p(X) := X = 0. sat p(t)" ": T")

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
	"f(x) := f(x)'. sat f(1) = 0" "definition expansion oscillates" NO_FAIL_REGEX)
# GitHub #72: a conjunction of N clauses with pairwise disjoint variable
# support used to be decided by a single Boole decomposition over the whole
# formula -- a 2^N Shannon expansion, since no branch ever simplified a
# sibling clause. N=15 took ~15 s and N=18 timed out before the per-component
# block split; each component is now decided on its own, so N=20 is instant.
add_repl_test(sat_cmd-issue72_disjoint_support_ladder
	"sat always ((o0[t]=1 -> o1[t]=1) && (o10[t]=1 -> o11[t]=1) && (o20[t]=1 -> o21[t]=1) && (o30[t]=1 -> o31[t]=1) && (o40[t]=1 -> o41[t]=1) && (o50[t]=1 -> o51[t]=1) && (o60[t]=1 -> o61[t]=1) && (o70[t]=1 -> o71[t]=1) && (o80[t]=1 -> o81[t]=1) && (o90[t]=1 -> o91[t]=1) && (o100[t]=1 -> o101[t]=1) && (o110[t]=1 -> o111[t]=1) && (o120[t]=1 -> o121[t]=1) && (o130[t]=1 -> o131[t]=1) && (o140[t]=1 -> o141[t]=1) && (o150[t]=1 -> o151[t]=1) && (o160[t]=1 -> o161[t]=1) && (o170[t]=1 -> o171[t]=1) && (o180[t]=1 -> o181[t]=1) && (o190[t]=1 -> o191[t]=1))"
	": T" NO_TRACE TIMEOUT 60)
# A spec without a temporal wrapper is implicitly `always`: a 2-bit stream
# cannot increase forever and the environment owns i1, so these are unsat
# like their explicit `always` spelling; `=` and `>=` are satisfiable
# controls.
add_repl_test(sat_cmd-issue137_bare_increase "sat o1[t]:bv[2] > o1[t-1]:bv[2]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_always_increase "sat always o1[t]:bv[2] > o1[t-1]:bv[2]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_decrease "sat o1[t]:bv[3] < o1[t-1]:bv[3]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_input "sat o1[t]:bv[2] > i1[t]:bv[2]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_input_lookback "sat o1[t]:bv[2] > i1[t-1]:bv[2]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_const_position "sat o1[t]:bv[2] = {1}:bv[2] && o1[1]:bv[2] = {2}:bv[2]." ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_equal "sat o1[t]:bv[2] = o1[t-1]:bv[2]." ": T" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_input_geq "sat o1[t]:bv[2] >= i1[t]:bv[2]." ": T" TIMEOUT 60)
add_repl_test(sat_cmd-issue137_bare_unsat_fast "sat o1[t]:bv[2] > {3}:bv[2]." ": F" TIMEOUT 60)

# Under bv-widening the all-ones value of bv[8] is not the top of a sum,
# which is computed at 9 bits: x + x = 256 for x = 128, and 256 & 255 is 0.
# The laws that read {255}:bv[8] as the top (X & 1 = X, X | 1 = 1,
# X ^ 1 = X') folded these to F. Each holds modularly as well.
add_repl_test(sat_cmd-bv_widened_sum_and_all_ones
	"sat ex x (x:bv[8] = {128}:bv[8] && (((x:bv[8] + x:bv[8]) & {255}:bv[8]) <= {0}:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_all_ones_and
	"sat ex x (x:bv[8] = {128}:bv[8] && (({255}:bv[8] & (x:bv[8] + x:bv[8])) <= {0}:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_or_all_ones
	"sat ex x (x:bv[8] = {128}:bv[8] && (((x:bv[8] + x:bv[8]) | {255}:bv[8]) = (x:bv[8] + x:bv[8]) + {255}:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_all_ones_or
	"sat ex x (x:bv[8] = {128}:bv[8] && (({255}:bv[8] | (x:bv[8] + x:bv[8])) = (x:bv[8] + x:bv[8]) + {255}:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_xor_all_ones
	"sat ex x (x:bv[8] = {128}:bv[8] && (((x:bv[8] + x:bv[8]) ^ {255}:bv[8]) = (x:bv[8] + x:bv[8]) + {255}:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
# max(1, X) = 1 and min(1, X) = X read the typed 1 as the greatest value,
# which a widened sum passes: max(1:bv[1], 1 + x) is 2 for x = 1, so it is
# 1 only for x = 0, and min(1:bv[1], 1 + x) is 1 + x only for x = 0.
add_repl_test(sat_cmd-bv_widened_max_with_top
	"valid (max(1:bv[1], {1}:bv[1] + x:bv[1]) = 1:bv[1]) <-> (x:bv[1] = 0)" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_top_max
	"valid (max({1}:bv[1] + x:bv[1], 1:bv[1]) = 1:bv[1]) <-> (x:bv[1] = 0)" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_min_with_top
	"valid (min(1:bv[1], {1}:bv[1] + x:bv[1]) = {1}:bv[1] + x:bv[1]) <-> (x:bv[1] = 0)" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_max_with_top_modular
	"valid max(1:bv[1], {1}:bv[1] + x:bv[1]) = 1:bv[1]" ": T" FAIL_REGEX ": F" FLAGS --bv-widening false REQUIRES bv)
add_repl_test(sat_cmd-bv_sum_and_all_ones_modular
	"sat ex x (x:bv[8] = {128}:bv[8] && (((x:bv[8] + x:bv[8]) & {255}:bv[8]) <= {0}:bv[8]))" ": T" FAIL_REGEX ": F" REQUIRES bv)
# The XOR with all ones folded to a complement even where its operand has no
# sum: x ^ 255 is 127 for x = 128, but the complement x' was computed at the
# 9 bits of the other side, x + x = 256, where it is 383. The literal and
# the bound-value forms agree.
add_repl_test(sat_cmd-bv_widened_all_ones_xor_beside_wider_sum
	"sat ex x (x:bv[8] = {128}:bv[8] && (x:bv[8] ^ {255}:bv[8]) <= (x:bv[8] + x:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_all_ones_xor_first_beside_wider_sum
	"sat ex x (x:bv[8] = {128}:bv[8] && ({255}:bv[8] ^ x:bv[8]) <= (x:bv[8] + x:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_bound_all_ones_xor_beside_wider_sum
	"sat ex x ex z (x:bv[8] = {128}:bv[8] && z:bv[8] = {255}:bv[8] && (x:bv[8] ^ z:bv[8]) <= (x:bv[8] + x:bv[8]))" ": T" FAIL_REGEX ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_all_ones_xor_modular
	"sat ex x (x:bv[8] = {128}:bv[8] && (x:bv[8] ^ {255}:bv[8]) = {127}:bv[8])" ": T" FAIL_REGEX ": F" REQUIRES bv)

# issue #130: equality substitution looped forever on a representative that
# contained its own class member and ended in std::bad_alloc
add_repl_test(sat_cmd-issue130_self_absorbing_x "sat x = x & y' && x' != 0" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_self_absorbing_a "sat a = a & b && a' != 0" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_negated_alias "sat x = x & y' && z = x'" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_sbf "sat x:sbf = x:sbf & y:sbf' && x:sbf' != 0" ": T" TIMEOUT 30)
add_repl_test(sat_cmd-issue130_normalize "n x = x & y' && x' != 0" ": .*x' != 0" TIMEOUT 30)

# The Boole decomposition of x1 ^ ... ^ xn is a DAG with two distinct
# cofactors per level but 2^n paths. The decomposition, the BDD build of its
# result, the equality substitution over it and the quantifier renaming must
# each process a shared subterm once, or n=32 never finishes.
add_repl_test(sat_cmd-xor_ladder_sat
	"sat x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0"
	": T" NO_TRACE TIMEOUT 60)
add_repl_test(sat_cmd-xor_ladder_valid
	"valid x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0"
	": F" NO_TRACE TIMEOUT 60)
add_repl_test(sat_cmd-xor_ladder_quantified
	"valid all x1 ex x2 (x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11 ^ x12 ^ x13 ^ x14 ^ x15 ^ x16 ^ x17 ^ x18 ^ x19 ^ x20 ^ x21 ^ x22 ^ x23 ^ x24 ^ x25 ^ x26 ^ x27 ^ x28 ^ x29 ^ x30 ^ x31 ^ x32 = 0)"
	": T" NO_TRACE TIMEOUT 60)

# a top-level sometimes, alone or next to an always, is decided, not
# rejected as a Boolean combination of models
add_repl_test(sat_cmd-issue144_sometimes_tautology "sat sometimes (o1[t] = 0 || o1[t] != 0)" ": T")
add_repl_test(sat_cmd-issue144_sometimes_atom "sat sometimes o1[t] = 1" ": T")
add_repl_test(sat_cmd-issue144_sometimes_contradiction "sat sometimes (o1[t] = 1 && o1[t] = 0)" ": F")
add_repl_test(sat_cmd-issue144_always_and_sometimes "sat (always o1[t] = 1) && (sometimes o1[t] = 1)" ": T")
add_repl_test(sat_cmd-issue144_always_and_sometimes_conflict "sat (always o1[t] = 1) && (sometimes o1[t] = 0)" ": F")
add_repl_test(sat_cmd-issue144_sometimes_and_sometimes "sat (sometimes o1[t] = 1) && (sometimes o1[t] = 0)" ": T")
add_repl_test(sat_cmd-issue144_not_sometimes "sat !(sometimes o1[t] = 1)" ": T")
add_repl_test(sat_cmd-issue144_sometimes_lookback "sat sometimes (o1[t] = 1 && o1[t-1] = 0)" ": T")
add_repl_test(sat_cmd-issue144_unsat_sometimes_atom "unsat sometimes o1[t] = 1" ": F")

# The verdict of an unsatisfiable temporal bv spec must not depend
# on its stream names (the bv definitional elimination keeps the readers of a
# definition it reuses from an earlier round)
add_repl_test(sat_cmd-issue143_o1_o2 "sat always (!(((o2[t-1]:bv[2] = o2[t]) -> (o2[t-2] = o1[t-2]:bv[2]))) && ((o1[t] = o2[t-2]) <-> (o1[t-2] != o2[t])))" ": F" TIMEOUT 60)
add_repl_test(sat_cmd-issue143_o2_o1 "sat always (!(((o1[t-1]:bv[2] = o1[t]) -> (o1[t-2] = o2[t-2]:bv[2]))) && ((o2[t] = o1[t-2]) <-> (o2[t-2] != o1[t])))" ": F" TIMEOUT 60)

# A sometimes target behind a delay chain of three or more stages is reached
# only after the initial segment the flag search covers directly, so the
# verdict rests on the reachability fixpoint of the flag
set(_chain3 "o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o4[0] = 0 && o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1]")
set(_chain5 "o1[0] = 0 && o2[0] = 0 && o3[0] = 0 && o4[0] = 0 && o5[0] = 0 && o6[0] = 0 && o2[t] = o1[t-1] && o3[t] = o2[t-1] && o4[t] = o3[t-1] && o5[t] = o4[t-1] && o6[t] = o5[t-1]")
add_repl_test(sat_cmd-delay_chain3_sometimes_eq "sat (always (${_chain3})) && (sometimes o4[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain3_sometimes_neq "sat (always (${_chain3})) && (sometimes o4[t] != 0)" ": T")
add_repl_test(sat_cmd-delay_chain3_unsat "unsat (always (${_chain3})) && (sometimes o4[t] = 1)" ": F")
add_repl_test(sat_cmd-delay_chain3_valid_negation "valid !((always (${_chain3})) && (sometimes o4[t] = 1))" ": F")
add_repl_test(sat_cmd-delay_chain3_blocked "sat (always (${_chain3} && o1[t] = 0)) && (sometimes o4[t] = 1)" ": F")
add_repl_test(sat_cmd-delay_chain5_sometimes_mid "sat (always (${_chain5})) && (sometimes o4[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain5_sometimes_last "sat (always (${_chain5})) && (sometimes o6[t] = 1)" ": T")
add_repl_test(sat_cmd-delay_chain3_bv "sat (always (o1[0]:bv[8] = 0 && o2[0]:bv[8] = 0 && o3[0]:bv[8] = 0 && o4[0]:bv[8] = 0 && o2[t]:bv[8] = o1[t-1]:bv[8] && o3[t]:bv[8] = o2[t-1]:bv[8] && o4[t]:bv[8] = o3[t-1]:bv[8])) && (sometimes o4[t]:bv[8] = 1)" ": T")

# The inputs inside a sometimes are quantified universally, like every other
# input: the specification must reach the sometimes whatever the inputs do
add_repl_test(sat_cmd-sometimes_input_atom "sat sometimes i1[t] = 1" ": F")
add_repl_test(sat_cmd-sometimes_input_atom_unsat "unsat sometimes i1[t] = 1" ": T")
add_repl_test(sat_cmd-sometimes_input_lookback "sat sometimes i1[t-1] = 1" ": F")
add_repl_test(sat_cmd-always_output_sometimes_input "sat (always o1[t] = 1) && (sometimes i1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_output_and_input "sat (sometimes o1[t] = 1) && (sometimes i1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_output_copies_input "sat sometimes o1[t] = i1[t]" ": T")
add_repl_test(sat_cmd-sometimes_output_differs_from_input "sat sometimes o1[t] != i1[t]" ": T")
add_repl_test(sat_cmd-sometimes_output_reacts "sat (always o1[t] = i1[t]) && (sometimes (i1[t] = 1 -> o2[t] = 1))" ": T")
add_repl_test(sat_cmd-sometimes_constant_output_vs_input "sat (always o1[t] = 0) && (sometimes o1[t] = i1[t])" ": F")
# adding a conjunct never makes a specification satisfiable
add_repl_test(sat_cmd-sometimes_follower_output "sat (always o1[t] = i1[t]) && (sometimes o1[t] = 1)" ": F")
add_repl_test(sat_cmd-sometimes_follower_stronger "sat (always o1[t] = i1[t]) && (sometimes (i1[t] = 1 && o1[t] = 1))" ": F")
# sat agrees with realizable and with the full-LTL spelling
add_repl_test(sat_cmd-sometimes_input_realizable "realizable sometimes i1[t] = 1" ": F" REQUIRES ltlsynt)
add_repl_test(sat_cmd-sometimes_input_until "sat T U (i1[t] = 1)" ": F" REQUIRES ltlsynt)
# the step at which the sometimes holds may depend on the inputs: no single
# step forces it, but every input sequence reaches it
add_repl_test(sat_cmd-sometimes_input_dependent_step "sat sometimes (i1[t]:bv[1] = 1 || i1[t-1]:bv[1] = 0)" ": T" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_input_dependent_step2 "sat sometimes (i1[t-1]:bv[1] = 1 || i1[t-2]:bv[1] = 0)" ": T" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_input_constant_avoids "sat sometimes i1[t]:bv[1] != i1[t-1]:bv[1]" ": F" TIMEOUT 60)
add_repl_test(sat_cmd-sometimes_inputs_two_goals "sat (always ((o2[t-1]:bv[1] = 1 -> o1[t-1]:bv[1] = 1))) && (sometimes (o1[t]:bv[1] != i2[t]:bv[1])) && (sometimes (i2[t]:bv[1] = 0 && o1[t]:bv[1] = o1[t-1]:bv[1]'))" ": F" TIMEOUT 60)

# Each clause is enforced from its own deepest lookback: an always part that
# reads the past asks nothing during its warm-up, where a sometimes part that
# reads less far back may already hold
add_repl_test(sat_cmd-warm_up_sometimes_first_step "sat (always o1[t-1] = 1 && !(o2[t] = o1[t-1])) && (sometimes o2[t] = 1)" ": T")
add_repl_test(sat_cmd-warm_up_sometimes_output "sat (always o2[t] = 0 && o1[t-1] = 1) && (sometimes o2[t] = 1)" ": T")
add_repl_test(sat_cmd-warm_up_realizable "realizable (always o2[t] = 0 && o1[t-1] = 1) && (sometimes o2[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_continuation "sat (always (i2[t] = o1[t-2] || o1[t-1] = 0) && o1[t-1] = o1[t]) && (sometimes i1[t] != o1[t])" ": T")
add_repl_test(sat_cmd-warm_up_same_lookback "sat (always o2[t] = 0 && o1[t-1] = 1) && (sometimes (o2[t] = 1 && o1[t-1] = 1))" ": F")
add_repl_test(sat_cmd-warm_up_none "sat (always o2[t] = 0) && (sometimes o2[t] = 1)" ": F")
# The warm-up is the lookback a clause is written with, a literal that
# normalization drops included: the always parts below leave o2 free at steps
# 0 and 1
add_repl_test(sat_cmd-warm_up_tautology "sat (always o2[t] = 1 && o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_unsat "unsat (always o2[t] = 1 && o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)" ": F")
add_repl_test(sat_cmd-warm_up_tautology_complement "sat (always o2[t] = 1 && (o1[t-2] | o1[t-2]') = 1) && (sometimes o2[t-1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_disjunction "sat (always o2[t] = 1 && (o1[t-2] = 0 || o1[t-2] != 0)) && (sometimes o2[t-1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_own_always "sat (always o2[t] = 1) && (always o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_absorbed "sat (always o2[t] = 1) && (always (o2[t] = 1 || o1[t-2] = 0)) && (sometimes o2[t-1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_input "sat (always o2[t] = 1 && i1[t-1] = i1[t-1]) && (sometimes o2[t] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_bv "sat (always o2[t]:bv[1] = 1 && o1[t-2]:bv[1] = o1[t-2]:bv[1]) && (sometimes o2[t-1]:bv[1] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_realizable "realizable (always o2[t] = 1 && o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_tautology_until "sat (G (o2[t] = 1 && o1[t-2] = o1[t-2])) && (T U (o2[t-1] = 0))" ": T" REQUIRES ltlsynt)
# in a sometimes clause it delays the first step the clause may hold at
add_repl_test(sat_cmd-warm_up_tautology_sometimes "sat (always o2[t] = 1 && o3[t-1] = 0) && (sometimes (o2[t] = 0 && o1[t-1] = o1[t-1]))" ": F")
# a sometimes part implied by another one is still asked from its own warm-up
add_repl_test(sat_cmd-warm_up_implied_sometimes "sat (always o1[0] = 0 && o1[t] = 0 && o2[t] = 1 && o3[t-1] = 0) && (sometimes o2[t] = 0) && (sometimes (o2[t] = 0 || o1[t-1] = 1))" ": F")
# valid decides the negation with the same warm-ups: valid !φ agrees with
# sat φ, and an implication sees the later start of the always part
add_repl_test(sat_cmd-warm_up_tautology_valid_negation "valid !((always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes o2[t-1] = 0))" ": F")
add_repl_test(sat_cmd-warm_up_absorbed_valid_negation "valid !((always o2[t] = 1) && (always (o2[t] = 1 || o1[t-2] = 0)) && (sometimes o2[t-1] = 0))" ": F")
add_repl_test(sat_cmd-warm_up_tautology_valid_implied "valid (always o2[t] = 1) -> (always (o2[t] = 1 && o1[t-2] = o1[t-2]))" ": T")
add_repl_test(sat_cmd-warm_up_tautology_valid_not_implied "valid (always (o2[t] = 1 && o1[t-2] = o1[t-2])) -> (always o2[t] = 1)" ": F")
# the always statements of a negated specification still form one always
# part: o2[0] is free, so the sometimes can hold at step 1
add_repl_test(sat_cmd-warm_up_merged_always_valid_negation "valid !((always o2[t] = 1) && (always o2[t-1] != o1[t-1]) && (sometimes (o2[t-1] = o2[t]')))" ": F")
# a negated sometimes is asked from its own warm-up on: o2 may be 0 at step 0
add_repl_test(sat_cmd-warm_up_tautology_sat_negation "sat !(sometimes (o2[t] = 0 && o1[t-1] = o1[t-1])) && (sometimes o2[t] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_tautology_sometimes_realizable "realizable (always o2[t] = 1 && o3[t-1] = 0) && (sometimes (o2[t] = 0 && o1[t-1] = o1[t-1]))" ": F")

# An 8-bit output that falls every step and stays above four times its last
# value runs out of values only after a long unrolling, whose fixpoint checks
# nest one quantifier per step: the bits of the values decide them.
add_repl_test(sat_cmd-bv_falling_output "sat always o1[t]:bv[8] < o1[t-1]:bv[8] && {4}:bv[8] * o1[t-1]:bv[8] < o1[t]:bv[8]" ": F" TIMEOUT 120)

# Under bv-widening x + 0 is a sum, one bit wider than x, and x * 1 a
# product, 16 bits: their complements are 511 - x and 65535 - x, above 199.
# The identities x + 0 = x and x * 1 = x had dropped the width, so the
# complement was 255 - x; binding 0 or 1 to a variable gave F already.
add_repl_test(sat_cmd-bv_widened_plus_zero_keeps_its_width
	"sat ex x ((x:bv[8] + {0}:bv[8])' <= {199}:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_zero_plus_keeps_its_width
	"sat ex x (({0}:bv[8] + x:bv[8])' <= {199}:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_times_one_keeps_its_width
	"sat ex x ((x:bv[8] * {1}:bv[8])' <= {199}:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_plus_zero_modular
	"sat ex x ((x:bv[8] + {0}:bv[8])' <= {199}:bv[8])" ": T" FAIL_REGEX ": F"
	FLAGS --bv-widening false REQUIRES bv)
# A product under alternating quantifiers: whatever r is, s = -r leaves no u
# with s - u < s + r = 0.
add_repl_test(sat_cmd-bv_alternating_product "sat all p:bv[8] ex q:bv[8] ex r:bv[8] all s:bv[8] ex u:bv[8] (r * q != p && s - u < s + r)" ": F" FLAGS --bv-widening false TIMEOUT 120)
# Products of two 16-bit values under an until and of two 8-bit values of
# different steps: questions that stop on their time budget, not hang.
add_repl_budget_test(sat_cmd-bv_budget_wide_product
	"sat (((i1[t]:bv[16] = (o2[t-1]:bv[16] + o1[t]:bv[16])) && (o2[t]:bv[16] != i1[t]:bv[16])) U ((i1[t]:bv[16] = o2[t-1]:bv[16]) || ((o2[t]:bv[16] * o1[t]:bv[16]) < (o1[t]:bv[16] + o1[t]:bv[16]))))")
add_repl_budget_test(sat_cmd-bv_budget_product_of_steps
	"sat (always (((o1[t-1]:bv[8] - i1[t-1]:bv[8]) <= (o1[t]:bv[8] + i1[t-1]:bv[8])) || (i1[t-1]:bv[8] = o1[t]:bv[8]))) && (sometimes (((o1[t-1]:bv[8] - o1[t-1]:bv[8]) <= (o1[t-1]:bv[8] * {0}:bv[8])) && (o1[t-1]:bv[8] <= (i1[t]:bv[8] * i1[t-1]:bv[8])))) && (sometimes ((i1[t-1]:bv[8] - i1[t-1]:bv[8]) < o1[t-1]:bv[8]))")
# asked twice, the question stops on its budget twice: nothing the first
# command computed from the missing answer serves the second
add_repl_budget_test(sat_cmd-bv_budget_asked_twice
	"sat (G ((o2[t]:bv[16] * o2[t]:bv[16]) <= i1[t-1]:bv[16])) && (F ((i1[t]:bv[16] + o2[t]:bv[16]) < (i1[t-1]:bv[16] + o2[t-1]:bv[16]))). sat (G ((o2[t]:bv[16] * o2[t]:bv[16]) <= i1[t-1]:bv[16])) && (F ((i1[t]:bv[16] + o2[t]:bv[16]) < (i1[t-1]:bv[16] + o2[t-1]:bv[16])))")
if(TEST "test_repl-sat_cmd-bv_budget_asked_twice")
	set_tests_properties("test_repl-sat_cmd-bv_budget_asked_twice" PROPERTIES
		PASS_REGULAR_EXPRESSION "passed its time budget.*passed its time budget")
endif()

# A ground qlt formula over named endpoints that holds wherever they lie.
add_repl_test(sat_cmd-qlt_named_ground_tautology
	"sat {c}:qlt < {d}:qlt || {d}:qlt <= {c}:qlt" "%1[^%]*: T")

# A time constraint that never holds once its clause applies is reported: the
# clause reads o1[t-1], so it starts at step 1 and [t = 0] has no effect
# (GitHub #204). One that still holds there, or whose negation does, is not.
add_repl_test(sat_cmd-dead_time_constraint_warns
	"sat always ([t = 0] -> o1[t] = 1) && ([t >= 1] -> o1[t] = o1[t-1])"
	"never holds.*\\[t = 0\\].*%1[^%]*: T")
add_repl_test(sat_cmd-dead_time_constraint_lt
	"sat always ([t < 2] -> o1[t] = 1) && o1[t] = o1[t-2]"
	"never holds.*\\[t < 2\\]")
add_repl_test(sat_cmd-live_time_constraint_quiet
	"sat always ([t < 3] -> o1[t] = 1) && o1[t] = o1[t-2]"
	"%1[^%]*: T" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-time_constraint_at_lookback_quiet
	"sat always ([t >= 2] -> o1[t] = o1[t-2])"
	"%1[^%]*: T" FAIL_REGEX "never holds")
add_repl_test(sat_cmd-time_constraint_without_lookback_quiet
	"sat always ([t = 0] -> o1[t] = 1) && ([t = 1] -> o1[t] = 1)"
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
add_repl_test(sat_cmd-qlt_neq-fixed_other_singleton "sat a:qlt = {2}:qlt && (ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt))" ": T")
add_repl_test(sat_cmd-qlt_neq-constant_excluded_singleton "sat ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != {1}:qlt)" ": F")
add_repl_test(sat_cmd-qlt_neq-constant_other_singleton "sat ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != {2}:qlt)" ": T")
add_repl_test(sat_cmd-qlt_neq-symbolic_excluded_singleton "sat a:qlt = b:qlt && (ex x (a:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt))" ": F")
add_repl_test(sat_cmd-qlt_neq-symbolic_open_interval "sat ex x (a:qlt < x:qlt && x:qlt < b:qlt && x:qlt != c:qlt)" ": T")
add_repl_test(sat_cmd-qlt_neq-strict_empty_interval "sat ex x ({1}:qlt < x:qlt && x:qlt < {1}:qlt && x:qlt != a:qlt)" ": F")
add_repl_test(sat_cmd-qlt_neq-half_open_empty_interval "sat ex x (a:qlt < x:qlt && x:qlt <= a:qlt && x:qlt != b:qlt)" ": F")
add_repl_test(sat_cmd-qlt_neq-inconsistent_constant_bounds "sat ex x ({2}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt)" ": F")
add_repl_test(sat_cmd-qlt_neq-inconsistent_symbolic_bounds "sat a:qlt < b:qlt && (ex x (b:qlt <= x:qlt && x:qlt <= a:qlt && x:qlt != c:qlt))" ": F")

# GitHub #150: a lookback-free sometimes can hold at step 0, while an always
# part that reads o2[t-k] asks nothing before step k
set(_hold "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-1]:sbf")
set(_hold2 "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-2]:sbf")
set(_hold3 "o1[t]:sbf = 1 && o2[t]:sbf = o2[t-3]:sbf")
add_repl_test(sat_cmd-warm_up_goal_lookback1 "sat (always (${_hold})) && (sometimes o1[t]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_lookback1_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_lookback2 "sat (always (${_hold2})) && (sometimes o1[t]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_lookback2_realizable "realizable (always (${_hold2})) && (sometimes o1[t]:sbf = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_lookback3 "sat (always (${_hold3})) && (sometimes o1[t]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_lookback3_realizable "realizable (always (${_hold3})) && (sometimes o1[t]:sbf = 0)" ": T" REQUIRES ltlsynt)
# the goal that holds during the warm-up and the one that holds after it
add_repl_test(sat_cmd-warm_up_goal_both "sat (always (${_hold})) && (sometimes o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)" ": T")
add_repl_test(sat_cmd-warm_up_goal_both_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = 0) && (sometimes o1[t]:sbf = 1)" ": T" REQUIRES ltlsynt)
# a goal reading the past itself: o1[0] is still free
add_repl_test(sat_cmd-warm_up_goal_past "sat (always (${_hold})) && (sometimes o1[t-1]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_past2 "sat (always (${_hold2})) && (sometimes o1[t-1]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_past2_realizable "realizable (always (${_hold2})) && (sometimes o1[t-1]:sbf = 0)" ": T" REQUIRES ltlsynt)
# a goal with the lookback of the always part starts with it
add_repl_test(sat_cmd-warm_up_goal_same_lookback "sat (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" ": F")
add_repl_test(sat_cmd-warm_up_goal_same_lookback_realizable "realizable (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" ": F" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_impossible "sat (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o1[t]:sbf = 1))" ": F")
add_repl_test(sat_cmd-warm_up_goal_impossible_realizable "realizable (always (${_hold})) && (sometimes (o1[t]:sbf = 0 && o1[t]:sbf = 1))" ": F" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_no_lookback "sat (always o1[t]:sbf = 1) && (sometimes o1[t]:sbf = 0)" ": F")
# inputs
add_repl_test(sat_cmd-warm_up_goal_input_always "sat (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes o1[t]:sbf = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_input_always_realizable "realizable (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes o1[t]:sbf = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_input_sometimes "sat (always (${_hold})) && (sometimes o1[t]:sbf = i1[t]:sbf')" ": T")
add_repl_test(sat_cmd-warm_up_goal_input_sometimes_realizable "realizable (always (${_hold})) && (sometimes o1[t]:sbf = i1[t]:sbf')" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_input_no_lookback "sat (always o1[t]:sbf = i1[t]:sbf) && (sometimes o1[t]:sbf = 0)" ": F")
add_repl_test(sat_cmd-warm_up_goal_input_same_lookback_realizable "realizable (always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = o2[t-1]:sbf)) && (sometimes (o1[t]:sbf = 0 && o2[t-1]:sbf = 0))" ": F" REQUIRES ltlsynt)
# other algebras
add_repl_test(sat_cmd-warm_up_goal_bv "sat (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes o1[t]:bv[8] = 0)" ": T")
add_repl_test(sat_cmd-warm_up_goal_bv_realizable "realizable (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes o1[t]:bv[8] = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_bv_same_lookback "realizable (always (o1[t]:bv[8] = 1 && o2[t]:bv[8] = o2[t-1]:bv[8])) && (sometimes (o1[t]:bv[8] = 0 && o2[t-1]:bv[8] = 0))" ": F" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_bv_no_lookback "sat (always o1[t]:bv[8] = 1) && (sometimes o1[t]:bv[8] = 0)" ": F")
add_repl_test(sat_cmd-warm_up_goal_qint "sat (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes o1[t]:qint = {[1, 2)}:qint)" ": T")
add_repl_test(sat_cmd-warm_up_goal_qint_realizable "realizable (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes o1[t]:qint = {[1, 2)}:qint)" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_goal_qint_same_lookback "sat (always (o1[t]:qint = {[0, 1)}:qint && o2[t]:qint = o2[t-1]:qint)) && (sometimes (o1[t]:qint = {[1, 2)}:qint && o2[t-1]:qint = 0))" ": F")
add_repl_test(sat_cmd-warm_up_goal_qint_no_lookback "sat (always o1[t]:qint = {[0, 1)}:qint) && (sometimes o1[t]:qint = {[1, 2)}:qint)" ": F")
# The always statements of a clause form one always part, however they are
# written, so the split spelling must answer as the joint one.
set(_joint "(G(o1[t] = 0 && F(o2[t-1] = 1))) && (F(o1[t] != 0))")
set(_split "(G(o1[t] = 0)) && (G(F(o2[t-1] = 1))) && (F(o1[t] != 0))")
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_joint "sat ${_joint}" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body "sat ${_split}" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_realizable "realizable ${_split}" ": T" REQUIRES ltlsynt)
add_repl_test(sat_cmd-warm_up_split_always_temporal_body_normalize "normalize ${_split}" "F o1\\[t\\]:tau != 0")
add_repl_test(sat_cmd-warm_up_split_always_under_or "sat (G(o1[t] = 0)) && ((G(o2[t-1] = 1)) || (G(o3[t] = 1 && o1[t] = 1))) && (F(o1[t] != 0))" ": T")
set(_absorbed "((G(o1[t] = 0)) || ((G(o1[t] = 0)) && (G(o2[t-1] = 1)))) && (G(o3[t] = 1 && o1[0] = 1))")
add_repl_test(sat_cmd-warm_up_split_always_not_absorbed "sat ${_absorbed}" ": T")
add_repl_test(sat_cmd-warm_up_split_always_not_absorbed_normalize "normalize ${_absorbed}" "o2\\[t-1\\]")
add_repl_test(sat_cmd-warm_up_split_always_valid_joint "valid (G(o1[t] = 0 && o2[t-1] = 1)) -> (G(o1[t] = 0))" ": F")
add_repl_test(sat_cmd-warm_up_split_always_valid "valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0))" ": F")
add_repl_test(sat_cmd-warm_up_split_always_valid_same_lookback "valid ((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o2[t-1] = 1))" ": T")
add_repl_test(sat_cmd-warm_up_split_always_negated_valid "sat !(((G(o1[t] = 0)) && (G(o2[t-1] = 1))) -> (G(o1[t] = 0)))" ": T")
add_repl_test(sat_cmd-warm_up_split_always_valid_temporal_lookback "valid ((G(o1[t] = 0)) && (G(F(o1[t-2] = o1[t-2])))) -> (G(o1[t] = 0))" ": F")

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
add_repl_test(sat_cmd-expired_constraint_lookback1 "sat sometimes ([t < 1] && o1[t-1]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_lookback2 "sat sometimes ([t < 1] && o1[t-2]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_lookback3 "sat sometimes ([t < 2] && o1[t-3]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_past_pins "sat sometimes ([t < 1] && o1[t-3]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_empty "sat sometimes ([t < 0] && [t > 2] && o2[t-2]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-live_constraint_lookback2 "sat sometimes ([t < 3] && o1[t-2]:bv[1] = 0)" ": T" REQUIRES bv)
add_repl_test(sat_cmd-later_constraint_lookback2 "sat sometimes ([t > 3] && o1[t-2]:bv[1] = 0)" ": T" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_deeper_clause "sat (sometimes ([t < 1] && o1[t-1]:bv[1] = 0)) && (sometimes o2[t-3]:bv[1] = 0)" ": F" REQUIRES bv)
add_repl_test(sat_cmd-expired_constraint_deep_always "sat (always o2[t-3]:bv[1] = 0) && (sometimes ([t < 1] && o1[t]:bv[1] = 0))" ": T" REQUIRES bv)

# Every G statement joins one always part, which starts at its deepest
# lookback: beside a rule reading o7[t-2], the recurrence of o3 is not asked
# at step 1, so o3[1] = 61 is allowed; a conjunct outside G constrains it.
set(_sat_acc "(G(o3[t]:bv[8] = o3[t-1]:bv[8] + o1[t]:bv[8]) && o3[0]:bv[8] = o1[0]:bv[8])")
set(_sat_acc_t2 "G((o7[t-2]:bv[1] = {1}:bv[1]) -> o1[t]:bv[8] = {0}:bv[8])")
set(_sat_acc_pin "o1[0]:bv[8] = {30}:bv[8] && o1[1]:bv[8] = {30}:bv[8] && o3[1]:bv[8] = {61}:bv[8]")
add_repl_test(sat_cmd-accumulator_alone_is_constrained_at_step_1
	"sat ${_sat_acc} && ${_sat_acc_pin}" "%1: F" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-accumulator_beside_a_t2_rule_starts_at_step_2
	"sat ${_sat_acc} && ${_sat_acc_t2} && ${_sat_acc_pin}" "%1: T" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-accumulator_warm_up_step_stated_outside_g
	"sat ${_sat_acc} && ${_sat_acc_t2} && o3[1]:bv[8] = o3[0]:bv[8] + o1[1]:bv[8] && ${_sat_acc_pin}"
	"%1: F" FLAGS -c false NO_TRACE REQUIRES bv)

# X and Y are no operators: beside a stream they read as variables, and a
# warning says so.
add_repl_test(sat_cmd-x_beside_a_stream_warns
	"sat G(X o1[t]:bv[8] = 1)" "X is not an operator: .*o1\\[t\\+1\\]" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-y_beside_a_stream_warns
	"sat G(Y o1[t]:bv[8] = 1)" "Y is not an operator: .*o1\\[t-1\\]" FLAGS -c false NO_TRACE REQUIRES bv)
add_repl_test(sat_cmd-x_without_streams_does_not_warn
	"sat X = 0" "%1: T" FLAGS -c false NO_TRACE FAIL_REGEX "not an operator")

# A fex over bitvector arithmetic on a stream at t leaves the fixpoint
# implication undecided: the search stops at once and the answer is UNKNOWN.
add_repl_test(sat_cmd-fex_bv_arith_stream_at_t_unknown
	"sat (fex x (x:bv[2] + o1[t]:bv[2])) = 0"
	"the search stopped once a fixpoint implication went undecided"
	FAIL_REGEX "%[0-9]+: [TF]" TIMEOUT 60 REQUIRES bv)
add_repl_test(sat_cmd-fex_bv_arith_always_stream_at_t_unknown
	"sat G((fex x (x:bv[8] + o1[t]:bv[8])) = 0)"
	"the search stopped once a fixpoint implication went undecided"
	FAIL_REGEX "%[0-9]+: [TF]" TIMEOUT 60 REQUIRES bv)

# A fixed step under F is checked against the always part at that step, even
# when the flag of the F drops before it.
foreach(_fm "F(o1[1]:sbf = 1) && G(o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = i1[t]:sbf)"
		"F(o1[3]:sbf = 1) && G(o1[t-1]:sbf = 0)"
		"F(o1[0]:sbf = 1) && G(o1[t]:sbf = 0)"
		"o1[2]:sbf = 1 && G(o1[t]:sbf = 0)"
		"F(o1[t]:sbf = 1) && G(o1[t]:sbf = i1[t]:sbf)")
	string(MAKE_C_IDENTIFIER "${_fm}" _id)
	add_repl_test(sat_cmd-fixed_step_under_f_unsat-${_id} "sat ${_fm}" ": F")
endforeach()
foreach(_fm "F(o1[2]:sbf = 1 && o1[t]:sbf = 0)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = 1)"
		"F(o1[2]:sbf = 1) && G(o1[t]:sbf = o1[t-1]:sbf)")
	string(MAKE_C_IDENTIFIER "${_fm}" _id)
	add_repl_test(sat_cmd-fixed_step_under_f_sat-${_id} "sat ${_fm}" ": T")
endforeach()
add_repl_test(sat_cmd-fixed_step_under_f_unsat-bv
	"sat F(o1[1]:bv[8] = 1) && G(o1[t]:bv[8] = 0)" ": F" REQUIRES bv)

# Under bv-widening {255}:bv[8] is 255 next to a wider sum or product, not
# its top: nothing was read above it. Without widening the sum wraps.
add_repl_test(sat_cmd-bv_widened_sum_above_all_ones
	"sat ex x (x:bv[8] + x:bv[8] > { 255 }:bv[8])" ": T" FAIL_REGEX ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_at_least_all_ones
	"sat ex x (x:bv[8] + { 1 }:bv[8] >= { 255 }:bv[8])" ": T" FAIL_REGEX ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_sum_not_always_below_all_ones
	"sat all x (x:bv[8] + { 1 }:bv[8] < { 255 }:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_all_ones_below_sum
	"sat ex x ({ 255 }:bv[8] < x:bv[8] + { 1 }:bv[8])" ": T" FAIL_REGEX ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_product_above_all_ones
	"sat ex x (x:bv[8] * { 2 }:bv[8] > { 255 }:bv[8])" ": T" FAIL_REGEX ": F"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_widened_variable_not_above_all_ones
	"sat ex x (x:bv[8] > { 255 }:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_sum_wraps_below_all_ones
	"sat ex x (x:bv[8] + x:bv[8] > { 255 }:bv[8])" ": F" FAIL_REGEX ": T"
	FLAGS --bv-widening false REQUIRES bv)

# A sum wraps at its declared width unless bv-widening computes it exactly:
# x = 15 is the only witness of the first and the only counterexample of the
# second.
add_repl_test(sat_cmd-bv_overflow_wraps
	"sat ex x x + { 1 } < { 1 }:bv[4]" ": T" FLAGS --bv-widening false REQUIRES bv)
add_repl_test(sat_cmd-bv_overflow_widened
	"sat ex x x + { 1 } < { 1 }:bv[4]" ": F" FLAGS --bv-widening REQUIRES bv)
add_repl_test(sat_cmd-bv_successor_wraps
	"sat all x x + { 1 } > x:bv[4]" ": F" FLAGS --bv-widening false REQUIRES bv)
add_repl_test(sat_cmd-bv_successor_widened
	"sat all x x + { 1 } > x:bv[4]" ": T" FLAGS --bv-widening REQUIRES bv)
# A complement keeps its operand's width inside a wider sum: 255 - x + 2 is
# at least 2. At the sum's 9 bits the complement was 511 - x and wrapped.
add_repl_test(sat_cmd-bv_complement_widened_keeps_its_width
	"sat ex x (x:bv[8]' + { 2 }:bv[8] <= { 1 }:bv[8])" ": F" FLAGS --bv-widening REQUIRES bv)
# The operand of a complement is computed at the width its own subterms
# need: y + y needs 9 bits, so for y >= 128 the shift x >> (y + y) is 0 and
# its 8-bit complement is 255. At the operand's 8 bits y + y wrapped.
add_repl_test(sat_cmd-bv_complement_operand_keeps_its_inner_width
	"sat ex x ex y (y:bv[8] >= { 128 }:bv[8] && (x:bv[8] >> (y:bv[8] + y:bv[8]))' <= { 254 }:bv[8])"
	": F" FLAGS --bv-widening REQUIRES bv)
# The same complement where the shift amount fits: y = 1 and x = 4 give
# (4 >> 2)' = 255 - 1 = 254.
add_repl_test(sat_cmd-bv_complement_operand_with_a_small_amount
	"sat ex x ex y (y:bv[8] = { 1 }:bv[8] && x:bv[8] = { 4 }:bv[8] && (x:bv[8] >> (y:bv[8] + y:bv[8]))' <= { 254 }:bv[8])"
	": T" FLAGS --bv-widening REQUIRES bv)
