# Checks the ltlsynt the LTL suites run (tests/repl/tau_repl_ltlsynt.cmake)
# through configures of tests/cmake/ltlsynt_project that keep their cache: it
# follows TAU_SPOT_BIN to a new Spot package, ahead of an ltlsynt the search
# path holds, keeps a path the user gave, and replaces the entry a plain
# find_program cached.
#
# Run as: cmake -DROOT=<source dir> -DWORK=<scratch dir> -DGENERATOR=<name>
#               [-DMAKE_PROGRAM=<path>] -P check_ltlsynt.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT OR NOT WORK OR NOT GENERATOR)
	message(FATAL_ERROR "usage: cmake -DROOT=<source dir> -DWORK=<scratch dir> "
		"-DGENERATOR=<name> [-DMAKE_PROGRAM=<path>] -P ${CMAKE_CURRENT_LIST_FILE}")
endif()
# The variables of a developer's shell that would add to the search.
set(_clean)
foreach(_var CMAKE_PREFIX_PATH CMAKE_PROGRAM_PATH CMAKE_TOOLCHAIN_FILE)
	list(APPEND _clean "--unset=${_var}")
endforeach()
set(_make_program)
if(MAKE_PROGRAM)
	set(_make_program "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}")
endif()
file(REMOVE_RECURSE "${WORK}")

# Two Spot packages and a folder of the search path, each with an ltlsynt
# of its own; a Windows host finds the one named ltlsynt.exe.
foreach(_folder old/bin new/bin path)
	file(MAKE_DIRECTORY "${WORK}/${_folder}")
	foreach(_name ltlsynt ltlsynt.exe)
		file(WRITE "${WORK}/${_folder}/${_name}" "#!/bin/sh\n")
		file(CHMOD "${WORK}/${_folder}/${_name}"
			PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
	endforeach()
endforeach()

# expect(<case> <build> <folder> <-D...>): a configure of the project in
# WORK/<build>, with the -D arguments, resolves an ltlsynt in <folder>.
function(expect name build want)
	set(dir "${WORK}/${build}")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${_clean}
			"${CMAKE_COMMAND}" -S "${ROOT}/tests/cmake/ltlsynt_project"
			-B "${dir}" -G "${GENERATOR}" ${_make_program}
			"-DTAU_SOURCE_DIR=${ROOT}" ${ARGN}
		RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
	if(NOT rc EQUAL 0 OR NOT EXISTS "${dir}/ltlsynt.txt")
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the configure failed\n${out}${err}")
		return()
	endif()
	file(STRINGS "${dir}/ltlsynt.txt" got LIMIT_COUNT 1)
	get_filename_component(got_dir "${got}" DIRECTORY)
	if(NOT got_dir STREQUAL want)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the configure resolved '${got}', expected one in '${want}'")
	endif()
endfunction()

set(_old "-DTAU_SPOT_BIN=${WORK}/old/bin")
set(_new "-DTAU_SPOT_BIN=${WORK}/new/bin")
expect("a Spot package" package "${WORK}/old/bin" ${_old})
expect("a new Spot package, the cache kept" package "${WORK}/new/bin" ${_new})
expect("a Spot package and an ltlsynt on the search path" searched
	"${WORK}/new/bin" ${_new} "-DCMAKE_PROGRAM_PATH=${WORK}/path")
expect("no Spot package and an ltlsynt on the search path" searched
	"${WORK}/path" -DTAU_SPOT_BIN=)
expect("a path the user gave" user "${WORK}/mine"
	${_old} "-DTAU_LTLSYNT_PROGRAM=${WORK}/mine/ltlsynt")
expect("a path the user gave, a new Spot package" user "${WORK}/mine" ${_new})
expect("an entry find_program cached" cached "${WORK}/old/bin"
	${_old} -DTAU_CHECK_FIND_PROGRAM_CACHE=ON)
expect("an entry find_program cached, a new Spot package" cached
	"${WORK}/new/bin" ${_new} -DTAU_CHECK_FIND_PROGRAM_CACHE=OFF)

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	string(JOIN "\n" _report ${_failures})
	message(FATAL_ERROR "${_report}")
endif()
message(STATUS "Every configure resolved the ltlsynt expected")
