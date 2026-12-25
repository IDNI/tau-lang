#
# `tau gen <spec.tau>... [-o <dir>]` cases: the codegen half of `tau compile`
# emits the artifact and stops before any build. Each case is a CMake script,
# so it needs no shell.
#
include(tau_repl_pack)

set(TAU_GEN_VERB_CHECKER "${CMAKE_CURRENT_LIST_DIR}/../check_gen_verb.cmake")

# add_gen_test(<name> CASE <case> SPEC <spec> [SPEC2 <spec2>]
#     [REQUIRES ltlsynt|hostfs|<ba-id> ...])
function(add_gen_test test_name)
	cmake_parse_arguments(PARSE_ARGV 1 _tau "" "CASE;SPEC;SPEC2" REQUIRES)
	set(_test "test_repl-gen_verb-${test_name}")
	# `tau gen` reads a host spec file and writes beside it, which a wasm
	# node host cannot do. It starts no compiler, so wine runs it.
	if(EMSCRIPTEN)
		list(APPEND _tau_REQUIRES subprocess)
	endif()
	file(READ "${_tau_SPEC}" _spec_src)
	if(_tau_SPEC2)
		file(READ "${_tau_SPEC2}" _spec2_src)
		string(APPEND _spec_src "${_spec2_src}")
	endif()
	tau_repl_gate_case("${_test}" _spec_src)
	set(_args "-DTAU=${TAU_LAUNCHER}" "-DSPEC=${_tau_SPEC}" "-DCASE=${_tau_CASE}"
		"-DTMP=${CMAKE_BINARY_DIR}/${_test}.scratch")
	if(_tau_SPEC2)
		list(APPEND _args "-DSPEC2=${_tau_SPEC2}")
	endif()
	add_test(NAME "${_test}"
		COMMAND ${TAU_REPL_EXEC} ${CMAKE_COMMAND} ${_args}
			-P "${TAU_GEN_VERB_CHECKER}")
	set_tests_properties("${_test}" PROPERTIES TIMEOUT 300)
	tau_test_mark_compile("${_test}")
	tau_repl_disable_skipped("${_test}")
endfunction()

