#
# Paths of the REPL evaluator and of `tau gen`/`tau compile` that the command
# suites leave out: a run with the benchmarks switched off (its warnings
# still print, its timings do not), `memory` while a run waits for input, a
# flag command on an option that does not exist, help on a word with no page,
# where a parse error of a `set` line points, the refusals of an artifact
# that cannot be written or built, what `tau compile` makes of the result of
# an SDK box's build script and where it finds an installed box, a spec path
# that cannot be read, and a synthesis tool that is missing, not executable or
# gives no verdict.
#

include(add_repl_test)
include(tau_repl_pack)

# With the benchmarks off a bounded run prints its steps and no timing.
add_repl_test(evaluator_paths-run_without_benchmarks
	"disable benchmarks. o1:tau := out console. run 2 steps G (o1[t]:tau = 0)."
	"o1\\[0\\] := F.*o1\\[1\\] := F"
	FAIL_REGEX "Error|read_step_inputs")

# With the benchmarks off the warning of a step still prints.
add_multiline_repl_test(evaluator_paths-run_without_benchmarks_warns
	"Warning.*the update stream u solved to 0"
	STDIN "disable benchmarks\\nrun G(u[t] = i1[t] && o1[t] = 0).\\no1[t] = 1 && o1[t] = 0.\\n"
	FAIL_REGEX "Error|read_step_inputs")

# The running specification that the interpreter writes into `this` is not an
# update rule given on an input: a step where u is 0 does not warn about it.
add_multiline_repl_test(evaluator_paths-run_this_is_no_dropped_update
	"o1\\[1\\] := always.*u\\[1\\] *:= F"
	STDIN "disable benchmarks\\nrun 2 steps always (o1[t]:tau = this[t]:tau && u[t]:tau = 0).\\nq\\n"
	FAIL_REGEX "Error|solved to 0")

# Beside `this`, the warning names the input that carried the rule.
add_multiline_repl_test(evaluator_paths-run_dropped_update_names_its_input_beside_this
	"Warning.*on input stream i1 but the update stream u solved to 0"
	STDIN "disable benchmarks\\nrun 2 steps always (u[t] = i1[t] && o1[t]:tau = this[t]:tau).\\no2[t] = 0 && o2[t] = 1.\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Error|input stream this")

add_multiline_repl_test(evaluator_paths-run_dropped_updates_name_all_rule_inputs
	"on input stream i2 but the update stream u solved to 0.*on input stream i9 but the update stream u solved to 0"
	STDIN "disable benchmarks\\nrun 1 steps always (u[t]:tau = 0 && o1[t]:tau = i9[t]:tau && o2[t]:tau = i2[t]:tau && o3[t]:tau = this[t]:tau).\\no4[t] = 1.\\no5[t] = 0.\\nq\\n"
	FAIL_REGEX "Error|input stream this|on input stream i9 but.*on input stream i2 but")

# Both inputs hold rules. Neither is lifted, since u is explicitly zero.
add_multiline_repl_test(evaluator_paths-run_dropped_update_beside_false_rule
	"on input stream i1 but the update stream u solved to 0.*on input stream i2 but the update stream u solved to 0"
	STDIN "disable benchmarks\\nrun 1 steps always (u[t]:tau = 0 && o1[t]:sbf = <:c> && o2[t]:tau = i1[t]:tau && o3[t]:tau = i2[t]:tau).\\nG(o4[t]:sbf = <:c> && <:c>:sbf != 0).\\nG(o5[t]:sbf = 1).\\nq\\n"
	FAIL_REGEX "Error|on input stream i2 but.*on input stream i1 but")

# A run waiting for its first input holds no binding yet. The command
# after it is on the same REPL line: -e ends a run that waits for a console
# value before its next command.
add_multiline_repl_test(evaluator_paths-memory_before_the_first_step
	"memory: \\{\\}\n0 bindings"
	STDIN "run always o1[t] = i1[t]. memory\\nq\\nq\\n")

# enable, disable and toggle name an option the repository does not know.
foreach(_cmd enable disable toggle)
	add_repl_test(evaluator_paths-${_cmd}_unknown_option
		"${_cmd} nosuchopt" "Unknown option \\(name=nosuchopt\\)" NO_FAIL_REGEX)
endforeach()

# The overview names the short spellings, and the grammar has no `file`.
add_repl_test(evaluator_paths-help_names_short_spellings
	"help" "clear or c .*run or r " NO_TRACE)
add_repl_test(evaluator_paths-no_file_command "file x" "%1: filex"
	FLAGS -c false -B false NO_TRACE)
# --help prints no default for itself.
add_raw_repl_test(evaluator_paths-help_option_has_no_default
	"${TAU_RUN} --help | grep -E '^.--help' " "detailed information about options"
	FAIL_REGEX "default: true")

# The parse error of a `set` line ended by `;` instead of `.` points at the
# `;`, also when the option name has several dashes.
add_repl_test(evaluator_paths-set_error_points_at_the_terminator
	"set pwr-semantic on;" "Unexpected ';' at 1:20" NO_FAIL_REGEX)
add_repl_test(evaluator_paths-set_phi_option_error_points_at_the_terminator
	"set phi-delta-crosscheck on;" "Unexpected ';' at 1:28" NO_FAIL_REGEX)
# phi-delta-crosscheck is retired: --help names it among such options and no longer
# promises a comparison against the closed form of Phi_Delta.
add_raw_repl_test(evaluator_paths-phi_delta_crosscheck_help_says_no_effect
	"${TAU_RUN} --help | grep -A 30 '^Retired options'" "Retired options.*phi-delta-crosscheck"
	FAIL_REGEX "compare the closed form")
# A control: an option that still does something keeps its description.
add_raw_repl_test(evaluator_paths-ltl_witness_help_keeps_description
	"${TAU_RUN} --help | grep -E 'ltl-witness'" "winning strategy"
	FAIL_REGEX "no effect")
