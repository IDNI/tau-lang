#
# A printed core (explain) keeps the width of a 0 or 1 under a cast: the
# operand of a cast is typed on its own, so `(bv[2]) 1` reads back untyped.
#

include(add_repl_test)

add_raw_repl_test(print_cast_operand-explain_core_reads_back
	"c=$(${TAU_RUN} -e 'explain (bv[2])1:bv[1]!={1}' 2>&1 | grep -E '^ +[(]bv.2.*!='); echo \"core=$c\"; ${TAU_RUN} -e \"sat $c\" 2>&1 | grep '^%'"
	"core= *[(]bv\\[2\\][)] 1:bv\\[1\\] != [^~]*%1: F" FAIL_REGEX "%1: T|Incompatible" REQUIRES bv)
