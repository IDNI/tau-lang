#
# Paths of the solver and of the satisfiability and type checks that the
# other command suites do not take: the value a minimum or maximum solve gives
# a variable that only an assignment mentions, a qlt assignment, the bitvector
# route that reads `var = constant` off before handing the rest to the theory,
# a reverse implication read by the warm-up pinning of `sat` and `valid`, a
# cast that lends its width
# to a constant which does not fit it. Also the flag search giving up past its
# step limit, a DNF whose paths merge twice, construction hooks of the
# negated order operators, the warning on a prefix operator over a
# connective, onf over disjunctions and arithmetic, and fixpoint calls met
# twice or defined with several offset counts.
#

include(add_repl_test)
include(tau_repl_pack)

# `x = y` becomes the assignment x := y; y occurs nowhere else, so a minimum
# solve sets it to 0 and a maximum solve to 1, and x follows.
add_repl_test(solver_paths-min_assignment_sets_free_var_to_zero
	"solve --min (x = y)" "x := \\{ F \\}:tau"
	NO_TRACE FAIL_REGEX "\\{ T \\}|Error|no solution")
add_repl_test(solver_paths-max_assignment_sets_free_var_to_one
	"solve --max (x = y)" "x := \\{ T \\}:tau"
	NO_TRACE FAIL_REGEX "\\{ F \\}|Error|no solution")

# A qlt variable is a point: the free side of a qlt assignment takes the
# order's zero.
add_repl_test(solver_paths-qlt_assignment_takes_the_zero_point
	"solve (x:qlt = y:qlt)" "y := \\{ 0 \\}:qlt"
	NO_TRACE FAIL_REGEX "\\{ 1 \\}:qlt|Error|no solution" REQUIRES qlt)
# A chain of qlt assignments, read in either direction: each variable takes
# the value the chain ends in.
foreach(_chain
	"forward@@x:qlt = y:qlt && y = z:qlt && z = {1}:qlt"
	"backward@@z:qlt = {1}:qlt && y:qlt = z && x:qlt = y")
	string(REPLACE "@@" ";" _p "${_chain}")
	list(GET _p 0 _n)
	list(GET _p 1 _f)
	add_repl_test(solver_paths-qlt_assignment_chain_${_n}
		"solve ${_f}"
		"solution: \\{[\r\n]+[ \t]*x := \\{ 1 \\}:qlt[\r\n]+[ \t]*z := \\{ 1 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]+\\}"
		NO_TRACE FAIL_REGEX "Error|no solution")
endforeach()
# Elimination removes the binder of a disequality beside several bounds on
# both sides (every existential over points is eliminated by test points):
# y lies above a and e, below b and f, and differs from c, which values of
# the free variables allow, so solve gives a solution, with no value for the
# bound y and no refusal of a clause it cannot read.
add_repl_test(solver_paths-binder_between_bounds_is_eliminated
	"solve ex y:qlt (a:qlt <= y && e:qlt <= y && y <= b:qlt && y <= f:qlt && y != c:qlt)"
	"solution: \\{"
	NO_TRACE FAIL_REGEX "non-equation term|no solution|Error|y := " REQUIRES qlt)

# x = 3 is read off first; y + 3 = 5 goes to the theory solver, which keeps
# the read-off value beside its own. 2y = 1 has no solution modulo 16.
add_repl_test(solver_paths-bv_read_off_kept_beside_theory_solution
	"solve (x:bv[4] = {3}:bv[4] && y:bv[4] + x:bv[4] = {5}:bv[4])"
	"y := \\{ 2 \\}:bv\\[4\\]" NO_TRACE REQUIRES bv)
add_repl_test(solver_paths-bv_read_off_kept_beside_theory_solution_x
	"solve (x:bv[4] = {3}:bv[4] && y:bv[4] + x:bv[4] = {5}:bv[4])"
	"x := \\{ 3 \\}:bv\\[4\\]" NO_TRACE REQUIRES bv)
add_repl_test(solver_paths-bv_read_off_with_unsolvable_theory_part
	"solve (x:bv[4] = {3}:bv[4] && y:bv[4] + y:bv[4] = {1}:bv[4])"
	"no solution" NO_TRACE FAIL_REGEX "Error|:= " REQUIRES bv)

# Conjuncts that share no variable are solved apart: the alternatives of
# one do not multiply those of another. With sixteen independent ranges
# beside an equation with no solution (z + z is even), the whole formula
# has 2^16 paths, every one of them without a solution.
set(_ranges "")
foreach(_i RANGE 1 16)
	string(APPEND _ranges " && (x${_i}:bv[8] < {3}:bv[8] || x${_i} > {6}:bv[8])")
endforeach()
add_repl_test(solver_paths-independent_ranges_beside_no_solution
	"solve z:bv[8] + z = {1}:bv[8]${_ranges}" "no solution"
	NO_TRACE FAIL_REGEX ":= |Error|UNKNOWN" TIMEOUT 60 REQUIRES bv)
add_repl_test(solver_paths-independent_ranges_beside_a_solution
	"solve z:bv[8] + z = {2}:bv[8]${_ranges}" "z := \\{ (1|129) \\}:bv\\[8\\]"
	NO_TRACE FAIL_REGEX "no solution|Error|UNKNOWN" TIMEOUT 60 REQUIRES bv)