add_repl_test(evaluator_paths-set_many_dash_option_error_points_at_the_terminator
	"set ltl-fixed-step-split-max-bits 1;" "Unexpected ';' at 1:36" NO_FAIL_REGEX)

# `tau gen` refuses a spec with a free variable.
add_raw_repl_test(evaluator_paths-gen_free_variable
	"d=$(mktemp -d) && printf 'G(o1[t]:sbf = x).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
	"x is a free variable\\. A specification cannot have one: write <:x>" NO_FAIL_REGEX REQUIRES hostfs)
# A spec `tau gen` refuses leaves no output directory behind.
add_raw_repl_test(evaluator_paths-gen_refused_spec_leaves_no_output_dir
	"d=$(mktemp -d) && printf 'this is not a spec ((\\n' > \"$d/bad.tau\" && ${TAU_RUN} gen \"$d/bad.tau\" -o \"$d/out\"; r=$?; if [ -e \"$d/out\" ]; then echo 'gen left the output dir'; fi; rm -rf \"$d\"; exit $r"
	"[Ff]ailed to parse|[Ss]yntax [Ee]rror|[Uu]nexpected" FAIL_REGEX "gen left the output dir" REQUIRES hostfs)

# `tau gen` names an output directory it cannot create or read. Windows
# makes /dev/null/out a directory of the current drive.
if(NOT WIN32)
	add_raw_repl_test(evaluator_paths-gen_output_dir_not_creatable
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen \"$d/s.tau\" -o /dev/null/out; r=$?; rm -rf \"$d\"; exit $r"
		"gen: cannot create output dir (/host)?/dev/null/out" NO_FAIL_REGEX REQUIRES hostfs)
endif()
# skipped (exit 77) where the permission bits do not keep the reader out
add_raw_repl_test(evaluator_paths-gen_output_dir_not_readable
	"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir \"$d/out\" && chmod 000 \"$d/out\" && if ls \"$d/out\" >/dev/null 2>&1; then chmod 755 \"$d/out\"; rm -rf \"$d\"; exit 77; fi; ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\"; r=$?; chmod 755 \"$d/out\"; rm -rf \"$d\"; exit $r"
	"gen: cannot read .*/out: " NO_FAIL_REGEX REQUIRES hostfs)
if(TEST test_repl-evaluator_paths-gen_output_dir_not_readable)
	set_tests_properties(test_repl-evaluator_paths-gen_output_dir_not_readable
		PROPERTIES SKIP_RETURN_CODE 77)
endif()

# `tau gen` into an artifact directory names the file it cannot write (the
# sources, the presets, the platform map, each toolchain file and the
# marker): each case puts a directory, or a plain file, where gen writes. A
# `.` matches the separator, which is `\` on Windows.
foreach(_case
		"main_cpp|mkdir \"$d/out/main.cpp\"|gen: cannot write main.cpp in .*.out"
		"cmakelists|mkdir \"$d/out/CMakeLists.txt\"|gen: cannot write CMakeLists.txt in .*.out"
		"presets|mkdir \"$d/out/CMakePresets.json\"|gen: cannot write .*.out.CMakePresets.json"
		"toolchains|touch \"$d/out/cmake\"|gen: cannot create .*.out.cmake.toolchains"
		"platforms|mkdir \"$d/out/platforms.json\"|gen: cannot write .*.out.platforms.json"
		"mingw_toolchain|mkdir -p \"$d/out/cmake/toolchains/mingw-w64-x86_64.cmake\"|gen: cannot write .*.out.cmake.toolchains.mingw-w64-x86_64.cmake"
		"arm64_toolchain|mkdir -p \"$d/out/cmake/toolchains/aarch64-linux-gnu.cmake\"|gen: cannot write .*.out.cmake.toolchains.aarch64-linux-gnu.cmake"
		"marker|rm \"$d/out/.tau-artifact\" && mkdir \"$d/out/.tau-artifact\"|gen: cannot write .*.out..tau-artifact")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _what)
	list(GET _case 1 _block)
	list(GET _case 2 _regex)
	add_raw_repl_test(evaluator_paths-gen_cannot_write_${_what}
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir \"$d/out\" && touch \"$d/out/.tau-artifact\" && ${_block} && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
		"${_regex}" NO_FAIL_REGEX REQUIRES hostfs)
endforeach()

# A `tau gen` that fails after it made the output directory leaves a directory
# the next `tau gen` into the same path accepts: the first run cannot write
# a file of more than a kilobyte (the size limit is the failure, with the
# signal for it ignored), the second runs without the limit.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(evaluator_paths-gen_failed_run_leaves_a_reusable_directory
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && (trap '' XFSZ; ulimit -f 1 || exit 77; ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" >/dev/null 2>&1; [ -e \"$d/out\" ] || exit 77); r=$?; [ $r -eq 77 ] && { rm -rf \"$d\"; exit 77; }; ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" 2>&1; echo \"second=$? marker=$(ls -A \"$d/out\" | grep -c '^[.]tau-artifact$')\"; rm -rf \"$d\""
		"second=0 marker=1" NO_FAIL_REGEX REQUIRES hostfs)
endif()
if(TEST test_repl-evaluator_paths-gen_failed_run_leaves_a_reusable_directory)
	set_tests_properties(test_repl-evaluator_paths-gen_failed_run_leaves_a_reusable_directory
		PROPERTIES SKIP_RETURN_CODE 77)
endif()

# `tau compile` refuses an SDK box with no build script, with and without a
# preset, before it starts a build.
foreach(_preset "" "--preset release")
	if(_preset)
		set(_name compile_preset_sdk_without_script)
	else()
		set(_name compile_sdk_without_script)
	endif()
	add_raw_repl_test(evaluator_paths-${_name}
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir \"$d/sdk\" && touch \"$d/sdk/TauConfig.cmake\" && ${TAU_RUN} compile ${_preset} --sdk-dir \"$d/sdk\" \"$d/s.tau\" -o \"$d/prog\"; r=$?; rm -rf \"$d\"; exit $r"
		"compile: the SDK has no cmake/tau-compile.cmake at .*/sdk" NO_FAIL_REGEX
		REQUIRES hostfs subprocess)
