include(add_repl_test)

#
# `tau gen --aiger`: the circuit of the strategy of a bv[1] specification, and,
# with the direct fixpoint route off, the bit game of the specification and the
# circuit ltlsynt synthesizes for it.
#

# The bit game refuses an atom over an uninterpreted constant, which is no 0 or
# 1, naming the term, wherever in the atom it stands: alone, under a
# complement, on the left of the comparison, as an operand of an or and in a
# data subformula. Nothing is written.
function(add_aiger_refusal_test name spec term)
	add_raw_repl_test(aiger_export-${name}
		"d=$(mktemp -d) && printf '${spec}\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
		"takes atoms over bits only [^\n]*\\(value=${term}\\)"
		FAIL_REGEX "s\\.aag|Aborted|core dumped" REQUIRES hostfs bv ltlsynt
		ENV TAU_LTL_FIXPOINT_ROUTE=off)
endfunction()
set(_aiger_constant "<:c>:bv\\[1\\]")
add_aiger_refusal_test(refuses_uninterpreted_constant
	"G(o1[t]:bv[1] = <:c>:bv[1])" "${_aiger_constant}")
add_aiger_refusal_test(refuses_complement_of_a_constant
	"G(o1[t]:bv[1] = (i1[t]:bv[1] & <:c>:bv[1])'\\'')" "${_aiger_constant}")
add_aiger_refusal_test(refuses_constant_on_the_left
	"G(<:c>:bv[1] & i1[t]:bv[1] = o1[t]:bv[1])" "${_aiger_constant}")
add_aiger_refusal_test(refuses_constant_beside_an_or
	"G(o1[t]:bv[1] = (i3[t]:bv[1] | <:c>:bv[1]))" "${_aiger_constant}")
add_aiger_refusal_test(refuses_constant_in_a_data_subformula
	"G(F(o1[t]:bv[1] = 1 && o2[t]:bv[1] = i1[t]:bv[1] & <:c>:bv[1]))"
	"${_aiger_constant}")

# Arithmetic on one bit is Boolean: the product of two bits is their
# conjunction, one and-gate over the inputs 2 and 4 with the output 6, and its
# complement is the inverted output 7.
foreach(_case "product||6" "complement_of_a_product|'\\''|7")
	string(REPLACE "|" ";" _case "${_case}")
	list(GET _case 0 _name)
	list(GET _case 1 _complement)
	list(GET _case 2 _output)
	add_raw_repl_test(aiger_export-${_name}_of_bits
		"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = (i1[t]:bv[1] * i2[t]:bv[1])${_complement})\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
		"\naag 3 2 0 1 1\n2\n4\n${_output}\n6 (2 4|4 2)\ni0 i1\ni1 i2\no0 o1\n"
		REQUIRES hostfs bv ltlsynt)
endforeach()

# An uninterpreted constant has no value in a circuit on either way.
add_raw_repl_test(aiger_export-uninterpreted_constant_has_no_circuit
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = <:c>:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
	"takes atoms over bits only [^\n]*\\(value=<:c>:bv\\[1\\]\\)"
	FAIL_REGEX "s\\.aag|Aborted|core dumped" REQUIRES hostfs bv ltlsynt)

# The circuits of these specifications are forced, so they are written in full,
# by the tau alone: with no ltlsynt to be found. A copy has no latch and no
# gate, and its complement none either.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	function(add_forced_circuit_test name spec circuit)
		add_raw_repl_test(aiger_export-${name}
			"d=$(mktemp -d) && printf '${spec}\\n' > \"$d/s.tau\" && TAU_SPOT_BIN= TAU_SHARED_PREFIX= USERPROFILE=/no-home HOME=/no-home PATH=/nonexistent-dir-without-spot ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
			"\n${circuit}" FAIL_REGEX "Error|ltlsynt" REQUIRES hostfs bv)
	endfunction()
	add_forced_circuit_test(copy "G(o1[t]:bv[1] = i1[t]:bv[1])"
		"aag 1 1 0 1 0\n2\n2\ni0 i1\no0 o1\n")
	add_forced_circuit_test(complement "G(o1[t]:bv[1] != i1[t]:bv[1])"
		"aag 1 1 0 1 0\n2\n3\ni0 i1\no0 o1\n")
	# a product of bits is their conjunction
	add_forced_circuit_test(product
		"G(o1[t]:bv[1] = i1[t]:bv[1] * i2[t]:bv[1])"
		"aag 3 2 0 1 1\n2\n4\n6\n6 4 2\ni0 i1\ni1 i2\no0 o1\n")
