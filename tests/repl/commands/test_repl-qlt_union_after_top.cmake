include(add_repl_test)

#
# A qlt union that starts with `top` is all of Q, but the rest of it is still
# read: what a literal refuses (a zero denominator, an exponent past 10000)
# is refused after `top` as it is before it, and gives no verdict.
#

# qlt_union_after_top(<name> <constant> <refused literal>)
function(qlt_union_after_top name constant literal)
	add_repl_test(qlt_union_after_top-${name} "sat {${constant}}:qlt = 1:qlt"
		"Not a rational or a name as a qlt singleton \\(value=${literal}\\)"
		FAIL_REGEX "%[0-9]+[^\r\n]*: [TF][\r\n]" NO_TRACE
		FLAGS --color false REQUIRES qlt)
endfunction()

qlt_union_after_top(zero_denominator "top | 1/0" "1/0")
qlt_union_after_top(exponent_past_the_limit "top | 1e10001" "1e10001")
# controls: the same literals before `top`, refused before this change too
qlt_union_after_top(control-zero_denominator_first "1/0 | top" "1/0")
qlt_union_after_top(control-exponent_first "1e10001 | top" "1e10001")
# control: a literal at the limit after `top` leaves the union all of Q
add_repl_test(qlt_union_after_top-control-exponent_at_the_limit
	"sat {top | 1e10000}:qlt = 1:qlt" "%1[^\r\n]*: T[\r\n]"
	NO_TRACE REQUIRES qlt)
