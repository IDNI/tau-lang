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

# literal_refused(<name> <command> <bound text> <literal>): the command is
# refused with the message of its kind of number, naming the literal as
# written, and gives no numbered result.
function(literal_refused name command what literal)
	add_repl_test(count_range-${name} "${command}"
		"numeric literal is out of range: ${what} \\(value=${literal}\\)"
		FAIL_REGEX "%[0-9]+:" NO_TRACE FLAGS --color false)
endfunction()

# count_refused(<name> <command> <literal>)
function(count_refused name command literal)
	literal_refused(${name} "${command}"
		"a step, offset, index, width or count is at most 1073741823"
		${literal})
endfunction()

count_refused(fixed_position "sat o1[4294967297]:sbf = 0 && o1[1]:sbf = 1" 4294967297)
count_refused(lookback
	"sat G (o1[t-4294967297]:sbf = 0) && o1[5]:sbf = 1 && o1[6]:sbf = 0" 4294967297)
count_refused(lookahead "sat G (o1[t+4294967297]:sbf = o1[t]:sbf)" 4294967297)
count_refused(clock_equal "sat F [t = 2147483648]" 2147483648)
count_refused(clock_bound "sat [t <= 2147483647]" 2147483647)
count_refused(clock_number_first "sat F [4294967296 = t]" 4294967296)
count_refused(just_above "sat F [t = 1073741824]" 1073741824)
count_refused(run_steps "run 4294967297 steps o1[t]:sbf = 0" 4294967297)
# o1[2147483648] used to print as o1[-2147483648], and f[4294967296] was stored
# as f[0].
count_refused(position_sign_bit "sat o1[2147483648]:sbf = 0" 2147483648)
count_refused(negative_position "sat o1[-2147483649]:sbf = 0" 2147483649)
count_refused(clock_under_always
	"sat G ([t = 4294967296] -> o1[t]:sbf = 1) && o1[0]:sbf = 0" 4294967296)
count_refused(recurrence_index "f[4294967296](x) := x." 4294967296)
# A literal that does not parse at 64 bits is refused with the same message,
# on every target.
count_refused(beyond_64_bits "sat o1[99999999999999999999]:sbf = 0"
	99999999999999999999)

# A history position, %N, is at most 4294967295, which size_t holds on every
# target: above it the position is refused as out of range, in a formula and
# in the history command, whatever the history holds; up to it a missing
# entry is only missing.
function(history_refused name command literal)
	literal_refused(${name} "${command}"
		"a history position is at most 4294967295" ${literal})
endfunction()
history_refused(history_position "%4294967296" 4294967296)
history_refused(history_position_in_formula "sat %4294967296" 4294967296)
history_refused(history_command "history %4294967296" 4294967296)
history_refused(history_relative "%-4294967296" 4294967296)
add_repl_test(count_range-history_largest_position "%4294967295"
	"History location does not exist" FAIL_REGEX "out of range|%[0-9]+:"
	NO_TRACE FLAGS --color false)
add_repl_test(count_range-history_command_largest_position "history %4294967295"
	"History location does not exist|history is empty"
	FAIL_REGEX "out of range|%[0-9]+:" NO_TRACE FLAGS --color false)

# Numbers within the limit are read as before.
add_repl_test(count_range-small_clock "sat F [t = 3]" ": T")
add_repl_test(count_range-small_position
	"sat o1[7]:sbf = 0 && o1[1]:sbf = 1" ": T")
add_repl_test(count_range-small_position_conflict
	"sat o1[1]:sbf = 0 && o1[1]:sbf = 1" ": F")

# A clock constant of a run. Narrowed to 32 bits, [t < 4294967296] was
# [t < 0], and this run played o1[0] := 0 where 1 is right; an assertions
# build stopped on the narrowing. It is refused as any oversized literal is,
# and the run plays no step: no stream row, `o1[0] := 0` above all.
add_repl_test(count_range-run_clock_constant
	"run 1 step G (([t<4294967296] && o1[t]:sbf=1) || ([t>=4294967296] && o1[t]:sbf=0))"
	"numeric literal is out of range: a step, offset, index, width or count is at most 1073741823 \\(value=4294967296\\)"
	FAIL_REGEX "%[0-9]+:|:=|Execution step" NO_TRACE FLAGS --color false)
