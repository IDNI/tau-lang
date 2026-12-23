#
# solve / lgrs commands
#

include(add_repl_test)

# solve cvc5 sample with mod
add_repl_test(solver_cvc5_cmd "solve x : bv[16] % { 2 } = { 1 }"
	"x := \\{ 1 \\}:bv\\[16\\]")

# No size of the value the solver builds makes it give up on it.
add_repl_test(solver_cmd-built_value_keeps_the_solution
	"solve x:sbf != 0 && x:sbf != 1 && x != {a}:sbf"
	"solution: \\{[^}]*x := " FAIL_REGEX "no solution|rror")

# ---------------------------------------------------------------------------

# hsb -- tests/integration/solver/test_integration-solver-hsb.cpp

# find_solution (:17-30) -- test_find_solution, no pinned value (helper.h:18-24)
add_repl_test(solver_cmd-hsb-find_solution-one_var
	"solve {x[0] < 0}:hsb a = 0." "solution: \\{") # hsb.cpp:19-21
add_repl_test(solver_cmd-hsb-find_solution-two_vars
	"solve {x[0] < 0}:hsb a | {x[1] < 0}:hsb b = 0." "solution: \\{") # hsb.cpp:23-25
add_repl_test(solver_cmd-hsb-find_solution-complement
	"solve {x[0] < 0}:hsb a | {x[0] < 0}:hsb' b = 0." "solution: \\{") # hsb.cpp:27-29

# solve_inequality_system (:32-58) -- conjoined with && into one solve call
add_repl_test(solver_cmd-hsb-ineq_system-complement
	"solve {x[0] < 0}:hsb a != 0 && {x[0] < 0}:hsb' a != 0." "solution: \\{") # hsb.cpp:38-43
add_repl_test(solver_cmd-hsb-ineq_system-two_vars
	"solve {x[0] < 0}:hsb a != 0 && {x[1] < 0}:hsb b != 0." "solution: \\{") # hsb.cpp:45-50
add_repl_test(solver_cmd-hsb-ineq_system-generic_complement
	"solve a : hsb != 0 && (a : hsb)' != 0." "solution: \\{") # hsb.cpp:52-57

# solve_system (:60-88) -- equality && inequalities in one solve call
add_repl_test(solver_cmd-hsb-solve_system-basic
	"solve {x[0] < 0}:hsb a = 0 && {x[0] < 0}:hsb' a != 0." "solution: \\{") # hsb.cpp:67-72
add_repl_test(solver_cmd-hsb-solve_system-shared_coeff
	"solve {x[0] < 0}:hsb a | {x[0] < 0}:hsb b = 0 && {x[1] < 0}:hsb b != 0." "solution: \\{") # hsb.cpp:75-80
add_repl_test(solver_cmd-hsb-solve_system-relational
	"solve a : hsb & (b : hsb)' = 0 && (a : hsb & (b : hsb)' | (a : hsb)' & b : hsb != 0)." "solution: \\{") # hsb.cpp:82-87

# solve (:90-128)
add_repl_test(solver_cmd-hsb-solve-neq0
	"solve a : hsb != 0." "solution: \\{") # hsb.cpp:105-107
add_repl_test(solver_cmd-hsb-solve-neq0-min
	"solve --min (a : hsb != 0)." "no minimum solution was found" NO_FAIL_REGEX) # hsb.cpp:108
add_repl_test(solver_cmd-hsb-solve-neq0-max
	"solve --max (a : hsb != 0)." "solution: \\{") # hsb.cpp:109
add_repl_test(solver_cmd-hsb-solve-neq0_neq1
	"solve a : hsb != 0 && a : hsb != 1." "solution: \\{") # hsb.cpp:112-114
add_repl_test(solver_cmd-hsb-solve-neq0_neq1-min
	"solve --min (a : hsb != 0 && a : hsb != 1)." "no minimum solution was found" NO_FAIL_REGEX) # hsb.cpp:115
add_repl_test(solver_cmd-hsb-solve-neq0_neq1-max
	"solve --max (a : hsb != 0 && a : hsb != 1)." "no maximum solution was found" NO_FAIL_REGEX) # hsb.cpp:116
add_repl_test(solver_cmd-hsb-solve-unsatisfiable
	"solve a : hsb = 0 && a : hsb != 0." "no solution" NO_FAIL_REGEX) # hsb.cpp:124-126

# The guarded block is {G(o1[t] = 0)} when c is nonzero, else zero.
# The maximal candidate x=1 therefore still has to satisfy c != 0.
add_repl_test(solver_cmd-guarded_block_candidate
	"solve --max (x:tau & { G(o1[t]:sbf = 0) && <:c>:sbf != 0 }:tau != 0)"
	"solution: \\{[\r\n]+[ \t]*(<:c>:sbf := \\{ 1 \\}:sbf[\r\n]+[ \t]*x := \\{ T \\}:tau|x := \\{ T \\}:tau[\r\n]+[ \t]*<:c>:sbf := \\{ 1 \\}:sbf)"
	FLAGS --benchmarks=false NO_TRACE REQUIRES sbf ltlsynt)
add_repl_test(solver_cmd-guarded_block_contradiction
	"solve x:tau & { G(o1[t]:sbf = 0) && <:c>:sbf != 0 }:tau != 0 && <:c>:sbf = 0"
	"no solution" FLAGS --benchmarks=false NO_TRACE NO_FAIL_REGEX REQUIRES sbf ltlsynt)

# Here neither specification has a separate guard on c. Intersecting
# their program sets exposes the requirement c=0.
add_repl_test(solver_cmd-coefficients_share_a_parameter
	"solve x:tau & {G(o1[t]:sbf = <:c>:sbf)}:tau & {G(o1[t]:sbf = 0)}:tau != 0 && <:c>:sbf != 0"
	"no solution" FLAGS --benchmarks=false NO_TRACE NO_FAIL_REGEX REQUIRES sbf ltlsynt)
add_repl_test(solver_cmd-binding_is_shared_inside_a_disjunction
	"solve --min (x:tau = {G(o1[t]:sbf = 0 || <:c>:sbf != 0)}:tau && <:c>:sbf = 0)"
	"x := \\{ always o1\\[t\\]:sbf = 0 \\}:tau" FLAGS --benchmarks=false NO_TRACE
	REQUIRES sbf ltlsynt)
# At c=1, x=0. At c=0, x is a nonempty set of programs.
add_repl_test(solver_cmd-incomparable_parameter_fibers
	"solve --max (x:tau = {G(o1[t]:sbf = 0) && <:c>:sbf = 0}:tau)"
	"no greatest solution" FLAGS --benchmarks=false NO_TRACE NO_FAIL_REGEX REQUIRES sbf ltlsynt)

# With tau on both coordinates either maximal tuple is admissible. In both
# tuples the parameter is assigned once and x is fully specialized.
add_repl_test(solver_cmd-homogeneous_parameter_fibers
	"solve --max (x:tau = {G(o1[t]:sbf = 0) && <:c>:tau = 0}:tau)"
	"<:c>(:tau)? := \\{ [TF] \\}:tau" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := [^\r\n]*<:c>|no greatest|no maximum|no solution|UNKNOWN"
	REQUIRES sbf ltlsynt)

# At c=0 the block admits a program; at every other c it is empty.
add_repl_test(solver_cmd-parameter_equal_to_its_own_guarded_block
	"solve <:c>:tau = {o1[0]:sbf = 0 && <:c>:tau = 0}:tau"
	"no solution" FLAGS --benchmarks=false NO_TRACE NO_FAIL_REGEX REQUIRES sbf)

# Several qlt values are ordered as written, also when a block reads one of
# them: x comes first, so (5, 1) is greater than (1, 5). Written with c
# first, (1, 5) is the greater.
add_repl_test(solver_cmd-parameter_in_a_block_keeps_the_written_order
	"solve --max (((x:qlt = {5}:qlt && <:c>:qlt = {1}:qlt) || (x = {1}:qlt && <:c> = {5}:qlt)) && {always (o1[t]:sbf = 0 && <:c>:qlt <= {9}:qlt)}:tau != 0)"
	"x := \\{ 5 \\}:qlt" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 1 \\}|<:c>(:qlt)? := \\{ 5 \\}|UNKNOWN|no solution|rror"
	REQUIRES sbf qlt ltlsynt)
add_repl_test(solver_cmd-parameter_in_a_block_written_first
	"solve --max (((<:c>:qlt = {1}:qlt && x:qlt = {5}:qlt) || (x = {1}:qlt && <:c> = {5}:qlt)) && {always (o1[t]:sbf = 0 && <:c>:qlt <= {9}:qlt)}:tau != 0)"
	"x := \\{ 1 \\}:qlt" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 5 \\}|<:c>(:qlt)? := \\{ 1 \\}|UNKNOWN|no solution|rror"
	REQUIRES sbf qlt ltlsynt)
# Here the block reads c beside a stream, with no rigid guard on c, and
# admits the constant stream c for every c, so (5, 1) and (1, 5) are both
# solutions. Each path fixes c, which the blocks of that path then read.
# The greatest is (5, 1) with x written first and c = 5, x = 1 with c
# written first, for qlt and for bitvectors alike.
add_repl_test(solver_cmd-unguarded_parameter_qlt_x_first
	"solve --max (((x:qlt = {5}:qlt && <:c>:qlt = {1}:qlt) || (x = {1}:qlt && <:c> = {5}:qlt)) && {always (o1[t]:qlt = <:c>:qlt)}:tau != 0)"
	"x := \\{ 5 \\}:qlt" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 1 \\}|<:c>(:qlt)? := \\{ 5 \\}|UNKNOWN|no solution|no maximum|rror"
	REQUIRES qlt ltlsynt)
add_repl_test(solver_cmd-unguarded_parameter_qlt_c_first
	"solve --max (((<:c>:qlt = {5}:qlt && x:qlt = {1}:qlt) || (<:c> = {1}:qlt && x = {5}:qlt)) && {always (o1[t]:qlt = <:c>:qlt)}:tau != 0)"
	"x := \\{ 1 \\}:qlt" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 5 \\}|<:c>(:qlt)? := \\{ 1 \\}|UNKNOWN|no solution|no maximum|rror"
	REQUIRES qlt ltlsynt)
add_repl_test(solver_cmd-unguarded_parameter_bv_x_first
	"solve --max (((x:bv[3] = {5}:bv[3] && <:c>:bv[3] = {1}:bv[3]) || (x = {1}:bv[3] && <:c> = {5}:bv[3])) && {always (o1[t]:bv[3] = <:c>:bv[3])}:tau != 0)"
	"x := \\{ 5 \\}:bv\\[3\\]" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 1 \\}|<:c>(:bv\\[3\\])? := \\{ 5 \\}|UNKNOWN|no solution|no maximum|rror"
	REQUIRES bv ltlsynt)
add_repl_test(solver_cmd-unguarded_parameter_bv_c_first
	"solve --max (((<:c>:bv[3] = {5}:bv[3] && x:bv[3] = {1}:bv[3]) || (<:c> = {1}:bv[3] && x = {5}:bv[3])) && {always (o1[t]:bv[3] = <:c>:bv[3])}:tau != 0)"
	"x := \\{ 1 \\}:bv\\[3\\]" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 5 \\}|<:c>(:bv\\[3\\])? := \\{ 1 \\}|UNKNOWN|no solution|no maximum|rror"
	REQUIRES bv ltlsynt)
# The block of a path still reads its own value of c: at c = 1 it asks for
# o1 = 1 and o1 >= 3 at once and is empty, so (5, 1) is no solution and
# (1, 5) is the only one.
add_repl_test(solver_cmd-unguarded_parameter_block_still_constrains
	"solve --max (((x:qlt = {5}:qlt && <:c>:qlt = {1}:qlt) || (x = {1}:qlt && <:c> = {5}:qlt)) && {always (o1[t]:qlt = <:c>:qlt && o1[t]:qlt >= {3}:qlt)}:tau != 0)"
	"x := \\{ 1 \\}:qlt" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 5 \\}|<:c>(:qlt)? := \\{ 1 \\}|UNKNOWN|no solution|no maximum|rror"
	REQUIRES qlt ltlsynt)