endif()

# The circuit has every output the specification names. The constraint of o1
# holds for every value, so the game does not name o1, and the circuit had o2
# alone: o1 is 0, the value `run` gives it.
add_raw_repl_test(aiger_export-output_of_a_tautology
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] <= 1) && G(o2[t]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag 1 1 0 2 0\n2\n2\n0\ni0 i1\no0 o2\no1 o1\n"
	REQUIRES hostfs bv ltlsynt)
# a stream of another type is refused there as in any constraint
add_raw_repl_test(aiger_export-refuses_a_wider_output_of_a_tautology
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[2] = o1[t]:bv[2]) && G(o2[t]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; ls \"$d\"; rm -rf \"$d\"; exit $r"
	"takes bv\\[1\\] streams only"
	FAIL_REGEX "s\\.aag|Aborted|core dumped" REQUIRES hostfs bv ltlsynt)

# A read two steps back is a chain of two history outputs, each the one
# before it a step later: the circuit keeps at least two latches. Every
# statement starts at step 0, so the read is written forward.
add_raw_repl_test(aiger_export-two_step_history
	"d=$(mktemp -d) && printf 'G(o1[t+2]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 1 (1[0-9]+|[2-9][0-9]*) 1 [0-9]+\n.*\ni0 i1\no0 o1\n"
	REQUIRES hostfs bv ltlsynt)

# The definitions of the spec are applied, one with a parameter too, for a
# formula and for a term.
add_raw_repl_test(aiger_export-definition_with_a_parameter
	"d=$(mktemp -d) && printf 'ok(x:bv[1]) := x = 1.\\nf(x:bv[1], y:bv[1]):bv[1] := x & y.\\nalways (o1[t]:bv[1] = f(i1[t]:bv[1], i2[t]:bv[1]):bv[1] && ok(o2[t]:bv[1])).\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 2 [0-9]+ 2 [0-9]+\n"
	REQUIRES hostfs bv ltlsynt)

# A read far back is valid, and building its history chain and step guards
# is linear work the time limit must be able to end: `tau gen --aiger` of a
# lookback of 100000 steps, or of a million, with a limit of 2 s answers that
# limit within a few seconds, never a hang or a circuit, nor the internal
# error of an ltlsynt that overflowed its stack on the nested formula. The
# control, a lookback of three steps with a generous limit, still gives its
# circuit. Every statement starts at step 0, so the reads are written forward:
# the delay reads back as far.
if(NOT WIN32 AND NOT EMSCRIPTEN)
	foreach(_name far_lookback lookback_of_a_million_steps)
		set(_steps 100000)
		# ltlsynt takes about 700 bytes of stack for each step, and macOS
		# gives a process 64 MiB at most
		if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
			set(_steps 10000)
		endif()
		if(_name STREQUAL "lookback_of_a_million_steps")
			if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
				continue()
			endif()
			set(_steps 1000000)
		endif()
		add_raw_repl_test(aiger_export-${_name}_obeys_the_time_limit
			"d=$(mktemp -d) && printf 'G(o1[t+${_steps}]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && s=$(date +%s); out=$(${TAU_RUN} --time-limit 2 gen --aiger \"$d/s.tau\" 2>&1); r=$?; e=$(date +%s); echo \"exit=$r took=$((e - s)) $out\"; ls \"$d\"; rm -rf \"$d\""
			"exit=1 took=[0-9] .*time limit reached"
			FAIL_REGEX "s\\.aag|internal error|Aborted|core dumped|bad_alloc" TIMEOUT 120 REQUIRES hostfs bv ltlsynt)
	endforeach()
