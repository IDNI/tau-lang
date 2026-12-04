# Checks the presets of CMakePresets.json as ./dev reads them through
# cmake/tau-preset-info.cmake: the build folder, the test preset and the
# toolchain file of presets whose name alone does not tell them.
#
# Run as: cmake -DROOT=<source dir> -P check_presets.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT)
	message(FATAL_ERROR
		"usage: cmake -DROOT=<source dir> -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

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

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the presets are not as expected:\n${_failures}")
endif()
message(STATUS "the presets are as expected")
