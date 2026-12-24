# The spelling of a proper nonempty subset is up to the solver. Its printed
# value must parse in a fresh session and satisfy the original constraints.
set(whole [=[{ G o1[t]:str != { "a" }:str }:tau]=])
execute_process(COMMAND ${TAU} --color false --benchmarks false
	-e "solve x:tau != 0 && x < ${whole}"
	OUTPUT_VARIABLE solution ERROR_VARIABLE diagnostic RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR NOT solution MATCHES "x := ([^\r\n]+)")
	message(FATAL_ERROR "Expected a solution for x, got ${solution}${diagnostic}")
endif()
set(part "(${CMAKE_MATCH_1})")
execute_process(COMMAND ${TAU} --color false --benchmarks false
	-e "sat ${part} != 0 && ${part} < ${whole}"
	OUTPUT_VARIABLE verdict ERROR_VARIABLE diagnostic RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR NOT verdict MATCHES "%1: T[\r\n]")
	message(FATAL_ERROR "Reading back ${part} gave ${verdict}${diagnostic}")
endif()
