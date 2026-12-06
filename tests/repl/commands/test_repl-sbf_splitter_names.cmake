# The atom the sbf splitter adds to a value is named by that value's names:
# `x<k>` for the least k that names none of its atoms. Before, it was the
# variable one past the value's highest engine id, whose name followed the
# order in which the session had first seen names, so the same command gave
# another value after other commands. Each group below runs one command after
# different histories and expects the same text; devel's text (4641b3a1b) is
# in the comments. The two controls pass on devel too: there splitter_one is
# the variable with id 1, which a session that has seen no name calls x1.

include(add_repl_test)

# A value below {a}: one clause, so every splitter adds an atom.
# devel: o1[0] := a x2'
add_repl_test(sbf_splitter_names-fresh_session
	"o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a}:sbf)"
	"o1\\[0\\] := a x1'[\r\n]" NO_TRACE)
# devel: o1[0] := a x3'
add_repl_test(sbf_splitter_names-after_another_name
	"n {b}:sbf. o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a}:sbf)"
	"o1\\[0\\] := a x1'[\r\n]" NO_TRACE)
# devel: o1[0] := a b' (the engine's new variable was the session's b)
add_repl_test(sbf_splitter_names-after_two_names
	"n {a}:sbf. n {b}:sbf. o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a}:sbf)"
	"o1\\[0\\] := a x1'[\r\n]" NO_TRACE)
# A name x1 the session saw first, outside the value split.
# devel: o1[0] := a x3'
add_repl_test(sbf_splitter_names-after_the_name_x1
	"n {x1}:sbf. o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a}:sbf)"
	"o1\\[0\\] := a x1'[\r\n]" NO_TRACE)

# A value that names x1 itself: the atom is x2.
# devel: o1[0] := a x1 x3'
add_repl_test(sbf_splitter_names-value_naming_x1
	"o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a x1}:sbf)"
	"o1\\[0\\] := a x1 x2'[\r\n]" NO_TRACE)
# devel: o1[0] := a x1 x4'
add_repl_test(sbf_splitter_names-value_naming_x1_after_x2
	"n {x2}:sbf. o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] < {a x1}:sbf)"
	"o1\\[0\\] := a x1 x2'[\r\n]" NO_TRACE)

# splitter_one, the bad splitter of 1, is x1.
# control, as on devel (there the variable with id 1, here x1 by name)
add_repl_test(sbf_splitter_names-splitter_one_run
	"o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] != 1)"
	"o1\\[0\\] := x1'[\r\n]" NO_TRACE)
# devel: o1[0] := b' (the first name the session saw)
add_repl_test(sbf_splitter_names-splitter_one_run_after_another_name
	"n {b}:sbf. o1:sbf := out console. run 1 steps G (o1[t] != 0 && o1[t] != 1)"
	"o1\\[0\\] := x1'[\r\n]" NO_TRACE)
# control, as on devel
add_repl_test(sbf_splitter_names-splitter_one_solve
	"solve x:sbf != 0 && y:sbf != 0 && x & y = 0"
	"y := \\{ x1 \\}:sbf[\r\n]+[ \t]*x := \\{ x1' \\}:sbf[\r\n]" NO_TRACE)
# devel: y := { a }:sbf and x := { a' }:sbf
add_repl_test(sbf_splitter_names-splitter_one_solve_after_another_name
	"n {a}:sbf. solve x:sbf != 0 && y:sbf != 0 && x & y = 0"
	"y := \\{ x1 \\}:sbf[\r\n]+[ \t]*x := \\{ x1' \\}:sbf[\r\n]" NO_TRACE)
