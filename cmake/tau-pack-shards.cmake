# The layered build of the pack's template instantiations (-DTAU_PACK_SHARDS=N;
# by default 8 where the list below fits the build, else 0).
#
# Without it (N = 0), src/instantiate_pack.cpp and src/program_main.cpp
# instantiate the pack's classes, and with
# them the whole closure of function templates below (tree, normalizer,
# satisfiability, solver, ...), each in one translation unit. The CLI's
# main.cpp and every shard of TAU_test_pack instantiate that same closure
# again, since they see no extern declaration for it, and optimize it again:
# about 4.6 MB of each test pack shard's 5.8 MB of code is code
# instantiate_pack.cpp also has.
#
# With N > 0 the closure is listed once, in src/pack_instances.def
# (scripts/gen-pack-instances.py), and instantiated once: spread over N
# generated translation units, balanced by the code each entry made in the
# monolithic object, each declaring the others' entries extern
# (src/instantiate_pack_shard.h). main.cpp, the test pack and the test suites
# declare all of them extern (src/pack_extern.h). The shards replace
# instantiate_pack.cpp in libTAU.
#
# The list also holds entries over the small packs that some suites use, such as
# node<bv, sbf_ba> (tests/test_Bool_helpers.h). Neither the program nor a user of
# the library calls them, so only a build with C++ tests compiles them, each
# pack in a unit of its own beside the N.
#
# The lines of the list are plain explicit instantiations, the same for clang
# and gcc, spelled for 64-bit Linux and for the pack the list was generated
# for; elsewhere the option falls back to 0, and so it does with clang in a build
# type that is not optimized, in which it has not been checked.
#
# When a listed function is renamed or removed, or its parameters change, the
# build stops at its line of src/pack_instances.def: correct the line or delete
# it. A function without a line is compiled in every unit that uses it, as in a
# build that is not layered, so a missing line costs build time only. Rerun
# scripts/gen-pack-instances.py on a release build now and then to list new
# functions. A build with 0 that the list fits checks the list in the test
# test_pack_instances_list.
#
# The list holds the functions of 1 KB of code and more. A smaller one, and the
# members of the classes marked HOT, stay inline wherever they are used, so the
# layered engine runs as fast as the other.
#
# Sets TAU_PACK_LAYERED, TAU_PACK_LIST_FITS, TAU_PACK_INSTANTIATION_SOURCES
# (what libTAU compiles in place of instantiate_pack.cpp) and adds
# TAU_PACK_LAYERED to TAU_DEFINITIONS, so every target of target_setup() sees
# the same choice.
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
	file(STRINGS "${_tau_pack_def}" _list_pack
		REGEX "^// TAU_PACK_INSTANCES_PACK ")
	string(REPLACE "// TAU_PACK_INSTANCES_PACK " "" _list_pack "${_list_pack}")
	file(STRINGS "${TAU_PACK_INCLUDE_DIR}/tau_pack.h" _this_pack
		REGEX "^#define TAU_PACK_FULL_BAS ")
	string(REPLACE "#define TAU_PACK_FULL_BAS " "" _this_pack "${_this_pack}")
	if(NOT _list_pack STREQUAL _this_pack)
		set(_why "it is generated for the pack ${_list_pack}")
	endif()
endif()
if(_why)
	set(TAU_PACK_LIST_FITS OFF)
else()
	set(TAU_PACK_LIST_FITS ON)
endif()

if(TAU_PACK_SHARDS STREQUAL "")
	# the cache entry stays empty, so that a later configure decides again
	if(_why)
		set(TAU_PACK_SHARDS 0)
	else()
		set(TAU_PACK_SHARDS 8)
	endif()
endif()
if(TAU_PACK_SHARDS GREATER 0)
	if(_why)
		message(STATUS "TAU_PACK_SHARDS=${TAU_PACK_SHARDS} ignored: "
			"src/pack_instances.def does not fit this build (${_why})")
	else()
		set(TAU_PACK_LAYERED ON)
	endif()