endif()
add_raw_repl_test(aiger_export-three_step_history_within_a_limit
	"d=$(mktemp -d) && printf 'G(o1[t+3]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} --time-limit 120 gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 1 (3|4|5|6|7|8|9|[1-9][0-9]+) 1 [0-9]+\n"
	FAIL_REGEX "limit reached|Error"
	REQUIRES hostfs bv ltlsynt)

# --aiger writes the circuit and no machine program, so a --machine beside
# it is reported, with the circuit still written; without --machine nothing
# is said about it.
add_raw_repl_test(aiger_export-machine_beside_aiger_is_reported
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger --machine \"$d/s.tau\" 2>&1; r=$?; cat \"$d/s.aag\"; rm -rf \"$d\"; exit $r"
	"--machine is ignored with --aiger.*\naag [0-9]+ 1 0 1 [0-9]+\n"
	FAIL_REGEX "Error"
	REQUIRES hostfs bv ltlsynt)
add_raw_repl_test(aiger_export-aiger_alone_has_no_machine_warning
	"d=$(mktemp -d) && printf 'G(o1[t]:bv[1] = i1[t]:bv[1])\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" 2>&1; r=$?; cat \"$d/s.aag\"; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 1 0 1 [0-9]+\n"
	FAIL_REGEX "--machine is ignored|Error"
	REQUIRES hostfs bv ltlsynt)

# A clause that reads nothing at t or before keeps its later start. The verdict
# the circuit is checked against is the one `realizable` gives on the spec as
# written, so the export writes the circuit, with the self-check on, and its
# outputs are the streams of the spec.
add_raw_repl_test(aiger_export-clause_that_keeps_its_later_start
	"d=$(mktemp -d) && printf 'G(o1[t+1]:bv[1] = 1)\\n' > \"$d/s.tau\" && ${TAU_RUN} --ltl-self-check-steps 8 gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 0 [0-9]+ 1 [0-9]+\n.*\no0 o1\n"
	FAIL_REGEX "contradicts itself|reserved internal prefix|\no[0-9]+ o__|Error"
	REQUIRES hostfs bv ltlsynt)

# The later start is kept beside a statement about step 0 as well: o1 is 0 there
# and 1 from step 1 on.
add_raw_repl_test(aiger_export-a_later_start_beside_step_0
	"d=$(mktemp -d) && printf '(o1[0]:bv[1] = 0) && (G (o1[t+1]:bv[1] = 1))\\n' > \"$d/s.tau\" && ${TAU_RUN} gen --aiger \"$d/s.tau\" && cat \"$d/s.aag\"; r=$?; rm -rf \"$d\"; exit $r"
	"\naag [0-9]+ 0 [0-9]+ 1 [0-9]+\n.*\no0 o1\n"
	FAIL_REGEX "unrealizable|disagree|\no[0-9]+ o__|Error"
	REQUIRES hostfs bv ltlsynt)

