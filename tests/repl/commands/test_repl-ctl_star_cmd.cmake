#
# Regressions of the api-mediated path, through the REPL.
#
# Before the fix, normalize() rewrote every topmost non-always temporal
# operator into `sometimes(first operand)`: binary operators lost their right
# operand, A/E were erased (nesting a temporal quantifier and aborting the
# Debug REPL on an assert), and `F` lost its realizability semantics.
#

include(add_repl_test)

# the right operand of U survives normalization
add_repl_test(ctl_star-normalize_keeps_U_rhs
	"normalize (o1[t] = 1) until (o1[t] = 0)" "U")
add_repl_test(ctl_star-normalize_U_not_sometimes
	"normalize (o1[t] = 1) until (o1[t] = 0)"
	"%1" NO_TRACE FAIL_REGEX "sometimes")

# U's target is a contradiction: normalization folds it to F and φ U F = F
# (the target used to be dropped, answering T)
add_repl_test(ctl_star-sat_U_contradictory_target
	"sat (o1[t] = 1) until (o1[t] = 0 && o1[t] = 1)" ": F" REQUIRES ltlsynt)

# F over an input is unrealizable: the environment can keep i1 at 0.
add_repl_test(ctl_star-realizable_F_input_unrealizable "realizable F i1[t] = 1" ": F" REQUIRES ltlsynt)
# A tau constant is decided as sat decides its paths: the F inside E is no
# statement of its own, so the constant is not 0 (sat of it is T).
add_repl_test(ctl_star-tau_constant_of_an_E_path
	"fragment ctl_star. n { E F (i1[t]:bv[1] = 1) }:tau" "%1: \\{ E F"
	FAIL_REGEX "%1: 0|Error" REQUIRES bv ltlsynt)
# The semantic operators combine whole specifications at the top level
# only, never inside a constant (test_repl-semantic_operators.cmake)
add_repl_test(ctl_star-tau_constant_of_a_semantic_complement_refused
	"fragment ctl_star. n { -(F (i1[t]:bv[1] = 1)) }:tau"
	"allowed only at the top level of a specification" NO_FAIL_REGEX)
add_repl_test(ctl_star-sat_F_output_realizable "sat F o1[t] = 1" ": T")

# crash regressions: these aborted the Debug REPL (normalizer
# !find_top(wff_always) / satisfiability st.size() < 2 asserts)
add_repl_test(ctl_star-sat_A_always_input_no_abort
	"fragment ctl_star. sat A (always i1[t] = 1)" ": F")
add_repl_test(ctl_star-sat_E_always_output_no_abort
	"fragment ctl_star. sat E (always o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-sat_A_sometimes_contradiction_no_abort
	"fragment ctl_star. sat A (sometimes (o1[t] = 1 && o1[t] = 0))" ": F" REQUIRES ltlsynt)
# validity over computation trees has no procedure: UNKNOWN, never a verdict
# (it used to answer F for the tautology A G p -> A F p)
add_repl_test(ctl_star-valid_A_always_no_abort
	"fragment ctl_star. valid A (always o1[t] = 1)" "cannot be decided" NO_FAIL_REGEX)
add_repl_test(ctl_star-valid_tautology_not_F
	"fragment ctl_star. valid (A (always o1[t] = 1)) -> (A (F o1[t] = 1))"
	"cannot be decided" NO_TRACE FAIL_REGEX "%1: F")

# CTL* verdicts through the api path: A constrains its body.
# realizable decides realizability; sat of A χ agrees with sat of χ.
add_repl_test(ctl_star-realizable_A_F_input
	"fragment ctl_star. realizable A (F i1[t] = 1)" ": F" REQUIRES ltlsynt)
add_repl_test(ctl_star-sat_A_F_input_like_its_body
	"fragment ctl_star. sat A (F i1[t] = 1)" ": F")
add_repl_test(ctl_star-sat_A_F_output "fragment ctl_star. sat A (F o1[t] = 1)" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-realizable_A_always_output
	"fragment ctl_star. realizable A (always o1[t] = 1)" ": T")
add_repl_test(ctl_star-realizable_E_F_output
	"fragment ctl_star. realizable E (F o1[t] = 1)" ": T" REQUIRES ltlsynt)
