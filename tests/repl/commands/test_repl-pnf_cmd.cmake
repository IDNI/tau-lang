#
# prenex normal form tests
#

# The quantifiers come to the front with names of their own: x is free on
# the right and y on the left, and neither is captured.
add_repl_test(normal_forms-pnf_wff_no_capture
	"pnf (ex x x = y) && (all y y = 0 || x != 0)"
	": ex b2 all b1 [^\n]*x != 0" TIMEOUT 60)
add_repl_test(normal_forms-pnf_wff_mem_abs
	"(ex x x = y) && z = 0. pnf %1"
	"%[0-9]+[^:]*: ex b1 [^\n]*z = 0" TIMEOUT 60)
add_repl_test(normal_forms-pnf_wff_quantifier_free "pnf x = 0" ": x = 0"
	TIMEOUT 60)

# A quantifier under a temporal operator cannot leave it: a clear refusal.
add_repl_test(normal_forms-pnf_refuses_quantifier_under_always
	"pnf always (ex x (x = o1[t] && x != i1[t]))"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
# Nor can a binder move over a temporal operand: Tau reads the formula by its
# temporal layer, and ex x (x != y && sometimes o1[t] = 0) is read as always
# sometimes where the input is a sometimes. A formula with both a quantifier
# and a temporal operator (LTL and CTL* ones included) is refused.
add_repl_test(normal_forms-pnf_refuses_binder_over_sometimes
	"pnf (ex x x != y) && sometimes o1[t] = 0"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
add_repl_test(normal_forms-pnf_refuses_binder_over_until
	"pnf (always (ex x x = o1[t])) || ((o1[t] = 0) U (o2[t] = 0))"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
add_repl_test(normal_forms-pnf_refuses_binder_over_ctl
	"fragment ctl_star. pnf (ex x x != y) && A (G (o1[t] = 1))"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
# A term has no binders to move.
add_repl_test(normal_forms-pnf_refuses_term "pnf x'"
	"formula, not for a term" NO_FAIL_REGEX TIMEOUT 60)
