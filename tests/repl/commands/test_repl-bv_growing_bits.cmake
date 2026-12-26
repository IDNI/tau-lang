# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#
# Bitvector questions with quantifier alternation or a functional quantifier
# that the bits decline on their first budget (a table of 2^20 nodes, no
# product of two values past 10 bits) are tried on the bits again, on tables
# that double, before cvc5 takes them: cvc5's instantiation ran for minutes
# on such questions. Without a memory limit the tables grow to 2^22 nodes,
# which hold products of two values of up to 12 bits; under one, to half of
# what the command may still add. Past that budget cvc5 decides as before.
# The bits decide exactly: a wrong verdict, an UNKNOWN or a limit fails a
# case.
#

include(add_repl_test)

set(_bits_fail "ssertion|terminate called|Segmentation|Aborted|dumped|UNKNOWN")

# Every square is the square of some value (itself): T at every width. A
# square is not a product of two values, and its bits fit: every bit of a
# square is a function of the 14 bits of one value (a few thousand nodes at
# most), and on the interleaved bits of x and y the equality y * y = x * x
# depends below a level only on the lower bits read and the difference of
# their squares, a few hundred thousand nodes in all at 14 bits, far below
# 2^22. They may fit the first table already: they guard the answer, not
# the retry, which product_join_12 and memory_limit_left_to_cvc5 test.
foreach(_w 12 14)
	add_repl_test(bv_growing_bits-squares_${_w}
		"valid all x:bv[${_w}] ex y:bv[${_w}] (y * y = x * x)"
		"%1: T[\r\n]" NO_TRACE
		FAIL_REGEX "%1: F|limit reached|${_bits_fail}"
		TIMEOUT 60 REQUIRES bv)
endforeach()

# The values x * y takes for some x set the bits of y's lowest set bit and
# above; those of x * y * 2 never set the lowest bit. They differ for y = 1:
# F. At 12 bits the product of two values fits the table of 2^22 nodes, and
# cvc5 alone does not finish on it.
add_repl_test(bv_growing_bits-product_join_12
	"valid (fex x:bv[12] (x * <:y>:bv[12])) = (fex x:bv[12] (x * <:y>:bv[12] * {2}:bv[12]))"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|limit reached|${_bits_fail}"
	TIMEOUT 120 REQUIRES bv)

# Under a memory limit the second attempt keeps within half of what the
# command may still add and leaves the rest to cvc5, which answers this one:
# no table of that budget holds a product of two 16-bit values, so the
# attempt declines it at once and never reaches the limit itself.
add_repl_test(bv_growing_bits-memory_limit_left_to_cvc5
	"valid all x:bv[16] all y:bv[16] ex z:bv[16] (z = x * y)"
	"%1: T[\r\n]" NO_TRACE
	FLAGS --memory-limit 1000
	FAIL_REGEX "%1: F|limit reached|${_bits_fail}"
	TIMEOUT 120 REQUIRES bv)

# What cvc5 then leaves unknown goes back to the bits with no bound of
# tau's own: only the user's limits stop them. The join of x * y over every
# 32-bit x is 0 exactly for y = 0, so sat answers T. Its bits, a product of
# two 32-bit values, fit no table of a fixed budget; were cvc5 to leave it,
# the bits run until the memory limit, which the command then reports. An
# UNKNOWN is an internal budget ending the decision and fails the case.
add_repl_test(bv_growing_bits-left_by_cvc5_stops_only_at_a_limit
	"sat (fex x (x * <:y>:bv[32])) = 0"
	"%1: T[\r\n]|memory limit reached" NO_TRACE
	FLAGS --memory-limit 300
	FAIL_REGEX "%1: F|undecided|${_bits_fail}"
	TIMEOUT 120 REQUIRES bv)
# control: the same question at 8 bits fits the bits and answers T under
# the same limit
add_repl_test(bv_growing_bits-left_by_cvc5_narrow_control
	"sat (fex x (x * <:y>:bv[8])) = 0"
	"%1: T[\r\n]" NO_TRACE
	FLAGS --memory-limit 300
	FAIL_REGEX "%1: F|limit reached|undecided|${_bits_fail}"
	TIMEOUT 60 REQUIRES bv)

# A model of a question with quantifier alternation is found on the bits
# too (bv_model_on_bits), one bit at a time. The first step of this game
# asks for an o[0] from which every i[1] has an answer o[1]: cvc5 alone took
# about 60 s for it over two bits, where the bits decide each question at
# once. The sat self-check runs the strategy and reads every clause on its
# trace, so a wrong model fails the case (an internal_error), as does the
# bitvector time limit.
add_repl_test(bv_growing_bits-model_with_alternation
	"sat always ([t > 0] -> ((i9[t]:bv[2] * (o9[t-1]:bv[2] | o9[t]:bv[2])) < ((o9[t-1]:bv[2] & i9[t]:bv[2]) ^ {3}:bv[2])))"
	"%1: T[\r\n]" NO_TRACE
	FLAGS --time-limit 60 --bv-solve-timeout 10
	# self_check_reads_undecided counts the always clause, which no finite
	# trace makes true
	FAIL_REGEX "%1: F|limit reached|[^_]undecided|contradict|${_bits_fail}"
	TIMEOUT 120 REQUIRES bv)
