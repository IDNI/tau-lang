#
# Realizability over bv[1], the two-element algebra: tau's semantics coincide
# with the propositional reading, so these verdicts have a single right
# answer. Both were wrong before (found by the CROSS-bv1 fuzz suite):
#   * a bare formula over an input took the whole-query BA sat fast path,
#     which chooses the input existentially (false REALIZABLE);
#   * the oracle emitted no environment assumption for the negative
#     polarities of pure-input atom pairs, so ltlsynt let the environment
#     make both `i = 0` and `i = 1` false (false UNREALIZABLE).
# Needs a live ltlsynt on PATH, like the other realizability tests.
#
add_repl_test(realizable_bv1-input_conjunct_is_unrealizable
	"realizable G ((o1[t]:bv[1] = 1) && (i1[t]:bv[1] = 0))" ": F")
add_repl_test(realizable_bv1-output_conjunct_is_realizable
	"realizable G ((o1[t]:bv[1] = 1) && (o2[t]:bv[1] = 0))" ": T")
add_repl_test(realizable_bv1-input_tautology_under_F
	"realizable F ((i1[t]:bv[1] = 0) || (i1[t]:bv[1] = 1))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_bv1-input_tautology_under_U
	"realizable (o1[t]:bv[1] = 1) until ((i1[t]:bv[1] = 0) || (i1[t]:bv[1] = 1))" ": T" REQUIRES ltlsynt)
add_repl_test(realizable_bv1-input_contradiction_under_F
	"realizable F ((i1[t]:bv[1] = 0) && (i1[t]:bv[1] = 1))" ": F")
add_repl_test(realizable_bv1-weak_until_tautology
	"realizable ((i1[t]:bv[1] = 0)) weak_until ((i1[t]:bv[1] = 1))" ": T" REQUIRES ltlsynt)

# Spot 2.16.3's global equivalence read the two disjunctions of step 0 as if
# they held at every step (o1 = !i1 always), so ltlsynt answered UNREALIZABLE;
# the controller plays o1 != i1 at step 0 and o1 = 1 after. Tau runs ltlsynt
# with --global-equivalence=no (patch 0005 fixes Spot itself).
add_repl_test(realizable_bv1-step0_disjunctions_with_sometimes
	"realizable (sometimes (o1[t]:bv[1] = 1)) && (o1[0]:bv[1] = 1 || i1[0]:bv[1] = 1) && (o1[0]:bv[1] = 0 || i1[0]:bv[1] = 0)" ": T" REQUIRES ltlsynt)
# Spot 2.16.3 decomposed G(i & q) -> (Gq & Gi) into a part it simplified to
# true and exited with "access to non-existing child"; Tau asks such a call
# again with --decompose=no (patch 0006 fixes Spot itself).
add_repl_test(realizable_bv1-implied_always_parts
	"realizable (always (i1[t]:bv[1] = 1 && o1[t]:bv[1] = 1)) -> ((always o1[t]:bv[1] = 1) && (always i1[t]:bv[1] = 1))" ": T" REQUIRES ltlsynt)
