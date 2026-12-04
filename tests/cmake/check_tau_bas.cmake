# Checks the BA registry of cmake/tau_bas.cmake: the default pack is every
# in-tree manifest, in the order of TAU_BAS_DEFAULT_ORDER and then by id, less
# the BAs that do not support the target.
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
	message(STATUS "TAU_BAS=${TAU_BAS}")
	return()
endif()

if(NOT ROOT OR NOT WORK)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -DWORK=<scratch dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()
set(_self "${CMAKE_CURRENT_LIST_FILE}")

# Runs a scenario with the -D arguments of ARGS and records a failure unless
# it ends as <outcome> says, ok or error, and prints every line of TEXT.
function(expect name outcome)
	cmake_parse_arguments(_e "" "" "ARGS;TEXT" ${ARGN})
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DROOT=${ROOT}" ${_e_ARGS}
		-P "${_self}"
		RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
	set(why "")
	if(outcome STREQUAL "ok" AND NOT rc EQUAL 0)
		set(why " it failed;")
	elseif(outcome STREQUAL "error" AND rc EQUAL 0)
		set(why " it did not fail;")
	endif()
	foreach(text IN LISTS _e_TEXT)
		string(FIND "${out}" "${text}" at)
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
	TEXT "TAU_BAS=sbf,tau,qint,qlt,nlang,bv,hsb\n")
expect("a new manifest joins the default pack after the others" ok
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/tree"
		-DTAU_DEPS_TARGET=linux-x86_64
	TEXT "TAU_BAS=sbf,tau,qint,qlt,nlang,bv,hsb,zz\n")
expect("it leaves the pack of a target its manifest does not support" ok
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/tree"
		-DTAU_DEPS_TARGET=wasm32-emscripten
	TEXT "TAU_BAS=sbf,tau,qint,qlt\n"
		"skipping zz on wasm32-emscripten: not built there")
expect("the default order names no BA without a manifest" error
	ARGS -DSCENARIO=default "-DTAU_SOURCE_ROOT=${WORK}/short"
		-DTAU_DEPS_TARGET=linux-x86_64
	TEXT "TAU_BAS_DEFAULT_ORDER names 'nlang', which no manifest")

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the BA registry is not as expected:\n${_failures}")
endif()
message(STATUS "the BA registry is as expected")
