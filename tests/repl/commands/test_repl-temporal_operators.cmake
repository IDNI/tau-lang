#
# Every temporal spelling through the REPL: the prefix operators in their
# three spellings each (always/G/[], sometimes/F/<>), the binary operators
# in their word and letter spellings (until/U, release/R, weak_until/W,
# since/S, trigger/T) and the CTL* path quantifiers A and E.
#
# A parity case enters several spellings of one formula: the REPL reuses
# the history slot of a formula it already holds, so the "%1[^%]*%1" regex
# only matches when every spelling landed in slot 1.
#

include(add_repl_test)

# ── parity of the spellings ─────────────────────────────────────────────────

add_repl_test(temporal_ops-always_G_brackets_same_formula
	"G (o1[t] = 1). always o1[t] = 1. [] o1[t] = 1"
	"%1[^%]*%1[^%]*%1")
add_repl_test(temporal_ops-sometimes_F_diamond_same_formula
	"F (o1[t] = 1). sometimes o1[t] = 1. <> o1[t] = 1"
	"%1[^%]*%1[^%]*%1")
add_repl_test(temporal_ops-until_U_same_formula
	"(o1[t] = 0) U (o1[t] = 1). (o1[t] = 0) until (o1[t] = 1)"
	"%1[^%]*%1")
add_repl_test(temporal_ops-release_R_same_formula
	"(o1[t] = 0) R (o1[t] = 1). (o1[t] = 0) release (o1[t] = 1)"
	"%1[^%]*%1")
add_repl_test(temporal_ops-weak_until_W_same_formula
	"(o1[t] = 0) W (o1[t] = 1). (o1[t] = 0) weak_until (o1[t] = 1)"
	"%1[^%]*%1")
add_repl_test(temporal_ops-since_S_same_formula
	"(o1[t] = 0) S (o1[t] = 1). (o1[t] = 0) since (o1[t] = 1)"
	"%1[^%]*%1")
add_repl_test(temporal_ops-trigger_T_same_formula
	"(o1[t] = 0) T (o1[t] = 1). (o1[t] = 0) trigger (o1[t] = 1)"
	"%1[^%]*%1")
# the letter T is the trigger operator between operands and the constant
# true at an operand position
add_repl_test(temporal_ops-trigger_T_beside_constant_T
	"(o1[t] = 1) T T. (o1[t] = 1) trigger T"
	"%1[^%]*%1")

# ── the prefix operators through the deciding commands ──────────────────────

add_repl_test(temporal_ops-sat_always "sat always o1[t] = 1" ": T")
add_repl_test(temporal_ops-sat_G "sat G (o1[t] = 1)" ": T")
add_repl_test(temporal_ops-sat_brackets "sat [] o1[t] = 1" ": T")
add_repl_test(temporal_ops-sat_F "sat F (o1[t] = 1)" ": T")
add_repl_test(temporal_ops-sat_diamond "sat <> o1[t] = 1" ": T")
add_repl_test(temporal_ops-valid_brackets "valid [] (o1[t] | o1[t]' = 1)" ": T")
add_repl_test(temporal_ops-unsat_diamond "unsat <> (o1[t] = 1 && o1[t] = 0)" ": T")
add_repl_test(temporal_ops-realizable_G "realizable G (o1[t] = 1)" ": T")
add_repl_test(temporal_ops-unrealizable_F_input "unrealizable F (i1[t] = 1)" ": T" REQUIRES ltlsynt)
# normalize prints [] as always and <> as F, and each case pins that word
# only: what the operator holds is checked by its meaning, so any spelling of
# the same formula passes.
add_repl_test(temporal_ops-normalize_brackets_prints_always
	"normalize [] (o1[t] = 1 && o1[t] = 1). valid %1 <-> always o1[t] = 1"
	"%1: always .*%2: T[\r\n]")
