# Under Emscripten a test target links to a .js+.wasm pair rather than a
# native binary, so ctest must run it through node; TEST_RUNNER/TEST_SUFFIX
# stay empty natively, leaving add_test()'s COMMAND unchanged there. The
# top-level configure has resolved NODE_EXECUTABLE to emsdk's node
# (cmake/emsdk-node.cmake); find_program only fills it when it is unset.
if(EMSCRIPTEN)
	find_program(NODE_EXECUTABLE node REQUIRED)
	set(TEST_RUNNER "${NODE_EXECUTABLE}")
	set(TEST_SUFFIX ".js")
elseif(WIN32 AND CMAKE_CROSSCOMPILING)
	# add_test() adds the emulator only ahead of a target name, and ctest on
	# the build host adds no .exe to a path.
	set(TEST_RUNNER ${CMAKE_CROSSCOMPILING_EMULATOR})
	set(TEST_SUFFIX "${CMAKE_EXECUTABLE_SUFFIX}")
else()
	set(TEST_RUNNER "")
	set(TEST_SUFFIX "")
endif()
# Under TAU_TEST_MEASURE every suite runs through the measuring launcher,
# ahead of the emulator when there is one (cmake/tau-test-measure.cmake).
if(TAU_TEST_MEASURE_LAUNCHER)
	set(TEST_RUNNER ${TAU_TEST_MEASURE_LAUNCHER} ${TEST_RUNNER})
endif()
include(tau-cross-test-environment)

# codegen is not supported under Emscripten yet
set(TAU_TESTS_REQUIRE_CODEGEN
	test_cpp_codegen_roundtrip
	test_cpp_codegen_pwr
	test_cpp_codegen_bench
	test_cpp_codegen_data_atoms
	test_cpp_codegen_program_desc
	test_codegen_parity)

set(TAU_CODEGEN_TESTS
	${TAU_TESTS_REQUIRE_CODEGEN}
	test_cpp_codegen
	test_sbf_codegen
	test_bv_codegen
	test_qlt_codegen)

set(DOCTEST_HEADER "${PROJECT_SOURCE_DIR}/src/doctest.h" CACHE PATH "Doctest header")
set(DOCTEST_VERSION "v2.4.11")
set(DOCTEST_SHA256 "44faa038e9c3f9728efbda143748d01124ea0a27f4bf78f35a15d8fab2e039fb")
# The downloaded copy is checked on every configure and fetched again when an
# edit or a broken download changed it; a header the cache names elsewhere is
# the developer's own and stays as it is.
if (DOCTEST_HEADER STREQUAL "${PROJECT_SOURCE_DIR}/src/doctest.h"
		AND EXISTS "${DOCTEST_HEADER}")
	file(SHA256 "${DOCTEST_HEADER}" _tau_doctest_sha256)
	if (NOT _tau_doctest_sha256 STREQUAL DOCTEST_SHA256)
		message(STATUS "'${DOCTEST_HEADER}' is not doctest ${DOCTEST_VERSION}; downloading it again")
		file(REMOVE "${DOCTEST_HEADER}")
	endif ()
endif ()
if (NOT EXISTS "${DOCTEST_HEADER}")
	set(DOCTEST_URL "https://raw.githubusercontent.com/doctest/doctest/${DOCTEST_VERSION}/doctest/doctest.h")
	message(STATUS "Downloading doctest ${DOCTEST_VERSION} to '${DOCTEST_HEADER}'")
	# EXPECTED_HASH would make the first failed download fail the configure, so
	# the hash is compared here.
	foreach (_tau_doctest_try RANGE 1 6)
		file(DOWNLOAD "${DOCTEST_URL}" "${DOCTEST_HEADER}"
			INACTIVITY_TIMEOUT 60
			STATUS DOCTEST_DOWNLOAD_STATUS
			TLS_VERIFY ON)
		list(GET DOCTEST_DOWNLOAD_STATUS 0 DOCTEST_DOWNLOAD_RESULT)
		list(GET DOCTEST_DOWNLOAD_STATUS 1 DOCTEST_DOWNLOAD_MESSAGE)
		if (DOCTEST_DOWNLOAD_RESULT EQUAL 0)
			file(SHA256 "${DOCTEST_HEADER}" _tau_doctest_sha256)
			if (_tau_doctest_sha256 STREQUAL DOCTEST_SHA256)
				break()
			endif ()
			set(DOCTEST_DOWNLOAD_RESULT 1)
			set(DOCTEST_DOWNLOAD_MESSAGE "SHA256 is ${_tau_doctest_sha256}, expected ${DOCTEST_SHA256}")
		endif ()
		file(REMOVE "${DOCTEST_HEADER}")
		message(STATUS "Download ${_tau_doctest_try} of 6 failed: ${DOCTEST_DOWNLOAD_MESSAGE}")
		if (_tau_doctest_try LESS 6)
			execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 10)
		endif ()
	endforeach ()
	if (NOT DOCTEST_DOWNLOAD_RESULT EQUAL 0)
		message(FATAL_ERROR "Failed to download doctest ${DOCTEST_VERSION}: ${DOCTEST_DOWNLOAD_MESSAGE}")
	endif ()
endif ()

add_library(doctest INTERFACE)
# A char pointer in a check or a message prints as its text, not as its
# address, and a check comparing two char pointers compares their text.
# doctest falls back to __LINE__ from clang 22 on, which collides when one line
# registers several cases.
target_compile_definitions(doctest INTERFACE TAU_USE_DOCTEST
	DOCTEST_CONFIG_TREAT_CHAR_STAR_AS_STRING DOCTEST_COUNTER=__COUNTER__)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	# -Wno-c2y-extensions only exists in newer clang. Probe the positive form:
	# clang accepts an unknown -Wno-* silently, so -Wno- cannot be probed.
	include(CheckCXXCompilerFlag)
	set(CMAKE_REQUIRED_FLAGS "-Werror")
	check_cxx_compiler_flag("-Wc2y-extensions" TAU_HAVE_WC2Y_EXTENSIONS)
	unset(CMAKE_REQUIRED_FLAGS)
	if(TAU_HAVE_WC2Y_EXTENSIONS)
		target_compile_options(doctest INTERFACE -Wno-c2y-extensions)
	endif()
	target_compile_options(doctest INTERFACE "-Wno-#warnings")
endif()
# DOCTEST_CONFIG_ASSERTION_PARAMETERS_BY_VALUE stays undefined. Beside
# DOCTEST_CONFIG_TREAT_CHAR_STAR_AS_STRING it makes a comparison take its
# operands by value: a temporary right operand is moved into it, and a
# failing check prints what the move left, a null hbdd or an empty string.

set(TAU_SKIP_TESTS
	test_integration-satisfiability-bool
	test_integration-satisfiability-sbf
	test_integration-satisfiability-qint
	test_integration-satisfiability-qlt
	test_integration-satisfiability-tau_ba
	test_integration-satisfiability-mixed
	test_ltl_benchmarks
	test_by_grammar
	test_integration-quantifiers
	CACHE STRING "C++ test targets not built by default, because the REPL tests cover the same ground. test_ltl_benchmarks is one: the realizable_cmd REPL cases run its ten formulas. The other LTL suites, the qlt-solver and the hsb suites are built, as the only direct tests of several synthesis and solver entry points. Pass -DTAU_SKIP_TESTS= to build everything.")

# The REPL tests that cover these are not built for wasm, so nothing would
# exercise them there.
if(EMSCRIPTEN)
	set(TAU_SKIP_TESTS "")
endif()

# The tests that take minutes each on a 4-core CI runner. ctest starts them
# first, so none of them is left to run alone at the end. A push to a feature
# or issue branch configures with TAU_TEST_SKIP_SLOW=ON: the C++ suites of
# the list are not built and the other entries register disabled.
# regression_slow stands for the questions of tests/repl/regressions marked
# `slow`.
set(TAU_SLOW_TESTS
	regression_slow
	test_repl-ltl_sweep
	test_repl-ltl_env-slow_ltlsynt_waited_for
	test_repl-run_cmd-quoted_spec_compared_each_step
	test_pointwise_revision_matrix
	test_ltl_aba
	test_ltl_fuzz
	test_repl-ba_compile-hsb
	test_repl-ba_compile-qint
	test_repl-ba_compile-nlang
	test_repl-ba_hsb-fold_of_two_constants
	test_integration-program_set_crosscheck)
option(TAU_TEST_SKIP_SLOW "Leave out the tests of TAU_SLOW_TESTS" OFF)

