cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)
project(bv_no_arith_bench LANGUAGES C CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../common/benchmark.cmake")

add_benchmark(bv_no_arith_bench
	main.cpp
	family_7.cpp
	family_8.cpp
	family_1.cpp
	family_2.cpp
	family_4a.cpp
	family_4b.cpp
)
