include(add_repl_test)

#
# Every demo runs to its end with no report it does not ask for.
#

# 7.4 runs without an LLM key, so UNKNOWN is part of its output.
set(TAU_DEMOS_SHOWING_UNKNOWN demo_7.4-nlang)

# A demo stops at its first error (--error-quits), except one that shows an
# error on purpose: a refusal it explains (a relative offset no head binds,
# lgrs of arithmetic, min of sbf, a bv width past its cap, a definition typed
# unlike the member it reads, A and E outside the ctl_star fragment, a run of an
# empty program set, a read before step 0 that a statement can depend on), a
# min or max that does not exist, a limit reached
# (a time limit, a memory limit), or an nlang
# question without a key.
set(TAU_DEMOS_SHOWING_ERRORS
	demo_1.3-recurrence_relations
	demo_2.1-solver
	demo_2.2-solver-min_max
	demo_2.3-solver-bitvectors
	demo_2.4-exact_bitvector_arithmetic
	demo_4.2-adt_functions_and_predicates
	demo_5.1-options_and_budgets
	demo_5.2-limits_and_refusals
	demo_6.1-ltl_operators_and_normalization
	demo_6.2-ltl_satisfiability_and_realizability
	demo_6.5-ctl_star
	demo_6.7-program_sets
	demo_6.8-reading_steps
	demo_7.1-qint
	demo_7.4-nlang)

file(GLOB _demos "${CMAKE_SOURCE_DIR}/demos/*.tau")
foreach(_demo ${_demos})
	get_filename_component(_name "${_demo}" NAME_WLE)
	file(READ "${_demo}" _text)
	set(_requires ltlsynt hostfs)
	foreach(_ba bv qint qlt hsb nlang)
		if(_text MATCHES ":${_ba}|--${_ba}[ \t]")
			list(APPEND _requires ${_ba})
		endif()
	endforeach()
	set(_fail "Unknown option|Syntax Error|Found temporal quantifier")
	if(NOT _name IN_LIST TAU_DEMOS_SHOWING_UNKNOWN)
		string(APPEND _fail "|UNKNOWN")
	endif()
	set(_options "")
	if(NOT _name IN_LIST TAU_DEMOS_SHOWING_ERRORS)
		set(_options " --error-quits")
	endif()
	add_raw_repl_test(demos-${_name}
		"\"${CMAKE_CURRENT_SOURCE_DIR}/../run_demo.sh\" ${TAU_RUN} \"${_demo}\"${_options}"
		"DEMO-END" TIMEOUT 120
		FAIL_REGEX "${_fail}"
		REQUIRES ${_requires})
endforeach()
