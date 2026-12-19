#
# the window oracle: a strategy with many paths of W edges
#

include(add_repl_test)

# The window oracle checks every path of W edges of the strategy; it
# prepares each guard label once rather than once per edge of every path.
# Before, sbf_usu_2 spent most of its time preparing the same guards again.
# Every statement starts at step 0, so the reads are written forward, by the
# deepest lookback each formula had: the delay reads them back as before.
add_repl_test(ltl_window_oracle-sbf_usu_2
	"realizable (((o1[t+3]:sbf = i2[t+1]:sbf) until (o2[t+3]:sbf = {X | (Y & Z)}:sbf)) since (i1[t]:sbf = {Z}:sbf)) until (o1[t+3]:sbf = 1)"
	": T" NO_TRACE REQUIRES ltlsynt TIMEOUT 20)
add_repl_test(ltl_window_oracle-sbf_uos_2
	"realizable (i2[t+1]:sbf = o1[t]:sbf) until (((o2[t+3]:sbf = {X & Z}:sbf) since (i1[t+2]:sbf = {Y}:sbf)) until (o1[t+3]:sbf = 0))"
	": T" NO_TRACE REQUIRES ltlsynt TIMEOUT 20)
