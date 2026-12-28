#
# Regressions of the api-mediated path, through the REPL.
#
# Before the fix, normalize() rewrote every topmost non-always temporal
# operator into `sometimes(first operand)`: binary operators lost their right
# operand, and `F` lost its realizability semantics.
#

include(add_repl_test)

# the right operand of U survives normalization
add_repl_test(api_path-normalize_keeps_U_rhs
	"normalize (o1[t] = 1) until (o1[t] = 0)" "U")
add_repl_test(api_path-normalize_U_not_sometimes
	"normalize (o1[t] = 1) until (o1[t] = 0)"
	"%1" NO_TRACE FAIL_REGEX "sometimes")

# U's target is a contradiction: normalization folds it to F and φ U F = F
# (the target used to be dropped, answering T)
add_repl_test(api_path-sat_U_contradictory_target
	"sat (o1[t] = 1) until (o1[t] = 0 && o1[t] = 1)" ": F" REQUIRES ltlsynt)

# F over an input is unrealizable: the environment can keep i1 at 0.
add_repl_test(api_path-realizable_F_input_unrealizable "realizable F i1[t] = 1" ": F" REQUIRES ltlsynt)
# The semantic operators combine whole specifications at the top level, and the
# braces of a constant hold a whole specification: { -S }:tau is { S }:tau'
add_repl_test(api_path-tau_constant_of_a_semantic_complement
	"n { -(F (i1[t]:bv[1] = 1)) }:tau"
	"%1: \\{ F i1\\[t\\]:bv\\[1\\]' = 0 \\}:tau'[\r\n]")
add_repl_test(api_path-sat_F_output_realizable "sat F o1[t] = 1" ": T")

# -S is the complement of the programs of S, in every fragment: no program
# makes the environment raise i1, so the complement holds every program
add_repl_test(api_path-sat_complement_of_an_empty_set
	"sat -(F i1[t] = 1)" ": T" REQUIRES ltlsynt)
# a program that does not always output 1 is outside always o1 = 1
add_repl_test(api_path-sat_complement_of_a_nonempty_set
	"sat -(always o1[t] = 1)" ": T" REQUIRES ltlsynt)
# under a temporal operator - is refused
add_repl_test(api_path-sat_complement_under_G_refused
	"sat G (-(F i1[t] = 1))"
	"allowed only at the top level of a specification" NO_FAIL_REGEX)
# and so is an update that holds it: an update is a value of type tau
add_multiline_repl_test(api_path-complement_in_an_update_refused
	"allowed only at the top level of a specification"
	STDIN "run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nF.\\n-(always o1[t]:sbf = 0).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification")

# ── Batch 2: gates, skeleton refusal, exception safety ─────────────────────

# A backend that fails (usage/internal error, exit 2) must
# produce a diagnostic and a live REPL, not a dead process; the second
# command proves the REPL survived. An ltlsynt that gives no verdict is an
# internal error, never UNKNOWN.
add_raw_repl_test(ltl_cmd-backend_failure_is_an_internal_error
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"ltl F o1[t] = 1. sat always o1[t] = 1\""
	"internal error[^\n]*\n.*: T" FAIL_REGEX "UNKNOWN|REALIZABLE|Aborted|core dumped"
	REQUIRES shstub)
# The trace of `ltl` still shows what the backend was given when it gives
# no verdict. The data atoms and propositions lead straight to the
# skeleton, where the trace ends.
add_raw_repl_test(ltl_cmd-backend_failure_keeps_the_trace
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"ltl (always (o1[t+1]:sbf = i1[t]:sbf)) && (sometimes (o1[t]:sbf = 1))\" 2>&1"
	"Data (atoms|subformulas) \\([1-9][^\n]*\n[^~]*Input propositions: [^~]*Output propositions: [^~]*LTL skeleton: [^ \n][^~]*The synthesis backend gave no verdict: the trace ends here"
	FAIL_REGEX "REALIZABLE|Aborted|core dumped" TIMEOUT 120 REQUIRES shstub)

# ── Batch 3: error ≠ verdict ───────────────────────────────────────────────

