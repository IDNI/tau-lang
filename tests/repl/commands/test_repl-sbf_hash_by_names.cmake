# The order of the constants and clauses of a formula follows the hash of the
# tree nodes, and the hash of an sbf constant was the reference of its
# decision diagram: its node id and top variable number, which follow the
# order in which the process first met the names. So the same line printed
# another normal form, and solve and run chose another value, after a line
# that only met the names in another order. The hash is now one of the
# function and the names of its variables, and each pair below gives the
# same text whichever name the session met first.

include(add_repl_test)

set(_sbf_hash_or "x:sbf = {a}:sbf || x:sbf = {b}:sbf")

# normalize: devel printed x = { b }:sbf || x = { a }:sbf after {a}
foreach(_first a b)
	add_multiline_repl_test(sbf_hash_by_names-normalize_after_${_first}
		"%2: x = \\{ a \\}:sbf \\|\\| x = \\{ b \\}:sbf[\r\n]"
		"n {${_first}}:sbf" "normalize ${_sbf_hash_or}"
		FLAGS --benchmarks=false -S error)
endforeach()
add_repl_test(sbf_hash_by_names-normalize_fresh "normalize ${_sbf_hash_or}"
	"%1: x = \\{ a \\}:sbf \\|\\| x = \\{ b \\}:sbf[\r\n]" NO_TRACE)

# solve: devel gave x := { b }:sbf after {a}
foreach(_first a b)
	add_multiline_repl_test(sbf_hash_by_names-solve_after_${_first}
		"x := \\{ a \\}:sbf[\r\n]"
		"n {${_first}}:sbf" "solve ${_sbf_hash_or}"
		FLAGS --benchmarks=false -S error)
endforeach()

# run: devel wrote o1[0] := a after {a}
foreach(_first a b)
	add_multiline_repl_test(sbf_hash_by_names-run_after_${_first}
		"o1\\[0\\] := b[\r\n]"
		"n {${_first}}:sbf" "o1:sbf := out console"
		"run 1 steps G (o1[t] = {a}:sbf || o1[t] = {b}:sbf)"
		FLAGS --benchmarks=false -S error)
endforeach()

# Two names whose points meet: x1797752304051701911 and x923986317444864846
# hash alike, so {x1797752304051701911} and {x923986317444864846} do too, and
# their order was the order of the references, the order in which the session
# met the names. Two functions whose hashes meet are now ordered by their
# names: the first name splits them.
set(_sbf_hash_a "x1797752304051701911")
set(_sbf_hash_b "x923986317444864846")
set(_sbf_hash_meet "x:sbf = {${_sbf_hash_a}}:sbf || x:sbf = {${_sbf_hash_b}}:sbf")
set(_sbf_hash_pre_fresh "n {0}:sbf")
set(_sbf_hash_pre_after_a "n {${_sbf_hash_a}}:sbf")
set(_sbf_hash_pre_after_b "n {${_sbf_hash_b}}:sbf")
foreach(_case fresh after_a after_b)
	add_multiline_repl_test(sbf_hash_by_names-meet_normalize_${_case}
		"%2: x = \\{ ${_sbf_hash_b} \\}:sbf \\|\\| x = \\{ ${_sbf_hash_a} \\}:sbf[\r\n]"
		"${_sbf_hash_pre_${_case}}" "normalize ${_sbf_hash_meet}"
		FLAGS --benchmarks=false -S error)
	add_multiline_repl_test(sbf_hash_by_names-meet_solve_${_case}
		"x := \\{ ${_sbf_hash_b} \\}:sbf[\r\n]"
		"${_sbf_hash_pre_${_case}}" "solve ${_sbf_hash_meet}"
		FLAGS --benchmarks=false -S error)
endforeach()