endforeach()

# An always whose body is only always clauses splits into those clauses.
add_repl_test(evaluator_paths-always_of_always_clauses_sat
	"sat always (always o1[t] = 0 && always o2[t] = 0)" ": T")
add_repl_test(evaluator_paths-always_of_always_clauses_unsat
	"sat always (always o1[t] = 0 && always o1[t] != 0)" ": F")

# A sometimes or until clause reading only later steps is anchored at the
# start of the clauses that read ahead: o1 is 1 from step 1 on.
add_repl_test(evaluator_paths-forward_reference_sometimes_sat
	"sat (G(o1[t+1]:bv[1] = 1)) && (F(o2[t+1]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(evaluator_paths-forward_reference_sometimes_unsat
	"sat (G(o1[t+1]:bv[1] = 1)) && (F(o1[t+1]:bv[1] = 0))" ": F"
	REQUIRES ltlsynt bv)
add_repl_test(evaluator_paths-forward_reference_until_sat
	"sat (G(o1[t+1]:bv[1] = 1)) && ((o2[t+1]:bv[1] = 0) U (o3[t+1]:bv[1] = 1))" ": T"
	REQUIRES ltlsynt bv)
add_repl_test(evaluator_paths-forward_reference_until_unsat
	"sat (G(o1[t+1]:bv[1] = 1)) && ((o2[t+1]:bv[1] = 0) U (o1[t+1]:bv[1] = 0))" ": F"
	REQUIRES ltlsynt bv)

# A duplicate pattern in a substitution into an input that does not infer
# reports the duplicate and the failed inference.
add_repl_test(evaluator_paths-subst_duplicate_pattern_uninferred_input
	"s a + b = c [a / d, a / e]"
	"Duplicate match pattern in substitution \\(value=a\\).*Type inference failed"
	NO_FAIL_REGEX)
# instantiate names itself, not a substitution, when a variable gets two
# values
add_repl_test(evaluator_paths-instantiate_duplicate_variable
	"instantiate x [x / y,x / z]"
	"instantiate gives a variable two values; give each variable one value \\(value=x\\)"
	FAIL_REGEX "substitution" NO_TRACE)

# When ltlsynt gives no verdict, `valid`, `sat` and `ltl` answer with the
# error that says so, and add no line of their own after it: a command that
# asks another passes its error on. Each case asks for the cause (the stub
# exits 2) followed by that error, and refuses a verdict. `ltl` asks for a
# strategy, the decisions for the game that the data is played on.
set(_exit2 "the command exited with an unexpected code \\(exit code=2[^\n]*\ninternal error: ltlsynt exited without a verdict")
set(_exit2_game "the command exited with an unexpected code \\(exit code=2[^\n]*\nltlsynt --print-game-hoa produced no game\ninternal error: ltlsynt printed no game")
set(_exit2_fail "UNKNOWN|no verdict is given|synthesis backend failed|Aborted|core dumped")
add_raw_repl_test(evaluator_paths-valid_full_ltl_without_verdict
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=\"${CMAKE_CURRENT_SOURCE_DIR}/../stubs\":$PATH ${TAU_RUN} -e \"valid (o1[t] = 1) U (o1[t] = 0)\""
	"${_exit2_game}"
	FAIL_REGEX "%[0-9]+: [TF]|validity of this full-LTL formula could not be decided|${_exit2_fail}"
	REQUIRES shstub)
add_raw_repl_test(evaluator_paths-sat_full_ltl_without_verdict
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=\"${CMAKE_CURRENT_SOURCE_DIR}/../stubs\":$PATH ${TAU_RUN} -e \"sat (o1[t] = 1) U (o1[t] = 0)\""
	"${_exit2_game}"
	FAIL_REGEX "%[0-9]+: [TF]|${_exit2_fail}" REQUIRES shstub)
# The stub stops the trace at the skeleton. The only answer is the error
# from ltlsynt, even though setting o1 to zero would meet the goal.
add_raw_repl_test(evaluator_paths-ltl_full_ltl_without_verdict
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=\"${CMAKE_CURRENT_SOURCE_DIR}/../stubs\":$PATH ${TAU_RUN} -e \"ltl (o1[t] = 1) U (o1[t] = 0)\" 2>&1"
	"Output propositions: [^\n]+\n\nLTL skeleton: [^\n]+\n\nThe synthesis backend gave no verdict: the trace ends here\n.*${_exit2}"
	FAIL_REGEX "\nREALIZABLE|\nUNREALIZABLE|contradicts|${_exit2_fail}"
	REQUIRES shstub)

# A tool missing from PATH runs from the spot-bin directory, where the
# failing stub gives no verdict; a tool on PATH that cannot be executed is
# never a verdict: Linux looks for an executable of PATH and finds none,
# posix_spawnp elsewhere fails to start it.
if(NOT CMAKE_CROSSCOMPILING_EMULATOR)
	add_raw_repl_test(evaluator_paths-ltlsynt_from_spot_bin
		"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN=${CMAKE_CURRENT_SOURCE_DIR}/../stubs TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=/nonexistent ${TAU_RUN} -e \"sat (o1[t] = 1) U (o1[t] = 0)\""
		"${_exit2_game}"
		FAIL_REGEX "%[0-9]+: [TF]|${_exit2_fail}" REQUIRES shstub)
	# spot-bin comes before PATH: the failing stub on PATH is not run
	if(TAU_SPOT_BIN AND NOT WIN32)
		add_raw_repl_test(evaluator_paths-spot_bin_before_path
			"TAU_LTL_FIXPOINT_ROUTE=off PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"sat (o1[t] = 1) U (o1[t] = 0)\""
			": T"
			FAIL_REGEX "UNKNOWN|Aborted|core dumped" REQUIRES ltlsynt)
	endif()
	add_raw_repl_test(evaluator_paths-ltlsynt_not_executable
		"d=$(mktemp -d) && printf '#!/bin/sh\\nexit 0\\n' > \"$d/ltlsynt\" && chmod 644 \"$d/ltlsynt\" && TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=$d ${TAU_RUN} -e \"sat (o1[t] = 1) U (o1[t] = 0)\"; r=$?; rm -rf \"$d\"; exit $r"
		"configuration error: ltlsynt is neither in spot-bin|failed to spawn the command \\(Permission denied\\)"
		FAIL_REGEX "%[0-9]+: [TF]|${_exit2_fail}"
		REQUIRES hostfs shstub)