# No Spot on PATH is a configuration error, not UNREALIZABLE and not UNKNOWN
# tau-run starts wine from PATH. tau.exe under wine cannot start a host
# ltlsynt, so the directory of wine hides no Spot from the case.
set(_no_spot_path /nonexistent-dir-without-spot)
if(CMAKE_CROSSCOMPILING_EMULATOR AND WIN32 AND NOT CMAKE_HOST_WIN32)
	list(GET CMAKE_CROSSCOMPILING_EMULATOR 0 _emulator)
	find_program(_emulator_path "${_emulator}" NO_CACHE)
	if(_emulator_path)
		cmake_path(GET _emulator_path PARENT_PATH _emulator_dir)
		string(APPEND _no_spot_path ":${_emulator_dir}")
	endif()
endif()
# The error names what to install, or, in a build with no process model
# (WebAssembly), the build.
set(_no_spot_error "configuration error: (ltlsynt is neither in spot-bin|this build of tau \\(WebAssembly\\) cannot start other programs)")
add_raw_repl_test(ltl_cmd-no_spot_is_a_configuration_error
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"ltl F o1[t] = 1\""
	"${_no_spot_error}"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|\nREALIZABLE|synthesis backend failed|timed out or refused|Aborted|core dumped")
# The game of the direct fixpoint route is explained without ltlsynt.
add_raw_repl_test(ltl_cmd-explains_without_spot
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"ltl F o1[t] = 1\""
	"Data atoms \\(1\\):\n.*\nGame: .*\nStrategy: .*\nREALIZABLE"
	FAIL_REGEX "configuration error|UNKNOWN|UNREALIZABLE|Aborted|core dumped")
# `valid`, `sat` and `realizable` of a full-LTL formula ask ltlsynt through
# other decisions, and pass its error on with no line of their own. No
# script stands in for a tool here, so these run on every platform: a wasm
# module, which starts no process, finds no ltlsynt either.
foreach(_cmd valid sat realizable)
	if(_cmd STREQUAL "realizable")
		set(_fm "F (o1[t] = i1[t])")
	else()
		set(_fm "(o1[t] = 1) U (o1[t] = 0)")
	endif()
	add_raw_repl_test(${_cmd}-no_spot_passes_its_error_on
		"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_cmd} ${_fm}\""
		"${_no_spot_error}"
		FAIL_REGEX "%[0-9]+: [TF]|synthesis backend failed|could not be decided|no verdict is given|UNKNOWN|Aborted|core dumped")
endforeach()
# `normalize` leaves a constant of type tau whose zero test needs the game
# undecided, and says what is missing, in place of an answer with no reason.
add_raw_repl_test(normalize-no_spot_says_why_a_constant_stays
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"set charvar off. normalize { (o1[t] = i1[t]) U (o2[t] = 1 && i1[t] = 0) }:tau = 1\""
	"${_no_spot_error}"
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|Aborted|core dumped")
# The decisions that `valid` asks give their error once, and it is the last
# line: no decision adds a line of its own after it. What may follow is only
# the timings and counts of the report: a name, a colon and a value at the
# start of a line, or an indented line of a step under it (a rejected
# candidate of the data game is one: `rejected candidate:`, then its reason
# and value, each indented by tabs). A message is never indented.
if(NOT EMSCRIPTEN)
	add_raw_repl_test(valid-no_spot_error_is_the_last_line
		"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"valid (o1[t] = 1) U (o1[t] = 0)\""
		"configuration error: ltlsynt is neither in spot-bin[^\n]*\n(\t[^\n]*\n|[a-z_]+:[^\n]*\n)*\n*$"
		FAIL_REGEX "ltlsynt is neither.*ltlsynt is neither|%[0-9]+: [TF]|no verdict is given|UNKNOWN|Aborted|core dumped")
endif()

# A verdict whose program needs ltlsynt, which this installation cannot start
# (Spot off PATH here; a WebAssembly build has no process model at all): the
# self-check cannot run, which shows nothing against the verdict. The verdict
# stands, with a warning, and is not an internal error.
add_raw_repl_test(sat-self_check_without_spot_keeps_the_verdict
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"sat F (o1[t] = 1)\""
	": T" FAIL_REGEX "contradicts itself|Aborted|core dumped")
add_raw_repl_test(sat-self_check_without_spot_says_so
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"sat F (o1[t] = 1)\""
	"self-check did not run" ENV TAU_LTL_SELF_CHECK_STEPS=64
	FAIL_REGEX "contradicts itself|Aborted|core dumped")

# A REALIZABLE line followed by a garbled HOA must not become a REALIZABLE
# verdict with the oracle skipped; it is an internal error. The formula reads
# an input: without one its satisfiability, which needs no ltlsynt, decides
# it.
add_raw_repl_test(realizable-garbled_hoa_is_an_internal_error
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbled:$PATH ${TAU_RUN} -e \"realizable G F o1[t] = i1[t]\""
	"the synthesis game HOA is not a HOA automaton[^\n]*\ninternal error: the game ltlsynt printed is not one tau reads"
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|synthesis backend failed|Aborted|core dumped" REQUIRES shstub)

# Exit 0 with no verdict line is an internal error, not UNREALIZABLE.
add_raw_repl_test(ltl_cmd-garbage_output_is_an_internal_error
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbage0:$PATH ${TAU_RUN} -e \"ltl F o1[t] = 1\""
	"internal error: the output of ltlsynt carried no verdict line"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|\nREALIZABLE|synthesis backend failed|Aborted|core dumped"
	REQUIRES shstub)

# The data game classifies backend failures too: the stub prints no game,
# and that error stays in the report. The formula reads no input, so its
# satisfiability decides it (T). That T rests on no strategy, and `run` has
# none to build the program of the verdict from, so the self-check does not
# run: the verdict stands with a warning that says so, and Tau does not
# contradict itself (ebf48f83b). The case went through Algorithm D before,
# which is gone (TAU_LTL_ALG=D only warns now); the data game, which decides
# first, asks ltlsynt for the game the same way. The environment prefix
# keeps the case on bash rather than the ENVIRONMENT property, so it
# registers through the raw helper; REQUIRES qlt carries the pack gate the
# command text used to name by hand.
add_raw_repl_test(realizable-data_game_no_game_stays_in_the_report
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"realizable F o1[t]:qlt = {1/2}:qlt\""
	"ltlsynt --print-game-hoa produced no game\ninternal error: ltlsynt printed no game\n.*the self-check did not run, so the verdict is not checked: the program of this verdict could not be built: [^\n]*\n.*%1: T"
	ENV TAU_LTL_SELF_CHECK_STEPS=64
	FAIL_REGEX "%[0-9]+: F|contradicts itself|UNKNOWN|synthesis backend failed|Aborted|core dumped" REQUIRES qlt shstub)


# A build that starts no program (WebAssembly) says that it cannot run
# ltlsynt. Installing Spot would not help there, so it does not advise it.
if(EMSCRIPTEN)
	add_repl_test(ltl_cmd-no_process_model_cannot_run_ltlsynt
		"ltl F o1[t] = 1"
		"configuration error: this build of tau[^\n]*cannot start other programs, so it cannot run ltlsynt"
		NO_TRACE FAIL_REGEX "install|UNKNOWN|Aborted" ENV TAU_LTL_FIXPOINT_ROUTE=off)
endif()

# Without Spot (_no_spot_path, above), a formula that reads no input is
# still decided by its satisfiability. That answer does not need ltlsynt, so
# no line says that ltlsynt is missing or that no verdict is given. A formula
# that needs ltlsynt still ends with the configuration error.
foreach(_case "realizable;T" "unrealizable;F")
	list(GET _case 0 _cmd)
	list(GET _case 1 _answer)
	add_raw_repl_test(${_cmd}-no_spot_no_input_decided_by_sat
		"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_cmd} F o1[t] = 1\""
		"%1[^\n]*: ${_answer}"
		FAIL_REGEX "configuration error|no verdict is given|UNKNOWN|Aborted|core dumped")
endforeach()
add_raw_repl_test(realizable-no_spot_with_input_is_a_configuration_error
	"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && (F(o2[t]:bv[1] = 1))\""
	"${_no_spot_error}"
	FAIL_REGEX "no verdict is given|UNKNOWN|%1[^\n]*: [TF]|Aborted|core dumped")
# Its conjunction is decided as one game and then part by part, or part by
# part first with ltl-compositional, and both routes ask ltlsynt: the error
# they share is given once.
set(_no_spot_twice "(ltlsynt is neither|cannot start other programs).*(ltlsynt is neither|cannot start other programs)")
foreach(_case "one_game_first;" "parts_first;set ltl-compositional on. ")
	list(GET _case 0 _name)
	list(GET _case 1 _set)
	add_raw_repl_test(realizable-no_spot_with_input_${_name}_error_is_given_once
		"TAU_LTL_FIXPOINT_ROUTE=off TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_set}realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && (F(o2[t]:bv[1] = 1))\""
		"${_no_spot_error}"
		FAIL_REGEX "${_no_spot_twice}|no verdict is given|UNKNOWN|%1[^\n]*: [TF]|Aborted|core dumped")
endforeach()
