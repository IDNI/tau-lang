#
# BA constant syntaxes through the REPL surface (BA1-30)
#

include(add_repl_test)

# qlt: satisfiability verdicts; a qlt value is one rational, so an interval
# is refused with a hint to qint
add_repl_test(ba_qlt-sat_neq "sat ex x x : qlt != {0}:qlt" ": T")
add_repl_test(ba_qlt-unsat "sat ex x (x : qlt = {0}:qlt && x : qlt != {0}:qlt)" ": F")
add_repl_test(ba_qlt-interval_is_refused "n {(0, 1)}:qlt = x:qlt"
	"A qlt constant holds one rational. Use qint for sets" FAIL_REGEX "%[0-9]+:" NO_TRACE)

# qint
add_repl_test(ba_qint-sat "sat ex x (x : qint != {0}:qint)" ": T")
# GitHub #186: endpoints are exact rationals, so 1/3 and its 16-digit
# decimal rounding are distinct.
add_repl_test(ba_qint-exact_endpoints_differ
	"normalize {[0,1/3)}:qint = {[0,0.3333333333333333)}:qint" ": F")
add_repl_test(ba_qint-exact_gap_is_nonempty
	"normalize ({[0,1/3)}:qint & {[0.3333333333333333,1)}:qint) = 0" ": F")
add_repl_test(ba_qint-exact_witness
	"normalize ex x:qint ((x = {[0,1/3)}:qint) && (x != {[0,0.3333333333333333)}:qint))" ": T")
add_repl_test(ba_qint-exact_print "n {[0,1/3)}:qint x = 0" "\\[0, 1/3\\)")

# An endpoint prints as text that reads back, and a literal is refused only
# when its value does not fit.
add_repl_test(ba_qint-tiny_endpoint_prints_its_fraction
	"n { [0, 3/4611686018427387904) }:qint" "\\[0, 3/4611686018427387904\\)")
add_repl_test(ba_qint-long_decimal_reads_back
	"n { [0, 0.00000000000000088817841970012523233890533447265625) }:qint"
	"\\[0, 0.00000000000000088817841970012523233890533447265625\\)")
add_repl_test(ba_qint-trailing_zeros_fit
	"n { [0, 1.0000000000000000000000000000000000000000) }:qint" "\\[0, 1\\)")
# The witness needs an endpoint past 64 bits, which qint holds exactly: solve
# finds it.
add_repl_test(ba_qint-solve_past_64_bit_endpoints
	"solve x:qint != 0 && (x & {[0, 1/9223372036854775807)}:qint') = 0 && x != {[0, 1/9223372036854775807)}:qint"
	"x := \\{ \\[1/18446744073709551614, 1/9223372036854775807\\) \\}:qint"
	FAIL_REGEX "no solution|UNKNOWN|rror")

