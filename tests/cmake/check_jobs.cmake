# Checks the job counts of cmake/tau-jobs.cmake on fixed machines through both
# of its entry points: the script mode scripts/preset.sh runs, which prints
# the counts, and a configure of tests/cmake/jobs_project, which resolves them
# as the top CMakeLists.txt does. Each must give the expected build, heavy and
# test jobs, so the counts ./dev preset prints are the counts a build uses,
# with or without ./dev.
#
# Run as: cmake -DROOT=<source dir> -DWORK=<scratch dir> -DGENERATOR=<name>
#               [-DMAKE_PROGRAM=<path>] -P check_jobs.cmake

# Script mode reads no project minimum.
cmake_minimum_required(VERSION 3.22.1)

if(NOT ROOT OR NOT WORK OR NOT GENERATOR)
	message(FATAL_ERROR "usage: cmake -DROOT=<source dir> -DWORK=<scratch dir> "
		"-DGENERATOR=<name> [-DMAKE_PROGRAM=<path>] -P ${CMAKE_CURRENT_LIST_FILE}")
endif()

# Every input of the counts that a developer's shell may export.
set(_clean)
foreach(_var TAU_BUILD_JOBS TAU_HEAVY_JOBS TAU_TEST_JOBS TAU_JOBS_MAX
		TAU_JOBS_CORES TAU_BUILD_MEMORY_MB TAU_JOBS_COMPILER TAU_JOBS_PRESET
		TAU_HOST_RESERVE_CORES TAU_HEAVY_JOB_MEMORY_MB TAU_LIGHT_JOB_MEMORY_MB
		TAU_BUILD_PEAK_BASE_MB TAU_BUILD_PEAK_JOB_MB TAU_TEST_JOB_MEMORY_MB
		TAU_COMPILE_TEST_CORES TAU_COMPILE_TEST_MEMORY_MB
		TAU_BUILD_JOB_MEMORY_MB CMAKE_TOOLCHAIN_FILE CC CXX)
	list(APPEND _clean "--unset=${_var}")
endforeach()
set(_make_program)
if(MAKE_PROGRAM)
	set(_make_program "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}")
endif()
file(REMOVE_RECURSE "${WORK}")

# expect(<name> "<build> <heavy> <test>" [SLOTS <n>] [ENV <var=value>...]
#        ARGS <-D...>): both entry points give those counts for the -D
# arguments, with the environment variables of ENV set; SLOTS also checks the
# compile tests a configure runs at once.
function(expect name want)
	cmake_parse_arguments(_e "" "SLOTS" "ENV;ARGS" ${ARGN})
	execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${_clean} ${_e_ENV}
			"${CMAKE_COMMAND}" ${_e_ARGS} -P "${ROOT}/cmake/tau-jobs.cmake"
		RESULT_VARIABLE rc OUTPUT_VARIABLE printed ERROR_VARIABLE err
		OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT rc EQUAL 0 OR NOT printed STREQUAL want)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the script mode printed '${printed}', expected '${want}'\n${err}")
	endif()
	set(dir "${WORK}/${name}")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${_clean} ${_e_ENV}
			"${CMAKE_COMMAND}" -S "${ROOT}/tests/cmake/jobs_project" -B "${dir}"
			-G "${GENERATOR}" ${_make_program} "-DTAU_SOURCE_DIR=${ROOT}"
			${_e_ARGS}
		RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
	if(NOT rc EQUAL 0 OR NOT EXISTS "${dir}/jobs.txt")
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the configure failed\n${out}${err}")
		return()
	endif()
	file(READ "${dir}/jobs.txt" got)
	string(STRIP "${got}" got)
	string(REGEX MATCH "^[0-9]+ [0-9]+ [0-9]+" counts "${got}")
	if(NOT counts STREQUAL want)
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the configure resolved '${counts}', expected '${want}'")
	endif()
	if(DEFINED _e_SLOTS AND NOT got MATCHES " ${_e_SLOTS}$")
		set_property(GLOBAL APPEND PROPERTY _failures
			"${name}: the configure runs '${got}' compile tests at once, expected ${_e_SLOTS}")
	endif()
endfunction()

# 32 cores, the memory a 64 GB host and a 128 GB host have available.
set(_host32 -DTAU_HOST_RESERVE_CORES=0 -DTAU_JOBS_CORES=32)
set(_61gb -DTAU_BUILD_MEMORY_MB=62464)
set(_128gb -DTAU_BUILD_MEMORY_MB=125000)

expect(gcc_61gb "14 4 32" ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=gcc)
expect(gcc_61gb_zero_ignores_env "14 4 32" ENV TAU_BUILD_JOBS=24
	ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=gcc -DTAU_BUILD_JOBS=0)
expect(gcc_61gb_env "24 1 32" ENV TAU_BUILD_JOBS=24
	ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=gcc)
expect(gcc_61gb_given "5 3 32" ENV TAU_BUILD_JOBS=24
	ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=gcc -DTAU_BUILD_JOBS=5)
expect(gcc_61gb_env_zero "14 4 32" ENV TAU_BUILD_JOBS=0
	ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=gcc)
expect(gcc_128gb "29 8 32" ARGS ${_host32} ${_128gb} -DTAU_JOBS_COMPILER=gcc)
expect(clang_61gb "32 16 32" ARGS ${_host32} ${_61gb} -DTAU_JOBS_COMPILER=clang)
expect(clang_128gb "32 16 32" ARGS ${_host32} ${_128gb} -DTAU_JOBS_COMPILER=clang)
# a CI runner: 4 cores and 16 GB
expect(gcc_ci "3 1 4" ARGS -DTAU_HOST_RESERVE_CORES=0 -DTAU_JOBS_CORES=4
	-DTAU_BUILD_MEMORY_MB=15000 -DTAU_JOBS_COMPILER=gcc)
expect(clang_ci "4 2 4" ARGS -DTAU_HOST_RESERVE_CORES=0 -DTAU_JOBS_CORES=4
	-DTAU_BUILD_MEMORY_MB=15000 -DTAU_JOBS_COMPILER=clang)
# Past the 32 jobs it was measured on, the clang line no longer bounds the
# peak: every job counts at its worst, unless TAU_BUILD_PEAK_MAX_JOBS says
# the line holds further.
expect(clang_64_cores "61 16 64" ARGS -DTAU_HOST_RESERVE_CORES=0
	-DTAU_JOBS_CORES=64 ${_128gb} -DTAU_JOBS_COMPILER=clang)
expect(clang_64_cores_line "64 32 64" ARGS -DTAU_HOST_RESERVE_CORES=0
	-DTAU_JOBS_CORES=64 ${_128gb} -DTAU_JOBS_COMPILER=clang
	-DTAU_BUILD_PEAK_MAX_JOBS=64)
# The compile tests run on the cores the jobs may use, which TAU_JOBS_MAX caps.
expect(clang_jobs_max "4 2 32" SLOTS 4 ARGS ${_host32} ${_61gb}
	-DTAU_JOBS_COMPILER=clang -DTAU_JOBS_MAX=4 -DTAU_TEST_JOBS=32)

get_property(_failures GLOBAL PROPERTY _failures)
if(_failures)
	list(JOIN _failures "\n" _failures)
	message(FATAL_ERROR "the job counts are not as expected:\n${_failures}")
endif()
message(STATUS "the job counts are as expected")
