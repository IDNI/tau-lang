#
# lgrs of an equation that folds to T (every value solves it) or F (none)
#

include(add_repl_test)

# What fails a "no solution" case: an error, the old refusal, and the words of
# a crash.
set(_lgrs_fail "Error|Invalid argument|Assert|assert|Segmentation|terminate called|core dumped")

# Every value solves the equation: its least general reproductive solution is
# the identity on the variables as written. On devel 4641b3a1b each of these
# printed "Invalid argument(s)".
add_repl_test(lgrs_trivial-sbf_identity "lgrs x:sbf = x:sbf"
	"solution: \\{[\r\n]+[^\r\n]*x := x[\r\n]+\\}" NO_TRACE)
add_repl_test(lgrs_trivial-bv_identity "lgrs x:bv[2] & x:bv[2] = x:bv[2]"
	"solution: \\{[\r\n]+[^\r\n]*x := x[\r\n]+\\}" NO_TRACE)
# untyped: the default type, as for any other lgrs
add_repl_test(lgrs_trivial-untyped_identity "lgrs x = x"
	"solution: \\{[\r\n]+[^\r\n]*x := x[\r\n]+\\}" NO_TRACE)
# no variable: an empty solution block, as solve prints for T
add_repl_test(lgrs_trivial-sbf_identity_no_vars "lgrs {a}:sbf = {a}:sbf"
	"solution: \\{[\r\n]+\\}" NO_TRACE)
# only the free variable: the bound x of fex is no variable of the equation
add_repl_test(lgrs_trivial-sbf_identity_free_vars_only
	"lgrs (fex x x:sbf & y:sbf) = (fex x x:sbf & y:sbf)"
	"solution: \\{[\r\n]+[^\r\n]*y := y[\r\n]+\\}" NO_TRACE)
# a formula that folds to T is answered alike: every value solves it
add_repl_test(lgrs_trivial-sbf_identity_disjunction "lgrs x:sbf = x:sbf || y:sbf != 0"
	"solution: \\{[\r\n]+[^\r\n]*(x := x[\r\n]+[^\r\n]*y := y|y := y[\r\n]+[^\r\n]*x := x)[\r\n]+\\}"
	NO_TRACE)
# through a definition the argument folds before lgrs sees it: no variable is
# left, so the block is empty (every value is a solution)
add_repl_test(lgrs_trivial-sbf_identity_definition "p(x:sbf) := x = x. lgrs p(y:sbf)"
	"solution: \\{[\r\n]+\\}" NO_TRACE)

# No value solves the equation: "no solution", as for every other
# unsatisfiable equation (the control below).
add_repl_test(lgrs_trivial-sbf_never "lgrs (z:sbf ^ z:sbf) = 1:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")
add_repl_test(lgrs_trivial-bv_never "lgrs (x:bv[2] & 0:bv[2]) = 1:bv[2]"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")
add_repl_test(lgrs_trivial-sbf_never_no_vars "lgrs {a}:sbf = 0:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")
add_repl_test(lgrs_trivial-sbf_never_disequation "lgrs x:sbf != x:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")
add_repl_test(lgrs_trivial-sbf_never_definition "p(x:sbf) := (x ^ x) = 1:sbf. lgrs p(y:sbf)"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")

# Controls (pass on devel too): an equation that every value solves but that
# does not fold to T (lgrs finds the identity itself), an unsatisfiable
# equation that does not fold to F, an ordinary equation, and a formula that
# is no equation and neither T nor F, which stays refused.
add_repl_test(lgrs_trivial-control_sbf_identity_two_vars "lgrs x:sbf & y:sbf = y:sbf & x:sbf"
	"solution: \\{[\r\n]+[^\r\n]*(x := x[\r\n]+[^\r\n]*y := y|y := y[\r\n]+[^\r\n]*x := x)[\r\n]+\\}"
	NO_TRACE)
add_repl_test(lgrs_trivial-control_sbf_no_solution "lgrs x:sbf & {a}:sbf = {b}:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fail}")
add_repl_test(lgrs_trivial-control_bv_constant "lgrs x:bv[2] = {1}:bv[2]"
	"solution: \\{[\r\n]+[^\r\n]*x := \\{ 1 \\}:bv\\[2\\][\r\n]+\\}" NO_TRACE)
add_repl_test(lgrs_trivial-control_disjunction_refused "lgrs x:sbf = 0 || y:sbf = 0"
	"lgrs takes one equation between Boolean terms" NO_TRACE NO_FAIL_REGEX)
# an argument that cannot be read reports its error once (reading it again as
# written is only for an argument that folded to T)
add_repl_test(lgrs_trivial-control_error_once "lgrs %5"
	"History location does not exist" NO_TRACE
	FAIL_REGEX "History location does not exist[\r\n]+History location does not exist")
