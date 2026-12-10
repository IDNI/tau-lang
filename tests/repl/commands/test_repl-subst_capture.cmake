#
# A variable that `select` takes out of its binder keeps the binder's
# number, which is what lets `s %1 [%2 / %]` put an edited selection back
# under that binder. Substituted into another expression, the same number
# could be bound there: after `select 3 all z (z = 0)` (the z),
# `i (all y (x = y)) [x/%]` read `all y (y = y)` and `sat %` answered T.
# `s` and `i` now refuse a step that could capture such a variable: the
# result has a binder and the input holds a free number, or a replacement
# holds one its own pattern does not hold (no put-back). Put-backs and steps
# without a binder work as before.
#

include(add_repl_test)

set(_refused "where a binder could capture")

function(capture_refused name session)
	add_repl_test(subst_capture-${name} "${session}" "${_refused}"
		NO_FAIL_REGEX NO_TRACE FLAGS -c false -B false)
endfunction()

# The capture cases: refused.
capture_refused(instantiation_not_captured
	"select 3 all z (z = 0). i (all y (x = y)) [x/%]")
capture_refused(substitution_not_captured
	"select 3 all z (z = 0). s (all y (r = y)) [r / %]")
capture_refused(input_from_history
	"all y (x = y). select 3 all z (z = 0). i %1 [x/%]")
capture_refused(nested_binders
	"select 3 all z (z = 0). i (all y ex w (x = w && y = w)) [x/%]")
capture_refused(binder_in_input_two_groups
	"select 3 all z (z = 0). i (all y (y = 0) || x != w) [x/%1][w/%1]")
# a binder the replacement brings beside the input's own free number
# (refused as a precaution here: the renumbering may give it that number)
capture_refused(binder_added_later
	"select 3 all z (z = 0). i (x = 0 && w = 0) [x / %1]. s %2 [w = 0 / all y (x = y)]")
capture_refused(input_free_numbers_beside_new_binder
	"all x all y (x = y || q = 0). select 2 %1. s % [q = 0 / ex u (u = 0 && r = 0)]")
# each pair is decided with its own pattern: the put-back of %2 does not
# hold the number of %3, which q does not carry
capture_refused(put_back_beside_other_pair
	"all x (x = 0 || q = 0). select 3 %1. select 3 all z (z = 0). s %1 [%2 / F, q / %3]")
# a pattern that holds the number matches one occurrence of it, and the
# binder the replacement brings would take the other: the edit inside a
# selection that holds a quantifier is refused
capture_refused(pattern_matches_one_occurrence
	"all x ex y (y != x && x = 0). select 2 %1. select 7 %1. s %2 [%3 / ex u (u = 0)]")
# The message says what to do.
add_repl_test(subst_capture-refusal_says_what_to_do
	"select 3 all z (z = 0). i (all y (x = y)) [x/%]"
	"put the selection back where it came from" NO_FAIL_REGEX NO_TRACE
	FLAGS -c false -B false)

# Without a binder nothing can be captured: one selection stays one
# variable, a user's own b1 stays another variable.
add_repl_test(subst_capture-input_and_replacement_one_variable
	"all x (x = 0 && w = 0). select 2 %1. select 4 %1. i (v != 0) [v / %3]. s %2 [w = 0 / %4]. sat %"
	"%[56]: F[\r\n]" NO_TRACE FLAGS -c false -B false)
add_repl_test(subst_capture-selection_beside_user_b1
	"select 3 all z (z = 0). s (b1 = 0 && x != 0) [x / %1]. sat %"
	"%3: T[\r\n]" NO_TRACE FLAGS -c false -B false)
add_repl_test(subst_capture-selection_as_pattern
	"select 3 all z (z = 0). i (x = 0) [x / %1]. s %2 [%1 / 1]"
	"%3: F[\r\n]" NO_TRACE FLAGS -c false -B false)
# The put-backs (help select) bind the selection again.
add_repl_test(subst_capture-put_back_after_qelim
	"all x ex y (y = 0 && x = 1). select 2 %1. qelim %. s %1 [%2 / %]"
	"%4: all b1 b1' = 0[\r\n]" NO_TRACE FLAGS -c false -B false)
add_repl_test(subst_capture-put_back_constant
	"all x (x = 0 || x != 0). select 2 %1. s %1 [%2 / T]. valid %"
	"%3: all b1 T[\r\n].*%4: T[\r\n]" NO_TRACE FLAGS -c false -B false)
add_repl_test(subst_capture-put_back_of_an_edit
	"ex x (x = 0 && w = 0). select 2 %1. select 4 %1. i (v != 0) [v / %3]. s %2 [w = 0 / %4]. s %1 [%2 / %5]. sat %"
	"%[5-7]: F[\r\n]" FAIL_REGEX ": T[\r\n]" NO_TRACE FLAGS -c false -B false)
add_repl_test(subst_capture-same_selection_kept
	"all x (x = 0 && w = 0). select 2 %1. s %2 [w = 0 / %2]. valid % <-> %2"
	"%3: b1 = 0 && b1 = 0 && w = 0[\r\n].*%4: T[\r\n]"
	NO_TRACE FLAGS -c false -B false)
# The selected variable keeps the name it is printed with.
add_repl_test(subst_capture-selection_name_kept
	"select 3 all z (z = 0)" "%1: b1[\r\n]" NO_TRACE FLAGS -c false -B false)
