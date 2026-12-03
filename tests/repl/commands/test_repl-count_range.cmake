#
# A step, an offset, an index or a count is read as a 32-bit signed integer.
# A larger literal used to be cut to its low 32 bits without a word, so the
# formula that was decided was not the one written:
#   sat o1[4294967297]:sbf = 0 && o1[1]:sbf = 1    answered F (position 1 twice)
#   sat F [t = 2147483648]                         answered F (step -2147483648)
#   sat [t <= 2147483647]                          answered T (the bound + 1 wrapped)
# Such a literal is now refused. The limit is half the range, so that the sum
# of two accepted numbers, as a lookback added to a step, is exact.
#

include(add_repl_test)

# count_refused(<name> <command>)
function(count_refused name command)
	add_repl_test(count_range-${name} "${command}"
		"numeric literal is out of range: a step, offset, index, width or count is at most 1073741823"
		NO_FAIL_REGEX NO_TRACE FLAGS --color false)
endfunction()

count_refused(fixed_position "sat o1[4294967297]:sbf = 0 && o1[1]:sbf = 1")
count_refused(lookback
	"sat G (o1[t-4294967297]:sbf = 0) && o1[5]:sbf = 1 && o1[6]:sbf = 0")
count_refused(lookahead "sat G (o1[t+4294967297]:sbf = o1[t]:sbf)")
count_refused(clock_equal "sat F [t = 2147483648]")
count_refused(clock_bound "sat [t <= 2147483647]")
count_refused(clock_number_first "sat F [4294967296 = t]")
count_refused(just_above "sat F [t = 1073741824]")
count_refused(run_steps "run 4294967297 steps o1[t]:sbf = 0")
# o1[2147483648] used to print as o1[-2147483648], and f[4294967296] was stored
# as f[0].
count_refused(position_sign_bit "sat o1[2147483648]:sbf = 0")
count_refused(negative_position "sat o1[-2147483649]:sbf = 0")
count_refused(clock_under_always
	"sat G ([t = 4294967296] -> o1[t]:sbf = 1) && o1[0]:sbf = 0")
count_refused(recurrence_index "f[4294967296](x) := x.")
# Above 2^32 - 1 the digits themselves are refused (wasm32 reads node data
# as a 32-bit size_t), and above 2^64 - 1 they do not parse: the message is
# the same as below that bound, and the same on every target.
count_refused(beyond_64_bits "sat o1[99999999999999999999]:sbf = 0")
count_refused(history_position "%4294967297")

# Numbers within the limit are read as before.
add_repl_test(count_range-small_clock "sat F [t = 3]" ": T")
add_repl_test(count_range-small_position
	"sat o1[7]:sbf = 0 && o1[1]:sbf = 1" ": T")
add_repl_test(count_range-small_position_conflict
	"sat o1[1]:sbf = 0 && o1[1]:sbf = 1" ": F")