# The slow suites that run as several tests, <suite>-1 ... <suite>-k, one per
# range of their doctest cases (--dt-first/--dt-last, counted in file order
# among the cases that are not skipped), so their cases run in parallel. The
# ranges must be contiguous from 1 and the last one open, so that every case
# runs once.
# test_integration-far_fixed_steps: the closed forms (1-5), the near
# counterexamples over sbf (6) and over bv (7, in a pack with bv), the nine
# parts of the grid (8 to 16) and the remaining clause checks (17 on).
# Before sharding, the grid alone reached the release timeout of 180 s.
set(TAU_TEST_SHARDS_test_integration-far_fixed_steps
	1-5 6-6 7-7 8-8 9-9 10-10 11-11 12-12 13-13 14-14 15-15 16-16 17-)
# test_bv_overflow_oracle: one test per doctest case (the parts of the
# oracle), each well inside the default timeout.
set(TAU_TEST_SHARDS_test_bv_overflow_oracle
	1-1 2-2 3-3 4-4 5-5 6-6 7-7 8-8 9-9 10-10 11-)

# test_integration-splitter: the temporal splitters of
# `G([t>0] -> ...) && F(...) && F(o1[t] = 0|1)` (Tau_splitter_5 and 6 of
# the upper tests, cases 5 and 6, and of the middle tests, cases 23 and 24
# where DEBUG is not defined) decide temporal satisfiability and equivalence
# questions for each candidate splitter: 325 s for one case in a release
# build and as long unoptimized. They run in tests of their own. Without
# the five middle cases of the #ifndef DEBUG block the later ranges shift,
# and every case still runs once.
set(TAU_TEST_SHARDS_test_integration-splitter
	1-4 5-5 6-6 7-22 23-23 24-24 25-)
# The slow cases of a suite that each run in a test of their own, as name
# patterns of doctest's --test-case: the tests <suite>-1 ... <suite>-k, one per
# pattern, and <suite>-<k+1> for every case no pattern names. By name and not
# by number, because a case added before them moves the numbers of a range:
# the slow cases then all run in the last shard, and no test says so.
# A pattern that names no case fails its test (_tau_no_case_ran).
# test_ltl_aba: "smaller tables never change the verdict" at 2^11 to 2^15
# nodes. Where the table leaves the game undecided, solvers run to their bound.
set(TAU_TEST_OWN_CASES_test_ltl_aba
	"smaller tables never change the verdict: 2^11 nodes"
	"smaller tables never change the verdict: 2^12 nodes"
	"smaller tables never change the verdict: 2^13 nodes"
	"smaller tables never change the verdict: 2^14 nodes"
	"smaller tables never change the verdict: 2^15 nodes")
# What doctest prints when its filters leave no case, with or without colors.
string(ASCII 27 _tau_esc)
set(_tau_no_case_ran "test cases:[ ]*(${_tau_esc}\\[[0-9;]*m)*[ ]*0 ")

# The doctest cases of a suite that build an emitted program with a nested
# cmake project (one name pattern of doctest's --test-case) run as the test
# <suite>-compile, a compile test (tau_test_mark_compile) with the TIMEOUT of
# the REPL compile cases; the suite's own test leaves them out. A suite has
# either these or parts. test_cpp_codegen_program_desc: the echo case
# configures and builds its program, minutes in an unoptimized build, while
# the other 77 cases take half a minute together.
set(TAU_TEST_COMPILE_CASES_test_cpp_codegen_program_desc
	"echo.tau: compile_spec emits the artifact*")

# _tau_test_shards(<suite> <out_names> <out_args>): the tests <suite> registers
# and, for each, its doctest arguments joined by _tau_arg_sep, a character no
# argument holds (the name patterns of one filter are joined by commas).
string(ASCII 31 _tau_arg_sep)
function(_tau_test_shards suite out_names out_args)
	if(DEFINED TAU_TEST_OWN_CASES_${suite})
		if(DEFINED TAU_TEST_SHARDS_${suite})
			message(FATAL_ERROR "${suite}: TAU_TEST_OWN_CASES_${suite} and "
				"TAU_TEST_SHARDS_${suite} exclude each other")
		endif()
		set(_names "")
		set(_args "")
		set(_rest "")
		set(_i 0)
		foreach(_case IN LISTS TAU_TEST_OWN_CASES_${suite})
			# doctest splits its filters at a comma
			if(_case MATCHES "," OR _case STREQUAL "")
				message(FATAL_ERROR "TAU_TEST_OWN_CASES_${suite}: '${_case}' is "
					"empty or holds a comma; write * for the comma")
			endif()
			math(EXPR _i "${_i} + 1")
			list(APPEND _names "${suite}-${_i}")
			list(APPEND _args "--test-case=${_case}")
			list(APPEND _rest "${_case}")
		endforeach()
		math(EXPR _i "${_i} + 1")
		# doctest reads the last option of a name only: one for all patterns
		list(JOIN _rest "," _rest)
		list(APPEND _names "${suite}-${_i}")
		list(APPEND _args "--test-case-exclude=${_rest}")
		set(${out_names} "${_names}" PARENT_SCOPE)
		set(${out_args} "${_args}" PARENT_SCOPE)
		return()
	endif()
	if(NOT DEFINED TAU_TEST_SHARDS_${suite})
		set(${out_names} "${suite}" PARENT_SCOPE)
		set(${out_args} "" PARENT_SCOPE)
		return()
	endif()
	set(_names "")
	set(_args "")
	set(_next 1)
	set(_i 0)
	foreach(_range ${TAU_TEST_SHARDS_${suite}})
		if(NOT _range MATCHES "^([0-9]+)-([0-9]*)$" OR NOT CMAKE_MATCH_1 EQUAL _next)
			message(FATAL_ERROR "TAU_TEST_SHARDS_${suite}: '${_range}' does not "
				"follow on from the previous range; the ranges must be contiguous "
				"from 1 and only the last one open")
		endif()
		math(EXPR _i "${_i} + 1")
		list(APPEND _names "${suite}-${_i}")
		if(CMAKE_MATCH_2 STREQUAL "")
			list(APPEND _args "--dt-first=${CMAKE_MATCH_1}")
			set(_next "")
		else()
			list(APPEND _args "--dt-first=${CMAKE_MATCH_1}${_tau_arg_sep}--dt-last=${CMAKE_MATCH_2}")
			math(EXPR _next "${CMAKE_MATCH_2} + 1")
		endif()
	endforeach()
	if(NOT "${_next}" STREQUAL "")
		message(FATAL_ERROR "TAU_TEST_SHARDS_${suite}: the last range must be open")
	endif()
	set(${out_names} "${_names}" PARENT_SCOPE)
	set(${out_args} "${_args}" PARENT_SCOPE)
endfunction()

# The suites whose translation unit takes 3 GB or more to compile (gcc -O3,
# measured with the shared test instantiations of TAU_test_pack). They compile
# in the tau_heavy job pool (cmake/tau-heavy-pool.cmake), TAU_HEAVY_JOBS at a
# time, so a parallel build does not start several of them at once.
set(TAU_HEAVY_TESTS
	test_ba_descriptor_pack
	test_ba_descriptor_pack_full
	test_base_ba_dispatcher
	test_cpp_codegen_program_desc
	test_integration-sbf1
	test_integration-sbf2
	test_integration-solver-iterators
	test_integration-solver-sbf
	test_integration-tau_ba1
	test_integration-tau_ba3
	test_ltl_aba
	test_normal_forms
	test_platform_macros
	test_sbf
	test_sbf_ba_parsing
	test_sbf_ba_splitter
	test_sbf_canonical)

# A test that builds an emitted artifact with a nested cmake project, or writes
# one with `tau gen`, counts as TAU_COMPILE_TEST_PROCESSORS of ctest's slots
# (cmake/tau-jobs.cmake), so -j TAU_TEST_JOBS runs TAU_COMPILE_TEST_SLOTS of
# them at once and leaves the other slots to the rest. Each takes 150 to 175 s,
# and with gcc its -flto=auto link takes every core for a while: run without a limit,
# three of them beside a dozen other tests ran past their own timeout and
# starved the ltlsynt-heavy suites into watchdog kills.
function(tau_test_mark_compile test)
	set_tests_properties("${test}" PROPERTIES PROCESSORS ${TAU_COMPILE_TEST_PROCESSORS})
endfunction()

# Sets <out> to TRUE when TAU_TEST_SKIP_SLOW leaves the C++ suite <name> out,
# so its executable is not built either.
function(tau_test_skip_slow name out)
	if(TAU_TEST_SKIP_SLOW AND name IN_LIST TAU_SLOW_TESTS)
		message(STATUS "Skipping ${name}: TAU_TEST_SKIP_SLOW")
		set(${out} TRUE PARENT_SCOPE)
	else()
		set(${out} FALSE PARENT_SCOPE)
	endif()
