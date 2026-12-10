include(add_repl_test)

#
# A qlt union that starts with `top` was all of Q, but the rest of it was
# still read: what a literal refuses (a zero denominator, an exponent past
# 10000) was refused after `top` as before it, with no verdict.
#
# On the branch where a qlt value is one rational, every union is refused as
# a set, `top` or not, before its parts are read: each case below, which
# answered with the refusal of its last part or (at the limit) T, is now the
# refusal of the union, and still gives no verdict.
#

# qlt_union_after_top(<name> <constant>)
function(qlt_union_after_top name constant)
	add_repl_test(qlt_union_after_top-${name} "sat {${constant}}:qlt = 1:qlt"
		"A qlt constant holds one rational"
		FAIL_REGEX "%[0-9]+[^\r\n]*: [TF][\r\n]|Assertion|Segmentation" NO_TRACE
		FLAGS --color false REQUIRES qlt)
endfunction()

qlt_union_after_top(zero_denominator "top | 1/0")
qlt_union_after_top(exponent_past_the_limit "top | 1e10001")
qlt_union_after_top(zero_denominator_first "1/0 | top")
qlt_union_after_top(exponent_first "1e10001 | top")
qlt_union_after_top(exponent_at_the_limit "top | 1e10000")