# A union, top and bot are sets, not points: refused.
add_repl_test(ba_qlt-union_is_refused "n { 0 | (1, 2) }:qlt = x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-top_is_refused "n { top }:qlt = x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-bot_is_refused "n { bot }:qlt = x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)

# `all` over a bound by another variable: the interval of the constants is
# full and says nothing.
add_repl_test(ba_qlt-all_above_a_variable "n all y:qlt x:qlt < y" ": F")
add_repl_test(ba_qlt-all_equal_to_a_variable "n all y:qlt (y:qlt = x:qlt)" ": F")
add_repl_test(ba_qlt-all_other_than_a_variable "n all y:qlt (y:qlt != x:qlt)" ": F")
add_repl_test(ba_qlt-all_sat_over_a_stream "sat G (all y:qlt (y:qlt = o1[t]:qlt))" ": F")
add_repl_test(ba_qlt-all_of_the_order_law "n all y:qlt (x:qlt < y || y <= x:qlt)" ": T")
add_repl_test(ba_qlt-all_keeps_a_free_conjunct
	"n all y:qlt (x:qlt < {0}:qlt)" "x < \\{ 0 \\}:qlt")
# (the read back is guarded, as every statement starts at step 0)
add_repl_test(ba_qlt-data_game_capped_keeps_its_verdict
	"realizable F([t > 0] && i1[t-1]:qlt < i1[t]:qlt)" ": F"
	ENV TAU_TEST_DATA_GAME_MAX_NODES=8 REQUIRES ltlsynt)

# A comparison over names stays open unless it has one truth for every value
# of the names, and it stays a comparison of the points. A named point is the
# constant of its name, so it is spelled with the name (`<:c>:qlt`).
add_repl_test(ba_qlt-names_may_coincide "n {c}:qlt = {d}:qlt"
	"<:[cd]>:qlt = <:[cd]>:qlt" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(ba_qlt-names_may_differ "n {c}:qlt != {d}:qlt"
	"<:[cd]>:qlt != <:[cd]>:qlt" FAIL_REGEX "%[0-9]+: [TF]" NO_TRACE)
add_repl_test(ba_qlt-names_keep_a_law "n {c}:qlt < {d}:qlt || {d}:qlt <= {c}:qlt" ": T")

# qlt is no Boolean algebra: &, |, ', ^ and juxtaposition are type errors,
# also where a hook would erase them (x & x).
add_repl_test(ba_qlt-xor_is_refused "n {c}:qlt ^ {d}:qlt"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-complement_is_refused "n x:qlt' = {c}:qlt"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-meet_with_itself_is_refused "n x:qlt & x = {0}:qlt"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-juxtaposition_is_refused "n x:qlt y = {0}:qlt"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-join_is_refused "n (x:qlt | {1}:qlt) <= {0}:qlt"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
# A bare 0 or 1 in a qlt term is the rational, the value of {0}:qlt and
# {1}:qlt (it was the empty set and all of Q before, so `x:qlt != 0` was
# always true).
add_repl_test(ba_qlt-bare_zero_is_the_rational "sat ex x (x:qlt = 0 && x = {0}:qlt)" ": T")
add_repl_test(ba_qlt-bare_zero_is_no_other_rational "sat ex x (x:qlt = 0 && x != {0}:qlt)" ": F")
add_repl_test(ba_qlt-bare_ends_are_ordered "valid 0:qlt < 1:qlt" ": T")
add_repl_test(ba_qlt-bare_one_is_the_rational "valid {1}:qlt = 1:qlt" ": T")
add_repl_test(ba_qlt-neq_zero_is_satisfiable "sat ex x x:qlt != 0" ": T")
add_repl_test(ba_qlt-neq_zero_has_a_nonzero_witness "solve x:qlt != 0"
	"x := \\{ [^0 ][^}]* \\}:qlt" FAIL_REGEX "x := \\{ 0 \\}:qlt|Error")
add_repl_test(ba_qlt-zero_and_not_zero "sat ex x (x:qlt = 0 && x:qlt != 0)" ": F")
add_repl_test(ba_qlt-neq_zero_stays_a_comparison "n x:qlt != 0"
	"%[0-9]+: x != \\{ 0 \\}:qlt" FAIL_REGEX "%[0-9]+: [TF]|Error" NO_TRACE)
add_repl_test(ba_qlt-braced_zero_is_the_rational "n x:qlt != {0}:qlt && x = {0}:qlt"
	": F")

# The wrong answers of the set-valued qlt (devel a67e8080a), each now refused
# or answered for points.
add_repl_test(ba_qlt-was_wrong-empty_open_interval_of_a_name "n {(c,c)}:qlt != x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-reversed_ray_of_a_name "n {(c,-inf)}:qlt != x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-complement_below_itself "n x:qlt' <= x'"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-qelim_of_a_join "qelim ex x ((x:qlt | {1}:qlt) <= {0}:qlt)"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-qelim_of_a_complement "qelim ex x:qlt (x' !<= x)"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-top_leads_a_bad_union "n {top | 1/0}:qlt = x:qlt"
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-was_wrong-lgrs_of_points "lgrs x:qlt = y"
	"lgrs solves equations of a Boolean algebra, and the type :qlt is not one"
	NO_TRACE FAIL_REGEX "x\\|y")
add_repl_test(ba_qlt-was_wrong-binder_of_sets "qelim ex y ex w all z (y:qlt & (z:qlt | w:qlt) != {0}:qlt)"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-lgrs_of_named_points "lgrs {c}:qlt = {d}:qlt"
	"lgrs solves equations of a Boolean algebra, and the type :qlt is not one"
	NO_TRACE FAIL_REGEX "solution")
add_repl_test(ba_qlt-fex_is_refused "n fex x:qlt x"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
add_repl_test(ba_qlt-fall_is_refused "n fall x:qlt x"
	"The type :qlt is not a Boolean algebra" FAIL_REGEX "%[0-9]+:" NO_TRACE)
# (Control since round 4: 54291fffe refuses it too; the fail pattern was
# widened then to any stored result.)
add_repl_test(ba_qlt-subst_builds_no_set "subst x:sbf' [x:sbf / {2}:qlt]"
	"Substitution rejected|The type :qlt is not a Boolean algebra|Incompatible type"
	NO_TRACE FAIL_REGEX "%[0-9]+:|\\(-inf|Assertion|Segmentation")
add_repl_test(ba_qlt-onf_keeps_a_point_equation "onf x:qlt (x:qlt = {2}:qlt)"
	"%[0-9]+: \\{ 2 \\}:qlt <= x && x <= \\{ 2 \\}:qlt[\r\n]" NO_TRACE)
add_repl_test(ba_qlt-onf_keeps_a_point_disequation "onf x:qlt (x:qlt != {2}:qlt)"
	"%[0-9]+: x < \\{ 2 \\}:qlt \\|\\| \\{ 2 \\}:qlt < x[\r\n]" NO_TRACE)
add_repl_test(ba_qlt-binder_of_points "qelim ex y ex w all z (y:qlt = z:qlt || y = w:qlt)"
	"%[0-9]+: T" NO_TRACE)
add_repl_test(ba_qlt-qelim_gives_comparisons "qelim ex x:qlt (x > y:qlt && x < {c}:qlt)"
	"%[0-9]+: y < <:c>:qlt" FAIL_REGEX "inf|Error" NO_TRACE)
add_repl_test(ba_qlt-qelim_gives_comparisons_of_two_runs
	"qelim ex x:qlt ((x = y:qlt || x > {3}:qlt) && (y < {1}:qlt || y > {2}:qlt))"
	"%[0-9]+: .*y < \\{ 1 \\}:qlt" FAIL_REGEX "inf|Error" NO_TRACE)

# Interval syntax is for qint, also for an interval of one point; the
# refusal says how to write the point (`valid {[2,2]}:qlt = {2}:qlt` was T on
# devel). lgrs refuses an equation of points and names solve.
add_repl_test(ba_qlt-one_point_interval_names_the_point "valid {[2,2]}:qlt = {2}:qlt"
	"write the point as \\{2\\}:qlt" NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")
add_repl_test(ba_qlt-one_point_interval_of_a_name "n {[c,c]}:qlt = x:qlt"
	"write the point as \\{c\\}:qlt" NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")
add_repl_test(ba_qlt-lgrs_of_points_names_solve "lgrs x:qlt = y"
	"Use solve to find points that satisfy an equation of points" NO_TRACE
	FAIL_REGEX "x\\|y|Assertion")

# solve --min / --max of one qlt variable: a closed bound is the extreme, an
# open bound or none gives no extreme though solutions exist (devel answered
# a witness for both, e.g. -3 for the minimum of x < -2, 2 for the least
# point of x >= 7/4). With several variables the extreme is lexicographic,
# the variables in the order of their first appearance (see below).
foreach(_c
	"min@@({7/4}:qlt <= x:qlt)@@x := \\{ 7/4 \\}:qlt[\r\n]"
	"max@@(x:qlt = {7/4}:qlt || x = {-5/3}:qlt)@@x := \\{ 7/4 \\}:qlt[\r\n]"
	"max@@({0}:qlt < x:qlt && x <= {1/2}:qlt)@@x := \\{ 1/2 \\}:qlt[\r\n]"
	"min@@({-5/2}:qlt <= x:qlt && x <= {-1/2}:qlt)@@x := \\{ -5/2 \\}:qlt[\r\n]"
	"min@@({9223372036854775807}:qlt <= x:qlt)@@x := \\{ 9223372036854775807 \\}:qlt[\r\n]"
	"min@@(x:qlt < {-2}:qlt)@@Solutions exist, but there is no least solution"
	"max@@(x:qlt < {-2}:qlt)@@Solutions exist, but there is no greatest solution"
	"min@@(x:qlt < {0}:qlt || x = {2}:qlt)@@Solutions exist, but there is no least solution"
	"min@@({1/3}:qlt < x:qlt && x < {2/3}:qlt)@@Solutions exist, but there is no least solution"
	"min@@(x:qlt < {0}:qlt && x > {1}:qlt)@@no solution"
	"min@@({0}:qlt <= x:qlt && x <= y:qlt && y <= {1}:qlt)@@x := \\{ 0 \\}:qlt[\r\n]+[ \t]*y := \\{ 0 \\}:qlt[\r\n]"
	"max@@({0}:qlt <= x:qlt && x <= y:qlt && y <= {1}:qlt)@@x := \\{ 1 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]"
	"min@@({0}:qlt <= x:qlt && x < y:qlt && y <= {1}:qlt)@@Solutions exist, but there is no least solution"
	"max@@((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || (x = {1}:qlt && y = {0}:qlt))@@x := \\{ 1 \\}:qlt[\r\n]+[ \t]*y := \\{ 0 \\}:qlt[\r\n]")
	string(REPLACE "@@" ";" _p "${_c}")
	list(GET _p 0 _m)
	list(GET _p 1 _f)
	list(GET _p 2 _rx)
	string(MD5 _h "${_m}${_f}")
	string(SUBSTRING "${_h}" 0 6 _h)
	if(_rx MATCHES "^x :=")
		set(_fail "Error|Assertion|UNKNOWN|no solution|exist")
	else()
		set(_fail "x :=|Assertion")
	endif()
	add_repl_test(ba_qlt-solve_${_m}_${_h} "solve --${_m} ${_f}" "${_rx}"
		NO_TRACE FAIL_REGEX "${_fail}")
endforeach()

# Round 5. --min and --max answer for the variables the user wrote. A qlt
# variable that simplification removes (`x <= x`, or a quantifier that makes
# its atom true) is bounded by nothing: no extreme, though solutions exist.
# Each of the first five printed the empty solution `solution: { }`, or the
# other variable alone.
set(_qlt_unbounded "there is no least solution: nothing bounds the variable")
add_repl_test(ba_qlt-solve_min_of_a_variable_nothing_bounds
	"solve --min (x:qlt <= x)" "Solutions exist, but there is no least solution: nothing bounds the variable"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_max_of_a_variable_a_quantifier_frees
	"solve --max (ex y:qlt (x:qlt < y))" "Solutions exist, but there is no greatest solution: nothing bounds the variable"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_nothing_bounds_one_of_two
	"solve --min (x:qlt <= x && y:qlt = {0}:qlt)" "${_qlt_unbounded}"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_nothing_bounds_typed_by_the_option
	"solve --min --qlt (x <= x)" "${_qlt_unbounded}"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_nothing_bounds_beside_another_type
	"solve --min (x:qlt <= x && b:sbf = 0)" "no least solution: nothing bounds the variable"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
# The same through a history entry: the entry is the formula as stored, and
# the variable that its folded form has lost is still asked for. Each printed
# a solution without x (`solution: { y := { 0 }:qlt }`, `solution: { }`).
add_repl_test(ba_qlt-solve_min_of_a_stored_variable_nothing_bounds
	"x:qlt <= x && y:qlt = {0}:qlt. solve --min %1"
	"Solutions exist, but there is no least solution: nothing bounds the variable"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_max_of_a_stored_variable_alone_nothing_bounds
	"x:qlt <= x. solve --max %1"
	"Solutions exist, but there is no greatest solution: nothing bounds the variable"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
# Control (the tip before says the same): without a solution there is none
# to be extreme.
add_repl_test(ba_qlt-control-solve_min_nothing_bounds_no_solution
	"solve --min (x:qlt <= x && y:qlt = {0}:qlt && y = {1}:qlt)" "no solution[\r\n]"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN|exist")
# A formula with a qlt variable and a variable of another type went to the
# witness solver, which gave any model as the extreme: (1, 0) for the first,
# which has no minimum, and 1 and -1 for the bounds 0 of the next two. One
# conjunction with a closed bound attains its extreme in both coordinates.
add_repl_test(ba_qlt-solve_min_mixed_types_open_bound
	"solve --min (x:qlt > 0 && b:sbf = 0)"
	"Solutions exist, but there is no least solution"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_mixed_types_closed_bound
	"solve --min (x:qlt >= {0}:qlt && b:sbf = 0)" "x := \\{ 0 \\}:qlt[\r\n]"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|exist")
add_repl_test(ba_qlt-solve_max_mixed_types_closed_bound
	"solve --max (x:qlt <= {0}:qlt && b:sbf = 0)" "x := \\{ 0 \\}:qlt[\r\n]"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|exist")
# Control (the tip before prints it too): the value of the other type stays.
add_repl_test(ba_qlt-control-solve_min_mixed_types_keeps_the_other_value
	"solve --min (x:qlt >= {0}:qlt && b:sbf = 0)" "b := \\{ 0 \\}:sbf[\r\n]"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|exist")
# An open branch can have its bound attained on another branch.
add_repl_test(ba_qlt-product_least
	"solve --min ((x:qlt > {1}:qlt && b:sbf != 0) || (x = {1}:qlt && b = 0))"
	"(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*b := \\{ 0 \\}:sbf|b := \\{ 0 \\}:sbf[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)"
	FLAGS --benchmarks false NO_TRACE)
add_repl_test(ba_qlt-product_greatest
	"solve --max ((x:qlt <= {0}:qlt && b:sbf = 0) || (x = {1}:qlt && b = 1))"
	"(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*b := \\{ 1 \\}:sbf|b := \\{ 1 \\}:sbf[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)"
	FLAGS --benchmarks false NO_TRACE)
# The coordinate extrema occur on different branches.
add_repl_test(ba_qlt-product_no_least
	"solve --min ((x:qlt = {0}:qlt && b:sbf = 1) || (x = {1}:qlt && b = 0))"
	"no least solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
add_repl_test(ba_qlt-product_no_greatest
	"solve --max ((x:qlt = {0}:qlt && b:sbf = 1) || (x = {1}:qlt && b = 0))"
	"no greatest solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
# The presence of another type requires both point coordinates to be least,
# even when the other coordinate folds away.
add_repl_test(ba_qlt-product_two_points_and_a_free_variable
	"solve --min (((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || (x = {1}:qlt && y = {0}:qlt)) && b = b)"
	"no least solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
add_repl_test(ba_qlt-product_omitted_point_on_one_path
	"solve --max (b:sbf = 1 || (x:qlt = {0}:qlt && b = 0))"
	"no greatest solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
add_repl_test(ba_bv-product_without_point_type
	"solve --max ((x:bv[3] = {1}:bv[3] && b:sbf = 1) || (x = {7}:bv[3] && b = 0))"
	"no greatest solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
add_repl_test(ba_bv-product_all_coordinates_folded
	"solve --max (b:bv[4] = b && c:sbf = c)"
	"(b := \\{ 15 \\}:bv\\[4\\][\r\n]+[ \t]*c := \\{ 1 \\}:sbf|c := \\{ 1 \\}:sbf[\r\n]+[ \t]*b := \\{ 15 \\}:bv\\[4\\])"
	FLAGS --benchmarks false NO_TRACE)
# A free capture is no coordinate of the answer and has no type of its
# own: beside x alone the formula is of one type, and x = 15 is the top.
add_repl_test(ba_bv-product_free_capture_is_no_coordinate
	"solve --max ((x:bv[4] > {13}:bv[4] && x < \\$a) || x:bv[4] = {15}:bv[4])"
	"x := \\{ 15 \\}:bv\\[4\\]" FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX "rror|relates variables|no solution|UNKNOWN" REQUIRES bv)
# A free capture compared with a qlt value and with a bitvector has no one
# type: the refusal says so, and names the capture.
add_repl_test(ba_qlt-product_capture_of_two_types_is_named
	"solve --max (x:qlt <= \\$a && y:bv[4] < \\$a && b:sbf = 0)"
	"free capture is compared with values of two types[^\r\n]*\\$a" FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX ":= |no solution|UNKNOWN" REQUIRES bv qlt)
# A cast relates two widths of bitvectors: their atoms are solved together,
# and the tuple follows the product order. The solutions are (v, v) for
# v <= 15, and (15, 15) is the greatest.
add_repl_test(ba_bv-product_cast_relates_two_widths
	"solve --max ((bv[8]) x:bv[4] = y:bv[8])"
	"(x := \\{ 15 \\}:bv\\[4\\][\r\n]+[ \t]*y := \\{ 15 \\}:bv\\[8\\]|y := \\{ 15 \\}:bv\\[8\\][\r\n]+[ \t]*x := \\{ 15 \\}:bv\\[4\\])"
	FLAGS --benchmarks false NO_TRACE FAIL_REGEX "rror|relates variables|UNKNOWN|no solution" REQUIRES bv)
add_repl_test(ba_bv-product_cast_beside_another_type
	"solve --max (((bv[8]) x:bv[4] = y:bv[8]) && b:sbf = 0)"
	"(x := \\{ 15 \\}:bv\\[4\\][\r\n]+[ \t]*y := \\{ 15 \\}:bv\\[8\\]|y := \\{ 15 \\}:bv\\[8\\][\r\n]+[ \t]*x := \\{ 15 \\}:bv\\[4\\])"
	FLAGS --benchmarks false NO_TRACE FAIL_REGEX "rror|relates variables|UNKNOWN|no solution|b := \\{ 1 \\}" REQUIRES bv)
# With (3, 200) beside them, no solution is greatest in both widths.
add_repl_test(ba_bv-product_cast_no_greatest
	"solve --max (((bv[8]) x:bv[4] = y:bv[8]) || (x:bv[4] = {3}:bv[4] && y:bv[8] = {200}:bv[8]))"
	"no greatest solution" FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX "rror|relates variables|UNKNOWN|:=|no solution[\r\n]" REQUIRES bv)
# The second pair has both the larger number and the superset.
add_repl_test(ba_qlt-product_number_and_set
	"solve --max ((x:qlt = {2}:qlt && y:qint = {[0,1)}:qint) || (x = {5}:qlt && y = {[0,2)}:qint))"
	"(x := \\{ 5 \\}:qlt[\r\n]+[ \t]*y := \\{ \\[0, 2\\) \\}:qint|y := \\{ \\[0, 2\\) \\}:qint[\r\n]+[ \t]*x := \\{ 5 \\}:qlt)"
	FLAGS --benchmarks false NO_TRACE REQUIRES qlt qint)
# Widening preserves the value, so the bound on y also bounds x.
add_repl_test(ba_bv-product_cast_least
	"solve --min ((bv[8]) x:bv[4] = y:bv[8] && y >= {3}:bv[8])"
	"(x := \\{ 3 \\}:bv\\[4\\][\r\n]+[ \t]*y := \\{ 3 \\}:bv\\[8\\]|y := \\{ 3 \\}:bv\\[8\\][\r\n]+[ \t]*x := \\{ 3 \\}:bv\\[4\\])"
	FLAGS --benchmarks false NO_TRACE REQUIRES bv)
# Both (0, 5) and (5, 0) solve the equation. Their only common lower
# bound (0, 0) fails it, even though a lexicographic minimum exists.
add_repl_test(ba_bv-product_cast_no_least
	"solve --min (((bv[8]) x:bv[4]) + y:bv[8] = {5}:bv[8])"
	"no least solution" FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX "rror|UNKNOWN|:=|no solution[\r\n]" REQUIRES bv)
# A variable the formula no longer constrains takes the greatest (least)
# value of its type, with one type as beside another.
add_repl_test(ba_sbf-max_folded_coordinate
	"solve --max (b:sbf = b)" "b := \\{ 1 \\}:sbf"
	FLAGS --benchmarks false NO_TRACE FAIL_REGEX "rror|UNKNOWN")
add_repl_test(ba_bv-min_folded_coordinate_beside_a_bound_one
	"solve --min (b:bv[4] = b && c:bv[4] > {2}:bv[4])"
	"(b := \\{ 0 \\}:bv\\[4\\][\r\n]+[ \t]*c := \\{ 3 \\}:bv\\[4\\]|c := \\{ 3 \\}:bv\\[4\\][\r\n]+[ \t]*b := \\{ 0 \\}:bv\\[4\\])"
	FLAGS --benchmarks false NO_TRACE FAIL_REGEX "rror|UNKNOWN" REQUIRES bv)
# Many alternatives over one bitvector type beside a variable of another
# type (4096 paths): a part that sets each variable to a constant needs no
# solver, and whether the candidate bounds every solution is asked part by
# part, not of the whole formula with the negated bounds.
set(_bv_choices "")
foreach(i RANGE 1 12)
	string(APPEND _bv_choices "(x${i}:bv[4] = {1}:bv[4] || x${i} = {2}:bv[4]) && ")
endforeach()
add_repl_test(ba_bv-product_independent_choices
	"solve --max (${_bv_choices}b:sbf = 0)"
	"x12 := \\{ 2 \\}:bv\\[4\\]" FLAGS --benchmarks false NO_TRACE TIMEOUT 60
	FAIL_REGEX ":= \\{ 1 \\}|UNKNOWN|rror|no solution" REQUIRES bv)
# Several values of one bitvector type follow the product order too once a
# variable of another type is present: (15, 6) is the lexicographic greatest
# of x + y = 5, but (14, 7) is not below it.
add_repl_test(ba_bv-product_order_beside_another_type
	"solve --max (x:bv[4] + y:bv[4] = {5}:bv[4] && b:sbf = 0)"
	"no greatest solution" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=|no solution[\r\n]")
# The answer says why: here z has no greatest value.
add_repl_test(ba_qlt-product_no_greatest_says_why
	"solve --max (x:sbf & {a}:sbf = 0 && y:bv[4] < {5}:bv[4] && z:qlt < {1}:qlt)"
	"no greatest solution: the solutions have no greatest point" FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|:=")
# Each alternative is solved on its own. Asking whether a candidate bounds
# every solution of a formula with n alternatives in one formula took time
# exponential in n.
set(_bv_alternatives "")
set(_qlt_alternatives "")
foreach(i RANGE 1 10)
	math(EXPR _x_top "${i} + 100")
	math(EXPR _y_top "${i} + 50")
	if(NOT _bv_alternatives STREQUAL "")
		string(APPEND _bv_alternatives " || ")
		string(APPEND _qlt_alternatives " || ")
	endif()
	string(APPEND _bv_alternatives "(x:bv[8] >= {${i}}:bv[8] && x <= {${_x_top}}:bv[8] && y:bv[8] >= {${i}}:bv[8] && y <= {${_y_top}}:bv[8])")
	string(APPEND _qlt_alternatives "(x:bv[8] >= {${i}}:bv[8] && x <= {${_x_top}}:bv[8] && y:qlt >= {${i}}:qlt && y <= {${_y_top}}:qlt)")
endforeach()
add_repl_test(ba_bv-product_many_alternatives
	"solve --max (b:sbf = 0 && (${_bv_alternatives}))"
	"x := \\{ 110 \\}:bv\\[8\\]" FLAGS --benchmarks false NO_TRACE TIMEOUT 60
	FAIL_REGEX "y := \\{ ([0-5]?[0-9]|6[1-9]) \\}|b := \\{ 1 \\}|UNKNOWN|rror|no solution")
add_repl_test(ba_qlt-product_many_alternatives
	"solve --max (b:sbf = 0 && (${_qlt_alternatives}))"
	"x := \\{ 110 \\}:bv\\[8\\]" FLAGS --benchmarks false NO_TRACE TIMEOUT 60
	FAIL_REGEX "y := \\{ ([0-5]?[0-9]|6[1-9]) \\}|b := \\{ 1 \\}|UNKNOWN|rror|no solution")

# The XOR tuples have no componentwise extreme. The first written variable
# decides the lexicographic extreme, including an uninterpreted constant.
foreach(_bv_case "xy|x|y" "yx|y|x" "xc|x|<:c>" "cx|<:c>|x")
	string(REPLACE "|" ";" _bv_parts "${_bv_case}")
	list(GET _bv_parts 0 _bv_suffix)
	list(GET _bv_parts 1 _bv_first)
	list(GET _bv_parts 2 _bv_second)
	foreach(_bv_mode min max)
		if(_bv_mode STREQUAL "min")
			set(_bv_value 0)
			set(_bv_other 7)
		else()
			set(_bv_value 7)
			set(_bv_other 0)
		endif()
		set(_bv_first_value "${_bv_first}(:bv\\[3\\])? := \\{ ${_bv_value} \\}:bv\\[3\\]")
		set(_bv_second_value "${_bv_second}(:bv\\[3\\])? := \\{ ${_bv_other} \\}:bv\\[3\\]")
		add_repl_test(ba_bv-${_bv_mode}_written_order_${_bv_suffix}
			"solve --${_bv_mode} (${_bv_first}:bv[3] ^ ${_bv_second}:bv[3] = {7}:bv[3])"
			"(${_bv_first_value}[\r\n]+[ \t]*${_bv_second_value}|${_bv_second_value}[\r\n]+[ \t]*${_bv_first_value})"
			FLAGS --benchmarks false NO_TRACE FAIL_REGEX "UNKNOWN|rror|no solution" REQUIRES bv)
	endforeach()
endforeach()

# --min and --max of several qlt variables are lexicographic, the variables
# in the order of their first appearance in the text (as Ohad
# suggested): the first variable least (greatest), then the next.
# Componentwise has no extreme here, and the tip before answered UNKNOWN for
# each. The same formula with its variables in the other order follows that
# order. A model is matched whole, in the order solve prints it (by the
# variables' nodes, not their names: x, z, y for the three).
foreach(_c
	"min_x_first@@min@@((x:qlt = {0}:qlt && y:qlt = {1}:qlt) || (x = {1}:qlt && y = {0}:qlt))@@x := \\{ 0 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]"
	"min_y_first@@min@@((y:qlt = {1}:qlt && x:qlt = {0}:qlt) || (y = {0}:qlt && x = {1}:qlt))@@x := \\{ 1 \\}:qlt[\r\n]+[ \t]*y := \\{ 0 \\}:qlt[\r\n]"
	"max_y_first@@max@@((y:qlt = {1}:qlt && x:qlt = {0}:qlt) || (y = {0}:qlt && x = {1}:qlt))@@x := \\{ 0 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]"
	"min_x_first_three@@min@@((x:qlt = {0}:qlt && y:qlt = {2}:qlt && z:qlt = {1}:qlt) || (x = {0}:qlt && y = {1}:qlt && z = {2}:qlt) || (x = {1}:qlt && y = {0}:qlt && z = {0}:qlt))@@solution: \\{[\r\n]+[ \t]*x := \\{ 0 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]+[ \t]*z := \\{ 2 \\}:qlt[\r\n]+\\}")
	string(REPLACE "@@" ";" _p "${_c}")
	list(GET _p 0 _n)
	list(GET _p 1 _m)
	list(GET _p 2 _f)
	list(GET _p 3 _rx)
	add_repl_test(ba_qlt-solve_lex_${_n} "solve --${_m} ${_f}" "${_rx}"
		NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
endforeach()
# A variable written only inside a call of a term definition appears where
# the call is: y first here. The order put it after x (`x := { 0 }:qlt`,
# `y := { 1 }:qlt`).
foreach(_c
	"one_call@@((f(y) = {0}:qlt && x:qlt = {1}:qlt) || (f(y) = {1}:qlt && x = {0}:qlt))@@x@@1@@y@@0"
	"two_calls@@((f(y) = {0}:qlt && f(x) = {1}:qlt) || (f(y) = {1}:qlt && f(x) = {0}:qlt))@@x@@1@@y@@0"
	"two_calls_ab@@((f(b) = {0}:qlt && f(a) = {1}:qlt) || (f(b) = {1}:qlt && f(a) = {0}:qlt))@@a@@1@@b@@0")
	string(REPLACE "@@" ";" _p "${_c}")
	list(GET _p 0 _n)
	list(GET _p 1 _f)
	list(GET _p 2 _v1)
	list(GET _p 3 _x1)
	list(GET _p 4 _v2)
	list(GET _p 5 _x2)
	add_repl_test(ba_qlt-solve_lex_min_first_appearance_in_a_call_${_n}
		"f(a:qlt) := a. solve --min ${_f}"
		"solution: \\{[\r\n]+[ \t]*(${_v1} := \\{ ${_x1} \\}:qlt[\r\n]+[ \t]*${_v2} := \\{ ${_x2} \\}:qlt|${_v2} := \\{ ${_x2} \\}:qlt[\r\n]+[ \t]*${_v1} := \\{ ${_x1} \\}:qlt)[\r\n]+\\}"
		NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
endforeach()
# A lexicographic extreme may not exist though every variable is bounded: an
# open bound on the first variable, or on the second once the first is at
# its extreme. The answer says which variable has none.
add_repl_test(ba_qlt-solve_lex_min_open_bound_of_the_first
	"solve --min ({0}:qlt < x:qlt && x <= {1}:qlt && {0}:qlt <= y:qlt && y <= {1}:qlt)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order x, y [(]the order of first appearance[)]: x has no least value[ \r\n]"
	NO_TRACE FAIL_REGEX ":=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_lex_max_open_bound_of_the_second
	"solve --max (x:qlt <= {1}:qlt && {0}:qlt <= y:qlt && y < x)"
	"Solutions exist, but there is no greatest solution: the solutions have no greatest point in the order x, y [(]the order of first appearance[)]: y has no greatest value once x is greatest"
	NO_TRACE FAIL_REGEX ":=|Assertion|UNKNOWN")
# Control (the tip before says the same): the other order has its maximum.
add_repl_test(ba_qlt-control-solve_lex_max_closed_bounds_y_first
	"solve --max (y:qlt <= {1}:qlt && {0}:qlt <= x:qlt && x <= y)"
	"x := \\{ 1 \\}:qlt[\r\n]+[ \t]*y := \\{ 1 \\}:qlt[\r\n]"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
# Four variables are ordered as two are: each answered "UNKNOWN: ... --min
# and --max of qlt are decided for one to three variables".
set(_lex4 "[\r\n]+[ \t]*(x := \\{ 1|y := \\{ 2|z := \\{ 3|w := \\{ 4) \\}:qlt")
add_repl_test(ba_qlt-solve_lex_min_four_variables
	"solve --min ({1}:qlt <= x:qlt && {2}:qlt <= y:qlt && {3}:qlt <= z:qlt && {4}:qlt <= w:qlt)"
	"solution: \\{${_lex4}${_lex4}${_lex4}${_lex4}[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
add_repl_test(ba_qlt-solve_lex_min_four_variables_open_bound_of_the_last
	"solve --min ({0}:qlt <= x:qlt && x <= y:qlt && y <= z:qlt && z < w:qlt)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order x, y, z, w [(]the order of first appearance[)]: w has no least value once x, y, z are least"
	NO_TRACE FAIL_REGEX ":=|Assertion|UNKNOWN")

# A named point `{c}:qlt` is the constant `<:c>:qlt`, whose value belongs to
# the solution: --min and --max take it as one of the variables, in the
# order of its first appearance. Nothing is below `x < {c}`, and with c
# free to choose no x is least for every c: c has no least value, so
# `{c} <= x` has no minimum. On the tip before, --min and --max gave the
# answer that held wherever c lay (`x := { c }:qlt` for `{c} <= x`) or
# "UNKNOWN: the answer depends on where the named points lie", and the order
# they named left the names out.
add_repl_test(ba_qlt-solve_min_below_a_named_point
	"solve --min (x:qlt < {c}:qlt && y:qlt = 0)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order x, <:c>, y [(]the order of first appearance[)]: x has no least value[ \r\n]"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_below_a_named_point_three_variables
	"solve --min (x:qlt < {c}:qlt && y:qlt = 0 && z:qlt = 0)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order x, <:c>, y, z [(]the order of first appearance[)]: x has no least value[ \r\n]"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_max_above_a_named_point
	"solve --max ({c}:qlt < x:qlt)"
	"Solutions exist, but there is no greatest solution: the solutions have no greatest point in the order <:c>, x [(]the order of first appearance[)]: <:c> has no greatest value"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_above_a_named_point
	"solve --min ({c}:qlt <= x:qlt)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order <:c>, x [(]the order of first appearance[)]: <:c> has no least value"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_above_a_named_point_and_a_number
	"solve --min ({c}:qlt <= x:qlt && {2}:qlt <= x)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order <:c>, x [(]the order of first appearance[)]: <:c> has no least value"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_min_below_two_named_points
	"solve --min (x:qlt < {a}:qlt && x < {b}:qlt)"
	"Solutions exist, but there is no least solution: the solutions have no least point in the order x, <:a>, <:b> [(]the order of first appearance[)]: x has no least value"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")
add_repl_test(ba_qlt-solve_max_named_point_below_a_number
	"solve --max ({c}:qlt <= x:qlt && x <= {3}:qlt)"
	"solution: \\{[\r\n]+[ \t]*(<:c>:qlt := \\{ 3 \\}:qlt[\r\n]+[ \t]*x := \\{ 3 \\}:qlt|x := \\{ 3 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 3 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
add_repl_test(ba_qlt-solve_min_named_point_above_a_number
	"solve --min ({0}:qlt <= {c}:qlt && {c}:qlt <= x:qlt)"
	"solution: \\{[\r\n]+[ \t]*(<:c>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*x := \\{ 0 \\}:qlt|x := \\{ 0 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 0 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "Error|Assertion|UNKNOWN|no solution|exist")
# Control (the tip before says the same): a bound stated twice and excluded.
add_repl_test(ba_qlt-control-solve_min_excluded_closed_bound
	"solve --min --qlt (x>=1 && x>=1 && x!=1)"
	"Solutions exist, but there is no least solution: the solutions have no least point here"
	NO_TRACE FAIL_REGEX "solution: \\{|:=|Assertion|UNKNOWN")

# Three named points are three constants, decided as `<:c>`, `<:d>` and
# `<:e>` are: no cap applies (qlt-cells-max-params is retired; the answer was
# "UNKNOWN: ... a qlt decision ranges over at most 2 named points
# (qlt-cells-max-params) and this one has 3; try --qlt-cells-max-params 3").
add_repl_test(ba_qlt-three_named_points_need_no_option
	"valid ({c}:qlt < {d}:qlt && {d}:qlt <= {e}:qlt) -> {c}:qlt < {e}:qlt"
	"%1: T[\r\n]" NO_TRACE FAIL_REGEX "UNKNOWN|Error|Assertion")
add_repl_test(ba_qlt-three_named_points_with_the_retired_option
	"valid ({c}:qlt < {d}:qlt && {d}:qlt <= {e}:qlt) -> {c}:qlt < {e}:qlt"
	"%1: T[\r\n]" FLAGS --qlt-cells-max-params 3 NO_TRACE)
# solve gives the names values (it answered "UNKNOWN: solve does not solve
# for named points yet").
add_repl_test(ba_qlt-solve_two_named_points
	"solve (({c}:qlt < {d}:qlt && x:qlt = {2}:qlt) || ({d}:qlt <= {c}:qlt && x = {2}:qlt))"
	"x := \\{ 2 \\}:qlt[\r\n]"
	NO_TRACE FAIL_REGEX "UNKNOWN|no solution|Assertion")

# top, bot and bottom name the greatest and the least element of a Boolean
# algebra, and qlt is not one: they stay refused, and the refusal says so,
# with the qint hint for sets. It advises nothing that is refused itself:
# `{[top,top]}:qlt` advised writing `{top}:qlt`, and `{top}:qlt` and
# `{[0,top)}:qlt` advised comparing the point with the ends.
set(_qlt_no_top "A qlt constant holds one rational[.] The type qlt is not a Boolean algebra, so it has no top and no bottom[.] Use qint for sets of rationals, where top is all of them and bot is none[.]")
foreach(_w top bot bottom)
	add_repl_test(ba_qlt-one_point_interval_of_${_w}_gives_the_qint_hint
		"n {[${_w},${_w}]}:qlt = x:qlt" "${_qlt_no_top}"
		NO_TRACE FAIL_REGEX "write the point|compare the point|%[0-9]+:|Assertion")
	add_repl_test(ba_qlt-${_w}_is_no_qlt_value_and_qlt_is_no_ba
		"n {${_w}}:qlt = x:qlt" "${_qlt_no_top}"
		NO_TRACE FAIL_REGEX "write the point|compare the point|%[0-9]+:|Assertion")
endforeach()
add_repl_test(ba_qlt-interval_to_top_advises_no_comparison
	"n {[0,top)}:qlt = x:qlt" "${_qlt_no_top}"
	NO_TRACE FAIL_REGEX "write the point|compare the point|%[0-9]+:|Assertion")
# minf is kept for an infinity, as inf is: `{minf}:qlt` was a named point
# (`%1: x = { minf }:qlt`), and `{[minf,minf]}:qlt` advised writing it.
add_repl_test(ba_qlt-minf_is_no_named_point
	"n {minf}:qlt = x:qlt" "An infinity is not a qlt singleton [(]value=minf[)]"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")
add_repl_test(ba_qlt-one_point_interval_of_minf_advises_no_point
	"n {[minf,minf]}:qlt = x:qlt" "A qlt constant holds one rational"
	NO_TRACE FAIL_REGEX "write the point|%[0-9]+:|Assertion")
# infinity is the infinity too, as in qint: `{infinity}:qlt` was a named point,
# so the first line was T and the second `x = <:infinity>:qlt`.
add_repl_test(ba_qlt-infinity_is_no_named_point
	"sat {infinity}:qlt < {0}:qlt"
	"An infinity is not a qlt singleton [(]value=infinity[)]"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")
add_repl_test(ba_qlt-infinity_with_a_sign_is_no_point
	"n {-infinity}:qlt = x:qlt"
	"An infinity is not a qlt singleton [(]value=-infinity[)]"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")
# Controls: a longer name is a named point, and between < and > every name is.
add_repl_test(ba_qlt-control-a_name_that_begins_as_infinity_is_a_point
	"sat {infinity1}:qlt < {0}:qlt" "%1: T")
add_repl_test(ba_qlt-control-a_constant_called_infinity_is_a_point
	"n x:qlt = <:infinity>:qlt" "%1: x = <:infinity>:qlt")
# An interval or a union with an infinite end or part advised comparing the
# point with the ends, but a comparison with `{inf}:qlt` is refused: the
# refusal now says that an infinity is no rational, with the qint hint.
foreach(_s "[inf,inf]" "[-inf,-inf]" "[0,+inf)" "(-inf,0]" "(0, inf) | 5" "[minf,0)"
		"[0,infinity)" "(-infinity,0]" "[infinity,infinity]")
	string(MD5 _h "${_s}")
	string(SUBSTRING "${_h}" 0 6 _h)
	add_repl_test(ba_qlt-infinite_end_advises_no_comparison_${_h}
		"n {${_s}}:qlt = x:qlt"
		"A qlt constant holds one rational, and an infinity is none[.] Use qint for sets of rationals, rays among them[.]"
		NO_TRACE FAIL_REGEX "write the point|compare the point|%[0-9]+:|Assertion")
endforeach()
# A union with one of the three words in it, before or after another part:
# the same refusal (it advised comparing the point with the ends).
foreach(_u "top | 1/0" "1/2 | bot" "(0, 1) | bottom")
	string(MD5 _h "${_u}")
	string(SUBSTRING "${_h}" 0 6 _h)
	add_repl_test(ba_qlt-union_with_a_set_word_advises_no_comparison_${_h}
		"n {${_u}}:qlt = x:qlt" "${_qlt_no_top}"
		NO_TRACE FAIL_REGEX "write the point|compare the point|%[0-9]+:|Assertion")
endforeach()
# Control (the tip before says the same): a union of points is refused as a
# set, with the advice to compare the point with the ends.
add_repl_test(ba_qlt-control-union_of_points_names_qint
	"n {1 | 2}:qlt = x:qlt" "A qlt constant holds one rational[.] Use qint for sets of \\[a,b\\) intervals, or compare the point with the endpoints[.]"
	NO_TRACE FAIL_REGEX "%[0-9]+:|Assertion")

# No operation joins a qlt point and a qint set: the term has one type.
add_repl_test(ba_qlt-no_operation_with_qint "n x:qlt < y:qint"
	"Incompatible type information in y, expected :qlt, found :qint"
	NO_FAIL_REGEX NO_TRACE)

# The same input gives the same answer in every session: two constants whose
# hashes collide are ordered by value, not by which was interned first. Any
# point below the greater bound is a solution; both sessions give one.
set(_qlt_two_bounds "solve x:qlt < {12}:qlt || x < {7018744543/2}:qlt")
add_raw_repl_test(ba_qlt-deterministic_whichever_constant_is_first
	"for c in 12 7018744543/2; do ${TAU_RUN} -c false -e \"n {$c}:qlt. ${_qlt_two_bounds}\" 2>&1 | grep 'x := '; done | sort | uniq -c; echo end"
	"^ *2 [ \t]*x := \\{ -?[0-9]+(/[0-9]+)? \\}:qlt *\nend" NO_FAIL_REGEX)
# A one-point interval of a name `top` is no value: refused, so no `top`
# can be written to an output file.
add_repl_test(ba_qlt-run_refuses_an_interval_output "run 1 step G (o[t]={[top,top]}:qlt)."
	"A qlt constant holds one rational" FAIL_REGEX "%[0-9]+:" NO_TRACE)

# A qlt value written to a stream file reads back as the same value, and a
# result kept in history reads back as itself.
foreach(_v "-3/7" "5/2")
	string(REPLACE "/" "_" _n "${_v}")
	string(REPLACE "-" "m" _n "${_n}")
	add_repl_test(ba_qlt-file_round_trip_${_n}
		"o:qlt := out file(\\\"qlt_rt_${_n}.out\\\"). run 1 step always o[t] = {${_v}}:qlt. i:qlt := in file(\\\"qlt_rt_${_n}.out\\\"). p:qlt := out console. run 1 step always p[t] = i[t]."
		"p\\[0\\] := ${_v}" NO_TRACE REQUIRES hostfs)
endforeach()
add_repl_test(ba_qlt-history_round_trip_negative
	"n {-3/7}:qlt = x:qlt. n %1 && x != {-3/7}:qlt" "%2: F" NO_TRACE)
add_repl_test(ba_qlt-history_round_trip_named
	"n {c}:qlt = y:qlt. n %1 && y != {c}:qlt" "%2: F" NO_TRACE)

# Substitution runs no hook before the type check: a bare 0 put in a qlt
# position is the rational, and a meet of two equal points is refused, not
# collapsed to the point by idempotence.
add_repl_test(ba_qlt-subst_bare_zero_is_the_rational
	"subst ({0}:qlt = x:qlt) [x:qlt / 0]" "%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(ba_qlt-subst_meet_of_equal_points_is_refused
	"subst x:sbf & y:sbf [x:sbf / {2}:qlt, y:sbf / {2}:qlt]"
	"Substitution rejected|The type :qlt is not a Boolean algebra|Incompatible type"
	NO_TRACE FAIL_REGEX "%[0-9]+:")
# The arithmetic makes the input fail inference, so it is substituted as
# parsed; the meet of points is refused there too (it was folded to T).
add_repl_test(ba_qlt-subst_uninferred_meet_of_points_is_refused
	"subst (a+b=c && x:sbf & y:sbf = z:sbf) [a+b=c/T, x:sbf/{2}:qlt, y:sbf/{2}:qlt, z:sbf/{2}:qlt]"
	"The type :qlt is not a Boolean algebra" NO_TRACE FAIL_REGEX "%[0-9]+:")
# Round 5. The result of every substitution is typed as a whole before any
# hook folds it, whatever the type of a point comes from: a definition, the
# other side of an equation, a history entry, a stream, a tuple member, a
# variable outside a quantifier. In each case below the input cannot be typed
# in full (`a+b=c` has no width), and the tip before stored a result: `T`, or
# a formula with the meet folded away, or a join or a complement of points.
# No result line and no history entry may appear (`%` and a digit).
set(_qlt_refused "The type :qlt is not a Boolean algebra")
set(_qlt_stored "%[0-9]|Assertion|Segmentation")
add_repl_test(ba_qlt-subst_meet_of_definition_calls_is_refused
	"k() := {2}:qlt. i (a+b=c || x:sbf & y:sbf = z:sbf) [x:sbf/k(),y:sbf/k(),z:sbf/k()]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_meet_typed_by_the_other_side_is_refused
	"subst (a+b=c && x & y=z) [a+b=c/T,x/1,y/1,z/1:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_meet_typed_by_a_variable_is_refused
	"s (a+b=c || x & x = z) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-inst_meet_typed_by_a_variable_is_refused
	"i (a+b=c || x & x = z) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_join_put_beside_a_point_is_refused
	"s (a+b=c || x = z:qlt) [x / u | v]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_complement_put_beside_a_point_is_refused
	"s (a+b=c || x = z:qlt) [x / u']. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_meet_typed_by_a_stream_is_refused
	"s (a+b=c || x & x = z) [z/i1[t]:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_meet_under_a_quantifier_is_refused
	"s (a+b=c || ex v (v & v = z)) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
# The REPL parses a command without the hooks, so that nothing is folded
# before the types are known; but the renaming of bound variables at the end
# of the parse ran with them and folded what is under a quantifier: the meet
# above was gone before the substitution, and the result was stored. Each of
# these stored `%1: a+b = c || (ex b1 b1 = w)` (or `all`).
add_repl_test(ba_qlt-inst_meet_under_a_quantifier_is_refused
	"i (a+b=c || ex v (v & v = z)) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_meet_under_all_is_refused
	"s (a+b=c || all v (v & v = z)) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
add_repl_test(ba_qlt-subst_join_under_a_quantifier_is_refused
	"s (a+b=c || ex v (v | v = z)) [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
# The same formula entered on its own is stored unfolded, so a substitution
# into the history entry meets the meet too (it stored `%2`).
add_repl_test(ba_qlt-subst_into_a_stored_meet_under_a_quantifier_is_refused
	"a+b=c || ex v (v & v = z). s %1 [z/w:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "%2|Assertion|Segmentation")
# Control (the tip before answers the same): an input that is typed in full
# is folded under a quantifier as elsewhere.
add_repl_test(ba_qlt-control-subst_folds_a_typed_input_under_a_quantifier
	"s (ex v (v & v = z)) [z/w]" "%1: ex b1 b1 = w[\r\n]" NO_TRACE NO_FAIL_REGEX)
add_repl_test(ba_qlt-subst_meet_beside_a_tuple_member_is_refused
	"type P = {a: qlt, b: sbf}. s (a+b=c || ex p:P (z = p.a)) [z / u & u]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "${_qlt_stored}")
# The first command stores the point `w`; the substitution may store nothing.
add_repl_test(ba_qlt-subst_meet_typed_by_a_history_entry_is_refused
	"w:qlt. s (a+b=c || x & x = z) [z/%1]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "%2|Assertion|Segmentation")
# Two steps: a result that cannot be typed in full is kept as built, so the
# meet is still there when the second step makes it a meet of points (the
# first step folded `1 & 1` and the second answered T).
add_repl_test(ba_qlt-subst_untyped_result_is_not_folded
	"s (a+b=c && x & y = z) [x/1,y/1]"
	"%1: a\\+b = c && 1[ &]*1 = z[\r\n]" NO_TRACE NO_FAIL_REGEX)
add_repl_test(ba_qlt-subst_meet_typed_in_a_second_step_is_refused
	"s (a+b=c && x & y = z) [x/1,y/1]. s %1 [a+b=c/T, z/1:qlt]. history"
	"${_qlt_refused}" NO_TRACE FAIL_REGEX "%2|Assertion|Segmentation")
# Controls (the tip before answers the same): a comparison of points in an
# input that cannot be typed is kept, and a result the substitution makes
# typeable in full is folded.
add_repl_test(ba_qlt-control-subst_keeps_a_point_comparison
	"s (a+b=c || x < z) [z/w:qlt]"
	"%1: a\\+b = c \\|\\| x:qlt < w[\r\n]" NO_TRACE NO_FAIL_REGEX)
add_repl_test(ba_qlt-control-subst_folds_what_it_makes_typeable
	"subst (a+b=c && x & y=z) [a+b=c/T,x/1,y/1,z/1:sbf]"
	"%1: T[\r\n]" NO_TRACE NO_FAIL_REGEX)
# A typed 1 is a cell end: c below 1 depends on c.
add_repl_test(ba_qlt-named_below_typed_one_stays
	"subst ({c}:qlt < x:qlt) [x:qlt / 1]" "%[0-9]+: <:c>:qlt < \\{ 1 \\}:qlt[\r\n]"
	NO_TRACE)
# History keeps the types of its variables.
add_repl_test(ba_qlt-history_keeps_variable_types
	"<:x>:qlt <= <:y>:qlt || <:y> <= <:x>. valid %1. valid %1 && T"
	"%2: T[^%]*%[23]: T" NO_TRACE FAIL_REGEX ": F[\r\n]")
# Named points: one-sided bounds always leave a point, and a single closed
# bound with an excluded point has its exact residual.
add_repl_test(ba_qlt-qelim_three_named_lower_bounds
	"qelim ex x:qlt (x > {a}:qlt && x > {b}:qlt && x > {c}:qlt)" "%[0-9]+: T[\r\n]" NO_TRACE)
add_repl_test(ba_qlt-qelim_weak_bounds_with_an_exclusion
	"valid all a, b, c, d ((ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x != d:qlt)) <-> (a <= c && b <= c && (c != d || (a < c && b < c))))"
	"%[0-9]+: T" NO_TRACE)
# The fail pattern reads the line of the answer only: the browser REPL suite
# matches the whole terminal, where the command, with its `ex `, is echoed.
add_repl_test(ba_qlt-qelim_weak_bounds_residual_has_no_binder
	"qelim ex x:qlt (a:qlt <= x && b:qlt <= x && x <= c:qlt && x != d:qlt)"
	"%[0-9]+: " NO_TRACE FAIL_REGEX "%[0-9]+: [^\r\n]*ex |Error")
# The point solver gives a named point a value: the first path is solved,
# with c below x (it could not decide that path, and solve went on to the
# second, x := 6).
add_repl_test(ba_qlt-solve_a_path_over_a_named_point
	"solve x:qlt > {c}:qlt || x > {5}:qlt"
	"solution: \\{[\r\n]+[ \t]*(x := \\{ 1 \\}:qlt[\r\n]+[ \t]*<:c>:qlt := \\{ 0 \\}:qlt|<:c>:qlt := \\{ 0 \\}:qlt[\r\n]+[ \t]*x := \\{ 1 \\}:qlt)[\r\n]+\\}"
	NO_TRACE FAIL_REGEX "UNKNOWN|no solution|Assertion")
# A residual over a named point is equivalent to the quantified formula.
add_repl_test(ba_qlt-qelim_residual_is_equivalent
	"valid all y ((ex x:qlt (x > y:qlt && x < {c}:qlt)) <-> y < {c}:qlt)" "%[0-9]+: T" NO_TRACE)

# Two shapes that gave a wrong T with an interval under :qlt (devel): the
# interval is refused now, and with a point the default routing decides.
add_repl_test(ba_qlt-interval_bounds_on_two_eventualities_refused
	"realizable F(i1[t]:qlt <= {[0,2]}:qlt) || F(i1[t]:qlt >= {[0,2]}:qlt)"
	"A qlt constant holds one rational" NO_TRACE FAIL_REGEX "%[0-9]+:")
add_repl_test(ba_qlt-interval_negated_order_refused
	"realizable G(o1[t]:qlt = i1[t]:qlt) && G(i1[t]:qlt = {1}:qlt -> F(o1[t]:qlt !< {[0,2]}:qlt))"
	"A qlt constant holds one rational" NO_TRACE FAIL_REGEX "%[0-9]+:")
add_repl_test(ba_qlt-point_bounds_on_two_eventualities_alg_auto
	"realizable F(i1[t]:qlt <= {1}:qlt) || F(i1[t]:qlt >= {1}:qlt)"
	"%[0-9]+: T" ENV TAU_LTL_ALG=auto REQUIRES ltlsynt)
add_repl_test(ba_qlt-point_negated_order_alg_auto
	"realizable G(o1[t]:qlt = i1[t]:qlt) && G(i1[t]:qlt = {1}:qlt -> F(o1[t]:qlt !< {1}:qlt))"
	"%[0-9]+: T" ENV TAU_LTL_ALG=auto REQUIRES ltlsynt)
add_repl_test(ba_qlt-point_strict_order_unrealizable_alg_auto
	"realizable F(i1[t]:qlt < {1}:qlt) || F(i1[t]:qlt > {1}:qlt)"
	"%[0-9]+: F" ENV TAU_LTL_ALG=auto REQUIRES ltlsynt)

# A specification without inputs, decided by the default routing; the
# self-check replays the strategy for 64 steps: a value outside its bounds
# would answer UNKNOWN.
# Controls: the four answer T on 54291fffe too, and no wrong output of them
# is known.
foreach(_f
	"F(o1[t]:qlt > {1/5}:qlt && o1[t] < {1/4}:qlt)"
	"F(o1[t]:qlt > {1/5}:qlt && o1[t] < {2/3}:qlt && o1[t] != {3/8}:qlt)"
	"G(F(o1[t]:qlt > {1/5}:qlt && o1[t] < {1/4}:qlt)) && G(F(o1[t]:qlt < {-1000}:qlt))"
	"G(F(o1[t]:qlt > {7018744543/2}:qlt && o1[t] < {3509372272}:qlt))")
	string(MD5 _h "${_f}")
	string(SUBSTRING "${_h}" 0 6 _h)
	add_repl_test(ba_qlt-control-pure_output_replayed_${_h} "realizable ${_f}"
		"%[0-9]+: T[\r\n]" REQUIRES ltlsynt NO_TRACE
		FAIL_REGEX "Error|UNKNOWN|violates|Assertion|Segmentation")
endforeach()
# `realizable` and its replay accept a strategy whose output is 0 for ever:
# on a finite trace an eventuality that is not met stays open, it is not
# violated. So each strategy is also run, its outputs go to a file, and a
# second run reads them back and marks with p = 1 the steps at which the
# eventuality holds, p = 0 the others: a step with p = 1 must be among those
# played, for each eventuality of the formula. An output of zeros gives p = 0
# at every step. Controls as well: the strategies of 54291fffe meet them.
foreach(_c
	"gap@@4@@F(o1[t]:qlt > {1/5}:qlt && o1[t] < {1/4}:qlt)@@i[t] > {1/5}:qlt && i[t] < {1/4}:qlt"
	"gap_less_a_point@@4@@F(o1[t]:qlt > {1/5}:qlt && o1[t] < {2/3}:qlt && o1[t] != {3/8}:qlt)@@i[t] > {1/5}:qlt && i[t] < {2/3}:qlt && i[t] != {3/8}:qlt"
	"recurring_gap@@6@@G(F(o1[t]:qlt > {1/5}:qlt && o1[t] < {1/4}:qlt)) && G(F(o1[t]:qlt < {-1000}:qlt))@@i[t] > {1/5}:qlt && i[t] < {1/4}:qlt"
	"recurring_ray@@6@@G(F(o1[t]:qlt > {1/5}:qlt && o1[t] < {1/4}:qlt)) && G(F(o1[t]:qlt < {-1000}:qlt))@@i[t] < {-1000}:qlt"
	"gap_of_big_numbers@@4@@G(F(o1[t]:qlt > {7018744543/2}:qlt && o1[t] < {3509372272}:qlt))@@i[t] > {7018744543/2}:qlt && i[t] < {3509372272}:qlt")
	string(REPLACE "@@" ";" _p "${_c}")
	list(GET _p 0 _n)
	list(GET _p 1 _k)
	list(GET _p 2 _f)
	list(GET _p 3 _e)
	add_repl_test(ba_qlt-control-run_meets_${_n}
		"o1:qlt := out file(\\\"qlt_run_${_n}.out\\\"). run ${_k} steps ${_f}. i:qlt := in file(\\\"qlt_run_${_n}.out\\\"). p:qlt := out console. run ${_k} steps always (((${_e}) -> p[t] = {1}:qlt) && (!(${_e}) -> p[t] = {0}:qlt))."
		"p\\[[0-9]+\\] := 1[\r\n]" REQUIRES ltlsynt hostfs NO_TRACE
		FAIL_REGEX "Error|UNKNOWN|violates|Assertion|Segmentation")
endforeach()

# Equivalent spellings that disagreed on devel with a complement or a
# union under :qlt (temporal identities): refused where the non-point
# is built. With points, the spellings agree.
add_repl_test(ba_qlt-identity_complement_single_F_refused "realizable F(i[t]:qlt'<=i[t])."
	"The type :qlt is not a Boolean algebra" NO_TRACE FAIL_REGEX "%[0-9]+:")
add_repl_test(ba_qlt-identity_complement_G_F_refused "realizable G(F(i[t]:qlt'<=i[t]||i[t]'>=i[t]))."
	"The type :qlt is not a Boolean algebra" NO_TRACE FAIL_REGEX "%[0-9]+:")
add_repl_test(ba_qlt-identity_union_refused "sat F((i[t]:qlt|{1})>={0})."
	"The type :qlt is not a Boolean algebra" NO_TRACE FAIL_REGEX "%[0-9]+:")
foreach(_f "F(i[t]:qlt <= {0}:qlt)" "F F(i[t]:qlt <= {0}:qlt)" "T U (i[t]:qlt <= {0}:qlt)")
	string(MD5 _h "${_f}")
	string(SUBSTRING "${_h}" 0 6 _h)
	add_repl_test(ba_qlt-identity_point_eventually_${_h} "realizable ${_f}" "%[0-9]+: F"
		NO_TRACE REQUIRES ltlsynt)
endforeach()
add_repl_test(ba_qlt-identity_point_G_F_fused
	"realizable G(F(i1[t]:qlt <= {0}:qlt || i1[t]:qlt >= {0}:qlt))" "%[0-9]+: T" NO_TRACE REQUIRES ltlsynt)
add_repl_test(ba_qlt-identity_point_G_F_split
	"realizable G(F(i1[t]:qlt <= {0}:qlt) || F(i1[t]:qlt >= {0}:qlt))" "%[0-9]+: T" NO_TRACE REQUIRES ltlsynt)

# hsb
add_repl_test(ba_hsb-sat "sat ex x (x : hsb != 0)" ": T")
# The negation of a normalized constant is a product of its cells.
add_repl_test(ba_hsb-fold_of_two_constants
	"n { ((2*x[0] + 2*x[1] - 1/2 < 0 & -2*x[0] + 2*x[1] <= 0) | (-x[1] + 3/2 <= 0 | x[0] - x[1] + 1 < 0)) }:hsb & { ((-2*x[0] - x[1] - 1 <= 0 & x[0] + 1/2 < 0) & (-x[1] + 3 <= 0 | x[1] - 2 < 0)) }:hsb"
	"& x\\[0\\] \\+ 0.5 < 0" FAIL_REGEX "UNKNOWN|bad_alloc" NO_TRACE TIMEOUT 300)
# hsb-max-dnf-clauses is retired: with 1, which used to answer "UNKNOWN: an hsb
# constant needs more cells than hsb-max-dnf-clauses", the product is
# normalized all the same, and nothing answers UNKNOWN.
add_repl_test(ba_hsb-dnf_cap_has_no_effect
	"set hsb-max-dnf-clauses 1. n { (x[0] < 0 | x[1] < 0) }:hsb & { (x[0] - 1 < 0 | x[1] - 1 < 0) }:hsb"
	"%1: {[^\r\n]*x\\[[01]\\]" FAIL_REGEX "UNKNOWN|Error" NO_TRACE)
add_raw_repl_test(ba_hsb-dnf_cap_has_no_effect_no_unknown_printed
	"${TAU_RUN} -c false -B false -e 'set hsb-max-dnf-clauses 1. n { (x[0] < 0 | x[1] < 0) }:hsb & { (x[0] - 1 < 0 | x[1] - 1 < 0) }:hsb' 2>&1 | grep -c 'UNKNOWN'; echo end"
	"^0\nend" NO_FAIL_REGEX REQUIRES hsb)
# A constant narrowed at every step keeps one bound per side, not one per step.
# Written in the forward form: every statement starts at step 0, so a read of
# o1[t-1] at step 0 would be refused; the forward form is read back as the
# statement delayed one step, which starts at step 1 as it did before.
add_repl_test(ba_hsb-narrowing_run_keeps_one_bound_per_side
	"run 20 steps G (o1[t+1]:hsb != 0 && o1[t+1]:hsb < o1[t]:hsb && o1[t+1]:hsb <= {x[0] < 1}:hsb)."
	"o1\\[19\\] := \\(-x\\[0\\] \\+ [0-9.]+ <= 0 & x\\[0\\] - 1 < 0\\)[\r\n]"
	NO_TRACE TIMEOUT 120)
add_repl_test(ba_hsb-index_past_64_bits_is_refused
	"n { x[99999999999999999999999] < 0 }:hsb"
	"the index of an hsb variable does not fit" NO_FAIL_REGEX)
# The dimension has no cap: x[4096] and x[5000] read (they were a parse error,
# "the hsb variable is past hsb-max-dimension").
add_repl_test(ba_hsb-index_past_the_old_dimension_cap_reads
	"n { x[4096] < 0 }:hsb" "%1: { ?x\\[4096\\] < 0" FAIL_REGEX "parsing a constant failed|Error" NO_TRACE)
add_repl_test(ba_hsb-index_5000_reads
	"n { x[5000] < 0 }:hsb" "%1: { ?x\\[5000\\] < 0" FAIL_REGEX "parsing a constant failed|Error" NO_TRACE)
add_repl_test(ba_hsb-index_below_the_dimension_reads
	"n { x[4095] < 0 }:hsb" "x\\[4095\\] < 0")
# Normalizing skips the indices a formula does not mention in a loop: one
# recursion each overflowed the stack for x[20000] with no cap.
add_repl_test(ba_hsb-normalize_skips_unmentioned_indices_without_recursion
	"n {x[0] < 0}:hsb & {x[20000] < 0}:hsb" "%1: {[^\r\n]*x\\[20000\\]"
	FLAGS --hsb-max-dimension 0 FAIL_REGEX "Error|rror:")
# With no cap an index is still refused when no coefficient vector can hold
# it: the dimension one past it wrapped to 0 and the write went out of bounds.
# The largest index, SIZE_MAX, is refused by eval_var as one that "does not
# fit" before any size is computed (the check added with the retired cap); an
# index below it that no vector can hold is "too large to allocate". The
# "past the largest possible dimension" check after them is not reached.
add_repl_test(ba_hsb-unlimited_dimension_refuses_the_largest_index
	"n { x[18446744073709551615] < 0 }:hsb"
	"the index of an hsb variable does not fit \\(value=18446744073709551615\\)"
	FLAGS --hsb-max-dimension 0 NO_FAIL_REGEX)
add_repl_test(ba_hsb-unlimited_dimension_reads_past_the_default
	"n { x[5000] < 0 }:hsb" "x\\[5000\\] < 0" FLAGS --hsb-max-dimension 0)
# hsb-max-dimension is retired: still accepted, and with 3, which used to make
# x[3] a parse error, it changes nothing.
add_repl_test(ba_hsb-max_dimension_has_no_effect
	"n { x[3] < 0 }:hsb" "%1: { ?x\\[3\\] < 0" FLAGS --hsb-max-dimension 3 FAIL_REGEX "parsing a constant failed|Error" NO_TRACE)
# An index whose vector does not fit the memory limit ends the command with it,
# before anything is allocated.
add_repl_test(ba_hsb-huge_index_ends_at_the_memory_limit
	"n { x[1000000000000] < 0 }:hsb" "memory limit reached" FLAGS --memory-limit 1024 NO_TRACE)
# With no limit set at all a line is typed with none open, and the index is
# still refused before the vector is allocated, not with a crash.
add_repl_test(ba_hsb-huge_index_without_limits_is_refused
	"n { x[1000000000000] < 0 }:hsb"
	"too large to allocate \\(value=1000000000000\\)"
	FAIL_REGEX "bad_alloc|terminate|Abort" NO_TRACE)
add_repl_test(ba_hsb-index_past_any_vector_is_refused
	"n { x[9223372036854775807] < 0 }:hsb"
	"too large to allocate \\(value=9223372036854775807\\)"
	FAIL_REGEX "bad_alloc|terminate|Abort" NO_TRACE)

# sbf: `xy` is `x & y` in charvar mode and one variable in var mode, so the
# same source read again after the mode changes is another constant.
# A line is parsed whole before it runs, so the switch has a line of its own.
add_multiline_repl_test(ba_sbf-charvar_toggle_rereads ": T.*set charvar off.*: F"
	"normalize {xy}:sbf = {x}:sbf & {y}:sbf"
	"set charvar off"
	"normalize {xy}:sbf = {x}:sbf & {y}:sbf")

# sbf: a chain of one operator is read in time about linear in its length.
# The parser once kept every bracketing of the chain, and 512 operands took
# minutes; the time limit catches that.
set(_sbf_union "v1")
foreach(_i RANGE 2 512)
	string(APPEND _sbf_union "|v${_i}")
endforeach()
add_repl_test(ba_sbf-long_disjunction
	"n {v512}:sbf & {${_sbf_union}}:sbf = {v512}:sbf" "%1: T"
	FAIL_REGEX "%[0-9]+: F" NO_TRACE TIMEOUT 25)

# The control: the precedence of the operators, and a bare digit before a
# juxtaposition, which takes the nearest operator before it into the product
# (a|0b is (a|0)b, and a|b|00c is (a|((b|0)0))c), keep their values.
add_repl_test(ba_sbf-operator_precedence_kept
	"n {a|b&c^d e}:sbf = {a | ((b & c) ^ (d & e))}:sbf && {a|0b}:sbf = {a & b}:sbf && {a^b|0c}:sbf = {a ^ (b & c)}:sbf && {a|1b}:sbf = {b}:sbf && {a b|1c}:sbf = {a & c}:sbf && {a|b|00c}:sbf = {a & c}:sbf"
	"%1: T" FAIL_REGEX "%[0-9]+: F" NO_TRACE)

# Intern distinct names in small disjunctions to keep every BDD small.
# The next variable and the first denote different Boolean functions.
set(_sbf_seed)
set(_sbf_names)
foreach(_i RANGE 1 4095)
	list(APPEND _sbf_names "v${_i}")
	list(LENGTH _sbf_names _count)
	if(_count EQUAL 16 OR _i EQUAL 4095)
		list(JOIN _sbf_names "|" _sum)
		list(APPEND _sbf_seed "sat {${_sum}}:sbf != 0")
		set(_sbf_names)
	endif()
endforeach()
add_multiline_repl_test(ba_sbf-variable_4096 "%2: F[\r\n]"
	${_sbf_seed} "sat {v4096 ^ v1}:sbf = 0"
	FLAGS --benchmarks=false -S error)
