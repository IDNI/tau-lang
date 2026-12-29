# See scripts/README.md. Only a layered Clang build can reuse a precompiled
# header here. The SDK and suites with their own node need the full bodies.
include_guard(GLOBAL)

option(TAU_SPLIT_HEADERS
	"Compile the engine's larger function templates in units of their own" OFF)
set(TAU_SPLIT_UNITS 40 CACHE STRING "Units the engine's functions are spread over")
set(TAU_SPLIT_REST 8 CACHE STRING "Units for the listed instances that stay in the headers")
set(TAU_SPLIT OFF)

if(TAU_SPLIT_HEADERS AND TAU_PACK_LAYERED AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	find_package(Python3 COMPONENTS Interpreter QUIET)
	if(NOT Python3_Interpreter_FOUND)
		message(STATUS "TAU_SPLIT_HEADERS ignored: no Python 3")
	else()
		set(TAU_SPLIT_DIR "${CMAKE_BINARY_DIR}/generated/split")
		set(TAU_SPLIT_COMMAND "${Python3_EXECUTABLE}" -B
			"${PROJECT_SOURCE_DIR}/scripts/split-headers.py"
			--src "${PROJECT_SOURCE_DIR}/src" --out "${TAU_SPLIT_DIR}"
			--tests "${PROJECT_SOURCE_DIR}/tests"
			--inner "${PROJECT_SOURCE_DIR}/src/pack_inner_instances.txt"
			--pack "${TAU_PACK_BASE_BAS}"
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
		# The splitter removes obsolete units before returning. Numeric order
		# also holds for split_rest_10 and for more than 100 body units.
		file(GLOB TAU_PACK_INSTANTIATION_SOURCES "${TAU_SPLIT_DIR}/units/split_*.cpp")
		list(SORT TAU_PACK_INSTANTIATION_SOURCES COMPARE NATURAL)
	endif()
endif()

# tau_split_rules(): the rule that runs the script, in the directory of the
# targets that use its files. A new header or source is found by the globs.
function(tau_split_rules)
	file(GLOB_RECURSE _dep CONFIGURE_DEPENDS
		"${PROJECT_SOURCE_DIR}/src/*.h" "${PROJECT_SOURCE_DIR}/src/*.cpp"
		"${PROJECT_SOURCE_DIR}/src/*.def"
		"${PROJECT_SOURCE_DIR}/tests/*.h" "${PROJECT_SOURCE_DIR}/tests/*.cpp")
	list(REMOVE_ITEM _dep "${PROJECT_SOURCE_DIR}/src/doctest.h")
	# Only the two filtered .def lists have copies. A promised output that
	# never appears would make Ninja run the splitter again on every build.
	file(GLOB_RECURSE _out "${TAU_SPLIT_DIR}/src/*")
	list(PREPEND _out ${TAU_PACK_INSTANTIATION_SOURCES})
	add_custom_command(OUTPUT ${_out}
		COMMAND ${TAU_SPLIT_COMMAND}
		DEPENDS ${_dep} "${PROJECT_SOURCE_DIR}/scripts/split-headers.py"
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
	# the nm that belongs to the compiler, where CMake has found an older one
	execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-prog-name=llvm-nm
		OUTPUT_VARIABLE _nm OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
	add_custom_command(TARGET ${t} POST_BUILD
		COMMAND ${TAU_SPLIT_COMMAND} --finish "$<TARGET_FILE:${t}>"
			--nm "${CMAKE_NM},${_nm}" --ar "${CMAKE_AR}"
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
		get_filename_component(_path "${_s}" ABSOLUTE)
		file(RELATIVE_PATH _r "${PROJECT_SOURCE_DIR}/src" "${_path}")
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