# direction outputs pin the witness path, so E over inputs is decided
add_repl_test(ctl_star-realizable_E_F_input
	"fragment ctl_star. realizable E (F i1[t] = 1)" ": T" REQUIRES ltlsynt)
# the witness state has read its input: no branch from it keeps i1 at both
# 1 and 0; decided on codes
add_repl_test(ctl_star-realizable_E_always_input_both_values
	"fragment ctl_star. realizable (E (always i1[t] = 1)) && (E (always i1[t] = 0))" ": F" REQUIRES ltlsynt)
# The one-step unfolding of an E beside an input stream moves its time
# constraints with its stream reads: asked at step 0, [t = 0] holds there
# and [t = 1] does not, with or without the input.
foreach(_case "t0_output;0;1;T" "t0_input;0;i1[t]:bv[1];T"
		"t1_output;1;1;F" "t1_input;1;i1[t]:bv[1];F")
	list(GET _case 0 _name)
	list(GET _case 1 _k)
	list(GET _case 2 _rhs)
	list(GET _case 3 _verdict)
	add_repl_test(ctl_star-realizable_E_time_constraint_${_name}
		"fragment ctl_star. realizable (E ([t = ${_k}] && o2[t]:bv[1] = 1)) && G(o1[t]:bv[1] = ${_rhs})"
		": ${_verdict}" REQUIRES ltlsynt)
endforeach()
# a past operator under E keeps the all-paths encoding: undecided, not F
add_repl_test(ctl_star-realizable_E_since_undecided
	"fragment ctl_star. realizable E ((i1[t] = 1) since (i1[t] = 0))"
	"could not be decided" NO_FAIL_REGEX REQUIRES ltlsynt)
# negative A / E are decided through their duals
add_repl_test(ctl_star-sat_neg_A_through_dual
	"fragment ctl_star. sat !(A (F o1[t] = 1))" ": T" REQUIRES ltlsynt)
# -S is the complement of the programs of S, in every fragment: no program
# makes the environment raise i1, so the complement holds every program
add_repl_test(ctl_star-sat_complement_of_an_empty_set
	"fragment ctl_star. sat -(F i1[t] = 1)" ": T" REQUIRES ltlsynt)
# a program that does not always output 1 is outside always o1 = 1
add_repl_test(ctl_star-sat_complement_of_a_nonempty_set
	"fragment ctl_star. sat -(always o1[t] = 1)" ": T" REQUIRES ltlsynt)
# under a temporal operator - is refused
add_repl_test(ctl_star-sat_complement_under_G_refused
	"fragment ctl_star. sat G (-(F i1[t] = 1))"
	"allowed only at the top level of a specification" NO_FAIL_REGEX)
# and so is an update that holds it: an update is a value of type tau
add_multiline_repl_test(ctl_star-complement_in_an_update_refused
	"allowed only at the top level of a specification"
	STDIN "run 3 steps always (u[t] = i1[t] && o1[t]:sbf = 0).\\nF.\\n-(always o1[t]:sbf = 0).\\nF.\\nq\\nq\\n"
	FAIL_REGEX "Updated specification")
add_repl_test(ctl_star-sat_always_A_output
	"fragment ctl_star. sat always (A (o1[t] = 1))" ": T")
# unsound placements are refused with a diagnostic, not answered
add_repl_test(ctl_star-sat_A_under_F_refused
	"fragment ctl_star. sat F (A (o1[t] = 1))" "not soundly encodable" NO_FAIL_REGEX)

# ── Batch 2: gates, skeleton refusal, exception safety ─────────────────────

