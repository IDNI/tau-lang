# See scripts/README.md for the two consumers of the partition (libTAU and
# the fixture packs). The default stays out of the cache so a reconfigure
# with a different pack or compiler can decide again.
include_guard(GLOBAL)

set(TAU_PACK_SHARDS "" CACHE STRING
	"Instantiate the pack's templates in N translation units (0: in one; empty: 8 where src/pack_instances.def fits the build, else 0)")
if(NOT TAU_PACK_SHARDS MATCHES "^[0-9]*$")
	message(FATAL_ERROR "TAU_PACK_SHARDS=${TAU_PACK_SHARDS}: expected a number")
endif()

# CMake marks what it precompiles as system headers, where gcc shows no warning,
# and the gcc builds are there to show them
string(COMPARE EQUAL "${CMAKE_CXX_COMPILER_ID}" "Clang" _clang)
option(TAU_PACK_PCH "Precompile the headers the shards of a layered build share" ${_clang})

set(TAU_PACK_LAYERED OFF)
set(TAU_PACK_INSTANTIATION_SOURCES instantiate_pack.cpp)
set(_tau_pack_def "${PROJECT_SOURCE_DIR}/src/pack_instances.def")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_tau_pack_def}")

# Whether the list fits this build. TAU_PACK_LIST_FITS tells the tests too:
# where it fits and the build is not layered, test_pack_instances_list checks
# that every entry still names a template (tests/CMakeLists.txt).
set(_why "")
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|GNU)$" OR MSVC OR EMSCRIPTEN)
	set(_why "it is generated for clang and gcc")