endfunction()

# Called after the last set_tests_properties() of <test>: a test of
# TAU_SLOW_TESTS gets a high COST, the label slow, and under
# TAU_TEST_SKIP_SLOW the property DISABLED. The COST grows with the test's
# PROCESSORS, so the widest slow test starts first: started after others, it
# waits until that many slots are free at once, which may be the end of the run.
# tau_test_mark_slow(<test> [<suite>]): a shard is slow when its suite is.
function(tau_test_mark_slow test)
	set(_name "${test}")
	if(ARGC GREATER 1)
		set(_name "${ARGV1}")
	endif()
	if(NOT _name IN_LIST TAU_SLOW_TESTS)
		return()
	endif()
	get_property(_processors TEST "${test}" PROPERTY PROCESSORS)
	if(NOT _processors)
		set(_processors 1)
	endif()
	math(EXPR _cost "1000 * ${_processors}")
	set_property(TEST "${test}" PROPERTY COST ${_cost})
	set_property(TEST "${test}" APPEND PROPERTY LABELS slow)
	if(TAU_TEST_SKIP_SLOW)
		set_property(TEST "${test}" PROPERTY DISABLED TRUE)
	endif()
endfunction()

#
# Which BAs a central suite needs.
#
# A suite a plugin or backend owns declares this in its manifest; these are the
# ones belonging to no single algebra, plus core tests that merely mention one.
# A suite naming an algebra cannot build in a pack without it, so a reduced
# -DTAU_BAS= skips it rather than failing.
#
# Derived once from what each source names, so some entries are broader than the
# suite truly needs -- a mention in a comment reads the same as a use. Dropping
# one is a matter of proving it in a pack without that algebra.
#
set(TAU_TEST_REQUIRES_test_adt_flatten bv sbf)
set(TAU_TEST_REQUIRES_test_adt_parsing bv sbf)
set(TAU_TEST_REQUIRES_test_adt_types bv sbf)
set(TAU_TEST_REQUIRES_test_anti_prenex_bool bv sbf)
set(TAU_TEST_REQUIRES_test_anti_prenex_finite bv)
set(TAU_TEST_REQUIRES_test_anti_prenex_blast bv)
set(TAU_TEST_REQUIRES_test_anti_prenex_pure_finite bv)
set(TAU_TEST_REQUIRES_test_anti_prenex_layer7 bv)
set(TAU_TEST_REQUIRES_test_ba_constants bv sbf)
set(TAU_TEST_REQUIRES_test_ba_descriptor_pack sbf)
set(TAU_TEST_REQUIRES_test_ba_descriptor_pack_full bv hsb nlang qint qlt sbf str)
set(TAU_TEST_REQUIRES_test_ba_types bv sbf)
set(TAU_TEST_REQUIRES_test_ba_types_inference sbf)
set(TAU_TEST_REQUIRES_test_base_ba_dispatcher bv sbf)
set(TAU_TEST_REQUIRES_test_bv_ba_hooks bv)
set(TAU_TEST_REQUIRES_test_by_grammar bv nlang qint qlt sbf)
set(TAU_TEST_REQUIRES_test_codegen_parity bv qlt sbf)
set(TAU_TEST_REQUIRES_test_cpp_codegen_bench bv)
set(TAU_TEST_REQUIRES_test_cpp_codegen_data_atoms bv qlt)
set(TAU_TEST_REQUIRES_test_cpp_codegen_program_desc bv qlt)
set(TAU_TEST_REQUIRES_test_hbdd sbf)
set(TAU_TEST_REQUIRES_test_hooks bv)
set(TAU_TEST_REQUIRES_test_integration-adt bv sbf)
set(TAU_TEST_REQUIRES_test_integration-ba_types_inference bv sbf)
set(TAU_TEST_REQUIRES_test_integration-bf_hooks sbf)
set(TAU_TEST_REQUIRES_test_integration-bf_normalization sbf)
set(TAU_TEST_REQUIRES_test_integration-definitional_existentials bv)
set(TAU_TEST_REQUIRES_test_integration-bv_quantifier_free_decision bv)
set(TAU_TEST_REQUIRES_test_integration-fixpoint_route bv sbf)
set(TAU_TEST_REQUIRES_test_integration-heuristics-simplify_using_equality bv)
set(TAU_TEST_REQUIRES_test_integration-bv_stress_check bv)
set(TAU_TEST_REQUIRES_test_integration-interpreter sbf)
set(TAU_TEST_REQUIRES_test_integration-ltl_aba_execution bv sbf)
set(TAU_TEST_REQUIRES_test_integration-ltl_past_over_future sbf)
set(TAU_TEST_REQUIRES_test_integration-order_atoms_reduce bv)
set(TAU_TEST_REQUIRES_test_integration-placement_matrix bv)
set(TAU_TEST_REQUIRES_test_integration-pointwise_revision sbf)
set(TAU_TEST_REQUIRES_test_integration-program_set sbf)
set(TAU_TEST_REQUIRES_test_integration-program_set_execution sbf)
set(TAU_TEST_REQUIRES_test_integration-program_set_crosscheck sbf)
set(TAU_TEST_REQUIRES_test_program_set sbf)
set(TAU_TEST_REQUIRES_test_integration-satisfiability-mixed bv hsb qint qlt sbf)
set(TAU_TEST_REQUIRES_test_integration-solver-iterators bv sbf)
set(TAU_TEST_REQUIRES_test_integration-solver-mixed hsb qint qlt)
set(TAU_TEST_REQUIRES_test_integration-splitter bv sbf)
set(TAU_TEST_REQUIRES_test_integration-tau_ba1 bv sbf)
set(TAU_TEST_REQUIRES_test_integration-tau_ba3 bv sbf)
set(TAU_TEST_REQUIRES_test_integration-tau_constant_trace_checks bv)
set(TAU_TEST_REQUIRES_test_integration-type_scoped_resolver sbf)
set(TAU_TEST_REQUIRES_test_integration-wff_hooks sbf)
set(TAU_TEST_REQUIRES_test_integration-wff_normalization bv)
set(TAU_TEST_REQUIRES_test_ltl_aba bv nlang qint qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_aba_open_points bv qlt sbf)
set(TAU_TEST_REQUIRES_test_qlt_route_differential qlt)
set(TAU_TEST_REQUIRES_test_data_game_closed_regions bv)
set(TAU_TEST_REQUIRES_test_data_game_early_stop bv)
set(TAU_TEST_REQUIRES_test_data_game_labels bv)
set(TAU_TEST_REQUIRES_test_data_game_groups bv qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_benchmarks sbf)
set(TAU_TEST_REQUIRES_test_ltl_correctness bv qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_many_sorted bv hsb qint qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_multi_type_oracle bv qint qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_negative sbf)
set(TAU_TEST_REQUIRES_test_ltl_soundness_regression bv qlt sbf)
set(TAU_TEST_REQUIRES_test_ltl_strategy_exec bv sbf)
set(TAU_TEST_REQUIRES_test_refuses_like_run bv sbf)
set(TAU_TEST_REQUIRES_test_normal_forms bv sbf)
set(TAU_TEST_REQUIRES_test_self_check_routes bv)
set(TAU_TEST_REQUIRES_test_so_cegar bv)
set(TAU_TEST_REQUIRES_test_tau_bdd bv sbf)
set(TAU_TEST_REQUIRES_test_independent_parts bv sbf)
set(TAU_TEST_REQUIRES_test_tau_tree_printers bv)
set(TAU_TEST_REQUIRES_test_variant_ba bv sbf)

#
# Which external packages a test needs, read the same way.
#
# A test may use a dependency directly rather than through a BA -- cvc5 as a
# cross-validation oracle -- and that dependency is only configured when some BA
# in the pack requires it. Maps a dependency's include prefix to the package name
# the BA manifests declare.
#
set(TAU_TEST_DEP_HEADERS "cvc5/=cvc5" "curl/=CURL")

function(tau_test_required_packages out src)
	set(_req "")
	if(EXISTS "${src}")
		file(READ "${src}" _tau_src)
		foreach(_entry ${TAU_TEST_DEP_HEADERS})
			string(REPLACE "=" ";" _pair "${_entry}")
			list(GET _pair 0 _hdr)
			list(GET _pair 1 _pkg)
			if(_tau_src MATCHES "include[ \t]*<${_hdr}")
				list(APPEND _req ${_pkg})
			endif()
		endforeach()
	endif()
	set(${out} "${_req}" PARENT_SCOPE)
endfunction()