add_gen_test(one_spec CASE one
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

add_gen_test(two_specs CASE two
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	SPEC2 "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_dot.tau"
	REQUIRES hostfs)

# -o names one directory, so it cannot serve two specs.
add_gen_test(output_with_two_specs CASE two_with_output
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	SPEC2 "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo_dot.tau"
	REQUIRES hostfs)

# The artifact resolves the SDK by package name, never by a baked path.
add_gen_test(cmake_names_tau_package CASE cmake_names
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

# `tau gen -` reads the spec from stdin and writes a.build/.
add_gen_test(stdin_default_dir CASE stdin
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

# '-' names stdin, which can be drained once; a second '-' is an error.
add_gen_test(stdin_twice_is_error CASE stdin_twice
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

# -o refuses a non-empty directory that is not an artifact, and accepts one
# that carries the marker a previous `tau gen` wrote.
add_gen_test(refuse_nonempty_dir CASE nonempty_dir
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

add_gen_test(reuse_artifact_dir CASE reuse_dir
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

# `codegen` is the same command under a second key, so it must emit the
# artifact `gen` emits.
add_gen_test(codegen_alias CASE alias
	SPEC "${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau"
	REQUIRES hostfs)

include(add_repl_test)

add_raw_repl_test(gen_verb-no_spec "${TAU_RUN} gen"
	"Usage: tau gen <spec.tau>" NO_FAIL_REGEX)
add_raw_repl_test(gen_verb-empty_spec
	"d=$(mktemp -d) && : > \"$d/empty.tau\" && ${TAU_RUN} gen \"$d/empty.tau\"; r=$?; rm -rf \"$d\"; exit $r"
	"Spec file is empty: .*empty.tau" NO_FAIL_REGEX REQUIRES hostfs)
# A spec path that is a pipe is read like a file: it is not seekable, so its
# length cannot be taken before reading. A wasm module opens host paths
# through its /host mount, which does not reach the pipe of /dev/stdin.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(gen_verb-empty_spec_from_pipe
		": | ${TAU_RUN} gen /dev/stdin"
		"Spec file is empty: /dev/stdin" FAIL_REGEX "Cannot open file" REQUIRES hostfs)
endif()
add_raw_repl_test(gen_verb-spec_from_pipe
	"d=$(mktemp -d) && cat \"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau\" | ${TAU_RUN} gen /dev/stdin -o \"$d/g\"; r=$?; rm -rf \"$d\"; exit $r"
	"generated:" FAIL_REGEX "Cannot open file|Spec file is empty" REQUIRES hostfs bv ltlsynt)
# `gen` refuses what `run` refuses: a stream named as Tau names its own.
add_raw_repl_test(gen_verb-reserved_stream_name_refused
	"d=$(mktemp -d) && printf 'G(o__warmup[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; echo \"exit=$?\"; ls \"$d/g\" 2>/dev/null; rm -rf \"$d\""
	"Stream name uses a reserved internal prefix \\(name=o__warmup\\)"
	FAIL_REGEX "exit=0|main.cpp|generated:" REQUIRES hostfs)
# So is a call that no definition applies to, with the error sat gives (it
# said that the LTL skeleton has no proposition for it).
add_raw_repl_test(gen_verb-undefined_predicate_refused
	"d=$(mktemp -d) && printf 'G (i1[t]:bv[1] = 1 -> F q(o1[t]:bv[1])).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; echo \"exit=$?\"; ls \"$d/g\" 2>/dev/null; rm -rf \"$d\""
	"unresolved function or predicate symbol: no definition applies to it \\(value=q\\("
	FAIL_REGEX "exit=0|main.cpp|generated:|skeleton" REQUIRES hostfs)
# A generated program is data for the library: were a header of the engine
# included, the C++ compiler would compile the engine again for each program.
add_raw_repl_test(gen_verb-program_includes_no_engine
	"d=$(mktemp -d) && ${TAU_RUN} gen \"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau\" -o \"$d/g\" > /dev/null && echo includes: $(grep '#include' \"$d/g/main.cpp\") end; r=$?; rm -rf \"$d\"; exit $r"
	"includes: #include \"program_main.h\" end"
	NO_FAIL_REGEX REQUIRES hostfs bv)

# a table-playing artifact keeps an output's file binding (here and below the
# reads back are guarded, as every statement starts at step 0)
add_raw_repl_test(gen_verb-output_file_binding
	"d=$(mktemp -d) && printf 'o2:sbf := out file(\"o2.out\").\\n(always ([t > 0] -> o1[t-1]:sbf = 0)) && (sometimes ([t > 0] && !(o2[t-1]:sbf = 1))).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" && grep '{ \"o2\"' \"$d/g/main.cpp\"; r=$?; rm -rf \"$d\"; exit $r"
	"[{] \"o2\", [0-9]+, \"o2.out\" [}]" NO_FAIL_REGEX REQUIRES hostfs ltlsynt)
# a declared stream's type replays like the same type inferred
add_raw_repl_test(gen_verb-declared_bv_stream_is_replayable
	"d=$(mktemp -d) && printf 'o2:bv[8] := out console.\\n(always ([t > 0] -> o1[t-1]:bv[8] = 0)) && (sometimes ([t > 0] && !(o2[t-1]:bv[8] = 1))).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; r=$?; rm -rf \"$d\"; exit $r"
	"generated:" FAIL_REGEX "not replayable" REQUIRES hostfs bv ltlsynt)
add_raw_repl_test(gen_verb-declared_bv_file_stream_is_replayable
	"d=$(mktemp -d) && printf 'o2:bv[1] := out file(\"o2.out\").\\n(always ([t > 0] -> o1[t-1]:bv[1] = 0)) && (sometimes ([t > 0] && !(o2[t-1]:bv[1] = 1))).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" && grep '{ \"o2\"' \"$d/g/main.cpp\"; r=$?; rm -rf \"$d\"; exit $r"
	"[{] \"o2\", [0-9]+, \"o2.out\" [}]" FAIL_REGEX "not replayable" REQUIRES hostfs bv ltlsynt)

# so does a float format, with a short name (f16) or without one
foreach(_format 5,11 8,8)
	string(REPLACE "," "_" _format_id "${_format}")
	add_raw_repl_test(gen_verb-float_${_format_id}_is_replayable
		"d=$(mktemp -d) && printf '(always (o1[t]:bv[1] = 1 <-> i1[t]:float[${_format}] > {0.5}:float[${_format}])) && (sometimes o2[t]:bv[1] = 1).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" && grep -c 'program::run_table(' \"$d/g/main.cpp\"; r=$?; rm -rf \"$d\"; exit $r"
		"generated:.*[\r\n]1[\r\n]" FAIL_REGEX "not replayable" REQUIRES hostfs bv)
endforeach()

# The 0 and the 1 of an algebra are constants of a program like any other: a
# table holds the outputs that are always 0, or have every bit set.
add_raw_repl_test(gen_verb-table_holds_zero_and_all_ones
	"d=$(mktemp -d) && printf '(always (o1[t]:bv[8] = {0}:bv[8] && o2[t]:bv[8] = {255}:bv[8])) && (sometimes o3[t]:bv[1] = 1).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\" && grep 't.value(' \"$d/g/main.cpp\"; r=$?; rm -rf \"$d\"; exit $r"
	"value[(]\"o1\", [^\r\n]*\"bv\", 8, \"0\".*value[(]\"o2\", [^\r\n]*\"bv\", 8, \"255\""
	FAIL_REGEX "does not read back" REQUIRES hostfs bv)

# The time of `tau gen` counts from when it starts to read the spec, and the
# reading stops at the limit: a producer that sends nothing for 10 s gets
# the time limit within a few seconds of the limit of 1 s, never an empty
# spec read after the 10 s. `took` is the time tau took, in whole seconds.
# Windows and WebAssembly check the limit only between chunks.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	add_raw_repl_test(gen_verb-time_limit_counts_the_reading
		"d=$(mktemp -d) && { sleep 10; } | { s=$(date +%s); out=$(${TAU_RUN} --time-limit 1 gen - -o \"$d/g\" 2>&1); r=$?; e=$(date +%s); echo \"exit=$r took=$((e - s)) $out\"; }; rm -rf \"$d\""
		"exit=1 took=[0-6] .*time limit reached"
		FAIL_REGEX "Spec file is empty|generated:" TIMEOUT 60 REQUIRES hostfs)
	# the same for a spec named by its path, and for a circuit
	add_raw_repl_test(gen_verb-aiger_time_limit_counts_the_reading
		"d=$(mktemp -d) && { sleep 10; } | { s=$(date +%s); out=$(${TAU_RUN} --time-limit 1 gen --aiger /dev/stdin -o \"$d/a.aag\" 2>&1); r=$?; e=$(date +%s); echo \"exit=$r took=$((e - s)) $out\"; }; rm -rf \"$d\""
		"exit=1 took=[0-6] .*time limit reached"
		FAIL_REGEX "Spec file is empty|generated:" TIMEOUT 60 REQUIRES hostfs)
	# A spec that arrives in time, after a pause, is read whole and generated.
	add_raw_repl_test(gen_verb-spec_read_after_a_pause
		"d=$(mktemp -d) && { sleep 2; cat \"${CMAKE_SOURCE_DIR}/tests/codegen_specs/echo.tau\"; } | ${TAU_RUN} --time-limit 60 gen - -o \"$d/g\"; r=$?; rm -rf \"$d\"; exit $r"
		"generated:" FAIL_REGEX "Cannot open file|Spec file is empty|limit reached"
		TIMEOUT 300 REQUIRES hostfs bv ltlsynt)
endif()

# A spec whose constant must be chosen before the first step is realizable
# (it reads no input): `gen` chooses the constant, names its value, and builds
# the program of the game's table, which ltlsynt solves. Only c = 0 makes
# x * c = 0 for every x.
# Before: "gen: the realizability of the spec is UNKNOWN, so no program was
# built", and later a refusal that no strategy can be played.
add_raw_repl_test(gen_verb-realizable_spec_answers_as_realizable
	"d=$(mktemp -d) && printf 'F(o1[t]:bv[1] = 1 && all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8])).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; echo \"exit=$?\"; ls \"$d/g\" 2>/dev/null; rm -rf \"$d\""
	"<:c>:bv\\[8\\] := 0[\r\n].*generated:.*exit=0.*main.cpp"
	FAIL_REGEX "realizability of the spec is UNKNOWN|contradicts itself|UNREALIZABLE|neither .run.|exit=[1-9]"
	REQUIRES hostfs bv ltlsynt)
# The program has the values of the constants that `run` chooses: in the order of the
# names, each the first of 0, 1, 2 that is left. zz stands first in the text, but aa
# comes first by name: aa = 0, and zz, which must differ from it, is 1.
add_raw_repl_test(gen_verb-constants_chosen_from_the_text
	"d=$(mktemp -d) && printf 'p(x:bv[2]) := x != <:zz>:bv[2].\\n(sometimes o1[t]:bv[2] = <:aa>:bv[2]) && (always (o2[t]:bv[2] = <:zz>:bv[2] && p(<:aa>:bv[2]) && (i1[t]:bv[2] = {1}:bv[2] -> sometimes o1[t]:bv[2] = {2}:bv[2]))).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; echo \"exit=$?\"; rm -rf \"$d\""
	"<:zz>:bv\\[2\\] := \\{ 1 \\}:bv\\[2\\][\r\n].*<:aa>:bv\\[2\\] := 0[\r\n].*exit=0"
	FAIL_REGEX "<:zz>:bv\\[2\\] := 0|exit=[1-9]"
	REQUIRES hostfs bv ltlsynt)
# CONTROL: an unrealizable spec is UNREALIZABLE, before and after.
add_raw_repl_test(gen_verb-unrealizable_spec_is_refuted
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = 1) && F(o1[t]:bv[1] = 0).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/g\"; echo \"exit=$?\"; ls \"$d/g\" 2>/dev/null; rm -rf \"$d\""
	"gen: spec is UNREALIZABLE"
	FAIL_REGEX "UNKNOWN|contradicts itself|exit=0|main.cpp|generated:"
	REQUIRES hostfs bv ltlsynt)
