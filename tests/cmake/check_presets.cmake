# Checks the presets of CMakePresets.json:
#
# - as ./dev reads them through cmake/tau-preset-info.cmake: the build folder,
#   the test preset and the toolchain file of presets whose name alone does
#   not tell them;
# - the release-, devel-, debug- and relwithdebinfo- twins of a preset build
#   the same content: the same TAU_BUILD_* options and the same pack;
# - the MSVC presets, which name their pack, name the BAs of the default pack
#   of their target.
#
# The default pack of a target comes from a run of this file with SCENARIO
# set, which includes cmake/tau_bas.cmake as a configure does.
#
# Run as: cmake -DROOT=<source dir> -P check_presets.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

if(DEFINED SCENARIO)
	list(APPEND CMAKE_MODULE_PATH "${ROOT}/cmake")
	include(tau_bas)
	message(STATUS "TAU_BAS=${TAU_BAS}")
	return()
endif()

include("${ROOT}/cmake/tau-preset-info.cmake")
tau_presets_load()

# Records a failure unless the script mode of tau-preset-info.cmake prints
# <folder>, <tests> and <toolchain> for <preset>.
function(expect_info preset folder tests toolchain)
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DTAU_PRESET=${preset}"
		-P "${ROOT}/cmake/tau-preset-info.cmake"
		RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
	set(want "binary_dir=${folder}\ntest_preset=${tests}\ntoolchain=${toolchain}\n")
	if(NOT rc EQUAL 0 OR NOT out STREQUAL want)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${preset}: expected\n${want}got\n${out}${err}")
	endif()
endfunction()

# The gcc and the relwithdebinfo pack presets, whose folders are named after
# the platform or the pack and not after the content; coverage, which runs
# tests without "test" in its name; the cross toolchains; no preset at all.
expect_info(release-gcc-tau build/release-gcc 0 "")
expect_info(devel-gcc-tau build/devel-gcc 0 "")
expect_info(debug-gcc-tau build/debug-gcc 0 "")
expect_info(relwithdebinfo-gcc-tau build/relwithdebinfo-gcc 0 "")
expect_info(release-gcc-all build/release-gcc 1 "")
expect_info(relwithdebinfo-tests-nobv build/relwithdebinfo-nobv 1 "")
expect_info(relwithdebinfo-tests-bvonly build/relwithdebinfo-bvonly 1 "")
expect_info(coverage build/coverage-gcc 1 "")
expect_info(release-arm64-all build/release-arm64 1 aarch64-linux-gnu.cmake)
expect_info(release-w64 build/release-w64 0 mingw-w64-x86_64.cmake)
expect_info(release build/release 0 "")
expect_info(no-such-preset "" 0 "")

# The content of a preset: every TAU_BUILD_* cache variable a preset sets,
# and the pack.
get_property(_names GLOBAL PROPERTY _tau_configure_presets)
set(_content "TAU_BAS")
foreach(_name IN LISTS _names)
	get_property(_p GLOBAL PROPERTY _tau_preset_${_name})
	string(JSON _n ERROR_VARIABLE _err LENGTH "${_p}" cacheVariables)
	if(NOT _err AND _n GREATER 0)
		math(EXPR _last "${_n} - 1")
		foreach(_i RANGE ${_last})
			string(JSON _var MEMBER "${_p}" cacheVariables ${_i})
			if(_var MATCHES "^TAU_BUILD_")
				list(APPEND _content "${_var}")
			endif()
		endforeach()
	endif()
endforeach()
list(REMOVE_DUPLICATES _content)

# The visible presets grouped by the part of the name after the build type.
set(_rests "")
foreach(_name IN LISTS _names)
	get_property(_p GLOBAL PROPERTY _tau_preset_${_name})
	string(JSON _hidden ERROR_VARIABLE _err GET "${_p}" hidden)
	if(NOT _err AND _hidden)
		continue()
	endif()
	if(NOT _name MATCHES "^(release|devel|debug|relwithdebinfo)(-.+)?$")
		continue()
	endif()
	set(_rest "${CMAKE_MATCH_2}")
	list(APPEND _rests "${_rest}")
	set_property(GLOBAL APPEND PROPERTY "_twins${_rest}" "${_name}")
endforeach()
list(REMOVE_DUPLICATES _rests)
set(_groups 0)
foreach(_rest IN LISTS _rests)
	get_property(_twins GLOBAL PROPERTY "_twins${_rest}")
	list(LENGTH _twins _count)
	if(_count LESS 2)
		continue()
	endif()
	math(EXPR _groups "${_groups} + 1")
	list(GET _twins 0 _first)
	foreach(_twin IN LISTS _twins)
		foreach(_var IN LISTS _content)
			tau_preset_cache_value("${_first}" "${_var}" _a)
			tau_preset_cache_value("${_twin}" "${_var}" _b)
			if(NOT _a STREQUAL _b)
				set_property(GLOBAL APPEND PROPERTY _failures
					"the twins ${_first} and ${_twin} differ in ${_var}: '${_a}' and '${_b}'")
			endif()
		endforeach()
	endforeach()
endforeach()
if(_groups LESS 10)
	set_property(GLOBAL APPEND PROPERTY _failures
		"only ${_groups} groups of twins were found")
endif()

# The MSVC presets name their pack; it must hold the BAs of the default pack
# of their target, so a BA that joins the default pack joins theirs too.
foreach(_pair release-msvc:windows-x86_64-msvc release-msvc-arm64:windows-arm64-msvc)
	string(REPLACE ":" ";" _pair "${_pair}")
	list(GET _pair 0 _preset)
	list(GET _pair 1 _target)
	execute_process(COMMAND "${CMAKE_COMMAND}" "-DROOT=${ROOT}" -DSCENARIO=default_pack
			"-DTAU_SOURCE_ROOT=${ROOT}/src" "-DTAU_DEPS_TARGET=${_target}"
			-P "${CMAKE_CURRENT_LIST_FILE}"
		RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
	if(NOT _rc EQUAL 0 OR NOT _out MATCHES "TAU_BAS=([^\n]*)")
		set_property(GLOBAL APPEND PROPERTY _failures
			"no default pack of ${_target}:\n${_out}")
		continue()
	endif()
	string(REPLACE "," ";" _default "${CMAKE_MATCH_1}")
	tau_preset_cache_value("${_preset}" TAU_BAS _named)
	string(REPLACE "," ";" _named "${_named}")
	list(SORT _default)
	list(SORT _named)
	if(NOT _named STREQUAL _default)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${_preset} names the pack '${_named}', the default pack of ${_target} is '${_default}'")
	endif()
endforeach()

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the presets are not as expected:\n${_failures}")
endif()
message(STATUS "the presets are as expected")
