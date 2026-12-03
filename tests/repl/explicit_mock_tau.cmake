# A stand-in for tau in the self-test of check_explicit_verdicts.cmake (run
# as `cmake -P explicit_mock_tau.cmake <tau arguments>`): it answers a
# `sat` with `%1: F`, and an `explicit` with a refusal on standard error and
# a rewrite on standard output, which the checker must not take for a
# refusal (sixth review). For a formula with o9 it answers `sat` twice,
# which the checker must not take for one verdict (seventh review); with
# o8 a verdict and another numbered line (eighth review).
set(_cmd "")
math(EXPR _last "${CMAKE_ARGC} - 1")
foreach(_i RANGE ${_last})
	if(CMAKE_ARGV${_i} MATCHES "^(sat|valid|explicit|explicit_valid) ")
		set(_cmd "${CMAKE_ARGV${_i}}")
	endif()
endforeach()
if(_cmd MATCHES "^explicit")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "T.")
	message("not rewritten: a stand-in refusal")
elseif(_cmd MATCHES "o9")
	# two answers to one command (the second self-test)
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "%1: F")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "%2: T")
elseif(_cmd MATCHES "o8")
	# a verdict and a second numbered line that is no verdict (the third
	# self-test)
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "%1: F")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "%2: x = 0")
else()
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "%1: F")
endif()
