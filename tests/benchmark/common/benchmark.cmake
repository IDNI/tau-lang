# A standalone benchmark build in its own build directory: the repository
# root comes in as a subdirectory with the static library on and every test
# suite off, so no existing CMake file or build is involved. Included after
# project(); add_benchmark() then builds one benchmark with the shared harness.

get_filename_component(TAU_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

set(TAU_BUILD_STATIC_LIBRARY ON CACHE BOOL "Build static library" FORCE)
foreach(suite TESTS UNIT_TESTS INTEGRATION API_TESTS REPL_TESTS BENCHMARK)
	set(TAU_BUILD_${suite} OFF CACHE BOOL "" FORCE)
endforeach()
# The benchmarks have no REPL, so the FTXUI dependency is not fetched.
set(TAU_DONT_USE_FTXUI ON CACHE BOOL "" FORCE)

add_subdirectory("${TAU_ROOT}" tau)

# target_setup() reads the root's compile settings from its caller's scope.
foreach(var COMPILE_OPTIONS TAU_LINK_OPTIONS TAU_LINKER TAU_DEFINITIONS
		TAU_GIT_DEFINITIONS TAU_STATIC_LIB_NAME CMAKE_THREAD_LIBS_INIT)
	get_directory_property(${var} DIRECTORY "${TAU_ROOT}" DEFINITION ${var})
endforeach()
foreach(var IN LISTS TAU_DEFINITIONS)
	get_directory_property(${var} DIRECTORY "${TAU_ROOT}" DEFINITION ${var})
endforeach()

# Only engine.cpp includes the tau library; the rest rebuilds in seconds.
function(add_benchmark name)
	set(common "${TAU_ROOT}/tests/benchmark/common")
	add_executable(${name} ${ARGN}
		"${common}/cli.cpp"
		"${common}/engine.cpp"
		"${common}/program.cpp"
		"${common}/runner.cpp")
	target_setup(${name})
	target_include_directories(${name} PRIVATE "${TAU_ROOT}/tests/benchmark")
	target_link_libraries(${name} ${TAU_STATIC_LIB_NAME})
	add_dependencies(${name} tau_header)
endfunction()