# An ltlsynt in the case's own folder, named as TAU_SPOT_BIN: for `--aiger`
# it prints REALIZABLE, the circuit `body` and Spot's verification line, and
# it passes every other call on to the ltlsynt of the build. The case runs
# `tau gen --aiger` of `spec` and prints the circuit written, if any.
function(add_aiger_stub_test name spec body expected fail)
	add_raw_repl_test(aiger_export-${name}
		"d=$(mktemp -d) && printf '%s\\n' '#!/bin/sh' 'case \" $* \" in *\" --aiger \"*) printf \"REALIZABLE\\n${body}Circuit was verified\\n\"; exit 0 ;; esac' 'exec ltlsynt \"$@\"' > \"$d/ltlsynt\" && chmod +x \"$d/ltlsynt\" && printf '${spec}\\n' > \"$d/s.tau\" && TAU_SPOT_BIN=\"$d\" PATH=${TAU_STORE_SPOT_PATH}$PATH ${TAU_RUN} gen --aiger \"$d/s.tau\"; r=$?; cat \"$d/s.aag\" 2>/dev/null; rm -rf \"$d\"; exit $r"
		"${expected}" FAIL_REGEX "${fail}" REQUIRES hostfs bv ltlsynt shstub
		ENV TAU_LTL_FIXPOINT_ROUTE=off)
endfunction()
include(../stubs/bit_games.cmake)
set(_aiger_none "\naag |Aborted|core dumped")
# The circuit is read as ASCII AIGER only, whose header starts with `aag`,
add_aiger_stub_test(binary_header_is_no_circuit "${_aiger_copy}"
	"aig 1 1 0 1 0\\n2\\n1\\n"
	"ltlsynt printed no AIGER circuit \\(value=aig 1 1 0 1 0\\)" "${_aiger_none}")
# with as many lines as its header counts (here three latches and none),
add_aiger_stub_test(latches_past_the_end_are_truncated "${_aiger_copy}"
	"aag 3 0 3 0 0\\n"
	"the AIGER circuit of ltlsynt is truncated" "${_aiger_none}")
# and an output symbol names one of its outputs.
add_aiger_stub_test(output_symbol_past_the_outputs "${_aiger_copy}"
	"aag 1 1 0 1 0\\n2\\n2\\ni0 i1\\no7 o1\\n"
	"the AIGER circuit of ltlsynt has a malformed output symbol \\(value=o7 o1\\)"
	"${_aiger_none}")
# An input that stays zero prevents the two streams from ever being one.
# A circuit that claims to meet this goal is refused.
add_aiger_stub_test(circuit_of_an_unrealizable_spec
	"G F (o1[t]:bv[1] = 1 && i1[t]:bv[1] = 1)"
	"aag 1 1 0 1 0\\n2\\n2\\ni0 i1\\no0 o1\\n"
	"the AIGER export and `realizable` disagree on this specification; nothing is emitted \\(value=realizable says F\\)"
	"${_aiger_none}")
# A symbol without a name and the comment after the line `c` are kept as
# they are.
add_aiger_stub_test(nameless_symbol_and_comment_kept
	"${_aiger_delay}"
	"aag 2 1 1 1 0\\n2\\n4 2\\n4\\ni0 i1\\nl0\\no0 o1\\nc\\nmade by a stub\\n"
	"\naag 2 1 1 1 0\n2\n4 2\n4\ni0 i1\nl0\no0 o1\nc\nmade by a stub\n"
	"Aborted|core dumped")

# README, Lookback initialization. On every trace with o204 always zero
# the implication holds for either choice at step zero. On every other
# trace the first statement fails. The constant-zero controller suffices.
# Only the refusal of that read counts as the known failure.
add_raw_repl_test(admission-aiger_covered_by_other_statement
	"d=$(mktemp -d) || exit 2
	trap 'rm -rf \"$d\"' EXIT
	cd \"$d\" && printf '%s\\n' 'G(o204[t]:bv[1] = 0) && G(o204[t-1]:bv[1] = 1 -> o204[t]:bv[1] = 0).' > s.tau || exit 2
	${TAU_RUN} gen --aiger s.tau > log 2>&1
	r=$?
	cat log
	if test $r = 0 && grep -q '^aag ' s.aag; then echo 'circuit written'
	elif test $r != 1 || ! grep -q 'the statement can depend on it' log; then exit 2; fi"
	"circuit written" REQUIRES bv hostfs ltlsynt)
tau_repl_open(admission-aiger_covered_by_other_statement)
