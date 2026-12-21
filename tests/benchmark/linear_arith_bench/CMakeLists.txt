cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)
project(linear_arith_bench LANGUAGES C CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../common/benchmark.cmake")

add_benchmark(linear_arith_bench
	main.cpp
	family_a1.cpp
	family_a2.cpp
	family_a3.cpp
	family_b1.cpp
	family_b2.cpp
	family_c1.cpp
	family_d1.cpp
	family_d2.cpp
	family_m0.cpp
	family_m1.cpp
	family_m2.cpp
	family_m4.cpp
)
