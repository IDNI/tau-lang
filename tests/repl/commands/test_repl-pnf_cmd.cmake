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
# and a temporal operator (LTL ones included) is refused.
add_repl_test(normal_forms-pnf_refuses_binder_over_sometimes
	"pnf (ex x x != y) && sometimes o1[t] = 0"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
add_repl_test(normal_forms-pnf_refuses_binder_over_until
	"pnf (always (ex x x = o1[t])) || ((o1[t] = 0) U (o2[t] = 0))"
	"both a quantifier and a temporal operator" NO_FAIL_REGEX TIMEOUT 60)
# A term has no binders to move.
add_repl_test(normal_forms-pnf_refuses_term "pnf x'"
	"formula, not for a term" NO_FAIL_REGEX TIMEOUT 60)

# A part that reads no stream has one value at every step, so it needs no
# temporal operator beside one, and the normal forms print it so. The parse
# refused the text that n had printed.
add_repl_test(normal_forms-time_free_part_beside_sometimes
	"n x = 0 && F o1[t] = 0" "%1: x = 0 && F o1\\[t\\]:tau = 0[\r\n]")
add_repl_test(normal_forms-time_free_part_under_an_implication
	"n x = 0 -> G o1[t] = 0. n %1"
	"%1: x != 0 [|][|] always o1\\[t\\]:tau = 0[\r\n].*%1: x != 0 [|][|] always")
add_repl_test(normal_forms-bound_part_beside_always
	"sat (all x (x = 0 || x != 0)) && G o1[t] = 0" "%1: T[\r\n]")
# control: a part that reads step t is refused
add_repl_test(normal_forms-relative_part_beside_sometimes_refused
	"n o2[t] = 0 && F o1[t] = 0"
	"must be scoped by a temporal quantifier" FAIL_REGEX "%[0-9]+: ")

# Only the binders move: a complement in a term stays as written, and an
# operator over constants alone is computed.
add_repl_test(normal_forms-pnf_wff_keeps_a_complement
	"pnf (ex z z = x) && (x y)' = 0" "%1: ex b1 [^\r\n]*\\(xy\\)' = 0" NO_TRACE)