# Control: the second path bounds c without fixing it, so no path is
# specialized. The greatest is (5, 1); the solver may still give no
# answer here, but never the smaller (1, 5).
add_repl_test(solver_cmd-unguarded_parameter_not_fixed_on_a_path
	"solve --max (((x:qlt = {5}:qlt && <:c>:qlt = {1}:qlt) || (x = {1}:qlt && <:c> <= {5}:qlt)) && {always (o1[t]:qlt = <:c>:qlt)}:tau != 0)"
	"x := \\{ 5 \\}:qlt|UNKNOWN|no maximum solution was found" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "x := \\{ 1 \\}|<:c>(:qlt)? := \\{ 5 \\}|no solution|Assertion|Segmentation"
	REQUIRES qlt ltlsynt)
# No greatest solution over several types is said in the words of any other
# such answer: (x = G, c = 0) and (x = 0, c = 1) are incomparable.
add_repl_test(solver_cmd-parameter_in_a_block_no_greatest_wording
	"solve --max (x:tau = {always (o1[t]:sbf = 0 && <:c>:sbf = 0)}:tau && <:c>:sbf != {a}:sbf && y:qlt = {0}:qlt)"
	"Solutions exist, but there is no greatest solution" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX ":= |UNKNOWN|no solution" REQUIRES sbf qlt ltlsynt)

# n conditions c <= k on one parameter cut its values into n + 1 regions:
# the split builds a branch for each region, not 2^n of them, and the notes
# of the comparison hooks about the blocks of the branches it went past are
# not printed beside the answer (the formula as written leaves two, from
# reading the block that still reads c beside streams).
set(_c_guards "")
foreach(i RANGE 1 14)
	math(EXPR _o "${i} + 1")
	string(APPEND _c_guards " && (o${_o}[t]:sbf = 0 || <:c>:qlt <= {${i}}:qlt)")
endforeach()
add_repl_test(solver_cmd-parameter_guards_split_by_region
	"solve --max (x:qlt <= <:c>:qlt && <:c>:qlt <= {100}:qlt && {always (o1[t]:sbf = 0${_c_guards})}:tau != 0)"
	"x := \\{ 100 \\}:qlt" FLAGS --benchmarks=false NO_TRACE TIMEOUT 60
	FAIL_REGEX "not supported.*not supported.*not supported|<:c>(:qlt)? := \\{ [0-9] |UNKNOWN|no solution|rror"
	REQUIRES sbf qlt ltlsynt)