endif()

# A spec path naming a directory cannot be read, by `tau <spec>` and by
# every verb that reads a spec. The node mount of a wasm build opens a
# directory as an empty file.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(evaluator_paths-run_spec_is_a_directory
		"d=$(mktemp -d) && mkdir \"$d/s.tau\" && ${TAU_RUN} \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
		"Cannot open file .*/s.tau" NO_FAIL_REGEX REQUIRES hostfs)
endif()
foreach(_verb gen compile import-tlsf)
	add_raw_repl_test(evaluator_paths-${_verb}_spec_is_a_directory
		"d=$(mktemp -d) && mkdir \"$d/s.tau\" && ${TAU_RUN} ${_verb} \"$d/s.tau\"; r=$?; rm -rf \"$d\"; exit $r"
		"Cannot open file: .*/s.tau" NO_FAIL_REGEX REQUIRES hostfs subprocess)
endforeach()

# `tau gen --aiger` names the circuit file it cannot write.
add_raw_repl_test(evaluator_paths-gen_aiger_cannot_write
	"d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" -o \"$d/no_dir/c.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"Cannot write file: .*/no_dir/c.aag" NO_FAIL_REGEX REQUIRES hostfs bv ltlsynt)

# `ltl-export-strategy` takes `hoa`, `dot` or nothing.
add_repl_test(evaluator_paths-ltl_export_strategy_unknown_format
	"set ltl-export-strategy foo"
	"The option does not take the value \\(name=ltl-export-strategy value=foo expected=[^)]*hoa[^)]*\\)"
	NO_FAIL_REGEX)
# The strategy of the verdict prints once: the program the self-check runs
# decides the specification again, and keeps its strategy, its warnings and
# its normalization lines to itself. The decision prints its normalization.
add_raw_repl_test(evaluator_paths-ltl_export_strategy_prints_once
	"${TAU_RUN} --benchmarks false --ltl-export-strategy hoa -e 'realizable G (i1[t]:bv[1] = 1 -> F o1[t]:bv[1] = 1)' 2>&1 | grep -c '=== STRATEGY HOA ==='; echo end"
	"^1\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)
# The strategy exported is the one of the verdict. The skeleton of the first
# spec is realizable (the system sets both propositions true), but the data
# refuses it (o1 > i1 fails at i1 = 255), so the verdict is F: nothing is
# printed or written, where the refuted abstract strategy was.
add_raw_repl_test(evaluator_paths-ltl_export_strategy_none_when_unrealizable
	"d=$(mktemp -d) && ${TAU_RUN} --benchmarks false --ltl-export-strategy hoa --ltl-export-strategy-file \"$d/s.hoa\" -e 'realizable G (o1[t]:bv[8] > i1[t]:bv[8]) && F (o1[t]:bv[8] = 1)' > \"$d/out\" 2>&1; grep -c '%1: F' \"$d/out\"; grep -c '=== STRATEGY HOA ===' \"$d/out\"; [ -e \"$d/s.hoa\" ] && echo file=written || echo file=none; rm -rf \"$d\"; echo end"
	"^1\n0\nfile=none\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)
# CONTROL: the same shape, realizable (o1 = 255 meets both), still exports.
add_raw_repl_test(evaluator_paths-ltl_export_strategy_written_when_realizable
	"d=$(mktemp -d) && ${TAU_RUN} --benchmarks false --ltl-export-strategy hoa --ltl-export-strategy-file \"$d/s.hoa\" -e 'realizable G (o1[t]:bv[8] >= i1[t]:bv[8]) && F (o1[t]:bv[8] = { 255 }:bv[8])' > \"$d/out\" 2>&1; grep -c '%1: T' \"$d/out\"; grep -c 'HOA: v1' \"$d/s.hoa\"; rm -rf \"$d\"; echo end"
	"^1\n1\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)
# A conjunction decided part by part rests on the strategy of each part: both
# print, and the file holds both, in one HOA stream, not the last alone.
add_raw_repl_test(evaluator_paths-ltl_export_strategy_file_holds_every_part
	"d=$(mktemp -d) && ${TAU_RUN} --benchmarks false --ltl-compositional true --ltl-export-strategy hoa --ltl-export-strategy-file \"$d/s.hoa\" -e 'realizable G(F(o1[t]:bv[1] = 1)) && G(F(o2[t]:bv[1] = 0))' > \"$d/out\" 2>&1; grep -c '%1: T' \"$d/out\"; grep -c '=== STRATEGY HOA ===' \"$d/out\"; grep -c 'HOA: v1' \"$d/s.hoa\"; grep -c -- '--END--' \"$d/s.hoa\"; rm -rf \"$d\"; echo end"
	"^1\n2\n2\n2\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)
# CONTROL: a part that loses makes the conjunction F, and the strategy of
# the part that wins is neither printed nor written.
add_raw_repl_test(evaluator_paths-ltl_export_strategy_no_part_when_unrealizable
	"d=$(mktemp -d) && ${TAU_RUN} --benchmarks false --ltl-compositional true --ltl-export-strategy hoa --ltl-export-strategy-file \"$d/s.hoa\" -e 'realizable G(F(o1[t]:bv[1] = 1)) && G(o2[t]:bv[1] > i1[t]:bv[1])' > \"$d/out\" 2>&1; grep -c '%1: F' \"$d/out\"; grep -c '=== STRATEGY HOA ===' \"$d/out\"; [ -e \"$d/s.hoa\" ] && echo file=written || echo file=none; rm -rf \"$d\"; echo end"
	"^1\n0\nfile=none\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)
# add_machine_test(<name> <spec> <lines>)
#
# The machine that decides <spec>, as `ltl-export-strategy hoa` shows it: its atoms,
# its states and the edges of each stand in the order they were found, which is the
# order of the program written from it. <lines> is a part of that text.
function(add_machine_test name spec lines)
	string(REGEX REPLACE "[][{}]" "." lines "${lines}")
	string(REPLACE "\n" "\r?\n" lines "${lines}")
	add_repl_test(evaluator_paths-machine_${name} "realizable ${spec}" "${lines}"
		FLAGS --ltl-export-strategy hoa REQUIRES bv ltlsynt)
endfunction()
# An input compared with the constants and with its last value. The value the
# output takes is a constant, the input itself or its last value.
add_machine_test(sbf_window
	"(always (([t = 0] -> o1[t]:sbf = i1[t]:sbf) && ([t > 0] -> o1[t]:sbf = i1[t-1]:sbf))) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:sbf = 0"
tau-atom: "p1" "i1[t]:sbf = 1"
tau-atom: "p2" "i1[t]:sbf = i1[t-1]:sbf"
tau-atom: "p3" "o2[t]:bv[1] = 1"
tau-atom: "p4" "o1[t]:sbf = 0"
tau-atom: "p5" "o1[t]:sbf = 1"
tau-atom: "p6" "o1[t]:sbf = i1[t]:sbf"
tau-atom: "p7" "o2[t]:bv[1] = 0"
tau-atom: "p8" "o1[t]:sbf = i1[t-1]:sbf"
tau-before-start: "i1[-1]:sbf = 0"
--BODY--
State: 0
[0&!1&2&3&4] 1
[!0&1&!2&3&5] 2
[!0&!1&!2&3&6] 3
State: 1
[0&!1&2&4&7] 1
[!0&1&!2&4&7] 2
[!0&!1&!2&4&7] 3
State: 2
[0&!1&!2&5&7] 1
[!0&1&2&5&7] 2
[!0&!1&!2&5&7] 3
State: 3
[0&!1&!2&7&8] 1
[!0&1&!2&7&8] 2
[!0&!1&2&7&8] 3
[!0&!1&!2&7&8] 3
--END--]=])
# Of type tau, a 0 or 1 is taken from a stream that has it (o2 from o1) and is
# written as a constant where none has (o1). Any other value of o1 is the
# opposite of the input.
add_machine_test(tau_partner
	"(always (o1[t]:tau = i1[t]:tau' && o2[t]:tau = o1[t]:tau)) && (sometimes o3[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:tau = 0"
tau-atom: "p1" "i1[t]:tau = 1"
tau-atom: "p2" "o1[t]:tau = 1"
tau-atom: "p3" "o2[t]:tau = o1[t]:tau"
tau-atom: "p4" "o3[t]:bv[1] = 1"
tau-atom: "p5" "o1[t]:tau = 0"
tau-atom: "p6" "o1[t]:tau = i1[t]:tau'"
tau-atom: "p7" "o3[t]:bv[1] = 0"
--BODY--
State: 0
[0&!1&2&3&4] 1
[!0&1&3&4&5] 1
[!0&!1&3&4&6] 1
State: 1
[0&!1&2&3&7] 1
[!0&1&3&5&7] 1
[!0&!1&3&6&7] 1
--END--]=])
# A value unlike the constants and unlike the input.
add_machine_test(sbf_new_value
	"(always (o1[t]:sbf != i1[t]:sbf && o1[t]:sbf != 0 && o1[t]:sbf != 1)) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:sbf = 0"
tau-atom: "p1" "i1[t]:sbf = 1"
tau-atom: "p2" "o1[t]:sbf != 0"
tau-atom: "p3" "o1[t]:sbf != 1"
tau-atom: "p4" "o1[t]:sbf != i1[t]:sbf"
tau-atom: "p5" "o2[t]:bv[1] = 1"
tau-atom: "p6" "o2[t]:bv[1] = 0"
--BODY--
State: 0
[0&!1&2&3&4&5] 1
[!0&1&2&3&4&5] 1
[!0&!1&2&3&4&5] 1
State: 1
[0&!1&2&3&4&6] 1
[!0&1&2&3&4&6] 1
[!0&!1&2&3&4&6] 1
--END--]=])
# Below, at and above the last value, which is 0 before step 0.
add_machine_test(qlt_window
	"(always (([t = 0] -> o1[t]:qlt = i1[t]:qlt) && ([t > 0] -> o1[t]:qlt = i1[t-1]:qlt))) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:qlt < i1[t-1]:qlt"
tau-atom: "p1" "o1[t]:qlt = i1[t]:qlt"
tau-atom: "p2" "i1[t]:qlt = i1[t-1]:qlt"
tau-atom: "p3" "o1[t]:qlt = i1[t-1]:qlt"
tau-atom: "p4" "i1[t-1]:qlt < i1[t]:qlt"
tau-before-start: "i1[-1]:qlt = { 0 }:qlt"
--BODY--
State: 0
[0&3] 1
[1&4] 1
[2&3] 1
State: 1
[0&4] 1
[1&4] 1
[2&4] 1
--END--]=])
# An output between two inputs: the lower bound stands before the upper one.
add_machine_test(qlt_between
	"(always (i1[t]:qlt < i2[t]:qlt -> o1[t]:qlt > i1[t]:qlt && o1[t]:qlt < i2[t]:qlt)) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i2[t]:qlt < i1[t]:qlt"
tau-atom: "p1" "o1[t]:qlt < i2[t]:qlt"
tau-atom: "p2" "i2[t]:qlt = i1[t]:qlt"
tau-atom: "p3" "o1[t]:qlt < i1[t]:qlt"
tau-atom: "p4" "i1[t]:qlt < i2[t]:qlt"
tau-atom: "p5" "i1[t]:qlt < o1[t]:qlt"
--BODY--
State: 0
[0&3] 0
[1&4] 0
[2&5&3] 0
--END--]=])
# The values of a small type one by one.
add_machine_test(bv_values
	"(always (o1[t]:bv[2] & i1[t]:bv[2] = 0 && o1[t]:bv[2] != 0 || i1[t]:bv[2] = {3}:bv[2])) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:bv[2] = 0"
tau-atom: "p1" "i1[t]:bv[2] = { 1 }:bv[2]"
tau-atom: "p2" "i1[t]:bv[2] = { 2 }:bv[2]"
tau-atom: "p3" "i1[t]:bv[2] = 1"
tau-atom: "p4" "o1[t]:bv[2] = { 2 }:bv[2]"
tau-atom: "p5" "o2[t]:bv[1] = 1"
tau-atom: "p6" "o1[t]:bv[2] = { 1 }:bv[2]"
tau-atom: "p7" "o1[t]:bv[2] = 0"
tau-atom: "p8" "o2[t]:bv[1] = 0"
--BODY--
State: 0
[0&!1&!2&!3&4&5] 1
[!0&1&!2&!3&4&5] 1
[!0&!1&2&!3&5&6] 1
[!0&!1&!2&3&5&7] 1
State: 1
[0&!1&!2&!3&4&8] 1
[!0&1&!2&!3&4&8] 1
[!0&!1&2&!3&6&8] 1
[!0&!1&!2&3&7&8] 1
--END--]=])
# The bits of a wide type, split one after the other, 0 before 1.
add_machine_test(bv_bits
	"(always (o1[t]:bv[5] & {12}:bv[5] = i1[t]:bv[5] & {12}:bv[5])) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "i1[t]:bv[5] { 4 }:bv[5] != 0"
tau-atom: "p1" "i1[t]:bv[5] { 8 }:bv[5] != 0"
tau-atom: "p2" "o1[t]:bv[5] = 0"
tau-atom: "p3" "o2[t]:bv[1] = 1"
tau-atom: "p4" "o1[t]:bv[5] = { 8 }:bv[5]"
tau-atom: "p5" "o1[t]:bv[5] = { 4 }:bv[5]"
tau-atom: "p6" "o1[t]:bv[5] = { 12 }:bv[5]"
tau-atom: "p7" "o2[t]:bv[1] = 0"
--BODY--
State: 0
[!0&!1&2&3] 1
[!0&1&3&4] 1
[0&!1&3&5] 1
[0&1&3&6] 1
State: 1
[!0&!1&2&7] 1
[!0&1&4&7] 1
[0&!1&5&7] 1
[0&1&6&7] 1
--END--]=])
# An input read by the class it falls in.
add_machine_test(sbf_class
	"(always (o1[t]:bv[1] = 1 <-> (i1[t]:sbf & {X}:sbf = 0))) && (sometimes o2[t]:bv[1] = 1)"
	[=[tau-atom: "p0" "!i1[t]:sbf { X }:sbf = 0"
tau-atom: "p1" "i1[t]:sbf { X }:sbf = 0"
tau-atom: "p2" "o1[t]:bv[1] = 0"
tau-atom: "p3" "o2[t]:bv[1] = 1"
tau-atom: "p4" "o1[t]:bv[1] = 1"
tau-atom: "p5" "o2[t]:bv[1] = 0"
--BODY--
State: 0
[0&!1&2&3] 1
[!0&1&3&4] 1
State: 1
[0&!1&2&5] 1
[!0&1&4&5] 1
--END--]=])
add_raw_repl_test(evaluator_paths-self_check_prints_no_normalization_of_its_run
	"${TAU_RUN} --benchmarks true -e 'realizable G(o1[t+1]:bv[1] = 1)' 2>&1 | grep -c 'Temporal normalization'; echo end"
	"^0\nend" NO_FAIL_REGEX REQUIRES bv ltlsynt)

