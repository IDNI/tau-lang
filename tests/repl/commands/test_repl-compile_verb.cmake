# `tau compile` verb: emit + build + run the echo spec end-to-end.
include(add_compile_test)

add_compile_test(compile_verb-echo
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

# The worked example of the README builds as its Makefile builds it.
add_compile_test(compile_verb-example_reactive_program
	"${CMAKE_SOURCE_DIR}/examples/reactive_program/spec.tau"
	REQUIRES hostfs)

# Period-terminated spec: proves compile_spec parses via get_spec, not just
# the bare-formula get_formula fallback (echo.tau above has no period).
add_compile_test(compile_verb-echo_dot
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_dot.tau"
	REQUIRES hostfs)

# A lookback atom under an eventuality drives a __step_ge<k> guard
# (ltl_aba_helpers.tmpl.h's step_guard_prop) into the synthesized strategy;
# this is the emit_main/table_step_provider path's own smoke test for it.
# Every statement starts at step 0, so the spec reads ahead (o1[t+1] =
# o1[t]); the forward shift gives the engine the same lookback statement.
add_compile_test(compile_verb-ltl_lookback_under_eventuality
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/ltl_lookback_under_eventuality.tau"
	REQUIRES hostfs)

# The program prints its report only with --benchmarks.
add_compile_test(compile_verb-run_prints_no_report
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/ltl_lookback_under_eventuality.tau"
	ARGS "-DEXPECT_STDERR=^$"
	REQUIRES hostfs)
add_compile_test(compile_verb-benchmarks_print_the_report
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/ltl_lookback_under_eventuality.tau"
	ARGS "-DRUN_ARGS=--benchmarks"
		"-DEXPECT_STDERR=run: +[0-9.]+ .*produce_step_solution:"
	REQUIRES hostfs)

# --cxx names the compiler the nested cmake configure uses: an unusable
# name must reach that configure (and fail it) instead of being replaced
# by whatever clang++ is on PATH. The spec names no BA so every pack gets
# as far as the configure; it is copied to a temp dir because the build
# tree is placed beside the spec file.
add_compile_test(compile_verb-cxx_override_is_used
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_untyped.tau"
	CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_cxx_override.cmake"
	PASS_REGEX "nonexistent/c\\+\\+")

# --cxx naming a compiler of another family than the SDK's: TauConfig refuses
# it at the configure, before anything is built. The case needs a compiler of
# another family on this machine (on macOS g++ is Apple clang).
if(NOT CMAKE_CROSSCOMPILING)
	# find_program skips its search when the variable already holds a value
	unset(_other_family_cxx)
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		find_program(_other_family_cxx NAMES clang++ NO_CACHE)
	elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
			AND CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
		find_program(_other_family_cxx NAMES cl NO_CACHE)
	elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT APPLE)
		find_program(_other_family_cxx NAMES g++ NO_CACHE)
	endif()
	if(_other_family_cxx)
		add_compile_test(compile_verb-cxx_other_family_refused
			"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_untyped.tau"
			CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_cxx_override.cmake"
			ARGS "-DCXX=${_other_family_cxx}"
			PASS_REGEX "own[ \n]+compiler[ \n]+family")
	endif()
endif()

# An SDK whose recorded compiler is gone, as an installed SDK built on
# another machine: the compile script takes the same compiler from PATH, and
# with none there it fails naming --cxx. The first case needs this build's
# compiler on PATH under its own name, the second a PATH of cmake alone.
get_filename_component(_sdk_cxx_name "${CMAKE_CXX_COMPILER}" NAME)
find_program(_sdk_cxx_on_path NAMES "${_sdk_cxx_name}" NO_CACHE)
if(_sdk_cxx_on_path AND NOT CMAKE_CROSSCOMPILING)
	add_compile_test(compile_verb-sdk_compiler_moved
		"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
		CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_sdk_compiler_moved.cmake"
		NO_PRESET NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
		ARGS "-DMODE=found"
		PASS_REGEX "is not on this machine; using ")
endif()
if(CMAKE_HOST_UNIX AND NOT CMAKE_CROSSCOMPILING)
	add_compile_test(compile_verb-sdk_compiler_missing
		"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_untyped.tau"
		CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_sdk_compiler_moved.cmake"
		NO_PRESET NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
		ARGS "-DMODE=missing"
		PASS_REGEX "which is not on this machine, and no .* is on PATH")
endif()

# The SDK and the compiler may be named relative to the directory tau runs
# in. The configure runs in the build directory, so a path forwarded as given
# pointed under it: the same SDK built when spelled absolute and failed
# ("the cmake build failed") when spelled relative. The absolute case is the
# control and must keep building.
foreach(_mode absolute sdk env)
	add_compile_test(compile_verb-relative_sdk_dir_${_mode}
		"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
		CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_relative_compile_paths.cmake"
		NO_PRESET NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
		ARGS "-DMODE=${_mode}"
		PASS_REGEX "COMPILED: ${_mode}"
		REQUIRES hostfs)
endforeach()
if(CMAKE_HOST_UNIX AND NOT CMAKE_CROSSCOMPILING)
	add_compile_test(compile_verb-relative_cxx
		"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
		CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_relative_compile_paths.cmake"
		NO_PRESET NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
		ARGS "-DMODE=cxx"
		PASS_REGEX "COMPILED: cxx"
		REQUIRES hostfs)
endif()

# A tautological literal reading two steps back, covered by a guard as every
# statement starts at step 0: the spec is realizable and compiles (o2 may be
# 0 at steps 0 and 1).
add_compile_test(compile_verb-warm_up_tautology
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/warm_up_tautology.tau"
	REQUIRES hostfs)

