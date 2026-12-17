cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# A stream pattern typed in s or i matches a stream of a history entry.
# An entry is stamped with the direction of each stream (input or output),
# a typed pattern was not, and node equality compares that direction: the
# pattern "did not match anything" and the entry was printed unchanged.

include(add_repl_test)

add_repl_test(subst_stream_pattern-history_entry
	"n always o1[t]:sbf = 0. s %1 [o1[t]:sbf / o2[t]:sbf]"
	"%2: always o2\\[t\\]:sbf = 0[\r\n]"
	FAIL_REGEX "did not match|Error|[Aa]ssert")
add_repl_test(subst_stream_pattern-instantiate_history_entry
	"n always o1[t]:sbf = 0. i %1 [o1[t]:sbf / o2[t]:sbf]"
	"%2: always o2\\[t\\]:sbf = 0[\r\n]"
	FAIL_REGEX "did not match|Error|[Aa]ssert")
# control: the formula as typed, which was already right
add_repl_test(subst_stream_pattern-typed_control
	"s (always o1[t]:sbf = 0) [o1[t]:sbf / o2[t]:sbf]"
	"%1: always o2\\[t\\]:sbf = 0[\r\n]"
	FAIL_REGEX "did not match|Error|[Aa]ssert")
