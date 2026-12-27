# The engine compiled so that a change inside a function rebuilds one unit
# (-DTAU_SPLIT_HEADERS=ON, for a build folder in which the engine is changed and
# built again and again; it takes a layered build, cmake/tau-pack-shards.cmake,
# with clang and Python 3). A folder that is built once has no use for it. With
# gcc, which precompiles no header there, each unit would parse all of them.
#
# scripts/split-headers.py writes the headers of src again into
# ${TAU_SPLIT_DIR}/src, with the larger function templates only declared, and
# their bodies into ${TAU_SPLIT_DIR}/units, one unit for each. The library, the
# CLI and the suites include the written headers. The script writes a file only
# when its text changes, and Ninja then compiles only what reads it.
#
# The headers of src themselves stay what a user of the library, an algebra
# outside the tree and an artifact of `tau compile` include.
#
# Sets TAU_SPLIT and TAU_SPLIT_DIR, and replaces TAU_PACK_INSTANTIATION_SOURCES
# by the written units.
include_guard(GLOBAL)

option(TAU_SPLIT_HEADERS
	"Compile the engine's larger function templates in units of their own" OFF)
set(TAU_SPLIT_UNITS 40 CACHE STRING "Units the engine's functions are spread over")
set(TAU_SPLIT_REST 8 CACHE STRING "Units for the listed instances that stay in the headers")
set(TAU_SPLIT OFF)

if(TAU_SPLIT_HEADERS AND NOT TAU_PACK_LAYERED AND _why MATCHES "for the pack")
	# most often an older build folder, whose cache still names the algebras of
	# before: without a word it would compile the engine in one unit, for long
	message(WARNING "The engine is compiled the slow way, in one unit: "
		"src/pack_instances.def does not fit this build (${_why}), and this "
		"folder is configured with TAU_BAS=${TAU_BAS}. For the default algebras "
		"configure it again with -U TAU_BAS.")