# A group with no solution answers for the whole formula (x has values, and
# y has no value at all).
add_repl_test(solver_paths-independent_group_with_no_solution
	"solve x:sbf != 0 && x != 1 && x != {a}:sbf && y:sbf = {a}:sbf && y = {b}:sbf"
	"[Nn]o solution" NO_TRACE FAIL_REGEX ":= |rror|UNKNOWN")

# A formula the bitvector solver cannot read (here a free capture, which
# type inference leaves untyped, compared with values of two widths) says
# nothing about its solutions, so the answer is an error, never no
# solution.
add_repl_test(solver_paths-bv_untranslated_is_no_proof_of_no_solution
	"solve (x:bv[4] > {13}:bv[4] && x < \\$a && \\$a != {0}:bv[8])"
	"the bitvector solver cannot read this formula"
	NO_TRACE FAIL_REGEX "no solution[\r\n]|:= " REQUIRES bv)
# Another path with a solution still answers.
add_repl_test(solver_paths-bv_untranslated_path_beside_a_solution
	"solve ((x:bv[4] > {13}:bv[4] && x < \\$a && \\$a != {0}:bv[8]) || x:bv[4] = {1}:bv[4])"
	"x := \\{ 1 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "no solution|Error" REQUIRES bv)
# The atoms the solver reads already have no model together: dropping an
# atom only adds models, so the path has none.
add_repl_test(solver_paths-bv_untranslated_atom_beside_a_contradiction
	"solve (x:bv[4] > {13}:bv[4] && x < \\$a && \\$a != {0}:bv[8] && x < {5}:bv[4])"
	"no solution" NO_TRACE FAIL_REGEX "rror|:= " REQUIRES bv)
# In --max, the candidate x = 15 of the other path is certified: the path
# the solver cannot read has no solution beyond it, as its readable atoms
# already show.
add_repl_test(solver_paths-bv_untranslated_path_below_the_maximum
	"solve --max ((x:bv[4] > {13}:bv[4] && x < \\$a && \\$a != {0}:bv[8]) || x:bv[4] = {15}:bv[4])"
	"x := \\{ 15 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "rror|no solution|no maximum" REQUIRES bv)
# A solution beyond the candidate may lie on the unread path (x = 11 is
# less than 12), so no minimum is certified.
add_repl_test(solver_paths-bv_untranslated_path_may_hold_the_minimum
	"solve --min ((x:bv[4] > {10}:bv[4] && x < \\$a && \\$a != {0}:bv[8]) || x:bv[4] = {12}:bv[4])"
	"the bitvector solver cannot read this formula" NO_TRACE FAIL_REGEX ":= " REQUIRES bv)
# A free capture has one value throughout the formula. Only x and y
# belong to the answer. With y = 1 the shared value cannot be 1.
add_repl_test(solver_paths-capture_excludes_value
	"solve x:sbf = \\$a && y:sbf != \\$a && y = 1"
	"y := \\{ 1 \\}:sbf"
	NO_TRACE FAIL_REGEX "\\$a := |x := \\{ 1 \\}|no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_shared_constant
	"solve x:sbf = \\$a && \\$a = {a}:sbf"
	"x := \\{ a \\}:sbf" NO_TRACE FAIL_REGEX "\\$a := |no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_untyped_zero
	"solve x:sbf = \\$a && \\$a = 0"
	"x := \\{ 0 \\}:sbf" NO_TRACE FAIL_REGEX "\\$a := |no solution|rror|UNKNOWN" REQUIRES sbf)
# The first equality gets its type from the last one, through $b.
add_repl_test(solver_paths-capture_zero_through_chain
	"solve --min (\\$a = 0 && \\$a = \\$b && x:sbf = \\$b)"
	"x := \\{ 0 \\}:sbf" NO_TRACE FAIL_REGEX "\\$[ab] := |no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_explicit_zero_type
	"solve x:sbf = \\$a && \\$a = 0:tau"
	"free capture is compared with values of two types" NO_TRACE
	FAIL_REGEX ":= |no solution" REQUIRES sbf)
# The occurrence bound by ex may choose zero independently of the
# capture outside its scope.
add_repl_test(solver_paths-capture_shadowed_by_quantifier
	"solve (ex \\$a (\\$a = 0:sbf)) && x:sbf = \\$a && \\$a = {a}:sbf"
	"x := \\{ a \\}:sbf" NO_TRACE FAIL_REGEX "\\$a := |no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_linked_by_equality
	"solve --max (x:sbf = \\$a && \\$a = \\$b && \\$b = {a}:sbf)"
	"x := \\{ a \\}:sbf" NO_TRACE FAIL_REGEX "\\$[ab] := |no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_under_complement
	"solve x:sbf = \\$a' && \\$a = {a}:sbf"
	"x := \\{ a' \\}:sbf" NO_TRACE FAIL_REGEX "\\$a := |no solution|rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_impossible
	"solve x:sbf = \\$a && \\$a = {a}:sbf && x != {a}:sbf"
	"no solution" NO_TRACE FAIL_REGEX ":= |rror|UNKNOWN" REQUIRES sbf)
add_repl_test(solver_paths-capture_inconsistent_types
	"solve x:sbf = \\$a && \\$a = {2}:bv[4]"
	"free capture is compared with values of two types" NO_TRACE
	FAIL_REGEX ":= |no solution" REQUIRES sbf bv)

# A free capture that bitvector comparisons read as a side is a value of
# their type that a solution may choose, and the answer does not give it.
add_repl_test(solver_paths-bv_capture_is_a_value_of_its_comparison
	"solve (x:bv[4] > {13}:bv[4] && x < \\$a)"
	"x := \\{ 14 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "rror|no solution" REQUIRES bv)
add_repl_test(solver_paths-bv_capture_on_the_path_of_the_maximum
	"solve --max ((x:bv[4] > {13}:bv[4] && x < \\$a) || x:bv[4] = {3}:bv[4])"
	"x := \\{ 14 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "rror|no solution|no maximum" REQUIRES bv)
add_repl_test(solver_paths-bv_capture_leaves_no_solution
	"solve (x:bv[4] < \\$a && {3}:bv[4] > \\$a && x > {5}:bv[4])"
	"no solution" NO_TRACE FAIL_REGEX "rror|:= " REQUIRES bv)
# x = 11 with $a = 12 lies below the candidate 12 of the other path.
add_repl_test(solver_paths-bv_capture_below_the_minimum_candidate
	"solve --min ((x:bv[4] > {10}:bv[4] && x < \\$a) || x:bv[4] = {12}:bv[4])"
	"x := \\{ 11 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "rror|no solution|no minimum|x := \\{ 12 \\}" REQUIRES bv)
# 8 is greater than 7 as an unsigned value. In the subset order on
# bits the two values are incomparable. A capture on the left must
# use the same order as a capture on the right.
add_repl_test(solver_paths-bv_order_capture_greater
	"solve (x:bv[4] = {8}:bv[4] && x = \\$a && \\$a > {7}:bv[4])"
	"x := \\{ 8 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "no solution|rror|UNKNOWN" REQUIRES bv)
add_repl_test(solver_paths-bv_order_capture_less
	"solve (x:bv[4] = {6}:bv[4] && x < \\$a && \\$a < {8}:bv[4])"
	"x := \\{ 6 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "no solution|rror|UNKNOWN" REQUIRES bv)
add_repl_test(solver_paths-bv_order_capture_reversed
	"solve (x:bv[4] = {6}:bv[4] && x < \\$a && {8}:bv[4] > \\$a)"
	"x := \\{ 6 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "no solution|rror|UNKNOWN" REQUIRES bv)
add_repl_test(solver_paths-bv_order_capture_no_intermediate_value
	"solve (x:bv[4] = {6}:bv[4] && x < \\$a && \\$a < {7}:bv[4])"
	"no solution" NO_TRACE FAIL_REGEX ":= |rror|UNKNOWN|cannot read" REQUIRES bv)
# 1 < 2, so its negation must fail even though bit 0 is not set in 2.
add_repl_test(solver_paths-bv_order_capture_negated
	"solve (x:bv[3] = {1}:bv[3] && x = \\$a && \\$a !< {2}:bv[3])"
	"no solution" NO_TRACE FAIL_REGEX ":= |rror|UNKNOWN|cannot read" REQUIRES bv)
add_repl_test(solver_paths-bv_order_capture_maximum
	"solve --max (x:bv[4] < \\$a && \\$a <= {8}:bv[4])"
	"x := \\{ 7 \\}:bv\\[4\\]" NO_TRACE FAIL_REGEX "no solution|rror|UNKNOWN" REQUIRES bv)

# A free capture read inside a term (here an operand of an addition) is no
# side of a comparison: it stays a capture, which the bitvector solver does
# not read, and the answer says so rather than no solution.
add_repl_test(solver_paths-bv_capture_inside_a_term_stays_a_capture
	"solve x:bv[4] + \\$a = {3}:bv[4]"
	"the bitvector solver cannot read this formula"
	NO_TRACE FAIL_REGEX "no solution[\r\n]|:= " REQUIRES bv)
# A solution with a value of type tau is checked against the formula before
# it is given, also when a bound capture puts a quantifier in the formula.
# Over finite traces the values split inside a clause with a lookback
# failed that check (as without the capture); over infinite traces they
# pass it. Over finite traces the complements and meets of constants now
# keep the start of each always statement (complement_own_starts,
# meet_own_starts), so a solution, which has passed the check, is
# accepted as well.
add_repl_test(solver_paths-bv_capture_beside_tau_values_is_checked
	"set ltl-semantics finite. solve x:tau != 0 && y:tau != 0 && x & y = 0 && x | y = {G o1[t-1]:sbf = 1}:tau && z:bv[4] < \\$a"
	"(The solution the solver built does not satisfy the formula|z := \\{ [0-9]+ \\}:bv\\[4\\])"
	NO_TRACE FAIL_REGEX "UNKNOWN|no solution[\r\n]|Assert|Abort|Segmentation"
	REQUIRES bv ltlsynt)
add_repl_test(solver_paths-bv_capture_beside_tau_values_control
	"solve x:tau != 0 && y:tau != 0 && x & y = 0 && x | y = {G o1[t-1]:sbf = 1}:tau && z:bv[4] < \\$a"
	"z := \\{ [0-9]+ \\}:bv\\[4\\]"
	NO_TRACE FAIL_REGEX "UNKNOWN|does not satisfy|no solution|rror"
	REQUIRES bv ltlsynt)
# `A <- B` reads A positively and B negatively, as `B -> A` does.
add_repl_test(solver_paths-sat_reverse_implication
	"sat (always o1[t+1] = o1[t]) <- (always o1[t] = 0)" ": T" NO_TRACE)
add_repl_test(solver_paths-valid_reverse_implication
	"valid (always o1[t] = 0) <- (always (o1[t+1] = 0 && o1[t] = 0))" ": T" NO_TRACE)
add_repl_test(solver_paths-valid_reverse_implication_fails
	"valid (always o1[t] = 1) <- (always o1[t] = 0)" ": F" NO_TRACE)
add_repl_test(solver_paths-sat_negated_reverse_implication
	"sat !((always o1[t] = 0) <- (always o1[t+1] = 1))" ": T" NO_TRACE)


# A cast to bv[8] lends its width to the `:bv` constant under it; 999 does
# not fit in 8 bits.
add_repl_test(solver_paths-cast_lent_width_rejects_constant
	"n ((bv[8]) { 999 }:bv) = y:bv[8]"
	"the value does not fit in the width \\(width=8\\)" NO_TRACE
	FAIL_REGEX "%[0-9]+: " REQUIRES bv)

# `--min` before an unparenthesized equation reads as two semantic negations
# of `m & i & n & x`: solve says so and names the parenthesized form
add_repl_test(solver_paths-min_option_without_parentheses
	"solve --min x = y" "put the formula in parentheses to pass an option: solve --min \\(x = y\\)" NO_TRACE
	FAIL_REGEX "temporal quantifier|solution: ")
add_repl_test(solver_paths-min_option_with_parentheses
	"solve --min (x = y)" "solution: \\{" NO_TRACE)
# beside a conjunction the two negations sit on its first operand
add_repl_test(solver_paths-type_option_without_parentheses_beside_a_conjunction
	"solve --qlt x < y && y < z" "put the formula in parentheses to pass an option" NO_TRACE
	FAIL_REGEX "temporal quantifier|solution: " REQUIRES qlt)

# a constant the cast's type cannot read is named as written, with that type
add_repl_test(solver_paths-cast_constant_parse_error_names_the_type
	"n ((bv[8]) { zz }:bv) = y:bv[8]"
	"Unable to parse \\{ zz \\} as a constant of type bv\\[8\\]" NO_TRACE
	FAIL_REGEX ":untyped|valid: ")

# The flag search takes the steps it needs: the counter reaches 10 at step
# 10, for a spec and for a temporal Tau constant.
add_repl_test(solver_paths-flag_search_takes_the_steps_it_needs
	"sat (always ([t > 0] -> o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4])) && o1[0]:bv[4] = {0}:bv[4] && (sometimes o1[t]:bv[4] = {10}:bv[4])"
	"%1: T" NO_TRACE FAIL_REGEX "Error|gave up|%[0-9]+: F" REQUIRES bv)
add_repl_test(solver_paths-tau_constant_flag_search_takes_the_steps_it_needs
	"n {(always o1[t]:bv[4] = o1[t-1]:bv[4] + {1}:bv[4]) && o1[0]:bv[4] = {0}:bv[4] && (sometimes o1[t]:bv[4] = {10}:bv[4])}:tau = 0"
	"%1: F" NO_TRACE FAIL_REGEX "Error|gave up|%[0-9]+: T" REQUIRES bv)

# Three clauses whose paths merge twice in a row reduce to z = 0.
add_repl_test(solver_paths-dnf_paths_merge_twice
	"dnf (x = 0 && z = 0) || (x != 0 && y = 0 && z = 0) || (x != 0 && y != 0 && z = 0)"
	"%1[^\r\n]*: z = 0[\r\n]" NO_TRACE)

# The construction hooks: `x !> x` is T, `0 !<= x` is F, and over the tau
# algebra `!<` and `!>` unfold into an inequality or an equality.
add_repl_test(solver_paths-hook_not_greater_than_itself
	"n x !> x" "%1[^\r\n]*: T[\r\n]" NO_TRACE)
add_repl_test(solver_paths-hook_zero_not_below
	"n 0 !<= x" "%1[^\r\n]*: F[\r\n]" NO_TRACE)
add_repl_test(solver_paths-hook_not_less_unfolds
	"n x !< y" "%1[^\r\n]*: ([^\r\n]* != 0 \\|\\| x = y|x = y \\|\\| [^\r\n]* != 0)[\r\n]" NO_TRACE)
add_repl_test(solver_paths-hook_not_greater_unfolds
	"n x !> y" "%1[^\r\n]*: ([^\r\n]* != 0 \\|\\| y = x|y = x \\|\\| [^\r\n]* != 0)[\r\n]" NO_TRACE)
add_repl_test(solver_paths-hook_complement_inequality
	"n x' != x. n x != x'" "%1[^\r\n]*: T[\r\n].*%1[^\r\n]*: T[\r\n]" NO_TRACE)

# A prefix G binds tighter than <-, <-> and ^^, and the printer spells
# each connective as the grammar does
add_repl_test(solver_paths-prefix_binds_tighter_than_reverse_implication
	"always (o1[t] = 0) <- sometimes (o1[t] = 1)"
	": always o1\\[t\\] = 0 <- F o1\\[t\\] = 1" NO_TRACE)
add_repl_test(solver_paths-prefix_binds_tighter_than_equivalence
	"always (o1[t] = 0) <-> sometimes (o1[t] = 1)"
	": [^\r\n]* <-> [^\r\n]*" FAIL_REGEX ": always \\(" NO_TRACE)
add_repl_test(solver_paths-prefix_binds_tighter_than_xor
	"always (o1[t] = 0) ^^ sometimes (o1[t] = 1)"
	": [^\r\n]* \\^\\^ [^\r\n]*" FAIL_REGEX ": always \\(" NO_TRACE)
# `->` groups to the right, so a left `->` operand keeps its parentheses
add_repl_test(solver_paths-print_left_implication_operand
	"(o1[t] = 0 -> o2[t] = 0) -> o3[t] = 0"
	": \\(o1\\[t\\] = 0 -> o2\\[t\\] = 0\\) -> o3" NO_TRACE)

# A fixpoint call met twice is calculated once; of two definitions of one
# name the call takes the one with fewer offsets.
add_repl_test(solver_paths-fixpoint_call_met_twice
	"f[0](x) := x = 0. f[n](x) := f[n-1](x). n f(y) && (z = 0 || f(y))"
	"%1[^\r\n]*: y = 0[\r\n]" NO_TRACE)
# valid compares the answer with y = 1, so any spelling of it passes.
add_repl_test(solver_paths-fixpoint_call_takes_fewer_offsets
	"g[n, m](x) := x = 0. g[n](x) := x = 1. n g(y). valid all y (%1 <-> y = 1)"
	"%2[^\r\n]*: T[\r\n]" NO_TRACE)

# onf takes each disjunct of a disjunction on its own, and leaves an
# arithmetic atom as it is.
add_repl_test(solver_paths-onf_each_disjunct
	"onf x (x y = 0 || x z != 0)"
	"%1[^\r\n]*: [^\r\n]* \\|\\| [^\r\n]*[\r\n]" NO_TRACE)
add_repl_test(solver_paths-onf_keeps_arithmetic_atom
	"onf x (x:bv[4] + y:bv[4] = {1}:bv[4])"
	"%1[^\r\n]*: x\\+y = \\{ 1 \\}:bv\\[4\\][\r\n]" NO_TRACE REQUIRES bv)

# A specification cannot read a stream before step 0; an update can, as the
# step before its revision.
add_repl_test(solver_paths-negative_fixed_position_refused
	"sat o1[-1]:bv[1] = 1"
	"the stream position o1\\[-1\\]:bv\\[1\\] is before step 0" NO_TRACE NO_FAIL_REGEX)
# A bare bv numeral other than 0 and 1 gets the typed spelling as its hint.
add_repl_test(solver_paths-bare_bv_numeral_hint
	"sat o1[t]:bv[8] = 255"
	"hint: a bitvector constant other than 0 and 1 is written with its type: \\{ 255 \\}:bv\\[8\\]"
	NO_TRACE NO_FAIL_REGEX)
# An unclosed bracket and a trailing operator are named; the '.' is optional
# at the end of a command and is not what is missing.
add_repl_test(solver_paths-unclosed_bracket_hint
	"sat (o1[t]:bv[1] = 1"
	"hint: the '\\(' at 1:5 is not closed"
	FAIL_REGEX "spec terminator" NO_TRACE)
add_repl_test(solver_paths-trailing_operator_hint
	"sat o1[t]:bv[1] = 1 &&"
	"hint: the input ends with '&&', which needs an operand after it"
	FAIL_REGEX "spec terminator" NO_TRACE)
# The '>' that closes an uninterpreted constant is not a dangling operator,
# and the ':' inside one is not a type annotation: the error is the second
# '=', and the hint must not name another cause.
add_repl_test(solver_paths-uconst_end_is_no_trailing_operator
	"sat G o1[t] = = <:c>"
	"Syntax Error: Unexpected '='"
	FAIL_REGEX "needs an operand|unknown type annotation" NO_TRACE)
add_repl_test(solver_paths-uconst_colon_is_no_type_annotation
	"sat G o1[t] = = <a:b> && T"
	"Syntax Error: Unexpected '='"
	FAIL_REGEX "needs an operand|unknown type annotation" NO_TRACE)
# A type the session or the line itself declares is a valid annotation; one
# nobody declared keeps its hint.
add_repl_test(solver_paths-declared_type_is_no_unknown_annotation
	"type Byte = bv[8]. sat G o1[t]:Byte = = 1"
	"Syntax Error: Unexpected '='"
	FAIL_REGEX "unknown type annotation" NO_TRACE)
add_repl_test(solver_paths-undeclared_type_annotation_hint
	"sat G o1[t]:Byte = = 1"
	"hint: unknown type annotation ':Byte'"
	NO_TRACE NO_FAIL_REGEX)
# The '.' is optional, so a parse error elsewhere gets no hint that it is
# missing.
add_repl_test(solver_paths-no_terminator_hint
	"sat o1[t] = = 0" "Syntax Error: Unexpected '='"
	FAIL_REGEX "spec terminator" NO_TRACE)
# The hint reads the input as the grammar does: the `#` inside a constant is
# its text, not a comment, so the brace is closed and the missing operand of
# && is the cause.
add_repl_test(solver_paths-hint_hash_in_a_constant_is_text
	"sat o1[t]:bv[4] = {#x1}:bv[4] &&"
	"hint: the input ends with '&&', which needs an operand after it"
	FAIL_REGEX "is not closed|closes no" NO_TRACE REQUIRES bv)
# The whole operator is named.
add_repl_test(solver_paths-hint_names_the_whole_operator
	"sat o1[t]:bv[1] = 0 <-"
	"hint: the input ends with '<-'"
	FAIL_REGEX "ends with '-'" NO_TRACE)
# The parser stopped at the second `=`: the hint is about that place, not
# about the operator in the comment at the end of the line.
add_repl_test(solver_paths-hint_where_the_parser_stopped
	"sat o1[t]:bv[1] == 0 # &&"
	"Unexpected '=' at 1:18[^\n]*[\r\n]+hint: equality is written with one `=`, as in `x = 1`"
	FAIL_REGEX "hint: [^\n]*'&&'" NO_TRACE)
# An operand missing inside the line: the hint names what is expected and
# where.
add_repl_test(solver_paths-hint_term_expected_inside
	"(x=)"
	"hint: a term is expected after '=' at 1:4"
	FAIL_REGEX "terminator|ends with" NO_TRACE)
add_repl_test(solver_paths-hint_formula_expected_inside
	"sat (o1[t] = 0 && )"
	"hint: a formula is expected after '&&' at 1:19"
	FAIL_REGEX "terminator|closes no" NO_TRACE)
# A bracket opened before the place where the parser stopped is not named
# as unclosed: the parser did not stop for it.
add_repl_test(solver_paths-hint_no_unclosed_bracket_away_from_the_end
	"sat (o1[t] = = 0"
	"hint: a term is expected after '=' at 1:14"
	FAIL_REGEX "is not closed" NO_TRACE)

# A call at a negative index of a recurrence relation is refused, in the main
# formula as in a definition's head: unfolding it would never end.
add_repl_test(solver_paths-negative_recurrence_index_in_a_call
	"f[0](x) := x. f[n](x) := f[n-1](x)'. normalize f[-1](y) = 0"
	"Index in recurrence relation is negative \\(value=f\\[-1\\]\\(y\\)\\)"
	NO_TRACE NO_FAIL_REGEX TIMEOUT 120)
add_repl_test(solver_paths-negative_recurrence_index_in_a_predicate_call
	"p[0](x) := x = 0. p[n](x) := p[n-1](x'). normalize p[-1](y)"
	"Index in recurrence relation is negative \\(value=p\\[-1\\]\\(y\\)\\)"
	NO_TRACE NO_FAIL_REGEX TIMEOUT 120)
# The rule p[n] matches the call at n = -1 and its body p[n-1] would read
# p[-2]: the shift below index zero is no match at that call, as 0 - 1
# is, and the call is left for the semantic check. The Devel
# build asserted in the shift hook on the negative integer and aborted,
# under sat as under normalize, for a function as for a predicate.
add_repl_test(solver_paths-negative_recurrence_index_in_a_predicate_call_sat
	"p[0](x) := x = 0. p[n](x) := p[n-1](x'). sat p[-1](y)"
	"Index in recurrence relation is negative \\(value=p\\[-1\\]\\(y\\)\\)"
	NO_TRACE NO_FAIL_REGEX TIMEOUT 120)
add_repl_test(solver_paths-negative_recurrence_index_in_a_call_sat
	"f[0](x) := x. f[n](x) := f[n-1](x)'. sat f[-1](y) = 0"
	"Index in recurrence relation is negative \\(value=f\\[-1\\]\\(y\\)\\)"
	NO_TRACE NO_FAIL_REGEX TIMEOUT 120)

# A free variable in a cast operand is one element with its occurrences
# outside the cast: one variable, one type. Truth tables by enumeration over
# x in {0, 1}.
# (bv[1]) x:bv[1] = 0 && x = 1: F, F.
add_repl_test(cast_operand_shares_scope-sat
	"sat (bv[1])<:x>:bv[1]=0 && <:x>=1"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(cast_operand_shares_scope-solve
	"solve (bv[1])x:bv[1]=0 && x=1" "no solution"
	FAIL_REGEX ":= ")
# with || the formula is valid: T, T
add_repl_test(cast_operand_shares_scope-valid
	"valid (bv[1])<:x>:bv[1]=0 || <:x>=1"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# the annotation after the cast types the operand too, in both orders: T, F
add_repl_test(cast_operand_shares_scope-annotation_after
	"sat (bv[1])<:x>=0 && <:x>:bv[1]=0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# (control: devel gives the same)
add_repl_test(cast_operand_shares_scope-annotation_before
	"sat <:x>:bv[1]=0 && (bv[1])<:x>=0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# a 0 in an operand takes the type of the operand: products 0, 0
add_repl_test(cast_operand_shares_scope-constant_in_operand
	"valid (bv[2])(<:x>:bv[1]*0)=0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# two types for one free variable is a type error
add_repl_test(cast_operand_shares_scope-two_widths
	"sat (bv[2])x:bv[1]=0 && x:bv[2]=1" "Incompatible type information"
	FAIL_REGEX ": [TF]")
# A stream in a cast operand is the same stream outside: o1 is one bit,
# always 0 and always 1 at once is impossible.
add_repl_test(cast_operand_shares_scope-stream_sat
	"sat G((bv[1])o1[t]:bv[1]=0 && o1[t]=1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(cast_operand_shares_scope-stream_realizable
	"realizable G((bv[1])o1[t]:bv[1]=0 && o1[t]=1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# The width an atom gives x outside the cast reaches the operand:
# truth table T, F.
add_repl_test(cast_operand_shares_scope-inferred_width
	"sat (bv[1])<:x>=0 && <:x>=0:bv[1]"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# A fex binder of the same name is another variable: the free x keeps its
# width and the bound x its own type (devel: T). x = 0 holds for x = 0, and
# fex x x is 1. The cast widens x, so it stays in the formula: inference
# types a free variable and a fex binder of one name together, which a
# cast to the operand's own type, once folded, would show.
add_repl_test(cast_operand_shares_scope-fex_binder_of_the_name
	"sat ex x ((bv[2])x:bv[1]=0 && (fex x:sbf x)!=0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# A name is one symbol by lexical binding. An uninterpreted constant is one
# symbol everywhere: c is one bit, 0 and 1 at once (devel: T).
add_repl_test(cast_operand_shares_scope-constant
	"sat (bv[1])<:c>:bv[1]=0 && <:c>=1"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(cast_operand_shares_scope-constant_annotated_after
	"sat <:c>=1 && (bv[1])<:c>:bv[1]=0"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# A bound variable: its annotation outside the cast types the operand
# (devel: x untyped). Truth table T, F.
add_repl_test(cast_operand_shares_scope-bound
	"sat ex x ((bv[1])x=0 && x:bv[1]=0)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# (control: devel gives the same)
add_repl_test(cast_operand_shares_scope-bound_contradiction
	"sat ex x ((bv[1])x:bv[1]=0 && x=1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# A variable of a definition: its annotation in the body types the operand.
add_repl_test(cast_operand_shares_scope-definition
	"p(y) := (bv[1])y:bv[1]=0 && y=1. sat p(<:z>:bv[1])"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# two types for one bound variable is a type error too
add_repl_test(cast_operand_shares_scope-bound_two_widths
	"sat ex x ((bv[2])x:bv[1]=0 && x:bv[2]=1)" "Incompatible type information"
	FAIL_REGEX "%1:")

# The same with a cast to the variable's own type, at a wider width: x is one
# byte, and x = 0 && x != 0 has no model (devel: T, and normalize printed
# x != 0 && x = 0 with two different x).
add_repl_test(cast_operand_shares_scope-same_type_sat
	"sat (bv[8]) <:x>:bv[8] = 0 && <:x> != 0"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
add_repl_test(cast_operand_shares_scope-same_type_solve
	"solve (bv[8]) x:bv[8] = 0 && x != 0" "no solution"
	FAIL_REGEX ":= ")
# with || every byte satisfies it: T
add_repl_test(cast_operand_shares_scope-same_type_valid
	"valid (bv[8]) <:x>:bv[8] = 0 || <:x> != 0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# A variable that ex or all binds elsewhere is another variable: the free x
# is one bit and 0, and ex x:sbf x = 1 holds on its own (renamed: T).
add_repl_test(cast_operand_shares_scope-logical_binder_of_the_name
	"sat ex x ((bv[1]) x = 0 && x:bv[1] = 0 && (ex x:sbf x = 1))"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# Two members of one name are two variables: x.a = 0 and x.b = 1 is a model.
add_repl_test(cast_operand_shares_scope-two_members
	"sat ((bv[2])<:x>.a:bv[1]=0 && <:x>.b:sbf=1)"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# one member inside and outside the cast is one variable: 0 and 1 at once
# is impossible (control)
add_repl_test(cast_operand_shares_scope-one_member
	"sat ((bv[2])<:x>.a:bv[1]=0 && <:x>.a=1)"
	"%1: F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")
# A cast inside an operand gives its neighbouring 0 its type: anything times
# 0 is 0.
add_repl_test(cast_operand_shares_scope-nested_cast_constant
	"valid (bv[4])(((bv[2])<:x>:bv[1])*0)=0"
	"%1: T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%2:")

# An equation inside the scope of a quantifier holds only for the values of
# its bound variable. z * z = 4 has four roots in bv[4], so no x equals all
# of them and nothing solves the formula; reading `x = z` off as the
# assignment x := z captured z and answered x := 15.
add_repl_test(solver_paths-bound_variable_not_read_as_assignment
	"solve all z:bv[4] (x:bv[4] = z || z * z != {4}:bv[4])"
	"no solution"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|:=" NO_TRACE REQUIRES bv)
# control: with x fixed outside the scope the assignment is still read off,
# and the universal holds for every z.
add_repl_test(solver_paths-bound_variable_not_read_as_assignment-control
	"solve x:bv[4] = {2}:bv[4] && all z:bv[4] (z * z != {4}:bv[4] || x * x = z * z)"
	"x := \\{ 2 \\}:bv\\[4\\]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no solution" NO_TRACE REQUIRES bv)

# No program sets its input, so `{i1[0]:bv[1] = 1}:tau` is 0, and nothing in
# its form says so. An equation is solvable when what is left without a
# variable is 0, which is decided and not read off the form. The solution is 0
# in either form.
add_repl_test(solver_paths-tau_value_that_is_zero_leaves_a_solution
	"solve x | {i1[0]:bv[1] = 1}:tau = 0"
	"x := \\{ (F|always i1\\[0\\]:bv\\[1\\] = 1) \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no solution" NO_TRACE REQUIRES bv)
# control: some program sets its output to 0
add_repl_test(solver_paths-tau_value_that_is_not_zero_leaves_none
	"solve x | {o1[0]:bv[1] = 0}:tau = 0"
	"no solution"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|:=" NO_TRACE REQUIRES bv)
# With x the first constant, which is 0, the inequality has no variable left
# and is false: x is 1.
add_repl_test(solver_paths-inequality_left_without_a_variable
	"solve (x = {i1[0]:bv[1] = 1}:tau || x = 1) && x & {o1[0]:bv[1] = 0}:tau != 0"
	"x := \\{ T \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|x := \\{ always|does not satisfy" NO_TRACE REQUIRES bv)
add_repl_test(solver_paths-inequality_left_without_a_variable-differs
	"solve (x = {i1[0]:bv[1] = 1}:tau || x = 1) && x & {o1[0]:bv[1] = 0}:tau != x"
	"x := \\{ T \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|x := \\{ always|does not satisfy" NO_TRACE REQUIRES bv)
# control: with x the first constant the inequality holds
add_repl_test(solver_paths-inequality_left_without_a_variable-holds
	"solve (x = {o2[0]:bv[1] = 1}:tau || x = 0) && x & {o1[0]:bv[1] = 0}:tau != 0"
	"x := \\{ always o2\\[0\\]:bv\\[1\\] = 1 \\}:tau"
	NO_TRACE REQUIRES bv)
# The same under a quantifier that binds nothing of it: the left side of the
# equivalence is true at the first constant and the right side false.
add_repl_test(solver_paths-solution_under_a_quantifier
	"solve ex z:tau (x = {i1[0]:bv[1] = 1}:tau <-> x & {i1[0]:bv[1] = o1[0]:bv[1]}:tau != x)"
	"x := \\{ always i1\\[0\\]:bv\\[1\\] = o1\\[0\\]:bv\\[1\\] \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|i1\\[0\\]:bv\\[1\\] = 1 \\}|does not satisfy" NO_TRACE REQUIRES bv)
# The solution is checked in a formula with a quantifier too. A variable
# bound in it is not the solved one of the same name.
add_repl_test(solver_paths-solution_checked_beside_a_binder_of_its_name
	"solve (ex x:tau x = 1) && x = {o1[0]:bv[1] = 0}:tau"
	"x := \\{ always o1\\[0\\]:bv\\[1\\] = 0 \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|does not satisfy" NO_TRACE REQUIRES bv)
add_repl_test(solver_paths-solution_checked_beside_a_functional_binder_of_its_name
	"solve (fex x:tau (x & y)) = {o1[0]:bv[1] = 0}:tau && x = 0:tau"
	"x := \\{ F \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|does not satisfy" NO_TRACE REQUIRES bv)
# A quantifier over numbers that stays undecided refutes no solution.
add_repl_test(solver_paths-solution_checked_beside_arithmetic
	"solve x = {o1[0]:bv[1] = 0}:tau && (ex z:bv[8] z * z = y:bv[8] && y != 0)"
	"x := \\{ always o1\\[0\\]:bv\\[1\\] = 0 \\}:tau"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|does not satisfy" NO_TRACE REQUIRES bv)
# lgrs too: this constant is 0, since no program sets its input, so x = 0 is
# the solution, and there was none.
add_repl_test(solver_paths-lgrs_over_a_constant_that_is_zero
	"lgrs x | {i1[0]:bv[1] = 1}:tau = 0" "solution: \\{[^}]*x := "
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no solution" NO_TRACE REQUIRES bv)
add_repl_test(solver_paths-control-lgrs_over_a_constant_that_is_not_zero
	"lgrs x | {o1[0]:bv[1] = 1}:tau = 0" "no solution"
	FAIL_REGEX "x := " NO_TRACE REQUIRES bv)