function(add test_name)
	# message(STATUS "adding test: ${test_name}")
	if(test_name IN_LIST TAU_SKIP_TESTS)
		message(STATUS "Skipping C++ test ${test_name} (covered by REPL test)")
		return()
	endif()
	tau_test_skip_slow("${test_name}" _skip)
	if(_skip)
		return()
	endif()
	if(NOT TAU_BUILD_CODEGEN_TESTS AND test_name IN_LIST TAU_CODEGEN_TESTS)
		message(STATUS "Skipping ${test_name}: TAU_BUILD_CODEGEN_TESTS is OFF")
		return()
	endif()
	if(EMSCRIPTEN AND test_name IN_LIST TAU_TESTS_REQUIRE_CODEGEN)
		message(STATUS "Skipping ${test_name}: codegen not supported under Emscripten yet")
		return()
	endif()
	set(N "${test_name}")
	foreach(_id ${TAU_TEST_REQUIRES_${N}})
		if(NOT _id IN_LIST TAU_PACK_BA_IDS)
			message(STATUS
				"Skipping ${N}: needs BA '${_id}', not in TAU_BAS")
			return()
		endif()
	endforeach()
	tau_test_required_packages(_tau_pkgs "${CMAKE_CURRENT_SOURCE_DIR}/${N}.cpp")
	foreach(_pkg ${_tau_pkgs})
		if(NOT _pkg IN_LIST TAU_BA_REQUIRED_PACKAGES)
			message(STATUS
				"Skipping ${N}: needs package '${_pkg}', which no BA in TAU_BAS requires")
			return()
		endif()
	endforeach()
	_tau_add_test_target("${N}" "${CMAKE_CURRENT_SOURCE_DIR}/${N}.cpp"
		"${CMAKE_CURRENT_SOURCE_DIR}/..")
endfunction()

