include(tau_repl_pack)

# include(add_blasting_test) to register blasting checks on open scopes.

# Per-test timeout (s).
set(TAU_BLASTING_TEST_TIMEOUT 1200)

# Resolve the checker path HERE, at include time, not inside the function.
set(TAU_BLASTING_CHECKER "${CMAKE_CURRENT_LIST_DIR}/compare_blasting.sh")

# add_blasting_equiv_test(<name> <variable> <width> <formula>
#	[NO_QUANTIFIER] [NO_DEFINITIONAL_ELIMINATION]
#	[REQUIRES ltlsynt|hostfs|<ba-id> ...])
# <formula> leaves <variable>:bv[<width>] free; the checker compares the
# blasted residual with the formula at each of its 2^<width> values.
# NO_QUANTIFIER also requires a residual without a quantifier.
# NO_DEFINITIONAL_ELIMINATION turns that pass off for the blasting run: it
# solves a block variable an equation such as x + c = y defines, so the
# block would never reach the blaster.
function(add_blasting_equiv_test test_name variable width formula)
	cmake_parse_arguments(PARSE_ARGV 4 _tau
		"NO_QUANTIFIER;NO_DEFINITIONAL_ELIMINATION" "" REQUIRES)
	tau_repl_gate_case("test_repl-${test_name}" formula)
	if(NOT width MATCHES "^[1-4]$")
		message(FATAL_ERROR "test_repl-${test_name}: the free variable "
			"must be 1 to 4 bits wide, not ${width}")
	endif()
	string(FIND "${formula}" "${variable}:bv[${width}]" _tau_at)
	if(_tau_at EQUAL -1)
		message(FATAL_ERROR "test_repl-${test_name}: the formula does not "
			"declare ${variable}:bv[${width}]")
	endif()
	set(_tau_checks)
	if(_tau_NO_QUANTIFIER)
		list(APPEND _tau_checks no-quantifier)
	endif()
	if(_tau_NO_DEFINITIONAL_ELIMINATION)
		list(APPEND _tau_checks no-definitional-elimination)
	endif()
	add_test(NAME "test_repl-${test_name}"
		COMMAND ${TAU_REPL_BASH} "${TAU_BLASTING_CHECKER}"
			"${TAU_RUN_FILE}" "${variable}" "${width}" "${formula}"
			${_tau_checks})
	# No PASS_REGULAR_EXPRESSION: the script's EXIT CODE is the verdict.
	set_tests_properties("test_repl-${test_name}" PROPERTIES
		TIMEOUT ${TAU_BLASTING_TEST_TIMEOUT})
	if(TAU_ADDRESS_SANITIZER)
		# The asan shadow memory needs more address space than the limit.
		set_tests_properties("test_repl-${test_name}" PROPERTIES
			ENVIRONMENT "TAU_BLASTING_NO_MEMORY_LIMIT=1")
	endif()
	tau_repl_measure_case("test_repl-${test_name}")
	tau_repl_disable_skipped("test_repl-${test_name}")
endfunction()
