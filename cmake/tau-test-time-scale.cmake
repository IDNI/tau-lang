# The time limits of the tests in a debug build.
#
# The limits are set for an optimized build. A debug (-O0) build runs a test 10
# to 40 times slower, slower still under ASan, so TAU_TEST_TIME_SCALE (default
# 10 for CMAKE_BUILD_TYPE Debug, else 1) multiplies every ctest TIMEOUT.
#
# The default is set in the function, not at include time: an including
# module guards itself globally, so a variable set here would reach only
# the first directory that includes it.

# Scales the tests of the current directory. A directory may call it more
# than once, so each test is scaled once.
function(tau_scale_test_time_limits)
	if(NOT DEFINED TAU_TEST_TIME_SCALE)
		if(CMAKE_BUILD_TYPE STREQUAL "Debug")
			set(TAU_TEST_TIME_SCALE 10)
		else()
			set(TAU_TEST_TIME_SCALE 1)
		endif()
	endif()
	if(TAU_TEST_TIME_SCALE EQUAL 1)
		return()
	endif()
	get_property(_tests DIRECTORY PROPERTY TESTS)
	foreach(_test ${_tests})
		get_test_property("${_test}" TAU_TIME_SCALED _done)
		if(_done)
			continue()
		endif()
		set_property(TEST "${_test}" PROPERTY TAU_TIME_SCALED TRUE)
		get_test_property("${_test}" TIMEOUT _timeout)
		if(_timeout)
			math(EXPR _timeout "${_timeout} * ${TAU_TEST_TIME_SCALE}")
			set_property(TEST "${_test}" PROPERTY TIMEOUT "${_timeout}")
		endif()
	endforeach()
endfunction()
