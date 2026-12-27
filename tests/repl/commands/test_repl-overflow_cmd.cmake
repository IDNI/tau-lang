#
# The directive `overflow on|off`. Under `overflow off` the width of a
# bitvector term is part of type inference (src/ba_types_inference_off.tmpl.h):
# a sum is one bit wider than its widest operand (an operand of width 0, the
# untyped `0`, adds none), a product as wide as its operands together,
# nothing wraps, a comparison of different widths is a type error, bits are
# dropped only at a written cast, and a width that cannot be determined is
# a type error. `overflow on` is today's wrap-around arithmetic and, for
# now, the default.
#
# The cases named review*_ are the commands of the three reviews of an
# earlier version of this change,
# run under `overflow off`.
#

include(add_repl_test)

set(_err FAIL_REGEX "%[0-9]+:")

# the directive echoes the mode, and holds until the next one
add_repl_test(overflow_cmd-off "overflow off" "overflow: off" REQUIRES bv)
add_repl_test(overflow_cmd-on "overflow off. overflow on" "overflow: on"
	REQUIRES bv)
# printed alone, the 0 keeps its type: `0` read back is tau
add_repl_test(overflow_cmd-default_still_wraps "n {255}:bv[8]+{1}:bv[8]"
	"%1: 0:bv\\[8\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-holds_until_the_next
	"overflow off. sat ex x, y (x:bv[8] + y:bv[8] = {510}:bv[9] && x = {255}:bv[8] && y = {255}:bv[8]). overflow on. sat ex x, y (x:bv[8] + y:bv[8] = {254}:bv[8] && x = {255}:bv[8] && y = {255}:bv[8])"
	"%1: T.*%1: T" REQUIRES bv)
add_repl_test(overflow_cmd-reset_restores_on
	"overflow off. reset. sat <:x>:bv[8] + <:y>:bv[8] = <:z>:bv[8] && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {254}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-refused_with_bv_widening
	"set bv-widening on. overflow off"
	"`overflow off` cannot be used while the option bv-widening is true"
	FAIL_REGEX "overflow: off" REQUIRES bv)
add_repl_test(overflow_cmd-bv_widening_refused_after
	"overflow off. set bv-widening on. get bv-widening"
	"cannot be on under `overflow off`.*bv-widening: *false"
	NO_FAIL_REGEX REQUIRES bv)

# the width rule
add_repl_test(overflow_cmd-sum_is_exact
	"overflow off. sat <:x>:bv[8] + <:y>:bv[8] = (bv[9]) <:z>:bv[8] && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {254}:bv[8]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-sum_reaches_510
	"overflow off. sat <:x>:bv[8] + <:y>:bv[8] = {510}:bv[9] && <:x> = {255}:bv[8] && <:y> = {255}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-cast_down_wraps
	"overflow off. sat (bv[8]) (<:x>:bv[8] + <:y>:bv[8]) = <:z>:bv[8] && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {254}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-on_wraps
	"overflow on. sat <:x>:bv[8] + <:y>:bv[8] = <:z>:bv[8] && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {254}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-mixed_widths_refused
	"overflow off. sat x:bv[8] + y:bv[8] = z:bv[8]"
	"the sides of `x:bv\\[8\\]\\+y:bv\\[8\\] = z:bv\\[8\\]` have widths 9 and 8[.].*Write `\\(bv\\[8\\]\\) \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\) = z:bv\\[8\\]` to compare modulo 2\\^8, or `x:bv\\[8\\]\\+y:bv\\[8\\] = \\(bv\\[9\\]\\) z:bv\\[8\\]` to compare exactly"
	${_err} REQUIRES bv)
