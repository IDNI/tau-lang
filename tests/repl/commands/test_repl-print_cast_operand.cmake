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
add_raw_repl_test(print_cast_operand-echo_reads_back
	"c=$(${TAU_RUN} -e '(bv[16]) x:bv[8] = {256}:bv[16]' 2>&1 | grep '^%1' | sed 's/^%1: //'); echo \"text=$c\"; ${TAU_RUN} -e \"sat ex x ($c)\" 2>&1 | grep -E '^%|Incompatible'"
	"text=[^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)
# control: a 1 outside the cast keeps devel's spelling in a core
add_repl_test(print_cast_operand-core_keeps_the_typed_1
	"unrealizable_core (bv[3]) 1:bv[2] = 1:bv[3]"
	"[(]bv\\[3\\][)] 1:bv\\[2\\] = 1:bv\\[3\\]" REQUIRES bv)