# main() of every suite, doctest's implementation half and the benchmark
# listener (tests/test_main.cpp), compiled once. A static library, so a suite
# that defines its own main() links none of it.
add_library(TAU_test_main STATIC test_main.cpp)
target_setup(TAU_test_main)
target_include_directories(TAU_test_main PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(TAU_test_main PUBLIC ${TAU_STATIC_LIB_NAME} doctest ${TAU_BA_LINK_LIBS})
target_compile_definitions_if(TAU_test_main PRIVATE TAU_LOG_TRACE_TESTS)
if(TAU_IS_GNU_OR_CLANG)
	target_compile_options(TAU_test_main PRIVATE -fno-lto)
endif()
add_dependencies(TAU_test_main tau_header)

# _tau_test_compile_options(<target>): the options of every suite, which the
# precompiled header of the suites must share.
function(_tau_test_compile_options N)
	target_compile_definitions_if(${N} PUBLIC TAU_LOG_TRACE_TESTS)
	if(TAU_IS_GNU_OR_CLANG)
		target_compile_options(${N} PUBLIC -Wno-unused-function)
		target_compile_options(${N} PUBLIC -fno-lto)
		target_link_options(${N} PUBLIC -fno-lto)
		target_compile_options(${N} PUBLIC
			-Wstrict-overflow=2 -Wno-error=strict-overflow)
	endif()
endfunction()

# The headers every suite starts with (tests/test_pch.h), precompiled once.
# MSVC and Emscripten builds parse them in each suite.
set(_tau_test_pch_default OFF)
if(TAU_IS_GNU_OR_CLANG AND NOT MSVC AND NOT EMSCRIPTEN)
	set(_tau_test_pch_default ON)
endif()
option(TAU_TEST_PCH "Precompile the headers every C++ suite includes first"
	${_tau_test_pch_default})
if(TAU_TEST_PCH)
	file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/test_pch_empty.cpp.in" "")
	configure_file("${CMAKE_CURRENT_BINARY_DIR}/test_pch_empty.cpp.in"
		"${CMAKE_CURRENT_BINARY_DIR}/test_pch_empty.cpp" COPYONLY)
	add_library(TAU_test_pch OBJECT "${CMAKE_CURRENT_BINARY_DIR}/test_pch_empty.cpp")
	target_setup(TAU_test_pch)
	target_include_directories(TAU_test_pch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	_tau_test_compile_options(TAU_test_pch)
	target_link_libraries(TAU_test_pch PRIVATE ${TAU_STATIC_LIB_NAME} doctest ${TAU_BA_LINK_LIBS})
	target_precompile_headers(TAU_test_pch PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/test_pch.h")
	tau_pch_cacheable(TAU_test_pch)
	add_dependencies(TAU_test_pch tau_header)
	if(TAU_SPLIT)
		# TAU_test_pch holds the written headers (cmake/tau-split.cmake); the
		# suites with a pack of their own start with those of src
		tau_split_target(TAU_test_pch)
		add_library(TAU_test_pch_own OBJECT "${CMAKE_CURRENT_BINARY_DIR}/test_pch_empty.cpp")
		target_setup(TAU_test_pch_own)
		target_include_directories(TAU_test_pch_own PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
		_tau_test_compile_options(TAU_test_pch_own)
		target_link_libraries(TAU_test_pch_own PRIVATE ${TAU_STATIC_LIB_NAME} doctest ${TAU_BA_LINK_LIBS})
		target_precompile_headers(TAU_test_pch_own PRIVATE
			"${CMAKE_CURRENT_SOURCE_DIR}/test_pch.h")
		tau_pch_cacheable(TAU_test_pch_own)
		add_dependencies(TAU_test_pch_own tau_header)
	endif()
endif()

# The function templates every test TU declares extern
# (src/extern_template_test_pack.h), instantiated once here instead of in each
# suite. Eight TUs, the shards of scripts/gen-test-pack-instances.py, so no one
# compile carries the whole list.
set(_test_pack_sources "")
foreach(_shard RANGE 7)
	list(APPEND _test_pack_sources
		${PROJECT_SOURCE_DIR}/src/instantiate_test_pack_${_shard}.cpp)
endforeach()
set(_test_fixture_sources "")
if(TAU_SPLIT)
	# the suites with a pack of their own read the headers of src, and need what
	# those declare extern for the test packs: once more, over these headers
	set(_test_fixture_sources ${_test_pack_sources})
	tau_split_sources(_test_pack_sources)
endif()
# In a layered build, the engine over the fixture packs of tests/fixture_packs.h,
# each compiled once in TAU_FIXTURE_SHARDS units.
set(TAU_FIXTURE_SHARDS 4)
if(TAU_PACK_LAYERED)
	set(_fixture_TAU_BV_SBF bv sbf)
	set(_fixture_TAU_SBF sbf)
	math(EXPR _last "${TAU_FIXTURE_SHARDS} - 1")
	tau_pack_partition("(_HOT)?" ${TAU_FIXTURE_SHARDS} _fixture_own _fixture_load _fixture_n)
	foreach(_fixture TAU_BV_SBF TAU_SBF)
		set(_fits TRUE)
		foreach(_id ${_fixture_${_fixture}})
			if(NOT _id IN_LIST TAU_PACK_BA_IDS)
				set(_fits FALSE)
			endif()
		endforeach()
		if(NOT _fits)
			continue()
		endif()
		foreach(_k RANGE ${_last})
			set(_src "${CMAKE_BINARY_DIR}/generated/pack_shards/instantiate_fixture_${_fixture}_${_k}.cpp")
			set(_first "")
			if(_k EQUAL 0)
				set(_first "#define TAU_FIXTURE_FIRST\n")
			endif()
			file(CONFIGURE OUTPUT "${_src}" @ONLY CONTENT
"// Generated by tests/CMakeLists.txt: unit ${_k} of ${TAU_FIXTURE_SHARDS} of the engine over the
// fixture pack ${_fixture} (tests/fixture_packs.h).
#include \"tau.h\"
#include \"api.h\"
#include \"tau_spec.h\"
#include \"tau_pack.h\"
#include \"pack_extern.h\"
#define TAU_FIXTURE_${_fixture}
${_first}${_fixture_own_${_k}}
#include \"instantiate_fixture_pack.h\"
")
			list(APPEND _test_fixture_sources "${_src}")
		endforeach()
	endforeach()
endif()
if(NOT TAU_SPLIT)
	list(APPEND _test_pack_sources ${_test_fixture_sources})
endif()
add_library(TAU_test_pack STATIC ${_test_pack_sources})
if(TAU_SPLIT)
	tau_split_target(TAU_test_pack)
endif()
target_include_directories(TAU_test_pack PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_setup(TAU_test_pack)
target_link_libraries(TAU_test_pack PUBLIC ${TAU_STATIC_LIB_NAME} ${TAU_BA_LINK_LIBS})
add_dependencies(TAU_test_pack tau_header)
if(TAU_IS_GNU_OR_CLANG)
	# the tests link without LTO, so an LTO object here is only extra work
	target_compile_options(TAU_test_pack PRIVATE -fno-lto)
endif()
# In a layered build it parses the suites' precompiled header instead of its
# own headers: test_pch.h declares extern what a shard then instantiates.
if(TARGET TAU_test_pch AND TAU_PACK_LAYERED)
	_tau_test_compile_options(TAU_test_pack)
	target_link_libraries(TAU_test_pack PRIVATE doctest)
	target_precompile_headers(TAU_test_pack REUSE_FROM TAU_test_pch)
	tau_pch_cacheable(TAU_test_pack)
endif()
# Each shard takes about 4 GB to compile and none waits on another, so Ninja
# would otherwise start all eight at once. In a layered build
# (cmake/tau-pack-shards.cmake) a shard compiles its own entries only and takes
# 1 GB, but a unit of a fixture pack 1.6 GB.
tau_heavy_pool(TAU_test_pack)
# In a split build the suites with a pack of their own link this library in the
# place of TAU_test_pack: the test packs and the fixture packs over the headers of
# src themselves.
if(TAU_SPLIT)
	add_library(TAU_test_fixtures STATIC ${_test_fixture_sources})
	target_include_directories(TAU_test_fixtures PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	target_setup(TAU_test_fixtures)
	target_link_libraries(TAU_test_fixtures PUBLIC ${TAU_STATIC_LIB_NAME} ${TAU_BA_LINK_LIBS})
	target_link_libraries(TAU_test_fixtures PRIVATE doctest)
	target_compile_options(TAU_test_fixtures PRIVATE -fno-lto)
	add_dependencies(TAU_test_fixtures tau_header)
	_tau_test_compile_options(TAU_test_fixtures)
	if(TARGET TAU_test_pch_own)
		target_precompile_headers(TAU_test_fixtures REUSE_FROM TAU_test_pch_own)
		tau_pch_cacheable(TAU_test_fixtures)
	endif()
	tau_heavy_pool(TAU_test_fixtures)
endif()

# Build and register one test target from an explicit source path, so a suite
# can live outside the directory that adds it -- a BA's own tests do.
function(_tau_add_test_target N src work_dir)
	add_executable(${N} "${src}")
	target_setup(${N})
	target_include_directories(${N} PUBLIC ${work_dir})
	# extern template declarations for the test BA packs, instantiated in libTAU
	# test_cvc5 is skipped: its own file-scope TermManager collides with tau.h's;
	# test_platform_macros too: it defines its macros before any header, and
	# includes this one itself after them
	set(_no_test_pack test_cvc5 test_platform_macros)
	if(NOT "${N}" IN_LIST _no_test_pack AND TARGET TAU_test_pch)
		# test_pch.h starts with extern_template_test_pack.h
		if(TAU_SPLIT AND "${N}" IN_LIST TAU_SPLIT_OWN_PACK_TESTS)
			target_precompile_headers(${N} REUSE_FROM TAU_test_pch_own)
		else()
			target_precompile_headers(${N} REUSE_FROM TAU_test_pch)
		endif()
		tau_pch_cacheable(${N})
	elseif(NOT "${N}" IN_LIST _no_test_pack)
		if(MSVC)
			target_compile_options(${N} PUBLIC
				/FI${PROJECT_SOURCE_DIR}/src/extern_template_test_pack.h)
		else()
			target_compile_options(${N} PUBLIC
				-include ${PROJECT_SOURCE_DIR}/src/extern_template_test_pack.h)
		endif()
	endif()
	set(_pack TAU_test_pack)
	if(TAU_SPLIT AND "${N}" IN_LIST TAU_SPLIT_OWN_PACK_TESTS)
		set(_pack TAU_test_fixtures)
	elseif(TAU_SPLIT)
		tau_split_target(${N})
	endif()
	target_link_libraries(${N} TAU_test_main ${_pack} ${TAU_STATIC_LIB_NAME} doctest ${TAU_BA_LINK_LIBS})
	if("${N}" IN_LIST TAU_HEAVY_TESTS)
		tau_heavy_pool(${N})
	endif()
	# GetProcessMemoryInfo for the blasting suite's current-VM query.
	if(WIN32)
		target_link_libraries(${N} psapi)
	endif()
	# The suite's own path, for a test that re-executes itself as a worker.
	target_compile_definitions(${N} PRIVATE
		TAU_TEST_EXE_PATH="$<TARGET_FILE:${N}>")
	add_dependencies(${N} tau_header)
	_tau_test_compile_options(${N})
	if(EMSCRIPTEN)
		# the generated grammar tables overflow the default 64KiB wasm stack
		# at module load. With -pthread, memory is shared and cannot grow at
		# startup, so INITIAL_MEMORY must hold the static data and the stack.
		target_link_options(${N} PRIVATE
			"SHELL:-s STACK_SIZE=16777216"
			"SHELL:-s INITIAL_MEMORY=33554432"
			"SHELL:-s ALLOW_MEMORY_GROWTH=1"
			# Growable buffers where the engine has them. =2 needs Node 26.
			"SHELL:-s GROWABLE_ARRAYBUFFERS=1"
			"-Wno-pthreads-mem-growth")
	endif()
	# Heavy adversarial / fuzz suites need more than the ctest default;
	# their hundred-plus deep LTL+ABA-oracle cases routinely run >600s
	# on the CI hardware, and test_ltl_fuzz's three property runs take
	# 400-550 s alone in a -O0 build, so any parallel load tips it over;
	# test_pointwise_revision_matrix revises 324 pairs of shapes three
	# times over, 360 s in a release build. test_bv_overflow_oracle decides
	# thousands of small bitvector formulas per shard, minutes each at -O0.
	# Everything else gets the default.
	if("${N}" MATCHES "^test_(ltl_aba|ltl_soundness_regression|ltl_fuzz|pointwise_revision_matrix|bv_overflow_oracle)$")
		set(_TAU_TEST_TIMEOUT 1500)
	else()
		set(_TAU_TEST_TIMEOUT 600)
	endif()
	_tau_test_shards("${N}" _tau_shard_names _tau_shard_args)
	if(DEFINED TAU_TEST_COMPILE_CASES_${N})
		if(DEFINED TAU_TEST_SHARDS_${N} OR DEFINED TAU_TEST_OWN_CASES_${N})
			message(FATAL_ERROR "${N}: TAU_TEST_COMPILE_CASES_${N} excludes "
				"TAU_TEST_SHARDS_${N} and TAU_TEST_OWN_CASES_${N}")
		endif()
		if("${TAU_TEST_COMPILE_CASES_${N}}" MATCHES "[,;]")
			message(FATAL_ERROR "TAU_TEST_COMPILE_CASES_${N}: one doctest "
				"name pattern, with no comma or semicolon")
		endif()
		set(_tau_shard_args
			"--test-case-exclude=${TAU_TEST_COMPILE_CASES_${N}}")
	endif()
	foreach(_tau_test _tau_args IN ZIP_LISTS _tau_shard_names _tau_shard_args)
		string(REPLACE "${_tau_arg_sep}" ";" _tau_args "${_tau_args}")
		add_test(NAME ${_tau_test} COMMAND ${TEST_RUNNER}
			"${PROJECT_BINARY_DIR}/${N}${TEST_SUFFIX}" ${_tau_args})
		_tau_suite_environment(_tau_test_env "${_tau_test}")
		set_tests_properties(${_tau_test}
			PROPERTIES WORKING_DIRECTORY ${work_dir}
			ENVIRONMENT "${_tau_test_env}"
			ENVIRONMENT_MODIFICATION "TAU_NLANG_API_KEY=unset:"
			TIMEOUT ${_TAU_TEST_TIMEOUT})
		if(DEFINED TAU_TEST_OWN_CASES_${N})
			set_tests_properties(${_tau_test}
				PROPERTIES FAIL_REGULAR_EXPRESSION "${_tau_no_case_ran}")
		endif()
		tau_test_mark_slow(${_tau_test} ${N})
	endforeach()
	if(DEFINED TAU_TEST_COMPILE_CASES_${N})
		set(_tau_test "${N}-compile")
		add_test(NAME ${_tau_test} COMMAND ${TEST_RUNNER}
			"${PROJECT_BINARY_DIR}/${N}${TEST_SUFFIX}"
			"--test-case=${TAU_TEST_COMPILE_CASES_${N}}")
		_tau_suite_environment(_tau_test_env "${_tau_test}")
		set_tests_properties(${_tau_test}
			PROPERTIES WORKING_DIRECTORY ${work_dir}
			ENVIRONMENT "${_tau_test_env}"
			ENVIRONMENT_MODIFICATION "TAU_NLANG_API_KEY=unset:"
			TIMEOUT 900)
		tau_test_mark_compile(${_tau_test})
		tau_test_mark_slow(${_tau_test} ${N})
	endif()
endfunction()

# Sets <out> to the environment in which <test>, a test of a C++ suite, runs;
# ENVIRONMENT_MODIFICATION "TAU_NLANG_API_KEY=unset:" goes beside it.
function(_tau_suite_environment out test)
	# No suite sends anything to an LLM provider: the nlang oracle finds no
	# key unless a case sets one, or a stub endpoint does. TAU_NLANG_API_KEY
	# is unset rather than emptied: an empty one is an option value.
	set(_env
		"LD_LIBRARY_PATH=${PROJECT_SOURCE_DIR}/external/cvc5/build/src:$ENV{LD_LIBRARY_PATH}"
		"OPENAI_API_KEY=" "ANTHROPIC_API_KEY=")
	# The Spot store package's bin dir, when configure had to build one; the
	# suite helpers probe TAU_SPOT_BIN before PATH.
	if(TAU_SPOT_BIN)
		set(_spot_bin "${TAU_SPOT_BIN}")
		if(CMAKE_CROSSCOMPILING_EMULATOR AND TAU_DEPS_TARGET MATCHES "^windows-")
			tau_wine_path(_spot_bin "${_spot_bin}")
		endif()
		list(APPEND _env "TAU_SPOT_BIN=${_spot_bin}")
	endif()
	# The listener's file, one per test, and the name the launcher files the
	# process under.
	tau_test_measure_environment(_measure "${test}")
	list(APPEND _env ${_measure})
	set(${out} "${_env}" PARENT_SCOPE)
endfunction()

# The program `tau compile` builds of the codegen fixture <fixture>, or of the
# step-guard spec when <fixture> is empty, against `tau` running the same spec
# over the same input tape (test_codegen_parity.cpp, the doctest case
# <test_case>), as the test test_codegen_run_parity-<name>.
function(_tau_add_codegen_run_parity name test_case fixture)
	set(_test "test_codegen_run_parity-${name}")
	add_test(NAME ${_test} COMMAND ${TEST_RUNNER}
		"${PROJECT_BINARY_DIR}/test_codegen_parity${TEST_SUFFIX}"
		"--test-case=${test_case}")
	_tau_suite_environment(_env "${_test}")
	list(APPEND _env "TAU_CODEGEN_RUN_PARITY_TEST=1")
	if(fixture)
		list(APPEND _env "TAU_CODEGEN_PARITY_ONLY=${fixture}")
	endif()
	set_tests_properties(${_test} PROPERTIES
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests"
		ENVIRONMENT "${_env}"
		ENVIRONMENT_MODIFICATION "TAU_NLANG_API_KEY=unset:"
		TIMEOUT 900)
	tau_test_mark_compile(${_test})
endfunction()

# Register a backend's own suites, e.g. the cvc5 smoke tests. A backend serves
# whichever algebras ask for it rather than being one, so what decides its
# suites is the package: they are skipped unless a BA of the pack requires it,
# which _tau_add_owned_test() checks from the source's own includes.
function(tau_add_backend_tests)
	file(GLOB _srcs "${PROJECT_SOURCE_DIR}/src/backends/*/tests/*.cpp")
	foreach(_src ${_srcs})
		_tau_add_owned_test("${_src}")
	endforeach()
endfunction()

# Build and register one suite owned by a plugin or a backend: the source lives
# outside tests/, so it needs the shared fixture directories on its include path
# and the package check add() applies to central suites.
function(_tau_add_owned_test src)
	get_filename_component(_n "${src}" NAME_WE)
	if(_n IN_LIST TAU_SKIP_TESTS)
		message(STATUS "Skipping C++ test ${_n} (covered by REPL test)")
		return()
	endif()
	tau_test_skip_slow("${_n}" _skip)
	if(_skip)
		return()
	endif()
	if(NOT TAU_BUILD_CODEGEN_TESTS AND _n IN_LIST TAU_CODEGEN_TESTS)
		message(STATUS "Skipping ${_n}: TAU_BUILD_CODEGEN_TESTS is OFF")
		return()
	endif()
	if(EMSCRIPTEN AND _n IN_LIST TAU_TESTS_REQUIRE_CODEGEN)
		message(STATUS "Skipping ${_n}: codegen not supported under Emscripten yet")
		return()
	endif()
	if(NOT EXISTS "${src}")
		message(FATAL_ERROR "declared test does not exist: ${src}")
	endif()
	foreach(_req ${TAU_BA_TEST_REQUIRES_${_n}})
		if(NOT _req IN_LIST TAU_PACK_BA_IDS)
			message(STATUS
				"Skipping ${_n}: needs BA '${_req}', not in TAU_BAS")
			return()
		endif()
	endforeach()
	# a suite may use a dependency directly -- cvc5 as an oracle -- which is
	# configured only when some BA in the pack requires it
	tau_test_required_packages(_pkgs "${src}")
	foreach(_pkg ${_pkgs})
		if(NOT _pkg IN_LIST TAU_BA_REQUIRED_PACKAGES)
			message(STATUS
				"Skipping ${_n}: needs package '${_pkg}', which no BA in TAU_BAS requires")
			return()
		endif()
	endforeach()
	_tau_add_test_target("${_n}" "${src}" "${PROJECT_SOURCE_DIR}/tests")
	# shared fixtures such a suite includes by bare name
	target_include_directories("${_n}" PUBLIC
		${PROJECT_SOURCE_DIR}/tests/unit
		${PROJECT_SOURCE_DIR}/tests/integration
		${PROJECT_SOURCE_DIR}/tests/integration/satisfiability
		${PROJECT_SOURCE_DIR}/tests/integration/solver)
endfunction()

# Register the suites the pack's BAs declare in their manifests. Ownership
# decides them, so unlike add() they need no requirement read from the source.
function(tau_add_owned_ba_tests)
	foreach(_src ${TAU_BA_TESTS_RESOLVED})
		_tau_add_owned_test("${_src}")
	endforeach()
endfunction()

#
# Integration testing
#
set_property(CACHE TAU_BUILD_INTEGRATION PROPERTY STRINGS "OFF" "ON")

if (TAU_BUILD_INTEGRATION)
	enable_testing()
	add_subdirectory(integration)
endif ()

#
# Unit testing
#
set_property(CACHE TAU_BUILD_UNIT_TESTS PROPERTY STRINGS "OFF" "ON")

if (TAU_BUILD_UNIT_TESTS)
	enable_testing()
	add_subdirectory(unit)
	# The compiled program against `tau` over the same input tape, for six
	# fixtures of distinct shapes, inputs of three algebras and tapes of
	# several steps (an output that reads its own past, a lookback of two,
	# two inputs and two outputs, an eventuality, a read of an
	# earlier step that folds away, tuple-typed streams), and for the
	# step-guard spec. The REPL's compile_run cases compare specs with no input. Each
	# test builds a program, so it counts as a compile test.
	if (TARGET test_codegen_parity AND TARGET ${TAU_EXECUTABLE_NAME}
			AND NOT CMAKE_CROSSCOMPILING)
		foreach(_tau_fixture accumulator_own_past ltl_lookback_depth2
				ltl_multiio_dual_mirror mixed_input_output_qlt
				warm_up_tautology tuple_streams branch_on_a_number
				branch_on_another_number)
			_tau_add_codegen_run_parity(${_tau_fixture}
				"compile+run vs interpreter over the codegen_specs corpus"
				${_tau_fixture})
		endforeach()
		_tau_add_codegen_run_parity(step_guard
			"compile+run vs interpreter: __step_ge-bearing spec over 4+ steps"
			"")
	endif ()
endif ()

#
# Suites owned by the pack's BAs
#
# One registration for both kinds: a manifest lists what the algebra owns, not
# where it used to live. TAU_BUILD_BA_TESTS=OFF leaves them to another build
# of the same tree, as the macOS CI shards split the suite.
set_property(CACHE TAU_BUILD_BA_TESTS PROPERTY STRINGS "OFF" "ON")
if ((TAU_BUILD_UNIT_TESTS OR TAU_BUILD_INTEGRATION) AND TAU_BUILD_BA_TESTS)
	enable_testing()
	tau_add_owned_ba_tests()
	tau_add_backend_tests()
endif ()

#
# API testing
#
set_property(CACHE TAU_BUILD_API_TESTS PROPERTY STRINGS "OFF" "ON")
if (TAU_BUILD_API_TESTS)
	enable_testing()
	add_subdirectory(api)
endif ()

#
# REPL testing
#
set_property(CACHE TAU_BUILD_REPL_TESTS PROPERTY STRINGS "OFF" "ON")

if (TAU_BUILD_REPL_TESTS)
	enable_testing()
	add_subdirectory(repl)
endif ()

#
# Benchmark testing
#
# The valgrind benchmark tests reference the tau executable target, so only
# add them when that target is actually going to be built.
if (TAU_BUILD_BENCHMARK AND TAU_BUILD_EXECUTABLE)
	enable_testing()
	add_subdirectory(benchmark)
endif ()

#
# The whole suite above, once more, inside headless Chrome
# (TAU_BUILD_BROWSER_TESTS, see the top-level CMakeLists.txt for the
# Chrome/puppeteer-core install this depends on). One ctest entry rather
# than one per test: bindings/js/tests/run-suite-in-chrome.js discovers the
# list itself via `ctest --show-only=json-v1` so it can share one browser
# and one static server per directory across the batch, which per-test
# registration could not give it.
#
if (EMSCRIPTEN AND TAU_BUILD_BROWSER_TESTS)
	enable_testing()
	add_test(NAME browser_suite
		COMMAND "${NODE_EXECUTABLE}"
			"${PROJECT_SOURCE_DIR}/bindings/js/tests/run-suite-in-chrome.js"
			"${PROJECT_BINARY_DIR}")
	# ~460s observed at the default concurrency (2); 1200s leaves headroom
	# without masking a genuine hang.
	set_tests_properties(browser_suite PROPERTIES TIMEOUT 1200)
endif ()

#
# The TAU_ variables of node reach the wasm module (bindings/js/tests/env.js).
# Needs no native tau.
#
if (EMSCRIPTEN AND TAU_BUILD_BINDING_JS)
	enable_testing()
	add_test(NAME js_env
		COMMAND "${NODE_EXECUTABLE}"
			"${PROJECT_SOURCE_DIR}/bindings/js/tests/env.js")
	set_tests_properties(js_env PROPERTIES
		ENVIRONMENT "TAU_WASM_JS=${PROJECT_BINARY_DIR}/tau.js"
		TIMEOUT 120
		LABELS node_only)
endif ()

#
# The budgets, switches and BA options of the wasm library
# (bindings/js/tests/budgets.js). Needs no native tau. It runs as `npm test`
# runs it: the package's copy (tau_js_package_assets), with no TAU_WASM_JS,
# loads the package's tau.js.
#
if (EMSCRIPTEN AND TAU_BUILD_BINDING_JS)
	enable_testing()
	add_test(NAME js_budgets
		COMMAND "${NODE_EXECUTABLE}" "${PROJECT_BINARY_DIR}/tests/budgets.js")
	set_tests_properties(js_budgets PROPERTIES
		TIMEOUT 120
		LABELS node_only)
endif ()

#
# The smoke tests of the CommonJS and the ESM library (bindings/js/tau.node.js
# and tau.node.mjs), from the copies beside the library.
#
if (EMSCRIPTEN AND TAU_BUILD_BINDING_JS)
	enable_testing()
	foreach (_smoke js mjs)
		add_test(NAME js_smoke_${_smoke}
			COMMAND "${NODE_EXECUTABLE}"
				"${PROJECT_BINARY_DIR}/tau.node.${_smoke}")
		set_tests_properties(js_smoke_${_smoke} PROPERTIES
			TIMEOUT 120
			LABELS node_only)
	endforeach ()
endif ()

#
# The JavaScript parity check: the wasm module against a native tau from this
# same source and pack (bindings/js/tests/parity.js). A preset that promises
# this gate sets TAU_PARITY_REQUIRE_NATIVE, which fails on a missing or stale one.
#
if (EMSCRIPTEN AND TAU_BUILD_BINDING_JS)
	if (NOT EXISTS "${TAU_PARITY_NATIVE_BIN}")
		if (TAU_PARITY_REQUIRE_NATIVE)
			message(FATAL_ERROR
				"js_parity is required by this preset, but no native tau is at "
				"${TAU_PARITY_NATIVE_BIN} (build it first: "
				"./dev preset release-tau)")
		endif()
		message(STATUS
			"js_parity not registered: no native tau at ${TAU_PARITY_NATIVE_BIN} "
			"(build it with ./dev preset release-tau)")
	else()
		# The native tau is the parity ground truth, so a stale one from another
		# commit would compare the wasm module against the wrong build.
		if (TAU_PARITY_REQUIRE_NATIVE)
			execute_process(
				COMMAND "${TAU_PARITY_NATIVE_BIN}" --version
				OUTPUT_VARIABLE _tau_parity_native_version
				OUTPUT_STRIP_TRAILING_WHITESPACE
				RESULT_VARIABLE _tau_parity_native_rc
				ERROR_QUIET)
			if (NOT _tau_parity_native_rc EQUAL 0)
				message(FATAL_ERROR
					"js_parity: ${TAU_PARITY_NATIVE_BIN} did not run "
					"(exit ${_tau_parity_native_rc}); rebuild it")
			endif()
			if (TAU_GIT_COMMIT_HASH)
				string(FIND "${_tau_parity_native_version}" "${TAU_GIT_COMMIT_HASH}"
					_tau_parity_hash_pos)
				if (_tau_parity_hash_pos EQUAL -1)
					message(FATAL_ERROR
						"js_parity: native tau at ${TAU_PARITY_NATIVE_BIN} reports "
						"'${_tau_parity_native_version}', not this commit "
						"(${TAU_GIT_COMMIT_HASH}); rebuild it with "
						"./dev preset release-tau")
				endif()
			endif()
		endif()
		enable_testing()
		add_test(NAME js_parity
			COMMAND "${NODE_EXECUTABLE}"
				"${PROJECT_SOURCE_DIR}/bindings/js/tests/parity.js")
		set_tests_properties(js_parity PROPERTIES
			ENVIRONMENT "TAU_WASM_JS=${PROJECT_BINARY_DIR}/tau.js;TAU_NATIVE_BIN=${TAU_PARITY_NATIVE_BIN}"
			TIMEOUT 600
			LABELS node_only)
	endif()
endif ()

#
# The REPL suite inside the browser REPL page, in headless Chrome
# (TAU_BUILD_REPL_BROWSER_TESTS). The test list comes from the node build's
# ctest registration, because the page's own directory holds only the page
# (see AGENTS.md): run ./dev preset release-wasm-repl-tests before this suite.
#
if (TAU_BUILD_REPL_BROWSER_TESTS)
	enable_testing()
	add_test(NAME repl_browser_suite
		COMMAND "${NODE_EXECUTABLE}"
			"${PROJECT_SOURCE_DIR}/bindings/js/tests/repl-suite-in-chrome.js"
			"${PROJECT_BINARY_DIR}"
			"${TAU_REPL_BROWSER_TEST_LIST_DIR}")
	# A page load per test; the node suite's own wall time is minutes, and
	# the browser reloads a ~20 MB module each time.
	set_tests_properties(repl_browser_suite PROPERTIES
		TIMEOUT 7200
		LABELS node_only)
endif ()

#
# The SDK box carries the license of everything it bundles. The licenses go
# wherever libTAU.a goes, which every build from the store installs, so the
# check runs in every test build, not only in the package presets. The headers,
# the amalgamated tau.h among them, are installed only by a build of the static
# library (TAU_BUILD_STATIC_LIBRARY), so the check asks for tau.h only there.
#
if (TARGET ${TAU_STATIC_LIB_NAME})
	if ("cvc5" IN_LIST TAU_BA_REQUIRED_PACKAGES)
		set(_tau_sdk_lic_cvc5 ON)
	else ()
		set(_tau_sdk_lic_cvc5 OFF)
	endif ()
	if (TAU_BUILD_STATIC_LIBRARY)
		set(_tau_sdk_headers ON)
	else ()
		set(_tau_sdk_headers OFF)
	endif ()
	add_test(NAME test_sdk_licenses
		COMMAND ${CMAKE_COMMAND}
			"-DBUILD_DIR=${PROJECT_BINARY_DIR}"
			"-DPREFIX=${CMAKE_CURRENT_BINARY_DIR}/sdk-licenses"
			"-DWITH_CVC5=${_tau_sdk_lic_cvc5}"
			"-DWITH_HEADERS=${_tau_sdk_headers}"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/packaging/check_sdk_licenses.cmake")
	set_tests_properties(test_sdk_licenses PROPERTIES TIMEOUT 600)
endif ()

#
# The Spot store package is built with the patches of
# scripts/dep/common/spot/patches and carries them. A host that runs the tools
# of another platform has no ltlsynt to ask.
#
if (TAU_SPOT_PREFIX AND NOT CMAKE_CROSSCOMPILING)
	add_test(NAME test_spot_package
		COMMAND ${CMAKE_COMMAND}
			"-DPREFIX=${TAU_SPOT_PREFIX}"
			"-DPATCH_DIR=${PROJECT_SOURCE_DIR}/scripts/dep/common/spot/patches"
			"-DEXE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/packaging/check_spot_package.cmake")
	set_tests_properties(test_spot_package PROPERTIES TIMEOUT 600)
endif ()

#
# The cvc5 store recipe hands its producer the configure options its identity
# records, and installs the libraries under lib on every host. A check of the
# recipe text, so it runs in every test build, with or without cvc5.
#
add_test(NAME test_cvc5_recipe_args
	COMMAND ${CMAKE_COMMAND}
		"-DRECIPE=${PROJECT_SOURCE_DIR}/scripts/dep/common/cvc5.sh"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/packaging/check_cvc5_recipe_args.cmake")

#
# The fold shapes AGENTS.md forbids, each of which crashes a compiler or
# instantiates a member for every BA. A check of the source text, so it runs in
# every test build.
#
add_test(NAME test_fold_shapes
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/fold_shapes"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_fold_shapes.cmake")

#
# Every logging channel the code names is in the LOG_ENABLED_CHANNELS list of
# src/logging.h. A check of the source text, so it runs in every test build.
#
add_test(NAME test_log_channels
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_log_channels.cmake")

#
# The tau algebra calls the zero test of a constant of type tau realizability,
# never satisfiability. A check of the source text, so it runs in every test
# build.
#
add_test(NAME test_tau_zero_wording
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_tau_zero_wording.cmake")

#
# The step of a stream's read is taken apart in src/steps.h alone. A check of the
# source text, so it runs in every test build.
#
add_test(NAME test_read_steps
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_read_steps.cmake")

add_test(NAME test_one_specification_admission
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_specification_admission.cmake")

#
# The node prelude of the wasm CLI (src/tau_stdin_node.pre.js), run against
# stubs of node's fs and of the Emscripten filesystem, so it needs node but no
# wasm build. The label node_only keeps the browser suite, which takes an
# entry whose last argument ends in .js for a wasm test, from running it.
#
if (NODE_EXECUTABLE)
	set(_tau_prelude_node "${NODE_EXECUTABLE}")
else ()
	find_program(TAU_NODE_EXECUTABLE NAMES node nodejs)
	set(_tau_prelude_node "${TAU_NODE_EXECUTABLE}")
endif ()
if (_tau_prelude_node)
	add_test(NAME test_wasm_cli_node_prelude
		COMMAND "${_tau_prelude_node}"
			"${CMAKE_CURRENT_SOURCE_DIR}/repl/check_node_prelude.js"
			"${PROJECT_SOURCE_DIR}/src/tau_stdin_node.pre.js")
	set_tests_properties(test_wasm_cli_node_prelude PROPERTIES
		LABELS node_only)
endif ()

#
# The BA registry of cmake/tau_bas.cmake, run in script mode over copies of the
# manifests, so it runs in every test build whatever the pack.
#
add_test(NAME test_tau_bas
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/tau_bas"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_tau_bas.cmake")

#
# The amalgamated tau.h is generated into the build folder, and no copy is in
# the source tree.
#
add_test(NAME test_generated_headers
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		"-DHEADER=${TAU_PACK_INCLUDE_DIR}/tau.h"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_generated_headers.cmake")

#
# The job counts of cmake/tau-jobs.cmake on fixed machines, through its script
# mode and through a configure of a project with no language, so it runs in
# every test build.
#
add_test(NAME test_build_jobs
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/build_jobs"
		"-DGENERATOR=${CMAKE_GENERATOR}"
		"-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_jobs.cmake")

#
# The ltlsynt of the LTL suites follows the Spot package each configure
# resolves, through configures of a project with no language, so it runs in
# every test build.
#
add_test(NAME test_ltlsynt_program
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/ltlsynt_program"
		"-DGENERATOR=${CMAKE_GENERATOR}"
		"-DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_ltlsynt.cmake")

#
# Every entry of src/pack_instances.def names a template a layered build can
# instantiate (cmake/tau-pack-shards.cmake): one translation unit declares the
# whole list extern, built when the test runs. Where the list fits the build
# and the build is not layered; a layered build compiles the list itself.
#
if (TAU_PACK_LIST_FITS AND NOT TAU_PACK_LAYERED)
	add_library(tau_pack_instances_list OBJECT EXCLUDE_FROM_ALL
		"${CMAKE_CURRENT_SOURCE_DIR}/lint/pack_instances_list.cpp")
	target_setup(tau_pack_instances_list)
	target_link_libraries(tau_pack_instances_list PRIVATE
		${TAU_STATIC_LIB_NAME} ${TAU_BA_LINK_LIBS})
	add_test(NAME test_pack_instances_list
		COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}"
			--config $<CONFIG> --target tau_pack_instances_list)
endif ()

#
# The pack lists are fresh: the hand-written extern declarations of
# src/extern_template_test_pack.h match the instantiations of
# src/instantiate_pack.cpp, and each row of src/pack_instances.def and
# src/test_pack_instances.def names a template that is declared, once, with a
# parameter count that fits it (scripts/check-pack-lists.py: textual, no
# build, a few seconds). It runs in every configuration, layered included;
# test_pack_instances_list above stays the check by the compiler.
#
find_program(TAU_PACK_CHECK_PYTHON NAMES python3 python)
if (TAU_PACK_CHECK_PYTHON)
	add_test(NAME test_print_grammar
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/lint/check_print_grammar.py")
	add_test(NAME test_pack_lists_fresh
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${PROJECT_SOURCE_DIR}/scripts/check-pack-lists.py"
			"${PROJECT_SOURCE_DIR}")
endif ()

#
# Nothing new in src lets an answer depend on the run it is given in: a walk in
# the order of addresses or of a hash table, a counter, a clock
# (docs/design/same_answer.md; textual, no build, half a minute).
#
if (TAU_PACK_CHECK_PYTHON)
	add_test(NAME test_walk_order
		COMMAND ${CMAKE_COMMAND}
			"-DPYTHON=${TAU_PACK_CHECK_PYTHON}"
			"-DROOT=${PROJECT_SOURCE_DIR}"
			"-DWORK=${CMAKE_CURRENT_BINARY_DIR}/walk_order"
			-P "${CMAKE_CURRENT_SOURCE_DIR}/lint/check_walk_order.cmake")
endif ()

#
# The files test_repl-second_order_independent_*.cmake are what their generator
# writes, with every answer computed again (no build, no tau, a quarter of a minute).
#
if (TAU_PACK_CHECK_PYTHON)
	add_test(NAME test_second_order_suite_fresh
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/second_order_oracle/gen_suite.py" --check)
endif ()

#
# Recompute updates_unplayed.txt, updates_unread.txt and updates_look_back.txt in repl/regressions,
# and hold the judge against the earlier questions in updates.txt (no build, no tau).
#
if (TAU_PACK_CHECK_PYTHON)
	add_test(NAME test_update_suite_fresh
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/update_oracle/generate.py" --check)
	add_test(NAME test_update_look_back_fresh
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/update_oracle/look_back.py" --check)
	add_test(NAME test_update_judge
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/update_oracle/test_judge.py")
endif ()

#
# README.md and the table of its examples fit together: every example the table
# says is in the README stands there, and the blocks, the table rows and the
# sentences that give an example its T or F agree with the entries (textual, no
# tau, a few seconds; what it does not compare is in the head of the script).
# test_repl-readme_examples_* type the entries.
#
if (TAU_PACK_CHECK_PYTHON)
	add_test(NAME test_readme_examples_fit
		COMMAND "${TAU_PACK_CHECK_PYTHON}" -I
			"${CMAKE_CURRENT_SOURCE_DIR}/readme/check_readme_examples.py"
			--text)
endif ()

#
# The presets of CMakePresets.json as ./dev reads them, a check of the preset
# files, so it runs in every test build.
#
add_test(NAME test_build_presets
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_presets.cmake")
add_test(NAME test_sdk_package_suffixes
	COMMAND ${CMAKE_COMMAND}
		"-DROOT=${PROJECT_SOURCE_DIR}"
		-P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_sdk_package_suffixes.cmake")

#
# ./dev and the scripts it runs, with a stub in place of every configure,
# build, ctest, git and docker call, so it builds nothing and runs in every
# test build.
#
if (TAU_BASH AND CMAKE_HOST_UNIX)
	add_test(NAME test_dev_scripts
		COMMAND "${TAU_BASH}"
			"${CMAKE_CURRENT_SOURCE_DIR}/dev/test_dev_scripts.sh"
			"${PROJECT_SOURCE_DIR}" "${CMAKE_COMMAND}")
endif ()

include(tau-cross-test-environment)
tau_set_cross_test_environment()
