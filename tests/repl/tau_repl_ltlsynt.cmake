# TAU_LTLSYNT_PROGRAM, the ltlsynt the LTL suites run: the one in TAU_SPOT_BIN
# when configure resolved a Spot package, else the first on the search path.
#
# The search runs on every configure and caches nothing: a Spot package moves
# to another folder when its store id changes, and a cached path would keep
# the old package while the tests take TAU_SPOT_BIN. A path the user gives
# (-DTAU_LTLSYNT_PROGRAM=...) is a cache entry, which the search keeps. An
# entry with find_program's own help string was cached by a find_program, not
# given by the user, and goes.
get_property(_tau_ltlsynt_help CACHE TAU_LTLSYNT_PROGRAM PROPERTY HELPSTRING)
if(_tau_ltlsynt_help STREQUAL "Path to a program.")
	unset(TAU_LTLSYNT_PROGRAM CACHE)
endif()
if(TAU_SPOT_BIN)
	find_program(TAU_LTLSYNT_PROGRAM ltlsynt PATHS "${TAU_SPOT_BIN}"
		NO_DEFAULT_PATH NO_CACHE)
endif()
find_program(TAU_LTLSYNT_PROGRAM ltlsynt NO_CACHE)
