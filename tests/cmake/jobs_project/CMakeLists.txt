# The job counts of a configure, resolved as the top CMakeLists.txt resolves
# them: cmake/tau-shared-resolve.cmake, then cmake/tau-jobs.cmake. Configured
# by tests/cmake/check_jobs.cmake with -DTAU_SOURCE_DIR=<source dir>; it needs
# no compiler.
cmake_minimum_required(VERSION 3.22.1)
project(tau_jobs_check LANGUAGES NONE)

list(APPEND CMAKE_MODULE_PATH "${TAU_SOURCE_DIR}/cmake")
include(tau-shared-resolve)
include(tau-jobs)

file(WRITE "${CMAKE_BINARY_DIR}/jobs.txt"
	"${TAU_BUILD_JOBS_RESOLVED} ${TAU_HEAVY_JOBS_RESOLVED} "
	"${TAU_TEST_JOBS_RESOLVED} ${TAU_COMPILE_TEST_SLOTS}\n")
