# Checks the BA registry of cmake/tau_bas.cmake: the default pack is every
# in-tree manifest, in the order of TAU_BAS_DEFAULT_ORDER and then by id, less
# the BAs that do not support the target; an out-of-tree BA registers with
# the keys of a manifest, and no id registers twice.
#
# Each scenario is a run of this file with SCENARIO set, in a process of its
# own, so that the error a scenario expects ends that run only.
#
# Run as: cmake -DROOT=<source dir> -DWORK=<scratch dir> -P check_tau_bas.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(DEFINED SCENARIO)
	list(APPEND CMAKE_MODULE_PATH "${ROOT}/cmake")
	include(tau_bas)
	if(SCENARIO STREQUAL "pack")
		include("${EXTERNAL}")
		tau_resolve_ba_pack()
		tau_registered_ba_ids(_ids)
		foreach(_list SOURCES_EXTRA TESTS_RESOLVED)
			list(JOIN TAU_BA_${_list} "," _joined)
			message(STATUS "${_list}=${_joined}")
		endforeach()
		message(STATUS "REQUIRES=${TAU_BA_TEST_REQUIRES_test_x_mixed}")
		list(JOIN _ids "," _ids)
		message(STATUS "IDS=${_ids}")
	endif()
	message(STATUS "TAU_BAS=${TAU_BAS}")
	return()
endif()

if(NOT ROOT OR NOT WORK)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -DWORK=<scratch dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()
set(_self "${CMAKE_CURRENT_LIST_FILE}")

# Runs a scenario with the -D arguments of ARGS and records a failure unless
# it ends as <outcome> says, ok or error, and prints every text of TEXT. Blanks
# compare as one space, since CMake wraps the lines of an error.
function(expect name outcome)
	cmake_parse_arguments(_e "" "" "ARGS;TEXT" ${ARGN})
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DROOT=${ROOT}" ${_e_ARGS}
		-P "${_self}"
		RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
	string(REGEX REPLACE "[ \t\r\n]+" " " flat "${out}")
	set(why "")
	if(outcome STREQUAL "ok" AND NOT rc EQUAL 0)
		set(why " it failed;")
	elseif(outcome STREQUAL "error" AND rc EQUAL 0)
		set(why " it did not fail;")
	endif()
	foreach(text IN LISTS _e_TEXT)
		string(REGEX REPLACE "[ \t\r\n]+" " " text "${text}")
		string(FIND "${flat}" "${text}" at)
		if(at EQUAL -1)
			string(APPEND why " it did not print '${text}';")
		endif()
	endforeach()
	if(why)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}:${why}\n${out}")
	endif()
endfunction()

# The tree the scenarios glob: a copy of every in-tree manifest, and zz, which
# a test target does not support. The short tree lacks nlang.
file(REMOVE_RECURSE "${WORK}")
file(GLOB _manifests "${ROOT}/src/boolean_algebras/*/ba.cmake")
foreach(_manifest IN LISTS _manifests)
	get_filename_component(_dir "${_manifest}" DIRECTORY)
	get_filename_component(_id "${_dir}" NAME)
	file(COPY "${_manifest}" DESTINATION "${WORK}/tree/boolean_algebras/${_id}")
endforeach()
file(WRITE "${WORK}/tree/boolean_algebras/zz/ba.cmake" [=[
set(TAU_BA_ID zz)
set(TAU_BA_TYPE zz_ba)
set(TAU_BA_HEADER boolean_algebras/zz/zz.h)
set(TAU_BA_UNSUPPORTED_TARGETS wasm32-emscripten)
set(TAU_BA_UNSUPPORTED_REASON_wasm32-emscripten "not built there")
]=])
file(COPY "${WORK}/tree/" DESTINATION "${WORK}/short")
file(REMOVE_RECURSE "${WORK}/short/boolean_algebras/nlang")

expect("the default pack of the source tree" ok
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64
	TEXT "TAU_BAS=sbf,tau,qint,qlt,nlang,bv,hsb,str\n")
expect("a new manifest joins the default pack after the others" ok
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/tree"
		-DTAU_DEPS_TARGET=linux-x86_64
	TEXT "TAU_BAS=sbf,tau,qint,qlt,nlang,bv,hsb,str,zz\n")