# A write the disk refuses fails `tau gen`, although the presets text fits
# in the stream buffer and the refusal comes only when the file closes. The
# node mount of a wasm build does not pass the refusal of /dev/full on.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(evaluator_paths-gen_presets_on_a_full_disk
		"[ -w /dev/full ] || exit 77; d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir \"$d/out\" && touch \"$d/out/.tau-artifact\" && ln -s /dev/full \"$d/out/CMakePresets.json\" && ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\"; r=$?; rm -rf \"$d\"; exit $r"
		"gen: cannot write .*.out.CMakePresets.json" NO_FAIL_REGEX REQUIRES hostfs)
endif()
if(TEST test_repl-evaluator_paths-gen_presets_on_a_full_disk)
	set_tests_properties(test_repl-evaluator_paths-gen_presets_on_a_full_disk
		PROPERTIES SKIP_RETURN_CODE 77)
endif()

# Stand-in build scripts of an SDK box: each leaves what a build would, so
# what `tau compile` makes of the result runs without a compiler.
set(_ep_scripts "${CMAKE_CURRENT_BINARY_DIR}/evaluator_paths_sdk_scripts")
file(WRITE "${_ep_scripts}/nothing.cmake" "")
file(WRITE "${_ep_scripts}/native.cmake"
	"file(WRITE \"\${TAU_OUTPUT}\" \"x\")\nmessage(\"sdk=\${TAU_SDK_DIR}\")\n")