# IN-N5: ltl / valid / qelim are fragment-gated like sat/normalize/run
add_repl_test(fragment_gate-ltl_blocks_A_by_default
	"ltl A (F o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(fragment_gate-valid_blocks_A_by_default
	"valid A (always o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
add_repl_test(fragment_gate-qelim_blocks_A_by_default
	"qelim A (o1[t] = 1)" "require the ctl_star" NO_FAIL_REGEX)
# (definition bodies conjoined by `run` are gated in run_cmd as well, but a
# CTL*-bodied definition is already rejected at definition time, so that
# gate is defense-in-depth with no black-box reproducer.)

# In the ctl_star fragment, `ltl` reduces A and reports an undecided E,
# instead of printing "skeleton: 1" REALIZABLE.
add_repl_test(ltl_cmd-ctl_star_A_F_output_reduced
	"fragment ctl_star. ltl A (F o1[t] = 1)" "CTL\\* reduced to LTL" REQUIRES ltlsynt)
add_repl_test(ltl_cmd-ctl_star_A_F_input_unrealizable
	"fragment ctl_star. ltl A (F i1[t] = 1)" "UNREALIZABLE" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_cmd-ctl_star_e_over_past_undecided
	"fragment ctl_star. ltl E ((i1[t] = 1) since (i1[t] = 0))" "UNKNOWN" NO_FAIL_REGEX REQUIRES ltlsynt)
add_repl_test(ltl_cmd-ctl_star_e_over_past_not_realizable
	"fragment ctl_star. ltl E ((i1[t] = 1) since (i1[t] = 0))"
	"UNKNOWN" NO_TRACE FAIL_REGEX "skeleton: 1|^REALIZABLE" REQUIRES ltlsynt)

# A backend that fails (usage/internal error, exit 2) must
# produce a diagnostic and a live REPL, not a dead process; the second
# command proves the REPL survived. An ltlsynt that gives no verdict is an
# internal error, never UNKNOWN.
add_raw_repl_test(ltl_cmd-backend_failure_is_an_internal_error
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"ltl F o1[t] = 1. sat always o1[t] = 1\""
	"internal error[^\n]*\n.*: T" FAIL_REGEX "UNKNOWN|REALIZABLE|Aborted|core dumped"
	REQUIRES shstub)
# The trace of `ltl` still shows what the backend was given when it gives
# no verdict: the data atoms, the propositions, the constraints and the
# skeleton, then a line that the trace ends there, and no verdict.
add_raw_repl_test(ltl_cmd-backend_failure_keeps_the_trace
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"ltl (always (o1[t+1]:sbf = i1[t]:sbf)) && (sometimes (o1[t]:sbf = 1))\" 2>&1"
	"Data (atoms|subformulas) \\([1-9][^\n]*\n[^~]*Input propositions: [^~]*Output propositions: [^~]*LTL skeleton: [^ \n][^~]*The synthesis backend gave no verdict: the trace ends here"
	FAIL_REGEX "REALIZABLE|Aborted|core dumped" TIMEOUT 120 REQUIRES shstub)

# ── Batch 3: error ≠ verdict ───────────────────────────────────────────────

# IN-N1: no Spot on PATH is a configuration error, not "UNREALIZABLE
# (propositional)" and not UNKNOWN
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
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"ltl F o1[t] = 1\""
	"${_no_spot_error}"
	FAIL_REGEX "UNKNOWN|UNREALIZABLE|\nREALIZABLE|synthesis backend failed|timed out or refused|Aborted|core dumped")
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
		"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_cmd} ${_fm}\""
		"${_no_spot_error}"
		FAIL_REGEX "%[0-9]+: [TF]|synthesis backend failed|could not be decided|no verdict is given|UNKNOWN|Aborted|core dumped")
endforeach()
# `normalize` leaves a constant of type tau whose zero test needs the game
# undecided, and says what is missing, in place of an answer with no reason.
add_raw_repl_test(normalize-no_spot_says_why_a_constant_stays
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"set charvar off. normalize { { sometimes ((o1[t-2] != 0 && [t < 2]) || (o3[t] = o3[1] && i1[t] = o3[t-1]) || (o4[1] = 0 && [t >= 3])) }:tau } = 1\""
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
		"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"valid (o1[t] = 1) U (o1[t] = 0)\""
		"configuration error: ltlsynt is neither in spot-bin[^\n]*\n(\t[^\n]*\n|[a-z_]+:[^\n]*\n)*\n*$"
		FAIL_REGEX "ltlsynt is neither.*ltlsynt is neither|%[0-9]+: [TF]|no verdict is given|UNKNOWN|Aborted|core dumped")
endif()

# A verdict whose program needs ltlsynt, which this installation cannot start
# (Spot off PATH here; a WebAssembly build has no process model at all): the
# self-check cannot run, which shows nothing against the verdict. The verdict
# stands, with a warning, and is not an internal error.
add_raw_repl_test(sat-self_check_without_spot_keeps_the_verdict
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"sat F (o1[t] = 1)\""
	": T" FAIL_REGEX "contradicts itself|Aborted|core dumped")
