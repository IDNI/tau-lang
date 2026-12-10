# check_temporal_cap_cli.cmake -DTAU=<launcher> -DOPTION=<option>: with
# OPTION --help, tau --help lists the time limit and neither removed step
# cap; otherwise tau OPTION 5 exits nonzero and names OPTION as unknown.
# Run with -P, without a shell, so that it runs on Windows as well.
if(OPTION STREQUAL "--help")
	execute_process(COMMAND "${TAU}" --help RESULT_VARIABLE rc
		OUTPUT_VARIABLE output ERROR_VARIABLE output)
	if(NOT "${rc}" STREQUAL "0" OR NOT output MATCHES "time-limit"
			OR output MATCHES "max-fixpoint-steps|max-flag-search-steps")
		message(FATAL_ERROR "unexpected help (exit ${rc}): ${output}")
	endif()
else()
	execute_process(COMMAND "${TAU}" "${OPTION}" 5 -e "get time-limit"
		RESULT_VARIABLE rc OUTPUT_VARIABLE output ERROR_VARIABLE output)
	string(FIND "${output}" "Unknown option (name=${OPTION})" cause)
	if(NOT "${rc}" MATCHES "^[1-9][0-9]*$" OR cause EQUAL -1)
		message(FATAL_ERROR "expected rejection of ${OPTION} (exit ${rc}): ${output}")
	endif()
endif()