file(WRITE "${_ep_scripts}/js_only.cmake"
	"file(WRITE \"\${TAU_OUTPUT}.js\" \"x\")\n")
file(WRITE "${_ep_scripts}/wasm.cmake"
	"file(WRITE \"\${TAU_OUTPUT}.js\" \"x\")\nfile(WRITE \"\${TAU_OUTPUT}.wasm\" \"x\")\nmessage(\"deps=\${TAU_SDK_DEPS}\")\n")
file(WRITE "${_ep_scripts}/killed.cmake"
	"execute_process(COMMAND sh -c \"kill -9 \$PPID\")\n")

# `tau compile` over a box whose script builds nothing, only the js loader
# of a wasm program, a whole wasm program (the box's deps file reaches the
# script), or dies without a word. The box names no platform, so on Windows
# the output is prog.exe. On Windows the script's sh cannot see cmake as its
# parent, so it cannot kill it.
set(_ep_cases
	"script_builds_nothing|nothing|the cmake build produced no [^\n]*.prog(\\.exe)?[^.]"
	"script_builds_js_only|js_only|the cmake build produced no [^\n]*.prog(\\.exe)?\\.wasm"
	"script_builds_wasm|wasm|compiled: [^\n]*.prog(\\.exe)?\\.js.*deps=[^\n]*.sdk.tau-sdk-deps\\.cmake")