# A block that reads the constant it defines asks for a fixed point: the
# refusal names it, and is no internal error.
add_repl_test(solver_cmd-parameter_fixed_point_is_named
	"solve <:c>:tau = {always (o1[t]:tau = <:c>:tau)}:tau"
	"fixed point" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy the formula|:= " REQUIRES ltlsynt)
# The block is nonempty for every c, so there is no solution: a definite
# answer, beside which the notes of the comparison hooks about the branches
# the route went past are not printed (two stay from the formula as written).
add_repl_test(solver_cmd-parameter_guards_no_solution_without_notes
	"solve (x:qlt = <:c>:qlt && {always (o1[t]:sbf = 0 && (o2[t]:sbf = 0 || <:c>:qlt <= {1}:qlt) && (o2[t]:sbf != 0 || <:c>:qlt > {1}:qlt))}:tau = 0)"
	"[Nn]o solution" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "not supported.*not supported.*not supported|:= |UNKNOWN|rror"
	REQUIRES sbf qlt ltlsynt)

# A comparison of free captures alone is no comparison of a tau constant:
# a solution may give the captures any value, and the variables beside them
# are solved.
add_repl_test(solver_cmd-capture_equation_beside_a_variable
	"solve (x:sbf = 0 && \\$a = \\$b)"
	"x := \\{ 0 \\}:sbf" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "did not reduce|undecided|no solution|UNKNOWN|rror" REQUIRES sbf)
# The check of a tau value reads the captures as the solver does.
add_repl_test(solver_cmd-capture_equation_beside_a_tau_variable
	"solve (x = 0 && \\$a = \\$b)"
	"x := \\{ F \\}:tau" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|UNKNOWN|rror")
add_repl_test(solver_cmd-capture_inequality_beside_a_variable
	"solve (x:sbf != 0 && \\$a != 0)"
	"x := \\{ 1 \\}:sbf" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "did not reduce|undecided|no solution|UNKNOWN|rror" REQUIRES sbf)
add_repl_test(solver_cmd-capture_inequality_beside_a_maximum
	"solve --max (x:sbf = 0 && \\$a != {0}:sbf)"
	"x := \\{ 0 \\}:sbf" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "did not reduce|undecided|no solution|UNKNOWN|rror" REQUIRES sbf)

# qint -- tests/integration/solver/test_integration-solver-qint.cpp

add_repl_test(solver_cmd-qint-find_solution-one_var
	"solve {[0, 1)}:qint x = 0." "solution: \\{") # qint.cpp:19-21
add_repl_test(solver_cmd-qint-find_solution-two_vars
	"solve {[0, 1)}:qint x | {[1, 2)}:qint y = 0." "solution: \\{") # qint.cpp:23-25
add_repl_test(solver_cmd-qint-find_solution-complement
	"solve {[0, 1)}:qint x | {[0, 1)}:qint' y = 0." "solution: \\{") # qint.cpp:27-29

add_repl_test(solver_cmd-qint-ineq_system-complement
	"solve {[0, 1)}:qint x != 0 && {[0, 1)}:qint' x != 0." "solution: \\{") # qint.cpp:38-43
add_repl_test(solver_cmd-qint-ineq_system-two_vars
	"solve {[0, 1)}:qint x != 0 && {[1, 2)}:qint y != 0." "solution: \\{") # qint.cpp:45-50
add_repl_test(solver_cmd-qint-ineq_system-generic_complement
	"solve x : qint != 0 && (x : qint)' != 0." "solution: \\{") # qint.cpp:52-57

add_repl_test(solver_cmd-qint-solve_system-basic
	"solve {[0, 1)}:qint x = 0 && {[0, 1)}:qint' x != 0." "solution: \\{") # qint.cpp:67-72
add_repl_test(solver_cmd-qint-solve_system-shared_coeff
	"solve {[0, 1)}:qint x | {[0, 1)}:qint y = 0 && {[1, 2)}:qint y != 0." "solution: \\{") # qint.cpp:74-79
add_repl_test(solver_cmd-qint-solve_system-relational
	"solve x : qint & (y : qint)' = 0 && (x : qint & (y : qint)' | (x : qint)' & y : qint != 0)." "solution: \\{") # qint.cpp:81-86

add_repl_test(solver_cmd-qint-solve-neq0
	"solve x : qint != 0." "solution: \\{") # qint.cpp:104-106
add_repl_test(solver_cmd-qint-solve-neq0-min
	"solve --min (x : qint != 0)." "no minimum solution was found" NO_FAIL_REGEX) # qint.cpp:107
add_repl_test(solver_cmd-qint-solve-neq0-max
	"solve --max (x : qint != 0)." "solution: \\{") # qint.cpp:108
add_repl_test(solver_cmd-qint-solve-neq0_neq1
	"solve x : qint != 0 && x : qint != 1." "solution: \\{") # qint.cpp:111-113
add_repl_test(solver_cmd-qint-solve-neq0_neq1-min
	"solve --min (x : qint != 0 && x : qint != 1)." "no minimum solution was found" NO_FAIL_REGEX) # qint.cpp:114
add_repl_test(solver_cmd-qint-solve-neq0_neq1-max
	"solve --max (x : qint != 0 && x : qint != 1)." "no maximum solution was found" NO_FAIL_REGEX) # qint.cpp:115
add_repl_test(solver_cmd-qint-solve-unsatisfiable
	"solve x : qint = 0 && x : qint != 0." "no solution" NO_FAIL_REGEX) # qint.cpp:123-125

# qlt -- src/boolean_algebras/qlt/tests/test_integration-solver-qlt.cpp
#
# A qlt variable and a qlt constant are points, so every value solve gives a
# qlt variable is one rational.
# A model with two variables is matched whole: each assignment, and no other.
# (Controls since round 4 of the qlt branch: 54291fffe gives these models
# too; the patterns were widened from one assignment to the whole model.)
add_repl_test(solver_cmd-qlt-find_solution-one_var
	"solve x:qlt <= {0}:qlt || x >= {1}:qlt." "x := \\{ 2 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-find_solution-two_vars
	"solve (x:qlt <= {0}:qlt || x >= {1}:qlt) && (y:qlt < {1}:qlt || y >= {2}:qlt)." "solution: \\{[\r\n]+[ \t]*x := \\{ 2 \\}:qlt[\r\n]+[ \t]*y := \\{ 0 \\}:qlt[\r\n]+\\}")
add_repl_test(solver_cmd-qlt-find_solution-inside_and_outside
	"solve (x:qlt <= {0}:qlt || x >= {1}:qlt) && {0}:qlt < y:qlt && y < {1}:qlt." "solution: \\{[\r\n]+[ \t]*x := \\{ 2 \\}:qlt[\r\n]+[ \t]*y := \\{ 1/2 \\}:qlt[\r\n]+\\}")

# x would lie in (0, 1) and outside it.
add_repl_test(solver_cmd-qlt-ineq_system-complement
	"solve {0}:qlt < x:qlt && x < {1}:qlt && (x <= {0}:qlt || x >= {1}:qlt)." "no solution" NO_FAIL_REGEX)
add_repl_test(solver_cmd-qlt-ineq_system-two_vars
	"solve {0}:qlt < x:qlt && x < {1}:qlt && {1}:qlt <= y:qlt && y < {2}:qlt." "solution: \\{[\r\n]+[ \t]*x := \\{ 1/2 \\}:qlt[\r\n]+[ \t]*y := \\{ 3/2 \\}:qlt[\r\n]+\\}")

add_repl_test(solver_cmd-qlt-solve_system-basic
	"solve (x:qlt <= {0}:qlt || x >= {1}:qlt) && !({0}:qlt < x && x < {1}:qlt)." "x := \\{ 2 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve_system-shared_coeff
	"solve (x:qlt <= {0}:qlt || x >= {1}:qlt) && (y:qlt <= {0}:qlt || y >= {1}:qlt) && {1}:qlt <= y && y < {2}:qlt." "solution: \\{[\r\n]+[ \t]*x := \\{ 3 \\}:qlt[\r\n]+[ \t]*y := \\{ 3/2 \\}:qlt[\r\n]+\\}")
add_repl_test(solver_cmd-qlt-solve_system-relational
	"solve x:qlt = y:qlt && x != y." "no solution" NO_FAIL_REGEX)
add_repl_test(solver_cmd-qlt-solve-two_points
	"solve x:qlt = {0}:qlt && x = {1}:qlt." "no solution" NO_FAIL_REGEX)
# A named point is the constant of its name, and the solution gives it a
# value (it answered "UNKNOWN: solve does not solve for named points yet").
add_repl_test(solver_cmd-qlt-solve-named_point
	"solve x:qlt = {c}:qlt && x > {0}:qlt." "solution: \\{[\r\n]+[ \t]*(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 1 \\}:qlt|<:c>:qlt := \\{ 1 \\}:qlt[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)[\r\n]+\\}" NO_TRACE FAIL_REGEX "UNKNOWN|no solution|Assertion|Segmentation")
# A function symbol without a definition: no model can be given, and solve
# says so as sat does for the same formula.
add_repl_test(solver_cmd-qlt-solve-undefined_function
	"solve x:qlt < f(y:qlt)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "UNKNOWN|solution:")
add_repl_test(solver_cmd-qlt-solve-undefined_function_alone
	"solve x:qlt < g(y:qlt) && g(y:qlt) < {0}:qlt."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "UNKNOWN|solution:")
add_repl_test(solver_cmd-qlt-sat-undefined_function
	"sat ex x, y (x:qlt < f(y:qlt))."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "UNKNOWN|%[0-9]+: [TF]")
# Rationals have no size limit: the point past the greatest long long is a
# value like any other. Each witness is the solver's pick (the first integer
# past a lower bound, else the simplest rational of a gap), a function of the
# input alone; the cases past long long in test_integration-solver-qlt accept
# any point.
add_repl_test(solver_cmd-qlt-solve-past_greatest_long_long
	"solve x:qlt > {9223372036854775807}:qlt." "x := \\{ 9223372036854775808 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-thirty_fractional_digits
	"solve x:qlt = {0.000000000000000000000000000001}:qlt."
	"x := \\{ 1/1000000000000000000000000000000 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-between_close_reciprocals
	"solve x:qlt > {1/4000000009}:qlt && x < {1/4000000007}:qlt."
	"x := \\{ 1/4000000008 \\}:qlt[\r\n]")
# 1/2 is excluded: the simplest rational of the gap is in use, so the
# simplest of a part beside it is taken.
add_repl_test(solver_cmd-qlt-excluded_value_takes_a_part_beside_it
	"solve x:qlt > {4611686018427387903/9223372036854775807}:qlt && x < {1}:qlt && x != {1/2}:qlt."
	"x := \\{ [0-9]+/[0-9]+ \\}:qlt" FAIL_REGEX "UNKNOWN|no solution|rror|x := \\{ 1/2 \\}")
add_repl_test(solver_cmd-qlt-solve-gteq_point
	"solve x:qlt >= {1}:qlt && x < {2}:qlt." "x := \\{ (1|3/2) \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-gteq_and_lteq
	"solve x:qlt >= {1}:qlt && x <= {1}:qlt." "x := \\{ 1 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-lteq_point
	"solve x:qlt <= {0}:qlt && x > {-1}:qlt." "x := \\{ (0|-1/2) \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-two_choices_each
	"solve (x:qlt = {3}:qlt || x = {4}:qlt) && (x = {5}:qlt || x = {6}:qlt)." "no solution" NO_FAIL_REGEX)
# A numerator of -9223372036854775808, whose magnitude does not fit a long
# long, is a value like any other.
add_repl_test(solver_cmd-qlt-solve-past_least_numerator
	"solve x:qlt = {-9223372036854775808/3}:qlt || x = {1/3}:qlt."
	"x := \\{ (1/3|-9223372036854775808/3) \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-equals_point
	"solve x:qlt = {1/2}:qlt." "x := \\{ 1/2 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-membership_and_order
	"solve x:qlt < y:qlt && {0}:qlt <= y && y <= {1}:qlt && x != {0}:qlt." "solution: \\{[\r\n]+[ \t]*x := \\{ -1 \\}:qlt[\r\n]+[ \t]*y := \\{ 1/2 \\}:qlt[\r\n]+\\}")

add_repl_test(solver_cmd-qlt-solve-neq0
	"solve x : qlt != {0}:qlt." "x := \\{ 1 \\}:qlt[\r\n]")
# Q has no least or greatest point: no extreme, though solutions exist.
add_repl_test(solver_cmd-qlt-solve-neq0-min
	"solve --min (x : qlt != {0}:qlt)." "Solutions exist, but there is no least solution"
	FAIL_REGEX "x :=|Assertion")
add_repl_test(solver_cmd-qlt-solve-neq0-max
	"solve --max (x : qlt != {0}:qlt)." "Solutions exist, but there is no greatest solution"
	FAIL_REGEX "x :=|Assertion")
add_repl_test(solver_cmd-qlt-solve-neq0_neq1
	"solve x : qlt != {0}:qlt && x : qlt != {1}:qlt." "x := \\{ 2 \\}:qlt[\r\n]")
add_repl_test(solver_cmd-qlt-solve-unsatisfiable
	"solve x : qlt = {0}:qlt && x : qlt != {0}:qlt." "no solution" NO_FAIL_REGEX)

# Regression: <= normalizes to a negated ordering atom (bf_nlteq); the omcat
# gate must still route it to qlt's own solver instead of falling through to
# the ABA solve_inequality_system, which cannot handle ordering atoms and
# used to abort the process.
add_repl_test(solver_cmd-qlt-solve-interval_via_lteq
	"solve {0}:qlt <= x:qlt && x:qlt <= {1}:qlt." "solution: \\{")

# Relations between qlt variables are solved jointly: the model satisfies them
# and a satisfiable chain has a solution.
add_repl_test(solver_cmd-qlt-solve-strict_pair
	"solve x:qlt < y:qlt" "y := \\{ 1 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-strict_pair_reversed
	"solve y:qlt < x:qlt" "x := \\{ 1 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-increasing_chain
	"solve x:qlt < y:qlt && y:qlt < z:qlt" "z := \\{ 2 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-decreasing_chain
	"solve z:qlt < y:qlt && y:qlt < x:qlt" "x := \\{ 2 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-bounded_chain
	"solve x:qlt < y:qlt && y:qlt < {0}:qlt" "x := \\{ -1 \\}:qlt")
add_repl_test(solver_cmd-qlt-solve-inconsistent_cycle
	"solve x:qlt < y:qlt && y:qlt < x:qlt" "no solution" NO_FAIL_REGEX)

# mixed -- tests/integration/solver/test_integration-solver-mixed.cpp

add_repl_test(solver_cmd-mixed-qint_qlt
	"solve {[0, 1)}:qint x != 0 && {0}:qlt < y:qlt && y < {1}:qlt." "solution: \\{") # mixed.cpp:32-35
add_repl_test(solver_cmd-mixed-hsb_qint
	"solve {x[0] < 0}:hsb a != 0 && {[0, 1)}:qint b != 0." "solution: \\{") # mixed.cpp:37-40
add_repl_test(solver_cmd-mixed-qlt_hsb
	"solve {0}:qlt < x:qlt && x < {1}:qlt && {x[0] < 0}:hsb a != 0." "solution: \\{") # mixed.cpp:42-45
add_repl_test(solver_cmd-mixed-three_way
	"solve {[0, 1)}:qint x != 0 && {0}:qlt < y:qlt && y < {1}:qlt && {x[0] < 0}:hsb a != 0." "solution: \\{") # mixed.cpp:47-50
add_repl_test(solver_cmd-mixed-unsatisfiable
	"solve {[0, 1)}:qint x = 0 && {0}:qlt < y:qlt && y < {1}:qlt && {[0, 1)}:qint x != 0." "no solution" NO_FAIL_REGEX) # mixed.cpp:52-55

# NOT migrated: mixed.cpp asserts semantics, so it cannot see a type LABEL.
add_repl_test(solver_cmd-mixed-per_binding_type
	"solve {0}:qlt < x:qlt && x < {1}:qlt && {x[0] < 0}:hsb a != 0." "a := \\{ top \\}:hsb[^0-9A-Za-z]")

# sbf -- tests/integration/solver/test_integration-solver-sbf.cpp

# find_solution (:23-64)
add_repl_test(solver_cmd-sbf-find_solution-one_var
	"solve x = 0." "solution: \\{") # sbf.cpp:29-32
add_repl_test(solver_cmd-sbf-find_solution-or
	"solve x | y = 0." "solution: \\{") # sbf.cpp:34-37
add_repl_test(solver_cmd-sbf-find_solution-or_neg
	"solve x | y' = 0." "solution: \\{") # sbf.cpp:39-42
add_repl_test(solver_cmd-sbf-find_solution-xor
	"solve x ^ y = 1." "solution: \\{") # sbf.cpp:44-47
add_repl_test(solver_cmd-sbf-find_solution-and
	"solve x & y = 0." "solution: \\{") # sbf.cpp:49-52
add_repl_test(solver_cmd-sbf-find_solution-and_neg
	"solve x & y' = 0." "solution: \\{") # sbf.cpp:54-57
add_repl_test(solver_cmd-sbf-find_solution-labelled_vars
	"solve <:a> z ^ <:b> z' = 0." "solution: \\{") # sbf.cpp:60-63

# lgrs (:66-86) -- direct match to the `lgrs` REPL command
add_repl_test(lgrs_cmd-sbf-or
	"lgrs x | y = 0." "solution: \\{") # sbf.cpp:77-80
add_repl_test(lgrs_cmd-sbf-and
	"lgrs x & y = 0." "solution: \\{") # sbf.cpp:82-85
# a valid equation is solved by every assignment, and an unsatisfiable one
# has no zero: neither is a malformed command
add_repl_test(lgrs_cmd-valid_equation_is_the_identity
	"lgrs x:sbf = x" "solution: \\{" FAIL_REGEX "Invalid argument")
add_repl_test(lgrs_cmd-equation_with_no_zero_has_no_solution
	"lgrs {a}:sbf = 0" "No solution" NO_FAIL_REGEX)

# solve_minterm_system (:88-120) -- conjoined with && into one solve call
add_repl_test(solver_cmd-sbf-minterm_system-disjoint_coeff
	"solve {a}:sbf x != 0 && {a}:sbf' x != 0." "solution: \\{") # sbf.cpp:109-113
add_repl_test(solver_cmd-sbf-minterm_system-two_vars
	"solve {a}:sbf x != 0 && {b}:sbf y != 0." "solution: \\{") # sbf.cpp:115-119

# solve_inequality_system (:122-188)
add_repl_test(solver_cmd-sbf-ineq_system-same_exponent
	"solve {a}:sbf x != 0 && {b}:sbf x != 0." "solution: \\{") # sbf.cpp:130-134
add_repl_test(solver_cmd-sbf-ineq_system-splitter_of_sbf
	"solve ({a}:sbf|{b}:sbf) x != 0 && {a}:sbf x' != 0." "solution: \\{") # sbf.cpp:139-144
add_repl_test(solver_cmd-sbf-ineq_system-splitter_of_a_sbf
	"solve {a}:sbf x != 0 && ({a}:sbf|{b}:sbf) x' != 0." "solution: \\{") # sbf.cpp:149-153
add_repl_test(solver_cmd-sbf-ineq_system-splitter_case4
	"solve x : sbf != 0 && (x : sbf)' != 0." "solution: \\{") # sbf.cpp:158-163
add_repl_test(solver_cmd-sbf-ineq_system-splitter_of_one
	"solve {a}:sbf&{b}:sbf x != 0 && ({a}:sbf|{b}:sbf) x' != 0." "solution: \\{") # sbf.cpp:169-173
add_repl_test(solver_cmd-sbf-ineq_system-splitter_case5
	"solve {a}:sbf x != 0 && {a}:sbf x' != 0." "solution: \\{") # sbf.cpp:176-180
add_repl_test(solver_cmd-sbf-ineq_system-monotonicity
	"solve x:sbf y' != 0 && (x : sbf)' != 0." "solution: \\{") # sbf.cpp:183-187

# solve_system (:190-288)
add_repl_test(solver_cmd-sbf-solve_system-one_var
	"solve {a}:sbf x = 0 && {a}:sbf x' != 0." "solution: \\{") # sbf.cpp:197-202
add_repl_test(solver_cmd-sbf-solve_system-two_var
	"solve {a}:sbf x y = 0 && {a}:sbf y != 0." "solution: \\{") # sbf.cpp:204-209
add_repl_test(solver_cmd-sbf-solve_system-two_var_or
	"solve {a}:sbf x | {a}:sbf y = 0 && {b}:sbf y x != 0." "solution: \\{") # sbf.cpp:211-220
add_repl_test(solver_cmd-sbf-solve_system-x_lt_y
	"solve x:sbf & y' = 0 && (x' & y:sbf | x & y' != 0)." "solution: \\{") # sbf.cpp:222-227
add_repl_test(solver_cmd-sbf-solve_system-y_eq_a_x_lt_y
	"solve y' & {a}:sbf | y & {a}:sbf' | x y' = 0 && (x' & y | x & y' != 0)." "solution: \\{") # sbf.cpp:229-234
add_repl_test(solver_cmd-sbf-solve_system-y_lt_x_z_lt_y
	"solve y:sbf & x' | z & y' = 0 && (y:sbf & x' | x & y' != 0) && (y:sbf & z' | z & y' != 0)." "solution: \\{") # sbf.cpp:236-242
add_repl_test(solver_cmd-sbf-solve_system-chain
	"solve x'y:sbf | y'z | wz' = 0 && ( w'z|wz' != 0:sbf) && (xy' != 0:sbf) && (yz' != 0:sbf)." "solution: \\{") # sbf.cpp:244-249
add_repl_test(solver_cmd-sbf-solve_system-monotonicity3
	"solve x:sbf | z y' = 0 && (y:sbf z' | y' z != 0) && (y' != 0:sbf)." "solution: \\{") # sbf.cpp:274-279
add_repl_test(solver_cmd-sbf-solve_system-monotonicity3_y1
	"solve x:sbf | x y' = 0 && (y x' | y'x != 0:sbf) && (y' != 0:sbf)." "solution: \\{") # sbf.cpp:282-287

# solve (:290-441)
add_repl_test(solver_cmd-sbf-solve-monotonicity1
	"solve o1[t] > {<:split1> != 0} && o1[t] != 1." "solution: \\{") # sbf.cpp:345-348
add_repl_test(solver_cmd-sbf-solve-y_lt_x_y_eq_a
	"solve y < x && y = {a}:sbf && x' != 0." "solution: \\{") # sbf.cpp:350-353
add_repl_test(solver_cmd-sbf-solve-monotonicity2
	"solve x = {a}:sbf && x < y && y != 1." "solution: \\{") # sbf.cpp:359-362
add_repl_test(solver_cmd-sbf-solve-monotonicity2_y2
	"solve x = {a}:sbf {b}:sbf && x < y && y != 1." "solution: \\{") # sbf.cpp:365-368
add_repl_test(solver_cmd-sbf-solve-neq0
	"solve x != 0." "solution: \\{") # sbf.cpp:370-373
add_repl_test(solver_cmd-sbf-solve-neq0-min
	"solve --min (x != 0)." "no minimum solution was found" NO_FAIL_REGEX) # sbf.cpp:373
add_repl_test(solver_cmd-sbf-solve-neq0-max
	"solve --max (x != 0)." "solution: \\{") # sbf.cpp:374
add_repl_test(solver_cmd-sbf-solve-neq0_neq1
	"solve x != 0 && x != 1." "solution: \\{") # sbf.cpp:377-380
add_repl_test(solver_cmd-sbf-solve-neq0_neq1-min
	"solve --min (x != 0 && x != 1)." "no minimum solution was found" NO_FAIL_REGEX) # sbf.cpp:380
add_repl_test(solver_cmd-sbf-solve-neq0_neq1-max
	"solve --max (x != 0 && x != 1)." "no maximum solution was found" NO_FAIL_REGEX) # sbf.cpp:381
add_repl_test(solver_cmd-sbf-solve-x_neq0_y_neq0
	"solve x != 0 && y != 0." "solution: \\{") # sbf.cpp:384-387
add_repl_test(solver_cmd-sbf-solve-x_neq0_y_neq0-min
	"solve --min (x != 0 && y != 0)." "no minimum solution was found" NO_FAIL_REGEX) # sbf.cpp:387
add_repl_test(solver_cmd-sbf-solve-x_neq0_y_neq0-max
	"solve --max (x != 0 && y != 0)." "solution: \\{") # sbf.cpp:388
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter
	"solve {<:z> = 0 && <:w> = 0} = o1[t] && o2[2] = { <:x> = 0 } && o3[1] = { <:y> = 0 }." "solution: \\{") # sbf.cpp:392-395
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter-min
	"solve --min ({<:z> = 0 && <:w> = 0} = o1[t] && o2[2] = { <:x> = 0 } && o3[1] = { <:y> = 0 })." "solution: \\{") # sbf.cpp:395
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter-max
	"solve --max ({<:z> = 0 && <:w> = 0} = o1[t] && o2[2] = { <:x> = 0 } && o3[1] = { <:y> = 0 })." "solution: \\{") # sbf.cpp:396
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter_sbf
	"solve {a & b}:sbf = o1[t] && o2[2] = { c }:sbf && o3[1] = { d }:sbf." "solution: \\{") # sbf.cpp:400-403
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter_sbf-min
	"solve --min ({a & b}:sbf = o1[t] && o2[2] = { c }:sbf && o3[1] = { d }:sbf)." "solution: \\{") # sbf.cpp:403