endif()
if(NOT TAU_PACK_LAYERED AND _why MATCHES "for the pack")
	# most often an older build folder, whose cache still names the algebras of
	# before: without a word it would compile the engine in one unit, for long
	message(WARNING "The engine is compiled the slow way, in one unit: "
		"src/pack_instances.def does not fit this build (${_why}), and this "
		"folder is configured with TAU_BAS=${TAU_BAS}. For the default algebras "
		"configure it again with -U TAU_BAS.")
endif()

# tau_pack_partition(<kinds> <count> <out_own> <out_load> <out_n>): spreads the
# entries of src/pack_instances.def whose macro name ends in <kinds> (a regular
# expression) over <count> units. Sets <out_own>_<k>, the TAU_PACK_IS_<id>
# definitions of unit k, <out_load>_<k>, its bytes of code, and <out_n>, the
# number of entries. The units are contiguous parts of the list of equal
# weight: the list is sorted by pack and name, and the entries of one pack or
# class share small functions that a unit then compiles once. The entries over
# the small packs of the suites are left out.
function(tau_pack_partition kinds count out_own out_load out_n)
	file(READ "${PROJECT_SOURCE_DIR}/src/pack_instances.def" _def)
	string(REGEX REPLACE "\nTAU_PACK_INST[^\n]*idni::tau_lang::node<[^\n]*" "" _def "${_def}")
	string(REGEX MATCHALL "\nTAU_PACK_INST${kinds}\\([0-9]+, [0-9]+," _items "${_def}")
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

# tau_pack_suite_units(<own> <load> <n>): one more unit after the <n> there are for
# each small pack of the suites, with its entries in <own>_<k> and <load>_<k> as
# above; <n> counts them too. A unit also compiles what its entries call and the
# list lacks, most of the engine over that pack, so no pack is divided.
function(tau_pack_suite_units own load n)
	file(READ "${PROJECT_SOURCE_DIR}/src/pack_instances.def" _def)
	string(REGEX MATCHALL "\nTAU_PACK_INST[^\n]*idni::tau_lang::node<[^<>\n]*>"
		_items "${_def}")
	set(_packs "")
	foreach(_item IN LISTS _items)
		string(REGEX MATCH "\\(([0-9]+), ([0-9]+),.*node<([^<>]*)>$" _m "${_item}")
		set(_id "${CMAKE_MATCH_1}")
		set(_w "${CMAKE_MATCH_2}")
		string(MAKE_C_IDENTIFIER "${CMAKE_MATCH_3}" _pack)
		if(NOT _pack IN_LIST _packs)
			list(APPEND _packs ${_pack})
			set(_sum_${_pack} 0)
		endif()
		math(EXPR _sum_${_pack} "${_sum_${_pack}} + ${_w}")
		string(APPEND _is_${_pack} "#define TAU_PACK_IS_${_id} ~, 1\n")
	endforeach()
	set(_k ${${n}})
	foreach(_pack IN LISTS _packs)
		set(${own}_${_k} "${_is_${_pack}}" PARENT_SCOPE)
		set(${load}_${_k} ${_sum_${_pack}} PARENT_SCOPE)
		math(EXPR _k "${_k} + 1")
	endforeach()
	set(${n} ${_k} PARENT_SCOPE)
endfunction()

if(TAU_PACK_LAYERED)
	list(APPEND TAU_DEFINITIONS TAU_PACK_LAYERED)
	tau_pack_partition("(_CG|_FULL|_HOT|_HOT_ONE|_ONE)?" ${TAU_PACK_SHARDS} _own _load _n)
	set(_units ${TAU_PACK_SHARDS})
	if(TAU_BUILD_UNIT_TESTS OR TAU_BUILD_INTEGRATION OR TAU_BUILD_API_TESTS
		OR TAU_BUILD_BENCHMARK)
		tau_pack_suite_units(_own _load _units)
	endif()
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
endif()