elseif(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
	set(_why "it is generated for 64-bit Linux")
elseif(_clang AND NOT CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo)$")
	set(_why "with clang it is checked in optimized builds only")
else()
	file(STRINGS "${_tau_pack_def}" _list_pack LIMIT_COUNT 1
		REGEX "^// TAU_PACK_INSTANCES_PACK ")
	string(REPLACE "// TAU_PACK_INSTANCES_PACK " "" _list_pack "${_list_pack}")
	if(NOT _list_pack STREQUAL TAU_PACK_FULL_BAS)
		set(_why "it is generated for the pack ${_list_pack}")
	endif()
endif()
if(_why)
	set(TAU_PACK_LIST_FITS OFF)
	if(TAU_PACK_SHARDS STREQUAL "")
		set(TAU_PACK_SHARDS 0)
	elseif(TAU_PACK_SHARDS GREATER 0)
		message(STATUS "TAU_PACK_SHARDS=${TAU_PACK_SHARDS} ignored: "
			"src/pack_instances.def does not fit this build (${_why})")
	endif()
else()
	set(TAU_PACK_LIST_FITS ON)
	if(TAU_PACK_SHARDS STREQUAL "")
		set(TAU_PACK_SHARDS 8)
	endif()
	if(TAU_PACK_SHARDS GREATER 0)
		set(TAU_PACK_LAYERED ON)
	endif()
endif()
if(_why MATCHES "for the pack")
	# most often an older build folder, whose cache still names the algebras of
	# before: without a word it would compile the engine in one unit, for long
	message(WARNING "The engine is compiled the slow way, in one unit: "
		"src/pack_instances.def does not fit this build (${_why}), and this "
		"folder is configured with TAU_BAS=${TAU_BAS}. For the default algebras "
		"configure it again with -U TAU_BAS.")
endif()

if(NOT TAU_PACK_LAYERED)
	return()
endif()
list(APPEND TAU_DEFINITIONS TAU_PACK_LAYERED)

# Only the id, weight and macro suffix reach the second partition, in
# tests/CMakeLists.txt. A concrete node instead belongs to its own suite unit.
file(READ "${_tau_pack_def}" _def)
set(_units ${TAU_PACK_SHARDS})
if(TAU_BUILD_UNIT_TESTS OR TAU_BUILD_INTEGRATION OR TAU_BUILD_API_TESTS
	OR TAU_BUILD_BENCHMARK)
	string(REGEX MATCHALL "\nTAU_PACK_INST[^\n]*idni::tau_lang::node<[^<>\n]*>"
		_suite_rows "${_def}")
	foreach(_item IN LISTS _suite_rows)
		string(REGEX MATCH "\\(([0-9]+), ([0-9]+),.*node<([^<>]*)>$" _m "${_item}")
		set(_id "${CMAKE_MATCH_1}")
		set(_w "${CMAKE_MATCH_2}")
		string(MAKE_C_IDENTIFIER "${CMAKE_MATCH_3}" _pack)
		# Keep a small pack together. Its unlisted callees include most of
		# the engine and would be compiled again in each unit.
		if(NOT DEFINED _tau_suite_unit_${_pack})
			set(_tau_suite_unit_${_pack} ${_units})
			set(_load_${_units} 0)
			set(_own_${_units} "")
			math(EXPR _units "${_units} + 1")
		endif()
		set(_k ${_tau_suite_unit_${_pack}})
		math(EXPR _load_${_k} "${_load_${_k}} + ${_w}")
		string(APPEND _own_${_k} "#define TAU_PACK_IS_${_id} ~, 1\n")
	endforeach()
	unset(_suite_rows)
endif()
string(REGEX REPLACE "\nTAU_PACK_INST[^\n]*idni::tau_lang::node<[^\n]*" "" _def "${_def}")
string(REGEX MATCHALL "\nTAU_PACK_INST[A-Z_]*\\([0-9]+, [0-9]+," _tau_pack_rows "${_def}")
unset(_def)

# Contiguous parts keep shared callees in one unit. Return the definitions
# and load of unit k in <out_own>_k and <out_load>_k, and the total row count.
function(tau_pack_partition kinds count out_own out_load out_n)
	set(_items "${_tau_pack_rows}")
	list(FILTER _items INCLUDE REGEX "TAU_PACK_INST${kinds}\\(")
	math(EXPR _last "${count} - 1")
	foreach(_k RANGE ${_last})
		set(_load_${_k} 0)
		set(_own_${_k} "")
	endforeach()
	set(_total 0)
	foreach(_item IN LISTS _items)
		string(REGEX MATCH ", ([0-9]+)," _m "${_item}")
		math(EXPR _total "${_total} + ${CMAKE_MATCH_1}")
	endforeach()
	set(_sum 0)
	foreach(_item IN LISTS _items)
		string(REGEX MATCH "\\(([0-9]+), ([0-9]+)," _m "${_item}")
		set(_id "${CMAKE_MATCH_1}")
		set(_w "${CMAKE_MATCH_2}")
		# the unit the middle of the entry falls into
		math(EXPR _best "(2 * ${_sum} + ${_w}) * ${count} / (2 * ${_total})")
		math(EXPR _sum "${_sum} + ${_w}")
		math(EXPR _load_${_best} "${_load_${_best}} + ${_w}")
		string(APPEND _own_${_best} "#define TAU_PACK_IS_${_id} ~, 1\n")
	endforeach()
	foreach(_k RANGE ${_last})
		set(${out_own}_${_k} "${_own_${_k}}" PARENT_SCOPE)
		set(${out_load}_${_k} "${_load_${_k}}" PARENT_SCOPE)
	endforeach()
	list(LENGTH _items _n)
	set(${out_n} "${_n}" PARENT_SCOPE)
endfunction()

tau_pack_partition("(_CG|_FULL|_HOT|_HOT_ONE|_ONE)?" ${TAU_PACK_SHARDS} _own _load _n)
math(EXPR _last "${_units} - 1")
set(_dir "${CMAKE_BINARY_DIR}/generated/pack_shards")
set(TAU_PACK_INSTANTIATION_SOURCES "")
set(_loads "")
foreach(_k RANGE ${_last})
	set(_src "${_dir}/instantiate_pack_shard_${_k}.cpp")
	file(CONFIGURE OUTPUT "${_src}" @ONLY CONTENT
"// Generated by cmake/tau-pack-shards.cmake: shard ${_k} of ${_units} of
// src/pack_instances.def, ${_load_${_k}} bytes of code in the monolithic object.
${_own_${_k}}
#include \"instantiate_pack_shard.h\"
")
	list(APPEND TAU_PACK_INSTANTIATION_SOURCES "${_src}")
	math(EXPR _kb "${_load_${_k}} / 1024")
	list(APPEND _loads "${_kb}")
endforeach()
# a shard left from a configure with more of them would not be compiled,
# but its stale entries would mislead a reader of the directory
file(GLOB _old "${_dir}/instantiate_pack_shard_*.cpp")
foreach(_f IN LISTS _old)
	if(NOT _f IN_LIST TAU_PACK_INSTANTIATION_SOURCES)
		file(REMOVE "${_f}")
	endif()
endforeach()
string(REPLACE ";" " " _loads "${_loads}")
message(STATUS "TAU_PACK_SHARDS=${TAU_PACK_SHARDS}: ${_n} instantiations, "
	"KB of code per shard: ${_loads}")