add_repl_test(solver_cmd-sbf-solve-lucca_interpreter_sbf-max
	"solve --max ({a & b}:sbf = o1[t] && o2[2] = { c }:sbf && o3[1] = { d }:sbf)." "solution: \\{") # sbf.cpp:404
add_repl_test(solver_cmd-sbf-solve-x_eq_a_y_eq_b
	"solve x = {a}:sbf && y = {b}:sbf." "solution: \\{") # sbf.cpp:408-411
add_repl_test(solver_cmd-sbf-solve-x_eq_a_y_eq_b-min
	"solve --min (x = {a}:sbf && y = {b}:sbf)." "solution: \\{") # sbf.cpp:411
add_repl_test(solver_cmd-sbf-solve-x_eq_a_y_eq_b-max
	"solve --max (x = {a}:sbf && y = {b}:sbf)." "solution: \\{") # sbf.cpp:412
add_repl_test(solver_cmd-sbf-solve-bv_single_var_eq
	"solve x:bv[8] = {0}:bv[8]." "solution: \\{") # sbf.cpp:416-419
add_repl_test(solver_cmd-sbf-solve-bv_single_var_eq-min
	"solve --min (x:bv[8] = {0}:bv[8])." "solution: \\{") # sbf.cpp:419
add_repl_test(solver_cmd-sbf-solve-bv_single_var_eq-max
	"solve --max (x:bv[8] = {0}:bv[8])." "solution: \\{") # sbf.cpp:420
add_repl_test(solver_cmd-sbf-solve-bv_two_var_eq
	"solve x:bv[8] = y:bv[8]." "solution: \\{") # sbf.cpp:423-426
add_repl_test(solver_cmd-sbf-solve-bv_two_var_eq-min
	"solve --min (x:bv[8] = y:bv[8])." "solution: \\{") # sbf.cpp:426
add_repl_test(solver_cmd-sbf-solve-bv_two_var_eq-max
	"solve --max (x:bv[8] = y:bv[8])." "solution: \\{") # sbf.cpp:427
add_repl_test(solver_cmd-sbf-solve-bv_conjunction
	"solve x:bv[8] = {0}:bv[8] && y:bv[8] = {0}:bv[8]." "solution: \\{") # sbf.cpp:430-433
add_repl_test(solver_cmd-sbf-solve-bv_conjunction-min
	"solve --min (x:bv[8] = {0}:bv[8] && y:bv[8] = {0}:bv[8])." "solution: \\{") # sbf.cpp:433
add_repl_test(solver_cmd-sbf-solve-bv_conjunction-max
	"solve --max (x:bv[8] = {0}:bv[8] && y:bv[8] = {0}:bv[8])." "solution: \\{") # sbf.cpp:434
add_repl_test(solver_cmd-sbf-solve-bv_unsatisfiable
	"solve x:bv[8] = {0}:bv[8] && x:bv[8] = {1}:bv[8]." "no solution" NO_FAIL_REGEX) # sbf.cpp:437-439

# ---------------------------------------------------------------------------
# issue-60: a solution whose value is the constant 0 or 1 is printed by
# print_solver_cmd_solution's zero/one branch, which needs the BA type of the
# solved variable. solve_cmd used to hand it the grammar nonterminal returned
# by get_type_and_arg instead, so every such solve aborted with
# `ba_types::type_tree: invalid ba_type_id <nt>`. bv equations were unaffected
# because their solutions take the general branch, which ignores the type.

# the constant-solution cases that used to abort
add_repl_test(solver_cmd-sbf_one "solve x:sbf = 1" "x := \\{ 1 \\}:sbf")
add_repl_test(solver_cmd-sbf_zero "solve x:sbf = 0" "x := \\{ 0 \\}:sbf")

# same, with the variable left untyped: the BA type falls back to
# node::ba::default_type(), which is `tau` for the REPL's BA pack
add_repl_test(solver_cmd-untyped_one "solve x = 1" "x := \\{ T \\}:tau")

# issue-60 as reported: through a user-defined function
add_repl_test(solver_cmd-sbf_through_def "f(x:sbf) := x:sbf. solve f(x:sbf) = 1"
	"x := \\{ 1 \\}:sbf")

# issue-60, bv half: solving through a user-defined function, both directions
add_repl_test(solver_cmd-bv_through_def
	"g(y:bv[16]) := y:bv[16]. solve g(y:bv[16]) = { 2 }:bv[16]"
	"y := \\{ 2 \\}:bv\\[16\\]")
add_repl_test(solver_cmd-bv_through_def_rev
	"g(y:bv[16]) := y:bv[16]. solve g({ 2 }:bv[16]) = y:bv[16]"
	"y := \\{ 2 \\}:bv\\[16\\]")

# A functional quantifier over bitvector arithmetic is decided bit by bit:
# the join of x * o1 over x is 0 exactly when o1 is 0. It used to have no
# solution.
add_repl_test(solver_cmd-fex_over_arithmetic
	"solve (fex x (x * o1:bv[4])) = 0"
	"o1 := (\\{ 0 \\}|0[^0-9])"
	FAIL_REGEX "no solution|UNKNOWN|Error" REQUIRES bv)

# solve takes a formula: a term argument is rejected instead of the whole line
# being stored as a term (`solve x` used to print `%1: solvex`), and the
# error names the term and says a formula is needed
add_repl_test(solver_cmd-term_rejected "solve x"
	"solve needs a formula, such as an equation, and `x` is a term; for example: solve x = 0"
	NO_FAIL_REGEX)
add_repl_test(solver_cmd-bv_term_rejected "solve x:bv[1]"
	"solve needs a formula, such as an equation, and `x[^`]*` is a term"
	NO_FAIL_REGEX REQUIRES bv)
add_repl_test(solver_cmd-term_with_option_rejected "solve --min x"
	"solve needs a formula, such as an equation, and `x` is a term"
	NO_FAIL_REGEX)
add_repl_test(solver_cmd-history_term_rejected "x & y. solve %1"
	"solve needs a formula, such as an equation, and `%1` is a term"
	NO_FAIL_REGEX)

# GitHub #181: --min/--max compare the solutions of every alternative, not
# only the first alternative that has one
add_repl_test(solver_cmd-issue181_min_bv
	"solve --min (x:bv[2] = {0}:bv[2] || x:bv[2] = {1}:bv[2])" "x := \\{ 0 \\}:bv\\[2\\]")
add_repl_test(solver_cmd-issue181_min_bv_reversed
	"solve --min (x:bv[2] = {1}:bv[2] || x:bv[2] = {0}:bv[2])" "x := \\{ 0 \\}:bv\\[2\\]")
add_repl_test(solver_cmd-issue181_max_bv
	"solve --max (x:bv[4] = {8}:bv[4] || x:bv[4] = {15}:bv[4])" "x := \\{ 15 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-issue181_max_bv_reversed
	"solve --max (x:bv[4] = {15}:bv[4] || x:bv[4] = {8}:bv[4])" "x := \\{ 15 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-issue181_max_tau
	"solve --max (x = 0 || x = 1)" "x := \\{ T \\}:tau")
add_repl_test(solver_cmd-issue181_min_sbf
	"solve --min (x = {a}:sbf || x = {a & b}:sbf)" "x := \\{ a b \\}:sbf")

# GitHub #148: the bounds pin x to 1 and a is fixed to another value, so x != a
# has a witness
add_repl_test(solver_cmd-qlt_neq-other_singleton
	"solve a:qlt = {2}:qlt && (ex x ({1}:qlt <= x:qlt && x:qlt <= {1}:qlt && x:qlt != a:qlt))"
	"a := \\{ 2 \\}:qlt")

# solve --<type> types what the formula leaves untyped
add_repl_test(solver_cmd-type_option-sbf "solve --sbf (x != 0)" ":sbf"
	FAIL_REGEX ":tau" NO_TRACE)
