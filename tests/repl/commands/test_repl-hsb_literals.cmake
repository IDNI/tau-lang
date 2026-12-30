#
# hsb half-space literals with a linear expression on both sides: the parser
# moves the right-hand side to the left and the normalised element prints in
# the `linexpr < 0` form.
#
add_repl_test(hsb_literal-constant_rhs  "normalize G (o1[t]:hsb = {x[0] < 1}:hsb)"            "x\\[0\\] - 1 < 0")
add_repl_test(hsb_literal-variable_rhs  "normalize G (o1[t]:hsb = {x[0] < x[1]}:hsb)"         "x\\[0\\] - x\\[1\\] < 0")
add_repl_test(hsb_literal-both_sides    "normalize G (o1[t]:hsb = {2*x[0] < x[1] - 1}:hsb)"   "2\\*x\\[0\\] - x\\[1\\] \\+ 1 < 0")
add_repl_test(hsb_literal-cancelling    "normalize G (o1[t]:hsb = {x[0] + x[1] < x[1] + 3}:hsb)" "x\\[0\\] - 3 < 0")
add_repl_test(hsb_literal-all_cancel "normalize o1[t]:hsb = {x[0] < x[0]}:hsb"        "Unable to parse" NO_FAIL_REGEX)
add_repl_test(hsb_literal-closed_bound   "normalize G (o1[t]:hsb = {1 <= x[0]}:hsb)"           "-x\\[0\\] \\+ 1 <= 0")
add_repl_test(hsb_literal-variable_closed "normalize G (o1[t]:hsb = {x[1] <= x[0]}:hsb)"       "-x\\[0\\] \\+ x\\[1\\] <= 0")
# `x[0] <= 1` and `1 < x[0]` are not elements: the hsb constant parser
# refuses them (see hsb.tmpl.h), and the refusal names the element the
# algebra does have.
add_repl_test(hsb_literal-noncanonical_closed "normalize o1[t]:hsb = {x[0] <= 1}:hsb" "only the open set exists, `x\\[0\\] - 1 < 0`" NO_FAIL_REGEX)
add_repl_test(hsb_literal-noncanonical_open   "normalize o1[t]:hsb = {1 < x[0]}:hsb"  "only the closed set exists, `-x\\[0\\] \\+ 1 <= 0`" NO_FAIL_REGEX)
# `-x[0]*2`: a negated variable times a coefficient
add_repl_test(hsb_literal-negated_variable_times_coefficient "normalize G (o1[t]:hsb = {-x[0]*2 <= x[1]}:hsb)" "-2\\*x\\[0\\] - x\\[1\\] <= 0")
# Coefficients are exact rationals: 0.1 + 0.2 is 3/10, so `x < 0.1 + 0.2` and
# `0.3 <= x` are disjoint, while a bound just above 3/10 leaves a gap.
add_repl_test(hsb_literal-exact_sum_below_disjoint "normalize ({x[0] < 0.1 + 0.2}:hsb & {0.3 <= x[0]}:hsb) = 0" "%1[^:]*: T" FAIL_REGEX "Error|%1[^:]*: F")
add_repl_test(hsb_literal-exact_sum_above_disjoint "normalize ({x[0] < 0.3}:hsb & {0.1 + 0.2 <= x[0]}:hsb) = 0" "%1[^:]*: T" FAIL_REGEX "Error|%1[^:]*: F")
add_repl_test(hsb_literal-exact_sum_gap_nonempty "normalize ({x[0] < 0.1 + 0.2 + 0.0001}:hsb & {0.3 <= x[0]}:hsb) = 0" "%1[^:]*: F" FAIL_REGEX "Error|%1[^:]*: T")
# A value with no terminating decimal prints as a fraction; one with a
# terminating decimal prints as that decimal.
add_repl_test(hsb_literal-third_prints_exactly "normalize G (o1[t]:hsb = {x[0] < 1/3}:hsb)" "x\\[0\\] - 1/3 < 0")
add_repl_test(hsb_literal-decimal_prints_exactly "normalize G (o1[t]:hsb = {x[0] < 0.1 + 0.2}:hsb)" "x\\[0\\] - 0\\.3 < 0")