# The program plays the strategy `run` plays. Over each of these specs the
# data game decides, and the program used to play the abstraction's
# strategy instead: it stopped at step 2 finding no witness for its edge,
add_compile_run_test(compile_verb-plays_run_strategy 6
	"(always ([t > 0] -> (o2[t] = o1[t-1] && !(o1[t-1] = 0)))) && (sometimes ([t > 0] && !(o2[t-1] = o1[t])))")
# printed nothing (its edge had no solution at step 0),
add_compile_run_test(compile_verb-plays_run_strategy_from_start 6
	"(always ([t > 0] -> (o2[t] = o1[t-1] && o3[t] = o2[t-1] && (!(o2[t-1] = o1[t]) || !(o2[t-1] = 1))))) && (sometimes ([t > 0] && o1[t] = 0 && o2[t-1] = o1[t]))")
# never met the awaited event,
add_compile_run_test(compile_verb-plays_run_strategy_goal_met 6
	"(always ([t > 0] -> (o2[t]:bv[1] = o1[t-1]:bv[1] && o1[t-1]:bv[1] = 0))) && (sometimes ([t > 0] && !(o1[t]:bv[1] = o2[t-1]:bv[1])))")
# or was refused, its bitvector output given no witness.
add_compile_run_test(compile_verb-plays_run_strategy_witness 6
	"(always ([t > 0] -> o1[t-1]:bv[1] = 0)) && (sometimes ([t > 0] && !(o2[t-1]:bv[1] = 1)))")
# An output no atom of the strategy reads is printed, as `run` prints it.
add_compile_run_test(compile_verb-prints_every_output 6
	"(always (o2[0]:bv[1] = 1 || o2[0]:bv[1] = 0) && o1[1]:bv[1] = 1 && (always ([t > 0] -> !((o3[t-1]:bv[1] = 1 && o3[t]:bv[1] = 0))))) && (sometimes ([t > 1] && o3[t]:bv[1] = o1[t-1]:bv[1] && !(o3[t-2]:bv[1] = 1)))")
# So is one whose atom is true for every value by itself, which folds as soon as
# it is rebuilt with the hooks on.
add_compile_run_test(compile_verb-prints_output_of_a_tautology 4
	"((o3[t]:bv[1] = 0) U (o3[t]:bv[1] = 1)) && (always o1[t]:bv[1] <= 1)")
# The program waits for ENTER at the steps at which `run` waits. The value of <:c>
# settles the part with o3[4], and `run` waits from step 0 on; the program went on
# to step 4 by itself.
add_compile_same_test(compile_verb-waits_as_run_beside_a_constant
	"(G F (o1[t]:bv[1] = 1)) && (o3[4]:bv[1] = 1 || <:c>:bv[1] = 0)."
	KIND TABLE REQUIRES bv)
# A set of programs keeps its fixed step inside a constant: `run` goes on to step 4
# by itself, and the program waited from step 0 on.
add_compile_same_test(compile_verb-waits_as_run_in_a_set_of_programs
	"{ (G F (o1[t]:bv[1] = 1)) && o3[4]:bv[1] = 1 }:tau."
	KIND TABLE REQUIRES bv)
# `run` executes each of these specs by solving each step, with no
# strategy, and so does the program. It used to play the abstraction's
# strategy, which broke the specification at step 1,
add_compile_run_test(compile_verb-solves_as_run 6
	"always ([t > 0] -> (o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = o2[t-1]:bv[1] && o3[t-1]:bv[1] = 0))")
# printed nothing,
add_compile_run_test(compile_verb-solves_as_run_from_start 6
	"(always o3[0] = 0 && (always ([t > 0] -> ((!(o2[t-1] = o1[t-1]) || o2[t-1] = 0) && o1[t-1] = o3[t-1])))) && (sometimes ([t > 0] && o3[t-1] = o1[t-1]))")
# or was refused, its bitvector output given no witness.
add_compile_run_test(compile_verb-solves_as_run_witness 6
	"always ([t > 0] -> o1[t-1]:bv[1] = 1)")
# A signed stream: -100, 50, -25, 12, each quotient rounded toward zero.
add_compile_run_test(compile_verb-signed_quotients 4
	"(o1[0]:int[8] = {-100}:int[8]) && (always ([t > 0] -> o1[t]:int[8] = o1[t-1]:int[8] / {-2}:int[8]))")
# A floating-point stream: each third of 1.0 rounded once.
add_compile_run_test(compile_verb-float_quotients 4
	"(o1[0]:f16 = {1.0}:f16) && (always ([t > 0] -> o1[t]:f16 = o1[t-1]:f16 / {3.0}:f16))")
# One that must take a value at some step, so that a strategy is played.
add_compile_run_test(compile_verb-float_eventually 4
	"(o1[0]:float[3,3] = {0.5}:float[3,3]) && (G (o1[t+1]:float[3,3] = o1[t]:float[3,3] + {0.5}:float[3,3])) && (F (o1[t]:float[3,3] = {1.5}:float[3,3]))")