add_repl_test(solver_cmd-type_option-sbf_equation "solve --sbf (x = 0)" ":sbf"
	FAIL_REGEX ":tau" NO_TRACE)
add_repl_test(solver_cmd-type_option-bv8 "solve --bv[8] (x != 0)" ":bv\\[8\\]"
	FAIL_REGEX ":tau" NO_TRACE REQUIRES bv)
add_repl_test(solver_cmd-type_option-qlt "solve --qlt (x = y)" ":qlt"
	FAIL_REGEX ":tau" NO_TRACE REQUIRES qlt)
add_repl_test(solver_cmd-type_option-hsb "solve --hsb (x != 0)" ":hsb"
	FAIL_REGEX ":tau" NO_TRACE REQUIRES hsb)
add_repl_test(solver_cmd-type_option-with_mode "solve --min --sbf (x != 1)" ":sbf"
	FAIL_REGEX ":tau" NO_TRACE)
add_repl_test(solver_cmd-type_option-tau "solve --tau (x != 0)" ":tau" NO_TRACE)
add_repl_test(solver_cmd-type_option-agrees "solve --sbf (x:sbf != 0)" ":sbf"
	NO_TRACE)
# A type the option contradicts is named as written, with its place; a bound
# variable by the user's name, not the one it is renamed to (b1). The fail
# patterns read the message only: the browser REPL page opens with a banner
# that holds the commit, whose hash may hold b1.
add_repl_test(solver_cmd-type_option-conflict "solve --sbf (x:bv[8] != 0)"
	"solve --sbf contradicts x:bv\\[8\\] at 1:14; remove the option to keep the written type, or write x:sbf"
	NO_FAIL_REGEX NO_TRACE REQUIRES bv)
add_repl_test(solver_cmd-type_option-conflict_bound "solve --sbf (all x:tau x=0)"
	"solve --sbf contradicts x:tau at 1:18; remove the option to keep the written type, or write x:sbf"
	FAIL_REGEX "contradicts b1" NO_TRACE)
add_repl_test(solver_cmd-type_option-conflict_first_written
	"solve --sbf (all x:tau x=0) && y:tau = 0"
	"solve --sbf contradicts x:tau at 1:18" FAIL_REGEX "contradicts b1" NO_TRACE)
# the same text after unrelated commands, among them one with a bound
# variable of the same name, and in a later command of the line
add_multiline_repl_test(solver_cmd-type_option-conflict_after_other_commands
	"solve --sbf contradicts x:tau at 1:18; remove the option"
	"get charvar" "sat T" "all x:tau x=0" "solve --sbf (all x:tau x=0)"
	NO_FAIL_REGEX)
add_repl_test(solver_cmd-type_option-conflict_later_command
	"sat T. solve --sbf (all x:tau x=0)"
	"solve --sbf contradicts x:tau at 1:25" NO_FAIL_REGEX NO_TRACE)
# from a history entry the text has no annotation to name: the type is named
add_repl_test(solver_cmd-type_option-conflict_history
	"all x:tau x=0. solve --sbf %1"
	"solve --sbf contradicts the type tau the formula has" NO_FAIL_REGEX NO_TRACE)
add_raw_repl_test(solver_cmd-type_option-conflict_exit_status
	"out=$(${TAU_RUN} -b false --error-quits -e \"solve --sbf (all x:tau x=0)\" 2>&1); echo \"exit=$? $out\""
	"^exit=1 .*solve --sbf contradicts x:tau at 1:18" NO_FAIL_REGEX)

# Options that contradict each other are refused, not resolved by taking the
# first; repeating one option is harmless.
add_repl_test(solver_cmd-options-min_and_max "solve --min --max (x:sbf != 0)"
	"solve got contradictory options" NO_FAIL_REGEX NO_TRACE)
add_repl_test(solver_cmd-options-max_and_min "solve --max --min (x:sbf != 0)"
	"solve got contradictory options" NO_FAIL_REGEX NO_TRACE)
add_repl_test(solver_cmd-options-two_types "solve --sbf --tau (x = y)"
	"solve got contradictory options" NO_FAIL_REGEX NO_TRACE)
# a formula with a minimum (x != 0 over sbf has none)
add_repl_test(solver_cmd-options-repeated "solve --min --minimum (x:sbf | {a}:sbf = 1)"
	"x := " FAIL_REGEX "contradictory|no minimum" NO_TRACE)

# --min and --max answer an extreme of the whole formula: a path whose
# solutions have no extreme, or another extreme of a path, is not lost.
add_repl_test(solver_cmd-max_of_a_union_without_maximum
	"solve --max (x:sbf = 0 || x != 1)" "no maximum solution was found"
	NO_FAIL_REGEX)
add_repl_test(solver_cmd-min_of_a_union_without_minimum
	"solve --min (x:sbf = 1 || x != 0)" "no minimum solution was found"
	NO_FAIL_REGEX)

# Below { a b } the first clause has solutions ({ a b c }, and so on down), so
# there is no minimum; above { a b' } there is no maximum. No size of the
# values the solver builds leaves that undecided.
add_repl_test(solver_cmd-min_of_a_descending_chain
	"solve --min (x:sbf != 0 && x != {a}:sbf || x:sbf = {a b}:sbf)"
	"no minimum solution was found"
	FAIL_REGEX "solution: \\{")
add_repl_test(solver_cmd-max_of_an_ascending_chain
	"solve --max (x:sbf != 1 && x != {a}:sbf || x = {a b'}:sbf)"
	"no maximum solution was found"
	FAIL_REGEX "solution: \\{")
# The same in general mode: the system has solutions, also with the
# benchmarks off, which print the report only on an error.
add_repl_test(solver_cmd-general_value_built
	"solve x:sbf != 0 && x:sbf != 1 && x != {a}:sbf"
	"solution: \\{" FAIL_REGEX "Error")
add_repl_test(solver_cmd-general_value_built_benchmarks_off
	"set benchmarks off. solve x:sbf != 0 && x:sbf != 1 && x != {a}:sbf"
	"solution: \\{" FAIL_REGEX "Error")
add_repl_test(solver_cmd-max_moves_past_a_path_extreme
	"solve --max ((x:sbf = 0 && y:sbf = {a}:sbf) || (x & y = 0 && x | y = 1))"
	"solution: \\{" FAIL_REGEX "x := \\{ 0 \\}:sbf[^\r\n]*y := \\{ a \\}|y := \\{ a \\}:sbf[^\r\n]*x := \\{ 0 \\}|Error")

# Path i partitions [0,i) into x and y and puts [i-1,i) in x. To reach it
# after the first path, x must retain part of the preceding unit interval.
# The extreme search grows x one interval per round. Every maximal solution
# has z = [0,33), whatever the partition on the final path. Complementing
# all the coordinates gives the minimum case.
set(_max_paths "(x:qint = {[0,1)}:qint & y:qint' && y:qint = 0)")
set(_min_paths "(x:qint = {[0,1)}:qint' | y:qint' && y:qint = 1)")
foreach(_end RANGE 2 33)
	math(EXPR _prev "${_end} - 1")
	math(EXPR _start "${_end} - 2")
	set(_full "{[0,${_end})}:qint")
	set(_prefix "{[0,${_prev})}:qint")
	set(_unit "{[${_start},${_prev})}:qint")
	string(APPEND _max_paths " || (x:qint = ${_full} & y:qint' && y:qint <= ${_prefix} && x & ${_unit} != 0)")
	string(APPEND _min_paths " || (x:qint = ${_full}' | y:qint' && y:qint >= ${_prefix}' && x' & ${_unit} != 0)")
endforeach()
add_repl_test(solver_cmd-max_after_32_improvements
	"solve --max (z:qint = (x:qint | y:qint) && (${_max_paths}))"
	"z := \\{ \\[0, 33\\) \\}:qint" REQUIRES qint NO_TRACE)
add_repl_test(solver_cmd-min_after_32_improvements
	"solve --min (z:qint = (x:qint & y:qint) && (${_min_paths}))"
	"z := \\{ \\[-inf, 0\\) \\| \\[33, \\+inf\\) \\}:qint" REQUIRES qint NO_TRACE)

# a bitvector compares by number on every path, whatever the disjunct order
add_repl_test(solver_cmd-bv_max_over_paths_with_another_type
	"solve --max ((x:bv[4] = {1}:bv[4] && y:sbf = 0) || (x = {2}:bv[4] && y = 0))"
	"x := \\{ 2 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-bv_max_over_paths_with_another_type_swapped
	"solve --max ((x:bv[4] = {2}:bv[4] && y:sbf = 0) || (x = {1}:bv[4] && y = 0))"
	"x := \\{ 2 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-bv_min_over_paths_with_another_type
	"solve --min ((x:bv[4] = {2}:bv[4] && y:sbf = 0) || (x = {1}:bv[4] && y = 0))"
	"x := \\{ 1 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-bv_max_beyond_a_bounded_path
	"solve --max ((x:bv[4] <= {5}:bv[4] && y:sbf = 0) || (x = {8}:bv[4] && y = 0))"
	"x := \\{ 8 \\}:bv\\[4\\]")

# --min and --max on bitvector atoms give the numeric extreme, on every route
# to the bv solver.
add_repl_test(solver_cmd-bv_min_disequation "solve --min (x:bv[3] != 0)"
	"x := \\{ 1 \\}:bv\\[3\\]")
add_repl_test(solver_cmd-bv_max_below "solve --max (x:bv[3] <= {5}:bv[3])"
	"x := \\{ 5 \\}:bv\\[3\\]")
add_repl_test(solver_cmd-bv_max_product "solve --max (x:bv[3] * {2}:bv[3] = {4}:bv[3])"
	"x := \\{ 6 \\}:bv\\[3\\]")
add_repl_test(solver_cmd-bv_min_above "solve --min (x:bv[8] >= {7}:bv[8])"
	"x := \\{ 7 \\}:bv\\[8\\]")
add_repl_test(solver_cmd-bv_max_shift "solve --max ((x:bv[8] >> {1}:bv[8]) = {0}:bv[8])"
	"x := \\{ 1 \\}:bv\\[8\\]")
add_repl_test(solver_cmd-bv_max_pure_equality "solve --max ((x:bv[8] & {1}:bv[8]) = {1}:bv[8])"
	"x := \\{ 255 \\}:bv\\[8\\]")
add_repl_test(solver_cmd-bv_min_pure_equality "solve --min ((x:bv[8] | {1}:bv[8]) = {3}:bv[8])"
	"x := \\{ 2 \\}:bv\\[8\\]")
add_repl_test(solver_cmd-bv_min_over_paths "solve --min (x:bv[3] = {6}:bv[3] || x:bv[3] > y:bv[3])"
	"x := \\{ 1 \\}:bv\\[3\\]")
add_repl_test(solver_cmd-bv_max_over_paths "solve --max (x:bv[3] = {4}:bv[3] || x:bv[3] <= {6}:bv[3] && x:bv[3] != {6}:bv[3])"
	"x := \\{ 5 \\}:bv\\[3\\]")
add_repl_test(solver_cmd-bv_max_two_variables "solve --max (x:bv[4] + y:bv[4] = {3}:bv[4])"
	"x := \\{ 15 \\}:bv\\[4\\]")
add_repl_test(solver_cmd-bv_min_type_option "solve --min --bv[3] (x != 0)"
	"x := \\{ 1 \\}:bv\\[3\\]" REQUIRES bv)
add_repl_test(solver_cmd-bv_min_unsat "solve --min (x:bv[3] = {1}:bv[3] && x:bv[3] = {2}:bv[3])"
	"no solution" NO_FAIL_REGEX)

# A formula with solutions but no extreme one does not read as unsatisfiable.
add_repl_test(solver_cmd-no_minimum "solve --min (x:sbf != 0 && x <= {a}:sbf)"
	"Solutions exist, but no minimum solution was found" NO_FAIL_REGEX)
add_repl_test(solver_cmd-no_maximum "solve --max (x:sbf != 1 && {a}:sbf <= x)"
	"Solutions exist, but no maximum solution was found" NO_FAIL_REGEX)
