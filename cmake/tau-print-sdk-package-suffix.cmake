# Prints to stdout the suffix of the package that carries the SDK box of
# PLATFORM (tau_sdk_package_suffix_of), for scripts/compile.sh.
# Usage: cmake -DPLATFORM=<platform> -P tau-print-sdk-package-suffix.cmake
# The policies of 3.22, for IN_LIST in a script under an older CMake.
cmake_minimum_required(VERSION 3.22.1)
include("${CMAKE_CURRENT_LIST_DIR}/tau-platform-map.cmake")
tau_sdk_package_suffix_of("${PLATFORM}" _suffix)
execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${_suffix}")