endif()
if(TAU_SPLIT_HEADERS AND TAU_PACK_LAYERED AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	find_package(Python3 COMPONENTS Interpreter QUIET)
	string(REGEX REPLACE "^tau_ba<([^<>]*)>.*$" "\\1" _tau_split_pack "${TAU_PACK_FULL_BAS}")
	if(NOT Python3_Interpreter_FOUND)
		message(STATUS "TAU_SPLIT_HEADERS ignored: no Python 3")
	else()
		set(TAU_SPLIT_DIR "${CMAKE_BINARY_DIR}/generated/split")
		set(TAU_SPLIT_COMMAND "${Python3_EXECUTABLE}" -B
			"${PROJECT_SOURCE_DIR}/scripts/split-headers.py"
			--src "${PROJECT_SOURCE_DIR}/src" --out "${TAU_SPLIT_DIR}"
			--tests "${PROJECT_SOURCE_DIR}/tests"
			--inner "${PROJECT_SOURCE_DIR}/src/pack_inner_instances.txt"
			--pack "${_tau_split_pack}"
			--pack-header "${TAU_PACK_INCLUDE_DIR}/tau_pack.h"
			--units ${TAU_SPLIT_UNITS} --rest ${TAU_SPLIT_REST})
		# once now: the targets name the files it writes
		execute_process(COMMAND ${TAU_SPLIT_COMMAND}
			RESULT_VARIABLE _tau_split_result OUTPUT_VARIABLE _tau_split_said
			ERROR_VARIABLE _tau_split_error OUTPUT_STRIP_TRAILING_WHITESPACE)
		if(_tau_split_result)
			message(FATAL_ERROR "scripts/split-headers.py failed: ${_tau_split_error}\n"
				"-DTAU_SPLIT_HEADERS=OFF builds without it.")
		endif()
		message(STATUS "${_tau_split_said}")
		# the suites with a pack of their own; a changed list configures again
		include("${TAU_SPLIT_DIR}/tests.cmake")
		set(TAU_SPLIT ON)
		set(TAU_PACK_INSTANTIATION_SOURCES "")
		math(EXPR _last "${TAU_SPLIT_UNITS} - 1")
		foreach(_u RANGE ${_last})
			if(_u LESS 10)
				set(_u "0${_u}")
			endif()
			list(APPEND TAU_PACK_INSTANTIATION_SOURCES "${TAU_SPLIT_DIR}/units/split_${_u}.cpp")
		endforeach()
		math(EXPR _last "${TAU_SPLIT_REST} - 1")
		foreach(_u RANGE ${_last})
			list(APPEND TAU_PACK_INSTANTIATION_SOURCES "${TAU_SPLIT_DIR}/units/split_rest_${_u}.cpp")
		endforeach()
	endif()
endif()

# tau_split_rules(): the rule that runs the script, in the directory of the
# targets that use its files. A new header or source is found by the globs.
function(tau_split_rules)
	file(GLOB_RECURSE _in RELATIVE "${PROJECT_SOURCE_DIR}/src" CONFIGURE_DEPENDS
		"${PROJECT_SOURCE_DIR}/src/*.h" "${PROJECT_SOURCE_DIR}/src/*.cpp"
		"${PROJECT_SOURCE_DIR}/src/*.def")
	file(GLOB_RECURSE _tests CONFIGURE_DEPENDS
		"${PROJECT_SOURCE_DIR}/tests/*.h" "${PROJECT_SOURCE_DIR}/tests/*.cpp")
	list(REMOVE_ITEM _in doctest.h)   # put there by the configure step of the suites
	set(_out ${TAU_PACK_INSTANTIATION_SOURCES})
	set(_dep "")
	foreach(_f IN LISTS _in)
		list(APPEND _dep "${PROJECT_SOURCE_DIR}/src/${_f}")
		if(NOT _f MATCHES "(^|/)tests/")
			list(APPEND _out "${TAU_SPLIT_DIR}/src/${_f}")
		endif()
	endforeach()
	add_custom_command(OUTPUT ${_out}
		COMMAND ${TAU_SPLIT_COMMAND}
		DEPENDS ${_dep} ${_tests} "${PROJECT_SOURCE_DIR}/scripts/split-headers.py"
			"${PROJECT_SOURCE_DIR}/src/pack_inner_instances.txt"
			"${TAU_SPLIT_DIR}/inner_found.txt"
		COMMENT "Splitting the headers of src" VERBATIM)
	# the amalgamated header over the written ones
	set(_core "")
	foreach(_f IN LISTS TAU_CORE_HEADERS)
		if(NOT IS_ABSOLUTE "${_f}")
			list(APPEND _core "${TAU_SPLIT_DIR}/src/${_f}")
		else()
			list(APPEND _core "${_f}")
		endif()
	endforeach()
	add_custom_command(OUTPUT "${TAU_SPLIT_DIR}/include/tau.h"
		COMMAND ${CMAKE_COMMAND}
			-DTAU_HEADERS="${TAU_CORE_HEADERS}"
			-DTAU_HEADER_TEMPLATE="${TAU_HEADER_TEMPLATE}"
			-DTAU_HEADER="${TAU_SPLIT_DIR}/include/tau.h"
			-DTAU_SOURCE_DIR="${TAU_SPLIT_DIR}/src"
			-P ${PROJECT_SOURCE_DIR}/cmake/header.cmake
		DEPENDS ${_core} ${TAU_HEADER_TEMPLATE}
		COMMENT "Building the split tau.h")
	add_custom_target(tau_split ALL DEPENDS ${_out} "${TAU_SPLIT_DIR}/include/tau.h")
	add_dependencies(tau_split tau_header)
endfunction()

# tau_split_finish(<library>): once the library is archived, the script adds the
# instances for the packs inside the configured one that the archive refers to and
# no unit holds yet, and the units hold them from the next build on. So a new
# function needs no entry anywhere; src/pack_inner_instances.txt only saves a
# fresh build that step.
function(tau_split_finish t)
	string(REPLACE ";" "," _core "${TAU_CORE_HEADERS}")
	add_custom_command(TARGET ${t} POST_BUILD
		COMMAND ${TAU_SPLIT_COMMAND} --finish "$<TARGET_FILE:${t}>"
			--nm "${CMAKE_NM}" --ar "${CMAKE_AR}"
			--commands "${CMAKE_BINARY_DIR}/compile_commands.json"
			--core "${_core}"
		VERBATIM)
endfunction()

# tau_split_sources(<variable>): the sources of src in the list, by their
# written copies, which find the written headers beside them. A source's settings
# have to be set before.
function(tau_split_sources var)
	set(_o "")
	foreach(_s IN LISTS ${var})
		file(RELATIVE_PATH _r "${PROJECT_SOURCE_DIR}/src"
			"${CMAKE_CURRENT_SOURCE_DIR}/${_s}")
		if(IS_ABSOLUTE "${_s}")
			file(RELATIVE_PATH _r "${PROJECT_SOURCE_DIR}/src" "${_s}")
		endif()
		if(NOT _r MATCHES "^\\.\\." AND EXISTS "${PROJECT_SOURCE_DIR}/src/${_r}")
			list(APPEND _o "${TAU_SPLIT_DIR}/src/${_r}")
			# a source's own settings hold for its copy too
			foreach(_p IN ITEMS COMPILE_DEFINITIONS COMPILE_OPTIONS SKIP_PRECOMPILE_HEADERS)
				get_property(_set SOURCE "${_s}" PROPERTY ${_p} SET)
				if(_set)
					get_property(_v SOURCE "${_s}" PROPERTY ${_p})
					set_property(SOURCE "${TAU_SPLIT_DIR}/src/${_r}" PROPERTY ${_p} "${_v}")
				endif()
			endforeach()
		else()
			list(APPEND _o "${_s}")
		endif()
	endforeach()
	set(${var} "${_o}" PARENT_SCOPE)
endfunction()

# tau_split_target(<target>): the target includes the written headers.
function(tau_split_target t)
	target_include_directories(${t} BEFORE PRIVATE
		"${TAU_SPLIT_DIR}/include" "${TAU_SPLIT_DIR}/src")
	add_dependencies(${t} tau_split)
endfunction()