add_repl_test(solver_cmd-sbf_min_unsat "solve --min (x:sbf = {a}:sbf && x = {a}:sbf')"
	"no solution" NO_FAIL_REGEX)

# A value of type tau strictly between 0 and 1 is a set of programs that
# tests a stream of its own, never an uninterpreted constant: a constant is
# one value of the signature, so a test of it holds of every program or of
# none, and the value would be 0 or 1.
add_repl_test(solver_cmd-tau_value_between_0_and_1_tests_a_stream
	"solve x:tau != 0 && x != 1" "x := [^<\n]*\\}:tau" FAIL_REGEX "<:split|rror")
add_repl_test(solver_cmd-tau_constant_between_0_and_1_tests_a_stream
	"solve <:c>:tau != 0 && <:c> != 1" "<:c>(:[a-z]+(\\[[0-9]+\\])?)? := [^<\n]*\\}:tau" FAIL_REGEX "<:split|rror")
add_repl_test(solver_cmd-tau_value_between_0_and_1_captures_no_name
	"solve <:split2>:tau != 0 && <:split2> != 1" "<:split2>(:[a-z]+(\\[[0-9]+\\])?)? := [^<\n]*\\}:tau" FAIL_REGEX "<:split2> = 0|rror")
# The nine cases below that pin the witness on o__split1 (from
# after_a_declared_stream to round_trip) test determinism across sessions and
# commands, which needs one fixed value. The value is fixed by rule:
# `x != 0 && x != 1` asks for a part of 1, the solver splits 1 with the
# splitter of one, tau_bad_splitter of T, which meets it with
# `{ always o__split<n>[t]:tau = 0 }:tau` for the least n such that the
# formula does not read o__split<n>; T reads no stream, so n = 1, and x is
# that split or its complement. These cases change when the splitter's
# construction or that naming rule changes, not otherwise.
#
# One Boolean algebra for tau (21 Dec 2026): the split of a value E is the
# term E & { always o__split<n>[t]:tau = 0 }:tau (for E = 1, that constant),
# and a value prints as its term, kept as written. The witness is that split
# or its complement, `{ always o__split1[t]:tau = 0 }:tau'`; the old print,
# the complement as one constant `{ F o__split1[t]:tau != 0 }:tau` (or the
# bare formula in a run), is still accepted. Each names the one stream.
# _split_value matches the whole printed value after `:= `.
set(_split_value "(\\{ F o__split1\\[t\\]:tau != 0 \\}:tau|F o__split1\\[t\\]:tau != 0|[^\n]*\\{ always o__split1\\[t\\]:tau = 0 \\}:tau'?)")
#
# The stream the value tests is of the engine's o__split family, whatever the
# session declared: after `o1:sbf := out console.` the value tests o__split1,
# not the declared o1 read as a tau stream (as e5315aa5a printed).
add_multiline_repl_test(solver_cmd-tau_value_between_0_and_1_after_a_declared_stream
	"x := ${_split_value}"
	STDIN "o1:sbf := out console.\\nsolve x:tau != 0 && x != 1\\nq\\n"
	FAIL_REGEX "o1\\[t\\]:tau|<:split|rror")
# Determinism: the witness is a function of the formula and the declared
# streams, the same in a fresh session and after other lines.
add_repl_test(solver_cmd-tau_value_between_0_and_1_fresh_session
	"solve x:tau != 0 && x != 1" "x := ${_split_value}")
# The same solve twice in one session gives the same witness: a split was
# a fresh constant from a process-wide counter (<:split2>, then <:split4>).
add_multiline_repl_test(solver_cmd-tau_value_between_0_and_1_same_twice
	"x := ${_split_value}[^~]*x := ${_split_value}"
	STDIN "solve x != 0 && x != 1\\nsolve x != 0 && x != 1\\nq\\n"
	FAIL_REGEX "<:split|rror|Assert|Abort")
add_multiline_repl_test(solver_cmd-tau_value_between_0_and_1_after_other_lines
	"x := ${_split_value}"
	STDIN "sat ex x x = 0\\nsolve <:c>:tau != 0 && <:c> != 1\\nsat {G o3[t]:tau = 0}:tau != 0\\nsolve x:tau != 0 && x != 1\\nq\\n"
	FAIL_REGEX "<:split|rror")
# Determinism (audit rank 10): the values a run builds between 0 and 1 are
# the same after zero, one and twenty earlier commands, at all five steps.
add_multiline_repl_test(run_cmd-tau_values_between_0_and_1_no_primer
	"o1\\[0\\] := ${_split_value}[\r\n]+.*o1\\[1\\] := ${_split_value}[\r\n]+.*o1\\[2\\] := ${_split_value}[\r\n]+.*o1\\[3\\] := ${_split_value}[\r\n]+.*o1\\[4\\] := ${_split_value}[\r\n]"
	STDIN "run 5 steps G (o1[t]:tau != 0 && o1[t]:tau != 1)\\nq\\n" FAIL_REGEX "<:split|rror")
add_multiline_repl_test(run_cmd-tau_values_between_0_and_1_one_primer
	"o1\\[0\\] := ${_split_value}[\r\n]+.*o1\\[1\\] := ${_split_value}[\r\n]+.*o1\\[2\\] := ${_split_value}[\r\n]+.*o1\\[3\\] := ${_split_value}[\r\n]+.*o1\\[4\\] := ${_split_value}[\r\n]"
	STDIN "solve T.\\nrun 5 steps G (o1[t]:tau != 0 && o1[t]:tau != 1)\\nq\\n" FAIL_REGEX "<:split|rror")
add_multiline_repl_test(run_cmd-tau_values_between_0_and_1_twenty_primers
	"o1\\[0\\] := ${_split_value}[\r\n]+.*o1\\[1\\] := ${_split_value}[\r\n]+.*o1\\[2\\] := ${_split_value}[\r\n]+.*o1\\[3\\] := ${_split_value}[\r\n]+.*o1\\[4\\] := ${_split_value}[\r\n]"
	STDIN "solve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nsolve T.\\nsolve x:tau != 0 && x != 1.\\nrun 5 steps G (o1[t]:tau != 0 && o1[t]:tau != 1)\\nq\\n" FAIL_REGEX "<:split|rror")


# Determinism: a stream the session registered implicitly (`sat G o1[t]...`)
# does not change the name either.
add_multiline_repl_test(solver_cmd-tau_value_between_0_and_1_after_an_implicit_stream
	"x := ${_split_value}"
	STDIN "sat G o1[t]:sbf = 0\\nsolve x:tau != 0 && x != 1\\nq\\n"
	FAIL_REGEX "<:split|rror|Assert|Abort")
# Round trip: the printed witness, entered again, is a tau value strictly
# between 0 and 1 in the same session.
add_multiline_repl_test(solver_cmd-tau_value_between_0_and_1_round_trip
	"x := ${_split_value}.*%[0-9]+: T[\r\n]"
	STDIN "o1:sbf := out console.\\nsolve x:tau != 0 && x != 1\\nsat {F o__split1[t]:tau != 0}:tau != 0 && {F o__split1[t]:tau != 0}:tau != 1\\nq\\n"
	FAIL_REGEX "%[0-9]+: F|rror|Assert|Abort|Incompatible")

# Over finite traces the clause of C = {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau
# ends at step 0, before its always part starts at step 1. Its bad split
# S = F(o__split1[t]:tau = 0 && [t = 0]) && C is a solution of both commands
# below (the control after them checks S with the stream renamed). The solver
# builds the rest of C as the conjunction C & ~S. Its always parts shared the
# start of the always part of C (step 1, implicit clause starts), so that
# conjunction was C again and the value failed its own check. Since an
# input-free intersection keeps the start of each operand (ae3fe5170), the
# value passes its own check, and the solution as a whole fails the check
# against the formula instead. A solution exists, so the answer is an
# internal error, a defect of the solver, never no solution and never
# UNKNOWN: 0fc5ba3f2 printed no solution. (Finite traces keep the old
# start: the start of every statement at step 0 does not reach these.)
# Once the solution passes the check, these cases should expect a solution.
# The conjunction C & ~S keeps the start of the always statement of ~S
# (meet_own_starts, over finite and infinite traces; these tests run finite),
# so they accept the solution as well: one the solver prints has passed its
# check.
# The expected answer is an error report, which prints red, so the fail
# pattern replaces the default one.
# Each of these decides a tau value over finite traces through the synthesis
# backend, so a build without ltlsynt (wasm) skips them.
# (The guard F(o__split<n>[t]:tau = 0 && [t = 0]) here and below is the
# split as it was built before 21 Dec 2026; the split is now
# C & { always o__split<n>[t]:tau = 0 }:tau. No expectation below pins
# its form: a strict part of C exists either way.)
add_repl_test(solver_cmd-tau_value_below_a_clause_ending_at_step_0_is_not_unsat
	"set ltl-semantics finite. solve x:tau != 0 && x < {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau"
	"(The solution the solver built does not satisfy the formula when checked|x := )"
	FAIL_REGEX "UNKNOWN|no solution[\r\n]|Assert|Abort|Segmentation" REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_value_inside_a_clause_ending_at_step_0_is_not_unsat
	"set ltl-semantics finite. solve x:tau != 0 && x & {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau' = 0 && x != {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau"
	"(The solution the solver built does not satisfy the formula when checked|x := )"
	FAIL_REGEX "UNKNOWN|no solution[\r\n]|Assert|Abort|Segmentation" REQUIRES ltlsynt)
# solve --min and --max check a candidate by solving the formula narrowed to
# the solutions beyond it. Below, that check is the first system above: C is
# no minimum and 0 no maximum, since S lies between them. While the value of
# that system failed its own check, the answer was its internal error; now
# that it passes (ae3fe5170), the answer is that solutions exist and no
# extreme was found, which is right: C and 0 are solutions, and the nonzero
# values below C have no least and no greatest one. Before that, --min
# gave C and --max gave 0 as the extreme.
add_repl_test(solver_cmd-tau_min_check_beyond_with_a_failed_value_claims_no_extreme
	"set ltl-semantics finite. solve --min (x:tau = {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau || (x != 0 && x < {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau))"
	"Solutions exist, but no minimum solution was found"
	FAIL_REGEX "UNKNOWN|x := |no solution[\r\n]|Assert|Abort|Segmentation" REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_max_check_beyond_with_a_failed_value_claims_no_extreme
	"set ltl-semantics finite. solve --max (x:tau = 0 || (x != 0 && x < {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau))"
	"Solutions exist, but no maximum solution was found"
	FAIL_REGEX "UNKNOWN|x := |no solution[\r\n]|Assert|Abort|Segmentation" REQUIRES ltlsynt)
