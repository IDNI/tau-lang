#
# `select` stores the subformula at a new memory position (README
# "Subformula selection"). When the last position already held the same
# expression, the selection was not stored and printed the old position, so
# every later position number depended on the command before the selection:
# `T. select 1 %1. F. valid (%2) <-> (%-1)` answered F, and with the two
# middle commands swapped, `T. F. select 1 %1. valid (%2) <-> (%-1)`, T.
#

include(add_repl_test)

add_repl_test(select_history-same_value_new_position
	"T. select 1 %1. F. valid (%2) <-> (%-1)" "%4: T[\r\n]"
	NO_TRACE FLAGS -c false -B false)
add_repl_test(select_history-repeated_selection_new_position
	"T. F. select 1 %1. select 1 %1. history" "%4: T[\r\n]"
	NO_TRACE FLAGS -c false -B false)
add_repl_test(select_history-prints_new_position
	"T. select 1 %1" "%2: T[\r\n]" NO_TRACE FLAGS -c false -B false)
# Other results keep the last position when they repeat it.
add_repl_test(select_history-repeated_term_kept
	"T. T. history" "%1: T[\r\n]" FAIL_REGEX "%2:|Error" NO_TRACE FLAGS -c false -B false)
