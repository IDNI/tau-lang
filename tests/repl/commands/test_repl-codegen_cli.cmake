# Tests `tau compile <spec.tau>`. A successful compile exits 0. Every compile
# failure exits 1. The report names the reason (UNREALIZABLE, a missing
# backend, and so on).

include(add_repl_test)

# The case logic is a CMake script, so the case needs no bash, no mktemp and
# no trap.
set(TAU_CODEGEN_CLI_CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_codegen_cli.cmake")

# `tau compile` takes a spec from a file or from stdin. Each case hands its
# formula to the script, which writes a scratch file and passes that path. The
# backend-failure case hides ltlsynt with an empty PATH and TAU_SPOT_BIN.

# add_codegen_cli_test(<name> <spec_text> <scratch_stem> <pass_regex>
#     [FAIL_REGEX <re>] [NO_FAIL_REGEX] [NO_LTLSYNT <dir>] [STUB_PATH <dir>]
#     [ENV <name=value>...] [TAU_FLAGS <flags>] [PROGRAM_STDIN <text>]
#     [TIMEOUT <sec>] [COMPILES])
#
# `tau compile` writes its spec to a host path and spawns a host compiler
# (src/tau_compile.tmpl.h), so a wasm node host cannot run these even with the
# NODEFS filesystem. NO_LTLSYNT points PATH and TAU_SPOT_BIN at an empty folder.
# STUB_PATH makes a stub folder the spot-bin folder. TAU_FLAGS goes before the
# verb, so a budget option reaches the synthesis. PROGRAM_STDIN feeds the built program.
function(add_codegen_cli_test test_name spec_text scratch_stem pass_regex)
	cmake_parse_arguments(PARSE_ARGV 4 _tau "NO_FAIL_REGEX;COMPILES"
		"NO_LTLSYNT;STUB_PATH;TAU_FLAGS;PROGRAM_STDIN;TIMEOUT"
		"FAIL_REGEX;REQUIRES;ENV")
	# `tau compile` exits 0 only after it built the artifact with the host
	# compiler, so a case that expects EXIT=0 carries the compile weight.
	if("${pass_regex}" MATCHES "EXIT=0" AND NOT _tau_COMPILES)
		message(FATAL_ERROR "${test_name}: a case that expects EXIT=0 "
			"builds an artifact and passes COMPILES")
	endif()
	list(APPEND _tau_REQUIRES subprocess)
	tau_repl_gate_case("${test_name}" spec_text)
	set(_args "-DTAU=${TAU_LAUNCHER}" "-DSPEC_TEXT=${spec_text}"
		"-DEXE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX}")
	if(_tau_NO_LTLSYNT)
		list(APPEND _args "-DNO_LTLSYNT=${_tau_NO_LTLSYNT}")
	endif()
	if(_tau_STUB_PATH)
		list(APPEND _args "-DSTUB_PATH=${_tau_STUB_PATH}")
	endif()
	if(_tau_ENV)
		list(APPEND _args "-DENV_EXTRA=${_tau_ENV}")
	endif()
	if(_tau_TAU_FLAGS)
		list(APPEND _args "-DTAU_FLAGS=${_tau_TAU_FLAGS}")
	endif()
	if(_tau_PROGRAM_STDIN)
		list(APPEND _args "-DPROGRAM_STDIN=${_tau_PROGRAM_STDIN}")
	endif()
	list(APPEND _args "-DTMP=${CMAKE_BINARY_DIR}/${scratch_stem}")
	add_test(NAME "${test_name}"
		COMMAND ${TAU_REPL_EXEC} ${CMAKE_COMMAND} ${_args}
			-P "${TAU_CODEGEN_CLI_CHECKER}")
	tau_repl_check_case("${test_name}" "${pass_regex}")
	if(_tau_COMPILES)
		tau_test_mark_compile("${test_name}")
	endif()
endfunction()

add_codegen_cli_test(test_codegen_cli-always_one_emits "always o1[t] = 1"
	"test_codegen_cli-always_one.scratch"
	"compiled:.*EXIT=0" FAIL_REGEX "EXIT=1"
	TIMEOUT 900 COMPILES)

add_codegen_cli_test(test_codegen_cli-unrealizable_exits_1
	"always (o1[t] = 1 && o1[t] = 0)"
	"test_codegen_cli-unrealizable.scratch"
	"compile: spec is UNREALIZABLE.*EXIT=1" NO_FAIL_REGEX)

# The message follows the three-valued verdict. A spec with no strategy that
# `realizable` decides F keeps UNREALIZABLE...
add_codegen_cli_test(test_codegen_cli-unrealizable_full_ltl
	"G (o1[t] = 0) && F (o1[t] = 1)"
	"test_codegen_cli-unrealizable_full_ltl.scratch"
	"compile: spec is UNREALIZABLE.*EXIT=1" FAIL_REGEX "UNKNOWN")

# ...and one the time limit stops answers that limit, never UNREALIZABLE.
# The stub answers UNREALIZABLE for the abstraction and outlasts the 1 s
# time limit on the data game (tests/repl/stubs/slow_game/ltlsynt.cpp); the
# input atom reads two steps, so no other check decides the spec.
# The output folder holds the stub alone, with no folder per configuration.
set(TAU_SLOW_GAME_STUB_DIR "${CMAKE_BINARY_DIR}/stubs/slow_game")
if(NOT EMSCRIPTEN)
	add_executable(tau_stub_slow_game_ltlsynt
		"${CMAKE_CURRENT_LIST_DIR}/../stubs/slow_game/ltlsynt.cpp")
	set_target_properties(tau_stub_slow_game_ltlsynt PROPERTIES
		OUTPUT_NAME ltlsynt
		RUNTIME_OUTPUT_DIRECTORY "${TAU_SLOW_GAME_STUB_DIR}$<0:>")
	# PATH of the case holds no MinGW runtime DLL
	if(MINGW)
		target_link_options(tau_stub_slow_game_ltlsynt PRIVATE -static)
	endif()
endif()
add_codegen_cli_test(test_codegen_cli-time_limit_is_not_unrealizable
	"F (o1[t] = 1 && F (i1[t+1] != i1[t]))"
	"test_codegen_cli-time_limit_is_not_unrealizable.scratch"
	"time limit reached.*EXIT=1"
	FAIL_REGEX "UNREALIZABLE|UNKNOWN"
	ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_TIME_LIMIT=1"
	STUB_PATH "${TAU_SLOW_GAME_STUB_DIR}")

# The same limit given as the option: the verb reads the global options
# (without them the stubbed game call waits out its 60 s).
add_codegen_cli_test(test_codegen_cli-compile_reads_the_time_limit_option
	"F (o1[t] = 1 && F (i1[t+1] != i1[t]))"
	"test_codegen_cli-compile_reads_the_time_limit_option.scratch"
	"time limit reached.*EXIT=1"
	FAIL_REGEX "UNKNOWN"
	TAU_FLAGS "--time-limit 1"
	STUB_PATH "${TAU_SLOW_GAME_STUB_DIR}"
	TIMEOUT 30
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# With no synthesis backend the verb must fail. It must not claim
# UNREALIZABLE, which the solver returns only for a decided spec. An empty
# PATH and TAU_SPOT_BIN hide ltlsynt on POSIX and on Windows without a stub.
add_codegen_cli_test(test_codegen_cli-backend_failure_exits_1 "F (o1[t] = 1)"
	"test_codegen_cli-backend_failure.scratch"
	"configuration error: ltlsynt is neither in spot-bin.*EXIT=1"
	FAIL_REGEX "UNREALIZABLE|UNKNOWN|terminate called"
	NO_LTLSYNT "${CMAKE_BINARY_DIR}/test_codegen_cli-backend_failure.no-ltlsynt"
	ENV TAU_LTL_FIXPOINT_ROUTE=off)

# only the data game decides this spec: the program plays the Mealy view of
# that game's strategy, as `run` does
add_codegen_cli_test(test_codegen_cli-data_game_only_emits
	"(sometimes (o2[t+1]:bv[1] = i2[t]:bv[1])) && (sometimes ((i1[t]:bv[1] = i1[t+1]:bv[1] || i1[t]:bv[1] = 1)))"
	"test_codegen_cli-data_game_only_emits.scratch"
	"EXIT=0.*o2\\[1\\] := 0"
	FAIL_REGEX "only through|UNREALIZABLE|EXIT=1"
	PROGRAM_STDIN "1\\n0\\n0\\n1\\n1\\n0\\n0\\n1\\n"
	TIMEOUT 900 COMPILES)

# a fixed step under a temporal operator is latched: the program sets o3
# from step 3 on to the value i1 took at step 3
# The program asks for i1 at step 3 alone, the only step that is read.
add_codegen_cli_test(test_codegen_cli-positional_atom_latched
	"G([t >= 3] -> (o3[t]:bv[2] = {1} <-> i1[3]:bv[2] = {2})) && F(o2[t]:bv[2] = {2})"
	"test_codegen_cli-positional_atom_latched.scratch"
	"EXIT=0.*o3\\[3\\] := \\{ 1 \\}.*o3\\[4\\] := \\{ 1 \\}"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|EXIT=1"
	PROGRAM_STDIN "2\\n\\n\\n"
	REQUIRES ltlsynt TIMEOUT 900 COMPILES)

# a comparison of a fixed step with step t reads a hidden held copy: the
# program repeats i1[1] and keeps the copy to itself. The copy is read a
# step back, so the program asks for i1[1] right after step 0, as `run` does.
# G F leaves the program free to choose the steps it meets i1[1] at: it
# plays 3 at some step from 2 on (steps 2 and 4 now), not at a fixed one,
# as ltl_decisions-fixed_and_relative_comparison_run reads `run`.
add_codegen_cli_test(test_codegen_cli-fixed_and_relative_comparison_held
	"G(F(o3[t]:bv[2] = i1[1]:bv[2])) && G(o2[t]:bv[2] = o3[t]:bv[2])"
	"test_codegen_cli-fixed_and_relative_comparison_held.scratch"
	"EXIT=0.*o3\\[[2-4]\\] := 3"
	FAIL_REGEX "o__ltl|UNKNOWN|UNREALIZABLE|EXIT=1"
	PROGRAM_STDIN "3\\n\\n\\n\\n"
	REQUIRES ltlsynt TIMEOUT 900 COMPILES)

# an edge solves a witness atom jointly with the templates of its
# variable: the program needs that atom too, and used to stop at start
# (map::at)
add_codegen_cli_test(test_codegen_cli-template_witness_atom_emitted
	"(always (o2[0]:bv[1] = 0 && ([t > 0] -> o2[t]:bv[1] = o1[t-1]:bv[1]))) && (sometimes !(!(o1[t]:bv[1] = 1)))"
	"test_codegen_cli-template_witness_atom_emitted.scratch"
	"EXIT=0.*o2\\[0\\] := 0"
	FAIL_REGEX "map::at|terminate called|EXIT=1"
	PROGRAM_STDIN "\\n\\n\\n"
	TIMEOUT 900 COMPILES)

# signed streams in a program that is built and run: it reads and prints signed
# numbers, and takes the least one by the signed order. Read unsigned, -3 is
# 253, and the program would print 5 at step 0.
add_codegen_cli_test(test_codegen_cli-signed_streams
	"always o1[t]:int[8] = min(i1[t]:int[8], {-3}:int[8])"
	"test_codegen_cli-signed_streams.scratch"
	"EXIT=0.*o1\\[0\\] := -3[^0-9].*o1\\[1\\] := -7[^0-9]"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|EXIT=1"
	PROGRAM_STDIN "5\\n-7\\n"
	TIMEOUT 900 COMPILES)

# floating-point streams, rounded as the directive of the specification says:
# to nearest, the second quotient would print -0.33333334.
add_codegen_cli_test(test_codegen_cli-float_streams
	"rounding up. always o1[t]:f32 = i1[t]:f32 / {3.0}:f32"
	"test_codegen_cli-float_streams.scratch"
	"EXIT=0.*o1\\[0\\] := 0[.]33333334[^0-9].*o1\\[1\\] := -0[.]3333333[^0-9]"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|EXIT=1"
	PROGRAM_STDIN "1\\n-1\\n"
	TIMEOUT 900 COMPILES)

# How an ltlsynt fails, with the compiled stub of the cases above
# (tests/repl/stubs/slow_game/ltlsynt.cpp, TAU_TEST_SPOT_OUTCOME), so the
# cases run on every host, Windows included, where the shell stubs of the
# unit tests do not: an untrusted ltlsynt is a configuration error, one that
# answers nothing tau reads an internal error, and none gives a verdict. A
# tau.exe under wine starts no stub (subprocess).
if(TARGET tau_stub_slow_game_ltlsynt)
	set(_spot_outcome_cmd "realizable G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1))")
	set(_spot_outcome_fail "UNKNOWN|%[0-9]+: [TF]")
	add_repl_test(spot_outcome-wrong_probe "${_spot_outcome_cmd}"
		"configuration error: tau does not run the ltlsynt at .*answers UNREALIZABLE for .*patch 0001"
		FAIL_REGEX "${_spot_outcome_fail}"
		ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_TEST_SPOT_OUTCOME=wrong_probe" "TAU_SPOT_BIN=${TAU_SLOW_GAME_STUB_DIR}"
		REQUIRES subprocess bv)
	add_repl_test(spot_outcome-quiet_exit "${_spot_outcome_cmd}"
		"internal error: ltlsynt exited without a verdict"
		FAIL_REGEX "${_spot_outcome_fail}|configuration error"
		ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_TEST_SPOT_OUTCOME=quiet_exit" "TAU_SPOT_BIN=${TAU_SLOW_GAME_STUB_DIR}"
		REQUIRES subprocess bv)
	add_repl_test(spot_outcome-garbled "${_spot_outcome_cmd}"
		"internal error: the strategy ltlsynt printed is not one tau reads"
		FAIL_REGEX "${_spot_outcome_fail}|configuration error"
		ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_TEST_SPOT_OUTCOME=garbled" "TAU_SPOT_BIN=${TAU_SLOW_GAME_STUB_DIR}"
		REQUIRES subprocess bv)
	add_repl_test(spot_outcome-all_give_up "${_spot_outcome_cmd}"
		"ltlsynt cannot decide this formula: every construction asked \\(lar, its default; --algo=acd; --algo=ps; --algo=ds\\) needs more acceptance sets than its Spot allows .*--enable-max-accsets=128"
		FAIL_REGEX "${_spot_outcome_fail}|configuration error|internal error"
		ENV TAU_LTL_FIXPOINT_ROUTE=off "TAU_TEST_SPOT_OUTCOME=all_give_up" "TAU_SPOT_BIN=${TAU_SLOW_GAME_STUB_DIR}"
		REQUIRES subprocess bv)
endif()