# Control (passes before and after the fix): S, its stream renamed os1, is
# nonzero, below C and not C, so both commands above have a solution.
add_repl_test(solver_cmd-tau_value_split_of_a_clause_ending_at_step_0_control
	"set ltl-semantics finite. sat {F(os1[t]:tau = 0 && [t = 0]) && G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau != 0 && {F(os1[t]:tau = 0 && [t = 0]) && G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau & {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau' = 0 && {F(os1[t]:tau = 0 && [t = 0]) && G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau != {G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)

# Over finite traces two values split inside a clause with a lookback (the
# clause itself, and one that ends at step 0) lose the split's test of step
# 0 when they are conjoined (implicit clause starts): 8a8cfbe88 printed x
# and y with x & y not 0, which `sat` rejects on the same binary (devel gave
# UNKNOWN for the second). The solution is checked against the formula
# before it is given, so the answer is an internal error, a defect of the
# solver, and not UNKNOWN; so is a value below another below such a clause.
# The conjunctions of the split keep the starts of their always parts
# (meet_own_starts, over finite and infinite traces; these tests run finite),
# so the solution, checked, is accepted as well.
set(_sp_fail "UNKNOWN|no solution[\r\n]|Assert|Abort|Segmentation")
foreach(_case "lookback@{G o1[t-1]:sbf = 1}:tau" "ending_at_step_0@{G(o1[t-1]:sbf != o1[t]:sbf && [t = 0])}:tau")
	string(REPLACE "@" ";" _parts "${_case}")
	list(GET _parts 0 _name)
	list(GET _parts 1 _clause)
	add_repl_test(solver_cmd-tau_values_split_inside_a_clause_${_name}_are_checked
		"set ltl-semantics finite. solve x:tau != 0 && y:tau != 0 && x & y = 0 && x | y = ${_clause}"
		"(The solution the solver built does not satisfy the formula|x := [^\r\n]+[\r\n]+[^\r\n]*y := |y := [^\r\n]+[\r\n]+[^\r\n]*x := )"
		FAIL_REGEX "${_sp_fail}" REQUIRES ltlsynt)
endforeach()
# A solution exists: the tau algebra is atomless, so below the nonzero
# C = {G o1[t-1]:sbf = 1}:tau there is a nonzero x, and below x a nonzero y.
# The solver splits C into x and x into y with the guard
# F(o__split<n>[t]:tau = 0 && [t = 0]). The complement of x holds the always
# statement G(o__split1[t]:tau != 0 || [t != 0]), and the conjunction y & x'
# started it with the always part of y, at step 1, so that y was not below
# x: the Devel binary of top17f answered no solution, a wrong answer. Over
# finite traces each operand of a conjunction keeps the starts of its always
# parts (meet_own_starts, which now applies over infinite traces too), and
# the solution is found.
# Top17i still answered no solution: an empty meet of values derived from
# C kept the mark of C's read at t-1 (tau_ba::written_relative), which keeps
# its main F from folding into 0, and the solver, which tests its values for
# 0 by their form, took it for a nonzero value. It now reads such a value as
# the 0 it is (solver_reduce).
add_repl_test(solver_cmd-tau_value_below_a_value_below_a_lookback_clause_is_checked
	"set ltl-semantics finite . solve x:tau != 0 && y:tau != 0 && x < {G o1[t-1]:sbf = 1}:tau && y < x"
	"(x := [^\r\n]+[\r\n]+[^\r\n]*y := |y := [^\r\n]+[\r\n]+[^\r\n]*x := )"
	FAIL_REGEX "UNKNOWN|no solution|does not satisfy|failed its own check|rror|Assert|Abort|Segmentation"
	REQUIRES ltlsynt)
# The same over the values of a split written out, with the guard on os1
# and os2: S2 = S1 && F(os2[t]:tau = 0 && [t = 0]) is below S1, so
# S2 & S1' = 0. The always statement of the complement of S1 started at
# step 1 with that of S2, and left os1[0] free: the answer was F.
set(_s1 "{F(os1[t]:tau = 0 && [t = 0]) && G o1[t-1]:sbf = 1}:tau")
set(_s2 "{F(os1[t]:tau = 0 && [t = 0]) && F(os2[t]:tau = 0 && [t = 0]) && G o1[t-1]:sbf = 1}:tau")
add_repl_test(solver_cmd-tau_split_of_a_split_is_below_it_finite
	"set ltl-semantics finite . sat ${_s2} & ${_s1}' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# A law of the meet over finite traces: (A & B) & A' = 0, with B reading
# back. The always statement of A started with that of B at step 1, and a
# trace that ends at step 0 left A unasked: the answer was F.
add_repl_test(solver_cmd-tau_meet_below_its_operand_with_lookback_finite
	"set ltl-semantics finite . sat ({G o1[t]:sbf = 0}:tau & {G o2[t-1]:sbf = 0}:tau) & {G o1[t]:sbf = 0}:tau' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# Controls: each operand keeps its own start, so the deeper one leaves
# o2[0] free, and the meet is not empty.
add_repl_test(solver_cmd-tau_meet_keeps_deeper_start_finite
	"set ltl-semantics finite . sat ({G o1[t]:sbf = 0}:tau & {G o2[t-1]:sbf = 0}:tau & {G o2[0]:sbf = 1}:tau) != 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_split_of_a_split_is_not_its_split_finite
	"set ltl-semantics finite . sat ${_s2} != ${_s1} && ${_s2} != 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# Laws of the complement over finite traces, with x = {F o1[t] = 0},
# y = {F o2[t-1] = 0} and z = x | y. The complement of z holds the always
# statements G o1[t] != 0 and G o2[t-1] != 0, which started together at
# step 1 and left o1[0] free on a trace of one step: x | z = z gave T while
# x & z' = 0 gave F, and so did x & (x | y)' = 0. Each is now a clause of
# its own (complement_own_starts), and x ^ y is (x & y') | (x' & y).
set(_fx "{F o1[t]:sbf = 0}:tau")
set(_fy "{F o2[t-1]:sbf = 0}:tau")
set(_fz "{F o1[t]:sbf = 0 || F o2[t-1]:sbf = 0}:tau")
add_repl_test(solver_cmd-tau_join_below_its_operand_with_lookback_finite
	"set ltl-semantics finite . sat ${_fx} | ${_fz} = ${_fz}"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_complement_keeps_its_starts_finite
	"set ltl-semantics finite . sat ${_fx} & ${_fz}' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_complement_of_a_join_keeps_its_starts_finite
	"set ltl-semantics finite . sat ${_fx} & (${_fx} | ${_fy})' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_symmetric_difference_keeps_its_starts_finite
	"set ltl-semantics finite . sat (${_fx} | ${_fz}) ^ ${_fz} = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# The unit test reads the complement too: M below is every trace, since
# its last alternative, two clauses of their own, is the complement of the
# first two. Its validity read the negation with G o1[t] != 0 and
# G o2[t-1] != 0 in one always part, from step 1: M = 1 gave F.
set(_fm "{F o1[t]:sbf = 0 || F o2[t-1]:sbf = 0 || ((o1[t]:sbf != 0) W F && (o2[t-1]:sbf != 0) W F)}:tau")
add_repl_test(solver_cmd-tau_one_reads_the_complement_finite
	"set ltl-semantics finite . sat ${_fm} = 1 && ${_fm}' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# Controls: the complement of z is not empty (o1 is never 0 on a trace
# where o2 is never 0 before its last step), and it is disjoint from x.
add_repl_test(solver_cmd-tau_complement_keeps_its_starts_control_finite
	"set ltl-semantics finite . sat ${_fz}' != 0 && ${_fx} & ${_fz}' != 0"
	"%[0-9]+: F[\r\n]" FAIL_REGEX "%[0-9]+: T|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_complement_is_not_empty_finite
	"set ltl-semantics finite . sat ${_fz}' != 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# The same laws over infinite traces. The meet of {G o1[t] = 0} and
# {G o2[t-1] = 0} started both always statements at step 1 and left o1[0]
# free, so it was not below its first operand, and the complement of z
# left o1[0] free beside the always statement of o2, so it was not
# disjoint from x: both gave F. Each always statement keeps its start
# there too (meet_own_starts, complement_own_starts).
add_repl_test(solver_cmd-tau_meet_below_its_operand_with_lookback_infinite
	"sat ({G o1[t]:sbf = 0}:tau & {G o2[t-1]:sbf = 0}:tau) & {G o1[t]:sbf = 0}:tau' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_complement_keeps_its_starts_infinite
	"sat ${_fx} & ${_fz}' = 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# Controls: the meet and the complement of z are not empty.
add_repl_test(solver_cmd-tau_meet_and_complement_not_empty_control_infinite
	"sat {G o1[t]:sbf = 0}:tau & {G o2[t-1]:sbf = 0}:tau != 0 && ${_fz}' != 0"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# CONTROL: over infinite traces the split keeps its meaning (an always
# guard), and the same command has a solution, which passes the check.
add_repl_test(solver_cmd-control_tau_values_split_inside_a_lookback_clause_infinite
	"solve x:tau != 0 && y:tau != 0 && x & y = 0 && x | y = {G o1[t-1]:sbf = 1}:tau"
	"(x := [^\r\n]+[\r\n]+[^\r\n]*y := |y := [^\r\n]+[\r\n]+[^\r\n]*x := )"
	FAIL_REGEX "UNKNOWN|no solution|rror|Assert|Abort" REQUIRES ltlsynt)
# A value derived from a constant typed with a read at t-1 keeps the mark
# tau_ba::written_relative, which keeps a main F from folding into 0. The
# solver tests its values for 0 by their form, so the empty meet C & C' was
# a nonzero value to it: below C it built C itself (the solution failed
# the check), beside the split of C it built y = { F }:tau, and for x below
# both C and C' it built a solution where there is none (solver_reduce now
# reads such a value as the 0 or 1 it is). Over finite traces as well.
add_repl_test(solver_cmd-tau_value_below_a_lookback_clause_infinite
	"solve x:tau != 0 && x < {G o1[t-1]:sbf = 1}:tau"
	"x := \\(?\\{"
	FAIL_REGEX "UNKNOWN|no solution|does not satisfy|failed its own check|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_value_below_a_lookback_clause_finite
	"set ltl-semantics finite . solve x:tau != 0 && x < {G o1[t-1]:sbf = 1}:tau"
	"x := \\(?\\{"
	FAIL_REGEX "UNKNOWN|no solution|does not satisfy|failed its own check|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_value_below_a_lookback_clause_and_its_complement
	"solve x:tau != 0 && x <= {G o1[t-1]:sbf = 1}:tau && x <= {G o1[t-1]:sbf = 1}:tau'"
	"no solution"
	FAIL_REGEX "x := |UNKNOWN|does not satisfy|failed its own check|rror|Assert|Abort")

# The split stream is the least o__split<n> the formula does not read: a value
# below a constant that reads o__split1 (of type sbf) tests o__split2. Devel
# printed a fresh constant <:splitN> instead.
add_repl_test(solver_cmd-tau_value_below_a_constant_reading_o__split1_tests_o__split2
	"solve x:tau != 0 && x < {G o__split1[t]:sbf = 0}:tau"
	"x := [^\r\n]*o__split2\\[t\\]:tau"
	FAIL_REGEX "o__split1\\[t\\]:tau|o__split3|<:split|rror|Assert|Abort")

# An empty value is 0 to the solver whatever it is written as: no program
# keeps o1 at 0 and at 1, so nothing nonzero is below the meet of the two
# values, and everything but 1 is above the join of their complements. (The
# solver tested a value for 0 by its form, took the meet for a nonzero one,
# and built an answer that failed its own check.)
add_repl_test(solver_cmd-tau_value_below_an_empty_meet
	"solve x:tau != 0 && x <= {G o1[t]:sbf = 0}:tau & {G o1[t]:sbf = 1}:tau"
	"no solution" FAIL_REGEX "x := |does not satisfy|UNKNOWN|rror|Assert|Abort")
add_repl_test(solver_cmd-tau_value_below_two_values_that_do_not_meet
	"solve x:tau != 0 && x <= {G o1[t]:sbf = i1[t]:sbf}:tau && x <= {G o1[t]:sbf = 1}:tau"
	"no solution" FAIL_REGEX "x := |does not satisfy|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_value_above_two_complements_that_fill_the_type
	"solve x:tau != 1 && x >= {G o1[t]:sbf = 0}:tau' && x >= {G o1[t]:sbf = 1}:tau'"
	"no solution" FAIL_REGEX "x := |does not satisfy|UNKNOWN|rror|Assert|Abort")
# a value joined with a part of it is that value
add_repl_test(solver_cmd-tau_value_equal_to_a_join_with_a_part
	"solve x:tau = {G o1[t]:sbf = 0}:tau | ({G o1[t]:sbf = 0}:tau & {G o2[t]:sbf = 0}:tau)"
	"x := [^\n]*o1\\[t\\]:sbf = 0"
	FAIL_REGEX "no solution|does not satisfy|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)

# The value found below E is E without a split of it, an expression over
# constants: E as written, met with the complement of the split, which keeps
# o__split1 at 0 beside E. It is not merged into one constant.
add_repl_test(solver_cmd-tau_split_of_a_value_is_an_expression_over_it
	"solve x:tau != 0 && x < {G o1[t]:sbf = 0}:tau"
	"x := [^\n]*\\{ always o1\\[t\\]:sbf = 0 \\}:tau[^\n]*o__split1\\[t\\]:tau = 0"
	FAIL_REGEX "<:split|o__split2|no solution|does not satisfy|rror|Assert|Abort"
	REQUIRES ltlsynt)
# solve --min and --max over tau: x | A = 1 holds from A' on, so A' is the
# least solution, and x & A = 0 up to A', the greatest. The solver compared
# the bounds with 1 and 0 by their form, and denied the least one.
add_repl_test(solver_cmd-tau_least_value_that_fills_the_type_with_another
	"solve --min (x | {G o1[t]:sbf = 0}:tau = 1)"
	"x := \\{ always o1\\[t\\]:sbf = 0 \\}:tau'"
	FAIL_REGEX "no minimum|no solution|does not satisfy|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
add_repl_test(solver_cmd-tau_greatest_value_that_misses_another
	"solve --max (x & {G o1[t]:sbf = 0}:tau = 0)"
	"x := \\{ always o1\\[t\\]:sbf = 0 \\}:tau'"
	FAIL_REGEX "no maximum|no solution|does not satisfy|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)
# with a second unknown, x or y may be the larger, but an answer exists
add_repl_test(solver_cmd-tau_small_values_that_fill_the_type
	"solve --min (x | {G o1[t]:sbf = 0}:tau = 1 && x | y = 1)"
	"(x := [^\r\n]+[\r\n]+[^\r\n]*y := |y := [^\r\n]+[\r\n]+[^\r\n]*x := )"
	FAIL_REGEX "no minimum|no solution|does not satisfy|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)

# The meet is the set of the conjunction, so both spellings are one value,
# strictly between 0 and the value it splits.
add_repl_test(solver_cmd-tau_split_meet_is_the_conjunction
	"sat {G o1[t]:sbf = 0}:tau & {always o__split1[t]:tau = 0}:tau = {G o1[t]:sbf = 0 && always o__split1[t]:tau = 0}:tau && {G o1[t]:sbf = 0}:tau & {always o__split1[t]:tau = 0}:tau != 0 && {G o1[t]:sbf = 0}:tau & {always o__split1[t]:tau = 0}:tau != {G o1[t]:sbf = 0}:tau"
	"%[0-9]+: T[\r\n]" FAIL_REGEX "%[0-9]+: F|UNKNOWN|rror|Assert|Abort"
	REQUIRES ltlsynt)

# A function or predicate symbol that no definition applies to has no
# meaning, so solve can give neither a model nor "no solution". It gives the
# error sat gives for the same formula, in every type. (devel: bv answered
# "no solution", the Boolean algebras a model holding f(1), qlt UNKNOWN.)
add_repl_test(solver_cmd-undefined_symbol-bv
	"solve x:bv[8] < f(y:bv[8])."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-sbf
	"solve x:sbf = f(y:sbf)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-sbf_neq
	"solve x:sbf != f(y:sbf)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-qint
	"solve x:qint = f(y:qint)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-tau
	"solve x:tau = f(y:tau)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-qlt
	"solve x:qlt < f(y:qlt)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-predicate
	"solve p(x:sbf)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
add_repl_test(solver_cmd-undefined_symbol-lgrs
	"lgrs x:sbf = f(y:sbf)."
	"unresolved function or predicate symbol: no definition applies to it"
	NO_TRACE FAIL_REGEX "no solution|solution:|UNKNOWN")
# Controls: with a definition the symbol is read through it. y = 1 forces
# x = y' = 0; y = 3 forces x = 3 + 1 = 4. Each command of a line is typed
# on its own, so a definition names the type its body does not.
add_repl_test(solver_cmd-defined_symbol-sbf
	"f(y:sbf) := y'. solve x:sbf = f(y:sbf) && y = 1."
	"x := \\{ 0 \\}:sbf")
add_repl_test(solver_cmd-defined_symbol-bv
	"f(y) := y + {1}:bv[8]. solve x:bv[8] = f(y:bv[8]) && y = {3}:bv[8]."
	"x := \\{ 4 \\}:bv\\[8\\]")

# An equation in x and y without a zero (the product {a}{b}{c}{d} of its
# coefficients is not 0): eliminating x leaves an equation in y without a
# zero. Beside a disequality the system goes on to the LGRS of the
# equation, which needs a zero too.
set(_no_zero "x:sbf y:sbf {a}:sbf | x y' {b}:sbf | x' y {c}:sbf | x' y' {d}:sbf = 0")
add_repl_test(solver_cmd-equation_of_two_variables_without_zero
	"solve ${_no_zero}" "no solution" FAIL_REGEX ":= |UNKNOWN|rror")
add_repl_test(solver_cmd-equation_of_two_variables_without_zero_beside_a_disequality
	"solve ${_no_zero} && x != 0" "no solution" FAIL_REGEX ":= |UNKNOWN|rror")
add_repl_test(lgrs_cmd-equation_of_two_variables_without_zero
	"lgrs ${_no_zero}" "no solution" FAIL_REGEX ":= |UNKNOWN|rror")

# A block that reads the constant c beside a stream: c is solved first,
# and x is the block at the value of c. With --max (--min) c, which only
# the block reads, takes the greatest (least) value of its type.
set(_c_block "x:tau = {always (o2[t]:tau = <:c>:tau)}:tau")
add_repl_test(solver_cmd-parameter_read_beside_a_stream
	"solve ${_c_block}" "x := \\{ always o2\\[t\\]:tau = 0 \\}:tau"
	FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|UNKNOWN|rror" REQUIRES ltlsynt)
add_repl_test(solver_cmd-parameter_read_beside_a_stream_max
	"solve --max (${_c_block})"
	"<:c> := \\{ T \\}:tau[\r\n]+[ \t]*x := \\{ always o2\\[t\\]:tau(' = 0| = 1) \\}:tau"
	FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|no maximum|UNKNOWN|rror" REQUIRES ltlsynt)
add_repl_test(solver_cmd-parameter_read_beside_a_stream_min
	"solve --min (${_c_block})"
	"<:c> := \\{ F \\}:tau[\r\n]+[ \t]*x := \\{ always o2\\[t\\]:tau = 0 \\}:tau"
	FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|no minimum|UNKNOWN|rror" REQUIRES ltlsynt)
# A comparison of free captures holds for some values of them, so the
# formula above with `$a = $b` beside it has the same solutions.
add_repl_test(solver_cmd-parameter_read_beside_a_stream_and_a_capture_equation
	"solve ${_c_block} && \\$a = \\$b" "x := \\{ always o2\\[t\\]:tau'? = 0 \\}:tau"
	FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|UNKNOWN|rror" REQUIRES ltlsynt)
# Two qlt constants that only a block reads: neither is asked for, and each
# takes the zero of the order.
add_repl_test(solver_cmd-two_point_parameters_read_beside_streams
	"solve (x:tau = {always (o2[t]:qlt = <:c>:qlt || o3[t]:qlt = <:d>:qlt)}:tau)"
	"<:c>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*<:d>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*x := \\{ always \\(o2\\[t\\]:qlt = \\{ 0 \\}:qlt \\|\\| o3\\[t\\]:qlt = \\{ 0 \\}:qlt\\) \\}:tau"
	FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "does not satisfy|no solution|UNKNOWN|rror" REQUIRES ltlsynt)
# A qlt constant read in a guard of a block, beside a variable of another
# type: the extreme of c is solved first, then b at that value. The formula
# as written leaves two notes on the block that reads c beside a stream.
foreach(_case
	"max@@b:sbf = 0@@<:c>:qlt <= {5}:qlt@@5@@0"
	"min@@b:sbf = 1@@<:c>:qlt >= {-5}:qlt@@-5@@1")
	string(REPLACE "@@" ";" _p "${_case}")
	list(GET _p 0 _m)
	list(GET _p 1 _b)
	list(GET _p 2 _bound)
	list(GET _p 3 _cv)
	list(GET _p 4 _bv)
	add_repl_test(solver_cmd-point_parameter_guard_beside_another_type_${_m}
		"solve --${_m} (${_b} && {always (o1[t]:sbf = 0 || <:c>:qlt <= {1}:qlt)}:tau != 0 && ${_bound})"
		"<:c>:qlt := \\{ ${_cv} \\}:qlt[\r\n]+[ \t]*b := \\{ ${_bv} \\}:sbf"
		FLAGS --benchmarks=false NO_TRACE
		FAIL_REGEX "not supported.*not supported.*not supported|no greatest|no least|no solution|UNKNOWN|rror"
		REQUIRES ltlsynt)
endforeach()

# --max over two types, path by path. A path whose bitvector part has no
# solution (z + z is even) is dropped, and z, which the other path does not
# read, takes the greatest value of its type.
add_repl_test(solver_cmd-product_path_with_a_part_without_solution
	"solve --max ((z:bv[8] + z = {1}:bv[8] && b:sbf = 0) || (x:bv[8] = {3}:bv[8] && b = 1))"
	"solution: \\{[\r\n]+[ \t]*x := \\{ 3 \\}:bv\\[8\\][\r\n]+[ \t]*z := \\{ 255 \\}:bv\\[8\\][\r\n]+[ \t]*b := \\{ 1 \\}:sbf[\r\n]+\\}"
	FLAGS --benchmarks=false NO_TRACE FAIL_REGEX "no greatest|no solution|UNKNOWN|rror")
add_repl_test(solver_cmd-product_every_path_without_solution
	"solve --max ((z:bv[8] + z = {1}:bv[8] && b:sbf = 0) || (y:bv[8] + y = {3}:bv[8] && b = 1))"
	"no solution" FLAGS --benchmarks=false NO_TRACE FAIL_REGEX ":= |no greatest|UNKNOWN|rror")
# The first path is one the bitvector solver cannot read (the capture is
# compared with two widths); its readable atoms show that it holds nothing
# beyond the candidate of the second path.
add_repl_test(solver_cmd-product_unread_path_below_the_candidate
	"solve --max ((x:bv[4] > {13}:bv[4] && x < \\$a && \\$a != {0}:bv[8] && b:sbf = 0) || (x:bv[4] = {15}:bv[4] && b = 1))"
	"solution: \\{[\r\n]+[ \t]*x := \\{ 15 \\}:bv\\[4\\][\r\n]+[ \t]*b := \\{ 1 \\}:sbf[\r\n]+\\}"
	FLAGS --benchmarks=false NO_TRACE FAIL_REGEX "no greatest|no solution|UNKNOWN|rror")
# y, a point asked for, is not on the first path, where nothing bounds it.
add_repl_test(solver_cmd-product_asked_point_off_a_path
	"solve --max ((x:qlt = {1}:qlt || y:qlt = {2}:qlt) && b:sbf = 0)"
	"no greatest solution: nothing bounds the variable" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX ":= |UNKNOWN|no solution[\r\n]")

# Each step excludes the value of the step before and its complement, so no
# value tried first fits from step 1 on and the fresh-value ledger is asked.
# The statement starts at step 0, where the guard leaves o1[0] free: any
# value is right there. Each step after it takes a fresh value of the ledger
# (o1[0] := 0, o1[1] := x1', o1[2] := x1' | x2 today).
set(_fresh "G ([t > 0] -> (o1[t]:sbf != 0 && o1[t]:sbf != 1 && o1[t] != o1[t-1] && o1[t] != o1[t-1]'))")
add_repl_test(run_cmd-fresh_value_excluding_the_last_and_its_complement
	"run 3 steps ${_fresh}"
	"o1\\[0\\] := [^\r\n]+[\r\n].*o1\\[1\\] := [^\r\n]*x1[^\r\n]*[\r\n].*o1\\[2\\] := [^\r\n]*x2[^\r\n]*[\r\n]"
	FLAGS --benchmarks=false NO_TRACE)
# The sbf part of a maximum over sbf and qlt only gave up looking for its
# greatest solution, as it does alone: no proof that there is none, so the
# answer says that none was found, not that there is none.
add_repl_test(solver_cmd-mixed_extreme_keeps_a_give_up
	"solve --max (x:sbf < y:sbf && y < {a}:sbf && z:qlt = {0}:qlt)"
	"no maximum solution was found" FLAGS --benchmarks=false NO_TRACE
	FAIL_REGEX "there is no greatest" REQUIRES sbf qlt)