if(NOT WIN32)
	list(APPEND _ep_cases
		"script_killed_silently|killed|compile: the cmake build failed \\(path=[^\n]*compile\\.log value=\\(no output\\)\\)")
endif()
foreach(_case IN LISTS _ep_cases)
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _what)
	list(GET _case 1 _script)
	list(GET _case 2 _regex)
	add_raw_repl_test(evaluator_paths-compile_${_what}
		"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir -p \"$d/sdk/cmake\" && touch \"$d/sdk/TauConfig.cmake\" \"$d/sdk/tau-sdk-deps.cmake\" && cp \"${_ep_scripts}/${_script}.cmake\" \"$d/sdk/cmake/tau-compile.cmake\" && ${TAU_RUN} compile --sdk-dir \"$d/sdk\" \"$d/s.tau\" -o \"$d/prog\"; r=$?; cat \"$d/s.tau.build/compile.log\"; rm -rf \"$d\"; exit $r"
		"${_regex}" NO_FAIL_REGEX REQUIRES hostfs subprocess)
endforeach()

# A program that cannot replace the output (a directory with content there)
# stays beside it under its temporary name, and compile says so. The output
# has an extension, so Windows adds no .exe to it.
add_raw_repl_test(evaluator_paths-compile_output_is_a_directory
	"d=$(mktemp -d) && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir -p \"$d/sdk/cmake\" \"$d/prog.bin/keep\" && touch \"$d/sdk/TauConfig.cmake\" && cp \"${_ep_scripts}/native.cmake\" \"$d/sdk/cmake/tau-compile.cmake\" && ${TAU_RUN} compile --sdk-dir \"$d/sdk\" \"$d/s.tau\" -o \"$d/prog.bin\"; [ -f \"$d/prog.bin.tau-build.0\" ] && echo BUILT_LEFT_BESIDE; rm -rf \"$d\""
	"compile: cannot move [^\n]*prog\\.bin\\.tau-build\\.0 to [^\n]*prog\\.bin .*the program is left there.*BUILT_LEFT_BESIDE"
	FAIL_REGEX "produced no" REQUIRES hostfs subprocess)

# `tau compile` finds an installed box by the path of its own binary: under
# <prefix>/lib/tau/sdk, under a multiarch lib dir, for a --preset by the
# box's own folder, by the platform's build tree beside the binary, or by
# the platform marker of a flat box. A marker naming another platform is no
# box for the preset, and with no box the error names the package of tau's
# own family and its preset. Each case runs a link of tau inside a fake prefix.
if(NOT CMAKE_CROSSCOMPILING_EMULATOR AND NOT CMAKE_HOST_WIN32)
	set(_ep_tau "$<TARGET_FILE:${TAU_EXECUTABLE_NAME}>")
	# With no platform named, the package is the box of tau's own family.
	set(_ep_family "")
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set(_ep_family "-gcc")
	endif()
	# An installed box is named by the platform, the build folder's name; with
	# no platform named, only the box of tau's own platform is a candidate.
	get_filename_component(_ep_own "${CMAKE_BINARY_DIR}" NAME)
	set(_ep_other "release-arm64")
	if(_ep_own STREQUAL _ep_other)
		set(_ep_other "release")
	endif()
	foreach(_case
			"installed_box||lib/tau/sdk/${_ep_own}/lib/cmake/Tau|true|compiled: "
			"multiarch_box||lib/x86_64-linux-gnu/tau/sdk/${_ep_own}/lib/cmake/Tau|true|compiled: "
			"foreign_box_only||lib/tau/sdk/${_ep_other}/lib/cmake/Tau|true|no SDK for this platform. install tau-sdk${_ep_family} or build it with ./dev preset release${_ep_family}"
			"preset_multiarch_box|--preset release|lib/x86_64-linux-gnu/tau/sdk/release/lib/cmake/Tau|true|compiled: "
			"preset_platform_tree|--preset release|release/sdk|true|compiled: .*sdk=[^\n]*/release/sdk"
			"preset_marked_box|--preset release|bin/cmake/Tau|printf 'release\\r\\n' > \"$d/bin/cmake/Tau/cmake/tau-this-platform.txt\"|compiled: "
			"preset_box_marked_for_another_platform|--preset release|bin/cmake/Tau|printf 'debug\\n' > \"$d/bin/cmake/Tau/cmake/tau-this-platform.txt\"|no SDK for release. install tau-sdk or build it with ./dev preset release"
			"no_box||unused|true|no SDK for this platform. install tau-sdk${_ep_family} or build it with ./dev preset release${_ep_family}")
		string(REPLACE "|" ";" _case "${_case}")
		list(GET _case 0 _what)
		list(GET _case 1 _preset)
		list(GET _case 2 _box)
		list(GET _case 3 _marker)
		list(GET _case 4 _regex)
		# The copy of tau runs under the recorder of the launcher, so that
		# the case shell sees that it started and how it ended.
		add_raw_repl_test(evaluator_paths-compile_${_what}
			"d=$(mktemp -d \"${CMAKE_BINARY_DIR}/tau-prefix.XXXXXX\") && mkdir \"$d/bin\" && { ln \"${_ep_tau}\" \"$d/bin/tau\" 2>/dev/null || cp \"${_ep_tau}\" \"$d/bin/tau\"; } && printf 'G(o1[t]:sbf = i1[t]:sbf).\\n' > \"$d/s.tau\" && mkdir -p \"$d/${_box}/cmake\" && touch \"$d/${_box}/TauConfig.cmake\" && cp \"${_ep_scripts}/native.cmake\" \"$d/${_box}/cmake/tau-compile.cmake\" && ${_marker} && ${TAU_REPL_RECORD}\"$d/bin/tau\" compile ${_preset} \"$d/s.tau\" -o \"$d/prog\"; r=$?; cat \"$d/s.tau.build/compile.log\"; rm -rf \"$d\"; exit $r"
			"${_regex}" NO_FAIL_REGEX REQUIRES hostfs subprocess)
	endforeach()
