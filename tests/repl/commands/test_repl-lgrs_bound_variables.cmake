#
# lgrs of an equation with a functional quantifier (fex, fall)
#

include(add_repl_test)

# What fails a case: an error, the quantifier taken for a variable (a key
# `fex ... :=` or `fall ... :=`), the old refusals, and the words of a crash.
set(_lgrs_fq_fail "${TAU_REPL_DEFAULT_FAIL_REGEX}|Invalid argument|fex[^\r\n]*:=|fall[^\r\n]*:=|negated literal missing|Assert|assert|Segmentation|terminate called|core dumped")

# fex x f is the join of f over every x, fall x f the meet (README, "Boolean
# functions"). On devel 4641b3a1b lgrs solved for the quantifier as if it were
# a variable: `fex x x := fex x x`, and for a quantifier beside a free
# variable a Devel build stopped on an assertion (nso_ba.tmpl.h:47).

# fex x x is 1, so 1 = 0 has no solution
add_repl_test(lgrs_bound-sbf_fex_never "lgrs (fex x x:sbf) = 0:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# fall x x is 0, so 0 = 1 has no solution
add_repl_test(lgrs_bound-sbf_fall_never "lgrs (fall x x:sbf) = 1:sbf"
	"no solution[\r\n]" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# fex x (x & y) is y: every y solves y = y, the identity
add_repl_test(lgrs_bound-sbf_fex_beside_free "lgrs (fex x x:sbf & y:sbf) = y:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := y[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# fall x (x | y) is y: the identity again
add_repl_test(lgrs_bound-sbf_fall_beside_free "lgrs (fall x x:sbf | y:sbf) = y:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := y[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# fex x (x & {a}) is {a}: the equation {a} & y = 0, whose LGRS is y := {a'} y
# (the same block as `lgrs {a}:sbf & y:sbf = 0:sbf`, the control below)
add_repl_test(lgrs_bound-sbf_fex_constant "lgrs (fex x (x:sbf & {a}:sbf)) & y:sbf = 0:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ a' \\}:sbf y[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# nested: fall z (x | z y) is x, fex x x is 1, so 1 = y: y := 1
add_repl_test(lgrs_bound-sbf_nested "lgrs (fex x (fall z (x:sbf | z:sbf & y:sbf))) = y:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ 1 \\}:sbf[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# the bound y shadows the free y: fex y (y & {a}) is {a}, the free y stays
add_repl_test(lgrs_bound-sbf_shadowing "lgrs (fex y (y:sbf & {a}:sbf)) & y:sbf = 0:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ a' \\}:sbf y[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# the bound y beside the free y: fex y (y & {a}) is {a}, so {a} = y and
# y := {a}; reading the bound y as the free one would give the equation
# y & {a} = y instead, whose LGRS keeps y
add_repl_test(lgrs_bound-sbf_shadowing_apart "lgrs (fex y (y:sbf & {a}:sbf)) = y:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ a \\}:sbf[\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
# bitvectors: fex x (x & y) is y, fall x (x | y) is y
add_repl_test(lgrs_bound-bv_fex "lgrs (fex x x:bv[2] & y:bv[2]) = {1}:bv[2]"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ 1 \\}:bv\\[2\\][\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")
add_repl_test(lgrs_bound-bv_fall "lgrs (fall x x:bv[2] | y:bv[2]) = {3}:bv[2]"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ 3 \\}:bv\\[2\\][\r\n]+\\}" NO_TRACE FAIL_REGEX "${_lgrs_fq_fail}")

# A quantifier over a function reference keeps its binder (README): refused,
# as a quantifier over arithmetic is. devel solved for it as a variable
# (`fex x h(x) := ...`); a Devel build stopped on the assertion above.
add_repl_test(lgrs_bound-sbf_fex_function_reference "lgrs (fex x h(x:sbf)) & y:sbf = 0:sbf"
	"unresolved function or predicate symbol: no definition applies to it" NO_TRACE
	FAIL_REGEX "fex[^\r\n]*:=|Assert|assert|Segmentation|terminate called|core dumped")
add_repl_test(lgrs_bound-sbf_fall_function_reference "lgrs (fall x h(x:sbf)) & y:sbf = 0:sbf"
	"unresolved function or predicate symbol: no definition applies to it" NO_TRACE
	FAIL_REGEX "fall[^\r\n]*:=|Assert|assert|Segmentation|terminate called|core dumped")

# Controls (pass on devel too): the equation without the quantifier, and a
# quantifier over arithmetic, which lgrs refuses as non-Boolean.
add_repl_test(lgrs_bound-control_sbf_constant "lgrs {a}:sbf & y:sbf = 0:sbf"
	"solution: \\{[\r\n]+[^\r\n]*y := \\{ a' \\}:sbf y[\r\n]+\\}" NO_TRACE)
add_repl_test(lgrs_bound-control_bv_arithmetic "lgrs (fex x (x:bv[2] + y:bv[2])) = 0:bv[2]"
	"Found non-Boolean operation in equation" NO_TRACE NO_FAIL_REGEX)