# the suggested widening cast takes the whole side, and the suggestion is
# accepted as written
add_repl_test(overflow_cmd-exact_hint_widens_the_whole_side
	"overflow off. sat x:bv[4] * y:bv[4] = z:bv[4] + w:bv[4]"
	"or `x:bv\\[4\\]\\*y:bv\\[4\\] = \\(bv\\[8\\]\\) \\(z:bv\\[4\\]\\+w:bv\\[4\\]\\)` to compare exactly"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-exact_hint_is_well_typed
	"overflow off. sat <:x>:bv[4] * <:y>:bv[4] = (bv[8]) (<:z>:bv[4] + <:w>:bv[4])"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|have widths" REQUIRES bv)
add_repl_test(overflow_cmd-interval_widths_refused
	"overflow off. n x:bv[8] <= y:bv[9] <= z:bv[8]"
	"Incompatible type information in y, expected :bv\\[8\\], found :bv\\[9\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-boolean_widths_refused
	"overflow off. n x:bv[8] | y:bv[9] = z:bv[8]"
	"Incompatible type information in y, expected :bv\\[8\\], found :bv\\[9\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-untyped_constant_refused
	"overflow off. n x:bv[8] + {3} = z:bv[9]"
	"the width of `[{] 3 [}]` is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-untyped_constant_typed_by_position
	"overflow off. n x:bv[8] & {3} = z:bv[8]" "%1: [^\n]*[{] 3 [}]:bv\\[8\\][^\n]*[\r\n]"
	REQUIRES bv)
# The widest bitvector type is the only cap: 1600 bits, which bv-max-width
# 1024 refused, is computed, and a term that needs more than 65535 is refused.
add_repl_test(overflow_cmd-width_past_the_old_cap_accepted
	"overflow off. sat <:x>:bv[800] * <:y>:bv[800] = <:z>:bv[1600] && <:x> = {3}:bv[800] && <:y> = {5}:bv[800] && <:z> = {15}:bv[1600]"
	"%1: T[\r\n]" FAIL_REGEX "over the" REQUIRES bv)
add_repl_test(overflow_cmd-width_cap_refused
	"overflow off. n x:bv[65535] << {1}"
	"over the widest bitvector type \\(width 65535\\)" ${_err} REQUIRES bv)
# a difference can be negative: it is signed, and no bv
add_repl_test(overflow_cmd-difference_is_signed
	"overflow off. n x:bv[8] - y:bv[8] = z:bv[9]"
	"have types int\\[9\\] and bv\\[9\\]" ${_err} REQUIRES bv)
# every operand of an arithmetic operator is a bitvector, also when the
# result's type comes from another member of the atom
add_repl_test(overflow_cmd-sbf_factor_refused
	"overflow off. sat x:sbf * {2}:bv[2] = {2}:bv[2]"
	"The type :sbf has no arithmetic operations" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-sbf_divisor_refused
	"overflow off. sat {2}:bv[2] / x:sbf = {1}:bv[2]"
	"The type :sbf has no arithmetic operations|Incompatible type information in x"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-bv_factor_accepted
	"overflow off. sat <:x>:bv[1] * {2}:bv[2] = {2}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|Incompatible|arithmetic"
	REQUIRES bv)
# Shifts: only by a written constant for now, `<<` and
# `>>` alike; `x << {k}` is k bits wider, `x >> {k}` keeps the width.
add_repl_test(overflow_cmd-shift_left_by_a_constant
	"overflow off. sat <:x>:bv[3] << {2} = {28}:bv[5] && <:x> = {7}:bv[3]" "%1: T[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-shift_right_by_a_constant
	"overflow off. sat <:x>:bv[8] >> {2} = {63}:bv[8] && <:x> = {255}:bv[8]" "%1: T[\r\n]"
	REQUIRES bv)
# Seven places discard both bits of every x, but the name still needs a binder.
add_repl_test(overflow_cmd-shift_right_past_the_width
	"overflow off. valid all x:bv[2] x >> {7} = 0" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_right_past_the_width_keeps_the_free_name
	"overflow off. valid x:bv[2] >> {7} = 0" "x is a free variable" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_left_typed_amount
	"overflow off. sat <:x>:bv[8] << {3}:bv[8] = {2040}:bv[11] && <:x> = {255}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_variable_refused
	"overflow off. n x:bv[8] << y:bv[8] = z:bv[8]"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_variable_under_a_cast_refused
	"overflow off. n (bv[16]) (x:bv[8] << y:bv[8]) = z:bv[16]"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_right_by_a_variable_refused
	"overflow off. n x:bv[8] >> y:bv[16] = 0"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_stream_refused
	"overflow off. sat always o1[t]:bv[8] = (bv[8]) (i1[t]:bv[8] << i2[t]:bv[8])"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_call_refused
	"overflow off. f(a:bv[8]) := a. n (bv[8]) (x:bv[8] << f({1}:bv[8])) = x"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_quantified_variable_refused
	"overflow off. n (fex y:bv[8] ((bv[8]) (x:bv[8] << y))) = x"
	"only a constant amount is supported for now" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_cast_constant_refused
	"overflow off. valid (bv[8]) (x:bv[8] << (bv[8]) {256}:bv[16]) = x"
	"Write the amount as one number" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_constant_sum_refused
	"overflow off. sat (bv[4]) (1:bv[1] << (1:bv[1] + 1:bv[1])) = {4}:bv[4]"
	"Write the amount as one number" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_variable_under_on_unchanged
	"n (bv[16]) (x:bv[8] << y:bv[8]) = z:bv[16]"
	"%1: z = [(]bv\\[16\\][)] [(]x(:bv\\[8\\])?<<y(:bv\\[8\\])?[)][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-term_quantifier
	"overflow off. normalize G ((fall x (o1[t]:bv[8] & x:bv[8])) = {0}:bv[8])."
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-valid_off
	"overflow off. valid all x:bv[8] ((bv[9]) x <= x + x)" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-valid_on
	"overflow on. valid all x:bv[8] (x <= x + x)" "%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-solve_exact_product
	"overflow off. solve x:bv[8] * {16}:bv[8] = {0}:bv[16] && x != {0}:bv[8]"
	"no solution" REQUIRES bv)
# A result prints as the width rule reads it: the casts the rule adds to
# the operands are left out, as the rule adds them again when the text is
# read back (printed, `(bv[9]) x+(bv[9]) y` would be a sum of 10 bits).
add_repl_test(overflow_cmd-normalize_prints_what_reads_back
	"overflow off. n x:bv[8] + y:bv[8] = (bv[9]) z:bv[8]"
	"%1: \\(bv\\[9\\]\\) z:bv\\[8\\] = x:bv\\[8\\]\\+y:bv\\[8\\][\r\n]"
	FAIL_REGEX "\\(bv\\[9\\]\\) [xy]" REQUIRES bv)
add_repl_test(overflow_cmd-normalize_folds_at_the_width
	"overflow off. n {16}:bv[8] * {16}:bv[8] <= {200}:bv[16]" "%1: F[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-normalize_folds_the_sum
	"overflow off. n {200}:bv[8] + {100}:bv[8]" "%1: [{] 300 [}]:bv\\[9\\]"
	REQUIRES bv)
add_repl_test(overflow_cmd-normalize_twice
	"overflow off. n x:bv[8] * y:bv[8] <= (bv[16]) z:bv[8]. n %1"
	"%1: \\(bv\\[16\\]\\) z(:bv\\[8\\])? !< x(:bv\\[8\\])?\\*y(:bv\\[8\\])?[^%]*%1: \\(bv\\[16\\]\\) z(:bv\\[8\\])? !< x(:bv\\[8\\])?\\*y(:bv\\[8\\])?"
	REQUIRES bv)
# The printed result reads back under `overflow off` at its widths, and `n`
# of it prints it again: no cast is added on each round. A constant folded
# from a cast of an operand prints at the width that gives the operator its
# own. The read-back is the same value as the first result, which the
# history holds once: it prints as %1 again.
add_repl_test(overflow_cmd-normalize_of_the_printed_result
	"overflow off. n (bv[8]) (x:bv[8] + y:bv[8]) = z:bv[8]. n z = (bv[8]) (x:bv[8]+y:bv[8])"
	"%1: z = \\(bv\\[8\\]\\) \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\)[\r\n].*%1: z = \\(bv\\[8\\]\\) \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\)[\r\n]"
	FAIL_REGEX "bv\\[10\\]|%2:" REQUIRES bv)
add_repl_test(overflow_cmd-folded_constant_operand_reads_back
	"overflow off. n x:bv[8] + y:bv[8] = (bv[9]) z:bv[8] && x = {200}:bv[8]. n x = {200}:bv[8] && (bv[9]) z:bv[8] = y:bv[8]+{200}:bv[8]"
	"%1: [^\r\n]*\\(bv\\[9\\]\\) z:bv\\[8\\] = y:bv\\[8\\]\\+[{] 200 [}]:bv\\[8\\].*%1: [^\r\n]*\\(bv\\[9\\]\\) z:bv\\[8\\] = y:bv\\[8\\]\\+[{] 200 [}]:bv\\[8\\]"
	FAIL_REGEX "have widths|%2:" REQUIRES bv)
add_repl_test(overflow_cmd-folded_constant_factor_reads_back
	"overflow off. n x:bv[4] * y:bv[4] = (bv[8]) z:bv[4] && y = {3}:bv[4]"
	"%1: [^\r\n]*[{] 3 [}]:bv\\[4\\]\\*x:bv\\[4\\] = \\(bv\\[8\\]\\) z:bv\\[4\\]"
	FAIL_REGEX "[{] 3 [}]:bv\\[8\\]" REQUIRES bv)
# control: under `overflow on` the casts written in the input are printed
add_repl_test(overflow_cmd-written_casts_printed_under_on
	"n (bv[9]) x:bv[8] + (bv[9]) y:bv[8] = z:bv[9]"
	"%1: [^\r\n]*\\(bv\\[9\\]\\) x(:bv\\[8\\])?\\+\\(bv\\[9\\]\\) y(:bv\\[8\\])?"
	REQUIRES bv)
add_repl_test(overflow_cmd-instantiate_then_normalize
	"overflow off. n x:bv[8] + y:bv[8] = (bv[9]) z:bv[8]. i %1 [x / {255}:bv[8], y / {255}:bv[8], z / {254}:bv[8]]. n %"
	"%2: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-realizable_exact
	"overflow off. realizable always (o1[t]:bv[8] = {1}:bv[8] && i1[t]:bv[8] * {2}:bv[8] >= (bv[16]) i1[t]:bv[8])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-realizable_on_wraps
	"overflow on. realizable always (o1[t]:bv[8] = {1}:bv[8] && i1[t]:bv[8] * {2}:bv[8] >= i1[t]:bv[8])"
	"%1: F[\r\n]" REQUIRES bv)
# widths learned in another atom, also backward through a product
add_repl_test(overflow_cmd-width_from_another_atom
	"overflow off. sat <:x> + {1}:bv[8] = <:y> && <:x> = {3}:bv[8] && <:y> = {4}:bv[9]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-width_back_through_a_product
	"overflow off. sat ex x (<:y>:bv[16] = x * {2}:bv[8] && x = {200}:bv[8]) && <:y> = {400}:bv[16]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-variable_annotated_elsewhere_in_the_atom
	"overflow off. sat <:x>:bv[8] + <:x> = (bv[9]) <:x> && <:x> = {0}:bv[8]" "%1: T[\r\n]" REQUIRES bv)
# a cast has its width without arithmetic beside it too: `(bv) a` is as
# wide as `a`, `(bv[n]) a` is n bits wide, at most the widest bitvector type
add_repl_test(overflow_cmd-cast_side_width_refused
	"overflow off. sat (bv) x:bv[1] = {1}:bv[2]"
	"Incompatible type information in .*expected :bv\\[1\\], found :bv\\[2\\]"
	${_err} REQUIRES bv)
# 2000 bits, which bv-max-width 1024 refused, is a width like any other
add_repl_test(overflow_cmd-cast_width_past_the_old_cap_accepted
	"overflow off. sat (bv[2000]) <:x>:bv[1] = <:y>"
	"%1: T[\r\n]" FAIL_REGEX "over the" REQUIRES bv)
add_repl_test(overflow_cmd-cast_side_width_accepted
	"overflow off. valid (bv[2]) <:x>:bv[1] != {2}:bv[2]. sat (bv) <:x>:bv[1] = {1}:bv[1]"
	"%[0-9]+: T[\r\n][^%]*%[0-9]+: T[\r\n]"
	FAIL_REGEX "%[0-9]+: F|Error|Incompatible|over the cap" REQUIRES bv)
# the operand of a cast typed by another atom
add_repl_test(overflow_cmd-cast_operand_typed_by_another_atom
	"overflow off. sat (bv[8]) <:x> = <:y>:bv[8] && <:x> = {1}:bv[4]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|Incompatible|not determined"
	REQUIRES bv)
# division, remainder and right shift keep what they must
add_repl_test(overflow_cmd-division_by_a_wider_divisor
	"overflow off. sat <:x>:bv[8] / <:y>:bv[16] = {1}:bv[8] && <:x> = {255}:bv[8] && <:y> = {256}:bv[16]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-remainder_has_the_divisor_width
	"overflow off. sat <:x>:bv[16] % <:y>:bv[8] = {44}:bv[8] && <:x> = {300}:bv[16] && <:y> = {128}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-min_takes_the_wider
	"overflow off. sat min(<:x>:bv[8], <:y>:bv[16]) = {300}:bv[16] && <:x> = {255}:bv[8]"
	"%1: F[\r\n]" REQUIRES bv)
# a cast of the untyped 0 inside arithmetic: `(bv[8]) 0` is 8 bits wide,
# `(bv) 0` as wide as 0, the zero of what it meets
add_repl_test(overflow_cmd-cast_of_zero_in_a_sum
	"overflow off. sat <:x>:bv[8] + (bv[8]) 0 = {256}:bv[9]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|Error|not determined|have widths"
	REQUIRES bv)
add_repl_test(overflow_cmd-cast_of_zero_in_a_sum_width
	"overflow off. sat <:x>:bv[8] + (bv[8]) 0 = {255}:bv[9]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|not determined|have widths"
	REQUIRES bv)
add_repl_test(overflow_cmd-bare_cast_of_zero_in_a_sum
	"overflow off. sat <:x>:bv[8] + (bv) 0 = {255}:bv[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|not determined|have widths"
	REQUIRES bv)
# `(bv) a` is as wide as `a`, and `0 / y` as wide as 0: the cast is the zero
# of what it meets, as `x:bv[2] * (0 / y:bv[3])` is, whether the width of y
# is known when the cast is read or only from a later atom
add_repl_test(overflow_cmd-bare_cast_of_a_zero_quotient
	"overflow off. sat x:bv[2] * (bv) (0 / y:bv[3]) = z:bv[3]"
	"have widths 2 and 3" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-bare_cast_of_a_zero_quotient_typed_later
	"overflow off. sat <:x>:bv[8] + (bv) (0 / <:y>) = {255}:bv[8] && <:y> = {1}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|not determined|have widths"
	REQUIRES bv)
# The cast leaves a choice at y = 0.
add_repl_test(overflow_cmd-bare_cast_of_a_zero_quotient_zero_divisor
	"overflow off. sat <:x>:bv[8] + (bv) (0 / <:y>) = {255}:bv[8] && <:y> = {0}:bv[3]"
	"the divisor can be 0" ${_err} REQUIRES bv)

# A block keeps the mode it is written in.
add_repl_test(overflow_cmd-constant_off_in_on_session
	"n { overflow off. all x:bv[8] ((bv[9]) x <= x + x) }:tau" "%1: 1[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-constant_on_in_off_session
	"overflow off. n { overflow on. all x:bv[8] (x <= x + x) }:tau" "%1: 0[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-constant_takes_the_session_mode
	"overflow off. n { all x:bv[8] ((bv[9]) x <= x + x) }:tau" "%1: 1[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-definition_off_used_on
	"overflow off. h(a:bv[8], b:bv[8]) := a + b > (bv[9]) a. overflow on. valid all x:bv[8] all y:bv[8] (y != {0}:bv[8] -> h(x, y))"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-definition_on_used_off
	"overflow on. h(a:bv[8], b:bv[8]) := a + b > a. overflow off. valid all x:bv[8] all y:bv[8] (y != {0}:bv[8] -> h(x, y))"
	"%1: F[\r\n]" REQUIRES bv)
# an entry stands for its text: typed out under `overflow off`, the sum of two
# numbers of 8 bits has 9
add_repl_test(overflow_cmd-history_on_used_off
	"n <:x>:bv[8] + <:y>:bv[8] = <:z>:bv[8]. overflow off. sat (%1) && <:x> = {255}:bv[8] && <:y> = {1}:bv[8] && <:z> = {0}:bv[8]"
	"have widths (9 and 8|8 and 9)" FAIL_REGEX "%2:|holds arithmetic" REQUIRES bv)
add_repl_test(overflow_cmd-history_off_used_off
	"overflow off. n <:x>:bv[8] + <:y>:bv[8] = <:z>:bv[9]. sat (%1) && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {510}:bv[9]"
	"%2: T[\r\n]" REQUIRES bv)
# a width nobody gives under a cast: the message names the member, not
# the whole atom
add_repl_test(overflow_cmd-undetermined_cast_operand_named
	"overflow off. sat ((bv[8]) x) + {1}:bv[8] = y:bv[9]"
	"the width of `x` in .* is not determined" ${_err} REQUIRES bv)

# Functions: a function is a Boolean function, of one
# type for its result and its parameters, and under `overflow off` it cannot
# do arithmetic (a present limitation); a predicate is a formula, typed as
# any other, arithmetic included.
add_repl_test(overflow_cmd-function_arithmetic_refused
	"overflow off. f(a:bv[8]) := a * a"
	"under overflow off a function cannot do arithmetic" FAIL_REGEX "\\[1\\] f"
	REQUIRES bv)
add_repl_test(overflow_cmd-function_arithmetic_in_a_cast_refused
	"overflow off. f(x:bv[8]) := (bv[8]) (x + {1}:bv[4])"
	"under overflow off a function cannot do arithmetic" FAIL_REGEX "\\[1\\] f"
	REQUIRES bv)
# a head holding a term is refused before its arithmetic is looked at: a
# definition takes only variables as its arguments
add_repl_test(overflow_cmd-function_head_pattern_arithmetic_refused
	"overflow off. f({255}:bv[8]+{1}:bv[8]) := {1}:bv[8]"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments" FAIL_REGEX "\\[1\\] f"
	REQUIRES bv)
add_repl_test(overflow_cmd-function_division_refused
	"overflow off. f(y:bv[8]) := {5}:bv[8] % y"
	"under overflow off a function cannot do arithmetic" FAIL_REGEX "\\[1\\] f"
	REQUIRES bv)
add_repl_test(overflow_cmd-function_head_type_types_the_parameter
	"overflow off. f(x):bv[8] := x'. n f({1}:bv[8])"
	"%1: [{] 254 [}]:bv\\[8\\]" REQUIRES bv)
add_repl_test(overflow_cmd-function_one_type_argument_wider
	"overflow off. f(x):bv[8] := x'. n f({1}:bv[9])"
	"expected :bv\\[8\\], found :bv\\[9\\]" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-function_one_type_argument_narrower
	"overflow off. f(a:bv[16]) := a. n f({1}:bv[8])"
	"expected :bv\\[16\\], found :bv\\[8\\]" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-function_min_max_keep_the_type
	"overflow off. f(x:bv[8], y:bv[8]) := max(x, y). n f({3}:bv[8], {5}:bv[8])"
	"%1: [{] 5 [}]:bv\\[8\\]" REQUIRES bv)
add_repl_test(overflow_cmd-function_arithmetic_under_on_unchanged
	"f(x:bv[8]) := x + x. n f({255}:bv[8])" "%1: [{] 254 [}]:bv\\[8\\]"
	REQUIRES bv)
add_repl_test(overflow_cmd-function_from_on_used_off
	"f(x:bv[8]) := x + x. overflow off. n f({255}:bv[8]) = {254}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-predicate_does_arithmetic
	"overflow off. p(a:bv[8], r:bv[16]) := a * a = r. sat p({255}:bv[8], {65025}:bv[16])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-predicate_with_a_cast
	"overflow off. p(x:bv[8], r:bv[8]) := (bv[8]) (x + {1}:bv[4]) = r. sat p({255}:bv[8], {0}:bv[8])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-predicate_divisor_zero
	"overflow off. p(y:bv[8], r:bv[8]) := {5}:bv[8] % y = r. sat p({0}:bv[8], {5}:bv[8])"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-predicate_divisor_nonzero
	"overflow off. p(y:bv[8], r:bv[8]) := {5}:bv[8] % y = r. sat p({2}:bv[8], {1}:bv[8])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-predicate_divisor_zero_from_off_used_on
	"overflow off. p(y:bv[8], r:bv[8]) := {5}:bv[8] % y = r. overflow on. sat p({0}:bv[8], {5}:bv[8])"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-function_width_from_a_call
	"overflow off. f(a:bv[8]) := a. n f(x:bv[8]) + y:bv[8] = z:bv[9]"
	"%1: z = x:bv\\[8\\]\\+y:bv\\[8\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-argument_wider_than_parameter
	"overflow off. f(a:bv[8]) := a. n f(x:bv[8] + y:bv[8]) = z:bv[8]"
	"the argument `x:bv\\[8\\]\\+y:bv\\[8\\]` has width 9, but the parameter of f has width 8"
	${_err} REQUIRES bv)

# Neither the comparison nor its negation covers zero.
add_repl_test(overflow_cmd-division_by_zero_refused
	"overflow off. sat <:y>:bv[8] = 0 && <:x>:bv[8] / <:y> = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-division_by_zero_negation_refused
	"overflow off. sat <:y>:bv[8] = 0 && !(<:x>:bv[8] / <:y> = 0)"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-division_by_nonzero_unchanged
	"overflow off. sat <:x>:bv[8] / {2}:bv[8] = {3}:bv[8] && <:x> = {7}:bv[8]" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-remainder_by_zero_under_on
	"sat <:y>:bv[8] = 0 && <:x>:bv[8] % <:y> = <:x>" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-remainder_by_untyped_zero
	"overflow off. sat {5}:bv[8] % 0 = {5}:bv[8]"
	"the divisor can be 0" ${_err} REQUIRES bv)

# ---- first review --------------------------------------------------------
# a head type is the result type; a parameter without a type is an error
# In review1_function_with_arithmetic and review1_body_with_a_cast (and
# review2_head_pattern_with_arithmetic, review2_parameter_order) the
# definition does not type, and the call after it runs as on a line of its
# own: f is undefined there, so the call is printed (`%1: f(1:bv[8])`).
add_repl_test(overflow_cmd-review1_function_with_arithmetic
	"overflow off. f(x):bv[8] := x + x. n f({255}:bv[8])"
	"under overflow off a function cannot do arithmetic.*%1: f\\(1:bv\\[8\\]\\)[\r\n]"
	FAIL_REGEX "%2:" REQUIRES bv)
add_repl_test(overflow_cmd-review1_body_with_a_cast
	"overflow off. f(x:bv[8]) := (bv[8]) (x + {1}:bv[4]). n f({255}:bv[8])"
	"under overflow off a function cannot do arithmetic.*%1: f\\(1:bv\\[8\\]\\)[\r\n]"
	FAIL_REGEX "%2:" REQUIRES bv)
add_repl_test(overflow_cmd-review1_argument_of_no_width
	"overflow off. f(x:bv[8]) := x. n f({200}+{100})"
	"the width of `[{] 200 [}]` is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_fallback_wider_than_the_function
	"overflow off. g[0](x:bv[2]) := {0}:bv[2]. g[n](x:bv[2]) := g[n-1](x:bv[2])'. normalize (g({1}:bv[2]) fallback ({3}:bv[2]+{1}:bv[2])) = {0}:bv[2]."
	"has width 3, but its position needs width 2" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_bare_cast_mixed_widths
	"overflow off. valid ((bv) {200}:bv[8]) + {100}:bv[8] = {44}:bv[8]"
	"have widths 9 and 8" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_bare_cast_keeps_the_width
	"overflow off. valid ((bv) {200}:bv[8]) + {100}:bv[8] = {300}:bv[9]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_term_quantifier_binder_width
	"overflow off. n fex x:bv[8] (x * y:bv[8])"
	"has width 16, but its position needs width 8" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_binders_in_separate_scopes
	"overflow off. sat (ex x (x = {42}:bv[8])) && (ex x (x = {1000}:bv[16]))"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_long_inference_chain
	"overflow off. sat <:x1> = <:x2> && <:x2> = <:x3> && <:x3> = <:x4> && <:x4> = <:x5> && <:x5> = <:x6> && <:x6> = <:x7> && <:x7> = <:x8> && <:x8> = <:x9> && <:x9> = <:x10> && <:x10> = {5}:bv[8] && <:x1> + {1}:bv[8] = {6}:bv[9]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_heads_differ_in_offsets
	"overflow off. f[0](b:bv[16]) := b. f(a:bv[8]) := a. n f[0]({1}:bv[16]) = {1}:bv[16]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_boolean_term_of_constants
	"overflow off. n x:bv[8] & ({1} | {2}) = y:bv[8]"
	"%1: [^\n]*[{] 3 [}]:bv\\[8\\][^\n]*[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_invalid_width
	"overflow off. n x:bv[65536] = {5}:bv[8]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[65536\\]\\)" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_plus_zero_is_identity
	"overflow off. valid <:x>:bv[8] + 0 = <:x>" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_zero_operands
	"overflow off. valid <:x>:bv[8] * 0 = 0 && (<:x>:bv[8] | 0) = <:x> && (<:x>:bv[8] & 0) = 0"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_zero_shift_has_no_type
	"overflow off. n 0 << {3}" "is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_zero_minus_zero
	"overflow off. valid all x:bv[8] (0 - 0 = x <-> x = 0)" "%1: T[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-review1_remainder_by_zero_alone
	"overflow off. n {5}:bv[8] % 0" "divides by 0, so it has no value"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_history_in_a_formula
	"overflow off. n <:x>:bv[8] + <:y>:bv[8] = (bv[9]) <:z>:bv[8]. sat (%1) && T"
	"%2: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review1_lowered_text_is_typed_again
	"overflow off. n (bv[9]) x:bv[8]+(bv[9]) y:bv[8] = (bv[9]) z:bv[8]"
	"have widths 10 and 9" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review1_instantiation_out_of_domain
	"overflow off. n x:bv[8]+y:bv[8] = {511}:bv[9]. i %1 [x / {511}:bv[9], y / {0}:bv[8]]"
	"Substitution rejected: the result is not well-typed"
	FAIL_REGEX "%2:" REQUIRES bv)
add_repl_test(overflow_cmd-review1_inferred_tau_constant_on_the_line
	"overflow off. n { all x:bv[8] (x+x >= x+{0}:bv[8]) } = 1:tau"
	"%1: T[\r\n]" REQUIRES bv)

# ---- second review ---------------------------------------------------------
# a head holding a term is refused, and only its own command stops: no
# definition of f is stored, so the call after it stays a call and does not
# match the head ({255}+{1} is 0 under overflow off) to become T
add_repl_test(overflow_cmd-review2_head_pattern_with_arithmetic
	"overflow off. f({255}:bv[8]+{1}:bv[8]) := {1}:bv[8]. normalize f({0}:bv[8]) = {1}:bv[8]"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments.*%1: f\\(0:bv\\[8\\]\\) = \\{ 1 \\}:bv\\[8\\][\r\n]"
	FAIL_REGEX "%[0-9]+: [TF][\r\n]|%2:" REQUIRES bv)
# in the next one the definition does not type, and the call after it runs
# (see review1_function_with_arithmetic)
add_repl_test(overflow_cmd-review2_parameter_order
	"overflow off. f(x,y:bv[8]) := (bv[8]) (x+x). n f({255}:bv[8],0)"
	"under overflow off a function cannot do arithmetic.*%1: f\\(1:bv\\[8\\], 0\\)[\r\n]"
	FAIL_REGEX "%2:" REQUIRES bv)
add_repl_test(overflow_cmd-review2_parameter_type_from_the_body
	"overflow off. f(x) := x & {255}:bv[8]. normalize f({200}:bv[8]+{100}:bv[8])=f({44}:bv[8])"
	"has width 9, but the parameter of f has width 8" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_predicate_fallback_argument
	"overflow off. p(x:bv[2]) := x=0. g[0](x:bv[2]) := T. g[n](x:bv[2]) := !g[n-1](x:bv[2]). normalize g({1}:bv[2]) fallback p({3}:bv[2]+{1}:bv[2])"
	"has width 3, but its position needs width 2" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_fixed_point_call
	"overflow off. g[0](x:bv[8]) := x. g[n](x:bv[8]) := g[n-1](x). n g({1}:bv[8])+{1}:bv[8]"
	"%1: [{] 2 [}]:bv\\[9\\]" REQUIRES bv)
add_repl_test(overflow_cmd-review2_same_constant_two_modes
	"n { all x:bv[8] (x+x >= x+{0}:bv[8]) } = 1:tau. overflow off. n { all x:bv[8] (x+x >= x+{0}:bv[8]) } = 1:tau"
	"%1: F[\r\n].*%2: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review2_compound_substitution
	"overflow off. n (bv[9]) (x:bv[8]') = {511}:bv[9]. s %1 [x:bv[8]' / {511}:bv[9]]"
	"Substitution rejected: the result is not well-typed" FAIL_REGEX "%2:"
	REQUIRES bv)
add_repl_test(overflow_cmd-review2_largest_cap
	"set bv-max-width 18446744073709551615. overflow off. sat {128}:bv[8] << 1:bv[2] = {1024}:bv[11]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review2_complements_of_zero
	"overflow off. valid (0 !& 0) = 1:bv[8]. valid (0 & 0)' = 1:bv[8]. valid (0 !| 0) = 1:bv[8]. valid (0 !^ 0) = 1:bv[8]"
	"%1: T.*%1: T.*%1: T.*%1: T" REQUIRES bv)
add_repl_test(overflow_cmd-review2_zero_sum_has_no_type
	"overflow off. n 0 + 0" "is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_division_by_zero_alone
	"overflow off. n {5}:bv[8] / 0" "divides by 0, so it has no value"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_term_quantifier_of_zero
	"overflow off. n (fex x:bv[8] 0) = {0}:bv[16]"
	"Incompatible type information in x" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_definition_parameter_scope
	"overflow off. p(x:bv[8]) := x = {0}:bv[8]. sat <:x> = {256}:bv[16]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review2_alternating_binders
	"overflow off. sat ex x ((x+0={1}:bv[8]) && ex y (x=y && ex x (x=y && ex y (x=y && ex x (x=y && ex y (x=y && y={1}:bv[8]))))))"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review2_quantifier_body_cast_down
	"overflow off. n fex x:bv[8] ((bv[8]) ((bv[16]) x:bv[8] * (bv[16]) y:bv[8]))"
	"%1: fex b1:bv\\[8\\] \\(bv\\[8\\]\\) \\(" REQUIRES bv)
add_repl_test(overflow_cmd-review2_quantifier_body_wider_than_binder
	"overflow off. n fex x:bv[16] ((bv[16]) ((bv[8]) x:bv[16]) * (bv[16]) y:bv[8])"
	"has width 32, but its position needs width 16" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review2_history_off_round_trip
	"overflow off. n <:x>:bv[8] + <:y>:bv[8] = <:z>:bv[9]. sat (%1) && <:x> = {255}:bv[8] && <:y> = {255}:bv[8] && <:z> = {510}:bv[9]"
	"%2: T[\r\n]" REQUIRES bv)

# ---- third review ---------------------------------------------------------
add_repl_test(overflow_cmd-review3_identity_without_width
	"overflow off. f(x) := x. n f(({127}:bv[8]+{64}:bv[8])') = f({32}:bv[8]+{32}:bv[8]) && x:bv[8] = {0}:bv[8]"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review3_complement_factors_have_no_width
	"overflow off. valid (0 !& 0) * (0 !& 0) = {1}:bv[8]"
	"is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_directive_on_the_same_line
	"overflow off. overflow on. valid <:x>:bv[8]+<:x>:bv[8] = <:x>:bv[8]" "%1: F[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-review3_function_divisor_zero
	"overflow off. f(y:bv[8]) := {5}:bv[8] % y. sat f({0}:bv[8]) = {5}:bv[8]"
	"under overflow off a function cannot do arithmetic" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_indexed_function_divisor_zero
	"overflow off. f[0](y:bv[8]) := {5}:bv[8] % y. sat f[0]({0}:bv[8]) = {5}:bv[8]"
	"under overflow off a function cannot do arithmetic" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_predicate_argument_divisor_zero
	"overflow off. p(y:bv[8]) := y = {5}:bv[8]. sat p({5}:bv[8] % 0)"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_predicate_argument_divisor_zero_negated
	"overflow off. p(y:bv[8]) := y = {5}:bv[8]. sat !p({5}:bv[8] % 0)"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_undefined_history_entry
	"overflow off. n {5}:bv[8] % 0. n x:bv[8] = {5}:bv[8]. i %2 [x / %1]"
	"divides by 0, so it has no value" FAIL_REGEX "%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review3_predicate_kept_from_on
	"p(x:bv[8],y:bv[8]) := x%y=x. overflow off. valid p({5}:bv[8],{0}:bv[8])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review3_divisor_bound_by_a_term_quantifier
	"overflow off. sat ex y:bv[8] (y = 0 && (fex y:bv[8] (0:bv[8] % y)) = 0:bv[8])"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_divisor_bound_by_a_term_quantifier_2
	"overflow off. sat ex y:bv[8] (y = 0 && !((fex y:bv[8] (0:bv[8] % y)) = 0:bv[8]))"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_shifted_zero_has_no_type
	"overflow off. valid (0 << {9}:bv[8]) = 0" "is not determined" ${_err}
	REQUIRES bv)
add_repl_test(overflow_cmd-review3_shifted_zero_needs_its_width
	"overflow off. valid (0 << {9}:bv[8]) = {0}:bv[8]" "have widths 9 and 8"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review3_shift_of_a_constant
	"overflow off. n {3}:bv[8] << {2}" "%1: [{] 12 [}]:bv\\[10\\]" REQUIRES bv)
add_repl_test(overflow_cmd-review3_no_mark_in_messages
	"overflow off. n {bogus} = 1:tau" "Unable to parse [{] bogus [}] as a constant of type tau"
	${_err} REQUIRES bv)

# ---- off-mode counterparts of the bitvector findings of the review of
# Fix F1 of a review: the widths are decided once, by type
# inference, and carried on the typed tree as casts
add_repl_test(overflow_cmd-c04_02_or_with_complement_of_a_sum
	"overflow off. sat ex x (((x:bv[8] + x) | (x + x)') > {255}:bv[9])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c04_02_xor_with_complement_of_a_sum
	"overflow off. sat ex x (((x:bv[8] + x) ^ (x + x)') > {255}:bv[9])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c06_01_qelim_is_exact
	"overflow off. qelim ex x:bv[8] (x + {1}:bv[8] = {0}:bv[9])" "%1: F[\r\n]"
	REQUIRES bv)
# A quantifier may stay (the sum has casts, which the elimination does not
# put in the place of a variable of an order atom), but the sum has 9 bits.
add_repl_test(overflow_cmd-c06_01_qelim_keeps_the_sum_exact
	"overflow off. qelim ex x:bv[9] (x = y:bv[8] + z:bv[8] && x > {5}:bv[9])"
	"%1: [^\r\n]*[yz]:bv\\[8\\]\\+[yz]:bv\\[8\\][^\r\n]*[{] [56] [}]:bv\\[9\\]|%1: [{] 5 [}]:bv\\[9\\] < [yz]:bv\\[8\\]\\+[yz]"
	FAIL_REGEX "%1:[^\r\n]*bv\\[(8|10)\\]\\)|Error" REQUIRES bv)
add_repl_test(overflow_cmd-c21_01_guarded_quotient_valid
	"overflow off. valid all x all y (y != {0}:bv[3] -> (x:bv[3] / y:bv[3]) + {1}:bv[3] >= {1}:bv[4])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c21_01_zero_divisor_constant_and_variable_agree
	"overflow off. valid all x ((x:bv[3] / {0}:bv[3]) + {1}:bv[3] >= {1}:bv[4]). valid all x all y ((x:bv[3] / y:bv[3]) + {1}:bv[3] >= {1}:bv[4])"
	"%1: T.*%1: T" REQUIRES bv)
add_repl_test(overflow_cmd-c22_01_and_over_a_sum_terminates
	"overflow off. n (x:bv[8] + y:bv[8]) & { 15 }:bv[9] = z:bv[9]"
	"%1: z = [{] 15 [}]:bv\\[9\\] \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\)[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c22_02_cast_sum_with_a_constant
	"overflow off. sat ex x:bv[8] ((bv[16]) x + { 65535 }:bv[16] < { 10 }:bv[17])"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c22_03_complement_does_not_depend_on_folds
	"overflow off. sat ex x:bv[2] ex y:bv[2] (((x + y) ^ (x + y))' > { 3 }:bv[3]). sat ex x:bv[2] ex y:bv[2] ex s:bv[2] (s = x && ((x + y) ^ (s + y))' > { 3 }:bv[3])"
	"%1: T.*%1: T" REQUIRES bv)
add_repl_test(overflow_cmd-c22_04_zero_divisor_range
	"overflow off. sat ex x:bv[2] ex y:bv[2] (y = { 0 }:bv[2] && x / y + { 1 }:bv[2] = { 0 }:bv[3])"
	"%1: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-c22_04_zero_divisor_range_2
	"overflow off. sat ex x:bv[2] (x / { 0 }:bv[2] + { 1 }:bv[2] > { 3 }:bv[3])"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-c22_08_qelim_and_sat_agree
	"overflow off. qelim ex y:bv[2] ex x:bv[3] (y = { 3 }:bv[2] && x = y + { 3 }:bv[2] && x >= { 1 }:bv[3]). sat ex y:bv[2] ex x:bv[3] (y = { 3 }:bv[2] && x = y + { 3 }:bv[2] && x >= { 1 }:bv[3])"
	"%1: T.*%1: T" REQUIRES bv)
add_repl_test(overflow_cmd-c12_02_realizable_sum_output
	"overflow off. realizable G F (o1[t]:bv[8] + {1}:bv[8] != {1}:bv[9])"
	"%1: T[\r\n]" REQUIRES bv ltlsynt)

# A term 2000 operators deep is typed by the width rule: its depth is the
# input's, and the typer does not take a stack frame per level for it.
string(REPEAT "(" 1999 _deep_open)
string(REPEAT ") + x" 1999 _deep_sums)
add_repl_test(overflow_cmd-deep_sum_typed
	"overflow off. n ${_deep_open}x${_deep_sums} = y"
	"the width of `[xy]` in .* is not determined" ${_err} REQUIRES bv)
string(REPEAT ") | x" 1999 _deep_ors)
add_repl_test(overflow_cmd-deep_disjunction_typed
	"overflow off. n (${_deep_open}x:bv[8]${_deep_ors}) + {1}:bv[8] = y:bv[9]"
	"%1: " FAIL_REGEX "Error|not determined|have widths" REQUIRES bv)

# A chain of 1000 sums of bv[1] is one bit wider at every level, so the width
# rule casts each operand up to its sum's width: the build of the typed term
# goes down the chain with a stack of its own, not a stack frame per level
# (and per cast). The shallow chains keep their exact answers: 1 + 1 + 1 is 3.
# (x + x) + x of bv[1] is 3 bits wide, so it is compared with constants of
# bv[3]; a side of another width is refused (have widths), as everywhere.
string(REPEAT "(" 1000 _cast_open)
string(REPEAT ") + x" 1000 _cast_sums)
add_repl_test(overflow_cmd-deep_cast_chain_typed
	"overflow off. n ${_cast_open}x:bv[1]${_cast_sums} = y:bv[1001]"
	"%1: " FAIL_REGEX "Error|not determined|have widths" REQUIRES bv)
add_repl_test(overflow_cmd-shallow_cast_chain_exact
	"overflow off. sat ex x:bv[1] ((x + x) + x = {3}:bv[3]). sat ex x:bv[1] ((x + x) + x = {4}:bv[3])"
	"%1: T.*%2: F" FAIL_REGEX "Error|not determined|have widths" REQUIRES bv)

# ---- review of 34cb063d4 -------------------------------------------------
# 1. a capture in a stream offset is an index, not a rule pattern: the sum
# beside it is typed by the width rule (3 + 1 is 4, not 0)
# `$k` is a capture: escaped for `bash -c`; the direct argv of a Windows
# host has no shell to unescape it
if(NOT CMAKE_HOST_WIN32)
	add_repl_test(overflow_cmd-review4_capture_in_an_offset
		"overflow off. p[\\$k]() := (bv[3]) ({3}:bv[2] + {1}:bv[2]) = (bv[3]) (0:bv[2] & i1[\\$k]:bv[2]). sat p[0]()"
		"%1: F[\r\n]" REQUIRES bv)
endif()
# exact trees are not widened again by the legacy pass
add_repl_test(overflow_cmd-review4_no_widening_after_exact_typing
	"overflow off. p(x:bv[2],y:bv[2],z:bv[3]) := (x+y)' <= z. overflow on. set bv-widening on. valid all a:bv[2] all b:bv[2] ex c:bv[3] p(a,b,c)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|cannot be on" REQUIRES bv)
add_repl_test(overflow_cmd-review4_no_widening_in_a_constant
	"n { overflow off. all x:bv[2] all y:bv[2] ex z:bv[3] ((x+y)' <= z) }:tau"
	"%1: 1[\r\n]" FLAGS --bv-widening true FAIL_REGEX "%1: 0|cannot be" REQUIRES bv)
# the option is not refused: the exact atoms keep their meaning under it
add_repl_test(overflow_cmd-review4_no_widening_after_a_constant
	"set bv-widening on. n { overflow off. all x:bv[2] all y:bv[2] ex z:bv[3] ((x+y)' <= z) }:tau"
	"%1: 1[\r\n]" FAIL_REGEX "%1: 0|cannot be|Error" REQUIRES bv)
add_repl_test(overflow_cmd-review4_zero_product_has_the_other_width
	"overflow off. valid (0 * {3}:bv[2])' = {15}:bv[4]"
	"has width 2, but its position needs width 4" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_shift_amount_fits_its_type
	"overflow off. n {1}:bv[2] << {4}:bv[2]"
	"Unable to parse [{] 4 [}].*bv\\[2\\]" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_shift_amount_is_a_bitvector
	"overflow off. sat x:bv[2] << 0:sbf = x"
	"a shift amount is a bitvector" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_written_width_out_of_range
	"overflow off. sat x:bv[65536] / {1}:bv[2] = {3}:bv[2]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[65536\\]\\)" ${_err} REQUIRES bv)
# bv-max-width is retired: 2, which refused a term of width 3, changes nothing
add_repl_test(overflow_cmd-review4_retired_cap_changes_nothing
	"set bv-max-width 2. overflow off. sat {3}:bv[3] / {1}:bv[3] = {3}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "over the" REQUIRES bv)
# 2. widths
add_repl_test(overflow_cmd-review4_square_width
	"overflow off. sat <:x> * <:x> = {9}:bv[4]" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review4_term_binder_is_its_own_variable
	"overflow off. sat ex x ((fex x:bv[2] x) + x:bv[3] = {4}:bv[4])" "%1: T[\r\n]"
	REQUIRES bv)
# 3. zero divisors
add_repl_test(overflow_cmd-review4_zero_width_side_at_zero
	"overflow off. sat 0 / {0}:bv[2] = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_zero_width_side_at_zero_2
	"overflow off. sat !(0 / {0}:bv[2] = 0)"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_zero_width_side_at_zero_3
	"overflow off. sat {2}:bv[2] % 0 = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review4_unused_predicate_argument
	"overflow off. p(a:bv[2],b:bv[2]) := T. sat p({2}:bv[2] % 0:bv[2], {1}:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review4_unused_predicate_argument_2
	"overflow off. p(a:bv[2],b:bv[2]) := T. sat p({1}:bv[2], {2}:bv[2] % 0:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review4_cast_keeps_the_undefined_term
	"overflow off. n (bv[2]) ({5}:bv[3] % {0}:bv[3]). n x:bv[2]={1}:bv[2]. i %2 [x / %1]"
	"divides by 0, so it has no value" FAIL_REGEX "%3:" REQUIRES bv)
# 4. history is typed by the mode in force: under `off` a quotient by 0 has no value,
# and nothing here says what holds at a divisor 0
add_repl_test(overflow_cmd-review4_history_division_from_on
	"n <:x>:bv[2]/<:y>:bv[2]={3}:bv[2]. overflow off. sat (%1) && <:y>:bv[2]=0"
	"the divisor can be 0" FAIL_REGEX "%2:|holds arithmetic" REQUIRES bv)
# under `overflow on` a sum of two 2-bit numbers has 2 bits, and z has 3
add_repl_test(overflow_cmd-review4_history_exact_sum_read_under_on
	"overflow off. n <:x>:bv[2]+<:y>:bv[2]=<:z>:bv[3]. overflow on. sat (%1) && <:z>={7}:bv[3]"
	"Incompatible type information" FAIL_REGEX "%2:|holds arithmetic" REQUIRES bv)

# ---- review of 3a19954e1 -------------------------------------------------
add_repl_test(overflow_cmd-review5_unused_argument
	"overflow off. p(y:bv[2]) := T. q(x:bv[2]) := p({2}:bv[2] % x). sat q(0:bv[2])"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review5_dividing_head_pattern_refused
	"overflow off. p({2}:bv[2] % 0:bv[2]) := T"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments" FAIL_REGEX "\\[1\\] p" REQUIRES bv)
add_repl_test(overflow_cmd-review5_shift_amount_spellings
	"overflow off. sat ex x (x:bv[2] << {0x2} = {12}:bv[4] && x = {3}:bv[2]). sat ex x (x:bv[2] << {0b10} = {12}:bv[4] && x = {3}:bv[2])"
	"%1: T.*%1: T" REQUIRES bv)
# a term on its own is its exact value, which needs a width past every type
add_repl_test(overflow_cmd-review5_huge_left_shift_over_the_cap
	"overflow off. n x:bv[2] << {99999999999999999999999}"
	"over the widest bitvector type" ${_err} REQUIRES bv)
# In an atom, a shift by a huge written amount at the top of a sum is past
# every other bit of the atom: the atom is decided with the amount moved
# down (the digit argument of term_typer::shift_digits), here to 5: x << 5 at
# width 7 is 0 exactly when x is
add_repl_test(overflow_cmd-huge_left_shift_atom_decided
	"overflow off. valid <:x>:bv[2] << {99999999999999999999999} = 0 <-> <:x> = 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|over the" REQUIRES bv)
# the amounts move to 6 (2 bits, 2 summands a side, 2 more): x 2^k + y =
# z 2^k + 3 with x = z = 1 holds for y = 3 ...
add_repl_test(overflow_cmd-huge_left_shift_sum_equal
	"overflow off. sat (<:x>:bv[2] << {99999999999999999999999}) + <:y>:bv[2] = (<:z>:bv[2] << {99999999999999999999999}) + {3}:bv[2] && <:x> = {1}:bv[2] && <:z> = {1}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|over the" REQUIRES bv)
# ... and with z = 2 needs y = 2^k + 3, which no 2-bit y is
add_repl_test(overflow_cmd-huge_left_shift_sum_unequal
	"overflow off. sat (<:x>:bv[2] << {99999999999999999999999}) + <:y>:bv[2] = (<:z>:bv[2] << {99999999999999999999999}) + {3}:bv[2] && <:x> = {1}:bv[2] && <:z> = {2}:bv[2]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|Error|over the" REQUIRES bv)
# an order compares the high digits first: x < z makes the left side less
add_repl_test(overflow_cmd-huge_left_shift_sum_order
	"overflow off. valid (<:x>:bv[2] << {99999999999999999999999}) + <:y>:bv[2] < (<:z>:bv[2] << {99999999999999999999999}) + {1}:bv[1] || <:x> >= <:z>"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|over the" REQUIRES bv)
# a product with a huge shift among its factors is at the level of the
# shift, its coefficient the other factors: x 2^k y is 0 exactly when x or
# y is ...
add_repl_test(overflow_cmd-huge_left_shift_under_a_product
	"overflow off. valid ((<:x>:bv[2] << {99999999999999999999999}) * <:y>:bv[2] = 0) <-> (<:x> = 0 || <:y> = 0)"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|over the" REQUIRES bv)
# ... and not for x = 1, y = 3
add_repl_test(overflow_cmd-huge_left_shift_under_a_product_nonzero
	"overflow off. sat (<:x>:bv[2] << {99999999999999999999999}) * <:y>:bv[2] = 0 && <:x> = {1}:bv[2] && <:y> = {3}:bv[2]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|Error|over the" REQUIRES bv)
# two amounts past size_t are compared as the numbers they are, the levels
# k and k - 1: x 2^k = y 2^(k-1) says y = 2 x ...
add_repl_test(overflow_cmd-huge_left_shifts_of_two_amounts_equal
	"overflow off. sat <:x>:bv[2] << {99999999999999999999999} = <:y>:bv[3] << {99999999999999999999998} && <:x> = {1}:bv[2] && <:y> = {2}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|Error|over the" REQUIRES bv)
add_repl_test(overflow_cmd-huge_left_shifts_of_two_amounts_unequal
	"overflow off. sat <:x>:bv[2] << {99999999999999999999999} = <:y>:bv[3] << {99999999999999999999998} && <:x> = {1}:bv[2] && <:y> = {3}:bv[3]"
	"%1: F[\r\n]" FAIL_REGEX "%1: T|Error|over the" REQUIRES bv)
# ... whose sides, of k + 2 and k + 1 bits here, differ in width: a type
# error, which the moved amounts keep, so the width past the widest type
# is the error reported
add_repl_test(overflow_cmd-huge_left_shifts_of_two_amounts
	"overflow off. sat x:bv[2] << {99999999999999999999999} = y:bv[2] << {99999999999999999999998}"
	"over the widest bitvector type" ${_err} REQUIRES bv)
# Even a count too large for a machine word leaves neither bit.
add_repl_test(overflow_cmd-review5_huge_right_shift_is_zero
	"overflow off. valid all x:bv[2] x >> {99999999999999999999999} = 0" "%1: T[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-review5_right_shift_needs_arithmetic
	"overflow off. n x:sbf >> {1}" "has no arithmetic operations" ${_err}
	REQUIRES bv)
# The count need not fit in the two bits that it shifts out.
add_repl_test(overflow_cmd-review5_right_shift_past_the_cap
	"set bv-max-width 2. overflow off. valid all x:bv[2] x >> {4} = 0" "%1: T[\r\n]"
	REQUIRES bv)
# `$k` is a capture: escaped for `bash -c`; the direct argv of a Windows
# host has no shell to unescape it
if(NOT CMAKE_HOST_WIN32)
	add_repl_test(overflow_cmd-review5_capture_in_an_offset_variable_shift
		"overflow off. p[\\$k](x:bv[2],y:bv[2]) := (bv[3]) (x:bv[2] << y:bv[2]) = (bv[3]) (0:bv[2] & i1[\\$k]:bv[2])"
		"only a constant amount is supported for now" FAIL_REGEX "\\[1\\] p"
		REQUIRES bv)
endif()
# `$k` is a capture: escaped for `bash -c`; the direct argv of a Windows
# host has no shell to unescape it
if(NOT CMAKE_HOST_WIN32)
	add_repl_test(overflow_cmd-review5_capture_in_an_offset_constant_shift
		"overflow off. p[\\$k]() := (bv[3]) ({2}:bv[2] << {1}:bv[2]) = (bv[3]) (0:bv[2] & i1[\\$k]:bv[2]). sat p[0]()"
		"%1: F[\r\n]" REQUIRES bv)
endif()
add_repl_test(overflow_cmd-review5_parameter_types_across_a_directive
	"n { f(x:bv[2]) := x. overflow off. f(0) = 0:bv[2] }:tau" "%1: 1[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-review5_long_reverse_chain
	"overflow off. sat <:x70> + {1}:bv[1] = <:x71> && <:x69> + {1}:bv[1] = <:x70> && <:x68> + {1}:bv[1] = <:x69> && <:x67> + {1}:bv[1] = <:x68> && <:x66> + {1}:bv[1] = <:x67> && <:x65> + {1}:bv[1] = <:x66> && <:x64> + {1}:bv[1] = <:x65> && <:x63> + {1}:bv[1] = <:x64> && <:x62> + {1}:bv[1] = <:x63> && <:x61> + {1}:bv[1] = <:x62> && <:x60> + {1}:bv[1] = <:x61> && <:x59> + {1}:bv[1] = <:x60> && <:x58> + {1}:bv[1] = <:x59> && <:x57> + {1}:bv[1] = <:x58> && <:x56> + {1}:bv[1] = <:x57> && <:x55> + {1}:bv[1] = <:x56> && <:x54> + {1}:bv[1] = <:x55> && <:x53> + {1}:bv[1] = <:x54> && <:x52> + {1}:bv[1] = <:x53> && <:x51> + {1}:bv[1] = <:x52> && <:x50> + {1}:bv[1] = <:x51> && <:x49> + {1}:bv[1] = <:x50> && <:x48> + {1}:bv[1] = <:x49> && <:x47> + {1}:bv[1] = <:x48> && <:x46> + {1}:bv[1] = <:x47> && <:x45> + {1}:bv[1] = <:x46> && <:x44> + {1}:bv[1] = <:x45> && <:x43> + {1}:bv[1] = <:x44> && <:x42> + {1}:bv[1] = <:x43> && <:x41> + {1}:bv[1] = <:x42> && <:x40> + {1}:bv[1] = <:x41> && <:x39> + {1}:bv[1] = <:x40> && <:x38> + {1}:bv[1] = <:x39> && <:x37> + {1}:bv[1] = <:x38> && <:x36> + {1}:bv[1] = <:x37> && <:x35> + {1}:bv[1] = <:x36> && <:x34> + {1}:bv[1] = <:x35> && <:x33> + {1}:bv[1] = <:x34> && <:x32> + {1}:bv[1] = <:x33> && <:x31> + {1}:bv[1] = <:x32> && <:x30> + {1}:bv[1] = <:x31> && <:x29> + {1}:bv[1] = <:x30> && <:x28> + {1}:bv[1] = <:x29> && <:x27> + {1}:bv[1] = <:x28> && <:x26> + {1}:bv[1] = <:x27> && <:x25> + {1}:bv[1] = <:x26> && <:x24> + {1}:bv[1] = <:x25> && <:x23> + {1}:bv[1] = <:x24> && <:x22> + {1}:bv[1] = <:x23> && <:x21> + {1}:bv[1] = <:x22> && <:x20> + {1}:bv[1] = <:x21> && <:x19> + {1}:bv[1] = <:x20> && <:x18> + {1}:bv[1] = <:x19> && <:x17> + {1}:bv[1] = <:x18> && <:x16> + {1}:bv[1] = <:x17> && <:x15> + {1}:bv[1] = <:x16> && <:x14> + {1}:bv[1] = <:x15> && <:x13> + {1}:bv[1] = <:x14> && <:x12> + {1}:bv[1] = <:x13> && <:x11> + {1}:bv[1] = <:x12> && <:x10> + {1}:bv[1] = <:x11> && <:x9> + {1}:bv[1] = <:x10> && <:x8> + {1}:bv[1] = <:x9> && <:x7> + {1}:bv[1] = <:x8> && <:x6> + {1}:bv[1] = <:x7> && <:x5> + {1}:bv[1] = <:x6> && <:x4> + {1}:bv[1] = <:x5> && <:x3> + {1}:bv[1] = <:x4> && <:x2> + {1}:bv[1] = <:x3> && <:x1> + {1}:bv[1] = <:x2> && <:x1> = {0}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)

# ---- review of 7eac1aaef -------------------------------------------------
# At least one of the two divisors is nonzero.
add_repl_test(overflow_cmd-review6_equal_lowered_atoms_keep_their_guards
	"overflow off. valid (0 / <:x>:bv[2] = 0) || (0 / (<:x>:bv[2]') = 0)"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review6_malformed_literal_at_width_zero
	"overflow off. sat 0 / {4}:bv[2] = 0"
	"Unable to parse [{] 4 [}].*bv\\[2\\]" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review6_deferred_cast_under_a_binder
	"overflow off. valid all x ((fex x:bv[3] (bv[3]) (x | x')) + (x:bv[2] & 0:bv[2]) = {7}:bv[4])"
	"%1: T[\r\n]" REQUIRES bv)
# exact trees carry their mark: the legacy widening leaves them alone, with
# no session-wide latch either way
add_repl_test(overflow_cmd-review6_widening_after_a_same_line_reset
	"reset. overflow off. h() := all x:bv[2] all y:bv[2] ex z:bv[3] ((x+y)' <= z). overflow on. set bv-widening on. valid h()"
	"%[0-9]+: T" FAIL_REGEX "%[0-9]+: F" REQUIRES bv)
add_repl_test(overflow_cmd-review6_widening_after_an_independent_block
	"overflow off. T. overflow on. set bv-widening on. get bv-widening"
	"bv-widening: *true" FAIL_REGEX "cannot be on" REQUIRES bv)
# history: the text of the answer is typed by the mode in force, whatever mode
# the definition behind it was typed in
add_repl_test(overflow_cmd-review6_history_expanded_predicate_from_on
	"p(x:bv[2],y:bv[2]) := x/y={3}:bv[2]. overflow off. n p(<:a>:bv[2],<:b>:bv[2]). sat (%1) && <:b>:bv[2]=0"
	"the divisor can be 0" FAIL_REGEX "%2:|holds arithmetic" REQUIRES bv)
add_repl_test(overflow_cmd-review6_history_off_used_off
	"overflow off. n <:x>:bv[2]+<:y>:bv[2]=<:z>:bv[3]. sat (%1) && <:z>={6}:bv[3]. sat ex x, y, z (x:bv[2]+y:bv[2]=z:bv[3] && z={6}:bv[3])"
	"%2: T.*%2: T" REQUIRES bv)
add_repl_test(overflow_cmd-review6_history_off_used_off_at_the_cap
	"set bv-max-width 3. overflow off. n <:x>:bv[2]+<:y>:bv[2]=<:z>:bv[3]. sat (%1) && <:z>={6}:bv[3]"
	"%2: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review6_history_no_arithmetic_both_modes
	"n <:x>:bv[2] = <:y>:bv[2]. overflow off. sat (%1) && <:x> = {1}:bv[2] && <:y> = {1}:bv[2]"
	"%2: T[\r\n]" REQUIRES bv)
# finishing the partial fixes
if(NOT CMAKE_HOST_WIN32)
	add_repl_test(overflow_cmd-review6_capture_term_with_arithmetic_refused
		"overflow off. p[\\$k]() := (bv[3]) ({2}:bv[2] << ({0}:bv[2]+{1}:bv[2])) = (bv[3]) (0:bv[2] & \\$k)"
		"a capture cannot be a term of an atom that does arithmetic"
		FAIL_REGEX "\\[1\\] p" REQUIRES bv)
endif()
add_repl_test(overflow_cmd-review6_zero_divisor_in_hexadecimal
	"overflow off. n (bv[2]) ({5}:bv[3] % {0X0}:bv[3])"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review6_shift_of_a_shift
	"overflow off. sat (<:x> << {1}) << {1} = {4}:bv[4]" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review6_cube_width
	"overflow off. sat (<:x>*<:x>)*<:x> = {27}:bv[6]" "%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review6_binder_width_out_of_range
	"overflow off. n (fex x:bv[65536] (x & {1}:bv[2])) + {1}:bv[2]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[65536\\]\\)" ${_err} REQUIRES bv)
# the retired cap from the command line: 2 refused the amount of width 3
add_repl_test(overflow_cmd-review6_retired_cap_flag_changes_nothing
	"overflow off. valid <:x>:bv[2] >> 0:bv[3] = <:x>"
	"%1: T[\r\n]" FLAGS --bv-max-width 2 FAIL_REGEX "over the" REQUIRES bv)
add_repl_test(overflow_cmd-review6_shift_amount_upper_case_hexadecimal
	"overflow off. sat <:x>:bv[2] << {0X2} = {12}:bv[4] && <:x> = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)

# ---- review of 658c8b5d8 -------------------------------------------------
# Each case matches the numbered result it tests and fails on the wrong
# verdict, on a refusal and on an error.
set(_bad "Error|holds arithmetic|not determined|cannot be")
# 2c. an entry typed under `overflow off` is spliced as its tree under `on`
# too: printed, it lost the width of its binder
# An entry with neither exact arithmetic nor a tau constant is the same tree
# whichever mode typed it, so under `overflow on` it is read as devel reads
# it, printed and read again: devel's printer drops the width of the binder,
# and devel answers F for the same two commands without the directives. (The
# fourth round spliced it here, and an equal entry typed under `on` then
# read differently: a session dependence, fifth review.)
# On the merge train, under tier 1's printer (the printer group), devel
# prints the width of a binder, so an entry printed and read again keeps
# it: the cases below that read an entry "as devel reads it" answer T,
# as the tier-1 tip 8c98a9876 does for the same commands without the
# directives (devel before the printer group answered F).
add_repl_test(overflow_cmd-review7_history_binder_width_under_on
	"overflow off. all x:bv[1] (x=0 || x=1). overflow on. valid (%1) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:|Error" REQUIRES bv)
# 2a. the directive inside a tau constant makes its entry exact: spliced,
# not printed without the directive and read again with widening
add_repl_test(overflow_cmd-review7_history_constant_with_a_directive
	"{overflow off. ex x ex z (x={1}:bv[2] && z={5}:bv[3] && (x+x)' <= z)}:tau = 1. set bv-widening on. valid (%1) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|${_bad}" REQUIRES bv)
# 2b. min and max mean the same in both modes; the whole-argument use of
# an entry is checked like the use inside a formula
add_repl_test(overflow_cmd-review7_history_min_in_both_modes
	"min(<:x>:bv[2],<:y>:bv[2])=<:z>:bv[2]. overflow off. sat (%1) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_whole_argument_from_on_used_off
	"<:x>:bv[2]/<:y>:bv[2]={3}:bv[2] && <:y>=0. overflow off. sat %1"
	"the divisor can be 0" FAIL_REGEX "%2:|not determined|holds arithmetic" REQUIRES bv)
# the same entry under `overflow on` is the modular formula: x/0 is all ones
add_repl_test(overflow_cmd-review7_history_whole_argument_from_on_used_on
	"<:x>:bv[2]/<:y>:bv[2]={3}:bv[2] && <:y>=0. sat %1"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|${_bad}" REQUIRES bv)
# an exact definition over the members of a tuple, flattened, keeps its mark:
# the widening leaves it alone
add_repl_test(overflow_cmd-review7_definition_of_tuple_members_under_widening
	"type P = {a: bv[2], b: bv[2]}. overflow off. h() := all p:P ex z:bv[3] ((p.a + p.b)' <= z). overflow on. set bv-widening on. valid h() && T"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# 1a. a divisor condition belongs to its occurrence: an equal subtree under
# another binder (x of another width) does not get it
add_repl_test(overflow_cmd-review7_guard_stays_in_its_binder
	"overflow off. sat (ex x:bv[1] (0/(x >> {1})=0)) || (ex x:bv[2] (0/(x >> {1})=0))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_guard_stays_in_its_binder_valid
	"overflow off. valid (ex x:bv[2] (0/(x >> {1})=0)) <-> !(ex x:bv[1] (0/(x >> {1})=0))"
	"the divisor can be 0" ${_err} REQUIRES bv)
# 1b. a term on its own that divides by what can be 0 has no formula for
# that condition: refused, so no partial term reaches a substitution
add_repl_test(overflow_cmd-review7_standalone_partial_term_refused
	"overflow off. n 0/x:bv[2]. i z:bv[1]=0 [z:bv[1] / %1]. valid %"
	"divides by a term that can be 0" FAIL_REGEX "%[0-9]+: T" REQUIRES bv)
add_repl_test(overflow_cmd-standalone_cast_that_may_have_no_value
	"overflow off. n (bv[2]) x:f16" "casts a number to a type that may not hold it, where it has no value"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_cast_without_a_value
	"overflow off. n (bv[2]) {5.0}:f16" "casts a number to a type that does not hold it, so it has no value"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_cast_of_a_constant
	"overflow off. n (bv[2]) {2.5}:f16"
	"%1: [{] 2 [}]:bv\\[2\\]" FAIL_REGEX "${_bad}|hold it" REQUIRES bv)
add_repl_test(overflow_cmd-review7_standalone_division_by_a_constant
	"overflow off. n {4}:bv[3]/{2}:bv[3]"
	"%1: [{] 2 [}]:bv\\[3\\]" FAIL_REGEX "${_bad}|can be 0" REQUIRES bv)
# a divisor of constants that computes to 0 is a zero divisor too, written
# as 0 or not: the term on its own has no value
add_repl_test(overflow_cmd-standalone_computed_zero_divisor
	"overflow off. n {2}:bv[3] / ({1}:bv[3] ^ {1}:bv[3])"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_quotient_zero_divisor
	"overflow off. n {4}:bv[3] / ({2}:bv[3] / {3}:bv[3])"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_cast_zero_divisor
	"overflow off. n {4}:bv[3] % ((bv[3]) ({1}:bv[2] ^ {1}:bv[2]))"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_computed_nonzero_divisor
	"overflow off. n {4}:bv[3] / ({1}:bv[3] ^ {2}:bv[3])"
	"%1: [{] 1 [}]:bv\\[3\\]" FAIL_REGEX "${_bad}|divides by" REQUIRES bv)
# 3a. the binder types reach a cast inside a cast
add_repl_test(overflow_cmd-review7_cast_in_a_cast_under_a_binder
	"overflow off. valid (fex x:bv[3] (bv[3]) ((bv[3]) (x|x'))) + {0}:bv[2] = {7}:bv[4]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# 3b. the unique-width search has no cutoff below the widths that matter.
#     Solving the cube over 257 bits is slow: the case took 65.6 s on the
#     Linux CI and passed the default bv-solve-timeout (60 s) on Windows
#     (run 47743739817). Its time is not the subject, so it has its own
#     budget.
add_repl_test(overflow_cmd-review7_cube_past_256_bits
	"overflow off. solve (x*x)*x={27}:bv[771]"
	"x := [{] 3 [}]:bv\\[257\\]" FLAGS --bv-solve-timeout 300
	FAIL_REGEX "${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_several_widths_fit
	"overflow off. sat x+0=max(x,{0}:bv[256])"
	"the width of .* is not determined" FAIL_REGEX "%1:" REQUIRES bv)
# 3c. a cast of a constant that is 0 at the cast's width is a zero divisor
add_repl_test(overflow_cmd-review7_zero_divisor_under_a_cast
	"overflow off. n (bv[2]) ({5}:bv[3] % ((bv[3]) 0:bv[2]))"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review7_zero_divisor_by_a_narrowing_cast
	"overflow off. n (bv[2]) ({5}:bv[3] % ((bv[2]) {4}:bv[3]))"
	"divides by 0, so it has no value" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-review7_nonzero_divisor_under_a_cast
	"overflow off. n (bv[2]) ({5}:bv[3] % ((bv[3]) {2}:bv[2]))"
	"%1: [{] 1 [}]:bv\\[2\\]" FAIL_REGEX "${_bad}|divides by" REQUIRES bv)
# 4. the commands of a line with `reset` or `overflow` are typed in the
# order they run
add_repl_test(overflow_cmd-review7_reset_forgets_a_one_bit_stream
	"o1:bv[1] := out console. reset. overflow off. sat (bv[8]) (o1[0]+o1[0])={6}:bv[8]"
	"is not determined" FAIL_REGEX "%[0-9]+:" REQUIRES bv)
add_repl_test(overflow_cmd-review7_reset_forgets_a_two_bit_stream
	"o1:bv[2] := out console. reset. overflow off. sat (bv[8]) (o1[0]+o1[0])={6}:bv[8]"
	"is not determined" FAIL_REGEX "%[0-9]+:" REQUIRES bv)
add_repl_test(overflow_cmd-review7_refused_directive_leaves_on
	"overflow off. valid all x x:bv[2]/0=1:bv[2]"
	"cannot be used while the option bv-widening.*%1: T"
	FLAGS --bv-widening true FAIL_REGEX "%1: F|overflow: off" REQUIRES bv)
add_repl_test(overflow_cmd-review7_refused_directive_leaves_on_same_line
	"set bv-widening on. overflow off. valid all x x:bv[2]/0=1:bv[2]"
	"cannot be used while the option bv-widening.*%1: T"
	FAIL_REGEX "%1: F|overflow: off" REQUIRES bv)
# 5. stronger forms of earlier cases
# At either endpoint one conjunct can vary while the other holds.
add_repl_test(overflow_cmd-review7_equal_lowered_atoms_each_guard
	"overflow off. valid ((0 / <:x>:bv[2] = 0) && (0 / (<:x>:bv[2]') = 0)) <-> (<:x> != 0 && <:x> != {3}:bv[2])"
	"the divisor can be 0" ${_err} REQUIRES bv)
# the solution names the width
add_repl_test(overflow_cmd-review7_shift_of_a_shift_width
	"overflow off. solve (x << {1}) << {1} = {4}:bv[4]"
	"x := [{] 1 [}]:bv\\[2\\]" FAIL_REGEX "${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_cube_width
	"overflow off. solve (x*x)*x = {27}:bv[6]"
	"x := [{] 3 [}]:bv\\[2\\]" FAIL_REGEX "${_bad}" REQUIRES bv)
# a known operand written twice counts twice in the bound of the search:
# 2 W(x) = W(x) + 8 + 8 fits W(x) = 16 only, past 2 plus the width 8 of y
# counted once
add_repl_test(overflow_cmd-unique_width_known_operand_twice
	"overflow off. sat <:x>*<:x> = (<:x>*<:y>:bv[8])*<:y>:bv[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# control: written once, 2 W(x) = W(x) + 8 fits W(x) = 8, within either
# bound
add_repl_test(overflow_cmd-unique_width_known_operand_once
	"overflow off. sat <:x>*<:x> = <:x>*<:y>:bv[8]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# two free widths in one atom: the unique-width search does not run, only
# the backward step types them
add_repl_test(overflow_cmd-review7_backward_shift_two_variables
	"overflow off. sat ((<:x> << {1}) << {1}) | ((<:y> << {1}) << {1}) = {12}:bv[4]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# several free widths, each the only one that fits: W(x) + W(y) = 2 and
# max(W(x), W(y)) + 1 = 2 hold only at W(x) = W(y) = 1
add_repl_test(overflow_cmd-two_free_widths_of_a_product
	"overflow off. sat <:x> * <:y> = {1}:bv[2]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-two_free_widths_of_a_sum
	"overflow off. solve x + y = {2}:bv[2]"
	"x := [{] 1 [}]:bv\\[1\\]" FAIL_REGEX "${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-three_free_widths_of_a_product
	"overflow off. sat (<:x> * <:y>) * <:z> = {1}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# two ways (1 and 2, 2 and 1): not determined
add_repl_test(overflow_cmd-two_free_widths_two_ways
	"overflow off. sat x * y = {1}:bv[3]"
	"is not determined" FAIL_REGEX "%1:" REQUIRES bv)
# no widths fit (2 W(x) = 2 W(y) + 1 is odd on one side only; a product is
# one bit wider than itself): not determined at once, as no width is tried
# up to the cap. The time limit holds in every build: these take well under
# a second even unoptimized.
add_repl_test(overflow_cmd-free_widths_of_odd_and_even_sides
	"overflow off. sat x * x = y * y * {1}:bv[1]"
	"is not determined" FAIL_REGEX "%1:" REQUIRES bv)
add_repl_test(overflow_cmd-three_free_widths_of_odd_and_even_sides
	"overflow off. sat x * x * {1}:bv[1] = y * y * z * z"
	"is not determined" FAIL_REGEX "%1:" REQUIRES bv)
add_repl_test(overflow_cmd-three_free_widths_of_a_product_and_one_bit_more
	"overflow off. sat x * y * z = (x * y * z) * {1}:bv[1]"
	"is not determined" FAIL_REGEX "%1:" REQUIRES bv)
add_repl_test(overflow_cmd-four_free_widths_of_a_product_and_one_bit_more
	"overflow off. sat w * x * y * z = (w * x * y * z) * {1}:bv[1]"
	"is not determined" FAIL_REGEX "%1:" REQUIRES bv)
foreach(_case free_widths_of_odd_and_even_sides
		three_free_widths_of_odd_and_even_sides
		three_free_widths_of_a_product_and_one_bit_more
		four_free_widths_of_a_product_and_one_bit_more)
	if(TEST "test_repl-overflow_cmd-${_case}")
		set_tests_properties("test_repl-overflow_cmd-${_case}"
			PROPERTIES TIMEOUT 120)
	endif()
endforeach()
# Each inner result is named once, including in the next divisor.
add_repl_test(overflow_cmd-review7_nested_divisions_linear
	"overflow off. valid <:x>:bv[2] / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / (<:x> / {1}:bv[2])))))))))))))))))))))))))))))) = <:x> || <:x> = 0"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# 24 nested casts around a variable typed by a later atom: each operand is
# typed again only when something new is known (each level retrying the
# level within would type the innermost 2^24 times)
add_repl_test(overflow_cmd-nested_casts_typed_later_linear
	"overflow off. sat ((bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) (bv[3]) <:x> + {1}:bv[3] = {2}:bv[4]) && <:x> = {1}:bv[3]"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}" REQUIRES bv)
# The time limit of the case holds in every build: it takes well under a
# second even unoptimized. (--time-limit is not looked at while a term is
# typed, so it would not stop the exponential typing.)
if(TEST "test_repl-overflow_cmd-nested_casts_typed_later_linear")
	set_tests_properties("test_repl-overflow_cmd-nested_casts_typed_later_linear"
		PROPERTIES TIMEOUT 120)
endif()
# refusal tests with their accepted neighbour, so that refusing too much
# fails too
add_repl_test(overflow_cmd-review7_binder_width_in_range_accepted
	"overflow off. n (fex x:bv[2] (x & {1}:bv[2])) + {1}:bv[2]"
	"%1: [{] 2 [}]:bv\\[3\\]" FAIL_REGEX "${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_shift_amount_at_the_cap_accepted
	"overflow off. valid <:x>:bv[2] >> 0:bv[2] = <:x>"
	"%1: T[\r\n]" FLAGS --bv-max-width 2 FAIL_REGEX "%1: F|${_bad}|over the cap"
	REQUIRES bv)
add_repl_test(overflow_cmd-review7_nonzero_hexadecimal_divisor_accepted
	"overflow off. n (bv[2]) ({5}:bv[3] % {0X2}:bv[3])"
	"%1: [{] 1 [}]:bv\\[2\\]" FAIL_REGEX "${_bad}|divides by" REQUIRES bv)
# a binder of the same name inside another hides it, also for the casts
# the width rule inserts
add_repl_test(overflow_cmd-review7_shadowed_binder_in_a_sum
	"overflow off. sat ex y:bv[3] (y = {6}:bv[3] && ex y:bv[2] (y+y = {6}:bv[3]))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}|Incompatible" REQUIRES bv)
add_repl_test(overflow_cmd-review7_shadowed_binder_in_a_written_cast
	"overflow off. sat ex y:bv[3] (y = {6}:bv[3] && ex y:bv[2] ((bv[3]) y = {3}:bv[3]))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}|Incompatible" REQUIRES bv)
# the same under `overflow on`, with a written cast (devel refused it)
add_repl_test(overflow_cmd-review7_shadowed_binder_under_on
	"sat ex y:bv[3] (ex y:bv[2] ((bv[3]) y:bv[2] = {3}:bv[3]))"
	"%1: T[\r\n]" FAIL_REGEX "%1: F|${_bad}|Incompatible|no tree" REQUIRES bv)
# history in both modes, direct and inside a formula, and after `reset`:
# `x + 1 = 0` at bv[2] holds at x = 3 when it wraps, never when exact
add_repl_test(overflow_cmd-review7_history_on_used_on
	"<:x>:bv[2] + {1}:bv[2] = 0. sat %1. sat (%1) && T"
	"%2: T.*%2: T" FAIL_REGEX "%2: F|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_on_used_off_direct
	"<:x>:bv[2] + {1}:bv[2] = 0. overflow off. sat %1"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|${_bad}|holds arithmetic" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_on_used_off_in_a_formula
	"<:x>:bv[2] + {1}:bv[2] = 0. overflow off. sat (%1) && T"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|${_bad}|holds arithmetic" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_off_used_off
	"overflow off. <:x>:bv[2] + {1}:bv[2] = 0. sat %1. sat (%1) && T"
	"%2: F.*%2: F" FAIL_REGEX "%2: T|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_off_used_on
	"overflow off. <:x>:bv[2] + {1}:bv[2] = 0. overflow on. sat %1. sat (%1) && T"
	"%2: T.*%2: T" FAIL_REGEX "%2: F|${_bad}" REQUIRES bv)
add_repl_test(overflow_cmd-review7_history_after_reset
	"overflow off. x:bv[2] + {1}:bv[2] = 0. reset. sat %1"
	"history is empty" FAIL_REGEX "%[0-9]+: [TF]" REQUIRES bv)

# ---- fifth review: a `reset` or an `overflow on` on a line ----------------
# One input is the same as separate lines (#373): each command of a line is
# typed as if it stood on a line of its own, so `x` of the second command
# takes no type from the bv[1] of the first, and `valid x = 0 || x = 1`
# answers F, as alone. A `reset` or an `overflow on` after them changes
# nothing. (Before #373 these cases pinned devel's T, T, from typing the
# line as a whole.)
add_repl_test(overflow_cmd-review8_reset_on_the_line_types_commands_apart
	"sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1). reset"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review8_overflow_on_on_the_line_types_commands_apart
	"sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1). overflow on"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
# A `reset` forgets a stream under `overflow on` as under `overflow off`
# (review7_reset_forgets_a_one_bit_stream): the command after it is typed
# after it ran, so o1 has no width, and its sum compared with a bv[8] is
# refused, as on a line of its own. (Before #373: devel's F, the line typed
# as a whole with o1 read as bv[1].)
add_repl_test(overflow_cmd-review8_reset_before_a_stream_under_on
	"o1:bv[1] := out console. reset. sat (bv[8]) (o1[0]+o1[0]) = {6}:bv[8]"
	"Incompatible type information in o1\\[0\\]" FAIL_REGEX "%[0-9]+:" REQUIRES bv)
# the word `overflow` in a name is not a directive: the entry is read again
# from its text under `overflow on`, as on devel (which prints `%2: F`: the
# printed entry loses the width of its binder)
add_repl_test(overflow_cmd-review8_word_overflow_in_a_name
	"all overflowx:bv[1] (overflowx = 0 || overflowx = 1). valid (%1) && T"
	"%2: T[\r\n]" FLAGS --charvar false FAIL_REGEX "%2: F|%3:" REQUIRES bv)
# an entry equal to one typed before in the other mode is the same entry
# and reads the same: the last two commands answer as they do alone
# (devel's `%2: F`, with the text read again)
add_repl_test(overflow_cmd-review8_equal_entry_keeps_its_own_mode
	"overflow off. all x:bv[1] (x = 0 || x = 1). overflow on. all x:bv[1] (x = 0 || x = 1). valid (%) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review8_equal_entry_alone
	"all x:bv[1] (x = 0 || x = 1). valid (%) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:" REQUIRES bv)

# A specification file: its directives are parts of their own. With only
# `overflow on` it is typed as a whole (as devel types a file without the
# directive): 1 + 3 wraps to 0 in bv[2]. With `overflow off` the sum is
# exact: 4 in bv[3]. Devel reads `overflow on.` as a second main formula.
# Run through bash (the file goes in as an argument): POSIX only.
if(NOT CMAKE_HOST_WIN32)
	set(_ovf_on "${CMAKE_CURRENT_BINARY_DIR}/overflow_cmd_spec_on.tau")
	file(WRITE "${_ovf_on}" "overflow on.\nalways o1[t]:bv[2] = {1}:bv[2] + {3}:bv[2].\n")
	add_raw_repl_test(overflow_cmd-review8_spec_file_on
		"${TAU_RUN} ${_ovf_on} < /dev/null 2>&1"
		"o1\\[0\\] := 0[\r\n]" FAIL_REGEX "Multiple main|rror|o1\\[0\\] := [1-9]"
		REQUIRES bv)
	set(_ovf_off "${CMAKE_CURRENT_BINARY_DIR}/overflow_cmd_spec_off.tau")
	file(WRITE "${_ovf_off}" "overflow off.\nalways o1[t]:bv[3] = {1}:bv[2] + {3}:bv[2].\n")
	add_raw_repl_test(overflow_cmd-review8_spec_file_off
		"${TAU_RUN} ${_ovf_off} < /dev/null 2>&1"
		"o1\\[0\\] := 4[\r\n]" FAIL_REGEX "Multiple main|rror|o1\\[0\\] := [0-35-9]"
		REQUIRES bv)
endif()

# ---- sixth review ----------------------------------------------------------
# N1. A directive or a `reset` written before or after two commands does not
# change how they are typed: each is typed as on a line of its own (#373),
# so the `valid` answers F, as alone, whatever directive (also a refused
# one) or `reset` comes before or after. (Before #373 these cases pinned
# T, T: the commands between two directives typed as one run.)
add_repl_test(overflow_cmd-review9_directive_after_the_run
	"sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1). overflow off"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review9_refused_directive_before_the_run
	"set bv-widening on. overflow off. sat <:x>:bv[1] = 0. valid <:x> = 0 || <:x> = 1"
	"cannot be used while the option bv-widening.*%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "%1: F|%2: T|%3:|overflow: off" REQUIRES bv)
add_repl_test(overflow_cmd-review9_reset_before_the_run
	"overflow off. reset. sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1)"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review9_run_under_off
	"overflow off. sat <:x>:bv[1] = 0. valid all x (x = 0 || x = 1). overflow off"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
# N2. How an entry is read under `overflow on` depends on its tree alone,
# not on what else its line held or read: `%1` typed under `on` reads as
# devel reads it (F), a tau constant with its own `overflow off` on the
# same line notwithstanding; and an entry read after another exact entry
# on its line keeps its own reading.
# Each is a session of several lines: the line that stores the entry is
# typed as a whole, the reference comes on a later line (a line with a
# reference runs command by command and could not show the bug). The
# references are written \045 (`%`), which the printf of the helper reads.
add_multiline_repl_test(overflow_cmd-review9_constant_on_the_line_leaves_the_entry
	"%3: T[\r\n]"
	"all x:bv[1] (x = 0 || x = 1). n { overflow off. T }:tau"
	"valid (\\0451) && T"
	FAIL_REGEX "%3: F|%4:|rror|History" REQUIRES bv)
add_multiline_repl_test(overflow_cmd-review9_exact_entry_read_on_the_line
	"%4: T[\r\n]"
	"overflow off"
	"all x:bv[1] (x = 0 || x = 1)"
	"overflow on"
	"n \\0451. all y:bv[1] (y = 0 || y = 1)"
	"valid (\\045) && T"
	FAIL_REGEX "%4: F|%5:|rror|History" REQUIRES bv)
# N3. The constant of an entry is typed by the mode in force too: 255 + 1 is 0
# under `overflow on`
add_repl_test(overflow_cmd-review9_constant_entry_from_off_used_on
	"overflow off. {ex x:bv[8] (x + {1}:bv[8] = 0)}:tau = 0. overflow on. valid (%1) && T"
	"%2: F[\r\n]" FAIL_REGEX "%2: T|%3:|Unable|Incompatible" REQUIRES bv)

# ---- design answers (5 December): runs and history ------------------------
# A `reset` or a directive between two commands acts between them: each
# command is typed in the mode and the state the commands before it left,
# as on lines of their own (#373). The `valid` answers F, as alone; after a
# `reset` the history starts again at %1. (Before #373 these cases pinned
# T, T: runs cut only where the mode changes, each typed as a whole.)
add_repl_test(overflow_cmd-review10_reset_in_an_on_run
	"sat <:x>:bv[1] = 0. reset. valid <:x> = 0 || <:x> = 1. overflow off"
	"%1: T[\r\n].*Session reset.*%1: F[\r\n]"
	FAIL_REGEX "%2:|%1: T[\r\n].*%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-review10_no_op_on_in_an_on_run
	"sat <:x>:bv[1] = 0. overflow on. valid <:x> = 0 || <:x> = 1. overflow off"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review10_on_run_after_reset_from_off
	"overflow off. reset. sat <:x>:bv[1] = 0. overflow on. valid <:x> = 0 || <:x> = 1"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review10_refused_directive_in_an_on_run
	"set bv-widening on. overflow off. sat <:x>:bv[1] = 0. overflow on. valid <:x> = 0 || <:x> = 1"
	"cannot be used while the option bv-widening.*%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "%1: F|%2: T|%3:|overflow: off" REQUIRES bv)
# what comes before a `reset` does not change what comes after it: after a
# line `overflow off` as after any other, the second line answers T, then
# F after its second `reset` (history again from %1)
add_multiline_repl_test(overflow_cmd-review10_reset_after_an_off_session
	"%1: T[\r\n].*Session reset.*%1: F[\r\n]"
	"overflow off"
	"reset. sat <:x>:bv[1] = 0. reset. valid <:x> = 0 || <:x> = 1"
	FAIL_REGEX "%2:|%1: T[\r\n].*%1: T[\r\n]|rror" REQUIRES bv)
# under `off`, a directive that changes nothing between two commands: each
# typed apart, T then F
add_multiline_repl_test(overflow_cmd-review10_no_op_off_in_an_off_run
	"%1: T[\r\n].*%2: F[\r\n]"
	"overflow off"
	"sat <:x>:bv[1] = 0. overflow off. valid <:x> = 0 || <:x> = 1"
	FAIL_REGEX "%1: F|%2: T|%3:|rror" REQUIRES bv)
# History: an entry is used as its tree only when it holds a node marked
# exact (inside its tau constants too); a tau constant typed under `on` is
# printed and read again, as devel does (devel's F: its printer drops the
# binder's width, which the printing of binder types fixes)
add_repl_test(overflow_cmd-review10_constant_typed_under_on_reads_as_devel
	"{ all x:bv[1] (x = 0 || x = 1) }:tau = 1. valid (%1) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:|Error" REQUIRES bv)
add_repl_test(overflow_cmd-review10_true_constant_does_not_change_the_reading
	"all x:bv[1] (x = 0 || x = 1) && {T}:tau = 1. valid (%1) && T"
	"%2: T[\r\n]" FAIL_REGEX "%2: F|%3:|Error" REQUIRES bv)

# ---- fourth review --------------------------------------------------------
# 1. An option command before a directive in the same run is followed:
# `disable` (or `toggle`) bv-widening lets the `overflow off` after it take
# effect, so the arithmetic after it is exact (x + 1 never 0 at width 3)
add_repl_test(overflow_cmd-review11_disable_widening_before_the_directive
	"disable bv-widening. overflow off. sat <:x>:bv[2] + {1}:bv[2] = 0"
	"%1: F[\r\n]" FLAGS --bv-widening true FAIL_REGEX "%1: T|rror" REQUIRES bv)
add_repl_test(overflow_cmd-review11_toggle_widening_before_the_directive
	"toggle bv-widening. overflow off. valid <:x>:bv[2] + {1}:bv[2] != 0"
	"%1: T[\r\n]" FLAGS --bv-widening true FAIL_REGEX "%1: F|rror" REQUIRES bv)
# 2. An option command on the line, and a directive refused after
# `set bv-widening on`, change nothing in how the commands are typed: each
# apart (#373), T then F. (Before #373: T, T, one run.)
add_repl_test(overflow_cmd-review11_other_option_does_not_cut
	"set charvar false. sat <:x>:bv[1] = 0. overflow on. valid <:x> = 0 || <:x> = 1. overflow off"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T|%3:" REQUIRES bv)
add_repl_test(overflow_cmd-review11_directive_refused_after_set
	"set bv-widening on. sat <:x>:bv[1] = 0. overflow off. valid <:x> = 0 || <:x> = 1"
	"%1: T[\r\n].*cannot be used while the option bv-widening.*%2: F[\r\n]"
	FAIL_REGEX "%1: F|%2: T|%3:|overflow: off" REQUIRES bv)
# 3. A `reset` that leaves `off` has run when the command after it is
# typed: that command is typed under `on` with the streams forgotten, so o1
# has no type and `{1}` is not a constant of the default type tau: refused,
# as on a line of its own. (Before #373 the reset started a run typed with
# o1's old width: T.)
add_multiline_repl_test(overflow_cmd-review11_reset_from_off_forgets_the_stream
	"The number 1 is no constant of type tau"
	"o1:bv[2] := out console"
	"overflow off"
	"reset. sat o1[0] + {1} = 0"
	FAIL_REGEX "%[0-9]+:" REQUIRES bv)
# A constant with a definition is read in the mode of the question, too: the
# sum has two bits under `overflow on`, and {4} three, so the line is refused
add_multiline_repl_test(overflow_cmd-review11_definition_inside_a_constant
	"Incompatible type information"
	"overflow off"
	"{ p(x:bv[2]) := x + {1}:bv[2] = {4}:bv[3]. ex y:bv[2] p(y) }:tau = 1"
	"overflow on"
	"valid (\\0451) && T"
	FAIL_REGEX "%2:" REQUIRES bv)

# ---- the width rule on each path of its inference --------------------------
# A comparison of sides of different widths is refused under every
# comparison operator, with the casts that compare modulo the narrower width
# or exactly, whichever side is the wider one; an interval names the width
# of each of its three sides.
set(_cmp_names neq lt nlt lteq nlteq gt ngt gteq ngteq)
set(_cmp_ops "!=" "<" "!<" "<=" "!<=" ">" "!>" ">=" "!>=")
foreach(_name _op IN ZIP_LISTS _cmp_names _cmp_ops)
	add_repl_test(overflow_cmd-sides_of_different_widths-${_name}
		"overflow off. n x:bv[8] + y:bv[8] ${_op} z:bv[8]"
		"the sides of `x:bv\\[8\\]\\+y:bv\\[8\\] ${_op} z:bv\\[8\\]` have widths 9 and 8[.].*Write `\\(bv\\[8\\]\\) \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\) ${_op} z:bv\\[8\\]` to compare modulo 2\\^8, or `x:bv\\[8\\]\\+y:bv\\[8\\] ${_op} \\(bv\\[9\\]\\) z:bv\\[8\\]` to compare exactly"
		${_err} REQUIRES bv)
endforeach()
add_repl_test(overflow_cmd-wider_side_on_the_right
	"overflow off. n z:bv[8] = x:bv[8] + y:bv[8]"
	"the sides of `z:bv\\[8\\] = x:bv\\[8\\]\\+y:bv\\[8\\]` have widths 8 and 9[.].*Write `z:bv\\[8\\] = \\(bv\\[8\\]\\) \\(x:bv\\[8\\]\\+y:bv\\[8\\]\\)` to compare modulo 2\\^8, or `\\(bv\\[9\\]\\) z:bv\\[8\\] = x:bv\\[8\\]\\+y:bv\\[8\\]` to compare exactly"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-interval_sides_of_different_widths
	"overflow off. n x:bv[8] <= y:bv[8] + z:bv[8] <= w:bv[8]"
	"the sides of `x:bv\\[8\\] <= y:bv\\[8\\]\\+z:bv\\[8\\] <= w:bv\\[8\\]` have widths 8, 9 and 8[.][\r\n]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-interval_with_a_sum
	"overflow off. sat {200}:bv[9] <= <:x>:bv[8] + {1}:bv[8] <= {256}:bv[9] && <:x> = {255}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)

# Shift amounts: a typed 1 is all ones of its width (past the host word, an
# amount past every width); a written amount is decimal, also with a leading
# 0, or #x or #b; a 1 of no width, or a constant that is no numeral, is no
# amount. The width past the host word is the largest size_t, which the
# platform decides.
# All 64 bits set give a count greater than two on every host.
add_repl_test(overflow_cmd-shift_right_by_all_ones_past_the_word
	"overflow off. valid all x:bv[2] x >> 1:bv[64] = 0"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_left_by_all_ones_over_the_cap
	"overflow off. n x:bv[2] << 1:bv[64]"
	"`x:bv\\[2\\]<<1:bv\\[64\\]` needs width [0-9]+, over the widest bitvector type \\(width 65535\\)"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_all_ones
	"overflow off. sat <:x>:bv[2] << 1:bv[2] = {24}:bv[5] && <:x> = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_amount_hash_spellings
	"overflow off. sat <:x>:bv[2] << {#x2} = {12}:bv[4] && <:x> = {3}:bv[2]. sat <:x>:bv[2] << {#b10} = {12}:bv[4] && <:x> = {3}:bv[2]"
	"%1: T[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX ": F[\r\n]|Error" REQUIRES bv)
add_repl_test(overflow_cmd-shift_amount_leading_zero_is_decimal
	"overflow off. sat <:x>:bv[2] << {012} = {12288}:bv[14] && <:x> = {3}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_amount_not_a_number_refused
	"overflow off. n x:bv[2] << {abc}"
	"shifts by `[{] abc [}]`: under overflow off only a constant amount is supported for now"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_a_one_of_no_width_refused
	"overflow off. n x:bv[2] << 1:bv"
	"shifts by `1:bv`: under overflow off only a constant amount is supported for now"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-shift_by_zero
	"overflow off. valid <:x>:bv[2] << 0 = <:x>. valid <:x>:bv[2] >> 0 = <:x>"
	"%1: T[\r\n].*%[0-9]+: T[\r\n]" FAIL_REGEX ": F[\r\n]|Error" REQUIRES bv)
add_repl_test(overflow_cmd-shift_amount_of_a_bare_family
	"overflow off. n x:bv[2] << {1}:bv"
	"%1: x:bv\\[2\\]<<[{] 1 [}]:bv\\[3\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-shift_amount_of_no_width_refused
	"overflow off. n x:bv[2] << {1}:bv[0]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[0\\]\\)"
	${_err} REQUIRES bv)
# the unique-width search counts the shift amount in its bound
add_repl_test(overflow_cmd-shift_of_a_cube_width
	"overflow off. solve ((x*x)*x) << {1} = {54}:bv[7]"
	"x := [{] 3 [}]:bv\\[2\\]"
	FAIL_REGEX "Error|not determined|o solution" REQUIRES bv)

# Widths found backward, widths 0, and terms no width fits
add_repl_test(overflow_cmd-zero_sum_shifted_to_its_width
	"overflow off. valid (0 + 0) << {3} = {0}:bv[3]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-width_back_into_the_right_factor
	"overflow off. solve y:bv[16] = {2}:bv[8] * x && y = {400}:bv[16]"
	"x := [{] 200 [}]:bv\\[8\\]"
	FAIL_REGEX "Error|not determined|o solution" REQUIRES bv)
add_repl_test(overflow_cmd-operand_requires_width_zero
	"overflow off. sat x:bv[8] * y = {1}:bv[8]. n z << {3} = w:bv[3]"
	"no positive width fits `y` in `x:bv\\[8\\]\\*y`[.] The operation requires width 0.*no positive width fits `z` in `z<<[{] 3 [}]`[.] The operation requires width 0"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-products_with_typed_and_untyped_zero
	"overflow off. valid <:x>:bv[8] * 0 = 0:bv[8]. valid <:x>:bv[8] * 0:bv[2] = 0:bv[10]"
	"%1: T[\r\n].*%1: T[\r\n]" FAIL_REGEX "Error|: F[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-no_width_fits
	"overflow off. n x * x = y:bv[3]. n {2}:bv[8] * x = y:bv[4]. n x << {5} = y:bv[3]"
	"the width of `x` in `x\\*x = y` is not determined.*the width of `x` in `[{] 2 [}]:bv\\[8\\]\\*x = y` is not determined.*the width of `x` in `x<<[{] 5 [}] = y` is not determined"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-retired_cap_on_a_written_width_of_a_term
	"set bv-max-width 2. overflow off. n {3}:bv[3] / {1}:bv[3]"
	"%1: " FAIL_REGEX "over the|Error" REQUIRES bv)

# Leaves: an untyped constant or 1 takes the width of its position, and is
# a constant of it; alone in a position of no width it has none.
add_repl_test(overflow_cmd-untyped_constant_outside_its_width_refused
	"overflow off. n (x:bv[8] & {300}) + {1}:bv[8]. n {1}:bv[8] + (x:bv[8] & {300}). sat (x:bv[8] & {300}) + {1}:bv[8] = {2}:bv[9]"
	"Unable to parse [{] 300 [}] as a constant of type bv\\[8\\].*Unable to parse [{] 300 [}] as a constant of type bv\\[8\\].*Unable to parse [{] 300 [}] as a constant of type bv\\[8\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-untyped_one_is_all_ones_of_its_position
	"overflow off. sat (<:x>:bv[8] & 1) + {1}:bv[8] = {256}:bv[9] && <:x> = {255}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-untyped_one_as_an_operand_has_no_width
	"overflow off. n x:bv[8] + 1 = y:bv[9]"
	"the width of `1` in `[^`]*` is not determined: write its type"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-two_untyped_constants_name_the_first
	"overflow off. n ({1} | {2}) + x:bv[8]"
	"the width of `[{] 1 [}]` is not determined: write its type, as in `[{] 1 [}]:bv\\[8\\]`"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-written_widths_out_of_range
	"overflow off. n {1}:bv[0] + x:bv[8]. n 1:bv[0] + x:bv[8]. n ((bv[0]) x:bv[2]) + y:bv[8]"
	"a bitvector width is a number from 1 to 65535 \\(value=bv\\[0\\]\\).*a bitvector width is a number from 1 to 65535 \\(value=bv\\[0\\]\\).*a bitvector width is a number from 1 to 65535 \\(value=bv\\[0\\]\\)"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-bare_family_variable_takes_its_position
	"overflow off. n (x:bv & y:bv[8]) + {1}:bv[8] = z:bv[9]"
	"%1: z = \\(y:bv\\[8\\] x:bv\\[8\\]\\)\\+[{] 1 [}]:bv\\[8\\][\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-first_conflict_of_a_variable_reported
	"overflow off. n x:bv[8] + (y:bv[9] & x:bv[10])"
	"Incompatible type information in x:bv\\[10\\], expected :bv\\[8\\], found :bv\\[9\\]"
	${_err} REQUIRES bv)

# Divisors: a cast is guarded, of a variable as of a constant (of a bare
# family, of a width past the host word, of a value past size_t);
# A cast can receive an unknown value even if typed later.
add_repl_test(overflow_cmd-divisor_cast_of_a_variable
	"overflow off. sat {5}:bv[3] % ((bv[3]) <:x>:bv[2]) = {1}:bv[3] && <:x> = {2}:bv[2]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-divisor_cast_of_a_variable_2
	"overflow off. sat {5}:bv[3] % ((bv[3]) <:x>:bv[2]) = {1}:bv[3] && <:x> = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-divisor_cast_of_a_constant
	"overflow off. n {5}:bv[3] % ((bv) {4}:bv[3]). n {5}:bv[3] % ((bv[2]) {99999999999999999999999}:bv[80]). n {5}:bv[70] % ((bv[70]) {4}:bv[3]). n {5}:bv[3] % ((bv[2]) 1:bv[3])"
	"%1: [{] 1 [}]:bv\\[3\\].*%2: [{] 2 [}]:bv\\[2\\].*%3: [{] 1 [}]:bv\\[70\\].*%4: [{] 2 [}]:bv\\[2\\]"
	FAIL_REGEX "Error|divides by" REQUIRES bv)
add_repl_test(overflow_cmd-division_in_a_fex_by_a_free_variable
	"overflow off. sat (fex x:bv[8] (x & ({6}:bv[8] / <:y>:bv[8]))) = {3}:bv[8] && <:y> = {2}:bv[8]"
	"%1: T[\r\n]"
	FAIL_REGEX "%1: F|Error|depends on the variable" REQUIRES bv)
add_repl_test(overflow_cmd-zero_dividend_by_a_nonzero_constant
	"overflow off. sat 0 / {2}:bv[2] = 0"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-guard_of_a_division_in_a_cast
	"overflow off. sat ((bv[8]) ({6}:bv[4] / <:y>:bv[4])) + {1}:bv[8] = {4}:bv[9] && <:y> = {2}:bv[4]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-guard_of_a_division_in_a_cast_2
	"overflow off. sat ((bv[8]) ({6}:bv[4] / <:y>:bv[4])) + {1}:bv[8] = {4}:bv[9] && <:y> = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-guard_of_a_division_in_a_deferred_cast
	"overflow off. sat ((bv[8]) (<:x> / <:y>:bv[4])) + <:x>:bv[4] = {5}:bv[9] && <:x> = {4}:bv[4] && <:y> = {4}:bv[4]"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-guard_of_a_division_in_a_deferred_cast_2
	"overflow off. sat ((bv[8]) (<:x> / <:y>:bv[4])) + <:x>:bv[4] = {5}:bv[9] && <:x> = {4}:bv[4] && <:y> = 0"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-guard_of_a_division_in_a_deferred_cast_3
	"overflow off. sat ((bv[8]) (<:x> / {0}:bv[4])) + <:x>:bv[4] = {5}:bv[9]"
	"the divisor can be 0" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-standalone_division_by_a_call_refused
	"overflow off. f(a:bv[3]) := a. n {4}:bv[3] / f({2}:bv[3])"
	"divides by a term that can be 0, where it has no value"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-head_pattern_quotient_refused
	"overflow off. p({2}:bv[2] / 0:bv[2]) := T"
	"only[\r\n ]+variables[\r\n ]+as[\r\n ]+its[\r\n ]+arguments" FAIL_REGEX "\\[1\\] p" REQUIRES bv)

# Casts: the operand is of the cast's family; a cast of a variable typed
# later in its atom waits for it; a variable has one width in and out of a
# cast; a binder untyped where the cast is read still types its operand.
add_repl_test(overflow_cmd-cast_operand_of_another_family_refused
	"overflow off. n ((bv) x:sbf) + y:bv[8] = z:bv[9]. n ((bv[8]) x:sbf) + y:bv[8] = z:bv[9]"
	"Incompatible type information in x:sbf, expected :bv, found :sbf.*Incompatible type information in x:sbf, expected :bv, found :sbf"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-bare_cast_typed_after_its_operand
	"overflow off. n ((bv) x) + x:bv[8]. sat ((bv) <:x>) + <:x>:bv[8] = {6}:bv[9] && <:x> = {3}:bv[8]"
	"%1: x:bv\\[8\\]\\+x(:bv\\[8\\])?[\r\n].*%2: T[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-cast_of_an_untyped_operand_refused
	"overflow off. n ((bv[8]) x) + {1}:bv[8]"
	"is not determined" ${_err} REQUIRES bv)
add_repl_test(overflow_cmd-deferred_cast_constant_outside_its_width_refused
	"overflow off. n ((bv[8]) (x & {300})) + x:bv[4] = y:bv[9]"
	"Unable to parse [{] 300 [}] as a constant of type bv\\[4\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-cast_of_a_zero_width_operand
	"overflow off. valid ((bv[8]) (0 / {3}:bv[2])) + <:x>:bv[8] = (bv[9]) <:x>"
	"%1: T[\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-variable_of_two_widths_across_a_cast_refused
	"overflow off. n (x & z:bv[8]) + ((bv[8]) x:bv[4]) = y:bv[9]. n (x & z:bv[8]) + ((bv[8]) x:bv[4])"
	"Incompatible type information in x, expected :bv\\[4\\], found :bv\\[8\\].*Incompatible type information in x, expected :bv\\[4\\], found :bv\\[8\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-bound_variable_in_a_cast_of_another_width_refused
	"overflow off. sat ex x:bv[8] ((bv[16]) x:bv[4] = {1}:bv[16])"
	"Incompatible type information in x, expected :bv\\[8\\], found :bv\\[4\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-untyped_term_binder_in_a_cast
	"overflow off. valid (fex x ((bv[8]) (x & {1}:bv[8]))) = {1}:bv[8]"
	"%1: T[\r\n]" REQUIRES bv)
# A term binder without a type ranges over the type of its body (bv[8]
# here); a cast operand whose leaves then have two widths is a type error,
# as for `fex x:bv[4]`.
add_repl_test(overflow_cmd-untyped_term_binder_of_two_widths_refused
	"overflow off. valid (fex x ((bv[8]) (x & {1}:bv[4]))) = {1}:bv[8]"
	"Incompatible type information" FAIL_REGEX "%1:" REQUIRES bv)

# Calls: a fallback in a term has the function's type, and may not divide;
# a call standing alone takes the type of the function or of its fallback.
set(_g_alternates "g[0](x:bv[2]) := {0}:bv[2]. g[n](x:bv[2]) := g[n-1](x:bv[2])'")
add_repl_test(overflow_cmd-fallback_that_divides_refused
	"overflow off. ${_g_alternates}. n (g({1}:bv[2]) fallback ({2}:bv[2] / {1}:bv[2])) + {1}:bv[2] = y:bv[3]. n (g({1}:bv[2]) fallback ({2}:bv[2] % {1}:bv[2])) + {1}:bv[2] = y:bv[3]"
	"a fallback that divides is not supported under overflow off yet: [{] 2 [}]:bv\\[2\\]/[{] 1 [}]:bv\\[2\\].*a fallback that divides is not supported under overflow off yet: [{] 2 [}]:bv\\[2\\]%[{] 1 [}]:bv\\[2\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-fallback_in_a_sum
	"overflow off. ${_g_alternates}. n (g({1}:bv[2]) fallback {3}:bv[2]) + {1}:bv[2]. n (g({1}:bv[2]) fallback first) + {1}:bv[2] = y:bv[3]"
	"%1: [{] 4 [}]:bv\\[3\\][\r\n].*%2: y = [{] 1 [}]:bv\\[3\\][\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-fallback_of_a_stored_call
	"overflow off. ${_g_alternates}. g({1}:bv[2]) fallback {3}:bv[2]. g({1}:bv[2]) fallback ({2}:bv[2] & x). g({1}:bv[2]) fallback (fex x:bv[2] x). n g({1}:bv[2]) fallback {3}:bv[2]"
	"%1: g\\([{] 1 [}]:bv\\[2\\]\\) fallback [{] 3 [}]:bv\\[2\\][\r\n].*%2: g\\([{] 1 [}]:bv\\[2\\]\\) fallback [{] 2 [}]:bv\\[2\\] x[\r\n].*%3: g\\([{] 1 [}]:bv\\[2\\]\\) fallback fex b1:bv\\[2\\] b1[\r\n].*%4: 1:bv\\[2\\][\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-fallback_of_another_type_refused
	"overflow off. h(x:bv[2]) := x'. h({1}:bv[2]) fallback {3}:bv[3]"
	"the fallback `[{] 3 [}]:bv\\[3\\]` has type bv\\[3\\], but the function has type bv\\[2\\]"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-call_as_the_fallback_of_a_call
	"overflow off. h(x:bv[2]) := x'. k(x:bv[2]) := x. h({1}:bv[2]) fallback k({2}:bv[2])"
	"%1: h\\([{] 1 [}]:bv\\[2\\]\\) fallback k\\([{] 2 [}]:bv\\[2\\]\\)[\r\n]"
	REQUIRES bv)
add_repl_test(overflow_cmd-stored_call_of_a_function
	"overflow off. f(x:bv[2]) := x'. f({1}:bv[2]). n %1"
	"%1: f\\([{] 1 [}]:bv\\[2\\]\\)[\r\n].*%2: [{] 2 [}]:bv\\[2\\][\r\n]"
	REQUIRES bv)
# A call of a recurrence without its offsets (the call of its fixed point)
# has the recurrence's type under `overflow off` too: an untyped fallback
# takes it, and a call as the fallback has it. The answers are those of
# `overflow on` (the *_under_on cases).
add_repl_test(overflow_cmd-fixed_point_call_untyped_fallback_under_on
	"${_g_alternates}. n g({1}:bv[2]) fallback {1}"
	"%1: [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-fixed_point_call_untyped_fallback
	"overflow off. ${_g_alternates}. n g({1}:bv[2]) fallback {1}"
	"%1: [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-fixed_point_call_call_fallback_under_on
	"${_g_alternates}. h(x:bv[2]) := x'. n g({1}:bv[2]) fallback h({2}:bv[2])"
	"%1: [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-fixed_point_call_call_fallback
	"overflow off. ${_g_alternates}. h(x:bv[2]) := x'. n g({1}:bv[2]) fallback h({2}:bv[2])"
	"%1: [{] 1 [}]:bv\\[2\\][\r\n]" REQUIRES bv)
add_repl_test(overflow_cmd-argument_of_no_width_refused
	"overflow off. n (g(0 / {3}:bv[2]) & x:bv[8]) + {1}:bv[8] = y:bv[9]"
	"the width of the argument `0/[{] 3 [}]:bv\\[2\\]` of `g\\(0/[{] 3 [}]:bv\\[2\\]\\)` is not determined: write its type"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-call_of_no_width_refused
	"overflow off. n g(z) + {1}:bv[8] = y:bv[9]"
	"the width of `g\\(z\\)` in `[^`]*` is not determined"
	${_err} REQUIRES bv)
add_repl_test(overflow_cmd-predicate_with_an_untyped_parameter
	"overflow off. p(x) := x = 0. sat p(1). sat p(0)"
	"%1: F[\r\n].*%2: T[\r\n]" FAIL_REGEX "Error|%1: T|%2: F" REQUIRES bv)

# An atom that a later round types again keeps the operators the earlier
# round typed.
add_repl_test(overflow_cmd-typed_operators_read_again
	"overflow off. sat <:x> + {1}:bv[8] = <:y> && (<:z>:bv[8] !^ <:w>:bv[8]) = <:v>:bv[8] + 0 && <:x> = {3}:bv[8] && <:y> = {4}:bv[9]. sat <:x> + {1}:bv[8] = <:y> && (fex z:bv[8] z) = <:v>:bv[8] + 0 && <:x> = {3}:bv[8] && <:y> = {4}:bv[9]"
	"%1: T[\r\n].*: T[\r\n]" FAIL_REGEX ": F[\r\n]|Error" REQUIRES bv)

# A capture is refused in a term that does arithmetic, also in a term
# alone, and accepted in an atom without arithmetic.
# `$k` is a capture: escaped for `bash -c`; the direct argv of a Windows
# host has no shell to unescape it
if(NOT CMAKE_HOST_WIN32)
	add_repl_test(overflow_cmd-capture_in_a_term_with_arithmetic_refused
		"overflow off. n {2}:bv[2] + \\$k"
		"a capture cannot be a term of an atom that does arithmetic: `[{] 2 [}]:bv\\[2\\]\\+[$]k`"
		${_err} REQUIRES bv)
	add_repl_test(overflow_cmd-capture_in_an_atom_without_arithmetic
		"overflow off. p[\\$k]() := 0:bv[2] = \\$k"
		"\\[1\\] p\\[[$]k\\]\\(\\) := \\(0 = [$]k\\)[.]"
		FAIL_REGEX "Error|capture cannot" REQUIRES bv)
endif()

# A chain of atoms that each need the width of the next one (`a1 = a2 + 0`
# takes the width of a2) is typed by propagating among the atoms, not by one
# walk of the whole line per atom. The known width stands last and no other
# atom types a1 (a plain atom would type it in round 0 and let the forward
# walk of round 1 settle the chain), the order that took a round per atom.
# The timeout is generous: it bounds the cost,
# not the speed.
set(_chain_rev "")
foreach(_i RANGE 1 200)
	math(EXPR _j "${_i} + 1")
	string(APPEND _chain_rev "<:a${_i}> = <:a${_j}> + 0 && ")
endforeach()
string(APPEND _chain_rev "<:a201> = {5}:bv[8]")
add_repl_test(overflow_cmd-width_chain_known_last
	"overflow off. sat ${_chain_rev}"
	"%1: T[\r\n]" FAIL_REGEX "Error|not determined|%1: F"
	NO_TRACE TIMEOUT 300 REQUIRES bv)
set(_chain_fwd "<:a201> = {5}:bv[8] && ")
foreach(_i RANGE 200 1 -1)
	math(EXPR _j "${_i} + 1")
	string(APPEND _chain_fwd "<:a${_i}> = <:a${_j}> + 0 && ")
endforeach()
string(APPEND _chain_fwd "<:a1> = {5}:bv[8]")
add_repl_test(overflow_cmd-width_chain_known_first
	"overflow off. sat ${_chain_fwd}"
	"%1: T[\r\n]" FAIL_REGEX "Error|not determined|%1: F"
	NO_TRACE TIMEOUT 300 REQUIRES bv)
# the same answers on a short chain: the width reaches the first atom, and
# a value that disagrees with it is still false
add_repl_test(overflow_cmd-width_chain_short
	"overflow off. sat <:a1> = <:a2> + 0 && <:a2> = <:a3> + 0 && <:a3> = {5}:bv[8] && <:a1> = {5}:bv[8]. sat <:a1> = <:a2> + 0 && <:a2> = <:a3> + 0 && <:a3> = {5}:bv[8] && <:a1> = {6}:bv[8]"
	"%1: T[\r\n].*%2: F[\r\n]" FAIL_REGEX "%1: F|%2: T" REQUIRES bv)

# The README's example of the `(bv)` row: under `overflow off` a bare cast
# keeps its operand's width beside a side of another width, and is refused;
# the width written takes the other side's.
add_repl_test(overflow_cmd-readme_bare_cast_beside_other_width_refused
	"overflow off. n (bv) y:bv[8] = x:bv[4]"
	"Incompatible type information in x:bv\\[4\\]" NO_FAIL_REGEX REQUIRES bv)
add_repl_test(overflow_cmd-readme_written_cast_takes_other_width
	"overflow off. n (bv[4]) y:bv[8] = x:bv[4]"
	"%1: x = \\(bv\\[4\\]\\) y:bv\\[8\\][\r\n]" FAIL_REGEX "Incompatible|Error" REQUIRES bv)

# min and max with an operand whose width nothing gives: the operator took the
# type of its left operand and passed as typed, the other operand stayed
# without one, so sat had no verdict; over int[n] tau ended with an exception
foreach(_t bv int)
	foreach(_op min max)
		add_repl_test(overflow_cmd-${_op}_of_${_t}_open_operand
			"overflow off. nnf ${_op}(x:${_t}[3], y) < z"
			"the width of `[yz]` in .* is not determined"
			FAIL_REGEX "%1:|what[(][)]" REQUIRES bv)
	endforeach()
	add_repl_test(overflow_cmd-min_of_${_t}_open_constant
		"overflow off. nnf min(x:${_t}[3], {2}) < z"
		"is not determined" FAIL_REGEX "%1:|what[(][)]" REQUIRES bv)
	# another atom gives it
	add_repl_test(overflow_cmd-min_of_${_t}_width_from_another_atom
		"overflow off. sat ex x:${_t}[3] ex y (min(x, y) = {0}:${_t}[5] && y = {9}:${_t}[5]). sat ex x:${_t}[3] ex y (min(x, y) = {8}:${_t}[5] && y = {9}:${_t}[5])"
		"%1: T[\r\n][^%]*%2: F[\r\n]" FAIL_REGEX "${_bad}" REQUIRES bv)
endforeach()
# Each operand of an operator of the width rule has a width of its own, so the
# text gives its type where no cast or constant in it does
foreach(_c
	"min|min(x:bv[3], y:bv[4]) < z:bv[4]|min[(][(]x:bv\\[3\\][)], y:bv\\[4\\][)] < z"
	"shift|x:bv[4] >> {1} = z:bv[4]|x:bv\\[4\\]>>[{] 1 [}]:bv\\[4\\] = z"
	"quotient|x:bv[4] / {3}:bv[2] = z:bv[4]|x:bv\\[4\\]/[{] 3 [}]:bv\\[[24]\\] = z"
	"remainder|x:bv[3] % y:bv[4] = z:bv[4]|x:bv\\[3\\]%y:bv\\[4\\] = z"
	"and_in_min|min(x:bv[4] & w, y:bv[3]) < z:bv[4]|min[(][(]x:bv\\[4\\] ?[&]? ?w[)], [(]y:bv\\[3\\][)][)] < z"
	"binder|ex y min(x:bv[3], y:bv[4]) < z:bv[4]|ex b1:bv\\[4\\] min[(][(]x:bv\\[3\\][)], b1[)] < z"
	"signed_min|min(x:int[3], y:int[4]) < z:int[4]|min[(][(]x:int\\[3\\][)], y:int\\[4\\][)] < z")
	string(REPLACE "|" ";" _c "${_c}")
	list(GET _c 0 _name)
	list(GET _c 1 _text)
	list(GET _c 2 _print)
	add_repl_test(overflow_cmd-operand_type_${_name}
		"overflow off. nnf ${_text}" "%1: ${_print}"
		FAIL_REGEX "Error" REQUIRES bv)
endforeach()

# A result the elimination writes in another way than the input reads back at
# the widths it is computed at: a difference as a sum on the other side, a
# written shift as a product.
add_repl_test(overflow_cmd-moved_difference_reads_back
	"overflow off. n (int[5]) x:bv[4] = y:bv[4] - z:bv[4]. n (bv[5]) y:bv[4] = z:bv[4]+x:bv[4]"
	"%1: \\(bv\\[5\\]\\) y:bv\\[4\\] = z:bv\\[4\\]\\+x:bv\\[4\\][\r\n].*%2: \\(bv\\[5\\]\\) y:bv\\[4\\] = z:bv\\[4\\]\\+x:bv\\[4\\][\r\n]"
	FAIL_REGEX "have widths|Error" REQUIRES bv)
add_repl_test(overflow_cmd-shift_as_a_product_reads_back
	"overflow off. n x:bv[8] << {3} = {40}:bv[11]. n (bv[11]) ({ 8 }:bv[11]*x:bv[8]) = { 40 }:bv[11]"
	"%1: \\(bv\\[11\\]\\) \\(\\{ 8 \\}:bv\\[11\\]\\*x:bv\\[8\\]\\) = \\{ 40 \\}:bv\\[11\\][\r\n].*%2: \\(bv\\[11\\]\\) "
	FAIL_REGEX "have widths|Error" REQUIRES bv)
# A 0 beside an operand of the width rule prints at the width that gives the
# operator its own: at that of the operator, each n took one more bit.
add_repl_test(overflow_cmd-complement_to_zero_reads_back
	"overflow off. n x:bv[4] ^ (bv[4]) (0:bv[4] - z:bv[4]) = 0. n x:bv[4] ^ (bv[4]) (bv[5]) (0:bv[4] - z:bv[4]) = 0"
	"%1: x\\^\\(bv\\[4\\]\\) (\\(bv\\[5\\]\\) )?\\(0:bv\\[4\\]-z:bv\\[4\\]\\) = 0[\r\n]"
	FAIL_REGEX "bv\\[[67]\\]|Error" REQUIRES bv)
# ... and without the cast to its width the text meant another number: at y = 1
# the value is 7, and `(bv[4]) (0:bv[3]-(bv[3]) y:bv[2])` is 15
add_repl_test(overflow_cmd-complement_to_zero_keeps_its_width
	"overflow off. n (bv[4]) ((bv[3]) ({0}:bv[2] - y:bv[2])) = z:bv[4]. valid all y:bv[2] all z:bv[4] ((bv[4]) ((bv[3]) ({0}:bv[2] - y)) = z <-> z = (bv[4]) (bv[3]) (0:bv[2]-y:bv[2]))"
	"%1: z = \\(bv\\[4\\]\\) \\(bv\\[3\\]\\) \\(0:bv\\[2\\]-y:bv\\[2\\]\\)[\r\n].*%2: T[\r\n]"
	FAIL_REGEX "Error" REQUIRES bv)
# Under `overflow on` a signed value that is widened keeps its cast as written.
add_repl_test(overflow_cmd-signed_extension_under_on_keeps_its_casts
	"n (int[6]) x:int[4] = z. n (int[6]) x:int[4] - z < 0"
	"%1: z = [(]int\\[6\\][)] x:int\\[4\\][\r\n].*%2: [(]int\\[6\\][)] x:int\\[4\\]-z < 0[\r\n]"
	FAIL_REGEX "bv\\[5\\]|Error" REQUIRES bv)
# the constants of a Boolean operator merge below an arithmetic one
add_repl_test(overflow_cmd-constants_merge_below_a_quotient
	"n {4}:bv[3] / ({1}:bv[3] ^ {2}:bv[3])" "%1: \\{ 1 \\}:bv\\[3\\][\r\n]"
	REQUIRES bv)
# The text of a constant that has no type of its own yet, `1/2` of a rational and
# `2 + 3` of a sentence, is no arithmetic of the command: it was refused, "the
# width of `1` in `1/{ 2 }` is not determined".
add_repl_test(overflow_cmd-fraction_beside_a_typed_one
	"overflow off. sat {1/2}:qlt < {3/4}. sat {3/4}:qlt < {1/2}. n {1/2} < x:qlt"
	"%1: T[\r\n].*%2: F[\r\n].*%3: \\{ 1/2 \\}:qlt < x[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv qlt)
add_repl_test(overflow_cmd-fraction_beside_a_variable
	"overflow off. n x:qlt < {1/2}. sat all x x:qlt < {1/2}. sat all x ex y x:qlt < {1/2} || y > x"
	"%1: x < \\{ 1/2 \\}:qlt[\r\n].*%2: F[\r\n].*%3: T[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv qlt)
add_repl_test(overflow_cmd-fraction_beside_a_stream
	"overflow off. n o1[t]:qlt < {1/2}. sat G(o1[t]:qlt > {1/2} && o1[t] < {3/4}). sat G(o1[t]:qlt > {3/4} && o1[t] < {1/2})"
	"%1: always o1\\[t\\]:qlt < \\{ 1/2 \\}:qlt[\r\n].*%2: T[\r\n].*%3: F[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv qlt)
add_repl_test(overflow_cmd-fraction_beside_a_sum
	"overflow off. sat ex x, y (x:qlt < {1/2} && y:bv[4] + {1}:bv[4] = {16}:bv[5]). sat ex x, y (x:qlt < {1/2} && y:bv[4] + {1}:bv[4] = {17}:bv[5])"
	"%1: T[\r\n].*%2: F[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv qlt)
add_repl_test(overflow_cmd-fraction_in_a_definition_and_a_value
	"overflow off. f(x:qlt) := x < {1/2}. n f({1/4}). n f({3/4}). sat { always o1[t]:qlt < {1/2} } != 0"
	"%1: T[\r\n].*%2: F[\r\n].*%3: T[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv qlt)
# ... nor under `overflow on`, inside a value of type tau: "The type :tau has no
# arithmetic operations"
add_repl_test(overflow_cmd-fraction_in_a_value_under_on
	"sat { always o1[t]:qlt < {1/2} } != 0. sat { ex x x:qlt < {2/3} } != 0. sat { always (o1[t]:qlt < {1/2} && o1[t] > {2/3}) } != 0"
	"%[0-9]: T[\r\n].*%[0-9]: T[\r\n].*%[0-9]: F[\r\n]"
	FAIL_REGEX "no arithmetic|Error" REQUIRES bv qlt)
# ... but a number beside an uninterpreted constant takes part: the constant
# gives the stream its type
foreach(_mode on off)
	add_repl_test(overflow_cmd-number_beside_a_constant_types_a_stream_${_mode}
		"overflow ${_mode}. sat { G o1[t] = <:c> } != 0 && { <:c>:bv[8] = 5 } != 0"
		"%1: T[\r\n]" FAIL_REGEX "Incompatible|Error" REQUIRES bv)
endforeach()
add_repl_test(overflow_cmd-sentence_of_numbers
	"overflow off. n x:nlang = {2 + 3}"
	"%1: x = \\{ 2 \\+ 3 \\}:nlang[\r\n]"
	FAIL_REGEX "is not determined|Error" REQUIRES bv nlang)
