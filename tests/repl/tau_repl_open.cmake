# tau_repl_open(<name>...)
#
# Known faults: each case asks for the right answer, which Tau does not give
# yet. As an `open` question of regressions/, it passes while Tau ends by itself
# with exit status 0 and does not give that answer, and fails as soon as it does,
# so that nobody overlooks the cure: then take its name out, and the case guards
# the repair. A crash, another exit status or a case that does not end fails it:
# the wanted pattern becomes a fail pattern, and without a pass pattern ctest
# asks for the exit status. (WILL_FAIL would turn each of these into a pass.)
function(tau_repl_open)
	foreach(_name IN LISTS ARGN)
		get_test_property("test_repl-${_name}" PASS_REGULAR_EXPRESSION _wanted)
		if(NOT _wanted)
			message(FATAL_ERROR "${_name}: an open case needs the pattern of the right answer")
		endif()
		set_tests_properties("test_repl-${_name}" PROPERTIES
			PASS_REGULAR_EXPRESSION ""
			FAIL_REGULAR_EXPRESSION "${TAU_REPL_ABNORMAL_END};${_wanted}")
	endforeach()
endfunction()