add_repl_test(temporal_ops-normalize_diamond_prints_F
	"normalize <> (o1[t] = 1 && o1[t] = 1). valid %1 <-> sometimes o1[t] = 1"
	"%1: F .*%2: T[\r\n]")

# ── the binary operators through the deciding commands ──────────────────────

add_repl_test(temporal_ops-realizable_until "realizable (o1[t] = 0) until (o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_release "realizable (o1[t] = 1) release (o1[t] = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_weak_until "realizable (o1[t] = 0) weak_until (o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_since "realizable (o1[t] = 1) since (o1[t] = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_trigger "realizable (o1[t] = 1) trigger (o1[t] = 0)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_G_until "realizable G ((o1[t] = 0) until (o1[t] = 1))" ": T" REQUIRES ltlsynt)

# an input on the right of a strong operator cannot be forced; the weak
# one is satisfied by holding the left side forever
add_repl_test(temporal_ops-unrealizable_until_input "unrealizable (o1[t] = 0) until (i1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-unrealizable_release_input "unrealizable (o1[t] = 1) release (i1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-unrealizable_since_input "unrealizable (o1[t] = 1) since (i1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-unrealizable_trigger_input "unrealizable (o1[t] = 1) trigger (i1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-realizable_weak_until_input "realizable (o1[t] = 1) weak_until (i1[t] = 1)" ": T" REQUIRES ltlsynt)

# normalize keeps each binary operator and prints its letter
add_repl_test(temporal_ops-normalize_until_prints_U
	"normalize (o1[t] = 1) until (o1[t] = 0)" "o1\\[t\\]:tau = 1 U o1\\[t\\]:tau = 0")
add_repl_test(temporal_ops-normalize_release_prints_R
	"normalize (o1[t] = 1) release (o1[t] = 0)" "o1\\[t\\]:tau = 1 R o1\\[t\\]:tau = 0")
add_repl_test(temporal_ops-normalize_weak_until_prints_W
	"normalize (o1[t] = 1) weak_until (o1[t] = 0)" "o1\\[t\\]:tau = 1 W o1\\[t\\]:tau = 0")
add_repl_test(temporal_ops-normalize_since_prints_S
	"normalize (o1[t] = 1) since (o1[t] = 0)" "o1\\[t\\]:tau = 1 S o1\\[t\\]:tau = 0")
add_repl_test(temporal_ops-normalize_trigger_prints_T
	"normalize (o1[t] = 1) trigger (o1[t] = 0)" "o1\\[t\\]:tau = 1 T o1\\[t\\]:tau = 0")

# nnf carries a negation through each operator to its dual: U and R, S and
# T, G and F; W becomes R and an F; O is T S _ and H is F T _
add_repl_test(temporal_ops-nnf_not_until_is_release
	"nnf !((o1[t] = 1) U (o2[t] = 1))" "o1\\[t\\]:tau != 1 R o2\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_release_is_until
	"nnf !((o1[t] = 1) R (o2[t] = 1))" "o1\\[t\\]:tau != 1 U o2\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_weak_until
	"nnf !((o1[t] = 1) W (o2[t] = 1))"
	"o1\\[t\\]:tau != 1 R o2\\[t\\]:tau != 1 && F o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_since_is_trigger
	"nnf !((o1[t] = 1) S (o2[t] = 1))" "o1\\[t\\]:tau != 1 T o2\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_trigger_is_since
	"nnf !((o1[t] = 1) T (o2[t] = 1))" "o1\\[t\\]:tau != 1 S o2\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_always_is_sometimes
	"nnf !(G(o1[t] = 1))" "F o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_sometimes_is_always
	"nnf !(F(o1[t] = 1))" "always o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_once_is_since
	"nnf O(o1[t] = 1)" "T S o1\\[t\\]:tau = 1")
add_repl_test(temporal_ops-nnf_historically_is_trigger
	"nnf H(o1[t] = 1)" "F T o1\\[t\\]:tau = 1")
add_repl_test(temporal_ops-nnf_not_historically_is_once
	"nnf !(H(o1[t] = 1))" "T S o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_nested_until_in_since
	"nnf !((o1[t] = 1) S ((o2[t] = 1) U (o1[t] = 1)))"
	"o1\\[t\\]:tau != 1 T \\(o2\\[t\\]:tau != 1 R o1\\[t\\]:tau != 1\\)")

# ── the CTL* path quantifiers A and E ───────────────────────────────────────

# the default fragment rejects them
add_repl_test(temporal_ops-sat_A_rejected_by_default
	"sat A (G (o1[t] = 1))" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(temporal_ops-sat_E_rejected_by_default
	"sat E (F (o1[t] = 1))" "require the ctl_star" NO_FAIL_REGEX)

# every prefix spelling under A and E
add_repl_test(temporal_ops-sat_A_brackets_output "fragment ctl_star. sat A ([] o1[t] = 1)" ": T")
add_repl_test(temporal_ops-sat_A_G_output "fragment ctl_star. sat A (G (o1[t] = 1))" ": T")
add_repl_test(temporal_ops-sat_A_sometimes_output "fragment ctl_star. sat A (sometimes o1[t] = 1)" ": T")
add_repl_test(temporal_ops-sat_A_diamond_input "fragment ctl_star. sat A (<> i1[t] = 1)" ": F")
add_repl_test(temporal_ops-sat_E_diamond_output "fragment ctl_star. sat E (<> o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_E_F_output "fragment ctl_star. sat E (F (o1[t] = 1))" ": T" REQUIRES ltlsynt)

# every binary operator under A and E
add_repl_test(temporal_ops-sat_E_until_output "fragment ctl_star. sat E ((o1[t] = 0) until (o1[t] = 1))" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_A_until_input "fragment ctl_star. sat A ((o1[t] = 0) until (i1[t] = 1))" ": F" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_A_release_output "fragment ctl_star. sat A ((o1[t] = 1) release (o1[t] = 0))" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_A_weak_until_input "fragment ctl_star. sat A ((o1[t] = 1) weak_until (i1[t] = 1))" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_E_since_output "fragment ctl_star. sat E ((o1[t] = 1) since (o1[t] = 0))" ": T" REQUIRES ltlsynt)
add_repl_test(temporal_ops-sat_A_trigger_output "fragment ctl_star. sat A ((o1[t] = 1) trigger (o1[t] = 0))" ": T" REQUIRES ltlsynt)

# normalize and whatis keep the path quantifier
add_repl_test(temporal_ops-normalize_A_prints_A_always
	"fragment ctl_star. normalize A (G (o1[t] = 1))" "A always o1")
add_repl_test(temporal_ops-normalize_E_prints_E_F
	"fragment ctl_star. normalize E (<> o1[t] = 1)" "E F o1")
# nnf turns !A into E! and !E into A!
add_repl_test(temporal_ops-nnf_not_A_is_E
	"fragment ctl_star. nnf !(A(G(o1[t] = 1)))" "E F o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-nnf_not_E_is_A
	"fragment ctl_star. nnf !(E(F(o1[t] = 1)))" "A always o1\\[t\\]:tau != 1")
add_repl_test(temporal_ops-whatis_A_is_wff
	"fragment ctl_star. whatis A (always o1[t] = 1)" "node type: wff")
add_repl_test(temporal_ops-whatis_E_is_wff
	"fragment ctl_star. whatis E (sometimes o1[t] = 1)" "node type: wff")

# A constant next to a temporal formula needs no temporal quantifier of its
# own: it does not depend on time.
add_repl_test(temporal_ops-always_and_T
	"sat (always o1[t] = 1) && T" ": T")
add_repl_test(temporal_ops-always_and_F
	"sat (always o1[t] = 1) && F" ": F")
add_repl_test(temporal_ops-ctl_star_and_T
	"fragment ctl_star. sat (A F o51[t] = 1) && T" ": T")