expect("it leaves the pack of a target its manifest does not support" ok
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/tree"
		-DTAU_DEPS_TARGET=wasm32-emscripten
	TEXT "TAU_BAS=sbf,tau,qint,qlt,str\n"
		"skipping zz on wasm32-emscripten: not built there")
expect("the default order names no BA without a manifest" error
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/short"
		-DTAU_DEPS_TARGET=linux-x86_64
	TEXT "TAU_BAS_DEFAULT_ORDER names 'nlang', which no manifest")

# Out-of-tree registrations, each a file of its own as -DTAU_EXTERNAL_BAS takes.
file(WRITE "${WORK}/x/register.cmake" [=[
set(TAU_BA_TEST_REQUIRES_test_x_mixed bv)
tau_register_ba(x
	PATH    "${CMAKE_CURRENT_LIST_DIR}"
	HEADER  x.h
	TYPE    x_ba
	SOURCES x.cpp
	TESTS   tests/test_x.cpp tests/test_x_mixed.cpp
	UNSUPPORTED_TARGETS wasm32-emscripten
	UNSUPPORTED_REASON_wasm32-emscripten "no wasm build of x")
]=])
file(WRITE "${WORK}/sbf/register.cmake" [=[
tau_register_ba(sbf PATH "${CMAKE_CURRENT_LIST_DIR}" HEADER sbf2.h TYPE sbf2)
]=])
file(WRITE "${WORK}/twice/register.cmake" [=[
tau_register_ba(y PATH "${CMAKE_CURRENT_LIST_DIR}" HEADER y.h TYPE y_ba)
tau_register_ba(y PATH "${CMAKE_CURRENT_LIST_DIR}" HEADER y.h TYPE y_ba)
]=])
file(WRITE "${WORK}/unknown/register.cmake" [=[
tau_register_ba(z PATH "${CMAKE_CURRENT_LIST_DIR}" HEADER z.h TYPE z_ba
	SOURCE z.cpp)
]=])
file(WRITE "${WORK}/target/register.cmake" [=[
tau_register_ba(z PATH "${CMAKE_CURRENT_LIST_DIR}" HEADER z.h TYPE z_ba
	UNSUPPORTED_TARGETS wasm64-emscripten)
]=])

expect("an out-of-tree BA resolves as a manifest does" ok
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau,x
		"-DEXTERNAL=${WORK}/x/register.cmake"
	TEXT "SOURCES_EXTRA=${WORK}/x/x.cpp\n"
		",${WORK}/x/tests/test_x.cpp,${WORK}/x/tests/test_x_mixed.cpp\n"
		"REQUIRES=bv\n")
expect("every id is registered once" ok
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau,x
		"-DEXTERNAL=${WORK}/x/register.cmake"
	TEXT "IDS=x;bv;hsb;nlang;qint;qlt;sbf;tau\n")
expect("a target an out-of-tree BA does not support refuses it" error
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=wasm32-emscripten -DTAU_BAS=sbf,tau,x
		"-DEXTERNAL=${WORK}/x/register.cmake"
	TEXT "BA 'x' does not support target 'wasm32-emscripten': no wasm build of x")
expect("an out-of-tree BA cannot take an in-tree id" error
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau
		"-DEXTERNAL=${WORK}/sbf/register.cmake"
	TEXT "BA id 'sbf' is registered twice"
		"${WORK}/sbf/register.cmake" "${ROOT}/src/boolean_algebras/sbf/ba.cmake")
expect("an id cannot register twice" error
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau,y
		"-DEXTERNAL=${WORK}/twice/register.cmake"
	TEXT "BA id 'y' is registered twice")
expect("an unknown argument is an error" error
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau,z
		"-DEXTERNAL=${WORK}/unknown/register.cmake"
	TEXT "tau_register_ba(z): unknown arguments SOURCE")
expect("an unknown target is an error" error
	ARGS -DSCENARIO=pack "-DTAU_SOURCE_ROOT=${ROOT}/src"
		-DTAU_DEPS_TARGET=linux-x86_64 -DTAU_BAS=sbf,tau,z
		"-DEXTERNAL=${WORK}/target/register.cmake"
	TEXT "unknown target 'wasm64-emscripten'")

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the BA registry is not as expected:\n${_failures}")
endif()
message(STATUS "the BA registry is as expected")
