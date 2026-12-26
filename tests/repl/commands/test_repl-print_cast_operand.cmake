#
# A printed core (explain) keeps the width of a 0 or 1 under a cast: the
# operand of a cast is typed on its own, so `(bv[2]) 1` reads back untyped.
#

include(add_repl_test)

add_raw_repl_test(print_cast_operand-explain_core_reads_back
	"c=$(${TAU_RUN} -e 'explain (bv[2])1:bv[1]!={1}' 2>&1 | grep -E '^ +[(]bv.2.*!='); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"core= *[(]bv\\[2\\][)] 1:bv\\[1\\] != [^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)
# outside cores too: the echo keeps the width of what a cast widens
add_repl_test(print_cast_operand-echo_of_a_bit
	"(bv[2])1:bv[1]!={1}" "%1: [(]bv\\[2\\][)] 1:bv\\[1\\] != [{] 1 [}]:bv\\[2\\]")
add_repl_test(print_cast_operand-echo_of_a_variable
	"(bv[16]) x:bv[8] = 0" "%1: [(]bv\\[16\\][)] x:bv\\[8\\] = 0")
# The two operands infer their widths independently, even when their
# cast targets agree.
add_repl_test(print_cast_operand-bit_and_name
	"(bv[6]) 1:bv[3] = (bv[6]) x:bv[3]"
	"%1: [(]bv\\[6\\][)] 1:bv\\[3\\] = [(]bv\\[6\\][)] x:bv\\[3\\]" REQUIRES bv)
# A cast between floats, a number read as the bits of one, and both beside a
# minimum, each closed by as many parentheses as it opened.
add_repl_test(print_cast_operand-between_floats
	"(f64) x:f32 = y:f64" "%1: [(]f64[)] x:f32 = y[\r\n]" REQUIRES bv)
add_repl_test(print_cast_operand-bits_as_a_float
	"frombits(bits(x:f32) ^ y:bv[32]):f32 = z:f32"
	"%1: frombits[(][(]bits[(]x:f32[)].y:bv\\[32\\][)][)]:f32 = z[\r\n]" REQUIRES bv)
add_repl_test(print_cast_operand-minimum_and_conversion
	"n min(x:f32, y:f32) = (f32) z:int[8]"
	"%1: bits[(]min[(]x:f32, y:f32[)][)] = bits[(][(]f32[)] z:int\\[8\\][)][\r\n]"
	REQUIRES bv)
# Under overflow off the cast stands around the sum that the rule makes wider.
add_repl_test(print_cast_operand-around_an_exact_sum
	"overflow off. (bv[9]) ({ 300 }:bv[9] + y:bv[8]) = z:bv[9]"
	"%1: [(]bv\\[9\\][)] [(][{] 300 [}]:bv\\[9\\][+]y:bv\\[8\\][)] = z[\r\n]"
	REQUIRES bv)
add_raw_repl_test(print_cast_operand-echo_reads_back
	"c=$(${TAU_RUN} -e '(bv[16]) x:bv[8] = {256}:bv[16]' 2>&1 | grep '^%1' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat ex x ($c)\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)
# a signed comparison in its normal form: the text is the formula again. Its
# constant had the 7 bits of 28, beside a term of 8, and was refused
add_raw_repl_test(print_cast_operand-signed_sum_and_number_reads_back
	"c=$(${TAU_RUN} -e 'n x:int[8] + {100}:int[8] < 0' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[8] (($c) <-> (x:int[8] + {100}:int[8] < 0))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
add_raw_repl_test(print_cast_operand-signed_sum_and_variable_reads_back
	"c=$(${TAU_RUN} -e 'n x:int[8] < y:int[8] + {1}:int[8]' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[8] all y:int[8] (($c) <-> (x:int[8] < y:int[8] + {1}:int[8]))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
add_raw_repl_test(print_cast_operand-signed_quotient_reads_back
	"c=$(${TAU_RUN} -e 'n {-3}:int[3] / x:int[3] > 0' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[3] (($c) <-> ({-3}:int[3] / x:int[3] > 0))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
add_raw_repl_test(print_cast_operand-signed_abs_of_a_shift_reads_back
	"c=$(${TAU_RUN} -e 'n x:int[8] != abs(y:int[8] >> {4})' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[8] all y:int[8] (($c) <-> (x:int[8] != abs(y:int[8] >> {4})))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
# nnf leaves the arithmetic as the lowering of signed numbers built it: its
# constants and its 0 have the width of the operand beside them
add_raw_repl_test(print_cast_operand-signed_nnf_constant_reads_back
	"c=$(${TAU_RUN} -e 'nnf z:int[8] < (x:int[8] / x:int[8]) >> {5}' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[8] all z:int[8] (($c) <-> (z:int[8] < (x:int[8] / x:int[8]) >> {5}))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
add_raw_repl_test(print_cast_operand-signed_nnf_zero_reads_back
	"c=$(${TAU_RUN} -e 'nnf {1}:int[3] % z:int[3] != x:int[3]' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"valid all x:int[3] all z:int[3] (($c) <-> ({1}:int[3] % z:int[3] != x:int[3]))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
# control: the same under `overflow off`, where the sum has one bit more
add_raw_repl_test(print_cast_operand-signed_sum_reads_back_off
	"c=$(${TAU_RUN} -e 'overflow off. n x:int[4] + {3}:int[4] < {0}:int[5]' 2>&1 | grep '^%1: ' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"overflow off. valid all x:int[4] (($c) <-> (x:int[4] + {3}:int[4] < {0}:int[5]))\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: T" FAIL_REGEX "%1: F|Incompatible" REQUIRES bv)
# control: a 1 outside the cast keeps devel's spelling in a core
add_repl_test(print_cast_operand-core_keeps_the_typed_1
	"unrealizable_core (bv[3]) 1:bv[2] = 1:bv[3]"
	"[(]bv\\[3\\][)] 1:bv\\[2\\] = 1:bv\\[3\\]" REQUIRES bv)
