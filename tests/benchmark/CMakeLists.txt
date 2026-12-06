cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# The benchmark suites, one executable each. test_benchmark-cvc5 times sample
# cvc5 programs, so it builds only in a pack whose algebras use cvc5.
# fixtures/ holds the formulas scripts/bench.sh times tau on, and testnet/ the
# tau-overload benchmarks of the Benchmarks workflow.
set(BENCHMARK_TESTS "")
if("cvc5" IN_LIST TAU_BA_REQUIRED_PACKAGES)
	list(APPEND BENCHMARK_TESTS cvc5)
endif()

foreach(X IN LISTS BENCHMARK_TESTS)
	set(N "test_benchmark-${X}")
	add_executable(${N} "${N}.cpp")
	target_setup(${N})
	target_link_libraries(${N} ${TAU_STATIC_LIB_NAME})
	target_compile_options(${N} PUBLIC -Wno-unused-function)
	if(TAU_IS_GNU_OR_CLANG)
		target_compile_options(${N} PUBLIC -fno-lto)
		target_link_options(${N} PUBLIC -fno-lto)
	endif()
	add_test(NAME ${N} COMMAND ${TEST_RUNNER} "${PROJECT_BINARY_DIR}/${N}${TEST_SUFFIX}")
	tau_test_measure_environment(_measure_env "${N}")
	set_tests_properties(${N} PROPERTIES ENVIRONMENT "${_measure_env}")
endforeach()

include(tau-cross-test-environment)
tau_set_cross_test_environment()