# --preset, -D and the platform SDK: the artifact configure is driven by the
# artifact's own CMakePresets.json, so these cases need an SDK to be present.
# An unknown --preset is refused before any configure runs.
add_compile_test(compile_verb-unknown_preset
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	PRESET no-such-platform EXPECT_FAIL NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk")

# A -D reaches the emitted project's configure: an unused cache variable
# is named in configure.log.
add_compile_test(compile_verb-define_reaches_configure
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
	ARGS "-DEXTRA_ARGS=-DTAU_COMPILE_PROBE=1" "-DEXPECT_LOG=TAU_COMPILE_PROBE"
		"-DNO_RUN=ON")

# A -D value with a comma is one define: the options repository reads a list
# text as comma separated entries, and the half after the comma would reach
# the configure as a define of its own (-Db, which cmake refuses).
add_compile_test(compile_verb-define_value_keeps_comma
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
	ARGS "-DEXTRA_ARGS=-DTAU_COMPILE_PROBE=a,b" "-DEXPECT_LOG=TAU_COMPILE_PROBE"
		"-DNO_RUN=ON")

# Without --preset the build is native: this build's SDK, the compiler that
# built it and the build type the -D names.
add_compile_test(compile_verb-native_build_type
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	NO_PRESET NO_SDK NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
	ARGS "-DEXTRA_ARGS=-DCMAKE_BUILD_TYPE=RelWithDebInfo"
		"-DEXPECT_LOG=RelWithDebInfo" "-DNO_RUN=ON")

# TAU_CXX names the compiler when --cxx is not given.
add_compile_test(compile_verb-tau_cxx_env
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	NO_PRESET NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk"
	ARGS "-DTAU_CXX_ENV=${CMAKE_CXX_COMPILER}"
		"-DEXPECT_LOG=${CMAKE_CXX_COMPILER}" "-DNO_RUN=ON")

# Output paths: the spec is never the output, an output equal to the spec
# is refused, and a relative -o resolves against the caller's directory.
foreach(_case same_spec default_out relative_out)
	add_compile_test(compile_verb-paths_${_case}
		"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
		CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_compile_paths.cmake"
		NEEDS_SDK "${CMAKE_BINARY_DIR}/sdk" ARGS "-DCASE=${_case}")
endforeach()

# The MinGW platform build is almost never present; the case proves the
# cross preset and its vendored toolchain resolve when it is.
get_filename_component(_tau_build_base "${CMAKE_BINARY_DIR}" DIRECTORY)
add_compile_test(compile_verb-release_w64
	"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	PRESET release-w64 NO_SDK NEEDS_SDK "${_tau_build_base}/release-w64/sdk"
	ARGS "-DNO_RUN=ON")
# The data game decides each of these on codes a table carries since the
# Mealy view covers them: the bits of an 8-bit output,
add_compile_run_test(compile_verb-plays_view_on_bits 6
	"(always ([t > 0] -> ((o1[t]:bv[8] < (o1[t]:bv[8] - {3}:bv[8])) || ({0}:bv[8] = o1[t-1]:bv[8])))) && (sometimes ([t > 0] && ((({3}:bv[8] + o1[t]:bv[8]) <= o1[t-1]:bv[8]) || (o1[t]:bv[8] < {2}:bv[8]))))")
# and the order of qlt values, whose output the program solves each step
# for the point run takes.
add_compile_run_test(compile_verb-plays_view_on_order_types 6
	"(always {0}:qlt <= o1[t]:qlt) && (sometimes ([t > 0] && ({1/2}:qlt > o1[t]:qlt || o1[t-1]:qlt != o1[t-1]:qlt)))")
# With a node table of one node (TAU_TEST_DATA_GAME_MAX_NODES, a hook of the
# tests) the codes of the same spec do not fit, and the data game decides it
# on formulas: its strategy has no Mealy view, and the program, reading the
# same table size from the environment, plays it as run does.
add_compile_run_test(compile_verb-plays_formula_strategy 6
	"(always ([t > 0] -> ((o1[t]:bv[8] < (o1[t]:bv[8] - {3}:bv[8])) || ({0}:bv[8] = o1[t-1]:bv[8])))) && (sometimes ([t > 0] && ((({3}:bv[8] + o1[t]:bv[8]) <= o1[t-1]:bv[8]) || (o1[t]:bv[8] < {2}:bv[8]))))")
if(TEST "test_repl-compile_verb-plays_formula_strategy")
	set_tests_properties("test_repl-compile_verb-plays_formula_strategy"
		PROPERTIES ENVIRONMENT "TAU_TEST_DATA_GAME_MAX_NODES=1")
endif()

include(add_repl_test)

# The Mealy view a program's strategy is built from has no bound of its own:
# the options that bounded it (ltl-mealy-max-states, ltl-mealy-max-edges) are
# retired, so a bound of 0 does not leave `tau gen` without a view and
# without a program. The control is the default, which emits it too.
# A two-stage delay chain whose view has a table. Every clause is scoped: a
# bare clause outside always/sometimes sits outside every temporal operator
# and is refused as too open, and `always` binds tighter than `&&`, so the
# chain is parenthesized. The last clause is a sometimes, not an always: under
# an always it would force every output to 0 and leave a view with no table.
# Both statements start at step 0, so their reads back are guarded by [t > 0].
set(CG_VIEW_SPEC "(always ([t > 0] -> (o2[t]:bv[1] = o1[t-1]:bv[1] && o3[t]:bv[1] = o2[t-1]:bv[1]))) && (sometimes ([t > 0] && o3[t-1]:bv[1] = 0))")
add_raw_repl_test(compile_verb-gen_view_ignores_retired_bounds
	"d=$(mktemp -d) && printf '${CG_VIEW_SPEC}.\\n' > \"$d/s.tau\" && TAU_LTL_MEALY_MAX_STATES=0 TAU_LTL_MEALY_MAX_EDGES=0 ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" && ls \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
	"main.cpp" FAIL_REGEX "Error|Mealy view|does not decide|unsupported"
	REQUIRES hostfs ltlsynt bv)
# The program carries the view only if it has at most compile-max-table-edges
# edges: a bound of 0 makes it solve each step as `run` does, and a warning
# says why. The control (the default bound) carries the table and says
# nothing of the kind.
add_raw_repl_test(compile_verb-gen_view_above_table_edges_warns
	"d=$(mktemp -d) && printf '${CG_VIEW_SPEC}.\\n' > \"$d/s.tau\" && ${TAU_RUN} --compile-max-table-edges 0 gen \"$d/s.tau\" -o \"$d/out\" && grep -q program::run_spec \"$d/out/main.cpp\" && echo SOLVING; r=$?; rm -rf \"$d\"; exit $r"
	"compile-max-table-edges is 0, so the program follows `run`.*SOLVING"
	REQUIRES hostfs ltlsynt bv)
add_raw_repl_test(compile_verb-gen_view_within_table_edges_is_silent
	"d=$(mktemp -d) && printf '${CG_VIEW_SPEC}.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" && grep -q 'program::run_table(' \"$d/out/main.cpp\" && echo TABLE; r=$?; rm -rf \"$d\"; exit $r"
	"TABLE" FAIL_REGEX "compile-max-table-edges|follows `run`"
	REQUIRES hostfs ltlsynt bv)
add_raw_repl_test(compile_verb-gen_view_default_bounds
	"d=$(mktemp -d) && printf '${CG_VIEW_SPEC}.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" && ls \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
	"main.cpp" FAIL_REGEX "Error|Mealy view|does not decide|unsupported"
	REQUIRES hostfs ltlsynt bv)

# argument checks before any codegen
add_raw_repl_test(compile_verb-no_spec "${TAU_RUN} compile"
	"Usage: tau compile <spec.tau>" NO_FAIL_REGEX)
add_raw_repl_test(compile_verb-two_specs
	"d=$(mktemp -d) && printf 'G(o1[t] = 1).\\n' > \"$d/a.tau\" && printf 'G(o1[t] = 0).\\n' > \"$d/b.tau\" && ${TAU_RUN} compile \"$d/a.tau\" \"$d/b.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"tau compile: exactly one spec file is expected" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(compile_verb-empty_spec
	"d=$(mktemp -d) && : > \"$d/empty.tau\" && ${TAU_RUN} compile \"$d/empty.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"Spec file is empty: .*empty.tau" NO_FAIL_REGEX REQUIRES hostfs)
# `-` names stdin; an empty one is refused after the a.out/a.build defaults
# (with -o, after <out>.build) are chosen
add_raw_repl_test(compile_verb-stdin_empty "printf '' | ${TAU_RUN} compile -"
	"Spec file is empty: -" NO_FAIL_REGEX)
add_raw_repl_test(compile_verb-stdin_empty_with_output
	"printf '' | ${TAU_RUN} compile - -o prog"
	"Spec file is empty: -" NO_FAIL_REGEX)
# Standard input read from the file the build would replace: the program
# would overwrite its own spec, named by -o or by the a.out default. The
# refusal comes before any build. A descriptor has a file identity only on
# POSIX.
if(NOT EMSCRIPTEN AND NOT WIN32)
	add_raw_repl_test(compile_verb-stdin_is_output_refused
		"d=$(mktemp -d) && cd \"$d\" && printf 'G(o1[t] = 1).\\n' > myspec && cp myspec copy && ${TAU_RUN} compile - -o myspec < myspec 2>&1; echo \"exit=$?\"; cmp myspec copy && echo unchanged; cd / && rm -rf \"$d\""
		"the output path is the spec path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs)
	add_raw_repl_test(compile_verb-stdin_is_default_output_refused
		"d=$(mktemp -d) && cd \"$d\" && printf 'G(o1[t] = 1).\\n' > a.out && cp a.out copy && ${TAU_RUN} compile - < a.out 2>&1; echo \"exit=$?\"; cmp a.out copy && echo unchanged; cd / && rm -rf \"$d\""
		"the output path is the spec path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs)
endif()
# SDK resolution failures: none of these spawns a build
add_raw_repl_test(compile_verb-sdk_dir_env_missing
	"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && TAU_SDK_DIR=$d/no_sdk ${TAU_RUN} compile \"$d/s.tau\" -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
	"tau SDK not found at --sdk-dir / TAU_SDK_DIR: .*no_sdk" NO_FAIL_REGEX
	REQUIRES hostfs subprocess)
# the flag wins over the variable
add_raw_repl_test(compile_verb-sdk_dir_flag_wins
	"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && TAU_SDK_DIR=$d/env_sdk ${TAU_RUN} compile --sdk-dir \"$d/flag_sdk\" \"$d/s.tau\" -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
	"tau SDK not found at --sdk-dir / TAU_SDK_DIR: .*flag_sdk" NO_FAIL_REGEX
	REQUIRES hostfs subprocess)
# a platform with no SDK names the package to install
foreach(_case "debug-arm64|-linux-arm64" "debug-wasm-nothreads|-wasm32-emscripten"
		"debug-w64|-windows-x86_64-mingw" "debug-msvc|" "debug-msvc-arm64|"
		"debug-gcc|-gcc")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _platform)
	list(LENGTH _case _n)
	set(_suffix "")
	if(_n GREATER 1)
		list(GET _case 1 _suffix)
	endif()
	add_raw_repl_test(compile_verb-no_sdk_for_${_platform}
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && ${TAU_RUN} compile \"$d/s.tau\" --preset ${_platform} -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
		"no SDK for ${_platform}. install tau-sdk${_suffix} or build it with ./dev preset ${_platform}"
		NO_FAIL_REGEX REQUIRES hostfs subprocess)
endforeach()
# a configure that fails reports the end of compile.log; -G/--generator and
# -D reach the configure (an unknown generator always fails it)
if(EXISTS "${CMAKE_BINARY_DIR}/sdk/TauConfig.cmake")
	add_raw_repl_test(compile_verb-configure_failure_is_reported
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && ${TAU_RUN} compile \"$d/s.tau\" -G NoSuchGenerator -D FOO=1 -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
		"compile: the cmake build failed" NO_FAIL_REGEX REQUIRES hostfs subprocess)
	add_raw_repl_test(compile_verb-generator_long_option
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && ${TAU_RUN} compile \"$d/s.tau\" --generator NoSuchGenerator --define FOO=1 -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
		"compile: the cmake build failed" NO_FAIL_REGEX REQUIRES hostfs subprocess)
	# with --preset and TAU_SDK_DIR, the SDK of the environment drives a
	# cross configure, which the unknown generator fails the same way
	add_raw_repl_test(compile_verb-preset_with_sdk_dir_env
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && TAU_SDK_DIR=\"${CMAKE_BINARY_DIR}/sdk\" ${TAU_RUN} compile \"$d/s.tau\" --preset debug-arm64 -G NoSuchGenerator -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
		"compile: the cmake build failed" NO_FAIL_REGEX REQUIRES hostfs subprocess)
endif()

# `tau gen --aiger` writes the verified circuit, its streams by name
add_raw_repl_test(compile_verb-aiger_arbiter
	"d=$(mktemp -d) && printf '((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)))\\n' > \"$d/arb.tau\" && ${TAU_RUN} gen --aiger \"$d/arb.tau\" && cat \"$d/arb.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"aag [0-9]+ 2 [0-9]+ 1 [0-9]+\n.*i[01] i1\n.*o0 o1" REQUIRES hostfs ltlsynt)
add_raw_repl_test(compile_verb-aiger_history_latch
	"d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/copy.tau\" && ${TAU_RUN} gen --aiger \"$d/copy.tau\" && cat \"$d/copy.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"aag [0-9]+ 1 [0-9]+ 1 [0-9]+\n" REQUIRES hostfs ltlsynt)
add_raw_repl_test(compile_verb-aiger_refuses_wide_streams
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[2] = { 2 }:bv[2])\\n' > \"$d/w.tau\" && ${TAU_RUN} gen --aiger \"$d/w.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"takes bv\\[1\\] streams only" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(compile_verb-aiger_refuses_update_stream
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = u[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"does not take the update stream u" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(compile_verb-aiger_refuses_a_constant
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t]:bv[1] & <:c>:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"takes atoms over bits only" NO_FAIL_REGEX REQUIRES hostfs ltlsynt)
# -o names the circuit, and a spec from stdin writes a.aag
add_raw_repl_test(compile_verb-aiger_output_path
	"d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" -o \"$d/c.aag\" && head -1 \"$d/c.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 1 [0-9]+ 1 [0-9]+\n" REQUIRES hostfs ltlsynt)
add_raw_repl_test(compile_verb-aiger_stdin
	"d=$(mktemp -d) && cd \"$d\" && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' | ${TAU_RUN} gen --aiger - && head -1 a.aag; r=$?; cd / && rm -rf \"$d\"; exit $r"
	"generated: a.aag.*\naag [0-9]+ 1 [0-9]+ 1 [0-9]+\n" REQUIRES hostfs ltlsynt)
# Every source survives, including a later input that is the first
# circuit's default output. These refusals need no synthesis.
add_raw_repl_test(compile_verb-aiger_output_is_spec_refused
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && cp \"$d/s.tau\" \"$d/copy\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" -o \"$d/./s.tau\" 2>&1; echo \"exit=$?\"; cmp \"$d/s.tau\" \"$d/copy\" && echo unchanged; rm -rf \"$d\""
	"the output path is the spec path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs bv)
add_raw_repl_test(compile_verb-aiger_output_is_later_input
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && cp \"$d/s.tau\" \"$d/s.aag\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" \"$d/s.aag\" 2>&1; echo \"exit=$?\"; cmp \"$d/s.tau\" \"$d/s.aag\" && echo unchanged; rm -rf \"$d\""
	"the output path is the spec path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs bv)
add_raw_repl_test(compile_verb-aiger_outputs_collide
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && cp \"$d/s.tau\" \"$d/s\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" \"$d/s\" 2>&1; echo \"exit=$?\"; test ! -e \"$d/s.aag\" && echo unchanged; rm -rf \"$d\""
	"two circuits have the same output path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs bv)
# Two specs whose program directories are one directory: the second build
# would overwrite the first. Refused before either is generated.
add_raw_repl_test(compile_verb-machine_outputs_collide
	"d=$(mktemp -d) && printf 'o1[t]:sbf = i1[t]:sbf.\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --machine \"$d/s.tau\" \"$d/./s.tau\" 2>&1; echo \"exit=$?\"; test ! -e \"$d/s.tau.build\" && echo unchanged; rm -rf \"$d\""
	"two programs have the same output path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs)
# Standard input read from the default output file: the circuit would
# overwrite its own source. A descriptor has a file identity only on POSIX.
if(NOT EMSCRIPTEN AND NOT WIN32)
	add_raw_repl_test(compile_verb-aiger_stdin_is_output_refused
		"d=$(mktemp -d) && cd \"$d\" && printf 'G(o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > a.aag && cp a.aag copy && ${TAU_RUN} gen --aiger - < a.aag 2>&1; echo \"exit=$?\"; cmp a.aag copy && echo unchanged; cd / && rm -rf \"$d\""
		"the output path is the spec path.*exit=1\nunchanged" NO_FAIL_REGEX REQUIRES hostfs bv)
endif()
# a call that no definition applies to is the error sat gives (it said that
# the LTL skeleton has no proposition for it)
add_raw_repl_test(compile_verb-aiger_refuses_undefined_predicate
	"d=$(mktemp -d) && printf 'G (i1[t]:bv[1] = 1 -> F q(o1[t]:bv[1])).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"unresolved function or predicate symbol: no definition applies to it \\(value=q\\("
	FAIL_REGEX "skeleton|aag " REQUIRES hostfs)
# An output option given an empty path is refused, not read as "not given":
# nothing goes to the default destination under the name of a path the
# caller meant to give. Leaving the option out keeps the default.
add_raw_repl_test(compile_verb-gen_empty_output_dir_refused
	"d=$(mktemp -d) && cd $d && printf 'G(o1[t]:bv[1] = 0).\\n' | ${TAU_RUN} gen - --output-dir= 2>&1; echo \"exit=$?\"; ls; cd / && rm -rf $d"
	"exit=1" FAIL_REGEX "a\\.build" REQUIRES hostfs)
add_raw_repl_test(compile_verb-gen_empty_short_output_refused
	"d=$(mktemp -d) && cd $d && printf 'G(o1[t]:bv[1] = 0).\\n' | ${TAU_RUN} gen - -o '' 2>&1; echo \"exit=$?\"; ls; cd / && rm -rf $d"
	"exit=1" FAIL_REGEX "a\\.build" REQUIRES hostfs)
add_raw_repl_test(compile_verb-compile_empty_output_refused
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = 0).\\n' > $d/s.tau && cd $d && ${TAU_RUN} compile s.tau -o '' 2>&1; echo \"exit=$?\"; ls; cd / && rm -rf $d"
	"exit=1" FAIL_REGEX "s\\.tau\\.build" REQUIRES hostfs)
add_raw_repl_test(compile_verb-gen_default_output_dir_kept
	"d=$(mktemp -d) && cd $d && printf 'G(o1[t]:bv[1] = 0).\\n' | ${TAU_RUN} gen - 2>&1; echo \"exit=$?\"; ls; cd / && rm -rf $d"
	"exit=0\na\\.build" NO_FAIL_REGEX REQUIRES hostfs)
add_raw_repl_test(compile_verb-aiger_refuses_unrealizable
	"d=$(mktemp -d) && printf '(G(o1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0))\\n' > \"$d/u.tau\" && ${TAU_RUN} gen --aiger \"$d/u.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"unrealizable: there is no circuit" NO_FAIL_REGEX REQUIRES hostfs ltlsynt)

# `--machine`: the program plays the machine of the strategy over the bits
# as a table and runs with no ltlsynt reachable. A delay keeps its history
# in the machine's state,
add_compile_machine_test(compile_verb-machine_delay
	"G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])"
	INPUT "1|0|1|1|0" EXPECT "o1[1] := 1|o1[2] := 0|o1[3] := 1|o1[4] := 1")
# an arbiter grants the request it sees,
add_compile_machine_test(compile_verb-machine_arbiter
	"((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)))"
	INPUT "1|0|0|1|1|0" EXPECT "o1[0] := 1|o1[1] := 0|o1[2] := 1")
# and a liveness goal is met beside a safety part.
add_compile_machine_test(compile_verb-machine_liveness
	"G(F(o1[t]:bv[1] = 1)) && G([t > 0] -> (o1[t]:bv[1] = 1 -> o1[t-1]:bv[1] = 0)) && G(o2[t]:bv[1] = i1[t]:bv[1])"
	INPUT "0|1|0|1|0|1" EXPECT "o2[0] := 0|o2[1] := 1|o2[4] := 0|o2[5] := 1"
	EXPECT_REGEX "o1\\[[0-5]\\] := 1")
# The same for a clause that keeps its later start: the machine's verdict is
# checked against `realizable` on the spec as written, so the table is
# written, with the self-check on, instead of a fallback to solving.
add_raw_repl_test(compile_verb-gen_machine_of_a_clause_that_keeps_its_later_start
	"d=$(mktemp -d) && printf 'G(o1[t+1]:bv[1] = 1)\\n' > \"$d/s.tau\" && ${TAU_RUN} --ltl-self-check-steps 8 gen --machine \"$d/s.tau\" -o \"$d/out\" && grep -q 'program::run_table(' \"$d/out/main.cpp\" && ! grep -q program::run_spec \"$d/out/main.cpp\" && echo TABLE; r=$?; rm -rf \"$d\"; exit $r"
	"\nTABLE\n" FAIL_REGEX "contradicts itself|reserved internal prefix"
	REQUIRES hostfs bv ltlsynt)

# The least integer above each input needs a choice at each step.
add_raw_repl_test(compile_verb-gen_explains_a_strategy_without_one_machine
	"d=$(mktemp -d) && printf '(always o1[t]:bv[1] = i1[t]:bv[1]) && (always o2[t]:qlt > i2[t]:qlt) && (sometimes (o1[t]:bv[1] = 1 && o2[t]:qlt > {4}:qlt || o3[t]:bv[1] = 1)).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" && grep -q program::run_spec \"$d/out/main.cpp\" && echo SOLVING; r=$?; rm -rf \"$d\"; exit $r"
	"has no table the program can carry.*no single Mealy machine.*SOLVING"
	REQUIRES hostfs bv qlt ltlsynt)

# A machine whose atom holds a constant its algebra has no text for (a set of
# half-spaces) has no table: gen writes the program that solves each
# step, with a warning that says why. (Two atoms of one stream: the data
# game plays it, not an ltlsynt strategy over an exact abstraction.)
add_raw_repl_test(compile_verb-gen_table_with_an_unwritable_constant_follows_run
	"d=$(mktemp -d) && printf '(sometimes o1[t]:hsb = { x[0] < 0 }:hsb) && (sometimes o1[t]:hsb = { x[1] < 0 }:hsb).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" && grep -q program::run_spec \"$d/out/main.cpp\" && echo SOLVING; r=$?; rm -rf \"$d\"; exit $r"
	"has no table the program can carry.*a table holds no constant of this type .type name=:hsb.*SOLVING"
	REQUIRES hostfs hsb ltlsynt)

# `tau gen --machine` writes the table main, not the solving one,
add_raw_repl_test(compile_verb-machine_gen_table
	"d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --machine \"$d/s.tau\" -o \"$d/out\" && grep -q 'program::run_table(' \"$d/out/main.cpp\" && ! grep -q program::run_spec \"$d/out/main.cpp\" && echo TABLE; r=$?; rm -rf \"$d\"; exit $r"
	"TABLE" REQUIRES hostfs bv ltlsynt)
# a spec outside the bit fragment follows `run`, with the reason: `run` has one value to
# choose at each step, so the program carries the machine that plays it,
add_raw_repl_test(compile_verb-machine_falls_back
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[2] = i1[t]:bv[2])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --machine \"$d/s.tau\" -o \"$d/out\" && grep -q 'program::run_table(' \"$d/out/main.cpp\" && echo AS_RUN; r=$?; rm -rf \"$d\"; exit $r"
	"has no bit machine to play.*takes bv\\[1\\] streams only.*AS_RUN"
	REQUIRES hostfs bv ltlsynt)
# a machine above compile-max-table-edges also follows `run`,
add_raw_repl_test(compile_verb-machine_above_table_edges
	"d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --machine \"$d/s.tau\" -o \"$d/out\" && grep -q program::run_spec \"$d/out/main.cpp\" && echo SOLVING; r=$?; rm -rf \"$d\"; exit $r"
	"more edges than compile-max-table-edges \\(value=[0-9]+\\).*SOLVING"
	ENV TAU_COMPILE_MAX_TABLE_EDGES=1 REQUIRES hostfs bv ltlsynt)
# and an unrealizable spec gets no program.
add_raw_repl_test(compile_verb-machine_unrealizable
	"d=$(mktemp -d) && printf '(G(o1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 0))\\n' > \"$d/u.tau\" && ${TAU_RUN} gen --machine \"$d/u.tau\" -o \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
	"spec is UNREALIZABLE" NO_FAIL_REGEX REQUIRES hostfs bv ltlsynt)
# Each machine program above also has its trace checked against the spec; on
# seeded random inputs too,
add_compile_machine_test(compile_verb-machine_delay_random
	"G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])" STEPS 16 SEED 7)
add_compile_machine_test(compile_verb-machine_arbiter_random
	"((G !(i1[t]:bv[1] = 1 && i2[t]:bv[1] = 1))) -> ((G (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1)) && (G (i2[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)))"
	STEPS 16 SEED 11)
add_compile_machine_test(compile_verb-machine_liveness_random
	"G(F(o1[t]:bv[1] = 1)) && G([t > 0] -> (o1[t]:bv[1] = 1 -> o1[t-1]:bv[1] = 0)) && G(o2[t]:bv[1] = i1[t]:bv[1])"
	STEPS 16 SEED 13)
# a check that rests on `sat` of the spec and the trace: one wrong output
# makes it F.
add_repl_test(compile_verb-machine_trace_check_detects_a_violation
	"sat G([t > 0] -> o1[t]:bv[1] = oi1[t-1]:bv[1]) && oi1[0]:bv[1] = 1 && o1[1]:bv[1] = 0"
	": F" REQUIRES ltlsynt bv)

# A fixed position: an output's is the machine's to set, the clause beside
# it guarded from its lookback on (every statement starts at step 0),
add_compile_machine_test(compile_verb-machine_fixed_output
	"o1[0]:bv[1] = 1 && G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])"
	INPUT "0|1|1|0" EXPECT "o1[0] := 1|o1[1] := 0|o1[2] := 1|o1[3] := 1")
# an input's at step 0 is a copy the machine keeps,
add_compile_machine_test(compile_verb-machine_fixed_input
	"G(o1[t]:bv[1] = i1[0]:bv[1])"
	INPUT "1|0|0|1" EXPECT "o1[0] := 1|o1[1] := 1|o1[2] := 1|o1[3] := 1")
# a conjunct of fixed positions alone reads them at its own step,
add_compile_machine_test(compile_verb-machine_fixed_conjunct
	"o1[2]:bv[1] = i1[1]:bv[1]" INPUT "0|1|0" EXPECT "o1[2] := 1")
# and under a temporal operator an input's after step 0 is read when the
# run reaches it: a held copy (compared with step t) or a latch keeps it
add_raw_repl_test(compile_verb-aiger_later_fixed_input
	"d=$(mktemp -d) && printf 'F(o1[t]:bv[1] = i1[1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"generated: .*s\\.aag" REQUIRES hostfs bv ltlsynt)
add_compile_machine_test(compile_verb-machine_later_fixed_input_held
	"G(F(o1[t]:bv[1] = i1[1]:bv[1])) && G(o2[t]:bv[1] = o1[t]:bv[1])"
	INPUT "1|0|1|1|1|1")
add_compile_machine_test(compile_verb-machine_later_fixed_input_latched
	"G(F(o1[t]:bv[1] = 1 && i1[1]:bv[1] = 1) || G(o2[t]:bv[1] = 1))"
	INPUT "1|0|1|1|1|1" EXPECT "o2[0] := 1")
add_compile_machine_test(compile_verb-machine_later_fixed_input_under_since
	"G((o1[t]:bv[1] = 1) S (i1[1]:bv[1] = 1 || o2[t]:bv[1] = 1))"
	INPUT "0|1|0|0|0|0")
# A refused specification gives the reason tau::get found, and no line about
# an internal tree after it.
add_raw_repl_test(compile_verb-aiger_refusal_names_no_internal_tree
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = 1 && o1[t]:sbf = 0)\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" 2>&1; echo \"exit=$?\"; rm -rf \"$d\""
	"Incompatible type information in o1[^~]*exit=1"
	FAIL_REGEX "tau tree" REQUIRES hostfs bv)
add_raw_repl_test(compile_verb-aiger_unscoped_refusal_names_no_internal_tree
	"d=$(mktemp -d) && printf '(o1[t]:bv[1] = 1) || (F (o2[t]:bv[1] = 1))\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" 2>&1; echo \"exit=$?\"; rm -rf \"$d\""
	"value=o1\\[t\\][^~]*exit=1"
	FAIL_REGEX "tau tree" REQUIRES hostfs bv)

# The machine of a spec with once or historically.
add_compile_machine_test(compile_verb-machine_once
	"G(o1[t]:bv[1] = 1 <-> once i1[t]:bv[1] = 1)"
	INPUT "0|1|0|0" EXPECT "o1[0] := 0|o1[1] := 1|o1[2] := 1|o1[3] := 1")
add_compile_machine_test(compile_verb-machine_historically
	"G(o1[t]:bv[1] = 1 <-> historically i1[t]:bv[1] = 1)"
	INPUT "1|0|1" EXPECT "o1[0] := 1|o1[1] := 0|o1[2] := 0")

# A spec named <output>.tau-build is the temporary its build writes and first
# removes: the compile is refused and the spec kept. It was deleted.
add_raw_repl_test(compile_verb-spec_named_like_the_temporary_is_kept
	"d=$(mktemp -d) && printf 'G(o1[t] = 1).\\n' > \"$d/c.tau-build\" && ${TAU_RUN} compile \"$d/c.tau-build\"; r=$?; cat \"$d/c.tau-build\"; rm -rf \"$d\"; exit $r"
	"the build writes the spec path[^~]*o1\\[t\\] = 1" NO_FAIL_REGEX REQUIRES hostfs)
# The same spec reached through a linked directory: alias -> real, the spec
# real/c.tau-build, the output alias/c. Compared as written, the paths
# differed, and the spec was deleted.
add_raw_repl_test(compile_verb-spec_through_a_linked_directory_is_kept
	"d=$(mktemp -d) && mkdir \"$d/real\" && ln -s real \"$d/alias\" && printf 'G(o1[t] = 1).\\n' > \"$d/real/c.tau-build\" && ${TAU_RUN} compile \"$d/real/c.tau-build\" -o \"$d/alias/c\"; r=$?; cat \"$d/real/c.tau-build\"; rm -rf \"$d\"; exit $r"
	"the build writes the spec path[^~]*o1\\[t\\] = 1" NO_FAIL_REGEX REQUIRES hostfs)
# A native build writes no <output>.js: a spec update.js compiles to update.
# The guard refused it. (With no SDK at --sdk-dir the build then stops.)
add_raw_repl_test(compile_verb-native_build_of_a_js_named_spec_is_not_refused
	"d=$(mktemp -d) && printf 'G(o1[t] = 1).\\n' > \"$d/update.js\" && ${TAU_RUN} compile \"$d/update.js\" -o \"$d/update\" --sdk-dir \"$d/no-sdk\"; r=$?; cat \"$d/update.js\"; rm -rf \"$d\"; echo exit=$r"
	"o1\\[t\\] = 1" FAIL_REGEX "the build writes the spec path|the output path is the spec path" REQUIRES hostfs)

# A -D value holding a semicolon reaches the configure whole.
if(EXISTS "${CMAKE_BINARY_DIR}/sdk/TauConfig.cmake")
	add_raw_repl_test(compile_verb-define_keeps_semicolon
		"d=$(mktemp -d) && cp ${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau \"$d/s.tau\" && ${TAU_RUN} compile \"$d/s.tau\" -o \"$d/p\" -D \"TAU_COMPILE_PROBE=/a$(printf '\\073')/b\" > /dev/null 2>&1; grep -h TAU_COMPILE_PROBE \"$d\"/s.tau.build/build/*/CMakeCache.txt; rm -rf \"$d\""
		"TAU_COMPILE_PROBE:[A-Z]*=/a./b\n" NO_FAIL_REGEX REQUIRES hostfs subprocess bv)
	# It configures and builds the program as add_compile_test's cases do,
	# so it takes their limit and their share of ctest's slots.
	if(TEST "test_repl-compile_verb-define_keeps_semicolon")
		set_tests_properties("test_repl-compile_verb-define_keeps_semicolon"
			PROPERTIES TIMEOUT 900)
		tau_test_mark_compile("test_repl-compile_verb-define_keeps_semicolon")
	endif()
endif()
