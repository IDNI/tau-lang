# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#
# The cost of typing a large term under `overflow off`. Two scans grew with
# the size of the whole input instead of the part at hand: the types of an
# open scope were read by a scan of every entry the resolver ever made, once
# per typed node (a conjunction of many atoms), and "is this segment the
# result of an operator" scanned every constraint, once per segment (a sum
# of many terms). Both are linear now. The cases give the answer and a
# generous TIMEOUT: a slowdown of the typing past it fails them, a wrong
# answer fails them at once.
#

include(add_repl_test)

# A conjunction of <n> atoms over distinct variables: x_i + 1 = (i % 200) + 1,
# each of which holds for x_i = i % 200.
function(typing_cost_conjunction out n)
	set(_spec "")
	foreach(_i RANGE 1 ${n})
		math(EXPR _v "${_i} % 200 + 1")
		if(NOT _spec STREQUAL "")
			string(APPEND _spec " && ")
		endif()
		string(APPEND _spec "<:x${_i}>:bv[8] + {1}:bv[8] = {${_v}}:bv[9]")
	endforeach()
	set(${out} "${_spec}" PARENT_SCOPE)
endfunction()

# A sum of <n> terms of width 8 is <n> + 7 bits wide; it is 0 for all zeros.
function(typing_cost_sum out n)
	set(_spec "<:y1>:bv[8]")
	foreach(_i RANGE 2 ${n})
		string(APPEND _spec " + <:y${_i}>:bv[8]")
	endforeach()
	math(EXPR _w "${n} + 7")
	set(${out} "${_spec} = {0}:bv[${_w}]" PARENT_SCOPE)
endfunction()

typing_cost_conjunction(_conj 300)
add_repl_test(overflow_typing_cost-many_atoms
	"overflow off. sat ${_conj}"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|limit reached|rror"
	TIMEOUT 120 REQUIRES bv)

typing_cost_sum(_sum 300)
add_repl_test(overflow_typing_cost-long_sum
	"overflow off. sat ${_sum}"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|limit reached|rror"
	TIMEOUT 120 REQUIRES bv)

# Controls: the small cases keep their answers.
add_repl_test(overflow_typing_cost-control_sat
	"overflow off. sat <:x>:bv[8] + {1}:bv[8] = {3}:bv[9] && <:x> = {2}:bv[8]"
	"%1: T[\r\n]" NO_TRACE
	FAIL_REGEX "%1: F|limit reached|rror"
	REQUIRES bv)
add_repl_test(overflow_typing_cost-control_unsat
	"overflow off. sat <:x>:bv[8] + {1}:bv[8] = {3}:bv[9] && <:x> = {5}:bv[8]"
	"%1: F[\r\n]" NO_TRACE
	FAIL_REGEX "%1: T|limit reached|rror"
	REQUIRES bv)
