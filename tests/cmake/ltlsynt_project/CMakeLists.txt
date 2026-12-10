# The ltlsynt of the LTL suites, resolved as tests/repl/tau_repl_pack.cmake
# resolves it, written to ltlsynt.txt. Configured by
# tests/cmake/check_ltlsynt.cmake with -DTAU_SOURCE_DIR=<source dir> and
# -DTAU_SPOT_BIN=<the bin folder of a Spot package>; it needs no compiler.
cmake_minimum_required(VERSION 3.22.1)
project(tau_ltlsynt_check LANGUAGES NONE)

if(TAU_CHECK_FIND_PROGRAM_CACHE)
	# The entry a plain find_program leaves in the cache.
	find_program(TAU_LTLSYNT_PROGRAM ltlsynt HINTS "${TAU_SPOT_BIN}")
else()
	include("${TAU_SOURCE_DIR}/tests/repl/tau_repl_ltlsynt.cmake")
endif()

file(WRITE "${CMAKE_BINARY_DIR}/ltlsynt.txt" "${TAU_LTLSYNT_PROGRAM}\n")