add_raw_repl_test(sat-self_check_without_spot_says_so
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"sat F (o1[t] = 1)\""
	"self-check did not run" FAIL_REGEX "contradicts itself|Aborted|core dumped")

# A REALIZABLE line followed by a garbled HOA must not become a REALIZABLE
# verdict with the oracle skipped; it is an internal error.
add_raw_repl_test(sat-garbled_hoa_is_an_internal_error
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbled:$PATH ${TAU_RUN} -e \"fragment ctl_star. sat E (F o1[t] = 1)\""
	"the HOA strategy is not a HOA automaton[^\n]*\ninternal error: the strategy ltlsynt printed is not one tau reads"
	FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN|synthesis backend failed|Aborted|core dumped" REQUIRES shstub)

# Exit 0 with no verdict line is an internal error, not UNREALIZABLE.
add_raw_repl_test(ltl_cmd-garbage_output_is_an_internal_error
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs/garbage0:$PATH ${TAU_RUN} -e \"ltl F o1[t] = 1\""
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
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${CMAKE_CURRENT_SOURCE_DIR}/../stubs:$PATH ${TAU_RUN} -e \"realizable F o1[t]:qlt = {1/2}:qlt\""
	"ltlsynt --print-game-hoa produced no game\ninternal error: ltlsynt printed no game\n.*the self-check did not run, so the verdict is not checked: [^\n]*reads no input[^\n]*\n.*%1: T"
	FAIL_REGEX "%[0-9]+: F|contradicts itself|UNKNOWN|synthesis backend failed|Aborted|core dumped" REQUIRES qlt shstub)

# IN-M9 (Batch 6): `run` of a root-positive A never reached the CTL*
# reducer -- the A node was handed to the solver as a G spec and the run
# died with a false "unsat".  It executes as its body now.
add_repl_test(ctl_star-run_A_always_executes
	"fragment ctl_star. run A (always o1[t] = 1)"
	"o1\\[0\\] := T" NO_TRACE FAIL_REGEX "unsat|Internal error")

# IN-R6: an executed E reduction registers its witness output internally and
# routes through the LTL pipeline; the run executes and the witness stream is
# never printed. (Needs a live ltlsynt on PATH like the other ltl run tests.)
add_multiline_repl_test(ctl_star-run_E_executes
	"o1\\[0\\] := T"
	STDIN "fragment ctl_star.\\nrun E (sometimes (o1[t] = 1)).\\nq\\nq\\n"
	FAIL_REGEX "w_0\\[0\\] :=" REQUIRES ltlsynt)

# An E asked at several steps executes its tableau reduction by the data
# game, one move per step; its tableau outputs stay internal.
add_multiline_repl_test(ctl_star-run_tableau_plays_data_game
	"oc\\[3\\] :="
	STDIN "fragment ctl_star.\\nrun 4 steps (always oc[t]:bv[2] = oc[t-1]:bv[2] + {1}:bv[2]) && (always E ((oc[t]:bv[2]={0}:bv[2] -> always (oc[t]:bv[2]={2}:bv[2] -> i1[t]:bv[1]=1)) && (oc[t]:bv[2]={1}:bv[2] -> always (oc[t]:bv[2]={2}:bv[2] -> i1[t]:bv[1]=0)))).\\n1\\n0\\n1\\n0\\nq\\n"
	FAIL_REGEX "w_0|unsat|not executable" TIMEOUT 120 REQUIRES ltlsynt bv)

# path quantifiers over sbf and qlt, and a conjunction of A and E: with no
# input there is one path, so A F and E G of contrary atoms conflict
add_repl_test(ctl_star-sbf_A_always_realizable
	"fragment ctl_star. realizable A(G(o1[t]:sbf = {x}:sbf))" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-sbf_E_always_sat
	"fragment ctl_star. sat E(G(o1[t]:sbf = {x}:sbf))" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-sbf_E_always_against_A_sometimes_unsat
	"fragment ctl_star. sat (E(G(o1[t]:sbf = {x}:sbf))) && (A(F(o1[t]:sbf = {x'}:sbf)))"
	": F" REQUIRES ltlsynt)
add_repl_test(ctl_star-A_sometimes_against_E_always_unrealizable
	"fragment ctl_star. realizable (A(F(o1[t]:bv[1] = 1))) && (E(G(o1[t]:bv[1] = 0)))"
	": F" REQUIRES ltlsynt bv)
add_repl_test(ctl_star-qlt_A_always_constant_realizable
	"fragment ctl_star. realizable A(G(o1[t]:qlt > {0}:qlt))" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-qlt_A_always_above_input_realizable
	"fragment ctl_star. realizable A(G(o1[t]:qlt > i1[t]:qlt))" ": T" REQUIRES ltlsynt)
add_repl_test(ctl_star-qint_A_always_realizable
	"fragment ctl_star. realizable A(G(o1[t]:qint = {[0,1)}:qint))" ": T" REQUIRES ltlsynt)

# A verdict decided under one tableau cap does not answer under another:
# the cap is part of the verdict cache key.
add_repl_test(ctl_star-tableau_cap_change_decides_again
	"fragment ctl_star. set ltl-ctl-star-tableau-max-states 1. realizable (G(E((F(i1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 1))))) && (G(o1[t]:bv[1] = 0)). set ltl-ctl-star-tableau-max-states 64. realizable (G(E((F(i1[t]:bv[1] = 1)) && (F(o1[t]:bv[1] = 1))))) && (G(o1[t]:bv[1] = 0))"
	"UNKNOWN: the CTL\\* reduction is unrealizable.*%1[^\r\n]*: F" NO_TRACE NO_FAIL_REGEX REQUIRES ltlsynt bv)
# A refused reduction says so, not that a budget ran out, and `ltl` and
# `unrealizable_core` pass its error on with no UNKNOWN line of their own: no
# limit of the user stopped them.
add_repl_test(ctl_star-ltl_refused_reduction_is_no_timeout
	"fragment ctl_star. ltl F(A(G(o1[t]:bv[1] = 1)))"
	"A under an existential or eventual context [^\n]*refusing rather than answering vacuously\nthe CTL\\* formula has no sound reduction to LTL"
	NO_TRACE FAIL_REGEX "timed out|UNKNOWN|REALIZABLE|Aborted|core dumped"
	REQUIRES ltlsynt bv)
foreach(_cmd ltl unrealizable_core)
	add_repl_test(ctl_star-${_cmd}_refused_reduction_passes_its_error_on
		"fragment ctl_star. ${_cmd} F (A (o1[t] = 1))"
		"A under an existential or eventual context [^\n]*refusing rather than answering vacuously\nthe CTL\\* formula has no sound reduction to LTL"
		NO_TRACE FAIL_REGEX "UNKNOWN|REALIZABLE|has no core|Aborted|core dumped")
endforeach()

# A build that starts no program (WebAssembly) says that it cannot run
# ltlsynt. Installing Spot would not help there, so it does not advise it.
if(EMSCRIPTEN)
	add_repl_test(ltl_cmd-no_process_model_cannot_run_ltlsynt
		"ltl F o1[t] = 1"
		"configuration error: this build of tau[^\n]*cannot start other programs, so it cannot run ltlsynt"
		NO_TRACE FAIL_REGEX "install|UNKNOWN|Aborted")
endif()

# Without Spot (_no_spot_path, above), a formula that reads no input is
# still decided by its satisfiability. That answer does not need ltlsynt, so
# no line says that ltlsynt is missing or that no verdict is given. A formula
# that needs ltlsynt still ends with the configuration error.
foreach(_case "realizable;T" "unrealizable;F")
	list(GET _case 0 _cmd)
	list(GET _case 1 _answer)
	add_raw_repl_test(${_cmd}-no_spot_no_input_decided_by_sat
		"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_cmd} F o1[t] = 1\""
		"%1[^\n]*: ${_answer}"
		FAIL_REGEX "configuration error|no verdict is given|UNKNOWN|Aborted|core dumped")
endforeach()
add_raw_repl_test(realizable-no_spot_with_input_is_a_configuration_error
	"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && (F(o2[t]:bv[1] = 1))\""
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
		"TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=${_no_spot_path} ${TAU_RUN} -e \"${_set}realizable (G(o1[t]:bv[1] = i1[t]:bv[1])) && (F(o2[t]:bv[1] = 1))\""
		"${_no_spot_error}"
		FAIL_REGEX "${_no_spot_twice}|no verdict is given|UNKNOWN|%1[^\n]*: [TF]|Aborted|core dumped")
endforeach()