endif()

# A write the disk refuses fails `gen --aiger -o` and `import-tlsf -o`. A
# native Windows tau cannot open the /dev/full of its shell.
if(NOT EMSCRIPTEN AND NOT WIN32)
	add_raw_repl_test(evaluator_paths-gen_aiger_on_a_full_disk
		"[ -w /dev/full ] || exit 77; d=$(mktemp -d) && printf 'G([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger -o /dev/full \"$d/s.tau\"; r=$?; rm -rf \"$d\"; echo exit=$r"
		"Cannot write file: /dev/full.*exit=1" NO_FAIL_REGEX REQUIRES hostfs bv ltlsynt)
	if(TEST test_repl-evaluator_paths-gen_aiger_on_a_full_disk)
		set_tests_properties(test_repl-evaluator_paths-gen_aiger_on_a_full_disk PROPERTIES SKIP_RETURN_CODE 77)
	endif()
	add_raw_repl_test(evaluator_paths-import_tlsf_on_a_full_disk
		"[ -w /dev/full ] || exit 77; ${TAU_RUN} import-tlsf ${CMAKE_SOURCE_DIR}/tests/syntcomp/arbiter2.tlsf -o /dev/full; echo exit=$?"
		"Cannot write file: /dev/full.*exit=1" NO_FAIL_REGEX REQUIRES hostfs)
	if(TEST test_repl-evaluator_paths-import_tlsf_on_a_full_disk)
		set_tests_properties(test_repl-evaluator_paths-import_tlsf_on_a_full_disk PROPERTIES SKIP_RETURN_CODE 77)
	endif()
endif()

# A key never reaches generated source.
add_raw_repl_test(evaluator_paths-gen_replays_no_credential
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[8] = i1[t]:bv[8]).\\n' > \"$d/s.tau\" && TAU_NLANG_API_KEY=sekret ${TAU_RUN} --nlang-api-key sekret gen \"$d/s.tau\" -o \"$d/out\" > /dev/null; grep -c -E 'sekret|api-key|spot-bin' \"$d/out/main.cpp\"; rm -rf \"$d\"; echo end"
	"^0\nend" NO_FAIL_REGEX REQUIRES hostfs bv nlang subprocess)

# `gen` applies -S and --charvar as a run does.
add_raw_repl_test(evaluator_paths-gen_severity_error_prints_no_info
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[8] = i1[t]:bv[8]).\\n' > \"$d/s.tau\" && ${TAU_RUN} -S error gen \"$d/s.tau\"; echo exit=$?; rm -rf \"$d\""
	"exit=0" FAIL_REGEX "generated:|Temporal normalization" REQUIRES hostfs bv subprocess)
add_raw_repl_test(evaluator_paths-gen_charvar_false
	"d=$(mktemp -d) && printf 'always (ex abc (abc = i1[t]:sbf && o1[t]:sbf = abc)).\\n' > \"$d/s.tau\" && ${TAU_RUN} --charvar false gen \"$d/s.tau\"; echo exit=$?; rm -rf \"$d\""
	"exit=0" REQUIRES hostfs subprocess)
# The generated program replays what it was generated under, and only that.
# An option the environment sets is one it was generated under: the suite
# sets TAU_LTL_SELF_CHECK_STEPS for every test, so the case without options
# runs without it.
add_raw_repl_test(evaluator_paths-gen_replays_options
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[8] = i1[t]:bv[8]).\\n' > \"$d/s.tau\" && ${TAU_RUN} --bv-widening true --charvar false gen \"$d/s.tau\" -o \"$d/out\" > /dev/null && grep -E 'bv-widening|charvar' \"$d/out/main.cpp\"; rm -rf \"$d\""
	"[{] \"bv-widening\", \"true\" [}].*charvar = false" NO_FAIL_REGEX REQUIRES hostfs bv subprocess)
add_raw_repl_test(evaluator_paths-gen_replays_no_default_option
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[8] = i1[t]:bv[8]).\\n' > \"$d/s.tau\" && env -u TAU_LTL_SELF_CHECK_STEPS ${TAU_RUN} gen \"$d/s.tau\" -o \"$d/out\" > /dev/null; grep -c -E 'program::option|charvar' \"$d/out/main.cpp\"; rm -rf \"$d\"; echo end"
	"^0\nend" NO_FAIL_REGEX REQUIRES hostfs bv subprocess)

# --json is gone with print_json
add_repl_test(evaluator_paths-json_option_removed "get json"
	"Unknown option \\(name=json\\)" NO_FAIL_REGEX NO_TRACE)

# With the benchmarks off a command that fails prints its errors and
# warnings, and none of the timings of the work that failed: a line refused
# when it is read, and a decision that fails.
add_repl_test(evaluator_paths-refused_line_without_benchmarks
	"sat {x = 0}:tau != 0" "a Tau formula constant must be closed: x is a free variable"
	FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|calculate_fixed_points|apply_rec_relations")
add_repl_test(evaluator_paths-failed_decision_without_benchmarks
	"f(x) := f(x)'. sat f(1) = 0" "comes back to itself with the same arguments"
	FLAGS --benchmarks false NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|calculate_fixed_points|apply_rec_relations|expand_definitions")
